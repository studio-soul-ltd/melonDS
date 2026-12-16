/*
    Duotone: the Crate Terminal's pages (GPL-3.0, same as melonDS): MenuPCIslandCrates.h.
*/
#include "MenuPCIslandCrates.h"

#include <algorithm>

#include "MenuPCIslandLand.h"
#include "MenuPCStore.h"
#include "MenuPCWindow.h"

namespace PcPage
{
namespace
{
// the most one move asks for (MenuPCBagMoves.h)
constexpr int MoveMost = BagMoves::ItemMost;

// an item as the store's amounts say one (the Bag's, for Put in)
QJsonObject ItemAmount(int item, int count)
{
    return {{"thing", "item"}, {"id", item}, {"want", PcStore::ItemWant(item)}, {"name", QJsonValue()}, {"count", count}};
}

bool IsItem(const QJsonObject& amount) { return amount["thing"].toString() == "item"; }

// how many of `want` the Crates hold, and have room for (duo_pocket_factory's crates)
int InCrates(const QJsonObject& info, int want)
{
    for (const auto& v : info["crates"].toObject()["all"].toArray())
        if (v.toObject()["want"].toInt() == want) return v.toObject()["count"].toInt();
    return 0;
}
int RoomFor(const QJsonObject& info, int want)
{
    const QJsonObject crates = info["crates"].toObject();
    for (const auto& v : crates["rooms"].toArray())
        if (v.toObject()["want"].toInt() == want) return v.toObject()["room"].toInt();
    return crates["room_new"].toInt();
}
// how many of material `want` the Bag's Materials hold
int InMaterials(const QJsonObject& info, int want)
{
    for (const auto& v : info["materials"].toArray())
        if (v.toObject()["want"].toInt() == want) return v.toObject()["count"].toInt();
    return 0;
}
// how many of `item` the Bag holds (of the items the Crates take)
int InBag(const PcView& view, int item)
{
    for (const auto& [it, n] : view.bagForCrates())
        if (it == item) return n;
    return 0;
}
QString Times(const QJsonObject& amount, int count) { return QString("%1 ×%2").arg(ThingName(amount)).arg(count); }
}  // namespace

std::vector<BagMove> CratePages::CollectAll(const QJsonArray& amounts)
{
    std::vector<BagMove> moves;
    for (const auto& v : amounts)
    {
        const QJsonObject a = v.toObject();
        if (IsItem(a)) moves.push_back({a["id"].toInt(), std::min(a["count"].toInt(), MoveMost), BagMove::Way::Out});
    }
    return moves;
}

bool CratePages::AnyItem(const QJsonArray& amounts)
{
    return std::any_of(amounts.begin(), amounts.end(), [](const QJsonValue& v) { return IsItem(v.toObject()); });
}

bool CratePages::back()
{
    if (page == Page::List) return false;
    page = page == Page::Count ? chosen.from : Page::List;
    if (page == Page::List) first = 0;
    return true;
}

int CratePages::most(const PcView& view, const QJsonObject& info) const
{
    const QJsonObject& a = chosen.amount;
    const int want = a["want"].toInt();
    // (the Bag's Materials hold `materials_most` of each: duo_pocket_factory's)
    const int n = !chosen.put ? (IsItem(a) ? InCrates(info, want) : std::min(InCrates(info, want), info["materials_most"].toInt() - InMaterials(info, want)))
                              : std::min(IsItem(a) ? InBag(view, a["id"].toInt()) : InMaterials(info, want), RoomFor(info, want));
    return std::clamp(n, 0, MoveMost);
}

void CratePages::choose(const QJsonObject& amount, bool put)
{
    chosen = {amount, put, -1, page};   // (-1: all of it, the commonest wish, as the count page reads it)
    page = Page::Count;
}

int CratePages::count(int of) const
{
    return chosen.count < 0 ? of : std::min(chosen.count, of);
}

std::vector<CratePages::Row> CratePages::paged(const std::vector<Row>& all)
{
    if (int(all.size()) <= RowsMost) return all;
    const int per = RowsMost - 1, n = int(all.size());
    if (first >= n) first = 0;
    std::vector<Row> out(all.begin() + first, all.begin() + std::min(n, first + per));
    const QString more = QString("More (%1–%2 of %3)").arg(first + 1).arg(first + int(out.size())).arg(n);
    out.push_back({more, true, [this, per, n](PcView&) { first = first + per >= n ? 0 : first + per; }});
    return out;
}

std::vector<CratePages::Row> CratePages::rows(const PcView& view, const QJsonObject& info)
{
    const bool here = view.cratesHere();
    std::vector<Row> all;
    if (page == Page::List)
    {
        // the Crates' things: a tap takes some out
        for (const auto& v : info["crates"].toObject()["all"].toArray())
        {
            const QJsonObject a = v.toObject();
            all.push_back({Times(a, a["count"].toInt()), here, [this, a](PcView&) { choose(a, false); }});
        }
    }
    else if (page == Page::Put)
    {
        // the Bag's items the Crates take, then its Materials
        for (const auto& [item, n] : view.bagForCrates())
        {
            const QJsonObject a = ItemAmount(item, n);
            all.push_back({QString("%1 · in your Bag").arg(Times(a, n)), here && RoomFor(info, a["want"].toInt()) > 0,
                           [this, a](PcView&) { choose(a, true); }});
        }
        for (const auto& v : info["materials"].toArray())
        {
            const QJsonObject a = v.toObject();
            all.push_back({QString("%1 · Materials").arg(Times(a, a["count"].toInt())), here && RoomFor(info, a["want"].toInt()) > 0,
                           [this, a](PcView&) { choose(a, true); }});
        }
    }
    return paged(all);
}

QString CratePages::words(const PcView& view, const QJsonObject& info) const
{
    const bool here = view.cratesHere();
    switch (page)
    {
    case Page::List:
        if (!here) return "Use the Pocket Key to take things out of your Crates or put them in.";
        return info["crates"].toObject()["all"].toArray().isEmpty() ? QString() : QString("Tap a thing to take some out.");
    case Page::Put:
        return view.bagForCrates().empty() && info["materials"].toArray().isEmpty() ? "Your Bag holds nothing your Crates take."
                                                                                     : "Put in what? Your Bag's items, then its Materials.";
    case Page::Count: break;
    }
    const QJsonObject& a = chosen.amount;
    const int of = most(view, info), n = count(of);
    if (of == 0) return chosen.put ? "Your Crates have no room for that now." : "None left in your Crates, or no room for more in your Bag.";
    if (chosen.put)
        return QString("Put in %1 of %2 (room for %3 in your Crates).").arg(Times(a, n)).arg(of).arg(RoomFor(info, a["want"].toInt()));
    return QString("Take out %1 of %2 %3.").arg(Times(a, n)).arg(of).arg(IsItem(a) ? "into your Bag" : "to the Materials in your Bag");
}

std::vector<CratePages::ButtonShown> CratePages::buttons(const PcView& view, const QJsonObject& info) const
{
    const bool here = view.cratesHere();
    switch (page)
    {
    case Page::List:
        return {{Button::CollectAll, "Collect all", here && AnyItem(info["crates"].toObject()["all"].toArray())}, {Button::PutIn, "Put in", here}};
    case Page::Put: return {{Button::Back, "Back", true}};
    case Page::Count: break;
    }
    const int of = most(view, info), n = count(of);
    return {{Button::Less10, "−10", n > 1},
            {Button::Less, "−1", n > 1},
            {Button::More, "+1", n < of},
            {Button::More10, "+10", n < of},
            {Button::Confirm, chosen.put ? "Put in" : "Take out", here && n > 0 && n <= of},
            {Button::Back, "Back", true}};
}

void CratePages::press(Button b, PcView& view, const QJsonObject& info)
{
    const int of = most(view, info), now = count(of);
    switch (b)
    {
    case Button::CollectAll:
    {
        // (one line said at the end of the batch)
        if (!view.cratesHere()) return;
        view.bagMoves(CollectAll(info["crates"].toObject()["all"].toArray()));
        return;
    }
    case Button::PutIn:
        if (!view.cratesHere()) return;
        page = Page::Put;
        first = 0;
        return;
    case Button::Less10: chosen.count = std::max(1, now - 10); return;
    case Button::Less: chosen.count = std::max(1, now - 1); return;
    case Button::More: chosen.count = std::min(of, now + 1); return;
    case Button::More10: chosen.count = std::min(of, now + 10); return;
    case Button::Back: back(); return;
    case Button::Confirm: break;
    }
    const QJsonObject a = chosen.amount;
    const int n = now;
    if (!view.cratesHere() || n <= 0) return;
    if (IsItem(a)) view.bagMoves({{a["id"].toInt(), n, chosen.put ? BagMove::Way::In : BagMove::Way::Out}});
    else
    {
        // a material: the store's alone
        const QJsonObject order{{"do", chosen.put ? "put_in" : "take_from_crates"}, {"want", a["want"]}, {"count", n}};
        view.factory({order, chosen.put ? QString("Into your Crates: %1.").arg(Times(a, n)) : QString("To the Materials in your Bag: %1.").arg(Times(a, n))});
    }
    close();
}

QJsonObject CratePages::state(const PcView& view, const QJsonObject& info) const
{
    static const char* const pages[] = {"list", "put", "count"};
    QJsonObject o{{"page", pages[int(page)]}, {"here", view.cratesHere()}};
    if (page == Page::Count)
    {
        o["thing"] = chosen.amount;
        o["put"] = chosen.put;
        const int of = most(view, info);
        o["count"] = count(of);
        o["most"] = of;
    }
    return o;
}
}  // namespace PcPage
