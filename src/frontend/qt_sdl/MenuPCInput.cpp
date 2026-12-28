/*
    Duotone: the PC page, touch, keys and the pad (GPL-3.0, same as melonDS; the page: MenuPC.h).
*/
#include "MenuPC.h"

#include "AppScreen.h"

namespace PcScreen
{
int MenuPC::hitAt(QPointF pt) const
{
    if (newPainted()) return idOf(targets.at(pt));
    for (auto it = hits.rbegin(); it != hits.rend(); ++it)
        if (it->second.contains(pt)) return it->first;
    return -1;
}

void MenuPC::press(MenuHost& host, QPointF at)
{
    if (const ShownList l = windows.list(); l.scroll && l.scroll->press(at, l.rect)) host.redraw();
    if (windows.hold(at)) host.redraw();
    windows.pressed(WindowStack::Hand::Pointer);
    pressOn = true;
    dragAt = at;
    pressMs = clock.elapsed();
    dragging = false;
    if (islandInput()) { const int id = hitAt(at); island.press(at, id >= HitIsland ? id - HitIsland : -1); }
    (void)host;
}

void MenuPC::drag(MenuHost& host, QPointF from, QPointF to)
{
    const QPointF last = dragAt;
    dragAt = to;
    if (islandInput())
    {
        if (offAt < 0 && island.drag(from, to, lastCanvas.u(14))) host.redraw();
        return;
    }
    if (const ShownList l = windows.list(); l.scroll && l.scroll->drag(to)) { host.redraw(); return; }
    if (!dragging && QLineF(from, to).length() > lastCanvas.u(14) && !windows.any() && offAt < 0)
    {
        const int place = placeOfHit(hitAt(from));
        if (place >= 0 && monAt(place)) { dragging = true; held = place; selected = place; }
    }
    if (dragging) host.redraw();
}

void MenuPC::lift(MenuHost& host, QPointF from, QPointF to)
{
    pressOn = false;
    if (windows.letGo(false)) { host.redraw(); return; }
    if (const ShownList l = windows.list(); l.scroll && l.scroll->lift(to)) { host.redraw(); return; }   // (a scroll of a list: no tap)
    padShown = false;
    if (offAt >= 0 || comingIn()) { dragging = false; return; }
    const int a = hitAt(from), b = hitAt(to);
    lastTap = QString("hit %1/%2 overlay %3 held %4 dragging %5 hits %6").arg(a).arg(b).arg(overlayNumber()).arg(held).arg(dragging).arg(hits.size());
    if (islandInput())
    {
        // (the last line goes)
        if (!island.looking()) message.clear();
        islandAsked(host, island.lift(b >= HitIsland ? b - HitIsland : -1, to));
        return;
    }
    if (dragging)
    {
        dragging = false;
        const int target = placeOfHit(b);
        if (target >= 0 && target != held) moveTo(held, target);
        held = -1;
        host.redraw();
        return;
    }
    if (a < 0 || a != b)
    {
        if (windows.any() && a < 0 && b < 0)
        {
            const auto beside = [&](QPointF at) { const QString t = targets.at(at); return t.isEmpty() || t == "pc.page"; };
            if (!newPainted()) windows.tapOutside(to);
            else if (beside(from) && beside(to)) windows.close();
            host.redraw();
        }
        return;
    }
    if (windows.any())
    {
        if (IsWindowHit(a))
        {
            const bool taken = windows.takes(a - HitOv, WindowStack::Hand::Pointer);
            windows.tap(a - HitOv);
            if (taken && (a - HitOv == LookAt::Field || a - HitOv == 20 + OptionsWindow::TabRename)) typeHere(host);
            host.redraw();
        }
        else if (newPainted() && (a == HitClose || a == HitBack)) tap(host, a);   // (today's page lies under its window: nothing of it can be tapped)
        return;
    }
    const int place = placeOfHit(a);
    if (place >= 0)
    {
        if (clock.elapsed() - pressMs >= HoldMs && monAt(place) && held < 0) { selected = place; windows.open(details, 1); host.redraw(); return; }
        tapPlace(host, place);
        return;
    }
    tap(host, a);
}

void MenuPC::tap(MenuHost& host, int hit)
{
    if (hit >= HitAction && hit < HitAction + ActCount) { action(host, hit - HitAction); return; }
    if (hit == HitPrev) goTo(host, grid().page() - 1);
    else if (hit == HitNext) goTo(host, grid().page() + 1);
    else if (hit == HitName) openOptions(true);
    else if (hit == HitSearch) openSearch();
    else if (hit == HitOptions) openOptions(false);
    else if (hit == HitIsle) showIsland();
    else if (hit == HitClose) back(host);
    else if (hit == HitBack) stepBack(host);
    host.redraw();
}

void MenuPC::stepBack(MenuHost& host)
{
    if (windows.any()) windows.close();
    else if (held >= 0) held = -1;
    else back(host);
    host.redraw();
}

void MenuPC::lost(MenuHost& host)
{
    pressOn = false;
    if (dragging) held = -1;   // (the Pokemon dragged goes back)
    dragging = false;
    windows.letGo(true);
    if (const ShownList l = windows.list(); l.scroll) l.scroll->letGo();
    island.lost();
    host.redraw();
}

void MenuPC::wheel(MenuHost& host, int notches)
{
    if (!windows.wheel(notches) && !windows.any())
    {
        if (onIsland()) island.wheel(notches);
        else goTo(host, grid().page() + (notches > 0 ? 1 : -1));
    }
    host.redraw();
}

bool MenuPC::scrollStick(MenuHost& host, float y)
{
    const ShownList l = windows.list();
    if (!duo || !l.scroll || !host.shell()) return false;
    if (l.scroll->stick(y, host.shell()->clock().nowMs())) host.redraw();
    return true;
}

bool MenuPC::key(MenuHost& host, int qtKey, const QString& text)
{
    if (windows.key(qtKey, text)) { host.redraw(); return true; }
    if (windows.any() || qtKey != Qt::Key_Escape) return false;
    if (held >= 0) held = -1;
    else if (islandInput()) { islandAsked(host, island.back()); return true; }
    else back(host);
    host.redraw();
    return true;
}

void MenuPC::pad(MenuHost& host, const MenuPad& pd)
{
    if (!pd.any() || offAt >= 0) return;
    if (comingIn()) return;
    if (pd.a) windows.pressed(WindowStack::Hand::Button);
    const int on = windows.focus();
    if (const bool taken = windows.takes(on, WindowStack::Hand::Button); windows.pad(pd, padShown, windowPlaces()))
    {
        if (pd.a && taken && (on == LookAt::Field || on == 20 + OptionsWindow::TabRename)) typeHere(host);
        host.redraw();
        return;
    }
    if (islandInput())
    {
        const bool first = !padShown;
        padShown = true;
        if (pd.a || pd.b) message.clear();
        islandAsked(host, island.pad(pd, first));
        return;
    }
    if (pd.l || pd.r) { goTo(host, grid().page() + (pd.r ? 1 : -1)); return; }
    if (pd.y) { openSearch(); host.redraw(); return; }
    if (pd.start) { openOptions(false); host.redraw(); return; }
    if (pd.x) { if (monAt(selected)) windows.open(details, 1); host.redraw(); return; }
    if (pd.select) { steps.send(CmdPcGame); return; }
    if (pd.b) { stepBack(host); return; }
    if (pd.dx || pd.dy)
    {
        if (!padShown) padShown = true;
        else
        {
            std::vector<QRectF> rects;
            std::vector<int> ids;
            for (const auto& [id, r] : places()) if (id < HitOv) { ids.push_back(id); rects.push_back(r); }
            int at = int(std::find(ids.begin(), ids.end(), focus) - ids.begin());
            if (!ids.empty()) focus = ids[Navigate(rects, at < int(ids.size()) ? at : 0, pd.dx, pd.dy)];
            const int place = placeOfHit(focus);
            if (place >= 0 && held < 0) selected = place;
        }
        host.redraw();
        return;
    }
    if (pd.a)
    {
        padShown = true;
        const int place = placeOfHit(focus);
        if (place >= 0)
        {
            if (held >= 0) { if (place != held) moveTo(held, place); held = -1; }
            else if (monAt(place)) { selected = place; held = place; }
            else selected = place;
        }
        else tap(host, focus == HitName ? int(HitOptions) : focus);   // (the name's A: the tab shown last)
        host.redraw();
    }
}
}  // namespace PcScreen
