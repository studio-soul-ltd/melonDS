#include "UiPage.h"

#include <algorithm>
#include <cmath>

#include "MovingParts.h"
#include "PanelStyle.h"
#include "TextAudit.h"

// ---- targets -------------------------------------------------------------------------------------

namespace
{
// How far `p` is outside `r`, sideways and up or down
QPointF Outside(const QRectF& r, QPointF p)
{
    return {std::max({0.0, r.left() - p.x(), p.x() - r.right()}), std::max({0.0, r.top() - p.y(), p.y() - r.bottom()})};
}
}

QString UiTargets::at(QPointF finger) const
{
    const Target* best = nullptr;
    qreal nearest = 0;
    for (const Target& t : all)
    {
        const QPointF off = Outside(t.drawn, finger);
        if (off.x() > std::max(0.0, (least - t.drawn.width()) / 2) || off.y() > std::max(0.0, (least - t.drawn.height()) / 2)) continue;
        const qreal far = std::hypot(off.x(), off.y());
        // of two it is in, the later: it lies on top. So does a small one over what it lies in (a button of a list)
        if (!best || far <= nearest || best->drawn.contains(t.drawn)) { best = &t; nearest = far; }
    }
    return best ? best->name : QString();
}

void UiTargets::press(QPointF at)
{
    touched = true;
    down = under = this->at(at);
}

void UiTargets::drag(QPointF at)
{
    if (!touched) return;
    const QString now = this->at(at);
    under = slides || now == down ? now : QString();
}

QString UiTargets::lift(QPointF at)
{
    drag(at);
    const QString tapped = under;
    lost();
    return tapped;
}

QRectF UiTargets::rect(const QString& name) const
{
    for (const Target& t : all)
        if (t.name == name) return t.drawn;
    return QRectF();
}

QStringList UiTargets::crowded() const
{
    QStringList names;
    const qreal hair = 0.01;
    for (const Target& t : all)
    {
        // the room it is felt in reaches halfway to each neighbour beside or over it
        QRectF felt = t.drawn;
        const qreal x = std::max(0.0, (least - felt.width()) / 2), y = std::max(0.0, (least - felt.height()) / 2);
        felt.adjust(-x, -y, x, y);
        for (const Target& o : all)
        {
            if (&o == &t || o.drawn.contains(t.drawn) || t.drawn.contains(o.drawn)) continue;   // (one lying on another is meant)
            const QRectF both = o.drawn & t.drawn;
            if (both.width() > hair && both.height() > hair) { felt = QRectF(); break; }
            const bool beside = (o.drawn.top() < t.drawn.bottom()) && (o.drawn.bottom() > t.drawn.top()),
                       over = (o.drawn.left() < t.drawn.right()) && (o.drawn.right() > t.drawn.left());
            if (beside && o.drawn.left() >= t.drawn.right()) felt.setRight(std::min(felt.right(), (o.drawn.left() + t.drawn.right()) / 2));
            if (beside && o.drawn.right() <= t.drawn.left()) felt.setLeft(std::max(felt.left(), (o.drawn.right() + t.drawn.left()) / 2));
            if (over && o.drawn.top() >= t.drawn.bottom()) felt.setBottom(std::min(felt.bottom(), (o.drawn.top() + t.drawn.bottom()) / 2));
            if (over && o.drawn.bottom() <= t.drawn.top()) felt.setTop(std::max(felt.top(), (o.drawn.bottom() + t.drawn.top()) / 2));
        }
        if (felt.width() < least - hair || felt.height() < least - hair) names << t.name;
    }
    return names;
}

// ---- the page ------------------------------------------------------------------------------------

UiPage::UiPage(QPainter& p, const UiRoom& room, const RomArt& art, bool rosa, UiTargets* targets, bool tapped)
    : p(p), room(room), art(art), rosa(rosa), tapped(tapped), targets(targets ? *targets : own), canvas(room.at, PanelStyle::DeviceScale(p), room.low)
{
    this->targets.all.clear();
    this->targets.least = finger() * unit();
}

UiPage::~UiPage()
{
    if (!TextAudit::Listening()) return;
    if (tapped && targets.all.empty()) TextAudit::NoTargets();
    const QStringList crowded = targets.crowded();
    for (const UiTargets::Target& t : targets.all) TextAudit::Target(p, t.name, t.drawn, crowded.contains(t.name));
}

QPoint UiPage::move(UiPlace place) const
{
    const int wider = canvas.size().width() - PixelCanvas::Wide, higher = canvas.size().height() - PixelCanvas::High;
    return QPoint(place.across == UiPlace::Left ? 0 : place.across == UiPlace::Right ? wider : wider / 2,
                  place.down == UiPlace::Top ? 0 : place.down == UiPlace::Foot ? higher : std::max(0, higher) / 2);
}

int UiPage::high() const { return std::min(canvas.size().height(), PixelCanvas::High); }

int UiPage::finger() const { return (UiTargets::Least * high() + PixelCanvas::High - 1) / PixelCanvas::High; }

qreal UiPage::unit() const { return canvas.toWindow(QRect(0, 0, PixelCanvas::Wide, 1)).width() / PixelCanvas::Wide; }

QRect UiPage::all() const { return QRect(-move(Middle), canvas.size()); }

QRect UiPage::seen(const QRectF& window, int dot) const
{
    const QPointF origin = toWindow(QRect(0, 0, 1, 1)).topLeft();
    const QRectF grid = QRectF((window.topLeft() - origin) / unit(), window.size() / unit()).united(all());
    const QPoint first(int(std::floor(grid.left() / dot)), int(std::floor(grid.top() / dot)));
    return QRect(first, QSize(int(std::ceil(grid.right() / dot)) - first.x(), int(std::ceil(grid.bottom() / dot)) - first.y()));
}

// (further than any window goes: on a phone the room is only its clear area, and the page stands in the middle of more)
void UiPage::back(QRgb colour) { p.fillRect(room.at.adjusted(-room.at.width(), -room.at.height(), room.at.width(), room.at.height()), QColor::fromRgba(colour)); }

void UiPage::band(int y, int high, QRgb colour, UiPlace place, QPointF shift)
{
    const QRectF at = toWindow(QRect(0, y, PixelCanvas::Wide, high), place).translated(0, shift.y() * unit());
    p.fillRect(QRectF(room.at.x() - room.at.width(), at.y(), 3 * room.at.width(), at.height()), QColor::fromRgba(colour));
}

QRectF UiPage::toWindow(const QRect& r, UiPlace place) const { return canvas.toWindow(r.translated(move(place))); }

void UiPage::piece(const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw, UiPlace place, QPointF shift)
{
    const QPoint by = move(place);
    PictureKey whole = key;
    whole << rosa << quintptr(&art) << by.x() << by.y() << high();   // (a drawing may ask the page how high it is)
    canvas.paint(p, r.translated(by), whole, [&](QPainter& into) {
        into.translate(by);
        UiPainter ui(into, art, rosa);
        draw(ui);
    }, shift * unit());
}

void UiPage::moves(const QRect& r, UiPlace place) { MovingParts::Note(p, toWindow(r, place)); }

void UiPage::touch(const QString& name, const QRect& r, UiPlace place, QPointF shift)
{
    targets.all.push_back({name, toWindow(r, place).translated(shift * unit())});
}
