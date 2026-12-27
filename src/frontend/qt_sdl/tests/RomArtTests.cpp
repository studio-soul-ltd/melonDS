/*
    Duotone: the game's screen parts as the app gets them (RomArt.h; Duotone docs/UI_LOOK_BUILD.md). The
    reading itself has its tests in Duotone's engine/ondevice (screen_art); these are the QImage side:
      - no ROM: everything missing, a plate for any part, no letter;
      - DUO_ROM = a ROM: whole, a part's size, stretching, another colour, the letters.

        cmake --build <build> --target duotone-romart-tests && [DUO_ROM=<ROM>] <build>/duotone-romart-tests
        (Duotone: make emulator-look-test)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cstdio>

#include <QJsonArray>

#include "RomArt.h"

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const char* what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what);
}

void noRom()
{
    const RomArt art("/no/such.nds");
    DuoGlyph g;
    check(!art.whole(), "no ROM: not whole");
    check(art.report()["missing"].toObject().contains("xmenu.tile"), "no ROM: the tile is named as missing");
    check(art.part("xmenu.tile", QSize(40, 20)).size() == QSize(40, 20), "no ROM: a plate of the size asked for");
    check(!art.part("xmenu.tile").isNull(), "no ROM: a plate at no size");
    check(art.letter(0, 'A', g) == RomArt::Letter::None, "no ROM: no letter");
}

void rom(const QString& path)
{
    const RomArt art(path);
    check(art.whole(), "the ROM: everything is there");
    const QImage own = art.part("pill"), wide = art.part("pill", QSize(125, 32)), red = art.part("pill", {{"face", 0xFFFF0000}});
    check(own.size() == QSize(22, 24), "a part at its own size");
    check(wide.size() == QSize(125, 32) && wide.pixel(0, 0) == own.pixel(0, 0) && wide.pixel(124, 31) == own.pixel(21, 23),
          "stretched: its corners as they were");
    check(red != own && red.pixel(11, 11) == 0xFFFF0000, "another colour for its face");
    DuoGlyph g;
    check(art.letter(0, 'A', g) == RomArt::Letter::Itself && g.width > 0 && g.wide == 12 && g.high == 15, "a letter");
    for (int face = 0; face < 3; face++) check(art.letter(face, 0x20BD, g) == RomArt::Letter::Itself && g.width == (face == 0 ? 6 : face == 1 ? 4 : 5), "our own money sign");
    check(art.letter(0, 0x20AC, g) == RomArt::Letter::StandIn && g.width > 0, "a euro is the font's question mark, and says so");
    check(art.letter(3, 'A', g) == RomArt::Letter::None, "no fourth font");

    // slips in a screen's code: a plate of the size asked for, and each said once
    const QJsonArray before = art.report()["mistakes"].toArray();
    auto plate = [](const QImage& img, QSize size) { return img.size() == size && img.pixel(0, 0) == qRgb(0x41, 0x41, 0x41) && img.pixel(size.width() - 1, size.height() - 1) == img.pixel(0, 0); };
    check(plate(art.part("pil", QSize(125, 32)), {125, 32}) && plate(art.part("pil", QSize(125, 32)), {125, 32}), "a wrong name");
    check(plate(art.part("pill", QSize(125, 32), {{"fase", 0xFFFF0000}}), {125, 32}), "a wrong role");
    check(plate(art.part("xmenu.tile", QSize(130, 50)), {130, 50}), "a size it can't be made in isn't squeezed");
    for (const QSize none : {QSize(125, 0), QSize(0, 0), QSize(-1, 30)}) check(plate(art.part("pill", none), {8, 8}), "no size at all");
    const QJsonArray now = art.report()["mistakes"].toArray();
    check(now.size() == before.size() + 6 && now[before.size()].toString() == "no part is called pil", "... said, once each");
}
}

int main()
{
    noRom();
    if (qEnvironmentVariableIsSet("DUO_ROM")) rom(qEnvironmentVariable("DUO_ROM"));
    else printf("(DUO_ROM isn't set: only without a ROM)\n");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
