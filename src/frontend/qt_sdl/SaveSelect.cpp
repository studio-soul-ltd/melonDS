// Duotone: the save screen before the game boots (see SaveSelect.h).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <QCoreApplication>
#include <QKeySequence>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMainWindow>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QTextStream>
#include <QWheelEvent>

#include "SaveSelect.h"
#include "SaveSelectLook.h"
#include "SaveSelectParts.h"
#include "SaveSelectScript.h"
#include "Config.h"
#include "KyuremView.h"
#include "MovingParts.h"
#include "IronSaveMusic.h"
#include "EmuInstance.h"
#include "PanelStyle.h"
#include "GameData.h"
#include "NewGameSetup.h"
#include "PocketKeeper.h"
#include "PokeSprite.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;
using namespace SaveSelectParts;

namespace
{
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

u16 Rd16(const QByteArray& d, int o) { u16 v; memcpy(&v, d.constData() + o, 2); return v; }
u32 Rd32(const QByteArray& d, int o) { u32 v; memcpy(&v, d.constData() + o, 4); return v; }

int PopCount(const QByteArray& d, int o, int n)
{
    int c = 0;
    for (int i = 0; i < n; i++) c += __builtin_popcount((u8)d[o + i]);
    return c;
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
    // the volume + hide box (VolumeControl: SaveSelectParts.h): always there, also with the menus hidden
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
    chooseLook();
    SaveSelectScript::Start(this);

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
    if (art) update();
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
    volumeChanged();
    const int now = masterVolume();
    setMasterVolume(dir > 0 ? (now / 10 + 1) * 10 : (now + 9) / 10 * 10 - 10, true);
}

// The volume was changed by a key: it stands out for a moment
void SaveSelect::volumeChanged()
{
    volumeUsed.start();
    if (volume) static_cast<VolumeControl*>(volume)->flash.start();
    QTimer::singleShot(950, this, [this]() { update(); if (volume) volume->update(); });
}

bool SaveSelect::eventFilter(QObject* o, QEvent* e)
{
    if (o == parentWidget() && (e->type() == QEvent::Resize || e->type() == QEvent::Show)) fitParent();
    return QWidget::eventFilter(o, e);
}

void SaveSelect::step(int d)
{
    if (confirming) return;
    pick((sel + d + Slots) % Slots);
}

void SaveSelect::pick(int save)
{
    sel = save;
    list.show(save);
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
        const bool phone = TouchControls::PhoneLayout();
        const bool shownAfter = UiLook::For(UiLook::Screen::NewGame, phone) || UiLook::For(UiLook::Screen::Picker, phone);
        Kyurem::StartPick(kyurem, [this]() { finishPlay(); }, testVol, shownAfter);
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

// The same save as when it was read: not one that was put in its place meanwhile (a synced folder, a copy by hand)
static bool Same(const SaveInfo& a, const SaveInfo& b)
{
    return a.exists == b.exists && a.valid == b.valid && a.name == b.name && a.saved == b.saved && a.hours == b.hours && a.minutes == b.minutes && a.money == b.money;
}

void SaveSelect::askDelete()
{
    saves[sel] = Read(saves[sel].path, sel + 1);   // (the question is about the file as it is now)
    update();
    if (!saves[sel].exists) return;
    confirming = true;
    turnedAt.start();
}

void SaveSelect::keepSave()
{
    confirming = false;
    turnedAt.start();
    update();
}

// "Delete": the save and its store files are renamed (<file>.deleted-<date>-<time>,
// PocketKeeper.h SaveFiles), so a slip can be undone by hand
void SaveSelect::doDelete()
{
    keepSave();   // (the question is over, whatever becomes of it)
    if (!Same(Read(saves[sel].path, sel + 1), saves[sel]))
    {
        notice = QString("Save %1 was changed meanwhile, so it wasn't deleted.").arg(sel + 1);
        reload();
        return;
    }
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
    chooseLook();
    if (picked) { if (volume) volume->hide(); update(); return; }   // the pick runs: no input, the cards fade (paintEvent)
    // the menus fading out / in (0.25 s)
    const float target = uiHidden ? 0.f : 1.f;
    if (uiAlpha != target)
    {
        uiAlpha = target > uiAlpha ? std::min(target, uiAlpha + 0.067f) : std::max(target, uiAlpha - 0.067f);
        update();
    }
    const unsigned mask = inst->ironInputMask() & ~(script ? script->pad : 0u) & 0xFFF;
    if (lastMask == 0x1000) lastMask = mask;
    const unsigned pressed = lastMask & ~mask;   // active low
    lastMask = mask;
    const unsigned held = ~mask & 0xFFF;
    if (pressed & BtnY) { toggleUi(); return; }                  // Y: hide / show the menus
    // the volume, also with the menus hidden: Select = mute, Left / Right = quieter / louder
    // (held: repeats); Left / Right still answer the delete question while it's up
    if (pressed & BtnSelect) { volumeChanged(); toggleMute(); }
    if (!confirming)
    {
        const int vdir = (held & BtnLeft) ? -1 : (held & BtnRight) ? 1 : 0;
        if (pressed & (BtnLeft | BtnRight)) { nudgeVolume(vdir); volRepeatDir = vdir; volRepeatWait = 18; }
        else if (vdir && vdir == volRepeatDir && --volRepeatWait <= 0) { nudgeVolume(vdir); volRepeatWait = 8; }
        else if (!vdir) volRepeatDir = 0;
    }
    // (another stick than the one that walks: it scrolls the list and picks nothing)
    if (art && !uiHidden && !confirming && list.stick(script && script->push != 0 ? script->push : inst->ironScroll, QDateTime::currentMSecsSinceEpoch())) update();
    if (art && (list.moving() || MovingParts::Any())) update();   // (its sign's arrow bobs)
    if (uiHidden) return;   // hidden: only Show, H or Y bring them back (the user takes screenshots)

    int dir = (held & BtnUp) ? -1 : (held & BtnDown) ? 1 : 0;
    if (pressed & (BtnUp | BtnDown)) { step(dir); repeatDir = dir; repeatWait = 18; }
    else if (dir && dir == repeatDir && --repeatWait <= 0) { step(dir); repeatWait = 5; }
    else if (!dir) repeatDir = 0;

    if (confirming)
    {
        if (pressed & (BtnLeft | BtnRight)) { confirmDelete = !confirmDelete; update(); }
        if (pressed & BtnB) keepSave();
        else if (pressed & BtnA) { if (confirmDelete) doDelete(); else keepSave(); }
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
        volumeChanged();
        toggleMute();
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
    const bool enter = e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Space;
    if (enter && e->isAutoRepeat()) { e->accept(); return; }         // (held since it answered the question: it doesn't play too)
    switch (e->key())
    {
    case Qt::Key_Up: step(-1); break;
    case Qt::Key_Down: step(1); break;
    case Qt::Key_Left: case Qt::Key_Right:
        if (confirming) { confirmDelete = !confirmDelete; update(); }
        break;
    case Qt::Key_1: case Qt::Key_2: case Qt::Key_3: case Qt::Key_4: case Qt::Key_5: case Qt::Key_6:
        if (!confirming) pick(e->key() - Qt::Key_1);
        break;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space:
        if (confirming) { if (confirmDelete) doDelete(); else keepSave(); }
        else play();
        break;
    case Qt::Key_Delete: case Qt::Key_Backspace:
        if (!confirming) { confirmDelete = false; askDelete(); }
        break;
    case Qt::Key_Escape:
        if (confirming) keepSave();
        break;
    default:
        QWidget::keyPressEvent(e);
        return;
    }
    e->accept();
}

// Today's volume box is a widget of its own (SaveSelectParts.h) and takes its touches itself; in the new
// look it is a part of the page
void SaveSelect::mousePressEvent(QMouseEvent* e)
{
    e->accept();
    if (picked) return;   // (the pick is running)
    const QPointF at = e->position();
    selWas = sel;
    if (!art)
    {
        pressed = nameAt(at);
        if (tooSoon(pressed)) pressed.clear();
        return;
    }
    targets.press(at);
    if (tooSoon(targets.pressed())) targets.lost();
    sliding = targets.pressed() == SaveNames::Volume;
    if (sliding) setMasterVolume(SaveLook::LevelAt(targets.rect(SaveNames::Volume), at), false);
    else if (!confirming && !uiHidden && list.maxTop() > 0) list.press(at, listAt);
    update();
}

void SaveSelect::mouseMoveEvent(QMouseEvent* e)
{
    e->accept();
    if (!art || picked) return;
    if (sliding) setMasterVolume(SaveLook::LevelAt(targets.rect(SaveNames::Volume), e->position()), false);
    else
    {
        targets.drag(e->position());
        if (list.drag(e->position())) targets.lost();   // (it scrolls: no tap any more)
    }
    update();
}

// The volume and HIDE stay where they are: they always answer
bool SaveSelect::tooSoon(const QString& name) const
{
    return justTurned() && name != SaveNames::Mute && name != SaveNames::Volume && name != SaveNames::Hide;
}

// a tap counts when the finger comes up where it went down: a slot picks it (tapping the picked
// one plays it), then the buttons
void SaveSelect::mouseReleaseEvent(QMouseEvent* e)
{
    e->accept();
    const QPointF at = e->position();
    const QString was = std::exchange(pressed, QString());
    if (picked) { targets.lost(); list.letGo(); sliding = false; return; }
    if (!art)
    {
        if (nameAt(at) == was) act(was, selWas);
        return;
    }
    const bool taken = at.x() < 0 || at.y() < 0;   // (the touch was taken away)
    if (std::exchange(sliding, false))
    {
        setMasterVolume(taken ? masterVolume() : SaveLook::LevelAt(targets.rect(SaveNames::Volume), at), true);
        targets.lost();
    }
    else if (taken) { targets.lost(); list.letGo(); }
    else if (list.lift(at)) targets.lost();
    else act(targets.lift(at), selWas);
    update();
}

void SaveSelect::wheelEvent(QWheelEvent* e)
{
    e->accept();
    if (!art || picked || confirming || uiHidden || !e->angleDelta().y()) return;
    list.wheel(e->angleDelta().y() > 0 ? -1 : 1);
    update();
}

void SaveSelect::paintEvent(QPaintEvent*)
{
    if (script) script->paints++;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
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
        if (art) { paintLook(p, size(), f, true); return; }
        if (f <= 0.0) return;
        p.setOpacity(f);
    }
    if (art) { paintLook(p, size(), 1, true); return; }
    paintScreen(p);
}

void VolumeControl::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    VolumePaint(p, *this, get());
}
