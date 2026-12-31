/*
    Duotone: the co-op page (GPL-3.0, same as melonDS). CoopPage.h.
*/
#include "CoopPage.h"

#include <algorithm>
#include <cstring>

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QThread>

#include "TouchControls.h"

using namespace melonDS;

static const char* const RoomCodeLetters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   // coop_protocol::ROOM_CODE_LETTERS

void CoopPage::open(int at)
{
    openNow = true;
    view = std::clamp(at, 0, 3);
    cursor = 0;
    readRelaySet();
    help = false;
    readLook();
    pointed = !TouchControls::PhoneLayout();
    settle();
}

void CoopPage::readRelaySet()
{
    std::string address, name;
    readConfig(address, name);
    relaySet = !address.empty() && address != UnsetRelay;
    myName = name;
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
                pickGo();
                break;
            }
    }
    readLook();
    if (art)
    {
        gearButtons(pressedNow);
        host.redraw();
        return true;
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
    if (art) targets.press(at);
    const std::vector<CoopItem> items = itemList();
    for (size_t i = 0; !art && i < rects.size() && i < items.size(); i++)
        if (rects[i].contains(at)) { tap(itemName(items[i]), at.x() < rects[i].center().x() ? -1 : +1); break; }
    host.redraw();
    return true;   // taps elsewhere do nothing while it's open
}

// (today's look acts on the press)
void CoopPage::drag(QPoint at)
{
    if (!art) return;
    targets.drag(at);
    host.redraw();
}

void CoopPage::release(QPoint at, bool lost)
{
    if (!art) return;
    const QString name = lost ? QString() : targets.lift(at);
    targets.lost();
    if (!name.isEmpty())
    {
        pointed = false;
        told = name;
        toldAt = QDateTime::currentMSecsSinceEpoch();
        tap(name);
    }
    host.redraw();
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
        items.push_back({CoopFF, "Fast forward", QString(cs.oneSpeed ? "%1 for both" : "Yours: %1").arg(FastForward::StepNames[speedStep()]), cs.host});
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
    pickGo();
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
    case CoopFF: if (pickSpeed) pickSpeed((speedStep() + (dir < 0 ? FastForward::StepCount - 1 : 1)) % FastForward::StepCount); break;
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

QJsonObject CoopPage::state() const
{
    QJsonObject o{{"open", openNow}, {"view", view}, {"cursor", cursor}, {"code", code}, {"address", addr}};
    if (art) o["look"] = gearState();
    return o;
}

QString CoopPage::act(const QJsonObject& args)
{
    return QString("the co-op page has no act '%1' (control coop page / page_choose)").arg(args["act"].toString());
}
