/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): the battle on an upright window.
    Its lower part (backdrop, places), the message, the move's details, and the actions, moves and
    targets as a 2x2 grid. Its HP boxes and field line: BattlePanelBoxes.cpp.
    Members of BattlePanel (BattlePanel.h).
*/

#include <algorithm>
#include <cmath>

#include <QFont>
#include <QLinearGradient>
#include <QPainterPath>

#include "BattlePanel.h"
#include "GameData.h"
#include "NewGameSetup.h"
#include "PanelStyle.h"
#include "BattlePanelParts.h"
#include "BattlePanelDraw.h"

// --- drawing, in the style of the game's battle screen -------------------------------------

namespace
{
const char* TypeNames[TypeCount] = {"NORMAL", "FIGHT", "FLYING", "POISON", "GROUND", "ROCK", "BUG", "GHOST",
                                    "STEEL", "FIRE", "WATER", "GRASS", "ELECTR", "PSYCHC", "ICE", "DRAGON",
                                    "DARK", "FAIRY"};

}

namespace
{
// a 2x2 grid cell: filled rectangle (small corners) in its colour, dimmed when not usable
void DockCell(QPainter& p, const QRectF& r, const QColor& col, qreal s, bool enabled = true)
{
    QPainterPath path;
    path.addRoundedRect(r, 4 * s, 4 * s);
    p.fillPath(path.translated(0, 2 * s), QColor(0, 0, 0, 90));
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    QColor c = enabled ? col : QColor(70, 70, 78);
    g.setColorAt(0, c.lighter(112));
    g.setColorAt(1, c.darker(118));
    p.fillPath(path, g);
    p.setPen(QPen(enabled ? c.lighter(150) : QColor(110, 110, 120), std::max(1.0, 1.0 * s)));
    p.drawPath(path);
}
}


// upright battles: the lower part of the screen as a C-Gear-style panel (black, a metal edge and
// a cyan light line along its top, a faint grid of lines)
void BattlePanel::paintBattleBackdrop(QPainter& p, const QRectF& r)
{
    const QColor cyan(64, 200, 255);
    const qreal u = r.width() / 100.0;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(r.adjusted(0, 0, 0, u * 6), u * 4, u * 4);   // (rounded only at the top)
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, QColor(40, 43, 50));          // opaque: nothing behind it shows through
    g.setColorAt(0.12, QColor(20, 22, 27));
    g.setColorAt(1, QColor(8, 9, 11));
    p.fillPath(shape, g);
    p.setClipPath(shape);
    p.setPen(QPen(QColor(64, 200, 255, 18), 1));
    for (qreal x = r.left() + u * 5; x < r.right(); x += u * 5) p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
    for (qreal y = r.top() + u * 5; y < r.bottom(); y += u * 5) p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    p.setClipping(false);
    p.setPen(QPen(QColor(110, 116, 128), std::max<qreal>(1.5, u * 0.4)));
    p.setBrush(Qt::NoBrush);
    p.drawPath(shape);
    QPointF a(r.left() + u * 8, r.top() + u * 1.6), b(r.right() - u * 8, r.top() + u * 1.6);
    p.setPen(QPen(QColor(64, 200, 255, 70), std::max<qreal>(3, u * 1.2), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(a, b);
    p.setPen(QPen(cyan, std::max<qreal>(1.2, u * 0.35), Qt::SolidLine, Qt::RoundCap));
    p.drawLine(a, b);
    p.restore();
}

BattlePanel::Dock BattlePanel::dock(int winW, int winH) const
{
    Dock d;
    const bool portrait = battleUpright;   // (an upright phone: paint() sets it from the window)
    // (upright: the battle's own area under the DS's view: big, filling it)
    d.s = std::max(1.0, portrait ? std::min(winW / 192.0 * 0.85, winH / 240.0) : winH / 192.0 * 0.5);
    d.unit = std::max(1, int(d.s + 0.5));
    const qreal s = d.s;
    d.gap = int(6 * s);
    // the right half of the screen's bottom, so the Pokemon on the left (yours) stay in view;
    // upright: the whole width, under the DS's view (the extra world below it)
    const int w = portrait ? int(winW - 16 * s) : int(std::min<qreal>(winW / 2.0 - 8 * s, 560 * s));
    const int x = winW - int(8 * s) - w;
    const int bottom = winH - int(8 * s);
    // HP boxes: a row per Pokemon on a side (2; a triple 3, each a little lower so it still fits
    // on a phone)
    const int rows = state.triple ? 3 : 2;
    const int gridH = int(2 * 30 * s) + d.gap, descH = int(42 * s), hpH = int(rows * (state.triple ? 38 : 44) * s) + (rows - 1) * d.gap / 2;
    d.grid = QRect(x, bottom - gridH, w, gridH);
    d.desc = QRect(x, d.grid.top() - d.gap - descH, w, descH);
    d.hp = QRect(x, d.desc.top() - d.gap - hpH, w, hpH);
    d.msg = QRect(x, d.desc.top(), w, bottom - d.desc.top());
    return d;
}

// The battle message (the game's text, names filled in), in the description + buttons' place.
void BattlePanel::paintMessage(QPainter& p, const QRect& r, const Dock& d)
{
    // the game's text (names already filled in by the game) as printed so far, a new line as a
    // space (GameData::Plain: codes dropped, the game's own symbols as look-alikes)
    const QString text = GameData::Plain(state.message, state.messageLen, ' ', state.messagePrinted);
    if (text.trimmed().isEmpty()) return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    DockBox(p, r, QColor(200, 208, 224), d.s);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, 16 * d.unit);
    p.setFont(font);
    ShadowText(p, QRectF(r).adjusted(14 * d.s, 8 * d.s, -14 * d.s, -8 * d.s), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, text);
    p.restore();
}

void BattlePanel::paintMoveInfo(QPainter& p, const QRect& areaMax, int slot, int bh)
{
    const Move& m = state.moves[slot];
    const std::optional<MoveInfo> it = moveOf(m.id);
    if (!it) return;
    const MoveInfo& mi = *it;
    // the card is as tall as its contents (header, stats, target line, description), bottom-aligned
    QRect area = areaMax;
    {
        QFont f = p.font();
        const int pad = bh * 0.28;
        int fixed = bh * 0.62 + pad * 0.8 + pad * 0.6 + bh * 0.62 + pad * 0.6 + bh * 0.36 + pad;
        int w = areaMax.width() - 2 * pad, size = std::max(10, int(bh * 0.4)), need = 0;
        for (; size > 7; size--)
        {
            PanelStyle::SetGameFont(f, size);
            need = QFontMetrics(f).boundingRect(QRect(0, 0, w, 10000), Qt::TextWordWrap, QString::fromStdString(mi.desc)).height();
            if (fixed + need <= areaMax.height()) break;
        }
        int h = std::min(areaMax.height(), fixed + need + pad / 2);
        area = QRect(areaMax.x(), areaMax.bottom() - h, areaMax.width(), h);
    }
    const QColor tc = TypeColors[mi.type % TypeCount];
    p.save();
    QPainterPath card;
    qreal rad = bh * 0.3;
    card.addRoundedRect(area, rad, rad);
    p.fillPath(card, QColor(250, 250, 252, 246));
    p.setPen(QPen(tc, std::max(2.0, bh * 0.06)));
    p.drawPath(card);

    QFont font = p.font();
    const int pad = bh * 0.28;
    QRect in = area.adjusted(pad, pad * 0.8, -pad, -pad);
    // header band in the type colour: name, type and category
    int headH = bh * 0.62;
    QRect head(area.x(), area.y(), area.width(), headH + pad * 0.8);
    QPainterPath hp;
    hp.addRoundedRect(head, rad, rad);
    QPainterPath clipBottom;
    clipBottom.addRect(QRectF(head.x(), head.y(), head.width(), head.height()));
    p.fillPath(hp.intersected(card), tc);
    PanelStyle::SetGameFont(font, std::max(10, int(bh * 0.38)));
    p.setFont(font);
    OutlinedText(p, QRect(in.x(), area.y(), in.width(), head.height()), Qt::AlignLeft | Qt::AlignVCenter,
                 QString::fromStdString(mi.name));
    QString cat = mi.category == "physical" ? "Physical" : mi.category == "special" ? "Special" : "Status";
    PanelStyle::SetGameFont(font, std::max(8, int(bh * 0.24)));
    p.setFont(font);
    OutlinedText(p, QRect(in.x(), area.y(), in.width(), head.height()), Qt::AlignRight | Qt::AlignVCenter,
                 QString("%1 · %2").arg(TypeNames[mi.type % TypeCount]).arg(cat));

    // stats: Power, Accuracy, PP (and priority when it isn't 0)
    struct Stat { QString label, value; };
    std::vector<Stat> stats = {
        {"Power", mi.power > 1 ? QString::number(mi.power) : QString::fromUtf8("—")},
        {"Accuracy", mi.accuracy > 100 || mi.accuracy == 0 ? QString::fromUtf8("—") : QString("%1%").arg(mi.accuracy)},
        {"PP", QString("%1/%2").arg(m.pp).arg(m.maxPP ? m.maxPP : mi.pp)},
    };
    if (mi.priority) stats.push_back({"Priority", QString("%1%2").arg(mi.priority > 0 ? "+" : "").arg(mi.priority)});
    int top = head.bottom() + pad * 0.6;
    int sw = in.width() / (int)stats.size(), sh = bh * 0.62;
    for (int i = 0; i < (int)stats.size(); i++)
    {
        QRect c(in.x() + i * sw, top, sw - pad * 0.4, sh);
        QPainterPath cp;
        cp.addRoundedRect(c, sh * 0.2, sh * 0.2);
        p.fillPath(cp, QColor(236, 240, 248));
        PanelStyle::SetGameFont(font, std::max(7, int(bh * 0.2)));
        p.setFont(font);
        p.setPen(QColor(110, 118, 136));
        p.drawText(c.adjusted(0, sh * 0.06, 0, -sh / 2), Qt::AlignCenter, stats[i].label);
        PanelStyle::SetGameFont(font, std::max(9, int(bh * 0.3)));
        p.setFont(font);
        p.setPen(QColor(40, 44, 56));
        p.drawText(c.adjusted(0, sh * 0.42, 0, -sh * 0.04), Qt::AlignCenter, stats[i].value);
    }
    top += sh + pad * 0.6;

    // target, then the description (what the move does)
    static const std::map<std::string, const char*> targets = {
        {"adjacent", "Targets one Pokémon"}, {"self_or_ally", "The user or an ally"}, {"ally", "Targets an ally"},
        {"adjacent_foe", "Targets one foe"}, {"all_adjacent", "Hits all others on the field"},
        {"all_adjacent_foes", "Hits both foes"}, {"user_party", "Affects your side"}, {"self", "Targets the user"},
        {"everyone", "Affects every Pokémon"}, {"random_foe", "Hits a random foe"}, {"field", "Affects the whole field"},
        {"foe_side", "Affects the foes' side"}, {"user_side", "Affects your side"}, {"counter", "Hits back the last attacker"}};
    auto tg = targets.find(mi.target);
    PanelStyle::SetGameFont(font, std::max(8, int(bh * 0.24)));
    p.setFont(font);
    p.setPen(tc.darker(150));
    p.drawText(QRect(in.x(), top, in.width(), bh * 0.32), Qt::AlignLeft | Qt::AlignVCenter,
               QString::fromUtf8(tg != targets.end() ? tg->second : mi.target.c_str()));
    top += bh * 0.36;
    // the description, as large as fits
    QRect desc(in.x(), top, in.width(), in.bottom() - top);
    QString d = QString::fromStdString(mi.desc);
    int size = std::max(10, int(bh * 0.4));
    for (; size > 7; size--)
    {
        PanelStyle::SetGameFont(font, size);
        QFontMetrics fm(font);
        if (fm.boundingRect(desc, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, d).height() <= desc.height()) break;
    }
    p.setFont(font);
    p.setPen(QColor(40, 44, 56));
    p.drawText(desc, Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, d);
    p.restore();
}


void BattlePanel::paintBattle(QPainter& p, int winW, int winH)
{
    const Dock d = dock(winW, winH);
    const qreal s = d.s;
    paintHPBoxes(p, d);
    if (state.engine) paintFieldStrip(p, d);   // Engine 7: weather, Trick Room, each side's effects
    if (state.mode == Hidden)
    {
        if (state.showMessage) paintMessage(p, d.msg, d);
        return;
    }

    p.save();   // caller sets the transform: window coordinates (scaled for HiDPI in the GL view)
    p.setRenderHint(QPainter::Antialiasing);
    QFont font = p.font();
    PanelStyle::SetGameFont(font, 16 * d.unit);
    QFont small = font;
    PanelStyle::SetGameFont(small, std::max(8, 12 * d.unit));
    const int gap = d.gap;
    const int cw = (d.grid.width() - gap) / 2, ch = (d.grid.height() - gap) / 2;
    auto cell = [&](int i) { return QRect(d.grid.x() + (i % 2) * (cw + gap), d.grid.y() + (i / 2) * (ch + gap), cw, ch); };

    // the description strip: what's being chosen, and the highlighted move's details
    QString who = state.species ? displayName(state.species, state.nick) : QString("Pokemon");
    int shown = -1;   // the move described: held, highlighted, else the last one used here, else the first
    if (state.mode == Moves)
    {
        if (heldMove() >= 0 && state.moves[heldMove()].id) shown = heldMove();
        else if (state.cursor >= 0 && state.cursor < 4 && state.moves[state.cursor].id) shown = state.cursor;
        else
        {
            int lm = (state.chooser >= 0 && state.chooser < 4) ? lastMove[state.chooser] : -1;
            shown = lm >= 0 && lm < 4 && state.moves[lm].id ? lm : 0;
        }
    }
    const std::optional<MoveInfo> shownInfo = shown >= 0 ? moveOf(state.moves[shown].id) : std::nullopt;
    const MoveInfo* mi = shownInfo ? &*shownInfo : nullptr;
    const QColor accent = mi ? TypeColors[mi->type % TypeCount] : QColor(200, 208, 224);
    DockBox(p, d.desc, accent.lighter(115), s);
    const bool hasBack = state.mode == Moves || state.mode == Targets || (state.mode == Actions && state.canBack);
    QRect descIn = d.desc.adjusted(int(12 * s), int(5 * s), -int(12 * s), -int(5 * s));
    if (hasBack)
    {
        const int bw = state.canShift ? 60 : 72;   // (with Shift beside it: both a little narrower)
        backRect = QRect(d.desc.right() - int((bw + 8) * s), d.desc.y() + int(7 * s), int(bw * s), d.desc.height() - int(14 * s));
        DockCell(p, backRect, QColor(96, 104, 128), s);
        p.setFont(font);
        ShadowText(p, backRect, Qt::AlignCenter, "Back");
        descIn.setRight(backRect.left() - int(10 * s));
        if (state.canShift)   // a triple's side Pokemon: Shift (to the centre) before Back
        {
            shiftRect = backRect.translated(-backRect.width() - int(8 * s), 0);
            DockCell(p, shiftRect, QColor(200, 150, 40), s);
            ShadowText(p, shiftRect, Qt::AlignCenter, "Shift");
            descIn.setRight(shiftRect.left() - int(10 * s));
        }
        if (state.mode == Moves && state.canMega)   // Mega Evolution: on = bright, off = dim
        {
            QRect left = state.canShift ? shiftRect : backRect;
            megaRect = left.translated(-left.width() - int(8 * s), 0);
            DockCell(p, megaRect, state.megaOn ? QColor(230, 70, 200) : QColor(120, 60, 120), s);
            ShadowText(p, megaRect, Qt::AlignCenter, state.megaOn ? "Mega ✓" : "Mega");
            descIn.setRight(megaRect.left() - int(10 * s));
        }
    }
    const qreal lineH = descIn.height() / 2.0;
    QRectF l1(descIn.x(), descIn.y(), descIn.width(), lineH), l2(descIn.x(), descIn.y() + lineH, descIn.width(), lineH);
    if (state.mode == Moves && mi)
    {
        const Move& m = state.moves[shown];
        p.setFont(font);
        const QString name = QString::fromStdString(mi->name);
        ShadowText(p, l1, Qt::AlignLeft | Qt::AlignVCenter, name, accent.lighter(150));
        // the game's type and category icons (32 x 16 DS pixels) after the name, whole-pixel scale
        qreal x = l1.x() + QFontMetricsF(font).horizontalAdvance(name) + 8 * s;
        const int k = std::max(1, int(l1.height() / 16 + 0.35));
        const QImage icons[2] = {GameData::TypeIcon(mi->type), GameData::CategoryIcon(QString::fromStdString(mi->category))};
        if (TypeSymbols())   // the type: our symbol in its circle (PanelStyle::TypeBadge)
        {
            const qreal br = 8 * k;
            TypeBadge(p, QPointF(x + br, l1.center().y()), br, mi->type);
            x += 2 * br + 3 * s;
        }
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        const std::vector<const QImage*> iconList = TypeSymbols() ? std::vector<const QImage*>{&icons[1]} : std::vector<const QImage*>{&icons[0], &icons[1]};
        for (const QImage* ic : iconList)
        {
            if (ic->isNull()) continue;
            QRectF r(x, l1.center().y() - 8 * k, 32 * k, 16 * k);
            p.drawImage(r, *ic);
            x = r.right() + 3 * s;
        }
        p.restore();
        QStringList bits;
        if (icons[0].isNull())   // no icons exported: say it in words
            bits << QString(TypeNames[mi->type % TypeCount]) << (mi->category == "physical" ? "Physical" : mi->category == "special" ? "Special" : "Status");
        if (mi->power > 1) bits << QString("Pow %1").arg(mi->power);
        bits << (mi->accuracy > 100 || mi->accuracy == 0 ? QString::fromUtf8("Acc —") : QString("Acc %1%").arg(mi->accuracy));
        bits << QString("PP %1/%2").arg(m.pp).arg(m.maxPP ? m.maxPP : mi->pp);
        if (mi->priority) bits << QString("Priority %1%2").arg(mi->priority > 0 ? "+" : "").arg(mi->priority);
        p.setFont(small);
        QRectF stats = l1;
        stats.setLeft(x + 4 * s);
        QString statText = QFontMetricsF(small).elidedText(bits.join(QString::fromUtf8(" · ")), Qt::ElideRight, stats.width());
        ShadowText(p, stats, Qt::AlignRight | Qt::AlignVCenter, statText, QColor(214, 218, 228));
        // the description: a ticker when it doesn't fit (a pause, then it scrolls on in a loop)
        p.setFont(font);
        // Engine 7: what it does to each Pokemon it reaches ("Bronzor x0 · Vaporeon 38-46%"), then
        // what the move is
        const QString ranges = state.engine ? engineRanges(shown) : QString();
        const QString desc = ranges.isEmpty() ? QString::fromStdString(mi->desc)
                                              : ranges + QString::fromUtf8("  \u00b7  ") + QString::fromStdString(mi->desc);
        const qreal textW = QFontMetricsF(font).horizontalAdvance(desc);
        const qint64 now = host.clock().nowMs();
        if (tickerMove != m.id) { tickerMove = m.id; tickerStart = now; }
        if (textW <= l2.width())
        {
            tickerRunning = false;
            ShadowText(p, l2, Qt::AlignLeft | Qt::AlignVCenter, desc, QColor(236, 236, 240));
        }
        else
        {
            tickerRunning = true;
            const qreal gapW = 48 * s, loop = textW + gapW, speed = 34 * s;   // window pixels per second
            const qreal t = (now - tickerStart) / 1000.0 - 1.0;   // 1 s pause first
            const qreal off = t <= 0 ? 0 : std::fmod(t * speed, loop);
            p.save();
            p.setClipRect(l2.adjusted(0, -4 * s, 0, 4 * s));
            for (qreal start = l2.x() - off; start < l2.right(); start += loop)
                ShadowText(p, QRectF(start, l2.y(), textW + 4 * s, l2.height()), Qt::AlignLeft | Qt::AlignVCenter, desc, QColor(236, 236, 240));
            p.restore();
        }
    }
    else
    {
        p.setFont(font);
        QString title = state.mode == Targets ? QString("Choose a target.") : Asks(state.mode) ? question() : QString("What will %1 do?").arg(who);
        ShadowText(p, QRectF(descIn), Qt::AlignLeft | Qt::AlignVCenter | (Asks(state.mode) ? int(Qt::TextWordWrap) : 0), title);
    }

    if (state.mode == Actions)
    {
        // the game's colours: red Fight, yellow Bag, green Pokemon, blue Run
        static const QColor gameColors[4] = {QColor(214, 58, 52), QColor(214, 150, 28), QColor(58, 160, 66), QColor(52, 110, 210)};
        static const char* labels[4] = {"Fight", "Bag", "Pokémon", "Run"};
        for (int i = 0; i < 4; i++)
        {
            QRect r = cell(i);
            const bool off = actionOff(i);   // a VS battle: no Bag; direct controls: the game's verdict
            DockCell(p, r, off ? QColor(70, 70, 78) : gameColors[i], s, !off);
            if (!off) buttonRects[i] = r;
            p.setFont(font);
            ShadowText(p, r, Qt::AlignCenter, QString::fromUtf8(labels[i]), off ? QColor(150, 150, 156) : QColor(248, 248, 248));
        }
    }
    else if (Asks(state.mode))   // the two answers, each as tall as the grid (No / Run where Run was)
    {
        const Answers answers = AnswersTo(state.mode);
        for (int i = 0; i < 2; i++)
        {
            const QRect r = cell(i).united(cell(i + 2));
            DockCell(p, r, answers.is[i].colour, s);
            buttonRects[i] = r;
            p.setFont(font);
            ShadowText(p, r, Qt::AlignCenter | Qt::TextWordWrap, answers.is[i].words);
        }
    }
    else if (state.mode == Moves)
    {
        for (int i = 0; i < 4; i++)
        {
            QRect r = cell(i);
            const Move& m = state.moves[i];
            const std::optional<MoveInfo> info = moveOf(m.id);
            int type = info ? info->type : 0;
            bool usable = m.id && m.pp > 0 && !m.locked;
            DockCell(p, r, m.id ? TypeColors[type % TypeCount] : QColor(70, 70, 78), s, m.id && usable);
            if (!m.id)
            {
                p.setFont(font);
                ShadowText(p, r, Qt::AlignCenter, QString::fromUtf8("—"), QColor(170, 170, 176));
                continue;
            }
            buttonRects[i] = r;
            QRectF in = QRectF(r).adjusted(12 * s, 0, -10 * s, 0);
            QString pp = QString("%1/%2").arg(m.pp).arg(m.maxPP);
            p.setFont(small);
            qreal ppW = QFontMetricsF(small).horizontalAdvance(pp) + 8 * s;
            QColor ppColor = m.pp == 0 ? QColor(255, 120, 100) : (m.maxPP && m.pp * 4 <= m.maxPP ? QColor(255, 214, 80) : QColor(236, 236, 240));
            ShadowText(p, in, Qt::AlignRight | Qt::AlignVCenter, pp, ppColor);
            p.setFont(font);
            QString name = info ? QString::fromStdString(info->name) : QString("Move %1").arg(m.id);
            name = QFontMetricsF(font).elidedText(name, Qt::ElideRight, in.width() - ppW);
            ShadowText(p, in, Qt::AlignLeft | Qt::AlignVCenter, name, usable ? QColor(248, 248, 248) : QColor(190, 190, 196));
        }
        if (shown >= 0 && buttonRects[shown].isValid() && state.cursor < 0)
        {
            // the move described above: a thin white outline
            QPainterPath path;
            path.addRoundedRect(QRectF(buttonRects[shown]).adjusted(-2 * s, -2 * s, 2 * s, 2 * s), 6 * s, 6 * s);
            p.setPen(QPen(QColor(255, 255, 255, 200), std::max(1.5, 1.5 * s)));
            p.drawPath(path);
        }
    }
    else   // Targets: like the field, foes on top, our side below (2x2; a triple 3x2)
    {
        const int n = state.triple ? Targets6 : 4;
        const int tw = (d.grid.width() - 2 * gap) / 3;
        auto tcell = [&](int i) {
            if (!state.triple) return cell(i);
            const int col = panelColumn(i), row = (i == 0 || i == 1 || i == FoeCentre) ? 0 : 1;
            return QRect(d.grid.x() + col * (tw + gap), d.grid.y() + row * (ch + gap), tw, ch);
        };
        for (int i = 0; i < n; i++)
        {
            const Mon& t = state.targets[i];
            QRect r = tcell(i);
            bool foe = i < 2 || i == FoeCentre;
            bool off = !state.allowed[i] || !t.valid;   // the chosen move can't go here
            QColor col = foe ? QColor(196, 70, 58) : QColor(60, 116, 210);
            DockCell(p, r, col, s, !off);
            if (!t.valid) continue;
            if (!off) buttonRects[i] = r;
            QRectF in = QRectF(r).adjusted(12 * s, 3 * s, -12 * s, -4 * s);
            p.setFont(font);
            // a triple's narrower cells: the name above its HP bar
            const QRectF nameR = state.triple ? QRectF(in.x(), in.y(), in.width(), in.height() * 0.62)
                                              : QRectF(in.x(), in.y(), in.width() * 0.62, in.height());
            ShadowText(p, nameR, Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetricsF(font).elidedText(displayName(t.species, t.nick), Qt::ElideRight, nameR.width()),
                       off ? QColor(160, 160, 166) : QColor(248, 248, 248));
            QRect bar = state.triple ? QRect(int(in.x()), int(in.y() + in.height() * 0.70), int(in.width()), int(5 * s))
                                     : QRect(int(in.x() + in.width() * 0.64), int(in.center().y() - 3 * s), int(in.width() * 0.36), int(6 * s));
            HPBar(p, bar, t.maxHP ? float(t.hp) / t.maxHP : 0);
            // how well the chosen move hits it (damaging moves picked through the panel; species
            // types, so abilities like Levitate and type changes aren't counted): a tag on the corner
            const std::optional<MoveInfo> mi = moveOf(chosenMove);
            // Engine 7: on the engine, the engine's own numbers (abilities, type changes, Scrappy
            // counted) and the damage range; else the species-type guess as before
            int chosenSlot = -1;
            for (int k = 0; k < 4; k++) if (chosenMove && state.moves[k].id == chosenMove) chosenSlot = k;
            const EngineCell* ec = state.engine && chosenSlot >= 0 ? &state.cells[chosenSlot][i] : nullptr;
            if (!off && ec && (ec->flags & (CellBlocked | CellDisguise | CellSub)))
            {
                // a substitute or Disguise in the way: "breaks sub" (red), "40–48% of sub",
                // "blocked", "Disguise" (grey); the pink rim = the highest roll breaks it
                const QString txt = engineTag(*ec);
                const QColor tagCol = (ec->flags & CellBreaks) ? QColor(200, 30, 72) : (ec->flags & CellSub) ? QColor(120, 92, 40) : QColor(64, 64, 70);
                p.setFont(small);
                const qreal tw = QFontMetricsF(small).horizontalAdvance(txt) + 12 * s, th = 16 * s;
                QRectF tag(r.right() - tw - 6 * s, r.top() - th * 0.55, tw, th);
                QPainterPath tp;
                tp.addRoundedRect(tag, th / 2, th / 2);
                p.fillPath(tp, tagCol);
                p.setPen(QPen((ec->flags & CellCanBreak) && !(ec->flags & CellBreaks) ? PanelStyle::Duo::Pink : QColor(255, 255, 255, 230), std::max(1.0, 1.2 * s)));
                p.drawPath(tp);
                ShadowText(p, tag, Qt::AlignCenter, txt, QColor(255, 255, 255));
            }
            else if (!off && ec && (ec->flags & (1 | 32)))
            {
                const int e = (ec->flags & 32) ? ec->eff4 : 4;
                QString txt;
                QColor tagCol(58, 66, 92);
                switch (e)
                {
                case 16: txt = QString::fromUtf8("\u00d74"); tagCol = QColor(214, 40, 48); break;
                case 8:  txt = QString::fromUtf8("\u00d72"); tagCol = QColor(236, 118, 32); break;
                case 2:  txt = QString::fromUtf8("\u00d7\u00bd"); tagCol = QColor(70, 112, 190); break;
                case 1:  txt = QString::fromUtf8("\u00d7\u00bc"); tagCol = QColor(48, 72, 140); break;
                case 0:  txt = QString::fromUtf8("\u00d70"); tagCol = QColor(64, 64, 70); break;
                default: break;   // x1: the range alone
                }
                if (e != 0 && (ec->flags & 1))
                {
                    const QString range = (ec->flags & 4) ? QString("KO")
                        : (ec->minPct10 == ec->maxPct10 || (ec->flags & 16)) ? QString("%1%").arg(ec->maxPct10 / 10.0, 0, 'f', ec->maxPct10 < 100 ? 1 : 0)
                        : QString::fromUtf8("%1\u2013%2%").arg(int(ec->minPct10 / 10.0 + 0.5)).arg(int(ec->maxPct10 / 10.0 + 0.5));
                    txt = txt.isEmpty() ? range : txt + " " + range;
                    if (ec->flags & 4) tagCol = QColor(200, 30, 72);
                }
                if (!txt.isEmpty())
                {
                    p.setFont(small);
                    const qreal tw = QFontMetricsF(small).horizontalAdvance(txt) + 12 * s, th = 16 * s;
                    QRectF tag(r.right() - tw - 6 * s, r.top() - th * 0.55, tw, th);
                    QPainterPath tp;
                    tp.addRoundedRect(tag, th / 2, th / 2);
                    p.fillPath(tp, tagCol);
                    p.setPen(QPen((ec->flags & 8) ? PanelStyle::Duo::Pink : QColor(255, 255, 255, 230), std::max(1.0, 1.2 * s)));
                    p.drawPath(tp);
                    ShadowText(p, tag, Qt::AlignCenter, txt, QColor(255, 255, 255));
                }
            }
            else if (!off && !ec && chosenMove && mi && mi->category != "status" && mi->power != 0
                     && !(host.game().gameSettings & NewGameSetup::NoNumbers))   // (the new-game settings: no numbers)
            {
                int e = effectiveness(mi->type, t);
                const char* label = nullptr;
                QColor tagCol;
                switch (e)
                {
                case 16: label = "\u00d74"; tagCol = QColor(214, 40, 48); break;
                case 8:  label = "\u00d72"; tagCol = QColor(236, 118, 32); break;
                case 2:  label = "\u00d7\u00bd"; tagCol = QColor(70, 112, 190); break;
                case 1:  label = "\u00d7\u00bc"; tagCol = QColor(48, 72, 140); break;
                case 0:  label = "\u00d70"; tagCol = QColor(64, 64, 70); break;
                default: break;   // x1 or unknown: no tag
                }
                if (label)
                {
                    QFont tf = small;
                    p.setFont(tf);
                    const QString txt = QString::fromUtf8(label);
                    const qreal tw = QFontMetricsF(tf).horizontalAdvance(txt) + 12 * s, th = 16 * s;
                    QRectF tag(r.right() - tw - 6 * s, r.top() - th * 0.55, tw, th);
                    QPainterPath tp;
                    tp.addRoundedRect(tag, th / 2, th / 2);
                    p.fillPath(tp, tagCol);
                    p.setPen(QPen(QColor(255, 255, 255, 230), std::max(1.0, 1.2 * s)));
                    p.drawPath(tp);
                    ShadowText(p, tag, Qt::AlignCenter, txt, QColor(255, 255, 255));
                }
            }
        }
    }

    // controller highlight
    QRect hl = state.cursor == CursorBack ? backRect : state.cursor == CursorShift ? shiftRect
             : state.cursor == CursorMega ? megaRect
             : (state.cursor >= 0 && state.cursor < Targets6) ? buttonRects[state.cursor] : QRect();
    if (!hl.isNull())
    {
        QPainterPath path;
        path.addRoundedRect(QRectF(hl).adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 7 * s, 7 * s);
        p.setPen(QPen(PanelStyle::Duo::Pink, std::max(2.5, 2.2 * s)));
        p.drawPath(path);
    }
    p.restore();
}
