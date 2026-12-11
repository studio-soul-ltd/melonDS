/*
    Duotone: the Pocket Dimension's store file beside each save (GPL-3.0, same as melonDS).

    Each save has a store file beside it (Duotone.slot2.sav -> Duotone.slot2.pocket, its backup
    Duotone.slot2.pocket.bak; docs/POCKET_DIMENSION.md "Built: the store's own file"). Everything
    about those files (their names, which one loads, the crash-safe write, the tie to the save's
    record 3) is the engine library's (engine/pocket-keep through duo_pocket_*, duo_engine.h):
    this file only holds the handle and calls it at the right moments.

    PocketKeeper: one per EmuInstance, beside its SaveManager:
      open      when the ROM's save is read (EmuInstance::loadROM) and when the save memory is
                read again from another file (a save state with melonDS's "move the save with the
                state" option: EmuInstance::setSavePath, with the emulator's save memory)
      openCopy  when a second window with no save of its own starts from the first window's
                (EmuInstance::loadROM): that save's store comes under this window's names
      retarget  when the emulator starts writing the save to another file without reading it
      importFrom  after "Import savefile" put another file's bytes in the save memory
                (EmuInstance::importSave)
      commit    when the game saves: piece 2b's game side asks through its mailbox and puts the
                returned tie in record 3 of our save block (until then only the control port's
                `pocket` command calls it: IronControl, tools/debug/pocket_store.py)
      close     when the cart is ejected

    SaveFiles: for every place in the app that renames a save (the save screen's delete; an
    import goes through PocketKeeper): the save and its store files move together, and nothing
    here spells the store's names. (The app's one save copy, a second window starting from the
    first window's save, is PocketKeeper::openCopy; another would be one more call over
    pocket-keep's rules.)

    Threads: the emulator thread only (loadROM, reset, state loads, IronControl::Frame, the
    import message all run there); the save screen calls only SaveFiles (no handle).
*/
#ifndef POCKETKEEPER_H
#define POCKETKEEPER_H

#include <string>
#include <QJsonObject>
#include <QString>

#include "types.h"

struct DuoPocket;

namespace SaveFiles
{
// A save and its store files renamed to another save's names (a delete keeps it as
// <save>.deleted-<date>). False on failure; `error` then says why.
bool Rename(const std::string& from, const std::string& to, QString* error = nullptr);
}

class PocketKeeper
{
public:
    PocketKeeper() = default;
    ~PocketKeeper();
    PocketKeeper(const PocketKeeper&) = delete;
    PocketKeeper& operator=(const PocketKeeper&) = delete;

    // The store of the save at `sav` (bytes = the save as the emulator holds it; null: read it).
    void open(const std::string& sav, const melonDS::u8* bytes, size_t len);
    // The save at `sav` starts as a copy of the save at `origin` (bytes = that save as read).
    void openCopy(const std::string& sav, const std::string& origin, const melonDS::u8* bytes, size_t len);
    void retarget(const std::string& sav);
    // A save imported from `from` (its bytes as put in the save memory): its store comes along.
    // "" = it did; else why not (the store is then opened as the imported save says: never the
    // slot's old one).
    QString importFrom(const std::string& from, const melonDS::u8* bytes, size_t len);
    // The game is saving (the trainer + secret ID of the game in memory): the store written as
    // its next generation; `tie` (24 bytes, record 3's layout) filled. "" = written, else why not.
    QString commit(melonDS::u32 trainer, struct DuoPocketTie* tie);
    void close();
    bool isOpen() const { return handle != nullptr; }

    // duo_pocket_info's JSON (empty when closed).
    QJsonObject info() const;

private:
    void logOpened(const char* how) const;
    DuoPocket* handle = nullptr;
};

#endif
