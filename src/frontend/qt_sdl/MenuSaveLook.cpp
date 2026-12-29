#include "MenuSaveLook.h"

#include <algorithm>
#include <cmath>

// What only this card has
namespace SaveColours
{
constexpr QRgb Face = 0xFF414141, Dark = 0xFF383838, Line = 0xFFA2A2A2;
constexpr QRgb Band = 0xFFF3F3F3, BandEnd = 0xFFDBDBDB;
// the player's picture: rings from outside to inside, what is behind it
constexpr QRgb RingEdge = 0xFF282828, RingLight = 0xFF8A8A8A, RingDark = 0xFF595959, RingIn = 0xFF181818, Behind = 0xFF1849CB;
constexpr UiInk Title = {0xFFFBFBFB, 0xFF8A8A8A}, Fact = {0xFFE3E3E3, 0xFF8A8A8A}, Warning = {0xFFFBD338, 0xFF6A5010};
}
using namespace SaveColours;

namespace
{
// ---- where things are, the game's pixels on the card: the approved picture's numbers ----------------
// (Closer: the answers reach down into the party's band, so the party stands beside them)
constexpr int Dot = 4, Wide = 276, TailHigh = 8;
struct Rows
{
    int high;                                  // the card's
    int face, faceTop;                         // the player's picture, as wide as high
    int title, date, place;                    // the letters' tops
    int band, bandHigh, feet;                  // the party's white band; where they stand
    int foot;                                  // the facts under it
    int note, noteStep;                        // a warning's first row, instead of band and facts, and to the next
    int yes, no;
    int firstMon, monStep;                     // the first one's middle, and from one to the next
};
constexpr Rows Approved = {107, 46, 5, 8, 23, 38, 52, 30, 78, 86, 57, 15, 7, 31, 28, 44}, Closer = {88, 38, 5, 6, 18, 30, 44, 24, 66, 71, 46, 13, 5, 30, 24, 32};
constexpr int FaceMiddle = 30, Words = 58, Marks = 58, Facts = 65, Clock = 142, Answers = 206, AnswerWide = 66, AnswerHigh = 24, End = 268;
constexpr int FootMark = 9, Badges = 16, Dex = 116, Time = 204;
constexpr int LettersHigh = 15, LettersIn = 2;   // the font's height, and where its capitals begin in it

const Rows& RowsOf(const MenuSaveLook::Places& at) { return at.form.close ? Closer : Approved; }

// The card with its tail, a picture pixel for each of the game's: a black edge, Duotone's ring, the game's line
QImage Card(const MenuSaveLook::Places& at, bool band)
{
    constexpr int In[] = {5, 3, 2, 1, 1};      // the corners' steps
    const Rows& rows = RowsOf(at);
    const int high = rows.high + at.tail, top = at.form.under ? at.tail : 0;
    QImage img(Wide, high, QImage::Format_ARGB32);
    img.fill(0);
    std::vector<char> in(size_t(Wide) * high), next;
    const auto has = [&](int x, int y) { return x >= 0 && y >= 0 && x < Wide && y < high && in[size_t(y) * Wide + x]; };
    for (int y = 0; y < high; y++)
        for (int x = 0; x < Wide; x++)
        {
            const int row = y - top, end = std::min(row, rows.high - 1 - row);
            const int off = at.form.under ? -1 - row : row - rows.high;   // (how far along the tail)
            in[size_t(y) * Wide + x] = end >= 0 ? (end >= int(std::size(In)) || (x >= In[end] && x < Wide - In[end])) : std::abs(x - at.tailAt) <= at.tail - 1 - off;
        }
    const auto ring = [&](int x, int y) { return (y - top < rows.high / 2 && x < Wide - 4) || x < 4 ? UiColours::RingBlue : UiColours::RingPink; };
    for (int layer = 0; layer < 6; layer++)
    {
        next = in;
        for (int y = 0; y < high; y++)
            for (int x = 0; x < Wide; x++)
            {
                if (!has(x, y)) continue;
                if (layer < 5 && has(x - 1, y) && has(x + 1, y) && has(x, y - 1) && has(x, y + 1)) continue;
                img.setPixel(x, y, layer == 0 ? UiColours::Black : layer == 1 ? ring(x, y) : layer == 2 || layer == 4 ? Dark : layer == 3 ? Line : Face);
                next[size_t(y) * Wide + x] = 0;
            }
        in = next;
    }
    for (int y = rows.band; band && y < rows.band + rows.bandHigh; y++)
        for (int x = 4; x < Wide - 4; x++)
            img.setPixel(x, top + y, y == rows.band || y == rows.band + rows.bandHigh - 1 ? Line : x < 6 || x >= Wide - 6 ? BandEnd : Band);
    return img;
}

// The player in a round window: the head and the collar of a whole figure
QImage Portrait(const QImage& player, bool whole, int wide)
{
    QImage img(wide, wide, QImage::Format_ARGB32);
    img.fill(0);
    const qreal scale = (whole ? 0.64 : 0.9) * wide / Approved.face;
    const QImage small = player.isNull() ? QImage() : player.scaled(QSize(qRound(player.width() * scale), qRound(player.height() * scale)), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32);
    int from = small.width(), to = 0;          // the head's sides: it stands in the middle, not the figure
    for (int y = small.height() / 20; y < small.height() / 5; y++)
        for (int x = 0; x < small.width(); x++)
            if (qAlpha(small.pixel(x, y)) > 128) { from = std::min(from, x); to = std::max(to, x); }
    const qreal radius = wide / 2.0;
    const int middle = from < to ? (from + to) / 2 : small.width() / 2, top = qRound(7.0 * wide / Approved.face);
    for (int y = 0; y < wide; y++)
        for (int x = 0; x < wide; x++)
        {
            const qreal in = radius - std::hypot(x - radius + 0.5, y - radius + 0.5);
            if (in <= 0) continue;
            QRgb colour = in <= 1 ? RingEdge : in <= 3 ? RingLight : in <= 4 ? RingDark : in <= 5 ? RingIn : Behind;
            const QPoint at(middle + x - wide / 2, y - top);
            if (in > 5 && small.rect().contains(at) && qAlpha(small.pixel(at)) > 128) colour = small.pixel(at) | 0xFF000000;
            img.setPixel(x, y, colour);
        }
    return img;
}

// The rows of a warning and its reason: gold, then why. The first ones stand beside NO where the parts are closer
struct NoteRow { QString words; bool gold = true; };
std::vector<NoteRow> NoteRows(const UiPainter& ui, const MenuSaveView& v, int wide)
{
    constexpr size_t Most = 3;
    std::vector<NoteRow> rows;
    for (const QString& line : ui.lines(v.note, wide, UiType::Large)) rows.push_back({line});
    for (const QString& line : ui.lines(v.why, (End - FootMark) * Dot, UiType::Large)) rows.push_back({line, false});
    for (; rows.size() > Most; rows.pop_back()) rows[rows.size() - 2].words += ' ' + rows.back().words;   // (the last one ends in "…")
    return rows;
}

void Draw(UiPainter& page, const MenuSaveView& v, const MenuSaveLook::Places& at)
{
    UiPainter ui = page.at(Dot);
    const Rows& rows = RowsOf(at);
    const QPoint from = at.card.topLeft();
    const auto place = [&](int x, int y) { return from + QPoint(x, y) * Dot; };
    const auto words = [&](int x, int y, int end, const UiLine& line) { return x + (ui.text(QRect(place(x, y - LettersIn), QSize(end - x, LettersHigh) * Dot), line, UiType::Large) + Dot - 1) / Dot; };
    const auto mark = [&](int x, int y) { ui.part(place(x, y), Dot, "save.mark"); };

    const bool noted = !v.note.isEmpty();
    ui.picture(at.all().topLeft(), Dot, Card(at, !noted));
    ui.picture(place(FaceMiddle - rows.face / 2, rows.faceTop), Dot, Portrait(v.player, v.whole, rows.face));

    const int end = v.asks ? Answers - 4 : End;
    const QStringList title = v.warns ? ui.lines(v.title, (end - Words) * Dot, UiType::Large) : QStringList{v.title};
    const int after = words(Words, rows.title, end, {{title.value(0), v.warns ? Warning : Title}});
    if (!v.aside.isEmpty()) words(after + 4, rows.title, end, {{v.aside, Fact}});
    if (title.size() > 1) words(Words, rows.date, end, {{title.mid(1).join(' '), Warning}});
    else
    {
        mark(Marks, rows.date + 1);
        words(Facts, rows.date, Clock - 4, {{v.date, Fact}});
        words(Clock, rows.date, end, {{v.clock, Fact}});
    }
    if (!v.reason.isEmpty()) words(Words, rows.place, end, {{v.reason, Fact, true}});
    else
    {
        mark(Marks, rows.place + 1);
        words(Facts, rows.place, end, {{v.place, Fact}});
    }

    if (noted)
    {
        const int beside = at.form.close && v.asks ? end : End;
        const std::vector<NoteRow> lines = NoteRows(ui, v, (beside - FootMark) * Dot);
        for (size_t i = 0; i < lines.size(); i++)
            words(FootMark, rows.note + rows.noteStep * int(i), lines[i].gold ? beside : End, {{lines[i].words, lines[i].gold ? Warning : Fact, v.theirs && !lines[i].gold}});
        return;
    }
    for (size_t i = 0; i < v.party.size(); i++) ui.standing(place(rows.firstMon + rows.monStep * int(i), rows.feet), Dot, v.party[i]);

    if (!v.refused.isEmpty()) words(FootMark, rows.foot, End, {{v.refused, Warning}});
    else
    {
        mark(FootMark, rows.foot + 1);
        words(Badges, rows.foot, Dex - 4, {{"Gym Badges: " + v.badges, Fact}});
        words(Dex, rows.foot, Time - 4, {{"Pokédex: " + v.dex, Fact}});
        words(Time, rows.foot, Wide - 4, {{"Time: " + v.time, Fact}});
    }
}

QRect AnswerAt(const MenuSaveLook::Places& at, int i)
{
    const Rows& rows = RowsOf(at);
    return QRect(at.card.topLeft() + QPoint(Answers, i ? rows.no : rows.yes) * Dot, QSize(AnswerWide, AnswerHigh) * Dot);
}
}

namespace
{
// What the player leaves free on the page, its pixels
struct Around
{
    static constexpr int Side = 8, Feet = 38;   // Feet: so many DS pixels under the head's place, the ring of lights included
    Around(const UiPage& page, const SaveSpot& player) : window(page.all())
    {
        const qreal unit = page.unit();
        const QPointF corner = page.toWindow(QRect(0, 0, 1, 1)).topLeft();
        const auto row = [&](qreal down) { return int(std::floor((player.head.y() + down * player.dot - corner.y()) / unit)); };
        x = qRound((player.head.x() - corner.x()) / unit);
        head = row(-1);
        feet = row(Feet);
        above = head - window.y() - Side;
        below = window.y() + window.height() - Side - feet;
    }
    QRect window;
    int x, head, feet;                          // the player's middle, a little over the head, under the feet
    int above, below;                           // the rows a card may have there
};
}

MenuSaveLook::Form MenuSaveLook::FormFor(const UiPage& page, const SaveSpot& player)
{
    // As large as approved it may lack this much of its tail: where the player usually stands outside there is just
    // room for all of it or a pixel less, by the window's size
    constexpr int Spare = 1;
    if (!player.known) return {};
    const Around around(page, player);
    const auto fits = [](const Rows& rows, int tail, int room) { return (rows.high + tail) * Dot <= room; };
    Form form;
    form.close = !fits(Approved, TailHigh - Spare, around.above);
    form.under = form.close && !fits(Closer, 0, around.above) && fits(Closer, 0, around.below);
    return form;
}

MenuSaveLook::Form MenuSaveLook::KeptForm::in(const UiRoom& room, const UiPage& page, const SaveSpot& player, bool settled)
{
    if (form && at == room.at && phone == room.phone) return *form;
    const Form now = FormFor(page, player);
    if (settled && player.known)
    {
        form = now;
        at = room.at;
        phone = room.phone;
    }
    return now;
}

MenuSaveLook::Places::Places(const UiPage& page, const SaveSpot& player, const Form& chosen) : form(player.known ? chosen : Form())
{
    const Rows& rows = RowsOf(*this);
    card.setSize(QSize(Wide, rows.high) * Dot);
    if (!player.known)
    {
        card.moveTopLeft(QPoint((PixelCanvas::Wide - card.width()) / 2, (page.high() - card.height()) / 2));
        return;
    }
    const Around around(page, player);
    const int left = around.window.x() + Around::Side, right = around.window.x() + around.window.width() - Around::Side;
    tail = std::clamp(((form.under ? around.below : around.above) - card.height()) / Dot, 0, TailHigh);
    card.moveLeft(std::clamp(around.x - Wide / 2 * Dot, left, std::max(left, right - card.width())));
    card.moveTop(form.under ? around.feet + tail * Dot : std::max(around.window.y() + Around::Side, around.head - tail * Dot - card.height()));
    tailAt = std::clamp((around.x - card.x()) / Dot, 16, Wide - 17);
}

QRect MenuSaveLook::Places::all() const { return card.adjusted(0, form.under ? -tail * Dot : 0, 0, form.under ? 0 : tail * Dot); }

void MenuSaveLook::Paint(QPainter& p, UiPage& page, const MenuSaveView& v, const Places& at, const UiPrompts& tips, qreal shown)
{
    constexpr int Rise = 24;
    const QPointF from(0, at.form.under ? -Rise * (1 - shown) : Rise * (1 - shown));
    p.save();
    p.setOpacity(p.opacity() * shown);
    PictureKey card("save.card");
    card << at.form.close << at.form.under << at.tail << at.tailAt << v.title << v.aside << v.warns << v.reason << v.note << v.why << v.theirs << v.date << v.clock << v.place << v.badges << v.dex << v.time
         << v.player.cacheKey() << v.whole << v.asks << v.refused << v.party.size();
    for (const QImage& mon : v.party) card << mon.cacheKey();
    page.piece(at.all(), card, [&](UiPainter& ui) { Draw(ui, v, at); }, UiPage::Middle, from);
    page.touch("save.card", at.card);
    constexpr const char* Names[] = {"save.yes", "save.no"};
    for (int i = 0; v.asks && i < 2; i++)
    {
        const QRect r = AnswerAt(at, i);
        const bool picked = v.picked == i;
        page.piece(r, PictureKey(Names[i]) << picked, [&](UiPainter& ui) { ui.at(Dot).pill(r, i ? "NO" : "YES", picked ? UiState::Picked : UiState::Plain, UiPainter::Left); }, UiPage::Middle, from);
        page.touch(Names[i], r);
    }
    constexpr QRect Tips(1100, 1006, 780, UiPrompts::High);
    if (v.asks && !tips.empty())
        page.piece(Tips, PictureKey("save.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, Tips, UiPainter::Right, true); }, {UiPlace::Right, UiPlace::Foot});
    p.restore();
}
