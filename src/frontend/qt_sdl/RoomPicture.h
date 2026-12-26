/*
    Duotone: the dressing room's picture, drawn off-screen (GPL-3.0, same as melonDS). Duotone's
    docs/DRESS_UP.md "The room".

    The room is built from the ROM the emulator holds and drawn by the engine library (duo_room_*,
    engine/capi/include/duo_engine.h). This file is the GL side, an off-screen view as the island's
    (IslandView.h: the page and the view share one Link). Nothing in the room moves but the camera,
    so a picture is drawn only when the camera or the size changed: at the view's own sharpness while
    the page says it moves, and one finer when it has come to rest. A page that stands still costs no GL.

    Reading and lighting the room takes about a second: a page keeps what was built (Built) for its next
    visit, as long as the same cart is in.

    The Pokemon isn't in it: the page draws it over the picture, at the places the Answer says.
*/
#ifndef ROOMPICTURE_H
#define ROOMPICTURE_H

#include <memory>

#include <QImage>
#include <QMutex>
#include <QPointF>
#include <QPolygonF>
#include <QSize>
#include <QString>

struct DuoRomLease;
struct DuoRoom;

namespace RoomPicture
{
enum class Status { Loading, Ready, Failed };
const char* Name(Status s);

// What the page wants to see
struct Ask
{
    QSize pixels;           // device pixels; empty = nothing painted yet
    QPointF feet;           // where the Pokemon stands, in shares of the picture
    float zoom = 1;
    float turned = 0;       // 0 = from the front .. 1 = from the back
    bool moving = false;    // it turns, or the window's size is being dragged: more pictures follow at once
    bool stop = false;      // the view frees its GL side and deletes itself

    bool sameView(const Ask& o) const { return pixels == o.pixels && feet == o.feet && zoom == o.zoom && turned == o.turned; }
};

// What the view shows: a picture and where things are in it, which belong together
struct Answer
{
    Status status = Status::Loading;
    QString error, gl;
    QImage image;           // empty until the first one
    QPointF feet;           // in shares of the picture, as the glass
    QPolygonF glass;        // the mirror's: top left, top right, bottom right, bottom left
    QPointF mirroredFeet;   // where it stands in the mirror
    qreal mirroredSize = 0; // how big it is there: 1 = as big as on the stage
    float turned = 0;
    int pictures = 0;       // drawn so far: moves on with each new one
    int finest = 0;         // ... of these, as fine as one at rest is
    QSize drawn;            // the last one's size as OpenGL drew it
    double drawMs = 0;      // the last one's: drawing and reading it back
};

// The room of one cart, read and lit once. Only the views touch what is in it, on the GUI thread, one at a time.
struct Built
{
    // `rom`: a share of the cart's lease (MenuHost::cartLease), its own from now on
    explicit Built(DuoRomLease* rom) : rom(rom) {}
    ~Built();   // any thread: the last view has let go of it
    Built(const Built&) = delete;
    Built& operator=(const Built&) = delete;

    DuoRomLease* const rom;
    DuoRoom* room = nullptr;        // loading or loaded, once a view asked for it
    const void* user = nullptr;     // the view that draws it now
};

struct Link
{
    Link(std::shared_ptr<Built> built, QString shaderDir) : built(std::move(built)), shaderDir(std::move(shaderDir)) {}

    const std::shared_ptr<Built> built;
    const QString shaderDir;

    QMutex lock;            // everything below
    Ask ask;
    Answer answer;
};

// Makes the view for `link` on the GUI thread (from any thread: queued there)
void Start(const std::shared_ptr<Link>& link);
}

#endif
