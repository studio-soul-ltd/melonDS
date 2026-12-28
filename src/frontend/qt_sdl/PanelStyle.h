#ifndef PANELSTYLE_H
#define PANELSTYLE_H
// Duotone: drawing helpers in the style of the game's battle screen, and the pixel font,
// shared by every overlay (battle panel, stat training, route Pokedex, text overlay).

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFont>
#include <QFontDatabase>
#include <QStringList>
#include <QLinearGradient>
#include <QImage>
#include <QPainter>
#include <QPainterPathStroker>
#include <QPolygonF>
#include <QTransform>
#include <QPainterPath>
#include <functional>
#include <QString>

namespace PanelStyle
{
// --- the Duotone look (2026-11-26, the user's wish: "the style of the board, all over the app") ---
// The palette of the Duotone board (tools/kanban/page.html) and the logo (art/logo, tools/logo.py):
// dark blue-grey panels, a blue + pink pair of accents (DUO blue, TONE pink), soft white text.
namespace Duo
{
const QColor Bg(18, 20, 28), Panel(24, 27, 37), Card(31, 36, 48), Card2(39, 45, 59), Line(53, 61, 80);
const QColor Text(233, 236, 243), Dim(152, 161, 180), Pastel(246, 239, 233);
const QColor Blue(110, 168, 255), Pink(255, 122, 168), Green(127, 217, 154), Amber(255, 198, 110);
const QColor Edge(11, 13, 19);   // the logo's dark outer edge
// Blue and Pink half and half (DuoGradient's middle): the boss swarm's violet
const QColor Violet((Blue.red() + Pink.red()) / 2, (Blue.green() + Pink.green()) / 2, (Blue.blue() + Pink.blue()) / 2);
}

// The blue-to-pink line (the board's header underline, the cards' top edge).
inline QLinearGradient DuoGradient(const QRectF& r)
{
    QLinearGradient g(r.topLeft(), r.topRight());
    g.setColorAt(0, Duo::Blue);
    g.setColorAt(1, Duo::Pink);
    return g;
}

// A panel / card: dark fill, a thin line round it and the blue-to-pink line along its top
// (the full-window pages: Test battles, Settings, Co-op, the route Pokedex, stat training).
inline void DuoCard(QPainter& p, const QRectF& r, qreal radius, int alpha = 245)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    QColor fill = Duo::Panel;
    fill.setAlpha(alpha);
    p.fillPath(path, fill);
    p.setClipPath(path);
    const qreal bar = std::max<qreal>(2, std::min(r.width(), r.height()) * 0.008);
    p.fillRect(QRectF(r.x(), r.y(), r.width(), bar * 1.5), DuoGradient(r));
    p.setClipping(false);
    p.setPen(QPen(Duo::Line, std::max<qreal>(1.5, bar * 0.8)));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    p.restore();
}

// What the controller / keyboard is on: a blue-to-pink outline round `r`.
// The selection look (2026-12-02, the lead: the player's colours running round the edge): when
// set (AppShell installs MenuStyle::DrawSelection for the current player), DuoHighlight draws
// the shared selection instead of the old blue-to-pink line.
inline std::function<void(QPainter&, const QPainterPath&, qreal)>& SelectionHook()
{
    static std::function<void(QPainter&, const QPainterPath&, qreal)> hook;
    return hook;
}
inline void DuoHighlight(QPainter& p, const QRectF& r, qreal radius, qreal width = 4)
{
    if (SelectionHook())
    {
        QPainterPath path;
        path.addRoundedRect(r, radius, radius);
        SelectionHook()(p, path, width);
        return;
    }
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    p.setPen(QPen(QBrush(DuoGradient(r)), width));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    p.restore();
}

// The pixel font every overlay uses (Duotone assets/, e.g. Pixelbasel: a 16-pixel em).
// Empty: not loaded, the default font is used.
inline QString& GameFontFamily() { static QString family; return family; }
const int GameFontEm = 16;

// The logo in assets/logos: only ours, duotone.png (art/logo, tools/logo.py). Other PNGs there
// (the lead once kept the Black 2 logo) are never shown: no official art (2026-12-02).
inline QStringList LogoFiles(const QDir& dir)
{
    QStringList all = dir.entryList({"*.png", "*.PNG"}, QDir::Files, QDir::Name), out;
    for (const QString& f : all) if (f.toLower() == "duotone.png") out << f;
    return out;
}
// ... read; null: there is none
inline QImage Logo(const QDir& dir)
{
    QImage logo;
    for (const QString& f : LogoFiles(dir)) if (logo.load(dir.filePath(f))) break;
    return logo;
}

// On a phone (or with IRON_PHONE_LAYOUT on a PC) the full-window panels (Test battles, Settings,
// Co-op; the route Pokedex does the same) sit in the middle: 70% of the width, with a margin above
// and below (user, 2026-11-25: "centred, not stretched out"); upright, most of the width
inline QRect PhoneCard(const QRect& area)
{
    const bool upright = area.height() > area.width();   // portrait: most of the width, less height
    int w = int(area.width() * (upright ? 0.94 : 0.70)), h = int(area.height() * (upright ? 0.80 : 0.86));
    return QRect(area.center().x() - w / 2, area.center().y() - h / 2, w, h);
}

// Load the first .otf / .ttf in `dir` once (call from the painting thread).
inline void LoadGameFont(const QString& dir)
{
    static bool tried = false;
    if (tried || dir.isEmpty()) return;
    tried = true;
    QDir d(dir);
    for (const QString& f : d.entryList({"*.otf", "*.ttf"}, QDir::Files, QDir::Name))
    {
        int id = QFontDatabase::addApplicationFont(d.filePath(f));
        QStringList fam = id >= 0 ? QFontDatabase::applicationFontFamilies(id) : QStringList();
        if (!fam.isEmpty()) { GameFontFamily() = fam.first(); return; }
    }
}

// The smallest text a page may use: `desk` on a PC; on a phone (Android / IRON_PHONE_LAYOUT) never
// under 12 window pixels (2026-12-03, the lead: the hint lines were unreadable; MenuStyle::
// PhoneTextMin is the menus' same rule). For pages that size their own fonts (Settings, Co-op,
// stat training): std::max(MinTextPx(9), ...) instead of std::max(9, ...).
inline int MinTextPx(int desk)
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    return std::max(desk, 12);
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone ? std::max(desk, 12) : desk;
#endif
}

// Set `f` to the pixel font at about `px` pixels. A size close to a whole number of font
// pixels per window pixel (a multiple of 16) is snapped to it and drawn without smoothing,
// so it stays crisp; other sizes keep smoothing, so the letters don't come out uneven.
// Without the pixel font this is just setPixelSize.
inline void SetGameFont(QFont& f, int px)
{
    if (GameFontFamily().isEmpty()) { f.setPixelSize(std::max(1, px)); return; }
    f.setFamily(GameFontFamily());
    f.setBold(false);   // a pixel font has no bold; a faked one smears it
    f.setHintingPreference(QFont::PreferNoHinting);
    int snapped = std::max(1, (px + GameFontEm / 2) / GameFontEm) * GameFontEm;
    bool crisp = std::abs(snapped - px) <= std::max(2, px * 15 / 100);
    f.setPixelSize(std::max(1, crisp ? snapped : px));
    f.setStyleStrategy(crisp ? QFont::NoAntialias : QFont::PreferAntialias);
}

// Device pixels per painter unit: the painter's own scale (the OpenGL view paints its image at
// the screen's density with p.scale) times the device's (a QImage / widget with a density: the
// phone ~2.75). Overlays laid out in window units place the pixel font and pixel art in device
// pixels with it, so they stay whole and sharp on a Retina Mac and a phone (2026-12-01: sized in
// window units the font's crisp sizes landed on fractions of a device pixel: uneven strokes).
inline qreal DeviceScale(const QPainter& p)
{
    const QTransform& t = p.worldTransform();
    const qreal w = std::sqrt(std::fabs(t.determinant()));
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    return std::max<qreal>(0.25, (w > 0 ? w : 1) * dpr);
}
// The pixel font for `px` painter units sized in device pixels (`d` = DeviceScale): draw it with
// the painter scaled by 1 / d (crisp sizes = whole multiples of its em there).
inline QFont DeviceGameFont(const QPainter& p, qreal px, qreal d)
{
    QFont f = p.font();
    SetGameFont(f, std::max(6, int(px * d + 0.5)));
    return f;
}

// White lettering with a dark outline, like the game's button labels.
inline void OutlinedText(QPainter& p, const QRect& r, int flags, const QString& s,
                  const QColor& fill = Qt::white, const QColor& edge = QColor(40, 40, 52))
{
    int o = std::max(1, p.font().pixelSize() / (GameFontFamily().isEmpty() ? 12 : GameFontEm));
    p.setPen(edge);
    for (int dx = -o; dx <= o; dx += o)
        for (int dy = -o; dy <= o; dy += o)
            if (dx || dy) p.drawText(r.translated(dx, dy), flags, s);
    p.setPen(fill);
    p.drawText(r, flags, s);
}

// A button in the Duotone look: a dark card tinted with its colour (`base` says what it is: a
// move's type, a menu item's colour), a lighter top, its colour as the rim and the logo's dark
// edge round that. Disabled: grey rim, no tint. (Was the battle screen's solid button until
// 2026-11-26.) Callers draw the label on top (OutlinedText: white on the dark card).
// `top` over `base` at `t` (0 = base, 1 = top), opaque: the Duotone look's tinted fills
inline QColor Tint(const QColor& base, const QColor& top, qreal t)
{
    return QColor(int(base.red() + (top.red() - base.red()) * t), int(base.green() + (top.green() - base.green()) * t),
                  int(base.blue() + (top.blue() - base.blue()) * t));
}

inline void GameButton(QPainter& p, const QRect& r, const QColor& base, qreal radius, bool enabled = true)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QColor rim = enabled ? base.lighter(115) : Duo::Line;
    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0.0, Tint(Duo::Card2, base, enabled ? 0.45 : 0.0));
    g.setColorAt(1.0, Tint(Duo::Card, base, enabled ? 0.22 : 0.0));
    p.fillPath(path, g);
    const qreal w = std::max<qreal>(2, std::min(r.width(), r.height()) * 0.06);
    p.setPen(QPen(Duo::Edge, w + 2.5));
    p.drawPath(path);
    p.setPen(QPen(rim, w));
    p.drawPath(path);
    // a soft light along the top inside
    QPainterPath top;
    top.addRoundedRect(QRectF(r).adjusted(w, w, -w, -r.height() * 0.55), radius * 0.7, radius * 0.7);
    p.fillPath(top, QColor(255, 255, 255, enabled ? 22 : 10));
    p.restore();
}

// Gen 5 style HP bar: dark capsule with an "HP" tag, then the bar.
inline void HPBar(QPainter& p, const QRect& r, float frac)
{
    QPainterPath cap;
    cap.addRoundedRect(r, r.height() / 2.0, r.height() / 2.0);
    p.fillPath(cap, QColor(48, 48, 60));
    int tagW = r.height() * 1.9;
    QFont f = p.font();
    f.setBold(true);
    SetGameFont(f, std::max(7, int(r.height() * 0.78)));
    p.setFont(f);
    p.setPen(QColor(255, 200, 60));
    p.drawText(QRect(r.x(), r.y(), tagW, r.height()), Qt::AlignCenter, "HP");
    QRect track = r.adjusted(tagW, r.height() * 0.2, -r.height() * 0.3, -r.height() * 0.2);
    p.fillRect(track, QColor(20, 20, 26));
    QColor hpc = frac > 0.5f ? QColor(88, 216, 96) : frac > 0.2f ? QColor(248, 200, 40) : QColor(240, 72, 56);
    QRect fill(track.x(), track.y(), int(track.width() * frac), track.height());
    p.fillRect(fill, hpc);
    p.fillRect(QRect(fill.x(), fill.y(), fill.width(), std::max(1, fill.height() / 3)), hpc.lighter(140));
}

// A loading spinner (things are working in the background): 12 short dashes (blue and pink) round a circle
// of radius r, the brightest one going round once a second, the others fading behind it. Call it
// every frame while something loads (the caller keeps redrawing). nowMs: the time it turns by (an
// App screen's overlay clock, AppShellHost::clock; real time where no video shows it).
inline void Spinner(QPainter& p, QPointF c, qreal r, qint64 nowMs, QColor col = Duo::Blue)
{
    const int n = 12;
    const int lead = int(nowMs / (1000 / n) % n);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (int k = 0; k < n; k++)
    {
        int age = (lead - k + n) % n;                       // 0 = the leading dash
        QColor cc = (col == Duo::Blue && k % 2) ? Duo::Pink : col;   // the Duotone pair by default
        cc.setAlphaF(std::max(0.15, 1.0 - age / double(n) * 1.1));
        p.setPen(QPen(cc, std::max<qreal>(2, r * 0.22), Qt::SolidLine, Qt::RoundCap));
        qreal a = k * 2 * 3.14159265358979 / n;
        QPointF d(std::sin(a), -std::cos(a));
        p.drawLine(c + d * r * 0.55, c + d * r);
    }
    p.restore();
}


// --- type symbols (2026-12-01, the user's request: "a white flame in a red circle for Fire") ---
// Every type as a white symbol in a circle of its colour, style C "Ringed" (the user's choice of the
// mock-ups A flat / B gem / C ringed): a solid circle in the type's colour, a thin white ring inside
// it (70% opacity, at 10.2 / 12 of the radius, 1 / 12 wide) and the symbol at 0.6 of the circle.
// The symbols are the mock-up's own SVG (24 x 24 units, our own drawings, nothing from the game or
// official art), turned into paths by a script (svg2qt.py, kept with the mock-up; arcs as cubics).
// Game type order: 0 Normal, 1 Fighting, 2 Flying, 3 Poison, 4 Ground, 5 Rock, 6 Bug, 7 Ghost,
// 8 Steel, 9 Fire, 10 Water, 11 Grass, 12 Electric, 13 Psychic, 14 Ice, 15 Dragon, 16 Dark, 17 Fairy.
// Our battle UI and the summary use them (TypeSymbols below); the game's own screens keep its icons.
inline const QColor& TypeColour(int type)
{
    static const QColor c[18] = {QColor(159, 161, 159), QColor(255, 128, 0), QColor(95, 158, 224), QColor(145, 65, 203), QColor(145, 81, 33), QColor(164, 155, 108), QColor(145, 161, 25), QColor(112, 65, 112), QColor(90, 154, 179), QColor(230, 40, 41), QColor(41, 128, 239), QColor(63, 161, 41), QColor(242, 184, 0), QColor(239, 65, 121), QColor(61, 206, 243), QColor(80, 96, 225), QColor(90, 74, 75), QColor(232, 94, 232)};
    return c[((type % 18) + 18) % 18];
}

// one piece of a symbol: a path in the 24 x 24 box, painted white (or in the type's colour: a
// cut-out look), filled, or stroked with `width` (round caps / joins as the SVG says)
struct TypeSymbolOp
{
    QPainterPath path;
    bool typeColour = false;
    qreal opacity = 1;
    qreal width = 0;   // 0 = filled
    bool roundCap = false, roundJoin = false;
};

inline QPainterPath Ell(qreal cx, qreal cy, qreal rx, qreal ry)
{
    QPainterPath p;
    p.addEllipse(QPointF(cx, cy), rx, ry);
    return p;
}

// generated by svg2qt.py from the battle-icons mock-up (style C, the user's choice 2026-12-01)
inline void TypeSymbolOps(int type, std::vector<TypeSymbolOp>& out)
{
    switch (((type % 18) + 18) % 18)
    {
    case 0:   // Normal
        out.push_back({Ell(12, 12, 6.5, 6.5), false, 1, 3.2, false, false});
        break;
    case 1:   // Fighting
        out.push_back({[] { QPainterPath p; p.moveTo(5.5, 10.5); p.cubicTo(5.5, 9.119, 6.619, 8, 8, 8); p.lineTo(17, 8); p.cubicTo(18.381, 8, 19.5, 9.119, 19.5, 10.5); p.lineTo(19.5, 15); p.cubicTo(19.5, 18.038, 17.038, 20.5, 14, 20.5); p.lineTo(11, 20.5); p.cubicTo(7.962, 20.5, 5.5, 18.038, 5.5, 15); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        out.push_back({[] { QPainterPath p; p.moveTo(10, 8); p.lineTo(10, 12); p.moveTo(13, 8); p.lineTo(13, 12); p.moveTo(16, 8); p.lineTo(16, 12); p.moveTo(5.5, 13.5); p.lineTo(11, 13.5); return p; }(), true, 1, 1.6, true, false});
        break;
    case 2:   // Flying
        out.push_back({[] { QPainterPath p; p.moveTo(2.5, 15); p.cubicTo(8, 15.2, 12.1, 12.4, 15.1, 6); p.cubicTo(16.3, 8.8, 16.3, 11, 15.3, 13); p.cubicTo(17.5, 13, 19.6, 12, 21.5, 10); p.cubicTo(20.6, 15.4, 16.5, 19.5, 10.3, 19.5); p.cubicTo(7.1, 19.5, 4.4, 18.1, 2.5, 15); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        break;
    case 3:   // Poison
        out.push_back({Ell(9.5, 14.5, 5.2, 5.2), false, 1, 0, false, false});
        out.push_back({Ell(16.5, 8.5, 3.2, 3.2), false, 1, 0, false, false});
        out.push_back({Ell(17.5, 17, 2.2, 2.2), false, 1, 0, false, false});
        out.push_back({Ell(8, 13, 1.4, 1.4), true, 1, 0, false, false});
        break;
    case 4:   // Ground
        out.push_back({[] { QPainterPath p; p.moveTo(2, 19.5); p.lineTo(8, 9); p.lineTo(12.2, 14.5); p.lineTo(15.5, 10); p.lineTo(22, 19.5); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        out.push_back({[] { QPainterPath p; p.moveTo(5.5, 16.5); p.lineTo(10.5, 16.5); p.moveTo(13, 17); p.lineTo(18, 17); return p; }(), true, 1, 1.6, true, false});
        break;
    case 5:   // Rock
        out.push_back({[] { QPainterPath p; p.moveTo(3.5, 18.5); p.lineTo(6.5, 8.5); p.lineTo(12.5, 4); p.lineTo(19, 9); p.lineTo(20.5, 18.5); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        out.push_back({[] { QPainterPath p; p.moveTo(6.5, 8.5); p.lineTo(12, 12); p.lineTo(18.5, 9); p.moveTo(12, 12); p.lineTo(10.5, 18.5); return p; }(), true, 1, 1.4, false, true});
        break;
    case 6:   // Bug
        out.push_back({[] { QPainterPath p; p.moveTo(7, 11); p.lineTo(3.5, 9.5); p.moveTo(7, 15); p.lineTo(3.5, 15); p.moveTo(7.5, 18.5); p.lineTo(4.5, 20.5); p.moveTo(17, 11); p.lineTo(20.5, 9.5); p.moveTo(17, 15); p.lineTo(20.5, 15); p.moveTo(16.5, 18.5); p.lineTo(19.5, 20.5); p.moveTo(10.5, 5); p.lineTo(9, 3); p.moveTo(13.5, 5); p.lineTo(15, 3); return p; }(), false, 1, 1.8, true, false});
        out.push_back({Ell(12, 7, 2.6, 2.6), false, 1, 0, false, false});
        out.push_back({Ell(12, 14.5, 5.2, 6), false, 1, 0, false, false});
        out.push_back({[] { QPainterPath p; p.moveTo(12, 9); p.lineTo(12, 20); return p; }(), true, 1, 1.5, false, false});
        break;
    case 7:   // Ghost
        out.push_back({[] { QPainterPath p; p.moveTo(5.5, 20.5); p.lineTo(5.5, 11); p.cubicTo(5.5, 7.41, 8.41, 4.5, 12, 4.5); p.cubicTo(15.59, 4.5, 18.5, 7.41, 18.5, 11); p.lineTo(18.5, 20.5); p.lineTo(16.3, 18.5); p.lineTo(14.2, 20.5); p.lineTo(12, 18.5); p.lineTo(9.8, 20.5); p.lineTo(7.7, 18.5); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        out.push_back({Ell(9.6, 11, 1.3, 1.8), true, 1, 0, false, false});
        out.push_back({Ell(14.4, 11, 1.3, 1.8), true, 1, 0, false, false});
        break;
    case 8:   // Steel
        out.push_back({[] { QPainterPath p; p.moveTo(12, 2.5); p.lineTo(20.2, 7.25); p.lineTo(20.2, 16.75); p.lineTo(12, 21.5); p.lineTo(3.8, 16.75); p.lineTo(3.8, 7.25); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        out.push_back({Ell(12, 12, 3.6, 3.6), true, 1, 0, false, false});
        break;
    case 9:   // Fire
        out.push_back({[] { QPainterPath p; p.moveTo(12, 2.5); p.cubicTo(12.8, 6.1, 18, 8.1, 18, 14); p.cubicTo(18, 17.314, 15.314, 20, 12, 20); p.cubicTo(8.686, 20, 6, 17.314, 6, 14); p.cubicTo(6, 11.2, 7.6, 9.1, 9, 8); p.cubicTo(9, 10, 9.9, 11.3, 11.2, 11.6); p.cubicTo(10.6, 8, 10.2, 5.4, 12, 2.5); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        out.push_back({[] { QPainterPath p; p.moveTo(12, 13.5); p.cubicTo(12.4, 15.1, 14.6, 15.9, 14.6, 18.1); p.cubicTo(14.6, 19.536, 13.436, 20.7, 12, 20.7); p.cubicTo(10.564, 20.7, 9.4, 19.536, 9.4, 18.1); p.cubicTo(9.4, 16.5, 10.6, 15.5, 12, 13.5); p.closeSubpath(); return p; }(), true, 1, 0, false, false});
        break;
    case 10:   // Water
        out.push_back({[] { QPainterPath p; p.moveTo(12, 2.5); p.cubicTo(9.3, 7, 6, 10.3, 6, 14.3); p.cubicTo(6, 17.614, 8.686, 20.3, 12, 20.3); p.cubicTo(15.314, 20.3, 18, 17.614, 18, 14.3); p.cubicTo(18, 10.3, 14.7, 7, 12, 2.5); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        out.push_back({[] { QPainterPath p; p.moveTo(9.2, 14.5); p.cubicTo(9.187, 16.012, 10.301, 17.298, 11.8, 17.5); return p; }(), true, 1, 1.6, true, false});
        break;
    case 11:   // Grass
        out.push_back({[] { QPainterPath p; p.moveTo(4.5, 19.5); p.cubicTo(4.5, 10.5, 10.5, 4.5, 20, 4.5); p.cubicTo(20, 14, 14, 19.5, 4.5, 19.5); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        out.push_back({[] { QPainterPath p; p.moveTo(5.5, 18.5); p.lineTo(15, 9); return p; }(), true, 1, 1.8, true, false});
        break;
    case 12:   // Electric
        out.push_back({[] { QPainterPath p; p.moveTo(13.5, 2); p.lineTo(5, 13.2); p.lineTo(11.2, 13.2); p.lineTo(9.4, 22); p.lineTo(19, 9.4); p.lineTo(12.7, 9.4); p.lineTo(13.5, 2); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        break;
    case 13:   // Psychic
        out.push_back({[] { QPainterPath p; p.moveTo(13.2, 11); p.cubicTo(13.2, 10.515, 13.492, 10.077, 13.941, 9.891); p.cubicTo(14.389, 9.706, 14.905, 9.808, 15.249, 10.151); p.cubicTo(15.592, 10.495, 15.694, 11.011, 15.509, 11.459); p.cubicTo(15.323, 11.908, 14.885, 12.2, 14.4, 12.2); p.cubicTo(14.4, 13.857, 13.057, 15.2, 11.4, 15.2); p.cubicTo(9.743, 15.2, 8.4, 13.857, 8.4, 12.2); p.cubicTo(8.4, 10.543, 9.743, 9.2, 11.4, 9.2); p.cubicTo(14.161, 9.2, 16.4, 11.439, 16.4, 14.2); p.cubicTo(16.4, 16.961, 14.161, 19.2, 11.4, 19.2); p.cubicTo(8.639, 19.2, 6.4, 16.961, 6.4, 14.2); return p; }(), false, 1, 2.4, true, false});
        break;
    case 14:   // Ice
        out.push_back({[] { QPainterPath p; p.moveTo(12, 3); p.lineTo(12, 21); p.moveTo(4.2, 7.5); p.lineTo(19.8, 16.5); p.moveTo(4.2, 16.5); p.lineTo(19.8, 7.5); return p; }(), false, 1, 2.2, true, false});
        out.push_back({[] { QPainterPath p; p.moveTo(9.5, 4.5); p.lineTo(12, 7); p.lineTo(14.5, 4.5); p.moveTo(9.5, 19.5); p.lineTo(12, 17); p.lineTo(14.5, 19.5); p.moveTo(4.4, 10.6); p.lineTo(7.7, 9.7); p.lineTo(6.8, 6.4); p.moveTo(19.6, 13.4); p.lineTo(16.3, 14.3); p.lineTo(17.2, 17.6); p.moveTo(6.8, 17.2); p.lineTo(7.7, 13.9); p.lineTo(4.4, 13); p.moveTo(17.2, 6.8); p.lineTo(16.3, 10.1); p.lineTo(19.6, 11); return p; }(), false, 1, 2.2, true, false});
        break;
    case 15:   // Dragon
        out.push_back({[] { QPainterPath p; p.moveTo(5, 3.5); p.cubicTo(9.5, 6, 11, 11.5, 8, 20); p.cubicTo(7, 13, 6.5, 8, 5, 3.5); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        out.push_back({[] { QPainterPath p; p.moveTo(11, 3); p.cubicTo(15, 6, 16.2, 12, 13.4, 20); p.cubicTo(12.4, 13, 12.2, 8, 11, 3); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        out.push_back({[] { QPainterPath p; p.moveTo(16.8, 4.5); p.cubicTo(20.2, 7.5, 21, 13, 18.4, 19); p.cubicTo(17.6, 13.5, 17.6, 9, 16.8, 4.5); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        break;
    case 16:   // Dark
        out.push_back({[] { QPainterPath p; p.moveTo(14.5, 3); p.cubicTo(9.992, 2.433, 5.769, 5.315, 4.653, 9.719); p.cubicTo(3.537, 14.123, 5.879, 18.668, 10.112, 20.317); p.cubicTo(14.346, 21.965, 19.144, 20.199, 21.3, 16.2); p.cubicTo(17.655, 18.078, 13.178, 16.645, 11.3, 13); p.cubicTo(9.422, 9.355, 10.855, 4.878, 14.5, 3); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        break;
    case 17:   // Fairy
        out.push_back({[] { QPainterPath p; p.moveTo(12, 2); p.cubicTo(13, 8, 16, 11, 22, 12); p.cubicTo(16, 13, 13, 16, 12, 22); p.cubicTo(11, 16, 8, 13, 2, 12); p.cubicTo(8, 11, 11, 8, 12, 2); p.closeSubpath(); return p; }(), false, 1, 0, false, false});
        out.push_back({[] { QPainterPath p; p.moveTo(19, 3.5); p.cubicTo(19.3, 5.1, 20, 5.8, 21.5, 6); p.cubicTo(20, 6.3, 19.3, 7, 19, 8.5); p.cubicTo(18.7, 7, 18, 6.3, 16.5, 6); p.cubicTo(18, 5.8, 18.7, 5.1, 19, 3.5); p.closeSubpath(); return p; }(), false, 0.8, 0, false, false});
        break;
    }
}

// Our own type symbols (TypeBadge, style C "Ringed", the user's choice 2026-12-01) in place of the
// game's type icons: the battle screen (the move pills, the held move's details, the target circle,
// the upright move line) and the summary (the card, the Info tab's Type row, the move rows;
// 2026-12-03). IRON_TYPE_SYMBOLS=0 shows the game's icons everywhere (comparisons). A type past 17
// has no symbol of ours yet: the summary shows its game-style icon (our build makes one per type).
inline bool TypeSymbols()
{
    static const bool on = qEnvironmentVariable("IRON_TYPE_SYMBOLS") != "0";
    return on;
}
inline bool HasTypeSymbol(int type) { return TypeSymbols() && type >= 0 && type < 18; }

// A type's badge (style C): r = the circle's radius in the painter's units.
inline void TypeBadge(QPainter& p, QPointF c, qreal r, int type, bool dim = false)
{
    const QColor col = dim ? QColor(90, 90, 98) : TypeColour(type);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(col);
    p.drawEllipse(c, r, r);
    QColor ring(255, 255, 255, 178);
    p.setPen(QPen(ring, r / 12));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(c, r * 10.2 / 12, r * 10.2 / 12);
    // the SVG's 24-unit box: the symbol at translate(4.8, 4.8) scale(0.6), the circle 0..24
    QTransform t;
    t.translate(c.x() - r, c.y() - r);
    t.scale(r / 12, r / 12);
    t.translate(4.8, 4.8);
    t.scale(0.6, 0.6);
    p.setTransform(t, true);
    static thread_local std::vector<TypeSymbolOp> ops;
    ops.clear();
    TypeSymbolOps(type, ops);
    const QColor white = dim ? QColor(200, 200, 206) : QColor(Qt::white);
    for (const TypeSymbolOp& o : ops)
    {
        QColor pc = o.typeColour ? col : white;
        pc.setAlphaF(pc.alphaF() * o.opacity);
        if (o.width > 0)
        {
            p.setPen(QPen(pc, o.width, Qt::SolidLine, o.roundCap ? Qt::RoundCap : Qt::FlatCap, o.roundJoin ? Qt::RoundJoin : Qt::MiterJoin));
            p.setBrush(Qt::NoBrush);
        }
        else
        {
            p.setPen(Qt::NoPen);
            p.setBrush(pc);
        }
        p.drawPath(o.path);
    }
    p.restore();
}

// All 18 badges on one sheet (tests / to show the user): rows of 6, the type's name under each.
inline QImage TypeSheet(int badge = 96)
{
    static const char* names[18] = {"Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel",
                                    "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy"};
    const int cw = badge * 3 / 2, ch = badge * 2, small = std::max(10, badge / 4);
    QImage img(cw * 6 + cw, ch * 3 + badge / 2, QImage::Format_ARGB32_Premultiplied);
    img.fill(Duo::Bg);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = p.font();
    f.setPixelSize(std::max(10, badge / 6));
    p.setFont(f);
    for (int t = 0; t < 18; t++)
    {
        const QPointF c(cw * (t % 6) + cw * 0.5 + badge / 4.0, ch * (t / 6) + badge * 0.75);
        TypeBadge(p, c, badge / 2.0, t);
        TypeBadge(p, c + QPointF(badge * 0.62, badge * 0.45), small / 2.0, t);   // (the phone's size beside it)
        p.setPen(Duo::Text);
        p.drawText(QRectF(c.x() - cw / 2.0, c.y() + badge * 0.55, cw, badge / 3.0), Qt::AlignCenter, names[t]);
    }
    return img;
}

}

#endif
