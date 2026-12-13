/*
    Duotone: the Pocket Dimension's island, drawn off-screen (GPL-3.0, same as melonDS). Duotone
    docs/POCKET_DIMENSION.md "4b's decisions" and "Built: the island screen (piece 4b-1)".

    The island (its places as floating plates, the stations, the Pokemon as billboards of their
    battle pictures) is built from the ROM the emulator holds and drawn by Map Studio's renderer
    inside the engine library (duo_island_*, engine/capi/include/duo_engine.h). This file is the GL
    side, an off-screen view as the opening's (OffscreenView.h), each frame read back into an image
    the PC page's island view (MenuPCIsland.h) paints.

    One island = one Link, shared by the page (the emulator thread, under the menu's lock) and the
    view (a QObject on the GUI thread, made by Start()). Each side touches only the Link, under its
    mutex. The page writes the Ask (the size to draw at, the layout and its number, the gestures,
    a tap to pick, stop); the view publishes its whole Answer each tick (the picture, the Pokemon on
    it, the camera, the last pick).

    A new layout (the store changed) builds a new island on the library's loading thread while the
    old one keeps drawing; the new one then takes the old one's camera (duo_island_look), so a
    Pokemon moving doesn't move the player's view.

    The ROM's bytes are the emulator's own cart (not copied), read on the loading thread for a moment
    (about 0.1 s on the Mac) through a share of the cart's lease (CartLease.h): a cart that goes
    meanwhile waits for that read, and every later build fails ("the cart has gone"). The page stops
    the island when it isn't drawn (MenuPCIsland.h).
*/
#ifndef ISLANDVIEW_H
#define ISLANDVIEW_H

#include <memory>
#include <utility>
#include <vector>

#include <QByteArray>
#include <QImage>
#include <QMutex>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>

struct DuoRomLease;

namespace PocketIsland
{
enum class Status { Loading, Ready, Failed };
const char* Name(Status s);

// A pinch or a wheel notch: `factor` > 1 nearer, about point `at` (the Ask's pixels)
struct Zoom
{
    float factor = 1;
    QPointF at;
};

// A point of a Place's ground, as the store says a Pokemon's spot (1/16 tiles from the Place's
// north-west corner: duo_island_marker); place -1: none
struct Ground
{
    int place = -1;
    int x = 0, z = 0;
    bool on() const { return place >= 0; }
    bool operator==(const Ground& o) const { return place == o.place && x == o.x && z == o.z; }
};

// What is under a point, for a Pokemon carried (piece 4b-4): the island Pokemon there (its store id,
// -1: none) and the free ground nearest the point where the carried one would stand
// (duo_island_free_spot: off the edge, off things, apart from the others, the carried one left out)
struct Under
{
    qint64 member = -1;
    Ground spot;
};

// The page's requests (the gestures and the pick are taken once)
struct Ask
{
    QSize pixels;               // the size to draw at (device pixels)
    QByteArray layout;          // duo_pocket_island_layout's JSON
    int layoutNumber = 0;       // moves on with each new layout: built again
    QPointF pan;                // drags since the last tick (pixels; the ground under the finger follows)
    std::vector<Zoom> zooms;
    bool whole = false;         // the whole island again
    int pick = 0;               // a pick's number (0: none): what is under `pickAt`, asked till the
    QPointF pickAt;             // Answer's pickNumber says it (a newer pick replaces it)
    qint64 moving = -1;         // the pick's and the aim's carried Pokemon, if on the island (its
                                // store id: left out of the free ground's search), -1: none
    bool aiming = false;        // a Pokemon is carried: what is under `aimAt` is answered each tick
    QPointF aimAt;              // (the finger, or the pad's marker)
    std::vector<quint32> faded; // the Pokemon drawn faded (store ids: those on their way)
    std::vector<quint32> selected;   // the Pokemon outlined in white (store ids: duo_island_select)
    std::vector<quint32> swap;  // the Pokemon outlined in blue (store ids: duo_island_swap)
    Ground marker;              // the ground marker (duo_island_marker), none: hidden
    int poof = 0;               // a poof's number (0: none), asked till the Answer's poofNumber
    quint32 poofId = 0;         // says it (duo_island_poof on member poofId of the island drawn)
    bool stop = false;          // the view frees everything and deletes itself
};

// A Pokemon on the picture (its store id, its Place; its rect in the Ask's pixels, from the
// picture's top-left)
struct OnScreen
{
    quint32 id = 0;
    int place = 0;
    QRectF rect;
    Ground spot;                // where it stands (its Place, its spot)
};

// A Place on the picture (the store's Place number; the box round its grass top, as OnScreen's:
// clamped to the picture)
struct PlaceShown
{
    int place = 0;
    QRectF rect;
};

// What the view shows (published whole each tick)
struct Answer
{
    Status status = Status::Loading;
    int progress = 0;           // 0-100 while the first island loads
    QString error, gl;
    QImage image;               // the latest picture (empty until the first frame)
    QSize pixels;               // the Ask's pixels it was drawn for (its rects are in them)
    std::vector<OnScreen> members;
    std::vector<PlaceShown> places;
    std::vector<quint32> faded; // the faded set the island was given (drawn from this frame on)
    std::vector<quint32> selected;   // the selected set the island holds (its state's)
    std::vector<quint32> poofs;      // the poofs playing (their members; the island's state)
    std::vector<quint32> swap;       // the blue-outlined set the island holds (its state's)
    Ground marker;              // the ground marker as drawn (none: hidden)
    int poofNumber = 0;         // the last poof given to the island (the Ask's number)
    float zoom = 0, zoomMin = 0, zoomMax = 0;   // the camera (duo_island_state's), for the controls
    int layoutNumber = 0;       // the layout drawn
    int pickNumber = 0;         // the last pick answered (the Ask's number)
    qint64 picked = -1;         // the last pick's Pokemon (its store id), -1: none
    int pickedPlace = -1;       // the Place of the ground under it, -1: off the Places
    Ground pickedSpot;          // the free ground nearest the pick's point (the Ask's `moving` left out)
    bool aimed = false;         // `under` answers this tick's aim
    Under under;                // what is under the aim
    std::vector<Ground> autoSpots;   // every Pokemon on an automatic spot: where (duo_island_state's
    std::vector<quint32> autoIds;    // auto), and who: for the page to remember
    int frames = 0;
    double drawMs = 0;
};

struct Link
{
    // `rom`: a share of the cart's lease (MenuHost::cartLease; null: the stand-ins), the Link's own
    explicit Link(DuoRomLease* rom, QString shaderDir) : rom(rom), shaderDir(std::move(shaderDir)) {}
    ~Link();
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;

    // --- set once, before Start() ---
    DuoRomLease* const rom;
    const QString shaderDir;    // the app's shaders/

    QMutex lock;                // everything below
    Ask ask;
    Answer answer;
};

// Make the view for `link` on the GUI thread (from any thread: queued there)
void Start(const std::shared_ptr<Link>& link);
}

#endif
