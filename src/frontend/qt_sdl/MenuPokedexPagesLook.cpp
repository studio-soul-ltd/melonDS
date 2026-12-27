#include "MenuPokedexLook.h"

#include <algorithm>
#include <cmath>

#include "MenuPokedexShapes.h"

using namespace PokedexColours;
using namespace PokedexShapes;
using namespace PokedexLook;

// ---- AREA ------------------------------------------------------------------------------------------------
PokedexLook::Places::Places(int high, bool phone, bool more) : Rows(high, phone), top(low ? 47 : 53), step(low ? 28 : 35), rows(4), wide(phone ? 165 : 179)
{
    if (!low) return;
    const int room = foot - top - (more ? 34 : 2);
    rows = std::max(1, room / step);
    step = std::clamp(room / rows, step, 35);   // (what is left over goes to the rows)
}

QImage PokedexLook::LitPlaces(UnovaMap& map, const std::vector<int>& places)
{
    constexpr QRgb Lit = 0xFFFB5971, LitEdge = 0xFF862430;
    QImage out(UnovaMap::W, UnovaMap::H, QImage::Format_ARGB32_Premultiplied);
    out.fill(0);
    QPainter p(&out);
    for (int i : places)
    {
        if (const QImage& line = UnovaMapLook::LineOf(map, i); !line.isNull()) { p.drawImage(0, 0, line); continue; }
        const UnovaMap::Place& at = map.places()[i];
        for (int y = -4; y <= 4; y++)
            for (int x = -4; x <= 4; x++)
                if (const double from = std::hypot(x, y); from < 4.4) p.fillRect(at.x + x, at.y + y, 1, 1, QColor::fromRgba(from < 3.4 ? Lit : LitEdge));
    }
    return out;
}

void PokedexLook::PaintArea(QPainter& p, UiPage& page, const RomArt& art, const PokedexEntryView& e, const PokedexAreaView& v, const UiPrompts& says)
{
    static constexpr const char* Seasons[] = {"Spring", "Summer", "Autumn", "Winter"};
    const Places at(page.high(), page.onPhone(), v.more);
    const int above = at.low ? 26 : 28;                 // where the seasons and the name begin
    begin(page);
    entryHead(page, e);

    // the seasons over the map; the Pokemon and its places beside it
    constexpr int Side = 268;
    const QRect map = at.map();
    const auto season = [&](int i) { return QRect(7 + 65 * i, above, 64, 18); };
    ground(page, piece(0, HeadHigh, Side, map.y() - 2 - HeadHigh), PictureKey("pokedex.seasons") << v.season, Orange.face, [&](UiDots& d) {
        grid(d, 0, HeadHigh, Side, map.y(), Orange);
        for (int i = 0; i < 4; i++) { const QRect r = season(i); box(d, r.x(), r.y(), r.x() + r.width(), r.y() + r.height(), i == v.season, i == v.season ? .7 : .55); }
    }, [&](UiPainter& ui) { for (int i = 0; i < 4; i++) large(ui, season(i).x() + 2, above + 5, 60, Seasons[i], i == v.season ? SeasonOn : OnBox, UiPainter::Centre); });
    for (int i = 0; i < 4; i++) page.touch(QString("season:%1").arg(i), D::At(season(i).x(), above, 64, 18));

    const bool unknown = v.all == 0 && !v.more;
    PictureKey key("pokedex.map");
    v.map.add(key);
    ground(page, piece(0, map.y() - 2, Side, at.foot - map.y() + 2), key << unknown, Orange.face, [&](UiDots& d) {
        grid(d, 0, map.y() - 2, Side, at.foot + 1, Orange);
        d.rect(map.x() - 2, map.y() - 2, map.x() + map.width() + 2, map.y() + map.height() + 2, Black);
        d.rect(map.x() - 1, map.y() - 1, map.x() + map.width() + 1, map.y() + map.height() + 1, 0xFFF7BE18);
        d.rect(map.x(), map.y(), map.x() + map.width(), map.y() + map.height(), Black);
    }, [&](UiPainter& fine) {
        UiPainter ui = fine.at(Dot);
        const QRect all = D::At(map.x(), map.y(), map.width(), map.height());
        if (!v.map.map.isNull()) UnovaMapLook::Draw(ui, art, all, v.map);
        if (!unknown) return;
        // over the map, whose own pixels aren't to be mixed with: the box on the map's dark ground
        const int x = map.x() + 65, y = map.y() + map.height() / 2 - 13;
        UiDots d(D::At(x, y, 127, 28));
        d.rect(x + 1, y + 1, x + 126, y + 27, 0xFF2C2D37);
        box(d, x, y, x + 127, y + 28, true);
        d.onto(ui);
        large(ui, x + 4, y + 9, 120, "Area Unknown", OnBox, UiPainter::Centre);
    });

    const QRect more = at.more();
    ground(page, piece(Side, HeadHigh, Wide - Side, at.foot - HeadHigh), PictureKey("pokedex.places") << e.name << e.icon.cacheKey() << v.more << (v.all == 0), Orange.face, [&](UiDots& d) {
        grid(d, Side, HeadHigh, Wide, at.foot + 1, Orange);
        box(d, 274, above, 453, above + 21, true);
        if (v.more) box(d, more.x(), more.y(), more.x() + more.width(), more.y() + more.height(), false);
    }, [&](UiPainter& ui) {
        if (!e.icon.isNull()) ui.picture(D::At(279, above - 6), Dot, e.icon, QRect(0, 0, 32, at.low ? 26 : 27));
        fitted(ui, 312, above + 6, 136, e.name + "’s AREA", OnBox, UiPainter::Centre);
        if (!v.more) return;
        large(ui, 283, more.y() + 5, 166, v.all ? "Also found in places you" : "Found only in places you", OnBox);
        large(ui, 283, more.y() + 17, 166, "haven’t been to yet.", OnBox);
    });
    const QRect view = at.view();
    moving(p, page, view, v.pushed, [&] {
        for (int i = 0; i < int(v.places.size()); i++)
        {
            const PokedexAreaView::Place& w = v.places[i];
            const QRect r = at.row(i);
            // (the row's own ground: the grid it stands on at rest)
            page.piece(D::At(r.x(), r.y(), r.width(), r.height()), PictureKey("pokedex.place") << w.name << w.how << w.levels << w.chance << i, [&](UiPainter& ui) {
                UiDots d(D::At(r.x(), r.y(), r.width(), r.height()));
                grid(d, r.x(), r.y(), r.x() + r.width(), r.y() + r.height(), Orange);
                box(d, r.x(), r.y(), r.x() + r.width(), r.y() + r.height(), false);
                d.onto(ui);
                const int air = at.step - 28, y = r.y() + (at.low ? 4 + air / 4 : 6), right = r.x() + r.width() - 7;
                fitted(ui, 283, y, right - 283, w.name, OnBox);
                const int next = y + (at.low ? 11 + std::min(2, air / 2) : 13), chance = 26;
                fitted(ui, 283, next, 74, w.how, OnBoxDim);
                fitted(ui, 360, next, right - chance - 360, w.levels, OnBoxDim);
                large(ui, right - chance, next, chance, w.chance, OnBoxDim, UiPainter::Right);
            }, UiPage::Middle, QPointF(0, -v.pushed * at.step * Dot));
        }
    });
    if (!at.phone && v.all > at.rows) page.piece(D::At(455, at.top, 3, view.height()), PictureKey("pokedex.places.bar") << v.first << v.pushed << v.all << view.height(), [&](UiPainter& ui) {
        ui.fill(D::At(456, at.top, 1, view.height()), HandleEdge);
        const Hold h = holdOf(view.height(), v.first + v.pushed, at.rows, v.all);
        ui.fill(D::At(455, at.top + h.from, 3, h.high), Handle);
    });
    entryFoot(page, e, says);
}

// ---- CRY ---------------------------------------------------------------------------------------------------
namespace
{
constexpr QRgb WaveTop = 0xFF9A8A30, WaveLine = 0xFFFFEB30, WaveEdge = 0xFF284161, WaveFoot = 0xFFFFFF92, WaveEnd = 0xFFD79E92;
constexpr QRgb Sea = 0xFF6555C3, SeaLine = 0xFF5141AE, SeaMark = 0xFF7D6DDB, SeaMarkLine = 0xFF6959C7, SeaTick = 0xFF7565D3, Still = 0xFF9EB6D7, Loud = 0xFF8EA6C7;
constexpr QRgb Paper0 = 0xFFFFFFFF, PaperLine = 0xFFFFF3FF, PaperEdge = 0xFFEFC7FF, PaperEdgeLine = 0xFFDBB2FF, Point = 0xFFB68EDB, PointDark = 0xFFA279C7;
constexpr QRgb Clock = 0xFF5545B2, ClockLine = 0xFF41309E, Lit = 0xFFF3D318, Dim = 0xFF413808;
constexpr int SeaLeft = 9, SeaRight = 451;

// The band the cry is drawn on: its rows from `top`, whole squares of its grid between the two edges
struct Band
{
    explicit Band(const Rows& r) : top(r.low ? 66 : 88), squares(r.low ? std::max(5, (r.foot - 3 - 66 - 6) / 8) : 15) {}
    int from() const { return top + 3; }                       // the first row of the grid
    int high() const { return 6 + 8 * squares; }
    int middle() const { return from() + 8 * (squares / 2) - 1; }
    int most() const { return 8 * (squares / 2) - 12; }        // how far the loudest goes from the middle
    int top, squares;
};

void DrawBand(UiDots& d, const Band& b)
{
    const int from = b.from(), end = from + 8 * b.squares + 1, middle = b.middle();
    d.rect(0, b.top, Wide, b.top + 1, WaveTop);
    d.rect(0, b.top + 1, Wide, b.top + 2, WaveLine);
    d.each(0, b.top + 2, Wide, b.top + 3, [](int x, int) { return x >= SeaLeft && x < SeaRight ? WaveEdge : 0xFFF3F3F3; });
    d.rect(0, end, Wide, end + 1, WaveFoot);
    d.rect(0, end + 1, Wide, end + 2, WaveEnd);
    d.each(0, from, Wide, end, [&](int x, int y) {
        const int row = y - from;
        const bool line = row % 8 == 0;
        if (x < SeaLeft || x >= SeaRight)
        {
            const int in = x < SeaLeft ? x : x - 452, off = y - middle;   // the paper beside it, and its little arrow to the left
            const int far = off > 0 ? off - 1 : -off;
            if (in >= 1 && in <= 6 && (off == 0 || off == 1) ) return in == 1 ? PaperEdge : in == 3 || off == 1 ? PointDark : Point;
            if (far == 1 && in >= 3 && in <= 6) return in == 3 ? PaperEdgeLine : Point;
            if (far == 2 && in >= 4 && in <= 6) return in == 5 ? Point : PaperEdge;
            if (x == SeaLeft - 1 || x == SeaRight) return line ? PaperEdgeLine : PaperEdge;
            return line || x % 8 == 3 ? PaperLine : Paper0;
        }
        if (y == middle) return Still;
        if (line) return SeaLine;
        if (row % 8 == 7 && x % 2) return x % 8 == 3 ? SeaMarkLine : SeaMark;
        return x % 8 == 3 ? SeaLine : (x - SeaLeft) % 24 == 16 ? SeaTick : Sea;
    });
    // the clock's own ground
    const int y = end - 15;
    d.each(401, y, 450, y + 13, [&](int x, int at) { return x % 8 == 3 || (at - from) % 8 == 0 ? ClockLine : Clock; });
}
}

void PokedexLook::PaintCry(UiPage& page, const PokedexEntryView& e, const PokedexCryView& v, const UiPrompts& says)
{
    const Rows at(page.high(), page.onPhone());
    const Band band(at);
    const int name = at.low ? 29 : 34, end = band.top + band.high();
    begin(page);
    entryHead(page, e);
    ground(page, piece(0, HeadHigh, Wide, band.top - HeadHigh), PictureKey("pokedex.cry") << e.name << v.can, Purple.face, [&](UiDots& d) {
        grid(d, 0, HeadHigh, Wide, band.top, Purple);
        box(d, 150, name, 310, name + 26, true);
    }, [&](UiPainter& ui) {
        fitted(ui, 154, name + 8, 152, e.name, OnBox, UiPainter::Centre);
        if (v.can) pill(ui, 340, name + 6, "dex.pill.play", "PLAY");
        else { note(ui, 320, name + 3, 130, "Its cry isn’t in", Words); note(ui, 320, name + 12, 130, "this game yet.", Words); }
    });
    if (v.can) page.touch("cry", D::At(336, name + 2, 70, 23));
    ground(page, piece(0, band.top, Wide, at.foot - band.top), PictureKey("pokedex.wave.ground"), Purple.face, [&](UiDots& d) {
        grid(d, 0, end, Wide, at.foot + 1, Purple);
        DrawBand(d, band);
    });
    // what was heard of it so far: from the middle to the right end, and then the newest stays there
    const int n = int(v.loud.size()), from = 235, room = 447 - from, columns = std::min(n, 447 - 12);
    if (n)
    {
        const int left = n <= room ? from : std::max(12, 447 - n), most = band.most(), middle = band.middle();
        const QRect wave = D::At(left, middle - most, columns, 2 * most + 1);
        page.piece(wave, PictureKey("pokedex.wave") << n << left << most << e.name, [&](UiPainter& ui) {
            UiDots d(wave);
            for (int k = 0; k < columns; k++)
                if (const int high = int(std::lround(v.loud[n - columns + k] * most)); high > 0)
                    d.each(left + k, middle - high, left + k + 1, middle + high + 1, [](int, int y) { return y % 2 ? Loud : Still; });
            d.onto(ui);
        });
    }
    const int hundredths = std::min(9999, n * 100 / CrySteps);
    const QRect clock = D::At(401, end - 19, 49, 16);
    page.piece(clock, PictureKey("pokedex.clock") << hundredths, [&](UiPainter& ui) {
        const int digits[] = {hundredths / 1000, hundredths / 100 % 10, hundredths / 10 % 10, hundredths % 10}, x[] = {404, 412, 428, 436};
        const RomArt::Tones tones = {{"lit", Lit}, {"dim", Dim}};
        for (int i = 0; i < 4; i++) ui.part(D::At(x[i], end - 19), Dot, qPrintable(QString("dex.digit.%1").arg(digits[i])), tones);
        ui.part(D::At(420, end - 11), Dot, "dex.digit.dot", {{"lit", Lit}});
    });
    sprite(page, e.sprite, QRect(30, HeadHigh + 1, 118, band.top - 2 - HeadHigh - 1), 100, true);
    page.touch("picture", D::At(56, HeadHigh + 1, 90, band.top - 2 - HeadHigh - 1));
    entryFoot(page, e, says);
}

// ---- FORMS, and MEGA, a page of its own ------------------------------------------------------------------
namespace
{
constexpr Stage FormsStage = {0xFF827118, 0xFFF3D318, 0xFF696969, 0xFF929292, 0xFF616161, 0xFF828282, 7, true};
constexpr int Split = 232;                                    // the picture's side, then the box's

struct Forms
{
    explicit Forms(const Looks& l) : low(l.low), words(low ? l.foot - 24 : 186), stageTop(low ? 62 : 92), stageFoot(low ? words - 10 : 159), box(low ? 26 : 29), boxFoot(low ? words - 2 : 178), foot(l.foot) {}
    int pills() const { return stageFoot - 5; }
    int counts() const { return low ? 49 : 58; }
    bool low;
    int words, stageTop, stageFoot, box, boxFoot, foot;
};
}

PokedexLook::Looks::Looks(int high, bool phone, bool mega, int all) : Rows(high, phone), top(low ? 63 : mega ? 73 : 90), rows(4), wide(201)
{
    rows = mega ? 2 : low ? (foot - 28 - top + 3) / 21 : 4;
    if (all > rows) wide = phone ? 187 : 195;                 // beside them stands how far they are scrolled
}

void PokedexLook::PaintForms(QPainter& p, UiPage& page, const PokedexEntryView& e, const PokedexFormsView& v, const UiPrompts& says)
{
    const bool mega = e.page == PokedexPage::Mega;
    const Looks at(page.high(), page.onPhone(), mega, v.all);
    const Forms f(at);
    const Paper& c = paperOf(e.page);
    begin(page);
    entryHead(page, e);

    const auto paper = [&](UiDots& d) {
        grid(d, 0, HeadHigh, Wide, f.words + 7, c);
        stage(d, f.stageTop, f.stageFoot, FormsStage);
    };
    const int name = at.low ? 26 : 32;
    ground(page, piece(0, HeadHigh, Split, f.words - HeadHigh), PictureKey("pokedex.forms.stage") << int(e.page) << v.look << v.shiny, c.face, [&](UiDots& d) {
        paper(d);
        box(d, 40, name, 190, name + 22, false);
    }, [&](UiPainter& ui) {
        fitted(ui, 44, name + 6, 142, v.look.isEmpty() ? QString("?????") : v.shiny ? v.look + " ★" : v.look, OnBox, UiPainter::Centre);
        if (v.look.isEmpty()) { large(ui, 0, (f.stageTop + f.stageFoot) / 2 - 3, 230, "Undiscovered", Words, UiPainter::Centre); return; }
        pill(ui, 51, f.pills(), "dex.pill.turn", "TURN");
        pill(ui, 117, f.pills(), "dex.pill.play", "NEXT");
    });
    if (!v.look.isEmpty())
    {
        const int feet = f.stageFoot - 14, top = name + 14;
        sprite(page, e.sprite, QRect(6, top, 220, feet - top), 115, false);
        page.touch("picture", D::At(60, name + 24, 110, feet - name - 24));
        page.touch("flip", D::At(51, f.pills() - 3, 62, 20));
        page.touch("next", D::At(117, f.pills() - 3, 62, 20));
    }

    PictureKey key("pokedex.forms.box");
    key << int(e.page) << e.name << e.icon.cacheKey() << v.seen << v.shinySeen << v.ability << v.stone;
    for (int type : v.types) key << type;
    ground(page, piece(Split, HeadHigh, Wide - Split, f.words - HeadHigh), key, c.face, [&](UiDots& d) {
        paper(d);
        box(d, 236, f.box, 453, f.boxFoot, true);
    }, [&](UiPainter& ui) {
        if (!e.icon.isNull()) ui.picture(D::At(272, f.box - 3), Dot, e.icon, QRect(0, 0, 32, at.low ? 24 : 32));
        fitted(ui, 310, f.box + (at.low ? 8 : 11), 136, e.name, OnBox, at.low ? UiPainter::Left : UiPainter::Left);
        const auto count = [&](int x, int y, int right, const QString& what, int n) {
            const int wide = large(ui, x, y, right - x - 14, what, OnBox) / Dot;
            large(ui, x + wide, y, right - x - wide, QString::number(n), OnBox, UiPainter::Right);
        };
        if (mega) count(250, f.counts(), 440, "MEGA FORMS SEEN", v.seen);
        else if (at.low) { count(250, f.counts(), 336, "FORMS SEEN", v.seen); count(350, f.counts(), 440, "SHINY SEEN", v.shinySeen); }
        else { count(250, f.counts(), 440, "FORMS SEEN", v.seen); count(250, f.counts() + 15, 440, "SHINY SEEN", v.shinySeen); }
        if (!mega) return;
        const int first = at.low ? 105 : 122, step = at.low ? 12 : 17;
        large(ui, 250, first, 40, "TYPE", OnBoxDim);
        large(ui, 250, first + (at.low ? step : 18), 50, "ABILITY", OnBoxDim);
        large(ui, 250, first + (at.low ? 2 * step : 35), 50, "STONE", OnBoxDim);
        const int types = int(v.types.size());
        for (int k = 0; k < types; k++) sign(ui, 440 - 40 * (types - k) + 4, first - 1, v.types[k]);
        if (!types) large(ui, 300, first, 140, "???", OnBox, UiPainter::Right);
        fitted(ui, 304, first + (at.low ? step : 18), 136, v.ability.isEmpty() ? QString("???") : v.ability, OnBox, UiPainter::Right);
        fitted(ui, 304, first + (at.low ? 2 * step : 35), 136, v.stone.isEmpty() ? QString("???") : v.stone, OnBox, UiPainter::Right);
    });

    const QRect view = at.view();
    moving(p, page, view, v.pushed, [&] {
        for (int i = 0; i < int(v.rows.size()); i++)
        {
            const PokedexFormsView::Row& w = v.rows[i];
            const QRect r = at.row(i);
            page.piece(D::At(r.x(), r.y(), r.width(), r.height()), PictureKey("pokedex.form") << w.name << w.shiny << w.picked, [&](UiPainter& ui) {
                const QRect all = D::At(r.x(), r.y(), r.width(), r.height());
                ui.fill(all, w.picked ? BoxRim : 0x8C0A1018);
                ui.fill(all.adjusted(Dot, Dot, -Dot, -Dot), w.picked ? 0xFF513020 : 0x59506078);
                const bool known = !w.name.isEmpty();
                const UiInk ink = w.picked ? OnPicked : known ? OnBox : OnBoxDim;
                const int right = r.x() + r.width() - 11;
                fitted(ui, 254, r.y() + 4, right - 254 - (w.shiny ? 14 : 0), known ? w.name : QString("?????"), ink);
                if (w.shiny) large(ui, right - 12, r.y() + 4, 12, "★", ink, UiPainter::Right);
            }, UiPage::Middle, QPointF(0, -v.pushed * Looks::Step * Dot));
        }
    });
    const int up = int(v.pushed * Looks::Step * Dot + .5);
    for (int i = 0; i < int(v.rows.size()); i++) touchMoving(page, v.rows[i].target, at.row(i), up, view);
    if (!at.phone && v.all > at.rows) page.piece(D::At(442, at.top, 3, view.height()), PictureKey("pokedex.forms.bar") << v.first << v.pushed << v.all, [&](UiPainter& ui) {
        ui.fill(D::At(443, at.top, 1, view.height()), HandleEdge);
        const Hold h = holdOf(view.height(), v.first + v.pushed, at.rows, v.all);
        ui.fill(D::At(442, at.top + h.from, 3, h.high), Handle);
    });

    ground(page, piece(0, f.words, Wide, at.foot - f.words), PictureKey("pokedex.forms.words") << int(e.page) << v.artists, c.face, [&](UiDots& d) {
        grid(d, 0, f.words, Wide, at.foot + 1, c);
        panel(d, f.words, at.foot);
    }, [&](UiPainter& ui) { block(ui, 18, f.words + (at.low ? 9 : 12), 424, at.low ? 13 : 24, v.artists, Words); });
    entryFoot(page, e, says);
}
