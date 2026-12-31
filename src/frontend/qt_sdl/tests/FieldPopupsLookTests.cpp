/*
    Duotone: the map's talk and what pops up beside it in the new look (SpeechLook.h, FieldPopupsLook.h; Duotone
    docs/UI_LOOK_BUILD.md), alone, without a game behind it:
      - the talk stands where it is approved, at every size; a line too long for it goes on in the next, a third one
        makes it higher, the tail points at the speaker and never leaves the box's straight edge;
      - every answer has its place to tap, clear of the talk, or is counted in "3 more"; the one picked always shows;
      - a phone's round menu button is never on an answer or the talk, at every height a phone has;
      - what was found and a note keep clear of the talk;
      - what a phone must keep in memory for them is within what a screen may.

        cmake --build <build> --target duotone-popupslook-tests && [DUO_ROM=<ROM>] <build>/duotone-popupslook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures; DUO_LOOK_MAP=<png>: on that map)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <functional>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "FieldPopupsLook.h"
#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "RoundMenuLook.h"
#include "SpeechLook.h"
#include "TouchControls.h"

bool TouchControls::PhoneLayout() { return false; }

using namespace FieldPopupsLook;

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

const Glass& desk()
{
    static const Glass d = WindowGlass({1920, 1080});
    return d;
}

// All that can be up at once, drawn in the app's order
struct Scene
{
    std::optional<SpeechLook::View> talk;
    std::optional<Answers> answers;
    std::optional<Lesson> lesson;
    std::optional<Item> item;
    std::optional<Note> note;
    bool rosa = false;
};

struct Drawn
{
    QImage picture;
    SpeechLook::Placed talk;
    QRectF box, tail, item, note;   // window units
    std::vector<QRectF> rows;
};

KeyBindings::Hint hint(int action)
{
    KeyBindings::Hint h;
    h.name = action % 2 ? "X" : "Z";
    return h;
}

Drawn paint(const Scene& s, const Glass& on = desk())
{
    Drawn d;
    d.picture = QImage(on.pixels, QImage::Format_ARGB32_Premultiplied);
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    if (const QImage map(qEnvironmentVariable("DUO_LOOK_MAP")); !map.isNull()) p.drawImage(on.window(), map);
    UiTargets targets;
    UiPage page(p, on.room, art(), s.rosa, targets, true);
    if (s.lesson) Dim(page);
    Clear clear;
    if (s.talk)
    {
        d.talk = SpeechLook::Paint(page, art(), *s.talk);
        clear.add(d.talk);
        d.box = page.toWindow(d.talk.box, d.talk.place);
        if (!d.talk.tail.isEmpty()) d.tail = page.toWindow(d.talk.tail, d.talk.place);
    }
    int high = 0;
    if (s.item) d.item = Paint(page, art(), *s.item, clear);
    if (s.note) d.note = Paint(page, art(), *s.note, clear, high);
    const UiPrompts keys(hint, {{{UiButton::Up, UiButton::Down}, "CHOOSE"}, {{UiButton::A}, "OK"}});
    if (s.lesson) d.rows = Paint(page, art(), *s.lesson, clear, keys);
    if (s.answers) d.rows = Paint(page, art(), *s.answers, clear, keys);
    return d;
}

UiLine said(const QString& words) { return {{words, UiInks::Speech, true}}; }

SpeechLook::View talk(bool atTop = false, std::optional<qreal> speaker = 700)
{
    SpeechLook::View v;
    v.lines = {said("Hi there! I'm Bianca!"), {{"Are you ", UiInks::Speech, true}, {"Nate", UiInks::Name, true}, {"?", UiInks::Speech, true}}};
    v.atTop = atTop;
    v.more = true;
    v.speaker = speaker;
    return v;
}

SpeechLook::View sign()
{
    SpeechLook::View v;
    v.lines = {said("Aspertia City"), said("The city that looks to the sky")};
    v.kind = SpeechLook::Kind::Sign;
    v.more = true;
    return v;
}

Answers yesNo(int cursor = 0) { return {{"YES", "NO"}, 0, 2, cursor, true}; }

Answers list(int count, int first, int rows, int cursor)
{
    Answers a;
    for (int n = 0; n < count; n++) a.words << QString("Answer number %1").arg(n + 1);
    a.first = first;
    a.rows = rows;
    a.cursor = cursor;
    return a;
}

Lesson lesson(int cursor = 0, bool rosa = false)
{
    QImage bianca(48, 64, QImage::Format_ARGB32_Premultiplied), ball(24, 24, QImage::Format_ARGB32_Premultiplied);
    bianca.fill(0xFFE8B060);
    ball.fill(0xFFE03030);
    return {bianca, ball, cursor, rosa};
}

Item found()
{
    Item i;
    i.words = {{{"Nate", UiInks::Found}, {" found a ", UiInks::Found}, {"Potion", UiInks::FoundName}, {"!", UiInks::Found}}};
    i.pocket = "MEDICINE";
    i.held = 12;
    i.icon = QImage(24, 24, QImage::Format_ARGB32_Premultiplied);
    i.icon.fill(0xFFB060E0);
    i.waiting = true;
    return i;
}

const Note Told{"WORLD EFFECTS", "Turned down a little, to keep the game smooth."};
// a rich battle's finds in a dungeon run, a line each (RunCard::noteEvents)
const Note Finds{"FLOCCESY WOODS", QString("+4 Mini Candy (held)\n").repeated(8) + "+1 Top Hat (held)"};
const QString Longest = "Somebody who has very much to say and leaves out nothing at all of what happened on the way here, not even the weather or the lunch.";

// Every state a player can meet, by its picture's name
std::vector<std::pair<std::string, Scene>> scenes()
{
    SpeechLook::View scrolling = talk(), silent = talk(false, {}), wrapped = talk(true), rambling = talk(), far = talk();
    scrolling.lines.push_back(said("The third line comes in."));
    scrolling.scrolled = 7;
    silent.more = false;
    wrapped.lines = {said(Longest)};
    rambling.lines = {said(Longest), said("Are you ready?")};
    far.speaker = 5000;
    Item key = found(), wordy = found();
    key.held = 0;
    key.pocket = "KEY ITEMS";
    wordy.words = {said(Longest)};
    Answers wide = list(3, 0, 3, 1);
    wide.words[2] = "An answer with much more to say than all";
    return {{"talk", {talk()}}, {"talk-top", {talk(true)}}, {"talk-plain", {silent}}, {"talk-scroll", {scrolling}}, {"talk-wrapped", {wrapped}}, {"talk-far", {far}},
            {"sign", {sign()}}, {"yesno", {talk(), yesNo()}}, {"yesno-top", {talk(true), yesNo(1)}}, {"yesno-sign", {sign(), yesNo()}}, {"yesno-alone", {{}, yesNo()}}, {"yesno-long", {rambling, yesNo()}},
            {"yesno-by-tail", {talk(false, 1800), yesNo()}}, {"list", {talk(), list(4, 0, 4, 2)}}, {"list-top", {talk(true), list(5, 0, 5, 0)}},
            {"list-long", {talk(), list(20, 6, 8, 13)}}, {"list-long-top", {talk(true), list(20, 0, 8, 0)}}, {"list-wide", {talk(), wide}},
            {"lesson", {talk(false, {}), {}, lesson()}}, {"lesson-top", {talk(true, {}), {}, lesson(1)}}, {"item", {{}, {}, {}, found()}},
            {"item-talk", {talk(), {}, {}, found()}}, {"item-key", {{}, {}, {}, key}}, {"item-long", {{}, {}, {}, wordy}},
            {"note", {{}, {}, {}, {}, Told}}, {"note-top", {talk(true), {}, {}, {}, Told}}, {"note-finds", {{}, {}, {}, {}, Finds}}, {"note-long", {{}, {}, {}, {}, Note{"", Longest + ' ' + Longest}}}};
}

void talks()
{
    check(paint({talk()}).box == QRectF(12, 776, 1896, 292), "the talk stands along the foot as approved");
    check(paint({talk(true)}).box == QRectF(12, 12, 1896, 292), "... or along the top");
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (const bool top : {false, true})
            for (const qreal speaker : {-50.0, 0.0, 0.3, 0.5, 0.8, 1.0, 9.0})
            {
                const Drawn d = paint({talk(top, speaker * glass.window().width())}, glass);
                const std::string at = glass.name + (top ? ", top, " : ", foot, ") + std::to_string(speaker) + ": ";
                check(glass.window().contains(d.box), at + "the box is in the window");
                check(!d.tail.isEmpty() && d.tail.left() >= d.box.left() && d.tail.right() <= d.box.right(), at + "the tail is on the box");
                check(top ? d.tail.bottom() > d.box.bottom() : d.tail.top() < d.box.top(), at + "... and reaches over the map");
                if (speaker > 0.1 && speaker < 0.9)
                    check(d.tail.left() - 2 <= speaker * glass.window().width() && d.tail.right() + 2 >= speaker * glass.window().width(), at + "... to the speaker");
            }
    check(paint({talk(false, {})}).tail.isEmpty(), "nobody known to speak: no tail");
    SpeechLook::View three = talk();
    three.lines.push_back(said("And one more."));
    check(paint({three}).box == QRectF(12, 676, 1896, 392), "a third line makes it higher, over the map");
    three.scrolled = 5;
    check(paint({three}).box == QRectF(12, 776, 1896, 292), "... but not while it scrolls in");
    SpeechLook::View later = three;
    later.scrolled = 9;
    check(paint({three}).picture != paint({later}).picture, "the lines move as the game's do");
    SpeechLook::View waits = talk(), not_yet = talk();
    not_yet.more = false;
    check(paint({waits}).picture != paint({not_yet}).picture, "that it waits for A shows");
    check(paint({sign()}).picture.pixelColor(960, 1040) != paint({talk()}).picture.pixelColor(960, 1040), "a sign has its own colour");
    if (!art().whole()) return;
    SpeechLook::View far = talk();
    far.lines = {said(Longest)};
    const std::vector<UiLine> lines = paint({far}).talk.lines;
    check(lines.size() >= 2, "a long line goes on in the next");
    QStringList words;
    for (const UiLine& line : lines)
    {
        QString all;
        int wide = 0;
        for (const UiRun& run : line)
        {
            all += run.words;
            wide += UiText::Width(art(), run.words, UiType::Speech);
        }
        check(wide <= 1740, "... within the box");
        words << all.trimmed();
    }
    check(words.join(' ') == Longest, "... with no word lost");
}

void answers()
{
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (const auto& [name, scene] : scenes())
        {
            if (!scene.answers && !scene.lesson) continue;
            const Drawn d = paint(scene, glass);
            const std::string at = glass.name + ", " + name + ": ";
            const int expected = scene.lesson ? 2 : scene.answers->rows, cursor = scene.lesson ? scene.lesson->cursor : scene.answers->cursor - scene.answers->first;
            check(int(d.rows.size()) == expected, at + "a place for each row of the game's");
            if (int(d.rows.size()) != expected) continue;
            check(!d.rows[cursor].isEmpty(), at + "the one picked shows");
            int seen = 0;
            for (int n = 0; n < expected; n++)
            {
                const QRectF& r = d.rows[n];
                if (r.isEmpty()) continue;
                seen++;
                check(glass.window().contains(r), at + "an answer is in the window");
                check(!r.intersects(d.box), at + "... and not on the talk");
                check(!r.intersects(d.tail), at + "... nor on its tail");
                for (int m = 0; m < n; m++) check(!r.intersects(d.rows[m].adjusted(0.1, 0.1, -0.1, -0.1)), at + "... nor on another");
            }
            if (expected <= 2) check(seen == expected, at + "both answers show");
        }
    // Every row of a long list can be brought into view: whichever the cursor is on is drawn
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (int cursor = 0; cursor < 20; cursor++)
        {
            const int first = std::clamp(cursor - 3, 0, 12);
            const Drawn d = paint({talk(), list(20, first, 8, cursor)}, glass);
            check(!d.rows[cursor - first].isEmpty(), glass.name + ": row " + std::to_string(cursor) + " shows when it is picked");
        }
    check(paint({talk(), yesNo()}).picture != paint({talk(), yesNo(1)}).picture, "what is picked shows");
    check(paint({talk(), {}, lesson()}).picture != paint({talk(), {}, lesson(1)}).picture, "... in the lesson's cards too");
    check(paint({talk(), {}, lesson()}).picture != paint({talk(), {}, lesson(0, true)}).picture, "... in the player's colour");
}

// YES over NO, at the right, right over the talk at the foot; a phone's as a computer's, in its clear area
void yesOverNo()
{
    constexpr int yesFrom = 1892 - 432 - 12;                 // the design's rows from the talk's left end
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (const auto& [name, scene] : scenes())
        {
            if (!scene.answers || !scene.answers->yesNo) continue;
            const Drawn d = paint(scene, glass);
            const std::string at = glass.name + ", " + name + ": ";
            const QRectF &yes = d.rows[0], &no = d.rows[1];
            const qreal row = yes.height() / 96, hair = 0.01;    // one of the design's rows
            check(std::abs(yes.left() - no.left()) < hair && std::abs(yes.bottom() - no.top()) < hair, at + "YES is over NO");
            check(glass.room.at.contains(yes | no), at + "... both in what is clear of the camera and the corners");
            check(std::abs(glass.room.at.right() - no.right() - 28 * row) < 4 * row, at + "... at the right edge");
            if (!scene.talk) continue;
            const qreal off = scene.talk->atTop ? yes.top() - d.box.bottom() : d.box.top() - no.bottom();
            const bool byTail = !d.tail.isEmpty() && d.tail.right() > d.box.left() + (yesFrom - 16) * row;
            check(off >= 16 * row - hair && off <= (scene.talk->atTop ? 40 : 20) * row + (byTail ? d.tail.height() + 16 * row : 0), at + "... close to it");
        }
}

// A phone's round menu button, where it stands meanwhile (TextUI::boxAtFoot): never on an answer, nor on the talk
void clearOfRoundButton()
{
    const auto button = [](const Glass& glass, bool topLeft) {
        QImage picture(glass.pixels, QImage::Format_ARGB32_Premultiplied);
        picture.setDevicePixelRatio(glass.density);
        QPainter p(&picture);
        UiTargets targets;
        UiPage page(p, glass.room, art(), false, targets, true);
        RoundMenuView v;
        v.phone = true;
        v.stand = topLeft ? RoundMenuView::Stand::OverBox : RoundMenuView::Stand::Map;
        RoundMenuLook::Paint(page, v, UiPrompts(hint, {}));
        return targets.rect("round.button");
    };
    const auto clear = [&](const Glass& glass, const std::string& name, const Scene& scene) {
        const Drawn d = paint(scene, glass);
        const QRectF at = button(glass, !(scene.talk && scene.talk->atTop));
        const std::string where = glass.name + ", " + name + ": the round menu button ";
        check(!at.isEmpty(), where + "is there");
        check(!at.intersects(d.box) && !at.intersects(d.tail), where + "is not on the talk");
        for (const QRectF& r : d.rows) check(!at.intersects(r), where + "is not on an answer");
    };
    std::vector<Glass> glasses = PhoneGlasses(UiPage::Low);
    // every shape between the widest phone and a tablet: a list ends where its last whole row does, so each height differs
    for (int high = 300; high <= 480; high += 2)
        glasses.push_back({"a phone " + std::to_string(high) + " high", QSize(720, high) * 3, 3, UiRoom::Phone(QRectF(0, 0, 720, high), UiPage::Low)});
    SpeechLook::View three = talk(true);
    three.lines.push_back(said("And one more."));
    for (const Glass& glass : glasses)
    {
        for (const auto& [name, scene] : scenes())
            if (scene.answers) clear(glass, name, scene);
        for (const int count : {3, 4, 5, 6, 7, 8, 20})
            for (const int cursor : {0, count / 2, count - 1})
                for (const SpeechLook::View& over : {talk(true), three})
                {
                    const int rows = std::min(count, 8), first = std::clamp(cursor - 3, 0, count - rows);
                    clear(glass, std::to_string(count) + " answers under a talk, on " + std::to_string(cursor), {over, list(count, first, rows, cursor)});
                }
    }
}

void cards()
{
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (const auto& [name, scene] : scenes())
        {
            const Drawn d = paint(scene, glass);
            const std::string at = glass.name + ", " + name + ": ";
            for (const QRectF& r : {d.item, d.note})
                if (!r.isEmpty())
                {
                    check(glass.window().contains(r), at + "it is in the window");
                    check(!r.intersects(d.box), at + "... and not on the talk");
                }
        }
    Item more = found(), key = found();
    more.held = 13;
    key.held = 0;
    if (art().whole())
        check(paint({{}, {}, {}, found()}).picture != paint({{}, {}, {}, more}).picture && paint({{}, {}, {}, found()}).picture != paint({{}, {}, {}, key}).picture,
              "how many are in the Bag shows");
}

void kept()
{
    for (const Glass& glass : {desk(), PhoneGlasses(UiPage::Low).front()})
        for (const auto& [name, scene] : scenes())
        {
            MenuPictures::ClearThisThread();
            paint(scene, glass);
            const MenuPictures::Counts c = MenuPictures::ThisThread();
            check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
                  glass.name + ", " + name + ": what it keeps is within what a screen may");
        }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    talks();
    answers();
    yesOverNo();
    clearOfRoundButton();
    cards();
    kept();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at beside the approved ones
    {
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        for (const auto& [name, scene] : scenes())
        {
            const QString file = dir + "/popups-" + QString::fromStdString(name);
            check(paint(scene).picture.save(file + ".png"), name + ": the picture is saved");
            check(paint(scene, PhoneGlasses(UiPage::Low).front()).picture.save(file + "-phone.png"), name + ": the phone's is saved");
        }
    }
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
