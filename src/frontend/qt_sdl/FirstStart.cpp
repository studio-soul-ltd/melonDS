/*
    Duotone: the player's first start. See FirstStart.h.

    GPL-3.0, like melonDS.
*/
#include "FirstStart.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMainWindow>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUrl>

#include "Config.h"
#include "IronPatch.h"
#include "FirstStartLook.h"
#include "FirstStartScript.h"
#include "PanelStyle.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "EmuInstance.h"
#include "Window.h"
#include "duo_engine.h"

using namespace PanelStyle;

// --- where things are -----------------------------------------------------------------------

QString FirstStart::BundleDir()
{
#ifdef __ANDROID__
    const QStringList tries = {"assets:/duotone"};   // the APK's (emulator/android/build.sh)
#else
    const QString app = QCoreApplication::applicationDirPath();
    QStringList tries = {app + "/../Resources/duotone", app + "/duotone"};   // make release's packages
#ifndef IRON_RELEASE
    // tests: a developer's build trying the player's first start on a bundle folder
    if (qEnvironmentVariableIsSet("IRON_BUNDLE_DIR")) tries.prepend(qEnvironmentVariable("IRON_BUNDLE_DIR"));
#endif
#endif
    for (const QString& t : tries)
        if (QFile::exists(t + "/Duotone.bps")) return t;
    return QString();
}

QString FirstStart::RomPath(const QString& dir) { return dir + "/build/Duotone.nds"; }

static QString readSmall(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.read(256)).trimmed() : QString();
}

static void writeSmall(const QString& path, const QString& text)
{
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) f.write(text.toLatin1());
}

// what made build/Duotone.nds: the bundled patch's own CRC32
static QString patchStamp(const QString& bundle)
{
    return QString::number(IronPatch::PatchCrc(bundle + "/Duotone.bps"), 16);
}

void FirstStart::CopyBundle(const QString& dir, const QString& bundle)
{
    QString version = readSmall(bundle + "/VERSION");
    if (version.isEmpty()) version = patchStamp(bundle);
    const QString stamp = dir + "/build/bundle.stamp";
    if (readSmall(stamp) == version) return;
    QDirIterator it(bundle, QDir::Files, QDirIterator::Subdirectories);
    int n = 0;
    while (it.hasNext())
    {
        const QString from = it.next();
        const QString rel = from.mid(bundle.size() + 1);
        if (rel == "Duotone.bps" || rel == "VERSION") continue;   // (the patch is read in place)
        const QString to = dir + "/" + rel;
        QDir().mkpath(QFileInfo(to).path());
        QFile::remove(to);
        QFile::copy(from, to);
        QFile::setPermissions(to, QFile::ReadOwner | QFile::WriteOwner);
        n++;
    }
    writeSmall(stamp, version);   // last: a copy cut short is done again
    fprintf(stderr, "Duotone: the app's files copied into %s (%d files, %s)\n", dir.toUtf8().constData(), n,
            version.toUtf8().constData());
}

static bool filesNeeded(const QString& dir)
{
    return duo_ondevice_needed(FirstStart::RomPath(dir).toUtf8().constData(), (dir + "/build").toUtf8().constData()) != 0;
}

// build/Duotone.nds made by this patch, or put there by hand (no .patch stamp: a developer's push,
// left alone)
static bool romMade(const QString& dir, const QString& bundle)
{
    const QString rom = FirstStart::RomPath(dir);
    return QFile::exists(rom) && (!QFile::exists(rom + ".patch") || readSmall(rom + ".patch") == patchStamp(bundle));
}

bool FirstStart::Ready(const QString& dir, const QString& bundle)
{
    return romMade(dir, bundle) && !filesNeeded(dir);
}

// --- the work, on a thread ----------------------------------------------------------------------

// the player's Black 2 picked with "Choose your Black 2 file..." is copied here (the data
// folder itself: found by the folder search on every later start, and a phone's content://
// permission doesn't matter after)
static QString pickedCopyPath(const QString& dir) { return dir + "/Pokemon Black 2.nds"; }

static bool isBlack2(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) && f.seek(0x0C) && f.read(4) == "IREO";
}

struct FirstStart::Job
{
    QString dir, bundle, chosen;
    QString picked;          // a file the player just picked (a path, or Android's content:// name)
    bool copyPick = true;    // copy it into the data folder (tests: read in place, never copied)
    std::thread thread;
    std::atomic<int> state{0};      // 0 working, 1 done, -1 failed
    std::atomic<int> progress{0};   // 0-100
    std::atomic<bool> noGame{false};   // the failure is "no (good) Black 2": offer Choose your Black 2 file
    std::mutex mutex;
    QString step, error;

    void say(const QString& s) { std::lock_guard<std::mutex> l(mutex); step = s; }
    void fail(const QString& s, bool none = false)
    {
        {
            std::lock_guard<std::mutex> l(mutex);
            error = s;
        }
        if (!s.isEmpty()) fprintf(stderr, "Duotone: first start: %s\n", s.toUtf8().constData());
        noGame = none;
        state = -1;
    }

    // the player's Black 2: the copy of a file picked before, the chosen file (Duotone.BaseRom:
    // a test's or an older build's, read in place), else any .nds with the game code IREO in the
    // data folder (copied there by hand: the old way, still found)
    QString findGame()
    {
        if (isBlack2(pickedCopyPath(dir))) return pickedCopyPath(dir);
        if (!chosen.isEmpty() && isBlack2(chosen)) return chosen;
        for (const QString& name : QDir(dir).entryList({"*.nds", "*.NDS"}, QDir::Files, QDir::Name))
            if (isBlack2(dir + "/" + name)) return dir + "/" + name;
        return QString();
    }

    // the whole check (SHA-1 of every byte): "" = good, else the player's words
    static QString fullCheck(const QString& path)
    {
        char* json = duo_ondevice_check_rom(path.toUtf8().constData());
        const QJsonObject o = QJsonDocument::fromJson(QByteArray(json ? json : "{}")).object();
        duo_string_free(json);
        return o.value("ok").toBool() ? QString() : o.value("message").toString("That file couldn't be read.");
    }

    // The picked file: its first bytes first (a zip, a save, White 2, a trimmed copy say so at
    // once), then the whole check and the copy into the data folder. Returns the path to make
    // the game from, or "" after fail(). A local file is checked where it is before it's copied
    // (a wrong 512 MB file isn't copied); Android's content:// name can only be read through Qt,
    // so it's copied first and the copy checked (and deleted when it's wrong).
    QString takePick(bool& checked)
    {
        say("Looking at the file you picked");
        progress = 1;
        QFile in(picked);
        if (!in.open(QIODevice::ReadOnly))
        {
            fail("That file couldn't be opened. Try picking it again.", true);
            return QString();
        }
        const qint64 size = in.size();
        const QByteArray header = in.read(0x10);
        {
            char* json = duo_ondevice_check_header(reinterpret_cast<const uint8_t*>(header.constData()),
                                                   size_t(header.size()), uint64_t(std::max<qint64>(0, size)));
            const QJsonObject o = QJsonDocument::fromJson(QByteArray(json ? json : "{}")).object();
            duo_string_free(json);
            if (!o.value("ok").toBool(true))
            {
                fail(o.value("message").toString(), true);
                return QString();
            }
        }
        const bool local = !picked.startsWith("content:", Qt::CaseInsensitive) && QFileInfo(picked).isFile();
        if (local)
        {
            say("Checking your Pokémon Black 2");
            progress = 3;
            const QString why = fullCheck(picked);
            if (!why.isEmpty()) { fail(why, true); return QString(); }
            checked = true;
        }
        if (!copyPick && local) return picked;   // (tests: read in place)
        const QString to = pickedCopyPath(dir), part = to + ".part";
        QDir().mkpath(dir);
        const QStorageInfo disk(dir);
        if (disk.isValid() && disk.bytesAvailable() >= 0 && disk.bytesAvailable() < size * 2 + (64 << 20))
        {
            fail(QString("There isn't enough free space: Duotone needs about %1 GB free to set itself up.")
                     .arg(double(size * 2 + (64 << 20)) / (1 << 30), 0, 'f', 1),
                 true);
            return QString();
        }
        say("Copying your Pokémon Black 2");
        in.seek(0);
        QFile out(part);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            fail("Duotone couldn't write into its own folder:\n" + dir);
            return QString();
        }
        QByteArray buf;
        qint64 done = 0;
        while (true)
        {
            buf = in.read(4 << 20);
            if (buf.isEmpty()) break;
            if (out.write(buf) != buf.size())
            {
                out.close();
                QFile::remove(part);
                fail("Copying the file failed (is the disk full?). Try again.", true);
                return QString();
            }
            done += buf.size();
            progress = 4 + int(done * 14 / std::max<qint64>(1, size));
        }
        out.close();
        if (done != size || done == 0)
        {
            QFile::remove(part);
            fail("The file couldn't be read to the end. Try picking it again.", true);
            return QString();
        }
        if (!checked)
        {
            say("Checking your Pokémon Black 2");
            const QString why = fullCheck(part);
            if (!why.isEmpty()) { QFile::remove(part); fail(why, true); return QString(); }
            checked = true;
        }
        QFile::remove(to);
        if (!QFile::rename(part, to))
        {
            QFile::remove(part);
            fail("Duotone couldn't write into its own folder:\n" + dir);
            return QString();
        }
        fprintf(stderr, "Duotone: the picked Black 2 copied into %s\n", to.toUtf8().constData());
        return to;
    }

    void run()
    {
        const QString rom = RomPath(dir), stamp = patchStamp(bundle);
        if (!romMade(dir, bundle))
        {
            bool checked = false;
            QString game;
            if (!picked.isEmpty())
            {
                game = takePick(checked);
                if (game.isEmpty()) return;   // (failed: its words are shown with the button again)
            }
            else
            {
                say("Looking for your Pokémon Black 2");
                game = findGame();
            }
            if (game.isEmpty())
            {
                fail(QString(), true);   // none yet: the page asks for it
                return;
            }
            if (!checked)
            {
                say("Checking your Pokémon Black 2");
                progress = 5;
                const QString why = fullCheck(game);
                if (!why.isEmpty()) { fail(why, true); return; }
            }
            progress = 20;
            say("Making Duotone from it");
            QString error;
            if (!IronPatch::Apply(game, bundle + "/Duotone.bps", rom, &error)) { fail(error); return; }
            writeSmall(rom + ".patch", stamp);
        }
        progress = 60;
        if (filesNeeded(dir))
        {
            say("Getting the game's pictures and names ready");
            DuoOnDevice* j = duo_ondevice_start(rom.toUtf8().constData(), (dir + "/build").toUtf8().constData());
            if (!j) { fail(QString::fromUtf8(duo_last_error())); return; }
            int s;
            while ((s = duo_ondevice_state(j)) == 0)
            {
                progress = 60 + duo_ondevice_progress(j) * 40 / 100;
                if (char* st = duo_ondevice_step(j)) { say(QString::fromUtf8(st)); duo_string_free(st); }
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
            }
            if (s < 0)
            {
                char* e = duo_ondevice_error(j);
                fail(e ? QString::fromUtf8(e) : QString("Making the game's files failed."));
                duo_string_free(e);
                duo_ondevice_free(j);
                return;
            }
            duo_ondevice_free(j);
        }
        progress = 100;
        say("Ready");
        state = 1;
    }
};

// --- the page -------------------------------------------------------------------------------

FirstStart::FirstStart(const QString& dir, const QString& bundle, QWidget* parent)
    : QWidget(parent), dir(dir), bundle(bundle)
{
    LoadGameFont(dir + "/assets");   // (the bundle's pixel font, just copied)
    setFocusPolicy(Qt::StrongFocus);
    if (auto* mw = qobject_cast<QMainWindow*>(parent))
        if ((hidden = mw->centralWidget())) hidden->hide();   // (a native OpenGL view would draw over us)
    parent->installEventFilter(this);
    fitParent();
    show();
    raise();
    setFocus();
    clock.start();
#ifndef IRON_RELEASE
    // tests (tools/release/first_start_test.py; a file dialog can't be scripted): the files to
    // "pick", '|' between them, one each time the page asks (after IRON_FIRST_START_PICK_MS,
    // default 3000); read in place unless IRON_FIRST_START_PICK_COPY=1. IRON_FIRST_START_SHOT =
    // a picture of the page before each pick (<prefix>-<n>.png) and once it's working
    // (<prefix>-working.png); IRON_FIRST_START_RECORD = an MP4 of the page (ffmpeg, 30 fps).
    for (const QString& f : qEnvironmentVariable("IRON_FIRST_START_PICK").split('|', Qt::SkipEmptyParts))
        testPicks << f;
    shotPrefix = qEnvironmentVariable("IRON_FIRST_START_SHOT");
    // IRON_FIRST_START_SIZE=WxH: the window's size for the pictures (a headless test window
    // keeps melonDS's small one)
    const QStringList sz = qEnvironmentVariable("IRON_FIRST_START_SIZE").split('x');
    if (sz.size() == 2 && sz[0].toInt() > 0 && sz[1].toInt() > 0) parent->window()->resize(sz[0].toInt(), sz[1].toInt());
    if (qEnvironmentVariableIsSet("IRON_FIRST_START_RECORD")) startRecording(qEnvironmentVariable("IRON_FIRST_START_RECORD"));
#endif
    FirstStartScript::Start(this);
    chooseLook();
    connect(&timer, &QTimer::timeout, this, &FirstStart::tick);
    timer.start(33);
    start();
}

FirstStart::~FirstStart()
{
    stopRecording();
    if (job)
    {
        if (job->thread.joinable()) job->thread.join();
        delete job;
    }
}

void FirstStart::start(const QString& picked, bool copy)
{
    if (job)
    {
        if (job->thread.joinable()) job->thread.join();
        delete job;
    }
    job = new Job;
    job->dir = dir;
    job->bundle = bundle;
    job->chosen = Config::GetGlobalTable().GetQString("Duotone.BaseRom");
    job->picked = picked;
    job->copyPick = copy;
    job->thread = std::thread([j = job] { j->run(); });
    stateSince = clock.elapsed();
    lastState = 0;
    workingShot = false;
    update();
}

bool FirstStart::asking() const { return job && job->state == -1 && job->noGame; }

void FirstStart::snap(const QString& name)
{
    if (shotPrefix.isEmpty()) return;
    QDir().mkpath(QFileInfo(shotPrefix).path());
    grab().save(shotPrefix + "-" + name + ".png");
}

void FirstStart::chooseLook() { newLook = UiLook::Ours(UiLook::Screen::FirstStart, TouchControls::PhoneLayout()); }

void FirstStart::tick()
{
    chooseLook();
    update();
    if (recorder) recordFrame();
    if (!job) return;
    const int st = job->state;
    if (st != lastState) { lastState = st; stateSince = clock.elapsed(); }
    if (st == -1) gamepad();
    // tests: a picture of the work after a pick, the next pick when the page asks again
    if (st == 0 && !job->picked.isEmpty() && !workingShot && clock.elapsed() - stateSince > 700)
    {
        workingShot = true;
        snap("working");
    }
    if (asking() && !testPicks.isEmpty())
    {
        const int wait = qEnvironmentVariableIsSet("IRON_FIRST_START_PICK_MS") ? qEnvironmentVariableIntValue("IRON_FIRST_START_PICK_MS") : 3000;
        if (clock.elapsed() - stateSince > wait)
        {
            snap(QString::number(++shotCount));
            const QString f = testPicks.takeFirst();
            fprintf(stderr, "Duotone: first start test pick %s\n", f.toUtf8().constData());
            start(f, qEnvironmentVariableIsSet("IRON_FIRST_START_PICK_COPY"));
            return;
        }
    }
    if (asking() && testPicks.isEmpty() && !shotPrefix.isEmpty() && !lastShot && clock.elapsed() - stateSince > 1500)
    {
        lastShot = true;   // (the page left asking: its last picture)
        snap(QString::number(++shotCount));
    }
    if (done || st != 1) return;
    done = true;
    timer.stop();
    stopRecording();
    fprintf(stderr, "Duotone: first start done (%s)\n", RomPath(dir).toUtf8().constData());
    if (hidden) hidden->show();
    hide();
    emit ready(RomPath(dir));
    deleteLater();
}

void FirstStart::fitParent()
{
    QWidget* w = parentWidget();
    QRect r = w->rect();
    if (auto* mw = qobject_cast<QMainWindow*>(w))
    {
        QWidget* menu = mw->menuWidget();
        auto* bar = qobject_cast<QMenuBar*>(menu);
        if (menu && menu->isVisible() && !(bar && bar->isNativeMenuBar())) r.setTop(menu->geometry().bottom() + 1);
    }
    setGeometry(r);
}

bool FirstStart::eventFilter(QObject* o, QEvent* e)
{
    if (o == parentWidget() && e->type() == QEvent::Resize) fitParent();
    return QWidget::eventFilter(o, e);
}

// The system's own file picker: the Mac's / Windows' open panel (starting in Downloads), Android's
// (Storage Access Framework: the phone's Downloads, its SD card, Google Drive ...). Android takes
// any file (file managers often don't know .nds: the content is checked instead); its answer is a
// content:// name, which QFile reads (Qt's Android content file engine) and the job copies.
void FirstStart::chooseFile()
{
    if (dialogOpen) return;
    if (script)   // (a dialog of the system's can't be operated)
    {
        if (const QString file = script->pick(); !file.isEmpty()) start(file, false);
        return;
    }
#ifdef __ANDROID__
    const QString filter;   // (a filter becomes MIME types there: .nds has none, nothing could be picked)
    const QString from;
#else
    const QString filter = "Nintendo DS ROM (*.nds *.NDS);;All files (*)";
    QString from = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (from.isEmpty() || !QDir(from).exists()) from = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (from.isEmpty() || !QDir(from).exists()) from = QDir::homePath();
#endif
    auto* d = new QFileDialog(this, "Choose your Pokémon Black 2", from, filter);
    d->setFileMode(QFileDialog::ExistingFile);
    d->setAcceptMode(QFileDialog::AcceptOpen);
    d->setAttribute(Qt::WA_DeleteOnClose);
    dialogOpen = true;
    connect(d, &QFileDialog::urlSelected, this, [this](const QUrl& u) {
        const QString f = u.isLocalFile() ? u.toLocalFile() : u.toString();
        if (f.isEmpty()) return;
        fprintf(stderr, "Duotone: Black 2 picked: %s\n", u.isLocalFile() ? "a file" : "a content name");
        start(f, true);
    });
    connect(d, &QObject::destroyed, this, [this]() { dialogOpen = false; setFocus(); });
    d->open();
}

void FirstStart::activate(int which)
{
    if (!job || job->state != -1) return;
    if (which == BtnChoose) chooseFile();
    else start();   // Look again / Try again
}

int FirstStart::hit(const QPointF& at) const
{
    if (newLook)
    {
        const QString name = targets.at(at);
        return name == FirstStartNames::Choose ? BtnChoose : name == FirstStartNames::Retry ? BtnRetry : -1;
    }
    const QPoint p = at.toPoint();
    if (chooseRect.contains(p)) return BtnChoose;
    if (retryRect.contains(p)) return BtnRetry;
    return -1;
}

void FirstStart::mousePressEvent(QMouseEvent* e)
{
    pressedBtn = (job && job->state == -1) ? hit(e->position()) : -1;
    if (pressedBtn >= 0) { if (asking()) focusBtn = pressedBtn; update(); }
}

// a tap / click counts when it comes up on the button it went down on
void FirstStart::mouseReleaseEvent(QMouseEvent* e)
{
    const int b = pressedBtn;
    pressedBtn = -1;
    update();
    if (b >= 0 && hit(e->position()) == b) activate(b);
}

void FirstStart::keyPressEvent(QKeyEvent* e)
{
    if (!job || job->state != -1) return;
    if (auto* mw = qobject_cast<MainWindow*>(parentWidget()); mw && mw->takesKey(e))
    {
        QWidget::keyPressEvent(e);   // the player's own keys (gamepad(), by way of the window) and Alt+Enter
        return;
    }
    if (MainWindow::isHeldPress(e)) { e->accept(); return; }
    switch (e->key())
    {
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space:
        activate(job->noGame ? focusBtn : BtnRetry);
        break;
    case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Tab: case Qt::Key_Backtab:
        if (job->noGame) focusBtn = focusBtn == BtnChoose ? BtnRetry : BtnChoose;
        padUsed = true;
        update();
        break;
    default:
        QWidget::keyPressEvent(e);
        return;
    }
    e->accept();
}

// a controller (the DS buttons as mapped: what the emulator thread reads every frame, also before
// a game runs): the D-pad moves between the buttons, A / Start presses
void FirstStart::gamepad()
{
    auto* mw = qobject_cast<MainWindow*>(parentWidget());
    EmuInstance* inst = mw ? mw->getEmuInstance() : nullptr;
    if (!inst || dialogOpen) return;
    const unsigned mask = inst->ironInputMask() & ~(script ? script->pad : 0u) & 0xFFF;
    if (lastMask == 0x1000) lastMask = mask;
    const unsigned pressed = lastMask & ~mask;   // active low
    lastMask = mask;
    const unsigned A = 1 << 0, Start = 1 << 3, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;
    if (pressed & (Up | Down | Left | Right))
    {
        if (job->noGame) focusBtn = focusBtn == BtnChoose ? BtnRetry : BtnChoose;
        padUsed = true;
        update();
    }
    if (pressed & (A | Start)) activate(job->noGame ? focusBtn : BtnRetry);
}

// the thread's own state and words, read once for one picture
FirstStart::Shown FirstStart::shown() const
{
    Shown s;
    if (!job) return s;
    s.state = job->state.load();
    s.ask = s.state == -1 && job->noGame;
    s.progress = job->progress.load();
    std::lock_guard<std::mutex> l(job->mutex);
    s.step = job->step;
    s.error = job->error;
    return s;
}

void FirstStart::paintEvent(QPaintEvent*)
{
    if (script) script->paints++;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (newLook) paintLook(p, size(), shown(), true);
    else paintScreen(p, shown());
}

// --- a recording of the page (tests: IRON_FIRST_START_RECORD) ---------------------------------
// The page is a Qt widget drawn before any game runs, so the emulator's recorder (record_start)
// can't see it: each tick's picture of it (grab, 1024 x 576) goes to ffmpeg as raw pixels, H.264.

void FirstStart::startRecording(const QString& path)
{
    QString ff = QStandardPaths::findExecutable("ffmpeg");
    for (const char* c : {"/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg"})
        if (ff.isEmpty() && QFile::exists(c)) ff = c;
    if (ff.isEmpty()) { fprintf(stderr, "Duotone: first start recording: no ffmpeg\n"); return; }
    QDir().mkpath(QFileInfo(path).path());
    recorder = new QProcess(this);
    recorder->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    recorder->start(ff, {"-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "1024x576", "-r", "30", "-i", "-",
                         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20", path});
    if (!recorder->waitForStarted(5000)) { delete recorder; recorder = nullptr; }
}

void FirstStart::recordFrame()
{
    QImage img = grab().toImage().scaled(1024, 576, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB888);
    for (int row = 0; row < img.height(); row++) recorder->write(reinterpret_cast<const char*>(img.constScanLine(row)), img.width() * 3);
}

void FirstStart::stopRecording()
{
    if (!recorder) return;
    recorder->closeWriteChannel();
    recorder->waitForFinished(15000);
    delete recorder;
    recorder = nullptr;
}
