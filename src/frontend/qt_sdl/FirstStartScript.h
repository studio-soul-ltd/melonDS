/*
    Duotone: the first start operated by a test (GPL-3.0, same as melonDS): PageScript.h with this page's names
    (FirstStartLook.h, FirstStartNames). IRON_FIRST_START_ACTS=<file>; Duotone tools/debug/first_start_look.py
    uses it. A line of its own:
        pick FILE       what "Choose your Black 2 file" gets from now on, instead of the system's dialog: read where
                        it is, never copied (none: as if the dialog was closed)
        shows works|asks|failed N WORDS   the pictures from now on: the page while it works (at N of 100), asks or
                        failed, with those words. For what is gone in a moment, or needs a full disk. Alone: as it is
*/
#ifndef FIRSTSTARTSCRIPT_H
#define FIRSTSTARTSCRIPT_H

#include "PageScript.h"

class FirstStart;

class FirstStartScript : public PageScript
{
public:
    static void Start(FirstStart* page);   // when the variable is set
    QString pick();                        // the file for the button that asks for one; counts how often it did

private:
    FirstStartScript(FirstStart* page, const QStringList& lines);
    bool still() const override;
    void buttons() override;
    void takeLook() override;
    QRectF rectOf(const QString& name) const override;
    QJsonObject state() const override;
    bool paintNew(QPainter& p, QSize size) override;
    bool also(const QStringList& words) override;

    FirstStart* f;
    QString file;
    QStringList shows;
    int asked = 0;
};

#endif
