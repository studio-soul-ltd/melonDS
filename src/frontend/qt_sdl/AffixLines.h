/*
    Duotone: what a screen says of a Pokemon's affixes (GPL-3.0, same as melonDS). Duotone's
    docs/MENUS.md "The affixes' grades and numbers".

    Normally "the Swift" with its plain text; in numbers "the Swift II" with this Pokemon's own
    figures and what its EVs add. The logic only: which words, whether the player asks for the numbers
    (the key held, or the affix itself held or clicked), and the line that says how to. Every screen
    with affixes asks here and only draws. No drawing, no window, no game: a screen gets its lines
    from AffixRead.h. Unit tests: tests/AffixLinesTests.cpp.
*/
#ifndef AFFIXLINES_H
#define AFFIXLINES_H

#include <functional>
#include <optional>
#include <vector>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "KeyBindings.h"

class PadPictures;

namespace AffixLines
{
// An affix as a screen draws it now
struct Shown
{
    QString name, text;
    QString split;             // "15% + 2.5% from Speed EVs", under the text; often empty
    bool numbers = false;
    bool operator==(const Shown& o) const { return name == o.name && text == o.text && split == o.split && numbers == o.numbers; }
};

struct Line
{
    int id = 0;
    bool prefix = true;
    QString weight;                        // "common", "uncommon", "rare"
    Shown plain, numbered;                 // (numbered.name empty: this one's numbers aren't the player's to see)
    int grade = 0, grades = 0;
    std::vector<int> evStats;              // the stats whose EVs make it stronger (0-5, the game's order)
    QString now, most;                     // what they move: with its EVs, with full EVs; empty: they move nothing

    const Shown& shown(bool numbers) const { return numbers && !numbered.name.isEmpty() ? numbered : plain; }
    bool fedBy(int stat) const;
};

// The words an id has without its grade (battle_data.tsv's A lines); none: an id the tables don't have
struct Words { bool prefix = true; QString weight, name, text; };
using Lookup = std::function<std::optional<Words>(int id)>;

// The engine's duo_mon_affix_strengths, in the record's order. `type`: the Veteran's, for "%type%"
std::vector<Line> Read(const QByteArray& strengths, const Lookup& words, const QString& type);
// A battle's affix view of one Pokemon: names and, for the player's own side, `numbers` beside them
using LookupName = std::function<std::optional<Words>(const QString& shown)>;
std::vector<Line> ReadView(const QJsonArray& names, const QJsonArray& numbers, const LookupName& words);

// The EVs page's line under a stat: "The Swift: 17.5% now, 20% at most"; one per affix the stat
// feeds. The affix `by` changes the stat itself, as `adds` says ("▲ +9 from the Swift"): it comes first and
// is named once ("▲ +9 from the Swift · 15% now, 20% at most")
QStringList EvLines(const std::vector<Line>& lines, int stat, int by = 0, const QString& adds = QString());

// --- does the player ask for the numbers -------------------------------------------------------

qint64 NowMs();                            // for press and release: real time, not a screen's clock

// One screen's: `held` is the key's (or the controller's button), all affixes at once. An affix held
// with a finger or the mouse shows its own at once; a short press leaves them open until the next.
class Asked
{
public:
    static constexpr int TapMs = 350;      // let go sooner: a click, which stays

    void setHeld(bool on) { held = on; }
    void press(int affix, qint64 nowMs) { pressed = affix; pressedAt = nowMs; }
    void release(qint64 nowMs);
    void cancel() { pressed = -1; }        // the touch became something else (a drag, a scroll)
    void reset() { open = pressed = -1; }  // another Pokemon, the screen closed
    void toggle(int affix) { open = open == affix ? -1 : affix; }

    bool numbers(int affix) const { return held || (affix >= 0 && (affix == pressed || affix == open)); }
    bool keyHeld() const { return held; }
    int pressedOn() const { return pressed; }
    int openOn() const { return open; }
    // (a screen redraws when this changes)
    int seen() const { return (held ? 1 : 0) | (pressed + 1) << 1 | (open + 1) << 12; }

private:
    bool held = false;
    int pressed = -1, open = -1;
    qint64 pressedAt = 0;
};

// --- how to ask --------------------------------------------------------------------------------

// The shell's word to every screen, each frame: is the key held, and which one is it
struct Key
{
    bool held = false, phone = false;
    KeyBindings::Hint hint;
    const PadPictures* pads = nullptr;     // the buttons' pictures (AffixHelp.h draws them)
    bool operator==(const Key& o) const
    {
        return held == o.held && phone == o.phone && pads == o.pads && hint.device == o.hint.device && hint.style == o.hint.style
            && hint.name == o.hint.name;
    }
    bool operator!=(const Key& o) const { return !(*this == o); }
};

// The small line: a button's pictures or its name, then words
struct Help
{
    std::vector<const char*> pictures;     // PadPictures; none: `words` says all of it
    KeyBindings::PadStyle style = KeyBindings::PadStyle::Xbox;
    QString words;                         // beside the pictures "Numbers", else "Shift: numbers"
    QString full;                          // all in words, for a screen without the pictures
};
// `what`: what a finger is held on where there are no keys ("an affix", "a Pokémon"); `shows`: what comes up
Help HelpFor(const Key& key, const QString& what, const QString& shows = "numbers");

QJsonObject Json(const Shown& s);
}

#endif
