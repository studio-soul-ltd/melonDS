/*
    Duotone: the gates' live lines, into the game (GPL-3.0, same as melonDS). Duotone's docs/GATE_BOARDS.md
    "Live lines"; the game's side is Duotone's src/code/boards/boards.cpp, the lines come from BoardsFeed.h.

    The game makes a board's lines once, as the player enters the gate, so every line that is on now is kept in its
    IRONBORD mailbox all the time, whatever gate is near (Duotone's src/mailboxes/IRONBORD.json; a game built without
    live lines has none, and then nothing here does anything). The engine library reads the feed, checks every line
    and turns it into the game's letters (duo_boards_lines), with the font of the ROM that runs.

    One per game (AppShell::liveBoards). It writes only what differs, so a map loaded anew (the module comes back
    empty), a save state or another game needs no forgetting.

    Threads: step() on the emulator thread; state() with the shell's lock held (the shell steps it under that lock).
*/
#ifndef LIVEBOARDS_H
#define LIVEBOARDS_H

#include <array>
#include <chrono>
#include <memory>

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include "DsRam.h"
#include "IRONBORD_reader.h"
#include "duo_engine.h"
#include "types.h"

class LiveBoards
{
public:
    // `romFile`: the running game's
    void step(melonDS::NDS* nds, const QString& romFile);

    // control port: state.boards {found (the mailbox), count, shown (by the game since power-on), feed (BoardsFeed::state)}
    QJsonObject state() const;

private:
    struct FreeArt { void operator()(DuoScreenArt* art) const { duo_screen_art_free(art); } };
    // The mailbox's `count` and `lines`
    struct Lines
    {
        melonDS::u32 count = 0;
        std::array<melonDS::u8, DUO_BOARDS_LINES> bytes{};
    };
    Lines onNow(melonDS::NDS* nds, melonDS::u32 box, const QString& romFile);
    bool holds(melonDS::NDS* nds, melonDS::u32 box) const;

    MailboxWatch watch;
    Lines want;
    bool known = false;   // `want` was made from the feed
    std::chrono::steady_clock::time_point madeAt;
    std::unique_ptr<DuoScreenArt, FreeArt> font;   // read once there is a feed to write
    QString fontFrom;
    melonDS::u32 shown = 0;
};

#endif
