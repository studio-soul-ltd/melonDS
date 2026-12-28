/*
    Duotone: Pick four's team preview in the new look (TeamPreviewLook.h; Duotone docs/EMULATOR_BATTLE_UI.md
    "The team preview in the new look"), alone, without a battle or the Gym behind it:
      - every card and button has its place to tap, inside the window at every size, none over another;
      - what is picked, where the cursor is and whether BATTLE! can be pressed all show;
      - the window comes from below the screen;
      - "Played VGC-style battles before?" and the tutorial's steps over it: their two buttons can be tapped, a step
        never stands on a card, what it is about stays bright and the rest is dimmed;
      - what it keeps is within what a screen may, with the longest names too.

        cmake --build <build> --target duotone-previewlook-tests && [DUO_ROM=<ROM>] <build>/duotone-previewlook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "TeamPreviewLook.h"
#include "TouchControls.h"

bool TouchControls::PhoneLayout() { return false; }

namespace
{
using namespace TeamPreviewLook;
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

// Roxie's colours, as LeaderStage has them (which needs a game behind it)
const LeaderStage::Look& roxie()
{
    static const LeaderStage::Look l = {"leader.roxie", 1, {0xFFF8D8FF, 0xFF300848}, {0xFFE0B0F8, 0xFF180828}, 0xFFF0D8FF, 0xFFE0A0F8, 0xFF8030A8, 0xFF581880};
    return l;
}

View view(const QString& name = "Venusaur")
{
    View v;
    v.look = &roxie();
    v.title = "LEADER ROXIE";
    v.headline = "PICK 4";
    v.buttonText = "PICK 4 MORE";
    v.cursor = Ours;
    for (int i = 0; i < 6; i++)
    {
        Mon m;
        m.species = 1 + i;
        m.level = 100;
        m.gender = i % 3;
        m.name = name;
        v.theirs.push_back(m);
        m.item = "Assault Vest";
        m.held = true;
        m.hp = m.most = 714;
        v.ours.push_back(m);
    }
    return v;
}

// Four picked, one of ours fainted, one without an item, one hurt: every kind of card at once
View picked()
{
    View v = view();
    const int order[] = {1, 4, 2, 0, 3, 0};
    for (int i = 0; i < 6; i++)
    {
        Mon& m = v.ours[size_t(i)];
        m.order = order[i];
        m.lead = m.order == 1 || m.order == 2;
        m.faded = !m.order;
    }
    v.ours[1].hp = 200;
    v.ours[3].hp = 0;
    v.ours[4].held = false;
    v.ours[4].item = "No item";
    v.button = Button::Battle;
    v.buttonText = "BATTLE!";
    v.cursor = Battle;
    return v;
}

// An Egg on each side: the last of theirs, the third of ours. `mon` and `level` are what the page may not show.
View eggs(int mon = 4, int level = 1)
{
    View v = view();
    for (Mon* m : {&v.theirs.back(), &v.ours[2]})
    {
        m->egg = true;
        m->name = "Egg";
        m->species = mon;
        m->level = level;
        m->gender = level % 3;
        m->hp = m->most = m->hp ? level + 10 : 0;
    }
    return v;
}

// PickLesson's words, the longest it has (the game's own four of six)
Lesson lesson(int step)
{
    Lesson l;
    l.step = step;
    l.steps = 4;
    l.left = step ? "Skip" : "No, show me";
    l.right = !step ? "Yes, I know it" : step < 4 ? "Next" : "Got it, let me pick";
    const char* const titles[] = {"Played VGC-style battles before?", "You see their whole team", "You bring 4 of your 6", "Your first two picks lead", "Picks 3 and 4 wait on the bench"};
    const char* const bodies[] = {
        "This battle works like VGC: both sides see each other's six, and each brings four.",
        "You see all three of theirs, and they see yours. Neither side sees which three the other brings.",
        "Tap to pick, and tap again to put one back.",
        "They start on the field.",
        "Switch them in during the battle. The three you leave behind sit this one out."};
    l.title = titles[step];
    l.body = bodies[step];
    if (!step) l.small = "Asked once. Settings > Game can show the tutorial again.";
    return l;
}

// What a step shows picked: the first four, the first two leading
View example(int step)
{
    View v = view();
    v.cursor = -1;
    for (int i = 0; i < (step == 3 ? 2 : step == 4 ? 4 : 0); i++)
    {
        v.ours[size_t(i)].order = i + 1;
        v.ours[size_t(i)].lead = i < 2;
    }
    return v;
}

// What stands where the 3D place does: a colour of its own, or the page's drawn background (no place to show)
enum class Behind { Place, Drawn };
constexpr QRgb PlaceColour = 0xFF4A8A4A;

// The page, and where a control of it is in the window (as TeamPreview::paintLook asks)
struct Drawn { QImage picture; std::array<QRectF, 14> controls; LessonButtons lesson; qreal finger = 0; };

Drawn paint(const View& v, const Glass& on = WindowGlass({1920, 1080}), const Lesson* over = nullptr, Behind behind = Behind::Place)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}, {}, 0};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(PlaceColour);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), v.rosa);
    if (behind == Behind::Drawn) Ground(page, v);
    Paint(page, art(), v);
    const Layout l = LayoutOf(page);
    for (int i = 0; i < 14; i++) d.controls[size_t(i)] = page.toWindow(l.control(i), UiPage::Foot);
    d.finger = page.toWindow(QRect(0, 0, 1, page.finger()), UiPage::Top).height();
    if (over) d.lesson = PaintLesson(page, art(), v, *over);
    return d;
}

void taps()
{
    for (const Glass& glass : AllGlasses(Rows))
    {
        const auto at = paint(view(), glass).controls;
        for (size_t i = 0; i < at.size(); i++)
        {
            check(!at[i].isEmpty() && glass.room.at.contains(at[i]), glass.name + ": inside the window: " + std::to_string(i));
            for (size_t k = 0; k < i; k++) check(!at[i].intersects(at[k]), glass.name + ": two apart: " + std::to_string(k) + ", " + std::to_string(i));
        }
    }
}

// The middle of a card, as it is on the screen
QImage middle(const Drawn& d, const Glass& glass, int control)
{
    const QRectF r = d.controls[size_t(control)];
    const qreal by = glass.density;
    return d.picture.copy(QRectF(r.x() * by, r.y() * by, r.width() * by, r.height() * by).toRect().adjusted(20, 20, -20, -20)   /* (inside its corners) */);
}

void looks()
{
    const View v = view();
    View one = v, moved = v, ready = v, rosa = v, below = v, fainted = v, bare = v;
    one.ours[2].order = 1;
    one.ours[2].lead = true;
    fainted.ours[2].hp = 0;
    bare.ours[2].held = false;
    bare.ours[2].item = "No item";
    moved.cursor = Ours + 1;
    ready.button = Button::Battle;
    ready.buttonText = "BATTLE!";
    rosa.rosa = true;
    below.away = 1;
    for (const Glass& glass : {WindowGlass({1920, 1080}), PhoneGlasses(Rows).front()})
    {
        const QImage a = paint(v, glass).picture;
        check(a != paint(one, glass).picture, glass.name + ": what is picked shows");
        check(a != paint(fainted, glass).picture, glass.name + ": who has fainted shows");
        check(a != paint(bare, glass).picture, glass.name + ": who holds nothing shows");
        const Drawn egg = paint(eggs(), glass), other = paint(eggs(150, 70), glass);
        for (const int at : {5, Ours + 2})
        {
            check(middle(egg, glass, at) != middle(paint(v, glass), glass, at), glass.name + ": an Egg shows: " + std::to_string(at));
            check(middle(egg, glass, at) == middle(other, glass, at), glass.name + ": what is in the Egg doesn't: " + std::to_string(at));
        }
        check(a != paint(moved, glass).picture, glass.name + ": where the cursor is shows");
        check(a != paint(ready, glass).picture, glass.name + ": BATTLE! can be pressed: it shows");
        check(a != paint(rosa, glass).picture, glass.name + ": in the player's colour");
        QImage empty(a.size(), a.format());
        empty.setDevicePixelRatio(a.devicePixelRatio());
        empty.fill(PlaceColour);
        check(paint(below, glass).picture == empty, glass.name + ": it comes from below the screen");
        const QImage drawn = paint(below, glass, nullptr, Behind::Drawn).picture;
        bool whole = true;
        for (int y = 0; y < drawn.height(); y++)
        {
            const QRgb* row = reinterpret_cast<const QRgb*>(drawn.constScanLine(y));
            whole = whole && std::none_of(row, row + drawn.width(), [](QRgb c) { return c == PlaceColour || qAlpha(c) != 255; });
        }
        check(whole, glass.name + ": without a 3D place the drawn background fills the window");
        MenuPictures::ClearThisThread();
        paint(view(QString(12, 'W')), glass);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
              glass.name + ": what it keeps is within what a screen may");
    }
}

void lessons()
{
    for (const Glass& glass : AllGlasses(Rows))
        for (int step = 0; step <= 4; step++)
        {
            const std::string at = glass.name + ": step " + std::to_string(step) + ": ";
            Lesson says = lesson(step);
            const View v = example(step);
            const Drawn plain = paint(v, glass), d = paint(v, glass, &says);
            const QRectF left = d.lesson.left, right = d.lesson.right;
            check(!left.isEmpty() && !right.isEmpty() && glass.room.at.contains(left) && glass.room.at.contains(right), at + "both buttons inside the window");
            check(!left.intersects(right), at + "the buttons apart");
            if (glass.room.phone) check(std::min(left.height(), right.height()) >= d.finger, at + "tall enough for a finger");
            for (int i = 0; step && i < 12; i++)
            {
                check(!d.controls[size_t(i)].intersects(left) && !d.controls[size_t(i)].intersects(right), at + "not on a card: " + std::to_string(i));
                const int mine = i - Ours;   // (its place in our row)
                const bool about = step == 1 ? mine < 0 : step == 2 ? mine >= 0 : step == 3 ? mine >= 0 && mine < 2 : mine >= 2 && mine < 4;
                if (art().whole()) check((middle(d, glass, i) == middle(plain, glass, i)) == about, at + (about ? "bright: " : "dimmed: ") + std::to_string(i));
            }
            for (int on = 0; on < 2; on++)
            {
                says.picked = on;
                check(paint(v, glass, &says).picture != d.picture, at + "where the cursor is shows: " + std::to_string(on));
            }
            MenuPictures::ClearThisThread();
            paint(v, glass, &says);
            const MenuPictures::Counts c = MenuPictures::ThisThread();
            // (a 21:9 phone's page has more pixels than the design)
            const QSizeF clear = glass.room.at.size() * glass.density;
            const qreal screens = qreal(c.bytes) / (4 * std::max(qreal(PixelCanvas::Wide * PixelCanvas::High), clear.width() * clear.height()));
            check(c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, at + std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
        }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    looks();
    lessons();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))
    {
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        check(paint(view()).picture.save(dir + "/preview.png"), "the picture is saved");
        check(paint(view(QString(12, 'W')), PhoneGlasses(Rows).front()).picture.save(dir + "/preview-phone.png"), "the phone's is saved");
        check(paint(view(), WindowGlass({1920, 1080}), nullptr, Behind::Drawn).picture.save(dir + "/preview-drawn.png"), "the drawn background's is saved");
        check(paint(view(), PhoneGlasses(Rows).front(), nullptr, Behind::Drawn).picture.save(dir + "/preview-drawn-phone.png"), "the phone's drawn background's is saved");
        check(paint(picked()).picture.save(dir + "/preview-picked.png"), "the picture with four picked is saved");
        check(paint(picked(), PhoneGlasses(Rows).front()).picture.save(dir + "/preview-picked-phone.png"), "the phone's with four picked is saved");
        check(paint(eggs()).picture.save(dir + "/preview-egg.png"), "the picture with an Egg on each side is saved");
        check(paint(eggs(), PhoneGlasses(Rows).front()).picture.save(dir + "/preview-egg-phone.png"), "the phone's with the Eggs is saved");
        for (int step = 0; step <= 4; step++)
            for (const bool phone : {false, true})
            {
                Lesson says = lesson(step);
                if (!step) says.picked = 0;
                const Glass glass = phone ? PhoneGlasses(Rows).front() : WindowGlass({1920, 1080});
                const QString name = (step ? QString("/preview-step-%1").arg(step) : QString("/preview-question")) + (phone ? "-phone.png" : ".png");
                check(paint(example(step), glass, &says).picture.save(dir + name), "the lesson's picture is saved");
            }
    }
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
