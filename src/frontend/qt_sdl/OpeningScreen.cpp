/*
    Duotone: the opening, an App screen. OpeningScreen.h says what and why.
*/
#include "OpeningScreen.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QJsonArray>

#include "EmuInstance.h"
#include "IronControl.h"
#include "IronDebug.h"
#include "LoadingScreen.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "Platform.h"
#include "TouchControls.h"

using namespace melonDS;

namespace
{
// DS buttons (AppButtons: active high)
const u32 BtnA = 1 << 0, BtnStart = 1 << 3, BtnRight = 1 << 4, BtnLeft = 1 << 5;
// the cards' sizes, as Map Studio's preview draws them (mapstudio/studio/src/cardpaint.rs), by
// the picture's shorter side: the main line, the small line, the logo's width, the veil behind
const qreal CardLine = 0.055, CardSmall = 0.022, CardLogo = 0.62, CardVeil = 0.38;
const qint64 FadeMs = 700;   // the cover fading into the game at the end (as the loading cover's)

// IRON_OPENING_SIZE=<w>x<h>: always drawn at this size, whatever paints it (tests: a headless
// window paints itself at its own small size between the test's shots); empty = follow the paints
QSize FixedSize()
{
    const QStringList sz = qEnvironmentVariable("IRON_OPENING_SIZE").split('x');
    if (sz.size() == 2 && sz[0].toInt() > 0 && sz[1].toInt() > 0) return QSize(sz[0].toInt(), sz[1].toInt());
    return QSize();
}

float EnvFloat(const char* name, float fallback)
{
    bool ok = false;
    const float v = qEnvironmentVariable(name).toFloat(&ok);
    return ok ? v : fallback;
}
}

OpeningScreen::OpeningScreen(AppShellHost& host, const LoadingScreen& loading) : host(host), loading(loading) {}

OpeningScreen::~OpeningScreen()
{
    // (the shell is going: only tell the view to end, nothing asked of the host)
    if (link)
    {
        QMutexLocker g(&link->lock);
        link->stop = true;
    }
}

QString OpeningScreen::play(const QString& name)
{
    if (name.isEmpty()) return "no file given";
    QString path = name;
    if (!QFileInfo(name).isAbsolute())
    {
        // the bundle's opening/ (beside shaders/), then a developer's checkout's src/opening/
        const QString base = QString::fromStdString(host.dataDir()) + "/..";
        const QString file = name.endsWith(".json") ? name : name + ".json";
        path.clear();
        for (const QString& dir : {base + "/opening/", base + "/src/opening/"})
            if (QFileInfo::exists(dir + file)) { path = QDir::cleanPath(dir + file); break; }
        if (path.isEmpty()) return QString("no opening/%1 or src/opening/%1 beside the ROM's folder").arg(file);
    }
    if (!QFileInfo::exists(path)) return "no such file: " + path;
    wantFile = std::move(path);
    return QString();
}

void OpeningScreen::stop()
{
    wantFile.clear();
    close(false);
}

void OpeningScreen::close(bool fade)
{
    if (!link) return;
    {
        QMutexLocker g(&link->lock);
        link->stop = true;
    }
    link.reset();
    if (fade && !image.isNull()) fadeClock.start();
    else image = QImage();
    cards.clear();
    actors.clear();
    cursor = 0;
    host.redraw();
}

void OpeningScreen::frame(const AppFrame& f)
{
    if (!envTried && !host.dataDir().empty())
    {
        envTried = true;
        const QString env = qEnvironmentVariable("IRON_OPENING_FILE");
        if (!env.isEmpty())
        {
            const QString err = play(env);
            if (!err.isEmpty()) Platform::Log(Platform::LogLevel::Error, "Opening: IRON_OPENING_FILE: %s\n", err.toUtf8().constData());
        }
    }
    auto* cart = f.nds ? f.nds->NDSCartSlot.GetCart() : nullptr;
    const u8* romNow = cart ? cart->GetROM() : nullptr;
    // asked for: started once the game runs (not under the loading cover, which is in front)
    if (!wantFile.isEmpty() && romNow && !loading.up())
    {
        close(false);
        QFile in(wantFile);
        if (!in.open(QIODevice::ReadOnly))
            Platform::Log(Platform::LogLevel::Error, "Opening: can't read %s\n", wantFile.toUtf8().constData());
        else
        {
            link = std::make_shared<Opening::Link>();
            link->rom = romNow;
            link->romLen = cart->GetROMLength();
            link->json = in.readAll();
            link->name = wantFile;
            link->shaderDir = QDir::cleanPath(QString::fromStdString(host.dataDir()) + "/../shaders");
            link->holdAt = EnvFloat("IRON_OPENING_AT", -1);
            link->fixedScale = EnvFloat("IRON_OPENING_SCALE", 0);
            fixedSize = FixedSize();
            link->pixels = fixedSize.isEmpty() ? QSize(1280, 720) : fixedSize;   // (until the first paint)
            file = wantFile;
            rom = romNow;
            fadeClock.invalidate();
            image = QImage();
            status = 0;
            phase = pick = error = QString();
            Opening::Start(link);
            IronDebug::Event(f.instance, "panel", "opening: %s", file.toUtf8().constData());
        }
        wantFile.clear();
        host.redraw();
    }
    if (!link)
    {
        if (musicOn && f.inst) f.inst->ironMusic.stopBgm(0.5f);   // (stopped by an act, a new ROM: its music fades)
        musicOn = false;
        return;
    }
    if (romNow != rom)   // the cart went away (a new ROM, a reset): its bytes may be gone
    {
        Platform::Log(Platform::LogLevel::Warn, "Opening: the ROM changed; stopped\n");
        close(false);
        return;
    }
    std::vector<Opening::Cue> cues;
    bool gone = false;
    {
        QMutexLocker g(&link->lock);
        link->gameSeconds += 1.0 / 60.0;
        link->gameClock = IronControl::IsRecording(f.instance) || qEnvironmentVariableIntValue("IRON_OPENING_GAMECLOCK") != 0;
        cues.swap(link->cues);
        status = link->status;
        error = link->error;
        phase = link->phase;
        pick = link->pick;
        gone = link->gone;
    }
    // the timeline's music, on the app's own account (the game's is held silent meanwhile)
    if (f.inst)
        for (const Opening::Cue& c : cues)
        {
            if (c.play)
            {
                musicOn = f.inst->ironMusic.playBgm(f.nds, c.seq.toStdString(), c.secs);
                if (!musicOn) Platform::Log(Platform::LogLevel::Warn, "Opening: no music %s\n", c.seq.toUtf8().constData());
            }
            else if (musicOn)
            {
                f.inst->ironMusic.stopBgm(c.secs);
                musicOn = false;
            }
        }
    const bool failed = status < 0 || gone;
    if (failed || phase == "done")
    {
        if (failed) IronDebug::Event(f.instance, "panel", "opening failed: %s", error.toUtf8().constData());
        if (musicOn && f.inst) f.inst->ironMusic.stopBgm(1.0f);
        musicOn = false;
        close(!failed);
        return;
    }
    if (phase == "choosing" && cursor == 0) cursor = 1;   // (the boy first: Left / Right move)
}

bool OpeningScreen::buttons(const AppFrame&, u32&, const AppButtons& b)
{
    if (!covers()) return false;
    if (b.pressed & BtnStart) skip();
    if (phase == "choosing" && pick.isEmpty())
    {
        if (b.pressed & (BtnLeft | BtnRight))
        {
            // the one to that side on screen (the boy and the girl stand where the timeline put them)
            const Opening::Actor* boy = nullptr;
            const Opening::Actor* girl = nullptr;
            for (const Opening::Actor& a : actors)
            {
                if (a.role == "boy") boy = &a;
                if (a.role == "girl") girl = &a;
            }
            const bool boyLeft = !boy || !girl || boy->rect.center().x() <= girl->rect.center().x();
            cursor = ((b.pressed & BtnLeft) != 0) == boyLeft ? 1 : 2;
            host.redraw();
        }
        if ((b.pressed & BtnA) && cursor) choose(cursor);
    }
    return true;   // every button is the opening's (the game gets none)
}

void OpeningScreen::skip()
{
    if (!link) return;
    QMutexLocker g(&link->lock);
    link->skipAsked = true;
}

void OpeningScreen::choose(int who)
{
    if (!link) return;
    cursor = who;
    QMutexLocker g(&link->lock);
    link->pickAsked = who;
}

bool OpeningScreen::visible() const
{
    return link || fading();
}

QRectF OpeningScreen::toWindow(const QRectF& r) const
{
    return QRectF(fitOffset + r.topLeft() * fitScale, r.size() * fitScale);
}

// The picture's fit in this paint (as paintPicture places it); a window paint keeps it for taps
// and the state's rects
void OpeningScreen::fit(const AppView& v)
{
    if (pictureSize.isEmpty()) return;
    const qreal k = std::max(v.winW / qreal(pictureSize.width()), v.winH / qreal(pictureSize.height()));
    paintScale = k;
    paintOffset = QPointF((v.winW - pictureSize.width() * k) / 2, (v.winH - pictureSize.height() * k) / 2);
    if (v.keeps()) { fitScale = paintScale; fitOffset = paintOffset; }
}

int OpeningScreen::actorAt(QPoint at) const
{
    for (const Opening::Actor& a : actors)
    {
        if (a.role != "boy" && a.role != "girl") continue;
        const QRectF r = toWindow(a.rect);
        const qreal grow = std::max<qreal>(12, r.width() * 0.25);   // (a finger is wider than a sprite)
        if (r.adjusted(-grow, -grow, grow, grow).contains(at)) return a.role == "boy" ? 1 : 2;
    }
    return 0;
}

bool OpeningScreen::press(QPoint at)
{
    if (!covers()) return false;
    if (skipRect.contains(at)) skip();
    else if (phase == "choosing" && pick.isEmpty())
        if (const int who = actorAt(at)) choose(who);
    return true;
}

void OpeningScreen::paint(QPainter& p, const AppView& v)
{
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    const QSize px(std::max(1, int(v.winW * dpr)), std::max(1, int(v.winH * dpr)));
    if (fading())
    {
        const qreal k = fadeClock.elapsed() / double(FadeMs);
        if (k >= 1) { fadeClock.invalidate(); image = QImage(); return; }
        paintPicture(p, v, image, 1 - k * k * (3 - 2 * k));
        return;
    }
    if (!link) return;
    {
        // the size to draw at: IRON_OPENING_SIZE's; else a recording's while it runs (its paints
        // come every other frame), else the window's. A test's shot (another size) asks nothing:
        // it shows the picture drawn for the window, fitted
        QMutexLocker g(&link->lock);
        if (v.picture == AppPicture::Recording) { recordSize = px; recordSeen.start(); }
        if (!fixedSize.isEmpty()) link->pixels = fixedSize;
        else if (v.picture == AppPicture::Recording || (recordSeen.isValid() && recordSeen.elapsed() < 500)) link->pixels = recordSize;
        else if (v.keeps()) link->pixels = px;
        image = link->image;
        cards = link->cards;
        actors = link->actors;
        pictureSize = link->image.size();
        status = link->status;
        phase = link->phase;
        pick = link->pick;
    }
    if (image.isNull())
    {
        // loading (~0.1 s on a Mac): the Duotone dark with the spinner, as the loading cover
        p.fillRect(QRect(0, 0, v.winW, v.winH), PanelStyle::Duo::Bg);
        const int m = std::min(v.winW, v.winH);
        PanelStyle::Spinner(p, QPointF(v.winW / 2.0, v.winH / 2.0), m * 0.035);
        return;
    }
    fit(v);
    paintPicture(p, v, image, 1.0);
    paintCards(p, v);
    paintChoice(p, v);
    paintSkip(p, v);
}

// The picture fills the window, its shape kept (cut at the sides or the top and bottom if a
// recording's shape differs for a moment)
void OpeningScreen::paintPicture(QPainter& p, const AppView& v, const QImage& img, qreal opacity)
{
    if (img.isNull()) return;
    const qreal k = std::max(v.winW / qreal(img.width()), v.winH / qreal(img.height()));
    const QPointF at((v.winW - img.width() * k) / 2, (v.winH - img.height() * k) / 2);
    p.save();
    p.setOpacity(opacity);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(at, QSizeF(img.width() * k, img.height() * k)), img);
    p.restore();
}

// The title cards (the words from the library: flyview's cards), in our font, over a veil
void OpeningScreen::paintCards(QPainter& p, const AppView& v)
{
    if (cards.empty()) return;
    const QRectF a = v.area;
    const qreal m = std::min(a.width(), a.height());
    for (const Opening::Card& c : cards)
    {
        if (c.opacity <= 0.f) continue;
        p.save();
        p.setOpacity(c.opacity);
        QColor veil = PanelStyle::Duo::Edge;
        veil.setAlphaF(CardVeil);
        p.fillRect(QRect(0, 0, v.winW, v.winH), veil);
        if (c.kind == "logo")
        {
            if (!logoTried)
            {
                logoTried = true;
                const QDir dir(QString::fromStdString(host.dataDir() + "/../assets/logos"));
                for (const QString& f : PanelStyle::LogoFiles(dir))
                    if (logo.load(dir.filePath(f))) break;
            }
            if (!logo.isNull())
            {
                const qreal w = std::min(m * CardLogo, a.width() * 0.9), h = w * logo.height() / logo.width();
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.drawImage(QRectF(a.center().x() - w / 2, a.center().y() - h / 2, w, h), logo);
                p.restore();
                continue;
            }
        }
        QFont font = p.font();
        const int linePx = std::max(PanelStyle::MinTextPx(14), int(m * CardLine));
        const int smallPx = std::max(PanelStyle::MinTextPx(9), int(m * CardSmall));
        PanelStyle::SetGameFont(font, linePx);
        p.setFont(font);
        qreal y = a.center().y() - (c.small.isEmpty() ? 0 : smallPx);
        const QRect line(int(a.x()), int(y - linePx), int(a.width()), linePx * 2);
        PanelStyle::OutlinedText(p, line, Qt::AlignCenter, c.line, PanelStyle::Duo::Pastel, PanelStyle::Duo::Edge);
        if (!c.small.isEmpty())
        {
            PanelStyle::SetGameFont(font, smallPx);
            p.setFont(font);
            const QRect small(int(a.x() + a.width() * 0.05), int(y + linePx * 0.95 - smallPx), int(a.width() * 0.9), smallPx * 3);
            PanelStyle::OutlinedText(p, small, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, c.small,
                                     PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
        }
        p.restore();
    }
}

// The choice: both characters lit, the one the cursor is on with the selection (DuoHighlight),
// the other with the panel's line; once picked, only the picked one
void OpeningScreen::paintChoice(QPainter& p, const AppView& v)
{
    if (phase != "choosing" && pick.isEmpty()) return;
    const qreal m = std::min(v.area.width(), v.area.height());
    for (const Opening::Actor& a : actors)
    {
        const int who = a.role == "boy" ? 1 : a.role == "girl" ? 2 : 0;
        if (!who) continue;
        const bool on = pick.isEmpty() ? cursor == who : pick == a.role;
        if (!pick.isEmpty() && !on) continue;
        const qreal pad = std::max<qreal>(6, m * 0.012);
        const QRectF r = QRectF(paintOffset + a.rect.topLeft() * paintScale, a.rect.size() * paintScale).adjusted(-pad, -pad, pad, pad);
        if (on)
            PanelStyle::DuoHighlight(p, r, pad * 1.5, std::max<qreal>(3, m * 0.006));
        else
        {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(PanelStyle::Duo::Line, std::max<qreal>(2, m * 0.004)));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r, pad * 1.5, pad * 1.5);
            p.restore();
        }
    }
    if (!pick.isEmpty()) return;
    // the question, on a card at the bottom of the area (Juniper no longer asks it)
    QFont font = p.font();
    const int px = std::max(PanelStyle::MinTextPx(12), int(m * 0.045));
    PanelStyle::SetGameFont(font, px);
    p.setFont(font);
    const QString ask = "Pick your character";
    const qreal w = std::min(v.area.width() * 0.9, QFontMetricsF(font).horizontalAdvance(ask) + px * 2.0), h = px * 2.0;
    const QRectF card(v.area.center().x() - w / 2, v.area.bottom() - h - m * 0.04, w, h);
    PanelStyle::DuoCard(p, card, h * 0.3);
    PanelStyle::OutlinedText(p, card.toRect(), Qt::AlignCenter, ask, PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
}

// A phone has no Start key under the cover (its on-screen buttons are hidden): a Skip button in the
// area's corner while the flight plays
void OpeningScreen::paintSkip(QPainter& p, const AppView& v)
{
    if (v.keeps()) skipRect = QRect();
    if (!v.phone || phase != "playing") return;
    const qreal m = std::min(v.area.width(), v.area.height());
    QFont font = p.font();
    const int px = std::max(PanelStyle::MinTextPx(12), int(m * 0.04));
    PanelStyle::SetGameFont(font, px);
    p.setFont(font);
    const QString word = "Skip";
    const int w = int(QFontMetricsF(font).horizontalAdvance(word) + px * 2.2), h = int(px * 2.0);
    const QRect r(int(v.area.right() - w - m * 0.03), int(v.area.bottom() - h - m * 0.03), w, h);
    PanelStyle::GameButton(p, r, PanelStyle::Duo::Blue, h * 0.3);
    PanelStyle::OutlinedText(p, r, Qt::AlignCenter, word, PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
    if (v.keeps()) skipRect = r;
}

QJsonObject OpeningScreen::state() const
{
    QJsonObject o{{"up", link != nullptr}, {"fading", fading()}, {"file", file}};
    if (!link) return o;
    QMutexLocker g(&link->lock);
    static const char* statuses[3] = {"failed", "loading", "playing"};
    o["status"] = statuses[std::clamp(link->status + 1, 0, 2)];
    o["progress"] = link->progress;
    o["error"] = link->error;
    o["t"] = link->t;
    o["phase"] = link->phase;
    o["pick"] = link->pick.isEmpty() ? QJsonValue() : QJsonValue(link->pick);
    o["choice"] = cursor == 1 ? QJsonValue("boy") : cursor == 2 ? QJsonValue("girl") : QJsonValue();
    o["skip"] = link->skip;
    o["end"] = link->end < 0 ? QJsonValue() : QJsonValue(link->end);
    o["duration"] = link->duration;
    QJsonArray cs, as;
    for (const Opening::Card& c : link->cards)
        cs.append(QJsonObject{{"kind", c.kind}, {"opacity", c.opacity}, {"line", c.line}, {"small", c.small}});
    for (const Opening::Actor& a : link->actors)
    {
        const QRectF r = toWindow(a.rect);
        as.append(QJsonObject{{"id", a.id}, {"role", a.role}, {"who", a.who},
                              {"rect", QJsonArray{r.x(), r.y(), r.width(), r.height()}}});
    }
    o["cards"] = cs;
    o["actors"] = as;
    o["draw_ms"] = link->drawMs;
    o["every_ms"] = link->everyMs;
    o["size"] = QJsonArray{link->image.width(), link->image.height()};
    o["scale"] = link->scale;
    o["frames"] = link->frames;
    o["draw_errors"] = link->drawErrors;
    o["gl"] = link->gl;
    o["music"] = musicOn;
    o["skip_button"] = skipRect.isEmpty() ? QJsonValue() : QJsonValue(QJsonArray{skipRect.x(), skipRect.y(), skipRect.width(), skipRect.height()});
    return o;
}

QString OpeningScreen::act(const QJsonObject& args)
{
    const QString a = args["act"].toString();
    if (a == "play") return play(args["file"].toString("prologue"));
    if (a == "stop") { stop(); return QString(); }
    if (!link) return "no opening is playing";
    if (a == "skip") { skip(); return QString(); }
    if (a == "hold")   // tests: hold the moment t (seconds; -1 = play on from there), as IRON_OPENING_AT
    {
        QMutexLocker g(&link->lock);
        link->holdAt = float(args["t"].toDouble(-1));
        return QString();
    }
    if (a == "pick")
    {
        const QString who = args["who"].toString();
        if (who != "boy" && who != "girl") return "pick: who = boy or girl";
        if (phase != "choosing") return "pick: not at the choice (phase " + phase + ")";
        choose(who == "boy" ? 1 : 2);
        return QString();
    }
    return QString("the opening has no act '%1' (play, skip, pick, hold, stop)").arg(a);
}
