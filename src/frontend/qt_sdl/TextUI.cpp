/*
    Duotone text overlay for melonDS (GPL-3.0, same as melonDS).
    See TextUI.h.
*/

#include <algorithm>
#include "Platform.h"
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string_view>
#include <QJsonArray>
#include "GameData.h"

#include <QDir>
#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QAbstractTextDocumentLayout>
#include <QRegularExpression>
#include <QTextDocument>

#include "TextUI.h"
#include "PanelStyle.h"
#include "IronFx.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"
#include "MenuScreens.h"

using namespace melonDS;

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
const int LinePx = 16;   // a text line in the game's window (DS pixels)
// GFL BMPWIN: u16 magic, u8 frame (BG 0-3 main engine, 4-7 sub engine), x, y, w, h in tiles.
// A freed window loses the magic.
const u16 BmpWinMagic = 0x7FB2;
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
// The data doesn't always start the same distance after the name (alignment): 0x1C for the
// choice lists, 0x18 for the Poke Mart's Buy / Sell menu (state 2 of 2026-11-18), so both
// are tried. The block is in use while its header (name - 0x14) reads 0x5544.
const u32 HeapNameToData[2] = {0x1C, 0x18}, HeapNameFromHeader = 0x14;
const u16 HeapUsed = 0x5544;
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
const u32 IntroLeadIn = 0x21A4464;
// after the choice the intro jumps (command 1) to a stretch where the chosen character stands alone
// while the professor talks ("I'd like to know your name.", state 1 of 2026-11-19 23:15)
const u32 IntroAloneStart = 0x21A3FB4, IntroAloneEnd = 0x21A420C;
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
// name screen: heap block "namein_graphic.c"; the screen's work is a "procsys.c" block whose +0
// points at it: +0x74 the name (u16 per character, 0xFFFF ends it), +0x92 u16 length, +0x96 u16
// most characters, +0x1CC keyboard page (0 UPPER, 1 lower, 2 Others, 3 qwerty).
// Bottom-screen keyboard: 13 x 5 keys at (24 + 16 col, 41 + 24 row), 15 x 22; buttons at y 160-180:
// UPPER 24-46, lower 48-70, Others 72-94, qwerty 96-118, DELETE 120-174, OK 176-230.
const char NameinGraphicName[] = "namein_graphic.c";
const u32 NameinName = 0x74, NameinLength = 0x92, NameinMax = 0x96, NameinPage = 0x1CC;
const int NameinSettleFrames = 30;   // namingInput: frames a new name screen is up before taps
const std::pair<int, int> TapDelete{147, 170}, TapOK{203, 170};
const std::pair<int, int> TapPage[3] = {{35, 170}, {59, 170}, {83, 170}};   // UPPER, lower, Others
// The game's keyboard, every cell of its UPPER / lower / Others pages (13 x 5), as the game
// writes it into the name (u16 game codes). Found 2026-11-28 by tapping each cell from a new
// game's name screen and reading the name back. A blank cell types a space (every blank cell
// does; the game allows spaces in names). The qwerty page has the same letters in another
// arrangement (with Shift and Space keys) and isn't used.
const char16_t* const GameKeys[3][5] = {
    {u"ABCDEFGHIJ ,.", u"KLMNOPQRST '-", u"UVWXYZ     ⑭⑮", u"             ", u"0123456789   "},
    {u"abcdefghij ,.", u"klmnopqrst '-", u"uvwxyz     ⑭⑮", u"             ", u"0123456789   "},
    {u",.:;!?   ⑭⑮  ", u"“”‘'()       ", u"⑬･~#%+-*/=   ",
     u"⑴⑵⑶⑷⑸⑯⑱⑲⑰⑳⑹  ",
     u"⑺⑻⑼⑽⑾⑿⒀⒁⒄⒂⒃  "}};
// How a game code is shown: the game's own symbols (its font draws them; ours has none) as
// Unicode look-alikes, picked from the Others page's pictures. Anything else is itself.
const std::pair<char16_t, const char16_t*> NameGlyphs[] = {
    {0x2486, u"PK"}, {0x2487, u"MN"}, {0x246D, u"♂"}, {0x246E, u"♀"}, {0x246C, u"…"}, {0xFF65, u"·"},
    {0x2474, u"◎"}, {0x2475, u"○"}, {0x2476, u"□"}, {0x2477, u"△"}, {0x2478, u"◇"},
    {0x246F, u"♠"}, {0x2471, u"♥"}, {0x2472, u"♦"}, {0x2470, u"♣"}, {0x2473, u"★"},
    {0x2479, u"♪"}, {0x247A, u"☀"}, {0x247B, u"☁"}, {0x247C, u"☂"}, {0x247D, u"☃"},
    {0x247E, u"☺"}, {0x247F, u"☻"}, {0x2480, u"⊙"}, {0x2481, u"☹"}, {0x2484, u"Zz"},
    {0x2482, u"⤴"}, {0x2483, u"⤵"}};
QString NameGlyph(char16_t c)
{
    for (const auto& g : NameGlyphs)
        if (g.first == c)
        {
            // + VS15: drawn as a text symbol, not a colour emoji (macOS / Android would)
            QString s = QString::fromUtf16(g.second);
            return s.size() == 1 && s[0].unicode() >= 0x2190 ? s + QChar(0xFE0E) : s;
        }
    return QString(QChar(c));
}
// a typed character (a PC / phone keyboard's, or our keys' look-alike) -> the game's code
char16_t GameCode(char32_t c)
{
    for (const auto& g : NameGlyphs)
        if (QString::fromUtf16(g.second) == QString::fromUcs4(&c, 1)) return g.first;
    if (c == 0x2019) return '\'';   // a phone's curly apostrophe
    return c < 0x10000 ? char16_t(c) : 0;
}
// The cell that types `code`, on page `prefer` if it has one (no page switch), else the first
// page that does
bool GameKeyFor(char16_t code, int prefer, int& page, int& row, int& col)
{
    for (int k = -1; k < 3; k++)
    {
        int pg = k < 0 ? prefer : k;
        if (pg < 0 || pg > 2) continue;
        for (int r = 0; r < 5; r++)
            for (int c = 0; GameKeys[pg][r][c]; c++)
                if (GameKeys[pg][r][c] == code) { page = pg; row = r; col = c; return true; }
    }
    return false;
}
// Our keys (11 units across): letters in QWERTY order like a phone's, the symbols page with the
// game's punctuation and pictures; the bottom row is added by kbLayout
const char16_t* const KbLetterRows[4] = {u"1234567890-", u"qwertyuiop'", u"asdfghjkl,.", u"zxcvbnm⑭⑮"};
// The game's 22 pictures in one list: the full symbols page shows them 11 + 11, the compact
// pictures page 8 / 7 / 7 (both slices of this one string)
constexpr std::u16string_view KbPictures = u"⑴⑵⑶⑷⑸⑯⑱⑲⑰⑳⑹⑺⑻⑼⑽⑾⑿⒀⒁⒄⒂⒃";
constexpr std::u16string_view KbSymbolRows[4] = {u",.:;!?“”‘'⑬", u"()~#%+-*/=･",
                                                 KbPictures.substr(0, 11), KbPictures.substr(11)};
constexpr int KbShift = -4;
constexpr qreal KbUnits = 11, KbCompactUnits = 10;
// the compact keys (TextUI::NameKeys::Compact, the caught screen on a phone; Playwright's mock-up
// build/mockups/caught/PhoneName, 2026-12-08): ten across, three rows, then four function keys.
// One entry per page (kbPage): its rows, each key's width (units; the rows centred) and the
// bottom row's first two keys: `left` -1 = Shift, 0 = back to the letters; `second` = the page
// it opens. 0 / 1 the letters in ABC order with . - ' ! (capitals on page 0); 2 the digits, the
// game's punctuation, ♂ ♀ (⑭⑮); 3 the pictures (card jxia79ro, opened from page 2).
struct KbCompactPage { std::u16string_view rows[3]; qreal unit; int left, second; };
constexpr std::u16string_view KbCompactLetters[3] = {u"abcdefghij", u"klmnopqrst", u"uvwxyz.-'!"};
constexpr KbCompactPage KbCompactPages[4] = {
    {{KbCompactLetters[0], KbCompactLetters[1], KbCompactLetters[2]}, 1, -1, 2},
    {{KbCompactLetters[0], KbCompactLetters[1], KbCompactLetters[2]}, 1, -1, 2},
    {{u"1234567890", u",:;?“”‘()~", u"#%+*/=･⑬⑭⑮"}, 1, 0, 3},
    {{KbPictures.substr(0, 8), KbPictures.substr(8, 7), KbPictures.substr(15)}, 1.25, 0, 2}};
// pages 0 / 1 are the letters (the symbols' and pictures' pages go back to them)
constexpr bool KbLettersPage(int page) { return page < 2; }
// the phone's own keyboard key: on Android, and on a PC with IRON_PHONE_LAYOUT (pictures)
bool PhoneKeys()
{
#ifdef __ANDROID__
    return true;
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone;
#endif
}

const u32 BtnB = 1 << 1;
const u32 BtnA = 1 << 0, BtnRight = 1 << 4, BtnLeft = 1 << 5, BtnUp = 1 << 6, BtnDown = 1 << 7,
          BtnR = 1 << 8, BtnL = 1 << 9;

bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }
u32 Rd32(NDS* nds, u32 a) { u32 v; memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 4); return v; }
u16 Rd16(NDS* nds, u32 a) { u16 v; memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 2); return v; }
u8  Rd8 (NDS* nds, u32 a) { return nds->MainRAM[a & nds->MainRAMMask]; }

// `data` belongs to a heap block named `name` that is in use (see HeapNameToData).
bool HeapBlockUsed(NDS* nds, u32 data, const char* name)
{
    if (!InRAM(data)) return false;
    for (u32 d : HeapNameToData)
    {
        u32 at = data - d;
        if (memcmp(&nds->MainRAM[at & nds->MainRAMMask], name, strlen(name)) == 0)
            return Rd16(nds, at - HeapNameFromHeader) == HeapUsed;
    }
    return false;
}

bool ValidStrbuf(NDS* nds, u32 sb)
{
    if (!InRAM(sb) || (sb & 3) || Rd32(nds, sb + 4) != StrbufMagic) return false;
    u16 cap = Rd16(nds, sb), len = Rd16(nds, sb + 2);
    return cap > 0 && cap <= 0x1000 && len <= cap;
}

// Plain text of a STRBUF (menu items): control codes dropped.
QString PlainText(NDS* nds, u32 sb)
{
    QString s;
    u16 len = Rd16(nds, sb + 2);
    for (u32 i = 0; i < len; i++)
    {
        u16 c = Rd16(nds, sb + 8 + 2 * i);
        if (c == 0xFFFF) break;
        if (c == 0xFFFE) { s += ' '; continue; }
        if (c == 0xF000) { if (i + 2 >= len) break; i += 2 + Rd16(nds, sb + 8 + 2 * (i + 2)); continue; }
        if (c < 0x20) continue;
        if (c >= 0xE000 && c < 0xF900) continue;
        s += NameGlyph(c);   // (the game's own symbols as look-alikes: ♂ ♀ ♥ ★ ..., a name may hold them)
    }
    return s;
}
}

void TextUI::setFontDir(const std::string& dir)
{
    std::lock_guard<std::mutex> lock(mutex);
    fontDir = dir;
}

// The pixel font (Pixelbasel) is drawn on a 16-pixel em (64 units per pixel), the size of the
// game's own text. Scaled by a whole number of window pixels per font pixel, without
// antialiasing, it stays crisp.
const int FontEm = 16;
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
    return b.frm < 8 && b.w > 0 && b.h > 0 && b.x + b.w <= 32 && b.y + b.h <= 24;
}

// The window is on the top screen, its BG layer is on, and its tiles are in the tile map
// (the game clears them when it closes the window).
bool TextUI::windowOpen(NDS* nds, const Box& b) const
{
    bool aOnTop = nds->PowerControl9 & (1 << 15);
    bool engA = b.frm < 4;
    if (engA != aOnTop) return false;
    GPU2D::Unit& u = engA ? nds->GPU.GPU2D_A : nds->GPU.GPU2D_B;
    int bg = b.frm & 3;
    if (!(u.DispCnt & (0x100 << bg))) return false;
    u16 cnt = u.BGCnt[bg];
    u32 sb = ((cnt >> 8) & 31) * 0x800 + (engA ? ((u.DispCnt >> 27) & 7) * 0x10000 : 0);
    int wide = (cnt >> 14) & 1;   // 512 pixels wide: two 32x32 maps side by side
    for (int ty = b.y; ty < b.y + b.h; ty++)
        for (int tx = b.x; tx < b.x + b.w; tx++)
        {
            u32 blk = (tx / 32) + (ty / 32) * (wide ? 2 : 1);
            u32 a = sb + blk * 0x800 + ((ty % 32) * 32 + (tx % 32)) * 2;
            u16 e = engA ? nds->GPU.ReadVRAM_ABG<u16>(a) : nds->GPU.ReadVRAM_BBG<u16>(a);
            if (e & 0x3FF) return true;
        }
    return false;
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
        if (c >= 0xE000 && c < 0xF900) continue;
        Line& line = pages.back().back();
        if (line.empty() || line.back().color != color) line.push_back({QString(), color});
        line.back().text += NameGlyph(c);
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

// painting thread, mutex held: a new set of ROM pictures replaces the cached ones
void TextUI::syncRomPictures()
{
    if (romPicsUsed == romPicsVer) return;
    romPicsUsed = romPicsVer;
    for (int i = 0; i < 3; i++) { portraits[i] = romPortrait[i]; trainerAnim[i] = romTrainer[i]; }
    for (int set = 0; set < 2; set++) for (int k = 0; k < 3; k++) monMore[set][k] = romMore[set][k];
    for (int g = 0; g < 2; g++) introArt[g] = romIntroArt[g];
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
            {
                // a new name screen (not a frame or two missed): capitals first, no controller
                // highlight, the full keys (the caught screen asks for its compact ones), and
                // no taps for a moment (namingInput: it is found while still fading in)
                kbPage = kbLetters = 0;
                kbSel = 0;
                kbPad = kbPhone = kbCompact = false;
                kbTouch.on = false;
                nameinSettle = 0;
            }
            kbClosed = 0;
        }
        // the name screen: the overlay draws the top screen; typed keys become taps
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
        readStarter(nds, s.starter);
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
            Box inBag = s.shop.qtyBox[0];
            inBag.w = std::min(inBag.w, s.shopList.box.x - 1 - inBag.x);
            if (s.shop.qtyItem > 0 && inBag.w > 0 && windowOpen(nds, inBag))
            {
                s.shop.qtyOpen = true;
                for (const Box& q : s.shop.qtyBox)
                    if (q.w) s.shop.clipRow = std::min(s.shop.clipRow, q.y - 1);   // above its frame
            }
            bool msgOpen = false;
            if (s.shop.hasMsg)
            {
                Box probe = s.shop.msg.box;
                if (s.shop.descBox.w) probe.w = std::min(probe.w, s.shop.descBox.x - 1 - probe.x);
                msgOpen = probe.w > 0 && windowOpen(nds, probe);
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
    else { lastText.clear(); partnerPhase = 0; }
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
    if (enabled && !s.intro.valid && !s.starter.valid)   // the field popups (FieldPopups.h): items got, the heal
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
    bool cardHides = false;
    for (const Message& m : s.messages) cardHides |= m.cardHidden;
    nds->GPU.GPU3D.IronDropTail = shopTalkHide || cardHides;   // the tail is a 3D polygon (GPU3D::IronIsTail)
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
    namingPad(mask);
    if (state.menu.valid && fieldPopups.on() && fieldPopups.horizontalYesNo() && FieldPopups::IsYesNo(QStringList(state.menu.items.begin(), state.menu.items.end())))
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
    if (presses.empty()) return;
    // each press: held 3 frames, then released 3 frames (the game reacts to the press edge)
    if (pressTimer < 3) mask &= ~presses.front();
    if (++pressTimer >= 6) { presses.pop_front(); pressTimer = 0; }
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
    return QJsonObject{{"valid", state.menu.valid}, {"box", QJsonArray{b.frm, b.x, b.y, b.w, b.h}}, {"prearmed", preArmedNow}};
}

bool TextUI::choiceUp()
{
    std::lock_guard<std::mutex> lock(mutex);
    return state.menu.valid || state.shopList.valid || state.bag.valid;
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
    if (starterNextMs && std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() >= starterNextMs)
        ++stateVersion;   // a starter's / gift's idle loop shows its next frame
    if (genderAnimating || starterAnimating || fading || rivalScene()) ++stateVersion;   // (Hugh's moving backdrop)
    if (fieldPopups.animating()) ++popupTick;   // the popups' rays / fades / balls: their own tick
    if (spriteUntilMs && std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() < spriteUntilMs)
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
    if (fieldPopups.on() && !state.starter.valid && !state.intro.valid)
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
    return state.starter.valid || (state.intro.valid && (state.intro.who == 0 || state.intro.who == 2)) || state.naming.valid;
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
        for (const auto& k : kbRects)
            if (k.first.contains(x, y)) { kbTouch.on = true; kbTouch.code = k.second; stateVersion++; return true; }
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
        for (const auto& c : namingRects)
            if (c.first.contains(x, y)) { typed.push_back(c.second == 0 ? -1 : -2); return true; }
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
                        if (c.second == st.sel) choose(c.second);   // tap the picked one again to choose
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
            if ((int)state.menu.items.size() > state.menu.rows && state.menu.rows > 0)
            {
                // a list longer than its window: a drag scrolls it, a tap (on release) picks
                menuPress = MenuPress();
                menuPress.on = true;
                menuPress.index = state.menu.top + i;
                menuPress.start = QPointF(x, y);
                menuPress.startTop = state.menu.top;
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
        int top = menuPress.startTop - (int)std::lround(dy / menuPress.pitch);   // finger up = later rows
        int walk = menuCursorFor(top);
        if (walk >= 0) menuWalk = walk;
        return;
    }
    if (kbTouch.on)
    {
        int code = INT_MIN;   // (off every key: nothing is typed when lifted there)
        for (const auto& k : kbRects) if (k.first.contains(x, y)) { code = k.second; break; }
        if (code != kbTouch.code) { kbTouch.code = code; stateVersion++; }
        return;
    }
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
    if (kbTouch.on)
    {
        kbTouch.on = false;
        stateVersion++;
        if (x < 0 || y < 0) return;   // the touch was lost
        for (const auto& k : kbRects) if (k.first.contains(x, y)) { kbPressCode(k.second); break; }
        return;
    }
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
    if (state.naming.valid)
        for (const auto& c : namingRects) if (c.first.contains(x, y)) return true;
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

namespace
{
// the drop shadow is faint: at full strength it smears the pixel font
const QColor TextColor(64, 64, 72), ShadowColor(120, 128, 150, 55), HighlightColor(40, 104, 224);
}

// an item's facts and words from the game data reader (GameData.h: battle_data.tsv I lines)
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

QRectF TextUI::frameRect(const Box& b, int winW, int winH) const
{
    qreal sx = winW / 256.0, sy = winH / 192.0;
    qreal x0 = std::max(0, (b.x - 1) * 8), y0 = std::max(0, (b.y - 1) * 8);
    qreal x1 = std::min(256, (b.x + b.w + 1) * 8), y1 = std::min(192, (b.y + b.h + 1) * 8);
    return QRectF(x0 * sx, y0 * sy, (x1 - x0) * sx, (y1 - y0) * sy).adjusted(2 * sx, 2 * sy, -2 * sx, -2 * sy);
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

void TextUI::paintBox(QPainter& p, const QRectF& r, int style) const
{
    qreal rad = std::min(r.height(), r.width()) * 0.12;
    // outline widths follow the box height; shop / bag panels (boxRadius set) use fixed ones
    qreal h = r.height();
    if (boxRadius >= 0) { rad = std::min(rad, boxRadius); h = std::min(h, boxRadius * 7); }
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    if (style == Speech)
    {
        // all white, like the game's speech tail that points at the speaker, so the two join
        p.fillPath(path, QColor(252, 252, 252));
        p.setPen(QPen(Qt::white, std::max(2.0, h * 0.03)));
        p.drawPath(path);
        return;
    }
    if (style == Sign)
    {
        // the game's sign: light blue with a dark blue frame and a pale inner line
        p.fillPath(path, QColor(184, 222, 248));
        p.setPen(QPen(QColor(40, 72, 144), std::max(2.0, h * 0.035)));
        p.drawPath(path);
        QPainterPath inner;
        qreal in = std::max(3.0, r.height() * 0.04);
        inner.addRoundedRect(r.adjusted(in, in, -in, -in), rad * 0.8, rad * 0.8);
        p.setPen(QPen(QColor(236, 246, 255), std::max(1.0, h * 0.014)));
        p.drawPath(inner);
        return;
    }
    p.fillPath(path, QColor(250, 250, 252, 245));
    p.setPen(QPen(QColor(96, 112, 136), std::max(2.0, h * 0.03)));
    p.drawPath(path);
    QPainterPath inner;
    qreal in = std::max(3.0, h * 0.035);
    inner.addRoundedRect(r.adjusted(in, in, -in, -in), rad * 0.8, rad * 0.8);
    p.setPen(QPen(QColor(200, 208, 220), std::max(1.0, h * 0.012)));
    p.drawPath(inner);
}

void TextUI::paintLine(QPainter& p, const Line& line, QPointF pos) const
{
    // the game's drop shadow: one font pixel right and down
    qreal sh = std::max(1.0, p.font().pixelSize() / qreal(FontEm));
    QFontMetricsF fm(p.font());
    for (const Run& r : line)
    {
        p.setPen(ShadowColor);
        p.drawText(pos + QPointF(sh, sh), r.text);
        p.setPen(r.color ? HighlightColor : TextColor);
        p.drawText(pos, r.text);
        pos.rx() += fm.horizontalAdvance(r.text);
    }
}

void TextUI::paint(QPainter& p, int winW, int winH)
{
    paint(p, winW, winH, QRectF(0, 0, winW, winH));
}

// The new-game screens (boy / girl, a character alone, the name card, Hugh) change with a
// dip through black like the game's own scene changes: the old one fades out (FadeOutMs),
// the new one fades in (FadeInMs). Into and out of the game's own screens they cross-fade.
namespace { const int FadeOutMs = 200, FadeInMs = 260; }
namespace
{
// A species' name from the reader's tables, `fallback` when they don't have it.
QString SpeciesOr(int species, const QString& fallback)
{
    const QString n = GameData::SpeciesName(species);
    return n.isEmpty() ? fallback : n;
}
}

QString TextUI::sceneKey(const State& s)
{
    if (s.starter.valid) return QString("S");
    if (s.naming.valid) return s.naming.species ? QString("NP") : QString("N%1").arg(s.naming.rival ? 2 : 1);
    if (s.intro.valid) return s.intro.who == 0 ? QString("I0") : QString("I%1-%2").arg(s.intro.who).arg(s.intro.who == 1 ? s.intro.sel : 0);
    return QString();
}

void TextUI::paint(QPainter& p, int winW, int winH, const QRectF& safe)
{
    std::lock_guard<std::mutex> lock(mutex);
    const QString key = sceneKey(state);
    const auto now = std::chrono::steady_clock::now();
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
    if (!fading) { paintScene(p, winW, winH, safe); return; }

    const int ms = (int)std::chrono::duration_cast<std::chrono::milliseconds>(now - fadeStart).count();
    const bool fromGame = fadeOldKey.isEmpty(), toGame = key.isEmpty();
    const int outMs = fromGame ? 0 : toGame ? FadeOutMs + FadeInMs / 2 : FadeOutMs;
    p.save();
    if (ms < outMs)
    {
        // the old scene: to black, or (back to the game) see-through
        qreal t = qreal(ms) / outMs;
        if (toGame) paintScene(p, winW, winH, safe);   // the game's text windows under it (the game's own are cut out)
        State cur = state;
        state = fadeOld;
        if (toGame) p.setOpacity(1 - t * t);
        paintScene(p, winW, winH, safe);
        state = cur;
        p.setOpacity(1);
        if (!toGame) p.fillRect(QRectF(0, 0, winW, winH), QColor(0, 0, 0, int(255 * t)));
    }
    else if (!toGame && ms < outMs + FadeInMs)
    {
        // the new scene: from black, or (from the game) from see-through
        qreal t = qreal(ms - outMs) / FadeInMs;
        if (fromGame) p.setOpacity(t);
        paintScene(p, winW, winH, safe);
        p.setOpacity(1);
        if (!fromGame) p.fillRect(QRectF(0, 0, winW, winH), QColor(0, 0, 0, int(255 * (1 - t) * (1 - t))));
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
        if (state.naming.valid && state.naming.rival)
        {
            const long long nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            paintRivalBackdrop(p, winW, winH, nowMs);   // Hugh's red, behind his name card
            fullBackdrop = true;
        }
        else if (state.naming.valid)
        {
            QLinearGradient bg(0, 0, 0, winH);
            bg.setColorAt(0, QColor(40, 84, 150));
            bg.setColorAt(0.4, QColor(22, 28, 44));
            bg.setColorAt(1, QColor(14, 16, 24));
            p.fillRect(QRectF(0, 0, winW, winH), bg);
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
        for (auto& c : namingRects) c.first.translate(safeOff);
        for (auto& c : kbRects) c.first.translate(safeOff);
        for (auto& c : introButtons) c.first.translate(safeOff);
        fieldPopups.shiftRects(safeOff);
    }
}

// Lines wider than maxW broken at spaces (colours kept; a word wider than maxW stays whole).
std::vector<TextUI::Line> TextUI::WrapLines(const std::vector<Line>& in, const QFontMetricsF& fm, qreal maxW)
{
    std::vector<Line> out;
    for (const Line& l : in)
    {
        qreal lw = 0;
        for (const Run& r : l) lw += fm.horizontalAdvance(r.text);
        if (lw <= maxW || maxW <= 0) { out.push_back(l); continue; }
        // words with the spaces after them, each with its run's colour
        std::vector<Run> words;
        for (const Run& r : l)
        {
            int i = 0;
            while (i < r.text.size())
            {
                int j = i;
                while (j < r.text.size() && r.text[j] != ' ') j++;
                while (j < r.text.size() && r.text[j] == ' ') j++;
                words.push_back({r.text.mid(i, j - i), r.color});
                i = j;
            }
        }
        Line cur;
        qreal cw = 0;
        auto add = [&](const Run& w) {
            if (!cur.empty() && cur.back().color == w.color) cur.back().text += w.text;
            else cur.push_back(w);
            cw += fm.horizontalAdvance(w.text);
        };
        for (const Run& w : words)
        {
            // (a word starting a run in the middle of a word, e.g. a coloured name before "'s", joins it)
            const bool joins = !cur.empty() && !cur.back().text.endsWith(' ');
            const qreal ww = fm.horizontalAdvance(QString(w.text).remove(QRegularExpression(" +$")));
            if (!cur.empty() && !joins && cw + ww > maxW)
            {
                while (!cur.empty() && cur.back().text.endsWith(' ')) { cur.back().text.chop(1); if (cur.back().text.isEmpty()) cur.pop_back(); }
                out.push_back(cur);
                cur.clear();
                cw = 0;
            }
            add(w);
        }
        while (!cur.empty() && cur.back().text.endsWith(' ')) { cur.back().text.chop(1); if (cur.back().text.isEmpty()) cur.pop_back(); }
        if (!cur.empty()) out.push_back(cur);
    }
    return out;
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
    QFontMetricsF fm(font);

    gridRects.clear();
    bagCells.clear(); bagTabs.clear(); bagMenuRows.clear();
    namingRects.clear();
    kbRects.clear();
    introButtons.clear();
    if (!introDone) introRects.clear();
    if (state.naming.valid) { paintNaming(p, winW, winH); p.restore(); return; }
    if (state.intro.valid && !introDone) paintIntro(p, winW, winH);
    if (!(state.intro.valid && state.intro.who == 0)) { genderLastMs = 0; genderAnimating = false; }   // next time it opens without a fade
    if (state.bag.valid) paintBag(p, winW, winH, unit);
    if (state.shop.valid && state.shopList.valid) paintShop(p, winW, winH, unit);
    p.setFont(font);

    std::vector<PaintedMessage> paintedNow;
    for (const Message& m0 : state.messages)
    {
        if (m0.panel) continue;   // drawn by the shop / bag panel
        if (m0.cardHidden) continue;   // the field popups' item card stands in for it (FieldPopups::frame)
        // a line wider than the window can hold is wrapped at its spaces (2026-12-03, the lead on the
        // phone: the professor's lines ran past the box in the start's narrower text area, where the
        // pixel font's whole-pixel size is a little larger than the area's DS pixel); the box grows
        // taller for the extra lines, the text stays one size
        Message m = m0;
        m.lines = WrapLines(m0.lines, fm, winW - 2 * 4 * sx - 10 * sx);
        const QRectF gameRect = frameRect(m.box, winW, winH);
        QRectF r = frameRect(m.box, winW, winH);
        if (m.style == Speech && !shopTalkNow)   // (a shop's talk: no tail to reach, the game's is hidden)
        {
            // taller on the speaker's side, so it overlaps the end of the game's speech tail
            const qreal reach = 7;   // DS pixels
            if (m.box.y >= 12) r.setTop(std::max(0.0, r.top() - reach * sy));
            else r.setBottom(std::min<qreal>(winH, r.bottom() + reach * sy));
        }
        // the text is always the same size (user, 2026-11-26: shrinking it to fit looked odd); the
        // box changes shape instead: wider for a long line (both sides, inside the window), taller
        // for more lines (away from the screen edge it sits on: a box at the bottom grows up into
        // the speaker's side, overlapping more of the game's speech tail, so the two stay joined)
        const qreal lineH = LinePx * sy;
        // mid-scroll the first line is the one going out: the box keeps its size meanwhile
        const size_t rows = m.lines.size() - (m.scrollPx > 0 ? 1 : 0);
        qreal x = (m.box.x * 8 + 4) * sx;
        {
            qreal textW = 0;
            for (const Line& l : m.lines) { qreal lw = 0; for (const Run& run : l) lw += fm.horizontalAdvance(run.text); textW = std::max(textW, lw); }
            const qreal pad = 6 * sx, margin = 4 * sx;
            const qreal needW = (x - r.left()) + textW + pad;
            if (needW > r.width())
            {
                const qreal grow = std::min(needW, winW - 2 * margin) - r.width();
                r.adjust(-grow / 2, 0, grow / 2, 0);
                if (r.left() < margin) r.moveLeft(margin);
                if (r.right() > winW - margin) r.moveRight(winW - margin);
                x = r.left() + 4 * sx;
            }
            const qreal needH = lineH * std::max<qreal>(2, rows) + 10 * sy;
            if (needH > r.height())
            {
                const qreal grow = needH - r.height();
                if (m.box.y >= 12) r.setTop(std::max(0.0, r.top() - grow));
                else r.setBottom(std::min<qreal>(winH, r.bottom() + grow));
            }
        }
        paintBox(p, r, m.style);
        messageRects.push_back(r);
        QFont mf = font;
        p.setFont(mf);
        QFontMetricsF mfm(mf);
        // the text block centred in the box as drawn (it is taller than the game's)
        qreal y = r.center().y() - lineH * rows / 2;
        p.save();
        if (m.scrollPx > 0)
        {
            // a scroll, as the game's: every line moves up by the game's own count (4 DS pixels a
            // frame), the top one out of the text's rows, the next one in from below them
            p.setClipRect(QRectF(r.left(), y, r.width(), lineH * rows));
            y -= m.scrollPx * sy;
        }
        for (const Line& l : m.lines)
        {
            paintLine(p, l, QPointF(x, y + (lineH + mfm.ascent() - mfm.descent()) / 2));
            y += lineH;
        }
        p.restore();
        p.setFont(font);
        const bool arrow = m.more && !state.menu.valid;   // one condition: drawn, and exported to the tests
        {   // tests: what was drawn (paintedMessages)
            PaintedMessage pm;
            pm.box = r; pm.game = gameRect; pm.fontPx = QFontInfo(mf).pixelSize(); pm.lineH = lineH; pm.style = m.style;
            pm.more = arrow;   // (the arrow below)
            for (const Line& l : m.lines)
            {
                qreal lw = 0;
                for (const Run& run : l) { lw += mfm.horizontalAdvance(run.text); pm.text += run.text; }
                pm.lineW.push_back(lw);
                pm.text += QChar('\n');
            }
            paintedNow.push_back(pm);
        }
        if (arrow)   // waiting for A: the game's red arrow
        {
            qreal a = 5 * sy, cx = r.right() - 10 * sx, cy = r.bottom() - 9 * sy;
            QPainterPath tri;
            tri.moveTo(cx - a, cy - a * 0.6); tri.lineTo(cx + a, cy - a * 0.6); tri.lineTo(cx, cy + a * 0.6); tri.closeSubpath();
            p.fillPath(tri, QColor(232, 72, 56));
        }
    }

    {
        std::lock_guard<std::mutex> lk(paintedLock);
        painted = std::move(paintedNow);
    }
    if (state.intro.valid) paintIntroButtons(p, winW, winH);
    const bool duoPopups = fieldPopups.on() && !state.intro.valid && !state.starter.valid && !state.bag.valid
                           && !(state.shop.valid && state.shopList.valid);
    popupCardRect = QRectF();
    if (duoPopups)   // the item card, the heal note (FieldPopups.h)
        popupCardRect = fieldPopups.paintCards(p, QRectF(0, 0, winW, winH), QSizeF(paintW, paintH), messageRects,
                               [](int item) { return GameData::ItemIcon(item); },
                               [](int item) { const std::optional<Item> it = itemOf(item); return it ? it->name : QString("Item %1").arg(item); });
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
        const Menu& m = state.menu;
        QRectF r = frameRect(m.box, winW, winH);
        paintBox(p, r);
        qreal rowH = std::min(16.0, m.box.h * 8.0 / m.rows) * sy;
        qreal y0 = m.box.y * 8 * sy + (m.box.h * 8 * sy - rowH * m.rows) / 2;
        bool numbers = m.rows <= 9;
        for (int i = 0; i < m.rows; i++)
        {
            int idx = m.top + i;
            QRectF row(m.box.x * 8 * sx, y0 + i * rowH, m.box.w * 8 * sx, rowH);
            if (row.bottom() > r.bottom()) break;   // cut off by the quantity windows
            rowRects.push_back(row);
            if (idx == m.cursor)
            {
                QPainterPath hl;
                hl.addRoundedRect(row.adjusted(-2 * sx, sy, 2 * sx, -sy), rowH * 0.25, rowH * 0.25);
                p.fillPath(hl, QColor(72, 136, 232, 60));
                QPainterPath tri;   // the game's cursor arrow
                qreal a = 3.2 * sy, cx = row.x() + 4 * sx, cy = row.center().y();
                tri.moveTo(cx - a * 0.6, cy - a); tri.lineTo(cx + a * 0.6, cy); tri.lineTo(cx - a * 0.6, cy + a); tri.closeSubpath();
                p.fillPath(tri, TextColor);
            }
            qreal base = row.y() + (rowH + fm.ascent() - fm.descent()) / 2;
            paintLine(p, {{m.items[idx], 0}}, QPointF(row.x() + 10 * sx, base));
            QString right = m.prices[idx] >= 0 ? QString::fromUtf8("\u20BD%1").arg(m.prices[idx]) : QString();
            if (!right.isEmpty())
            {
                qreal w = fm.horizontalAdvance(right);
                paintLine(p, {{right, 0}}, QPointF(row.right() - w - 4 * sx, base));
            }
            else if (numbers)   // the 1-9 key that picks this row
            {
                QFont small = pixelFont(std::max(1, unit * 2 / 3));
                p.setFont(small);
                p.setPen(QColor(150, 156, 170));
                p.drawText(row.adjusted(0, 0, -4 * sx, 0), Qt::AlignRight | Qt::AlignVCenter, QString::number(i + 1));
                p.setFont(font);
            }
        }
        auto arrow = [&](qreal cy, bool up) {   // more rows above / below
            qreal a = 3.5 * sy, cx = r.center().x();
            QPainterPath t;
            t.moveTo(cx - a, cy + (up ? a * 0.5 : -a * 0.5)); t.lineTo(cx + a, cy + (up ? a * 0.5 : -a * 0.5));
            t.lineTo(cx, cy + (up ? -a * 0.5 : a * 0.5)); t.closeSubpath();
            p.fillPath(t, QColor(232, 72, 56));
        };
        if (m.top > 0) arrow(r.top() + 4 * sy, true);
        if (m.top + m.rows < (int)m.items.size()) arrow(r.bottom() - 4 * sy, false);
    }

    p.restore();
}


std::vector<TextUI::PaintedMessage> TextUI::paintedMessages()
{
    std::lock_guard<std::mutex> lk(paintedLock);
    return painted;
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
                        s += QChar(c);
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
    u32 g3dw = Rd32(nds, introWork + 0xC), animNow = InRAM(g3dw) ? Rd32(nds, g3dw + 0x1C) : 0;
    if (cmd >= IntroLeadIn && cmd <= IntroConfirmCmd) { in.who = 0; in.pre = cmd < IntroChooseCmd; }
    else if (cmd >= IntroAloneStart && cmd < IntroAloneEnd && (animNow == 3 || animNow == 4)) in.who = 1;
    // from the name screen on (its fade-in, then the character shown and "..., right?"): the
    // game brings the professor back for a moment in between, which isn't drawn
    else if (cmd >= IntroPlayerNaming && cmd <= IntroPlayerConfirm) in.who = 1;
    else if (cmd >= IntroRivalNaming && cmd <= IntroRivalConfirm) in.who = 2;
    else if (cmd >= IntroRivalAsk && cmd <= IntroRivalAskEnd) in.who = 2;
    else if (cmd >= IntroPlayerNamed && cmd < IntroRivalAsk) in.who = 1;   // "So your name's ...!"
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
        nm.name += NameGlyph(c);   // (the game's own symbols as look-alikes: ♂ ♀ … ♥ ★ ...)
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
            if (mode == 1) { nm.species = (int)Rd32(nds, c + 4); nm.rival = false; }
            break;
        }
    return true;
}

// Typed characters (a PC / phone keyboard's, our keys') -> taps on the game's own keyboard,
// which checks length and characters itself: the page that has the character first (the page
// shown if it has it), 20 frames for it to change, then the key.
void TextUI::namingInput(NDS* nds)
{
    // A new name screen is found while it still fades in, and its keyboard ignores taps until
    // then: the first key typed at once was lost (the caught screen's phone test, 2026-12-09).
    // frame() starts the count again for each new name screen.
    if (nameinSettle < NameinSettleFrames) { nameinSettle++; return; }
    if (!taps.empty() || !nameinWork) return;
    static int pageTries = 0, pageWait = 0;
    if (pageWait > 0) { pageWait--; return; }   // the keyboard page is still changing
    std::lock_guard<std::mutex> lock(mutex);
    while (!typed.empty())
    {
        int c = typed.front();
        if (c == -1) { taps.push_back(TapDelete); typed.pop_front(); return; }
        if (c == -2) { taps.push_back(TapOK); typed.pop_front(); return; }
        const int cur = Rd32(nds, nameinWork + NameinPage);
        int page = -1, row = -1, col = -1;
        if (!GameKeyFor(GameCode(char32_t(c)), cur, page, row, col)) { typed.pop_front(); continue; }   // no such key: skip
        if (page != cur && pageTries < 3)
        {
            taps.push_back(TapPage[page]);
            pageTries++;
            pageWait = 20;
            return;
        }
        pageTries = 0;
        taps.push_back({24 + 16 * col + 7, 41 + 24 * row + 11});
        typed.pop_front();
        return;
    }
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

bool TextUI::namingName(QString& name)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!state.naming.valid) return false;
    name = state.naming.name;
    name.remove(QChar(0xFE0E));   // (NameGlyph's text-symbol marks: the phone keyboard counts characters)
    return true;
}

bool TextUI::namingPhoneKeyboard()
{
    std::lock_guard<std::mutex> lock(mutex);
    return state.naming.valid && kbPhone;
}

TextUI::KbInfo TextUI::namingKeyboard()
{
    std::lock_guard<std::mutex> lock(mutex);
    KbInfo k;
    k.page = kbPage; k.sel = kbSel; k.pad = kbPad; k.phone = kbPhone; k.keys = kbRects;
    return k;
}

// (CaughtScreen.h) the caught screen's choice of keys: the controller's key stays where it was
// (the nearest key in the other layout)
void TextUI::setNameKeys(NameKeys keys)
{
    std::lock_guard<std::mutex> lock(mutex);
    const bool compact = keys == NameKeys::Compact;
    if (compact == kbCompact) return;
    const std::vector<KbCell> was = kbLayout(kbPage);
    kbCompact = compact;
    if (compact) kbPhone = false;            // a phone's nickname: our keys only, never its own keyboard
    else if (kbPage == 3) kbPage = 2;        // (the full symbols page holds the pictures too)
    if (kbSel >= 0 && kbSel < (int)was.size())
    {
        const KbCell& c = was[kbSel];
        const int i = kbFind(kbLayout(kbPage), std::min(c.row, kbRows() - 1), (c.x0 + c.x1) / 2);
        kbSel = i >= 0 ? i : 0;
    }
    stateVersion++;
}

// (CaughtScreen.h) our keys where the caught screen wants them
void TextUI::paintNameKeys(QPainter& p, QRectF area)
{
    std::lock_guard<std::mutex> lock(mutex);
    kbRects.clear();
    namingRects.clear();
    if (area.isEmpty() || !state.naming.valid || kbPhone) return;
    if (kbCompact) paintFlatKeys(p, area);
    else paintKeyboard(p, area);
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
    const std::vector<KbCell> cells = kbLayout(kbPage);
    kbSel = 0;
    for (int i = 0; i < (int)cells.size(); i++)
        if (cells[i].code == KbOK) kbSel = i;
    kbPad = pad;
    stateVersion++;
}

void TextUI::namingPadTest(u32 buttons)
{
    std::lock_guard<std::mutex> lock(mutex);
    kbTests.push_back(buttons);
}

void TextUI::namingPhoneKeyboardOff()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (kbPhone) { kbPhone = false; stateVersion++; }
}

// --- The name keyboard (2026-11-28) ---
// Our keys, laid out on a grid 11 units wide and 5 rows tall: rows 0-3 the page's characters,
// row 4 the function keys. Pages: 0 ABC, 1 abc (QWERTY order, digits on top, Shift + ♂ ♀ in
// row 3), 2 the game's punctuation and pictures (the compact keys: 2 the punctuation, 3 the
// pictures). Codes are the game's (namingInput finds each one's cell on the game's own keyboard).
std::vector<TextUI::KbCell> TextUI::kbLayout(int page) const
{
    std::vector<KbCell> v;
    if (kbCompact)
    {
        const KbCompactPage& pg = KbCompactPages[page];
        for (int r = 0; r < 3; r++)
        {
            const std::u16string_view row = pg.rows[r];
            const qreal x0 = (KbCompactUnits - pg.unit * row.size()) / 2;   // (centred)
            for (int k = 0; k < (int)row.size(); k++)
            {
                char16_t c = row[k];
                if (page == 0 && c >= 'a' && c <= 'z') c = char16_t(c - 'a' + 'A');
                v.push_back({r, x0 + k * pg.unit, x0 + (k + 1) * pg.unit, c});
            }
        }
        // bottom row, four keys: Shift or the letters; the next page; Space; Delete. No OK (the
        // step's Done) and no phone keyboard (a phone's nickname: our keys only)
        v.push_back({3, 0, 2.5, pg.left < 0 ? KbShift : KbPage - 0});
        v.push_back({3, 2.5, 5, KbPage - pg.second});
        v.push_back({3, 5, 7.5, ' '});
        v.push_back({3, 7.5, KbCompactUnits, KbDelete});
        return v;
    }
    if (!KbLettersPage(page))
    {
        for (int r = 0; r < 4; r++)
            for (int k = 0; k < (int)KbSymbolRows[r].size(); k++) v.push_back({r, qreal(k), qreal(k + 1), KbSymbolRows[r][k]});
    }
    else
    {
        for (int r = 0; r < 4; r++)
        {
            const qreal x0 = r == 3 ? 2 : 0;   // row 3: Shift first
            if (r == 3) v.push_back({3, 0, 2, KbShift});
            for (int k = 0; KbLetterRows[r][k]; k++)
            {
                char16_t c = KbLetterRows[r][k];
                if (page == 0 && c >= 'a' && c <= 'z') c = char16_t(c - 'a' + 'A');
                v.push_back({r, x0 + k, x0 + k + 1, c});
            }
        }
    }
    // bottom row: the other page, the phone's keyboard (Android), Space, Delete, OK
    qreal x = 2;
    v.push_back({4, 0, 2, KbLettersPage(page) ? KbPage - 2 : KbPage - 0});
    if (PhoneKeys()) { v.push_back({4, 2, 3.5, KbPhone}); x = 3.5; }
    v.push_back({4, x, 6.5, ' '});
    v.push_back({4, 6.5, 8.5, KbDelete});
    v.push_back({4, 8.5, KbUnits, KbOK});
    return v;
}

int TextUI::kbFind(const std::vector<KbCell>& cells, int row, qreal x) const
{
    int best = -1;
    qreal bestD = 1e9;
    for (int i = 0; i < (int)cells.size(); i++)
        if (cells[i].row == row)
        {
            qreal d = x < cells[i].x0 ? cells[i].x0 - x : x > cells[i].x1 ? x - cells[i].x1 : 0;
            if (d < bestD) { bestD = d; best = i; }
        }
    return best;
}

// One of our keys pressed (touch, mouse or the controller's A). Mutex held.
void TextUI::kbPressCode(int code)
{
    int page = -1;
    if (code == KbShift) page = kbPage == 0 ? 1 : 0;
    else if (code <= KbPage) page = KbPage - code == 0 ? kbLetters : KbPage - code;
    else if (code == KbPhone) kbPhone = true;
    else if ((int)typed.size() < 32)
    {
        typed.push_back(code);   // a character, KbDelete (-1) or KbOK (-2), as namingInput reads them
        // like a phone's keyboard: the first letter a capital, then small letters
        if (kbPage == 0 && code >= 'A' && code <= 'Z' && state.naming.len == 0 && typed.size() == 1) page = 1;
    }
    if (page >= 0 && page != kbPage)
    {
        // the controller's key stays where it was (the nearest key on the new page)
        std::vector<KbCell> was = kbLayout(kbPage), now = kbLayout(page);
        if (kbSel >= 0 && kbSel < (int)was.size())
        {
            const KbCell& c = was[kbSel];
            int i = kbFind(now, c.row, (c.x0 + c.x1) / 2);
            kbSel = i >= 0 ? i : 0;
        }
        kbPage = page;
        if (KbLettersPage(page)) kbLetters = page;
    }
    stateVersion++;
}

// The controller on the name screen (emulator thread, mutex held): the D-pad moves our
// highlight (held: repeats after 18 frames, then every 5), A presses its key, B deletes (held:
// repeats), START = OK, L = Shift, R = the symbols / letters, Y = space. These buttons never
// reach the game meanwhile (its own keyboard cursor would move too).
void TextUI::namingPad(u32& mask)
{
    const u32 BtnStart = 1 << 3, BtnY = 1 << 11;
    const u32 Pad = BtnUp | BtnDown | BtnLeft | BtnRight;
    const u32 Keys = Pad | BtnA | BtnB | BtnStart | BtnL | BtnR | BtnY;
    u32 held = ~mask & Keys;
    if (!kbTests.empty())
    {
        if (kbTestTimer < 3) held |= kbTests.front();
        if (++kbTestTimer >= 6) { kbTests.pop_front(); kbTestTimer = 0; }
    }
    if (!state.naming.valid || kbPhone) { kbHeld = held; kbHoldFrames = 0; return; }
    u32 edge = held & ~kbHeld;
    const u32 rep = held & (Pad | BtnB);
    if (rep && rep == (kbHeld & (Pad | BtnB)))
    {
        if (++kbHoldFrames >= 18 && (kbHoldFrames - 18) % 5 == 0) edge |= rep;
    }
    else kbHoldFrames = 0;
    kbHeld = held;
    mask |= Keys;
    if (!edge) return;
    const std::vector<KbCell> cells = kbLayout(kbPage);
    if (kbSel < 0 || kbSel >= (int)cells.size()) kbSel = 0;
    const bool first = !kbPad;   // the first press only shows where the highlight is
    kbPad = true;
    stateVersion++;
    if (first && (edge & (Pad | BtnA))) return;
    const KbCell c = cells[kbSel];
    const qreal cx = (c.x0 + c.x1) / 2;
    if (edge & (BtnLeft | BtnRight))
    {
        // the next key along the row (round to the other end)
        std::vector<int> row;
        for (int i = 0; i < (int)cells.size(); i++) if (cells[i].row == c.row) row.push_back(i);
        auto at = std::find(row.begin(), row.end(), kbSel) - row.begin();
        int n = row.size();
        kbSel = row[(at + ((edge & BtnRight) ? 1 : n - 1)) % n];
    }
    if (edge & (BtnUp | BtnDown))
    {
        int r = c.row + ((edge & BtnDown) ? 1 : -1);
        r = (r + kbRows()) % kbRows();   // (round from the top row to the bottom one)
        int i = kbFind(cells, r, cx);
        if (i >= 0) kbSel = i;
    }
    if (edge & BtnA) kbPressCode(cells[kbSel].code);
    if (edge & BtnB) kbPressCode(KbDelete);
    if (edge & BtnStart) kbPressCode(KbOK);
    if (edge & BtnL) kbPressCode(KbShift);
    if (edge & BtnR) kbPressCode(KbLettersPage(kbPage) ? KbPage - 2 : KbPage - 0);
    if (edge & BtnY) kbPressCode(' ');
}

// Our keys in `area` (painting thread, mutex held): GameButton keys in the Duotone look on a
// DuoCard, the controller's key outlined with DuoHighlight, the one under a finger pressed in.
void TextUI::paintKeyboard(QPainter& p, QRectF area)
{
    const std::vector<KbCell> cells = kbLayout(kbPage);
    const int rows = 5;
    const qreal units = KbUnits;
    qreal gap = std::max<qreal>(2, area.height() * 0.018);
    area = area.adjusted(gap, gap, -gap, -gap);   // (room for the card's edge round the keys)
    qreal kh = (area.height() - gap * (rows + 1)) / rows;
    qreal ku = std::min((area.width() - gap) / units, kh * 1.7);   // window pixels per unit across
    kh = std::min(kh, ku * 1.15);
    const qreal w = ku * units + gap, h = kh * rows + gap * (rows + 1);
    const QRectF board(area.center().x() - w / 2, area.top() + (area.height() - h) / 2, w, h);
    PanelStyle::DuoCard(p, board.adjusted(-gap, -gap, gap, gap), std::max<qreal>(6, kh * 0.25), 235);

    QFont f;
    PanelStyle::SetGameFont(f, int(kh * 0.46));
    QFont sym = f;   // the pictures and ♂ ♀ (not in the pixel font: a symbol font's, smoothed)
    sym.setFamilies({"Apple Symbols", "Segoe UI Symbol", "Noto Sans Symbols 2", "Noto Sans Symbols", "DejaVu Sans"});
    sym.setPixelSize(std::max(8, int(kh * 0.48)));
    sym.setStyleStrategy(QFont::PreferAntialias);
    const QColor keyCol(84, 96, 124);
    for (int i = 0; i < (int)cells.size(); i++)
    {
        const KbCell& c = cells[i];
        QRectF r(board.left() + gap + c.x0 * ku, board.top() + gap + c.row * (kh + gap), (c.x1 - c.x0) * ku - gap, kh);
        // touch target: the key and half the gap round it (no dead space between keys)
        kbRects.push_back({r.adjusted(-gap / 2, -gap / 2, gap / 2, gap / 2), c.code});
        QString label;
        QColor base = keyCol;
        bool on = false, symbol = false;
        if (c.code == KbShift) { label = "Shift"; base = PanelStyle::Duo::Blue; on = kbPage == 0; }
        else if (c.code <= KbPage) { label = c.code == KbPage ? "ABC" : "#+="; base = PanelStyle::Duo::Blue; }
        else if (c.code == KbPhone) { label = QString::fromUtf16(u"⌨"); base = PanelStyle::Duo::Blue; symbol = true; }
        else if (c.code == KbDelete) { label = "Delete"; base = PanelStyle::Duo::Pink; }
        else if (c.code == KbOK) { label = "OK"; base = PanelStyle::Duo::Green; }
        else if (c.code == ' ') label = "Space";
        else
        {
            label = NameGlyph(char16_t(c.code));
            symbol = c.code >= 0x2400 || c.code == 0xFF65;
        }
        const bool pressed = kbTouch.on && kbTouch.code == c.code;
        if (pressed) { r.translate(0, std::max<qreal>(1, kh * 0.05)); base = base.lighter(150); }
        if (on) base = base.lighter(120);
        PanelStyle::GameButton(p, r.toRect(), base, std::max<qreal>(3, kh * 0.16));
        if (on)
        {
            // Shift held down: a light bar along the key's foot
            QRectF bar(r.left() + r.width() * 0.3, r.bottom() - kh * 0.16, r.width() * 0.4, std::max<qreal>(2, kh * 0.06));
            p.fillRect(bar, QColor(255, 255, 255, 200));
        }
        p.setFont(symbol ? sym : f);
        PanelStyle::OutlinedText(p, r.toRect(), Qt::AlignCenter, label);
        if (kbPad && i == kbSel)
            PanelStyle::DuoHighlight(p, r.adjusted(-gap * 0.4, -gap * 0.4, gap * 0.4, gap * 0.4), std::max<qreal>(3, kh * 0.2),
                                     std::max<qreal>(2.5, kh * 0.08));
    }
}

// The compact keys in `area` (painting thread, mutex held), as Playwright's phone mock-up
// (build/mockups/caught/PhoneName): flat rounded keys on the caller's card, 4 rows of 44 design
// pixels, 5 between the letter rows and 8 above the function keys (the area is those 194 tall),
// the letters on Duo::Card2 and the function
// keys on Duo::Card, a Duo::Line edge; the controller's key outlined with DuoHighlight, the one
// under a finger tinted blue. Labels never under the phone's smallest text (MenuStyle::PhoneTextMin).
void TextUI::paintFlatKeys(QPainter& p, QRectF area)
{
    using namespace PanelStyle;
    const std::vector<KbCell> cells = kbLayout(kbPage);
    const qreal gap = area.height() * 5 / 194;
    const qreal kh = (area.height() - 3.6 * gap) / 4, ku = (area.width() + gap) / KbCompactUnits;
    const qreal minPx = MenuStyle::PhoneTextMin();
    QFont big, small;
    SetGameFont(big, int(std::max(minPx, kh * 18 / 44)));
    SetGameFont(small, int(std::max(minPx, kh * 15 / 44)));
    QFont sym = big;   // ⌫, the pictures and ♂ ♀ (not in the pixel font: a symbol font's, smoothed)
    sym.setFamilies({"Apple Symbols", "Segoe UI Symbol", "Noto Sans Symbols 2", "Noto Sans Symbols", "DejaVu Sans"});
    sym.setPixelSize(int(std::max(minPx, kh * 18 / 44)));
    sym.setStyleStrategy(QFont::PreferAntialias);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < (int)cells.size(); i++)
    {
        const KbCell& c = cells[i];
        const QRectF r(area.left() + c.x0 * ku, area.top() + c.row * (kh + gap) + (c.row == 3 ? 0.6 * gap : 0), (c.x1 - c.x0) * ku - gap, kh);
        // touch target: the key and half the gap round it (no dead space between keys)
        kbRects.push_back({r.adjusted(-gap / 2, -gap / 2, gap / 2, gap / 2), c.code});
        QString label;
        const QFont* font = &small;
        if (c.code == KbShift) label = kbPage == 0 ? "abc" : "ABC";
        else if (c.code == KbPage - 2) label = QString::fromUtf8("1 ? !");
        else if (c.code == KbPage - 3) { label = NameGlyph(u'⑳') + ' ' + NameGlyph(u'⑹'); font = &sym; }
        else if (c.code <= KbPage) label = kbLetters == 1 ? "abc" : "ABC";
        else if (c.code == KbDelete) { label = QString::fromUtf16(u"⌫"); font = &sym; }
        else if (c.code == ' ') label = "Space";
        else
        {
            label = NameGlyph(char16_t(c.code));
            font = c.code >= 0x2400 || c.code == 0xFF65 ? &sym : &big;
        }
        QColor fill = c.row == 3 ? Duo::Card : Duo::Card2;
        if (kbTouch.on && kbTouch.code == c.code) fill = Tint(fill, Duo::Blue, 0.35);
        QPainterPath path;
        path.addRoundedRect(r, kh * 9 / 44, kh * 9 / 44);
        p.fillPath(path, fill);
        p.setPen(QPen(Duo::Line, std::max<qreal>(1, kh / 44)));
        p.drawPath(path);
        p.setFont(*font);
        p.setPen(Duo::Text);
        p.drawText(r, Qt::AlignCenter, label);
        if (kbPad && i == kbSel)
            DuoHighlight(p, r.adjusted(-gap * 0.4, -gap * 0.4, gap * 0.4, gap * 0.4), kh * 9 / 44 + gap * 0.4, std::max<qreal>(2.5, kh * 0.08));
    }
    p.restore();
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
    if (state.starter.valid) { i.choiceSet = state.starter.set; i.choiceSel = state.starter.sel; i.choiceStep = state.starter.step; i.choiceChosen = state.starter.chosen; i.choiceOpen = descOpen; }
    if (rivalScene()) { i.rivalRect = rivalSprite; i.rivalScale = rivalScale; }
    i.genderK[0] = genderK[0]; i.genderK[1] = genderK[1];
    i.genderLog.assign(genderLog.begin(), genderLog.end());
    i.area = safeRect.isEmpty() ? QRectF(0, 0, paintW, paintH) : safeRect;
    if (!messageRects.empty()) i.message = messageRects.front();
    for (const auto& k : kbRects) i.keyboard = i.keyboard.united(k.first);
    i.buttons = introButtons;
    i.naming = state.naming.valid;
    i.rival = state.naming.rival;
    i.species = state.naming.species;
    i.name = state.naming.name;
    return i;
}

bool TextUI::typeKey(const QString& text, int qtKey)
{
    std::lock_guard<std::mutex> lock(mutex);
    if (!state.naming.valid) return false;
    if (qtKey == Qt::Key_Backspace || qtKey == Qt::Key_Delete) { typed.push_back(-1); return true; }
    if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) { typed.push_back(-2); return true; }
    bool used = false;
    for (QChar c : text)
        if (c.isPrint())
        {
            if ((int)typed.size() < 32) typed.push_back(c.unicode());
            used = true;
        }
    return used;
}

void TextUI::paintIntro(QPainter& p, int winW, int winH)
{
    paintGender(p, winW, winH);   // the boy / girl screen, and the screens with one character, in the game's style
    return;
    syncRomPictures();
    const Intro& in = state.intro;
    const qreal s = panelScale(winH);
    const int unit = std::max(1, int(s + 0.5));
    // a backdrop like the game's: dark, lighter at the top
    QLinearGradient bg(0, 0, 0, winH);
    bg.setColorAt(0, QColor(40, 84, 150));
    bg.setColorAt(0.35, QColor(22, 28, 44));
    bg.setColorAt(1, QColor(14, 16, 24));
    p.fillRect(QRectF(0, 0, winW, winH), bg);

    QFont big = pixelFont(unit), small = pixelFont(std::max(1, unit * 2 / 3));
    // portraits end above the labels, which sit just above the game's message box (DS row 144)
    const qreal top = winH * 0.06, bottom = winH * (144.0 / 192.0) - 34 * panelScale(winH);
    const char* labels[2] = {"Boy", "Girl"};
    // "Your name is ..., right?" shows the player, the rival's "..., right?" shows Hugh
    int single = in.who == 2 ? 2 : in.who == 1 ? in.sel : -1;   // the intro keeps the choice
    for (int i = 0; i < 3; i++)
    {
        bool on = in.pre || (single >= 0 ? i == single : i == in.sel);
        if (single >= 0 ? !on : i == 2) continue;
        if (single < 0 && !in.choosing && !on) continue;   // "You're a boy, right?": only the one picked
        qreal cx = (in.choosing || in.pre) ? winW * (i == 0 ? 0.33 : 0.67) : winW * 0.5;
        qreal h = (bottom - top) * (on ? 1.0 : 0.9);
        const QImage& img = portraits[i];
        QRectF dst;
        if (!img.isNull())
        {
            qreal w = h * img.width() / img.height();
            dst = QRectF(cx - w / 2, bottom - h, w, h);
            if (on && !in.pre)   // a soft light under the one picked
            {
                QRadialGradient glow(QPointF(cx, bottom - h * 0.45), h * 0.55);
                glow.setColorAt(0, QColor(255, 255, 255, 70));
                glow.setColorAt(1, QColor(255, 255, 255, 0));
                p.fillRect(QRectF(cx - h * 0.6, bottom - h * 1.0, h * 1.2, h * 1.05), glow);
            }
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.setOpacity(on ? 1.0 : 0.4);
            p.drawImage(dst, img);
            p.restore();
        }
        else dst = QRectF(cx - h * 0.2, bottom - h, h * 0.4, h);
        if (in.choosing)
        {
            // the label under the figure: highlighted on the one picked
            QFontMetricsF fm(big);
            qreal lw = fm.horizontalAdvance(labels[i]) + 20 * s, lh = fm.height() + 6 * s;
            QRectF lr(cx - lw / 2, bottom + 4 * s, lw, lh);
            QPainterPath path;
            path.addRoundedRect(lr, lh / 2, lh / 2);
            p.fillPath(path, on ? QColor(250, 250, 252) : QColor(255, 255, 255, 40));
            p.setFont(big);
            p.setPen(on ? QColor(40, 104, 224) : QColor(220, 224, 236));
            p.drawText(lr, Qt::AlignCenter, labels[i]);
            introRects.push_back({dst.united(lr), i});
        }
    }
    if (in.choosing)
    {
        p.setFont(small);
        p.setPen(QColor(200, 208, 224));
        p.drawText(QRectF(0, 2 * s, winW, 14 * s), Qt::AlignCenter,
                   QString::fromUtf8("← → or click to choose   ·   A / click again to confirm"));
    }
}

// The boy / girl screen like the game's own (save state of 2026-11-19 22:16): dark, a blue band
// at the top, a white chevron frame each side pointing at the middle, a grey line behind, and
// the two characters as large busts. Here the busts are their battle sprites from the ROM; the one
// picked fades up to full and the other fades down (out, once it's confirmed).
bool TextUI::introYesNo() const
{
    const Menu& m = state.menu;
    return state.intro.valid && m.valid && m.items.size() == 2 && m.items[0].compare("Yes", Qt::CaseInsensitive) == 0
           && m.items[1].compare("No", Qt::CaseInsensitive) == 0;
}

// A touch on the boy / girl screen (or its Yes / No). Picking a side moves the game's choice with
// Left / Right, OK presses A; a tap while the game isn't taking keys (mid-slide) is kept and sent
// when it is (the game drops presses then).
void TextUI::introTap(int code)
{
    const Intro& in = state.intro;
    if (code == 3 || code == 4) { if (introYesNo()) choose(code - 3); return; }
    if (!in.choosing) return;
    int want = code == 2 ? 2 : (code == in.sel ? -1 : code);   // the side already picked: nothing to move
    if (want < 0) return;
    if (in.input && presses.empty())
    {
        presses.push_back(want == 0 ? BtnLeft : want == 1 ? BtnRight : BtnA);
        pressTimer = 0;
    }
    else introPending = want;
    stateVersion++;
}

// Large buttons for touch, in the safe area (clear of the on-screen controls): Boy / Girl / OK
// while choosing; Yes / No instead of the game's small menu whenever the intro asks.
void TextUI::paintIntroButtons(QPainter& p, int winW, int winH)
{
    const Intro& in = state.intro;
    const bool yesNo = introYesNo();
    if (!in.choosing && !yesNo) return;
    const qreal s = panelScale(winH);
    const int unit = std::max(1, int(s + 0.5));
    QFont f = pixelFont(unit);
    const qreal bh = 34 * s, gap = 10 * s;
    // above the game's message box (its bottom 6 tile rows)
    qreal y = winH * (1 - 52.0 / 192) - bh - 6 * s;
    for (const QRectF& mr : messageRects)   // (a message box grown taller: above it)
        if (mr.bottom() > winH * 0.5) y = std::min(y, mr.top() - bh - 6 * s);
    // the player (Rosa once the girl is picked, and on every later Yes / No), Nate before
    const bool youRosa = !in.pre && in.sel == 1;
    // the highlighted button in a player's colours (2026-12-03, the lead: "pink for Rosa"): the
    // menus' MenuStyle::ForPlayer, its primary fill and bright rim; Boy / Girl each their own,
    // Yes / No the player's once picked (Nate's before)
    auto button = [&](const QRectF& r, const QString& label, bool on, bool rosa, int code) {
        const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
        // the Duo look (2026-12-03, the lead picked it from three): a dark game button, the
        // highlighted one tinted in the player's colour with the menus' animated selection rim
        const QRectF rr = r.translated(0, -2 * s);
        const qreal rad = 10 * s;
        if (on) PanelStyle::GameButton(p, rr.toRect(), t.you, rad);
        else PanelStyle::GameButton(p, rr.toRect(), PanelStyle::Duo::Line, rad, false);
        if (on)
        {
            QPainterPath sel;
            sel.addRoundedRect(rr.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), rad + 3 * s, rad + 3 * s);
            MenuStyle::DrawSelection(p, sel, std::max<qreal>(2, 1.4 * s), t, true);
        }
        p.setFont(f);
        PanelStyle::OutlinedText(p, rr.toRect(), Qt::AlignCenter, label, on ? QColor(Qt::white) : PanelStyle::Duo::Dim, PanelStyle::Duo::Edge);
        introButtons.push_back({r, code});
    };
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (yesNo)
    {
        const qreal bw = 150 * s;
        // (in.sel: the picked one on the boy / girl screen, the player's sex after it, also on Hugh's)
        const bool rosa = youRosa;
        qreal x = winW - 12 * s - 2 * bw - gap;
        button(QRectF(x, y, bw, bh), "Yes", state.menu.cursor == 0, rosa, 3);
        button(QRectF(x + bw + gap, y, bw, bh), in.who == 0 ? "No, go back" : "No", state.menu.cursor == 1, rosa, 4);
    }
    else
    {
        const qreal bw = 120 * s, okW = 100 * s;
        qreal total = 2 * bw + okW + 2 * gap, x = (winW - total) / 2;
        int sel = in.pre ? -1 : (introPending == 0 || introPending == 1) ? introPending : in.sel;
        button(QRectF(x, y, bw, bh), QString::fromUtf8("♂ Boy"), sel == 0, false, 0);
        button(QRectF(x + bw + gap, y, bw, bh), QString::fromUtf8("♀ Girl"), sel == 1, true, 1);
        button(QRectF(x + 2 * (bw + gap), y, okW, bh), "OK", introPending == 2, sel == 1, 2);
    }
    p.restore();
}

void TextUI::paintGender(QPainter& p, int winW, int winH)
{
    syncRomPictures();
    const Intro& in = state.intro;
    const qreal W = winW, H = winH, sy = H / 192.0;
    // one character alone (after the choice; "Your name is ..., right?"; the rival's "..., right?")
    const int alone = in.who == 2 ? 2 : in.who == 1 ? in.sel : -1;

    // the one picked grows and brightens, the other shrinks back and dims (out once confirmed).
    // Eased out (fast start, settles in ~0.15 s) so it answers the key at once.
    long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    double targetA[2], targetS[2];
    for (int i = 0; i < 2; i++)
    {
        bool picked = !in.pre && i == in.sel;
        targetA[i] = alone >= 0 ? 0.0 : in.pre ? 1.0 : picked ? 1.0 : in.choosing ? 0.3 : 0.0;
        targetS[i] = in.pre ? 1.0 : picked ? 1.22 : 0.9;
    }
    // the picked side takes more of the screen: the two sides meet at 62% / 38%
    // ...and once it's picked ("You're a girl, right?") its panel slides out to fill the screen, the
    // other one off the edge, and the picked character into the middle
    bool confirmed = !in.pre && !in.choosing;
    double targetSplit = in.pre ? 0.5 : confirmed ? (in.sel == 0 ? 1.15 : -0.15) : in.sel == 0 ? 0.62 : 0.38;
    // Nothing is redrawn while it stands still, so the first frame of a switch can come long after
    // the last one: count that gap as one frame (or it would jump straight to the end). Only the
    // screen's first frame jumps (genderLastMs = 0: reset when the screen isn't shown).
    bool first = genderLastMs == 0;
    long long dt = first ? 0 : std::min<long long>(now - genderLastMs, 33);
    genderLastMs = now;
    bool moving = false;
    double k = first ? 1.0 : 1.0 - std::exp(-dt / 40.0);
    for (int i = 0; i < 2; i++)
    {
        genderAlpha[i] += (targetA[i] - genderAlpha[i]) * k;
        if (std::fabs(targetA[i] - genderAlpha[i]) < 0.004) genderAlpha[i] = targetA[i];
        moving |= genderAlpha[i] != targetA[i];
        // the sizes: a timed tween from where it is now (see genderSFrom); the screen's first frame jumps
        if (first) genderSFrom[i] = genderSTo[i] = genderSNow[i] = targetS[i];
        else if (targetS[i] != genderSTo[i]) { genderSFrom[i] = genderSNow[i]; genderSTo[i] = targetS[i]; genderSStartMs[i] = now; }
        if (now - genderSStartMs[i] < GenderTweenMs && genderSFrom[i] != genderSTo[i]) moving = true;
    }
    genderSplit += (targetSplit - genderSplit) * k;
    if (std::fabs(targetSplit - genderSplit) < 0.0005) genderSplit = targetSplit;
    moving |= genderSplit != targetSplit;
    // the bands: blue while the boy is picked (or nobody yet, and for Hugh), pink for the girl;
    // the colour eases across a little slower than the panels move
    const double targetTint = (in.who == 2 || (in.who == 0 && in.pre)) ? 0.0 : in.sel == 1 ? 1.0 : 0.0;
    double kt = first ? 1.0 : 1.0 - std::exp(-dt / 90.0);
    genderTint += (targetTint - genderTint) * kt;
    if (std::fabs(targetTint - genderTint) < 0.003) genderTint = targetTint;
    moving |= genderTint != targetTint;
    genderAnimating = moving;
    auto tint = [&](QColor blue, QColor pink) {
        const double t = genderTint;
        return QColor(int(blue.red() + (pink.red() - blue.red()) * t), int(blue.green() + (pink.green() - blue.green()) * t),
                      int(blue.blue() + (pink.blue() - blue.blue()) * t));
    };
    const QColor bandHi = tint(QColor(34, 88, 170), QColor(206, 74, 140)), bandMid = tint(QColor(30, 70, 140), QColor(168, 58, 116));

    // backdrop: dark grey, the game's blue band (pink for the girl) fading into it at the top
    p.fillRect(QRectF(0, 0, W, H), QColor(26, 26, 28));
    QLinearGradient band(0, 0, 0, H * 0.16);
    band.setColorAt(0, bandHi);
    band.setColorAt(0.45, bandMid);
    band.setColorAt(1, QColor(26, 26, 28));
    p.fillRect(QRectF(0, 0, W, H * 0.16), band);
    // the bottom mirrors the top: a white line, then the band fading in to the bottom edge
    QLinearGradient band2(0, H * 0.84, 0, H);
    band2.setColorAt(0, QColor(26, 26, 28));
    band2.setColorAt(0.55, bandMid);
    band2.setColorAt(1, bandHi);
    p.fillRect(QRectF(0, H * 0.84, W, H * 0.16), band2);

    // the game's checkered panel: 8 DS-pixel squares in two dark greys, shaded darker downward
    const qreal cell = 8 * sy;
    const qreal lineY = H * 0.6;   // the grey line: checkered above it, solid black below (like the game)
    // blackBelow: the one-character screens are solid black under the grey line; the boy / girl
    // panels stay checkered all the way down
    auto checker = [&](const QPainterPath& fullArea, bool blackBelow) {
        QPainterPath area = fullArea;
        if (blackBelow)
        {
            QPainterPath above, below;
            above.addRect(QRectF(0, 0, W, lineY));
            below.addRect(QRectF(0, lineY, W, H - lineY));
            p.fillPath(fullArea.intersected(below), QColor(14, 14, 16));
            area = fullArea.intersected(above);
        }
        // the pattern and its shading are drawn once per window size into an image (the panels
        // are then filled from it, which is much cheaper than a scaled pattern every frame)
        qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
        QSize need(int(W * dpr), int(H * dpr));
        if (checkerCache.size() != need)
        {
            checkerCache = QImage(need, QImage::Format_ARGB32_Premultiplied);
            checkerCache.setDevicePixelRatio(dpr);
            QPainter cp(&checkerCache);
            QImage tile(2, 2, QImage::Format_RGB32);
            tile.setPixel(0, 0, qRgb(37, 37, 40)); tile.setPixel(1, 1, qRgb(37, 37, 40));
            tile.setPixel(1, 0, qRgb(31, 31, 34)); tile.setPixel(0, 1, qRgb(31, 31, 34));
            QBrush b(tile);
            b.setTransform(QTransform::fromScale(cell, cell));
            cp.fillRect(QRectF(0, 0, W, H), b);
            QLinearGradient shade(0, H * 0.075, 0, H * 0.925);
            shade.setColorAt(0, QColor(40, 60, 110, 70));    // a hint of the blue band at the top
            shade.setColorAt(0.25, QColor(0, 0, 0, 0));
            shade.setColorAt(1, QColor(0, 0, 0, 40));
            cp.fillRect(QRectF(0, 0, W, H), shade);
        }
        p.save();
        p.fillPath(area, QBrush(checkerCache));
        p.restore();
    };
    const QPen borderPen(QColor(248, 248, 248), std::max(2.0, 2.4 * sy), Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
    // the panel runs from the top white line to a matching bottom one; the characters stand in
    // it at full length (the message box covers their legs when it's up, as in the game)
    const qreal topY = H * 0.075, bottomY = H * 0.925, tipY = (topY + bottomY) / 2, panelBottom = bottomY;
    (void)lineY;
    if (alone == 2) { paintRival(p, winW, winH); return; }   // Hugh: our own red screen
    if (alone >= 0)
    {
        // one character: a full-width checkered panel between the white lines, the character in the middle
        QPainterPath panel;
        panel.addRect(QRectF(0, topY, W, bottomY - topY));
        checker(panel, false);
        p.setPen(borderPen);
        p.drawLine(QPointF(0, topY), QPointF(W, topY));
        p.drawLine(QPointF(0, bottomY), QPointF(W, bottomY));
        const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
        // Nate / Rosa: the game's own intro picture (a still); Hugh: his battle sprite's intro
        const QImage* img = alone <= 1 && !introArt[alone].isNull() ? &introArt[alone]
                          : trainerFrame(alone, playAlone.elapsed(alone, now), now);
        if (img)
        {
            // the whole figure (the ROM's battle sprite, 2026-12-02: was a bust of official art),
            // ~70% of the height from just under the top line, whole device pixels per DS pixel;
            // its battle intro plays once on entry, then it stands; the message box covers the feet
            const int k = std::max(1, int(std::lround(H * 0.70 * dpr / img->height())));
            p.save();
            p.setClipRect(QRectF(0, 0, W, bottomY));
            // (the intro picture is a tall full figure: its hair just under the top line)
            const qreal y = img == &introArt[alone] ? topY + H * 0.02 : H * 0.10;
            DrawSprite(p, *img, QPointF(W / 2 - img->width() * k / dpr / 2, y), k, dpr);
            p.restore();
        }
        return;
    }
    // the two panels and their chevron frames (mirrored), the grey line behind the busts
    const qreal split = genderSplit;
    // x of a point `f` in from the left (side 0) or the right (side 1), the frame shapes measured
    // from where the sides meet (the game's: corner 14.5%, tip 2.3%, lower end 9.5% of the width)
    auto sideX = [&](int side, qreal fromMiddle) { return side == 0 ? W * (split - fromMiddle) : W * (split + fromMiddle); };
    QPainterPath panelPath[2];
    for (int side = 0; side < 2; side++)
    {
        auto X = [&](qreal f) { return f == 0 ? (side == 0 ? 0.0 : W) : sideX(side, 0.5 - f); };
        QPolygonF panel;
        panel << QPointF(X(0), topY) << QPointF(X(0.355), topY) << QPointF(X(0.477), tipY)
              << QPointF(X(0.355), panelBottom) << QPointF(X(0), panelBottom);
        QPainterPath area;
        area.addPolygon(panel);
        area.closeSubpath();
        panelPath[side] = area;
        checker(area, false);
    }
    for (int side = 0; side < 2; side++)
    {
        auto X = [&](qreal f) { return f == 0 ? (side == 0 ? 0.0 : W) : sideX(side, 0.5 - f); };
        // a full border: along the top, in to the tip, back out and along the bottom
        QPolygonF frame;
        frame << QPointF(X(0), topY) << QPointF(X(0.355), topY) << QPointF(X(0.477), tipY)
              << QPointF(X(0.355), bottomY) << QPointF(X(0), bottomY);
        QPen pen = borderPen;
        // (the picked side's frame in its player's colour: the Duo look the lead picked)
        const bool pickedSide = !in.pre && side == in.sel;
        if (pickedSide) pen.setColor(MenuStyle::ForPlayer(side == 1).you);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(frame);
    }

    // the characters: their battle sprites, pixel-sharp at whole device pixels per DS pixel at
    // rest; the grow / shrink is a timed tween drawn smoothly at fractional sizes (2026-12-03:
    // stepping by whole pixels made it snap on a phone, where a step is a third bigger)
    qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    auto easeOut = [](double t) { t = std::clamp(t, 0.0, 1.0); return 1 - (1 - t) * (1 - t) * (1 - t); };
    // a size in device pixels per picture pixel within 6% of a whole number is drawn at that
    // number (pixel-sharp); applied to both ends of the tween, so it lands with no jump
    auto snapK = [](double k) { const double n = std::max(1.0, std::round(k)); return std::fabs(n - k) <= 0.06 * k ? n : k; };
    // the picked one plays its battle intro once (on a switch, or when the screen shows), then
    // stands on its last frame; the other stands (2026-12-02)
    const long long pickedMs = playGender.elapsed(in.pre ? -1 : in.sel, now);
    for (int i = 0; i < 2; i++)
    {
        // the game's own intro picture when the ROM has it (a still, as in the game), else the
        // battle sprite playing its intro
        const QImage* img = !introArt[i].isNull() ? &introArt[i] : trainerFrame(i, !in.pre && i == in.sel ? pickedMs : -1, now);
        if (!img || genderAlpha[i] <= 0.001) continue;
        // the whole figure (the ROM's battle sprite, 2026-12-02: was a bust of official art), 58%
        // of the height (71% once picked) from just under the top line
        const qreal perPx = H * 0.58 / img->height(), top = H * 0.11;
        const qreal h = H * 0.58, w = img->width() * perPx;
        qreal cx = i == 0 ? W * std::min(0.5, split * 0.5) : W * std::max(0.5, split + (1 - split) * 0.5);   // the middle of its side (at most the screen's)
        QRectF base(cx - w / 2, top, w, h);
        // its size now in device pixels per picture pixel: the tween between its two ends
        const double unit = perPx * dpr;
        const double kA = snapK(genderSFrom[i] * unit), kB = snapK(genderSTo[i] * unit);
        const double e = easeOut(double(now - genderSStartMs[i]) / GenderTweenMs);
        const double kf = e >= 1 ? kB : kA + (kB - kA) * e;
        genderSNow[i] = kf / unit;
        genderK[i] = kf;
        const double kRest = snapK(unit);
        const qreal dw = img->width() * kf / dpr, dh = img->height() * kf / dpr;
        // grow around its middle; shrink toward its feet, so it stays standing on the edge of its
        // panel (measured from its resting picture, so the two meet with no jump at rest size)
        const qreal restH = img->height() * kRest / dpr, restMid = base.center().y();
        qreal dy = kf < kRest ? restMid + restH / 2 - dh : restMid - dh / 2;
        if (img == &introArt[i]) dy = std::max(dy, topY + H * 0.015);   // (the tall intro picture: hair under the top line)
        p.save();
        // each stays on its own side: the upper half a little past the middle (the game's busts
        // overlap the frames there), the lower half inside its panel
        qreal over = W * 0.05;
        QPainterPath clip;
        clip.addRect(i == 0 ? QRectF(0, 0, std::min(W, W * split + over), tipY) : QRectF(std::max(0.0, W * split - over), 0, W, tipY));
        clip = clip.united(panelPath[i]);
        p.setRenderHint(QPainter::Antialiasing, false);   // the white border covers the clip's edge; much faster
        p.setClipPath(clip);
        p.setOpacity(genderAlpha[i]);
        if (kf == std::floor(kf))
            DrawSprite(p, *img, QPointF(cx - dw / 2, dy), int(kf), dpr);   // at rest: pixel-sharp
        else
        {
            // mid-tween: the picture blown up by whole pixels to the next size up (kept while the
            // frame and size stay), drawn smoothly down to the exact size: every frame a new size
            const int kc = int(std::ceil(kf));
            if (genderBigKey[i] != img->cacheKey() || genderBigK[i] != kc || genderBig[i].isNull())
            {
                genderBig[i] = img->scaled(img->width() * kc, img->height() * kc, Qt::IgnoreAspectRatio, Qt::FastTransformation);
                genderBigKey[i] = img->cacheKey(); genderBigK[i] = kc;
            }
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            p.drawImage(QRectF(cx - dw / 2, dy, dw, dh), genderBig[i]);
        }
        p.restore();
        if (in.input) introRects.push_back({base, i});
    }
    genderLog.push_back({double(now), genderK[0], genderK[1]});
    if (genderLog.size() > 120) genderLog.pop_front();
}

// --- Hugh's screens (2026-12-03) ----------------------------------------------------------------
// The professor asking his name, his name card and "Hugh? Did I get that right?". The game's own
// screen there is a red checkered strip across the middle with Hugh's 2D sprite, black below:
// stretched to the window it looked awful (the lead, on the phone, 2026-12-03). Ours keeps its
// idea, red and checkered, but fills the window and moves: a deep red gradient with a vignette
// (drawn once per window size), the checker drifting slowly on the diagonal (one small tile,
// offset by whole device pixels), two soft light bands gliding across and a brighter sweep every
// few seconds, the intro's white lines top and bottom over red bands. Hugh (his battle front from
// the ROM, PokeSprite::renderTrainer) stands whole in the middle on a soft shadow, a light behind
// him, his battle intro played once as he slides up and fades in.

namespace
{
// the reds (a rich red under the Duotone pink): top, middle, bottom of the gradient; the bands
const QColor RivalTop(84, 12, 28), RivalMid(158, 28, 44), RivalLow(44, 6, 16);
const QColor RivalBand(196, 40, 58), RivalBandDeep(120, 18, 34);
double EaseOut(double t) { t = std::clamp(t, 0.0, 1.0); return 1 - (1 - t) * (1 - t) * (1 - t); }
}

void TextUI::paintRivalBackdrop(QPainter& p, int winW, int winH, long long now)
{
    const qreal W = winW, H = winH, sy = H / 192.0;
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    const double t = double(now % 3600000) / 1000.0;   // seconds (wraps hourly: no float drift)
    const QSize need(int(std::ceil(W * dpr)), int(std::ceil(H * dpr)));
    if (rivalBase.size() != need || rivalTileDpr != dpr)
    {
        rivalBase = QImage(need, QImage::Format_ARGB32_Premultiplied);
        rivalBase.setDevicePixelRatio(dpr);
        QPainter c(&rivalBase);
        QLinearGradient g(0, 0, 0, H);
        g.setColorAt(0, RivalTop);
        g.setColorAt(0.42, RivalMid);
        g.setColorAt(0.7, QColor(126, 20, 38));
        g.setColorAt(1, RivalLow);
        c.fillRect(QRectF(0, 0, W, H), g);
        QRadialGradient v(QPointF(W / 2, H * 0.46), std::hypot(W, H) * 0.62);
        v.setColorAt(0, QColor(0, 0, 0, 0));
        v.setColorAt(0.55, QColor(0, 0, 0, 0));
        v.setColorAt(1, QColor(16, 0, 6, 190));
        c.fillRect(QRectF(0, 0, W, H), v);
        c.end();
        // the checker: 8 DS-pixel squares (whole device pixels), every other one a little lighter
        const int cell = std::max(2, int(std::lround(8 * sy * dpr)));
        rivalTile = QImage(2 * cell, 2 * cell, QImage::Format_ARGB32_Premultiplied);
        rivalTile.fill(Qt::transparent);
        const QRgb lite = qPremultiply(qRgba(255, 214, 220, 22)), dark = qPremultiply(qRgba(40, 0, 10, 26));
        for (int y = 0; y < 2 * cell; y++)
        {
            QRgb* row = (QRgb*)rivalTile.scanLine(y);
            for (int x = 0; x < 2 * cell; x++) row[x] = ((x < cell) == (y < cell)) ? lite : dark;
        }
        rivalTileDpr = dpr;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.drawImage(QRectF(0, 0, W, H), rivalBase);

    // the checker drifting down-left at ~10 DS pixels a second (whole device pixels: stays crisp)
    {
        const int span = rivalTile.width();
        const int off = int(std::fmod(t * 10 * sy * dpr, double(span)));
        QBrush b(rivalTile);
        QTransform tr;
        tr.scale(1 / dpr, 1 / dpr);
        tr.translate(-off, off);
        b.setTransform(tr);
        p.fillRect(QRectF(0, 0, W, H), b);
    }
    // soft light bands on the diagonal, gliding slowly, and a brighter sweep every 6 s
    {
        const qreal len = std::max(W, H) * 0.9;
        const qreal shift = std::fmod(t * 0.045, 1.0) * len;
        QLinearGradient bands(QPointF(-shift, 0), QPointF(-shift + len * 0.8, len * 0.45));
        bands.setSpread(QGradient::RepeatSpread);
        bands.setColorAt(0, QColor(255, 150, 170, 0));
        bands.setColorAt(0.22, QColor(255, 150, 170, 26));
        bands.setColorAt(0.38, QColor(255, 150, 170, 0));
        bands.setColorAt(0.62, QColor(255, 150, 170, 0));
        bands.setColorAt(0.74, QColor(255, 180, 196, 16));
        bands.setColorAt(0.86, QColor(255, 150, 170, 0));
        bands.setColorAt(1, QColor(255, 150, 170, 0));
        p.fillRect(QRectF(0, 0, W, H), bands);
        const double ph = std::fmod(t, 6.0) / 1.6;   // the sweep crosses in 1.6 s, then rests
        if (ph < 1)
        {
            const qreal x = -W * 0.3 + W * 1.6 * EaseOut(ph);
            QLinearGradient sw(QPointF(x - H * 0.5, 0), QPointF(x + H * 0.15, H * 0.35));
            const int a = int(46 * std::sin(ph * 3.14159265));
            sw.setColorAt(0, QColor(255, 210, 220, 0));
            sw.setColorAt(0.5, QColor(255, 220, 228, a));
            sw.setColorAt(1, QColor(255, 210, 220, 0));
            p.fillRect(QRectF(0, 0, W, H), sw);
        }
    }
    // the bands top and bottom (the intro's look, red here) and the white lines
    const qreal topY = H * 0.075, bottomY = H * 0.925;
    {
        QLinearGradient top(0, 0, 0, topY + H * 0.05);
        top.setColorAt(0, RivalBand);
        top.setColorAt(topY / (topY + H * 0.05), RivalBandDeep);
        top.setColorAt(1, QColor(RivalBandDeep.red(), RivalBandDeep.green(), RivalBandDeep.blue(), 0));
        p.fillRect(QRectF(0, 0, W, topY + H * 0.05), top);
        QLinearGradient bot(0, bottomY - H * 0.05, 0, H);
        bot.setColorAt(0, QColor(RivalBandDeep.red(), RivalBandDeep.green(), RivalBandDeep.blue(), 0));
        bot.setColorAt(H * 0.05 / (H - bottomY + H * 0.05), RivalBandDeep);
        bot.setColorAt(1, RivalBand);
        p.fillRect(QRectF(0, bottomY - H * 0.05, W, H - bottomY + H * 0.05), bot);
        const qreal lw = std::max(2.0, 2.4 * sy);
        p.setPen(QPen(QColor(255, 122, 168, 70), lw * 2.6));   // a pink glow under each line (Duo::Pink)
        p.drawLine(QPointF(0, topY), QPointF(W, topY));
        p.drawLine(QPointF(0, bottomY), QPointF(W, bottomY));
        p.setPen(QPen(QColor(248, 248, 248), lw, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(QPointF(0, topY), QPointF(W, topY));
        p.drawLine(QPointF(0, bottomY), QPointF(W, bottomY));
    }
    p.restore();
}

void TextUI::paintRival(QPainter& p, int winW, int winH)
{
    const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const qreal W = winW, H = winH;
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    paintRivalBackdrop(p, winW, winH, now);
    // his battle intro from when the screen shows (again after a gap: the name card, the confirm)
    const long long ms = playAlone.elapsed(2, now);
    const QImage* img = trainerFrame(2, ms, now);
    rivalSprite = QRectF();
    rivalScale = 0;
    if (!img) return;
    const TrainerAnim& a = trainerAnim[2];
    // feet above the message box (the DS's text window starts at row ~140; his shadow shows),
    // the whole figure at most ~56% of the height: whole device pixels per DS pixel
    const qreal feetY = H * (133.0 / 192.0), maxH = H * 0.55;
    const int k = std::max(1, int(std::floor(maxH * dpr / img->height())));
    const qreal w = img->width() * k / dpr, h = img->height() * k / dpr;
    const qreal footX = W / 2;
    // sliding up and fading in over 0.45 s
    const double e = EaseOut(ms / 450.0);
    const qreal lift = (1 - e) * H * 0.06;
    const qreal left = footX - a.originX * k / dpr, top = feetY - h + lift;
    // a light behind him, and his shadow on the floor (a soft dark ellipse, breathing slowly)
    {
        p.save();
        p.setOpacity(e);
        const QPointF mid(footX, feetY - h * 0.5);
        QRadialGradient glow(mid, h * 0.75);
        glow.setColorAt(0, QColor(255, 196, 206, 70));
        glow.setColorAt(0.5, QColor(255, 140, 160, 26));
        glow.setColorAt(1, QColor(255, 140, 160, 0));
        p.fillRect(QRectF(mid.x() - h, mid.y() - h, 2 * h, 2 * h), glow);
        const double breathe = 1 + 0.04 * std::sin(now / 700.0);
        const qreal sw = std::max(w, h * 0.55) * 0.62 * breathe, sh = h * 0.07;
        QRadialGradient sh_(QPointF(footX, feetY), sw);
        sh_.setColorAt(0, QColor(20, 0, 6, 150));
        sh_.setColorAt(0.6, QColor(20, 0, 6, 70));
        sh_.setColorAt(1, QColor(20, 0, 6, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(sh_);
        p.save();
        p.translate(footX, feetY);
        p.scale(1, sh / sw);
        p.translate(-footX, -feetY);
        p.drawEllipse(QPointF(footX, feetY), sw, sw);
        p.restore();
        p.restore();
    }
    p.save();
    p.setOpacity(e);
    DrawSprite(p, *img, QPointF(left, top), k, dpr);
    p.restore();
    rivalSprite = QRectF(std::round(left * dpr) / dpr, std::round(top * dpr) / dpr, w, h);
    rivalScale = k;
}

// --- the starter choice (Bianca's gift box, psel) ----------------------------------------------
// Found 2026-11-20 from save states 2-6: the screen's work is a procsys.c block whose +0x14 points
// at the psel_graphic.c block and +0x38 at the psel.c block. +0xC step: 4 choosing (Left / Right
// move, A picks), 5-10 the pick animation, 11 "Is this the Pokemon you want?" (A = Yes, B = No:
// back to 4), 12-15 then 1 after Yes, then it closes. +0x224 cursor: 0 Snivy, 1 Tepig, 2 Oshawott.

namespace
{
const u32 PselStep = 0x0C, PselGraphic = 0x14, PselMain = 0x38, PselCursor = 0x224;
const u32 PselChoose = 4, PselAsk = 11, PselNo = 12, PselAfterYes = 14;   // No: 12, 13, 3, then 4
struct StarterInfo { const char* file; const char* name; const char* type; QColor band; };
const StarterInfo Starters[3] = {
    {"snivy", "Snivy", "Grass", QColor(64, 158, 72)},
    {"tepig", "Tepig", "Fire", QColor(220, 96, 44)},
    {"oshawott", "Oshawott", "Water", QColor(48, 112, 214)},
};
// the support gift (src/events/support_gift.py): menu rows "Name - Role", in this order
const StarterInfo Partners[3] = {
    {"scraggy", "Scraggy", "Fighter", QColor(112, 78, 72)},          // Dark / Fighting
    {"mienfoo", "Mienfoo", "Speed control", QColor(200, 150, 60)},   // Fighting
    {"cleffa", "Cleffa", "Redirection", QColor(226, 110, 160)},      // Fairy
};
const char* const PartnerExplain[3] = {"you'd like Scraggy", "you'd like Mienfoo", "you'd like Cleffa"};   // support_gift.py EXPLANATIONS

// The description box: what each one is good for, and the moves it knows when it's received
// (Lv. 5, from the built ROM's learnsets a/0/1/8: the last 4 learned by then)
struct DescMove { const char* name; int type; };
struct MonDesc { const char* tag; const char* text; DescMove moves[4]; };
const MonDesc StarterDesc[3] = {
    {"Grass · fast and sturdy", "Outlasts foes and wears them down. Mud Shot hits Fire-types hard and slows the target.",
     {{"Tackle", 0}, {"Leer", 0}, {"Mud Shot", 4}, {nullptr, 0}}},
    {"Fire · hard hitter", "Strong attacks from the start. Thunder Fang hits Water-types; it becomes a Fire / Fighting-type.",
     {{"Tackle", 0}, {"Tail Whip", 0}, {"Thunder Fang", 12}, {nullptr, 0}}},
    {"Water · all-rounder", "Balanced stats. Icy Wind hits Grass-types and slows both foes: great in Double Battles.",
     {{"Tackle", 0}, {"Tail Whip", 0}, {"Icy Wind", 14}, {nullptr, 0}}},
};
const MonDesc PartnerDesc[3] = {
    {"Fighter · Fake Out + Shed Skin", "Fake Out makes a foe flinch on the first turn, and Shed Skin can shake off a status problem each turn. Payback hits Ghost-types hard. At Lv. 39 it becomes Scrafty.",
     {{"Fake Out", 0}, {"Leer", 0}, {"Low Kick", 1}, {"Payback", 16}}},
    {"Speed control · Fake Out", "Fast. Fake Out makes a foe flinch on the first turn, Rock Tomb slows a foe down, and Detect keeps it safe for a turn. At Lv. 50 it becomes Mienshao.",
     {{"Fake Out", 0}, {"Low Kick", 1}, {"Rock Tomb", 5}, {"Detect", 1}}},
    {"Redirection · Friend Guard", "Follow Me draws attacks away from your partner, and Friend Guard softens the hits your partner takes. Helping Hand powers it up; Sing puts a foe to sleep. At Lv. 10 it becomes Clefairy.",
     {{"Disarming Voice", 17}, {"Follow Me", 0}, {"Helping Hand", 0}, {"Sing", 0}}},
};
const QColor MonTypeColors[18] = {
    QColor(0x9F, 0xA1, 0x9F), QColor(0xFF, 0x80, 0x00), QColor(0x81, 0xB9, 0xEF),
    QColor(0x91, 0x41, 0xCB), QColor(0x91, 0x51, 0x21), QColor(0xAF, 0xA9, 0x81),
    QColor(0x91, 0xA1, 0x19), QColor(0x70, 0x41, 0x70), QColor(0x60, 0xA1, 0xB8),
    QColor(0xE6, 0x28, 0x29), QColor(0x29, 0x80, 0xEF), QColor(0x3F, 0xA1, 0x29),
    QColor(0xFA, 0xC0, 0x00), QColor(0xEF, 0x41, 0x79), QColor(0x3D, 0xCE, 0xF3),
    QColor(0x50, 0x60, 0xE1), QColor(0x62, 0x4D, 0x4E), QColor(0xEF, 0x70, 0xEF)};
}


// "Is this the Pokemon you want?": the game's own Yes / No cursor isn't in its work, so the
// overlay keeps one: Up / Down move it (taken from the game), A sends A for Yes and B for No.
void TextUI::starterInput(u32& mask)
{
    // Y opens / closes the description card (the round button's key), never seen by the game
    const u32 BtnY = 1u << 11;
    if (state.starter.valid)
    {
        const bool y = !(mask & BtnY);
        if (y && !descYHeld && !state.starter.chosen) { descOpen = !descOpen; stateVersion++; }
        descYHeld = y;
        mask |= BtnY;
    }
    else descYHeld = false;
    const u32 pad = mask;
    if (state.starter.valid && state.starter.set == 1)
    {
        // the gift's menu is a list: Left / Right (the panels' direction) move it too; its
        // Yes / No is the game's own menu, so the buttons go to the game as they are
        starterSwapA = false;
        if (state.starter.step == (int)PselChoose)
        {
            if (!(pad & BtnLeft)) mask = (mask | BtnLeft) & ~BtnUp;
            if (!(pad & BtnRight)) mask = (mask | BtnRight) & ~BtnDown;
        }
        starterLastPad = pad;
        return;
    }
    const bool asking = state.starter.valid && state.starter.step == (int)PselAsk;
    if (!asking)
    {
        if (starterYesNo) { starterYesNo = 0; stateVersion++; }
        starterSwapA = false;
        starterLastPad = pad;
        return;
    }
    auto pressed = [&](u32 b) { return !(pad & b) && (starterLastPad & b); };
    if (pressed(BtnUp) || pressed(BtnDown)) { starterYesNo ^= 1; stateVersion++; }
    mask |= BtnUp | BtnDown;
    if (pressed(BtnA)) starterSwapA = starterYesNo == 1;
    if (pad & BtnA) starterSwapA = false;   // released
    if (starterSwapA && !(pad & BtnA)) { mask |= BtnA; mask &= ~BtnB; }
    starterLastPad = pad;
}

// Bianca's support gift (Scraggy / Mienfoo / Cleffa) is a script scene: her offer with a
// list menu, her explanation of the pick, a Yes / No window, "No problem!" back to the menu,
// or the "received" fanfare and her reply. It's drawn as the starter screen (set 1): the menu
// gives the choice and its cursor, her messages the step.
bool TextUI::readPartner(State& s)
{
    auto textOf = [](const Message& m) { QString t; for (const Line& l : m.lines) { for (const Run& r : l) t += r.text; t += ' '; } return t; };
    const Message* msg = s.messages.empty() ? nullptr : &s.messages.back();
    const QString t = msg ? textOf(*msg) : QString();
    bool giftMenu = s.menu.valid && s.menu.items.size() == 3;
    for (int i = 0; giftMenu && i < 3; i++) giftMenu = s.menu.items[i].startsWith(QString(Partners[i].name) + " - ");
    const bool yesNo = s.menu.valid && s.menu.items.size() == 2 && s.menu.items[0].compare("Yes", Qt::CaseInsensitive) == 0 && s.menu.items[1].compare("No", Qt::CaseInsensitive) == 0;
    if (giftMenu) { partnerPhase = 1; partnerSel = std::clamp(s.menu.cursor, 0, 2); }
    else if (partnerPhase)
    {
        int ex = -1, got = -1;
        for (int i = 0; i < 3; i++)
        {
            if (t.contains(PartnerExplain[i])) ex = i;
            if (t.contains(QString("received %1!").arg(Partners[i].name))) got = i;
        }
        // the Yes / No opens under her check ("So you'd like X? Does that sound good?"), so it
        // comes first: tested after the check, the step never got to Yes / No
        if (yesNo && (partnerPhase == 2 || partnerPhase == 3)) partnerPhase = 3;
        else if (ex >= 0) { partnerPhase = 2; partnerSel = ex; }
        else if (t.contains("No problem! Take your time")) partnerPhase = 1;
        // after "received", the game asks for a nickname (support_gift.py, 2026-11-28): the
        // screen steps aside so its question, Yes / No and the name screen show (and the auto
        // A below never answers it)
        else if (t.contains("nickname")) partnerPhase = 0;
        else if (got >= 0) { partnerPhase = 4; partnerSel = got; }
        else if (t.contains("Great pick")) partnerPhase = 0;   // her reply is the game's own dialogue again
        // between two messages nothing is up for a moment: keep the screen
        if (!msg && !s.menu.valid) { if (++partnerIdle > 45) partnerPhase = 0; }
        else partnerIdle = 0;
    }
    // like the starter screen, no game text shows: "<player> received <it>!" is moved on by
    // the overlay (A once printed; the game takes it after the fanfare). After No the menu
    // comes back by itself ("No problem! Take your time." + the menu): nothing to press there
    const bool autoA = msg && msg->more && !s.menu.valid && partnerPhase == 4;
    if (!autoA) partnerAutoA = 0;
    else if (++partnerAutoA >= 8 && presses.empty()) { presses.push_back(BtnA); pressTimer = 0; partnerAutoA = 0; }
    if (!partnerPhase) return false;
    Starter& st = s.starter;
    st = Starter();
    st.valid = true;
    st.set = 1;
    st.sel = partnerSel;
    st.step = partnerPhase == 1 ? (int)PselChoose : partnerPhase == 3 ? (int)PselAsk : (int)PselAsk - 1;
    st.chosen = partnerPhase >= 4;
    if (partnerPhase == 3) st.yesNo = std::clamp(s.menu.cursor, 0, 1);
    return true;
}

void TextUI::loadStarterImages(int set)
{
    syncRomPictures();
    if (starterImgSet == set) return;
    starterImgSet = set;
    for (int i = 0; i < 3; i++)
    {
        starterImg[i] = romMon[set ? 1 : 0][i];   // from the ROM (renderRomPictures)
        const TrainerAnim& a = monAnim[set ? 1 : 0][i];
        starterFrames[i] = a.frames;
        starterDur[i] = a.dur;
        starterTotal[i] = a.total;
        starterSil[i].clear();
        for (const QImage& f : a.frames)
        {
            QImage sil = f.convertToFormat(QImage::Format_ARGB32_Premultiplied);
            QPainter sp(&sil);
            sp.setCompositionMode(QPainter::CompositionMode_SourceIn);
            sp.fillRect(sil.rect(), QColor(12, 12, 16));
            sp.end();
            starterSil[i].push_back(sil);
        }
    }
}

bool TextUI::readStarter(NDS* nds, Starter& st)
{
    st = Starter();
    auto valid = [&](u32 w) {
        return InRAM(w) && HeapBlockUsed(nds, w, "procsys.c") && HeapBlockUsed(nds, Rd32(nds, w + PselGraphic), "psel_graphic.c")
            && HeapBlockUsed(nds, Rd32(nds, w + PselMain), "psel.c");
    };
    if (!(pselWork && valid(pselWork)))
    {
        pselWork = 0;
        for (u32 g : pselGraphics)
        {
            if (!HeapBlockUsed(nds, g, "psel_graphic.c")) continue;
            for (u32 a = 0x02200000; a < 0x023F0000 && !pselWork; a += 4)
                if (Rd32(nds, a + PselGraphic) == g && valid(a)) pselWork = a;
            if (pselWork) break;
        }
        if (!pselWork) { pselChosen = pselBacking = false; pselOpening = false; return false; }
    }
    st.step = (int)Rd32(nds, pselWork + PselStep);
    u32 sel = Rd32(nds, pselWork + PselCursor);
    st.sel = sel <= 2 ? (int)sel : 0;
    // after the question the game goes on through steps 12, 13 and 3 back to 4 (No) or through
    // 14, 15, 16, 0 and 1 (Yes; it shows the chosen one and fades to white in step 1)
    if (st.step == (int)PselNo || st.step == (int)PselNo + 1) pselBacking = true;
    if (st.step >= (int)PselAfterYes && st.step < 0x40) { pselChosen = true; pselBacking = false; }
    if (st.step == (int)PselChoose) pselChosen = pselBacking = false;
    st.chosen = pselChosen;
    pselOpening = st.step < (int)PselChoose && !pselChosen && !pselBacking;
    // steps 0-3 before the first choice are the game's own opening (Bianca holds out the box
    // and opens it, on the bottom screen): those stay the game's. The overlay is the choice
    // (4), the pick (5-10), the question (11), the way back after No (drawn as the choice, so
    // the panels slide straight back) and everything after Yes (the chosen one alone, faded
    // to white with the game's own fade, so the map fades in from white after it)
    if (pselBacking) st.step = (int)PselChoose;
    else if (pselChosen) st.step = (int)PselAsk - 1;
    else if (st.step < (int)PselChoose || st.step > (int)PselAsk) return false;
    // the game's fade (master brightness of the top screen's engine: mode 1 = to white, 2 = to black)
    const IronFx::Fade fade = IronFx::TopFade(nds);
    st.white = fade.white;
    st.black = fade.black;
    st.valid = true;
    return true;
}

void TextUI::paintStarter(QPainter& p, int winW, int winH)
{
    const Starter& st = state.starter;
    const qreal W = winW, H = winH, sy = H / 192.0;
    if (!fontTried && !fontDir.empty())
    {
        fontTried = true;
        PanelStyle::LoadGameFont(QString::fromStdString(fontDir));
        fontFamily = PanelStyle::GameFontFamily();
    }
    p.setRenderHint(QPainter::TextAntialiasing, fontFamily.isEmpty());
    // the pictures: their battle sprites, rendered from the ROM (renderRomPictures)
    loadStarterImages(st.set);
    const StarterInfo* set = st.set ? Partners : Starters;

    const bool pre = st.step < (int)PselChoose && !st.chosen;
    const bool choosing = st.step == (int)PselChoose;
    const bool confirming = !pre && !choosing;   // the pick animation, the question, after Yes
    // the description card (below): its button shows while choosing and asking, the card while open
    const bool cardBtnOn = !pre && !st.chosen && st.msg.empty();
    const bool cardOn = cardBtnOn && descOpen;

    // targets: while choosing the picked one's panel widens and it grows, the others shrink to
    // silhouettes; once picked its panel fills the screen and the others slide off
    double tW[3], tS[3], tA[3];
    for (int i = 0; i < 3; i++)
    {
        bool on = i == st.sel;
        tW[i] = pre ? 1.0 : choosing ? (on ? 1.8 : 0.6) : (on ? 1.0 : 0.0);
        tS[i] = pre ? 1.0 : choosing ? (on ? 1.12 : 0.86) : (on ? 1.2 : 0.8);
        tA[i] = pre ? 1.0 : choosing ? (on ? 1.0 : 0.0) : (on ? 1.0 : 0.0);   // 0 = silhouette while choosing
    }
    const QColor tc = pre ? QColor(34, 88, 170) : set[st.sel].band;
    const double tT[3] = {double(tc.red()), double(tc.green()), double(tc.blue())};
    long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    bool first = starterLastMs == 0;
    long long dt = first ? 0 : std::min<long long>(now - starterLastMs, 33);
    starterLastMs = now;
    double k = first ? 1.0 : 1.0 - std::exp(-dt / 45.0), kt = first ? 1.0 : 1.0 - std::exp(-dt / 90.0);
    bool moving = false;
    auto ease = [&](double& v, double t, double kk, double eps) { v += (t - v) * kk; if (std::fabs(t - v) < eps) v = t; moving |= v != t; };
    for (int i = 0; i < 3; i++)
    {
        ease(starterW[i], tW[i], k, 0.0005);
        ease(starterScale[i], tS[i], k, 0.0008);
        ease(starterAlpha[i], tA[i], k, 0.004);
        ease(starterTint[i], tT[i], kt, 0.4);
    }
    ease(descRoom, cardOn ? 1.0 : 0.0, k, 0.002);
    // confirmed (Yes): the picked one hops and wiggles for a moment, happy to come along
    if (!st.chosen) happyStartMs = 0;
    else if (!happyStartMs) happyStartMs = now;
    const double happyT = happyStartMs ? (now - happyStartMs) / 1000.0 : 1e9;
    const bool happy = happyT < HappySecs;
    starterAnimating = moving || happy;
    // the idle loops' clock (1/60 s steps from when the screen opened); each Pokemon a little out
    // of step with the others, so the three don't bob together. starterNextMs = the next frame
    // change of any of them (version() asks for a redraw then, not every frame)
    if (first || starterLoopMs == 0) starterLoopMs = now;
    const long long loopT = (now - starterLoopMs) * 60 / 1000;
    int loopFrame[3] = {0, 0, 0};
    long long nextStep = LLONG_MAX;
    for (int i = 0; i < 3; i++)
    {
        if (starterFrames[i].size() < 2 || starterTotal[i] <= 0) continue;
        const long long t = (loopT + i * 23) % starterTotal[i];
        long long r = t;
        int f = int(starterDur[i].size()) - 1;
        long long left = 1;
        for (size_t j = 0; j < starterDur[i].size(); j++)
        {
            if (r < starterDur[i][j]) { f = int(j); left = starterDur[i][j] - r; break; }
            r -= starterDur[i][j];
        }
        loopFrame[i] = std::clamp(f, 0, int(starterFrames[i].size()) - 1);
        nextStep = std::min(nextStep, loopT + left);
    }
    starterNextMs = nextStep == LLONG_MAX ? 0 : starterLoopMs + (nextStep * 1000 + 59) / 60;
    const QColor bandHi = QColor((int)starterTint[0], (int)starterTint[1], (int)starterTint[2]);
    const QColor bandMid = bandHi.darker(122);

    // backdrop and the bands (the type's colour), as on the boy / girl screen
    p.fillRect(QRectF(0, 0, W, H), QColor(26, 26, 28));
    QLinearGradient band(0, 0, 0, H * 0.16);
    band.setColorAt(0, bandHi); band.setColorAt(0.45, bandMid); band.setColorAt(1, QColor(26, 26, 28));
    p.fillRect(QRectF(0, 0, W, H * 0.16), band);
    QLinearGradient band2(0, H * 0.84, 0, H);
    band2.setColorAt(0, QColor(26, 26, 28)); band2.setColorAt(0.55, bandMid); band2.setColorAt(1, bandHi);
    p.fillRect(QRectF(0, H * 0.84, W, H * 0.16), band2);

    // the checkered pattern, drawn once per window size (shared with the boy / girl screen)
    const qreal cell = 8 * sy;
    qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    QSize need(int(W * dpr), int(H * dpr));
    if (checkerCache.size() != need)
    {
        checkerCache = QImage(need, QImage::Format_ARGB32_Premultiplied);
        checkerCache.setDevicePixelRatio(dpr);
        QPainter cp(&checkerCache);
        QImage tile(2, 2, QImage::Format_RGB32);
        tile.setPixel(0, 0, qRgb(37, 37, 40)); tile.setPixel(1, 1, qRgb(37, 37, 40));
        tile.setPixel(1, 0, qRgb(31, 31, 34)); tile.setPixel(0, 1, qRgb(31, 31, 34));
        QBrush b(tile);
        b.setTransform(QTransform::fromScale(cell, cell));
        cp.fillRect(QRectF(0, 0, W, H), b);
        QLinearGradient shade(0, H * 0.075, 0, H * 0.925);
        shade.setColorAt(0, QColor(40, 60, 110, 70));
        shade.setColorAt(0.25, QColor(0, 0, 0, 0));
        shade.setColorAt(1, QColor(0, 0, 0, 40));
        cp.fillRect(QRectF(0, 0, W, H), shade);
    }

    // the pictures: each loop's current frame at 1x and its dark silhouette (the game shows the
    // ones not picked as silhouettes), scaled as they're drawn with sharp pixels
    const qreal topY = H * 0.075, bottomY = H * 0.925, panelH = bottomY - topY;

    // three slanted panels across the screen; the widths follow starterW
    const qreal lean = H * 0.10, gap = std::max<qreal>(4, W * 0.012);
    const double sumW = starterW[0] + starterW[1] + starterW[2];
    // laid out in the safe area (on a phone the on-screen controls cover the window's sides, so
    // the outer panels would be out of reach); the outer ones still reach the window's edges
    const QRectF safeArea = safeRect.isEmpty() ? QRectF(0, 0, W, H) : safeRect;
    // (the open description card takes the left of the safe area, the panels the rest)
    const qreal cardW = safeArea.width() * 0.42 * descRoom;
    const qreal span = safeArea.width() - cardW + lean;   // the slant needs a little more than the width
    qreal x = safeArea.left() + cardW - lean * 0.5;
    const QPen borderPen(QColor(248, 248, 248), std::max(2.0, 2.4 * sy), Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
    for (int i = 0; i < 3; i++)
    {
        qreal w = span * starterW[i] / sumW;
        qreal l = x, r = x + w;
        x = r;
        if (i > 0) l += gap / 2;
        if (i < 2) r -= gap / 2;
        const qreal tapL = l, tapR = r;   // the tap area: the panel's middle strip within the safe area
        if (i == 0) l = std::min(l, qreal(0)) - lean * 2;
        if (i == 2) r = std::max(r, W) + lean * 2;
        if (r - l < 3) continue;
        QPainterPath panel;
        panel.moveTo(l + lean, topY);
        panel.lineTo(r + lean, topY);
        panel.lineTo(r, bottomY);
        panel.lineTo(l, bottomY);
        panel.closeSubpath();
        p.fillPath(panel, QBrush(checkerCache));
        // the Pokemon, centred in its panel
        static const QImage none;
        const QImage& img = starterFrames[i].empty() ? none : starterFrames[i][loopFrame[i]];
        const QImage& sil = starterSil[i].empty() ? none : starterSil[i][loopFrame[i]];
        if (!img.isNull())
        {
            // (the ROM's battle sprite, cropped tight: 60% of the panel; the official art it replaced
            // had a margin and took 74%)
            qreal h = panelH * 0.60 * starterScale[i], iw = h * img.width() / img.height();
            // (with the card open the left panel reaches behind the card to the window's edge, so it's
            // centred on the part beside the card, eased with the card)
            const qreal cl = (i == 0 && cardW > 0) ? l + (tapL - l) * descRoom : l;
            qreal cx = (cl + r) / 2 + lean * 0.45, cy = topY + panelH * 0.46;
            p.save();
            p.setClipPath(panel);
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);   // pixel art: sharp pixels
            // a silhouette fades into the colour picture as it's picked
            const qreal a = starterAlpha[i];
            QRectF dst(cx - iw / 2, cy - h / 2, iw, h);
            if (happy && i == st.sel)
            {
                // three quick hops with a side-to-side wiggle, dying away
                const double fade = 1.0 - happyT / HappySecs;
                const double hop = std::fabs(std::sin(happyT * M_PI * 3.0 / HappySecs)) * h * 0.07 * fade;
                const double tilt = std::sin(happyT * 2 * M_PI * 5.0) * 7.0 * fade;
                p.translate(cx, cy + h / 2 - hop);   // tilt about its feet
                p.rotate(tilt);
                p.translate(-cx, -(cy + h / 2));
            }
            if (pre || a >= 0.999) p.drawImage(dst, img);
            else
            {
                p.setOpacity(0.85);
                p.drawImage(dst, sil);
                p.setOpacity(a);
                p.drawImage(dst, img);
            }
            p.restore();
        }
        p.setPen(borderPen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(panel);
        // tap area: the panel's middle strip (its slanted edges' midpoints), so the wide picked
        // panel's bounding box doesn't cover its neighbours
        starterRects.push_back({QRectF(tapL + lean * 0.5, topY, tapR - tapL, panelH).intersected(QRectF(safeArea.left(), topY, safeArea.width(), panelH)), i});
    }

    // the caption bar (as the game's: "The Grass-type Pokemon / Snivy"), kept clear of the
    // on-screen controls; then the question with Yes / No
    const QRectF sr = safeRect.isEmpty() ? QRectF(0, 0, W, H) : safeRect;
    const qreal s = panelScale(int(sr.height()));
    const int unit = std::max(1, int(s + 0.5));
    QFont big = pixelFont(unit), small = pixelFont(std::max(1, unit * 3 / 4));
    const qreal barH = 34 * s, barY = std::min(bottomY, sr.bottom()) - barH - 6 * s;
    QRectF bar(sr.left() + 8 * s, barY, sr.width() - 16 * s, barH);
    auto shadowText = [&](const QRectF& r, int align, const QString& t, const QColor& c = QColor(248, 248, 248)) {
        p.setPen(QColor(0, 0, 0, 160));
        p.drawText(r.translated(std::max(1.0, s * 0.8), std::max(1.0, s * 0.8)), align, t);
        p.setPen(c);
        p.drawText(r, align, t);
    };
    QPainterPath bp;
    bp.addRoundedRect(bar, 7 * s, 7 * s);
    p.fillPath(bp, QColor(10, 10, 14, 190));
    const StarterInfo& info = set[st.sel];
    // the gift: Bianca's message in a speech box above the bar
    if (st.set == 1 && !st.msg.empty() && st.step != (int)PselAsk)
    {
        QFontMetricsF mfm(big);
        const qreal lineH = 16 * s, boxH = lineH * 2 + 12 * s;
        QRectF box(bar.left(), bar.top() - 6 * s - boxH, bar.width(), boxH);
        QPainterPath mp;
        mp.addRoundedRect(box, 7 * s, 7 * s);
        p.fillPath(mp, QColor(250, 250, 252, 245));
        p.setPen(QPen(info.band, std::max(1.5, 1.4 * s)));
        p.drawPath(mp);
        p.setFont(big);
        qreal y = box.top() + 6 * s;
        for (size_t li = 0; li < st.msg.size() && li < 2; li++, y += lineH)
            paintLine(p, st.msg[li], QPointF(box.left() + 12 * s, y + (lineH + mfm.ascent() - mfm.descent()) / 2));
        if (st.more)
        {
            const qreal a = 5 * s;
            QPointF c(box.right() - 14 * s, box.bottom() - 9 * s);
            QPainterPath tri;
            tri.moveTo(c + QPointF(-a, -a * 0.6)); tri.lineTo(c + QPointF(a, -a * 0.6)); tri.lineTo(c + QPointF(0, a * 0.6)); tri.closeSubpath();
            p.fillPath(tri, info.band);
        }
    }
    // The description card (2026-12-05: the lead picked "B" of three in-game mock-ups, then asked
    // for it folded behind a round button). A round button top left with a little monster on it
    // (tap it, or Y) opens it: the card grows out of the button as an opening circle, a dark sheet
    // from off the left edge to a slant parallel to the panels', and the panels move right to make
    // room (cardW above), so nothing ever covers the Pokemon. The button stays where it is (it
    // closes the card again). The card: what it's good for, its evolutions (pictures from the ROM,
    // how each is reached), the moves it knows at Lv. 5 and the next ones it learns (the ROM's
    // learnset; renderRomPictures). When the pick changes the old contents fade out (FadeOut ms),
    // then the new in (FadeIn ms), by the clock, so it looks the same whatever the paint rate (a
    // headless test window paints only for its pictures). Not once it's been received.
    const int want = cardBtnOn ? (st.set ? 4 : 0) + st.sel : -1;
    const long long nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (want != descShown)
    {
        // (the first card of a screen, or back from Yes / No: no fade out, it just fades in)
        descPrev = (descShown >= 0 && want >= 0) ? descShown : -1;
        descShown = want;
        descChangeMs = nowMs;
    }
    const qreal FadeOut = 110, FadeIn = 170;
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    const bool phoneUi = true;
#else
    static const bool phoneUi = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
#endif
    const qreal br = 15 * s;   // the button's radius
    const QPointF btnC(safeArea.left() + 14 * s + br, topY + 12 * s + br);
    const qreal cardLeftX = safeArea.left() + safeArea.width() * 0.42 - lean * 0.5 - gap / 2;   // the sheet's slanted edge, bottom
    const QRectF cardBox(safeArea.left() + 14 * s, topY + 12 * s, cardLeftX - safeArea.left() - 26 * s, bar.top() - 8 * s - (topY + 12 * s));
    // the circle the card opens in: from the button to the sheet's farthest corner
    QPainterPath reveal;
    {
        qreal farthest = 0;   // (not "far": a macro in Windows' headers)
        for (const QPointF& c : {QPointF(cardLeftX + lean, topY), QPointF(cardLeftX, bottomY), QPointF(-lean * 2, bottomY), QPointF(-lean * 2, topY)})
            farthest = std::max(farthest, std::hypot(c.x() - btnC.x(), c.y() - btnC.y()));
        const qreal rr = std::max<qreal>(br, farthest * descRoom);
        reveal.addEllipse(btnC, rr, rr);
    }
    const int shownNow = descShown >= 0 ? descShown : descPrev;
    const QColor cardBand = shownNow >= 0 ? (shownNow / 4 ? Partners : Starters)[shownNow % 4].band : info.band;
    auto drawCardBack = [&]()
    {
        if (descRoom <= 0.01) return;
        p.save();
        p.setClipPath(reveal);
        QPainterPath sheet;
        sheet.moveTo(-lean * 2, topY);
        sheet.lineTo(cardLeftX + lean, topY);
        sheet.lineTo(cardLeftX, bottomY);
        sheet.lineTo(-lean * 2, bottomY);
        sheet.closeSubpath();
        QLinearGradient g(0, topY, 0, bottomY);
        g.setColorAt(0, QColor(18, 20, 28, 246));
        g.setColorAt(1, QColor(10, 11, 16, 246));
        p.fillPath(sheet, g);
        // a stripe in the type's colour inside the slanted edge, then the panels' white border
        const qreal sw = 4 * s;
        QPainterPath stripe;
        stripe.moveTo(cardLeftX + lean - sw * 2.2, topY);
        stripe.lineTo(cardLeftX + lean - sw * 1.2, topY);
        stripe.lineTo(cardLeftX - sw * 1.2, bottomY);
        stripe.lineTo(cardLeftX - sw * 2.2, bottomY);
        stripe.closeSubpath();
        p.fillPath(stripe, cardBand);
        p.setPen(borderPen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(sheet);
        p.restore();
    };
    // how a stage is reached (the game's evolution methods; tools/species/evolutions.py)
    auto howText = [&](int method, int param) -> QString {
        if (method == 4) return QString("Lv. %1").arg(param);
        if (method >= 1 && method <= 3) return "Friendship";
        if (method == 8 || method == 19 || method == 20)
        {
            const std::optional<Item> it = itemOf(param);
            return it ? it->name : QString("An item");
        }
        if (method == 5 || method == 6) return "Trade";
        return "Special";
    };
    auto moveOf = [&](int id) -> std::pair<QString, int> {
        GameData::MoveInfo mi;
        return GameData::Move(id, mi) ? std::pair<QString, int>{mi.name, mi.type} : std::pair<QString, int>{QString("Move %1").arg(id), 0};
    };
    auto drawCard = [&](int which, qreal alpha)
    {
        if (which < 0 || alpha <= 0.01 || descRoom <= 0.01) return;
        const MonDesc& d = (which / 4 ? PartnerDesc : StarterDesc)[which % 4];
        const StarterInfo& in = (which / 4 ? Partners : Starters)[which % 4];
        const MonMore& more = monMore[which / 4][which % 4];
        p.save();
        p.setClipPath(reveal);
        p.setOpacity(alpha * std::min<qreal>(1, descRoom * 1.6));
        const qreal pad = 6 * s;
        const QRectF R = cardBox.adjusted(pad, 0, -pad, -pad);
        const QFont titleF = pixelFont(unit), textF = pixelFont(std::max(1, int(s * 0.66)));
        QFontMetricsF tfm(titleF), sfm(textF);
        const QString tag = QString::fromUtf8(d.tag);
        const QString title = tag.section(QString::fromUtf8(" · "), 0, 0), sub = tag.section(QString::fromUtf8(" · "), 1);
        // the title and its line beside the button
        const qreal hx = btnC.x() + br + 8 * s;
        const QRectF head(hx, btnC.y() - br, R.right() - hx, 2 * br);
        const qreal headH = tfm.height() + (sub.isEmpty() ? 0 : sfm.height());
        qreal y = head.center().y() - headH / 2;
        p.setFont(titleF);
        shadowText(QRectF(head.left(), y, head.width(), tfm.height()), Qt::AlignLeft | Qt::AlignVCenter, title, in.band.lighter(165));
        y += tfm.height();
        if (!sub.isEmpty())
        {
            p.setFont(textF);
            shadowText(QRectF(head.left(), y, head.width(), sfm.height()), Qt::AlignLeft | Qt::AlignVCenter, sub, QColor(170, 176, 196));
        }
        y = std::max(head.bottom(), y + sfm.height()) + 6 * s;
        p.setPen(QPen(QColor(255, 255, 255, 40), std::max(1.0, s * 0.7)));
        p.drawLine(QPointF(R.left(), y), QPointF(R.right(), y));
        y += 6 * s;
        // the moves: the 4 known at Lv. 5 (the last 4 learned by then; the hand-written list
        // without a ROM) and the next ones it learns
        std::vector<std::pair<QString, int>> nowMoves;
        std::vector<std::tuple<int, QString, int>> later;
        if (!more.learn.empty())
        {
            std::vector<int> ids;
            for (const auto& [lv, mv] : more.learn)
                if (lv <= 5) { ids.erase(std::remove(ids.begin(), ids.end(), mv), ids.end()); ids.push_back(mv); }
                else if (std::find(ids.begin(), ids.end(), mv) == ids.end()) { auto [n, t] = moveOf(mv); later.push_back({lv, n, t}); }
            if (ids.size() > 4) ids.erase(ids.begin(), ids.end() - 4);
            for (int mv : ids) nowMoves.push_back(moveOf(mv));
        }
        else
            for (const DescMove& m : d.moves) if (m.name) nowMoves.push_back({QString::fromUtf8(m.name), m.type});
        // the text (the evolution sentence goes: the row below shows it), every move it names
        // in that move's type colour
        QString plain = QString::fromUtf8(d.text);
        plain.remove(QRegularExpression("\\s*At Lv\\. \\d+ it becomes [^.]+\\."));
        std::vector<std::pair<QString, int>> named = nowMoves;
        for (const DescMove& m : d.moves) if (m.name) named.push_back({QString::fromUtf8(m.name), m.type});
        QString html = plain.toHtmlEscaped();
        for (const auto& nm : named)
            html.replace(QRegularExpression("\\b" + QRegularExpression::escape(nm.first) + "\\b(?![^<]*</span>)"),
                         QString("<span style=\"color:%1\">%2</span>").arg((nm.second == 0 ? QColor(214, 204, 140) : MonTypeColors[nm.second % 18].lighter(135)).name()).arg(nm.first));   // Normal: khaki (its grey reads as white)
        QTextDocument doc, shade;
        for (QTextDocument* dd : {&doc, &shade}) { dd->setDefaultFont(textF); dd->setDocumentMargin(0); dd->setTextWidth(R.width()); }
        doc.setHtml(html);
        shade.setPlainText(plain);
        auto drawDoc = [&](QTextDocument& dd, const QColor& c, qreal off) {
            p.save();
            p.translate(R.left() + off, y + off);
            QAbstractTextDocumentLayout::PaintContext ctx;
            ctx.palette.setColor(QPalette::Text, c);
            dd.documentLayout()->draw(&p, ctx);
            p.restore();
        };
        drawDoc(shade, QColor(0, 0, 0, 160), std::max(1.0, s * 0.8));
        drawDoc(doc, QColor(232, 234, 240), 0);
        y += doc.size().height() + 8 * s;
        // what's left: the evolution row's pictures get what the move lists don't need
        const qreal labelH = sfm.height() + 3 * s, rowGap = 2.5 * s, rowH = sfm.height() + 2.5 * s;
        const int moveRows = 4;
        const qreal movesNeed = labelH + moveRows * rowH + (moveRows - 1) * rowGap;
        const bool evoRow = more.evo.size() > 1;
        qreal picH = 0;
        if (evoRow) picH = std::clamp<qreal>(R.bottom() - y - movesNeed - labelH - sfm.height() - 10 * s, 0, 44 * s);
        if (evoRow && picH >= 12 * s)
        {
            p.setFont(textF);
            shadowText(QRectF(R.left(), y, R.width(), sfm.height()), Qt::AlignLeft | Qt::AlignVCenter, "Evolves", QColor(150, 156, 176));
            y += labelH;
            const int n = int(more.evo.size());
            const qreal cw = R.width() / n;
            for (int k = 0; k < n; k++)
            {
                const MonStage& stg = more.evo[k];
                const QRectF cell(R.left() + k * cw, y, cw, picH);
                if (!stg.pic.isNull())
                {
                    // whole pixels when it fits, else scaled down to the row
                    const qreal f = std::min<qreal>({picH / stg.pic.height(), (cw - 28 * s) / stg.pic.width(), qreal(std::max(1, int(picH / stg.pic.height())))});
                    const QSizeF sz(stg.pic.width() * f, stg.pic.height() * f);
                    p.save();
                    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
                    if (k > 0) p.setOpacity(p.opacity() * 0.85);
                    p.drawImage(QRectF(cell.center().x() - sz.width() / 2, cell.bottom() - sz.height(), sz.width(), sz.height()), stg.pic);
                    p.restore();
                }
                const QString nm = SpeciesOr(stg.species, QString("#%1").arg(stg.species));
                shadowText(QRectF(cell.left(), cell.bottom() + 2 * s, cw, sfm.height()), Qt::AlignHCenter | Qt::AlignVCenter,
                           sfm.elidedText(nm, Qt::ElideRight, cw - 4 * s), k == 0 ? QColor(248, 248, 250) : QColor(200, 204, 216));
                if (k > 0)
                {
                    // the arrow between two stages, how it's reached above it
                    const QPointF a(cell.left(), cell.center().y() + 4 * s);
                    const qreal aw = 4 * s;
                    QPainterPath tri;
                    tri.moveTo(a + QPointF(-aw * 0.6, -aw)); tri.lineTo(a + QPointF(aw * 0.8, 0)); tri.lineTo(a + QPointF(-aw * 0.6, aw)); tri.closeSubpath();
                    p.fillPath(tri, in.band.lighter(140));
                    shadowText(QRectF(a.x() - cw * 0.5, a.y() - aw - 2 * s - sfm.height(), cw, sfm.height()), Qt::AlignHCenter | Qt::AlignVCenter,
                               howText(stg.method, stg.param), in.band.lighter(165));
                }
            }
            y += picH + sfm.height() + 8 * s;
        }
        // two columns: what it knows now, what it learns next (the level on the right)
        const qreal colGap = 6 * s, colW = (R.width() - colGap) / 2;
        p.setFont(textF);
        shadowText(QRectF(R.left(), y, colW, sfm.height()), Qt::AlignLeft | Qt::AlignVCenter, "Knows at Lv. 5", QColor(150, 156, 176));
        if (!later.empty())
            shadowText(QRectF(R.left() + colW + colGap, y, colW, sfm.height()), Qt::AlignLeft | Qt::AlignVCenter, "Learns next", QColor(150, 156, 176));
        y += labelH;
        const int fit = std::clamp(int((R.bottom() - y + rowGap) / (rowH + rowGap)), 0, moveRows);
        auto pill = [&](const QRectF& row, const QString& name, int type, const QString& right)
        {
            QPainterPath rp;
            rp.addRoundedRect(row, 4 * s, 4 * s);
            const QColor col = name.isEmpty() ? QColor(70, 70, 78) : MonTypeColors[type % 18];
            p.fillPath(rp, QColor(255, 255, 255, 14));
            p.save();
            p.setClipPath(rp);
            QLinearGradient g(row.left(), 0, row.left() + row.width() * 0.7, 0);
            g.setColorAt(0, QColor(col.red(), col.green(), col.blue(), 120));
            g.setColorAt(1, QColor(col.red(), col.green(), col.blue(), 0));
            p.fillRect(row, g);
            p.fillRect(QRectF(row.left(), row.top(), 3 * s, row.height()), col.lighter(115));
            p.restore();
            p.setPen(QPen(QColor(col.red(), col.green(), col.blue(), 150), std::max(1.0, s * 0.8)));
            p.setBrush(Qt::NoBrush);
            p.drawPath(rp);
            const QRectF tr = row.adjusted(8 * s, 0, -5 * s, 0);
            const qreal rw = right.isEmpty() ? 0 : sfm.horizontalAdvance(right) + 4 * s;
            shadowText(tr.adjusted(0, 0, -rw, 0), Qt::AlignLeft | Qt::AlignVCenter,
                       name.isEmpty() ? QString::fromUtf8("—") : sfm.elidedText(name, Qt::ElideRight, tr.width() - rw), QColor(248, 248, 250));
            if (!right.isEmpty()) shadowText(tr, Qt::AlignRight | Qt::AlignVCenter, right, QColor(170, 176, 196));
        };
        for (int r = 0; r < fit; r++)
        {
            const qreal ry = y + r * (rowH + rowGap);
            if (r < int(nowMoves.size())) pill(QRectF(R.left(), ry, colW, rowH), nowMoves[r].first, nowMoves[r].second, QString());
            else pill(QRectF(R.left(), ry, colW, rowH), QString(), 0, QString());
            if (r < int(later.size()))
                pill(QRectF(R.left() + colW + colGap, ry, colW, rowH), std::get<1>(later[r]), std::get<2>(later[r]), QString("Lv. %1").arg(std::get<0>(later[r])));
        }
        p.restore();
    };
    // the button: dark, a ring in the type's colour, a little monster (drawn here: a round body,
    // two pointed ears, big eyes, cheeks, a smile, feet) in that colour; closed, a soft ring
    // pulses out of it now and then so it's found; Y beside it on a computer
    auto drawButton = [&]()
    {
        if (!cardBtnOn) return;
        p.save();
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor band = info.band;
        if (!descOpen)
        {
            const qreal ph = (nowMs % 2400) / 2400.0;
            if (ph < 0.6)
            {
                const qreal q = ph / 0.6;
                p.setPen(QPen(QColor(band.red(), band.green(), band.blue(), int(150 * (1 - q))), std::max(1.5, 1.6 * s)));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(btnC, br * (1 + 0.45 * q), br * (1 + 0.45 * q));
            }
        }
        QRadialGradient bg(btnC - QPointF(br * 0.3, br * 0.4), br * 1.4);
        bg.setColorAt(0, QColor(40, 44, 58, 245));
        bg.setColorAt(1, QColor(14, 15, 21, 245));
        p.setBrush(bg);
        p.setPen(QPen(descOpen ? QColor(248, 248, 248) : band.lighter(130), std::max(1.5, 1.8 * s)));
        p.drawEllipse(btnC, br, br);
        const qreal u = br / 10.0;
        const QPointF c = btnC + QPointF(0, 0.6 * u);
        const QColor body = band.lighter(150), edge = band.darker(170);
        QPainterPath ears;
        ears.moveTo(c + QPointF(-5.6 * u, -1.5 * u)); ears.lineTo(c + QPointF(-5.2 * u, -7.6 * u)); ears.lineTo(c + QPointF(-1.2 * u, -4.2 * u)); ears.closeSubpath();
        ears.moveTo(c + QPointF(5.6 * u, -1.5 * u)); ears.lineTo(c + QPointF(5.2 * u, -7.6 * u)); ears.lineTo(c + QPointF(1.2 * u, -4.2 * u)); ears.closeSubpath();
        QPainterPath mon;
        mon.addRoundedRect(QRectF(c.x() - 6.2 * u, c.y() - 5 * u, 12.4 * u, 10.4 * u), 5.2 * u, 5.2 * u);
        mon.addEllipse(c + QPointF(-3.2 * u, 5.4 * u), 2 * u, 1.3 * u);   // feet
        mon.addEllipse(c + QPointF(3.2 * u, 5.4 * u), 2 * u, 1.3 * u);
        mon = mon.united(ears);
        p.setPen(QPen(edge, std::max(1.0, 0.9 * u)));
        p.setBrush(body);
        p.drawPath(mon);
        p.setPen(Qt::NoPen);
        for (int side : {-1, 1})
        {
            const QPointF e = c + QPointF(side * 2.4 * u, -0.8 * u);
            p.setBrush(QColor(255, 255, 255));
            p.drawEllipse(e, 1.7 * u, 2.0 * u);
            p.setBrush(QColor(28, 30, 40));
            p.drawEllipse(e + QPointF(side * 0.2 * u, 0.4 * u), 1.0 * u, 1.25 * u);
            p.setBrush(QColor(255, 255, 255));
            p.drawEllipse(e + QPointF(side * 0.2 * u - 0.4 * u, -0.2 * u), 0.4 * u, 0.4 * u);
            p.setBrush(QColor(255, 140, 170, 170));
            p.drawEllipse(c + QPointF(side * 4.2 * u, 1.8 * u), 1.1 * u, 0.7 * u);   // cheeks
        }
        QPainterPath smile;
        smile.moveTo(c + QPointF(-1.4 * u, 2.0 * u));
        smile.quadTo(c + QPointF(0, 3.4 * u), c + QPointF(1.4 * u, 2.0 * u));
        p.setPen(QPen(QColor(28, 30, 40), std::max(1.0, 0.7 * u), Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawPath(smile);
        if (!phoneUi && !descOpen)
        {
            // the key, as a small badge on its lower right
            const QPointF kc = btnC + QPointF(br * 0.78, br * 0.78);
            const qreal kr = 6 * s;
            p.setBrush(QColor(248, 248, 248));
            p.setPen(Qt::NoPen);
            p.drawEllipse(kc, kr, kr);
            p.setFont(pixelFont(std::max(1, int(s * 0.66))));
            p.setPen(QColor(20, 22, 30));
            p.drawText(QRectF(kc.x() - kr, kc.y() - kr, 2 * kr, 2 * kr), Qt::AlignCenter, "Y");
        }
        p.restore();
        const qreal hit = br + 6 * s;
        starterRects.push_back({QRectF(btnC.x() - hit, btnC.y() - hit, 2 * hit, 2 * hit), 20});
    };
    drawCardBack();
    {
        const qreal t = qreal(nowMs - descChangeMs);
        const qreal inStart = descPrev >= 0 ? FadeOut : 0;
        if (descPrev >= 0 && t < FadeOut) drawCard(descPrev, 1 - t / FadeOut);
        const qreal kk = std::clamp((t - inStart) / FadeIn, qreal(0), qreal(1));
        drawCard(descShown, kk * kk * (3 - 2 * kk));   // smoothstep
        if ((descShown >= 0 && t < inStart + FadeIn) || (descRoom > 0 && descRoom < 1) || (cardBtnOn && !descOpen))
            starterAnimating = true;   // keep redrawing while it fades, opens or pulses
    }
    drawButton();
    if (st.step == (int)PselAsk)
    {
        p.setFont(big);
        shadowText(bar.adjusted(12 * s, 0, -12 * s, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   st.set ? "Does that sound good to you?" : "Is this the Pokémon you want?");
        // Yes / No above the bar, right
        const qreal bw = 64 * s, bh = 22 * s;
        const MenuStyle::Theme you = MenuStyle::ForPlayer(st.rosa);
        for (int k2 = 0; k2 < 2; k2++)
        {
            QRectF b(bar.right() - bw, bar.top() - (2 - k2) * (bh + 5 * s), bw, bh);
            QPainterPath pp;
            pp.addRoundedRect(b, bh / 2, bh / 2);
            const bool on = k2 == (st.set ? st.yesNo : starterYesNo);
            // the highlighted one in the player's colours (2026-12-03, the lead: "pink for Rosa";
            // MenuStyle::ForPlayer, as the menus and the field's Yes / No): their colour down to a
            // darker tone, the selection ring, text on the accent
            if (on)
            {
                QLinearGradient fill(b.topLeft(), b.bottomLeft());
                fill.setColorAt(0, you.you);
                fill.setColorAt(1, QColor::fromRgbF(you.you.redF() * 0.6, you.you.greenF() * 0.6, you.you.blueF() * 0.6));
                p.fillPath(pp, fill);
                MenuStyle::DrawSelection(p, pp, std::max<qreal>(2.0, 2.0 * s), you, true);
            }
            else
            {
                p.fillPath(pp, QColor(250, 250, 252));
                p.setPen(QPen(QColor(248, 248, 248), std::max(1.5, 1.2 * s)));
                p.drawPath(pp);
            }
            p.setFont(big);
            p.setPen(on ? you.onAccent : TextColor);
            p.drawText(b, Qt::AlignCenter, k2 == 0 ? "Yes" : "No");
            starterRects.push_back({b, 10 + k2});
        }
    }
    else if (pre)
    {
        p.setFont(big);
        shadowText(bar, Qt::AlignCenter, "Choose a Pokémon.");
    }
    else
    {
        // the type in its colour, then the name
        QRectF in = bar.adjusted(12 * s, 2 * s, -12 * s, -2 * s);
        p.setFont(small);
        QFontMetricsF sfm(small);
        QString pre1 = "The ", typeWord = st.set ? QString(info.type) : QString("%1-type").arg(info.type), post = QString::fromUtf8(" Pokémon");
        qreal tw = sfm.horizontalAdvance(pre1 + typeWord + post);
        qreal tx = in.center().x() - tw / 2, ty = in.top(), th = in.height() / 2;
        shadowText(QRectF(tx, ty, tw, th), Qt::AlignLeft | Qt::AlignVCenter, pre1);
        tx += sfm.horizontalAdvance(pre1);
        shadowText(QRectF(tx, ty, tw, th), Qt::AlignLeft | Qt::AlignVCenter, typeWord, info.band.lighter(150));
        tx += sfm.horizontalAdvance(typeWord);
        shadowText(QRectF(tx, ty, tw, th), Qt::AlignLeft | Qt::AlignVCenter, post);
        p.setFont(big);
        shadowText(QRectF(in.left(), in.top() + th, in.width(), th), Qt::AlignCenter, info.name);
        if (choosing)
        {
            p.setFont(small);
            shadowText(in, Qt::AlignRight | Qt::AlignVCenter, "A: choose");   // (Y: the card, on its button)
        }
    }
}

void TextUI::paintNaming(QPainter& p, int winW, int winH)
{
    syncRomPictures();
    const Naming& nm = state.naming;
    // our keyboard is drawn unless the phone's own keyboard was asked for (2026-11-28)
    const bool keys = !kbPhone;
    const qreal margin = std::max<qreal>(6, winH * 0.025);
    qreal s = panelScale(winH);
    if (keys) s = std::min(s, (winH * 0.29 - margin) / 92.0);   // the card keeps the top ~30%: no buttons, the keys have them
    const int unit = std::max(1, int(s + 0.5));
    if (!fullBackdrop && nm.rival)
    {
        const long long nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        paintRivalBackdrop(p, winW, winH, nowMs);
    }
    else if (!fullBackdrop)
    {
        QLinearGradient bg(0, 0, 0, winH);
        bg.setColorAt(0, QColor(40, 84, 150));
        bg.setColorAt(0.4, QColor(22, 28, 44));
        bg.setColorAt(1, QColor(14, 16, 24));
        p.fillRect(QRectF(0, 0, winW, winH), bg);
    }

    // the card: portrait on the left, the name on the right; centred above the phone keyboard
    // when it's up (it covers the lower part of the screen)
    const qreal kbTop = keyboardTop - safeOff.y();
    const qreal availH = (keyboardTop > 0 && kbTop > winH / 4 && kbTop < winH) ? kbTop : winH;
    qreal cw = std::min<qreal>(winW - 20 * s, (nm.species ? 400 : 330) * s),   // (wider for "What do you want to name ...?")
           ch = keys ? 92 * s : std::min<qreal>(availH - 12 * s, 150 * s);
    QRectF card(winW / 2 - cw / 2, keys ? margin : availH / 2 - ch / 2, cw, ch);
    QPainterPath cp;
    cp.addRoundedRect(card, 10 * s, 10 * s);
    p.fillPath(cp, QColor(250, 250, 252, 248));
    p.setPen(QPen(QColor(96, 112, 136), std::max(1.5, 1.2 * s)));
    p.drawPath(cp);

    qreal left = card.left() + 12 * s;
    int who = nm.species ? -1 : nm.rival ? 2 : nm.gender;
    // a Pokemon's nickname: its picture when there is one (the starters, from the ROM)
    const QImage* mon = nullptr;
    if (nm.species)
    {
        static const std::pair<int, const char*> pics[] = {{495, "snivy"}, {498, "tepig"}, {501, "oshawott"}};
        for (int k = 0; k < 3; k++)
            if (pics[k].first == nm.species)
            {
                loadStarterImages(0);
                if (!starterImg[k].isNull()) mon = &starterImg[k];
            }
    }
    if (mon)
    {
        qreal h = ch * 0.8, w = h * mon->width() / mon->height();
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(QRectF(card.left() + 10 * s, card.center().y() - h / 2, w, h), *mon);
        p.restore();
        left = card.left() + w + 20 * s;
    }
    if (who >= 0 && who <= 2)
    {
        // its battle intro once when the card shows, then it stands; whole device pixels per DS pixel
        const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (const QImage* img = trainerFrame(who, playCard.elapsed(who, now), now))
        {
            const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
            // whole, inside the card (2026-12-03: was 112% of its height, the head stuck out over its top)
            const int k = std::max(1, int(std::floor((ch - 10 * s) * dpr / img->height())));
            const qreal w = img->width() * k / dpr, h = img->height() * k / dpr;
            p.save();
            p.setClipPath(cp);
            DrawSprite(p, *img, QPointF(card.left() + 8 * s, card.bottom() - 5 * s - h), k, dpr);
            p.restore();
            left = card.left() + w + 18 * s;
        }
    }
    QFont big = pixelFont(unit), small = pixelFont(std::max(1, unit * 2 / 3)), name = pixelFont(unit * 2);
    qreal right = card.right() - 12 * s;
    const QString title = nm.species ? QString("What do you want to name %1?").arg(SpeciesOr(nm.species, QString("it")))
                        : nm.rival ? QString("What's his name?") : QString("What's your name?");
    {
        // the title in the pixel font, scaled down only if it still doesn't fit
        QFont tf = big;
        qreal tw = QFontMetricsF(tf).horizontalAdvance(title);
        if (tw > right - left) tf.setPixelSize(std::max(8, int(big.pixelSize() * (right - left) / tw)));
        p.setFont(tf);
    }
    p.setPen(TextColor);
    p.drawText(QRectF(left, card.top() + 10 * s, right - left, 18 * s), Qt::AlignLeft | Qt::AlignVCenter, title);

    // the name field, read back from the game, with a caret and the count
    QRectF field(left, card.top() + 34 * s, right - left, 40 * s);
    QPainterPath fp;
    fp.addRoundedRect(field, 6 * s, 6 * s);
    p.fillPath(fp, QColor(236, 242, 252));
    p.setPen(QPen(QColor(40, 104, 224), std::max(1.5, s)));
    p.drawPath(fp);
    QFontMetricsF nfm(name);
    p.setFont(name);
    p.setPen(TextColor);
    QRectF tr = field.adjusted(10 * s, 0, -10 * s, 0);
    p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter, nm.name);
    qreal caretX = tr.left() + nfm.horizontalAdvance(nm.name) + 2 * s;
    if (nm.len < nm.max)
        p.fillRect(QRectF(caretX, field.center().y() - nfm.height() * 0.4, std::max(2.0, 1.5 * s), nfm.height() * 0.8), QColor(40, 104, 224));
    p.setFont(small);
    p.setPen(QColor(120, 128, 146));
    p.drawText(QRectF(left, field.bottom() + 2 * s, right - left, 12 * s), Qt::AlignRight | Qt::AlignVCenter,
               QString("%1 / %2").arg(nm.len).arg(nm.max));
    QString hint;
    if (keys && kbPad) hint = "A type  B delete  L shift  R symbols  START OK";
    else if (keys) hint = PhoneKeys() ? "Tap the keys below" : "Type, or click the keys below";
    else hint = "Type on the keyboard";
    p.drawText(QRectF(left, field.bottom() + 2 * s, right - left, 12 * s), Qt::AlignLeft | Qt::AlignVCenter, hint);
    if (keys)
    {
        // the keyboard: below the card, to the window's foot
        QRectF area(margin, card.bottom() + margin, winW - 2 * margin, winH - card.bottom() - 2 * margin);
        paintKeyboard(p, area);
        return;
    }

    // buttons: Delete, Done
    const char* labels[2] = {"Delete", "Done"};
    qreal bw = (right - left - 8 * s) / 2, bh = 22 * s, by = card.bottom() - bh - 10 * s;
    for (int i = 0; i < 2; i++)
    {
        QRectF b(left + i * (bw + 8 * s), by, bw, bh);
        QPainterPath bp;
        bp.addRoundedRect(b, bh / 2, bh / 2);
        p.fillPath(bp, i == 1 ? QColor(40, 104, 224) : QColor(226, 230, 238));
        p.setFont(big);
        p.setPen(i == 1 ? Qt::white : TextColor);
        p.drawText(b, Qt::AlignCenter, QString(labels[i]) + (i == 0 ? "  ⌫" : "  ↵"));
        namingRects.push_back({b, i});
    }
}

