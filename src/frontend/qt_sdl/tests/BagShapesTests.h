/*
    Duotone: what the tests of the pages built from BagShapes share (the Bag's, the Shop's; GPL-3.0, same as
    melonDS): items' pictures, the ROM's parts when there is one, the prompts, counting what is checked.
    A test includes it once; it stands in for GameData's own pictures.
*/
#ifndef BAGSHAPESTESTS_H
#define BAGSHAPESTESTS_H

#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>

#include "GameData.h"
#include "MenuBagShapes.h"
#include "MenuPictures.h"
#include "TextAudit.h"
#include "TouchControls.h"
#include "UiPage.h"
#include "UiScroll.h"

bool TouchControls::PhoneLayout() { return false; }   // (UiPrompts asks)

namespace
{
// a picture of the mock-ups', or a plain one of ours: a colour for each name, so another one looks different
QImage fromMockups(const QString& name, QSize size)
{
    static std::map<QString, QImage> kept;   // (one picture has one cacheKey, as GameData's)
    QImage& img = kept[name];
    if (!img.isNull()) return img;
    if (const QString art = qEnvironmentVariable("DUO_MOCKUPS"); !art.isEmpty()) img = QImage(art + "/a-items/" + name + ".png");
    if (!img.isNull()) return img;
    img = QImage(size, QImage::Format_ARGB32);
    img.fill(0);
    QPainter(&img).fillRect(QRect(QPoint(), size).adjusted(4, 4, -4, -4), QColor::fromHsv(qChecksum(name.toUtf8()) % 360, 170, 230));
    return img;
}
[[maybe_unused]] QImage item(int id) { return fromMockups(QString::number(id), QSize(24, 24)); }
}

QImage GameData::TypeIcon(int type) { return fromMockups(QString("type_%1").arg(type), QSize(32, 16)); }
QImage GameData::CategoryIcon(const QString& category) { return fromMockups("cat_" + category, QSize(32, 16)); }

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what.c_str());
}

const RomArt& art()
{
    static const RomArt a(qEnvironmentVariable("DUO_ROM", "/no/such.nds"));
    return a;
}

UiPrompts prompts(const std::vector<UiPrompt>& list)
{
    return UiPrompts([](int action) { return KeyBindings::HintFor(KeyBindings::Bindings::Defaults(), {}, false, action); }, list);
}

// Phones, each with a cutout and round corners or with neither (their clear areas: TouchControls::ContentArea), for a
// page that can be low (UiPage's `low`). larger: it has room for that there
struct Phone { const char* name; QSize pixels; qreal density; QRectF room; bool larger; };
[[maybe_unused]] constexpr int WideRows = 900;   // a page of fewer: a wide phone's. From there up to 1080 more fits, all is only a little larger
[[maybe_unused]] const std::vector<Phone>& phones()
{
    static const std::vector<Phone> all = {{"2340 x 1080", {2340, 1080}, 3, QRectF(54, 17.21, 702.9, 325.58), true},
                                           {"2340 x 1080, no cutout", {2340, 1080}, 3, QRectF(6, 6, 768, 348), true},
                                           {"2390 x 1100", {2390, 1100}, 2.75, QRectF(54, 17.21, 791.99, 365.58), true},
                                           {"3200 x 1440", {3200, 1440}, 4, QRectF(54, 17.21, 722.9, 325.58), true},
                                           {"2520 x 1080", {2520, 1080}, 3, QRectF(54, 17.21, 762.9, 325.58), true},
                                           {"1920 x 1080", {1920, 1080}, 3, QRectF(54, 17.21, 562.9, 325.58), false},
                                           {"a 4:3 tablet", {2048, 1536}, 2, QRectF(54, 17.21, 946.9, 733.58), false},
                                           {"2160 x 1080", {2160, 1080}, 3, QRectF(54, 17.21, 642.9, 325.58), true},
                                           {"nearly the design's rows", {2010, 1080}, 3, QRectF(54, 17.21, 590, 325.58), false},   // (it would gain less than PixelCanvas::LowGain)
                                           {"a little wider than the design", {2075, 1080}, 3, QRectF(54, 17.21, 612, 325.58), true}};
    return all;
}

// A page painted on one of them: `paint` gets its painter and page. approved: not low, as it was before
struct OnPhone { QImage picture; UiTargets targets; int high = 0; qreal kept = 0; };   // kept: of its clear area
template <typename Paint> OnPhone onPhone(const Phone& phone, bool rosa, bool approved, Paint&& paint)
{
    OnPhone d{QImage(phone.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(phone.density);
    d.picture.fill(0xFF4A8A4A);
    MenuPictures::ClearThisThread();
    {
        QPainter p(&d.picture);
        UiPage page(p, UiRoom::Phone(phone.room, approved ? PixelCanvas::High : UiPage::Low), art(), rosa, d.targets, true);
        d.high = page.high();
        paint(p, page);
    }
    d.kept = qreal(MenuPictures::ThisThread().bytes) / (4 * phone.room.width() * phone.room.height() * phone.density * phone.density);
    return d;
}

// What every low page keeps to
[[maybe_unused]] void onThePhone(const Phone& phone, const OnPhone& d, const std::string& where)
{
    check(phone.larger ? d.high < PixelCanvas::High && d.high >= UiPage::Low : d.high == PixelCanvas::High, where + std::to_string(d.high) + " rows");
    check(d.targets.crowded().isEmpty(), where + "too near another: " + d.targets.crowded().join(' ').toStdString());
    check(d.kept <= PixelCanvas::MostCovered, where + std::to_string(d.kept) + " of its clear area is kept");
}

// The lowest letters on a phone: the headings' and UiType::Note's; the small ones at the page's own size can't be read
// there. `paint` as onPhone has it
template <typename Paint> void readable(const Phone& phone, const Paint& paint, const std::string& where)
{
    constexpr qreal Least = 18;
    if (!art().whole()) return;   // (the letters are the ROM's)
    QJsonArray texts, targets;
    qreal unit = 1;
    {
        const TextAudit listening(texts, targets);
        onPhone(phone, false, false, [&](QPainter& p, UiPage& page) { unit = page.unit(); paint(p, page); });
    }
    check(!texts.isEmpty(), where + "it writes something");
    for (const QJsonValue& text : texts)
        if (const qreal high = text["px"].toDouble() / unit; high < Least - 0.1) check(false, where + "too small to read, " + std::to_string(high) + ": " + text["t"].toString().toStdString());
}

// A Bag's or a Shop's page as the screen fills it where the list shows only so many rows: the picked item among them
template <typename View> View inView(View v, int rows)
{
    const int most = rows * BagShapes::Columns;
    while (v.picked >= most)
    {
        v.rows.erase(v.rows.begin(), v.rows.begin() + BagShapes::Columns);
        v.picked -= BagShapes::Columns;
        v.top++;
    }
    if (int(v.rows.size()) > most) v.rows.resize(most);
    return v;
}

// ... and on every phone: all of it in reach and readable, the rows clear of what is under them, the sign where there
// are more. paint: (painter, page, view); places: (page, view); names: what can be tapped
template <typename View, typename Paint, typename PlacesOf, typename Names>
void listsOnPhones(const std::map<std::string, View>& pages, int least, const Paint& paint, const PlacesOf& places, const Names& names, const std::string& file)
{
    for (const Phone& phone : phones())
        for (const auto& one : pages)
        {
            const std::string& what = one.first;
            const View& all = one.second;
            const std::string where = std::string(phone.name) + ", " + what + ": ";
            View v = all;
            int shown = 0;
            bool clear = false, signs = false;
            UiScroll more;
            const auto draw = [&](QPainter& p, UiPage& page) {
                const BagShapes::Places at = places(page, all);
                v = inView(all, at.rows);
                shown = at.rows;
                const int end = at.rowAt((at.rows - 1) * BagShapes::Columns).y() + BagShapes::Places::RowHigh;
                clear = end <= at.box.y() && at.box.y() + at.box.height() <= at.message.y() && at.message.y() + at.message.height() < at.window.y() + at.window.height() && at.rowAt(1).x() + at.rowWide <= at.list.x() + at.list.width();
                paint(p, page, v);
                if (!v.ask) more.paint(page, at.scroll, {qreal(v.all), qreal(at.rows), qreal(v.top)}, 0, true);
                signs = more.state()["shown"].toBool();
            };
            const OnPhone d = onPhone(phone, false, false, draw);
            onThePhone(phone, d, where);
            readable(phone, draw, where);
            check(shown >= least, where + std::to_string(shown) + " rows of the list");
            check(clear, where + "the rows, the box and the foot stand clear of each other");
            check(signs == (!v.ask && v.all > shown), where + "the sign is there when there is more, and only then");
            for (const QString& name : names(v))
            {
                const QRectF r = d.targets.rect(name);
                check(!r.isEmpty() && phone.room.adjusted(-0.1, -0.1, 0.1, 0.1).contains(r) && d.targets.at(r.center()) == name, where + name.toStdString());
            }
            if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty() && (&phone == &phones()[0] || &phone == &phones()[4]))
                check(d.picture.save(dir + "/" + QString::fromStdString(file + "-phone-" + what).replace(' ', '-') + (&phone == &phones()[0] ? ".png" : "-low.png")), where + "saved");
        }
}

QRect changed(const QImage& a, const QImage& b)
{
    QRect r;
    for (int y = 0; y < a.height(); y++)
        for (int x = 0; x < a.width(); x++)
            if (a.pixel(x, y) != b.pixel(x, y)) r |= QRect(x, y, 1, 1);
    return r;
}

// `draw`, on a thread that keeps nothing yet: how many pieces it keeps, and how much of the window they cover
void piecesOf(const std::string& what, const std::function<void()>& draw)
{
    MenuPictures::ClearThisThread();
    draw();
    const MenuPictures::Counts c = MenuPictures::ThisThread();
    const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
    check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, what + ": " + std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
    printf("%s: %d pieces cover %.2f screens\n", what.c_str(), c.kept, screens);
}

// Whatever a page says shows, each by itself (a key that forgot one would show the old picture). picture: the page painted
template <typename View> struct FactOf { const char* what; std::function<void(View&)> change; bool game = false; };   // game: only with the ROM's letters and parts
template <typename View, typename Picture> void eachShows(const View& v, const std::vector<FactOf<View>>& facts, const std::string& where, const Picture& picture)
{
    const QImage before = picture(v);
    for (const FactOf<View>& f : facts)
    {
        if (f.game && !art().whole()) continue;
        View now = v;
        f.change(now);
        check(!changed(before, picture(now)).isNull(), where + f.what);
    }
}
}

#endif
