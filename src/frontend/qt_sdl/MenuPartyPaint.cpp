/*
    Duotone: the party in today's look, its layout and painting (GPL-3.0, same as melonDS; the page:
    MenuPartyPage.h).
*/
#include "MenuPartyPage.h"

#include <QPainterPath>
#include <algorithm>

#include "AffixScreens.h"
#include "MenuIcons.h"

namespace PartyScreen
{
namespace
{
QColor Mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}
}  // namespace

// The page on the 1024 x 576 canvas (a phone: 1280 x 576), from the mock-up
struct MenuParty::Layout
{
    const Canvas* c;
    qreal ox, oy;
    bool phone;
    QRectF panel, title, head, strip, close;
    qreal rightX, rightW, actionsTop;
    qreal E = 0;   // units of height past the 576 design: the cards' rows get it
    QRectF at(qreal x, qreal y, qreal w, qreal h) const { return QRectF(ox + c->u(x), oy + c->u(y), c->u(w), c->u(h)); }
    QRectF card(int i) const
    {
        const int col = i % 2, row = i / 2;
        const qreal g = E / 3;   // (a third to each row: half taller cards, half more gap)
        return phone ? at(84 + 392 * col, 92 + (132 + g) * row + g / 4, 380, 122 + g / 2) : at(42 + 308 * col, 82 + (136 + g) * row + g / 4, 296, 124 + g / 2);
    }
    QRectF pickItem() const { return QRectF(rightX, head.top(), rightW, c->u(160)); }   // a pick's item, above everything else on the right
    // a MonUse's pick: the Pokemon picked, under the item, over its one button
    QRectF monUseTarget() const
    {
        const qreal top = pickItem().bottom() + c->u(8);
        return QRectF(rightX, top, rightW, strip.top() - top - c->u(phone ? 64 : 56));
    }
};

MenuParty::Layout MenuParty::layout(const Canvas& c) const
{
    Layout L;
    L.c = &c;
    L.phone = c.phone;
    L.ox = c.area.center().x() - c.u(c.phone ? 640 : 512);
    L.oy = c.top576();
    const qreal E = L.E = c.extraH();
    if (c.phone)
    {
        L.panel = L.at(64, 16, 1200, 544 + E);
        L.title = L.at(84, 34, 1080, 40);
        L.close = L.at(1186, 28, 56, 56);
        L.head = L.at(880, 92, 362, 104);
        L.rightX = L.ox + c.u(880);
        L.rightW = c.u(362);
        L.actionsTop = L.oy + c.u(206);
        L.strip = L.at(84, 494 + E, 772, 48);
    }
    else
    {
        L.panel = L.at(18, 18, 988, 540 + E);
        L.title = L.at(41, 34, 941, 40);
        L.close = L.at(862, 490 + E, 124, 46);
        L.head = L.at(662, 82, 324, 102);
        L.rightX = L.ox + c.u(662);
        L.rightW = c.u(324);
        L.actionsTop = L.oy + c.u(194);
        L.strip = L.at(42, 490 + E, 604, 46);
    }
    return L;
}

void MenuParty::paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    const Theme& t = h.theme();
    const Layout L = layout(c);
    Hits hits;
    affixKey = h.affixKey();
    if (monUse) monUse->setAffixKey(affixKey);
    p.setRenderHint(QPainter::Antialiasing);
    MenuStyle::Dim(p, c);
    MenuStyle::Panel(p, c, L.panel, t);

    if (evPage.up()) { paintEvPage(p, c, t, L, keep); return; }

    // header: the title in the Pokemon accent (the X menu's icon), the hints
    Font(p, c, 24);
    Text(p, L.title, Qt::AlignLeft | Qt::AlignVCenter, "Pokémon", t.accent(AccentPokemon));
    paintTier(p, c, t, QRectF(L.title.left() + p.fontMetrics().horizontalAdvance("Pokémon") + c.u(18), L.title.top(), c.u(220), L.title.height()));
    Font(p, c, 12);
    // (with affixes in the party: how to see them, under the other hints, which move up a little:
    // a controller's button is higher than the words)
    const bool affixes = anyAffixes();
    const QRectF half(L.title.left(), L.title.top(), L.title.width(), L.title.height() / 2);
    if (!c.phone) Text(p, affixes ? half.translated(0, -c.u(4)) : L.title, Qt::AlignRight | Qt::AlignVCenter, hintText(), t.textDim);
    if (affixes) MenuAffixes::Help(p, c, c.phone ? L.title : half.translated(0, half.height()), t, true, affixKey, "a Pokémon", "affixes");

    // the six cards
    for (int i = 0; i < int(data.mons.size()); i++)
    {
        const QRectF r = L.card(i);
        hits.cards.push_back({i, r});
        paintCard(p, c, t, r, i);
    }

    // the right column: the head + the actions (or the pick's item)
    const Mon* m = selected();
    if (data.mode != PickNone) paintPickItem(p, c, t, L);
    else if (m) paintHead(p, c, t, L.head, *m);
    const std::vector<Action> acts = actions();
    qreal y = L.actionsTop;
    if (monUse && m)   // (under the item: the Pokemon picked, then its one button)
    {
        const QRectF r = L.monUseTarget();
        monUse->paintTarget({p, c, t}, r, cursor, monName(*m));
        y = r.bottom() + c.u(8);
    }
    QString section;
    for (size_t i = 0; i < acts.size(); i++)
    {
        const Action& a = acts[i];
        if (!a.section.isEmpty() && a.section != section)
        {
            section = a.section;
            Font(p, c, 10);
            const QRectF lr(L.rightX, y, L.rightW, c.u(18));
            Text(p, lr, Qt::AlignLeft | Qt::AlignVCenter, section.toUpper(), t.textDim);
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(1.5))));
            p.drawLine(QPointF(lr.left() + c.u(96), lr.center().y()), QPointF(lr.right(), lr.center().y()));
            y += c.u(22);
        }
        QRectF r;
        if (a.col >= 0)
        {
            const qreal w = (L.rightW - c.u(8) * (a.cols - 1)) / a.cols;
            r = QRectF(L.rightX + a.col * (w + c.u(8)), y, w, c.u(c.phone ? 48 : 40));
        }
        else r = QRectF(L.rightX, y, L.rightW, c.u(c.phone ? 48 : 40));
        if (a.col < 0 || a.col == a.cols - 1) y += r.height() + c.u(8);
        hits.actions.push_back({a.key, r});
        paintButton(p, c, t, r, a.label, a.accent, a.enabled, zone == Actions && int(i) == actionFocus && modal == NoModal);
    }

    // the bottom row: the message, Close
    MenuStyle::Strip(p, c, L.strip, t, stripText());
    paintButton(p, c, t, L.close, c.phone ? "✕" : "Close", QColor(), true, false, true);
    hits.close = L.close;
    hits.panel = L.panel;
    hits.tier = tierRect;

    if (showsAffixes()) paintAffixes(p, c, t, L, *m, hits);   // (over all of it: it can be wide)
    if (modal == GivePick) paintGivePick(p, c, t, L, hits);
    if (modal == SwapAsk) paintSwapAsk(p, c, t, L, hits);
    if (pick == PickIsDone && monUse) paintUsed(p, c, t, L, hits, keep);
    if (!keep) return;
    lastHits = hits;
    std::vector<QRectF> places(data.mons.size());
    for (const auto& [i, r] : hits.cards)
        if (hasAffixes(data.mons[i]) && !data.tier.affixesOff) places[i] = r;
    cards.setPlaces(std::move(places));
}

void MenuParty::paintEvPage(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, bool keep)
{
    Font(p, c, 24);
    Text(p, L.title, Qt::AlignLeft | Qt::AlignVCenter, "Stats", t.accent(AccentPokemon));
    Font(p, c, 12);
    if (!c.phone) Text(p, L.title, Qt::AlignRight | Qt::AlignVCenter, "◀ ▶ less, more · L 0 · R max · B back", t.textDim);
    const Mon* m = selected();
    const qreal top = L.head.top();
    evPage.paint({p, c, t}, QRectF(L.strip.left(), top, L.rightX + L.rightW - L.strip.left(), L.strip.top() - c.u(8) - top), m ? monName(*m) : QString(), keep);
    MenuStyle::Strip(p, c, L.strip, t, evPage.says());
    paintButton(p, c, t, L.close, c.phone ? "✕" : "Back", QColor(), true, false, true);
    if (!keep) return;
    lastHits = {};
    lastHits.close = L.close;
    lastHits.panel = L.panel;
}

void MenuParty::paintAffixes(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, const Mon& m, Hits& hits)
{
    QRectF& affixCard = hits.affixCard;
    const std::vector<AffixLines::Line>& lines = affixLines.of(m.record);
    affixCard = QRectF(L.rightX, L.head.top(), L.rightW, (c.phone ? L.strip.bottom() : L.close.top() - c.u(8)) - L.head.top());
    const auto inside = [&] { return affixCard.adjusted(c.u(14), c.u(12), -c.u(14), -c.u(12)); };
    const auto words = [&] { return inside().adjusted(0, c.u(32), 0, 0); };
    // (too much to say for the column: over the party too, as far as it takes)
    while (!MenuAffixes::FitsIn(p, c, words(), lines) && affixCard.left() > L.strip.left()) affixCard.setLeft(std::max(L.strip.left(), affixCard.left() - c.u(60)));
    MenuStyle::Panel(p, c, affixCard, t);
    const QRectF in = inside();
    Font(p, c, 17);
    Text(p, QRectF(in.left(), in.top(), in.width() - c.u(104), c.u(24)), Qt::AlignLeft | Qt::AlignVCenter,
         p.fontMetrics().elidedText(monName(m), Qt::ElideRight, int(in.width() - c.u(104))), t.text);
    chip(p, c, QRectF(in.right() - c.u(98), in.top() + c.u(1), c.u(98), c.u(22)), AffixScreens::TierName(m.rarity).toUpper(), AffixScreens::TierColor(m.rarity));
    hits.affixPlaces = MenuAffixes::Paint(p, c, t, words(), lines, [](int) { return true; });
}

void MenuParty::paintPanelBox(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, qreal radius) const
{
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    p.fillPath(path, t.surfaceBand);
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

void MenuParty::paintTypes(QPainter& p, const Canvas& c, QPointF at, qreal h, int species) const
{
    DuoSpeciesFacts sp;
    if (!duo_data_species(u16(species), &sp)) return;
    const int a = sp.types[0], b = sp.types[1];
    for (int k = 0; k < (a == b ? 1 : 2); k++)
    {
        const int type = k ? b : a;
        const QImage ic = GameData::TypeIcon(type);
        const qreal w = ic.isNull() ? h * 3.4 : h * ic.width() / std::max(1, ic.height());
        typeBadge(p, c, QRectF(at.x(), at.y(), w, h), type);
        at.rx() += w + c.u(6);
    }
}

// the game's type icon, or (none exported) a pill in the type's colour with its name
void MenuParty::typeBadge(QPainter& p, const Canvas& c, const QRectF& r, int type) const
{
    const QImage ic = GameData::TypeIcon(type);
    if (!ic.isNull()) { MenuIcons::Draw(p, r, ic); return; }
    static const QColor TypeColors[18] = {
        QColor(0x9F, 0xA1, 0x9F), QColor(0xFF, 0x80, 0x00), QColor(0x81, 0xB9, 0xEF), QColor(0x91, 0x41, 0xCB),
        QColor(0x91, 0x51, 0x21), QColor(0xAF, 0xA9, 0x81), QColor(0x91, 0xA1, 0x19), QColor(0x70, 0x41, 0x70),
        QColor(0x60, 0xA1, 0xB8), QColor(0xE6, 0x28, 0x29), QColor(0x29, 0x80, 0xEF), QColor(0x3F, 0xA1, 0x29),
        QColor(0xFA, 0xC0, 0x00), QColor(0xEF, 0x41, 0x79), QColor(0x3D, 0xCE, 0xF3), QColor(0x50, 0x60, 0xE1),
        QColor(0x62, 0x4D, 0x4E), QColor(0xEF, 0x70, 0xEF)};
    static const char* Names[18] = {"Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel",
                                    "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy"};
    const int t = std::clamp(type, 0, 17);
    QPainterPath path;
    path.addRoundedRect(r, c.u(5), c.u(5));
    p.fillPath(path, TypeColors[t]);
    Font(p, c, r.height() / c.k * 0.55);
    Text(p, r, Qt::AlignCenter, Or(GameData::TypeName(type), Names[t]).toUpper(), MenuStyle::White);
}

void MenuParty::paintHpBar(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int hp, int maxHp, int ghost) const
{
    QPainterPath track;
    track.addRoundedRect(r, r.height() / 2, r.height() / 2);
    p.fillPath(track, t.surfaceBand);
    if (maxHp <= 0) return;
    const qreal f = std::clamp(qreal(hp) / maxHp, 0.0, 1.0), g = std::clamp(qreal(hp + ghost) / maxHp, 0.0, 1.0);
    const QColor col = f > 0.5 ? Duo::Green : f > 0.2 ? Duo::Amber : MenuStyle::Danger;
    if (g > f)
    {
        QPainterPath gp;
        gp.addRoundedRect(QRectF(r.left(), r.top(), r.width() * g, r.height()), r.height() / 2, r.height() / 2);
        QColor gc = col;
        gc.setAlphaF(0.35);
        p.fillPath(gp, gc);
    }
    if (f <= 0) return;
    QPainterPath bar;
    bar.addRoundedRect(QRectF(r.left(), r.top(), std::max(r.height(), r.width() * f), r.height()), r.height() / 2, r.height() / 2);
    p.fillPath(bar, col);
}

void MenuParty::paintCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int i) const
{
    const Mon& m = data.mons[i];
    const bool sel = i == cursor && modal == NoModal && (zone == Cards || data.mode != PickNone || moving >= 0 || sharing >= 0);
    const bool focusOn = i == cursor;
    const QString tag = tagFor(i);
    p.save();
    const bool faded = (m.valid && !m.egg && m.hp == 0) || tag == "NOT ABLE" || (moving >= 0 && i == moving);
    if (faded && !sel) p.setOpacity(0.6);
    const qreal rad = c.u(18);
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    if (focusOn) p.fillPath(path, MenuStyle::SelectionFill(r, t));
    else
    {
        QLinearGradient g(r.topLeft(), r.bottomLeft());   // (a tile's tones: high -> raised)
        g.setColorAt(0, t.surfaceHigh);
        g.setColorAt(0.5, t.surfaceRaised);
        g.setColorAt(1, t.surfaceRaised);
        p.fillPath(path, g);
    }
    if (moving >= 0 && i != moving)   // the others are where it can go (dashed)
    {
        QPen pen(t.frame, std::max<qreal>(1, c.u(2)), Qt::DashLine);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    else if (!focusOn)
    {
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    if (focusOn) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, sel);
    if (!m.valid) { p.restore(); return; }
    const qreal k = r.width() / c.u(296);   // (the phone's cards are wider)
    // the icon in a round badge
    const QRectF badge(r.left() + c.u(10), r.top() + c.u(8), c.u(54), c.u(54));
    p.setPen(Qt::NoPen);
    p.setBrush(t.surfaceBand);
    p.drawEllipse(badge);
    MenuIcons::Draw(p, badge.adjusted(-c.u(6), -c.u(8), c.u(6), c.u(4)), GameData::MonIcon(m.egg ? 0 : m.species));
    // name, gender, Lv, status
    const qreal tx = badge.right() + c.u(12);
    Font(p, c, 17);
    const QString name = monName(m);
    Text(p, QRectF(tx, r.top() + c.u(10), r.width() * 0.5, c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, name, t.text);
    const qreal nw = p.fontMetrics().horizontalAdvance(name);
    if (!m.egg && m.gender < 2)
    {
        Font(p, c, 15);
        Text(p, QRectF(tx + nw + c.u(6), r.top() + c.u(10), c.u(20), c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, m.gender ? "♀" : "♂", m.gender ? Duo::Pink : Duo::Blue);
    }
    Font(p, c, 11);
    if (!m.egg)
    {
        Text(p, QRectF(tx, r.top() + c.u(36), c.u(60), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, QString("Lv %1").arg(m.level), t.textDim);
        const QString st = m.hp == 0 ? QString("FAINTED") : statusName(m.status);
        if (!st.isEmpty() && !monUse) chip(p, c, QRectF(tx + c.u(54), r.top() + c.u(35), c.u(62), c.u(20)), st, m.hp == 0 ? t.textDim : MenuStyle::Danger);
    }
    // top right: the pick's tag, else the tier; under it the held item
    const QRectF tagBox(r.right() - c.u(112), r.top() + c.u(12), c.u(98), c.u(22));
    if (!tag.isEmpty()) chip(p, c, tagBox, tag, tag == "ABLE" ? Duo::Green : tag == "LEARNED" ? Duo::Amber : t.textDim);
    else if (m.rarity > 0 && !m.egg) chip(p, c, tagBox, AffixScreens::TierName(m.rarity).toUpper(), AffixScreens::TierColor(m.rarity));
    if (monUse) monUse->paintOnCard({p, c, t}, r, i);
    else if (!m.egg)
    {
        Font(p, c, 11);
        const QRectF itemBox(r.left() + r.width() * 0.5, r.top() + c.u(36), r.width() * 0.5 - c.u(14), c.u(18));
        if (m.item)
        {
            Text(p, itemBox, Qt::AlignRight | Qt::AlignVCenter, ItemNamed(m.item), t.text);
            const qreal iw = p.fontMetrics().horizontalAdvance(ItemNamed(m.item));
            MenuIcons::Draw(p, QRectF(itemBox.right() - iw - c.u(24), itemBox.top() - c.u(1), c.u(20), c.u(20)), GameData::ItemIcon(m.item));
        }
        else Text(p, itemBox, Qt::AlignRight | Qt::AlignVCenter, "no item", t.textDim);
        // the HP bar (a potion's gain as a ghost), the types, the numbers
        int ghost = 0;
        if (data.mode == PickUse && m.hp > 0 && m.hp < m.maxHp) ghost = 0;   // (the game decides the amount)
        paintHpBar(p, c, t, QRectF(r.left() + c.u(14), r.top() + c.u(64), r.width() - c.u(28), c.u(8)), m.hp, m.maxHp, ghost);
        paintTypes(p, c, QPointF(r.left() + c.u(14), r.top() + c.u(80)), c.u(20) * std::min<qreal>(1.2, k), m.species);
        Font(p, c, 14);
        Text(p, QRectF(r.left(), r.top() + c.u(78), r.width() - c.u(14), c.u(24)), Qt::AlignRight | Qt::AlignVCenter, QString("%1/%2").arg(m.hp).arg(m.maxHp), t.text);
    }
    else
    {
        Font(p, c, 11);
        Text(p, QRectF(tx, r.top() + c.u(38), r.width() - tx + r.left() - c.u(14), c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, "It won't hatch for a while.", t.textDim);
    }
    if (moving == i)
    {
        Font(p, c, 10);
        chip(p, c, QRectF(r.left() + c.u(14), r.bottom() - c.u(26), c.u(72), c.u(18)), "MOVING", t.you);
    }
    p.restore();
}

// The party tier in the header (docs/PARTY_TIER.md Q8): the tier word in its colour, under it
// the count to the next ("2 / 3 Champion", the next tier's word in its colour). Nothing with
// affixes off or before the party is read. All from the engine (PartyTierView.h).
void MenuParty::paintTier(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r)
{
    tierRect = QRectF();
    const PartyTierView::Now& n = data.tier;
    if (!n.known || n.affixesOff) return;
    const QString word = n.tier > 0 ? QString("%1 party").arg(n.word) : QString("No tier");
    Font(p, c, 11);
    const qreal cw = p.fontMetrics().horizontalAdvance(word.toUpper()) + c.u(18);
    const QRectF top(r.left(), r.top() + c.u(1), cw, c.u(19));
    chip(p, c, top, word.toUpper(), n.tier > 0 ? AffixScreens::TierColor(n.tier) : t.textDim);
    const QRectF under(r.left() + c.u(2), top.bottom() + c.u(2), r.width(), c.u(16));
    Font(p, c, 11);
    if (n.next < 0)
        Text(p, under, Qt::AlignLeft | Qt::AlignVCenter, "the highest tier", t.textDim);
    else
    {
        // "2 / 3 Champion": how many of the party reach the next tier, of how many must
        const QString count = QString("%1 / %2 ").arg(n.reach).arg(n.minCount);
        Text(p, under, Qt::AlignLeft | Qt::AlignVCenter, count, t.textDim);
        const qreal x = under.left() + p.fontMetrics().horizontalAdvance(count);
        Text(p, QRectF(x, under.top(), under.right() - x, under.height()), Qt::AlignLeft | Qt::AlignVCenter, n.nextWord, AffixScreens::TierColor(n.next));
    }
    // (a partner's higher tier: it counts, the count is the party's own)
    if (n.partner > n.own)
    {
        Font(p, c, 10);
        Text(p, QRectF(top.right() + c.u(8), top.top(), c.u(120), top.height()), Qt::AlignLeft | Qt::AlignVCenter, "from your partner", t.textDim);
    }
    tierRect = QRectF(r.left(), r.top(), std::max(cw, c.u(110)), r.height());
}

void MenuParty::chip(QPainter& p, const Canvas& c, const QRectF& r, const QString& s, const QColor& col) const
{
    QPainterPath path;
    path.addRoundedRect(r, r.height() / 2, r.height() / 2);
    QColor fill = col;
    fill.setAlphaF(0.18);
    p.fillPath(path, fill);
    Font(p, c, std::max<qreal>(8, r.height() / c.k * 0.55));
    Text(p, r, Qt::AlignCenter, s, col);
}

void MenuParty::paintHead(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Mon& m) const
{
    paintPanelBox(p, c, t, r, c.u(16));
    const QRectF pic(r.left() + c.u(12), r.top() + c.u(12), r.height() - c.u(24), r.height() - c.u(24));
    p.setPen(Qt::NoPen);
    p.setBrush(t.surface);
    p.drawRoundedRect(pic, c.u(12), c.u(12));   // (inside the sunken head box: the page's own tone)
    MenuIcons::Draw(p, pic.adjusted(c.u(2), 0, -c.u(2), 0), GameData::MonIcon(m.egg ? 0 : m.species));
    const qreal x = pic.right() + c.u(14), w = r.right() - x - c.u(12);
    Font(p, c, 17);
    Text(p, QRectF(x, r.top() + c.u(10), w, c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, m.egg ? QString("Egg") : QString("%1  Lv %2").arg(monName(m)).arg(m.level), t.text);
    if (m.egg) return;
    paintTypes(p, c, QPointF(x, r.top() + c.u(40)), c.u(20), m.species);
    Font(p, c, 11);
    const QString ab = GameData::AbilityName(m.ability);
    Text(p, QRectF(x, r.top() + c.u(66), w, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
         m.item ? QString("%1 · %2").arg(ab, ItemNamed(m.item)) : ab, t.textDim);
}

void MenuParty::paintPickItem(QPainter& p, const Canvas& c, const Theme& t, const Layout& L) const
{
    const QRectF r = L.pickItem();
    paintPanelBox(p, c, t, r, c.u(16));
    const qreal pad = c.u(14);
    static const char* titles[] = {"", "GIVE", "USE", "TEACH", "USE", "USE"};
    Font(p, c, 10);
    Text(p, QRectF(r.left() + pad, r.top() + c.u(8), r.width() - 2 * pad, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, titles[std::clamp(data.mode, 0, 5)], t.textDim);
    const int mv = data.mode == PickTeach ? tmMove(data.item) : 0;
    DuoMoveFacts m;
    if (mv && duo_data_move(u16(mv), &m))
    {
        typeBadge(p, c, QRectF(r.left() + pad, r.top() + c.u(34), c.u(64), c.u(22)), m.kind);
        Font(p, c, 16);
        Text(p, QRectF(r.left() + pad + c.u(70), r.top() + c.u(30), r.width() - 2 * pad - c.u(70), c.u(32)), Qt::AlignLeft | Qt::AlignVCenter,
             QString("%1 %2").arg(ItemNamed(data.item), GameData::MoveNamed(mv)), t.text);
        Font(p, c, 10);
        const QString nums = QString("Power %1 · Accuracy %2 · PP %3").arg(m.power ? QString::number(m.power) : QString("—"),
                                                                        m.accuracy ? QString::number(m.accuracy) : QString("—")).arg(m.pp);
        Text(p, QRectF(r.left() + pad, r.top() + c.u(66), r.width() - 2 * pad, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, nums, t.textDim);
        Text(p, QRectF(r.left() + pad, r.top() + c.u(86), r.width() - 2 * pad, r.height() - c.u(92)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, GameData::Text(DUO_TEXT_MOVE_DESCRIPTION, mv), t.textDim);
        return;
    }
    const QRectF pic(r.left() + pad, r.top() + c.u(30), c.u(44), c.u(44));
    MenuIcons::Draw(p, pic, GameData::ItemIcon(data.item));
    Font(p, c, 16);
    Text(p, QRectF(pic.right() + c.u(10), r.top() + c.u(34), r.width() - pic.width() - 3 * pad, c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, ItemNamed(data.item), t.text);
    Font(p, c, 10);
    const QString desc = GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, data.item);
    if (!desc.isEmpty())
        Text(p, QRectF(r.left() + pad, pic.bottom() + c.u(8), r.width() - 2 * pad, r.bottom() - pic.bottom() - c.u(14)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, desc, t.textDim);
}

// a button in the Duotone look: tinted by its accent (none = neutral), the selection when focused
void MenuParty::paintButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, const QColor& accent, bool enabled,
                            bool focused, bool centre) const
{
    p.save();
    const qreal rad = c.u(12);
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    if (!enabled) p.setOpacity(0.45);
    if (focused) p.fillPath(path, MenuStyle::SelectionFill(r, t));
    else
    {
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        const QColor base = accent.isValid() ? Mix(t.surfaceRaised, accent, 0.38) : t.surfaceRaised;
        g.setColorAt(0, base.lighter(112));
        g.setColorAt(1, base);
        p.fillPath(path, g);
        p.setPen(QPen(accent.isValid() ? accent : t.frame, std::max<qreal>(1, c.u(accent.isValid() ? 3 : 2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    if (focused) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
    Font(p, c, centre ? 16 : 15);
    Text(p, centre ? r : r.adjusted(c.u(16), 0, -c.u(10), 0), (centre ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignVCenter,
         p.fontMetrics().elidedText(label, Qt::ElideRight, int(r.width() - c.u(26))), t.text);
    p.restore();
}

void MenuParty::paintGivePick(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits) const
{
    Layout M = L;
    M.oy += c.u(L.E / 2);   // (the box in the middle of a taller page)
    MenuStyle::Shade(p, L.panel.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), 0.5);
    const qreal cx = c.phone ? 640 : 512;
    const QRectF box = M.at(cx - 300, 70, 600, 440);
    hits.modalBox = box;
    MenuStyle::Panel(p, c, box, t);
    Font(p, c, 16);
    const Mon* m = selected();
    Text(p, M.at(cx - 280, 84, 560, 30), Qt::AlignLeft | Qt::AlignVCenter, m ? QString("Give to %1").arg(monName(*m)) : QString("Give"), t.accent(AccentPokemon));
    if (data.bag.empty())
    {
        Font(p, c, 14);
        Text(p, M.at(cx - 280, 200, 560, 40), Qt::AlignCenter, "Nothing in the Bag can be held.", t.textDim);
    }
    const QRectF area = M.at(cx - 280, 124, 94 * GiveCols - 8, 82 * GiveRows - 8);
    hits.giveArea = area;
    giveScroll.layout(c.u(82), GiveRows, (int(data.bag.size()) + GiveCols - 1) / GiveCols);
    giveScroll.step();
    const int first = giveScroll.top() * GiveCols;
    p.save();
    p.setClipRect(area.adjusted(-c.u(4), -c.u(4), c.u(4), c.u(4)));
    for (int i = first; i < int(data.bag.size()) && i < first + GiveCols * giveScroll.drawCount(); i++)
    {
        const int col = (i - first) % GiveCols, row = (i - first) / GiveCols;
        const QRectF r = M.at(cx - 280 + 94 * col, 124 + 82 * row, 86, 74).translated(0, -giveScroll.offsetPx());
        hits.modal.push_back({QString::number(i), r.intersected(area)});
        const bool foc = i == giveFocus;
        QPainterPath path;
        path.addRoundedRect(r, c.u(12), c.u(12));
        p.fillPath(path, foc ? MenuStyle::SelectionFill(r, t) : QBrush(t.surfaceRaised));
        if (foc) MenuStyle::DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, true);
        else { p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2)))); p.drawPath(path); }
        MenuIcons::Draw(p, QRectF(r.left(), r.top() + c.u(6), r.width(), r.height() * 0.48), GameData::ItemIcon(data.bag[i].item));
        Font(p, c, 9);
        Text(p, r.adjusted(0, c.u(4), -c.u(6), 0), Qt::AlignRight | Qt::AlignTop, QString("×%1").arg(data.bag[i].count), t.textDim);
        const QRectF nb(r.left() + c.u(3), r.bottom() - r.height() * 0.36, r.width() - c.u(6), r.height() * 0.32);
        Text(p, nb, Qt::AlignCenter | Qt::TextWordWrap, p.fontMetrics().elidedText(ItemNamed(data.bag[i].item), Qt::ElideRight, int(nb.width() * 1.9)), t.text);
    }
    p.restore();
    if (giveFocus >= 0 && giveFocus < int(data.bag.size()))
    {
        Font(p, c, 11);
        Text(p, M.at(cx - 280, 452, 400, 44), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, data.bag[giveFocus].item), t.textDim);
    }
    const QRectF cancel = M.at(cx + 150, 452, 130, 44);
    hits.modal.push_back({"cancel", cancel});
    paintButton(p, c, t, cancel, "Back", QColor(), true, false, true);
}

void MenuParty::paintSwapAsk(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits) const
{
    Layout M = L;
    M.oy += c.u(L.E / 2);   // (the box in the middle of a taller page)
    MenuStyle::Shade(p, L.panel.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), 0.5);
    const qreal cx = c.phone ? 640 : 512;
    const QRectF box = M.at(cx - 230, 170, 460, 220);
    hits.modalBox = box;
    MenuStyle::Panel(p, c, box, t);
    Font(p, c, 15);
    Text(p, M.at(cx - 206, 186, 412, 110), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, message, t.text);
    const QRectF yes = M.at(cx - 206, 318, 196, 48), no = M.at(cx + 10, 318, 196, 48);
    hits.modal.push_back({"yes", yes});
    hits.modal.push_back({"no", no});
    paintButton(p, c, t, yes, "Yes", QColor(), true, confirmYes, true);
    paintButton(p, c, t, no, "No", QColor(), true, !confirmYes, true);
}

void MenuParty::paintUsed(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits, bool keep) const
{
    Layout M = L;
    M.oy += c.u(L.E / 2);   // (the box in the middle of a taller page)
    MenuStyle::Shade(p, L.panel.adjusted(c.u(2), c.u(2), -c.u(2), -c.u(2)), 0.6);
    const qreal cx = c.phone ? 664 : 512;
    hits.usedOk = monUse->paintResult({p, c, t}, monUse->resultBox(c, M.at(cx - 380, 64, 760, 448), L.panel), keep);
}
}  // namespace PartyScreen
