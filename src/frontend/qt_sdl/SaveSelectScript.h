/*
    Duotone: the save screen operated by a test (GPL-3.0, same as melonDS): PageScript.h with this screen's names
    (SaveSelectLook.h, SaveNames). IRON_SAVE_SELECT_ACTS=<file>; Duotone tools/debug/save_select_look.py uses it.
    When the save N is played the screen goes: "plays N" then. Its own lines:
        stick 1|-1            the stick that doesn't walk, held down or up until the list is at its end
        wheel N               so many steps down the list
        copy M N              save M's file is put in the place of save N's, as somebody else might
    A key of the keyboard that slides up is "keys." and what is on it (keys.N, keys.ERASE); its two answers have the
    names of the page's, saves.keep and saves.delete.yes. saves.above: the window's first rows, over it.
*/
#ifndef SAVESELECTSCRIPT_H
#define SAVESELECTSCRIPT_H

#include "PageScript.h"

class SaveSelect;

class SaveSelectScript : public PageScript
{
public:
    float push = 0;   // the stick that doesn't walk, as the test holds it
    static void Start(SaveSelect* screen);   // when the variable is set

private:
    SaveSelectScript(SaveSelect* screen, const QStringList& lines);
    bool still() const override;
    void buttons() override;
    void takeLook() override;
    QRectF rectOf(const QString& name) const override;
    QJsonObject state() const override;
    bool paintNew(QPainter& p, QSize size) override;
    QWidget* under(QPointF at) const override;
    bool also(const QStringList& words) override;
    void letGo();     // the stick, once it can scroll no further

    SaveSelect* s;
    QTimer held;
};

#endif
