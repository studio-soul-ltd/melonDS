/*
    Duotone: Pick four's team preview screen (GPL-3.0, same as melonDS).

    Gym Leaders, the Elite Four and the Champion bring their whole team on the battle engine;
    both sides see each other's six and pick four, the first picked lead (docs/BATTLE_ENGINE.md
    "Engine 14: Pick four", "The team preview screen"). The engine's host waits at the battle's
    first wait, before command 1 (the game shows a black screen meanwhile), until the player's
    picks are in: IronEngine::TeamPreview gives what to show, IronEngine::SendTeamPreview takes
    the picks. Drawn by the battle panel over the whole window in the Duotone look.

    Threads: every call is made with the battle panel's mutex held. update() and pad() run on the
    emulator thread, paint() / press() / lift() / typeKey() on the GUI thread.
*/
#ifndef TEAMPREVIEW_H
#define TEAMPREVIEW_H

#include <QImage>
#include <QJsonObject>
#include <QPainter>
#include <QRectF>
#include <QString>
#include <array>
#include <map>
#include <string>
#include <vector>

#include "IronEngine.h"
#include "types.h"

namespace melonDS { class NDS; }

class TeamPreview
{
public:
    // Once: battle_data.tsv (S names, Y types, I items, N trainers) and the icon folders in romDir.
    void load(const std::string& romDir);
    // Emulator thread, every frame: reads the engine's preview. true = what shows changed.
    bool update(melonDS::NDS* nds);
    bool shown() const { return info.status == 1; }
    // Emulator thread: the DS buttons (active low, bit 0 A ... 11 Y) while it's shown.
    // D-pad walks the cards, A picks / unpicks (theirs: their types), B takes the last pick out,
    // Y = Auto, START = Confirm, L / R = their row / ours.
    void pad(melonDS::u32 mask);
    // keepRects false: a picture of another size (a screenshot, the recorder): the tap areas stay
    // the window's
    void paint(QPainter& p, int winW, int winH, bool keepRects = true);
    // A touch / click (window coordinates): decided when lifted on the same thing it went down on.
    void press(int x, int y);
    void lift(int x, int y);
    // The PC keyboard: 1-6 pick / unpick, Enter = Confirm, Backspace = undo. true = taken.
    bool typeKey(const QString& text, int qtKey);
    // control port: state.team_preview, and team_preview_pick (hands the picks straight in)
    QJsonObject state() const;
    QString testPick(const std::vector<int>& picks);
    melonDS::u32 version() const { return ver; }

private:
    // what the controller is on: row 0 theirs, 1 ours, 2 the buttons (col 0 Auto, 1 Confirm)
    struct Cursor { int row = 1, col = 0; };
    enum { HitNone = -1, HitTheirs = 0, HitOurs = 10, HitSlot = 20, HitAuto = 30, HitConfirm = 31 };

    void reset();
    int leads() const { return info.style == 0 ? 1 : 2; }
    int need() const { return int(std::min<unsigned>(info.pick, info.ourCount)); }
    void toggle(int i);       // pick / unpick our place i
    void undo();
    void autoFill();
    void confirm();
    void move(int dx, int dy);
    void activate();
    int hit(int x, int y) const;
    void act(int target);
    QString title() const;
    QString subtitle() const;
    QString ourName(int i) const;
    QString speciesName(unsigned sp) const;
    const QImage& icon(unsigned species);
    const QImage& itemIcon(unsigned item);
    const QImage& typeIcon(int type);
    void paintTheirCard(QPainter& p, int i, const QRectF& r);
    void paintOurCard(QPainter& p, int i, const QRectF& r);
    void paintSlot(QPainter& p, int k, const QRectF& r);
    void paintTypesPopup(QPainter& p);
    void paintScreen(QPainter& p, int winW, int winH);

    // ---- data (battle_data.tsv) ----
    bool loaded = false;
    std::string iconDir, itemIconDir, typeIconDir;
    std::map<int, std::string> species, items, typeNames;
    std::map<int, std::pair<int, int>> speciesTypes;
    std::map<int, std::pair<std::string, std::string>> trainers;   // id -> class, name
    std::map<unsigned, QImage> icons, itemIcons;
    std::map<int, QImage> typeIcons;

    // ---- the battle's preview and the player's picks ----
    melonDS::NDS* nds = nullptr;
    IronEngine::Preview info;
    std::vector<int> picks;   // our party places in pick order
    bool sent = false;        // Confirm pressed: the picks are on their way to the host
    int popup = -1;           // their card whose types are shown (-1 none)
    Cursor cur;
    bool padShown = false;    // the highlight shows after the first D-pad / A press
    melonDS::u32 prevPressed = 0;
    int repeatDir = 0, repeatFrames = 0;
    int pressTarget = HitNone;
    melonDS::u32 ver = 1;

    // ---- the layout, in window pixels (set by paint) ----
    qreal scale = 1;
    QRectF theirRects[6], ourRects[6], slotRects[4], autoRect, confirmRect, cardRect;
    bool upright = false;
};

#endif
