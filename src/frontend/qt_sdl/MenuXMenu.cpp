/*
    Duotone: the X menu in the Duotone look (GPL-3.0, same as melonDS). The first screen on the
    menu framework (MenuScreens.h, docs/MENUS.md), from mock-up A (build/mockups/A/xmenu.html):
    a side panel on the right with the map in view, the game's entries as tiles in the game's order
    (only the ones the game built for this player: Pokemon / Pokedex appear once owned), and
    Duotone's own row (Route Pokedex, Stat training, Co-op, Settings): since 2026-12-02 the only
    way in on a PC (the round button's feature menu was folded in here; a phone keeps the round
    button as a shortcut to this menu while its on-screen X is hidden). Test
    battles / the dev room: Settings' "More" tab, in a developer's build only. The Debug corner (MenuDebugCorner.h: the red "!" at the screen's top
    left and its small Debug menu) is this screen's: it gets the taps, pad and keys first.

    Icons (MenuIcons.h): the game's own X-menu icons, read from the ROM the emulator runs (Bag
    and Pokedex as the player's gender has them), whole-pixel scaled, the pale look on the
    selected tile like the game; Duotone's row gets icons drawn in code in the same style.

    Choosing an entry answers the game (IronMailbox::Menu::CmdChoose + the entry): the game's own menu
    code opens the game's own screen for it (party, Pokedex, Bag, Trainer Card, Options; Save runs
    its own question on the map). Until each of those screens is ours, the touch screen is shown
    while the game's screen is up; back from it, this menu comes back. B / X / Start / the close
    button = the game's own close. A Duotone row closes the menu first, then opens our page.

    The game's data (src/code/menu/field_menu.cpp, the mailbox's +0x40 block for screen 1):
      +0 count, +1 the game's cursor slot, +2 the entry last opened, +4 u8 items[8] (slot order,
      0xFF unused), +0xC s8 kinds[8] (app kind, -1 none), +0x14 subscreen, +0x18 the buttons' work,
      +0x1C GameData, +0x20 the party, +0x24 the money / badges block, +0x28 the player's info.
*/
#include "MenuScreens.h"

#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QLocale>
#include <QPainterPath>
#include <map>

#include "AppScreen.h"
#include "DeviceFacts.h"
#include "MenuDebugCorner.h"
#include "MenuGadgets.h"
#include "MenuIcons.h"
#include "CameraBar.h"
#include "MenuXMenuLook.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "GameData.h"
#include "RouteDex.h"
#include "SaveAge.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

bool MenuBagWanted();   // MenuBag.cpp
bool MenuOptionsWanted();   // MenuOptions.cpp
bool MenuPokedexWanted();   // MenuPokedex.cpp
void MenuPokedexSetWanted(bool on);
int MenuPokedexSpecies(melonDS::NDS* nds);
bool MenuPokedexCounts(MenuHost& host, melonDS::NDS* nds, int& seen, int& caught);
void MenuBagSetWanted(bool on);
bool MenuPartyWanted();   // MenuParty.cpp
void MenuPartySetWanted(bool on);
bool MenuCardWanted();  // MenuCard.cpp
void MenuCardSetWanted(bool on);
bool MenuSaveWanted();  // MenuSave.cpp
void MenuSaveSetWanted(bool on);

namespace
{
// the game's entries (src/code/menu/field_menu.cpp MenuItem; system text 38)
enum : int { ItemClose = 0, ItemPokemon = 1, ItemPokedex = 2, ItemBag = 3, ItemTrainer = 4, ItemSave = 5,
             ItemOptions = 6, ItemBlank = 7, ItemRetire = 8 };
const char* ItemKey(int item)
{
    static const char* keys[] = {"close", "pokemon", "pokedex", "bag", "trainer", "save", "options", "blank", "retire"};
    return item >= 0 && item <= 8 ? keys[item] : "?";
}
// Duotone's own row: ShellPage's numbers
struct DuoRow { const char* key; const char* label; int page; };
const DuoRow DuoRows[] = {{"route_dex", "Route Pokédex", ShellPage::RouteDex}, {"stat_training", "Stat training", ShellPage::StatTraining},
                          {"coop", "Co-op", ShellPage::Coop}, {"settings", "Settings", ShellPage::Settings}};
const int DuoCount = 4;
// which of them are shown: all four, or in the new look (MenuXMenuLook.h) two, Routes and Co-op
const std::vector<int> TodayRows = {0, 1, 2, 3}, NewLookRows = {0, 2};
const char* const DuoShort[DuoCount] = {"Routes", "Training", "Co-op", "Settings"};   // (the slim list's small tiles)
}

class MenuXMenu : public Menu
{
public:
    bool read(const MenuReader& r) override
    {
        Data d;
        look = UiLook::For(UiLook::Screen::XMenu, TouchControls::PhoneLayout());
        dexSpecies = MenuPokedexSpecies(r.nds);   // (the ROM's Pokedex lists, read once per ROM)
        const int count = r.d8(XMenuData::OffCount);
        for (int i = 0; i < 7; i++)
        {
            const int item = r.d8(XMenuData::OffItems + i);
            if (item == 0xFF || item == ItemClose || item == ItemBlank) continue;
            if (item > ItemRetire) return false;   // an entry we don't know: the game's own menu
            d.entries.push_back({item, i, int(s8(r.d8(XMenuData::OffKinds + i)))});
        }
        if (count == 0 || d.entries.empty()) return false;
        d.gameCursor = r.d8(XMenuData::OffCursor);
        d.lastItem = r.d8(XMenuData::OffLastItem);
        // facts for the tiles: money / badges, the player's name, the party (count + HP)
        if (u32 tc = r.d32(XMenuData::OffTrainerCard); MenuReader::ram(tc)) { d.money = r.rd32(tc); d.badges = r.rd32(tc + 4); }
        if (u32 pi = r.d32(XMenuData::OffPlayerInfo); MenuReader::ram(pi))
        {
            d.rosa = r.rd8(pi + 0x1D) == 1;   // (the player's info +0x1D: sex, 1 = Rosa)
            d.name = r.name(pi);
        }
        if (u32 party = r.d32(XMenuData::OffParty); MenuReader::ram(party))
        {
            for (const DuoMon& g : GameData::Party(r.nds, party))
            {
                Mon m;
                if (g.species) { m.species = g.species; m.egg = g.egg; m.hp = g.hp; m.maxHp = g.stats[0]; }
                d.party.push_back(m);
            }
        }
        data = d;
        // the game's icons from the ROM in memory (again when the ROM or the player changes)
        if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr)
            if (cart->GetROM() != gameIcons.rom || d.rosa != gameIcons.rosa)
                MenuIcons::LoadGame(cart->GetROM(), cart->GetROMLength(), d.rosa, gameIcons);
        nds = r.nds;
        return true;
    }

    // the new look's facts that change by themselves: the device's clock and battery, the room, the
    // last save, the Pokedex's counts (read when the menu opens, then once a second)
    void tick(MenuHost& host) override
    {
        slidIn = host.listSlide() >= 1 - 0.001;   // (the menus stop sliding within 0.001: MenuScreens' animating)
        debug.arrived(slidIn);
        if (!look) return;
        Facts f = facts;
        if (factsAge++ % 60 == 0)
        {
            const DeviceFacts::Battery b = DeviceFacts::ReadBattery();
            f.battery = b.percent;
            f.batteryLow = b.low();
            const SaveAge::Saved saved = saveAge.of(host.savePath());
            f.savedMinutes = saved.game ? saved.minutes : -1;
            if (!MenuPokedexCounts(host, nds, f.seen, f.caught)) f.seen = f.caught = -1;
        }
        f.clock = DeviceFacts::Clock();
        const MenuGadgets::CoopFacts coop = MenuGadgets::Coop();
        f.coop = coop.phase == 2 && !coop.reconnecting;
        if (host.shell()) f.account = host.shell()->accountDoor();
        if (f == facts) return;
        facts = f;
        host.redraw();
    }

    void opened() override
    {
        // the focus starts where the game's own cursor is (it remembers the last entry), else the first
        focus = 0;
        for (size_t i = 0; i < data.entries.size(); i++)
            if (data.entries[i].slot == data.gameCursor) focus = int(i);
        padShown = false;
        onAccount = slidIn = false;
        factsAge = 0;
        message.clear();
        bagAsked = nullptr;
        optionsAsked = nullptr;
        bagRefused = false;
        optionsRefused = false;
        partyAsked = nullptr;
        partyRefused = false;
        ownAsked = nullptr;
        ownRefused = 0;
        dexAsked = nullptr;
        dexRefused = false;
        debug.reset();
    }

    void pad(MenuHost& host, const MenuPad& p) override
    {
        if (debug.pad(host, p)) { onAccount = false; return; }   // (Select, and everything while the Debug menu is open)
        const int n = int(data.entries.size());
        if (p.b || p.x || p.start) { host.close(); return; }
        if (hasAccount() && (p.l || (p.a && accountPicked()))) { openAccount(host); return; }
        if (hasAccount() && p.dx && focus < n)   // (Duotone's own two under the rows have a left and a right of their own)
        {
            onAccount = p.dx < 0;
            host.redraw();
            return;
        }
        if (accountPicked()) return;
        if (p.dx || p.dy)
        {
            // the first press only shows the ring (the new look has none: its picked row always shows)
            if (!padShown && !look) { padShown = true; host.redraw(); return; }
            padShown = true;
            move(p.dx, p.dy, n);
            host.redraw();
        }
        if (p.a) { padShown = true; activate(host, focus); }
    }

    void paint(QPainter& p, const Canvas& cPage, MenuHost& host, bool keep) override
    {
        if (look) { paintLook(p, cPage, host, keep); return; }
        const Canvas c = XMenuCanvas(cPage);   // (the list keeps to the window's right edge)
        // Concept C (the lead's choice 2026-12-03, build/mockups/D/C-beside-player.html): a slim list
        // on the right, sliding in (host.listSlide()); the camera pans so the player stands in the
        // middle of the space left of it (MenuScreens::setListRect -> IRONVIEW +0x24)
        const Theme& t = host.theme();
        Layout L = layout(c);
        if (keep) host.setListRect(L.panel, c.safe.left());
        const qreal slide = std::clamp<qreal>(host.listSlide(), 0, 1);
        p.setRenderHint(QPainter::Antialiasing);
        // a light shade over the field (the game's own dim is off meanwhile: AppShell)
        Dim(p, c, 0.16 * slide);
        p.save();
        const qreal dx = (1 - slide) * (L.panel.width() + c.u(40));
        p.translate(dx, 0);
        MenuStyle::Panel(p, c, L.panel, t);
        // header: "Menu" in the player's colour, the money (a phone: a close button at the right)
        Font(p, c, c.phone ? 26 : 22);
        Text(p, L.title, Qt::AlignLeft | Qt::AlignVCenter, "Menu", t.title);
        Font(p, c, c.phone ? 15 : 14);
        Text(p, L.title.adjusted(0, 0, c.phone ? -c.u(56) : 0, 0), Qt::AlignRight | Qt::AlignVCenter, QString("₽ %L1").arg(data.money), t.textDim);
        if (c.phone)
        {
            MenuStyle::Flat(p, c, L.close, c.u(12), t);
            p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(3.5)), Qt::SolidLine, Qt::RoundCap));
            const QRectF x = L.close.adjusted(L.close.width() * 0.33, L.close.height() * 0.33, -L.close.width() * 0.33, -L.close.height() * 0.33);
            p.drawLine(x.topLeft(), x.bottomRight());
            p.drawLine(x.topRight(), x.bottomLeft());
        }
        // the party: six rings, icons inside (HP colour), empty ones faint
        for (int i = 0; i < 6; i++)
        {
            const qreal r = L.party.height() / 2;
            const QPointF ctr(L.party.left() + r + i * (L.party.width() - 2 * r) / 5, L.party.center().y());
            if (i >= int(data.party.size()))
            {
                p.setBrush(t.surfaceBand);
                p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
                p.drawEllipse(ctr, r - c.u(1), r - c.u(1));
                continue;
            }
            const Mon& m = data.party[i];
            const float frac = m.maxHp ? float(m.hp) / m.maxHp : 0;
            const QColor ring = m.egg ? t.textDim : frac > 0.5f ? Duo::Green : frac > 0.2f ? Duo::Amber : Duo::Pink;
            p.setBrush(t.surfaceBand);
            p.setPen(QPen(m.hp == 0 && !m.egg ? t.frame : ring, std::max<qreal>(1, c.u(2))));
            p.drawEllipse(ctr, r - c.u(1), r - c.u(1));
            drawIcon(p, host, m.egg ? 0 : m.species, ctr, r * 2.1);
        }
        // the game's entries, one column in the game's order
        std::vector<QRectF> rects(data.entries.size());
        for (size_t i = 0; i < data.entries.size(); i++)
        {
            const Entry& e = data.entries[i];
            const QRectF r = tileRect(L, c, int(i));
            rects[i] = r;
            const bool sel = focus == int(i);   // the game's cursor: the selected tile
            // (Rosa: the selected row in its own item's colours, MenuStyle::ForPage)
            MenuStyle::Tile(p, c, r, c.u(14), MenuStyle::ForPage(t, accentOf(e.item)), true, sel);
            const MenuIcons::Icon* ic = gameIcons.loaded && e.item >= 0 && e.item < 9 && gameIcons.items[e.item].ok() ? &gameIcons.items[e.item] : nullptr;
            const qreal iconSide = r.height() - c.u(8);
            const QRectF iconBox(r.left() + c.u(4), r.center().y() - iconSide / 2, iconSide, iconSide);
            QRectF drawn = iconBox;
            if (ic) drawn = MenuIcons::DrawApp(p, iconBox, ic->normal, MenuIcons::Accent(ic->normal), sel);
            else
            {
                const int ai = accentOf(e.item), aa = ai >= 0 && ai < MenuStyle::AccentCount ? ai : MenuStyle::AccentDuotone;
                MenuStyle::Badge(p, c, iconBox.adjusted(c.u(4), c.u(4), -c.u(4), -c.u(4)), t.accent(ai), t.accentDark[aa], sel, t.accentPale[aa]);
            }
            const qreal tx = std::max(iconBox.right(), drawn.right()) + c.u(10);
            const QRectF tb(tx, r.top(), r.right() - tx - c.u(6), r.height());
            Font(p, c, c.phone ? 18 : 16);
            Text(p, QRectF(tb.left(), r.top() + r.height() * 0.10, tb.width(), r.height() * 0.46), Qt::AlignLeft | Qt::AlignVCenter, label(e.item), t.text);
            Font(p, c, c.phone ? 12 : 11);
            Text(p, QRectF(tb.left(), r.top() + r.height() * 0.54, tb.width(), r.height() * 0.34), Qt::AlignLeft | Qt::AlignVCenter, shortFact(e.item), t.textDim);
        }
        // Duotone's own four (2 x 2 small tiles)
        Font(p, c, 11);
        Text(p, L.duoLabel, Qt::AlignLeft | Qt::AlignVCenter, "DUOTONE", t.textDim);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.drawLine(QPointF(L.duoLabel.left() + c.u(78), L.duoLabel.center().y()), QPointF(L.duoLabel.right(), L.duoLabel.center().y()));
        QRectF duos[DuoCount];
        for (int i = 0; i < DuoCount; i++)
        {
            const QRectF r = duoRect(L, c, i);
            duos[i] = r;
            MenuStyle::Flat(p, c, r, c.u(12), t);
            const MenuIcons::Icon& ic = MenuIcons::OwnIcon(i, t.rosa);
            const qreal is = r.height() - c.u(10);
            const QRectF drawn = MenuIcons::DrawApp(p, QRectF(r.left() + c.u(5), r.center().y() - is / 2, is, is), ic.normal, MenuIcons::OwnAccent(i, t.rosa),
                                                    padShown && focus == int(data.entries.size()) + i);
            // (the label after the tile as drawn: whole-pixel icons can come out bigger than asked)
            const qreal lx = std::max(r.left() + is + c.u(11), drawn.right() + c.u(6));
            Font(p, c, c.phone ? 14 : 12);
            Text(p, QRectF(lx, r.top(), r.right() - lx - c.u(2), r.height()), Qt::AlignLeft | Qt::AlignVCenter, DuoShort[i], t.text);
        }
        if (!message.isEmpty()) MenuStyle::Strip(p, c, L.message, t, message);
        // the controller's focus (shown after the first D-pad press, never for touch)
        if (padShown)
        {
            const QRectF f = focus < int(data.entries.size()) ? rects[focus] : duos[focus - data.entries.size()];
            const int nE = int(data.entries.size());
            MenuStyle::Theme ft = focus < nE ? MenuStyle::ForPage(t, accentOf(data.entries[focus].item)) : t;
            if (focus >= nE && MenuStyle::OwnPalette() != 0)
            {
                const MenuStyle::OwnTone o = MenuStyle::OwnColours(focus - nE, t.rosa);
                ft = MenuStyle::WithYou(t, o.bright, o.dark, o.pale);
            }
            MenuStyle::Focus(p, c, f, c.u(focus < nE ? 14 : 12), ft);
        }
        p.restore();
        if (keep)
        {
            // (tap areas where they are drawn now: during the slide they move with it)
            entryRects = rects;
            for (auto& r : entryRects) r.translate(dx, 0);
            for (int i = 0; i < DuoCount; i++) duoRects[i] = duos[i].translated(dx, 0);
            panelRect = L.panel.translated(dx, 0);
            closeRect = c.phone ? L.close.translated(dx, 0) : QRectF();
        }
        debug.paint(p, c, t, slide, keep);   // (over the map at the top left, in front of the list)
    }

    void press(MenuHost&, QPointF at) override { targets.press(at); }
    void drag(MenuHost&, QPointF, QPointF to) override { targets.drag(to); }
    void lost(MenuHost&) override { targets.lost(); }
    void lift(MenuHost& host, QPointF from, QPointF to) override
    {
        const QString tapped = look ? tappedInLook(from, to) : tappedToday(from, to);
        if (tapped.isEmpty()) return;
        if (debug.tap(host, tapped)) { onAccount = false; return; }   // (its button, and every tap while its menu is open)
        if (tapped.startsWith("account.")) { openAccount(host); return; }
        if (tapped == Beside || tapped == "xmenu.close") { host.close(); return; }
        for (int i = 0; i < count(); i++)
            if (tapped == nameOf(i)) { padShown = onAccount = false; focus = i; activate(host, i); return; }
    }

    bool key(MenuHost& host, int qtKey, const QString&) override
    {
        if (debug.key(qtKey)) { host.redraw(); return true; }
        if (qtKey == Qt::Key_Escape) { host.close(); return true; }
        return false;
    }

    bool numberKey(MenuHost& host, int digit) override
    {
        if (digit < 1 || digit > int(data.entries.size())) return false;
        focus = digit - 1;
        activate(host, focus);
        return true;
    }

    void refused(int why) override
    {
        // our Bag isn't possible here (a place with its own Bag rules, an older game module): the game's own
        if (bagAsked) { MenuHost* h = bagAsked; bagAsked = nullptr; bagRefused = true; h->showGameScreen(); h->answer(IronMailbox::Menu::CmdChoose, u32(ItemBag)); return; }
        // our Options isn't possible (an older game module): the game's own Options, or the old Settings page (the new look's one
        // row for both: that page, or Duotone's settings couldn't be reached)
        if (optionsAsked) { MenuHost* h = optionsAsked; optionsAsked = nullptr; optionsRefused = true;
                            if (optionsFromSettings || look) { h->openDuotonePage(ShellPage::Settings); h->close(); }
                            else { h->showGameScreen(); h->answer(IronMailbox::Menu::CmdChoose, u32(ItemOptions)); }
                            return; }
        if (partyAsked) { MenuHost* h = partyAsked; partyAsked = nullptr; partyRefused = true; h->showGameScreen(); h->answer(IronMailbox::Menu::CmdChoose, u32(ItemPokemon)); return; }
        // our card / Save aren't possible (no room for the card's data, an older game module): the game's own
        if (ownAsked)
        {
            MenuHost* h = ownAsked;
            ownAsked = nullptr;
            ownRefused |= 1 << ownItem;
            if (ownItem != ItemSave) h->showGameScreen();
            h->answer(IronMailbox::Menu::CmdChoose, u32(ownItem));
            return;
        }
        // ... or our Pokedex (the game's structures weren't where expected, an older game module)
        if (dexAsked) { MenuHost* h = dexAsked; dexAsked = nullptr; dexRefused = true; h->showGameScreen(); h->answer(IronMailbox::Menu::CmdChoose, u32(ItemPokedex)); return; }
        message = QString("The game didn't take that (reason %1).").arg(why);
    }

    QJsonObject state() const override
    {
        QJsonArray entries;
        for (size_t i = 0; i < data.entries.size(); i++)
        {
            const Entry& e = data.entries[i];
            QJsonObject o{{"item", e.item}, {"key", ItemKey(e.item)}, {"label", label(e.item)}, {"slot", e.slot}, {"kind", e.kind}};
            o["rect"] = rectJson(placeOf(int(i)));
            entries.append(o);
        }
        QJsonArray duoRows;
        for (size_t i = 0; i < duo().size(); i++) duoRows.append(QJsonObject{{"key", DuoRows[duo()[i]].key}, {"rect", rectJson(placeOf(int(data.entries.size() + i)))}});
        QJsonArray party;
        for (const Mon& m : data.party) party.append(QJsonObject{{"species", m.egg ? 0 : m.species}, {"hp", m.hp}, {"max_hp", m.maxHp}, {"egg", m.egg}});
        return QJsonObject{{"entries", entries}, {"duotone", duoRows}, {"focus", focus}, {"pad_shown", padShown},
                           {"game_cursor", data.gameCursor}, {"last_item", data.lastItem}, {"money", int(data.money)},
                           {"badges", int(data.badges)}, {"name", data.name}, {"party", party},
                           {"panel", rectJson(look ? targets.rect("xmenu.list") : panelRect)}, {"close", rectJson(look ? QRectF() : closeRect)}, {"message", message},
                           {"rosa", data.rosa}, {"game_icons", gameIcons.loaded}, {"icons_rosa", gameIcons.rosa},
                           {"debug", debug.state(look ? &targets : nullptr)}, {"look", lookState()}, {"account", accountState()}};
    }

    // menu_act: {"act": "choose", "entry": 3 | "bag"}, {"act": "duotone", "page": "settings"},
    // {"act": "focus", "to": n}, {"act": "debug", ...} (MenuDebugCorner::act); "close" is the framework's
    QString act(MenuHost& host, const QJsonObject& a) override
    {
        const QString what = a["act"].toString();
        if (what == "choose")
        {
            const QJsonValue v = a["entry"];
            for (size_t i = 0; i < data.entries.size(); i++)
                if ((v.isDouble() && data.entries[i].item == v.toInt()) || (v.isString() && v.toString() == ItemKey(data.entries[i].item)))
                {
                    focus = int(i);
                    activate(host, focus);
                    return {};
                }
            return "that entry isn't in the game's menu now";
        }
        if (what == "duotone")
        {
            for (int i = 0; i < int(duo().size()); i++)
                if (a["page"].toString() == DuoRows[duo()[i]].key) { activate(host, int(data.entries.size()) + i); return {}; }
            return "no such Duotone page";
        }
        if (what == "debug") return debug.act(host, a);
        if (what == "bag_screen") { MenuBagSetWanted(a["on"].toBool(true)); return {}; }
        if (what == "party_screen") { MenuPartySetWanted(a["on"].toBool(true)); return {}; }   // our party on / off (tests)   // our Bag on / off (tests: the game's Bag)
        if (what == "dex_screen") { MenuPokedexSetWanted(a["on"].toBool(true)); return {}; }   // our Pokedex on / off (tests: the game's)
        if (what == "bag_screen") { MenuBagSetWanted(a["on"].toBool(true)); return {}; }   // our Bag on / off (tests: the game's Bag)
        if (what == "card_screen") { MenuCardSetWanted(a["on"].toBool(true)); return {}; }   // our Trainer Card on / off
        if (what == "save_screen") { MenuSaveSetWanted(a["on"].toBool(true)); return {}; }   // our Save on / off
        if (what == "focus") { onAccount = false; focus = std::clamp(a["to"].toInt(), 0, count() - 1); padShown = true; host.redraw(); return {}; }
        return "unknown act (choose, duotone, focus, close)";
    }

private:
    struct Entry { int item, slot, kind; };
    struct Mon { int species = 0, hp = 0, maxHp = 0; bool egg = false; };
    struct Data
    {
        std::vector<Entry> entries;
        int gameCursor = 0, lastItem = 0;
        u32 money = 0, badges = 0;
        QString name;
        bool rosa = false;
        std::vector<Mon> party;
    };
    struct Layout { QRectF panel, title, party, duoLabel, close, message, tiles; qreal pitch = 58, rowH = 52; };

    // the slim list (mock-up C, 1024 x 576 canvas: 232 wide, 14 from the top / right edge; a phone:
    // 300 wide on its 1280 canvas, rows / tiles >= 44 units)
    Layout layout(const Canvas& c) const
    {
        Layout L;
        const bool ph = c.phone;
        // full height of the area whatever its shape: a phone wider than 16:9 is scaled by its width,
        // which left the list short of the bottom (2026-12-03, the lead); the extra goes to the rows
        const qreal W = ph ? 300 : 232, top = ph ? 10 : 14, pad = 12;
        // (a phone: exactly the safe rect's height, clear of the corners: TouchControls::ContentArea)
        const qreal H = ph ? c.safe.height() / c.k - 2 * top : std::max<qreal>(576 - 2 * top, c.safe.height() / c.k - 2 * top), extra = H - (576 - 2 * top);
        L.panel = c.fromRight(ph ? 12 : 20, top, W, H);
        const qreal x = L.panel.left() + c.u(pad), w = L.panel.width() - c.u(2 * pad);
        L.title = QRectF(x + c.u(4), L.panel.top() + c.u(ph ? 10 : 10), w - c.u(8), c.u(ph ? 44 : 30));
        if (ph) L.close = QRectF(L.panel.right() - c.u(pad + 46), L.panel.top() + c.u(8), c.u(46), c.u(46));
        L.party = QRectF(x + c.u(2), L.panel.top() + c.u(ph ? 58 : 44), w - c.u(4), c.u(ph ? 28 : 26));
        const qreal rowsTop = ph ? 94 : 82, rowsEnd = (ph ? 428 : 432) + extra;   // (from the panel's top)
        const int n = std::max<int>(1, int(data.entries.size()));
        const qreal grow = std::min<qreal>(10, extra / n);   // (taller rows when there's room)
        L.rowH = (ph ? 50 : 52) + grow;
        L.pitch = std::min<qreal>((ph ? 56 : 58) + grow, (rowsEnd - rowsTop + (ph ? 6 : 6)) / n);
        L.rowH = std::min(L.rowH, L.pitch - 4);
        L.tiles = QRectF(x, L.panel.top() + c.u(rowsTop), w, c.u(rowsEnd - rowsTop));
        L.duoLabel = QRectF(x + c.u(2), L.panel.top() + c.u((ph ? 434 : 438) + extra), w - c.u(4), c.u(14));
        L.message = QRectF(x, L.panel.bottom() - c.u(ph ? 116 : 106), w, c.u(48));
        return L;
    }
    QRectF tileRect(const Layout& L, const Canvas& c, int i) const
    {
        return QRectF(L.tiles.left(), L.tiles.top() + c.u(i * L.pitch), L.tiles.width(), c.u(L.rowH));
    }
    QRectF duoRect(const Layout& L, const Canvas& c, int i) const
    {
        const qreal gap = c.u(c.phone ? 6 : 4), bw = (L.tiles.width() - gap) / 2, bh = c.u(c.phone ? 46 : 36), pitch = c.u(c.phone ? 52 : 42);
        return QRectF(L.tiles.left() + (i % 2) * (bw + gap), L.duoLabel.bottom() + c.u(c.phone ? 8 : 10) + (i / 2) * pitch, bw, bh);
    }
    void move(int dx, int dy, int n)
    {
        // the entries: one column; below the last, Duotone's own (two side by side: 2 x 2, the new look one row)
        const int last = int(duo().size()) / 2 - 1;   // their bottom row
        if (focus < n)
        {
            if (dy < 0) focus = focus > 0 ? focus - 1 : n + last * 2;   // (up from the first: the bottom row)
            else if (dy > 0) focus = focus + 1 < n ? focus + 1 : n;
        }
        else
        {
            const int i = focus - n, col = i % 2, row = i / 2;
            if (dx) focus = n + row * 2 + (col == 0 ? 1 : 0);
            if (dy < 0) focus = row > 0 ? n + (row - 1) * 2 + col : n - 1;
            else if (dy > 0) focus = row < last ? n + (row + 1) * 2 + col : 0;
        }
    }
    // ---- the account pages' button (the new look's; none where they can't be opened) ----
    bool hasAccount() const { return look && facts.account.there; }
    bool accountPicked() const { return hasAccount() && onAccount; }
    void openAccount(MenuHost& host)
    {
        if (!slidIn) return;   // (as the "!": while the game's own menu is still opening its page would wait for a later close)
        // the game leaves SAVE out of its menu where it can't be used
        const bool saves = std::any_of(data.entries.begin(), data.entries.end(), [](const Entry& e) { return e.item == ItemSave; });
        host.shell()->accountFor(data.name, saves);
        host.openDuotonePage(ShellPage::Account);
        host.close();
    }
    void activate(MenuHost& host, int i)
    {
        const int n = int(data.entries.size());
        if (i < n)
        {
            const int item = data.entries[i].item;
            // the game's own screen opens (ours later: one screen file each); Save asks on the map
            if (item == ItemBag && MenuBagWanted() && !bagRefused) { bagAsked = &host; host.answer(CmdBagOpen); return; }   // our Bag (MenuBag.cpp)
            if (item == ItemOptions && MenuOptionsWanted() && !optionsRefused)   // our Options (MenuOptions.cpp)
            { optionsAsked = &host; optionsFromSettings = false; MenuStyle::SetSettingsPage(false); host.answer(CmdOptionsOpen); return; }
            if (item == ItemPokemon && MenuPartyWanted() && !partyRefused) { partyAsked = &host; host.answer(CmdPartyOpen); return; }   // our party (MenuParty.cpp)
            if ((item == ItemTrainer && MenuCardWanted()) || (item == ItemSave && MenuSaveWanted()))
                if (!(ownRefused >> item & 1))
                {
                    ownAsked = &host;
                    ownItem = item;
                    host.answer(item == ItemTrainer ? CmdCardOpen : CmdSaveOpen);   // our card / Save
                    return;
                }
            if (item == ItemPokedex && MenuPokedexWanted() && !dexRefused && dexSpecies > 0)   // our Pokedex (MenuPokedex.cpp)
                { dexAsked = &host; host.answer(CmdDexOpen, u32(dexSpecies)); return; }
            if (item != ItemSave) host.showGameScreen();
            host.answer(IronMailbox::Menu::CmdChoose, u32(item));
            return;
        }
        if (i < count())
        {
            const DuoRow& row = DuoRows[duo()[i - n]];
            // Settings = our Options screen (the game's options and Duotone's, one page)
            if (row.page == ShellPage::Settings && MenuOptionsWanted() && !optionsRefused)
            { optionsAsked = &host; optionsFromSettings = true; MenuStyle::SetSettingsPage(true); host.answer(CmdOptionsOpen); return; }
            host.openDuotonePage(row.page);
            host.close();
        }
    }
    static int accentOf(int item)
    {
        switch (item)
        {
        case ItemPokemon: return AccentPokemon;
        case ItemPokedex: return AccentPokedex;
        case ItemBag: return AccentBag;
        case ItemTrainer: return AccentTrainer;
        case ItemSave: return AccentSave;
        case ItemOptions: return AccentOptions;
        case ItemRetire: return AccentRetire;
        default: return AccentDuotone;
        }
    }
    QString label(int item) const
    {
        switch (item)
        {
        case ItemPokemon: return "Pokémon";
        case ItemPokedex: return "Pokédex";
        case ItemBag: return "Bag";
        case ItemTrainer: return data.name.isEmpty() ? QString("Trainer") : data.name;
        case ItemSave: return "Save";
        case ItemOptions: return "Options";
        case ItemRetire: return "Retire";
        default: return "?";
        }
    }
    QString fact(int item) const
    {
        switch (item)
        {
        case ItemPokemon: return QString("%1 in your party").arg(data.party.size());
        case ItemPokedex: return "Seen and caught";
        case ItemBag: return "Items, Medicine, TMs";
        case ItemTrainer: return QString("Trainer Card · %1 badge%2").arg(__builtin_popcount(data.badges)).arg(__builtin_popcount(data.badges) == 1 ? "" : "s");
        case ItemSave: return "Write your progress";
        case ItemOptions: return "Text, sound, buttons";
        case ItemRetire: return "Leave the challenge";
        default: return {};
        }
    }
    QString shortFact(int item) const
    {
        switch (item)
        {
        case ItemPokemon: return QString("%1 in your party").arg(data.party.size());
        case ItemPokedex: return "Seen and caught";
        case ItemBag: return "Items";
        case ItemTrainer: return "Trainer Card";
        case ItemSave: return "Write progress";
        case ItemOptions: return "Text, sound";
        case ItemRetire: return "Leave the challenge";
        default: return {};
        }
    }
    void drawIcon(QPainter& p, MenuHost& host, int species, QPointF ctr, qreal size)
    {
        if (species <= 0) return;
        const QImage img = GameData::MonIconSheet(species);
        if (img.isNull() || img.width() < 32 || img.height() < 32) return;
        // the PC icon's first frame, its drawing (not its frame: the game draws it low in the 32 x 32)
        // centred in the ring, at a whole number of device pixels
        const qreal dv = PanelStyle::DeviceScale(p);
        MenuIcons::DrawCentred(p, ctr, std::max(1, int(std::lround(size * dv / 32))), img, QRect(0, 0, 32, 32));
    }
    // ---- what is tapped, by name: the one thing the two looks tell the rest of the screen ----
    // "xmenu.<key>" of an entry or one of Duotone's own, "xmenu.close", "xmenu.list" (the list, on none of them), the
    // corner's "corner.<key>" (MenuDebugCorner), or Beside: nothing of the menu's
    static inline const QString Beside = "beside";
    const std::vector<int>& duo() const { return look ? NewLookRows : TodayRows; }
    int count() const { return int(data.entries.size() + duo().size()); }
    QString nameOf(int i) const
    {
        const int n = int(data.entries.size());
        return QString("xmenu.") + (i < n ? ItemKey(data.entries[i].item) : DuoRows[duo()[i - n]].key);
    }
    QRectF placeOf(int i) const   // where the look that is on last drew it
    {
        if (look) return targets.rect(nameOf(i));
        if (i < int(entryRects.size())) return entryRects[i];
        i -= int(data.entries.size());
        return i >= 0 && i < DuoCount ? duoRects[i] : QRectF();
    }
    QString tappedInLook(QPointF from, QPointF to)
    {
        const bool beside = targets.at(from).isEmpty() && targets.at(to).isEmpty();
        const QString tapped = targets.lift(to);
        return beside ? Beside : tapped;
    }
    QString tappedToday(QPointF from, QPointF to) const
    {
        const auto at = [this](QPointF pt) {
            if (const QString corner = debug.at(pt); !corner.isEmpty()) return corner;
            for (int i = 0; i < count(); i++) if (placeOf(i).contains(pt)) return nameOf(i);
            if (closeRect.contains(pt)) return QString("xmenu.close");
            return panelRect.isEmpty() || panelRect.contains(pt) ? QString("xmenu.list") : Beside;
        };
        const QString pressed = at(from);
        return pressed == at(to) ? pressed : QString();
    }

    // ---- the new look (MenuXMenuLook.h; which screens have it: UiLook.h) ----
    void paintLook(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
    {
        const auto hint = [&](int action) { return host.controlHint(action); };
        using Tips = std::vector<UiPrompt>;
        const UiPrompt open{{UiButton::A}, debug.isOpen() ? "OK" : "OPEN"}, leave{{UiButton::B}, "CLOSE"};
        const XMenuLook::Prompts prompts{UiPrompts(hint, accountPicked() ? Tips{open, {{UiButton::Right}, "BACK"}, leave} : Tips{{{UiButton::Up, UiButton::Down}, "CHOOSE"}, open, leave}),
                                         UiPrompts(hint, {{{UiButton::Select}, ""}}), UiPrompts(hint, {{{UiButton::L}, ""}})};
        UiPage page(p, c.room(XMenuLook::Low), *look, data.rosa, targets, keep);
        XMenuView shown = view(c.viewers);
        shown.moneyAlone = !c.viewers && CameraBar::Shows(c.screen.size());   // (a video hasn't the bar)
        XMenuLook::Paint(page, shown, prompts, host.listSlide());
        // (where the list stands once it is in: the camera makes room for that)
        if (keep) host.setListRect(XMenuLook::ListAt(page), c.safe.left());
    }
    XMenuView view(bool viewers) const
    {
        using Tone = XMenuView::Tone;
        XMenuView v;
        for (const Entry& e : data.entries)
        {
            XMenuView::Row row{ItemKey(e.item), iconOf(e.item), e.item == ItemTrainer ? label(e.item) : label(e.item).toUpper(), {}, e.item == ItemTrainer};
            if (e.item == ItemPokedex && facts.seen >= 0)
                row.info = {{{"Seen", Tone::Dim}, {QString::number(facts.seen), Tone::White}}, {{"Caught", Tone::Dim}, {QString::number(facts.caught), Tone::White}}};
            if (e.item == ItemSave && facts.savedMinutes >= 0)
            {
                const bool old = facts.savedMinutes >= 60;   // (gold: a while ago)
                row.info = {{{"Saved", old ? Tone::Gold : Tone::Dim}}, {{SaveAge::Words(facts.savedMinutes), old ? Tone::Gold : Tone::White}}};
            }
            v.rows.push_back(row);
        }
        for (int i : duo()) v.buttons.push_back({DuoRows[i].key, QString(DuoShort[i]).toUpper()});
        v.picked = debug.isOpen() || accountPicked() ? -1 : focus;
        v.clock = facts.clock;
        v.money = "₽" + QLocale(QLocale::English).toString(data.money);
        v.battery = facts.battery >= 0;
        v.batteryLow = facts.batteryLow;
        v.coop = facts.coop;
        for (const Mon& m : data.party) v.party.push_back({m.egg ? GameData::EggIcon(m.species) : m.species, m.hp, m.maxHp, m.egg});
        v.message = message;
        v.account = facts.account;
        v.accountPicked = accountPicked();
        v.corner = !viewers;
        const BugCornerView bug = debug.view();
        v.cornerOpen = bug.open;
        v.cornerRows = bug.rows;
        v.cornerPicked = bug.picked;
        return v;
    }
    std::string iconOf(int item) const
    {
        switch (item)
        {
        case ItemPokedex: return data.rosa ? "xmenu.icon.dex.rosa" : "xmenu.icon.dex";
        case ItemBag: return data.rosa ? "xmenu.icon.bag.rosa" : "xmenu.icon.bag";
        case ItemTrainer: return "xmenu.icon.card";
        case ItemSave: return "xmenu.icon.save";
        case ItemOptions: return "xmenu.icon.options";
        case ItemRetire: return "xmenu.icon.retire";
        default: return "xmenu.icon.pokemon";
        }
    }
    QJsonObject lookState() const
    {
        return QJsonObject{{"clock", facts.clock}, {"battery", facts.battery}, {"battery_low", facts.batteryLow}, {"coop", facts.coop},
                           {"seen", facts.seen}, {"caught", facts.caught}, {"saved_minutes", facts.savedMinutes}};
    }
    // (whether a name is shown, never which: this goes into reports)
    QJsonObject accountState() const
    {
        const AccountDoor& a = facts.account;
        return QJsonObject{{"there", hasAccount()}, {"connected", a.connected}, {"named", !a.name.isEmpty()}, {"says", a.says}, {"picked", accountPicked()},
                           {"rect", rectJson(targets.rect("account.button"))}, {"label", rectJson(targets.rect("account.label"))}};
    }
    static QJsonArray rectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }

    struct Facts
    {
        QString clock;
        int battery = -1, seen = -1, caught = -1, savedMinutes = -1;   // -1: not known / none
        bool batteryLow = false, coop = false;
        AccountDoor account;
        bool operator==(const Facts& o) const
        {
            return clock == o.clock && battery == o.battery && seen == o.seen && caught == o.caught && savedMinutes == o.savedMinutes
                && batteryLow == o.batteryLow && coop == o.coop && account == o.account;
        }
    };
    Facts facts;
    SaveAge saveAge;
    unsigned factsAge = 0;
    const RomArt* look = nullptr;     // the new look's parts while it is on, else null: asked once a frame (read()), the answer for all of the screen
    UiTargets targets;                // the new look's, as last painted
    melonDS::NDS* nds = nullptr;      // (tick() only, right after read() on the emulator thread)

    MenuHost* partyAsked = nullptr;   // the Pokemon entry asked for our party screen
    bool partyRefused = false;
    MenuHost* dexAsked = nullptr;   // the Pokedex entry asked for our Pokedex (cleared when it opens / is refused)
    bool dexRefused = false;
    int dexSpecies = 0;             // the species the ROM's Pokedex lists hold (0 = not readable: the game's Pokedex)
    MenuHost* bagAsked = nullptr;   // the Bag entry asked for our Bag (cleared when it opens / is refused)
    MenuHost* ownAsked = nullptr;   // the Trainer Card / Save entry asked for ours (ownItem); refused ones: ownRefused bits
    int ownItem = 0, ownRefused = 0;
    bool bagRefused = false;
    MenuHost* optionsAsked = nullptr;   // Options / Settings asked for our Options screen
    bool optionsRefused = false, optionsFromSettings = false;
    Data data;
    MenuIcons::GameSet gameIcons;   // the game's own icons (read() on the emulator thread; the framework's mutex)
    int focus = 0;
    bool padShown = false;
    bool onAccount = false;           // the D-pad went left to the account's button
    bool slidIn = false;
    QString message;
    MenuDebugCorner debug;   // the "!" at the top left and its Debug menu
    std::vector<QRectF> entryRects;   // today's look: where its paint put things
    QRectF duoRects[DuoCount], panelRect, closeRect;
};

DUO_MENU_SCREEN(ScreenXMenu, "xmenu", MenuXMenu);
