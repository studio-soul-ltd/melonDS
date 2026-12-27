/*
    Duotone: the new-game setup page (see NewGameSetup.h). GPL-3.0, like melonDS.
*/
#include "NewGameSetup.h"

#include <QJsonArray>
#include <algorithm>
#include <cstring>

#include "NDS.h"
#include "DsRam.h"
#include "IronDebug.h"
#include "IRONNEWG_reader.h"
#include "IRONSAVE_reader.h"
#include "NewGameWords.h"
#include "OpeningScreen.h"
#include "Platform.h"
#include "duo_engine.h"

using namespace melonDS;
using namespace NewGameWords;

namespace NewGamePage
{
bool PhoneLayout()
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    return true;
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone;
#endif
}

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }

}   // namespace NewGamePage

namespace
{
// The game's mailbox (src/code/save/new_game.cpp NewGameMailbox): IronMailbox::Newg, made from
// src/mailboxes/IRONNEWG.json (version 2, 2026-12-02: the Veteran's picks; the skip-intro boot;
// version 3, 2026-12-10: the prologue's pick, `prologue`, the flight to Mom)
using namespace IronMailbox::Newg;
// (found and kept by a MailboxWatch, DsRam.h)

using namespace NewGamePage;

bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }

// the opening's timelines (OpeningScreen::play: opening/<name>.json beside the ROM's folder)
const char* const PrologueFile = "prologue";
// Q21's flight: not made yet (content, branch 8): absent = no flight. IRON_OPENING_TO_MOM=<file>
// (tests: a stand-in, a path or a name) plays another
QString ToMomFile()
{
    static const QString file = qEnvironmentVariable("IRON_OPENING_TO_MOM", "to_mom");
    return file;
}

// IRON_OPENING=0 (tests, docs/EMULATOR_OPENING.md): a new game plays no prologue
bool OpeningOff()
{
    static const bool off = qEnvironmentVariable("IRON_OPENING") == "0";
    return off;
}

const char* GenderName(u32 g) { return g == GenderBoy ? "boy" : g == GenderGirl ? "girl" : "none"; }

bool Live(NDS* nds, u32 a)
{
    if (Rd32(nds, a) != MagicA || Rd32(nds, a + 4) != MagicB || Rd32(nds, a + OffSelf) != a) return false;
    const u32 v = Rd32(nds, a + OffVersion);
    if (v > Version) IronDebug::MailboxRefused(Magic, v, Version);   // (a newer game: its own new-game screens)
    return v >= 1 && v <= Version;   // (1: no picks, never skip-intro; spare words were 0)
}

// Waiting for the page: asking, and neither attached nor answered yet. A copy a reset left behind
// in state Ask (attached or answered just before) counts as not waiting, so it can never hide the
// copy that is.
bool Waiting(NDS* nds, u32 a)
{
    return Rd32(nds, a + OffState) == StateAsk && Rd32(nds, a + OffAttach) == 0 && Rd32(nds, a + OffAnswer) == 0;
}
}

// ---- the save's settings ----

namespace
{
// The save block's mailbox (src/code/save/save_block.cpp SaveMailbox, src/mailboxes/IRONSAVE.json):
// state (0 = not loaded: the module file's image), settings, settingsFrom. Found by a RAM scan, kept
// while it holds.
namespace Save = IronMailbox::Save;
u32 g_saveBox = 0;
int g_saveScanWait = 0;
bool SaveBoxLive(NDS* nds, u32 a)
{
    return InRAM(a) && Rd32(nds, a) == Save::MagicA && Rd32(nds, a + 4) == Save::MagicB && Rd32(nds, a + Save::OffState) != 0
        && Rd32(nds, a + Save::OffSettingsFrom) != 0;
}
u32 SaveBox(NDS* nds)
{
    if (SaveBoxLive(nds, g_saveBox)) return g_saveBox;
    g_saveBox = 0;
    if (g_saveScanWait-- > 0) return 0;   // a scan of main RAM at most every 120 calls (~2 s)
    g_saveScanWait = 120;
    return g_saveBox = FindMailbox(nds, Save::MagicA, Save::Size, true, [nds](u32 a) { return SaveBoxLive(nds, a); });
}
}

u32 NewGameSetup::SaveMailbox(NDS* nds) { return nds ? SaveBox(nds) : 0; }

u32 NewGameSetup::SettingsAddress(NDS* nds, u32 ps)
{
    if (!nds) return 0;
    if (const u32 box = SaveBox(nds)) return box + Save::OffSettings;
    if (!InRAM(ps)) return 0;
    const u32 ew = Rd32(nds, ps - 0x114 + 0x1AC);
    return InRAM(ew) ? ew + VarOffset : 0;
}

u16 NewGameSetup::CurrentSettings(NDS* nds, u32 ps)
{
    const u32 a = SettingsAddress(nds, ps);
    u16 bits = a ? Rd16(nds, a) : 0;
    if (!InRAM(ps)) return bits;
    if (const u32 ew = EventWork(nds, ps)) bits = u16((bits & ~Play) | (StoryVar(nds, ew, SettingsVar) & Play));
    return bits;
}

void NewGameSetup::PlayBitWrites::ask(u16 bits, bool turnOn)
{
    bits &= Play;   // (never a bit the new-game page chose)
    if (turnOn) { on |= bits; off &= u16(~bits); }
    else { off |= bits; on &= u16(~bits); }
}

bool NewGameSetup::PlayBitWrites::write(NDS* nds, u32 ps)
{
    if (!pending()) return true;
    if (!nds || !InRAM(ps)) return false;
    const u32 ew = EventWork(nds, ps);
    if (!ew) return false;
    SetStoryVar(nds, ew, SettingsVar, over(StoryVar(nds, ew, SettingsVar)));
    clear();
    return true;
}

bool NewGameSetup::SaveRecordSettings(const unsigned char* d, size_t size, u16& bits)
{
    // record 2 (u32 bits, u32 spare) of our save block, read by the engine library's save-block
    // reader (duo_save_record: engine/pocket-keep/src/save.rs, the app's only one; the copy
    // save_block.cpp would load, of the main save that holds a game; the seal isn't checked: an
    // edited save still shows its settings)
    u8 record[8];
    u16 version = 0;
    const int n = duo_save_record(d, size, 2, record, sizeof record, &version);
    if (n < 4 || version < 1) return false;
    u32 v;
    std::memcpy(&v, record, 4);
    bits = u16(v);
    // (the game's rule, for a save it hasn't loaded: save_block.cpp pocketOn; keep them the same)
    if (duo_save_record(d, size, 3, nullptr, 0, nullptr) > 0) bits |= PocketOn;
    return true;
}

const char* NewGameSetup::Key(int i) { return i >= 0 && i < Features ? ::Features[i].key : ""; }

QString NewGameSetup::Describe(u16 bits, bool shortNames)
{
    QStringList offList;
    for (int i = 0; i < Features; i++)
        if (bits & (1 << i)) offList << QString::fromUtf8(shortNames ? ::Features[i].shortName : ::Features[i].name);
    const QString pocket = bits & PocketOn ? shortNames ? " · Pocket (WIP)" : " · Pocket Dimension (WIP)" : "";
    const QString start = pocket + (bits & StartVeteran ? " · Veteran start" : bits & StartHouse ? " · Intro skipped" : "");
    if (offList.isEmpty()) return "All on" + start;
    if (offList.size() == Features) return "All off" + start;
    return "Off: " + offList.join(", ") + start;
}

// ---- the game's question ----

bool NewGameSetup::update(NDS* nds, bool inField)
{
    const bool changed = follows(nds, inField);
    // which look the page has, once a frame: its paint, its taps and state() go by it
    const RomArt* now = shown() ? look() : nullptr;
    if (now == art) return changed;
    art = now;
    targets.lost();
    pressed.clear();
    toTop();
    ver++;
    return true;
}

bool NewGameSetup::follows(NDS* nds, bool inField)
{
    // IRON_NEW_GAME_SETUP=0 (scripted tests that play a new game's introduction): never answer, so
    // the game goes on without the page after its ~1.5 s wait (everything on)
    // (the skip-intro boot, IRON_SKIP_INTRO=1, still looks: its unseen question carries the start)
    static const bool skipIntro = qEnvironmentVariable("IRON_SKIP_INTRO") == "1";
    static const bool disabled = qEnvironmentVariable("IRON_NEW_GAME_SETUP") == "0" && !skipIntro;
    if (!nds || disabled) return false;
    // inField slows only the full scans: it stays true after a reset (RouteDex keeps the last zone),
    // and the game waits just 90 frames, so the top of RAM is still looked at every other frame
    bool lost = false, changed = false;
    const bool waiting = watch.step(nds, MagicA, Size, [nds](u32 a) { return Live(nds, a); },
                                    [nds](u32 a) { return Waiting(nds, a); }, inField, &lost) != 0;
    if (lost && phase != Looking && phase != Answered)   // (a reset: the page's question is gone)
    {
        drop();
        changed = true;
    }
    if (waiting) return ask(nds);
    readArt(nds);
    if (phase == Showing) changed |= follow(nds);
    else if (phase == Prologue) changed |= prologueOver(nds);
    else if (phase == Picking) changed |= picking(nds);
    if (watch.box) changed |= flight(nds);
    return changed;
}

// The page's question is gone (a reset), or another copy asks: the prologue or the flight stops too
void NewGameSetup::drop()
{
    if (phase == Prologue || phase == Flight) opening.stop();
    phase = Looking;
}

u32 NewGameSetup::settingsWord() const
{
    return u32(bits() & Known) | modeBits() | pocketBits() | Chosen;
}

bool NewGameSetup::v3(NDS* nds) const
{
    return watch.box && Rd32(nds, watch.box + OffVersion) >= 3;
}

void NewGameSetup::answer(NDS* nds, u32 settings, u32 g, bool played)
{
    // (picks and the character before the answer: the game reads them all once it sees `answer`;
    // a v2 game's box ends before `gender`, so nothing is written past it)
    Wr32(nds, watch.box + OffPicks, picksWord());
    if (v3(nds))
    {
        Wr32(nds, watch.box + OffGender, g);
        Wr32(nds, watch.box + OffPrologue, played ? 1 : 0);
    }
    gender = g;
    prologuePlayed = played;
    Wr32(nds, watch.box + OffAnswer, settings);
}

// The live box is waiting: the skip-intro boot is answered at once, unseen; any other new game
// gets the page, fresh (a page still up for an older question is dropped)
bool NewGameSetup::ask(NDS* nds)
{
    drop();   // (a copy a reset moved can ask with no `lost`: whatever played for the old one stops)
    defaultsFromEnv();
    pocketOffered = Rd32(nds, watch.box + OffVersion) >= 4 && (Rd32(nds, watch.box + OffOffers) & OfferPocket);
    if (Rd32(nds, watch.box + OffSkipIntro) == 1)
    {
        // the skip-intro boot (tests, src/code/save/quick_continue.cpp): the start
        // IRON_NEW_GAME_START asks for (story / house / veteran), the character
        // IRON_NEW_GAME_CHARACTER's (else Nate), the Pocket Dimension if IRON_NEW_GAME_POCKET=1
        answer(nds, u32(modeBits()) | pocketBits() | Chosen, character, false);
        phase = Answered;
        printf("Duotone: skip-intro new game, start: %s, character: %s%s\n", ModeText[mode].key, GenderName(character),
               pocketBits() ? ", with the Pocket Dimension" : "");
        return true;
    }
    phase = Showing;
    gender = GenderNone;
    prologuePlayed = false;
    preset = PresetDuotone; customOff = 0; startPressed = false; area = AreaPresets; row = 0; padShown = false; pressed.clear();
    toTop();
    Wr32(nds, watch.box + OffAttach, 1);   // the page is up: the game waits as long as it takes
    ver++;
    return true;
}

// The page is up: the game gave up waiting (all on), or Start was pressed (the answer goes)
bool NewGameSetup::follow(NDS* nds)
{
    const u32 st = Rd32(nds, watch.box + OffState);
    if (st != StateAsk && st != StateShown) { phase = Answered; ver++; return true; }
    if (!startPressed) return false;
    printf("Duotone: new-game settings chosen: %s\n", Describe(u16(bits() | modeBits() | pocketBits())).toUtf8().constData());
    ver++;
    // the prologue next (every start keeps it: it holds the character's pick); the game waits on
    if (!OpeningOff() && v3(nds))
    {
        const QString err = opening.play(PrologueFile);
        if (err.isEmpty())
        {
            phase = Prologue;
            return true;
        }
        Platform::Log(Platform::LogLevel::Error, "Duotone: no prologue (%s): the picker asks instead\n", err.toUtf8().constData());
    }
    return answerOrPick(nds);
}

// The prologue is over (picked, or failed / stopped: then no pick, and the game's own movie stays)
bool NewGameSetup::prologueOver(NDS* nds)
{
    if (opening.busy()) return false;
    const Opening::Role who = opening.lastPick();
    if (who == Opening::Role::None)   // (failed or stopped before its choice)
    {
        printf("Duotone: the prologue ended with no pick\n");
        return answerOrPick(nds);
    }
    const u32 g = who == Opening::Role::Girl ? GenderGirl : GenderBoy;
    answer(nds, settingsWord(), g, true);
    phase = Answered;
    printf("Duotone: prologue over, character: %s\n", GenderName(g));
    ver++;
    return true;
}

// ---- the picker (Playwright, 2026-12-10, review L5) ----
// No prologue picked (IRON_OPENING=0, no timeline, a load or GL failure, a prologue stopped before
// its choice): a test's IRON_NEW_GAME_CHARACTER answers, else a plain "Nate or Rosa" in the
// Duotone look before Juniper, so the pick is never lost (`gender` 0 would mean a boy, unasked).
// A v2 game has no `gender` (and still asks itself): the answer goes as before.
bool NewGameSetup::answerOrPick(NDS* nds)
{
    if (character != GenderNone || !v3(nds))
    {
        answer(nds, settingsWord(), character, false);
        phase = Answered;
        ver++;
        return true;
    }
    phase = Picking;
    picker.open();
    printf("Duotone: the character picker is up\n");
    ver++;
    return true;
}

bool NewGameSetup::picking(NDS* nds)
{
    const u32 st = Rd32(nds, watch.box + OffState);
    if (st != StateAsk && st != StateShown) { phase = Answered; ver++; return true; }   // (gave up)
    if (!picker.done()) return false;
    answer(nds, settingsWord(), picker.choice(), false);
    phase = Answered;
    printf("Duotone: picked in the picker: %s\n", GenderName(picker.choice()));
    ver++;
    return true;
}

// The game waits at the new game's first event for the flight to Mom (state Flight, after a
// prologue on the story start): play opening/to_mom.json and say done when it ends, or done at
// once when there is none (Q21's flight is content still to make: the game then goes straight on
// to Mom's scene, as with the movie skipped)
bool NewGameSetup::flight(NDS* nds)
{
    if (!v3(nds)) return false;
    const u32 st = Rd32(nds, watch.box + OffState);
    if (phase == Flight)
    {
        if (st == StateFlight && opening.busy()) return false;
        Wr32(nds, watch.box + OffFlight, FlightDone);
        phase = Answered;
        ver++;
        return true;
    }
    if (st != StateFlight) return false;
    const u32 fl = Rd32(nds, watch.box + OffFlight);
    if (fl == FlightPlaying)
    {
        // (the game waits on a flight this app isn't playing: a save state made during it, loaded
        // into a fresh app): say done, or it would wait for ever
        Wr32(nds, watch.box + OffFlight, FlightDone);
        printf("Duotone: a flight to Mom nobody plays: on to her scene\n");
        return true;
    }
    if (fl != FlightNone) return false;
    // the character the game was answered with walks home: you, in your look (0 = a boy)
    const bool girl = Rd32(nds, watch.box + OffGender) == GenderGirl;
    const QString err = opening.play(ToMomFile(), girl ? Opening::Role::Girl : Opening::Role::Boy,
                                     OpeningScreen::Handover::ThroughWhite);
    if (!err.isEmpty())
    {
        Wr32(nds, watch.box + OffFlight, FlightDone);
        printf("Duotone: no flight to Mom (%s): on to her scene\n", err.toUtf8().constData());
        return true;
    }
    Wr32(nds, watch.box + OffFlight, FlightPlaying);
    phase = Flight;
    ver++;
    return true;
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

void NewGameSetup::togglePocket()
{
    if (!shown() || startPressed || !pocketOffered) return;
    pocket = !pocket;
    ver++;
}

// IRON_NEW_GAME_START=story|house|veteran and IRON_NEW_GAME_PICKS=<starter>,<partner> (tests,
// docs/DEBUGGING.md "New-game starts"), IRON_NEW_GAME_POCKET=1 (the Pocket Dimension on): what the
// page starts on, and the skip-intro boot's answer
void NewGameSetup::defaultsFromEnv()
{
    mode = ModeStory; starter = 1; partner = 1; modeRow = 0;
    pocket = qEnvironmentVariable("IRON_NEW_GAME_POCKET") == "1";
    // IRON_NEW_GAME_CHARACTER=boy|girl (Nate / Rosa; tools/debug/testapp.py CHARACTERS): the
    // character when no prologue picks one (IRON_OPENING=0, the skip-intro boot)
    const QString c = qEnvironmentVariable("IRON_NEW_GAME_CHARACTER").toLower();
    character = c == "girl" ? GenderGirl : c == "boy" ? GenderBoy : GenderNone;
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

// the D-pad: presets (Up / Down choose one), Right into the card: the rows in Custom, the Pocket
// Dimension's row, Start; Left back
void NewGameSetup::move(int dx, int dy)
{
    if (!padShown) { padShown = true; bringIntoView(cursorName()); ver++; return; }   // the first press only shows the highlight
    const bool custom = preset == PresetCustom;
    if (area == AreaPresets)
    {
        if (dy > 0 && preset == Presets - 1) { area = AreaMode; modeRow = 0; }   // on down to the start
        else if (dy) choose(std::clamp(preset + dy, 0, int(Presets) - 1));
        if (dx > 0) { area = custom ? int(AreaRows) : belowRows(); row = 0; }
    }
    else if (area == AreaMode)   // Left / Right pick in the row, Up / Down between rows
    {
        const int cur = modeRow == 0 ? mode : modeRow == 1 ? starter : partner;
        if (dx) pickIn(modeRow, std::clamp(cur + dx, 0, 2));
        else if (dy < 0) { if (modeRow > 0) modeRow--; else area = AreaPresets; }
        else if (dy > 0) { if (modeRow < modeRows() - 1) modeRow++; else area = belowRows(); }
    }
    else if (area == AreaRows)
    {
        if (dx < 0) area = AreaPresets;
        else if (dy > 0 && row == Features - 1) area = belowRows();
        else if (dy) row = std::clamp(row + dy, 0, Features - 1);
        else if (dx > 0) area = AreaStart;
    }
    else if (area == AreaPocket)
    {
        if (dx < 0) area = AreaPresets;
        else if (dy < 0 && custom) { area = AreaRows; row = Features - 1; }
        else if (dy < 0) { area = AreaMode; modeRow = modeRows() - 1; }   // (as Down from there comes here)
        else area = AreaStart;
    }
    else   // Start
    {
        if (dx < 0) area = AreaPresets;
        else if (dy < 0 && pocketOffered) area = AreaPocket;
        else if (dy < 0) { area = AreaMode; modeRow = modeRows() - 1; }
    }
    bringIntoView(cursorName());
    ver++;
}

void NewGameSetup::activate()
{
    if (!padShown) { padShown = true; bringIntoView(cursorName()); ver++; return; }
    if (area == AreaRows) toggle(row);
    else if (area == AreaPocket) togglePocket();
    else if (area == AreaMode) { if (modeRow < modeRows() - 1) modeRow++; else area = AreaStart; ver++; }
    else if (area == AreaStart) start();
    else if (preset == PresetCustom) { area = AreaRows; row = 0; ver++; }   // A on Custom: into its switches
    else { area = AreaStart; ver++; }                                    // A on a preset: on to Start
    bringIntoView(cursorName());
}

void NewGameSetup::pad(u32 mask)
{
    const u32 BtnA = 1 << 0, BtnB = 1 << 1, Start = 1 << 3, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;
    const u32 pressed = ~mask & 0xFFF, edge = pressed & ~prevPressed;
    prevPressed = pressed;
    if (!shown()) return;
    if (phase == Picking) { picker.pad(edge); return; }
    const u32 dirs = pressed & (Up | Down | Left | Right);
    const int dir = dirs & Right ? 1 : dirs & Left ? 2 : dirs & Up ? 3 : dirs & Down ? 4 : 0;
    bool step = false;
    if (!dir) repeatDir = 0;
    else if (dir != repeatDir || (edge & dirs)) { repeatDir = dir; repeatFrames = 18; step = true; }
    else if (--repeatFrames <= 0) { repeatFrames = 5; step = true; }
    if (step) move(dir == 1 ? 1 : dir == 2 ? -1 : 0, dir == 3 ? -1 : dir == 4 ? 1 : 0);
    if (edge & BtnA) activate();
    if (edge & BtnB) { if (area != AreaPresets) { area = AreaPresets; bringIntoView(cursorName()); ver++; } }
    if (edge & Start) start();
}

// ---- taps: both looks name what is tapped, and act() does it ----

std::vector<NewGameSetup::Place> NewGameSetup::places() const
{
    std::vector<Place> all;
    for (int i = 0; i < Presets; i++) all.push_back({Named(PresetText[i].key), presetRects[i]});
    for (int i = 0; i < Features; i++) all.push_back({Named(::Features[i].key), rowRects[i]});
    all.push_back({Named("pocket"), pocketRect});
    all.push_back({Named("start"), startRect});
    for (int i = 0; i < 3; i++)
    {
        all.push_back({Named(ModeText[i].key), modeRects[0][i]});
        all.push_back({Named(Starters[i].key), modeRects[1][i]});
        all.push_back({Named(Partners[i].key), modeRects[2][i]});
    }
    return all;
}

QString NewGameSetup::nameAt(QPointF at) const
{
    if (phase == Picking) return picker.nameAt(at);
    for (const Place& place : places()) if (place.rect.contains(at)) return place.name;
    return QString();
}

QRectF NewGameSetup::rectOf(const char* key) const
{
    const QString name = Named(key);
    if (art) return targets.rect(name);
    for (const Place& place : places()) if (place.name == name) return place.rect;
    return QRectF();
}

void NewGameSetup::act(const QString& name)
{
    if (phase == Picking) { picker.act(name); return; }
    padShown = false;   // a touch: the controller's highlight hides until it's used again
    for (int i = 0; i < Presets; i++) if (name == Named(PresetText[i].key)) { area = AreaPresets; choose(i); }
    for (int i = 0; i < Features; i++) if (name == Named(::Features[i].key) && preset == PresetCustom) { area = AreaRows; row = i; toggle(i); }
    if (name == Named("pocket")) { area = AreaPocket; togglePocket(); }
    if (name == Named("start")) { area = AreaStart; start(); }
    for (int i = 0; i < 3; i++)
    {
        const char* keys[3] = {ModeText[i].key, Starters[i].key, Partners[i].key};
        for (int r = 0; r < 3; r++) if (name == Named(keys[r])) { area = AreaMode; modeRow = r; pickIn(r, i); bringIntoView(name); }   // (what goes with a start stands under it)
    }
    ver++;
}

void NewGameSetup::press(int x, int y)
{
    const QPointF at(x, y);
    if (!art) { pressed = nameAt(at); return; }
    targets.press(at);
    if (phase != Showing) return;
    if (columnAt.contains(at)) column.press(at, host.clock().nowMs());
    else if (rules.maxTop() > 0) rules.press(at, rulesAt);
}

void NewGameSetup::drag(int x, int y)
{
    const QPointF at(x, y);
    if (!art || !shown()) return;
    targets.drag(at);
    const bool scrolls = column.drag(at, host.clock().nowMs()) || rules.drag(at);
    if (scrolls) targets.lost();   // (no tap any more)
    ver++;
}

// A tap: lifted on what it went down on. A lost touch (below 0) acts on nothing
void NewGameSetup::lift(int x, int y)
{
    const QPointF at(x, y);
    const QString was = std::exchange(pressed, QString());
    if (x < 0 || y < 0)
    {
        targets.lost();
        column.letGo();
        rules.letGo();
        return;
    }
    const bool pulled = column.lift(at, host.clock().nowMs()), rolled = rules.lift(at);
    if (pulled || rolled) { targets.lost(); ver++; return; }
    const QString name = art ? targets.lift(at) : nameAt(at) == was ? was : QString();
    if (!name.isEmpty()) act(name);
}

bool NewGameSetup::typeKey(const QString&, int qtKey)
{
    if (!shown()) return false;
    if (phase == Picking) return picker.typeKey(qtKey);
    if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) { start(); return true; }
    if (qtKey == Qt::Key_Up) { move(0, -1); return true; }
    if (qtKey == Qt::Key_Down) { move(0, 1); return true; }
    if (qtKey == Qt::Key_Left) { move(-1, 0); return true; }
    if (qtKey == Qt::Key_Right) { move(1, 0); return true; }
    if (qtKey == Qt::Key_Space) { activate(); return true; }
    return true;   // nothing else reaches the game meanwhile
}

bool NewGameSetup::numberKey(int digit)
{
    if (!shown() || phase == Picking || digit < 1 || digit > Presets) return false;
    area = AreaPresets;
    choose(digit - 1);
    return true;
}

QString NewGameSetup::testPick(const QJsonObject& a)
{
    if (!shown()) return "the new-game setup page isn't shown";
    if (phase == Picking) return picker.testPick(a);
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
    if (a.contains("pocket") && a["pocket"].toBool() != pocket)
    {
        if (!pocketOffered) return "this game is built without the Pocket Dimension";
        togglePocket();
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
    QStringList features;
    if (b == Known) features << "The original game's rules: plain Pokémon, no level cap, no battle numbers, Leaders with their whole team.";
    else
    {
        for (int i = 0; i < Features; i++) if (!(b & (1 << i))) features << QString::fromUtf8(::Features[i].on);
        for (int i = 0; i < Features; i++) if (b & (1 << i)) features << QString::fromUtf8(::Features[i].off);
    }
    const QStringList pocketLine = pocketBits() ? QStringList(QString::fromUtf8(PocketLine)) : QStringList();
    const QStringList startLine = mode == ModeStory ? QStringList() : QStringList(QString::fromUtf8(ModeText[mode].line));
    // (upright only about four lines fit, so what the player chose comes first: the Pocket
    // Dimension, then a start other than the story in place of the features)
    if (upright) return (pocketLine + (startLine.isEmpty() ? features : startLine)).join(" ");
    return (features + pocketLine + startLine).join(" ");
}

// ---- painting: which picture (paintScreen: NewGameSetupPaint.cpp) ----

void NewGameSetup::paint(QPainter& p, int winW, int winH, bool keepRects)
{
    if (!shown()) return;
    if (art) { paintLook(p, winW, winH, keepRects); return; }
    if (phase == Picking) { picker.paint(p, winW, winH, keepRects); return; }
    if (keepRects) { paintScreen(p, winW, winH); return; }
    QRectF rows[Features], pres[Presets], st = startRect, cr = cardRect, pk = pocketRect, modes[3][3];
    std::copy(rowRects, rowRects + Features, rows);
    std::copy(presetRects, presetRects + Presets, pres);
    std::copy(&modeRects[0][0], &modeRects[0][0] + 9, &modes[0][0]);
    const qreal sc = scale; const bool up = upright;
    paintScreen(p, winW, winH);
    std::copy(rows, rows + Features, rowRects);
    std::copy(pres, pres + Presets, presetRects);
    std::copy(&modes[0][0], &modes[0][0] + 9, &modeRects[0][0]);
    startRect = st; cardRect = cr; pocketRect = pk; scale = sc; upright = up;
}

QJsonObject NewGameSetup::state() const
{
    QJsonObject o;
    o["shown"] = shown();
    o["phase"] = phase == Looking ? "looking" : phase == Showing ? "showing" : phase == Prologue ? "prologue"
               : phase == Flight ? "flight" : phase == Picking ? "picking" : "answered";
    if (phase == Picking) o["picker"] = picker.state(art ? &targets : nullptr);
    o["gender"] = GenderName(gender);         // the answer's character (none before it, or none chosen)
    o["prologue"] = prologuePlayed;           // the answer said the prologue played
    o["mailbox"] = int(watch.box);
    o["preset"] = PresetText[preset].key;
    o["bits"] = int(bits());
    QJsonArray offKeys, rows, pres;
    for (int i = 0; i < Features; i++)
    {
        if (bits() & (1 << i)) offKeys.append(::Features[i].key);
        rows.append(QJsonObject{{"key", ::Features[i].key}, {"on", !(bits() & (1 << i))}, {"rect", RectJson(rectOf(::Features[i].key))}});
    }
    for (int i = 0; i < Presets; i++) pres.append(QJsonObject{{"key", PresetText[i].key}, {"rect", RectJson(rectOf(PresetText[i].key))}});
    o["off"] = offKeys;
    o["rows"] = rows;
    o["presets"] = pres;
    if (pocketOffered) o["pocket"] = QJsonObject{{"on", pocket}, {"rect", RectJson(rectOf("pocket"))}};
    o["start"] = RectJson(rectOf("start"));
    o["started"] = startPressed;
    o["explanation"] = explanation();
    o["cursor"] = QJsonObject{{"area", area}, {"row", row}, {"mode_row", modeRow}, {"shown", padShown}};
    o["mode"] = ModeText[mode].key;
    o["starter"] = Starters[starter].key;
    o["partner"] = Partners[partner].key;
    QJsonArray mrects;
    for (int r = 0; r < 3; r++)
        for (int i = 0; i < 3; i++)
        {
            const char* key = r == 0 ? ModeText[i].key : r == 1 ? Starters[i].key : Partners[i].key;
            const QRectF at = rectOf(key);
            if (!at.isEmpty()) mrects.append(QJsonObject{{"row", r}, {"key", key}, {"rect", RectJson(at)}});
        }
    o["modes"] = mrects;
    o["upright"] = !art && upright;
    if (art) o["scroll"] = QJsonObject{{"column", column.json()}, {"rules", rules.json()}, {"column_sign", moreColumn.state()}, {"rules_sign", moreRules.state()},
                                       {"column_at", RectJson(columnAt)}, {"rules_at", RectJson(rulesAt)}};
    return o;
}
