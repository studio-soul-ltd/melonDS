/*
    Duotone: the pictures of a controller's buttons (GPL-3.0, same as melonDS). PadPictures.h.
*/
#include "PadPictures.h"

#include <algorithm>
#include <cmath>

#include <QFileInfo>
#include <QStringList>

#include "FirstStart.h"

void PadPictures::find(const std::string& romDir)
{
    if (any() || looked == romDir) return;   // (asked in every paint)
    looked = romDir;
    QStringList tries;
#ifndef IRON_RELEASE
    if (qEnvironmentVariableIsSet("IRON_PAD_PICTURES")) tries << qEnvironmentVariable("IRON_PAD_PICTURES");   // (tests)
#endif
    tries << QString::fromStdString(romDir) + "/../art/pads" << FirstStart::BundleDir() + "/assets/pads";
    for (const QString& t : tries)
        if (QFileInfo::exists(t + "/pad-xbox-a.png")) { folder = t; return; }
}

const QImage* PadPictures::of(KeyBindings::PadStyle style, const char* button) const
{
    if (!any()) return nullptr;
    static const char* const kinds[KeyBindings::PadStyles] = {"xbox", "ps", "switch"};
    const QString name = QString("pad-%1-%2.png").arg(kinds[int(style)], button);
    auto it = loaded.find(name);
    if (it == loaded.end()) it = loaded.emplace(name, QImage(folder + "/" + name)).first;
    return it->second.isNull() ? nullptr : &it->second;
}

// (whole pixels; the pictures are at most 16 or so high)
qreal PadPictures::Scale(qreal height) { return std::max<qreal>(1, std::floor(height / 16)); }

qreal PadPictures::width(qreal height, KeyBindings::PadStyle style, const std::vector<const char*>& buttons) const
{
    qreal w = 0;
    for (const char* b : buttons)
    {
        const QImage* im = of(style, b);
        if (!im) return 0;
        w += (w > 0 ? Gap : 0) + im->width() * Scale(height);
    }
    return w;
}

qreal PadPictures::paint(QPainter& p, const QRectF& r, KeyBindings::PadStyle style, const std::vector<const char*>& buttons, bool column) const
{
    for (const char* b : buttons) if (!of(style, b)) return 0;
    qreal x = r.left();
    for (const char* b : buttons)
    {
        const QImage& im = *of(style, b);
        const qreal scale = Scale(r.height());
        const QSizeF size(im.width() * scale, im.height() * scale);
        const qreal room = column ? std::max(size.width(), 16 * scale) : size.width();   // (the names beside them line up)
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawImage(QRectF(QPointF(std::round(x + (room - size.width()) / 2), std::round(r.center().y() - size.height() / 2)), size), im);
        p.restore();
        x += room + Gap;
    }
    return buttons.empty() ? 0 : x - Gap - r.left();
}
