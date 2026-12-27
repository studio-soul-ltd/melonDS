/*
    Duotone: Nate and Rosa as the game draws them, for the pages before the game (GPL-3.0, same as melonDS):
    their whole pictures from Juniper's introduction and their map sprites running towards you. Read from
    the player's ROM, never shipped.
*/
#ifndef PLAYERART_H
#define PLAYERART_H

#include <vector>

#include <QImage>

class PokeSprite;

struct PlayerArt
{
    QImage whole[2];                // Nate, Rosa; cut to what is drawn. Null: not in this ROM
    std::vector<QImage> runs[2];    // a step, passing, the other step, passing; each for StepMs. Empty: not in this ROM
    static constexpr int StepMs = 100;

    QImage standing(int who) const { return runs[who].empty() ? QImage() : runs[who][1]; }
    static PlayerArt Read(const PokeSprite& rom);
    static std::vector<QImage> Runs(const PokeSprite& rom, int who);
    // ... standing still, towards you, cut to what is drawn; Hugh too. Null: not in this ROM
    enum Who { Nate, Rosa, Hugh };
    static QImage Stands(const PokeSprite& rom, Who who);
};

#endif
