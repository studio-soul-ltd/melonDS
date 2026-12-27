// Duotone: the save screen before the game boots (see SaveSelect.h).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <cstring>
#include <QCoreApplication>
#include <QKeySequence>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLocale>
#include <QFontMetrics>
#include <QMainWindow>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTextStream>

#include "SaveSelect.h"
#include "Config.h"
#include "TouchControls.h"
#include "MenuScreens.h"
#include "KyuremView.h"
#include "IronSaveMusic.h"
#include "EmuInstance.h"
#include "PanelStyle.h"
#include "GameData.h"
#include "NewGameSetup.h"
#include "PocketKeeper.h"
#include "PokeSprite.h"
#include "UiLook.h"

using namespace melonDS;

namespace
{
// upright (a phone held in portrait) the big box and the saves sit this much lower on the 360 x 760
// canvas than they did, so the volume + hide box fits between them and the header (2026-12-02)
const qreal UprightDrop = 34;
const int SaveSize = 0x26000;   // one copy of the game's save; the file holds two (512 KB)
const int PartyOfs = 0x18E00, PlayerOfs = 0x19400, PlaceOfs = 0x19580, MiscOfs = 0x21100, DexOfs = 0x21400;
const int DexBytes = 0x54;

// Showcase videos of this screen (2026-12-03): the control port's recorder (IronControl's
// record_start) records emulated frames, and nothing is emulated before the game boots, so this
// screen records itself when IRON_SAVE_SELECT_RECORD=<file.mp4> is set: the widget as the window
// draws it (Kyurem, the cards; grab() works in a headless window too) piped to ffmpeg (FFMPEG, else
// the PATH's) as H.264 at 60 fps in wall time (a frame taken late is written again, so the video
// keeps the real pace), until the slot is played (the white of the pick is the last frame).
struct ScreenRecorder : QObject
{
    FILE* pipe = nullptr;
    QElapsedTimer clock;
    long written = 0;
    QTimer tick;
    QWidget* w = nullptr;
    int ow = 1920, oh = 1080;
    bool fixedSize = false;
    int resizes = 0;

    ScreenRecorder(QWidget* widget, const QString& path, QObject* parent) : QObject(parent), w(widget)
    {
        // IRON_SAVE_SELECT_RECORD_SIZE=WxH: the screen laid out at that size (its window resized;
        // frames of another size are scaled to it)
        const QStringList sz = qEnvironmentVariable("IRON_SAVE_SELECT_RECORD_SIZE").split('x');
        if (sz.size() == 2 && sz[0].toInt() >= 160 && sz[1].toInt() >= 120)
        { ow = sz[0].toInt() & ~1; oh = sz[1].toInt() & ~1; fixedSize = true; }
        else { ow = std::max(160, w->width() & ~1); oh = std::max(120, w->height() & ~1); }
        const char* ff = getenv("FFMPEG");
        char cmd[2048];
        snprintf(cmd, sizeof cmd,
                 "\"%s\" -loglevel error -y -f rawvideo -pix_fmt bgra -s %dx%d -r 60 -i - "
                 "-c:v libx264 -preset medium -crf %d -pix_fmt yuv420p -movflags +faststart \"%s\"",
                 ff ? ff : "ffmpeg", ow, oh, std::clamp(qEnvironmentVariableIntValue("IRON_SAVE_SELECT_RECORD_CRF") ? qEnvironmentVariableIntValue("IRON_SAVE_SELECT_RECORD_CRF") : 16, 0, 51),
                 path.toLocal8Bit().constData());
#ifdef _WIN32
        std::string line = std::string("\"") + cmd + "\"";   // (cmd.exe drops a line's outer quotes)
        pipe = _popen(line.c_str(), "wb");
#else
        pipe = popen(cmd, "w");
#endif
        if (!pipe) { fprintf(stderr, "Duotone save screen: couldn't start ffmpeg\n"); return; }
        clock.start();
        connect(&tick, &QTimer::timeout, this, [this]() { frame(); });
        tick.setTimerType(Qt::PreciseTimer);
        tick.start(8);
    }
    ~ScreenRecorder() override { close(); }
    void frame()
    {
        if (!pipe) return;
        // the window grown so this screen (below its menu bar) is ow x oh: the screen lays itself out
        // for its window (fitParent)
        if (fixedSize && w->size() != QSize(ow, oh) && resizes++ < 20)
        {
            QWidget* top = w->window();
            top->resize(top->width() + ow - w->width(), top->height() + oh - w->height());
        }
        const long due = long(clock.elapsed() * 60 / 1000) + 1;
        if (written >= due) return;
        QImage img = w->grab().toImage();
        if (img.size() != QSize(ow, oh)) img = img.scaled(ow, oh, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        img = img.convertToFormat(QImage::Format_ARGB32);
        for (int n = 0; written < due && n < 30; n++, written++)
            for (int y = 0; y < oh; y++)
                if (fwrite(img.constScanLine(y), 4, ow, pipe) != size_t(ow)) { close(); return; }
        written = std::max(written, due);
    }
    void close()
    {
        tick.stop();
        if (!pipe) return;
#ifdef _WIN32
        _pclose(pipe);
#else
        pclose(pipe);
#endif
        pipe = nullptr;
        fprintf(stderr, "Duotone save screen: recorded %ld frames\n", written);
    }
};

// DS buttons (active low in the input mask)
const unsigned BtnA = 1 << 0, BtnB = 1 << 1, BtnSelect = 1 << 2, BtnStart = 1 << 3, BtnUp = 1 << 6, BtnDown = 1 << 7, BtnLeft = 1 << 5,
               BtnRight = 1 << 4, BtnX = 1 << 10, BtnY = 1 << 11;

// The volume + hide box (the lead, 2026-12-02: "add a sound slider / mute in the menu, it's way
// too loud", then "put the slider in the same box as Hide, to the left ... in line with the other
// UI"): one rounded box just above the picked save's big box, its right edge on the big box's,
// [speaker | slider | level] on the left and Hide / Show on the right (the hide button of
// 2026-11-25: "a button that turns off the menus so you can appreciate Kyurem"; only with Kyurem
// behind: without him there's nothing to look at, and the box is the volume alone). A child widget
// over the save screen, so it stays while the cards are hidden (Show + volume: it's how you'd
// silence the music); faint then (40 %), full while touched. The speaker mutes / unmutes, the
// slider (tap or drag) sets the master volume, the Settings page's (Duotone.MasterVolume): the
// title music follows at once, the game later. The widget is `pad` bigger than the box all round
// so a fingertip finds it. Drawn by VolumePaint (after the screen's own drawing helpers).
class VolumeControl : public QWidget
{
public:
    VolumeControl(QWidget* parent, std::function<int()> get, std::function<void(int, bool)> set, std::function<void()> mute,
                  std::function<void()> hideTap, std::function<bool()> hidden)
        : QWidget(parent), get(std::move(get)), set(std::move(set)), mute(std::move(mute)), hideTap(std::move(hideTap)),
          hidden(std::move(hidden))
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setCursor(Qt::PointingHandCursor);
    }
    qreal scale = 1, pad = 0, hideW = 0;   // canvas unit, touch margin, the Hide part's width (0: none), pixels
    QColor accent = QColor(80, 140, 230);  // the big box's outline colour (blue / pink by the save)
    QElapsedTimer flash;                   // a key / button changed the volume: outlined for a moment
    bool withHide() const { return hideW > 0; }
    bool menusHidden() const { return hidden && hidden(); }
    bool pressed() const { return iconDown || dragging || hideDown; }
    QRectF box() const { return QRectF(rect()).adjusted(pad, pad, -pad, -pad); }
    QRectF hidePart() const { const QRectF b = box(); return QRectF(b.right() - hideW, b.top(), hideW, b.height()); }
    QRectF icon() const { const QRectF b = box(); return QRectF(b.left() + 3 * scale, b.top(), b.height() * 1.1, b.height()); }
    QRectF track() const
    {
        const QRectF b = box();
        const qreal l = icon().right() + 5 * scale, r = b.right() - hideW - 36 * scale;   // (6 + level 24 + 6)
        return QRectF(l, b.center().y() - 1.5 * scale, std::max<qreal>(10, r - l), 3 * scale);
    }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* e) override
    {
        const qreal x = e->position().x();
        hideDown = withHide() && x >= hidePart().left();
        iconDown = !hideDown && x < icon().right() + 2 * scale;
        dragging = !hideDown && !iconDown;
        if (dragging) set(fromX(x), false);
        update();
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent* e) override
    {
        if (dragging) set(fromX(e->position().x()), false);
        e->accept();
    }
    void mouseReleaseEvent(QMouseEvent* e) override
    {
        const QPointF pt = e->position();
        const bool inside = rect().contains(pt.toPoint());
        if (hideDown && inside && pt.x() >= hidePart().left()) hideTap();
        else if (iconDown && inside && pt.x() < icon().right() + 2 * scale) mute();
        else if (dragging) set(fromX(pt.x()), true);
        iconDown = dragging = hideDown = false;
        update();
        e->accept();
    }

private:
    int fromX(qreal x) const
    {
        const QRectF t = track();
        return std::clamp(int(std::lround((x - t.left()) / t.width() * 100)), 0, 100);
    }
    std::function<int()> get;
    std::function<void(int, bool)> set;
    std::function<void()> mute, hideTap;
    std::function<bool()> hidden;
    bool iconDown = false, dragging = false, hideDown = false;
};

// the Duotone look (PanelStyle::Duo, 2026-11-26): boys in DUO blue, girls in TONE pink
const QColor BoyColor = PanelStyle::Duo::Blue, GirlColor = PanelStyle::Duo::Pink, EmptyColor(118, 124, 142);
const QColor TextGrey(200, 208, 224), TextDim = PanelStyle::Duo::Dim;
// the eight badges of Black 2, roughly in their colours
const QColor BadgeColors[8] = {QColor(196, 200, 214), QColor(168, 92, 204), QColor(132, 196, 64), QColor(250, 210, 64),
                               QColor(196, 140, 84), QColor(112, 196, 244), QColor(150, 120, 196), QColor(64, 128, 236)};

u16 Rd16(const QByteArray& d, int o) { u16 v; memcpy(&v, d.constData() + o, 2); return v; }
u32 Rd32(const QByteArray& d, int o) { u32 v; memcpy(&v, d.constData() + o, 4); return v; }

int PopCount(const QByteArray& d, int o, int n)
{
    int c = 0;
    for (int i = 0; i < n; i++) c += __builtin_popcount((u8)d[o + i]);
    return c;
}

// the selection screens' style: dark see-through box, coloured outline
// the cards' see-through-ness: lower while the 3D Kyurem is behind them (he shows through)
float g_boxAlphaScale = 1.f;

void Box(QPainter& p, const QRectF& r, const QColor& outline, qreal s, int alpha = 200, qreal width = 1.4)
{
    QPainterPath path;
    path.addRoundedRect(r, 7 * s, 7 * s);
    QColor fill = PanelStyle::Duo::Panel;   // the Duotone board's panel
    fill.setAlpha(int(alpha * g_boxAlphaScale));
    p.fillPath(path, fill);
    p.setPen(QPen(outline, std::max(1.5, width * s)));
    p.drawPath(path);
}

void Shadow(QPainter& p, const QRectF& r, int flags, const QString& t, const QColor& c = QColor(248, 248, 248))
{
    qreal o = std::max(1.0, p.font().pixelSize() / 16.0);
    p.setPen(QColor(0, 0, 0, 160));
    p.drawText(r.translated(o, o), flags, t);
    p.setPen(c);
    p.drawText(r, flags, t);
}

// a button (Play, Delete, Keep...): the Duotone button (PanelStyle::GameButton), the one the
// keys are on outlined blue to pink
void Cell(QPainter& p, const QRectF& r, const QColor& col, qreal s, bool hot)
{
    QPainterPath path;
    path.addRoundedRect(r, 5 * s, 5 * s);
    p.fillPath(path.translated(0, 2 * s), QColor(0, 0, 0, 90));
    PanelStyle::GameButton(p, r.toRect(), col, 5 * s);
    if (hot) PanelStyle::DuoHighlight(p, r.adjusted(-2.5 * s, -2.5 * s, 2.5 * s, 2.5 * s), 7 * s, std::max(1.5, 1.6 * s));
}

// the volume + hide box: the old hide button's look (the big box's dark see-through fill, its
// outline; with the menus hidden faint, full while touched), a speaker (waves by the level, a cross
// when muted), the slider (blue to pink up to the level, a light knob), the level in words, then a
// thin line and "Hide" / "Show"
void VolumePaint(QPainter& p, const VolumeControl& v, int level)
{
    const qreal s = v.scale;
    const QRectF b = v.box();
    const bool hot = v.flash.isValid() && v.flash.elapsed() < 900;
    const bool faint = v.menusHidden() && !v.pressed() && !hot;
    if (faint) p.setOpacity(0.4);
    Box(p, b, v.pressed() || hot ? v.accent.lighter(150) : v.accent.lighter(115), s, v.pressed() ? 245 : 215, 1.8);
    if (hot) PanelStyle::DuoHighlight(p, b.adjusted(-2.5 * s, -2.5 * s, 2.5 * s, 2.5 * s), 9 * s, std::max(1.5, 1.6 * s));
    // the speaker
    const QRectF ic = v.icon();
    const qreal u = ic.height() / 24, cx = ic.left() + ic.width() * 0.36, cy = ic.center().y();
    QPainterPath spk;
    spk.moveTo(cx - 7 * u, cy - 3.5 * u);
    spk.lineTo(cx - 3 * u, cy - 3.5 * u);
    spk.lineTo(cx + 2.5 * u, cy - 8 * u);
    spk.lineTo(cx + 2.5 * u, cy + 8 * u);
    spk.lineTo(cx - 3 * u, cy + 3.5 * u);
    spk.lineTo(cx - 7 * u, cy + 3.5 * u);
    spk.closeSubpath();
    const QColor ink = level ? PanelStyle::Duo::Text : PanelStyle::Duo::Dim;
    p.fillPath(spk, ink);
    p.setBrush(Qt::NoBrush);
    if (level == 0)
    {
        p.setPen(QPen(PanelStyle::Duo::Pink, std::max(1.5, 2 * u), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx + 5.5 * u, cy - 4 * u), QPointF(cx + 13.5 * u, cy + 4 * u));
        p.drawLine(QPointF(cx + 5.5 * u, cy + 4 * u), QPointF(cx + 13.5 * u, cy - 4 * u));
    }
    else
    {
        p.setPen(QPen(ink, std::max(1.2, 1.7 * u), Qt::SolidLine, Qt::RoundCap));
        const int waves = level < 34 ? 1 : level < 67 ? 2 : 3;
        for (int w = 0; w < waves; w++)
        {
            const qreal r = (5 + 4 * w) * u;
            p.drawArc(QRectF(cx + 1 * u - r, cy - r, 2 * r, 2 * r), -45 * 16, 90 * 16);
        }
    }
    // the slider
    const QRectF t = v.track();
    QPainterPath full;
    full.addRoundedRect(t, t.height() / 2, t.height() / 2);
    p.fillPath(full, PanelStyle::Duo::Line);
    const qreal x = t.left() + t.width() * level / 100.0;
    if (level > 0)
    {
        QPainterPath on;
        on.addRoundedRect(QRectF(t.left(), t.top(), x - t.left(), t.height()), t.height() / 2, t.height() / 2);
        p.fillPath(on, QBrush(PanelStyle::DuoGradient(t)));
    }
    const qreal kr = std::min(5.5 * s, b.height() * 0.3);
    p.setPen(QPen(v.accent.lighter(120), std::max(1.2, 1.4 * s)));
    p.setBrush(level ? PanelStyle::Duo::Pastel : PanelStyle::Duo::Dim);
    p.drawEllipse(QPointF(x, t.center().y()), kr, kr);
    p.setBrush(Qt::NoBrush);
    // the level, then Hide / Show after a thin line
    QFont f = p.font();
    PanelStyle::SetGameFont(f, int(8 * s + 0.5));
    p.setFont(f);
    const qreal textR = v.withHide() ? v.hidePart().left() - 6 * s : b.right() - 7 * s;
    Shadow(p, QRectF(t.right() + 6 * s, b.top(), textR - t.right() - 6 * s, b.height()), Qt::AlignRight | Qt::AlignVCenter,
           level ? QString("%1%").arg(level) : QString("Muted"), level ? QColor(248, 248, 248) : TextDim);
    if (v.withHide())
    {
        const QRectF h = v.hidePart();
        p.setPen(QPen(PanelStyle::Duo::Line, std::max(1.0, 1.2 * s)));
        p.drawLine(QPointF(h.left(), b.top() + 4 * s), QPointF(h.left(), b.bottom() - 4 * s));
        Shadow(p, h, Qt::AlignCenter, v.menusHidden() ? "Show" : "Hide");
    }
}

QString PlayTime(const SaveInfo& i) { return QString("%1:%2").arg(i.hours).arg(i.minutes, 2, 10, QChar('0')); }

QString SavedWhen(const QDateTime& t)
{
    if (!t.isValid()) return "-";
    const QDate today = QDate::currentDate();
    const QString time = t.time().toString("HH:mm");
    if (t.date() == today) return "Today, " + time;
    if (t.date() == today.addDays(-1)) return "Yesterday, " + time;
    return QLocale(QLocale::English).toString(t.date(), "d MMM yyyy") + ", " + time;
}
}

bool SaveSelect::Wanted(const QString& romPath)
{
    return QFileInfo(romPath).fileName().startsWith("Duotone", Qt::CaseInsensitive);
}

int SaveSelect::EnvSlot()
{
    int n = qEnvironmentVariableIntValue("IRON_SAVE_SLOT");
    // 99 = the event editor's debug slot (Duotone.slot99.sav, a copy of the player's last save:
    // loading a state writes its save memory into the slot's save, so never the real slots)
    return (n >= 1 && n <= Slots) || n == 99 ? n : 0;
}

std::string SaveSelect::SavePath(EmuInstance* inst, const QString& romPath, int slot)
{
    // the same place melonDS saves to (EmuInstance::getAssetPath): the configured save folder,
    // else the ROM's
    QFileInfo rom(romPath);
    std::string dir = inst->getLocalConfig().GetString("SaveFilePath");
    if (dir.empty()) dir = rom.absolutePath().toStdString();
    while (!dir.empty() && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
    std::string tag = slot > 1 ? ".slot" + std::to_string(slot) : "";
    return dir + "/" + rom.completeBaseName().toStdString() + tag + ".sav" + inst->instanceFileSuffix();
}

SaveInfo SaveSelect::Read(const std::string& path, int slot)
{
    SaveInfo info;
    info.slot = slot;
    info.path = path;
    QFile f(QString::fromStdString(path));
    if (!f.exists()) return info;
    info.exists = true;
    info.saved = QFileInfo(f).lastModified();
    if (!f.open(QIODevice::ReadOnly)) return info;
    const QByteArray file = f.readAll();   // (our save block lies past the main save's copies)
    QByteArray d = file.left(SaveSize);
    if (d.size() < SaveSize) return info;

    u16 name[8];
    memcpy(name, d.constData() + PlayerOfs + 4, sizeof name);
    const u8 version = d[PlayerOfs + 0x1F];
    if (version < 0x14 || version > 0x17 || name[0] == 0 || name[0] == 0xFFFF) return info;   // blank (a new file is 0xFF)
    info.valid = true;
    info.name = GameData::Name(name, 8);
    info.gender = d[PlayerOfs + 0x21] ? 1 : 0;
    info.hours = Rd16(d, PlayerOfs + 0x24);
    info.minutes = (u8)d[PlayerOfs + 0x26];
    info.zone = Rd16(d, PlaceOfs);
    info.money = Rd32(d, MiscOfs);
    info.badges = (u8)d[MiscOfs + 4];
    // the new-game settings: record 2 of our save block (Engine 12), else its mirror, variable 0x4066
    u16 recordBits = 0;
    info.settings = NewGameSetup::SaveRecordSettings((const unsigned char*)file.constData(), size_t(file.size()), recordBits)
                        ? recordBits : Rd16(d, NewGameSetup::SaveEventWork + NewGameSetup::VarOffset);
    info.caught = PopCount(d, DexOfs + 8, DexBytes);
    QByteArray seen(DexBytes, 0);
    for (int r = 0; r < 5; r++)   // caught + the 4 seen regions (by sex / shiny)
        for (int i = 0; i < DexBytes; i++) seen[i] = seen[i] | d[DexOfs + 8 + r * DexBytes + i];
    info.seen = PopCount(seen, 0, DexBytes);

    const u32 cap = Rd32(d, PartyOfs), count = Rd32(d, PartyOfs + 4);
    if (cap == 6 && count <= 6)
        for (u32 i = 0; i < count; i++)
        {
            DuoMon m;
            if (duo_reader_decode((const u8*)d.constData() + PartyOfs + 8 + i * 220, 220, &m) != 1) continue;
            SaveInfo::Mon mon;
            mon.species = m.species;
            mon.level = m.level;
            mon.egg = m.egg;
            if (m.nicknamed && !m.egg) mon.name = GameData::Name(m.nickname, 12);
            info.party.push_back(mon);
        }
    return info;
}

SaveSelect::SaveSelect(EmuInstance* inst, const QString& romPath, QWidget* parent)
    : QWidget(parent), inst(inst), romPath(romPath)
{
    romDir = QFileInfo(romPath).absolutePath().toStdString();
    assets = romDir + "/../assets";
    loadData();
    reload();

    // start on the slot played last (this window's), else the first with a game
    sel = -1;
    QFile last(QString::fromStdString(romDir + "/" + QFileInfo(romPath).completeBaseName().toStdString() + ".lastslot" + inst->instanceFileSuffix()));
    if (last.open(QIODevice::ReadOnly))
    {
        int n = QString(last.readAll()).trimmed().toInt();
        if (n >= 1 && n <= Slots) sel = n - 1;
    }
    if (sel < 0)
        for (int i = 0; i < Slots && sel < 0; i++)
            if (saves[i].valid) sel = i;
    if (sel < 0) sel = 0;

    setFocusPolicy(Qt::StrongFocus);
    // the 3D Black Kyurem behind the screen (KyuremView.h: build/kyurem/gltf, made from the
    // player's ROM); without it the screen draws its own backdrop
    const QString kdir = qEnvironmentVariableIsSet("IRON_KYUREM_DIR") ? qEnvironmentVariable("IRON_KYUREM_DIR")   // (tests)
                       : QString::fromStdString(romDir + "/kyurem/gltf");
    if (Kyurem::Available(kdir) && !qEnvironmentVariableIsSet("IRON_NO_KYUREM"))
        kyurem = Kyurem::Create(kdir, this);   // drawn off-screen, painted here under the cards
    // the title screen's music (the lead's choice, 2026-12-02), read from the ROM file, at the
    // Settings page's master x music volume and the emulator's own volume, as the game's music;
    // the first window only (the second of a pair would play it twice)
    if (inst->getInstanceID() == 0) music = IronSaveMusic::Start(romPath, musicGain(), this);
    // the volume + hide box (VolumeControl above): always there, also with the menus hidden
    volume = new VolumeControl(this, [this]() { return masterVolume(); },
                               [this](int v, bool done) { setMasterVolume(v, done); }, [this]() { toggleMute(); },
                               [this]() { toggleUi(); }, [this]() { return uiHidden; });
    volume->show();
    saveConfig.setSingleShot(true);
    connect(&saveConfig, &QTimer::timeout, this, []() { Config::Save(); });
    setAttribute(Qt::WA_OpaquePaintEvent);
    parent->installEventFilter(this);
    fitParent();
    show();
    raise();
    setFocus();

    connect(&timer, &QTimer::timeout, this, &SaveSelect::gamepad);
    timer.start(16);

    // showcase videos: IRON_SAVE_SELECT_RECORD=<file.mp4> (ScreenRecorder above; _SIZE=WxH, _CRF);
    // IRON_SAVE_SELECT_PLAY_MS=<ms> plays the picked slot (the last played) after that long, as a tap
    const QString recPath = qEnvironmentVariable("IRON_SAVE_SELECT_RECORD");
    if (!recPath.isEmpty())
    {
        auto* rec = new ScreenRecorder(this, recPath, this);
        // the pick's white is the last frame: stop a moment after the slot is played
        connect(this, &SaveSelect::chosen, rec, [rec]() { QTimer::singleShot(150, rec, [rec]() { rec->close(); }); });
    }
    if (const int playMs = qEnvironmentVariableIntValue("IRON_SAVE_SELECT_PLAY_MS"); playMs > 0)
        QTimer::singleShot(playMs, this, [this]() { play(); });
    // IRON_SAVE_SELECT_KEY=<key> presses that key of the PC keyboard here once (the control port only
    // answers when a game runs: tools/debug/mapped_keys.py)
    if (const QKeySequence k = QKeySequence::fromString(qEnvironmentVariable("IRON_SAVE_SELECT_KEY")); !k.isEmpty())
        for (const auto& [ms, type] : {std::pair{2500, QEvent::KeyPress}, std::pair{2700, QEvent::KeyRelease}})
            QTimer::singleShot(ms, this, [this, key = int(k[0].key()), type = type]() {
                QKeyEvent e(type, key, Qt::NoModifier);
                QCoreApplication::sendEvent(this, &e);
            });

    // tests / screenshots: IRON_SAVE_SELECT_SHOT=<prefix> saves <prefix>-<slot>.png for every slot
    // and <prefix>-delete.png (the delete question), then goes on as normal
    const QString shot = qEnvironmentVariable("IRON_SAVE_SELECT_SHOT");
    if (!shot.isEmpty())
        QTimer::singleShot(qEnvironmentVariableIntValue("IRON_SAVE_SELECT_SHOT_MS") ? qEnvironmentVariableIntValue("IRON_SAVE_SELECT_SHOT_MS")
                           : kyurem ? 2500 : 600, this, [this, shot] {
                    auto snap = [this]() { return grab(); };
            const int keep = sel;
            for (int i = 0; i < Slots; i++)
            {
                sel = i;
                repaint();
                snap().save(shot + QString("-%1.png").arg(i + 1));
                if (saves[i].exists)   // (its Settings line in words: a test can't read a picture)
                    fprintf(stderr, "Duotone: save screen, slot %d: %s\n", i + 1,
                            NewGameSetup::Describe(u16(saves[i].settings), true).toUtf8().constData());
            }
            sel = keep;
            confirming = saves[sel].exists;
            repaint();
            snap().save(shot + "-delete.png");
            confirming = false;
            uiHidden = true; uiAlpha = 0.f;   // ...and with the menus hidden (the hide button)
            if (volume) volume->update();
            repaint();
            snap().save(shot + "-hidden.png");
            uiHidden = false; uiAlpha = 1.f;
            if (volume) volume->update();
            update();
            // ...and IRON_SAVE_SELECT_PICK=<n> then plays slot n (as a tap would)
            const int pick = qEnvironmentVariableIntValue("IRON_SAVE_SELECT_PICK");
            if (pick >= 1 && pick <= Slots)
            {
                sel = pick - 1;
                play();
                // ...and pictures of the pick itself (Kyurem closing in on his face)
                for (int ms : {300, 500, 700, 1000, 1400, 1900})
                    QTimer::singleShot(ms, this, [this, shot, snap, ms]() { snap().save(shot + QString("-pick-%1.png").arg(ms)); });
            }
        });
}

void SaveSelect::loadData()
{
    PanelStyle::LoadGameFont(QString::fromStdString(assets));
    UiLook::SetGame(romPath);
    GameData::Open(romDir);   // (before the ROM boots: the names come from the game data reader)
    // the player's picture: Nate / Rosa as the game's own intro shows them when Juniper asks "Are
    // you a boy or a girl?" (PokeSprite::introArt: a texture of the intro's model, 2026-12-02, the
    // lead), else their battle front's standing frame (trainer sprites 0 / 1). Read from the ROM
    // file on disk before it boots (mapped, never copied): no official art in the app
    // (docs/legal/art_inventory.md)
    {
        QFile rom(romPath);
        if (rom.open(QIODevice::ReadOnly))
            if (const uchar* m = rom.map(0, rom.size()))
            {
                PokeSprite ps;
                ps.setRom(m, (melonDS::u32)rom.size());
                for (int g = 0; g < 2; g++)
                {
                    // (IRON_SAVE_SPRITE_PORTRAIT=1, tests: the battle sprite, as before 2026-12-02)
                    if (!getenv("IRON_SAVE_SPRITE_PORTRAIT")) portraitSrc[g] = PokeSprite::Trim(ps.introArt(g));
                    portraitArt[g] = !portraitSrc[g].isNull();
                    PokeSprite::Anim a;
                    if (!portraitArt[g] && ps.renderTrainer(g, a))
                        portraitSrc[g] = PokeSprite::Trim(PokeSprite::Picture(a, 1, -1));   // (the battle intro's last frame: standing)
                }
                rom.unmap(const_cast<uchar*>(m));
            }
    }
    QDir logos(QString::fromStdString(assets + "/logos"));
    const QStringList pngs = PanelStyle::LogoFiles(logos);
    if (!pngs.isEmpty()) logo = QImage(logos.filePath(pngs.first()));
}

void SaveSelect::reload()
{
    saves.clear();
    for (int i = 1; i <= Slots; i++) saves.push_back(Read(SavePath(inst, romPath, i), i));
}

QString SaveSelect::place(int zone) const
{
    const QString name = GameData::Text(DUO_TEXT_ZONE_PLACE, zone);
    return !name.isEmpty() ? name : QString("Somewhere in Unova");
}

// the player's portrait, exactly `size` device pixels, cached per size, sharp (whole device pixels
// per DS pixel). The intro picture (128 x 256, the whole figure) is framed head to hips, as a
// portrait: k = the whole number that makes ~56% of the figure fill the box's height, the crop
// starting just above the hair, centred on the head (the top fifth's pixels). The battle sprite
// (no intro art) stands whole on the box's bottom as before.
const QImage& SaveSelect::portrait(int gender, QSize size)
{
    QImage& out = portraitScaled[gender];
    if (portraitFor[gender] != size && !portraitSrc[gender].isNull() && !size.isEmpty())
    {
        portraitFor[gender] = size;
        const QImage& src = portraitSrc[gender];
        out = QImage(size, QImage::Format_ARGB32_Premultiplied);
        out.fill(0);
        QPainter q(&out);
        q.setRenderHint(QPainter::SmoothPixmapTransform, false);
        if (portraitArt[gender])
        {
            const int k = std::max(1, int(std::lround(size.height() / (src.height() * 0.56))));
            int hx0 = src.width(), hx1 = -1;
            for (int y = 0; y < src.height() / 5; y++)
            {
                const QRgb* row = (const QRgb*)src.constScanLine(y);
                for (int x = 0; x < src.width(); x++)
                    if (qAlpha(row[x])) { hx0 = std::min(hx0, x); hx1 = std::max(hx1, x); }
            }
            const int head = hx1 >= 0 ? (hx0 + hx1 + 1) / 2 : src.width() / 2;
            const int top = std::max(2, size.height() / k / 24);   // DS pixels of room above the hair
            q.drawImage(QRect(size.width() / 2 - head * k, top * k, src.width() * k, src.height() * k), src);
        }
        else
        {
            const int k = std::max(1, std::min(size.width() / src.width(), size.height() / src.height()));
            const int w = src.width() * k, h = src.height() * k;
            q.drawImage(QRect((size.width() - w) / 2, size.height() - h - size.height() / 29, w, h), src);
        }
    }
    return out;
}

void SaveSelect::fitParent()
{
    // the window below its menu bar (the screen panel's place; it is hidden meanwhile)
    QWidget* w = parentWidget();
    QRect r = w->rect();
    if (auto* mw = qobject_cast<QMainWindow*>(w))
    {
        QWidget* menu = mw->menuWidget();
        auto* bar = qobject_cast<QMenuBar*>(menu);
        if (menu && menu->isVisible() && !(bar && bar->isNativeMenuBar())) r.setTop(menu->geometry().bottom() + 1);
    }
    setGeometry(r);
    if (kyurem) Kyurem::SetSize(kyurem, (QSizeF(r.size()) * devicePixelRatioF()).toSize());
    placeVolume();
}

// the volume + hide box: just above the picked save's big box (6 units' gap), its right edge on the
// big box's (as the hide button was). Landscape 20 units tall (the hide button's height), clear of
// the header's key line on the left (it ends ~409 on a PC, ~377 on the phone: the phone's box is
// wider); upright the big box's whole width, 26 tall (a thumb), the big box and the saves moved
// down by UprightDrop to make room under the header. `pad` = touch margin round it.
void SaveSelect::placeVolume()
{
    if (!volume) return;
    const qreal W = width(), H = height();
    const bool upright = H > W;
    const qreal CW = upright ? 360 : 640, CH = upright ? 760 : 360;
    const QRectF area = TouchControls::PageArea(int(W), int(H));   // (a phone: clear of the cutout and the corners)
    const qreal sc = std::min(area.width() / CW, area.height() / CH);
    const qreal ox = area.x() + (area.width() - CW * sc) / 2, oy = area.y() + (area.height() - CH * sc) / 2;
#ifdef __ANDROID__
    const qreal landW = 224;
#else
    const qreal landW = 170;
#endif
    const qreal bh = upright ? 26 : 20, bw = upright ? 336 : landW, right = upright ? 12 + 336 : 252 + 364;
    const qreal top = (upright ? 80 + UprightDrop : 80) - 6 - bh;
    const QRectF box(right - bw, top, bw, bh);
    const qreal pad = 6;   // the touch margin round it (canvas units)
    auto* v = static_cast<VolumeControl*>(volume);
    v->scale = sc;
    v->pad = pad * sc;
    v->hideW = kyurem ? (upright ? 64 : 50) * sc : 0;   // Hide / Show only with Kyurem behind
    v->setGeometry(QRectF(ox + (box.x() - pad) * sc, oy + (box.y() - pad) * sc, (box.width() + 2 * pad) * sc,
                          (box.height() + 2 * pad) * sc).toAlignedRect());
    v->raise();
    v->update();
}

// the volumes: master (the save screen's slider = Settings -> Audio's), music, the emulator's own
int SaveSelect::masterVolume()
{
    return std::clamp(inst->getGlobalConfig().GetInt("Duotone.MasterVolume"), 0, 100);
}

float SaveSelect::musicGain()
{
    auto& gc = inst->getGlobalConfig();
    return masterVolume() / 100.f * std::clamp(gc.GetInt("Duotone.MusicVolume"), 0, 100) / 100.f
         * std::clamp(inst->getLocalConfig().GetInt("Audio.Volume"), 0, 256) / 256.f;
}

// a new master volume: the setting (also the game's: applyIronVolumes), the title music at once,
// the config saved a moment after the last change (a drag doesn't write the file every step)
void SaveSelect::setMasterVolume(int v, bool done)
{
    v = std::clamp(v, 0, 100);
    auto& gc = inst->getGlobalConfig();
    if (v != masterVolume())
    {
        gc.SetInt("Duotone.MasterVolume", v);
        inst->applyIronVolumes();
        if (music) music->setGain(musicGain());
    }
    if (volume) volume->update();
    saveConfig.start(done ? 50 : 400);
}

// mute: master 0, the level it had kept in Duotone.UnmuteVolume; unmute: back to that (50 if none)
void SaveSelect::toggleMute()
{
    auto& gc = inst->getGlobalConfig();
    const int now = masterVolume();
    if (now > 0)
    {
        gc.SetInt("Duotone.UnmuteVolume", now);
        setMasterVolume(0, true);
    }
    else
    {
        const int back = std::clamp(gc.GetInt("Duotone.UnmuteVolume"), 0, 100);
        setMasterVolume(back > 0 ? back : 50, true);
    }
}

// keys / controller: the slider in steps of 10, outlined for a moment
void SaveSelect::nudgeVolume(int dir)
{
    if (volume) static_cast<VolumeControl*>(volume)->flash.start();
    const int now = masterVolume();
    setMasterVolume(dir > 0 ? (now / 10 + 1) * 10 : (now + 9) / 10 * 10 - 10, true);
    QTimer::singleShot(950, volume, [v = volume]() { v->update(); });
}

bool SaveSelect::eventFilter(QObject* o, QEvent* e)
{
    if (o == parentWidget() && (e->type() == QEvent::Resize || e->type() == QEvent::Show)) fitParent();
    return QWidget::eventFilter(o, e);
}

void SaveSelect::step(int d)
{
    if (confirming) return;
    sel = (sel + d + Slots) % Slots;
    notice.clear();
    update();
}

SaveSelect::~SaveSelect()
{
    if (music) music->stopNow();
    if (saveConfig.isActive()) { saveConfig.stop(); Config::Save(); }
    delete kyurem;
}

void SaveSelect::play()
{
    if (confirming || picked) return;
    if (kyurem)
    {
        // the pick: Kyurem's flourish first (camera in, white), then on into the game
        picked = true;
        pickedAt.start();
        // his cry at the Settings page's master x effects volume (silent in muted test windows)
        auto& cfg = inst->getGlobalConfig();
        const float vol = getenv("IRON_MUTE") ? 0.f
            : std::clamp(cfg.GetInt("Duotone.MasterVolume"), 0, 100) / 100.f * std::clamp(cfg.GetInt("Duotone.EffectsVolume"), 0, 100) / 100.f;
        const float testVol = qEnvironmentVariableIsSet("IRON_KYUREM_CRY_VOL")   // (tests: the cry played quietly)
            ? qEnvironmentVariable("IRON_KYUREM_CRY_VOL").toFloat() : vol;
        // the music fades out with the push in, done before the white (2.2 s) and the game
        if (music) music->fadeOut(1700);
        Kyurem::StartPick(kyurem, [this]() { finishPlay(); }, testVol);
        update();
        return;
    }
    finishPlay();
}

void SaveSelect::finishPlay()
{
    timer.stop();
    // the music is over before the game boots (never over the game's own): after the pick's fade
    // it closes at once; without Kyurem (no pick flourish) a short tail so it doesn't click
    if (music)
    {
        if (kyurem) music->stopNow();
        else music->detachAndFade(300);
        music = nullptr;
    }
    // Kyurem's renderer goes (its OpenGL context and timer) once the game starts
    if (kyurem) { kyurem->deleteLater(); kyurem = nullptr; }
    QFile last(QString::fromStdString(romDir + "/" + QFileInfo(romPath).completeBaseName().toStdString() + ".lastslot" + inst->instanceFileSuffix()));
    if (last.open(QIODevice::WriteOnly | QIODevice::Truncate)) last.write(QByteArray::number(sel + 1) + "\n");
    emit chosen(sel + 1);
}

// the menus hidden or shown (they fade over ~0.25 s; uiAlpha eases in gamepad(), every frame)
void SaveSelect::toggleUi()
{
    if (picked) return;
    uiHidden = !uiHidden;
    if (volume) volume->update();
    update();
}

void SaveSelect::askDelete()
{
    if (!saves[sel].exists) return;
    confirming = true;
    update();
}

// "Delete": the save and its store files are renamed (<file>.deleted-<date>-<time>,
// PocketKeeper.h SaveFiles), so a slip can be undone by hand
void SaveSelect::doDelete()
{
    confirming = false;
    const QString path = QString::fromStdString(saves[sel].path);
    const QString to = path + ".deleted-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    notice = SaveFiles::Rename(path.toStdString(), to.toStdString())
                 ? QString("Save %1 deleted (kept as %2).").arg(sel + 1).arg(QFileInfo(to).fileName())
                 : QString("Couldn't delete save %1.").arg(sel + 1);
    reload();
    update();
}

void SaveSelect::gamepad()
{
    if (!isVisible()) return;
    if (picked) { if (volume) volume->hide(); update(); return; }   // the pick runs: no input, the cards fade (paintEvent)
    // the menus fading out / in (0.25 s)
    const float target = uiHidden ? 0.f : 1.f;
    if (uiAlpha != target)
    {
        uiAlpha = target > uiAlpha ? std::min(target, uiAlpha + 0.067f) : std::max(target, uiAlpha - 0.067f);
        update();
    }
    const unsigned mask = inst->ironInputMask() & 0xFFF;
    if (lastMask == 0x1000) lastMask = mask;
    const unsigned pressed = lastMask & ~mask;   // active low
    lastMask = mask;
    const unsigned held = ~mask & 0xFFF;
    if (pressed & BtnY) { toggleUi(); return; }                  // Y: hide / show the menus
    // the volume, also with the menus hidden: Select = mute, Left / Right = quieter / louder
    // (held: repeats); Left / Right still answer the delete question while it's up
    if (pressed & BtnSelect) { if (volume) static_cast<VolumeControl*>(volume)->flash.start(); toggleMute();
                               QTimer::singleShot(950, volume, [v = volume]() { v->update(); }); }
    if (!confirming)
    {
        const int vdir = (held & BtnLeft) ? -1 : (held & BtnRight) ? 1 : 0;
        if (pressed & (BtnLeft | BtnRight)) { nudgeVolume(vdir); volRepeatDir = vdir; volRepeatWait = 18; }
        else if (vdir && vdir == volRepeatDir && --volRepeatWait <= 0) { nudgeVolume(vdir); volRepeatWait = 8; }
        else if (!vdir) volRepeatDir = 0;
    }
    if (uiHidden) return;   // hidden: only Show, H or Y bring them back (the user takes screenshots)

    int dir = (held & BtnUp) ? -1 : (held & BtnDown) ? 1 : 0;
    if (pressed & (BtnUp | BtnDown)) { step(dir); repeatDir = dir; repeatWait = 18; }
    else if (dir && dir == repeatDir && --repeatWait <= 0) { step(dir); repeatWait = 5; }
    else if (!dir) repeatDir = 0;

    if (confirming)
    {
        if (pressed & (BtnLeft | BtnRight)) { confirmDelete = !confirmDelete; update(); }
        if (pressed & BtnB) { confirming = false; update(); }
        else if (pressed & BtnA) { if (confirmDelete) doDelete(); else { confirming = false; update(); } }
        return;
    }
    if (pressed & (BtnA | BtnStart)) play();
    else if (pressed & BtnX) { confirmDelete = false; askDelete(); }
}

void SaveSelect::keyPressEvent(QKeyEvent* e)
{
    if (picked) return;   // (the pick is running)
    if (inst->playsButton(e)) { QWidget::keyPressEvent(e); return; }   // the player's own keys: gamepad(), by way of the window
    if (e->key() == Qt::Key_H) { toggleUi(); e->accept(); return; }   // H: hide / show the menus
    // the volume (also with the menus hidden): M = mute, - / + = quieter / louder, Left / Right too
    if (e->key() == Qt::Key_M)
    {
        if (volume) static_cast<VolumeControl*>(volume)->flash.start();
        toggleMute();
        QTimer::singleShot(950, volume, [v = volume]() { v->update(); });
        e->accept();
        return;
    }
    if (e->key() == Qt::Key_Minus || e->key() == Qt::Key_Underscore) { nudgeVolume(-1); e->accept(); return; }
    if (e->key() == Qt::Key_Plus || e->key() == Qt::Key_Equal) { nudgeVolume(1); e->accept(); return; }
    if (!confirming && (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right))
    {
        nudgeVolume(e->key() == Qt::Key_Right ? 1 : -1);
        e->accept();
        return;
    }
    if (uiHidden) { QWidget::keyPressEvent(e); return; }             // hidden: other keys do nothing here
    switch (e->key())
    {
    case Qt::Key_Up: step(-1); break;
    case Qt::Key_Down: step(1); break;
    case Qt::Key_Left: case Qt::Key_Right:
        if (confirming) { confirmDelete = !confirmDelete; update(); }
        break;
    case Qt::Key_1: case Qt::Key_2: case Qt::Key_3: case Qt::Key_4: case Qt::Key_5: case Qt::Key_6:
        if (!confirming) { sel = e->key() - Qt::Key_1; notice.clear(); update(); }
        break;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space:
        if (confirming) { if (confirmDelete) doDelete(); else { confirming = false; update(); } }
        else play();
        break;
    case Qt::Key_Delete: case Qt::Key_Backspace:
        if (!confirming) { confirmDelete = false; askDelete(); }
        break;
    case Qt::Key_Escape:
        confirming = false;
        update();
        break;
    default:
        QWidget::keyPressEvent(e);
        return;
    }
    e->accept();
}

void SaveSelect::mousePressEvent(QMouseEvent* e)
{
    if (picked) return;   // (the pick is running)
    if (uiHidden) { e->accept(); return; }   // hidden: taps do nothing (only Show brings them back)
    pressedRow = -1;
    for (int i = 0; i < Slots; i++)
        if (rowRect[i].contains(e->position()))
        {
            pressedRow = i;
            pressedSelected = i == sel;
        }
    e->accept();
}

// a tap counts when the finger comes up where it went down: a slot picks it (tapping the picked
// one plays it), then the buttons
void SaveSelect::mouseReleaseEvent(QMouseEvent* e)
{
    if (picked) return;   // (the pick is running)
    if (uiHidden) { e->accept(); return; }
    const QPointF pt = e->position();
    if (confirming)
    {
        if (deleteRect.contains(pt)) doDelete();
        else if (keepRect.contains(pt)) { confirming = false; update(); }
        return;
    }
    if (pressedRow >= 0 && rowRect[pressedRow].contains(pt))
    {
        if (pressedSelected) play();
        else { sel = pressedRow; notice.clear(); update(); }
    }
    else if (playRect.contains(pt)) play();
    else if (deleteRect.contains(pt)) { confirmDelete = false; askDelete(); }
    pressedRow = -1;
}

void SaveSelect::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal W = width(), H = height();
    if (kyurem)   // him first, under everything (his next frame at this size)
    {
        Kyurem::SetSize(kyurem, (QSizeF(size()) * devicePixelRatioF()).toSize());
        Kyurem::Paint(kyurem, p, QRectF(rect()));
    }
    // after Play the cards fade out (0.3 s) so his face, which the camera closes in on, is seen;
    // the hide button fades them out and back in too
    if (kyurem)
    {
        qreal f = uiAlpha;
        if (picked) f *= 1.0 - std::min<qreal>(1.0, pickedAt.elapsed() / 300.0);
        if (f <= 0.0) return;
        p.setOpacity(f);
    }
    // a 640 x 360 canvas scaled to the window; upright (a phone held in portrait, 2026-11-25) a
    // 360 x 760 one: the header, the picked save's card, then the six saves under it. Clear of a
    // phone's camera cutout (TouchControls::FullArea).
    const bool upright = H > W;
    const qreal CW = upright ? 360 : 640, CH = upright ? 760 : 360;
    const QRectF area = TouchControls::PageArea(int(W), int(H));   // (a phone: clear of the cutout and the corners)
    const qreal s = std::min(area.width() / CW, area.height() / CH);
    const qreal ox = area.x() + (area.width() - CW * s) / 2, oy = area.y() + (area.height() - CH * s) / 2;
    auto R = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(ox + x * s, oy + y * s, w * s, h * s); };
    // (a phone: the menus' text rule, MenuStyle::FontPx: bigger, never under the minimum)
    auto font = [&](qreal u) {
        QFont f = p.font();
        const qreal px = TouchControls::PhoneLayout() ? std::max(MenuStyle::PhoneTextMin(), u * s * MenuStyle::PhoneTextScale()) : u * s;
        PanelStyle::SetGameFont(f, int(px + 0.5));
        return f;
    };
    const SaveInfo& cur = saves[sel];
    const QColor accent = !cur.valid ? EmptyColor : cur.gender ? GirlColor : BoyColor;

    // backdrop: the intro's dark checkered panel between two white lines, the blue band beyond them
    // (pink while a girl's save is picked)
    const qreal topY = H * 0.04, botY = H * 0.96;   // thin bands, the panel fills a tall window
    g_boxAlphaScale = kyurem ? 0.62f : 1.f;
    if (kyurem)
    {
        // over the 3D Kyurem: only a darkening where the save cards are, so he shows
        QLinearGradient dark(0, 0, upright ? 0 : W, upright ? H : 0);
        dark.setColorAt(0, QColor(0, 0, 0, upright ? 40 : 150));
        dark.setColorAt(upright ? 0.35 : 0.45, QColor(0, 0, 0, upright ? 30 : 60));
        dark.setColorAt(1, QColor(0, 0, 0, upright ? 160 : 90));
        p.fillRect(rect(), dark);
        static const bool only = qEnvironmentVariableIsSet("IRON_KYUREM_ONLY");   // (tests: the 3D view alone)
        if (only) return;
    }
    else
    {
        p.fillRect(rect(), QColor(26, 26, 28));
        qreal dpr = devicePixelRatioF();
        QSize need(int(W * dpr), int(H * dpr));
        if (checker.size() != need)
        {
            checker = QImage(need, QImage::Format_ARGB32_Premultiplied);
            checker.setDevicePixelRatio(dpr);
            QPainter cp(&checker);
            QImage tile(2, 2, QImage::Format_RGB32);
            tile.setPixel(0, 0, qRgb(37, 37, 40)); tile.setPixel(1, 1, qRgb(37, 37, 40));
            tile.setPixel(1, 0, qRgb(31, 31, 34)); tile.setPixel(0, 1, qRgb(31, 31, 34));
            QBrush b(tile);
            b.setTransform(QTransform::fromScale(15 * s, 15 * s));
            cp.fillRect(QRectF(0, 0, W, H), b);
            QLinearGradient shade(0, 0, 0, H);
            shade.setColorAt(0, QColor(40, 60, 110, 70));
            shade.setColorAt(0.3, QColor(0, 0, 0, 0));
            shade.setColorAt(1, QColor(0, 0, 0, 50));
            cp.fillRect(QRectF(0, 0, W, H), shade);
        }
        p.drawImage(QRectF(0, topY, W, botY - topY), checker, QRectF(0, topY * dpr, W * dpr, (botY - topY) * dpr));
    }
    // the bands: the Duotone board's dark header, with a hint of the save's colour
    const QColor tint = cur.valid && cur.gender ? GirlColor : BoyColor;
    auto mix = [](const QColor& a, const QColor& b, qreal t) {
        return QColor(int(a.red() + (b.red() - a.red()) * t), int(a.green() + (b.green() - a.green()) * t),
                      int(a.blue() + (b.blue() - a.blue()) * t));
    };
    const QColor bandHi = mix(PanelStyle::Duo::Panel, tint, 0.18);
    const QColor bandMid = PanelStyle::Duo::Bg;
    QLinearGradient band(0, 0, 0, topY);
    band.setColorAt(0, bandHi);
    band.setColorAt(1, bandMid);
    p.fillRect(QRectF(0, 0, W, topY), band);
    QLinearGradient band2(0, botY, 0, H);
    band2.setColorAt(0, bandMid);
    band2.setColorAt(1, bandHi);
    p.fillRect(QRectF(0, botY, W, H - botY), band2);
    p.setPen(QPen(QBrush(PanelStyle::DuoGradient(QRectF(0, 0, W, H))), std::max(2.0, 2.4 * s)));   // blue to pink
    p.drawLine(QPointF(0, topY), QPointF(W, topY));
    p.drawLine(QPointF(0, botY), QPointF(W, botY));

    // header: the logo, then the title and what the keys do
    qreal titleX = 24;
    if (!logo.isNull())
    {
        const qreal h = 50, w = h * logo.width() / logo.height();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(R(24, 17, w, h), logo);
        titleX = 24 + w + 14;
    }
    p.setFont(font(16));
    Shadow(p, R(titleX, 22, CW - 40 - titleX, 22), Qt::AlignLeft | Qt::AlignVCenter, "Choose a save");
    p.setFont(font(8));
#ifdef __ANDROID__
    const QString hint = upright ? "Tap a save, then tap it again to play" : "Tap a save to pick it, tap it again to play";
#else
    // (short: the volume + hide box sits right of its end, from x 446)
    const QString hint = kyurem ? "Up / Down: pick   A: play   X: delete   Y: hide   M: mute"
                                : "Up / Down: pick   A: play   X: delete   M: mute";
#endif
    Shadow(p, R(titleX, 46, CW - 40 - titleX, 16), Qt::AlignLeft | Qt::AlignVCenter, hint, TextGrey);

    // the saves
    const qreal listX = upright ? 12 : 24, listY = upright ? 342 + UprightDrop : 80, rowW = upright ? 336 : 216, rowH = upright ? 52 : 38,
                gap = upright ? 6 : 4;
    for (int i = 0; i < Slots; i++)
    {
        const SaveInfo& in = saves[i];
        const QRectF r = R(listX, listY + i * (rowH + gap), rowW, rowH);
        rowRect[i] = r;
        const bool on = i == sel;
        const QColor col = !in.valid ? EmptyColor : in.gender ? GirlColor : BoyColor;
        if (on)
        {
            QPainterPath glow;
            glow.addRoundedRect(r.adjusted(-2 * s, -2 * s, 2 * s, 2 * s), 9 * s, 9 * s);
            p.fillPath(glow, QColor(col.red(), col.green(), col.blue(), 70));
        }
        Box(p, r, on ? col.lighter(120) : PanelStyle::Duo::Line, s, on ? 225 : 190, on ? 2.0 : 1.2);
        // the slot number in a little tab of the player's colour
        const QRectF num(r.left() + 6 * s, r.top() + 7 * s, 22 * s, r.height() - 14 * s);
        QPainterPath np;
        np.addRoundedRect(num, 4 * s, 4 * s);
        p.fillPath(np, on ? col : col.darker(170));
        p.setFont(font(16));
        Shadow(p, num, Qt::AlignCenter, QString::number(i + 1));
        const qreal tx = num.right() + 8 * s;
        if (!in.valid)
        {
            p.setFont(font(11));
            Shadow(p, QRectF(tx, r.top() + 3 * s, r.right() - tx, 18 * s), Qt::AlignLeft | Qt::AlignVCenter,
                   in.exists ? "Empty (no game saved yet)" : "Empty", TextDim);
            p.setFont(font(8));
            Shadow(p, QRectF(tx, r.top() + 20 * s, r.right() - tx, 14 * s), Qt::AlignLeft | Qt::AlignVCenter, "New game", TextDim);
            continue;
        }
        p.setFont(font(11));
        Shadow(p, QRectF(tx, r.top() + 3 * s, 90 * s, 18 * s), Qt::AlignLeft | Qt::AlignVCenter, in.name);
        p.setFont(font(8));
        Shadow(p, QRectF(tx, r.top() + 20 * s, r.right() - tx - 6 * s, 14 * s), Qt::AlignLeft | Qt::AlignVCenter,
               place(in.zone) + "  ·  " + PlayTime(in), TextGrey);
        // the party's icons along the top right
        const qreal iw = 16 * s;
        qreal ix = r.right() - 6 * s - iw * in.party.size();
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        for (const SaveInfo::Mon& m : in.party)
        {
            const QImage img = GameData::MonIcon(m.egg ? 0 : m.species);
            if (!img.isNull()) p.drawImage(QRectF(ix, r.top() + 2 * s, iw, iw), img);
            ix += iw;
        }
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    }

    // the picked save in full
    const QRectF d = upright ? R(12, 80 + UprightDrop, 336, 248) : R(252, 80, 364, 248);
    Box(p, d, accent.lighter(115), s, 215, 1.8);
    // the volume + hide box above it (placeVolume) takes the box's colours
    if (volume && static_cast<VolumeControl*>(volume)->accent != accent)
    {
        static_cast<VolumeControl*>(volume)->accent = accent;
        volume->update();
    }
    playRect = deleteRect = keepRect = QRectF();
    const QRectF btnRow(d.left() + 12 * s, d.bottom() - 34 * s, d.width() - 24 * s, 24 * s);
    if (!cur.valid)
    {
        p.setFont(font(16));
        Shadow(p, QRectF(d.left(), d.top() + 60 * s, d.width(), 26 * s), Qt::AlignCenter, QString("Save %1 is empty").arg(sel + 1));
        p.setFont(font(8));
        Shadow(p, QRectF(d.left(), d.top() + 92 * s, d.width(), 16 * s), Qt::AlignCenter,
               "Start a new adventure here. Your other saves stay as they are.", TextGrey);
        playRect = QRectF(d.center().x() - 80 * s, btnRow.top(), 160 * s, btnRow.height());
        Cell(p, playRect, PanelStyle::Duo::Green, s, true);
        p.setFont(font(11));
        Shadow(p, playRect, Qt::AlignCenter, "New game");
        if (cur.exists && !confirming)
        {
            deleteRect = QRectF(btnRow.right() - 70 * s, btnRow.top(), 70 * s, btnRow.height());
            Cell(p, deleteRect, QColor(220, 90, 100), s, false);
            p.setFont(font(8));
            Shadow(p, deleteRect, Qt::AlignCenter, "Delete");
        }
    }
    else
    {
        // portrait
        const QRectF pr(d.left() + 12 * s, d.top() + 12 * s, 96 * s, 116 * s);
        QPainterPath pp;
        pp.addRoundedRect(pr, 6 * s, 6 * s);
        QLinearGradient pg(pr.topLeft(), pr.bottomLeft());
        pg.setColorAt(0, accent.darker(150));
        pg.setColorAt(1, QColor(16, 16, 22));
        p.fillPath(pp, pg);
        const qreal dpr = devicePixelRatioF();
        const QImage& img = portrait(cur.gender, QSize(int(pr.width() * dpr), int(pr.height() * dpr)));
        if (!img.isNull())
        {
            p.save();
            p.setClipPath(pp);
            // the box's own size (portrait() frames it), on the device pixel grid
            const qreal w = img.width() / dpr, h = img.height() / dpr;
            const qreal x = std::round(pr.left() * dpr) / dpr, y = std::round(pr.top() * dpr) / dpr;
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            p.drawImage(QRectF(x, y, w, h), img);
            p.restore();
        }
        p.setPen(QPen(accent.lighter(130), std::max(1.0, 1.2 * s)));
        p.drawPath(pp);

        // name and the facts
        const qreal tx = pr.right() + 12 * s, tw = d.right() - 12 * s - tx;
        p.setFont(font(16));
        Shadow(p, QRectF(tx, d.top() + 10 * s, tw, 22 * s), Qt::AlignLeft | Qt::AlignVCenter, cur.name);
        p.setFont(font(8));
        Shadow(p, QRectF(tx, d.top() + 10 * s, tw, 22 * s), Qt::AlignRight | Qt::AlignVCenter, QString("SAVE %1").arg(sel + 1), TextDim);
        // (the new-game settings: chosen once when the save was started, like a challenge setting)
        const QString rows[6][2] = {
            {"Place", place(cur.zone)},
            {"Play time", PlayTime(cur)},
            {"Money", QString::fromUtf8("₽") + QLocale(QLocale::English).toString(cur.money)},
            {QString::fromUtf8("Pokédex"), QString("%1 caught  ·  %2 seen").arg(cur.caught).arg(cur.seen)},
            {"Last saved", SavedWhen(cur.saved)},
            {"Settings", NewGameSetup::Describe(u16(cur.settings), true)}};
        p.setFont(font(8));
        for (int k = 0; k < 6; k++)
        {
            const QRectF lr(tx, d.top() + (36 + k * 13.5) * s, tw, 13 * s);
            Shadow(p, lr, Qt::AlignLeft | Qt::AlignVCenter, rows[k][0], TextDim);
            const QRectF vr = lr.adjusted(64 * s, 0, 0, 0);
            Shadow(p, vr, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(p.font()).elidedText(rows[k][1], Qt::ElideRight, int(vr.width())),
                   k == 5 && cur.settings & NewGameSetup::Known ? QColor(PanelStyle::Duo::Pink) : QColor(248, 248, 248));
        }
        // badges: eight gems, lit when won
        {
            const qreal by = d.top() + 119 * s, bd = 11 * s;
            Shadow(p, QRectF(tx, by - 2 * s, 64 * s, 14 * s), Qt::AlignLeft | Qt::AlignVCenter, "Badges", TextDim);
            for (int b = 0; b < 8; b++)
            {
                const QRectF g(tx + 64 * s + b * (bd + 4 * s), by, bd, bd);
                const bool won = cur.badges & (1 << b);
                QPainterPath gp;
                gp.moveTo(g.center().x(), g.top());
                gp.lineTo(g.right(), g.center().y());
                gp.lineTo(g.center().x(), g.bottom());
                gp.lineTo(g.left(), g.center().y());
                gp.closeSubpath();
                p.fillPath(gp, won ? BadgeColors[b] : QColor(46, 46, 56));
                p.setPen(QPen(won ? BadgeColors[b].lighter(150) : QColor(90, 90, 104), std::max(1.0, 1.0 * s)));
                p.drawPath(gp);
            }
        }
        // the party: 3 x 2 cells, icon, name, level
        const qreal py = d.top() + 136 * s, cw = (d.width() - 24 * s - 2 * 6 * s) / 3, ch = 32 * s;
        for (int k = 0; k < 6; k++)
        {
            const QRectF c(d.left() + 12 * s + (k % 3) * (cw + 6 * s), py + (k / 3) * (ch + 5 * s), cw, ch);
            QPainterPath cp;
            cp.addRoundedRect(c, 5 * s, 5 * s);
            p.fillPath(cp, QColor(255, 255, 255, k < (int)cur.party.size() ? 22 : 8));
            if (k >= (int)cur.party.size()) continue;
            const SaveInfo::Mon& m = cur.party[k];
            const QImage ic = GameData::MonIcon(m.egg ? 0 : m.species);
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            if (!ic.isNull()) p.drawImage(QRectF(c.left() + 1 * s, c.top(), ch, ch), ic);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            QString nm = m.egg ? "Egg" : !m.name.isEmpty() ? m.name : GameData::SpeciesName(m.species);
            if (nm.isEmpty()) nm = QString("#%1").arg(m.species);
            const qreal nx = c.left() + ch + 3 * s;
            p.setFont(font(8));
            Shadow(p, QRectF(nx, c.top() + 3 * s, c.right() - nx - 3 * s, 13 * s), Qt::AlignLeft | Qt::AlignVCenter, nm);
            if (!m.egg)
                Shadow(p, QRectF(nx, c.top() + 16 * s, c.right() - nx - 3 * s, 13 * s), Qt::AlignLeft | Qt::AlignVCenter,
                       QString("Lv. %1").arg(m.level), TextGrey);
        }
        if (cur.party.empty())
        {
            p.setFont(font(8));
            Shadow(p, QRectF(d.left(), py, d.width(), ch), Qt::AlignCenter, QString::fromUtf8("No Pokémon yet"), TextDim);
        }
        if (!confirming)
        {
            playRect = QRectF(btnRow.left(), btnRow.top(), btnRow.width() - 82 * s, btnRow.height());
            Cell(p, playRect, PanelStyle::Duo::Green, s, true);
            p.setFont(font(11));
            Shadow(p, playRect, Qt::AlignCenter, "Play");
            deleteRect = QRectF(btnRow.right() - 74 * s, btnRow.top(), 74 * s, btnRow.height());
            Cell(p, deleteRect, QColor(220, 90, 100), s, false);
            p.setFont(font(8));
            Shadow(p, deleteRect, Qt::AlignCenter, "Delete");
        }
    }
    if (confirming)
    {
        // "Delete this save?" over the buttons: Keep (picked first) / Delete
        p.setFont(font(8));
        Shadow(p, QRectF(btnRow.left(), btnRow.top() - 16 * s, btnRow.width(), 14 * s), Qt::AlignCenter,
               QString("Delete save %1? It's kept as a backup file.").arg(sel + 1), QColor(255, 190, 180));
        const qreal bw = (btnRow.width() - 8 * s) / 2;
        keepRect = QRectF(btnRow.left(), btnRow.top(), bw, btnRow.height());
        deleteRect = QRectF(btnRow.right() - bw, btnRow.top(), bw, btnRow.height());
        Cell(p, keepRect, PanelStyle::Duo::Line, s, !confirmDelete);
        Cell(p, deleteRect, QColor(220, 90, 100), s, confirmDelete);
        p.setFont(font(11));
        Shadow(p, keepRect, Qt::AlignCenter, "Keep it");
        Shadow(p, deleteRect, Qt::AlignCenter, "Delete");
    }
    if (!notice.isEmpty())
    {
        p.setFont(font(8));
        Shadow(p, upright ? R(12, listY + Slots * (rowH + gap) + 2, 336, 14) : R(252, 332, 364, 14), Qt::AlignCenter, notice, TextGrey);
    }
}

void VolumeControl::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    VolumePaint(p, *this, get());
}

