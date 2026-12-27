/*
    Duotone: what the pages before the game show in their tests, and their paint (BeforeGameTests.h). GPL-3.0, like
    melonDS.
*/
#include "BeforeGameTests.h"

#include "GameData.h"

char16_t GameData::GlyphCode(char32_t c) { return c == U'\u2605' ? 0x2473 : char16_t(c); }   // (one of GameData.cpp's)

namespace BeforeGameTests
{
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

QImage logo(int wide)
{
    const QImage img = mockup(QString("c-logo%1.png").arg(wide));
    return img.isNull() ? plain({wide, wide * 7 / 32}, QColor(120, 90, 200)) : img;
}

QImage still()
{
    static const QImage img = [] { const QImage m = mockup("a2/kyurem-front.png"); return m.isNull() ? plain({640, 360}, QColor(40, 90, 160)) : m; }();
    return img;
}

// ---- the new-game setup and its picker ----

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

Drawn paint(const NewGameView& v, const Glass& on, const std::vector<UiPrompt>& tips)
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

Drawn paint(const PickerView& v, const Glass& on)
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

static SaveView::Mon mon(const char* name, int level)
{
    const QImage icon = mockup("c-pi-" + QString(name).toLower() + ".png");
    return {name, QString("Lv.%1").arg(level), icon.isNull() ? plain({32, 32}, QColor(90, 180, 90)) : icon.copy(0, 0, 32, 32)};
}

DeleteWord written(const char* typed, const char* name)
{
    DeleteWord w = DeleteWord::For(name, DeleteWord::Keys::Ours);
    for (const char* c = typed; *c; c++) w.type(QChar(*c));
    return w;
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

Drawn paint(const Shown& s, const Glass& on)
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
    if (s.v.asks) tips = {{{}, "TYPE THE NAME"}, {{B}, "KEEP IT"}};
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

QImage cover(const LoadingView& v, const Glass& on)
{
    QImage picture(on.pixels, QImage::Format_ARGB32_Premultiplied);
    picture.setDevicePixelRatio(on.density);
    picture.fill(0);
    QPainter p(&picture);
    LoadingLook::Paint(p, on.window(), parts(), v);
    p.end();
    return picture;
}

// ---- the title ----

TitleView title(bool ours)
{
    TitleView v;
    v.logo = logo(480);
    v.ours = ours;
    v.kyurem = still();
    return v;
}

QImage titled(const TitleView& v, const Glass& on)
{
    QImage picture(on.pixels, QImage::Format_ARGB32_Premultiplied);
    picture.setDevicePixelRatio(on.density);
    picture.fill(0);
    QPainter p(&picture);
    TitleLook::Paint(p, on.window(), on.place(), art(), v, prompts({{{UiButton::Start}, ""}}));
    p.end();
    return picture;
}

// ---- the first start ----

FirstStartView first(FirstStartView::Page page, const QString& says)
{
    FirstStartView v;
    v.page = page;
    (page == FirstStartView::Page::Works ? v.step : v.error) = says;
    v.progress = 23;
    if (page == FirstStartView::Page::Asks) v.folder = "~/Documents/Duotone";
    v.logo = logo(360);
    return v;
}

Drawn paint(const FirstStartView& v, const Glass& on)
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

// ---- the opening ----

OpeningShown::Figure stands(bool girl, const Glass& on)
{
    const double k = on.window().height() / 1080, x = girl ? 865 : 1416, y = girl ? 601.4 : 523, h = girl ? 360 : 334, w = girl ? 312 : 288;
    const QPointF feet(on.window().center().x() + (x - 960) * k, y * k);   // (the picture's height is the window's)
    return {girl ? Opening::Role::Girl : Opening::Role::Boy, QRectF(feet.x() - w * k / 2, feet.y() - h * k * 0.9, w * k, h * k)};
}

OpeningShown choice(bool girl, bool asks, const Glass& on)
{
    OpeningShown v;
    v.figures = {stands(false, on), stands(true, on)};
    v.chosen = girl ? Opening::Role::Girl : Opening::Role::Boy;
    v.name = girl ? "Rosa" : "Nate";
    v.says = asks ? OpeningShown::Says::Ask : OpeningShown::Says::Pick;
    return v;
}

OpeningShown flight(Opening::CardKind kind, const char* line, const char* small, bool phone)
{
    OpeningShown v;
    v.cards = {{kind, 1, line, QString::fromUtf8(small)}};
    v.logo = logo(480);
    v.skip = phone;
    return v;
}

Drawn paint(const OpeningShown& v, const Glass& on, const QImage& behind)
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
}
