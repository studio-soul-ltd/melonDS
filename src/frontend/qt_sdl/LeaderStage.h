/*
    Duotone: the Leader in their Gym, or any other trainer where the player meets them, behind Pick four
    in the new look (GPL-3.0, same as melonDS). Duotone's docs/EMULATOR_BATTLE_UI.md "The place behind the
    team preview".

    Which place stands behind which battle and in which colours its window is (Look), and the film: about a
    second of the Gym alone, then the window slides in while the camera comes to rest, and from there it sways
    slowly for as long as the page stands. The picture itself is PlacePicture's; until it is there, and where it
    can't be had, the page has a drawn ground and the window comes all the same.
*/
#ifndef LEADERSTAGE_H
#define LEADERSTAGE_H

#include <memory>

#include <QImage>
#include <QJsonObject>
#include <QSize>
#include <QString>

#include "OverlayClock.h"
#include "types.h"
#include "UiText.h"

class CartLease;
namespace melonDS { class NDS; }
class IronWorld;
namespace PlacePicture { struct Link; struct Answer; struct Camera; struct Subject; struct Where; }

class LeaderStage
{
public:
    // A battle's colours: the name and the heading over their cards, their levels, and their cards' plate (rim, upper
    // half, lower half); the window's band and ground are shades of the lower half too, or of `frame`
    struct Look
    {
        const char* portrait;    // parts.json's, null without one
        int badge;               // 0-7, -1 none
        UiInk name, heading;
        QRgb level, rim, upper, lower, frame = 0;
        QRgb window() const { return frame ? frame : lower; }
    };
    static const Look& LookOf(unsigned trainer);

    // How the camera finds whom the player battles: their tile, the floor's height there (tiles), how far under the
    // floor it looks (further down = they stand higher in the picture), its angle, and how far from them and how
    // high over the floor it is
    struct Shot
    {
        float x = 0, z = 0, floor = 0;
        float down = -1.5f, fov = 45, phoneLift = 0, phoneFov = 45;
        float away = 13.4f, up = 4.6f;
    };

    explicit LeaderStage(const OverlayClock& c) : clock(c) {}
    ~LeaderStage() { close(); }
    // Emulator thread, when the preview comes up: starts the film, and reading the place. A Leader has their Gym;
    // for anyone else it is where the player stands (`playerState`: RouteDex::playerState; 0: no place).
    // `visitor`: another player's overworld model, who is met in the trainer's stead; -1 none
    // `world`: the player's world effects, which the place has too; null: none
    void open(CartLease* cart, melonDS::NDS* nds, melonDS::u32 playerState, unsigned trainer, int visitor, const QString& shaderDir, IronWorld* world);
    void close();

    bool moving() const { return opened; }   // (the sway never ends)
    // The window has arrived: before that nothing on it can be chosen
    bool settled() const { return !opened || seconds() >= WindowAt + WindowFor; }
    // The camera has come to rest too (from then on it only sways)
    bool rested() const { return !opened || seconds() >= Rest; }
    // How far the window still is from its place, 1 (below the screen) .. 0
    qreal away() const;
    // The Gym for a window of this many device pixels; empty: not there (yet). ask: false for a picture of
    // another size (a recording), which takes what the window has
    QImage picture(QSize pixels, bool phone, bool ask);
    QJsonObject state() const;

private:
    static constexpr double WindowAt = 1.3, WindowFor = 0.7, Rest = 2.5;   // seconds into the film
    static constexpr int WaitMs = 2500;                        // the film doesn't wait longer for the place
    double seconds() const;
    PlacePicture::Answer answer() const;
    PlacePicture::Camera camera(bool phone, double at) const;

    std::shared_ptr<PlacePicture::Link> link;
    Shot shot;
    bool aimed = false;              // `shot` is known (a meeting's only once its place is read)
    bool opened = false;
    OverlayClock::Timer clock;       // (a video's film runs at the game's speed)
    mutable qint64 startedMs = -1;   // the film's start on `clock`; -1: it waits for the place
};

#endif
