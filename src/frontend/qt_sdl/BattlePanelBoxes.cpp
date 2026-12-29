/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): everything that stands with a Pokemon.
    The HP boxes (upright and sideways), the field line, the party balls, the affix pop-up and the
    ability tabs.
    Members of BattlePanel (BattlePanel.h).
*/

#include <algorithm>
#include <cmath>

#include <QFont>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QPainterPath>
#include <QScreen>

#include "BattlePanel.h"
#include "AffixHelp.h"
#include "GameData.h"
#include "IronEngine.h"
#include "NDS.h"
#include "PanelStyle.h"
#include "TouchControls.h"
#include "BattlePanelParts.h"
#include "BattlePanelDraw.h"
#include "BattleDraw.h"

// HP boxes above the description in two columns: ours on the left, the foes on the right.
// Field order in state.targets: foe left, foe right, ally left, ally right.
// A status condition as a small round icon: paralysis a lightning bolt, burn a flame, freeze an
// ice cube, poison a bubble, sleep "z".
static void StatusIcon(QPainter& p, const QRectF& r, int status)
{
    static const QColor fill[6] = {QColor(), QColor(232, 192, 32), QColor(140, 140, 150), QColor(96, 196, 232), QColor(232, 104, 40), QColor(160, 80, 192)};
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = r.width(), x = r.x(), y = r.y();
    p.setPen(QPen(QColor(20, 20, 24, 200), std::max(1.0, w / 12)));
    p.setBrush(fill[status]);
    p.drawEllipse(r);
    p.setPen(Qt::NoPen);
    auto P = [&](qreal fx, qreal fy) { return QPointF(x + fx * w, y + fy * w); };
    QPainterPath g;
    switch (status)
    {
    case 1:   // paralysis: a lightning bolt
        g.moveTo(P(0.58, 0.14)); g.lineTo(P(0.30, 0.56)); g.lineTo(P(0.48, 0.56)); g.lineTo(P(0.40, 0.88));
        g.lineTo(P(0.72, 0.42)); g.lineTo(P(0.53, 0.42)); g.closeSubpath();
        p.fillPath(g, QColor(255, 255, 255));
        break;
    case 2:   // sleep: z
    {
        QPen zp(QColor(255, 255, 255), std::max(1.2, w / 9), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(zp);
        p.setBrush(Qt::NoBrush);
        QPolygonF z; z << P(0.30, 0.30) << P(0.70, 0.30) << P(0.30, 0.70) << P(0.70, 0.70);
        p.drawPolyline(z);
        break;
    }
    case 3:   // freeze: an ice cube (a square with a shine)
    {
        QRectF cube(P(0.27, 0.27), P(0.73, 0.73));
        QPainterPath cp; cp.addRoundedRect(cube, w * 0.07, w * 0.07);
        p.fillPath(cp, QColor(236, 250, 255));
        p.setPen(QPen(QColor(60, 140, 190), std::max(1.0, w / 14)));
        p.drawPath(cp);
        p.drawLine(P(0.36, 0.40), P(0.46, 0.34));
        break;
    }
    case 4:   // burn: a flame
        g.moveTo(P(0.50, 0.14));
        g.cubicTo(P(0.66, 0.36), P(0.80, 0.50), P(0.72, 0.68));
        g.cubicTo(P(0.66, 0.84), P(0.34, 0.86), P(0.28, 0.68));
        g.cubicTo(P(0.22, 0.50), P(0.40, 0.42), P(0.40, 0.30));
        g.cubicTo(P(0.46, 0.38), P(0.50, 0.30), P(0.50, 0.14));
        p.fillPath(g, QColor(255, 236, 120));
        break;
    case 5:   // poison: bubbles
        p.setBrush(QColor(236, 210, 255));
        p.drawEllipse(QRectF(P(0.24, 0.40), P(0.60, 0.76)));
        p.drawEllipse(QRectF(P(0.52, 0.24), P(0.76, 0.48)));
        p.setBrush(QColor(255, 255, 255, 220));
        p.drawEllipse(QRectF(P(0.32, 0.46), P(0.40, 0.54)));
        break;
    }
    p.restore();
}

// The field strip: a thin box right above the HP boxes, our side's effects on the left (blue),
// the weather / field in the middle, the foes' side on the right (red). Only what is up.
void BattlePanel::paintFieldStrip(QPainter& p, const Dock& d)
{
    const QString all = QString::fromUtf8(state.fieldAll), ours = QString::fromUtf8(state.fieldOurs), theirs = QString::fromUtf8(state.fieldTheirs);
    if (all.isEmpty() && ours.isEmpty() && theirs.isEmpty()) return;
    const qreal s = d.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = p.font();
    PanelStyle::SetGameFont(f, std::max(8, 12 * d.unit));
    p.setFont(f);
    QFontMetricsF fm(f);
    const qreal h = 20 * s;
    QRectF strip(d.hp.x(), d.hp.top() - d.gap / 2.0 - h, d.hp.width(), h);
    // three chips, each only as wide as its text (the middle one centred)
    auto chip = [&](const QString& t, const QColor& col, int align) {
        if (t.isEmpty()) return;
        // (the sides share the width with the middle chip when there is one, else half each)
        const qreal cap = align == Qt::AlignHCenter ? strip.width() / 2.2 : all.isEmpty() ? strip.width() / 2 - 4 * s : strip.width() / 3.2;
        const qreal w = std::min(fm.horizontalAdvance(t) + 16 * s, cap);
        qreal x = align == Qt::AlignLeft ? strip.x() : align == Qt::AlignRight ? strip.right() - w : strip.center().x() - w / 2;
        QRectF r(x, strip.y(), w, h);
        DockBox(p, r, col, s);
        ShadowText(p, r.adjusted(8 * s, 0, -8 * s, 0), Qt::AlignCenter, fm.elidedText(t, Qt::ElideRight, w - 16 * s), QColor(240, 242, 248));
    };
    chip(ours, QColor(72, 136, 232), Qt::AlignLeft);
    chip(all, QColor(200, 208, 224), Qt::AlignHCenter);
    chip(theirs, QColor(224, 80, 64), Qt::AlignRight);
    p.restore();
}

void BattlePanel::paintHPBoxes(QPainter& p, const Dock& d)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = d.s;
    // two columns (ours left, foes right), one row per Pokemon on the field (3 in a triple)
    const int rows = state.triple ? 3 : 2;
    const int gap = d.gap, bw = (d.hp.width() - gap) / 2, vgap = gap / 2, bh = (d.hp.height() - (rows - 1) * vgap) / rows;
    QFont font = p.font();
    PanelStyle::SetGameFont(font, 16 * d.unit);
    QFont small = font;
    PanelStyle::SetGameFont(small, std::max(8, 12 * d.unit));

    auto box = [&](const Mon& m, int x, int row, bool ours) {
        if (!m.valid) return;
        QRectF r(x, d.hp.y() + row * (bh + vgap), bw, bh);
        if (picture != AppPicture::Recording) hpBoxRects.push_back({r, m.id, ours});   // (moved into window pixels after paintBattle)
        const QColor side = ours ? QColor(72, 136, 232) : QColor(224, 80, 64);
        DockBox(p, r, side, s);
        QRectF in = r.adjusted(8 * s, 3 * s, -8 * s, -4 * s);
        bool fainted = m.hp == 0;
        QString name = displayName(m.species, m.nick);
        p.setFont(font);
        // rows: name / HP bar / stat stage chips
        const qreal lineH = in.height() * 0.40, barH = in.height() * 0.27;
        QRectF top(in.x(), in.y(), in.width(), lineH);
        QString lv = m.level ? QString("Lv%1").arg(m.level) : QString();
        qreal lvW = QFontMetricsF(small).horizontalAdvance(lv) + 4 * s;
        if (m.synced)   // level sync: the "Synced" mark left of the level (lvW grows to hold it)
        {
            const qreal size = std::max<qreal>(8, 10 * d.unit), w = BattleDraw::ChipWidth(p, SyncedWord, size);
            BattleDraw::Chip(p, QRectF(in.right() - lvW - w, top.center().y() - size * 0.7, w, size * 1.4), SyncedWord, size);
            lvW += w + 4 * s;
        }
        // status: an icon before the level (FNT in words)
        const bool statusIcon = !fainted && m.status >= 1 && m.status <= 5;
        const qreal iconD = std::min(lineH * 0.9, 15 * s);
        qreal tagW = fainted ? QFontMetricsF(small).horizontalAdvance("FNT") + 8 * s : statusIcon ? iconD + 4 * s : 0;
        // Engine 9: the rarity's tier word after the name, in the tier's colour
        const QString tier = TierName(m.rarity);
        qreal tierW = tier.isEmpty() ? 0 : QFontMetricsF(small).horizontalAdvance(tier) + 6 * s;
        QString shown = QFontMetricsF(font).elidedText(name, Qt::ElideRight, in.width() - lvW - tagW - tierW - 4 * s);
        ShadowText(p, top, Qt::AlignLeft | Qt::AlignVCenter, shown, fainted ? QColor(150, 150, 156) : QColor(248, 248, 248));
        if (!tier.isEmpty())
        {
            qreal nameW = QFontMetricsF(font).horizontalAdvance(shown);
            p.setFont(small);
            ShadowText(p, QRectF(top.x() + nameW + 5 * s, top.y(), tierW, top.height()), Qt::AlignLeft | Qt::AlignVCenter, tier,
                       fainted ? QColor(150, 150, 156) : TierColor(m.rarity));
            p.setFont(font);
        }
        p.setFont(small);
        ShadowText(p, top, Qt::AlignRight | Qt::AlignVCenter, lv, QColor(210, 214, 224));
        if (fainted)
        {
            QRectF tr(in.right() - lvW - tagW, top.center().y() - 6 * s, tagW - 3 * s, 12 * s);
            QPainterPath tp;
            tp.addRoundedRect(tr, 3 * s, 3 * s);
            p.fillPath(tp, QColor(110, 110, 110));
            p.setPen(Qt::white);
            p.drawText(tr, Qt::AlignCenter, "FNT");
        }
        else if (statusIcon)
            StatusIcon(p, QRectF(in.right() - lvW - iconD - 2 * s, top.center().y() - iconD / 2, iconD, iconD), m.status);
        // HP bar, and our HP in numbers
        float frac = m.maxHP ? float(m.hp) / m.maxHP : 0;
        QString hpText = ours ? QString("%1/%2").arg(m.hp).arg(m.maxHP) : QString();
        qreal hpW = ours ? QFontMetricsF(small).horizontalAdvance(hpText) + 6 * s : 0;
        QRectF barRow(in.x(), in.y() + lineH, in.width(), barH);
        QRect bar(int(barRow.x()), int(barRow.center().y() - 3 * s), int(barRow.width() - hpW), int(6 * s));
        HPBar(p, bar, frac);
        p.setFont(small);   // (HPBar draws its label in a tiny font)
        if (ours) ShadowText(p, barRow, Qt::AlignRight | Qt::AlignVCenter, hpText, QColor(230, 234, 242));
        // stat stages, as the games count them: +1 .. +6 green, -1 .. -6 red
        static const char* stageNames[7] = {"Atk", "Def", "SpA", "SpD", "Spe", "Acc", "Eva"};
        QFont chipF = small;
        PanelStyle::SetGameFont(chipF, std::max(8, 11 * d.unit));
        p.setFont(chipF);
        QFontMetricsF cfm(chipF);
        const qreal chipH = std::min(in.bottom() - barRow.bottom(), 13 * s);
        qreal cx = in.x();
        for (int k = 0; k < 7 && !fainted; k++)
        {
            int st = int(m.stages[k]) - 6;
            if (!st) continue;
            QString txt = QString("%1%2%3").arg(stageNames[k]).arg(st > 0 ? "+" : QString::fromUtf8("\u2212")).arg(std::abs(st));
            qreal cw = cfm.horizontalAdvance(txt) + 8 * s;
            if (cx + cw > in.right()) break;   // no room: the rest are left out
            QRectF chip(cx, barRow.bottom() + (in.bottom() - barRow.bottom() - chipH) / 2, cw, chipH);
            QPainterPath cp;
            cp.addRoundedRect(chip, chipH / 2, chipH / 2);
            p.fillPath(cp, st > 0 ? QColor(46, 150, 72) : QColor(196, 52, 52));
            ShadowText(p, chip, Qt::AlignCenter, txt, QColor(255, 255, 255));
            cx = chip.right() + 3 * s;
        }
    };
    // ours on the left, foes on the right (their 1st, on the right of the field, first like the
    // game's boxes); a triple in party order: ours left, centre, right, the foe's right, centre, left
    std::vector<const Mon*> foes, ours;
    const std::vector<int> foeOrder = state.triple ? std::vector<int>{1, FoeCentre, 0} : std::vector<int>{1, 0};
    const std::vector<int> ourOrder = state.triple ? std::vector<int>{2, AllyCentre, 3} : std::vector<int>{2, 3};
    for (int i : foeOrder) if (state.targets[i].valid) foes.push_back(&state.targets[i]);
    for (int i : ourOrder) if (state.targets[i].valid) ours.push_back(&state.targets[i]);
    // fewer than the rows: they sit in the lower rows, next to the buttons
    for (size_t i = 0; i < ours.size(); i++) box(*ours[i], d.hp.x(), int(i + rows - ours.size()), true);
    for (size_t i = 0; i < foes.size(); i++) box(*foes[i], d.hp.right() + 1 - bw, int(i + rows - foes.size()), false);
    p.restore();
    paintAffixPopup(p, d);
}

// Engine 9 (docs/BATTLE_ENGINE.md "Engine 9" -> "On the summary, party and battle screens"): the
// affix pop-up above the HP boxes: "Champion Lillipup", then each affix the player may see (ours
// all, a foe's once it showed itself: IronEngine::AffixJson) with what it does (src/affixes.json via
// battle_data.tsv A lines), prefixes blue, suffixes pink; for a foe how many of its tier's count
// have shown.
QString BattlePanel::affixWho(const AffixInfo& a) const
{
    return a.nickname.isEmpty() ? displayName(a.species, nullptr) : GameData::Name(a.nickname);
}

void BattlePanel::openAffixPopup(int id)
{
    if (id != affixPopup || id < 0) { affixAsked.reset(); affixAsked.setPlaces({}); }
    affixPopup = id;
}

bool BattlePanel::affixNumbers(int affix) const { return host.affixKey().held || affixAsked.numbers(affix); }

void BattlePanel::paintAffixPopup(QPainter& p, const Dock& d)
{
    if (affixPopup < 0) return;
    auto it = affixInfo.find(affixPopup);
    if (it == affixInfo.end() || it->second.rarity <= 0) return;
    const AffixInfo& a = it->second;
    const qreal s = d.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QFont head = p.font(), name = p.font(), text = p.font();
    PanelStyle::SetGameFont(head, 16 * d.unit);
    int nameSize = std::max(8, 13 * d.unit), textSize = std::max(8, 11 * d.unit);
    const qreal pad = 10 * s, colGap = 10 * s;
    static const int lo[5] = {0, 1, 2, 4, 6}, hi[5] = {0, 2, 4, 6, 8};
    const int rar = std::clamp(a.rarity, 1, 4);
    QString foot = affixPopupOurs ? QString() : a.affixes.empty()
        ? QString("No affix shown yet (%1–%2 hidden)").arg(lo[rar]).arg(hi[rar])
        : QString("%1 shown of %2–%3").arg(a.affixes.size()).arg(lo[rar]).arg(hi[rar]);
    // ours: how to see the numbers, in the foot's place
    const bool help = std::any_of(a.affixes.begin(), a.affixes.end(), [](const AffixLines::Line& l) { return l.shown(true).numbers; });
    // The room above the HP boxes: all of it on a PC; on a phone it stops below R / fast forward
    // (the top ~27% of the window's right column). A list that doesn't fit goes into two columns:
    // on a PC the card widens to the left, over the battle; on a phone it becomes a card in the
    // middle of the window (2026-12-01: a Legendary's eight affixes ran off the top of the phone's
    // screen, over R and the menu button); then smaller text.
    const bool phone = PhoneLayout() && picture != AppPicture::Recording;
    // the sideways battle screen: a foe's pop-up under the foes' row (right-aligned, down to the
    // buttons), ours above our row (left-aligned, up to below the round button, top left there)
    const bool wide = d.wide, below = wide && !affixPopupOurs;
    const QRectF anchor = !wide ? QRectF(d.hp) : affixPopupOurs ? d.ourHp : d.foeHp;
    const qreal belowTop = d.foeHp.bottom() + 40 * d.k;
    qreal minTop = phone && !wide ? (d.grid.bottom() + 8 * s) * 0.27 : 0;
    if (wide && !paintWin.isEmpty())
    {
        const int H = paintWin.height(), btn = std::max(24, int(std::max(28, int(H * 0.085)) * 0.75)), m = int(H * 0.03);
        minTop = m + btn + 6 + TouchControls::CornerMargin() * 0.5 - battleOff.y();
    }
    // on a PC the round button sits at the window's top right in battle (RoundMenu): a pop-up that
    // reaches above its bottom keeps left of it (2026-12-01: at a big window two columns reached the
    // top, under it). btnLeft / btnBottom in this painter's coordinates.
    qreal btnLeft = 1e9, btnBottom = -1e9;
    if (!phone && !wide && !paintWin.isEmpty())
    {
        const int H = paintWin.height(), W = paintWin.width();
        const int btn = std::max(24, int(std::max(28, int(H * 0.085)) * 0.75)), m = int(H * 0.03);
        btnLeft = W - btn - m - 6 - battleOff.x();
        btnBottom = m + btn + 6 - battleOff.y();
    }
    const qreal room = below ? d.H - (576 - 300) * d.k - belowTop : anchor.top() - d.gap - minTop;
    QRectF bigCard;   // (the phone's middle card, in this painter's coordinates)
    if (phone && !paintWin.isEmpty())
        bigCard = QRectF(PhoneCard(TouchControls::FullArea(paintWin.width(), paintWin.height()).toRect())).translated(-QPointF(battleOff));
    struct Row { const AffixLines::Shown* shown; QColor col; qreal h; };
    std::vector<Row> rows;
    int cols = 1;
    qreal w = wide ? std::max<qreal>(anchor.width(), 330 * d.k) : d.hp.width(), colW = w - 2 * pad, h = 0;
    const auto wordsHeight = [&](const QString& t) {
        return QFontMetricsF(text).boundingRect(QRectF(0, 0, colW, 10000), Qt::TextWordWrap, t).height();
    };
    auto layout = [&]() {
        PanelStyle::SetGameFont(name, nameSize);
        PanelStyle::SetGameFont(text, textSize);
        colW = (w - 2 * pad - (cols - 1) * colGap) / cols;
        rows.clear();
        for (const AffixLines::Line& l : a.affixes)
        {
            Row r{&l.shown(affixNumbers(int(rows.size()))), l.prefix ? PanelStyle::Duo::Blue : PanelStyle::Duo::Pink, 0};
            r.h = QFontMetricsF(name).height() + AffixLines::WordsHeight(l, wordsHeight) + 6 * s;
            rows.push_back(r);
        }
        h = pad + QFontMetricsF(head).height() + 4 * s;
        for (size_t k = 0; k < rows.size(); k += cols)
        {
            qreal rh = 0;
            for (int c = 0; c < cols && k + c < rows.size(); c++) rh = std::max(rh, rows[k + c].h);
            h += rh;
        }
        if (!foot.isEmpty() || help) h += QFontMetricsF(text).height() + 2 * s;
        h += pad;
    };
    layout();
    bool big = false;
    qreal limit = room;
    if (h > room && rows.size() > 1)
    {
        cols = 2;
        if (!bigCard.isEmpty()) { w = bigCard.width(); limit = bigCard.height(); big = true; }
        // (ours, sideways: it stops before the action buttons and a double's foes, 440 from the right)
        else w = wide ? std::min<qreal>(2 * w, affixPopupOurs ? d.W - 450 * d.k - anchor.left() : d.W - 2 * pad) : std::min<qreal>(2 * d.hp.width(), std::min<qreal>(d.hp.right(), btnLeft) - 8 * s);
        layout();
        while (h > limit && textSize > 8) { textSize--; nameSize = std::max(9, nameSize - 1); layout(); }
    }
    else if (h > room && !bigCard.isEmpty()) { w = bigCard.width(); limit = bigCard.height(); big = true; layout(); }
    QRectF card = big ? QRectF(bigCard.x(), bigCard.center().y() - std::min(h, limit) / 2, w, std::min(h, limit))
                : below ? QRectF(std::max<qreal>(pad, anchor.right() - w), belowTop, w, h)
                : wide ? QRectF(std::min(anchor.left(), d.W - pad - w), std::max<qreal>(minTop, anchor.top() - d.gap - h), w, h)
                       : QRectF(d.hp.right() - w, std::max<qreal>(minTop, d.hp.top() - d.gap - h), w, h);
    if (!big && card.top() < btnBottom && card.right() > btnLeft) card.moveRight(btnLeft);   // (clear of the round button)
    if (picture != AppPicture::Recording) { affixPopupBig = big; affixPopupRect = card.translated(QPointF(battleOff)); }
    std::vector<QRectF> places(rows.size());
    if (big)   // (dim what's behind the middle card)
        p.fillRect(QRectF(-QPointF(battleOff), QSizeF(paintNow.isEmpty() ? paintWin : paintNow)), QColor(0, 0, 0, 120));
    const qreal tw = w - 2 * pad;
    PanelStyle::DuoCard(p, card, 10 * s, 240);
    QPainterPath edge;
    edge.addRoundedRect(card, 10 * s, 10 * s);
    p.setPen(QPen(TierColor(a.rarity), 2 * s));
    p.drawPath(edge);
    qreal y = card.y() + pad;
    const QString who = affixWho(a);
    p.setFont(head);
    const qreal th = QFontMetricsF(head).height();
    ShadowText(p, QRectF(card.x() + pad, y, tw, th), Qt::AlignLeft | Qt::AlignVCenter, TierName(a.rarity), TierColor(a.rarity));
    const qreal tierW = QFontMetricsF(head).horizontalAdvance(TierName(a.rarity) + " ");
    ShadowText(p, QRectF(card.x() + pad + tierW, y, tw - tierW, th), Qt::AlignLeft | Qt::AlignVCenter, who, QColor(248, 248, 248));
    y += th + 4 * s;
    for (size_t k = 0; k < rows.size(); k += cols)
    {
        qreal rh = 0;
        for (int c = 0; c < cols && k + c < rows.size(); c++)
        {
            const Row& r = rows[k + c];
            const qreal x = card.x() + pad + c * (colW + colGap);
            p.setFont(name);
            const qreal nh = QFontMetricsF(name).height();
            ShadowText(p, QRectF(x, y, colW, nh), Qt::AlignLeft | Qt::AlignVCenter, r.shown->name, r.col);
            p.setFont(text);
            AffixLines::PaintWords(QRectF(x, y + nh, colW, r.h - nh), *r.shown, wordsHeight, [&](const QRectF& at, const QString& words, bool quiet) {
                p.setPen(r.shown->bright() && !quiet ? PanelStyle::Duo::Text : PanelStyle::Duo::Dim);
                p.drawText(at, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap | Qt::TextDontClip, words);   // (as MenuAffixes.cpp)
            });
            if (a.affixes[k + c].shown(true).numbers) places[k + c] = QRectF(x, y, colW, r.h).translated(QPointF(battleOff));
            rh = std::max(rh, r.h);
        }
        y += rh;
    }
    if (picture != AppPicture::Recording) affixAsked.setPlaces(std::move(places));
    if (help)
        AffixHelp::Paint(p, QRectF(card.x() + pad, y, tw, QFontMetricsF(text).height()), false, AffixLines::HelpFor(host.affixKey(), "an affix"), host.affixKey().pads,
                         [&](const QRectF& at, int flags, const QString& t) { p.setFont(text); p.setPen(PanelStyle::Duo::Dim); p.drawText(at, flags, t); },
                         [&](const QString& t) { return QFontMetricsF(text).horizontalAdvance(t); });
    else if (!foot.isEmpty())
    {
        p.setFont(text);
        p.setPen(PanelStyle::Duo::Dim);
        p.drawText(QRectF(card.x() + pad, y, tw, QFontMetricsF(text).height()), Qt::AlignLeft | Qt::AlignVCenter, foot);
    }
    p.restore();
}

using namespace BattleDraw;

namespace
{
// a party ball (the mock-ups': red top, light bottom, dark ring); fainted = flat grey; no Pokemon
// there = a faint ring; a status condition = a small dot in its colour on the lower right
void WBall(QPainter& p, const QRectF& r, int st, qreal k)
{
    p.save();
    const qreal bw = std::max<qreal>(1, 2 * k);
    if (st == 0)
    {
        p.setPen(QPen(QColor(255, 255, 255, 70), bw * 0.75));
        p.setBrush(QColor(0, 0, 0, 40));
        p.drawEllipse(r.adjusted(bw, bw, -bw, -bw));
        p.restore();
        return;
    }
    QPainterPath c;
    c.addEllipse(r);
    if (st == 2) p.fillPath(c, Duo::Dim);
    else
    {
        p.save();
        p.setClipPath(c);
        p.fillRect(QRectF(r.x(), r.y(), r.width(), r.height() / 2), QColor(255, 107, 107));
        p.fillRect(QRectF(r.x(), r.center().y(), r.width(), r.height() / 2), QColor(244, 240, 248));
        p.restore();
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(WRing, bw));
    p.drawEllipse(r.adjusted(bw / 2, bw / 2, -bw / 2, -bw / 2));
    if (st >= 0x10)
    {
        static const QColor fill[6] = {QColor(), QColor(232, 192, 32), QColor(140, 140, 150), QColor(96, 196, 232), QColor(232, 104, 40), QColor(160, 80, 192)};
        const qreal pr = r.width() * 0.27;
        p.setPen(QPen(WRing, bw * 0.6));
        p.setBrush(fill[std::clamp(st & 0xF, 1, 5)]);
        p.drawEllipse(QPointF(r.right() - pr * 0.55, r.bottom() - pr * 0.55), pr, pr);
    }
    p.restore();
}
}


// The HP boxes' size from Settings, Game "HP box size" (Duotone.HpBoxSize): Small 0.85, Normal 1,
// Large 1.3, Extra large 1.6 x the mock-ups' 200 x 58; Auto (the default) = Large on a phone-sized
// screen (its shorter side under 9 cm: QScreen's physical size), Normal on a tablet or a PC.
// dockWide then shrinks it, moment by moment, to what fits.
qreal BattlePanel::hpScaleWanted() const
{
    static const qreal scales[5] = {1.0, 0.85, 1.0, 1.3, 1.6};
    if (hpBoxSize >= 1 && hpBoxSize <= 4) return scales[hpBoxSize];
    if (qEnvironmentVariable("IRON_PHONE_LAYOUT") == "1") return 1.3;   // (tests: a phone on a PC)
    // the screen's real size: a phone (shorter side under 9 cm) Large; a tablet or a PC Normal
    if (const QScreen* sc = QGuiApplication::primaryScreen())
    {
        const QSizeF mm = sc->physicalSize();
        if (mm.width() > 0 && mm.height() > 0) return std::min(mm.width(), mm.height()) < 90 ? 1.3 : 1.0;
    }
    return PhoneLayout() ? 1.3 : 1.0;
}


// One side's party balls (side 0 ours, 1 the foes'), in party order along `row`.
void BattlePanel::paintBalls(QPainter& p, const Dock& d, const QRectF& row, int side)
{
    bool any = false;
    for (int k = 0; k < 6; k++) any |= state.balls[side][k] != 0;
    if (!any) return;
    drawnPart(side ? "balls_foe" : "balls_ours", QRectF(row.x(), row.y(), 6 * 22 * d.k - 6 * d.k, 16 * d.k));
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (int k = 0; k < 6; k++)
        WBall(p, QRectF(row.x() + k * 22 * d.k, row.y(), 16 * d.k, 16 * d.k), state.balls[side][k], d.k);
    p.restore();
}

// One HP box (wide). mode: 0 plain, 1 a target screen's box that can be picked (glows, taller:
// effectiveness + range), 2 a target screen's box that can't ("out of reach", dimmed), 3 the
// Pokemon choosing now (a soft glow), 4 the user on a target screen ("the user", dimmed).
void BattlePanel::paintWideBox(QPainter& p, const Dock& d, const QRectF& r, int t, bool ours, int mode)
{
    const Mon& m = state.targets[t];
    if (!m.valid) return;
    const qreal k = d.k;
    if (picture != AppPicture::Recording) hpBoxRects.push_back({r, m.id, ours});   // (moved into window pixels after paint)
    drawnPart(ours ? "hp_ours" : "hp_foe", r);
    const QColor side = ours ? Duo::Green : Duo::Pink;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    if (mode == 2 || mode == 4) p.setOpacity(p.opacity() * 0.5);
    QPainterPath box = RoundBox(r, 12 * k);
    if (mode == 1) WGlow(p, box, QColor(side.red(), side.green(), side.blue(), 200), 9 * k);
    if (mode == 3) { QColor g = MenuStyle::Selection().classic ? theme().selRim : theme().you; g.setAlpha(170); WGlow(p, box, g, 6 * k); }   // (the one choosing: the selection's colour)
    QColor fill = Duo::Panel;
    fill.setAlpha(240);
    WShape(p, box, fill, mode == 2 || mode == 4 ? Duo::Line : side, (mode == 1 ? 3 : 2) * k, 0);
    const QRectF in = r.adjusted(12 * k, 7 * k, -12 * k, -6 * k);
    const bool fainted = m.hp == 0;
    // row 1: name (tier word after it), status icon, level
    const QRectF top(in.x(), in.y(), in.width(), 18 * k);
    const QString lv = m.level ? QString("Lv%1").arg(m.level) : QString();
    const qreal lvW = WTextWidth(p, lv, 16 * k);
    WText(p, top, Qt::AlignRight | Qt::AlignVCenter, lv, 16 * k, Duo::Dim);
    qreal right = top.right() - lvW - 6 * k;
    if (m.synced)   // level sync: battling at its player's level cap
    {
        const qreal w = BattleDraw::ChipWidth(p, SyncedWord, 10 * k);
        const QRectF sr(right - w, top.center().y() - 7 * k, w, 14 * k);
        BattleDraw::Chip(p, sr, SyncedWord, 10 * k);
        drawnPart(ours ? "synced_ours" : "synced_foe", sr);
        right = sr.left() - 4 * k;
    }
    if (fainted)
    {
        const qreal w = WTextWidth(p, "FNT", 12 * k) + 8 * k;
        QRectF tr(right - w, top.center().y() - 7 * k, w, 14 * k);
        p.fillPath(RoundBox(tr, 3 * k), QColor(110, 110, 118));
        WText(p, tr, Qt::AlignCenter, "FNT", 12 * k, Qt::white, false);
        right = tr.left() - 4 * k;
    }
    else if (m.status >= 1 && m.status <= 5)
    {
        const qreal dd = 15 * k;
        StatusIcon(p, QRectF(right - dd, top.center().y() - dd / 2, dd, dd), m.status);
        right -= dd + 4 * k;
    }
    const QString tier = TierName(m.rarity);
    const qreal tierW = tier.isEmpty() ? 0 : WTextWidth(p, tier, 12 * k) + 5 * k;
    const QString name = displayName(m.species, m.nick);
    const qreal nameW = std::min(WTextWidth(p, name, 16 * k), right - top.x() - tierW);
    WText(p, QRectF(top.x(), top.y(), nameW + 1, top.height()), Qt::AlignLeft | Qt::AlignVCenter, name, 16 * k, fainted ? Duo::Dim : Duo::Text);
    if (!tier.isEmpty())
        WText(p, QRectF(top.x() + nameW + 5 * k, top.y(), tierW, top.height()), Qt::AlignLeft | Qt::AlignVCenter, tier, 12 * k,
              fainted ? Duo::Dim : TierColor(m.rarity));
    // the HP bar; the chosen (target screen) or described (move list) move's damage range flashes on it (red, from the
    // HP after the strongest roll to the HP now)
    const float frac = m.maxHP ? std::clamp(float(m.hp) / m.maxHP, 0.f, 1.f) : 0.f;
    // (10 units thick: the user, 2026-12-01, was 7)
    const QRectF bar(in.x(), top.bottom() + 5 * k, in.width(), 10 * k);
    p.fillPath(RoundBox(bar, 5 * k), QColor(39, 45, 59));
    if (frac > 0) p.fillPath(RoundBox(QRectF(bar.x(), bar.y(), bar.width() * frac, bar.height()), 5 * k), HpColour(frac));
    int slot = -1;
    for (int s = 0; s < 4; s++) if (chosenMove && state.moves[s].id == chosenMove) slot = s;
    const bool targetBox = mode == 1 || mode == 2 || mode == 4;
    // (on the move list: the described move's, on the foes it reaches)
    const int described = targetBox || ours ? -1 : describedMove();
    const bool reached = described >= 0 && (state.cells[described][t].flags & 2);
    const HitInfo h = mode == 1 ? hitInfo(slot, t) : reached ? hitInfo(described, t) : HitInfo();
    if (h.range && frac > 0)
    {
        const qreal a = 0.575 + 0.425 * std::cos(std::fmod(host.clock().nowMs() / 900.0, 1.0) * 2 * Pi);
        const qreal lo = std::max<qreal>(0, frac - h.hi);
        p.save();
        p.setClipPath(RoundBox(bar, 5 * k));
        p.setOpacity(p.opacity() * a);
        p.fillRect(QRectF(bar.x() + bar.width() * lo, bar.y(), bar.width() * (frac - lo), bar.height()), QColor(255, 79, 106));
        p.restore();
        flashOn = true;
    }
    // row 3: stat stage chips on the left; our HP in numbers on the right (a target box: the
    // effectiveness and range instead)
    const QRectF row3(in.x(), bar.bottom() + 2 * k, in.width(), 14 * k);
    if (targetBox)
    {
        const QRectF er(in.x(), bar.bottom() + 4 * k, in.width(), 16 * k);
        if (mode != 1) WText(p, er, Qt::AlignLeft | Qt::AlignVCenter, mode == 4 ? "the user" : "out of reach", 13 * k, Duo::Dim);
        else
        {
            QString left = h.eff;
            if (ours) left = left.isEmpty() ? QString("ally") : "ally " + left;
            WText(p, er, Qt::AlignLeft | Qt::AlignVCenter, left, 13 * k, h.eff.isEmpty() ? Duo::Dim : h.effCol);
            WText(p, er, Qt::AlignRight | Qt::AlignVCenter, h.pct, 13 * k, Duo::Text);
        }
    }
    else
    {
        qreal hpW = 0;
        if (ours)
        {
            const QString hp = QString("%1/%2").arg(m.hp).arg(m.maxHP);
            hpW = WTextWidth(p, hp, 12 * k) + 6 * k;
            WText(p, row3, Qt::AlignRight | Qt::AlignVCenter, hp, 12 * k, Duo::Dim);
        }
        static const char* stageNames[7] = {"Atk", "Def", "SpA", "SpD", "Spe", "Acc", "Eva"};
        qreal cx = row3.x();
        for (int s = 0; s < 7 && !fainted; s++)
        {
            const int st = int(m.stages[s]) - 6;
            if (!st) continue;
            const QString txt = QString("%1%2%3").arg(stageNames[s]).arg(st > 0 ? "+" : QString::fromUtf8("−")).arg(std::abs(st));
            const qreal cw = WTextWidth(p, txt, 11 * k) + 7 * k;
            if (cx + cw > row3.right() - hpW) break;   // no room: the rest are left out
            const QRectF chip(cx, row3.y(), cw, row3.height());
            p.fillPath(Pill(chip), st > 0 ? QColor(46, 150, 72) : QColor(196, 52, 52));
            WText(p, chip, Qt::AlignCenter, txt, 11 * k, Qt::white, false);
            cx = chip.right() + 3 * k;
        }
    }
    p.restore();
}

// --- the ability tabs ----------------------------------------------------------------------------

// Each frame (emulator thread): the game's ability pop-ups on screen (BattlePanel.h AbilityTab), a
// new one -> a tab of ours for the next queued 0x57 Pokemon of that side, one gone -> ours slides out.
void BattlePanel::watchAbilityTabs(NDS* nds, const State& s)
{
    const bool battle = s.inBattle || s.battleLoaded;
    std::vector<unsigned char> fresh = IronEngine::TakeAbilityPopups(nds);
    if (!battle) { popupQueue.clear(); gameTabUp[0] = gameTabUp[1] = false; abilityTabs.clear(); return; }
    popupQueue.insert(popupQueue.end(), fresh.begin(), fresh.end());
    while (popupQueue.size() > 16) popupQueue.pop_front();
    const GPU2D::Unit& top = BattleLayers::Top(nds);
    const qint64 now = host.clock().nowMs();
    for (int side = 0; side < 2; side++)
    {
        // the layer's tiles in use (columns) and whether the scroll puts >= 16 pixels of them on screen
        const int bg = side == 0 ? 2 : 3;
        bool up = false;
        if (side == 0 ? (top.DispCnt & LayerBG2) != 0 : foeLayer == BattleLayers::FoeLayer::AbilityPopup)
        {
            const BattleLayers::Map map(nds->GPU, top, bg);
            const int wq = map.columns(), hq = map.rows(), wpx = wq * 8;
            int x0 = 1 << 20, x1 = -1;
            for (int ty = 0; ty < std::min(hq, 24); ty++)   // (the screen's 24 rows; VOFS is 0)
                for (int tx = 0; tx < wq; tx++)
                {
                    if (!BattleLayers::Map::Used(map.at(tx, ty))) continue;
                    x0 = std::min(x0, tx * 8);
                    x1 = std::max(x1, tx * 8 + 8);
                }
            if (x1 > x0)
            {
                const int h = top.BGXPos[bg] % wpx;
                int seen = 0;
                for (int x = x0; x < x1; x += 4)   // (on screen: (x - HOFS) mod width < 256)
                    if (((x - h) % wpx + wpx) % wpx < 256) seen += 4;
                up = seen >= 16;
            }
        }
        if (up && !gameTabUp[side])
        {
            // which Pokemon: the first queued pop-up of a Pokemon on this side. The BattleMon by its
            // ID (+0x19) in the clients' parties (the engine's PokeCon, +4: 4 x BattleParty of 6
            // pointers + count at +0x18): the panel's field list isn't read yet at the send-out
            u32 mon = 0;
            if (ram.mbPokeCon)
                for (size_t q = 0; q < popupQueue.size() && !mon; q++)
                    for (int c = 0; c < 4 && !mon; c++)
                    {
                        if (((c & 1) == (ram.mbMyClient & 1)) != (side == 0)) continue;   // (clients 0 / 2 one side, 1 / 3 the other)
                        const u32 party = ram.mbPokeCon + 4 + PartySize * c;
                        const u8 count = Rd8(nds, party + 24);
                        for (int k = 0; k < count && k < 6; k++)
                        {
                            const u32 p = Rd32(nds, party + 4 * k);
                            if (p < 0x02000000 || p >= 0x02400000 || Rd8(nds, p + 0x19) != popupQueue[q]) continue;
                            mon = p;
                            popupQueue.erase(popupQueue.begin() + q);
                            break;
                        }
                    }
            if (!mon)   // (none queued: the side's first one on the field)
            {
                const int lo = side == 0 ? 2 : 0;
                for (int t : {lo, lo + 1, side == 0 ? int(AllyCentre) : int(FoeCentre)})
                    if (s.targets[t].valid && s.targets[t].ptr) { mon = s.targets[t].ptr; break; }
            }
            AbilityTab tab;
            tab.side = side;
            tab.inMs = now;
            if (mon)
            {
                u16 nick[11] = {};
                readNickname(nds, mon, nick);
                tab.who = displayName(Rd16(nds, mon + RecStartFromSpecies), nick);
                const u16 ab = Rd16(nds, mon + RecStartFromSpecies + 0x0A);   // (BattleMon +0x16: the ability)
                tab.ability = GameData::AbilityName(ab);
            }
            // (one per side at a time, as the game's: a tab still up on this side slides out)
            for (AbilityTab& t : abilityTabs) if (t.side == side && !t.outMs) t.outMs = now;
            if (!tab.ability.isEmpty()) abilityTabs.push_back(tab);
            host.redraw();
        }
        else if (!up && gameTabUp[side])
        {
            if (!abHold) for (AbilityTab& t : abilityTabs) if (t.side == side && !t.outMs) t.outMs = now;
            host.redraw();
        }
        gameTabUp[side] = up;
    }
    // gone for good once slid out
    abilityTabs.erase(std::remove_if(abilityTabs.begin(), abilityTabs.end(), [&](const AbilityTab& t) { return t.outMs && now - t.outMs > 400; }),
                      abilityTabs.end());
}

// The tabs, placed where each side stands (2026-12-03, the lead): ours low, from the left edge,
// sitting just above the text box (its place when hidden: two lines), so clear of our HP boxes,
// balls and the buttons; the foe's high, from the right edge under their HP boxes, balls and field
// strip. A dark tab in the side's colour (ours green, theirs pink, as the HP boxes) with the
// Pokemon's name small and the ability big, an arrow end pointing in. Slides in 220 ms (ease-out,
// as the Bag / Pokemon panels), holds while the game's pop-up is up, out 200 ms; a second tab on a
// side while one slides out goes above ours / below theirs. `ourBottom`: the text box's top.
// Clipped to the battle area (a phone's cutout band and corners stay clear).
void BattlePanel::paintAbilityTabs(QPainter& p, const Dock& d, qreal hs, qreal ourBottom)
{
    if (abilityTabs.empty()) return;
    const qreal k = d.k;
    const qint64 now = host.clock().nowMs();
    const qreal W = 312 * k, H = 64 * k, arrow = 20 * k, gap = 10 * k;
    // the foe's: under their boxes (20 + 60), balls (+8 + 16) and the field strip (+10 + 22)
    const bool strip = state.engine && (state.fieldAll[0] || state.fieldOurs[0] || state.fieldTheirs[0]);
    const qreal foeTop = 20 + (HpBoxTall + 24) * hs + (strip ? 36 : 4) + 12;
    int stacked[2] = {};
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setClipRect(QRectF(0, 0, d.W, d.H));   // (the battle area: never into a phone's cutout)
    for (AbilityTab& t : abilityTabs)
    {
        const bool ours = t.side == 0;
        qreal show;
        if (t.outMs) { const qreal u = std::clamp<qreal>((now - t.outMs) / 200.0, 0, 1); show = 1 - u * u * u; }
        else { const qreal u = std::clamp<qreal>((now - t.inMs) / 220.0, 0, 1); show = 1 - (1 - u) * (1 - u) * (1 - u); }
        if (picture == AppPicture::Window && (t.outMs ? now - t.outMs < 220 : now - t.inMs < 240)) wideAnim = true;
        if (abShow >= 0 && !t.outMs) show = std::clamp<qreal>(abShow, 0, 1);   // (tests: stills of a fixed point of the slide, control ability_tab)
        if (show <= 0.001) { stacked[t.side]++; continue; }
        // ours: its bottom 12 above the text box; kept where it came in unless a taller box needs it
        // higher (a three-line message), so it never jumps down while up
        const int row = stacked[t.side]++;
        qreal y;
        if (ours)
        {
            // (kept as canvas units above the bottom edge: a recording's paint has another scale)
            const qreal want = (d.H - (ourBottom - 12 * k - H - row * (H + gap))) / k;
            if (picture == AppPicture::Window) t.lift = std::max(t.lift, want);
            y = d.H - std::max(t.lift, want) * k;
        }
        else y = d.rt(0, foeTop, 0, 0).y() + row * (H + gap);
        const qreal edge = ours ? d.lt(0, 0, 0, 0).x() : d.rt(1024, 0, 0, 0).x();
        // (flush with the battle area's edge, plus a little past it: a tab pulled out of the side)
        const qreal over = 14 * k, off = (1 - show) * (W + over + 30 * k);
        const qreal x0 = ours ? edge - over - off : edge + over + off;   // the flat end
        const qreal x1 = ours ? x0 + W : x0 - W;                           // the arrow's tip
        const qreal xa = ours ? x1 - arrow : x1 + arrow;
        QPainterPath tab;
        tab.moveTo(x0, y);
        tab.lineTo(xa, y);
        tab.lineTo(x1, y + H / 2);
        tab.lineTo(xa, y + H);
        tab.lineTo(x0, y + H);
        tab.closeSubpath();
        const QColor col = ours ? Duo::Green : Duo::Pink;
        p.save();
        p.setOpacity(p.opacity() * std::min<qreal>(1, show * 1.4));
        p.fillPath(tab.translated(0, 5 * k), QColor(0, 0, 0, 80));   // (its shadow)
        WGlow(p, tab, QColor(col.red(), col.green(), col.blue(), 70), 10 * k);
        QLinearGradient g(QPointF(x0, y), QPointF(x1, y));
        g.setColorAt(0, QColor(18, 20, 28, 242));
        g.setColorAt(0.65, QColor(24, 27, 37, 242));
        g.setColorAt(1, Mix(QColor(24, 27, 37), col, 0.30));
        WShape(p, tab, g, col, 2 * k, 0);
        // the text, from the flat end in
        const qreal pad = over + 18 * k, tw = W - pad - arrow - 8 * k;
        const QRectF whoR(ours ? x0 + pad : x0 - pad - tw, y + 7 * k, tw, 18 * k);
        const QRectF abR(ours ? x0 + pad : x0 - pad - tw, y + 24 * k, tw, 30 * k);
        const int al = (ours ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter;
        WText(p, whoR, al, t.who + "'s", 14 * k, Duo::Dim);
        qreal fs = 24 * k;
        while (fs > 15 * k && WTextWidth(p, t.ability, fs) > tw) fs -= k;
        WText(p, abR, al, t.ability, fs, Duo::Pastel);
        // a thin underline in the side's colour under the ability, fading off toward the arrow
        const qreal aw = std::min(tw, WTextWidth(p, t.ability, fs));
        const QRectF ul(ours ? abR.left() : abR.right() - aw, abR.bottom() - 1 * k, aw, 2 * k);
        QLinearGradient ug(ul.topLeft(), ul.topRight());
        ug.setColorAt(ours ? 0 : 1, col);
        ug.setColorAt(ours ? 1 : 0, QColor(col.red(), col.green(), col.blue(), 0));
        p.fillRect(ul, ug);
        drawnPart(ours ? "ability_ours" : "ability_foe", tab.boundingRect() & QRectF(0, 0, d.W, d.H));   // (as seen: clipped)
        p.restore();
    }
    p.restore();
}
