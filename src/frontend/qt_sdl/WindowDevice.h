/*
    Duotone: a window as a test picture (GPL-3.0, same as melonDS): control panel_shot's pictures
    and AppShell::paintCheck's.
*/
#ifndef WINDOWDEVICE_H
#define WINDOWDEVICE_H

#include <QImage>
#include <QPaintDevice>
#include <QPaintEngine>
#include <QPoint>

// A window as the phone paints it (AndroidGLView, a QOpenGLWidget). The painter's device() is
// the window, w x h window units at the image's density, and its pixels
// land in the image (dpr times bigger), as a widget's land in its backing store. A test picture
// then sees what the phone does: a screen that sized itself from p.device() as an image of device
// pixels covered a third of the phone at density 3 (2026-12-09, the Rare Pokemon pages' dim).
class WindowDevice : public QPaintDevice
{
public:
    WindowDevice(QImage& img, int w, int h) : img(img), w(w), h(h) {}
    // (QPainter::begin paints on redirected()'s device, the image, with that image's engine)
    QPaintEngine* paintEngine() const override { return img.paintEngine(); }
protected:
    int metric(PaintDeviceMetric m) const override
    {
        const qreal dpr = img.devicePixelRatio();
        switch (m)
        {
        case PdmWidth: return w;
        case PdmHeight: return h;
        // (the window's size at its own dots per inch, as a widget's: units, not the image's pixels)
        case PdmWidthMM: return qRound(w * 25.4 / img.logicalDpiX());
        case PdmHeightMM: return qRound(h * 25.4 / img.logicalDpiY());
        case PdmNumColors: return img.colorCount();
        case PdmDepth: return img.depth();
        case PdmDpiX: return img.logicalDpiX();
        case PdmDpiY: return img.logicalDpiY();
        case PdmPhysicalDpiX: return img.physicalDpiX();
        case PdmPhysicalDpiY: return img.physicalDpiY();
        case PdmDevicePixelRatio: return int(dpr);
        case PdmDevicePixelRatioScaled: return int(dpr * devicePixelRatioFScale());
        case PdmDevicePixelRatioF_EncodedA: case PdmDevicePixelRatioF_EncodedB: return encodeMetricF(m, dpr);
        default: return QPaintDevice::metric(m);
        }
    }
    QPaintDevice* redirected(QPoint* offset) const override
    {
        *offset = QPoint();
        return &img;
    }
private:
    QImage& img;
    int w, h;
};

#endif
