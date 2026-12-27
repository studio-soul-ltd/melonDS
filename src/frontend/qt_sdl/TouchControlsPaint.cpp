/*
    Duotone on-screen DS buttons: today's painting. See TouchControls.h.
*/

#include <algorithm>
#include <cmath>

#include <QPainterPath>

#include "TouchControls.h"
#include "PanelStyle.h"
#include "IronStickGame.h"

using namespace melonDS;

namespace
{
const char* FaceName[4] = {"X", "A", "B", "Y"};
}

void TouchControls::draw(QPainter& p, int w, int h, u32 held, bool faceButtons, bool fastForward, bool menuX) const
{
    Layout L = layout(w, h);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QColor fill(255, 255, 255, 60), fillOn(255, 255, 255, 150), edge(255, 255, 255, 120), text(255, 255, 255, 200);
    QFont font = p.font();

    // D-pad: a cross (the on-screen stick is drawn by drawStick instead)
    if (StickMode() == 0)
    {
        qreal r = L.dpadR, t = r * 0.36;
        QPainterPath cross;
        cross.addRoundedRect(QRectF(L.dpad.x() - r, L.dpad.y() - t, 2 * r, 2 * t), t * 0.4, t * 0.4);
        cross.addRoundedRect(QRectF(L.dpad.x() - t, L.dpad.y() - r, 2 * t, 2 * r), t * 0.4, t * 0.4);
        cross.setFillRule(Qt::WindingFill);
        p.fillPath(cross.simplified(), fill);
        p.setPen(QPen(edge, std::max(2.0, std::min(w, h) * 0.004)));
        p.drawPath(cross.simplified());
        struct Arm { u32 key; QPointF dir; };
        const Arm arms[4] = {{KeyUp, QPointF(0, -1)}, {KeyRight, QPointF(1, 0)}, {KeyDown, QPointF(0, 1)}, {KeyLeft, QPointF(-1, 0)}};
        for (const Arm& a : arms)
        {
            QPointF c = L.dpad + a.dir * (r * 0.62);
            if (held & a.key)
            {
                QPainterPath on;
                on.addRoundedRect(QRectF(c.x() - t * 0.95, c.y() - t * 0.95, 1.9 * t, 1.9 * t), t * 0.3, t * 0.3);
                p.fillPath(on, fillOn);
            }
            // a small arrow pointing outwards
            QPointF n(-a.dir.y(), a.dir.x());
            QPainterPath tri;
            tri.moveTo(c + a.dir * (t * 0.45));
            tri.lineTo(c - a.dir * (t * 0.25) + n * (t * 0.45));
            tri.lineTo(c - a.dir * (t * 0.25) - n * (t * 0.45));
            tri.closeSubpath();
            p.fillPath(tri, text);
        }
    }

    auto label = [&](const QRectF& r, const char* s, qreal size, const QColor& colour) {
        PanelStyle::SetGameFont(font, std::max(10, int(size)));
        p.setFont(font);
        p.setPen(colour);
        p.drawText(r, Qt::AlignCenter, s);
    };

    if (faceButtons)
    {
        for (int i = 0; i < 4; i++)
        {
            const qreal fr = L.radiusOf(i);
            QPointF c = L.face + FaceDir[i] * L.offsetOf(i);
            QRectF r(c.x() - fr, c.y() - fr, 2 * fr, 2 * fr);
            QPainterPath circle;
            circle.addEllipse(r);
            const bool on = held & FaceKey[i];
            const qreal lw = std::max(2.0, std::min(w, h) * 0.004);
            if (menuX && FaceKey[i] == KeyX)
            {
                // the round menu button's look, see-through like its neighbours (the lead, 2026-12-22)
                QColor panel = PanelStyle::Duo::Panel;
                panel.setAlpha(on ? 165 : 73);
                p.fillPath(circle, panel);
                p.setOpacity(on ? 1 : 0.7);
                p.setPen(QPen(QBrush(PanelStyle::DuoGradient(r)), lw * 1.6));
                p.drawPath(circle);
                p.setOpacity(1);
                label(r.translated(lw * 0.6, lw * 0.6), FaceName[i], fr * 0.95, PanelStyle::Duo::Edge);   // (a shadow: clear on light grass)
                label(r, FaceName[i], fr * 0.95, PanelStyle::Duo::Pastel);
                continue;
            }
            p.fillPath(circle, on ? fillOn : fill);
            p.setPen(QPen(edge, lw));
            p.drawPath(circle);
            label(r, FaceName[i], fr * 0.95, text);
        }
    }

    auto pill = [&](const QRectF& r, u32 key, const char* s) {
        QPainterPath path;
        path.addRoundedRect(r, r.height() / 2, r.height() / 2);
        p.fillPath(path, (held & key) ? fillOn : fill);
        p.setPen(QPen(edge, std::max(2.0, std::min(w, h) * 0.004)));
        p.drawPath(path);
        label(r, s, r.height() * 0.55, text);
    };
    pill(L.l, KeyL, "L");
    pill(L.r, KeyR, "R");
    pill(L.select, KeySelect, "SELECT");
    pill(L.start, KeyStart, "START");
    pill(L.touchScreen, KeyTouchScreen, "TOUCH SCREEN");
    // fast forward: lit while it's on; two arrows drawn (no font glyph needed)
    {
        QPainterPath path;
        path.addRoundedRect(L.ff, L.ff.height() / 2, L.ff.height() / 2);
        p.fillPath(path, fastForward ? QColor(255, 200, 60, 190) : fill);
        p.setPen(QPen(edge, std::max(2.0, std::min(w, h) * 0.004)));
        p.drawPath(path);
        qreal a = L.ff.height() * 0.28, cy = L.ff.center().y();
        for (int k = 0; k < 2; k++)
        {
            qreal cx = L.ff.center().x() + (k ? a * 0.55 : -a * 0.55);
            QPainterPath t;
            t.moveTo(cx - a * 0.55, cy - a);
            t.lineTo(cx + a * 0.55, cy);
            t.lineTo(cx - a * 0.55, cy + a);
            t.closeSubpath();
            p.fillPath(t, fastForward ? QColor(60, 40, 0, 230) : text);
        }
    }
    p.restore();
}

void TouchControls::drawStick(QPainter& p, int w, int h) const
{
    const Layout L = layout(w, h);
    const int mode = StickMode();
    const bool duo = IronStick::Current().touchLook == 1;
    const IronStick::Settings st = IronStick::Current();
    const qreal r = L.dpadR, lw = std::max(2.0, std::min(w, h) * 0.004);
    const IronStick::TouchStick& stick = Stick();
    const bool on = stick.active;
    const QPointF c = on ? QPointF(stick.bx, stick.by) : L.dpad;
    const QPointF knob = c + QPointF(stick.x, stick.y) * r;
    // what the game gets, as IronStick works it out (same mapper, same dead zone)
    static IronStick::Mapper m;
    const int dir = on ? m.update(stick.x, stick.y, st.deadzone) : (m.update(0, 0, st.deadzone), int(IronStick::None));
    const bool run = on && dir != IronStick::None && st.strength && m.band == IronStick::Run;
    const qreal runR = r * (st.deadzone + (1 - st.deadzone) * IronStick::Mapper::RunAt);   // a full push from here on
    static const QPointF dirVec[4] = {QPointF(0, -1), QPointF(0, 1), QPointF(-1, 0), QPointF(1, 0)};   // Up Down Left Right
    const qreal knobR = r * 0.44;

    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    auto chevron = [&](QPointF dv, const QColor& col, qreal size) {
        const QPointF at = c + dv * (r * 0.73), n(-dv.y(), dv.x());
        QPainterPath t;
        t.moveTo(at + dv * (size * 0.6));
        t.lineTo(at - dv * (size * 0.4) + n * (size * 0.7));
        t.lineTo(at - dv * (size * 0.4) - n * (size * 0.7));
        t.closeSubpath();
        p.fillPath(t, col);
    };

    if (!on && mode == 1)
    {
        // floating, at rest: a faint ghost where it sits by default (a thumb anywhere in the left
        // column starts it)
        p.setPen(QPen(QColor(255, 255, 255, 90), lw, Qt::DashLine));
        p.setBrush(duo ? QColor(24, 27, 37, 60) : QColor(255, 255, 255, 25));
        p.drawEllipse(c, r, r);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 45));
        p.drawEllipse(c, knobR, knobR);
        p.restore();
        return;
    }

    if (duo)
    {
        QColor panel = PanelStyle::Duo::Panel;
        panel.setAlpha(on ? 165 : 110);
        QLinearGradient rim(c - QPointF(r, r), c + QPointF(r, r));
        rim.setColorAt(0, PanelStyle::Duo::Blue);
        rim.setColorAt(1, PanelStyle::Duo::Pink);
        p.setBrush(panel);
        p.setPen(QPen(QBrush(rim), lw * 1.6));
        p.drawEllipse(c, r, r);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(run ? PanelStyle::Duo::Pink : QColor(255, 255, 255, 70), run ? lw * 1.2 : lw * 0.7, Qt::DashLine));
        p.drawEllipse(c, runR, runR);
        for (int d = 0; d < 4; d++)
            chevron(dirVec[d], d == dir ? PanelStyle::Duo::Pink : QColor(233, 236, 243, 115), r * 0.14);
        QRadialGradient g(knob - QPointF(knobR * 0.3, knobR * 0.35), knobR * 1.4);
        g.setColorAt(0, QColor(74, 84, 112, on ? 245 : 170));
        g.setColorAt(1, QColor(31, 36, 51, on ? 245 : 170));
        p.setBrush(g);
        p.setPen(QPen(PanelStyle::Duo::Pastel, lw * 1.2));
        p.drawEllipse(knob, knobR, knobR);
        if (on)
        {
            QColor halo = PanelStyle::Duo::Blue;
            halo.setAlpha(130);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(halo, lw));
            p.drawEllipse(knob, knobR + lw * 2, knobR + lw * 2);
        }
    }
    else
    {
        // glass: the other buttons' white see-through fill and edge
        p.setBrush(QColor(255, 255, 255, on ? 60 : 45));
        p.setPen(QPen(QColor(255, 255, 255, 120), lw));
        p.drawEllipse(c, r, r);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 255, 255, run ? 170 : 55), lw * 0.7, Qt::DashLine));
        p.drawEllipse(c, runR, runR);
        if (dir != IronStick::None)
        {
            // the quarter of the rim the game gets lights up
            static const int angle[4] = {90, 270, 180, 0};   // Qt: degrees anticlockwise from 3 o'clock
            p.setPen(QPen(QColor(255, 255, 255, 235), lw * 2.6, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), (angle[dir] - 45) * 16, 90 * 16);
        }
        for (int d = 0; d < 4; d++) chevron(dirVec[d], QColor(255, 255, 255, 200), r * 0.13);
        p.setBrush(QColor(255, 255, 255, run ? 215 : on ? 150 : 90));
        p.setPen(QPen(QColor(255, 255, 255, 220), lw));
        p.drawEllipse(knob, knobR, knobR);
    }
    p.restore();
}
