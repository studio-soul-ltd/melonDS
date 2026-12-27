#include "MenuCreditsLook.h"

#include <algorithm>
#include <iterator>
#include <tuple>

// What only this page has
namespace CreditsColours
{
constexpr QRgb Ground = 0xFF101414;
constexpr UiInk Words = {0xFFFBFBFB, 0xFF717171};
constexpr QRgb Lens = 0xFFB2B2B2, LensSoft = 0xFF8A8A8A, Caret = 0xFFFBFBFB;
}

namespace CreditsLook
{
namespace
{
// ---- where things are: the approved picture's numbers --------------------------------------------
// The page is laid out in the game's pixels, 4 wide, from its corner inside the frame
constexpr int Dot = 4;
constexpr int P(int at) { return 40 + at * Dot; }
constexpr QRect At(int x, int y, int w, int h) { return QRect(P(x), P(y), w * Dot, h * Dot); }

constexpr QRect Window(34, 34, 1852, 1012), Title = At(0, 0, 460, 24), Foot = At(0, 226, 460, 24);
constexpr QRect Field = At(2, 25, 178, 22), Clear = At(158, 25, 22, 22), Panel = At(183, 25, 276, 200), Help = At(2, 193, 456, 31);
constexpr QRect Close(1674, 950, 84, 84), Back(1770, 950, 84, 84);
constexpr QRect Tips(72, 987, 1580, UiPrompts::High);
constexpr int ColumnTop = P(28), ColumnLeft = P(190), ColumnWide = 254 * Dot;
constexpr QRect ColumnClip = At(188, 29, 265, 192), Bar(1852, P(29), 16, 192 * Dot);
// A phone's right side: a little to the left and its cards closer, so that the sign (UiScroll) stands beside them
constexpr QRect NarrowPanel = At(182, 25, 277, 200), NarrowClip = At(184, 29, 261, 192), SignRoom = At(184, 27, 275, 196);
constexpr int NarrowBy = 5 * Dot;         // its words
constexpr int NameWide = 932;            // a row of the Duotone tab: its name's part
constexpr int IconUp = 7 * Dot;          // a Pokemon stands out over its row
// The pieces: the bar at the top, what is under it (one, or the list and the right side), the bar at the foot
constexpr QRect Top(34, 34, 1852, 102), Bottom(34, 944, 1852, 102), Whole(34, 136, 1852, 676), Below(34, 812, 1852, 132),
                Beside(34, 136, 732, 808), Right(766, 136, 1120, 808);

// On a page of `high` rows what stands at the foot is higher up, and what is between it and the head is lower
constexpr int Less(int high) { return PixelCanvas::High - high; }
constexpr QRect Up(const QRect& r, int high) { return r.translated(0, -Less(high)); }
constexpr QRect Lower(const QRect& r, int high) { return r.adjusted(0, 0, 0, -Less(high)); }

struct TabPlace { const char* words; QRect at; };
constexpr TabPlace Tabs[] = {{"DUOTONE", QRect(820, 48, 252, 80)}, {"SPRITE ARTISTS", QRect(1076, 48, 460, 80)}, {"LICENCES", QRect(1540, 48, 308, 80)}};

const std::vector<const char*> LensArt = {"...8b8........", ".8bbbbb8......", ".bb...bb......", "8b.....b8.....", "bb.....bb.....", "8b.....b8.....", ".bb...bb......",
                                          ".8bbbbb8......", "...8b8..8b....", "........bbb...", ".........bbb..", "..........bb8.", "...........8.."};
const std::vector<const char*> CrossArt = {"bb...bb", "bbb.bbb", ".bbbbb.", "..bbb..", ".bbbbb.", "bbb.bbb", "bb...bb"};
const std::vector<std::pair<char, QRgb>> SignColours = {{'b', CreditsColours::Lens}, {'8', CreditsColours::LensSoft}};

// Words from the credits' files: a sign the font lacks isn't our mistake
int write(UiPainter& ui, int x, int y, int wide, const QString& words, UiInk ink, UiType type, UiPainter::Align align = UiPainter::Left)
{
    return ui.text(QRect(x, y, wide, UiText::High(type)), UiLine{{words, ink, true}}, type, align);
}

void drawFrame(UiPainter& ui, int high)
{
    ui.window(Lower(Window, high), UiGround::Flat(CreditsColours::Ground), UiColours::RowOf(UiState::Plain).line);
    ui.at(Dot).titleBar(Title);
    ui.at(Dot).promptBar(Up(Foot, high));
}

// ---- the rows ------------------------------------------------------------------------------------

UiScroll::Length listLength(const View& v, int high)
{
    const List list = ListOf(v.tab, high);
    return {qreal(v.count), qreal(list.seen), (v.rows.empty() ? 0 : v.at) / qreal(list.step)};
}
UiScroll::Length columnLength(const View& v, int high) { return {qreal(v.column->high()), qreal(ColumnHigh(high)), qreal(v.from)}; }

// A list as it is drawn: beside its sign, if it has one
struct Rows
{
    Rows(const UiPage& page, const View& v) : v(v), list(ListAt(v.tab, page.high())), step(ListOf(v.tab, page.high()).step), wide(UiScroll::beside(page, list, listLength(v, page.high())).width()) {}
    QRect at(int i) const { return QRect(list.x(), list.y() + v.first + i * step, wide, 22 * Dot); }
    bool inSight(int i) const { return list.contains(at(i)); }   // (a row only as a whole; a list comes to rest on one)
    const View& v;
    const QRect list;
    const int step, wide;
};

void drawRow(UiPainter& ui, const RomArt& art, const Row& row, const QRect& r, bool picked, bool wide)
{
    if (row.heading)
    {
        const int end = write(ui, r.x() + 6 * Dot, r.y() + 5 * Dot, r.width() - 80, row.name, CreditsColours::Words, UiType::Large);
        const int from = r.x() + 6 * Dot + (end + 13 * Dot) / Dot * Dot;
        ui.fill(QRect(from, r.y() + 12 * Dot, r.x() + r.width() + 2 * Dot - from, 2 * Dot), UiColours::RowOf(UiState::Locked).line);
        return;
    }
    const UiState state = picked ? UiState::Picked : UiState::Plain;
    const UiInk ink = UiInks::Row(state), quiet = picked ? ink : UiInks::Row(UiState::Locked);
    ui.at(Dot).row(r, state, wide ? NameWide : 0);
    const int left = r.x() + (row.icon.isNull() ? 6 : 36) * Dot, right = wide ? r.x() + 226 * Dot : r.x() + r.width() - 6 * Dot;
    // (a long name is cut before its licence is)
    const int note = row.note.isEmpty() ? 0 : std::min(UiText::Width(art, row.note, UiType::Body) + 4 * Dot, (right - left) / 2);
    const int name = write(ui, left, r.y() + 3 * Dot, right - left - note, row.name, ink, UiType::Large);
    const int room = right - left - name - 4 * Dot;
    if (note) write(ui, right - room, r.y() + 5 * Dot, room, row.note, quiet, UiType::Body, UiPainter::Right);
    if (wide) write(ui, r.x() + 241 * Dot, r.y() + 3 * Dot, r.width() - 247 * Dot, row.value, ink, UiType::Large);
}

void drawRows(UiPainter& ui, const RomArt& art, const Rows& rows)
{
    const View& v = rows.v;
    for (int i = 0; i < int(v.rows.size()); i++)
        if (rows.inSight(i)) drawRow(ui, art, v.rows[i], rows.at(i), i == v.picked, v.tab == 0);
    for (int i = 0; i < int(v.rows.size()); i++)
        if (rows.inSight(i) && !v.rows[i].icon.isNull()) ui.picture(rows.at(i).topLeft() + QPoint(3 * Dot, -IconUp), Dot, v.rows[i].icon, QRect(0, 0, 32, 32));
}

PictureKey rowsKey(const char* what, const Rows& rows)
{
    const View& v = rows.v;
    PictureKey key(what);
    key << v.tab << v.first << v.picked << v.none << rows.wide;
    for (const Row& r : v.rows) key << r.name << r.note << r.value << r.heading << r.key << !r.icon.isNull();
    return key;
}

void drawField(UiPainter& ui, const View& v)
{
    const UiState state = v.field.on ? UiState::Picked : UiState::Locked;
    ui.at(Dot).row(Field, state);
    ui.pixels(Field.topLeft() + QPoint(6 * Dot, 5 * Dot), Dot, LensArt, SignColours);
    const int x = P(26), y = P(28);
    int end = 0;
    if (!v.field.text.isEmpty()) end = write(ui, x, y, P(156) - x, v.field.text, CreditsColours::Words, UiType::Large);
    else if (!v.field.typing) ui.text(QRect(x, y, P(174) - x, UiText::High(UiType::Large)), "Search a Pokémon", UiInks::Row(state), UiType::Large);
    if (v.field.caret) ui.fill(QRect(x + end + Dot, P(29), 2 * Dot, 13 * Dot), CreditsColours::Caret);
    if (v.field.clears) ui.pixels(Clear.topLeft() + QPoint(7 * Dot, 7 * Dot), Dot, CrossArt, SignColours);
}

// The help under the Duotone tab's rows: as large as it fits, what it is and then where
void drawHelp(UiPainter& ui, const RomArt& art, const View& v, const QRect& at)
{
    ui.at(Dot).well(at);
    const int wide = Help.width() - 13 * Dot;
    for (const auto& [type, most, step] : {std::tuple(UiType::Large, 2, 52), std::tuple(UiType::Body, 2, 52), std::tuple(UiType::Note, 3, 34)})
    {
        QStringList lines = v.help.isEmpty() ? QStringList() : UiText::Wrap(art, v.help, wide, type);
        if (!v.link.isEmpty()) lines << v.link;
        if (int(lines.size()) > most && type.scale != UiType::Note.scale) continue;
        // (one line stands in the middle, two as the approved picture has them)
        const int all = UiText::High(type) + (int(lines.size()) - 1) * step;
        int y = at.y() + (at.height() - all) / 2 - (type.scale == Dot && lines.size() > 1 ? 2 : 0);
        for (const QString& line : lines)
        {
            write(ui, P(9), y, wide, line, CreditsColours::Words, type);
            y += step;
        }
        return;
    }
}

// ---- the right side ------------------------------------------------------------------------------

constexpr int CardHigh = 128 * Dot, CardWide = 130 * Dot;

void drawSide(UiPainter& ui, const Column::Side& side, QPoint at)
{
    const QRect r(at, QSize(CardWide, CardHigh));
    ui.at(Dot).well(r);
    const int left = r.x() + 7 * Dot, wide = 117 * Dot;
    write(ui, left, r.y() + 3 * Dot, wide, side.title, UiInks::Row(UiState::Plain), UiType::Large);
    write(ui, left, r.y() + 5 * Dot, wide, side.how, UiInks::Row(UiState::Locked), UiType::Body, UiPainter::Right);
    // the names stand on the card's foot, the picture between them and its title
    const int names = int(side.names.size()), first = r.y() + (78 - 12 * (std::max(names, 4) - 4)) * Dot, top = r.y() + 20 * Dot;
    const QRect drawn = side.picture.isNull() ? QRect() : side.picture.rect();
    if (!drawn.isEmpty())
    {
        constexpr int Over = 14 * Dot;   // (its clear corners may lie behind the title and the first name)
        int scale = Dot;
        while (scale > 1 && (drawn.width() * scale > CardWide - 4 * Dot || drawn.height() * scale > first - top + Over)) scale--;
        ui.picture(QPoint(r.x() + (r.width() - drawn.width() * scale) / 2, (top + first - drawn.height() * scale) / 2), scale, side.picture);
    }
    for (int i = 0; i < names; i++)
    {
        const int y = first + 12 * i * Dot, label = write(ui, left, y, wide, side.names[i].first, UiInks::Row(UiState::Locked), UiType::Body);
        write(ui, left + label + 8, y, wide - label - 8, side.names[i].second, CreditsColours::Words, UiType::Body, UiPainter::Right);
    }
}
}

void drawColumn(UiPainter& ui, const Column& c, int from, int shown, bool narrow)
{
    const int left = ColumnLeft - (narrow ? NarrowBy : 0);
    for (const Column::Piece& piece : c.pieces)
    {
        if (!Column::inSight(piece, from, shown)) continue;
        const int y = ColumnTop + piece.y - from;
        if (piece.isLine()) { write(ui, left, y, ColumnWide, piece.words, piece.kind == Column::Piece::Dim ? UiInks::Row(UiState::Locked) : CreditsColours::Words, UiType::Body); continue; }
        if (piece.kind == Column::Piece::Sides)
        {
            drawSide(ui, c.both[0], QPoint(P(narrow ? 184 : 188), y));
            drawSide(ui, c.both[1], QPoint(P(narrow ? 315 : 323), y));
            continue;
        }
        const bool title = piece.kind == Column::Piece::Title;
        const int name = write(ui, left, y, ColumnWide, piece.words, UiInks::Row(UiState::Plain), UiType::Large);
        const int wide = ColumnWide + (title && !narrow ? 6 * Dot : 0), after = name + 6 * Dot;
        if (wide - after > 60) write(ui, left + after, y + 2 * Dot, wide - after, piece.note, UiInks::Row(UiState::Locked), UiType::Body, UiPainter::Right);
        if (!title) ui.fill(QRect(left, y + 16 * Dot, ColumnWide, Dot), UiColours::RowOf(UiState::Plain).corner);
    }
}

bool Column::inSight(const Piece& piece, int from, int shown)
{
    // (a line only as a whole: half a line reads as a mistake)
    return piece.isLine() ? piece.y >= from && piece.y + piece.high <= from + shown : piece.y + piece.high > from && piece.y < from + shown;
}

PictureKey columnKey(const Column& c, int from, int shown)
{
    PictureKey key("credits.column");
    key << from;
    for (const Column::Piece& piece : c.pieces)
        if (Column::inSight(piece, from, shown)) key << piece.kind << piece.y << piece.words << piece.note;
    for (const Column::Side& s : c.both)
    {
        key << s.title << s.how << s.picture.cacheKey();
        for (const auto& [what, who] : s.names) key << what << who;
    }
    return key;
}

void Column::add(Piece::Kind kind, int high, const QString& words, const QString& note)
{
    pieces.push_back({kind, y, high, words, note});
    end = y + high;
}

void Column::head(const QString& name, const QString& note, int below)
{
    // a note that doesn't fit beside its name goes under it, whole
    const int left = ColumnWide - UiText::Width(*art, name, UiType::Large) - 6 * Dot;
    const bool fits = UiText::Width(*art, note, UiType::Body) <= left;
    add(Piece::Head, 17 * Dot, name, fits ? note : QString());
    y += below * Dot;
    if (!fits) text(note, true);
}

void Column::title(const QString& name, const QString& note)
{
    y += Dot;
    add(Piece::Title, 17 * Dot, name, note);
    y += 19 * Dot;
}

void Column::sides(const Side& front, const Side& back)
{
    both = {front, back};
    add(Piece::Sides, CardHigh, QString());
    y += CardHigh + 4 * Dot;
}

void Column::text(const QString& words, bool dim, int step)
{
    for (const QString& line : UiText::Wrap(*art, words, ColumnWide, UiType::Body))
    {
        add(dim ? Piece::Dim : Piece::Text, UiText::High(UiType::Body), line);
        y += step * Dot;
    }
}

int Column::lineAt(int at, int shown) const
{
    const int most = std::max(0, end - shown);
    if (at <= 0 || most == 0) return 0;
    if (at >= most) return most;
    const auto next = std::lower_bound(pieces.begin(), pieces.end(), at, [](const Piece& p, int y) { return p.y < y; });
    if (next == pieces.end()) return most;
    const int after = std::min(next->y, most), before = next == pieces.begin() ? 0 : std::prev(next)->y;
    return at - before < after - at ? before : after;
}

List ListOf(int tab, int high)
{
    List list = tab == 2 ? List{8, 25 * Dot, 197 * Dot} : List{7, 24 * Dot, 166 * Dot};
    const int fewer = (Less(high) + list.step - 1) / list.step;
    list.seen -= fewer;
    list.high -= fewer * list.step;
    return list;
}
int ColumnHigh(int high) { return 193 * Dot - Less(high); }
QRect ListAt(int tab, int high) { return QRect(P(2), P(tab == 1 ? 49 : 25), (tab == 0 ? 442 : 178) * Dot, ListOf(tab, high).high); }
QRect ColumnAt(int high) { return Lower(Panel, high); }

void PaintSigns(UiPage& page, const View& v, UiScroll& list, UiScroll& column, qint64 nowMs, bool keep)
{
    const int high = page.high();
    list.paint(page, ListAt(v.tab, high), listLength(v, high), nowMs, keep);
    if (v.column) column.paint(page, Lower(SignRoom, high), columnLength(v, high), nowMs, keep);
}

void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips)
{
    const int high = page.high();
    const bool narrow = page.onPhone();
    const Rows rows(page, v);
    page.back(UiColours::Shade);
    page.touch("credits.page", Lower(Window, high));
    page.piece(Top, PictureKey("credits.top") << v.tab, [&](UiPainter& ui) {
        drawFrame(ui, high);
        ui.text(QRect(P(14), P(4), 400, UiText::High(UiType::Large)), "CREDITS", UiInks::Tab(false), UiType::Large);
        for (int i = 0; i < int(std::size(Tabs)); i++) ui.at(Dot).tab(Tabs[i].at, Tabs[i].words, i == v.tab);
    });
    const QRect close = Up(Close, high), back = Up(Back, high), prompts = Up(Tips, high);
    page.piece(Up(Bottom, high), PictureKey("credits.foot") << v.says, [&](UiPainter& ui) {
        drawFrame(ui, high);
        ui.text(QRect(P(8), P(228) + 2 - Less(high), Close.x() - P(8), UiText::High(UiType::Note)), v.says, CreditsColours::Words, UiType::Note);
        ui.part(close.topLeft() + QPoint(10, 10), Dot, "sign.close");
        ui.part(back.topLeft() + QPoint(10, 10), Dot, "sign.back");
    });
    for (int i = 0; i < int(std::size(Tabs)); i++) page.touch(QString("credits.tab.%1").arg(i), Tabs[i].at);
    page.touch("credits.close", close);
    page.touch("credits.back", back);

    if (v.tab == 0)
    {
        page.piece(Lower(Whole, high), rowsKey("credits.rows", rows), [&](UiPainter& ui) { drawFrame(ui, high); drawRows(ui, art, rows); });
        page.piece(Up(Below, high), PictureKey("credits.help") << v.help << v.link, [&](UiPainter& ui) { drawFrame(ui, high); drawHelp(ui, art, v, Up(Help, high)); });
    }
    else
    {
        PictureKey key = rowsKey("credits.list", rows);
        key << v.field.text << v.field.on << v.field.caret << v.field.typing << v.field.clears;
        page.piece(Lower(Beside, high), key, [&](UiPainter& ui) {
            drawFrame(ui, high);
            if (v.tab == 1) drawField(ui, v);
            drawRows(ui, art, rows);
            if (v.rows.empty() && !v.none.isEmpty())
            {
                int y = P(52);
                for (const QString& line : UiText::Wrap(art, v.none, 170 * Dot, UiType::Body))
                {
                    write(ui, P(6), y, 172 * Dot, line, UiInks::Row(UiState::Locked), UiType::Body);
                    y += 13 * Dot;
                }
            }
        });
        if (v.tab == 1)
        {
            page.touch("credits.field", Field);
            if (v.field.clears) page.touch("credits.all", Clear.adjusted(0, Dot, -Dot, -Dot));   // (inside the field, clear of its end)
        }
        if (v.column)
        {
            const int shown = ColumnHigh(high);
            page.piece(Lower(Right, high), PictureKey("credits.right"), [&](UiPainter& ui) { drawFrame(ui, high); ui.at(Dot).well(Lower(narrow ? NarrowPanel : Panel, high)); });
            page.piece(Lower(narrow ? NarrowClip : ColumnClip, high), columnKey(*v.column, v.from, shown), [&](UiPainter& ui) { drawColumn(ui, *v.column, v.from, shown, narrow); });
            if (!narrow && v.column->high() > shown)
                page.piece(Bar, PictureKey("credits.bar") << v.from << v.column->high(),
                           [&](UiPainter& ui) { ui.at(Dot).scrollBar(Bar, v.from, shown, v.column->high(), UiColours::ScrollTeal); });
        }
    }
    for (int i = 0; i < int(v.rows.size()); i++)
        if (!v.rows[i].heading && rows.inSight(i)) page.touch(v.rows[i].key, rows.at(i));
    if (!tips.empty() || !v.asks.isEmpty())
        page.piece(prompts, PictureKey("credits.tips") << v.asks << tips.key(), [&](UiPainter& ui) {
            const int asks = v.asks.isEmpty() ? 0 : ui.text(prompts, v.asks, UiInks::White, UiType::Note) + 34;
            tips.draw(ui, prompts.adjusted(asks, 0, 0, 0));
        });
}
}
