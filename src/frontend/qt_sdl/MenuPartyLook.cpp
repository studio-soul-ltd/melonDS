#include "MenuPartyLook.h"

#include <algorithm>
#include <functional>
#include <map>
#include <string>

#include "AffixRoom.h"
#include "MonShapes.h"
#include "UiScroll.h"

using namespace BagShapes;
using MonShapes::Fine;
using MonShapes::RarityWord;

// What only the party has
namespace PartyColours
{
constexpr UiInk Able = {0xFF88F088, 0xFF103010}, NotAble = {0xFFA8A8B8, 0xFF202030}, Learned = {0xFFF8D030, 0xFF584000};
constexpr UiInk Count = {0xFFA8A4C8, 0xFF101020};
// the tier's plate: its ground, its words' shade, and the shade of its word under another's plate
struct Plate { QRgb ground, shade, under; };
constexpr Plate PlateOf[] = {{0xFF38384C, 0xFF101020, 0xFF101010}, {0xFF1A5A2C, 0xFF082810, 0xFF082810}, {0xFF14497D, 0xFF102850, 0xFF102850}, {0xFF8C2440, 0xFF300810, 0xFF300810}, {0xFF80500C, 0xFF402000, 0xFF402000}};
constexpr QRgb PlateWords = 0xFFF8F8F8;
constexpr QRgb HpGround = 0xFF303030, HpWord = 0xFFF8C800, StatusWord = 0xFFF8F8F8;
const std::map<QString, QRgb> StatusGrounds = {{"PSN", 0xFFA040A0}, {"SLP", 0xFF707888}, {"BRN", 0xFFD05030}, {"FRZ", 0xFF3888B0}, {"PAR", 0xFFA88018}, {"FNT", 0xFF801828}};
// the paper beside the cards, and what stands on it besides UiInks
constexpr QRgb PaperLine = 0xFFC3C3C3;
constexpr UiInk Before = {0xFFFFFFFF, 0xFF808890}, After = {0xFFFFFFFF, 0xFF3A8CFF}, Gone = {0xFF9A9A9A, 0xFFE0E0E0};
constexpr QRgb Asking = 0x80000000;            // the page behind the list of what to give
constexpr QRgb GiveRim = 0xFFA8C8F8;
constexpr qreal Faded = 0.6, Off = 0.45;
}
using namespace PartyColours;

namespace
{
constexpr int Line = 30, LineStep = 36;        // UiType::Note's, and from one to the next

// ---- where things stand ----------------------------------------------------------------------------
constexpr int Above = 12, CardHigh = 232;      // of a Pokemon's picture, over its card; the card as approved
constexpr QRect TierPlace(224, 76, 420, 46);
constexpr int SideX = 1242, SideWide = 608, ButtonGap = 16;
constexpr QRect Asks(1250, 74, 600, UiPrompts::High);
constexpr int OctagonWide = 128, GiveAcross = 140;

// On 1080 rows as approved. A low page keeps the three rows of cards and every button: they get lower, no letter smaller
struct PartyPlaces : Frame
{
    explicit PartyPlaces(const UiPage& page) : Frame(page), phone(page.onPhone()), finger(page.finger()), asks(Asks.translated(0, -lifted)), say(78, message.y(), 808, 86), prompts(900, message.y() + 16, 744, UiPrompts::High)
    {
        if (!low) return;
        cards = top + 6;
        foot = say.y() - 10;
        cardHigh = std::min(CardHigh, (foot - cards - 2 * Above) / 3 / 2 * 2);
        headHigh = 120;
        gap = 10;
        // (the most there is on the right: five rows of buttons, two of them under a heading)
        buttonStep = std::min(buttonStep, (foot - cards - headHigh - gap - 2 * LineStep) / 5 / 2 * 2);
        buttonHigh = std::min(buttonHigh, buttonStep - 12);
        heldWords = 146;
        heldLeast = 144;
    }
    QRect card(int i) const
    {
        const int down = low ? i / 2 * (cardHigh + Above) : i / 2 == 0 ? 0 : i / 2 == 1 ? 256 : 510;
        return QRect(78 + i % 2 * 578, cards + down, 556, cardHigh);
    }
    QRect side() const { return QRect(SideX, cards - Above, SideWide, foot + 2 - cards + Above); }
    QRect head() const { return QRect(SideX, cards, SideWide, headHigh); }

    const bool phone;              // the tier in letters that can be read there
    const int finger;              // between two affixes that it holds
    const QRect asks, say, prompts;
    int cards = 154, foot = 902;   // the first card; where the paper and the buttons end
    int cardHigh = CardHigh, headHigh = 192, gap = 18, buttonHigh = 76, buttonStep = 92, heldWords = 182, heldLeast = 280;
};

// An item with a paper under it has no room for its own words on a low page: the paper says what it does here
bool HeldSpeaks(const PartyPlaces& at, const PartyView& v) { return !at.low || v.paper.empty(); }

QRect HeldAt(const RomArt& art, const PartyPlaces& at, const PartyView& v)
{
    const int lines = HeldSpeaks(at, v) ? int(UiText::Wrap(art, v.held.words, SideWide - 48, UiType::Note).size()) : 0;
    return QRect(at.head().topLeft(), QSize(SideWide, std::max(at.heldLeast, lines ? at.heldWords + LineStep * lines + 14 : 0)));
}

// Where the right side's buttons begin
int ButtonsFrom(const RomArt& art, const PartyPlaces& at, const PartyView& v)
{
    if (v.head) return at.cards + at.headHigh + at.gap;
    const QRect held = HeldAt(art, at, v);
    return held.y() + held.height() + at.gap + 4;
}

// The buttons from `from` down: each one's place, and its section's heading over the first of it
struct Placed { QRect button, heading; };
std::vector<Placed> ButtonsAt(const PartyPlaces& on, const std::vector<PartyView::Button>& buttons, int from)
{
    std::vector<Placed> at;
    QString section;
    int y = from;
    for (size_t i = 0; i < buttons.size(); i++)
    {
        const PartyView::Button& b = buttons[i];
        const int cols = b.col < 0 ? 1 : b.cols, col = std::max(0, b.col), wide = (SideWide - (cols - 1) * ButtonGap) / cols;
        Placed one{QRect(SideX + col * (wide + ButtonGap), y, wide, on.buttonHigh), QRect()};
        // (beside each other in a row, each under its own heading)
        const bool heads = !b.section.isEmpty() && b.section != section, first = col == 0;
        if (heads && first) y += i == 0 ? 40 : LineStep;
        if (heads) one.heading = QRect(one.button.x(), y - (i == 0 ? 40 : LineStep), wide, 26);
        one.button.moveTop(y);
        section = b.section;
        if (col == cols - 1) y += on.buttonStep;
        at.push_back(one);
    }
    return at;
}

// ---- the paper beside the cards --------------------------------------------------------------------
constexpr int PaperIn = 24, PaperGap = 28, PaperEnd = 48;
constexpr int PaperLeast = 12;                 // under the last line of one beneath an item, which can't get wider: a line more, and less air

// A part as it is drawn: its words broken into lines. quiet: an affix's subtitle, and where its numbers come from
struct LaidPart
{
    struct Line { QString words; bool quiet = false; };
    PaperPart part;
    std::vector<Line> lines;
    bool beside = false;   // its subtitle stands after its name (AffixRoom.h)
    QRect at;

    bool onlyName() const { return part.kind == PaperPart::Kind::Affix && lines.empty(); }
};

int NameGap(bool tight) { return tight ? 6 : 18; }   // between an affix's name and its words

// finger: what it needs between two affixes it can hold; 0: a mouse does
int Between(const LaidPart& above, const LaidPart& below, int finger, bool tight)
{
    using Kind = PaperPart::Kind;
    const Kind over = above.part.kind, under = below.part.kind;
    if (finger && above.part.affix >= 0 && below.part.affix >= 0 && (above.onlyName() || below.onlyName())) return finger - Line;
    if (over == Kind::Section) return 10;
    if (under == Kind::Section) return over == Kind::Who ? 24 : 38;
    if (over == Kind::Number && under == Kind::Number) return LineStep - Line;
    if (above.onlyName() && below.onlyName()) return LineStep - Line;
    return under == Kind::Affix ? (tight ? 16 : 34) : 18;
}

constexpr int NameSpace = 8;   // after a name, before what stands beside it

// How far an affix's name goes, with "stays." after it
int AfterName(const RomArt& art, const PaperPart& p)
{
    const auto wide = [&](const QString& words) { return words.isEmpty() ? 0 : UiText::Width(art, words, UiType::Note) + NameSpace; };
    return wide(p.words) + wide(p.behind);
}

// `paper` in lines so wide, and how high each part is with them
std::vector<LaidPart> InLines(const RomArt& art, const MonPaper& paper, int wide, const AffixRoom& as)
{
    std::vector<LaidPart> parts;
    for (const PaperPart& p : paper)
    {
        LaidPart one{p, {}, as.beside && !p.subtitle.isEmpty(), QRect()};
        if (one.beside && AfterName(art, p) + UiText::Width(art, p.subtitle, UiType::Note) > wide)
        {
            one.beside = false;
            one.part.subtitle.clear();
        }
        if (as.unbroken) one.part.text.replace('\n', ' ');
        const auto add = [&](const QString& words, bool quiet) { for (const QString& line : UiText::Wrap(art, words, wide, UiType::Note)) one.lines.push_back({line, quiet}); };
        if (p.kind == PaperPart::Kind::Words) add(p.words, false);
        if (p.kind == PaperPart::Kind::Affix)
        {
            if (!one.beside) add(one.part.subtitle, true);
            add(one.part.text, false);
            add(one.part.split, true);
        }
        const int lines = int(one.lines.size()), words = std::max(0, lines * LineStep - (LineStep - Line));
        const int high = p.kind == PaperPart::Kind::Section ? 26 : p.kind == PaperPart::Kind::Words ? words : words ? Line + NameGap(as.closer) + words : Line;
        one.at.setSize(QSize(wide, high));
        parts.push_back(std::move(one));
    }
    return parts;
}

// all: a phone's paper that is longer than the page, how long; then `view` is what shows of it, its sign's column too
// tight: with less air between its lines
struct Laid { QRect paper; std::vector<LaidPart> parts; bool fits = true; QRect view; int all = 0; bool tight = false; };

constexpr int PaperEdge = 4;                   // its line

// One long column over a column of the cards, that scrolls. The paper ends in the middle of a line, so it is seen to go on
Laid LayLong(const RomArt& art, const PartyPlaces& on, const MonPaper& paper, int top, int finger)
{
    constexpr int Left = 656, All = SideX + SideWide - Left, Wide = All - 2 * PaperIn - UiScroll::Wide;
    Laid laid;
    laid.parts = InLines(art, paper, Wide, {});
    const int room = on.foot - PaperEdge;
    int y = top + PaperIn, end = room;
    for (size_t i = 0; i < laid.parts.size(); i++)
    {
        LaidPart& one = laid.parts[i];
        if (i) y += Between(laid.parts[i - 1], one, finger, false);
        one.at.moveTo(Left + PaperIn, y);
        const auto cut = [&](int line) { if (line + Line / 2 <= room) end = line + Line / 2; };
        const int first = one.part.kind == PaperPart::Kind::Words ? 0 : Line + NameGap(false);
        if (first) cut(y);
        for (int k = 0; k < int(one.lines.size()); k++) cut(y + first + k * LineStep);
        y += one.at.height();
    }
    laid.paper = QRect(Left, top, All, (end + PaperEdge - top) / 2 * 2);
    laid.view = laid.paper.adjusted(PaperEdge, PaperEdge, -PaperEdge, -PaperEdge);
    laid.all = y + PaperIn - laid.view.y();
    return laid;
}

// Its parts from the top down in so many columns: a paper as wide as the right side, over a column of the cards, or two
Laid LayColumns(const RomArt& art, const PartyPlaces& on, const MonPaper& paper, int top, bool whole, int finger, int columns, const AffixRoom& as)
{
    constexpr int Lefts[] = {1242, 656, 78};
    const int left = Lefts[columns - 1], all = SideX + SideWide - left, wide = (all - 2 * PaperIn - (columns - 1) * PaperGap) / columns, foot = on.foot - (whole ? PaperIn : PaperLeast);
    Laid laid;
    laid.parts = InLines(art, paper, wide, as);
    laid.tight = as.closer;
    int column = 0, y = top + PaperIn, lowest = y;
    for (size_t i = 0; i < laid.parts.size(); i++)
    {
        LaidPart& one = laid.parts[i];
        const bool first = y == top + PaperIn;
        const int high = one.at.height(), from = first ? y : y + Between(laid.parts[i - 1], one, finger, as.closer);
        // (a heading stays with what follows it)
        const int with = one.part.kind == PaperPart::Kind::Section && i + 1 < laid.parts.size() ? high + 10 + laid.parts[i + 1].at.height() : high;
        y = from;
        if (from + with > foot && !first && column + 1 < columns) { column++; y = top + PaperIn; }
        else if (from + with > foot) laid.fits = false;
        // (what has no room even so stops at the foot: `fits` says it)
        one.at = QRect(left + PaperIn + column * (wide + PaperGap), y, wide, std::clamp(foot - y, 0, high));
        y += high;
        lowest = std::max(lowest, y);
    }
    const int end = std::min(on.foot, lowest + (whole ? PaperEnd : PaperIn));
    laid.paper = QRect(left, top, all, (end - top) / 2 * 2);
    return laid;
}

// `whole`: in as many columns as it needs. A phone's that is longer even so scrolls. Elsewhere its affixes' words give way
Laid Lay(const RomArt& art, const PartyPlaces& on, const MonPaper& paper, int top, bool whole, bool byFinger)
{
    const int finger = byFinger ? on.finger : 0, most = whole ? 3 : 1;
    const auto lay = [&](int columns, const AffixRoom& as) { return LayColumns(art, on, paper, top, whole, finger, columns, as); };
    Laid laid;
    for (int columns = 1; columns <= most; columns++)
        if (laid = lay(columns, {}); laid.fits) return laid;
    if (whole && on.phone) return LayLong(art, on, paper, top, finger);
    if (std::none_of(paper.begin(), paper.end(), [](const PaperPart& p) { return AffixRoom::CanGive(p.subtitle, p.text); })) return laid;
    return AffixRoom::GiveWay(std::move(laid), [&](const AffixRoom& as) { return lay(most, as); });
}

void DrawSheet(UiPainter& ui, const QRect& r)
{
    ui.fill(QRect(r.x() + 2, r.y() + r.height(), r.width() - 2, 4), UiColours::BoxShadow);
    ui.fill(r, UiColours::Black);
    ui.fill(r.adjusted(2, 2, -2, -2), PaperLine);
    ui.fill(r.adjusted(4, 4, -4, -4), UiColours::Box);
}

// "20 > 32" at the right end of `r`, or from its left; what there is stays alone when nothing becomes of it
void DrawChange(UiPainter& ui, const QRect& r, const QString& now, UiInk nowInk, const QString& then, UiInk thenInk, UiPainter::Align align)
{
    constexpr int Gap = 12;
    const int first = ui.width(now, UiType::Note), more = then.isEmpty() ? 0 : Gap + ArrowWide + Gap + ui.width(then, UiType::Note);
    int x = align == UiPainter::Right ? r.x() + r.width() - first - more : r.x();
    ui.text(QRect(x, r.y(), first, r.height()), now, then.isEmpty() ? thenInk : nowInk, UiType::Note);
    if (then.isEmpty()) return;
    x += first + Gap;
    Arrow(ui, QPoint(x, r.y()), nowInk.letter);
    x += ArrowWide + Gap;
    ui.text(QRect(x, r.y(), r.x() + r.width() - x, r.height()), then, thenInk, UiType::Note);
}

void DrawPart(UiPainter& ui, const RomArt& art, const LaidPart& one, bool tight)
{
    const PaperPart& p = one.part;
    const QRect& r = one.at;
    using Kind = PaperPart::Kind;
    using Tone = PaperPart::Tone;
    const QRect line(r.x(), r.y(), r.width(), Line);
    if (r.height() < std::min(26, Line)) return;
    if (p.kind == Kind::Section) return ui.heading(r, p.words, p.tone == Tone::Now ? After : Before, PaperLine);
    if (p.kind == Kind::Who)
    {
        const int wide = ui.text(line, UiLine{{p.words, UiInks::Ink, true}}, UiType::Note) + 12;
        if (!p.now.isEmpty()) DrawChange(ui, line.adjusted(wide, 0, 0, 0), p.now, Gone, p.then, UiInks::Name, UiPainter::Left);
        return;
    }
    if (p.kind == Kind::Number)
    {
        ui.text(line, p.words, UiInks::Soft, UiType::Note);
        return DrawChange(ui, line, p.now, UiInks::Soft, p.then, p.then.isEmpty() ? UiInks::Ink : UiInks::Green, UiPainter::Right);
    }
    const UiInk ink = p.tone == Tone::Alarm || p.tone == Tone::Suffix ? UiInks::Red : p.tone == Tone::Prefix || p.tone == Tone::Now ? UiInks::Name : p.tone == Tone::Gone ? Gone : UiInks::Soft;
    int y = r.y();
    if (p.kind == Kind::Affix)
    {
        const int wide = ui.text(line, p.words, ink, UiType::Note) + NameSpace;
        if (!p.behind.isEmpty()) ui.text(line.adjusted(wide, 0, 0, 0), p.behind, UiInks::Soft, UiType::Note);
        if (one.beside) ui.text(line.adjusted(AfterName(art, p), 0, 0, 0), p.subtitle, Gone, UiType::Note);
        y += Line + NameGap(tight);
    }
    for (const LaidPart::Line& l : one.lines)
    {
        if (y + Line > r.y() + r.height()) return;
        ui.text(QRect(r.x(), y, r.width(), Line), l.words, p.kind == Kind::Words ? ink : l.quiet ? Gone : UiInks::Soft, UiType::Note);
        y += LineStep;
    }
}

void AddPart(PictureKey& key, const PaperPart& p) { key << p.kind << p.tone << p.words << p.behind << p.subtitle << p.text << p.split << p.now << p.then; }

void AddPart(PictureKey& key, const LaidPart& one)
{
    AddPart(key, one.part);
    key << one.beside;
}

template <class Parts>
void AddPaper(PictureKey& key, const Parts& paper)
{
    key << paper.size();
    for (const auto& p : paper) AddPart(key, p);
}

// ---- the cards -------------------------------------------------------------------------------------
// What `draw` draws in `r`, all of it as faint
void Faint(UiPainter& ui, const RomArt& art, bool rosa, const QRect& r, qreal shows, const std::function<void(UiPainter&)>& draw)
{
    QImage img(r.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(0);
    QPainter p(&img);
    p.save();
    p.translate(-r.topLeft());
    UiPainter into(p, art, rosa);
    draw(into);
    p.restore();
    p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    p.fillRect(img.rect(), QColor(0, 0, 0, qRound(255 * shows)));
    p.end();
    ui.picture(r.topLeft(), 1, img);
}

// What stands before the HP bar: "HP", or what ails it. Four rows a letter
void DrawAil(UiPainter& ui, QPoint at, const QString& status)
{
    if (status.isEmpty()) return ui.pixels(at, 2, {"###########", "##y#y#yy###", "##yyy#y#y##", "##y#y#yy###", "##y#y#y####", "###########"}, {{'#', HpGround}, {'y', HpWord}});
    constexpr int Wide = 16, High = 6;
    static const std::map<QChar, std::vector<const char*>> Letters = {
        {'A', {"#y#", "y#y", "yyy", "y#y"}}, {'B', {"yy#", "yyy", "y#y", "yyy"}}, {'F', {"yyy", "y##", "yy#", "y##"}}, {'L', {"y##", "y##", "y##", "yyy"}}, {'N', {"y##y", "yy#y", "y#yy", "y##y"}},
        {'P', {"yy#", "y#y", "yy#", "y##"}}, {'R', {"yy#", "y#y", "yy#", "y#y"}}, {'S', {"#yy", "y##", "##y", "yy#"}}, {'T', {"yyy", "#y#", "#y#", "#y#"}}, {'Z', {"yyy", "##y", "y##", "yyy"}}};
    const auto ground = StatusGrounds.find(status);
    ui.fill(QRect(at, QSize(Wide * 2, High * 2)), ground == StatusGrounds.end() ? HpGround : ground->second);
    int x = 2;
    for (QChar sign : status)
        if (const auto letter = Letters.find(sign); letter != Letters.end())
        {
            ui.pixels(at + QPoint(x * 2, 2), 2, letter->second, {{'y', StatusWord}});
            x += int(std::char_traits<char>::length(letter->second[0])) + 1;
        }
}

void DrawTypes(UiPainter& ui, QPoint at, const std::array<QImage, 2>& types)
{
    for (int i = 0; i < 2; i++)
        if (!types[i].isNull()) ui.picture(at + QPoint(68 * i, 0), 2, types[i]);
}

void DrawFace(UiPainter& ui, const QRect& r, const PartyCard& c, UiState state)
{
    const int bar = r.height() < CardHigh ? 118 : 132, line = r.height() < CardHigh ? r.height() - 42 : 164;   // (lower, all of it moves together)
    ui.card(r, r.height() - bar + 4, state);
    if (!c.there) return;
    ui.picture(r.topLeft() + QPoint(8, -Above), 4, c.picture);
    // the tag or the rarity at the right, then the name with what room is left
    const QRect tag(r.x() + 300, r.y() + 24, 228, 26);
    using Tag = PartyCard::Tag;
    struct Said { const char* words; UiInk ink; };
    const Said said = c.tag == Tag::Able ? Said{"Able", Able} : c.tag == Tag::NotAble ? Said{"Not able", NotAble} : c.tag == Tag::Learned ? Said{"Learned", Learned} : Said{"Moving", UiInks::White};
    const int right = c.tag != Tag::None ? ui.text(tag, said.words, said.ink, UiType::Small, UiPainter::Right) : c.rarity >= 0 && !c.egg ? ui.rarity(tag, c.rarity, RarityWord(c.rarity), UiPainter::Right) : 0;
    const QString sign = c.gender == 0 ? "♂" : c.gender == 1 ? "♀" : "";
    const int signWide = sign.isEmpty() || c.egg ? 0 : ui.width(sign) + 8, room = tag.x() + tag.width() - right - (right ? 12 : 0) - (r.x() + 144);
    const int nameWide = ui.text(QRect(r.x() + 144, r.y() + 14, room - signWide, 44), UiLine{{c.name, UiInks::White, true}});
    const QRect second(r.x() + 144, r.y() + 62, 384, Line);
    if (c.egg) { ui.text(second, "It won't hatch for a while.", UiInks::VioletDim, UiType::Note); return; }
    if (signWide) ui.text(QRect(r.x() + 144 + nameWide + 8, r.y() + 14, signWide, 44), sign, UiInks::Player(c.gender == 1));
    ui.text(second, QString("Lv.%1").arg(c.level), UiInks::White, UiType::Note);
    const QRect item(r.x() + 240, r.y() + 62, 288, Line);
    if (c.item.isEmpty()) ui.text(item, "no item", UiInks::VioletDim, UiType::Note, UiPainter::Right);
    else
    {
        const int wide = ui.text(item, c.item, UiInks::White, UiType::Note, UiPainter::Right);
        ui.picture(QPoint(item.x() + item.width() - wide - 68, item.y() + item.height() / 2 - 32), 2, c.itemPicture);
    }
    DrawAil(ui, r.topLeft() + QPoint(26, bar), c.status);
    const int from = c.status.isEmpty() ? 52 : 62;
    ui.bar(QRect(r.x() + from, r.y() + bar, 528 - from, 12), c.hp, c.maxHp, UiColours::Hp(c.hp, c.maxHp));
    DrawTypes(ui, r.topLeft() + QPoint(26, line), c.types);
    const QRect strip(r.x() + 26, r.y() + line, 502, Line);
    ui.text(strip, QString("%1/%2").arg(c.hp).arg(c.maxHp), UiInks::White, UiType::Note, UiPainter::Right);
    const QRect middle = strip.adjusted(146, 0, -112, 0);
    if (!c.gain.isEmpty()) ui.text(middle, c.gain, Able, UiType::Note, UiPainter::Centre);
    else if (c.rarityBelow) ui.rarity(middle, std::max(0, c.rarity), RarityWord(c.rarity), UiPainter::Centre);
}

void DrawCard(UiPainter& ui, const RomArt& art, bool rosa, const PartyView& v, const PartyPlaces& at, int i, bool picked)
{
    const PartyCard& c = v.cards[i];
    const QRect r = at.card(i);
    const auto face = [&](UiPainter& into) { DrawFace(into, r, c, !c.there ? UiState::Locked : picked ? UiState::Picked : UiState::Plain); };
    if (c.faded && !picked) Faint(ui, art, rosa, r.adjusted(0, -Above, 0, 0), Faded, face);
    else face(ui);
}

// ---- the page --------------------------------------------------------------------------------------
void DrawTier(UiPainter& ui, const PartyView::Tier& t, const PartyPlaces& at)
{
    if (!t.known) return;
    static const std::vector<const char*> Shapes[] = {
        {".......", ".......", "..###..", "..###..", "..###..", ".......", "......."}, {"...#...", "...#...", "..###..", "..###..", ".#####.", ".#####.", "#######"},
        {"#######", "#######", "#######", "#######", "#######", "#######", "#######"}, {"...#...", "..###..", ".#####.", "#######", ".#####.", ".#####.", "..###.."},
        {"...#...", ".#####.", "#######", "#######", "#######", ".#####.", "...#..."}};
    const int tier = std::clamp(t.tier, 0, 4);
    if (at.phone)
    {
        // in one line beside the page's title, in its letters
        const QRect line(224, at.asks.y() + 12, at.asks.x() - 224, Line), plate(line.x(), line.y() - 6, 52 + ui.width(t.words, UiType::Note), 34);
        ui.fill(plate, UiColours::Black);
        ui.fill(plate.adjusted(2, 2, -2, -2), PlateOf[tier].ground);
        ui.pixels(plate.topLeft() + QPoint(10, 6), 3, Shapes[tier], {{'#', PlateWords}});
        ui.text(QRect(plate.x() + 40, line.y(), plate.width() - 40, Line), t.words, UiInk{PlateWords, PlateOf[tier].shade}, UiType::Note);
        int x = plate.x() + plate.width() + 16;
        const auto word = [&](const QString& words, UiInk ink) { x += ui.text(QRect(x, line.y(), line.x() + line.width() - x, Line), words, ink, UiType::Note); };
        word(t.next < 0 ? QString("the highest") : t.count, Count);
        if (t.next >= 0) word(t.nextWord, UiInk{UiInks::Rarity(std::clamp(t.next, 0, 4)).letter, PlateOf[std::clamp(t.next, 0, 4)].under});
        if (t.partners) word(", partner's", Count);
        return;
    }
    const QRect plate(TierPlace.topLeft(), QSize(36 + ui.width(t.words, Fine), 26));
    ui.fill(plate, UiColours::Black);
    ui.fill(plate.adjusted(2, 2, -2, -2), PlateOf[tier].ground);
    ui.pixels(plate.topLeft() + QPoint(8, 6), 2, Shapes[tier], {{'#', PlateWords}});
    ui.text(plate.adjusted(28, 2, 0, -2), t.words, UiInk{PlateWords, PlateOf[tier].shade}, Fine);
    if (t.partners) ui.text(QRect(plate.x() + plate.width() + 12, plate.y() + 2, 240, 22), "from your partner", Count, Fine);
    const QRect under(plate.x() + 2, plate.y() + 26, 240, 18);
    if (t.next < 0) { ui.text(under, "the highest tier", Count, Fine); return; }
    const int wide = ui.text(under, t.count, Count, Fine), next = std::clamp(t.next, 0, 4);
    ui.text(under.adjusted(wide, 0, 0, 0), t.nextWord, UiInk{UiInks::Rarity(next).letter, PlateOf[next].under}, Fine);
}

void DrawSide(UiPainter& ui, const RomArt& art, bool rosa, const PartyView& v, const PartyPlaces& on)
{
    const bool low = on.low;
    if (v.head)
    {
        const PartyCard& c = v.cards[std::clamp(v.picked, 0, 5)];
        ui.card(on.head(), low ? 40 : 60, UiState::Plain);
        if (c.there)
        {
            const QPoint at = on.head().topLeft();
            ui.picture(at + QPoint(12, -Above), 4, c.picture);
            const QRect name(at.x() + 152, at.y() + 12, 440, 44);
            const int wide = ui.text(name.adjusted(0, 0, -100, 0), UiLine{{c.name, UiInks::White, true}});
            if (!c.egg)
            {
                ui.text(QRect(name.x() + wide + 12, name.y() + 14, 100, Line), QString("Lv.%1").arg(c.level), UiInks::White, UiType::Note);
                DrawTypes(ui, at + QPoint(152, 68), c.types);
                ui.text(low ? QRect(at.x() + 298, at.y() + 70, 294, Line) : QRect(at.x() + 152, at.y() + 138, 440, Line), v.ability, UiInks::Violet, UiType::Note);
            }
        }
    }
    else
    {
        const QRect r = HeldAt(art, on, v);
        DrawSheet(ui, r);
        ui.icon(r.topLeft() + QPoint(76, 72), 4, v.held.picture);
        const QRect line(r.x() + 156, r.y() + 30, r.width() - 176, Line);
        ui.text(line, v.held.name, UiInks::Ink, UiType::Note);
        ui.text(line.translated(0, 40), v.held.second, v.held.move ? UiInks::Name : UiInks::Soft, UiType::Note);
        if (v.held.move)
        {
            ui.picture(line.topLeft() + QPoint(0, 80), 2, v.held.type);
            ui.text(line.translated(0, 80).adjusted(80, 0, 0, 0), v.held.facts, UiInks::Soft, UiType::Note);
        }
        if (HeldSpeaks(on, v)) ui.paragraph(QRect(r.x() + 24, r.y() + on.heldWords, r.width() - 48, r.height() - on.heldWords), v.held.words, UiInks::Soft, UiType::Note, LineStep - Line);
    }
    const std::vector<Placed> at = ButtonsAt(on, v.buttons, ButtonsFrom(art, on, v));
    for (size_t i = 0; i < at.size(); i++)
    {
        const PartyView::Button& b = v.buttons[i];
        if (!at[i].heading.isEmpty()) ui.heading(at[i].heading, b.section.toUpper());
        const auto pill = [&](UiPainter& into) { into.pill(at[i].button, b.words, b.state, UiPainter::Left, b.icon); };
        if (v.off) Faint(ui, art, rosa, at[i].button, Off, pill);
        else pill(ui);
    }
}

void AddSide(PictureKey& key, const PartyView& v)
{
    key << v.head << v.off << v.buttons.size();
    for (const PartyView::Button& b : v.buttons) key << b.words << b.section << b.icon.cacheKey() << b.state << b.col << b.cols;
    if (v.head)
    {
        key << v.ability;
        v.cards[std::clamp(v.picked, 0, 5)].add(key);
    }
    else key << v.held.picture.cacheKey() << v.held.type.cacheKey() << v.held.name << v.held.second << v.held.facts << v.held.words << v.held.move << v.paper.empty();
}

void DrawFoot(UiPainter& ui, const PartyView& v, const PartyPlaces& at)
{
    Said(ui, v.said, QString(), at.say);
    ui.octagon(at.close, 9, UiState::Plain, "sign.close");
    ui.octagon(at.back, 9, UiState::Plain, "sign.back");
}

// `all` without `hole`, in up to four pieces
std::vector<QRect> Around(const QRect& all, const QRect& hole)
{
    if (hole.isEmpty()) return {all};
    const int right = hole.x() + hole.width(), foot = hole.y() + hole.height();
    return {QRect(all.x(), all.y(), all.width(), hole.y() - all.y()), QRect(all.x(), foot, all.width(), all.y() + all.height() - foot), QRect(all.x(), hole.y(), hole.x() - all.x(), hole.height()),
            QRect(right, hole.y(), all.x() + all.width() - right, hole.height())};
}

// ---- what to give ---------------------------------------------------------------------------------
void PaintGive(QPainter& p, UiPage& page, const PartyView::Give& g)
{
    const PartyLook::GivePlaces at(page, g.all);
    const QRect &panel = at.panel, &list = at.list;
    page.touch("party.give.window", panel);
    page.piece(panel, PictureKey("party.give") << g.title << g.name << g.words << g.items.empty() << g.top << g.pushed << g.all, [&](UiPainter& ui) {
        ui.panel(panel, UiGround::Blueprint(), GiveRim);
        ui.text(QRect(panel.x() + 38, panel.y() + 34, panel.width() - 80, Line), UiLine{{g.title, UiInks::Title, true}}, UiType::Note);
        if (g.items.empty()) ui.text(QRect(list.x(), panel.y() + 140, list.width() - 4, Line), "Nothing in the Bag can be held.", UiInks::Violet, UiType::Note, UiPainter::Centre);
        ui.text(at.name, g.name, UiInks::White, UiType::Note);
        ui.paragraph(QRect(at.name.x(), at.name.y() + 40, at.name.width(), 130), g.words, UiInks::Violet, UiType::Note, 2);
        ui.pill(at.back, "BACK", UiState::Plain);
        constexpr int Hundred = 100;   // (a list on its way stands between two rows)
        if (!at.bar.isEmpty()) ui.scrollBar(at.bar, qRound((g.top + g.pushed) * Hundred), PartyLook::GiveRows * Hundred, g.all * Hundred, UiColours::ScrollBlue);
    });
    page.touch("party.give.back", at.back);
    const QPointF up(0, -g.pushed * PartyLook::GiveStep);
    const QRectF seen = page.toWindow(list);
    p.save();
    if (g.pushed > 0) p.setClipRect(seen, Qt::IntersectClip);
    for (int i = 0; i < int(g.items.size()); i++)
    {
        const PartyView::Give::Item& item = g.items[i];
        const QRect one(list.x() + i % PartyLook::GiveColumns * GiveAcross, list.y() + i / PartyLook::GiveColumns * PartyLook::GiveStep, OctagonWide, 162), button(one.topLeft(), QSize(OctagonWide, OctagonWide));
        const bool picked = i == g.picked;
        page.piece(one, PictureKey("party.gift") << item.picture.cacheKey() << item.count << picked, [&](UiPainter& ui) {
            ui.octagon(button, 10, picked ? UiState::Picked : UiState::Plain);
            ui.icon(QPoint(button.x() + OctagonWide / 2, button.y() + OctagonWide / 2), 4, item.picture);
            ui.text(QRect(one.x() + 8, one.y() + 132, OctagonWide - 16, Line), item.count, UiInks::White, UiType::Note, UiPainter::Centre);
        }, UiPage::Middle, up);
        if ((page.toWindow(one).translated(up * page.unit()) & seen).height() > page.unit() * PartyLook::GiveStep / 4) page.touch(item.target, one, UiPage::Middle, up);
    }
    p.restore();
}
}

void PartyCard::add(PictureKey& key) const
{
    key << there << egg << name << status << gender << level << hp << maxHp << picture.cacheKey() << itemPicture.cacheKey() << types[0].cacheKey() << types[1].cacheKey() << item << rarity << tag << faded << gain << rarityBelow;
}

QRect PartyLook::TierAt(const UiPage& page)
{
    const PartyPlaces at(page);
    return at.phone ? QRect(TierPlace.x(), at.asks.y() + 4, at.asks.x() - TierPlace.x(), TierPlace.height()) : TierPlace;
}

PartyLook::GivePlaces::GivePlaces(const UiPage& page, int all)
{
    const int rows = std::clamp(all, 1, GiveRows);
    const QSize seen(GiveColumns * GiveAcross - (GiveAcross - OctagonWide), rows * GiveStep - (GiveStep - 162));
    if (page.onPhone())
    {
        constexpr int In = 38, ListIn = 84, Beside = 500, Gap = 28, BackHigh = 76, WordsHigh = 180;
        const QSize size(In + seen.width() + UiScroll::Wide + Gap + Beside + In, ListIn + std::max(seen.height(), WordsHigh + BackHigh) + In);
        panel = QRect(QPoint((PixelCanvas::Wide - size.width()) / 2, (page.high() - size.height()) / 4 * 2), size);
        list = QRect(panel.topLeft() + QPoint(In, ListIn), seen);
        scroll = list.adjusted(0, 0, UiScroll::Wide, 0);
        name = QRect(scroll.x() + scroll.width() + Gap, list.y() + 4, Beside, Line);
        back = QRect(name.x(), panel.y() + panel.height() - In - BackHigh, Beside, BackHigh);
        return;
    }
    const int high = 500 + (rows - 1) * GiveStep;
    panel = QRect(510, all <= 1 ? 214 : (PixelCanvas::High - high) / 2, 900, high);
    const int foot = panel.y() + panel.height() - 500;
    list = QRect(panel.topLeft() + QPoint(38, 90), seen);
    name = QRect(panel.x() + 38, foot + 310, 510, Line);
    back = QRect(panel.x() + 566, foot + 386, 296, 76);
    if (all <= GiveRows) return;
    bar = QRect(panel.x() + 872, list.y(), 12, list.height());
    barFelt = bar.adjusted(-6, -10, 16, 10);   // (as far as the list on its left, and the panel's edge)
}

// The view's paper where it goes: in the right side's place, or under the item's buttons
static Laid LayPaper(const RomArt& art, const PartyPlaces& at, const PartyView& v)
{
    const int top = v.whole ? at.cards : ButtonsFrom(art, at, v) + at.buttonHigh + at.gap + 4;
    return Lay(art, at, v.paper, top, v.whole, v.finger);
}

bool PartyLook::PaperFits(const UiPage& page, const RomArt& art, const PartyView& v) { return LayPaper(art, PartyPlaces(page), v).fits; }

bool PartyLook::Fits(const UiPage& page, const RomArt& art, const MonPaper& paper, bool finger)
{
    const PartyPlaces at(page);
    return Lay(art, at, paper, at.cards, true, finger).fits;
}

PartyLook::LongPaper PartyLook::LongPaperOf(const UiPage& page, const RomArt& art, const PartyView& v)
{
    if (!v.whole || v.paper.empty() || !page.onPhone()) return {};
    const PartyPlaces at(page);
    const Laid laid = LayPaper(art, at, v);
    return {laid.view, laid.all};
}

void PartyLook::Paint(QPainter& p, UiPage& page, const RomArt& art, bool rosa, const PartyView& v, const UiPrompts& tips, const UiPrompts& asking)
{
    const PartyPlaces at(page);
    const bool asks = v.give.open || v.ask;
    const Laid paper = v.paper.empty() ? Laid() : LayPaper(art, at, v);
    const bool wide = !v.paper.empty() && paper.paper.x() < SideX;
    const auto side = [&](UiPainter& ui) { if (!v.whole) DrawSide(ui, art, rosa, v, at); };
    const auto sheet = [&](UiPainter& ui) {
        DrawSheet(ui, paper.paper);
        for (const LaidPart& one : paper.parts) DrawPart(ui, art, one, paper.tight);
    };

    // the window with the cards as they are when none is picked. While the page asks, everything is on it: what is
    // asked lies over it. Not drawn: what the list or a wide paper covers, but for their corners
    page.back(UiColours::Shade);
    PictureKey frame(asks ? "party.asks" : "party.page");
    frame << v.tier.known << v.tier.partners << v.tier.tier << v.tier.next << v.tier.words << v.tier.count << v.tier.nextWord << v.help << asking.key();
    for (const PartyCard& c : v.cards) c.add(frame);
    if (asks)
    {
        frame << v.picked << v.whole << bool(v.ask) << v.said << tips.key();
        AddSide(frame, v);
        AddPaper(frame, v.paper);
    }
    const auto draw = [&](UiPainter& ui) {
        ui.window(at.window, UiGround::Blueprint(), UiColours::RimViolet);
        ui.text(QRect(76, at.window.y() + 52, 160, Line), "Pokémon", UiInks::Title, UiType::Note);
        ui.fill(QRect(78, at.window.y() + 98, 1772, 2), UiColours::Box);
        DrawTier(ui, v.tier, at);
        asking.draw(ui, at.asks, UiPainter::Right);
        if (!v.help.isEmpty()) ui.text(at.asks, v.help, UiInks::Violet, UiType::Note, UiPainter::Right);
        for (int i = 0; i < int(v.cards.size()); i++) DrawCard(ui, art, rosa, v, at, i, asks && i == v.picked);
        if (!asks) return;
        side(ui);
        if (!v.paper.empty()) sheet(ui);
        DrawFoot(ui, v, at);
        tips.draw(ui, at.prompts, UiPainter::Right);
        if (v.ask) Dim(ui, at.window);
    };
    const QRect over = v.give.open ? GivePlaces(page, v.give.all).panel : wide ? paper.paper : QRect();
    int part = 0;
    for (const QRect& r : Around(at.window, over.isEmpty() ? over : over.adjusted(8, 8, -8, -8)))
        if (!r.isEmpty()) page.piece(r, PictureKey(frame) << over.x() << over.height() << part++, draw);
    if (v.give.open)
    {
        page.back(Asking);
        return PaintGive(p, page, v.give);
    }
    if (v.ask) return Ask(page, art, v.ask, at.raised);

    page.touch("party.window", at.window);
    for (int i = 0; i < int(v.cards.size()); i++)
        if (v.cards[i].there && !(wide && over.intersects(at.card(i)))) page.touch(QString("party.mon.%1").arg(i), at.card(i));
    const int lit = std::clamp(v.picked, 0, 5);
    if (const QRect one = at.card(lit); v.cards[lit].there && !(wide && over.intersects(one)))
    {
        PictureKey card("party.card");
        v.cards[lit].add(card);
        page.piece(one.adjusted(0, -Above, 0, 0), card << lit, [&](UiPainter& ui) { DrawCard(ui, art, rosa, v, at, lit, true); });
    }
    if (!v.whole)
    {
        PictureKey key("party.side");
        AddSide(key, v);
        page.piece(at.side(), key, side);
        const std::vector<Placed> placed = ButtonsAt(at, v.buttons, ButtonsFrom(art, at, v));
        for (size_t i = 0; i < placed.size() && !v.off; i++) page.touch(v.buttons[i].target, placed[i].button);
    }
    if (paper.all)
    {
        page.piece(paper.paper.adjusted(0, 0, 0, 4), PictureKey("party.paper.long") << paper.paper.y() << paper.paper.height(), [&](UiPainter& ui) { DrawSheet(ui, paper.paper); });
        page.touch("party.paper", paper.paper);
        const int by = qRound(std::clamp<qreal>(v.paperAt, 0, paper.all - paper.view.height()));
        p.save();
        p.setClipRect(page.toWindow(paper.view), Qt::IntersectClip);
        for (const LaidPart& one : paper.parts)
        {
            const QRect seen = one.at.translated(0, -by) & paper.view;
            if (seen.isEmpty()) continue;
            PictureKey key("party.paper.part");
            AddPart(key, one);
            page.piece(one.at, key << one.at.y(), [&](UiPainter& ui) { DrawPart(ui, art, one, paper.tight); }, UiPage::Middle, QPointF(0, -by));
            // (what of it shows, once a finger has room on that)
            if (one.part.affix >= 0 && seen.height() >= std::min(one.at.height(), page.finger())) page.touch(QString("party.affix.%1").arg(one.part.affix), seen);
        }
        p.restore();
    }
    else if (!v.paper.empty())
    {
        PictureKey key("party.paper");
        AddPaper(key, paper.parts);
        page.piece(paper.paper.adjusted(0, 0, 0, 4), key << paper.paper.y() << paper.tight, sheet);
        page.touch("party.paper", paper.paper);
        for (const LaidPart& one : paper.parts)
            if (one.part.affix >= 0) page.touch(QString("party.affix.%1").arg(one.part.affix), one.at);
    }
    page.piece(at.say.adjusted(0, 0, 0, 4) | at.close | at.back, PictureKey("party.foot") << v.said << tips.key(), [&](UiPainter& ui) {
        DrawFoot(ui, v, at);
        tips.draw(ui, at.prompts, UiPainter::Right);
    });
    page.touch("party.close", at.close);
    page.touch("party.back", at.back);
}
