/*
    Duotone: the cart's ROM lent to loaders on other threads (GPL-3.0, same as melonDS). Duotone
    docs/POCKET_DIMENSION.md "Built: the island screen (piece 4b-1)".

    The island (IslandView.h) is built from the ROM the emulator holds, on the engine library's own
    loading thread, while the emulator runs on. The cart can go meanwhile (a new ROM, Eject, the
    console remade, quitting): its bytes would be freed under the loader. So the loader never holds
    the bytes, only a share of a lease (duo_rom_lease_*, engine/capi/include/duo_engine.h). The
    EmuInstance keeps one CartLease and ends it wherever a cart object may die (EmuInstance.cpp:
    updateConsole, where even a kept cart is taken out and an early return destroys it; loadROM;
    ejectCart; the destructor). Ending waits for a loader still reading (only the engine's thread:
    never the GUI thread, which may itself be waiting on the emulator thread), then every later
    read fails ("the cart has gone"). Nothing is copied
    (the island alone reads ~80 MB of the ~300 MB ROM).

    Emulator thread only (where the cart lives).
*/
#ifndef CARTLEASE_H
#define CARTLEASE_H

#include "types.h"

namespace melonDS { class NDS; }
struct DuoRomLease;

class CartLease
{
public:
    CartLease() = default;
    ~CartLease() { end(); }
    CartLease(const CartLease&) = delete;
    CartLease& operator=(const CartLease&) = delete;

    // A share of the lease on `nds`'s cart, for a loader's owner (drop it with
    // duo_rom_lease_drop); null without a cart
    DuoRomLease* share(melonDS::NDS* nds);
    // Before the cart goes: waits for any loader reading it; the next share() starts a new lease
    void end();

private:
    DuoRomLease* lease = nullptr;
    const melonDS::u8* rom = nullptr;   // the bytes it lends (to tell a new cart from this one)
};

#endif
