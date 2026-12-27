#ifndef KYUREMVIEW_H
#define KYUREMVIEW_H
// Duotone: the save screen's background (2026-11-25, the user's wish: "like PokeMMO's login"):
// the title screen's 3D Black Kyurem, playing its title animation, with a camera that slowly
// circles and pulls back. When a save is picked, startPick() plays the pick: the camera pushes
// in, Kyurem's cry (when the emulator can find it), a white flash, then pickDone().
//
// The model comes from the player's own ROM at build time (tools/kyurem_model.py: archive
// a/1/5/8 entries 446-453, the Black 2 title models, converted to glTF by apicula into
// build/kyurem/): title_b_01.gltf + .bin + PNG textures. Never committed. When the files aren't
// there the save screen draws its own backdrop as before.
//
// glTF used: one mesh of primitives (POSITION, TEXCOORD_0, COLOR_0, JOINTS_0, WEIGHTS_0, indices;
// material = a base colour texture, alpha MASK or opaque, double sided or not), one skin (25
// joints + inverse bind matrices), node TRS and one animation (translation / rotation channels,
// linear). Skinned on the GPU (25 joint matrices); shaders work on desktop OpenGL (2.1 or 3.2
// core) and OpenGL ES (the phone).

// The OpenGL class lives in KyuremView.cpp only (Qt's OpenGL headers can't meet the emulator's
// glad, which the save screen's other includes bring in). It draws off-screen (no OpenGL widget
// in the main window: one there left the emulator's own OpenGL screen white after the pick); the
// save screen sets the size it wants and paints the latest frame itself.
#include <functional>
#include <QImage>
#include <QRectF>
#include <QSize>
#include <QString>

class QObject;
class QPainter;
class QWidget;

namespace Kyurem
{
bool Available(const QString& dir);                        // the converted model is there
QObject* Create(const QString& dir, QWidget* screen);      // the renderer; `screen` is repainted per frame
QObject* Create(const QString& dir, QObject* parent, std::function<void()> drew);   // ... for a screen that isn't a widget (KyuremStage.h)
bool Works(QObject* view);                                 // his model was read and OpenGL draws him
QImage Frame(QObject* view);                               // the latest frame; null: none yet
void SetSize(QObject* view, QSize pixels);                 // the frame's size in device pixels
void Stand(QObject* view);                                 // the camera stays before his face, where the circling starts; he still moves
void Paint(QObject* view, QPainter& p, const QRectF& target);   // the latest frame
// The picture he made as a save was picked, for the pages that come right after (the new-game setup in the new look);
// at most 1280 wide. Null: none was kept in this run (StartPick: keepStill). Any thread
QImage Still();
void StartPick(QObject* view, std::function<void()> done, float cryVolume, bool keepStill);   // the flourish (his cry
                                                           // at cryVolume 0-1), then done()
}

#endif
