/*
    Duotone: the co-op page as Black 2's C-Gear, the new look (GPL-3.0, same as melonDS): what it shows,
    its cursor and its touch. What the page does: CoopPage.cpp; its painting: CoopGearLook.h.
*/
#include "CoopPage.h"

#include <algorithm>

#include <QDateTime>
#include <QTime>

#include "MenuGadgets.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;
using namespace CoopGearLook;

namespace
{
constexpr int ToldMs = 4000;   // how long the bar speaks of a setting that was tapped, before the addresses come back

QString text(const std::string& s) { return QString::fromStdString(s); }
Line plain(const QString& words, Tint tint = Tint::Plain, bool theirs = false) { return {{words, tint, theirs}}; }

// The connection as the four bars show it: the way to the relay and back, in ms (-1: not known yet)
int strengthOf(const CoopSession::Status& cs)
{
    if (cs.reconnecting || cs.rttMs < 0) return 0;
    return cs.rttMs <= 60 ? 4 : cs.rttMs <= 120 ? 3 : cs.rttMs <= 250 ? 2 : 1;
}

// The ways to meet: what the bar says of each
struct WayWords { const char *name, *title, *first, *second; };
constexpr WayWords WaysSay[] = {{"coop.host", "HOST A GAME", "Your friend finds you", "under Games nearby."},
                                {"coop.nearby", "GAMES NEARBY", "Join a game", "on this Wi-Fi."},
                                {"coop.create", "CREATE A ROOM", "Get a code", "for your friend."},
                                {"coop.join", "JOIN A ROOM", "Type the code", "your friend sees."},
                                {"coop.address", "BY ADDRESS", "Type the address", "your friend sees."}};
Bar wayBar(const QString& about)
{
    for (const WayWords& w : WaysSay)
        if (about == w.name) return {{w.title}, {plain(w.first, Tint::Soft), plain(w.second, Tint::Soft)}};
    return {{"PLAY TOGETHER"}, {plain("On the same Wi-Fi one of you", Tint::Soft), plain("hosts, the other looks nearby.", Tint::Soft)}};
}
}

void CoopPage::readLook()
{
    const RomArt* now = UiLook::For(UiLook::Screen::Coop, TouchControls::PhoneLayout());
    if (now == art) return;
    art = now;
    help = false;
    targets.lost();
    settle();
}

QString CoopPage::itemName(const CoopItem& it) const
{
    struct Named { CoopAction action; const char* name; };
    static constexpr Named Names[] = {{CoopCreate, "coop.create"}, {CoopJoin, "coop.join"}, {CoopHostLan, "coop.host"}, {CoopNearby, "coop.nearby"}, {CoopAddress, "coop.address"},
                                      {CoopWild, "coop.wild"}, {CoopRoller, "coop.roller"}, {CoopTrainers, "coop.trainers"}, {CoopFF, "coop.speed"}, {CoopVs, "coop.vs"},
                                      {CoopVsAccept, "coop.accept"}, {CoopVsDecline, "coop.decline"}, {CoopCopyWifi, "coop.copy.wifi"}, {CoopCopyTail, "coop.copy.tail"},
                                      {CoopDelete, "coop.delete"}, {CoopAddrDelete, "coop.delete"}, {CoopDoJoin, "coop.go"}, {CoopAddrNext, "coop.go"}, {CoopAddrPaste, "coop.paste"},
                                      {CoopCancel, "coop.power"}, {CoopLeave, "coop.power"}, {CoopBack, "coop.power"}};
    for (const Named& n : Names)
        if (it.action == n.action) return n.name;
    if (it.action == CoopLanJoin) return QString("coop.game.%1").arg(it.index);
    if (it.action == CoopKey || it.action == CoopAddrKey) return "coop.key." + QString(it.key);
    // Close: under the C-Gear's own button, unless that leaves the room
    const CoopSession::Phase phase = coop.status().phase;
    return phase == CoopSession::Connected || phase == CoopSession::Connecting ? "coop.close" : "coop.power";
}

void CoopPage::tap(const QString& name, int dir)
{
    if (help)   // (nothing else is there)
    {
        if (name == "coop.help" || name == "coop.power") help = false;
        settle();
        return;
    }
    if (name == "coop.help") help = true;
    const QString item = name == "coop.bar" ? picked : name;   // (the bar's JOIN: the game picked)
    const std::vector<CoopItem> items = itemList();
    for (size_t i = 0; i < items.size(); i++)
        if (itemName(items[i]) == item)
        {
            cursor = int(i);
            activate(int(i), dir);
            break;
        }
    settle();
}

Page CoopPage::page() const
{
    if (help) return Page::Help;
    if (view == 1) return Page::Code;
    if (view == 2) return Page::Games;
    if (view == 3) return Page::Address;
    const CoopSession::Phase phase = coop.status().phase;
    if (phase == CoopSession::Connecting) return Page::Link;
    if (phase != CoopSession::Connected) return Page::Ways;
    return coop.incomingVs().pending ? Page::Asked : Page::Room;
}

// ---- the cursor -----------------------------------------------------------------------------------

void CoopPage::settle()
{
    if (!art) return;
    const Page now = page();
    if (now != shownPage)
    {
        shownPage = now;
        moved = false;
        told.clear();
        picked.clear();
        targets.lost();                           // (a finger that is down was meant for the page before)
        if (now == Page::Asked) pointed = false;  // (it came by itself: the press that was on its way answers nothing)
    }
    const std::vector<Spot> spots = Spots(gearView());
    const auto there = [&](const QString& name) { return std::any_of(spots.begin(), spots.end(), [&](const Spot& s) { return s.name == name; }); };
    // (the games come in as they are heard: the cursor goes to the first, unless the player moved it)
    if (there(picked) && (moved || now != Page::Games)) return;
    const CoopSession::Status cs = coop.status();
    const bool alone = now == Page::Room && cs.peers.empty();
    picked = alone && there("coop.copy.wifi") ? QString("coop.copy.wifi") : spots.front().name;   // (alone in a room: what the other needs)
}

void CoopPage::gearButtons(u32 pressed)
{
    if (!told.isEmpty() && QDateTime::currentMSecsSinceEpoch() - toldAt > ToldMs) told.clear();
    if (const CoopSession::Status cs = coop.status(); !cs.peers.empty()) partner.see(text(cs.peers[0].name), cs.peers[0].model);
    settle();
    const auto down = [&](u32 button) { return (pressed & button) != 0; };
    const int dx = int(down(DsButton::Right)) - int(down(DsButton::Left)), dy = int(down(DsButton::Down)) - int(down(DsButton::Up));
    if (down(DsButton::B))
    {
        if (help || view != 0) tap("coop.power");
        else openNow = false;
    }
    else if (!pointed && (dx || dy || down(DsButton::A))) pointed = true;   // (the first press only shows where it is)
    else if (down(DsButton::A)) tap(picked);
    else if (dx || dy)
    {
        const std::vector<Spot> spots = Spots(gearView());
        std::vector<QRectF> at;
        int from = 0;
        for (const Spot& s : spots)
        {
            if (s.name == picked) from = int(at.size());
            at.push_back(s.name == "coop.bar" ? QRectF() : s.at);   // (a finger's: A joins the game itself)
        }
        picked = spots[MenuGadgets::Navigate(at, from, dy ? 0 : dx, dy)].name;
        moved = true;
        told.clear();
    }
}

// ---- what it shows --------------------------------------------------------------------------------

// The bar of a room: what `about` does, or where the room stands. addresses: the rows with this game's own
// addresses are in it, and only one more line
Bar CoopPage::roomBar(const CoopSession::Status& cs, const QString& about, bool addresses) const
{
    Bar bar;
    bar.title = {"ROOM " + text(cs.room), Tint::Plain, true};
    const bool phone = TouchControls::PhoneLayout();
    const auto say = [&](const Line& a, const Line& b = {}, const Line& c = {}) { for (const Line& l : {a, b, c}) if (!l.empty()) bar.lines.push_back(l); };
    const auto turn = [&](bool on) {
        if (!cs.host) return plain("Only the host can change it.", Tint::Cue);
        return plain(QString("%1 to turn it %2.").arg(phone ? "Tap" : "Choose it", on ? "off" : "on"), Tint::Cue);
    };
    const QString friendName = cs.peers.empty() ? QString() : text(cs.peers[0].name);
    if (addresses)
    {
        if (cs.portMoved) say(plain(QString("Port 7777 is in use, so it’s %1.").arg(cs.hostPort), Tint::Set));
        else if (cs.peers.empty()) say(plain("Send it, or they pick Games nearby.", Tint::Cue));
        else say(plain(friendName + " is here.", Tint::Cue, true));
    }
    else if (cs.reconnecting) say(plain("The connection was lost.", Tint::Warn), plain("Getting your place back...", Tint::Soft));
    else if (about == "coop.wild")
        say(plain("Wild battles together"), plain(cs.settings.wildTogether ? "Wild Pokémon battle you both." : "Each of you battles alone.", Tint::Soft), turn(cs.settings.wildTogether));
    else if (about == "coop.trainers")
        say(plain("Trainer battles together"), plain(cs.settings.trainersTogether ? "Trainers battle you both." : "Each of you battles alone.", Tint::Soft), turn(cs.settings.trainersTogether));
    else if (about == "coop.roller")
    {
        Line who;
        static constexpr const char* Rollers[3] = {"Host   ", "Partner   ", "Either"};
        for (int i = 0; i < 3; i++) who.push_back({Rollers[i], i == std::clamp(cs.settings.roller, 0, 2) ? Tint::Set : Tint::Off});
        say(plain("Who starts wild battles"), plain(cs.settings.wildTogether ? "Whose steps in the grass count." : "Wild battles together are off.", Tint::Soft), who);
    }
    else if (about == "coop.speed" && cs.oneSpeed)
        say(plain("Fast forward"), plain("One speed for both of you.", Tint::Soft), plain(!cs.host ? "Only the host can change it." : phone ? "Tap to change it." : "Choose it to change it.", Tint::Cue));
    else if (about == "coop.speed")   // (an older game hosts: it doesn't say how fast)
        say(plain("Fast forward"), plain("The host turns it on and off.", Tint::Soft), plain("You each have your own speed.", Tint::Soft));
    else if (about == "coop.vs" && !friendName.isEmpty())
    {
        say(plain("VS battle with " + friendName, Tint::Plain, true));
        if (coop.vsAsked()) say(plain(QString("Waiting for %1’s answer...").arg(friendName), Tint::Soft, true), plain("Everyone at Lv. 50.", Tint::Soft));
        else if (coop.engineTogether()) say(plain("Against each other,", Tint::Soft), plain("everyone at Lv. 50.", Tint::Soft));
        else if (coop.togetherRoute() == 2) say(plain(QString("Waiting for %1’s game...").arg(friendName), Tint::Soft, true));
        else say(plain("It needs a game update.", Tint::Warn));
    }
    else if (!cs.away.empty()) say(plain(text(cs.away[0]) + "’s connection was lost.", Tint::Plain, true), plain("Their place is kept for a while.", Tint::Soft));
    else if (!friendName.isEmpty())
        say(plain(friendName + " is here.", Tint::Plain, true), plain(cs.host ? "You choose what you do" : "Only the host can change", Tint::Soft), plain(cs.host ? "together, below." : "the room’s settings.", Tint::Soft));
    else if (cs.host) say(plain("Send your friend this code."), plain("They pick Join a room", Tint::Soft), plain("and type it.", Tint::Soft));
    else say(plain("Waiting for a friend to join.", Tint::Soft));
    return bar;
}

View CoopPage::gearView() const
{
    View v;
    v.page = page();
    v.clock = QTime::currentTime().toString("HH:mm");
    v.relay = relaySet;
    v.moved = StepAt(host.clock().nowMs());
    const QString finger = targets.pressed();
    v.lit = !finger.isEmpty() ? finger : pointed ? picked : QString();
    const QString about = pointed ? picked : told;

    const CoopSession::Status cs = coop.status();
    const bool in = cs.phase == CoopSession::Connected;
    const CoopSession::Peer* peer = cs.peers.empty() ? nullptr : &cs.peers[0];
    if (in)
    {
        v.here = 1 + int(cs.peers.size());
        v.of = std::max(2, v.here);
        v.strength = strengthOf(cs);
    }
    const bool lobby = v.page == Page::Room || v.page == Page::Asked;
    v.you = {host.game().rosa ? Who::Rosa : Who::Nate, "YOU", QString()};
    v.close = lobby || v.page == Page::Link ? "CLOSE" : "";
    v.power = v.page == Page::Ways ? "CLOSE" : v.page == Page::Link ? "CANCEL" : !lobby ? "BACK" : cs.lanHost ? "STOP" : "LEAVE";

    if (v.page == Page::Ways)
    {
        v.bar = wayBar(about);
        v.warns = !cs.message.empty() && cs.phase == CoopSession::Failed;
        v.caption = v.warns ? text(cs.message) : QString("Play together");
    }
    else if (v.page == Page::Link)
    {
        v.other = {Who::None, QString(), QString(), false};
        v.bar = {{text(cs.message), Tint::Plain, true}, {plain("This takes a few seconds.", Tint::Soft)}};
    }
    else if (v.page == Page::Code)
    {
        v.typed = code;
        const bool create = !manualAddr.empty() && code.isEmpty();
        v.go = create ? "CREATE" : "JOIN";
        v.goes = create || code.size() == CodeLong;
        v.typing = code.size() < CodeLong;
        v.deletes = !code.isEmpty();
        v.caption = manualAddr.empty() ? QString("Type the code your friend sees on their C-Gear.")
                                       : QString("At %1: its code comes by itself if the game answers. Or create a room there.").arg(text(manualAddr));
    }
    else if (v.page == Page::Address)
    {
        v.typed = addr;
        v.go = "NEXT";
        v.goes = addr.count('.') == 3;
        v.typing = addr.size() < 21;
        v.deletes = !addr.isEmpty();
        v.caption = "Type the address your friend sees on their C-Gear.";
    }
    else if (v.page == Page::Games)
    {
        const int n = std::min(int(games.size()), MostGames);
        for (int i = 0; i < n; i++)
        {
            const CoopSession::LanGame& g = games[i];
            const bool full = g.maxPlayers && g.players >= g.maxPlayers;
            v.games.push_back({text(g.name), !g.compatible ? QString("OTHER VERSION") : full ? QString("FULL") : QString("%1/%2").arg(g.players).arg(g.maxPlayers), g.compatible && !full});
        }
        const int row = about.startsWith("coop.game.") ? about.mid(10).toInt() : -1;
        v.joins = row >= 0 && row < n && v.games[row].open;
        if (n == 0) v.bar = {{"Looking for games..."}, {plain("Your friend picks Host a game.", Tint::Soft)}};
        else if (row < 0 || row >= n) v.bar = {{"Games on this Wi-Fi"}, {plain("Choose one to join it.", Tint::Soft)}};
        else
        {
            const CoopSession::LanGame& g = games[row];
            const QString name = text(g.name);
            const QString where = QString("Room %1    %2").arg(text(g.room), text(g.address).section(':', 0, 0));
            v.bar = {{v.games[row].open ? "Join " + name + "’s game?" : name + "’s game", Tint::Plain, true},
                     {v.games[row].open ? plain(where, Tint::Soft, true) : plain(g.compatible ? "It is full." : "It needs another version.", Tint::Soft)}};
        }
    }
    else if (v.page == Page::Help) v.caption = "Two players, two ways to meet";
    if (!lobby) return v;

    // ---- a room ----
    const auto called = [&](const QString& name, bool isHost) { return name.toUpper() + (isHost ? ", HOST" : ""); };
    const auto placed = [&](int zone) { return zone >= 0 && placeName ? placeName(zone) : QString(); };
    v.you.name = called(myName.empty() ? QString("YOU") : text(myName), cs.host);
    v.you.place = placed(cs.myZone);
    if (peer)
    {
        v.other = {partner.whose == text(peer->name) ? partner.who : Who::None, called(text(peer->name), !cs.host), peer->hasState ? placed(peer->zone) : QString("Joining...")};
    }
    else if (!cs.away.empty()) v.other = {Who::None, called(text(cs.away[0]), !cs.host), "Reconnecting..."};
    else v.other = {Who::None, "NOBODY YET", QString(), false};
    if (v.page == Page::Asked)
    {
        const CoopSession::VsAsk ask = coop.incomingVs();
        v.bar = {{"ROOM " + text(cs.room), Tint::Plain, true},
                 {plain(text(ask.name) + " wants a VS battle!", Tint::Plain, true), plain("Against each other,", Tint::Soft), plain(ask.level50 ? "everyone at Lv. 50." : "at your own levels.", Tint::Soft)}};
        return v;
    }
    const CoopSession::Settings& st = cs.settings;
    static constexpr const char* Rollers[3] = {"HOST", "PARTNER", "EITHER"};
    const auto onOff = [](bool on) { return on ? Plate::Green : Plate::Amber; };
    const int roller = std::clamp(st.roller, 0, 2);
    v.settings = {{"coop.wild", "WILD", "Together", st.wildTogether ? "ON" : "OFF", onOff(st.wildTogether), !cs.host},
                  {"coop.roller", "STARTS", "Wild ones", Rollers[roller], Plate::Amber, !cs.host || !st.wildTogether},
                  {"coop.trainers", "TRAINERS", "Together", st.trainersTogether ? "ON" : "OFF", onOff(st.trainersTogether), !cs.host},
                  {"coop.speed", "SPEED", cs.oneSpeed ? "Shared" : "Your own", FastForward::StepNames[speedStep()], Plate::Amber, !cs.host}};
    const bool asked = coop.vsAsked(), can = coop.engineTogether();
    if (!peer) v.settings.push_back({QString(), "VS", "Lv. 50", QString(), Plate::Grey, true});
    else v.settings.push_back({"coop.vs", "VS", "Lv. 50", asked ? "ASKED" : can ? "ASK" : coop.togetherRoute() == 2 ? "WAITING" : "UPDATE", asked ? Plate::Amber : Plate::Pink, !can});
    // what a friend types into By address, unless the bar speaks of a setting
    const bool ofSetting = std::any_of(v.settings.begin(), v.settings.end(), [&](const Setting& s) { return !s.name.isEmpty() && s.name == about; });
    if (cs.lanHost && cs.hostPort > 0 && !cs.reconnecting)
    {
        const auto with = [&](const std::string& address) { return QString("%1:%2").arg(text(address)).arg(cs.hostPort); };
        if (cs.lanAddress.empty()) v.copies.push_back({QString(), "Wi-Fi", "no address"});
        else v.copies.push_back({"coop.copy.wifi", "Wi-Fi", with(cs.lanAddress), copied == 1});
        if (!cs.tailAddress.empty()) v.copies.push_back({"coop.copy.tail", "Tailscale", with(cs.tailAddress), copied == 2});
    }
    v.bar = roomBar(cs, about, !v.copies.empty() && !ofSetting);
    v.addresses = !v.copies.empty() && !ofSetting;
    return v;
}

void CoopPage::paintGear(QPainter& p, const AppView& v)
{
    const View shown = gearView();
    const QRectF area = TouchControls::PageArea(v.winW, v.winH);
    UiPage into(p, v.phone ? UiRoom::Phone(area, CoopGearLook::PhoneRows) : UiRoom(area), *art, host.game().rosa, targets, v.keeps());
    const auto hint = [&](int a) { return host.controlHint(a); };
    const char* leave = help || view != 0 ? "BACK" : "CLOSE";
    // (while a computer's keys type, what ends it is on them, whatever they are in the game)
    const bool keys = typing() && !v.phone && host.controlHint(UiButton::A).device == KeyBindings::Keyboard;
    const auto typed = [](int a) {
        KeyBindings::Hint h;
        h.name = a == UiButton::A ? "Enter" : a == UiButton::Y ? "Backspace" : "Esc";
        return h;
    };
    const UiPrompt back{{UiButton::B}, leave};
    CoopGearLook::Paint(into, *art, shown, help ? UiPrompts(hint, {back})
                                         : keys ? UiPrompts(typed, {{{UiButton::A}, shown.go}, {{UiButton::Y}, "DELETE"}, back})
                                                : UiPrompts(hint, {{{UiButton::A}, "CHOOSE"}, back}));
    if (!v.keeps()) return;
    rects.clear();
    for (const CoopItem& it : itemList()) rects.push_back(help ? QRect() : targets.rect(itemName(it)).toRect());
}

QJsonObject CoopPage::gearState() const
{
    static constexpr const char* Pages[] = {"ways", "link", "room", "asked", "code", "address", "games", "help"};
    const View v = gearView();
    QJsonObject at;
    for (const Spot& s : Spots(v)) at[s.name] = MenuGadgets::RectJson(targets.rect(s.name));
    QStringList says;
    for (const Line& l : v.bar.lines)
    {
        QString line;
        for (const Run& r : l) line += r.words;
        says << line;
    }
    return QJsonObject{{"page", Pages[int(v.page)]}, {"picked", picked}, {"pointed", pointed}, {"targets", at}, {"crowded", targets.crowded().join(' ')},
                       {"title", v.bar.title.words}, {"says", says.join('\n')}, {"caption", v.caption}, {"power", v.power}, {"here", v.here}, {"addresses", v.addresses}};
}
