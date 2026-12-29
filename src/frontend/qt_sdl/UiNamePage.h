/*
    Duotone: a page to type a name on, with all the keys (GPL-3.0, same as melonDS), after the game's naming screen:
    who or what is named, the question, a line under each letter, and today's keys (eleven across, the digits on
    top). Duotone docs/UI_LOOK_BUILD.md; the approved pictures: the mock-ups' groupC/keyboard-*.

    For a computer: its mouse, its own keys and a controller, which moves from key to key. On a phone UiKeySheet
    slides up under the same band: `keys` false. The screen says what it wants typed once, as a UiKeySheet::Field, for
    both.

        UiNamePage page;
        page.begin(field, host.padInUse());                             // it opens
        page.paint(ui, window, {"BOX 1: what's its new name?", box, typed}, field, tips);   // ui: the UiPage, with page.targets
        page.press(at); page.drag(at); page.release(at, lost, field);    // each true: it changed, paint again
        page.key(qtKey, text, field);                                   // true: the key was for it
        page.buttons(b, field);                                         // once a frame; true: it changed

    It keeps which keys are shown, what the finger is on and which key the controller is on; the text stays the
    screen's. paint() calls none of the field's functions but `may`: the text it shows is the View's, so it may be
    painted under a lock they take.
*/
#ifndef UINAMEPAGE_H
#define UINAMEPAGE_H

#include <vector>

#include <QImage>
#include <QJsonObject>
#include <QPoint>
#include <QRect>
#include <QString>

#include "UiKeyCursor.h"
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

    void begin(const Field& field, bool pad = false);  // something new to type: the first letters again; pad: a controller is in use, its key shows at once
    // window: all of it, in the painter's units; the ground goes to its edges, a phone's cutout too
    void paint(UiPage& page, const QRectF& window, const View& v, const Field& field, const UiPrompts& tips);

    bool press(QPoint at);
    bool drag(QPoint at);
    bool release(QPoint at, bool lost, const Field& field);
    bool key(int qtKey, const QString& text, const Field& field);   // a computer's own
    // A controller's: the D-pad goes from key to key (the first press only shows which), A types it, B deletes (held:
    // both go on), L Shift, R the signs and back, Y a space, Start OK. The last sign that fits goes on to OK, as in the
    // game. B with nothing typed does nothing here: the screen may close then
    bool buttons(const AppButtons& b, const Field& field);

    bool onSigns() const { return signs; }             // R goes back to the letters then

    UiTargets targets;                                 // the keys', by "name." and what is on them
    QJsonObject state() const;                         // for tests: keys (key, r, can), capitals, signs, pressed, picked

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
    static std::vector<QRect> places(const std::vector<Key>& all);
    void use(const Key& k, const Field& field);
    const Key* picked(const std::vector<Key>& all) const;   // the controller's; null: it isn't in use here
    void toOkWhenFull(const Field& field);             // a controller's key
    void type(QChar sign, const Field& field);
    void erase(const Field& field);

    bool capitals = true, signs = false;
    UiKeyCursor cursor;                                // a controller's key: it is lit
    std::vector<Key> shown;                            // as last painted
};

#endif
