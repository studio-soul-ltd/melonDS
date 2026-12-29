/*
    Duotone: the new look's colours (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md.

    The colours that screens share, once each, with the approved pictures' value. One that is a single
    screen's own stands in that screen's look file, in one block: `namespace SomethingColours { ... }`
    (UiPainterTests looks for others). A part's own colours come with it from the ROM; the Tones here put
    others in their place. What depends on the player (Nate blue, Rosa pink) is asked with `rosa`.
*/
#ifndef UICOLOURS_H
#define UICOLOURS_H

#include <algorithm>

#include "RomArt.h"
#include "UiText.h"

// How a control stands. Locked: can't be used now, though the cursor may stand on it. Warn: what can't be
// undone (delete, leave)
enum class UiState { Plain, Picked, Locked, LockedPicked, Warn, WarnPicked };
constexpr bool IsPicked(UiState s) { return s == UiState::Picked || s == UiState::LockedPicked || s == UiState::WarnPicked; }
constexpr bool IsLocked(UiState s) { return s == UiState::Locked || s == UiState::LockedPicked; }

namespace UiInks
{
// on a dark ground
constexpr UiInk White = {0xFFF8F8F8, 0xFF303030}, Dim = {0xFF9A9A9A, 0xFF202020}, Pale = {0xFFC8C8C8, 0xFF202020}, Gold = {0xFFF8D030, 0xFF584000},
                Cyan = {0xFF61DBE3, 0xFF103838}, Raised = {0xFFF89090, 0xFF583030}, Lowered = {0xFF98A8F8, 0xFF303058}, Alarm = {0xFFFF4D5E, 0xFF501018};
constexpr UiInk Heading = {0xFF9A98C0, 0xFF101020};          // a section's capitals
constexpr UiInk Title = {0xFFF8A040, 0xFF402000};            // what a page asks or is called
constexpr UiInk Violet = {0xFFC8C4E8, 0xFF101020}, VioletDim = {0xFF8A86A8, 0xFF101020};   // a second line on a card, and one that is off
constexpr UiInk OnPick = {0xFFD8E0F0, 0xFF203048};           // a second line on a picked row
constexpr UiInk OnMap = {0xFFF8F8F8, 0xFF181818};            // straight on the map
constexpr UiInk Found = {0xFFFBFBFB, 0xFF717171}, FoundHead = {0xFFFBD338, 0xFF6A5010}, FoundName = {0xFF1882FB, 0xFF0C3A70}, LessonWords = {0xFFDBDBE3, 0xFF202030};   // in UiPainter::mapWindow: its words, its heading, a thing's name
// on paper and in the message box
constexpr UiInk Ink = {0xFF383838, 0xFFC8C8C8}, Soft = {0xFF595151, 0xFFA2A2AA}, Name = {0xFF0000D3, 0xFF7192FB}, Red = {0xFFE02010, 0xFFF8A8A0},
                Green = {0xFF108020, 0xFFA0D8A0}, Speech = {0xFF484848, 0xFFD0D0D0};
// on a control: its words, and a second line under them or beside them
constexpr UiInk On(UiState s) { return IsLocked(s) ? Dim : White; }
constexpr UiInk Second(UiState s) { return s == UiState::Picked ? OnPick : s == UiState::WarnPicked ? White : Dim; }
constexpr UiInk Button(UiState s, bool large) { return large && !IsLocked(s) ? UiInk{0xFFFBFBFB, 0xFF8A8A8A} : On(s); }   // large: drawn at 4, as the game's own
constexpr UiInk Tab(bool on) { return {0xFFFBFBFB, on ? 0xFF304961 : 0xFF8A8A8A}; }
constexpr UiInk ToggleOff = {0xFFB2B2B2, 0xFF101010};
// on UiPainter::row: its name and the value that is set; the values that aren't
constexpr UiInk Row(UiState s) { return IsLocked(s) ? UiInk{0xFFA8B0B0, 0xFF404848} : IsPicked(s) ? UiInk{0xFFFBFBFB, 0xFF69A2BA} : UiInk{0xFF41DBE3, 0xFF308292}; }
constexpr UiInk RowOther(UiState s) { return IsLocked(s) ? UiInk{0xFF505656, 0xFF2C3030} : IsPicked(s) ? UiInk{0xFF799A9A, 0xFF416979} : UiInk{0xFF696961, 0xFF494949}; }
// on UiPainter::itemRow
constexpr UiInk Item(UiState s) { return IsLocked(s) ? Dim : UiInk{0xFFFBFBFB, IsPicked(s) ? 0xFFAAAAAA : 0xFF9A9A9A}; }
// on the dotted page (the Bag, the Shop), in the item's box on it, on the black plate
constexpr UiInk OnDots(bool rosa) { return {0xFFFFFFFF, rosa ? 0xFF5A0010 : 0xFF00318B}; }
constexpr UiInk InBox(bool rosa) { return {0xFFFBFBFB, rosa ? 0xFFE37992 : 0xFF7992AA}; }
constexpr UiInk Plate = {0xFFFBFBFB, 0xFFA2A2AA};
// a Pokemon's rarity, 0 (none) to 4 (Legendary), its shape's and its word's: the same five hues on each ground they stand on
enum class RarityOn { Dark, Paper, Band };   // Band: UiPainter::band's grey
constexpr UiInk Rarity(int rarity, RarityOn ground = RarityOn::Dark)
{
    constexpr UiInk Inks[][5] = {
        /* Dark */  {{0xFFB0AEC8, 0xFF101010}, {0xFF40C060, 0xFF101010}, {0xFF58A8FF, 0xFF101010}, {0xFFFF7890, 0xFF101010}, {0xFFF0A020, 0xFF101010}},
        /* Paper */ {{0xFF5C5884, 0xFFB8B6D0}, {0xFF0B702A, 0xFFA0D8A0}, {0xFF0A58C8, 0xFF9CC4F4}, {0xFFC0205A, 0xFFF4A8BC}, {0xFF8F4C00, 0xFFECC488}},
        /* Band */  {{0xFFF0EEFF, 0xFF38364C}, {0xFFB8FFC4, 0xFF0C4018}, {0xFFC0E0FF, 0xFF0C3068}, {0xFFFFD0DA, 0xFF681830}, {0xFFFFE08C, 0xFF583000}}};
    return Inks[int(ground)][std::clamp(rarity, 0, 4)];
}
constexpr UiInk Player(bool rosa) { return rosa ? UiInk{0xFFFF7890, 0xFF501020} : UiInk{0xFF58A8FF, 0xFF102850}; }
}

// What a window is filled with: a colour with lines over it that repeat; a later line lies over an earlier
struct UiGround
{
    struct Lines { int every, at; QRgb colour; bool across; };   // the game's pixels; across = rows, else columns
    QRgb base;
    std::vector<Lines> lines;
    double solid = 1;      // less: what is behind it shows through
    bool ofPage = false;   // its lines are counted from the page's corner, so all that lies on the page shares them
    struct Strips { const char *top, *foot; } strips = {};   // parts of the game's along the top and the foot inside a window, at 4

    UiGround seeThrough(double solid) const { UiGround g = *this; g.solid = solid; return g; }   // 0.6: the pages over Kyurem
    static UiGround Flat(QRgb colour) { return {colour, {}}; }
    // The game's Bag and shop: a flat colour, dots thinning out from the top and from the foot
    static UiGround Dots(bool rosa)
    {
        UiGround g = Flat(rosa ? 0xFF9C0020 : 0xFF206AD5);
        g.strips = rosa ? Strips{"bag.dots.top.rosa", "bag.dots.foot.rosa"} : Strips{"bag.dots.top.nate", "bag.dots.foot.nate"};
        return g;
    }
    static UiGround Charcoal() { return {0xFF343434, {{8, 4, 0xFF262626, false}, {8, 4, 0xFF262626, true}}}; }     // the X menu, darker than the game's
    static UiGround Paper() { return {0xFFD7DFE7, {{8, 1, 0xFFDFE7EF, false}, {16, 0, 0xFFDFE7EF, true}, {32, 24, 0xFFF7FFFF, false}}}; }
    // The dark page with the game's fine grid: the party, the stats, the summary; a table's labels on it
    static UiGround Blueprint() { return Grid(0xFF101820, 0xFF182028, 0xFF303841); }
    static UiGround Labels() { return Grid(0xFF1C252F, 0xFF242C37, 0xFF3A434E); }
    // `colour` where the page's grid shows through it (a card)
    static UiGround Over(QRgb colour)
    {
        const UiGround page = Blueprint();
        auto lit = [&](QRgb line) {
            auto one = [](int c, int l, int b) { return std::min(255, c + qRound(0.63 * (l - b))); };
            return qRgb(one(qRed(colour), qRed(line), qRed(page.base)), one(qGreen(colour), qGreen(line), qGreen(page.base)), one(qBlue(colour), qBlue(line), qBlue(page.base)));
        };
        return Grid(colour, lit(page.lines[0].colour), lit(page.lines[2].colour));
    }

private:
    static UiGround Grid(QRgb base, QRgb fine, QRgb strong) { return {base, {{8, 7, fine, false}, {8, 7, fine, true}, {32, 15, strong, false}, {32, 15, strong, true}}, 1, true}; }
};

namespace UiColours
{
constexpr QRgb Black = 0xFF000000, Shade = 0x8C000000,       // the map behind a page
               MapShade = 0x38000000,                        // ... beside a list that leaves it to be seen
               RingBlue = 0xFF6EA8FF, RingPink = 0xFFFF7AA8, // Duotone's ring
               Rim = 0xFF717171, RimViolet = 0xFF6D6996,     // a window's rim; the one on the dark page with the grid
               Rule = 0xFF3A3650;

constexpr QRgb DotsRim(bool rosa) { return rosa ? 0xFFE07088 : 0xFF7AA8E8; }   // a window's rim on the dotted page
// The black plate: its edge, line and the line's soft steps; from its third row on, a colour each, then black
constexpr QRgb PlateFace = 0xFF010203;   // where its face is, until each row has its own: a colour nothing else has
constexpr QRgb PlateEdge = 0xFF202028, PlateLine = 0xFFF3F3F3, PlateSoft = 0xFF8A8A8A,
               Plate[] = {0xFF515151, 0xFF494949, 0xFF414141, 0xFF383838, 0xFF303030, 0xFF282828, 0xFF202020, 0xFF181818, 0xFF101010, 0xFF101010, 0xFF080808};

// A frame of the summary's: outside to inside
constexpr QRgb Frame[3] = {0xFF242C41, 0xFF656D75, 0xFFAEB6BE}, PaperEdge = 0xFF6D757D, PaperLight = 0xFFF7FFFF;
// The lines under a table's top: its row, over the labels and over the values
struct TopLine { int row; QRgb labels, values; };
constexpr TopLine TableTop[] = {{4, 0xFF4F5560, 0xFF979EA9}, {5, 0xFF2E3447, 0xFFE0E7EE}, {6, 0xFF4F5560, 0xFF979EA9}, {8, 0xFF3A414C, 0xFFB7BEC6}, {10, 0xFF3A414C, 0xFFB7BEC6}};
constexpr QRgb Divider = 0xFFBEC7CF;                         // between a table's values
constexpr QRgb Band = 0xFF828A92, BandLight = 0xFFAEB6BE, BandLines[2] = {0xFFA2AAB2, 0xFF8A929A};
// The game's message box: its line is Duotone's ring here
constexpr QRgb Box = 0xFFFBFBFB, BoxShadow = 0xFF515151;
// The box somebody speaks in: its edge, and its face from light to dark downwards
constexpr QRgb SpeechEdge = 0xFF202028, SpeechTop = 0xFFFAFAFA, SpeechFoot = 0xFFE5E3ED;
// ... and the box a sign is read in, which has the same shape
struct SpeechTones { QRgb edge, left, right, top, foot, tail; };   // left, right: the line inside the edge
constexpr SpeechTones Talk = {SpeechEdge, RingBlue, RingPink, SpeechTop, SpeechFoot, Box}, Sign = {0xFF284890, 0xFFECF6FF, 0xFFECF6FF, 0xFFC6E4FC, 0xFFAED4F2, 0xFFC6E4FC};
// The window over the map that says what was found: its white line, the grey and the dark one, its see-through face
constexpr QRgb FoundLine = 0xFFFBFBFB, FoundGrey = 0xFFC3C3C3, FoundDark = 0xFF515151, FoundFace = 0xBF000000,
               FoundBox = 0xFF79A2D3, FoundBoxFace = 0xFFC3F3FB;   // the thing's picture in it
// The scroll bar's groove and its handle
constexpr QRgb Groove = 0xFF414141, GrooveIn = 0xFF202020, HandleEdge = 0xFF797979, HandleSoft = 0xFFBABABA, Handle = 0xFFE3E3E3;
// The bar whose handle is as long as what is seen: its frame and groove; the handle, its first quarter lighter
// (bare: no frame, and the handle is twice as wide as the groove behind it)
struct Scroll { QRgb frame, groove, light, handle; bool bare = false; };
// ... and the route Pokedex's, the sign that a page scrolls on a phone (UiScroll)
constexpr Scroll ScrollGold = {0xFF282828, 0xFFBABABA, 0xFFFBCB38, 0xFFFBCB38};
constexpr Scroll ScrollBlue = {0xFF4A4580, 0xFF181530, 0xFFA8D8FF, 0xFF3A8CFF}, ScrollTeal = {0xFF495151, 0xFF495151, 0xFF61B2B2, 0xFF61B2B2, true};
// The four stripes at a tabbed card's tab: a light and a dark part each
struct Stripe { QRgb light, dark; };
constexpr Stripe StripeOf(bool rosa, bool picked)
{
    if (picked) return rosa ? Stripe{0xFFFFB8C8, 0xFFFF4A6E} : Stripe{0xFFA8D8FF, 0xFF3A8CFF};
    return rosa ? Stripe{0xFFFF7890, 0xFF9C2440} : Stripe{0xFF58A8FF, 0xFF1C4F9C};
}

// The black bar over a page (its title) and the one under it (its prompts), from the top: a row each, black below
constexpr QRgb TitleBar[24] = {Black, Black, Black, Black, Black, Black, Black, Black, Black, Black, Black, 0xFF101010, 0xFF101010, 0xFF181818,
                               0xFF202020, 0xFF282828, 0xFF303030, 0xFF383838, 0xFF414141, 0xFF494949, 0xFF515151, 0xFF595959, 0xFF616161, Black},
               PromptBar[14] = {Black, 0xFF616161, 0xFF595959, 0xFF515151, 0xFF494949, 0xFF414141, 0xFF383838, 0xFF303030, 0xFF282828, 0xFF202020,
                                0xFF181818, 0xFF101010, 0xFF101010, 0xFF080808};

// A row of the options: the edge on both sides of its line, the line's corner; under its name, the point where
// that ends, under its values
struct RowTones { QRgb edge, line, corner, name, point, values; };
constexpr RowTones RowOf(UiState s)
{
    if (s == UiState::Locked) return {0xFF282838, 0xFF495151, 0xFF27484E, 0xFF2C3030, 0xFF212727, 0xFF1C2020};
    if (s == UiState::LockedPicked) return {0xFF415971, 0xFFD3FBFB, 0xFF69BAC3, 0xFF2C3030, 0xFF212727, 0xFF1C2020};
    if (IsPicked(s)) return {0xFF415971, 0xFFD3FBFB, 0xFF69BAC3, 0xFF59718A, 0xFF415971, 0xFF304961};
    return {0xFF282838, 0xFF61B2B2, 0xFF417982, 0xFF495151, 0xFF384141, 0xFF283030};
}
// The mark before a value on it: its edge, its first and last row, its middle
struct BulletTones { QRgb edge, soft, light; };
constexpr BulletTones BulletOf(UiState s, bool lit)
{
    if (IsLocked(s)) return lit ? BulletTones{0xFF181818, 0xFF414141, 0xFF757575} : BulletTones{0xFF181818, 0xFF2B2B2B, 0xFF3D3D3D};
    if (!lit) return {0xFF202028, 0xFF383841, 0xFF515159};
    return IsPicked(s) ? BulletTones{0xFF105159, 0xFFAAD3D3, 0xFFFBFBFB} : BulletTones{0xFF202028, 0xFF386151, 0xFF51B29A};
}
constexpr QRgb Arrow = 0xFFFBE38A, ArrowEdge = 0xFFD3B259;    // beside a value that can be changed
constexpr QRgb Cross = 0xFF183830, CrossSoft = 0xFF101818;    // the crosses under a short list
constexpr QRgb ThinPicked = 0xFFCBFBFB, Well = 0xFF181818;    // a thin row's line when picked; the ground of what is read

// An item's row, outside to inside; `step`: its line where the edge steps
struct ItemTones { QRgb edge, line, step, inner, face; };
constexpr ItemTones ItemEnd = {0xFF282828, 0xFFB2B2B2, 0xFFB2B2B2, 0xFF828282, 0xFFB2B2B2};   // where its picture stands
constexpr ItemTones ItemOf(UiState s)
{
    return IsPicked(s) ? ItemTones{0xFFBABABA, 0xFFF3F3F3, 0xFFEBEBEB, 0xFFBABABA, IsLocked(s) ? 0xFF303030 : 0xFF797979}
                       : ItemTones{0xFF282828, 0xFFB2B2B2, 0xFF828282, 0xFF282828, 0xFF303030};
}

// A slanted card (a Pokemon, a save): its edge, its line, the line's soft steps; the upper part, the row between, the strip
struct CardTones { QRgb edge, line, soft, top, between, strip; };
constexpr CardTones CardOf(UiState s, bool rosa)
{
    constexpr CardTones Empty = {0xFF4A4668, 0xFF6A6688, 0xFF5A5678, 0xFF181830, 0xFF181830, 0xFF181830},
                        Nate = {0xFF3A8CFF, 0xFFF3F7FB, 0xFFA8D8FF, 0xFF215A9C, 0xFF1C4F9C, 0xFF103A6B},
                        Rosa = {0xFFFF4A6E, 0xFFFBF3F5, 0xFFFFB8C8, 0xFFB8304E, 0xFF9C2440, 0xFF6B1428};
    const CardTones& hers = rosa ? Rosa : Nate;
    if (s == UiState::LockedPicked) return {hers.edge, hers.line, hers.soft, Empty.top, Empty.between, Empty.strip};
    if (IsLocked(s)) return Empty;
    if (IsPicked(s)) return hers;
    return {0xFF6D6996, 0xFFFFFFFF, 0xFFA6A2C7, 0xFF3C4165, 0xFF2C3055, 0xFF242045};
}

// A bar's frame and empty part; its light and dark row
struct Bar { QRgb frame, empty, light, dark; };
constexpr Bar Healthy = {0xFF303030, 0xFF484850, 0xFF61FB61, 0xFF18C320}, Hurt = {0xFF303030, 0xFF484850, 0xFFFBE341, 0xFFC3A210},
              Danger = {0xFF303030, 0xFF484850, 0xFFFB6141, 0xFFC32010}, Experience = {0xFF202020, 0xFFFBFBFB, 0xFF4890F8, 0xFF1848C0};
constexpr const Bar& Hp(int now, int most) { return now * 2 > most ? Healthy : now * 5 > most ? Hurt : Danger; }
// ... as it is under the X menu's party: edged black
constexpr Bar Edged(Bar b) { return {Black, 0xFF303030, b.light, b.dark}; }

// An octagon button: edge, light line, inner line, fill
struct Octagon { QRgb layers[4]; };
// Bianca's two cards: edge, line, face (the last layer is the face)
constexpr Octagon Lesson = {{0xFF202028, 0xFF9A9AAA, 0xFF383851, 0xFF383851}};
constexpr Octagon LessonPicked(bool rosa) { return rosa ? Octagon{{0xFF202028, 0xFFFFC3D3, 0xFFB61C49, 0xFFB61C49}} : Octagon{{0xFF202028, 0xFF79DBFB, 0xFF00517D, 0xFF00517D}}; }
constexpr Octagon OctagonOf(UiState state, bool rosa)
{
    if (state == UiState::Picked && rosa) return {{0xFF000000, 0xFFFFB8C8, 0xFFFF4A6E, 0xFF9C2440}};
    if (state == UiState::Picked) return {{0xFF000000, 0xFFA8D8FF, 0xFF3A8CFF, 0xFF1C4F9C}};
    if (state == UiState::Warn) return {{0xFF000000, 0xFFF87878, 0xFFC04848, 0xFF5A2830}};
    if (state == UiState::WarnPicked) return {{0xFF000000, 0xFFFFC0C0, 0xFFF87878, 0xFFD83040}};
    if (state == UiState::LockedPicked && rosa) return {{0xFF000000, 0xFFFFB8C8, 0xFFFF4A6E, 0xFF202020}};
    if (state == UiState::LockedPicked) return {{0xFF000000, 0xFFA8D8FF, 0xFF3A8CFF, 0xFF202020}};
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
    if (state == UiState::LockedPicked && rosa) return {{"rim", 0xFFFFB8C8}, {"rim_soft", 0xFFD86A84}, {"tab", 0xFF303030}};
    if (state == UiState::LockedPicked) return {{"rim", 0xFFA8D8FF}, {"rim_soft", 0xFF5A8AC8}, {"tab", 0xFF303030}};
    if (state == UiState::Locked) return {{"rim", 0xFF717171}, {"rim_soft", 0xFF494949}, {"tab", 0xFF303030}};
    return {};
}
// large: drawn at 4, where the picked one has the game's own blue
inline RomArt::Tones Pill(UiState state, bool rosa, bool large = false)
{
    if (large && state == UiState::Picked && !rosa) return {{"edge", 0xFF59BAE3}, {"rim", 0xFFFBFBFB}, {"rim_soft", 0xFFAACBD3}, {"face", 0xFF08598A}};
    if (state == UiState::Picked && rosa) return {{"edge", 0xFFFFB8C8}, {"rim", 0xFFFBFBFB}, {"rim_soft", 0xFFD86A84}, {"face", 0xFFB02848}};
    if (state == UiState::Picked) return {{"edge", 0xFFA8D8FF}, {"rim", 0xFFFBFBFB}, {"rim_soft", 0xFF5A8AC8}, {"face", 0xFF1C5AA8}};
    if (state == UiState::Warn) return {{"rim", 0xFFF87878}, {"rim_soft", 0xFFC04848}, {"face", 0xFF5A2830}};
    if (state == UiState::WarnPicked) return {{"edge", 0xFFFFC0C0}, {"rim", 0xFFFBFBFB}, {"rim_soft", 0xFFF87878}, {"face", 0xFFD83040}};
    if (state == UiState::LockedPicked && rosa) return {{"edge", 0xFFFFB8C8}, {"rim", 0xFFFBFBFB}, {"rim_soft", 0xFFD86A84}, {"face", 0xFF282828}};
    if (state == UiState::LockedPicked) return {{"edge", 0xFFA8D8FF}, {"rim", 0xFFFBFBFB}, {"rim_soft", 0xFF5A8AC8}, {"face", 0xFF282828}};
    if (state == UiState::Locked) return {{"rim", 0xFF595959}, {"rim_soft", 0xFF414141}, {"face", 0xFF282828}};
    return {};
}
constexpr double IconOff = 0.55;    // how much of an icon shows on what is off or locked
inline RomArt::Tones ToggleOff() { return {{"rim", 0xFF8A8A8A}, {"rim_soft", 0xFF595959}, {"face", 0xFF282828}}; }
// The arrows over and under a list: the game's glow, brighter and darker; ours keep one of its steps, the approved pictures'
inline RomArt::Tones More() { return {{"edge", 0xFFD3B259}, {"face", 0xFFFBE38A}}; }
constexpr double MoreOff = 0.3;     // how much of one shows where the list ends
inline RomArt::Tones TabOn() { return {{"edge", 0xFF415971}, {"rim", 0xFFD3FBFB}, {"face", 0xFF59718A}}; }
}

#endif
