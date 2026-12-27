#include "MenuFilters.h"

#include <algorithm>

#include <QJsonArray>

#include "GameData.h"
#include "duo_engine.h"

namespace
{
constexpr char TypesKey[] = "type";
constexpr int TypeColumns = 4, AllTypes = 18, Done = 19;   // AllTypes, Done: the answers, after the types
constexpr int Types[AllTypes] = {0, 9, 10, 11, 12, 14, 1, 3, 4, 2, 13, 6, 5, 7, 15, 16, 8, 17};   // the game's numbers, as the approved page has them
constexpr int Fairy = 17;
constexpr int UnderTheLast = 15;                           // the type over ALL TYPES
constexpr int TypesPicture = 344;                          // a grey disc: TM17's
constexpr int MostSigns = 3;                               // more types than this are counted
}

const std::vector<ItemFilter>& MenuFilters::Of(BagPocket pocket)
{
    static const std::vector<ItemFilter> none,
        items = {{"balls", "POKÉ BALLS", 4, {}, 208}, {"battle", "BATTLE", 57, {}, 160}, {"mega", "MEGA STONES", 682, {}, 224},
                 {"currency", "CURRENCY", 690, {}, 188, "Currency items", "Pieces an Unown shed. They change a Pokémon's affixes or raise its rarity."},
                 {"field", "FIELD", 79, {}, 144}, {"treasure", "TREASURE", 92, {}, 186}},
        medicine = {{"hp", "HP", 17}, {"status", "STATUS", 18}, {"revive", "REVIVE", 28}, {"pp", "PP", 38}, {"boost", "BOOST", 46}},
        tms = {{"physical", "PHYSICAL", 0, "physical", 0, "Physical moves", "They use the Attack stat, and the target's Defense."},
               {"special", "SPECIAL", 0, "special", 0, "Special moves", "They use the Sp. Atk stat, and the target's Sp. Def."},
               {"status", "STATUS", 0, "status", 0, "Status moves", "They do no damage. They raise or lower stats, cause status problems and more."},
               {TypesKey, "TYPE", TypesPicture, {}, 0, "Move types", "Choose one type or more. Only TMs of those types are shown."}},
        berries = {{"heal", "HEALING", 155}, {"status", "STATUS", 157}, {"stat", "STAT UP", 201}, {"resist", "RESIST", 184}, {"ev", "EV DOWN", 169}},
        free = {{"items", "ITEMS", 4}, {"medicine", "MEDICINE", 17}, {"tms", "TMS", 328}, {"berries", "BERRIES", 155}, {"key", "KEY ITEMS", 450}};
    switch (pocket)
    {
    case BagPocket::Items: return items;
    case BagPocket::Medicine: return medicine;
    case BagPocket::Tms: return tms;
    case BagPocket::Berries: return berries;
    case BagPocket::Free: return free;
    default: return none;
    }
}

QString MenuFilters::KindOf(BagPocket pocket, int item, BagPocket its, const QString& category)
{
    if (pocket == BagPocket::Tms) return category;
    if (pocket != BagPocket::Free) return item > 0 && item <= 0xFFFF ? QString(duo_item_kind(uint16_t(item))) : QString();
    const std::vector<ItemFilter>& pockets = Of(BagPocket::Free);   // (in the Bag's order)
    return size_t(its) < pockets.size() ? pockets[size_t(its)].key : QString();
}

void MenuFilters::offer(const std::vector<ItemFilter>& filters)
{
    offered = filters;
    auto offers = [&](const QString& key) { return std::any_of(offered.begin(), offered.end(), [&](const ItemFilter& f) { return f.key == key; }); };
    on.removeIf([&](const QString& key) { return !offers(key); });
    if (!offers(TypesKey)) { types.clear(); asks = false; }
    at = std::min(at, int(offered.size()) - 1);
}

bool MenuFilters::shows(const QString& kind, int type) const
{
    return (on.isEmpty() || on.contains(kind)) && (types.empty() || std::find(types.begin(), types.end(), type) != types.end());
}

void MenuFilters::clear()
{
    on.clear();
    types.clear();
    leave();
}

void MenuFilters::flip(int filter, bool byPad)
{
    const QString& key = offered[size_t(filter)].key;
    if (key == TypesKey) { asks = !asks; typeAt = asks && byPad ? 0 : -1; }
    else if (!on.removeOne(key)) on << key;
}

void MenuFilters::flipType(int type)
{
    const auto there = std::find(types.begin(), types.end(), type);
    if (there != types.end()) types.erase(there);
    else types.push_back(type);
}

void MenuFilters::stepTypes(const MenuPad& p)
{
    if (typeAt < 0) typeAt = 0;   // (a finger opened it: the first press only shows the cursor)
    else if (typeAt >= AllTypes) { if (p.dy) typeAt = p.dy > 0 ? Done : typeAt == Done ? AllTypes : UnderTheLast; }
    else if (p.dy > 0) typeAt = typeAt + TypeColumns < AllTypes ? typeAt + TypeColumns : AllTypes;
    else if (p.dy < 0) typeAt = typeAt >= TypeColumns ? typeAt - TypeColumns : typeAt;
    else if (p.dx > 0) typeAt = typeAt % TypeColumns < TypeColumns - 1 && typeAt + 1 < AllTypes ? typeAt + 1 : typeAt;
    else if (p.dx < 0 && typeAt % TypeColumns > 0) typeAt--;
}

bool MenuFilters::pad(const MenuPad& p)
{
    if (asks)
    {
        if (p.b || (p.a && typeAt == Done)) { asks = false; typeAt = -1; }
        else if (p.a && typeAt == AllTypes) types.clear();
        else if (p.a && typeAt >= 0) flipType(Types[typeAt]);
        else if (p.dx || p.dy) stepTypes(p);
        return true;
    }
    if (at < 0)
    {
        if (p.x && !offered.empty()) at = 0;
        return at >= 0;
    }
    if (p.b || p.l || p.r || p.start) return false;
    if (p.x || p.dy > 0) at = -1;
    else if (p.dx) at = std::clamp(at + p.dx, 0, int(offered.size()) - 1);
    else if (p.a) flip(at, true);
    return true;
}

bool MenuFilters::tap(const FilterNames& names, const QString& name, bool beside)
{
    if (asks)
    {
        const QString type = names.ask + "type.";
        if (beside || name == names.ask + "done") { asks = false; typeAt = -1; return true; }
        if (name == names.ask + "all") types.clear();
        else if (name.startsWith(type)) flipType(name.mid(type.size()).toInt());
    }
    for (int i = 0; i < int(offered.size()); i++)
        if (name == names.row + offered[size_t(i)].key) { flip(i, false); return true; }
    return asks;   // (while the types are asked for nothing else is felt)
}

QImage MenuFilters::IconOf(const ItemFilter& f) { return f.category.isEmpty() ? GameData::ItemIcon(f.item) : GameData::CategoryIcon(f.category); }

FilterView MenuFilters::view(const FilterNames& names, bool phone) const
{
    FilterView v;
    v.phone = phone;
    v.at = at;
    for (const ItemFilter& f : offered)
    {
        FilterToggle t;
        t.target = names.row + f.key;
        t.words = f.words;
        t.wide = f.wide;
        t.opens = f.key == TypesKey;
        t.category = !f.category.isEmpty();
        t.on = t.opens ? !types.empty() : on.contains(f.key);
        if (!t.opens) t.icon = IconOf(f);
        else if (types.size() > MostSigns) t.words = QString("%1 TYPES").arg(types.size());
        else if (!types.empty()) { t.types = types; t.words.clear(); }
        v.row.push_back(t);
    }
    if (!asks) return v;
    v.typeAt = typeAt < AllTypes ? typeAt : -1;
    for (int type : Types)
    {
        FilterToggle t;
        t.target = names.ask + QString("type.%1").arg(type);
        const QString name = GameData::TypeName(type);
        t.words = name.isEmpty() && type == Fairy ? "FAIRY" : name.toUpper();   // (the game's own names are of its 17 types)
        t.on = std::find(types.begin(), types.end(), type) != types.end();
        t.types = {type};
        v.types.push_back(t);
    }
    return v;
}

BagAsk MenuFilters::ask(const FilterNames& names) const
{
    BagAsk a;
    if (!asks) return a;
    a.kind = BagAsk::Kind::Choices;
    a.name = names.ask.chopped(1);
    a.words = "Which types do\nyou want to see?";
    a.answers = {{names.ask + "all", "ALL TYPES"}, {names.ask + "done", "DONE", true}};
    a.picked = typeAt >= AllTypes ? typeAt - AllTypes : -1;
    return a;
}

std::vector<UiPrompt> MenuFilters::prompts() const
{
    using namespace UiButton;
    if (asks) return {{{A}, typeAt >= AllTypes ? "CHOOSE" : "ON / OFF"}, {{B}, "DONE"}};
    if (at < 0) return {};
    return {{{A}, offered[size_t(at)].key == TypesKey ? "CHOOSE TYPES" : "ON / OFF"}, {{X}, "BACK TO THE LIST"}};
}

const ItemFilter* MenuFilters::told() const { return at >= 0 && !offered[size_t(at)].title.isEmpty() ? &offered[size_t(at)] : nullptr; }

QJsonObject MenuFilters::state(const FilterNames& names, const std::function<QRectF(const QString&)>& placeOf) const
{
    auto rect = [&](const QString& name) { const QRectF r = placeOf(name); return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; };
    QJsonArray row, all;
    for (const ItemFilter& f : offered)
        row.append(QJsonObject{{"key", f.key}, {"on", f.key == TypesKey ? !types.empty() : on.contains(f.key)}, {"rect", rect(names.row + f.key)}});
    if (asks)
        for (int type : Types)
            all.append(QJsonObject{{"type", type}, {"on", std::find(types.begin(), types.end(), type) != types.end()}, {"rect", rect(names.ask + QString("type.%1").arg(type))}});
    return QJsonObject{{"row", row}, {"at", at}, {"asks", asks}, {"types", all}, {"type_at", typeAt}, {"all", rect(names.ask + "all")}, {"done", rect(names.ask + "done")}};
}
