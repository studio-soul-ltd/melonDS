// Duotone battle panel for melonDS (GPL-3.0, same as melonDS): the Bag and the party in the new look (Duotone
// docs/EMULATOR_BATTLE_UI.md). BattlePanelSideLook.h draws them; this fills them from the battle's state and says
// where their parts are. What a tap means is today's (BattlePanelSide.cpp).
#include <algorithm>
#include <optional>
#include <QImage>
#include <QPainter>
#include "BattlePanel.h"
#include "BattlePanelDraw.h"
#include "BattlePanelParts.h"
#include "BattlePanelSideLook.h"
#include "GameData.h"
#include "OverlayClock.h"
#include "PanelStyle.h"
#include "UiLook.h"
#include "UiPage.h"
#include "UiRoom.h"

namespace SideLook = BattleSideLook;

namespace
{
constexpr UiPlace AtRight{UiPlace::Right, UiPlace::Centre};
static_assert(SideLook::Places::Page == SidePageItems);

// Where the card stands: on a phone clear of its cutout and its round corners (`in`)
SideLook::Places PlacesOn(const UiPage& page, const QMargins& in)
{
    constexpr int Right = 1916, Top = 40;
    if (!page.onPhone()) return SideLook::Places({Right - SideLook::Places::Wide, Top});
    constexpr int Air = 4;
    const int lowest = 1080 - in.bottom() - SideLook::Places::High;
    return SideLook::Places({1920 - in.right() - Air - SideLook::Places::Wide, std::clamp(Top, in.top(), std::max(in.top(), lowest))});
}

QImage FirstFrame(const QImage& sheet) { return sheet.copy(0, 0, 32, 32); }
}

UiRoom BattlePanel::lookRoom(const QRectF& window, bool phone) { return phone ? UiRoom::Phone(window, PixelCanvas::High) : UiRoom(window); }

QMargins BattlePanel::lookMargins(const UiPage& page, const QRectF& window, const QSizeF& clear)
{
    if (!page.onPhone()) return {};
    const qreal unit = page.unit();
    return {qRound(-window.left() / unit), qRound(-window.top() / unit), qRound((window.right() - clear.width()) / unit), qRound((window.bottom() - clear.height()) / unit)};
}

std::vector<std::pair<QRectF, int>> BattlePanel::lookSideParts(const UiPage& page, const QMargins& in) const
{
    const SideLook::Places at = PlacesOn(page, in);
    SideGeom g;
    g.panel = at.card;
    std::copy(std::begin(at.cats), std::end(at.cats), g.cats);
    std::copy(std::begin(at.items), std::end(at.items), g.items);
    std::copy(std::begin(at.mons), std::end(at.mons), g.mons);
    g.catClose = at.catClose, g.desc = at.desc, g.use = at.use, g.prev = at.prev, g.close = at.close, g.next = at.next;
    g.box = at.box, g.switchIn = at.switchIn, g.summary = at.summary, g.back = at.back, g.monClose = at.monClose;
    return sideParts(g);
}

std::vector<std::pair<QRectF, int>> BattlePanel::lookSideHits(const RomArt& art, const QRectF& window, const QSizeF& clear) const
{
    // (a page nothing is drawn on: it knows where the window's own puts its parts)
    QImage none(1, 1, QImage::Format_ARGB32_Premultiplied);
    none.setDevicePixelRatio(lookDensity);
    QPainter p(&none);
    const UiPage page(p, lookRoom(window, PhoneLayout()), art, rosa());
    auto parts = lookSideParts(page, lookMargins(page, window, clear));
    for (auto& part : parts) part.first = page.toWindow(part.first.toRect(), AtRight);
    return parts;
}

void BattlePanel::lookSidePanel(QPainter& p, UiPage& page, const RomArt& art, const QMargins& in)
{
    const SideLook::Places at = PlacesOn(page, in);
    const qint64 now = host.clock().nowMs();
    constexpr qreal SlideMs = 220;
    const qreal still = 1 - std::clamp<qreal>((now - sideOpenMs) / SlideMs, 0, 1);
    if (picture != AppPicture::Recording) sideSliding = still > 0;

    if (sideUp())
    {
        const auto parts = lookSideParts(page, in);
        SideLook::Card card{page, art, rosa(), at, AtRight, still * still * still * (1920 - at.card.x()), {}};
        const int walked = int(parts.size()) - 1;   // (the last is the panel itself)
        if (sidePadUsed && walked > 0) card.cursor = parts[std::clamp(sideCursor, 0, walked - 1)].first.toRect();
        if (picture == AppPicture::Window && still == 0)   // (at rest: what a tap should hit)
            for (const auto& [r, id] : parts) sideDrawn.push_back({page.toWindow(r.toRect(), AtRight), id});

        if (sidePanel == Side::Mon) lookParty(card);
        else if (sideCat >= 0) lookItems(card);
        else
        {
            std::vector<SideLook::Pocket> pockets;
            for (int c = 0; c < 4; c++) pockets.push_back({SideCatNames[c], GameData::ItemIcon(SideCatIcon[c]), state.bagCount[c]});
            SideLook::PaintPockets(card, pockets);
        }
    }
    if (driveHidden)   // the game's screen is being driven: a moment
        PanelStyle::Spinner(p, page.toWindow(at.card, AtRight).center(), 34 * page.unit(), now, theme().you);
}

void BattlePanel::lookItems(const BattleSideLook::Card& card)
{
    const int n = state.bagCount[sideCat];
    SideLook::Items items;
    items.pocket = SideCatNames[sideCat];
    items.page = sidePage;
    items.pages = std::max(1, (n + SidePageItems - 1) / SidePageItems);
    const int first = sidePage * SidePageItems;
    for (int i = first; i < std::min(n, first + SidePageItems); i++)
        items.shown.push_back({GameData::ItemIcon(state.bag[sideCat][i].item), state.bag[sideCat][i].count});

    items.about = n ? "Pick an item." : "Nothing here.";
    if (sideUseReady())
    {
        const State::BagEntry& b = state.bag[sideCat][sideItem];
        if (sideItem >= first && sideItem < first + SidePageItems) items.picked = sideItem - first;
        items.name = GameData::ItemName(b.item);
        if (items.name.isEmpty()) items.name = QString("Item %1").arg(b.item);
        items.about = GameData::Text(DUO_TEXT_ITEM_DESCRIPTION, b.item);
        items.count = b.count;
        items.usable = !state.direct || directItemUsable(b.item);
    }
    SideLook::PaintItems(card, items);
}

void BattlePanel::lookParty(const BattleSideLook::Card& card)
{
    SideLook::Party party;
    for (int i = 0; i < 6; i++)
    {
        const State::Card& from = state.party[i];
        SideLook::Member& to = party.members[i];
        to.there = from.valid;
        if (!from.valid) continue;
        const Mon& m = from.m;
        to.egg = from.egg;
        to.icon = FirstFrame(GameData::MonIconSheet(from.egg ? GameData::EggIcon(0) : m.species));
        if (from.egg) continue;
        to.out = from.out;
        to.name = displayName(m.species, m.nick);
        to.gender = m.gender;
        to.level = m.level;
        to.hp = m.hp;
        to.most = std::max<int>(1, m.maxHP);
        to.status = m.status;
        const auto known = affixInfo.find(m.id);
        if (known != affixInfo.end() && known->second.rarity > 0) to.rarity = known->second.rarity;
    }

    const auto ours = [](const QString& words) { return UiRun{words, SideLook::Words}; };
    const auto theirs = [](const QString& words) { return UiRun{words, SideLook::Words, true}; };
    party.forItem = sideUseItem != 0;
    if (sideMon >= 0 && !party.forItem && state.party[sideMon].valid)
    {
        const State::Card& one = state.party[sideMon];
        party.picked = sideMon;
        party.can = state.direct ? directMonOk(sideMon) : one.able();
        const UiRun name = theirs(party.members[sideMon].name);
        const Mon& leaves = state.targets[chooserSlot()];
        if (one.out) party.line = {name, ours(" is in battle already.")};
        else if (one.m.hp == 0) party.line = {name, ours(" can't battle.")};
        else party.line = {name, ours(" replaces "), leaves.valid ? theirs(displayName(leaves.species, leaves.nick)) : ours("the one choosing"), ours(".")};
    }
    else if (party.forItem)
    {
        party.shorter = {ours("Use it on which Pokémon?")};
        const QString item = GameData::ItemName(sideUseItem);
        party.line = item.isEmpty() ? party.shorter : UiLine{ours(QString("Use the %1 on which Pokémon?").arg(item))};
    }
    else if (state.replace)
        party.line = {ours(state.replCount > 1 ? QString("Send in which Pokémon? (%1 of %2)").arg(state.replPicked + 1).arg(state.replCount) : QString("Send in which Pokémon?"))};
    else party.line = {ours("Choose one to send in.")};
    SideLook::PaintParty(card, party);
}
