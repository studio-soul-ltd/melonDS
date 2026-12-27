/*
    Duotone: the PC page's drawing pieces (GPL-3.0, same as melonDS): MenuPCDraw.h.
*/
#include "MenuPCDraw.h"

#include <cmath>
#include <map>
#include <tuple>
#include <QPaintDevice>

#include "AffixScreens.h"
#include "MenuAffixes.h"
#include "MenuGadgets.h"
#include "PanelStyle.h"

using namespace MenuStyle;
using namespace MenuGadgets;

namespace PcPage
{
const Wall Walls[Wallpapers] = {
    {"Forest", QColor(46, 92, 58), QColor(24, 52, 34)},     {"City", QColor(70, 78, 96), QColor(36, 40, 54)},
    {"Desert", QColor(150, 118, 70), QColor(92, 66, 38)},   {"Savanna", QColor(132, 128, 58), QColor(74, 74, 30)},
    {"Crag", QColor(104, 86, 74), QColor(56, 46, 40)},      {"Volcano", QColor(140, 56, 40), QColor(70, 24, 22)},
    {"Snow", QColor(150, 176, 196), QColor(88, 108, 132)},  {"Cave", QColor(78, 70, 88), QColor(36, 32, 44)},
    {"Beach", QColor(196, 176, 120), QColor(70, 140, 168)}, {"Seafloor", QColor(34, 82, 128), QColor(14, 34, 66)},
    {"River", QColor(56, 120, 140), QColor(30, 70, 86)},    {"Sky", QColor(110, 160, 220), QColor(60, 104, 170)},
    {"Poke Center", QColor(196, 90, 104), QColor(110, 42, 56)}, {"Machine", QColor(86, 96, 110), QColor(40, 46, 56)},
    {"Checks", QColor(92, 92, 120), QColor(54, 54, 76)},    {"Simple", QColor(70, 70, 76), QColor(40, 40, 44)},
};
const char* const Natures[25] = {"Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish",
                                 "Lax", "Timid", "Hasty", "Serious", "Jolly", "Naive", "Modest", "Mild", "Quiet", "Bashful",
                                 "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky"};
const char* const MarkSymbols[6] = {"●", "▲", "■", "♥", "★", "◆"};
const char TierLetter[5] = {' ', 'T', 'G', 'C', 'L'};

void DrawEgg(QPainter& p, const QRectF& r)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor(60, 60, 60), std::max<qreal>(1, r.width() / 14)));
    p.setBrush(QColor(240, 236, 214));
    p.drawEllipse(r);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(120, 190, 120));
    p.drawEllipse(QRectF(r.left() + r.width() * 0.2, r.top() + r.height() * 0.3, r.width() * 0.22, r.height() * 0.16));
    p.drawEllipse(QRectF(r.left() + r.width() * 0.55, r.top() + r.height() * 0.55, r.width() * 0.25, r.height() * 0.17));
    p.restore();
}

void DrawMonIcon(QPainter& p, const QRectF& box, const Mon& m)
{
    const QImage& img = Db().icon(m.species);
    const qreal s = box.width();
    if (m.egg || img.isNull()) DrawEgg(p, QRectF(box.center().x() - s * 0.22, box.center().y() - s * 0.3, s * 0.44, s * 0.56));
    else MenuIcons::Draw(p, box, img);
}

std::pair<qreal, qreal> SelectPulse(qint64 ms)
{
    const qreal k = 0.5 + 0.5 * std::cos(qreal(ms % SelectCycleMs) / SelectCycleMs * 2 * M_PI);
    return {0.75 + 0.25 * k, 0.8 + 0.17 * k};
}

namespace
{
// `m`'s icon's silhouette in `colour` at `px` device pixels (DrawMonIcon's picture, filled):
// made once per (species, egg, size, colour), kept (a handful: the strip's rows and the carried
// icon, white or the swap's blue)
const QImage& Silhouette(const Mon& m, QSize px, QColor colour)
{
    static std::map<std::tuple<int, bool, int, int, QRgb>, QImage> made;
    const auto key = std::make_tuple(int(m.species), m.egg, px.width(), px.height(), colour.rgba());
    if (const auto it = made.find(key); it != made.end()) return it->second;
    if (made.size() >= 64) made.clear();   // (sizes change with the window: the old ones go)
    QImage white(px, QImage::Format_ARGB32_Premultiplied);
    white.fill(Qt::transparent);
    {
        QPainter ip(&white);
        DrawMonIcon(ip, QRectF(QPointF(), QSizeF(px)), m);
        ip.setCompositionMode(QPainter::CompositionMode_SourceIn);
        ip.fillRect(white.rect(), colour);
    }
    return made.emplace(key, std::move(white)).first->second;
}
}

void DrawMonIconSelected(QPainter& p, const QRectF& box, const Mon& m, qint64 ms, QColor colour)
{
    const qreal ratio = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    const QSize px = (box.size() * ratio).toSize();
    if (px.isEmpty()) return;
    const QImage& outline = Silhouette(m, px, colour);
    const auto [bright, alpha] = SelectPulse(ms);
    const qreal w = std::max(1.5, box.width() / 22);
    p.save();
    p.setOpacity(p.opacity() * alpha * bright);
    for (int i = 0; i < 8; i++)
    {
        const qreal a = i * M_PI / 4;
        p.drawImage(QRectF(box.topLeft() + QPointF(std::cos(a) * w, std::sin(a) * w), box.size()), outline);
    }
    p.restore();
    DrawMonIcon(p, box, m);   // (the icon itself as any other: as sharp)
}

void PaintTypes(QPainter& p, QPointF at, const Mon& m, qreal r)
{
    if (m.egg) return;
    const auto ty = Db().typesOf(m.species);
    PanelStyle::TypeBadge(p, at, r, ty[0]);
    if (ty[1] != ty[0]) PanelStyle::TypeBadge(p, at + QPointF(r * 2.4, 0), r, ty[1]);
}

void PaintMonShort(QPainter& p, const Canvas& c, const Theme& t, const QRectF& in, const Mon& m)
{
    const qreal isz = c.u(c.phone ? 84 : 72);
    const QRectF ib(in.left(), in.top(), isz, isz);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(RoundPath(ib, c.u(14)), QColor(10, 12, 18, 120));
    if (m.rarity > 0) { p.setPen(QPen(AffixScreens::TierColor(m.rarity), c.u(2.5))); p.drawPath(RoundPath(ib, c.u(14))); }
    p.restore();
    DrawMonIcon(p, ib, m);
    const qreal x = ib.right() + c.u(10), w = in.right() - x;
    Font(p, c, c.phone ? 20 : 18);
    Text(p, QRectF(x, in.top(), w, c.u(24)), Qt::AlignLeft | Qt::AlignVCenter, monName(m) + (m.shiny ? " ✦" : ""), t.text);
    Font(p, c, 12);
    const QString g = m.egg ? QString() : m.gender == 0 ? QString(" ♂") : m.gender == 1 ? QString(" ♀") : QString();
    Text(p, QRectF(x, in.top() + c.u(24), w, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter,
         m.egg ? QString("An Egg") : QString("%1 · Lv. %2%3").arg(Db().speciesName(m.species)).arg(m.level).arg(g), t.textDim);
    if (m.rarity > 0)
    {
        Font(p, c, 13);
        Text(p, QRectF(x, in.top() + c.u(44), w, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, AffixScreens::TierName(m.rarity).toUpper(),
             AffixScreens::TierColor(m.rarity));
    }
    qreal y = ib.bottom() + c.u(12);
    if (m.egg) return;
    PaintTypes(p, QPointF(in.left() + c.u(10), y + c.u(10)), m, c.u(9));
    Font(p, c, 12);
    const auto ty = Db().typesOf(m.species);
    Text(p, QRectF(in.left() + c.u(26) + (ty[1] != ty[0] ? c.u(22) : 0), y, w + isz, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
         Db().typeNamed(ty[0]) + (ty[1] != ty[0] ? " / " + Db().typeNamed(ty[1]) : QString()), t.textDim);
    y += c.u(26);
    auto row = [&](const QString& k, const QString& v) {
        if (y + c.u(20) > in.bottom()) return;
        Row(p, c, QRectF(in.left(), y, in.width(), c.u(20)), t, k, v);
        y += c.u(22);
    };
    row("Item", m.item ? Db().itemName(m.item) : QString("None"));
    row("Ability", Db().abilityName(m.ability));
    row("Nature", Natures[m.nature]);
    QString marks;
    for (int i = 0; i < 6; i++) if (m.marks & (1 << i)) marks += MarkSymbols[i];
    row("Marks", marks.isEmpty() ? QString("—") : marks);
    const int na = int(m.prefixes.size() + m.suffixes.size());
    if (na) row("Affixes", QString("%1 · hold or Details").arg(na));
}

std::vector<QRectF> PaintMonLong(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Mon& m,
                                 const std::vector<AffixLines::Line>& affixes, const AffixLines::Asked& asked, const AffixLines::Key& key)
{
    // (many affixes: the item and the ability go beside the picture, so they get the room)
    const bool beside = affixes.size() > 4;
    const qreal isz = c.u(c.phone && !beside ? 120 : 104);
    const QRectF ib(r.left(), r.top(), isz, isz);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(RoundPath(ib, c.u(16)), QColor(10, 12, 18, 140));
    if (m.rarity > 0) { p.setPen(QPen(AffixScreens::TierColor(m.rarity), c.u(3))); p.drawPath(RoundPath(ib, c.u(16))); }
    p.restore();
    DrawMonIcon(p, ib, m);
    const qreal x = ib.right() + c.u(16), w = r.right() - x;
    Font(p, c, 24);
    Text(p, QRectF(x, r.top(), w, c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, monName(m) + (m.shiny ? " ✦" : ""), t.text);
    Font(p, c, 14);
    if (m.egg) { Text(p, QRectF(x, r.top() + c.u(34), w, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter, "An Egg. Keep it in the party to hatch it.", t.textDim); return {}; }
    // "Prefix Species Suffix" in the tier colour, as the summary card
    QString full = Db().speciesName(m.species);
    if (!m.prefixes.empty()) full = Db().affixName(m, m.prefixes[0]) + " " + full;
    if (!m.suffixes.empty()) full += " " + Db().affixName(m, m.suffixes[0]);
    Text(p, QRectF(x, r.top() + c.u(32), w, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
         QString("%1 · Lv. %2 · %3").arg(full).arg(m.level).arg(Natures[m.nature]), t.textDim);
    if (m.rarity > 0)
    {
        Font(p, c, 16);
        Text(p, QRectF(x, r.top() + c.u(56), w, c.u(22)), Qt::AlignLeft | Qt::AlignVCenter, AffixScreens::TierName(m.rarity).toUpper(), AffixScreens::TierColor(m.rarity));
    }
    PaintTypes(p, QPointF(x + c.u(10), r.top() + c.u(92)), m, c.u(10));
    qreal y = ib.bottom() + c.u(14);
    const qreal half = r.width() / 2 - c.u(8), right = r.center().x() + c.u(8);
    Row(p, c, beside ? QRectF(right, r.top() + c.u(56), half, c.u(20)) : QRectF(r.left(), y, half, c.u(20)), t, "Item",
        m.item ? Db().itemName(m.item) : QString("None"));
    Row(p, c, QRectF(right, beside ? r.top() + c.u(80) : y, half, c.u(20)), t, "Ability", Db().abilityName(m.ability));
    if (!beside) y += c.u(30);
    Caption(p, c, QRectF(r.left(), y, r.width(), c.u(18)), t, "AFFIXES");
    y += c.u(22);
    if (affixes.empty())
    {
        Font(p, c, 13);
        Text(p, QRectF(r.left(), y, r.width(), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter, "None: a plain Pokemon.", t.textDim);
        return {};
    }
    MenuAffixes::Help(p, c, QRectF(r.left() + c.u(90), y - c.u(22), r.width() - c.u(90), c.u(18)), t, true, key, "an affix");
    return MenuAffixes::Paint(p, c, t, QRectF(r.left(), y, r.width(), r.bottom() - y), affixes, [&](int i) { return asked.numbers(i); });
}
}  // namespace PcPage
