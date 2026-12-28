/*
    Duotone: what stands on the paper beside the party (GPL-3.0, same as melonDS): what an item will do to a
    Pokemon, what it did, a Pokemon's affixes in numbers. Only the words, part by part from the top; the
    party's new look lays them out (MenuPartyLook.h). A MonUse tells its own (MonUse.h).
*/
#ifndef MONPAPER_H
#define MONPAPER_H

#include <vector>

#include <QString>

struct PaperPart
{
    enum class Kind { Who, Section, Affix, Words, Number } kind = Kind::Words;
    // Plain; an affix before or behind the name; what is gone; why it can't be; what there is now
    enum class Tone { Plain, Prefix, Suffix, Gone, Alarm, Now } tone = Tone::Plain;
    QString words;        // Who: a Pokemon's name; Section: its heading; Affix: its name; Number: what is counted
    QString behind;       // Affix: after its name, "stays."
    QString subtitle, text, split;   // Affix: the line under its name, what it does, and where that comes from
    QString now, then;    // Who: its rarity; Number: how many. then: what becomes of it (empty: nothing does)
    bool beside = false;  // Affix: its subtitle stands after its name (MenuPartyLook.cpp, where a line of its own has no room)
    int affix = -1;       // Affix: which of those whose numbers can be asked for; -1: none

    static PaperPart Who(const QString& name, const QString& rarity = {}, const QString& then = {}) { return Of(Kind::Who, name, Tone::Plain, rarity, then); }
    static PaperPart Section(const QString& heading, Tone tone) { return Of(Kind::Section, heading, tone); }
    static PaperPart Words(const QString& words, Tone tone = Tone::Plain) { return Of(Kind::Words, words, tone); }
    static PaperPart Affix(const QString& name, Tone tone) { return Of(Kind::Affix, name, tone); }
    static PaperPart Number(const QString& what, const QString& now, const QString& then = {}) { return Of(Kind::Number, what, Tone::Plain, now, then); }

private:
    static PaperPart Of(Kind kind, const QString& words, Tone tone, const QString& now = {}, const QString& then = {})
    {
        PaperPart p;
        p.kind = kind;
        p.tone = tone;
        p.words = words;
        p.now = now;
        p.then = then;
        return p;
    }
};
using MonPaper = std::vector<PaperPart>;

#endif
