/*
    Duotone: the dressing room's interface (GPL-3.0, same as melonDS): DressingInterface.h.
*/
#include "DressingInterface.h"

#include <algorithm>
#include <cmath>

#include <QPainterPath>

#include "PanelStyle.h"

using namespace MenuStyle;

namespace DressingInterface
{
const char* const TabNames[TabCount] = {"Head", "Face", "Ears", "Body", "Waist", "Hands"};

namespace
{
// ---- the design's numbers, in its own pixels (1080 high) ----------------------------------------
struct Design
{
    qreal width, panelW, panelX, edge, pad, gap, tabH, stripH, tilt, tilted, turn, hide, undo, text;
};
const Design Desk{1920, 656, 32, 32, 26, 18, 128, 128, 150, 150, 210, 176, 130, 32};
const Design Phone{2400, 848, 0, 0, 32, 20, 136, 136, 176, 168, 236, 200, 146, 38};
const qreal TextBig = 48, ButtonGap = 16, ActionH = 114, ActionBottom = 24, HeadH = 112, HeadTop = 32, Radius = 22;
const qreal FeetAt = 0.65;           // the Pokemon's feet, of the window's height
const qreal TileGap = 14, TabGap = 10, TileText = 44, BarW = 8;

enum class Icon { Back, TiltLeft, TiltRight, Turn, Eye, EyeShut, Undo };

QPainterPath PathOf(Icon icon)   // in a box of 24 x 24
{
    QPainterPath p;
    auto line = [&](std::initializer_list<QPointF> points) {
        bool first = true;
        for (const QPointF& at : points) { if (first) p.moveTo(at); else p.lineTo(at); first = false; }
    };
    switch (icon)
    {
    case Icon::Back: line({{15, 4}, {7, 12}, {15, 20}}); break;
    case Icon::TiltLeft:
    case Icon::TiltRight:
        line({{5, 5}, {5, 10}, {10, 10}});
        p.arcMoveTo(QRectF(4, 5, 16, 16), 155);
        p.arcTo(QRectF(4, 5, 16, 16), 155, -320);
        if (icon == Icon::TiltRight) p = QTransform(-1, 0, 0, 1, 24, 0).map(p);
        break;
    case Icon::Turn:
        p.arcMoveTo(QRectF(3, 5.5, 18, 9), -56);
        p.arcTo(QRectF(3, 5.5, 18, 9), -56, 326);
        p.lineTo(14, 14.5);
        line({{10.8, 10.8}, {14.5, 14.5}, {10.8, 18.2}});
        break;
    case Icon::Eye:
    case Icon::EyeShut:
        p.moveTo(2.5, 12);
        p.cubicTo(6, 6.5, 18, 6.5, 21.5, 12);
        p.cubicTo(18, 17.5, 6, 17.5, 2.5, 12);
        p.addEllipse(QPointF(12, 12), 2.8, 2.8);
        if (icon == Icon::EyeShut) line({{4, 20}, {20, 4}});
        break;
    case Icon::Undo:
        line({{8, 5}, {4, 9}, {8, 13}});
        p.moveTo(4, 9);
        p.lineTo(14, 9);
        p.arcTo(QRectF(8.5, 9, 11, 11), 90, -180);
        p.lineTo(9, 20);
        break;
    }
    return p;
}

// ---- drawing ------------------------------------------------------------------------------------
struct Pen
{
    QPainter& p;
    const Canvas& c;
    const Theme& t;
    const Layout& l;
    qreal text;

    void words(const QRectF& r, int flags, const QString& s, const QColor& colour, qreal px) const
    {
        QFont f = p.font();
        PanelStyle::SetGameFont(f, std::max(8, int(px * l.s + 0.5)));
        p.setFont(f);
        // (a long name a little smaller before it is cut)
        if (!(flags & Qt::TextWordWrap))
            for (int smaller = f.pixelSize(); p.fontMetrics().horizontalAdvance(s) > r.width() && smaller > px * l.s * 0.75; smaller--)
            {
                PanelStyle::SetGameFont(f, smaller);
                p.setFont(f);
            }
        Text(p, r, flags, (flags & Qt::TextWordWrap) ? s : p.fontMetrics().elidedText(s, Qt::ElideRight, int(r.width() + 1)), colour);
    }
    void icon(Icon which, const QPointF& middle, qreal size, const QColor& colour) const
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(middle - QPointF(size, size) / 2);
        p.scale(size / 24, size / 24);
        p.setPen(QPen(colour, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(PathOf(which));
        p.restore();
    }
    void tile(const QRectF& r, bool open, bool on) const { Tile(p, c, r, Radius * l.s, t, open, on); }
    // a picture of the game's in the middle of `r`, as big as whole pixels allow, `most` times at most
    void picture(const QRectF& r, const QImage& image, int most, qreal opacity = 1) const
    {
        if (image.isNull()) return;
        const qreal d = PanelStyle::DeviceScale(p);
        const qreal fits = std::min(r.width() / image.width(), r.height() / image.height());
        const qreal k = std::max(1.0, std::floor(std::min<qreal>(fits, most * l.s) * d)) / d;
        const QSizeF size(image.width() * k, image.height() * k);
        const QPointF at((std::round((r.center().x() - size.width() / 2) * d)) / d, std::round((r.center().y() - size.height() / 2) * d) / d);
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.setOpacity(p.opacity() * opacity);
        p.drawImage(QRectF(at, size), image);
        p.restore();
    }
    void action(const QRectF& r, Icon which, const QString& label, bool open) const
    {
        tile(r, open, false);
        lettered(r, which, label, open ? t.text : t.textDim);
    }
    void lettered(const QRectF& r, Icon which, const QString& label, const QColor& ink) const
    {
        icon(which, QPointF(r.center().x(), r.top() + 40 * l.s), 46 * l.s, ink);
        words(QRectF(r.left(), r.bottom() - 50 * l.s, r.width(), 42 * l.s), Qt::AlignCenter, label, ink, text);
    }
};

void PaintHead(const Pen& w, const Shown& s)
{
    const Layout& l = w.l;
    w.tile(l.back, true, false);
    w.icon(Icon::Back, l.back.center(), 52 * l.s, w.t.text);
    w.tile(l.name, true, false);
    const QRectF in = l.name.adjusted(30 * l.s, 12 * l.s, -20 * l.s, -12 * l.s);
    w.words(QRectF(in.topLeft(), QSizeF(in.width(), in.height() * 0.55)), Qt::AlignLeft | Qt::AlignVCenter, s.name, w.t.text, TextBig);
    w.words(QRectF(in.left(), in.top() + in.height() * 0.58, in.width(), in.height() * 0.42), Qt::AlignLeft | Qt::AlignVCenter,
            s.form.isEmpty() ? s.side : s.form, w.t.textDim, w.text);
    if (s.everyday)
    {
        w.tile(l.everyday, true, false);
        w.words(l.everyday.adjusted(12 * l.s, 0, -12 * l.s, 0), Qt::AlignCenter | Qt::TextWordWrap, "Everyday look", w.t.text, w.text);
    }
}

void PaintActions(const Pen& w, const Shown& s)
{
    const Layout& l = w.l;
    // (one tile for the three: the two buttons, and between them how far it leans)
    const QRectF tilts = l.tiltLeft.united(l.tiltRight);
    w.tile(tilts, s.canChange, false);
    const QRectF well = l.tilted.adjusted(0, 5 * l.s, 0, -5 * l.s);
    w.p.fillRect(well, w.t.surface);
    w.p.setPen(QPen(w.t.edge, 3 * l.s));
    w.p.drawLine(well.topLeft(), well.bottomLeft());
    w.p.drawLine(well.topRight(), well.bottomRight());
    const QColor ink = s.canChange ? w.t.text : w.t.textDim;
    w.lettered(l.tiltLeft, Icon::TiltLeft, "Tilt left", ink);
    w.lettered(l.tiltRight, Icon::TiltRight, "Tilt right", ink);
    const QString lean = s.tilt == 0 ? "Straight" : QString::fromUtf8("%1° %2").arg(std::abs(s.tilt)).arg(s.tilt < 0 ? "left" : "right");
    w.words(l.tilted, Qt::AlignCenter, s.canChange ? lean : QString("-"), ink, w.text);
    // (the one the room is about: the player's colour, as a page's main button)
    w.tile(l.turn, true, false);
    QPainterPath face;
    face.addRoundedRect(l.turn.adjusted(2 * l.s, 2 * l.s, -2 * l.s, -2 * l.s), Radius * l.s, Radius * l.s);
    w.p.setPen(QPen(w.t.you, 4 * l.s));
    w.p.setBrush(SelectionFill(l.turn, w.t));
    w.p.drawPath(face);
    w.lettered(l.turn, Icon::Turn, "Turn round", w.t.text);
    w.action(l.hide, s.hidden ? Icon::EyeShut : Icon::Eye, s.hidden ? "Show here" : "Hide here", s.canHide);
    w.action(l.undo, Icon::Undo, "Undo", s.canUndo);
}

void PaintTabs(const Pen& w, const Shown& s)
{
    const Layout& l = w.l;
    for (int i = 0; i < TabCount; i++)
    {
        const QRectF& r = l.tabs[size_t(i)];
        w.tile(r, true, i == s.tab);
        w.picture(QRectF(r.left() + 8 * l.s, r.top() + 12 * l.s, r.width() - 16 * l.s, 60 * l.s), s.tabPictures[size_t(i)], 3);
        w.words(QRectF(r.left(), r.bottom() - 52 * l.s, r.width(), 42 * l.s), Qt::AlignCenter, TabNames[i], w.t.text, w.text);
        if (!s.tabOn[size_t(i)]) continue;
        w.p.setPen(QPen(w.t.edge, 3 * l.s));
        w.p.setBrush(w.t.you);
        w.p.drawEllipse(r.topRight() + QPointF(-8, 8) * l.s, 12 * l.s, 12 * l.s);
    }
}

void PaintShelf(const Pen& w, const Shown& s, const MenuScroll& scroll)
{
    const Layout& l = w.l;
    if (s.shelf.empty())
    {
        w.words(l.shelf.adjusted(40 * l.s, 0, -40 * l.s, 0), Qt::AlignCenter | Qt::TextWordWrap, s.nothing, w.t.textDim, w.text);
        return;
    }
    w.p.save();
    // (a selected tile's rim and an "On" corner stand out a little)
    w.p.setClipRect(l.shelf.adjusted(-10 * l.s, -6 * l.s, 10 * l.s, 6 * l.s));
    const int first = scroll.top() * Layout::Columns;
    const int last = std::min(int(s.shelf.size()), first + scroll.drawCount() * Layout::Columns);
    for (int i = first; i < last; i++)
    {
        const Item& item = s.shelf[size_t(i)];
        const QRectF r = l.tile(i - first, scroll.offsetPx());
        w.tile(r, item.open || item.on, item.on);
        const bool faint = !item.open && !item.on;
        w.picture(r.adjusted(10 * l.s, 16 * l.s, -10 * l.s, -(TileText + 14) * l.s), item.picture, 4, faint ? 0.42 : 1);
        w.words(QRectF(r.left(), r.bottom() - (TileText + 8) * l.s, r.width(), TileText * l.s), Qt::AlignCenter, item.line,
                item.on ? w.t.text : w.t.textDim, w.text);
        if (!item.on) continue;
        QPainterPath corner;
        const QRectF b(r.topLeft() - QPointF(3, 3) * l.s, QSizeF(w.text * 1.8, w.text * 1.35) * l.s);
        corner.addRoundedRect(b, 14 * l.s, 14 * l.s);
        w.p.setPen(Qt::NoPen);
        w.p.setBrush(w.t.you);
        w.p.drawPath(corner);
        w.words(b, Qt::AlignCenter, "On", w.t.edge, w.text);
    }
    w.p.restore();
    const int rows = (int(s.shelf.size()) + Layout::Columns - 1) / Layout::Columns;
    if (rows <= Layout::Rows) return;
    const QRectF bar(l.shelf.right() + 8 * l.s, l.shelf.top(), BarW * l.s, l.shelf.height());
    const qreal part = qreal(Layout::Rows) / rows, at = (scroll.top() + scroll.offsetPx() / l.row) / rows;
    w.p.setPen(Qt::NoPen);
    w.p.setBrush(w.t.surfaceRaised);
    w.p.drawRoundedRect(bar, bar.width() / 2, bar.width() / 2);
    w.p.setBrush(w.t.you);
    w.p.drawRoundedRect(QRectF(bar.left(), bar.top() + bar.height() * at, bar.width(), bar.height() * part), bar.width() / 2, bar.width() / 2);
}

void PaintStrip(const Pen& w, const Shown& s)
{
    const Layout& l = w.l;
    w.p.setPen(Qt::NoPen);
    w.p.setBrush(w.t.surfaceBand);
    w.p.drawRoundedRect(l.strip, 26 * l.s, 26 * l.s);
    // (beside two buttons the words need the picture's place: the shelf and the outline show which it is)
    const bool alone = s.chosen.isNull() || !s.other.isEmpty();
    if (!alone) w.picture(l.picture, s.chosen, 4);
    QRectF r = l.words;
    if (alone) r.setLeft(l.strip.left() + 28 * l.s);
    r.setRight((s.other.isEmpty() ? s.takeOff ? l.takeOff.left() : l.strip.right() : l.other.left()) - 14 * l.s);
    if (s.title.isEmpty()) w.words(r, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, s.line, w.t.text, w.text);
    else
    {
        w.words(QRectF(r.left(), r.top(), r.width(), r.height() * 0.5), Qt::AlignLeft | Qt::AlignVCenter, s.title, w.t.text, TextBig * 0.84);
        w.words(QRectF(r.left(), r.top() + r.height() * 0.5, r.width(), r.height() * 0.42), Qt::AlignLeft | Qt::AlignVCenter, s.line, w.t.textDim, w.text * 0.94);
    }
    const auto button = [&](const QRectF& at, const QString& label, bool open) {
        w.tile(at, open, false);
        w.words(at.adjusted(8 * l.s, 0, -8 * l.s, 0), Qt::AlignCenter | Qt::TextWordWrap, label, open ? w.t.text : w.t.textDim, w.text);
    };
    if (!s.other.isEmpty()) button(l.other, s.other, s.canOther);
    if (s.takeOff) button(l.takeOff, "Take off", true);
}
}  // namespace

const char* Name(Control c)
{
    static const char* const names[] = {"none", "back", "form", "everyday", "figure", "tilt_left", "tilt_right", "turn", "hide", "undo", "tab", "prop", "other", "take_off"};
    return names[int(c)];
}

QRectF Layout::tile(int n, qreal moved) const
{
    const qreal gap = TileGap * s, w = (shelf.width() - gap * (Columns - 1)) / Columns;
    return QRectF(shelf.left() + (n % Columns) * (w + gap), shelf.top() + (n / Columns) * row - moved, w, row - gap);
}

Layout MakeLayout(const Canvas& c, bool everyday)
{
    Layout l;
    const Design& d = c.phone ? Phone : Desk;
    l.phone = c.phone;
    l.window = c.screen;
    // (a phone's safe part is inside its cutout and corners; a PC's window has none)
    const QRectF safe = c.phone ? c.safe : c.screen;
    const qreal needed = c.phone ? d.width - 200 : d.width;   // (the design's phone has 140 + 60 outside the safe part)
    l.s = std::min(c.screen.height() / 1080, safe.width() / needed);
    const qreal s = l.s, top = std::max(safe.top(), c.screen.top() + 28 * s), bottom = std::min(safe.bottom(), c.screen.bottom() - 28 * s);

    l.panel = QRectF(safe.right() - (d.panelW + d.panelX) * s, top, d.panelW * s, bottom - top);
    const QRectF in = l.panel.adjusted(d.pad * s, d.pad * s, -d.pad * s, -d.pad * s);
    l.title = QRectF(in.left(), in.top(), in.width(), 52 * s);
    const qreal tabW = (in.width() - TabGap * s * (TabCount - 1)) / TabCount, tabTop = l.title.bottom() + d.gap * s;
    for (int i = 0; i < TabCount; i++) l.tabs[size_t(i)] = QRectF(in.left() + i * (tabW + TabGap * s), tabTop, tabW, d.tabH * s);
    l.strip = QRectF(in.left(), in.bottom() - d.stripH * s, in.width(), d.stripH * s);
    l.shelf = QRectF(in.left(), tabTop + (d.tabH + d.gap) * s, in.width(), 0);
    l.shelf.setBottom(l.strip.top() - d.gap * s);
    l.row = (l.shelf.height() + TileGap * s) / Layout::Rows;
    const qreal m = 14 * s, off = d.text * 4.4 * s;
    l.picture = QRectF(l.strip.left() + 20 * s, l.strip.top() + m, 96 * s, l.strip.height() - 2 * m);
    l.words = QRectF(l.picture.right() + 16 * s, l.strip.top() + m, 0, l.strip.height() - 2 * m);
    l.takeOff = QRectF(l.strip.right() - m - off, l.strip.top() + m, off, l.strip.height() - 2 * m);
    l.other = l.takeOff.translated(-off - 10 * s, 0);

    l.stage = QRectF(QPointF(safe.left() + (c.phone ? 0 : d.edge * s), c.screen.top()), QPointF(l.panel.left(), c.screen.bottom()));
    l.feet = QPointF(l.stage.center().x(), c.screen.top() + c.screen.height() * FeetAt);
    l.zoom = s * 1080 / c.screen.height();
    const qreal headTop = std::max(safe.top(), c.screen.top() + HeadTop * s);
    l.back = QRectF(l.stage.left(), headTop, HeadH * s, HeadH * s);
    l.name = QRectF(l.back.right() + ButtonGap * s, headTop, d.text * 10.6 * s, HeadH * s);
    if (everyday) l.everyday = QRectF(l.name.right() + ButtonGap * s, headTop, d.text * 5.6 * s, HeadH * s);

    const qreal total = (d.tilt * 2 + d.tilted + d.turn + d.hide + d.undo + 3 * ButtonGap) * s;
    const qreal y = std::min(safe.bottom(), c.screen.bottom() - ActionBottom * s) - ActionH * s;
    qreal x = l.stage.center().x() - total / 2;
    const auto next = [&](qreal w, qreal gap) { const QRectF r(x, y, w * s, ActionH * s); x += (w + gap) * s; return r; };
    l.tiltLeft = next(d.tilt, 0);
    l.tilted = next(d.tilted, 0);
    l.tiltRight = next(d.tilt, ButtonGap);
    l.turn = next(d.turn, ButtonGap);
    l.hide = next(d.hide, ButtonGap);
    l.undo = next(d.undo, 0);
    return l;
}

std::vector<std::pair<Target, QRectF>> Targets(const Layout& l, const Shown& s, const MenuScroll& scroll)
{
    std::vector<std::pair<Target, QRectF>> out;
    const auto add = [&](Control is, const QRectF& r, int n = 0) { out.push_back({Target{is, n}, r}); };
    add(Control::Back, l.back);
    if (!s.form.isEmpty()) add(Control::Form, l.name);
    if (s.everyday) add(Control::Everyday, l.everyday);
    add(Control::TiltLeft, l.tiltLeft);
    add(Control::TiltRight, l.tiltRight);
    add(Control::Turn, l.turn);
    add(Control::Hide, l.hide);
    add(Control::Undo, l.undo);
    for (int i = 0; i < TabCount; i++) add(Control::Tab, l.tabs[size_t(i)], i);
    const int first = scroll.top() * Layout::Columns;
    for (int i = first; i < std::min(int(s.shelf.size()), first + scroll.drawCount() * Layout::Columns); i++)
        if (const QRectF r = l.tile(i - first, scroll.offsetPx()) & l.shelf; r.height() > 0) add(Control::Prop, r, i);
    if (!s.other.isEmpty()) add(Control::Other, l.other);
    if (s.takeOff) add(Control::TakeOff, l.takeOff);
    // (last: whatever lies over the Pokemon is met first)
    add(Control::Figure, QRectF(l.feet.x() - 150 * l.s, l.feet.y() - 420 * l.s, 300 * l.s, 420 * l.s));
    return out;
}

void Paint(QPainter& p, const Canvas& c, const Theme& t, const Layout& l, const Shown& s, const MenuScroll& scroll, const std::optional<Target>& focus)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const Pen w{p, c, t, l, (l.phone ? Phone : Desk).text};
    PaintHead(w, s);
    PaintActions(w, s);
    Panel(p, c, l.panel, t);
    w.words(l.title, Qt::AlignLeft | Qt::AlignVCenter, "Dressing room", t.accent(AccentPokemon), TextBig);
    w.words(l.title, Qt::AlignRight | Qt::AlignVCenter, s.count, t.textDim, w.text);
    PaintTabs(w, s);
    PaintShelf(w, s, scroll);
    PaintStrip(w, s);
    if (focus)
        for (const auto& [target, r] : Targets(l, s, scroll))
            if (target == *focus) Focus(p, c, r, Radius * l.s, t);
    p.restore();
}

void PaintGlass(QPainter& p, const Theme& t, const QPolygonF& glass)
{
    if (glass.size() != 4) return;
    const auto cool = [&](qreal much) { QColor c = t.selectionRim; c.setAlphaF(float(much)); return c; };
    const qreal wide = glass[1].x() - glass[0].x();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(cool(0.11));
    p.drawPolygon(glass);
    // (from corner to corner, so the streaks lean the other way)
    QLinearGradient streaks(glass[0], glass[2]);
    for (const auto& [at, much] : {std::pair(0.16, 0.0), std::pair(0.23, 0.17), std::pair(0.32, 0.17), std::pair(0.39, 0.0),
                                   std::pair(0.44, 0.0), std::pair(0.47, 0.1), std::pair(0.5, 0.1), std::pair(0.53, 0.0)})
        streaks.setColorAt(at, cool(much));
    p.setBrush(streaks);
    p.drawPolygon(glass);
    QPainterPath pane;
    pane.addPolygon(glass);
    pane.closeSubpath();
    p.setClipPath(pane, Qt::IntersectClip);
    p.setBrush(Qt::NoBrush);
    for (const auto& [share, much] : {std::pair(0.06, 0.1), std::pair(0.045, 0.12), std::pair(0.03, 0.18), std::pair(0.015, 0.4)})
    {
        QColor dark = t.edge;
        dark.setAlphaF(float(much));
        p.setPen(QPen(dark, 2 * share * wide));   // (half of it is outside the glass)
        p.drawPolygon(glass);
    }
    p.restore();
}
}
