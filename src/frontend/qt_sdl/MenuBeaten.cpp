/*
    Duotone: "You've beaten Duotone - for now!" (GPL-3.0, same as melonDS). docs/MENUS.md
    "Beaten for now".

    The first release's story ends at Cheren's badge (the MVP). Once per save, when Cheren's
    battle has been won (trainer flag 0x5F0 + 156 / + 764) and the field has been free for a
    moment (his after-battle scene and the badge over), StoryPages::frame opens this page
    as a LOCAL screen (MenuScreens::openLocal(95): nothing of the game's behind it, the player
    stands still) and writes story variable 0x407A = 1 (src/events_vars.json) into the game's
    event work, so it is saved with the game and never shows again. The game itself goes on as
    in Black 2: nothing is locked after Cheren.

    The page: the map dimmed, a panel in the Duotone look with the player's colour (Nate blue /
    Rosa pink), confetti, slow light rays behind the Basic Badge, the logo, the headline, a few of
    the save's facts (play time, Pokemon caught, badges, the team's PC icons with levels), the
    "more is coming" line (NextReleaseLine: edit it there) and a big Keep exploring button (A,
    Start, B, Enter, Esc or a tap; ignored for the first second so a button mashed through
    Cheren's lines doesn't skip it).

    What it reads (RAM; GameData = the player state - 0x114, MenuBeatenSetPlayerState):
      GameData +0x134 the player's info (+0 name u16 x 8, +0x1D sex: 1 = Rosa), +0x194 -> the
      party (+4 count, +8 220-byte Pokemon), +0x2F0 -> the play time (u16 hours, u8 minutes, u8
      seconds), +0x1AC -> the event work: +0x1204 badge bits (the money / badges block: save
      0x21100 against the event work's 0x1FF00), +0x1500 + 8 the Pokedex's caught bits (84 bytes,
      as MenuRouteDex's readDex reads the game's arrays).

    Two looks: today's, painted here, and Black 2's own (UiLook's "beaten": BeatenLook.cpp has its paint) with
    0.3.0's words: the Champion's, for when the story opens the page after Iris.

    Threads: read() / pad() on the emulator thread, the rest on the GUI thread, all under the
    battle panel's mutex (MenuScreens.h).
*/
#include "MenuScreens.h"

#include <algorithm>
#include <cmath>
#include <map>

#include <QDateTime>
#include <QDir>
#include <QJsonArray>
#include <QPainterPath>
#include <QRadialGradient>

#include "NDS.h"
#include "NDSCart.h"
#include "BeatenLook.h"
#include "PanelStyle.h"
#include "GameData.h"
#include "PokeSprite.h"
#include "UiLook.h"

using namespace melonDS;
using namespace MenuStyle;
namespace Duo = PanelStyle::Duo;

namespace
{
// ---- the words (edit here) -------------------------------------------------------------------
const char* const HeadTop = "You've beaten Duotone";
const char* const HeadBottom = "for now!";
const char* const SubLine = "Cheren's Basic Badge is yours. That's the end of the story so far.";
// the lead (2026-12-03): "come back for the next release in a week": keep any date in this one line
const char* const NextReleaseLine = "That's all the story we have so far. The next release is coming in about a week, and your save carries over.";
const char* const ExploreLine = "Unova is still open: keep training, catching and exploring.";
const char* const ButtonText = "Keep exploring";
// the new look's: 0.3.0's words (approved by the lead)
const char* const ChampionTitle = "Champion of Unova!";
const char* const ChampionLine = "You beat Iris and the Elite Four. That's the end of the story so far.";
const char* const MoreLine = "There's more to come, and your save carries over.";
const int ChampionSprite = 155;   // Iris: the trainer picture of trainer 341's class, 193

const qint64 LockMs = 1000;   // input ignored this long after it opens
const qint64 FallMs = 100;    // a step of the new look's confetti
u32 g_playerState = 0;

qint64 NowMs() { return QDateTime::currentMSecsSinceEpoch(); }
QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
qreal Ease(qreal x) { x = std::clamp<qreal>(x, 0, 1); return 1 - std::pow(1 - x, 3); }
qreal EaseBack(qreal x)   // a little past 1, then back (the badge's pop)
{
    x = std::clamp<qreal>(x, 0, 1);
    const qreal c1 = 1.70158, c3 = c1 + 1;
    return 1 + c3 * std::pow(x - 1, 3) + c1 * std::pow(x - 1, 2);
}
// a fixed pseudo-random number in [0, 1) per (i, k): the confetti's paths never need state
qreal Hash(int i, int k)
{
    u32 h = u32(i) * 0x9E3779B1u ^ u32(k) * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return (h & 0xFFFFFF) / qreal(0x1000000);
}
}

void MenuBeatenSetPlayerState(u32 ps) { g_playerState = ps; }

class MenuBeaten : public Menu
{
public:
    struct Mon { int species = 0, level = 0; bool egg = false; };
    struct Data
    {
        QString name;
        bool rosa = false;
        int hours = 0, minutes = 0, badges = 0, caught = 0;
        std::vector<Mon> party;
    };

    bool read(const MenuReader& r) override
    {
        readChampion(r);
        const u32 ps = g_playerState;
        if (!MenuReader::ram(ps)) return true;   // (nothing new to read: keep what it showed)
        const u32 gd = ps - 0x114;
        Data d;
        const u32 info = gd + 0x134;
        d.name = r.name(info);
        d.rosa = r.rd8(info + 0x1D) == 1;
        if (const char* sx = getenv("IRON_PANEL_SEX")) d.rosa = std::atoi(sx) == 1;
        if (u32 pt = r.rd32(gd + 0x2F0); MenuReader::ram(pt)) { d.hours = r.rd16(pt); d.minutes = r.rd8(pt + 2); }
        if (u32 ew = r.rd32(gd + 0x1AC); MenuReader::ram(ew))
        {
            d.badges = __builtin_popcount(r.rd32(ew + 0x1204) & 0xFF);
            for (u32 b = 0; b < 84; b++) d.caught += __builtin_popcount(r.rd8(ew + 0x1500 + 8 + b));
        }
        if (u32 party = r.rd32(gd + 0x194); MenuReader::ram(party))
        {
            for (const DuoMon& g : GameData::Party(r.nds, party))
            {
                Mon m;
                if (g.species) { m.species = g.species; m.level = g.level; m.egg = g.egg; }
                d.party.push_back(m);
            }
        }
        data = d;
        return true;
    }

    void opened() override { openedAt = NowMs(); }

    bool ready() const { return NowMs() - openedAt >= LockMs; }

    void pad(MenuHost& h, const MenuPad& p) override
    {
        if ((p.a || p.b || p.start) && ready()) h.close();
    }

    bool animating() override { return true; }   // confetti, rays, the badge's shine

    void press(MenuHost&, QPointF at) override { targets.press(at); }
    void drag(MenuHost&, QPointF, QPointF to) override { targets.drag(to); }
    void lost(MenuHost&) override { targets.lost(); }

    void lift(MenuHost& h, QPointF from, QPointF to) override
    {
        targets.lift(to);
        // a tap anywhere once it's ready (the page has one answer: Keep exploring)
        (void)from;
        lifts++;
        liftAt = to;
        if (ready()) h.close();
    }

    bool key(MenuHost& h, int qtKey, const QString& text) override
    {
        (void)text;
        if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter || qtKey == Qt::Key_Escape || qtKey == Qt::Key_Space)
        {
            if (ready()) h.close();
            return true;
        }
        return false;
    }

    QJsonObject state() const override
    {
        const bool look = newPainted();
        QJsonArray party;
        for (const Mon& m : data.party) party.append(QJsonObject{{"species", m.species}, {"level", m.level}, {"egg", m.egg}});
        return QJsonObject{{"name", data.name}, {"rosa", data.rosa}, {"play_time", QString("%1:%2").arg(data.hours).arg(data.minutes, 2, 10, QChar('0'))},
                           {"badges", data.badges}, {"caught", data.caught}, {"party", party}, {"ready", ready()},
                           {"headline", QString("%1 - %2").arg(HeadTop, look ? ChampionTitle : HeadBottom)}, {"line", look ? MoreLine : NextReleaseLine},
                           {"button", RectJson(look ? targets.rect(BeatenLook::Button) : hits.button)}, {"panel", RectJson(look ? targets.rect(BeatenLook::Card) : hits.panel)}, {"badge", RectJson(look ? QRectF() : hits.badge)}, {"champion", !champion.isNull()}, {"look", look},
                           {"lifts", lifts}, {"lift_at", QJsonArray{liftAt.x(), liftAt.y()}}};
    }

    QString act(MenuHost& h, const QJsonObject& a) override
    {
        const QString what = a["act"].toString();
        if (what == "close" || what == "keep") { h.close(); return {}; }
        if (what == "replay") { openedAt = NowMs(); h.redraw(); return {}; }
        return "unknown act (close, replay)";
    }

    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        loadPictures(h);
        if (const RomArt* art = sideways.at(c.window.size(), h.phone(), keep))
        {
            const bool rosa = data.rosa || h.theme().rosa;
            UiPage page(p, c.room(UiPage::Low), *art, rosa, targets, keep);
            BeatenLook::Paint(page, view(), rosa);
            return;
        }
        if (keep) targets = {};
        paintToday(p, c, h, keep);
    }

private:
    void paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
    {
        const Theme& t = h.theme();
        const qint64 now = NowMs();
        const qreal T = (now - openedAt) / 1000.0;   // seconds since it opened
        const bool rosa = data.rosa || t.rosa;
        const QColor you = rosa ? Duo::Pink : Duo::Blue, other = rosa ? Duo::Blue : Duo::Pink;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);

        // the map behind, dimmed (fades in)
        Dim(p, c, 0.84 * Ease(T / 0.35));

        const qreal W = c.phone ? 1280 : 1024;
        const qreal E = c.extraH();
        const qreal ox = c.area.center().x() - c.u(W / 2), oy = c.top576();
        auto at = [&](qreal x, qreal y, qreal w, qreal hh) { return QRectF(ox + c.u(x), oy + c.u(y), c.u(w), c.u(hh)); };
        auto pt = [&](qreal x, qreal y) { return QPointF(ox + c.u(x), oy + c.u(y)); };

        // the panel slides up a little as it fades in
        const qreal in = Ease(T / 0.45);
        p.setOpacity(in);
        p.translate(0, c.u(24) * (1 - in));
        const QRectF panel = c.phone ? at(64, 14, W - 128, 548 + E) : at(18, 18, W - 36, 540 + E);
        const qreal rad = c.u(26);
        {
            // shadow, then the card: deep navy with the player's colour glowing from the badge's side
            for (int i = 6; i >= 1; i--)
            {
                QPainterPath sh;
                const qreal g = c.u(5.0 * i);
                sh.addRoundedRect(panel.adjusted(-g, -g * 0.6, g, g), rad + g, rad + g);
                p.fillPath(sh, QColor(0, 0, 0, 16));
            }
            QPainterPath path;
            path.addRoundedRect(panel, rad, rad);
            QLinearGradient bg(panel.topLeft(), panel.bottomRight());
            bg.setColorAt(0, QColor(20, 23, 33, 250));
            bg.setColorAt(1, QColor(14, 16, 24, 250));
            p.fillPath(path, bg);
            p.save();
            p.setClipPath(path);
            const qreal badgeX = c.phone ? 940 : 770;
            QRadialGradient glow(pt(badgeX, 230), c.u(460));
            QColor g0 = you; g0.setAlpha(70);
            QColor g1 = other; g1.setAlpha(22);
            glow.setColorAt(0, g0);
            glow.setColorAt(0.55, g1);
            glow.setColorAt(1, QColor(0, 0, 0, 0));
            p.fillRect(panel, glow);
            paintRays(p, c, pt(badgeX, 214), T, you);
            p.restore();
            // the rim, and the blue-to-pink line along its top
            p.setPen(QPen(Duo::Line, std::max<qreal>(1, c.u(2))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
            QLinearGradient top(panel.topLeft(), panel.topRight());
            top.setColorAt(0, Duo::Blue);
            top.setColorAt(1, Duo::Pink);
            p.save();
            p.setClipPath(path);
            p.fillRect(QRectF(panel.left(), panel.top(), panel.width(), c.u(5)), top);
            p.restore();
        }
        if (keep) hits.panel = panel;

        const qreal L = c.phone ? 120 : 64;          // the left column
        const qreal colW = c.phone ? 560 : 480;
        const qreal badgeCx = c.phone ? 940 : 770;

        // the logo
        auto rise = [&](qreal delay) {   // an element's entrance: fade + rise, `delay` s after opening
            const qreal e = Ease((T - delay) / 0.5);
            p.setOpacity(in * e);
            return c.u(16) * (1 - e);
        };
        {
            const qreal dy = rise(0.15);
            if (!logo.isNull())
            {
                const qreal hh = c.u(62), ww = hh * logo.width() / std::max(1, logo.height());
                p.drawImage(QRectF(ox + c.u(L) - c.u(4), oy + c.u(44) + dy, ww, hh), logo);
            }
            else
            {
                Font(p, c, 34);
                Text(p, at(L, 44, colW, 62).translated(0, dy), Qt::AlignLeft | Qt::AlignVCenter, "DUOTONE", Duo::Text);
            }
        }
        // the headline: white, then "for now!" in the blue-to-pink gradient
        {
            const qreal dy = rise(0.3);
            Font(p, c, c.phone ? 46 : 42);
            const QRectF r1 = at(L, 126, colW + 80, 56).translated(0, dy);
            Text(p, r1.translated(c.u(3), c.u(3)), Qt::AlignLeft | Qt::AlignVCenter, HeadTop, QColor(0, 0, 0, 150));
            Text(p, r1, Qt::AlignLeft | Qt::AlignVCenter, HeadTop, Duo::Text);
            const qreal dy2 = rise(0.45);
            Font(p, c, c.phone ? 58 : 54);
            const QRectF r2 = at(L, 180, colW, 70).translated(0, dy2);
            Text(p, r2.translated(c.u(3), c.u(3)), Qt::AlignLeft | Qt::AlignVCenter, HeadBottom, QColor(0, 0, 0, 150));
            // the gradient sweeps slowly so it shimmers
            const qreal sh = std::fmod(T * 0.25, 2.0);
            QLinearGradient g(r2.topLeft() + QPointF(-r2.width() * sh, 0), r2.topRight() + QPointF(r2.width() * (1 - sh), 0));
            g.setSpread(QGradient::ReflectSpread);
            g.setColorAt(0, you.lighter(110));
            g.setColorAt(0.5, other.lighter(110));
            g.setColorAt(1, you.lighter(110));
            p.setPen(QPen(QBrush(g), 1));
            p.drawText(r2, Qt::AlignLeft | Qt::AlignVCenter, HeadBottom);
        }
        // the line under it
        {
            const qreal dy = rise(0.6);
            Font(p, c, c.phone ? 19 : 17);
            Text(p, at(L, 252, colW, 30).translated(0, dy), Qt::AlignLeft | Qt::AlignVCenter, SubLine, Duo::Dim);
        }
        // the save's facts: three cards
        {
            const qreal dy = rise(0.75);
            const qreal cw = (colW - 2 * 14) / 3, y = 296;
            const QString vals[3] = {QString("%1:%2").arg(data.hours).arg(data.minutes, 2, 10, QChar('0')), QString::number(data.caught),
                                     QString::number(std::max(1, data.badges))};
            const char* keys[3] = {"PLAY TIME", "POKÉMON CAUGHT", "BADGES"};
            const QColor cols[3] = {Duo::Amber, Duo::Green, you};
            for (int i = 0; i < 3; i++)
            {
                const QRectF r = at(L + i * (cw + 14), y, cw, 78).translated(0, dy);
                QPainterPath cp;
                cp.addRoundedRect(r, c.u(14), c.u(14));
                p.fillPath(cp, QColor(31, 36, 48, 230));
                p.setPen(QPen(Duo::Line, std::max<qreal>(1, c.u(1.5))));
                p.drawPath(cp);
                p.fillRect(QRectF(r.left() + c.u(14), r.top(), r.width() - c.u(28), c.u(3)), cols[i]);
                Font(p, c, 12);
                Text(p, QRectF(r.left(), r.top() + c.u(10), r.width(), c.u(20)), Qt::AlignCenter, keys[i], Duo::Dim);
                Font(p, c, 30);
                Text(p, QRectF(r.left(), r.top() + c.u(30), r.width(), c.u(40)), Qt::AlignCenter, vals[i], Duo::Text);
            }
        }
        // the team
        {
            const qreal dy = rise(0.9);
            const qreal y = 390, slot = colW / 6;
            Font(p, c, 12);
            Text(p, at(L, y, colW, 18).translated(0, dy), Qt::AlignLeft | Qt::AlignVCenter, data.name.isEmpty() ? QString("YOUR TEAM") : QString("%1'S TEAM").arg(data.name.toUpper()), Duo::Dim);
            for (int i = 0; i < 6; i++)
            {
                const QRectF r = at(L + i * slot + 3, y + 22, slot - 6, 64).translated(0, dy);
                QPainterPath sp;
                sp.addRoundedRect(r, c.u(12), c.u(12));
                p.fillPath(sp, i < int(data.party.size()) ? QColor(39, 45, 59, 220) : QColor(31, 36, 48, 120));
                if (i >= int(data.party.size())) continue;
                const Mon& m = data.party[i];
                const QImage& ic = icon(h, m.egg ? 0 : m.species);
                // each icon hops in turn
                const qreal hop = std::max<qreal>(0, std::sin((T * 2.2 - i * 0.35) * 3.14159)) * c.u(4) * (std::fmod(T * 2.2 - i * 0.35, 4.0) < 1 ? 1 : 0);
                if (!ic.isNull())
                {
                    // whole-pixel scale, the icon's empty margin allowed to reach past the slot's top
                    const int sc = std::max(1, int(std::floor(r.width() / 28)));
                    const QRectF ir(r.center().x() - 16 * sc, r.bottom() - c.u(17) - 29 * sc - hop, 32 * sc, 32 * sc);
                    p.drawImage(ir, ic);
                }
                Font(p, c, 12);
                Text(p, QRectF(r.left(), r.bottom() - c.u(18), r.width(), c.u(16)), Qt::AlignCenter, m.egg ? QString("Egg") : QString("Lv. %1").arg(m.level), Duo::Text);
            }
        }
        // what comes next
        {
            const qreal dy = rise(1.05);
            const QRectF r = at(L, 486, colW, 58 + std::min<qreal>(E, 20)).translated(0, dy);
            QPainterPath np;
            np.addRoundedRect(r, c.u(14), c.u(14));
            QColor f = you; f.setAlpha(34);
            p.fillPath(np, f);
            p.setPen(QPen(QColor(you.red(), you.green(), you.blue(), 120), std::max<qreal>(1, c.u(1.5))));
            p.drawPath(np);
            Font(p, c, c.phone ? 16 : 15);
            Text(p, r.adjusted(c.u(16), c.u(4), -c.u(16), -c.u(4)), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, NextReleaseLine, Duo::Text);
        }

        // the badge (pops in), its name, and the button
        {
            p.setOpacity(in);
            const qreal pop = EaseBack((T - 0.25) / 0.6);
            const qreal R = c.u(c.phone ? 104 : 98) * std::max<qreal>(0, pop);
            const QPointF bc = pt(badgeCx, 214) + QPointF(0, std::sin(T * 1.6) * c.u(4));
            if (keep) hits.badge = QRectF(bc.x() - R, bc.y() - R, 2 * R, 2 * R);
            if (R > 1) paintBadge(p, c, bc, R, T, you);
            const qreal dy = rise(0.8);
            Font(p, c, 26);
            Text(p, at(badgeCx - 220, 336, 440, 36).translated(0, dy), Qt::AlignCenter, "Basic Badge", Duo::Pastel);
            Font(p, c, 15);
            Text(p, at(badgeCx - 220, 372, 440, 24).translated(0, dy), Qt::AlignCenter, "Cheren  ·  Aspertia City Gym", Duo::Dim);
            Font(p, c, 14);
            Text(p, at(badgeCx - 230, 404, 460, 22).translated(0, dy), Qt::AlignCenter, ExploreLine, Duo::Dim);

            const qreal dyb = rise(1.2);
            const QRectF b = at(badgeCx - 180, 460, 360, 76 + std::min<qreal>(E, 10)).translated(0, dyb);
            if (keep) hits.button = b;
            paintButton(p, c, b, T, you, other, t);
        }

        // confetti over everything inside the panel
        p.setOpacity(1);
        p.translate(0, -c.u(24) * (1 - in));
        {
            QPainterPath clip;
            clip.addRoundedRect(panel, rad, rad);
            p.setClipPath(clip);
            paintConfetti(p, c, panel, pt(badgeCx, 214), T, you, other);
            p.setClipping(false);
        }
        p.restore();
    }

    Data data;
    qint64 openedAt = 0;
    int lifts = 0;   // (tests: taps the page took)
    QPointF liftAt;
    struct Hits { QRectF panel, button, badge; } hits;   // today's look's
    UiLook::Sideways sideways{UiLook::Screen::Beaten};
    UiTargets targets;                                   // the new look's
    const u8* romFor = nullptr;                          // the game `champion` was read from
    QImage champion;
    QImage logo;
    bool logoTried = false;

    bool newPainted() const { return !targets.rect(BeatenLook::Button).isEmpty(); }

    void readChampion(const MenuReader& r)
    {
        auto* cart = r.nds->NDSCartSlot.GetCart();
        if (!cart || cart->GetROM() == romFor) return;
        romFor = cart->GetROM();
        PokeSprite ps;
        ps.setRom(cart->GetROM(), cart->GetROMLength());
        PokeSprite::Anim a;
        champion = ps.renderTrainer(ChampionSprite, a) ? PokeSprite::Trim(PokeSprite::Picture(a, 1, -1)) : QImage();
    }

    // the page as the new look paints it
    BeatenLook::View view() const
    {
        BeatenLook::View v;
        v.logo = logo;
        v.head = HeadTop;
        v.title = ChampionTitle;
        v.line = ChampionLine;
        v.next = MoreLine;
        v.explore = ExploreLine;
        v.button = ButtonText;
        v.time = QString("%1:%2").arg(data.hours).arg(data.minutes, 2, 10, QChar('0'));
        v.caught = QString::number(data.caught);
        v.badges = QString::number(std::max(1, data.badges));
        v.team = data.name.isEmpty() ? QString("Your team") : QString("%1's team").arg(data.name);
        for (const Mon& m : data.party) v.party.push_back({GameData::MonIcon(m.egg ? 0 : m.species), m.egg ? QString("Egg") : QString("Lv%1").arg(m.level)});
        v.champion = champion;
        v.tick = int((NowMs() - openedAt) / FallMs);
        return v;
    }

    void loadPictures(MenuHost& h)
    {
        if (logoTried) return;
        logoTried = true;
        // the logo: <ROM dir>/../assets/logos/duotone.png (PanelStyle::LogoFiles: only ours)
        for (const QString& base : {QString::fromStdString(h.dataDir() + "/../assets/logos"), QString::fromStdString(h.dataDir() + "/assets/logos")})
        {
            QDir dir(base);
            for (const QString& f : PanelStyle::LogoFiles(dir))
            {
                QImage img(dir.filePath(f));
                if (!img.isNull()) { logo = img.convertToFormat(QImage::Format_ARGB32_Premultiplied); return; }
            }
        }
    }

    // a PC icon's first frame (GameData: the one icon cache)
    static QImage icon(MenuHost&, int sp) { return GameData::MonIcon(sp); }

    // slow light rays turning behind the badge
    void paintRays(QPainter& p, const Canvas& c, QPointF at, qreal T, const QColor& you)
    {
        p.save();
        p.translate(at);
        p.rotate(T * 6);
        const int n = 14;
        const qreal len = c.u(520);
        for (int i = 0; i < n; i++)
        {
            QPainterPath w;
            const qreal a0 = (i * 2.0 * M_PI) / n, a1 = a0 + M_PI / n * 0.55;
            w.moveTo(0, 0);
            w.lineTo(len * std::cos(a0), len * std::sin(a0));
            w.lineTo(len * std::cos(a1), len * std::sin(a1));
            w.closeSubpath();
            QRadialGradient g(QPointF(0, 0), len);
            QColor c0 = i % 2 ? you : Duo::Pastel;
            c0.setAlpha(i % 2 ? 46 : 26);
            g.setColorAt(0, c0);
            g.setColorAt(1, QColor(0, 0, 0, 0));
            p.fillPath(w, g);
        }
        p.restore();
    }

    // the Basic Badge: a silver shield-like gem with a bevel, a soft halo and a shine that sweeps
    void paintBadge(QPainter& p, const Canvas& c, QPointF ctr, qreal R, qreal T, const QColor& you)
    {
        p.save();
        // halo
        QRadialGradient halo(ctr, R * 1.7);
        QColor h0 = you; h0.setAlpha(110);
        halo.setColorAt(0, h0);
        halo.setColorAt(1, QColor(0, 0, 0, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(halo);
        p.drawEllipse(ctr, R * 1.7, R * 1.7);
        // the shape: an eight-sided gem, taller than wide
        auto gem = [&](qreal s) {
            QPainterPath g;
            const qreal w = R * s * 0.86, hh = R * s;
            g.moveTo(ctr + QPointF(0, -hh));
            g.lineTo(ctr + QPointF(w * 0.72, -hh * 0.62));
            g.lineTo(ctr + QPointF(w, 0));
            g.lineTo(ctr + QPointF(w * 0.72, hh * 0.62));
            g.lineTo(ctr + QPointF(0, hh));
            g.lineTo(ctr + QPointF(-w * 0.72, hh * 0.62));
            g.lineTo(ctr + QPointF(-w, 0));
            g.lineTo(ctr + QPointF(-w * 0.72, -hh * 0.62));
            g.closeSubpath();
            return g;
        };
        const QPainterPath outer = gem(1.0), inner = gem(0.72), core = gem(0.42);
        p.fillPath(gem(1.06), Duo::Edge);
        QLinearGradient metal(ctr + QPointF(-R, -R), ctr + QPointF(R, R));
        metal.setColorAt(0, QColor(242, 244, 250));
        metal.setColorAt(0.45, QColor(170, 176, 192));
        metal.setColorAt(1, QColor(96, 102, 120));
        p.fillPath(outer, metal);
        QLinearGradient metal2(ctr + QPointF(R, R), ctr + QPointF(-R, -R));
        metal2.setColorAt(0, QColor(236, 238, 246));
        metal2.setColorAt(1, QColor(120, 126, 146));
        p.fillPath(inner, metal2);
        QLinearGradient gemFill(ctr + QPointF(0, -R * 0.4), ctr + QPointF(0, R * 0.4));
        gemFill.setColorAt(0, you.lighter(140));
        gemFill.setColorAt(1, you.darker(130));
        p.fillPath(core, gemFill);
        p.setPen(QPen(QColor(255, 255, 255, 140), std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(inner);
        // the shine: a light band sweeping across every 3.2 s
        const qreal ph = std::fmod(T, 3.2) / 1.0;
        if (ph < 1)
        {
            p.save();
            p.setClipPath(outer);
            const qreal x = -R * 1.6 + ph * R * 3.2;
            QLinearGradient s(ctr + QPointF(x - R * 0.3, 0), ctr + QPointF(x + R * 0.3, 0));
            s.setColorAt(0, QColor(255, 255, 255, 0));
            s.setColorAt(0.5, QColor(255, 255, 255, 170));
            s.setColorAt(1, QColor(255, 255, 255, 0));
            p.translate(ctr);
            p.rotate(20);
            p.translate(-ctr);
            p.fillRect(QRectF(ctr.x() - R * 2, ctr.y() - R * 2, R * 4, R * 4), s);
            p.restore();
        }
        // twinkles round it
        for (int i = 0; i < 5; i++)
        {
            const qreal ph2 = std::fmod(T * 0.9 + Hash(i, 7) * 3, 3.0) / 3.0;
            const qreal s = std::sin(ph2 * M_PI) * R * 0.16;
            if (s <= 0.5) continue;
            const qreal a = Hash(i, 3) * 2 * M_PI, d = R * (1.05 + Hash(i, 5) * 0.4);
            const QPointF q = ctr + QPointF(std::cos(a) * d, std::sin(a) * d);
            QPainterPath star;
            star.moveTo(q + QPointF(0, -s));
            star.quadTo(q, q + QPointF(s, 0));
            star.quadTo(q, q + QPointF(0, s));
            star.quadTo(q, q + QPointF(-s, 0));
            star.quadTo(q, q + QPointF(0, -s));
            p.fillPath(star, QColor(255, 255, 255, 220));
        }
        p.restore();
    }

    // Keep exploring: the player's colour, a soft pulse, a light sweep; dim until it can be pressed
    void paintButton(QPainter& p, const Canvas& c, const QRectF& b, qreal T, const QColor& you, const QColor& other, const Theme& t)
    {
        p.save();
        const bool ok = T * 1000 >= LockMs;
        const qreal r = b.height() / 2;
        const qreal pulse = ok ? 0.5 + 0.5 * std::sin(T * 3.0) : 0;
        for (int i = 4; i >= 1; i--)
        {
            QPainterPath g;
            const qreal gg = c.u(3.0 * i) * (0.6 + 0.4 * pulse);
            g.addRoundedRect(b.adjusted(-gg, -gg, gg, gg), r + gg, r + gg);
            QColor gc = you; gc.setAlpha(ok ? 26 : 8);
            p.fillPath(g, gc);
        }
        QPainterPath path;
        path.addRoundedRect(b, r, r);
        p.fillPath(path.translated(0, c.u(4)), Duo::Edge);
        QLinearGradient fill(b.topLeft(), b.bottomLeft());
        fill.setColorAt(0, you.lighter(118));
        fill.setColorAt(1, you.darker(118));
        p.fillPath(path, fill);
        // a light sweep across, every 2.6 s
        if (ok)
        {
            const qreal ph = std::fmod(T, 2.6) / 0.9;
            if (ph < 1)
            {
                p.save();
                p.setClipPath(path);
                const qreal x = b.left() - b.width() * 0.3 + ph * b.width() * 1.6;
                QLinearGradient s(QPointF(x - c.u(40), 0), QPointF(x + c.u(40), 0));
                s.setColorAt(0, QColor(255, 255, 255, 0));
                s.setColorAt(0.5, QColor(255, 255, 255, 90));
                s.setColorAt(1, QColor(255, 255, 255, 0));
                p.fillRect(b, s);
                p.restore();
            }
        }
        QLinearGradient rim(b.topLeft(), b.topRight());
        rim.setColorAt(0, you.lighter(150));
        rim.setColorAt(1, other.lighter(130));
        p.setPen(QPen(QBrush(rim), std::max<qreal>(1.5, c.u(3))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        Font(p, c, 32);
        p.setOpacity(p.opacity() * (ok ? 1.0 : 0.6));
        Text(p, b.translated(0, c.u(2)), Qt::AlignCenter, ButtonText, QColor(0, 0, 0, 110));
        Text(p, b, Qt::AlignCenter, ButtonText, QColor(255, 255, 255));
        (void)t;
        p.restore();
    }

    // confetti: a burst from the badge at the start, then a gentle fall from the top for good
    void paintConfetti(QPainter& p, const Canvas& c, const QRectF& panel, QPointF from, qreal T, const QColor& you, const QColor& other)
    {
        p.save();
        p.setPen(Qt::NoPen);
        const QColor cols[6] = {Duo::Blue, Duo::Pink, Duo::Green, Duo::Amber, you, Duo::Pastel};
        (void)other;
        // the burst (1.6 s)
        const qreal tb = T - 0.35;
        if (tb > 0 && tb < 2.4)
            for (int i = 0; i < 90; i++)
            {
                const qreal a = Hash(i, 1) * 2 * M_PI, sp = c.u(260 + Hash(i, 2) * 520);
                const qreal x = from.x() + std::cos(a) * sp * tb * std::exp(-tb * 1.1);
                const qreal y = from.y() + std::sin(a) * sp * tb * std::exp(-tb * 1.1) + c.u(120) * tb * tb;
                const qreal fade = 1 - std::clamp<qreal>((tb - 1.4) / 1.0, 0, 1);
                piece(p, c, QPointF(x, y), i, T, cols[i % 6], fade);
            }
        // the fall: each piece loops top to bottom at its own speed, swaying
        const int n = c.phone ? 70 : 60;
        const qreal startFade = std::clamp<qreal>((T - 0.8) / 1.0, 0, 1);
        for (int i = 0; i < n; i++)
        {
            const qreal speed = 0.07 + Hash(i, 11) * 0.08;   // panels per second
            const qreal ph = std::fmod(Hash(i, 12) + T * speed, 1.0);
            const qreal x = panel.left() + panel.width() * Hash(i, 13) + std::sin(T * (1 + Hash(i, 14)) + i) * c.u(18);
            const qreal y = panel.top() - c.u(20) + (panel.height() + c.u(40)) * ph;
            piece(p, c, QPointF(x, y), i + 200, T, cols[(i + 3) % 6], 0.75 * startFade);
        }
        p.restore();
    }

    void piece(QPainter& p, const Canvas& c, QPointF at, int i, qreal T, QColor col, qreal alpha)
    {
        if (alpha <= 0.01) return;
        p.save();
        p.translate(at);
        p.rotate(Hash(i, 21) * 360 + T * (90 + Hash(i, 22) * 240) * (i % 2 ? 1 : -1));
        // a flutter: the piece's width swings as it tumbles
        const qreal flip = std::abs(std::cos(T * (3 + Hash(i, 23) * 4) + i));
        const qreal w = c.u(5 + Hash(i, 24) * 5) * (0.25 + 0.75 * flip), hh = c.u(9 + Hash(i, 25) * 6);
        col.setAlphaF(alpha * (0.7 + 0.3 * flip));
        if (i % 5 == 0) { p.setBrush(col); p.drawEllipse(QPointF(0, 0), w * 0.6, w * 0.6); }
        else p.fillRect(QRectF(-w / 2, -hh / 2, w, hh), col);
        p.restore();
    }
};

DUO_MENU_SCREEN(95, "beaten", MenuBeaten);
