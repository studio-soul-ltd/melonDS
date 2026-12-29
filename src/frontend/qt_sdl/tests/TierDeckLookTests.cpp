/*
    Duotone: Bianca's rare Pokemon cards in the new look (TierDeckLook.h; Duotone docs/UI_LOOK_CARDS.md), alone, without a game.

        cmake --build <build> --target duotone-tierdecklook-tests && [DUO_ROM=<ROM>] <build>/duotone-tierdecklook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>

#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "TextAudit.h"
#include "TierDeckLook.h"
#include "TouchControls.h"
#include "WordsWritten.h"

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

const Glass Computer = WindowGlass({1920, 1080});

// A picture of `size` in one colour, standing in for one of the game's
QImage block(QSize size, QRgb colour)
{
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(colour);
    return out;
}

using View = TierDeckLook::View;
constexpr int Steps = 6;

// The page's words are MenuTierDeck.cpp's; the affixes' the longest of its examples'
View step(int at)
{
    struct Tier { const char *name, *share, *count, *odds, *mon, *note; QRgb colour; };
    static const Tier Tiers[TierDeckLook::Tiers] = {
        {"Trained", "10% of wild", "1-2 affixes", "About 1 in 10 wild Pok\u00e9mon", "Patrat", "An affix is a power with a name. It goes before the Pok\u00e9mon's name or after it.", 0xFFB08040},
        {"Gifted", "4% of wild", "2-4 affixes", "About 1 in 25 wild Pok\u00e9mon", "Lillipup", "Gifted ones can carry the rarest powers too.", 0xFFC09060},
        {"Champion", "0.9% of wild", "4-6 affixes", "About 1 in 110 wild Pok\u00e9mon", "Purrloin", "Like Bianca's Purrloin. A Champion is a real catch.", 0xFF8050A0},
        {"Legendary", "0.1% of wild", "6-8 affixes", "About 1 in 1,000 wild Pok\u00e9mon", "???", "Nobody round here has seen one yet.", 0},
    };
    View v;
    v.step = at;
    v.steps = Steps;
    for (int i = 0; i < TierDeckLook::Tiers; i++)
    {
        TierDeckLook::Card& c = v.cards[i];
        c.name = Tiers[i].name;
        c.share = Tiers[i].share;
        c.count = Tiers[i].count;
        if (!Tiers[i].colour) continue;
        c.sprite = block({96, 96}, Tiers[i].colour);
        c.from = QRect(20, 30, 50 + 6 * i, 60);
    }
    v.before = {"Wished by Jirachi", "Once a battle, it survives a hit from full HP with 1 HP."};
    v.after = {"the Survivor", "At half its HP or below, its Defense and Sp. Def go up."};
    v.inBattle = "In battle, tap a Pok\u00e9mon's HP box (or press L) to read its affixes. A foe's show up as it uses them.";
    v.inSummary = "On a Pok\u00e9mon's summary, the Affixes tab lists every one of yours.";
    if (at == 0)
    {
        v.title = "Some Pok\u00e9mon are special";
        v.subtitle = "Now and then a wild Pok\u00e9mon is born stronger. Four tiers: the rarer, the more affixes.";
        return v;
    }
    const bool last = at == Steps - 1;
    v.page = last ? View::Page::WhereToRead : View::Page::Tier;
    v.tier = last ? 2 : at - 1;
    v.mon = Tiers[v.tier].mon;
    v.note = Tiers[v.tier].note;
    v.title = last ? QString("Where to read them") : v.cards[v.tier].name;
    v.subtitle = last ? QString("Catch one and it keeps its tier and its affixes.") : QString("%1, %2").arg(QString::fromUtf8(Tiers[v.tier].odds), v.cards[v.tier].count);
    return v;
}

struct Shown
{
    QImage picture;
    UiTargets targets;
};
Shown shown(const TierDeckLook::View& v, const Glass& glass, bool rosa = false)
{
    Shown s;
    s.picture = QImage(glass.pixels, QImage::Format_ARGB32_Premultiplied);
    s.picture.setDevicePixelRatio(glass.density);
    s.picture.fill(0xFF4A8A4A);
    QPainter p(&s.picture);
    UiPage page(p, glass.room, art(), rosa, s.targets, true);
    TierDeckLook::Paint(page, art(), glass.window(), v, rosa);
    return s;
}

// `moved`: the same page a moment later
void kept(const TierDeckLook::View& v, const TierDeckLook::View& moved, int parts, const std::string& what)
{
    for (const Glass& glass : {Computer, PhoneGlasses(UiPage::Low).front()})
    {
        const std::string at = glass.name + ", " + what + ": ";
        MenuPictures::ClearThisThread();
        shown(v, glass);
        const MenuPictures::Counts once = MenuPictures::ThisThread();
        shown(v, glass);
        check(MenuPictures::ThisThread().made == once.made, at + "unchanged, nothing is painted again");
        check(once.kept > 0 && once.kept <= PixelCanvas::MostPieces && qreal(once.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
              at + "what it keeps is within what a screen may");
        shown(moved, glass);
        const long long more = MenuPictures::ThisThread().made - once.made;
        check(more >= 1 && more <= parts, at + "a moment later only what moved is painted, " + std::to_string(more));
    }
}

void stands()
{
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (int i = 0; i < Steps; i++)
        {
            const std::string at = glass.name + ", page " + std::to_string(i + 1) + ": ";
            const UiTargets t = shown(step(i), glass).targets;
            for (const char* name : {TierDeckLook::Next, TierDeckLook::Skip})
                check(!t.rect(name).isEmpty() && glass.window().contains(t.rect(name)), at + name + " is on the page");
            check(t.rect(TierDeckLook::Back).isEmpty() == (i == 0), at + "Back from the second page on");
            check(!glass.room.phone || t.crowded().isEmpty(), at + "a finger is sure of each: " + t.crowded().join(", ").toStdString());
            for (int tier = 0; tier < TierDeckLook::Tiers; tier++)
            {
                const QRectF card = t.rect(TierDeckLook::CardTarget(tier));
                check(card.isEmpty() == (i == Steps - 1), at + "its cards can be tapped, the last page has none");
                if (card.isEmpty()) continue;
                UiTargets tapped = t;
                tapped.press(card.center());
                check(tapped.lift(card.center()) == TierDeckLook::CardTarget(tier), at + "a tap on card " + std::to_string(tier + 1) + " is that card's");
            }
        }
}

void tells()
{
    for (int i = 1; i < Steps; i++) check(shown(step(i), Computer).picture != shown(step(i - 1), Computer).picture, "page " + std::to_string(i + 1) + " is another picture");
    check(shown(step(1), Computer, true).picture != shown(step(1), Computer).picture, "Rosa has her colour");
}

// The title's band reaches both edges of the window, a phone's cutout and corners too
void reaches()
{
    if (!art().whole()) return;
    for (const Glass& glass : AllGlasses(UiPage::Low))
    {
        const QImage picture = shown(step(1), glass).picture;
        const QRgb ground = picture.pixel(0, picture.height() - 1);   // the game behind, dimmed: nothing stands in the corner
        // how many rows the band has in this column
        const auto painted = [&](int x) {
            int from = 0;
            while (from < picture.height() && picture.pixel(x, from) == ground) from++;
            int to = from;
            while (to < picture.height() && picture.pixel(x, to) != ground) to++;
            return to - from;
        };
        const int middle = painted(picture.width() / 2);
        check(middle > 0 && painted(0) == middle && painted(picture.width() - 1) == middle, glass.name + ": the title's band goes from edge to edge");
    }
}

void keeps()
{
    View frame = step(1), tap = step(Steps - 1);
    frame.cards[0].frame = 1;
    tap.tick = 1;
    kept(step(1), frame, 1, "the sprite's next frame");
    kept(step(Steps - 1), tap, 1, "the finger's next");
}

// The affixes with a line under their names and a line break of their own. `most`: as many lines as a text may have
View titled(int at, bool most = false)
{
    View v = step(at);
    v.before.subtitle = "Jirachi's Champion";
    v.after.subtitle = "The last one standing";
    v.before.text = "Its wish comes true once.\nOnce a battle, it survives a hit from full HP with 1 HP.";
    v.after.text = most ? "At half its HP or below, its Defense and Sp. Def go up.\nIt is faster too, until the end of the battle.\nOnce." : "At half its HP or below:\nits Defense and Sp. Def go up.";
    return v;
}

// How far the note is from the last row above it, in rows of the note's own letters: that row's plate ends between them
qreal underPlates(const View& v, const Glass& glass)
{
    MenuPictures::ClearThisThread();   // (a kept piece writes nothing)
    QJsonArray texts, targets;
    {
        const TextAudit listening(texts, targets);
        shown(v, glass);
    }
    QRectF note, last;
    for (const QJsonValue& text : texts)
    {
        const QJsonArray r = text["r"].toArray();
        const QRectF at(r[0].toDouble(), r[1].toDouble(), r[2].toDouble(), r[3].toDouble());
        const QString words = text["t"].toString();
        if (words.size() > 12 && v.note.startsWith(words)) note = at;   // (a tier's name may start it too)
        if (v.after.text.endsWith(words)) last = at;
    }
    return (note.y() - last.bottom()) / note.height();
}

// What the front tier's affixes say is there to its last word, on every glass; what gives way is the subtitle, then the breaks
void says()
{
    if (!art().whole()) return;
    for (const Glass& glass : AllGlasses(UiPage::Low))
        for (int i = 1; i < Steps - 1; i++)
            for (const bool most : {false, true})
            {
                const std::string at = glass.name + ", page " + std::to_string(i + 1) + (most ? ", the most lines: " : ": ");
                const View v = titled(i, most);
                const QStringList lines = wordsWritten([&] { shown(v, glass); });
                const QString all = lines.join(' ');
                check(TierDeckLook::Fits(art(), v), at + "the details have room");
                check(lines.filter("...").isEmpty(), at + "no line is cut off");
                check(underPlates(v, glass) > 0.35, at + "the last row stands clear of its plate's edge");
                for (const TierDeckLook::Affix* a : {&v.before, &v.after})
                {
                    check(all.contains(a->name) && all.contains(QString(a->text).replace('\n', ' ')), at + "every word of " + a->name.toStdString());
                    if (!most) check(lines.contains(a->subtitle), at + "the subtitle of " + a->name.toStdString());
                }
                check(all.contains(v.note), at + "the note");
            }
    View endless = titled(1);
    for (int i = 0; i < 4; i++) endless.after.text += "\n" + endless.after.text;
    check(!TierDeckLook::Fits(art(), endless), "words without room are told of");
}

// Every page; texts that don't fit are among the mistakes the end asks for
void pictures(const QString& dir)
{
    std::vector<std::pair<QString, QImage>> all;
    for (const auto& [name, glass] : {std::pair<QString, Glass>{"", Computer}, {"phone-", PhoneGlasses(UiPage::Low).front()}})
        for (int i = 0; i < Steps; i++) all.push_back({name + QString::number(i + 1), shown(step(i), glass).picture});
    all.push_back({"rosa", shown(step(1), Computer, true).picture});
    for (const auto& [name, glass] : {std::pair<QString, Glass>{"", Computer}, {"-phone", PhoneGlasses(UiPage::Low).front()}})
    {
        all.push_back({"subtitles" + name, shown(titled(1), glass).picture});
        all.push_back({"subtitles-most" + name, shown(titled(1, true), glass).picture});
    }
    if (!dir.isEmpty()) for (const auto& [name, img] : all) check(img.save(dir + "/tierdeck-" + name + ".png"), "saved: " + name.toStdString());
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    stands();
    tells();
    reaches();
    keeps();
    says();
    pictures(qEnvironmentVariable("DUO_LOOK_PICTURES"));
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part drawn is asked for as it can be, every text fits");
    if (art().whole()) for (const QJsonValue& m : mistakes) fprintf(stderr, "  %s\n", qPrintable(m.toString()));
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
