/*
    Duotone: the co-op page's painting (GPL-3.0, same as melonDS). CoopPage.h; what the page
    does is in CoopPage.cpp.
*/
#include "CoopPage.h"

#include <algorithm>

#include <QDateTime>
#include <QFontMetrics>
#include <QPainterPath>

#include "PanelStyle.h"
#include "TouchControls.h"

void CoopPage::paint(QPainter& p, const AppView& v)
{
    if (art) { paintGear(p, v); return; }
    const int winW = v.winW, winH = v.winH;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRect(0, 0, winW, winH), QColor(12, 13, 19, 205));
    QRect card = TouchControls::PhoneLayout() ? PanelStyle::PhoneCard(TouchControls::FullArea(winW, winH).toRect()) : QRect(winW * 0.18, winH * 0.08, winW * 0.64, winH * 0.84);
    PanelStyle::DuoCard(p, card, winH * 0.03);
    // (a colour direction for Duotone's own row, developer mock-ups: MenuStyle::OwnColours)
    QColor coopRing = PanelStyle::Duo::Pink, coopMain(52, 168, 112), coopHead = Qt::white;
    if (MenuStyle::OwnPalette() != 0)
    {
        const MenuStyle::OwnTone o = MenuStyle::OwnColours(2, MenuStyle::CurrentRosa());
        coopRing = o.bright;
        coopHead = o.bright;
        coopMain = QColor::fromRgbF(o.dark.redF() * 0.6 + o.bright.redF() * 0.4, o.dark.greenF() * 0.6 + o.bright.greenF() * 0.4, o.dark.blueF() * 0.6 + o.bright.blueF() * 0.4);
    }
    const int unit = winH / 22;
    QFont font = p.font();
    PanelStyle::SetGameFont(font, unit);
    p.setFont(font);
    PanelStyle::OutlinedText(p, QRect(card.x(), card.y() + unit * 0.4, card.width(), unit * 1.4), Qt::AlignCenter,
                             view == 1 ? "JOIN A ROOM" : view == 2 ? "GAMES NEARBY" : view == 3 ? "JOIN BY ADDRESS" : "CO-OP", coopHead);

    CoopSession::Status cs = coop.status();
    std::vector<CoopItem> items = itemList();
    rects.assign(items.size(), QRect());
    if (cursor >= int(items.size())) cursor = 0;
    auto highlight = [&](const QRect& r, qreal radius) {
        QPainterPath hl;
        hl.addRoundedRect(QRectF(r).adjusted(-5, -5, 5, 5), radius + 5, radius + 5);
        p.setPen(QPen(coopRing, 5));
        p.setBrush(Qt::NoBrush);
        p.drawPath(hl);
    };
    // the line under the title: the room, or what happened (a host: two more lines, the addresses to type and the port note)
    QString info, infoLine2, infoLine3;
    if (view == 1)
        info = manualAddr.empty() ? QString("Type the code your friend sees on their Co-op page")
                                      : QString("The room code at %1 (port %2; fills in by itself if the game answers), or Create room there").arg(QString::fromStdString(manualAddr)).arg(QString::fromStdString(manualAddr).section(':', 1, 1));
    else if (view == 2)
        info = games.empty() ? QString("Looking for games on this Wi-Fi%1").arg(QString(".").repeated(int(1 + (QDateTime::currentMSecsSinceEpoch() / 500) % 3)))
                                 : QString("Tap a game to join it");
    else if (view == 3) info = "Type the address the host sees on their Co-op page";
    else if (cs.phase == CoopSession::Connected && cs.lanHost)
    {
        QString who = cs.peers.empty() ? QString("waiting for players%1").arg(QString(".").repeated(int(1 + (QDateTime::currentMSecsSinceEpoch() / 500) % 3)))
                                       : QString::fromStdString(cs.peers[0].name) + " is here";
        info = QString("Room %1  ·  %2").arg(QString::fromStdString(cs.room)).arg(who);
        // the addresses a friend types, with the port (not always 7777: a relay may hold it)
        const QString port = QString::number(cs.hostPort);
        QStringList where;
        where << (cs.lanAddress.empty() ? QString("no Wi-Fi address") : QString("Wi-Fi %1:%2").arg(QString::fromStdString(cs.lanAddress)).arg(port));
        if (!cs.tailAddress.empty()) where << QString("over the internet (Tailscale) %1:%2").arg(QString::fromStdString(cs.tailAddress)).arg(port);
        infoLine2 = where.join("  ·  ");
        if (cs.portMoved) infoLine3 = QString("Port 7777 is in use, so this game hosts on port %1").arg(port);
    }
    else if (cs.phase == CoopSession::Connected)
    {
        QString who = cs.peers.empty() ? QString("waiting for a friend to join") : QString::fromStdString(cs.peers[0].name) + " is here";
        info = QString("Room %1  ·  %2  ·  %3").arg(QString::fromStdString(cs.room))
                   .arg(cs.host ? "you're the host" : "you joined").arg(who);
    }
    else if (cs.phase != CoopSession::Off) info = QString::fromStdString(cs.message);
    else info = "Same Wi-Fi: one of you hosts, the other finds it under Games nearby";
    PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.62)));
    p.setFont(font);
    QRect infoRect(card.x() + unit, card.y() + unit * 1.8, card.width() - 2 * unit, unit * 1.1);
    // words too long for one line (why a join failed) take as many as they need, and what is under them moves down
    const int infoFlags = Qt::AlignCenter | Qt::TextWordWrap;
    const bool infoFits = p.fontMetrics().horizontalAdvance(info) <= infoRect.width();
    const int infoMore = infoFits ? 0 : std::max(0, p.fontMetrics().boundingRect(infoRect, infoFlags, info).height() - infoRect.height());
    infoRect.setHeight(infoRect.height() + infoMore);
    PanelStyle::OutlinedText(p, infoRect, infoFlags, info, QColor(200, 240, 220));
    if (!infoLine2.isEmpty())
    {
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.55)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(infoRect.x(), infoRect.bottom() - unit * 0.1, infoRect.width(), unit * 0.8), Qt::AlignCenter, infoLine2, QColor(255, 224, 120));
        if (!infoLine3.isEmpty())
            PanelStyle::OutlinedText(p, QRect(infoRect.x(), infoRect.bottom() + unit * 0.65, infoRect.width(), unit * 0.8), Qt::AlignCenter, infoLine3, QColor(255, 190, 160));
        PanelStyle::SetGameFont(font, unit);
        p.setFont(font);
    }

    QRect body = card.adjusted(unit, infoMore + unit * (infoLine2.isEmpty() ? 3.2 : infoLine3.isEmpty() ? 3.7 : 4.4), -unit, -unit * 1.8);
    if ((view == 1 || view == 3) && TouchControls::PhoneLayout())
    {
        // a phone: the keys get the right of the card at full height (they were ~30 units tall
        // under the code), what's typed and Delete / Join / Back stacked on the left
        const int gap = std::max(6, unit / 2);
        const QRect left(body.x(), body.y(), int(body.width() * 0.32), body.height());
        const QRect right(left.right() + 1 + unit, body.y(), body.right() - left.right() - unit, body.height());
        const int eh = int(unit * 2.4);
        if (view == 1)   // the code so far: four boxes
        {
            const int bw = std::min(int(unit * 2.4), (left.width() - 3 * gap) / 4);
            const int x0 = left.center().x() - (4 * bw + 3 * gap) / 2;
            PanelStyle::SetGameFont(font, int(unit * 1.4));
            p.setFont(font);
            for (int k = 0; k < 4; k++)
            {
                QRect b(x0 + k * (bw + gap), left.y(), bw, eh);
                PanelStyle::GameButton(p, b, k == code.size() ? QColor(90, 150, 120) : QColor(60, 72, 70), unit * 0.3);
                if (k < code.size()) PanelStyle::OutlinedText(p, b, Qt::AlignCenter, QString(code[k]));
            }
        }
        else   // the address so far, its text made smaller until it fits
        {
            QRect b(left.x(), left.y(), left.width(), eh);
            PanelStyle::GameButton(p, b, QColor(60, 72, 70), unit * 0.3);
            const QString t = addr.isEmpty() ? QString("192.168.1.20") : addr + "_";
            int px = int(unit * 1.4);
            for (; px > 10; px--)
            {
                PanelStyle::SetGameFont(font, px);
                if (QFontMetrics(font).horizontalAdvance(t) <= b.width() - unit) break;
            }
            p.setFont(font);
            PanelStyle::OutlinedText(p, b, Qt::AlignCenter, t, addr.isEmpty() ? QColor(130, 140, 150) : Qt::white);
        }
        const int cols = view == 1 ? 8 : 3;
        const int keys = int(items.size()) - 3, rows = (keys + cols - 1) / cols;
        const int kh = std::min(int(unit * 2.8), (right.height() - (rows - 1) * gap) / rows);
        const int kw = std::min(int(unit * 5), (right.width() - (cols - 1) * gap) / cols);
        const int kx = right.center().x() - (cols * kw + (cols - 1) * gap) / 2;
        PanelStyle::SetGameFont(font, std::max(12, int(std::min(kh, kw) * 0.5)));
        p.setFont(font);
        for (int k = 0; k < keys; k++)
        {
            QRect r(kx + (k % cols) * (kw + gap), right.y() + (k / cols) * (kh + gap), kw, kh);
            if (items[k].action == CoopAddrPaste) r.setWidth(cols * kw + (cols - 1) * gap);   // (the keypad's width)
            rects[k] = r;
            PanelStyle::GameButton(p, r, QColor(72, 96, 152), std::min(kh, kw) * 0.25, items[k].enabled);
            PanelStyle::OutlinedText(p, r, Qt::AlignCenter, items[k].label, items[k].enabled ? Qt::white : QColor(150, 150, 160));
            if (k == cursor) highlight(r, std::min(kh, kw) * 0.25);
        }
        // Delete / Join (Next) / Back, under what's typed
        const int top = left.y() + eh + unit, bh2 = std::min(int(unit * 2.6), (left.bottom() - top - 2 * gap) / 3);
        static const QColor btnCols[3] = {QColor(150, 90, 80), QColor(52, 168, 112), QColor(96, 104, 128)};
        PanelStyle::SetGameFont(font, std::max(12, int(bh2 * 0.4)));
        p.setFont(font);
        for (int k = 0; k < 3; k++)
        {
            QRect r(left.x(), top + k * (bh2 + gap), left.width(), bh2);
            rects[keys + k] = r;
            PanelStyle::GameButton(p, r, btnCols[k], bh2 * 0.3, items[keys + k].enabled);
            PanelStyle::OutlinedText(p, r, Qt::AlignCenter, items[keys + k].label, items[keys + k].enabled ? Qt::white : QColor(150, 150, 160));
            if (keys + k == cursor) highlight(r, bh2 * 0.3);
        }
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.55)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(card.x(), card.bottom() - unit * 1.4, card.width(), unit), Qt::AlignCenter,
                                 "Tap the keys    B: back", QColor(220, 220, 230));
        p.restore();
        return;
    }
    if (view == 1 || view == 3)
    {
        const int bw = unit * 2, bh = int(unit * 2.4), gap = unit / 2;
        PanelStyle::SetGameFont(font, int(unit * 1.4));
        p.setFont(font);
        if (view == 1)   // the code so far: four boxes
        {
            int x0 = body.center().x() - (4 * bw + 3 * gap) / 2;
            for (int k = 0; k < 4; k++)
            {
                QRect b(x0 + k * (bw + gap), body.y(), bw, bh);
                PanelStyle::GameButton(p, b, k == code.size() ? QColor(90, 150, 120) : QColor(60, 72, 70), unit * 0.3);
                if (k < code.size()) PanelStyle::OutlinedText(p, b, Qt::AlignCenter, QString(code[k]));
            }
        }
        else   // the address so far, in one wide box
        {
            QRect b(body.center().x() - unit * 8, body.y(), unit * 16, bh);
            PanelStyle::GameButton(p, b, QColor(60, 72, 70), unit * 0.3);
            PanelStyle::OutlinedText(p, b, Qt::AlignCenter, addr.isEmpty() ? QString("192.168.1.20") : addr + "_",
                                     addr.isEmpty() ? QColor(130, 140, 150) : Qt::white);
        }
        // the keys: 8 a row (letters) or 3 (the number pad)
        const int cols = view == 1 ? 8 : 3;
        const int keys = int(items.size()) - 3, rows = (keys + cols - 1) / cols;   // (the address pad: Paste alone on its row)
        QRect grid(body.x(), body.y() + bh + unit, body.width(), body.height() - bh - unit * 2 - int(unit * 1.8));
        if (view == 3) grid = QRect(body.center().x() - unit * 7, grid.y(), unit * 14, grid.height());
        const int kw = (grid.width() - (cols - 1) * gap) / cols, kh = std::min(int(unit * 1.8), (grid.height() - (rows - 1) * gap) / rows);
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(kh * 0.5)));
        p.setFont(font);
        for (int k = 0; k < keys; k++)
        {
            QRect r(grid.x() + (k % cols) * (kw + gap), grid.y() + (k / cols) * (kh + gap), kw, kh);
            if (items[k].action == CoopAddrPaste) r.setWidth(cols * kw + (cols - 1) * gap);   // (the keypad's width)
            rects[k] = r;
            PanelStyle::GameButton(p, r, QColor(72, 96, 152), kh * 0.25, items[k].enabled);
            PanelStyle::OutlinedText(p, r, Qt::AlignCenter, items[k].label, items[k].enabled ? Qt::white : QColor(150, 150, 160));
            if (k == cursor) highlight(r, kh * 0.25);
        }
        // Delete / Join / Back
        const int y = grid.y() + rows * (kh + gap) + unit / 2, w3 = (body.width() - 2 * gap) / 3;
        static const QColor btnCols[3] = {QColor(150, 90, 80), QColor(52, 168, 112), QColor(96, 104, 128)};
        for (int k = 0; k < 3; k++)
        {
            QRect r(body.x() + k * (w3 + gap), y, w3, kh);
            rects[keys + k] = r;
            PanelStyle::GameButton(p, r, btnCols[k], kh * 0.3, items[keys + k].enabled);
            PanelStyle::OutlinedText(p, r, Qt::AlignCenter, items[keys + k].label, items[keys + k].enabled ? Qt::white : QColor(150, 150, 160));
            if (keys + k == cursor) highlight(r, kh * 0.3);
        }
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.55)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(card.x(), card.bottom() - unit * 1.4, card.width(), unit), Qt::AlignCenter,
                                 view == 1 ? "Keyboard or tap: letters    Backspace: delete    Enter: join    B / Esc: back"
                                               : "Keyboard or tap: numbers    Backspace: delete    Enter: next    B / Esc: back", QColor(220, 220, 230));
        p.restore();
        return;
    }
    // rows (settings: value with arrows) and buttons
    const int n = int(items.size());
    int rh = std::min(int(unit * 2.2), body.height() / std::max(n, 4) - unit / 3);
    // a phone: the buttons two to a row (settings and games keep a whole row), the rows as tall as
    // fit (they were ~36 units: six rows of buttons one under another)
    std::vector<QRect> phoneRects;
    if (TouchControls::PhoneLayout())
    {
        auto wide = [&](const CoopItem& it) {
            return it.action == CoopWild || it.action == CoopRoller || it.action == CoopTrainers || it.action == CoopFF || it.action == CoopLanJoin
                || it.action == CoopCopyWifi || it.action == CoopCopyTail;
        };
        std::vector<std::pair<int, int>> place;   // item -> (row, column: -1 whole row, 0 / 1 half)
        int row = 0;
        for (int i = 0; i < n; i++)
        {
            if (wide(items[i])) { place.push_back({row++, -1}); continue; }
            const bool pair = i + 1 < n && !wide(items[i + 1]);
            if (pair) { place.push_back({row, 0}); place.push_back({row++, 1}); i++; }
            else place.push_back({row++, -1});
        }
        const int gap = unit / 3;
        rh = std::min(int(unit * 2.6), (body.height() - (row - 1) * gap) / std::max(1, row));
        const int hw = (body.width() - unit) / 2;
        for (int i = 0; i < n; i++)
        {
            const auto [rw, col] = place[i];
            const int y = body.y() + rw * (rh + gap);
            const bool lone = col < 0 && !wide(items[i]);
            phoneRects.push_back(col < 0 ? (lone ? QRect(body.center().x() - hw / 2, y, hw, rh) : QRect(body.x(), y, body.width(), rh))
                                         : QRect(body.x() + col * (hw + unit), y, hw, rh));
        }
    }
    for (int i = 0; i < n; i++)
    {
        const CoopItem& it = items[i];
        QRect r(body.x(), body.y() + i * (rh + unit / 3), body.width(), rh);
        bool isSetting = it.action == CoopWild || it.action == CoopRoller || it.action == CoopTrainers || it.action == CoopFF;
        const bool isGame = it.action == CoopLanJoin || it.action == CoopCopyWifi || it.action == CoopCopyTail;   // a game nearby: its host's name, then room, players, address
        if (!isSetting && !isGame) r = QRect(body.center().x() - unit * 7, r.y(), unit * 14, rh);
        if (!phoneRects.empty()) r = phoneRects[i];
        rects[i] = r;
        QColor col = isSetting ? QColor(72, 96, 152) : isGame ? coopMain
                   : it.action == CoopLeave || it.action == CoopCancel ? QColor(170, 80, 70)
                   : it.action == CoopClose || it.action == CoopBack ? QColor(96, 104, 128) : coopMain;
        PanelStyle::GameButton(p, r, it.enabled ? col : QColor(70, 72, 84), rh * 0.3, it.enabled);
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(rh * 0.38)));
        p.setFont(font);
        QRect in = r.adjusted(rh * 0.4, 0, -rh * 0.4, 0);
        const QColor text = it.enabled ? Qt::white : QColor(170, 170, 180);
        if (isSetting)
        {
            PanelStyle::OutlinedText(p, in, Qt::AlignLeft | Qt::AlignVCenter, it.label, text);
            QString v = it.enabled ? QString("◀  %1  ▶").arg(it.value) : it.value;
            PanelStyle::OutlinedText(p, in, Qt::AlignRight | Qt::AlignVCenter, v, it.enabled ? QColor(255, 224, 120) : QColor(190, 190, 200));
        }
        else if (isGame)
        {
            PanelStyle::OutlinedText(p, in, Qt::AlignLeft | Qt::AlignVCenter, it.label, text);
            const bool justCopied = (it.action == CoopCopyWifi && copied == 1) || (it.action == CoopCopyTail && copied == 2);
            PanelStyle::OutlinedText(p, in, Qt::AlignRight | Qt::AlignVCenter, justCopied ? QString("Copied") : it.value,
                                     justCopied ? QColor(255, 224, 120) : it.enabled ? QColor(210, 240, 225) : QColor(255, 180, 160));
        }
        else PanelStyle::OutlinedText(p, r, Qt::AlignCenter, it.label, text);
        if (i == cursor) highlight(r, rh * 0.3);
    }
    QString hint = view == 2 ? "Same Wi-Fi only    Not listed? Join by address    B: back"
                 : cs.phase == CoopSession::Connected && cs.lanHost ? "Friends on this Wi-Fi find you under Games nearby    B: close"
                 : cs.phase == CoopSession::Connected && !cs.host ? "Only the host can change the room's settings    B: close"
                 : "Up/Down: choose    Left/Right or tap: change    B: close";
    PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.55)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, QRect(card.x(), card.bottom() - unit * 1.4, card.width(), unit), Qt::AlignCenter, hint, QColor(220, 220, 230));
    p.restore();
}
