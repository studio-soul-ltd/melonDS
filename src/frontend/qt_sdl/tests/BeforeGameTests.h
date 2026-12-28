/*
    Duotone: the pages before the game, for tests/BeforeGameLookTests.cpp (its checks) and
    tests/BeforeGamePictures.cpp (its pictures): what each shows in them, and its paint on a window or a phone.
    GPL-3.0, like melonDS.
*/
#ifndef BEFOREGAMETESTS_H
#define BEFOREGAMETESTS_H

#include <cstdio>
#include <functional>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "CharacterPickerLook.h"
#include "FirstStartLook.h"
#include "MenuPictures.h"
#include "LoadingLook.h"
#include "NewGameSetupLook.h"
#include "OpeningLook.h"
#include "PanelStyle.h"
#include "SaveSelectLook.h"
#include "TitleLook.h"
#include "TextAudit.h"
#include "TouchControls.h"
#include "UiScroll.h"

namespace BeforeGameTests
{
void check(bool ok, const std::string& what);   // BeforeGameLookTests.cpp counts them

const RomArt& art();
QImage mockup(const QString& name);
UiPrompts prompts(const std::vector<UiPrompt>& list);
QImage plain(QSize size, QColor colour);
// Duotone's logo, `wide` as the mock-ups have it, else a plain one: a page with it isn't a page without
QImage logo(int wide);
// What stands behind the page here: the mock-ups' picture, else a colour to be found again
QImage still();
const PlayerArt& players();

struct Drawn { QImage picture; UiTargets targets; qreal unit = 1; QRectF left, right; int leftEnd = 0, rightEnd = 0; };   // where what scrolls shows (window units), the signs beside it

// a window or a phone: its screen's pixels, how many a window unit is, where the page may be
struct Glass
{
    QSize pixels;
    qreal density = 1;
    QRectF room = {};
    QRectF window() const { return QRectF(QPointF(), QSizeF(pixels) / density); }
    UiRoom place(int low = UiPage::Low) const { return room.isEmpty() ? UiRoom(window()) : UiRoom::Phone(room, low); }   // as TouchControls::PageRoom
};
const Glass Full{{1920, 1080}};
// (2340 x 1080 at density 3, the lead's cutout and corners: TouchControls::ContentArea)
const Glass Phone{{2340, 1080}, 3, QRectF(54, 17.2, 702.9, 325.6)};

inline bool g_ours = false;   // the pages are drawn without a ROM
inline const RomArt& parts()
{
    if (g_ours) return RomArt::StandIn();
    return art();
}

NewGameView setup(int preset, int start);
NewGameView scrolled(int first, const QString& cursor);
Drawn paint(const NewGameView& v, const Glass& on = Full, const std::vector<UiPrompt>& tips = {{{UiButton::A}, "CHOOSE"}, {{UiButton::Right}, "RULES"}, {{UiButton::Start}, "BEGIN"}});
Drawn paint(const PickerView& v, const Glass& on = Full);
PickerView picker(bool rosa);

struct Shown { SaveView v; SaveVolume volume{100, true, false}; };
SaveView saves(int picked);
DeleteWord written(const char* typed, const char* name = "Nate");   // the question for the save `name`, so far written
Drawn paint(const Shown& s, const Glass& on = Full);

LoadingView loading(bool rosa, int step);
QImage cover(const LoadingView& v, const Glass& on = Full);
TitleView title(bool ours = true);
QImage titled(const TitleView& v, const Glass& on = Full);

inline const char* const Longest = "That's Pokémon Black 2, but not an untouched copy (a ROM hack, a patched or a damaged dump). Duotone needs a clean dump of your cartridge.";
FirstStartView first(FirstStartView::Page page, const QString& says = QString());
Drawn paint(const FirstStartView& v, const Glass& on = Full);

inline const char* const Fan = "Not affiliated with or endorsed by Nintendo, The Pokémon Company or Game Freak.";   // (flyview's cards.rs)
// The two where the approved pictures have them: whom, their feet's middle, how high and wide their picture is
OpeningShown::Figure stands(bool girl, const Glass& on);
OpeningShown choice(bool girl, bool asks, const Glass& on = Full);
OpeningShown flight(Opening::CardKind kind, const char* line, const char* small = "", bool phone = false);
Drawn paint(const OpeningShown& v, const Glass& on = Full, const QImage& behind = QImage());

void pictures(const QString& dir);   // BeforeGamePictures.cpp
}

#endif
