// Duotone: the Bag and the party over a battle, in the new look (BattlePanelSideLook.h). GPL-3.0, same as melonDS.
#include "BattlePanelSideLook.h"

#include <algorithm>
#include <cstdlib>
#include <functional>

#include "BattleShapes.h"

namespace SideColours
{
constexpr QRgb Edge = 0xFF000000, Rim = 0xFF5A5A66, HeadTop = 0xFF000000, HeadFoot = 0xFF181818, HeadLine = 0xFF303030;
constexpr QRgb Paper = 0xFFFBFBFB, PaperRim = 0xFF808080, InBattle = 0xFF2468D0, Arrow = 0xFFF8F8F8;
constexpr UiInk Pocket{0xFFF8D878, 0xFF302000}, Count{0xFFF8F8F8, 0xFF000000}, ItemName{0xFF2060D0, 0xFFC0D0F0}, Hp{0xFFFBCB28, 0xFF000000};

// A plate: its rim, and its two halves with a hard step between them
struct Plate { QRgb rim, upper, lower; };
constexpr Plate Light{0xFFFFFFFF, 0xFFE8E8E8, 0xFFD0D0D0}, Dark{0xFF5A5A66, 0xFF303038, 0xFF24242C}, Button{0xFFCBCBCB, 0xFF414141, 0xFF202020},
                Member{0xFF6A6488, 0xFF343045, 0xFF2A2638}, Out{0xFF9A94C0, 0xFF443E5C, 0xFF343045},
                Nates{0xFFA8D8FF, 0xFF3A8CFF, 0xFF1C4F9C}, Rosas{0xFFFFB8C8, 0xFFFF4A6E, 0xFF9C2440};
}

namespace BattleSideLook
{
namespace
{
using namespace BattleShapes;

constexpr int K = 3;   // grid pixels to one of the game's

// ---- the plates ---------------------------------------------------------------------------------------
Shape Octagon(QSize size, int cut)
{
    Shape s(size.height());
    for (int y = 0; y < size.height(); y++)
    {
        const int in = std::max(0, cut - std::min(y, size.height() - 1 - y));
        s[y] = {in, size.width() - 1 - in};
    }
    return s;
}

// Both ends in a point, `cut` deep
Shape Pointed(QSize size, int cut)
{
    Shape s(size.height());
    for (int y = 0; y < size.height(); y++)
    {
        const int in = cut * std::abs(2 * y + 1 - size.height()) / size.height();
        s[y] = {in, size.width() - 1 - in};
    }
    return s;
}

// Leaning to the right by `lean`
Shape Slanted(QSize size, int lean)
{
    Shape s(size.height());
    for (int y = 0; y < size.height(); y++)
    {
        const int in = lean * (2 * y + 1) / (2 * size.height());
        s[y] = {lean - in, size.width() - 1 - in};
    }
    return s;
}

void DrawPlate(UiPainter& ui, const QRect& r, const Shape& shape, const SideColours::Plate& tone)
{
    const Pen pen{ui, r.topLeft(), K};
    pen.shape(shape, SideColours::Edge);
    const Shape rim = Inside(shape, true), ground = Inside(rim, true);
    pen.shape(rim, tone.rim);
    for (int y = 0; y < int(ground.size()); y++)
        if (ground[y].there()) pen.run(ground[y].from, ground[y].to, y, y < int(ground.size()) / 2 ? tone.upper : tone.lower);
}

const SideColours::Plate& Yours(const Card& card) { return card.rosa ? SideColours::Rosas : SideColours::Nates; }
QSize Units(const QRect& r) { return r.size() / K; }

// White paper in a black edge, a grey line round it
QRect DrawPaper(UiPainter& ui, const QRect& r)
{
    ui.fill(r.adjusted(-K, -K, K, K), SideColours::PaperRim);
    ui.fill(r, SideColours::Edge);
    ui.fill(r.adjusted(K, K, -K, -K), SideColours::Paper);
    return r.adjusted(5 * K, K, -5 * K, -K);
}

// ---- one part of the card ---------------------------------------------------------------------------------
void Piece(const Card& card, const QRect& r, const PictureKey& key, const Draw& draw) { card.page.piece(r, key, draw, card.place, QPointF(card.shift, 0)); }

// `r`: its place, a part of the picture's key wherever it is drawn from
PictureKey KeyOf(const char* what, const QRect& r) { return PictureKey(what) << r.x() << r.y() << r.width() << r.height(); }

bool On(const Card& card, const QRect& r) { return card.cursor == r; }

// Last, over its neighbours: the controller's place, or with none what is picked
void PaintBrackets(const Card& card, std::initializer_list<QRect> picked)
{
    const auto round = [&](const QRect& r) {
        const int over = BattleLook::BracketsOver(K);
        Piece(card, r.adjusted(-over, -over, over, over), KeyOf("battle.side.brackets", r), [&](UiPainter& ui) { BattleLook::Brackets(ui, r, K, card.rosa); });
    };
    if (card.cursor) round(*card.cursor);
    else for (const QRect& r : picked) round(r);
}

// The card and its head: a black bar, `pocket` in gold, the page at its right
void PaintCard(const Card& card, const UiGround& ground, const QString& title, const QString& pocket = {}, const QString& page = {})
{
    const QRect r = card.at.card;
    Piece(card, r, KeyOf("battle.side.card", r) << title << pocket << page, [&](UiPainter& ui) {
        ui.fill(r, SideColours::Edge);
        ui.fill(r.adjusted(K, K, -K, -K), SideColours::Rim);
        const QRect in = r.adjusted(2 * K, 2 * K, -2 * K, -2 * K), head(in.topLeft(), QSize(in.width(), 16 * K));
        ui.fill(in, ground);
        ui.fill(QRect(head.x(), head.y(), head.width(), 8 * K), SideColours::HeadTop);
        ui.fill(QRect(head.x(), head.y() + 8 * K, head.width(), 8 * K), SideColours::HeadFoot);
        ui.fill(QRect(head.x(), head.y() + head.height(), head.width(), K), SideColours::HeadLine);
        const QRect words = head.adjusted(3 * K, 0, -4 * K, 0);
        const int wide = ui.text(words, title, BattleLook::White);
        if (!pocket.isEmpty()) ui.text(words.adjusted(wide + 8 * K, 0, 0, 0), pocket, SideColours::Pocket);
        if (!page.isEmpty()) ui.text(words, page, BattleLook::Grey, UiType::Body, UiPainter::Right);
    });
}

// A place with nothing in it
void PaintEmpty(const Card& card, const QRect& r, const Shape& shape)
{
    Piece(card, r, KeyOf("battle.side.empty", r), [&](UiPainter& ui) {
        Faint(ui, card.art, card.rosa, r, [&](UiPainter& on) { DrawPlate(on, r, shape, SideColours::Dark); }, 0.55);
    });
}

enum class Kind { Plain, Main, Off };   // Main: what the card is for, in the player's colour; Off: it can't be pressed now

void PaintButton(const Card& card, const QRect& r, const QString& word, Kind kind = Kind::Plain, int cut = 6)
{
    const bool lit = kind == Kind::Main || On(card, r);
    Piece(card, r, KeyOf("battle.side.button", r) << word << kind << lit << cut, [&](UiPainter& ui) {
        const auto draw = [&](UiPainter& on) {
            DrawPlate(on, r, Pointed(Units(r), cut), lit || kind == Kind::Off ? Yours(card) : SideColours::Button);
            on.text(r, word, BattleLook::White, UiType::Body, UiPainter::Centre);
        };
        if (kind == Kind::Off) Greyed(ui, card.art, card.rosa, r, draw);
        else draw(ui);
    });
}

// ---- the items' three controls -----------------------------------------------------------------------------
void PaintUse(const Card& card, bool can)
{
    const QRect r = card.at.use;
    Piece(card, r, KeyOf("battle.side.use", r) << can, [&](UiPainter& ui) {
        const auto draw = [&](UiPainter& on) {
            DrawPlate(on, r, Octagon(Units(r), 8), Yours(card));
            on.text(r, "USE", SideColours::Count, UiType::Speech, UiPainter::Centre);
        };
        if (can) draw(ui);
        else Greyed(ui, card.art, card.rosa, r, draw);
    });
}

void PaintArrow(const Card& card, const QRect& r, bool right)
{
    const bool lit = On(card, r);
    Piece(card, r, KeyOf("battle.side.arrow", r) << right << lit, [&](UiPainter& ui) {
        DrawPlate(ui, r, Octagon(Units(r), 7), lit ? Yours(card) : SideColours::Button);
        constexpr int Wide = 6, High = 2 * Wide - 1;   // a pixel wider each row, then narrower
        const Pen pen{ui, r.topLeft() + QPoint((r.width() / K - Wide) / 2, (r.height() / K - High) / 2) * K, K};
        const auto row = [&](int y, int from, int to, QRgb colour) {   // from its flat side
            if (to >= from) pen.run(right ? from : Wide - 1 - to, right ? to : Wide - 1 - from, y, colour);
        };
        for (int y = 0; y < High; y++)
        {
            const int wide = Wide - std::abs(y - (Wide - 1));
            row(y, 0, wide - 1, SideColours::Edge);
            row(y, 1, wide - 2, SideColours::Arrow);
        }
    });
}

void PaintAbout(const Card& card, const Items& items)
{
    const QRect r = card.at.desc;
    Piece(card, r.adjusted(-K, -K, K, K), KeyOf("battle.side.about", r) << items.name << items.about << items.count, [&](UiPainter& ui) {
        const QRect in = DrawPaper(ui, r);
        if (items.name.isEmpty())
        {
            ui.text(in, items.about, Words);
            return;
        }
        constexpr int Line = 28;
        const int first = UiText::High(UiType::Body) + K, most = (in.height() - first) / Line;
        const int lines = std::min(int(ui.lines(items.about, in.width(), UiType::Note).size()), most);
        const int y = in.y() + (in.height() - first - lines * Line) / 2;
        const int wide = ui.text(QRect(in.x(), y, in.width(), UiText::High(UiType::Body)), items.name, SideColours::ItemName);
        ui.text(QRect(in.x() + wide + 8 * K, y, in.width() - wide - 8 * K, UiText::High(UiType::Body)), QStringLiteral("×%1").arg(items.count), SideColours::ItemName);
        ui.paragraph(QRect(in.x(), y + first, in.width(), lines * Line + 2), items.about, Words, UiType::Note, Line - UiText::High(UiType::Note));
    });
}

// ---- the party ------------------------------------------------------------------------------------------------
// Ours is never cut: what is too long at the letters' own size stands in smaller ones
UiType Fitting(const UiPainter& ui, const QString& words, int wide) { return ui.width(words) <= wide ? UiType::Body : UiType::Note; }

void DrawMember(UiPainter& ui, const Card& card, const QRect& r, const Member& m, bool picked)
{
    constexpr int Side = 9 * K, Icon = 39 * K, Gap = 3 * K;
    const auto row = [&](int i, int from) { return QRect(r.x() + from, r.y() + (4 + 15 * i) * K, r.width() - Side - from, 14 * K); };
    DrawPlate(ui, r, Slanted(Units(r), 5), picked ? Yours(card) : m.out ? SideColours::Out : SideColours::Member);
    ui.picture(r.topLeft() + QPoint(3, -4) * K, K, m.icon);
    if (m.egg)   // that it is one, and nothing else about it
    {
        ui.text(row(0, Icon), "Egg", BattleLook::White);
        return;
    }

    const QRect first = row(0, Icon);
    const QString sign = m.gender == 0 ? QStringLiteral("♂") : m.gender == 1 ? QStringLiteral("♀") : QString();
    const int shape = m.rarity >= 0 ? 12 * K + Gap : 0, after = sign.isEmpty() ? 0 : ui.width(sign) + 2 * K, room = first.width() - shape - after;
    const int wide = ui.text(QRect(first.topLeft(), QSize(room, first.height())), UiLine{{m.name, BattleLook::White, true}}, Fitting(ui, m.name, room));
    if (after) ui.text(first.adjusted(wide + 2 * K, 0, 0, 0), sign, m.gender == 0 ? BattleColours::Male : BattleColours::Female);
    if (shape) ui.at(K).rarity(QRect(first.x() + first.width() - 12 * K, first.y(), 12 * K, first.height()), m.rarity, QString());

    const QRect second = row(1, Icon);
    ui.text(second, QStringLiteral("Lv%1").arg(m.level), BattleLook::White);
    const int end = second.x() + second.width();
    if (m.status >= 1 && m.status <= 5)
    {
        static const char* const Status[] = {"PAR", "SLP", "FRZ", "BRN", "PSN"};
        const BattleLook::Tag tag{BattleLook::Tag::Kind(m.status - 1), Status[m.status - 1]};
        BattleLook::DrawTag(ui, QPoint(end - BattleLook::TagWidth(ui, tag, K), second.y() - K), tag, K);
    }
    else if (m.out)
    {
        const QString words = QStringLiteral("IN BATTLE");
        const int tag = ui.width(words, UiType::Note) + 12;
        const QRect at(end - tag, second.y() + 4, tag, 34);
        ui.fill(at, SideColours::Edge);
        ui.fill(at.adjusted(2, 2, -2, -2), SideColours::InBattle);
        ui.text(at, words, BattleLook::OnTag, UiType::Note, UiPainter::Centre);
    }

    const QRect third = row(2, Side);
    const int label = ui.text(third, "HP", SideColours::Hp) + Gap;
    const int figures = ui.text(third, m.hp > 0 ? QStringLiteral("%1/%2").arg(m.hp).arg(m.most) : QStringLiteral("fainted"), BattleLook::White, UiType::Body, UiPainter::Right) + Gap;
    ui.at(K).bar(QRect(third.x() + label, third.y() + 5 * K, (third.width() - label - figures) / K * K, 5 * K), m.hp, m.most, UiColours::Edged(UiColours::Hp(m.hp, m.most)));
}

void PaintMember(const Card& card, const QRect& r, const Member& m, bool picked, bool faint)
{
    // (its picture stands a little out of the plate)
    const QRect all = r.adjusted(0, -4 * K, 0, 0);
    PictureKey key = KeyOf("battle.side.member", r) << m.egg << m.out << m.name << m.icon.cacheKey() << m.gender << m.rarity << m.level << m.hp << m.most << m.status << picked << faint;
    Piece(card, all, key, [&](UiPainter& ui) {
        const auto draw = [&](UiPainter& on) { DrawMember(on, card, r, m, picked); };
        if (faint) Faint(ui, card.art, card.rosa, all, draw, 0.5);
        else draw(ui);
    });
}
}

Places::Places(QPoint corner) : card(corner, QSize(Wide, High))
{
    // from inside the card's two rims, in the game's pixels
    const auto at = [&](int x, int y, int wide, int high) { return QRect(corner + QPoint(2 + x, 2 + y) * K, QSize(wide, high) * K); };
    for (int i = 0; i < 4; i++) cats[i] = at(4 + i % 2 * 127, 24 + i / 2 * 108, 124, 102);
    catClose = at(4, 284, 251, 32);
    for (int i = 0; i < Page; i++) items[i] = at(3 + i % 4 * 64, 21 + i / 4 * 64, 61, 61);
    desc = at(3, 216, 186, 58);
    use = at(193, 216, 60, 58);
    prev = at(3, 287, 30, 30);
    close = at(40, 290, 176, 24);
    next = at(223, 287, 30, 30);
    for (int i = 0; i < 6; i++) mons[i] = at(2 + i % 2 * 129, 22 + i / 2 * 64, 126, 60);
    box = at(3, 220, 253, 26);
    switchIn = at(3, 286, 116, 30);
    summary = at(122, 286, 76, 30);
    back = at(201, 286, 55, 30);
    monClose = at(3, 286, 253, 30);
}

void PaintPockets(const Card& card, const std::vector<Pocket>& pockets)
{
    PaintCard(card, UiGround::Dots(card.rosa), "Bag");
    for (size_t i = 0; i < std::min(pockets.size(), std::size(card.at.cats)); i++)
    {
        const QRect r = card.at.cats[i];
        const Pocket& pocket = pockets[i];
        const bool lit = On(card, r);
        Piece(card, r, KeyOf("battle.side.pocket", r) << pocket.name << pocket.kinds << pocket.icon.cacheKey() << lit, [&](UiPainter& ui) {
            DrawPlate(ui, r, Octagon(Units(r), 8), lit ? Yours(card) : SideColours::Light);
            ui.icon(QPoint(r.center().x(), r.y() + 30 * K), 4, pocket.icon);
            const UiInk ink = lit ? BattleLook::White : Words;
            ui.text(QRect(r.x(), r.y() + 60 * K, r.width(), 15 * K), pocket.name, ink, UiType::Body, UiPainter::Centre);
            const QString kinds = pocket.kinds == 0 ? QStringLiteral("empty") : pocket.kinds == 1 ? QStringLiteral("1 kind") : QStringLiteral("%1 kinds").arg(pocket.kinds);
            ui.text(QRect(r.x(), r.y() + 76 * K, r.width(), 12 * K), kinds, ink, UiType::Note, UiPainter::Centre);
        });
    }
    PaintButton(card, card.at.catClose, "Close");
    PaintBrackets(card, {});
}

void PaintItems(const Card& card, const Items& items)
{
    PaintCard(card, UiGround::Dots(card.rosa), "Bag", items.pocket, items.pages > 1 ? QString("%1/%2").arg(items.page + 1).arg(items.pages) : QString());
    for (int i = 0; i < Places::Page; i++)
    {
        const QRect r = card.at.items[i];
        const Shape shape = Octagon(Units(r), 6);
        if (i >= int(items.shown.size()))
        {
            PaintEmpty(card, r, shape);
            continue;
        }
        const Item& item = items.shown[i];
        const bool picked = i == items.picked;
        Piece(card, r, KeyOf("battle.side.item", r) << item.icon.cacheKey() << item.count << picked, [&](UiPainter& ui) {
            DrawPlate(ui, r, shape, picked ? Yours(card) : SideColours::Light);
            ui.icon(QPoint(r.center().x(), r.y() + 26 * K), 4, item.icon);
            const QString count = QStringLiteral("×%1").arg(item.count);
            const int x = std::min(36 * K, 58 * K - ui.width(count));
            ui.text(QRect(r.x() + x, r.y() + 44 * K, r.width() - x, 14 * K), count, SideColours::Count);
        });
    }
    PaintAbout(card, items);
    PaintUse(card, items.usable);
    PaintArrow(card, card.at.prev, false);
    PaintButton(card, card.at.close, "Close");
    PaintArrow(card, card.at.next, true);
    if (items.picked >= 0) PaintBrackets(card, {card.at.items[items.picked]});
    else PaintBrackets(card, {});
}

void PaintParty(const Card& card, const Party& party)
{
    PaintCard(card, UiGround::Blueprint(), QStringLiteral("Pokémon"));
    const bool asks = party.picked >= 0;
    for (int i = 0; i < int(std::size(party.members)); i++)
    {
        const Member& m = party.members[i];
        const QRect r = card.at.mons[i];
        if (!m.there)
        {
            PaintEmpty(card, r, Slanted(Units(r), 5));
            continue;
        }
        const bool picked = i == party.picked;
        PaintMember(card, r, m, picked, m.egg || (m.hp == 0 && !party.forItem) || (asks && !picked));
    }

    const QRect box = card.at.box;
    PictureKey key = KeyOf("battle.side.line", box);
    for (const UiRun& run : party.line) key << run.words;
    Piece(card, box.adjusted(-K, -K, K, K), key, [&](UiPainter& ui) {
        const QRect in = DrawPaper(ui, box);
        const auto fits = [&](const UiLine& line) {
            QString words;
            for (const UiRun& run : line) words += run.words;
            return ui.width(words) <= in.width();
        };
        if (party.shorter.empty() || fits(party.line)) ui.text(in, party.line, fits(party.line) ? UiType::Body : UiType::Note);
        else ui.text(in, party.shorter);
    });

    if (!asks)
    {
        PaintButton(card, card.at.monClose, party.forItem ? "Back" : "Close");
        PaintBrackets(card, {});
        return;
    }
    PaintButton(card, card.at.switchIn, "Switch in", party.can ? Kind::Main : Kind::Off);
    PaintButton(card, card.at.summary, "Summary", Kind::Plain, 5);
    PaintButton(card, card.at.back, "Back", Kind::Plain, 5);
    if (party.can) PaintBrackets(card, {card.at.mons[party.picked], card.at.switchIn});
    else PaintBrackets(card, {card.at.mons[party.picked]});
}
}
