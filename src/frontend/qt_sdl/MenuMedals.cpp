/*
    Duotone: the Medal Box (GPL-3.0, same as melonDS). What it is and how its files divide it:
    MenuMedals.h. Here: reading, input, the control port.
*/
#include "MenuMedals.h"

#include <QJsonArray>

#include "GameData.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"

namespace MedalScreen
{
static const int KindFirst[KindCount + 1] = {0, 7, 105, 161, 236, 255};
int kindOf(int medal) { for (int k = 0; k < KindCount; k++) if (medal < KindFirst[k + 1]) return k; return Challenge; }

bool MenuMedals::read(const MenuReader& r)
{
    if (!MenuGadgetsWanted() || r.d8(GadgetData::OffPart) != 1) return false;
    const u32 block = r.d32(GadgetData::OffSave);
    if (!MenuReader::ram(block)) return false;
    if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr) loadRom(cart->GetROM(), cart->GetROMLength());
    std::array<u8, MedalCount * 4 + 4> raw{};
    r.read(block, raw.data(), MedalCount * 4);
    r.read(block + 0x3FC, raw.data() + MedalCount * 4, 4);
    if (raw != last)
    {
        last = raw;
        for (int i = 0; i < MedalCount; i++)
        {
            const u16 date = raw[i * 4] | raw[i * 4 + 1] << 8, flags = raw[i * 4 + 2] | raw[i * 4 + 3] << 8;
            Medal& m = medals[i];
            m.year = date & 0x7F;
            m.month = (date >> 7) & 0xF;
            m.day = (date >> 11) & 0x1F;
            m.state = flags & 7;
            m.fresh = flags & 8;
        }
        favourite = raw[MedalCount * 4];
        rank = std::min<int>(raw[MedalCount * 4 + 1], 4);
        given = raw[MedalCount * 4 + 2] != 0;
        changed = true;
    }
    return true;
}

void MenuMedals::pad(MenuHost& host, const MenuPad& pd)
{
    if (pd.b || pd.x || pd.start) { host.answer(CmdGadgetBack); return; }
    if (pd.select) { host.showGameScreen(); host.answer(CmdGadgetGame); return; }
    const std::vector<int> list = shownList();
    const int n = int(list.size()), cols = columns(lastCanvas);
    if (pd.l || pd.r) { setTab((tab + (pd.r ? 1 : KindCount)) % (KindCount + 1)); host.redraw(); return; }
    if (pd.y) { mine = !mine; focus = 0; sc.reset(); host.redraw(); return; }
    if (pd.dx || pd.dy)
    {
        if (n > 0 && !sc.staysVisible(std::clamp(focus, 0, n - 1) / cols))   // (a focus a drag left out of view: the nearest row in view)
        {
            padShown = true;
            focus = std::clamp(sc.nearestVisible(std::clamp(focus, 0, n - 1) / cols) * cols + focus % cols, 0, n - 1);
            follow(lastCanvas, n);
        }
        else if (!padShown) padShown = true;
        else if (n > 0)
        {
            int f = std::clamp(focus, 0, n - 1);
            if (pd.dx < 0 && f % cols > 0) f--;
            else if (pd.dx > 0 && f % cols < cols - 1 && f + 1 < n) f++;
            else if (pd.dy < 0 && f - cols >= 0) f -= cols;
            else if (pd.dy > 0) f = f + cols < n ? f + cols : (f / cols < (n - 1) / cols ? n - 1 : f);
            focus = f;
            follow(lastCanvas, n);
        }
        host.redraw();
    }
    if (pd.a) { padShown = true; host.redraw(); }
}

void MenuMedals::paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
{
    if (const RomArt* art = look(host)) { paintLook(p, c, *art, host, keep); return; }
    if (keep) targets = {};
    paintToday(p, c, host, keep);
}

void MenuMedals::press(MenuHost& host, QPointF at)
{
    targets.press(at);
    sliding = newPainted() && keptBar.contains(at);
    const bool list = sliding ? sc.press(forBar(at), QRectF(), QRectF(keptBar.y(), keptBar.x(), keptBar.height(), keptBar.width())) : sc.press(at, keptGrid, newPainted() ? more.grip() : MenuScroll::Bar(keptBar));
    if (list || newPainted()) host.redraw();
}

void MenuMedals::drag(MenuHost& host, QPointF, QPointF to)
{
    targets.drag(to);
    if (!sc.drag(forBar(to))) return;
    targets.lost();   // (the list follows the finger now: no tap)
    host.redraw();
}

void MenuMedals::lost(MenuHost& host)
{
    sc.letGo();
    targets.lost();
    host.redraw();
}

QString MenuMedals::todayAt(QPointF at) const
{
    for (const auto& [medal, r] : keptCells) if (r.contains(at)) return QString("medals.cell.%1").arg(medal);
    for (int i = 0; i < int(keptTabs.size()); i++) if (keptTabs[i].contains(at)) return QString("medals.kind.%1").arg(i);
    for (int i = 0; i < int(keptPages.size()); i++) if (keptPages[i].contains(at)) return i == 0 ? "medals.prev" : "medals.next";
    for (int i = 0; i < int(keptButtons.size()); i++) if (keptButtons[i].contains(at)) return i == 0 ? "medals.game" : "medals.mine";
    return keptClose.contains(at) ? "medals.close" : QString();
}

void MenuMedals::lift(MenuHost& host, QPointF from, QPointF to)
{
    const QString mine = targets.lift(to);
    if (sc.lift(forBar(to))) { host.redraw(); return; }   // (a scroll, or a touch that stopped one: no tap)
    if (newPainted()) { host.redraw(); tap(host, mine); return; }
    const QString name = todayAt(from);
    if (name == todayAt(to)) tap(host, name);
}

void MenuMedals::tap(MenuHost& host, const QString& name)
{
    if (name.isEmpty() || name == "medals.page" || name == "medals.slider") return;
    const int number = name.section('.', -1).toInt();
    padShown = false;
    if (name == "medals.close" || name == "medals.back") { host.answer(CmdGadgetBack); return; }
    if (name == "medals.game") { host.showGameScreen(); host.answer(CmdGadgetGame); return; }
    if (name.startsWith("medals.cell."))
    {
        const std::vector<int> list = shownList();
        for (size_t k = 0; k < list.size(); k++) if (list[k] == number) focus = int(k);
    }
    else if (name == "medals.mine") { mine = !mine; focus = 0; sc.reset(); }
    else if (name == "medals.prev" || name == "medals.next") sc.wheel((name == "medals.prev" ? -1 : 1) * std::max(1, visibleRows(lastCanvas) - 1));
    else if (name.startsWith("medals.kind.")) setTab(number);
    host.redraw();
}

bool MenuMedals::key(MenuHost& host, int qtKey, const QString&)
{
    if (qtKey == Qt::Key_Escape) { host.answer(CmdGadgetBack); return true; }
    return false;
}

QJsonObject MenuMedals::state() const
{
    int collected = 0, hints = 0, waiting = 0;
    counts(collected, hints, waiting);
    QJsonArray cells, tabs, states;
    for (const auto& [medal, r] : keptCells) cells.append(QJsonObject{{"medal", medal}, {"state", medals[medal].state}, {"rect", RectJson(r)}});
    for (const QRectF& r : keptTabs) tabs.append(RectJson(r));
    for (int i = 0; i < MedalCount; i++) states.append(medals[i].state);
    const std::vector<int> list = shownList();
    QJsonObject o{{"collected", collected}, {"hint_medals", hints}, {"waiting", waiting}, {"rank", rank},
                  {"rank_name", rank < int(ranks.size()) ? ranks[rank] : QString()}, {"favourite", favourite}, {"given", given},
                  {"tab", tab}, {"mine", mine}, {"shown", int(list.size())}, {"focus", focus}, {"top", sc.top()}, {"scroller", sc.json()}, {"scroll_list", RectJson(keptGrid)}, {"scroll_bar", RectJson(keptBar)}, {"cells", cells},
                  {"tabs", tabs}, {"states", states}, {"text_loaded", !names.empty()}, {"message", message}};
    if (!list.empty())
    {
        const int medal = list[std::clamp(focus, 0, int(list.size()) - 1)];
        o["medal"] = medal;
        o["medal_name"] = medals[medal].state == Collected ? line(names, medal) : QString();
    }
    if (keptButtons.size() >= 2) { o["game"] = RectJson(keptButtons[0]); o["filter"] = RectJson(keptButtons[1]); }
    o["close"] = RectJson(keptClose);
    if (newPainted())
    {
        o["back"] = RectJson(targets.rect("medals.back"));
        o["sign"] = more.state();
        o["prev"] = RectJson(targets.rect("medals.prev"));
        o["next"] = RectJson(targets.rect("medals.next"));
        o["pressed"] = targets.pressed();
    }
    return o;
}

QString MenuMedals::act(MenuHost& host, const QJsonObject& a)
{
    const QString what = a["act"].toString();
    if (what == "tab") { setTab(std::clamp(a["to"].toInt(), 0, int(KindCount))); host.redraw(); return {}; }
    if (what == "mine") { mine = a["on"].toBool(true); focus = 0; sc.reset(); host.redraw(); return {}; }
    if (what == "focus") { focus = std::max(0, a["to"].toInt()); padShown = true; follow(lastCanvas, int(shownList().size())); host.redraw(); return {}; }
    if (what == "press")
    {
        if (a["item"].toString() == "game") { host.showGameScreen(); host.answer(CmdGadgetGame); return {}; }
        if (a["item"].toString() == "close") { host.answer(CmdGadgetBack); return {}; }
        return "no such item (game, close)";
    }
    return "unknown act (tab, mine, focus, press)";
}

void MenuMedals::loadRom(const u8* r, u32 len)
{
    if (r == rom) return;
    rom = r;
    names.clear(); descriptions.clear(); hintsText.clear(); ranks.clear();
    describedIn.clear(); hintedIn.clear(); pictures.clear();
    if (!r) return;
    PokeSprite ps;
    ps.setRom(r, len);
    u32 n = 0;
    if (const u8* narc = ps.romFile("a/0/0/2", n))
    {
        names = GameData::TextLines(narc, n, 83, ' ');
        descriptions = GameData::TextLines(narc, n, 80, ' ');
        hintsText = GameData::TextLines(narc, n, 81, ' ');
        ranks = GameData::TextLines(narc, n, 84, ' ');
        describedIn = GameData::TextLines(narc, n, 80);
        hintedIn = GameData::TextLines(narc, n, 81);
    }
    if (const u8* narc = ps.romFile("a/2/3/5", n))
        for (int i = 0; i < MedalCount; i++)
        {
            u32 size = 0;
            const u8* data = PokeSprite::NarcMemberAt(narc, n, i, size);
            pictures.push_back(data && size > 9 && data[9] < MedalsLook::Pictures ? data[9] : -1);
        }
}

void MenuMedals::counts(int& collected, int& hints, int& waiting) const
{
    for (const Medal& m : medals)
    {
        if (m.state == Collected) collected++;
        if (m.state == HintMedal || (m.state == Earned && m.dated())) hints++;
        if (m.state == Earned || m.state == HintWaiting) waiting++;
    }
}

std::vector<int> MenuMedals::shownList() const
{
    std::vector<int> list;
    for (int i = 0; i < MedalCount; i++)
    {
        if (tab > 0 && kindOf(i) != tab - 1) continue;
        if (mine && !inBox(medals[i])) continue;
        list.push_back(i);
    }
    return list;
}

QString MenuMedals::hint(int collected, int waiting, bool brief) const
{
    if (!message.isEmpty()) return message;
    if (!given && brief) return "Mr. Medal has your Medal Box, in Aspertia's Pokémon Center.";
    if (!given) return "Mr. Medal gives you the Medal Box in Aspertia City's Pokémon Center.";
    if (waiting > 0) return QString("Mr. Medal has %1 thing%2 for you in any Pokémon Center.").arg(waiting).arg(waiting == 1 ? "" : "s");
    if (brief) return QString("Collect %1 medals from Mr. Medal in any Pokémon Center.").arg(collected == 0 ? "your" : "new");
    if (collected == 0) return "Medals you earn by playing. Collect them from Mr. Medal in any Pokémon Center.";
    return "Medals you've earned. Collect new ones from Mr. Medal in any Pokémon Center.";
}
}  // namespace MedalScreen

using MedalScreen::MenuMedals;
DUO_MENU_SCREEN(IronMailbox::Menu::ScreenMedalBox, "medals", MenuMedals);
