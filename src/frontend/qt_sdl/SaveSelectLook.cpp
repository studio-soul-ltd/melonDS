#include "SaveSelectLook.h"

#include <algorithm>
#include <cmath>

#include "UiScroll.h"
#include "UiShape.h"

// What only this page has: the card with the save's facts, a place with no save, the shape of a badge that
// isn't won, the volume's steps that are off
namespace SaveColours
{
constexpr QRgb Band = 0xFF37326A, BandLine = 0xFF2A2552, FactRow = 0xFF322D60, BadgeEdge = 0xFF5A5490, BadgeFace = 0xFF1A1738, StepOff = 0xFF303030, BehindKeys = 0x73000000;
constexpr QRgb Empty[4] = {0xFF000000, 0xFF6A6688, 0xFF4A4668, 0xFF181830};
}

namespace
{
// ---- where things are: the approved picture's numbers --------------------------------------------
constexpr QRect Slots(78, BeforeGame::Content, 652, 746);
constexpr QRect Tips(620, 66, 624, UiPrompts::High), Picture(754, 154, 376, 382), PictureIn(766, 170, 352, 358), Facts(1146, 154, 704, 382);
constexpr QRect PartyHeading(754, 544, 1096, 24);
// ... while a name is written: its line in the heading's place, the party lower down in lower cards (a computer's page alone)
constexpr QRect NameAt(754, 572, 1096, 68), LowHeading = PartyHeading.translated(0, 112);
QRect LowCard(int i) { return QRect(754 + 370 * (i % 3), 692 + 108 * (i / 3), 356, 96); }
constexpr QRect Speaker(1276, 64, 32, 14), Bar(1324, 58, 254, 26), Level(1592, 56, 128, 30), HideAt(1730, 44, 120, 52);
constexpr QRect MuteAt(1232, 48, 88, 46);             // (wider than the speaker: a finger's width, and clear of the bar)
constexpr int Body = 45, Note = 30, Steps = 16;

constexpr int SlotHigh = 116;

QRect NothingAt(int high) { return QRect(754, BeforeGame::Foot(high) - 244, 1096, 240); }

// The party in two rows of three; where there is no room for that, one of six
struct PartyPlaces
{
    explicit PartyPlaces(int high) : room(754, 576, 1096, BeforeGame::Foot(high) - 576), small(room.height() < 322) {}
    const QRect room;
    const bool small;
    QRect at(int i) const
    {
        if (small) return QRect(room.x() + 184 * i, room.y(), 176, std::min(room.height(), 116));
        return QRect(room.x() + 370 * (i % 3), room.y() + 170 * (i / 3), 356, 152);
    }
};

void DrawNumber(UiPainter& ui, const QRect& r, int number, UiState state)
{
    ui.octagon(r, 8, state);
    if (IsLocked(state))
    {
        UiShape s = UiShape::Stepped(r, 2, 8);
        for (QRgb colour : SaveColours::Empty)
        {
            for (const QRect& part : s.region()) ui.fill(part, colour);
            s = s.smaller();
        }
    }
    ui.text(r, QString::number(number), IsLocked(state) ? UiInks::VioletDim : UiInks::White, UiType::Body, UiPainter::Centre);
}

// A name somebody gave: smaller where it is too long for its place
void Name(UiPainter& ui, const QRect& r, const QString& name)
{
    ui.text(r, UiLine{{name, UiInks::White, true}}, ui.width(name) > r.width() ? UiType::Note : UiType::Body);
}

// Where the i-th save's row is while the list is at its top
QRect SlotAt(const SaveLook::List& list, int i) { return QRect(list.view.x(), list.view.y() + SaveLook::List::Step * i, list.wide, SlotHigh); }

void DrawSlot(UiPainter& ui, const SaveView& v, int i, const QRect& r)
{
    const SaveView::Save& slot = v.saves[i];
    const int in = r.width() < Slots.width() ? 16 : 24, words = in + 84;   // (narrower beside the sign: less air)
    const bool picked = i == v.picked;
    const UiState state = picked ? UiState::Picked : slot.saved ? UiState::Plain : UiState::Locked;
    ui.card(r, 42, state);
    DrawNumber(ui, QRect(r.x() + in, r.y() + 24, 64, 64), i + 1, state);
    const QRect name(r.x() + words, r.y() + 16, r.width() - in - words - 12, Body), second(name.x(), r.y() + 74, name.width() + 4, Note);
    if (!slot.saved)
    {
        const UiInk ink = picked ? UiInks::White : UiInks::VioletDim;
        ui.text(name, "Empty", ink);
        ui.text(second, slot.file ? "New game (no game saved yet)" : "New game", ink, UiType::Note);
        return;
    }
    constexpr int Icon = 64;
    const int icons = r.x() + r.width() - in - Icon * int(slot.party.size());
    Name(ui, QRect(name.topLeft(), QSize(std::min(name.width(), icons - 4 - name.x()), Body)), slot.name);
    const UiInk ink = picked ? UiInks::White : UiInks::Violet;
    const int time = ui.width(slot.time, UiType::Note);
    ui.text(second, slot.time, ink, UiType::Note, UiPainter::Right);
    ui.text(second.adjusted(0, 0, -time - 12, 0), slot.place, ink, UiType::Note);
    for (int k = 0; k < int(slot.party.size()); k++)
        if (!slot.party[k].icon.isNull()) ui.picture(QPoint(icons + Icon * k, r.y() + 2), 2, slot.party[k].icon);
}

void DrawPicture(UiPainter& ui, const SaveView& v)
{
    ui.card(Picture, 120, UiState::Plain);
    if (v.portrait.isNull()) return;
    constexpr int Dot = 4;
    const QSize seen = PictureIn.size() / Dot;
    if (v.whole)   // head to hips; each of the two stands a little to one side in their picture
    {
        const QRect from(v.rosa ? 2 : 9, 0, seen.width(), seen.height());
        ui.picture(PictureIn.topLeft(), Dot, v.portrait, from & v.portrait.rect());
        return;
    }
    const QSize size = v.portrait.size().boundedTo(seen);
    ui.picture(QPoint(PictureIn.x() + (seen.width() - size.width()) / 2 * Dot, PictureIn.bottom() + 1 - size.height() * Dot), Dot, v.portrait, QRect(QPoint(), size));
}

// The shape of a badge, for one that isn't won
QImage Shape(const QImage& badge)
{
    QImage out(badge.size(), QImage::Format_ARGB32);
    auto there = [&](int x, int y) { return badge.valid(x, y) && qAlpha(badge.pixel(x, y)); };
    for (int y = 0; y < badge.height(); y++)
        for (int x = 0; x < badge.width(); x++)
        {
            bool inside = true;
            for (int by = -1; by <= 1; by++)
                for (int bx = -1; bx <= 1; bx++) inside = inside && there(x + bx, y + by);
            out.setPixel(x, y, !there(x, y) ? 0 : inside ? SaveColours::BadgeFace : SaveColours::BadgeEdge);
        }
    return out;
}

void DrawFacts(UiPainter& ui, const SaveView& v)
{
    const SaveView::Save& slot = v.saves[v.picked];
    const QPoint at = Facts.topLeft();
    ui.tabCard(Facts, 200, 292, UiState::Plain, v.rosa ? UiPainter::Stripes::Rosa : UiPainter::Stripes::Nate);
    UiGround band = UiGround::Flat(SaveColours::Band);
    for (int row : {6, 7})
        for (bool across : {false, true}) band.lines.push_back({8, row, SaveColours::BandLine, across});
    ui.fill(QRect(at.x() + 8, at.y() + 86, Facts.width() - 16, 124), band);
    for (int k = 0; k < 4; k++) ui.fill(QRect(at.x() + 24, at.y() + 232 + 34 * k, Facts.width() - 48, 6), SaveColours::FactRow);

    const QRect number(at.x() + 28, at.y() + 38, 160, Body), place(at.x() + 352, at.y() + 48, 324, Note);   // (the longest place, Pokémon World Tournament, also in our own font)
    ui.text(number, QString("SAVE %1").arg(v.picked + 1), UiInks::Violet);
    const int wide = ui.text(place, slot.place, UiInks::White, UiType::Note, UiPainter::Right);
    const int name = at.x() + 200;
    Name(ui, QRect(name, number.y(), place.x() + place.width() - wide - 12 - name, Body), slot.name);
    for (int k = 0; k < 8; k++)
    {
        const QString part = QString("badge.%1").arg(k);
        const QPoint corner(at.x() + 24 + 84 * k, at.y() + 88);
        if (v.badges >> k & 1) ui.part(corner, 2, qPrintable(part));
        else ui.picture(corner, 2, Shape(ui.part(qPrintable(part))));
    }
    auto fact = [&](int x, int wide, int y, const char* label, const QString& value) {
        const QRect r(at.x() + x, at.y() + y, wide, Note);
        const int used = ui.text(r, label, UiInks::Violet, UiType::Note);
        ui.text(r.adjusted(used + 12, 0, 0, 0), value, UiInks::White, UiType::Note, UiPainter::Right);
    };
    fact(36, 284, 220, "Play time", slot.time);
    fact(384, 284, 220, "Money", v.money);
    fact(36, 632, 254, "Pokédex", v.dex);
    fact(36, 632, 288, "Last saved", v.last);
    fact(36, 632, 322, "Settings", v.settings);
}

void DrawParty(UiPainter& ui, const SaveView& v, const PartyPlaces& places)
{
    const std::vector<SaveView::Mon>& party = v.saves[v.picked].party;
    ui.heading(PartyHeading, "PARTY");
    for (int i = 0; i < 6; i++)
    {
        const QRect r = places.at(i);
        const bool there = i < int(party.size());
        ui.card(r, places.small ? 32 : 52, there ? UiState::Plain : UiState::Locked);
        if (!there) continue;
        if (places.small)
        {
            const int top = r.y() + (r.height() - 2 * Note) / 3;   // (the two lines, with as much air over, between and under)
            if (!party[i].icon.isNull()) ui.picture(QPoint(r.x(), r.y() + (r.height() - 64) / 2 - 4), 2, party[i].icon);
            const QRect name(r.x() + 60, top, r.width() - 64, Note);
            ui.text(name, UiLine{{party[i].name, UiInks::White, true}}, UiType::Note);
            ui.text(name.translated(0, r.y() + r.height() - top - Note - (top - r.y())), party[i].level, UiInks::White, UiType::Note);
            continue;
        }
        if (!party[i].icon.isNull()) ui.picture(r.topLeft() + QPoint(12, -12), 4, party[i].icon);
        Name(ui, QRect(r.x() + 144, r.y() + 26, 204, Body), party[i].name);
        ui.text(QRect(r.x() + 144, r.y() + 106, 180, Note), party[i].level, UiInks::White, UiType::Note);
    }
    const QRect none = places.small ? places.at(0) | places.at(5) : QRect(places.room.x(), 716, places.room.width(), Note);
    if (party.empty()) ui.text(none, "No Pokémon yet", UiInks::Violet, UiType::Note, UiPainter::Centre);
}

void DrawLowParty(UiPainter& ui, const std::vector<SaveView::Mon>& party)
{
    ui.heading(LowHeading, "PARTY");
    for (int i = 0; i < 6; i++)
    {
        const QRect r = LowCard(i);
        const bool there = i < int(party.size());
        ui.card(r, 8, there ? UiState::Plain : UiState::Locked);
        if (!there) continue;
        if (!party[i].icon.isNull()) ui.picture(r.topLeft() + QPoint(20, 8), 2, party[i].icon);
        ui.text(QRect(r.x() + 96, r.y() + 16, 248, Note), UiLine{{party[i].name, UiInks::White, true}}, UiType::Note);
        ui.text(QRect(r.x() + 96, r.y() + 50, 120, Note), party[i].level, UiInks::Violet, UiType::Note);
    }
}

// The line the name is written on
void DrawName(UiPainter& ui, const SaveView& v)
{
    const QRgb hers = UiColours::OctagonOf(UiState::Picked, v.rosa).layers[2];
    ui.heading(PartyHeading, v.word.isName ? "WRITE THE NAME TO DELETE THIS SAVE" : "WRITE THE WORD TO DELETE THIS SAVE");
    ui.panel(NameAt, UiGround::Flat(UiColours::Box), hers);
    const QRect words(NameAt.x() + 28, NameAt.y() + 12, 800, Body);
    const int wide = v.word.typed.isEmpty() ? 0 : ui.text(words, UiLine{{v.word.typed, UiInks::Ink, true}});
    ui.fill(QRect(words.x() + wide, words.y() + 2, 4, 40), hers);
    ui.text(QRect(NameAt.x() + 846, NameAt.y() + 20, 222, Note), QString("%1 / %2").arg(v.word.typed.size()).arg(v.word.word.size()), UiInks::Soft, UiType::Note, UiPainter::Right);
}

void DrawNothing(UiPainter& ui, const SaveView& v, const QRect& r)
{
    ui.card(r, 160, UiState::Locked);
    ui.text(QRect(r.x(), r.y() + 30, r.width(), 60), QString("Save %1 is empty").arg(v.picked + 1), UiInks::White, UiType::Large, UiPainter::Centre);
    ui.text(QRect(r.x(), r.y() + 122, r.width(), Note), "Start a new adventure here.", UiInks::Violet, UiType::Note, UiPainter::Centre);
    ui.text(QRect(r.x(), r.y() + 162, r.width(), Note), "Your other saves stay as they are.", UiInks::Violet, UiType::Note, UiPainter::Centre);
}

void DrawMessage(UiPainter& ui, const SaveView& v, int high)
{
    if (v.asks) return BeforeGame::SayLines(ui, high, {SaveLook::Asks(v.word, v.picked + 1, UiInks::Soft, false), {{"It’s kept as a backup file.", UiInks::Soft}}});
    if (v.notice.isEmpty()) return BeforeGame::Say(ui, high, {v.saves[v.picked].saved ? "Continue this adventure?" : "Start a new adventure?"});
    std::vector<UiLine> lines;   // (it names the file, which the player may have called anything)
    for (const QString& line : ui.lines(v.notice, BeforeGame::Note(high).width() - 60, UiType::Note))
        if (lines.size() < 2) lines.push_back({{line, UiInks::Soft, true}});
    BeforeGame::SayLines(ui, high, lines);
}

// The buttons there are now, each with its name
struct Button { const char* name; QRect at; const char* words; UiState state; };
std::vector<Button> Buttons(const SaveView& v, int high)
{
    const QRect all = BeforeGame::Start(high);
    auto part = [&](int from, int wide) { return QRect(all.x() + from, all.y(), wide, all.height()); };
    const SaveView::Save& slot = v.saves[v.picked];
    if (v.asks) return {{SaveNames::Keep, part(0, 540), "KEEP IT", v.onDelete ? UiState::Plain : UiState::Picked}, {SaveNames::DeleteYes, part(556, 540), "DELETE", !v.word.written() ? UiState::Locked : v.onDelete ? UiState::WarnPicked : UiState::Warn}};
    const char* play = slot.saved ? "PLAY" : "NEW GAME";
    if (!slot.file) return {{SaveNames::Play, all, play, UiState::Picked}};
    return {{SaveNames::Play, part(0, 784), play, UiState::Picked}, {SaveNames::Delete, part(800, 296), "DELETE", UiState::Warn}};
}

void AddParty(PictureKey& key, const std::vector<SaveView::Mon>& party)
{
    key << int(party.size());
    for (const SaveView::Mon& m : party) key << m.name << m.level << m.icon.cacheKey();
}

void AddSave(PictureKey& key, const SaveView::Save& slot)
{
    key << slot.saved << slot.file << slot.name << slot.place << slot.time;
    AddParty(key, slot.party);
}

// The rows of a list that scrolls, each a piece of its own that only moves
void PaintScrolled(QPainter& p, UiPage& page, const SaveView& v, const SaveLook::List& list)
{
    p.save();
    p.setClipRect(page.toWindow(list.view), Qt::IntersectClip);
    for (int i = std::max(0, int(v.at)); i < int(v.saves.size()) && i < v.at + list.rows; i++)
    {
        PictureKey key("saves.row");
        AddSave(key << i << (i == v.picked), v.saves[i]);
        const QRect r = SlotAt(list, i);
        page.piece(r, key, [&](UiPainter& ui) { DrawSlot(ui, v, i, r); }, UiPage::Middle, QPointF(0, -v.at * SaveLook::List::Step));
    }
    p.restore();
}
}

UiLine SaveLook::Asks(const DeleteWord& w, int n, UiInk ink, bool onKeys)
{
    if (w.written()) return {{QString(onKeys ? "Delete save %1? It’s kept as a backup file." : "Delete save %1?").arg(n), ink}};
    if (w.wrong() && !onKeys) return {{w.isName ? "That isn’t this save’s name." : "That isn’t the word.", ink}};
    return {{QString("To delete save %1, write “").arg(n), ink}, {w.word, ink, true}, {"”.", ink}};
}

void SaveLook::Dim(UiPage& page, qreal how) { page.back(qRgba(0, 0, 0, qRound(qAlpha(SaveColours::BehindKeys) * how))); }

SaveLook::List::List(const UiPage& page)
{
    const int all = Slots.height() / Step + 1, room = BeforeGame::Foot(page.high()) - Slots.y();
    rows = std::min(all, (room + Step - SlotHigh) / Step);
    view = QRect(Slots.topLeft(), QSize(Slots.width(), rows * Step - (Step - SlotHigh)));
    if (rows < all) view.adjust(-16, 0, 16, 0);   // (the sign's column, half of it out of the page's margins)
    wide = view.width() - (rows < all ? UiScroll::Wide : 0);
}

void SaveLook::Paint(QPainter& p, UiPage& page, const SaveView& v, const UiPrompts& tips)
{
    const int high = page.high(), all = int(v.saves.size());
    const List list(page);
    const bool whole = list.rows >= all;   // every save shows
    PictureKey key("saves.page");
    key << v.logo.cacheKey() << v.picked << v.badges << v.money << v.dex << v.last << v.settings << v.portrait.cacheKey() << v.whole << v.asks << v.onDelete << v.word.word << v.word.isName << v.word.typed << v.notice;
    for (const SaveView::Save& slot : v.saves) AddSave(key, slot);
    const bool saved = v.saves[v.picked].saved;
    page.piece(page.all(), key, [&](UiPainter& ui) {
        BeforeGame::Frame(ui, high, v.logo, "Choose a save");
        for (int i = 0; whole && i < all; i++) DrawSlot(ui, v, i, SlotAt(list, i));
        if (saved)
        {
            DrawPicture(ui, v);
            DrawFacts(ui, v);
            if (v.asks) DrawLowParty(ui, v.saves[v.picked].party);
            else DrawParty(ui, v, PartyPlaces(high));
        }
        else DrawNothing(ui, v, NothingAt(high));
        if (v.asks) DrawName(ui, v);
        DrawMessage(ui, v, high);
        for (const Button& b : Buttons(v, high)) ui.pill(b.at, b.words, b.state);
    });
    if (!whole) PaintScrolled(p, page, v, list);
    if (!tips.empty()) page.piece(Tips, PictureKey("saves.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, Tips, UiPainter::Right); });
    for (const Button& b : Buttons(v, high)) page.touch(b.name, b.at);
    if (v.asks) return;
    const int down = int(std::lround(v.at * List::Step));
    for (int i = 0; i < all; i++)
        if (const QRect seen = SlotAt(list, i).translated(0, -down) & list.view; !seen.isEmpty()) page.touch(SaveNames::Slot(i), seen);
}

void SaveLook::PaintVolume(UiPage& page, const SaveVolume& v)
{
    // the speaker: two waves of sound, one when it is low, none when it is off
    static const std::vector<const char*> Loud = {"....#...#..", "...##.#..#.", "#####..#.#.", "#####..#.#.", "#####..#.#.", "...##.#..#.", "....#...#.."},
                                          Low = {"....#......", "...##.#....", "#####..#...", "#####..#...", "#####..#...", "...##.#....", "....#......"},
                                          Off = {"....#......", "...##......", "#####......", "#####......", "#####......", "...##......", "....#......"};
    const QRect all = MuteAt | Bar | Level | HideAt;
    page.piece(all, PictureKey("saves.volume") << v.level << v.canHide << v.hidden, [&](UiPainter& ui) {
        const UiInk ink = v.level ? UiInks::White : UiInks::VioletDim;
        ui.pixels(Speaker.topLeft(), 2, v.level == 0 ? Off : v.level <= 50 ? Low : Loud, {{'#', ink.letter}});
        const int on = (v.level * Steps + 99) / 100;
        for (int k = 0; k < Steps; k++)
        {
            const QRect step(Bar.x() + 16 * k, Bar.y(), 14, Bar.height());
            ui.fill(step, UiColours::Black);
            ui.fill(step.adjusted(2, 2, -2, -2), k >= on ? SaveColours::StepOff : k < Steps / 2 ? UiColours::RingBlue : UiColours::RingPink);
        }
        ui.text(Level, v.level ? QString("%1%").arg(v.level) : QString("Muted"), ink, UiType::Note);
        if (v.canHide) ui.pill(HideAt, v.hidden ? "SHOW" : "HIDE", UiState::Plain);
    });
    page.touch(SaveNames::Mute, MuteAt);
    page.touch(SaveNames::Volume, Bar);
    if (v.canHide) page.touch(SaveNames::Hide, HideAt);
}

int SaveLook::LevelAt(const QRectF& bar, QPointF at)
{
    return bar.width() <= 0 ? 0 : std::clamp(int(std::lround((at.x() - bar.left()) / bar.width() * 100)), 0, 100);
}
