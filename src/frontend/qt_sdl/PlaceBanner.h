/*
    Duotone: the place-name banners (GPL-3.0, same as melonDS). docs/MENUS.md "Place banners",
    mock-ups build/mockups/C/banner*.html, style build/mockups/STYLE.md "C: banners".

    Whenever the game shows its place-name band (the black slanted band: icon + name at the top
    of the top screen, the season word at the bottom), ours shows instead (2026-12-03, the lead's
    picks from build/mockups/arrival/arrival_sheet.png):
      - the FIRST visit to a route / town / ranch (the route Pokedex's `visited` list hadn't got
        it: RouteDex::takeFirstVisit) = the POSTCARD (C, paintPostcard): a tilted perforated card
        comes in (desk: at the bottom right; phone: down from the top beside the L button), then
        it is stamped: the place's rubber stamp (the kind's icon, "ROUTE · UNOVA" over the name,
        the kind's colour: towns Amber, sea routes Blue, routes / ranches Green) thumps down at
        0.62 s, the round FIRST VISIT postmark (the season, or the zone's weather, in the player's
        colour) at 1.12 s over its corner (phone: at the bottom beside the right-hand buttons).
        A thump = a drop from 1.7x with a lifting shadow, a squash, a jolt of the card, a faint
        ring, and the Pokedex's stamp sound (SEQ_SE_SW_ZUKANSTUMP_01; takeSounds ->
        IronMusic::playSe, effects volume). Inked a touch unevenly (fixed per name). The NEW count
        (Pokemon in no other seen area) stays on the card. Out at 3.9 s; a tap dismisses it.
      - every LATER visit = the LETTERING (B, paintLettering): no box, the name in the Duotone
        logo's lettering (pastel, the kind's colour as outline, the dark edge, a drop shadow) on
        a soft veil, the kind line over it, the blue-to-pink line drawn in with a spark at its
        tip, and a reminder pill "Seen 7 of 12 · Caught 3" (+ NEW n) from RouteDex::areaStats
        (the area's kinds this season, locked shaking grass left out, against the Pokedex in
        RAM: our record 1, else the game's arrays); the season lettered at the right (phone: the
        name at the top beside L, the season at the bottom beside the right-hand buttons).
        Out at 3.0 s. The pill / the NEW line (tierRect) opens the route Pokedex (P on a desk).
    Generated dungeons (Floccesy Woods, the Rift Grotto) keep their centred title card. In co-op
    a small toast when the partner reaches another place on their own (at most once every 10 s).
    After a quick start (Continue) in a new season: a season card.

    How it follows the game (overlay 36, Black 2; addresses in docs/MENUS.md):
      field = *(GameSystem + 0x20) (GSYS_GetField ARM9 0x2016AF0); GameSystem = GameData - 0xB0
      (points back at +0x1C); GameData = the player state (IRONZONE) - 0x114.
      the place-name work = *(field + 0x30) (Field_GetPlaceName ov36 0x218055D; FieldMap_Create stores FieldPlaceName_Create's result there, 0x217F9CC), a 0x78-byte heap
      block "field_place_name.c" (FieldPlaceName_Alloc 0x21B59B8):
        +0x21 u8 season shown, +0x22 u16 zone shown, +0x44 state (0 idle, 1 set up, 2 in,
        3 shown, 4, 5 out, 6 end; ov36 0x21B4FF8 runs one per frame), +0x48 u8 sub-step,
        +0x4A u16 frames in the state, +0x4C / +0x4E u16 previous / current zone, +0x50 request,
        +0x54 forced.
      While the game's state isn't 0 its band is cut out of the top screen (BG3 and OBJ in rows
      0-35 and 156-191: GPU2D HideRects), and ours runs on its own clock (emulated frames; in 220 ms, held, out
      200 ms at 2.82 s). The game decides when (zone groups, the script command 0x23F, the zone
      header's display type = field 13 bits 10-15); a map change frees the work: ours slides out.
    Zone header (a/0/1/2 #0, 48 bytes a zone, read from the running ROM): field 13 bits 0-9 the
    place name, field 14 bits 0-5 the weather (ARM9 0x201899C GetZoneEnvFlagsWeather; 0 none).
    Season = GameData + 0x1C8 (ARM9 0x20173AC).

    Threads: every call is made with the battle panel's mutex held; update() / hide() on the
    emulator thread, paint() / hitTier() on the GUI thread.
*/
#ifndef PLACEBANNER_H
#define PLACEBANNER_H

#include <map>
#include <string>
#include <vector>

#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>

#include "types.h"
#include "MenuScreens.h"
#include "UnovaMap.h"

namespace melonDS { class NDS; }
class RouteDex;

// A clock in emulated frames (60 a second): ours moves with the game (fast forward too, and a
// recording, which runs at the game's speed, shows it as the player sees it)
struct BannerClock
{
    const melonDS::u64* now = nullptr;
    melonDS::s64 at = -1;
    bool isValid() const { return at >= 0; }
    void start() { at = melonDS::s64(*now); }
    void invalidate() { at = -1; }
    qint64 elapsed() const { return at < 0 ? 0 : qint64((melonDS::s64(*now) - at) * 1000 / 60); }   // ms
};

class PlaceBanner
{
public:
    // A generated dungeon's accent (Floccesy Woods Green, Rift Grotto Pink); invalid = not a dungeon.
    // The maps (UnovaMap: the route Pokedex, the Town Map) mark dungeons in it.
    static QColor DungeonAccent(int zone);
    PlaceBanner() { clock.now = seasonClock.now = toastClock.now = toastGap.now = &nowFrame; }
    // where the season seen last is kept (per save slot, next to the ROM)
    void setSeasonFile(const std::string& path) { seasonFile = path; }

    bool enabled() const { return on; }
    void setEnabled(bool v) { on = v; }

    struct Partner { std::string name; int zone = -1; bool known = false; };
    struct Frame
    {
        melonDS::u32 playerState = 0;   // the IRONZONE mailbox's (0 = not on a map)
        bool field = false;             // on the map, outside battle
        bool rosa = false;              // the player is Rosa (colours)
        bool phone = false;             // the phone layout
        bool quickStartDone = false;    // a quick start (Continue) just reached the map
        int freshCount = 0;             // the route Pokedex: Pokemon not seen in other areas, this place (first visit)
        std::string freshPlace;
        std::string firstVisit;         // the route Pokedex: a place walked into for the first time (the arrival card)
        std::vector<Partner> partners;  // co-op (empty = not in co-op)
        RouteDex* dex = nullptr;        // the route Pokedex: how the player is doing in a place (the lettering's reminder)
        // a choice that takes input is up (the game's Yes / No or a list: ours or the field popups'
        // cards, Bianca's question; our menu screens, the tier deck, the shop, the bag, our panels).
        // Ours never covers one: a postcard whose stamps haven't landed waits, hidden, and plays
        // from the start once the choice is gone (a battle in between: when back on that map);
        // one already stamped, the lettering and a dungeon's card just go (2026-12-04)
        bool choiceUp = false;
        // a scene hides place names (GameFacts::placeNamesHidden): a banner of ours already up goes,
        // none starts (a pending notice waits; one whose place the scene left is dropped)
        bool namesHidden = false;
    };
    // Emulator thread, every frame: follows the game's band. True = something changed (redraw).
    bool update(melonDS::NDS* nds, const Frame& f);
    // After the text overlay has set its own rects (it clears the list each frame): cut the
    // game's band out of the top screen while it is up.
    void hide(melonDS::NDS* nds);
    // Emulator thread, the DS buttons (0 = down): true = the season card took them (A moves on)
    bool takeButtons(melonDS::u32 mask);

    bool animating() const;               // something of ours is on screen or moving (not a held postcard)
    void paint(QPainter& p, int winW, int winH);
    bool hitTier(int x, int y) const;     // the tier (opens the route Pokedex): GUI thread
    bool hitCard(int x, int y) const;     // the arrival card (a tap dismisses it): GUI thread
    void dismissCard();
    // the stamp sounds due (emulator thread, after update(): IronMusic::playSe)
    std::vector<std::pair<std::string, float>> takeSounds();
    bool seasonCardUp() const { return seasonShown; }
    void dismissSeason();                 // A / a tap: the season card fades out now
    // Tests (control `season_card`, IRON_SEASON_CARD=0-3): the season card for `season` (0 spring ..
    // 3 winter) at the next update; `hold` = it stays until A (or a request with season < 0 closes it)
    void requestSeasonCard(int season, bool hold) { seasonReq = season; seasonReqHold = hold; seasonReqSet = true; }
    QJsonObject state() const;

private:
    enum Kind { KTown, KRoute, KRanch, KDungeon, KPlace };
    struct Shown
    {
        bool valid = false;
        int zone = -1, season = 0, weather = 0, kind = KPlace;
        QString name, kindWord;
        int fresh = 0;            // the tier (0 = none)
        QString partner;          // "<name> is here"
        int lvLo = 0, lvHi = 0;   // a dungeon's wild levels
        bool arrival = false;     // a first visit: the postcard (paintPostcard); later visits the lettering (paintLettering)
        int kinds = 0, seenN = 0, caughtN = 0;   // the place's wild kinds this season, seen / caught (RouteDex::areaStats)
        bool dexRead = false;
    };

    void loadHeaders(melonDS::NDS* nds);
    melonDS::u32 work(melonDS::NDS* nds, melonDS::u32 ps) const;
    void start(int zone, int season, const Frame& f, bool own);
    // the held postcard kept for when the player is back on its map with nothing in the way (`deferred`)
    void deferCurrent();
    Kind kindOf(int zone, const QString& name) const;
    qreal elapsed() const;   // seconds since ours started

    void paintDungeon(QPainter& p, int winW, int winH);
    void paintPostcard(QPainter& p, int winW, int winH);    // a first visit (stamped)
    void paintLettering(QPainter& p, int winW, int winH);   // a later visit
    // the place stamp / the postmark as pictures (inked; cached), and one drawn with its thump
    const QImage& stampImage(const MenuStyle::Canvas& c, const QString& kindLine, const QString& name, const QColor& col, int kind, qreal nameSize) const;
    const QImage& markImage(const MenuStyle::Canvas& c, const QString& word, const QColor& col, qreal diameter) const;
    void drawStamp(QPainter& p, const QImage& img, const QImage& shadow, QPointF at, qreal rot, qreal e, qreal land, qreal k) const;
    void paintSeason(QPainter& p, int winW, int winH);
    // the season card's overlay animation (falling leaves / snow / petals, summer's sunbeams,
    // shimmer and fireflies): `front` = the few big ones over the card, else the layer behind it;
    // `a` the card's fade, `card` where the card is (the front layer goes faint over it). Returns how many particles it drew.
    int paintSeasonParticles(QPainter& p, int winW, int winH, qreal k, qreal t, bool front, qreal a, const QRectF& card);
    void paintToast(QPainter& p, int winW, int winH);

    bool on = true;
    static std::string PlaceOf(int zone);
    std::vector<melonDS::u8> headers;   // the zone header table (a/0/1/2 #0)
    const melonDS::u8* headersRom = nullptr;
    std::string seasonFile;

    // the game's band
    melonDS::u32 workAddr = 0;
    int gameState = 0, gameZone = -1, lastGameState = 0;
    bool gameBand = false;      // the game's band is up (state != 0): hidden
    bool namesHidden = false;   // the last Frame's namesHidden (state)
    bool hidingSet = false;

    // ours
    Shown cur;
    BannerClock clock;        // started with ours
    // a choice up (Frame::choiceUp): the postcard held back (not drawn, clock frozen), or kept
    // through a battle / a screen for when the player is back on its map
    bool holding = false;
    melonDS::s64 heldFor = 0;
    Shown deferred;
    int deferredWait = 0, deferredAge = 0;
    int holdCount = 0, cutForChoice = 0, replayCount = 0;   // (tests)
    double outAt = 2.82;        // when ours slides out (s; earlier when the game's band is cut short)
    bool ownTrigger = false;
    int hiddenFrames = 0;
    mutable melonDS::u32 dbgPs = 0, dbgField = 0, dbgWork = 0;   // (state(): how the work was found)       // frames the game's band was cut out while ours showed (tests)    // shown on our own (a NEW area the game shows no band for)
    bool rosa = false, phone = false;
    int lastZone = -1;
    // a first visit's tier waiting for the game's band (if none comes: ours on its own)
    int pendingFresh = 0, pendingFrames = 0;
    std::string pendingPlace;
    // a first visit waiting for the game's band (the arrival card); dropped after 15 s
    std::string pendingArrival;
    int pendingArrivalFrames = 0;
    int arrivalCount = 0;
    melonDS::NDS* nowNds = nullptr;   // (update(): start() asks the route Pokedex)
    // the postcard's stamps: sounds to play (AppShell: takeSounds), how many played, their pictures
    std::vector<std::pair<std::string, float>> sounds;
    int stampSounds = 0;
    mutable int stampsLanded = 0;
    mutable QRectF stampRect;
    mutable QString stampKey, markKey;
    mutable QImage stampImg, stampShadow, markImg, markShadow;

    // the season card (after a quick start into a new season)
    bool seasonShown = false;
    int seasonCardSeason = 0;
    BannerClock seasonClock;
    double seasonOutAt = 2.8;
    bool seasonChecked = false;
    bool seasonForced = false;           // shown by a test's request, not by a quick start
    int seasonReq = -1;                  // a test's request (requestSeasonCard)
    bool seasonReqHold = false, seasonReqSet = false, seasonEnvDone = false;
    mutable int seasonParticles = 0;     // drawn in the last paint (state(): tests)
    // paint time (ms) per kind: 0 postcard, 1 lettering, 2 season card, 3 dungeon (state() `paint_ms`; IRON_BANNER_TIMING=1 also on stderr)
    mutable double paintSum[4] = {0, 0, 0, 0}, paintMax[4] = {0, 0, 0, 0};
    mutable int paintN[4] = {0, 0, 0, 0};
    void notePaint(int kind, double ms) const;
    // lettered words (the logo's outlined letters) drawn once into a picture, then only placed: the
    // vector path of a 64-unit name stroked three times every frame was what slowed the game
    struct Lettered { QImage img; QPointF origin; };   // origin: the picture's top-left from the baseline's left
    mutable QHash<QString, Lettered> letterCache;
    // the season card's pictures (card xenqv9jg: its full-window gradients, the fireflies' glows and
    // the word's 8 glow copies were most of its ~12-20 ms a paint at 1920 x 1080; IRON_NO_SEASON_CACHE=1 off)
    mutable QString seasonBackKey, seasonWordKey;
    mutable QImage seasonBack, seasonWord, fireflyGlow, sunRays;
    mutable QPointF seasonWordOrigin;
    mutable double seasonPartSum[4][4] = {}, seasonPartN[4] = {};   // [season][backdrop, back particles, card, front particles] (state(): tests)
    const Lettered& lettered(const QPainter& p, const QString& text, const QFont& font, qreal k, const QColor& outline,
                             const QColor& fill, qreal shadow) const;

    // co-op: the partner's place, the toast
    std::map<std::string, std::string> partnerPlace;   // name -> place last seen
    QString toastName, toastPlace;
    BannerClock toastClock, toastGap;

    // where the tier was painted (GUI thread), window pixels
    mutable QRectF tierRect;
    mutable QRectF bandRect, seasonBandRect;   // the top band / title and the season's band as last painted (tests)
    mutable int lastW = 0, lastH = 0;          // the size they were painted at
    int shownCount = 0, toastCount = 0;
    melonDS::u32 lastMask = 0xFFF;
    melonDS::u64 nowFrame = 0;   // the emulated frame (update())
};

#endif
