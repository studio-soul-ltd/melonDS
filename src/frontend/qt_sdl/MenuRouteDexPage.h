/*
    Duotone: the route Pokedex, its page's class (GPL-3.0, same as melonDS). One class with its data, input and
    state in MenuRouteDex.cpp (what the page is and does: its head), today's look in MenuRouteDexPaint.cpp, the
    new one in MenuRouteDexLook.h. paint() is the one way into a look, tap() the one way out of both. This header is
    these files' alone.
*/
#pragma once

#include "MenuScreens.h"

#include <bitset>
#include <map>
#include <string>
#include <vector>

#include "MenuRouteDexLook.h"
#include "MenuScroll.h"
#include "PartyTierView.h"
#include "PokeSprite.h"
#include "RouteDexTier.h"
#include "UiScroll.h"
#include "UnovaMap.h"

class RouteDex;

// the route Pokedex page's own names (only its files include this header)
namespace RouteDexScreen
{
using namespace melonDS;
using namespace MenuStyle;

// RouteDex's methods (the reader's DuoEncounter.method): 0 grass, 1 dark grass, 2 rustling grass, 3 surf, 4 surf
// ripples, 5 fishing, 6 fishing ripples. The page's four groups, and the chip a card gets when
// its method isn't the group's plain one.
enum Group { GGrass = 0, GShaking, GSurf, GFish, GroupCount };
const int GroupOf[7] = {GGrass, GGrass, GShaking, GSurf, GSurf, GFish, GFish};
inline const char* MethodChip[7] = {"", "dark grass", "", "", "ripples", "", "ripples"};
inline constexpr const char* SeasonNames[4] = {"Spring", "Summer", "Autumn", "Winter"};

class MenuRouteDex : public Menu
{
    // ---- what the page shows (made on the emulator thread, drawn on the GUI thread; both under
    // the battle panel's mutex) -------------------------------------------------------------------
    using Card = RouteDexTier::Card;
    using Wild = RouteDexTier::Wild;
    struct Area
    {
        std::string place;
        std::vector<Card> groups[GroupCount];
        bool locked = false;               // its shaking grass is still hidden
        int trainers = 0, beaten = 0;
        std::vector<int> kinds;            // the species the player may know of, in card order
        int caught = 0, seen = 0, fresh = 0;
        bool wild() const { for (const auto& g : groups) if (!g.empty()) return true; return false; }
    };
    struct Spot   // a place of the map
    {
        std::string name;
        bool visited = false, here = false;
        bool hasWild = false;
        Area area;                         // (only for places with wild Pokemon)
        bool dungeon = false, cave = false;
        Wild wild;                         // its odds, steps and tier-only species at the party's tier
    };

public:
    // ---- emulator thread ------------------------------------------------------------------------
    bool read(const MenuReader& r) override;
    void opened() override;
    void pad(MenuHost& h, const MenuPad& p) override;

    // ---- GUI thread -----------------------------------------------------------------------------
    qreal ex = 0;   // units of height past the 576 design (Canvas::extraH), from the last paint
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override;
    // ---- today's look (MenuRouteDexPaint.cpp) ----------------------------------------
    void paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep);
    // ---- the new look (MenuRouteDexLook.h) -----------------------------------------------------
    void paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep);

    // ---- touch: what is tapped, by name, the one thing the two looks tell the rest of the page ----
    // "routedex.place.<i>" (the list's, a place of the map), "routedex.map" (a place on it, or none), "routedex.open",
    // "routedex.zoom", "routedex.tab.<group>", "routedex.card.<i>", "routedex.back" (a place's page: to the map),
    // "routedex.close" (the page), "routedex.away" (beside it)
    void press(MenuHost& h, QPointF at) override;
    void drag(MenuHost& h, QPointF, QPointF to) override;
    void lost(MenuHost& h) override { targets.lost(); scroller().letGo(); h.redraw(); }
    void lift(MenuHost& h, QPointF from, QPointF to) override;
    void wheel(MenuHost& h, int steps) override;
    bool scrollStick(MenuHost& h, float y) override;   // the new look, where there is more than shows

    bool animating() override { return (level == LvArea && sc.moving()) || (look && level == LvMap && list.moving()) || spriteShown; }
    bool key(MenuHost& h, int qtKey, const QString&) override;

    // ---- control port ---------------------------------------------------------------------------
    QJsonObject state() const override;
    QString act(MenuHost& h, const QJsonObject& a) override;

private:
    enum Level { LvMap, LvArea };
    struct Hits
    {
        QRectF panel, close, map, open, zoom, back, list, bar;
        std::vector<std::pair<int, QRectF>> rail, cards;
        qreal rowStep = 1, maxScroll = 0, reach = 12;
    };

    // ---- reading ---------------------------------------------------------------------------------
    int readDex(const MenuReader& r, u32 ps, std::bitset<2048>& caught, std::bitset<2048>& seen);
    static bool saveBoxLive(const MenuReader& r, u32 a);
    Area areaOf(RouteDex& rd, const std::string& place, const Wild& w) const;
    void build(RouteDex& rd);
    bool isNew(int sp, const std::string& place) const;
    Wild wildOf(const RouteDex& rd, const std::string& place, int mapZone);

    // ---- the model's helpers -----------------------------------------------------------------------
    std::vector<UnovaMap::Mark> marks() const;
    void placeCursor();
    int firstVisible() const;
    const Spot* spot() const { return cursor >= 0 && cursor < int(spots.size()) ? &spots[cursor] : nullptr; }
    const Area* area() const;
    static bool shownLockedGroup(const Area& a, int g) { return g == GShaking && a.locked; }
    bool shownLocked(const Area& a) const { return shownLockedGroup(a, group); }
    static std::vector<int> litGroups(const Area& a);
    void setGroup(int g);
    void stepGroup(const std::vector<int>& lit, int by);
    bool openArea();
    void keepCardInView() { sc.show(cardFocus / std::max(1, lastCols)); }   // (the view moves only when the focus would leave it)
    QString groupName(const Spot& s, int g) const;
    static QString kindName(const Spot& s, const UnovaMap::Place& pl);
    MenuScroll& scroller() { return look && level == LvMap ? list : sc; }   // the list in view
    const UiScroll& sign() const { return look && level == LvMap ? moreList : moreCells; }   // ... and its sign, on a phone
    QString tappedToday(QPointF from, QPointF to) const;
    QString tappedInLook(QPointF from, QPointF to);
    void tap(MenuHost& h, const QString& name, QPointF at);
    QJsonObject areaJson(const Spot& s, bool full) const;
    // 2 caught, 1 seen, 0 not seen
    int statusOf(int sp) const { return sp <= 0 || sp >= 2048 ? 0 : dexCaught[sp] ? 2 : dexSeen[sp] ? 1 : 0; }
    RouteDexTier::CardFace faceOf(const Card& cd, const Spot& s, const Theme& t) const;

    // ---- drawing: shared bits ------------------------------------------------------------------------
    static QRectF At(const Hits& H, const Canvas& c, qreal x, qreal y, qreal w, qreal h);
    static QRectF AtR(const Hits& H, const Canvas& c, qreal right, qreal y, qreal w, qreal h);
    void monBadge(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int sp, int status);
    void closeButton(QPainter& p, const Canvas& c, const Theme& t, Hits& H);
    void header(QPainter& p, const Canvas& c, const Theme& t, const Hits& H, const QString& title, const QString& right);
    void kv(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& k, const QString& v, const QColor& vc = QColor());
    void pips(QPainter& p, const Canvas& c, const QRectF& r, int beaten, int total, bool centre = false, int room = 12);
    qreal rarityChips(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const double* odds, bool compact = false);
    qreal oddsRow(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, const double* odds, bool compact);

    // ---- drawing: the map ------------------------------------------------------------------------------
    void paintMap(QPainter& p, const Canvas& c, const Theme& t, Hits& H);

    // ---- drawing: an area's panel ------------------------------------------------------------------------
    void paintArea(QPainter& p, const Canvas& c, const Theme& t, Hits& H);
    void paintCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Card& cd, const Spot& s, bool focus, int maxChance);
    void paintDetail(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const Card* cd, const Spot& s);
    void paintSprite(QPainter& p, const QRectF& box, int species);
    // its frame now, and the part of it all its frames stay in; null: this species has none
    const QImage* spriteNow(int species, QRect& from);

    // ---- the new look ------------------------------------------------------------------------------------
    RouteDexMapView mapNow(const RouteDexLook::Places& places);
    RouteDexPlaceView placeNow(const Spot& s);
    std::vector<RouteDexMapView::Line> linesOf(const Spot& s) const;
    RouteDexPlaceView::Cell cellOf(const Spot& s, int i) const;
    void pickedNow(const Spot& s, const Card& cd, RouteDexPlaceView& v);
    void padLook(MenuHost& h, const MenuPad& p);
    void listInOrder(const RouteDex& rd);
    int listRow() const;                   // the picked place's in the list, -1: it has no wild Pokemon
    void stepList(int by);
    std::vector<UiPrompt> prompts() const;

    // ---- state -------------------------------------------------------------------------------------------
    MenuHost* hostNow = nullptr;
    RouteDex* dexData = nullptr;
    const u8* rom = nullptr;
    const u8* builtRom = nullptr;
    u32 romLen = 0;
    UnovaMap map;
    bool mapTexture = qEnvironmentVariableIsSet("IRON_MAP_TEXTURE");   // (the game's own map picture under the lines: off unless asked)
    std::vector<Spot> spots;                       // one per place of the map
    std::map<int, std::vector<std::string>> inPlaces;   // species -> the seen places it lives in
    RouteDexTier::WildAsker wilds;     // the engine's answers per (zone, file), at tierNow (reset by build())
    PartyTierView tierView;             // (emulator thread) the party tier, the engine's rule
    PartyTierView::Now tierNow;         // ... as the model was built
    int here = -1;
    std::string lastHere;
    bool built = false;
    // what the model was made from
    std::bitset<2048> dexCaught, dexSeen;
    std::bitset<1024> beatenNow;
    std::vector<u8> flagsNow;          // the game's event flags (FlagBytes from the event work + 0x35E)
    int zoneNow = -2, seasonNow = 0, dexSource = 0, dexDiffer = -1;
    size_t visitedCount = 0, seenCount = 0;
    u32 saveBox = 0;
    int saveScan = 0;
    std::vector<int> order;            // the new look's list: the places reached that have wild Pokemon, as the game's Habitat List has them
    // the player's place in the page
    Level level = LvMap;
    int cursor = -1, viewFocus = -1;   // the place picked; the place the close-up is centred on
    bool zoom = true;
    int group = 0, cardFocus = 0, lastCols = 3;
    bool railFocus = false, showFocus = true;
    MenuScroll sc;   // the area's cards (rows; MenuScroll.h)
    MenuScroll list;   // the new look's list of places
    int listShows = -1;   // the place it last came to
    UiScroll moreList, moreCells;   // on a phone: the signs that they scroll
    QString message;
    std::string wantPlace;   // the place to open at (asked by the Town Map), taken once the map is built
    Hits hits;
    const RomArt* look = nullptr;   // the new look's parts while the page has it (UiLook::For)
    UiTargets targets;              // the new look's, as last painted
    // the sprite in the details
    PokeSprite sprites;
    PokeSprite::Anim spriteFront;
    int spriteSpecies = -1;
    const u8* spriteRom = nullptr;
    bool spriteOk = false, spriteShown = false;
};
}  // namespace RouteDexScreen
