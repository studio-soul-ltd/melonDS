#include "UiKeySheet.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>

#include <QJsonArray>

#include "GameData.h"
#include "NameSigns.h"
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

// A page: three rows of signs, the last one between the function keys at its ends; and what those at the left are
struct Page { QString rows[3]; };
const Page LetterPage = {{"qwertyuiop", "asdfghjkl'", "zxcvbnm"}}, SignPage = {{"1234567890", "-_/:;()&@\"", QStringLiteral("!?+=#%\u2642\u2640")}};
// a name's: every sign the game's own name keyboard has (NameSigns.h; its codes)
const Page NameSignPage = {{"1234567890", QStringLiteral("-/:;()!?\u201C\u201D"), QStringLiteral("+=#%*\u246D\u246E")}},
           NamePicturePage = {{QString::fromUtf16(NameSigns::Pictures.substr(0, 10).data(), 10), QString::fromUtf16(NameSigns::Pictures.substr(10, 10).data(), 10),
                               QString::fromUtf16(NameSigns::Pictures.substr(20).data(), 2) + QStringLiteral("\u2018~\uFF65\u246C")}};
const QString LettersLabel = "ABC", SignsLabel = "#+=", PicturesLabel = QStringLiteral("\u2473\u2479");   // (a star, a note)

const std::vector<const char*> EnterArt = {"........##", "........##", "..#.....##", ".##.....##", "##########", ".##.......", "..#......."};
}

bool UiKeySheet::wanted() const { return TouchControls::PhoneLayout() || host.padInUse(); }

void UiKeySheet::open(const RomArt& parts, std::function<bool()> owner, Field f)
{
    art = &parts;
    still = std::move(owner);
    field = std::move(f);
    up = true;
    shown = field.letters == Letters::Address ? Signs : Alphabet;
    capitals = field.letters == Letters::Code || startsName();
    pad = host.padInUse();
    pickedAt = QPoint(0, 0);
    last = {};
    targets.lost();
    targets.slides = true;
    heldFor = 0;
    slide.aim(1, PerSecond, host.clock().nowMs());
    changed();
}

void UiKeySheet::close()
{
    if (!up) return;
    up = false;
    leaving = true;
    // (whoever asked may be gone already, or go while it still slides down)
    field.text = nullptr; field.type = nullptr; field.erase = nullptr; field.done = nullptr; field.may = nullptr;
    still = nullptr;
    targets.lost();
    slide.aim(0, PerSecond, host.clock().nowMs());
    changed();
}

// ---- the keys ------------------------------------------------------------------------------------

bool UiKeySheet::takes(QChar sign) const
{
    if (field.most && field.text().size() >= field.most) return false;
    if (field.letters == Letters::Name && !NameSigns::Has(sign.unicode())) return false;
    return !field.may || field.may(sign);
}

std::vector<UiKeySheet::Key> UiKeySheet::keys() const
{
    if (!up) return last.keys;
    std::vector<Key> all;
    // from: in key widths; wide: how many it takes
    auto add = [&](Key::What what, const QString& label, int row, qreal from, qreal wide, int shows = Alphabet) {
        const int x = Left + qRound(from * Step), end = Left + qRound((from + wide) * Step) - Gap;
        const bool can = what == Key::Sign ? takes(label[0]) : what != Key::Space || takes(' ');
        all.push_back({what, label, row, QRect(x, row * RowStep, end - x, KeyHigh), shows, can});
    };
    const bool name = field.letters == Letters::Name, small = shown == Alphabet && field.letters != Letters::Code;
    const Page& now = shown == Alphabet ? LetterPage : !name ? SignPage : shown == Signs ? NameSignPage : NamePicturePage;
    const bool left = small || (shown != Alphabet && name);   // a function key at the last row's left
    for (int row = 0; row < 3; row++)
    {
        const qreal first = row < 2 ? 0 : left ? 1.5 : 0.5;
        for (int i = 0; i < now.rows[row].size(); i++) add(Key::Sign, capitals && shown == Alphabet ? now.rows[row].mid(i, 1).toUpper() : now.rows[row].mid(i, 1), row, first + i, 1);
    }
    if (small) add(Key::Shift, "Shift", 2, 0, 1.5);
    else if (left) add(Key::Page, shown == Signs ? PicturesLabel : SignsLabel, 2, 0, 1.5, shown == Signs ? Pictures : Signs);
    add(Key::Erase, "ERASE", 2, 8.5, 1.5);
    const bool ok = bool(field.done);
    add(Key::Page, shown == Alphabet ? SignsLabel : LettersLabel, 3, 0, 1.5, shown == Alphabet ? Signs : Alphabet);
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

// (each of the field's functions may close the sheet, or open it for the next field: a copy runs, close() drops the field's)
void UiKeySheet::type(QChar sign)
{
    if (!up) return;                                   // (a letter before it, of the same key, closed it)
    if (field.letters == Letters::Name) sign = GameData::GlyphCode(sign.unicode());
    if (!takes(sign)) return;
    if (field.letters == Letters::Name) capitals = false;   // (a name's first letter)
    const auto type = field.type;
    type(QString(sign));
}

void UiKeySheet::erase()
{
    const auto erase = field.erase;
    erase();
    if (up && startsName()) capitals = true;
}

void UiKeySheet::use(const Key& k)
{
    if (!k.can) return;
    switch (k.what)
    {
    case Key::Sign: type(k.label[0]); break;
    case Key::Space: type(' '); break;
    case Key::Erase: erase(); break;
    case Key::Shift: capitals = !capitals; break;
    case Key::Page: shown = k.page; break;
    case Key::Ok:
        const auto done = field.done;
        close();
        done();
        return;
    }
    changed();
}

void UiKeySheet::use(Key::What what)
{
    for (const Key& k : keys())
        if (k.what == what) return use(k);
}

// ---- input ---------------------------------------------------------------------------------------

bool UiKeySheet::buttons(const AppFrame&, melonDS::u32&, const AppButtons& b)
{
    if (!up)   // (what closed it is still down: to the page behind it would be a press of its own)
    {
        leaving = leaving && b.held;
        return leaving;
    }
    constexpr melonDS::u32 Ways = DsButton::Up | DsButton::Down | DsButton::Left | DsButton::Right, Repeats = Ways | DsButton::B;
    constexpr int Wait = 20, Every = 5;                // frames before a held one goes on, and between its steps
    heldFor = b.held & Repeats && !(b.pressed & Repeats) ? heldFor + 1 : 0;
    const melonDS::u32 again = heldFor >= Wait && (heldFor - Wait) % Every == 0 ? b.held & Repeats : 0, go = b.pressed | again;
    if (go & Ways) move(go & DsButton::Left ? -1 : go & DsButton::Right ? 1 : 0, go & DsButton::Up ? -1 : go & DsButton::Down ? 1 : 0);
    if (b.pressed & DsButton::A)
    {
        const std::vector<Key> all = keys();
        const Key* k = picked(all);
        if (!pad) move(0, 0);
        else if (k) use(*k);
    }
    else if (go & DsButton::B)
    {
        if (!field.text().isEmpty()) use(Key::Erase);
        else if (b.pressed & DsButton::B) close();
    }
    else if (b.pressed & DsButton::L) use(Key::Shift);
    else if (b.pressed & DsButton::R)
    {
        shown = (shown + 1) % (field.letters == Letters::Name ? 3 : 2);
        changed();
    }
    else if (b.pressed & DsButton::Start) use(Key::Ok);
    return true;
}

bool UiKeySheet::press(QPoint at)
{
    if (!up) return false;
    pad = false;
    targets.press(at);
    if (targets.pressed().isEmpty() && at.y() < covered.top()) close();
    changed();
    return true;
}

void UiKeySheet::drag(QPoint at)
{
    const QString was = targets.pressed();
    targets.drag(at);
    if (targets.pressed() != was) changed();
}

void UiKeySheet::release(QPoint at, bool lost)
{
    if (!up) return;
    const QString tapped = lost ? QString() : targets.lift(at);
    targets.lost();
    changed();
    for (const Key& k : keys())
        if (nameOf(k) == tapped) return use(k);
}

bool UiKeySheet::key(int qtKey, const QString& text)
{
    if (!up) return false;
    if (qtKey == Qt::Key_Escape || qtKey == Qt::Key_Back) close();   // (a phone's Back)
    else if (qtKey == Qt::Key_Backspace) erase();
    else if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) use(Key::Ok);
    else if (!text.isEmpty() && text[0].isPrint())
        for (QChar c : field.letters == Letters::Code ? text.toUpper() : text) type(c);
    else return false;                                 // (F12, an arrow the player walks with)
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
    ui.text(r, k.label, !k.can ? KeyColours::Dead : k.what == Key::Sign || lit || on ? KeyColours::Letter : KeyColours::Word, UiType::Large, UiPainter::Centre);
    if (k.what == Key::Ok) ui.pixels(QPoint(r.x() + r.width() - 88, r.y() + 46), Dot, EnterArt, {{'#', KeyColours::Word.letter}});
}

void UiKeySheet::paint(QPainter& p, const AppView& v)
{
    if (!art) return;
    const bool rosa = v.game.rosa, band = !field.label.isEmpty();
    const std::vector<Key> all = keys();
    const QString text = up ? field.text() : last.text;
    if (v.keeps()) last = {text, all};
    // (over a page: in that page's own room, worked out for the picture this paint is for)
    const UiRoom room = !v.phone ? UiRoom(QRectF(0, 0, v.winW, v.winH))
                      : field.over ? UiRoom::Phone(TouchControls::ContentArea(v.winW, v.winH), field.over->low)
                                   : UiRoom::Phone(TouchControls::ContentArea(v.winW, v.winH, 0));
    UiPage page(p, room, *art, rosa, targets, v.keeps());
    const int high = KeysHigh + (band ? BandHigh : 0), top = PixelCanvas::High - high, keysTop = PixelCanvas::High - KeysHigh + KeysTop;

    // behind the keys, to the window's edges; down = out of the window, past what a phone keeps free below
    const QRectF there = page.toWindow(QRect(0, top, PixelCanvas::Wide, high), UiPage::Foot);
    const QPointF down(0, (1 - slide.paint(host.clock().nowMs(), v.keeps())) * (v.winH - there.top()) / page.unit());
    const QRectF at = there.translated(0, down.y() * page.unit());
    p.fillRect(QRectF(0, at.top(), v.winW, v.winH - at.top()), QColor::fromRgba(KeyColours::Behind));
    auto line = [&](int y, QRgb colour) { p.fillRect(QRectF(0, at.top() + y * page.unit(), v.winW, Dot * page.unit()), QColor::fromRgba(colour)); };
    line(0, UiColours::Black);
    line(Dot, KeyColours::Top);
    if (band) line(BandHigh - Dot, KeyColours::Band);
    if (v.keeps()) covered = at;

    if (band)
    {
        const QRect r(Left, top + 2 * Dot, PixelCanvas::Wide - 2 * Left, BandHigh - 3 * Dot);
        page.piece(r, PictureKey("keys.band") << field.label << text, [&](UiPainter& ui) {
            const int from = ui.text(r, field.label, KeyColours::Word) + 32;
            const QRect room = r.adjusted(from, 0, -14 * Dot, 0);
            QString end = text;   // (a long one: its end, where the next letter goes)
            for (int cut = 1; ui.width(end, UiType::Large) > room.width() && cut < text.size(); cut++) end = QStringLiteral("\u2026") + text.mid(cut);
            ui.text(room, UiLine{{end, KeyColours::Letter, true}}, UiType::Large);
            ui.fill(QRect(room.x() + ui.width(end, UiType::Large) + Dot, r.y() + 88, 12 * Dot, Dot), KeyColours::Top);
        }, UiPage::Foot, down);
    }

    // the keys are one piece, one that is lit lies over it: so the sheet keeps two or three, not thirty
    const QPoint from(0, keysTop);
    QRect area;
    PictureKey key("keys");
    key << capitals;
    for (const Key& k : all)
    {
        area |= k.at.translated(from);
        key << k.label << k.can;
        // (felt to halfway to the next one)
        page.touch(nameOf(k), k.at.translated(from).adjusted(-Gap / 2, -Gap / 2, Gap / 2, Gap / 2), UiPage::Foot, down);
    }
    page.piece(area, key, [&](UiPainter& ui) { for (const Key& k : all) drawKey(ui, k, from, false, rosa); }, UiPage::Foot, down);
    const Key* chosen = pad && up ? picked(all) : nullptr;
    for (const Key& k : all)
        if (targets.pressed() == nameOf(k) || &k == chosen)
            page.piece(k.at.translated(from), PictureKey("keys.lit") << k.label << capitals << k.can, [&](UiPainter& ui) { drawKey(ui, k, from, true, rosa); }, UiPage::Foot, down);
}

QJsonObject UiKeySheet::state() const
{
    if (!art) return QJsonObject{{"open", false}};
    QJsonArray at;
    const std::vector<Key> all = keys();
    for (const Key& k : all)
    {
        const QRectF r = targets.rect(nameOf(k));
        at.append(QJsonObject{{"key", k.label}, {"r", QJsonArray{r.x(), r.y(), r.width(), r.height()}}, {"can", k.can}});
    }
    const Key* now = pad ? picked(all) : nullptr;
    return QJsonObject{{"open", up}, {"up", slide.value(host.clock().nowMs())}, {"capitals", capitals}, {"page", shown},
                       {"text", up ? field.text() : last.text}, {"picked", now ? now->label : QString()}, {"keys", at}};
}
