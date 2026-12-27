#include "MenuPartyLook.h"

#include <algorithm>
#include <functional>
#include <map>
#include <string>

using namespace BagShapes;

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
constexpr UiType Fine = {1, 2};                // the small letters at the page's own size

// ---- where things stand ----------------------------------------------------------------------------
constexpr int Above = 12;                      // of a Pokemon's picture, over its card
constexpr QRect CardAt(int i) { return QRect(78 + i % 2 * 578, i / 2 == 0 ? 154 : i / 2 == 1 ? 410 : 664, 556, 232); }
constexpr QRect Side(1242, 142, 608, 762), Head(1242, 154, 608, 192), Say(78, 918, 808, 86), Prompts(900, 934, 744, UiPrompts::High), Asks(1250, 74, 600, UiPrompts::High);
constexpr int PageFoot = 902, ButtonHigh = 76, ButtonStep = 92, ButtonGap = 16, FirstButton = 364;
constexpr int HeldWords = 182, HeldLeast = 280;
constexpr int GiveWide = 900, GiveHigh = 500, OctagonWide = 128, GiveAcross = 140;

QRect GivePanel(int rows)
{
    const int high = GiveHigh + (std::clamp(rows, 1, PartyLook::GiveRows) - 1) * PartyLook::GiveStep;
    return QRect(510, rows <= 1 ? 214 : (PixelCanvas::High - high) / 2, GiveWide, high);
}

QRect HeldAt(const RomArt& art, const PartyView::Held& held)
{
    const int lines = int(UiText::Wrap(art, held.words, Side.width() - 48, UiType::Note).size());
    return QRect(Head.topLeft(), QSize(Head.width(), std::max(HeldLeast, HeldWords + LineStep * lines + 14)));
}

// Where the right side's buttons begin
int ButtonsFrom(const RomArt& art, const PartyView& v)
{
    if (v.head) return FirstButton;
    const QRect held = HeldAt(art, v.held);
    return held.y() + held.height() + 22;
}

// The buttons from `from` down: each one's place, and its section's heading over the first of it
struct Placed { QRect button, heading; };
std::vector<Placed> ButtonsAt(const std::vector<PartyView::Button>& buttons, int from)
{
    std::vector<Placed> at;
    QString section;
    int y = from;
    for (size_t i = 0; i < buttons.size(); i++)
    {
        const PartyView::Button& b = buttons[i];
        const int cols = b.col < 0 ? 1 : b.cols, col = std::max(0, b.col), wide = (Side.width() - (cols - 1) * ButtonGap) / cols;
        Placed one{QRect(Side.x() + col * (wide + ButtonGap), y, wide, ButtonHigh), QRect()};
        // (beside each other in a row, each under its own heading)
        const bool heads = !b.section.isEmpty() && b.section != section, first = col == 0;
        if (heads && first) y += i == 0 ? 40 : LineStep;
        if (heads) one.heading = QRect(one.button.x(), y - (i == 0 ? 40 : LineStep), wide, 26);
        one.button.moveTop(y);
        section = b.section;
        if (col == cols - 1) y += ButtonStep;
        at.push_back(one);
    }
    return at;
}

// ---- the paper beside the cards --------------------------------------------------------------------
constexpr int PaperIn = 24, PaperGap = 28, PaperEnd = 48;

bool OnlyName(const PaperPart& p) { return p.kind == PaperPart::Kind::Affix && p.text.isEmpty() && p.split.isEmpty(); }

int Between(const PaperPart& above, const PaperPart& below, bool finger)
{
    using Kind = PaperPart::Kind;
    if (finger && above.affix >= 0 && below.affix >= 0 && (OnlyName(above) || OnlyName(below))) return UiTargets::Least - Line;
    if (above.kind == Kind::Section) return 10;
    if (below.kind == Kind::Section) return above.kind == Kind::Who ? 24 : 38;
    if (above.kind == Kind::Number && below.kind == Kind::Number) return LineStep - Line;
    if (OnlyName(above) && OnlyName(below)) return LineStep - Line;
    return below.kind == Kind::Affix ? 34 : 18;
}

QStringList WordsOf(const RomArt& art, const PaperPart& p, int wide)
{
    if (p.kind == PaperPart::Kind::Words) return UiText::Wrap(art, p.words, wide, UiType::Note);
    if (p.kind != PaperPart::Kind::Affix) return {};
    return UiText::Wrap(art, p.text, wide, UiType::Note) + UiText::Wrap(art, p.split, wide, UiType::Note);
}

int HighOf(const RomArt& art, const PaperPart& p, int wide)
{
    if (p.kind == PaperPart::Kind::Section) return 26;
    const int lines = int(WordsOf(art, p, wide).size()), words = std::max(0, lines * LineStep - (LineStep - Line));
    return p.kind == PaperPart::Kind::Words ? words : p.kind == PaperPart::Kind::Affix && words ? Line + 18 + words : Line;
}

struct Laid { QRect paper; std::vector<QRect> parts; bool fits = true; };

// Its parts from the top down, on a paper as wide as the right side; `whole`: over a column of the cards or two when
// that isn't enough
Laid Lay(const RomArt& art, const MonPaper& paper, int top, bool whole, bool finger)
{
    constexpr int Lefts[] = {1242, 656, 78};
    Laid laid;
    for (int columns = 1; columns <= (whole ? 3 : 1); columns++)
    {
        const int left = Lefts[columns - 1], all = Side.x() + Side.width() - left, wide = (all - 2 * PaperIn - (columns - 1) * PaperGap) / columns, foot = PageFoot - PaperIn;
        laid = {};
        int column = 0, y = top + PaperIn, lowest = y;
        for (size_t i = 0; i < paper.size(); i++)
        {
            const bool first = y == top + PaperIn;
            const int high = HighOf(art, paper[i], wide), from = first ? y : y + Between(paper[i - 1], paper[i], finger);
            // (a heading stays with what follows it)
            const int with = paper[i].kind == PaperPart::Kind::Section && i + 1 < paper.size() ? high + 10 + HighOf(art, paper[i + 1], wide) : high;
            y = from;
            if (from + with > foot && !first && column + 1 < columns) { column++; y = top + PaperIn; }
            else if (from + with > foot) laid.fits = false;
            laid.parts.emplace_back(left + PaperIn + column * (wide + PaperGap), y, wide, high);
            // (what has no room even so stops at the foot: `fits` says it)
            laid.parts.back().setHeight(std::clamp(foot - y, 0, high));
            y += high;
            lowest = std::max(lowest, y);
        }
        const int end = std::min(PageFoot, lowest + (whole ? PaperEnd : PaperIn));
        laid.paper = QRect(left, top, all, (end - top) / 2 * 2);
        if (laid.fits) break;
    }
    return laid;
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

void DrawPart(UiPainter& ui, const RomArt& art, const QRect& r, const PaperPart& p)
{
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
        const int wide = ui.text(line, p.words, ink, UiType::Note) + 8;
        if (!p.behind.isEmpty()) ui.text(line.adjusted(wide, 0, 0, 0), p.behind, UiInks::Soft, UiType::Note);
        y += Line + 18;
    }
    const int plain = p.kind == Kind::Affix ? int(UiText::Wrap(art, p.text, r.width(), UiType::Note).size()) : 0;
    const QStringList words = WordsOf(art, p, r.width());
    for (int i = 0; i < words.size() && y + Line <= r.y() + r.height(); i++, y += LineStep)
        ui.text(QRect(r.x(), y, r.width(), Line), words[i], p.kind == Kind::Words ? ink : i < plain ? UiInks::Soft : Gone, UiType::Note);
}

void AddPaper(PictureKey& key, const MonPaper& paper)
{
    key << paper.size();
    for (const PaperPart& p : paper) key << p.kind << p.tone << p.words << p.behind << p.text << p.split << p.now << p.then;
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

const char* RarityWord(int rarity)
{
    constexpr const char* Words[] = {"Plain", "Trained", "Gifted", "Champion", "Legendary"};
    return Words[std::clamp(rarity, 0, 4)];
}

void DrawTypes(UiPainter& ui, QPoint at, const std::array<QImage, 2>& types)
{
    for (int i = 0; i < 2; i++)
        if (!types[i].isNull()) ui.picture(at + QPoint(68 * i, 0), 2, types[i]);
}

void DrawFace(UiPainter& ui, const QRect& r, const PartyCard& c, UiState state)
{
    ui.card(r, 104, state);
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
    DrawAil(ui, r.topLeft() + QPoint(26, 132), c.status);
    const int from = c.status.isEmpty() ? 52 : 62;
    ui.bar(QRect(r.x() + from, r.y() + 132, 528 - from, 12), c.hp, c.maxHp, UiColours::Hp(c.hp, c.maxHp));
    DrawTypes(ui, r.topLeft() + QPoint(26, 164), c.types);
    const QRect strip(r.x() + 26, r.y() + 164, 502, Line);
    ui.text(strip, QString("%1/%2").arg(c.hp).arg(c.maxHp), UiInks::White, UiType::Note, UiPainter::Right);
    const QRect middle = strip.adjusted(146, 0, -112, 0);
    if (!c.gain.isEmpty()) ui.text(middle, c.gain, Able, UiType::Note, UiPainter::Centre);
    else if (c.rarityBelow) ui.rarity(middle, std::max(0, c.rarity), RarityWord(c.rarity), UiPainter::Centre);
}

void DrawCard(UiPainter& ui, const RomArt& art, bool rosa, const PartyView& v, int i, bool picked)
{
    const PartyCard& c = v.cards[i];
    const QRect r = CardAt(i);
    const auto face = [&](UiPainter& into) { DrawFace(into, r, c, !c.there ? UiState::Locked : picked ? UiState::Picked : UiState::Plain); };
    if (c.faded && !picked) Faint(ui, art, rosa, r.adjusted(0, -Above, 0, 0), Faded, face);
    else face(ui);
}

// ---- the page --------------------------------------------------------------------------------------
void DrawTier(UiPainter& ui, const PartyView::Tier& t)
{
    if (!t.known) return;
    static const std::vector<const char*> Shapes[] = {
        {".......", ".......", "..###..", "..###..", "..###..", ".......", "......."}, {"...#...", "...#...", "..###..", "..###..", ".#####.", ".#####.", "#######"},
        {"#######", "#######", "#######", "#######", "#######", "#######", "#######"}, {"...#...", "..###..", ".#####.", "#######", ".#####.", ".#####.", "..###.."},
        {"...#...", ".#####.", "#######", "#######", "#######", ".#####.", "...#..."}};
    const int tier = std::clamp(t.tier, 0, 4);
    const QRect plate(PartyLook::TierAt.topLeft(), QSize(36 + ui.width(t.words, Fine), 26));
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

void DrawSide(UiPainter& ui, const RomArt& art, bool rosa, const PartyView& v)
{
    if (v.head)
    {
        const PartyCard& c = v.cards[std::clamp(v.picked, 0, 5)];
        ui.card(Head, 60, UiState::Plain);
        if (c.there)
        {
            const QPoint at = Head.topLeft();
            ui.picture(at + QPoint(12, -Above), 4, c.picture);
            const QRect name(at.x() + 152, at.y() + 12, 440, 44);
            const int wide = ui.text(name.adjusted(0, 0, -100, 0), UiLine{{c.name, UiInks::White, true}});
            if (!c.egg)
            {
                ui.text(QRect(name.x() + wide + 12, name.y() + 14, 100, Line), QString("Lv.%1").arg(c.level), UiInks::White, UiType::Note);
                DrawTypes(ui, at + QPoint(152, 68), c.types);
                ui.text(QRect(at.x() + 152, at.y() + 138, 440, Line), v.ability, UiInks::Violet, UiType::Note);
            }
        }
    }
    else
    {
        const QRect r = HeldAt(art, v.held);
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
        ui.paragraph(QRect(r.x() + 24, r.y() + HeldWords, r.width() - 48, r.height() - HeldWords), v.held.words, UiInks::Soft, UiType::Note, LineStep - Line);
    }
    const std::vector<Placed> at = ButtonsAt(v.buttons, ButtonsFrom(art, v));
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
    else key << v.held.picture.cacheKey() << v.held.type.cacheKey() << v.held.name << v.held.second << v.held.facts << v.held.words << v.held.move;
}

void DrawFoot(UiPainter& ui, const PartyView& v)
{
    Said(ui, v.said, QString(), Say);
    ui.octagon(Close, 9, UiState::Plain, "sign.close");
    ui.octagon(Back, 9, UiState::Plain, "sign.back");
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
    const QRect panel = GivePanel(g.all), list = PartyLook::GiveListOf(g.all);
    const int foot = panel.y() + panel.height() - GiveHigh;
    page.touch("party.give.window", panel);
    page.piece(panel, PictureKey("party.give") << g.title << g.name << g.words << g.items.empty() << g.top << g.pushed << g.all, [&](UiPainter& ui) {
        ui.panel(panel, UiGround::Blueprint(), GiveRim);
        ui.text(QRect(panel.x() + 38, panel.y() + 34, 820, Line), UiLine{{g.title, UiInks::Title, true}}, UiType::Note);
        if (g.items.empty()) ui.text(QRect(panel.x() + 38, panel.y() + 140, GiveWide - 76, Line), "Nothing in the Bag can be held.", UiInks::Violet, UiType::Note, UiPainter::Centre);
        ui.text(QRect(panel.x() + 38, foot + 310, 510, Line), g.name, UiInks::White, UiType::Note);
        ui.paragraph(QRect(panel.x() + 38, foot + 350, 510, 130), g.words, UiInks::Violet, UiType::Note, 2);
        ui.pill(QRect(panel.x() + 566, foot + 386, 296, ButtonHigh), "BACK", UiState::Plain);
        constexpr int Hundred = 100;   // (a list on its way stands between two rows)
        if (g.all > PartyLook::GiveRows) ui.scrollBar(QRect(panel.x() + 872, list.y(), 12, list.height()), qRound((g.top + g.pushed) * Hundred), PartyLook::GiveRows * Hundred, g.all * Hundred, UiColours::ScrollBlue);
    });
    page.touch("party.give.back", QRect(panel.x() + 566, foot + 386, 296, ButtonHigh));
    const QPointF up(0, -g.pushed * PartyLook::GiveStep);
    const QRectF seen = page.toWindow(list);
    p.save();
    if (g.pushed > 0) p.setClipRect(seen, Qt::IntersectClip);
    for (int i = 0; i < int(g.items.size()); i++)
    {
        const PartyView::Give::Item& item = g.items[i];
        const QRect at(list.x() + i % PartyLook::GiveColumns * GiveAcross, list.y() + i / PartyLook::GiveColumns * PartyLook::GiveStep, OctagonWide, 162), button(at.topLeft(), QSize(OctagonWide, OctagonWide));
        const bool picked = i == g.picked;
        page.piece(at, PictureKey("party.gift") << item.picture.cacheKey() << item.count << picked, [&](UiPainter& ui) {
            ui.octagon(button, 10, picked ? UiState::Picked : UiState::Plain);
            ui.icon(QPoint(button.x() + OctagonWide / 2, button.y() + OctagonWide / 2), 4, item.picture);
            ui.text(QRect(at.x() + 8, at.y() + 132, OctagonWide - 16, Line), item.count, UiInks::White, UiType::Note, UiPainter::Centre);
        }, UiPage::Middle, up);
        if ((page.toWindow(at).translated(up * page.unit()) & seen).height() > page.unit() * PartyLook::GiveStep / 4) page.touch(item.target, at, UiPage::Middle, up);
    }
    p.restore();
}
}

void PartyCard::add(PictureKey& key) const
{
    key << there << egg << name << status << gender << level << hp << maxHp << picture.cacheKey() << itemPicture.cacheKey() << types[0].cacheKey() << types[1].cacheKey() << item << rarity << tag << faded << gain << rarityBelow;
}

QRect PartyLook::GiveListOf(int rows)
{
    const QRect panel = GivePanel(rows);
    return QRect(panel.x() + 38, panel.y() + 90, GiveColumns * GiveAcross - (GiveAcross - OctagonWide), std::clamp(rows, 1, GiveRows) * GiveStep - (GiveStep - 162));
}

bool PartyLook::Fits(const RomArt& art, const MonPaper& paper, bool finger) { return Lay(art, paper, Head.y(), true, finger).fits; }

void PartyLook::Paint(QPainter& p, UiPage& page, const RomArt& art, bool rosa, const PartyView& v, const UiPrompts& tips, const UiPrompts& asking)
{
    const bool asks = v.give.open || v.ask;
    Laid paper;
    if (!v.paper.empty())
    {
        const int top = v.whole ? Head.y() : ButtonsFrom(art, v) + ButtonHigh + 22;
        paper = Lay(art, v.paper, top, v.whole, v.finger);
    }
    const bool wide = !v.paper.empty() && paper.paper.x() < Side.x();
    const auto side = [&](UiPainter& ui) { if (!v.whole) DrawSide(ui, art, rosa, v); };
    const auto sheet = [&](UiPainter& ui) {
        DrawSheet(ui, paper.paper);
        for (size_t i = 0; i < paper.parts.size(); i++) DrawPart(ui, art, paper.parts[i], v.paper[i]);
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
        ui.window(Window, UiGround::Blueprint(), UiColours::RimViolet);
        ui.text(QRect(76, 86, 160, Line), "Pokémon", UiInks::Title, UiType::Note);
        ui.fill(QRect(78, 132, 1772, 2), UiColours::Box);
        DrawTier(ui, v.tier);
        asking.draw(ui, Asks, UiPainter::Right);
        if (!v.help.isEmpty()) ui.text(Asks, v.help, UiInks::Violet, UiType::Note, UiPainter::Right);
        for (int i = 0; i < int(v.cards.size()); i++) DrawCard(ui, art, rosa, v, i, asks && i == v.picked);
        if (!asks) return;
        side(ui);
        if (!v.paper.empty()) sheet(ui);
        DrawFoot(ui, v);
        tips.draw(ui, Prompts, UiPainter::Right);
        if (v.ask) Dim(ui);
    };
    const QRect over = v.give.open ? GivePanel(v.give.all) : wide ? paper.paper : QRect();
    int part = 0;
    for (const QRect& r : Around(Window, over.isEmpty() ? over : over.adjusted(8, 8, -8, -8)))
        if (!r.isEmpty()) page.piece(r, PictureKey(frame) << over.x() << over.height() << part++, draw);
    if (v.give.open)
    {
        page.back(Asking);
        return PaintGive(p, page, v.give);
    }
    if (v.ask) return Ask(page, art, v.ask);

    page.touch("party.window", Window);
    for (int i = 0; i < int(v.cards.size()); i++)
        if (v.cards[i].there && !(wide && over.intersects(CardAt(i)))) page.touch(QString("party.mon.%1").arg(i), CardAt(i));
    if (const QRect at = CardAt(std::clamp(v.picked, 0, 5)); v.cards[std::clamp(v.picked, 0, 5)].there && !(wide && over.intersects(at)))
    {
        PictureKey card("party.card");
        v.cards[v.picked].add(card);
        page.piece(at.adjusted(0, -Above, 0, 0), card << v.picked, [&](UiPainter& ui) { DrawCard(ui, art, rosa, v, v.picked, true); });
    }
    if (!v.whole)
    {
        PictureKey key("party.side");
        AddSide(key, v);
        page.piece(Side, key, side);
        const std::vector<Placed> at = ButtonsAt(v.buttons, ButtonsFrom(art, v));
        for (size_t i = 0; i < at.size() && !v.off; i++) page.touch(v.buttons[i].target, at[i].button);
    }
    if (!v.paper.empty())
    {
        PictureKey key("party.paper");
        AddPaper(key, v.paper);
        page.piece(paper.paper.adjusted(0, 0, 0, 4), key << paper.paper.y(), sheet);
        page.touch("party.paper", paper.paper);
        for (size_t i = 0; i < paper.parts.size(); i++)
            if (v.paper[i].affix >= 0) page.touch(QString("party.affix.%1").arg(v.paper[i].affix), paper.parts[i]);
    }
    page.piece(Say | Close | Back | Say.adjusted(0, 0, 0, 4), PictureKey("party.foot") << v.said << tips.key(), [&](UiPainter& ui) {
        DrawFoot(ui, v);
        tips.draw(ui, Prompts, UiPainter::Right);
    });
    page.touch("party.close", Close);
    page.touch("party.back", Back);
}
