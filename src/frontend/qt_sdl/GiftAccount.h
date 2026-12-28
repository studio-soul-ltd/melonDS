/*
    Duotone: the player's account as the gifts need it (Gifts.h). GPL-3.0, like melonDS.
*/
#ifndef GIFTACCOUNT_H
#define GIFTACCOUNT_H

#include "Gifts.h"

class Account;

// The three requests, for `account`: they are made on the GUI thread, a moment after they are asked for, and never once it
// is gone. It must outlive `connected`'s callers (the shell owns both)
Gifts::Service GiftsFrom(Account* account);

#endif
