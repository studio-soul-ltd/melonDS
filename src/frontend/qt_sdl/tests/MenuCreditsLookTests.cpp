/*
    Duotone: Credits & licences in the new look (MenuCreditsLook.h; Duotone docs/UI_LOOK_BUILD.md): its page
    alone, without a game behind it:
      - every tab, row and sign has its place to tap, inside the window at every size, none too near another
        for a finger; a section's name and a row partly out of the list have none;
      - what a paint keeps is within what a screen may;
      - a move draws the rows and the help and nothing else; the column rests on a line's top;
      - long names, many names on a card and a sign the font lacks don't break anything.

        cmake --build <build> --target duotone-creditslook-tests && [DUO_ROM=<ROM>] <build>/duotone-creditslook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "MenuCreditsLook.h"
#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "TouchControls.h"

bool TouchControls::PhoneLayout() { return false; }

using namespace CreditsLook;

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

UiPrompts prompts()
{
    return UiPrompts([](int action) { return KeyBindings::HintFor(KeyBindings::Bindings::Defaults(), {}, false, action); },
                     {{{UiButton::Up, UiButton::Down}, "CHOOSE"}, {{UiButton::L, UiButton::R}, "TABS"}, {{UiButton::B}, "BACK"}});
}

QImage blob(int w, int h)
{
    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(240, 150, 60));
    return img;
}

const char* const Fan = "A free fan project. Not affiliated with or endorsed by Nintendo, Game Freak, Creatures or The Pokémon Company.";

View duotone()
{
    View v;
    v.rows = {{"credits.row.0", "YOUR OWN COPY", "", "Pokémon Black 2 (US)", false, {}}, {"credits.row.1", "SOURCE CODE", "GPL-3.0 or later", "Studio Soul Ltd", false, {}},
              {"credits.row.2", "MADE WITH", "", "", true, {}}, {"credits.row.3", "melonDS", "GPL-3.0", "Arisotura and the melonDS team", false, {}},
              {"credits.row.4", "battler", "MIT", "Jackson Nestelroad", false, {}}, {"credits.row.5", "Pixelbasel", "OFL 1.1", "GGBotNet", false, {}}, {"credits.row.6", "Qt", "LGPL-3.0", "The Qt Company", false, {}},
              {"credits.row.7", "SSEQPlayer", "WTFPL", "Naram Qashat and kode54", false, {}}};
    v.picked = 3;
    v.count = 21;
    v.help = "Duotone's app is a modified melonDS. Its full source is public.";
    v.link = "github.com/melonDS-emu/melonDS";
    v.says = Fan;
    return v;
}

View artists(const Column& column)
{
    View v;
    v.tab = 1;
    for (const char* form : {"Icy Snow", "Polar", "Tundra", "Continental", "Jungle", "Elegant", "Modern"})
        v.rows.push_back({QString("credits.mon.%1").arg(v.rows.size()), "Vivillon", form, "", false, blob(32, 32)});
    v.picked = 0;
    v.count = 84;
    v.field = {"Viv", false, false, false, true};
    v.column = &column;
    v.says = Fan;
    return v;
}

View licences(const Column& column)
{
    View v;
    v.tab = 2;
    for (const char* name : {"Everything", "Duotone", "melonDS", "SSEQPlayer", "Teakra", "blip_buf", "Dolphin's emitters", "FatFs"})
        v.rows.push_back({QString("credits.licence.%1").arg(v.rows.size()), name, "GPL-3.0", "", false, {}});
    v.picked = 2;
    v.count = 37;
    v.column = &column;
    v.says = Fan;
    return v;
}

Column vivillon(int names = 4)
{
    Column c(art());
    c.title("Vivillon", "Icy Snow Pattern");
    std::vector<std::pair<QString, QString>> who = {{"Sprite", "Basic Vanillite"}, {"", "Larryturbo"}, {"Animation", "Antiant"}, {"Shiny", "TheAetherPlayer"}, {"", "Legitimate Username"}, {"", "(from the base form)"}};
    who.resize(names);
    c.sides({"Front", "Animated", who, blob(65, 65)}, {"Back", "Animated", who, blob(90, 96)});
    for (const char* line : {"Earlier version by Wobblebuns", "Checked by TheAetherPlayer", "Smogon Sprite Project, X/Y Sprite Project"}) c.text(line, false, 14);
    return c;
}

Column licence()
{
    Column c(art());
    c.head("melonDS", "GPL-3.0 or later", 20);
    for (int i = 0; i < 30; i++)
    {
        c.text("Everyone is permitted to copy and distribute verbatim copies of this license document, but changing it is not allowed.");
        c.gap(7);
    }
    return c;
}

struct Drawn { QImage picture; UiTargets targets = {}; QJsonObject list = {}, column = {}; };

Drawn paint(const View& v, const Glass& on)
{
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied)};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), false, d.targets, true);
    Paint(page, art(), v, prompts());
    UiScroll list, column;
    PaintSigns(page, v, list, column, 0, true);
    d.list = list.state();
    d.column = column.state();
    return d;
}
Drawn paint(const View& v, QSize size = {1920, 1080}) { return paint(v, WindowGlass(size)); }
int highOn(const Glass& glass)
{
    QImage none(1, 1, QImage::Format_ARGB32_Premultiplied);
    none.setDevicePixelRatio(glass.density);
    QPainter p(&none);
    return UiPage(p, glass.room, art(), false).high();
}

QRect changed(const QImage& a, const QImage& b)
{
    QRect r;
    for (int y = 0; y < a.height(); y++)
        for (int x = 0; x < a.width(); x++)
            if (a.pixel(x, y) != b.pixel(x, y)) r |= QRect(x, y, 1, 1);
    return r;
}

void taps()
{
    const Column mon = vivillon(), text = licence();
    for (const View& v : {duotone(), artists(mon), licences(text)})
        for (const Glass& glass : AllGlasses(UiPage::Low))
        {
            const Drawn on = paint(v, glass);
            const UiTargets& at = on.targets;
            const int high = highOn(glass), seen = ListOf(v.tab, high).seen;
            const std::string where = "tab " + std::to_string(v.tab) + ", " + glass.name + ": ";
            QStringList names{"credits.close", "credits.back", "credits.tab.0", "credits.tab.1", "credits.tab.2"};
            for (int i = 0; i < std::min(seen, int(v.rows.size())); i++)
                if (!v.rows[i].heading) names << v.rows[i].key;
            if (v.tab == 1) names << "credits.all";
            for (const QString& name : names)
            {
                const QRectF r = at.rect(name);
                check(!r.isEmpty() && glass.room.at.contains(r) && at.at(r.center()) == name, where + name.toStdString());
            }
            if (v.tab == 1)
            {
                const QRectF field = at.rect("credits.field");
                check(at.at(field.center()) == "credits.field", where + "the search beside its cross");
            }
            check(at.crowded().isEmpty(), where + "too near another: " + at.crowded().join(' ').toStdString());
            check(at.at(QPointF(2, 2)).isEmpty(), where + "beside the page is nothing");
            check(seen >= 4 && on.list["shown"].toBool() == (glass.room.phone && v.count > seen), where + "the list says that it scrolls, on a phone");
            check(on.column["shown"].toBool() == (glass.room.phone && v.column && v.column->high() > ColumnHigh(high)), where + "so does the right side");
            const auto& last = v.rows[std::min(seen, int(v.rows.size())) - 1];
            if (const QJsonArray bar = on.list["bar"].toArray(); !bar.isEmpty()) check(at.rect(last.key).right() <= bar[0].toDouble(), where + "the rows end before the sign");
        }
    const UiTargets at = paint(duotone()).targets;
    check(at.rect("credits.row.2").isEmpty(), "a section's name isn't tapped");
    check(at.rect("credits.row.7").isEmpty(), "nor a row that is out of the list");
    View moved = duotone();
    moved.first = -40;
    const UiTargets between = paint(moved).targets;
    check(between.rect("credits.row.0").isEmpty() && !between.rect("credits.row.1").isEmpty(), "while it moves, a row partly out has no place");
}

void kept()
{
    const Column mon = vivillon(), text = licence();
    for (const View& v : {duotone(), artists(mon), licences(text)})
    {
        MenuPictures::ClearThisThread();
        paint(v);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered,
              "tab " + std::to_string(v.tab) + ": " + std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
        printf("tab %d: %d pieces cover %.2f screens\n", v.tab, c.kept, screens);
    }
}

void moves()
{
    View v = duotone(), next = v;
    next.picked = 4;
    const Drawn a = paint(v);
    const QRect r = changed(a.picture, paint(next).picture);
    check((a.targets.rect("credits.row.3") | a.targets.rect("credits.row.4")).toAlignedRect().contains(r) && !r.isNull(), "a move changes the two rows alone");
    next = v;
    next.help = "The battle engine.";
    const QRect help = changed(a.picture, paint(next).picture);
    check(help.isNull() ? !art().whole() : help.top() >= 812 && help.bottom() < 944, "other words change the help alone");

    const int Shown = ColumnHigh(PixelCanvas::High);
    const Column text = licence();
    check(text.high() > Shown && text.lineAt(0, Shown) == 0 && text.lineAt(1 << 20, Shown) == text.high() - Shown, "the column goes from its start to its end");
    const int rest = text.lineAt(300, Shown);
    check(rest > 0 && text.lineAt(rest, Shown) == rest && std::abs(rest - 300) <= 60, "and rests on a line's top: " + std::to_string(rest));
    const Column mon = vivillon();
    check(mon.high() <= Shown && mon.lineAt(200, Shown) == 0, "a Pokemon's credits need no scrolling");
    View read = licences(text);
    const Drawn at = paint(read);
    read.from = rest;
    const QRect scrolled = changed(at.picture, paint(read).picture);
    check(!scrolled.isNull() && QRect(772, 140, 1104, 800).contains(scrolled), "reading on changes the right side alone");
}

void odd()
{
    View v = duotone();
    v.rows[3].name = QString("a very long name of a library ").repeated(5);
    v.rows[3].value = QString("many people and ").repeated(9);
    v.rows[4].name = "\u0416\u4E2D";   // (the font has neither)
    v.help = QString("more words than two lines can hold ").repeated(7);
    paint(v);
    const Column many = vivillon(6);
    paint(artists(many));
    View none = artists(many);
    none.rows.clear();
    none.picked = -1;
    none.none = "No Pokémon with a fan-made sprite matches \"zzzz\". #1-649 use the original game's sprites.";
    none.field = {"", true, true, true, false};
    none.asks = "TYPE A NAME";
    check(paint(none).targets.rect("credits.all").isEmpty(), "an empty search has nothing to clear");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    taps();
    kept();
    moves();
    odd();
    if (qEnvironmentVariableIsSet("DUO_LOOK_PICTURES"))   // to look at beside the approved ones
    {
        const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES");
        const Column mon = vivillon(), text = licence();
        check(paint(duotone()).picture.save(dir + "/credits-duotone.png"), "the picture is saved");
        check(paint(artists(mon)).picture.save(dir + "/credits-artists.png"), "the artists' is saved");
        check(paint(licences(text)).picture.save(dir + "/credits-licences.png"), "the licences' is saved");
        const Glass phone = PhoneGlasses(UiPage::Low).front();
        check(paint(duotone(), phone).picture.save(dir + "/credits-duotone-phone.png") && paint(artists(mon), phone).picture.save(dir + "/credits-artists-phone.png")
              && paint(licences(text), phone).picture.save(dir + "/credits-licences-phone.png"), "a phone's are saved");
    }
    check(!art().whole() || art().report()["mistakes"].toArray().isEmpty(), "every part drawn is asked for as it can be");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
