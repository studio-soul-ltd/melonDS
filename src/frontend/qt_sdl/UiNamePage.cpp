#include "UiNamePage.h"

#include <algorithm>
#include <cmath>

#include <QJsonArray>

#include "GameData.h"
#include "NameSigns.h"
#include "UiKeys.h"

namespace NamePageColours
{
// the grid's uprights over the band and under it: down to which row in which tone
struct Tone { int to; QRgb ink; };
constexpr int GridTo = 112;                            // the grid's last row
constexpr Tone Upper[] = {{0, 0xFF103851}, {2, 0xFF184159}, {4, 0xFF205169}, {6, 0xFF286171}, {8, 0xFF306982}, {11, 0xFF41798A}},
               Lower[] = {{55, 0xFF41798A}, {57, 0xFF306982}, {59, 0xFF286171}, {61, 0xFF205169}, {63, 0xFF184159}, {96, 0xFF103851}, {104, 0xFF082841}, {GridTo, 0xFF082030}};
constexpr QRgb Stripe[] = {0xFF308261, 0xFF419271}, Shaded[] = {0xFF287151, 0xFF387961}, Edge = 0xFFCBFBFB, EdgeShaded = 0xFF71BAA2;   // the banner
constexpr QRgb Light = 0xFFAACBCB, Middle = 0xFF71929A, Dark = 0xFF415969;                                                            // the bracket
struct Under { QRgb edge, end, line; };                // the line under a letter's place, and where the next one goes
constexpr Under ALetter = {0xFF204149, 0xFF518A9A, 0xFF51B2CB}, NextLetter = {0xFF305961, 0xFF61A2B2, 0xFF79CBE3};
}

namespace
{
using namespace NamePageColours;
using UiKeys::Dot;                                     // one of the game's pixels: 4 grid pixels
// ---- the approved picture's places, grid pixels. The band's own keep to the window's sides, the keys to its middle
constexpr int Slots = 364, SlotStep = 64, SlotWide = 56, LineTop = 184;   // the letters' places and the lines under them
constexpr int AskLeft = 368, RightEdge = 1856;
constexpr QRect Ask(AskLeft, 50, 1488, 60), Count(1560, 152, 296, 48), Tips(700, 50, 1156, UiPrompts::High);
constexpr int KeysLeft = 104, KeysTop = 264, Step = 156, RowStep = 152, KeyWide = 148, KeyHigh = 144, KeyGap = 8, Rows = 5;
constexpr UiPlace AtLeft{UiPlace::Left, UiPlace::Centre}, AtRight{UiPlace::Right, UiPlace::Centre};

// ---- the ground: the game's grid, fading out below, and the band between two bright lines ----------
// All in the game's pixels, by the row; the grid goes on where the window is wider or higher than the picture
constexpr int Tile = 8, UpperColumn = 7, LowerColumn = 3;   // an upright every 8 columns, moved over under the band
constexpr int BandFrom = 12, BandTo = 52;      // the dark band's rows
QRgb GridInk(int y)   // an upright's in row y; 0: none there
{
    if (y < BandFrom) { for (const Tone& t : Upper) if (y <= t.to) return t.ink; }
    else if (y > BandTo) { for (const Tone& t : Lower) if (y <= t.to) return t.ink; }
    return 0;
}
bool FullRow(int y) { return y < BandFrom - 1 ? (y - 3) % Tile == 0 : y == BandFrom - 1 || y == BandTo + 1 || (y >= 61 && (y - 61) % Tile == 0); }

void DrawGrid(UiPainter& ui, const QRect& all)
{
    ui.fill(all, KeyColours::Behind);
    const int first = int(std::floor(all.y() / qreal(Dot))), last = std::min(GridTo, all.bottom() / Dot);
    for (int y = first; y <= last; y++)
    {
        const QRgb ink = GridInk(y);
        if (!ink) continue;
        if (FullRow(y)) { ui.fill(QRect(all.x(), y * Dot, all.width(), Dot), ink); continue; }
        const int column = y < BandFrom ? UpperColumn : LowerColumn;
        for (int x = int(std::floor(all.x() / qreal(Tile * Dot))) * Tile + column; x * Dot <= all.right(); x += Tile) ui.fill(QRect(x * Dot, y * Dot, Dot, Dot), ink);
    }
}

// The green banner: stripes, a light edge, its point to the right; from the window's edge, its body at `left`
void DrawBanner(UiPainter& ui, int from, int left)
{
    constexpr int Top = 3, Foot = 54, Point = 72, Shade = 4;
    for (int y = Top; y <= Foot; y++)
    {
        const int end = Point - qRound(std::abs(y - (Top + Foot) / 2.0) * 6 / 17), tone = (y - Top) % 4 > 1, x = left + end * Dot;
        const bool edge = y == Top || y == Foot;
        ui.fill(QRect(from, y * Dot, x - from, Dot), edge ? Edge : Stripe[tone]);
        ui.fill(QRect(from, y * Dot, Shade * Dot, Dot), edge ? EdgeShaded : Shaded[tone]);
        ui.fill(QRect(x, y * Dot, Dot, Dot), Edge);
        ui.fill(QRect(x + Dot, y * Dot, Dot, Dot), KeyColours::Behind);
    }
}

// The light bracket at each side of the keys
void DrawBracket(UiPainter& ui)
{
    constexpr int Left = 8, Top = 75, Foot = 245, Across = 479;
    static const char* const Corner[] = {"    dmbbbbbbmd", "  dmbmd", " dbmd", " mmd", "dbd", "mm", "bd"};
    constexpr int High = int(std::size(Corner));
    auto dot = [&](int x, int y, int high, QRgb ink) {
        for (int at : {x, Across - x}) ui.fill(QRect(at * Dot, y * Dot, Dot, high * Dot), ink);
    };
    for (int row = 0; row < High; row++)
        for (int x = 0; Corner[row][x]; x++)
            if (const char c = Corner[row][x]; c != ' ')
                for (int y : {Top + row, Foot - row}) dot(Left + x, y, 1, c == 'b' ? Light : c == 'm' ? Middle : Dark);
    dot(Left, Top + High, Foot - Top + 1 - 2 * High, Light);
}

// The line under a letter's place; next: where the next one goes
void DrawLine(UiPainter& ui, int x, bool next)
{
    const auto& [edge, end, line] = next ? NextLetter : ALetter;
    auto dots = [&](int from, int row, int n, QRgb ink) { ui.fill(QRect(x + from * Dot, LineTop + row * Dot, n * Dot, Dot), ink); };
    dots(1, 1, 12, edge);
    dots(0, 2, 14, edge);
    dots(1, 2, 12, end);
    dots(2, 2, 10, line);
    dots(1, 3, 12, edge);
}
}

void UiNamePage::begin(const Field& field, bool pad)
{
    cursor.start(pad);
    signs = false;
    capitals = field.letters == UiKeySheet::Letters::Code || (field.letters == UiKeySheet::Letters::Name && field.text().isEmpty());
    shown.clear();
    targets.lost();
    targets.slides = true;
}

// ---- the keys --------------------------------------------------------------------------------------

std::vector<UiNamePage::Key> UiNamePage::keys(const Field& field, const QString& text) const
{
    std::vector<Key> all;
    auto add = [&](Key::What what, const QString& label, int row, int column, int wide = 1) {
        const bool can = what == Key::Sign ? field.takes(label[0], text) : what == Key::Space ? field.takes(' ', text) : what != Key::Ok || bool(field.done);
        all.push_back({what, label, QRect(KeysLeft + column * Step, KeysTop + row * RowStep, wide * Step - KeyGap, KeyHigh), can});
    };
    constexpr int Last = Rows - 1, BesideShift = 2;
    for (int row = 0; row < Last; row++)
    {
        const std::u16string_view signsHere = signs ? NameSigns::FullSigns[row] : NameSigns::FullLetters[row];
        const int first = !signs && row == Last - 1 ? BesideShift : 0;
        for (int i = 0; i < int(signsHere.size()); i++)
        {
            const QString sign = QChar(signsHere[i]);
            add(Key::Sign, capitals && !signs ? sign.toUpper() : sign, row, first + i);
        }
    }
    if (!signs) add(Key::Shift, "Shift", Last - 1, 0, BesideShift);
    add(Key::Page, signs ? "ABC" : "#+=", Last, 0, 2);
    add(Key::Space, "Space", Last, 2, 4);
    add(Key::Erase, "DELETE", Last, 6, 2);
    add(Key::Ok, "OK", Last, 8, 3);
    return all;
}

std::vector<QRect> UiNamePage::places(const std::vector<Key>& all)
{
    std::vector<QRect> at;
    for (const Key& k : all) at.push_back(k.at);
    return at;
}

const UiNamePage::Key* UiNamePage::picked(const std::vector<Key>& all) const
{
    const int i = cursor.shown() ? cursor.picked(places(all)) : -1;
    return i < 0 ? nullptr : &all[i];
}

void UiNamePage::use(const Key& k, const Field& field)
{
    if (!k.can) return;
    switch (k.what)
    {
    case Key::Sign: type(k.label[0], field); break;
    case Key::Space: type(' ', field); break;
    case Key::Erase: erase(field); break;
    case Key::Shift: capitals = !capitals; break;
    case Key::Page: signs = !signs; break;
    case Key::Ok: field.done(); break;
    }
}

void UiNamePage::type(QChar sign, const Field& field)
{
    const bool name = field.letters == UiKeySheet::Letters::Name;
    if (name) sign = GameData::GlyphCode(sign.unicode());
    if (!field.takes(sign, field.text())) return;
    if (name) capitals = false;                        // (a name's first letter)
    field.type(QString(sign));
}

void UiNamePage::erase(const Field& field)
{
    field.erase();
    if (field.letters == UiKeySheet::Letters::Name && field.text().isEmpty()) capitals = true;
}

// ---- input ----------------------------------------------------------------------------------------

bool UiNamePage::press(QPoint at)
{
    const bool was = cursor.shown();
    cursor.hide();
    targets.press(at);
    return was || !targets.pressed().isEmpty();
}

bool UiNamePage::drag(QPoint at)
{
    const QString was = targets.pressed();
    targets.drag(at);
    return targets.pressed() != was;
}

bool UiNamePage::release(QPoint at, bool lost, const Field& field)
{
    const QString tapped = lost ? QString() : targets.lift(at);
    targets.lost();
    // (as it was painted: `can` too)
    const auto found = std::find_if(shown.begin(), shown.end(), [&](const Key& k) { return k.name() == tapped; });
    if (found != shown.end()) use(Key(*found), field);
    return true;
}

bool UiNamePage::key(int qtKey, const QString& text, const Field& field)
{
    if (qtKey == Qt::Key_Backspace || qtKey == Qt::Key_Delete) erase(field);
    else if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) { if (field.done) field.done(); }
    else if (!text.isEmpty() && text[0].isPrint())
        for (QChar c : text) type(c, field);
    else return false;
    cursor.hide();
    return true;
}

bool UiNamePage::buttons(const AppButtons& b, const Field& field)
{
    using namespace DsButton;
    const melonDS::u32 go = cursor.heard(b), ways = go & (Up | Down | Left | Right);
    if (!(go & (ways | A | B | L | R | Y | Start))) return false;
    if (ways) { cursor.move(places(keys(field, field.text())), ways); return true; }
    const std::vector<Key> all = keys(field, field.text());
    if (b.pressed & A)
    {
        if (const Key* k = picked(all)) use(*k, field);
        else cursor.move(places(all), 0);
        return true;
    }
    const auto what = go & B ? Key::Erase : b.pressed & L ? Key::Shift : b.pressed & R ? Key::Page : b.pressed & Y ? Key::Space : Key::Ok;
    if (what == Key::Erase && field.text().isEmpty()) return false;
    for (const Key& k : all)
        if (k.what == what) { use(k, field); break; }   // (no Shift among the signs)
    return true;
}

// ---- its picture ----------------------------------------------------------------------------------

void UiNamePage::paint(UiPage& page, const QRectF& window, const View& v, const Field& field, const UiPrompts& tips)
{
    // the ground, over the whole window: the page may be only a phone's clear area
    const QPointF origin = page.toWindow(QRect(0, 0, 1, 1)).topLeft();
    const QRect all = page.all(), ground = QRectF((window.topLeft() - origin) / page.unit(), window.size() / page.unit()).toAlignedRect() | all;
    const std::vector<Key> now = v.keys ? keys(field, v.text) : std::vector<Key>();
    const bool rosa = field.rosa.value_or(false);
    PictureKey key("name.page");
    key << v.keys << capitals << v.question << v.who.cacheKey() << v.foot.x() << v.foot.y() << tips.key();
    for (const Key& k : now) key << k.label << k.can;
    page.piece(ground, key, [&](UiPainter& ui) {
        DrawGrid(ui, ground);
        DrawBanner(ui, ground.x(), all.x());
        if (!v.who.isNull()) ui.picture(QPoint(all.x() + v.foot.x() - v.who.width() * Dot / 2, v.foot.y() - v.who.height() * Dot), Dot, v.who);
        // (the question ends where the prompts begin)
        const int right = all.x() + all.width() - (PixelCanvas::Wide - RightEdge), beside = tips.width(ui);
        ui.text(QRect(all.x() + Ask.x(), Ask.y(), right - (beside ? beside + 24 : 0) - all.x() - Ask.x(), Ask.height()), v.question, KeyColours::Letter);
        if (v.keys) DrawBracket(ui);
        for (const Key& k : now)
        {
            UiKeys::Draw(ui, k.at, k.label, k.what == Key::Sign ? UiKeys::Kind::Sign : UiKeys::Kind::Word, {k.can, false, k.what == Key::Shift && capitals}, rosa);
            if (k.what == Key::Ok) UiKeys::Enter(ui, QPoint(k.at.right() + 1 - 80, k.at.y() + 56));
        }
    });
    if (!tips.empty()) page.piece(Tips, PictureKey("name.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, Tips, UiPainter::Right); }, AtRight);

    // the text, a place a letter
    const int most = std::max(field.most, int(v.text.size()));
    const QRect letters(Slots, 128, most * SlotStep, LineTop + 5 * Dot - 128);
    page.piece(letters, PictureKey("name.text") << v.text << most, [&](UiPainter& ui) {
        for (int i = 0; i < most; i++)
        {
            const int x = Slots + i * SlotStep;
            DrawLine(ui, x, i == v.text.size());
            if (i < v.text.size()) ui.text(QRect(x, letters.y(), SlotWide, 64), UiLine{{v.text.mid(i, 1), KeyColours::Letter, true}}, UiType::Large, UiPainter::Centre);
        }
    }, AtLeft);
    const QString count = QString("%1 / %2").arg(v.text.size()).arg(most);
    page.piece(Count, PictureKey("name.count") << count, [&](UiPainter& ui) { ui.text(Count, count, KeyColours::Count, UiType::Body, UiPainter::Right); }, AtRight);

    // (felt to halfway to the next one)
    for (const Key& k : now) page.touch(k.name(), k.at.adjusted(-KeyGap / 2, -KeyGap / 2, KeyGap / 2, KeyGap / 2));
    const Key* const chosen = picked(now);
    for (const Key& k : now)
        if (k.name() == targets.pressed() || &k == chosen)
            page.piece(k.at, PictureKey("name.lit") << k.label << k.can << capitals, [&](UiPainter& ui) {
                UiKeys::Draw(ui, k.at, k.label, k.what == Key::Sign ? UiKeys::Kind::Sign : UiKeys::Kind::Word, {k.can, true, false}, rosa);
                if (k.what == Key::Ok) UiKeys::Enter(ui, QPoint(k.at.right() + 1 - 80, k.at.y() + 56));
            });
    shown = now;
}

QJsonObject UiNamePage::state() const
{
    QJsonArray at;
    for (const Key& k : shown)
    {
        const QRectF r = targets.rect(k.name());
        at.append(QJsonObject{{"key", k.label}, {"r", QJsonArray{r.x(), r.y(), r.width(), r.height()}}, {"can", k.can}});
    }
    const Key* const chosen = picked(shown);
    return QJsonObject{{"keys", at}, {"capitals", capitals}, {"signs", signs}, {"pressed", targets.pressed()}, {"picked", chosen ? chosen->label : QString()}};
}
