/*
    Duotone: a paint kept as a list of drawing steps (PaintRecord.h). GPL-3.0, like melonDS.
*/
#include "PaintRecord.h"

#include <QPaintDevice>
#include <QPaintEngine>

#include <algorithm>
#include <cstdlib>

// The engine QPainter talks to: every call becomes a step. AllFeatures: QPainter hands it
// everything as asked (no emulating a feature by other calls), as it would the target's engine.
class PaintRecord::Engine : public QPaintEngine
{
public:
    explicit Engine(PaintRecord& rec) : QPaintEngine(AllFeatures), rec(rec) {}
    bool begin(QPaintDevice*) override { return true; }
    bool end() override { return true; }
    Type type() const override { return User; }

    void updateState(const QPaintEngineState& s) override
    {
        const DirtyFlags f = s.state();
        // the transform before a clip (a clip is in the transform it was set with), the clip's
        // shape before its on / off (QPainter::restore sends "no clip" as a path, then the on / off)
        if (f & DirtyTransform) { rec.transforms.push_back(s.transform()); add(Kind::Transform, int(rec.transforms.size()) - 1); }
        if (f & DirtyClipRegion) { rec.regions.push_back(s.clipRegion()); add(Kind::ClipRegion, int(rec.regions.size()) - 1).mode = s.clipOperation(); }
        if (f & DirtyClipPath) { rec.paths.push_back(s.clipPath()); add(Kind::ClipPath, int(rec.paths.size()) - 1).mode = s.clipOperation(); }
        if (f & DirtyClipEnabled) add(Kind::ClipEnabled).mode = s.isClipEnabled();
        if (f & DirtyPen) { rec.pens.push_back(s.pen()); add(Kind::Pen, int(rec.pens.size()) - 1); }
        if (f & DirtyBrush) { rec.brushes.push_back(s.brush()); add(Kind::Brush, int(rec.brushes.size()) - 1); }
        if (f & DirtyBrushOrigin) add(Kind::BrushOrigin).pt = s.brushOrigin();
        if (f & (DirtyBackground | DirtyBackgroundMode))
        {
            rec.brushes.push_back(s.backgroundBrush());
            add(Kind::Background, int(rec.brushes.size()) - 1).mode = s.backgroundMode();
        }
        if (f & DirtyHints) add(Kind::Hints).mode = int(s.renderHints());
        if (f & DirtyOpacity) add(Kind::Opacity).value = s.opacity();
        if (f & DirtyCompositionMode) add(Kind::Composition).mode = s.compositionMode();
        // (DirtyFont: each text step keeps its own font)
    }

    void drawRects(const QRectF* r, int n) override { geometry(Kind::Rects, n, false); for (int i = 0; i < n; i++) twoPoints(r[i].topLeft(), QPointF(r[i].width(), r[i].height())); }
    void drawRects(const QRect* r, int n) override { geometry(Kind::Rects, n, true); for (int i = 0; i < n; i++) twoPoints(r[i].topLeft(), QPointF(r[i].width(), r[i].height())); }
    void drawLines(const QLineF* l, int n) override { geometry(Kind::Lines, n, false); for (int i = 0; i < n; i++) twoPoints(l[i].p1(), l[i].p2()); }
    void drawLines(const QLine* l, int n) override { geometry(Kind::Lines, n, true); for (int i = 0; i < n; i++) twoPoints(l[i].p1(), l[i].p2()); }
    void drawPoints(const QPointF* p, int n) override { geometry(Kind::Points, n, false); rec.points.insert(rec.points.end(), p, p + n); }
    void drawPoints(const QPoint* p, int n) override { geometry(Kind::Points, n, true); for (int i = 0; i < n; i++) rec.points.push_back(p[i]); }
    void drawPolygon(const QPointF* p, int n, PolygonDrawMode m) override { geometry(Kind::Polygon, n, false).mode = m; rec.points.insert(rec.points.end(), p, p + n); }
    void drawPolygon(const QPoint* p, int n, PolygonDrawMode m) override { geometry(Kind::Polygon, n, true).mode = m; for (int i = 0; i < n; i++) rec.points.push_back(p[i]); }
    void drawEllipse(const QRectF& r) override { add(Kind::Ellipse).r = r; }
    void drawEllipse(const QRect& r) override { Op& o = add(Kind::Ellipse); o.r = r; o.ints = true; }
    void drawPath(const QPainterPath& path) override { rec.paths.push_back(path); add(Kind::Path, int(rec.paths.size()) - 1); }
    void drawPixmap(const QRectF& r, const QPixmap& pm, const QRectF& sr) override
    {
        rec.pixmaps.push_back(pm);
        Op& o = add(Kind::Pixmap, int(rec.pixmaps.size()) - 1);
        o.r = r; o.sr = sr;
    }
    void drawTiledPixmap(const QRectF& r, const QPixmap& pm, const QPointF& s) override
    {
        rec.pixmaps.push_back(pm);
        Op& o = add(Kind::TiledPixmap, int(rec.pixmaps.size()) - 1);
        o.r = r; o.pt = s;
    }
    void drawImage(const QRectF& r, const QImage& img, const QRectF& sr, Qt::ImageConversionFlags flags) override
    {
        rec.images.push_back(img);
        Op& o = add(Kind::Image, int(rec.images.size()) - 1);
        o.r = r; o.sr = sr; o.mode = int(flags);
    }
    void drawTextItem(const QPointF& p, const QTextItem& ti) override
    {
        // the decorations (underline ...) come as their own steps (QPainter draws them through
        // the engine): played back without them in the font
        QFont f = ti.font();
        if (f.underline() || f.overline() || f.strikeOut()) { f.setUnderline(false); f.setOverline(false); f.setStrikeOut(false); }
        rec.texts.push_back(ti.text());
        rec.fonts.push_back(f);
        Op& o = add(Kind::Text, int(rec.texts.size()) - 1);
        o.pt = p;
        o.mode = (ti.renderFlags() & QTextItem::RightToLeft) ? 1 : 0;
    }

private:
    PaintRecord& rec;
    Op& add(Kind k, int at = 0)
    {
        rec.ops.push_back(Op{k});
        Op& o = rec.ops.back();
        o.at = at;
        return o;
    }
    Op& geometry(Kind k, int n, bool ints)
    {
        Op& o = add(k, int(rec.points.size()));
        o.n = n;
        o.ints = ints;
        return o;
    }
    void twoPoints(QPointF a, QPointF b) { rec.points.push_back(a); rec.points.push_back(b); }
};

// The stand-in device: the target's size, dots per inch and pixel ratio, read once per record
// (QPaintDevice::metric is protected: the public getters give the same numbers).
class PaintRecord::Device : public QPaintDevice
{
public:
    explicit Device(PaintRecord& rec) : engine(rec) {}
    QPaintEngine* paintEngine() const override { return &engine; }
    void mirror(const QPaintDevice& d)
    {
        m[PdmWidth] = d.width(); m[PdmHeight] = d.height();
        m[PdmWidthMM] = d.widthMM(); m[PdmHeightMM] = d.heightMM();
        m[PdmNumColors] = d.colorCount(); m[PdmDepth] = d.depth();
        m[PdmDpiX] = d.logicalDpiX(); m[PdmDpiY] = d.logicalDpiY();
        m[PdmPhysicalDpiX] = d.physicalDpiX(); m[PdmPhysicalDpiY] = d.physicalDpiY();
        dpr = d.devicePixelRatio();
    }
    qreal dpr = 1;

protected:
    int metric(PaintDeviceMetric k) const override
    {
        switch (k)
        {
        case PdmDevicePixelRatio: return int(dpr);
        case PdmDevicePixelRatioScaled: return int(dpr * devicePixelRatioFScale());
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        case PdmDevicePixelRatioF_EncodedA:
        case PdmDevicePixelRatioF_EncodedB: return encodeMetricF(k, dpr);
#endif
        default: return k >= PdmWidth && k <= PdmPhysicalDpiY ? m[k] : QPaintDevice::metric(k);
        }
    }

private:
    mutable Engine engine;
    int m[PdmPhysicalDpiY + 1] = {};
};


PaintRecord::PaintRecord() : device(std::make_unique<Device>(*this)), painter(std::make_unique<QPainter>()) {}

PaintRecord::~PaintRecord()
{
    if (painter->isActive()) painter->end();
}

void PaintRecord::clear()
{
    ops.clear(); points.clear(); transforms.clear(); regions.clear(); paths.clear(); pens.clear();
    brushes.clear(); pixmaps.clear(); images.clear(); texts.clear(); fonts.clear();
}

QPainter& PaintRecord::begin(const QPainter& target)
{
    // (a view transform would be played twice: PaintRecord.h "Not kept")
    Q_ASSERT(!target.viewTransformEnabled());
    if (painter->isActive()) painter->end();
    clear();
    device->mirror(*target.device());
    ratio = device->dpr;
    QPainter& p = *painter;
    p.begin(device.get());
    // the target's state now (the steps then start from where the target stands)
    p.setRenderHints(target.renderHints());
    p.setFont(target.font());
    p.setPen(target.pen());
    p.setBrush(target.brush());
    p.setBrushOrigin(target.brushOrigin());
    p.setBackground(target.background());
    p.setBackgroundMode(target.backgroundMode());
    p.setLayoutDirection(target.layoutDirection());
    p.setOpacity(target.opacity());
    p.setCompositionMode(target.compositionMode());
    p.setWorldTransform(target.worldTransform());
    if (target.hasClipping()) p.setClipPath(target.clipPath());   // (a rect clip as a path: PaintRecord.h "Not kept")
    return p;
}

void PaintRecord::end()
{
    if (painter->isActive()) painter->end();
}

void PaintRecord::replay(QPainter& t) const
{
    t.save();
    // the engine's transform has the device's pixel ratio in it; the target's painter adds its own
    const QTransform undoRatio = QTransform::fromScale(1 / ratio, 1 / ratio);
    for (const Op& o : ops)
    {
        const QPointF* pts = points.data() + o.at;
        switch (o.kind)
        {
        case Kind::Transform: t.setWorldTransform(transforms[o.at] * undoRatio); break;
        case Kind::ClipEnabled: t.setClipping(o.mode != 0); break;
        case Kind::ClipRegion: t.setClipRegion(regions[o.at], Qt::ClipOperation(o.mode)); break;
        case Kind::ClipPath: t.setClipPath(paths[o.at], Qt::ClipOperation(o.mode)); break;
        case Kind::Pen: t.setPen(pens[o.at]); break;
        case Kind::Brush: t.setBrush(brushes[o.at]); break;
        case Kind::BrushOrigin: t.setBrushOrigin(o.pt); break;
        case Kind::Background: t.setBackground(brushes[o.at]); t.setBackgroundMode(Qt::BGMode(o.mode)); break;
        case Kind::Hints: t.setRenderHints(QPainter::RenderHints(o.mode), true); t.setRenderHints(~QPainter::RenderHints(o.mode), false); break;
        case Kind::Opacity: t.setOpacity(o.value); break;
        case Kind::Composition: t.setCompositionMode(QPainter::CompositionMode(o.mode)); break;
        case Kind::Rects:
            for (int i = 0; i < o.n; i++)
            {
                const QPointF at = pts[2 * i], size = pts[2 * i + 1];
                if (o.ints) t.drawRect(QRect(at.toPoint(), QSize(int(size.x()), int(size.y()))));
                else t.drawRect(QRectF(at, QSizeF(size.x(), size.y())));
            }
            break;
        case Kind::Lines:
            for (int i = 0; i < o.n; i++)
            {
                if (o.ints) t.drawLine(pts[2 * i].toPoint(), pts[2 * i + 1].toPoint());
                else t.drawLine(pts[2 * i], pts[2 * i + 1]);
            }
            break;
        case Kind::Points:
            for (int i = 0; i < o.n; i++)
            {
                if (o.ints) t.drawPoint(pts[i].toPoint());
                else t.drawPoint(pts[i]);
            }
            break;
        case Kind::Polygon:
        {
            if (o.ints)
            {
                intPoints.clear();
                for (int i = 0; i < o.n; i++) intPoints.push_back(pts[i].toPoint());
                const QPoint* ip = intPoints.data();
                if (o.mode == QPaintEngine::PolylineMode) t.drawPolyline(ip, o.n);
                else if (o.mode == QPaintEngine::ConvexMode) t.drawConvexPolygon(ip, o.n);
                else t.drawPolygon(ip, o.n, o.mode == QPaintEngine::WindingMode ? Qt::WindingFill : Qt::OddEvenFill);
                break;
            }
            if (o.mode == QPaintEngine::PolylineMode) t.drawPolyline(pts, o.n);
            else if (o.mode == QPaintEngine::ConvexMode) t.drawConvexPolygon(pts, o.n);
            else t.drawPolygon(pts, o.n, o.mode == QPaintEngine::WindingMode ? Qt::WindingFill : Qt::OddEvenFill);
            break;
        }
        case Kind::Ellipse:
            if (o.ints) t.drawEllipse(o.r.toRect());
            else t.drawEllipse(o.r);
            break;
        case Kind::Path: t.drawPath(paths[o.at]); break;
        case Kind::Pixmap: t.drawPixmap(o.r, pixmaps[o.at], o.sr); break;
        case Kind::TiledPixmap: t.drawTiledPixmap(o.r, pixmaps[o.at], o.pt); break;
        case Kind::Image: t.drawImage(o.r, images[o.at], o.sr, Qt::ImageConversionFlags(o.mode)); break;
        case Kind::Text:
            t.setFont(fonts[o.at]);
            t.setLayoutDirection(o.mode ? Qt::RightToLeft : Qt::LeftToRight);
            {
                // (an opaque background behind text came as its own rect step)
                const Qt::BGMode bg = t.backgroundMode();
                t.setBackgroundMode(Qt::TransparentMode);
                t.drawText(o.pt, texts[o.at]);
                t.setBackgroundMode(bg);
            }
            break;
        }
    }
    t.restore();
}

ImageDiff ImageDiff::Of(const QImage& a, const QImage& b)
{
    if (a.size() != b.size()) return {-1, -1};
    ImageDiff d;
    for (int y = 0; y < a.height(); y++)
    {
        const QRgb* ra = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const QRgb* rb = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); x++)
        {
            if (ra[x] == rb[x]) continue;
            d.pixels++;
            d.worst = std::max({d.worst, std::abs(qRed(ra[x]) - qRed(rb[x])), std::abs(qGreen(ra[x]) - qGreen(rb[x])),
                                std::abs(qBlue(ra[x]) - qBlue(rb[x])), std::abs(qAlpha(ra[x]) - qAlpha(rb[x]))});
        }
    }
    return d;
}
