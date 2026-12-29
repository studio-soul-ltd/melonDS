#include "SlidingKeys.h"

#include <algorithm>
#include <array>
#include <cstdlib>

#include <QJsonArray>

#include "GameData.h"
#include "NameSigns.h"
#include "UiKeys.h"

namespace
{
// ---- where things are (the approved picture: ten keys across), grid pixels -----------------------
using UiKeys::Dot;
constexpr int Left = 44, Step = 184, RowStep = 128, KeyHigh = 120, Gap = 8;
constexpr int KeysTop = 24, KeysHigh = 552, BandHigh = 136;
constexpr QRect Ask(48, 18, 1180, 30), KeepAt(1268, 30, 296, 76), GoAt(1580, 30, 296, 76);   // a question's, from the band's top
constexpr QPoint LettersAt(44, 54);
constexpr qreal PerSecond = 1000.0 / 180;              // it slides for 180 ms

// A page: three rows of signs, the last one between the function keys at its ends; and what those at the left are
struct Page { QString rows[3]; };
const Page LetterPage = {{"qwertyuiop", "asdfghjkl'", "zxcvbnm"}}, SignPage = {{"1234567890", "-_/:;()&@\"", QStringLiteral("!?+=#%\u2642\u2640")}};
// a name's: every sign the game's own name keyboard has (NameSigns.h; its codes)
const Page NameSignPage = {{"1234567890", QStringLiteral("-/:;()!?\u201C\u201D"), QStringLiteral("+=#%*\u246D\u246E")}},
           NamePicturePage = {{QString::fromUtf16(NameSigns::Pictures.substr(0, 10).data(), 10), QString::fromUtf16(NameSigns::Pictures.substr(10, 10).data(), 10),
                               QString::fromUtf16(NameSigns::Pictures.substr(20).data(), 2) + QStringLiteral("\u2018~\uFF65\u246C")}};
const QString LettersLabel = "ABC", SignsLabel = "#+=", PicturesLabel = QStringLiteral("\u2473\u2479");   // (a star, a note)
}

void SlidingKeys::open(const RomArt& parts, Field f)
{
    art = &parts;
    field = std::move(f);
    up = true;
    shown = field.letters == Letters::Address ? Signs : Alphabet;
    capitals = field.letters == Letters::Code || startsName();
    cursor.start(owner.pad());
    last = {};
    targets.lost();
    targets.slides = true;
    slide.aim(1, PerSecond, owner.now());
    owner.changed();
}

void SlidingKeys::close()
{
    if (!up) return;
    up = false;
    leaving = true;
    // (whoever asked may be gone already, or go while it still slides down)
    field.text = nullptr; field.type = nullptr; field.erase = nullptr; field.done = nullptr; field.may = nullptr;
    if (field.asks) field.asks->words = nullptr, field.asks->ready = nullptr, field.asks->answer = nullptr;
    targets.lost();
    slide.aim(0, PerSecond, owner.now());
    owner.changed();
}

void SlidingKeys::leave()
{
    const auto asks = field.asks;
    close();
    if (asks) asks->answer(false);
}

// ---- the keys ------------------------------------------------------------------------------------

bool SlidingKeys::Field::takes(QChar sign, const QString& now) const
{
    if (full(now)) return false;
    if (letters == Letters::Name && !NameSigns::Has(sign.unicode())) return false;
    return !may || may(sign);
}

std::vector<SlidingKeys::Key> SlidingKeys::keys() const
{
    if (!up) return last.keys;
    std::vector<Key> all;
    // from: in key widths; wide: how many it takes
    auto add = [&](Key::What what, const QString& label, int row, qreal from, qreal wide, int shows = Alphabet) {
        const int x = Left + qRound(from * Step), end = Left + qRound((from + wide) * Step) - Gap;
        const bool can = what == Key::Sign ? takes(label[0]) : what != Key::Space || takes(' ');
        all.push_back({what, label, QRect(x, row * RowStep, end - x, KeyHigh), shows, can});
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
    if (ok) add(Key::Ok, field.okLabel(field.text()), 3, 7.5, 2.5);
    if (field.asks)
    {
        const QPoint band(0, -BandHigh - KeysTop);
        all.push_back({Key::Keep, field.asks->keep, KeepAt.translated(band)});
        all.push_back({Key::Go, field.asks->go, GoAt.translated(band), Alphabet, field.asks->ready()});
    }
    return all;
}

QString SlidingKeys::nameOf(const Key& k) { return "keys." + k.label; }

namespace
{
template <typename Key> std::vector<QRect> Places(const std::vector<Key>& keys)
{
    std::vector<QRect> all;
    for (const Key& k : keys) all.push_back(k.at);
    return all;
}
}

const SlidingKeys::Key* SlidingKeys::picked(const std::vector<Key>& all) const
{
    const int i = cursor.picked(Places(all));
    return i < 0 ? nullptr : &all[i];
}

// (each of the field's functions may close the sheet, or open it for the next field: a copy runs, close() drops the field's)
void SlidingKeys::type(QChar sign)
{
    if (!up) return;                                   // (a letter before it, of the same key, closed it)
    if (field.letters == Letters::Name) sign = GameData::GlyphCode(sign.unicode());
    if (!takes(sign)) return;
    if (field.letters == Letters::Name) capitals = false;   // (a name's first letter)
    const auto type = field.type;
    type(QString(sign));
}

void SlidingKeys::erase()
{
    const auto erase = field.erase;
    erase();
    if (up && startsName()) capitals = true;
}

void SlidingKeys::use(const Key& k)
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
    {
        const auto done = field.done;
        close();
        done();
        return;
    }
    case Key::Keep: leave(); return;
    case Key::Go:
        const auto asks = field.asks;
        close();
        asks->answer(true);
        return;
    }
    owner.changed();
}

void SlidingKeys::use(Key::What what)
{
    for (const Key& k : keys())
        if (k.what == what) return use(k);
}

void SlidingKeys::toOkWhenFull()
{
    if (!up || !field.full(field.text())) return;
    for (const Key& k : keys())
        if (k.what == Key::Ok) cursor.put(k.at);
}

// ---- input ---------------------------------------------------------------------------------------

bool SlidingKeys::buttons(const AppButtons& b)
{
    if (!up)   // (what closed it is still down: to the page behind it would be a press of its own)
    {
        leaving = leaving && b.held;
        return leaving;
    }
    const melonDS::u32 go = cursor.heard(b), ways = go & (DsButton::Up | DsButton::Down | DsButton::Left | DsButton::Right);
    if (ways) { cursor.move(Places(keys()), ways); owner.changed(); }
    if (b.pressed & DsButton::A)
    {
        const std::vector<Key> all = keys();
        const Key* k = picked(all);
        if (!cursor.shown()) { cursor.move(Places(all), 0); owner.changed(); }
        else if (k)
        {
            use(*k);
            if (k->what == Key::Sign || k->what == Key::Space) toOkWhenFull();
        }
    }
    else if (go & DsButton::B)
    {
        if (!field.text().isEmpty()) use(Key::Erase);
        else if (b.pressed & DsButton::B && !field.stays) leave();
    }
    else if (b.pressed & DsButton::L) use(Key::Shift);
    else if (b.pressed & DsButton::R)
    {
        shown = (shown + 1) % (field.letters == Letters::Name ? 3 : 2);
        owner.changed();
    }
    else if (b.pressed & DsButton::Start) use(field.asks ? Key::Go : Key::Ok);
    return true;
}

bool SlidingKeys::press(QPoint at)
{
    if (!up) return false;
    cursor.hide();
    targets.press(at);
    if (targets.pressed().isEmpty() && at.y() < covered.top() && !field.stays) leave();
    owner.changed();
    return true;
}

void SlidingKeys::drag(QPoint at)
{
    const QString was = targets.pressed();
    targets.drag(at);
    if (targets.pressed() != was) owner.changed();
}

void SlidingKeys::release(QPoint at, bool lost)
{
    if (!up) return;
    const QString tapped = lost ? QString() : targets.lift(at);
    targets.lost();
    owner.changed();
    for (const Key& k : keys())
        if (nameOf(k) == tapped) return use(k);
}

bool SlidingKeys::key(int qtKey, const QString& text)
{
    if (!up) return false;
    if ((qtKey == Qt::Key_Escape || qtKey == Qt::Key_Back) && !field.stays) leave();   // (a phone's Back)
    else if (qtKey == Qt::Key_Backspace) erase();
    else if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) use(field.asks ? Key::Go : Key::Ok);
    else if (!text.isEmpty() && text[0].isPrint())
        for (QChar c : field.letters == Letters::Code ? text.toUpper() : text) type(c);
    else return false;                                 // (F12, an arrow the player walks with)
    if (field.asks) cursor.hide();                     // (what Enter gives is lit then)
    owner.changed();
    return true;
}

// ---- its picture ---------------------------------------------------------------------------------

void SlidingKeys::drawKey(UiPainter& ui, const Key& k, QPoint from, bool lit, bool rosa) const
{
    const QRect r = k.at.translated(from);
    UiKeys::Draw(ui, r, k.label, k.what == Key::Sign ? UiKeys::Kind::Sign : UiKeys::Kind::Word, {k.can, lit, k.what == Key::Shift && capitals}, rosa);
    if (k.what == Key::Ok) UiKeys::Enter(ui, QPoint(r.x() + r.width() - 88, r.y() + 46));
}

void SlidingKeys::drawQuestion(UiPainter& ui, int top, const UiLine& words, const QString& text, const std::vector<Key>& all, const Key* chosen) const
{
    ui.text(Ask.translated(0, top), words, UiType::Note);
    UiKeys::Letters(ui, LettersAt + QPoint(0, top), text, field.most);
    for (const Key& k : all)
    {
        if (!k.answers()) continue;
        const bool on = lit(k, chosen);
        // (what can't be undone is lit as soon as it can be given, but for a controller on another key)
        const UiState state = k.what == Key::Keep ? (on ? UiState::Picked : UiState::Plain)
                            : !k.can ? (on ? UiState::LockedPicked : UiState::Locked)
                            : on || !chosen ? UiState::WarnPicked : UiState::Warn;
        ui.pill((k.what == Key::Keep ? KeepAt : GoAt).translated(0, top), k.label, state);
    }
}

void SlidingKeys::paint(QPainter& p, const UiRoom& room, QSizeF window, bool players, bool keep)
{
    if (!art) return;
    const bool rosa = field.rosa.value_or(players), band = !field.label.isEmpty() || field.asks;
    const std::vector<Key> all = keys();
    const QString text = up ? field.text() : last.text;
    const UiLine words = !field.asks ? UiLine() : up ? field.asks->words() : last.words;
    if (keep) last = {text, words, all};
    UiPage page(p, room, *art, rosa, targets, keep);
    const int high = KeysHigh + (band ? BandHigh : 0), top = PixelCanvas::High - high, keysTop = PixelCanvas::High - KeysHigh + KeysTop;

    // behind the keys, to the window's edges; down = out of the window, past what a phone keeps free below
    const QRectF there = page.toWindow(QRect(0, top, PixelCanvas::Wide, high), UiPage::Foot);
    const QPointF down(0, (1 - slide.paint(owner.now(), keep)) * (window.height() - there.top()) / page.unit());
    const QRectF at = there.translated(0, down.y() * page.unit());
    p.fillRect(QRectF(0, at.top(), window.width(), window.height() - at.top()), QColor::fromRgba(KeyColours::Behind));
    auto line = [&](int y, QRgb colour) { p.fillRect(QRectF(0, at.top() + y * page.unit(), window.width(), Dot * page.unit()), QColor::fromRgba(colour)); };
    line(0, UiColours::Black);
    line(Dot, KeyColours::Top);
    if (band) line(BandHigh - Dot, KeyColours::Band);
    if (keep) covered = at;

    const Key* chosen = cursor.shown() && up ? picked(all) : nullptr;
    if (field.asks)
    {
        PictureKey key("keys.asks");
        key << text << field.most << (chosen != nullptr);
        for (const UiRun& run : words) key << run.words;
        for (const Key& k : all) if (k.answers()) key << k.label << k.can << lit(k, chosen);
        page.piece(QRect(LettersAt.x(), top + 2 * Dot, GoAt.right() + 1 - LettersAt.x(), BandHigh - 3 * Dot), key, [&](UiPainter& ui) { drawQuestion(ui, top, words, text, all, chosen); }, UiPage::Foot, down);
    }
    else if (band)
    {
        const QRect r(Left, top + 2 * Dot, PixelCanvas::Wide - 2 * Left, BandHigh - 3 * Dot);
        page.piece(r, PictureKey("keys.band") << field.label << text, [&](UiPainter& ui) {
            const int from = ui.text(r, field.label, KeyColours::Word) + 32;
            const QRect rest = r.adjusted(from, 0, -14 * Dot, 0);
            QString end = text;   // (a long one: its end, where the next letter goes)
            for (int cut = 1; ui.width(end, UiType::Large) > rest.width() && cut < text.size(); cut++) end = QStringLiteral("\u2026") + text.mid(cut);
            ui.text(rest, UiLine{{end, KeyColours::Letter, true}}, UiType::Large);
            ui.fill(QRect(rest.x() + ui.width(end, UiType::Large) + Dot, r.y() + 88, 12 * Dot, Dot), KeyColours::Top);
        }, UiPage::Foot, down);
    }

    // the keys are one piece, one that is lit lies over it: so the sheet keeps two or three, not thirty
    const QPoint from(0, keysTop);
    QRect area;
    PictureKey key("keys");
    key << capitals;
    for (const Key& k : all)
    {
        if (!k.answers())
        {
            area |= k.at.translated(from);
            key << k.label << k.can;
        }
        // (felt to halfway to the next one)
        page.touch(nameOf(k), k.at.translated(from).adjusted(-Gap / 2, -Gap / 2, Gap / 2, Gap / 2), UiPage::Foot, down);
    }
    page.piece(area, key, [&](UiPainter& ui) { for (const Key& k : all) if (!k.answers()) drawKey(ui, k, from, false, rosa); }, UiPage::Foot, down);
    for (const Key& k : all)
        if (!k.answers() && lit(k, chosen))
            page.piece(k.at.translated(from), PictureKey("keys.lit") << k.label << capitals << k.can, [&](UiPainter& ui) { drawKey(ui, k, from, true, rosa); }, UiPage::Foot, down);
}

QJsonObject SlidingKeys::state() const
{
    if (!art) return QJsonObject{{"open", false}};
    QJsonArray at;
    const std::vector<Key> all = keys();
    for (const Key& k : all)
    {
        const QRectF r = targets.rect(nameOf(k));
        at.append(QJsonObject{{"key", k.label}, {"r", QJsonArray{r.x(), r.y(), r.width(), r.height()}}, {"can", k.can}});
    }
    const Key* now = cursor.shown() ? picked(all) : nullptr;
    return QJsonObject{{"open", up}, {"up", slide.value(owner.now())}, {"capitals", capitals}, {"page", shown},
                       {"text", up ? field.text() : last.text}, {"picked", now ? now->label : QString()}, {"keys", at}};
}
