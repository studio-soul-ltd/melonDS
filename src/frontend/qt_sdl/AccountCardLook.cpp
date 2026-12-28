/*
    Duotone: the pictures /team shows on Discord (see AccountCardLook.h). GPL-3.0, like melonDS.
*/
#include "AccountCardLook.h"

#include <algorithm>
#include <numeric>

#include <QPainter>

#include "MonShapes.h"
#include "UiPainter.h"

namespace
{
namespace CardColours
{
constexpr QRgb Rim = 0xFF6D6996, Rule = 0xFFF8F8F8, Box = 0xFF262445;
constexpr UiInk Prefix = {0xFF8AB4FF, 0xFF142050}, Suffix = {0xFFFF8A94, 0xFF4A1020}, None = {0xFFA8A4C8, 0xFF101020};
constexpr UiInk Of(bool prefix) { return prefix ? Prefix : Suffix; }
}

constexpr UiType Small{0, 2}, Middle{0, 3}, Large{0, 4};
constexpr int Side = 34, Wide = AccountCardLook::Size.width(), High = AccountCardLook::Size.height();
constexpr int TypeStep = 68;

using AccountCardLook::Affix;
using AccountCardLook::Mon;

// The page every picture stands on: whose it is, a line under it, and what it is at the foot
void Ground(UiPainter& ui, const UiLine& title, const QString& command)
{
    ui.window(QRect(0, 0, Wide, High), UiGround::Blueprint(), CardColours::Rim);
    ui.text(QRect(Side, 36, 700, 48), title, Large);
    ui.fill(QRect(Side, 100, Wide - 2 * Side, 2), CardColours::Rule);
    const QRect foot(Side, High - 48, Wide - 2 * Side, 30);
    ui.text(foot, "Duotone", UiInks::Dim, Small);
    ui.text(foot, command, UiInks::Dim, Small, UiPainter::Right);
}

// Its name and its sign, `gap` between them; a long name ends in "…" and the sign stays. How wide it all is
int Name(UiPainter& ui, const QRect& r, const Mon& mon, UiType type, int gap, UiPainter::Align align)
{
    const QString sign = mon.gender == 0 ? QStringLiteral("♂") : mon.gender == 1 ? QStringLiteral("♀") : QString();
    const int signWide = sign.isEmpty() ? 0 : gap + ui.width(sign, type);
    const int wide = std::min(ui.width(mon.name, type), r.width() - signWide);
    const int x = align == UiPainter::Centre ? r.x() + (r.width() - wide - signWide) / 2 : r.x();
    ui.text(QRect(x, r.y(), wide, r.height()), UiLine{{mon.name, UiInks::White, true}}, type);
    if (signWide) ui.text(QRect(x + wide + gap, r.y(), signWide, r.height()), sign, UiInks::Player(mon.gender == 1), type);
    return wide + signWide;
}

void Types(UiPainter& ui, int right, int y, const Mon& mon)
{
    const int count = int(std::count_if(mon.types.begin(), mon.types.end(), [](const QImage& t) { return !t.isNull(); }));
    for (int i = 0; i < count; i++) ui.picture(QPoint(right - TypeStep * (count - i), y), 2, mon.types[i]);
}

// At r's right; beside a long name only the word, without its shape
void Rarity(UiPainter& ui, const QRect& r, int rarity)
{
    constexpr int Shape = 36;
    const QString word = MonShapes::RarityWord(rarity);
    if (ui.width(word, UiType::Small) + Shape <= r.width()) ui.rarity(r, rarity, word, UiPainter::Right);
    else ui.text(r, word, UiInks::Rarity(rarity), UiType::Small, UiPainter::Right);
}

QString Level(const Mon& mon) { return QString("Lv.%1").arg(mon.level); }

void Plate(UiPainter& ui, const QRect& r, const Mon& mon)
{
    ui.card(r, 118, UiState::Plain);
    const auto in = [&](int x, int y, int w, int h) { return QRect(r.x() + x, r.y() + y, w, h); };
    ui.picture(in(8, -12, 0, 0).topLeft(), 4, mon.icon);
    const int nameEnds = 144 + Name(ui, in(144, 14, 300, 44), mon, Middle, 8, UiPainter::Left);
    ui.text(in(144, 62, 120, 30), Level(mon), UiInks::White, Small);
    if (mon.rarity >= 0) Rarity(ui, in(nameEnds + 12, 24, r.width() - 28 - nameEnds - 12, 26), mon.rarity);
    Types(ui, r.width() + r.x() - 28, r.y() + 68, mon);
    if (!mon.affixesOn) return;
    const auto line = [&](int y, const Affix& a) { ui.text(in(28, y, 500, 40), a.name, CardColours::Of(a.prefix), Middle); };
    const auto first = [&](bool prefix) { return std::find_if(mon.affixes.begin(), mon.affixes.end(), [&](const Affix& a) { return a.prefix == prefix; }); };
    int shown = 0;
    for (bool prefix : {true, false})
        if (const auto a = first(prefix); a != mon.affixes.end()) line(130 + 44 * shown++, *a);
    if (!shown) ui.text(in(28, 130, 500, 40), "No affixes", CardColours::None, Middle);
    if (const int more = int(mon.affixes.size()) - shown; more > 0)
        ui.text(in(328, 178, 200, 30), QString("+%1 more").arg(more), UiInks::White, Small, UiPainter::Right);
}

// The affixes' boxes, one under another: two lines of text each. Where that is too high (a longer text, or a Legendary's
// eight), each is only as high as its text and they stand closer; those that still find no room are left out at the end
struct Boxes
{
    static constexpr int Head = 48, Usual = 112, Gap = 12, LeastGap = 4, All = 732, Line = 28;
    std::vector<int> high;           // of those shown
    int gap = Gap;
};

Boxes BoxesFor(const UiPainter& ui, const std::vector<Affix>& affixes, int wide)
{
    std::vector<int> least, usual;
    for (const Affix& a : affixes)
    {
        least.push_back(Boxes::Head + UiText::High(Small) + Boxes::Line * std::max(0, int(ui.lines(a.text, wide, Small).size()) - 1));
        usual.push_back(std::max(Boxes::Usual, least.back()));
    }
    const auto room = [](const std::vector<int>& high) { return Boxes::All - std::accumulate(high.begin(), high.end(), 0); };
    const auto gaps = [](const std::vector<int>& high) { return std::max(0, int(high.size()) - 1); };
    if (room(usual) >= gaps(usual) * Boxes::Gap) return {usual};
    while (room(least) < gaps(least) * Boxes::LeastGap) least.pop_back();
    const int gap = least.size() > 1 ? std::min(room(least) / gaps(least), Boxes::Gap) : Boxes::Gap;
    return {least, gap};
}

template <class Draw>
QImage Picture(const RomArt& art, bool rosa, const Draw& draw)
{
    QImage all(AccountCardLook::Size, QImage::Format_ARGB32_Premultiplied);
    all.fill(Qt::black);
    QPainter p(&all);
    UiPainter ui(p, art, rosa);
    draw(ui);
    return all;
}
}

QImage AccountCardLook::Team(const RomArt& art, const Who& who, const std::vector<Mon>& mons)
{
    return Picture(art, who.rosa, [&](UiPainter& ui) {
        const QString trainer = who.trainer.isEmpty() ? QString() : "Trainer: " + who.trainer;
        Ground(ui, UiLine{{who.player, UiInks::White, true}, {"'s team", UiInks::White}}, "/team");
        ui.text(QRect(Wide - Side - 400, 44, 400, 34), UiLine{{trainer, UiInks::Title, true}}, Middle, UiPainter::Right);
        for (int i = 0; i < 6; i++)
        {
            const QRect r(Side + 578 * (i % 2), 126 + 248 * (i / 2), 556, 232);
            if (i < int(mons.size())) Plate(ui, r, mons[i]);
            else ui.card(r, 118, UiState::Locked);
        }
    });
}

QImage AccountCardLook::One(const RomArt& art, const Who& who, const std::vector<Mon>& mons, int at)
{
    const Mon& mon = mons.at(at);
    return Picture(art, who.rosa, [&](UiPainter& ui) {
        Ground(ui, UiLine{{who.player, UiInks::White, true}, {"'s ", UiInks::White}, {mon.name, UiInks::White, true}}, QString("/team %1").arg(at + 1));
        const QRect left(Side, 0, 436, 0);
        const auto in = [&](int y, int h) { return QRect(left.x(), y, left.width(), h); };
        ui.standing(QPoint(left.center().x(), 512), 4, mon.front);
        Name(ui, in(552, 48), mon, Large, 12, UiPainter::Centre);
        ui.text(in(612, 40), Level(mon), UiInks::White, Middle, UiPainter::Centre);
        if (mon.rarity >= 0) ui.rarity(in(664, 32), mon.rarity, MonShapes::RarityWord(mon.rarity), UiPainter::Centre);
        const int types = mon.types[1].isNull() ? 1 : 2;
        Types(ui, left.center().x() + TypeStep * types / 2, 716, mon);
        if (!mon.affixesOn) return;
        const int x = 504, wide = 664;
        if (mon.affixes.empty()) ui.text(QRect(x, 124, wide, 40), "No affixes", CardColours::None, Middle);
        const Boxes boxes = BoxesFor(ui, mon.affixes, wide - 32);
        int y = 124;
        for (size_t i = 0; i < boxes.high.size(); i++)
        {
            const Affix& a = mon.affixes[i];
            const QRect box(x, y, wide, boxes.high[i]);
            ui.fill(box, CardColours::Box);
            ui.fill(QRect(box.x(), box.y(), 6, box.height()), CardColours::Of(a.prefix).letter);
            ui.text(QRect(box.x() + 24, box.y() + 8, wide - 44, 40), a.name, CardColours::Of(a.prefix), Middle);
            ui.paragraph(QRect(box.x() + 24, box.y() + Boxes::Head, wide - 32, box.height() - Boxes::Head), a.text, UiInks::White, Small, Boxes::Line - UiText::High(Small));
            y += box.height() + boxes.gap;
        }
        if (const size_t more = mon.affixes.size() - boxes.high.size())
            ui.text(QRect(x, High - 48, 300, 30), QString("+%1 more").arg(more), UiInks::White, Small);
    });
}
