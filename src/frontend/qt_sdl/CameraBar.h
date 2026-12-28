/*
    Duotone: the bar where a phone's camera is (GPL-3.0, same as melonDS): the clock, the battery, who the player
    plays with and fast forward's speed, on the band a phone held sideways keeps free for its camera
    (Playwright, 2026-12-28). Its paint: CameraBarLook.h.

    Only in the new look (UiLook::Screen::CameraBar): in today's the game goes on under the camera. It takes no
    taps, and it is the player's alone: a video doesn't show it. While it shows, the X menu's top line has only
    the money (Shows).
*/
#ifndef CAMERABAR_H
#define CAMERABAR_H

#include <optional>
#include <vector>

#include <QSizeF>

#include "AppScreen.h"
#include "CameraBarLook.h"
#include "RomArt.h"

class CameraBar : public AppScreen
{
public:
    // over: the screens that are one picture from edge to edge (the title, a cutscene): no bar on those
    explicit CameraBar(std::vector<const AppScreen*> over) : over(std::move(over)) {}
    const char* name() const override { return "camera_bar"; }

    // GUI thread: a window of this size has the bar, unless one of the pictures above is up
    static bool Shows(QSizeF window);

    void frame(const AppFrame& f) override;
    bool visible() const override;
    bool privateToPlayer() const override { return true; }
    melonDS::u32 version() const override { return ver; }
    void paint(QPainter& p, const AppView& v) override;

    // control port state.camera_bar: look, visible, rect ([] while the last picture had none), and what it says:
    // clock, battery, charging, coop, with, speed
    QJsonObject state() const override;
    // tests: {"act": "battery", "percent": n, "charging": b} = the device says that; without "percent" it says its own again
    QString act(const QJsonObject& args) override;

private:
    CameraBarView read(const AppFrame& f) const;
    const std::vector<const AppScreen*> over;
    const RomArt* look = nullptr;   // null: today's look, no bar
    struct Pretend { int percent; bool charging; };
    std::optional<Pretend> pretend;
    CameraBarView view;
    QRectF at;                      // where the window's own paint drew it
    melonDS::u32 ver = 0;
};

#endif
