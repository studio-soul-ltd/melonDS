/*
    Duotone: the cart's ROM lent to loaders on other threads (GPL-3.0, same as melonDS):
    CartLease.h.
*/
#include "CartLease.h"

#include "NDS.h"
#include "NDSCart.h"
#include "Platform.h"
#include "duo_engine.h"

using melonDS::Platform::Log;
using melonDS::Platform::LogLevel;

DuoRomLease* CartLease::share(melonDS::NDS* nds)
{
    const melonDS::NDSCart::CartCommon* cart = nds ? nds->NDSCartSlot.GetCart() : nullptr;
    if (!cart || !cart->GetROM() || cart->GetROMLength() == 0) return nullptr;
    if (lease && rom != cart->GetROM())
    {
        // (a cart went without end(): a place in EmuInstance that drops carts isn't covered. Only a
        // log line, not a guarantee: a new cart at the old one's address isn't seen here)
        Log(LogLevel::Error, "CartLease: a new cart without the old lease ended\n");
        end();
    }
    if (!lease)
    {
        lease = duo_rom_lease_new(cart->GetROM(), cart->GetROMLength());
        rom = cart->GetROM();
    }
    return duo_rom_lease_share(lease);
}

void CartLease::end()
{
    if (!lease) return;
    duo_rom_lease_end(lease);
    lease = nullptr;
    rom = nullptr;
}
