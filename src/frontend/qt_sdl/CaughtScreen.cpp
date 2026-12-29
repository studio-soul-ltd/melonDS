/*
    Duotone: the caught screen (GPL-3.0, same as melonDS). What and why: CaughtScreen.h and
    docs/MENUS.md "The caught screen".
*/
#include "CaughtScreen.h"

#include <QJsonArray>
#include <algorithm>
#include <cstring>
#include <iterator>

#include "AffixRead.h"
#include "AffixScreens.h"
#include "AffixStats.h"
#include "CaughtScreenLook.h"
#include "GameData.h"
#include "IronEngine.h"
#include "NDS.h"
#include "NDSCart.h"
#include "TextUI.h"

using namespace melonDS;

namespace
{
// the game's facts (CaughtScreen.h)
const u32 SetupResult = 0xA8, SetupPlace = 0xAC, SetupFoeParty = 0x28;
const u32 ResultCaught = 5;
const u32 GameDataParty = 0x194, SaveParty = 0x18E00, SaveDex = 0x21400, DexCaught = 8, DexBytes = 0x54;
const u32 PartyRecord = 220;
const char SetupName[] = "btl_setup.c";
const u32 HeapNameToData[2] = {0x18, 0x1C}, HeapNameFromHeader = 0x14;
const u16 HeapUsed = 0x5544;
const int RegionalFile = 826, NotRegional = 999;
const u32 BtnA = 1 << 0, BtnB = 1 << 1, BtnStart = 1 << 3, BtnRight = 1 << 4, BtnLeft = 1 << 5, BtnUp = 1 << 6, BtnDown = 1 << 7,
          BtnR = 1 << 8, BtnL = 1 << 9;   // (the DS's bits)

bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }
u32 Rd32(NDS* nds, u32 a) { u32 v; memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 4); return v; }
u16 Rd16(NDS* nds, u32 a) { u16 v; memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 2); return v; }
u8 Rd8(NDS* nds, u32 a) { return nds->MainRAM[a & nds->MainRAMMask]; }

bool Disabled()
{
    static const bool off = qEnvironmentVariable("IRON_NO_CAUGHT") == "1";
    return off;
}


}  // namespace

// ---------------------------------------------------------------- data

CaughtScreen::CaughtScreen(const OverlayClock& c, AppShellHost& host, TextUI& text)
    : overlay(c), clock(c), look(std::make_unique<NewLook>(*this, host, text)) {}
CaughtScreen::~CaughtScreen() = default;

const QString& CaughtScreen::Line(const std::vector<QString>& v, int i)
{
    static const QString none;
    return i >= 0 && i < int(v.size()) ? v[i] : none;
}

const char* CaughtScreen::NatureName(int nature)
{
    static const char* const names[25] = {"Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish",
                                          "Lax", "Timid", "Hasty", "Serious", "Jolly", "Naive", "Modest", "Mild", "Quiet",
                                          "Bashful", "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky"};
    return names[((nature % 25) + 25) % 25];
}

void CaughtScreen::load(const std::string& romDir)
{
    if (loaded || romDir.empty()) return;
    loaded = true;
    GameData::Open(romDir);
    GameData::SpriteForms(sprites);
}

void CaughtScreen::loadRom(const u8* r, u32 len)
{
    if (r == rom) return;
    rom = r;
    chain.clear(); regional.clear(); categories.clear(); entries.clear(); heights.clear(); weights.clear();
    sprites.setRom(r, len);
    if (!r) return;
    auto words = [](const std::vector<u8>& d) {
        std::vector<u16> out(d.size() / 2);
        for (size_t i = 0; i < out.size(); i++) out[i] = u16(d[2 * i] | d[2 * i + 1] << 8);
        return out;
    };
    u32 n = 0;
    if (const u8* lists = sprites.romFile("a/0/9/7", n)) chain = words(PokeSprite::NarcMember(lists, n, 0));
    if (const u8* narc = sprites.romFile("a/0/1/6", n)) regional = words(PokeSprite::NarcMember(narc, n, RegionalFile));
    if (const u8* narc = sprites.romFile("a/0/0/2", n))
    {
        categories = GameData::TextLines(narc, n, 464);
        entries = GameData::TextLines(narc, n, 442);
        heights = GameData::TextLines(narc, n, 451);
        weights = GameData::TextLines(narc, n, 471);
    }
}

QString CaughtScreen::speciesName(int sp) const
{
    const QString n = GameData::SpeciesName(sp);
    return n.isEmpty() ? QString("Pokémon %1").arg(sp) : n;
}

int CaughtScreen::unovaNumber() const
{
    return mon.species < int(regional.size()) && regional[mon.species] != NotRegional ? regional[mon.species] : 0;
}

QString CaughtScreen::category() const
{
    QString cat = Line(categories, dexIndex(mon.species, mon.form));
    if (cat.isEmpty()) return cat;
    if (!cat.contains("Pok")) cat += QString::fromUtf8(" Pokémon");
    return "the " + cat;
}

// a form's Pokedex index (its text): the species itself for form 0, else along the chain
int CaughtScreen::dexIndex(int species, int form) const
{
    int i = species;
    for (int f = 0; f < form; f++)
    {
        if (i < 0 || i >= int(chain.size()) || chain[i] == 0) return species;
        i = chain[i];
    }
    return i;
}

// one 220-byte record (party form), read by the game data reader
bool CaughtScreen::readMon(NDS* nds, u32 at, Mon& m) const
{
    m = Mon();
    DuoMon d;
    if (!InRAM(at) || !GameData::Record(nds, at, d)) return false;
    m.valid = true;
    m.species = d.species;
    m.shiny = d.shiny;
    m.ability = d.ability;
    m.gender = d.gender;
    m.form = d.form;
    m.nature = d.nature % 25;
    m.level = d.level;
    m.rarity = d.rarity;
    m.veteranType = GameData::Signed(d.veteran_type);
    m.item = d.item;
    m.hp = d.hp;
    for (int i = 0; i < 6; i++) m.stats[i] = d.stats[i];
    for (int i = 0; i < 4; i++) { m.moves[i] = d.moves[i]; m.pp[i] = d.pp[i]; m.ppUps[i] = d.pp_ups[i]; }
    if (!affixesOn) m.rarity = d.rarity = d.prefix_count = d.suffix_count = 0;   // (as the summary, AffixScreens.cpp)
    m.record = d;
    m.affixes = AffixRead::Of(d);
    sayMewsMove(nds, m);
    return m.species > 0;
}

// The words of "Taught by Mew" on a catch: the move, and the one of its own that made room for it
void CaughtScreen::sayMewsMove(NDS* nds, Mon& m) const
{
    for (AffixLines::Line& line : m.affixes)
    {
        if (!line.taught) continue;
        const QString learned = GameData::MoveNamed(line.taught);
        const int gone = IronEngine::MadeRoom(nds, m.record.pid);
        m.mewsMove = gone ? QString("Mew taught it %1 in place of %2. %2 is on its Moves page.").arg(learned, GameData::MoveNamed(gone))
                          : QString("Mew taught it %1.").arg(learned);
        line.plain.text = line.numbered.text = m.mewsMove;
    }
}

// The battle's BtlSetup: the heap block named "btl_setup.c" in use (its data 0x18 after the name,
// 2026-12-03; 0x1C also tried), checked by its foe party pointer
u32 CaughtScreen::findSetup(NDS* nds, u32* header) const
{
    const u8* ram = nds->MainRAM;
    const u32 size = std::min<u32>(nds->MainRAMMask + 1, 0x400000);
    const u32 len = sizeof(SetupName);   // (with its 0)
    u32 first = 0, firstHeader = 0;
    for (u32 o = HeapNameFromHeader; o + len <= size; o += 4)
    {
        if (ram[o] != 'b' || memcmp(ram + o, SetupName, len) != 0) continue;
        u16 used;
        memcpy(&used, ram + o - HeapNameFromHeader, 2);
        if (used != HeapUsed) continue;
        for (u32 d : HeapNameToData)
        {
            const u32 s = 0x02000000 + o + d;
            const u32 party = Rd32(nds, s + SetupFoeParty);
            if (!InRAM(party) || Rd32(nds, party) != 6 || Rd32(nds, party + 4) > 6) continue;
            // (more than one live setup: the one that says "caught" wins)
            if (Rd32(nds, s + SetupResult) == ResultCaught) { if (header) *header = 0x02000000 + o - HeapNameFromHeader; return s; }
            if (!first) { first = s; firstHeader = 0x02000000 + o - HeapNameFromHeader; }
        }
    }
    if (header) *header = firstHeader;
    return first;
}

// ---------------------------------------------------------------- the flow (emulator thread)

void CaughtScreen::start(NDS* nds, u32 setup)
{
    const u32 party = Rd32(nds, setup + SetupFoeParty);
    const u32 place = Rd8(nds, setup + SetupPlace);   // (a u8: the u16 after it carries a double's other catches)
    Mon m;
    if (place >= 6 || !readMon(nds, party + 8 + PartyRecord * place, m))
    {
        // (the record may still be being written as the result is set: try again for ~1.5 s,
        // then leave it to the game's own screens)
        if (++readTries > 90) { phase = Done; ver++; }
        return;
    }
    mon = m;
    shownPlace = int(place);
    isNew = mon.species >= 1 && (mon.species - 1) / 8 < int(caughtBefore.size())
            && !(caughtBefore[(mon.species - 1) / 8] >> ((mon.species - 1) & 7) & 1);
    spriteOk = sprites.hasRom() && sprites.render(mon.species, mon.form, mon.gender == 1, mon.shiny, false, front, back);
    phase = Starting;
    startFrames = finishFrames = pressTimer = namingFrames = 0;
    pressA = false;
    finalName.clear();
    nameLen = 0;
    nameMax = 10;
    early.clear();
    earlyName.clear();
    ask = Ask::None;
    step = Step::Caught;
    focus = 0;
    padUsed = false;
    heldOff = 0;
    tab = mon.affixCount() ? 3 : 0;   // (as the summary card: Affixes first when it has some)
    openAffix = 0;
    asked.reset();
    hits.clear();
    clock.restart();
    look->begin();
    ver++;
}

void CaughtScreen::frame(NDS* nds, bool inBattle, bool battleLoaded, bool onField, u32 playerState, TextUI& text,
                         PocketWarnings::Goes whereNow, bool affixesNow)
{
    affixesOn = affixesNow;
    if (Disabled()) return;
    sinceShown = shown() ? 0 : std::min(sinceShown + 1, 1 << 20);
    auto* cart = nds->NDSCartSlot.GetCart();
    loadRom(cart ? cart->GetROM() : nullptr, cart ? cart->GetROMLength() : 0);
    // a battle starts: forget the last one; note what the Pokedex and the party hold now
    if (inBattle && !wasLoaded)
    {
        wasLoaded = true;
        setupAddr = setupHdr = 0;
        readTries = 0;
        if (phase == Done) phase = Idle;
        caughtBefore.clear();
        partyBefore = -1;
        goes = whereNow;
        if (playerState)
        {
            const u32 party = Rd32(nds, playerState - 0x114 + GameDataParty);
            if (InRAM(party) && Rd32(nds, party) == 6)
            {
                partyBefore = int(Rd32(nds, party + 4));
                const u32 dex = party - SaveParty + SaveDex + DexCaught;
                for (u32 i = 0; i < DexBytes; i++) caughtBefore.push_back(Rd8(nds, dex + i));
            }
        }
    }
    // The battle's proc lives (its closing, the Pokedex page, the name screen, "sent to the PC")
    // as long as its BtlSetup heap block is in use. That, not the battle overlay's code (which
    // the Pokedex page can load over: seen on Windows test windows, 2026-12-03) nor the field
    // flag (which follows it), says when the battle is really over.
    (void)battleLoaded;
    if (setupAddr && !(InRAM(setupHdr) && Rd16(nds, setupHdr) == HeapUsed)) setupAddr = setupHdr = 0;
    // found while the battle runs, so the hand-over is seen the frame the result says "caught"
    if (inBattle && !setupAddr && (scanFrames++ % 30) == 0) setupAddr = findSetup(nds, &setupHdr);
    bool over = false;
    if (!inBattle && wasLoaded && (!setupAddr || Rd32(nds, setupAddr + SetupResult) != ResultCaught)
        && (scanFrames++ % 8) == 0)
    {
        setupAddr = findSetup(nds, &setupHdr);
        over = !setupAddr;
    }
    if (!inBattle && (over || (!wasLoaded && onField)))
    {
        if (shown()) ver++;
        if (phase != Idle && phase != Done) pressA = false;
        phase = Idle;
        wasLoaded = false;
        setupAddr = setupHdr = 0;
        return;
    }
    if (phase == Idle && !inBattle && wasLoaded)
    {
        // the battle's closing has handed over: was it a catch?
        if (setupAddr && Rd32(nds, setupAddr + SetupResult) == ResultCaught) start(nds, setupAddr);
        return;
    }
    if (phase == Idle || phase == Done) return;
    // a wild double's next catch (Duotone's catches.cpp names it in +0xAC once the last one is put
    // away, then runs the game's steps again): the next card, as the game shows its Pokedex page
    if ((phase == Naming || phase == Finishing) && setupAddr && Rd32(nds, setupAddr + SetupResult) == ResultCaught
        && int(Rd8(nds, setupAddr + SetupPlace)) != shownPlace)
    {
        nextCatch(nds);
        return;
    }
    QString name;
    int len = 0, max = 10;
    const bool nameUp = text.namingText(name, len, max);
    switch (phase)
    {
    case Starting:
        startFrames++;
        if (nameUp) { nameScreenUp(text, len); break; }
        // A through the Pokedex page and the nickname question (A = Yes): held 4 frames of 20
        pressA = startFrames > 6 && (pressTimer++ % 20) < 4;
        if (startFrames > 1800) { phase = Done; pressA = false; ver++; }   // never came: the game's screens
        break;
    case Naming:
        namingFrames++;
        if (!nameUp) { phase = Finishing; finishFrames = 0; pressTimer = 0; ver++; break; }
        if (name != finalName || len != nameLen) { finalName = name; nameLen = len; nameMax = max; ver++; }
        break;
    case Finishing:
        finishFrames++;
        // the game's last lines (where it went) at full speed: A held 4 frames of 20
        pressA = finishFrames > 50 && (pressTimer++ % 20) < 4;
        if (finishFrames > 1500) { phase = Done; pressA = false; ver++; }
        break;
    default: break;
    }
    look->frame();
}

// The next catch of a wild double: the one shown is put away (into the party when there was room:
// one place fewer; its species now caught), and the next one's card starts.
void CaughtScreen::nextCatch(NDS* nds)
{
    if (partyBefore >= 0 && partyBefore < 6) partyBefore++;
    const int bit = mon.species - 1;
    if (bit >= 0 && bit / 8 < int(caughtBefore.size())) caughtBefore[bit / 8] |= u8(1 << (bit & 7));
    pressA = false;
    readTries = 0;
    start(nds, setupAddr);
    if (phase != Starting) { phase = Done; ver++; }   // (its record unreadable: the game's own screens)
}

// The game's name screen is up: our keys drive it from here. What the player did meanwhile is
// done now: the keys typed (after deleting what an A of ours may have typed), then Done / Keep.
void CaughtScreen::nameScreenUp(TextUI& text, int len)
{
    phase = Naming;
    namingFrames = 0;
    text.namingFocusOK(padUsed && step == Step::Name);   // (the controller: A on OK = Done; a phone's flat keys: the first key)
    for (int i = 0; i < len; i++) text.typeKey(QString(), Qt::Key_Backspace);
    for (const auto& [k, s] : early) text.typeKey(s, k);
    early.clear();
    look->nameScreenUp();
    if (ask != Ask::None) sendKeep(text, ask == Ask::Keep);
    cryReq = mon.species;
    pressA = false;
    ver++;
}

void CaughtScreen::pad(u32& mask, TextUI& text)
{
    if (!shown()) { lastMask = mask; return; }
    const u32 pressed = lastMask & ~mask & 0xFFF;
    lastMask = mask;
    if (look->on())
    {
        heldOff &= ~mask;   // (a button still held from the press that opened the nickname isn't one on its keys)
        look->buttons(pressed, ~mask & 0xFFF & ~heldOff);
    }
    else if (phase == Naming && step == Step::Name && ask == Ask::None)
    {
        // our keys (the text overlay's controller); a button still held from the press that
        // opened this step is not a press on them
        heldOff &= ~mask;
        u32 keys = mask | heldOff;
        text.gamepad(keys);
    }
    else if (pressed && phase != Finishing && ask == Ask::None) navigate(pressed, text);
    mask = 0xFFF;   // nothing of the player's reaches the game: the keyboard taps it, we press A
    if (pressA) mask &= ~u32(BtnA);
}

void CaughtScreen::sendKeep(TextUI& text, bool keep)
{
    if (keep) for (int i = 0; i < std::max(nameLen, 10); i++) text.typeKey(QString(), Qt::Key_Backspace);
    text.typeKey(QString(), Qt::Key_Return);
}

bool CaughtScreen::wentToBox(PocketWarnings::Goes why)
{
    // the catch's only with a full party (else it joined the party: not this Pokemon), and while
    // the screen is up or has just gone (the deposit comes as the battle ends, its bit a frame
    // later)
    if (partyBefore < 6 || (!shown() && sinceShown > ClaimFrames)) return false;
    if (goes != why)
    {
        goes = why;
        ver++;
    }
    return true;
}

// ---------------------------------------------------------------- the steps

void CaughtScreen::go(Step to, bool byPad, TextUI& text)
{
    step = to;
    padUsed = byPad;
    if (to == Step::Caught) focus = 0;
    if (to == Step::Details) setTab(tab);
    if (to == Step::Name)
    {
        heldOff = ~lastMask & 0xFFF;
        // our keys and the controller's key on OK (a phone's flat keys: the first key), shown when the
        // controller opened the step (still Starting: nameScreenUp does it)
        if (phase == Naming) text.namingFocusOK(byPad);
    }
    look->stepped();
    ver++;
}

void CaughtScreen::finish(TextUI& text, Ask a)
{
    if (phase == Naming) sendKeep(text, a == Ask::Keep);
    ask = a;   // (Naming: the card shows what happens until the name screen closes)
    ver++;
}

void CaughtScreen::press(Hit h, int index, TextUI& text, bool byPad)
{
    switch (h)
    {
    case Hit::Nickname: go(Step::Name, byPad, text); break;
    case Hit::Details: go(Step::Details, byPad, text); break;
    case Hit::Done: finish(text, step == Step::Name ? Ask::Done : Ask::Keep); break;   // (step 1: keeps the name)
    case Hit::Keep: finish(text, Ask::Keep); break;
    case Hit::Back: go(Step::Caught, byPad, text); break;
    case Hit::Affix: pressAffix(index, !byPad); break;
    case Hit::Tab: setTab(index); padUsed = byPad; break;
    }
}

void CaughtScreen::pressAffix(int index, bool held)
{
    stepOnLift = held && openAffix == index;
    if (openAffix != index) { asked.reset(); openAffix = index; }
    else if (!held && asked.openOn() == index) { asked.reset(); openAffix = -1; }
    else if (!held) asked.toggle(index);
    if (held) asked.press(index, AffixLines::NowMs());
    focus = index;
    ver++;
}

void CaughtScreen::lifted(bool lost)
{
    const bool numbers = asked.openOn() >= 0 && asked.openOn() == asked.pressedOn();
    if (!asked.release(lost || !stepOnLift, AffixLines::NowMs())) return;
    if (numbers && asked.openOn() < 0) openAffix = -1;   // (the click that ends the numbers closes it)
    ver++;
}

int CaughtScreen::detailItems() const { return (tab == 3 ? mon.affixCount() : 0) + 2; }

void CaughtScreen::setTab(int t)
{
    tab = (t + 4) % 4;
    const int rows = detailItems() - 2;
    focus = rows > 0 ? 0 : rows;   // the first affix, else Give a nickname
    openAffix = rows > 0 ? 0 : -1;
    asked.reset();
    ver++;
}

// The controller on steps 1 and 2 (active-high presses). The first direction pressed only shows
// where its place is; A presses what is there.
void CaughtScreen::navigate(u32 pressed, TextUI& text)
{
    const bool show = !padUsed && (pressed & (BtnUp | BtnDown | BtnLeft | BtnRight));
    padUsed = true;
    ver++;
    if (show) return;
    if (step == Step::Caught)
    {
        if (pressed & BtnLeft) focus = (focus + 2) % 3;
        if (pressed & BtnRight) focus = (focus + 1) % 3;
        if (pressed & BtnStart) { finish(text, Ask::Keep); return; }
        if (pressed & BtnA) press(focus == 0 ? Hit::Nickname : focus == 1 ? Hit::Details : Hit::Done, 0, text, true);
        return;
    }
    if (step != Step::Details) return;
    const int rows = detailItems() - 2;
    if (pressed & (BtnL | BtnR)) { setTab(tab + ((pressed & BtnR) ? 1 : -1)); return; }
    if (pressed & (BtnLeft | BtnRight))
    {
        if (focus >= rows) focus = focus == rows ? rows + 1 : rows;   // the two buttons
        else { setTab(tab + ((pressed & BtnRight) ? 1 : -1)); return; }
    }
    if (pressed & BtnUp) focus = std::max(0, std::min(focus, rows) - 1);
    if ((pressed & BtnDown) && focus < rows) focus++;
    if ((pressed & (BtnUp | BtnDown)) && focus < rows && openAffix != focus) { openAffix = focus; asked.reset(); }   // (moving onto an affix opens it)
    if (pressed & BtnB) { go(Step::Caught, true, text); return; }
    if (pressed & BtnA)
    {
        if (focus < rows) press(Hit::Affix, focus, text, true);
        else press(focus == rows ? Hit::Nickname : Hit::Back, 0, text, true);
    }
}

void CaughtScreen::typeEarly(int qtKey, const QString& s)
{
    if (early.size() >= 32) return;
    early.push_back({qtKey, s});
    if (qtKey == Qt::Key_Backspace || qtKey == Qt::Key_Delete) earlyName.chop(1);
    else for (QChar c : s) if (c.isPrint() && earlyName.size() < nameMax) earlyName += c;
    ver++;
}

QString CaughtScreen::nameShown(bool& typed) const
{
    const QString& name = phase == Starting ? earlyName : finalName;
    typed = !name.isEmpty();
    return typed ? name : speciesName(mon.species);
}

// ---------------------------------------------------------------- input (GUI thread)

bool CaughtScreen::click(int x, int y, TextUI& text)
{
    if (!shown()) return false;
    if (look->on()) { look->press({x, y}); return true; }
    if (phase == Finishing || ask != Ask::None) return true;
    for (auto it = hits.rbegin(); it != hits.rend(); ++it)
        if (it->r.contains(x, y)) { press(it->what, it->index, text, false); return true; }
    if (step == Step::Name && phase == Naming) text.click(x, y);   // our keys (TextUI's): typed when lifted
    return true;
}

void CaughtScreen::drag(int x, int y, TextUI& text)
{
    if (look->on()) look->drag({x, y});
    else text.drag(x, y);
}

void CaughtScreen::release(int x, int y, bool lost, TextUI& text)
{
    if (look->on()) { look->release({x, y}, lost); return; }
    lifted(lost);
    text.release(x, y);
}

bool CaughtScreen::scrollStick(float y) { return look->scrollStick(y); }

bool CaughtScreen::typeKey(const QString& s, int qtKey, TextUI& text)
{
    if (!shown()) return false;
    if (look->on()) { look->key(qtKey, s); return true; }
    if (phase == Finishing || ask != Ask::None) return true;
    const bool enter = qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter;
    if (step == Step::Name)
    {
        if (qtKey == Qt::Key_Escape) finish(text, Ask::Keep);
        else if (enter) finish(text, Ask::Done);
        else if (phase == Starting) typeEarly(qtKey, s);
        else text.typeKey(s, qtKey);
        return true;
    }
    if (step == Step::Caught)
    {
        if (qtKey == Qt::Key_Left || qtKey == Qt::Key_Right)
        {
            if (padUsed) focus = (focus + (qtKey == Qt::Key_Right ? 1 : 2)) % 3;
            padUsed = true;
            ver++;
        }
        else if (enter) press(!padUsed || focus == 0 ? Hit::Nickname : focus == 1 ? Hit::Details : Hit::Done, 0, text, false);
        else if (qtKey == Qt::Key_D) press(Hit::Details, 0, text, false);
        else if (qtKey == Qt::Key_Escape) press(Hit::Done, 0, text, false);
        return true;
    }
    // step 2: the arrows as the controller's D-pad, Enter = A, Esc / Backspace = Back
    u32 pad = 0;
    if (qtKey == Qt::Key_Up) pad = BtnUp;
    else if (qtKey == Qt::Key_Down) pad = BtnDown;
    else if (qtKey == Qt::Key_Left) pad = BtnLeft;
    else if (qtKey == Qt::Key_Right) pad = BtnRight;
    else if (enter) pad = BtnA;
    else if (qtKey == Qt::Key_Escape || qtKey == Qt::Key_Backspace) { go(Step::Caught, false, text); return true; }
    if (pad) navigate(pad, text);
    return true;
}

QJsonObject CaughtScreen::state() const
{
    static const char* names[] = {"idle", "starting", "naming", "finishing", "done"};
    static const char* steps[] = {"caught", "details", "name"};
    static const char* hitNames[] = {"nickname", "details", "done", "back", "keep", "tab", "affix"};
    static_assert(std::size(hitNames) == size_t(Hit::Affix) + 1, "a name for each Hit");
    QJsonObject o;
    o["phase"] = names[phase];
    o["step"] = steps[int(step)];
    o["tab"] = tab;
    o["open_affix"] = openAffix;
    QJsonArray lines;   // each affix as it says itself now (AffixLines.h)
    for (int i = 0; i < mon.affixCount(); i++) lines.append(AffixLines::Json(mon.affixes[i].shown(asked.numbers(i))));
    o["affix_lines"] = lines;
    o["affix_help"] = AffixLines::HelpFor(affixKey, "an affix").full();
    o["focus"] = padUsed ? focus : -1;
    o["asked"] = ask == Ask::None ? "" : ask == Ask::Done ? "done" : "keep";
    o["affixes"] = mon.affixCount();
    const AffixStats with = AffixStats::Of(mon.record, affixesOn);
    o["stats"] = with.shownJson();   // (tests: the Stats tab's numbers and the affix's line under each)
    o["stat_lines"] = with.linesJson();
    o["shown"] = shown();
    o["species"] = mon.species;
    o["place"] = shownPlace;   // its place in the foe's party (a wild double: one card per catch)
    o["form"] = mon.form;
    o["level"] = mon.level;
    o["nature"] = NatureName(mon.nature);
    o["rarity"] = mon.rarity;
    o["moves"] = QJsonArray{mon.moves[0], mon.moves[1], mon.moves[2], mon.moves[3]};
    o["mews_move"] = mon.mewsMove;
    o["new"] = isNew;
    o["to_pc"] = toPC() && goes != PocketWarnings::Goes::Store;
    o["to_store"] = toPC() && goes == PocketWarnings::Goes::Store;   // the Pocket Dimension's store takes it
    o["goes"] = toPC() ? PocketWarnings::Key(goes) : "party";   // and why the PC (PocketWarnings::Goes)
    bool typed = false;
    o["name"] = finalName;
    o["shown_name"] = nameShown(typed);
    o["name_selected"] = !typed;   // the box shows the species' name selected: typing replaces it
    o["sprite"] = spriteOk;
    // what can be tapped now, as last painted: {"done": [x, y, w, h], "affix1": ...}
    auto rect = [](const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; };
    QJsonObject b;
    for (const HitRect& h : hits)
        b[h.what == Hit::Affix || h.what == Hit::Tab ? QString("%1%2").arg(hitNames[int(h.what)]).arg(h.index) : QString(hitNames[int(h.what)])] = rect(h.r);
    o["buttons"] = b;
    o["field"] = rect(fieldRect);
    look->addTo(o);
    return o;
}
