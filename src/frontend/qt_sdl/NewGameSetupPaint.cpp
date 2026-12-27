/*
    Duotone: the new-game setup page's painting (GPL-3.0, same as melonDS).
    NewGameSetup.h. The places it fills (presetRects, rowRects, ...) are what NewGameSetup.cpp taps
    and reports; the drawing its picker shares (NewGamePage's Fit and Text) is here too.
*/
#include "NewGameSetup.h"

#include <QFontMetrics>
#include <algorithm>
#include <cmath>

#include "MenuScreens.h"
#include "NewGameWords.h"
#include "PanelStyle.h"
#include "TouchControls.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace NewGameWords;

namespace NewGamePage
{
Canvas Fit(int winW, int winH, qreal w, qreal h)
{
    const QRectF area = PhoneLayout() ? TouchControls::ContentArea(winW, winH) : QRectF(0, 0, winW, winH);   // (clear of the cutout and the corners)
    Canvas cv;
    cv.s = std::min(area.width() / w, area.height() / h);
    cv.o = QPointF(area.x() + (area.width() - w * cv.s) / 2, area.y() + (area.height() - h * cv.s) / 2);
    return cv;
}

// the pixel font at `px` canvas units with a faint shadow, in device pixels (PanelStyle::DeviceScale)
void Text(QPainter& p, const QRectF& r, int flags, const QString& s, qreal px, qreal scale, const QColor& c)
{
    const qreal d = DeviceScale(p);
    // (a phone: the menus' text rule, MenuStyle::FontPx: bigger, never under the minimum)
    const qreal size = PhoneLayout() ? std::max(MenuStyle::PhoneTextMin(), px * scale * MenuStyle::PhoneTextScale()) : px * scale;
    const QFont f = DeviceGameFont(p, size, d);
    const QRectF rd(r.x() * d, r.y() * d, r.width() * d, r.height() * d);
    const QString t = flags & Qt::TextWordWrap ? s : QFontMetrics(f).elidedText(s, Qt::ElideRight, int(rd.width()));
    const qreal sh = std::round(std::max<qreal>(1, scale * 0.8) * d);
    p.save();
    p.scale(1 / d, 1 / d);
    p.setFont(f);
    p.setPen(QColor(0, 0, 0, 150));
    p.drawText(rd.translated(sh, sh), flags, t);
    p.setPen(c);
    p.drawText(rd, flags, t);
    p.restore();
}

}   // namespace NewGamePage

using namespace NewGamePage;

namespace
{
// The canvas (scaled to fit): sideways (NewGamePage::LandW x LandH), or upright on a phone held that way
// (upright with the Pocket Dimension's row: its height more)
constexpr qreal UpW = 360, UpH = 760, UpPocketH = 44;

// an on / off switch: a rounded track (green when on), the knob at that end, ON / OFF on the track
void Switch(QPainter& p, const QRectF& r, bool on, qreal s)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(on ? Duo::Green.lighter(115) : Duo::Line, std::max<qreal>(1.5, 1.5 * s)));
    p.setBrush(on ? Duo::Green.darker(170) : Duo::Card2);
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    const qreal k = r.height() - 6 * s;
    const QRectF knob(on ? r.right() - 3 * s - k : r.x() + 3 * s, r.y() + 3 * s, k, k);
    p.setPen(QPen(Duo::Edge, std::max<qreal>(1, s)));
    p.setBrush(on ? Duo::Green : Duo::Dim);
    p.drawEllipse(knob);
    p.restore();
    const QRectF label = on ? QRectF(r.x() + 6 * s, r.y(), r.width() - k - 12 * s, r.height())
                            : QRectF(knob.right() + 3 * s, r.y(), r.right() - knob.right() - 9 * s, r.height());
    Text(p, label, Qt::AlignCenter, on ? "ON" : "OFF", r.height() / s * 0.5, s, on ? Duo::Text : Duo::Dim);
}

// a row the player can switch: its outlined box
void SwitchRow(QPainter& p, const QRectF& r, qreal s)
{
    p.save();
    p.setPen(QPen(Duo::Line, std::max<qreal>(1, s)));
    p.setBrush(QColor(31, 36, 48));
    p.drawRoundedRect(r, 9 * s, 9 * s);
    p.restore();
}
}

void NewGameSetup::paintScreen(QPainter& p, int winW, int winH)
{
    p.save();
    p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);
    const QRectF area0 = PhoneLayout() ? TouchControls::ContentArea(winW, winH) : QRectF(0, 0, winW, winH);   // (clear of the cutout and the corners)
    upright = area0.height() > area0.width();
    const qreal vw = upright ? UpW : LandW, vh = upright ? UpH + (pocketOffered ? UpPocketH : 0) : LandH;
    Canvas cv;
    cv.s = std::min(area0.width() / vw, area0.height() / vh);
    cv.o = QPointF(area0.x() + (area0.width() - vw * cv.s) / 2, area0.y() + (area0.height() - vh * cv.s) / 2);
    const qreal s = scale = cv.s;
    p.setRenderHint(QPainter::Antialiasing);
    const u16 b = bits();
    const bool custom = preset == PresetCustom;

    // the canvas follows the mockup (1024 x 576 sideways; upright: presets stacked above the list)
    QRectF titleR, noteR, listCard, startLabel;
    qreal presetH;
    // the start rows (2026-12-02): label + three chips each; the starter / partner rows only for Veteran
    qreal modeX, modeW, modeY[3], modeH[3], labelW;
    if (!upright)
    {
        titleR = cv.r(40, 26, 380, 40);
        presetH = 66;
        for (int i = 0; i < Presets; i++) presetRects[i] = cv.r(40, 78 + i * (presetH + 10), 380, presetH);
        startLabel = cv.r(40, 308, 380, 22);
        modeX = 40; modeW = 380; labelW = 0;
        modeY[0] = 334; modeH[0] = 40; modeY[1] = 384; modeH[1] = 36; modeY[2] = 428; modeH[2] = 36;
        noteR = cv.r(40, 520, 380, 24);
        listCard = cv.r(444, 28, 540, 520);
    }
    else
    {
        titleR = cv.r(20, 16, 320, 30);
        presetH = 54;
        for (int i = 0; i < Presets; i++) presetRects[i] = cv.r(20, 52 + i * (presetH + 6), 320, presetH);
        startLabel = cv.r(20, 232, 320, 18);
        modeX = 20; modeW = 320; labelW = 0;
        modeY[0] = 252; modeH[0] = 34; modeY[1] = 292; modeH[1] = 30; modeY[2] = 328; modeH[2] = 30;
        listCard = cv.r(20, 366, 320, vh - UpH + 350);
        noteR = cv.r(20, vh - UpH + 724, 320, 24);
    }
    Text(p, titleR, Qt::AlignLeft | Qt::AlignVCenter, "How do you want to play?", upright ? 20 : 30, s, Duo::Text);
    for (int i = 0; i < Presets; i++)
    {
        const QRectF& r = presetRects[i];
        const bool sel = i == preset;
        p.save();
        p.setPen(QPen(sel ? Duo::Pink : Duo::Line, std::max<qreal>(1.5, 2 * s)));
        p.setBrush(QColor(31, 36, 48));
        p.drawRoundedRect(r, 12 * s, 12 * s);
        if (sel)   // the chosen one: a blue ring round its pink edge
        {
            p.setPen(QPen(Duo::Blue, std::max<qreal>(2, 3 * s)));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(r.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 14 * s, 14 * s);
        }
        p.restore();
        Text(p, QRectF(r.x() + 16 * s, r.y() + (upright ? 9 : 13) * s, r.width() - 32 * s, 26 * s), Qt::AlignLeft | Qt::AlignVCenter,
             PresetText[i].name, upright ? 17 : 21, s, Duo::Text);
        Text(p, QRectF(r.x() + 16 * s, r.y() + (upright ? 30 : 38) * s, r.width() - 28 * s, (upright ? 22 : 26) * s),
             Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, PresetText[i].line, upright ? 11 : 14, s, Duo::Dim);
    }
    // how the story starts: three chips; Veteran adds the starter's and the partner's
    Text(p, startLabel, Qt::AlignLeft | Qt::AlignVCenter, "How the story starts", upright ? 12 : 15, s, Duo::Dim);
    for (int r = 0; r < 3; r++)
    {
        const bool shownRow = r == 0 || mode == ModeVeteran;
        const qreal gap = 8, cw = (modeW - labelW - 2 * gap) / 3;
        for (int i = 0; i < 3; i++)
        {
            modeRects[r][i] = shownRow ? cv.r(modeX + labelW + i * (cw + gap), modeY[r], cw, modeH[r]) : QRectF();
            if (!shownRow) continue;
            const QRectF& c = modeRects[r][i];
            const bool sel = (r == 0 ? mode : r == 1 ? starter : partner) == i;
            p.save();
            p.setPen(QPen(sel ? Duo::Pink : Duo::Line, std::max<qreal>(1.5, 2 * s)));
            p.setBrush(QColor(31, 36, 48));
            p.drawRoundedRect(c, 9 * s, 9 * s);
            if (sel)
            {
                p.setPen(QPen(Duo::Blue, std::max<qreal>(2, 2.5 * s)));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(c.adjusted(-2.5 * s, -2.5 * s, 2.5 * s, 2.5 * s), 11 * s, 11 * s);
            }
            QRectF tr = c;
            if (r > 0)   // a dot in the Pokémon's type colour
            {
                const Pick& pk = r == 1 ? Starters[i] : Partners[i];
                p.setPen(Qt::NoPen);
                p.setBrush(pk.colour);
                const qreal d = 5 * s;
                p.drawEllipse(QPointF(c.x() + 12 * s, c.center().y()), d, d);
                tr = c.adjusted(18 * s, 0, 0, 0);
            }
            p.restore();
            const char* name = r == 0 ? ModeText[i].name : r == 1 ? Starters[i].name : Partners[i].name;
            Text(p, tr, Qt::AlignCenter, QString::fromUtf8(name), r == 0 ? (upright ? 13 : 16) : (upright ? 12 : 14), s,
                 sel ? Duo::Text : Duo::Dim);
        }
    }
    Text(p, noteR, Qt::AlignLeft | Qt::AlignVCenter, "You can't change these after you start.", upright ? 12 : 14, s, Duo::Dim);

    // "In this game": a card with the blue-to-pink top line
    cardRect = listCard;
    DuoCard(p, listCard, 14 * s, 250);
    const qreal lx = listCard.x() + 22 * s, lw = listCard.width() - 44 * s;
    qreal y = listCard.y() + 20 * s;
    Text(p, QRectF(lx, y, lw, 18 * s), Qt::AlignLeft | Qt::AlignVCenter, custom ? "In this game · tap to turn on / off" : "In this game",
         15, s, Duo::Dim);
    y += 30 * s;
    const qreal rowH = (upright ? 34 : 44) * s;
    for (int i = 0; i < Features; i++)
    {
        const bool on = !(b & (1 << i));
        const QRectF r(lx - 8 * s, y + i * rowH, lw + 16 * s, rowH - 6 * s);
        rowRects[i] = custom ? r : QRectF();
        if (custom) SwitchRow(p, r, s);
        const qreal cy = r.center().y();
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(on ? Duo::Green : Duo::Line);
        p.drawEllipse(QPointF(lx + 7 * s, cy), 7 * s, 7 * s);
        p.restore();
        const QRectF sw(r.right() - 76 * s, cy - 12 * s, 66 * s, 24 * s);
        Text(p, QRectF(lx + 24 * s, cy - 12 * s, (custom ? sw.left() : r.right() - 50 * s) - lx - 30 * s, 24 * s),
             Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(::Features[i].name), upright ? 15 : 19, s, on ? Duo::Text : Duo::Dim);
        if (custom) Switch(p, sw, on, s);
        else Text(p, QRectF(r.right() - 60 * s, cy - 12 * s, 50 * s, 24 * s), Qt::AlignRight | Qt::AlignVCenter,
                  on ? "On" : "Off", 15, s, on ? Duo::Green : Duo::Dim);
    }
    y += Features * rowH + 6 * s;
    pocketRect = pocketOffered ? QRectF(lx - 8 * s, y, lw + 16 * s, (upright ? UpPocketH - 6 : 52) * s) : QRectF();
    if (pocketOffered)
    {
        paintPocketRow(p, pocketRect);
        y = pocketRect.bottom() + (upright ? 6 : 12) * s;
    }
    // the explanation of what this choice means
    const qreal startH = (upright ? 46 : 46) * s;
    const qreal boxBottom = listCard.bottom() - 20 * s - startH - 14 * s;
    const QRectF ex(lx, y, lw, std::max<qreal>(40 * s, boxBottom - y));
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(31, 36, 48));
    p.drawRoundedRect(ex, 10 * s, 10 * s);
    p.restore();
    const QRectF exIn = upright ? ex.adjusted(14 * s, 7 * s, -14 * s, -10 * s) : ex.adjusted(14 * s, 12 * s, -14 * s, -10 * s);   // (upright: four whole lines)
    Text(p, exIn, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, explanation(),
         upright ? 12 : 14, s, Duo::Dim);
    startRect = upright ? QRectF(lx, listCard.bottom() - 20 * s - startH, lw, startH)
                        : QRectF(listCard.right() - 22 * s - 170 * s, listCard.bottom() - 20 * s - startH, 170 * s, startH);
    GameButton(p, startRect.toRect(), Duo::Green, 10 * s, !startPressed);
    Text(p, startRect, Qt::AlignCenter, startPressed ? "Starting…" : "Start", 20, s, startPressed ? Duo::Dim : Duo::Text);

    if (padShown && !startPressed)   // what the controller is on
    {
        const QRectF h = area == AreaPresets ? presetRects[preset] : area == AreaRows ? rowRects[row] : area == AreaPocket ? pocketRect
                       : area == AreaMode ? modeRects[modeRow][modeRow == 0 ? mode : modeRow == 1 ? starter : partner] : startRect;
        if (!h.isEmpty()) DuoHighlight(p, h.adjusted(-5 * s, -5 * s, 5 * s, 5 * s), 14 * s, std::max<qreal>(3, 3 * s));
    }
    p.restore();
}

// The Pocket Dimension's row: a switch in every preset, its WIP tag, and what the player should know
void NewGameSetup::paintPocketRow(QPainter& p, const QRectF& r)
{
    const qreal s = scale, x = r.x() + 14 * s, nameH = (upright ? 20 : 26) * s;
    SwitchRow(p, r, s);
    const QRectF sw(r.right() - 76 * s, r.center().y() - 12 * s, 66 * s, 24 * s);
    const QRectF tag(sw.left() - 58 * s, r.center().y() - 11 * s, 46 * s, 22 * s);
    const QRectF words(x, r.y() + 3 * s, tag.left() - 8 * s - x, r.height() - 6 * s);
    Text(p, QRectF(words.x(), words.y(), words.width(), nameH), Qt::AlignLeft | Qt::AlignVCenter, PocketName,
         upright ? 14 : 19, s, pocket ? Duo::Text : Duo::Dim);
    Text(p, QRectF(words.x(), words.y() + nameH, words.width(), words.height() - nameH), Qt::AlignLeft | Qt::AlignVCenter,
         upright ? PocketNoteUpright : PocketNote, upright ? 10 : 13, s, Duo::Dim);
    p.save();
    p.setPen(QPen(Duo::Amber, std::max<qreal>(1.5, 1.5 * s)));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(tag, 6 * s, 6 * s);
    p.restore();
    Text(p, tag, Qt::AlignCenter, "WIP", 13, s, Duo::Amber);
    Switch(p, sw, pocket, s);
}
