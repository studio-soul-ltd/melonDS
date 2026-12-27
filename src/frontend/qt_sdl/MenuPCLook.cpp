/*
    Duotone: the Pokemon storage PC in the new look, its painting (GPL-3.0, same as melonDS): MenuPCLook.h.
*/
#include "MenuPCLook.h"

#include <algorithm>
#include <iterator>

// What only this page has, as in the approved pictures
namespace PcColours
{
constexpr QRgb Room = 0xFFBABABA, Dots = 0xFF8A8A8A, DotsLit = 0xFF9A9A9A;            // the grey page
constexpr QRgb Dark = 0xFF494949, DarkEdge = 0xFF383838, Line = 0xFF181818;            // its bars, a sheet's frame
constexpr QRgb Light = 0xFF61E3F3, LightLow = 0xFF30B2C3, Title = 0xFF00828A, White = 0xFFFBFBFB;
constexpr QRgb Paper = 0xFFEBEBEB, PaperOther = 0xFFD3D3D3, PaperThird = 0xFFDFDFDF, PaperEdge = 0xFFBABABA;
constexpr QRgb Picked = 0xFFF30000, PutDown = 0x59FBFBFB;
constexpr QRgb Tier[5] = {0, 0xFF58C878, 0xFF58A8FF, 0xFFFF7890, 0xFFFFB038};
constexpr QRgb MarkOff = 0xFFBABAA2, MarkOn = 0xFF302820;
constexpr QRgb Field = 0xFF494969, FieldEnd = 0xFF595982, FieldBlue = 0xFF6971F3, FieldLight = 0xFF59DBFB;
constexpr UiInk Ink = {0xFF595151, 0xFFA2A2AA}, OnButton = {0xFFFBFBFB, 0xFF717171}, OnTitle = {0xFF494949, 0xFFA2E3EB}, Pale = {0xFFA2A2A2, 0xFFD3D3D3},
                Male = {0xFF1069C3, 0xFFA2C3E3}, Female = {0xFFE30000, 0xFFE3A2A2}, Label = {0xFFFBFBFB, 0xFF30305A}, FieldDim = {0xFF8A82B2, 0xFF30305A},
                FieldOn = {0xFF61E3FB, 0xFF20304A};
const std::vector<std::pair<char, QRgb>> Item = {{'#', 0xFF402808}, {'o', 0xFFFBB230}, {'w', 0xFFFBF3C3}};
const std::vector<std::pair<char, QRgb>> Egg = {{'#', 0xFF383838}, {'w', 0xFFFBF3DB}, {'s', 0xFFD3C3A2}, {'g', 0xFF61B261}};
// The slanted button when it is lit; the player Rosa's in the shared pill's pink
RomArt::Tones Lit(bool rosa)
{
    if (rosa) return UiColours::Pill(UiState::Picked, true);
    return {{"edge", 0xFF102838}, {"rim", 0xFFCBFBFB}, {"rim_soft", 0xFF49A2CB}, {"face", 0xFF10598A}};
}
}

namespace PcLook
{
namespace
{
using namespace PcColours;

// ---- where things are: the approved picture's numbers, the game's pixels, 4 wide -------------------
constexpr int Dot = 4;
constexpr int P(int at) { return 40 + at * Dot; }
constexpr QRect At(int x, int y, int w, int h) { return QRect(P(x), P(y), w * Dot, h * Dot); }

constexpr QRect Frame(34, 34, 1852, 1012);
constexpr QRect Party = At(6, 32, 108, 190), Folder = At(121, 30, 333, 192), FolderSmall = At(286, 32, 168, 190);
constexpr QRect Id = At(286, 31, 106, 46), Count = At(121, 185, 158, 15);
constexpr int BoxX = 121, BoxY = 32;
constexpr QRect Close = At(405, 227, 22, 22), Back = At(431, 227, 22, 22), Tips(600, 32, 1268, UiPrompts::High), Says = At(2, 224, 384, 25),
                SearchAt = At(121, 201, 77, 22), BoxesAt = At(202, 201, 77, 22), TypeSign(0, 2, 32, 12);
constexpr QRect ItemList = At(124, 65, 327, ItemRows * 32);
// The pieces, side by side
constexpr QRect Top(34, 34, 1852, P(26) - 34), Foot(34, P(223), 1852, 1046 - P(223)), Mid(34, P(26), 1852, P(223) - P(26)), Left(34, P(26), P(118) - 34, P(223) - P(26)),
                Middle(P(118), P(26), P(283) - P(118), P(223) - P(26)), Right(P(283), P(26), 1886 - P(283), P(223) - P(26)), Beside(P(118), P(26), 1886 - P(118), P(223) - P(26));

constexpr QPoint HexAt(int k) { return QPoint(k % 2 ? 60 : 12, 42 + 60 * (k / 2) + (k % 2 ? 8 : 0)); }        // a party row's corner
constexpr QPoint CellAt(int k) { return QPoint(BoxX + 3 + 24 * (k % 6), BoxY + 20 + 24 * (k / 6)); }          // a space's icon, 32 x 32
QRect iconAt(int place) { const QPoint c = place >= 100 ? HexAt(place - 100) + QPoint(7, -5) : CellAt(place); return At(c.x(), c.y(), 32, 32); }

// The painter with the PC's size of pixels, and the parts themselves (for a piece of one)
struct Pen : UiPainter
{
    const RomArt& rom;
    const bool hers;
    Pen(const UiPainter& ui, const View& v, const RomArt& art) : UiPainter(ui.at(Dot)), rom(art), hers(v.rosa) {}
    QImage game(const QString& name, const RomArt::Tones& tones = {}) const { return rom.part(name.toLatin1().constData(), tones); }
};

QRgb mix(QRgb over, QRgb under, double of)
{
    const auto one = [of](int a, int b) { return qRound(a * of + b * (1 - of)); };
    return qRgb(one(qRed(over), qRed(under)), one(qGreen(over), qGreen(under)), one(qBlue(over), qBlue(under)));
}

// A picture that shows only in part (0.35: what isn't meant now)
QImage faded(const QImage& picture, double of)
{
    QImage out = picture.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    p.fillRect(out.rect(), QColor(0, 0, 0, qRound(255 * of)));
    return out;
}

int write(Pen& ui, int x, int y, int wide, const QString& words, UiInk ink, UiType type = UiType::Large, UiPainter::Align align = UiPainter::Left, bool theirs = false)
{
    return ui.text(QRect(P(x), P(y), wide * Dot, UiText::High(type)), UiLine{{words, ink, theirs}}, type, align);
}

// ---- the page's sheets ---------------------------------------------------------------------------

void box(Pen& ui, int x, int y, int w, int h, QRgb colour) { ui.fill(At(x, y, w, h), colour); }

// The dark band with its light, the paper, a thin dark foot
void sheet(Pen& ui, const QRect& at, bool foot = true)
{
    const int x = (at.x() - P(0)) / Dot, y = (at.y() - P(0)) / Dot, w = at.width() / Dot, h = at.height() / Dot, end = foot ? h - 6 : h - 2;
    box(ui, x, y, w, h, Line);
    box(ui, x + 1, y + 1, w - 2, 4, Dark);
    box(ui, x + 1, y + 5, w - 2, 1, DarkEdge);
    box(ui, x + 3, y + 2, 2, 2, Light);
    box(ui, x + 1, y + 6, w - 2, end - 5, PaperEdge);
    box(ui, x + 2, y + 6, w - 4, end - 5, Paper);
    if (!foot) return;
    box(ui, x + 1, y + h - 5, w - 2, 1, DarkEdge);
    box(ui, x + 1, y + h - 4, w - 2, 3, Dark);
}

// The folder that opens over the page: a tab at its corner, a line of light, paper inside
void folder(Pen& ui, const QRect& at)
{
    const int x = (at.x() - P(0)) / Dot, y = (at.y() - P(0)) / Dot, w = at.width() / Dot, h = at.height() / Dot;
    constexpr struct { int from, to; } Tab[6] = {{3, 41}, {1, 42}, {0, 43}, {0, 44}, {0, 45}, {0, 46}};
    for (int r = 0; r < 6; r++) box(ui, x + Tab[r].from, y + r, Tab[r].to - Tab[r].from, 1, Dark);
    box(ui, x, y + 6, w - 2, 1, Dark);
    box(ui, x, y + 7, w - 1, 1, Dark);
    box(ui, x, y + 8, w, h - 10, Dark);
    box(ui, x + 1, y + h - 2, w - 2, 1, Dark);
    box(ui, x + 2, y + h - 1, w - 4, 1, Dark);
    for (int dash : {4, 8, w - 11, w - 7}) box(ui, x + dash, y + 11, 3, 1, Light);
    box(ui, x + 12, y + 11, w - 24, 1, Light);
    box(ui, x + 12, y + 12, w - 24, 1, LightLow);
    box(ui, x + 3, y + 16, w - 6, h - 19, Paper);
}

void ground(Pen& ui)
{
    ui.window(Frame, UiGround::Flat(Room), UiColours::RowOf(UiState::Plain).line);
    box(ui, 0, 0, 460, 12, Dark);
    box(ui, 0, 12, 460, 1, DarkEdge);
    box(ui, 0, 13, 460, 1, Line);
    ui.fill(At(2, 16, 456, 207), UiGround{Dots, {{3, 1, DotsLit, false}, {3, 2, DotsLit, true}}});
    constexpr int Corner[5] = {5, 3, 2, 1, 1};
    for (int r = 0; r < 5; r++)
        for (int y : {16 + r, 222 - r})
            for (int x : {2, 458 - Corner[r]}) box(ui, x, y, Corner[r], 1, Room);
    ui.promptBar(At(0, 226, 460, 24));
}

void slanted(Pen& ui, const QRect& at, const Button& b)
{
    const bool low = at.height() < 22 * Dot, off = IsLocked(b.state);
    ui.part(at, low ? "pc.button.low" : "pc.button", off ? UiColours::Pill(UiState::Locked, ui.hers) : IsPicked(b.state) ? Lit(ui.hers) : RomArt::Tones());
    ui.text(QRect(at.x(), at.y() + (low ? 2 : 4) * Dot, at.width(), UiText::High(UiType::Large)), b.words, off ? UiInks::Dim : OnButton, UiType::Large, UiPainter::Centre);
}

// ---- a Pokemon in a space --------------------------------------------------------------------------

// An icon with a line round it, a pixel wide, as the game draws it round the picked one
QImage outlined(const QImage& icon, QRgb colour)
{
    QImage out(34, 34, QImage::Format_ARGB32);
    out.fill(0);
    const QImage own = icon.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < std::min(32, own.height()); y++)
        for (int x = 0; x < std::min(32, own.width()); x++)
            if (qAlpha(own.pixel(x, y)))
                for (int d = 0; d < 9; d++) out.setPixel(x + d % 3, y + d / 3, colour);
    QPainter p(&out);
    p.drawImage(QPoint(1, 1), own, QRect(0, 0, 32, 32));
    return out;
}

// The game has no icon for an Egg: ours
QImage eggIcon()
{
    static const char* const Rows[] = {"....####....", "...#wwww#...", "..#wwggww#..", ".#wwwggwww#.", ".#wwwwwwww#.", "#wwwwwwwggw#", "#wggwwwwggs#",
                                       "#wggwwwwwws#", "#wwwwwggwss#", ".#wwwwggss#.", ".#sswwwsss#.", "..##ssss##..", "....####...."};
    static const QImage egg = [] {
        QImage out(32, 32, QImage::Format_ARGB32);
        out.fill(0);
        for (int y = 0; y < int(std::size(Rows)); y++)
            for (int x = 0; Rows[y][x]; x++)
                for (const auto& [sign, colour] : Egg) if (Rows[y][x] == sign) out.setPixel(10 + x, 12 + y, colour);
        return out;
    }();
    return egg;
}

const std::vector<const char*> ItemArt = {"...#...", "..#o#..", ".#ooo#.", "#oowoo#", ".#ooo#.", "..#o#..", "...#..."};

constexpr double Faded = 0.35;
QImage iconOf(const Slot& s) { return s.egg || s.icon.isNull() ? eggIcon() : s.icon; }

void drawSlot(Pen& ui, const Slot& s, int place, bool picked)
{
    if (!s.there) return;
    const QRect at = iconAt(place);
    const QRgb line = s.lifted ? 0 : picked ? Picked : s.tier > 0 ? Tier[std::min(s.tier, 4)] : 0;
    QImage icon = line ? outlined(iconOf(s), line) : iconOf(s).copy(0, 0, 32, 32);
    if (s.dim || s.lifted) icon = faded(icon, Faded);
    ui.picture(line ? at.topLeft() - QPoint(Dot, Dot) : at.topLeft(), Dot, icon);
    if (s.item && !s.lifted && !s.dim) ui.pixels(at.topLeft() + QPoint(24 * Dot, 23 * Dot), Dot, ItemArt, Item);
}

void add(PictureKey& key, const Slot& s) { key << s.there << s.egg << s.icon.cacheKey() << s.tier << s.item << s.dim << s.lifted; }
void add(PictureKey& key, const Button& b) { key << b.words << b.state << b.pointed; }

void drawPointer(Pen& ui, int place) { ui.part(iconAt(place).topLeft() + QPoint(20 * Dot, -4 * Dot), Dot, "pc.pointer"); }

void drawPut(Pen& ui, int place)
{
    const QRect r = iconAt(place).adjusted(4 * Dot, 6 * Dot, -4 * Dot, -2 * Dot);
    ui.fill(r, PutDown);
    for (const QRect& line : {QRect(r.x(), r.y(), r.width(), Dot), QRect(r.x(), r.bottom() + 1 - Dot, r.width(), Dot), QRect(r.x(), r.y(), Dot, r.height()), QRect(r.right() + 1 - Dot, r.y(), Dot, r.height())})
        ui.fill(line, White);
}

// ---- the party, the box ----------------------------------------------------------------------------

void drawParty(Pen& ui, const View& v)
{
    sheet(ui, Party);
    for (int k = 0; k < 6; k++)
    {
        const QPoint c = HexAt(k);
        const View::Member& m = v.party[k];
        ui.part(At(c.x() + 8, c.y(), 31, 25).topLeft(), Dot, "pc.hex");
        if (v.put == 100 + k && !m.slot.lifted) drawPut(ui, 100 + k);
        drawSlot(ui, m.slot, 100 + k, v.picked == 100 + k);
        if (!m.slot.there) continue;
        write(ui, c.x() - 2, c.y() + 26, 52, m.name, Ink, UiType::Body, UiPainter::Centre, true);
        write(ui, c.x() - 2, c.y() + 36, 52, m.level, Ink, UiType::Body, UiPainter::Centre);
        if (m.most > 0) ui.bar(QRect(P(c.x() + 6), P(c.y() + 47), 144, 12), m.hp, m.most, UiColours::Hp(m.hp, m.most));
    }
    if (v.picked >= 100) drawPointer(ui, v.picked);
}

void drawBox(Pen& ui, const View& v)
{
    const auto at = [](int x, int y, int w, int h) { return At(BoxX + x, BoxY + y, w, h); };
    ui.fill(at(0, 0, 158, 151), Line);
    ui.fill(at(1, 1, 156, 2), Dark);
    ui.fill(at(1, 3, 156, 1), DarkEdge);
    ui.part(at(1, 4, 0, 0).topLeft(), Dot, "pc.arrow.left");
    ui.part(at(136, 4, 0, 0).topLeft(), Dot, "pc.arrow.right");
    const QImage paper = ui.game(QString("pc.wall.%1").arg(v.wall));
    ui.picture(at(22, 4, 0, 0).topLeft(), Dot, paper, QRect(21, 0, 114, 19));
    ui.picture(at(1, 24, 0, 0).topLeft(), Dot, paper, QRect(0, 20, 156, 122));
    ui.fill(at(3, 26, 2, 2), Light);
    ui.fill(at(1, 146, 156, 1), DarkEdge);
    ui.fill(at(1, 147, 156, 3), Dark);
    if (v.boxFocus)   // the pad is on its name or an arrow
    {
        const QRect r = v.boxFocus == 1 ? at(1, 4, 21, 18) : v.boxFocus == 2 ? at(136, 4, 21, 18) : at(22, 4, 114, 19);
        for (const QRect& line : {QRect(r.x(), r.y(), r.width(), Dot), QRect(r.x(), r.bottom() + 1 - Dot, r.width(), Dot), QRect(r.x(), r.y(), Dot, r.height()), QRect(r.right() + 1 - Dot, r.y(), Dot, r.height())})
            ui.fill(line, Light);
    }
    write(ui, BoxX + 24, BoxY + 6, 110, v.box, Ink, UiType::Large, UiPainter::Centre, true);
    if (v.put >= 0 && v.put < 100 && !v.cells[v.put].lifted) drawPut(ui, v.put);
    for (int k = 0; k < int(v.cells.size()); k++) drawSlot(ui, v.cells[k], k, k == v.picked);
    if (v.picked >= 0 && v.picked < 100) drawPointer(ui, v.picked);

    sheet(ui, Count, false);
    write(ui, 127, 190, 100, QString("Pokémon in this box (%1)").arg(v.where), Ink, UiType::Note);
    write(ui, 220, 190, 53, v.count, Ink, UiType::Note, UiPainter::Right);
}

// ---- the picked one --------------------------------------------------------------------------------

void drawMarks(Pen& ui, int marks, QPoint at, int scale, int only = -1)
{
    const QImage off = ui.game("pc.marks", {{"ink", MarkOff}}), on = ui.game("pc.marks", {{"ink", MarkOn}});
    for (int k = 0; k < 6; k++)
        if (only < 0 || k == only) ui.picture(only < 0 ? at + QPoint(8 * k * scale, 0) : at, scale, marks & (1 << k) ? on : off, QRect(8 * k, 0, 8, 8));
}

void drawGender(Pen& ui, int x, int y, int gender)
{
    if (gender < 2) write(ui, x, y, 14, gender == 0 ? "♂" : "♀", gender == 0 ? Male : Female);
}

// As large as it fits, its feet on the ground of the room
void drawSprite(Pen& ui, const Facts& f, const QRect& room)
{
    if (f.sprite.isNull()) return;
    int scale = Dot;
    while (scale > 1 && (f.sprite.width() * scale > room.width() || f.sprite.height() * scale > room.height())) scale--;
    ui.picture(QPoint(room.x() + (room.width() - f.sprite.width() * scale) / 2, room.y() + room.height() - f.sprite.height() * scale), scale, f.sprite);
}

// On a phone the four lines stand closer together, and the actions under them are as high as a finger needs
struct Column { int row, info, actions, step, high; };
Column columnOf(bool phone) { return phone ? Column{14, 80, 160, 21, 21} : Column{16, 88, 168, 18, 19}; }
QRect actionAt(int k, bool phone) { const Column c = columnOf(phone); return At(286 + 85 * (k % 2), c.actions + c.step * (k / 2), 83, c.high); }

void drawFacts(Pen& ui, const Facts& f, bool phone)
{
    const int Row = columnOf(phone).row;
    sheet(ui, Id);
    sheet(ui, At(286, 79, 168, columnOf(phone).info));
    box(ui, 287, 85, 166, 12, Dots);
    for (int k = 0; k < 4; k++) box(ui, 288, 97 + Row * k, 164, Row, k % 2 ? PaperOther : Paper);
    if (!f.there) return;
    write(ui, 292, 37, 60, f.number, f.shiny ? Female : Ink);   // (red: as the game has a shiny one's)
    write(ui, 292, 53, 96, f.species, Ink);
    for (int k = 0; k < int(f.types.size()); k++) ui.picture(At(352, 39 + 14 * k, 0, 0).topLeft(), Dot, f.types[k], TypeSign);
    drawSprite(ui, f, At(394, 15, 62, 52));
    if (f.tier > 0) write(ui, 394, 67, 62, f.tierName, {Tier[std::min(f.tier, 4)], DarkEdge}, UiType::Body, UiPainter::Centre);
    drawMarks(ui, f.marks, At(401, 87, 0, 0).topLeft(), Dot);
    write(ui, 292, 97, 74, f.name, Ink, UiType::Large, UiPainter::Left, true);
    drawGender(ui, 367, 97, f.gender);
    write(ui, 380, 97, 69, f.level, Ink, UiType::Large, UiPainter::Right);
    const std::pair<const char*, QString> rows[] = {{"NATURE", f.nature}, {"ABILITY", f.ability}, {"ITEM", f.item}};
    for (int k = 0; k < 3; k++)
    {
        const int label = ui.width(rows[k].first, UiType::Large) / Dot + 6;
        write(ui, 292, 97 + Row * (k + 1), 60, rows[k].first, Ink);
        // (a long name in smaller letters before it is cut)
        const UiType type = ui.width(rows[k].second, UiType::Large) > (157 - label) * Dot ? UiType::Body : UiType::Large;
        write(ui, 292 + label, 97 + Row * (k + 1) + (type.scale == Dot ? 0 : 2), 157 - label, rows[k].second, Ink, type, UiPainter::Right);
    }
}



void addFacts(PictureKey& key, const Facts& f)
{
    key << f.there << f.egg << f.shiny << f.number << f.species << f.name << f.nature << f.ability << f.item << f.level << f.gender << f.marks << f.tier << f.tierName << f.sprite.cacheKey();
    for (const QImage& t : f.types) key << t.cacheKey();
}

// ---- what opens over it ----------------------------------------------------------------------------

// Details. One or two affixes: as in the approved picture. More: smaller, in two columns, and what is over them closer
// together, with BACK beside their heading
bool close(const View& v) { return v.affixes.size() > 2; }
constexpr int AffixEnd = 218;
UiLine affixName(const View::Affix& a) { return {{a.name, Ink, true}}; }

// (as many lines as there is room for: a text of ours that is longer ends in "...")
void words(Pen& ui, const QRect& r, const QString& text, UiType type)
{
    QStringList lines = UiText::Wrap(ui.rom, text, r.width(), type);
    const int high = UiText::High(type), most = std::max(1, r.height() / high);
    if (lines.size() > most)
    {
        lines = lines.mid(0, most);
        lines.last() += "...";
    }
    for (int i = 0; i < int(lines.size()); i++) ui.text(QRect(r.x(), r.y() + i * high, r.width(), high), UiLine{{lines[i], Ink, true}}, type);
}

std::vector<QRect> affixPlaces(const RomArt& art, const View& v)
{
    std::vector<QRect> at;
    const int count = int(v.affixes.size());
    if (!close(v))
    {
        bool longer = false;   // than the one line the picture has for it, plain or in numbers: the same places for both
        for (const View::Affix& a : v.affixes) longer = longer || UiText::Wrap(art, a.longest, 220 * Dot, UiType::Body).size() > 1;
        for (int i = 0; i < count; i++) at.push_back(At(130, 150 + (longer ? 34 : 28) * i, i ? 230 : 316, longer ? 34 : 28));
        return at;
    }
    constexpr int Top = 120;
    const int rows = (count + 1) / 2, high = (AffixEnd - Top) / rows;
    for (int i = 0; i < count; i++) at.push_back(At(130 + 162 * (i / rows), Top + high * (i % rows), 154, high));
    return at;
}

void drawAffixes(Pen& ui, const View& v)
{
    const int y = close(v) ? 100 : 134, word = write(ui, 130, y, 90, "AFFIXES", Male) / Dot;
    if (v.affixes.empty()) { write(ui, 130, 152, 300, "None: a plain Pokémon.", Ink, UiType::Body); return; }
    write(ui, 142 + word, y + 4, (close(v) ? 212 : 304) - word, v.help, Pale, UiType::Note, UiPainter::Left, true);
    const std::vector<QRect> places = affixPlaces(ui.rom, v);
    for (size_t i = 0; i < places.size(); i++)
    {
        const View::Affix& a = v.affixes[i];
        const QRect& r = places[i];
        if (close(v))
        {
            const UiType name = places.size() > 4 ? UiType::Note : UiType::Body;
            const int high = UiText::High(name);
            ui.text(QRect(r.x(), r.y(), r.width(), high), affixName(a), name);
            words(ui, r.adjusted(3 * Dot, high, 0, 0), a.text, UiType::Note);
            continue;
        }
        ui.text(QRect(r.x(), r.y(), r.width(), UiText::High(UiType::Large)), affixName(a), UiType::Large);
        const QRect room = r.adjusted(10 * Dot, 14 * Dot, 0, 0);
        const bool one = UiText::Wrap(ui.rom, a.longest, room.width(), UiType::Body).size() == 1;
        words(ui, room, a.text, one ? UiType::Body : UiType::Note);
    }
}

void drawDetails(Pen& ui, const View& v)
{
    const Facts& f = v.facts;
    folder(ui, Folder);
    const int name = write(ui, 130, 48, 100, f.name, Ink, UiType::Large, UiPainter::Left, true) / Dot;
    drawGender(ui, 134 + name, 48, f.gender);
    write(ui, 150 + name, 48, 60, f.level, Ink);
    if (f.name != f.species) write(ui, 236, 50, 110, f.species, Pale, UiType::Body);
    int x = 130;
    for (const QImage& type : f.types)
    {
        ui.picture(At(x, 66, 0, 0).topLeft(), Dot, type, TypeSign);
        x += 36;
    }
    if (f.tier > 0) x += 10 + write(ui, x + 4, 65, 80, f.tierName, {Tier[std::min(f.tier, 4)], DarkEdge}, UiType::Body) / Dot;
    if (f.shiny) write(ui, x + 4, 65, 60, "Shiny", Female, UiType::Body);
    drawSprite(ui, f, At(376, 38, 70, 43));
    if (f.egg)
    {
        write(ui, 130, 90, 300, "An Egg. Keep it in the party to hatch it.", Ink, UiType::Body);
        return;
    }
    if (close(v))
    {
        box(ui, 124, 82, 327, 16, PaperOther);
        const std::pair<const char*, QString> facts[] = {{"NATURE", f.nature}, {"ABILITY", f.ability}, {"ITEM", f.item}};
        constexpr int From[4] = {130, 214, 336, 450};
        for (int k = 0; k < 3; k++)
        {
            const int label = write(ui, From[k], 86, 40, facts[k].first, Pale, UiType::Note) / Dot + 4;
            write(ui, From[k] + label, 84, From[k + 1] - From[k] - label - 4, facts[k].second, Ink, UiType::Body);
        }
    }
    else
    {
        const std::pair<const char*, QString> rows[] = {{"NATURE", f.nature}, {"ABILITY", f.ability}, {"ITEM", f.item}};
        for (int k = 0; k < 3; k++)
        {
            box(ui, 124, 82 + 16 * k, 327, 16, k % 2 ? Paper : PaperOther);
            write(ui, 130, 83 + 16 * k, 90, rows[k].first, Ink);
            write(ui, 230, 83 + 16 * k, 216, rows[k].second, Ink);
        }
    }
    drawAffixes(ui, v);
}

void drawItems(Pen& ui, const View& v)
{
    folder(ui, Folder);
    write(ui, 130, 48, 315, v.heading, Ink, UiType::Large, UiPainter::Left, true);
    if (v.items.empty()) write(ui, 130, 100, 315, "Nothing in the Bag a Pokémon can hold.", Pale, UiType::Body);
}

QRect itemAt(const View& v, int k) { return QRect(P(126 + 163 * (k % 2)), P(66) + (k / 2) * ItemStep - v.itemsUp, 158 * Dot, 29 * Dot); }

void drawItemRows(Pen& ui, const View& v)
{
    for (int k = 0; k < int(v.items.size()); k++)
    {
        const View::Item& item = v.items[k];
        const QRect r = itemAt(v, k);
        ui.fill(r, item.picked ? Title : PaperEdge);
        ui.fill(r.adjusted(Dot, Dot, -Dot, -Dot), item.picked ? Light : k % 4 < 2 ? PaperOther : PaperThird);
        ui.icon(QPoint(r.x() + 16 * Dot, r.y() + 14 * Dot), Dot, item.icon);
        const int count = ui.width(item.count, UiType::Large);
        ui.text(QRect(r.x() + 32 * Dot, r.y() + 7 * Dot, r.width() - 40 * Dot - count, UiText::High(UiType::Large)), item.name, Ink, UiType::Large);
        ui.text(QRect(r.x() + 100 * Dot, r.y() + 7 * Dot, 52 * Dot, UiText::High(UiType::Large)), item.count, Ink, UiType::Large, UiPainter::Right);
    }
}

// A piece of a wallpaper in a frame; the box on show, or the pad's, in red
void drawThumb(Pen& ui, int wall, const QRect& at, QPoint from, bool lit)
{
    ui.fill(at.adjusted(-2 * 2, -2 * 2, 2 * 2, 2 * 2).adjusted(-4, -4, 4, 4), lit ? Picked : Dark);
    if (lit) ui.fill(at.adjusted(-4, -4, 4, 4), White);
    ui.picture(at.topLeft(), Dot, ui.game(QString("pc.wall.%1").arg(wall)), QRect(from, at.size() / Dot));
}

// Eight boxes as the approved picture has them; more stand closer
struct Tiles { int across, wide, high, stepX, stepY, top; };
Tiles tilesOf(int count) { return count <= 8 ? Tiles{4, 74, 34, 80, 68, 74} : Tiles{6, 50, 20, 54, 36, 72}; }
QRect boxAt(int k, int count) { const Tiles t = tilesOf(count); return At(129 + t.stepX * (k % t.across), t.top + t.stepY * (k / t.across), t.wide, t.high); }

void drawJump(Pen& ui, const View& v)
{
    const int count = int(v.all.size());
    const Tiles t = tilesOf(count);
    const bool large = count <= 8;
    for (int k = 0; k < count; k++)
    {
        const View::Box& b = v.all[k];
        const QRect r = boxAt(k, count);
        drawThumb(ui, b.wall, r, QPoint(39, 36), b.now || b.focus);
        for (int j = 0; j < int(b.dots.size()); j++)
            if (b.dots[j]) ui.fill(QRect(r.x() + (large ? 8 + 10 * (j % 6) : 2 + 8 * (j % 6)) * Dot, r.y() + (large ? 4 + 6 * (j / 6) : 2 + 3 * (j / 6)) * Dot + (large ? 0 : j / 6 * 2), 3 * Dot, 2 * Dot), b.dots[j]);
        if (!b.found.isEmpty())
        {
            const int wide = ui.width(b.found, UiType::Body) / Dot * Dot + 4 * Dot;
            const QRect chip(r.x() + r.width() - wide - Dot, r.y() + Dot, wide, 13 * Dot);
            ui.fill(chip, Title);
            ui.text(chip, b.found, OnButton, UiType::Body, UiPainter::Centre);
        }
        const UiType type = large ? UiType::Large : UiType::Note;
        const int y = r.y() + r.height() + (large ? 4 : 2) * Dot, number = ui.width(b.count, type);
        ui.text(QRect(r.x(), y, r.width() - number - Dot, UiText::High(type)), UiLine{{b.name, Ink, true}}, type);
        ui.text(QRect(r.x(), y, t.wide * Dot, UiText::High(type)), b.count, b.empty ? Pale : Ink, type, UiPainter::Right);
    }
}

QRect wallAt(int k) { return At(129 + 80 * (k % 4), 71 + 37 * (k / 4), 74, 20); }

void drawWalls(Pen& ui, const View& v)
{
    for (int k = 0; k < int(v.walls.size()); k++)
    {
        const QRect r = wallAt(k);
        drawThumb(ui, k, r, QPoint(41, 56), v.walls[k].now || v.walls[k].focus);
        ui.text(QRect(r.x() - 3 * Dot, r.y() + 22 * Dot, r.width() + 6 * Dot, UiText::High(UiType::Body)), v.walls[k].name, v.walls[k].now ? Female : Ink, UiType::Body, UiPainter::Centre);
    }
}

constexpr QRect NameField = At(129, 92, 317, 24);
void drawRename(Pen& ui, const View& v)
{
    write(ui, 130, 74, 315, v.heading, Ink, UiType::Large, UiPainter::Left, true);
    ui.fill(NameField, v.wantedFocus ? Picked : Title);
    ui.fill(NameField.adjusted(Dot, Dot, -Dot, -Dot), White);
    const int end = write(ui, 135, 96, 240, v.typed, Ink, UiType::Large, UiPainter::Left, true) / Dot;
    box(ui, 136 + end, 97, 2, 13, Title);
    write(ui, 380, 96, 60, v.room, Pale, UiType::Large, UiPainter::Right);
}

QPoint markAt(int k) { return QPoint(324 + 46 * (k % 3), 100 + 34 * (k / 3)); }   // a mark's middle

void drawMarksFolder(Pen& ui, const View& v)
{
    folder(ui, FolderSmall);
    write(ui, 294, 50, 152, v.heading, Ink, UiType::Large, UiPainter::Left, true);
    for (int k = 0; k < 6; k++)
    {
        const QPoint c = markAt(k);
        const QPoint corner = At(c.x() - 15, c.y() - 12, 0, 0).topLeft();
        ui.part(corner, Dot, "pc.hex");
        drawMarks(ui, v.marks, At(c.x() - 8, c.y() - 8, 0, 0).topLeft(), 2 * Dot, k);
    }
    if (v.markFocus >= 0) ui.part(At(markAt(v.markFocus).x() + 6, markAt(v.markFocus).y() - 22, 0, 0).topLeft(), Dot, "pc.pointer");
}

// ---- Search ----------------------------------------------------------------------------------------

// The field's left end over the label, the game's pixels: . the label's own
const std::vector<const char*> FieldEndArt = {
    "..........bccccccccc", ".........bbcbbbbbbbb", ".........bcbeeeeeeee", "........bbcbebbbeeee", "........bcbebccbeeee", ".......bbcbebcbeeeee", ".......bcbebccbeeeee",
    "......bbcbebcbeeeeee", "......bcbebccbeeeeee", ".....bbcbebcbeeeeeee", ".....bcbebccbeeeeeee", "....bbcbebcbeeeeeeee", "....bcbebccbeeeeeeee", "...bbcbebcbeeeeeeeee",
    "...bcbebccbeeeeeeeee", "..bbcbebcbeeeeeeeeee", "..bcbeebbbeeeeeeeeee", "..bcbeeeeeeeeeeeeeee", "..bcbbbbbbbbbbbbbbbb", "..bccccccccccccccccc", "..bbbbbbbbbbbbbbbbbb"};
const std::vector<std::pair<char, QRgb>> FieldArtColours = {{'b', FieldBlue}, {'c', FieldLight}, {'e', Field}};
constexpr int RowX = 2, RowWide = 456, FieldFrom = 128, FieldRows = 21, Repeats = 11;   // (the row that repeats in a high one)

void filterRow(Pen& ui, int y, int high, const char* label)
{
    ui.part(At(RowX, y, 120, high), "pc.label");
    const int more = high - 24, end = RowX + RowWide;
    for (int r = 0; r < FieldRows + more; r++)
    {
        const int own = r <= Repeats ? r : r <= Repeats + more ? Repeats : r - more;
        ui.pixels(At(RowX + 108, y + r, 0, 0).topLeft(), Dot, {FieldEndArt[own]}, FieldArtColours);
        const bool face = own >= 2 && own <= 17;
        box(ui, RowX + FieldFrom, y + r, end - RowX - FieldFrom, 1, face ? Field : own == 0 || own == 19 ? FieldLight : FieldBlue);
        if (face) { const int wide = 8 + (own - 2) / 2; box(ui, end - wide, y + r, wide, 1, FieldEnd); }
    }
    box(ui, RowX + 118, y + high - 1, end - RowX - 118, 1, FieldBlue);
    write(ui, 10, y + (high > 24 ? 12 : 4), 104, label, Label, UiType::Large, UiPainter::Centre);
}

constexpr QRect Wanted = At(120, 40, 338, 21), Found = At(151, 158, 158, 15);
QRect tierAt(int k) { constexpr int From[6] = {130, 164, 222, 272, 334, 404}; return At(From[k], 74, From[k + 1] - From[k] - 4, 17); }
// (a phone's two rows of types stand apart, for a finger)
QRect typeAt(int k, bool phone) { return At(130 + 36 * (k % 9), 110 + (phone ? 22 : 15) * (k / 9), 32, 12); }

void drawSearch(Pen& ui, const View& v)
{
    filterRow(ui, 40, 24, "Name");
    filterRow(ui, 72, 24, "Rarity");
    filterRow(ui, 104, v.phone ? 52 : 40, "Type");
    if (v.wanted.isEmpty()) write(ui, 134, 44, 300, "Type a name", v.wantedFocus ? FieldOn : FieldDim);
    else
    {
        const int end = write(ui, 134, 44, 300, v.wanted, v.wantedFocus ? FieldOn : Label, UiType::Large, UiPainter::Left, true) / Dot;
        box(ui, 135 + end, 45, 2, 13, FieldLight);
    }
    for (int k = 0; k < int(v.tiers.size()); k++)
    {
        const bool on = IsPicked(v.tiers[k].state);
        const QRect r = tierAt(k);
        const UiInk ink = on ? (k ? UiInk{Tier[k], FieldOn.shadow} : FieldOn) : k ? UiInk{mix(Tier[k], Field, 0.75), FieldDim.shadow} : FieldDim;
        ui.text(QRect(r.x() + 4 * Dot, r.y(), r.width() - 4 * Dot, r.height()), v.tiers[k].words, ink, k ? UiType::Body : UiType::Large);
        if (on || k == v.tierFocus) ui.fill(QRect(r.x() + 4 * Dot, r.bottom() + 1 - Dot, r.width() - 8 * Dot, Dot), k == v.tierFocus ? UiColours::Box : FieldLight);
    }
    for (int k = 0; k < int(v.types.size()); k++)
    {
        const View::Type& t = v.types[k];
        const QRect r = typeAt(k, v.phone);
        if (t.chosen || t.focus) ui.fill(r.adjusted(-Dot, -Dot, Dot, Dot), t.focus ? UiColours::Box : FieldLight);
        ui.picture(r.topLeft(), Dot, t.chosen ? t.sign : faded(t.sign, 0.6), TypeSign);
    }
    sheet(ui, Found, false);
    write(ui, 155, 163, 150, v.found, Ink, UiType::Note, UiPainter::Centre);
}

// Where the open one's buttons stand, in the order the view names them
std::vector<QRect> buttonPlaces(const View& v)
{
    switch (v.over)
    {
    case View::Over::Details: return {At(364, close(v) ? 99 : 199, 83, 19)};
    case View::Over::Items: return {At(232, 196, 108, 22), At(342, 196, 108, 22), At(128, 196, 24, 22), At(154, 196, 24, 22)};
    case View::Over::Jump:
    case View::Over::Wallpaper: return {At(128, 47, 83, 19), At(214, 47, 83, 19), At(300, 47, 83, 19)};
    case View::Over::Rename: return {At(128, 47, 83, 19), At(214, 47, 83, 19), At(300, 47, 83, 19), At(232, 190, 108, 22), At(342, 190, 108, 22)};
    case View::Over::Marks: return {At(316, 168, 108, 22), At(316, 193, 108, 22)};
    case View::Over::Search: return {At(118, 186, 108, 22), At(234, 186, 108, 22)};
    case View::Over::Ask: return {At(344, 170, 108, 24), At(344, 195, 108, 24)};
    case View::Over::None: break;
    }
    return {};
}

void drawButtons(Pen& ui, const View& v)
{
    const std::vector<QRect> at = buttonPlaces(v);
    for (size_t k = 0; k < std::min(at.size(), v.buttons.size()); k++)
    {
        const Button& b = v.buttons[k];
        if (b.target.isEmpty()) continue;
        if (v.over == View::Over::Ask) ui.pill(at[k], b.words, b.state, UiPainter::Left);
        else if (b.words == "sign.up" || b.words == "sign.down")
        {
            if (IsPicked(b.state)) ui.fill(at[k], Light);
            ui.part(at[k].topLeft() + QPoint(4 * Dot, 2 * Dot), Dot, b.words == "sign.up" ? "sign.up" : "sign.down");
        }
        else slanted(ui, at[k], b);
        if (b.pointed) ui.part(at[k].topRight() + QPoint(-22 * Dot, -8 * Dot), Dot, "pc.pointer");
    }
}

void addOpen(PictureKey& key, const View& v)
{
    key << v.over << v.heading << v.help << v.typed << v.room << v.marks << v.markFocus << v.wanted << v.wantedFocus << v.found << v.tierFocus << v.items.empty();
    for (const Button& b : v.buttons) add(key, b);
    for (const View::Affix& a : v.affixes) key << a.name << a.text << a.longest;
    for (const View::Box& b : v.all)
    {
        key << b.name << b.count << b.found << b.wall << b.now << b.focus << b.empty;
        for (QRgb dot : b.dots) key << dot;
    }
    for (const View::Wall& w : v.walls) key << w.name << w.now << w.focus;
    for (const Button& t : v.tiers) add(key, t);
    for (const View::Type& t : v.types) key << t.sign.cacheKey() << t.chosen << t.focus;
}

// ---- what can be tapped --------------------------------------------------------------------------

void touchOpen(UiPage& page, const RomArt& art, const View& v)
{
    using Over = View::Over;
    // (a question has no window of its own: the place round its two buttons, clear of their ends)
    page.touch("pc.dialog", v.over == Over::Search ? Mid : v.over == Over::Marks ? FolderSmall : v.over == Over::Ask ? At(342, 168, 112, 53) : Folder);
    const std::vector<QRect> places = affixPlaces(art, v);
    if (v.over == Over::Details)
        for (int i = 0; i < int(places.size()); i++) page.touch(QString("pc.affix.%1").arg(i), places[i]);
    for (int k = 0; k < int(v.items.size()); k++)
        if (const QRect r = itemAt(v, k).intersected(ItemList); r.height() >= ItemStep / 2) page.touch(v.items[k].target, r);
    for (int k = 0; k < int(v.all.size()); k++)
    {
        const QRect r = boxAt(k, int(v.all.size()));
        page.touch(v.all[k].target, r.adjusted(0, 0, 0, (v.all.size() <= 8 ? 20 : 10) * Dot));
    }
    for (int k = 0; k < int(v.walls.size()); k++) page.touch(v.walls[k].target, wallAt(k).adjusted(0, 0, 0, 14 * Dot));
    if (v.over == Over::Rename) page.touch("pc.win.1008", NameField);
    if (v.over == Over::Marks)
        for (int k = 0; k < 6; k++) page.touch(QString("pc.win.%1").arg(1010 + k), At(markAt(k).x() - 15, markAt(k).y() - 12, 31, 25));
    if (v.over == Over::Search)
    {
        page.touch("pc.win.1008", Wanted);
        for (int k = 0; k < int(v.tiers.size()); k++) page.touch(v.tiers[k].target, tierAt(k));
        for (int k = 0; k < int(v.types.size()); k++) page.touch(v.types[k].target, typeAt(k, v.phone));
    }
    const std::vector<QRect> at = buttonPlaces(v);
    for (size_t k = 0; k < std::min(at.size(), v.buttons.size()); k++)
        if (!v.buttons[k].target.isEmpty()) page.touch(v.buttons[k].target, at[k]);
}

void touchPage(UiPage& page, const View& v)
{
    for (int k = 0; k < int(v.cells.size()); k++) page.touch(QString("pc.cell.%1").arg(k), At(CellAt(k).x() + 4, CellAt(k).y() + 5, 24, 24));
    for (int k = 0; k < 6; k++) page.touch(QString("pc.party.%1").arg(100 + k), At(HexAt(k).x(), HexAt(k).y() - 2, 48, 53));
    for (int k = 0; k < int(v.actions.size()); k++)
        if (!v.actions[k].target.isEmpty()) page.touch(v.actions[k].target, actionAt(k, v.phone));
    page.touch("pc.box.300", At(BoxX + 1, BoxY + 4, 21, 18));
    page.touch("pc.box.301", At(BoxX + 136, BoxY + 4, 21, 18));
    page.touch("pc.box.305", At(BoxX + 24, BoxY + 4, 110, 18));
    page.touch(v.search.target, SearchAt);
    page.touch(v.boxes.target, BoxesAt);
}
}

QRect Window() { return Frame; }
QRect ItemsAt() { return ItemList; }

void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips)
{
    using Over = View::Over;
    const auto draw = [&](const QRect& r, const PictureKey& key, const auto& what) {
        page.piece(r, key, [&](UiPainter& ui) {
            Pen pen(ui, v, art);
            ground(pen);
            what(pen);
        });
    };
    const bool folderOver = v.over == Over::Details || v.over == Over::Items || v.over == Over::Jump || v.over == Over::Rename || v.over == Over::Wallpaper;
    if (v.shade) page.back(UiColours::Shade);
    page.touch("pc.page", Frame);

    draw(Top, PictureKey("pc.top") << v.title << v.aside, [&](Pen& ui) {
        box(ui, 1, 2, 132, 24, Line);
        box(ui, 2, 3, 130, 4, Title);
        box(ui, 2, 7, 130, 1, LightLow);
        box(ui, 2, 8, 130, 17, Light);
        box(ui, 3, 4, 2, 2, White);
        write(ui, 7, 7, 124, v.title, OnTitle);
        if (!v.aside.isEmpty()) write(ui, 84, 9, 45, v.aside, OnTitle, UiType::Body, UiPainter::Right);
    });
    draw(Foot, PictureKey("pc.foot") << v.message, [&](Pen& ui) {
        ui.fill(Says, Line);
        ui.fill(Says.adjusted(4, 4, -4, -4), UiColours::BoxShadow);
        ui.fill(Says.adjusted(8, 8, -8, -8), White);
        const UiType type = ui.width(v.message, UiType::Large) > Says.width() - 14 * Dot ? UiType::Body : UiType::Large;
        ui.text(QRect(P(9), P(229), Says.width() - 14 * Dot, UiText::High(UiType::Large)), UiLine{{v.message, Ink, true}}, type);
        ui.part(Close.topLeft() + QPoint(3 * Dot, 3 * Dot), Dot, "sign.close");
        ui.part(Back.topLeft() + QPoint(3 * Dot, 3 * Dot), Dot, "sign.back");
    });
    page.touch("pc.close.304", Close);
    page.touch("pc.back.307", Back);

    if (v.over == Over::Search)
    {
        PictureKey key("pc.search");
        addOpen(key, v);
        draw(Mid, key, [&](Pen& ui) { drawSearch(ui, v); drawButtons(ui, v); });
    }
    else
    {
        PictureKey party("pc.party");
        party << (v.picked >= 100 ? v.picked : -1) << (v.put >= 100 ? v.put : -1);
        for (const View::Member& m : v.party)
        {
            add(party, m.slot);
            party << m.name << m.level << m.hp << m.most;
        }
        draw(Left, party, [&](Pen& ui) { drawParty(ui, v); });
    }
    if (folderOver)
    {
        PictureKey key("pc.folder");
        addOpen(key, v);
        addFacts(key, v.facts);
        draw(Beside, key, [&](Pen& ui) {
            if (v.over == Over::Details) drawDetails(ui, v);
            else if (v.over == Over::Items) drawItems(ui, v);
            else
            {
                folder(ui, Folder);
                if (v.over == Over::Jump) drawJump(ui, v);
                else if (v.over == Over::Wallpaper) drawWalls(ui, v);
                else drawRename(ui, v);
            }
            drawButtons(ui, v);
        });
        if (v.over == Over::Items && !v.items.empty())
        {
            PictureKey rows("pc.items");
            rows << v.itemsUp;
            for (const View::Item& item : v.items) rows << item.name << item.count << item.icon.cacheKey() << item.picked;
            page.piece(ItemList, rows, [&](UiPainter& ui) {
                Pen pen(ui, v, art);
                pen.fill(ItemList, Paper);
                drawItemRows(pen, v);
            });
        }
    }
    else if (v.over != Over::Search)
    {
        PictureKey middle("pc.middle");
        middle << v.wall << v.box << v.count << v.where << v.boxFocus << (v.picked < 100 ? v.picked : -1) << (v.put < 100 ? v.put : -1);
        for (const Slot& s : v.cells) add(middle, s);
        add(middle, v.search);
        add(middle, v.boxes);
        draw(Middle, middle, [&](Pen& ui) {
            drawBox(ui, v);
            slanted(ui, SearchAt, v.search);
            slanted(ui, BoxesAt, v.boxes);
        });
        PictureKey right("pc.right");
        addFacts(right, v.facts);
        for (const Button& b : v.actions) add(right, b);
        addOpen(right, v);
        draw(Right, right, [&](Pen& ui) {
            if (v.over == Over::Marks) drawMarksFolder(ui, v);
            else drawFacts(ui, v.facts, v.phone);
            if (v.over == Over::None)
                for (int k = 0; k < int(v.actions.size()); k++) slanted(ui, actionAt(k, v.phone), v.actions[k]);
            drawButtons(ui, v);
        });
    }
    if (v.over == Over::None) touchPage(page, v);
    else touchOpen(page, art, v);

    // the lifted one, over its space or under the finger
    if (v.carried.there && v.over == Over::None && (v.byFinger || v.put >= 0))
    {
        const QRect from = iconAt(0), r = from.adjusted(-2 * Dot, -11 * Dot, 6 * Dot, 0);
        QPointF by;
        if (v.byFinger) by = (v.finger - page.toWindow(from).center()) / page.unit();
        else by = iconAt(v.put).topLeft() - from.topLeft();
        PictureKey key("pc.carried");
        add(key, v.carried);
        page.piece(r, key, [&](UiPainter& ui) {
            Pen pen(ui, v, art);
            pen.picture(from.topLeft() - QPoint(Dot, 7 * Dot), Dot, outlined(iconOf(v.carried), Picked));
            pen.part(from.topLeft() + QPoint(20 * Dot, -4 * Dot), Dot, "pc.pointer");
        }, UiPage::Middle, by);
    }
    if (!tips.empty())
        page.piece(Tips, PictureKey("pc.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, Tips, UiPainter::Right); });
}
}
