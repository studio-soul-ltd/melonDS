/*
    Duotone: the window closes and the save file isn't written (GPL-3.0, same as melonDS; SaveNews.h has the
    words for the reason). GUI thread.
*/
#ifndef SAVECLOSEBOX_H
#define SAVECLOSEBOX_H

#include <functional>

#include "SaveManager.h"

class QWidget;

namespace SaveCloseBox
{
// Asks until the file is written or the player decides. `tryAgain` writes it and says how that went.
// True: the window may close
bool MayClose(QWidget* parent, const std::function<SaveManager::Trouble()>& tryAgain);
}

#endif
