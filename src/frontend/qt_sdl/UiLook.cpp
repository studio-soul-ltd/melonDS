#include "UiLook.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <iterator>
#include <memory>
#include <mutex>

#include <QElapsedTimer>
#include <QJsonArray>

namespace UiLook
{
namespace
{
constexpr int Screens = int(Screen::Count);
constexpr const char* Names[] = {"xmenu", "bag", "shop", "party", "options", "townmap", "routedex", "summary", "stats", "newgame", "picker", "saves", "loading", "title", "firststart", "opening", "naming", "touch", "credits", "round_menu", "pc", "report", "palpad", "xtransceiver", "medals", "coop", "account", "keys", "vs", "pokedex", "save", "card", "levelup", "moveoffer", "places", "run", "tierdeck", "beaten", "caught", "moves", "starter", "preview", "popups", "camera_bar", "battle"};
static_assert(std::size(Names) == Screens, "every screen has a name");

// The screens that are on: on a computer, and with a phone's layout
struct Chosen
{
    std::array<bool, Screens> computer{}, phone{};
    bool any() const { return *this != Chosen(); }
    bool operator!=(const Chosen& o) const { return computer != o.computer || phone != o.phone; }
};

// These keep today's look with a phone's layout: nobody has approved a drawing of them for a phone
constexpr Screen NotOnPhones[] = {Screen::Places, Screen::TierDeck, Screen::Beaten, Screen::Caught};

constexpr Chosen AllBut(const Screen (&notOnPhones)[std::size(NotOnPhones)])
{
    Chosen c;
    for (bool& on : c.computer) on = true;
    for (bool& on : c.phone) on = true;
    for (const Screen s : notOnPhones) c.phone[int(s)] = false;
    return c;
}

// The screens players see in the new look
constexpr Chosen Released = AllBut(NotOnPhones);

// Changes `to` by "bag" (on), "bag:phone" (on with a phone's layout), "-bag" (today's look), "none" (today's look
// everywhere): "" or what is wrong
QString Apply(const QStringList& words, Chosen& to)
{
    for (const QString& word : words)
    {
        QString name = word.trimmed();
        if (name == "none")
        {
            to = Chosen();
            continue;
        }
        const bool on = !name.startsWith('-');
        if (!on) name.remove(0, 1);
        const bool phone = name.endsWith(":phone");
        if (phone) name.chop(6);
        const auto found = std::find_if(std::begin(Names), std::end(Names), [&](const char* n) { return name == n; });
        if (found == std::end(Names)) return QString("no screen \"%1\" has the new look").arg(word);
        (phone ? to.phone : to.computer)[found - std::begin(Names)] = on;
    }
    return "";
}

constexpr int MostRoms = 4;   // (one a window, and more windows than anybody plays with)

std::atomic<bool> AnyOn{false};   // All() sets it: who asks takes that first. (For is asked in every paint: with nothing on it stops here)

struct Looks
{
    std::mutex mutex;
    Chosen on = Released;
    QStringList roms;                    // the files noted, the newest first; once `art` is whole, the one it is from
    std::unique_ptr<const RomArt> art;   // a whole one stays for good: a screen may hold it
    int reads = 0;                       // how often a ROM's file was read

    Looks()
    {
#ifndef IRON_RELEASE
        Chosen asked = Released;
        const QString wrong = Apply(qEnvironmentVariable("IRON_UI_LOOK").split(',', Qt::SkipEmptyParts), asked);
        if (wrong.isEmpty()) on = asked;
        else fprintf(stderr, "Duotone: IRON_UI_LOOK isn't used: %s\n", qPrintable(wrong));
#endif
        AnyOn = on.any();
    }
};

Looks& All()
{
    static Looks looks;
    return looks;
}

// Reads the file, once, on the thread that asked, and says in one line how it went
std::unique_ptr<const RomArt> Read(const QString& romFile)
{
    QElapsedTimer clock;
    clock.start();
    auto art = std::make_unique<const RomArt>(romFile);
    const QJsonObject report = art->report(), missing = report["missing"].toObject();
    if (missing.isEmpty()) printf("Duotone: the new look: %d parts read in %d ms\n", report["parts"].toInt(), int(clock.elapsed()));
    else printf("Duotone: the new look stays off, %d parts aren't in this ROM as they should be: %s: %s\n", int(missing.size()),
                qPrintable(missing.begin().key()), qPrintable(missing.begin().value().toString()));
    const QJsonObject without = report["without"].toObject();
    if (missing.isEmpty() && !without.isEmpty())
        printf("Duotone: the new look: %d 3D pictures can't be made, the small ones stand there: %s: %s\n", int(without.size()),
               qPrintable(without.begin().key()), qPrintable(without.begin().value().toString()));
    return art;
}
}

void SetGame(const QString& romFile)
{
    Looks& l = All();
    std::lock_guard<std::mutex> lock(l.mutex);
    if (l.art && l.art->whole()) return;
    l.roms.removeAll(romFile);
    l.roms.prepend(romFile);
    while (l.roms.size() > MostRoms) l.roms.removeLast();
    l.art = nullptr;   // (files that couldn't be used are tried again now, not at every paint)
}

const RomArt* For(Screen screen, bool phone)
{
    Looks& l = All();
    if (!AnyOn) return nullptr;
    std::lock_guard<std::mutex> lock(l.mutex);
    if (l.roms.isEmpty() || !(phone ? l.on.phone : l.on.computer)[int(screen)]) return nullptr;
    if (!l.art)
        for (const QString& rom : QStringList(l.roms))
        {
            l.art = Read(rom);
            l.reads++;
            if (l.art->whole()) { l.roms = {rom}; break; }
        }
    return l.art->whole() ? l.art.get() : nullptr;
}

const RomArt* ForAny(Screen screen, bool phone)
{
#ifndef IRON_RELEASE
    static const bool ours = qEnvironmentVariableIsSet("IRON_UI_STAND_IN");
#else
    constexpr bool ours = false;
#endif
    if (const RomArt* art = ours ? nullptr : For(screen, phone)) return art;
    return Ours(screen, phone);
}

const RomArt* Ours(Screen screen, bool phone)
{
    Looks& l = All();
    if (!AnyOn) return nullptr;
    std::lock_guard<std::mutex> lock(l.mutex);
    return (phone ? l.on.phone : l.on.computer)[int(screen)] ? &RomArt::StandIn() : nullptr;
}

const RomArt* Sideways::at(QSizeF window, bool phone, bool keep)
{
    const bool tall = window.height() > window.width();
    if (keep) upright = tall;
    return tall ? nullptr : For(screen, phone);
}

const RomArt* Sideways::now(bool phone) const { return upright ? nullptr : For(screen, phone); }

QString Switch(const QStringList& screens)
{
    Chosen asked;
    const QString wrong = Apply(screens, asked);
    if (!wrong.isEmpty()) return wrong;
    Looks& l = All();
    std::lock_guard<std::mutex> lock(l.mutex);
    l.on = asked;
    AnyOn = asked.any();
    return "";
}

QJsonObject State()
{
    Looks& l = All();
    std::lock_guard<std::mutex> lock(l.mutex);
    QJsonArray on;
    for (int i = 0; i < Screens; i++)
    {
        if (l.on.computer[i]) on << Names[i];
        if (l.on.phone[i]) on << QString(Names[i]) + ":phone";
    }
    QJsonObject o = l.art ? l.art->report() : QJsonObject();
    o["on"] = on;
    o["rom"] = l.roms.value(0);
    o["reads"] = l.reads;   // (0 while nothing was ever on)
    return o;
}
}
