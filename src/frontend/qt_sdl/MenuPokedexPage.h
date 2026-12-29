/*
    Duotone: the Pokedex, its page's class (GPL-3.0, same as melonDS). One class with its data, input and state in
    MenuPokedex.cpp (what the page is and does: its head) and two looks: today's in MenuPokedexPaint.cpp; the new one's
    words and paint in MenuPokedexView.cpp, its buttons and its typing in MenuPokedexKeys.cpp, what it is drawn with in
    MenuPokedexLook.h. paint() is the one way into a look, tap() the one way out of both. This header is these files'
    alone.
*/
#pragma once

#include "MenuScreens.h"

#include <array>
#include <set>
#include <string>
#include <vector>

#include <QElapsedTimer>
#include <QPainterPath>

#include "MenuPokedexData.h"
#include "MenuPokedexLook.h"
#include "MenuScroll.h"
#include "TouchControls.h"
#include "UiPrompts.h"
#include "UiScroll.h"

class RouteDex;

// the Pokedex page's own names (only its files include this header)
namespace PokedexScreen
{
using namespace MenuStyle;

inline const char* ShapeNames[ShapeCount] = {"Head", "Head + legs", "Fins", "Insect body", "Four legs", "Four wings", "Many bodies",
                                      "Tentacles", "Head + base", "Two legs + tail", "Human shape", "Two wings", "Serpent", "Head + arms"};
inline const char* OrderNames[6] = {"No.", "A-Z", "Heavy", "Light", "Tall", "Short"};
inline const char* OrderKeys[6] = {"number", "name", "heavy", "light", "tall", "short"};
inline const char* SeasonNames[4] = {"Spring", "Summer", "Autumn", "Winter"};
inline const char* TabNames[4] = {"Info", "Area", "Forms", "Cry"};
inline const char* TabKeys[5] = {"info", "area", "forms", "cry", "mega"};   // MEGA: the new look's alone

class MenuPokedex : public Menu
{
public:
    // ---- reading (emulator thread) -------------------------------------------------------------
    bool read(const MenuReader& r) override;
    bool counts(NDS* nds, RouteDex& dex, int& seenNow, int& caughtNow) const;
    void opened() override;

    // ---- the buttons (emulator thread) ---------------------------------------------------------
    void pad(MenuHost& h, const MenuPad& p) override;

    // ---- drawing (GUI thread) ------------------------------------------------------------------
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override;

    // ---- touch (GUI thread) --------------------------------------------------------------------
    void press(MenuHost& h, QPointF at) override;
    void drag(MenuHost& h, QPointF, QPointF to) override;
    void wheel(MenuHost& h, int steps) override;
    bool scrollStick(MenuHost& h, float y) override;
    bool animating() override { return scroller().moving(); }
    void lift(MenuHost& h, QPointF from, QPointF to) override;
    void lost(MenuHost& h) override;
    bool typing() const override { return newLook && naming() && choosing && !TouchControls::PhoneLayout(); }   // (a phone types on the keys that slide up)
    bool key(MenuHost& h, int qtKey, const QString& text) override;
    void refused(int why) override;

    // ---- control port --------------------------------------------------------------------------
    QJsonObject state() const override;
    QString act(MenuHost& h, const QJsonObject& a) override;

private:
    enum View { List, Entry };
    enum Mode { Unova, National };
    enum { TabInfo = 0, TabArea, TabForms, TabCry, TabMega };
    struct Row { int species = 0, number = 0; bool seen = false, caught = false; };
    struct Look
    {
        int species = 0, formCount = 1;
        u32 forms[2] = {0, 0}, serial = 0;
        bool sex[4] = {false, false, false, false}, perForm = false;
    };
    struct LookKey { int form = 0; bool female = false, shiny = false; };
    struct Area { QString place, method; int lo = 0, hi = 0, chance = 0; };

    // ---- the fog of war (RouteDex::reached: the route Pokedex's and the Town Map's own rule) ----
    void readReached(const MenuReader& r);
    bool placeReached(const QString& place) const { return reachedNames.count(place) > 0; }
    std::vector<Area> shownAreas(int species, int inSeason, bool& more) const;
    struct Hits
    {
        QRectF panel, close, list, bar, sprite, searchBox;
        std::vector<std::pair<int, QRectF>> rows;
        std::vector<std::pair<QString, QRectF>> keys;   // every button / chip by its key
        qreal rowStep = 1;
    };
    // The page on the 1024 x 576 canvas (a phone: 1280 x 576): everything from the panel's corner
    struct Layout
    {
        const Canvas* c;
        qreal ox, oy, pw;   // the panel's corner in window pixels, its width in canvas units
        bool phone;
        QRectF panel, close, strip, hint;
        qreal left = 0, x0 = 0, tabH = 0, tabsRight = 0;   // the left column's width, where the right part starts
        int rows = 0;
        qreal E = 0, bodyH = 400;   // units of height past the 576 design; the body's height (400 + E)
        QRectF at(qreal x, qreal y, qreal w, qreal h) const { return QRectF(ox + c->u(x), oy + c->u(y), c->u(w), c->u(h)); }
    };
    Layout layout(const Canvas& c) const;

    // ---- data ------------------------------------------------------------------------------------
    static bool bit(const std::array<u8, 256>& a, int species) { return species >= 1 && species <= 2048 && (a[(species - 1) >> 3] >> ((species - 1) & 7)) & 1; }
    static int countBits(const std::array<u8, 256>& a);
    int numberOf(int species) const { return mode == Unova ? Db().regionalNo(species) : species; }
    bool matches(int sp) const;
    bool filtered() const { return !searchTypes.empty() || letter >= 0 || shape >= 0 || color >= 0 || !typed.isEmpty(); }
    void rebuild();
    void setMode(Mode m) { if (m != mode) { mode = m; dirty = true; rebuild(); } }
    void resetSearch() { order = 0; searchTypes.clear(); letter = shape = color = -1; typed.clear(); dirty = true; }
    int selectedSpecies() const { return cursor >= 0 && cursor < int(rows.size()) ? rows[cursor].species : 0; }
    void follow();
    void moveBy(int by);                       // the list's cursor
    void redraw() { if (host) host->redraw(); }
    long long spriteStep() const { return clock.isValid() ? clock.elapsed() * 60 / 1000 : 0; }

    // ---- what the player does ----------------------------------------------------------------------
    void goBack(MenuHost& h);
    void cry(MenuHost& h, int species);
    bool openEntry(MenuHost& h, int species);
    bool stepEntry(MenuHost& h, int by);
    std::vector<LookKey> looksSeen() const;
    void defaultLook();
    void nextLook(int by);
    QString lookName(const LookKey& k) const;
    QString entryText(int species) const;
    std::vector<Area> areasFor(int species, int inSeason) const;
    QString stripText() const;
    QString tappedToday(QPointF from, QPointF to) const;
    QString tappedInLook(QPointF from, QPointF to);
    void tap(MenuHost& h, const QString& key);
    void padEntry(MenuHost& h, const MenuPad& p);
    void padSearch(MenuHost& h, const MenuPad& p);
    // From the one called `from`, the nearest one a step that way; the first one when it isn't there
    static QString stepped(const std::vector<std::pair<QString, QRectF>>& all, const QString& from, int dx, int dy);
    MenuScroll& scroller() { return view == List || !newLook ? sc : tab == TabArea ? places : forms; }   // the list in view
    const UiScroll& sign() const { return view == List || !newLook ? moreRows : tab == TabArea ? morePlaces : moreForms; }   // ... and its sign, on a phone

    // ---- the new look: what it says (MenuPokedexView.cpp) ----------------------------------------------
    struct Shown { int form = 0; bool female = false, shiny = false, known = true; };   // a row of FORMS or MEGA
    std::vector<Shown> rowsOfMegas() const;    // every one, seen or not
    std::vector<Shown> rowsOfForms() const;    // the page's: MEGA's are those, FORMS' what was seen
    int formRow() const;                       // the picked one, -1: none
    void pickForm(int row);
    void stepForm(int by);                     // to the next one seen, round and round
    bool walksForms() const;                   // up and down go through them: there is more than one
    void stateOfLook(QJsonObject& o) const;
    bool hasMega() const { return newLook && !DexDb::megas(entrySpecies).empty(); }
    LookKey lookShown() const { return newLook && tab == TabMega ? megaNow : lookNow; }
    bool canTake(const char* look) const;      // INFO's four: it was seen like that
    QString formWords(const Shown& w) const;
    PokedexSprite pictureNow(int species, const LookKey& k, bool known);
    QString artistsOf(const LookKey& k) const;
    PokedexListView listNow();
    PokedexEntryView entryNow();
    PokedexInfoView infoNow() const;
    PokedexAreaView areaNow(const PokedexLook::Places& at, const std::vector<Area>& found, bool more);
    std::vector<int> typesOf(int species) const;
    PokedexCryView cryNow() const;
    PokedexFormsView formsNow() const;
    PokedexSearchView searchNow(int results) const;
    std::vector<UiPrompt> prompts() const;
    void paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep);
    // A list of the page's: where it stands and how long it is, in the game's pixels and in rows. bar: a computer's scroll bar
    struct Lane { MenuScroll& scroll; UiScroll& sign; QRect view, bar; int step, inView, all; };
    void rollLane(const UiPage& page, const Lane& l);                                      // before what it shows is asked for
    void endLane(UiPage& page, const Lane& l, qint64 now, Hits& hits, bool keep);          // after it is painted
    void paintEntryLook(QPainter& p, UiPage& page, const UiPrompts& tips, qint64 now, Hits& hits, bool keep);
    void keepHits(Hits& hits);

    // ---- the new look: its buttons and its typing (MenuPokedexKeys.cpp) ---------------------------------
    void padEntryLook(MenuHost& h, const MenuPad& p);
    void padSearchLook(MenuHost& h, const MenuPad& p);
    std::vector<std::pair<QString, QRectF>> choices() const;   // what the picked row of the search can be set to, where it stands
    bool naming() const { return view == List && searchOpen && searchRow == PokedexSearchView::Name; }
    void type(const QString& after);
    void openKeys(MenuHost& h);

    // ---- drawing helpers ---------------------------------------------------------------------------
    static QPainterPath rounded(const QRectF& r, qreal rad);
    void card(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, qreal rad = 14);
    void button(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, bool primary, bool selected,
                bool flat = false, qreal font = 15, bool enabled = true);
    void chip(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, bool chosen, bool focused,
              qreal font = 14, bool enabled = true, const QColor& fill = QColor());
    void status(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, bool isCaught);
    qreal types(QPainter& p, const Canvas& c, const QRectF& row, int species);
    void spriteFor(int species, int form, bool female, bool shiny);
    void paintSprite(QPainter& p, const Canvas& c, const QRectF& area, int species, bool seenIt);
    void tabs(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits, const std::vector<std::pair<QString, QString>>& items,
              const QString& chosen, const std::vector<qreal>& widths);

    // ---- the list ----------------------------------------------------------------------------------
    void paintList(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits);

    // ---- the search panel ----------------------------------------------------------------------------
    void paintSearch(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits);

    // ---- an entry ------------------------------------------------------------------------------------
    void paintEntry(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits);
    void paintInfo(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits, bool isCaught);
    std::vector<UnovaMap::Mark> areaMarks(const std::vector<Area>& areas) const;
    bool paintAreaMap(QPainter& p, const Canvas& c, const Theme& t, const QRectF& box, const std::vector<Area>& areas);
    void paintArea(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits);
    void paintForms(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits, const std::vector<LookKey>& seenLooks);
    void paintCry(QPainter& p, const Canvas& c, const Theme& t, const QRectF& a, Hits& hits);

    // ---- state -------------------------------------------------------------------------------------
    MenuHost* host = nullptr;
    QElapsedTimer clock;
    std::array<u8, 256> caught{}, seen{};
    bool filled = false, dirty = true;
    Look look;
    bool lookWait = false;        // a Look was sent: the next "opened" is its new question
    View view = List;
    Mode mode = Unova;
    std::vector<Row> rows;
    int seenCount = 0, caughtCount = 0;
    int cursor = 0, lastRows = 7;
    MenuScroll sc;   // the list's scroll (rows)
    // the search
    bool searchOpen = false;
    QString searchFocus;
    int order = 0, letter = -1, shape = -1, color = -1;   // color, typed: the new look's (it finds by a whole name)
    QString typed;
    std::vector<int> searchTypes;
    // the entry
    int entrySpecies = 0, tab = TabInfo, season = 0, formPage = 0, lastLookPage = -1;
    LookKey lookNow;
    bool showBack = false;
    // the sprite shown
    int spriteSpecies = -1, spriteForm = 0, shownStep = -2;
    bool spriteFemale = false, spriteShiny = false;
    PokeSprite::Anim front, back;
    // the fog of war (readReached)
    std::vector<bool> reachedPlace;     // per map place
    std::set<QString> reachedNames;
    std::vector<u8> reachFlags;
    std::string reachLastHere;
    int reachZone = -2;
    size_t reachVisited = 0;
    bool reachedBuilt = false;
    // the hold card
    qint64 holdStart = -1;
    bool cardShown = false;
    QString message;
    Hits lastHits;
    // the new look
    const RomArt* newLook = nullptr;       // its parts while the page has it (UiLook::For)
    UiTargets targets;                     // as last painted
    PokedexSearchView::Row searchRow = PokedexSearchView::Order;
    bool choosing = false;                 // the D-pad is on the row's choices (searchFocus), not on the rows
    LookKey megaNow;
    MenuScroll places, forms;
    int formsShown = -1;                   // the row `forms` was last brought to
    UiScroll moreRows, morePlaces, moreForms;
    int hereAt = -1;                       // the map's place the player is at
    std::vector<int> litPlaces;            // ... those litMap has in red
    QImage litMap;
    int crySpecies = 0, criesHeard = 0;    // the cry heard last
    qint64 crySince = -1;                  // by `clock`; -1: none on this page yet
    std::vector<float> cryLoud;
    int cryStep = -1;                      // how much of it was last drawn
    int heard() const;                     // ... of it so far
};
}  // namespace PokedexScreen
