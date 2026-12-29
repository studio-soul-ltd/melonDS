/*
    Duotone: the starter choice and the partner gift in the new look (StarterLook.h; Duotone docs/UI_LOOK_CARDS.md),
    alone, without a game behind them: every place to tap at every size, each state, the way between them.

        cmake --build <build> --target duotone-starterlook-tests && [DUO_ROM=<ROM>] <build>/duotone-starterlook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>
#include <utility>

#include <QColor>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "StarterLook.h"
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

QImage block(int wide, int high, QRgb colour)
{
    QImage img(wide, high, QImage::Format_ARGB32_Premultiplied);
    img.fill(colour);
    return img;
}

// (light above, dark below: a hop shows though the window hides its feet)
QImage figure(int wide, int high, QRgb colour)
{
    QImage img = block(wide, high, colour);
    for (int y = high / 2; y < high; y++)
        for (int x = 0; x < wide; x++) img.setPixel(x, y, QColor(colour).darker().rgb());
    return img;
}

struct Drawn { QImage picture; UiTargets targets; qreal finger = 0; };   // finger: the least a phone's button measures

// (blocks for the pictures: none of the game's art in here)
StarterLook::Mon mon(StarterLook::Theme theme, const QString& name, const QString& kind, const QString& after, const QString& role, QRgb colour)
{
    const QImage type = block(32, 16, colour);
    StarterLook::Mon m{theme, name, role, kind, after, {{{"Tackle", 0}, {"Tail Whip", 0}, {"Water Gun", 10}, {}}}, {}, {"Torrent", "Water moves hit harder at low HP."}, {"Shell Armor", "Hidden: can't be hit critically."}, {55, 55, 45, 63, 45, 45}};
    m.stages = {{name, "", figure(50, 56, colour), {type}}, {"Dewott", "Lv 17", block(60, 70, colour), {type}}, {"Samurott", "Lv 36", block(90, 84, colour), {type, type}}};
    return m;
}

enum class Gift { Starter, Partner };

StarterLook::View choosing(int picked, bool open = false, Gift gift = Gift::Starter)
{
    using StarterLook::Theme;
    StarterLook::View v;
    if (gift == Gift::Starter)
        v.mons = {mon(Theme::Grass, "Snivy", "Grass", "-type Pokémon", "Fast and sturdy", 0xFF48A048), mon(Theme::Fire, "Tepig", "Fire", "-type Pokémon", "Hard hitter", 0xFFE07830), mon(Theme::Water, "Oshawott", "Water", "-type Pokémon", "All-rounder", 0xFF4888D0)};
    else
        v.mons = {mon(Theme::Dark, "Scraggy", "Fighter", " Pokémon", "Shed Skin", 0xFFC08040), mon(Theme::Fighting, "Mienfoo", "Speed control", " Pokémon", "Fake Out", 0xFFE0C060), mon(Theme::Fairy, "Cleffa", "Redirection", " Pokémon", "Friend Guard", 0xFFF0A0B0)};
    for (int i = 0; i < 3; i++) v.pictures[i] = v.mons[i].stages[0].picture;
    v.goal.picked = picked;
    v.goal.open = open;
    return v;
}

StarterLook::View asking(int picked, StarterLook::Answer lit = StarterLook::Answer::Yes, Gift gift = Gift::Starter)
{
    StarterLook::View v = choosing(picked, false, gift);
    v.goal.asking = true;
    v.answer = lit;
    v.question = gift == Gift::Starter ? QStringList{"Is it this one", "you want?"} : QStringList{QString("So you'd like %1?").arg(v.mons[picked].name), "Does that sound good to you?"};
    return v;
}

StarterLook::View received()
{
    StarterLook::View v = asking(2, StarterLook::Answer::None, Gift::Partner);
    v.received = "WWWWWWW received Cleffa!";
    return v;
}

Drawn paint(StarterLook::View v, const Glass& on = WindowGlass({1920, 1080}), bool rosa = false)
{
    // (at rest: as a screen that opens on this state shows it)
    StarterLook::Motion there;
    there.aim(v.goal, on.room.phone, 0);
    v.moment = there.at(0);
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFFFF00FF);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), rosa, d.targets, true);
    d.finger = page.finger() * page.unit();
    StarterLook::Paint(p, page, v, rosa, on.window().size(), [](int) { KeyBindings::Hint h; h.name = "J"; return h; });
    return d;
}

void taps()
{
    using namespace StarterLook;
    for (const Glass& glass : AllGlasses(Low()))
    {
        const auto found = [&](const Drawn& at, const QString& name) {
            const QRectF r = at.targets.rect(name);
            check(!r.isEmpty() && glass.room.at.contains(r), glass.name + ": " + name.toStdString() + " is on the page");
            // (the window lies over the panels, so crowded() can't say this)
            check(!glass.room.phone || r.height() >= at.finger - 0.01, glass.name + ": " + name.toStdString() + " is as high as a finger needs");
            check(at.targets.at(r.center()) == name, glass.name + ": a tap in the middle of " + name.toStdString());
        };
        for (const Gift gift : {Gift::Starter, Gift::Partner})
            for (int picked = 0; picked < 3; picked++)
            {
                const Drawn now = paint(choosing(picked, false, gift), glass), more = paint(choosing(picked, true, gift), glass);
                const auto before = art().report()["mistakes"].toArray().size();
                const Drawn question = paint(asking(picked, Answer::Yes, gift), glass);
                check(!art().whole() || art().report()["mistakes"].toArray().size() == before, glass.name + ": the question fits beside its answers");
                const UiTargets &shut = now.targets, &open = more.targets, &asked = question.targets;
                for (int i = 0; i < 3; i++)
                {
                    const QRectF panel = shut.rect(MonTarget + QString::number(i));
                    check(!panel.isEmpty() && shut.at(QPointF(panel.center().x(), panel.top() + 4)) == MonTarget + QString::number(i), glass.name + ": each of the three can be tapped");
                    check(asked.rect(MonTarget + QString::number(i)).isEmpty(), glass.name + ": none of them once it asks");
                }
                found(now, MoreTarget);
                found(more, MoreTarget);
                found(question, YesTarget);
                found(question, NoTarget);
                check(asked.rect(MoreTarget).isEmpty(), glass.name + ": no MORE once it asks");
                check(shut.rect(YesTarget).isEmpty() && shut.rect(NoTarget).isEmpty(), glass.name + ": nothing to answer while choosing");
                check(open.rect(PaperTarget).height() > shut.rect(PaperTarget).height(), glass.name + ": MORE makes the window taller");
                check(open.at(open.rect(PaperTarget).center()) == PaperTarget, glass.name + ": a tap on the words chooses none of them");
                check(!question.targets.rect(YesTarget).intersects(question.targets.rect(NoTarget)), glass.name + ": the two answers stand apart");
            }
        check(paint(received(), glass).targets.rect(YesTarget).isEmpty(), glass.name + ": nothing to answer once it is received");
    }
}

// The way between the states: there at once first, then eased; turned back half-way it doesn't jump
void motion()
{
    using namespace StarterLook;
    for (const bool phone : {false, true})
    {
        const auto same = [](const Panel& a, const Panel& b) { return std::abs(a.left - b.left) < 1 && std::abs(a.right - b.right) < 1 && std::abs(a.light - b.light) < 0.02; };
        const auto rest = [phone](const Goal& g) { Motion m; m.aim(g, phone, 0); return m.at(0); };
        const Goal first{0, false, false}, second{1, false, false}, opened{0, true, false}, asked{0, false, true};
        Motion m;
        m.aim(first, phone, 1000);
        check(!m.moving(1000), "the first state is there at once");
        check(m.at(1000).panels[0].light == 1 && m.at(1000).panels[1].light == 0, "the picked one is in colour, the others are shadows");
        m.aim(second, phone, 2000);
        check(m.moving(2001) && same(m.at(2000).panels[0], rest(first).panels[0]), "it sets off from where it was");
        m.aim(second, phone, 2050);
        check(!m.moving(4000) && same(m.at(4000).panels[1], rest(second).panels[1]) && m.at(4000).shown == 1, "asked for again it goes on, and arrives");
        const Moment half = [&] { m.aim(first, phone, 5000); return m.at(5080); }();
        m.aim(second, phone, 5080);
        check(same(half.panels[0], m.at(5080).panels[0]) && same(half.panels[1], m.at(5080).panels[1]), "turned back on the way it doesn't jump");
        check(m.at(8000).shown == 1, "... and the words are the picked one's");

        m.aim(first, phone, 9000);
        m.aim(opened, phone, 12000);
        const qreal early = m.at(12050).open, late = m.at(15000).open;
        check(m.at(12000).open == 0 && early > 0 && early < 1 && late == 1, "MORE rises");
        m.aim(first, phone, 16000);
        check(m.at(16000).open == 1 && m.at(19000).open == 0 && !m.moving(19000), "LESS lowers it");
        m.aim(asked, phone, 20000);
        const Moment alone = m.at(23000);
        check(alone.panels[0].left < 0 && alone.panels[0].right > (phone ? 2340 : 1920), "the chosen one has the whole screen");
        check(alone.panels[1].left > (phone ? 2340 : 1920) && alone.panels[2].left > alone.panels[1].right, "the others are gone");
        m.reset();
        m.aim(second, phone, 24000);
        check(!m.moving(24000) && same(m.at(24000).panels[1], rest(second).panels[1]), "opened again it is there at once");
    }
}

// A picture whose loop leaps: it stands where one without the empty rows above it does, and leaps no higher
// than its panel
void stances()
{
    using namespace StarterLook;
    for (const Glass& glass : {WindowGlass({1920, 1080}), PhoneGlasses(Low()).front()})
    {
        const QImage alone = figure(42, 44, 0xFFE0C060);
        const auto leaping = [&](int up) {
            QImage box(43, 66, QImage::Format_ARGB32_Premultiplied);
            box.fill(Qt::transparent);
            QPainter p(&box);
            p.drawImage(0, 22 - up, alone);
            p.end();
            View v = choosing(1);
            v.pictures[1] = box;
            v.stances[1] = {QRect(0, 22, 42, 44), QRect(0, 22 - up, 42, 44)};
            return paint(v, glass).picture;
        };
        View still = choosing(1);
        still.pictures[1] = alone;
        check(leaping(0) == paint(still, glass).picture, glass.name + ": it stands where its still self does, whatever room its loop needs");
        check(leaping(3) != leaping(0), glass.name + ": a small leap lifts it");
        check(leaping(15) == leaping(22), glass.name + ": a high one ends under the panel's border");
    }
}

void looks()
{
    using namespace StarterLook;
    for (const Glass& glass : {WindowGlass({1920, 1080}), PhoneGlasses(Low()).front()})
    {
        const auto differ = [&](const View& a, const View& b, const char* what) { check(paint(a, glass).picture != paint(b, glass).picture, glass.name + ": " + what); };
        differ(choosing(0), choosing(1), "the picked one shows");
        differ(choosing(1), choosing(1, true), "MORE shows");
        differ(choosing(1), asking(1), "the question shows");
        differ(asking(1), asking(1, Answer::No), "... and which answer is lit");
        differ(asking(2, Answer::None, Gift::Partner), received(), "what was received shows");
        View hop = asking(1, Answer::None);
        hop.hop = 0.07;
        differ(asking(1, Answer::None), hop, "the chosen one hops");
        check(paint(asking(1), glass).picture != paint(asking(1), glass, true).picture, glass.name + ": the lit answer is in the player's colour");
        const auto shows = [&](const View& v, QRgb ink) {
            const QImage at = paint(v, glass).picture;
            for (int y = at.height() * 2 / 3; y < at.height(); y++)
                for (int x = 0; x < at.width() / 2; x++)
                    if (at.pixel(x, y) == ink) return true;
            return false;
        };
        View unnamed = asking(0, Answer::Yes, Gift::Partner);
        unnamed.question[0] = "So you'd like it?";
        check(!art().whole() || (shows(asking(0, Answer::Yes, Gift::Partner), 0xFF8A5A48) && !shows(unnamed, 0xFF8A5A48)), glass.name + ": the question names it in its colour");
        const QImage all = paint(choosing(1), glass).picture;
        bool bare = false;
        for (int y = 0; y < all.height(); y += 7)
            for (int x = 0; x < all.width(); x += 7) bare |= all.pixel(x, y) == 0xFFFF00FF;
        check(!bare, glass.name + ": it fills the whole window");

        for (const View& v : {choosing(1, true), asking(1), received()})
        {
            MenuPictures::ClearThisThread();
            paint(v, glass);
            const MenuPictures::Counts c = MenuPictures::ThisThread();
            check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
                  glass.name + ": what it keeps is within what a screen may");
        }
    }
}

void pictures(const QString& dir)
{
    const std::pair<const char*, StarterLook::View> all[] = {
        {"choose", choosing(1)}, {"first", choosing(0)}, {"last", choosing(2)}, {"more", choosing(1, true)}, {"last-more", choosing(2, true)}, {"ask", asking(1)}, {"ask-no", asking(1, StarterLook::Answer::No)},
        {"partner", choosing(0, false, Gift::Partner)}, {"partner-more", choosing(1, true, Gift::Partner)}, {"partner-ask", asking(0, StarterLook::Answer::Yes, Gift::Partner)}, {"received", received()}};
    for (const auto& [name, view] : all)
    {
        check(paint(view).picture.save(QString("%1/starter-%2.png").arg(dir, name)), "a picture is saved");
        check(paint(view, PhoneGlasses(StarterLook::Low()).front()).picture.save(QString("%1/starter-%2-phone.png").arg(dir, name)), "a phone's picture is saved");
    }
    check(paint(asking(1), WindowGlass({1920, 1080}), true).picture.save(dir + "/starter-rosa.png"), "Rosa's picture is saved");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    motion();
    stances();
    looks();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES")) pictures(qEnvironmentVariable("DUO_LOOK_PICTURES"));   // to look at beside the approved ones
    for (const QJsonValue& m : art().report()["mistakes"].toArray()) check(!art().whole(), "asked for as it can't be: " + m.toString().toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
