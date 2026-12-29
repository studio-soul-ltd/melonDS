/*
    Duotone: the key a controller is on, among the keys of one of our keyboards (GPL-3.0, same as melonDS): the one
    that slides up (SlidingKeys.h) and the page with all the keys (UiNamePage.h). Duotone docs/UI_LOOK_BUILD.md.

    It keeps a place, not a key: when other keys come (small letters, the signs), the one that lies there is picked.
*/
#ifndef UIKEYCURSOR_H
#define UIKEYCURSOR_H

#include <vector>

#include <QPoint>
#include <QRect>

#include "AppScreen.h"

class UiKeyCursor
{
public:
    void start(bool shown) { on = shown; at = {}; heldFor = 0; }   // on the first key again
    void hide() { on = false; }                        // a finger, the mouse or a computer's own keys type now
    bool shown() const { return on; }

    // Once a frame: the buttons that count now, the ones just pressed and a direction or B held long enough
    melonDS::u32 heard(const AppButtons& b);
    // Which of `keys` is picked; -1: there are none
    int picked(const std::vector<QRect>& keys) const;
    // To the next key in the row, or the next row, round and round; not shown yet: it only shows itself
    void move(const std::vector<QRect>& keys, melonDS::u32 ways);
    void put(const QRect& key) { at = key.center(); }  // onto this one, shown or not

private:
    bool on = false;
    QPoint at;                                         // the picked key's middle
    int heldFor = 0;                                   // frames a direction, or B, has been held
};

#endif
