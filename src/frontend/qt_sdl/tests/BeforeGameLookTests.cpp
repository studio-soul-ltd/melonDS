/*
    Duotone: the pages before the game in the new look (NewGameSetupLook.h, CharacterPickerLook.h, SaveSelectLook.h, LoadingLook.h, TitleLook.h, FirstStartLook.h, OpeningLook.h; Duotone
    docs/UI_LOOK_BUILD.md), alone, without a game behind them:
      - everything that can be picked has its place to tap, inside the window at every size, none too near
        another for a finger; a rule only where it can be switched;
      - what the controller is on is drawn over the page and changes nothing else; the runner too;
      - more than five rules scroll; one paint keeps no more than a screen may;
      - a phone's page keeps to its clear area, the picture behind it goes to the window's edges.

      - the save screen's buttons in each state, every line it can say, a long name; hidden, only its volume
        answers; the volume's steps; the pages with our own font and plates, where no ROM can be read;
      - the first start: what can be tapped on each of its pages, every line it can say, however long, its bar;
      - the opening's title cards, whole at every size; the choice: the two, YES and NO, a phone's SKIP can be
        tapped, the name stands under the one who is chosen, between the ring and the box.

        cmake --build <build> --target duotone-beforegamelook-tests && [DUO_ROM=<ROM>] <build>/duotone-beforegamelook-tests
        (Duotone: make emulator-look-test)

    DUO_MOCKUPS=<the mock-ups' art folder> and DUO_LOOK_PICTURES=<folder>: the approved pictures' own content
    is drawn and saved, to be laid beside them. Prints each failure and "N checks, M failed"; exit 1 when any
    failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <functional>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "CharacterPickerLook.h"
#include "FirstStartLook.h"
#include "MenuPictures.h"
#include "LoadingLook.h"
#include "NewGameSetupLook.h"
#include "OpeningLook.h"
#include "PanelStyle.h"
#include "SaveSelectLook.h"
#include "TitleLook.h"
#include "TextAudit.h"
#include "TouchControls.h"
#include "UiScroll.h"

bool TouchControls::PhoneLayout() { return false; }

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

QImage mockup(const QString& name)
{
    static const QString dir = qEnvironmentVariable("DUO_MOCKUPS");
    return dir.isEmpty() ? QImage() : QImage(dir + "/" + name);
}

UiPrompts prompts(const std::vector<UiPrompt>& list)
{
    return UiPrompts([](int action) { return KeyBindings::HintFor(KeyBindings::Bindings::Defaults(), {}, false, action); }, list);
}

QImage plain(QSize size, QColor colour)
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(colour);
    return img;
}

// Duotone's logo, `wide` as the mock-ups have it, else a plain one: a page with it isn't a page without
QImage logo(int wide)
{
    const QImage img = mockup(QString("c-logo%1.png").arg(wide));
    return img.isNull() ? plain({wide, wide * 7 / 32}, QColor(120, 90, 200)) : img;
}

// What stands behind the page here: the mock-ups' picture, else a colour to be found again
QImage still()
{
    static const QImage img = [] { const QImage m = mockup("a2/kyurem-front.png"); return m.isNull() ? plain({640, 360}, QColor(40, 90, 160)) : m; }();
    return img;
}

NewGameView setup(int preset, int start)
{
    NewGameView v;
    v.presets = {{"newgame.duotone", "Duotone", "All rules on, as it’s meant to be played."}, {"newgame.black2", "Closer to Black 2", "All rules off, in Duotone’s world."},
                 {"newgame.custom", "Custom", "Pick each one yourself."}};
    v.preset = preset;
    v.starts = {{"newgame.story", "The story", ""}, {"newgame.house", "Skip intro", ""}, {"newgame.veteran", "Veteran", ""}};
    v.start = start;
    if (start == 2)
    {
        auto mon = [](const char* key, const char* name) {
            const QImage icon = mockup("c-pi-" + QString(key) + ".png");
            return NewGameView::Mon{QString("newgame.") + key, name, icon.isNull() ? plain({32, 64}, QColor(90, 180, 90)) : icon};
        };
        v.picksLine = "On Route 19, with the Pokédex and the Town Map.";
        v.picks = {{"YOUR FIRST POKÉMON", {mon("snivy", "Snivy"), mon("tepig", "Tepig"), mon("oshawott", "Oshawott")}, 1},
                   {"BIANCA’S PARTNER", {mon("scraggy", "Scraggy"), mon("mienfoo", "Mienfoo"), mon("cleffa", "Cleffa")}, 1}};
    }
    else if (start == 1)
    {
        v.startTitle = "Skip the intro";
        v.startLines = {"No opening and no phone call: you start at", "home, free to go and find Bianca."};
    }
    else
    {
        v.startTitle = "The story";
        v.startLines = {"Everything from the start: your mum’s", "call from Professor Juniper, Aspertia", "and Bianca."};
    }
    const bool custom = preset == 2, on = preset != 1;
    v.summary = custom ? "Off: Level cap" : on ? "All on" : "All off";
    v.rules = {{"newgame.affixes", "Affixes and rarity", on ? "Wild Pokémon can be Trained, Gifted, Champion or Legendary, with affixes." : "Every Pokémon is plain: no rarity, no affixes.", on, custom},
               {"newgame.level_cap", "Level cap", on && !custom ? "Your Pokémon stop at the next Gym Leader’s highest level." : "No level cap: EXP and Rare Candies work at any level.", on && !custom, custom},
               {"newgame.numbers", "Battle panel numbers", on ? "The battle panel shows damage ranges, effectiveness and the field." : "The battle panel keeps its buttons and HP boxes, no numbers.", on, custom},
               {"newgame.pick_four", "Pick four", on ? "Leaders pick four of their six after seeing your team." : "Leaders battle with their whole team, no team preview.", on, custom},
               {"newgame.pocket", "Pocket Dimension", "Unfinished. You can’t change it later.", false, true, true}};
    v.logo = logo(140);
    return v;
}

NewGameView scrolled(int first, const QString& cursor)
{
    NewGameView v = setup(2, 0);
    const NewGameView::Rule pocket = v.rules.back();
    v.rules.pop_back();
    for (int i = 0; i < 3; i++) v.rules.push_back({"newgame.later" + QString::number(i), "A later rule", "What it does, in one line.", true, true});
    v.rules.push_back(pocket);
    v.rulesAt = first;
    v.cursor = cursor;
    return v;
}

const PlayerArt& players()
{
    static const PlayerArt a = [] {
        PlayerArt p;
        for (int who = 0; who < 2; who++)
        {
            const QString name = who ? "rosa" : "nate";
            const QImage whole = mockup("a2/intro-" + name + ".png"), run = mockup("a2/load-run-" + name + ".png");
            p.whole[who] = whole.isNull() ? plain({100, 236}, QColor(200, 120, 60)) : whole;
            for (int i = 0; i < 4; i++) p.runs[who].push_back(run.isNull() ? plain({32, 32}, QColor(60 + 40 * i, 200, who ? 160 : 60)) : run.copy(32 * i, 0, 32, 32));
        }
        return p;
    }();
    return a;
}

struct Drawn { QImage picture; UiTargets targets; qreal unit = 1; QRectF left, right; int leftEnd = 0, rightEnd = 0; };   // where what scrolls shows (window units), the signs beside it

// a window or a phone: its screen's pixels, how many a window unit is, where the page may be
struct Glass
{
    QSize pixels;
    qreal density = 1;
    QRectF room = {};
    QRectF window() const { return QRectF(QPointF(), QSizeF(pixels) / density); }
    UiRoom place(int low = UiPage::Low) const { return room.isEmpty() ? UiRoom(window()) : UiRoom::Phone(room, low); }   // as TouchControls::PageRoom
};
const Glass Full{{1920, 1080}};
// (2340 x 1080 at density 3, the lead's cutout and corners: TouchControls::ContentArea)
const Glass Phone{{2340, 1080}, 3, QRectF(54, 17.2, 702.9, 325.6)};

bool g_ours = false;   // the pages are drawn without a ROM
const RomArt& parts() { return g_ours ? RomArt::StandIn() : art(); }

template <typename View, typename Paint>
Drawn paint(View v, const Glass& on, bool rosa, const UiPrompts& tips, const Paint& draw)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFFFF00FF);
    v.behind = {still(), on.window()};
    QPainter p(&d.picture);
    UiPage page(p, on.place(), parts(), rosa, d.targets, true);
    BeforeGame::Around(p, page, v.behind);
    draw(p, page, v, tips);
    d.unit = page.unit();
    return d;
}

Drawn paint(const NewGameView& v, const Glass& on = Full, const std::vector<UiPrompt>& tips = {{{UiButton::A}, "CHOOSE"}, {{UiButton::Right}, "RULES"}, {{UiButton::Start}, "BEGIN"}})
{
    Drawn seen;
    Drawn d = paint(v, on, false, prompts(on.room.isEmpty() ? tips : std::vector<UiPrompt>()), [&](QPainter& p, UiPage& page, const NewGameView& view, const UiPrompts& tell) {
        const NewGameLook::Places at(page, int(view.rules.size()));
        NewGameLook::Paint(p, page, view, tell);
        UiScroll column, rules;   // (as NewGameSetup::paintLook)
        if (at.column.scrolls) column.paint(page, at.column.view, {qreal(at.column.all), qreal(at.column.shown), view.columnAt}, 0, true);
        if (at.rules.scrolls) rules.paint(page, at.rules.view, {qreal(at.rules.all), qreal(at.rules.shown), view.rulesAt}, 0, true);
        if (at.column.scrolls) seen.left = page.toWindow(at.column.view);
        if (at.rules.scrolls) seen.right = page.toWindow(at.rules.view);
        seen.leftEnd = at.column.all - at.column.shown;
        seen.rightEnd = std::max(0, at.rules.all - at.rules.shown);
    });
    d.left = seen.left;
    d.right = seen.right;
    d.leftEnd = seen.leftEnd;
    d.rightEnd = seen.rightEnd;
    return d;
}

Drawn paint(const PickerView& v, const Glass& on = Full)
{
    return paint(v, on, v.rosa, prompts({{{UiButton::Left, UiButton::Right}, "CHOOSE"}, {{UiButton::A}, "BEGIN"}}), [](QPainter&, UiPage& page, const PickerView& view, const UiPrompts& tell) { PickerLook::Paint(page, view, tell); });
}

PickerView picker(bool rosa)
{
    PickerView v;
    v.rosa = rosa;
    v.art = &players();
    v.logo = logo(140);
    return v;
}

// ---- the save screen ----

SaveView::Mon mon(const char* name, int level)
{
    const QImage icon = mockup("c-pi-" + QString(name).toLower() + ".png");
    return {name, QString("Lv.%1").arg(level), icon.isNull() ? plain({32, 32}, QColor(90, 180, 90)) : icon.copy(0, 0, 32, 32)};
}

SaveView saves(int picked)
{
    SaveView v;
    const std::vector<SaveView::Mon> six = {mon("Gyarados", 100), mon("Volcarona", 100), mon("Dragonite", 100), mon("Gengar", 100), mon("Lucario", 100), mon("Eevee", 100)};
    v.saves = {{true, true, "Rosa", "Route 20", "22:10", {mon("Snivy", 14), mon("Pidove", 12)}}, {true, true, "Nate", "Floccesy Ranch", "5:36", six},
               {true, true, "Nate", "Aspertia City", "0:52", {mon("Tepig", 7)}}, {}, {}, {}};
    v.picked = picked;
    v.rosa = picked == 0;
    v.badges = picked == 0 ? 1 : picked == 1 ? 255 : 0;
    v.money = QString::fromUtf8(picked == 0 ? "₽8,240" : picked == 1 ? "₽491,436" : "₽3,000");
    v.dex = picked == 0 ? "31 caught, 58 seen" : "672 caught, 672 seen";
    v.last = picked == 0 ? "Yesterday 18:02" : "Today 20:44";
    v.settings = "All on";
    v.portrait = players().whole[picked == 0];
    v.whole = true;
    v.logo = logo(140);
    return v;
}

struct Shown { SaveView v; SaveVolume volume{100, true, false}; };

Drawn paint(const Shown& s, const Glass& on = Full)
{
    using namespace UiButton;
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF000000);
    QPainter p(&d.picture);
    const BeforeGame::Behind behind{still(), on.window()};   // (in the app he is drawn anew each frame, under the page)
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(behind.window, behind.still, behind.at(behind.window));
    UiPage page(p, on.place(), parts(), s.v.rosa, d.targets, true);
    d.unit = page.unit();
    std::vector<UiPrompt> tips = {{{A}, s.v.saves[s.v.picked].saved ? "PLAY" : "NEW GAME"}};
    if (s.v.saves[s.v.picked].file) tips.push_back({{X}, "DELETE"});
    tips.push_back({{Y}, "HIDE"});
    if (s.v.asks) tips = {{{Left, Right}, "CHOOSE"}, {{A}, "OK"}, {{B}, "KEEP IT"}};
    if (!on.room.isEmpty()) tips.clear();   // (a phone has none)
    if (!s.volume.hidden)
    {
        const SaveLook::List list(page);
        SaveLook::Paint(p, page, s.v, prompts(tips));
        UiScroll more;
        more.paint(page, list.view, {qreal(s.v.saves.size()), qreal(list.rows), s.v.at}, 0, true);
        d.leftEnd = int(s.v.saves.size()) - list.rows;
        if (d.leftEnd) d.left = page.toWindow(list.view);
    }
    SaveLook::PaintVolume(page, s.volume);
    return d;
}

// where two pictures differ
QRect changed(const QImage& a, const QImage& b)
{
    QRect r;
    for (int y = 0; y < a.height(); y++)
        for (int x = 0; x < a.width(); x++)
            if (a.pixel(x, y) != b.pixel(x, y)) r |= QRect(x, y, 1, 1);
    return r;
}

const std::vector<std::pair<std::string, Glass>> Sizes = {{"1920 x 1080", Full}, {"1280 x 720", {{1280, 720}}}, {"1024 x 768", {{1024, 768}}}, {"2560 x 1080", {{2560, 1080}}}, {"a phone", Phone}};

void places(const Drawn& d, const Glass& on, const QStringList& names, const std::string& where)
{
    for (const QString& name : names)
    {
        const QRectF r = d.targets.rect(name);
        check(!r.isEmpty() && on.window().contains(r) && d.targets.at(r.center()) == name, where + name.toStdString());
    }
    check(d.targets.crowded().isEmpty(), where + "too near another: " + d.targets.crowded().join(' ').toStdString());
}

// The new-game page's places. A phone shows a part of each column: they are gone through from end to end, and every
// name comes up, inside the column that scrolls
Drawn placesOf(NewGameView v, const Glass& on, const QStringList& names, const std::string& where)
{
    const Drawn top = paint(v, on);
    check(top.leftEnd > 0 == !on.room.isEmpty() && top.left.isEmpty() == (top.leftEnd == 0), where + "the left column scrolls on a phone alone");
    if (top.left.isEmpty()) { places(top, on, names, where); return top; }
    QStringList missing = names;
    for (int down : {0, top.leftEnd})
        for (int row = 0; row <= top.rightEnd; row++)
        {
            v.columnAt = down;
            v.rulesAt = row;
            const Drawn d = paint(v, on);
            QStringList there;
            for (const QString& name : names)
                if (const QRectF r = d.targets.rect(name); !r.isEmpty())
                {
                    there << name;
                    missing.removeAll(name);
                    if (name == NewGameLook::Start) continue;
                    const QRectF edge = r.center().x() < d.right.left() ? d.left : d.right;
                    check(edge.adjusted(-0.5, -0.5, 0.5, 0.5).contains(r), where + name.toStdString() + " is felt only where it shows");
                }
            places(d, on, there, where + "scrolled by " + std::to_string(down) + ", " + std::to_string(row) + ": ");
        }
    check(missing.isEmpty(), where + "never comes up: " + missing.join(' ').toStdString());
    return top;
}

// The lowest letters on a phone are UiType::Note's: smaller ones can't be read there (docs/UI_LOOK_BUILD.md)
template <typename Draw> void readable(const Draw& draw, const std::string& where)
{
    if (!art().whole()) return;   // (the letters are the ROM's)
    constexpr qreal Least = 18;
    QJsonArray texts, targets;
    qreal unit = 1;
    {
        const TextAudit listening(texts, targets);
        unit = draw().unit;
    }
    check(!texts.isEmpty(), where + "it writes something");
    for (const QJsonValue& text : texts)
        if (const qreal high = text["px"].toDouble() / unit; high < Least - 0.1) check(false, where + "too small to read, " + std::to_string(high) + ": " + text["t"].toString().toStdString());
}

void taps()
{
    const QStringList always = {"newgame.duotone", "newgame.black2", "newgame.custom", "newgame.story", "newgame.house", "newgame.veteran", "newgame.pocket", "newgame.start"},
                      rules = {"newgame.affixes", "newgame.level_cap", "newgame.numbers", "newgame.pick_four"},
                      mons = {"newgame.snivy", "newgame.tepig", "newgame.oshawott", "newgame.scraggy", "newgame.mienfoo", "newgame.cleffa"};
    for (const auto& [name, on] : Sizes)
    {
        for (int preset = 0; preset < 3; preset++)
            for (int start = 0; start < 3; start++)
            {
                const NewGameView v = setup(preset, start);
                const std::string where = name + ", preset " + std::to_string(preset) + ", start " + std::to_string(start) + ": ";
                const Drawn d = placesOf(v, on, always + (preset == 2 ? rules : QStringList()) + (start == 2 ? mons : QStringList()), where);
                if (preset != 2) check(d.targets.rect("newgame.affixes").isEmpty(), where + "a rule is no switch here");
                if (start != 2) check(d.targets.rect("newgame.tepig").isEmpty(), where + "no Pokemon to pick here");
                if (!on.room.isEmpty()) readable([&, on = on] { return paint(v, on); }, where);
            }
        places(paint(picker(false), on), on, {"picker.nate", "picker.rosa", "picker.start"}, name + ": ");
        if (!on.room.isEmpty()) readable([&, on = on] { return paint(picker(true), on); }, name + ", the picker: ");
    }
}

// What the controller is on is drawn over the page: its own place changes, and nothing else
void cursor()
{
    NewGameView v = setup(2, 2);
    const Drawn none = paint(v);
    for (const char* name : {"newgame.custom", "newgame.veteran", "newgame.tepig", "newgame.mienfoo", "newgame.level_cap", "newgame.pocket", "newgame.start"})
    {
        v.cursor = name;
        const QRect r = changed(none.picture, paint(v).picture);
        const QRectF place = none.targets.rect(name).adjusted(-4, -4, 4, 4);
        check(!r.isEmpty() && place.toAlignedRect().contains(r), std::string(name) + " shows the controller is on it, there alone");
    }
    // on a phone too, moved with its column and cut where that ends
    NewGameView low = setup(2, 2);
    const Drawn ends = paint(low, Phone);
    low.columnAt = ends.leftEnd;
    low.rulesAt = ends.rightEnd;
    const Drawn bare = paint(low, Phone);
    for (const char* name : {"newgame.veteran", "newgame.mienfoo", "newgame.custom", "newgame.pocket"})
    {
        low.cursor = name;
        const QRect r = changed(bare.picture, paint(low, Phone).picture);
        const qreal line = 5 * bare.unit;
        const QRectF place = bare.targets.rect(name).adjusted(-line, -line, line, line);
        check(!r.isEmpty() && QRectF(place.topLeft() * Phone.density, place.size() * Phone.density).toAlignedRect().contains(r), std::string("on a phone, ") + name + " shows the controller is on it, there alone");
    }
    v.starting = true;
    const Drawn starting = paint(v);
    v.cursor.clear();
    check(changed(starting.picture, paint(v).picture).isEmpty(), "once it starts nothing is picked");
}

void runner()
{
    PickerView v = picker(true), next = v;
    next.step = 1;
    const QRect r = changed(paint(v).picture, paint(next).picture);
    check(!r.isEmpty() && QRect(978 + 544, 154 + 464, 192, 192).contains(r), "the picked one runs, on their card alone");
    check(!changed(paint(v).picture, paint(picker(false)).picture).isEmpty(), "Nate's isn't Rosa's");
    v.art = nullptr;
    check(!paint(v).targets.rect("picker.rosa").isEmpty(), "without their pictures there is a page all the same");
}

void scroll()
{
    const Drawn top = paint(scrolled(0, "")), end = paint(scrolled(3, ""));
    check(!top.targets.rect("newgame.pick_four").isEmpty() && top.targets.rect("newgame.pocket").isEmpty(), "more than five rules: the last wait below");
    check(!end.targets.rect("newgame.pocket").isEmpty() && end.targets.rect("newgame.affixes").isEmpty(), "... and come up");
}

void kept()
{
    NewGameView v = setup(2, 2);
    v.cursor = "newgame.start";
    for (bool pick : {false, true})
    {
        MenuPictures::ClearThisThread();
        if (pick) paint(picker(false));
        else paint(v);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
        printf("%s: %d pieces cover %.2f screens\n", pick ? "picker" : "setup", c.kept, screens);
    }
    MenuPictures::ClearThisThread();
    v.cursor.clear();
    paint(v, Phone);
    const MenuPictures::Counts c = MenuPictures::ThisThread();
    const qreal screens = qreal(c.bytes) / (4 * Phone.room.width() * Phone.room.height() * Phone.density * Phone.density);
    check(c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, "on a phone the setup keeps " + std::to_string(c.kept) + " pieces, " + std::to_string(screens) + " of its clear area");
    printf("setup on a phone: %d pieces cover %.2f of its clear area\n", c.kept, screens);
}

// The picture behind goes on past a phone's clear area, to every corner, and nothing is left undrawn
void behind()
{
    const QImage d = paint(setup(0, 0), Phone).picture;
    int bare = 0;
    for (int y = 0; y < d.height(); y++)
        for (int x = 0; x < d.width(); x++) bare += d.pixel(x, y) == 0xFFFF00FF;
    check(bare == 0, std::to_string(bare) + " pixels of a phone's window aren't drawn");
    if (mockup("a2/kyurem-front.png").isNull())
        for (const QPoint& at : {QPoint(1, 1), QPoint(2338, 1), QPoint(1, 1078), QPoint(2338, 1078)}) check(d.pixel(at) == QColor(40, 90, 160).rgb(), "he is there to the corners");
}

void saveScreen()
{
    const QStringList slots_ = {"saves.slot.1", "saves.slot.2", "saves.slot.3", "saves.slot.4", "saves.slot.5", "saves.slot.6"}, volume = {"saves.mute", "saves.volume", "saves.hide"};
    for (const auto& [name, on] : Sizes)
    {
        const std::string where = name + ", saves: ";
        const bool phone = !on.room.isEmpty();
        // on a phone the list scrolls: at each row all of what shows, and only there
        const int end = paint(Shown{saves(1)}, on).leftEnd;
        check(phone ? end == 2 : end == 0, where + "all six show, four on a phone: " + std::to_string(end));
        const QStringList slotsSeen = slots_.mid(0, 6 - end);
        for (qreal at : {0.0, 0.5, qreal(end)})
        {
            if (at > end) continue;
            Shown s{saves(1)};
            s.v.at = at;
            const Drawn d = paint(s, on);
            for (int i = 0; i < 6; i++)
            {
                const QRectF r = d.targets.rect(slots_[i]);
                check(r.isEmpty() == (i + 1 <= at || i >= at + 6 - end), where + "the save " + std::to_string(i + 1) + " while the list is at " + std::to_string(at));
                if (phone && !r.isEmpty()) check(d.left.adjusted(-0.5, -0.5, 0.5, 0.5).contains(r), where + "a save is felt only where it shows");
            }
        }
        if (phone) for (int i : {1, 3}) readable([&, on = on] { return paint(Shown{saves(i)}, on); }, where);
        for (int i = 0; i < 4; i++)
        {
            Shown s{saves(i)};
            const bool saved = i < 3;
            const Drawn d = paint(s, on);
            places(d, on, slotsSeen + volume + (saved ? QStringList{"saves.play", "saves.delete"} : QStringList{"saves.play"}), where);
            check(d.targets.rect("saves.delete").isEmpty() != saved, where + "an empty save has nothing to delete");
            s.v.saves[i].file = true;
            s.v.asks = true;
            const Drawn asks = paint(s, on);
            places(asks, on, volume + QStringList{"saves.keep", "saves.delete.yes"}, where + "asked: ");
            for (const char* gone : {"saves.play", "saves.delete", "saves.slot.1"}) check(asks.targets.rect(gone).isEmpty(), where + "asked, " + gone + " isn't there");
            check((asks.targets.rect("saves.keep") & asks.targets.rect("saves.delete.yes")).isEmpty(), where + "asked, the answers stand apart");
        }
        Shown hidden{saves(1), {60, true, true}};
        const Drawn d = paint(hidden, on);
        places(d, on, volume, where + "hidden: ");
        check(d.targets.rect("saves.play").isEmpty(), where + "hidden, only the volume is there");
        hidden.volume.canHide = false;
        check(paint(hidden, on).targets.rect("saves.hide").isEmpty(), where + "nothing to see behind: no HIDE");
    }
    // a file with no game in it: it can be deleted, and says so
    Shown file{saves(3)};
    file.v.saves[3].file = true;
    check(!paint(file).targets.rect("saves.delete").isEmpty(), "a file with no game in it can be deleted");
    check(!changed(paint(file).picture, paint(Shown{saves(3)}).picture).isEmpty(), "... and isn't shown as no file");
    // what each thing says is seen (so it is in the piece's key)
    const Shown base{saves(1)};
    auto shows = [&](const char* what, const std::function<void(Shown&)>& change) {
        Shown s = base;
        change(s);
        for (const Glass& on : {Full, Phone}) check(!changed(paint(base, on).picture, paint(s, on).picture).isEmpty(), std::string("the save screen shows ") + what + (on.room.isEmpty() ? "" : ", on a phone"));
    };
    shows("the name of the last", [](Shown& s) { s.v.saves[1].party[5].name = "Umbreon"; });
    shows("which save is picked", [](Shown& s) { s.v.picked = 0; });
    shows("the notice", [](Shown& s) { s.v.notice = "Save 2 deleted (kept as Duotone.slot2.sav.deleted-20261227-095500)."; });
    shows("a deleting that failed", [](Shown& s) { s.v.notice = "Couldn't delete save 2."; });
    shows("a badge less", [](Shown& s) { s.v.badges = 127; });
    shows("the money", [](Shown& s) { s.v.money = "9"; });
    shows("the settings", [](Shown& s) { s.v.settings = "All off"; });
    shows("the level of the last", [](Shown& s) { s.v.saves[1].party[5].level = "Lv.7"; });
    shows("where another save is", [](Shown& s) { s.v.saves[0].place = "Virbank City"; });
    shows("that it is muted", [](Shown& s) { s.volume.level = 0; });
    shows("one step of the volume", [](Shown& s) { s.volume.level = 90; });
    Shown keep = base, del = base;
    keep.v.asks = del.v.asks = del.v.onDelete = true;
    check(!changed(paint(keep).picture, paint(del).picture).isEmpty(), "it shows which answer the controller is on");
    // long names and an empty party, with no mistake (checked at the end)
    Shown longest = base;
    longest.v.saves[1].name = "WWWWWWWW";
    longest.v.saves[1].place = "Pokémon World Tournament";
    longest.v.saves[1].time = "999:59";
    longest.v.money = QString::fromUtf8("₽9,999,999");
    longest.v.settings = "4 rules off · Pocket (WIP) · Veteran start";
    for (SaveView::Mon& m : longest.v.saves[1].party) m.name = "WWWWWWWWWW";
    paint(longest);
    paint(longest, Phone);
    longest.v.saves[1].party.clear();
    paint(longest);
    paint(longest, Phone);
    // a finger on the bar
    const QRectF bar = paint(base).targets.rect("saves.volume");
    check(SaveLook::LevelAt(bar, bar.topLeft() - QPointF(50, 0)) == 0 && SaveLook::LevelAt(bar, bar.center()) == 50 && SaveLook::LevelAt(bar, bar.topRight() + QPointF(9, 9)) == 100, "the bar's ends are 0 and 100");
    // one paint keeps what a screen may
    MenuPictures::ClearThisThread();
    paint(base);
    const MenuPictures::Counts c = MenuPictures::ThisThread();
    const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
    check(c.kept > 0 && screens <= PixelCanvas::MostCovered, "the save screen's pieces cover " + std::to_string(screens) + " screens");
    printf("saves: %d pieces cover %.2f screens\n", c.kept, screens);
}

// ---- the loading cover ----

LoadingView loading(bool rosa, int step)
{
    LoadingView v;
    v.logo = logo(480);
    v.runs = players().runs[rosa];
    v.rosa = rosa;
    v.step = step;
    return v;
}

QImage cover(const LoadingView& v, const Glass& on = Full)
{
    QImage picture(on.pixels, QImage::Format_ARGB32_Premultiplied);
    picture.setDevicePixelRatio(on.density);
    picture.fill(0);
    QPainter p(&picture);
    LoadingLook::Paint(p, on.window(), parts(), v);
    p.end();
    return picture;
}

void loadingCover()
{
    for (const auto& [name, on] : Sizes)
    {
        const QImage drawn = cover(loading(false, 0), on);
        bool whole = true;
        for (int y = 0; y < drawn.height(); y++)
            for (int x = 0; x < drawn.width(); x++) whole = whole && qAlpha(drawn.pixel(x, y)) == 255;
        check(whole, name + ", loading: it covers the whole window");
    }
    const QImage first = cover(loading(false, 0));
    check(!changed(first, cover(loading(false, 1))).isEmpty(), "loading: they run");
    check(changed(first, cover(loading(false, 4))).isEmpty(), "loading: ... round and round");
    check(!changed(first, cover(loading(true, 0))).isEmpty(), "loading: Rosa's isn't Nate's");
    LoadingView nobody = loading(false, 0);
    nobody.runs.clear();
    check(!changed(first, cover(nobody)).isEmpty(), "loading: without the pictures the ring is there, empty");
    LoadingView goes = loading(false, 2);
    goes.fading = true;
    check(changed(cover(loading(false, 2)), cover(goes)).isEmpty(), "loading: going, it is the same picture");
    if (const QImage ground = mockup("a2/menu-ball-duo.png"); !ground.isNull())
    {
        const QImage big = ground.convertToFormat(first.format()).scaled(1920, 1080);
        const QRect left(0, 0, 480, 1080), right(1200, 460, 720, 620);   // (clear of the logo, the ring and the words)
        check(big.copy(left) == first.copy(left) && big.copy(right) == first.copy(right), "loading: the ground is the approved picture's");
    }
}

// ---- the title ----

TitleView title(bool ours = true)
{
    TitleView v;
    v.logo = logo(480);
    v.ours = ours;
    v.kyurem = still();
    return v;
}

QImage titled(const TitleView& v, const Glass& on = Full)
{
    QImage picture(on.pixels, QImage::Format_ARGB32_Premultiplied);
    picture.setDevicePixelRatio(on.density);
    picture.fill(0);
    QPainter p(&picture);
    TitleLook::Paint(p, on.window(), on.place(), art(), v, prompts({{{UiButton::Start}, ""}}));
    p.end();
    return picture;
}

void titleScreen()
{
    if (!art().whole()) return;
    for (const auto& [name, on] : Sizes)
    {
        const QImage drawn = titled(title(), on);
        const QSize s = drawn.size();
        check(qAlpha(drawn.pixel(0, 0)) == 255 && qAlpha(drawn.pixel(s.width() - 1, s.height() - 1)) == 255, name + ", title: he covers the game's own");
        check(qAlpha(titled(title(false), on).pixel(s.width() / 2, 2)) == 0, name + ", title: without him the game's own shows");
    }
    TitleView coming = title();
    coming.kyurem = QImage();
    check(titled(coming).pixel(1000, 20) == qRgb(0, 0, 0), "title: black until he is there");
    // PRESS START where the approved picture has it, at 6
    const QImage press = art().part("title.press").scaled(528, 90), drawn = titled(coming);
    bool same = true;
    for (int y = 0; y < press.height(); y++)
        for (int x = 0; x < press.width(); x++)
            if (qAlpha(press.pixel(x, y))) same = same && drawn.pixel(248 + x, 448 + y) == press.pixel(x, y);
    check(same, "title: the game's PRESS START");
    TitleView low = coming;
    low.pressed = 0.6;
    const QRect pulses = changed(drawn, titled(low));
    check(!pulses.isEmpty() && QRect(240, 430, 720, 120).contains(pulses), "title: it pulses, and nothing else does");
}

// ---- the first start ----

FirstStartView first(FirstStartView::Page page, const QString& says = QString())
{
    FirstStartView v;
    v.page = page;
    (page == FirstStartView::Page::Works ? v.step : v.error) = says;
    v.progress = 23;
    if (page == FirstStartView::Page::Asks) v.folder = "~/Documents/Duotone";
    v.logo = logo(360);
    return v;
}

Drawn paint(const FirstStartView& v, const Glass& on = Full)
{
    using namespace UiButton;
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0);
    std::vector<UiPrompt> tips;
    if (v.page == FirstStartView::Page::Asks) tips.push_back({{Up, Down}, "CHOOSE"});
    if (v.page != FirstStartView::Page::Works) tips.push_back({{A}, "OK"});
    QPainter p(&d.picture);
    FirstStartLook::Paint(p, on.window(), v, prompts(tips), d.targets, true);
    return d;
}

// What of `part` is as the approved picture `name` has it, 0 to 1 (a browser rounds what shows through its own way)
double alike(const QImage& drawn, const QString& name, const QRect& part)
{
    const QImage approved = mockup("../groupC/" + name + ".png").convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (approved.isNull()) return 1;
    int same = 0;
    for (int y = part.top(); y <= part.bottom(); y++)
        for (int x = part.left(); x <= part.right(); x++)
        {
            const QRgb a = drawn.pixel(x, y), b = approved.pixel(x, y);
            same += std::abs(qRed(a) - qRed(b)) <= 3 && std::abs(qGreen(a) - qGreen(b)) <= 3 && std::abs(qBlue(a) - qBlue(b)) <= 3;
        }
    return double(same) / (part.width() * part.height());
}

const char* const Longest = "That's Pokémon Black 2, but not an untouched copy (a ROM hack, a patched or a damaged dump). Duotone needs a clean dump of your cartridge.";

void firstStart()
{
    using Page = FirstStartView::Page;
    for (const auto& [name, on] : Sizes)
    {
        const std::string where = name + ", first start: ";
        const Drawn asks = paint(first(Page::Asks), on), failed = paint(first(Page::Failed, "The disk is full."), on), works = paint(first(Page::Works, "Looking"), on);
        places(asks, on, {FirstStartNames::Choose, FirstStartNames::Retry}, where);
        places(failed, on, {FirstStartNames::Retry}, where + "failed: ");
        check(failed.targets.rect(FirstStartNames::Choose).isEmpty(), where + "failed, there is no file to choose");
        check(works.targets.rect(FirstStartNames::Choose).isEmpty() && works.targets.rect(FirstStartNames::Retry).isEmpty(), where + "nothing is tapped while it works");
        for (const Drawn* d : {&asks, &failed, &works})
        {
            bool whole = true;
            for (int y = 0; y < d->picture.height(); y++)
                for (int x = 0; x < d->picture.width(); x++) whole = whole && qAlpha(d->picture.pixel(x, y)) == 255;
            check(whole, where + "it covers the whole window");
        }
    }
    // what each thing says is seen (so it is in the piece's key)
    auto shows = [](const char* what, const FirstStartView& base, const std::function<void(FirstStartView&)>& change) {
        FirstStartView v = base;
        change(v);
        const QRect r = changed(paint(base).picture, paint(v).picture);
        check(!r.isEmpty(), std::string("the first start shows ") + what);
        return r;
    };
    const FirstStartView asks = first(Page::Asks), works = first(Page::Works, "Looking");
    shows("what was wrong with the file", asks, [](FirstStartView& v) { v.error = "That file is too small to be a DS game."; });
    shows("the folder", asks, [](FirstStartView& v) { v.folder = "/mnt/duo"; });
    shows("the row that is picked", asks, [](FirstStartView& v) { v.onRetry = true; });
    shows("the step", works, [](FirstStartView& v) { v.step = "Copying"; });
    shows("a step not known yet", works, [](FirstStartView& v) { v.step.clear(); });
    shows("why it failed", first(Page::Failed, "One"), [](FirstStartView& v) { v.error = "Another"; });
    const QRect bar = shows("how far it is", works, [](FirstStartView& v) { v.progress = 100; });
    check(QRect(300, 620, 1320, 40).contains(bar), "... in its bar alone");
    // however long: whole, or cut where the box ends
    const QRect box(240, 208, 1440, 528), low(240, 352, 1440, 368);
    const QString folder = "/a/very/long/way/" + QString("to a folder of theirs/").repeated(12) + "Duotone", engine = QString("can't open ") + folder + ": no such file";
    for (const QString& words : {QString::fromUtf8(Longest), "Duotone couldn't write into its own folder:\n" + folder, engine, QString("W").repeated(400)})
    {
        const QRect told = shows("a long reason", asks, [&](FirstStartView& v) { v.error = words; });
        check(QRect(292, 448, 1340, 144).contains(told), "... above the line under it");
        const QRect why = shows("a long failure", first(Page::Failed), [&](FirstStartView& v) { v.error = words; });
        check(low.contains(why), "... inside the box");
    }
    const QRect where = shows("a long folder", asks, [&](FirstStartView& v) { v.folder = folder; });
    check(box.contains(where) && where.height() <= 60, "... in one line");
    const QImage one = paint(asks).picture;
    FirstStartView end = asks, other = asks;
    end.folder = folder;
    other.folder = folder + "2";
    check(!changed(paint(end).picture, paint(other).picture).isEmpty(), "... its end is seen");
    FirstStartView bare = asks;
    bare.logo = QImage();
    check(!changed(one, paint(bare).picture).isEmpty(), "without the logo's file there is its name");
    // the approved pictures', beside the letters (theirs are the game's)
    for (const auto& [what, part] : std::vector<std::pair<std::string, QRect>>{{"the ground", {0, 200, 240, 880}}, {"the box's left", {240, 208, 48, 528}}, {"the box's right", {1640, 208, 280, 528}},
                                                                             {"the picked row's ends", {240, 764, 48, 92}}, {"the row's end", {1600, 764, 80, 188}}})
        check(alike(one, "brand-pick", part) > 0.995, "first start: " + what + " is the approved picture's: " + std::to_string(alike(one, "brand-pick", part)));
    check(alike(paint(first(Page::Works, "Checking your Pokémon Black 2")).picture, "brand-working", {240, 560, 1440, 160}) > 0.995, "first start: the bar is the approved picture's");
    check(alike(paint(first(Page::Failed)).picture, "brand-error", {1500, 352, 180, 492}) > 0.995, "first start: the failure's box and row are the approved picture's");
    MenuPictures::ClearThisThread();
    paint(works);
    const qreal screens = qreal(MenuPictures::ThisThread().bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
    check(screens <= PixelCanvas::MostCovered, "the first start's pieces cover " + std::to_string(screens) + " screens");
}

// ---- the opening ----

// The two where the approved pictures have them: whom, their feet's middle, how high and wide their picture is
OpeningShown::Figure stands(bool girl, const Glass& on)
{
    const double k = on.window().height() / 1080, x = girl ? 865 : 1416, y = girl ? 601.4 : 523, h = girl ? 360 : 334, w = girl ? 312 : 288;
    const QPointF feet(on.window().center().x() + (x - 960) * k, y * k);   // (the picture's height is the window's)
    return {girl ? Opening::Role::Girl : Opening::Role::Boy, QRectF(feet.x() - w * k / 2, feet.y() - h * k * 0.9, w * k, h * k)};
}

OpeningShown choice(bool girl, bool asks, const Glass& on = Full)
{
    OpeningShown v;
    v.figures = {stands(false, on), stands(true, on)};
    v.chosen = girl ? Opening::Role::Girl : Opening::Role::Boy;
    v.name = girl ? "Rosa" : "Nate";
    v.says = asks ? OpeningShown::Says::Ask : OpeningShown::Says::Pick;
    return v;
}

OpeningShown flight(Opening::CardKind kind, const char* line, const char* small = "", bool phone = false)
{
    OpeningShown v;
    v.cards = {{kind, 1, line, QString::fromUtf8(small)}};
    v.logo = logo(480);
    v.skip = phone;
    return v;
}
const char* const Fan = "Not affiliated with or endorsed by Nintendo, The Pokémon Company or Game Freak.";   // (flyview's cards.rs)

Drawn paint(const OpeningShown& v, const Glass& on = Full, const QImage& behind = QImage())
{
    using namespace UiButton;
    using Says = OpeningShown::Says;
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0);
    std::vector<UiPrompt> tips;
    if (v.says == Says::Pick) tips = {{{Left, Right}, "CHOOSE"}, {{A}, "OK"}};
    else if (v.says == Says::Ask) tips = {{{Up, Down}, "CHOOSE"}, {{A}, "OK"}, {{B}, "BACK"}};
    else if (!v.skip) tips = {{{Start}, "SKIP"}};
    if (on.density > 1) tips.clear();   // (a phone has none)
    QPainter p(&d.picture);
    if (!behind.isNull()) p.drawImage(on.window(), behind);
    OpeningLook::Paint(p, on.room.isEmpty() ? on.window() : on.room, art(), v, prompts(tips), d.targets, true);
    p.end();
    return d;
}

void opening()
{
    using Says = OpeningShown::Says;
    if (!art().whole()) return;
    for (const auto& [name, on] : Sizes)
        for (bool girl : {false, true})
        {
            const std::string where = name + ", the opening's choice, " + (girl ? "Rosa" : "Nate") + ": ";
            const Drawn picks = paint(choice(girl, false, on), on), asks = paint(choice(girl, true, on), on);
            places(picks, on, {OpeningNames::Boy, OpeningNames::Girl}, where);
            places(asks, on, {OpeningNames::Boy, OpeningNames::Girl, OpeningNames::Yes, OpeningNames::No}, where + "asked: ");
            check(picks.targets.rect(OpeningNames::Yes).isEmpty() && picks.targets.rect(OpeningNames::Skip).isEmpty(), where + "nothing to answer or to skip yet");
            // the name is under them alone, and off the box
            OpeningShown nameless = choice(girl, false, on);
            nameless.name = "";
            const QRect tag = changed(picks.picture, paint(nameless, on).picture);
            const QRectF figure = stands(girl, on).at;
            const double k = on.density;
            check(!tag.isEmpty() && std::abs(tag.center().x() / k - figure.center().x()) < 12 && tag.top() / k > figure.top() + figure.height() * 0.95, where + "the name stands under them");
        }
    const Drawn nate = paint(choice(false, true)), rosa = paint(choice(true, true));
    OpeningShown no = choice(false, true);
    no.yes = false;
    const QRect answers = changed(nate.picture, paint(no).picture);
    check(!answers.isEmpty() && QRect(1460, 580, 432, 192).contains(answers), "opening: YES or NO changes only the two");
    check(!changed(nate.picture.copy(1460, 580, 432, 96), rosa.picture.copy(1460, 580, 432, 96)).isEmpty(), "opening: YES in their own colour");
    check(changed(nate.picture.copy(1460, 676, 432, 96), rosa.picture.copy(1460, 676, 432, 96)).isEmpty(), "opening: ... NO isn't");
    // once picked: no box, nothing to tap, the name goes with them
    OpeningShown picked = choice(true, false);
    picked.says = Says::Nothing;
    const Drawn walks = paint(picked);
    check(walks.targets.at(QPointF(865, 450)).isEmpty() && qAlpha(walks.picture.pixel(960, 900)) == 0, "opening: once picked there is nothing to answer");
    check(qAlpha(walks.picture.pixel(865, 690)) == 255, "opening: ... the name is still there");
    // the cards
    const OpeningShown presents = flight(Opening::CardKind::Presents, "Studio Soul presents"), based = flight(Opening::CardKind::BasedOn, "Based on the work of Game Freak", Fan);
    for (const auto& [name, on] : Sizes)
        for (const OpeningShown* card : {&presents, &based})
        {
            const Drawn d = paint(*card, on);
            check(qAlpha(d.picture.pixel(1, 1)) == 97 && qAlpha(d.picture.pixel(d.picture.width() - 2, d.picture.height() - 2)) == 97, name + ", opening: the veil goes to the window's edges");
            // (whole: the middle's words don't come near the sides)
            const QImage words = d.picture.copy(0, d.picture.height() / 3, 40, d.picture.height() / 3);
            bool clear = true;
            for (int y = 0; y < words.height(); y++)
                for (int x = 0; x < words.width(); x++) clear = clear && qAlpha(words.pixel(x, y)) == 97;
            check(clear, name + ", opening: the card's words fit");
        }
    OpeningShown faint = presents;
    faint.cards[0].opacity = 0.5f;
    check(std::abs(qAlpha(paint(faint).picture.pixel(4, 4)) - 48) <= 1, "opening: a card comes and goes with its veil");
    OpeningShown words = flight(Opening::CardKind::Logo, "Duotone");
    words.logo = QImage();
    check(qAlpha(paint(words).picture.pixel(960, 536)) >= 97 && !changed(paint(words).picture, paint(flight(Opening::CardKind::Logo, "Another")).picture).isEmpty(), "opening: without the logo's file there are its words");
    const OpeningShown skips = flight(Opening::CardKind::Presents, "Studio Soul presents", "", true);
    places(paint(skips, Phone), Phone, {OpeningNames::Skip}, "opening on a phone: ");
    MenuPictures::ClearThisThread();
    paint(choice(false, true));
    const qreal screens = qreal(MenuPictures::ThisThread().bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
    check(screens <= PixelCanvas::MostCovered, "the opening's pieces cover " + std::to_string(screens) + " screens");
}

// Where no ROM can be read the pages are there all the same: our letters, our plates
void ours()
{
    const QByteArray font = qgetenv("DUO_FONT_DIR");
    if (font.isEmpty()) { printf("(DUO_FONT_DIR isn't set: the pages without a ROM aren't drawn)\n"); return; }
    PanelStyle::LoadGameFont(QString::fromUtf8(font));
    check(!PanelStyle::GameFontFamily().isEmpty(), "our font is there");
    DuoGlyph g;
    const RomArt& a = RomArt::StandIn();
    check(a.whole() && a.ours(), "ours is whole");
    for (char32_t c : {U'A', U'g', U'é', U'…', U'₽', U'’'})
        for (int face = 0; face < 3; face++)
        {
            check(a.letter(face, c, g) == RomArt::Letter::Itself, "our font has the sign " + QString::fromUcs4(&c, 1).toStdString());
            int inked = 0;
            for (int i = 0; i < g.wide * g.high; i++) inked += g.shades[i] == 1;
            check(inked > 0 && g.advance > 0 && g.width <= g.wide, "... drawn");
        }
    // A letter is as wide as its widest row, not as its lowest: a p isn't its stem alone (Pixelbasel's own
    // columns; the outlined font draws one further in)
    for (const auto& [c, columns] : std::initializer_list<std::pair<char32_t, int>>{{U'o', 6}, {U'p', 6}, {U'f', 4}, {U'r', 4}, {U'y', 6}, {U'0', 6}, {U'7', 6}, {U'T', 7}, {U'e', 6}})
        for (int face = 0; face < 3; face++)
        {
            a.letter(face, c, g);
            int last = -1;
            for (int i = 0; i < g.wide * g.high; i++) if (g.shades[i] == 1) last = std::max(last, i % g.wide);
            const std::string sign = QString::fromUcs4(&c, 1).toStdString() + " in font " + std::to_string(face);
            check(last == columns - 1 + (face == 2), "our " + sign + " has its last column (" + std::to_string(last) + ")");
            check(g.width > last, "... and it is drawn: " + sign + " is " + std::to_string(g.width) + " wide");
        }
    check(a.letter(0, U'あ', g) == RomArt::Letter::StandIn, "a sign it hasn't got is its \"?\"");
    check(a.part("pill", QSize(120, 38)).size() == QSize(120, 38), "our button in any size");
    g_ours = true;
    saveScreen();
    loadingCover();
    firstStart();
    g_ours = false;
}

void pictures(const QString& dir)
{
    using namespace UiButton;
    const UiPrompt begin{{Start}, "BEGIN"}, back{{B}, "BACK"}, flip{{A}, "ON OR OFF"};
    auto save = [&](const Drawn& d, const char* name) { check(d.picture.save(dir + "/" + name + ".png"), std::string(name) + " is saved"); };
    save(paint(setup(0, 0)), "setup-duotone");
    save(paint(setup(1, 1)), "setup-black2");
    NewGameView custom = setup(2, 0);
    custom.cursor = "newgame.level_cap";
    save(paint(custom, Full, {flip, back, begin}), "setup-custom");
    save(paint(custom, Phone, {}), "setup-custom-phone");
    save(paint(setup(0, 2), Full, {{{Left, Right}, "PICK"}, {{Up, Down}, "ROW"}, begin}), "setup-veteran");
    save(paint(setup(0, 2), Phone, {}), "setup-veteran-phone");
    NewGameView down = setup(0, 2);
    const Drawn ends = paint(down, Phone);
    down.columnAt = ends.leftEnd;
    down.rulesAt = ends.rightEnd;
    down.cursor = "newgame.tepig";
    save(paint(down, Phone), "setup-veteran-down-phone");
    save(paint(setup(0, 0), Phone), "setup-duotone-phone");
    const std::vector<UiPrompt> more = {flip, {{Up, Down}, "SCROLL"}, back, begin};
    save(paint(scrolled(0, "newgame.level_cap"), Full, more), "setup-more");
    save(paint(scrolled(3, "newgame.pocket"), Full, more), "setup-more-down");
    NewGameView on = setup(0, 2);
    for (const char* name : {"newgame.duotone", "newgame.veteran", "newgame.tepig", "newgame.start"})
    {
        on.cursor = name;
        save(paint(on), qPrintable("new-cursor-" + QString(name).mid(8)));
    }
    on.starting = true;
    save(paint(on), "new-starting");
    save(paint(picker(false)), "picker-nate");
    save(paint(picker(true)), "picker-rosa");
    save(paint(picker(false), Phone), "picker-nate-phone");
    save({cover(loading(false, 0)), {}}, "loading");
    save({titled(title()), {}}, "title");
    save({titled(title(), Phone), {}}, "new-title-phone");
    save({cover(loading(true, 0)), {}}, "new-loading-rosa");
    save({cover(loading(false, 0), Phone), {}}, "new-loading-phone");
    // (the mock-ups' own scene behind it; its light and its ring are the app's, not here)
    const QImage scene = mockup("a2/op-scene.png"), air = mockup("a2/op-flight1.png");
    save(paint(choice(false, false), Full, scene), "opening-nate");
    save(paint(choice(true, false), Full, scene), "opening-rosa");
    save(paint(choice(false, true), Full, scene), "opening-ask-nate");
    save(paint(choice(true, true), Full, scene), "opening-ask-rosa");
    save(paint(choice(true, true, Phone), Phone, scene), "new-opening-ask-rosa-phone");
    save(paint(flight(Opening::CardKind::Presents, "Studio Soul presents"), Full, air), "opening-card-presents");
    save(paint(flight(Opening::CardKind::BasedOn, "Based on the work of Game Freak", Fan), Full, air), "opening-card-based");
    save(paint(flight(Opening::CardKind::Logo, "Duotone"), Full, air), "opening-card-logo");
    save(paint(flight(Opening::CardKind::Presents, "Studio Soul presents", "", true), Phone, air), "opening-card-phone");
    const Glass phone275{{2340, 1080}, 2.75, QRectF(54, 17.2, 742.9, 358.3)};
    save(paint(Shown{saves(1)}), "saves-nate");
    save(paint(Shown{saves(0)}), "saves-rosa");
    save(paint(Shown{saves(3)}), "saves-empty");
    save(paint(Shown{saves(1)}, phone275), "saves-nate-phone");
    Shown low{saves(3)};
    low.v.at = 2;
    save(paint(low, phone275), "saves-empty-phone");
    save(paint(Shown{saves(0)}, Phone), "saves-rosa-phone");
    Shown asks{saves(1)};
    asks.v.asks = true;
    save(paint(asks), "new-saves-asks");
    asks.v.onDelete = true;
    save(paint(asks), "new-saves-asks-delete");
    Shown file{saves(3)};
    file.v.saves[3].file = true;
    save(paint(file), "new-saves-file");
    file.v.asks = true;
    save(paint(file), "new-saves-file-asks");
    Shown said{saves(4)};
    said.v.notice = "Save 5 deleted (kept as Duotone.slot5.sav.deleted-20261227-095500).";
    save(paint(said), "new-saves-notice");
    save(paint(Shown{saves(1), {35, true, true}}), "new-saves-hidden");
    save(paint(Shown{saves(2), {0, true, false}}), "new-saves-muted");
    if (!PanelStyle::GameFontFamily().isEmpty())
    {
        g_ours = true;
        save(paint(Shown{saves(1)}), "new-saves-without-rom");
        g_ours = false;
        using Page = FirstStartView::Page;
        const FirstStartView asks_ = first(Page::Asks), wrong = first(Page::Asks, "That's Pokémon White 2: Duotone needs Pokémon Black 2 (US / Europe)."),
                             works = first(Page::Works, "Checking your Pokémon Black 2"), failed = first(Page::Failed, "There isn't enough free space: Duotone needs about 2 GB free to set itself up.");
        save(paint(asks_), "first-pick");
        save(paint(wrong), "first-pick-wrong");
        save(paint(works), "first-working");
        save(paint(failed), "first-error");
        for (const auto& [v, name] : {std::pair{asks_, "new-first-pick-phone"}, {wrong, "new-first-pick-wrong-phone"}, {works, "new-first-working-phone"}, {failed, "new-first-error-phone"}})
        {
            FirstStartView there = v;
            if (!there.folder.isEmpty()) there.folder = "/storage/emulated/0/Android/data/com.duotone/files";
            Drawn d{QImage(Phone.pixels, QImage::Format_ARGB32_Premultiplied), {}};
            d.picture.setDevicePixelRatio(Phone.density);
            QPainter p(&d.picture);
            FirstStartLook::Paint(p, Phone.window(), there, prompts({}), d.targets, true);   // (nothing to press there)
            p.end();
            save(d, name);
        }
        FirstStartView again = asks_, far = wrong, starting = first(Page::Works), bare = asks_, told = failed;
        again.onRetry = true;
        far.error = QString::fromUtf8(Longest);
        far.folder = "/Volumes/Games/Library/Application Support/A folder with a long name/Duotone";
        starting.progress = 0;
        bare.logo = QImage();
        told.error = "Duotone couldn't write into its own folder:\n" + far.folder + " (the disk is read-only, or another program keeps the file open)";
        save(paint(again), "new-first-look-again");
        save(paint(far), "new-first-long");
        save(paint(starting), "new-first-starting");
        save(paint(bare), "new-first-without-logo");
        save(paint(told), "new-first-error-long");
    }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    cursor();
    runner();
    scroll();
    kept();
    behind();
    saveScreen();
    loadingCover();
    titleScreen();
    opening();
    ours();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES")) pictures(qEnvironmentVariable("DUO_LOOK_PICTURES"));
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be: " + QString::fromUtf8(QJsonDocument(art().report()["mistakes"].toArray()).toJson(QJsonDocument::Compact)).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
