#include "MovesLook.h"

#include <algorithm>
#include <functional>

#include "CardParts.h"
#include "MovePlate.h"

using namespace MonShapes;
using namespace MovePlate;

namespace MovesColours
{
constexpr UiInk Head = {0xFFD8D4F4, 0xFF282448}, Credit = {0xFFA8A4C8, 0xFF101020};                          // where the page belongs; who made the picture
constexpr UiInk Pp = {0xFFC8C4E8, 0xFF101020}, Nothing = {0xFF8890A8, 0xFF202838};                            // on a place
constexpr UiInk OldName = {0xFFC02818, 0xFFF0D0C8};                                                           // the move that would go
constexpr UiInk Level = {0xFF3060E8, 0xFFE8EEF4}, Earlier = {0xFF606878, 0xFFE8EEF4}, Mew = {0xFFC02860, 0xFFF4D8E4}, Asked = {0xFFA06000, 0xFFF4E8C8};
constexpr UiInk KnownName = {0xFFAFABAB, 0xFFD6D6DA}, KnownWhen = {0xFFB4B7BE, 0xFFF0F3F6};                   // a row it knows: seen through
constexpr QRgb Replace = 0xFFC02020, LearnHere = 0xFFA04810, Heading = 0xFF101820;
constexpr PlateTones Empty = {0xFF252A38, 0xFF774EA2, 0xFF7246A2, 0xFF6E3E9E, 0xFF4E327D, 0xFF252A38, 0xFF2D3240};   // Plain, seen through
struct RowTones { QRgb paper, line; };
constexpr RowTones RowNate = {0xFFCFE2FF, 0xFF3A8CFF}, RowRosa = {0xFFFFD0DC, 0xFFFF4A6E};
constexpr qreal KnownSign = 0.45;
}
using namespace MovesColours;
using namespace MovesLook;

namespace
{
// ---- where things stand ----------------------------------------------------------------------------
constexpr int Top = 192, HeadFoot = 136, SlotHigh = 80, SlotStep = 88, Labels = 144, Signs = 96, ListTop = 32, TableHigh = 350, Gap = 12, WordStep = 40;

struct Places
{
    QRect window, head, left, knows, right, foot;   // the window and its pieces
    QRect slot, table, words, plate, list;          // slot: the first one
    QRect bar;                                      // where a longer list stands; a phone has UiScroll's sign
    int rowHigh = 0;
    QRect said, button;                             // the white box when it is as wide as it goes; Learn's size
};

Places PlacesOf(const UiPage& page)
{
    const int high = page.onPhone() ? page.high() : PixelCanvas::High, end = high - 34;
    Places at;
    at.window = QRect(34, 34, 1852, high - 68);
    at.head = QRect(34, 34, 1852, HeadFoot - 34);
    if (page.onPhone())
    {
        // (a low glass: the plate stands nearer to what is over and under it)
        const int foot = high - 130, plate = std::max(Top + 4 * SlotStep + 2, foot - 178);
        at.foot = QRect(34, foot - 8, 1190, end - foot + 8);
        at.left = QRect();
        at.knows = QRect(34, HeadFoot, 1190, foot - 8 - HeadFoot);
        at.slot = QRect(78, Top, 536, SlotHigh);
        at.plate = QRect(78, plate, 536, std::min(156, foot - 12 - plate));
        at.table = QRect(634, 154, 580, TableHigh);
        at.words = QRect(634, 514, 580, foot - 20 - 514);
        at.list = QRect(1234, Top, 556, foot + 84 - Top);
        at.rowHigh = 84;
        at.said = QRect(78, foot, 1136, 84);
        at.button = QRect(0, foot, 168, 84);
    }
    else
    {
        at.foot = QRect(34, 918, 1212, end - 918);
        at.left = QRect(34, HeadFoot, 592, 918 - HeadFoot);
        at.knows = QRect(626, HeadFoot, 620, 918 - HeadFoot);
        at.slot = QRect(634, Top, 592, SlotHigh);
        at.table = QRect(634, 560, 592, TableHigh);
        at.words = QRect(78, 612, 524, 298);
        at.list = QRect(1258, Top, 592, 814);
        at.bar = QRect(1860, Top, 12, 814);
        at.rowHigh = 56;
        at.said = QRect(78, 926, 1148, 80);
        at.button = QRect(0, 926, 152, 80);
    }
    const int from = at.knows.x() + at.knows.width();
    at.right = QRect(from, HeadFoot, 1886 - from, end - HeadFoot);
    return at;
}

QRect SlotAt(const Places& at, int i) { return at.slot.translated(0, i * SlotStep); }
QRect RowAt(const Places& at, int i) { return QRect(at.list.x(), at.list.y() + ListTop + i * at.rowHigh, at.list.width(), at.rowHigh); }
QRect ButtonAt(const Places& at, int i) { return at.button.translated(at.said.x() + at.said.width() - (2 - i) * at.button.width() - (1 - i) * Gap, 0); }
QRect SaidAt(const Places& at, const View& v) { return v.answers != Answers::None ? at.said.adjusted(0, 0, -2 * (at.button.width() + Gap), 0) : at.said; }
QRect PhoneBack() { return QRect(1762, 44, 84, 84); }

// ---- the parts -------------------------------------------------------------------------------------
void Add(PictureKey& key, const Move& m)
{
    key << m.name << m.type.cacheKey() << m.kind.cacheKey() << m.power << m.accuracy << m.priority << m.target << m.words << m.pp << m.maxPp;
}
void Add(PictureKey& key, const std::optional<Move>& m)
{
    key << m.has_value();
    if (m) Add(key, *m);
}

void DrawHeading(UiPainter& ui, const QRect& over, const char* words, bool phone)
{
    const QRect r(over.x(), 154, over.width(), 26);
    if (phone) ui.at(3).heading(r.adjusted(0, -4, 0, 6), words, UiInks::White);
    else ui.heading(r, words, UiInks::White);
}

void DrawHead(UiPainter& ui, const View& v, const UiPrompts& tips)
{
    ui.text(QRect(76, 86, 144, Line), "Moves", UiInks::Title, UiType::Note);
    tips.draw(ui, QRect(200, 98 - UiPrompts::High / 2, 1000, UiPrompts::High));
    ui.text(QRect(1240, 86, v.phone ? 496 : 604, Line), v.home, Head, UiType::Note, UiPainter::Right);
    ui.fill(QRect(78, 132, 1772, 2), UiColours::Box);
    if (v.phone) ui.octagon(PhoneBack(), 9, UiState::Plain, "sign.back");
}

// A phone's name plate: the party's icon, the name and the level
void DrawPhonePlate(UiPainter& ui, const QRect& r, const View& v)
{
    PlateShape(ui, r);
    ui.picture(r.topLeft() + QPoint(20, 4), 2, v.icon);
    QRect name(r.x() + 94, r.y() + 16, r.width() - 114, 44);
    const QString sign = v.plate.gender == 0 ? "♂" : v.plate.gender == 1 ? "♀" : "";
    if (!sign.isEmpty()) name.setWidth(name.width() - ui.text(name, sign, v.plate.gender == 1 ? UiInks::Red : UiInks::Name, UiType::Note, UiPainter::Right) - 12);
    ui.text(name, UiLine{{v.plate.name, UiInks::Ink, true}});
    ui.fill(QRect(r.x() + 16, r.y() + 74, r.width() - 22, 2), UiColours::PaperLight);
    ui.text(QRect(r.x() + 26, r.y() + 74 + (r.height() - 74 - Line) / 2, 160, Line), QString("Lv. %1").arg(v.plate.level), UiInks::Soft, UiType::Note);
}

void Mark(UiPainter& ui, int right, int y, const QString& words, QRgb colour)
{
    const int wide = (ui.width(words, UiType::Note) + 19) / 2 * 2;
    const QRect r(right - wide, y, wide, Line);
    ui.fill(r, UiColours::Black);
    ui.fill(r.adjusted(2, 2, -2, -2), colour);
    ui.text(r, words, UiInks::White, UiType::Note, UiPainter::Centre);
}

void DrawSlots(UiPainter& ui, const Places& at, const View& v, bool rosa)
{
    DrawHeading(ui, at.slot, "KNOWS", v.phone);
    for (int i = 0; i < int(v.known.size()); i++)
    {
        const std::optional<Move>& m = v.known[i];
        const QRect r = SlotAt(at, i), name(r.x() + 120, r.y() + 24, 320, Line);
        const bool on = i == v.slot;
        // (gold: the cursor is in the list, and this is where its move goes)
        DrawPlate(ui, r, on ? (v.picked >= 0 ? Lifted : rosa ? Rosa : Nate) : m ? Plain : Empty);
        if (m)
        {
            ui.picture(QPoint(r.x() + 40, r.y() + 26), 2, m->type);
            ui.text(name, m->name, UiInks::White, UiType::Note);
        }
        else ui.text(name, "Empty", on ? UiInks::White : Nothing, UiType::Note);
        if (on) Mark(ui, r.x() + r.width() - 36, r.y() + 24, m ? "REPLACE" : "LEARN HERE", m ? Replace : LearnHere);
        else if (m) ui.text(QRect(r.x() + r.width() - 172, r.y() + 30, 132, 18), QString("%1/%2").arg(m->pp).arg(m->maxPp), Pp, Fine, UiPainter::Right);
    }
}

// A move's name in its column: a longer one in the small letters, one too long for those too on two lines of them
void DrawName(UiPainter& ui, const QRect& value, const QString& name, UiInk ink)
{
    constexpr int FineLine = 20;
    if (std::min(ui.width(name, UiType::Note), ui.width(name, Fine)) <= value.width()) { Fitting(ui, value, UiLine{{name, ink}}); return; }
    const QStringList lines = ui.lines(name, value.width(), Fine);
    for (int i = 0; i < 2; i++) ui.text(QRect(value.x(), value.y() - 6 + i * FineLine, value.width(), FineLine), i ? QStringList(lines.mid(1)).join(' ') : lines[0], ink, Fine);
}

// The place's move, and beside it the one the list has for it
void DrawNumbers(UiPainter& ui, const QRect& at, const View& v)
{
    constexpr const char* Names[] = {"Move", "Type", "Power", "Accuracy", "PP", "Priority", "Target"};
    constexpr int Rows = 7, RowHigh = 46, Name = 0, Type = 1;
    ui.table(at, Labels, {16, 0});
    const std::optional<Move>& old = v.known[v.slot];
    std::vector<const Move*> moves;
    if (old && !(v.offered && v.offered->name == old->name)) moves.push_back(&*old);
    if (v.offered) moves.push_back(&*v.offered);
    const bool two = moves.size() == 2;
    const int column = at.x() + Labels, half = (at.width() - Labels) / 4 * 2;
    for (int i = 0; i < Rows; i++)
    {
        const int y = at.y() + 22 + i * RowHigh;
        RowName(ui, QRect(at.x(), y, at.width(), RowHigh), Names[i]);
        if (i + 1 < Rows) RowLine(ui, column + 2, y + RowHigh - 2, at.width() - Labels - 8);
        for (size_t k = 0; k < moves.size(); k++)
        {
            const Move& m = *moves[k];
            const QRect value(column + 10 + int(k) * half, y + 8, (two ? half : 2 * half) - 18, Line);
            if (i == Type)
            {
                ui.picture(value.topLeft(), 2, m.type);
                ui.picture(value.topLeft() + QPoint(76, -2), 2, m.kind);
                continue;
            }
            if (i == Name) { DrawName(ui, value, m.name, !two ? UiInks::Soft : k ? UiInks::Name : OldName); continue; }
            const QString words[] = {{}, {}, m.power, m.accuracy, QString::number(m.maxPp), m.priority, m.target};
            Fitting(ui, value, UiLine{{words[i], UiInks::Soft}});
        }
    }
    if (two) ui.fill(QRect(column + half, at.y() + 22, 2, Rows * RowHigh - 2), UiColours::Divider);
}

void DrawWords(UiPainter& ui, const QRect& at, const View& v)
{
    ui.table(at, 0, {0, 24});
    const std::optional<Move>& m = v.offered ? v.offered : v.known[v.slot];
    if (!m) return;
    ui.text(QRect(at.x() + 28, at.y() + 28, at.width() - 56, Line), m->name, UiInks::Name, UiType::Note);
    const QRect room(at.x() + 28, at.y() + 72, at.width() - 48, at.height() - 88);
    const QStringList lines = ui.lines(m->words, room.width(), UiType::Note);
    // (a long one: its lines nearer to each other)
    const int step = Line + (int(lines.size()) - 1) * WordStep <= room.height() ? WordStep : Line + 2;
    Lines(ui, room, lines, UiInks::Soft, step);
}

QImage Faded(const QImage& img)
{
    QImage out(img.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setOpacity(KnownSign);
    p.drawImage(0, 0, img);
    return out;
}

UiInk WhenInk(const Row& row)
{
    if (row.known) return KnownWhen;
    return row.from == From::Mew ? Mew : row.from == From::Asked ? Asked : row.from == From::Earlier ? Earlier : Level;
}

void DrawRows(UiPainter& ui, const Places& at, const View& v, bool rosa)
{
    const QRect& list = at.list;
    const int column = list.x() + Signs, wide = list.width() - Signs - 8;
    DrawHeading(ui, list, "CAN LEARN", v.phone);
    ui.table(list, Signs, {32, 0});
    if (const int rows = (list.height() - ListTop) / at.rowHigh; !v.phone && v.all > rows) ui.scrollBar(at.bar, v.first, rows, v.all);
    if (!v.all)
    {
        Lines(ui, QRect(column + 28, list.y() + 60, wide - 40, 120), {"Nothing to learn from its", "level-up moves."}, UiInks::Soft, WordStep);
        return;
    }
    const QRect power(column + 190, 154, 84, 26);
    ui.fill(power, Heading);
    ui.text(power.adjusted(4, 4, -4, -4), "Power", UiInks::Dim, Fine, UiPainter::Right);
    const RowTones& tones = rosa ? RowRosa : RowNate;
    for (int i = 0; i < int(v.rows.size()); i++)
    {
        const Row& row = v.rows[i];
        const QRect r = RowAt(at, i), paper(column + 2, r.y(), wide, r.height());
        if (v.first + i == v.picked)
        {
            ui.fill(paper, tones.line);
            ui.fill(paper.adjusted(2, 2, -2, -2), tones.paper);
        }
        else RowLine(ui, paper.x(), r.y() + r.height() - 2, wide);
        const int middle = r.y() + (r.height() - Line) / 2;
        ui.picture(QPoint(list.x() + 18, middle + 2), 2, row.known ? Faded(row.move.type) : row.move.type);
        // (as far as a power of three figures begins)
        Fitting(ui, QRect(column + 18, middle, 212, Line), UiLine{{row.move.name, row.known ? KnownName : UiInks::Soft}});
        if (!row.known) ui.text(QRect(column + 214, middle + 6, 52, 18), row.move.power, Earlier, Fine, UiPainter::Right);
        ui.text(QRect(column + 270, middle + 6, list.x() + list.width() - 20 - column - 270, 18), row.known ? QString("Knows it") : row.when, WhenInk(row), Fine, UiPainter::Right);
    }
}

void DrawFoot(UiPainter& ui, const Places& at, const View& v, bool rosa)
{
    const QRect box = SaidAt(at, v);
    ui.message(box);
    const QRect room = box.adjusted(18, 0, -14, 0);
    const UiInk ink = v.refused ? UiInks::Red : UiInks::Soft;
    const QStringList lines = ui.lines(v.said, room.width(), UiType::Note);
    if (lines.size() > 1)
        for (int i = 0; i < 2; i++) ui.text(QRect(room.x(), box.y() + 8 + i * 34, room.width(), Line), UiLine{{i ? QStringList(lines.mid(1)).join(' ') : lines[0], ink, true}}, UiType::Note);
    else ui.text(room, UiLine{{v.said, ink, true}}, UiType::Note);
    if (v.answers != Answers::None)
        for (int i = 0; i < 2; i++)
        {
            const QRect r = ButtonAt(at, i);
            CardParts::PointedPlate(ui, r, 2, 8, (v.answers == Answers::Back) == (i == 1) ? UiColours::OctagonOf(UiState::Picked, rosa) : CardParts::Grey);
            ui.text(r, i ? "Back" : "Learn", UiInks::White, UiType::Note, UiPainter::Centre);
        }
    if (!v.phone) Fitting(ui, QRect(88, 1012, 1120, 28), UiLine{{v.credit, Credit, true}});
}
}

MovesLook::List MovesLook::ListOf(const UiPage& page)
{
    const Places at = PlacesOf(page);
    return {at.list, at.rowHigh, (at.list.height() - ListTop) / at.rowHigh, at.bar};
}

void MovesLook::Paint(UiPage& page, bool rosa, const View& v, const UiPrompts& tips, UiScroll& more, qint64 nowMs, bool keep)
{
    const Places at = PlacesOf(page);
    page.back(UiColours::Shade);
    // the window in pieces, each with what stands on it: a step in the list doesn't draw the figure's side again
    const auto piece = [&](const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw) {
        page.piece(r, key, [&](UiPainter& ui) {
            ui.window(at.window, UiGround::Blueprint(), UiColours::RimViolet);
            Beams(ui, {}, at.window.y() + at.window.height() - 4);
            draw(ui);
        });
    };
    piece(at.head, PictureKey("moves.head") << v.home << tips.key(), [&](UiPainter& ui) { DrawHead(ui, v, tips); });

    PictureKey plate("moves.mon");
    v.plate.add(plate);
    if (!v.phone)
    {
        Add(plate << v.slot, v.offered ? v.offered : v.known[v.slot]);
        piece(at.left, plate, [&](UiPainter& ui) {
            Plate(ui, v.plate);
            DrawWords(ui, at.words, v);
        });
        PictureKey figure("moves.figure");
        v.figure.add(figure);
        page.piece(FigureAt, figure, [&](UiPainter& ui) { Figure(ui, v.figure); });
    }

    PictureKey knows("moves.knows");
    knows << v.slot << (v.picked >= 0);
    for (const std::optional<Move>& m : v.known) Add(knows, m);
    Add(knows, v.offered);
    if (v.phone)
    {
        v.plate.add(knows);
        knows << v.icon.cacheKey();
    }
    piece(at.knows, knows, [&](UiPainter& ui) {
        DrawSlots(ui, at, v, rosa);
        DrawNumbers(ui, at.table, v);
        if (!v.phone) return;
        DrawPhonePlate(ui, at.plate, v);
        DrawWords(ui, at.words, v);
    });

    PictureKey rows("moves.rows");
    rows << v.first << v.all << v.picked;
    for (const Row& row : v.rows) Add(rows << row.when << row.from << row.known, row.move);
    piece(at.right, rows, [&](UiPainter& ui) { DrawRows(ui, at, v, rosa); });
    more.paint(page, QRect(at.list.x(), at.list.y(), 1854 - at.list.x(), at.list.height()), {qreal(v.all), qreal(ListOf(page).rows), qreal(v.first)}, nowMs, keep);

    piece(at.foot, PictureKey("moves.foot") << v.said << v.refused << int(v.answers) << v.credit, [&](UiPainter& ui) { DrawFoot(ui, at, v, rosa); });

    // (a phone's places stand close: each is felt up to the next one)
    const int by = v.phone ? (SlotStep - SlotHigh) / 2 : 0;
    for (int i = 0; i < int(v.known.size()); i++) page.touch(SlotTarget + QString::number(i), SlotAt(at, i).adjusted(0, -by, 0, by));
    for (int i = 0; i < int(v.rows.size()); i++)
        if (!v.rows[i].known) page.touch(RowTarget + QString::number(v.first + i), RowAt(at, i));
    if (v.answers != Answers::None)
    {
        page.touch(Learn, ButtonAt(at, 0));
        page.touch(No, ButtonAt(at, 1));
    }
    if (v.phone) page.touch(Back, PhoneBack());
}
