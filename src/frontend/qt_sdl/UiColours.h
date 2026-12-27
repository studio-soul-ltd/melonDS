/*
    Duotone: the new look's colours (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md.

    Every colour of a screen in the new look has its name here, once, with the approved pictures' value.
    A screen writes none of its own. A part's own colours come with it from the ROM; the Tones here put
    others in their place. What depends on the player (Nate blue, Rosa pink) is asked with `rosa`.
*/
#ifndef UICOLOURS_H
#define UICOLOURS_H

#include "RomArt.h"
#include "UiText.h"

// How a control stands. Locked: can't be used now. Warn: what can't be undone (delete, leave)
enum class UiState { Plain, Picked, Locked, Warn, WarnPicked };

namespace UiInks
{
// on a dark ground
constexpr UiInk White = {0xFFF8F8F8, 0xFF303030}, Dim = {0xFF9A9A9A, 0xFF202020}, Pale = {0xFFC8C8C8, 0xFF202020}, Gold = {0xFFF8D030, 0xFF584000},
                Cyan = {0xFF61DBE3, 0xFF103838}, Raised = {0xFFF89090, 0xFF583030}, Lowered = {0xFF98A8F8, 0xFF303058}, Alarm = {0xFFFF4D5E, 0xFF501018};
constexpr UiInk Heading = {0xFF9A98C0, 0xFF101020};          // a section's capitals
constexpr UiInk Dark = {0xFF9A9A9A, 0xFF101010};             // ... the X menu's
constexpr UiInk OnPick = {0xFFD8E0F0, 0xFF203048};           // a second line on a picked row
constexpr UiInk OnMap = {0xFFF8F8F8, 0xFF181818};            // straight on the map
// on the keyboard's keys: a sign, a word, one that can't be used
constexpr UiInk KeyLetter = {0xFFF3F3F3, 0xFF797979}, KeyWord = {0xFFCBEBE3, 0xFF182838}, KeyDead = {0xFF486070, 0xFF182838};
// on paper and in the message box
constexpr UiInk Ink = {0xFF383838, 0xFFC8C8C8}, Soft = {0xFF595151, 0xFFA2A2AA}, Name = {0xFF0000D3, 0xFF7192FB}, Red = {0xFFE02010, 0xFFF8A8A0},
                Green = {0xFF108020, 0xFFA0D8A0};
constexpr UiInk Player(bool rosa) { return rosa ? UiInk{0xFFFF7890, 0xFF501020} : UiInk{0xFF58A8FF, 0xFF102850}; }
}

// What a window is filled with: a colour with lines over it that repeat; a later line lies over an earlier
struct UiGround
{
    struct Lines { int every, at; QRgb colour; bool across; };   // DS pixels; across = rows, else columns
    QRgb base;
    std::vector<Lines> lines;

    static UiGround Flat(QRgb colour) { return {colour, {}}; }
    static UiGround Charcoal() { return {0xFF343434, {{8, 4, 0xFF262626, false}, {8, 4, 0xFF262626, true}}}; }     // the X menu, darker than the game's
    static UiGround Navy()                                                                                         // the summary
    {
        return {0xFF242C41, {{8, 0, 0xFF2C3449, false}, {32, 24, 0xFF454D61, false}, {8, 0, 0xFF2C3449, true}, {32, 0, 0xFF414955, true}, {32, 24, 0xFF59616D, true}}};
    }
    static UiGround Paper() { return {0xFFD7DFE7, {{8, 1, 0xFFDFE7EF, false}, {16, 0, 0xFFDFE7EF, true}, {32, 24, 0xFFF7FFFF, false}}}; }
};

namespace UiColours
{
constexpr QRgb Black = 0xFF000000, Shade = 0x8C000000,       // the map behind a page
               MapShade = 0x38000000,                        // ... beside a list that leaves it to be seen
               RingBlue = 0xFF6EA8FF, RingPink = 0xFFFF7AA8, // Duotone's ring
               Rim = 0xFF717171, Rule = 0xFF3A3650, Plate = 0xFF181818, UnderBar = 0xFF282828;
// The "!" corner, its three things to do
constexpr QRgb AlarmRim = 0xFFFF4D5E, AlarmDark = 0xFF8A1820, AlarmPale = 0xFFFBC3C3, SaveBlue = 0xFF41C3FB, LogGold = 0xFFFBD338;
// The X menu's signals: a light on, off; its word, the word's soft edge
constexpr QRgb LightOn = 0xFF61FB61, LightOff = 0xFF9A9A9A, WordOn = 0xFFFBFBFB, WordOnSoft = 0xFF898989, WordOffSoft = 0xFF585858;

// A frame of the summary's: outside to inside
constexpr QRgb Frame[3] = {0xFF242C41, 0xFF656D75, 0xFFAEB6BE}, CutLines[3] = {0xFF5B6168, 0xFF262C3F, 0xFF8A929A}, PaperEdge = 0xFF6D757D;
// The lines under a table's top: its row, over the labels and over the values
struct TopLine { int row; QRgb labels, values; };
constexpr TopLine TableTop[] = {{4, 0xFF4F5560, 0xFF979EA9}, {5, 0xFF2E3447, 0xFFE0E7EE}, {6, 0xFF4F5560, 0xFF979EA9}, {8, 0xFF3A414C, 0xFFB7BEC6}, {10, 0xFF3A414C, 0xFFB7BEC6}};
constexpr QRgb Band = 0xFF828A92, BandLight = 0xFFAEB6BE, BandLines[2] = {0xFFA2AAB2, 0xFF8A929A};
// The game's message box: its line is Duotone's ring here
constexpr QRgb Box = 0xFFFBFBFB, BoxShadow = 0xFF515151;
// The scroll bar's groove and its handle
constexpr QRgb Groove = 0xFF414141, GrooveIn = 0xFF202020, HandleEdge = 0xFF797979, HandleSoft = 0xFFBABABA, Handle = 0xFFE3E3E3;

// The keyboard that slides up, as the game's naming screen: behind it, its lines; a key's edge from top to
// foot, its corners, the face
constexpr QRgb KeysBehind = 0xFF081828, KeysTop = 0xFFCBFBFB, KeysBand = 0xFF41798A;
struct KeyTones { QRgb top, middle, foot, corner, dot, face; };
constexpr KeyTones KeySea = {0xFF20B29A, 0xFF189282, 0xFF186961, 0xFF184949, 0xFF385161, 0xFF182838},    // a sign's
                   KeyPale = {0xFFAACBCB, 0xFF8AA2AA, 0xFF71929A, 0xFF415969, 0xFF415969, 0xFF182838},   // a word's
                   KeyLit = {0xFFF3F3F3, 0xFFDBDBDB, 0xFFBABABA, 0xFF797979, 0xFF8A92A2, 0xFF616979},    // Shift, on
                   KeyNate = {0xFFA8D8FF, 0xFF7AB8F8, 0xFF3A8CFF, 0xFF1C4F9C, 0xFF3A78C8, 0xFF1C5AA8},   // picked
                   KeyRosa = {0xFFFFB8C8, 0xFFFF8AA4, 0xFFFF4A6E, 0xFF9C2440, 0xFFD05070, 0xFFB02848};

// A bar's frame and empty part; its light and dark row
struct Bar { QRgb frame, empty, light, dark; };
constexpr Bar Healthy = {0xFF303030, 0xFF484850, 0xFF61FB61, 0xFF18C320}, Hurt = {0xFF303030, 0xFF484850, 0xFFFBE341, 0xFFC3A210},
              Danger = {0xFF303030, 0xFF484850, 0xFFFB6141, 0xFFC32010}, Experience = {0xFF202020, 0xFFFBFBFB, 0xFF4890F8, 0xFF1848C0};
constexpr const Bar& Hp(int now, int most) { return now * 2 > most ? Healthy : now * 5 > most ? Hurt : Danger; }
// ... as it is under the X menu's party: edged black
constexpr Bar Edged(Bar b) { return {Black, 0xFF303030, b.light, b.dark}; }

// An octagon button: edge, light line, inner line, fill
struct Octagon { QRgb layers[4]; };
constexpr Octagon OctagonOf(UiState state, bool rosa)
{
    if (state == UiState::Picked && rosa) return {{0xFF000000, 0xFFFFB8C8, 0xFFFF4A6E, 0xFF9C2440}};
    if (state == UiState::Picked) return {{0xFF000000, 0xFFA8D8FF, 0xFF3A8CFF, 0xFF1C4F9C}};
    if (state == UiState::Warn) return {{0xFF000000, 0xFFF87878, 0xFFC04848, 0xFF5A2830}};
    if (state == UiState::WarnPicked) return {{0xFF000000, 0xFFFFC0C0, 0xFFF87878, 0xFFD83040}};
    if (state == UiState::Locked) return {{0xFF000000, 0xFF797979, 0xFF515151, 0xFF202020}};
    return {{0xFF000000, 0xFFF3F3FB, 0xFFA2A2A2, 0xFF202020}};
}

// The game's menu tile, and its pill, in a state's colours (none: as they are in the game)
inline RomArt::Tones Tile(UiState state, bool rosa)
{
    if (state == UiState::Picked && rosa) return {{"rim", 0xFFFFB8C8}, {"rim_soft", 0xFFD86A84}, {"line", 0xFF9C2440}, {"tab", 0xFF6B1428}, {"face", 0xFFB8304E}};
    if (state == UiState::Picked) return {{"rim", 0xFFA8D8FF}, {"rim_soft", 0xFF5A8AC8}, {"line", 0xFF1C4F9C}, {"tab", 0xFF103A6B}, {"face", 0xFF215A9C}};
    if (state == UiState::Warn) return {{"rim", 0xFFF87878}, {"rim_soft", 0xFFC04848}, {"line", 0xFF5A2830}, {"tab", 0xFF481C24}, {"face", 0xFF5A2830}};
    if (state == UiState::WarnPicked) return {{"rim", 0xFFFFC0C0}, {"rim_soft", 0xFFF87878}, {"line", 0xFFA02030}, {"tab", 0xFFA02030}, {"face", 0xFFD83040}};
    if (state == UiState::Locked) return {{"rim", 0xFF717171}, {"rim_soft", 0xFF494949}, {"tab", 0xFF303030}};
    return {};
}
inline RomArt::Tones Pill(UiState state, bool rosa)
{
    if (state == UiState::Picked && rosa) return {{"edge", 0xFFFFB8C8}, {"rim", 0xFFFBFBFB}, {"rim_soft", 0xFFD86A84}, {"face", 0xFFB02848}};
    if (state == UiState::Picked) return {{"edge", 0xFFA8D8FF}, {"rim", 0xFFFBFBFB}, {"rim_soft", 0xFF5A8AC8}, {"face", 0xFF1C5AA8}};
    if (state == UiState::Warn) return {{"rim", 0xFFF87878}, {"rim_soft", 0xFFC04848}, {"face", 0xFF5A2830}};
    if (state == UiState::WarnPicked) return {{"edge", 0xFFFFC0C0}, {"rim", 0xFFFBFBFB}, {"rim_soft", 0xFFF87878}, {"face", 0xFFD83040}};
    if (state == UiState::Locked) return {{"rim", 0xFF595959}, {"rim_soft", 0xFF414141}, {"face", 0xFF282828}};
    return {};
}
inline RomArt::Tones ToggleOff() { return {{"rim", 0xFF8A8A8A}, {"rim_soft", 0xFF595959}, {"face", 0xFF282828}}; }
inline RomArt::Tones TabOn() { return {{"edge", 0xFF415971}, {"rim", 0xFFD3FBFB}, {"face", 0xFF59718A}}; }
}

#endif
