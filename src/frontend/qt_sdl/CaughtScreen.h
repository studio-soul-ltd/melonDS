/*
    Duotone: the caught screen (GPL-3.0, same as melonDS; docs/MENUS.md "The caught screen").

    The lead (2026-12-03): "When you catch a Pokemon it goes to the Pokedex, but the Pokedex screen
    is outdated and looks really bad. And so does having to use the touch screen to name the
    Pokemon. Fix that so it's all ONE screen."

    What the game does after a catch (found 2026-12-03 in a test window, a wild Patrat and a Master
    Ball on the engine; all of it still inside the battle's own proc: the battle overlay stays
    loaded, the battle panel's client is gone):
      1. the battle's closing ("Gotcha! Patrat was caught!", EXP), then BtlSetup +0xA8 = 5 (caught)
         with +0xAC = the caught one's place in the foe's party (BtlSetup +0x28, a PokeParty:
         u32 capacity, u32 count, 220-byte records);
      2. a Pokemon new to the Pokedex: the old 2D Pokedex page on the top screen ("Pokedex
         registration completed.", number, category, height / weight, the entry), waits for A;
      3. "Give a nickname to the caught Patrat?" with Yes / No on the touch screen (A = Yes);
      4. Yes: the game's name entry ("Patrat's nickname?", its keyboard on the touch screen; the
         same namein proc as the starter's nickname: setup mode 1 + species);
      5. the Pokemon goes to the party or, with six, to the PC; then the field.
    The battle panel hides the battle's own layers while the battle overlay is loaded and the text
    overlay was off then (it only runs outside battle), so steps 2-4 showed as a flat teal top
    screen with the game's touch screen keyboard below: what the lead saw.

    This screen covers the whole window from step 2 to the end and drives the game underneath:
      - Starting: the card shows at once; the game runs at full speed with no sound (turbo) while A
        is pressed through the Pokedex page and the question (A = Yes) until the name screen is up;
      - Naming: the text overlay reads the game's name screen as for the starter (TextUI is on
        meanwhile: frameEnabled()), our keyboard (TextUI's name keys) is drawn in this screen's
        layout, typing becomes taps on the game's own keyboard; the cry plays; the controller's key
        starts on OK, so A, A keeps the species' name (an empty name = no nickname, the game's
        rule); "Keep name" = clear + OK, "Done" = OK;
      - Finishing: the name screen closed: the card says where the Pokemon went (the party or the
        PC, from the party count when it was caught), A is pressed through the game's last lines at
        full speed until the battle overlay unloads.
    Keys typed or A / Done pressed while Starting are kept and replayed when the name screen comes.
    Game-code battles (IRON_ENGINE_BATTLES=0) go the same way (same procs). IRON_NO_CAUGHT=1 = off
    (the game's own screens, as before).

    Data: the caught Pokemon's record (decrypted here: species, form, sex, shiny, level, nature,
    ability, rarity + affixes), battle_data.tsv (S names, T types, Y species types, K abilities,
    A affixes, X form sprites), the ROM's own Pokedex text (a/0/0/2: 464 categories, 442 entries,
    451 heights, 471 weights by Pokedex index; a/0/9/7 #0 the form chain; a/0/1/6 #826 Unova
    numbers), the sprite through PokeSprite (the summary card's renderer). NEW = its caught bit in
    the game's Pokedex (save data in RAM: party pointer GameData +0x194 = save +0x18E00; Pokedex
    save +0x21400, caught bits +8) was clear when the battle started (species <= 672; past that the
    tag shows when the game showed its registration page... not detected: no tag).

    Threads: frame() / pad() on the emulator thread, paint() / click() / typeKey() on the GUI
    thread, all with the battle panel's mutex held.
*/
#ifndef CAUGHTSCREEN_H
#define CAUGHTSCREEN_H

#include <QElapsedTimer>
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "PokeSprite.h"
#include "types.h"

namespace melonDS { class NDS; }
class TextUI;

class CaughtScreen
{
public:
    void load(const std::string& romDir);
    // Emulator thread, every frame. inBattle = the battle panel's client is up (the battle's own
    // menus), battleLoaded = the battle overlay is in RAM, onField = back on the map; playerState = the field's player state
    // (0 = not known); text = the text overlay (its name screen), after its frame().
    void frame(melonDS::NDS* nds, bool inBattle, bool battleLoaded, bool onField, melonDS::u32 playerState, TextUI& text);
    // the text overlay should run while this screen does (it reads the name screen)
    bool frameEnabled() const { return phase != Idle && phase != Done; }
    bool shown() const { return phase == Starting || phase == Naming || phase == Finishing; }
    bool naming() const { return phase == Naming; }
    // full speed, no sound: while the game's own screens are walked through underneath
    bool turbo() const { return phase == Starting || (phase == Finishing && finishFrames > 40); }
    // Emulator thread: the DS buttons while shown (active low). Naming: the caller gave them to the
    // name keyboard first; else none reach the game; our own presses of A are added.
    void pad(melonDS::u32& mask);
    // GUI thread
    void paint(QPainter& p, int winW, int winH, bool phone, bool rosa, TextUI& text, bool keepRects = true);
    bool click(int x, int y, TextUI& text);   // true = ours (every touch is, while shown)
    bool typeKey(const QString& s, int qtKey, TextUI& text);
    int takeCry() { int c = cryReq; cryReq = 0; return c; }
    QJsonObject state() const;
    melonDS::u32 version() const { return ver; }
    bool animating() const { return shown(); }

private:
    enum Phase { Idle, Starting, Naming, Finishing, Done };
    struct Mon
    {
        bool valid = false, shiny = false;
        int species = 0, form = 0, gender = 0, level = 0, nature = 0, ability = 0, rarity = 0, veteranType = -1;
        std::vector<int> prefixes, suffixes;
    };
    struct Affix { bool prefix = true; QString name; };

    bool readMon(melonDS::NDS* nds, melonDS::u32 at, Mon& m) const;
    melonDS::u32 findSetup(melonDS::NDS* nds, melonDS::u32* header) const;
    void loadRom(const melonDS::u8* rom, melonDS::u32 len);
    QString speciesName(int sp) const;
    QString affixName(int id) const;
    int dexIndex(int species, int form) const;
    void start(melonDS::NDS* nds, melonDS::u32 setup);
    void sendKeep(TextUI& text, bool keep);

    Phase phase = Idle;
    melonDS::u32 ver = 0;
    melonDS::u32 setupAddr = 0;     // the battle's BtlSetup (data), found once per battle
    melonDS::u32 setupHdr = 0;      // its heap block's header (u16 0x5544 = in use)
    int scanFrames = 0;
    bool wasLoaded = false;
    std::vector<melonDS::u8> caughtBefore;   // the Pokedex's caught bits when the battle started
    int partyBefore = -1;           // the party's count then (6 = the PC)
    Mon mon;
    bool isNew = false;
    int startFrames = 0, finishFrames = 0, pressTimer = 0, namingFrames = 0, readTries = 0;
    bool pressA = false;
    QString finalName;              // what the name screen read last
    int nameLen = 0, nameMax = 10;
    // input made before the name screen was up: replayed into it (qt key, text)
    std::deque<std::pair<int, QString>> early;
    int earlyA = 0;                 // A / START presses while Starting (2 = keep the name at once)
    melonDS::u32 lastMask = 0xFFF;
    bool keepPending = false;       // "Keep name" pressed: clear what's typed, then OK
    int cryReq = 0;
    QElapsedTimer clock;            // the screen's animation (sprite loop, slide in)

    // data (battle_data.tsv, the ROM)
    bool loaded = false;
    const melonDS::u8* rom = nullptr;
    std::map<int, QString> names, typeNames, abilityNames;
    std::map<int, std::pair<int, int>> speciesTypes;
    std::map<int, Affix> affixes;
    std::vector<melonDS::u16> chain, regional;
    std::vector<QString> categories, entries, heights, weights;
    std::vector<std::pair<int, int>> baseTypes;   // a/0/1/6: types per entry (forms' own)
    PokeSprite sprites;
    PokeSprite::Anim front, back;
    bool spriteOk = false;

    // tap areas (window pixels, as last painted)
    QRectF fieldRect, keepRect, doneRect, cardRect;
};

#endif
