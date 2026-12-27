/*
    Duotone: the question when the player's last save isn't in its file and would be lost (GPL-3.0, same as
    melonDS; SaveNews.h has the words for the reason). GUI thread.
*/
#ifndef SAVEQUESTION_H
#define SAVEQUESTION_H

#include <functional>

#include "SaveManager.h"

class QWidget;

namespace SaveQuestion
{
// What the player is about to do
enum class Doing { CloseDuotone, CloseWindow, OpenGame, TakeCartOut };

// Asks until the file is written or the player decides. `tryAgain` writes it and says how that went.
// True: go on with it. One question at a time: false while another is up
bool MayGo(QWidget* parent, Doing doing, const std::function<SaveManager::Trouble()>& tryAgain);
}

#endif
