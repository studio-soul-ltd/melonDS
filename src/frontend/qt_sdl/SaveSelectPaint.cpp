// Duotone: the save screen's painting (SaveSelect.h). It only reads the saves SaveSelect.cpp holds;
// the places it fills (rowRect, playRect, deleteRect, keepRect) are what is tapped there.

#include <algorithm>
#include <cmath>
#include <QFontMetrics>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>

#include "SaveSelect.h"
#include "SaveSelectParts.h"
#include "GameData.h"
#include "KyuremView.h"
#include "MenuScreens.h"
#include "NewGameSetup.h"
#include "PanelStyle.h"
#include "TouchControls.h"

using namespace melonDS;
using namespace SaveSelectParts;

namespace
{
// upright (a phone held in portrait) the big box and the saves sit this much lower on the 360 x 760
// canvas than they did, so the volume + hide box fits between them and the header (2026-12-02)
const qreal UprightDrop = 34;

// the Duotone look (PanelStyle::Duo, 2026-11-26): boys in DUO blue, girls in TONE pink
const QColor BoyColor = PanelStyle::Duo::Blue, GirlColor = PanelStyle::Duo::Pink, EmptyColor(118, 124, 142);
const QColor TextGrey(200, 208, 224), TextDim = PanelStyle::Duo::Dim;
// the eight badges of Black 2, roughly in their colours
const QColor BadgeColors[8] = {QColor(196, 200, 214), QColor(168, 92, 204), QColor(132, 196, 64), QColor(250, 210, 64),
                               QColor(196, 140, 84), QColor(112, 196, 244), QColor(150, 120, 196), QColor(64, 128, 236)};

// the selection screens' style: dark see-through box, coloured outline
// the cards' see-through-ness: lower while the 3D Kyurem is behind them (he shows through)
float g_boxAlphaScale = 1.f;

void Box(QPainter& p, const QRectF& r, const QColor& outline, qreal s, int alpha = 200, qreal width = 1.4)
{
    QPainterPath path;
    path.addRoundedRect(r, 7 * s, 7 * s);
    QColor fill = PanelStyle::Duo::Panel;   // the Duotone board's panel
    fill.setAlpha(int(alpha * g_boxAlphaScale));
    p.fillPath(path, fill);
    p.setPen(QPen(outline, std::max(1.5, width * s)));
    p.drawPath(path);
}

void Shadow(QPainter& p, const QRectF& r, int flags, const QString& t, const QColor& c = QColor(248, 248, 248))
{
    qreal o = std::max(1.0, p.font().pixelSize() / 16.0);
    p.setPen(QColor(0, 0, 0, 160));
    p.drawText(r.translated(o, o), flags, t);
    p.setPen(c);
    p.drawText(r, flags, t);
}

// a button (Play, Delete, Keep...): the Duotone button (PanelStyle::GameButton), the one the
// keys are on outlined blue to pink
void Cell(QPainter& p, const QRectF& r, const QColor& col, qreal s, bool hot)
{
    QPainterPath path;
    path.addRoundedRect(r, 5 * s, 5 * s);
    p.fillPath(path.translated(0, 2 * s), QColor(0, 0, 0, 90));
    PanelStyle::GameButton(p, r.toRect(), col, 5 * s);
    if (hot) PanelStyle::DuoHighlight(p, r.adjusted(-2.5 * s, -2.5 * s, 2.5 * s, 2.5 * s), 7 * s, std::max(1.5, 1.6 * s));
}
}

// the volume + hide box: the old hide button's look (the big box's dark see-through fill, its
// outline; with the menus hidden faint, full while touched), a speaker (waves by the level, a cross
// when muted), the slider (blue to pink up to the level, a light knob), the level in words, then a
// thin line and "Hide" / "Show"
void SaveSelectParts::VolumePaint(QPainter& p, const VolumeControl& v, int level)
{
    const qreal s = v.scale;
    const QRectF b = v.box();
    const bool hot = v.flash.isValid() && v.flash.elapsed() < 900;
    const bool faint = v.menusHidden() && !v.pressed() && !hot;
    if (faint) p.setOpacity(0.4);
    Box(p, b, v.pressed() || hot ? v.accent.lighter(150) : v.accent.lighter(115), s, v.pressed() ? 245 : 215, 1.8);
    if (hot) PanelStyle::DuoHighlight(p, b.adjusted(-2.5 * s, -2.5 * s, 2.5 * s, 2.5 * s), 9 * s, std::max(1.5, 1.6 * s));
    // the speaker
    const QRectF ic = v.icon();
    const qreal u = ic.height() / 24, cx = ic.left() + ic.width() * 0.36, cy = ic.center().y();
    QPainterPath spk;
    spk.moveTo(cx - 7 * u, cy - 3.5 * u);
    spk.lineTo(cx - 3 * u, cy - 3.5 * u);
    spk.lineTo(cx + 2.5 * u, cy - 8 * u);
    spk.lineTo(cx + 2.5 * u, cy + 8 * u);
    spk.lineTo(cx - 3 * u, cy + 3.5 * u);
    spk.lineTo(cx - 7 * u, cy + 3.5 * u);
    spk.closeSubpath();
    const QColor ink = level ? PanelStyle::Duo::Text : PanelStyle::Duo::Dim;
    p.fillPath(spk, ink);
    p.setBrush(Qt::NoBrush);
    if (level == 0)
    {
        p.setPen(QPen(PanelStyle::Duo::Pink, std::max(1.5, 2 * u), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(cx + 5.5 * u, cy - 4 * u), QPointF(cx + 13.5 * u, cy + 4 * u));
        p.drawLine(QPointF(cx + 5.5 * u, cy + 4 * u), QPointF(cx + 13.5 * u, cy - 4 * u));
    }
    else
    {
        p.setPen(QPen(ink, std::max(1.2, 1.7 * u), Qt::SolidLine, Qt::RoundCap));
        const int waves = level < 34 ? 1 : level < 67 ? 2 : 3;
        for (int w = 0; w < waves; w++)
        {
            const qreal r = (5 + 4 * w) * u;
            p.drawArc(QRectF(cx + 1 * u - r, cy - r, 2 * r, 2 * r), -45 * 16, 90 * 16);
        }
    }
    // the slider
    const QRectF t = v.track();
    QPainterPath full;
    full.addRoundedRect(t, t.height() / 2, t.height() / 2);
    p.fillPath(full, PanelStyle::Duo::Line);
    const qreal x = t.left() + t.width() * level / 100.0;
    if (level > 0)
    {
        QPainterPath on;
        on.addRoundedRect(QRectF(t.left(), t.top(), x - t.left(), t.height()), t.height() / 2, t.height() / 2);
        p.fillPath(on, QBrush(PanelStyle::DuoGradient(t)));
    }
    const qreal kr = std::min(5.5 * s, b.height() * 0.3);
    p.setPen(QPen(v.accent.lighter(120), std::max(1.2, 1.4 * s)));
    p.setBrush(level ? PanelStyle::Duo::Pastel : PanelStyle::Duo::Dim);
    p.drawEllipse(QPointF(x, t.center().y()), kr, kr);
    p.setBrush(Qt::NoBrush);
    // the level, then Hide / Show after a thin line
    QFont f = p.font();
    PanelStyle::SetGameFont(f, int(8 * s + 0.5));
    p.setFont(f);
    const qreal textR = v.withHide() ? v.hidePart().left() - 6 * s : b.right() - 7 * s;
    Shadow(p, QRectF(t.right() + 6 * s, b.top(), textR - t.right() - 6 * s, b.height()), Qt::AlignRight | Qt::AlignVCenter,
           level ? QString("%1%").arg(level) : QString("Muted"), level ? QColor(248, 248, 248) : TextDim);
    if (v.withHide())
    {
        const QRectF h = v.hidePart();
        p.setPen(QPen(PanelStyle::Duo::Line, std::max(1.0, 1.2 * s)));
        p.drawLine(QPointF(h.left(), b.top() + 4 * s), QPointF(h.left(), b.bottom() - 4 * s));
        Shadow(p, h, Qt::AlignCenter, v.menusHidden() ? "Show" : "Hide");
    }
}

// the player's portrait, exactly `size` device pixels, cached per size, sharp (whole device pixels
// per DS pixel). The intro picture (128 x 256, the whole figure) is framed head to hips, as a
// portrait: k = the whole number that makes ~56% of the figure fill the box's height, the crop
// starting just above the hair, centred on the head (the top fifth's pixels). The battle sprite
// (no intro art) stands whole on the box's bottom as before.
const QImage& SaveSelect::portrait(int gender, QSize size)
{
    QImage& out = portraitScaled[gender];
    if (portraitFor[gender] != size && !portraitSrc[gender].isNull() && !size.isEmpty())
    {
        portraitFor[gender] = size;
        const QImage& src = portraitSrc[gender];
        out = QImage(size, QImage::Format_ARGB32_Premultiplied);
        out.fill(0);
        QPainter q(&out);
        q.setRenderHint(QPainter::SmoothPixmapTransform, false);
        if (portraitArt[gender])
        {
            const int k = std::max(1, int(std::lround(size.height() / (src.height() * 0.56))));
            int hx0 = src.width(), hx1 = -1;
            for (int y = 0; y < src.height() / 5; y++)
            {
                const QRgb* row = (const QRgb*)src.constScanLine(y);
                for (int x = 0; x < src.width(); x++)
                    if (qAlpha(row[x])) { hx0 = std::min(hx0, x); hx1 = std::max(hx1, x); }
            }
            const int head = hx1 >= 0 ? (hx0 + hx1 + 1) / 2 : src.width() / 2;
            const int top = std::max(2, size.height() / k / 24);   // DS pixels of room above the hair
            q.drawImage(QRect(size.width() / 2 - head * k, top * k, src.width() * k, src.height() * k), src);
        }
        else
        {
            const int k = std::max(1, std::min(size.width() / src.width(), size.height() / src.height()));
            const int w = src.width() * k, h = src.height() * k;
            q.drawImage(QRect((size.width() - w) / 2, size.height() - h - size.height() / 29, w, h), src);
        }
    }
    return out;
}

// the volume + hide box: just above the picked save's big box (6 units' gap), its right edge on the
// big box's (as the hide button was). Landscape 20 units tall (the hide button's height), clear of
// the header's key line on the left (it ends ~409 on a PC, ~377 on the phone: the phone's box is
// wider); upright the big box's whole width, 26 tall (a thumb), the big box and the saves moved
// down by UprightDrop to make room under the header. `pad` = touch margin round it.
void SaveSelect::placeVolume()
{
    if (!volume) return;
    volume->setVisible(!art && !picked);   // (the new look's is a part of its page)
    const qreal W = width(), H = height();
    const bool upright = H > W;
    const qreal CW = upright ? 360 : 640, CH = upright ? 760 : 360;
    const QRectF area = TouchControls::PageArea(int(W), int(H));   // (a phone: clear of the cutout and the corners)
    const qreal sc = std::min(area.width() / CW, area.height() / CH);
    const qreal ox = area.x() + (area.width() - CW * sc) / 2, oy = area.y() + (area.height() - CH * sc) / 2;
#ifdef __ANDROID__
    const qreal landW = 224;
#else
    const qreal landW = 170;
#endif
    const qreal bh = upright ? 26 : 20, bw = upright ? 336 : landW, right = upright ? 12 + 336 : 252 + 364;
    const qreal top = (upright ? 80 + UprightDrop : 80) - 6 - bh;
    const QRectF box(right - bw, top, bw, bh);
    const qreal pad = 6;   // the touch margin round it (canvas units)
    auto* v = static_cast<VolumeControl*>(volume);
    v->scale = sc;
    v->pad = pad * sc;
    v->hideW = kyurem ? (upright ? 64 : 50) * sc : 0;   // Hide / Show only with Kyurem behind
    v->setGeometry(QRectF(ox + (box.x() - pad) * sc, oy + (box.y() - pad) * sc, (box.width() + 2 * pad) * sc,
                          (box.height() + 2 * pad) * sc).toAlignedRect());
    v->raise();
    v->update();
}

void SaveSelect::paintScreen(QPainter& p)
{
    const qreal W = width(), H = height();
    // a 640 x 360 canvas scaled to the window; upright (a phone held in portrait, 2026-11-25) a
    // 360 x 760 one: the header, the picked save's card, then the six saves under it. Clear of a
    // phone's camera cutout (TouchControls::FullArea).
    const bool upright = H > W;
    const qreal CW = upright ? 360 : 640, CH = upright ? 760 : 360;
    const QRectF area = TouchControls::PageArea(int(W), int(H));   // (a phone: clear of the cutout and the corners)
    const qreal s = std::min(area.width() / CW, area.height() / CH);
    const qreal ox = area.x() + (area.width() - CW * s) / 2, oy = area.y() + (area.height() - CH * s) / 2;
    auto R = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(ox + x * s, oy + y * s, w * s, h * s); };
    // (a phone: the menus' text rule, MenuStyle::FontPx: bigger, never under the minimum)
    auto font = [&](qreal u) {
        QFont f = p.font();
        const qreal px = TouchControls::PhoneLayout() ? std::max(MenuStyle::PhoneTextMin(), u * s * MenuStyle::PhoneTextScale()) : u * s;
        PanelStyle::SetGameFont(f, int(px + 0.5));
        return f;
    };
    const SaveInfo& cur = saves[sel];
    const QColor accent = !cur.valid ? EmptyColor : cur.gender ? GirlColor : BoyColor;

    // backdrop: the intro's dark checkered panel between two white lines, the blue band beyond them
    // (pink while a girl's save is picked)
    const qreal topY = H * 0.04, botY = H * 0.96;   // thin bands, the panel fills a tall window
    g_boxAlphaScale = kyurem ? 0.62f : 1.f;
    if (kyurem)
    {
        // over the 3D Kyurem: only a darkening where the save cards are, so he shows
        QLinearGradient dark(0, 0, upright ? 0 : W, upright ? H : 0);
        dark.setColorAt(0, QColor(0, 0, 0, upright ? 40 : 150));
        dark.setColorAt(upright ? 0.35 : 0.45, QColor(0, 0, 0, upright ? 30 : 60));
        dark.setColorAt(1, QColor(0, 0, 0, upright ? 160 : 90));
        p.fillRect(rect(), dark);
        static const bool only = qEnvironmentVariableIsSet("IRON_KYUREM_ONLY");   // (tests: the 3D view alone)
        if (only) return;
    }
    else
    {
        p.fillRect(rect(), QColor(26, 26, 28));
        qreal dpr = devicePixelRatioF();
        QSize need(int(W * dpr), int(H * dpr));
        if (checker.size() != need)
        {
            checker = QImage(need, QImage::Format_ARGB32_Premultiplied);
            checker.setDevicePixelRatio(dpr);
            QPainter cp(&checker);
            QImage tile(2, 2, QImage::Format_RGB32);
            tile.setPixel(0, 0, qRgb(37, 37, 40)); tile.setPixel(1, 1, qRgb(37, 37, 40));
            tile.setPixel(1, 0, qRgb(31, 31, 34)); tile.setPixel(0, 1, qRgb(31, 31, 34));
            QBrush b(tile);
            b.setTransform(QTransform::fromScale(15 * s, 15 * s));
            cp.fillRect(QRectF(0, 0, W, H), b);
            QLinearGradient shade(0, 0, 0, H);
            shade.setColorAt(0, QColor(40, 60, 110, 70));
            shade.setColorAt(0.3, QColor(0, 0, 0, 0));
            shade.setColorAt(1, QColor(0, 0, 0, 50));
            cp.fillRect(QRectF(0, 0, W, H), shade);
        }
        p.drawImage(QRectF(0, topY, W, botY - topY), checker, QRectF(0, topY * dpr, W * dpr, (botY - topY) * dpr));
    }
    // the bands: the Duotone board's dark header, with a hint of the save's colour
    const QColor tint = cur.valid && cur.gender ? GirlColor : BoyColor;
    auto mix = [](const QColor& a, const QColor& b, qreal t) {
        return QColor(int(a.red() + (b.red() - a.red()) * t), int(a.green() + (b.green() - a.green()) * t),
                      int(a.blue() + (b.blue() - a.blue()) * t));
    };
    const QColor bandHi = mix(PanelStyle::Duo::Panel, tint, 0.18);
    const QColor bandMid = PanelStyle::Duo::Bg;
    QLinearGradient band(0, 0, 0, topY);
    band.setColorAt(0, bandHi);
    band.setColorAt(1, bandMid);
    p.fillRect(QRectF(0, 0, W, topY), band);
    QLinearGradient band2(0, botY, 0, H);
    band2.setColorAt(0, bandMid);
    band2.setColorAt(1, bandHi);
    p.fillRect(QRectF(0, botY, W, H - botY), band2);
    p.setPen(QPen(QBrush(PanelStyle::DuoGradient(QRectF(0, 0, W, H))), std::max(2.0, 2.4 * s)));   // blue to pink
    p.drawLine(QPointF(0, topY), QPointF(W, topY));
    p.drawLine(QPointF(0, botY), QPointF(W, botY));

    // header: the logo, then the title and what the keys do
    qreal titleX = 24;
    if (!logo.isNull())
    {
        const qreal h = 50, w = h * logo.width() / logo.height();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(R(24, 17, w, h), logo);
        titleX = 24 + w + 14;
    }
    p.setFont(font(16));
    Shadow(p, R(titleX, 22, CW - 40 - titleX, 22), Qt::AlignLeft | Qt::AlignVCenter, "Choose a save");
    p.setFont(font(8));
#ifdef __ANDROID__
    const QString hint = upright ? "Tap a save, then tap it again to play" : "Tap a save to pick it, tap it again to play";
#else
    // (short: the volume + hide box sits right of its end, from x 446)
    const QString hint = kyurem ? "Up / Down: pick   A: play   X: delete   Y: hide   M: mute"
                                : "Up / Down: pick   A: play   X: delete   M: mute";
#endif
    Shadow(p, R(titleX, 46, CW - 40 - titleX, 16), Qt::AlignLeft | Qt::AlignVCenter, hint, TextGrey);

    // the saves
    const qreal listX = upright ? 12 : 24, listY = upright ? 342 + UprightDrop : 80, rowW = upright ? 336 : 216, rowH = upright ? 52 : 38,
                gap = upright ? 6 : 4;
    for (int i = 0; i < Slots; i++)
    {
        const SaveInfo& in = saves[i];
        const QRectF r = R(listX, listY + i * (rowH + gap), rowW, rowH);
        rowRect[i] = r;
        const bool on = i == sel;
        const QColor col = !in.valid ? EmptyColor : in.gender ? GirlColor : BoyColor;
        if (on)
        {
            QPainterPath glow;
            glow.addRoundedRect(r.adjusted(-2 * s, -2 * s, 2 * s, 2 * s), 9 * s, 9 * s);
            p.fillPath(glow, QColor(col.red(), col.green(), col.blue(), 70));
        }
        Box(p, r, on ? col.lighter(120) : PanelStyle::Duo::Line, s, on ? 225 : 190, on ? 2.0 : 1.2);
        // the slot number in a little tab of the player's colour
        const QRectF num(r.left() + 6 * s, r.top() + 7 * s, 22 * s, r.height() - 14 * s);
        QPainterPath np;
        np.addRoundedRect(num, 4 * s, 4 * s);
        p.fillPath(np, on ? col : col.darker(170));
        p.setFont(font(16));
        Shadow(p, num, Qt::AlignCenter, QString::number(i + 1));
        const qreal tx = num.right() + 8 * s;
        if (!in.valid)
        {
            p.setFont(font(11));
            Shadow(p, QRectF(tx, r.top() + 3 * s, r.right() - tx, 18 * s), Qt::AlignLeft | Qt::AlignVCenter,
                   in.exists ? "Empty (no game saved yet)" : "Empty", TextDim);
            p.setFont(font(8));
            Shadow(p, QRectF(tx, r.top() + 20 * s, r.right() - tx, 14 * s), Qt::AlignLeft | Qt::AlignVCenter, "New game", TextDim);
            continue;
        }
        p.setFont(font(11));
        Shadow(p, QRectF(tx, r.top() + 3 * s, 90 * s, 18 * s), Qt::AlignLeft | Qt::AlignVCenter, in.name);
        p.setFont(font(8));
        Shadow(p, QRectF(tx, r.top() + 20 * s, r.right() - tx - 6 * s, 14 * s), Qt::AlignLeft | Qt::AlignVCenter,
               place(in.zone) + "  ·  " + PlayTime(in), TextGrey);
        // the party's icons along the top right
        const qreal iw = 16 * s;
        qreal ix = r.right() - 6 * s - iw * in.party.size();
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        for (const SaveInfo::Mon& m : in.party)
        {
            const QImage img = GameData::MonIcon(m.egg ? 0 : m.species);
            if (!img.isNull()) p.drawImage(QRectF(ix, r.top() + 2 * s, iw, iw), img);
            ix += iw;
        }
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    }

    // the picked save in full
    const QRectF d = upright ? R(12, 80 + UprightDrop, 336, 248) : R(252, 80, 364, 248);
    Box(p, d, accent.lighter(115), s, 215, 1.8);
    // the volume + hide box above it (placeVolume) takes the box's colours
    if (volume && static_cast<VolumeControl*>(volume)->accent != accent)
    {
        static_cast<VolumeControl*>(volume)->accent = accent;
        volume->update();
    }
    playRect = deleteRect = keepRect = QRectF();
    const QRectF btnRow(d.left() + 12 * s, d.bottom() - 34 * s, d.width() - 24 * s, 24 * s);
    if (!cur.valid)
    {
        p.setFont(font(16));
        Shadow(p, QRectF(d.left(), d.top() + 60 * s, d.width(), 26 * s), Qt::AlignCenter, QString("Save %1 is empty").arg(sel + 1));
        p.setFont(font(8));
        Shadow(p, QRectF(d.left(), d.top() + 92 * s, d.width(), 16 * s), Qt::AlignCenter,
               "Start a new adventure here. Your other saves stay as they are.", TextGrey);
        playRect = QRectF(d.center().x() - 80 * s, btnRow.top(), 160 * s, btnRow.height());
        Cell(p, playRect, PanelStyle::Duo::Green, s, true);
        p.setFont(font(11));
        Shadow(p, playRect, Qt::AlignCenter, "New game");
        if (cur.exists && !confirming)
        {
            deleteRect = QRectF(btnRow.right() - 70 * s, btnRow.top(), 70 * s, btnRow.height());
            Cell(p, deleteRect, QColor(220, 90, 100), s, false);
            p.setFont(font(8));
            Shadow(p, deleteRect, Qt::AlignCenter, "Delete");
        }
    }
    else
    {
        // portrait
        const QRectF pr(d.left() + 12 * s, d.top() + 12 * s, 96 * s, 116 * s);
        QPainterPath pp;
        pp.addRoundedRect(pr, 6 * s, 6 * s);
        QLinearGradient pg(pr.topLeft(), pr.bottomLeft());
        pg.setColorAt(0, accent.darker(150));
        pg.setColorAt(1, QColor(16, 16, 22));
        p.fillPath(pp, pg);
        const qreal dpr = devicePixelRatioF();
        const QImage& img = portrait(cur.gender, QSize(int(pr.width() * dpr), int(pr.height() * dpr)));
        if (!img.isNull())
        {
            p.save();
            p.setClipPath(pp);
            // the box's own size (portrait() frames it), on the device pixel grid
            const qreal w = img.width() / dpr, h = img.height() / dpr;
            const qreal x = std::round(pr.left() * dpr) / dpr, y = std::round(pr.top() * dpr) / dpr;
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            p.drawImage(QRectF(x, y, w, h), img);
            p.restore();
        }
        p.setPen(QPen(accent.lighter(130), std::max(1.0, 1.2 * s)));
        p.drawPath(pp);

        // name and the facts
        const qreal tx = pr.right() + 12 * s, tw = d.right() - 12 * s - tx;
        p.setFont(font(16));
        Shadow(p, QRectF(tx, d.top() + 10 * s, tw, 22 * s), Qt::AlignLeft | Qt::AlignVCenter, cur.name);
        p.setFont(font(8));
        Shadow(p, QRectF(tx, d.top() + 10 * s, tw, 22 * s), Qt::AlignRight | Qt::AlignVCenter, QString("SAVE %1").arg(sel + 1), TextDim);
        // (the new-game settings: chosen once when the save was started, like a challenge setting)
        const QString rows[6][2] = {
            {"Place", place(cur.zone)},
            {"Play time", PlayTime(cur)},
            {"Money", QString::fromUtf8("₽") + QLocale(QLocale::English).toString(cur.money)},
            {QString::fromUtf8("Pokédex"), QString("%1 caught  ·  %2 seen").arg(cur.caught).arg(cur.seen)},
            {"Last saved", SavedWhen(cur.saved)},
            {"Settings", NewGameSetup::Describe(u16(cur.settings), true)}};
        p.setFont(font(8));
        for (int k = 0; k < 6; k++)
        {
            const QRectF lr(tx, d.top() + (36 + k * 13.5) * s, tw, 13 * s);
            Shadow(p, lr, Qt::AlignLeft | Qt::AlignVCenter, rows[k][0], TextDim);
            const QRectF vr = lr.adjusted(64 * s, 0, 0, 0);
            Shadow(p, vr, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(p.font()).elidedText(rows[k][1], Qt::ElideRight, int(vr.width())),
                   k == 5 && cur.settings & NewGameSetup::Known ? QColor(PanelStyle::Duo::Pink) : QColor(248, 248, 248));
        }
        // badges: eight gems, lit when won
        {
            const qreal by = d.top() + 119 * s, bd = 11 * s;
            Shadow(p, QRectF(tx, by - 2 * s, 64 * s, 14 * s), Qt::AlignLeft | Qt::AlignVCenter, "Badges", TextDim);
            for (int b = 0; b < 8; b++)
            {
                const QRectF g(tx + 64 * s + b * (bd + 4 * s), by, bd, bd);
                const bool won = cur.badges & (1 << b);
                QPainterPath gp;
                gp.moveTo(g.center().x(), g.top());
                gp.lineTo(g.right(), g.center().y());
                gp.lineTo(g.center().x(), g.bottom());
                gp.lineTo(g.left(), g.center().y());
                gp.closeSubpath();
                p.fillPath(gp, won ? BadgeColors[b] : QColor(46, 46, 56));
                p.setPen(QPen(won ? BadgeColors[b].lighter(150) : QColor(90, 90, 104), std::max(1.0, 1.0 * s)));
                p.drawPath(gp);
            }
        }
        // the party: 3 x 2 cells, icon, name, level
        const qreal py = d.top() + 136 * s, cw = (d.width() - 24 * s - 2 * 6 * s) / 3, ch = 32 * s;
        for (int k = 0; k < 6; k++)
        {
            const QRectF c(d.left() + 12 * s + (k % 3) * (cw + 6 * s), py + (k / 3) * (ch + 5 * s), cw, ch);
            QPainterPath cp;
            cp.addRoundedRect(c, 5 * s, 5 * s);
            p.fillPath(cp, QColor(255, 255, 255, k < (int)cur.party.size() ? 22 : 8));
            if (k >= (int)cur.party.size()) continue;
            const SaveInfo::Mon& m = cur.party[k];
            const QImage ic = GameData::MonIcon(m.egg ? 0 : m.species);
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            if (!ic.isNull()) p.drawImage(QRectF(c.left() + 1 * s, c.top(), ch, ch), ic);
            p.setRenderHint(QPainter::SmoothPixmapTransform, true);
            QString nm = m.egg ? "Egg" : !m.name.isEmpty() ? m.name : GameData::SpeciesName(m.species);
            if (nm.isEmpty()) nm = QString("#%1").arg(m.species);
            const qreal nx = c.left() + ch + 3 * s;
            p.setFont(font(8));
            Shadow(p, QRectF(nx, c.top() + 3 * s, c.right() - nx - 3 * s, 13 * s), Qt::AlignLeft | Qt::AlignVCenter, nm);
            if (!m.egg)
                Shadow(p, QRectF(nx, c.top() + 16 * s, c.right() - nx - 3 * s, 13 * s), Qt::AlignLeft | Qt::AlignVCenter,
                       QString("Lv. %1").arg(m.level), TextGrey);
        }
        if (cur.party.empty())
        {
            p.setFont(font(8));
            Shadow(p, QRectF(d.left(), py, d.width(), ch), Qt::AlignCenter, QString::fromUtf8("No Pokémon yet"), TextDim);
        }
        if (!confirming)
        {
            playRect = QRectF(btnRow.left(), btnRow.top(), btnRow.width() - 82 * s, btnRow.height());
            Cell(p, playRect, PanelStyle::Duo::Green, s, true);
            p.setFont(font(11));
            Shadow(p, playRect, Qt::AlignCenter, "Play");
            deleteRect = QRectF(btnRow.right() - 74 * s, btnRow.top(), 74 * s, btnRow.height());
            Cell(p, deleteRect, QColor(220, 90, 100), s, false);
            p.setFont(font(8));
            Shadow(p, deleteRect, Qt::AlignCenter, "Delete");
        }
    }
    if (confirming)
    {
        // "Delete this save?" over the buttons: Keep (picked first) / Delete
        p.setFont(font(8));
        Shadow(p, QRectF(btnRow.left(), btnRow.top() - 16 * s, btnRow.width(), 14 * s), Qt::AlignCenter,
               QString("Delete save %1? It's kept as a backup file.").arg(sel + 1), QColor(255, 190, 180));
        const qreal bw = (btnRow.width() - 8 * s) / 2;
        keepRect = QRectF(btnRow.left(), btnRow.top(), bw, btnRow.height());
        deleteRect = QRectF(btnRow.right() - bw, btnRow.top(), bw, btnRow.height());
        Cell(p, keepRect, PanelStyle::Duo::Line, s, !confirmDelete);
        Cell(p, deleteRect, QColor(220, 90, 100), s, confirmDelete);
        p.setFont(font(11));
        Shadow(p, keepRect, Qt::AlignCenter, "Keep it");
        Shadow(p, deleteRect, Qt::AlignCenter, "Delete");
    }
    if (!notice.isEmpty())
    {
        p.setFont(font(8));
        Shadow(p, upright ? R(12, listY + Slots * (rowH + gap) + 2, 336, 14) : R(252, 332, 364, 14), Qt::AlignCenter, notice, TextGrey);
    }
}
