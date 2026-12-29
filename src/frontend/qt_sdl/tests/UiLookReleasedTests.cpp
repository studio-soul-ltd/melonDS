/*
    Duotone: which screens players have in the new look (UiLook.h; Duotone docs/UI_LOOK_BUILD.md "Which screens
    have it"). Built twice: duotone-uilookours-tests as our own build, where IRON_UI_LOOK changes the list, and
    duotone-uilookplayers-tests as a player's (IRON_RELEASE), where it changes nothing.

        cmake --build <build> --target duotone-uilookours-tests duotone-uilookplayers-tests, then run each
        (Duotone: make emulator-look-test)

    IRON_UI_LOOK is read once, at the first question, so this program starts itself again for each value.
    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>
#include <cstring>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStringList>

#include "UiLook.h"

namespace
{
#ifdef IRON_RELEASE
constexpr bool Players = true;
#else
constexpr bool Players = false;
#endif

int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what, const QStringList& seen)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s (%s)\n", what, qPrintable(seen.join(',')));
}

// The screens that are on in a program started with this IRON_UI_LOOK
QStringList On(const QString& words)
{
    QProcess again;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("IRON_UI_LOOK", words);
    again.setProcessEnvironment(env);
    again.start(QCoreApplication::applicationFilePath(), {"--say"});
    again.waitForFinished();
    QStringList on;
    for (const QJsonValue& name : QJsonDocument::fromJson(again.readAllStandardOutput()).array()) on << name.toString();
    return on;
}

QStringList Without(QStringList list, const QString& name)
{
    list.removeAll(name);
    return list;
}
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    if (argc > 1 && !std::strcmp(argv[1], "--say"))
    {
        puts(QJsonDocument(UiLook::State()["on"].toArray()).toJson(QJsonDocument::Compact).constData());
        return 0;
    }

    const QStringList released = On("");
    QStringList computer, phone, computerOnly;
    for (const QString& name : released) (name.endsWith(":phone") ? phone : computer) << name;
    for (const QString& name : computer)
        if (!phone.contains(name + ":phone")) computerOnly << name;
    check(computer.size() == int(UiLook::Screen::Count), "a computer: every screen", computer);
    check(computerOnly == QStringList{"places", "tierdeck", "beaten", "caught"}, "a phone: every screen but these four", computerOnly);

    const auto ours = [&](const QStringList& list) { return Players ? released : list; };
    QStringList seen = On("none");
    check(seen == ours({}), "none: today's look everywhere, in our own build only", seen);
    seen = On("none,bag:phone, xmenu");
    check(seen == ours({"xmenu", "bag:phone"}), "none, then names: only those, in our own build only", seen);
    seen = On("-bag");
    check(seen == ours(Without(released, "bag")), "-bag: all but the Bag on a computer, in our own build only", seen);
    seen = On("none,bga");
    check(seen == released, "a name that isn't a screen's: nothing changes", seen);

    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
