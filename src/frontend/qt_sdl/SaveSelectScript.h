/*
    Duotone: the save screen operated by a test (GPL-3.0, same as melonDS): PageScript.h with this screen's names
    (SaveSelectLook.h, SaveNames). IRON_SAVE_SELECT_ACTS=<file>; Duotone tools/debug/save_select_look.py uses it.
    When the save N is played the screen goes: "plays N" then.
*/
#ifndef SAVESELECTSCRIPT_H
#define SAVESELECTSCRIPT_H

#include "PageScript.h"

class SaveSelect;

class SaveSelectScript : public PageScript
{
public:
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

    SaveSelect* s;
};

#endif
