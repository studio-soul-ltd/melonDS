/*
    Duotone: the Town Map, its page's class (GPL-3.0, same as melonDS). One class with its data, input and
    state in MenuTownMap.cpp (what the page is and does: its head), today's look in MenuTownMapPaint.cpp, the
    new one in MenuTownMapLook.h. paint() is the one way into a look, tap() the one way out of both. This header is these files' alone.
*/
#pragma once

#include "MenuScreens.h"

#include <bitset>
#include <map>
#include <string>
#include <vector>

#include <QImage>

#include "GameData.h"
#include "MenuTownMap.h"
#include "MenuTownMapLook.h"
#include "UnovaMap.h"

class RouteDex;

// the Town Map page's own names (only its files include this header; what the rest of the emulator
// needs of it: MenuTownMap.h)
namespace TownMapScreen
{
using namespace melonDS;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

const int NoLine = 0xFFFF;

// One row of the Town Map's table
struct Row
{
    int row = -1, zone = 0, kind = 0;
    bool fly = false;
    int arrive = NoLine, hide = NoLine;
    int desc = NoLine;
    int there[6] = {NoLine, NoLine, NoLine, NoLine, NoLine, NoLine};
};

// What the ROM holds for the page (read once per ROM)
struct MapDb
{
    const u8* rom = nullptr;
    std::map<int, Row> rows;        // by the table's zone (the first row of a zone stays)
    std::vector<QString> text;      // the Town Map's text, lines joined with spaces
    std::vector<QString> rawText;   // ... as the game breaks them
    bool ok = false;                // the table, the text and the map's pictures are in this ROM

    void load(const u8* r, u32 len);
    QString line(int i) const { return i >= 0 && i < int(text.size()) ? text[i] : QString(); }

    // the PC icon's first frame (GameData: the one icon cache)
    static QImage monIcon(const std::string&, int sp) { return GameData::MonIcon(sp); }
};
MapDb& Db();

class MenuTownMap : public Menu
{
    struct Spot   // a place of the map (one per UnovaMap place)
    {
        std::string name;                 // empty = not shown
        int zone = 0, row = -1, kind = 0;
        bool ours = false;
        QString desc;
        std::vector<QString> there;       // what is there (the game's lines)
        bool visited = false, here = false;
        bool rift = false;                // today's Rift is open in it
        bool flyPoint = false;            // the table says it can be flown to
        bool canFly = false;              // ... and the player has arrived there
        bool hasWild = false, locked = false;   // locked: its shaking grass is still hidden
        std::vector<int> kinds;           // the species the player may know of
        int caught = 0, trainersLeft = 0;
    };

public:
    // ---- emulator thread ------------------------------------------------------------------------
    bool read(const MenuReader& r) override;
    void opened() override;
    void forgetGame() override { askedSerial = NoOpening; }   // (a save state brings back an old number: the next map may have the last one's)
    void startPage(TownMap::Mode m, bool byGame);
    void refused(int why) override;
    void pad(MenuHost& h, const MenuPad& p) override;

    // ---- GUI thread -----------------------------------------------------------------------------
    qreal ex = 0;   // units of height past the 576 design (Canvas::extraH), from the last paint
    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override;
    // ---- today's look (MenuTownMapPaint.cpp) ----------------------------------------
    void paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep);
    // ---- the new look (MenuTownMapLook.h) --------------------------------------------------------
    void paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep);

    // ---- touch: what is tapped, by name, the one thing the two looks tell the rest of the page ----
    // "townmap.map" (a place on it, or none), "townmap.list" (what is there, on the new look's card), "townmap.wild",
    // "townmap.fly", "townmap.zoom", "townmap.back" (as B: an open list first), "townmap.close" and "townmap.away"
    // (beside it): both leave the page. A finger that pulls the new look's map taps nothing
    void press(MenuHost& h, QPointF at) override;
    void drag(MenuHost& h, QPointF from, QPointF to) override;
    void lost(MenuHost&) override { targets.lost(); pull.letGo(); }
    void lift(MenuHost& h, QPointF from, QPointF to) override;
    void wheel(MenuHost& h, int steps) override;
    bool key(MenuHost& h, int qtKey, const QString&) override;

    // ---- control port ---------------------------------------------------------------------------
    QJsonObject state() const override;
    QString act(MenuHost& h, const QJsonObject& a) override;

private:
    struct Hits
    {
        QRectF panel, close, map, wild, fly, zoom;
        qreal reach = 12;
    };

    // ---- reading ---------------------------------------------------------------------------------
    bool flag(int f) const { return f >= 0 && f / 8 < int(flags.size()) && (flags[f / 8] >> (f & 7) & 1); }
    void readDex(const MenuReader& r, u32 ew, std::bitset<2048>& caught, std::bitset<2048>& seen);
    void build(RouteDex& rd);
    void wildOf(RouteDex& rd, Spot& s) const;
    // 2 caught, 1 seen, 0 not seen
    int statusOf(int sp) const { return sp <= 0 || sp >= 2048 ? 0 : dexCaught[sp] ? 2 : dexSeen[sp] ? 1 : 0; }

    // ---- the model's helpers -----------------------------------------------------------------------
    bool pickable(int i) const;
    bool anyFly() const;
    void placeCursor();
    int firstPickable() const;
    std::vector<UnovaMap::Mark> marks(bool forStep = false) const;
    int placeNear(QPointF at, qreal reach) const;
    const Spot* spot() const { return cursor >= 0 && cursor < int(spots.size()) ? &spots[cursor] : nullptr; }
    void moveTo(int place);
    void follow() { viewFocus = cursor; pull.reset(); }   // the view goes to the picked place
    void back(MenuHost& h);
    void turnList();
    static QStringList listOf(const Spot& s);
    static QString shakingOf(const Spot& s);
    bool hasList() const { return spot() && (!listOf(*spot()).isEmpty() || !shakingOf(*spot()).isEmpty()); }
    bool listShown() const { return look && listOpen && hasList(); }
    bool wild(MenuHost& h);
    bool fly(MenuHost& h);
    QString tappedToday(QPointF from, QPointF to) const;
    QString tappedInLook(QPointF from, QPointF to);
    void tap(MenuHost& h, const QString& name, QPointF at);
    QJsonObject spotJson(int i, const Spot& s) const;
    static QString kindName(const Spot& s);

    // ---- the new look ------------------------------------------------------------------------------------
    TownMapView viewNow(const TownMapLook::Places& at);
    std::vector<UiPrompt> prompts() const;

    // ---- drawing ---------------------------------------------------------------------------------------
    static QRectF At(const Hits& H, const Canvas& c, qreal x, qreal y, qreal w, qreal h);
    static QRectF AtR(const Hits& H, const Canvas& c, qreal right, qreal y, qreal w, qreal h);
    void closeButton(QPainter& p, const Canvas& c, const Theme& t, Hits& H);
    void monBadge(QPainter& p, const Canvas& c, const Theme& t, MenuHost& h, const QRectF& r, int sp, int status);
    void paintPage(QPainter& p, const Canvas& c, const Theme& t, MenuHost& h, Hits& H);

    // ---- state -------------------------------------------------------------------------------------------
    MenuHost* hostNow = nullptr;
    RouteDex* dexData = nullptr;
    const u8* rom = nullptr;
    const u8* builtRom = nullptr;
    u32 romLen = 0;
    UnovaMap map;
    bool mapTexture = qEnvironmentVariableIsSet("IRON_MAP_TEXTURE");
    std::vector<Spot> spots;   // one per place of the map
    QImage townMark;           // a town's ring on the game's map, for the legend
    int here = -1;
    std::string lastHere;
    bool built = false;
    // what the model was made from
    std::vector<u8> flags;
    bool flagsOk = false;
    std::bitset<2048> dexCaught, dexSeen;
    int zoneNow = -2, seasonNow = 0, riftZone = -1;
    size_t visitedCount = 0;
    u32 saveBox = 0;
    int saveScan = 0;
    // the player's place in the page
    TownMap::Mode mode = TownMap::Browse;
    // asked by the game (see the top): the page answers its question instead of being a page of ours
    bool asked = false, askedPending = false;
    TownMap::Mode askedNext = TownMap::Browse;
    static constexpr u32 NoOpening = 0;   // (the game counts from 1)
    u32 askedSerial = NoOpening;
    int askedSource = 0, askedModeByte = 0;
    int cursor = -1, viewFocus = -1;
    bool zoom = true;
    bool listOpen = false;   // the new look's card shows what is at the place
    QString message;
    Hits hits;
    const RomArt* look = nullptr;   // the new look's parts while it is on, else null: asked once a frame (read()), the answer for all of the page
    UiTargets targets;              // the new look's, as last painted
    TownMapLook::MapPull pull;      // ... and its map under a finger
};
}  // namespace TownMapScreen
