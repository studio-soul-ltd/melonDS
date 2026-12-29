/*
    Duotone: the tests of a rarity's shape and word (UiPainter::rarity; part of duotone-uipainter-tests), and what the
    tests of the pages that show one share. GPL-3.0, like melonDS.
*/
#ifndef UIRARITYTESTS_H
#define UIRARITYTESTS_H

#include <functional>
#include <string>

#include <QImage>

#include "UiPainter.h"

using Check = void (*)(bool ok, const std::string& what);

void rarities(Check check);                          // the shapes and the colours
void rarityWords(const RomArt& art, Check check);    // the words, which need the game's letters

// A page drawn with each rarity in turn has it in the ink for the ground it stands on: that colour comes and goes with it
inline void rarityInInk(Check check, const std::string& where, UiInks::RarityOn ground, const std::function<QImage(int rarity)>& page)
{
    constexpr int Least = 60;   // the smallest shape's pixels
    const auto count = [](const QImage& img, QRgb colour) {
        int n = 0;
        for (int y = 0; y < img.height(); y++)
            for (int x = 0; x < img.width(); x++) n += img.pixel(x, y) == colour;
        return n;
    };
    for (int rarity = 0; rarity <= 4; rarity++)
    {
        const QRgb letter = UiInks::Rarity(rarity, ground).letter;
        check(count(page(rarity), letter) >= count(page((rarity + 1) % 5), letter) + Least, where + ": rarity " + std::to_string(rarity) + " is in the ink for its ground");
    }
}

#endif
