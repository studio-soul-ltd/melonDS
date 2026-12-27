/*
    Duotone: the Pokemon storage PC (GPL-3.0, same as melonDS). What it is and how its five files
    divide it: MenuPC.h. Here: reading the game, places, the view the windows act through, moves.
*/
#include "MenuPC.h"

#include "GameBag.h"
#include "NDSCart.h"

#include <utility>

#include <QHash>

namespace PcScreen
{
bool MenuPC::read(const MenuReader& r)
{
    nds = r.nds;
    if (r.d8(PcData::OffPart) != 1) return false;
    const u32 mainSave = r.d32(PcData::OffMainSave), box0 = r.d32(PcData::OffBox0), stride = r.d32(PcData::OffBoxStride), party = r.d32(PcData::OffParty);
    if (!MenuReader::ram(mainSave) || !MenuReader::ram(box0) || !MenuReader::ram(party) || stride < u32(Slots * BoxedSize)) return false;
    const int open = std::clamp<int>(r.d8(PcData::OffBoxCount), 1, Boxes);
    const u32 serialNow = r.d32(PcData::OffSerial), changesNow = r.d32(PcData::OffChanges);
    game.mode = r.d8(PcData::OffMode);
    byKey = game.mode == PcModeDoor;   // (a PC used with the Pocket Key in the Bag: pc_screen.h pcBagHoldsDoorKey, g_pc.door)
    game.locked = r.d8(PcData::OffLocked) != 0;
    bag = r.d32(PcData::OffBag);
    playerInfo = r.d32(PcData::OffPlayerInfo);
    if (serialNow != serial)
    {
        // a new opening: everything fresh, the PC switches on
        serial = serialNow;
        islandShown = byKey;   // (the Pocket Key's opening shows the island first, the PC's its list)
        islandAt = clock.elapsed();
        game.boxCount = open;
        boxGrid.setBox(r.d8(PcData::OffCurBox));
        selected = -1; held = -1; windows.closeAll(); focus = HitCell; message.clear();
        onAt = clock.elapsed(); offAt = -1; leaving = false; lastChanges = changesNow;
        dirty = true;
        steps.restart(); storeGrid.restart(); closeWanted = false;
    }
    game.hand = r.d32(PcData::OffHand);
    game.battleBoxAt = game.mode == ModeBattleBox ? 0 : r.d32(PcData::OffBattleBox);
    game.boxCount = open;
    if (changesNow != lastChanges)
    {
        lastChanges = changesNow;
        steps.gameDone(r, game.hand);   // (a step in flight: its game half went through; tick does the store's)
        const int kind = r.d8(PcData::OffLastKind), item = r.d16(PcData::OffLastItem);
        message = doneLine;
        if ((kind == 2 || kind == 3 || kind == 4) && item) message += QString(" The %1 went into the Bag.").arg(Db().itemName(item));
        doneLine.clear();
        dirty = true;
    }
    if (dirty || ++refresh >= 30)
    {
        // looked at again twice a second; drawn again only when something is other than it was. (With the Pocket's Store
        // always: what it shows also comes from the app, and nothing else says so)
        const bool asked = std::exchange(dirty, false);
        size_t now = qHashMulti(0, game.locked, game.hand, game.battleBoxAt);
        const auto take = [&](u32 at, void* to, int size) { r.read(at, to, size); now = qHashBits(to, size_t(size), now); };
        refresh = 0;
        std::vector<u8> raw(Slots * BoxedSize);
        for (int b = 0; b < Boxes; b++)
        {
            if (b >= open) { for (Mon& m : game.boxes[b]) m = Mon(); continue; }
            take(box0 + u32(b) * stride, raw.data(), int(raw.size()));
            for (int s = 0; s < Slots; s++) game.boxes[b][s] = ReadMon(raw.data() + s * BoxedSize, false);
            u16 name[20];
            take(mainSave + 4 + u32(b) * 0x28, name, 40);
            const QString n = GameData::Name(name, 20);
            game.names[b] = n.isEmpty() ? QString("Box %1").arg(b + 1) : n;
            game.walls[b] = r.rd8(mainSave + 0x3C4 + b) % Wallpapers;
            now = qHash(game.walls[b], now);
        }
        const int count = std::min<int>(r.rd32(party + 4), 6);
        std::vector<u8> pr(PartySize);
        for (int i = 0; i < 6; i++)
        {
            if (i >= count) { game.left[i] = Mon(); continue; }
            take(party + 8 + u32(i) * PartySize, pr.data(), PartySize);
            game.left[i] = ReadMon(pr.data(), true);
        }
        game.leftCount = count;
        for (int s = 0; s < PcStore::BattleBoxSlots; s++)
        {
            if (!MenuReader::ram(game.battleBoxAt)) { game.battleBox[s] = Mon(); continue; }
            take(game.battleBoxAt + u32(s) * BoxedSize, raw.data(), BoxedSize);
            game.battleBox[s] = ReadMon(raw.data(), false);
        }
        storeGrid.gameChanged();
        // a Pokemon picked up that isn't there any more (released, moved by an answer) is let go
        if (held >= 0 && !monAt(held)) held = -1;
        readBag(r);
        if (MenuReader::ram(playerInfo)) playerName = r.name(playerInfo);
        now = qHashMulti(now, open, count, playerName);
        for (const auto& [item, many] : bagItems) now = qHashMulti(now, item, many);
        if (asked || storeGrid.serving() || now != seen) redrawWanted = true;
        seen = now;
    }
    return true;
}

void MenuPC::readBag(const MenuReader& r)
{
    bagItems.clear();
    game.forCrates.clear();
    if (!MenuReader::ram(bag)) return;
    // the item facts the Crates' rule reads (GameBag.h: one table for every screen, read once per ROM)
    if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr) GameBag::Items().loadRom(cart->GetROM(), cart->GetROMLength());
    // the pockets a Pokemon can hold from, which are also the ones the Crates take (GameBag.h)
    for (const int k : {GameBag::PocketItems, GameBag::PocketMedicine, GameBag::PocketBerries})
    {
        std::vector<u8> raw(GameBag::PocketSlots[k] * 4);
        r.read(bag + GameBag::PocketOffset[k], raw.data(), int(raw.size()));
        for (int i = 0; i < GameBag::PocketSlots[k]; i++)
        {
            const int it = R16(&raw[i * 4]), n = R16(&raw[i * 4 + 2]);
            if (it == 0 || n == 0) continue;
            if (GameBag::CratesTake(it)) game.forCrates.push_back({it, n});
            if (!GameBag::CanGive(it)) continue;
            bagItems.push_back({it, n});
        }
    }
}

void MenuPC::tick(MenuHost& host)
{
    Db().load(host.dataDir());
    tickLook(host);
    if (redrawWanted) { redrawWanted = false; host.redraw(); }
    // the switch-off finished: close (the game ends the box app, back to the map)
    if (offAt >= 0 && clock.elapsed() - offAt >= OffMs && !leaving)
    {
        leaving = true;
        host.answer(IronMailbox::Menu::CmdClose);
        return;
    }
    // the Moves page asked for a stored Pokemon (the island's "!": openNewMoves)
    if (movesWanted.member)
    {
        const MovesWanted w = std::exchange(movesWanted, {});
        host.openStoredMoves(w.member, w.move);
    }
    // a step's game half went through: its store half (MenuPCSteps.h), then the store again
    if (auto d = steps.finishConfirmed(host, storeGrid, game)) stepEnded(*d);
    const StoreGrid::Polled polled = storeGrid.poll(host);
    if (polled == StoreGrid::Polled::Switched) { selected = held = -1; windows.closeAll(); }   // (the other grid: its keys and windows mean nothing here)
    if (polled != StoreGrid::Polled::Same)
    {
        if (held >= 0 && !monAt(held)) held = -1;   // a Pokemon picked up that left the store is let go
        redrawWanted = true;
    }
    // the Pocket Key's first use: the island opens for good (the store asked again, it shows next tick)
    if (byKey && storeGrid.serving() && !storeGrid.islandOpen() && host.openStoreIsland()) storeGrid.touch();
    // the island (the Pocket Key): shown in place of the page until List; built again as the store changes
    if (onIsland() && offAt < 0 && !leaving) { island.show(host); island.tick(host, storeGrid.generation()); }
    else island.stop();
    windows.tick(monAt(selected) != nullptr);   // (a window about a Pokemon that has gone closes; a row gone: review S2)
    if (closeWanted && !steps.pending()) { closeWanted = false; if (steps.handHeld()) close(host); else if (offAt < 0) offAt = clock.elapsed(); }
    if (offAt >= 0) return;
    const PcSteps::Next n = steps.next(host, storeGrid, game);
    if (n.sent == PcSteps::Sent::Dropped) { message = n.message; doneLine.clear(); redrawWanted = true; return; }   // (its line never applies: review R1)
    if (n.sent == PcSteps::Sent::Store) { stepEnded(n.done); return; }
    if (n.sent != PcSteps::Sent::Game) return;
    const PcSteps::Answer& a = n.answer;
    if (a.cmd == CmdPcGame || a.cmd == CmdPcBack) { leaving = true; if (a.cmd == CmdPcGame) host.showGameScreen(); }
    host.answer(a.cmd, a.a0, a.a1, a.a2);
}

void MenuPC::stepEnded(const PcSteps::Done& d)
{
    storeGrid.touch();
    redrawWanted = true;
    if (d.dropDone) doneLine.clear();
    if (d.say) message = d.message;
    if (d.select >= 0) selected = d.select;
}

bool MenuPC::animating()
{
    const qint64 now = clock.elapsed();
    const ShownList l = windows.list();
    return (onAt >= 0 && now - onAt < OnMs + 40) || offAt >= 0 || held >= 0 || pressOn || (l.scroll && l.scroll->moving()) || island.animating();
}

const Mon* MenuPC::monAt(int key) const
{
    if (const Mon* m = grid().own(key)) return m;
    return game.monAt(key);
}

int MenuPC::placeOfHit(int hit) const
{
    if (hit >= HitCell && hit < HitCell + Slots) return grid().keyAt(hit - HitCell);
    if (hit >= HitParty && hit < HitParty + 6) return int(PlaceParty) + hit - HitParty;
    return -1;
}

void MenuPC::sendOn(u16 cmd, int key, u32 a1, u32 a2)
{
    if (!grid().sendOn(steps, cmd, key, a1, a2, message)) doneLine.clear();
}

void MenuPC::openSearch()
{
    if (grid().search() == PcGrid::Search::List) { windows.open(results, ResultsWindow::Filters); results.open(); return; }
    windows.open(search, 1);
}

void MenuPC::give(int it, bool swap, const QString& done)
{
    doneLine = done;
    lastGiven = it;   // (a refusal's swap question names it: WhyPcHolding)
    sendOn(CmdPcGive, selected, u32(it), swap ? 1 : 0);
}

void MenuPC::toParty(int key)
{
    const Mon* m = monAt(key);
    if (!m) return;
    if (game.leftCount < 6) { moveTo(key, int(PlaceParty) + game.leftCount); return; }
    windows.closeAll();
    message = QString("The party is full. Pick who swaps with %1.").arg(monName(*m));
    if (onIsland()) { island.hold(key); return; }   // (the swap is picked on the island's strip)
    selected = held = key;
}

void MenuPC::renameBox(int box, const QString& name)
{
    u16 ch[8];
    for (int i = 0; i < 8; i++) ch[i] = i < name.size() ? name[i].unicode() : 0xFFFF;
    doneLine = QString("Box renamed %1.").arg(name);
    steps.send(CmdPcRename, u32(box), ch[0] | u32(ch[1]) << 16, ch[2] | u32(ch[3]) << 16);
    steps.send(CmdPcRename, u32(box) | 1u << 8, ch[4] | u32(ch[5]) << 16, ch[6] | u32(ch[7]) << 16);
    game.names[box] = name;
}

void MenuPC::setWallpaper(int box, int wallpaper)
{
    doneLine = "Wallpaper changed.";
    steps.send(CmdPcWallpaper, u32(box), u32(wallpaper));
    game.walls[box] = wallpaper;
}

void MenuPC::openWindow(Win w)
{
    if (w == Win::Details) windows.open(details, 1, true);
    else if (w == Win::Release) { if (canOpen(w)) windows.open(release, 1, true); }
    else if (w == Win::MoveTo) windows.open(moveToWin, MoveToWindow::Back, true);
    else if (w == Win::Search) windows.open(search, 1, true);
}

PcWindow* MenuPC::numbered(int n) const
{
    for (const auto& [o, w] : windowNumbers) if (o == n) return w;
    return nullptr;
}

int MenuPC::overlayNumber() const
{
    for (const auto& [o, w] : windowNumbers) if (w == windows.top()) return o;
    return OvNone;
}

QRectF MenuPC::rectOf(const Layout& L, int place) const
{
    if (isParty(place)) return L.party[place - PlaceParty];
    for (int s = 0; s < L.cellCount; s++) if (grid().keyAt(s) == place) return L.cells[s];
    return QRectF();
}

bool MenuPC::actionEnabled(int a) const
{
    const Mon* m = monAt(selected);
    if (a == ActGame) return true;
    if (a == ActMove) return m != nullptr || held >= 0;
    if (!m) return false;
    if (a == ActRelease) return !m->egg;
    if (a == ActItem) return !m->egg;
    return true;
}

void MenuPC::tapPlace(MenuHost& host, int place)
{
    message.clear();
    if (held >= 0)
    {
        if (place == held) { held = -1; host.redraw(); return; }
        moveTo(held, place);
        held = -1;
        host.redraw();
        return;
    }
    const Mon* m = monAt(place);
    if (place == selected && m) held = place;   // the second tap: pick it up
    else selected = place;
    host.redraw();
}

void MenuPC::moveTo(int from, int to)
{
    const Mon* m = monAt(from);
    if (!m || from == to) return;
    const Mon* other = monAt(to);
    const QString dest = grid().destination(from, to);
    doneLine = other ? QString("%1 and %2 swapped places.").arg(monName(*m)).arg(monName(*other))
             : !dest.isEmpty() ? QString("%1 went to %2.").arg(monName(*m)).arg(dest)
                               : QString("Moved %1.").arg(monName(*m));
    if (!grid().move(steps, from, to, doneLine, message)) { doneLine.clear(); return; }
    // the one moved stays picked where it lands (into an empty party row: the party's end)
    selected = isParty(to) && !other ? int(PlaceParty) + std::min(isParty(from) ? game.leftCount - 1 : game.leftCount, 5) : to;
}

bool MenuPC::openNewMoves(int key, int move)
{
    const Mon* m = monAt(key);
    if (!m || !PcStore::isMember(key)) return false;
    if (steps.touching(PcStore::memberId(key)))
    {
        message = QString("%1 is still on its way.").arg(monName(*m));
        return false;
    }
    // (opened by the next tick, the host's; its level-ups are marked seen by the page once it
    // shows: MovesHome's StoredHome::opened)
    movesWanted = {PcStore::memberId(key), move};
    return true;
}

void MenuPC::placeAt(int key, PlaceSpot spot)
{
    const Mon* m = monAt(key);
    if (!m) return;
    doneLine = storeGrid.placeOfKey(key) == spot.place ? QString("Moved %1.").arg(monName(*m))
                                                       : QString("%1 went to %2.").arg(monName(*m)).arg(storeGrid.placeLabel(spot.place));
    if (!storeGrid.placeAt(steps, key, spot, doneLine, message)) { doneLine.clear(); return; }
    if (PcStore::isMember(key)) selected = key;   // (one from the party: the In step selects it where it lands)
}

void MenuPC::action(MenuHost& host, int a)
{
    if (!actionEnabled(a)) return;
    const Mon* m = monAt(selected);
    message.clear();
    if (a == ActMove) { held = held >= 0 ? -1 : selected; }
    else if (a == ActItem) { windows.open(item, 1); item.open(); }
    else if (a == ActMark && m) { windows.open(marks, 1); marks.open(m->marks); }
    else if (a == ActRelease) windows.open(release, 1);
    else if (a == ActDetails) windows.open(details, 1);
    else if (a == ActGame) steps.send(CmdPcGame);
    host.redraw();
}

void MenuPC::goTo(MenuHost& host, int n)
{
    grid().goTo(steps, n);
    host.redraw();
}

void MenuPC::openOptions(bool jump)
{
    if (grid().options() == PcGrid::Options::Sort) { windows.open(sort, sort.open()); return; }
    const int f = options.open(jump);
    windows.open(options, f);
}

void MenuPC::showList()
{
    islandShown = false;
    island.stop();   // (built again when it shows again)
}

void MenuPC::showIsland()
{
    windows.closeAll();
    held = -1;       // (a Pokemon held on the list is let go: the island has no hand)
    islandShown = true;
    islandAt = clock.elapsed();
    message.clear();
}

void MenuPC::islandAsked(MenuHost& host, PcIsland::Asked a)
{
    if (a == PcIsland::Asked::List) showList();
    else if (a == PcIsland::Asked::Leave) { if (byKey) close(host); else showList(); }
    host.redraw();
}

void MenuPC::back(MenuHost& host)
{
    if (storeGrid.islandOpen() && byKey && !islandShown) { showIsland(); host.redraw(); return; }
    close(host);
}

void MenuPC::close(MenuHost& host)
{
    windows.closeAll();
    held = -1;
    if (steps.handHeld()) { message = "A Pokemon is held in the PC: it can't close now. Please report this."; host.redraw(); return; }
    if (steps.pending()) closeWanted = true;
    else if (offAt < 0) offAt = clock.elapsed();
    host.redraw();
}

void MenuPC::refused(int why)
{
    doneLine.clear();
    const PcSteps::Refusal refusal = steps.refused(why);
    if (refusal != PcSteps::Refusal::Step)
    {
        // a Crate Terminal move's: its end says it (MenuPCBagMoves.h); a give-back's: the hand
        // holds the only copy (MenuPCSteps.h)
        if (refusal == PcSteps::Refusal::HandHeld) message = "A Pokemon is held in the PC: please don't close it, and report this.";
        redrawWanted = true;
        return;
    }
    const Mon* m = monAt(selected);
    switch (why)
    {
    case WhyPcPartyFull: message = "Your party's full!"; break;
    case WhyPcLastMon: message = "That's your last Pokemon that can fight!"; break;
    case WhyPcBagFull: message = "The Bag is full."; break;
    case WhyPcMail: message = "Please remove the Mail first (the game's own PC can)."; break;
    case WhyPcEgg: message = m && m->egg ? "That can't be done with an Egg." : "Eggs can't go in the Battle Box."; break;
    case WhyPcKyurem: message = "You can't release the fused Kyurem."; break;
    case WhyPcLocked: message = "Your Battle Box is locked. You cannot move your Pokemon."; break;
    case WhyPcHolding: swapItem.open(lastGiven); windows.open(swapItem, 2); message.clear(); break;
    case WhyPcNoItem: message = "That item can't be held here."; break;
    case WhyPcName: message = "That name can't be used."; break;
    default: message = QString("The game didn't take that (reason %1).").arg(why); break;
    }
    redrawWanted = true;
}
}  // namespace PcScreen

using PcScreen::MenuPC;
DUO_MENU_SCREEN(IronMailbox::Menu::ScreenPC, "pc", MenuPC);
