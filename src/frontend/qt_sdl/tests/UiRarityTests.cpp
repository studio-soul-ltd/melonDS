/*
    Duotone: the tests of a rarity's shape and word (see UiRarityTests.h). GPL-3.0, like melonDS.
*/
#include "UiRarityTests.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>

#include "RomArt.h"

namespace
{
using UiInks::RarityOn;

QImage drawn(QSize size, const std::function<void(UiPainter&)>& draw, const RomArt& art)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(0);
    QPainter p(&img);
    UiPainter ui(p, art, false);
    draw(ui);
    return img;
}

void shapes(Check check)
{
    const RomArt noRom("/no/such.nds");
    std::vector<QImage> seen;
    for (int rarity = 0; rarity <= 4; rarity++)
    {
        int wide = 0;
        QImage img = drawn(QSize(60, 24), [&](UiPainter& ui) { wide = ui.rarity(QRect(0, 0, 60, 24), rarity, QString()); }, noRom);
        const QRgb letter = UiInks::Rarity(rarity).letter;
        int own = 0;
        for (int y = 0; y < img.height(); y++)
            for (int x = 0; x < img.width(); x++)
            {
                own += img.pixel(x, y) == letter;
                img.setPixel(x, y, img.pixel(x, y) == letter ? 0xFFFFFFFF : 0);
            }
        check(wide == (rarity ? 36 : 24) && own > 60, "a rarity's shape and the gap to its word: " + std::to_string(rarity));
        check(std::find(seen.begin(), seen.end(), img) == seen.end(), "it tells apart from the others without its colour: " + std::to_string(rarity));
        seen.push_back(img);
        const QImage right = drawn(QSize(60, 24), [&](UiPainter& ui) { ui.rarity(QRect(0, 0, 60, 24), rarity, QString(), UiPainter::Right); }, noRom);
        check(!right.pixel(60 - wide - 1, 12) && right.pixel(60 - wide + 6, 12) == letter, "against the right edge: " + std::to_string(rarity));
    }
}

// A colour's lightness as WCAG has it, and how far two stand apart (1: the same)
double lightness(QRgb c)
{
    const auto one = [](int v) { return v <= 10 ? v / 255.0 / 12.92 : std::pow((v / 255.0 + 0.055) / 1.055, 2.4); };
    return 0.2126 * one(qRed(c)) + 0.7152 * one(qGreen(c)) + 0.0722 * one(qBlue(c));
}
double apart(QRgb a, QRgb b)
{
    const double x = lightness(a), y = lightness(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

// Its word and shape can be read on what they stand on (on the grey, and on a picked card, the shadow helps)
void colours(Check check)
{
    const auto card = [](UiState s, bool rosa) { return UiColours::CardOf(s, rosa).top; };
    struct Ground { const char* name; RarityOn on; QRgb colour; double least, shadow; };
    for (const Ground& g : {Ground{"a card", RarityOn::Dark, card(UiState::Plain, false), 3.8, 1}, {"Nate's picked card", RarityOn::Dark, card(UiState::Picked, false), 2.7, 6}, {"Rosa's picked card", RarityOn::Dark, card(UiState::Picked, true), 2.2, 6},
                            {"paper", RarityOn::Paper, UiGround::Paper().base, 4.3, 1}, {"the grey band", RarityOn::Band, UiColours::Band, 2.4, 7}})
        for (int rarity = 0; rarity <= 4; rarity++)
        {
            const UiInk ink = UiInks::Rarity(rarity, g.on);
            const std::string what = "rarity " + std::to_string(rarity) + " on " + g.name;
            check(apart(ink.letter, g.colour) >= g.least, what + " stands out: " + std::to_string(apart(ink.letter, g.colour)));
            check(apart(ink.letter, ink.shadow) >= g.shadow, what + ": from its shadow too: " + std::to_string(apart(ink.letter, ink.shadow)));
        }
}
}

void rarities(Check check)
{
    shapes(check);
    colours(check);
}

void rarityWords(const RomArt& art, Check check)
{
    const auto mistakes = [&] { return int(art.report()["mistakes"].toArray().size()); };
    const auto into = [&](int wide, const QString& word) {
        int is = 0;
        drawn(QSize(400, 30), [&](UiPainter& ui) { is = ui.rarity(QRect(0, 0, wide, 30), 4, word, UiPainter::Left, RarityOn::Dark, UiType::Note); }, art);
        return is;
    };
    const int before = mistakes(), wide = into(400, "Legendary");
    into(wide, "Legendary");
    into(20, QString());   // (the battle's: only the shape, in a place without room for the gap)
    check(mistakes() == before, "a word with its room, and a shape alone, are no mistake");
    into(wide - 10, "Legendary");
#ifdef IRON_RELEASE
    check(mistakes() == before, "a player's build says nothing");
#else
    check(mistakes() == before + 1, "a rarity wider than its place is said");
#endif
}
