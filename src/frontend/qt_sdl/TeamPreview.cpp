/*
    Duotone: Pick four's team preview screen (see TeamPreview.h). GPL-3.0, like melonDS.
*/
#include "TeamPreview.h"

#include <QFontMetrics>
#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include "NDS.h"
#include "PanelStyle.h"
#include "TouchControls.h"

using namespace melonDS;
using namespace PanelStyle;

namespace
{
// The layout is made on a canvas of these units, scaled to fit the window (or, on a phone, the
// window less the camera cutout): sideways two rows (theirs on top), upright two columns
constexpr qreal LandW = 640, LandH = 360, UpW = 360, UpH = 760;

bool PhoneLayoutTP()
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    return true;
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone;
#endif
}

// the lead colour (picks 1 and 2) and the others' (3 and 4)
const QColor LeadCol = Duo::Amber, PickCol = Duo::Blue;

QJsonArray RectJson(const QRectF& r)
{
    return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())};
}
}

void TeamPreview::load(const std::string& romDir)
{
    if (loaded || romDir.empty()) return;
    loaded = true;
    iconDir = romDir + "/icons";
    itemIconDir = romDir + "/item_icons";
    typeIconDir = romDir + "/type_icons";
    std::ifstream f(romDir + "/battle_data.tsv");
    std::string line;
    while (std::getline(f, line))
    {
        std::stringstream ss(line);
        std::string kind, id, a, b;
        std::getline(ss, kind, '\t'); std::getline(ss, id, '\t'); std::getline(ss, a, '\t');
        if (kind.size() != 1 || id.empty()) continue;
        int n = std::atoi(id.c_str());
        switch (kind[0])
        {
        case 'S': species[n] = a; break;
        case 'I': items[n] = a; break;
        case 'T': typeNames[n] = a; break;
        case 'Y': { std::stringstream ts(a); int t1 = -1, t2 = -1; ts >> t1 >> t2; if (t1 >= 0) speciesTypes[n] = {t1, t2 < 0 ? t1 : t2}; break; }
        case 'N': std::getline(ss, b, '\t'); trainers[n] = {a, b}; break;   // class, name (gen_battle_data.trainer_lines)
        }
    }
    if (!typeNames.count(17)) typeNames[17] = "Fairy";   // (T lines list the game's 17)
}

void TeamPreview::reset()
{
    picks.clear();
    sent = false;
    popup = -1;
    cur = Cursor();
    padShown = false;
    pressTarget = HitNone;
}

bool TeamPreview::update(NDS* n)
{
    nds = n;
    IronEngine::Preview now;
    IronEngine::TeamPreview(n, now);
    const bool was = shown();
    // a new screen: the picks start empty (the same battle's screen keeps them)
    if (now.status == 1 && !was) { info = now; reset(); ver++; return true; }
    bool changed = now.status != info.status || now.lastSend != info.lastSend;
    if (sent && now.lastSend == 0) sent = false;   // refused (shouldn't happen): the screen stays, pick again
    if (now.status == 1)
    {
        // keep our nicknames from the first copy (read once) if a later copy has none
        info.status = now.status; info.lastSend = now.lastSend; info.error = now.error;
    }
    else info = now;
    if (changed) ver++;
    return changed;
}

// ---- choosing ----

void TeamPreview::toggle(int i)
{
    if (sent || i < 0 || i >= int(info.ourCount)) return;
    auto it = std::find(picks.begin(), picks.end(), i);
    if (it != picks.end()) picks.erase(it);   // the later ones move up
    else if (int(picks.size()) < need()) picks.push_back(i);
    ver++;
}

void TeamPreview::undo()
{
    if (sent || picks.empty()) return;
    picks.pop_back();
    ver++;
}

void TeamPreview::autoFill()
{
    if (sent) return;
    // the rest in party order, fainted ones last
    for (int pass = 0; pass < 2 && int(picks.size()) < need(); pass++)
        for (int i = 0; i < int(info.ourCount) && int(picks.size()) < need(); i++)
        {
            bool fainted = info.ours[i].maxHP && !info.ours[i].hp;
            if ((pass == 0) == fainted) continue;
            if (std::find(picks.begin(), picks.end(), i) == picks.end()) picks.push_back(i);
        }
    ver++;
}

void TeamPreview::confirm()
{
    if (sent || int(picks.size()) != need() || !nds) return;
    std::vector<unsigned char> out(picks.begin(), picks.end());
    IronEngine::SendTeamPreview(nds, out);
    sent = true;
    popup = -1;
    ver++;
}

QString TeamPreview::testPick(const std::vector<int>& list)
{
    if (!shown()) return "no team preview is shown";
    if (sent) return "the picks were already sent";
    picks.clear();
    for (int i : list)
    {
        if (i < 0 || i >= int(info.ourCount)) return QString("no Pokemon at place %1").arg(i);
        if (std::find(picks.begin(), picks.end(), i) != picks.end()) return QString("place %1 twice").arg(i);
        picks.push_back(i);
    }
    if (int(picks.size()) != need()) return QString("pick %1, not %2").arg(need()).arg(picks.size());
    confirm();
    return QString();
}

// ---- input ----

void TeamPreview::move(int dx, int dy)
{
    if (!padShown) { padShown = true; ver++; return; }   // the first press only shows the highlight
    Cursor c = cur;
    if (!upright)
    {
        if (dy)
        {
            int row = std::clamp(c.row + dy, 0, 2);
            if (row == 2 && c.row != 2) c.col = c.col >= 3 ? 1 : 0;
            else if (row != 2 && c.row == 2) c.col = c.col == 1 ? std::max(0, int(row == 0 ? info.theirCount : info.ourCount) - 1) : 0;
            c.row = row;
        }
        if (dx) c.col = std::clamp(c.col + dx, 0, c.row == 2 ? 1 : 5);
    }
    else
    {
        if (c.row == 2)
        {
            if (dy < 0) { c.row = c.col == 0 ? 0 : 1; c.col = std::max(0, int(c.row == 0 ? info.theirCount : info.ourCount) - 1); }
            if (dx) c.col = std::clamp(c.col + dx, 0, 1);
        }
        else
        {
            if (dx) c.row = std::clamp(c.row + dx, 0, 1);
            if (dy)
            {
                const int count = c.row == 0 ? int(info.theirCount) : int(info.ourCount);
                if (c.col + dy >= count) { c.col = c.row == 0 ? 0 : 1; c.row = 2; }   // under the last: the buttons
                else c.col = std::max(0, c.col + dy);
            }
        }
    }
    // (no Pokemon there: stay)
    if (c.row == 0 && c.col >= int(info.theirCount)) return;
    if (c.row == 1 && c.col >= int(info.ourCount)) return;
    if (c.row != cur.row || c.col != cur.col) { cur = c; ver++; }
}

void TeamPreview::activate()
{
    if (!padShown) { padShown = true; ver++; return; }
    if (cur.row == 0) act(HitTheirs + cur.col);
    else if (cur.row == 1) act(HitOurs + cur.col);
    else act(cur.col == 0 ? HitAuto : HitConfirm);
}

void TeamPreview::pad(u32 mask)
{
    const u32 BtnA = 1 << 0, BtnB = 1 << 1, Start = 1 << 3, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7,
              BtnR = 1 << 8, BtnL = 1 << 9, BtnY = 1 << 11;
    const u32 pressed = ~mask & 0xFFF, edge = pressed & ~prevPressed;
    prevPressed = pressed;
    if (!shown()) return;
    // the D-pad: one step a press, held = again after 18 frames, then every 5
    const u32 dirs = pressed & (Right | Left | Up | Down);
    int dir = dirs & Right ? 1 : dirs & Left ? 2 : dirs & Up ? 3 : dirs & Down ? 4 : 0;
    bool step = false;
    if (!dir) repeatDir = 0;
    else if (dir != repeatDir || (edge & dirs)) { repeatDir = dir; repeatFrames = 18; step = true; }
    else if (--repeatFrames <= 0) { repeatFrames = 5; step = true; }
    if (step) move(dir == 1 ? 1 : dir == 2 ? -1 : 0, dir == 3 ? -1 : dir == 4 ? 1 : 0);
    if (edge & BtnA) activate();
    if (edge & BtnB) { if (popup >= 0) { popup = -1; ver++; } else undo(); }
    if (edge & BtnY) autoFill();
    if (edge & Start) confirm();
    if (edge & (BtnL | BtnR))
    {
        int row = edge & BtnL ? 0 : 1;
        int count = row == 0 ? int(info.theirCount) : int(info.ourCount);
        if (cur.row != row) { cur.row = row; cur.col = std::min(cur.row == 2 ? 0 : cur.col, std::max(0, count - 1)); }
        padShown = true;
        ver++;
    }
}

int TeamPreview::hit(int x, int y) const
{
    const QPointF pt(x, y);
    for (int i = 0; i < int(info.theirCount); i++) if (theirRects[i].contains(pt)) return HitTheirs + i;
    for (int i = 0; i < int(info.ourCount); i++) if (ourRects[i].contains(pt)) return HitOurs + i;
    for (int k = 0; k < 4; k++) if (slotRects[k].contains(pt)) return HitSlot + k;
    if (autoRect.contains(pt)) return HitAuto;
    if (confirmRect.contains(pt)) return HitConfirm;
    // a fingertip just off a card or button (2026-12-01, the phone): the nearest within the slop
    const qreal slop = PhoneLayoutTP() ? 22 : 6;
    int best = HitNone;
    qreal bestD = slop;
    auto tryRect = [&](const QRectF& r, int id) {
        if (r.isEmpty()) return;
        const qreal dx = std::max({r.left() - pt.x(), 0.0, pt.x() - r.right()}), dy = std::max({r.top() - pt.y(), 0.0, pt.y() - r.bottom()});
        const qreal d = std::hypot(dx, dy);
        if (d <= bestD) { best = id; bestD = d; }
    };
    for (int i = 0; i < int(info.theirCount); i++) tryRect(theirRects[i], HitTheirs + i);
    for (int i = 0; i < int(info.ourCount); i++) tryRect(ourRects[i], HitOurs + i);
    for (int k = 0; k < 4; k++) tryRect(slotRects[k], HitSlot + k);
    tryRect(autoRect, HitAuto);
    tryRect(confirmRect, HitConfirm);
    return best;
}

void TeamPreview::act(int t)
{
    if (t >= HitTheirs && t < HitTheirs + 6) { popup = popup == t - HitTheirs ? -1 : t - HitTheirs; ver++; return; }
    if (popup >= 0) { popup = -1; ver++; }
    if (t >= HitOurs && t < HitOurs + 6) toggle(t - HitOurs);
    else if (t >= HitSlot && t < HitSlot + 4) { int k = t - HitSlot; if (k < int(picks.size())) toggle(picks[k]); }
    else if (t == HitAuto) autoFill();
    else if (t == HitConfirm) confirm();
}

void TeamPreview::press(int x, int y)
{
    pressTarget = hit(x, y);
}

void TeamPreview::lift(int x, int y)
{
    const int t = x < 0 || y < 0 ? HitNone - 1 : hit(x, y);   // (a lost touch acts on nothing)
    const int pressed = pressTarget;
    pressTarget = HitNone;
    if (t == HitNone - 1 || t != pressed) return;
    if (t == HitNone) { if (popup >= 0) { popup = -1; ver++; } return; }   // nothing there: never Confirm
    // a touch: the cursor follows what was touched, its highlight hides until the controller's back
    if (padShown) { padShown = false; ver++; }
    act(t);
}

bool TeamPreview::typeKey(const QString&, int qtKey)
{
    if (!shown()) return false;
    if (qtKey >= Qt::Key_1 && qtKey <= Qt::Key_6) { toggle(qtKey - Qt::Key_1); return true; }
    if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) { confirm(); return true; }
    if (qtKey == Qt::Key_Backspace) { undo(); return true; }
    return false;
}

// ---- names and pictures ----

QString TeamPreview::speciesName(unsigned sp) const
{
    auto it = species.find(int(sp));
    return it != species.end() ? QString::fromStdString(it->second) : QString("#%1").arg(sp);
}

QString TeamPreview::ourName(int i) const
{
    const auto& m = info.ours[i];
    if (m.nick[0])
    {
        int n = 0;
        while (n < 10 && m.nick[n]) n++;
        return QString::fromUtf16(reinterpret_cast<const char16_t*>(m.nick), n);
    }
    return speciesName(m.species);
}

QString TeamPreview::title() const
{
    if (!info.title.isEmpty()) return info.title;   // a VS battle: the other player's name
    auto it = trainers.find(int(info.trainer));
    if (it == trainers.end()) return "Team preview";
    return QString::fromStdString(it->second.first + " " + it->second.second);
}

QString TeamPreview::subtitle() const
{
    const QString lead = leads() == 1 ? "the first one leads" : "the first two lead";
    if (int(info.pick) >= int(info.ourCount))
        return QString("You bring all %1 · %2").arg(info.ourCount).arg(lead);
    return QString("Pick %1 of your %2 · %3").arg(info.pick).arg(info.ourCount).arg(lead);
}

// PC icons: build/icons/<species>.png (32 x 64, two frames; forms use their species' icon, as
// everywhere in the panel), the top frame drawn
const QImage& TeamPreview::icon(unsigned sp)
{
    auto it = icons.find(sp);
    if (it == icons.end()) it = icons.emplace(sp, QImage(QString::fromStdString(iconDir + "/" + std::to_string(sp) + ".png"))).first;
    return it->second;
}
const QImage& TeamPreview::itemIcon(unsigned item)
{
    auto it = itemIcons.find(item);
    if (it == itemIcons.end()) it = itemIcons.emplace(item, QImage(QString::fromStdString(itemIconDir + "/" + std::to_string(item) + ".png"))).first;
    return it->second;
}
const QImage& TeamPreview::typeIcon(int t)
{
    auto it = typeIcons.find(t);
    if (it == typeIcons.end()) it = typeIcons.emplace(t, QImage(QString::fromStdString(typeIconDir + "/type_" + std::to_string(t) + ".png"))).first;
    return it->second;
}

// ---- painting ----

namespace
{
// a canvas rectangle in window pixels
struct Canvas
{
    QPointF o; qreal s = 1;
    QRectF r(qreal x, qreal y, qreal w, qreal h) const { return QRectF(o.x() + x * s, o.y() + y * s, w * s, h * s); }
};

// the pixel font at `px` canvas units, with the panels' faint shadow
void Text(QPainter& p, const QRectF& r, int flags, const QString& s, qreal px, qreal scale, const QColor& c, bool elide = true)
{
    QFont f = p.font();
    SetGameFont(f, std::max(6, int(px * scale + 0.5)));
    p.setFont(f);
    QString t = elide && !(flags & Qt::TextWordWrap) ? QFontMetrics(f).elidedText(s, Qt::ElideRight, int(r.width())) : s;
    const qreal sh = std::max<qreal>(1, scale * 0.8);
    p.setPen(QColor(0, 0, 0, 150));
    p.drawText(r.translated(sh, sh), flags, t);
    p.setPen(c);
    p.drawText(r, flags, t);
}

// ♂ / ♀ in the system font (the pixel font has neither), blue / pink like the game's
void Gender(QPainter& p, const QRectF& r, unsigned g, qreal px, qreal scale)
{
    if (g > 1) return;
    QFont f;
    f.setPixelSize(std::max(6, int(px * scale + 0.5)));
    f.setBold(true);
    p.setFont(f);
    p.setPen(g == 0 ? Duo::Blue : Duo::Pink);
    p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, g == 0 ? QString::fromUtf8("♂") : QString::fromUtf8("♀"));
}

void Pixels(QPainter& p, const QRectF& dst, const QImage& img, const QRect& src)
{
    if (img.isNull()) return;
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(dst, img, src);
    p.restore();
}

// the order badge: a round tag with the number, lead colour for the leads
void Badge(QPainter& p, QPointF c, qreal rad, int n, bool lead, qreal scale)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(Duo::Edge, std::max<qreal>(1.5, rad * 0.18)));
    p.setBrush(lead ? LeadCol : PickCol);
    p.drawEllipse(c, rad, rad);
    p.restore();
    QFont f = p.font();
    SetGameFont(f, std::max(6, int(rad * 1.5)));
    p.setFont(f);
    p.setPen(Duo::Edge);
    p.drawText(QRectF(c.x() - rad, c.y() - rad, rad * 2, rad * 2), Qt::AlignCenter, QString::number(n));
    (void)scale;
}

void Pill(QPainter& p, const QRectF& r, const QString& s, const QColor& col, qreal scale)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(col);
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p.restore();
    QFont f = p.font();
    SetGameFont(f, std::max(6, int(r.height() * 0.85)));
    p.setFont(f);
    p.setPen(Duo::Edge);
    p.drawText(r, Qt::AlignCenter, s);
    (void)scale;
}
}

void TeamPreview::paintTheirCard(QPainter& p, int i, const QRectF& r)
{
    const auto& m = info.theirs[i];
    const qreal s = scale;
    GameButton(p, r.toRect(), Duo::Pink, 8 * s, true);
    const QImage& ic = icon(m.species);
    const bool tall = r.height() > r.width() * 0.6 && !upright;   // sideways: icon on top, text under it
    QString lv = QString("Lv. %1").arg(m.level);
    if (tall)
    {
        Pixels(p, QRectF(r.center().x() - 16 * s, r.y() + 2 * s, 32 * s, 32 * s), ic, QRect(0, 0, 32, 32));
        Text(p, QRectF(r.x() + 3 * s, r.y() + 33 * s, r.width() - 6 * s, 13 * s), Qt::AlignCenter, speciesName(m.species), 11, s, Duo::Text);
        QFont f = p.font();
        SetGameFont(f, std::max(6, int(10 * s + 0.5)));
        const qreal lw = QFontMetrics(f).horizontalAdvance(lv) + (m.gender <= 1 ? 11 * s : 0);
        const qreal lx = r.center().x() - lw / 2;
        Text(p, QRectF(lx, r.y() + 46 * s, lw, 12 * s), Qt::AlignLeft | Qt::AlignVCenter, lv, 10, s, Duo::Dim, false);
        Gender(p, QRectF(lx + lw - 10 * s, r.y() + 46 * s, 12 * s, 12 * s), m.gender, 10, s);
    }
    else
    {
        Pixels(p, QRectF(r.x() + 4 * s, r.center().y() - 18 * s, 32 * s, 32 * s), ic, QRect(0, 0, 32, 32));
        Text(p, QRectF(r.x() + 40 * s, r.center().y() - 16 * s, r.width() - 44 * s, 14 * s), Qt::AlignLeft | Qt::AlignVCenter, speciesName(m.species), 11, s, Duo::Text);
        Text(p, QRectF(r.x() + 40 * s, r.center().y(), 44 * s, 12 * s), Qt::AlignLeft | Qt::AlignVCenter, lv, 10, s, Duo::Dim, false);
        Gender(p, QRectF(r.x() + 84 * s, r.center().y(), 12 * s, 12 * s), m.gender, 10, s);
    }
    if (popup == i) DuoHighlight(p, r.adjusted(-2 * s, -2 * s, 2 * s, 2 * s), 9 * s, std::max<qreal>(2, 2 * s));
}

void TeamPreview::paintOurCard(QPainter& p, int i, const QRectF& r)
{
    const auto& m = info.ours[i];
    const qreal s = scale;
    auto it = std::find(picks.begin(), picks.end(), i);
    const int order = it == picks.end() ? -1 : int(it - picks.begin());
    const bool lead = order >= 0 && order < leads();
    const bool full = int(picks.size()) >= need();
    const bool fainted = m.maxHP && !m.hp;
    p.save();
    if (order < 0 && (full || sent)) p.setOpacity(0.5);   // can't be picked now: shown dimmer
    GameButton(p, r.toRect(), order < 0 ? Duo::Dim : lead ? LeadCol : PickCol, 8 * s, true);
    const QImage& ic = icon(m.species);
    const QString lv = QString("Lv. %1").arg(m.level);
    const float frac = m.maxHP ? std::clamp(float(m.hp) / m.maxHP, 0.f, 1.f) : 1.f;
    const QString hpText = fainted ? QString("Fainted") : QString("%1/%2").arg(m.hp).arg(m.maxHP);
    auto it2 = speciesTypes.find(int(m.species));
    const QString itemName = m.item ? (items.count(int(m.item)) ? QString::fromStdString(items[int(m.item)]) : QString("#%1").arg(m.item)) : QString("No item");
    auto types = [&](qreal x, qreal y) {
        if (it2 == speciesTypes.end()) return;
        Pixels(p, QRectF(x, y, 32 * s, 16 * s), typeIcon(it2->second.first), QRect(0, 0, 32, 16));
        if (it2->second.second != it2->second.first)
            Pixels(p, QRectF(x + 36 * s, y, 32 * s, 16 * s), typeIcon(it2->second.second), QRect(0, 0, 32, 16));
    };
    if (!upright)
    {
        Pixels(p, QRectF(r.center().x() - 16 * s, r.y() + 5 * s, 32 * s, 32 * s), ic, QRect(0, 0, 32, 32));
        Text(p, QRectF(r.x() + 3 * s, r.y() + 38 * s, r.width() - 6 * s, 14 * s), Qt::AlignCenter, ourName(i), 11, s, Duo::Text);
        QFont f = p.font();
        SetGameFont(f, std::max(6, int(10 * s + 0.5)));
        const qreal lw = QFontMetrics(f).horizontalAdvance(lv) + (m.gender <= 1 ? 11 * s : 0);
        const qreal lx = r.center().x() - lw / 2;
        Text(p, QRectF(lx, r.y() + 52 * s, lw, 12 * s), Qt::AlignLeft | Qt::AlignVCenter, lv, 10, s, Duo::Dim, false);
        Gender(p, QRectF(lx + lw - 10 * s, r.y() + 52 * s, 12 * s, 12 * s), m.gender, 10, s);
        if (m.item) Pixels(p, QRectF(r.x() + 4 * s, r.y() + 66 * s, 16 * s, 16 * s), itemIcon(m.item), QRect(0, 0, 32, 32));
        Text(p, QRectF(r.x() + (m.item ? 21 : 4) * s, r.y() + 66 * s, r.width() - (m.item ? 24 : 8) * s, 16 * s),
             m.item ? Qt::AlignLeft | Qt::AlignVCenter : Qt::AlignCenter, itemName, 9, s, m.item ? Duo::Text : Duo::Dim);
        HPBar(p, QRectF(r.x() + 6 * s, r.y() + 86 * s, r.width() - 12 * s, 8 * s).toRect(), frac);
        Text(p, QRectF(r.x() + 3 * s, r.y() + 95 * s, r.width() - 6 * s, 11 * s), Qt::AlignCenter, hpText, 9, s, fainted ? Duo::Pink : Duo::Dim);
        types(r.center().x() - (it2 != speciesTypes.end() && it2->second.second != it2->second.first ? 34 : 16) * s, r.y() + 108 * s);
        if (order >= 0)
        {
            Badge(p, QPointF(r.right() - 13 * s, r.y() + 13 * s), 10 * s, order + 1, lead, s);
            if (lead) Pill(p, QRectF(r.x() + 5 * s, r.y() + 6 * s, 28 * s, 11 * s), "LEAD", LeadCol, s);
        }
    }
    else
    {
        Pixels(p, QRectF(r.x() + 6 * s, r.y() + 8 * s, 32 * s, 32 * s), ic, QRect(0, 0, 32, 32));
        Text(p, QRectF(r.x() + 44 * s, r.y() + 6 * s, r.width() - 72 * s, 14 * s), Qt::AlignLeft | Qt::AlignVCenter, ourName(i), 12, s, Duo::Text);
        Text(p, QRectF(r.x() + 44 * s, r.y() + 21 * s, 44 * s, 12 * s), Qt::AlignLeft | Qt::AlignVCenter, lv, 10, s, Duo::Dim, false);
        Gender(p, QRectF(r.x() + 88 * s, r.y() + 21 * s, 12 * s, 12 * s), m.gender, 10, s);
        if (m.item) Pixels(p, QRectF(r.x() + 44 * s, r.y() + 35 * s, 16 * s, 16 * s), itemIcon(m.item), QRect(0, 0, 32, 32));
        Text(p, QRectF(r.x() + (m.item ? 62 : 44) * s, r.y() + 35 * s, r.width() - (m.item ? 66 : 48) * s, 16 * s),
             Qt::AlignLeft | Qt::AlignVCenter, itemName, 9, s, m.item ? Duo::Text : Duo::Dim);
        HPBar(p, QRectF(r.x() + 44 * s, r.y() + 55 * s, r.width() - 52 * s, 8 * s).toRect(), frac);
        Text(p, QRectF(r.x() + 44 * s, r.y() + 67 * s, 70 * s, 14 * s), Qt::AlignLeft | Qt::AlignVCenter, hpText, 9, s, fainted ? Duo::Pink : Duo::Dim);
        types(r.right() - 74 * s, r.y() + 66 * s);
        if (order >= 0)
        {
            Badge(p, QPointF(r.right() - 15 * s, r.y() + 15 * s), 11 * s, order + 1, lead, s);
            if (lead) Pill(p, QRectF(r.x() + 6 * s, r.y() + 46 * s, 32 * s, 11 * s), "LEAD", LeadCol, s);
        }
    }
    p.restore();
}

void TeamPreview::paintSlot(QPainter& p, int k, const QRectF& r)
{
    const qreal s = scale;
    const bool lead = k < leads();
    if (k >= int(picks.size()))
    {
        // empty: a dashed outline and the number
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(lead ? LeadCol.darker(160) : Duo::Line, std::max<qreal>(1.5, 1.5 * s), Qt::DashLine));
        p.setBrush(QColor(Duo::Card.red(), Duo::Card.green(), Duo::Card.blue(), 160));
        p.drawRoundedRect(r, 7 * s, 7 * s);
        p.restore();
        Text(p, r, Qt::AlignCenter, lead ? QString("%1 · lead").arg(k + 1) : QString::number(k + 1), 10, s, Duo::Dim, false);
        return;
    }
    const auto& m = info.ours[picks[k]];
    GameButton(p, r.toRect(), lead ? LeadCol : PickCol, 7 * s, true);
    Text(p, QRectF(r.x() + 4 * s, r.y(), 14 * s, r.height()), Qt::AlignCenter, QString::number(k + 1), 14, s, lead ? LeadCol : PickCol, false);
    const qreal icon2 = std::min<qreal>(28, r.height() / s - 4);
    Pixels(p, QRectF(r.x() + 17 * s, r.center().y() - icon2 / 2 * s, icon2 * s, icon2 * s), icon(m.species), QRect(0, 0, 32, 32));
    Text(p, QRectF(r.x() + (19 + icon2) * s, r.y(), r.width() - (21 + icon2) * s, r.height()), Qt::AlignLeft | Qt::AlignVCenter, ourName(picks[k]), 9, s, Duo::Text);
}

void TeamPreview::paintTypesPopup(QPainter& p)
{
    if (popup < 0 || popup >= int(info.theirCount)) return;
    const qreal s = scale;
    const auto& m = info.theirs[popup];
    auto it = speciesTypes.find(int(m.species));
    QString names;
    int t1 = -1, t2 = -1;
    if (it != speciesTypes.end())
    {
        t1 = it->second.first; t2 = it->second.second == t1 ? -1 : it->second.second;
        names = QString::fromStdString(typeNames.count(t1) ? typeNames[t1] : "?");
        if (t2 >= 0) names += " / " + QString::fromStdString(typeNames.count(t2) ? typeNames[t2] : "?");
    }
    else names = "Types unknown";
    const QRectF c = theirRects[popup];
    // over the lower part of their card, clear of our row's badges
    const qreal w = 150 * s, h = 40 * s;
    qreal x = std::clamp(c.center().x() - w / 2, cardRect.x() + 4 * s, cardRect.right() - w - 4 * s);
    qreal y = upright ? c.y() + c.height() * 0.5 : c.bottom() - 22 * s;
    if (upright) x = c.right() - 30 * s;
    QRectF r(x, y, w, h);
    DuoCard(p, r, 8 * s, 250);
    Text(p, QRectF(r.x() + 8 * s, r.y() + 5 * s, r.width() - 16 * s, 14 * s), Qt::AlignLeft | Qt::AlignVCenter,
         speciesName(m.species) + " · " + names, 10, s, Duo::Text);
    if (t1 >= 0) Pixels(p, QRectF(r.x() + 8 * s, r.y() + 20 * s, 32 * s, 16 * s), typeIcon(t1), QRect(0, 0, 32, 16));
    if (t2 >= 0) Pixels(p, QRectF(r.x() + 44 * s, r.y() + 20 * s, 32 * s, 16 * s), typeIcon(t2), QRect(0, 0, 32, 16));
}

void TeamPreview::paint(QPainter& p, int winW, int winH, bool keepRects)
{
    if (!shown()) return;
    if (keepRects) { paintScreen(p, winW, winH); return; }
    // (the layout of this picture is drawn, then the window's tap areas are put back)
    QRectF t[6], o[6], sl[4], a = autoRect, c = confirmRect, cr = cardRect;
    std::copy(theirRects, theirRects + 6, t); std::copy(ourRects, ourRects + 6, o); std::copy(slotRects, slotRects + 4, sl);
    const qreal sc = scale; const bool up = upright;
    paintScreen(p, winW, winH);
    std::copy(t, t + 6, theirRects); std::copy(o, o + 6, ourRects); std::copy(sl, sl + 4, slotRects);
    autoRect = a; confirmRect = c; cardRect = cr; scale = sc; upright = up;
}

void TeamPreview::paintScreen(QPainter& p, int winW, int winH)
{
    p.save();
    p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);   // over the battle's black opening
    // a phone: clear of the camera cutout (the on-screen controls are hidden meanwhile)
    const QRectF area = PhoneLayoutTP() ? TouchControls::FullArea(winW, winH) : QRectF(0, 0, winW, winH);
    upright = area.height() > area.width();
    const qreal vw = upright ? UpW : LandW, vh = upright ? UpH : LandH;
    Canvas cv;
    cv.s = std::min(area.width() / vw, area.height() / vh);
    cv.o = QPointF(area.x() + (area.width() - vw * cv.s) / 2, area.y() + (area.height() - vh * cv.s) / 2);
    const qreal s = scale = cv.s;
    p.setRenderHint(QPainter::Antialiasing);

    cardRect = cv.r(8, 8, vw - 16, vh - 16);
    DuoCard(p, cardRect, 12 * s, 250);
    const int n = need();
    const QString hint = "D-pad · A pick · B undo · Y auto · START go";
    if (!upright)
    {
        Text(p, cv.r(24, 15, 380, 22), Qt::AlignLeft | Qt::AlignVCenter, title(), 20, s, Duo::Text);
        Text(p, cv.r(24, 39, 320, 14), Qt::AlignLeft | Qt::AlignVCenter, subtitle(), 12, s, Duo::Pastel);
        Text(p, cv.r(340, 40, 276, 14), Qt::AlignRight | Qt::AlignVCenter, hint, 9, s, Duo::Dim);
        Text(p, cv.r(24, 58, 200, 12), Qt::AlignLeft | Qt::AlignVCenter, "THEIR TEAM", 10, s, Duo::Pink);
        Text(p, cv.r(24, 142, 200, 12), Qt::AlignLeft | Qt::AlignVCenter, "YOUR TEAM", 10, s, Duo::Blue);
        Text(p, cv.r(416, 142, 200, 12), Qt::AlignRight | Qt::AlignVCenter, QString("Picked %1 / %2").arg(picks.size()).arg(n), 10, s, Duo::Dim);
        for (int i = 0; i < 6; i++)
        {
            theirRects[i] = i < int(info.theirCount) ? cv.r(24 + i * 100, 72, 92, 62) : QRectF();
            ourRects[i] = i < int(info.ourCount) ? cv.r(24 + i * 100, 156, 92, 128) : QRectF();
        }
        for (int k = 0; k < 4; k++) slotRects[k] = k < n ? cv.r(24 + k * 90, 294, 84, 44) : QRectF();
        autoRect = cv.r(400, 296, 96, 40);
        confirmRect = cv.r(504, 296, 112, 40);
    }
    else
    {
        Text(p, cv.r(20, 18, 320, 22), Qt::AlignLeft | Qt::AlignVCenter, title(), 20, s, Duo::Text);
        Text(p, cv.r(20, 42, 320, 14), Qt::AlignLeft | Qt::AlignVCenter, subtitle(), 12, s, Duo::Pastel);
        Text(p, cv.r(20, 58, 320, 12), Qt::AlignLeft | Qt::AlignVCenter, hint, 9, s, Duo::Dim);
        Text(p, cv.r(20, 78, 112, 12), Qt::AlignLeft | Qt::AlignVCenter, "THEIRS", 10, s, Duo::Pink);
        Text(p, cv.r(140, 78, 100, 12), Qt::AlignLeft | Qt::AlignVCenter, "YOURS", 10, s, Duo::Blue);
        Text(p, cv.r(240, 78, 100, 12), Qt::AlignRight | Qt::AlignVCenter, QString("Picked %1 / %2").arg(picks.size()).arg(n), 10, s, Duo::Dim);
        for (int i = 0; i < 6; i++)
        {
            theirRects[i] = i < int(info.theirCount) ? cv.r(20, 94 + i * 96, 112, 90) : QRectF();
            ourRects[i] = i < int(info.ourCount) ? cv.r(140, 94 + i * 96, 200, 90) : QRectF();
        }
        for (int k = 0; k < 4; k++) slotRects[k] = k < n ? cv.r(20 + k * 81, 672, 76, 36) : QRectF();
        autoRect = cv.r(20, 714, 120, 34);
        confirmRect = cv.r(148, 714, 191, 34);
    }
    for (int i = 0; i < int(info.theirCount); i++) paintTheirCard(p, i, theirRects[i]);
    for (int i = 0; i < int(info.ourCount); i++) paintOurCard(p, i, ourRects[i]);
    for (int k = 0; k < n && k < 4; k++) paintSlot(p, k, slotRects[k]);
    for (int k = n; k < 4; k++) slotRects[k] = QRectF();

    const bool complete = int(picks.size()) == n;
    GameButton(p, autoRect.toRect(), Duo::Blue, 8 * s, !sent && !complete);
    Text(p, autoRect, Qt::AlignCenter, "Auto", 13, s, !sent && !complete ? Duo::Text : Duo::Dim);
    GameButton(p, confirmRect.toRect(), Duo::Green, 8 * s, complete && !sent);
    Text(p, confirmRect, Qt::AlignCenter, sent ? "Starting…" : "Confirm", 14, s, complete && !sent ? Duo::Text : Duo::Dim);

    if (padShown && !sent)   // what the controller is on
    {
        QRectF h = cur.row == 0 ? theirRects[cur.col] : cur.row == 1 ? ourRects[cur.col] : cur.col == 0 ? autoRect : confirmRect;
        if (!h.isEmpty()) DuoHighlight(p, h.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 10 * s, std::max<qreal>(3, 3 * s));
    }
    paintTypesPopup(p);
    if (info.lastSend == 0 && !info.error.isEmpty())
        Text(p, QRectF(cardRect.x(), cardRect.bottom() - 16 * s, cardRect.width(), 14 * s), Qt::AlignCenter, "Not taken: " + info.error, 9, s, Duo::Pink);
    p.restore();
}

QJsonObject TeamPreview::state() const
{
    QJsonObject o;
    o["shown"] = shown();
    o["status"] = info.status;
    o["pick"] = need();
    o["leads"] = leads();
    o["trainer"] = int(info.trainer);
    o["title"] = title();
    o["subtitle"] = subtitle();
    o["sent"] = sent;
    o["last_send"] = info.lastSend;
    o["upright"] = upright;
    QJsonArray pk;
    for (int i : picks) pk.append(i);
    o["picks"] = pk;
    QJsonArray ours, theirs, slotArr;
    for (int i = 0; i < int(info.ourCount); i++)
    {
        const auto& m = info.ours[i];
        ours.append(QJsonObject{{"species", int(m.species)}, {"form", int(m.form)}, {"name", ourName(i)}, {"level", int(m.level)},
                                {"gender", int(m.gender)}, {"item", int(m.item)}, {"hp", int(m.hp)}, {"max_hp", int(m.maxHP)},
                                {"rect", RectJson(ourRects[i])}});
    }
    for (int i = 0; i < int(info.theirCount); i++)
    {
        const auto& m = info.theirs[i];
        theirs.append(QJsonObject{{"species", int(m.species)}, {"form", int(m.form)}, {"name", speciesName(m.species)},
                                  {"level", int(m.level)}, {"gender", int(m.gender)}, {"rect", RectJson(theirRects[i])}});
    }
    for (int k = 0; k < 4; k++) if (!slotRects[k].isEmpty()) slotArr.append(RectJson(slotRects[k]));
    o["ours"] = ours;
    o["theirs"] = theirs;
    o["slots"] = slotArr;
    o["auto"] = RectJson(autoRect);
    o["confirm"] = RectJson(confirmRect);
    o["confirm_enabled"] = int(picks.size()) == need() && !sent;
    o["popup"] = popup;
    o["cursor"] = QJsonObject{{"row", cur.row}, {"col", cur.col}, {"shown", padShown}};
    return o;
}
