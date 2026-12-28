#include "TeamPreviewLook.h"

#include <algorithm>

#include "UiColours.h"
#include "UiShape.h"
#include "UiText.h"

// What only this page has; the rest are the Leader's (LeaderStage::Look)
namespace PreviewColours
{
constexpr QRgb Black = 0xFF000000, LineLight = 0xFF70A8FF, LineDark = 0xFFFF7098, Shade = 0x80000000;
constexpr UiInk Yours = {0xFFC0DCFF, 0xFF101830}, White = {0xFFF8F8F8, 0xFF202020}, NoItem = {0xFFD0D0D8, 0xFF202020}, Fainted = {0xFFFF98B8, 0xFF401020},
                Male = {0xFF70B8FF, 0xFF102040}, Female = {0xFFFF90B0, 0xFF401020}, Waiting = {0xFFA0A0A8, 0xFF181818}, Go = {0xFFF8F8F8, 0xFF103000};
// a plate: its rim, its upper half, its lower half
struct Plate { QRgb rim, upper, lower; };
constexpr Plate Gold = {0xFFF8E090, 0xFFC08810, 0xFF8A5C08}, Off = {0xFF8A8A98, 0xFF34343E, 0xFF24242C}, Grey = {0xFFA8A8B0, 0xFF585860, 0xFF404048},
                Counting = {0xFF50505A, 0xFF24242A, 0xFF1C1C22}, Green = {0xFFC0F8A0, 0xFF48B020, 0xFF287808};
constexpr QRgb LeadTag = 0xFF7A5000;
constexpr Plate Picked(bool rosa)
{
    const UiColours::Octagon o = UiColours::OctagonOf(UiState::Picked, rosa);
    return {o.layers[1], o.layers[2], o.layers[3]};
}
}

namespace TeamPreviewLook
{
namespace
{
using namespace PreviewColours;
constexpr int Dot = 3, Icon = 32, Portrait = 128, PortraitSeen = 124;   // (the eight Leaders' art lies in these columns, but for one dot)
constexpr int WidePhone = 696;   // the window on a phone that has the room (most have), else 620

constexpr QRect Dots(int x, int y, int w, int h) { return QRect(x * Dot, y * Dot, w * Dot, h * Dot); }

QRgb Dark(QRgb c, double by) { return qRgb(int(qRed(c) * by), int(qGreen(c) * by), int(qBlue(c) * by)); }

void Draw(UiPainter& ui, const UiShape& s, QRgb upper, QRgb lower)
{
    for (int y = 0; y < s.high(); y++)
        if (s.rows[y].from <= s.rows[y].to) ui.fill(s.dots(s.rows[y].from, y, s.rows[y].to - s.rows[y].from + 1), y * 2 < s.high() ? upper : lower);
}

void Draw(UiPainter& ui, const UiShape& s, const Plate& plate)
{
    Draw(ui, s, Black, Black);
    Draw(ui, s.smaller(), plate.rim, plate.rim);
    Draw(ui, s.smaller().smaller(), plate.upper, plate.lower);
}

UiShape Card(const QRect& r) { return UiShape::Stepped(r, Dot, 6); }

void Window(UiPainter& ui, const QRect& r, const LeaderStage::Look& look)
{
    ui.fill(r, Black);
    const QRect line = r.adjusted(Dot, Dot, -Dot, -Dot);
    ui.fill(line, LineDark);
    ui.fill(QRect(line.x(), line.y(), line.width() - Dot, line.height() - Dot), LineLight);
    ui.fill(line.adjusted(Dot, Dot, -Dot, -Dot), Black);
    const QRect in = line.adjusted(2 * Dot, 2 * Dot, -2 * Dot, -2 * Dot), band(in.x(), in.y(), in.width(), 21 * Dot);
    const QRgb thread = Dark(look.window(), 0.47);
    ui.fill(in, UiGround{Dark(look.window(), 0.34), {{8, 2, thread, false}, {8, 2, thread, true}}});
    ui.fill(QRect(band.x(), band.y(), band.width(), 11 * Dot), look.window());
    ui.fill(QRect(band.x(), band.y() + 11 * Dot, band.width(), 10 * Dot), Dark(look.window(), 0.72));
    ui.fill(QRect(band.x(), band.y() + band.height(), band.width(), Dot), Black);
}

// "Lv50 ♀" at the left of `r` or in its middle: three dots between, less than the font's space
void Level(UiPainter& ui, QRect r, const Mon& m, UiInk ink, UiPainter::Align align)
{
    const QString level = QString("Lv%1").arg(m.level), sign = m.gender > 1 ? QString() : QString::fromUtf8(m.gender ? "♀" : "♂");
    const int wide = ui.width(level) + (sign.isEmpty() ? 0 : 3 * Dot + ui.width(sign));
    if (align == UiPainter::Centre) r.setLeft(r.x() + (r.width() - wide) / 2 / Dot * Dot);
    r.setLeft(r.x() + ui.text(r, level, ink) + 3 * Dot);
    if (!sign.isEmpty()) ui.text(r, sign, m.gender ? Female : Male);
}

QRect Row(const QRect& card, int y) { return QRect(card.x() + 3 * Dot, card.y() + y * Dot, card.width() - 6 * Dot, UiText::High(UiType::Body)); }

// A small sign with a black edge
void Tag(UiPainter& ui, const QRect& r, const QString& word, QRgb colour, UiType type)
{
    ui.fill(r, Black);
    ui.fill(r.adjusted(Dot, Dot, -Dot, -Dot), colour);
    ui.text(r, word, White, type, UiPainter::Centre);
}

void Theirs(UiPainter& ui, const QRect& r, const Mon& m, const LeaderStage::Look& look)
{
    Draw(ui, Card(r), Plate{look.rim, look.upper, look.lower});
    ui.text(Row(r, 2), m.name, m.egg ? Fainted : White, UiType::Body, UiPainter::Centre);
    const int middle = r.x() + r.width() / 2;
    ui.picture(QPoint(middle - (m.egg ? Icon / 2 : 36) * Dot, r.y() + r.height() - (Icon + 1) * Dot), Dot, m.icon, QRect(0, 0, Icon, Icon));
    if (m.egg) return;
    Level(ui, QRect(middle, r.y() + r.height() - 21 * Dot, r.width() / 2 - 2 * Dot, UiText::High(UiType::Body)), m, {look.level, White.shadow}, UiPainter::Left);
}

// side: a phone's, its LEAD as large as its number, the icon out of its way
void OurCard(UiPainter& ui, const QRect& r, const Mon& m, bool rosa, bool side)
{
    const Plate plate = m.lead ? Gold : m.order ? Picked(rosa) : Off;
    Draw(ui, Card(r), plate);
    ui.picture(QPoint(r.x() + r.width() / 2 - (side && m.lead ? 7 : 16) * Dot, r.y() - 2 * Dot), Dot, m.icon, QRect(0, 0, Icon, Icon));
    if (m.egg)
    {
        ui.text(Row(r, 28), m.name, Fainted, UiType::Body, UiPainter::Centre);
        Draw(ui, Card(r), Shade, Shade);
        return;
    }
    if (m.order)
    {
        const QString number = QString::number(m.order);
        Tag(ui, QRect(r.x() + r.width() - 19 * Dot, r.y() + 4 * Dot, 15 * Dot, 16 * Dot), number, m.lead ? LeadTag : plate.lower, UiType::Body);
    }
    if (m.lead)
    {
        const QSize size = side ? QSize(35 * Dot, 16 * Dot) : QSize(24 * Dot, 11 * Dot);
        Tag(ui, QRect(QPoint(r.x() + 4 * Dot, r.y() + 4 * Dot), size), "LEAD", LeadTag, side ? UiType::Body : UiType::Note);
    }
    ui.text(Row(r, 28), UiLine{{m.name, White, m.nicknamed}}, UiType::Body, UiPainter::Centre);
    Level(ui, Row(r, 41), m, White, UiPainter::Centre);
    ui.text(Row(r, 54), m.item, m.held ? White : NoItem, UiType::Body, UiPainter::Centre);
    ui.bar(QRect(r.x() + 7 * Dot, r.y() + 69 * Dot, r.width() - 14 * Dot, 6 * Dot), m.hp, m.most, UiColours::Edged(UiColours::Hp(m.hp, m.most)));
    if (m.hp > 0) ui.text(Row(r, 75), QString("%1/%2").arg(m.hp).arg(m.most), White, UiType::Body, UiPainter::Centre);
    else ui.text(Row(r, 75), "Fainted", Fainted, UiType::Body, UiPainter::Centre);
    const int signs = m.types[1].isNull() ? 1 : 2, wide = (signs * 32 + (signs - 1) * 4) * Dot;
    for (int n = 0; n < signs; n++)
        ui.picture(QPoint(r.x() + (r.width() - wide) / 2 / Dot * Dot + n * 36 * Dot, r.y() + r.height() - 18 * Dot), Dot, m.types[n], QRect(0, 0, 32, 16));
    if (m.faded) Draw(ui, Card(r), Shade, Shade);
}

void Press(UiPainter& ui, const QRect& r, const QString& words, const Plate& plate, UiInk ink, int point)
{
    Draw(ui, UiShape::Pointed(r, Dot, point, point), plate);
    ui.text(r, words, ink, UiType::Body, UiPainter::Centre);
}

// Four corners round a control, in the player's colour, edged black
void Corners(UiPainter& ui, const QRect& control, QRgb colour)
{
    auto corners = [&](const QRect& r, int arm, int thick, QRgb c) {
        for (int right = 0; right < 2; right++)
            for (int foot = 0; foot < 2; foot++)
            {
                const auto at = [&](int w, int h) {
                    return QRect(right ? r.x() + r.width() - w * Dot : r.x(), foot ? r.y() + r.height() - h * Dot : r.y(), w * Dot, h * Dot);
                };
                ui.fill(at(arm, thick), c);
                ui.fill(at(thick, arm), c);
            }
    };
    corners(control.adjusted(-4 * Dot, -4 * Dot, 4 * Dot, 4 * Dot), 9, 4, Black);
    corners(control.adjusted(-3 * Dot, -3 * Dot, 3 * Dot, 3 * Dot), 7, 2, colour);
}

// The part of a picture with something on it
QRect Drawn(const QImage& img)
{
    QRect r;
    for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++)
            if (qAlpha(img.pixel(x, y))) r |= QRect(x, y, 1, 1);
    return r;
}
}

Layout LayoutOf(const UiPage& page)
{
    // (in the game's pixels, from the window's corner)
    const bool phone = page.onPhone(), large = page.all().width() >= WidePhone * Dot;
    const int wide = !phone ? 592 : large ? WidePhone : 620, high = phone ? 215 : 243, card = !phone ? 92 : large ? 93 : 84, gap = large ? 4 : 3;
    const int theirHigh = phone ? 46 : 42, ourHigh = 107, first = 38, second = first + theirHigh + 15;
    // (a phone's clear area has its own edge at the foot; a wide window's grid starts left of 0)
    const int left = (PixelCanvas::Wide / Dot - wide) / 2, top = PixelCanvas::High / Dot - (phone ? 0 : 9) - high;
    const auto at = [&](int x, int y, int w, int h) { return Dots(left + x, top + y, w, h); };
    Layout l;
    l.window = at(0, 0, wide, high);
    for (int i = 0; i < 6; i++)
    {
        const int x = 9 + (phone ? i * (card + gap) : (i * (wide - 18 - card) + 2) / 5);
        l.theirs[i] = at(x, first, card, theirHigh);
        l.ours[i] = at(x, second, card, ourHigh);
    }
    l.theirHeading = at(10, first - 14, 200, 15);
    l.ourHeading = at(10, second - 14, 200, 15);
    l.badgeMiddle = 13;
    l.side = phone;
    if (phone)
    {
        const int x = 9 + 6 * (card + gap) + 3, w = wide - x - 9;
        l.autoPick = at(x, second, w, 49);
        l.battle = at(x, second + ourHigh - 49, w, 49);
        l.portrait = at(wide - 4 - PortraitSeen, first + theirHigh - 61, PortraitSeen, 64);   // (its left end behind the sixth card)
    }
    else
    {
        l.autoPick = at(9, second + ourHigh + 5, 92, 26);
        l.battle = at(wide - 9 - 162, second + ourHigh + 5, 162, 26);
        l.portrait = at(wide - 2 - PortraitSeen, 22 - 64, PortraitSeen, 64);
    }
    return l;
}

namespace
{
void Piece(UiPage& page, const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw, QPointF shift = {}, UiPlace place = UiPage::Foot)
{
    page.piece(r, key, [&](UiPainter& ui) { UiPainter dots = ui.at(Dot); draw(dots); }, place, shift);
}

void TheirPiece(UiPage& page, const Layout& l, const View& v, size_t i, QPointF shift = {})
{
    const Mon& m = v.theirs[i];
    Piece(page, l.theirs[i], PictureKey("preview.their") << v.look->lower << m.egg << m.species << m.name << m.level << m.gender, [&](UiPainter& ui) { Theirs(ui, l.theirs[i], m, *v.look); }, shift);
}

void OurPiece(UiPage& page, const Layout& l, const View& v, size_t i, QPointF shift = {})
{
    const Mon& m = v.ours[i];
    // (the icon stands two rows over its card)
    Piece(page, l.ours[i].adjusted(0, -2 * Dot, 0, 0), PictureKey("preview.our") << l.side << m.egg << m.held << m.species << m.name << m.level << m.gender << m.item << m.hp << m.most << m.order << m.lead << m.faded,
          [&](UiPainter& ui) { OurCard(ui, l.ours[i], m, v.rosa, l.side); }, shift);
}

void CursorPiece(UiPage& page, const QRect& on, const PictureKey& key, bool rosa, UiPlace place = UiPage::Foot, QPointF shift = {})
{
    Piece(page, on.adjusted(-4 * Dot, -4 * Dot, 4 * Dot, 4 * Dot), key, [&](UiPainter& ui) { Corners(ui, on, Picked(rosa).upper); }, shift, place);
}
}

void Ground(UiPage& page, const View& v)
{
    page.back(Dark(v.look->window(), 0.2));
    for (int y = 0; y < PixelCanvas::High; y += 72) page.band(y, 36, Dark(v.look->window(), 0.26), UiPage::Foot);
}

void Paint(UiPage& page, const RomArt& art, const View& v)
{
    const Layout l = LayoutOf(page);
    const LeaderStage::Look& look = *v.look;
    const QPointF shift(0, v.away * (l.window.height() + 64 * Dot + 60));
    const auto piece = [&](const QRect& r, const PictureKey& key, const std::function<void(UiPainter&)>& draw) {
        Piece(page, r, key, draw, shift);
    };

    piece(l.window, PictureKey("preview.window") << look.window() << look.badge << l.side << l.window.width() << v.title << v.headline, [&](UiPainter& ui) {
        Window(ui, l.window, look);
        const QRect band(l.window.x() + 10 * Dot, l.window.y() + 5 * Dot, 128 * Dot, UiText::High(UiType::Body));
        const int wide = ui.text(band, UiLine{{v.title, look.name, v.theirTitle}});
        if (look.badge >= 0)
        {
            const QImage badge = art.part(qPrintable(QString("badge.%1").arg(look.badge)));
            const QRect on = Drawn(badge);
            ui.picture(QPoint(band.x() + wide + 5 * Dot, l.window.y() + l.badgeMiddle * Dot - on.height() / 2), 1, badge, on);
        }
        ui.text(QRect(band.x() + 132 * Dot, band.y(), 200 * Dot, band.height()), v.headline, UiInk{White.letter, look.name.shadow});
        ui.text(l.theirHeading, "THEIR TEAM", look.heading);
        ui.text(l.ourHeading, "YOUR TEAM", Yours);
    });
    if (look.portrait)
        piece(l.portrait, PictureKey("preview.portrait") << look.badge, [&](UiPainter& ui) {
            ui.picture(l.portrait.topLeft(), Dot, art.part(look.portrait), QRect((Portrait - PortraitSeen) / 2, 0, PortraitSeen, 64));
        });
    for (size_t i = 0; i < v.theirs.size() && i < 6; i++) TheirPiece(page, l, v, i, shift);
    for (size_t i = 0; i < v.ours.size() && i < 6; i++) OurPiece(page, l, v, i, shift);
    const bool sent = v.button == Button::Sent;
    piece(l.autoPick, PictureKey("preview.auto") << sent, [&](UiPainter& ui) { Press(ui, l.autoPick, "Auto-pick", sent ? Counting : Grey, sent ? Waiting : White, 6); });
    piece(l.battle, PictureKey("preview.battle") << v.button << v.buttonText, [&](UiPainter& ui) {
        const bool go = v.button == Button::Battle;
        Press(ui, l.battle, v.buttonText, go ? Green : Counting, go ? Go : Waiting, 8);
    });
    if (v.types >= 0 && v.types < int(v.theirs.size()))
    {
        const Mon& m = v.theirs[size_t(v.types)];
        const QRect card = l.theirs[size_t(v.types)], box(card.x() + (card.width() - 78 * Dot) / 2 / Dot * Dot, card.y() + card.height() - 5 * Dot, 78 * Dot, 26 * Dot);
        piece(box, PictureKey("preview.types") << m.species, [&](UiPainter& ui) {
            Draw(ui, UiShape::Stepped(box, Dot, 4), Off);
            const int signs = m.types[1].isNull() ? 1 : 2;
            for (int n = 0; n < signs; n++) ui.picture(QPoint(box.x() + (signs == 1 ? 23 : 5 + 36 * n) * Dot, box.y() + 5 * Dot), Dot, m.types[size_t(n)], QRect(0, 0, 32, 16));
        });
    }
    if (v.cursor >= 0) CursorPiece(page, l.control(v.cursor), PictureKey("preview.cursor") << v.cursor, v.rosa, UiPage::Foot, shift);
}

LessonButtons PaintLesson(UiPage& page, const RomArt& art, const View& v, const Lesson& lesson)
{
    const Layout l = LayoutOf(page);
    const LeaderStage::Look& look = *v.look;
    const bool asks = !lesson.step;
    // (in the game's pixels) under the band 26 rows in; a line of words every 13; a phone's buttons for a finger
    constexpr int Line = 13, Skip = 56, Next = 128, Ask = 372, Edge = 12, Gap = 8;
    const int high = page.onPhone() ? 30 : 26, words = asks ? Ask - 2 * Edge : l.window.width() / Dot - 2 * Edge - Skip - Next - 2 * Gap;
    const int lines = int(UiText::Wrap(art, lesson.body, words * Dot, UiType::Body).size());

    page.back(UiColours::Shade);
    QRect box, left, right, title, body, small;
    UiPlace place = UiPage::Foot;
    if (asks)
    {
        const int all = 26 + 5 + 18 + lines * Line + 8 + high + 6 + Line + 10;
        box = QRect((PixelCanvas::Wide / Dot - Ask) / 2 * Dot, (page.high() / Dot - all) / 2 * Dot, Ask * Dot, all * Dot);
        place = UiPage::Top;   // (the middle of the rows this page has, counted from its top)
        const auto at = [&](int x, int y, int w, int h) { return Dots(x, y, w, h).translated(box.topLeft()); };
        const int each = (words - Gap) / 2, buttons = 26 + 5 + 18 + lines * Line + 8;
        title = at(Edge, 31, words, 15);
        body = at(Edge, 49, words, lines * Line + 2);
        left = at(Edge, buttons, each, high);
        right = at(Edge + each + Gap, buttons, each, high);
        small = at(Edge, buttons + high + 6, words, 15);
    }
    else
    {
        const int all = 26 + 6 + high + 10;
        box = QRect(l.window.x(), l.window.y() - (6 + all) * Dot, l.window.width(), all * Dot);
        const auto at = [&](int x, int y, int w, int h) { return Dots(x, y, w, h).translated(box.topLeft()); };
        const int end = box.width() / Dot - Edge;
        body = at(Edge, 26 + 6 + (high - lines * Line) / 2, words, lines * Line + 2);
        left = at(end - Next - Gap - Skip, 32, Skip, high);
        right = at(end - Next, 32, Next, high);
        // what it is about, as bright as before
        for (size_t i = 0; lesson.step == 1 && i < v.theirs.size() && i < 6; i++) TheirPiece(page, l, v, i);
        for (size_t i = 0; lesson.step > 1 && i < v.ours.size() && i < 6; i++)
            if (lesson.step == 2 || (lesson.step == 3 ? v.ours[i].lead : v.ours[i].order && !v.ours[i].lead)) OurPiece(page, l, v, i);
    }
    Piece(page, box, PictureKey("preview.lesson") << look.window() << lesson.step << lesson.title << lesson.body << lesson.left << lesson.right << box.width() << high, [&](UiPainter& ui) {
        Window(ui, box, look);
        const QRect band(box.x() + 10 * Dot, box.y() + 5 * Dot, box.width() - 20 * Dot, UiText::High(UiType::Body));
        if (asks)
        {
            ui.text(band, "BEFORE YOU PICK", look.name);
            ui.text(title, lesson.title, look.heading);
            ui.text(small, lesson.small, NoItem);
        }
        else ui.text(band, UiLine{{QString("%1 / %2   ").arg(lesson.step).arg(lesson.steps), look.name}, {lesson.title, UiInk{White.letter, look.name.shadow}}});
        ui.paragraph(body, lesson.body, White, UiType::Body, Line * Dot - UiText::High(UiType::Body));
        Press(ui, left, lesson.left, Grey, White, 6);
        Press(ui, right, lesson.right, Green, Go, 6);
    }, {}, place);
    if (lesson.picked >= 0) CursorPiece(page, lesson.picked ? right : left, PictureKey("preview.lesson.cursor") << lesson.step << lesson.picked, v.rosa, place);
    return {page.toWindow(left, place), page.toWindow(right, place)};
}
}
