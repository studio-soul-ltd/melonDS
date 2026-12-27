#include "KeyBindingsPageLook.h"
#include "UiWindows.h"

#include <algorithm>

// What only this page has: the keys' caps, and what a question is about
namespace KeysColours
{
constexpr QRgb Ground = 0xFF101414, Dim = 0x73000000, Amber = 0xFFFBD338, SameName = 0xFF5A4A28, SameValue = 0xFF33290F;
struct Cap { QRgb face, line, foot; UiInk ink; };
constexpr Cap Key = {0xFFE8E8F0, 0xFF8A8A9A, 0xFFB8B8C8, {0xFF303038, 0xFFB0B0BC}}, Waits = {0xFFFBFBFB, Amber, 0xFFFBFBFB, {0xFFA86808, 0xFFF0E0B0}},
              None = {0xFF181C20, 0xFF5A6060, 0xFF181C20, {0xFF8A9494, 0xFF1C2020}};
constexpr UiInk Words = {0xFFFBFBFB, 0xFF717171}, Button = {0xFFFBFBFB, 0xFF6A7272}, Same = {0xFFFBE89A, 0xFF5A4210}, Found = {0xFFFBFBFB, 0xFF6A6A6A}, NotFound = {0xFFB8B8B8, 0xFF505050};
struct Light { QRgb edge, face; };
constexpr Light On = {0xFFA2FB9A, 0xFF30B230}, Off = {0xFFD3D3D3, 0xFF8A8A8A};
}

namespace KeysLook
{
using namespace UiWhole;
namespace
{
// ---- where things are: the approved picture's numbers --------------------------------------------
constexpr QRect Title = At(0, 0, 460, 24), Help = At(2, 193, 456, 31), TabAt[] = {At(266, 2, 94, 20), At(362, 2, 94, 20)};
constexpr QRect Light(612, 68, 28, 28), Name(656, 60, 440, 44), Tips(80, 968, 1580, UiPrompts::High);
constexpr QSize Cell(908, 62), Answer(108 * Dot, 24 * Dot);
constexpr int NameWide = 526, Step = 67;
// The pieces: the bar at the top, the two columns, the help, the bar at the foot
constexpr QRect Top(34, 34, 1852, 102), Columns[] = {QRect(34, 136, 926, 676), QRect(960, 136, 926, 676)}, Below(34, 812, 1852, 132), Bottom(34, 944, 1852, 102);

int columnOf(int slot) { return slot >= LeftRows; }

void drawFrame(UiPainter& ui)
{
    ui.window(Window, UiGround::Flat(KeysColours::Ground), UiColours::RowOf(UiState::Plain).line);
    ui.at(Dot).titleBar(Title);
    ui.at(Dot).promptBar(Foot);
}

// ---- a slot --------------------------------------------------------------------------------------

// A key's name on its cap: smaller when it is long
void drawCap(UiPainter& ui, const QRect& r, const KeysColours::Cap& cap, const QString& words, bool amber)
{
    ui.panel(r, UiGround::Flat(cap.face), amber ? KeysColours::Amber : cap.line);
    ui.fill(QRect(r.x() + 8, r.y() + r.height() - 8, r.width() - 16, 4), cap.foot);
    const QRect in = r.adjusted(12, 0, -12, -4);
    const UiType type = ui.width(words) <= in.width() ? UiType::Body : UiType::Note;
    ui.text(in, UiLine{{words, cap.ink, true}}, type, UiPainter::Centre);
}

void drawSlot(UiPainter& ui, int slot, const Slot& s)
{
    const QRect r = SlotAt(slot), cap(r.x() + 536, r.y() + 6, 356, 50);
    const bool picked = s.state == Slot::Picked || s.state == Slot::Waits, same = s.state == Slot::Same;
    const UiState state = picked ? UiState::Picked : UiState::Plain;
    if (same)
    {
        ui.panel(r, UiGround::Flat(KeysColours::SameValue), KeysColours::Amber);
        ui.fill(QRect(r.x() + 4, r.y() + 8, NameWide - 4, r.height() - 16), KeysColours::SameName);
        ui.fill(QRect(r.x() + 8, r.y() + 4, NameWide - 8, r.height() - 8), KeysColours::SameName);
    }
    else ui.row(r, state, NameWide, UiPainter::RowKind::Thin);
    const UiInk ink = same ? KeysColours::Same : UiInks::Row(state);
    ui.text(QRect(r.x() + 24, r.y(), NameWide - 28, r.height()), s.name, ink);
    if (slot == LeftRows - 1)
    {
        UiSigns::Onward(ui, QPoint(r.x() + 544, r.y() + 16));
        ui.text(QRect(r.x() + 592, r.y(), 300, r.height()), s.value, ink);
        return;
    }
    if (s.state == Slot::Waits) return drawCap(ui, cap, KeysColours::Waits, s.value, false);
    if (s.value.isEmpty()) return drawCap(ui, cap, KeysColours::None, "NONE", false);
    if (s.pictures.empty()) return drawCap(ui, cap, KeysColours::Key, s.value, same || s.shared);
    // the button's own picture and its name; a direction has the D-pad's and the stick's
    const int middle = r.y() + r.height() / 2;
    int x = r.x() + 552, name = r.x() + 628;
    if (s.pictures.size() == 1) ui.icon(QPoint(r.x() + 580, middle), Dot, s.pictures[0]);
    else
    {
        for (const QImage& one : s.pictures)
        {
            ui.icon(QPoint(x + one.width() * Dot / 2, middle), Dot, one);
            x += one.width() * Dot + 6;
        }
        name = std::max(x + 8, r.x() + 676);
    }
    ui.text(QRect(name, r.y(), r.right() - 8 - name, r.height()), UiLine{{s.value, same || s.shared ? KeysColours::Same : picked ? UiInks::Row(state) : KeysColours::Button, true}});
}

PictureKey columnKey(const View& v, int column)
{
    PictureKey key("keys.column");
    key << column << (v.answer >= 0);
    for (int i = 0; i < int(v.places.size()); i++)
        if (const Slot& s = v.places[i]; columnOf(i) == column)
        {
            key << s.state << s.name << s.value << s.shared;
            for (const QImage& one : s.pictures) key << one.cacheKey();
        }
    return key;
}

// ---- a question ----------------------------------------------------------------------------------

// Where YES stands, NO under it: where they cover nothing of what is asked about
QRect yesAt(const View& v)
{
    QRect at;
    for (const int y : {608, 340, 138})
        for (const int x : {1440, 516})
        {
            at = QRect(QPoint(x, y), Answer);
            const QRect both = at.adjusted(0, 0, 0, Answer.height());
            bool free = true;
            for (int i = 0; i < int(v.places.size()); i++) free = free && (v.places[i].state == Slot::Plain || !SlotAt(i).intersects(both));
            if (free) return at;
        }
    return at;
}

// ---- the help -----------------------------------------------------------------------------------

// As large as it fits: a line in the middle, two as the approved picture has them
void drawHelp(UiPainter& ui, const RomArt& art, const QString& help)
{
    ui.at(Dot).well(Help);
    const int wide = Help.width() - 13 * Dot;
    for (const auto& [type, step] : {std::pair(UiType::Large, 52), std::pair(UiType::Body, 52), std::pair(UiType::Note, 34)})
    {
        const QStringList lines = UiText::Wrap(art, help, wide, type);
        if (lines.size() > 2 && type.scale != UiType::Note.scale) continue;
        int y = Help.y() + (Help.height() - UiText::High(type) - (int(lines.size()) - 1) * step) / 2 - (type.scale == Dot && lines.size() > 1 ? 2 : 0);
        for (const QString& line : lines)
        {
            ui.text(QRect(P(9), y, wide, UiText::High(type)), UiLine{{line, KeysColours::Words, true}}, type);
            y += step;
        }
        return;
    }
}
}

QRect SlotAt(int slot)
{
    const int row = slot == LeftRows - 1 ? LeftRows : slot - columnOf(slot) * LeftRows;   // (Reset stands apart, on the last row)
    return QRect(QPoint(44 + 924 * columnOf(slot), 138 + Step * row), Cell);
}

void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips)
{
    page.back(UiColours::Shade);
    page.piece(Top, PictureKey("keys.top") << v.tab << v.found << v.there, [&](UiPainter& ui) {
        drawFrame(ui);
        ui.text(QRect(P(14), P(4), Light.x() - P(14), UiText::High(UiType::Large)), "KEYS AND BUTTONS", UiInks::Tab(false), UiType::Large);
        for (int i = 0; i < 2; i++) ui.at(Dot).tab(TabAt[i], i ? "CONTROLLER" : "KEYBOARD", i == v.tab);
        if (v.tab == 0) return;
        const KeysColours::Light& light = v.there ? KeysColours::On : KeysColours::Off;
        ui.fill(Light, light.edge);
        ui.fill(Light.adjusted(4, 4, -4, -4), light.face);
        ui.text(Name, UiLine{{v.found, v.there ? KeysColours::Found : KeysColours::NotFound, true}});
    });
    for (int column = 0; column < 2; column++)
        page.piece(Columns[column], columnKey(v, column), [&](UiPainter& ui) {
            drawFrame(ui);
            const auto draw = [&](bool lit) {
                for (int i = 0; i < int(v.places.size()); i++)
                    if (columnOf(i) == column && (!lit || v.places[i].state != Slot::Plain)) drawSlot(ui, i, v.places[i]);
            };
            draw(false);
            if (v.answer < 0) return;
            ui.fill(QRect(P(0), 136, 460 * Dot, 676), KeysColours::Dim);
            draw(true);
        });
    page.piece(Below, PictureKey("keys.help") << v.help, [&](UiPainter& ui) {
        drawFrame(ui);
        drawHelp(ui, art, v.help);
    });
    page.piece(Bottom, PictureKey("keys.foot") << v.foot << tips.key(), [&](UiPainter& ui) {
        drawFrame(ui);
        if (v.foot.isEmpty()) tips.draw(ui, Tips);
        else ui.text(Tips, v.foot, UiInks::White, UiType::Note);
        ui.part(Close.topLeft() + QPoint(10, 10), Dot, "sign.close");
        ui.part(Back.topLeft() + QPoint(10, 10), Dot, "sign.back");
    });
    page.touch("keys.cross", Close);
    page.touch("keys.arrow", Back);
    if (v.answer >= 0)
    {
        const QRect yes = yesAt(v);
        for (int i = 0; i < 2; i++)
        {
            const QRect at = yes.translated(0, i * Answer.height());
            page.piece(at, PictureKey("keys.answer") << i << (i == v.answer), [&](UiPainter& ui) { ui.at(Dot).pill(at, i ? "NO" : "YES", i == v.answer ? UiState::Picked : UiState::Plain, UiPainter::Left); });
            page.touch(i ? "keys.no" : "keys.yes", at);
        }
        return;
    }
    if (!v.foot.isEmpty()) return;   // (a click anywhere ends the wait)
    for (int i = 0; i < 2; i++) page.touch(QString("keys.tab.%1").arg(i), TabAt[i]);
    for (int i = 0; i < int(v.places.size()); i++) page.touch(QString("keys.slot.%1").arg(i), SlotAt(i));
}
}
