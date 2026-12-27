#include "UiKeySheet.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>

#include <QJsonArray>

#include "TouchControls.h"

// As the game's naming screen
namespace KeyColours
{
// on a key: a sign, a word, one that can't be used
constexpr UiInk Letter = {0xFFF3F3F3, 0xFF797979}, Word = {0xFFCBEBE3, 0xFF182838}, Dead = {0xFF486070, 0xFF182838};
// behind the keys, and the lines there; a key's edge from top to foot, its corners, the face
constexpr QRgb Behind = 0xFF081828, Top = 0xFFCBFBFB, Band = 0xFF41798A;
struct Tones { QRgb top, middle, foot, corner, dot, face; };
constexpr Tones Sea = {0xFF20B29A, 0xFF189282, 0xFF186961, 0xFF184949, 0xFF385161, 0xFF182838},    // a sign's
                Pale = {0xFFAACBCB, 0xFF8AA2AA, 0xFF71929A, 0xFF415969, 0xFF415969, 0xFF182838},   // a word's
                Lit = {0xFFF3F3F3, 0xFFDBDBDB, 0xFFBABABA, 0xFF797979, 0xFF8A92A2, 0xFF616979},    // Shift, on
                Nate = {0xFFA8D8FF, 0xFF7AB8F8, 0xFF3A8CFF, 0xFF1C4F9C, 0xFF3A78C8, 0xFF1C5AA8},   // picked
                Rosa = {0xFFFFB8C8, 0xFFFF8AA4, 0xFFFF4A6E, 0xFF9C2440, 0xFFD05070, 0xFFB02848};
}

namespace
{
// ---- where things are (the approved picture: ten keys across), grid pixels -----------------------
constexpr int Dot = 4;                                 // a key's own pixel
constexpr int Left = 44, Step = 184, RowStep = 128, KeyHigh = 120, Gap = 8;
constexpr int KeysTop = 24, KeysHigh = 552, BandHigh = 136;
constexpr qreal PerSecond = 1000.0 / 180;              // it slides for 180 ms

// Three rows of signs; the last row's ends are the function keys', in both
const std::array<QString, 3> LetterRows = {"qwertyuiop", "asdfghjkl'", "zxcvbnm"};
const std::array<QString, 3> SignRows = {"1234567890", QStringLiteral("-_/:;()&@\""), QStringLiteral("!?+=#%\u2642\u2640")};

const std::vector<const char*> EnterArt = {"........##", "........##", "..#.....##", ".##.....##", "##########", ".##.......", "..#......."};
}

bool UiKeySheet::wanted() const
{
    return TouchControls::PhoneLayout() || host.controlHint(0).device == KeyBindings::Controller;
}

void UiKeySheet::open(const RomArt& parts, Field f)
{
    art = &parts;
    field = std::move(f);
    up = true;
    signs = false;
    capitals = field.letters == Letters::Code || (field.letters == Letters::Name && field.text().isEmpty());
    pad = host.controlHint(0).device == KeyBindings::Controller;
    pickedAt = QPoint(0, 0);
    pressed.clear();
    heldFor = 0;
    slide.aim(1, PerSecond, host.clock().nowMs());
    changed();
}

void UiKeySheet::close()
{
    if (!up) return;
    up = false;
    pressed.clear();
    slide.aim(0, PerSecond, host.clock().nowMs());
    changed();
}

// ---- the keys ------------------------------------------------------------------------------------

std::vector<UiKeySheet::Key> UiKeySheet::keys() const
{
    std::vector<Key> all;
    // from: in key widths; wide: how many it takes
    auto add = [&](Key::What what, const QString& label, int row, qreal from, qreal wide) {
        const int x = Left + qRound(from * Step), end = Left + qRound((from + wide) * Step) - Gap;
        all.push_back({what, label, row, QRect(x, row * RowStep, end - x, KeyHigh)});
    };
    const auto& rows = signs ? SignRows : LetterRows;
    const bool shift = !signs && field.letters != Letters::Code;
    for (int row = 0; row < 3; row++)
    {
        const qreal first = row == 2 ? (shift ? 1.5 : 0.5) : 0;
        for (int i = 0; i < rows[row].size(); i++) add(Key::Sign, capitals && !signs ? rows[row].mid(i, 1).toUpper() : rows[row].mid(i, 1), row, first + i, 1);
        if (row == 2 && shift) add(Key::Shift, "Shift", row, 0, 1.5);
        if (row == 2) add(Key::Erase, "ERASE", row, 8.5, 1.5);
    }
    const bool ok = bool(field.done);
    add(Key::Page, signs ? "ABC" : "#+=", 3, 0, 1.5);
    add(Key::Sign, ",", 3, 1.5, 1);
    add(Key::Space, "Space", 3, 2.5, ok ? 4 : 6.5);
    add(Key::Sign, ".", 3, ok ? 6.5 : 9, 1);
    if (ok) add(Key::Ok, "OK", 3, 7.5, 2.5);
    return all;
}

QString UiKeySheet::nameOf(const Key& k) { return "keys." + k.label; }

const UiKeySheet::Key* UiKeySheet::picked(const std::vector<Key>& all) const
{
    const Key* best = nullptr;
    int nearest = std::numeric_limits<int>::max();
    for (const Key& k : all)
    {
        // (in its row first, then across: a wide key is as near as its nearest part)
        const QPoint middle = k.at.center();
        const int across = std::max({0, k.at.left() - pickedAt.x(), pickedAt.x() - k.at.right()}), far = std::abs(middle.y() - pickedAt.y()) * 16 + across;
        if (far < nearest) { best = &k; nearest = far; }
    }
    return best;
}

void UiKeySheet::move(int dx, int dy)
{
    const std::vector<Key> all = keys();
    const Key* now = picked(all);
    if (!pad || !now) { pad = true; changed(); return; }   // (the first press only shows where it is)
    if (dy) pickedAt = QPoint(pickedAt.x(), (now->row + dy + 4) % 4 * RowStep + KeyHigh / 2);
    if (dx)
    {
        std::vector<const Key*> row;
        for (const Key& k : all) if (k.row == now->row) row.push_back(&k);
        std::sort(row.begin(), row.end(), [](const Key* a, const Key* b) { return a->at.x() < b->at.x(); });
        const int at = int(std::find(row.begin(), row.end(), now) - row.begin()), n = int(row.size());
        pickedAt = row[(at + dx + n) % n]->at.center();
    }
    changed();
}

void UiKeySheet::type(const QString& sign)
{
    if (field.may && !field.may(sign[0])) return;
    field.type(sign);
    if (field.letters == Letters::Name) capitals = false;   // (a name's first letter)
}

void UiKeySheet::use(const Key& k)
{
    if (k.what == Key::Sign) type(k.label);
    else if (k.what == Key::Space) type(" ");
    else if (k.what == Key::Erase) field.erase();
    else if (k.what == Key::Shift) capitals = !capitals;
    else if (k.what == Key::Page) signs = !signs;
    else
    {
        const std::function<void()> done = field.done;   // (it may open the sheet again for the next field)
        close();
        done();
        return;
    }
    changed();
}

// ---- input ---------------------------------------------------------------------------------------

bool UiKeySheet::buttons(const AppFrame&, melonDS::u32&, const AppButtons& b)
{
    if (!up) return false;
    constexpr melonDS::u32 Ways = DsButton::Up | DsButton::Down | DsButton::Left | DsButton::Right;
    constexpr int Wait = 20, Every = 5;                // frames before a held direction goes on, and between its steps
    heldFor = b.held & Ways && !(b.pressed & Ways) ? heldFor + 1 : 0;
    const melonDS::u32 go = b.pressed | (heldFor >= Wait && (heldFor - Wait) % Every == 0 ? b.held & Ways : 0);
    if (go & Ways) move(go & DsButton::Left ? -1 : go & DsButton::Right ? 1 : 0, go & DsButton::Up ? -1 : go & DsButton::Down ? 1 : 0);
    const std::vector<Key> all = keys();
    auto press = [&](Key::What what) { for (const Key& k : all) if (k.what == what) { use(k); return; } };
    if (b.pressed & DsButton::A)
    {
        const Key* k = picked(all);
        if (pad && k && can(*k)) use(*k);
        else if (!pad) move(0, 0);
    }
    else if (b.pressed & DsButton::B) { if (field.text().isEmpty()) close(); else press(Key::Erase); }
    else if (b.pressed & DsButton::L) press(Key::Shift);
    else if (b.pressed & DsButton::R) press(Key::Page);
    else if (b.pressed & DsButton::Start) press(Key::Ok);
    return true;
}

bool UiKeySheet::press(QPoint at)
{
    if (!up) return false;
    pad = false;
    pressed = targets.at(at);
    if (pressed.isEmpty() && at.y() < covered.top()) close();
    changed();
    return true;
}

void UiKeySheet::drag(QPoint at)
{
    const QString now = targets.at(at);
    if (!up || now == pressed) return;
    pressed = now;
    changed();
}

void UiKeySheet::release(QPoint at, bool lost)
{
    if (!up) return;
    pressed.clear();
    changed();
    if (lost) return;
    const QString name = targets.at(at);
    for (const Key& k : keys())
        if (nameOf(k) == name && can(k)) { use(k); return; }
}

bool UiKeySheet::key(int qtKey, const QString& text)
{
    if (!up) return false;
    if (qtKey == Qt::Key_Escape) close();
    else if (qtKey == Qt::Key_Backspace) field.erase();
    else if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter)
    {
        for (const Key& k : keys()) if (k.what == Key::Ok) { use(k); break; }
        return true;
    }
    else if (!text.isEmpty() && text[0].isPrint()) type(field.letters == Letters::Code ? text.toUpper() : text);
    changed();
    return true;
}

// ---- its picture ---------------------------------------------------------------------------------

void UiKeySheet::drawKey(UiPainter& ui, const Key& k, QPoint from, bool lit, bool rosa) const
{
    const bool on = k.what == Key::Shift && capitals;
    const KeyColours::Tones& t = lit ? (rosa ? KeyColours::Rosa : KeyColours::Nate) : on ? KeyColours::Lit : k.what == Key::Sign ? KeyColours::Sea : KeyColours::Pale;
    const QRect r = k.at.translated(from);
    const int bend = r.y() + 18 * Dot, low = r.y() + 20 * Dot, right = r.x() + r.width() - Dot, foot = r.y() + r.height() - Dot;
    ui.fill(r, t.face);
    for (int x : {r.x(), right})
    {
        ui.fill(QRect(x, r.y(), Dot, bend - r.y()), t.top);
        ui.fill(QRect(x, bend, Dot, low - bend), t.middle);
        ui.fill(QRect(x, low, Dot, r.y() + r.height() - low), t.foot);
    }
    ui.fill(QRect(r.x(), r.y(), r.width(), Dot), t.top);
    ui.fill(QRect(r.x(), foot, r.width(), Dot), t.foot);
    for (int x : {r.x(), right}) for (int y : {r.y(), foot}) ui.fill(QRect(x, y, Dot, Dot), t.corner);
    for (int x : {r.x() + Dot, right - Dot}) for (int y : {r.y() + Dot, foot - Dot}) ui.fill(QRect(x, y, Dot, Dot), t.dot);
    ui.text(r, k.label, !can(k) ? KeyColours::Dead : k.what == Key::Sign || lit || on ? KeyColours::Letter : KeyColours::Word, UiType::Large, UiPainter::Centre);
    if (k.what == Key::Ok) ui.pixels(QPoint(r.x() + r.width() - 88, r.y() + 46), Dot, EnterArt, {{'#', KeyColours::Word.letter}});
}

void UiKeySheet::paint(QPainter& p, const AppView& v)
{
    if (!art) return;
    const bool rosa = v.game.rosa;
    UiPage page(p, v.phone ? TouchControls::ContentArea(v.winW, v.winH, 0) : QRectF(0, 0, v.winW, v.winH), *art, rosa, targets, v.keeps());
    const bool band = !field.label.isEmpty();
    const int high = KeysHigh + (band ? BandHigh : 0), top = PixelCanvas::High - high, keysTop = PixelCanvas::High - KeysHigh + KeysTop;
    const QPointF down(0, (1 - slide.value(host.clock().nowMs())) * high);

    // behind the keys, to the window's edges
    const QRect sheet(0, top, PixelCanvas::Wide, high);
    const QRectF at = page.toWindow(sheet, UiPage::Foot).translated(0, down.y() * page.unit());
    p.fillRect(QRectF(0, at.top(), v.winW, v.winH - at.top()), QColor::fromRgba(KeyColours::Behind));
    auto line = [&](int y, QRgb colour) { p.fillRect(QRectF(0, at.top() + y * page.unit(), v.winW, Dot * page.unit()), QColor::fromRgba(colour)); };
    line(0, UiColours::Black);
    line(Dot, KeyColours::Top);
    if (band) line(BandHigh - Dot, KeyColours::Band);
    if (v.keeps()) covered = at;

    if (band)
    {
        const QString text = field.text();
        const QRect r(Left, top + 2 * Dot, PixelCanvas::Wide - 2 * Left, BandHigh - 3 * Dot);
        page.piece(r, PictureKey("keys.band") << field.label << text, [&](UiPainter& ui) {
            const int from = ui.text(r, field.label, KeyColours::Word, UiType::Body) + 32;
            const int end = from + ui.text(r.adjusted(from, 0, 0, 0), text, KeyColours::Letter, UiType::Large);
            ui.fill(QRect(r.x() + end + Dot, r.y() + 88, 12 * Dot, Dot), KeyColours::Top);   // (where the next letter goes)
        }, UiPage::Foot, down);
    }

    // the keys are one piece, one that is lit lies over it: so the sheet keeps two or three, not thirty
    const std::vector<Key> all = keys();
    const QPoint from(0, keysTop);
    QRect area;
    PictureKey key("keys");
    key << capitals;
    for (const Key& k : all)
    {
        area |= k.at.translated(from);
        key << k.label << can(k);
        // (felt to halfway to the next one)
        page.touch(nameOf(k), k.at.translated(from).adjusted(-Gap / 2, -Gap / 2, Gap / 2, Gap / 2), UiPage::Foot, down);
    }
    page.piece(area, key, [&](UiPainter& ui) { for (const Key& k : all) drawKey(ui, k, from, false, rosa); }, UiPage::Foot, down);
    const Key* chosen = pad ? picked(all) : nullptr;
    for (const Key& k : all)
        if (pressed == nameOf(k) || &k == chosen)
            page.piece(k.at.translated(from), PictureKey("keys.lit") << k.label << capitals << can(k), [&](UiPainter& ui) { drawKey(ui, k, from, true, rosa); }, UiPage::Foot, down);
}

QJsonObject UiKeySheet::state() const
{
    if (!art) return QJsonObject{{"open", false}};
    QJsonArray at;
    const std::vector<Key> all = keys();
    for (const Key& k : all)
    {
        const QRectF r = targets.rect(nameOf(k));
        at.append(QJsonObject{{"key", k.label}, {"r", QJsonArray{r.x(), r.y(), r.width(), r.height()}}, {"can", can(k)}});
    }
    const Key* now = pad ? picked(all) : nullptr;
    return QJsonObject{{"open", up}, {"up", slide.value(host.clock().nowMs())}, {"capitals", capitals}, {"signs", signs},
                       {"text", field.text ? field.text() : QString()}, {"picked", now ? now->label : QString()}, {"keys", at}};
}
