/*
    Duotone: the Unown of a boss's swarm, ready to draw (GPL-3.0, same as melonDS). UnownFlock.h.
*/
#include "UnownFlock.h"

#include <QRadialGradient>
#include <algorithm>

#include "DuoPaint.h"
#include "PanelStyle.h"
#include "PokeSprite.h"

using namespace melonDS;
using namespace PanelStyle;   // (Duo: the Duotone look's colours)
using DuoPaint::Tinted;
using DuoPaint::WithAlpha;

namespace
{
// a walking Pokemon's six frames: 0 and 1 its back, 2 and 3 its front (4 and 5 its side)
const int BackFrames[2] = {0, 1}, FrontFrames[2] = {2, 3};
const int SixFrames = 6;
// how much of each look's colour goes over the sprite (the eye's light stays brighter)
const double NearTint = 0.45, MidTint = 0.6, FarTint = 0.7;

// Blue and Pink half and half: the look's violet (as DuoGradient's middle)
QColor Violet()
{
    return QColor((Duo::Blue.red() + Duo::Pink.red()) / 2, (Duo::Blue.green() + Duo::Pink.green()) / 2,
                  (Duo::Blue.blue() + Duo::Pink.blue()) / 2);
}
}

bool UnownFlock::load(const u8* rom, u32 len, const std::vector<int>& files)
{
    if (rom == loadedRom && files == loadedFiles) return ready();
    loadedRom = rom;
    loadedFiles = files;
    letters.clear();
    if (!rom) return false;
    u32 n = 0;
    const u8* narc = PokeSprite::RomFile(rom, len, "a/0/4/8", n);
    if (!narc) return false;
    const QColor looks[3] = {Duo::Blue, Violet(), Duo::Blue};   // (the far ones fade into the mist, never black)
    const double tints[3] = {NearTint, MidTint, FarTint};
    for (int f : files)
    {
        const std::vector<u8> btx = PokeSprite::NarcMember(narc, n, f);
        const std::vector<QImage> frames = PokeSprite::BtxFrames(btx.data(), u32(btx.size()));
        if (int(frames.size()) < SixFrames) continue;   // (not a six-frame walking Pokemon)
        Letter l;
        for (int look = 0; look < 3; look++)
            for (int k = 0; k < 2; k++)
                l.frames[look][k] = Tinted(frames[look == Far ? BackFrames[k] : FrontFrames[k]], looks[look], tints[look]);
        letters.push_back(std::move(l));
    }
    // the glow: a small Pastel-to-Blue light round the eye, drawn under the Near ones
    glow = QImage(64, 64, QImage::Format_ARGB32_Premultiplied);
    glow.fill(Qt::transparent);
    {
        QPainter g(&glow);
        QRadialGradient r(QPointF(32, 32), 32);
        r.setColorAt(0, WithAlpha(Duo::Pastel, 0.3));
        r.setColorAt(0.35, WithAlpha(Duo::Blue, 0.14));
        r.setColorAt(1, WithAlpha(Duo::Blue, 0));
        g.fillRect(glow.rect(), r);
    }
    return ready();
}

void UnownFlock::paint(QPainter& p, QPointF at, qreal h, int letter, Look look, qint64 nowMs, int beat, double alpha) const
{
    if (letters.empty() || alpha <= 0 || h <= 0) return;
    const Letter& l = letters[size_t(((letter % count()) + count()) % count())];
    const int frame = int(((nowMs + beat) / FrameMs) & 1);
    const QImage& img = l.frames[look][frame];
    const qreal w = h * img.width() / std::max(1, img.height());
    p.save();
    p.setOpacity(std::clamp(alpha, 0.0, 1.0));
    if (look == Near) p.drawImage(QRectF(at.x() - 0.7 * h, at.y() - 0.7 * h, 1.4 * h, 1.4 * h), glow);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(QRectF(at.x() - w / 2, at.y() - h / 2, w, h), img);
    p.restore();
}
