/*
    Duotone: a paint kept as a list of drawing steps, played onto a painter later (GPL-3.0, same as
    melonDS). Duotone docs/EMULATOR_UI.md "Painting off the lock"; card oufl5ya0.

    Why: the App shell's paint reads the screens' state, which the emulator thread changes every
    frame under the shell's lock (AppShell::mutex). Painting the window under that lock on the GUI
    thread (Android's OpenGL view, a desktop window without OpenGL) made the emulator wait for the
    whole paint: on a phone the battle panel's paint (text, glows, shapes through the OpenGL paint
    engine) took a fifth of the emulator thread's time in fast forward (2026-12-21). With a
    PaintRecord the shell paints under the lock into the record, which only notes each step (the
    shapes, pens, pictures and words, as Qt's shared values: a copy is a reference count, no
    pixels), then lets go of the lock and plays the record onto the window's painter: the
    rasterising, the costly part, runs while the emulator runs.

    What a record keeps (one step per call QPainter makes to its paint engine; QPaintEngine):
      - the state: transform, clip (region / path, its operation, on / off), pen, brush, brush
        origin, background, render hints, opacity, composition mode;
      - the drawing: rects, lines, points, polygons, ellipses, paths, pixmaps, tiled pixmaps,
        images, and text as its words and font at their baseline (QPainter has laid them out
        already: each run of one font is a step; played back, the same words in the same font
        at the same place lay out the same).
    Played back through the target painter's own API, so the target's engine (raster, OpenGL)
    draws exactly what it would have been asked to draw directly (tests/PaintRecordTests.cpp: a
    record played back gives the same pixels as painting directly, at pixel ratios 1, 2 and
    2.625).

    The record's painter stands in for the target's: the same device size, dots per inch and pixel
    ratio (a screen that sizes a layer from p.device() gets the same layer), and begin() starts it
    with the target painter's transform, clip, pen, brush, font, hints, opacity and composition
    mode, so a paint that sets an absolute transform (p.setWorldTransform) lands where it would.

    Not kept (nothing in the App screens uses them; tests/PaintRecordTests.cpp would show it):
    justified text (Qt::TextJustificationForced), glyph runs (QPainter::drawGlyphRun: no words to
    keep), raw OpenGL (beginNativePainting), reading back the device's pixels. And of the
    target painter (no target has these today: the window's paint, Android's view, gui_paints):
      - its view transform (setViewport / setWindow): the recorded transforms already have it, so
        replay would apply it twice; begin() asserts the target has none;
      - a rect clip as a rect: QPainter gives its clip back only as a path or region, so begin()
        carries it as a path; at a fractional scale with antialiasing that edge may differ from
        the target's own by a pixel row (dropping it instead would turn a screen's IntersectClip
        into a ReplaceClip, which is worse).

    Threads: a record is one thread's at a time (the shell keeps one for the window's paint, made
    and played on the GUI thread). The values it holds are Qt's implicitly shared ones, copied
    under the shell's lock; Qt's rule for those (copies may be used on other threads, each copy on
    one) makes playing them without the lock safe: a screen that changes its own image or path
    later gets its own copy (copy on write) and the record keeps the one it was given.

    Memory: the steps and their points live in vectors kept from paint to paint (clear() keeps
    their room), so a paint like the last one allocates almost nothing for the record itself.
*/
#ifndef PAINTRECORD_H
#define PAINTRECORD_H

#include <memory>
#include <vector>

#include <QBrush>
#include <QFont>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QRegion>
#include <QString>
#include <QTransform>

class PaintRecord
{
public:
    PaintRecord();
    ~PaintRecord();
    PaintRecord(const PaintRecord&) = delete;
    PaintRecord& operator=(const PaintRecord&) = delete;

    // Starts a new record laid out as `target` paints now (its device, transform, clip, pen,
    // brush, font, hints, opacity, composition mode) and returns the painter to paint it with.
    // Whatever the last record held is dropped. `target` must be active.
    QPainter& begin(const QPainter& target);
    // Ends the record (the painter from begin() is no longer active).
    void end();
    // Plays the record onto `target`: the painter begin() copied, in the same state as then.
    // target's state (transform, clip ...) is put back afterwards.
    void replay(QPainter& target) const;
    // Drops the record's steps and the values they hold (the vectors keep their room).
    void clear();

    int steps() const { return int(ops.size()); }

private:
    // One step.
    enum class Kind : unsigned char
    {
        Transform, ClipEnabled, ClipRegion, ClipPath, Pen, Brush, BrushOrigin, Background, Hints,
        Opacity, Composition,
        Rects, Lines, Points, Polygon, Ellipse, Path, Pixmap, TiledPixmap, Image, Text
    };
    struct Op
    {
        Kind kind;
        bool ints = false;   // the int overload was called (QRect / QLine / QPoint: drawn on its own rules)
        int mode = 0;        // polygon mode, clip operation, background mode, hints, composition, image flags, on / off, text flags
        int at = 0, n = 0;   // the first of its points / values (in the vector of its kind), and how many
        qreal value = 0;     // opacity
        QRectF r, sr;        // target / source rects (pixmaps, images); the ellipse's rect
        QPointF pt;          // brush origin, the tiled pixmap's offset, the text's baseline
    };

    class Device;
    class Engine;

    std::unique_ptr<Device> device;
    std::unique_ptr<QPainter> painter;
    std::vector<Op> ops;
    // what the steps hold, by kind (Op::at / Op::n point into them)
    std::vector<QPointF> points;   // rects (top left, size), lines (two ends), points, polygons
    std::vector<QTransform> transforms;
    std::vector<QRegion> regions;
    std::vector<QPainterPath> paths;   // drawn paths and clip paths
    std::vector<QPen> pens;
    std::vector<QBrush> brushes;   // brushes and backgrounds
    std::vector<QPixmap> pixmaps;
    std::vector<QImage> images;
    std::vector<QString> texts;
    std::vector<QFont> fonts;
    // replay's room for an int polygon's points (kept from paint to paint: no allocation per step)
    mutable std::vector<QPoint> intPoints;
    qreal ratio = 1;   // the device's pixel ratio (the engine's transform has it; the target's painter adds its own)
};

// How two pictures of one size differ (tests: control paint_check, tests/PaintRecordTests.cpp):
// the pixels that aren't the same, and the largest difference of one channel. -1, -1: not the
// same size.
struct ImageDiff
{
    int pixels = 0, worst = 0;
    static ImageDiff Of(const QImage& a, const QImage& b);
};

#endif
