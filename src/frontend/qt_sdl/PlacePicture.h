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
#include <vector>

#include <QImage>
#include <QMutex>
#include <QSize>
#include <QString>

struct DuoRomLease;
struct DuoPlace;

namespace PlacePicture
{
enum class Status { Loading, Ready, Failed };
const char* Name(Status s);

// Which place, and when: what duo_place_load is asked for
struct Where
{
    int zone = 0, season = 0;
    QByteArray light;                    // outside: the sky; empty in a room
    std::vector<quint16> flags;          // the story flags that are set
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
    QSize pixels;           // device pixels; empty = nothing painted yet
    Camera camera;
    float seconds = 0;      // since the place appeared: its people and signs move by it
    bool stop = false;      // the view frees everything and deletes itself
};

// What the view shows
struct Answer
{
    Status status = Status::Loading;
    QString error, gl;
    QImage image;           // empty until the first one
    int pictures = 0;       // drawn so far
    QSize drawn;            // the last one's size as OpenGL drew it
    double drawMs = 0;      // the last one's: drawing and reading it back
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
