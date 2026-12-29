/*
    Duotone: the menu screens' framework (GPL-3.0, same as melonDS). MenuScreens.h, docs/MENUS.md.
*/
#include "MenuScreens.h"
#include "GameData.h"
#include <QFontMetricsF>
#include <QStringList>
#include <QTextLayout>
#include "MenuTownMap.h"
#include "PocketKeeper.h"

#include <algorithm>
#include <array>
#include <cstring>

#include <QJsonArray>
#include <QPainterPath>
#include <QtGlobal>

#include "NDS.h"
#include "AppScreen.h"
#include "CartLease.h"
#include "MenuIcons.h"
#include "PanelStyle.h"
#include "TouchControls.h"
#include <QDateTime>
#include <QElapsedTimer>
#include "MenuScroll.h"
#include "MenuPictures.h"
#include "MovingParts.h"
#include "IronDebug.h"
#include <QConicalGradient>
#include <cmath>

using namespace melonDS;
using namespace PanelStyle;

// ---- the player's colours ----------------------------------------------------------------------
namespace MenuStyle
{
Theme ForPlayer(bool rosa)
{
    // the player's colours (STYLE.md "Player theme", 2026-12-02 redo: Black 2's own X menu, read
    // as each gender; build/mockups/player-theme.css): a charcoal base, the game's steel-blue
    // selection for both players, the player = their Bag icon's colour, each entry its icon's
    Theme t;
    t.rosa = rosa;
    auto hex = [](unsigned v) { return QColor((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF); };
    t.you = hex(rosa ? 0xff4a63 : 0x08adff);
    t.youText = hex(rosa ? 0xff4a63 : 0x08adff);   // (her Bag icon's bright, as his; was #ff737b, in none of her icons: 5.2 : 1 on the page)
    t.youLight = hex(rosa ? 0xffa5ad : 0x94f7ff);
    t.youDark = hex(rosa ? 0x8c3139 : 0x10638c);
    // the neutrals (2026-12-02, the lead's sample): the Duotone board's navy charcoal for both players,
    // replacing the game's pure charcoal (#181818, tiles #4a4a4a -> #212121, rim #cecece)
    t.surface = hex(0x1a1c25);         // (+ #242834 specks at ~3 %: Panel())
    t.surfaceBand = hex(0x20242f);
    t.surfaceRaised = hex(0x242834);
    t.surfaceHigh = hex(0x313746);     // (tiles: #313746 -> #242834 -> #20242f, Tile())
    t.frame = hex(0x373d4e);           // rim / divider
    t.edge = hex(0x111319);
    t.frameTop[0] = t.youDark; t.frameTop[1] = t.you; t.frameTop[2] = t.youLight;
    t.focus[0] = hex(0xa5d6e7); t.focus[1] = hex(0x73adff);   // the game's selection rim
    t.selection = hex(0x215a7b);
    t.selectionDeep = hex(0x103952);
    t.selectionRim = hex(0x73adff);
    t.selectionPale = hex(0xa5d6e7);
    t.title = t.youText;
    t.text = hex(0xffffff);
    t.textDim = hex(0xa3aabb);         // 5.1 : 1 on #313746, 7.3 on #1a1c25
    t.onAccent = hex(0xffffff);
    t.primary = hex(rosa ? 0xc6394a : 0x216bd6);
    // the X menu's icons: bright / dark outline / pale (selected); Bag = the player, Pokedex by gender
    struct Ic { unsigned bright, dark, pale; };
    const Ic ic[AccentCount] = {
        {0xff7b00, 0x733900, 0xffceb5},                                                     // Pokemon
        rosa ? Ic{0xff5284, 0x8c314a, 0xffbdd6} : Ic{0xff314a, 0x942939, 0xff9494},        // Pokedex
        rosa ? Ic{0xff4a63, 0x8c3139, 0xffa5ad} : Ic{0x08adff, 0x10638c, 0x94f7ff},        // Bag
        {0xffd621, 0x8c7b29, 0xffff9c},                                                     // Trainer Card
        {0xde31ff, 0x842194, 0xffb5ff},                                                     // Save
        {0x18de7b, 0x187b4a, 0xa5ffde},                                                     // Options
        {0xef4242, 0x7b2121, 0xffadad},                                                     // Retire (the game's red)
        rosa ? Ic{0xff4a63, 0x8c3139, 0xffa5ad} : Ic{0x08adff, 0x10638c, 0x94f7ff}};       // Duotone's rows: the player
    for (int i = 0; i < AccentCount; i++) { t.accents[i] = hex(ic[i].bright); t.accentDark[i] = hex(ic[i].dark); t.accentPale[i] = hex(ic[i].pale); }
    return t;
}

static QColor mixc(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

Theme WithYou(const Theme& base, const QColor& bright, const QColor& dark, const QColor& pale)
{
    Theme t = base;
    t.you = bright;
    t.youText = bright;
    t.youLight = pale;
    t.youDark = dark;
    t.title = bright;
    t.frameTop[0] = dark; t.frameTop[1] = bright; t.frameTop[2] = pale;
    t.primary = mixc(bright, dark, 0.5);   // (Rosa's Bag: #ff4a63 + #8c3139 -> #c63e4e, her icon's own mid #c6394a)
    return t;
}

static bool pageColoursForAll()
{
    static const bool all = qgetenv("IRON_MENU_PAGE_COLOURS") == "all";
    return all;
}

Theme ForPage(const Theme& base, int accent)
{
    if (accent < 0 || accent >= AccentDuotone || !(base.rosa || pageColoursForAll())) return base;
    return WithYou(base, base.accents[accent], base.accentDark[accent], base.accentPale[accent]);
}

// ---- Duotone's own row: colour directions (mock-ups for the lead, 2026-12-03) ---------------
static std::atomic<int> g_ownPalette{-1};
static std::atomic<bool> g_currentRosa{false};

int OwnPalette()
{
    int v = g_ownPalette.load();
    if (v < 0)
    {
        const QByteArray e = qgetenv("IRON_MENU_PALETTE");
        // (2026-12-03, the lead's pick: direction d is the default; IRON_MENU_PALETTE=today|0 = the old colours)
        v = e == "a" ? 1 : e == "b" ? 2 : e == "c" ? 3 : (e == "today" || e == "0") ? 0 : 4;
        g_ownPalette = v;
    }
    return v;
}
void SetOwnPalette(int palette) { g_ownPalette = std::clamp(palette, 0, 4); }
bool CurrentRosa() { return g_currentRosa.load(); }
void SetCurrentRosa(bool rosa) { g_currentRosa = rosa; }
static std::atomic<bool> g_settingsPage{false};
bool SettingsPage() { return g_settingsPage.load(); }
void SetSettingsPage(bool on) { g_settingsPage = on; }

OwnTone DebugTone()
{
    const QColor bright(0xff, 0x4d, 0x5e);
    // (dark: 45% of the bright; pale: as OwnColours' own pale)
    return {bright, mixc(bright, QColor(0, 0, 0), 0.55), mixc(bright, QColor(255, 255, 255), 0.55)};
}

OwnTone OwnColours(int which, bool rosa)
{
    auto hex = [](unsigned v) { return QColor((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF); };
    which = std::clamp(which, 0, 3);
    // {bright, dark} per Route Pokedex, Stat training, Co-op, Settings
    struct Pair { unsigned bright, dark; };
    static const Pair now[4] = {{0x7fd99a, 0x3a6b47}, {0xffc66e, 0x735a32}, {0xff7aa8, 0x73374c}, {0x6ea8ff, 0x324c73}};
    // (a) the game's saturation: four hues the six don't use (teal, lime, violet, steel)
    static const Pair a[4] = {{0x00d6b5, 0x00735f}, {0x9cde10, 0x4a7300}, {0x8c7bff, 0x3a318c}, {0x8cadce, 0x42526b}};
    // (b) the Duotone pair, split on the diagonal; Rosa's the other way round
    static const Pair bBlue = {0x4a9cff, 0x1a4a8c}, bPink = {0xff5a9c, 0x8c2150};
    // (c) darker jewel tones: emerald, topaz, ruby, sapphire
    static const Pair c[4] = {{0x1fae72, 0x0b4a30}, {0xe8a21a, 0x6b4508}, {0xe0386a, 0x6b1430}, {0x4a78ea, 0x183478}};
    // (d) yours: the four in the player's own hue (Nate's Bag blue, Rosa's Bag coral), one step each
    static const Pair dNate[4] = {{0x2ad4ff, 0x0a6380}, {0x08adff, 0x10638c}, {0x5a8cff, 0x223f8c}, {0x9cc4e6, 0x3e5a73}};
    static const Pair dRosa[4] = {{0xff7b9c, 0x8c3148}, {0xff4a63, 0x8c3139}, {0xff9cc6, 0x8c4462}, {0xe6a5b0, 0x73464e}};
    Pair pick = now[which];
    switch (OwnPalette())
    {
    case 1: pick = a[which]; break;
    case 2: pick = ((which == 0 || which == 3) != rosa) ? bBlue : bPink; break;
    case 3: pick = c[which]; break;
    case 4: pick = rosa ? dRosa[which] : dNate[which]; break;
    default: break;
    }
    OwnTone t{hex(pick.bright), hex(pick.dark), QColor()};
    t.pale = mixc(t.bright, QColor(255, 255, 255), 0.55);
    return t;
}

static QColor mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

SelectionLook& Selection()
{
    static SelectionLook look;
    return look;
}

void DrawSelection(QPainter& p, const QPainterPath& path, qreal rim, const Theme& t, bool glow)
{
    const SelectionLook& look = Selection();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    // only the rim turns (the glow under it never changes): its stroke is half outside the path
    const qreal m = rim / 2;
    if (look.animated) MovingParts::Note(p, path.boundingRect().adjusted(-m, -m, m, m));
    // the player's colours (deep = their dark tone), or the game's steel blue (Classic)
    const QColor you = look.classic ? t.selectionRim : t.you;
    const QColor light = look.classic ? t.selectionPale : t.youLight;
    const QColor deep = look.classic ? t.selectionDeep : t.youDark;
    const QRectF b = path.boundingRect();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    if (glow)   // a soft glow behind (CSS: inset -6, blur 10, 0.45): widening faint strokes
        for (int i = 5; i >= 1; i--)
        {
            QColor g = you;
            g.setAlphaF(0.07);
            p.setPen(QPen(g, rim + rim * 2.2 * i, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(path);
        }
    // one turn every 2.4 s (CSS conic-gradient from --a, clockwise; Qt's conical runs the other way)
    // (still: white at the top right, as STYLE.md's 285°)
    const qreal angle = look.animated ? 165 - std::fmod(now, 2400.0) / 2400.0 * 360 : 165;
    QConicalGradient g(b.center(), angle);
    const QColor stops[7] = {you, light, Qt::white, light, you, deep, you};
    for (int i = 0; i < 7; i++) g.setColorAt(1.0 - i / 6.0, stops[i]);   // (reversed: clockwise like the CSS)
    p.setPen(QPen(QBrush(g), rim, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(path);
    p.restore();
}

QLinearGradient SelectionFill(const QRectF& r, const Theme& t)
{
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    if (Selection().classic) { g.setColorAt(0, t.selection); g.setColorAt(1, t.selectionDeep); }
    else
    {
        auto mixc = [](const QColor& a, const QColor& b, qreal k) {
            return QColor::fromRgbF(a.redF() * k + b.redF() * (1 - k), a.greenF() * k + b.greenF() * (1 - k), a.blueF() * k + b.blueF() * (1 - k));
        };
        g.setColorAt(0, mixc(t.you, QColor(0x2b, 0x2b, 0x2b), 0.30));
        g.setColorAt(1, mixc(t.youDark, QColor(0x1a, 0x1a, 0x1a), 0.45));
    }
    return g;
}

static QLinearGradient youLine(const QRectF& r, const Theme& t)
{
    QLinearGradient g(r.topLeft(), r.topRight());
    g.setColorAt(0, t.frameTop[0]);
    g.setColorAt(0.45, t.frameTop[1]);
    g.setColorAt(1, t.frameTop[2]);
    return g;
}

static QLinearGradient focusLine(const QRectF& r, const Theme& t)
{
    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0, t.focus[0]);
    g.setColorAt(1, t.focus[1]);
    return g;
}

QRectF Canvas::fromRight(qreal right, qreal top, qreal w, qreal h) const
{
    const QRectF& edge = phone ? safe : area;
    return QRectF(edge.right() - (right + w) * k, edge.top() + top * k, w * k, h * k);
}

Canvas MakeCanvas(int winW, int winH, bool phone)
{
    Canvas c;
    c.phone = phone;
    c.screen = QRectF(0, 0, winW, winH);
    if (phone)
    {
        // the safe rect = the design's panel (1200 x 544 + extra height); the frame round it gets
        // the gutters, so every page's 64 / 16-unit margins fall on the cutout / corners / edge
        c.window = TouchControls::FullArea(winW, winH);
        c.safe = TouchControls::ContentArea(winW, winH);
        c.k = std::max<qreal>(0.1, std::min(c.safe.width() / 1200.0, c.safe.height() / 544.0));
        // (the design's gutters: 64 units on the left, 16 on the right / top / bottom: panel
        // 64..1264 of 1280; a safe rect wider than the design centres the page in it)
        c.area = QRectF(0, 0, c.safe.width() + 80 * c.k, c.safe.height() + 32 * c.k);
        c.area.moveCenter(c.safe.center() + QPointF(-24 * c.k, 0));
        return c;
    }
    c.area = QRectF(0, 0, winW, winH);
    c.window = c.area;
    {
        // a smaller menu: the same design in a box `size` of the window, centred (pages stay cards)
        c.size = MenuSize();
        if (c.size < 1)
        {
            const QPointF mid = c.area.center();
            c.area = QRectF(0, 0, c.area.width() * c.size, c.area.height() * c.size);
            c.area.moveCenter(mid);
        }
    }
    c.k = std::max<qreal>(0.1, std::min(c.area.width() / 1024.0, c.area.height() / 576.0));
    c.safe = c.area;
    return c;
}

// the canvas at full size (the X menu at 1 while the pages are smaller)
static Canvas MakeCanvasFull(const Canvas& c)
{
    Canvas x = c;
    x.area = c.window;
    x.size = 1;
    x.k = std::max<qreal>(0.1, std::min(c.window.width() / 1024.0, c.window.height() / 576.0));
    x.safe = x.area;
    return x;
}

qreal MenuSize()
{
    static const qreal size = [] {
        const QByteArray v = qgetenv("IRON_MENU_SCALE");
        bool ok = false;
        const double d = v.toDouble(&ok);
        // the lead's pick (2026-12-03): every page 0.8 on the desk, at 720p and 1080p alike
        return ok ? std::clamp(d, 0.5, 1.0) : 0.8;
    }();
    return size;
}

qreal XMenuSize()
{
    static const qreal size = [] {
        const QByteArray v = qgetenv("IRON_MENU_XSCALE");
        bool ok = false;
        const double d = v.toDouble(&ok);
        // the lead's pick (2026-12-03): the X menu 0.9, a little bigger than the pages
        return ok ? std::clamp(d, 0.5, 1.0) : 0.9;
    }();
    return size;
}

Canvas XMenuCanvas(const Canvas& c)
{
    if (c.phone) return c;
    const qreal s = XMenuSize();
    if (s >= 1) return c.size >= 1 ? c : MakeCanvasFull(c);
    // centred (the lead's pick, 2026-12-03: full height "doesn't look right"); IRON_MENU_XMENU=full = the old look
    static const bool full = qgetenv("IRON_MENU_XMENU").startsWith("full");
    Canvas x = c;
    x.size = s;
    const qreal h = c.window.height() * s;
    // right edge on the window's; the design's height at size s, centred up and down
    x.area = full ? c.window : QRectF(c.window.left(), c.window.top() + (c.window.height() - h) / 2, c.window.width(), h);
    x.k = std::max<qreal>(0.1, std::min(c.window.width() * s / 1024.0, c.window.height() * s / 576.0));
    x.safe = x.area;
    return x;
}

static qreal EnvReal(const char* name, qreal def, qreal lo, qreal hi)
{
    bool ok = false;
    const double d = qgetenv(name).toDouble(&ok);
    return ok ? std::clamp<qreal>(d, lo, hi) : def;
}
// (theme tokens: the phone's text, 2026-12-03)
qreal PhoneTextScale() { static const qreal v = EnvReal("IRON_PHONE_TEXT_SCALE", 1.2, 0.5, 3); return v; }
qreal PhoneTextMin() { static const qreal v = EnvReal("IRON_PHONE_TEXT_MIN", 12, 4, 40); return v; }

int FontPx(const Canvas& c, qreal px)
{
    if (!c.phone) return std::max(1, int(px * c.k + 0.5));
    return std::max(int(PhoneTextMin() + 0.5), int(px * c.k * PhoneTextScale() + 0.5));
}

void Font(QPainter& p, const Canvas& c, qreal px)
{
    QFont f = p.font();
    SetGameFont(f, FontPx(c, px));
    p.setFont(f);
}

void Text(QPainter& p, const QRectF& r, int flags, const QString& s, const QColor& colour)
{
    p.setPen(colour);
    // wrapped text taller than its box (bigger text on a phone): whole lines only, the last one
    // ending in "..." (it was cut through the middle of a line, 2026-12-03)
    if ((flags & Qt::TextWordWrap) && r.height() > 0 && r.width() > 0)
    {
        const QFontMetricsF fm(p.font());
        if (fm.boundingRect(r, flags, s).height() > r.height() + 1)
        {
            const int fit = std::max(1, int((r.height() + fm.leading()) / fm.lineSpacing()));
            QTextLayout lay(QString(s).replace('\n', QChar::LineSeparator), p.font());   // (it breaks at no other)
            lay.beginLayout();
            QStringList lines;
            int restAt = -1;
            for (QTextLine line = lay.createLine(); line.isValid(); line = lay.createLine())
            {
                line.setLineWidth(r.width());
                if (int(lines.size()) == fit - 1) { restAt = line.textStart(); break; }
                lines << s.mid(line.textStart(), line.textLength()).trimmed();
            }
            lay.endLayout();
            if (restAt >= 0)
                lines << fm.elidedText(s.mid(restAt).simplified(), Qt::ElideRight, r.width());
            p.drawText(r, flags & ~Qt::TextWordWrap, lines.join('\n'));
            return;
        }
    }
    p.drawText(r, flags, s);
}

// The surface's faint texture (the lead's sample: #1a1c24 / #242834 specks on #1a1c25): a fixed
// 64 x 64 tile of single window pixels, ~3 % of them a lighter speck, ~3 % a darker one; made once
static const QImage& Speckle(const Theme& t)
{
    static QImage img;
    static QRgb made = 0;
    if (img.isNull() || made != t.surface.rgb())
    {
        img = QImage(64, 64, QImage::Format_ARGB32_Premultiplied);
        img.fill(0);
        u32 seed = 0x2b7e1516;
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
        QColor light = t.surfaceRaised, dark = mix(t.surface, QColor(0, 0, 0), 0.1);
        light.setAlpha(150);
        dark.setAlpha(150);
        for (int y = 0; y < 64; y++)
            for (int x = 0; x < 64; x++)
            {
                const u32 v = rnd() % 1000;
                if (v < 30) img.setPixelColor(x, y, light);
                else if (v < 60) img.setPixelColor(x, y, dark);
            }
        made = t.surface.rgb();
    }
    return img;
}

// The page frame as it is drawn (STYLE.md "Panel"): a phone page's bleed, the shadow, the ring,
// the fill and its speckle, the top line, the border. About ten antialiased fills the panel's
// size: 64-70% of a whole menu page's paint (Mac, 3200 x 1514, 2026-12-20, card fnv34toe), so
// Panel draws it through a kept picture (MenuPictures.h).
static void PanelDirect(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, bool bleed)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    // a phone's full page: the window round it (the cutout's band, the corners, the gutters) in
    // the page's own dark, so the page reads as the whole screen, not a card beside an empty strip
    if (bleed)
    {
        QColor bleedColour = mix(t.surface, QColor(0, 0, 0), 0.45);
        bleedColour.setAlpha(242);
        QPainterPath out;
        out.addRect(c.screen);
        QPainterPath in;
        in.addRoundedRect(r, c.u(20), c.u(20));
        p.fillPath(out.subtracted(in), bleedColour);
    }
    const qreal rad = c.u(20);
    // shadow towards the map (STYLE.md: 0 0 0 3px Bg, -12px 0 40px rgba(0,0,0,.5))
    for (int i = 6; i >= 1; i--)
    {
        QPainterPath sh;
        const qreal g = c.u(6.0 * i);
        sh.addRoundedRect(r.adjusted(-g - c.u(12) * i / 6.0, -g * 0.5, g * 0.2, g * 0.5), rad + g, rad + g);
        p.fillPath(sh, QColor(0, 0, 0, 14));
    }
    QPainterPath ring;
    ring.addRoundedRect(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), rad + c.u(3), rad + c.u(3));
    p.fillPath(ring, Duo::Bg);
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    QColor fill = t.surface;
    fill.setAlphaF(0.96);
    p.fillPath(path, fill);
    p.fillPath(path, QBrush(Speckle(t)));   // the faint texture of the lead's sample
    p.setClipPath(path);
    p.fillRect(QRectF(r.x(), r.y(), r.width(), c.u(4)), youLine(r, t));
    p.setClipping(false);
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    p.restore();
}

// A kept picture's key (MenuPictures.h) holds everything Panel / Tile read: the caller's own
// numbers, the whole theme and canvas (their addKey, beside their fields in MenuScreens.h: every
// field, not the ones read today, so a drawing that starts reading another can't show a stale
// picture) and the selection's look. The static_asserts catch a new colour / rect / number left
// out of addKey (not a new bool or char: it may fit in the padding);
// IRON_MENU_PICTURES_CHECK=1 checks every copy against drawing it again (tools/debug/menu_pictures.py).
static constexpr int ThemeColours = 6 + 3 + 2 + 6 + 3 * AccentCount + 3 + 4;
static_assert(sizeof(Theme) == ThemeColours * sizeof(QColor) + alignof(Theme), "Theme changed: add the new field to Theme::addKey");
static_assert(sizeof(Canvas) == 18 * sizeof(qreal) + alignof(Canvas), "Canvas changed: add the new field to Canvas::addKey");

void Theme::addKey(std::vector<qreal>& key) const
{
    auto colours = [&](std::initializer_list<QColor> cs) {   // (16 bits a channel, as two exact numbers)
        for (const QColor& q : cs) { const quint64 v = q.rgba64(); key.insert(key.end(), {qreal(v >> 32), qreal(v & 0xffffffffu)}); }
    };
    colours({surface, surfaceBand, surfaceRaised, surfaceHigh, frame, edge});
    colours({frameTop[0], frameTop[1], frameTop[2], focus[0], focus[1]});
    colours({selection, title, text, textDim, onAccent, primary});
    for (int a = 0; a < AccentCount; a++) colours({accents[a], accentDark[a], accentPale[a]});
    colours({selectionDeep, selectionRim, selectionPale, you, youText, youLight, youDark});
    key.push_back(qreal(rosa));
}

void Canvas::addKey(std::vector<qreal>& key) const
{
    key.push_back(k);
    for (const QRectF& r : {area, window, safe, screen}) key.insert(key.end(), {r.x(), r.y(), r.width(), r.height()});
    key.insert(key.end(), {size, qreal(phone), qreal(viewers)});
}

static std::vector<qreal> PictureKey(const Canvas& c, const Theme& t, std::initializer_list<qreal> own)
{
    std::vector<qreal> key(own);
    key.reserve(key.size() + 20 + 2 * ThemeColours + 2);
    c.addKey(key);
    t.addKey(key);
    key.push_back(qreal(Selection().classic));   // (SelectionFill, the glow's colour)
    return key;
}

void Panel(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t)
{
    const bool bleed = c.phone && !c.screen.isEmpty() && r.width() >= c.safe.width() * 0.85 && r.height() >= c.safe.height() * 0.85;
    // what PanelDirect touches: the shadow reaches 48 units left, 18 up and down and 7.2 right of
    // r, the ring 3, the border 1, antialiasing a pixel more; a phone page's bleed the screen
    QRectF bounds = r.adjusted(-c.u(48) - 2, -c.u(18) - 2, c.u(8) + 2, c.u(18) + 2);
    if (bleed) bounds |= c.screen;
    const std::vector<qreal> key = PictureKey(c, t, {r.x(), r.y(), r.width(), r.height(), qreal(bleed)});
    MenuPictures::Draw(p, bounds & c.screen, key, [&](QPainter& q) { PanelDirect(q, c, r, t, bleed); });
}

void Dim(QPainter& p, const Canvas& c, qreal amount)
{
    Shade(p, c.screen, amount);
}

void Shade(QPainter& p, const QRectF& r, qreal amount)
{
    p.fillRect(r, QColor(10, 12, 18, int(255 * amount)));
}

void Focus(QPainter& p, const Canvas& c, const QRectF& r, qreal radius, const Theme& t)
{
    const qreal out = c.u(4);
    QPainterPath path;
    path.addRoundedRect(r.adjusted(-out, -out, out, out), radius + out, radius + out);
    DrawSelection(p, path, std::max<qreal>(1.5, c.u(4)), t, false);
}

// Tile's look without the selection's turning rim (that one moves: Tile draws it after, directly)
static void TileBase(QPainter& p, const Canvas& c, const QRectF& r, qreal radius, const Theme& t, bool enabled, bool selected)
{
    // Black 2's X menu tile (STYLE.md "X menu tiles") in the navy charcoal (#313746 -> #242834 ->
    // #20242f) with the #373d4e rim; selected = the game's steel blue (#215a7b -> #103952, rim #73adff, a glow)
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    if (selected && enabled)   // the glow behind (DrawSelection's, under the tile)
    {
        p.save();
        p.setOpacity(p.opacity() * 0.9);
        const QColor you = Selection().classic ? t.selectionRim : t.you;
        for (int i = 5; i >= 1; i--)
        {
            QColor gl = you;
            gl.setAlphaF(0.07);
            QPainterPath gp;
            const qreal e = c.u(2.2) * i;
            gp.addRoundedRect(r.adjusted(-e, -e, e, e), radius + e, radius + e);
            p.fillPath(gp, gl);
        }
        p.restore();
    }
    QPainterPath edge;
    edge.addRoundedRect(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), radius + c.u(3), radius + c.u(3));
    p.fillPath(edge, t.edge);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    if (selected && enabled) g = SelectionFill(r, t);
    else if (enabled) { g.setColorAt(0, t.surfaceHigh); g.setColorAt(0.55, t.surfaceRaised); g.setColorAt(1, t.surfaceBand); }
    else { g.setColorAt(0, t.surfaceBand); g.setColorAt(1, mix(t.surfaceBand, t.surface, 0.6)); }
    p.fillPath(path, g);
    if (!(selected && enabled))
    {
        const QColor rim = enabled ? t.frame : mix(t.frame, t.surface, 0.5);
        p.setPen(QPen(rim, std::max<qreal>(1, c.u(3))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    p.restore();
}

void Tile(QPainter& p, const Canvas& c, const QRectF& r, qreal radius, const Theme& t, bool enabled, bool selected)
{
    // what TileBase touches: the glow 11 units round r, the edge 3, the rim 1.5, antialiasing a
    // pixel more
    const QRectF bounds = r.adjusted(-c.u(11) - 2, -c.u(11) - 2, c.u(11) + 2, c.u(11) + 2);
    const bool lit = selected && enabled;
    const std::vector<qreal> key = PictureKey(c, t, {r.x(), r.y(), r.width(), r.height(), radius, qreal(enabled), qreal(lit)});
    MenuPictures::Draw(p, bounds, key, [&](QPainter& q) { TileBase(q, c, r, radius, t, enabled, selected); });
    if (lit)
    {
        QPainterPath path;
        path.addRoundedRect(r, radius, radius);
        DrawSelection(p, path, std::max<qreal>(1, c.u(3)), t, false);
    }
}

void Badge(QPainter& p, const Canvas& c, const QRectF& r, const QColor& accent, const QColor& dark, bool selected, const QColor& pale)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(r, c.u(10), c.u(10));
    if (dark.isValid())   // the X menu's icon: its dark colour inside, its bright line; pale when selected
    {
        const QColor line = selected && pale.isValid() ? pale : accent;
        p.fillPath(path, selected ? mix(dark, QColor(0x10, 0x39, 0x52), 0.35) : dark);
        p.setPen(QPen(line, std::max<qreal>(1, c.u(3))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        // a small mark in the bright colour (the mock-ups' placeholder for the game's icon)
        const QRectF m = r.adjusted(r.width() * 0.32, r.height() * 0.32, -r.width() * 0.32, -r.height() * 0.32);
        QPainterPath mp;
        mp.addRoundedRect(m, c.u(2), c.u(2));
        p.fillPath(mp, line);
        p.restore();
        return;
    }
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, mix(Duo::Card2, accent, 0.55));
    g.setColorAt(1, mix(Duo::Card, accent, 0.32));
    p.fillPath(path, g);
    p.setPen(QPen(accent.lighter(125), std::max<qreal>(1, c.u(2))));
    p.drawPath(path);
    p.restore();
}

void Flat(QPainter& p, const Canvas& c, const QRectF& r, qreal radius, const Theme& t, bool pressed)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    p.fillPath(path, pressed ? Duo::Card2 : t.surfaceRaised);
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.drawPath(path);
    p.restore();
}

void Strip(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, const QString& text)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(r, c.u(14), c.u(14));
    p.fillPath(path, t.surfaceRaised);
    Font(p, c, 16);
    Text(p, r.adjusted(c.u(14), c.u(6), -c.u(14), -c.u(6)), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, text, t.text);
    p.restore();
}
}  // namespace MenuStyle

// ---- RAM -----------------------------------------------------------------------------------------
static u32 mrd32(NDS* nds, u32 a) { u32 v; std::memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 4); return v; }
static u16 mrd16(NDS* nds, u32 a) { u16 v; std::memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 2); return v; }

u8 MenuReader::rd8(u32 addr) const { return ram(addr) ? nds->MainRAM[addr & nds->MainRAMMask] : 0; }
u16 MenuReader::rd16(u32 addr) const { return ram(addr) ? mrd16(nds, addr) : 0; }
u32 MenuReader::rd32(u32 addr) const { return ram(addr) ? mrd32(nds, addr) : 0; }
void MenuReader::read(u32 addr, void* out, int len) const
{
    u8* o = (u8*)out;
    for (int i = 0; i < len; i++) o[i] = rd8(addr + u32(i));
}

QString MenuReader::name(u32 addr, int max) const
{
    std::array<u16, 21> units{};   // (up to 20 units, a box name's length; no allocation each frame)
    max = std::clamp(max, 0, int(units.size()) - 1);
    read(addr, units.data(), 2 * max);
    return GameData::Name(units.data(), max);
}

std::vector<MenuScreenInfo>& MenuRegistry()
{
    static std::vector<MenuScreenInfo> list;   // (a function's static: ready before any registrar runs)
    return list;
}

// ---- the framework ---------------------------------------------------------------------------
MenuScreens::MenuScreens(StatsTrip& trip) : trip(trip)
{
    // a test window may turn our screens off (the game's own menus: the fallback, checked by
    // tools/debug/menus.py); the player's setting is Duotone.MenuScreens (AppShell)
    if (qEnvironmentVariableIsSet("IRON_NO_MENUS")) enabled = false;
    if (qgetenv("IRON_MENU_PAN") == "0") panOn = false;
    themeNow = themeShown = MenuStyle::ForPlayer(false);
}

KeyBindings::Hint MenuHost::controlHint(int action) { return shell() ? shell()->controlHint(action) : KeyBindings::Hint(); }

// ---- the X menu beside the player (docs/MENUS.md "The X menu beside the player") -------------
// The list slides in from the right (320 ms, ease out) when the X menu comes up and out (260 ms,
// ease in-out) when it closes, Save is chosen or another screen of ours takes over; the camera
// pans with it (fieldPan) so the player stands in the middle of the space left of the list. Real
// time (both threads read it): the slide and the pan agree at any emulation speed.
void MenuScreens::setListRect(const QRectF& r, qreal areaLeft)
{
    // the top screen's left / right edges in the window; the player (the middle of the DS's
    // picture) should stand in the middle of what's left of the list: that many half-widths left
    if (!topShown || r.isEmpty()) { panTarget = 0; return; }
    const qreal x0 = topXf.map(QPointF(0, 96)).x(), x1 = topXf.map(QPointF(256, 96)).x();
    const qreal w = x1 - x0;
    if (w < 16) { panTarget = 0; return; }
    const qreal left = std::max(x0, areaLeft), want = (left + std::min(r.left(), x1)) / 2;
    panTarget = float(std::clamp<qreal>(2 * (want - (x0 + x1) / 2) / w, -0.6, 0));
}

QPointF MenuScreens::fieldPan() const
{
    if (!panOn || !enabled) return {};
    const auto still = [](qreal v) { return v > 0.0005 ? v : 0; };
    // (a share of the whole height is twice that many half-heights)
    return {still(slide.value()) * panTarget, 2 * still(drop.value())};
}

bool MenuScreens::playerHead(QPointF& at, qreal& dsPx) const
{
    if (!topShown) return false;
    // (the co-op name tag's mapping, AppShell::paintCoop: the player's head at DS (127.5, 72.5);
    // the pan moves the whole picture by pan half-widths = pan x 128 DS pixels, half-heights = 96)
    // the game's camera projected (projectPlayer); else the outdoor camera's fixed place
    // (eased: easeShown, every emulated frame)
    at = topXf.map(QPointF(shownHeadX + 128.0 * appliedPan.x(), shownHeadY + 96.0 * appliedPan.y()));
    dsPx = topXf.map(QLineF(0, 0, 0, 192)).length() / 192.0;
    // a picture of another size (a screenshot / recording painted at w x h): the window's place
    // scaled to it (the top screen fills the same share of either)
    if (realW > 0 && realH > 0 && (paintW != realW || paintH != realH))
    {
        const qreal sx = qreal(paintW) / realW, sy = qreal(paintH) / realH;
        at = QPointF(at.x() * sx, at.y() * sy);
        dsPx *= sy;
    }
    at = QPointF(std::round(at.x()), std::round(at.y()));   // (whole pixels: never a sub-pixel shimmer)
    return true;
}

void MenuScreens::projectPlayer(NDS* nds, u32 playerState)
{
    // GFL's 3D system (pointer at 0x2141924; GFL_G3D_CAMERA_Switching 0x204A638 copies the camera
    // in): +0x1C projection kind (0 perspective), +0x20 fovy sin, +0x24 fovy cos, +0x28 aspect
    // (the game's 4:3: our widescreen hook widens it inside MAT4_SetPerspective), +0x5C eye,
    // +0x68 up, +0x74 target (fx32 vectors). The player = player state +4 / +8 / +0xC (fx32 x,
    // height, z: the feet). Head = 2.25 tiles (36 units) above the feet: on the outdoor camera
    // that lands on the co-op name tag's fixed DS (127.5, 72.5).
    // (the GUI thread reads these while painting: nothing is cleared before the result is known)
    // Some frames end with another camera switched last (an orthographic one: kind != 0), which
    // made the bubble swap between this and the fixed place every frame or two (jitter on the phone,
    // 2026-12-03): the last good place is kept for up to 30 frames without a reading
    // A reading that fails while the player hasn't moved keeps the last place for good (the bedroom:
    // indoors another perspective camera is switched last on many frames, and with the X menu up
    // every frame: after 30 the fixed place took over, a jump when the room's camera isn't over the
    // player); a player who moved has 30 frames to be read again.
    u32 feetRaw[3] = {0, 0, 0};
    if (MenuReader::ram(playerState))
        for (int i = 0; i < 3; i++) feetRaw[i] = mrd32(nds, playerState + 4 + 4 * i);
    if (fillProjection(nds, playerState)) { projMiss = 0; std::memcpy(projFeetRaw, feetRaw, sizeof feetRaw); }
    else if (projOk && std::memcmp(projFeetRaw, feetRaw, sizeof feetRaw) == 0) projMiss = 0;
    else if (++projMiss > 30) projOk = false;
    easeShown();
}

void MenuScreens::easeShown()
{
    // where the bubble goes (DS pixels, pan left out): the projection, else the fixed place
    const float hx = projOk ? projHeadX : 127.5f, hy = projOk ? projHeadY : 72.5f;
    projUnknown = projOk ? 0 : std::min(projUnknown + 1, 1000);
    if (std::abs(appliedPan.x()) < 1e-4 && !drop.moving()) panStill = std::min(panStill + 1, 1000);
    else panStill = 0;
    if (!shownValid)
    {
        // nothing drawn yet: the first place known (or the fixed one once waited for) at once
        if (!projOk && projUnknown < 20) return;
        shownHeadX = hx; shownHeadY = hy;
        shownValid = true;
        shownFromProj = projOk;
        std::memcpy(shownFeetRaw, projFeetRaw, sizeof shownFeetRaw);
        return;
    }
    // locked while the player stands still: the place moves only when their feet do (real
    // movement), or when the fixed place it fell back on gets a real reading
    if (projOk && !shownFromProj) shownFromProj = true;
    else if (std::memcmp(shownFeetRaw, projFeetRaw, sizeof shownFeetRaw) == 0 && !easing) return;
    std::memcpy(shownFeetRaw, projFeetRaw, sizeof shownFeetRaw);
    // a pixel or two follows at once (walking, a hop); more eases over ~4 frames (never a snap)
    auto ease = [](float& v, float to) {
        const float d = to - v;
        v = std::abs(d) <= 2.f ? to : v + d * 0.3f;
    };
    ease(shownHeadX, hx); ease(shownHeadY, hy);
    easing = shownHeadX != hx || shownHeadY != hy;   // (finish the glide)
}

bool MenuScreens::playerSteady() const
{
    // the pan back at rest and the map as low as it goes for 6 frames (the picture's lag behind a written pan: 2-3 frames) and
    // the place known. (The map may have set off since the frames were counted: updateSlide)
    return shownValid && panStill >= 6 && !drop.moving();
}

bool MenuScreens::fillProjection(NDS* nds, u32 playerState)
{
    if (!MenuReader::ram(playerState)) return false;
    const u32 g = mrd32(nds, 0x2141924);
    if (!MenuReader::ram(g)) return false;
    projKindSeen = mrd32(nds, g + 0x1C);
    if (projKindSeen != 0) return false;
    auto fx = [&](u32 a) { return double(s32(mrd32(nds, a))) / 4096.0; };
    struct V { double x, y, z; };
    auto vec = [&](u32 a) { return V{fx(a), fx(a + 4), fx(a + 8)}; };
    auto sub = [](V a, V b) { return V{a.x - b.x, a.y - b.y, a.z - b.z}; };
    auto dot = [](V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    auto cross = [](V a, V b) { return V{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; };
    auto norm = [&](V a) { const double l = std::sqrt(dot(a, a)); return l > 1e-9 ? V{a.x / l, a.y / l, a.z / l} : V{0, 0, 0}; };
    const double fs = fx(g + 0x20), fc = fx(g + 0x24), asp = fx(g + 0x28);
    if (fs <= 0 || asp <= 0) return false;
    const V eye = vec(g + 0x5C), up = vec(g + 0x68), at = vec(g + 0x74);
    const V zv = norm(sub(eye, at)), xv = norm(cross(up, zv)), yv = cross(zv, xv);
    if (dot(xv, xv) < 0.5) return false;
    // our widescreen hook: aspect x shown / (4/3) on the top screen; upright windows move the view
    // down instead (not handled: the fixed place)
    if (topAspect > 0 && topAspect < 4.0f / 3.0f - 0.01f) return false;
    const double wide = asp * (topAspect > 0 ? topAspect / (4.0 / 3.0) : 1.0), cot = fc / fs;
    const V feet = vec(playerState + 4);
    // the field's camera looks at the player (outdoors right at them, indoors within a few tiles);
    // a camera whose target is far off is another one's (a frame that ended with it switched last
    // gave a slightly different place: the bubble wobbled now and then while saving in a Center,
    // the lead, 2026-12-03)
    {
        const double dx = at.x - feet.x, dz = at.z - feet.z;
        projCamDist = float(std::sqrt(dx * dx + dz * dz));
        if (projCamDist > 160.0) return false;   // (10 tiles)
    }
    auto proj = [&](V p, float& dx, float& dy) {
        const V d = sub(p, eye);
        const double vx = dot(d, xv), vy = dot(d, yv), vz = dot(d, zv);
        if (vz > -1e-3) return false;
        dx = float(128.0 + 128.0 * (vx * cot / wide) / -vz);
        dy = float(96.0 - 96.0 * (vy * cot) / -vz);
        return true;
    };
    float hx, hy, fxp, fyp;
    if (!proj(V{feet.x, feet.y + 36.0, feet.z}, hx, hy) || !proj(feet, fxp, fyp)) return false;
    if (hx < -64 || hx > 320 || hy < -64 || hy > 256) return false;
    projHeadX = hx; projHeadY = hy; projFeetX = fxp; projFeetY = fyp;
    projOk = true;
    return true;
}

bool MenuScreens::ghostShown() const
{
    // the X menu's list sliding out: after it closed, or under the Save bubble it gave way to
    if (!xmenu || slide.value() < 0.002) return false;
    if (shown()) return screen != xmenu && screenId == 70;
    return true;
}

bool MenuScreens::fieldMenuUp() const
{
    if (!enabled) return false;
    if (shown() && (screenId == 1 || screenId == 70) && !local) return true;
    return ghostShown() || closeHold > 0;
}

bool MenuScreens::fieldPageUp() const
{
    if (!enabled || !screen || local || gameScreenUp || !(shown() || closeHold > 0)) return false;
    return screenId == 10 || screenId == 30 || screenId == 50 || screenId == 60 || screenId == 80;
}

MenuScreens::~MenuScreens() = default;

void MenuScreens::load(const std::string& dir) { romDir = dir; fontDir = dir + "/../assets"; }

bool MenuScreens::phone() const
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    return true;
#else
    static const bool on = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return on;
#endif
}

// the mailbox's layout and numbers: IronMailbox::Menu (IRONMENU_reader.h, from src/mailboxes/IRONMENU.json)
using namespace IronMailbox::Menu;
static u16 le16(const u8* p) { return p[0] | p[1] << 8; }
static u32 le32(const u8* p) { return p[0] | p[1] << 8 | p[2] << 16 | u32(p[3]) << 24; }

u32 MenuScreens::findBox(NDS* nds)
{
    // the module is in RAM from power-on (PMC loads every DLL); its data says `self` once it has
    // run. Several copies may lie about (an overlay's old load): the live one points at itself.
    const u8* ram = nds->MainRAM;
    const u32 size = nds->MainRAMMask + 1;
    u32 found = 0;
    for (u32 i = 0; i + Size <= size; i += 4)
    {
        if (ram[i] != 'I' || std::memcmp(ram + i, Magic, 8) != 0) continue;
        const u32 ver = le32(ram + i + OffVersion), self = le32(ram + i + OffSelf);
        if (ver != Version)   // (a game and an app of different releases: the game's own screens show)
        {
            IronDebug::MailboxRefused(Magic, ver, Version);
            continue;
        }
        const u32 addr = 0x02000000 + i;
        if (self == addr) return addr;
        if (!found) found = addr;   // (not run yet: keep it, the X press will make it live)
    }
    return found;
}

bool MenuScreens::readBox(NDS* nds, u8* out)
{
    for (u32 i = 0; i < Size; i++) out[i] = nds->MainRAM[(box + i) & nds->MainRAMMask];
    return std::memcmp(out, Magic, 8) == 0 && le32(out + OffVersion) == Version;
}

void MenuScreens::write32(NDS* nds, u32 off, u32 v) { std::memcpy(&nds->MainRAM[(box + off) & nds->MainRAMMask], &v, 4); }
void MenuScreens::write16(NDS* nds, u32 off, u16 v) { std::memcpy(&nds->MainRAM[(box + off) & nds->MainRAMMask], &v, 2); }

Menu* MenuScreens::screenFor(u16 id)
{
    for (auto& [sid, s] : screens) if (sid == id) return s.get();
    for (const MenuScreenInfo& info : MenuRegistry())
        if (info.id == id)
        {
            screens.emplace_back(id, std::unique_ptr<Menu>(info.make()));
            return screens.back().second.get();
        }
    return nullptr;
}

bool MenuScreens::openLocal(u16 id)
{
    if (phase != Hidden || gameScreenUp) return false;
    Menu* s = screenFor(id);
    if (!s) return false;
    screen = s;
    screenId = id;
    local = true;
    phase = Shown;
    endPending();
    padRepeat.swallow();   // (the buttons that opened it aren't presses on it)
    s->opened();
    ver++;
    return true;
}

void MenuScreens::closeLocal()
{
    if (!local) return;
    const std::vector<Menu*> before = drawnNow();
    under.clear();
    local = false;
    phase = Hidden;
    dropTouch();
    screen = nullptr;
    ver++;
    tellHidden(before);
}

bool MenuScreens::openOver(u16 id)
{
    if (!shown() || under.size() >= 4) return false;
    Menu* s = screenFor(id);
    if (!s || s == screen) return false;
    for (const auto& u : under) if (u.first == s) return false;
    under.emplace_back(screen, screenId);
    screen = s;
    screenId = id;
    padRepeat.swallow();   // (the buttons that opened it aren't presses on it)
    dropTouch();
    s->opened();
    ver++;
    return true;
}

void MenuScreens::closeOver()
{
    if (under.empty()) return;
    const std::vector<Menu*> before = drawnNow();
    screen = under.back().first;
    screenId = under.back().second;
    under.pop_back();
    padRepeat.swallow();
    dropTouch();
    ver++;
    tellHidden(before);
    if (screen) screen->uncovered(*this);   // (it may answer the game now: under is the rest)
}

void MenuScreens::answer(u16 cmd, u32 a0, u32 a1, u32 a2)
{
    if (!under.empty()) { if (cmd == CmdClose) closeOver(); return; }   // (a page over a screen: only it closes)
    if (local)   // (our own page: nothing of the game to answer)
    {
        if (cmd != CmdClose) return;
        if (gameScreenNext) touchWant = +1;   // (it closed for the game's own touch screen: the C-Gear's)
        gameScreenNext = false;
        closeLocal();
        return;
    }
    if (pending.heard) return;   // (an errand is with the game: the verdict to come is its)
    if (!screen || !screen->keepWhileWaiting()) dropTouch();   // (a finger's press ends with the answer; the PC and Save stay up while the game works, and a Pokemon dragged there stays in hand)
    pending = {true, cmd, {a0, a1, a2}, {}};
    ver++;
}

bool MenuScreens::xmenuAsks() const
{
    return phase == Shown && screenId == ScreenXMenu && !local && under.empty() && !pending.on;
}

bool MenuScreens::errand(u16 cmd, u32 a0, std::function<void(bool)> heard)
{
    if (!xmenuAsks()) return false;
    pending = {true, cmd, {a0}, std::move(heard)};
    ver++;
    return true;
}

void MenuScreens::endPending(bool done)
{
    // (cleared first: `heard` may send the next one)
    if (const Pending ended = std::exchange(pending, {}); ended.heard) ended.heard(done);
}

void MenuScreens::askAgain(NDS* nds)
{
    asks.sent = 0;
    write32(nds, OffAnswer, 0);
    write32(nds, OffDone, 0);
}

void MenuScreens::flushRamWrites(NDS* nds)
{
    for (const auto& [addr, bytes] : ramWrites)
        if (MenuReader::ram(addr) && MenuReader::ram(addr + u32(bytes.size()) - 1))
            for (size_t i = 0; i < bytes.size(); i++) nds->MainRAM[(addr + i) & nds->MainRAMMask] = bytes[i];
    ramWrites.clear();
}

QJsonObject MenuScreens::storeHead()
{
    return keeper ? keeper->pcHead(ndsNow) : QJsonObject{};
}

QJsonObject MenuScreens::storeView()
{
    return keeper ? keeper->pcView(ndsNow) : QJsonObject{};
}

QByteArray MenuScreens::storeIsland()
{
    return keeper ? keeper->pcIsland() : QByteArray();
}

DuoRomLease* MenuScreens::cartLease()
{
    return cart && ndsNow ? cart->share(ndsNow) : nullptr;
}

std::vector<Menu*> MenuScreens::drawnNow() const
{
    std::vector<Menu*> v;
    if (phase != Hidden && screen) v.push_back(screen);
    for (const auto& u : under) v.push_back(u.first);
    return v;
}

void MenuScreens::tellHidden(const std::vector<Menu*>& before)
{
    const std::vector<Menu*> now = drawnNow();
    for (Menu* m : before)
        if (std::find(now.begin(), now.end(), m) == now.end()) m->hidden();
}

bool MenuScreens::openStoreIsland()
{
    return keeper && keeper->openIsland().isEmpty();
}

QJsonObject MenuScreens::storeObstacle(QPoint tile)
{
    return keeper ? keeper->obstacle(tile.x(), tile.y()) : QJsonObject{};
}

QJsonObject MenuScreens::storeFactory()
{
    return keeper ? keeper->factory() : QJsonObject{};
}

QJsonObject MenuScreens::storeMaterials()
{
    return keeper ? keeper->materials() : QJsonObject{};
}

QJsonObject MenuScreens::storeAway()
{
    return keeper ? keeper->away() : QJsonObject{};
}

void MenuScreens::storeAwaySeen()
{
    if (keeper) keeper->awaySeen();
}

QJsonObject MenuScreens::storeRecommend(const QJsonObject& asked)
{
    return keeper ? keeper->recommend(asked) : QJsonObject{};
}

bool MenuScreens::storeFitTip()
{
    return keeper && keeper->fitTip();
}

int MenuScreens::storeClockStep()
{
    return keeper ? keeper->clockStep() : 0;
}

QByteArray MenuScreens::storeWalks()
{
    return keeper ? keeper->walks() : QByteArray{};
}

QJsonObject MenuScreens::storeChange(const QJsonObject& change)
{
    return keeper ? keeper->pcChange(change) : MenuHost::storeChange(change);
}

// One of the game's events runs on the map: a menu, a script, a save
static bool fieldEventRuns(NDS* nds, u32 playerState)
{
    if (!MenuReader::ram(playerState)) return false;
    const u32 gd = playerState - 0x114, gsys = gd - 0xB0;   // (GameData, the game system: AppShell's touch-screen close reads the same)
    if (le32(&nds->MainRAM[(gsys + 0x1C) & nds->MainRAMMask]) != gd) return false;
    return le32(&nds->MainRAM[(gsys + 0x18) & nds->MainRAMMask]) != 0 || nds->MainRAM[(gsys + 0x35) & nds->MainRAMMask] != 0;
}

bool MenuScreens::update(NDS* nds, bool field, u32 playerState)
{
    // (a screen no longer drawn once this frame is read is told)
    const std::vector<Menu*> before = drawnNow();
    saveStopped = false;
    if (!field) trip.end();
    if (trip.step())   // (the game never took the answer that leads back: the page is the player's again)
    {
        if (pending.on && box) write32(nds, OffAnswer, 0);
        if (box && le16(mb + OffCmd) == CmdPartyStats) write16(nds, OffCmd, CmdPartyLeave);   // (askOverSummary's, never taken)
        endPending();
        asks.sent = 0;
        closeHold = 0;
        ver++;
    }
    const bool changed = updateScreens(nds, field, playerState);
    if (pressed != screen || !shown()) dropTouch();   // (the game changed the page under a finger: lifted later, it is no tap on this one if it comes back)
    trip.setDoor(summaryDoor(field));
    askOverSummary(nds, field);
    tellHidden(before);
    return changed;
}

// The summary's CHANGE: the game asks the party's question while the summary runs. Once: `cmd` shuts the door until
// the game has read it
void MenuScreens::askOverSummary(NDS* nds, bool field)
{
    if (!trip.leaving() || !trip.over()) return;
    if (box && le16(mb + OffCmd) == CmdPartyStats) trip.unread();
    else if (summaryDoor(field).open) write16(nds, OffCmd, CmdPartyStats);
}

StatsTrip::Door MenuScreens::summaryDoor(bool field) const
{
    const bool live = enabled && field && !local && box && le32(mb + OffSelf) == box;
    return live && le16(mb + OffScreen) == ScreenParty && le16(mb + OffState) == StateBusy ? SummaryDoor(mb) : StatsTrip::Door();
}

bool MenuScreens::updateScreens(NDS* nds, bool field, u32 playerState)
{
    const u32 verBefore = ver;
    // (the store's calls read the game through it: only while update() runs)
    struct Now { NDS*& at; ~Now() { at = nullptr; } } now{ndsNow};
    ndsNow = nds;
    if (closedFrames < 1000) closedFrames++;
    // pages over a screen go with it (the game closed it, a battle began)
    if (!under.empty() && (phase != Shown || !field))
    {
        if (phase == Shown) { screen = under.front().first; screenId = under.front().second; }
        under.clear();
        ver++;
    }
    if (local && !field) closeLocal();   // (a battle began under our own page)
    if (!field)
    {
        // (a battle, the title...): nothing of ours; a screen that was up is gone
        if (phase != Hidden) { phase = Hidden; screen = nullptr; ver++; }
        if (gameScreenUp) { gameScreenUp = false; touchWant = -1; }
        cgearOffer = false;
        slide.rest();              // (no list, no pan: a battle began)
        drop.rest();
        shownValid = false;        // (back on the map: the place is read afresh, never eased from before)
        easing = false;
        projOk = false;
        projUnknown = panStill = 0;
        return ver != verBefore;
    }
    projectPlayer(nds, playerState);   // (the Save bubble / ring follow the game's camera)
    // the player's colours (the save's player: info +0x1D, 1 = Rosa)
    if (MenuReader::ram(playerState))
    {
        static const char* sx = getenv("IRON_PANEL_SEX");   // (tests: Rosa's colours, as the battle panel)
        const bool r = sx ? std::atoi(sx) == 1 : nds->MainRAM[(playerState + 0x20 + 0x1D) & nds->MainRAMMask] == 1;
        if (r != rosa || themeNow.rosa != r) { rosa = r; themeNow = themeShown = MenuStyle::ForPlayer(r); ver++; }
        MenuStyle::SetCurrentRosa(r);
    }

    // the C-Gear's page (MenuCGear.cpp) may stand in for the touch screen: the game's C-Gear is
    // what the bottom screen shows and no event runs
    cgearOffer = enabled && MenuCGearAvailable(nds, playerState);
    if (local)   // one of our own pages: it reads what it shows, the game asks nothing
    {
        if (screen && !screen->read(MenuReader(nds, mb + OffData, levelCapNow))) closeLocal();
        else if (screen) screen->tick(*this);
        return ver != verBefore;
    }

    // the mailbox: checked every frame once found, looked for again every 30 frames when lost
    if (box && !readBox(nds, mb)) box = 0;
    if (!box)
    {
        if (--scanWait > 0) return ver != verBefore;
        scanWait = 30;
        box = findBox(nds);
        if (!box || !readBox(nds, mb))
        {
            box = 0;
            if (pending.heard) endPending();
            return ver != verBefore;
        }
    }
    if (le32(mb + OffSelf) != box)   // not live: not run yet, or an old copy (the live one may be elsewhere)
    {
        if (phase != Hidden) { phase = Hidden; ver++; }
        if (pending.heard) endPending();
        if (--scanWait <= 0)
        {
            scanWait = 8;   // (well inside the game's 30-frame attach window after an X press)
            const u32 again = findBox(nds);
            if (again) box = again;
        }
        return ver != verBefore;
    }
    // RAM writes a screen asked for (before any answer that relies on them)
    flushRamWrites(nds);
    const u32 frames = le32(mb + OffFrames);
    stillFrames = frames == lastFrames ? stillFrames + 1 : 0;
    lastFrames = frames;
    const u16 id = le16(mb + OffScreen);
    const u16 st = le16(mb + OffState);
    const u32 ask = le32(mb + OffAsk), done = le32(mb + OffDone);
    if (id == ScreenSave && st != StateIdle)
    {
        const int at = mb[OffData + SaveData::OffPhase];
        saveStopped = at == PhaseFailed || at == PhaseOtherGame;
    }

    // a new question: attach (our screen) or decline (the game's own). One attached already, but not by us:
    // a save state made with one of our screens up, which the game still waits for.
    const bool waitsForOurs = st == StateAttached;
    if ((st == StateAsk || waitsForOurs) && ask && ask != asks.attached && ask != asks.declined)
    {
        Menu* s = enabled ? screenFor(id) : nullptr;
        if (!under.empty()) { screen = under.front().first; screenId = under.front().second; under.clear(); }
        MenuReader asking(nds, mb + OffData, levelCapNow);
        asking.asked = true;
        if (s) s->askedFor(*this);
        if (s && s->read(asking))
        {
            write32(nds, OffAttach, ask);
            asks.attached = ask;
            if (under.empty())   // (else its read() opened a page over it: openOver)
            {
                if (s != screen || phase != Shown || waitsForOurs) s->opened();
                screen = s;
                screenId = id;
            }
            phase = Shown;
            endPending();
            ver++;
        }
        else if (!waitsForOurs)   // (that one can't be left to the game any more: asked again next frame)
        {
            write32(nds, OffAttach, ~ask);
            asks.declined = ask;
            trip.end();
        }
    }
    // the game shows our screen and waits
    if (st == StateAttached && ask == asks.attached && screen)
    {
        if (gameScreenUp) { gameScreenUp = false; touchWant = -1; }   // back from the game's own screen
        if (phase == Hidden) { phase = Shown; ver++; }
        MenuReader asking(nds, mb + OffData, levelCapNow);
        asking.asked = under.empty();   // (a page over the asked screen reads someone else's data)
        if (!screen->read(asking) && !pending.on)
            answer(CmdClose, 0, 0, 0);   // (it changed into something we can't draw: close it the game's way)
        else if (!pending.on) screen->tick(*this);
        if (pending.on && asks.sent != ask)
        {
            flushRamWrites(nds);   // (the tick above may have asked for some with this answer)
            for (u32 i = 0; i < ArgsCount; i++) write32(nds, OffArgs + 4 * i, pending.args[i]);
            write16(nds, OffCmd, pending.cmd);
            write32(nds, OffAnswer, ask);   // (last: the game reads cmd / args once this matches)
            asks.sent = ask;
            answersSent++;
            ver++;
        }
    }
    // the game's verdict on our answer
    if (asks.sent && asks.sent == ask && pending.on)
    {
        // A close carried out: the field menu's own close still has a few frames to run (the
        // buttons' exit puts the top screen back: its dimmed "look at the touch screen" band
        // with the "▼"). Our screen stays up (still pending: no input) until the menu's event is
        // over, so the band never shows on its own (Kanban tsib0y1b; field_menu.cpp closeLikeB).
        bool holdClose = false;
        // (the screens the X menu's own event holds: the X menu, Bag, party, Options, Trainer Card,
        // Save, Pokedex; a shop or a gadget closes into something else)
        const bool onFieldMenu = screenId == ScreenXMenu || screenId == ScreenBag || screenId == ScreenParty
                                 || screenId == ScreenOptions || screenId == ScreenCard || screenId == ScreenSave
                                 || screenId == ScreenDex;
        if (done == ask && pending.cmd == CmdClose && onFieldMenu && (trip.closing() || closeHold < CloseHoldMax))
        {
            if (fieldEventRuns(nds, playerState)) { closeHold++; holdClose = true; }
        }
        // An errand that is over with the X menu still waiting: the page has nothing to hear of it
        if (pending.heard && (done == ~ask || (done == ask && st == StateAttached)))
        {
            askAgain(nds);
            endPending(done == ask);
            ver++;
        }
        else if (done == ask && !holdClose)
        {
            closeHold = 0;
            const u16 cmd = pending.cmd;
            phase = cmd == CmdClose ? Hidden : Waiting;
            if (cmd == CmdClose) trip.end();
            else if (cmd == CmdPartyLeave) trip.taken();
            if (cmd == CmdClose) closedFrames = 0;
            else if (pendingPage >= 0) closedFrames = -90;   // (a page of ours once the game is back on the map: the Pal Pad's door)
            if (cmd != CmdClose && gameScreenNext) { gameScreenUp = true; touchWant = +1; }
            gameScreenNext = false;
            endPending(true);
            ver++;
        }
        else if (done == ~ask)
        {
            refusals++;
            const int why = le16(mb + OffWhy);
            gameScreenNext = false;
            askAgain(nds);
            endPending();
            if (screen) screen->refused(why);
            ver++;
        }
    }
    // a screen that stays up while the game carries its answer out reads on (its progress)
    if (phase == Waiting && screen && screen->keepWhileWaiting() && (le16(mb + OffScreen)) == screenId)
        if (screen->read(MenuReader(nds, mb + OffData, levelCapNow))) ver++;
    // the screen went away without us (the game closed it, the module reloaded)
    if (phase == Shown && !closeHold && (st == StateIdle || st == StateFallback || ask != asks.attached))
    {
        phase = Hidden;
        if (pending.heard) endPending();
        ver++;
    }
    // the answer is carried out: the menu asks nothing more. Some end on the map with the game's side still "busy"
    // (Save, an item used from the Bag): over once no event of the game's runs there
    if (phase == Waiting && stillFrames > 30 && (st == StateIdle || (!gameScreenUp && !fieldEventRuns(nds, playerState)))) { phase = Hidden; ver++; }
    if (gameScreenUp && st == StateIdle && stillFrames > 30) { gameScreenUp = false; touchWant = -1; }
    if (phase != Shown && phase != Waiting && !gameScreenUp) screen = phase == Hidden ? nullptr : screen;
    updateSlide();
    return ver != verBefore;
}

void MenuScreens::updateSlide()
{
    // the X menu's list: in while it's the screen up (not closing), else out; out at once (no
    // ghost) when another screen of ours but Save takes over (the Bag, the party ...: they have
    // their own panel there)
    if (screen && screenId == 1 && !local && under.empty()) xmenu = screen;
    const bool closing = pending.on && pending.cmd == CmdClose;
    const bool up = shown() && screen && screen == xmenu && screenId == 1 && !closing && !gameScreenUp;
    if (slide.go(up ? 1.f : 0.f)) ver++;
    if (!up && shown() && screenId != 1 && screenId != 70) slide.rest();
    // the map stands lower for as long as the screen that asks for it is drawn, a close still held included
    if (drop.go(screen && (shown() || closeHold > 0) ? screen->mapDrop() : 0.f)) ver++;
}

int MenuScreens::takeTap(int& x, int& y)
{
    const int f = tapFrames.load();
    if (f <= 0) return -1;
    tapFrames = f - 1;
    x = tapX;
    y = tapY;
    return f > 3 ? 1 : 0;   // 6 frames down, 3 up
}

MenuPad MenuPadRepeat::step(u32 mask)
{
    const u32 BtnA = 1 << 0, BtnB = 1 << 1, Select = 1 << 2, Start = 1 << 3, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6,
              Down = 1 << 7, BtnR = 1 << 8, BtnL = 1 << 9, BtnX = 1 << 10, BtnY = 1 << 11;
    const u32 pressed = ~mask & 0xFFF, edge = pressed & ~prevPressed;
    prevPressed = pressed;
    MenuPad pad;
    const u32 dirs = pressed & (Up | Down | Left | Right);
    const int dir = dirs & Right ? 1 : dirs & Left ? 2 : dirs & Up ? 3 : dirs & Down ? 4 : 0;
    bool step = false;
    if (!dir) repeatDir = 0;
    else if (dir != repeatDir || (edge & dirs)) { repeatDir = dir; repeatFrames = 18; step = true; }
    else if (--repeatFrames <= 0) { repeatFrames = 5; step = true; }
    if (step) { pad.dx = dir == 1 ? 1 : dir == 2 ? -1 : 0; pad.dy = dir == 3 ? -1 : dir == 4 ? 1 : 0; }
    pad.a = edge & BtnA;
    pad.b = edge & BtnB;
    pad.x = edge & BtnX;
    pad.y = edge & BtnY;
    pad.l = edge & BtnL;
    pad.r = edge & BtnR;
    pad.start = edge & Start;
    pad.select = edge & Select;
    return pad;
}

bool MenuScreens::stick(float x, float y)
{
    return shown() && takesInput() && screen->stick(*this, x, y);
}

bool MenuScreens::scrollStick(float y) { return shown() && takesInput() && screen->scrollStick(*this, y); }

void MenuScreens::forgetGame()
{
    for (auto& [id, s] : screens) s->forgetGame();
    trip.end();
    asks = {};
    // (what was on its way to the game before: an answer, bytes for its memory)
    endPending();
    closeHold = 0;
    gameScreenNext = false;
    ramWrites.clear();
}

void MenuScreens::cartGoes()
{
    for (auto& [id, s] : screens) s->cartGoes();
}

void MenuScreens::pad(u32 mask)
{
    const MenuPad p = padRepeat.step(mask);
    if (!shown() || !takesInput()) return;
    if (p.any()) screen->pad(*this, p);
}

// the shown screen's colours: the X-menu item that opened it (MenuStyle::ForPage); Duotone's own
// pages (the route Pokedex, Settings) their row's colour while a colour direction is tried
void MenuScreens::pickTheme(bool forXMenu)
{
    using namespace MenuStyle;
    const int id = forXMenu ? 1 : screenId;
    if (OwnPalette() != 0 && (id == 40 || (id == 50 && SettingsPage())))
    {
        const OwnTone o = OwnColours(id == 40 ? MenuIcons::OwnRouteDex : MenuIcons::OwnSettings, themeNow.rosa);
        themeShown = WithYou(themeNow, o.bright, o.dark, o.pale);
        return;
    }
    const int a = id == 30 ? AccentPokemon : id == 80 ? AccentPokedex : id == 10 ? AccentBag : id == 60 ? AccentTrainer
                : id == 70 ? AccentSave : id == 50 ? AccentOptions : AccentDuotone;
    themeShown = ForPage(themeNow, a);
}

// How long our screens take to paint, and how often they are painted (tests: state.menus.paint;
// docs/MENUS.md "Scrolling"): the last 120 paints of the window itself (not screenshots)
namespace
{
struct PaintClock
{
    static constexpr int N = 120;
    double ms[N] = {};
    qint64 at[N] = {};
    int count = 0;
    void add(double v, qint64 when) { ms[count % N] = v; at[count % N] = when; count++; }
    QJsonObject json() const
    {
        const int n = std::min(count, N);
        if (n == 0) return QJsonObject{{"count", 0}};
        double sum = 0, mx = 0;
        for (int i = 0; i < n; i++) { sum += ms[i]; mx = std::max(mx, ms[i]); }
        const qint64 first = at[(count - n) % N], last = at[(count - 1) % N];
        return QJsonObject{{"count", count}, {"last_ms", ms[(count - 1) % N]}, {"avg_ms", sum / n}, {"max_ms", mx},
                           {"per_s", last > first ? (n - 1) * 1000.0 / (last - first) : 0.0}};
    }
};
PaintClock s_paintClock;
}

void MenuScreens::paint(QPainter& p, int winW, int winH, bool keepRects, bool viewers)
{
    const bool ghost = ghostShown();
    if (!shown() && !ghost) return;
    // the clock alone ends the slide between two paints, short of its end in the picture (the "!" waits for the end; a strip of
    // the list stayed as it slid out): a paint on the way asks for one more
    if (slide.moving() || drop.moving()) ver++;
    QElapsedTimer timer;
    timer.start();
    struct Timed { QElapsedTimer& t; bool on; ~Timed() { if (on) s_paintClock.add(t.nsecsElapsed() / 1e6, QDateTime::currentMSecsSinceEpoch()); } } timed{timer, keepRects};
    paintW = winW;
    paintH = winH;
    if (keepRects) { realW = winW; realH = winH; }
    LoadGameFont(QString::fromStdString(fontDir));
    p.save();
    MenuStyle::Canvas c = MenuStyle::MakeCanvas(winW, winH, phone());
    c.viewers = viewers;
    MenuIcons::LogBegin();   // (the icons' places, for tests: menu_state -> icons)
    if (ghost) { themeShown = themeNow; p.save(); xmenu->paint(p, c, *this, false); p.restore(); }   // (the list sliding out)
    if (shown()) { pickTheme(); const MenuScroll::Painting painting(keepRects); screen->paint(p, c, *this, keepRects); }
    MenuIcons::LogEnd(winW, winH);
    p.restore();
}

void MenuScreens::press(int x, int y)
{
    if (!shown() || trip.moves()) return;
    dropTouch();
    pressed = screen;
    pressAt = QPointF(x, y);
    screen->press(*this, pressAt);
}

void MenuScreens::lift(int x, int y)
{
    if (!pressed) return;
    if (pressed != screen || !shown() || x < 0 || y < 0 || !takesInput()) return dropTouch();   // (a lost touch; an answer already on its way)
    pressed = nullptr;
    screen->lift(*this, pressAt, QPointF(x, y));
}

void MenuScreens::drag(int x, int y)
{
    if (shown() && !trip.moves() && pressed == screen) screen->drag(*this, pressAt, QPointF(x, y));
}

void MenuScreens::wheel(int steps)
{
    if (shown() && !trip.moves()) screen->wheel(*this, steps);
}

bool MenuScreens::typeKey(const QString& text, int qtKey)
{
    if (!shown()) return false;
    if (!takesInput()) return true;
    return screen->key(*this, qtKey, text);
}

bool MenuScreens::typing() const { return shown() && screen->typing(); }

bool MenuScreens::numberKey(int digit)
{
    if (!shown()) return false;
    if (!takesInput()) return true;
    return screen->numberKey(*this, digit);
}

QJsonObject MenuScreens::state() const
{
    QJsonObject o;
    o["enabled"] = enabled;
    o["found"] = box != 0;
    o["box"] = int(box);
    o["shown"] = shown();
    o["phase"] = phase == Shown ? "shown" : phase == Waiting ? "waiting" : "hidden";
    if (box)
    {
        static const char* states[] = {"idle", "ask", "attached", "busy", "fallback"};
        const u16 st = le16(mb + OffState);
        o["game"] = QJsonObject{{"screen", le16(mb + OffScreen)}, {"state", st < 5 ? states[st] : "?"},
                                {"ask", int(le32(mb + OffAsk))}, {"attach", int(le32(mb + OffAttach))},
                                {"answer", int(le32(mb + OffAnswer))}, {"done", int(le32(mb + OffDone))},
                                {"why", le16(mb + OffWhy)}, {"frames", int(le32(mb + OffFrames))},
                                {"answers", int(le32(mb + OffAnswers))}};
    }
    o["icons"] = MenuIcons::LogJson();
    o["local"] = local;
    o["over"] = int(under.size());   // pages over the screen (the one shown is the top one)
    o["attached_ask"] = int(asks.attached);
    o["pending"] = pending.on;
    o["answers_sent"] = answersSent;
    o["refusals"] = refusals;
    o["paint"] = s_paintClock.json();
    {   // the kept pictures (MenuPictures.h) of the thread asking: the emulator thread, which paints the window
        // on a computer (Android's window is painted on the GUI thread: not counted here)
        const MenuPictures::Counts pc = MenuPictures::ThisThread();
        o["pictures"] = QJsonObject{{"made", double(pc.made)}, {"copied", double(pc.copied)}, {"direct", double(pc.direct)}, {"stale", double(pc.stale)}, {"empty", double(pc.empty)}, {"kept", pc.kept}, {"bytes", double(pc.bytes)}, {"check", pc.check}};
    }
    {   // (tests: how long each way took, the frames neither page showed, and those the game took to read the question)
        const auto way = [](const StatsTrip::Way& w) { return QJsonObject{{"frames", w.frames}, {"bare", w.bare}, {"unread", w.unread}}; };
        o["stats_trip"] = QJsonObject{{"phase", trip.name()}, {"slot", trip.slot()}, {"door", trip.door().open}, {"over", trip.over()}, {"there", way(trip.wayThere())}, {"back", way(trip.wayBack())}, {"given_up", trip.timeouts()}};
    }
    o["game_screen"] = gameScreenUp;
    o["rosa"] = rosa;
    o["phone"] = phone();
    o["cgear_offer"] = cgearOffer;
    o["slide"] = slide.value();         // the X menu's list (0 out .. 1 in)
    o["slide_to"] = slide.to();
    o["player_proj"] = QJsonObject{{"ok", projOk}, {"miss", projMiss}, {"kind", qint64(projKindSeen)}, {"head", QJsonArray{projHeadX, projHeadY}}, {"feet", QJsonArray{projFeetX, projFeetY}}, {"shown", QJsonArray{shownHeadX, shownHeadY}}, {"cam_dist", projCamDist}};
    o["pan"] = fieldPan().x();          // what goes into IRONVIEW panX (screen half-widths)
    o["map_drop"] = appliedPan.y();     // ... and what its panY was given last (half-heights)
    o["pan_target"] = panTarget;
    o["pan_on"] = panOn;
    o["ghost"] = ghostShown();
    o["field_menu_up"] = fieldMenuUp();
    o["gadgets"] = MenuGadgetsWanted();
    QJsonArray reg;
    for (const MenuScreenInfo& i : MenuRegistry()) reg.append(QJsonObject{{"id", i.id}, {"name", i.name}});
    o["registry"] = reg;
    if (screen)
    {
        for (const MenuScreenInfo& i : MenuRegistry()) if (i.id == screenId) o["name"] = i.name;
        o["screen"] = screen->state();
    }
    return o;
}

QString MenuScreens::act(const QJsonObject& args)
{
    const QString a = args["act"].toString();
    if (a == "enable") { enabled = args["on"].toBool(true); return {}; }
    if (a == "palette")   // (developer mock-ups: Duotone's own row's colour direction, "" / a-d)
    {
        const QString n = args["name"].toString();
        MenuStyle::SetOwnPalette(n == "a" ? 1 : n == "b" ? 2 : n == "c" ? 3 : n == "today" ? 0 : 4);   // ("" / d = the default)
        ver++;
        return {};
    }
    if (a == "gadgets") { MenuGadgetsSetWanted(args["on"].toBool(true)); return {}; }   // the gadget screens on / off
    if (a == "townmap_screen" && !shown()) { TownMap::SetWanted(args["on"].toBool(true)); return {}; }   // our Town Map on / off (with nothing up: the Y button's test)
    if (a == "pan") { panOn = args["on"].toBool(true); return {}; }   // the camera pan on / off (tests)
    if (a == "cgear") return openCGear() ? QString() : QString("the C-Gear's page can't open now");
    if (a == "scroll_page") return openLocal(99) ? QString() : QString("the page can't open now");   // (ScrollTestPage.cpp)
    if (!shown()) return "no menu screen of ours is up";
    if (!takesInput()) return "an answer is on its way";
    if (a == "close") { close(); return {}; }
    return screen->act(*this, args);
}
