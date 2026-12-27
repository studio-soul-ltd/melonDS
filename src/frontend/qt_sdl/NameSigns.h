/*
    Duotone: the signs a name can have (GPL-3.0, same as melonDS): those of the game's own name keyboard, for
    what types into it (NameKeyboard.h), for the keyboard that slides up (UiKeySheet.h) and the page with all the
    keys (UiNamePage.h). The game's codes:
    GameData::GlyphCode makes them from what a keyboard types.
*/
#ifndef NAMESIGNS_H
#define NAMESIGNS_H

#include <string_view>

namespace NameSigns
{
// The game's keyboard, every cell of its UPPER / lower / Others pages (13 x 5), as the game
// writes it into the name (u16 game codes). Found 2026-11-28 by tapping each cell from a new
// game's name screen and reading the name back. A blank cell types a space (every blank cell
// does; the game allows spaces in names). The qwerty page has the same letters in another
// arrangement (with Shift and Space keys) and isn't used.
inline constexpr const char16_t* GameKeys[3][5] = {
    {u"ABCDEFGHIJ ,.", u"KLMNOPQRST '-", u"UVWXYZ     ⑭⑮", u"             ", u"0123456789   "},
    {u"abcdefghij ,.", u"klmnopqrst '-", u"uvwxyz     ⑭⑮", u"             ", u"0123456789   "},
    {u",.:;!?   ⑭⑮  ", u"“”‘'()       ", u"⑬･~#%+-*/=   ",
     u"⑴⑵⑶⑷⑸⑯⑱⑲⑰⑳⑹  ",
     u"⑺⑻⑼⑽⑾⑿⒀⒁⒄⒂⒃  "}};
// The cell that types `code`, on page `prefer` if it has one (no page switch), else the first
// page that does
inline bool KeyFor(char16_t code, int prefer, int& page, int& row, int& col)
{
    for (int k = -1; k < 3; k++)
    {
        int pg = k < 0 ? prefer : k;
        if (pg < 0 || pg > 2) continue;
        for (int r = 0; r < 5; r++)
            for (int c = 0; GameKeys[pg][r][c]; c++)
                if (GameKeys[pg][r][c] == code) { page = pg; row = r; col = c; return true; }
    }
    return false;
}
inline bool Has(char16_t code)
{
    int page, row, col;
    return KeyFor(code, 0, page, row, col);
}
// The 22 pictures, a circle to an arrow
inline constexpr std::u16string_view Pictures = u"⑴⑵⑶⑷⑸⑯⑱⑲⑰⑳⑹⑺⑻⑼⑽⑾⑿⒀⒁⒄⒂⒃";
// A computer's keys, eleven across: letters in QWERTY order with the digits on top (the last row after Shift), and
// the game's signs and pictures. Under them is one more row, of what isn't a sign
inline constexpr std::u16string_view FullLetters[4] = {u"1234567890-", u"qwertyuiop'", u"asdfghjkl,.", u"zxcvbnm⑭⑮"};
inline constexpr std::u16string_view FullSigns[4] = {u",.:;!?“”‘'⑬", u"()~#%+-*/=･", Pictures.substr(0, 11), Pictures.substr(11)};
}

#endif
