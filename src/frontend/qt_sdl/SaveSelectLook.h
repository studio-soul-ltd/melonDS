/*
    Duotone: the save screen in the new look (GPL-3.0, same as melonDS). Duotone docs/UI_LOOK_BUILD.md; the
    approved pictures: the mock-ups' groupC/saves.html.

    The paint alone. SaveSelect.cpp keeps the saves, the input and the state; SaveSelectView.cpp says what to
    show. Black Kyurem behind it moves, so the page is a see-through window of its own over him, and nothing
    of him is kept. To tap: the names in SaveNames, in both looks.
*/
#ifndef SAVESELECTLOOK_H
#define SAVESELECTLOOK_H

#include <vector>

#include <QImage>
#include <QRect>
#include <QString>

#include "BeforeGameLook.h"
#include "SaveDeleteWord.h"

namespace SaveNames
{
inline constexpr const char *Play = "saves.play", *Delete = "saves.delete", *Keep = "saves.keep", *DeleteYes = "saves.delete.yes",
                            *Mute = "saves.mute", *Volume = "saves.volume", *Hide = "saves.hide";
inline QString Slot(int i) { return QString("saves.slot.%1").arg(i + 1); }
}

struct SaveView
{
    struct Mon { QString name, level; QImage icon; };              // level: empty on an egg
    struct Save
    {
        bool saved = false, file = false;                          // a game is in it; a file is there
        QString name, place, time;
        std::vector<Mon> party;
    };
    std::vector<Save> saves;
    int picked = 0;
    qreal at = 0;                                                  // how far the list is scrolled, in saves (SaveLook::List)

    // Of the picked save
    bool rosa = false;
    int badges = 0;                                                // bit n: the badge n + 1
    QString money, dex, last, settings;
    QImage portrait;                                               // cut to what is drawn; whole: the introduction's, else a battle sprite
    bool whole = false;

    bool asks = false, onDelete = false;                           // the save's name is being written here, to delete it; Enter would
    DeleteWord word;                                               // ... what is to be, and what is
    QString notice;                                                // what became of the last deleting; empty: none
    QImage logo;
};

struct SaveVolume
{
    int level = 0;                                                 // 0: muted
    bool canHide = false, hidden = false;                          // the HIDE button is there; it says SHOW
};

namespace SaveLook
{
// The list of saves: all six, but on a phone's page of fewer rows as many whole ones as there is room for, a little
// narrower, so that the sign that it scrolls (UiScroll) stands in `view` beside them
struct List
{
    static constexpr int Step = 126;   // from one save to the next
    explicit List(const UiPage& page);
    QRect view;
    int rows, wide;                    // how many show, how wide each is
};
void Paint(QPainter& p, UiPage& page, const SaveView& v, const UiPrompts& tips);
void PaintVolume(UiPage& page, const SaveVolume& v);
// What the question says of save n; onKeys: on the keys that slide up, in one line
UiLine Asks(const DeleteWord& w, int n, UiInk ink, bool onKeys);
// The page behind the keys, `how` far they are up
void Dim(UiPage& page, qreal how);
// The level a finger at `at` means, on the bar as it was last painted
int LevelAt(const QRectF& bar, QPointF at);
}

#endif
