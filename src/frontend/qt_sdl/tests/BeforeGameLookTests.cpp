/*
    Duotone: the pages before the game in the new look (NewGameSetupLook.h, CharacterPickerLook.h; Duotone
    docs/UI_LOOK_BUILD.md), alone, without a game behind them:
      - everything that can be picked has its place to tap, inside the window at every size, none too near
        another for a finger; a rule only where it can be switched;
      - what the controller is on is drawn over the page and changes nothing else; the runner too;
      - more than five rules scroll; one paint keeps no more than a screen may;
      - a phone's page keeps to its clear area, the picture behind it goes to the window's edges.

        cmake --build <build> --target duotone-beforegamelook-tests && [DUO_ROM=<ROM>] <build>/duotone-beforegamelook-tests
        (Duotone: make emulator-look-test)

    DUO_MOCKUPS=<the mock-ups' art folder> and DUO_LOOK_PICTURES=<folder>: the approved pictures' own content
    is drawn and saved, to be laid beside them. Prints each failure and "N checks, M failed"; exit 1 when any
    failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "CharacterPickerLook.h"
#include "MenuPictures.h"
#include "NewGameSetupLook.h"
#include "TouchControls.h"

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
    v.logo = mockup("c-logo140.png");
    return v;
}

NewGameView scrolled(int first, const QString& cursor)
{
    NewGameView v = setup(2, 0);
    const NewGameView::Rule pocket = v.rules.back();
    v.rules.pop_back();
    for (int i = 0; i < 3; i++) v.rules.push_back({"newgame.later" + QString::number(i), "A later rule", "What it does, in one line.", true, true});
    v.rules.push_back(pocket);
    v.first = first;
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
            for (int i = 0; i < 4; i++) p.runs[who].push_back(run.isNull() ? plain({32, 32}, QColor(60 + 40 * i, 200, 60)) : run.copy(32 * i, 0, 32, 32));
        }
        return p;
    }();
    return a;
}

struct Drawn { QImage picture; UiTargets targets; };

// a window or a phone: its screen's pixels, how many a window unit is, where the page may be
struct Glass
{
    QSize pixels;
    qreal density = 1;
    QRectF room = {};
    QRectF window() const { return QRectF(QPointF(), QSizeF(pixels) / density); }
};
const Glass Full{{1920, 1080}};
// (2340 x 1080 at density 3, the lead's cutout and corners: TouchControls::ContentArea)
const Glass Phone{{2340, 1080}, 3, QRectF(54, 17.2, 702.9, 325.6)};

template <typename View, typename Paint>
Drawn paint(View v, const Glass& on, bool rosa, const UiPrompts& tips, const Paint& draw)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFFFF00FF);
    v.behind = {still(), on.window()};
    QPainter p(&d.picture);
    UiPage page(p, on.room.isEmpty() ? on.window() : on.room, art(), rosa, d.targets, true);
    BeforeGame::Around(p, page, v.behind);
    draw(page, v, tips);
    return d;
}

Drawn paint(const NewGameView& v, const Glass& on = Full, const std::vector<UiPrompt>& tips = {{{UiButton::A}, "CHOOSE"}, {{UiButton::Right}, "RULES"}, {{UiButton::Start}, "BEGIN"}})
{
    return paint(v, on, false, prompts(tips), NewGameLook::Paint);
}

Drawn paint(const PickerView& v, const Glass& on = Full)
{
    return paint(v, on, v.rosa, prompts({{{UiButton::Left, UiButton::Right}, "CHOOSE"}, {{UiButton::A}, "BEGIN"}}), PickerLook::Paint);
}

PickerView picker(bool rosa)
{
    PickerView v;
    v.rosa = rosa;
    v.art = &players();
    v.logo = mockup("c-logo140.png");
    return v;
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
                const Drawn d = paint(setup(preset, start), on);
                const std::string where = name + ", preset " + std::to_string(preset) + ", start " + std::to_string(start) + ": ";
                places(d, on, always + (preset == 2 ? rules : QStringList()) + (start == 2 ? mons : QStringList()), where);
                if (preset != 2) check(d.targets.rect("newgame.affixes").isEmpty(), where + "a rule is no switch here");
                if (start != 2) check(d.targets.rect("newgame.tepig").isEmpty(), where + "no Pokemon to pick here");
            }
        places(paint(picker(false), on), on, {"picker.nate", "picker.rosa", "picker.start"}, name + ": ");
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
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES")) pictures(qEnvironmentVariable("DUO_LOOK_PICTURES"));
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be: " + QString::fromUtf8(QJsonDocument(art().report()["mistakes"].toArray()).toJson(QJsonDocument::Compact)).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
