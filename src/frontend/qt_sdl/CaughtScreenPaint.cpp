/*
    Duotone: the caught screen's drawing (GPL-3.0, same as melonDS). What and why: CaughtScreen.h
    and docs/MENUS.md "The caught screen".

    The three steps as Playwright approved them (2026-12-08, card 3yqchjbp; mock-ups
    build/mockups/caught/: a PC at 1280 x 720, a phone held sideways at 844 x 390). Sizes here are
    the mock-ups' pixels: a PC's card is laid out on a 1280 x 720 design scaled to fit the window
    (s = window pixels per design pixel), a phone's card fills the safe rect (inside the cutout and
    the corners) on a 776 x 362 design (the mock-up less its margins). The mock-ups' colours stand
    for the Duo tokens (PanelStyle::Duo); the card is a DuoCard, the controller's place a
    DuoHighlight.
*/
#include "CaughtScreen.h"

#include <QPainterPath>
#include <algorithm>
#include <cmath>

#include "AffixScreens.h"
#include "GameData.h"
#include "MenuScreens.h"
#include "PanelStyle.h"
#include "TextUI.h"

using namespace melonDS;
using namespace PanelStyle;

namespace
{
// the design sizes (the mock-ups' pixels)
const qreal DeskW = 1280, DeskH = 720;          // a PC's window
const qreal PhoneW = 776, PhoneH = 362;         // a phone's card (844 x 390 less its margins)
const qreal CaughtW = 640, CaughtH = 366;       // step 1 on a PC
const qreal DetailsW = 820, DetailsH = 500;     // step 2 on a PC
const qreal NameW = 520, NameH = 330, NameKeysH = 250;   // step 3 on a PC (+ the keys with a controller)

const char* Natures[25] = {"Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish",
                           "Lax", "Timid", "Hasty", "Serious", "Jolly", "Naive", "Modest", "Mild", "Quiet",
                           "Bashful", "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky"};
// the stats in the order shown (the game keeps HP, Atk, Def, Spe, SpA, SpD), as the summary card
const int ShowOrder[6] = {0, 1, 2, 4, 5, 3};
const char* StatNames[6] = {"HP", "Attack", "Defense", "Speed", "Sp. Atk", "Sp. Def"};

// a rect `w` x `h` design pixels at (x, y) in `card`
QRectF At(const QRectF& card, qreal s, qreal x, qreal y, qreal w, qreal h) { return QRectF(card.x() + x * s, card.y() + y * s, w * s, h * s); }

// The pixel font at `px` painter units, set in device pixels (crisp on a Retina Mac and a phone:
// PanelStyle::DeviceScale); one line elided to the rect unless wrapped
void Write(QPainter& p, const QRectF& r, int flags, const QString& t, qreal px, const QColor& c)
{
    const qreal d = DeviceScale(p);
    const QFont f = DeviceGameFont(p, px, d);
    const QRectF rd(r.x() * d, r.y() * d, r.width() * d, r.height() * d);
    const QString shown = flags & Qt::TextWordWrap ? t : QFontMetrics(f).elidedText(t, Qt::ElideRight, int(rd.width()));
    p.save();
    p.scale(1 / d, 1 / d);
    p.setFont(f);
    p.setPen(c);
    p.drawText(rd, flags, shown);
    p.restore();
}

qreal WriteWidth(const QPainter& p, const QString& t, qreal px)
{
    const qreal d = DeviceScale(p);
    return QFontMetricsF(DeviceGameFont(p, px, d)).horizontalAdvance(t) / d;
}

qreal WrappedHeight(const QPainter& p, const QString& t, qreal w, qreal px)
{
    const qreal d = DeviceScale(p);
    return QFontMetricsF(DeviceGameFont(p, px, d)).boundingRect(QRectF(0, 0, w * d, 1e6), Qt::TextWordWrap, t).height() / d;
}

void Rounded(QPainter& p, const QRectF& r, qreal radius, const QBrush& fill, const QColor& line = QColor(), qreal width = 0)
{
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    p.fillPath(path, fill);
    if (line.isValid() && width > 0)
    {
        p.setPen(QPen(line, width));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}

// a colour over another at `amount` (the mock-ups' tinted fills: Duo::Blue over Duo::Card)
QColor Over(const QColor& base, const QColor& top, qreal amount)
{
    return QColor(int(base.red() + (top.red() - base.red()) * amount), int(base.green() + (top.green() - base.green()) * amount),
                  int(base.blue() + (top.blue() - base.blue()) * amount));
}
// the name line: the species' name, its sex and a shiny star; returns its right end
qreal NameLine(QPainter& p, const QRectF& r, qreal px, const QString& name, int gender, bool shiny, int align = Qt::AlignLeft)
{
    QString marks;
    QColor markCol = Duo::Text;
    if (gender < 2) { marks = gender ? QString(QChar(0x2640)) : QString(QChar(0x2642)); markCol = gender ? Duo::Pink : Duo::Blue; }
    const qreal nw = WriteWidth(p, name, px), mw = marks.isEmpty() ? 0 : WriteWidth(p, marks, px * 0.6) + px * 0.3;
    const qreal sw = shiny ? WriteWidth(p, QString(QChar(0x2605)), px * 0.6) + px * 0.25 : 0;
    qreal x = align == Qt::AlignHCenter ? r.center().x() - (nw + mw + sw) / 2 : r.left();
    Write(p, QRectF(x, r.top(), std::min(nw, r.width()) + 1, r.height()), Qt::AlignLeft | Qt::AlignVCenter, name, px, Duo::Text);
    x += std::min(nw, r.width());
    if (!marks.isEmpty()) { Write(p, QRectF(x + px * 0.3, r.top(), mw + 4, r.height()), Qt::AlignLeft | Qt::AlignVCenter, marks, px * 0.6, markCol); x += mw; }
    if (shiny) { Write(p, QRectF(x + px * 0.25, r.top(), sw + 4, r.height()), Qt::AlignLeft | Qt::AlignVCenter, QString(QChar(0x2605)), px * 0.6, Duo::Amber); x += sw; }
    return x;
}
}  // namespace

// ---------------------------------------------------------------- the frame

void CaughtScreen::paintBackdrop(QPainter& p, const QRectF& r) const
{
    p.fillRect(r, Duo::Bg);
    if (mon.rarity <= 0) return;
    QRadialGradient g(QPointF(r.center().x(), r.top() + r.height() * 0.4), std::max(r.width(), r.height()) * 0.6);
    QColor a = AffixScreens::TierColor(mon.rarity);
    a.setAlpha(46);
    g.setColorAt(0, a);
    g.setColorAt(1, QColor(0, 0, 0, 0));
    p.fillRect(r, g);
}

void CaughtScreen::paint(QPainter& p, int winW, int winH, bool phone, TextUI& text)
{
    const qint64 ms = clock.isValid() ? clock.elapsed() : 0;
    const qreal in = std::min<qreal>(1, ms / 260.0), ease = 1 - (1 - in) * (1 - in) * (1 - in);
    hits.clear();
    fieldRect = QRectF();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    paintBackdrop(p, QRectF(0, 0, winW, winH));

    // which card: the step, or step 1 with a line of what happens once the player is done
    const bool waiting = phase == Finishing || ask != Ask::None;
    const Step shownStep = waiting ? Step::Caught : step;
    // the controller's keys under a PC's name box once it is used (TextUI's own highlight)
    const bool deskKeys = !phone && shownStep == Step::Name && phase == Naming && text.namingKeyboard().pad;
    QRectF card;
    qreal s = 1;
    if (phone)
    {
        const QRectF safe = MenuStyle::MakeCanvas(winW, winH, true).safe;
        s = std::min(safe.width() / PhoneW, safe.height() / PhoneH);
        card = QRectF(safe.center().x() - PhoneW * s / 2, safe.center().y() - PhoneH * s / 2, PhoneW * s, PhoneH * s);
    }
    else
    {
        s = std::min(winW / DeskW, winH / DeskH);
        const QSizeF size = shownStep == Step::Details ? QSizeF(DetailsW, DetailsH)
                            : shownStep == Step::Name  ? QSizeF(NameW, NameH + (deskKeys ? NameKeysH : 0))
                                                       : QSizeF(CaughtW, CaughtH);
        card = QRectF(winW / 2.0 - size.width() * s / 2, winH / 2.0 - size.height() * s / 2, size.width() * s, size.height() * s);
    }
    // the card rises a little as the screen opens
    p.translate(0, 18 * s * (1 - ease));
    p.setOpacity(ease);
    {
        // its shadow, then the card (dark, the blue-to-pink line along its top)
        QColor sh = Duo::Edge;
        sh.setAlpha(140);
        Rounded(p, card.translated(0, 12 * s).adjusted(-6 * s, -2 * s, 6 * s, 10 * s), 24 * s, sh);
        DuoCard(p, card, 18 * s, 255);
        Rounded(p, card, 18 * s, Qt::NoBrush, Duo::Line, std::max<qreal>(1, s));
    }
    if (shownStep == Step::Details) paintDetails(p, card, s, phone);
    else if (shownStep == Step::Name) paintName(p, card, s, phone, phone || deskKeys, text);
    else paintCaught(p, card, s, phone);
    if (shownStep != Step::Name) text.paintNameKeys(p, QRectF(), TextUI::NameKeys::Hidden);   // (no keys to tap)
    p.restore();
}

// ---------------------------------------------------------------- parts

void CaughtScreen::paintSprite(QPainter& p, const QRectF& box, qreal s, qint64 ms) const
{
    const QColor tier = mon.rarity > 0 ? AffixScreens::TierColor(mon.rarity) : Duo::Line;
    if (mon.rarity > 0)
        for (int k = 4; k >= 1; k--)   // a soft glow in the tier's colour
        {
            QColor g = tier;
            g.setAlpha(16);
            Rounded(p, box.adjusted(-k * 4 * s, -k * 4 * s, k * 4 * s, k * 4 * s), (16 + k * 4) * s, g);
        }
    Rounded(p, box, 16 * s, Duo::Card, tier, 2 * s);
    if (!spriteOk || front.frames.empty()) return;
    const QImage& img = front.frames[front.frameAt(ms * 60 / 1000)];
    const qreal dpr = DeviceScale(p);
    const QRectF inner = box.adjusted(8 * s, 8 * s, -8 * s, -8 * s);
    const int k = std::max(1, int(std::floor(std::min(inner.width() / std::max(1, front.box.width()),
                                                      inner.height() / std::max(1, front.box.height())) * dpr)));
    const qreal ps = k / dpr;
    // the loop's box centred in ours, on whole device pixels
    const QPointF tl(std::round((box.center().x() - front.box.width() * ps / 2) * dpr) / dpr,
                     std::round((box.center().y() - front.box.height() * ps / 2) * dpr) / dpr);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(QRectF(tl, QSizeF(img.width() * ps, img.height() * ps)), img);
    p.restore();
}

bool CaughtScreen::focused(Hit what, int index) const
{
    if (!padUsed) return false;
    if (step == Step::Caught) return (what == Hit::Nickname && focus == 0) || (what == Hit::Details && focus == 1) || (what == Hit::Done && focus == 2);
    if (step != Step::Details) return false;
    const int rows = detailItems() - 2;
    if (what == Hit::Affix) return focus == index && focus < rows;
    return (what == Hit::Nickname && focus == rows) || (what == Hit::Back && focus == rows + 1);
}

void CaughtScreen::button(QPainter& p, const QRectF& r, qreal s, const QString& label, bool primary, Hit what, int index)
{
    const qreal radius = 12 * s;
    if (primary) Rounded(p, r, radius, Over(Duo::Card, Duo::Blue, 0.2), Duo::Blue, 2 * s);
    else Rounded(p, r, radius, Duo::Card, Duo::Line, std::max<qreal>(1, s));
    Write(p, r, Qt::AlignCenter, label, (primary ? 17 : 16) * s, Duo::Text);
    if (focused(what, index)) DuoHighlight(p, r.adjusted(-4 * s, -4 * s, 4 * s, 4 * s), radius + 4 * s, 3 * s);
    hits.push_back({r, what, index});
}

// ---------------------------------------------------------------- 1. Caught!

void CaughtScreen::paintCaught(QPainter& p, const QRectF& card, qreal s, bool phone)
{
    auto R = [&](qreal x, qreal y, qreal w, qreal h) { return At(card, s, x, y, w, h); };
    const qint64 ms = clock.isValid() ? clock.elapsed() : 0;
    const bool waiting = phase == Finishing || ask != Ask::None;
    const qreal cw = phone ? PhoneW : CaughtW, ch = phone ? PhoneH : CaughtH;
    const bool toPC = partyBefore >= 6;
    // where things go: a PC's card = header, then sprite + facts, then the buttons; a phone's =
    // the sprite on the left, the header, facts and buttons on the right (all centred down it)
    qreal sx = 0, sy = 0, sz = 0, tx = 0, ty = 0, tw = 0, by = 0;
    if (phone)
    {
        sz = 170; sx = 22; sy = (ch - sz) / 2 + 2;
        tx = sx + sz + 22; tw = cw - tx - 22;
        const qreal h = 26 + 8 + 40 + 8 + 24 + 8 + 22 + 8 + 22 + (toPC ? 30 : 0) + 14 + 52;
        ty = (ch - h) / 2 + 2;
        by = ty + h - 52;
    }
    else
    {
        sz = 176; sx = 36; sy = 76;
        tx = sx + sz + 28; tw = cw - tx - 36; ty = 32;
        by = 274;
    }
    // header: Caught! and NEW (a new Pokedex entry) / already in it
    const QRectF head = phone ? R(tx, ty, tw, 26) : R(36, ty, cw - 72, 26);
    Write(p, head, Qt::AlignLeft | Qt::AlignVCenter, isNew ? QString("Caught!") : QString::fromUtf8("Caught! · already in your Pokédex"), 15 * s, Duo::Dim);
    if (isNew)
    {
        const QString tag = QString::fromUtf8("NEW to your Pokédex");
        const qreal w = WriteWidth(p, tag, 13 * s) + 24 * s;
        const QRectF pill(head.right() - w, head.top(), w, head.height());
        Rounded(p, pill, pill.height() / 2, Duo::Amber);
        Write(p, pill, Qt::AlignCenter, tag, 13 * s, Duo::Edge);
    }
    paintSprite(p, R(sx, sy, sz, sz), s, ms);

    // the facts
    qreal y = phone ? ty + 26 + 8 : sy + 6;
    const qreal nameH = phone ? 40 : 46, namePx = phone ? 34 : 38;
    NameLine(p, R(tx, y, tw, nameH), namePx * s, speciesName(mon.species), mon.gender, mon.shiny);
    y += nameH + (phone ? 8 : 6);
    {
        // tier · Lv. N · its types
        qreal x = card.x() + tx * s;
        const qreal rowY = card.y() + y * s, rowH = 24 * s;
        auto word = [&](const QString& t, const QColor& c) {
            const qreal w = WriteWidth(p, t, 15 * s);
            Write(p, QRectF(x, rowY, w + 2, rowH), Qt::AlignLeft | Qt::AlignVCenter, t, 15 * s, c);
            x += w;
        };
        auto dot = [&] { x += 8 * s; word(QString::fromUtf8("·"), Duo::Line); x += 8 * s; };
        if (mon.rarity > 0) { word(AffixScreens::TierName(mon.rarity), AffixScreens::TierColor(mon.rarity)); dot(); }
        word(QString("Lv. %1").arg(mon.level), Duo::Dim);
        DuoSpeciesFacts ty;
        if (duo_data_species(u16(mon.species), &ty))
            for (int k = 0; k < (ty.types[0] == ty.types[1] ? 1 : 2); k++)
            {
                dot();
                const int t = ty.types[k];
                const QString tn = GameData::TypeName(t);
                const qreal w = WriteWidth(p, tn, 13 * s) + 20 * s + (HasTypeSymbol(t) ? 18 * s : 0);
                const QRectF pill(x, rowY + 1 * s, w, rowH - 2 * s);
                Rounded(p, pill, 6 * s, Duo::Card2, Duo::Line, std::max<qreal>(1, s));
                qreal lx = pill.left() + 10 * s;
                if (HasTypeSymbol(t)) { TypeBadge(p, QPointF(lx + 7 * s, pill.center().y()), 7 * s, t); lx += 18 * s; }
                Write(p, QRectF(lx, pill.top(), pill.right() - lx, pill.height()), Qt::AlignLeft | Qt::AlignVCenter, tn, 13 * s, Duo::Text);
                x += w - 8 * s;
            }
    }
    y += 24 + (phone ? 8 : 12);
    const qreal lineH = phone ? 22 : 24, linePx = phone ? 15 : 16;
    {
        const int no = unovaNumber();
        QString dex = no > 0 ? QString("Unova #%1").arg(no, 3, 10, QChar('0')) : QString("National #%1").arg(mon.species, 3, 10, QChar('0'));
        const QString cat = category();
        if (!cat.isEmpty()) dex += QString::fromUtf8(" · ") + cat;
        Write(p, R(tx, y, tw, lineH), Qt::AlignLeft | Qt::AlignVCenter, dex, linePx * s, Duo::Text);
    }
    y += lineH + (phone ? 8 : 4);
    {
        // N affixes · their names in a line (prefixes blue, suffixes pink), elided at the edge
        const QRectF r = R(tx, y, tw, lineH);
        const int n = mon.affixCount();
        if (!n) Write(p, r, Qt::AlignLeft | Qt::AlignVCenter, "No affixes", linePx * s, Duo::Dim);
        else
        {
            qreal x = r.left();
            auto run = [&](const QString& t, const QColor& c) {
                if (x >= r.right()) return;
                const qreal w = std::min(WriteWidth(p, t, linePx * s), r.right() - x);
                Write(p, QRectF(x, r.top(), w + 1, r.height()), Qt::AlignLeft | Qt::AlignVCenter, t, linePx * s, c);
                x += w;
            };
            run(QString("%1 affix%2").arg(n).arg(n == 1 ? "" : "es") + QString::fromUtf8(" · "), Duo::Text);
            for (int i = 0; i < n; i++)
            {
                if (i) run(", ", Duo::Text);
                run(affixName(mon.affix(i)), i < int(mon.prefixes.size()) ? Duo::Blue : Duo::Pink);
            }
        }
    }
    y += lineH;
    if (toPC)
        Write(p, R(tx, y + (phone ? 6 : 4), tw, lineH), Qt::AlignLeft | Qt::AlignVCenter, "Goes to the PC: your party is full.", linePx * s, Duo::Dim);

    // the buttons, or what happens now
    const qreal bx = phone ? tx : 36, bw = phone ? tw : cw - 72, bh = phone ? 52 : 48;
    if (waiting)
    {
        QString msg;
        const QString nm = nameLen > 0 ? finalName : speciesName(mon.species);
        if (phase != Finishing) msg = "Getting things ready…";
        else if (toPC) msg = QString("%1 was sent to the PC.").arg(nm);
        else if (partyBefore >= 0) msg = QString("%1 joined your party!").arg(nm);
        else msg = QString("%1 is yours!").arg(nm);
        const QRectF r = R(bx, by, bw, bh);
        Write(p, r.adjusted(0, 0, -40 * s, 0), Qt::AlignLeft | Qt::AlignVCenter, msg, (phase == Finishing ? 20 : 16) * s,
              phase == Finishing ? Duo::Text : Duo::Dim);
        Spinner(p, QPointF(r.right() - 16 * s, r.center().y()), 10 * s);
        return;
    }
    const qreal gap = (phone ? 10 : 12);
    const qreal dw = (phone ? 20 : 22) * 2 + WriteWidth(p, "Details", 16 * s) / s, ow = (phone ? 20 : 22) * 2 + WriteWidth(p, "Done", 16 * s) / s;
    const qreal nw = bw - dw - ow - 2 * gap;
    button(p, R(bx, by, nw, bh), s, "Give a nickname", true, Hit::Nickname);
    button(p, R(bx + nw + gap, by, dw, bh), s, "Details", false, Hit::Details);
    button(p, R(bx + nw + gap + dw + gap, by, ow, bh), s, "Done", false, Hit::Done);
    if (!phone)
    {
        const QString hint = padUsed ? QString::fromUtf8("A = choose · ◀ ▶ = move · START = Done (keeps the name)")
                                     : QString::fromUtf8("Enter = Give a nickname · D = Details · Esc = Done (keeps the name)");
        Write(p, R(36, by + bh + 12, bw, 18), Qt::AlignLeft | Qt::AlignVCenter, hint, 13 * s, Duo::Dim);
    }
}

// ---------------------------------------------------------------- 2. Details

void CaughtScreen::paintDetails(QPainter& p, const QRectF& card, qreal s, bool phone)
{
    auto R = [&](qreal x, qreal y, qreal w, qreal h) { return At(card, s, x, y, w, h); };
    const qint64 ms = clock.isValid() ? clock.elapsed() : 0;
    const qreal cw = phone ? PhoneW : DetailsW, ch = phone ? PhoneH : DetailsH;
    const qreal side = phone ? 180 : 220;
    // the side column: sprite, name, tier and level, nature, ability
    {
        const qreal sz = phone ? 110 : 150, top = phone ? 18 : 28;
        paintSprite(p, R((side - sz) / 2, top, sz, sz), s, ms);
        qreal y = top + sz + (phone ? 8 : 14);
        NameLine(p, R(10, y, side - 20, phone ? 26 : 30), (phone ? 19 : 22) * s, speciesName(mon.species), mon.gender, mon.shiny, Qt::AlignHCenter);
        y += phone ? 30 : 36;
        const QString tl = (mon.rarity > 0 ? AffixScreens::TierName(mon.rarity) + QString::fromUtf8(" · ") : QString()) + QString("Lv. %1").arg(mon.level);
        Write(p, R(10, y, side - 20, 20), Qt::AlignHCenter | Qt::AlignVCenter, tl, 14 * s, mon.rarity > 0 ? AffixScreens::TierColor(mon.rarity) : Duo::Dim);
        y += phone ? 24 : 26;
        Write(p, R(10, y, side - 20, 20), Qt::AlignHCenter | Qt::AlignVCenter, QString("%1 nature").arg(Natures[mon.nature % 25]), 13 * s, Duo::Dim);
        y += 20;
        Write(p, R(10, y, side - 20, 20), Qt::AlignHCenter | Qt::AlignVCenter, GameData::AbilityName(mon.ability), 13 * s, Duo::Dim);
        p.fillRect(R(side, 4, 0, ch - 4).adjusted(0, 0, std::max<qreal>(1, s), 0), Duo::Line);
    }
    const qreal px = side + (phone ? 16 : 26), pw = cw - px - (phone ? 16 : 26);
    // the tabs (as the summary card's: Info / Stats / Moves / Affixes N)
    {
        const int n = mon.affixCount();
        const QString names[4] = {"Info", "Stats", "Moves", n ? QString::fromUtf8("Affixes · %1").arg(n) : QString("Affixes")};
        const qreal tabY = phone ? 12 : 22, tabH = phone ? 44 : 40, gap = 6;
        qreal x = px;
        for (int i = 0; i < 4; i++)
        {
            const qreal w = phone ? (pw - 3 * gap) / 4 : WriteWidth(p, names[i], 15 * s) / s + 32;
            const QRectF r = R(x, tabY, w, tabH);
            if (i == tab) Rounded(p, r, 10 * s, Over(Duo::Card, Duo::Blue, 0.2), Duo::Blue, 2 * s);
            else Rounded(p, r, 10 * s, Qt::NoBrush, Duo::Line, std::max<qreal>(1, s));
            Write(p, r, Qt::AlignCenter, names[i], 15 * s, i == tab ? Duo::Text : Duo::Dim);
            hits.push_back({r, Hit(int(Hit::Tab0) + i), i});
            x += w + gap;
        }
        if (!phone)
            Write(p, R(x, tabY, cw - 26 - x, tabH), Qt::AlignRight | Qt::AlignVCenter, padUsed ? "L / R: tabs" : QString::fromUtf8("◀ ▶: tabs"), 12 * s, Duo::Dim);
    }
    // the tab's page, then the buttons
    const qreal bh = phone ? 52 : 48, by = ch - (phone ? 14 : 24) - bh;
    const qreal top = phone ? 66 : 78;
    const QRectF area = R(px, top, pw, by - (phone ? 10 : 16) - top);
    if (tab == 0) paintInfo(p, area, s);
    else if (tab == 1) paintStats(p, area, s);
    else if (tab == 2) paintMoves(p, area, s);
    else paintAffixes(p, area, s, phone);
    const qreal backW = 44 + WriteWidth(p, "Back", 16 * s) / s, gap = phone ? 10 : 12;
    button(p, R(px, by, pw - backW - gap, bh), s, "Give a nickname", true, Hit::Nickname);
    button(p, R(px + pw - backW, by, backW, bh), s, "Back", false, Hit::Back);
}

void CaughtScreen::paintInfo(QPainter& p, const QRectF& area, qreal s)
{
    // two columns of label-over-value cells, then the Pokedex's entry (the ROM's own words)
    const qreal colW = (area.width() - 16 * s) / 2, cellH = std::min<qreal>(46 * s, area.height() / 6);
    auto cell = [&](int col, int row, const QString& label, const QString& value) {
        const QRectF r(area.left() + col * (colW + 16 * s), area.top() + row * cellH, colW, cellH);
        Write(p, QRectF(r.left(), r.top(), r.width(), r.height() * 0.42), Qt::AlignLeft | Qt::AlignBottom, label, 12 * s, Duo::Dim);
        Write(p, QRectF(r.left(), r.top() + r.height() * 0.42, r.width(), r.height() * 0.58), Qt::AlignLeft | Qt::AlignVCenter, value, 16 * s, Duo::Text);
        return r;
    };
    const int no = unovaNumber();
    cell(0, 0, QString::fromUtf8("Pokédex"), no > 0 ? QString("Unova #%1 · National #%2").arg(no, 3, 10, QChar('0')).arg(mon.species, 3, 10, QChar('0'))
                                                   : QString("National #%1").arg(mon.species, 3, 10, QChar('0')));
    cell(1, 0, "Category", category());
    {
        const QRectF r = cell(0, 1, "Type", QString());
        DuoSpeciesFacts ty;
        if (duo_data_species(u16(mon.species), &ty))
        {
            qreal x = r.left();
            const qreal cy = r.top() + r.height() * 0.71;
            for (int k = 0; k < (ty.types[0] == ty.types[1] ? 1 : 2); k++)
            {
                const int t = ty.types[k];
                if (HasTypeSymbol(t)) { TypeBadge(p, QPointF(x + 9 * s, cy), 9 * s, t); x += 24 * s; }
                const QString tn = GameData::TypeName(t);
                Write(p, QRectF(x, cy - 12 * s, colW, 24 * s), Qt::AlignLeft | Qt::AlignVCenter, tn, 16 * s, Duo::Text);
                x += WriteWidth(p, tn, 16 * s) + 16 * s;
            }
        }
    }
    const int idx = dexIndex(mon.species, mon.form);
    auto line = [](const std::vector<QString>& v, int i) { return i >= 0 && i < int(v.size()) ? v[i] : QString(); };
    cell(1, 1, QString::fromUtf8("Height · Weight"), QString::fromUtf8("%1 · %2").arg(line(heights, idx), line(weights, idx)));
    cell(0, 2, "Nature", Natures[mon.nature % 25]);
    cell(1, 2, "Held item", mon.item ? GameData::ItemName(mon.item) : QString("None"));
    QString entry = line(entries, idx);
    entry.replace('\n', ' ');
    // (as tall as its words, at most the room left)
    const qreal top = area.top() + 3 * cellH + 10 * s;
    const qreal fit = WrappedHeight(p, entry, area.width() - 28 * s, 14 * s) + 16 * s;
    const QRectF er(area.left(), top, area.width(), std::min(fit, area.bottom() - top));
    if (er.height() > 20 * s && !entry.isEmpty())
    {
        Rounded(p, er, 10 * s, Duo::Card);
        Write(p, er.adjusted(14 * s, 8 * s, -14 * s, -8 * s), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, entry, 14 * s, Duo::Text);
    }
}

void CaughtScreen::paintStats(QPainter& p, const QRectF& area, qreal s)
{
    // each stat: its name (the nature's raised one pink, lowered one blue), the value and a bar of
    // the species' base stat (out of 200)
    DuoSpeciesFacts ty{};
    const bool facts = duo_data_species(u16(mon.species), &ty);
    const int up = mon.nature / 5, down = mon.nature % 5;
    const qreal rowH = area.height() / 7;
    for (int i = 0; i < 6; i++)
    {
        const int k = ShowOrder[i];
        const QRectF r(area.left(), area.top() + i * rowH, area.width(), rowH);
        QColor lab = Duo::Dim;
        if (k > 0 && up != down && k - 1 == up) lab = Duo::Pink;
        if (k > 0 && up != down && k - 1 == down) lab = Duo::Blue;
        Write(p, QRectF(r.left(), r.top(), 110 * s, r.height()), Qt::AlignLeft | Qt::AlignVCenter, StatNames[k], 15 * s, lab);
        const QString v = k == 0 ? QString("%1/%2").arg(mon.hp).arg(mon.stats[0]) : QString::number(mon.stats[k]);
        Write(p, QRectF(r.left() + 110 * s, r.top(), 80 * s, r.height()), Qt::AlignRight | Qt::AlignVCenter, v, 16 * s, Duo::Text);
        const QRectF bar(r.left() + 210 * s, r.center().y() - 4 * s, r.width() - 300 * s, 8 * s);
        Rounded(p, bar, 4 * s, Duo::Card2);
        const int base = facts ? ty.base[k] : 0;
        if (base > 0) Rounded(p, QRectF(bar.left(), bar.top(), bar.width() * std::min(1.0, base / 200.0), bar.height()), 4 * s, Duo::Green);
        Write(p, QRectF(r.right() - 80 * s, r.top(), 80 * s, r.height()), Qt::AlignRight | Qt::AlignVCenter, QString("base %1").arg(base), 12 * s, Duo::Dim);
    }
    Write(p, QRectF(area.left(), area.top() + 6 * rowH, area.width(), rowH), Qt::AlignLeft | Qt::AlignVCenter,
          QString::fromUtf8("%1 nature · IVs 31 in every stat").arg(Natures[mon.nature % 25]), 13 * s, Duo::Dim);
}

void CaughtScreen::paintMoves(QPainter& p, const QRectF& area, qreal s)
{
    // the four moves as the summary card's: a button in the move's type colour, its type, name, PP
    const qreal gap = 8 * s, rowH = std::min<qreal>(58 * s, (area.height() - 3 * gap) / 4);
    for (int i = 0; i < 4; i++)
    {
        const QRectF r(area.left(), area.top() + i * (rowH + gap), area.width(), rowH);
        const int mv = mon.moves[i];
        if (!mv) { Rounded(p, r, 10 * s, Duo::Card); Write(p, r, Qt::AlignCenter, QString::fromUtf8("—"), 16 * s, Duo::Dim); continue; }
        GameData::MoveInfo info;
        const bool known = GameData::Move(mv, info);
        GameButton(p, r.toRect(), TypeColour(info.type), 10 * s);
        qreal x = r.left() + 14 * s;
        if (HasTypeSymbol(info.type)) { TypeBadge(p, QPointF(x + 14 * s, r.center().y()), 14 * s, info.type); x += 40 * s; }
        Write(p, QRectF(x, r.top(), r.width() * 0.5, r.height()), Qt::AlignLeft | Qt::AlignVCenter, known ? info.name : QString("?"), 17 * s, Duo::Text);
        const int maxPP = info.pp * (5 + mon.ppUps[i]) / 5;
        Write(p, QRectF(r.right() - 130 * s, r.top(), 116 * s, r.height()), Qt::AlignRight | Qt::AlignVCenter, QString("PP %1/%2").arg(mon.pp[i]).arg(maxPP), 15 * s, Duo::Text);
        const QString cat = info.category == "physical" ? "Physical" : info.category == "special" ? "Special" : "Status";
        Write(p, QRectF(r.right() - 230 * s, r.top(), 90 * s, r.height()), Qt::AlignRight | Qt::AlignVCenter, cat, 12 * s, Duo::Dim);
    }
}

void CaughtScreen::paintAffixes(QPainter& p, const QRectF& area, qreal s, bool phone)
{
    const int n = mon.affixCount();
    if (!n)
    {
        Write(p, area, Qt::AlignCenter, QString::fromUtf8("A plain Pokémon: no rarity, no affixes."), 16 * s, Duo::Dim);
        return;
    }
    qreal y = area.top();
    if (!phone)
    {
        Write(p, QRectF(area.left(), y, area.width(), 20 * s), Qt::AlignLeft | Qt::AlignVCenter,
              QString("%1: %2 affix%3. Click one for what it does in battle.").arg(AffixScreens::TierName(mon.rarity)).arg(n).arg(n == 1 ? "" : "es"),
              14 * s, Duo::Dim);
        y += 30 * s;
    }
    // one row per affix (prefixes first): its name, kind and weight; the open one with its words
    const qreal gap = (phone ? 8 : 10) * s, textPx = 15 * s;
    const qreal w = area.width();
    std::vector<qreal> textH(n, 0);
    if (openAffix >= 0 && openAffix < n)
    {
        const AffixScreens::Affix a = AffixScreens::affixOf(mon.affix(openAffix)).value_or(AffixScreens::Affix{});
        textH[openAffix] = WrappedHeight(p, a.text, w - 32 * s, textPx) + 8 * s;
    }
    const qreal room = area.bottom() - y - gap * (n - 1) - textH[std::clamp(openAffix, 0, n - 1)] * (openAffix >= 0 ? 1 : 0);
    const qreal rowH = std::clamp<qreal>(room / n, 30 * s, 52 * s);
    for (int i = 0; i < n; i++)
    {
        const bool prefix = i < int(mon.prefixes.size());
        const AffixScreens::Affix a = AffixScreens::affixOf(mon.affix(i)).value_or(AffixScreens::Affix{mon.affix(i), prefix});
        const bool open = i == openAffix;
        const QRectF r(area.left(), y, w, rowH + (open ? textH[i] : 0));
        const QColor col = prefix ? Duo::Blue : Duo::Pink;
        if (open) Rounded(p, r, 12 * s, Duo::Card, col, 2 * s);
        else Rounded(p, r, 12 * s, Duo::Card, Duo::Line, std::max<qreal>(1, s));
        const QRectF head(r.left() + 16 * s, r.top(), w - 32 * s, rowH);
        const QString kind = QString(prefix ? "prefix" : "suffix") + (a.weight.isEmpty() ? QString() : QString::fromUtf8(" · ") + a.weight) + (open ? "" : QString::fromUtf8(" ›"));
        Write(p, head, Qt::AlignRight | Qt::AlignVCenter, kind, 12 * s, Duo::Dim);
        Write(p, QRectF(head.left(), head.top(), head.width() - WriteWidth(p, kind, 12 * s) - 12 * s, head.height()), Qt::AlignLeft | Qt::AlignVCenter,
              affixName(a.id), 17 * s, col);
        if (open)
            Write(p, QRectF(r.left() + 16 * s, r.top() + rowH - 6 * s, w - 32 * s, textH[i]), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, a.text, textPx, Duo::Text);
        if (focused(Hit::Affix, i)) DuoHighlight(p, r.adjusted(-4 * s, -4 * s, 4 * s, 4 * s), 16 * s, 3 * s);
        hits.push_back({r, Hit::Affix, i});
        y += r.height() + gap;
    }
}

// ---------------------------------------------------------------- 3. Nickname

void CaughtScreen::paintName(QPainter& p, const QRectF& card, qreal s, bool phone, bool keys, TextUI& text)
{
    auto R = [&](qreal x, qreal y, qreal w, qreal h) { return At(card, s, x, y, w, h); };
    const qint64 ms = clock.isValid() ? clock.elapsed() : 0;
    const QString species = speciesName(mon.species);
    bool typed = false;
    const QString shown = nameShown(typed);
    // the box: the name, selected while it is the species' own (typing replaces it), the caret
    auto box = [&](const QRectF& r, qreal px) {
        Rounded(p, r, 12 * s, Duo::Card, Duo::Blue, 2 * s);
        const QRectF tr = r.adjusted(16 * s, 0, -16 * s, 0);
        const qreal w = WriteWidth(p, shown, px);
        if (!typed)
        {
            QColor sel = Duo::Blue;
            sel.setAlpha(90);
            Rounded(p, QRectF(tr.left() - 2 * s, r.center().y() - px * 0.62, w + 4 * s, px * 1.24), 3 * s, sel);
        }
        Write(p, tr, Qt::AlignLeft | Qt::AlignVCenter, shown, px, Duo::Text);
        if (typed || (ms / 500) % 2 == 0)
            p.fillRect(QRectF(tr.left() + w + 2 * s, r.center().y() - px * 0.55, std::max<qreal>(2, 2 * s), px * 1.1), Duo::Text);
        const QString count = QString("%1 / %2").arg(typed ? shown.size() : 0).arg(nameMax);
        Write(p, tr, Qt::AlignRight | Qt::AlignVCenter, count, 13 * s, Duo::Dim);
        hits.push_back({r, Hit::NameBox, 0});
        fieldRect = r;
    };
    const QString keepLabel = phone ? QString("Keep name") : QString("Keep \"%1\"").arg(species);
    if (phone)
    {
        // left: the sprite, the box and our keys ten across; right: the question, Done, Keep name
        const qreal colR = 150, left = 14, right = PhoneW - 14 - colR - 12;
        paintSprite(p, R(left, 12, 48, 48), s, ms);
        box(R(left + 58, 12, right - left - 58, 48), 22 * s);
        const QRectF kb = R(left - 4, 66, right - left + 8, PhoneH - 66 - 8);
        text.paintNameKeys(p, kb, keys ? TextUI::NameKeys::Compact : TextUI::NameKeys::Hidden);
        if (phase == Starting) Spinner(p, kb.center(), 10 * s);
        const qreal cx = PhoneW - 14 - colR;
        Write(p, R(cx, 10, colR, 60), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, QString("Nickname your %1?").arg(species), 17 * s, Duo::Text);
        button(p, R(cx, PhoneH - 14 - 52 - 8 - 56, colR, 56), s, "Done", true, Hit::Done);
        button(p, R(cx, PhoneH - 14 - 52, colR, 52), s, keepLabel, false, Hit::Keep);
        return;
    }
    paintSprite(p, R(32, 30, 72, 72), s, ms);
    Write(p, R(120, 34, NameW - 152, 32), Qt::AlignLeft | Qt::AlignVCenter, QString("Nickname your %1?").arg(species), 24 * s, Duo::Text);
    Write(p, R(120, 70, NameW - 152, 22), Qt::AlignLeft | Qt::AlignVCenter,
          QString("Up to %1 letters. Leave it as it is to keep \"%2\".").arg(nameMax).arg(species), 14 * s, Duo::Dim);
    Write(p, R(32, 118, 200, 18), Qt::AlignLeft | Qt::AlignVCenter, "Name", 13 * s, Duo::Dim);
    box(R(32, 140, NameW - 64, 56), 22 * s);
    Write(p, R(32, 202, NameW - 64, 18), Qt::AlignLeft | Qt::AlignVCenter, "The name starts selected: type and it's replaced.", 13 * s, Duo::Dim);
    const qreal kw = 44 + WriteWidth(p, keepLabel, 16 * s) / s;
    button(p, R(32, 236, NameW - 64 - kw - 12, 48), s, "Done", true, Hit::Done);
    button(p, R(NameW - 32 - kw, 236, kw, 48), s, keepLabel, false, Hit::Keep);
    const QString hint = keys ? QString::fromUtf8("A = type · B = delete · L = shift · START = Done")
                              : QString("Enter = Done · Esc = keep the name. With a controller, our keys show below the box.");
    Write(p, R(32, 294, NameW - 64, 18), Qt::AlignLeft | Qt::AlignVCenter, hint, 13 * s, Duo::Dim);
    text.paintNameKeys(p, R(24, NameH - 6, NameW - 48, NameKeysH - 14), keys ? TextUI::NameKeys::Full : TextUI::NameKeys::Hidden);
}
