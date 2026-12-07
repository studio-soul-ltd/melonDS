/*
    Duotone: who made each battle sprite, shown in the game (GPL-3.0, same as melonDS).

    The lead (2026-12-02): pressing and holding a Pokemon's sprite credits its artists right there,
    and the credits also show on the Pokedex and in Settings. Our fan-made sprites (#650-721 and 107
    forms, from the X/Y Sprite Project) carry their artists; the game's own (#1-649 and their old
    forms, read from the player's Black 2) say "Original game sprite", no names.

    Data: battle_data.tsv's V lines (tools/sprite_credits.py makes src/sprite_credits.tsv from
    docs/legal/sprite_credits.csv; tools/gen_battle_data.py and engine/ondevice add it as it is):
      V species form side(front|back) kind(animated|still) artists animators shiny-colours
        confidence reviewers earlier form-name
    names "; "-separated. kind still = a still picture our idle motion moves (tools/idle_motion.py).

    Where it shows:
    - the summary card's sprite (AffixScreens): hold >= HoldMs (a tap keeps its hop / flip / cry),
      or hold Y; the side shown (front / back after a flip), shiny when it is;
    - the sideways battle screen (BattlePanel): hold a battle sprite while choosing (front for a
      foe, back for ours); the hit areas = the sprites' screen boxes (BattlePanel::spriteBoxes);
    - Settings, More -> Credits: everything (PageLines), with tools/release/credits.json's credits.
    Both hold cards follow Settings, Game "Hold a sprite to see its artists" (Duotone.SpriteCredits,
    default on); the Credits page always shows. The card goes on release, a tap elsewhere or B.

    Threads: Load() once from either thread (guarded); the rest reads the loaded tables (paint on
    the GUI thread, under the battle panel's mutex).
*/
#ifndef SPRITECREDITS_H
#define SPRITECREDITS_H

#include <QPainter>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <string>
#include <vector>

namespace SpriteCredits
{
// how long a press must be held before the card shows (a shorter one is a tap)
constexpr int HoldMs = 400;

struct Side
{
    bool animated = false;
    QString artists, animators, shiny, confidence, reviewers, earlier, formName;   // names "; "-separated
};

// battle_data.tsv's V (credits) lines, from the game data reader (GameData.h, opened on romDir);
// read again when its tables change
void Load(const std::string& romDir);
// one side's credits; null = not one of ours (the game's own sprite)
const Side* Find(int species, int form, bool back);

// Every Pokemon / form with a credit, by number (the Credits & licences page's list: MenuCredits.cpp)
struct Entry { int species = 0, form = 0; QString name, formName; };
std::vector<Entry> Entries();

// Settings, Game "Hold a sprite to see its artists" (Duotone.SpriteCredits; BattlePanel keeps it)
bool& HoldEnabled();

// What a hold card says for the side shown.
struct Card
{
    QString title, subtitle;
    QStringList lines;      // "Sprite by ...", "Animation by ...", "Shiny colours by ..."
    QStringList notes;      // dim: the project, where the full credits are
    bool ours = false;      // a fan-made sprite (false: the game's own)
};
Card CardFor(int species, int form, bool back, bool shiny, bool egg);
// One line for a Pokedex entry ("Sprite by N-Kin · animation by Ayanocloud (likely)"; the game's
// own: "Original game sprite")
QString PokedexLine(int species, int form);
// "A", "A and B", "A, B and C" from "A; B; C"
QString Names(const QString& semicolonList);

// The card beside `anchor` (window pixels: the sprite), inside `bounds`; unit = one 1024 x 576
// canvas unit in window pixels; rosa = the player's colours (MenuStyle::ForPlayer).
void PaintCard(QPainter& p, const QRectF& anchor, const QRectF& bounds, const Card& c, qreal unit, bool rosa);

// The Credits page (Settings, More): kind 0 = section heading, 1 = a Pokemon's name, 2 = text,
// 3 = dim text. Sprite credits by Pokemon, the people A-Z, then tools/release/credits.json's
// sections (found next to the ROM, a folder up, or the repo's tools/release in a developer's tree).
struct PageLine { int kind = 2; QString text; };
const std::vector<PageLine>& PageLines(const std::string& romDir);
// Paints the page's lines into `r` scrolled by `scroll` (pixels); returns the content's height.
qreal PaintPage(QPainter& p, const QRectF& r, qreal scroll, qreal unit, bool rosa, const std::string& romDir);
}

#endif
