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
    const RomArt art("/no/such.nds", "/no/such");
    DuoGlyph g;
    check(!art.whole(), "no ROM: not whole");
    check(art.report()["missing"].toObject().contains("xmenu.tile"), "no ROM: the tile is named as missing");
    check(art.part("xmenu.tile", QSize(40, 20)).size() == QSize(40, 20), "no ROM: a plate of the size asked for");
    check(!art.part("xmenu.tile").isNull(), "no ROM: a plate at no size");
    check(!art.letter(0, 'A', g), "no ROM: no letter");
}

void rom(const QString& path)
{
    const RomArt art(path, "/no/such");
    check(art.whole(), "the ROM: everything is there");
    const QImage own = art.part("pill"), wide = art.part("pill", QSize(125, 32)), red = art.part("pill", {{"face", 0xFFFF0000}});
    check(own.size() == QSize(22, 24), "a part at its own size");
    check(wide.size() == QSize(125, 32) && wide.pixel(0, 0) == own.pixel(0, 0) && wide.pixel(124, 31) == own.pixel(21, 23),
          "stretched: its corners as they were");
    check(red != own && red.pixel(11, 11) == 0xFFFF0000, "another colour for its face");
    DuoGlyph g;
    check(art.letter(0, 'A', g) && g.width > 0 && g.wide == 12 && g.high == 15, "a letter");
    check(art.letter(0, 0x20BD, g) && g.width == 6, "our own money sign");
    check(!art.letter(3, 'A', g), "no fourth font");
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
