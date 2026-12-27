/*
    Duotone: the pages before the game with the approved pictures' own content, drawn and saved to be laid beside
    them (DUO_LOOK_PICTURES; tests/BeforeGameLookTests.cpp). GPL-3.0, like melonDS.
*/
#include "BeforeGameTests.h"

void BeforeGameTests::pictures(const QString& dir)
{
    using namespace UiButton;
    const UiPrompt begin{{Start}, "BEGIN"}, back{{B}, "BACK"}, flip{{A}, "ON OR OFF"};
    auto save = [&](const Drawn& d, const char* name) { check(d.picture.save(dir + "/" + name + ".png"), std::string(name) + " is saved"); };
    save(paint(setup(0, 0)), "setup-duotone");
    save(paint(setup(1, 1)), "setup-black2");
    NewGameView custom = setup(2, 0);
    custom.cursor = "newgame.level_cap";
    save(paint(custom, Full, {flip, back, begin}), "setup-custom");
    save(paint(custom, Phone, {}), "setup-custom-phone");
    save(paint(setup(0, 2), Full, {{{Left, Right}, "PICK"}, {{Up, Down}, "ROW"}, begin}), "setup-veteran");
    save(paint(setup(0, 2), Phone, {}), "setup-veteran-phone");
    NewGameView down = setup(0, 2);
    const Drawn ends = paint(down, Phone);
    down.columnAt = ends.leftEnd;
    down.rulesAt = ends.rightEnd;
    down.cursor = "newgame.tepig";
    save(paint(down, Phone), "setup-veteran-down-phone");
    save(paint(setup(0, 0), Phone), "setup-duotone-phone");
    const std::vector<UiPrompt> more = {flip, {{Up, Down}, "SCROLL"}, back, begin};
    save(paint(scrolled(0, "newgame.level_cap"), Full, more), "setup-more");
    save(paint(scrolled(3, "newgame.pocket"), Full, more), "setup-more-down");
    NewGameView on = setup(0, 2);
    for (const char* name : {"newgame.duotone", "newgame.veteran", "newgame.tepig", "newgame.start"})
    {
        on.cursor = name;
        save(paint(on), qPrintable("new-cursor-" + QString(name).mid(8)));
    }
    on.starting = true;
    save(paint(on), "new-starting");
    save(paint(picker(false)), "picker-nate");
    save(paint(picker(true)), "picker-rosa");
    save(paint(picker(false), Phone), "picker-nate-phone");
    save({cover(loading(false, 0)), {}}, "loading");
    save({titled(title()), {}}, "title");
    save({titled(title(), Phone), {}}, "new-title-phone");
    save({cover(loading(true, 0)), {}}, "new-loading-rosa");
    save({cover(loading(false, 0), Phone), {}}, "new-loading-phone");
    // (the mock-ups' own scene behind it; its light and its ring are the app's, not here)
    const QImage scene = mockup("a2/op-scene.png"), air = mockup("a2/op-flight1.png");
    save(paint(choice(false, false), Full, scene), "opening-nate");
    save(paint(choice(true, false), Full, scene), "opening-rosa");
    save(paint(choice(false, true), Full, scene), "opening-ask-nate");
    save(paint(choice(true, true), Full, scene), "opening-ask-rosa");
    save(paint(choice(true, true, Phone), Phone, scene), "new-opening-ask-rosa-phone");
    save(paint(flight(Opening::CardKind::Presents, "Studio Soul presents"), Full, air), "opening-card-presents");
    save(paint(flight(Opening::CardKind::BasedOn, "Based on the work of Game Freak", Fan), Full, air), "opening-card-based");
    save(paint(flight(Opening::CardKind::Logo, "Duotone"), Full, air), "opening-card-logo");
    save(paint(flight(Opening::CardKind::Presents, "Studio Soul presents", "", true), Phone, air), "opening-card-phone");
    const Glass phone275{{2340, 1080}, 2.75, QRectF(54, 17.2, 742.9, 358.3)};
    save(paint(Shown{saves(1)}), "saves-nate");
    save(paint(Shown{saves(0)}), "saves-rosa");
    save(paint(Shown{saves(3)}), "saves-empty");
    save(paint(Shown{saves(1)}, phone275), "saves-nate-phone");
    Shown low{saves(3)};
    low.v.at = 2;
    save(paint(low, phone275), "saves-empty-phone");
    save(paint(Shown{saves(0)}, Phone), "saves-rosa-phone");
    Shown asks{saves(1)};
    asks.v.asks = true;
    asks.v.word = written("");
    save(paint(asks), "saves-delete");
    asks.v.word = written("Natr");
    save(paint(asks), "saves-delete-wrong");
    asks.v.word = written("Nate");
    asks.v.onDelete = true;
    save(paint(asks), "saves-delete-ready");
    asks.v.onDelete = false;
    save(paint(asks), "new-saves-delete-ready-keep");
    Shown file{saves(3)};
    file.v.saves[3].file = true;
    save(paint(file), "new-saves-file");
    file.v.asks = true;
    file.v.word = written("DEL", "");
    save(paint(file), "new-saves-file-asks");
    Shown said{saves(4)};
    said.v.notice = "Save 5 deleted (kept as Duotone.slot5.sav.deleted-20261227-095500).";
    save(paint(said), "new-saves-notice");
    save(paint(Shown{saves(1), {35, true, true}}), "new-saves-hidden");
    save(paint(Shown{saves(2), {0, true, false}}), "new-saves-muted");
    if (!PanelStyle::GameFontFamily().isEmpty())
    {
        g_ours = true;
        save(paint(Shown{saves(1)}), "new-saves-without-rom");
        g_ours = false;
        using Page = FirstStartView::Page;
        const FirstStartView asks_ = first(Page::Asks), wrong = first(Page::Asks, "That's Pokémon White 2: Duotone needs Pokémon Black 2 (US / Europe)."),
                             works = first(Page::Works, "Checking your Pokémon Black 2"), failed = first(Page::Failed, "There isn't enough free space: Duotone needs about 2 GB free to set itself up.");
        save(paint(asks_), "first-pick");
        save(paint(wrong), "first-pick-wrong");
        save(paint(works), "first-working");
        save(paint(failed), "first-error");
        for (const auto& [v, name] : {std::pair{asks_, "new-first-pick-phone"}, {wrong, "new-first-pick-wrong-phone"}, {works, "new-first-working-phone"}, {failed, "new-first-error-phone"}})
        {
            FirstStartView there = v;
            if (!there.folder.isEmpty()) there.folder = "/storage/emulated/0/Android/data/com.duotone/files";
            Drawn d{QImage(Phone.pixels, QImage::Format_ARGB32_Premultiplied), {}};
            d.picture.setDevicePixelRatio(Phone.density);
            QPainter p(&d.picture);
            FirstStartLook::Paint(p, Phone.window(), there, prompts({}), d.targets, true);   // (nothing to press there)
            p.end();
            save(d, name);
        }
        FirstStartView again = asks_, far = wrong, starting = first(Page::Works), bare = asks_, told = failed;
        again.onRetry = true;
        far.error = QString::fromUtf8(Longest);
        far.folder = "/Volumes/Games/Library/Application Support/A folder with a long name/Duotone";
        starting.progress = 0;
        bare.logo = QImage();
        told.error = "Duotone couldn't write into its own folder:\n" + far.folder + " (the disk is read-only, or another program keeps the file open)";
        save(paint(again), "new-first-look-again");
        save(paint(far), "new-first-long");
        save(paint(starting), "new-first-starting");
        save(paint(bare), "new-first-without-logo");
        save(paint(told), "new-first-error-long");
    }
}
