/*
    Duotone: the running game as the gifts need it (GiftMailbox.h).
*/
#include "GiftMailbox.h"

#include "IRONGIFT_reader.h"
#include "IRONMENU_reader.h"
#include "MenuScreens.h"
#include "NewGameSetup.h"
#include "SaveManager.h"

using melonDS::u8;
using melonDS::u32;
namespace Mb = IronMailbox::Gift;

namespace
{
// CmdGiftTake's first argument (Duotone's src/code/menu/save_screen.h giftCommand)
constexpr u32 GiveAndSave = 1, OnlyAsk = 2;
}

bool GiftMailbox::step(melonDS::NDS* nds)
{
    const auto live = [&](u32 a) {
        return Rd32(nds, a + Mb::OffMagic) == Mb::MagicA && Rd32(nds, a + Mb::OffMagic + 4) == Mb::MagicB &&
               Rd32(nds, a + Mb::OffVersion) >= Mb::Version && Rd32(nds, a + Mb::OffSelf) == a;
    };
    // (slow: a game without gifts has no such mailbox)
    watch.step(nds, Mb::MagicA, Mb::Size, live, [](u32) { return true; }, true);
    if (!watch.box) return false;
    answer = Rd32(nds, watch.box + Mb::OffAnswer);
    answers = Rd32(nds, watch.box + Mb::OffAnswers);
    return true;
}

std::optional<GiftGame::Book> GiftMailbox::Now::book() const
{
    const u32 memory = Rd32(nds, at.watch.box + Mb::OffLedger), saved = Rd32(nds, at.watch.box + Mb::OffSaved);
    if (!InMainRam(memory) || !InMainRam(saved)) return {};
    Book book;
    for (u32 i = 0; i < DUO_GIFTS_LEDGER; i++)
    {
        book.memory[i] = Rd8(nds, memory + i);
        book.saved[i] = Rd8(nds, saved + i);
    }
    return book;
}

bool GiftMailbox::Now::inFile() const { return file && !file->Pending() && !fileTrouble(); }

bool GiftMailbox::Now::fileTrouble() const { return !file || file->trouble() != SaveManager::Trouble::Fine; }

bool GiftMailbox::Now::affixes() const { return !(facts.gameSettings & NewGameSetup::NoAffixes); }

bool GiftMailbox::Now::send(Cmd cmd, const u8* bytes, Heard heard)
{
    const bool id = cmd == Cmd::MakeId;
    // (first the question whether it goes out at all: the bytes below may be another command's until then)
    if (!menus.errand(id ? IronMailbox::Menu::CmdGiftId : IronMailbox::Menu::CmdGiftTake, id ? 0 : cmd == Cmd::AskRoom ? OnlyAsk : GiveAndSave,
                      [&at = at, heard = std::move(heard)](bool done) {
                          heard(done, at.answers != at.answersBefore ? at.answer : Mb::GiftNone);
                      }))
        return false;
    at.answersBefore = at.answers;
    const u32 to = at.watch.box + (id ? Mb::OffNewId : Mb::OffOrder), size = id ? IdBytes : DUO_GIFTS_ORDER;
    for (u32 i = 0; i < size; i++) Wr8(nds, to + i, bytes[i]);
    return true;
}
