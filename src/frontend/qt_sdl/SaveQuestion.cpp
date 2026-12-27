/*
    Duotone: the question when the player's last save would be lost (SaveQuestion.h).
*/
#include "SaveQuestion.h"

#include <QMessageBox>
#include <QPushButton>
#include <QScopedValueRollback>

#include "SaveNews.h"

namespace
{
struct Words { QString ifYou, anyway; };
Words wordsFor(SaveQuestion::Doing doing)
{
    if (doing == SaveQuestion::Doing::OpenGame) return {"If you open a game now", "Open anyway"};
    if (doing == SaveQuestion::Doing::TakeCartOut) return {"If you take the game out now", "Take it out anyway"};
    if (doing == SaveQuestion::Doing::CloseWindow) return {"If this window closes now", "Close anyway"};
    return {"If you close Duotone now", "Close anyway"};
}
}

bool SaveQuestion::MayGo(QWidget* parent, Doing doing, const std::function<SaveManager::Trouble()>& tryAgain)
{
    static bool up = false;
    if (up) return false;   // (closed again meanwhile: the system ends the session, a signal)
    const QScopedValueRollback<bool> asking(up, true);
    const Words words = wordsFor(doing);
    for (;;)
    {
        const SaveManager::Trouble t = tryAgain();
        if (t == SaveManager::Trouble::Fine) return true;
        QMessageBox box(QMessageBox::Warning, "Duotone",
                        "Your last save isn't in the file yet. " + words.ifYou + ", you may lose it.\n\n" + SaveNews::Why(t),
                        QMessageBox::NoButton, parent);
        QPushButton* again = box.addButton("Try again", QMessageBox::AcceptRole);
        QPushButton* go = box.addButton(words.anyway, QMessageBox::DestructiveRole);
        QPushButton* back = box.addButton("Keep playing", QMessageBox::RejectRole);
        box.setDefaultButton(again);
        box.setEscapeButton(back);
        box.exec();
        if (box.clickedButton() == go) return true;
        if (box.clickedButton() != again) return false;
    }
}
