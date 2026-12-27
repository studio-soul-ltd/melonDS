/*
    Duotone: the pages before the game in the new look (NewGameSetupLook.h, CharacterPickerLook.h, SaveSelectLook.h, LoadingLook.h, TitleLook.h; Duotone
    docs/UI_LOOK_BUILD.md), alone, without a game behind them:
      - everything that can be picked has its place to tap, inside the window at every size, none too near
        another for a finger; a rule only where it can be switched;
      - what the controller is on is drawn over the page and changes nothing else; the runner too;
      - more than five rules scroll; one paint keeps no more than a screen may;
      - a phone's page keeps to its clear area, the picture behind it goes to the window's edges.

      - the save screen's buttons in each state, every line it can say, a long name; hidden, only its volume
        answers; the volume's steps; the pages with our own font and plates, where no ROM can be read.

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
#include "MenuPictures.h"
#include "LoadingLook.h"
#include "NewGameSetupLook.h"
#include "PanelStyle.h"
#include "SaveSelectLook.h"
#include "TitleLook.h"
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
    UiPage page(p, on.room.isEmpty() ? on.window() : on.room, parts(), rosa, d.targets, true);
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
    v.logo = mockup("c-logo140.png");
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
    UiPage page(p, on.room.isEmpty() ? on.window() : on.room, parts(), s.v.rosa, d.targets, true);
    std::vector<UiPrompt> tips = {{{A}, s.v.saves[s.v.picked].saved ? "PLAY" : "NEW GAME"}};
    if (s.v.saves[s.v.picked].file) tips.push_back({{X}, "DELETE"});
    tips.push_back({{Y}, "HIDE"});
    if (s.v.asks) tips = {{{Left, Right}, "CHOOSE"}, {{A}, "OK"}, {{B}, "KEEP IT"}};
    if (!s.volume.hidden) SaveLook::Paint(page, s.v, prompts(tips));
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

void saveScreen()
{
    const QStringList slots_ = {"saves.slot.1", "saves.slot.2", "saves.slot.3", "saves.slot.4", "saves.slot.5", "saves.slot.6"}, volume = {"saves.mute", "saves.volume", "saves.hide"};
    for (const auto& [name, on] : Sizes)
    {
        const std::string where = name + ", saves: ";
        for (int i = 0; i < 4; i++)
        {
            Shown s{saves(i)};
            const bool saved = i < 3;
            const Drawn d = paint(s, on);
            places(d, on, slots_ + volume + (saved ? QStringList{"saves.play", "saves.delete"} : QStringList{"saves.play"}), where);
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
        check(!changed(paint(base).picture, paint(s).picture).isEmpty(), std::string("the save screen shows ") + what);
    };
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
    longest.v.saves[1].party.clear();
    paint(longest);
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
    v.logo = mockup("c-logo480.png");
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
    v.logo = mockup("c-logo480.png");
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
    TitleLook::Paint(p, on.window(), on.room.isEmpty() ? on.window() : on.room, art(), v, prompts({{{UiButton::Start}, ""}}));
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
    check(a.letter(0, U'あ', g) == RomArt::Letter::StandIn, "a sign it hasn't got is its \"?\"");
    check(a.part("pill", QSize(120, 38)).size() == QSize(120, 38), "our button in any size");
    g_ours = true;
    saveScreen();
    loadingCover();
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
    const Glass phone275{{2340, 1080}, 2.75, QRectF(54, 17.2, 742.9, 358.3)};
    save(paint(Shown{saves(1)}), "saves-nate");
    save(paint(Shown{saves(0)}), "saves-rosa");
    save(paint(Shown{saves(3)}), "saves-empty");
    save(paint(Shown{saves(1)}, phone275), "saves-nate-phone");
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
    ours();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES")) pictures(qEnvironmentVariable("DUO_LOOK_PICTURES"));
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be: " + QString::fromUtf8(QJsonDocument(art().report()["mistakes"].toArray()).toJson(QJsonDocument::Compact)).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
