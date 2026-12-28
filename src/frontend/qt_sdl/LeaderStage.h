/*
    Duotone: the Leader in their Gym, behind Pick four in the new look (GPL-3.0, same as melonDS). Duotone's
    docs/EMULATOR_BATTLE_UI.md "The place behind the team preview".

    Which place stands behind which battle and in which colours its window is (Look), and the film: about a
    second of the Gym alone, then the window slides in while the camera comes to rest, and from there it sways
    slowly for as long as the page stands. The picture itself is PlacePicture's; until it is there, and where it
    can't be had, the page has a drawn ground and the window comes all the same.
*/
#ifndef LEADERSTAGE_H
#define LEADERSTAGE_H

#include <memory>

#include <QElapsedTimer>
#include <QImage>
#include <QJsonObject>
#include <QSize>
#include <QString>

#include "UiText.h"

class CartLease;
namespace melonDS { class NDS; }
namespace PlacePicture { struct Link; struct Answer; struct Camera; }

class LeaderStage
{
public:
    // A battle's colours: the name and the heading over their cards, their levels, and their cards' plate (rim, upper
    // half, lower half), which the window's own ground is a dark shade of
    struct Look
    {
        const char* portrait;    // parts.json's, null without one
        int badge;               // 0-7, -1 none
        UiInk name, heading;
        QRgb level, rim, upper, lower;
    };
    static const Look& LookOf(unsigned trainer);

    ~LeaderStage() { close(); }
    // Emulator thread, when the preview comes up: starts the film, and reading the place if there is one
    void open(CartLease* cart, melonDS::NDS* nds, unsigned trainer, const QString& shaderDir);
    void close();

    bool moving() const { return opened; }   // (the sway never ends)
    // The window has arrived: before that nothing on it can be chosen
    bool settled() const { return !opened || seconds() >= WindowAt + WindowFor; }
    // How far the window still is from its place, 1 (below the screen) .. 0
    qreal away() const;
    // The Gym for a window of this many device pixels; empty: not there (yet). ask: false for a picture of
    // another size (a recording), which takes what the window has
    QImage picture(QSize pixels, bool phone, bool ask);
    QJsonObject state() const;

private:
    static constexpr double WindowAt = 1.3, WindowFor = 0.7;   // seconds into the film
    static constexpr int WaitMs = 2500;                        // the film doesn't wait longer for the place
    double seconds() const;
    PlacePicture::Answer answer() const;
    PlacePicture::Camera camera(bool phone, double at) const;

    std::shared_ptr<PlacePicture::Link> link;
    unsigned trainer = 0;
    bool opened = false;
    QElapsedTimer clock;
    mutable qint64 startedMs = -1;   // the film's start on `clock`; -1: it waits for the place
};

#endif
