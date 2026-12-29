/*
    Duotone: the trainers of the Mega cut-in (MegaTrainers.h).
*/
#include "MegaTrainers.h"

#include <algorithm>
#include <cstring>
#include <iterator>

#include "DuoPaint.h"
#include "GameData.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "PokeSprite.h"

using melonDS::u8;
using melonDS::u32;

namespace
{
// The game's pictures from before a battle with a leader: an archive of tiles and palettes.
const char* const VsPictures = "a/2/6/7";
constexpr int TilesWide = 16, TileBytes = 32;           // 128 x 128 pixels, 4 bits each
constexpr u32 TilesAt = 0x30, ColoursAt = 0x28;         // in an NCGR and an NCLR with one block

constexpr int KeyStoneItem = 639;                       // the first of our own items (Duotone's src/items.json)
constexpr QRect KeyStoneBall(6, 7, 20, 20);             // the ball in its picture

// The redrawn hand, from `x`, `y` of the trimmed picture (y down): F = a finger, which goes over the stone;
// - = gone (the Poke Ball); anything else stays as it is.
struct Hand { int x, y, rows; const char* const* row; };

const char* const NateRows[] = {
    "......FFFF",
    "......FFFFF",
    "......FFFFFFF",
    "......FFFFFFFF",
    "......FFFFFFFF",
    "......F-FFFFFFF",
    "FFFFFF---FFF----",
    "FFFFFF-----------",
    "FFFFFF------------",
    "FFFFFF-------------",
    "FFFFFFF-------------",
    "FFFFFFF-------------",
    "FFFFFF--------------",
    "F--FF----------------",
    ".--------------------",
    ".-------------------FF",
    "..------------------FFF",
    "..------------------FFFF",
    "...----------------FFFFF",
    "...----------------FFFFF",
    "FFFFF-------------FFFF",
    "FFFFFF------------F",
    "FFFFFFFF---------",
    "FFFFFFFF------",
    "FFFFFFFFFF",
    "..FFFFF",
};
constexpr Hand NateHand {70, 32, int(std::size(NateRows)), NateRows};

const char* const RosaRows[] = {
    "......FFFFFFFF",
    ".....FFFFFFFFFF",
    "....FFFFFFFFFFFF",
    "....---FFFFFFFFFFF",
    "...-----FFFFFFFFFF",
    "..------FFFFFFFFFFF",
    ".--------FFF-FFFFFF",
    ".-----------FFFFFFF",
    "----------FFFFFFFFFF",
    "---------FFFFFFFFFFF",
    "---------FFFFFFFFFFF",
    "----------FFF--FFFFF",
    ".--------------FFFFFF",
    ".--------------FFFFFF",
    "..------------FFFFFFF",
    "...----------FFFFFFFFF",
    "....-------FFFFFFFFFFF",
    "......FFFFFFFFFFFFFFFF",
    ".......FFFFFFFFFFFFFFFF",
    "........FFFFFFFFFFFFFFF",
    "..........FFFFFFFFFFFFFFF",
    "...............FFFFFFFFFFF",
    "..............FFFFFFFFFFFFF",
    "..............FFFFFFFFFFFFF",
    "..............FFFFFFFFFFFFF",
    "..............FFFFFFFFFFFFF",
    "..............FFFFFFFFFFFFF",
    "...............FFFFFFFFFFFF",
    "...............FFFFFFFFFFFF",
};
constexpr Hand RosaHand {67, 34, int(std::size(RosaRows)), RosaRows};

struct Trainer { int tiles, palette; QRgb colour; QPointF eyes, hand; const Hand* redrawn; };
const Trainer Nate {47, 72, 0xFFDB1A24, {40, 22}, {81, 16}, &NateHand};
const Trainer Rosa {50, 74, 0xFFF24785, {47, 30}, {75, 18}, &RosaHand};

QImage VsPicture(melonDS::NDS* nds, const Trainer& who)
{
    auto* cart = nds->NDSCartSlot.GetCart();
    u32 size = 0;
    const u8* archive = cart ? PokeSprite::RomFile(cart->GetROM(), cart->GetROMLength(), VsPictures, size) : nullptr;
    if (!archive) return {};
    const std::vector<u8> tiles = PokeSprite::NarcMember(archive, size, who.tiles);
    const std::vector<u8> colours = PokeSprite::NarcMember(archive, size, who.palette);
    if (tiles.size() < TilesAt + TilesWide * TilesWide * TileBytes || colours.size() < ColoursAt + 32) return {};
    QRgb palette[16] = {};
    for (int i = 1; i < 16; i++)
    {
        const int c = colours[ColoursAt + i * 2] | colours[ColoursAt + i * 2 + 1] << 8;
        const auto level = [](int five) { return five << 3 | five >> 2; };
        palette[i] = qRgb(level(c & 31), level(c >> 5 & 31), level(c >> 10 & 31));
    }
    QImage out(TilesWide * 8, TilesWide * 8, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < out.height(); y++)
        for (int x = 0; x < out.width(); x++)
        {
            const u8 two = tiles[TilesAt + (y / 8 * TilesWide + x / 8) * TileBytes + (y % 8 * 8 + x % 8) / 2];
            out.setPixel(x, y, palette[x & 1 ? two >> 4 : two & 15]);
        }
    return PokeSprite::Trim(out);
}

// Moves the fingers of `body` into a picture of their own, as large as the redrawn hand, and takes the Poke Ball out.
QImage TakeFingers(QImage& body, const Hand& hand)
{
    size_t wide = 0;
    for (int row = 0; row < hand.rows; row++) wide = std::max(wide, std::strlen(hand.row[row]));
    QImage fingers(int(wide), hand.rows, body.format());
    fingers.fill(0);
    for (int row = 0; row < hand.rows; row++)
        for (int i = 0; hand.row[row][i]; i++)
        {
            const char what = hand.row[row][i];
            const QPoint at(hand.x + i, hand.y + row);
            if ((what != 'F' && what != '-') || !body.rect().contains(at)) continue;
            if (what == 'F') fingers.setPixel(i, row, body.pixel(at));
            body.setPixel(at, 0);
        }
    return fingers;
}
}  // namespace

MegaCutInPaint::Card MegaTrainers::CardOf(melonDS::NDS* nds, Who who)
{
    MegaCutInPaint::Card card;
    card.stone = GameData::ItemIcon(KeyStoneItem).copy(KeyStoneBall);
    card.colour = PanelStyle::Duo::Violet.rgb();
    if (who != Who::Nate && who != Who::Rosa) return card;   // most foes have no such picture
    const Trainer& trainer = who == Who::Nate ? Nate : Rosa;
    card.colour = trainer.colour;
    card.eyes = trainer.eyes;
    card.hand = trainer.hand;
    card.body = VsPicture(nds, trainer);
    if (card.body.isNull()) return card;
    if (const Hand* hand = trainer.redrawn)
    {
        card.fingers = TakeFingers(card.body, *hand);
        card.fingersAt = {qreal(hand->x), qreal(card.body.height() - hand->y - hand->rows)};
    }
    card.shadow = DuoPaint::Tinted(card.body, QColor(5, 5, 5), 1);
    return card;
}
