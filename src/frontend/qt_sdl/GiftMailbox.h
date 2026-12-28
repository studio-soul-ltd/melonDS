/*
    Duotone: the running game as the gifts need it (Gifts.h): its IRONGIFT mailbox (GPL-3.0, same as melonDS). The game's
    side is Duotone's src/code/save/ (gift_order.cpp, gifts.h); its two commands are answers to the X menu's question, so
    they go through MenuScreens::errand.

    One per game (AppShell::giftMailbox). Emulator thread, with the shell's lock held.
*/
#ifndef GIFTMAILBOX_H
#define GIFTMAILBOX_H

#include "DsRam.h"
#include "GameFacts.h"
#include "Gifts.h"

class MenuScreens;
class SaveManager;

class GiftMailbox
{
public:
    // Whether a game that knows gifts runs. Each frame, before MenuScreens::update: that is where a command's end is heard
    bool step(melonDS::NDS* nds);
    void forget() { watch = {}; }   // another game, a reset, a save state: the copy it knows may be left over

    // The game for one Gifts::step(), after a step() that said yes
    class Now : public GiftGame
    {
    public:
        Now(GiftMailbox& at, melonDS::NDS* nds, MenuScreens& menus, SaveManager* file, const GameFacts& facts)
            : at(at), nds(nds), menus(menus), file(file), facts(facts) {}
        std::optional<Book> book() const override;
        bool inFile() const override;
        bool fileTrouble() const override;
        bool affixes() const override;
        bool busy() const override { return facts.fieldEvent; }
        bool send(Cmd cmd, const melonDS::u8* bytes, Heard heard) override;

    private:
        GiftMailbox& at;
        melonDS::NDS* nds;
        MenuScreens& menus;
        SaveManager* file;
        const GameFacts& facts;
    };

private:
    MailboxWatch watch;
    melonDS::u32 answer = 0, answers = 0;   // the mailbox's, as of step(): a command's end is heard later in the same frame
    melonDS::u32 answersBefore = 0;         // when the last command went out
};

#endif
