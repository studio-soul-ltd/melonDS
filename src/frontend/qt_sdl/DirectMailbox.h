/*
    Duotone: the direct battle controls' mailbox (GPL-3.0, same as melonDS).
    docs/BATTLE_PANEL_DIRECT.md, docs/MENUS.md "App screens in the shell".

    src/code/ai/direct.cpp publishes the player's current choice in its IRONDIRC mailbox (which
    moves the game allows, whether it may switch / run / use the bag, the party, the field with
    battle positions, the battle bag with what each item would do) while the game's Fight / Bag /
    Pokemon / Run menu waits, and applies the answer we write with the game's own action setters,
    as its own screens would: the game's touch screen stays on that menu, untouched. Layout: Dirc
    (src/mailboxes/IRONDIRC.json, IRONDIRC_reader.h).

    This is the protocol (Refactor 6, branch 5a): finding the mailbox, the question / answer
    counters, the field list with battle positions, the answers waiting to be written. What the
    player's choices mean (the Battle panel's screens, the Bag / Pokemon panels: directState /
    directHandle / directSide) is the shell's battle code, which reads the question's fields
    straight from addr().

    Threads: the emulator thread, with the shell's mutex held (state() on the GUI thread, too).
*/
#ifndef DIRECTMAILBOX_H
#define DIRECTMAILBOX_H

#include <utility>
#include <vector>

#include <QJsonArray>

#include "types.h"

namespace melonDS { class NDS; }

class DirectMailbox
{
public:
    // Every frame. battle = the battle's code is loaded (else everything is forgotten: the module
    // and its counters start afresh each battle); enabled = the setting (direct.cpp's switch).
    // Finds the mailbox by its magic (a scan every 20 frames; a candidate is taken once its frame
    // counter moves) and drops it when the magic goes or the counter stands for a minute.
    void find(melonDS::NDS* nds, bool battle, bool enabled);
    // The mailbox, the marks and what we answered so far go: a new battle, or a save state loaded (its
    // questions may be ones we answered after it was made).
    void forget();
    // the game waits for "Use the next Pokemon?" or for who comes in
    bool asksReplacement(melonDS::NDS* nds) const;
    // the mailbox's address (0: none found yet)
    melonDS::u32 addr() const { return mb; }

    // the question answered so far: ask = the game's question number we're on, sent = the one
    // answered (a refusal sets it back to 0); replAsk / replSent the same for a replacement
    melonDS::u32 ask = 0, sent = 0;
    melonDS::u32 replAsk = 0, replSent = 0;
    std::vector<int> replPicks;          // members picked for this replacement so far
    bool replPending = false;            // all picked: written by write()
    // "Use the next Pokemon?": the question's number. Answered = the mailbox's nextAnswer has it, not a copy
    // here: a save state loaded from before the answer asks again
    melonDS::u32 nextAsk = 0;
    int nextPick = -1;                   // the answer waiting for write(): 0 the next Pokemon, 1 run (-1 none)

    // The field list (who stands where): read for the question; returns our Pokemon (its battle
    // record) at battle position `pos`, 0 if none
    melonDS::u32 readField(melonDS::NDS* nds, melonDS::u8 pos);
    // a target's battle position from its battle ID / record pointer (the panel's targets come
    // from the battle's records, which on the engine can be another copy than the client's own):
    // matched to the field list, else 0x80 | the ID (direct.cpp turns it into the position), else 0xFF
    int position(melonDS::u8 id, melonDS::u32 ptr) const;

    // a choice for the game: kind / slot / target (move: an Ether's move, 0xFF the game picks)
    void send(int kind, int slot, int target, int move = 0xFF) { pending = {true, kind, slot, target, move}; }
    // After the requests: the answers waiting, if the game still asks the same question
    void write(melonDS::NDS* nds, int instance);

    // control port state.panel.direct.field: [record (hex), position, battle ID] each
    QJsonArray fieldState() const;

private:
    melonDS::u32 mb = 0, mbFrames = 0;
    int mbStill = 0, mbScan = 0;
    std::vector<std::pair<melonDS::u32, melonDS::u32>> cands;   // (address, frame counter) seen by the last scan
    struct { bool on = false; int kind = 0, slot = 0, target = 0, move = 0xFF; } pending;
    melonDS::u8 fieldPos[6] = {}, fieldId[6] = {};
    melonDS::u32 fieldMon[6] = {};
    int fieldCount = 0;
};

#endif
