#ifndef ROUTEDEX_H
#define ROUTEDEX_H
// Duotone: the route Pokedex's data. Which map the player is on, each area's wild Pokemon
// (this season, by encounter method, with levels and chances), the areas visited so far and the
// "new Pokemon here" banner: entering an area not visited before that has Pokemon not found in any
// seen area shows it and plays the system alert sound.
//
// The page itself (P, Select + L, the X menu's Duotone row) is one of our menu screens:
// MenuRouteDex.cpp (screen 40, docs/MENUS.md "The route Pokedex"). It reads everything here
// (a friend), so the page and the banner can't disagree. update() only notes that the page was
// asked for; BattlePanel opens it (takeOpenRequest -> MenuScreens::openLocal).
//
// The zone comes from patches/IronField.dll (src/code/field in the hack): a mailbox tagged
// "IRONZONE" holding the player state's address (zone = u16 at +0). Zone names and encounter
// tables come from battle_data.tsv (Z and E lines). Seen areas are kept in route_dex_seen.txt
// next to the ROM.

#include <bitset>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <QPainter>
#include "types.h"

namespace melonDS { class NDS; }
class UnovaMap;

class RouteDex
{
public:
    struct Entry { int season, method, species, minLv, maxLv, chance; };

    // battle_data.tsv lines (called by BattlePanel::load)
    void addZone(int zone, int encFile, const std::string& name);
    void addEncounter(int encFile, int season, const std::string& method, int species, int lo, int hi, int chance);
    // overworld trainers on a map (battle_data.tsv R lines): an area's shaking grass is shown
    // only once all of its trainers are beaten
    void addTrainers(int zone, const std::vector<int>& ids) { zoneTrainers[zone] = ids; }
    void setSaveFile(const std::string& path);

    // (the old overlay's "open": the page is a menu screen now, so this is never true; kept so
    // BattlePanel's checks stay as they are)
    bool active() const { return false; }
    bool inField() const { return curZone >= 0; }   // the player is on a map (zone known)
    int zone() const { return curZone; }            // the map the player is on (-1 not on one)
    // address of the game's player state (GameData + 0x114), 0 while unknown
    melonDS::u32 playerState(melonDS::NDS* nds) const;
    bool toastVisible() const { return toastFrames > 0; }
    void requestToggle() { toggleReq = true; }
    // The page was asked for (P, Select + L, the X menu's row) since the last call
    bool takeOpenRequest() { const bool r = openReq; openReq = false; return r; }
    // Emulator thread, every frame: tracks the zone (and the notification). true = the buttons in
    // `mask` asked for the page (Select + L): the game doesn't get them.
    bool update(melonDS::NDS* nds, melonDS::u32 mask, bool inBattle);
    // The season the wild tables are read for (0 spring .. 3 winter: the host clock's month % 4)
    static int Season();
    // (the old overlay's drawing and touch: nothing now, the page is MenuRouteDex.cpp)
    void paint(QPainter&, int, int, const std::map<int, std::string>&) {}
    void touchDown(int, int) {}
    void touchMove(int, int) {}
    void touchUp(int, int) {}
    void wheel(int) {}
    bool rolling() { return false; }
    void paintToast(QPainter& p, int w, int h);
    // a first visit with Pokemon not seen in other areas (once per visit): the place banner's
    // NEW tier (PlaceBanner.h) takes it; false = nothing new since the last call
    bool takeFresh(int& count, std::string& place) { if (freshCount <= 0) return false; count = freshCount; place = toastTitle; freshCount = 0; return true; }
    // a place walked into for the first time (not in `visited` yet): the place banner's arrival card
    // (PlaceBanner.h) takes it; false = none since the last call
    bool takeFirstVisit(std::string& place) { if (firstVisit.empty()) return false; place = firstVisit; firstVisit.clear(); return true; }
    // The place banner's reminder on a later visit (PlaceBanner.h, 2026-12-03): the place's wild
    // kinds this season (shaking grass left out while the place's trainers aren't all beaten, as
    // the route Pokedex), how many of them the Pokedex has seen / caught (our record 1, else the
    // game's own arrays: as MenuRouteDex reads them) and how many are in no other seen area and not
    // caught yet (the route Pokedex's NEW). kinds 0 = no wild Pokemon there; dex false = the
    // Pokedex couldn't be read (seen / caught 0).
    struct AreaStats { int kinds = 0, seen = 0, caught = 0, fresh = 0; bool dex = false; };
    AreaStats areaStats(melonDS::NDS* nds, const std::string& place);
    std::string placeName(int zone) const { auto it = zones.find(zone); return it == zones.end() ? std::string() : it->second.name; }

    // ---- the fog of war: which places of the Unova map the player has reached ------------------
    // One rule for every page of ours that shows places (the route Pokedex, the Town Map, the
    // Pokedex's Area tab; docs/MENUS.md "Fog of war"), so none can name a place another hides.
    static const int FlagBytes = 0x180;          // the event flags read (3,072: arrive flags 2463-2530, trainers 0x5F0 + id)
    static const melonDS::u32 FlagsAt = 0x35E;   // in the event work (GameData + 0x1AC)
    // The game's event flags now (FlagBytes bytes); false = not readable yet (all clear)
    bool readFlags(melonDS::NDS* nds, std::vector<melonDS::u8>& out) const;
    static bool FlagSet(const std::vector<melonDS::u8>& flags, int f) { return f > 0 && f / 8 < int(flags.size()) && (flags[f / 8] >> (f & 7) & 1); }
    // The game's own record of a place: its arrive flag (towns, fly points) or one of its overworld
    // trainers beaten (trainer flag 0x5F0 + id)
    bool gameRecord(int arriveFlag, const std::string& name, const std::vector<melonDS::u8>& flags) const;
    // Our own places (the generated dungeons) put on `map` by their entrances (each once per map)
    void addOurPlaces(UnovaMap& map) const;
    // The rule. names: per map place its name (empty = not a place shown at all); game: per place
    // the game's own record (gameRecord). A place is reached when the game says so (noted in the
    // seen file too, so every map agrees), it was walked through (the seen file), the player is
    // there, or it is a route whose road runs between two places reached (the game keeps no record
    // of routes). here = the place the player is at (indoors: the last one, `lastHere`), -1 none.
    std::vector<bool> reached(const UnovaMap& map, const std::vector<std::string>& names, const std::vector<bool>& game,
                              std::string& lastHere, int& here);
    size_t visitedCount() const { return visited.size(); }

private:
    friend class MenuRouteDex;   // the page (MenuRouteDex.cpp) reads all of this
    friend class MenuTownMap;    // the Town Map (MenuTownMap.cpp): zones, wild tables, places walked through
    struct Zone { int encFile = -1; std::string name; };

    int readZone(melonDS::NDS* nds);
    std::vector<Entry> entriesFor(int encFile) const;   // this season
    std::set<int> speciesIn(const std::string& place) const;
    // a place's kinds this season with its shaking grass only once its trainers are beaten (flags: readFlags)
    std::set<int> kindsIn(const std::string& place, const std::vector<melonDS::u8>& flags) const;
    // caught / seen for every species: 1 our record, 2 the game's arrays, 0 neither readable
    int readDex(melonDS::NDS* nds, melonDS::u32 ps, std::bitset<2048>& caught, std::bitset<2048>& seen);
    melonDS::u32 saveBox = 0;   // the IRONSAVE mailbox (readDex)
    int saveScan = 0;
    void enterZone(int zone);
    void loadSeen();
public:
    // tests (control route_dex forget): the place counts as never walked through (seen / visited)
    void forget(const std::string& name) { seen.erase(name); visited.erase(name); saveSeen(); }
private:
    void saveSeen() const;
    std::vector<std::string> seenPlaces() const;

    std::map<int, Zone> zones;
    std::map<int, std::vector<int>> zoneTrainers;      // zone -> trainer ids
    std::set<int> trainersOf(const std::string& place) const;
    std::map<int, std::vector<Entry>> encounters;     // encounter file -> entries (all seasons)
    std::map<std::string, std::set<int>> placeFiles;  // place name -> encounter files
    std::set<std::string> seen;                        // place names visited (those with wild Pokemon)
    std::set<std::string> visited;                     // every place name walked through (the map's lit places)
    // A place the game's own record says the player reached (its arrive flag, a trainer of it
    // beaten: the maps read them per save), noted in `visited` too; true = it wasn't there yet
    bool noteVisited(const std::string& name)
    {
        if (name.empty() || !visited.insert(name).second) return false;
        saveSeen();
        return true;
    }
    std::string saveFile;
    bool seenLoaded = false;

    melonDS::u32 mailbox = 0;    // address of the IRONZONE mailbox (0 = not found yet)
    int scanDelay = 0;
    int curZone = -1;

    bool toggleReq = false, openReq = false;
    melonDS::u32 lastMask = 0xFFF;

    int toastFrames = 0, freshCount = 0;
    std::string toastTitle, toastText;
    std::string firstVisit;   // (takeFirstVisit)
};

#endif
