#include "MenuPalPadLook.h"

#include <algorithm>

#include "MenuGadgetsLook.h"

// What only this page has. The game's own, taken from its Pal Pad
namespace PalPadColours
{
constexpr QRgb Case = 0xFF202020, Line = 0xFFC36130, Between = 0xFF383838, Card = 0xFF595959, Row[2] = {0xFF494949, 0xFF515151},
               LightOff = 0xFFA2A2A2, LightOn = 0xFF61EB51;
constexpr UiInk Words = {0xFFFBFBFB, 0xFF717171}, Heads = {0xFFA2A2A2, 0xFF383838}, Off = {0xFFA2A2A2, 0xFF515151}, Warn = {0xFFF87878, 0xFF383838};

// A plate as it is, picked, or an empty place's
RomArt::Tones Plate(UiState s, bool empty)
{
    if (IsPicked(s) && !IsLocked(s))
        return {{"edge", 0xFFCB7120}, {"line", 0xFFFBCB51}, {"corner", 0xFFF3AA20}, {"shade", 0xFFC3C3C3}, {"step1", 0xFFD3D3D3}, {"step2", 0xFFE3E3E3}, {"step3", 0xFFF3F3F3}, {"face", 0xFFFBFBFB}};
    if (empty || IsLocked(s))
        return {{"edge", IsPicked(s) ? 0xFFCB7120 : 0xFF382820}, {"line", IsPicked(s) ? 0xFFFBCB51 : 0xFF716151}, {"corner", 0xFF514941}, {"shade", 0xFF616161}, {"step1", 0xFF696969}, {"step2", 0xFF696969}, {"step3", 0xFF696969}, {"face", 0xFF717171}};
    return {};
}
// The game's question mark, faint on an empty place
RomArt::Tones Unknown() { return {{"rim", 0xFF666361}, {"soft", 0xFF585858}, {"ink", 0xFF4F4F4F}, {"dark", 0xFF4A4A4A}, {"deep", 0xFF464646}}; }
// A page's key: the page that is seen, one there is (the part's own), one there isn't
RomArt::Tones KeyOn() { return {{"face", 0xFF595959}, {"ink", 0xFFF3F3F3}, {"soft", 0xFFCBCBD3}, {"dark", 0xFF717171}}; }
RomArt::Tones KeyNone() { return {{"face", 0xFF242424}, {"ink", 0xFF515151}, {"soft", 0xFF454545}, {"dark", 0xFF1C1C1C}}; }
}

namespace PalPadLook
{
using namespace GadgetsLook;
namespace
{
// ---- where things are: the approved picture's numbers, in the game's pixels ----------------------
constexpr int RowHigh = 27, RowTop = 36;
constexpr QRect List = At(18, RowTop, 274, Seen * 30 - 3), Card = At(298, RowTop, 140, 118), Coop = At(298, 157, 140, RowHigh), Game = At(298, 187, 140, RowHigh),
                Buttons = At(298, 157, 140, 57), Says = At(299, 10, 141, 25);
constexpr QRect Key(int n) { return At(8 + 24 * n, 228, 22, 21); }
constexpr int LastTo = P(214), SessionsTo = P(258), BattlesTo = P(293);   // where the headings end

QRect rowAt(const View& v, int i) { return QRect(List.x(), List.y() - v.first + i * Step, List.width(), RowHigh * Dot); }
bool inSight(const View& v, int i) { return List.contains(rowAt(v, i)); }   // (a row only as a whole; the list comes to rest on one)

void drawPlate(UiPainter& ui, const QRect& r, UiState state, bool empty = false) { ui.at(Dot).part(r, "pal.plate", PalPadColours::Plate(state, empty)); }

void drawRow(UiPainter& ui, const Partner& who, const QRect& r, bool picked, const QString& none)
{
    const bool empty = who.name.isEmpty();
    drawPlate(ui, r, picked ? UiState::Picked : UiState::Plain, empty);
    const auto at = [&](int x) { return QPoint(x, r.y() + 6 * Dot); };
    if (empty)
    {
        ui.part(r.topLeft() + QPoint(5 * Dot, 3 * Dot), Dot, "pal.unknown", PalPadColours::Unknown());
        if (!none.isEmpty()) ui.text(QRect(P(40), r.y(), r.right() - P(43), r.height()), none, UiInks::White);
        return;
    }
    const UiInk ink = UiInks::Soft;
    const int last = WriteTo(ui, at(LastTo), 90 * Dot, who.last, who.here ? UiInks::Green : ink, UiType::Large, false);
    Write(ui, at(P(30)), LastTo - last - 4 * Dot - P(30), who.name, ink, UiType::Large);
    WriteTo(ui, at(P(250)), 34 * Dot, who.sessions, ink, UiType::Large, false);
    WriteTo(ui, at(P(284)), 32 * Dot, who.battles, ink, UiType::Large, false);
}

void drawCard(UiPainter& ui, const View& v)
{
    using namespace PalPadColours;
    ui.fill(Card, Case);
    const auto in = [&](int by) { return Card.adjusted(by * Dot, by * Dot, -by * Dot, -by * Dot); };
    ui.fill(in(1), Line);
    ui.fill(in(2), Case);
    ui.fill(in(3), Between);
    for (int i = 0; i < 6; i++)   // its cut corners
        ui.fill(QRect(Card.x() + (11 - i) * Dot, Card.y() + (6 + i) * Dot, (118 + 2 * i) * Dot, (106 - 2 * i) * Dot), PalPadColours::Card);
    const int id = WriteTo(ui, QPoint(P(426), P(47)), 70 * Dot, "ID No. " + v.id, Words, UiType::Body, false);
    Write(ui, QPoint(P(308), P(45)), 118 * Dot - id - 4 * Dot, v.name, Words, UiType::Large);
    const std::pair<const char*, const QString*> rows[] = {{"Partners", &v.count}, {"Co-op sessions", &v.sessions}, {"Battles together", &v.battles}};
    for (int i = 0; i < 3; i++)
    {
        ui.fill(At(306, 64 + 19 * i, 124, 17), Row[i % 2]);
        Write(ui, QPoint(P(310), P(67 + 19 * i)), 90 * Dot, rows[i].first, Words, UiType::Body, false);
        WriteTo(ui, QPoint(P(426), P(67 + 19 * i)), 30 * Dot, *rows[i].second, Words, UiType::Body, false);
    }
    const int label = Write(ui, QPoint(P(310), P(126)), 90 * Dot, "Co-op now", Words, UiType::Body, false);
    if (!v.with.isEmpty()) WriteTo(ui, QPoint(P(412), P(126)), 102 * Dot - label - 4 * Dot, v.with, Words, UiType::Body);
    ui.fill(At(416, 127, 10, 10), Case);
    ui.fill(At(418, 129, 6, 6), v.now ? LightOn : LightOff);
}

void drawButton(UiPainter& ui, const QRect& r, const QString& words, UiState state)
{
    drawPlate(ui, r, state);
    ui.text(QRect(r.x(), r.y() + 6 * Dot, r.width(), UiText::High(UiType::Large)), words, IsLocked(state) ? PalPadColours::Off : UiInks::Soft, UiType::Large, UiPainter::Centre);
}
}

QRect ListAt() { return List; }

void Paint(UiPage& page, const View& v, const UiPrompts& tips)
{
    page.back(UiColours::Shade);
    page.touch("palpad.page", Window);
    page.piece(Window, PictureKey("palpad.page") << v.name << v.id << v.count << v.sessions << v.battles << v.now << v.with, [&](UiPainter& ui) {
        Frame(ui, PalPadColours::Case);
        ui.at(Dot).part(Page, "pal.frame");
        ui.text(QRect(P(8), P(5), 90 * Dot, UiText::High(UiType::Large)), "PAL PAD", PalPadColours::Words, UiType::Large);
        for (const auto& [to, words] : {std::pair(LastTo, "Last played"), std::pair(SessionsTo, "Sessions"), std::pair(BattlesTo, "Battles")})
            WriteTo(ui, QPoint(to, P(13)), 40 * Dot, words, PalPadColours::Heads, UiType::Note, false);
        drawCard(ui, v);
    });
    PictureKey rows("palpad.rows");
    rows << v.first << v.picked << v.none;
    for (const Partner& w : v.partners) rows << w.name << w.last << w.sessions << w.battles << w.here;
    page.piece(List, rows, [&](UiPainter& ui) {
        for (int i = 0; i < int(v.partners.size()); i++)
            if (inSight(v, i)) drawRow(ui, v.partners[i], rowAt(v, i), i == v.picked, i == 0 ? v.none : QString());
    });
    page.piece(Buttons, PictureKey("palpad.buttons") << v.coop << v.game, [&](UiPainter& ui) {
        drawButton(ui, Coop, "OPEN CO-OP", v.coop);
        drawButton(ui, Game, "GAME’S PAL PAD", v.game);
    });
    page.touch("palpad.coop", Coop);
    page.touch("palpad.game", Game);
    if (!v.says.isEmpty())
        page.piece(Says, PictureKey("palpad.says") << v.says << v.warns, [&](UiPainter& ui) { ui.paragraph(Says, v.says, v.warns ? PalPadColours::Warn : PalPadColours::Heads, UiType::Note); });
    page.piece(Key(0) | Key(MostPages - 1), PictureKey("palpad.keys") << v.page << v.pages, [&](UiPainter& ui) {
        static constexpr const char* Keys[MostPages] = {"pal.key.1", "pal.key.2", "pal.key.3", "pal.key.4"};
        for (int i = 0; i < MostPages; i++)
            ui.part(Key(i).topLeft(), Dot, Keys[i], i == v.page ? PalPadColours::KeyOn() : i < v.pages ? RomArt::Tones() : PalPadColours::KeyNone());
    });
    if (v.pages > 1)
        for (int i = 0; i < std::min(v.pages, MostPages); i++) page.touch(QString("palpad.key.%1").arg(i + 1), Key(i));
    page.touch("palpad.close", Close);
    page.touch("palpad.back", Back);
    Prompts(page, "palpad.tips", P(106), P(400), tips);
}
}
