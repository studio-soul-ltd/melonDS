/*
    Duotone: Options in the new look (MenuOptionsLook.h; Duotone docs/UI_LOOK_BUILD.md): its page alone, without a
    game behind it:
      - every tab, row, value, arrow, bar and sign has its place to tap, inside the window at every size, none too
        near another for a finger; a value's place is where its word stands, whatever its words are;
      - everything a row says is on it, and in its piece's key: whatever changes alone changes the picture;
      - a move draws two rows and the help, a list on its way stays between its ends;
      - what one paint keeps stays within what a screen may; every word fits its place.

        cmake --build <build> --target duotone-optionslook-tests && [DUO_ROM=<ROM>] <build>/duotone-optionslook-tests
        (Duotone: make emulator-look-test)

    With DUO_LOOK_PICTURES = a folder it saves the approved pictures' own states to lay beside them. Prints each
    failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <functional>

#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "BagShapesTests.h"
#include "MenuOptionsLook.h"
#include "MenuPictures.h"
#include "UiScroll.h"

namespace
{
using Kind = OptionRow::Kind;
enum { Game, Battle, Sound, Video, Controls, More };

OptionRow choice(const char* key, const QString& name, const QStringList& values, int value) { return {Kind::Choice, key, name, {}, values, value, true}; }
OptionRow onOff(const char* key, const QString& name, bool on = true) { return choice(key, name, {"ON", "OFF"}, on ? 0 : 1); }
OptionRow step(const char* key, const QString& name, const QStringList& values, int value) { return {Kind::Step, key, name, {}, values, value, true}; }
OptionRow level(const char* key, const QString& name, int value) { return {Kind::Level, key, name, {}, {}, value, true}; }
OptionRow action(const char* key, const QString& name, const QString& does) { return {Kind::Action, key, name, {}, {does}, 0, true}; }
OptionRow locked(OptionRow row, const QString& tag = "SET AT NEW GAME") { row.on = false; row.tag = tag; return row; }

struct Page { int tab; std::vector<OptionRow> rows; };

const Page GamePage = {Game,
    {choice("text_speed", "TEXT SPEED", {"SLOW", "MID", "FAST"}, 1), onOff("skip_title", "SKIP THE TITLE"), choice("save_before_ir", "SAVE BEFORE CONNECTING", {"SAVE", "NO SAVE"}, 0),
     onOff("sprite_credits", "HOLD A SPRITE TO SEE ITS ARTISTS"), action("pick_lesson", "SHOW THE PICK-FOUR TUTORIAL AGAIN", "SHOW AGAIN"), locked(onOff("affixes", "AFFIXES AND RARITY")), locked(onOff("level_cap", "LEVEL CAP"))}};
const Page BattlePage = {Battle,
    {onOff("battle_scene", "BATTLE SCENE"), locked(choice("battle_style", "BATTLE STYLE", {"SHIFT", "SET"}, 1), "ALWAYS SET"), onOff("direct_battle", "DIRECT BATTLE CONTROLS"),
     onOff("targets_circle", "TARGETS NEXT TO THE CIRCLE", false), step("hp_boxes", "HP BOX SIZE", {"AUTO", "SMALL", "NORMAL", "LARGE", "EXTRA LARGE"}, 2), locked(onOff("numbers", "BATTLE PANEL NUMBERS")), locked(onOff("pick_four", "PICK FOUR"))}};
const Page SoundPage = {Sound, {choice("sound", "SOUND", {"STEREO", "MONO"}, 0), level("master_volume", "MASTER VOLUME", 80), level("music_volume", "MUSIC", 70), level("effects_volume", "SOUND EFFECTS AND CRIES", 100)}};
// gl: OpenGL draws the 3D; without it what needs it can't be changed
Page videoPage(bool gl = true, bool world = true)
{
    auto needs = [&](OptionRow row, bool on, const QString& why) { return on ? row : locked(row, why); };
    const QStringList strengths = {"OFF", "SUBTLE", "STRONG"}, pieces = QStringList{"SAME"} + strengths;
    const QString no = gl ? "WORLD EFFECTS IS OFF" : "OPENGL ONLY";
    return {Video,
            {choice("renderer", "3D RENDERER", {"SOFTWARE", "OPENGL"}, gl), needs(step("resolution", "INTERNAL RESOLUTION", {"1x (256 x 192)", "4x (1024 x 768)", "8x (2048 x 1536)"}, 1), gl, no),
             needs(onOff("better_polygons", "IMPROVED POLYGON SPLITTING", false), gl, no), choice("fast_forward", "FAST FORWARD SPEED", {"2x", "3x", "4x", "MAX"}, 1), onOff("vsync", "VSYNC"), onOff("battle_effects", "BATTLE EFFECTS"),
             onOff("animated_selection", "ANIMATED SELECTION"), choice("selection_colour", "SELECTION COLOR", {"MY CHARACTER", "CLASSIC"}, 0), needs(choice("world_effects", "WORLD EFFECTS", strengths, 1), gl, no),
             needs(choice("window_light", "WINDOW LIGHT", pieces, 0), gl && world, no), needs(choice("people_shadows", "PEOPLE'S SHADOWS INDOORS", pieces, 2), gl && world, no), needs(choice("room_darkness", "ROOM DARKNESS", pieces, 3), gl && world, no)}};
}
Page controlsPage(bool phone = false)
{
    Page p = {Controls,
              {onOff("stick", "ANALOG STICK"), choice("stick_side", "STICK", {"LEFT", "RIGHT"}, 0), step("dead_zone", "DEAD ZONE", {"5%", "15%", "50%"}, 1), onOff("push_strength", "LIGHT PUSH TURNS, FULL PUSH RUNS"),
               onOff("exact_ff", "FAST FORWARD: ONE TAP = ONE TILE", false)}};
    if (!phone) p.rows.insert(p.rows.begin(), action("key_bindings", "KEYS AND BUTTONS", "CHANGE"));
    else
        for (const OptionRow& row : {choice("pad_letters", "CONTROLLER A B X Y", {"BY PLACE", "BY LETTER"}, 0), onOff("pad_hides_touch", "HIDE BUTTONS WITH A CONTROLLER"),
                                     choice("touch_stick", "ON-SCREEN LEFT", {"D-PAD", "STICK", "FIXED STICK"}, 1), choice("touch_look", "STICK LOOK", {"GLASS", "DUO"}, 0)})
            p.rows.push_back(row);
    return p;
}
const Page MorePage = {More, {action("debug_report", "DEBUG REPORT", "SAVE"), action("battle_log", "BATTLE LOG", "SAVE"), action("credits", "CREDITS", "OPEN")}};

OptionsView view(const Page& page, int picked = 0, const QString& help = "Fast prints a whole box at once.", int high = PixelCanvas::High)
{
    OptionsView v;
    v.tab = page.tab;
    v.all = int(page.rows.size());
    const int rows = OptionsLook::List(high).rows;
    v.top = std::max(0, picked - rows + 1);
    for (int i = v.top; i < v.all && i < v.top + rows; i++) v.rows.push_back(page.rows[i]);
    v.picked = picked - v.top;
    v.help = help;
    return v;
}

struct Drawn { QImage picture; UiTargets targets; };
Drawn paint(const OptionsView& v, QSize size = {1920, 1080}, bool phone = false)
{
    using namespace UiButton;
    Drawn d{QImage(size, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), size), art(), false, d.targets, true);
    const bool does = v.picked >= 0 && v.rows[v.picked].kind == Kind::Action;
    OptionsLook::Paint(p, page, art(), v, prompts(phone ? std::vector<UiPrompt>{} : std::vector<UiPrompt>{{{Up, Down}, "CHOOSE"}, does ? UiPrompt{{A}, v.rows[v.picked].values[0]} : UiPrompt{{Left, Right}, "CHANGE"}, {{L, R}, "TABS"}, {{B}, "BACK"}}));
    return d;
}

QStringList namesOf(const OptionsView& v)
{
    QStringList names = {"options.close", "options.back"};
    for (const char* tab : {"game", "battle", "sound", "video", "controls", "more"}) names << QString("options.tab.") + tab;
    for (const OptionRow& row : v.rows)
    {
        if (row.kind == Kind::Choice) for (int i = 0; i < row.values.size(); i++) names << QString("options.set.%1.%2").arg(row.key).arg(i);
        else if (row.kind == Kind::Action) names << "options.do." + row.key;
        else names << "options.less." + row.key << "options.more." + row.key << (row.kind == Kind::Step ? "options.next." : "options.bar.") + row.key;
    }
    return names;
}

const std::vector<std::pair<std::string, OptionsView>>& pages()
{
    static const std::vector<std::pair<std::string, OptionsView>> all = {{"game", view(GamePage)}, {"battle", view(BattlePage)}, {"sound", view(SoundPage)}, {"video", view(videoPage())}, {"video, its end", view(videoPage(), 11)},
                                                                         {"video without OpenGL", view(videoPage(false), 11)}, {"controls", view(controlsPage())}, {"a phone's controls", view(controlsPage(true), 8)}, {"more", view(MorePage)}};
    return all;
}

void taps()
{
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080), QSize(869, 400)})
        for (const auto& [what, v] : pages())
        {
            const std::string where = std::to_string(size.width()) + " x " + std::to_string(size.height()) + ", " + what + ": ";
            const UiTargets at = paint(v, size).targets;
            for (const QString& name : namesOf(v))
            {
                const QRectF r = at.rect(name);
                check(!r.isEmpty() && QRectF(QPointF(), size).contains(r) && at.at(r.center()) == name, where + name.toStdString());
            }
            for (const OptionRow& row : v.rows)
            {
                const QRectF r = at.rect("options.row." + row.key);
                check(at.at(QPointF(r.left() + r.width() / 5, r.center().y())) == "options.row." + row.key, where + "a row's name is the row's own: " + row.key.toStdString());
            }
            for (const char* name : {"options.close", "options.back"}) check(at.rect("options.window").contains(at.rect(name)), where + name + " stands on the page");
            check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
            check(at.at(QPointF(2, size.height() / 2)).isEmpty(), where + "beside it is nothing of it");
        }
}

// On a phone all is larger, on fewer rows: the rows whole, in order, over the foot; every word can be read
void onPhones()
{
    const std::pair<const char*, std::function<OptionsView(int)>> tabs[] = {
        {"game", [](int high) { return view(GamePage, 6, "Chosen when the game was started, kept for this save.", high); }},
        {"sound", [](int high) { return view(SoundPage, 1, "The game's music.", high); }},
        {"video", [](int high) { return view(videoPage(), 0, "OpenGL draws at a higher resolution and shows Duotone's effects.", high); }},
        {"video, its end", [](int high) { return view(videoPage(), 11, "Rooms darker and warmer, so their light shows. Off: as bright as in the game. Same: as World effects.", high); }},
        {"video, no world effects", [](int high) { return view(videoPage(true, false), 11, "Rooms darker and warmer, so their light shows. Off: as bright as in the game. Same: as World effects.", high); }},
        {"video, no OpenGL", [](int high) { return view(videoPage(false), 2, "Cleaner edges (OpenGL).", high); }},
        {"controls", [](int high) { return view(controlsPage(true), 7, "The D-pad, a stick where your thumb lands, or a stick that stays put.", high); }},
        {"more", [](int high) { return view(MorePage, 0, "Saves what happened for a bug report.", high); }}};
    for (const Phone& phone : phones())
        for (const auto& [name, make] : tabs)
        {
            OptionsView v;
            UiScroll more;
            const auto draw = [&, &tab = make](QPainter& p, UiPage& page) {
                v = tab(page.high());
                const OptionsLook::List list(page.high());
                OptionsLook::Paint(p, page, art(), v, prompts({}));
                more.paint(page, list.at(v.all) | list.bar(), {qreal(v.all), qreal(list.rows), qreal(v.top)}, 0, true);
            };
            const OnPhone was = onPhone(phone, false, true, draw), now = onPhone(phone, false, false, draw);
            const OptionsLook::List list(now.high);
            const std::string where = std::string(phone.name) + ", " + name + ": ";
            onThePhone(phone, now, where);
            readable(phone, draw, where);
            check(phone.larger ? list.rows == 5 : list.rows == 7, where + std::to_string(list.rows) + " rows of the list");
            check(more.state()["shown"].toBool() == (v.all > list.rows), where + "the sign that it scrolls");
            for (const QString& target : namesOf(v))
            {
                const QRectF r = now.targets.rect(target);
                check(!r.isEmpty() && phone.room.contains(r) && now.targets.at(r.center()) == target, where + target.toStdString());
            }
            qreal end = now.targets.rect("options.tab.game").bottom();
            for (const OptionRow& row : v.rows)
            {
                const QRectF r = now.targets.rect("options.row." + row.key);
                check(r.top() >= end && r.bottom() <= now.targets.rect("options.close").top(), where + row.key.toStdString() + " under the one before, over the foot");
                end = r.bottom();
                if (const QRectF old = was.targets.rect("options.row." + row.key); phone.larger && !old.isEmpty()) check(r.width() > old.width() * 1.12, where + row.key.toStdString() + " is larger");
            }
            if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty()) check(now.picture.save(dir + "/options-" + QString(name).remove(',').replace(' ', '-') + "-" + QString(phone.name).remove(' ').remove(',') + ".png"), where + "its picture");
        }
}

void kept()
{
    for (const auto& [what, v] : pages())
    {
        MenuPictures::ClearThisThread();
        paint(v);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, what + ": " + std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
        printf("%s: %d pieces cover %.2f screens\n", what.c_str(), c.kept, screens);
    }
}

// Whatever the page says shows, each by itself (a key that forgot one would show the old picture)
struct Fact { const char* what; std::function<void(OptionsView&)> change; bool game = false; };   // game: only with the ROM's letters
void differ(const OptionsView& v, const std::vector<Fact>& all, const std::string& where)
{
    const Drawn before = paint(v);
    for (const Fact& f : all)
    {
        if (f.game && !art().whole()) continue;
        OptionsView now = v;
        f.change(now);
        check(!changed(before.picture, paint(now).picture).isNull(), where + f.what);
    }
}

void facts()
{
    differ(view(GamePage),
           {{"the tab", [](OptionsView& v) { v.tab = Sound; }, true}, {"a row's name", [](OptionsView& v) { v.rows[1].name = "SKIP IT"; }, true}, {"the value that is set", [](OptionsView& v) { v.rows[1].value = 1; }},
            {"a value's word", [](OptionsView& v) { v.rows[1].values[1] = "NO"; }, true}, {"that a row is locked", [](OptionsView& v) { v.rows[1].on = false; }}, {"why", [](OptionsView& v) { v.rows[5].tag = "ALWAYS ON"; }, true},
            {"what an action does", [](OptionsView& v) { v.rows[4].values[0] = "OPEN"; }, true}, {"that an action can't be done", [](OptionsView& v) { v.rows[4].on = false; }}, {"the picked row", [](OptionsView& v) { v.picked = 1; }},
            {"a locked one that is picked", [](OptionsView& v) { v.picked = 5; }}, {"the help", [](OptionsView& v) { v.help = "Other words."; }, true}, {"a row fewer", [](OptionsView& v) { v.rows.pop_back(); v.all--; }}},
           "game: ");
    differ(view(BattlePage), {{"the value between its arrows", [](OptionsView& v) { v.rows[4].value = 3; }, true}}, "battle: ");
    differ(view(SoundPage), {{"a level", [](OptionsView& v) { v.rows[1].value = 70; }}, {"the picked one's", [](OptionsView& v) { v.picked = 1; }}, {"none at all", [](OptionsView& v) { v.rows[2].value = 0; }}}, "sound: ");
    // a level's blocks are lit from the left
    if (const Drawn d = paint(view(SoundPage)); true)
    {
        auto lit = [&](int row, int block) { return d.picture.pixel(1080 + block * 64, 136 + row * 96 + 40) == UiInks::Row(UiState::Plain).letter; };
        check(lit(1, 7) && !lit(1, 8) && lit(2, 6) && !lit(2, 7) && lit(3, 9), "80, 70 and 100 are eight, seven and ten blocks");
    }
}

void moves()
{
    const OptionsView v = view(videoPage(), 2);
    OptionsView next = v;
    next.picked = 3;
    const Drawn a = paint(v), b = paint(next);
    const QRect r = changed(a.picture, b.picture);
    check(!r.isNull() && (a.targets.rect("options.row.better_polygons") | a.targets.rect("options.row.fast_forward")).toAlignedRect().contains(r), "a move changes the two rows alone");

    // on its way: half a row up, one row more in view
    OptionsView half = v;
    half.rows.push_back(videoPage().rows[7]);
    half.pushed = 0.5;
    const Drawn at = paint(half);
    const QRect way = changed(at.picture, a.picture);
    // where the list ends: the arrow over it once it has moved, the one under it until its end
    const OptionsView from = view(videoPage(), 0), end = view(videoPage(), 11);
    auto arrow = [](const OptionsView& v, int y) { return paint(v).picture.copy(1828, y, 32, 32); };
    if (art().whole())
        check(arrow(from, 152) != arrow(end, 152) && arrow(from, 768) != arrow(end, 768) && arrow(from, 768) != arrow(from, 152), "a list that scrolls shows which way there is more");
    const OptionsLook::List seven(PixelCanvas::High);
    check(seven.rows == 7 && seven.step == 96, "the approved page has seven rows");
    const QRect list = seven.at(12) | seven.bar();   // (the arrow over it comes when it leaves its start)
    check(!way.isNull() && list.contains(way), "a list on its way stays between its ends");
    check(at.targets.rect("options.row.vsync").y() < a.targets.rect("options.row.vsync").y() && !at.targets.rect("options.row.selection_colour").isEmpty(), "and its rows are felt where they are");
}

// The longest words the page has to hold (MenuOptions.cpp)
void words()
{
    if (!art().whole()) return;
    for (const char* help : {"How fast messages print. Slow is the speed Black 2 shipped with; Fast prints a whole box at once.",
                             "The first Pokémon of your party walks behind you. Face it and press A, or tap it, to see how it feels.",
                             "The \"Played VGC-style battles before?\" question and its tutorial come back before your next Pick four.",
                             "The sunbeams through a room's windows and the light on its floor. Same: as strong as World effects.",
                             "Soft ones on the floor, away from a room's windows. Same: as strong as World effects.",
                             "Rooms darker and warmer, so their light shows. Off: as bright as in the game. Same: as World effects.",
                             "See-through glass, or Duotone's dark card with a blue-to-pink rim."})
        paint(view(GamePage, 0, QString::fromUtf8(help)));
    paint(view({Game, {locked(onOff("pocket", "POCKET DIMENSION (WIP)")), onOff("follower", "FOLLOWER"), step("resolution", "INTERNAL RESOLUTION", {"8x (2048 x 1536)"}, 0), step("hp_boxes", "HP BOX SIZE", {"EXTRA LARGE"}, 0)}}));
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    onPhones();
    kept();
    facts();
    moves();
    words();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
    {
        const std::map<const char*, OptionsView> all = {
            {"options-game", view(GamePage, 0, "How fast messages print. Slow is the speed Black 2 shipped with; Fast prints a whole box at once.")},
            {"options-battle", view(BattlePage, 4, "The battle's HP boxes, bars and party balls (Auto: bigger on a phone).")}, {"options-sound", view(SoundPage, 2, "The game's music.")},
            {"options-video", view(videoPage(), 1, "The 3D's size (OpenGL).")}, {"options-video-down", view(videoPage(), 8, "Light and weather drawn over the map.")}, {"options-video-end", view(videoPage(), 11, "Rooms darker and warmer, so their light shows. Off: as bright as in the game. Same: as World effects.")},
            {"options-video-no-opengl", view(videoPage(false), 1, "The 3D's size (OpenGL).")}, {"options-video-no-world", view(videoPage(true, false), 11, "Rooms darker and warmer, so their light shows. Off: as bright as in the game. Same: as World effects.")},
            {"options-controls", view(controlsPage(), 4, "Light push turns, a medium one walks, a full one runs.")}, {"options-more", view(MorePage, 0, "Saves what happened for a bug report.")}, {"options-locked", view(GamePage, 5, "Chosen when the game was started, kept for this save.")}};
        for (const auto& [name, v] : all) check(paint(v).picture.save(dir + "/" + name + ".png"), std::string(name) + " is saved");
        check(paint(view(controlsPage(true), 7, "The D-pad, a stick where your thumb lands, or a stick that stays put."), {1920, 1080}, true).picture.save(dir + "/options-controls-phone.png"), "a phone's controls are saved");
    }
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
