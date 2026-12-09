/*
    Duotone name keyboard for melonDS (GPL-3.0, same as melonDS).
    See NameKeyboard.h.
*/

#include <algorithm>
#include <climits>
#include <string_view>

#include <QPainterPath>

#include "NameKeyboard.h"
#include "PanelStyle.h"
#include "MenuScreens.h"

using namespace melonDS;

namespace
{
// The game's name screen (docs/EMULATOR_OVERLAYS.md "Name screen"): its bottom-screen keyboard,
// 13 x 5 keys at (24 + 16 col, 41 + 24 row), 15 x 22; buttons at y 160-180: UPPER 24-46,
// lower 48-70, Others 72-94, qwerty 96-118, DELETE 120-174, OK 176-230.
const int NameinSettleFrames = 30;   // tapGame: frames a new name screen is up before taps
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
// game's punctuation and pictures; the bottom row is added by layout
const char16_t* const KbLetterRows[4] = {u"1234567890-", u"qwertyuiop'", u"asdfghjkl,.", u"zxcvbnm⑭⑮"};
// The game's 22 pictures in one list: the full symbols page shows them 11 + 11, the compact
// pictures page 8 / 7 / 7 (both slices of this one string)
constexpr std::u16string_view KbPictures = u"⑴⑵⑶⑷⑸⑯⑱⑲⑰⑳⑹⑺⑻⑼⑽⑾⑿⒀⒁⒄⒂⒃";
constexpr std::u16string_view KbSymbolRows[4] = {u",.:;!?“”‘'⑬", u"()~#%+-*/=･",
                                                 KbPictures.substr(0, 11), KbPictures.substr(11)};
constexpr qreal KbUnits = 11, KbCompactUnits = 10;
// the compact keys (Layout::Compact, the caught screen on a phone; Playwright's mock-up
// build/mockups/caught/PhoneName, 2026-12-08): ten across, three rows, then four function keys.
// One entry per page: its rows, each key's width (units; the rows centred) and the bottom row's
// first two keys: `left` -1 = Shift, 0 = back to the letters; `second` = the page it opens.
// 0 / 1 the letters in ABC order with . - ' ! (capitals on page 0); 2 the digits, the game's
// punctuation, ♂ ♀ (⑭⑮); 3 the pictures (card jxia79ro, opened from page 2).
struct KbCompactPage { std::u16string_view rows[3]; qreal unit; int left, second; };
constexpr std::u16string_view KbCompactLetters[3] = {u"abcdefghij", u"klmnopqrst", u"uvwxyz.-'!"};
constexpr KbCompactPage KbCompactPages[4] = {
    {{KbCompactLetters[0], KbCompactLetters[1], KbCompactLetters[2]}, 1, -1, 2},
    {{KbCompactLetters[0], KbCompactLetters[1], KbCompactLetters[2]}, 1, -1, 2},
    {{u"1234567890", u",:;?“”‘()~", u"#%+*/=･⑬⑭⑮"}, 1, 0, 3},
    {{KbPictures.substr(0, 8), KbPictures.substr(8, 7), KbPictures.substr(15)}, 1.25, 0, 2}};
// pages 0 / 1 are the letters (the symbols' and pictures' pages go back to them)
constexpr bool KbLettersPage(int page) { return page < 2; }

const u32 BtnA = 1 << 0, BtnB = 1 << 1, BtnStart = 1 << 3, BtnRight = 1 << 4, BtnLeft = 1 << 5, BtnUp = 1 << 6,
          BtnDown = 1 << 7, BtnR = 1 << 8, BtnL = 1 << 9, BtnY = 1 << 11;
}  // namespace

QString NameKeyboard::Glyph(char16_t c)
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

bool NameKeyboard::PhoneKeys()
{
#ifdef __ANDROID__
    return true;
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone;
#endif
}

void NameKeyboard::reset()
{
    page = letters = 0;
    sel = 0;
    padOn = phone = compact = false;
    touch.on = false;
    settle = 0;
}

bool NameKeyboard::typeKey(const QString& text, int qtKey)
{
    if (qtKey == Qt::Key_Backspace || qtKey == Qt::Key_Delete) { typed.push_back(Delete); return true; }
    if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) { typed.push_back(OK); return true; }
    bool used = false;
    for (QChar c : text)
        if (c.isPrint())
        {
            if ((int)typed.size() < 32) typed.push_back(c.unicode());
            used = true;
        }
    return used;
}

// Typed characters (a PC / phone keyboard's, our keys') -> taps on the game's own keyboard,
// which checks length and characters itself: the page that has the character first (the page
// shown if it has it), 20 frames for it to change, then the key.
void NameKeyboard::tapGame(int gamePage, std::deque<std::pair<int, int>>& taps)
{
    // A new name screen is found while it still fades in, and its keyboard ignores taps until
    // then: the first key typed at once was lost (the caught screen's phone test, 2026-12-09).
    // reset() starts the count again for each new name screen.
    if (settle < NameinSettleFrames) { settle++; return; }
    if (!taps.empty() || gamePage < 0) return;
    if (pageWait > 0) { pageWait--; return; }   // the keyboard page is still changing
    while (!typed.empty())
    {
        int c = typed.front();
        if (c == Delete) { taps.push_back(TapDelete); typed.pop_front(); return; }
        if (c == OK) { taps.push_back(TapOK); typed.pop_front(); return; }
        int pg = -1, row = -1, col = -1;
        if (!GameKeyFor(GameCode(char32_t(c)), gamePage, pg, row, col)) { typed.pop_front(); continue; }   // no such key: skip
        if (pg != gamePage && pageTries < 3)
        {
            taps.push_back(TapPage[pg]);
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

// (CaughtScreen.h) the caught screen's choice of keys: the controller's key stays where it was
// (the nearest key in the other layout)
void NameKeyboard::setLayout(Layout l)
{
    const bool c = l == Layout::Compact;
    if (c == compact) return;
    const std::vector<Cell> was = layout(page);
    compact = c;
    if (compact) phone = false;              // a phone's nickname: our keys only, never its own keyboard
    else if (page == 3) page = 2;            // (the full symbols page holds the pictures too)
    if (sel >= 0 && sel < (int)was.size())
    {
        const Cell& cell = was[sel];
        const int i = find(layout(page), std::min(cell.row, rows() - 1), (cell.x0 + cell.x1) / 2);
        sel = i >= 0 ? i : 0;
    }
    version++;
}

void NameKeyboard::focusOK(bool padShown)
{
    const std::vector<Cell> cells = layout(page);
    sel = 0;
    for (int i = 0; i < (int)cells.size(); i++)
        if (cells[i].code == OK) sel = i;
    padOn = padShown;
    version++;
}

void NameKeyboard::phoneOff()
{
    if (phone) { phone = false; version++; }
}

void NameKeyboard::shiftRects(QPointF by)
{
    for (auto& c : rects) c.first.translate(by);
}

QRectF NameKeyboard::bounds() const
{
    QRectF r;
    for (const auto& k : rects) r = r.united(k.first);
    return r;
}

bool NameKeyboard::touchDown(int x, int y)
{
    for (const auto& k : rects)
        if (k.first.contains(x, y)) { touch.on = true; touch.code = k.second; version++; return true; }
    return false;
}

bool NameKeyboard::touchMove(int x, int y)
{
    if (!touch.on) return false;
    int code = INT_MIN;   // (off every key: nothing is typed when lifted there)
    for (const auto& k : rects) if (k.first.contains(x, y)) { code = k.second; break; }
    if (code != touch.code) { touch.code = code; version++; }
    return true;
}

bool NameKeyboard::touchUp(int x, int y, int nameLen)
{
    if (!touch.on) return false;
    touch.on = false;
    version++;
    if (x < 0 || y < 0) return true;   // the touch was lost
    for (const auto& k : rects) if (k.first.contains(x, y)) { press(k.second, nameLen); break; }
    return true;
}

// Our keys, laid out on a grid 11 units wide and 5 rows tall: rows 0-3 the page's characters,
// row 4 the function keys. Pages: 0 ABC, 1 abc (QWERTY order, digits on top, Shift + ♂ ♀ in
// row 3), 2 the game's punctuation and pictures (the compact keys: 2 the punctuation, 3 the
// pictures). Codes are the game's (tapGame finds each one's cell on the game's own keyboard).
std::vector<NameKeyboard::Cell> NameKeyboard::layout(int pg) const
{
    std::vector<Cell> v;
    if (compact)
    {
        const KbCompactPage& cp = KbCompactPages[pg];
        for (int r = 0; r < 3; r++)
        {
            const std::u16string_view row = cp.rows[r];
            const qreal x0 = (KbCompactUnits - cp.unit * row.size()) / 2;   // (centred)
            for (int k = 0; k < (int)row.size(); k++)
            {
                char16_t c = row[k];
                if (pg == 0 && c >= 'a' && c <= 'z') c = char16_t(c - 'a' + 'A');
                v.push_back({r, x0 + k * cp.unit, x0 + (k + 1) * cp.unit, c});
            }
        }
        // bottom row, four keys: Shift or the letters; the next page; Space; Delete. No OK (the
        // step's Done) and no phone keyboard (a phone's nickname: our keys only)
        v.push_back({3, 0, 2.5, cp.left < 0 ? Shift : Page - 0});
        v.push_back({3, 2.5, 5, Page - cp.second});
        v.push_back({3, 5, 7.5, ' '});
        v.push_back({3, 7.5, KbCompactUnits, Delete});
        return v;
    }
    if (!KbLettersPage(pg))
    {
        for (int r = 0; r < 4; r++)
            for (int k = 0; k < (int)KbSymbolRows[r].size(); k++) v.push_back({r, qreal(k), qreal(k + 1), KbSymbolRows[r][k]});
    }
    else
    {
        for (int r = 0; r < 4; r++)
        {
            const qreal x0 = r == 3 ? 2 : 0;   // row 3: Shift first
            if (r == 3) v.push_back({3, 0, 2, Shift});
            for (int k = 0; KbLetterRows[r][k]; k++)
            {
                char16_t c = KbLetterRows[r][k];
                if (pg == 0 && c >= 'a' && c <= 'z') c = char16_t(c - 'a' + 'A');
                v.push_back({r, x0 + k, x0 + k + 1, c});
            }
        }
    }
    // bottom row: the other page, the phone's keyboard (Android), Space, Delete, OK
    qreal x = 2;
    v.push_back({4, 0, 2, KbLettersPage(pg) ? Page - 2 : Page - 0});
    if (PhoneKeys()) { v.push_back({4, 2, 3.5, Phone}); x = 3.5; }
    v.push_back({4, x, 6.5, ' '});
    v.push_back({4, 6.5, 8.5, Delete});
    v.push_back({4, 8.5, KbUnits, OK});
    return v;
}

int NameKeyboard::find(const std::vector<Cell>& cells, int row, qreal x) const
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

// One of our keys pressed (touch, mouse or the controller's A); nameLen = the name's length now
void NameKeyboard::press(int code, int nameLen)
{
    int to = -1;
    if (code == Shift) to = page == 0 ? 1 : 0;
    else if (code <= Page) to = Page - code == 0 ? letters : Page - code;
    else if (code == Phone) phone = true;
    else if ((int)typed.size() < 32)
    {
        typed.push_back(code);   // a character, Delete or OK, as tapGame reads them
        // like a phone's keyboard: the first letter a capital, then small letters
        if (page == 0 && code >= 'A' && code <= 'Z' && nameLen == 0 && typed.size() == 1) to = 1;
    }
    if (to >= 0 && to != page)
    {
        // the controller's key stays where it was (the nearest key on the new page)
        std::vector<Cell> was = layout(page), now = layout(to);
        if (sel >= 0 && sel < (int)was.size())
        {
            const Cell& c = was[sel];
            int i = find(now, c.row, (c.x0 + c.x1) / 2);
            sel = i >= 0 ? i : 0;
        }
        page = to;
        if (KbLettersPage(to)) letters = to;
    }
    version++;
}

// The controller on the name screen (emulator thread): the D-pad moves our highlight (held:
// repeats after 18 frames, then every 5), A presses its key, B deletes (held: repeats),
// START = OK, L = Shift, R = the symbols / letters, Y = space. These buttons never reach the
// game meanwhile (its own keyboard cursor would move too).
void NameKeyboard::pad(u32& mask, bool nameUp, int nameLen)
{
    const u32 Pad = BtnUp | BtnDown | BtnLeft | BtnRight;
    const u32 Keys = Pad | BtnA | BtnB | BtnStart | BtnL | BtnR | BtnY;
    u32 now = ~mask & Keys;
    if (!tests.empty())
    {
        if (testTimer < 3) now |= tests.front();
        if (++testTimer >= 6) { tests.pop_front(); testTimer = 0; }
    }
    if (!nameUp || phone) { held = now; holdFrames = 0; return; }
    u32 edge = now & ~held;
    const u32 rep = now & (Pad | BtnB);
    if (rep && rep == (held & (Pad | BtnB)))
    {
        if (++holdFrames >= 18 && (holdFrames - 18) % 5 == 0) edge |= rep;
    }
    else holdFrames = 0;
    held = now;
    mask |= Keys;
    if (!edge) return;
    const std::vector<Cell> cells = layout(page);
    if (sel < 0 || sel >= (int)cells.size()) sel = 0;
    const bool first = !padOn;   // the first press only shows where the highlight is
    padOn = true;
    version++;
    if (first && (edge & (Pad | BtnA))) return;
    const Cell c = cells[sel];
    const qreal cx = (c.x0 + c.x1) / 2;
    if (edge & (BtnLeft | BtnRight))
    {
        // the next key along the row (round to the other end)
        std::vector<int> row;
        for (int i = 0; i < (int)cells.size(); i++) if (cells[i].row == c.row) row.push_back(i);
        auto at = std::find(row.begin(), row.end(), sel) - row.begin();
        int n = row.size();
        sel = row[(at + ((edge & BtnRight) ? 1 : n - 1)) % n];
    }
    if (edge & (BtnUp | BtnDown))
    {
        int r = c.row + ((edge & BtnDown) ? 1 : -1);
        r = (r + rows()) % rows();   // (round from the top row to the bottom one)
        int i = find(cells, r, cx);
        if (i >= 0) sel = i;
    }
    if (edge & BtnA) press(cells[sel].code, nameLen);
    if (edge & BtnB) press(Delete, nameLen);
    if (edge & BtnStart) press(OK, nameLen);
    if (edge & BtnL) press(Shift, nameLen);
    if (edge & BtnR) press(KbLettersPage(page) ? Page - 2 : Page - 0, nameLen);
    if (edge & BtnY) press(' ', nameLen);
}

void NameKeyboard::paint(QPainter& p, QRectF area)
{
    if (compact) paintFlat(p, area);
    else paintFull(p, area);
}

// Our keys in `area` (painting thread): GameButton keys in the Duotone look on a DuoCard, the
// controller's key outlined with DuoHighlight, the one under a finger pressed in.
void NameKeyboard::paintFull(QPainter& p, QRectF area)
{
    const std::vector<Cell> cells = layout(page);
    const int rowCount = 5;
    const qreal units = KbUnits;
    qreal gap = std::max<qreal>(2, area.height() * 0.018);
    area = area.adjusted(gap, gap, -gap, -gap);   // (room for the card's edge round the keys)
    qreal kh = (area.height() - gap * (rowCount + 1)) / rowCount;
    qreal ku = std::min((area.width() - gap) / units, kh * 1.7);   // window pixels per unit across
    kh = std::min(kh, ku * 1.15);
    const qreal w = ku * units + gap, h = kh * rowCount + gap * (rowCount + 1);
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
        const Cell& c = cells[i];
        QRectF r(board.left() + gap + c.x0 * ku, board.top() + gap + c.row * (kh + gap), (c.x1 - c.x0) * ku - gap, kh);
        // touch target: the key and half the gap round it (no dead space between keys)
        rects.push_back({r.adjusted(-gap / 2, -gap / 2, gap / 2, gap / 2), c.code});
        QString label;
        QColor base = keyCol;
        bool on = false, symbol = false;
        if (c.code == Shift) { label = "Shift"; base = PanelStyle::Duo::Blue; on = page == 0; }
        else if (c.code <= Page) { label = c.code == Page ? "ABC" : "#+="; base = PanelStyle::Duo::Blue; }
        else if (c.code == Phone) { label = QString::fromUtf16(u"⌨"); base = PanelStyle::Duo::Blue; symbol = true; }
        else if (c.code == Delete) { label = "Delete"; base = PanelStyle::Duo::Pink; }
        else if (c.code == OK) { label = "OK"; base = PanelStyle::Duo::Green; }
        else if (c.code == ' ') label = "Space";
        else
        {
            label = Glyph(char16_t(c.code));
            symbol = c.code >= 0x2400 || c.code == 0xFF65;
        }
        const bool pressed = touch.on && touch.code == c.code;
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
        if (padOn && i == sel)
            PanelStyle::DuoHighlight(p, r.adjusted(-gap * 0.4, -gap * 0.4, gap * 0.4, gap * 0.4), std::max<qreal>(3, kh * 0.2),
                                     std::max<qreal>(2.5, kh * 0.08));
    }
}

// The compact keys in `area` (painting thread), as Playwright's phone mock-up
// (build/mockups/caught/PhoneName): flat rounded keys on the caller's card, 4 rows of 44 design
// pixels, 5 between the letter rows and 8 above the function keys (the area is those 194 tall),
// the letters on Duo::Card2 and the function
// keys on Duo::Card, a Duo::Line edge; the controller's key outlined with DuoHighlight, the one
// under a finger tinted blue. Labels never under the phone's smallest text (MenuStyle::PhoneTextMin).
void NameKeyboard::paintFlat(QPainter& p, QRectF area)
{
    using namespace PanelStyle;
    const std::vector<Cell> cells = layout(page);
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
        const Cell& c = cells[i];
        const QRectF r(area.left() + c.x0 * ku, area.top() + c.row * (kh + gap) + (c.row == 3 ? 0.6 * gap : 0), (c.x1 - c.x0) * ku - gap, kh);
        // touch target: the key and half the gap round it (no dead space between keys)
        rects.push_back({r.adjusted(-gap / 2, -gap / 2, gap / 2, gap / 2), c.code});
        QString label;
        const QFont* font = &small;
        if (c.code == Shift) label = page == 0 ? "abc" : "ABC";
        else if (c.code == Page - 2) label = QString::fromUtf8("1 ? !");
        else if (c.code == Page - 3) { label = Glyph(u'⑳') + ' ' + Glyph(u'⑹'); font = &sym; }
        else if (c.code <= Page) label = letters == 1 ? "abc" : "ABC";
        else if (c.code == Delete) { label = QString::fromUtf16(u"⌫"); font = &sym; }
        else if (c.code == ' ') label = "Space";
        else
        {
            label = Glyph(char16_t(c.code));
            font = c.code >= 0x2400 || c.code == 0xFF65 ? &sym : &big;
        }
        QColor fill = c.row == 3 ? Duo::Card : Duo::Card2;
        if (touch.on && touch.code == c.code) fill = Tint(fill, Duo::Blue, 0.35);
        QPainterPath path;
        path.addRoundedRect(r, kh * 9 / 44, kh * 9 / 44);
        p.fillPath(path, fill);
        p.setPen(QPen(Duo::Line, std::max<qreal>(1, kh / 44)));
        p.drawPath(path);
        p.setFont(*font);
        p.setPen(Duo::Text);
        p.drawText(r, Qt::AlignCenter, label);
        if (padOn && i == sel)
            DuoHighlight(p, r.adjusted(-gap * 0.4, -gap * 0.4, gap * 0.4, gap * 0.4), kh * 9 / 44 + gap * 0.4, std::max<qreal>(2.5, kh * 0.08));
    }
    p.restore();
}
