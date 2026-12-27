/*
    Duotone: the report page in the new look (ReportPageLook.h; Duotone docs/UI_LOOK_BUILD.md): its page alone, without
    a window or a report behind it:
      - every button and sign has its place to tap, inside the window at every size, none too near another for a
        finger; while it is sending there is nothing to tap;
      - what a paint keeps is within what a screen may; a letter typed draws the middle, not the bars or the ground;
      - the field's words: every letter is on one line, none is wider than the field, a place and where it stands
        lead to each other, up and down never stay on the line they left;
      - long words, no words, a sign the font lacks, a failure of several lines don't break anything.

        cmake --build <build> --target duotone-reportlook-tests && [DUO_ROM=<ROM>] <build>/duotone-reportlook-tests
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
#include "ReportPageLook.h"
#include "TouchControls.h"

bool TouchControls::PhoneLayout() { return false; }

using namespace ReportLook;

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
                     {{{UiButton::Left, UiButton::Right}, "CHOOSE"}, {{UiButton::A}, "OK"}, {{UiButton::B}, "CLOSE"}});
}

const char* const Said = "I beat Skyla, then my follower walked through the wall of the Gym.";

View asking(const FieldText& text)
{
    View v;
    v.title = "SEND A BUG REPORT";
    v.what = "Tell us what went wrong, and we'll look into it.";
    v.question = "What went wrong? What were you doing?";
    v.example = "For example: in a battle, my Pokémon's HP bar didn't show.";
    v.field = &text;
    v.buttons = {{"send", "SEND"}, {"dontsend", "DON'T SEND"}};
    return v;
}

View told(bool good, const QString& outcome, const QStringList& more)
{
    static const FieldText none(art(), "");
    View v = asking(none);
    v.kind = View::Kind::Told;
    v.good = good;
    v.outcome = outcome;
    v.more = more;
    v.buttons = good ? std::vector<View::Button>{{"close", "CLOSE"}} : std::vector<View::Button>{{"show", "SHOW THE FILE"}, {"close", "CLOSE"}};
    return v;
}

struct Drawn { QImage picture; UiTargets targets; };

Drawn paint(const View& v, QSize window = {1920, 1080}, qreal density = 1)
{
    Drawn d;
    d.picture = QImage(window * density, QImage::Format_ARGB32_Premultiplied);
    d.picture.setDevicePixelRatio(density);
    d.picture.fill(0xFF406040);
    QPainter p(&d.picture);
    UiPage page(p, QRectF(QPointF(), window), art(), false, d.targets, true);
    Paint(page, art(), v, prompts());
    return d;
}

struct Sample { std::string what; View view; };
std::vector<Sample> samples()
{
    static const FieldText none(art(), ""), some(art(), Said);
    View typed = asking(some), sending = asking(none);
    typed.caret = int(QString(Said).size());
    sending.kind = View::Kind::Sending;
    sending.lights = 6;
    sending.buttons.clear();
    return {{"ask", asking(none)}, {"typed", typed}, {"sending", sending}, {"sent", told(true, "Sent. Thank you!", {"The developer will look at it."})},
            {"failed", told(false, "Couldn't send it: no connection to the service.", {"The report is saved on this computer.", "SHOW THE FILE opens its folder: send it to the", "developer another way (an email, a chat)."})},
            {"failed-long", told(false, "Couldn't send it: the report couldn't be made (" + QString("a reason that goes on ").repeated(6) + ").",
                                 {"It couldn't be opened. The report is at: /a/folder/" + QString("with-a-long-name-").repeated(16) + "/report.duoreport"})}};
}

void places()
{
    const struct { QSize window; qreal density; } sizes[] = {{{1920, 1080}, 1}, {{1280, 720}, 2}, {{869, 400}, 2.75}, {{1024, 576}, 1}, {{780, 360}, 3}, {{1024, 768}, 1}};
    for (const Sample& s : samples())
        for (const auto& size : sizes)
        {
            const std::string where = s.what + " at " + std::to_string(size.window.width()) + "x" + std::to_string(size.window.height());
            const UiTargets at = paint(s.view, size.window, size.density).targets;
            for (const View::Button& b : s.view.buttons)
                check(QRectF(QPointF(), size.window).contains(at.rect("report." + b.target)) && at.at(at.rect("report." + b.target).center()) == "report." + b.target, where + ": " + b.target.toStdString());
            for (const char* sign : {"report.cross", "report.arrow"})
                check(at.rect(sign).isEmpty() == s.view.buttons.empty() && (s.view.buttons.empty() || at.at(at.rect(sign).center()) == sign), where + ": " + sign);
            check(at.crowded().isEmpty(), where + ": too near for a finger: " + at.crowded().join(' ').toStdString());
        }
}

void kept()
{
    for (const Sample& s : samples())
    {
        MenuPictures::ClearThisThread();
        paint(s.view);
        const MenuPictures::Counts c = MenuPictures::ThisThread();
        const qreal screens = qreal(c.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High);
        check(c.kept > 0 && c.kept <= PixelCanvas::MostPieces && screens <= PixelCanvas::MostCovered, s.what + ": " + std::to_string(c.kept) + " pieces cover " + std::to_string(screens) + " screens");
    }
    MenuPictures::ClearThisThread();
    const FieldText one(art(), "I"), two(art(), "It");
    paint(asking(one));
    const int before = MenuPictures::ThisThread().kept;
    paint(asking(two));
    check(MenuPictures::ThisThread().kept == before + 1, "a letter typed draws one piece again");
}

void words()
{
    const QString texts[] = {"", Said, "One line\nand another\n\nand one after an empty one\n", QString("nospacesatall").repeated(12), QString("a ").repeated(120), "Pok\u00e9mon, Poke\u0301mon \U0001F600 end"};
    for (const QString& text : texts)
    {
        const FieldText t(art(), text);
        const std::string what = "\"" + text.left(20).toStdString() + "\"";
        QString back;
        for (size_t i = 0; i < t.lines().size(); i++)
        {
            const FieldText::Line& line = t.lines()[i];
            check(text.mid(line.from, line.words.size()) == line.words, what + ": a line is the text's own words from its place on");
            check(UiText::Width(art(), line.words, UiType::Large) <= 376 * 4, what + ": no line is wider than the field");
            check(t.endOf(int(i)) == line.from + line.words.size(), what + ": a line ends where its words do");
            back += line.words;
            if (i + 1 < t.lines().size() && t.lines()[i + 1].from > t.endOf(int(i))) back += '\n';
        }
        check(back == text, what + ": every letter is on one line");
        for (int place = 0; place <= text.size(); place++)
        {
            const int line = t.lineOf(place), left = t.left(line, place), there = t.placeAt(line, left);
            check(t.lineOf(there) == line && t.left(line, there) == left, what + ": place " + std::to_string(place) + " is found again");
            for (int to = 0; to < int(t.lines().size()); to++) check(t.lineOf(t.placeAt(to, left)) == to, what + ": up and down get to the line they go to");
        }
    }
}

void pictures()
{
    const QString folder = qEnvironmentVariable("DUO_LOOK_PICTURES");
    if (folder.isEmpty()) return;
    for (const Sample& s : samples())
    {
        paint(s.view).picture.save(folder + "/report-" + QString::fromStdString(s.what) + ".png");
        paint(s.view, {869, 400}, 2.75).picture.save(folder + "/report-" + QString::fromStdString(s.what) + "-phone.png");
    }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    places();
    kept();
    words();
    pictures();
    const QJsonObject report = art().report();
    if (qEnvironmentVariableIsSet("DUO_ROM"))
    {
        check(art().whole(), "every part is in the ROM");
        check(report["mistakes"].toArray().isEmpty(), "no wrong name, size or words");
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
