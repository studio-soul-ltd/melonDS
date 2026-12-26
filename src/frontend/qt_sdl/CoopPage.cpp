/*
    Duotone: the co-op page (GPL-3.0, same as melonDS). CoopPage.h.
*/
#include "CoopPage.h"

#include <algorithm>
#include <cstring>

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QPainterPath>
#include <QRegularExpression>
#include <QThread>

#include "PanelStyle.h"
#include "TouchControls.h"

using namespace melonDS;

static const char* const RoomCodeLetters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   // coop_protocol::ROOM_CODE_LETTERS

void CoopPage::open(int at)
{
    openNow = true;
    view = std::clamp(at, 0, 3);
    cursor = 0;
    readRelaySet();
}

void CoopPage::readRelaySet()
{
    std::string address, name;
    readConfig(address, name);
    relaySet = !address.empty() && address != UnsetRelay;
}

bool CoopPage::buttons(const AppFrame&, u32&, const AppButtons& b)
{
    if (!openNow) return false;
    const u32 pressedNow = b.pressed;
    const u32 BtnA = 1 << 0, BtnB = 1 << 1, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;
    if (copied && QDateTime::currentMSecsSinceEpoch() - copiedAt > 2000) copied = 0;
    // games nearby: the list as heard now (a few times a second, so rows don't jump about)
    if (view == 2 && --gamesAge <= 0)
    {
        games = coop.nearby();
        gamesAge = 15;
    }
    // the room code typed for an address: filled in by itself once that game answers us
    if (view == 1 && !manualAddr.empty() && code.isEmpty() && --gamesAge <= 0)
    {
        gamesAge = 15;
        const std::string ip = manualAddr.substr(0, manualAddr.find(':'));
        for (const CoopSession::LanGame& g : coop.nearby())
            if (g.address.substr(0, g.address.find(':')) == ip && g.compatible)
            {
                manualAddr = g.address;   // its real port too
                code = QString::fromStdString(g.room).left(4);
                cursor = int(itemList().size()) - 2;   // on Join
                break;
            }
    }
    int n = int(itemList().size());
    if (view == 1 || view == 3)   // the keyboards: 8 keys a row (code) or 3 (address), then Delete / Join or Next / Back
    {
        const int keys = n - 3, cols = view == 1 ? 8 : 3, rows = (keys + cols - 1) / cols;   // (a last row may be short: Paste)
        auto move = [&](int dx, int dy) {
            if (cursor < keys)
            {
                int r = cursor / cols, c = cursor % cols;
                if (dy > 0 && r == rows - 1) { cursor = keys + std::min(2, c * 3 / cols); return; }
                r = (r + dy + rows) % rows; c = (c + dx + cols) % cols;
                cursor = std::min(r * cols + c, keys - 1);
            }
            else if (dy < 0) cursor = std::min((rows - 1) * cols + (cursor - keys) * cols / 3, keys - 1);
            else if (dx) cursor = keys + (cursor - keys + dx + 3) % 3;
        };
        if (pressedNow & Up) move(0, -1);
        if (pressedNow & Down) move(0, +1);
        if (pressedNow & Left) move(-1, 0);
        if (pressedNow & Right) move(+1, 0);
        if (pressedNow & BtnA) activate(cursor, +1);
        if (pressedNow & BtnB) { view = 0; cursor = 0; manualAddr.clear(); }
    }
    else if (view == 2)
    {
        if (pressedNow & Up) cursor = (cursor + n - 1) % n;
        if (pressedNow & Down) cursor = (cursor + 1) % n;
        if (pressedNow & BtnA) activate(cursor, +1);
        if (pressedNow & BtnB) { view = 0; cursor = 0; }
    }
    else
    {
        if (pressedNow & Up) cursor = (cursor + n - 1) % n;
        if (pressedNow & Down) cursor = (cursor + 1) % n;
        if (pressedNow & (Left | Right | BtnA)) activate(cursor, (pressedNow & Left) ? -1 : +1);
        if (pressedNow & BtnB) openNow = false;
    }
    if (cursor >= int(itemList().size())) cursor = 0;
    host.redraw();   // (also redraws while a room is being created / joined)
    return true;     // the game gets no buttons meanwhile
}

bool CoopPage::press(QPoint at)
{
    const int x = at.x(), y = at.y();
    for (size_t i = 0; i < rects.size(); i++)
        if (rects[i].contains(x, y)) { cursor = int(i); activate(int(i), x < rects[i].center().x() ? -1 : +1); break; }
    host.redraw();
    return true;   // taps elsewhere do nothing while it's open
}

bool CoopPage::key(int qtKey, const QString& text)
{
    if (!typeKey(text, qtKey)) return false;
    host.redraw();
    return true;
}

bool CoopPage::typeKey(const QString& text, int qtKey)
{
    if (openNow && view == 1)
    {
        QString t = text.toUpper();
        if (qtKey == Qt::Key_Backspace) code.chop(1);
        else if ((qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) && (code.size() == 4 || (code.isEmpty() && !manualAddr.empty())))
        {
            std::string address, name;
            readConfig(address, name);
            coop.join(manualAddr.empty() ? address : manualAddr, name, code.toStdString());
            view = 0; cursor = 0; manualAddr.clear();
        }
        else if (qtKey == Qt::Key_Escape) { view = 0; cursor = 0; manualAddr.clear(); }
        else if (t.size() == 1 && strchr(RoomCodeLetters, t[0].toLatin1()) && t[0].toLatin1() && code.size() < 4) code += t[0];
        else return false;
        return true;
    }
    if (openNow && view == 3)   // the address: digits, dots, a colon
    {
        if (qtKey == Qt::Key_Backspace) addr.chop(1);
        else if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter)
        {
            std::vector<CoopItem> items = itemList();
            for (size_t i = 0; i < items.size(); i++)
                if (items[i].action == CoopAddrNext) activate(int(i), +1);
        }
        else if (qtKey == Qt::Key_Escape) { view = 0; cursor = 0; }
        else if (text.size() == 1 && QString("0123456789.:").contains(text[0]) && addr.size() < 21) addr += text[0];
        else return false;
        return true;
    }
    return false;
}

QString CoopPage::choose(const QString& want)
{
    std::vector<CoopItem> items = itemList();
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].label.startsWith(want, Qt::CaseInsensitive))
        {
            if (!items[i].enabled) return "\"" + items[i].label + "\" is greyed out";
            cursor = int(i);
            activate(int(i), +1);
            return QString();
        }
    return "no item \"" + want + "\" on the page";
}

QJsonArray CoopPage::itemsJson() const
{
    QJsonArray out;
    if (!openNow) return out;
    std::vector<CoopItem> its = itemList();
    for (size_t i = 0; i < its.size(); i++)
    {
        QRect r = i < rects.size() ? rects[i] : QRect();
        out.append(QJsonObject{{"label", its[i].label}, {"value", its[i].value}, {"enabled", its[i].enabled},
                               {"x", r.center().x()}, {"y", r.center().y()}, {"painted", !r.isEmpty()}});
    }
    return out;
}

// The items of the view shown. Not in a room: Create room (we become its host) / Join room (type
// its code). In a room: its code and who's the host, the room's settings (only the host can change
// them; both games follow them: docs/COOP.md "Rooms"), Leave room.

std::vector<CoopPage::CoopItem> CoopPage::itemList() const
{
    std::vector<CoopItem> items;
    if (view == 1)
    {
        for (const char* c = RoomCodeLetters; *c; c++) items.push_back({CoopKey, QString(QChar(*c)), "", code.size() < 4, QChar(*c)});
        items.push_back({CoopDelete, "Delete", "", !code.isEmpty()});
        // after Join by address with nothing typed yet: Create room there (a relay at that address:
        // we become its host); with a code it's Join (2026-12-05, the lead: a relay over the internet
        // without editing coop.txt)
        const bool create = !manualAddr.empty() && code.isEmpty();
        items.push_back({CoopDoJoin, create ? "Create room" : "Join", "", create || code.size() == 4});
        items.push_back({CoopBack, "Back", ""});
        return items;
    }
    if (view == 3)   // the address keypad: 1-9, ".", 0, ":", then Delete / Next / Back
    {
        for (const char* c = "123456789.0:"; *c; c++) items.push_back({CoopAddrKey, QString(QChar(*c)), "", addr.size() < 21, QChar(*c)});
        items.push_back({CoopAddrPaste, "Paste", ""});   // (a row of its own, the keypad's width)
        items.push_back({CoopAddrDelete, "Delete", "", !addr.isEmpty()});
        items.push_back({CoopAddrNext, "Next", "", addr.count('.') == 3});
        items.push_back({CoopBack, "Back", ""});
        return items;
    }
    if (view == 2)   // games nearby: one row each, then Join by address / Back
    {
        for (size_t i = 0; i < games.size() && i < 5; i++)
        {
            const CoopSession::LanGame& g = games[i];
            QString ip = QString::fromStdString(g.address).section(':', 0, 0);
            bool full = g.maxPlayers && g.players >= g.maxPlayers;
            QString value = !g.compatible ? QString("needs another version")
                          : full ? QString("full")
                          : QString("room %1  ·  %2/%3  ·  %4").arg(QString::fromStdString(g.room)).arg(g.players).arg(g.maxPlayers).arg(ip);
            CoopItem it{CoopLanJoin, QString::fromStdString(g.name) + "'s game", value, g.compatible && !full};
            it.index = int(i);
            items.push_back(it);
        }
        items.push_back({CoopAddress, "Join by address", ""});
        items.push_back({CoopBack, "Back", ""});
        return items;
    }
    CoopSession::Status cs = coop.status();
    if (cs.phase == CoopSession::Connected)
    {
        const CoopSession::Settings& st = cs.settings;
        static const char* rollers[3] = {"Host", "Partner", "Either player"};
        items.push_back({CoopWild, "Wild battles together", st.wildTogether ? "On" : "Off", cs.host});
        items.push_back({CoopRoller, "Who starts wild battles", rollers[std::clamp(st.roller, 0, 2)], cs.host && st.wildTogether});
        items.push_back({CoopTrainers, "Trainer battles together", st.trainersTogether ? "On" : "Off", cs.host});
        items.push_back({CoopFF, "Fast forward", "The host's", false});
        // Engine 5: VS battles (both games need battles on the engine; the room's host runs them)
        CoopSession::VsAsk vs = coop.incomingVs();
        if (vs.pending)
        {
            items.push_back({CoopVsAccept, QString("Accept %1's VS battle").arg(QString::fromStdString(vs.name)), vs.level50 ? "Lv. 50" : ""});
            items.push_back({CoopVsDecline, "Decline the VS battle", ""});
        }
        else if (!cs.peers.empty())
            items.push_back({CoopVs, QString("VS battle with %1").arg(QString::fromStdString(cs.peers[0].name)),
                             coop.vsAsked() ? "Asked\u2026" : coop.engineTogether() ? "Lv. 50" : coop.togetherRoute() == 2 ? "Waiting\u2026" : "Needs a game update",
                             coop.engineTogether() && !coop.vsAsked()});
        if (cs.lanHost && cs.hostPort > 0)
        {
            // copy what a friend types into Join by address (docs/COOP.md "Play over the internet")
            if (!cs.lanAddress.empty())
                items.push_back({CoopCopyWifi, "Copy Wi-Fi address", QString::fromStdString(cs.lanAddress) + ":" + QString::number(cs.hostPort)});
            if (!cs.tailAddress.empty())
                items.push_back({CoopCopyTail, "Copy Tailscale address", QString::fromStdString(cs.tailAddress) + ":" + QString::number(cs.hostPort)});
        }
        items.push_back({CoopLeave, cs.lanHost ? "Stop hosting" : "Leave room", ""});
    }
    else if (cs.phase == CoopSession::Connecting) items.push_back({CoopCancel, "Cancel", ""});
    else
    {
        // on the same Wi-Fi, no server: one hosts, the other finds it (docs/COOP.md "Local co-op")
        items.push_back({CoopHostLan, "Host a game on this Wi-Fi", ""});
        items.push_back({CoopNearby, "Games nearby", ""});
        items.push_back({CoopAddress, "Join by address", ""});
        // through a relay (coop.txt's address: over the internet, or one on this computer), once one
        // is set: nobody runs a relay on their own phone, so the unset address could only be refused
        // (a player's report, card 4c7lr1f9). Join by address still creates a room on any relay
        if (relaySet)
        {
            items.push_back({CoopCreate, "Create room on the relay", ""});
            items.push_back({CoopJoin, "Join room on the relay", ""});
        }
    }
    items.push_back({CoopClose, "Close", ""});
    return items;
}

// Joins a game found nearby: its address and room code, nothing typed.
void CoopPage::joinGame(const CoopSession::LanGame& g)
{
    std::string address, name;
    readConfig(address, name);
    coop.join(g.address, name, g.room);
    view = 0; cursor = 0; manualAddr.clear();
}

// What Paste takes from the clipboard (spaces and a trailing newline trimmed): "a.b.c.d" or
// "a.b.c.d:port", each part 0-255, the port 1-65535; anything else = "" (nothing pasted).
QString CoopPage::PastedAddress(const QString& clip)
{
    const QString t = clip.trimmed();
    static const QRegularExpression re(QStringLiteral("^(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})\\.(\\d{1,3})(?::(\\d{1,5}))?$"));
    const QRegularExpressionMatch m = re.match(t);
    if (!m.hasMatch()) return {};
    for (int i = 1; i <= 4; i++)
        if (m.captured(i).toInt() > 255) return {};
    if (m.lastCapturedIndex() >= 5 && !m.captured(5).isEmpty())
    {
        const int port = m.captured(5).toInt();
        if (port < 1 || port > 65535) return {};
    }
    return t;
}

// Paste on the address keypad: the clipboard's address, or a notice (PastedAddress).
void CoopPage::paste(const QString& clip)
{
    const QString pasted = PastedAddress(clip);
    if (pasted.isEmpty()) { coop.notice("That isn't an address like 12.34.56.78:7777"); return; }
    addr = pasted;
    const std::vector<CoopItem> items = itemList();
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].action == CoopAddrNext) cursor = int(i);   // on Next
}

void CoopPage::activate(int index, int dir)
{
    std::vector<CoopItem> items = itemList();
    if (index < 0 || index >= int(items.size()) || !items[index].enabled) return;
    const CoopItem& it = items[index];
    CoopSession::Status cs = coop.status();
    CoopSession::Settings st = cs.settings;
    std::string address, name;
    switch (it.action)
    {
    case CoopCreate: readConfig(address, name); coop.join(address, name, ""); cursor = 0; break;
    case CoopJoin: view = 1; code.clear(); manualAddr.clear(); cursor = 0; break;
    case CoopCopyWifi: case CoopCopyTail:
        // the host's address and port, as typed into Join by address. The clipboard is the GUI
        // thread's: a controller's A (the emulator thread) queues the copy there, as Paste does
        if (QThread::currentThread() == qApp->thread()) QGuiApplication::clipboard()->setText(it.value);
        else QMetaObject::invokeMethod(qApp, [text = it.value]() { QGuiApplication::clipboard()->setText(text); }, Qt::QueuedConnection);
        copied = it.action == CoopCopyTail ? 2 : 1;
        copiedAt = QDateTime::currentMSecsSinceEpoch();
        break;
    case CoopCancel: case CoopLeave: coop.leave(); cursor = 0; break;
    case CoopClose: openNow = false; break;
    case CoopVs: coop.askVs(true); break;
    case CoopVsAccept: coop.answerVs(true); openNow = false; break;
    case CoopVsDecline: coop.answerVs(false); break;
    case CoopWild: st.wildTogether = !st.wildTogether; coop.setSettings(st); break;
    case CoopRoller: st.roller = (st.roller + (dir < 0 ? 2 : 1)) % 3; coop.setSettings(st); break;
    case CoopTrainers: st.trainersTogether = !st.trainersTogether; coop.setSettings(st); break;
    case CoopFF: break;
    case CoopKey: if (code.size() < 4) code += it.key; break;
    case CoopDelete: code.chop(1); break;
    case CoopDoJoin:
        readConfig(address, name);
        coop.join(manualAddr.empty() ? address : manualAddr, name, code.toStdString());   // (no code = create)
        view = 0; cursor = 0; manualAddr.clear();
        break;
    case CoopBack: view = 0; cursor = 0; manualAddr.clear(); break;
    case CoopHostLan: readConfig(address, name); coop.host(name); cursor = 0; break;
    case CoopNearby: view = 2; cursor = 0; games.clear(); gamesAge = 0; break;
    case CoopAddress: view = 3; addr.clear(); cursor = 0; break;
    case CoopLanJoin:
        if (it.index >= 0 && it.index < int(games.size())) joinGame(games[it.index]);
        break;
    case CoopAddrKey: if (addr.size() < 21) addr += it.key; break;
    case CoopAddrDelete: addr.chop(1); break;
    case CoopAddrPaste:
        // the clipboard, if it holds an IPv4 address with or without a port (1-65535): what a friend
        // copied from their Co-op page or sent in a message (2026-12-05, the lead). The clipboard
        // is the GUI thread's: a controller's A (the emulator thread, with the panel's lock held)
        // reads it there later, never waiting for it (that could deadlock with a paint)
        if (QThread::currentThread() == qApp->thread()) paste(QGuiApplication::clipboard()->text());
        else if (pasteLater) pasteLater();
        break;
    case CoopAddrNext:
    {
        // the host's address; then its room code (filled in by itself if the game answers us)
        QString ip = addr.section(':', 0, 0), port = addr.section(':', 1, 1);
        manualAddr = (ip + ":" + (port.isEmpty() ? QString("7777") : port)).toStdString();
        coop.findStart();
        coop.probe(ip.toStdString());
        view = 1; code.clear(); cursor = 0;
        break;
    }
    }
}

void CoopPage::paint(QPainter& p, const AppView& v)
{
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
    PanelStyle::OutlinedText(p, infoRect, Qt::AlignCenter, info, QColor(200, 240, 220));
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

    QRect body = card.adjusted(unit, unit * (infoLine2.isEmpty() ? 3.2 : infoLine3.isEmpty() ? 3.7 : 4.4), -unit, -unit * 1.8);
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

QJsonObject CoopPage::state() const
{
    return QJsonObject{{"open", openNow}, {"view", view}, {"cursor", cursor}, {"code", code}, {"address", addr}};
}

QString CoopPage::act(const QJsonObject& args)
{
    return QString("the co-op page has no act '%1' (control coop page / page_choose)").arg(args["act"].toString());
}
