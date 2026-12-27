/*
    Duotone: a page to type a name on, with all the keys (GPL-3.0, same as melonDS), after the game's naming screen:
    who or what is named, the question, a line under each letter, and today's keys (eleven across, the digits on
    top). Duotone docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupC/keyboard-*.

    For a computer's mouse and its own keys. On a phone, and with a controller, UiKeySheet slides up under the same
    band: `keys` false. The screen says what it wants typed once, as a UiKeySheet::Field, for both.

        UiNamePage page;
        page.begin(field);                                              // it opens
        page.paint(ui, {"BOX 1: what's its new name?", box, typed}, field, tips);   // ui: the UiPage, with page.targets
        page.press(at); page.drag(at); page.release(at, lost, field);    // each true: it changed, paint again
        page.key(qtKey, text, field);                                   // true: the key was for it

    It keeps which keys are shown and what the finger is on; the text stays the screen's. paint() calls none of the
    field's functions but `may`: the text it shows is the View's, so it may be painted under a lock they take.
*/
#ifndef UINAMEPAGE_H
#define UINAMEPAGE_H

#include <vector>

#include <QImage>
#include <QJsonObject>
#include <QPoint>
#include <QRect>
#include <QString>

#include "UiKeySheet.h"
#include "UiPage.h"
#include "UiPrompts.h"

class UiNamePage
{
public:
    using Field = UiKeySheet::Field;

    struct View
    {
        QString question;
        QImage who;                                    // on the green banner, a pixel of it 4 grid pixels. Null: nobody
        QString text;                                  // what is typed now, a line for each of the field's `most`
        bool keys = true;                              // false: the band alone, the sheet has the keys
        QPoint foot = Foot;                            // where the picture's foot stands, its middle (grid pixels)
        static constexpr QPoint Foot{144, 168};
    };

    void begin(const Field& field);                    // something new to type: the first letters again
    // window: all of it, in the painter's units; the ground goes to its edges, a phone's cutout too
    void paint(UiPage& page, const QRectF& window, const View& v, const Field& field, const UiPrompts& tips);

    bool press(QPoint at);
    bool drag(QPoint at);
    bool release(QPoint at, bool lost, const Field& field);
    bool key(int qtKey, const QString& text, const Field& field);   // a computer's own

    UiTargets targets;                                 // the keys', by "name." and what is on them
    QJsonObject state() const;                         // for tests: keys (key, r, can), capitals, page, pressed

private:
    struct Key
    {
        enum What { Sign, Space, Shift, Page, Erase, Ok } what = Sign;
        QString label;                                 // what is on it; a Sign: what it types
        QRect at;                                      // grid pixels
        bool can = true;
        QString name() const { return "name." + label; }
    };
    std::vector<Key> keys(const Field& field, const QString& text) const;
    void type(QChar sign, const Field& field);
    void erase(const Field& field);

    bool capitals = true, signs = false;
    std::vector<Key> shown;                            // as last painted
};

#endif
