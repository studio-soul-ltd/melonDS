/*
    Duotone: the save screen operated by a test (GPL-3.0, same as melonDS). The control port answers only
    once a game runs, and this screen is up before that. Developers only: a player build leaves it out.
    Duotone tools/debug/save_select_look.py uses it.

    IRON_SAVE_SELECT_ACTS=<file>: a line each, done one after the other, each once what the one before
    changed was painted and nothing fades any more:
        tap NAME              a finger down and up on what has that name (SaveSelectLook.h, SaveNames)
        tap NAME X Y          ... let go at X, Y (-1 -1: the touch is taken away)
        tap NAME at PART      ... on that part of its width, 0 to 100
        key KEY               a key of the keyboard, as QKeySequence writes it
        pad A|B|SELECT|START|RIGHT|LEFT|UP|DOWN|R|L|X|Y
        look today|new        the screen in one look or the other (UiLook::Switch)
        size W H              the window's
        picture FILE W H D    the screen painted at another size and density (no Kyurem: black behind)
    After each line it prints "Duotone save acts: N {state}" on stderr, "plays N" when the save N
    is played (the screen goes then), and "done" at the end.
*/
#ifndef SAVESELECTSCRIPT_H
#define SAVESELECTSCRIPT_H

#include <QJsonObject>
#include <QObject>
#include <QPointF>
#include <QStringList>
#include <QTimer>

class SaveSelect;

class SaveSelectScript : public QObject
{
public:
    static void Start(SaveSelect* screen);   // when the variable is set
    unsigned pad = 0;                        // the DS buttons it holds (a bit each)

private:
    SaveSelectScript(SaveSelect* screen, const QStringList& lines);
    void step();
    void perform(const QStringList& words);
    void picture(const QString& file, QSize size, qreal density);
    void mouse(int type, QPointF at);
    QRectF rectOf(const QString& name) const;
    QJsonObject state() const;

    SaveSelect* s;
    QStringList lines;
    QJsonObject pictured;   // what the last picture wrote and what can be tapped in it
    int next = 0;
    unsigned waitedFor = 0;
    QTimer timer;
};

#endif
