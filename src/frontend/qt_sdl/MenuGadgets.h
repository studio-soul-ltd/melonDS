/*
    Duotone: what the gadget screens share (GPL-3.0, same as melonDS). docs/MENUS.md "The gadgets".

    The C-Gear (MenuCGear.cpp, screen 90), the Pal Pad (MenuPalPad.cpp, 91), the Xtransceiver
    (MenuXtransceiver.cpp, 92) and the Medal Box (MenuMedals.cpp, 93) are full pages of one build
    (mock-ups build/mockups/B): a panel inset 20 units, a title line, the body, and a foot row (the
    message strip, the button hints on a desk, Close). This file has that frame, the buttons /
    cards / rows they are made of, moving the controller's focus between rects, and the co-op facts
    the C-Gear and the Pal Pad show (fed by BattlePanel every frame from the co-op session), with
    the Pal Pad's partner list: the people this save has played with, kept beside the save's other
    emulator-side records as <ROM dir>/coop_partners<slot>.txt (name, last played, sessions,
    battles together; tab-separated, one a line).
*/
#ifndef MENUGADGETS_H
#define MENUGADGETS_H

#include <QJsonArray>
#include <QStringList>
#include <string>
#include <vector>

#include "MenuScreens.h"

class CoopSession;

namespace MenuGadgets
{
// ---- the page ---------------------------------------------------------------------------------
struct Frame { QRectF panel, title, body, strip, hints, close; };
Frame MakeFrame(const MenuStyle::Canvas& c);
// the panel, the title (in `titleColour`) + a dim subtitle, the foot row; `closeOn` = Close selected
void PaintFrame(QPainter& p, const MenuStyle::Canvas& c, const MenuStyle::Theme& t, const Frame& f, const QString& title,
                const QColor& titleColour, const QString& sub, const QString& message, const QString& hints, bool closeOn);
// a sunken card (the status box, a details box)
void Card(QPainter& p, const MenuStyle::Canvas& c, const QRectF& r, const MenuStyle::Theme& t);
// a button: Black and White's tile, its label centred; `primary` = the player's solid colour
void Button(QPainter& p, const MenuStyle::Canvas& c, const QRectF& r, const MenuStyle::Theme& t, const QString& label, bool enabled,
            bool selected, bool primary = false, qreal font = 18, const QColor& fill = QColor());
// a big tile with a title and a line under it (the C-Gear's four, a list row)
void TitleTile(QPainter& p, const MenuStyle::Canvas& c, const QRectF& r, const MenuStyle::Theme& t, const QString& title,
               const QString& sub, bool enabled, bool selected, qreal inset = 20);
// a small rounded label ("OFF", "COLLECTED")
void Chip(QPainter& p, const MenuStyle::Canvas& c, const QRectF& r, const QString& text, const QColor& fill, const QColor& ink);
// "LABEL ........ value" on one line
void Row(QPainter& p, const MenuStyle::Canvas& c, const QRectF& r, const MenuStyle::Theme& t, const QString& label,
         const QString& value, bool caps = false);
// a small caption in spaced capitals ("STATUS")
void Caption(QPainter& p, const MenuStyle::Canvas& c, const QRectF& r, const MenuStyle::Theme& t, const QString& text);
// The focus's next place: the rect nearest to `from` in the direction (dx, dy) among `rects`
// (empty rects are skipped); `from` itself when there is none.
int Navigate(const std::vector<QRectF>& rects, int from, int dx, int dy);
// a game string in RAM (u16 a letter, 0xFFFF ends it)
QString GameName(const MenuReader& r, melonDS::u32 addr, int max = 8);
QJsonArray RectJson(const QRectF& r);

// ---- co-op ------------------------------------------------------------------------------------
struct Partner { QString name; qint64 last = 0; int sessions = 0, battles = 0; };
struct CoopFacts
{
    bool available = false;      // built with the co-op library
    int phase = 0;               // CoopSession::Phase (0 off, 1 connecting, 2 connected, 3 failed)
    bool host = false, lanHost = false, reconnecting = false;
    QString room, message, lanAddress, tailAddress;   // a host's Wi-Fi / Tailscale address
    int hostPort = 0;            // ...and the port it hosts on (not always 7777)
    QStringList peers;
    int nearby = -1;             // games heard on this Wi-Fi (-1 = not looking)
    std::vector<Partner> partners;   // newest first
};
// BattlePanel, every frame (emulator thread): the session's status; a partner seen = recorded
void CoopFeed(CoopSession& coop, const std::string& partnersFile);
CoopFacts Coop();
// the C-Gear's page is up: look for games nearby (BattlePanel starts / stops the finder)
bool WantsFinder();
void SetWantsFinder(bool on);
// "today", "yesterday", "3 days ago"
QString Ago(qint64 then);
}

#endif
