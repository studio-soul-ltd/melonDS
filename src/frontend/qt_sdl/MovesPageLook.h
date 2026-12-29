/*
    Duotone: the Moves page in the new look (GPL-3.0, same as melonDS). Duotone docs/MOVES_SCREEN.md "The page in the
    new look". What it shows of the page (MovesPage.h) and which part a finger is on; the paint: MovesLook.h.

    Threads: as MovesPage: paint on the GUI thread, the rest from both, with the shell's mutex held.
*/
#ifndef MOVESPAGELOOK_H
#define MOVESPAGELOOK_H

#include <optional>

#include "MonSprite.h"
#include "MovesLook.h"
#include "MovesPage.h"
#include "SummaryLook.h"
#include "UiLook.h"
#include "UiPage.h"
#include "UiScroll.h"

class MovesPage::NewLook
{
public:
    explicit NewLook(MovesPage& page) : page(page) {}

    bool on() const { return art != nullptr; }   // the window shows it, as last painted
    void opened();                               // the page comes up, for another Pokemon
    void cartGoes() { sprite.clear(); }
    bool paint(QPainter& p, const AppView& v);   // false: today's page is to be painted
    int idAt(QPoint at) const;                   // the page's tap id under a finger (-1: none)
    void addTo(QJsonObject& o) const;

private:
    MovesLook::Move moveOf(int move) const;
    MovesLook::View view(bool phone, const MovesLook::List& at);
    QString said() const;
    void keepHits();

    MovesPage& page;
    UiLook::Sideways sideways{UiLook::Screen::Moves};
    const RomArt* art = nullptr;
    UiTargets targets;
    UiScroll more;
    MonSprite sprite;
    std::optional<SummaryView> summary;          // its plate and the picture's credit
};

#endif
