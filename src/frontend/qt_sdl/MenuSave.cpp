/*
    Duotone: Save in the Duotone look (GPL-3.0, same as melonDS). A screen on the menu framework
    (MenuScreens.h, docs/MENUS.md "Save"), from mock-up B (build/mockups/B/save.html): a side panel
    like the X menu's, the map in view, in Save's magenta (its X menu icon): "Save the game?" with
    the save's facts (where, the date and time, the party, badges, Pokedex, play time, when this
    slot was last saved), then "Saving..." with a spinner and a bar, then "Saved".

    X -> Save in our X menu opens this instead of the game's question on the map. "Save" runs the
    game's OWN save (src/code/menu/save_screen.h): the X menu chooses its Save entry, the game's
    save event runs exactly as from its button (its save count, the write, Duotone's save block
    and seal, the overwrite warning, a failed write), with its Yes / No answered Yes (ours asked)
    and its progress put in the mailbox; this screen stays drawn meanwhile
    (keepWhileWaiting) and shows it. The game's own messages print under it in its text box. A
    failed write or another game's save on the card: this screen steps aside and the game's own
    message (and its button press) shows.

    The Pocket Dimension's note (docs/POCKET_DIMENSION.md "Built: the Store's warnings"): while the
    game's save waits for the store (its file fails to write and it tries again, bit 2048; a
    Pokemon has no box to go to, bit 8192), the words of MenuHost::saveNote (PocketWarnings.h's)
    show with the progress: in the side panel under the bar (on a phone the bottom moves up for
    it); in the bubble beside the player, which grows upwards by two rows for it (nothing
    covers the player).

    In the new look (MenuSaveLook.h, off for players) it is always the card over the player's head, with
    everything the panel says but when it was last saved (the X menu's Save row says that).

    The game's data (the mailbox's +0x40 block for screen 70, save_screen.h SaveData):
      +0x00 GameData, +0x04 the player's info (+0 name, +0x1D sex), +0x08 money / badges block (+4 badge bits), +0x0C the party, +0x10
      u16 zone, +0x12 u16 Pokedex (the game's count), +0x14 u8 phase (0 confirm, 1 starting,
      2 saving, 3 saved, 4 failed, 5 another game's save, 6 ended), +0x15 u8 the save flow's
      step, +0x16 u8 result (1 saved, 2 not), +0x17 u8 ours, +0x18 u32 frames since the save
      started, +0x1C u32 frames in "saved", +0x20 the play time (GameData +0x2F0: u16
      hours, u8 minutes, u8 seconds; the game's card reads it there).
*/
#include "MenuScreens.h"

#include <QConicalGradient>
#include <QDateTime>
#include <QRadialGradient>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QPainterPath>
#include <algorithm>
#include <bitset>
#include <cmath>
#include <map>

#include "GameData.h"
#include "MenuIcons.h"
#include "MenuSaveLook.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "PokeSprite.h"
#include "SaveAge.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

void MenuAccentButton(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const QString& label, const QColor& colour,
                      bool solid, bool focused, bool centre, bool enabled);   // MenuCard.cpp

namespace
{

bool g_saveWanted = !qEnvironmentVariableIsSet("IRON_NO_MENU_SAVE");
// the Save question beside the player (a speech bubble over their head: the lead's concept C,
// 2026-12-03; the ring of lights round their feet is the game's own since 2026-12-21); off = the
// side panel (IRON_SAVE_PANEL=1, menu_act save_style)
bool g_saveBubble = !qEnvironmentVariableIsSet("IRON_SAVE_PANEL");

// The game's asynchronous save (ARM9; the save control *0x2140F60, docs/MENUS.md "Save beside the
// player"): its writer's work = save control +0x10; +0x18 u8 the writer's step (0-11), +0x14 u32
// the block it is at, +0x2C -> the save's layout, whose +4 = the number of blocks (73; read by
// ARM9 0x203C3DC; +0xC is the save's size). Only traced here, for the tests (state "writer"): the
// progress the bar shows is the game's own (MenuHost::saveLights: Duotone's save_progress.h works
// it out from the same writer, and the ring of lights at the feet the game draws shows it).
const u32 SaveControlPtr = 0x02140F60;

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
}

bool MenuSaveWanted() { return g_saveWanted; }
bool MenuSaveBubble() { return g_saveBubble; }
void MenuSaveSetWanted(bool on) { g_saveWanted = on; }

class MenuSave : public Menu
{
public:
    bool read(const MenuReader& r) override
    {
        look = UiLook::For(UiLook::Screen::Save, TouchControls::PhoneLayout());
        Data d;
        d.phase = r.d8(SaveData::OffPhase);
        d.step = r.d8(SaveData::OffStep);
        d.result = r.d8(SaveData::OffResult);
        d.frames = r.d32(SaveData::OffFrames);
        d.savedFrames = r.d32(SaveData::OffSavedFrames);
        d.zone = r.d16(SaveData::OffZone);
        d.dex = r.d16(SaveData::OffDex);
        if (u32 tc = r.d32(SaveData::OffTrainerCard); MenuReader::ram(tc)) { d.money = r.rd32(tc); d.badges = r.rd32(tc + 4); }
        if (u32 pi = r.d32(SaveData::OffPlayerInfo); MenuReader::ram(pi))
        {
            d.name = r.name(pi);
            d.rosa = r.rd8(pi + 0x1D) == 1;
        }
        if (u32 pt = r.d32(SaveData::OffPlayTime); MenuReader::ram(pt)) { d.hours = r.rd16(pt); d.minutes = r.rd8(pt + 2); d.seconds = r.rd8(pt + 3); }
        if (u32 party = r.d32(SaveData::OffParty); MenuReader::ram(party))
        {
            for (const DuoMon& g : GameData::Party(r.nds, party))
            {
                d.party.push_back(g.egg ? 0 : g.species);
                d.icons.push_back(g.egg ? GameData::EggIcon(g.species) : g.species);
            }
        }
        if (!r.d32(SaveData::OffGameData)) return false;
        // the game's save writer, while it saves (traced for the tests)
        d.wStep = -1;
        if (u32 sc = r.rd32(SaveControlPtr); MenuReader::ram(sc))
            if (u32 w = r.rd32(sc + 0x10); MenuReader::ram(w))
            {
                d.wStep = r.rd8(w + 0x18);
                d.wBlock = int(r.rd32(w + 0x14));
                if (u32 tab = r.rd32(w + 0x2C); MenuReader::ram(tab)) d.wBlocks = int(r.rd32(tab + 4));
            }
        if (d.phase == PhaseSaving || d.phase == PhaseStarting || d.phase == PhaseSaved)
        {
            // (a new trace when the save begins, at "starting" or "saving": clearing it only at
            // "saving" lost the writer's step 1 when it ran during "starting", which a fast PC's
            // window often saw: menu_beside's "writer followed" failed on the PCs, 2026-12-03)
            const bool wasSaving = data.phase == PhaseSaving || data.phase == PhaseStarting || data.phase == PhaseSaved;
            if (!wasSaving) trace.clear();
            if (trace.size() < 400 && (trace.empty() || trace.back().step != d.wStep || trace.back().block != d.wBlock))
                trace.push_back({int(d.frames), d.wStep, d.wBlock, d.wBlocks});
        }
        // the player's picture for the bubble: the game's own intro art, once per ROM (as the card's)
        if (auto* cart = r.nds ? r.nds->NDSCartSlot.GetCart() : nullptr)
            if (cart->GetROM() != artRom)
            {
                PokeSprite ps;
                ps.setRom(cart->GetROM(), cart->GetROMLength());
                for (int g = 0; g < 2; g++)
                {
                    QImage img = PokeSprite::Trim(ps.introArt(g));
                    artIntro[g] = !img.isNull();
                    PokeSprite::Anim a;
                    if (img.isNull() && ps.renderTrainer(g, a)) img = PokeSprite::Trim(PokeSprite::Picture(a, 1, -1));
                    art[g] = img;
                }
                artRom = cart->GetROM();
            }
        // the save began / ended: note when (the slot's "last saved" says "just now")
        if (d.phase == PhaseSaved && data.phase != PhaseSaved) savedAt = QDateTime::currentMSecsSinceEpoch();
        if (d.phase >= PhaseFailed) running = false;   // (ended, or the game's own message: it steps aside)
        data = d;
        return true;
    }

    void opened() override
    {
        running = false;
        focus = 0;
        padShown = g_saveBubble;   // (the bubble's Save is highlighted from the start: A saves)
        message.clear();
        shownProgress = 0;
        openedAt = QDateTime::currentMSecsSinceEpoch();
        bubbleUp = false;
        form.forget();
        formDrawn = nullptr;
        savingAt = savedAtMs = 0;
        // nothing of it is drawn yet: what the last one drew is no place to tap, and not what state() tells
        targets = {};
        saveRect = cancelRect = closeRect = panelRect = bubbleRect = QRectF();
        tailAt = headAt = QPointF();
        titleDrawn.clear();
        noteDrawn = false;
    }

    // stays drawn while the game's own save runs (its windows, the write, "saved")
    // (from our Save on: the game's side reports the phase only once its event runs)
    bool keepWhileWaiting() const override
    {
        return running && (data.phase == PhaseConfirm || data.phase == PhaseStarting || data.phase == PhaseSaving || data.phase == PhaseSaved);
    }

    void pad(MenuHost& h, const MenuPad& p) override
    {
        if (data.phase != PhaseConfirm || running) return;   // (saving: nothing to choose; it closes by itself)
        if (p.b) { h.answer(CmdSaveBack); return; }
        if (p.x || p.start) { h.close(); return; }
        if (p.dx || p.dy)
        {
            if (!padShown && !look) { padShown = true; h.redraw(); return; }   // (the new look's picked one always shows)
            focus = std::clamp(focus + (p.dx ? p.dx : p.dy), 0, 1);
            h.redraw();
        }
        if (p.a) { padShown = true; choose(h, focus); }
    }

    void press(MenuHost&, QPointF at) override { targets.press(at); }
    void drag(MenuHost&, QPointF, QPointF to) override { targets.drag(to); }
    void lost(MenuHost& h) override { targets.lost(); h.redraw(); }
    void lift(MenuHost& h, QPointF from, QPointF to) override
    {
        const QString tapped = targets.lift(to);
        if (data.phase != PhaseConfirm || running) return;
        if (look)
        {
            const QRectF card = targets.rect("save.card");
            if (tapped == "save.yes") choose(h, 0);
            else if (tapped == "save.no" || (tapped.isEmpty() && !card.isEmpty() && !card.contains(from) && !card.contains(to))) choose(h, 1);
            return;
        }
        auto hit = [&](QPointF pt) -> int {
            if (saveRect.contains(pt)) return 0;
            if (cancelRect.contains(pt)) return 1;
            if (closeRect.contains(pt)) return 2;
            if (!panelRect.isEmpty() && !panelRect.contains(pt)) return 3;
            return -1;
        };
        const int a = hit(from), b = hit(to);
        if (a != b || a < 0) return;
        if (a == 2 || a == 3) { h.answer(CmdSaveBack); return; }
        padShown = false;
        choose(h, a);
    }

    bool key(MenuHost& h, int qtKey, const QString& text) override
    {
        (void)text;
        if (data.phase != PhaseConfirm || running) return true;
        if (qtKey == Qt::Key_Escape) { h.answer(CmdSaveBack); return true; }
        if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) { choose(h, look ? focus : 0); return true; }   // (today's bubble lights no answer before the D-pad)
        return false;
    }

    // the approved card stands over the head with the map 40 of the picture's 600 units lower; a phone's clear
    // area begins under the window's top, so a little more
    float mapDrop() const override { return look ? (TouchControls::PhoneLayout() ? 44.f : 40.f) / 600 : 0; }

    bool animating() override { return (g_saveBubble || look) && !bubbleUp; }   // (waiting to pop in)

    void refused(int why) override { message = QString("The game didn't take that (reason %1).").arg(why); }

    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        noteSeen = h.saveNote();   // (state(): what the note says now)
        noteDrawn = false;
        QPointF head;
        qreal ds = 0;
        if (look) { paintLook(p, c, h, keep); return; }
        if (g_saveBubble && h.playerHead(head, ds) && ds > 0)
        {
            // nothing until the player's place has settled (the camera's pan back at rest, the place
            // known): then it pops in from there (a bubble drawn while the picture still caught up
            // with the pan slid against the player for a few frames: the lead's flash in the
            // bedroom, 2026-12-03)
            if (!bubbleUp)
            {
                if (!h.playerSteady()) return;   // (animating() keeps the panel redrawing meanwhile)
                bubbleUp = true;
                openedAt = QDateTime::currentMSecsSinceEpoch();
            }
            paintBubble(p, c, h, keep, head, ds); return;
        }
        paintPanel(p, c, h, keep);
    }

    // ---- the new look (MenuSaveLook.h) -----------------------------------------------------------
    void paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
    {
        SaveSpot player;
        player.known = h.playerHead(player.head, player.dot) && player.dot > 0;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (!bubbleUp)
        {
            if (player.known && !h.playerSteady()) return;   // (as the bubble: not while the camera's pan is on its way)
            bubbleUp = true;
            openedAt = now;
        }
        const bool saved = data.phase == PhaseSaved || data.phase == PhaseEnded;
        if (saved && !savedAtMs) savedAtMs = now;
        lights = h.saveLights();
        shownProgress = saved ? 1 : data.phase == PhaseSaving ? lights.progress : 0;   // (only told: the ring at the feet shows it)
        const qreal in = std::clamp<qreal>((now - openedAt) / 160.0, 0, 1), out = saved ? std::clamp<qreal>((now - savedAtMs - 750) / 260.0, 0, 1) : 0;
        const UiRoom room = c.room();
        UiPage page(p, room, *look, data.rosa, targets, keep);
        const MenuSaveLook::Places at(page, player, form.in(room, page, player, keep && h.playerSteady()));
        using namespace UiButton;
        const MenuSaveView view = viewNow();
        noteDrawn = view.warns || !view.note.isEmpty();
        titleDrawn = view.title;
        MenuSaveLook::Paint(p, page, view, at, UiPrompts([&](int a) { return h.controlHint(a); }, {{{Up, Down}, "CHOOSE"}, {{A}, "OK"}, {{B}, "CANCEL"}}), in * (1 - out));
        if (in < 1 || saved || data.phase == PhaseSaving) h.redraw();
        if (!keep) return;
        saveRect = targets.rect("save.yes");
        cancelRect = targets.rect("save.no");
        closeRect = QRectF();
        panelRect = bubbleRect = targets.rect("save.card");
        headAt = player.head;
        formDrawn = at.form.name();
    }

    void paintPanel(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
    {
        const Theme& t = h.theme();
        const QColor acc = t.accent(AccentSave);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal W = c.phone ? 596 : 440, H = c.phone ? 544 : 536, pad = c.phone ? 26 : 22;
        const QRectF panel = c.fromRight(20, (576 - H) / 2, W, H);
        Dim(p, c, 0.35);
        Panel(p, c, panel, t);
        const qreal x = panel.left() + c.u(pad), w = panel.width() - c.u(2 * pad);
        qreal y = panel.top() + c.u(c.phone ? 24 : 22);
        Font(p, c, 28);
        Text(p, QRectF(x, y, w, c.u(36)), Qt::AlignLeft | Qt::AlignVCenter, "Save", acc);
        QRectF close;
        if (c.phone)
        {
            close = QRectF(panel.right() - c.u(pad + 56), y - c.u(4), c.u(56), c.u(56));
            if (data.phase == PhaseConfirm && !running)
            {
                Flat(p, c, close, c.u(14), t);
                p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
                const QRectF xr = close.adjusted(close.width() * 0.32, close.height() * 0.32, -close.width() * 0.32, -close.height() * 0.32);
                p.drawLine(xr.topLeft(), xr.bottomRight());
                p.drawLine(xr.topRight(), xr.bottomLeft());
            }
        }
        y += c.u(48);
        // what's happening
        Font(p, c, 21);
        const bool saved = data.phase == PhaseSaved;
        const bool asking = data.phase == PhaseConfirm && !running;
        const QString head = asking ? "Save the game?" : saved ? "✓ Saved" : "Saving…";
        Text(p, QRectF(x, y, w, c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, head, saved ? Duo::Green : t.text);
        y += c.u(44);

        // the save's facts (the game's own save box + when it was last saved, which slot)
        const QRectF card(x, y, w, c.u(c.phone ? 300 : 290));
        QPainterPath cp;
        cp.addRoundedRect(card, c.u(16), c.u(16));
        p.fillPath(cp, t.surfaceRaised);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(cp);
        const qreal cx = card.left() + c.u(18), cw = card.width() - c.u(36);
        qreal cy = card.top() + c.u(16);
        Font(p, c, 20);
        Text(p, QRectF(cx, cy, cw, c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, place(), t.text);
        Font(p, c, 13);
        Text(p, QRectF(cx, cy, cw, c.u(30)), Qt::AlignRight | Qt::AlignVCenter, QDateTime::currentDateTime().toString("M/d/yyyy · H:mm"), t.textDim);
        cy += c.u(42);
        // the party
        const qreal ir = c.u(c.phone ? 23 : 20);
        for (int i = 0; i < 6; i++)
        {
            const QPointF ctr(cx + ir + i * (ir * 2 + c.u(8)), cy + ir);
            p.setPen(Qt::NoPen);
            QColor bg = t.surfaceHigh;
            if (i >= int(data.party.size())) bg.setAlphaF(0.35);
            p.setBrush(bg);
            p.drawEllipse(ctr, ir, ir);
            if (i < int(data.party.size())) drawIcon(p, data.party[i], ctr, ir * 1.8);
        }
        cy += ir * 2 + c.u(14);
        auto fact = [&](const QString& k, const QString& v, const QColor& col) {
            Font(p, c, 12);
            Text(p, QRectF(cx, cy, cw, c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, k, t.textDim);
            Font(p, c, 17);
            Text(p, QRectF(cx, cy, cw, c.u(26)), Qt::AlignRight | Qt::AlignVCenter, v, col);
            cy += c.u(c.phone ? 36 : 34);
        };
        {   // the badges as diamonds
            Font(p, c, 12);
            Text(p, QRectF(cx, cy, cw, c.u(26)), Qt::AlignLeft | Qt::AlignVCenter, "BADGES", t.textDim);
            for (int i = 0; i < 8; i++)
            {
                const qreal s = c.u(16);
                const QPointF ctr(card.right() - c.u(18) - s / 2 - (7 - i) * c.u(22), cy + c.u(13));
                QPolygonF dia({QPointF(ctr.x(), ctr.y() - s / 2), QPointF(ctr.x() + s / 2, ctr.y()), QPointF(ctr.x(), ctr.y() + s / 2), QPointF(ctr.x() - s / 2, ctr.y())});
                p.setPen(Qt::NoPen);
                p.setBrush((data.badges >> i) & 1 ? Duo::Amber : t.surfaceHigh);
                p.drawPolygon(dia);
            }
            cy += c.u(c.phone ? 36 : 34);
        }
        fact("POKÉDEX", QString::number(data.dex), t.text);
        fact("PLAY TIME", QString("%1:%2").arg(data.hours).arg(data.minutes, 2, 10, QChar('0')), t.text);
        // (a save that waits for its file: said here, where "last saved" would be wrong)
        if (asking && !noteSeen.line.isEmpty()) paintSaveNote(p, c, h, QRectF(cx, cy + c.u(4), cw, card.bottom() - cy - c.u(12)), false);
        else if (const QString when = lastSaved(h); !when.isEmpty()) fact("LAST SAVED", when, t.textDim);

        // the bottom: Save / Cancel, or the progress
        const qreal bh = c.u(c.phone ? 56 : 52);
        // (a Pocket Dimension note while saving goes under the bar: a phone's bar sits lower, so it
        // moves up into the room between the facts and the spinner)
        const bool noting = !asking && !saved && !noteSeen.line.isEmpty();
        const qreal lift = noting && c.phone ? c.u(24) : 0;
        const QRectF bottom(x, panel.bottom() - c.u(c.phone ? 30 : 48) - bh - lift, w, bh);
        QRectF saveR, cancelR;
        if (asking)
        {
            saveR = QRectF(bottom.left(), bottom.top(), bottom.width() - c.u(140), bh);
            cancelR = QRectF(saveR.right() + c.u(10), bottom.top(), c.u(130), bh);
            MenuAccentButton(p, c, t, saveR, "Save", acc, true, padShown && focus == 0, true, true);
            MenuAccentButton(p, c, t, cancelR, "Cancel", QColor(), false, padShown && focus == 1, true, true);
            if (!message.isEmpty()) Strip(p, c, QRectF(x, bottom.top() - c.u(60), w, c.u(48)), t, message);
            if (!c.phone)
            {
                Font(p, c, 11);
                Text(p, QRectF(x, bottom.bottom() + c.u(8), w, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter,
                     "A save · B back · X close · the game writes it, as its own Save does", t.textDim);
            }
        }
        else if (saved)
        {
            Strip(p, c, bottom, t, QString("%1 saved the game.").arg(data.name.isEmpty() ? QString("You") : data.name));
            Font(p, c, 11);
            Text(p, QRectF(x, bottom.bottom() + c.u(8), w, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter, "closes by itself", t.textDim);
        }
        else
        {
            // spinner + "Don't close the game." + the bar
            const qint64 now = QDateTime::currentMSecsSinceEpoch();   // (the Menus are still on real time: card mpywyqvz's second branch)
            const QPointF sc(bottom.left() + bottom.width() * 0.30, bottom.top() + c.u(14));
            Spinner(p, sc, c.u(18), now, acc);
            Font(p, c, 16);
            Text(p, QRectF(sc.x() + c.u(34), sc.y() - c.u(14), w, c.u(28)), Qt::AlignLeft | Qt::AlignVCenter, "Don't close the game.", t.textDim);
            const QRectF bar(x, bottom.bottom() - c.u(10), w, c.u(10));
            QPainterPath bp;
            bp.addRoundedRect(bar, c.u(5), c.u(5));
            p.fillPath(bp, t.surfaceBand);
            if (noting) paintSaveNote(p, c, h, QRectF(x, bar.bottom() + c.u(4), w, panel.bottom() - bar.bottom() - c.u(8)), false);
            const qreal f = progress();
            QPainterPath fp;
            fp.addRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * f, bar.height()), c.u(5), c.u(5));
            QLinearGradient g(bar.topLeft(), bar.topRight());
            g.setColorAt(0, t.youDark);
            g.setColorAt(0.6, t.you);
            g.setColorAt(1, t.youLight);
            p.fillPath(fp, g);
            h.redraw();   // (the spinner turns)
        }
        if (keep) { saveRect = saveR; cancelRect = cancelR; closeRect = close; panelRect = panel; }
    }

    QJsonObject state() const override
    {
        static const char* phases[] = {"confirm", "starting", "saving", "saved", "failed", "other_game", "ended"};
        QJsonArray party;
        for (int s : data.party) party.append(s);
        return QJsonObject{{"phase", running && data.phase == PhaseConfirm ? "starting" : data.phase < 7 ? phases[data.phase] : "?"}, {"running", running}, {"step", data.step}, {"result", data.result},
                           {"frames", int(data.frames)}, {"saved_frames", int(data.savedFrames)}, {"zone", data.zone},
                           {"place", place()}, {"dex", data.dex}, {"money", qint64(data.money)}, {"badges", int(data.badges)},
                           {"name", data.name}, {"rosa", data.rosa},
                           {"play_time", QString("%1:%2:%3").arg(data.hours).arg(data.minutes, 2, 10, QChar('0')).arg(data.seconds, 2, 10, QChar('0'))},
                           {"party", party}, {"last_saved", lastSavedText}, {"focus", focus}, {"pad_shown", padShown},
                           {"save", RectJson(saveRect)}, {"cancel", RectJson(cancelRect)}, {"close", RectJson(closeRect)},
                           {"panel", RectJson(panelRect)}, {"message", message}, {"style", g_saveBubble ? "bubble" : "panel"},
                           {"bubble", RectJson(bubbleRect)}, {"tail", QJsonArray{int(tailAt.x()), int(tailAt.y())}},
                           {"head", QJsonArray{int(headAt.x()), int(headAt.y())}}, {"head_f", QJsonArray{headAt.x(), headAt.y()}},
                           {"progress", shownProgress}, {"game_progress", lights.known ? QJsonValue(lights.progress) : QJsonValue()},
                           {"writer", writerJson()}, {"save_note", saveNoteJson()},
                           {"look", look != nullptr}, {"form", formDrawn ? QJsonValue(formDrawn) : QJsonValue()}, {"held", targets.pressed()}};
    }

    // menu_act: {"act": "save"}, {"act": "cancel"}
    QString act(MenuHost& h, const QJsonObject& a) override
    {
        const QString what = a["act"].toString();
        if (what == "save_style") { g_saveBubble = a["style"].toString() != "panel"; h.redraw(); return {}; }
        if (data.phase != PhaseConfirm || running) return "saving";
        if (what == "save") { choose(h, 0); return {}; }
        if (what == "cancel") { choose(h, 1); return {}; }
        return "unknown act (save, cancel, close)";
    }

    // The Save question beside the player (concept C, build/mockups/D/C-beside-player.html): a
    // speech bubble over the player's head (MenuHost::playerHead: the co-op name tag's mapping) with
    // their portrait, "Save here?" and Save / No; while the game saves, "Saving..." with the bar and
    // the portrait's ring filling with the game's progress (MenuHost::saveLights), then "Saved!".
    // (The ring of lights round the feet is the game's own since 2026-12-21: Duotone's
    // src/code/field/save_lights.cpp draws it in the field's 3D.)
    void paintBubble(QPainter& p, const Canvas& c, MenuHost& h, bool keep, QPointF head, qreal ds)
    {
        const Theme& t = h.theme();
        const QColor acc = t.accent(AccentSave);
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        p.setRenderHint(QPainter::Antialiasing);
        const bool asking = data.phase == PhaseConfirm && !running;
        const bool saved = data.phase == PhaseSaved || data.phase == PhaseEnded;
        const bool saving = !asking && !saved;
        if (saving && !savingAt) savingAt = now;
        if (saved && !savedAtMs) savedAtMs = now;
        // progress: the game's, as its ring shows it (already eased there, never back while it
        // saves: shown as it is); "starting" a little; saved = full. An older ROM (IRONEFFX
        // version 1: known false) reports none: the bar holds at its start until "Saved!".
        lights = h.saveLights();
        shownProgress = saved ? 1.0 : data.phase == PhaseSaving ? std::max<qreal>(0.04, lights.progress) : running ? 0.02 : 0;
        // the end: "Saved" for a moment, then it fades and shrinks away (the game's closing wait)
        qreal out = 0;
        if (saved && savedAtMs) out = std::clamp<qreal>((now - savedAtMs - 750) / 260.0, 0, 1);
        // pop in (a little overshoot)
        const qreal pin = std::clamp<qreal>((now - openedAt) / 340.0, 0, 1);
        const qreal back = 1 + 2.2 * std::pow(pin - 1, 3) + 1.2 * std::pow(pin - 1, 2);   // easeOutBack
        const qreal scale = (0.6 + 0.4 * back) * (1 - 0.4 * out * out);
        const qreal alpha = std::min<qreal>(1, pin * 3) * (1 - out);

        // ---- the bubble over the head
        const bool ph = c.phone;
        // (a note, from the Pocket Dimension while saving or about the last save's file: the bubble grows upwards by
        // its rows, the note under the bar or the buttons, so nothing covers the player under the tail)
        const bool noting = !saved && !noteSeen.line.isEmpty();
        const qreal H0 = c.u(ph ? 128 : 118), noteGap = asking ? c.u(8) : 0, noteH = noting ? c.u(ph ? 66 : 60) + noteGap : 0;
        const qreal W = c.u(ph ? 340 : 320), H = H0 + noteH, tail = c.u(12), gapAbove = 1 * ds;
        const QPointF tip(head.x(), head.y() - gapAbove);
        QRectF b(tip.x() - W / 2, tip.y() - tail - H, W, H);
        // (kept inside the window, less a phone's cutout; the tail stays on the head)
        const QRectF area = c.window.adjusted(c.u(8), c.u(8), -c.u(8), -c.u(8));
        if (b.left() < area.left()) b.moveLeft(area.left());
        if (b.right() > area.right()) b.moveRight(area.right());
        if (b.top() < area.top()) b.moveTop(area.top());
        const qreal tx = std::clamp(tip.x(), b.left() + c.u(30), b.right() - c.u(30));
        p.save();
        p.setOpacity(alpha);
        p.translate(tip);
        p.scale(scale, scale);
        p.translate(-tip);
        {
            QPainterPath box;
            box.addRoundedRect(b, c.u(18), c.u(18));
            QPainterPath tp;
            tp.moveTo(tx - tail, b.bottom() - c.u(2));
            tp.lineTo(tx, std::min(tip.y(), b.bottom() + tail));
            tp.lineTo(tx + tail, b.bottom() - c.u(2));
            tp.closeSubpath();
            const QPainterPath shape = box.united(tp);
            // shadow, fill, rim, the dark edge
            p.setPen(QPen(t.edge, std::max<qreal>(1, c.u(4))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(shape);
            QColor fill = t.surface;
            fill.setAlphaF(0.97);
            p.fillPath(shape, fill);
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
            p.drawPath(shape);
            // the blue -> pink line along the top (as every Duotone panel)
            p.save();
            p.setClipPath(box);
            QLinearGradient g(b.topLeft(), b.topRight());
            g.setColorAt(0, t.frameTop[0]);
            g.setColorAt(0.5, t.frameTop[1]);
            g.setColorAt(1, t.frameTop[2]);
            p.fillRect(QRectF(b.left(), b.top(), b.width(), c.u(4)), g);
            p.restore();
        }
        // the portrait in a ring that fills with the save
        const qreal pr = c.u(ph ? 38 : 36);
        const QPointF pc(b.left() + c.u(14) + pr, b.top() + H0 / 2 - c.u(ph ? 4 : 5));
        {
            p.setPen(Qt::NoPen);
            p.setBrush(t.frame);
            p.drawEllipse(pc, pr, pr);
            const qreal f = saving || saved ? shownProgress : 0;
            if (f > 0)
            {
                QConicalGradient cg(pc, 90);
                cg.setColorAt(0, acc);
                cg.setColorAt(1, acc);
                QPainterPath arc;
                arc.moveTo(pc);
                arc.arcTo(QRectF(pc.x() - pr, pc.y() - pr, 2 * pr, 2 * pr), 90, -360 * std::min<qreal>(1, f));
                arc.closeSubpath();
                p.setBrush(acc);
                p.drawPath(arc);
            }
            if (saved)
            {
                const qreal gl = 1 - std::clamp<qreal>((now - savedAtMs) / 1000.0, 0, 1);
                QRadialGradient rg(pc, pr * 1.5);
                QColor gc = acc;
                gc.setAlphaF(0.45 * gl);
                rg.setColorAt(0.6, gc);
                gc.setAlphaF(0);
                rg.setColorAt(1, gc);
                p.setBrush(rg);
                p.drawEllipse(pc, pr * 1.5, pr * 1.5);
            }
            const qreal ir = pr - c.u(5);
            p.setBrush(t.youDark);
            p.setPen(QPen(t.edge, std::max<qreal>(1, c.u(2))));
            p.drawEllipse(pc, ir, ir);
            const qreal dv = PanelStyle::DeviceScale(p);
            const int side = int(2 * ir * dv);
            const QImage& img = portrait(data.rosa ? 1 : 0, QSize(side, side));
            if (!img.isNull())
            {
                QPainterPath clip;
                clip.addEllipse(pc, ir - c.u(1), ir - c.u(1));
                p.save();
                p.setClipPath(clip);
                p.drawImage(QRectF(pc.x() - ir, pc.y() - ir, 2 * ir, 2 * ir), img);
                p.restore();
            }
        }
        const qreal tx0 = pc.x() + pr + c.u(16), tw = b.right() - c.u(14) - tx0;
        Font(p, c, ph ? 22 : 20);
        const QString head1 = saved ? "Saved!" : saving ? "Saving…" : "Save here?";
        Text(p, QRectF(tx0, b.top() + c.u(12), tw, c.u(28)), Qt::AlignLeft | Qt::AlignVCenter, head1, saved ? t.accentPale[AccentSave] : t.text);
        Font(p, c, ph ? 13 : 12);
        const QString time = QString("%1:%2").arg(data.hours).arg(data.minutes, 2, 10, QChar('0'));
        const QString sub = saved ? QString("%1 · %2 · %3").arg(place(), QDateTime::currentDateTime().toString("M/d"), time)
                          : saving ? QString("Don't turn off the power")
                                   : QString("%1 · %2 · %3 Pokémon").arg(place(), time).arg(data.party.size());
        Text(p, QRectF(tx0, b.top() + c.u(40), tw, c.u(20)), Qt::AlignLeft | Qt::AlignVCenter, sub, t.textDim);
        QRectF saveR, noR;
        if (asking)
        {
            const qreal bh = c.u(ph ? 48 : 38), by = b.top() + H0 - c.u(ph ? 12 : 14) - bh;
            saveR = QRectF(tx0, by, (tw - c.u(10)) * 0.56, bh);
            noR = QRectF(saveR.right() + c.u(10), by, tw - saveR.width() - c.u(10), bh);
            MenuAccentButton(p, c, t, saveR, "Save", acc, true, focus == 0, true, true);
            MenuAccentButton(p, c, t, noR, "No", QColor(), false, focus == 1, true, true);
        }
        else
        {
            const QRectF bar(tx0, b.top() + H0 - c.u(ph ? 34 : 32), tw, c.u(8));
            QPainterPath bp;
            bp.addRoundedRect(bar, c.u(4), c.u(4));
            p.fillPath(bp, t.surfaceBand);
            QPainterPath fp;
            fp.addRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * std::clamp<qreal>(shownProgress, 0, 1), bar.height()), c.u(4), c.u(4));
            QLinearGradient g(bar.topLeft(), bar.topRight());
            g.setColorAt(0, acc);
            g.setColorAt(1, t.youLight);
            p.fillPath(fp, g);
        }
        if (!message.isEmpty() && asking) Strip(p, c, QRectF(b.left(), b.bottom() + c.u(24), b.width(), c.u(44)), t, message);
        if (noting) paintSaveNote(p, c, h, QRectF(b.left() + c.u(16), b.top() + H0 - c.u(14) + noteGap, b.width() - c.u(32), noteH - noteGap), true);
        p.restore();
        if (saving || saved || pin < 1 || out > 0) h.redraw();   // (it moves by itself)
        if (keep)
        {
            saveRect = saveR;
            cancelRect = noR;
            closeRect = QRectF();
            panelRect = b;
            bubbleRect = b;
            tailAt = QPointF(tx, tip.y());
            headAt = head;
        }
    }

private:
    MenuSaveView viewNow() const
    {
        const bool asks = data.phase == PhaseConfirm && !running, saved = data.phase == PhaseSaved || data.phase == PhaseEnded;
        MenuSaveView v;
        v.title = asks ? "Save here?" : saved ? "Saved!" : "Saving…";
        const bool saving = !asks && !saved;
        if (saving)
        {
            v.warns = !noteSeen.line.isEmpty() && !noteSeen.file;   // (this save waits for the Pocket Dimension)
            if (v.warns) v.title = noteSeen.line;
            else v.aside = "Don’t turn off the power.";
            if (noteSeen.reason) v.reason = noteSeen.detail;
        }
        if ((asks && message.isEmpty()) || (saving && noteSeen.file))   // (what the game says to a YES or NO goes before it)
        {
            v.note = noteSeen.line;
            v.why = noteSeen.detail;
            v.theirs = noteSeen.reason;
        }
        const QDateTime now = QDateTime::currentDateTime();
        v.date = now.toString("M/d/yyyy");
        v.clock = now.toString("H:mm");
        v.place = place();
        v.badges = QString::number(std::bitset<8>(data.badges).count());
        v.dex = QString::number(data.dex);
        v.time = QString("%1:%2").arg(data.hours).arg(data.minutes, 2, 10, QChar('0'));
        for (int icon : data.icons) v.party.push_back(GameData::MonIcon(icon));
        v.player = art[data.rosa];
        v.whole = artIntro[data.rosa];
        v.asks = asks;
        v.picked = focus;
        v.refused = message;
        return v;
    }
    // the Pocket Dimension's note while the save waits (MenuHost::saveNote, as noteSeen): its
    // line in amber, the detail under it, in `r` (the panel: under the bar, two tight rows; the
    // bubble: its own rows under the bar, bubble = true: a line between)
    void paintSaveNote(QPainter& p, const Canvas& c, MenuHost& h, const QRectF& r, bool bubble)
    {
        const QString &line = noteSeen.line, &detail = noteSeen.detail;
        if (line.isEmpty()) return;
        noteDrawn = true;
        const Theme& t = h.theme();
        qreal y = r.top();
        if (bubble)
        {
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(1.5))));
            p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
            y += c.u(8);
        }
        const qreal lineH = c.u(bubble ? 22 : 18);
        Font(p, c, 14);
        Text(p, QRectF(r.left(), y, r.width(), lineH - c.u(2)), Qt::AlignLeft | Qt::AlignVCenter, line, PanelStyle::Duo::Amber);
        y += lineH;
        if (!detail.isEmpty())
        {
            Font(p, c, 11);
            Text(p, QRectF(r.left(), y, r.width(), std::max<qreal>(c.u(18), r.bottom() - y)),
                 Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, detail, t.textDim);
        }
        h.redraw();   // (it goes by itself once the save goes on)
    }
    QJsonObject saveNoteJson() const
    {
        return QJsonObject{{"line", noteSeen.line}, {"detail", noteSeen.detail}, {"drawn", noteDrawn}, {"title", titleDrawn}};
    }
    QJsonArray writerJson() const
    {
        QJsonArray a;
        for (const Trace& tr : trace) a.append(QJsonArray{tr.frame, tr.step, tr.block, tr.blocks});
        return a;
    }
    // the player's head and shoulders for the bubble's round picture, `size` device pixels (the
    // card's bust(), framed closer: ~30% of the figure across the circle)
    const QImage& portrait(int g, QSize size)
    {
        const QImage& src = art[g];
        if (src.isNull() || size.isEmpty()) { portImg[g] = QImage(); return portImg[g]; }
        if (portFor[g] == size && portKey[g] == src.cacheKey()) return portImg[g];
        portFor[g] = size;
        portKey[g] = src.cacheKey();
        QImage& out = portImg[g];
        out = QImage(size, QImage::Format_ARGB32_Premultiplied);
        out.fill(0);
        QPainter q(&out);
        if (artIntro[g])
        {
            const qreal want = size.height() / (src.height() * 0.30);
            const qreal k = want >= 1.5 ? qreal(std::lround(want)) : want;
            q.setRenderHint(QPainter::SmoothPixmapTransform, want < 1.5);
            int hx0 = src.width(), hx1 = -1;
            for (int y = 0; y < src.height() / 5; y++)
            {
                const QRgb* row = (const QRgb*)src.constScanLine(y);
                for (int x = 0; x < src.width(); x++)
                    if (qAlpha(row[x])) { hx0 = std::min(hx0, x); hx1 = std::max(hx1, x); }
            }
            const int headX = hx1 >= 0 ? (hx0 + hx1 + 1) / 2 : src.width() / 2;
            q.drawImage(QRectF(std::round(size.width() / 2 - headX * k), std::round(size.height() * 0.08), src.width() * k, src.height() * k), src);
        }
        else
        {
            const qreal fit = std::min(size.width() * 0.9 / src.width(), size.height() * 0.9 / src.height());
            q.drawImage(QRectF((size.width() - src.width() * fit) / 2, (size.height() - src.height() * fit) / 2, src.width() * fit, src.height() * fit), src);
        }
        return out;
    }
    struct Trace { int frame, step, block, blocks; };
    std::vector<Trace> trace;          // the writer's steps during the last save (tests: state.writer)
    qreal shownProgress = 0;             // the bar's (the game's progress at the last paint)
    MenuHost::SaveLights lights;         // the game's save progress at the last paint (state())
    qint64 openedAt = 0, savingAt = 0, savedAtMs = 0;
    bool bubbleUp = false;   // the bubble has been drawn (playerSteady seen once since opened)
    QRectF bubbleRect;
    QPointF tailAt, headAt;
    QImage art[2];
    bool artIntro[2] = {false, false};
    const u8* artRom = nullptr;
    QImage portImg[2];
    QSize portFor[2];
    qint64 portKey[2] = {0, 0};

    struct Data
    {
        int phase = 0, step = 0, result = 0, zone = 0, dex = 0, hours = 0, minutes = 0, seconds = 0;
        u32 frames = 0, savedFrames = 0, money = 0, badges = 0;
        int wStep = -1, wBlock = 0, wBlocks = 0;   // the game's save writer (SaveControlPtr)
        QString name;
        bool rosa = false;
        std::vector<int> party, icons;   // icons: GameData::MonIcon's numbers (an egg's own)
    };

    void choose(MenuHost& h, int i)
    {
        message.clear();
        if (i == 0) { running = true; h.answer(CmdSaveRun); }
        else h.answer(CmdSaveBack);
    }
    qreal progress() const
    {
        if (data.phase <= PhaseStarting) return 0.08 + 0.10 * std::min<qreal>(1, data.frames / 20.0);
        if (data.phase == PhaseSaving) return 0.20 + 0.75 * (1 - std::exp(-std::max<qreal>(0, data.frames - 10) / 45.0));
        return 1;
    }
    QString place() const
    {
        const QString place = GameData::Text(DUO_TEXT_ZONE_PLACE, data.zone);
        return place.isEmpty() ? QString("Unova") : place;
    }
    // empty: nobody can say
    QString lastSaved(MenuHost& h)
    {
        const int slot = h.saveSlot();
        const SaveAge::Saved saved = saveAge.of(h.savePath());
        const bool justNow = savedAt && QDateTime::currentMSecsSinceEpoch() - savedAt < 60000;
        if (!justNow && !saved.known) return lastSavedText = QString();
        const QString when = justNow ? SaveAge::Words(0) : saved.game ? SaveAge::Words(saved.minutes) : QString("never");
        const QString in = slot > 0 ? QString("Slot %1").arg(slot) : QString();
        lastSavedText = when.isEmpty() || in.isEmpty() ? when + in : when + " · " + in;
        return lastSavedText;
    }
    static void drawIcon(QPainter& p, int species, QPointF ctr, qreal size)
    {
        if (species <= 0) return;
        const QImage img = GameData::MonIcon(species);
        if (img.isNull() || img.width() < 32 || img.height() < 32) return;
        const qreal dv = PanelStyle::DeviceScale(p);
        MenuIcons::DrawCentred(p, ctr, std::max(1, int(std::lround(size * dv / 32))), img, QRect(0, 0, 32, 32));
    }

    Data data;
    int focus = 0;
    bool padShown = false, running = false;   // running: our Save was sent (the game's save runs)
    QString message, lastSavedText;
    MenuHost::SaveNote noteSeen;   // the Pocket Dimension's note, or the save file's, at the last paint (state())
    bool noteDrawn = false;              // ... and whether that paint showed it
    QString titleDrawn;                  // ... and the new look's title over it
    qint64 savedAt = 0;
    SaveAge saveAge;
    const RomArt* look = nullptr;   // the new look's parts while it is on, else null: asked once a frame (read())
    UiTargets targets;              // the new look's, as last painted
    MenuSaveLook::KeptForm form;    // its card's, from the first paint at rest until the page opens again
    const char* formDrawn = nullptr;   // ... as last painted, for state()
    QRectF saveRect, cancelRect, closeRect, panelRect;
};

DUO_MENU_SCREEN(ScreenSave, "save", MenuSave);
