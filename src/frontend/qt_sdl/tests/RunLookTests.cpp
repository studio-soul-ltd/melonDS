/*
    Duotone: the run card and its badge in the new look (RunLook.h;
    Duotone docs/UI_LOOK_CARDS.md), alone, without a run.

        cmake --build <build> --target duotone-runlook-tests && [DUO_ROM=<ROM>] <build>/duotone-runlook-tests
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
#include "RunLook.h"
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

KeyBindings::Hint keys(int action)
{
    KeyBindings::Hint h;
    h.name = action < KeyBindings::Buttons ? "X" : "P";
    return h;
}
KeyBindings::Hint nothing(int) { return {}; }

const RunLook::Section Held{"Held until you win:", {QString::fromUtf8("Star Piece \u00d72"), QString::fromUtf8("Potion \u00d71"), "$1200 in prize money"}, false};

// One Roll: every effect in full
RunLook::View told()
{
    RunLook::View v;
    v.title = "Floccesy Woods";
    v.note = "This run's effects:";
    v.more = "More effects wait further in.";
    v.ok = "OK";
    v.effects = {{"buff", "Head Start", "Your Pokemon move first in the first turn of every battle, whatever their Speed may be here.", 0},
                 {"debuff", "Cursed Ground", "Your Pokemon lose a little HP at the end of each turn.", 0},
                 {"neutral", "Twisted Space", "The slower Pokemon move first.", 0}};
    v.sections = {Held};
    return v;
}
// `rolls` of them: only the names
RunLook::View named(int rolls, int each = 5)
{
    static const char* const Lists[] = {"buff", "debuff", "neutral"};
    static const char* const Names[] = {"Treasure Sense", "Cursed Ground", "Twisted Space", "Molten Ground", "Steady Nerves"};
    static const char* const Heads[] = {"This place's own", "Second roll", "Third roll (new)"};
    RunLook::View v = told();
    v.effects.clear();
    for (int r = 0; r < rolls; r++)
    {
        v.heads << Heads[r];
        for (int i = 0; i < each; i++) v.effects.push_back({Lists[(i + r) % 3], Names[i], told().effects[i % 3].text, r});
    }
    return v;
}
RunLook::View payout(bool waits)
{
    RunLook::View v;
    v.title = "You won the run!";
    v.note = "$1200 in prize money";
    v.ok = "OK";
    v.sections = {{"Into your Bag:", {QString::fromUtf8("Star Piece \u00d72"), QString::fromUtf8("Rare Candy \u00d71")}, false},
                  {"Materials:", {QString::fromUtf8("Moss Stone \u00d73")}, false}};
    if (waits) v.sections.push_back({"Waiting for room in your Bag:", {QString::fromUtf8("Hyper Potion \u00d75"), QString::fromUtf8("Revive \u00d72")}, true});
    return v;
}

RunLook::View lost()
{
    RunLook::View v;
    v.title = "Your run ended";
    v.note = "What was held for the boss is lost.";
    v.ok = "OK";
    v.sections = {{"You lost:", {QString::fromUtf8("Star Piece \u00d71"), QString::fromUtf8("Rare Candy \u00d72"), "$540 in prize money"}, false}};
    return v;
}
// As many lines as a toast has (RunToast::MostLines), the longest there are among them
QStringList said()
{
    return {"+1 Nugget", "+2 Hyper Potion (held)", "+$1260 prize money", "+$540 prize money (held)", "+1 Swampertite (held)",
            QString::fromUtf8("Into your Materials: Thunder Stone \u00d712"), QString::fromUtf8("Into your Crates: Exp. Candy XL \u00d73"), "+1 Never-Melt Ice"};
}

QImage ground(const Glass& on)
{
    QImage out(on.pixels, QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(on.density);
    out.fill(0xFF4A8A4A);
    return out;
}
struct Shown
{
    QImage picture;
    UiTargets targets;
    QRectF card;
};
Shown card(const RunLook::View& v, const Glass& glass, bool rosa = false)
{
    Shown s;
    s.picture = ground(glass);
    QPainter p(&s.picture);
    UiPage page(p, glass.room, art(), rosa, s.targets, true);
    const UiPrompts close(glass.room.phone ? nothing : keys, {{{UiButton::A}, QString()}});
    s.card = RunLook::Paint(page, art(), v, close, rosa);
    return s;
}
Shown badge(const std::vector<RunLook::Effect>& effects, const Glass& glass)
{
    Shown s;
    s.picture = ground(glass);
    QPainter p(&s.picture);
    UiPage page(p, glass.room, art(), false, s.targets, true);
    RunLook::PaintBadge(page, art(), effects, "Effects");
    return s;
}

// ... with the badge above it, as on the map; the badge's target in `targets`, the toast's place in `card`
Shown toast(const QStringList& lines, const Glass& glass)
{
    Shown s;
    s.picture = ground(glass);
    QPainter p(&s.picture);
    UiPage page(p, glass.room, art(), false, s.targets, true);
    RunLook::PaintBadge(page, art(), told().effects, "Effects");
    s.card = RunLook::PaintToast(page, art(), lines);
    return s;
}

const Glass Computer = WindowGlass({1920, 1080});

// Three full Rolls and far more loot than there is room for
RunLook::View most(RunLook::View v)
{
    for (int i = 0; i < 24; i++) v.sections.front().lines << QString::fromUtf8("Hyper Potion \u00d7%1").arg(i + 1);
    return v;
}

void stands()
{
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (const auto& [name, v] : std::vector<std::pair<std::string, RunLook::View>>{{"one roll", told()}, {"two rolls", named(2)}, {"three rolls", named(3)}, {"a payout", payout(false)},
                                                                                       {"a payout with what waits", payout(true)}, {"much loot", most(told())}, {"three rolls, much loot", most(named(3))}, {"a big payout", most(payout(true))}, {"a run lost", lost()}, {"much lost", most(lost())}})
        {
            const std::string at = glass.name + ", " + name + ": ";
            const Shown s = card(v, glass);
            check(glass.window().contains(s.card), at + "the card is in the window");
            check(s.card.contains(s.targets.rect(RunLook::OkTarget)) && !s.targets.rect(RunLook::OkTarget).isEmpty(), at + "OK is on it");
            check(!glass.room.phone || s.targets.crowded().isEmpty(), at + "a finger is sure of each: " + s.targets.crowded().join(", ").toStdString());
            for (int i = 0; i < int(v.effects.size()); i++)
                check(s.targets.rect(RunLook::EffectTarget(i)).isEmpty() == v.heads.isEmpty(), at + "names can be tapped where their texts aren't shown");
        }
}

void picks()
{
    RunLook::View v = named(3);
    const Shown first = card(v, Computer);
    v.picked = 6;
    const Shown other = card(v, Computer);
    check(first.picture != other.picture && first.card == other.card, "another effect picked: another picture, the card stays as big");
    UiTargets t = other.targets;
    const QPointF at = t.rect(RunLook::EffectTarget(7)).center();
    t.press(at);
    check(t.lift(at) == RunLook::EffectTarget(7), "a tap on a name is that effect's");

    std::vector<RunLook::Effect> e = named(2, 3).effects;
    e.pop_back();   // columns of three and of two
    check(RunLook::Step(e, 0, 0, 1) == 1 && RunLook::Step(e, 1, 0, -1) == 0, "down and up in a column");
    check(RunLook::Step(e, 0, 0, -1) == 0 && RunLook::Step(e, 2, 0, 1) == 2, "it stays at a column's ends");
    check(RunLook::Step(e, 1, 1, 0) == 4 && RunLook::Step(e, 4, -1, 0) == 1, "across to the same row");
    check(RunLook::Step(e, 2, 1, 0) == 4, "a shorter column: its last");
    check(RunLook::Step(e, 3, 1, 0) == 3 && RunLook::Step(e, 0, -1, 0) == 0, "it stays at the card's sides");
    check(RunLook::Step({}, 0, 1, 0) == 0 && RunLook::Step(e, 99, 0, 1) == 0, "nothing there: the first");
}

void tells()
{
    check(card(named(3), Computer, true).picture != card(named(3), Computer).picture, "Rosa has her colour");
    const Shown three = badge(told().effects, Computer), none = badge({}, Computer);
    check(three.targets.rect(RunLook::BadgeTarget).width() > none.targets.rect(RunLook::BadgeTarget).width(), "the badge has a square for each effect");
    for (const Glass& glass : AllGlasses(UiPage::Low))
        check(glass.window().contains(badge(named(3).effects, glass).targets.rect(RunLook::BadgeTarget)), glass.name + ": the badge is in the window");
    if (!art().whole()) return;
    for (int i = 0; i < 3; i++)
    {
        const int lines = RunLook::TextLines(art(), told(), false, i);
        check(lines >= 1 && lines <= 2, "an effect's text takes two lines at most, " + std::to_string(lines));
    }
}

void toasts()
{
    for (const Glass& glass : AllGlasses(UiPage::Low))
    {
        const Shown one = toast({said().first()}, glass), all = toast(said(), glass);
        check(glass.window().contains(all.card), glass.name + ": the longest toast is in the window");
        check(all.card.top() >= all.targets.rect(RunLook::BadgeTarget).bottom(), glass.name + ": it is under the badge");
        check(all.card.right() < glass.window().center().x(), glass.name + ": it stays on the left");
        check(all.card.topLeft() == one.card.topLeft() && all.card.height() > one.card.height(), glass.name + ": it grows down with its lines");
    }
}

void kept()
{
    for (const Glass& glass : {Computer, PhoneGlasses(UiPage::Low).front()})
    {
        MenuPictures::ClearThisThread();
        card(named(3), glass);
        const MenuPictures::Counts once = MenuPictures::ThisThread();
        card(named(3), glass);
        check(MenuPictures::ThisThread().kept == once.kept, glass.name + ": unchanged, nothing is painted again");
        check(once.kept > 0 && once.kept <= PixelCanvas::MostPieces && qreal(once.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
              glass.name + ": what it keeps is within what a screen may");
    }
}

// Every state; texts that don't fit are among the mistakes the end asks for
void pictures(const QString& dir)
{
    const Glass phone = PhoneGlasses(UiPage::Low).front();
    RunLook::View none = told(), picked = named(3);
    none.effects.clear();
    none.note = "No effects yet.";
    none.more.clear();
    none.sections.front().lines = QStringList{"Nothing yet."};
    picked.picked = 6;
    std::vector<std::pair<QString, QImage>> all;
    for (const auto& [name, glass] : {std::pair<QString, Glass>{"", Computer}, {"phone-", phone}})
    {
        all.push_back({name + "badge", badge(told().effects, glass).picture});
        all.push_back({name + "toast", toast(said().mid(0, 4), glass).picture});
        all.push_back({name + "toast-long", toast(said(), glass).picture});
        for (const auto& [what, v] : std::vector<std::pair<QString, RunLook::View>>{{"none", none}, {"one", told()}, {"two", named(2)}, {"three", named(3)}, {"three-picked", picked}, {"three-much", most(named(3))},
                                                                                   {"payout", payout(false)}, {"payout-waits", payout(true)}, {"payout-much", most(payout(true))}, {"one-much", most(told())}, {"lost", lost()}, {"lost-much", most(lost())}})
            all.push_back({name + what, card(v, glass).picture});
    }
    all.push_back({"three-rosa", card(picked, Computer, true).picture});
    if (!dir.isEmpty()) for (const auto& [name, img] : all) check(img.save(dir + "/run-" + name + ".png"), "saved: " + name.toStdString());
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    stands();
    picks();
    tells();
    toasts();
    kept();
    pictures(qEnvironmentVariable("DUO_LOOK_PICTURES"));
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part drawn is asked for as it can be, every text fits");
    if (art().whole()) for (const QJsonValue& m : mistakes) fprintf(stderr, "  %s\n", qPrintable(m.toString()));
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
