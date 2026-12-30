/*
    Duotone text overlay for melonDS (GPL-3.0, same as melonDS).
    See TextUI.h.
*/

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>
#include <QJsonArray>
#include "GameData.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainterPath>

#include "TextUI.h"
#include "TextUIShared.h"
#include "BattleLayers.h"
#include "TextWindowTiles.h"
#include "PanelStyle.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"

using namespace melonDS;
using namespace TextUIShared;

namespace
{
// Message printer (GFL print stream task, found in save states 1-8 of 2026-11-18). The task
// struct holds the text cursor (a pointer into the STRBUF being printed); the task function
// pointer sits 0x38 bytes after it and the BMPWIN it prints into 0xC bytes before it.
const u32 PrinterTask = 0x02021FB5, PrinterTaskFromCursor = 0x38, PrinterWinFromCursor = 0xC;
// The printer at a scroll (F000 BE00, card m8grx434; found 2026-12-08 by reading the window's
// bitmap and the struct every frame, Aspertia's Pokemon Center): u8 at cursor - 0x14 = 1 while
// it waits for A (a scroll or a page), 0 while it runs, 2 when the text is done; u8 at cursor
// + 0xB = how far the window has scrolled toward the next line, 4 DS pixels a frame up to 16
// (one line, 4 frames). At a scroll the cursor is past the code and its new line already while
// the game waits for A, and stays there until the box has scrolled. Read only there (readMessage).
const u32 PrinterWaitFromCursor = 0x14, PrinterScrolledFromCursor = 0xB;
const u8 PrinterWaits = 1, PrinterRuns = 0;
// GFL BMPWIN: u16 magic, u8 frame (BG 0-3 main engine, 4-7 sub engine), x, y, w, h in tiles.
// A freed window loses the magic.
const u16 BmpWinMagic = 0x7FB2;
const u32 BmpWinFirstTile = 0x0A;   // u16: the first of the w x h tiles it owns in its layer's tile set
// STRBUF: u16 capacity, u16 length, u32 magic, then the text (u16 units).
const u32 StrbufMagic = 0xB6F8D2EC;
// BmpMenuList work (heap block named "bmp_menulist.c"; header 0x30 bytes before, name at
// -0x1C, 0x5544 = block in use): +0 item array (STRBUF*, u32 param), +0x0C item count,
// +0x0E rows shown, +0x18 caller's work, +0x24 -> PRINT_UTIL whose +0 is the BMPWIN,
// +0x40 first row shown, +0x42 cursor row.
const char MenuListName[] = "bmp_menulist.c";
// Signs (and other windows printed all at once): heap block "field_msgbg.c", +0 BMPWIN,
// +0x0C the STRBUF with the whole text. (State 1 of 2026-11-18: Aspertia City sign.)
const char MsgBgName[] = "field_msgbg.c";
const u32 MsgBgText = 0x0C;
// Poke Mart: the list's caller work is the shop struct, which points back at the list
// (+0x1CC). +0x0C -> money (u32), +0x20 items (u32 item, u32 price; count u32 at +0x188),
// windows: +0x18C "Money", +0x190 the amount, +0x1A0 the item description.
const u32 ShopList = 0x1CC, ShopMoney = 0x0C, ShopItems = 0x20, ShopCount = 0x188;
const u32 ShopMoneyLabelWin = 0x18C, ShopMoneyWin = 0x190, ShopDescWin = 0x1A0;
const u32 ShopQtyWin[2] = {0x198, 0x19C};   // "how many?": (1, 15, 15, 2) and (18, 15, 13, 2)
// "how many?" (found with save state 1 of 2026-11-19, Qualot Berry x4): item, unit price,
// quantity; the bag at +0x10 (= GameData + 0x190): pockets of (u16 item, u16 count): items
// 310, key items 83, TMs 109, medicine 48, berries 64 = 614 entries
const u32 ShopMsgWin = 0x1A4, ShopMsgText = 0x1C0;
const u32 ShopQtyItem = 0x224, ShopUnitPrice = 0x228, ShopQty = 0x230, ShopBag = 0x10, BagEntries = 614;
const u32 ShopMaxItems = 45;

// Bag (overlay 142 at 0x21998c0, found with save states 1-6 of 2026-11-19). Its work is a
// "procsys.c" heap block (0x1F70 bytes): +0x10 mode (0 field, 4 Poke Mart Sell), +0x14 the saved
// cursor record, +0x18 the bag's items (save data), +0x4FC the step function, +0x528/+0x52C
// message STRBUFs (+0x52C = the expanded text shown), +0x79C the task menu (item menu, Yes/No),
// +0x814 the sell quantity, +0x82C pocket (0 Items, 1 Medicine, 2 TMs, 3 Berries, 4 Key, 5 Free
// Space), +0x830 cursor row (0-5), +0x834 scroll (from -1): index = row + scroll + 1
// (ov142 0x2199978), +0x83C a temporary list at +0x24 is shown instead, +0x848 the item menu's
// action per entry, +0x8A0 the item picked, +0x8C8 Free Space list (+0xC: 8-byte entries, u16
// item, u32 shown = 1 at +4; +0x1404: u8 per item, in the bag).
const u32 BagCode = 0x2199978, BagCode0 = 0x01092183, BagCode1 = 0x1D095842;   // the index function
const u32 BagOvStart = 0x21998C0, BagOvEnd = 0x21A16A0;
const u32 BagStepBrowse = 0x219A851, BagStepMenu = 0x219A4D1, BagStepQty = 0x219B0A1, BagStepConfirm = 0x219B1A1;
const u32 BagMode = 0x10, BagItems = 0x18, BagStepFn = 0x4FC, BagMsg = 0x52C, BagTaskMenu = 0x79C,
          BagQty = 0x814, BagPocket = 0x82C, BagRow = 0x830, BagScroll = 0x834, BagTempFlag = 0x83C,
          BagTempList = 0x24, BagActions = 0x848, BagSelItem = 0x8A0, BagFree = 0x8C8;
// pockets in the save (bag items): byte offset and slots, by the bag's pocket number (ARM9 0x20080fc)
const u32 PocketOffset[5] = {0, 0x7D8, 0x624, 0x898, 0x4D8}, PocketSlots[5] = {310, 48, 109, 64, 83};
const u32 FreeSpaceBits = 0x998;   // bag items + 0x998: one bit per item (ARM9 0x2008308)
const u32 MoneyFromBag = 0x8D00;   // money (u32) = bag items + 0x8D00 (save 0x18400 / 0x21100)
// app_taskmenu work: u8 cursor at +0, entries at +0x1C (12 bytes: text, ...), u8 count at +0x24
const u32 TaskMenuEntries = 0x1C, TaskMenuCount = 0x24;

// New game (found 2026-11-19 from save states 3-6 and a scripted tap test):
// intro (overlay 294): heap block "intro_cmd.c"; +0x20 -> the current command of the intro
// script (24 bytes each). The boy / girl part runs 0x21A44AC (command 0x26: choose; Left = boy,
// Right = girl, A = done) .. 0x21A450C (command 3: "You're a boy, right?" Yes / No); +0x40 the
// command's step (1 = waiting for keys), +0x44 the choice (0 boy, 1 girl).
const char IntroCmdName[] = "intro_cmd.c";
const u32 IntroCmd = 0x20, IntroStep = 0x40, IntroChoice = 0x44;
const u32 IntroChooseCmd = 0x21A44AC, IntroConfirmCmd = 0x21A450C, IntroChooseOp = 0x26;
// the lead-in: 0x23 at 0x21A4464 brings in the game's 2D portraits, 0x1E at 0x21A4494 asks "Are you a boy? Or a girl?"
const u32 IntroLeadIn = 0x21A4464, IntroLeadInOp = 0x23;
// after the choice the intro jumps (command 1) to a stretch where the chosen character stands alone
// while the professor talks ("I'd like to know your name.", state 1 of 2026-11-19 23:15)
const u32 IntroAloneStart = 0x21A3FB4, IntroAloneEnd = 0x21A420C;
// where the choice goes on (section 6, commands 17-21: "I'd like to know your name.", then the name
// screen). With the choice cut (src/events_intro.json: the app's prologue picks the character,
// card 9692tdep) the intro reaches it with no 3D animation recorded (spike c): the profile's sex
// says who stands there. Command 22 (0x21A41C4) starts section 4, which runs before the cut's
// "go to 6" during Juniper's own talk, also with no animation: it must not count.
const u32 IntroKnowName = 0x21A414C, IntroKnowNameEnd = 0x21A41C4;
// the intro script also names the player (command 5 at 0x21A468C, then 0x14 shows the player at
// 0x21A4704 and 3 asks "..., right?" at 0x21A477C) and the rival (command 5 at 0x21A47C4, 0x14
// shows Hugh at 0x21A4884, "Hugh? Did I get that right?" at 0x21A48CC)
const u32 IntroPlayerNaming = 0x21A468C, IntroPlayerShown = 0x21A4704, IntroPlayerConfirm = 0x21A477C;
const u32 IntroRivalNaming = 0x21A47C4, IntroRivalShown = 0x21A4884, IntroRivalConfirm = 0x21A48CC;
// ...and before that the professor asks about him with him on the screen (2026-12-03, a test run
// logging the command per message): 0x21A42E4 "Could you tell me a little about your friend--the
// older boy ...", 0x21A42FC .. 0x21A432C "Would you mind telling me his name?" (0x21A432C opens the
// name screen; the game showed its own red checkered strip with Hugh's sprite there)
// The stretch before it (2026-12-03, the lead: "after picking your character, it still shows the
// old Hugh for a split second"; the intro script read from RAM): after "Nate, right?" Yes the
// script jumps (command 1, label 9) to 0x21A426C: 0x1E 0x15 at 0x21A4284 "So your name's ...!
// What a wonderful name", 0x1D at 0x21A429C, then 0x2D at 0x21A42B4 and 0x31 at 0x21A42CC bring
// in the game's red strip with Hugh's sprite (the same pair as before 0x14 shows him at 0x21A4884)
// before the question at 0x21A42E4. Nothing here covered 0x21A426C .. 0x21A42CC but the 90-frame
// hold, which ran out while the player read the line: the game's own Hugh showed. Now the player
// stays on their screen up to 0x21A42B4, and Hugh's red screen starts there.
const u32 IntroPlayerNamed = 0x21A426C;
const u32 IntroRivalAsk = 0x21A42B4, IntroRivalAskEnd = 0x21A432C;
// Juniper's own talk, the dream's who 3 (card ub0etf90; review 3: named, not "the rest"), section
// by section as the intro plays it (docs/GAME_FACTS.md "Juniper's introduction"; command n at
// 0x21A3FB4 + 24 n): commands 0-1 (her model loaded, a go to section 2), section 2 (61-72) her
// hello, 3 (100-118) the world of Pokemon with her Pokemon, 4 (22-28) "Well, that's enough from
// me...", 12 (39-49, after Hugh's name) "I'm going to entrust you with a Pokemon", 13 (9-12) the
// end. Not hers: the boy / girl part, the player's and Hugh's stretches (matched above), the No
// answers' sections 8 and 11 and the go-tos between the name screens (the game's screens there).
struct IntroRange { u32 from, to; };
constexpr u32 Cmd(int n) { return IntroDream::Command(n); }
const IntroRange JuniperTalk[] = {{Cmd(0), Cmd(1)}, {Cmd(61), Cmd(72)}, {Cmd(100), Cmd(118)},
                                  {Cmd(22), Cmd(28)}, {Cmd(39), Cmd(49)}, {Cmd(9), Cmd(12)}};
bool JuniperTalks(u32 cmd)
{
    for (const IntroRange& r : JuniperTalk)
        if (cmd >= r.from && cmd <= r.to) return true;
    return false;
}
// name screen: heap block "namein_graphic.c"; the screen's work is a "procsys.c" block whose +0
// points at it: +0x74 the name (u16 per character, 0xFFFF ends it), +0x92 u16 length, +0x96 u16
// most characters, +0x1CC keyboard page (0 UPPER, 1 lower, 2 Others, 3 qwerty).
const char NameinGraphicName[] = "namein_graphic.c";
const u32 NameinName = 0x74, NameinLength = 0x92, NameinMax = 0x96, NameinPage = 0x1CC;


bool ValidStrbuf(NDS* nds, u32 sb)
{
    if (!InRAM(sb) || (sb & 3) || Rd32(nds, sb + 4) != StrbufMagic) return false;
    u16 cap = Rd16(nds, sb), len = Rd16(nds, sb + 2);
    return cap > 0 && cap <= 0x1000 && len <= cap;
}

// Plain text of a STRBUF (menu items): a new line as a space, control codes dropped (GameData::Plain)
QString PlainText(NDS* nds, u32 sb)
{
    std::vector<u16> units(Rd16(nds, sb + 2));
    for (size_t i = 0; i < units.size(); i++) units[i] = Rd16(nds, sb + 8 + 2 * u32(i));
    return GameData::Plain(units, ' ');
}
}

void TextUI::setFontDir(const std::string& dir)
{
    std::lock_guard<std::mutex> lock(mutex);
    fontDir = dir;
}

QFont TextUI::pixelFont(int unit) const
{
    QFont f;
    if (fontFamily.isEmpty())
    {
        f.setBold(true);
        f.setPixelSize(std::max(8, unit * 11));
        return f;
    }
    f = QFont(fontFamily);
    f.setPixelSize(std::max(1, unit) * FontEm);
    f.setStyleStrategy(QFont::NoAntialias);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

// One font pixel = one DS pixel: the game's text size.
int TextUI::fontUnit(qreal sy) const
{
    return std::max(1, int(sy + 0.5));
}

// Candidate structs: every printer task and every heap block we read, in main RAM.
// One pass over the aligned words (heap names and task pointers are 4-byte aligned): the
// earlier byte-by-byte search per name (memchr stops at every 'b', 'f', 'n', 'p', ...) took
// more time than emulating the DS.
void TextUI::scan(NDS* nds)
{
    printers.clear();
    menuLists.clear();
    signs.clear();
    introCmds.clear();
    nameinGraphics.clear();
    pselGraphics.clear();
    nameinSetups.clear();
    struct Target { const char* name; u32 len; bool exact; std::vector<u32>* out; u32 key; };
    Target targets[] = {
        {MenuListName, (u32)sizeof(MenuListName) - 1, false, &menuLists, 0},
        {MsgBgName, (u32)sizeof(MsgBgName) - 1, false, &signs, 0},
        {IntroCmdName, (u32)strlen(IntroCmdName), true, &introCmds, 0},
        {NameinGraphicName, (u32)strlen(NameinGraphicName), true, &nameinGraphics, 0},
        {"psel_graphic.c", 14, true, &pselGraphics, 0},
        {"namein_setup.c", 14, true, &nameinSetups, 0},
    };
    // a word can only match if its first byte is one of the names' first letters (or the
    // printer task's low byte): one table lookup rules out nearly every word
    bool first[256] = {};
    for (Target& t : targets) { memcpy(&t.key, t.name, 4); first[(u8)t.name[0]] = true; }   // every name is longer than 4
    first[PrinterTask & 0xFF] = true;
    const u8* ram = nds->MainRAM;
    const u32 size = std::min<u32>(nds->MainRAMMask + 1, 0x400000);
    for (u32 o = 0; o + 4 <= size; o += 4)
    {
        if (!first[ram[o]]) continue;
        u32 v;
        memcpy(&v, ram + o, 4);
        if (v == PrinterTask && o >= PrinterTaskFromCursor) { printers.push_back(0x02000000 + o - PrinterTaskFromCursor); continue; }
        for (Target& t : targets)
        {
            if (v != t.key || o + t.len + 1 > size || memcmp(ram + o, t.name, t.len) != 0) continue;
            if (t.exact && ram[o + t.len] != 0) continue;
            for (u32 d : HeapNameToData) t.out->push_back(0x02000000 + o + d);
            break;
        }
    }
    // when each menu block was first found (pre-arming: frame()); blocks gone are forgotten
    std::map<u32, u32> seenNow;
    for (u32 ml : menuLists)
    {
        auto it = menuFirstSeen.find(ml);
        seenNow[ml] = it != menuFirstSeen.end() ? it->second : frameNo;
    }
    menuFirstSeen.swap(seenNow);
}

bool TextUI::readBox(NDS* nds, u32 win, Box& b) const
{
    if (!InRAM(win) || Rd16(nds, win) != BmpWinMagic) return false;
    b.frm = Rd8(nds, win + 2); b.x = Rd8(nds, win + 3); b.y = Rd8(nds, win + 4);
    b.w = Rd8(nds, win + 5); b.h = Rd8(nds, win + 6);
    b.firstTile = Rd16(nds, win + BmpWinFirstTile);
    return b.frm < 8 && b.w > 0 && b.h > 0 && b.x + b.w <= 32 && b.y + b.h <= 24;
}

// The window is on the top screen, its BG layer is on, and its place in the layer's map shows its own
// tiles (TextWindowTiles.h). `columns` = only its first ones, where another window is over the rest.
bool TextUI::windowOpen(NDS* nds, const Box& b, int columns) const
{
    const GPU2D::Unit& top = BattleLayers::Top(nds);
    if ((b.frm < 4) != (top.Num == 0)) return false;
    const int bg = b.frm & 3;
    if (!(top.DispCnt & (0x100 << bg))) return false;
    const BattleLayers::Map map(nds->GPU, top, bg);
    return TextWindow::ShowsOwnTiles({b.x, b.y, b.w, b.h, b.firstTile}, std::min(columns, b.w),
                                     [&](int column, int row) { return map.at(column, row); });
}

// false = not a live printer. true = printer with a window; m.lines is empty when its text
// can't be read. The text shown is the current page up to the printer's cursor.
bool TextUI::readMessage(NDS* nds, u32 printer, Message& m) const
{
    m = Message();
    if (Rd32(nds, printer + PrinterTaskFromCursor) != PrinterTask) return false;
    m.win = Rd32(nds, printer - PrinterWinFromCursor);
    if (!readBox(nds, m.win, m.box)) return false;
    u32 cur = Rd32(nds, printer);
    if (!InRAM(cur) || (cur & 1)) return true;
    // the STRBUF the cursor is in: its magic is 4 bytes before its text
    u32 start = 0;
    for (u32 a = cur; a >= 0x02000008 && cur - a <= 0x2000; a -= 2)
        if (Rd32(nds, a - 4) == StrbufMagic && ValidStrbuf(nds, a - 8)) { start = a; break; }
    if (!start) return true;
    u32 len = Rd16(nds, start - 6), end = (cur - start) / 2;
    if (end > len) return true;   // the buffer was reused for something else
    m.buf = start; m.pos = end;
    // Right after a scroll (F000 BE00 0000 FFFE, nothing of the new line printed yet) the printer's
    // own bytes say whether it waits for A or how far the box has scrolled. They were measured only
    // there, so they are read only there.
    ScrollAt scroll{};
    auto unitBack = [&](u32 k) { return Rd16(nds, start + 2 * (end - k)); };
    if (end >= 4 && unitBack(4) == 0xF000 && unitBack(3) == 0xBE00 && unitBack(2) == 0 && unitBack(1) == 0xFFFE)
    {
        const u8 wait = Rd8(nds, printer - PrinterWaitFromCursor);
        scroll.waiting = wait == PrinterWaits;
        if (wait == PrinterRuns) scroll.scrolledPx = std::clamp<int>(Rd8(nds, printer + PrinterScrolledFromCursor), 0, LinePx);
    }
    parseText(nds, start, len, end, false, m, scroll);
    return true;
}

// A sign: the whole text is printed at once, so show its first page.
bool TextUI::readSign(NDS* nds, u32 msgbg, Message& m) const
{
    m = Message();
    if (!HeapBlockUsed(nds, msgbg, MsgBgName)) return false;
    m.win = Rd32(nds, msgbg);
    u32 sb = Rd32(nds, msgbg + MsgBgText);
    if (!readBox(nds, m.win, m.box) || !ValidStrbuf(nds, sb)) return false;
    m.style = Sign;
    u32 len = Rd16(nds, sb + 2);
    parseText(nds, sb + 8, len, len, true, m);
    m.more = false;
    return true;
}

// Text from `start` (u16 units, `len` in all) up to unit `end` into m.lines: the page being
// shown (firstPage: the first page instead). scroll: the printer right after a scroll (readMessage).
void TextUI::parseText(NDS* nds, u32 start, u32 len, u32 end, bool firstPage, Message& m, ScrollAt scroll) const
{
    // Game text: 0xFFFE new line, 0xFFFF end, 0xF000 tag, count, params = control code:
    // BE01 = new page (waits for A), BE00 = scroll a line, FF00 p = text colour (0 = normal),
    // BD01 = (seen before an article: back to the normal colour).
    std::vector<std::vector<Line>> pages(1, std::vector<Line>(1));
    int color = 0;
    bool waitingAfterCode = false;
    for (u32 i = 0; i < end; i++)
    {
        u16 c = Rd16(nds, start + 2 * i);
        if (c == 0xFFFF) break;
        waitingAfterCode = false;
        if (c == 0xFFFE) { pages.back().emplace_back(); continue; }
        if (c == 0xF000)
        {
            if (i + 2 >= len) break;
            u16 tag = Rd16(nds, start + 2 * (i + 1)), count = Rd16(nds, start + 2 * (i + 2));
            u16 p0 = count ? Rd16(nds, start + 2 * (i + 3)) : 0;
            if (tag == 0xBE01) { pages.emplace_back(1); waitingAfterCode = true; }
            else if (tag == 0xBE00) waitingAfterCode = true;
            else if (tag == 0xFF00) color = p0 == 0 ? 0 : 1;
            else if (tag == 0xBD01) color = 0;
            i += 2 + count;
            continue;
        }
        const QString g = GameData::Glyph(c);
        if (g.isEmpty()) continue;
        Line& line = pages.back().back();
        if (line.empty() || line.back().color != color) line.push_back({QString(), color});
        line.back().text += g;
    }
    auto hasText = [](const std::vector<Line>& pg) {
        for (const Line& l : pg) for (const Run& r : l) if (!r.text.trimmed().isEmpty()) return true;
        return false;
    };
    // at a page break with nothing of the next page printed yet, the game still shows the
    // page before it and waits for A
    bool atBreak = pages.size() > 1 && !hasText(pages.back());
    const std::vector<Line>& page = firstPage ? pages.front() : atBreak ? pages[pages.size() - 2] : pages.back();
    // right after a scroll the game waits for A (scroll.waiting), then moves the box up (scrolledPx
    // 1-16), then prints the new line
    int scrollPx = atBreak ? 0 : scroll.scrolledPx;
    m.lines = page;
    while (!m.lines.empty() && m.lines.front().empty()) m.lines.erase(m.lines.begin());
    while (!m.lines.empty() && m.lines.back().empty()) m.lines.pop_back();
    // a scroll (BE00) pushes the top line out: the window holds h * 8 / 16 lines (2 normally).
    // While it scrolls the empty line coming in is there too and the top line stays until it is
    // out (paintArea draws them moved up by scrollPx); once scrolled, the empty line holds the
    // old 2nd line at the top
    const size_t fit = std::max(2, m.box.h * 8 / LinePx);
    if (scrollPx > 0) m.lines.emplace_back();
    if (scrollPx >= LinePx || m.lines.size() <= fit) scrollPx = 0;   // scrolled, or nothing to push out
    m.scrollPx = scrollPx;
    const size_t shown = fit + (scrollPx > 0 ? 1 : 0);
    if (m.lines.size() > shown) m.lines.erase(m.lines.begin(), m.lines.end() - shown);
    // (at a scroll the cursor is already on the new line: only the printer says it waits)
    m.more = atBreak || waitingAfterCode || end >= len || scroll.waiting;
}

bool TextUI::readMenu(NDS* nds, u32 ml, Menu& m, Shop& shop) const
{
    m = Menu();
    shop = Shop();
    if (!HeapBlockUsed(nds, ml, MenuListName)) return false;
    u32 list = Rd32(nds, ml);
    int count = Rd16(nds, ml + 0x0C), rows = Rd16(nds, ml + 0x0E);
    int top = Rd16(nds, ml + 0x40), row = Rd16(nds, ml + 0x42);
    if (!InRAM(list) || count < 1 || count > 100 || rows < 1 || rows > count || top + row >= count || top + rows > count) return false;
    u32 pu = Rd32(nds, ml + 0x24);
    if (!InRAM(pu) || !readBox(nds, Rd32(nds, pu), m.box)) return false;
    for (int i = 0; i < count; i++)
    {
        u32 sb = Rd32(nds, list + 8 * i);
        if (!ValidStrbuf(nds, sb)) return false;
        m.items.push_back(PlainText(nds, sb));
    }
    m.prices.assign(count, -1);
    m.itemIds.assign(count, -1);
    m.top = top; m.rows = rows; m.cursor = top + row;

    u32 work = Rd32(nds, ml + 0x18);
    if (InRAM(work) && Rd32(nds, work + ShopList) == ml)
    {
        u32 n = Rd32(nds, work + ShopCount);
        for (int i = 0; i < count && n <= ShopMaxItems; i++)
        {
            u32 param = Rd32(nds, list + 8 * i + 4);
            if (param >= n) continue;   // Cancel
            m.itemIds[i] = Rd32(nds, work + ShopItems + 8 * param);
            m.prices[i] = Rd32(nds, work + ShopItems + 8 * param + 4);
        }
        u32 money = Rd32(nds, work + ShopMoney);
        Box label, amount;
        if (InRAM(money) && readBox(nds, Rd32(nds, work + ShopMoneyLabelWin), label)
            && readBox(nds, Rd32(nds, work + ShopMoneyWin), amount))
        {
            shop.money = Rd32(nds, money);
            int x0 = std::min(label.x, amount.x), y0 = std::min(label.y, amount.y);
            int x1 = std::max(label.x + label.w, amount.x + amount.w), y1 = std::max(label.y + label.h, amount.y + amount.h);
            shop.moneyBox = {label.frm, x0, y0, x1 - x0, y1 - y0};
            shop.valid = true;
        }
        if (readBox(nds, Rd32(nds, work + ShopDescWin), shop.descBox)) shop.valid = true;
        for (int q = 0; q < 2; q++) readBox(nds, Rd32(nds, work + ShopQtyWin[q]), shop.qtyBox[q]);
        {
            u32 win = Rd32(nds, work + ShopMsgWin), sb = Rd32(nds, work + ShopMsgText);
            Message& msg = shop.msg;
            if (readBox(nds, win, msg.box) && ValidStrbuf(nds, sb))
            {
                msg.win = win;
                msg.style = Speech;
                u32 len = Rd16(nds, sb + 2);
                parseText(nds, sb + 8, len, len, false, msg);
                msg.more = false;
                shop.hasMsg = !msg.lines.empty();
            }
        }
        shop.qtyItem = (int)Rd32(nds, work + ShopQtyItem);
        shop.unitPrice = (int)Rd32(nds, work + ShopUnitPrice);
        shop.qty = Rd16(nds, work + ShopQty);
        u32 bag = Rd32(nds, work + ShopBag);
        std::map<int, int> inBag;
        if (InRAM(bag))
            for (u32 k = 0; k < BagEntries; k++)
            {
                int it = Rd16(nds, bag + k * 4);
                if (it) inBag[it] += Rd16(nds, bag + k * 4 + 2);
            }
        if (InRAM(bag) && shop.qtyItem > 0 && shop.qtyItem < 0x400) shop.inBag = inBag[shop.qtyItem];
        m.owned.assign(count, 0);
        for (int i = 0; i < count; i++)
            if (m.itemIds[i] > 0)
            {
                shop.gridIdx.push_back(i);   // Cancel isn't a grid cell (B leaves)
                auto f = inBag.find(m.itemIds[i]);
                if (f != inBag.end()) m.owned[i] = f->second;
            }
    }
    m.valid = true;
    return true;
}

// The pictures of the new-game screens from the ROM the emulator runs (2026-12-02: no official
// art in the app). Trainer fronts: sprite 0 Nate, 1 Rosa, 127 Hugh (a/0/7/1); Pokemon fronts:
// the starters Snivy 495, Tepig 498, Oshawott 501 and the gifts (support_gift.py) Scraggy 559,
// Mienfoo 619, Cleffa 173: each one's whole front idle loop at 1x (the choice screens play it,
// scaled with sharp pixels) and its first frame 8x (the nickname card).
void TextUI::renderRomPictures(NDS* nds)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    if (!cart || cart->GetROM() == romPicsFor) return;
    romPicsFor = cart->GetROM();
    PokeSprite ps;
    ps.setRom(cart->GetROM(), cart->GetROMLength());
    static const int Trainers[3] = {0, 1, 127};
    static const int Mons[2][3] = {{495, 498, 501}, {559, 619, 173}};
    QImage portrait[3], mon[2][3];
    TrainerAnim trainer[3], monLoop[2][3];
    QImage art[2];
    for (int g = 0; g < 2; g++) art[g] = PokeSprite::Trim(ps.introArt(g));
    for (int i = 0; i < 3; i++)
    {
        PokeSprite::Anim a;
        if (ps.renderTrainer(Trainers[i], a))
        {
            portrait[i] = PokeSprite::Picture(a, 8, -1);   // the intro's last frame: standing
            trainer[i] = TrainerAnim{a.frames, a.dur, a.total, -a.box.x()};
        }
    }
    for (int set = 0; set < 2; set++)
        for (int i = 0; i < 3; i++)
        {
            PokeSprite::Anim front, back;
            if (ps.render(Mons[set][i], 0, false, false, false, front, back) && front.ok && !front.frames.empty())
            {
                mon[set][i] = PokeSprite::Picture(front, 8);
                monLoop[set][i] = TrainerAnim{front.frames, front.dur, front.total, 0};
            }
        }
    // their evolutions (a/0/1/9: per species 8 slots of u16 method, parameter, target; method 0 =
    // empty; the first slot used is followed, two stages at most) and level-up moves (a/0/1/8:
    // u16 move, u16 level pairs, a move of 0xFFFF ends them), for the description card
    MonMore more[2][3];
    u32 evoLen = 0, lvLen = 0;
    const u8* evoArc = ps.romFile("a/0/1/9", evoLen);
    const u8* lvArc = ps.romFile("a/0/1/8", lvLen);
    auto u16at = [](const std::vector<u8>& v, size_t k) { return int(v[k] | v[k + 1] << 8); };
    for (int set = 0; set < 2; set++)
        for (int i = 0; i < 3; i++)
        {
            MonMore& m = more[set][i];
            m.evo.push_back({Mons[set][i], 0, 0, QImage()});
            for (int depth = 0; depth < 2 && evoArc; depth++)
            {
                const std::vector<u8> e = PokeSprite::NarcMember(evoArc, evoLen, m.evo.back().species);
                MonStage next;
                for (size_t k = 0; k + 6 <= e.size() && !next.species; k += 6)
                    if (int method = u16at(e, k)) next = {u16at(e, k + 4), method, u16at(e, k + 2), QImage()};
                if (!next.species) break;
                m.evo.push_back(next);
            }
            for (MonStage& stg : m.evo)
            {
                PokeSprite::Anim front, back;
                if (ps.render(stg.species, 0, false, false, false, front, back) && front.ok && !front.frames.empty())
                    stg.pic = PokeSprite::Trim(front.frames[0]);
            }
            if (lvArc)
            {
                const std::vector<u8> l = PokeSprite::NarcMember(lvArc, lvLen, Mons[set][i]);
                for (size_t k = 0; k + 4 <= l.size() && u16at(l, k) != 0xFFFF; k += 4) m.learn.push_back({u16at(l, k + 2), u16at(l, k)});
            }
        }
    std::lock_guard<std::mutex> lock(mutex);
    for (int i = 0; i < 3; i++) { romPortrait[i] = portrait[i]; romTrainer[i] = trainer[i]; }
    for (int g = 0; g < 2; g++) romIntroArt[g] = art[g];
    for (int set = 0; set < 2; set++)
        for (int i = 0; i < 3; i++) { romMon[set][i] = mon[set][i]; romMonAnim[set][i] = monLoop[set][i]; romMore[set][i] = more[set][i]; }
    romPicsVer++;
    stateVersion++;
}

// Juniper's dream (IntroDream.h): her throw, her empty-handed pose, her idle loop, and the Pokemon
// she sends out (its battle front's loop), once per ROM, when the new game's intro is first seen
// with the choice cut (the only time the dream shows). Not with the other ROM pictures at the
// ROM's load: their ~270 frames (52 ms measured, more on slower computers) held up every game's
// first frames on the emulator thread, and a co-op partner still loading was busy when the
// other game started a battle together, so it started alone (coop_e12 run, 2026-12-11)
void TextUI::renderDreamPictures(NDS* nds)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    if (!cart || cart->GetROM() == dreamPicsFor) return;
    dreamPicsFor = cart->GetROM();
    PokeSprite ps;
    ps.setRom(cart->GetROM(), cart->GetROMLength());
    PokeSprite::Anim juniper[3], juniperPokemon, unusedBack;
    ps.introProfessor(2, juniper[0]);
    ps.introProfessor(1, juniper[1]);
    ps.introProfessor(0, juniper[2]);
    ps.render(IntroDream::Pokemon, 0, false, false, false, juniperPokemon, unusedBack);
    std::lock_guard<std::mutex> lock(mutex);
    for (int i = 0; i < 3; i++) romJuniper[i] = juniper[i];
    romJuniperPokemon = juniperPokemon;
    romPicsVer++;
    stateVersion++;
}

// painting thread, mutex held: a new set of ROM pictures replaces the cached ones
void TextUI::syncRomPictures()
{
    if (romPicsUsed == romPicsVer) return;
    romPicsUsed = romPicsVer;
    for (int i = 0; i < 3; i++) { portraits[i] = romPortrait[i]; trainerAnim[i] = romTrainer[i]; }
    for (int set = 0; set < 2; set++) for (int k = 0; k < 3; k++) monMore[set][k] = romMore[set][k];
    for (int g = 0; g < 2; g++) { introArt[g] = romIntroArt[g]; namePortrait[g] = HeadAndShoulders(introArt[g]); }
    dream.setProfessor(romJuniper[0], romJuniper[1], romJuniper[2]);
    dream.setPokemon(romJuniperPokemon);
    for (int set = 0; set < 2; set++)
        for (int i = 0; i < 3; i++) monAnim[set][i] = romMonAnim[set][i];
    bustCache.clear();
    bustCacheH = 0;
    starterImgSet = -1;
}

const QImage* TextUI::trainerFrame(int who, long long ms, long long now)
{
    if (who < 0 || who > 2 || trainerAnim[who].frames.empty()) return nullptr;
    const TrainerAnim& a = trainerAnim[who];
    int f = int(a.frames.size()) - 1;
    if (ms >= 0)
    {
        const long long t = ms * 60 / 1000;   // battle steps: 1/60 s
        if (t < a.total)
        {
            long long r = t;
            for (size_t i = 0; i < a.dur.size(); i++)
            {
                if (r < a.dur[i]) { f = int(i); break; }
                r -= a.dur[i];
            }
            spriteUntilMs = std::max(spriteUntilMs, now - ms + (long long)a.total * 1000 / 60 + 20);
        }
    }
    return &a.frames[f];
}

void TextUI::DrawSprite(QPainter& p, const QImage& img, QPointF topLeft, int k, qreal dpr)
{
    const qreal x = std::round(topLeft.x() * dpr) / dpr, y = std::round(topLeft.y() * dpr) / dpr;
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(QRectF(x, y, img.width() * k / dpr, img.height() * k / dpr), img);
    p.restore();
}

void TextUI::frame(NDS* nds, bool enabled)
{
    State s;
    shopTalkNow = shopOpenerNow = false;   // (worked out again below; the name screen / the bag return early)
    frameNo++;
    preArmed.clear();
    renderRomPictures(nds);
    if (enabled && (--scanTimer <= 0)) { scan(nds); scanTimer = 4; }
    if (enabled && readNaming(nds, s.naming))
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (kbClosed > 30)
                keyboard.reset();   // a new name screen (not a frame or two missed)
            kbClosed = 0;
        }
        // the name screen: the overlay draws the top screen; typed keys become taps
        s.naming.cut = introCut;
        namingInput(nds);
        hide(nds, s);
        // when it closes, the intro takes a moment to come back and then fades in on the
        // professor: hold the named character's screen ("..., right?" comes next) meanwhile
        if (!s.naming.species)   // (not after a Pokemon's nickname: the game carries on with its own screens)
        {
            introShown = Intro();
            introShown.valid = true;
            introShown.who = s.naming.rival ? 2 : 1;
            introShown.sel = s.naming.gender == 1 ? 1 : 0;
            introShown.cut = introCut;
            introHold = 90;
            introAfterNaming = true;
        }
        else { introHold = 0; introAfterNaming = false; }
        std::lock_guard<std::mutex> lock(mutex);
        QString sig = QString("N%1|%2|%3|%4|%5").arg(s.naming.name).arg(s.naming.page).arg(s.naming.gender).arg(s.naming.rival).arg(s.naming.species);
        if (sig != lastSignature) { lastSignature = sig; stateVersion++; }
        state = s;
        return;
    }
    if (kbClosed < 1000) kbClosed++;
    if (enabled)
    {
        // IRON_GAME_INTRO=1 (tests / reference pictures): the game's own intro screens, not ours
        static const bool gameIntro = getenv("IRON_GAME_INTRO") && *getenv("IRON_GAME_INTRO") == '1';
        if (!gameIntro && readIntro(nds, s.intro))
        {
            if (!s.intro.choosing) introPending = -1;   // the choice is over
            if (introPending >= 0 && s.intro.choosing && s.intro.input && presses.empty())
            {
                std::lock_guard<std::mutex> lock(mutex);
                presses.push_back(introPending == 0 ? BtnLeft : introPending == 1 ? BtnRight : BtnA);
                pressTimer = 0;
                introPending = -1;
            }
            if (s.intro.who <= 1) lastGender = s.intro.sel;
            introShown = s.intro;
            introHold = 90;
            introAfterNaming = false;
            // with the choice cut the dream shows: its pictures are made here (once per ROM, before
            // `state = s` publishes the intro), not at the ROM's load, which must stay quick
            if (s.intro.cut) renderDreamPictures(nds);
        }
        // (also a one-character screen whose intro work just went: the name screen loading after
        // "Would you mind telling me his name?" showed the game's black screen and the phone's
        // controls for a moment, 2026-12-03)
        else if ((introWork || introAfterNaming || introShown.who >= 1) && introHold > 0)
        {
            // the intro is still running but between the screens drawn here (a No goes back through
            // a few jumps): keep the last one up instead of flashing the game's own for a moment
            introHold--;
            s.intro = introShown;
            s.intro.input = false;
        }
        else { introHold = 0; introAfterNaming = false; }
        if (readStarter(nds, s.starter)) tellStarterCursor(nds, s.starter);
    }
    if (enabled && readBag(nds, s.bag))
    {
        // the bag owns the top screen: only its own message is drawn
        if (s.bag.step != BagBrowse && s.bag.step != BagOther)
        {
            u32 sb = Rd32(nds, bagWork + BagMsg);
            if (ValidStrbuf(nds, sb))
            {
                Message m;
                m.win = sb;
                m.box = {5, 1, 19, 30, 4};   // like the game's bottom message window
                u32 len = Rd16(nds, sb + 2);
                parseText(nds, sb + 8, len, len, false, m);
                m.more = false;
                for (Line& l : m.lines) for (Run& r : l) r.text.replace('$', QChar(0x20BD));
                m.panel = true;
                if (!m.lines.empty()) s.messages.push_back(m);
            }
        }
        hide(nds, s);
        std::lock_guard<std::mutex> lock(mutex);
        QString sig = signature(s);
        if (sig != lastSignature) { lastSignature = sig; stateVersion++; }
        state = s;
        return;
    }
    if (enabled)
    {
        bool any = false;
        for (u32 ml : menuLists)
        {
            Menu m; Shop sh;
            if (!readMenu(nds, ml, m, sh)) continue;
            any = true;
            if (!windowOpen(nds, m.box))
            {
                // a menu just set up whose window isn't on the screen yet: its place is cut out
                // already (hide(), unless a message box is there), so the game's window can't show
                // for the frame its tiles land in before the overlay reads it as open
                auto fs = menuFirstSeen.find(ml);
                if (!sh.valid && fs != menuFirstSeen.end() && frameNo - fs->second < PreArmFrames) preArmed.push_back(m.box);
                continue;
            }
            if (sh.valid) { if (!s.shopList.valid) { s.shopList = m; s.shop = sh; } }
            else if (!s.menu.valid) s.menu = m;   // Yes / No, choices (also over the shop)
        }
        std::set<u32> seen;
        // Printers that are printing come first: the list can still hold a finished printer for
        // the same text box (a line that scrolled or ended), which reads as empty. Taken first, it
        // put the box's remembered text up (half a line: "Your mom's r") and the live printer of
        // that box was skipped, so the line stopped part way (2026-11-26). The remembered text is
        // only for a box with no live printer (and while a menu reuses the message buffer).
        std::vector<Message> reads;
        for (u32 pr : printers)
        {
            Message m;
            if (!readMessage(nds, pr, m)) continue;
            any = true;
            if (windowOpen(nds, m.box)) reads.push_back(m);
        }
        std::stable_sort(reads.begin(), reads.end(), [](const Message& a, const Message& b) { return !a.lines.empty() && b.lines.empty(); });
        for (Message& m : reads)
        {
            if (seen.count(m.win)) continue;
            auto cached = lastText.find(m.win);
            bool live = !m.lines.empty();
            // while a menu is up the game may build the menu's strings in the message buffer,
            // so keep showing the text from before the menu opened
            if (cached != lastText.end() && (s.menu.valid || s.shopList.valid || !live)) m = cached->second;
            else if (live) lastText[m.win] = m;
            else continue;
            seen.insert(m.win);
            s.messages.push_back(m);
        }
        // A finished printer can stay findable (its task word left in freed memory) with its own
        // window record at the same place, frozen part way through the same line: drawn as a
        // second box with the line's first letters ("Hugh: The Tr" over the whole line, also
        // when the real one is on a later page, 2026-11-26). Of two boxes at the same place
        // reading the same text, keep the one that printed further; else, where one's text
        // starts the other's, the longer.
        {
            auto plain = [](const Message& m) { QString s; for (const Line& l : m.lines) { for (const Run& r : l) s += r.text; s += '\n'; } return s; };
            auto samePlace = [](const Box& a, const Box& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; };
            std::vector<Message> keep;
            for (size_t i = 0; i < s.messages.size(); i++)
            {
                const QString ti = plain(s.messages[i]);
                bool covered = false;
                for (size_t j = 0; j < s.messages.size() && !covered; j++)
                {
                    if (i == j || !samePlace(s.messages[i].box, s.messages[j].box)) continue;
                    const Message &mi = s.messages[i], &mj = s.messages[j];
                    if (mi.buf && mi.buf == mj.buf)   // the same text: the printer that got further wins
                    {
                        covered = mj.pos > mi.pos || (mj.pos == mi.pos && j < i);
                        continue;
                    }
                    const QString tj = plain(mj);
                    covered = tj.size() > ti.size() ? tj.startsWith(ti.trimmed()) : (tj.size() == ti.size() && tj == ti && j < i);
                }
                if (!covered) keep.push_back(s.messages[i]);
            }
            s.messages.swap(keep);
        }
        for (u32 sg : signs)
        {
            Message m;
            if (!readSign(nds, sg, m)) continue;
            any = true;
            if (seen.count(m.win) || m.lines.empty() || !windowOpen(nds, m.box)) continue;
            seen.insert(m.win);
            s.messages.push_back(m);
        }
        for (auto it = lastText.begin(); it != lastText.end();)
        {
            Box b;
            if (!seen.count(it->first) && (!readBox(nds, it->first, b) || !windowOpen(nds, b))) it = lastText.erase(it);
            else ++it;
        }
        if (s.shop.valid)
        {
            s.shop.showMoney = s.shop.moneyBox.w && windowOpen(nds, s.shop.moneyBox);
            // "how many?" step: the item being bought is set (0 while browsing) and the
            // "In Bag" window's tiles left of the list are drawn (the list window itself covers
            // the quantity window's place, so its tiles say nothing)
            const Box& inBag = s.shop.qtyBox[0];
            if (s.shop.qtyItem > 0 && inBag.w > 0 && windowOpen(nds, inBag, s.shopList.box.x - 1 - inBag.x))
            {
                s.shop.qtyOpen = true;
                for (const Box& q : s.shop.qtyBox)
                    if (q.w) s.shop.clipRow = std::min(s.shop.clipRow, q.y - 1);   // above its frame
            }
            bool msgOpen = false;
            if (s.shop.hasMsg)
            {
                const Box& box = s.shop.msg.box;
                msgOpen = windowOpen(nds, box, s.shop.descBox.w ? s.shop.descBox.x - 1 - box.x : box.w);
                bool dup = false;
                for (const Message& m : s.messages) dup |= m.win == s.shop.msg.win;
                s.shop.msgOpen = msgOpen;
                if (msgOpen && !dup) s.messages.push_back(s.shop.msg);   // along the bottom
            }
            for (Message& m : s.messages) m.panel = true;   // the shop has only the clerk's window
            int id = s.shopList.itemIds[s.shopList.cursor];
            s.shop.showDesc = !msgOpen && !s.shop.qtyOpen && s.shop.descBox.w && windowOpen(nds, s.shop.descBox)
                              && !GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, id).isEmpty();
        }
        if (!any) scanTimer = 0;   // nothing valid any more: look again next frame
        // a message printed to its end (or waiting for A) with no menu yet: a Yes / No or a list
        // may come with the next frame, so look every frame meanwhile (every 4th frame let the
        // game's own window show for up to 3 frames before ours took its place, 2026-12-04)
        if (!s.menu.valid && !s.shopList.valid)
            for (const Message& m : s.messages)
                if (m.more && m.style == Speech) { scanTimer = std::min(scanTimer, 1); break; }
        if (!s.starter.valid && !s.shopList.valid) readPartner(s);
    }
    // (no text overlay: nothing kept; this else belongs to `if (enabled)`: a block between them
    // made it clear the kept text every frame, so a question vanished when its Yes / No opened)
    else { lastText.clear(); partnerPhase = partnerMenuFor = 0; }
    if (s.starter.valid)
    {
        // the player (Nate / Rosa): Yes / No in their colours. Player status +0x1D (the sex: 1 =
        // Rosa) at the zone mailbox's player state + 0x20, as FieldPopups reads it;
        // IRON_PANEL_SEX=1 / female forces Rosa (tests)
        static const char* sx = getenv("IRON_PANEL_SEX");
        const u32 ps = playerStateNow;
        s.starter.rosa = sx ? (std::atoi(sx) == 1 || sx[0] == 'f' || sx[0] == 'F')
                            : InRAM(ps) && nds->MainRAM[(ps + 0x20 + 0x1D) & nds->MainRAMMask] == 1;
    }
    {
        // a shop's opening line (the Poke Mart clerk's greeting / "anything else?", the daily
        // dealer's): the talk is the shop's before our page attaches (AppShell keeps it up
        // until the clerk's script ends)
        static const char* const Openers[] = {"How may I serve you", "anything else I may do for you", "Psst! Hey, kid"};
        bool opener = false;
        for (const Message& m : s.messages)
        {
            QString t;
            for (const Line& l : m.lines) { for (const Run& r : l) t += r.text; t += ' '; }
            for (const char* o : Openers) opener |= t.contains(QLatin1String(o), Qt::CaseInsensitive);
            // the Mart clerk's first page is a bare "Hello!" (another speaker's "Hello!" alone just
            // loses its tail for that page)
            opener |= t.trimmed() == QLatin1String("Hello!");
        }
        shopOpenerNow = enabled && opener;
        shopTalkNow = enabled && !s.intro.valid && !s.starter.valid && !s.naming.valid && (shopTalkExt || shopOpenerNow);
    }
    if (enabled && !s.intro.valid && !s.starter.valid)   // the field popups (FieldPopups.h): items got, the Pocket note
    {
        FieldPopups::FrameIn in;
        for (const Message& m : s.messages)
        {
            QString t;
            for (const Line& l : m.lines) { for (const Run& r : l) t += r.text; t += ' '; }
            in.messages << t;
            in.waiting.push_back(m.more);
        }
        in.shop = s.shop.valid || s.shopList.valid;
        in.bag = s.bag.valid;
        const std::vector<bool> standIn = fieldPopups.frame(nds, playerStateNow, in);
        for (size_t i = 0; i < s.messages.size() && i < standIn.size(); i++)
            s.messages[i].cardHidden = standIn[i] && !s.messages[i].panel;
        s.cardAwaits = fieldPopups.awaitsMessage();
    }
    // The intro's question stays up under its Yes / No ("You're a boy, right?", "…, right?" after a
    // name): the game closes the message window before it opens the menu, so the last line seen
    // in the intro is drawn again while the Yes / No is up (2026-12-03, the lead: the buttons
    // stood alone with no question)
    if (enabled && s.intro.valid)
    {
        const bool yesNo = s.menu.valid && s.menu.items.size() == 2 && s.menu.items[0].compare("Yes", Qt::CaseInsensitive) == 0
                           && s.menu.items[1].compare("No", Qt::CaseInsensitive) == 0;
        if (!s.messages.empty()) { introQuestion = s.messages.back(); introQuestion.more = false; introQuestionValid = true; }
        else if (yesNo && introQuestionValid) s.messages.push_back(introQuestion);
    }
    else introQuestionValid = false;
    // (the game's own boy / girl screen, which our ROM cuts, has no drawing: today's look)
    const bool boyOrGirl = s.intro.valid && s.intro.who == 0;
    if (enabled && !boyOrGirl && !s.starter.valid && !s.naming.valid && !s.bag.valid && !(s.shop.valid && s.shopList.valid))
        s.look = UiLook::For(UiLook::Screen::Popups, TouchControls::PhoneLayout());
    // no tail in the opening: whoever speaks fills the screen (Playwright)
    if (s.look && !s.intro.valid && !introWork && nds->GPU.GPU3D.IronTail.on) s.tail = nds->GPU.GPU3D.IronTail.x;
    hide(nds, s);

    std::lock_guard<std::mutex> lock(mutex);
    QString sig = signature(s);
    if (sig != lastSignature) { lastSignature = sig; stateVersion++; }
    state = s;
    preArmedNow = int(preArmed.size());
    if (cardTap.on)
    {
        // the tap's A again while the same message is behind the card (the item's fanfare
        // ignores A); done once it changed or closed
        bool same = false;
        for (const Message& m : s.messages)
            if (m.cardHidden)
            {
                QString t;
                for (const Line& l : m.lines) for (const Run& r : l) t += r.text;
                same |= t == cardTap.text;
            }
        if (!same || ++cardTap.frames > 900) cardTap = CardTap();
        else if (cardTap.frames % 30 == 0 && presses.empty()) { presses.push_back(BtnA); pressTimer = 0; }
    }
    if (!s.shopList.valid) { gridSel = -1; gridPendingA = false; }
    // a menu closed under a queued walk (Up / Down to a row): drop the rest. Not on the screens
    // with no game menu that take Left / Right / B from taps (boy / girl, the starter choice)
    if (!s.menu.valid && !s.shopList.valid && !s.intro.valid && !s.starter.valid && !presses.empty() && presses.front() != BtnA)
    { presses.clear(); pressTimer = 0; }
}

// Cut the windows the overlay draws (with their one-tile frame) out of the game's layers.
void TextUI::hide(NDS* nds, const State& s)
{
    GPU2D::Unit* units[2] = {&nds->GPU.GPU2D_A, &nds->GPU.GPU2D_B};
    units[0]->NumHideRects = units[1]->NumHideRects = 0;
    auto add = [&](const Box& b, int maxY = 192) {
        GPU2D::Unit& u = *units[b.frm < 4 ? 0 : 1];
        if (u.NumHideRects >= GPU2D::Unit::MaxHideRects) return;
        GPU2D::Unit::HideRect& r = u.HideRects[u.NumHideRects++];
        r.bg = b.frm & 3;
        r.x0 = std::max(0, (b.x - 1) * 8); r.y0 = std::max(0, (b.y - 1) * 8);
        r.x1 = std::min(256, (b.x + b.w + 1) * 8); r.y1 = std::min(maxY, (b.y + b.h + 1) * 8);
    };
    for (const Message& m : s.messages) add(m.box);
    // Poke Mart: the game's window frames (BG2) and its icon / cursor sprites (OBJ) go too;
    // the overlay draws the whole shop
    bool aOnTop = nds->PowerControl9 & (1 << 15);
    GPU2D::Unit* top = units[aOnTop ? 0 : 1];
    u32 want = (s.bag.valid || s.naming.valid || s.starter.valid) ? BagLayers : s.intro.valid ? IntroLayers
             : (s.shop.valid && s.shopList.valid) ? ShopLayers : 0;
    // a shop's talk: the game's whole text layers (window, frame, the speech tail) go, our box only
    const bool shopTalkHide = shopTalkNow && !s.bag.valid && !s.naming.valid && !s.intro.valid && !s.starter.valid;
    if (shopTalkHide) want = ShopTalkLayers;
    // (and a message the item card stands in for: no box, no tail)
    // (nor one the new look draws: its box has a tail of its own)
    bool cardHides = false, ownTail = false;
    for (const Message& m : s.messages)
    {
        cardHides |= m.cardHidden;
        ownTail |= s.look && m.style == Speech && !m.panel;
    }
    nds->GPU.GPU3D.IronDropTail = shopTalkHide || cardHides || ownTail;   // the tail is a 3D polygon (GPU3D::IronIsTail)
    if (layersHidden)   // only undo what was set here (the battle panel hides OBJ too)
    {
        units[0]->HideLayers &= ~layersHidden;
        units[1]->HideLayers &= ~layersHidden;
        layersHidden = 0;
    }
    if (want)
    {
        top->HideLayers |= want;
        layersHidden = want;
    }
    if (s.menu.valid) add(s.menu.box);
    // menus set up but not yet drawn (frame()): cut out ahead, never over a message box
    if (!s.menu.valid && !s.bag.valid && !s.naming.valid && !s.intro.valid && !s.starter.valid)
        for (const Box& b : preArmed)
        {
            bool overMessage = false;
            for (const Message& m : s.messages)
                overMessage |= m.box.frm == b.frm && b.x - 1 < m.box.x + m.box.w + 1 && m.box.x - 1 < b.x + b.w + 1
                            && b.y - 1 < m.box.y + m.box.h + 1 && m.box.y - 1 < b.y + b.h + 1;
            if (!overMessage) add(b);
        }
    // the item card's message, on its way: the places the game's system window ("You found X!") can
    // open in are cut out ahead
    const bool field = !s.shop.valid && !s.shopList.valid && !s.bag.valid && !s.naming.valid && !s.intro.valid && !s.starter.valid;
    if (field && aOnTop && s.messages.empty() && !s.menu.valid && s.cardAwaits)
        for (int row : SystemWindowRows) add({FieldSystemBg, 1, row, 30, 4});
}

QString TextUI::signature(const State& s)
{
    QString sig;
    if (s.starter.valid) {
        sig += QString("P%1|%2|%3|%4|%5|%6|%7|%8|").arg(s.starter.set).arg(s.starter.step).arg(s.starter.sel).arg(s.starter.chosen)
               .arg(s.starter.white).arg(s.starter.black).arg(s.starter.yesNo).arg(s.starter.more);
        sig += s.starter.rosa ? "R" : "N";
        for (const Line& l : s.starter.msg) for (const Run& r : l) sig += r.text;
    }
    if (s.intro.valid) sig += QString("I%1%2%3%4%5|").arg(s.intro.choosing).arg(s.intro.input).arg(s.intro.sel).arg(s.intro.who).arg(s.intro.pre);
    if (s.bag.valid)
    {
        const Bag& b = s.bag;
        sig += QString("B%1,%2,%3,%4,%5,%6,%7,%8,%9:").arg(b.sell).arg(b.pocket).arg(b.cursor).arg(b.step)
                   .arg(b.selItem).arg(b.qty).arg(b.money).arg(b.menuCursor).arg(b.menu.size());
        for (size_t i = 0; i < b.ids.size(); i++) sig += QString("%1x%2,").arg(b.ids[i]).arg(b.counts[i]);
        for (const QString& m : b.menu) sig += m + '|';
    }
    auto box = [&](const Box& b) { sig += QString("[%1,%2,%3,%4,%5]").arg(b.frm).arg(b.x).arg(b.y).arg(b.w).arg(b.h); };
    for (const Message& m : s.messages)
    {
        box(m.box);
        sig += m.more ? "+" : "-";
        if (m.scrollPx) sig += QString("^%1").arg(m.scrollPx);   // (a redraw for each step of a scroll)
        if (m.cardHidden) sig += "H";
        sig += QString::number(m.style);
        for (const Line& l : m.lines) { for (const Run& r : l) sig += QString::number(r.color) + r.text; sig += '\n'; }
    }
    if (s.look) sig += QString("L%1").arg(s.tail && !s.messages.empty() ? *s.tail : -1);
    if (s.menu.valid)
    {
        box(s.menu.box);
        sig += QString("%1/%2/%3:").arg(s.menu.top).arg(s.menu.rows).arg(s.menu.cursor);
        for (int i = 0; i < (int)s.menu.items.size(); i++) sig += s.menu.items[i] + QString::number(s.menu.prices[i]) + '|';
    }
    if (s.shopList.valid)
    {
        sig += QString("S%1:").arg(s.shopList.cursor);
        for (int i = 0; i < (int)s.shopList.items.size(); i++) sig += QString::number(s.shopList.itemIds[i]) + ',' + QString::number(s.shopList.prices[i]) + ',' + QString::number(s.shopList.owned[i]) + '|';
        sig += QString("m%1").arg(s.shop.msgOpen);
    }
    if (s.shop.valid) sig += QString("$%1%2%3q%4").arg(s.shop.money).arg(s.shop.showMoney).arg(s.shop.showDesc).arg(s.shop.qtyOpen ? s.shop.clipRow : -1)
                                + QString("i%1x%2b%3").arg(s.shop.qtyItem).arg(s.shop.qty).arg(s.shop.inBag);
    return sig;
}

void TextUI::gamepad(u32& mask)
{
    std::lock_guard<std::mutex> lock(mutex);
    keyboard.pad(mask, state.naming.valid, state.naming.len);
    if (state.menu.valid && ownAnswers() && fieldPopups.horizontalYesNo() && FieldPopups::IsYesNo(QStringList(state.menu.items.begin(), state.menu.items.end())))
    {
        // the phone's Yes / No sit side by side: Left / Right walk the game's Up / Down
        if (~mask & BtnLeft) mask &= ~BtnUp;
        if (~mask & BtnRight) mask &= ~BtnDown;
        mask |= BtnLeft | BtnRight;
    }
    gridInput(mask);
    bagInput(mask);
    starterInput(mask);
    // a drag on a long game list: walk its cursor one row at a time to where the drag wants it
    if (menuWalk >= 0)
    {
        if (!state.menu.valid || menuWalk >= (int)state.menu.items.size()) { menuWalk = -1; menuPickA = false; }
        else if (presses.empty())
        {
            if (state.menu.cursor == menuWalk)
            {
                menuWalk = -1;
                if (menuPickA) { presses.push_back(BtnA); pressTimer = 0; menuPickA = false; }   // (choose(): there, so A)
            }
            else { presses.push_back(menuWalk > state.menu.cursor ? BtnDown : BtnUp); pressTimer = 0; }
        }
    }
    if (presses.empty() || starterKeeps()) return;
    // each press: held 3 frames, then released 3 frames (the game reacts to the press edge)
    if (pressTimer < 3) mask &= ~presses.front();
    if (++pressTimer >= 6) { presses.pop_front(); pressTimer = 0; }
}

u32 TextUI::keepsButtons() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return state.menu.valid || state.shop.valid || state.shopList.valid || state.bag.valid || state.naming.valid || state.starter.valid ? 0xFFF : 0;
}

// Poke Mart grid: the D-pad moves the grid's own selection at once (4 columns); the game's
// list (one column) is then walked there with Up / Down presses. A pressed before it gets
// there is held back and pressed on arrival.
bool TextUI::gridActive() const
{
    return state.shop.valid && state.shopList.valid && !state.shop.qtyOpen && !state.shop.msgOpen
           && !state.menu.valid && !state.shop.gridIdx.empty();
}

int TextUI::gridOfCursor() const
{
    const std::vector<int>& g = state.shop.gridIdx;
    for (int i = 0; i < (int)g.size(); i++) if (g[i] == state.shopList.cursor) return i;
    return -1;
}

void TextUI::gridInput(u32& mask)
{
    const u32 DPad = BtnUp | BtnDown | BtnLeft | BtnRight;
    u32 held = ~mask & DPad;
    if (!gridActive())
    {
        gridHeld = held; gridHoldFrames = 0;
        if (!state.shopList.valid) gridSel = -1;
        return;
    }
    const std::vector<int>& g = state.shop.gridIdx;
    int n = g.size();
    int cur = gridOfCursor();
    if (gridSel < 0 || gridSel >= n) gridSel = cur >= 0 ? cur : 0;

    u32 edge = held & ~gridHeld;
    if (held && held == gridHeld)
    {
        // held: repeat after 18 frames, then every 5
        if (++gridHoldFrames >= 18 && (gridHoldFrames - 18) % 5 == 0) edge = held;
    }
    else gridHoldFrames = 0;
    gridHeld = held;
    int sel = gridSel;
    if (edge & BtnLeft && sel % gridCols > 0) sel--;
    if (edge & BtnRight && sel % gridCols < gridCols - 1 && sel + 1 < n) sel++;
    if (edge & BtnUp && sel - gridCols >= 0) sel -= gridCols;
    if (edge & BtnDown)
    {
        if (sel + gridCols < n) sel += gridCols;
        else if (sel / gridCols < (n - 1) / gridCols) sel = n - 1;   // shorter last row
    }
    if (sel != gridSel) { gridSel = sel; stateVersion++; }
    mask |= DPad;   // the game's list only gets our presses

    int target = g[gridSel];
    bool there = state.shopList.cursor == target;
    if (!there && (~mask & BtnA))
    {
        if (!(gridHeldA)) gridPendingA = true;
        mask |= BtnA;
    }
    gridHeldA = ~mask & BtnA;
    if (presses.empty() && pressTimer == 0)
    {
        if (gridSettle > 0) gridSettle--;   // let the game move its cursor first
        else if (!there) { presses.push_back(target > state.shopList.cursor ? BtnDown : BtnUp); gridSettle = 2; }
        else if (gridPendingA) { presses.push_back(BtnA); gridPendingA = false; }
    }
}

bool TextUI::isVisible()
{
    std::lock_guard<std::mutex> lock(mutex);
    return !state.messages.empty() || state.menu.valid || state.shopList.valid || state.bag.valid || state.intro.valid || state.naming.valid || state.starter.valid || fading
           || fieldPopups.showsCards();
}

QString TextUI::dialogue()
{
    std::lock_guard<std::mutex> lock(mutex);
    QStringList out;
    for (const Message& m : state.messages)
    {
        QStringList lines;
        for (const Line& l : m.lines)
        {
            QString s;
            for (const Run& r : l) s += r.text;
            lines << s;
        }
        while (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();   // (the line a scroll opened, not printed yet)
        out << lines.join("\n");
    }
    return out.join("\n\n");
}

QJsonObject TextUI::gameMenuState()
{
    std::lock_guard<std::mutex> lock(mutex);
    const Box& b = state.menu.box;
    return QJsonObject{{"valid", state.menu.valid}, {"box", QJsonArray{b.frm, b.x, b.y, b.w, b.h}}, {"top", state.menu.top}, {"prearmed", preArmedNow}};
}

bool TextUI::choiceUp()
{
    std::lock_guard<std::mutex> lock(mutex);
    return state.menu.valid || state.shopList.valid || state.bag.valid;
}

bool TextUI::talkUp()
{
    std::lock_guard<std::mutex> lock(mutex);
    return !state.messages.empty();
}

QStringList TextUI::menuRows()
{
    std::lock_guard<std::mutex> lock(mutex);
    QStringList rows;
    if (state.menu.valid)
        for (const QString& r : state.menu.items) rows << r;
    return rows;
}

u32 TextUI::version(u32& popups)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (starterNextMs && clock.nowMs() >= starterNextMs)
        ++stateVersion;   // a starter's / gift's idle loop shows its next frame
    if (genderAnimating || starterAnimating || fading || rivalScene() || dreamScene()) ++stateVersion;   // (Hugh's / the dream's moving backdrop)
    if (fieldPopups.animating()) ++popupTick;   // the popups' rays / fades / balls: their own tick
    if (spriteUntilMs && clock.nowMs() < spriteUntilMs)
        ++stateVersion;   // a trainer's intro is playing   // a portrait or a scene is fading: redraw every frame
    if (press.on && !press.dragged && !press.held && press.cell >= 0
        && std::chrono::steady_clock::now() - press.at >= std::chrono::milliseconds(380))
    {
        // held: show the item's details (lifting then picks nothing)
        press.held = true;
        if (press.bag) { if (press.cell < (int)state.bag.ids.size()) holdItem = state.bag.ids[press.cell]; }
        else if (press.cell < (int)state.shop.gridIdx.size())
        {
            int row = state.shop.gridIdx[press.cell];
            if (row < (int)state.shopList.itemIds.size()) holdItem = state.shopList.itemIds[row];
        }
        ++stateVersion;
    }
    popups = popupTick;
    return stateVersion;
}

void TextUI::choose(int index)
{
    if (!state.menu.valid || index < 0 || index >= (int)state.menu.items.size() || !presses.empty()) return;
    if (ownAnswers() && !state.starter.valid && (!state.intro.valid || state.look))
    {
        // the field popups: walk the game's cursor there one press at a time, checking where it is
        // after each (a press made while the menu was still settling was lost: Yes taken for No), then A
        menuWalk = index;
        menuPickA = true;
        return;
    }
    int d = index - state.menu.cursor;
    for (int i = 0; i < std::abs(d); i++) presses.push_back(d > 0 ? BtnDown : BtnUp);
    presses.push_back(BtnA);
    pressTimer = 0;
}

bool TextUI::selectionNoLock() const
{
    // (the name screen too, 2026-11-28: its keyboard needs the room, and the controls' buttons
    // would only type through the game's own small keyboard)
    // (Hugh's screens too, 2026-12-03: the backdrop and Hugh fill the window, a tap anywhere is A)
    // (Juniper's dream too, 2026-12-10: the town and Juniper fill the window, a tap anywhere is A)
    return state.starter.valid || (state.intro.valid && (state.intro.who == 0 || state.intro.who >= 2)) || state.naming.valid;
}

bool TextUI::tapAnywhere()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (state.messages.empty() || state.menu.valid || state.shopList.valid || state.bag.valid || state.naming.valid
        || !presses.empty())
        return false;
    if (cardStandsIn()) { startCardTap(); return true; }
    presses.push_back(BtnA);
    pressTimer = 0;
    return true;
}

bool TextUI::messageAt(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (state.messages.empty() || state.menu.valid || state.shopList.valid || state.bag.valid || state.naming.valid) return false;
    return std::any_of(messageRects.begin(), messageRects.end(), [&](const QRectF& r) { return r.contains(x, y); });
}

bool TextUI::cardStandsIn() const
{
    for (const Message& m : state.messages) if (m.cardHidden) return true;
    return false;
}

void TextUI::startCardTap()
{
    cardTap = CardTap();
    cardTap.on = true;
    for (const Message& m : state.messages)
        if (m.cardHidden) for (const Line& l : m.lines) for (const Run& r : l) cardTap.text += r.text;
    if (presses.empty()) { presses.push_back(BtnA); pressTimer = 0; }
}

bool TextUI::introStage()
{
    std::lock_guard<std::mutex> lock(mutex);
    return state.intro.valid || introWork != 0 || (state.naming.valid && !state.naming.species);
}

bool TextUI::selectionScreen()
{
    std::lock_guard<std::mutex> lock(mutex);
    return selectionNoLock();
}

bool TextUI::click(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (state.naming.valid)
    {
        // a key of ours: pressed now (drawn pressed), typed when lifted on a key (sliding to
        // another key types that one, like a phone's keyboard); the card's buttons as before
        if (keyboard.touchDown(x, y)) return true;
        return clickAt(x, y);
    }
    if (selectionNoLock())
    {
        // decided when lifted (release): a swipe moves the choice, a tap picks
        selPress.on = true;
        selPress.start = selPress.last = QPointF(x, y);
        return true;
    }
    return clickAt(x, y);
}

// Swipe on a choice screen: the next / previous one, as the D-pad would
void TextUI::selectionSwipe(int dir)
{
    if (!presses.empty()) return;
    const Starter& st = state.starter;
    if (st.valid && st.step == 4)
    {
        if (st.set == 1) presses.push_back(dir > 0 ? BtnDown : BtnUp);   // the gift's list menu
        else presses.push_back(dir > 0 ? BtnRight : BtnLeft);
        pressTimer = 0;
    }
    else if (state.intro.valid && state.intro.choosing) introTap(dir > 0 ? 1 : 0);   // boy left, girl right
}

bool TextUI::clickAt(int x, int y)
{
    if (state.naming.valid)
    {
        if (namingDone.contains(x, y)) keyboard.typeOK();
        return true;   // the name card takes every click
    }
    if (state.starter.valid)
    {
        const Starter& st = state.starter;
        // newest first: the Yes / No buttons are drawn over the panels (added after them)
        for (auto it = starterRects.rbegin(); it != starterRects.rend(); ++it)
            if (const auto& c = *it; c.first.contains(x, y))
            {
                if (c.second == 20) { descOpen = !descOpen; stateVersion++; return true; }   // the description card's button
                if (!presses.empty()) return true;
                if (st.set == 1)
                {
                    // the gift: its list menu and Yes / No are the game's own menus
                    if (c.second == 10 && st.step == 11) choose(0);
                    else if (c.second == 11 && st.step == 11) choose(1);
                    else if (c.second < 3 && st.step == 4)
                    {
                        if (c.second == st.sel && starterKeeps()) presses.push_back(BtnA);
                        else if (c.second == st.sel) choose(c.second);   // tap the picked one again to choose
                        else { int d = c.second - st.sel; for (int k = 0; k < std::abs(d); k++) presses.push_back(d > 0 ? BtnDown : BtnUp); }
                    }
                    pressTimer = 0;
                    return true;
                }
                if (c.second == 10 && st.step == 11) { starterYesNo = 0; stateVersion++; presses.push_back(BtnA); }        // Yes
                else if (c.second == 11 && st.step == 11) { starterYesNo = 1; stateVersion++; presses.push_back(BtnB); }   // No
                else if (c.second < 3 && st.step == 4)
                {
                    // pick it (the game's cursor walks there), tap it again to choose
                    int d = c.second - st.sel;
                    if (d == 0) presses.push_back(BtnA);
                    for (int k = 0; k < std::abs(d); k++) presses.push_back(d > 0 ? BtnRight : BtnLeft);
                }
                pressTimer = 0;
                return true;
            }
        // nothing there: A (with the controls hidden, it moves the gift's messages on)
        if (presses.empty() && st.step != 4 && st.step != 11) { presses.push_back(BtnA); pressTimer = 0; }
        return true;   // the starter screen takes every tap
    }
    if (state.intro.valid)
    {
        for (const auto& c : introButtons)
            if (c.first.contains(x, y)) { introTap(c.second); return true; }
        if (state.intro.choosing && (safeRect.isEmpty() || safeRect.contains(x, y)))
            for (const auto& c : introRects)
                if (c.first.contains(x, y))
                {
                    // pick the one tapped; tap it again (it's picked) to confirm
                    introTap(c.second == state.intro.sel ? 2 : c.second);
                    return true;
                }
    }
    if (state.bag.valid)
    {
        const Bag& b = state.bag;
        if (b.step == BagBrowse)
        {
            for (const auto& c : bagCells)
                if (c.first.contains(x, y))
                {
                    // picked when lifted (tapCell); a drag scrolls, a hold shows the item
                    press = GridPress();
                    press.on = true; press.bag = true; press.cell = c.second; press.start = QPointF(x, y);
                    press.startPos = bagScroll.pos; press.at = std::chrono::steady_clock::now();
                    return true;
                }
            if (bagScroll.area.contains(x, y))
            {
                press = GridPress();
                press.on = true; press.bag = true; press.start = QPointF(x, y); press.startPos = bagScroll.pos;
                press.at = std::chrono::steady_clock::now();
                return true;
            }
            for (const auto& c : bagTabs)
                if (c.first.contains(x, y)) { bagTargetPocket = c.second; return true; }
        }
        if (b.step == BagMenu || b.step == BagConfirm)
            for (const auto& c : bagMenuRows)
                if (c.first.contains(x, y)) { bagMenuTarget = c.second; return true; }
        if (b.step == BagQty || b.step == BagMenu || b.step == BagConfirm)
            for (const QRectF& r : messageRects)
                if (r.contains(x, y))
                {
                    if (b.step == BagQty && presses.empty()) { presses.push_back(BtnA); pressTimer = 0; }
                    return true;
                }
        return false;
    }
    if (gridActive())
    {
        for (const auto& c : gridRects)
            if (c.first.contains(x, y))
            {
                // picked when lifted (tapCell); a drag scrolls, a hold shows the item
                press = GridPress();
                press.on = true; press.cell = c.second; press.start = QPointF(x, y); press.startPos = gridScroll.pos;
                press.at = std::chrono::steady_clock::now();
                return true;
            }
        if (gridScroll.area.contains(x, y))
        {
            press = GridPress();
            press.on = true; press.start = QPointF(x, y); press.startPos = gridScroll.pos;
            press.at = std::chrono::steady_clock::now();
            return true;
        }
    }
    for (int i = 0; i < (int)rowRects.size(); i++)
        if (rowRects[i].contains(x, y))
        {
            if (((int)state.menu.items.size() > state.menu.rows && state.menu.rows > 0) || rowsHidden())
            {
                // a list longer than its window: a drag scrolls it, a tap (on release) picks
                menuPress = MenuPress();
                menuPress.on = true;
                menuPress.index = state.menu.top + i;
                menuPress.start = QPointF(x, y);
                menuPress.startTop = state.menu.top;
                menuPress.middle = middleRow();
                menuPress.pitch = std::max<qreal>(1, rowRects[i].height());
                menuWalk = -1; menuPickA = false;
                return true;
            }
            choose(state.menu.top + i);
            return true;
        }
    if (state.menu.valid) return false;
    if (cardStandsIn() && popupCardRect.contains(x, y)) { startCardTap(); return true; }   // the item card: OK
    for (const QRectF& r : messageRects)
        if (r.contains(x, y))
        {
            if (presses.empty()) { presses.push_back(BtnA); pressTimer = 0; }
            return true;
        }
    return false;
}

void TextUI::tapCell(bool bag, int cell)
{
    if (cell < 0) return;
    if (bag)
    {
        if (!(state.bag.valid && state.bag.step == BagBrowse)) return;
        // tap an item to pick it, tap it again to open its menu / sell it
        if (cell == bagSel) bagPendingA = true;
        else { bagSel = cell; stateVersion++; }
    }
    else
    {
        if (!gridActive()) return;
        // tap an item to pick it, tap it again to buy
        if (cell == gridSel) gridPendingA = true;
        else { gridSel = cell; stateVersion++; }
    }
}

// the game's cursor position that makes its window start at `top` (the window follows the
// cursor: it scrolls when the cursor passes its edge), or -1 when it already does
int TextUI::menuCursorFor(int top) const
{
    const Menu& m = state.menu;
    top = std::clamp(top, 0, std::max(0, (int)m.items.size() - m.rows));
    if (top > m.top) return top + m.rows - 1;   // down: the cursor to the window's bottom row
    if (top < m.top) return top;                // up: to its top row
    return -1;
}

void TextUI::drag(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (menuPress.on)
    {
        qreal dy = y - menuPress.start.y();
        if (!menuPress.dragged && std::abs(dy) < std::max<qreal>(8, menuPress.pitch * 0.4)) return;
        menuPress.dragged = true;
        const int rows = -(int)std::lround(dy / menuPress.pitch);   // finger up = later rows
        const int walk = rowsHidden() ? menuWalkTo(menuPress.middle, rows) : menuCursorFor(menuPress.startTop + rows);
        if (walk >= 0) menuWalk = walk;
        return;
    }
    if (keyboard.touchMove(x, y)) return;
    if (selPress.on) { selPress.last = QPointF(x, y); return; }
    if (!press.on || press.held) return;
    Scroller& sc = press.bag ? bagScroll : gridScroll;
    qreal dy = y - press.start.y();
    if (!press.dragged && std::abs(dy) < std::max<qreal>(8, sc.pitch * 0.15)) return;
    press.dragged = true;   // a drag: scrolls, picks nothing
    qreal pos = std::max<qreal>(0, std::min(sc.maxTop, press.startPos - dy / std::max<qreal>(1, sc.pitch)));
    if (pos != sc.pos) { sc.pos = pos; stateVersion++; }
}

void TextUI::release(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (menuPress.on)
    {
        bool tap = !menuPress.dragged && x >= 0 && y >= 0;
        int index = menuPress.index;
        menuPress = MenuPress();
        if (tap) choose(index);
        return;
    }
    if (keyboard.touchUp(x, y, state.naming.len)) return;
    if (selPress.on)
    {
        selPress.on = false;
        if (x < 0 || y < 0) return;   // the touch was lost
        const qreal dx = x - selPress.start.x(), dy = y - selPress.start.y();
        const qreal swipeMin = std::max<qreal>(30, paintW * 0.06);
        if (std::abs(dx) >= swipeMin && std::abs(dx) > 1.5 * std::abs(dy)) selectionSwipe(dx < 0 ? +1 : -1);
        else if (std::hypot(dx, dy) < swipeMin)
        {
            int sx = int(selPress.start.x()), sy = int(selPress.start.y());
            // nothing to tap there: A, as the hidden controls would (moves a message on)
            if (!clickAt(sx, sy) && presses.empty() && !state.menu.valid) { presses.push_back(BtnA); pressTimer = 0; }
        }
        return;
    }
    if (!press.on) return;
    Scroller& sc = press.bag ? bagScroll : gridScroll;
    if (press.dragged) { sc.pos = std::round(sc.pos); stateVersion++; }   // settle on a whole row
    else if (!press.held && x >= 0 && y >= 0) tapCell(press.bag, press.cell);   // (x < 0: the touch was lost)
    if (holdItem) { holdItem = 0; stateVersion++; }
    press = GridPress();
}

void TextUI::wheel(int steps)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (state.menu.valid && rowsHidden())
    {
        menuWalk = menuWalkTo(menuWalk >= 0 ? menuWalk : middleRow(), steps);
        return;
    }
    if (state.menu.valid && (int)state.menu.items.size() > state.menu.rows && !state.shopList.valid && !state.bag.valid)
    {
        int base = menuWalk >= 0 ? std::clamp(menuWalk - (steps > 0 ? state.menu.rows - 1 : 0), 0, (int)state.menu.items.size() - 1)
                                 : state.menu.top;
        int walk = menuCursorFor(base + steps);
        if (walk >= 0) menuWalk = walk;
        return;
    }
    Scroller* sc = state.bag.valid ? &bagScroll : gridActive() ? &gridScroll : nullptr;
    if (!sc) return;
    qreal pos = std::max<qreal>(0, std::min(sc->maxTop, std::round(sc->pos) + steps));
    if (pos != sc->pos) { sc->pos = pos; stateVersion++; }
}

// the first row shown: follows the selection when it changes (D-pad, a tap), else stays
// where it was scrolled
void TextUI::scrollGrid(Scroller& sc, int rowsAll, int rowsShown, int selRow)
{
    sc.maxTop = std::max(0, rowsAll - rowsShown);
    if (selRow >= 0 && selRow != sc.lastSel && !(press.on && press.dragged))
    {
        if (selRow < sc.pos) sc.pos = selRow;
        if (selRow > sc.pos + rowsShown - 1) sc.pos = selRow - rowsShown + 1;
    }
    sc.lastSel = selRow;
    sc.pos = std::max<qreal>(0, std::min(sc.maxTop, sc.pos));
}

bool TextUI::wantsPoint(int x, int y)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (selectionNoLock()) return true;   // the on-screen controls are hidden: every touch is the screen's
    for (const QRectF& r : rowRects) if (r.contains(x, y)) return true;
    for (const auto& c : gridRects) if (c.first.contains(x, y)) return true;
    if (state.naming.valid && namingDone.contains(x, y)) return true;
    if (state.starter.valid && (safeRect.isEmpty() || safeRect.contains(x, y)))
        for (const auto& c : starterRects) if (c.first.contains(x, y)) return true;
    if (state.intro.valid)
        for (const auto& c : introButtons) if (c.first.contains(x, y)) return true;
    // the portraits fill the window: only the part clear of the on-screen controls
    if (safeRect.isEmpty() || safeRect.contains(x, y))
        for (const auto& c : introRects) if (c.first.contains(x, y)) return true;
    if (state.bag.valid)
    {
        for (const auto& c : bagCells) if (c.first.contains(x, y)) return true;
        for (const auto& c : bagTabs) if (c.first.contains(x, y)) return true;
        for (const auto& c : bagMenuRows) if (c.first.contains(x, y)) return true;
    }
    return false;
}

bool TextUI::key(int digit)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!state.menu.valid || digit < 1 || digit > 9 || digit > state.menu.rows) return false;
    choose(state.menu.top + digit - 1);
    return true;
}

// --- drawing: the game's white text windows, redrawn at window resolution ----------------

// an item's facts and words from the game data reader (GameData.h: battle_data.tsv I lines)
QString TextUI::itemName(int item)
{
    const std::optional<Item> it = itemOf(item);
    return it ? it->name : QString("Item %1").arg(item);
}

std::optional<TextUI::Item> TextUI::itemOf(int item)
{
    DuoItemFacts f;
    if (item < 0 || item > 0xFFFF || !duo_data_item(u16(item), &f)) return std::nullopt;
    return Item{GameData::ItemName(item), GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, item), int(f.price)};
}

void TextUI::paintIcon(QPainter& p, int item, const QRectF& area)
{
    const QImage img = GameData::ItemIcon(item);
    if (img.isNull()) return;
    // the art doesn't sit in the middle of its 32x32 cell: centre its visible pixels
    int x0 = img.width(), y0 = img.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++)
            if (qAlpha(img.pixel(x, y)) > 0)
            {
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    const QRect vis = x1 < 0 ? img.rect() : QRect(QPoint(x0, y0), QPoint(x1, y1));
    int k = std::max(1, int(std::min(area.width(), area.height()) / 32));   // whole pixels
    QPointF c = area.center() - QPointF((vis.x() + vis.width() / 2.0) * k, (vis.y() + vis.height() / 2.0) * k);
    QRectF dst(std::round(c.x()), std::round(c.y()), img.width() * k, img.height() * k);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(dst, img);
    p.restore();
}

// Panel scale for the shop and the bag: window pixels per panel unit. On Android it is the
// DS pixel (the phone's screen is small); on PC about half of it, so a large window shows
// smaller text and more cards, but never below 1-2 window pixels per unit.
qreal TextUI::panelScale(int winH) const
{
    qreal sy = winH / 192.0;
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)   // (the paint harness renders the phone layout)
    return sy * 0.9;   // a little under the DS pixel: more fits between the on-screen controls
#else
    return std::max(std::min(sy, 2.0), sy * 0.5);
#endif
}

// A message along the bottom of the shop / bag panel (the clerk's, the bag's).
void TextUI::paintPanelMessage(QPainter& p, const QRectF& r, const Message& m, int unit)
{
    paintBox(p, r, Speech);
    messageRects.push_back(r);
    QFont f = pixelFont(unit);
    for (int u = unit; u > 1; u--)
    {
        f = pixelFont(u);
        qreal w = 0;
        for (const Line& l : m.lines) { qreal lw = 0; for (const Run& run : l) lw += QFontMetricsF(f).horizontalAdvance(run.text); w = std::max(w, lw); }
        if (w <= r.width() - 2 * f.pixelSize()) break;
    }
    p.setFont(f);
    QFontMetricsF fm(f);
    qreal lineH = f.pixelSize() * 1.05;
    qreal y = r.center().y() - lineH * m.lines.size() / 2;
    for (const Line& l : m.lines)
    {
        paintLine(p, l, QPointF(r.x() + f.pixelSize() * 0.8, y + (lineH + fm.ascent() - fm.descent()) / 2));
        y += lineH;
    }
}

// The Poke Mart as a grid: money and the selected item's details on the left, every item as
// a card (icon, price, how many you have) on the right, the clerk's message along the bottom
// with the Yes / No above it.
void TextUI::paintShop(QPainter& p, int winW, int winH, int)
{
    const Menu& L = state.shopList;
    const Shop& sh = state.shop;
    const std::vector<int>& g = sh.gridIdx;
    const qreal s = panelScale(winH), H = winH / s;
    // at most MaxCols cards across, the whole layout centred (a wide PC window)
    const qreal W = std::min<qreal>(winW / s, 92 + 10 + MaxCols * CardW + (MaxCols - 1) * 3 + 2), ox = (winW / s - W) / 2;
    const int unit = std::max(1, int(s + 0.5));
    auto R = [&](qreal x0, qreal y0, qreal x1, qreal y1) { return QRectF((ox + x0) * s, y0 * s, (x1 - x0) * s, (y1 - y0) * s); };
    struct RadiusGuard { qreal& r; RadiusGuard(qreal& r, qreal v) : r(r) { r = v; } ~RadiusGuard() { r = -1; } } radius(boxRadius, 7 * s);
    QFont big = pixelFont(unit), small = pixelFont(std::max(1, unit * 2 / 3));
    const QColor Card(238, 242, 250), CardEdge(204, 212, 226), Sel(214, 230, 255), Price(40, 104, 224), Dim(120, 128, 146);
    auto text = [&](const QFont& f, const QString& str, const QRectF& r, int align, const QColor& c) {
        p.setFont(f);
        qreal shd = std::max(1.0, f.pixelSize() / 16.0);
        p.setPen(ShadowColor);
        p.drawText(r.translated(shd, shd), align, str);
        p.setPen(c);
        p.drawText(r, align, str);
    };
    auto card = [&](const QRectF& r, const QColor& fill, const QColor& edge, qreal width) {
        QPainterPath path;
        qreal rad = std::min(r.width(), r.height()) * 0.16;
        path.addRoundedRect(r, rad, rad);
        p.fillPath(path, fill);
        p.setPen(QPen(edge, width));
        p.drawPath(path);
    };

    const Message* talk = nullptr;
    for (const Message& m : state.messages) if (m.panel) talk = &m;
    bool menuUp = state.menu.valid;
    qreal bottom = (talk || menuUp) ? H - 60 : H - 2;

    // money (top left)
    QRectF money = R(2, 2, 86, 30);
    paintBox(p, money);
    text(small, "Money", money.adjusted(5 * s, 2 * s, -5 * s, -money.height() / 2), Qt::AlignLeft | Qt::AlignVCenter, Dim);
    text(big, QString::fromUtf8("₽%1").arg(sh.money), money.adjusted(5 * s, money.height() / 2 - 3 * s, -5 * s, -2 * s),
         Qt::AlignRight | Qt::AlignVCenter, TextColor);

    // grid (right): as many columns and rows as fit
    QRectF panel = R(90, 2, W - 2, bottom);
    paintBox(p, panel);
    int n = g.size();
    const qreal pad = 5, gap = 3, gridW = W - 2 - 90, panelH = bottom - 2;
    int cols = std::max(1, std::min(MaxCols, int((gridW - 2 * pad + gap) / (CardW + gap))));
    gridCols = cols;
    qreal cw = (gridW - 2 * pad - (cols - 1) * gap) / cols;
    int rowsShown = std::max(1, int((panelH - 2 * pad + gap) / (CardH + gap)));
    qreal ch = std::min<qreal>(CardH + 8, (panelH - 2 * pad - (rowsShown - 1) * gap) / rowsShown);
    int rowsAll = (n + cols - 1) / cols;
    int sel = gridSel;
    if (sh.qtyOpen || sh.msgOpen || sel < 0 || sel >= n)
    {
        sel = -1;   // the item the game's cursor is on (while buying)
        for (int i = 0; i < n; i++) if (g[i] == L.cursor) sel = i;
    }
    scrollGrid(gridScroll, rowsAll, rowsShown, sel >= 0 ? sel / cols : -1);
    gridScroll.pitch = (ch + gap) * s;
    gridScroll.area = panel;
    const int first = int(std::floor(gridScroll.pos));
    const qreal frac = gridScroll.pos - first;
    gridTopRow = first;
    const QRectF inner = panel.adjusted(0, pad * s * 0.5, 0, -pad * s * 0.5);
    p.save();
    p.setClipRect(inner);
    for (int rr = 0; rr <= rowsShown; rr++)
        for (int c = 0; c < cols; c++)
        {
            int i = (first + rr) * cols + c;
            if (i >= n) break;
            int row = g[i];
            qreal x = 90 + pad + c * (cw + gap), y = 2 + pad + (rr - frac) * (ch + gap);
            QRectF r = R(x, y, x + cw, y + ch);
            if (!r.intersects(inner)) continue;
            bool on = i == sel;
            card(r, on ? Sel : Card, on ? Price : CardEdge, on ? std::max(2.0, 1.4 * s) : std::max(1.0, 0.6 * s));
            gridRects.push_back({r.intersected(inner), i});
            qreal priceH = 11;
            qreal iy = y + 2 + std::max(0.0, (ch - priceH - 2 - 32) / 2);
            paintIcon(p, L.itemIds[row], R(x + 2, iy, x + cw - 2, iy + 32));
            text(small, QString::fromUtf8("₽%1").arg(L.prices[row]), R(x + 1, y + ch - priceH - 1, x + cw - 1, y + ch - 1),
                 Qt::AlignHCenter | Qt::AlignVCenter, on ? Price : TextColor);
            if (L.owned[row] > 0)
                text(small, QString::fromUtf8("×%1").arg(L.owned[row]), R(x + 2, y + 1, x + cw - 3, y + 10),
                     Qt::AlignRight | Qt::AlignTop, Dim);
        }
    auto arrow = [&](qreal cy, bool up) {
        qreal a = 3 * s, cx = panel.center().x();
        QPainterPath tp;
        tp.moveTo(cx - a, cy + (up ? a * 0.5 : -a * 0.5)); tp.lineTo(cx + a, cy + (up ? a * 0.5 : -a * 0.5));
        tp.lineTo(cx, cy + (up ? -a * 0.5 : a * 0.5)); tp.closeSubpath();
        p.fillPath(tp, QColor(232, 72, 56));
    };
    p.restore();
    if (gridScroll.pos > 0.01) arrow(panel.top() + 2.5 * s, true);
    if (gridScroll.pos < gridScroll.maxTop - 0.01) arrow(panel.bottom() - 2.5 * s, false);
    if (holdItem > 0)
    {
        int price = 0, owned = 0;
        for (int i = 0; i < (int)L.itemIds.size(); i++)
            if (L.itemIds[i] == holdItem) { price = L.prices[i]; owned = L.owned[i]; }
        paintItemPopup(p, panel, holdItem, s, QString::fromUtf8("₽%1  ·  In Bag ×%2").arg(price).arg(owned));
    }

    // the clerk's message, and the Yes / No above it on the right
    if (talk) paintPanelMessage(p, R(2, H - 56, W - 2, H - 2), *talk, unit);
    if (menuUp)
    {
        const Menu& m = state.menu;
        qreal rowH = 15, w = 70;
        qreal y1 = bottom + 2, y0 = y1 - m.rows * rowH - 6;
        paintBox(p, R(W - 2 - w, y0, W - 2, y1));
        for (int i = 0; i < m.rows && m.top + i < (int)m.items.size(); i++)
        {
            QRectF r = R(W - 2 - w + 4, y0 + 3 + i * rowH, W - 6, y0 + 3 + (i + 1) * rowH);
            bool on = m.top + i == m.cursor;
            if (on) card(r.adjusted(0, s * 0.5, 0, -s * 0.5), Sel, Price, std::max(2.0, s));
            text(big, m.items[m.top + i], r.adjusted(8 * s, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, on ? Price : TextColor);
            rowRects.push_back(r);
        }
    }

    // details of the selected item (left)
    QRectF det = R(2, 34, 86, bottom);
    paintBox(p, det);
    int item = sh.qtyOpen && sh.qtyItem > 0 ? sh.qtyItem : (sel >= 0 ? L.itemIds[g[sel]] : -1);
    if (item <= 0) return;
    int row = sel >= 0 ? g[sel] : -1;
    const std::optional<Item> found = itemOf(item);
    QString name = found ? found->name : (row >= 0 ? L.items[row] : QString());
    qreal y = 37;
    qreal iconH = sh.qtyOpen ? 32 : 40;
    paintIcon(p, item, R(12, y - 2, 76, y - 2 + iconH));
    y += iconH - 3;
    QFont nf = big;
    for (int u = unit; u > 1 && QFontMetricsF(nf).horizontalAdvance(name) > det.width() - 8 * s; u--) nf = pixelFont(u - 1);
    text(nf, name, R(4, y, 84, y + 13), Qt::AlignHCenter | Qt::AlignVCenter, TextColor);
    y += 13;
    int price = sh.qtyOpen && sh.unitPrice > 0 ? sh.unitPrice : (row >= 0 ? L.prices[row] : 0);
    int owned = sh.qtyOpen ? std::max(0, sh.inBag) : (row >= 0 ? L.owned[row] : 0);
    text(small, QString::fromUtf8("₽%1").arg(price), R(6, y, 84, y + 10), Qt::AlignLeft | Qt::AlignVCenter, Price);
    text(small, QString("In Bag: %1").arg(owned), R(6, y, 82, y + 10), Qt::AlignRight | Qt::AlignVCenter, Dim);
    y += 12;
    p.setPen(QPen(CardEdge, std::max(1.0, 0.5 * s)));
    p.drawLine(QPointF((ox + 8) * s, y * s), QPointF((ox + 80) * s, y * s));
    y += 3;
    if (sh.qtyOpen)
    {
        QRectF qr = R(8, y, 80, y + 18);
        card(qr, Sel, Price, std::max(2.0, s));
        text(big, QString::fromUtf8("×%1").arg(sh.qty), qr, Qt::AlignCenter, TextColor);
        qreal a = 2.6 * s, cy = qr.center().y();
        for (int k = 0; k < 2; k++)
        {
            qreal cx = (ox + (k ? 74 : 14)) * s;
            QPainterPath tp;
            if (k == 0) { tp.moveTo(cx - a, cy + a * 0.5); tp.lineTo(cx + a, cy + a * 0.5); tp.lineTo(cx, cy - a * 0.7); }
            else { tp.moveTo(cx - a, cy - a * 0.5); tp.lineTo(cx + a, cy - a * 0.5); tp.lineTo(cx, cy + a * 0.7); }
            tp.closeSubpath();
            p.fillPath(tp, Price);
        }
        y += 21;
        text(small, "Total", R(6, y, 84, y + 12), Qt::AlignLeft | Qt::AlignVCenter, Dim);
        text(big, QString::fromUtf8("₽%1").arg((long long)sh.qty * sh.unitPrice), R(6, y, 82, y + 12),
             Qt::AlignRight | Qt::AlignVCenter, TextColor);
        return;
    }
    if (found && !found->desc.isEmpty())
    {
        QString desc = found->desc;
        desc.replace('\n', ' ');
        QRectF dr = R(6, y, 82, bottom - 3);
        QFont df = small;
        for (int u = std::max(1, unit * 2 / 3); u > 1; u--)
        {
            df = pixelFont(u);
            if (QFontMetricsF(df).boundingRect(dr, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, desc).height() <= dr.height()) break;
        }
        text(df, desc, dr, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, TextColor);
    }
}


// A held card: the item large, with its name, price / count and description, over the grid
void TextUI::paintItemPopup(QPainter& p, const QRectF& area, int item, qreal s, const QString& extra)
{
    const std::optional<Item> f = itemOf(item);
    if (!f) return;
    const int unit = std::max(1, int(s + 0.5));
    p.save();
    {
        QPainterPath dim;
        dim.addRoundedRect(area, boxRadius > 0 ? boxRadius : 7 * s, boxRadius > 0 ? boxRadius : 7 * s);
        p.fillPath(dim, QColor(14, 16, 24, 110));
    }
    QRectF r = area.adjusted(area.width() * 0.08, area.height() * 0.08, -area.width() * 0.08, -area.height() * 0.08);
    QPainterPath path;
    path.addRoundedRect(r, 8 * s, 8 * s);
    p.fillPath(path, QColor(250, 250, 252, 250));
    p.setPen(QPen(QColor(40, 104, 224), std::max(2.0, 1.4 * s)));
    p.drawPath(path);
    const qreal pad = 7 * s, icon = std::min<qreal>(48 * s, r.height() * 0.45);
    paintIcon(p, item, QRectF(r.left() + pad, r.top() + pad, icon, icon));
    QFont big = pixelFont(unit), small = pixelFont(std::max(1, unit * 2 / 3));
    QRectF head(r.left() + pad * 2 + icon, r.top() + pad, r.right() - pad - (r.left() + pad * 2 + icon), icon);
    p.setFont(big);
    p.setPen(TextColor);
    p.drawText(head.adjusted(0, 0, 0, -icon / 2), Qt::AlignLeft | Qt::AlignVCenter, f->name);
    p.setFont(small);
    p.setPen(QColor(40, 104, 224));
    p.drawText(head.adjusted(0, icon / 2, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, extra);
    QRectF desc(r.left() + pad, r.top() + pad * 1.5 + icon, r.width() - 2 * pad, r.bottom() - pad - (r.top() + pad * 1.5 + icon));
    // the description, as large as fits
    for (int u = unit; u >= 1; u--)
    {
        QFont df = pixelFont(u);
        QFontMetricsF fm(df);
        if (fm.boundingRect(desc, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, f->desc).height() <= desc.height() || u == 1)
        {
            p.setFont(df);
            break;
        }
    }
    p.setPen(TextColor);
    p.drawText(desc, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, f->desc);
    p.restore();
}


void TextUI::paint(QPainter& p, int winW, int winH)
{
    paint(p, winW, winH, QRectF(0, 0, winW, winH), true);
}

// The new-game screens (boy / girl, a character alone, the name card, Hugh) change with a
// dip through black like the game's own scene changes: the old one fades out (FadeOutMs),
// the new one fades in (FadeInMs). Into and out of the game's own screens they cross-fade.
// Juniper's dream (card ub0etf90, mockup 3): between its own screens the dip is its pastel; back
// to the game (the flight to Mom, or the game's own movie) it whitens to the pastel, then the
// pastel clears off the game.
namespace
{
const int FadeOutMs = 200, FadeInMs = 260;
const int DreamWhitenMs = 600, DreamClearMs = 400;

// One scene change, chosen once: the old scene goes (outMs: over the game, see-through, when
// crossOut; else under the dip coming up as 1 - (1 - t)^outEase), the game shows under the dip
// clearing (clearMs), the new scene comes (inMs: see-through to opaque when crossIn, else from
// under the dip). 0 ms = that part isn't there.
struct Fade
{
    int outMs = 0, clearMs = 0, inMs = 0;
    QColor dip;
    int outEase = 1;
    bool crossOut = false, crossIn = false;
};

Fade PickFade(bool fromGame, bool toGame, bool dreamOld, bool dreamNew)
{
    Fade f;
    if (fromGame) { f.inMs = FadeInMs; f.crossIn = true; }
    else if (toGame && dreamOld) { f.outMs = DreamWhitenMs; f.clearMs = DreamClearMs; f.dip = IntroDream::Wash(); f.outEase = 2; }
    else if (toGame) { f.outMs = FadeOutMs + FadeInMs / 2; f.crossOut = true; }
    else { f.outMs = FadeOutMs; f.inMs = FadeInMs; f.dip = dreamOld && dreamNew ? IntroDream::Wash() : QColor(0, 0, 0); }
    return f;
}
}

QString TextUI::sceneKey(const State& s)
{
    if (s.starter.valid) return QString("S");
    if (s.naming.valid) return s.naming.species ? QString("NP") : QString("N%1").arg(s.naming.rival ? 2 : 1);
    if (s.intro.valid) return s.intro.who == 0 ? QString("I0") : QString("I%1-%2").arg(s.intro.who).arg(s.intro.who == 1 ? s.intro.sel : 0);
    return QString();
}

void TextUI::paint(QPainter& p, int winW, int winH, const QRectF& safe, bool keep)
{
    std::lock_guard<std::mutex> lock(mutex);
    starterArt = starterLook.at(QSizeF(winW, winH), TouchControls::PhoneLayout(), keep);
    const QString key = sceneKey(state);
    const qint64 now = clock.nowMs();
    if (key != fadeKey)
    {
        // what was on screen fades out first (the last scene painted, kept as a copy)
        fadeOldKey = fadeKey;
        fadeOld = lastScene;
        fadeKey = key;
        fadeStart = now;
        fading = !(fadeOldKey.isEmpty() && key.isEmpty());
    }
    if (!key.isEmpty()) lastScene = state;
    // the dream's images are held only while the intro runs (IntroDream::release): not dropped on
    // Hugh's screens, which come back to the dream (section 12) and would rebuild it under the mutex
    auto releaseDream = [&] { if (!fading && !state.intro.valid && !state.naming.valid) dream.release(); };
    if (!fading) { paintScene(p, winW, winH, safe); releaseDream(); return; }

    const int ms = int(now - fadeStart);
    const Fade f = PickFade(fadeOldKey.isEmpty(), key.isEmpty(), DreamScene(fadeOld), DreamScene(state));
    auto cover = [&](double alpha) {
        QColor c = f.dip;
        c.setAlphaF(std::clamp(alpha, 0.0, 1.0));
        p.fillRect(QRectF(0, 0, winW, winH), c);
    };
    p.save();
    if (ms < f.outMs)
    {
        // the old scene: over the game, see-through (its text windows under it: the game's own are
        // cut out), or under the dip
        const double t = double(ms) / f.outMs;
        if (f.crossOut) paintScene(p, winW, winH, safe);
        State cur = state;
        state = fadeOld;
        if (f.crossOut) p.setOpacity(1 - t * t);
        paintScene(p, winW, winH, safe);
        state = cur;
        p.setOpacity(1);
        if (!f.crossOut) cover(1 - std::pow(1 - t, f.outEase));
    }
    else if (ms < f.outMs + f.clearMs)
    {
        // the game under the dip, clearing
        const double t = double(ms - f.outMs) / f.clearMs;
        paintScene(p, winW, winH, safe);
        cover((1 - t) * (1 - t));
    }
    else if (ms < f.outMs + f.clearMs + f.inMs)
    {
        // the new scene: from see-through, or from under the dip
        const double t = double(ms - f.outMs - f.clearMs) / f.inMs;
        if (f.crossIn) p.setOpacity(t);
        paintScene(p, winW, winH, safe);
        p.setOpacity(1);
        if (!f.crossIn) cover((1 - t) * (1 - t));
    }
    else
    {
        // done: draw what's up now. Back to the game that's its text windows: this is the last
        // repaint until something changes, so skipping it left the game's message hidden with
        // only its speech tail showing (Bianca's "Great pick!" after the gift screen)
        fading = false;
        paintScene(p, winW, winH, safe);
    }
    p.restore();
    releaseDream();
}

void TextUI::paintScene(QPainter& p, int winW, int winH, const QRectF& safe)
{
    paintW = winW;
    paintH = winH;
    const bool full = safe.width() >= winW - 1 && safe.height() >= winH - 1;
    safeOff = full ? QPointF() : safe.topLeft();
    safeRect = full ? QRectF() : safe;
    introRects.clear();
    fullBackdrop = false;
    starterRects.clear();
    if (namingPainted()) { namingPainter(p, winW, winH, namingShownNoLock()); return; }
    if (state.starter.valid)
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        paintStarter(p, winW, winH);
        p.restore();
        // the game's own fade to white / black, over the overlay
        if (state.starter.white) p.fillRect(QRectF(0, 0, winW, winH), QColor(255, 255, 255, state.starter.white * 255 / 16));
        if (state.starter.black) p.fillRect(QRectF(0, 0, winW, winH), QColor(0, 0, 0, state.starter.black * 255 / 16));
        return;
    }
    starterLastMs = 0;
    starterNextMs = 0;          // (the choice screen is gone: its loops stop asking for frames)
    starterAnimating = false;
    if (!full)
    {
        // backdrops fill the whole window (the controls are drawn over them), the rest goes in the safe area
        if (state.naming.valid)
        {
            paintNamingBackdrop(p, winW, winH);   // (the name card's: one place decides it)
            fullBackdrop = true;
        }
        else if (state.intro.valid)
        {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            paintIntro(p, winW, winH);
            p.restore();
        }
        else if (state.bag.valid)
            p.fillRect(QRectF(0, 0, winW, winH), QColor(14, 16, 24));
    }
    p.save();
    p.translate(safeOff);
    paintArea(p, full ? winW : (int)safe.width(), full ? winH : (int)safe.height());
    p.restore();
    // the tap targets were recorded in the safe area's coordinates
    if (!full)
    {
        for (QRectF& r : rowRects) r.translate(safeOff);
        for (QRectF& r : messageRects) r.translate(safeOff);
        popupCardRect.translate(safeOff);
        for (auto& c : gridRects) c.first.translate(safeOff);
        for (auto& c : bagCells) c.first.translate(safeOff);
        for (auto& c : bagTabs) c.first.translate(safeOff);
        for (auto& c : bagMenuRows) c.first.translate(safeOff);
        namingDone.translate(safeOff);
        keyboard.shiftRects(safeOff);
        for (auto& c : introButtons) c.first.translate(safeOff);
        fieldPopups.shiftRects(safeOff);
    }
}


void TextUI::paintArea(QPainter& p, int winW, int winH)
{
    const bool introDone = safeOff != QPointF();   // the intro's backdrop is already drawn
    rowRects.clear();
    messageRects.clear();
    qreal sx = winW / 256.0, sy = winH / 192.0;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    if (!fontTried && !fontDir.empty())
    {
        fontTried = true;
        PanelStyle::LoadGameFont(QString::fromStdString(fontDir));   // shared with the other overlays
        fontFamily = PanelStyle::GameFontFamily();
    }
    p.setRenderHint(QPainter::TextAntialiasing, fontFamily.isEmpty());
    const int unit = fontUnit(sy);
    QFont font = pixelFont(unit);
    p.setFont(font);

    gridRects.clear();
    bagCells.clear(); bagTabs.clear(); bagMenuRows.clear();
    namingDone = QRectF();
    keyboard.clearRects();
    introButtons.clear();
    if (!introDone) introRects.clear();
    if (state.naming.valid) { paintNaming(p, winW, winH); p.restore(); return; }
    if (state.intro.valid && !introDone) paintIntro(p, winW, winH);
    if (!(state.intro.valid && state.intro.who == 0)) { genderLastMs = 0; genderAnimating = false; }   // next time it opens without a fade
    if (state.bag.valid) paintBag(p, winW, winH, unit);
    if (state.shop.valid && state.shopList.valid) paintShop(p, winW, winH, unit);
    p.setFont(font);
    if (state.look) { paintLook(p); p.restore(); return; }

    paintMessages(p, winW, winH, font);
    if (state.intro.valid) paintIntroButtons(p, winW, winH);
    const bool popupPlace = !state.intro.valid && !state.starter.valid && !state.bag.valid
                            && !(state.shop.valid && state.shopList.valid);
    const bool duoPopups = fieldPopups.on() && popupPlace;
    popupCardRect = QRectF();
    if (popupPlace)   // the item card, the notes (FieldPopups.h; the app's own with the setting off too)
        popupCardRect = fieldPopups.paintCards(p, QRectF(0, 0, winW, winH), QSizeF(paintW, paintH), messageRects,
                               [](int item) { return GameData::ItemIcon(item); },
                               itemName);
    if (state.menu.valid && duoPopups)
    {
        // the game's Yes / No and lists as Duotone popups; the rows' rects take the taps as before
        FieldPopups::MenuView mv;
        for (const QString& it : state.menu.items) mv.items << it;
        mv.top = state.menu.top; mv.rows = state.menu.rows; mv.cursor = state.menu.cursor;
        for (const QRectF& r : fieldPopups.paintMenu(p, QRectF(0, 0, winW, winH), QSizeF(paintW, paintH), mv, messageRects))
            rowRects.push_back(r);
    }
    else if (state.menu.valid && !(state.shop.valid && state.shopList.valid) && !introYesNo())
    {
        paintGameMenu(p, winW, winH, unit, font);
    }

    p.restore();
}


// --- the bag -----------------------------------------------------------------------------

bool TextUI::bagWorkValid(NDS* nds, u32 w) const
{
    if (!InRAM(w) || (w & 3) || !HeapBlockUsed(nds, w, "procsys.c")) return false;
    u32 step = Rd32(nds, w + BagStepFn);
    if (!(step & 1) || step < BagOvStart || step >= BagOvEnd) return false;
    u32 pocket = Rd32(nds, w + BagPocket), row = Rd32(nds, w + BagRow);
    s32 scroll = (s32)Rd32(nds, w + BagScroll);
    return pocket < 6 && row <= 5 && scroll >= -1 && scroll < 700 && InRAM(Rd32(nds, w + BagItems));
}

// Reads the open bag into `b`. False: no bag, or a step the overlay doesn't know for a while
// (the game's own top screen shows then).
bool TextUI::readBag(NDS* nds, Bag& b)
{
    b = Bag();
    if (Rd32(nds, BagCode) != BagCode0 || Rd32(nds, BagCode + 4) != BagCode1) { bagWork = 0; lastBag = Bag(); return false; }
    if (!bagWorkValid(nds, bagWork))
    {
        bagWork = 0;
        lastBag = Bag();   // closed: nothing old to show when the next bag opens
        if (--bagScanTimer > 0) return false;
        bagScanTimer = 30;
        for (u32 a = 0x02200000; a < 0x023F0000; a += 4)
        {
            u32 step = Rd32(nds, a + BagStepFn);
            if (step >= BagOvStart && step < BagOvEnd && (step & 1) && bagWorkValid(nds, a)) { bagWork = a; break; }
        }
        if (!bagWork) return false;
    }
    u32 w = bagWork;
    u32 step = Rd32(nds, w + BagStepFn);
    b.step = step == BagStepBrowse ? BagBrowse : step == BagStepMenu ? BagMenu
           : step == BagStepQty ? BagQty : step == BagStepConfirm ? BagConfirm : BagOther;
    if (b.step == BagOther)
    {
        // animations (pocket switch, opening the menu): keep the last picture a little while
        if (++bagOtherFrames > 20 || !lastBag.valid) return false;
        b = lastBag;
        b.step = BagOther;
        b.menu.clear();
        return true;
    }
    bagOtherFrames = 0;
    b.valid = true;
    b.sell = Rd32(nds, w + BagMode) == 4;
    b.pocket = Rd32(nds, w + BagPocket);
    b.cursor = (s32)Rd32(nds, w + BagRow) + (s32)Rd32(nds, w + BagScroll) + 1;
    u32 bag = Rd32(nds, w + BagItems);
    auto inFreeSpace = [&](int item) { return (Rd32(nds, bag + FreeSpaceBits + (item >> 5) * 4) >> (item & 31)) & 1; };
    if (Rd32(nds, w + BagTempFlag))
    {
        for (u32 i = 0; i < 310; i++)
        {
            int it = Rd16(nds, w + BagTempList + i * 4);
            if (it) { b.ids.push_back(it); b.counts.push_back(Rd16(nds, w + BagTempList + i * 4 + 2)); }
        }
    }
    else if (b.pocket < 5)
    {
        u32 base = bag + PocketOffset[b.pocket];
        for (u32 i = 0; i < PocketSlots[b.pocket]; i++)
        {
            int it = Rd16(nds, base + i * 4);
            if (!it || inFreeSpace(it)) continue;
            b.ids.push_back(it);
            b.counts.push_back(Rd16(nds, base + i * 4 + 2));
        }
    }
    else
    {
        // Free Space: the bag's own list; counts from the pockets
        std::map<int, int> have;
        for (int pk = 0; pk < 5; pk++)
            for (u32 i = 0; i < PocketSlots[pk]; i++)
            {
                int it = Rd16(nds, bag + PocketOffset[pk] + i * 4);
                if (it) have[it] += Rd16(nds, bag + PocketOffset[pk] + i * 4 + 2);
            }
        u32 f = w + BagFree;
        for (u32 i = 0; i <= 0x27E; i++)
        {
            int it = Rd16(nds, f + 0xC + i * 8);
            if (!it || it > 0x27E || !Rd8(nds, f + 0x1404 + it) || Rd32(nds, f + 0x10 + i * 8) != 1) continue;
            b.ids.push_back(it);
            b.counts.push_back(have[it]);
        }
    }
    b.selItem = Rd32(nds, w + BagSelItem);
    b.qty = Rd32(nds, w + BagQty);
    b.money = Rd32(nds, bag + MoneyFromBag);
    if (b.step == BagMenu || b.step == BagConfirm)
    {
        u32 tm = Rd32(nds, w + BagTaskMenu);
        if (InRAM(tm))
        {
            int n = std::min<int>(Rd8(nds, tm + TaskMenuCount), 8);
            u32 ents = Rd32(nds, tm + TaskMenuEntries);
            b.menuCursor = Rd8(nds, tm);
            static const std::map<int, const char*> actions = {
                {0, "Use"}, {3, "Trash"}, {6, "Give"}, {8, "To Free Space"}, {10, "Cancel"}};
            for (int i = 0; i < n && InRAM(ents); i++)
            {
                QString s;
                u32 sb = Rd32(nds, ents + 12 * i);
                u16 cap = InRAM(sb) ? Rd16(nds, sb) : 0, len = InRAM(sb) ? Rd16(nds, sb + 2) : 0;
                if (cap > 0 && cap <= 0x100 && len > 0 && len <= cap)
                    for (u32 k = 0; k < len; k++)
                    {
                        u16 c = Rd16(nds, sb + 8 + 2 * k);
                        if (c == 0xFFFF) break;
                        if (c < 0x20 || c >= 0xE000) { s.clear(); break; }
                        s += GameData::Glyph(c);
                    }
                if (s.isEmpty() && b.step == BagMenu)
                {
                    auto a = actions.find((int)Rd32(nds, w + BagActions + 4 * i));
                    if (a != actions.end()) s = a->second;
                }
                if (s.isEmpty() && b.step == BagConfirm) s = i == 0 ? "Yes" : "No";
                // the game's menu labels are capitals: "TO FREE SPACE" -> "To Free Space"
                QString nice;
                bool start = true;
                for (QChar c : s) { nice += start ? c.toUpper() : c.toLower(); start = c == ' '; }
                b.menu.push_back(nice.isEmpty() ? QString("...") : nice);
            }
        }
    }
    lastBag = b;
    return true;
}

// Browsing: the D-pad moves the grid selection (4 columns) and the game's one-column list is
// walked there with Up / Down (the shorter way round: it wraps); L / R switch pockets (the
// game's Left / Right). Menus and the quantity get the buttons as they are; taps there are
// turned into Up / Down presses until the game's own cursor is on the row, then A.
void TextUI::bagInput(u32& mask)
{
    const Bag& b = state.bag;
    const u32 DPad = BtnUp | BtnDown | BtnLeft | BtnRight;
    if (!b.valid)
    {
        bagSel = -1; bagPocketSeen = -1; bagTargetPocket = -1; bagMenuTarget = -1; bagPendingA = false;
        return;
    }
    bool idle = presses.empty() && pressTimer == 0;
    if (idle && bagSettle > 0) { bagSettle--; idle = false; }
    if (b.step == BagMenu || b.step == BagConfirm)
    {
        if (bagMenuTarget >= (int)b.menu.size()) bagMenuTarget = -1;
        if (bagMenuTarget >= 0 && idle)
        {
            if (b.menuCursor != bagMenuTarget)
                presses.push_back(bagMenuTarget > b.menuCursor ? BtnDown : BtnUp);
            else { presses.push_back(BtnA); bagMenuTarget = -1; }
            bagSettle = 2;
        }
        return;
    }
    if (b.step != BagBrowse) return;

    int n = b.ids.size();
    if (b.pocket != bagPocketSeen) { bagPocketSeen = b.pocket; bagSel = b.cursor; bagPendingA = false; }
    if (bagSel < 0 || bagSel >= n) bagSel = std::max(0, std::min(b.cursor, n - 1));

    u32 held = ~mask & (DPad | BtnL | BtnR);
    u32 edge = held & ~bagHeld;
    if (held && held == bagHeld)
    {
        if (++bagHoldFrames >= 18 && (bagHoldFrames - 18) % 5 == 0) edge = held;
    }
    else bagHoldFrames = 0;
    bagHeld = held;
    int sel = bagSel;
    if (n > 0)
    {
        if (edge & BtnLeft && sel % bagCols > 0) sel--;
        if (edge & BtnRight && sel % bagCols < bagCols - 1 && sel + 1 < n) sel++;
        if (edge & BtnUp && sel - bagCols >= 0) sel -= bagCols;
        if (edge & BtnDown)
        {
            if (sel + bagCols < n) sel += bagCols;
            else if (sel / bagCols < (n - 1) / bagCols) sel = n - 1;
        }
    }
    if (sel != bagSel) { bagSel = sel; stateVersion++; }
    if (edge & BtnL) bagTargetPocket = (b.pocket + 5) % 6;
    if (edge & BtnR) bagTargetPocket = (b.pocket + 1) % 6;
    mask |= DPad | BtnL | BtnR;   // the game's list only gets our presses

    bool there = n == 0 || b.cursor == bagSel;
    if (bagTargetPocket == b.pocket) bagTargetPocket = -1;
    if ((!there || bagTargetPocket >= 0) && (~mask & BtnA))
    {
        if (!bagHeldA && n > 0) bagPendingA = true;
        mask |= BtnA;
    }
    bagHeldA = ~mask & BtnA;
    if (!idle) return;
    if (bagTargetPocket >= 0)
    {
        int right = (bagTargetPocket - b.pocket + 6) % 6;
        presses.push_back(right <= 3 ? BtnRight : BtnLeft);
        bagSettle = 4;
    }
    else if (!there)
    {
        int down = (bagSel - b.cursor + n) % n, up = (b.cursor - bagSel + n) % n;
        presses.push_back(down <= up ? BtnDown : BtnUp);
        bagSettle = 2;
    }
    else if (bagPendingA && n > 0) { presses.push_back(BtnA); bagPendingA = false; bagSettle = 2; }
}

// The bag as a grid: pocket tabs along the top, item cards (icon, how many; selling: the
// price) on the right, the item's details on the left (money too when selling), the game's
// message along the bottom with the item menu / Yes-No above it.
void TextUI::paintBag(QPainter& p, int winW, int winH, int)
{
    const Bag& b = state.bag;
    const qreal s = panelScale(winH), H = winH / s;
    // at most MaxCols cards across, the whole layout centred (a wide PC window)
    const qreal W = std::min<qreal>(winW / s, 92 + 10 + MaxCols * CardW + (MaxCols - 1) * 3 + 2), ox = (winW / s - W) / 2;
    const int unit = std::max(1, int(s + 0.5));
    auto R = [&](qreal x0, qreal y0, qreal x1, qreal y1) { return QRectF((ox + x0) * s, y0 * s, (x1 - x0) * s, (y1 - y0) * s); };
    struct RadiusGuard { qreal& r; RadiusGuard(qreal& r, qreal v) : r(r) { r = v; } ~RadiusGuard() { r = -1; } } radius(boxRadius, 7 * s);
    QFont big = pixelFont(unit), small = pixelFont(std::max(1, unit * 2 / 3));
    const QColor Card(238, 242, 250), CardEdge(204, 212, 226), Sel(214, 230, 255), Accent(40, 104, 224), Dim(120, 128, 146);
    auto text = [&](const QFont& f, const QString& str, const QRectF& r, int align, const QColor& c) {
        p.setFont(f);
        qreal shd = std::max(1.0, f.pixelSize() / 16.0);
        p.setPen(ShadowColor);
        p.drawText(r.translated(shd, shd), align, str);
        p.setPen(c);
        p.drawText(r, align, str);
    };
    auto card = [&](const QRectF& r, const QColor& fill, const QColor& edge, qreal width) {
        QPainterPath path;
        qreal rad = std::min(r.width(), r.height()) * 0.16;
        path.addRoundedRect(r, rad, rad);
        p.fillPath(path, fill);
        p.setPen(QPen(edge, width));
        p.drawPath(path);
    };
    auto sellPrice = [&](int item) { const std::optional<Item> f = itemOf(item); return f ? f->price / 2 : 0; };

    // a backdrop: the bag replaces the whole top screen
    p.fillRect(QRectF(0, 0, winW, winH), QColor(70, 104, 168));

    bool talking = b.step == BagMenu || b.step == BagQty || b.step == BagConfirm;
    const Message* talk = nullptr;
    for (const Message& m : state.messages) if (m.panel) talk = &m;
    qreal bottom = talking ? H - 60 : H - 2;

    // pocket tabs
    static const char* names[6] = {"Items", "Medicine", "TMs", "Berries", "Key Items", "Free Space"};
    QRectF bar = R(2, 2, W - 2, 20);
    paintBox(p, bar);
    qreal tabW = std::min(80.0, (W - 4 - 16) / 6.0), tabX = (W - tabW * 6) / 2;
    for (int i = 0; i < 6; i++)
    {
        QRectF r = R(tabX + i * tabW, 4, tabX + (i + 1) * tabW - 1, 18);
        bool on = i == b.pocket;
        if (on) card(r, Sel, Accent, std::max(2.0, s));
        text(small, names[i], r, Qt::AlignCenter, on ? Accent : TextColor);
        bagTabs.push_back({r, i});
    }
    text(small, "L", R(tabX - 8, 4, tabX, 18), Qt::AlignCenter, Dim);
    text(small, "R", R(tabX + 6 * tabW, 4, tabX + 6 * tabW + 8, 18), Qt::AlignCenter, Dim);

    // grid: as many columns and rows as fit
    const qreal top = 23, pad = 5, gap = 3, gridW = W - 2 - 90, panelH = bottom - top;
    QRectF panel = R(90, top, W - 2, bottom);
    paintBox(p, panel);
    int n = b.ids.size();
    int cols = std::max(1, std::min(MaxCols, int((gridW - 2 * pad + gap) / (CardW + gap))));
    bagCols = cols;
    int sel = b.step == BagBrowse ? bagSel : b.cursor;
    if (sel < 0 || sel >= n) sel = std::min(std::max(0, b.cursor), n - 1);
    if (n == 0) text(big, "No items", panel, Qt::AlignCenter, Dim);
    qreal cw = (gridW - 2 * pad - (cols - 1) * gap) / cols;
    int rowsShown = std::max(1, int((panelH - 2 * pad + gap) / (CardH + gap)));
    qreal ch = std::min<qreal>(CardH + 8, (panelH - 2 * pad - (rowsShown - 1) * gap) / rowsShown);
    int rowsAll = (n + cols - 1) / cols;
    if (b.pocket != lastBagPocket) { bagScroll.pos = 0; bagScroll.lastSel = -2; lastBagPocket = b.pocket; }
    scrollGrid(bagScroll, rowsAll, rowsShown, sel >= 0 ? sel / cols : -1);
    bagScroll.pitch = (ch + gap) * s;
    bagScroll.area = panel;
    const int first = int(std::floor(bagScroll.pos));
    const qreal frac = bagScroll.pos - first;
    bagTopRow = first;
    const QRectF inner = panel.adjusted(0, pad * s * 0.5, 0, -pad * s * 0.5);
    p.save();
    p.setClipRect(inner);
    for (int rr = 0; rr <= rowsShown; rr++)
        for (int c = 0; c < cols; c++)
        {
            int i = (first + rr) * cols + c;
            if (i >= n) break;
            qreal x = 90 + pad + c * (cw + gap), y = top + pad + (rr - frac) * (ch + gap);
            QRectF r = R(x, y, x + cw, y + ch);
            if (!r.intersects(inner)) continue;
            bool on = i == sel;
            card(r, on ? Sel : Card, on ? Accent : CardEdge, on ? std::max(2.0, 1.4 * s) : std::max(1.0, 0.6 * s));
            bagCells.push_back({r.intersected(inner), i});
            qreal lowH = 11;
            qreal iy = y + 2 + std::max(0.0, (ch - lowH - 2 - 32) / 2);
            paintIcon(p, b.ids[i], R(x + 2, iy, x + cw - 2, iy + 32));
            QString low = b.sell ? QString::fromUtf8("₽%1").arg(sellPrice(b.ids[i]))
                                 : QString::fromUtf8("×%1").arg(b.counts[i]);
            text(small, low, R(x + 1, y + ch - lowH - 1, x + cw - 1, y + ch - 1), Qt::AlignCenter, on ? Accent : TextColor);
            if (b.sell)
                text(small, QString::fromUtf8("×%1").arg(b.counts[i]), R(x + 2, y + 1, x + cw - 3, y + 10),
                     Qt::AlignRight | Qt::AlignTop, Dim);
        }
    auto arrow = [&](qreal cy, bool up) {
        qreal a = 3 * s, cx = panel.center().x();
        QPainterPath tp;
        tp.moveTo(cx - a, cy + (up ? a * 0.5 : -a * 0.5)); tp.lineTo(cx + a, cy + (up ? a * 0.5 : -a * 0.5));
        tp.lineTo(cx, cy + (up ? -a * 0.5 : a * 0.5)); tp.closeSubpath();
        p.fillPath(tp, QColor(232, 72, 56));
    };
    p.restore();
    if (bagScroll.pos > 0.01) arrow(panel.top() + 2.5 * s, true);
    if (bagScroll.pos < bagScroll.maxTop - 0.01) arrow(panel.bottom() - 2.5 * s, false);
    if (holdItem > 0)
    {
        int count = 0;
        for (int i = 0; i < n; i++) if (b.ids[i] == holdItem) count = b.counts[i];
        paintItemPopup(p, panel, holdItem, s, b.sell ? QString::fromUtf8("Sells for ₽%1  ·  ×%2").arg(sellPrice(holdItem)).arg(count)
                                                      : QString::fromUtf8("In Bag ×%1").arg(count));
    }

    // details (left); money on top when selling
    qreal detTop = top;
    if (b.sell)
    {
        QRectF money = R(2, top, 86, top + 24);
        paintBox(p, money);
        text(small, "Money", money.adjusted(5 * s, 1 * s, -5 * s, -money.height() / 2), Qt::AlignLeft | Qt::AlignVCenter, Dim);
        text(big, QString::fromUtf8("₽%1").arg(b.money), money.adjusted(5 * s, money.height() / 2 - 3 * s, -5 * s, -1 * s),
             Qt::AlignRight | Qt::AlignVCenter, TextColor);
        detTop = top + 27;
    }
    QRectF det = R(2, detTop, 86, bottom);
    paintBox(p, det);
    int item = talking && b.selItem > 0 ? b.selItem : (sel >= 0 && sel < n ? b.ids[sel] : 0);
    if (item > 0)
    {
        int count = 0;
        for (int i = 0; i < n; i++) if (b.ids[i] == item) count = b.counts[i];
        const std::optional<Item> found = itemOf(item);
        QString name = found ? found->name : QString::number(item);
        qreal room = bottom - detTop;   // short panel (selling + talking): a smaller icon
        qreal y = detTop + 3;
        qreal iconH = room < 90 ? 20 : room < 120 ? 28 : 38;
        paintIcon(p, item, R(20, y - 1, 68, y - 1 + iconH));
        y += iconH - 2;
        QFont nf = big;
        for (int u = unit; u > 1 && QFontMetricsF(nf).horizontalAdvance(name) > det.width() - 8 * s; u--) nf = pixelFont(u - 1);
        text(nf, name, R(4, y, 84, y + 13), Qt::AlignCenter, TextColor);
        y += 13;
        if (b.sell)
            text(small, QString::fromUtf8("Sells for ₽%1").arg(sellPrice(item)), R(6, y, 84, y + 10), Qt::AlignLeft | Qt::AlignVCenter, Accent);
        else
            text(small, "In Bag", R(6, y, 84, y + 10), Qt::AlignLeft | Qt::AlignVCenter, Dim);
        text(small, QString::fromUtf8("×%1").arg(count), R(6, y, 82, y + 10), Qt::AlignRight | Qt::AlignVCenter, Dim);
        y += 12;
        p.setPen(QPen(CardEdge, std::max(1.0, 0.5 * s)));
        p.drawLine(QPointF((ox + 8) * s, y * s), QPointF((ox + 80) * s, y * s));
        y += 3;
        if (b.step == BagQty || (b.step == BagConfirm && b.sell))
        {
            QRectF qr = R(8, y, 80, y + 16);
            card(qr, Sel, Accent, std::max(2.0, s));
            text(big, QString::fromUtf8("×%1").arg(b.qty), qr, Qt::AlignCenter, TextColor);
            if (b.step == BagQty)
            {
                qreal a = 2.6 * s, cy = qr.center().y();
                for (int k = 0; k < 2; k++)
                {
                    qreal cx = (ox + (k ? 74 : 14)) * s;
                    QPainterPath tp;
                    if (k == 0) { tp.moveTo(cx - a, cy + a * 0.5); tp.lineTo(cx + a, cy + a * 0.5); tp.lineTo(cx, cy - a * 0.7); }
                    else { tp.moveTo(cx - a, cy - a * 0.5); tp.lineTo(cx + a, cy - a * 0.5); tp.lineTo(cx, cy + a * 0.7); }
                    tp.closeSubpath();
                    p.fillPath(tp, Accent);
                }
            }
            y += 18;
            if (b.sell)
            {
                text(small, "You get", R(6, y, 84, y + 12), Qt::AlignLeft | Qt::AlignVCenter, Dim);
                text(big, QString::fromUtf8("₽%1").arg((long long)b.qty * sellPrice(item)), R(6, y, 82, y + 12),
                     Qt::AlignRight | Qt::AlignVCenter, TextColor);
            }
        }
        else if (found && !found->desc.isEmpty() && y < bottom - 12)
        {
            QRectF dr = R(6, y, 82, bottom - 3);
            QFont df = small;
            for (int u = std::max(1, unit * 2 / 3); u > 1; u--)
            {
                df = pixelFont(u);
                if (QFontMetricsF(df).boundingRect(dr, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, found->desc).height() <= dr.height()) break;
            }
            text(df, found->desc, dr, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, TextColor);
        }
    }

    // the game's message along the bottom; the item menu / Yes-No above it on the right
    if (talk) paintPanelMessage(p, R(2, H - 56, W - 2, H - 2), *talk, unit);
    if (!b.menu.empty())
    {
        int m = b.menu.size();
        qreal rowH = 13, w = 96;
        qreal y1 = bottom + 2, y0 = y1 - m * rowH - 6;
        QRectF box = R(W - 2 - w, y0, W - 2, y1);
        paintBox(p, box);
        QFont mf = big;
        for (int u = unit; u > 1; u--)
        {
            mf = pixelFont(u);
            qreal widest = 0;
            for (const QString& str : b.menu) widest = std::max(widest, QFontMetricsF(mf).horizontalAdvance(str));
            if (widest <= (w - 18) * s && QFontMetricsF(mf).height() <= rowH * s * 1.15) break;
        }
        for (int i = 0; i < m; i++)
        {
            QRectF r = R(W - 2 - w + 4, y0 + 3 + i * rowH, W - 6, y0 + 3 + (i + 1) * rowH);
            bool on = i == b.menuCursor;
            if (on) card(r.adjusted(0, s * 0.5, 0, -s * 0.5), Sel, Accent, std::max(2.0, s));
            text(mf, b.menu[i], r.adjusted(8 * s, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, on ? Accent : TextColor);
            bagMenuRows.push_back({r, i});
        }
    }
}

// --- new game: boy or girl, and the name ----------------------------------------------------

bool TextUI::readIntro(NDS* nds, Intro& in)
{
    in = Intro();
    // the data sits 0x18 or 0x1C after the heap name (both pass HeapBlockUsed): the right one
    // points at a command of the intro script (overlay 294, 0x21A1B20-0x21A4D40)
    // the intro runs commands in slots (+0x20, +0x24, ...; state 6 of 2026-11-19 22:11 had its
    // message command in the second): the current one is the slot that points into the script
    auto inScript = [](u32 c) { return c >= 0x021A1B20 && c < 0x021A4D40; };
    auto slotCmd = [&](u32 w) -> u32 {
        for (u32 k = 0; k < 8; k++) { u32 c = Rd32(nds, w + IntroCmd + 4 * k); if (inScript(c)) return c; }
        return 0;
    };
    // (the data sits 0x18 or 0x1C after the heap name: the real block's +0xC is the intro's 3D work)
    auto valid = [&](u32 w) {
        return HeapBlockUsed(nds, w, IntroCmdName) && slotCmd(w) != 0 && HeapBlockUsed(nds, Rd32(nds, w + 0xC), "intro_g3d.c");
    };
    if (!(introWork && valid(introWork)))
    {
        introWork = 0;
        for (u32 w : introCmds)
            if (valid(w)) { introWork = w; break; }
        if (!introWork) return false;
    }
    u32 cmd = slotCmd(introWork);
    lastIntroCmd = cmd;
    in.cmd = cmd;
    u32 g3dw = Rd32(nds, introWork + 0xC), animNow = InRAM(g3dw) ? Rd32(nds, g3dw + 0x1C) : 0;
    // the choice cut (the ROM's lead-in command is the cut's "go to section 6"): an uncut ROM keeps
    // the old path exactly
    const bool choiceCut = Rd32(nds, IntroLeadIn) != IntroLeadInOp;
    in.cut = introCut = choiceCut;
    if (cmd >= IntroLeadIn && cmd <= IntroConfirmCmd)
    {
        if (choiceCut) return false;   // (the go-to is passed for a frame: no boy / girl screen comes)
        in.who = 0; in.pre = cmd < IntroChooseCmd;
    }
    else if (cmd >= IntroAloneStart && cmd < IntroAloneEnd && (animNow == 3 || animNow == 4)) in.who = 1;
    else if (choiceCut && cmd >= IntroKnowName && cmd < IntroKnowNameEnd && animNow == 0) in.who = 1;   // (no animation)
    // from the name screen on (its fade-in, then the character shown and "..., right?"): the
    // game brings the professor back for a moment in between, which isn't drawn
    else if (cmd >= IntroPlayerNaming && cmd <= IntroPlayerConfirm) in.who = 1;
    else if (cmd >= IntroRivalNaming && cmd <= IntroRivalConfirm) in.who = 2;
    else if (cmd >= IntroRivalAsk && cmd <= IntroRivalAskEnd) in.who = 2;
    else if (cmd >= IntroPlayerNamed && cmd < IntroRivalAsk) in.who = 1;   // "So your name's ...!"
    // the professor's own talk: our dream (IntroDream.h, card ub0etf90; JuniperTalk); only with the
    // choice cut, so an uncut ROM keeps the game's screens
    else if (choiceCut && JuniperTalks(cmd)) in.who = 3;
    else return false;
    in.valid = true;
    // +0x44 is the choosing command's own scratch (later commands reuse it): once the choice is
    // made it's the player's sex, u8 +0x1D of the player status (intro work +4 -> pointer to it)
    // which one: the intro's 3D work (+0xC) records the animation it played: 1 / 2 = boy / girl
    // highlighted, 3 / 4 = boy / girl chosen. Otherwise (later steps) the choosing command's
    // scratch (+0x44), or the player status's sex (u8 +0x1D; intro +4 -> pointer to it).
    u32 g3d = Rd32(nds, introWork + 0xC), anim = InRAM(g3d) ? Rd32(nds, g3d + 0x1C) : 0;
    if (anim >= 1 && anim <= 4) in.sel = (anim == 2 || anim == 4) ? 1 : 0;
    else if (cmd == IntroChooseCmd) in.sel = Rd32(nds, introWork + IntroChoice) & 1;
    else
    {
        u32 pp = Rd32(nds, introWork + 4), status = InRAM(pp) ? Rd32(nds, pp) : 0;
        in.sel = InRAM(status) ? (Rd8(nds, status + 0x1D) & 1) : (lastGender == 1);
    }
    // the whole choosing command shows both (the switch animation runs in step 4, and the
    // choice changes a moment later: showing only the picked one then flashed the old one)
    in.choosing = in.who == 0 && cmd == IntroChooseCmd && Rd32(nds, cmd) == IntroChooseOp;
    in.input = in.choosing && (Rd32(nds, introWork + IntroCmd) != cmd || Rd32(nds, introWork + IntroStep) == 1);
    return true;
}

bool TextUI::readNaming(NDS* nds, Naming& nm)
{
    nm = Naming();
    // the graphics block's data sits 0x18 or 0x1C after its name: the right one is the one the
    // screen's work points at
    if (nameinWork && InRAM(Rd32(nds, nameinWork)) && HeapBlockUsed(nds, Rd32(nds, nameinWork), NameinGraphicName))
        ;   // still the same screen
    else nameinWork = 0;
    u32 g = nameinWork ? Rd32(nds, nameinWork) : 0;
    std::vector<u32> cands;
    if (g) cands.push_back(g);
    else for (u32 c : nameinGraphics) if (HeapBlockUsed(nds, c, NameinGraphicName)) cands.push_back(c);
    if (cands.empty()) return false;
    auto validFor = [&](u32 w, u32 gg) {
        if (!InRAM(w) || Rd32(nds, w) != gg) return false;
        u16 max = Rd16(nds, w + NameinMax), len = Rd16(nds, w + NameinLength);
        return max >= 1 && max <= 16 && len <= max && HeapBlockUsed(nds, w, "procsys.c");
    };
    if (!nameinWork)
        for (u32 gg : cands)
        {
            for (u32 a = 0x02200000; a < 0x023F0000 && !nameinWork; a += 4)
                if (Rd32(nds, a) == gg && validFor(a, gg)) nameinWork = a;
            if (nameinWork) { g = gg; break; }
        }
    if (!nameinWork) return false;
    auto valid = [&](u32 w) {
        if (!InRAM(w) || Rd32(nds, w) != g) return false;
        u16 max = Rd16(nds, w + NameinMax), len = Rd16(nds, w + NameinLength);
        return max >= 1 && max <= 16 && len <= max && HeapBlockUsed(nds, w, "procsys.c");
    };
    if (!valid(nameinWork))
    {
        nameinWork = 0;
        for (u32 a = 0x02200000; a < 0x023F0000; a += 4)
            if (Rd32(nds, a) == g && valid(a)) { nameinWork = a; break; }
        if (!nameinWork) return false;
    }
    u32 w = nameinWork;
    nm.valid = true;
    nm.max = Rd16(nds, w + NameinMax);
    int len = Rd16(nds, w + NameinLength);
    for (int i = 0; i < len && i < nm.max; i++)
    {
        u16 c = Rd16(nds, w + NameinName + 2 * i);
        if (c == 0xFFFF) break;
        nm.name += GameData::Glyph(c);   // (the game's own symbols as look-alikes: ♂ ♀ … ♥ ★ ...)
        nm.codes += QChar(c);
        nm.len++;
    }
    nm.page = Rd32(nds, w + NameinPage);
    nm.gender = lastGender;
    // whose name: the setup block ("namein_setup.c"; +0 mode: 0 the player, 1 a Pokemon's nickname
    // (+4 its species; the starter's, state 6 of 2026-11-20 run on), 3 the rival; +0x18 the most
    // characters, +0x20 the result STRBUF), else the intro's last command (it's unloaded meanwhile)
    nm.rival = (lastIntroCmd >= IntroRivalNaming && lastIntroCmd <= IntroRivalConfirm)
               || (lastIntroCmd >= IntroRivalAsk && lastIntroCmd <= IntroRivalAskEnd);
    for (u32 c : nameinSetups)
        if (HeapBlockUsed(nds, c, "namein_setup.c") && Rd32(nds, c + 0x18) == (u32)nm.max && ValidStrbuf(nds, Rd32(nds, c + 0x20)))
        {
            u32 mode = Rd32(nds, c);
            nm.rival = mode == 3;
            // (+4 is a u16: +6 can hold 0x0100, read with it the starter's species was 0x10001F2 and
            // its card said "name it?" with no picture; 2026-12-09)
            if (mode == 1) { nm.species = Rd16(nds, c + 4); nm.rival = false; }
            break;
        }
    return true;
}

// Typed characters (our keys', a PC keyboard's) -> taps on the game's own keyboard (NameKeyboard::tapGame)
void TextUI::namingInput(NDS* nds)
{
    const int page = nameinWork ? int(Rd32(nds, nameinWork + NameinPage)) : -1;
    std::lock_guard<std::mutex> lock(mutex);
    keyboard.tapGame(page, taps);
}

int TextUI::touchRequest(int& x, int& y)
{
    if (taps.empty())
    {
        if (overlayTouching) { overlayTouching = false; return 0; }
        return -1;
    }
    // each tap: held 4 frames, then released 4 (the game needs both edges)
    int r;
    if (tapTimer < 4) { x = taps.front().first; y = taps.front().second; overlayTouching = true; r = 1; }
    else { overlayTouching = false; r = 0; }
    if (++tapTimer >= 8) { taps.pop_front(); tapTimer = 0; }
    return r;
}

NameKeyboard::Info TextUI::namingKeyboard()
{
    std::lock_guard<std::mutex> lock(mutex);
    return keyboard.info();
}

void TextUI::restoreKeyRects(const NameKeyboard::Rects& keys)
{
    std::lock_guard<std::mutex> lock(mutex);
    keyboard.restoreRects(keys);
}

// (CaughtScreen.h) our keys where the caught screen wants them
void TextUI::paintNameKeys(QPainter& p, QRectF area)
{
    std::lock_guard<std::mutex> lock(mutex);
    keyboard.clearRects();
    namingDone = QRectF();
    if (area.isEmpty() || !state.naming.valid) return;
    keyboard.paint(p, area);
}

bool TextUI::namingUp()
{
    std::lock_guard<std::mutex> lock(mutex);
    return state.naming.valid;
}

TextUI::NamingShown TextUI::namingShownNoLock() const
{
    const Naming& nm = state.naming;
    if (!nm.valid) return {};
    return {true, namingQuestion(), nm.codes, nm.max, nm.species, nm.gender, nm.rival, keyboard.waits() || !taps.empty()};
}

TextUI::NamingShown TextUI::namingShown()
{
    std::lock_guard<std::mutex> lock(mutex);
    return namingShownNoLock();
}

bool TextUI::sceneFades()
{
    std::lock_guard<std::mutex> lock(mutex);
    return fading;
}

void TextUI::setNamingPainter(NamingPainter painter)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (bool(painter) != bool(namingPainter)) stateVersion++;
    namingPainter = std::move(painter);
}

bool TextUI::namingText(QString& name, int& len, int& max)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!state.naming.valid) return false;
    name = state.naming.name;
    len = state.naming.len;
    max = state.naming.max;
    return true;
}

void TextUI::namingFocusOK(bool pad)
{
    std::lock_guard<std::mutex> lock(mutex);
    keyboard.focusOK(pad);
}

void TextUI::namingPadTest(u32 buttons)
{
    std::lock_guard<std::mutex> lock(mutex);
    keyboard.padTest(buttons);
}

TextUI::IntroInfo TextUI::introInfo()
{
    std::lock_guard<std::mutex> lock(mutex);
    IntroInfo i;
    i.intro = state.intro.valid;
    i.choosing = state.intro.choosing;
    i.input = state.intro.input;
    i.sel = state.intro.sel;
    i.who = state.intro.who;
    i.cmd = lastIntroCmd;
    if (state.starter.valid) { i.choiceSet = state.starter.set; i.choiceSel = state.starter.sel; i.choiceStep = state.starter.step; i.choiceChosen = state.starter.chosen; i.choiceOpen = descOpen; i.choiceWaits = state.starter.waits; i.choiceNo = (state.starter.set ? state.starter.yesNo : starterYesNo) == 1; }
    if (rivalScene()) { i.rivalRect = rivalSprite; i.rivalScale = rivalScale; }
    i.dream = dreamScene();
    i.dreamTown = dream.hasTown();
    if (state.intro.valid && state.intro.who == 3)
    {
        i.juniperRect = juniperRect; i.juniperScale = juniperScale;
        i.pokemonRect = pokemonRect; i.pokemonScale = pokemonScale;
    }
    // the player alone (intro who 1: Nate or Rosa by themselves, paintIntro's `alone`)
    if (state.intro.valid && state.intro.who == 1) { i.playerRect = playerRect; i.playerScale = playerScale; }
    i.genderK[0] = genderK[0]; i.genderK[1] = genderK[1];
    i.genderLog.assign(genderLog.begin(), genderLog.end());
    i.area = safeRect.isEmpty() ? QRectF(0, 0, paintW, paintH) : safeRect;
    if (!messageRects.empty()) i.message = messageRects.front();
    i.keyboard = keyboard.bounds();
    i.buttons = introButtons;
    i.naming = state.naming.valid;
    i.rival = state.naming.rival;
    i.species = state.naming.species;
    i.name = state.naming.name;
    i.done = namingDone;
    return i;
}

bool TextUI::typing() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return state.naming.valid;
}

bool TextUI::typeKey(const QString& text, int qtKey)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!state.naming.valid) return false;
    return keyboard.typeKey(text, qtKey);
}
