#include "CameraBar.h"

#include <algorithm>

#include <QJsonArray>

#include "DeviceFacts.h"
#include "EmuInstance.h"
#include "MenuGadgets.h"
#include "TouchControls.h"
#include "UiLook.h"

namespace
{
const RomArt* Look() { return UiLook::For(UiLook::Screen::CameraBar, TouchControls::PhoneLayout()); }

// GUI thread (the insets are its)
std::optional<CameraBarLook::Place> PlaceIn(QSizeF window)
{
    if (!TouchControls::PhoneLayout()) return std::nullopt;
    const TouchControls::ScreenInsets in = TouchControls::Insets();
    return CameraBarLook::PlaceOf(window, in.left, in.right);
}

// As the options say it
QString SpeedOf(const EmuInstance& inst)
{
    if (!inst.ironFastForward) return QString();
    if (inst.ironTurbo || inst.fastForwardFPS >= 999) return "MAX";
    return QString("%1x").arg(int(inst.fastForwardFPS / 60.0 + 0.5));
}
}

bool CameraBar::Shows(QSizeF window) { return Look() && PlaceIn(window); }

bool CameraBar::visible() const
{
    return look && std::none_of(over.begin(), over.end(), [](const AppScreen* s) { return s->visible(); });
}

CameraBarView CameraBar::read(const AppFrame& f) const
{
    CameraBarView v;
    v.clock = DeviceFacts::Clock();
    const DeviceFacts::Battery battery = DeviceFacts::ReadBattery();
    v.battery = pretend ? pretend->percent : battery.percent;
    v.charging = pretend ? pretend->charging : battery.charging;
    const MenuGadgets::CoopFacts coop = MenuGadgets::Coop();
    v.coop = coop.phase == 2 && !coop.reconnecting;
    if (v.coop && !coop.peers.isEmpty())
        v.with = coop.peers.size() == 1 ? coop.peers.front() : QString("%1 +%2").arg(coop.peers.front()).arg(coop.peers.size() - 1);
    if (f.inst) v.speed = SpeedOf(*f.inst);
    return v;
}

void CameraBar::frame(const AppFrame& f)
{
    const RomArt* now = Look();
    if (now != look) ver++;
    look = now;
    if (!look) return;
    const CameraBarView v = read(f);
    if (v == view) return;
    view = v;
    ver++;
}

void CameraBar::paint(QPainter& p, const AppView& v)
{
    const QSizeF window(v.winW, v.winH);
    const auto place = PlaceIn(window);
    QRectF drawn;
    if (look && place)
    {
        UiPage page(p, UiRoom(QRectF(QPointF(), window)), *look, false);
        drawn = CameraBarLook::Paint(page, view, *place);
    }
    if (v.keeps()) at = drawn;
}

QJsonObject CameraBar::state() const
{
    QJsonObject o{{"look", look != nullptr}, {"visible", visible()}, {"clock", view.clock}, {"battery", view.battery}, {"charging", view.charging},
                  {"coop", view.coop}, {"with", view.with}, {"speed", view.speed}};
    o["rect"] = at.isEmpty() ? QJsonArray() : QJsonArray{at.x(), at.y(), at.width(), at.height()};
    return o;
}

QString CameraBar::act(const QJsonObject& args)
{
    if (args["act"].toString() != "battery") return "camera_bar: act is \"battery\"";
    pretend.reset();
    if (args.contains("percent")) pretend = Pretend{args["percent"].toInt(), args["charging"].toBool()};
    return QString();
}
