/*
    Duotone: a boss revealed in the mist (GPL-3.0, same as melonDS). What it is: RevealScreen.h.
*/
#include "RevealScreen.h"

#include <QJsonArray>
#include <QPaintDevice>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>

#include "DsRam.h"
#include "DuoPaint.h"
#include "GameData.h"
#include "IronDebug.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "RouteDex.h"
#include "UnownFlock.h"
#include "UnownFlock.h"

using namespace melonDS;
using namespace PanelStyle;   // (Duo: the Duotone look's colours)
using DuoPaint::EaseInOut;
using DuoPaint::EaseOut;
using DuoPaint::WithAlpha;

namespace
{
// the reveal's story variables (Duotone's src/events_vars.json; zz_areas.py REVEAL_*_VAR)
const u32 SpeciesVar = 0x4081, PhaseVar = 0x4082;
const int LastSpecies = 721;   // (Duotone's Pokemon: src/species.json)

// the boss's place: its feet at this fraction of the window's height, its height this fraction
// of the window's at most (whole sprite pixels, so it may be less)
const double FeetAt = 0.72, MostHeight = 0.46;
// the rush: in over RushInMs to RushZoom, held until RushBackMs, back by RushEndMs
const int RushInMs = 220, RushBackMs = 640, RushEndMs = 1150;
const double RushZoom = 1.9;
// the roar: the flash fades over FlashMs; the shake decays with ShakeDecayMs and stops at
// ShakeMs; the colours come in between ColourFromMs and ColourToMs
const int FlashMs = 350, ShakeMs = 1000, ColourFromMs = 120, ColourToMs = 650;
const double FlashAlpha = 0.45, ShakeHeight = 0.018, ShakeDecayMs = 420;
// the mist: its body (Dim) at most this opaque, the vignette (Edge) at the window's edges
const double MistBody = 0.62, MistEdge = 0.55;
// the Unown round the boss: how many, how fast (rad / s), the ellipse against the sprite's size
// (across, up and down: seen from a little above), each Unown's height against the sprite's
const int VortexCount = 40;
const double VortexSpin = 2.2, VortexAcross = 0.78, VortexDepth = 0.26, VortexUnown = 0.13;
// the roar throws them outward this far (times their ring) and they fade over VortexGoneMs
const double VortexBurst = 1.6;
const int VortexGoneMs = 900;
}

void RevealScreen::load(const std::string& romDir)
{
    if (loaded || romDir.empty()) return;
    loaded = true;
    GameData::Open(romDir);
    GameData::SpriteForms(sprites);   // (each species' sprite files: battle_data.tsv's X lines)
}

void RevealScreen::frame(const AppFrame& f)
{
    load(host.dataDir());   // (once: the shell knows the ROM's folder by the first frame)
    int sp = 0, ph = None;
    const u32 ps = f.game.field ? routeDex.playerState(f.nds) : 0;
    if (const u32 ew = EventWork(f.nds, ps))
    {
        sp = StoryVar(f.nds, ew, SpeciesVar);
        ph = StoryVar(f.nds, ew, PhaseVar);
    }
    if (ph < None || ph > Clear || sp <= 0 || sp > LastSpecies) ph = None;
    if (ph == phase && sp == species) return;
    const qint64 now = host.clock().nowMs();
    if (phase == None && ph != None) shownAt = now;
    if (ph != phase) phaseAt = now;
    species = sp;
    phase = ph;
    // the sprite, once per species (the ROM may have been reloaded since: render() caches only the last one asked)
    if (phase != None && spriteOf != species)
    {
        if (auto* cart = f.nds->NDSCartSlot.GetCart()) sprites.setRom(cart->GetROM(), cart->GetROMLength());
        spriteOf = sprites.render(species, 0, false, false, false, front, back) ? species : 0;
    }
    IronDebug::Event(f.instance, "field", "reveal: species %d phase %d%s", species, phase,
                     phase != None && !spriteOf ? " (no sprite)" : "");
    ver++;
}

RevealScreen::Look RevealScreen::look(qint64 ms) const
{
    Look l;
    const double t = double(std::max<qint64>(0, ms));
    switch (phase)
    {
    case Mist:
        l.mist = EaseOut(t / 900);
        l.shape = 0.85 * EaseInOut((t - 350) / 900);
        l.vortex = 0.85 * EaseInOut((t - 500) / 900);
        l.spread = 1.15 - 0.15 * EaseInOut(t / MistMs);   // (closing in)
        break;
    case Rush:
        l.mist = 1;
        if (t < RushInMs) l.zoom = 1 + (RushZoom - 1) * std::pow(t / RushInMs, 2);   // (eased in: a rush)
        else if (t < RushBackMs) l.zoom = RushZoom;
        else l.zoom = RushZoom - (RushZoom - 1) * EaseInOut((t - RushBackMs) / (RushEndMs - RushBackMs));
        l.shape = 0.85 + 0.15 * (l.zoom - 1) / (RushZoom - 1);
        l.vortex = 1;
        break;
    case Roar:
    {
        l.mist = 1 - 0.2 * EaseOut(t / 600);
        l.shape = 1;
        l.dark = 1 - EaseInOut((t - ColourFromMs) / (ColourToMs - ColourFromMs));
        l.flash = t < FlashMs ? FlashAlpha * (1 - t / FlashMs) : 0;
        l.vortex = 1 - EaseInOut((t - 200) / VortexGoneMs);
        l.spread = 1 + VortexBurst * EaseOut(t / 700);
        if (t < ShakeMs)
        {
            // a deterministic wobble (the same on every device and in a video), decaying
            const double a = ShakeHeight * std::exp(-t / ShakeDecayMs);
            l.shake = a * std::sin(t * 0.115) * std::cos(t * 0.031);
            l.shakeY = a * 0.6 * std::sin(t * 0.083 + 1.3);
        }
        break;
    }
    case Clear:
    {
        const double out = EaseInOut(t / (ClearMs - 100));
        l.mist = 0.8 * (1 - out);
        l.shape = 1 - out;
        l.dark = 0;
        l.zoom = 1 + 0.04 * out;
        break;
    }
    default:
        break;
    }
    return l;
}

// The mist over `r`: a body of Dim, a few soft Pastel wisps drifting across, the window's edges
// darker (Edge). `strength` 0-1.
void RevealScreen::paintMist(QPainter& p, const QRectF& r, double strength, qint64 nowMs) const
{
    if (strength <= 0) return;
    const qreal W = r.width(), H = r.height();
    p.fillRect(r, WithAlpha(Duo::Dim, MistBody * strength));
    // wisps: eight soft discs on slow loops (fixed numbers: the same on every device)
    static const double Wisps[8][5] = {   // x, y (fractions), radius (of H), period (s), alpha
        {0.15, 0.30, 0.55, 23, 0.30}, {0.55, 0.20, 0.70, 31, 0.26}, {0.85, 0.45, 0.60, 27, 0.30},
        {0.35, 0.70, 0.65, 35, 0.24}, {0.70, 0.80, 0.55, 29, 0.28}, {0.05, 0.85, 0.50, 25, 0.22},
        {0.95, 0.10, 0.45, 33, 0.22}, {0.45, 0.50, 0.80, 39, 0.18}};
    const double secs = nowMs / 1000.0;
    for (const auto& w : Wisps)
    {
        const double phase = 2 * M_PI * secs / w[3];
        const QPointF c(r.x() + W * (w[0] + 0.08 * std::sin(phase)), r.y() + H * (w[1] + 0.04 * std::cos(phase * 0.7)));
        const qreal rad = H * w[2];
        QRadialGradient g(c, rad);
        g.setColorAt(0, WithAlpha(Duo::Pastel, w[4] * strength));
        g.setColorAt(1, WithAlpha(Duo::Pastel, 0));
        p.fillRect(QRectF(c.x() - rad, c.y() - rad, 2 * rad, 2 * rad).intersected(r), g);
    }
    // the edges: Edge from 0 at 0.35 of the diagonal out to MistEdge at the corners
    const QPointF mid = r.center();
    const qreal diag = std::hypot(W, H) / 2;
    QRadialGradient v(mid, diag);
    v.setColorAt(0, WithAlpha(Duo::Edge, 0));
    v.setColorAt(0.45, WithAlpha(Duo::Edge, 0));
    v.setColorAt(1, WithAlpha(Duo::Edge, MistEdge * strength));
    p.fillRect(r, v);
}

void RevealScreen::paintVortex(QPainter& p, const QRectF& at, bool front, double strength, double spread, qint64 nowMs) const
{
    if (strength <= 0 || !flock.ready()) return;
    const QPointF mid = at.center();
    const qreal rx = at.width() * VortexAcross * spread, ry = at.height() * VortexDepth * spread;
    const qreal h = at.height() * VortexUnown;
    const double t = (nowMs - shownAt) / 1000.0;
    for (int i = 0; i < VortexCount; i++)
    {
        DuoPaint::Rng r{0xD1A16AULL * 2654435761u + unsigned(i) * 40503u};   // (the same on every device)
        const double a = r(0, 2 * M_PI) + VortexSpin * r(0.8, 1.2) * t;
        const double s = std::sin(a), c = std::cos(a);
        if ((s > 0) != front) continue;   // (the near half in front of the boss)
        const double ring = r(0.75, 1.25);
        const QPointF pos(mid.x() + rx * ring * c, mid.y() + ry * ring * s + h * r(-1.2, 1.2));
        const UnownFlock::Look look = s > 0.3 ? UnownFlock::Near : s < -0.3 ? UnownFlock::Far : UnownFlock::Mid;
        const double alpha = strength * (look == UnownFlock::Near ? 0.95 : look == UnownFlock::Mid ? 0.8 : 0.5);
        flock.paint(p, pos, h * (0.85 + 0.3 * std::max(0.0, s)), int(r(0, 1000)), look, nowMs, int(r(0, 360)), alpha);
    }
}

void RevealScreen::paint(QPainter& p, const AppView& v)
{
    drawn = QRectF();
    if (phase == None) return;
    const qint64 now = host.clock().nowMs();
    const Look l = look(now - phaseAt);
    const QRectF r = v.area;
    const qreal W = r.width(), H = r.height();
    p.save();
    // the shake moves everything we draw (the game's own camera shakes under it)
    p.translate(l.shake * H, l.shakeY * H);
    const QRectF bleed = r.adjusted(-0.05 * H, -0.05 * H, 0.05 * H, 0.05 * H);   // (no gap at the edges while shaking)
    paintMist(p, bleed, l.mist, now);

    if (spriteOf && front.ok && !front.frames.empty() && l.shape > 0)
    {
        // whole sprite pixels (device pixels per DS pixel), at most MostHeight of the window
        const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
        const int k = std::max(1, int(std::floor(MostHeight * H * dpr / std::max(1, front.box.height()))));
        const long long step = (now - shownAt) * 60 / 1000;
        const QImage& img = front.frames[front.frameAt(step)];
        const qreal w = img.width() * k / dpr, h = img.height() * k / dpr;
        const QPointF feet(r.x() + W / 2, r.y() + H * FeetAt);
        // (box is relative to the feet: its left / top are where the picture starts)
        QRectF at(feet.x() + front.box.left() * k / dpr, feet.y() + front.box.top() * k / dpr, w, h);
        const QPointF mid = at.center();
        at = QRectF(mid.x() - w * l.zoom / 2, mid.y() - h * l.zoom / 2, w * l.zoom, h * l.zoom);
        paintVortex(p, at, false, l.vortex, l.spread, now);   // (the far half, behind it)
        p.setOpacity(l.shape);
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        // (not cached: the tint changes during the roar only, ~0.5 s, on one sprite)
        p.drawImage(at, l.dark > 0 ? DuoPaint::Tinted(img, Duo::Edge, l.dark) : img);
        p.setOpacity(1);
        paintVortex(p, at, true, l.vortex, l.spread, now);    // (the near half, in front)
        drawn = at;
    }
    if (l.flash > 0) p.fillRect(bleed, WithAlpha(Duo::Pastel, l.flash));
    p.restore();
}

QJsonObject RevealScreen::state() const
{
    QJsonObject o;
    o["species"] = species;
    o["phase"] = phase;
    o["ms"] = phase == None ? 0 : double(host.clock().nowMs() - phaseAt);
    o["sprite"] = spriteOf != 0;
    o["drawn"] = drawn.isEmpty() ? QJsonValue() : QJsonValue(QJsonArray{drawn.x(), drawn.y(), drawn.width(), drawn.height()});
    return o;
}
