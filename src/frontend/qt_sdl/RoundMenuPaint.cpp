/*
    Duotone: the round button and its menu, today's painting (GPL-3.0, same as melonDS). What they
    are: RoundMenu.h. The button's place is RoundMenu::layout's.
*/
#include "RoundMenu.h"

#include <algorithm>

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>

#include "PanelStyle.h"
#include "TouchControls.h"

using PanelStyle::PhoneCard;

namespace
{
// the labels, item for item (on a phone and a PC alike)
void Labels(const char* (&items)[RoundMenu::Items], bool inCoop, bool testBattle, bool inDevRoom)
{
    const char* const all[RoundMenu::Items] = {"Stat training", "Route Pokédex", "Touch screen", "Settings", inCoop ? "Co-op room" : "Co-op",
                                               inDevRoom ? "Leave dev room" : "Dev room",
                                               testBattle ? "End test battle" : "Test battles", "Debug report", "Save battle log", "Capture frames"};
    std::copy(std::begin(all), std::end(all), std::begin(items));
}

// the items' colours, item for item
const QColor& Colour(int i)
{
    static const QColor colors[RoundMenu::Items] = {QColor(240, 150, 60), QColor(72, 136, 232), QColor(96, 104, 128),
                                                    QColor(120, 96, 168), QColor(52, 168, 112), QColor(60, 150, 160), QColor(200, 120, 40),
                                                    QColor(150, 110, 90), QColor(90, 130, 150), QColor(176, 84, 120)};
    return colors[i];
}
}

// The menu on a phone: the window dimmed, a centred card (PhoneCard of the window less the
// cutout), MENU and a Close button along the top, the items as tiles in a grid (3 across held
// sideways, 2 upright), each at least 44 units tall; when they don't fit (a small window) the
// tiles scroll by dragging, with a thin bar at the right.
void RoundMenu::paintPhone(QPainter& p, int winW, int winH)
{
    const char* items[Items];
    Labels(items, host.game().coop, testBattle(), host.game().devRoom);
    stepFling();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRect(0, 0, winW, winH), QColor(12, 13, 19, 205));
    card = PhoneCard(TouchControls::FullArea(winW, winH).toRect());
    PanelStyle::DuoCard(p, card, std::min(card.width(), card.height()) * 0.06);
    const int unit = std::max(12, std::min(card.width() / 16, winH / 22));
    QFont font = p.font();

    // header: MENU, Close
    const int hh = std::max(44, int(unit * 2.4));
    QRect head(card.x() + unit * 0.7, card.y() + unit * 0.6, card.width() - unit * 1.4, hh);
    closeRect = QRect(head.right() - unit * 5.2, head.y(), unit * 5.2, hh);
    PanelStyle::GameButton(p, closeRect, QColor(96, 104, 128), hh * 0.3);
    PanelStyle::SetGameFont(font, std::max(16, int(hh * 0.45)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, closeRect, Qt::AlignCenter, "Close");
    PanelStyle::SetGameFont(font, std::max(16, int(unit * 1.2)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, QRect(head.x() + unit * 0.2, head.y(), closeRect.x() - head.x(), hh), Qt::AlignLeft | Qt::AlignVCenter,
                             host.game().inBattle ? "BATTLE MENU" : "MENU");
    const int n = count();
    if (cursor > n) cursor = n;
    if (cursor == n) PanelStyle::DuoHighlight(p, QRectF(closeRect).adjusted(-4, -4, 4, 4), hh * 0.3 + 4, 4);

    // the tiles
    body = QRect(head.x(), head.bottom() + 1 + unit * 0.7, head.width(), card.bottom() - head.bottom() - unit * 1.4);
    cols = winH > winW ? 2 : 3;
    const int rows = (n + cols - 1) / cols, gap = std::max(6, unit / 2);
    const int tw = (body.width() - (cols - 1) * gap) / cols;
    const int th = std::clamp((body.height() - (rows - 1) * gap) / std::max(1, rows), 44, int(unit * 5));
    pitch = th + gap;
    maxScroll = std::max<qreal>(0, rows * pitch - gap - body.height());
    scroll = std::clamp<qreal>(scroll, 0, maxScroll);
    // (a single short row, in battle: in the middle of the body)
    const int used = rows * th + (rows - 1) * gap;
    const int y0 = body.y() + (maxScroll > 0 ? 0 : std::max(0, (body.height() - used) / 2)) - int(scroll);
    for (QRect& r : itemRects) r = QRect();
    p.save();
    p.setClipRect(body.adjusted(-6, -6, 6, 6));   // (room for the highlight)
    for (int k = 0; k < n; k++)
    {
        const int i = item(k);
        QRect r(body.x() + (k % cols) * (tw + gap), y0 + (k / cols) * (th + gap), tw, th);
        if (cols > 1 && rows == 1 && n < cols)   // fewer than a row: centred
            r.translate((cols - n) * (tw + gap) / 2, 0);
        itemRects[i] = r;
        if (!r.intersects(body)) continue;
        PanelStyle::GameButton(p, r, Colour(i), std::min(th, tw) * 0.22);
        PanelStyle::SetGameFont(font, std::clamp(int(th * 0.3), 12, int(unit * 1.15)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, r.adjusted(unit / 2, 0, -unit / 2, 0), Qt::AlignCenter | Qt::TextWordWrap, QString::fromUtf8(items[i]));
        if (k == cursor) PanelStyle::DuoHighlight(p, QRectF(r).adjusted(-4, -4, 4, 4), std::min(th, tw) * 0.22 + 4, 4);
    }
    p.restore();
    if (maxScroll > 0)   // the scroll bar: where the tiles are
    {
        const qreal total = maxScroll + body.height();
        const qreal bh = std::max<qreal>(unit, body.height() * body.height() / total);
        const qreal by = body.y() + (body.height() - bh) * (scroll / maxScroll);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(230, 234, 246, 170));
        p.drawRoundedRect(QRectF(card.right() - unit * 0.55, by, unit * 0.25, bh), unit * 0.12, unit * 0.12);
    }
    p.restore();
}

void RoundMenu::paintButton(QPainter& p)
{
    for (QRect& r : itemRects) r = QRect();   // (paintOpen sets them again)
    // The fold (2026-12-02, docs/MENUS.md): on the map the feature menu lives in the X menu's
    // Duotone row, so a PC (X key / button) has no round button there, nor a phone whose
    // on-screen X is up; else a phone keeps it as a shortcut that opens the X menu.
    if (!buttonShown()) { buttonRect = QRect(); return; }   // ("Report saved", painted before, sat where it would be)
    const int d = buttonD;
    QPainterPath circle;
    circle.addEllipse(buttonRect);
    // the Duotone look: a dark disc, a blue-to-pink ring, soft white lines
    p.fillPath(circle, QColor(31, 36, 48, open ? 250 : 220));
    p.setPen(QPen(PanelStyle::Duo::Edge, std::max(2, d / 16) + 2));
    p.drawPath(circle);
    p.setPen(QPen(QBrush(PanelStyle::DuoGradient(buttonRect)), std::max(2, d / 16)));
    p.drawPath(circle);
    // three lines: "menu"
    p.setPen(QPen(PanelStyle::Duo::Pastel, std::max(2, d / 12), Qt::SolidLine, Qt::RoundCap));
    for (int k = -1; k <= 1; k++)
    {
        int y = buttonRect.center().y() + k * d / 5;
        p.drawLine(buttonRect.x() + d * 0.3, y, buttonRect.right() - d * 0.3, y);
    }
}

void RoundMenu::paintOpen(QPainter& p, int winW, int winH)
{
    if (open && TouchControls::PhoneLayout()) paintPhone(p, winW, winH);   // a phone: a card of big tiles
    else if (open)
    {
        const char* items[Items];
        Labels(items, host.game().coop, testBattle(), host.game().devRoom);
        const char* keys[Items] = {"T", "P", "Shift", "", "", "", "B", "F11", "", "F10"};
        int ih = std::max(30, int(winH * 0.085)), gap = ih / 5;
        // in battle only Debug report, Save battle log and Capture frames (the rest needs the map)
        // (in a test battle also End test battle)
        const int shownItems = count();
        // (rows smaller when they wouldn't fit between the button and the window's edge)
        const int room = atTop ? winH - buttonRect.bottom() - 4 : buttonRect.y() - 4;
        if (shownItems * (ih + gap) > room)
        {
            ih = std::max(18, room * 5 / (shownItems * 6));
            gap = ih / 5;
        }
        // the rows' width: 24% of the window, or wider when the longest label and its key letter
        // wouldn't both fit (an upright PC window: "End test battle" ran into "B", card b7wvfpev)
        QFont font = p.font();
        PanelStyle::SetGameFont(font, std::max(10, int(ih * 0.42)));
        const QFontMetrics labelFm(font);
        PanelStyle::SetGameFont(font, std::max(8, int(ih * 0.3)));
        const QFontMetrics keyFm(font);
        int textW = 0;
        for (int k = 0, i = 0; (i = item(k)) >= 0; k++)
            textW = std::max(textW, labelFm.horizontalAdvance(QString::fromUtf8(items[i])) + int(ih * 0.4)
                                        + keyFm.horizontalAdvance(keys[i]));
        const int iw = std::min(winW, std::max({160, int(winW * 0.24), textW + int(ih * 0.65) + 4}));
        // the rows as one block: below the button (above it at the window's foot), right-aligned to
        // it, or hanging right from it when that would cross the window's left edge (card 78kqnj0d);
        // then kept inside the window (when even 18 px rows don't fit, this moves them over the button)
        const int blockH = shownItems * ih + (shownItems - 1) * gap;
        const int rightAligned = buttonRect.right() + 1 - iw;
        QRect block(rightAligned < 0 ? buttonRect.x() : rightAligned,
                    atTop ? buttonRect.bottom() + 1 + gap : buttonRect.y() - gap - blockH, iw, blockH);
        block.moveTo(std::clamp(block.x(), 0, winW - iw), std::clamp(block.y(), 0, std::max(0, winH - blockH)));
        for (int k = 0, i = 0; (i = item(k)) >= 0; k++)
        {
            QRect r(block.x(), block.y() + k * (ih + gap), iw, ih);
            itemRects[i] = r;
            PanelStyle::GameButton(p, r, Colour(i), ih * 0.3);
            PanelStyle::SetGameFont(font, std::max(10, int(ih * 0.42)));
            p.setFont(font);
            PanelStyle::OutlinedText(p, r.adjusted(ih * 0.35, 0, -ih * 0.3, 0), Qt::AlignLeft | Qt::AlignVCenter,
                                     QString::fromUtf8(items[i]));
            PanelStyle::SetGameFont(font, std::max(8, int(ih * 0.3)));
            p.setFont(font);
            PanelStyle::OutlinedText(p, r.adjusted(ih * 0.35, 0, -ih * 0.3, 0), Qt::AlignRight | Qt::AlignVCenter,
                                     keys[i], QColor(230, 230, 240));
        }
    }
}
