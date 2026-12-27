/*
    Duotone: the Pal Pad's page in the new look (GPL-3.0, same as melonDS; the page: MenuPalPad.h): what it
    shows. Its painting: MenuPalPadLook.h.
*/
#include "MenuPalPad.h"

#include <algorithm>

#include <QLocale>

#include "UiLook.h"

namespace PalPadScreen
{
namespace
{
QString Number(int n) { return QLocale(QLocale::English).toString(n); }
QString Capital(QString s) { if (!s.isEmpty()) s[0] = s[0].toUpper(); return s; }
}

const RomArt* MenuPalPad::look(MenuHost& host) { return UiLook::For(UiLook::Screen::PalPad, host.phone()); }

void MenuPalPad::tick(MenuHost& host)
{
    const bool now = look(host) != nullptr;
    if (now != duo) { duo = now; sc.reset(); changed = true; }   // (its pages and today's rows aren't the same places)
    if (changed) { changed = false; host.redraw(); }
}

int MenuPalPad::pages() const { return std::clamp((int(coop.partners.size()) + PalPadLook::Seen - 1) / PalPadLook::Seen, 1, PalPadLook::MostPages); }

// The page that most of the partners in sight are on: a dragged list may rest between two
int MenuPalPad::page() const { return std::clamp((sc.top() + PalPadLook::Seen / 2) / PalPadLook::Seen, 0, pages() - 1); }

void MenuPalPad::turn(int to)
{
    const int n = int(coop.partners.size());
    to = std::clamp(to, 0, pages() - 1);
    sc.jump(to * PalPadLook::Seen);
    if (focus < n && focus / PalPadLook::Seen != to) focus = std::min(n - 1, to * PalPadLook::Seen);
}

PalPadLook::View MenuPalPad::view() const
{
    PalPadLook::View v;
    const int n = int(coop.partners.size());
    int sessions = 0, battles = 0;
    for (const Partner& pt : coop.partners) { sessions += pt.sessions; battles += pt.battles; }
    v.name = name;
    v.id = QString("%1").arg(id, 5, 10, QChar('0'));
    v.count = Number(n);
    v.sessions = Number(sessions);
    v.battles = Number(battles);
    v.now = coop.phase == 2;
    if (v.now) v.with = coop.peers.isEmpty() ? QString("in a room") : "with " + coop.peers.join(", ");
    v.pages = pages();
    v.page = page();
    const int top = sc.top();
    for (int i = top; i < top + sc.drawCount() && i < v.pages * PalPadLook::Seen; i++)
    {
        PalPadLook::Partner who;
        if (i < n)
        {
            const Partner& pt = coop.partners[i];
            who = {pt.name, Capital(Ago(pt.last)), Number(pt.sessions), Number(pt.battles), v.now && coop.peers.contains(pt.name)};
            if (who.here) who.last = "With you now";
        }
        v.partners.push_back(who);
    }
    v.picked = padShown && focus < n && focus >= top && focus < top + int(v.partners.size()) ? focus - top : -1;
    const auto state = [&](int button, bool can) {
        const bool on = focus == n + button && (padShown || n == 0);
        return can ? (on ? UiState::Picked : UiState::Plain) : on ? UiState::LockedPicked : UiState::Locked;
    };
    v.coop = state(0, coop.available);
    v.game = state(1, true);
    if (n == 0) v.none = "Nobody yet. People you play co-op with are listed here.";
    v.warns = !message.isEmpty();
    v.says = v.warns ? message : IsPicked(v.coop) ? QString("Host on this Wi-Fi, join a game nearby, or use a room code.")
                               : QString("Friend Codes were for Nintendo WFC, which is gone. They stay in the save: see the game’s Pal Pad.");
    return v;
}

void MenuPalPad::paintLook(QPainter& p, const Canvas& c, const RomArt& art, MenuHost& host, bool keep)
{
    UiPage page(p, c.phone ? c.safe : c.window, art, host.theme().rosa, targets, keep);
    sc.layout(PalPadLook::Step * page.unit(), PalPadLook::Seen, pages() * PalPadLook::Seen);
    sc.step();
    PalPadLook::View v = view();
    v.first = qRound(sc.offsetPx() / page.unit());
    std::vector<UiPrompt> prompts;
    if (IsPicked(v.coop) || IsPicked(v.game)) prompts.push_back({{UiButton::A}, "OPEN"});
    if (v.pages > 1) prompts.push_back({{UiButton::L, UiButton::R}, "PAGE"});
    prompts.push_back({{UiButton::B}, "BACK"});
    PalPadLook::Paint(page, v, UiPrompts([&](int a) { return host.controlHint(a); }, prompts));
    if (!keep) return;
    lastCanvas = c;
    keptTop = sc.top();
    keptRows.clear();
    keptList = page.toWindow(PalPadLook::ListAt());
    keptButtons = {targets.rect("palpad.coop"), targets.rect("palpad.game"), targets.rect("palpad.close")};
}
}  // namespace PalPadScreen
