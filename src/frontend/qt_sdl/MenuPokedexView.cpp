/*
    Duotone: what the Pokedex says in the new look (GPL-3.0, same as melonDS; the page: MenuPokedexPage.h). Its data and
    state are both looks' (MenuPokedex.cpp), the paint is MenuPokedexLook.h's.
*/
#include "MenuPokedexPage.h"
#include "AppScreen.h"

#include <algorithm>

#include <QJsonArray>

#include "SpriteCredits.h"
#include "UiDots.h"
#include "UiKeySheet.h"

namespace PokedexScreen
{
namespace
{
QString Numbered(int n) { return QString("%1").arg(n, 3, 10, QChar('0')); }
// "Charizard Mega X", as our forms' names have it, in the words of the games
QString MegaName(const QString& species, const QString& form)
{
    const QString mega = species + " Mega";
    return form.startsWith(mega) ? "Mega " + species + form.mid(mega.size()) : form;
}
// Whoever made one side of a sprite, each once
QString MadeBy(const SpriteCredits::Side* s)
{
    if (!s) return "Black 2";
    QStringList all;
    for (const QString& name : (s->artists + ";" + s->animators).split(';', Qt::SkipEmptyParts))
        if (const QString n = name.trimmed(); !n.isEmpty() && !all.contains(n)) all << n;
    return SpriteCredits::Names(all.join("; "));
}
}

// ---- FORMS and MEGA ----------------------------------------------------------------------------------
std::vector<MenuPokedex::Shown> MenuPokedex::rowsOfMegas() const
{
    std::vector<Shown> out;
    const bool female = !Db().canBe(entrySpecies, false);
    for (const DexDb::Mega& m : DexDb::megas(entrySpecies))
    {
        // (a game that doesn't keep a species' forms apart can't say that it was seen)
        const auto seenAs = [&](int shiny) { return look.species == entrySpecies && look.perForm && m.form < 32 && (look.forms[shiny] >> m.form & 1); };
        if (seenAs(0)) out.push_back({m.form, female, false, true});
        if (seenAs(1)) out.push_back({m.form, female, true, true});
        if (!seenAs(0) && !seenAs(1)) out.push_back({m.form, female, false, false});
    }
    return out;
}

std::vector<MenuPokedex::Shown> MenuPokedex::rowsOfForms() const
{
    if (newLook && tab == TabMega) return rowsOfMegas();
    std::vector<Shown> out;
    for (const LookKey& k : looksSeen()) out.push_back({k.form, k.female, k.shiny, true});
    return out;
}

int MenuPokedex::formRow() const
{
    const LookKey k = lookShown();
    const std::vector<Shown> all = rowsOfForms();
    for (int i = 0; i < int(all.size()); i++)
        if (all[i].known && all[i].form == k.form && all[i].female == k.female && all[i].shiny == k.shiny) return i;
    return -1;
}

void MenuPokedex::pickForm(int row)
{
    const std::vector<Shown> all = rowsOfForms();
    if (row < 0 || row >= int(all.size()) || !all[row].known) return;
    (newLook && tab == TabMega ? megaNow : lookNow) = {all[row].form, all[row].female, all[row].shiny};
}

void MenuPokedex::stepForm(int by)
{
    const std::vector<Shown> all = rowsOfForms();
    const int n = int(all.size()), from = formRow();
    if (from < 0) return;
    for (int k = 1; k < n; k++)
        if (const int i = ((from + by * k) % n + n) % n; all[i].known) { pickForm(i); return; }
}

bool MenuPokedex::walksForms() const
{
    if (tab != TabForms && tab != TabMega) return false;
    const std::vector<Shown> all = rowsOfForms();
    return std::count_if(all.begin(), all.end(), [](const Shown& w) { return w.known; }) > 1;
}

QString MenuPokedex::formWords(const Shown& w) const
{
    const DexDb& db = Db();
    if (!w.known) return {};
    if (tab == TabMega) return MegaName(db.name(entrySpecies), db.formName(entrySpecies, w.form));
    const int g = db.gender(entrySpecies);
    if (look.formCount - int(DexDb::megas(entrySpecies).size()) <= 1) return g == 255 ? db.name(entrySpecies) : w.female ? QString("Female") : QString("Male");
    const bool both = db.canBe(entrySpecies, false) && db.canBe(entrySpecies, true) && !(look.perForm && w.form > 0);
    return db.formName(entrySpecies, w.form) + (!both ? "" : w.female ? " ♀" : " ♂");
}

bool MenuPokedex::canTake(const char* what) const
{
    const QString key(what);
    if (key == "flip") return back.ok;
    if (key == "male" && Db().gender(entrySpecies) == 255) return false;
    const bool shiny = key == "shiny" ? !lookNow.shiny : lookNow.shiny, female = key == "shiny" ? lookNow.female : key == "female";
    const std::vector<LookKey> all = looksSeen();
    return std::any_of(all.begin(), all.end(), [&](const LookKey& k) { return k.form == lookNow.form && k.female == female && k.shiny == shiny; });
}

// ---- what every page has -------------------------------------------------------------------------------
PokedexSprite MenuPokedex::pictureNow(int species, const LookKey& k, bool known)
{
    spriteFor(known ? species : 0, k.form, k.female, k.shiny);
    if (!known) return {};
    const PokeSprite::Anim& a = showBack && back.ok ? back : front;
    const QImage img = a.ok && !a.frames.empty() ? a.frames[std::clamp(a.frameAt(spriteStep()), 0, int(a.frames.size()) - 1)] : GameData::MonIcon(species);
    return {img, img.rect()};
}

QString MenuPokedex::artistsOf(const LookKey& k) const
{
    const SpriteCredits::Side *f = SpriteCredits::Find(entrySpecies, k.form, false), *b = SpriteCredits::Find(entrySpecies, k.form, true);
    if (!f && !b) return "Sprite: Black 2’s own.";
    const QString one = MadeBy(f), other = MadeBy(b);
    return one == other ? QString("Sprite: front and back by %1.").arg(one) : QString("Sprite: front by %1, back by %2.").arg(one, other);
}

std::vector<int> MenuPokedex::typesOf(int species) const
{
    const DexDb& db = Db();
    std::vector<int> out{db.type(species, 0)};
    if (db.type(species, 1) != out[0]) out.push_back(db.type(species, 1));
    return out;
}

std::vector<UiPrompt> MenuPokedex::prompts() const
{
    using namespace UiButton;
    if (view == List && searchOpen)
    {
        const bool name = choosing && naming();
        return {name ? UiPrompt{{A}, "LETTER"} : choosing ? UiPrompt{{A}, "PICK"} : UiPrompt{{Up, Down}, "ROWS"}, name ? UiPrompt{{X}, "DELETE"} : choosing ? UiPrompt{{X}, "RESET"} : UiPrompt{{A}, "PICK"},
                {{Start}, "SEARCH"}, {{B}, choosing ? "DONE" : "BACK"}};
    }
    if (view == List) return {{{Y}, "CRY"}, {{X}, "SEARCH"}, {{L, R}, mode == Unova ? "NATIONAL" : "UNOVA"}, {{B}, "BACK"}};
    std::vector<UiPrompt> tips = {{{Left, Right}, "PAGES"}, {{Up, Down}, walksForms() ? "LOOKS" : "NEXT"}};
    if (tab == TabForms || tab == TabMega) tips.push_back({{X}, "TURN"});
    else tips.push_back({{A}, tab == TabInfo ? "LOOK" : tab == TabArea ? "SEASON" : "PLAY"});
    if (tab == TabArea && places.maxTop() > 0) tips.push_back({{L, R}, "PLACES"});
    if (tab != TabCry) tips.push_back({{Y}, "CRY"});
    tips.push_back({{B}, "BACK"});
    return tips;
}

// ---- the list --------------------------------------------------------------------------------------------
PokedexListView MenuPokedex::listNow()
{
    DexDb& db = Db();
    PokedexListView v;
    v.title = mode == Unova ? "UNOVA POKÉDEX" : "NATIONAL POKÉDEX";
    v.other = mode == Unova ? "NATIONAL" : "UNOVA";
    v.said = !message.isEmpty() ? message : order || filtered() ? QString("Search: %1 found").arg(rows.size()) : QString();
    v.seen = seenCount;
    v.caught = caughtCount;
    v.first = sc.top();
    v.all = int(rows.size());
    v.pushed = sc.offsetPx() / std::max<qreal>(1, sc.rowPx());
    for (int i = v.first; i < v.all && i < v.first + sc.drawCount(); i++)
    {
        const Row& r = rows[i];
        PokedexListView::Row row;
        row.target = QString("mon:%1").arg(i);
        row.number = Numbered(r.number);
        row.picked = i == cursor;
        if (r.seen) { row.name = db.name(r.species); row.picture = GameData::MonIcon(r.species); row.types = typesOf(r.species); row.caught = r.caught; }
        v.rows.push_back(row);
    }
    if (rows.empty()) v.empty = stripText();
    const int sp = selectedSpecies();
    v.known = sp > 0 && bit(seen, sp);
    v.sprite = pictureNow(sp, {0, v.known && !db.canBe(sp, false), false}, v.known);
    const bool all = v.known && bit(caught, sp);   // (what it is, once it is caught)
    v.category = all ? DexDb::line(db.categories, sp) : QString("?????");
    v.height = all ? DexDb::line(db.heights, sp).trimmed() : QString("???");
    v.weight = all ? DexDb::line(db.weights, sp).trimmed() : QString("???");
    return v;
}

// ---- an entry ----------------------------------------------------------------------------------------------
PokedexEntryView MenuPokedex::entryNow()
{
    static constexpr PokedexPage Pages[] = {PokedexPage::Info, PokedexPage::Area, PokedexPage::Forms, PokedexPage::Cry, PokedexPage::Mega};
    PokedexEntryView e;
    e.page = Pages[tab];
    e.mega = hasMega();
    e.said = message;
    e.name = Db().name(entrySpecies);
    e.icon = GameData::MonIcon(entrySpecies);
    e.sprite = pictureNow(entrySpecies, lookShown(), tab != TabMega || formRow() >= 0);
    return e;
}

PokedexInfoView MenuPokedex::infoNow() const
{
    DexDb& db = Db();
    const int sp = entrySpecies, idx = db.index(sp, lookNow.form), g = db.gender(sp);
    PokedexInfoView v;
    v.caught = bit(caught, sp);
    v.number = Numbered(numberOf(sp));
    v.types = typesOf(sp);
    v.category = v.caught ? DexDb::line(db.categories, sp) : QString("?????");
    v.height = v.caught ? DexDb::line(db.heights, idx).trimmed() : QString("???");
    v.weight = v.caught ? DexDb::line(db.weights, idx).trimmed() : QString("???");
    v.words = v.caught ? entryText(sp) : QString("Catch it to fill in this entry.");
    v.artists = artistsOf(lookNow);
    if (v.caught) v.footprint = db.footprint(sp);
    if (look.species == sp)
    {
        QStringList as;
        if (g == 255) as << "Yes";
        if (g != 255 && (look.sex[0] || look.sex[1])) as << "♂";
        if (g != 255 && (look.sex[2] || look.sex[3])) as << "♀";
        if (look.forms[1] || look.sex[1] || look.sex[3]) as << "★";
        v.seen = as.join("  ");
    }
    v.looks = {{"male", g == 255 ? "–" : "♂", canTake("male"), !lookNow.female && g != 255}, {"female", "♀", canTake("female"), lookNow.female},
               {"shiny", "★", canTake("shiny"), lookNow.shiny}, {"flip", showBack ? "FRONT" : "BACK", canTake("flip"), showBack && back.ok}};
    for (PokedexInfoView::Look& w : v.looks) w.there |= w.on;
    return v;
}

PokedexAreaView MenuPokedex::areaNow(const PokedexLook::Places& at, const std::vector<Area>& found, bool more)
{
    DexDb& db = Db();
    PokedexAreaView v;
    v.season = season;
    v.more = more;
    v.all = int(found.size());
    v.first = places.top();
    v.pushed = places.offsetPx() / std::max<qreal>(1, places.rowPx());
    for (int i = v.first; i < v.all && i < v.first + places.drawCount(); i++)
    {
        const Area& a = found[i];
        v.places.push_back({a.place, a.method, a.lo == a.hi ? QString("Lv. %1").arg(a.lo) : QString("Lv. %1-%2").arg(a.lo).arg(a.hi), QString("%1%").arg(a.chance)});
    }
    if (!db.map.ok()) return v;
    const std::vector<UnovaMap::Mark> marks = areaMarks(found);
    std::vector<int> lit;
    for (int i = 0; i < int(marks.size()); i++)
    {
        if (marks[i].hidden) continue;
        const UnovaMap::Place& w = db.map.places()[i];
        const bool arrived = w.arriveFlag > 0 && w.arriveFlag / 8 < int(reachFlags.size()) && (reachFlags[w.arriveFlag / 8] >> (w.arriveFlag & 7) & 1);
        v.map.marks.push_back({QPoint(w.x, w.y), w.kind, w.ours, w.fly && arrived, false});
        if (marks[i].seen) lit.push_back(i);
        if (i == hereAt) { v.map.youThere = true; v.map.you = QPoint(w.x, w.y); }
    }
    if (lit != litPlaces) { litPlaces = lit; litMap = lit.empty() ? QImage() : PokedexLook::LitPlaces(db.map, lit); }
    v.map.map = db.map.gameMap(marks);
    v.map.red = true;
    v.map.line = litMap;
    // (a phone's page has room for a part of the map: the one round the first of them)
    const QSize seen(UnovaMap::W, at.map().height());
    const int focus = !lit.empty() ? lit[0] : hereAt;
    if (focus >= 0) v.map.shown = QRect(UnovaMap::closeUpAt(seen, QPoint(db.map.places()[focus].x, db.map.places()[focus].y), db.map.reachedArea(marks)), seen);
    else v.map.shown = QRect(QPoint(), seen);
    return v;
}

PokedexCryView MenuPokedex::cryNow() const
{
    constexpr int Own = 649;   // (Black 2 has the cries of its own species)
    PokedexCryView v;
    v.can = entrySpecies <= Own;
    v.loud.assign(cryLoud.begin(), cryLoud.begin() + heard());
    return v;
}

PokedexFormsView MenuPokedex::formsNow() const
{
    PokedexFormsView v;
    const std::vector<Shown> all = rowsOfForms();
    const int at = formRow();
    v.all = int(all.size());
    v.first = forms.top();
    v.pushed = forms.offsetPx() / std::max<qreal>(1, forms.rowPx());
    for (int i = v.first; i < v.all && i < v.first + forms.drawCount(); i++)
        v.rows.push_back({all[i].known ? QString("look:%1").arg(i) : QString(), formWords(all[i]), all[i].shiny, i == at});
    std::set<int> seenOnes, shinyOnes;
    for (const Shown& w : all)
    {
        if (!w.known) continue;
        seenOnes.insert(w.form);
        if (w.shiny) shinyOnes.insert(w.form);
    }
    v.seen = int(seenOnes.size());
    v.shinySeen = int(shinyOnes.size());
    if (at < 0) return v;
    v.look = formWords(all[at]);
    v.shiny = all[at].shiny;
    v.artists = artistsOf(lookShown());
    if (tab != TabMega) return v;
    const DexDb::FormFacts& facts = Db().factsOf(entrySpecies, all[at].form);
    v.types = facts.types;
    v.ability = GameData::AbilityName(facts.ability);
    for (const DexDb::Mega& m : DexDb::megas(entrySpecies)) if (m.form == all[at].form) v.stone = GameData::ItemName(m.stone);
    return v;
}

// ---- the search ----------------------------------------------------------------------------------------------
PokedexSearchView MenuPokedex::searchNow(int results) const
{
    static constexpr const char* Asks[] = {"Please enter the order.", "Please enter the name or a part of it.", "Please enter up to two types.", "Please enter the color.", "Please enter the form."};
    PokedexSearchView v;
    v.title = mode == Unova ? "Unova Pokédex: Search Mode" : "National Pokédex: Search Mode";
    v.asks = Asks[searchRow];
    v.found = int(std::count_if(rows.begin(), rows.end(), [](const Row& r) { return r.seen; }));
    v.row = searchRow;
    if (choosing) v.focus = searchFocus;
    v.order = order;
    v.name = typed;
    v.types = searchTypes;
    v.color = color;
    v.shape = shape;
    v.keys = !TouchControls::PhoneLayout();
    v.typing = naming() && (v.keys ? choosing : host->shell() && host->shell()->keySheet().isOpen());
    if (!typed.isEmpty())
        for (int i = 0; i < int(rows.size()) && i < results; i++) v.first.push_back({QString("result:%1").arg(i), Db().name(rows[i].species), GameData::MonIcon(rows[i].species)});
    return v;
}

// ---- the paint -------------------------------------------------------------------------------------------------
void MenuPokedex::rollLane(const UiPage& page, const Lane& l)
{
    l.scroll.layout(l.step * UiDots::Dot * page.unit(), l.inView, l.all);
    l.scroll.step();
}

void MenuPokedex::endLane(UiPage& page, const Lane& l, qint64 now, Hits& hits, bool keep)
{
    const auto at = [](const QRect& r) { return UiDots::At(r.x(), r.y(), r.width(), r.height()); };
    const QRect view = at(l.view);
    l.sign.paint(page, view, {qreal(l.all), qreal(l.inView), l.scroll.at()}, now, keep);
    hits.list = page.toWindow(view);
    hits.rowStep = l.step * UiDots::Dot * page.unit();
    if (l.all > l.inView) hits.bar = page.toWindow(page.onPhone() ? view.adjusted(view.width() - UiScroll::Wide, 0, 0, 0) : at(l.bar));
}

void MenuPokedex::paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    Hits hits;
    {
        UiPage page(p, c.room(UiPage::Low), *newLook, h.theme().rosa, targets, keep);
        const qint64 now = h.shell() ? h.shell()->clock().nowMs() : 0;
        const UiPrompts tips([&](int a) { return h.controlHint(a); }, prompts());
        if (view == Entry) paintEntryLook(p, page, tips, now, hits, keep);
        else if (searchOpen) PokedexLook::PaintSearch(page, searchNow(PokedexLook::Search(page.high(), page.onPhone()).results), tips);
        else
        {
            const PokedexLook::List at(page.high(), page.onPhone());
            const Lane lane{sc, moreRows, at.view(), QRect(446, at.top, 14, at.view().height()), at.step, at.rows, int(rows.size())};
            rollLane(page, lane);
            PokedexLook::PaintList(p, page, listNow(), tips, UiPrompts([&](int a) { return h.controlHint(a); }, {{{UiButton::A}, "INFO"}}));
            endLane(page, lane, now, hits, keep);
            if (keep) lastRows = at.rows;
        }
    }
    if (cardShown)
    {
        const bool entry = view == Entry;
        const LookKey k = entry ? lookShown() : LookKey();
        SpriteCredits::PaintCard(p, targets.rect("picture"), targets.rect("window"), SpriteCredits::CardFor(entry ? entrySpecies : selectedSpecies(), k.form, showBack, k.shiny, false), c.k, h.theme().rosa);
    }
    if (keep) keepHits(hits);
}

void MenuPokedex::paintEntryLook(QPainter& p, UiPage& page, const UiPrompts& tips, qint64 now, Hits& hits, bool keep)
{
    const PokedexEntryView e = entryNow();
    if (tab == TabInfo) PokedexLook::PaintInfo(page, e, infoNow(), tips);
    else if (tab == TabCry) PokedexLook::PaintCry(page, e, cryNow(), tips);
    else if (tab == TabArea)
    {
        bool more = false;
        const std::vector<Area> found = shownAreas(entrySpecies, season, more);
        const PokedexLook::Places at(page.high(), page.onPhone(), more);
        const Lane lane{places, morePlaces, at.view(), QRect(452, at.top, 8, at.view().height()), at.step, at.rows, int(found.size())};
        rollLane(page, lane);
        const PokedexAreaView v = areaNow(at, found, more);
        if (Db().map.ok() && keep)
        {
            const QRect map = at.map();
            Db().map.placed(page.toWindow(UiDots::At(map.x(), map.y(), map.width(), map.height())), v.map.shown);
        }
        PokedexLook::PaintArea(p, page, *newLook, e, v, tips);
        endLane(page, lane, now, hits, keep);
    }
    else
    {
        const int all = int(rowsOfForms().size()), row = formRow();
        const PokedexLook::Looks at(page.high(), page.onPhone(), tab == TabMega, all);
        const Lane lane{forms, moreForms, at.view(), QRect(440, at.top, 8, at.view().height()), PokedexLook::Looks::Step, at.rows, all};
        if (row != formsShown) { formsShown = row; if (row >= 0) forms.show(row); }
        rollLane(page, lane);
        PokedexLook::PaintForms(p, page, e, formsNow(), tips);
        endLane(page, lane, now, hits, keep);
    }
}

// What can be tapped, for the D-pad's way through the search and for state()
void MenuPokedex::keepHits(Hits& hits)
{
    const auto add = [&](const QString& name) { if (const QRectF r = targets.rect(name); !r.isEmpty()) hits.keys.emplace_back(name, r); };
    for (const char* name : {"back", "up", "down", "mode", "mode.other", "search", "page:-1", "page:1", "picture", "male", "female", "shiny", "flip", "next", "cry", "field", "reset", "show"}) add(name);
    for (char c = 'A'; c <= 'Z'; c++) add(QString("key:%1").arg(QChar(c)));
    add("erase");
    constexpr std::pair<const char*, int> Numbers[] = {{"tab:", 5}, {"season:", 4}, {"row:", PokedexSearchView::Rows}, {"order:", 6}, {"type:", TypeCount}, {"color:", 10}, {"shape:", ShapeCount}, {"result:", 6}};
    for (const auto& [name, n] : Numbers) for (int i = 0; i < n; i++) add(name + QString::number(i));
    if (view == Entry) for (int i = forms.top(); i < forms.top() + forms.drawCount(); i++) add(QString("look:%1").arg(i));
    else
        for (int i = sc.top(); i < sc.top() + sc.drawCount(); i++)
            if (const QRectF r = targets.rect(QString("mon:%1").arg(i)); !r.isEmpty()) hits.rows.emplace_back(i, r);
    hits.panel = targets.rect("window");
    hits.close = targets.rect("close");
    hits.sprite = targets.rect("picture");
    if (view == List && searchOpen) hits.searchBox = hits.panel;
    lastHits = hits;
}

void MenuPokedex::stateOfLook(QJsonObject& o) const
{
    QJsonObject search = o["search"].toObject();
    search["name"] = typed;
    search["color"] = color;
    search["row"] = int(searchRow);
    search["choosing"] = choosing;
    o["search"] = search;
    const bool list = view == List;
    o["more"] = (list ? moreRows : tab == TabArea ? morePlaces : moreForms).state();
    o["scroller"] = (list ? sc : tab == TabArea ? places : forms).json();
    if (list) return;
    QJsonArray all;
    for (const Shown& w : rowsOfForms()) all.append(QJsonObject{{"name", formWords(w)}, {"form", w.form}, {"shiny", w.shiny}, {"known", w.known}});
    o["forms"] = all;
    o["form_row"] = formRow();
    o["has_mega"] = hasMega();
    o["heard"] = QJsonObject{{"now", heard()}, {"all", crySpecies == entrySpecies ? int(cryLoud.size()) : 0}};
}
}  // namespace PokedexScreen
