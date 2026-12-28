/*
    Duotone: a page before the game operated by a test (GPL-3.0, same as melonDS): the save screen
    (SaveSelectScript.h), the first start (FirstStartScript.h). The control port answers only once a game runs,
    and these are up before that. Developers only: a player build leaves it out.

    A file with a line each, done one after the other, each once what the one before changed was painted and
    the page is still():
        tap NAME              a finger down and up on what has that name
        tap NAME X Y          ... let go at X, Y (-1 -1: the touch is taken away)
        tap NAME at PART      ... on that part of its width, 0 to 100
        twice NAME            two taps on that place, one right after the other, the page painted between them
        twice NAME at PART    ... on that part of its width
        down NAME             a finger down on it, and it stays; up: it is lifted there (up -1 -1: taken away)
        drag NAME X Y         a finger down on it, moved so far in a few steps, and up
        key KEY               a key of the keyboard, as QKeySequence writes it
        type WORDS            each letter by its key, as it is written
        hold KEY              it is held: the page is painted, it comes again a few times, and up
        pad A|B|SELECT|START|RIGHT|LEFT|UP|DOWN|R|L|X|Y
        look today|new        the page in one look or the other (UiLook::Switch)
        size W H              the window's
        picture FILE W H D    the page's new look painted at another size and density, on black
    and a page's own. After each line it prints "Duotone page acts: N {state}" on stderr, and "done" at the end.
    Duotone tools/debug/page_acts.py writes the file and listens.
*/
#ifndef PAGESCRIPT_H
#define PAGESCRIPT_H

#include <optional>

#include <QEvent>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QStringList>
#include <QTimer>
#include <QWidget>

class PageScript : public QObject
{
public:
    static constexpr const char* Said = "Duotone page acts: ";
    unsigned pad = 0;        // the DS buttons it holds (a bit each)
    unsigned paints = 0;     // the page counts them here

protected:
    // look: the page's name in UiLook
    PageScript(QWidget* page, const char* look, const QStringList& lines);
    static std::optional<QStringList> Lines(const char* variable);   // of the file it names; none: it isn't set
    static QJsonArray Json(const QRectF& r) { return {r.x(), r.y(), r.width(), r.height()}; }
    void end(const QString& how);                                    // no more lines; says so

    virtual bool still() const = 0;                         // nothing fades and nothing is being worked at
    virtual void buttons() = 0;                             // the page reads the pad now
    virtual void takeLook() = 0;                            // ... and which look it has
    virtual QRectF rectOf(const QString& name) const = 0;   // where what has that name is, in either look
    virtual QJsonObject state() const = 0;
    virtual bool paintNew(QPainter& p, QSize size) = 0;     // the new look at another size; false: it isn't on
    virtual bool also(const QStringList&) { return false; } // a line of the page's own; false: it doesn't know it
    virtual QWidget* under(QPointF) const { return page; }  // what a mouse there would be told to

private:
    void step();
    void perform(const QStringList& words);
    void tap(QPointF at);
    QRectF found(const QString& name) const;   // rectOf; none: says so
    QPointF place(const QString& name, double percent) const;   // on that part of its width
    void picture(const QString& file, QSize size, qreal density);
    void mouse(QEvent::Type type, QPointF at);

    QWidget* page;
    const QString look;
    QStringList lines;
    QPointF finger;         // where `down` put it
    QJsonObject pictured;   // what the last picture wrote and what can be tapped in it
    int next = 0;
    unsigned waitedFor = 0;
    QTimer timer;
};

#endif
