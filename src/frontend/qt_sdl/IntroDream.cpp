/*
    Duotone: Professor Juniper's talk as a dream (GPL-3.0, same as melonDS). What and why:
    IntroDream.h. The numbers are the mockups' (Duotone card ub0etf90: 1280 x 720, composed in
    Python from the same pictures), turned into fractions of the window's height where they are
    sizes.
*/
#include "IntroDream.h"

#include <QLinearGradient>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>

#include "PanelStyle.h"

using namespace PanelStyle;

namespace
{
const double Pi = 3.14159265358979;
const int BlurRows = 180;           // the town is blurred at this height (the mockup: a quarter of 720)
const qreal Zoom = 1.08;            // ...after cutting its middle 1 / 1.08 (the dream sits a little closer)
const qreal FeetRow = 133.0 / 192;  // a standing figure's feet (DS row 133: above the message box)
const qreal MaxHeight = 0.55;       // a standing figure at most this much of the window's height
const int SlideMs = 450;            // a standing figure's entrance: the slide and fade in...
const qreal SlideBy = 0.06;         // ...over this much of the window's height
const int GapPixels = 6;            // DS pixels between her figure and her Pokemon's
const int EmergeMs = 300;           // the Pokemon grows out of the ball (a pastel silhouette)...
const int ColourMs = 250;           // ...then takes its colours
const int BurstMs = 450;            // the ball's burst of light
const int FlashMs = 250;            // the faint flash of the whole dream (the game's own fade from white)
const qreal FlashAlpha = 0.3;
const int AwayMs = 300;             // back into the ball
const int StepMs = 500;             // her step aside / back

// Her Pokemon (2026-12-10, overlay 294's command list and handlers read from the ROM; Playwright:
// "She doesn't release a Pokemon when she sends her pokeball out"; Duotone docs/GAME_FACTS.md
// "Juniper's introduction"). Section 2 (commands 61-72) is her hello. Section 3 (commands
// 100-118, before line 8 "That's right! This world is widely inhabited..."): 102 moves her aside,
// 104 plays her sequence 2 (the throw: the ball goes up and lands by her feet), sounds at +52 /
// +60 frames, 110 her sequence 1 (the empty-handed pose), 112 shows model 1, 113 the ball's
// burst, 114 a fade from white, 115 its cry (PokeVoice_StartPlayback: the game's own sound, heard
// as ever: the app plays none); lines 8 and 9 with it out. Section 4 (commands 22-28) begins with
// 22 (`29 [1, 0]`: model 1 fades out over 16 frames), then 24 moves her back.
const quint32 Hello = IntroDream::Command(61), HelloEnd = IntroDream::Command(72);
const quint32 World = IntroDream::Command(100), Throw = IntroDream::Command(104), BallOpen = IntroDream::Command(112),
              WorldEnd = IntroDream::Command(118);
const quint32 Recall = IntroDream::Command(22), Back = IntroDream::Command(24);
const int BloomMs = 800;            // the way in: the pastel bloom clears
const qreal BloomAlpha = 0.42;

double EaseOut(double t) { t = std::clamp(t, 0.0, 1.0); return 1 - (1 - t) * (1 - t) * (1 - t); }

// The same discs and motes on every device: a 64-bit LCG, not <random>'s distributions (their
// output differs between the Mac's and Android's standard libraries)
struct Rng
{
    unsigned long long s;
    double operator()(double a, double b)
    {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return a + (b - a) * double(s >> 11) * (1.0 / 9007199254740992.0);
    }
};

int Luma(QRgb c) { return (qRed(c) * 299 + qGreen(c) * 587 + qBlue(c) * 114) / 1000; }

// One pass of a box blur of radius 1 along x, then along y (four of them ~ a Gaussian of sigma 1.6)
void BoxBlur(QImage& img)
{
    const int w = img.width(), h = img.height();
    std::vector<QRgb> tmp(size_t(w) * h);
    for (int y = 0; y < h; y++)
    {
        const QRgb* row = (const QRgb*)img.constScanLine(y);
        for (int x = 0; x < w; x++)
        {
            const QRgb a = row[std::max(0, x - 1)], b = row[x], c = row[std::min(w - 1, x + 1)];
            tmp[size_t(y) * w + x] = qRgb((qRed(a) + qRed(b) + qRed(c)) / 3, (qGreen(a) + qGreen(b) + qGreen(c)) / 3,
                                          (qBlue(a) + qBlue(b) + qBlue(c)) / 3);
        }
    }
    for (int y = 0; y < h; y++)
    {
        QRgb* row = (QRgb*)img.scanLine(y);
        const QRgb* up = &tmp[size_t(std::max(0, y - 1)) * w];
        const QRgb* mid = &tmp[size_t(y) * w];
        const QRgb* dn = &tmp[size_t(std::min(h - 1, y + 1)) * w];
        for (int x = 0; x < w; x++)
            row[x] = qRgb((qRed(up[x]) + qRed(mid[x]) + qRed(dn[x])) / 3, (qGreen(up[x]) + qGreen(mid[x]) + qGreen(dn[x])) / 3,
                          (qBlue(up[x]) + qBlue(mid[x]) + qBlue(dn[x])) / 3);
    }
}

// Pillow's soft light (ImageChops.soft_light, the mockup's), 0-255
double SoftLight(double a, double b)
{
    return (255 - a) * (a * b) / 65536 + a * (255 - (255 - a) * (255 - b) / 255) / 255;
}

QColor WithAlpha(QColor c, double a)
{
    c.setAlphaF(std::clamp(a, 0.0, 1.0));
    return c;
}

// `img` with `amount` (0-1) of `colour` over its pixels (the clear ones stay clear)
QImage Tinted(const QImage& img, const QColor& colour, double amount)
{
    QImage out = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter c(&out);
    c.setCompositionMode(QPainter::CompositionMode_SourceAtop);
    c.setOpacity(std::clamp(amount, 0.0, 1.0));
    c.fillRect(out.rect(), colour);
    return out;
}

// A figure's ground, relative to its feet in fractions of its height h: a pastel light behind it
// (radius 0.8, centred 0.5 up) and a soft dark shadow at its feet (0.55 wide); the sprite spans
// -0.8 .. 0.8 across and -1.3 .. 0.06 down
const qreal GroundLeft = -0.8, GroundTop = -1.3, GroundWidth = 1.6, GroundHeight = 1.36;

void PaintGround(QPainter& p, QPointF feet, qreal h)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF mid(feet.x(), feet.y() - h * 0.5);
    QRadialGradient glow(mid, h * 0.8);
    glow.setColorAt(0, WithAlpha(Duo::Pastel, 150.0 / 255));
    glow.setColorAt(1, WithAlpha(Duo::Pastel, 0));
    p.fillRect(QRectF(mid.x() - h * 0.8, mid.y() - h * 0.8, h * 1.6, h * 1.6), glow);
    const qreal sw = h * 0.55 / 2, sh = h * 0.09 / 2;
    QRadialGradient shadow(QPointF(0, 0), sw * 1.15);
    shadow.setColorAt(0, QColor(14, 8, 24, 150));
    shadow.setColorAt(0.7, QColor(14, 8, 24, 110));
    shadow.setColorAt(1, QColor(14, 8, 24, 0));
    p.translate(feet);
    p.scale(1, sh / sw);
    p.setPen(Qt::NoPen);
    p.setBrush(shadow);
    p.drawEllipse(QPointF(0, 0), sw * 1.15, sw * 1.15);
    p.restore();
}
}

// the ground drawn once into a sprite per (height, pixel ratio), then blitted each paint (the
// gradients cost a phone's software painter more than the rest of the figure)
void IntroDream::drawGround(QPainter& p, Ground& g, QPointF feet, qreal h, qreal dpr, qreal scale)
{
    if (g.img.isNull() || g.h != h || g.dpr != dpr)
    {
        g.h = h;
        g.dpr = dpr;
        g.img = QImage(std::max(1, int(std::ceil(GroundWidth * h * dpr))), std::max(1, int(std::ceil(GroundHeight * h * dpr))),
                       QImage::Format_ARGB32_Premultiplied);
        g.img.fill(Qt::transparent);
        QPainter c(&g.img);
        c.scale(dpr, dpr);
        PaintGround(c, QPointF(-GroundLeft * h, -GroundTop * h), h);
    }
    p.drawImage(QRectF(feet.x() + GroundLeft * h * scale, feet.y() + GroundTop * h * scale, GroundWidth * h * scale,
                       GroundHeight * h * scale), g.img);
}

QColor IntroDream::Wash() { return Duo::Pastel; }

void IntroDream::setTown(const QImage& picture)
{
    const qint64 key = picture.isNull() ? 0 : picture.cacheKey();
    if (key == townKey) return;
    town = picture;
    townKey = key;
}

void IntroDream::release()
{
    if (builtFor.isEmpty()) return;
    base = overlay = QImage();
    discs.clear();
    discs.shrink_to_fit();
    motes.clear();
    juniperGround = pokemonGround = figureGround = Ground();
    builtFor = QSize();
}

void IntroDream::setProfessor(const PokeSprite::Anim& throwIn, const PokeSprite::Anim& poseIn, const PokeSprite::Anim& idleIn)
{
    throwing = throwIn;
    pose = poseIn;
    idle = idleIn;
}

// The town (or the stand-in) cut to the window's shape, zoomed, at qW x qH, unblurred
static QImage TownCut(const QImage& town, int qW, int qH)
{
    if (town.isNull())
    {
        // no prologue picture (the opening off or failed): a dusk of the town's own colours
        QImage img(qW, qH, QImage::Format_RGB32);
        QPainter c(&img);
        QLinearGradient g(0, 0, 0, qH);
        g.setColorAt(0, QColor(92, 116, 96));     // the trees
        g.setColorAt(0.55, QColor(150, 140, 150));   // the stone streets
        g.setColorAt(1, QColor(150, 86, 70));     // the roofs
        c.fillRect(img.rect(), g);
        return img;
    }
    const qreal aspect = qreal(qW) / qH;
    QRectF src(town.rect());
    if (src.width() / src.height() > aspect) src.setWidth(src.height() * aspect);
    else src.setHeight(src.width() / aspect);
    src.moveCenter(QRectF(town.rect()).center());
    QRectF zoomed(0, 0, src.width() / Zoom, src.height() / Zoom);
    zoomed.moveCenter(src.center());
    return town.copy(zoomed.toAlignedRect()).scaled(qW, qH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
        .convertToFormat(QImage::Format_RGB32);
}

QImage IntroDream::gradeTown(QImage img)
{
    const int qW = img.width(), qH = img.height();
    for (int i = 0; i < 4; i++) BoxBlur(img);
    // less colour (0.7), then less contrast (0.78 about the mean grey), a touch darker (0.98)
    double mean = 0;
    for (int y = 0; y < qH; y++)
    {
        QRgb* row = (QRgb*)img.scanLine(y);
        for (int x = 0; x < qW; x++)
        {
            const double l = Luma(row[x]);
            auto sat = [&](int c) { return std::clamp(l + (c - l) * 0.7, 0.0, 255.0); };
            row[x] = qRgb(int(sat(qRed(row[x]))), int(sat(qGreen(row[x]))), int(sat(qBlue(row[x]))));
            mean += Luma(row[x]);
        }
    }
    mean = std::floor(mean / (double(qW) * qH) + 0.5);
    const QColor tint(34, 26, 52);   // the violet screened over it
    for (int y = 0; y < qH; y++)
    {
        // the soft light's colour: Duo Blue above to Duo Pink below
        const double t = double(y) / qH;
        const double g[3] = {Duo::Blue.red() * (1 - t) * 0.55 + Duo::Pink.red() * t * 0.45 + 40,
                             Duo::Blue.green() * (1 - t) * 0.55 + Duo::Pink.green() * t * 0.45 + 40,
                             Duo::Blue.blue() * (1 - t) * 0.55 + Duo::Pink.blue() * t * 0.45 + 40};
        const double k[3] = {double(tint.red()), double(tint.green()), double(tint.blue())};
        QRgb* row = (QRgb*)img.scanLine(y);
        for (int x = 0; x < qW; x++)
        {
            const int in[3] = {qRed(row[x]), qGreen(row[x]), qBlue(row[x])};
            int out[3];
            for (int ch = 0; ch < 3; ch++)
            {
                double c = std::clamp(mean + (in[ch] - mean) * 0.78, 0.0, 255.0);
                c = std::clamp(c * 0.98, 0.0, 255.0);
                c += (SoftLight(c, std::floor(g[ch])) - c) * 0.85;
                const double screen = 255 - (255 - c) * (255 - k[ch]) / 255;
                c += (screen - c) * 0.6;
                out[ch] = int(std::clamp(c, 0.0, 255.0));
            }
            row[x] = qRgb(out[0], out[1], out[2]);
        }
    }
    return img;
}

std::vector<QPointF> IntroDream::lights(const QImage& small) const
{
    // the brightest warm-or-white spots (lamp globes, lit glass) in the upper 80 %, one per
    // 0.12 of the height, five at most; tested on the prologue's town at 6 s: four lamps + the
    // station's glass
    struct Spot { double l; int x, y; };
    std::vector<Spot> spots;
    const int w = small.width(), h = small.height();
    for (int y = 1; y < int(h * 0.8); y++)
        for (int x = 1; x < w - 1; x++)
        {
            const QRgb c = small.pixel(x, y);
            if (Luma(c) < 230 || qRed(c) < qBlue(c)) continue;
            double sum = 0;
            for (int j = -1; j <= 1; j++)
                for (int i = -1; i <= 1; i++) sum += Luma(small.pixel(x + i, y + j));
            spots.push_back({sum / 9, x, y});
        }
    std::stable_sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.l > b.l; });
    std::vector<QPointF> out;
    const double apart = 0.12 * h;
    std::vector<Spot> kept;
    for (const Spot& s : spots)
    {
        bool far = true;
        for (const Spot& k : kept) far = far && std::hypot(s.x - k.x, s.y - k.y) > apart;
        if (!far) continue;
        kept.push_back(s);
        out.push_back(QPointF((s.x + 0.5) / w, (s.y + 0.5) / h));
        if (kept.size() == 5) break;
    }
    return out;
}

void IntroDream::rebuild(QSize device, qreal dpr, int winW, int winH)
{
    builtFor = device;
    builtDpr = dpr;
    builtTown = townKey;
    const qreal W = winW, H = winH, u = H / 720.0;   // u: the mockup's pixels
    const int qH = BlurRows, qW = std::max(1, int(std::lround(BlurRows * W / H)));

    const QImage cut = TownCut(town, qW, qH);   // (graded below, and searched for its lights)
    base = gradeTown(cut).scaled(device, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
               .convertToFormat(QImage::Format_ARGB32_Premultiplied);

    // the haze (pastel, from the top: 120 x (1 - y / 0.45 H)^2) and the vignette (Duo Edge,
    // 150 x (d / r)^2.6 from (W / 2, 0.45 H), r = 0.3 x the diagonal), over the bokeh
    overlay = QImage(device, QImage::Format_ARGB32_Premultiplied);
    overlay.fill(Qt::transparent);
    {
        QPainter c(&overlay);
        const qreal Wd = device.width(), Hd = device.height();
        QLinearGradient haze(0, 0, 0, Hd * 0.45);
        for (int k = 0; k <= 8; k++)
        {
            const double t = k / 8.0;
            haze.setColorAt(t, WithAlpha(Duo::Pastel, 120.0 / 255 * (1 - t) * (1 - t)));
        }
        c.fillRect(QRectF(0, 0, Wd, Hd * 0.45), haze);
        QRadialGradient vig(QPointF(Wd / 2, Hd * 0.45), 0.3 * std::hypot(Wd, Hd));
        for (int k = 0; k <= 10; k++)
        {
            const double t = k / 10.0;
            vig.setColorAt(t, WithAlpha(Duo::Edge, 150.0 / 255 * std::pow(t, 2.6)));
        }
        c.fillRect(QRectF(0, 0, Wd, Hd), vig);
    }

    // the bokeh: amber on the lights, then eleven faint ones (the mockup's ranges)
    discs.clear();
    Rng rnd{3};
    for (const QPointF& l : town.isNull() ? std::vector<QPointF>() : lights(cut))
    {
        Disc d;
        d.at = QPointF(l.x() * W, l.y() * H);
        d.r = rnd(24, 36) * u;
        d.colour = Duo::Amber;
        d.alpha = rnd(0.6, 0.75);
        d.lamp = true;
        d.period = 5;
        d.phase = rnd(0, 2 * Pi);
        discs.push_back(d);
    }
    const QColor colours[5] = {Duo::Pastel, Duo::Pastel, Duo::Blue, Duo::Pink, Duo::Amber};
    for (int i = 0; i < 11; i++)
    {
        Disc d;
        d.at = QPointF(rnd(0, W), rnd(0, H * 0.8));
        d.r = rnd(12, 58) * u;
        d.colour = colours[std::min(4, int(rnd(0, 5)))];
        d.alpha = rnd(0.14, 0.3);
        d.period = rnd(14, 26);
        d.phase = rnd(0, 2 * Pi);
        discs.push_back(d);
    }
    for (Disc& d : discs)
    {
        // a soft disc with a brighter rim and a glow round it, drawn once at device size
        const qreal glow = 10 * u, R = d.r + 2 * glow;
        const int side = std::max(2, int(std::ceil(2 * R * dpr)));
        d.sprite = QImage(side, side, QImage::Format_ARGB32_Premultiplied);
        d.sprite.fill(Qt::transparent);
        QPainter c(&d.sprite);
        c.setRenderHint(QPainter::Antialiasing);
        const qreal rr = d.r / R, rim = std::max(2 * u, d.r / 10) / R;
        QRadialGradient g(QPointF(side / 2.0, side / 2.0), side / 2.0);
        g.setColorAt(0, WithAlpha(d.colour, d.alpha * 0.7));
        g.setColorAt(std::max(0.0, rr - rim), WithAlpha(d.colour, d.alpha * 0.7));
        g.setColorAt(std::max(0.0, rr - rim / 2), WithAlpha(d.colour, d.alpha));
        g.setColorAt(rr, WithAlpha(d.colour, d.alpha * 0.45));
        g.setColorAt(std::min(0.99, rr + glow / R), WithAlpha(d.colour, d.alpha * 0.12));
        g.setColorAt(1, WithAlpha(d.colour, 0));
        c.fillRect(d.sprite.rect(), g);
    }

    // the dust: forty pixel squares, rising slowly through the upper 72 %
    motes.clear();
    for (int i = 0; i < 40; i++)
    {
        Mote m;
        m.at = QPointF(rnd(0, W), rnd(0, H * 0.72));
        m.size = (rnd(0, 4) < 3 ? 3 : 6) * u;
        m.alpha = int(rnd(60, 150));
        m.speed = rnd(4, 10) * u;
        m.phase = rnd(0, 2 * Pi);
        motes.push_back(m);
    }
}

void IntroDream::paintBackdrop(QPainter& p, int winW, int winH, long long shownMs, long long nowMs)
{
    const qreal W = winW, H = winH;
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    const QSize device(int(std::ceil(W * dpr)), int(std::ceil(H * dpr)));
    if (device != builtFor || dpr != builtDpr || townKey != builtTown) rebuild(device, dpr, winW, winH);
    const double t = double(nowMs % 3600000) / 1000.0;   // seconds (wraps hourly: no float drift)
    p.save();
    p.drawImage(QRectF(0, 0, W, H), base);
    for (const Disc& d : discs)
    {
        // the lamps stay and breathe; the others drift on slow loops
        QPointF at = d.at;
        double opacity = 1;
        if (d.lamp) opacity = 0.92 + 0.08 * std::sin(2 * Pi * t / d.period + d.phase);
        else at += QPointF(std::sin(2 * Pi * t / d.period + d.phase) * W * 0.012, std::cos(2 * Pi * t / d.period + d.phase) * H * 0.01);
        const qreal s = d.sprite.width() / dpr;
        p.setOpacity(opacity);
        p.drawImage(QRectF(at.x() - s / 2, at.y() - s / 2, s, s), d.sprite);
    }
    p.setOpacity(1);
    const qreal span = H * 0.72;
    for (const Mote& m : motes)
    {
        const qreal y = std::fmod(std::fmod(m.at.y() - m.speed * t, span) + span, span);
        const qreal x = m.at.x() + std::sin(t * 0.6 + m.phase) * H * 0.006;
        p.fillRect(QRectF(x, y, m.size, m.size), WithAlpha(Duo::Pastel, m.alpha / 255.0));
    }
    p.drawImage(QRectF(0, 0, W, H), overlay);
    if (shownMs >= 0 && shownMs < BloomMs)
        p.fillRect(QRectF(0, 0, W, H), WithAlpha(Wash(), BloomAlpha * (1 - EaseOut(double(shownMs) / BloomMs))));
    p.restore();
}

IntroDream::Talk IntroDream::follow(quint32 cmd, long long now)
{
    const bool world = cmd >= World && cmd <= WorldEnd, recall = cmd >= Recall && cmd < Back;
    const bool out = cmd >= BallOpen && cmd <= WorldEnd;
    if (out) released = true;
    else if (cmd >= Hello && cmd <= HelloEnd) released = false;   // (a new talk)
    Talk talk;
    const long long aside = asideSince.ms(world || recall, now), back = backSince.ms(!(world || recall), now);
    talk.aside = aside >= 0 ? std::min(1.0, aside / double(StepMs)) : released && back >= 0 ? std::max(0.0, 1 - back / double(StepMs)) : 0;
    talk.throwMs = throwSince.ms(cmd >= Throw && cmd <= WorldEnd, now);
    talk.outMs = outSince.ms(out, now);
    talk.awayMs = awaySince.ms(released && recall, now);
    return talk;
}

IntroDream::Placement IntroDream::Place(const QPainter& p, int winH, int figureH, long long shownMs, Slide slide)
{
    Placement at;
    if (figureH <= 0) return at;
    at.dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    at.k = std::max(1, int(std::floor(winH * MaxHeight * at.dpr / figureH)));
    at.feetY = winH * FeetRow;
    at.opacity = EaseOut(double(shownMs) / SlideMs);
    const qreal lift = (1 - at.opacity) * winH * SlideBy;
    at.dy = slide == Slide::Up ? lift : -lift;
    return at;
}

IntroDream::Stage IntroDream::stage(const QPainter& p, int winW, int winH, const Talk& talk) const
{
    Stage st;
    if (!idle.ok || idle.frames.empty()) return st;
    // her idle figure sets the scale (her throw reaches higher: the same size). Slide::Down: she
    // settles down into place, where Hugh and the player rise (kept on purpose: Playwright approved
    // her entrance as it is in the video, 2026-12-10; re-review 2 S1: to be confirmed with them)
    st.at = Place(p, winH, idle.box.height(), talk.shownMs, Slide::Down);
    // stepped aside, the two stand as a pair round the middle: she on the right, it on the left
    const qreal half = pokemon.ok ? st.at.size(idle.box.width() / 2.0 + GapPixels + pokemon.box.width() / 2.0) / 2 : 0;
    st.juniperX = winW / 2.0 + half * EaseOut(talk.aside);
    st.pokemonX = winW / 2.0 - half;
    return st;
}

QRectF IntroDream::paintProfessor(QPainter& p, int winW, int winH, const Talk& talk, int& scale)
{
    scale = 0;
    const Stage st = stage(p, winW, winH, talk);
    if (!st.at.k) return QRectF();
    const qreal dpr = st.at.dpr;
    const int k = st.at.k;
    const qreal h = st.at.size(idle.box.height());
    // the origin (PokeSprite's) on the window: her idle figure centred on juniperX, feet on feetY
    const QPointF origin(st.juniperX - st.at.size(idle.box.left() + idle.box.width() / 2.0), st.at.feetY - st.at.size(idle.box.bottom() + 1));
    // settling down from a little above and fading in on her idle loop; her throw once, her empty-handed pose while the
    // Pokemon is out, her idle loop again once it's back in the ball
    auto steps = [](long long ms) { return std::max(0LL, ms) * 60 / 1000; };   // MCSS steps: 1/60 s
    const PokeSprite::Anim* a = &idle;
    int frame = idle.frameAt(steps(talk.shownMs));
    // (calling it back: posed long since, until it's in the ball)
    const bool recalling = talk.awayMs >= 0;
    if (recalling ? talk.awayMs < AwayMs : talk.throwMs >= 0)
    {
        const bool throwPlays = !recalling && talk.outMs < 0 && throwing.ok && !throwing.frames.empty() && steps(talk.throwMs) < throwing.total;
        if (throwPlays) { a = &throwing; frame = throwing.frameOnce(steps(talk.throwMs)); }
        else if (pose.ok && !pose.frames.empty()) { a = &pose; frame = pose.frameAt(steps(recalling ? talk.awayMs : talk.throwMs)); }
    }
    const QImage& img = a->frames[frame];

    p.save();
    p.setOpacity(st.at.opacity);
    drawGround(p, juniperGround, QPointF(st.juniperX, st.at.feetY), h, dpr);
    // the frame, its top left snapped to the device pixel grid, sharp
    const qreal x = std::round((origin.x() + a->box.left() * k / dpr) * dpr) / dpr;
    // (st.at.dy: she settles down into place, Slide::Down in stage())
    const qreal y = std::round((origin.y() + a->box.top() * k / dpr + st.at.dy) * dpr) / dpr;
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(QRectF(x, y, img.width() * k / dpr, img.height() * k / dpr), img);
    p.restore();
    scale = k;
    return QRectF(x, y, img.width() * k / dpr, img.height() * k / dpr);
}

QRectF IntroDream::paintFigure(QPainter& p, int winW, int winH, const QImage& frame, int originX, long long shownMs, int& scale)
{
    scale = 0;
    if (frame.isNull()) return QRectF();
    const Placement at = Place(p, winH, frame.height(), shownMs, Slide::Up);
    const qreal W = winW, dpr = at.dpr;
    const int k = at.k;
    const qreal w = at.size(frame.width()), h = at.size(frame.height());
    const qreal x = std::round((W / 2 - at.size(originX)) * dpr) / dpr, y = std::round((at.feetY - h + at.dy) * dpr) / dpr;
    p.save();
    p.setOpacity(at.opacity);
    drawGround(p, figureGround, QPointF(W / 2, at.feetY), h, dpr);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(QRectF(x, y, w, h), frame);
    p.restore();
    scale = k;
    return QRectF(x, y, w, h);
}

QRectF IntroDream::paintPokemon(QPainter& p, int winW, int winH, const Talk& talk, int& scale)
{
    scale = 0;
    const Stage st = stage(p, winW, winH, talk);
    const bool recalling = talk.awayMs >= 0;   // (out long since: its loop goes on as it shrinks)
    if (!st.at.k || !pokemon.ok || pokemon.frames.empty() || (talk.outMs < 0 && !recalling) || talk.awayMs >= AwayMs) return QRectF();
    const qreal W = winW, H = winH, dpr = st.at.dpr;
    const int k = st.at.k;
    const qreal h = st.at.size(pokemon.box.height());
    const QPointF feet(st.pokemonX, st.at.feetY), mid(st.pokemonX, st.at.feetY - h / 2);
    // out of the ball: grows as a pastel silhouette, then takes its colours; back in: the reverse
    double grow = EaseOut(double(talk.outMs) / EmergeMs), tint = 1 - std::clamp(double(talk.outMs - EmergeMs) / ColourMs, 0.0, 1.0);
    long long burst = talk.outMs;
    if (recalling)
    {
        const double t = std::clamp(double(talk.awayMs) / AwayMs, 0.0, 1.0);
        grow = 1 - t * t;
        tint = std::min(1.0, t * 2.5);
        burst = talk.awayMs + BurstMs / 3;   // (a shorter, fainter burst)
    }
    const long long step = std::max(0LL, recalling ? talk.awayMs : talk.outMs) * 60 / 1000;
    const QImage& img = pokemon.frames[pokemon.frameAt(step)];
    const QRectF whole(std::round((st.pokemonX - (pokemon.box.width() / 2.0) * k / dpr) * dpr) / dpr,
                       std::round((st.at.feetY + pokemon.box.top() * k / dpr) * dpr) / dpr, img.width() * k / dpr, img.height() * k / dpr);

    p.save();
    if (!recalling && talk.outMs < FlashMs)   // the ball opening lights the whole dream a moment
        p.fillRect(QRectF(0, 0, W, H), WithAlpha(Wash(), FlashAlpha * (1 - double(talk.outMs) / FlashMs)));
    p.setOpacity(grow);
    drawGround(p, pokemonGround, feet, h, dpr, grow);
    p.setOpacity(1);
    if (burst < BurstMs)
    {
        // the ball's burst: a pastel light that swells and fades
        const double b = double(burst) / BurstMs;
        const qreal r = h * (0.4 + 0.8 * EaseOut(b));
        QRadialGradient g(mid, r);
        g.setColorAt(0, WithAlpha(Duo::Pastel, 0.9 * (1 - b)));
        g.setColorAt(0.45, WithAlpha(Duo::Pastel, 0.5 * (1 - b)));
        g.setColorAt(1, WithAlpha(Duo::Pastel, 0));
        p.fillRect(QRectF(mid.x() - r, mid.y() - r, 2 * r, 2 * r), g);
    }
    // grown about the ball, at its feet; sharp pixels (whole ones once grown)
    const qreal s = 0.25 + 0.75 * grow;
    const QRectF drawn(feet.x() + (whole.left() - feet.x()) * s, feet.y() + (whole.top() - feet.y()) * s, whole.width() * s, whole.height() * s);
    p.setOpacity(grow);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    // (not cached: the tint changes every paint, and only for ~0.55 s out / 0.3 s back, on a small sprite)
    p.drawImage(drawn, tint > 0 ? Tinted(img, Duo::Pastel, tint) : img);
    p.restore();
    scale = k;
    return drawn;
}
