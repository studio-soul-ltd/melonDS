/*
    Duotone: Bianca's tier deck (GPL-3.0, same as melonDS). docs/MENUS.md "Bianca's tier deck".

    The lead's pick (2026-12-03, direction B "Tier deck", mock-ups build/mockups/bianca/): after
    Bianca's Poke Ball lesson on Route 19 (event 437:1: her demo catch is a Champion Purrloin,
    BiancaLesson.cpp), a step-by-step look at the four rarity tiers, once per save. The lead:
    "the cards at the end showing different Pokemon with different tiers. Put down what their
    affixes are and explain them, let the player look at them, step by step."

    A LOCAL screen (MenuScreens::openLocal(96): nothing of the game's behind it, the player stands
    still) opened by StoryPages::frame when the lesson is over (story var 16547 = 1, seen go
    from 0 in this session) and story var 0x407B is 0 (src/events_vars.json; it writes 1: once per
    save). Not with the new-game setting "Affixes off".

    Steps (Next / Back; Left / Right; A next, B back, Start / X / Skip closes; a tap on a card in
    the fan goes to its tier):
      0  four cards in a fan: some wild Pokemon are born stronger than the rest
      1  Trained   (Patrat):   rarity, how many affixes, 2 example affixes explained
      2  Gifted    (Lillipup)
      3  Champion  (Purrloin: like Bianca's)
      4  Legendary ("?": no Pokemon named; never a dungeon boss)
      5  where to read them: the HP box in battle, the summary's Affixes tab
    Odds and counts: src/affixes.json (wild_odds, rarities[].count) as constants below (keep them
    equal); the affixes' names and words come from battle_data.tsv's A lines (the same file:
    gen_battle_data.summary_lines / engine/ondevice). The example Pokemon
    are the ROM's battle sprites (PokeSprite: their idle loops).

    Two looks: today's, painted here, and Black 2's own (UiLook's "tierdeck": TierDeckLook.cpp has its paint).

    Threads: read() / pad() on the emulator thread, the rest on the GUI thread, all under the
    battle panel's mutex (MenuScreens.h).
*/
#include "MenuScreens.h"
#include "AffixLines.h"
#include "AffixScreens.h"

#include <algorithm>
#include <cmath>
#include <map>

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QPainterPath>
#include <QRadialGradient>
#include <QTextStream>

#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "GameData.h"
#include "PokeSprite.h"
#include "TierDeckLook.h"
#include "UiLook.h"

using namespace melonDS;
using namespace MenuStyle;
namespace Duo = PanelStyle::Duo;

namespace
{
// ---- the words and facts (edit here; odds / counts = src/affixes.json) -----------------------
struct Tier
{
    const char* name;
    QColor colour;
    int species;          // the example's battle sprite (0 = "?")
    const char* mon;      // its name in the example line
    const char* odds;     // wild odds, src/affixes.json wild_odds
    const char* pill;     // the short form on the card
    const char* count;    // rarities[].count
    int ex[2];            // one prefix, one suffix (src/affixes.json ids)
    const char* note;
};
const Tier Tiers[4] = {
    {"Trained", Duo::Green, 504, "Patrat", "About 1 in 10 wild Pokémon", "10% of wild", "1-2 affixes",
     {7, 27},
     "An affix is a power with a name. It goes before the Pokémon's name or after it."},
    {"Gifted", Duo::Blue, 506, "Lillipup", "About 1 in 25 wild Pokémon", "4% of wild", "2-4 affixes",
     {5, 24},
     "Gifted ones can carry the rarest powers too."},
    {"Champion", Duo::Pink, 509, "Purrloin", "About 1 in 110 wild Pokémon", "0.9% of wild", "4-6 affixes",
     {17, 33},
     "Like Bianca's Purrloin. A Champion is a real catch."},
    {"Legendary", Duo::Amber, 0, "", "About 1 in 1,000 wild Pokémon", "0.1% of wild", "6-8 affixes",
     {14, 29},
     "Nobody round here has seen one yet."},
};
const int Steps = 6;
const char* const Kicker = "RARE POKÉMON";
const char* const IntroTitle = "Some Pokémon are special";
const char* const IntroText = "Now and then a wild Pokémon is born stronger than the rest. There are four tiers, and the rarer the tier, the more affixes it carries.";
const char* const ShortIntro = "Now and then a wild Pokémon is born stronger. Four tiers: the rarer, the more affixes.";   // the new look's
const char* const LastTitle = "Where to read them";
const char* const LastText = "Catch one and it keeps its tier and its affixes.";
const char* const BattleTip = "In battle, tap a Pokémon's HP box (or press L) to read its affixes. A foe's show up as it uses them.";
const char* const SummaryTip = "On a Pokémon's summary, the Affixes tab lists every one of yours.";

const qint64 LockMs = 700;   // input ignored this long after it opens (a button held through Bianca's lines)
const qint64 TapMs = 270;    // a step of the tapping finger (the new look's last page)
qint64 NowMs() { return QDateTime::currentMSecsSinceEpoch(); }
QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
qreal Ease(qreal x) { x = std::clamp<qreal>(x, 0, 1); return 1 - std::pow(1 - x, 3); }
QColor Alpha(QColor c, qreal a) { c.setAlphaF(std::clamp<qreal>(a, 0, 1) * c.alphaF()); return c; }
}

class MenuTierDeck : public Menu
{
public:
    bool read(const MenuReader& r) override
    {
        auto* cart = r.nds->NDSCartSlot.GetCart();
        if (cart && cart->GetROM() != romFor)
        {
            romFor = cart->GetROM();
            PokeSprite ps;
            ps.setRom(cart->GetROM(), cart->GetROMLength());
            for (int i = 0; i < 4; i++)
            {
                anim[i] = PokeSprite::Anim();
                PokeSprite::Anim back;
                if (Tiers[i].species) ps.render(Tiers[i].species, 0, false, false, false, anim[i], back);
            }
        }
        return true;
    }

    void opened() override
    {
        openedAt = NowMs();
        step = 0;
        shown = 0;
        stepAt = openedAt;
        prevStep = 0;
    }

    bool ready() const { return NowMs() - openedAt >= LockMs; }

    void go(MenuHost& h, int to)
    {
        to = std::clamp(to, 0, Steps - 1);
        if (to == step) return;
        prevStep = step;
        step = to;
        stepAt = NowMs();
        shown = std::max(shown, step);
        h.redraw();
    }

    void next(MenuHost& h) { if (step == Steps - 1) h.close(); else go(h, step + 1); }

    void pad(MenuHost& h, const MenuPad& p) override
    {
        if (!ready()) return;
        if (p.start || p.x) { h.close(); return; }
        if (p.a || p.dx > 0 || p.r) next(h);
        else if ((p.b || p.dx < 0 || p.l) && step > 0) go(h, step - 1);
    }

    bool animating() override { return true; }   // sprites' idle loops, the cards moving

    void press(MenuHost& h, QPointF at) override
    {
        targets.press(at);
        if (newPainted()) h.redraw();
    }
    void drag(MenuHost&, QPointF, QPointF to) override { targets.drag(to); }
    void lost(MenuHost& h) override
    {
        targets.lost();
        if (newPainted()) h.redraw();
    }

    void lift(MenuHost& h, QPointF from, QPointF to) override
    {
        (void)from;
        const QString mine = targets.lift(to);
        lifts++;
        if (newPainted()) { h.redraw(); if (ready()) tap(h, mine); return; }
        if (!ready()) return;
        if (hits.skip.contains(to)) { h.close(); return; }
        if (hits.next.contains(to)) { next(h); return; }
        if (hits.back.contains(to)) { if (step > 0) go(h, step - 1); return; }
        for (int i = 3; i >= 0; i--)   // (the front one is drawn last: test it first)
        {
            const int k = order[i];
            if (hits.card[k].contains(to)) { go(h, k + 1); return; }
        }
    }

    bool key(MenuHost& h, int qtKey, const QString& text) override
    {
        (void)text;
        if (!ready()) return qtKey == Qt::Key_Return || qtKey == Qt::Key_Escape;
        if (qtKey == Qt::Key_Escape) { h.close(); return true; }
        if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter || qtKey == Qt::Key_Space) { next(h); return true; }
        return false;
    }

    bool numberKey(MenuHost& h, int digit) override
    {
        if (!ready() || digit > 6) return false;
        if (digit > 0) go(h, digit - 1);
        else if (step > 0) go(h, step - 1);   // Backspace
        return true;
    }

    QJsonObject state() const override
    {
        const bool look = newPainted();
        const auto at = [&](const QString& name, const QRectF& today) { return RectJson(look ? targets.rect(name) : today); };
        QJsonArray cards;
        for (int i = 0; i < 4; i++)
            cards.append(QJsonObject{{"tier", Tiers[i].name}, {"rect", at(TierDeckLook::CardTarget(i), hits.card[i])}, {"sprite", anim[i].ok && !anim[i].frames.empty()},
                                     {"affixes", QJsonArray{words(Tiers[i].ex[0]).name, words(Tiers[i].ex[1]).name}},
                                     {"subtitles", QJsonArray{words(Tiers[i].ex[0]).subtitle, words(Tiers[i].ex[1]).subtitle}}});
        return QJsonObject{{"step", step}, {"steps", Steps}, {"title", title()}, {"ready", ready()}, {"cards", cards},
                           {"next", at(TierDeckLook::Next, hits.next)}, {"back", at(TierDeckLook::Back, hits.back)}, {"skip", at(TierDeckLook::Skip, hits.skip)},
                           {"words_from_tsv", int(duo_data_count(DUO_LIST_AFFIXES, 0))}, {"lifts", lifts}, {"fits", fits}, {"look", look}};
    }

    QString act(MenuHost& h, const QJsonObject& a) override
    {
        const QString what = a["act"].toString();
        if (what == "close" || what == "skip") { h.close(); return {}; }
        if (what == "next") { next(h); return {}; }
        if (what == "back") { go(h, step - 1); return {}; }
        if (what == "step") { go(h, a["step"].toInt()); return {}; }
        return "unknown act (close, next, back, step)";
    }

    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        if (const RomArt* art = sideways.at(c.window.size(), h.phone(), keep))
        {
            const bool rosa = h.theme().rosa;
            UiPage page(p, c.room(UiPage::Low), *art, rosa, targets, keep);
            const TierDeckLook::View v = view();
            TierDeckLook::Paint(page, *art, c.screen, v, rosa);
            if (keep) fits = TierDeckLook::Fits(*art, v);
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
        const qreal T = (now - openedAt) / 1000.0;
        const qreal S = Ease((now - stepAt) / 380.0);   // the move to this step
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        Dim(p, c, 0.72 * Ease(T / 0.35));

        // the 1024-unit design, centred (a phone's 1280 canvas: 128 units each side)
        const qreal ox = c.area.center().x() - c.u(512), oy = c.top576() + c.u(c.extraH() / 2);
        auto at = [&](qreal x, qreal y, qreal w, qreal hh) { return QRectF(ox + c.u(x), oy + c.u(y), c.u(w), c.u(hh)); };
        const qreal in = Ease(T / 0.4);
        p.setOpacity(in);

        // header: kicker + step, title, subtitle
        {
            Font(p, c, 12);
            Text(p, at(0, 20, 1024, 18), Qt::AlignCenter, QString("%1 · %2 / %3").arg(Kicker).arg(step + 1).arg(Steps), t.textDim);
            Font(p, c, 30);
            Text(p, at(0, 40, 1024, 40), Qt::AlignCenter, title(), t.title);
            Font(p, c, 14);
            Text(p, at(140, 84, 744, 40), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, subtitle(), t.textDim);
        }

        // the fan: centred alone (first / last step), else on the left with the details on the right
        const bool alone = step == 0, tips = step == Steps - 1;
        auto layoutFor = [&](int st) {
            struct L { qreal cx, spread, scale, fade; } l;
            if (st == 0) l = {512, 150, 1.0, 1.0};
            else if (st == Steps - 1) l = {512, 70, 0.62, 0.0};
            else l = {290, 92, 0.94, 1.0};
            return l;
        };
        const auto La = layoutFor(prevStep), Lb = layoutFor(step);
        auto mix = [&](qreal a, qreal b) { return a + (b - a) * S; };
        const qreal fanCx = mix(La.cx, Lb.cx), spread = mix(La.spread, Lb.spread), fanScale = mix(La.scale, Lb.scale);
        const qreal fanFade = mix(La.fade, Lb.fade);
        const int front = (step >= 1 && step <= 4) ? step - 1 : -1, frontWas = (prevStep >= 1 && prevStep <= 4) ? prevStep - 1 : -1;
        // drawing order: the front card last
        for (int i = 0; i < 4; i++) order[i] = i;
        if (front >= 0) { std::stable_sort(order, order + 4, [&](int a, int b) { return (a == front) < (b == front); }); }
        for (int k = 0; k < 4; k++)
        {
            const int i = order[k];
            const qreal lift = mix(i == frontWas ? 1.0 : 0.0, i == front ? 1.0 : 0.0);
            const qreal dim = front < 0 && frontWas < 0 ? 0.0 : mix(frontWas < 0 ? 0.0 : (i == frontWas ? 0.0 : 1.0), front < 0 ? 0.0 : (i == front ? 0.0 : 1.0));
            const qreal off = i - 1.5;
            const qreal angle = off * 7.0 * (1 - lift);
            const qreal cw = 168 * fanScale * (1 + 0.16 * lift), ch = 244 * fanScale * (1 + 0.16 * lift);
            const qreal cx = fanCx + off * spread * (1 - 0.35 * lift), cy = 300 + std::abs(off) * 16 * (1 - lift) - 18 * lift;
            p.save();
            p.setOpacity(in * (alone || tips ? fanFade * (tips ? 1.0 : 1.0) : 1.0) * (1 - 0.55 * dim) * (tips ? std::max<qreal>(0.35, 1 - S) : 1.0));
            const QPointF ctr = at(cx, cy, 0, 0).topLeft();
            p.translate(ctr);
            p.rotate(angle);
            const QRectF r(-c.u(cw / 2), -c.u(ch / 2), c.u(cw), c.u(ch));
            paintCard(p, c, t, r, i, T, lift);
            p.restore();
            if (keep)
            {
                QTransform tr;
                tr.translate(ctr.x(), ctr.y());
                tr.rotate(angle);
                hits.card[i] = tr.mapRect(r);
            }
        }

        // the details of the front tier, or the tips
        if (front >= 0) paintDetails(p, c, t, at(560, 136, 430, 330), c.u(356), front, S);
        if (tips) paintTips(p, c, t, at(64, 150, 896, 300), S);

        // Back / dots / Next, Skip
        const QRectF back = at(170, 500, 130, 52), next = at(724, 500, 130, 52), skip = at(880, 20, 110, 40);
        paintButton(p, c, t, back, QString::fromUtf8("◀  Back"), false, step > 0);
        paintButton(p, c, t, next, step == Steps - 1 ? QString("Done") : QString::fromUtf8("Next  ▶"), true, true);
        paintButton(p, c, t, skip, "Skip", false, true, 14);
        for (int i = 0; i < Steps; i++)
        {
            const bool on = i == step;
            const QRectF d = at(512 - Steps * 13 + i * 26 + (on ? -5 : 0), 522, on ? 20 : 10, 8);
            QPainterPath dp;
            dp.addRoundedRect(d, c.u(4), c.u(4));
            p.fillPath(dp, on ? t.text : (i <= shown ? t.textDim : t.frame));
        }
        if (keep) { hits.back = back; hits.next = next; hits.skip = skip; }
        p.restore();
    }

    const u8* romFor = nullptr;
    PokeSprite::Anim anim[4];
    qint64 openedAt = 0, stepAt = 0;
    int step = 0, prevStep = 0, shown = 0, lifts = 0;
    bool fits = true;   // the details' words, painted last
    int order[4] = {0, 1, 2, 3};
    struct Hits { QRectF card[4], next, back, skip; } hits;   // today's look's
    UiLook::Sideways sideways{UiLook::Screen::TierDeck};
    UiTargets targets;                                        // the new look's

    bool newPainted() const { return !targets.rect(TierDeckLook::Next).isEmpty(); }

    void tap(MenuHost& h, const QString& name)
    {
        if (name == TierDeckLook::Skip) h.close();
        else if (name == TierDeckLook::Next) next(h);
        else if (name == TierDeckLook::Back) go(h, step - 1);
        for (int i = 0; i < 4; i++) if (name == TierDeckLook::CardTarget(i)) go(h, i + 1);
    }

    // the page as the new look paints it
    TierDeckLook::View view() const
    {
        using View = TierDeckLook::View;
        const qint64 up = NowMs() - openedAt;
        View v;
        v.step = step;
        v.steps = Steps;
        v.title = title();
        v.subtitle = subtitle();
        const int front = step == 0 || step == Steps - 1 ? -1 : step - 1;
        for (int i = 0; i < 4; i++)
        {
            TierDeckLook::Card& card = v.cards[i];
            card.name = Tiers[i].name;
            card.share = Tiers[i].pill;
            card.count = Tiers[i].count;
            const PokeSprite::Anim& a = anim[i];
            if (!a.ok || a.frames.empty()) continue;
            card.frame = front >= 0 && i != front ? 0 : std::clamp(a.frameAt(up * 60 / 1000), 0, int(a.frames.size()) - 1);
            card.sprite = a.frames[card.frame];
            card.from = SpriteBox(a, card.sprite);
        }
        if (step == 0) { v.subtitle = ShortIntro; return v; }
        v.page = step == Steps - 1 ? View::Page::WhereToRead : View::Page::Tier;
        v.tier = v.page == View::Page::Tier ? step - 1 : 2;   // (the last page's HP box: the Champion's)
        const Tier& tier = Tiers[v.tier];
        v.mon = tier.species ? tier.mon : "???";
        v.note = tier.note;
        if (v.page == View::Page::Tier) v.subtitle = QString("%1, %2").arg(tier.odds, tier.count);
        const auto before = words(tier.ex[0]), after = words(tier.ex[1]);
        v.before = {before.name, before.text, before.subtitle};
        v.after = {after.name, after.text, after.subtitle};
        v.inBattle = BattleTip;
        v.inSummary = SummaryTip;
        v.tick = int(up / TapMs) % TierDeckLook::TapTicks;
        return v;
    }

    // what every frame of a sprite needs of its picture
    static QRect SpriteBox(const PokeSprite::Anim& a, const QImage& img)
    {
        const QRect box = a.box.translated(PokeSprite::OriginX, PokeSprite::OriginY).intersected(img.rect());
        return box.isEmpty() ? img.rect() : box;
    }

    QString title() const
    {
        if (step == 0) return IntroTitle;
        if (step == Steps - 1) return LastTitle;
        return Tiers[step - 1].name;
    }
    QString subtitle() const
    {
        if (step == 0) return IntroText;
        if (step == Steps - 1) return LastText;
        return QString("%1 · %2").arg(Tiers[step - 1].odds, Tiers[step - 1].count);
    }

    // an example affix's words, as the data has them now
    static AffixScreens::Affix words(int id) { return AffixScreens::affixOf(id).value_or(AffixScreens::Affix()); }

    void paintSprite(QPainter& p, const QRectF& box, int i, qreal T)
    {
        const PokeSprite::Anim& a = anim[i];
        if (!a.ok || a.frames.empty()) return;
        const int f = a.frameAt((long long)(T * 60));
        const QImage& img = a.frames[std::clamp(f, 0, int(a.frames.size()) - 1)];
        const QRect src = SpriteBox(a, img);
        const qreal fit = std::min(box.width() / src.width(), box.height() / src.height());
        const qreal sc = fit >= 1 ? std::floor(fit) : fit;
        const QRectF dst(box.center().x() - src.width() * sc / 2, box.bottom() - src.height() * sc, src.width() * sc, src.height() * sc);
        p.drawImage(dst, img, src);
    }

    void paintCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, int i, qreal T, qreal lift)
    {
        const Tier& tier = Tiers[i];
        const qreal rad = c.u(18);
        // glow under the front card
        if (lift > 0.01)
            for (int g = 5; g >= 1; g--)
            {
                QPainterPath gp;
                const qreal e = c.u(4.0 * g);
                gp.addRoundedRect(r.adjusted(-e, -e, e, e), rad + e, rad + e);
                p.fillPath(gp, Alpha(tier.colour, 0.07 * lift));
            }
        QPainterPath sh;
        sh.addRoundedRect(r.translated(0, c.u(6)), rad, rad);
        p.fillPath(sh, QColor(0, 0, 0, 90));
        QPainterPath path;
        path.addRoundedRect(r, rad, rad);
        QLinearGradient bg(r.topLeft(), r.bottomLeft());
        bg.setColorAt(0, QColor(30, 33, 46, 250));
        bg.setColorAt(1, QColor(18, 20, 29, 250));
        p.fillPath(path, bg);
        p.save();
        p.setClipPath(path);
        p.fillRect(QRectF(r.left(), r.top(), r.width(), c.u(8)), tier.colour);   // the tier's band along the top
        QRadialGradient glow(QPointF(r.center().x(), r.top() + r.height() * 0.36), r.width() * 0.6);
        glow.setColorAt(0, Alpha(tier.colour, 0.34));
        glow.setColorAt(1, Alpha(tier.colour, 0.0));
        p.fillRect(r, glow);
        // the little shine: a light sweep across the front card every 3 s
        if (lift > 0.5)
        {
            const qreal ph = std::fmod(T, 3.0) / 0.8;
            if (ph < 1)
            {
                const qreal x = r.left() - r.width() * 0.4 + ph * r.width() * 1.8;
                QLinearGradient s(QPointF(x - c.u(30), r.top()), QPointF(x + c.u(30), r.top() + c.u(40)));
                s.setColorAt(0, QColor(255, 255, 255, 0));
                s.setColorAt(0.5, QColor(255, 255, 255, 46));
                s.setColorAt(1, QColor(255, 255, 255, 0));
                p.fillRect(r, s);
            }
        }
        p.restore();
        p.setPen(QPen(lift > 0.5 ? tier.colour : Alpha(tier.colour, 0.55), std::max<qreal>(1.5, c.u(lift > 0.5 ? 3.5 : 2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        // the Pokemon (or "?")
        const QRectF pic(r.left() + r.width() * 0.12, r.top() + r.height() * 0.1, r.width() * 0.76, r.height() * 0.44);
        if (tier.species) paintSprite(p, pic, i, T);
        else
        {
            QFont f = p.font();
            PanelStyle::SetGameFont(f, std::max(8, int(pic.height() * 0.62)));
            p.setFont(f);
            const qreal bob = std::sin(T * 2.2) * c.u(3);
            Text(p, pic.translated(0, bob), Qt::AlignCenter, "?", Alpha(tier.colour, 0.9));
        }
        // the tier's name, the odds pill, the count
        const qreal k = r.width() / c.u(168);
        Font(p, c, 20 * k);
        Text(p, QRectF(r.left(), r.top() + r.height() * 0.58, r.width(), r.height() * 0.11), Qt::AlignCenter, tier.name, tier.colour);
        Font(p, c, 11 * k);
        const QFontMetricsF fm(p.font());
        const qreal pw = fm.horizontalAdvance(tier.pill) + c.u(18) * k, ph = c.u(20) * k;
        const QRectF pill(r.center().x() - pw / 2, r.top() + r.height() * 0.71, pw, ph);
        QPainterPath pp;
        pp.addRoundedRect(pill, ph / 2, ph / 2);
        p.fillPath(pp, tier.colour);
        Text(p, pill, Qt::AlignCenter, tier.pill, QColor(20, 22, 30));
        Font(p, c, 11 * k);
        Text(p, QRectF(r.left(), pill.bottom() + c.u(6) * k, r.width(), c.u(18) * k), Qt::AlignCenter, tier.count, t.textDim);
    }

    // The details' two affix cards and their note: how high they are, at the biggest size with room for all of it
    struct Explained { AffixLines::Shown affix[2]; qreal card[2]; qreal px, height; bool fits; };
    Explained explain(QPainter& p, const Canvas& c, const Tier& tier, qreal w, qreal room) const
    {
        Explained e;
        for (int k = 0; k < 2; k++)
        {
            const AffixScreens::Affix a = words(tier.ex[k]);
            e.affix[k] = {a.name, a.text, {}, false, a.subtitle};
        }
        for (const qreal px : {13, 12, 11, 10})
        {
            e.px = px;
            Font(p, c, px);
            for (int k = 0; k < 2; k++) e.card[k] = std::max(c.u(80), c.u(48) + AffixLines::WordsHeight(e.affix[k], wordsIn(p, w - c.u(28))));
            e.height = e.card[0] + e.card[1] + c.u(16) + wordsIn(p, w)(tier.note);
            e.fits = e.height <= room;
            if (e.fits) break;
        }
        return e;
    }
    static AffixLines::Measure wordsIn(QPainter& p, qreal w)
    {
        return [&p, w](const QString& words) { return QFontMetricsF(p.font()).boundingRect(QRectF(0, 0, w, 100000), Qt::TextWordWrap, words).height(); };
    }

    // the front tier's affixes, explained: an example name (prefix before, suffix after), two
    // affix cards with their words, and a note. The box grows down to `most` when they need it
    void paintDetails(QPainter& p, const Canvas& c, const Theme& t, QRectF box, qreal most, int i, qreal S)
    {
        const Tier& tier = Tiers[i];
        const qreal over = c.u(98), foot = c.u(6);
        p.save();
        const Explained e = explain(p, c, tier, box.width() - c.u(44), most - over - foot);
        box.setHeight(std::clamp(over + e.height + foot, box.height(), most));
        fits = e.fits;
        p.setOpacity(p.opacity() * S);
        p.translate(c.u(24) * (1 - S), 0);
        Panel(p, c, box, t);
        const qreal L = box.left() + c.u(22), W = box.width() - c.u(44);
        qreal y = box.top() + c.u(18);
        Font(p, c, 12);
        Text(p, QRectF(L, y, W, c.u(18)), Qt::AlignLeft | Qt::AlignVCenter, "FOR EXAMPLE", t.textDim);
        y += c.u(22);
        const auto& [pre, suf] = e.affix;
        // "Prefix Pokemon suffix": the prefix blue, the Pokemon white, the suffix pink (the
        // caught screen's chips), wrapped over two lines when it's long
        Font(p, c, 17);
        const QString mon = tier.species ? QString(tier.mon) : QString("???");
        const QFontMetricsF fm(p.font());
        qreal x = L;
        Text(p, QRectF(x, y, W, c.u(24)), Qt::AlignLeft | Qt::AlignVCenter, pre.name, Duo::Blue);
        x += fm.horizontalAdvance(pre.name + " ");
        Text(p, QRectF(x, y, W, c.u(24)), Qt::AlignLeft | Qt::AlignVCenter, mon, t.text);
        y += c.u(24);
        Text(p, QRectF(L, y, W, c.u(24)), Qt::AlignLeft | Qt::AlignVCenter, suf.name, Duo::Pink);
        y += c.u(34);
        for (int k = 0; k < 2; k++)
        {
            const QRectF card(L, y, W, e.card[k]);
            QPainterPath cp;
            cp.addRoundedRect(card, c.u(12), c.u(12));
            p.fillPath(cp, t.surfaceRaised);
            p.setPen(QPen(Alpha(k == 0 ? Duo::Blue : Duo::Pink, 0.8), std::max<qreal>(1, c.u(2))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(cp);
            Font(p, c, 11);
            Text(p, QRectF(card.left() + c.u(14), card.top() + c.u(8), card.width() - c.u(28), c.u(16)), Qt::AlignLeft | Qt::AlignVCenter,
                 k == 0 ? "BEFORE ITS NAME" : "AFTER ITS NAME", t.textDim);
            Font(p, c, 15);
            Text(p, QRectF(card.left() + c.u(14), card.top() + c.u(24), card.width() - c.u(28), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
                 e.affix[k].name, k == 0 ? Duo::Blue : Duo::Pink);
            Font(p, c, e.px);
            const QRectF room(card.left() + c.u(14), card.top() + c.u(46), card.width() - c.u(28), card.height() - c.u(46));
            AffixLines::PaintWords(room, e.affix[k], wordsIn(p, room.width()), [&](const QRectF& at, const QString& words, bool quiet) {
                Text(p, at, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, words, quiet ? t.textDim : t.text);
            });
            y += e.card[k] + c.u(10);
        }
        Font(p, c, e.px);
        Text(p, QRectF(L, y - c.u(4), W, box.bottom() - y), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, tier.note, tier.colour);
        p.restore();
    }

    // the last step: where affixes are read (an HP box being tapped, the summary's tabs)
    void paintTips(QPainter& p, const Canvas& c, const Theme& t, const QRectF& box, qreal S)
    {
        p.save();
        p.setOpacity(p.opacity() * S);
        const qreal w = (box.width() - c.u(40)) / 2;
        for (int k = 0; k < 2; k++)
        {
            const QRectF r(box.left() + k * (w + c.u(40)), box.top() + c.u(16) * (1 - S), w, box.height());
            Panel(p, c, r, t);
            const QRectF demo(r.left() + c.u(40), r.top() + c.u(40), r.width() - c.u(80), c.u(110));
            if (k == 0)
            {
                // an HP box with "Champion", a finger's tap ring pulsing on it
                const QRectF hp(demo.left(), demo.top() + c.u(18), demo.width(), c.u(64));
                QPainterPath hpPath;
                hpPath.addRoundedRect(hp, c.u(12), c.u(12));
                p.fillPath(hpPath, QColor(18, 20, 28, 240));
                p.setPen(QPen(Duo::Pink, std::max<qreal>(1.5, c.u(2.5))));
                p.setBrush(Qt::NoBrush);
                p.drawPath(hpPath);
                Font(p, c, 15);
                Text(p, QRectF(hp.left() + c.u(14), hp.top() + c.u(8), hp.width() * 0.6, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter, "Purrloin", t.text);
                Font(p, c, 11);
                Text(p, QRectF(hp.left() + c.u(14) + c.u(86), hp.top() + c.u(8), c.u(90), c.u(20)), Qt::AlignLeft | Qt::AlignVCenter, "Champion", Duo::Pink);
                Text(p, QRectF(hp.right() - c.u(60), hp.top() + c.u(8), c.u(46), c.u(20)), Qt::AlignRight | Qt::AlignVCenter, "Lv. 4", t.text);
                const QRectF bar(hp.left() + c.u(14), hp.top() + c.u(38), hp.width() - c.u(28), c.u(10));
                QPainterPath bp;
                bp.addRoundedRect(bar, c.u(5), c.u(5));
                p.fillPath(bp, QColor(40, 44, 58));
                QPainterPath fp;
                fp.addRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * 0.8, bar.height()), c.u(5), c.u(5));
                p.fillPath(fp, Duo::Green);
                const qreal ph = std::fmod((QDateTime::currentMSecsSinceEpoch() - openedAt) / 1000.0, 1.6) / 1.6;
                const QPointF tap(hp.right() - c.u(70), hp.center().y() + c.u(6));
                p.setPen(QPen(Alpha(Qt::white, 0.9 * (1 - ph)), std::max<qreal>(1.5, c.u(3))));
                p.drawEllipse(tap, c.u(10 + 22 * ph), c.u(10 + 22 * ph));
                p.setPen(Qt::NoPen);
                p.setBrush(Alpha(Qt::white, 0.85));
                p.drawEllipse(tap, c.u(8), c.u(8));
            }
            else
            {
                // the summary's tabs with Affixes picked
                static const char* tabs[4] = {"Info", "Stats", "Moves", "Affixes"};
                const qreal tw = demo.width() / 4;
                for (int i = 0; i < 4; i++)
                {
                    const QRectF tb(demo.left() + i * tw + c.u(3), demo.top() + c.u(26), tw - c.u(6), c.u(44));
                    QPainterPath tp;
                    tp.addRoundedRect(tb, c.u(10), c.u(10));
                    const bool on = i == 3;
                    p.fillPath(tp, on ? Alpha(t.you, 0.85) : t.surfaceRaised);
                    if (on) DrawSelection(p, tp, std::max<qreal>(1.5, c.u(3)), t, true);
                    Font(p, c, 13);
                    Text(p, tb, Qt::AlignCenter, tabs[i], on ? t.onAccent : t.textDim);
                }
            }
            Font(p, c, 15);
            Text(p, QRectF(r.left() + c.u(30), r.top() + c.u(168), r.width() - c.u(60), r.height() - c.u(180)),
                 Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, k == 0 ? BattleTip : SummaryTip, t.text);
        }
        p.restore();
    }

    void paintButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& b, const QString& label, bool primary, bool enabled, qreal px = 18)
    {
        p.save();
        if (!enabled) p.setOpacity(p.opacity() * 0.35);
        const qreal r = c.u(14);
        QPainterPath edge;
        edge.addRoundedRect(b.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), r + c.u(3), r + c.u(3));
        p.fillPath(edge, t.edge);
        QPainterPath path;
        path.addRoundedRect(b, r, r);
        QLinearGradient fill(b.topLeft(), b.bottomLeft());
        if (primary) { fill.setColorAt(0, t.you); fill.setColorAt(1, t.youDark); }
        else { fill.setColorAt(0, t.surfaceHigh); fill.setColorAt(1, t.surfaceBand); }
        p.fillPath(path, fill);
        if (primary) DrawSelection(p, path, std::max<qreal>(1.5, c.u(3)), t, true);
        else
        {
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
        }
        Font(p, c, px);
        Text(p, b, Qt::AlignCenter, label, primary ? t.onAccent : t.text);
        p.restore();
    }
};

DUO_MENU_SCREEN(96, "tierdeck", MenuTierDeck);
