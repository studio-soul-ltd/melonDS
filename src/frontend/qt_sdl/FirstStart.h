/*
    Duotone: the player's first start (docs/ON_DEVICE_FILES.md, docs/RELEASE.md).

    A player's app (the Android APK, the Mac / Windows packages of `make release`) carries nothing
    made from a ROM: only its own files, in a "bundle" (Duotone.bps, the shaders, the pixel font,
    our logo; on the PC the battle engine's data too). On start, before the save screen:

      1. the bundle's files are copied into the data folder when they changed (CopyBundle: fast,
         before the battle engine loads its data from there);
      2. build/Duotone.nds is made from the player's own Pokemon Black 2 (US) with the bundled
         patch (IronPatch.cpp) when it's missing or was made by another patch
         (build/Duotone.nds.patch = the patch's CRC32); the dump is checked first (engine/ondevice:
         IREO, its size and SHA-1);
      3. the ROM-made files the overlays read (battle_data.tsv, icons/, item_icons/, type_icons/,
         kyurem/gltf/) are made from it by engine/ondevice when they're missing or stale
         (build/ondevice.stamp).

    Steps 2 and 3 run on a thread behind this page: the Duotone logo, what's happening, a progress
    bar (check 0-20 %, patch 20-60 %, files 60-100 %); a problem shows its message with Try again
    Where the player's game is looked for: "Pokemon Black 2.nds" in the data folder (a file picked
    before, copied there), Duotone.BaseRom (read in place: tests, older builds), else any .nds file
    with the game code IREO in the data folder itself (copied there by hand: the old way). None, or
    a wrong one: the page asks with a big "Choose your Black 2 file..." button (2026-12-04, the
    lead: "people are not tech savvy"): the system's file picker (Mac / Windows open panel,
    Android's Storage Access Framework, any file type), then the file's first bytes are checked (a
    zip, a save, White 2, a trimmed copy: one line saying so, and the button again), the whole
    check, and the copy into the data folder (so later starts and updates never ask again). The
    file never leaves the device. Touch, mouse, keys and a controller (D-pad, A / Start).
    In the new look FirstStartLook.h paints the page; what it does is the same.
    Tests (not in the player build): FirstStartScript.h (every tap, key and button); IRON_FIRST_START_PICK, _PICK_MS, _PICK_COPY, _SHOT, _RECORD
    (FirstStart.cpp's constructor). When everything is in place already (Ready), there's no page.

    A developer's build has no bundle (make emulator): nothing of this runs, the ROM comes from the
    command line as before. IRON_BUNDLE_DIR (tests, not in the player build) points a developer's
    build at a bundle folder to try the player's first start.

    GPL-3.0, like melonDS.
*/
#ifndef FIRSTSTART_H
#define FIRSTSTART_H

#include <QString>
#include <QTimer>
#include <QWidget>
#include <QImage>
#include <QRect>
#include <QElapsedTimer>
#include <QStringList>

#include "UiPage.h"

class FirstStartScript;
class QProcess;
class UiPrompts;
struct FirstStartView;

class FirstStart : public QWidget
{
    Q_OBJECT

public:
    // The app's own files ("" = a developer's build without them): Android assets:/duotone, a
    // Mac app's Contents/Resources/duotone, else the folder `duotone` next to the program.
    static QString BundleDir();
    // Copy the bundle's files (all but the patch) into `dir` when its VERSION (else the patch's
    // CRC32) differs from the last copy's (build/bundle.stamp).
    static void CopyBundle(const QString& dir, const QString& bundle);
    // Everything in place: the game made by this patch and the files up to date (boot it now).
    static bool Ready(const QString& dir, const QString& bundle);
    static QString RomPath(const QString& dir);   // <dir>/build/Duotone.nds

    FirstStart(const QString& dir, const QString& bundle, QWidget* parent);
    ~FirstStart() override;

signals:
    void ready(const QString& rom);   // made: boot it (the page has hidden itself)

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    struct Job;
    enum { BtnChoose = 0, BtnRetry = 1 };
    void start(const QString& picked = QString(), bool copy = true);
    void tick();
    void fitParent();
    void chooseFile();
    void activate(int which);
    int hit(const QPointF& p) const;
    void chooseLook();
    bool asking() const;
    void gamepad();
    // what a picture shows of the work: the job's state (0 working, 1 done, -1 failed), whether the page
    // asks for the Black 2, the words and how far it is (0-100)
    struct Shown { int state = 0; bool ask = false; QString step, error; int progress = 0; };
    Shown shown() const;
    void paintScreen(QPainter& p, const Shown& now);   // FirstStartPaint.cpp, as loadLogo
    void loadLogo();
    // the new look (FirstStartPaint.cpp; the drawing: FirstStartLook.h)
    FirstStartView view(const Shown& now);
    UiPrompts prompts(const Shown& now) const;
    void paintLook(QPainter& p, QSizeF size, const Shown& now, bool keep);
    void snap(const QString& name);
    void startRecording(const QString& path);
    void recordFrame();
    void stopRecording();

    QString dir, bundle;
    Job* job = nullptr;
    QTimer timer;
    QWidget* hidden = nullptr;   // the screen panel, hidden while this shows
    QRect retryRect, chooseRect;    // today's places, as last painted
    bool newLook = false;
    UiTargets targets;              // the new look's
    QImage logo;
    friend class FirstStartScript;
    FirstStartScript* script = nullptr;   // a test operates the page
    bool done = false;
    int focusBtn = BtnChoose, pressedBtn = -1;
    bool padUsed = false, dialogOpen = false;
    unsigned lastMask = 0x1000;     // the DS buttons last tick (0x1000 = not read yet)
    QElapsedTimer clock;
    qint64 stateSince = 0;
    int lastState = 0;
    QStringList testPicks;          // tests: files to "pick" (IRON_FIRST_START_PICK)
    QString shotPrefix;
    int shotCount = 0;
    bool workingShot = false, lastShot = false;
    QProcess* recorder = nullptr;   // (tests: IRON_FIRST_START_RECORD)
};

#endif
