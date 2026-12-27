/*
    Duotone: what to press, "(A): OPEN  (B): CLOSE" (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md. After the Pokedex's own prompts: a thin ring round a letter, a colon, capitals.

    A screen names actions, never keys: what is shown is what the player has on them now, on what they
    play with now (KeyBindings::HintFor). A keycap for a key; for a controller the shape and letter of
    its kind: Xbox, PlayStation, Switch; the way for a stick; the number on one nobody knows. An action with
    nothing on it is left out, and a prompt with no action left goes too. On a phone there are none.

        const UiPrompts tips([&](int a) { return host.controlHint(a); }, {{{UiButton::A}, "OPEN"}, {{UiButton::B}, "CLOSE"}});
        page.piece(Tips, PictureKey("bag.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, Tips, UiPainter::Right); });

    Where they don't all fit, the last ones go, each as a whole: name first what matters most.

    The rings, keycaps and letters in them are ours, as pixels in the .cpp (no picture files).
*/
#ifndef UIPROMPTS_H
#define UIPROMPTS_H

#include <functional>
#include <vector>

#include <QRect>
#include <QString>

#include "KeyBindings.h"
#include "UiPainter.h"

// The DS's buttons as KeyBindings' actions; a hotkey's is KeyBindings::Buttons + HK_...
namespace UiButton { enum { A, B, Select, Start, Right, Left, Up, Down, R, L, X, Y }; }

struct UiPrompt
{
    std::vector<int> actions;   // side by side: {Up, Down}; none: only the words ("TYPE THE NAME")
    QString words;              // what they do here, in capitals ("CHOOSE"); empty: only the button
};

class UiPrompts
{
public:
    static constexpr int High = 52;   // the rectangle's height, room for the dark edge on the map included

    UiPrompts(const std::function<KeyBindings::Hint(int action)>& hint, const std::vector<UiPrompt>& prompts);

    // Nothing is bound, or nothing to press on a phone. A key the font can't write is left out only when drawn: a
    // screen that makes room for the prompts asks width()
    bool empty() const { return shown.empty(); }
    QString key() const;              // for the piece's PictureKey: all that is shown
    int width(const UiPainter& ui, bool onMap = false) const;   // what all of them take, grid pixels
    // In the middle of r's height, as many as fit. onMap: with a dark edge all round, to be read on the map
    void draw(UiPainter& ui, const QRect& r, UiPainter::Align align = UiPainter::Left, bool onMap = false) const;
    void draw(UiPainter& ui, const QRect& r, UiPainter::Align align, const UiInk& ink) const;   // in a page's own colour

private:
    struct Shown { std::vector<KeyBindings::Hint> buttons; QString words; };
    struct Row;
    Row row(const UiPainter& ui, int room) const;
    void place(UiPainter& ui, const QRect& r, UiPainter::Align align, const Row& row, const UiInk& ink) const;
    std::vector<Shown> shown;
};

#endif
