/*
    Duotone: Pick four's team preview screen (see TeamPreview.h). GPL-3.0, like melonDS.
*/
#include "TeamPreview.h"

#include <QFontMetrics>
#include <QJsonArray>
#include <algorithm>
#include <cmath>

#include "GameData.h"
#include "NDS.h"
#include "PanelStyle.h"
#include "PickFourStyle.h"
#include "TeamPreviewLook.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace PickFourStyle;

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
}

void TeamPreview::load(const std::string& romDir)
{
    if (loaded || romDir.empty()) return;
    loaded = true;
    GameData::Open(romDir);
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

// the overworld model of a VS partner who hasn't said theirs yet: Nate
constexpr int OtherPlayer = 231;

bool TeamPreview::update(NDS* n, bool taught)
{
    nds = n;
    IronEngine::Preview now;
    IronEngine::TeamPreview(n, now);
    const bool was = shown();
    // a new screen: the picks start empty (the same battle's screen keeps them); the question
    // first when this save hasn't answered it and there are more than four to choose from
    if (now.status == 1 && !was)
    {
        info = now;
        reset();
        lesson.open(!taught && int(firstAble(6).size()) > need(),
                    PickLesson::Counts{leads(), need(), int(info.ourCount), int(info.theirCount)});
        if (UiLook::For(UiLook::Screen::Preview, PhoneLayoutTP()))
        {
            const int visitor = info.title.isEmpty() ? -1 : partnerModel ? partnerModel : OtherPlayer;   // (VS only)
            stage.open(stageCart, nds, stagePlayer, info.trainer, visitor, stageShaders, stageWorld);
        }
        ver++;
        return true;
    }
    if (now.status != 1)   // (the screen went: so did anything over it)
    {
        lesson.close();
        stage.close();
    }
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

bool TeamPreview::able(int i) const
{
    const auto& m = info.ours[i];
    return !m.egg && (m.hp || !m.maxHP);
}

std::vector<int> TeamPreview::firstAble(int n) const
{
    std::vector<int> out;
    for (int i = 0; i < int(info.ourCount) && int(out.size()) < n; i++)
        if (able(i)) out.push_back(i);
    return out;
}

void TeamPreview::toggle(int i)
{
    if (sent || i < 0 || i >= int(info.ourCount)) return;
    auto it = std::find(picks.begin(), picks.end(), i);
    if (it != picks.end()) picks.erase(it);   // the later ones move up
    else if (able(i) && int(picks.size()) < need()) picks.push_back(i);
    keepCursorOnAButton();
    ver++;
}

void TeamPreview::keepCursorOnAButton()
{
    if (cur.row == 2 && complete()) cur.col = 1;   // (Auto-pick is gone: Battle!)
}

std::vector<int> TeamPreview::shownPicks() const
{
    const int n = lesson.examplePicks();
    return n > 0 ? firstAble(n) : picks;
}

PickLesson::Spots TeamPreview::spots() const
{
    auto unite = [](const QRectF* rects, int count) {
        QRectF u;
        for (int i = 0; i < count; i++) if (!rects[i].isEmpty()) u = u.isEmpty() ? rects[i] : u.united(rects[i]);
        return u;
    };
    QRectF example[6];   // the tutorial's picks, in order
    const std::vector<int> first = firstAble(need());
    for (size_t n = 0; n < first.size(); n++) example[n] = ourRects[first[n]];
    const int lead = std::min(leads(), int(first.size()));
    PickLesson::Spots sp;
    sp.screen = cardRect;
    sp.scale = scale;
    sp.theirs = unite(theirRects, int(info.theirCount));
    sp.ours = unite(ourRects, int(info.ourCount));
    sp.leads = unite(example, lead);
    sp.bench = unite(example + lead, int(first.size()) - lead);
    return sp;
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
    // the rest in party order
    for (int i : firstAble(6))
        if (int(picks.size()) < need() && std::find(picks.begin(), picks.end(), i) == picks.end()) picks.push_back(i);
    keepCursorOnAButton();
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
    lesson.close();   // (not an answer: the save's question stays unanswered)
    picks.clear();
    for (int i : list)
    {
        if (i < 0 || i >= int(info.ourCount)) return QString("no Pokemon at place %1").arg(i);
        if (!able(i)) return QString("place %1 can't battle").arg(i);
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
    if (c.row == 2 && c.col == 0 && complete()) c.col = 1;   // (no Auto-pick once four are picked)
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
    if (!shown() || !stage.settled()) return;   // (its window is still on its way)
    if (lesson.up()) { lesson.pad(edge); repeatDir = 0; return; }   // (the question / tutorial: all its own)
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
    if (!stage.settled()) return HitNone;
    const QPointF pt(x, y);
    for (int i = 0; i < int(info.theirCount); i++) if (theirRects[i].contains(pt)) return HitTheirs + i;
    for (int i = 0; i < int(info.ourCount); i++) if (ourRects[i].contains(pt)) return HitOurs + i;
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
    tryRect(autoRect, HitAuto);
    tryRect(confirmRect, HitConfirm);
    return best;
}

void TeamPreview::act(int t)
{
    if (t >= HitTheirs && t < HitTheirs + 6)
    {
        const int i = t - HitTheirs;
        popup = popup == i || info.theirs[i].egg ? -1 : i;   // (an Egg's types are a secret)
        ver++;
        return;
    }
    if (popup >= 0) { popup = -1; ver++; }
    if (t >= HitOurs && t < HitOurs + 6) toggle(t - HitOurs);
    else if (t == HitAuto) autoFill();
    else if (t == HitConfirm) confirm();
}

void TeamPreview::press(int x, int y)
{
    if (lesson.up() && stage.settled()) { lesson.press(x, y); pressTarget = HitLesson; return; }
    pressTarget = hit(x, y);
}

void TeamPreview::lift(int x, int y)
{
    if (lesson.up() || pressTarget == HitLesson)
    {
        // (a touch that began on the question / tutorial ends there, even if it closed meanwhile)
        pressTarget = HitNone;
        lesson.lift(x, y);
        return;
    }
    const int t = x < 0 || y < 0 ? HitLost : hit(x, y);
    const int pressed = pressTarget;
    pressTarget = HitNone;
    if (t == HitLost || t != pressed) return;
    if (t == HitNone) { if (popup >= 0) { popup = -1; ver++; } return; }   // nothing there: never Confirm
    // a touch: the cursor follows what was touched, its highlight hides until the controller's back
    if (padShown) { padShown = false; ver++; }
    act(t);
}

bool TeamPreview::typeKey(const QString&, int qtKey)
{
    if (!shown() || !stage.settled()) return false;
    if (lesson.up()) return lesson.typeKey(qtKey);
    if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) { confirm(); return true; }
    return false;
}

bool TeamPreview::numberKey(int digit)
{
    if (!shown() || !stage.settled() || lesson.up() || digit > 6) return false;
    if (digit > 0) toggle(digit - 1);
    else undo();
    return true;
}

// ---- names and pictures ----

QString TeamPreview::speciesName(unsigned sp) const
{
    const QString n = GameData::SpeciesName(int(sp));
    return n.isEmpty() ? QString("#%1").arg(sp) : n;
}

QString TeamPreview::ourName(int i) const
{
    const auto& m = info.ours[i];
    if (m.egg) return "Egg";
    if (m.nick[0]) return GameData::Name(m.nick, 10);
    return speciesName(m.species);
}

QString TeamPreview::title() const
{
    if (!info.title.isEmpty()) return info.title;   // a VS battle: the other player's name
    const QString cls = GameData::Text(DUO_TEXT_TRAINER_CLASS, int(info.trainer)), name = GameData::Text(DUO_TEXT_TRAINER_NAME, int(info.trainer));
    if (cls.isEmpty() && name.isEmpty()) return "Team preview";
    return cls + " " + name;
}

QString TeamPreview::headline() const
{
    return QString("Pick %1 to battle").arg(need());
}

QString TeamPreview::buttonText() const
{
    if (sent) return QString::fromUtf8("Starting…");
    if (complete()) return "Battle!";
    return QString("Pick %1 more").arg(need() - int(picks.size()));
}

// PC icons (32 x 64, two frames; forms use their species' icon, as everywhere in the panel), the
// top frame drawn
QImage TeamPreview::icon(unsigned sp) { return GameData::MonIconSheet(int(sp)); }
QImage TeamPreview::itemIcon(unsigned item) { return GameData::ItemIcon(int(item)); }
QImage TeamPreview::typeIcon(int t) { return GameData::TypeIcon(t); }
bool TeamPreview::typesOf(unsigned sp, int& t1, int& t2)
{
    DuoSpeciesFacts f;
    if (sp > 0xFFFF || !duo_data_species(u16(sp), &f)) return false;
    t1 = f.types[0];
    t2 = f.types[1];
    return true;
}
QString TeamPreview::typeName(int t)
{
    const QString n = GameData::TypeName(t);
    return !n.isEmpty() ? n : t == 17 ? QString("Fairy") : QString("?");   // (T lines list the game's 17)
}

// ---- painting ----

namespace
{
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

// an Egg's card: its picture and "Egg", marked as a fainted one is
void EggCard(QPainter& p, const QRectF& r, const QImage& icon, bool upright, qreal s)
{
    p.save();
    p.setOpacity(0.5);
    GameButton(p, r.toRect(), Duo::Dim, 8 * s, true);
    p.restore();
    const QRectF at = upright ? QRectF(r.x() + 6 * s, r.center().y() - 18 * s, 32 * s, 32 * s) : QRectF(r.center().x() - 16 * s, r.y() + 5 * s, 32 * s, 32 * s);
    Pixels(p, at, icon, QRect(0, 0, 32, 32));
    const QRectF word = upright ? QRectF(at.right() + 6 * s, at.y(), 60 * s, at.height()) : QRectF(r.x(), at.bottom(), r.width(), 14 * s);
    Text(p, word, (upright ? Qt::AlignLeft : Qt::AlignHCenter) | Qt::AlignVCenter, "Egg", 11, s, Duo::Pink);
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

}

void TeamPreview::paintTheirCard(QPainter& p, int i, const QRectF& r)
{
    const auto& m = info.theirs[i];
    const qreal s = scale;
    if (m.egg) { EggCard(p, r, icon(GameData::EggIcon(0)), upright, s); return; }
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

void TeamPreview::paintOurCard(QPainter& p, int i, const QRectF& r, const std::vector<int>& shown)
{
    const auto& m = info.ours[i];
    const qreal s = scale;
    if (m.egg) { EggCard(p, r, icon(GameData::EggIcon(0)), upright, s); return; }
    auto it = std::find(shown.begin(), shown.end(), i);
    const int order = it == shown.end() ? -1 : int(it - shown.begin());
    const bool lead = order >= 0 && order < leads();
    const bool full = int(shown.size()) >= need();
    const bool fainted = m.maxHP && !m.hp;
    p.save();
    if (order < 0 && (full || sent)) p.setOpacity(0.5);   // can't be picked now: shown dimmer
    GameButton(p, r.toRect(), order < 0 ? Duo::Dim : lead ? LeadCol : PickCol, 8 * s, true);
    const QImage& ic = icon(m.species);
    const QString lv = QString("Lv. %1").arg(m.level);
    const float frac = m.maxHP ? std::clamp(float(m.hp) / m.maxHP, 0.f, 1.f) : 1.f;
    const QString hpText = fainted ? QString("Fainted") : QString("%1/%2").arg(m.hp).arg(m.maxHP);
    int ty1 = 0, ty2 = 0;
    const bool typed = typesOf(m.species, ty1, ty2);
    const QString item = m.item ? GameData::ItemName(int(m.item)) : QString();
    const QString itemName = !m.item ? QString("No item") : item.isEmpty() ? QString("#%1").arg(m.item) : item;
    auto types = [&](qreal x, qreal y) {
        if (!typed) return;
        Pixels(p, QRectF(x, y, 32 * s, 16 * s), typeIcon(ty1), QRect(0, 0, 32, 16));
        if (ty2 != ty1)
            Pixels(p, QRectF(x + 36 * s, y, 32 * s, 16 * s), typeIcon(ty2), QRect(0, 0, 32, 16));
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
        types(r.center().x() - (typed && ty2 != ty1 ? 34 : 16) * s, r.y() + 108 * s);
        if (order >= 0)
        {
            Badge(p, QPointF(r.right() - 13 * s, r.y() + 13 * s), 10 * s, order + 1, lead, s);
            if (lead) Pill(p, QRectF(r.x() + 5 * s, r.y() + 6 * s, 28 * s, 11 * s), "LEAD", LeadCol);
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
            if (lead) Pill(p, QRectF(r.x() + 6 * s, r.y() + 46 * s, 32 * s, 11 * s), "LEAD", LeadCol);
        }
    }
    p.restore();
}

void TeamPreview::paintTypesPopup(QPainter& p)
{
    if (popup < 0 || popup >= int(info.theirCount)) return;
    const qreal s = scale;
    const auto& m = info.theirs[popup];
    QString names;
    int t1 = -1, t2 = -1;
    if (typesOf(m.species, t1, t2))
    {
        if (t2 == t1) t2 = -1;
        names = typeName(t1);
        if (t2 >= 0) names += " / " + typeName(t2);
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

void TeamPreview::paint(QPainter& p, int winW, int winH, bool keepRects, bool rosa)
{
    if (!shown()) return;
    if (keepRects)
    {
        paintScreen(p, winW, winH, true, rosa);
        return;
    }
    // (the layout of this picture is drawn, then the window's tap areas are put back)
    QRectF t[6], o[6], a = autoRect, c = confirmRect, cr = cardRect;
    std::copy(theirRects, theirRects + 6, t); std::copy(ourRects, ourRects + 6, o);
    const qreal sc = scale; const bool up = upright;
    paintScreen(p, winW, winH, false, rosa);
    std::copy(t, t + 6, theirRects); std::copy(o, o + 6, ourRects);
    autoRect = a; confirmRect = c; cardRect = cr; scale = sc; upright = up;
}

void TeamPreview::paintLook(QPainter& p, int winW, int winH, const RomArt& art, bool keepRects, bool rosa)
{
    using namespace TeamPreviewLook;
    const bool phone = PhoneLayoutTP();
    const QRectF whole(0, 0, winW, winH);
    View v;
    v.look = &LeaderStage::LookOf(info.trainer);
    v.theirTitle = !info.title.isEmpty();
    v.title = v.theirTitle ? title() : title().toUpper();
    v.headline = info.lastSend == 0 && !info.error.isEmpty() ? "Not taken: " + info.error : headline();
    v.away = stage.away();
    v.rosa = rosa;
    v.button = sent ? Button::Sent : complete() ? Button::Battle : Button::Counting;
    v.buttonText = buttonText();
    v.types = popup;
    if (padShown && !sent && !lesson.up()) v.cursor = cur.row == 0 ? cur.col : cur.row == 1 ? Ours + cur.col : cur.col == 0 ? AutoPick : Battle;
    const auto common = [](auto& m, const QString& name) {
        Mon out;
        if (m.egg)
        {
            out.egg = true;
            out.name = "Egg";
            out.icon = icon(GameData::EggIcon(0));
            return out;
        }
        out.species = int(m.species);
        out.level = int(m.level);
        out.gender = int(m.gender);
        out.name = name;
        out.icon = icon(m.species);
        int t1 = -1, t2 = -1;
        if (typesOf(m.species, t1, t2)) out.types = {typeIcon(t1), t2 == t1 ? QImage() : typeIcon(t2)};
        return out;
    };
    for (int i = 0; i < int(info.theirCount); i++) v.theirs.push_back(common(info.theirs[i], speciesName(info.theirs[i].species)));
    const std::vector<int> picked = shownPicks();
    for (int i = 0; i < int(info.ourCount); i++)
    {
        const auto& m = info.ours[i];
        Mon out = common(m, ourName(i));
        out.nicknamed = m.nick[0];
        out.item = m.egg ? QString() : m.item ? GameData::ItemName(int(m.item)) : QString("No item");
        out.held = m.item != 0;
        out.hp = int(m.hp);
        out.most = int(m.maxHP);
        const auto at = std::find(picked.begin(), picked.end(), i);
        out.order = at == picked.end() ? 0 : int(at - picked.begin()) + 1;
        out.lead = out.order && out.order <= leads();
        out.faded = (!out.order && (int(picked.size()) >= need() || sent)) || !able(i);
        v.ours.push_back(out);
    }

    p.save();
    UiPage page(p, phone ? TouchControls::PageRoom(winW, winH, Rows) : UiRoom(whole), art, rosa);   // (what can be tapped is hit()'s)
    const qreal dense = DeviceScale(p);
    const QImage place = stage.picture((QSizeF(winW, winH) * dense).toSize(), phone, keepRects);
    if (place.isNull()) Ground(page, v);
    else
    {
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        // (a picture of another size takes the window's: as much of it as has this shape)
        QSizeF part = whole.size().scaled(place.size(), Qt::KeepAspectRatio);
        p.drawImage(whole, place, QRectF(QPointF((place.width() - part.width()) / 2, (place.height() - part.height()) / 2), part));
    }
    Paint(page, art, v);

    const Layout l = LayoutOf(page);
    const auto at = [&](const QRect& r) { return page.toWindow(r, UiPage::Foot); };
    for (int i = 0; i < 6; i++)
    {
        theirRects[i] = i < int(info.theirCount) ? at(l.theirs[size_t(i)]) : QRectF();
        ourRects[i] = i < int(info.ourCount) ? at(l.ours[size_t(i)]) : QRectF();
    }
    autoRect = at(l.autoPick);
    confirmRect = at(l.battle);
    cardRect = at(l.window);
    scale = page.unit() * PixelCanvas::Wide / LandW;
    if (lesson.up() && stage.settled())
    {
        const PickLesson::Says w = lesson.says();
        const LessonButtons to = PaintLesson(page, art, v, {w.step, w.steps, w.title, w.body, w.left, w.right, w.small, w.focus});
        if (keepRects) lesson.placed(to.left, to.right, spots());
    }
    p.restore();
}

void TeamPreview::paintScreen(QPainter& p, int winW, int winH, bool keepRects, bool rosa)
{
    if (winW > winH)
        if (const RomArt* art = UiLook::For(UiLook::Screen::Preview, PhoneLayoutTP()))
        {
            upright = false;
            paintLook(p, winW, winH, *art, keepRects, rosa);
            return;
        }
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
    // Screen B (card 2el81a6e): the Leader's name small over the headline, the cards, Auto-pick
    // (until four are picked) bottom left and the one button bottom right. The picks show only as
    // the cards' badges: no subtitle, no count, no strip of slots, no controller hint.
    const bool done = complete();
    if (!upright)
    {
        Text(p, cv.r(24, 16, 400, 12), Qt::AlignLeft | Qt::AlignVCenter, title().toUpper(), 9, s, Duo::Dim);
        Text(p, cv.r(24, 28, 400, 24), Qt::AlignLeft | Qt::AlignVCenter, headline(), 20, s, Duo::Pastel);
        Text(p, cv.r(24, 58, 200, 12), Qt::AlignLeft | Qt::AlignVCenter, "THEIR TEAM", 10, s, Duo::Pink);
        Text(p, cv.r(24, 142, 200, 12), Qt::AlignLeft | Qt::AlignVCenter, "YOUR TEAM", 10, s, Duo::Blue);
        for (int i = 0; i < 6; i++)
        {
            theirRects[i] = i < int(info.theirCount) ? cv.r(24 + i * 100, 72, 92, 62) : QRectF();
            ourRects[i] = i < int(info.ourCount) ? cv.r(24 + i * 100, 156, 92, 128) : QRectF();
        }
        autoRect = cv.r(24, 294, 96, 44);   // (as tall as Battle!: a fingertip on a phone, tools/debug/phone_touch.py)
        confirmRect = cv.r(456, 294, 160, 44);
    }
    else
    {
        Text(p, cv.r(20, 18, 320, 12), Qt::AlignLeft | Qt::AlignVCenter, title().toUpper(), 9, s, Duo::Dim);
        Text(p, cv.r(20, 30, 320, 24), Qt::AlignLeft | Qt::AlignVCenter, headline(), 20, s, Duo::Pastel);
        Text(p, cv.r(20, 72, 112, 12), Qt::AlignLeft | Qt::AlignVCenter, "THEIRS", 10, s, Duo::Pink);
        Text(p, cv.r(140, 72, 100, 12), Qt::AlignLeft | Qt::AlignVCenter, "YOURS", 10, s, Duo::Blue);
        for (int i = 0; i < 6; i++)
        {
            theirRects[i] = i < int(info.theirCount) ? cv.r(20, 88 + i * 98, 112, 92) : QRectF();
            ourRects[i] = i < int(info.ourCount) ? cv.r(140, 88 + i * 98, 200, 92) : QRectF();
        }
        autoRect = cv.r(20, 700, 120, 40);
        confirmRect = cv.r(148, 696, 191, 48);
    }
    if (done || sent) autoRect = QRectF();   // (Auto-pick only until four are picked)
    const std::vector<int> shownNow = shownPicks();
    for (int i = 0; i < int(info.theirCount); i++) paintTheirCard(p, i, theirRects[i]);
    for (int i = 0; i < int(info.ourCount); i++) paintOurCard(p, i, ourRects[i], shownNow);

    if (!autoRect.isEmpty())
    {
        GameButton(p, autoRect.toRect(), Duo::Blue, 8 * s, true);
        Text(p, autoRect, Qt::AlignCenter, "Auto-pick", 11, s, Duo::Text);
    }
    // the one button: grey and not pressable while it counts ("Pick N more"), green Battle! at four
    GameButton(p, confirmRect.toRect(), done ? Duo::Green : Duo::Dim, 9 * s, done && !sent);
    Text(p, confirmRect, Qt::AlignCenter, buttonText(), done ? 16 : 13, s, done && !sent ? Duo::Text : Duo::Dim);

    if (padShown && !sent && !lesson.up())   // what the controller is on
    {
        QRectF h = cur.row == 0 ? theirRects[cur.col] : cur.row == 1 ? ourRects[cur.col] : cur.col == 0 ? autoRect : confirmRect;
        if (!h.isEmpty()) DuoHighlight(p, h.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 10 * s, std::max<qreal>(3, 3 * s));
    }
    paintTypesPopup(p);
    if (info.lastSend == 0 && !info.error.isEmpty())
        Text(p, QRectF(cardRect.x(), cardRect.bottom() - 16 * s, cardRect.width(), 14 * s), Qt::AlignCenter, "Not taken: " + info.error, 9, s, Duo::Pink);
    p.restore();
    lesson.paint(p, spots(), winW, winH, keepRects);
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
    o["headline"] = headline();
    o["button"] = buttonText();          // "Pick N more" / "Battle!" / "Starting…"
    o["sent"] = sent;
    o["last_send"] = info.lastSend;
    o["upright"] = upright;
    QJsonArray pk;
    for (int i : picks) pk.append(i);
    o["picks"] = pk;
    const std::vector<int> shown = shownPicks();   // the badges on the cards (the tutorial's example while it shows one)
    QJsonArray shownArr;
    for (int i : shown) shownArr.append(i);
    o["shown_picks"] = shownArr;
    QJsonArray ours, theirs;
    const bool full = int(shown.size()) >= need();
    for (int i = 0; i < int(info.ourCount); i++)
    {
        const auto& m = info.ours[i];
        const bool picked = std::find(shown.begin(), shown.end(), i) != shown.end();
        ours.append(QJsonObject{{"species", int(m.species)}, {"form", int(m.form)}, {"name", ourName(i)}, {"level", int(m.level)},
                                {"gender", int(m.gender)}, {"item", int(m.item)}, {"hp", int(m.hp)}, {"max_hp", int(m.maxHP)}, {"egg", m.egg}, {"able", able(i)},
                                {"faded", !picked && (full || sent)},   // the unpicked, once four are in
                                {"rect", RectJson(ourRects[i])}});
    }
    for (int i = 0; i < int(info.theirCount); i++)
    {
        const auto& m = info.theirs[i];
        theirs.append(QJsonObject{{"species", int(m.species)}, {"form", int(m.form)}, {"name", m.egg ? QString("Egg") : speciesName(m.species)}, {"egg", m.egg},
                                  {"level", int(m.level)}, {"gender", int(m.gender)}, {"rect", RectJson(theirRects[i])}});
    }
    o["ours"] = ours;
    o["theirs"] = theirs;
    o["auto"] = RectJson(autoRect);       // [0, 0, 0, 0] once four are picked (Auto-pick hidden)
    o["auto_shown"] = !autoRect.isEmpty();
    o["confirm"] = RectJson(confirmRect); // the one button (Pick N more / Battle!)
    o["confirm_enabled"] = complete() && !sent;
    o["popup"] = popup;
    o["cursor"] = QJsonObject{{"row", cur.row}, {"col", cur.col}, {"shown", padShown}};
    if (stage.moving()) o["stage"] = stage.state();   // the new look's (LeaderStage.h)
    o["lesson"] = lesson.state();         // Pick four's question and tutorial (PickLesson.h)
    return o;
}
