/*
    Duotone: the summary's card, tabs, sprite, party strip and the name beside a type (GPL-3.0, same as
    melonDS). What they are: AffixScreens.h; the tabs' pages: SummaryTabsPaint.cpp.
*/
#include "AffixScreens.h"

#include <QPainterPath>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>

#include "AffixHelp.h"
#include "AffixStats.h"
#include "GameData.h"
#include "MenuScreens.h"
#include "SpriteCredits.h"
#include "SummaryToday.h"
#include "TouchControls.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace SummaryToday;

// --- painting -------------------------------------------------------------------------------

QImage AffixScreens::icon(int sp) { return GameData::MonIconSheet(sp); }
QImage AffixScreens::typeIcon(int t) { return GameData::TypeIcon(t); }

void AffixScreens::paint(QPainter& p, int winW, int winH, bool keepRects)
{
    if (look && summaryShown()) return paintLook(p, winW, winH, keepRects);
    // into the top screen's place (all of the window in "top only"); a picture of another size
    // (screenshot, recorder) is the top screen alone
    QRectF a = keepRects && !area.isEmpty() ? area : QRectF(0, 0, winW, winH);
    // Both screens shown (the user's Mac: "Even" sizing, 2026-12-01): the top screen is a small
    // 4:3 box (a quarter of a big window or less), and the 16:9 summary fitted into it came out at
    // under half size. The summary takes the whole window instead, with the phone's button column
    // (previous / next Pokemon, Back: the touch screen's buttons are under it), like the battle
    // panel and the bag, which use the whole window too. The party card keeps the top screen's
    // band across the window (the plates on the touch screen are what's used there).
    const bool both = keepRects && !area.isEmpty() && !bottomArea.isEmpty() && !Phone();
    const bool stacked = both && (bottomArea.top() >= area.bottom() - 2 || bottomArea.bottom() <= area.top() + 2);
    if (stacked && !summaryShown()) a = QRectF(0, area.top(), winW, area.height());
    QRectF strip;   // the summary's button column (phone; both screens shown)
    if (keepRects && (Phone() || both))
    {
        if (summaryShown())
        {
            // the whole window less the cutout (the controls are hidden), buttons down the right
            const QRectF full = Phone() ? TouchControls::FullArea(winW, winH) : QRectF(0, 0, winW, winH);
            const qreal sw = std::clamp(full.width() * 0.11, 64.0, 110.0);
            strip = QRectF(full.right() - sw, full.top(), sw, full.height());
            a = QRectF(full.left(), full.top(), full.width() - sw, full.height());
        }
        else if (Phone())
        {
            const QRectF safe = TouchControls::SafeArea(winW, winH);
            if (!safe.isEmpty()) a = a.intersected(safe);   // the party card: clear of the controls
        }
    }
    // on whole device pixels (a fraction left a line of the game's picture at an edge, and moved
    // the sprite's pixels off the device's)
    {
        const qreal d = DeviceScale(p);
        const qreal l = std::floor(a.left() * d) / d, t = std::floor(a.top() * d) / d;
        a = QRectF(l, t, std::ceil(a.right() * d) / d - l, std::ceil(a.bottom() * d) / d - t);
    }
    if (keepRects) drawnArea = strip.isEmpty() ? a : a.united(strip);
    for (TypeHit& h : typeDrawn) h = TypeHit();   // (paintSummary / its tabs fill the ones drawn)
    tipDrawn = QRectF();
    // The painter's world as given isn't always the window: only the selection's rim repainted is a
    // small picture of its own, moved to its corner (Screen.cpp), and a dense display's is scaled
    const QTransform toWindow = p.transform().inverted();
    p.save();
    if (!strip.isEmpty()) p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);
    p.translate(a.topLeft());
    p.setClipRect(QRectF(0, 0, a.width(), a.height()));
    inkDrawn.clear();
    affixCardsDrawn.clear();
    affixCardsInkDrawn.clear();
    InkOut = &inkDrawn;   // (the summary's own text only: where the type name's label mustn't go)
    if (summaryShown()) paintSummary(p, a.width(), a.height(), keepRects);
    else if (partyShown()) paintParty(p, a.width(), a.height());
    InkOut = nullptr;
    if (summaryShown()) paintSummaryOverlays(p, a.width(), a.height());   // (drawn over it, not noted)
    p.restore();
    if (keepRects)
    {
        for (QRectF& r : tabRects) r.translate(a.topLeft());
        spriteRect.translate(a.topLeft());
        // the extras' tap areas (SummaryExtras.cpp), drawn at the summary's origin
        for (QRectF& r : moveRects) r.translate(a.topLeft());
        for (QRectF& r : markRects) r.translate(a.topLeft());
        for (QRectF& r : stripRects) r.translate(a.topLeft());
        swapButton.translate(a.topLeft());
        changeButton.translate(a.topLeft());
        detailRect.translate(a.topLeft());
        cardRect.translate(a.topLeft());
        // the type icons' tap areas and the name's label (window coordinates)
        for (int i = 0; i < TypeSlots; i++) { typeRects[i] = typeDrawn[i]; typeRects[i].rect.translate(a.topLeft()); }
        tipRect = tipDrawn.isEmpty() ? QRectF() : tipDrawn.translated(a.topLeft());
        const auto inWindow = [&](std::vector<QRectF> rects) {
            for (QRectF& r : rects) r = toWindow.mapRect(r);
            return rects;
        };
        inkRects = inWindow(inkDrawn);
        for (QRectF& r : affixCardsDrawn) r.translate(a.topLeft());
        asked.setPlaces(std::move(affixCardsDrawn));
        affixCardsInk = inWindow(affixCardsInkDrawn);
    }
    if (keepRects)
    {
        for (QRectF& r : phoneButtons) r = QRectF();
        if (!strip.isEmpty()) paintPhoneButtons(p, strip);
    }
}

// The phone summary's buttons (a column on the right): previous / next Pokemon and Back, in the
// game-style buttons (GameButton) with the Duotone outline; ~44+ units tall each.
void AffixScreens::paintPhoneButtons(QPainter& p, const QRectF& strip)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal gap = 10, bw = strip.width() - 2 * gap;
    const qreal bh = std::min<qreal>((strip.height() - 4 * gap) / 3, 110);
    const qreal top = strip.top() + (strip.height() - (3 * bh + 2 * gap)) / 2;
    static const char* Labels[3] = {"\u25B2", "\u25BC", "Back"};
    const QColor colors[3] = {Duo::Blue, Duo::Blue, Duo::Pink};
    for (int i = 0; i < 3; i++)
    {
        const QRectF r(strip.left() + gap, top + i * (bh + gap), bw, bh);
        phoneButtons[i] = r;
        const bool held = steps.pressing() == (i == 0 ? SummarySteps::Up : i == 1 ? SummarySteps::Down : SummarySteps::B);
        GameButton(p, r.toRect(), held ? colors[i].lighter(130) : colors[i], 10);
        Text(p, r, Qt::AlignCenter, QString::fromUtf8(Labels[i]), i == 2 ? 16 : 22, 1, Duo::Text, false);
    }
    p.restore();
}

// "Summary A · Tabs" (the user's pick, 2026-12-01): the Pokemon's card on the left, tabs right.
void AffixScreens::paintSummary(QPainter& p, qreal winW, qreal winH, bool keepRects)
{
    const Mon& m = summary.mon;
    const Canvas c = Fit(winW, winH);
    const qreal s = c.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);
    const QColor tier = TierColor(m.rarity);
    const bool plain = m.rarity == 0;

    // ---- the card: border + glow in the tier colour (plain: the Duotone line, no glow)
    const QRectF card = c.r(32, 22, 330, 532);
    if (!plain)
        for (int k = 6; k >= 1; k--)
        {
            QColor g = tier;
            g.setAlpha(14);
            Rounded(p, card.adjusted(-k * 4 * s, -k * 4 * s, k * 4 * s, k * 4 * s), (18 + k * 4) * s, g);
        }
    Rounded(p, card.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 21 * s, Duo::Edge);
    QLinearGradient cg(card.topLeft(), card.bottomRight());
    cg.setColorAt(0, plain ? Duo::Card : QColor((tier.red() + 3 * 30) / 4, (tier.green() + 3 * 40) / 4, (tier.blue() + 3 * 64) / 4));
    cg.setColorAt(1, QColor(26, 28, 36));
    Rounded(p, card, 18 * s, cg, plain ? Duo::Line : tier, 3 * s);
    // the sprite panel: the Pokemon's icon, big and pixel-sharp
    const QRectF pic = c.r(46, 36, 302, 230);
    QRadialGradient rg(pic.center() + QPointF(0, 20 * s), pic.width() * 0.6);
    rg.setColorAt(0, QColor(42, 53, 80));
    rg.setColorAt(1, QColor(31, 36, 48));
    Rounded(p, pic, 12 * s, rg, QColor(44, 58, 90), 1 * s);
    paintSprite(p, c.r(56, 46, 282, 184), s, m, keepRects);
    if (m.shiny && !m.egg) Text(p, QRectF(pic.right() - 96 * s, pic.top() + 8 * s, 86 * s, 18 * s), Qt::AlignRight | Qt::AlignVCenter, "SHINY", 13, s, Duo::Pink);
    QString where = m.gender == 0 ? QString::fromUtf8("♂") : m.gender == 1 ? QString::fromUtf8("♀") : QString();
    where += (where.isEmpty() ? "" : " · ") + QString(Natures[m.nature]);
    const QString pl = GameData::Text(DUO_TEXT_PLACE, m.metPlace);
    if (!pl.isEmpty() && m.metLevel) where += QString(" · Caught on %1, Lv %2").arg(pl).arg(m.metLevel);
    Text(p, QRectF(pic.left() + 8 * s, pic.bottom() - 34 * s, pic.width() - 16 * s, 24 * s), Qt::AlignCenter, where, 13, s, Duo::Dim);
    // the tier word, the nickname, the full affixed name
    if (!plain) Text(p, c.r(46, 278, 302, 20), Qt::AlignLeft | Qt::AlignVCenter, TierName(m.rarity).toUpper(), 15, s, tier);
    Text(p, c.r(46, 298, 302, 34), Qt::AlignLeft | Qt::AlignVCenter, m.nicknamed ? m.nickname : speciesName(m.species), 26, s, Duo::Text);
    Text(p, c.r(46, 334, 302, 40), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, fullName(m), 15, s, Duo::Dim, false);
    // its types, ability and held item
    {
        DuoSpeciesFacts ty;
        if (duo_data_species(u16(m.species), &ty))
        {
            // our type badges, 30 across, on the line under the full name (tap one: its name,
            // paintTypeTip; slots 0-1 = the card's)
            qreal x = 46;
            for (int k = 0; k < (ty.types[0] == ty.types[1] ? 1 : 2); k++)
            {
                const int t = ty.types[k];
                const QRectF at = c.r(x, 375, 30, 30);
                typeDrawn[k] = TypeHit{TypeMark(p, at.left(), at.center().y(), at.height(), t, typeIcon(t)), t};
                x += TypeMarkStep(t, 30, 10);
            }
        }
        Text(p, c.r(46, 408, 302, 20), Qt::AlignLeft | Qt::AlignVCenter, GameData::AbilityName(m.ability), 14, s, Duo::Text);
        const QString item = m.item ? GameData::ItemName(m.item) : QString();
        Text(p, c.r(46, 408, 302, 20), Qt::AlignRight | Qt::AlignVCenter, item.isEmpty() ? QString("No item") : item, 14, s, Duo::Dim);
    }
    // level, the level cap and the EXP bar (amber and full when capped)
    bool capped = false;
    const QString capText = capLine(m, capped);
    Text(p, c.r(46, 440, 90, 24), Qt::AlignLeft | Qt::AlignVCenter, QString("Lv %1").arg(m.level), 16, s, Duo::Text);
    Text(p, c.r(120, 436, 228, 34), Qt::AlignRight | Qt::AlignVCenter | Qt::TextWordWrap, capText, 12, s, Duo::Amber, false);
    const QRectF bar = c.r(46, 474, 302, 8);
    Rounded(p, bar, 4 * s, QColor(39, 45, 59));
    double frac = 1;
    if (!capped && m.level < 100)
    {
        const u32 lo = duo_data_level_exp(u16(m.species), u8(m.level)), hi = duo_data_level_exp(u16(m.species), u8(m.level + 1));
        frac = hi > lo ? std::clamp(double(m.exp - std::min(m.exp, lo)) / double(hi - lo), 0.0, 1.0) : 1.0;
    }
    if (frac > 0) Rounded(p, QRectF(bar.x(), bar.y(), bar.width() * frac, bar.height()), 4 * s, capped ? Duo::Amber : Duo::Blue);
    Text(p, c.r(46, 484, 302, 20), Qt::AlignLeft | Qt::AlignVCenter, capped ? QString("EXP held at the cap") :
         m.level < 100 ? QString("%1 EXP to Lv %2").arg(duo_data_level_exp(u16(m.species), u8(m.level + 1)) - std::min(m.exp, duo_data_level_exp(u16(m.species), u8(m.level + 1)))).arg(m.level + 1) : QString(), 12, s, Duo::Dim);

    paintStrip(p, c.o, s, m, keepRects);   // the party strip

    // ---- tabs: Info / Stats / Moves / Affixes N
    const int cur = tabNow();
    const int total = int(m.prefixes.size() + m.suffixes.size());
    const QString tabNames[4] = {"Info", "Stats", "Moves", total ? QString("Affixes %1").arg(total) : QString("Affixes")};
    // Phone (2026-12-03, the lead's mock-up build/mockups/A/summary-phone.png): the tabs are 56
    // units tall (a finger's size; the PC's 40), so the panel below starts 16 lower and the tabs'
    // contents start 16 lower too (paintMovesTab packs its rows on the phone to fit). PC unchanged.
    const bool tallTabs = Phone();
    const qreal tabH = tallTabs ? 56 : 40, drop = tabH - 40;
    qreal tx = 384;
    for (int i = 0; i < 4; i++)
    {
        const qreal tw = i == 3 ? 128 : 92;
        const QRectF r = c.r(tx, 22, tw, tabH);
        if (keepRects) tabRects[i] = r;
        if (i == cur)
        {
            Rounded(p, r.adjusted(-2 * s, -2 * s, 2 * s, 2 * s), 12 * s, Duo::Blue);
            Rounded(p, r, 10 * s, QColor(42, 36, 64), Duo::Pink, 2 * s);
        }
        else Rounded(p, r, 10 * s, Duo::Card, Duo::Line, 2 * s);
        if (i == cur)   // the screen's accent (STYLE.md: Summary = the Pokemon icon's orange) under the tab
            Rounded(p, QRectF(r.left() + 10 * s, r.bottom() - 6 * s, r.width() - 20 * s, 4 * s), 2 * s,
                    MenuStyle::ForPlayer(rosa).accent(MenuStyle::AccentPokemon));
        Text(p, r, Qt::AlignCenter, tabNames[i], tallTabs ? 18 : 16, s, i == cur ? Duo::Text : Duo::Dim);
        tx += tw + 8;
    }
    const bool numbersHelp = cur == 3 && total;
    if (!Phone())
    {
        QString hint = QString::fromUtf8("L/R: tabs · ▲▼: Pokémon");
        if (moveMode) hint = grab >= 0 ? QString::fromUtf8("▲▼, A: swap · B: cancel") : QString::fromUtf8("▲▼ · A: pick up · B: done");
        else if (markMode) hint = QString::fromUtf8("◀▶ · A: mark · B: done");
        else if (cur == 2 && extrasOn()) hint = QString::fromUtf8("A: reorder · L/R: tabs");
        else if (cur == 0 && extrasOn()) hint = QString::fromUtf8("A: markings · L/R: tabs");
        // (with affixes: how to see their numbers under it)
        Text(p, c.r(tx, numbersHelp ? 17 : 22, 992 - tx, numbersHelp ? 20 : 40), Qt::AlignRight | Qt::AlignVCenter, hint, 13, s, Duo::Dim);
    }
    if (numbersHelp)
        AffixHelp::Paint(p, c.r(tx, Phone() ? 40 : 43, 992 - tx, 20), true, AffixLines::HelpFor(affixKey, "an affix"), affixKey.pads,
                         [&](const QRectF& at, int flags, const QString& t) { Text(p, at, flags, t, 13, s, Duo::Dim, false); },
                         [&](const QString& t) { return LabelWidth(p, t, 13 * s); });

    // ---- the tab's panel (a DuoCard: dark, the blue-to-pink line on top)
    const QRectF panel = c.r(384, 74 + drop, 608, 480 - drop);
    DuoCard(p, panel, 14 * s);
    const qreal px = 404, pw = 568;
    qreal y = 96 + drop;
    if (cur == 0) paintInfoTab(p, c.o, s, px, pw, y, m, keepRects);   // Info + the Trainer Memo (SummaryTabsPaint.cpp)
    else if (cur == 1)   // Stats: the value, the EV bar and the EVs (IVs are 31 in Duotone)
    {
        int evTotal = 0;
        const int inc = m.nature / 5, dec = m.nature % 5;
        const AffixStats with = AffixStats::Of(m.record, affixesOn);   // (the battle's numbers)
        for (int k : ShowOrder)
        {
            evTotal += m.evs[k];
            QColor lab = Duo::Dim;
            if (k > 0 && inc != dec && k - 1 == inc) lab = QColor(240, 120, 110);
            if (k > 0 && inc != dec && k - 1 == dec) lab = Duo::Blue;
            Text(p, c.r(px, y, 120, 30), Qt::AlignLeft | Qt::AlignVCenter, StatShort[k], 16, s, lab);
            const QString v = k == 0 ? QString("%1/%2").arg(m.hp).arg(m.stats[0]) : QString::number(with.shown[k]);
            Text(p, c.r(px + 120, y, 100, 30), Qt::AlignRight | Qt::AlignVCenter, v, 17, s, with.changed(k) ? Duo::Pink : Duo::Text);
            if (with.changed(k))   // what the affix adds, under the EV bar
                Text(p, c.r(px + 240, y + 23, 328, 18), Qt::AlignLeft | Qt::AlignVCenter, with.line(k), 13, s, Duo::Pink);
            const QRectF eb = c.r(px + 240, y + 11, 220, 8);
            Rounded(p, eb, 4 * s, QColor(39, 45, 59));
            if (m.evs[k]) Rounded(p, QRectF(eb.x(), eb.y(), eb.width() * std::min(1.0, m.evs[k] / 252.0), eb.height()), 4 * s, Duo::Green);
            Text(p, c.r(px + 470, y, 98, 30), Qt::AlignRight | Qt::AlignVCenter, QString("%1 EV").arg(m.evs[k]), 14, s, Duo::Dim);
            y += 46;
        }
        y += 6;
        int ivMin = 31;
        for (int v : m.ivs) ivMin = std::min(ivMin, v);
        Text(p, c.r(px, y, pw, 26), Qt::AlignLeft | Qt::AlignVCenter, QString("EVs %1 / 510").arg(evTotal), 16, s, Duo::Text);
        Text(p, c.r(px, y, pw, 26), Qt::AlignRight | Qt::AlignVCenter,
             ivMin == 31 ? QString("IVs 31 in every stat") : QString("IVs %1 %2 %3 %4 %5 %6").arg(m.ivs[0]).arg(m.ivs[1]).arg(m.ivs[2]).arg(m.ivs[4]).arg(m.ivs[5]).arg(m.ivs[3]),
             14, s, Duo::Dim);
    }
    else if (cur == 2) paintMovesTab(p, c.o, s, px, pw, y, m, keepRects);   // the moves, their details, reordering
    else paintAffixesTab(p, c.o, s, QRectF(px, y, pw, panel.height() / s + 74 + drop - y - 10), m);   // (SummaryTabsPaint.cpp)
    p.restore();
}

// What's drawn over the summary once its content has been painted and its text noted (paint():
// InkOut is off by then, so none of this counts as the summary's text): a tapped type icon's name,
// placed where it covers none of that text, then the sprite's credits while they're held.
void AffixScreens::paintSummaryOverlays(QPainter& p, qreal winW, qreal winH)
{
    const Mon& m = summary.mon;
    const Canvas c = Fit(winW, winH);
    const qreal s = c.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);   // (as inside paintSummary, where these were drawn before)
    paintTypeTip(p, s, winW, winH);
    // the sprite's credits (SpriteCredits.h): beside the sprite, over the card
    if (creditsShown && !m.egg)
        SpriteCredits::PaintCard(p, c.r(56, 46, 282, 184), QRectF(8 * s, 8 * s, winW - 16 * s, winH - 16 * s),
                                 SpriteCredits::CardFor(m.species, m.form, creditsBack, m.shiny, m.egg), s, rosa);
    p.restore();
}

namespace { const qreal Crouch = 0.14, Land = 0.86; }   // of a flip (AffixScreens::flip): where the crouch ends, where it lands

// the flip: crouch, jump with the turn, land
AffixScreens::Turn AffixScreens::turnNow() const
{
    const qreal f = flipProgress();
    Turn t;
    // the side shown: during a flip the old side until the top of the hop, then the new one
    t.back = f >= 0.5 || (f < 0 && flipStart >= 0) ? !showBack : showBack;   // (the second: ended, not yet noted by update())
    if (f < 0) return t;
    if (f < Crouch) { const qreal q = std::sin(f / Crouch * M_PI); t.wide = 1 + 0.07 * q; t.high = 1 - 0.10 * q; }
    else if (f < Land)
    {
        const qreal q = (f - Crouch) / (Land - Crouch);
        t.up = std::sin(q * M_PI);
        t.wide = std::max(0.02, std::fabs(std::cos(q * M_PI)));
        t.high = 1 + 0.06 * std::sin(q * M_PI);
    }
    else { const qreal q = std::sin((f - Land) / (1 - Land) * M_PI); t.wide = 1 + 0.08 * q; t.high = 1 - 0.09 * q; }
    return t;
}

void AffixScreens::paintSprite(QPainter& p, const QRectF& area, qreal s, const Mon& m, bool keepRects)
{
    const Turn turn = turnNow();
    const PokeSprite::Anim* a = turn.back ? &back : &front;
    if (!a->ok) a = &front;                 // (no back: the front both ways)
    if (keepRects) spriteRect = area;
    if (!spriteOk || !a->ok || a->frames.empty())
    {
        // no sprite (no ROM yet): the party icon, big and pixel-sharp
        const QImage& ic = icon(m.species);
        if (!ic.isNull()) Pixels(p, QRectF(area.center().x() - 80 * s, area.top() + 4 * s, 160 * s, 160 * s), ic, QRect(0, 0, 32, 32));
        return;
    }
    // one placement for both sides (the union of their boxes), so the flip doesn't jump
    QRect box = front.box;
    if (back.ok) box = box.united(back.box);
    const qreal hopRoom = 30 * s;           // (the hop may rise over the panel's top margin)
    // (in device pixels: d per painter unit, so a Retina Mac / the phone get whole steps of theirs)
    const qreal d = DeviceScale(p);
    qreal k = std::min({area.width() / box.width(), (area.height() - 12 * s) / box.height(), 3.2 * s});
    if (k * d >= 4) k = std::floor(k * d) / d;   // whole device pixels per DS pixel when that costs little
                                                 // (below, flooring made one Pokemon a third smaller than the next)
    const qreal cx = std::round((area.center().x() - (box.x() + box.width() / 2.0) * k) * d) / d;   // the feet (origin)
    const qreal feet = std::round((area.bottom() - (box.y() + box.height()) * k) * d) / d;
    const qreal mid = cx + (box.x() + box.width() / 2.0) * k;
    const qreal sx = turn.wide, sy = turn.high, hop = turn.up * hopRoom;
    // its shadow: smaller and fainter in the air
    {
        const qreal air = hopRoom > 0 ? hop / hopRoom : 0;
        const qreal w = std::max(24 * s, box.width() * k * 0.62) * (1 - 0.35 * air);
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, int(70 * (1 - 0.5 * air))));
        p.drawEllipse(QPointF(mid, feet - 2 * s), w / 2, w * 0.11);
        p.restore();
    }
    const QImage& img = a->frames[std::clamp(a->frameAt(spriteStep()), 0, int(a->frames.size()) - 1)];
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.translate(mid, feet - hop);
    p.scale(sx, sy);
    p.translate(-mid, -feet);
    p.drawImage(QRectF(cx + a->box.x() * k, feet + a->box.y() * k, a->box.width() * k, a->box.height() * k), img);
    p.restore();
}

// The party strip at the card's foot: ▲▼, an icon per party place (the one shown ringed in the
// player's colour), "n / count". A box Pokemon: its box place instead.
void AffixScreens::paintStrip(QPainter& p, QPointF origin, qreal s, const Mon& m, bool keepRects)
{
    (void)m;
    Canvas c;
    c.o = origin;
    c.s = s;
    if (keepRects)
    {
        for (QRectF& r : moveRects) r = QRectF();
        for (QRectF& r : markRects) r = QRectF();
        for (QRectF& r : stripRects) r = QRectF();
        swapButton = detailRect = changeButton = QRectF();
        cardRect = c.r(32, 22, 330, 532);
    }
    const MenuStyle::Theme th = MenuStyle::ForPlayer(rosa);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (summary.mon.boxForm || summary.count <= 0)
    {
        Text(p, c.r(46, 514, 302, 30), Qt::AlignLeft | Qt::AlignVCenter, QString("In the PC · place %1").arg(summary.pos + 1), 13, s, Duo::Dim);
        p.restore();
        return;
    }
    Text(p, c.r(44, 512, 34, 34), Qt::AlignCenter, QString::fromUtf8("▲▼"), 15, s, Duo::Dim);
    for (int k = 0; k < 6; k++)
    {
        const QRectF r = c.r(80 + k * 40, 512, 34, 34);
        const bool here = k < summary.count;
        const bool shown = k == summary.pos;
        Rounded(p, r, 17 * s, here ? th.surfaceRaised : QColor(0, 0, 0, 0), here ? (shown ? th.you : th.frame) : th.frame, shown ? 3 * s : 1.5 * s);
        if (here)
        {
            if (keepRects) stripRects[k] = r;
            const int sp = k < int(summary.strip.size()) ? summary.strip[k] : 0;
            if (sp > 0)
            {
                const QImage& ic = icon(sp);
                if (!ic.isNull()) Pixels(p, r.adjusted(-3 * s, -6 * s, 3 * s, 0), ic, QRect(0, 0, 32, 32));
            }
            else if (sp < 0) Text(p, r, Qt::AlignCenter, "Egg", 9, s, Duo::Dim);
        }
    }
    Text(p, c.r(290, 512, 58, 34), Qt::AlignRight | Qt::AlignVCenter, QString("%1 / %2").arg(summary.pos + 1).arg(summary.count), 13, s, Duo::Dim);
    p.restore();
}

// The name's label: a dark pill (the menus' raised surface) with an outline in the type's colour
// and a little point toward its icon, which gets a ring in the type's colour meanwhile; fades in /
// out (tipAlpha). Placed where it covers no text (2026-12-03: above the card's icons it hid the
// full name's line): to the right of the icon (past the other type icon of the same row), below
// it, to its left, above it, each also slid sideways; the first spot inside the summary whose
// pill touches none of the text this paint drew (inkDrawn) nor another type icon wins, else the
// one covering the least text.
void AffixScreens::paintTypeTip(QPainter& p, qreal s, qreal winW, qreal winH)
{
    if (tipSlot < 0) return;
    const TypeHit& h = typeDrawn[tipSlot];
    const qreal alpha = tipAlpha();
    if (h.type != tipType || h.rect.isEmpty() || alpha <= 0) return;
    const QString name = typeName(h.type);
    const bool badge = HasTypeSymbol(h.type);   // (our round badge: a round ring, the badge's own colour)
    const QColor col = badge ? TypeColour(h.type) : h.type >= 0 && h.type < 18 ? TypeColors[h.type] : Duo::Blue;
    const qreal px = 16, pad = 14 * s, ph = 30 * s, gap = 9 * s, arrow = 6 * s;
    const qreal pw = LabelWidth(p, name, px * s) + 2 * pad + 4 * s;
    const QRectF icon = h.rect, bounds(4 * s, 4 * s, winW - 8 * s, winH - 8 * s);
    // what it mustn't cover, in this painter's coordinates: the text drawn, the other type icons
    std::vector<QRectF> ink;
    {
        bool inv = false;
        const QTransform back = p.transform().inverted(&inv);
        for (const QRectF& r : inkDrawn) ink.push_back(inv ? back.mapRect(r) : r);
    }
    std::vector<QRectF> icons;
    for (int i = 0; i < TypeSlots; i++)
        if (i != tipSlot && typeDrawn[i].type >= 0 && !typeDrawn[i].rect.isEmpty()) icons.push_back(typeDrawn[i].rect);
    auto overlap = [](const QRectF& a, const QRectF& b) { const QRectF i = a.intersected(b); return i.isEmpty() ? 0.0 : i.width() * i.height(); };
    // beside it: past any other type icon on the same row (the card's / Info's second type)
    auto beside = [&](bool right) {
        qreal x = right ? icon.right() + gap : icon.left() - gap - pw;
        for (int k = 0; k < 3; k++)
            for (const QRectF& r : icons)
                if (r.top() < icon.bottom() && r.bottom() > icon.top() && r.left() < x + pw && r.right() > x)
                    x = right ? r.right() + gap : r.left() - gap - pw;
        return QRectF(x, icon.center().y() - ph / 2, pw, ph);
    };
    auto across = [&](bool below, int slide) {   // slide: 0 centred on the icon, 1 from its left, 2 to its right
        const qreal x = slide == 0 ? icon.center().x() - pw / 2 : slide == 1 ? icon.left() : icon.right() - pw;
        return QRectF(x, below ? icon.bottom() + gap : icon.top() - gap - ph, pw, ph);
    };
    struct Spot { QRectF r; int side; };   // side 0 right, 1 below, 2 left, 3 above
    const Spot spots[] = {{beside(true), 0}, {across(true, 0), 1}, {across(true, 1), 1}, {across(true, 2), 1},
                          {beside(false), 2}, {across(false, 0), 3}, {across(false, 1), 3}, {across(false, 2), 3}};
    int best = -1;
    qreal bestCost = 0;
    for (int i = 0; i < int(std::size(spots)); i++)
    {
        const QRectF& r = spots[i].r;
        if (!bounds.contains(r)) continue;
        const QRectF room = r.adjusted(-2 * s, -2 * s, 2 * s, 2 * s);   // (a hair of space round it)
        qreal cost = 0;
        for (const QRectF& t : ink) cost += overlap(room, t);
        for (const QRectF& t : icons) cost += overlap(room, t) * 0.25;   // (an icon is no text)
        if (best < 0 || cost < bestCost) { best = i; bestCost = cost; }
        if (cost <= 0) break;
    }
    QRectF pill;
    int side = 3;
    if (best >= 0) { pill = spots[best].r; side = spots[best].side; }
    else
    {
        // (nothing fits inside: above it, kept inside the summary, as before)
        const qreal x = std::clamp(icon.center().x() - pw / 2, 4 * s, std::max(4 * s, winW - pw - 4 * s));
        const bool above = icon.top() - gap - ph >= 4 * s;
        pill = QRectF(x, std::min(above ? icon.top() - gap - ph : icon.bottom() + gap, winH - ph - 4 * s), pw, ph);
        side = above ? 3 : 1;
    }
    static const char* Sides[4] = {"right", "below", "left", "above"};
    tipSide = Sides[side];
    tipDrawn = pill;
    p.save();
    p.setOpacity(alpha);
    p.setRenderHint(QPainter::Antialiasing);
    // the icon it names: a ring in the type's colour (the label may sit past the other icon)
    p.setPen(QPen(col, 2 * s));
    p.setBrush(Qt::NoBrush);
    if (badge) p.drawEllipse(icon.center(), icon.width() / 2 + 3 * s, icon.height() / 2 + 3 * s);
    else p.drawRoundedRect(icon.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 6 * s, 6 * s);
    QColor glow = col;
    glow.setAlpha(70);
    Rounded(p, pill.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), ph / 2 + 3 * s, glow);
    // the point toward the icon (drawn under the pill's outline)
    QPainterPath tri;
    if (side == 1 || side == 3)
    {
        const qreal ax = std::clamp(icon.center().x(), pill.left() + ph / 2, pill.right() - ph / 2);
        const qreal e = side == 3 ? pill.bottom() - 1 * s : pill.top() + 1 * s, tip = side == 3 ? pill.bottom() + arrow : pill.top() - arrow;
        tri.moveTo(ax - arrow, e); tri.lineTo(ax + arrow, e); tri.lineTo(ax, tip);
    }
    else
    {
        const qreal ay = std::clamp(icon.center().y(), pill.top() + arrow, pill.bottom() - arrow);
        const qreal e = side == 0 ? pill.left() + 1 * s : pill.right() - 1 * s, tip = side == 0 ? pill.left() - arrow : pill.right() + arrow;
        tri.moveTo(e, ay - arrow); tri.lineTo(e, ay + arrow); tri.lineTo(tip, ay);
    }
    tri.closeSubpath();
    p.setPen(QPen(col, 2 * s));
    p.setBrush(QColor(24, 27, 36));
    p.drawPath(tri);
    Rounded(p, pill, ph / 2, QColor(24, 27, 36), col, 2 * s);
    p.fillPath(tri, QColor(24, 27, 36));   // (the point joins the pill: no outline across its root)
    {
        // a dot of the type's colour, then the name
        p.setPen(Qt::NoPen);
        p.setBrush(col);
        p.drawEllipse(QPointF(pill.left() + pad * 0.75, pill.center().y()), 4 * s, 4 * s);
    }
    Text(p, pill.adjusted(pad * 0.75 + 4 * s, 0, 0, 0), Qt::AlignCenter, name, px, s, Duo::Text, false);
    p.restore();
}
