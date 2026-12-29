/*
    Duotone: the on-screen DS buttons (TouchControls.h) and their new look (TouchControlsLook.h; Duotone
    docs/UI_LOOK_BUILD.md), alone, without a game behind them:
      - every button is tapped where it is drawn, in both looks, at every size and with a phone's cutout;
      - see-through or solid changes every button; what is held shows in the player's colour and nothing else
        changes; fast forward that is on, the X that opens our menu;
      - the stick: at rest, held, which way, running, where it starts, moved with the thumb;
      - upright, and while the look is off, they are as today;
      - the pieces stay few.

        cmake --build <build> --target duotone-touchcontrolslook-tests && [DUO_ROM=<ROM>] <build>/duotone-touchcontrolslook-tests
        (Duotone: make emulator-look-test)

    DUO_ROM: also the buttons as the program itself shows them in the new look (it needs the game's letters).
    DUO_MOCKUPS=<the mock-ups' art folder>: each part is laid over the approved one. DUO_LOOK_PICTURES=<folder>:
    the approved pictures' own content is drawn and saved. Prints each failure and "N checks, M failed"; exit 1
    when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>

#include "IronStickGame.h"
#include "MenuPictures.h"
#include "TouchControls.h"
#include "TouchControlsLook.h"
#include "UiLook.h"

// what TouchControls asks of the controller's code: this test's own
namespace
{
IronStick::Settings g_settings;
}
IronStick::Settings IronStick::Current() { return g_settings; }
bool IronStick::PadHidesTouch() { return false; }

namespace
{
using View = TouchControlsView;
using Key = View::Key;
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
    return a.whole() ? a : RomArt::StandIn();
}

struct Window { const char* name; int w, h; double density; };
constexpr Window Approved = {"the approved picture's", 1200, 540, 2};
constexpr Window Windows[] = {Approved, {"a phone", 869, 400, 2.75}, {"a narrow phone", 780, 360, 3}, {"1280x720", 1280, 720, 1}, {"a tablet", 1024, 768, 2}, {"nearly square", 700, 640, 1}};

constexpr const char* NameOf(Key k)
{
    constexpr const char* names[] = {"L", "R", "fast forward", "touch screen", "Select", "Start", "X", "A", "B", "Y"};
    return names[int(k)];
}

// The approved pictures' places (touch2.html), in a window `h` high and as wide as theirs
View approved(double h = 540)
{
    const double k = h / 540;
    auto at = [k](double x, double y, double w, double high) { return QRectF(x * k, y * k, w * k, high * k); };
    View v;
    v.menuX = true;
    v.buttons = {{Key::L, at(32, 22, 140, 54)}, {Key::R, at(1028, 22, 140, 54)}, {Key::FastForward, at(1076, 92, 92, 42)}, {Key::TouchScreen, at(500, 8, 200, 42)},
                 {Key::Select, at(54, 454, 104, 42)}, {Key::Start, at(1015, 454, 104, 42)}, {Key::X, at(1060, 214, 74, 74)}, {Key::A, at(1122, 276, 74, 74)},
                 {Key::B, at(1050, 333, 94, 94)}, {Key::Y, at(998, 276, 74, 74)}};
    return v;
}
const QRectF PadPlace(22, 254, 162, 162);

View stick(bool held, int toward = IronStick::None, bool run = false)
{
    View v = approved();
    v.stick = View::Stick{PadPlace, held, true, {}, {}, toward, run, 0.8875};
    return v;
}

QImage draw(const View& v, const Window& on = Approved)
{
    QImage img(qRound(on.w * on.density), qRound(on.h * on.density), QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(on.density);
    img.fill(0);
    QPainter p(&img);
    TouchControlsLook::Paint(p, QRectF(0, 0, on.w, on.h), art(), v);
    p.end();
    return img;
}

// Where two pictures differ, window units
QRectF changed(const QImage& a, const QImage& b)
{
    QRect r;
    for (int y = 0; y < a.height(); y++)
        for (int x = 0; x < a.width(); x++)
            if (a.pixel(x, y) != b.pixel(x, y)) r |= QRect(x, y, 1, 1);
    const double d = a.devicePixelRatio();
    return QRectF(r.x() / d, r.y() / d, r.width() / d, r.height() / d);
}

// The picture's colour, not premultiplied, at a window place
QColor at(const QImage& img, QPointF p) { return img.pixelColor((p * img.devicePixelRatio()).toPoint()); }

bool near(QColor a, QRgb b, int by = 3)
{
    return std::abs(a.red() - qRed(b)) <= by && std::abs(a.green() - qGreen(b)) <= by && std::abs(a.blue() - qBlue(b)) <= by;
}

// ---- the look ------------------------------------------------------------------------------------

void buttons()
{
    const View rest = approved();
    const QImage plain = draw(rest);
    View solid = rest;
    solid.solid = true;
    const QImage full = draw(solid);
    for (size_t i = 0; i < rest.buttons.size(); i++)
    {
        const View::Button& b = rest.buttons[i];
        const std::string name = NameOf(b.key);
        // a place of its upper half that has neither ring nor words: a quarter in from the left (R: past its point)
        const bool wide = b.at.width() > b.at.height() * 1.2;
        const QPointF body = b.at.topLeft() + QPointF(b.at.width() * 0.25, b.at.height() * (wide ? 0.2 : 0.35));
        check(at(plain, body).alpha() < 128 && at(plain, body).alpha() > 100, name + " is see-through");
        check(at(full, body).alpha() > 220, name + " is solid where solid is chosen");

        for (bool rosa : {false, true})
        {
            View held = rest;
            held.rosa = rosa;
            held.buttons[i].held = true;
            const QImage pressed = draw(held);
            check(at(pressed, body).alpha() == 255 && near(at(pressed, body), rosa ? 0xFFBA305C : 0xFF20599A), name + (rosa ? " held is Rosa's pink" : " held is Nate's blue"));
            const QRectF only = changed(plain, pressed);
            check(!only.isEmpty() && b.at.adjusted(-2, -2, 2, 2).contains(only), name + " held changes only itself");
        }
    }
    View on = rest;
    on.fastForward = true;
    const QImage lit = draw(on);
    const QRectF ff = rest.buttons[2].at;
    check(ff.adjusted(-2, -2, 2, 2).contains(changed(plain, lit)) && near(at(lit, ff.topLeft() + QPointF(20, 8)), 0xFF8A6010), "fast forward is gold while it is on");
    View other = rest;
    other.menuX = false;
    const QRectF x = rest.buttons[6].at;
    check(!changed(plain, draw(other)).isEmpty() && x.adjusted(-2, -2, 2, 2).contains(changed(plain, draw(other))), "the X that opens our menu has its own ring");

    // (a battle's own buttons are in their place then)
    View without = rest;
    without.buttons.resize(6);
    check(near(at(draw(without), x.center()), 0, 0) && at(draw(without), x.center()).alpha() == 0, "without A B X Y nothing is drawn there");
}

void pad()
{
    View v = approved();
    v.pad = View::Pad{PadPlace, {}};
    const QImage rest = draw(v);
    const QPointF arms[4] = {{103, 264}, {103, 405}, {32, 325}, {173, 325}};   // the upper half of each arm's light, beside its arrow
    const char* names[4] = {"up", "down", "left", "right"};
    for (int d = 0; d < 4; d++)
    {
        v.pad->held = {};
        v.pad->held[d] = true;
        const QImage held = draw(v);
        const QRectF only = changed(rest, held);
        const QPointF side = d < 2 ? QPointF(-18, d == 0 ? 2 : -10) : QPointF(0, -10);
        check(at(held, arms[d] + side).alpha() == 255, std::string("the D-pad's ") + names[d] + " is lit");
        for (int o = 0; o < 4; o++)
            if (o != d) check(!only.contains(arms[o]), std::string("... and only that: not ") + names[o]);
    }
    v.pad->held = {true, false, false, true};
    const QRectF both = changed(rest, draw(v));
    check(both.contains(arms[0]) && both.contains(arms[3]) && !both.contains(arms[1]) && !both.contains(arms[2]), "aslant lights two arms");
}

void sticks()
{
    const QImage ghost = draw(stick(false)), still = draw(stick(true));
    check(!changed(ghost, still).isEmpty(), "a held stick isn't the ghost at rest");
    check(PadPlace.adjusted(-2, -2, 2, 2).contains(changed(ghost, still)), "... and nothing else changes");
    View fixed = stick(false);
    fixed.stick->ghost = false;
    check(changed(draw(fixed), still).isEmpty(), "a stick that stays put is all there at rest");

    for (int d = 0; d < 4; d++)
    {
        const QRectF lit = changed(still, draw(stick(true, d)));
        const QPointF way[4] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
        check(!lit.isEmpty() && lit.contains(PadPlace.center() + way[d] * 58) && lit.width() < 30 && lit.height() < 30, "the way the game gets is lit: " + std::to_string(d));
    }
    const QRectF ring = changed(draw(stick(true, IronStick::Right)), draw(stick(true, IronStick::Right, true)));
    check(ring.width() > 130 && ring.width() < 156, "running lights the ring where it starts");
    View early = stick(true, IronStick::Right, true);
    early.stick->runAt = 0.7;
    const QRectF closer = changed(draw(stick(true, IronStick::Right)), draw(early));
    check(!closer.isEmpty(), "the ring is where running starts, whatever the dead zone");

    // the knob goes with the thumb, the base to where it landed; a drawn piece is only copied elsewhere
    View pushed = stick(true, IronStick::Right);
    pushed.stick->knob = {40, 0};
    check(near(at(draw(pushed), PadPlace.center() + QPointF(40, -20)), 0xFF5A6474), "the knob is where the thumb pushes it");
    View moved = pushed;
    moved.stick->moved = {50, -30};
    check(near(at(draw(moved), PadPlace.center() + QPointF(90, -50)), 0xFF5A6474), "... from where the base is");
    check(at(draw(moved), PadPlace.topLeft() + QPointF(30, 100)).alpha() == 0, "... which has left its home");
}

void kept()
{
    for (const Window& on : Windows)
    {
        MenuPictures::ClearThisThread();
        View v = approved(on.h);
        const double k = on.h / 540.0;
        v.stick = View::Stick{QRectF(PadPlace.topLeft() * k, PadPlace.size() * k), true, true, {}, {}, IronStick::Up, true, 0.8875};
        draw(v, on);
        const MenuPictures::Counts first = MenuPictures::ThisThread();
        const double screens = first.bytes / 4.0 / (on.w * on.density * on.h * on.density);
        check(first.kept > 0 && first.kept <= 12, std::string(on.name) + ": as many pieces as there are buttons: " + std::to_string(first.kept));
        check(screens < 0.5, std::string(on.name) + ": they cover " + std::to_string(screens) + " screens");
        v.stick->knob = {10 * k, 5 * k};
        v.stick->moved = {20 * k, 0};
        draw(v, on);
        check(MenuPictures::ThisThread().made == first.made, std::string(on.name) + ": a stick that moves draws nothing anew");
    }
    MenuPictures::ClearThisThread();
}

// ---- the approved parts --------------------------------------------------------------------------

// How many of the art's pixels differ from the approved part; words: its middle has them here. others: buttons
// whose squares reach into this one's: a point there is left out. -1: there is no such part
int off(const QImage& img, const QRectF& r, const QString& part, bool words, const std::vector<QRectF>& others = {})
{
    const QImage theirs = QImage(qEnvironmentVariable("DUO_MOCKUPS") + "/a2/tc-" + part + ".png").convertToFormat(QImage::Format_ARGB32);
    if (theirs.isNull() || theirs.size() != (r.size() * 2).toSize()) return -1;
    const QPoint corner = (r.topLeft() * 2).toPoint();
    int n = 0;
    for (int y = 1; y < theirs.height(); y += 4)
        for (int x = 1; x < theirs.width(); x += 4)
        {
            if (words && x > theirs.width() * 0.18 && x < theirs.width() * 0.82 && y > theirs.height() * 0.2 && y < theirs.height() * 0.8) continue;
            const QPointF at = r.topLeft() + QPointF(x, y) / 2;
            if (std::any_of(others.begin(), others.end(), [&](const QRectF& o) { return o.contains(at); })) continue;
            const QColor a = img.pixelColor(corner + QPoint(x, y)), b = theirs.pixelColor(x, y);
            n += std::abs(a.alpha() - b.alpha()) > 2 || (b.alpha() > 40 && !near(a, b.rgb(), 4));
        }
    return n;
}

void parts()
{
    // (the points at the plates' ends were rounded one way in the approved parts: they are the same on both sides here)
    constexpr int Point = 16;
    const char* names[] = {"l", "r", "ff", "touch", "sel", "sel", "x", "a", "b", "a"};
    auto same = [](int n, int most, const std::string& what) { check(n >= 0 && n <= most, what + " is the approved part: " + std::to_string(n) + " pixels of the art aren't"); };
    // (the approved part has the slip: it is one button alone, but X, A, B and Y stand so close that a neighbour's rim falls in
    // the corners of its square)
    auto beside = [](const View& v, size_t i) {
        std::vector<QRectF> others;
        for (size_t k = 0; k < v.buttons.size(); k++) if (k != i && v.buttons[k].at.intersects(v.buttons[i].at)) others.push_back(v.buttons[k].at);
        return others;
    };
    for (bool solid : {false, true})
    {
        const QString look = solid ? "solid" : "clear";
        View v = approved();
        v.solid = solid;
        const QImage img = draw(v);
        for (size_t i = 0; i < v.buttons.size(); i++) same(off(img, v.buttons[i].at, QString(names[i]) + "-" + look, true, beside(v, i)), i < 6 ? Point : 0, std::string(NameOf(v.buttons[i].key)) + ", " + look.toStdString());
        v.buttons.clear();
        v.pad = View::Pad{PadPlace, {}};
        same(off(draw(v), PadPlace, "dpad-" + look, false), 0, "the D-pad, " + look.toStdString());
        for (bool rosa : {false, true})
        {
            v.rosa = rosa;
            v.pad->held = {true, false, false, false};
            same(off(draw(v), PadPlace, "dpad-" + look + (rosa ? "-rosa" : "-nate"), false), 0, "the D-pad up, " + look.toStdString());
            // (the approved base: the ring nearer than running really starts, 67 of 81; the knob out of the way)
            View s;
            s.solid = solid;
            s.rosa = rosa;
            s.stick = View::Stick{PadPlace, true, true, {}, {400, 0}, IronStick::Right, true, 67.0 / 81};
            same(off(draw(s), PadPlace, "stick-" + look + (rosa ? "-rosa" : "-nate"), false), 0, "the stick, running, " + look.toStdString());
            s.stick->run = false;
            if (!rosa) same(off(draw(s), PadPlace, "stick-" + look + "-on", false), 0, "the stick, walking, " + look.toStdString());
            const QRectF knob(PadPlace.center() + QPointF(363, -37), QSizeF(74, 74));
            same(off(draw(s), knob, "knob-" + look, false), 0, "the knob");
        }
    }
    for (bool rosa : {false, true})
    {
        View v = approved();
        v.rosa = rosa;
        for (View::Button& b : v.buttons) b.held = true;
        const QImage img = draw(v);
        for (size_t i = 0; i < v.buttons.size(); i++) same(off(img, v.buttons[i].at, QString(names[i]) + (rosa ? "-rosa" : "-nate"), true, beside(v, i)), i < 6 ? Point : 0, std::string(NameOf(v.buttons[i].key)) + " held");
    }
    View v = approved();
    v.fastForward = true;
    same(off(draw(v), v.buttons[2].at, "ff-lit", true), Point, "fast forward, on");
}

void pictures(const QString& dir)
{
    auto save = [&](const View& v, const char* name) {
        // on the mock-ups' field, as the approved ones
        const QImage field(qEnvironmentVariable("DUO_MOCKUPS") + (v.rosa ? "/a2/shopfield-rosa.png" : "/a2/popbg-route.png"));
        QImage img(2400, 1080, QImage::Format_ARGB32_Premultiplied);
        img.fill(QColor(90, 130, 90));
        QPainter p(&img);
        if (!field.isNull()) p.drawImage(QRectF(0, -136, 2400, 2400.0 * field.height() / field.width()), field);
        QImage controls = draw(v);
        controls.setDevicePixelRatio(1);
        p.drawImage(0, 0, controls);
        p.end();
        check(img.save(dir + "/" + name + ".png"), std::string(name) + " is saved");
    };
    View rest = stick(false), walk = stick(true, IronStick::Right), run = stick(true, IronStick::Right, true), dpad = approved();
    walk.stick->knob = {40, 0};
    run.stick->knob = {72, 0};
    run.buttons[8].held = true;
    dpad.pad = View::Pad{PadPlace, {true, false, false, false}};
    dpad.buttons[7].held = true;
    save(rest, "touch2-rest");
    save(walk, "touch2-walk");
    save(run, "touch2-run");
    run.rosa = true;
    save(run, "touch2-rosa");
    save(dpad, "touch2-dpad");
    walk.solid = walk.fastForward = true;
    save(walk, "touch2-solid");
    dpad.pad->held = {};
    dpad.buttons[7].held = false;
    dpad.solid = true;
    save(dpad, "touch2-solid-dpad");
    // nobody drew these: a stick that stays put, at rest; an X that isn't our menu's; keys held on the solid look
    View fixed = stick(false);
    fixed.stick->ghost = false;
    fixed.menuX = false;
    save(fixed, "new-touch-fixed");
    View held = stick(false);
    held.solid = true;
    for (View::Button& b : held.buttons) b.held = true;
    save(held, "new-touch-solid-held");
}

// ---- the buttons as the program has them -----------------------------------------------------------

QRectF rect(const QJsonObject& state, const char* name)
{
    const QJsonArray r = state["buttons"].toObject()[name].toArray();
    return r.size() == 4 ? QRectF(r[0].toDouble(), r[1].toDouble(), r[2].toDouble(), r[3].toDouble()) : QRectF();
}

// the DS's bits, and the two that aren't the DS's
const std::pair<const char*, melonDS::u32> Bits[] = {{"L", 1 << 9}, {"R", 1 << 8}, {"SELECT", 1 << 2}, {"START", 1 << 3}, {"X", 1 << 10}, {"A", 1 << 0}, {"B", 1 << 1}, {"Y", 1 << 11},
                                                     {"FAST FORWARD", TouchControls::KeyFastForward}, {"TOUCH SCREEN", TouchControls::KeyTouchScreen}};

void taps(const std::string& look)
{
    const TouchControls tc;
    const TouchControls::ScreenInsets edges[] = {{}, {0, 0, 48, 0, 57}, {48, 0, 0, 0, 57}};
    for (const Window& on : Windows)
        for (const TouchControls::ScreenInsets& in : edges)
        {
            TouchControls::SetInsets(in);
            const std::string where = look + ", " + on.name + (in.left > 0 ? ", cutout left: " : in.right > 0 ? ", cutout right: " : ": ");
            for (int mode : {0, 1, 2})
            {
                g_settings.touchStick = mode;
                const QJsonObject s = tc.state(on.w, on.h, true);
                check(s["look"].toString().toStdString() == look, where + "the look is " + s["look"].toString().toStdString());
                for (const auto& [name, bit] : Bits)
                {
                    const QRectF r = rect(s, name);
                    check(!r.isEmpty() && QRectF(0, 0, on.w, on.h).contains(r), where + name + " is whole in the window");
                    const bool round = std::abs(r.width() - r.height()) < 0.01;
                    // its middle and its ends: a plate's points, a disc's four sides
                    for (const QPointF& p : {r.center(), QPointF(r.left() + 1, r.center().y()), QPointF(r.right() - 1, r.center().y()), QPointF(r.center().x(), r.top() + 1), QPointF(r.center().x(), r.bottom() - 1)})
                        check(tc.hit(p, on.w, on.h, true) == bit, where + name + " is tapped where it is drawn" + (round ? "" : ", to its points"));
                }
                for (const char* face : {"X", "A", "B", "Y"})
                    check(tc.hit(rect(s, face).center(), on.w, on.h, false) == 0 && rect(tc.state(on.w, on.h, false), face).isEmpty(), where + face + " is away while the battle has its own");
                const QRectF left = rect(s, mode ? "STICK" : "D-PAD");
                const QPointF middle = left.center();
                const double r = left.width() / 2;
                const std::pair<QPointF, melonDS::u32> ways[] = {{{0, -0.7}, 1 << 6}, {{0, 0.7}, 1 << 7}, {{-0.7, 0}, 1 << 5}, {{0.7, 0}, 1 << 4}, {{0.5, -0.5}, 1 << 6 | 1 << 4}};
                for (const auto& [way, bits] : ways)
                    check(tc.hit(middle + way * r, on.w, on.h, true) == (mode ? 0 : bits), where + (mode ? "the stick isn't a D-pad" : "the D-pad's ways"));
                check(tc.stickZone(middle, on.w, on.h) == (mode != 0), where + "a thumb on the stick has it");
            }
        }
    TouchControls::SetInsets({});
    g_settings = {};
}

// The program's own paint in the new look: a finger's stick, what it says of running, a cutout
void shown()
{
    const Window& on = Approved;
    TouchControls tc;
    auto paint = [&](melonDS::u32 held = 0, bool rosa = false) {
        QImage img(on.w * 2, on.h * 2, QImage::Format_ARGB32_Premultiplied);
        img.setDevicePixelRatio(2);
        img.fill(0);
        QPainter p(&img);
        tc.paint(p, on.w, on.h, held, true, false, true, rosa);
        p.end();
        return img;
    };
    g_settings.touchStick = 1;
    const QJsonObject s = tc.state(on.w, on.h, true);
    const QImage rest = paint();
    const QRectF b = rect(s, "B");
    check(b.adjusted(-3, -3, 3, 3).contains(changed(rest, paint(1 << 1))), "B held: only B changes");
    check(!changed(paint(1 << 1), paint(1 << 1, true)).isEmpty(), "... in the player's colour");
    g_settings.touchSolid = true;
    check(!changed(rest, paint()).isEmpty(), "solid is the setting's");
    g_settings.touchSolid = false;
    const QRectF home = rect(s, "STICK");
    tc.stickStart(1, home.center() + QPointF(30, 0), on.w, on.h);
    const QImage held = paint();
    tc.stickMove(home.center() + QPointF(30 + home.width(), 0));
    const QImage run = paint();
    check(!changed(rest, held).isEmpty() && !changed(held, run).isEmpty(), "the stick follows the finger, and shows that it runs");
    TouchControls::StickEnd();
    check(changed(rest, paint()).isEmpty(), "let go, it is at rest again");
    check(tc.state(400, 800, true)["look"] == "today", "upright they are as today");
    g_settings = {};
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    buttons();
    pad();
    sticks();
    kept();
    if (qEnvironmentVariableIsSet("DUO_MOCKUPS")) parts();
    else printf("(DUO_MOCKUPS isn't set: not compared with the approved parts)\n");
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES")) pictures(qEnvironmentVariable("DUO_LOOK_PICTURES"));
    taps("today");
    if (qEnvironmentVariableIsSet("DUO_ROM"))
    {
        UiLook::SetGame(qEnvironmentVariable("DUO_ROM"));
        check(UiLook::Switch({"touch", "touch:phone"}).isEmpty(), "the look can be switched on");
        taps("new");
        shown();
        UiLook::Switch({});
        check(TouchControls().state(1200, 540, true)["look"] == "today", "switched off they are as today");
    }
    else printf("(DUO_ROM isn't set: the program's own buttons only in today's look)\n");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
