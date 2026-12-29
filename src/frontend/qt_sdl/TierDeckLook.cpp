#include "TierDeckLook.h"

#include <algorithm>

#include "AffixRoom.h"
#include "CardParts.h"
#include "MonTables.h"
#include "UiShape.h"

// What only these cards have: the olive band, the four tiers' two colours, the affixes' boxes
namespace TierDeckColours
{
constexpr QRgb Dim = 0x99000000, Hatch = 0xFF3C4C10, HatchLine = 0xFF4A5C18, Behind = 0x99060806, CardHigh = 0xFF30303A, CardLow = 0xFF22222A,
               BoxHigh = 0xFFF8F8F8, BoxLow = 0xFFECECEC, Now = 0xFFF8F8F8, Passed = 0xFF8890A0, Coming = 0xFF404650;
constexpr UiInk Kicker = {0xFFD8E890, 0xFF1C2400}, Title = {0xFFF8F8F8, 0xFF1C2400}, Subtitle = {0xFFD8E0B0, 0xFF1C2400}, Unknown = {0xFFFFD080, 0xFF583000},
                Count = {0xFFC0C0C8, 0xFF303030}, Example = {0xFF707880, 0xFFD0D8E0}, Next = {0xFFF8F8F8, 0xFF102840};
struct Tier { QRgb light, dark; };
constexpr Tier Tiers[TierDeckLook::Tiers] = {{0xFF40C060, 0xFF187030}, {0xFF58A8FF, 0xFF1C4F9C}, {0xFFFF7890, 0xFFA02858}, {0xFFF0A020, 0xFF885008}};
struct Side { UiInk ink; QRgb rim; };
constexpr Side Before = {{0xFF2050D0, 0xFFC0D0F8}, 0xFF58A8FF}, After = {{0xFFD02060, 0xFFF8C8D8}, 0xFFFF7890};
constexpr UiColours::Octagon Off = {{0xFF000000, 0xFF505050, 0xFF1E1E1E, 0xFF141414}};
UiGround Ruled() { return {0xFFD7DFE7, {{14, 0, 0xFFDFE7EF, true}}}; }
}

namespace TierDeckLook
{
namespace
{
// Everything here is laid out in the game's pixels, `Dot` of the grid's each
constexpr int Dot = 3;
constexpr UiType Words = UiType::Body;
constexpr UiType Little = {UiType::Body.face, 2};
constexpr int Closer = CardParts::Closer(Dot);
using CardParts::Line, CardParts::TextLine;
constexpr int CardWide = 94, CardHigh = 134, Fan = 54;   // Fan: from one card behind another to the next

constexpr QRect Grid(const QRect& r) { return CardParts::Grid(r, Dot); }

// Where the page's three parts begin. A phone has fewer rows: they move together, nothing gets smaller
struct Rows { int head, body, foot; };
Rows RowsOf(const UiPage& page) { return page.onPhone() ? Rows{2, 59, 245} : Rows{36, 100, 288}; }

// Its band goes from edge to edge of the window, which is more than the page on a phone
void PaintHead(UiPage& page, const QRectF& window, const View& v, int y)
{
    constexpr int High = 54;
    const QRect seen = page.seen(window, Dot), dots(seen.x(), y, seen.width(), High), band = Grid(dots);
    page.piece(band, PictureKey("deck.head") << v.step << v.title << v.subtitle, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        // lines aslant, two pixels in six
        constexpr int Every = 6, Thick = 2;
        QImage hatch(dots.size(), QImage::Format_RGB32);
        for (int row = 0; row < High; row++)
        {
            QRgb* to = reinterpret_cast<QRgb*>(hatch.scanLine(row));
            const bool edge = row == 0 || row == High - 1;
            for (int x = 0; x < hatch.width(); x++)
                to[x] = edge ? UiColours::Black : (x + High - row) % Every < Thick ? TierDeckColours::HatchLine : TierDeckColours::Hatch;
        }
        ui.picture(band.topLeft(), Dot, hatch);
        const auto line = [&](int down, const QString& words, UiInk ink) { ui.text(Grid(QRect(0, y + down, 640, Line)), words, ink, Words, UiPainter::Centre); };
        line(4, QString::fromUtf8("Rare Pokémon  %1/%2").arg(v.step + 1).arg(v.steps), TierDeckColours::Kicker);
        line(20, v.title, TierDeckColours::Title);
        line(36, v.subtitle, TierDeckColours::Subtitle);
    });
}

void PaintButton(UiPage& page, const char* name, const QRect& place, const QString& words, const UiColours::Octagon& tone, UiInk ink)
{
    const QRect r = Grid(place);
    page.piece(r, PictureKey(name) << words << tone.layers[1], [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        CardParts::PointedPlate(ui, r, Dot, 6, tone);
        ui.text(r, words, ink, Words, UiPainter::Centre);
    });
}

// ---- a tier's card ----
void PaintSprite(UiPainter& ui, const Card& c, QPoint corner)
{
    constexpr int Foot = 72;
    ui.picture(corner + QPoint((CardWide - c.from.width()) / 2, Foot - c.from.height()) * Dot, Dot, c.sprite, c.from);
}

// behind: another card lies in front of it, and it stands still
void PaintCard(UiPage& page, const Card& c, int tier, QPoint at, bool behind)
{
    const TierDeckColours::Tier& colour = TierDeckColours::Tiers[tier];
    const QRect card = Grid(QRect(at, QSize(CardWide, CardHigh)));
    const auto on = [&](int x, int y, int wide, int high) { return Grid(QRect(x, y, wide, high)).translated(card.topLeft()); };
    const bool known = !c.sprite.isNull();
    page.piece(card, PictureKey("deck.card") << tier << behind << known << (behind ? c.frame : 0), [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        constexpr int Cut = 7;
        CardParts::CutPlate(ui, card, Dot, Cut, UiColours::Octagon{{UiColours::Black, colour.light, TierDeckColours::CardHigh, TierDeckColours::CardLow}});
        ui.fill(on(8, 3, 78, 3), colour.light);
        ui.fill(on(8, 6, 78, 2), colour.dark);
        if (!known) ui.text(on(0, 10, CardWide, 62), "?", TierDeckColours::Unknown, {UiType::Body.face, 12}, UiPainter::Centre);
        else if (behind) PaintSprite(ui, c, card.topLeft());
        ui.text(on(0, 74, CardWide, Line), c.name, UiInks::White, Words, UiPainter::Centre);
        const int wide = (ui.width(c.share, Words) + Dot - 1) / Dot + 8;
        const QRect tag = on((CardWide - wide) / 2, 91, wide, 14);
        ui.fill(tag, UiColours::Black);
        ui.fill(CardParts::Inset(tag, 1, Dot), colour.dark);
        ui.text(tag, c.share, UiInks::White, Words, UiPainter::Centre);
        ui.text(on(0, 107, CardWide, Line), c.count, TierDeckColours::Count, Words, UiPainter::Centre);
        if (behind) for (const QRect& r : UiShape::Stepped(card, Dot, Cut).region()) ui.fill(r, TierDeckColours::Behind);
    });
    if (behind || !known) return;
    const QRect sprite = on((CardWide - c.from.width()) / 2, 72 - c.from.height(), c.from.width(), c.from.height());
    page.moves(sprite);
    page.piece(sprite, PictureKey("deck.sprite") << tier << c.frame, [&](UiPainter& ui) { PaintSprite(ui, c, card.topLeft()); });
}

// All four beside each other, the middle two a little higher
void PaintAll(UiPage& page, const View& v, int y)
{
    for (int i = 0; i < Tiers; i++)
    {
        const QPoint at(117 + i * 104, y + (i == 0 || i == Tiers - 1 ? 32 : 24));
        PaintCard(page, v.cards[i], i, at, false);
        page.touch(CardTarget(i), Grid(QRect(at, QSize(CardWide, CardHigh))));
    }
}

// The page's tier in front; of the others the nearer one lies over the farther, so each shows a strip to tap
void PaintFan(UiPage& page, const View& v, int y)
{
    constexpr int Left = 34;
    const auto place = [&](int i) { return QPoint(Left + i * Fan, y + (i == v.tier ? 12 : 22)); };
    const auto behind = [&](int i) {
        PaintCard(page, v.cards[i], i, place(i), true);
        page.touch(CardTarget(i), Grid(QRect(place(i) + QPoint(i < v.tier ? 0 : CardWide - Fan, 0), QSize(Fan, CardHigh))));
    };
    for (int i = 0; i < v.tier; i++) behind(i);
    for (int i = Tiers - 1; i > v.tier; i--) behind(i);
    PaintCard(page, v.cards[v.tier], v.tier, place(v.tier), false);
    page.touch(CardTarget(v.tier), Grid(QRect(place(v.tier), QSize(CardWide, CardHigh))));
}

// ---- what is said ----
// Ruled paper in a coloured rim, black round it
void PaintSheet(UiPainter& ui, const QRect& r, QRgb rim)
{
    ui.fill(r, UiColours::Black);
    ui.fill(CardParts::Inset(r, 1, Dot), rim);
    ui.fill(CardParts::Inset(r, 2, Dot), TierDeckColours::Ruled());
}

// The details, in the sheet's own rows: two plates of one height, each a row higher for each line more than two that
// its affix has, and the note under them. A subtitle or line breaks give way where that is too much (AffixRoom.h)
constexpr int Plates = 35, PlateHigh = 48, PlateGap = 4, PlateEdge = 3, PlateWords = 238, NoteWide = 250, Bottom = 172;

struct Plate
{
    int down, high;
    QStringList subtitle, text;
    UiType type;              // theirs
    int beside;               // the subtitle stands on the name's row, so far from its start; 0: under it
    int step() const { return type.scale == Words.scale ? TextLine : UiText::High(type) / Dot; }
    int words() const { return Line + ((beside ? 0 : int(subtitle.size())) + int(text.size())) * step(); }
};
struct Laid
{
    Plate before, after;
    int note;
    bool fits;
};

constexpr const char *BeforeIts = "before its name", *AfterIts = "after its name";

Plate LayPlate(const RomArt& art, const Affix& a, const char* where, int down, AffixRoom as)
{
    if (!AffixRoom::CanGive(a.subtitle, a.text)) as = {};
    constexpr int Space = 4 * Dot;
    Plate plate{down, 0, {}, {}, as.closer ? Little : Words, 0};
    const int wide = PlateWords * Dot;
    if (!as.beside) plate.subtitle = UiText::Wrap(art, a.subtitle, wide, plate.type);
    else if (const int from = UiText::Width(art, a.name, Words) + Space;
             !a.subtitle.isEmpty() && from + UiText::Width(art, a.subtitle, plate.type) + Space + UiText::Width(art, where, Little) <= wide)
    {
        plate.subtitle = {a.subtitle};
        plate.beside = from;
    }
    plate.text = UiText::Wrap(art, as.unbroken ? QString(a.text).replace('\n', ' ') : a.text, wide, plate.type);
    plate.high = std::max(PlateHigh, plate.words() + PlateEdge);
    return plate;
}

Laid LayDetails(const RomArt& art, const View& v)
{
    const int note = int(UiText::Wrap(art, v.note, NoteWide * Dot, Words).size()) * Line;
    const auto lay = [&](const AffixRoom& as) {
        Laid laid{LayPlate(art, v.before, BeforeIts, Plates, as), {}, 0, false};
        laid.after = LayPlate(art, v.after, AfterIts, laid.before.down + laid.before.high + PlateGap, as);
        laid.note = laid.after.down + laid.after.high + PlateGap;
        laid.fits = laid.note + note <= Bottom;
        return laid;
    };
    return AffixRoom::GiveWay(lay({}), lay);
}

void PaintDetails(UiPage& page, const RomArt& art, const View& v, int y)
{
    const TierDeckColours::Tier& colour = TierDeckColours::Tiers[v.tier];
    const QRect sheet = Grid(QRect(312, y, 270, 180));
    PictureKey key("deck.details");
    key << v.tier << v.mon << v.note;
    for (const Affix* a : {&v.before, &v.after}) key << a->name << a->subtitle << a->text;
    page.piece(sheet, key, [&](UiPainter& plain) {
        UiPainter ui = plain.at(Dot);
        // from the paper's corner, inside the rim
        const auto on = [&](int x, int down, int wide, int high) { return Grid(QRect(x + 2, down + 2, wide, high)).translated(sheet.topLeft()); };
        PaintSheet(ui, sheet, colour.light);
        ui.text(on(8, 3, 250, Line), "For example", TierDeckColours::Example, Words);
        ui.text(on(8, 18, 250, Line), UiLine{{v.before.name + " ", TierDeckColours::Before.ink}, {v.mon + " ", UiInks::Ink}, {v.after.name, TierDeckColours::After.ink}}, Words);
        const auto affix = [&](const Plate& plate, const Affix& a, const char* where, const TierDeckColours::Side& side) {
            CardParts::CutPlate(ui, on(6, plate.down, 252, plate.high), Dot, 4, UiColours::Octagon{{UiColours::Black, side.rim, TierDeckColours::BoxHigh, TierDeckColours::BoxLow}});
            const int top = plate.down + (plate.high - plate.words()) / 2;
            const QRect name = on(13, top, PlateWords, Line);
            ui.text(name, a.name, side.ink, Words);
            ui.text(name, where, TierDeckColours::Example, Little, UiPainter::Right);
            int row = top + Line;
            const auto line = [&](const QString& words, UiInk ink) {
                ui.text(on(13, row, PlateWords, plate.type.scale == Words.scale ? Line : plate.step()), words, ink, plate.type);
                row += plate.step();
            };
            if (plate.beside) ui.text(name.adjusted(plate.beside, 0, 0, 0), plate.subtitle.first(), MonTableColours::Aside, plate.type);
            else for (const QString& words : plate.subtitle) line(words, MonTableColours::Aside);
            for (const QString& words : plate.text) line(words, UiInks::Ink);
        };
        const Laid laid = LayDetails(art, v);
        affix(laid.before, v.before, BeforeIts, TierDeckColours::Before);
        affix(laid.after, v.after, AfterIts, TierDeckColours::After);
        ui.paragraph(on(8, laid.note, NoteWide, std::max(2 * Line, Bottom - laid.note)), v.note, {colour.dark, TierDeckColours::Example.shadow}, Words, Closer);
    });
}

// ---- the last page: a Pokemon's box in battle being tapped, the summary's tabs ----
constexpr int Champion = 2;   // the tier of the one that is tapped

void PaintTips(UiPage& page, const View& v, int y)
{
    constexpr int Wide = 252, High = 150, Demo = 20, Said = 74;
    const auto sheet = [&](int x, const char* name, const QString& words, QRgb rim, const std::function<void(UiPainter&, QPoint)>& demo) {
        const QRect r = Grid(QRect(x, y + 12, Wide, High));
        page.piece(r, PictureKey(name) << words, [&](UiPainter& plain) {
            UiPainter ui = plain.at(Dot);
            PaintSheet(ui, r, rim);
            demo(ui, r.topLeft() / Dot);
            const QStringList lines = ui.lines(words, (Wide - 24) * Dot, Words);
            for (int i = 0; i < lines.size(); i++)
                ui.text(Grid(QRect(x + 12, y + 12 + Said + i * TextLine, Wide - 24, Line)), lines[i], UiInks::Ink, Words, UiPainter::Centre);
        });
    };
    constexpr int Left = 60, Right = 328;
    const QRect box(Left + 36, y + 12 + Demo, 180, 38);
    sheet(Left, "deck.battle", v.inBattle, TierDeckColours::Before.rim, [&](UiPainter& ui, QPoint) {
        const TierDeckColours::Tier& colour = TierDeckColours::Tiers[Champion];
        CardParts::CutPlate(ui, Grid(box), Dot, 4, UiColours::Octagon{{UiColours::Black, colour.light, TierDeckColours::CardHigh, TierDeckColours::CardLow}});
        const QRect line(box.x() + 9, box.y() + 5, box.width() - 18, Line);
        ui.text(Grid(line), UiLine{{v.mon + "  ", UiInks::White}, {v.cards[Champion].name, {colour.light, 0xFF303030}}}, Words);
        ui.text(Grid(line), "Lv4", UiInks::White, Words, UiPainter::Right);
        ui.bar(Grid(QRect(line.x(), box.y() + 23, line.width(), 7)), 4, 5, UiColours::Hp(4, 5));
    });
    sheet(Right, "deck.summary", v.inSummary, TierDeckColours::After.rim, [&](UiPainter& ui, QPoint at) {
        constexpr const char* Tabs[] = {"Info", "Stats", "Moves", "Affixes"};
        constexpr int Each = 57;
        for (int i = 0; i < 4; i++) ui.tab(Grid(QRect(at.x() + 13 + i * Each, at.y() + Demo + 6, Each - 2, 24)), Tabs[i], i == 3);
    });

    // the finger: a disc, and a ring that grows from it
    constexpr int Most = 27;
    const QRect tap(box.right() - 72, box.center().y() - Most / 2, Most, Most);
    page.moves(Grid(tap));
    page.piece(Grid(tap), PictureKey("deck.tap") << v.tick, [&](UiPainter& ui) {
        const auto round = [&](int across) { return UiShape::Round(Grid(QRect(tap.x() + (Most - across) / 2, tap.y() + (Most - across) / 2, across, across)), Dot); };
        for (const QRect& r : round(9).region()) ui.fill(r, UiColours::Black);
        for (const QRect& r : round(7).region()) ui.fill(r, TierDeckColours::Now);
        const UiShape ring = round(std::min(Most, 11 + 4 * v.tick));
        if (v.tick + 1 < TapTicks) for (const QRect& r : ring.region() - ring.smaller().region()) ui.fill(r, TierDeckColours::Now);
    });
}

void PaintFoot(UiPage& page, const View& v, int y, bool rosa)
{
    constexpr int Wide = 72, High = 30;
    const bool first = v.step == 0;
    const QRect back(148, y, Wide, High), next(420, y, Wide, High);
    PaintButton(page, Back, back, "Back", first ? TierDeckColours::Off : CardParts::Grey, first ? UiInks::Dim : UiInks::White);
    PaintButton(page, Next, next, v.step + 1 == v.steps ? "Done" : "Next", UiColours::OctagonOf(UiState::Picked, rosa), TierDeckColours::Next);
    if (!first) page.touch(Back, Grid(back));
    page.touch(Next, Grid(next));
    if (!page.onPhone()) CardParts::Cursor(page, "deck.cursor", Grid(next), Dot, rosa);

    // the pages: this one's mark is longer
    constexpr int Mark = 5, Long = 11, Gap = 4;
    const int wide = (v.steps - 1) * (Mark + Gap) + Long;
    const QRect marks((640 - wide) / 2 - 1, y + 11, wide + 2, Mark + 2);
    page.piece(Grid(marks), PictureKey("deck.marks") << v.step << v.steps, [&](UiPainter& ui) {
        int x = marks.x() + 1;
        for (int i = 0; i < v.steps; i++)
        {
            const QRect r = Grid(QRect(x, marks.y() + 1, i == v.step ? Long : Mark, Mark));
            ui.fill(CardParts::Inset(r, -1, Dot), UiColours::Black);
            ui.fill(r, i == v.step ? TierDeckColours::Now : i < v.step ? TierDeckColours::Passed : TierDeckColours::Coming);
            x += r.width() / Dot + Gap;
        }
    });
}
}

bool Fits(const RomArt& art, const View& v) { return v.page != View::Page::Tier || LayDetails(art, v).fits; }

QString CardTarget(int tier) { return QString("deck.card.%1").arg(tier); }

void Paint(UiPage& page, const RomArt& art, const QRectF& window, const View& v, bool rosa)
{
    page.back(TierDeckColours::Dim);
    const Rows rows = RowsOf(page);
    PaintHead(page, window, v, rows.head);
    const QRect skip(520, rows.head + 4, 66, 28);
    PaintButton(page, Skip, skip, "Skip", CardParts::Grey, UiInks::White);
    page.touch(Skip, Grid(skip));
    if (v.page == View::Page::All) PaintAll(page, v, rows.body);
    else if (v.page == View::Page::WhereToRead) PaintTips(page, v, rows.body);
    else
    {
        PaintFan(page, v, rows.body);
        PaintDetails(page, art, v, rows.body);
    }
    PaintFoot(page, v, rows.foot, rosa);
}
}
