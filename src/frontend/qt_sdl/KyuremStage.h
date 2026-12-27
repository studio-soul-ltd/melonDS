/*
    Duotone: Black Kyurem behind a screen of the App shell's, while the game runs (GPL-3.0, same as
    melonDS). KyuremView.h draws him and lives on the GUI thread; the shell's screens are told what the
    game does on the emulator thread and are painted on either. So this asks for him from any thread, and
    keeps his latest picture for whoever paints.

        stage.want(dir, true);                // the screen came up (every frame is fine)
        stage.size(pixels);                   // from the window's paint
        if (stage.state() != KyuremStage::State::Cannot) ... stage.frame()  // null: he is still being made
        stage.want(dir, false);               // it went: he and his OpenGL go
*/
#ifndef KYUREMSTAGE_H
#define KYUREMSTAGE_H

#include <memory>

#include <QImage>
#include <QSize>
#include <QString>

class KyuremStage
{
public:
    enum class State { Away, Coming, Here, Cannot };   // Cannot: no model, or no OpenGL for him

    enum class Camera { Circles, Stands };   // round him in 50 seconds, as on the save screen; or still, before his face

    explicit KyuremStage(Camera camera);
    ~KyuremStage();
    KyuremStage(const KyuremStage&) = delete;
    KyuremStage& operator=(const KyuremStage&) = delete;

    void want(const QString& dir, bool on);
    void size(QSize pixels);
    State state() const;
    QImage frame() const;   // null until State::Here

private:
    struct Shared;
    std::shared_ptr<Shared> shared;   // (the GUI thread's part may outlive the screen that asked)
};

#endif
