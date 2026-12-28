/*
    Duotone: a place of the game's, drawn off-screen behind a page (GPL-3.0, same as melonDS). Duotone's
    docs/EMULATOR_BATTLE_UI.md "The place behind the team preview".

    The place is built from the ROM the emulator holds and drawn by the engine library (duo_place_*,
    engine/capi/include/duo_engine.h). This file is the GL side, an off-screen view as the dressing room's
    (RoomPicture.h): the page and the view share one Link. The page says where the camera is; a new
    picture is drawn whenever that or the size has changed.
*/
#ifndef PLACEPICTURE_H
#define PLACEPICTURE_H

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include <QImage>
#include <QMutex>
#include <QSize>
#include <QString>

struct DuoRomLease;
struct DuoPlace;
struct PlaceLook;

namespace PlacePicture
{
enum class Status { Loading, Ready, Failed };
const char* Name(Status s);

// The player's moment before a battle (duo_engine.h, DuoPlaceMeeting)
struct Meeting
{
    int x = 0, z = 0, facing = 0;        // their tile; 0 up, 1 down, 2 left, 3 right
    int trainer = 0, visitor = -1;       // visitor: another player's overworld model
    int hour = 12;
};

// Whom they face, and from where a camera sees them (duo_engine.h, DuoPlaceSubject)
struct Subject
{
    float x = 0, z = 0, floor = 0, away = 0, up = 0;
    bool somebody = false;
};

// Which place, and when: what duo_place_load is asked for
struct Where
{
    int zone = 0, season = 0;
    QByteArray light;                    // outside: the sky; empty in a room
    std::vector<quint16> flags;          // the story flags that are set
    std::optional<Meeting> meeting = {}; // the map round the player instead of the zone alone (its hour is the light)
    std::shared_ptr<const PlaceLook> world = {};  // the player's world effects (PlaceWorld.h); none: as it is drawn
};

// In tiles: east, up, south; the view across the height in degrees
struct Camera
{
    std::array<float, 3> eye{}, look{};
    float fov = 45;
    bool operator==(const Camera& o) const { return eye == o.eye && look == o.look && fov == o.fov; }
};

// What the page wants to see
struct Ask
{
    QSize pixels;           // device pixels; empty = nothing painted yet, or no camera yet
    Camera camera;
    std::array<float, 3> about{};   // whom it is on: their feet, in tiles
    double finest = 1;      // how much finer than that it may be drawn at first (PlaceSize.h)
    float seconds = 0;      // since the place appeared: its people and signs move by it
    bool rested = false;    // the camera is there: from now on the picture's size stays (PlaceSize.h)
    bool stop = false;      // the view frees everything and deletes itself
};

// What the view shows
struct Answer
{
    Status status = Status::Loading;
    QString error, gl;
    bool effects = false;   // the last picture has the player's world effects
    QString effectsError;   // why it hasn't, though it was asked for
    std::optional<Subject> subject;   // a meeting's, once it is read (before the first picture: the camera needs it)
    QImage image;           // empty until the first one
    int pictures = 0;       // drawn so far
    QSize drawn;            // the last one's size as OpenGL drew it
    double finer = 1;       // how much finer than the window that was
    // What the last one cost the GUI thread, and its parts: the draw calls made, and bringing it into main memory.
    // While the size is being found the graphics chip is waited for as well: chipMs, from the last such picture
    double drawMs = 0, callsMs = 0, chipMs = 0, readMs = 0;
    double judgedMs = 0;    // the median that settled the size; 0: not judged yet
    int later = 0;          // pictures taken a tick later, without waiting (LaterPicture.h)
};

struct Link
{
    // `rom`: a share of the cart's lease (CartLease::share), the link's own from now on
    Link(DuoRomLease* rom, QString shaderDir, Where where) : rom(rom), shaderDir(std::move(shaderDir)), where(std::move(where)) {}
    ~Link();   // any thread
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;

    DuoRomLease* const rom;
    const QString shaderDir;
    const Where where;

    QMutex lock;            // everything below
    Ask ask;
    Answer answer;
};

// Makes the view for `link` on the GUI thread (from any thread: queued there)
void Start(const std::shared_ptr<Link>& link);
}

#endif
