#ifndef ROUTEDEX_H
#define ROUTEDEX_H
// Duotone: the route Pokedex's data. Which map the player is on, each area's wild Pokemon
// (this season, by encounter method, with levels and chances), the areas visited so far and the
// "new Pokemon here" banner: entering an area not visited before that has Pokemon not found in any
// seen area shows it and plays the system alert sound.
//
// The page itself (P, Select + L, the X menu's Duotone row) is one of our menu screens:
// MenuRouteDex.cpp (screen 40, docs/MENUS.md "The route Pokedex"). It reads everything here
// (a friend), so the page and the banner can't disagree. track() / takeButtons() only note that
// the page was asked for; the App shell opens it (takeOpenRequest -> MenuScreens::openLocal).
//
// The zone comes from patches/IronField.dll (src/code/field in the hack): a mailbox tagged
// "IRONZONE" holding the player state's address (zone = u16 at +0). Zone names and encounter
// tables come from battle_data.tsv (Z and E lines) through the game data reader (sync()). Seen areas are kept in route_dex_seen.txt
// next to the ROM.

#include <functional>
#include <bitset>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <QPainter>
#include "types.h"

namespace melonDS { class NDS; }
class UnovaMap;
namespace RouteDexScreen { class MenuRouteDex; }
namespace TownMapScreen { class MenuTownMap; }

class RouteDex
{
public:
    struct Entry { int season, method, species, minLv, maxLv, chance; };

    // zones, wild tables and overworld trainers (battle_data.tsv Z / E / R lines) read again from
    // the game data reader (GameData.h): AppShell calls it, under its lock, whenever the reader's
    // tables change. An area's shaking grass is shown only once all of its trainers are beaten.
    void sync();
    void setSaveFile(const std::string& path);

    bool inField() const { return curZone >= 0; }   // the player is on a map (zone known)
    int zone() const { return curZone; }            // the map the player is on (-1 not on one)
    // address of the game's player state (GameData + 0x114), 0 while unknown
    melonDS::u32 playerState(melonDS::NDS* nds) const;
    bool toastVisible() const { return toastFrames > 0; }
    // the toast slides this frame (in, or out): it looks different from the last frame (paintToast)
    bool toastMoving() const;
    void requestToggle() { toggleReq = true; }
    // The page was asked for (P, Select + L, the X menu's row) since the last call
    bool takeOpenRequest() { const bool r = openReq; openReq = false; return r; }
    // Emulator thread, every frame (AppShell::fieldSteps): tracks the zone and the toast; P / the X
    // menu's row (requestToggle) ask for the page
    void track(melonDS::NDS* nds, bool inBattle, bool namesHidden);
    // Emulator thread, the DS buttons (active high: held, just pressed; the shell's list place 9):
    // true = Select + L asked for the page, and the game doesn't get them
    bool takeButtons(melonDS::u32 held, melonDS::u32 pressed, bool inBattle);
    // The season the wild tables are read for (0 spring .. 3 winter: by the host clock, January
    // spring, February summer, March autumn, April winter, then round again)
    static int Season();
    void paintToast(QPainter& p, int w, int h);
    // a first visit with Pokemon not seen in other areas (once per visit): the place banner's
    // NEW tier (PlaceBanner.h) takes it; false = nothing new since the last call
    bool takeFresh(int& count, std::string& place) { if (freshCount <= 0) return false; count = freshCount; place = toastTitle; freshCount = 0; return true; }
    // What a zone's encounter file writes this season (levels as written)
    std::vector<Entry> wildIn(int zone) const { auto it = zones.find(zone); return it == zones.end() ? std::vector<Entry>() : entriesFor(it->second.encFile); }
    // The place banner's reminder on every visit (PlaceBanner.h, 2026-12-03): the place's wild
    // kinds this season (shaking grass left out while the place's trainers aren't all beaten, as
    // the route Pokedex), how many of them the Pokedex has seen / caught (our record 1, else the
    // game's own arrays: as MenuRouteDex reads them) and how many are in no other seen area and not
    // caught yet (the route Pokedex's NEW). kinds 0 = no wild Pokemon there; dex false = the
    // Pokedex couldn't be read (seen / caught 0).
    struct AreaStats { int kinds = 0, seen = 0, caught = 0, fresh = 0; bool dex = false; };
    AreaStats areaStats(melonDS::NDS* nds, const std::string& place);
    // How many species, of those `counted` takes, the player has seen / caught (record 1, else the game's own arrays, as areaStats). false = neither can be read. Emulator thread
    bool dexCounts(melonDS::NDS* nds, const std::function<bool(int species)>& counted, int& seen, int& caught);
    // The player has caught this species (any form), as dexCounts reads it. false too when it can't be read. Emulator thread
    bool hasCaught(melonDS::NDS* nds, int species);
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
    // trainers beaten (trainer flag 0x5F0 + id), now or before they came back (revealed)
    bool gameRecord(int arriveFlag, const std::string& name, const std::vector<melonDS::u8>& flags) const;
    // Whether a place's shaking grass / dust clouds are shown: every overworld trainer of it is
    // beaten, or was before they came back with a badge (our dungeons). flags: readFlags
    bool revealed(const std::string& place, const std::vector<melonDS::u8>& flags) const;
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
    // The zone where today's Rift is open in this game, -1 = nowhere (RiftLink.cpp writes it, emulator thread): the
    // Town Map marks its place
    int riftZone = -1;

private:
    friend class RouteDexScreen::MenuRouteDex;   // the page (MenuRouteDex.cpp) reads all of this
    friend class TownMapScreen::MenuTownMap;    // the Town Map (MenuTownMap.cpp): zones, wild tables, places walked through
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
    bool revealedBefore(const std::string& place, const std::vector<melonDS::u8>& flags) const;   // (our dungeons' own flag)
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
    void askPage();   // the page asked for (openReq), the toast gone

    int toastFrames = 0, freshCount = 0;
    std::string toastTitle, toastText;
};

#endif
