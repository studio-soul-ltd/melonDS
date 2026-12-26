/*
    Duotone: the Keys and buttons page's drawing (GPL-3.0, same as melonDS). What it is:
    KeyBindingsPage.h. The menus' page frame and tokens (MenuGadgets, MenuStyle).
*/
#include "KeyBindingsPage.h"

#include <QFontMetricsF>
#include <QPainterPath>
#include <array>
#include <cmath>

#include "MenuGadgets.h"
#include "PanelStyle.h"

using namespace KeyBindings;
using namespace MenuStyle;

// One action with its key or button on a cap at the right (Reset to defaults: a word)
void KeyBindingsPage::paintSlot(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int s) const
{
    const int a = actionAt(s);
    const bool on = s == slot, other = highlighted(s), waits = on && waiting();
    const QColor amber = PanelStyle::Duo::Amber;
    const qreal line = std::max<qreal>(1, c.u(2));
    QPainterPath path;
    path.addRoundedRect(r, c.u(10), c.u(10));
    p.fillPath(path, t.surfaceBand);
    p.setPen(QPen(other ? amber : t.frame, line));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    if (on) DrawSelection(p, path, c.u(4), t);

    const QRectF cap(r.right() - c.u(4) - r.width() * 0.42, r.top() + c.u(4), r.width() * 0.42, r.height() - c.u(8));
    Font(p, c, 17);
    Text(p, QRectF(r.left() + c.u(14), r.top(), cap.left() - r.left() - c.u(20), r.height()), Qt::AlignLeft | Qt::AlignVCenter,
         a == None ? QString("Reset to defaults") : actionName(a), other ? amber : on ? t.title : t.text);
    if (a == None)
    {
        Font(p, c, 15);
        Text(p, cap, Qt::AlignCenter, "Reset", t.text);
        return;
    }
    const int code = reachable(now.at(device, a)) ? now.at(device, a) : None;
    const bool shared = code != None && !alsoOn(a).isEmpty();
    QPainterPath key;
    key.addRoundedRect(cap, c.u(7), c.u(7));
    if (code != None || waits) p.fillPath(key, t.surfaceRaised);
    p.setPen(QPen(waits || shared ? amber : t.frame, line));
    p.drawPath(key);
    // a controller's button: its picture, its name beside it
    if (device == Controller && code != None && !waits)
        if (const qreal used = paintPad(p, cap.adjusted(c.u(10), 0, 0, 0), code, true); used > 0)
        {
            const QRectF beside = cap.adjusted(c.u(20) + used, 0, -c.u(6), 0);
            Font(p, c, 16);
            Text(p, beside, Qt::AlignLeft | Qt::AlignVCenter, QFontMetricsF(p.font()).elidedText(BesidePicture(codeName(code)), Qt::ElideRight, beside.width()),
                 shared ? amber : t.text);
            return;
        }
    const QString label = waits ? QString(device == Keyboard ? "Press a key" : "Press a button") : code == None ? QString("None") : codeName(code);
    qreal px = 16;
    Font(p, c, px);
    while (px > 11 && QFontMetricsF(p.font()).horizontalAdvance(label) > cap.width() - c.u(16)) Font(p, c, --px);
    Text(p, cap, Qt::AlignCenter, QFontMetricsF(p.font()).elidedText(label, Qt::ElideRight, cap.width() - c.u(8)),
         waits || shared ? amber : code == None ? t.textDim : t.text);
}

qreal KeyBindingsPage::paintPad(QPainter& p, const QRectF& r, int code, bool column) const
{
    const std::vector<const char*> names = PadPictureNames(code);
    for (const char* n : names) if (!pictures.of(pad.style, n)) return 0;
    qreal x = r.left();
    for (const char* n : names)
    {
        const QImage& im = *pictures.of(pad.style, n);
        const qreal scale = std::max<qreal>(1, std::floor(r.height() / 16));   // (whole pixels; the pictures are at most 16 or so high)
        const QSizeF size(im.width() * scale, im.height() * scale);
        const qreal room = column ? std::max(size.width(), 16 * scale) : size.width();   // (the names beside them line up)
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawImage(QRectF(QPointF(std::round(x + (room - size.width()) / 2), std::round(r.center().y() - size.height() / 2)), size), im);
        p.restore();
        x += room + 4;
    }
    return names.empty() ? 0 : x - 4 - r.left();
}

// What the DS buttons do here, by the player's own keys or the controller's pictures
void KeyBindingsPage::paintTips(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r) const
{
    const Device d = device == Controller && pad.there ? Controller : Keyboard;
    const std::vector<Tip> all = tips();
    Font(p, c, 11);
    const QFontMetricsF m(p.font());
    const qreal lineH = r.height() / 2;
    for (int i = 0; i < int(all.size()); i++)   // (two a line)
    {
        qreal x = r.left() + i % 2 * r.width() / 2;
        const QRectF line(x, r.top() + (all.size() > 2 ? i / 2 * lineH : lineH / 2), r.width() / 2, lineH);
        QStringList words;
        for (int a : all[i].actions)
        {
            const int code = now.at(d, a);
            if (code == None || (d == Controller && !pad.has(code))) continue;
            if (d == Controller)
                if (const qreal used = paintPad(p, QRectF(x, line.top(), 0, line.height()), code, false); used > 0) { x += used + c.u(3); continue; }
            words << Name(d, code, pad.style);
        }
        if (words.isEmpty() && x == line.left()) words << all[i].fixed;
        words << all[i].what;
        Text(p, QRectF(x + c.u(2), line.top(), line.right() - x, lineH), Qt::AlignLeft | Qt::AlignVCenter,
             m.elidedText(words.join(" "), Qt::ElideRight, line.right() - x - c.u(4)), t.textDim);
    }
}

void KeyBindingsPage::paint(QPainter& p, const AppView& v)
{
    if (!openNow) return;
    const Canvas c = MakeCanvas(v.winW, v.winH, v.phone);
    const Theme t = ForPlayer(host.game().rosa);
    const MenuGadgets::Frame f = MenuGadgets::MakeFrame(c);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    auto keep = [&](const QRectF& r, Spot s) { if (v.keeps()) hits.push_back({r, s}); };

    const char* hints = mode == Mode::WaitKey ? "Press any key\nEsc cancel" : mode == Mode::WaitPad ? "Press any button\nWait to cancel" : "";
    MenuGadgets::PaintFrame(p, c, t, f, "Keys and buttons", t.title, QString(), QString(), hints, false);
    paintTips(p, c, t, f.hints);
    Font(p, c, 15);
    Text(p, f.strip.adjusted(c.u(12), 0, -c.u(8), 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, says(), t.text);

    // the two devices, at the title's right
    const qreal tabW = c.u(130), gap = c.u(8);
    for (int d = 0; d < Devices; d++)
    {
        const QRectF r(f.title.right() - (Devices - d) * tabW - (Devices - 1 - d) * gap, f.title.top(), tabW, c.u(36));
        MenuStyle::Flat(p, c, r, c.u(10), t, d == device);
        if (d == device) p.fillRect(QRectF(r.left() + c.u(8), r.bottom() - c.u(4), r.width() - c.u(16), c.u(3)), t.title);
        Font(p, c, 15);
        Text(p, r, Qt::AlignCenter, d == Keyboard ? "Keyboard" : "Controller", d == device ? t.text : t.textDim);
        if (mode == Mode::List) keep(r, {Spot::Tab, d});
    }

    if (device == Controller)   // the controller found, after the title
    {
        Font(p, c, 26);
        const qreal x = f.title.left() + QFontMetricsF(p.font()).horizontalAdvance("Keys and buttons") + c.u(24), side = c.u(12);
        const QRectF light(x, f.title.center().y() - side / 2, side, side);
        p.fillRect(light, pad.there ? PanelStyle::Duo::Green : t.textDim);
        Font(p, c, 15);
        const QRectF nameR(light.right() + c.u(8), f.title.top(), f.title.right() - 2 * (tabW + gap) - light.right() - c.u(16), f.title.height());
        const QString kind = !pad.there ? QString("Not connected") : pad.known || pad.name.isEmpty() ? QString(StyleName(pad.style)) : pad.name;
        Text(p, nameR, Qt::AlignLeft | Qt::AlignVCenter, QFontMetricsF(p.font()).elidedText(kind, Qt::ElideRight, nameR.width()), pad.there ? t.text : t.textDim);
    }

    // every action, in two columns
    constexpr int rows = 9;
    const qreal between = c.u(16), slotW = (f.body.width() - between) / 2, step = f.body.height() / rows;
    std::array<QRectF, 2 * rows> at;
    for (int s = 0; s < int(at.size()); s++)
        at[s] = QRectF(f.body.left() + s / rows * (slotW + between), f.body.top() + s % rows * step, slotW, step - c.u(4));
    for (int s = 0; s < int(at.size()); s++)
        if (s != slot) paintSlot(p, c, t, at[s], s);
    paintSlot(p, c, t, at[slot], slot);   // (its glow over its neighbours)
    if (mode == Mode::List)
    {
        for (int s = 0; s < int(at.size()); s++) keep(at[s], {Spot::Slot, s});
        keep(f.close, {Spot::Close});
    }

    // a question: what it is about stays lit, Yes and No where they cover none of it
    if (asking())
    {
        Shade(p, f.body, 0.55);
        std::vector<int> lit{slot};
        for (int s = 0; s < int(at.size()); s++) if (s != slot && highlighted(s)) lit.push_back(s);
        for (int s : lit) paintSlot(p, c, t, at[s], s);
        const qreal w = c.u(190), h = c.u(40);
        for (int place : {2 * rows - 1, rows - 1, 2 * rows - 4, rows - 4})   // (the slot it ends at)
        {
            const QRectF both(at[place].right() - w, at[place].bottom() - 2 * h - c.u(8), w, 2 * h + c.u(8));
            if (std::any_of(lit.begin(), lit.end(), [&](int s) { return at[s].intersects(both); }) && place != rows - 4) continue;
            for (int i = 0; i < 2; i++)
            {
                const QRectF r(both.left(), both.top() + i * (h + c.u(8)), w, h);
                MenuGadgets::Button(p, c, r, t, i ? "No" : "Yes", true, i == answer, false, 18);
                keep(r, {Spot::Answer, i});
            }
            break;
        }
    }
    p.restore();
}
