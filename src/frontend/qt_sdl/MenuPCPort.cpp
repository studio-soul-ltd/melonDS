/*
    Duotone: the PC page, the control port's state and act (GPL-3.0, same as melonDS; the page: MenuPC.h).
*/
#include "MenuPC.h"

namespace PcScreen
{
QRectF MenuPC::placeOf(int hit) const
{
    QRectF at;
    for (const auto& [id, r] : places()) if (id == hit) at = r;   // (of two, the later: it lies on top)
    return at;
}

QJsonObject MenuPC::state() const
{
    const int curBox = boxGrid.box();
    QJsonObject o{{"mode", game.mode}, {"box", curBox}, {"boxes", game.boxCount}, {"locked", game.locked}, {"selected", selected}, {"held", held},
                  {"overlay", overlayNumber()}, {"message", message}, {"focus", focus}, {"ov_focus", windows.focus()}, {"ov_page", RectJson(windows.shownPage())}, {"ov_dialog", RectJson(windows.shownDialog())}, {"scroller", item.scrolled().json()}, {"sign", item.sign().state()}, {"queue", steps.queued()},
                  {"search", QJsonObject{{"text", filters.text}, {"tier", filters.tier}, {"type", filters.type}}}, {"party_count", game.leftCount},
                  {"crt", offAt >= 0 ? "off" : comingIn() ? "on" : "none"}, {"serial", int(serial)}, {"last_tap", lastTap}};
    auto monJson = [&](const Mon& m) {
        QJsonArray pre, suf;
        for (int a : m.prefixes) pre.append(a);
        for (int a : m.suffixes) suf.append(a);
        return QJsonObject{{"species", m.species}, {"name", monName(m)}, {"level", m.level}, {"item", m.item}, {"egg", m.egg},
                           {"rarity", m.rarity}, {"marks", m.marks}, {"pid", double(m.pid)}, {"hp", m.hp}, {"prefixes", pre}, {"suffixes", suf}};
    };
    QJsonArray party, cells, names_, counts;
    for (int i = 0; i < 6; i++) party.append(game.left[i].valid ? QJsonValue(monJson(game.left[i])) : QJsonValue());
    for (int s = 0; s < Slots; s++) cells.append(game.boxes[curBox][s].valid ? QJsonValue(monJson(game.boxes[curBox][s])) : QJsonValue());
    for (int b = 0; b < game.boxCount; b++) { names_.append(game.names[b]); counts.append(game.monsIn(b)); }
    o["party"] = party;
    if (windows.top() == &details) o["details_affixes"] = details.affixes();
    o["cells"] = cells;
    o["names"] = names_;
    o["counts"] = counts;
    o["wallpaper"] = game.walls[curBox];
    QJsonArray matchCounts;
    for (int b = 0; b < game.boxCount; b++) matchCounts.append(matchesIn(b));
    o["matches"] = matchCounts;
    QJsonObject rects;
    for (const auto& [id, r] : places()) rects[QString::number(id)] = RectJson(r);
    o["new_look"] = newPainted();
    o["page"] = RectJson(targets.rect("pc.page"));
    o["rects"] = rects;
    o["pill"] = QJsonObject{{"name", RectJson(pillName)}, {"count", RectJson(pillCount)}};
    QJsonArray bagJ;
    for (const auto& [it, n] : bagItems) bagJ.append(QJsonArray{it, n});
    o["bag"] = bagJ;
    // Store mode for tests (StoreGrid::state) and the step in flight
    if (storeGrid.serving())
    {
        QJsonObject st = storeGrid.state(monJson);
        st["in_flight"] = steps.busy();
        st["hand_held"] = steps.handHeld();
        QJsonArray found;
        for (int key : results.rows()) found.append(key);
        st["results"] = found;   // (the results page's rows: every member when no filter is set)
        st["results_scroller"] = results.scrolled().json();
        o["store"] = st;
    }
    else o["store"] = QJsonValue();
    // the island (the Pocket Key): "island" while it shows, "list" for the store's page over it
    o["view"] = onIsland() ? "island" : storeGrid.islandOpen() ? "list" : "page";
    o["by_key"] = byKey;   // (the Pocket Key's opening: Leave closes the PC, and the island shows List)
    o["leave"] = islandChrome().leave;
    o["island"] = island.shown() ? QJsonValue(island.state()) : QJsonValue();
    return o;
}

QString MenuPC::act(MenuHost& host, const QJsonObject& a)
{
    const QString w = a["act"].toString();
    auto place = [&](const char* k) { return u32(a[k].toInt()); };
    // taps go where the page is drawn now: a window that isn't shown (a headless test window)
    // paints only for pictures, so the places kept could be an older page's (an overlay since
    // closed). Paint once off screen at the window's size first, keeping the places.
    if ((w == "tap" || w == "hold" || w == "drag") && !keptSize.isEmpty())
    {
        QImage img(keptSize, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&img);
        paint(p, lastCanvas, host, true);
    }
    if (w == "tap")
    {
        // on a hit id's centre, or at a point ({"at": [x, y]} page pixels)
        const int id = a["id"].toInt();
        QRectF r = placeOf(id);
        if (const QJsonArray at = a["at"].toArray(); at.size() == 2) r = QRectF(QPointF(at[0].toDouble(), at[1].toDouble()), QSizeF(1, 1));
        if (r.isEmpty()) return "no such tap target on screen";
        press(host, r.center());
        lift(host, r.center(), r.center());
        return {};
    }
    if (w == "hold")
    {
        const int id = a["id"].toInt();
        QRectF r = placeOf(id);
        if (r.isEmpty()) return "no such target";
        press(host, r.center());
        pressMs -= HoldMs + 10;
        lift(host, r.center(), r.center());
        return {};
    }
    if (w == "drag")
    {
        // from one hit id's centre to another's, or to a point ({"to_at": [x, y]} page pixels:
        // the island's ground); through {"via_at": [x, y]} first if given (out and back: a drag
        // that passes the slop and ends where it began)
        QRectF r1 = placeOf(a["from"].toInt()), r2 = placeOf(a["to"].toInt());
        const QJsonArray at = a["to_at"].toArray();
        if (at.size() == 2) r2 = QRectF(QPointF(at[0].toDouble(), at[1].toDouble()), QSizeF(1, 1));
        if (r1.isEmpty() || r2.isEmpty()) return "no such targets";
        press(host, r1.center());
        if (const QJsonArray via = a["via_at"].toArray(); via.size() == 2)
            drag(host, r1.center(), QPointF(via[0].toDouble(), via[1].toDouble()));
        drag(host, r1.center(), r2.center());
        lift(host, r1.center(), r2.center());
        return {};
    }
    // (keys, MenuPCStore.h: a move goes the way a drag's would)
    if (w == "move") { moveTo(a["from"].toInt(), a["to"].toInt()); return {}; }
    // (these pick the place first, as a tap would: a refusal's question (the swap) is about it)
    if (w == "release") { selected = int(place("place")); held = -1; sendOn(CmdPcRelease, selected); return {}; }
    if (w == "take") { selected = int(place("place")); sendOn(CmdPcTake, selected); return {}; }
    if (w == "give")
    {
        selected = int(place("place"));
        lastGiven = a["item"].toInt();
        sendOn(CmdPcGive, selected, u32(lastGiven), a["swap"].toBool() ? 1 : 0);
        return {};
    }
    if (w == "mark") { sendOn(CmdPcMark, int(place("place")), u32(a["marks"].toInt())); return {}; }
    // tests only: a Crate Terminal command sent as it is, without the page's Bag moves (no store
    // half): the game's own rules alone answer it (Duotone tools/debug/pocket_bag.py's "rules")
    if (w == "bag_command")
    {
        // (the game writes its count into the hand: never while it holds a Pokemon nothing else does)
        if (steps.handHeld()) return "a Pokemon is held in the PC: no Bag command now";
        steps.send(a["way"].toString() == "sub" ? CmdPcBagSub : CmdPcBagAdd, u32(a["item"].toInt()), u32(a["count"].toInt()));
        return {};
    }
    if (w == "page" || w == "box") { goTo(host, a["to"].toInt()); return {}; }
    if (w == "order")
    {
        const PcStore::Order o = PcStore::orderNamed(a["order"].toString());
        if (!storeGrid.serving() || PcStore::OrderKeys[int(o)] != a["order"].toString()) return "no Store, or no such order";
        storeGrid.setOrder(steps, o);
        return {};
    }
    if (w == "results") { if (!storeGrid.serving()) return "no Store"; openSearch(); host.redraw(); return {}; }
    if (w == "result")
    {
        // a results row's action as its button would ({"key", "do": "party" | "move" | "release"
        // | "details"}); "move" then {"act": "move_to", "place"}
        using R = ResultsWindow;
        const std::vector<int>& rowsNow = results.rows();
        const int key = a["key"].toInt(-1);
        if (windows.top() != &results || std::find(rowsNow.begin(), rowsNow.end(), key) == rowsNow.end()) return "the results page isn't up, or no such row";
        const QString d = a["do"].toString();
        const R::Row button = d == "party" ? R::RowParty : d == "move" ? R::RowMove : d == "release" ? R::RowRelease : d == "details" ? R::RowTap : R::RowStride;
        if (button == R::RowStride) return "do: party, move, release or details";
        if (button == R::RowRelease && monAt(key)->egg) return "an Egg can't be released";
        // (the focus on that row's button, as the pad's A on it: what a window closing gives back)
        const int row = int(std::find(rowsNow.begin(), rowsNow.end(), key) - rowsNow.begin());
        windows.setFocus(R::idOf(row, button));
        results.act(key, button);
        host.redraw();
        return {};
    }
    if (w == "move_to")
    {
        const int place = a["place"].toInt(-1);
        if (windows.top() != &moveToWin) return "no Move window";
        if (!moveToWin.canTake(selected, place))
            return "that Place can't take it (its own Place, a full one, or none)";
        moveToWin.hit(MoveToWindow::PlaceIds + place);
        host.redraw();
        return {};
    }
    if (w == "rename") { boxGrid.setBox(a["box"].toInt(boxGrid.box())); options.rename(a["name"].toString()); return {}; }
    if (w == "wallpaper") { steps.send(CmdPcWallpaper, u32(a["box"].toInt(boxGrid.box())), u32(a["wallpaper"].toInt())); return {}; }
    if (w == "search") { filters.text = a["text"].toString(); filters.tier = a["tier"].toInt(-1); filters.type = a["type"].toInt(-1); host.redraw(); return {}; }
    if (w == "overlay")
    {
        const int which = a["which"].toInt();
        if (PcWindow* win = numbered(which)) windows.open(*win, 1);
        else windows.closeAll();
        if (a.contains("tab")) options.setTab(a["tab"].toInt());
        host.redraw();
        return {};
    }
    if (w == "close") { close(host); return {}; }
    if (w == "stand_for") { windows.standFor(a["ms"].toInt(-1)); return {}; }   // (UiFreshGuard: as if a window had stood so long; -1: real time)
    // the island's camera as a drag / the wheel would ({"pan": [dx, dy]} page pixels, {"zoom":
    // notches}), and List / back ({"view": "list" | "island"})
    if (w == "island")
    {
        if (!storeGrid.islandOpen()) return "no island (the Pocket Key)";
        if (a.contains("view")) { if (a["view"].toString() == "list") showList(); else showIsland(); host.redraw(); return {}; }
        if (!onIsland()) return "the island isn't shown";
        const QJsonArray pan = a["pan"].toArray();
        if (pan.size() == 2) island.pan(QPointF(pan[0].toDouble(), pan[1].toDouble()));
        if (a.contains("zoom")) island.wheel(a["zoom"].toInt());
        host.redraw();
        return {};
    }
    if (w == "back") { steps.send(CmdPcBack); return {}; }
    if (w == "game") { steps.send(CmdPcGame); return {}; }
    return "unknown act (tap, hold, drag, move, release, take, give, mark, rename, wallpaper, box, page, order, results, result, move_to, search, overlay, close, stand_for, back, game, island)";
}
}  // namespace PcScreen
