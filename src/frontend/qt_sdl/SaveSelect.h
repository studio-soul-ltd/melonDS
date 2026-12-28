#ifndef SAVESELECT_H
#define SAVESELECT_H
// Duotone: the save screen, shown before the game boots. Six save slots, each its own game:
// slot 1 = <ROM>.sav (the save from before there were slots), slot n = <ROM>.slot<n>.sav; a second
// player's window (co-op on one PC) has its own six (<ROM>.sav.2, <ROM>.slot<n>.sav.2). The save
// states follow the slot (EmuInstance::ironSlotTag).
//
// The list on the left shows each slot (name, place, play time, party); the right side shows the
// picked one in full: player, place, play time, money, Pokedex, badges, party (icon, name, level),
// when it was last saved, and Play / Delete (a deleted save is renamed to
// <file>.deleted-<date>-<time>, not removed). Mouse / touch (tap a slot, tap it again to play),
// keyboard (Up / Down, Enter, Delete, Esc) or the controller's DS buttons (D-pad, A / Start, X =
// delete, B = back). In the new look a save is deleted by writing its name (SaveSelectDelete.cpp).
//
// What is read from a save file (Black 2 / White 2, the first of its two copies; checked against
// the saves of 2026-11-22):
//   0x18E00 party: u32 capacity 6, u32 count, 220-byte Pokemon (as in RAM)
//   0x19400 player: +4 name (8 u16, 0xFFFF ends), +0x1F game version (0x14-0x17), +0x21 gender,
//           +0x24 play time (u16 hours, u8 minutes, u8 seconds)
//   0x19580 where the player is: u16 zone (its name from the Z lines of battle_data.tsv), then
//           fx32 x, height, z (0x19504 is another zone, not where the game continues: a save on
//           Route 20 had Route 19 there)
//   0x21100 u32 money, +4 u8 badges (bit n = badge n + 1)
//   0x21400 Pokedex: +8 caught bits (0x54 bytes, bit n = species n + 1), then 4 seen regions
//   0x1FF00 event work (u16 Works[431], then the flag bytes): Works[0x66] = story variable 0x4066,
//           the mirror of the new-game settings (NewGameSetup.h: "off" bits, 0x8000 = chosen; 0 =
//           all on); the settings themselves are record 2 of our save block (0x4C000 / 0x4DA00,
//           NewGameSetup::SaveRecordSettings), read first
// The save date is the file's modification time (melonDS writes the file when the game saves).

#include <map>
#include <string>
#include <vector>
#include <QDateTime>
#include <QImage>
#include <QRectF>
#include <QString>
#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

#include "MenuScroll.h"
#include "SaveDeleteWord.h"
#include "SlidingKeys.h"
#include "UiPage.h"
#include "UiScroll.h"

class EmuInstance;
class SaveSelectScript;
class UiPrompts;
struct SaveView;

struct SaveInfo
{
    int slot = 0;
    std::string path;
    bool exists = false;   // there is a file
    bool valid = false;    // with a game in it
    QString name;
    int gender = 0;        // 0 boy, 1 girl
    int hours = 0, minutes = 0;
    int badges = 0;
    unsigned money = 0;
    int zone = -1;
    int caught = 0, seen = 0;
    int settings = 0;      // the new-game settings (NewGameSetup bits; 0 = all on, a save from before the page)
    struct Mon { int species = 0, level = 0; QString name; bool egg = false; };
    std::vector<Mon> party;
    QDateTime saved;
};

class SaveSelect : public QWidget
{
    Q_OBJECT

public:
    static const int Slots = 6;
    static bool Wanted(const QString& romPath);   // the Duotone ROM
    static int EnvSlot();                          // IRON_SAVE_SLOT=n (tests): boot slot n, 0 = ask
    static std::string SavePath(EmuInstance* inst, const QString& romPath, int slot);
    static SaveInfo Read(const std::string& path, int slot);

    SaveSelect(EmuInstance* inst, const QString& romPath, QWidget* parent);
    ~SaveSelect() override;

signals:
    void chosen(int slot);

protected:
    void paintEvent(QPaintEvent*) override;
    void keyPressEvent(QKeyEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    void reload();
    void fitParent();
    void step(int d);
    void play();
    void finishPlay();   // (after the pick's flourish) the slot is played
    // the question before a save goes (SaveSelectDelete.cpp)
    void askDelete();
    void keepSave();
    void doDelete();
    bool writesName() const { return art && confirming && !uiHidden; }   // the new look's: the name is being written
    bool writesOnKeys() const;   // ... on the keys that slide up; else with a computer's own
    void openKeys();
    void wrote();
    bool deleteButtons(const AppButtons& b);
    bool deleteKey(const QKeyEvent& e);
    void gamepad();
    void loadData();
    void paintScreen(QPainter& p);   // SaveSelectPaint.cpp, as portrait and placeVolume: the cards over the backdrop
    const QImage& portrait(int gender, QSize size);
    QString place(int zone) const;
    // the new look, and the taps of both by name (SaveSelectView.cpp; the drawing: SaveSelectLook.h)
    void chooseLook();
    SaveView view();
    UiPrompts prompts() const;
    void paintLook(QPainter& p, QSizeF size, qreal cards, bool keep);   // cards: how much of all but the volume shows
    QString nameAt(QPointF at) const;
    void act(const QString& name, int was);

    EmuInstance* inst;
    QString romPath;
    std::string romDir, assets;
    std::vector<SaveInfo> saves;
    int sel = 0;
    bool confirming = false;    // "Delete this save?"
    bool confirmDelete = false; // ...with Delete (not Keep) highlighted
    // A tap counts only when the finger went down so long after the question came up, or was answered: what is under a double
    // tap's second one is another button then (DELETE's answer, PLAY, NEW GAME)
    static constexpr int AnswerAfterMs = 500;
    QElapsedTimer turnedAt;
    bool justTurned() const { return turnedAt.isValid() && !turnedAt.hasExpired(AnswerAfterMs); }
    bool tooSoon(const QString& name) const;
    DeleteWord word;            // what is to be written, and what is
    bool onPad = false;         // the last press was a controller's, not a key or the mouse
    QElapsedTimer sinceStart;   // (what the keys slide by)
    SlidingKeys keys{{[this] { return sinceStart.elapsed(); }, [this] { return onPad; }, [this] { update(); }}};
    bool onKeys = false;        // the finger went down on them
    QString notice;             // a line under the buttons (e.g. a failed delete)

    // layout of the last paint, for taps (window coordinates)
    QRectF rowRect[Slots], playRect, deleteRect, keepRect;
    QString pressed;              // what a finger went down on (today's look; the new one's: targets)
    int selWas = -1;              // ... and the save that was picked then
    const RomArt* art = nullptr;  // the screen is in the new look, with these parts; null: today's
    UiTargets targets;            // the new look's places, and its touch
    bool sliding = false;         // a finger is on its volume
    // On a phone not all six show in it: the list scrolls (finger, wheel, the stick that doesn't walk, and with the
    // save that is picked)
    MenuScroll list;
    UiScroll more;
    QRectF listAt;                // where it was last painted
    void pick(int save);
    friend class SaveSelectScript;
    SaveSelectScript* script = nullptr;   // a test operates the screen (SaveSelectScript.h)
    QElapsedTimer volumeUsed;     // since a key or a button changed the volume

    QTimer timer;   // the controller, ~60 Hz
    unsigned lastMask = 0x1000;   // 0x1000: not read yet (buttons held at the start don't count)
    int repeatDir = 0, repeatWait = 0;

    QImage portraitSrc[2], portraitScaled[2], logo, checker;
    QSize portraitFor[2];   // the size portraitScaled was made for
    bool portraitArt[2] = {false, false};   // portraitSrc is the intro's picture (else the battle sprite)
    QObject* kyurem = nullptr;   // the 3D Black Kyurem behind it (KyuremView.h; null: its own backdrop)
    bool picked = false;                  // Play pressed: the flourish is running
    bool uiHidden = false;                // the hide button: menus hidden so he can be seen alone
    float uiAlpha = 1.f;                  // the menus' opacity, easing toward shown / hidden
    void toggleUi();
    // the volume + hide box above the picked save (VolumeControl in SaveSelectParts.h; the lead,
    // 2026-12-02): the master volume, and Hide / Show with Kyurem behind
    QWidget* volume = nullptr;
    QTimer saveConfig;                    // Config::Save a moment after the last change
    int volRepeatDir = 0, volRepeatWait = 0;
    void placeVolume();
    int masterVolume();
    float musicGain();
    void setMasterVolume(int v, bool done);
    void toggleMute();
    void nudgeVolume(int dir);
    void volumeChanged();
    class IronSaveMusic* music = nullptr; // the title screen's music (IronSaveMusic.h; null: none / muted)
    QElapsedTimer pickedAt;               // since Play (the cards fade out over Kyurem's close-up)
};

#endif
