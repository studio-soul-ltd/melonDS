/*
    Duotone: co-op as the C-Gear, the new look's co-op page and its waits (GPL-3.0, same as melonDS).
    Duotone docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupC/coopgear-*.

    The paint alone, and where things are: Black 2's own C-Gear made wide, a device over the dimmed map
    (Paint), and a small one while a shared battle's white opening waits for the partner (PaintWait).
    CoopGearPage.cpp says what to show; CoopPage.cpp keeps what the page does.

    What can be tapped has a name, the same one for a finger and for the D-pad (Spots):
        the ways      coop.host coop.nearby coop.address coop.create coop.join
        a room        coop.wild coop.roller coop.trainers coop.speed coop.vs coop.copy.wifi coop.copy.tail
                      coop.accept coop.decline
        the keys      coop.key.<sign> coop.paste coop.delete coop.go
        games nearby  coop.game.<row> coop.bar (JOIN: the game picked, for a finger) coop.address
        everywhere    coop.help coop.power (what stands under it: close, back, cancel, leave) coop.close
*/
#ifndef COOPGEARLOOK_H
#define COOPGEARLOOK_H

#include <utility>
#include <vector>

#include "UiCentred.h"
#include "UiPrompts.h"

namespace CoopGearLook
{
enum class Page { Ways, Link, Room, Asked, Code, Address, Games, Help };   // Asked: a room whose other player wants a VS battle
enum class Who { None, Nate, Rosa };   // None: not known, or nobody
enum class Tint { Plain, Soft, Cue, Off, Warn, Set };
enum class Plate { Amber, Blue, Pink, Grey, Green };

struct Run { QString words; Tint tint = Tint::Plain; bool theirs = false; };   // theirs: UiRun's
using Line = std::vector<Run>;
struct Bar { Run title; std::vector<Line> lines; };

struct Player
{
    Who who = Who::None;
    QString name, place;                      // the place: on the map, or what they do instead
    bool there = true;                        // false: an empty cell
};
// The partner's figure: their model on the map says it while they are on foot (231 Nate, 240 Rosa). On a bike
// or on the water it is another, so it is remembered, as long as it is the same partner
struct Figure
{
    QString whose;
    Who who = Who::None;
    void see(const QString& name, int model)
    {
        if (name != whose) *this = {name, Who::None};
        if (model == 231 || model == 240) who = model == 240 ? Who::Rosa : Who::Nate;
    }
};
struct Setting { QString name, title, about, value; Plate plate = Plate::Amber; bool off = false; };   // name: what a tap on it is called
struct Copy { QString name, label, address; bool copied = false; };      // name empty: no address to copy
struct Game { QString name, note; bool open = true; };                   // open: it can be joined

constexpr int PhoneRows = 968;            // the fewest rows a page stands on: the device with 12 over and under it
constexpr int MostGames = 5, CodeLong = 4;
inline constexpr const char* CodeKeys = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   // in the page's order (CoopPage's)
inline constexpr const char* AddressKeys = "1234567890.:";                    // four in a row

struct View
{
    Page page = Page::Ways;
    QString clock;
    int here = 0, of = 2;                     // players in the room; 0: not in one
    int strength = 0;                         // of the connection, 0 to 4
    QString power, close;                     // the words under the two buttons at the right; empty: there is none
    QString lit;                              // the spot the cursor is on, or a finger
    Bar bar;
    QString caption;                          // over the page
    bool warns = false;                       // ... it says what went wrong
    bool relay = false;                       // rooms on a relay can be made and joined
    Player you, other;
    std::vector<Setting> settings;
    std::vector<Copy> copies;                 // this game's addresses
    bool addresses = false;                   // ... are in the bar now, over its one line
    std::vector<Game> games;
    bool joins = false;                       // games nearby: the game picked can be joined, and the bar is its button
    QString typed, go;                        // the code or the address; what the green cell does
    bool goes = false, typing = false, deletes = false;   // the green cell, the keys, DELETE can be used
    int moved = 0;                            // what turns: its step, 0 to Turn - 1
};

constexpr int Steps = 12, Turn = 24;          // the points of a ring; until everything that turns is where it began
constexpr int StepMs = 90;
inline int StepAt(qint64 ms) { return int(ms / StepMs % Turn); }

struct Spot { QString name; QRect at; };
std::vector<Spot> Spots(const View& v);       // everything that can be tapped, in the order the cursor finds them

void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips);

struct Wait { Player you, other; QString line; int moved = 0; };
void PaintWait(UiPage& page, const RomArt& art, const Wait& w);
}

#endif
