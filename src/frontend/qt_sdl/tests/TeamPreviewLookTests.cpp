/*
    Duotone: Pick four's team preview in the new look (TeamPreviewLook.h; Duotone docs/EMULATOR_BATTLE_UI.md
    "The team preview in the new look"), alone, without a battle or the Gym behind it:
      - every card and button has its place to tap, inside the window at every size, none over another;
      - what is picked, where the cursor is and whether BATTLE! can be pressed all show;
      - the window comes from below the screen;
      - what it keeps is within what a screen may, with the longest names too.

        cmake --build <build> --target duotone-previewlook-tests && [DUO_ROM=<ROM>] <build>/duotone-previewlook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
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

// The page, and where a control of it is in the window (as TeamPreview::paintLook asks)
struct Drawn { QImage picture; std::array<QRectF, 14> controls; };

Drawn paint(const View& v, const Glass& on = WindowGlass({1920, 1080}))
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), v.rosa);
    Paint(page, art(), v);
    const Layout l = LayoutOf(page);
    for (int i = 0; i < 14; i++) d.controls[size_t(i)] = page.toWindow(l.control(i), UiPage::Foot);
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
        check(a != paint(moved, glass).picture, glass.name + ": where the cursor is shows");
        check(a != paint(ready, glass).picture, glass.name + ": BATTLE! can be pressed: it shows");
        check(a != paint(rosa, glass).picture, glass.name + ": in the player's colour");
        QImage empty(a.size(), a.format());
        empty.setDevicePixelRatio(a.devicePixelRatio());
        empty.fill(0xFF4A8A4A);
        check(paint(below, glass).picture == empty, glass.name + ": it comes from below the screen");
        MenuPictures::ClearThisThread();
        paint(view(QString(12, 'W')), glass);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
              glass.name + ": what it keeps is within what a screen may");
    }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    looks();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))
    {
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        check(paint(view()).picture.save(dir + "/preview.png"), "the picture is saved");
        check(paint(view(QString(12, 'W')), PhoneGlasses(Rows).front()).picture.save(dir + "/preview-phone.png"), "the phone's is saved");
        check(paint(picked()).picture.save(dir + "/preview-picked.png"), "the picture with four picked is saved");
        check(paint(picked(), PhoneGlasses(Rows).front()).picture.save(dir + "/preview-picked-phone.png"), "the phone's with four picked is saved");
    }
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
