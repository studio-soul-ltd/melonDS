#include "MenuPalPadLook.h"

#include <algorithm>

#include "MenuGadgetsLook.h"

// What only this page has. The game's own, taken from its Pal Pad
namespace PalPadColours
{
constexpr QRgb Case = 0xFF202020, Line = 0xFFC36130, Between = 0xFF383838, Card = 0xFF595959, Row[2] = {0xFF494949, 0xFF515151},
               LightOff = 0xFFA2A2A2, LightOn = 0xFF61EB51;
constexpr UiInk Words = {0xFFFBFBFB, 0xFF717171}, Heads = {0xFFA2A2A2, 0xFF383838}, Off = {0xFFA2A2A2, 0xFF515151}, Warn = {0xFFF87878, 0xFF383838};

// The game's question mark, faint on an empty place
RomArt::Tones Unknown() { return {{"rim", 0xFF666361}, {"soft", 0xFF585858}, {"ink", 0xFF4F4F4F}, {"dark", 0xFF4A4A4A}, {"deep", 0xFF464646}}; }
// A page's key: the page that is seen, one there is (the part's own), one there isn't
RomArt::Tones KeyOn() { return {{"face", 0xFF595959}, {"ink", 0xFFF3F3F3}, {"soft", 0xFFCBCBD3}, {"dark", 0xFF717171}}; }
RomArt::Tones KeyNone() { return {{"face", 0xFF242424}, {"ink", 0xFF515151}, {"soft", 0xFF454545}, {"dark", 0xFF1C1C1C}}; }
// A plate as it is, picked, or an empty place's
RomArt::Tones Plate(UiState s, bool empty)
{
    if (IsPicked(s) && !IsLocked(s))
        return {{"edge", 0xFFCB7120}, {"line", 0xFFFBCB51}, {"corner", 0xFFF3AA20}, {"shade", 0xFFC3C3C3}, {"step1", 0xFFD3D3D3}, {"step2", 0xFFE3E3E3}, {"step3", 0xFFF3F3F3}, {"face", 0xFFFBFBFB}};
    if (empty || IsLocked(s))
        return {{"edge", IsPicked(s) ? 0xFFCB7120 : 0xFF382820}, {"line", IsPicked(s) ? 0xFFFBCB51 : 0xFF716151}, {"corner", 0xFF514941}, {"shade", 0xFF616161}, {"step1", 0xFF696969}, {"step2", 0xFF696969}, {"step3", 0xFF696969}, {"face", 0xFF717171}};
    return {};
}
}

namespace PalPadLook
{
using namespace GadgetsLook;
namespace
{
// ---- where things are: the approved picture's numbers, in the game's pixels ----------------------
constexpr int RowHigh = 27, RowTop = 36;
constexpr QRect List = At(18, RowTop, 274, Seen * 30 - 3), Card = At(298, RowTop, 140, 118), Coop = At(298, 157, 140, RowHigh), Game = At(298, 187, 140, RowHigh), Says = At(299, 10, 141, 25);
// ... of a page of fewer rows, at its foot
constexpr QRect CoopLow = At(4, 226, 132, 24), GameLow = At(140, 226, 152, 24);
constexpr QRect Key(int n) { return At(8 + 24 * n, 228, 22, 21); }
constexpr int LastTo = P(214), SessionsTo = P(258), BattlesTo = P(293);   // where the headings end

QRect rowAt(const QRect& list, const View& v, int i) { return QRect(list.x(), list.y() - v.first + i * Step, list.width(), RowHigh * Dot); }

void drawPlate(UiPainter& ui, const QRect& r, UiState state, bool empty = false) { ui.at(Dot).part(r, "pal.plate", PalPadColours::Plate(state, empty)); }

void drawRow(UiPainter& ui, const Partner& who, const QRect& r, bool picked, const QString& none)
{
    const int moved = r.width() - List.width();   // (beside the sign what stands at the right is further left)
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
    const int last = WriteTo(ui, at(LastTo + moved), 90 * Dot, who.last, who.here ? UiInks::Green : ink, UiType::Large, false);
    Write(ui, at(P(30)), LastTo + moved - last - 4 * Dot - P(30), who.name, ink, UiType::Large);
    WriteTo(ui, at(P(250) + moved), 34 * Dot, who.sessions, ink, UiType::Large, false);
    WriteTo(ui, at(P(284) + moved), 32 * Dot, who.battles, ink, UiType::Large, false);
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

int SeenOn(int high) { return Seen - (UiLower::Less(high) + Step - 1) / Step; }
QRect ListAt(int high) { return QRect(List.topLeft(), QSize(List.width(), SeenOn(high) * Step - 3 * Dot)); }

void Paint(UiPage& page, const View& v, const UiPrompts& tips)
{
    const int high = page.high();
    const QRect whole = ListAt(high), list = UiScroll::beside(page, whole, v.list), window = UiLower::Body(Window, high);
    const int moved = list.width() - whole.width();
    page.back(UiColours::Shade);
    page.touch("palpad.page", window);
    page.piece(window, PictureKey("palpad.page") << moved << v.name << v.id << v.count << v.sessions << v.battles << v.now << v.with, [&](UiPainter& ui) {
        Frame(ui, high, PalPadColours::Case);
        ui.at(Dot).part(UiLower::Body(Page, high), "pal.frame");
        ui.text(QRect(P(8), P(5), 90 * Dot, UiText::High(UiType::Large)), "PAL PAD", PalPadColours::Words, UiType::Large);
        for (const auto& [to, words] : {std::pair(LastTo, "Last played"), std::pair(SessionsTo, "Sessions"), std::pair(BattlesTo, "Battles")})
            WriteTo(ui, QPoint(to + moved, P(13)), 40 * Dot, words, PalPadColours::Heads, UiType::Note, false);
        drawCard(ui, v);
    });
    PictureKey rows("palpad.rows");
    rows << v.first << v.picked << v.none << moved;
    for (const Partner& w : v.partners) rows << w.name << w.last << w.sessions << w.battles << w.here;
    page.piece(list, rows, [&](UiPainter& ui) {
        for (int i = 0; i < int(v.partners.size()); i++)
            // (a row only as a whole; the list comes to rest on one)
            if (const QRect r = rowAt(list, v, i); list.contains(r)) drawRow(ui, v.partners[i], r, i == v.picked, i == 0 ? v.none : QString());
    });
    const bool low = UiLower::Less(high) > 0;
    const QRect coop = low ? UiLower::Foot(CoopLow, high) : Coop, game = low ? UiLower::Foot(GameLow, high) : Game;
    page.piece(coop | game, PictureKey("palpad.buttons") << v.coop << v.game, [&](UiPainter& ui) {
        const auto draw = [&](const QRect& r, const char* words, UiState state) { if (low) ui.at(Dot).pill(r, words, state); else drawButton(ui, r, words, state); };
        draw(coop, "OPEN CO-OP", v.coop);
        draw(game, "GAME’S PAL PAD", v.game);
    });
    page.touch("palpad.coop", coop);
    page.touch("palpad.game", game);
    if (!v.says.isEmpty())
        page.piece(Says, PictureKey("palpad.says") << v.says << v.warns, [&](UiPainter& ui) { ui.paragraph(Says, v.says, v.warns ? PalPadColours::Warn : PalPadColours::Heads, UiType::Note); });
    if (!page.onPhone())
    {
        page.piece(Key(0) | Key(MostPages - 1), PictureKey("palpad.keys") << v.page << v.pages, [&](UiPainter& ui) {
            static constexpr const char* Keys[MostPages] = {"pal.key.1", "pal.key.2", "pal.key.3", "pal.key.4"};
            for (int i = 0; i < MostPages; i++)
                ui.part(Key(i).topLeft(), Dot, Keys[i], i == v.page ? PalPadColours::KeyOn() : i < v.pages ? RomArt::Tones() : PalPadColours::KeyNone());
        });
        if (v.pages > 1)
            for (int i = 0; i < std::min(v.pages, MostPages); i++) page.touch(QString("palpad.key.%1").arg(i + 1), Key(i));
    }
    page.touch("palpad.close", UiLower::Foot(Close, high));
    page.touch("palpad.back", UiLower::Foot(Back, high));
    Prompts(page, "palpad.tips", low ? P(296) : P(106), P(400), tips);
}
}
