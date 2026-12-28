#include "MenuXMenuLook.h"

#include <algorithm>

#include "AccountSign.h"
#include "GameData.h"
#include "MenuIcons.h"

// What only this menu has
namespace XMenuColours
{
constexpr UiInk Heading = {0xFF9A9A9A, 0xFF101010};
constexpr QRgb Plate = 0xFF181818, UnderBar = 0xFF282828;
// the "!" corner, its three things to do
constexpr QRgb AlarmRim = 0xFFFF4D5E, AlarmDark = 0xFF8A1820, AlarmPale = 0xFFFBC3C3, SaveBlue = 0xFF41C3FB, LogGold = 0xFFFBD338;
// the account's button
constexpr QRgb DoorRim = 0xFF4A90FF, DoorPicked = 0xFF1C50A8, DoorPale = 0xFFE0E8FB, LightFrame = 0xFF000000;
// the bar's signals: a light on, off; its word, the word's soft edge
constexpr QRgb LightOn = 0xFF61FB61, LightOff = 0xFF9A9A9A, WordOn = 0xFFFBFBFB, WordOnSoft = 0xFF898989, WordOffSoft = 0xFF585858;
}

namespace
{
// ---- where things are: the approved picture's numbers --------------------------------------------
constexpr int Left = 1362, Wide = 504;                 // the list's rows: their left edge and width
constexpr int PartyStep = 88, PartySide = 64;
constexpr int Rows = 6;                                // (the game's menu never has more)
constexpr QRect Bang(34, 34, 104, 104), BangLabel(130, 46, 344, 80), BangKey(34, 138, 104, UiPrompts::High), BangCard(34, 150, 552, 412);
constexpr QRect Corner(34, 34, 552, 528);
// The account's button stands where the corner does alone, and the corner after it
constexpr QRect Door = Bang, DoorPiece(34, 34, 104, 128 + UiPrompts::High), DoorWord(34, 142, 104, 22), DoorKey(34, 162, 104, UiPrompts::High), DoorLabel(34, 150, 464, 80);
constexpr int AfterDoor = 120;

// The list, on a page of `high` rows
struct ListPlaces
{
    explicit ListPlaces(int high) : high(high)
    {
        const int top = between(6, 34);
        party = top + between(76, 80);
        rows = party + between(86, 90);
        rowHigh = between(96, 100);
        rowStep = rowHigh + between(6, 16);
        buttons = rows + Rows * rowStep - (rowStep - rowHigh) + between(58, 62);
        list = QRect(1338, top, 552, buttons + ButtonHigh + between(18, 36) - top);
    }
    QRect row(int i) const { return QRect(Left, rows + i * rowStep, Wide, rowHigh); }
    QRect button(int i) const { return QRect(Left + i * 254, buttons, 250, ButtonHigh); }
    QRect heading() const { return QRect(Left, buttons - 34, Wide, 24); }
    QRect message() const { return QRect(1354, buttons - 56, 520, 48); }
    QRect tips() const { return QRect(560, high - 96, 744, UiPrompts::High); }

    static constexpr int ButtonHigh = 64;
    int high, party, rows, rowHigh, rowStep, buttons;   // y of the party, the first row, the buttons
    QRect list;

private:
    // A gap: `least` on the lowest page, `approved` on a whole one; even, as the game's pixels are
    int between(int least, int approved) const { return least + (approved - least) * (high - XMenuLook::Low) / (PixelCanvas::High - XMenuLook::Low) / 2 * 2; }
};

QRect CardRowAt(int i) { return QRect(BangCard.x() + 24, 214 + i * 114, Wide, 100); }

// ---- the corner's pictures, ours -----------------------------------------------------------------
const std::vector<const char*> BangArt = {".#####.", ".#ooo#.", ".#ooo#.", ".#ooo#.", ".#ooo#.", "..#o#..", "..###..", ".......", "..###..", "..#o#..", "..###.."};
struct CardIcon { const char* key; QRgb colour; std::vector<const char*> rows; };
const std::vector<CardIcon> CardIcons = {
    {"send", XMenuColours::AlarmRim, {"..............", ".############.", ".##........##.", ".#.##....##.#.", ".#...####...#.", ".#..........#.", ".#..........#.", ".#..........#.", ".############.", ".............."}},
    {"save", XMenuColours::SaveBlue, {".###########..", ".#..#####..##.", ".#..#...#...#.", ".#..#####...#.", ".#..........#.", ".#.########.#.", ".#.#......#.#.", ".#.#......#.#.", ".#.#......#.#.", ".############."}},
    {"log", XMenuColours::LogGold, {"..##########..", "..#........#..", "..#.######.#..", "..#........#..", "..#.######.#..", "..#........#..", "..#.####...#..", "..#........#..", "..#........#..", "..##########.."}}};

UiInk InkOf(XMenuView::Tone tone, bool picked)
{
    if (tone == XMenuView::Tone::White) return UiInks::White;
    if (tone == XMenuView::Tone::Gold) return UiInks::Gold;
    return picked ? UiInks::OnPick : UiInks::Dim;
}

// ---- the list ------------------------------------------------------------------------------------

// A row's two short lines, ending together near its right edge: a name and its number in two
// columns, a single word at the right
void DrawInfo(UiPainter& ui, const QRect& row, const std::vector<XMenuView::Line>& info, bool picked)
{
    constexpr int Between = 16;
    const QRect all = row.adjusted(0, row.height() - 72, -22, 0);
    int numbers = 0;
    for (const XMenuView::Line& l : info)
        if (l.size() == 2) numbers = std::max(numbers, ui.width(l[1].text, UiType::Small));
    int names = 0;
    for (const XMenuView::Line& l : info)
        if (l.size() == 2) names = std::max(names, ui.width(l[0].text, UiType::Small));
    for (size_t i = 0; i < info.size(); i++)
    {
        const XMenuView::Line& l = info[i];
        const QRect at(all.x(), all.y() + int(i) * 32, all.width(), 30);
        if (l.size() == 2) ui.text(at.adjusted(at.width() - numbers - Between - names, 0, 0, 0), l[0].text, InkOf(l[0].tone, picked), UiType::Small);
        if (!l.empty()) ui.text(at, l.back().text, InkOf(l.back().tone, picked), UiType::Small, UiPainter::Right);
    }
}

void DrawRow(UiPainter& ui, const XMenuView::Row& row, const QRect& r, bool picked)
{
    ui.tile(r, picked ? UiState::Picked : UiState::Plain);
    ui.part(QPoint(r.x() + 4, r.y() + 2), UiPainter::Big, (row.icon + (picked ? ".on" : "")).c_str());
    ui.text(r.adjusted(120, 14, 0, 0), UiLine{{row.label, UiInks::White, row.named}});
    DrawInfo(ui, r, row.info, picked);
}

void AddRow(PictureKey& key, const XMenuView::Row& row)
{
    key << QString::fromStdString(row.icon) << row.label;
    for (const XMenuView::Line& l : row.info)
    {
        key << l.size();
        for (const XMenuView::Word& w : l) key << w.text << w.tone;
    }
}

void DrawHead(UiPainter& ui, const XMenuView& v, const QRect& list)
{
    constexpr int Big = UiPainter::Big;
    const QRect bar(list.x() + 8, list.y() + 8, list.width() - 16, 60), line(Left, list.y() + 16, 464, 45);
    ui.part(bar, "bar");
    ui.fill(QRect(bar.x(), bar.y() + bar.height(), bar.width(), 4), XMenuColours::UnderBar);
    const int money = ui.text(line, v.money, UiInks::White, UiType::Body, UiPainter::Right);
    if (v.moneyAlone) return;
    const int clock = ui.text(line, v.clock, UiInks::White);
    // CO-OP as the DS shows its own signals: a light and a word, in the middle of the room left
    const QPoint coop(line.x() + (clock + line.width() - money - 33 * Big) / 2, line.y() + 15);
    ui.part(coop + QPoint(0, Big), Big, "bar.light", {{"ink", v.coop ? XMenuColours::LightOn : XMenuColours::LightOff}});
    ui.part(coop + QPoint(6 * Big, 0), Big, "bar.coop",
            {{"ink", v.coop ? XMenuColours::WordOn : XMenuColours::LightOff}, {"soft", v.coop ? XMenuColours::WordOnSoft : XMenuColours::WordOffSoft}});
    if (v.battery)
        ui.part(QPoint(Left + 472, line.y()), 4, v.batteryLow ? "bar.battery.low" : "bar.battery",
                v.batteryLow ? RomArt::Tones{{"ink", UiColours::Danger.light}} : RomArt::Tones{});
}

void DrawParty(UiPainter& ui, const XMenuView& v, int top)
{
    for (int i = 0; i < 6; i++)
    {
        const QRect ring(Left + i * PartyStep, top, PartySide, PartySide);
        ui.octagon(ring, 9, UiState::Plain);
        if (i >= int(v.party.size())) continue;
        const XMenuView::Mon& m = v.party[i];
        const QImage icon = GameData::MonIconSheet(m.icon);
        if (m.icon > 0 && icon.width() >= 32 && icon.height() >= 32)
        {
            // its drawing (not its frame) in the middle, standing on the octagon's lower line
            const QRect drawing = MenuIcons::Visible(icon, QRect(0, 0, 32, 32));
            const QSize size = drawing.size() * UiPainter::Big;
            ui.picture(QPoint(ring.x() + (ring.width() - size.width()) / 2, ring.y() + ring.height() - 6 - size.height()), UiPainter::Big, icon, drawing);
        }
        if (!m.egg) ui.bar(QRect(ring.x() + 2, top + 68, 60, 12), m.hp, m.most, UiColours::Edged(UiColours::Hp(m.hp, m.most)));
    }
}

// ---- the "!" corner ------------------------------------------------------------------------------

void DrawCorner(UiPainter& ui, const XMenuView& v, const UiPrompts& key)
{
    const bool on = v.cornerOpen;
    const QRect label(BangLabel.x() + 26, BangLabel.y(), BangLabel.width(), BangLabel.height());
    ui.window(BangLabel, UiGround::Flat(XMenuColours::Plate), XMenuColours::AlarmRim);
    ui.text(label.adjusted(0, 8, 0, -27), "FOUND AN ISSUE?", UiInks::White);
    ui.text(label.adjusted(0, 46, 0, -4), "Tell us about it here", UiInks::Pale, UiType::Note);
    ui.window(Bang, on ? UiGround::Flat(XMenuColours::AlarmDark) : UiGround::Charcoal(), on ? XMenuColours::AlarmPale : XMenuColours::AlarmRim);
    ui.pixels(Bang.topLeft() + QPoint(30, 18), 6, BangArt, {{'#', on ? UiColours::Box : XMenuColours::AlarmRim}, {'o', on ? UiColours::Box : XMenuColours::AlarmDark}});
    if (!on)
    {
        if (!v.accountPicked) key.draw(ui, BangKey, UiPainter::Centre, true);   // (else the account's label is there)
        return;
    }
    ui.window(BangCard, UiGround::Charcoal());
    const QRect head(BangCard.x() + 8, BangCard.y() + 8, BangCard.width() - 16, 44);
    ui.fill(head, XMenuColours::Plate);
    ui.text(head.adjusted(18, 4, 0, 4), "DEBUG", UiInks::Alarm);
    for (int i = 0; i < int(v.cornerRows.size()); i++)
    {
        const XMenuView::CornerRow& row = v.cornerRows[i];
        const QRect r = CardRowAt(i);
        const bool picked = v.cornerPicked == i;
        ui.tile(r, picked ? UiState::Picked : UiState::Plain);
        for (const CardIcon& icon : CardIcons)
            if (row.key == icon.key) ui.pixels(r.topLeft() + QPoint(16, 24), 4, icon.rows, {{'#', picked ? UiColours::Box : icon.colour}});
        ui.text(QRect(r.x() + 114, r.y() + 20, r.width() - 114, 45), row.label, UiInks::White);
        ui.text(QRect(r.x() + 114, r.y() + 62, r.width() - 114, 30), row.sub, picked ? UiInks::OnPick : UiInks::Dim, UiType::Note);
    }
}

// ---- the account's button --------------------------------------------------------------------------

void DrawDoor(UiPainter& ui, const XMenuView& v, const UiPrompts& key)
{
    const bool on = v.accountPicked;
    ui.window(Door, on ? UiGround::Flat(XMenuColours::DoorPicked) : UiGround::Charcoal(), on ? XMenuColours::DoorPale : XMenuColours::DoorRim);
    AccountSign::Draw(ui, QPoint(44, 46), 3, on);
    const QRect light(118, 42, 12, 12);
    ui.fill(light, XMenuColours::LightFrame);
    ui.fill(light.adjusted(2, 2, -2, -2), v.account.connected ? XMenuColours::LightOn : XMenuColours::LightOff);
    if (on) return;
    ui.text(DoorWord, "Discord", UiInks::White, UiType::Note, UiPainter::Centre);
    if (!v.cornerOpen) key.draw(ui, DoorKey, UiPainter::Centre, true);   // (that menu takes every button)
}

void DrawDoorLabel(UiPainter& ui, const AccountDoor& door)
{
    const QRect words = DoorLabel.adjusted(22, 0, -14, 0);
    ui.window(DoorLabel, UiGround::Flat(XMenuColours::Plate), XMenuColours::DoorRim);
    ui.text(words.adjusted(0, 8, 0, -27), "ACCOUNT SYNC", UiInks::White);
    ui.text(words.adjusted(0, 46, 0, -4), UiLine{{door.says, UiInks::Pale}, {door.name, UiInks::Pale, true}}, UiType::Note);
}
}

QRectF XMenuLook::ListAt(const UiPage& page) { return page.toWindow(ListPlaces(page.high()).list, UiPage::Right); }

void XMenuLook::Paint(UiPage& page, const XMenuView& v, const Prompts& prompts, qreal slide)
{
    const UiPrompts &tips = prompts.tips, &corner = prompts.corner, &account = prompts.account;
    slide = std::clamp<qreal>(slide, 0, 1);
    const ListPlaces at(page.high());
    const int rows = int(v.rows.size()), buttons = int(v.buttons.size());
    QColor shade = QColor::fromRgba(UiColours::MapShade);
    shade.setAlphaF(shade.alphaF() * float(slide));
    page.back(shade.rgba());

    // the list slides in from the right edge; its picked row lies over it, so a move draws one row
    const QPointF out((1 - slide) * (PixelCanvas::Wide - at.list.x() + 20), 0);
    PictureKey key("xmenu.list");
    key << v.money << v.moneyAlone;
    if (!v.moneyAlone) key << v.clock << v.battery << v.batteryLow << v.coop;
    for (const XMenuView::Row& row : v.rows) AddRow(key, row);
    for (const XMenuView::Button& b : v.buttons) key << b.label;
    for (const XMenuView::Mon& m : v.party) key << m.icon << GameData::MonIconSheet(m.icon).isNull() << m.hp << m.most << m.egg;
    page.piece(at.list, key, [&](UiPainter& ui) {
        ui.window(at.list, UiGround::Charcoal());
        DrawHead(ui, v, at.list);
        DrawParty(ui, v, at.party);
        for (int i = 0; i < rows; i++) DrawRow(ui, v.rows[i], at.row(i), false);
        ui.heading(at.heading(), "DUOTONE", XMenuColours::Heading, UiColours::Rim);
        for (int i = 0; i < buttons; i++) ui.pill(at.button(i), v.buttons[i].label, UiState::Plain);
    }, UiPage::Right, out);
    if (v.picked >= 0 && v.picked < rows + buttons)
    {
        const int button = v.picked - rows;
        const QRect r = button < 0 ? at.row(v.picked) : at.button(button);
        PictureKey one("xmenu.picked");
        if (button < 0) AddRow(one, v.rows[v.picked]);
        else one << v.buttons[button].label;
        page.piece(r, one, [&](UiPainter& ui) {
            if (button < 0) DrawRow(ui, v.rows[v.picked], r, true);
            else ui.pill(r, v.buttons[button].label, UiState::Picked);
        }, UiPage::Right, out);
    }
    if (!v.message.isEmpty())
        page.piece(at.message().adjusted(0, 0, 0, 4), PictureKey("xmenu.message") << v.message, [&](UiPainter& ui) { ui.message(at.message(), v.message); }, UiPage::Right, out);
    if (!tips.empty()) page.piece(at.tips(), PictureKey("xmenu.tips") << tips.key(), [&](UiPainter& ui) { tips.draw(ui, at.tips(), UiPainter::Right, true); }, UiPage::Right, out);

    page.touch("xmenu.list", at.list, UiPage::Right, out);
    for (int i = 0; i < rows; i++) page.touch("xmenu." + v.rows[i].key, at.row(i), UiPage::Right, out);
    for (int i = 0; i < buttons; i++) page.touch("xmenu." + v.buttons[i].key, at.button(i), UiPage::Right, out);

    if (!v.corner) return;
    const QPointF top(0, at.list.y() - Bang.y()), up = top + QPointF(v.account.there ? AfterDoor : 0, 0);   // (its top is the list's)
    if (v.account.there)
    {
        page.piece(DoorPiece, PictureKey("xmenu.account") << v.account.connected << v.accountPicked << v.cornerOpen << account.key(), [&](UiPainter& ui) { DrawDoor(ui, v, account); }, UiPage::Left, top - out);
        page.touch("account.button", Door, UiPage::Left, top);
    }
    PictureKey cornerKey("xmenu.corner");
    cornerKey << v.cornerOpen << v.cornerPicked << v.accountPicked << corner.key();
    for (const XMenuView::CornerRow& row : v.cornerRows) cornerKey << row.label << row.sub;
    page.piece(Corner, cornerKey, [&](UiPainter& ui) { DrawCorner(ui, v, corner); }, UiPage::Left, up - out);
    page.touch("corner.button", Bang | BangLabel, UiPage::Left, up);
    if (v.account.there && v.accountPicked)
    {
        page.piece(DoorLabel, PictureKey("xmenu.account.label") << v.account.says << v.account.name, [&](UiPainter& ui) { DrawDoorLabel(ui, v.account); }, UiPage::Left, top - out);
        page.touch("account.label", DoorLabel, UiPage::Left, top);
    }
    if (!v.cornerOpen) return;
    page.touch("corner.card", BangCard, UiPage::Left, up);
    for (int i = 0; i < int(v.cornerRows.size()); i++) page.touch("corner." + QString::fromStdString(v.cornerRows[i].key), CardRowAt(i), UiPage::Left, up);
}
