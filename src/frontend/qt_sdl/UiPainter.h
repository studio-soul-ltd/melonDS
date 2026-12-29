/*
    Duotone: the new look's pieces, drawn on the pixel grid (GPL-3.0, same as melonDS). Duotone
    docs/UI_LOOK_BUILD.md.

    What a screen draws its picture with: the game's letters and parts, the game's kinds of window and
    paper, and the controls. Every rectangle is in grid pixels (PixelCanvas.h). A shape is drawn in the
    game's pixels, each `dot` grid pixels wide: 2, or 4 on a screen approved at that size (`ui.at(4)`). Its
    width and height are whole numbers of them (a developer's build says when not). The player (Nate, Rosa)
    is known here, so a screen only says what is picked.

    A screen gets one from UiPage::piece. It keeps nothing: drawing the same again gives the same.
*/
#ifndef UIPAINTER_H
#define UIPAINTER_H

#include <functional>
#include <utility>
#include <vector>

#include <QPainter>
#include <QRect>
#include <QRegion>

#include "RomArt.h"
#include "UiColours.h"
#include "UiText.h"

// How far a table's corners are cut, the game's pixels: its top right and bottom left, as the game's paper
struct UiCuts { int topRight = 0, bottomLeft = 0; };

class UiPainter
{
public:
    static constexpr int Big = 3;    // grid pixels per game pixel for icons
    enum Align { Left, Centre, Right };
    // What a row's parts are. Point: the options' (its name ends in a point, a double frame). Thin: the keys'
    enum class RowKind { Point, Thin };
    enum class BoxKind { Plain, Slanted };         // the message box: a rectangle, or cut at two corners as the slanted cards are
    enum class Stripes { Both, Nate, Rosa };       // a tabbed card's: blue and pink, or one player's

    UiPainter(QPainter& p, const RomArt& art, bool rosa, int dot = 2) : p(p), art(art), rosa(rosa), dot(dot) {}
    // The same painter with the game's pixels at another size: everything below that isn't given a scale of its own
    UiPainter at(int dot) const { return UiPainter(p, art, rosa, dot); }

    // ---- letters ----
    // One line in the height's middle of `r`, at its left, centre or right; gives back its width. Several inks: a UiLine.
    // Wider than `r` it ends in "…", and like a sign the font lacks that is a mistake of ours (UiRun::theirs)
    int text(const QRect& r, const QString& words, UiInk ink, UiType type = UiType::Body, Align align = Left) { return text(r, UiLine{{words, ink}}, type, align); }
    int text(const QRect& r, const UiLine& line, UiType type = UiType::Body, Align align = Left);
    // Lines from r's top, broken to its width, as many as fit; `gap` between them. False: some didn't fit
    bool paragraph(const QRect& r, const QString& words, UiInk ink, UiType type = UiType::Body, int gap = 0);
    QStringList lines(const QString& words, int wide, UiType type = UiType::Body) const { return UiText::Wrap(art, words, wide, type); }   // as paragraph breaks them
    int width(const QString& words, UiType type = UiType::Body) const { return UiText::Width(art, words, type); }
    bool has(const QString& words, UiType type = UiType::Body) const { return UiText::Lacks(art, words, type).isEmpty(); }   // the font has every sign of it

    // ---- pictures ----
    void fill(const QRect& r, QRgb colour) { p.fillRect(r, QColor::fromRgba(colour)); }
    void fill(const QRect& r, const UiGround& ground);
    // a part of the game's (Duotone's src/ui/parts.json) stretched over `r`; at its own size from `at`, at a scale
    void part(const QRect& r, const char* name, const RomArt::Tones& tones = {});
    void part(QPoint at, int scale, const char* name, const RomArt::Tones& tones = {}) { picture(at, scale, art.part(name, tones)); }
    QImage part(const char* name) const { return art.part(name); }   // ... as a picture, for a screen that makes another of it
    // a picture of the app's (a Pokemon, an item, a type's sign); from: a piece of it
    void picture(QPoint at, int scale, const QImage& img, const QRect& from = QRect());
    // the same, the drawn part of it with its middle on `middle` (an item's picture has an empty border)
    void icon(QPoint middle, int scale, const QImage& img, qreal opacity = 1);
    static QRect DrawnOf(const QImage& img);   // the part of a picture with something on it
    // a picture that isn't pixel art (our logo, the 3D behind a page), smooth; from: a piece of it, in its own pixels
    void photo(const QRect& r, const QImage& img, const QRectF& from);
    // ... with its feet on `foot`, the drawn part's middle over it (a Pokemon's picture)
    void standing(QPoint foot, int scale, const QImage& img);
    // pixel art of ours: rows of characters, each a colour or nothing
    void pixels(QPoint at, int scale, const std::vector<const char*>& rows, const std::vector<std::pair<char, QRgb>>& colours);

    // A Pokemon's rarity (0 to 4): its shape and then its word, in the height's middle of `r`; gives back their width.
    // The five shapes tell apart without their colours: a dot, a triangle, a square, a pentagon, a hexagon
    // ground: what it stands on; type: the word's letters
    int rarity(const QRect& r, int rarity, const QString& word, Align align = Left, UiInks::RarityOn ground = UiInks::RarityOn::Dark, UiType type = UiType::Small);

    // ---- windows and paper ----
    // A page's window: a black edge, Duotone's ring, a rim, the ground (UiGround::seeThrough: only the ground lets the page show)
    void window(const QRect& r, const UiGround& ground, QRgb rim = UiColours::Rim);
    // The same without the ring, for a panel inside a window
    void panel(const QRect& r, const UiGround& ground, QRgb rim = UiColours::Rim);
    void sheet(const QRect& r);                                 // paper to read from, lit from the top left
    void band(const QRect& r);                                  // the grey band a sheet's heading stands on
    // Labels on the dark grid, values on paper, in one frame; `column` = where the values begin (0: only paper)
    void table(const QRect& r, int column, UiCuts cuts = {});
    // The game's white box, its words at the left (none: only the box); a line for words that aren't ours (UiRun::theirs)
    void message(const QRect& r, const QString& words = QString(), BoxKind kind = BoxKind::Plain) { message(r, UiLine{{words, UiInks::Soft}}, kind); }
    void message(const QRect& r, const UiLine& words, BoxKind kind = BoxKind::Plain);
    // The box somebody on the map speaks in, two corners cut. Its tail stands on it from `foot` on (grid pixels from
    // r's left edge), Tail::Wide and High of the game's pixels, up to whoever it is, to the left or the right
    // below: it hangs under the box instead, to somebody lower on the screen
    struct Tail { enum Way { None, ToLeft, ToRight } way = None; int foot = 0; bool below = false; static constexpr int Wide = 26, High = 24, Over = 21; };   // Over: of it outside the box
    void speech(const QRect& r, Tail tail, const UiColours::SpeechTones& tones = UiColours::Talk);
    void speech(const QRect& r) { speech(r, Tail()); }
    // The dark see-through window the game says in, on the map, what was found
    void mapWindow(const QRect& r);
    void card(const QRect& r, int strip, UiState state);        // slanted, in two tones: the lower one `strip` high. Locked: an empty place
    // The same with a tab on top, `tab` wide, the stripes at its end; picked: in the colours of the player the stripes name
    void tabCard(const QRect& r, int tab, int strip, UiState state, Stripes stripes = Stripes::Both);
    void titleBar(const QRect& r);                              // the black bar over a page, its title and tabs on it
    void promptBar(const QRect& r);                             // ... and under it, for the prompts, close and back
    void crosses(const QRect& r);                               // black with the game's dark green crosses, one every 32 of its pixels from r's corner on: under a short list
    void well(const QRect& r);                                  // a sunk frame for what is read: the options' help
    // The black plate with a word in the game's capitals, at 4 (ITEMS, Money); arrows at its ends: it can be turned
    void plate(const QRect& r, const QString& word, bool arrows);
    // The box an item is told in, 1148 x 250: its name over its picture (Well: that one's place in the box); its words
    // go from BoxWords on. strip: a darker line at its foot, for a move's numbers
    void itemBox(const QRect& r, const QString& name, bool strip = false);
    static QPoint Well(const QRect& box) { return QPoint(box.x() + box.width() / 2, box.y() + 92); }   // the picture's middle
    static QRect BoxWords(const QRect& box) { return QRect(box.x() + 38, box.y() + 136, box.width() - 68, 66); }   // two lines, BoxGap apart
    static constexpr int BoxGap = 6;
    static QRect BoxStrip(const QRect& box) { return QRect(box.x() + 2, box.y() + 206, box.width() - 4, 40); }
    void heading(const QRect& r, const QString& words, UiInk ink = UiInks::Heading, QRgb rule = UiColours::Rule);   // small capitals, a rule to r's right edge
    void rule(int x, int y, int wide);                          // Duotone's: blue, then pink

    // ---- controls ----
    void tile(const QRect& r, UiState state);                                                          // a list's row, a menu's entry
    // An option's row, for UiInks::Row on it: its name on the first `name` grid pixels, then the values (0: only a name)
    void row(const QRect& r, UiState state, int name = 0, RowKind kind = RowKind::Point);
    // On such a row: the mark before a value, lit for the one that is set (5 x 7 of the game's pixels); the gold arrow
    // beside a value that can be changed (8 x 8)
    void bullet(QPoint at, UiState state, bool lit);
    void valueArrow(QPoint at, bool right);
    void itemRow(const QRect& r, UiState state, const QImage& icon = QImage());                        // the Bag's and the Shop's; words from ItemWords on
    static constexpr int ItemWords = 43;                                                               // the game's pixels
    // A button; on / off (on: the player's colour); with an icon its words stand at the left
    void pill(const QRect& r, const QString& words, UiState state, Align align = Centre, const QImage& icon = QImage());
    void toggle(const QRect& r, const QString& words, bool on, bool picked, const QImage& icon = QImage());
    void tab(const QRect& r, const QString& words, bool on);
    // cut: its corners', the game's pixels (9 on Close, 43 wide); sign: "sign.close", "sign.back", ...
    void octagon(const QRect& r, int cut, UiState state, const char* sign = nullptr) { octagon(r, cut, UiColours::OctagonOf(state, rosa), sign); }
    void octagon(const QRect& r, int cut, const UiColours::Octagon& tone, const char* sign = nullptr);
    void scrollBar(const QRect& r, int first, int seen, int all);                                      // no handle while all is seen
    // ... its handle as long as the part that is seen; a page's text or a list of our own
    void scrollBar(const QRect& r, int first, int seen, int all, const UiColours::Scroll& tone);
    // Over and under a list, the game's own (8 of its pixels wide and high; at 4): there is more that way. more false: faint, the list ends here
    void moreArrow(QPoint at, bool down, bool more = true);
    void moreAside(QPoint at, bool right);                      // ... turned, for what goes on to the left or the right
    void bar(const QRect& r, int now, int most, const UiColours::Bar& tone);                           // HP (UiColours::Hp), EXP, EVs

    // Where a stack of `count` answers stands, the last at the bottom right corner `end`: YES over NO
    static std::vector<QRect> Stack(QPoint end, int count, QSize each);

private:
    UiType letters() const { return {UiType::Body.face, dot}; }   // a control's: as large as its own pixels
    QRect lineIn(const QRect& r, int lower = 0) const;
    void words(const QRect& r, int from, const QString& words, UiInk ink, Align align, const QImage& icon, qreal iconOpacity);
    void known(const QString& words, UiType type) const;          // says so when the font lacks a sign of ours
    void whole(const QRect& r, const char* what) const;           // says so when `r` isn't
    void fill(const QRegion& region, const QRect& r, const UiGround& ground);
    QPainter& p;
    const RomArt& art;
    const bool rosa;
    const int dot;
};

#endif
