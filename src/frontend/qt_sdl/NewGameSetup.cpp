/*
    Duotone: the new-game setup page (see NewGameSetup.h). GPL-3.0, like melonDS.
*/
#include "NewGameSetup.h"

#include <QFontMetrics>
#include <QJsonArray>
#include <algorithm>
#include <cstring>

#include "NDS.h"
#include "PanelStyle.h"
#include "TouchControls.h"
#include "MenuScreens.h"

using namespace melonDS;
using namespace PanelStyle;

namespace
{
// The game's mailbox (src/code/save/new_game.cpp NewGameMailbox, 0x30 bytes; keep equal)
constexpr u32 MagicA = 0x4E4F5249, MagicB = 0x4757454E;   // "IRON" "NEWG"
constexpr u32 OffVersion = 0x08, OffSelf = 0x0C, OffState = 0x10, OffAttach = 0x18, OffAnswer = 0x1C;
constexpr u32 OffPicks = 0x28, OffSkipIntro = 0x2C;   // version 2 (2026-12-02): the Veteran's picks; the skip-intro boot
constexpr u32 Version = 2;
constexpr u32 StateAsk = 1, StateShown = 2;
// where the module lives: PMC's pool at the top of main RAM (224 KB, docs/SAVE_BLOCK.md "Memory"),
// so the top 512 KB are searched every other frame and the whole of RAM now and then
constexpr u32 TopScan = 512 * 1024;

// The canvas (scaled to fit): sideways, or upright on a phone held that way
constexpr qreal LandW = 1024, LandH = 576, UpW = 360, UpH = 760;

bool PhoneLayoutNG()
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    return true;
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone;
#endif
}

struct Feature { const char* key; const char* name; const char* shortName; const char* on; const char* off; };
// The words for each feature: its name in the list, and the explanation box's sentence for it
// on / off (the user: "a short line per feature saying what turning it off does")
const Feature Features[NewGameSetup::Features] = {
    {"affixes", "Affixes and rarity", "Affixes",
     "Wild Pokémon can be Trained, Gifted, Champion or Legendary, each with its own affixes.",
     "Every Pokémon is plain: no rarity, no affixes."},
    {"level_cap", "Level cap", "Level cap",
     "Your Pokémon stop at the next Gym Leader's highest level.",
     "No level cap: EXP and Rare Candies work at any level."},
    {"numbers", "Battle panel numbers", "Numbers",
     "The battle panel shows damage ranges, effectiveness and the field.",
     "The battle panel keeps its buttons and HP boxes, no numbers."},
    {"pick_four", "Pick four", "Pick four",
     "Leaders pick four of their six after seeing your team.",
     "Leaders battle with their whole team, no team preview."},
};
struct PresetWords { const char* key; const char* name; const char* line; };
// How the story starts (2026-12-02, src/events/new_game_start.py) and the Veteran's picks
const PresetWords ModeText[3] = {
    {"story", "The story", "Everything from the start: your mum's call from Professor Juniper, Aspertia and Bianca."},
    {"house", "Skip the intro", "No opening and no phone call: you start at home, free to go and find Bianca."},
    {"veteran", "Veteran", "Pick your first Pokémon and Bianca's partner here. You start on Route 19 after Bianca's "
                "Poké Ball lesson, with the Pokédex, Running Shoes, Poké Balls and the Town Map."},
};
struct Pick { const char* key; const char* name; QColor colour; };
const Pick Starters[3] = {{"snivy", "Snivy", QColor(120, 200, 80)}, {"tepig", "Tepig", QColor(240, 128, 48)},
                          {"oshawott", "Oshawott", QColor(104, 144, 240)}};
const Pick Partners[3] = {{"scraggy", "Scraggy", QColor(192, 48, 40)}, {"mienfoo", "Mienfoo", QColor(220, 170, 70)},
                          {"cleffa", "Cleffa", QColor(238, 153, 172)}};

const PresetWords PresetText[3] = {
    {"duotone", "Duotone", "Everything on. The way the game is meant to be played."},
    {"black2", "Closer to Black 2", "All four off. Duotone's world, the original game's rules."},
    {"custom", "Custom", "Pick each one yourself."},
};

u32 Rd32(NDS* nds, u32 a) { u32 v; std::memcpy(&v, nds->MainRAM + (a & nds->MainRAMMask), 4); return v; }
u16 Rd16(NDS* nds, u32 a) { u16 v; std::memcpy(&v, nds->MainRAM + (a & nds->MainRAMMask), 2); return v; }
void Wr32(NDS* nds, u32 a, u32 v) { std::memcpy(nds->MainRAM + (a & nds->MainRAMMask), &v, 4); }
bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }

bool Live(NDS* nds, u32 a)
{
    return Rd32(nds, a) == MagicA && Rd32(nds, a + 4) == MagicB && Rd32(nds, a + OffSelf) == a
        && Rd32(nds, a + OffVersion) >= 1 && Rd32(nds, a + OffVersion) <= Version;   // (1: no picks, never skip-intro; spare words were 0)
}

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }

struct Canvas
{
    QPointF o; qreal s = 1;
    QRectF r(qreal x, qreal y, qreal w, qreal h) const { return QRectF(o.x() + x * s, o.y() + y * s, w * s, h * s); }
};

// the pixel font at `px` canvas units with a faint shadow, in device pixels (PanelStyle::DeviceScale)
void Text(QPainter& p, const QRectF& r, int flags, const QString& s, qreal px, qreal scale, const QColor& c)
{
    const qreal d = DeviceScale(p);
    // (a phone: the menus' text rule, MenuStyle::FontPx: bigger, never under the minimum)
    const qreal size = PhoneLayoutNG() ? std::max(MenuStyle::PhoneTextMin(), px * scale * MenuStyle::PhoneTextScale()) : px * scale;
    const QFont f = DeviceGameFont(p, size, d);
    const QRectF rd(r.x() * d, r.y() * d, r.width() * d, r.height() * d);
    const QString t = flags & Qt::TextWordWrap ? s : QFontMetrics(f).elidedText(s, Qt::ElideRight, int(rd.width()));
    const qreal sh = std::round(std::max<qreal>(1, scale * 0.8) * d);
    p.save();
    p.scale(1 / d, 1 / d);
    p.setFont(f);
    p.setPen(QColor(0, 0, 0, 150));
    p.drawText(rd.translated(sh, sh), flags, t);
    p.setPen(c);
    p.drawText(rd, flags, t);
    p.restore();
}

// an on / off switch: a rounded track (green when on), the knob at that end, ON / OFF on the track
void Switch(QPainter& p, const QRectF& r, bool on, qreal s)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(on ? Duo::Green.lighter(115) : Duo::Line, std::max<qreal>(1.5, 1.5 * s)));
    p.setBrush(on ? Duo::Green.darker(170) : Duo::Card2);
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    const qreal k = r.height() - 6 * s;
    const QRectF knob(on ? r.right() - 3 * s - k : r.x() + 3 * s, r.y() + 3 * s, k, k);
    p.setPen(QPen(Duo::Edge, std::max<qreal>(1, s)));
    p.setBrush(on ? Duo::Green : Duo::Dim);
    p.drawEllipse(knob);
    p.restore();
    const QRectF label = on ? QRectF(r.x() + 6 * s, r.y(), r.width() - k - 12 * s, r.height())
                            : QRectF(knob.right() + 3 * s, r.y(), r.right() - knob.right() - 9 * s, r.height());
    Text(p, label, Qt::AlignCenter, on ? "ON" : "OFF", r.height() / s * 0.5, s, on ? Duo::Text : Duo::Dim);
}
}

// ---- the save's settings ----

namespace
{
// The save block's mailbox (src/code/save/save_block.cpp SaveMailbox): "IRONSAVE", state +8 (0 = not
// loaded: the module file's image), settings +0x58, source +0x5C. Found by a RAM scan, kept while it holds.
const u32 SaveMagicA = 0x4E4F5249, SaveMagicB = 0x45564153, SaveSettings = 0x58, SaveFrom = 0x5C;
u32 g_saveBox = 0;
int g_saveScanWait = 0;
bool SaveBoxLive(NDS* nds, u32 a)
{
    return InRAM(a) && Rd32(nds, a) == SaveMagicA && Rd32(nds, a + 4) == SaveMagicB && Rd32(nds, a + 8) != 0
        && Rd32(nds, a + SaveFrom) != 0;
}
u32 SaveBox(NDS* nds)
{
    if (SaveBoxLive(nds, g_saveBox)) return g_saveBox;
    g_saveBox = 0;
    if (g_saveScanWait-- > 0) return 0;   // a scan of main RAM at most every 120 calls (~2 s)
    g_saveScanWait = 120;
    const u32 size = nds->MainRAMMask + 1;
    for (u32 o = 0; o + 0x60 <= size; o += 4)
    {
        u32 v;
        std::memcpy(&v, nds->MainRAM + o, 4);
        if (v == SaveMagicA && SaveBoxLive(nds, 0x02000000 + o)) return g_saveBox = 0x02000000 + o;
    }
    return 0;
}
}

u32 NewGameSetup::SettingsAddress(NDS* nds, u32 ps)
{
    if (!nds) return 0;
    if (const u32 box = SaveBox(nds)) return box + SaveSettings;
    if (!InRAM(ps)) return 0;
    const u32 ew = Rd32(nds, ps - 0x114 + 0x1AC);
    return InRAM(ew) ? ew + VarOffset : 0;
}

u16 NewGameSetup::CurrentSettings(NDS* nds, u32 ps)
{
    const u32 a = SettingsAddress(nds, ps);
    return a ? Rd16(nds, a) : 0;
}

bool NewGameSetup::SaveRecordSettings(const unsigned char* d, size_t size, u16& bits)
{
    // docs/SAVE_BLOCK.md; the same rules as save_block.cpp load() and tools/debug/save_block.py
    // (the seal isn't checked here: an edited save still shows its settings)
    auto r16 = [&](u32 o) { u16 v; std::memcpy(&v, d + o, 2); return v; };
    auto r32 = [&](u32 o) { u32 v; std::memcpy(&v, d + o, 4); return v; };
    const u32 Areas[2] = {0x4C000, 0x4DA00}, AreaSize = 0x1A00, Main[2] = {0, 0x26000};
    const u32 Counter = 0x25F94, Trainer = 0x19414;
    if (size < 0x4DA00 + AreaSize) return false;
    const int newer = r32(Main[1] + Counter) > r32(Main[0] + Counter) ? 1 : 0;
    const u32 counter = r32(Main[newer] + Counter), trainer = r32(Main[newer] + Trainer);
    int best = -1;
    u32 bestGen = 0;
    for (int s = 0; s < 2; s++)
    {
        const u32 a = Areas[s], len = r32(a + 20);
        if (r32(a) != 0x544F5544 || r16(a + 4) > 1 || !(r16(a + 6) & 2) || len < 40 || len > AreaSize) continue;
        u32 h = 0x811C9DC5;   // FNV-1a over the used bytes, the checksum field (24-27) as 0
        for (u32 i = 0; i < len; i++) h = (h ^ (i >= 24 && i < 28 ? 0 : d[a + i])) * 0x01000193;
        if (h != r32(a + 24) || r32(a + 16) != trainer || r32(a + 12) != counter) continue;
        if (best < 0 || r32(a + 8) > bestGen) { best = s; bestGen = r32(a + 8); }
    }
    if (best < 0) return false;
    const u32 a = Areas[best], len = r32(a + 20);
    for (u32 at = 40; at + 8 <= len;)
    {
        const u16 id = r16(a + at), ver = r16(a + at + 2);
        const u32 n = r32(a + at + 4);
        if (id == 2 && ver >= 1 && n >= 4 && at + 8 + 4 <= len) { bits = u16(r32(a + at + 8)); return true; }
        at += 8 + ((n + 3) & ~3u);
    }
    return false;
}

const char* NewGameSetup::Key(int i) { return i >= 0 && i < Features ? ::Features[i].key : ""; }

QString NewGameSetup::Describe(u16 bits, bool shortNames)
{
    QStringList offList;
    for (int i = 0; i < Features; i++)
        if (bits & (1 << i)) offList << QString::fromUtf8(shortNames ? ::Features[i].shortName : ::Features[i].name);
    const QString start = bits & StartVeteran ? " · Veteran start" : bits & StartHouse ? " · Intro skipped" : "";
    if (offList.isEmpty()) return "All on" + start;
    if (offList.size() == Features) return "All off" + start;
    return "Off: " + offList.join(", ") + start;
}

// ---- the game's question ----

u32 NewGameSetup::findBox(NDS* nds, bool full)
{
    const u32 size = nds->MainRAMMask + 1;
    const u32 from = full || size <= TopScan ? 0 : size - TopScan;
    for (u32 o = from; o + 0x30 <= size; o += 4)
        if (Rd32(nds, 0x02000000 + o) == MagicA && Live(nds, 0x02000000 + o)) return 0x02000000 + o;
    return 0;
}

bool NewGameSetup::update(NDS* nds, bool inField)
{
    if (!nds) return false;
    const u32 frame = (u32)nds->NumFrames;
    bool changed = false;
    if (frame < lastFrame)   // a new boot (reset, another ROM): look again
    {
        if (box || phase != Looking) changed = true;
        box = 0; phase = Looking; preset = PresetDuotone; customOff = 0; startPressed = false; area = AreaPresets; row = 0; padShown = false; scanWait = 0;
        defaultsFromEnv();
    }
    lastFrame = frame;
    if (phase == Answered) return changed;
    // IRON_NEW_GAME_SETUP=0 (scripted tests that play a new game's introduction): never answer, so
    // the game goes on without the page after its ~1.5 s wait (everything on)
    // (the skip-intro boot, IRON_SKIP_INTRO=1, still looks: its unseen question carries the start)
    static const bool skipIntro = qEnvironmentVariable("IRON_SKIP_INTRO") == "1";
    static const bool disabled = qEnvironmentVariable("IRON_NEW_GAME_SETUP") == "0" && !skipIntro;
    if (disabled) { phase = Answered; return changed; }
    if (inField && phase == Looking) { phase = Answered; return changed; }   // on the map: no new game this boot (stop looking)
    if (box && !Live(nds, box)) { box = 0; if (phase == Showing) { phase = Looking; changed = true; } }
    if (!box)
    {
        // the question comes within the first seconds of a new game (the blank-save boot or the
        // title menu's New Game); the game waits ~1.5 s for us before going on without the page
        if (scanWait > 0) { scanWait--; return changed; }
        const bool full = frame % 30 == 0;
        box = findBox(nds, full);
        if (!box) { scanWait = 1; return changed; }
    }
    const u32 st = Rd32(nds, box + OffState);
    if (phase == Looking)
    {
        if (st != StateAsk && st != StateShown) { phase = Answered; return true; }   // (missed it: the game went on)
        if (Rd32(nds, box + OffSkipIntro) == 1)
        {
            // the skip-intro boot (tests, src/code/save/quick_continue.cpp): never shown; the
            // start IRON_NEW_GAME_START asks for (story / house / veteran), answered at once
            defaultsFromEnv();
            Wr32(nds, box + OffPicks, picksWord());
            Wr32(nds, box + OffAnswer, u32(modeBits()) | Chosen);
            phase = Answered;
            printf("Duotone: skip-intro new game, start: %s\n", ModeText[mode].key);
            return true;
        }
        phase = Showing;
        preset = PresetDuotone; customOff = 0; startPressed = false; area = AreaPresets; row = 0; padShown = false; pressTarget = HitNone;
        defaultsFromEnv();
        Wr32(nds, box + OffAttach, 1);   // the page is up: the game waits as long as it takes
        ver++;
        return true;
    }
    // Showing
    if (st != StateAsk && st != StateShown) { phase = Answered; ver++; return true; }   // the game gave up waiting
    if (startPressed)
    {
        Wr32(nds, box + OffPicks, picksWord());   // (before the answer: the game reads both then)
        Wr32(nds, box + OffAnswer, u32(bits() & Known) | modeBits() | Chosen);
        phase = Answered;
        printf("Duotone: new-game settings chosen: %s\n", Describe(u16(bits() | modeBits())).toUtf8().constData());
        ver++;
        return true;
    }
    return changed;
}

// ---- choosing ----

void NewGameSetup::choose(int p)
{
    if (!shown() || startPressed || p < 0 || p >= Presets || p == preset) return;
    if (p == PresetCustom) customOff = bits();   // Custom starts from what was shown
    preset = p;
    ver++;
}

void NewGameSetup::toggle(int i)
{
    if (!shown() || startPressed || i < 0 || i >= Features) return;
    if (preset != PresetCustom) { customOff = bits(); preset = PresetCustom; }   // a switch touched: Custom
    customOff ^= u16(1 << i);
    ver++;
}

// IRON_NEW_GAME_START=story|house|veteran and IRON_NEW_GAME_PICKS=<starter>,<partner> (tests,
// docs/DEBUGGING.md "New-game starts"): what the page starts on, and the skip-intro boot's answer
void NewGameSetup::defaultsFromEnv()
{
    mode = ModeStory; starter = 1; partner = 1; modeRow = 0;
    const QString m = qEnvironmentVariable("IRON_NEW_GAME_START").toLower();
    for (int i = 0; i < Modes; i++) if (m == ModeText[i].key) mode = i;
    const QStringList picks = qEnvironmentVariable("IRON_NEW_GAME_PICKS").toLower().split(',');
    for (const QString& k : picks)
        for (int i = 0; i < 3; i++)
        {
            if (k.trimmed() == Starters[i].key) starter = i;
            if (k.trimmed() == Partners[i].key) partner = i;
        }
}

void NewGameSetup::pickIn(int r, int i)
{
    if (!shown() || startPressed || i < 0 || i >= 3) return;
    if (r == 0) { mode = i; if (modeRow >= modeRows()) modeRow = modeRows() - 1; }
    else if (r == 1 && mode == ModeVeteran) starter = i;
    else if (r == 2 && mode == ModeVeteran) partner = i;
    ver++;
}

void NewGameSetup::start()
{
    if (!shown() || startPressed) return;
    startPressed = true;
    ver++;
}

// the D-pad: presets (Up / Down choose one), Right into the rows in Custom, then Start; Left back
void NewGameSetup::move(int dx, int dy)
{
    if (!padShown) { padShown = true; ver++; return; }   // the first press only shows the highlight
    const bool custom = preset == PresetCustom;
    if (area == AreaPresets)
    {
        if (dy > 0 && preset == Presets - 1) { area = AreaMode; modeRow = 0; }   // on down to the start
        else if (dy) choose(std::clamp(preset + dy, 0, int(Presets) - 1));
        if (dx > 0) { area = custom ? AreaRows : AreaStart; row = 0; }
    }
    else if (area == AreaMode)   // Left / Right pick in the row, Up / Down between rows
    {
        const int cur = modeRow == 0 ? mode : modeRow == 1 ? starter : partner;
        if (dx) pickIn(modeRow, std::clamp(cur + dx, 0, 2));
        else if (dy < 0) { if (modeRow > 0) modeRow--; else area = AreaPresets; }
        else if (dy > 0) { if (modeRow < modeRows() - 1) modeRow++; else area = AreaStart; }
    }
    else if (area == AreaRows)
    {
        if (dx < 0) area = AreaPresets;
        else if (dy > 0 && row == Features - 1) area = AreaStart;
        else if (dy) row = std::clamp(row + dy, 0, Features - 1);
        else if (dx > 0) area = AreaStart;
    }
    else   // Start
    {
        if (dx < 0) area = AreaPresets;
        else if (dy < 0) { area = AreaMode; modeRow = modeRows() - 1; }
    }
    ver++;
}

void NewGameSetup::activate()
{
    if (!padShown) { padShown = true; ver++; return; }
    if (area == AreaRows) toggle(row);
    else if (area == AreaMode) { if (modeRow < modeRows() - 1) modeRow++; else area = AreaStart; ver++; }
    else if (area == AreaStart) start();
    else if (preset == PresetCustom) { area = AreaRows; row = 0; ver++; }   // A on Custom: into its switches
    else { area = AreaStart; ver++; }                                    // A on a preset: on to Start
}

void NewGameSetup::pad(u32 mask)
{
    const u32 BtnA = 1 << 0, BtnB = 1 << 1, Start = 1 << 3, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;
    const u32 pressed = ~mask & 0xFFF, edge = pressed & ~prevPressed;
    prevPressed = pressed;
    if (!shown()) return;
    const u32 dirs = pressed & (Up | Down | Left | Right);
    const int dir = dirs & Right ? 1 : dirs & Left ? 2 : dirs & Up ? 3 : dirs & Down ? 4 : 0;
    bool step = false;
    if (!dir) repeatDir = 0;
    else if (dir != repeatDir || (edge & dirs)) { repeatDir = dir; repeatFrames = 18; step = true; }
    else if (--repeatFrames <= 0) { repeatFrames = 5; step = true; }
    if (step) move(dir == 1 ? 1 : dir == 2 ? -1 : 0, dir == 3 ? -1 : dir == 4 ? 1 : 0);
    if (edge & BtnA) activate();
    if (edge & BtnB) { if (area != AreaPresets) { area = AreaPresets; ver++; } }
    if (edge & Start) start();
}

int NewGameSetup::hit(int x, int y) const
{
    const QPointF pt(x, y);
    for (int i = 0; i < Presets; i++) if (presetRects[i].contains(pt)) return HitPreset + i;
    for (int i = 0; i < Features; i++) if (rowRects[i].contains(pt)) return HitRow + i;
    if (startRect.contains(pt)) return HitStart;
    for (int r = 0; r < 3; r++)
        for (int i = 0; i < 3; i++)
            if (modeRects[r][i].contains(pt)) return (r == 0 ? HitMode : r == 1 ? HitStarter : HitPartner) + i;
    return HitNone;
}

void NewGameSetup::act(int t)
{
    if (t >= HitPreset && t < HitPreset + Presets) { area = AreaPresets; choose(t - HitPreset); }
    else if (t >= HitRow && t < HitRow + Features) { if (preset == PresetCustom) { area = AreaRows; row = t; toggle(t); } }
    else if (t == HitStart) { area = AreaStart; start(); }
    else if (t >= HitMode && t < HitPartner + 3)
    {
        const int r = t >= HitPartner ? 2 : t >= HitStarter ? 1 : 0;
        area = AreaMode; modeRow = r;
        pickIn(r, t - (r == 0 ? HitMode : r == 1 ? HitStarter : HitPartner));
    }
    ver++;
}

void NewGameSetup::press(int x, int y) { pressTarget = hit(x, y); }

void NewGameSetup::lift(int x, int y)
{
    const int t = x < 0 || y < 0 ? HitNone - 1 : hit(x, y);   // (a lost touch acts on nothing)
    const int was = pressTarget;
    pressTarget = HitNone;
    if (t < 0 || t != was) return;
    padShown = false;   // a touch: the controller's highlight hides until it's used again
    act(t);
}

bool NewGameSetup::typeKey(const QString&, int qtKey)
{
    if (!shown()) return false;
    if (qtKey >= Qt::Key_1 && qtKey < Qt::Key_1 + Presets) { area = AreaPresets; choose(qtKey - Qt::Key_1); return true; }
    if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) { start(); return true; }
    if (qtKey == Qt::Key_Up) { move(0, -1); return true; }
    if (qtKey == Qt::Key_Down) { move(0, 1); return true; }
    if (qtKey == Qt::Key_Left) { move(-1, 0); return true; }
    if (qtKey == Qt::Key_Right) { move(1, 0); return true; }
    if (qtKey == Qt::Key_Space) { activate(); return true; }
    return true;   // nothing else reaches the game meanwhile
}

QString NewGameSetup::testPick(const QJsonObject& a)
{
    if (!shown()) return "the new-game setup page isn't shown";
    if (startPressed) return "Start was already pressed";
    if (a.contains("preset"))
    {
        int i = 0;
        while (i < Presets && a["preset"].toString() != PresetText[i].key) i++;
        if (i == Presets) return "no preset called " + a["preset"].toString() + " (duotone, black2, custom)";
        choose(i);
    }
    if (a.contains("off"))
    {
        u16 b = 0;
        for (const QJsonValue& v : a["off"].toArray())
        {
            int i = 0;
            while (i < Features && v.toString() != ::Features[i].key) i++;
            if (i == Features) return "no feature called " + v.toString() + " (affixes, level_cap, numbers, pick_four)";
            b |= u16(1 << i);
        }
        preset = b == 0 ? PresetDuotone : b == Known ? PresetBlack2 : PresetCustom;
        customOff = b;
        ver++;
    }
    auto pickKey = [&](const char* name, const auto& table, int n, int& out) -> QString {
        if (!a.contains(name)) return QString();
        const QString k = a[name].toString().toLower();
        for (int i = 0; i < n; i++) if (k == table[i].key) { out = i; ver++; return QString(); }
        return QString("no %1 called %2").arg(name, k);
    };
    int m = mode;
    QString err = pickKey("mode", ModeText, Modes, m);
    if (err.isEmpty()) mode = m;
    if (err.isEmpty()) err = pickKey("starter", Starters, 3, starter);
    if (err.isEmpty()) err = pickKey("partner", Partners, 3, partner);
    if (!err.isEmpty()) return err;
    if (a["start"].toBool()) start();
    return QString();
}

QString NewGameSetup::explanation() const
{
    const u16 b = bits();
    const QString startLine = mode == ModeStory ? QString() : " " + QString::fromUtf8(ModeText[mode].line);
    if (b == Known) return "The original game's rules: plain Pokémon, no level cap, no battle numbers, Leaders with their whole team." + startLine;
    QStringList parts;
    for (int i = 0; i < Features; i++) if (!(b & (1 << i))) parts << QString::fromUtf8(::Features[i].on);
    for (int i = 0; i < Features; i++) if (b & (1 << i)) parts << QString::fromUtf8(::Features[i].off);
    return parts.join(" ") + startLine;
}

// ---- painting ----

void NewGameSetup::paint(QPainter& p, int winW, int winH, bool keepRects)
{
    if (!shown()) return;
    if (keepRects) { paintScreen(p, winW, winH); return; }
    QRectF rows[Features], pres[Presets], st = startRect, cr = cardRect, modes[3][3];
    std::copy(rowRects, rowRects + Features, rows);
    std::copy(presetRects, presetRects + Presets, pres);
    std::copy(&modeRects[0][0], &modeRects[0][0] + 9, &modes[0][0]);
    const qreal sc = scale; const bool up = upright;
    paintScreen(p, winW, winH);
    std::copy(rows, rows + Features, rowRects);
    std::copy(pres, pres + Presets, presetRects);
    std::copy(&modes[0][0], &modes[0][0] + 9, &modeRects[0][0]);
    startRect = st; cardRect = cr; scale = sc; upright = up;
}

void NewGameSetup::paintScreen(QPainter& p, int winW, int winH)
{
    p.save();
    p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);
    const QRectF area0 = PhoneLayoutNG() ? TouchControls::ContentArea(winW, winH) : QRectF(0, 0, winW, winH);   // (clear of the cutout and the corners)
    upright = area0.height() > area0.width();
    const qreal vw = upright ? UpW : LandW, vh = upright ? UpH : LandH;
    Canvas cv;
    cv.s = std::min(area0.width() / vw, area0.height() / vh);
    cv.o = QPointF(area0.x() + (area0.width() - vw * cv.s) / 2, area0.y() + (area0.height() - vh * cv.s) / 2);
    const qreal s = scale = cv.s;
    p.setRenderHint(QPainter::Antialiasing);
    const u16 b = bits();
    const bool custom = preset == PresetCustom;

    // the canvas follows the mockup (1024 x 576 sideways; upright: presets stacked above the list)
    QRectF titleR, noteR, listCard, startLabel;
    qreal presetH;
    // the start rows (2026-12-02): label + three chips each; the starter / partner rows only for Veteran
    qreal modeX, modeW, modeY[3], modeH[3], labelW;
    if (!upright)
    {
        titleR = cv.r(40, 26, 380, 40);
        presetH = 66;
        for (int i = 0; i < Presets; i++) presetRects[i] = cv.r(40, 78 + i * (presetH + 10), 380, presetH);
        startLabel = cv.r(40, 308, 380, 22);
        modeX = 40; modeW = 380; labelW = 0;
        modeY[0] = 334; modeH[0] = 40; modeY[1] = 384; modeH[1] = 36; modeY[2] = 428; modeH[2] = 36;
        noteR = cv.r(40, 520, 380, 24);
        listCard = cv.r(444, 28, 540, 520);
    }
    else
    {
        titleR = cv.r(20, 16, 320, 30);
        presetH = 54;
        for (int i = 0; i < Presets; i++) presetRects[i] = cv.r(20, 52 + i * (presetH + 6), 320, presetH);
        startLabel = cv.r(20, 232, 320, 18);
        modeX = 20; modeW = 320; labelW = 0;
        modeY[0] = 252; modeH[0] = 34; modeY[1] = 292; modeH[1] = 30; modeY[2] = 328; modeH[2] = 30;
        listCard = cv.r(20, 366, 320, 350);
        noteR = cv.r(20, 724, 320, 24);
    }
    Text(p, titleR, Qt::AlignLeft | Qt::AlignVCenter, "How do you want to play?", upright ? 20 : 30, s, Duo::Text);
    for (int i = 0; i < Presets; i++)
    {
        const QRectF& r = presetRects[i];
        const bool sel = i == preset;
        p.save();
        p.setPen(QPen(sel ? Duo::Pink : Duo::Line, std::max<qreal>(1.5, 2 * s)));
        p.setBrush(QColor(31, 36, 48));
        p.drawRoundedRect(r, 12 * s, 12 * s);
        if (sel)   // the chosen one: a blue ring round its pink edge
        {
            p.setPen(QPen(Duo::Blue, std::max<qreal>(2, 3 * s)));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 14 * s, 14 * s);
        }
        p.restore();
        Text(p, QRectF(r.x() + 16 * s, r.y() + (upright ? 9 : 13) * s, r.width() - 32 * s, 26 * s), Qt::AlignLeft | Qt::AlignVCenter,
             PresetText[i].name, upright ? 17 : 21, s, Duo::Text);
        Text(p, QRectF(r.x() + 16 * s, r.y() + (upright ? 30 : 38) * s, r.width() - 28 * s, (upright ? 22 : 26) * s),
             Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, PresetText[i].line, upright ? 11 : 14, s, Duo::Dim);
    }
    // how the story starts: three chips; Veteran adds the starter's and the partner's
    Text(p, startLabel, Qt::AlignLeft | Qt::AlignVCenter, "How the story starts", upright ? 12 : 15, s, Duo::Dim);
    for (int r = 0; r < 3; r++)
    {
        const bool shownRow = r == 0 || mode == ModeVeteran;
        const qreal gap = 8, cw = (modeW - labelW - 2 * gap) / 3;
        for (int i = 0; i < 3; i++)
        {
            modeRects[r][i] = shownRow ? cv.r(modeX + labelW + i * (cw + gap), modeY[r], cw, modeH[r]) : QRectF();
            if (!shownRow) continue;
            const QRectF& c = modeRects[r][i];
            const bool sel = (r == 0 ? mode : r == 1 ? starter : partner) == i;
            p.save();
            p.setPen(QPen(sel ? Duo::Pink : Duo::Line, std::max<qreal>(1.5, 2 * s)));
            p.setBrush(QColor(31, 36, 48));
            p.drawRoundedRect(c, 9 * s, 9 * s);
            if (sel)
            {
                p.setPen(QPen(Duo::Blue, std::max<qreal>(2, 2.5 * s)));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(c.adjusted(-2.5 * s, -2.5 * s, 2.5 * s, 2.5 * s), 11 * s, 11 * s);
            }
            QRectF tr = c;
            if (r > 0)   // a dot in the Pokémon's type colour
            {
                const Pick& pk = r == 1 ? Starters[i] : Partners[i];
                p.setPen(Qt::NoPen);
                p.setBrush(pk.colour);
                const qreal d = 5 * s;
                p.drawEllipse(QPointF(c.x() + 12 * s, c.center().y()), d, d);
                tr = c.adjusted(18 * s, 0, 0, 0);
            }
            p.restore();
            const char* name = r == 0 ? ModeText[i].name : r == 1 ? Starters[i].name : Partners[i].name;
            Text(p, tr, Qt::AlignCenter, QString::fromUtf8(name), r == 0 ? (upright ? 13 : 16) : (upright ? 12 : 14), s,
                 sel ? Duo::Text : Duo::Dim);
        }
    }
    Text(p, noteR, Qt::AlignLeft | Qt::AlignVCenter, "You can't change these after you start.", upright ? 12 : 14, s, Duo::Dim);

    // "In this game": a card with the blue-to-pink top line
    cardRect = listCard;
    DuoCard(p, listCard, 14 * s, 250);
    const qreal lx = listCard.x() + 22 * s, lw = listCard.width() - 44 * s;
    qreal y = listCard.y() + 20 * s;
    Text(p, QRectF(lx, y, lw, 18 * s), Qt::AlignLeft | Qt::AlignVCenter, custom ? "In this game · tap to turn on / off" : "In this game",
         15, s, Duo::Dim);
    y += 30 * s;
    const qreal rowH = (upright ? 34 : 44) * s;
    for (int i = 0; i < Features; i++)
    {
        const bool on = !(b & (1 << i));
        const QRectF r(lx - 8 * s, y + i * rowH, lw + 16 * s, rowH - 6 * s);
        rowRects[i] = custom ? r : QRectF();
        if (custom)
        {
            p.save();
            p.setPen(QPen(Duo::Line, std::max<qreal>(1, s)));
            p.setBrush(QColor(31, 36, 48));
            p.drawRoundedRect(r, 9 * s, 9 * s);
            p.restore();
        }
        const qreal cy = r.center().y();
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(on ? Duo::Green : Duo::Line);
        p.drawEllipse(QPointF(lx + 7 * s, cy), 7 * s, 7 * s);
        p.restore();
        const QRectF sw(r.right() - 76 * s, cy - 12 * s, 66 * s, 24 * s);
        Text(p, QRectF(lx + 24 * s, cy - 12 * s, (custom ? sw.left() : r.right() - 50 * s) - lx - 30 * s, 24 * s),
             Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(::Features[i].name), upright ? 15 : 19, s, on ? Duo::Text : Duo::Dim);
        if (custom) Switch(p, sw, on, s);
        else Text(p, QRectF(r.right() - 60 * s, cy - 12 * s, 50 * s, 24 * s), Qt::AlignRight | Qt::AlignVCenter,
                  on ? "On" : "Off", 15, s, on ? Duo::Green : Duo::Dim);
    }
    y += Features * rowH + 6 * s;
    // the explanation of what this choice means
    const qreal startH = (upright ? 46 : 46) * s;
    const qreal boxBottom = listCard.bottom() - 20 * s - startH - 14 * s;
    const QRectF ex(lx, y, lw, std::max<qreal>(40 * s, boxBottom - y));
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(31, 36, 48));
    p.drawRoundedRect(ex, 10 * s, 10 * s);
    p.restore();
    // (upright, a start other than the story: only its line fits)
    const QString exText = upright && mode != ModeStory ? QString::fromUtf8(ModeText[mode].line) : explanation();
    Text(p, ex.adjusted(14 * s, 12 * s, -14 * s, -10 * s), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, exText,
         upright ? 12 : 14, s, Duo::Dim);
    startRect = upright ? QRectF(lx, listCard.bottom() - 20 * s - startH, lw, startH)
                        : QRectF(listCard.right() - 22 * s - 170 * s, listCard.bottom() - 20 * s - startH, 170 * s, startH);
    GameButton(p, startRect.toRect(), Duo::Green, 10 * s, !startPressed);
    Text(p, startRect, Qt::AlignCenter, startPressed ? "Starting…" : "Start", 20, s, startPressed ? Duo::Dim : Duo::Text);

    if (padShown && !startPressed)   // what the controller is on
    {
        const QRectF h = area == AreaPresets ? presetRects[preset] : area == AreaRows ? rowRects[row]
                       : area == AreaMode ? modeRects[modeRow][modeRow == 0 ? mode : modeRow == 1 ? starter : partner] : startRect;
        if (!h.isEmpty()) DuoHighlight(p, h.adjusted(-5 * s, -5 * s, 5 * s, 5 * s), 14 * s, std::max<qreal>(3, 3 * s));
    }
    p.restore();
}

QJsonObject NewGameSetup::state() const
{
    QJsonObject o;
    o["shown"] = shown();
    o["phase"] = phase == Looking ? "looking" : phase == Showing ? "showing" : "answered";
    o["mailbox"] = int(box);
    o["preset"] = PresetText[preset].key;
    o["bits"] = int(bits());
    QJsonArray offKeys, rows, pres;
    for (int i = 0; i < Features; i++)
    {
        if (bits() & (1 << i)) offKeys.append(::Features[i].key);
        rows.append(QJsonObject{{"key", ::Features[i].key}, {"on", !(bits() & (1 << i))}, {"rect", RectJson(rowRects[i])}});
    }
    for (int i = 0; i < Presets; i++) pres.append(QJsonObject{{"key", PresetText[i].key}, {"rect", RectJson(presetRects[i])}});
    o["off"] = offKeys;
    o["rows"] = rows;
    o["presets"] = pres;
    o["start"] = RectJson(startRect);
    o["started"] = startPressed;
    o["explanation"] = explanation();
    o["cursor"] = QJsonObject{{"area", area}, {"row", row}, {"mode_row", modeRow}, {"shown", padShown}};
    o["mode"] = ModeText[mode].key;
    o["starter"] = Starters[starter].key;
    o["partner"] = Partners[partner].key;
    QJsonArray mrects;
    for (int r = 0; r < 3; r++)
        for (int i = 0; i < 3; i++)
            if (!modeRects[r][i].isEmpty())
                mrects.append(QJsonObject{{"row", r}, {"key", r == 0 ? ModeText[i].key : r == 1 ? Starters[i].key : Partners[i].key},
                                          {"rect", RectJson(modeRects[r][i])}});
    o["modes"] = mrects;
    o["upright"] = upright;
    return o;
}
