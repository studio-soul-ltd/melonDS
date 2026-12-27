/*
    Duotone: the window closes and the save file isn't written (SaveCloseBox.h).
*/
#include "SaveCloseBox.h"

#include <QMessageBox>
#include <QPushButton>

#include "SaveNews.h"

bool SaveCloseBox::MayClose(QWidget* parent, const std::function<SaveManager::Trouble()>& tryAgain)
{
    for (;;)
    {
        const SaveManager::Trouble t = tryAgain();
        if (t == SaveManager::Trouble::Fine) return true;
        QMessageBox box(QMessageBox::Warning, "Duotone",
                        "Your last save isn't in the file yet. If you close Duotone now, you may lose it.\n\n" + SaveNews::Why(t),
                        QMessageBox::NoButton, parent);
        QPushButton* again = box.addButton("Try again", QMessageBox::AcceptRole);
        QPushButton* close = box.addButton("Close anyway", QMessageBox::DestructiveRole);
        QPushButton* back = box.addButton("Keep playing", QMessageBox::RejectRole);
        box.setDefaultButton(again);
        box.setEscapeButton(back);
        box.exec();
        if (box.clickedButton() == close) return true;
        if (box.clickedButton() != again) return false;
    }
}
