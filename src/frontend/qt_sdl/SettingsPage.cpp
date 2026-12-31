/*
    Duotone: the Settings page (GPL-3.0, same as melonDS). SettingsPage.h.
*/
#include "SettingsPage.h"

#include <algorithm>
#include <vector>

#include <QFontMetrics>
#include <QJsonArray>
#include <QLineF>
#include <QPainterPath>

#include "Config.h"
#include "EffectsStepDown.h"
#include "FastForward.h"
#include "MenuGadgets.h"
#include "IronEngine.h"
#include "IronStick.h"
#include "KeyBindingsPage.h"
#include "IronStickGame.h"
#include "PanelStyle.h"
#include "SpriteCredits.h"
#include "TouchControls.h"

using namespace melonDS;

void SettingsPage::open(int tab)
{
    openNow = true;
    toTab(tab >= 0 ? std::clamp(tab, 0, Tabs - 1) : tabNow);
}

int SettingsPage::rowCount() const
{
    // (each count here is at most MaxRows: hits.rows' size, SettingsPage.h)
    if (tabNow == 0) return 3;
    if (tabNow == 4) return MoreRows;
    // Controls: the analog stick (IronStick.h), on Android + the controller's buttons, on a phone
    // (or IRON_PHONE_LAYOUT) + the on-screen stick's two rows (TouchControls)
    if (tabNow == 3) return ControlsTouchRow + (TouchControls::PhoneLayout() ? 2 : KeyBindingsPage::Offered() ? 1 : 0);
    if (tabNow == 2) return (IronEngine::DevSwitches() ? GameEngineRow : GamePickLessonRow) + 1 - (hpBoxRowHidden() ? 1 : 0);   // (Engine 12: the engine row is a developer's)
    return WorldLastRow + 1;   // renderer, resolution, polygon splitting, fast-forward speed, VSync (PC), battle effects, the selection's two, place banners, world effects and its pieces
}

bool SettingsPage::buttons(const AppFrame&, u32&, const AppButtons& b)
{
    if (!openNow) return false;
    const u32 pressedNow = b.pressed, held = b.held;
    const u32 BtnA = 1 << 0, BtnB = 1 << 1, Right = 1 << 4, Left = 1 << 5, Up = 1 << 6, Down = 1 << 7;
    if (creditsUp)   // the Credits page: Up / Down scroll (held: keep going), B / A back
    {
        const qreal step = (held & Down) ? 6 : (held & Up) ? -6 : 0;
        if (step != 0) scroll = std::clamp<qreal>(scroll + step * std::max<qreal>(1, pitch / 120), 0, scrollMax);
        if (pressedNow & (BtnB | BtnA)) creditsUp = false;
        if (pressedNow || step != 0) host.redraw();
        return true;
    }
    const u32 BtnL = 1 << 9, BtnR = 1 << 8;
    if (pressedNow & BtnL) toTab((tabNow + Tabs - 1) % Tabs);
    if (pressedNow & BtnR) toTab((tabNow + 1) % Tabs);
    int n = rowCount();
    if ((pressedNow & (Up | Down | Left | Right | BtnA)) && cursorNow < n && !rowsScroll.staysVisible(cursorNow))
    {
        // a drag or the wheel left the cursor out of view: the first press only brings it back, and changes nothing unseen
        cursorNow = rowsScroll.nearestVisible(cursorNow);
        rowsScroll.show(cursorNow);
        if (pressedNow & BtnB) openNow = false;
        host.redraw();
        return true;
    }
    if (pressedNow & Up) cursorNow = (cursorNow + n) % (n + 1);
    else if (pressedNow & Down) cursorNow = (cursorNow + 1) % (n + 1);
    if ((pressedNow & (Up | Down)) && cursorNow < n) rowsScroll.show(cursorNow);
    if (cursorNow < n && (pressedNow & (Left | Right | BtnA)))
    {
        if (change) change(tabNow, settingAt(cursorNow), (pressedNow & Left) ? -1 : +1);
    }
    else if (cursorNow == n && (pressedNow & BtnA)) openNow = false;
    if (pressedNow & BtnB) openNow = false;
    if (pressedNow) host.redraw();
    return true;   // every button is the page's (the shell gives the game none)
}

bool SettingsPage::wantsPoint(QPoint at) const
{
    const int x = at.x(), y = at.y();
    if (hits.close.contains(x, y)) return true;
    return rowAt(at) >= 0;
}

bool SettingsPage::press(QPoint at)
{
    // every touch is the page's while it's open
    host.redraw();
    const int x = at.x(), y = at.y();
    if (creditsUp)   // the Credits page: Back, else a drag scrolls it
    {
        if (creditsBackRect.contains(x, y)) { creditsUp = false; return true; }
        creditsPress.on = true; creditsPress.y0 = y; creditsPress.scroll0 = scroll;
        return true;
    }
    if (hits.close.contains(x, y)) { openNow = false; return true; }
    for (int t = 0; t < Tabs; t++)
        if (tabRects[t].contains(x, y)) { toTab(t); return true; }
    rowsScroll.press(at, hits.list);
    return true;   // taps elsewhere do nothing while it's open
}

void SettingsPage::drag(QPoint at)
{
    if (!creditsUp)
    {
        if (rowsScroll.drag(at)) host.redraw();
        return;
    }
    if (!creditsPress.on) return;   // (the Credits page scrolled by a drag)
    scroll = std::clamp<qreal>(creditsPress.scroll0 - (at.y() - creditsPress.y0), 0, scrollMax);
    host.redraw();
}

void SettingsPage::release(QPoint at, bool lost)
{
    creditsPress.on = false;   // (the drag ends)
    if (!rowsScroll.pressed()) return;
    host.redraw();
    if (lost) { rowsScroll.cancel(); return; }
    if (rowsScroll.lift(at) || creditsUp || !openNow) return;
    // a tap: lifted on the row it was pressed on, near there (a sideways swipe is none)
    const QPointF from = rowsScroll.pressedAt();
    const int row = rowAt(at);
    if (row < 0 || rowAt(from.toPoint()) != row || QLineF(from, at).length() >= rowsScroll.slop()) return;
    cursorNow = row;
    rowsScroll.show(row);     // (one half in view)
    if (change) change(tabNow, settingAt(row), at.x() < hits.rows[row].center().x() ? -1 : +1);
}

int SettingsPage::rowAt(QPoint at) const
{
    for (int i = 0; i < std::min(rowCount(), MaxRows); i++)
        if (hits.rows[i].contains(at)) return i;
    return -1;
}

bool SettingsPage::wheel(int steps)
{
    if (!creditsShown())
    {
        if (!openNow || rowsScroll.maxTop() <= 0) return false;
        rowsScroll.wheel(steps);
        host.redraw();
        return true;
    }
    scroll = std::clamp<qreal>(scroll + steps * pitch * 0.25, 0, scrollMax);
    host.redraw();
    return true;
}

void SettingsPage::paint(QPainter& p, const AppView& v)
{
    if (!facts.cfg) return;   // (before the shell's first frame: no config to show)
    const int winW = v.winW, winH = v.winH;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRect(0, 0, winW, winH), QColor(12, 13, 19, 205));
    QRect card = TouchControls::PhoneLayout() ? PanelStyle::PhoneCard(TouchControls::FullArea(winW, winH).toRect()) : QRect(winW * 0.18, winH * 0.10, winW * 0.64, winH * 0.80);
    PanelStyle::DuoCard(p, card, winH * 0.03);

    const int unit = std::max(12, std::min(card.width() / 16, winH / 22));
    QFont font = p.font();
    if (creditsUp)   // More -> Credits: the page (SpriteCredits::PaintPage), Back to the tabs
    {
        const int hh = TouchControls::PhoneLayout() ? std::max(44, int(unit * 1.5)) : int(unit * 1.5);
        creditsBackRect = QRect(card.right() - unit * 0.6 - unit * 4.2, card.y() + unit * 0.4, unit * 4.2, hh);
        PanelStyle::GameButton(p, creditsBackRect, QColor(96, 104, 128), hh * 0.3);
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(hh * 0.5)));
        p.setFont(font);
        PanelStyle::OutlinedText(p, creditsBackRect, Qt::AlignCenter, "Back");
        PanelStyle::SetGameFont(font, unit);
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(card.x() + unit * 0.6, creditsBackRect.y(), card.width() / 2, hh), Qt::AlignLeft | Qt::AlignVCenter, "CREDITS");
        const QRectF body(card.x() + unit * 0.8, creditsBackRect.bottom() + unit * 0.6, card.width() - unit * 1.6, card.bottom() - creditsBackRect.bottom() - unit * 1.2);
        const qreal k = std::min(winW / 1024.0, winH / 576.0) * (TouchControls::PhoneLayout() ? 1.15 : 1.0);
        const qreal h = SpriteCredits::PaintPage(p, body, scroll, k, facts.rosa, facts.romDir);
        scrollMax = std::max<qreal>(0, h - body.height());
        pitch = body.height() * 0.8;
        if (scroll > scrollMax) scroll = scrollMax;
        if (scrollMax > 0)   // where in the page: a thin bar on the right
        {
            const qreal bh = std::max<qreal>(unit, body.height() * body.height() / (h > 0 ? h : 1));
            const qreal by = body.top() + (body.height() - bh) * (scroll / scrollMax);
            p.fillRect(QRectF(card.right() - unit * 0.45, by, unit * 0.18, bh), PanelStyle::Duo::Dim);
        }
        p.restore();
        return;
    }
    // header: SETTINGS, the tabs, Close
    // (a phone: tabs and Close at least 44 units tall, for a finger)
    QRect head(card.x() + unit * 0.6, card.y() + unit * 0.4, card.width() - unit * 1.2, TouchControls::PhoneLayout() ? std::max(44, int(unit * 1.5)) : int(unit * 1.5));
    hits.close = QRect(head.right() - unit * 4.2, head.y(), unit * 4.2, head.height());
    PanelStyle::GameButton(p, hits.close, QColor(96, 104, 128), head.height() * 0.3);
    PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(head.height() * 0.5)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, hits.close, Qt::AlignCenter, "Close");
    static const char* tabNames[Tabs] = {"Audio", "Video", "Game", "Controls", "More"};
    const int tabW = int(unit * 3.0);   // (five tabs: room for the title)
    for (int t = 0; t < Tabs; t++)
    {
        tabRects[t] = QRect(hits.close.x() - unit / 2 - (Tabs - t) * (tabW + unit / 4), head.y(), tabW, head.height());
        bool on = tabNow == t;
        PanelStyle::GameButton(p, tabRects[t], on ? QColor(72, 136, 232) : QColor(66, 72, 96), head.height() * 0.3);
        PanelStyle::OutlinedText(p, tabRects[t], Qt::AlignCenter, tabNames[t], on ? Qt::white : QColor(180, 184, 200));
    }
    {
        // the title, smaller when the five tabs leave it less room (a narrow window)
        const int room = tabRects[0].x() - head.x() - unit / 2;
        int px = unit;
        for (PanelStyle::SetGameFont(font, px); px > 10 && QFontMetrics(font).horizontalAdvance("SETTINGS") > room; )
            PanelStyle::SetGameFont(font, --px);
        p.setFont(font);
        PanelStyle::OutlinedText(p, QRect(head.x(), head.y(), room, head.height()), Qt::AlignLeft | Qt::AlignVCenter, "SETTINGS");
    }

    Config::Table& cfg = *facts.cfg;
    struct Row { QString name; QString value; bool enabled; int level; };   // level: 0-100 bar, -1 none
    std::vector<Row> rows;
    if (tabNow == 0)
    {
        rows.push_back({"Master volume", "", true, cfg.GetInt("Duotone.MasterVolume")});
        rows.push_back({"Music", "", true, cfg.GetInt("Duotone.MusicVolume")});
        rows.push_back({"Sound effects and cries", "", true, cfg.GetInt("Duotone.EffectsVolume")});
    }
    else if (tabNow == 1)
    {
        bool gl = cfg.GetInt("3D.Renderer") != 0;
        int scale = cfg.GetInt("3D.GL.ScaleFactor");
        const double ff = facts.fastForward ? facts.fastForward->fps() : cfg.GetDouble("FastForwardFPS");
        rows.push_back({"3D renderer", gl ? "OpenGL" : "Software", true, -1});
        rows.push_back({"Internal resolution", QString("%1x  (%2x%3)").arg(scale).arg(256 * scale).arg(192 * scale), gl, -1});
        rows.push_back({"Improved polygon splitting", cfg.GetBool("3D.GL.BetterPolygons") ? "On" : "Off", gl, -1});
        rows.push_back({"Fast forward speed", FastForward::StepNames[FastForward::StepOf(ff)], !(facts.fastForward && facts.fastForward->hostPicks()), -1});
#ifndef __ANDROID__
        rows.push_back({"VSync", cfg.GetBool("Screen.VSync") ? "On" : "Off", true, -1});
#endif
        // screen effects with the shared shaders (IronFx.h; OpenGL only)
        rows.push_back({"Battle effects", cfg.GetBool("Duotone.BattleEffects") ? "On" : "Off", true, -1});
        // the selection (MenuStyle::DrawSelection): running round the edge or still; whose colours
        rows.push_back({"Animated selection", cfg.GetBool("Duotone.AnimatedSelection") ? "On" : "Off", true, -1});
        rows.push_back({"Selection colour", cfg.GetBool("Duotone.SelectionClassic") ? "Classic steel blue" : "My character", true, -1});
        rows.push_back({"Duotone place banners", cfg.GetBool("Duotone.PlaceBanners") ? "On" : "Off", true, -1});
        rows.push_back({"World effects", WorldNames[gl ? EffectsStepDown::Now(cfg) : WorldLooks::Off], gl, -1});
        for (int row = WorldRow + 1; row <= WorldLastRow; row++)
        {
            const WorldLooks::Piece piece = PieceOfRow(row);
            const int choice = EffectsStepDown::Choice(cfg, piece);
            rows.push_back({PieceNames[piece], choice == WorldLooks::Same ? "Same as World effects" : WorldNames[choice], EffectsStepDown::Matters(cfg), -1});
        }
    }
    else if (tabNow == 4)
    {
        // More (the fold, 2026-12-02): a bug report for the players; a developer's tools
        rows.push_back({"Debug report (for a bug report)", "Save", true, -1});
        rows.push_back({"Battle log (the last engine battles)", "Save", true, -1});
        rows.push_back({"Credits (sprites, code, licences)", "Open", true, -1});
#ifndef IRON_RELEASE
        const bool field = host.game().field;   // (on the map: no battle)
        rows.push_back({"Test battles (developer)", "Open", field, -1});
        rows.push_back({facts.devRoom ? "Leave dev room (developer)" : "Dev room (developer)", "Go", field, -1});
        rows.push_back({"Capture 2 s of frames (developer)", "Start", true, -1});
        rows.push_back({"Play the prologue (developer)", "Play", true, -1});   // (the opening, OpeningScreen.h)
#endif
    }
    else if (tabNow == 3)
    {
        // the analog stick (IronStick.h, docs/CONTROLLER.md)
        const IronStick::Settings st = IronStick::Current();
        rows.push_back({"Analog stick (moves, walks menus)", st.stick ? "On" : "Off", true, -1});
        rows.push_back({"Stick", st.side ? "Right" : "Left", st.stick, -1});
        rows.push_back({"Dead zone", QString("%1%").arg(int(st.deadzone * 100 + 0.5f)), st.stick, -1});
        rows.push_back({"Light push turns, full push runs", st.strength ? "On" : "Off", st.stick, -1});
        rows.push_back({"Fast forward: one tap = one tile", st.exactFF ? "On" : "Off", true, -1});
#ifdef __ANDROID__
        // a controller on Android (DuotoneActivity.java; docs/CONTROLLER.md "Android"): A B X Y by
        // place like the DS (A right, B bottom) or by their letters; the on-screen buttons hidden
        // while one is in use (a touch where they were brings them back)
        rows.push_back({"Controller A B X Y", st.padByLabel ? "By letter" : "By place (like the DS)", true, -1});
        rows.push_back({"Hide on-screen buttons with a controller", st.padHidesTouch ? "On" : "Off", true, -1});
#endif
        if (KeyBindingsPage::Offered()) rows.push_back({"Keys and buttons (keyboard, controller)", "Change", true, -1});   // (ControlsKeysRow)
        if (TouchControls::PhoneLayout())
        {
            // the phone's left side: the D-pad or an on-screen stick (TouchControls, docs/CONTROLLER.md
            // "The on-screen stick")
            static const char* modes[3] = {"D-pad", "Stick (where you touch)", "Stick (stays put)"};
            rows.push_back({"On-screen left", modes[std::clamp(st.touchStick, 0, 2)], true, -1});
            if (TouchControls::NewLook()) rows.push_back({"Button look", st.touchSolid ? "Solid" : "See-through", true, -1});
            else rows.push_back({"Stick look", st.touchLook ? "Duo" : "Glass", st.touchStick != 0, -1});
        }
    }
    else
    {
        rows.push_back({"Skip the title (straight into the game)", cfg.GetBool("Duotone.SkipTitle") ? "On" : "Off", true, -1});
        // the battle screen's targets: on the HP boxes (tap a glowing one), or as pills next to
        // the big circle (the user's two designs, 2026-12-01)
        rows.push_back({"Targets next to the circle", cfg.GetBool("Duotone.TargetsByCircle") ? "On" : "Off", true, -1});
        // direct battle controls: the battle screen's choices go straight into the battle (off =
        // taps on the game's own touch screen, docs/BATTLE_PANEL_DIRECT.md)
        rows.push_back({"Direct battle controls", cfg.GetBool("Duotone.DirectBattle") ? "On" : "Off", true, -1});
        // the battle's HP boxes (with their bars, text and party balls): bigger on a phone (GameHpBoxRow)
        if (!hpBoxRowHidden())
        {
            static const char* sizes[5] = {"Auto", "Small", "Normal", "Large", "Extra large"};
            const int v = std::clamp(cfg.GetInt("Duotone.HpBoxSize"), 0, 4);
            QString t = sizes[v];
            if (v == 0) t += facts.hpScale > 1.1 ? "  (Large)" : "  (Normal)";
            rows.push_back({"HP box size", t, true, -1});
        }
        // hold a Pokemon's sprite (summary, battle) for a card with who made it (SpriteCredits.h);
        // the Credits page (More) shows them either way
        rows.push_back({"Hold a sprite to see its artists", cfg.GetBool("Duotone.SpriteCredits") ? "On" : "Off", true, -1});
        // the map's Yes / No, choice lists, item card and heal note in the Duotone look (FieldPopups.h);
        // off = the game's own look (white menus)
        rows.push_back({"Duotone popups", cfg.GetBool("Duotone.FieldPopups") ? "On" : "Off", true, -1});
        // Pick four's question and tutorial (PickLesson.h), asked once a save: asked again (GamePickLessonRow)
        rows.push_back({"Show the pick-four tutorial again", facts.pickLessonAnswered ? "Show again" : "Shows before your next pick",
                        facts.pickLessonAnswered, -1});
        // the battle engine (docs/BATTLE_ENGINE.md): a developer's switch since Engine 12 (players
        // always battle on the engine); off = the game's own battle code ("Game rules")
#ifndef IRON_RELEASE   // (not in the player build: tools/release/check.py DEV_STRINGS)
        if (IronEngine::DevSwitches())
            rows.push_back({"Battles on the engine (developer)", cfg.GetBool("Duotone.EngineBattles") ? "On" : "Off", true, -1});
#endif
    }
    const int n = rowCount(), shown = std::min(n, MostShown);
    QRect body = card.adjusted(unit * 0.6, unit * 2.6, -unit * 0.6, -unit * 1.6);
    int rh = std::min(int(unit * 2.4), (body.height() - unit) / std::max(5, shown) - unit / 3);
    if (TouchControls::PhoneLayout())   // under the taller header, the rows as tall as fit (~45 units on the user's phone)
    {
        body = QRect(body.x(), head.bottom() + 1 + unit / 2, body.width(), card.bottom() - unit * 1.4 - head.bottom() - unit / 2);
        rh = std::min(int(unit * 2.6), body.height() / std::max(5, shown) - unit / 3);
    }
    for (QRect& r : hits.rows) r = QRect();
    hits.values.clear();
    for (const Row& row : rows) hits.values.append(row.value);
    if (cursorNow > n) cursorNow = n;
    const int rowStep = rh + unit / 3;
    hits.list = QRect(body.x(), body.y(), body.width(), shown * rowStep);
    rowsScroll.layout(rowStep, shown, n);
    rowsScroll.step();
    p.save();
    if (rowsScroll.maxTop() > 0)    // (the cursor's ring reaches 8 pixels round its row)
    {
        const QRectF track(card.right() - unit * 0.45, hits.list.y(), unit * 0.18, hits.list.height() - unit / 3);
        p.fillRect(rowsScroll.thumb(track, unit), PanelStyle::Duo::Dim);
        p.setClipRect(hits.list.adjusted(-8, -8, 8, 8 - unit / 3));
    }
    for (int i = rowsScroll.top(); i < n && i < rowsScroll.top() + rowsScroll.drawCount() && i < int(rows.size()) && i < MaxRows; i++)
    {
        const Row& rw = rows[i];
        QRect r(body.x(), body.y() + (i - rowsScroll.top()) * rowStep - int(rowsScroll.offsetPx()), body.width(), rh);
        hits.rows[i] = r & hits.list;
        PanelStyle::GameButton(p, r, rw.enabled ? QColor(72, 96, 152) : QColor(70, 72, 84), rh * 0.3, rw.enabled);
        PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(10), int(rh * 0.38)));
        p.setFont(font);
        QRect in = r.adjusted(rh * 0.4, 0, -rh * 0.4, 0);
        PanelStyle::OutlinedText(p, in, Qt::AlignLeft | Qt::AlignVCenter, rw.name, rw.enabled ? Qt::white : QColor(160, 160, 170));
        if (rw.level >= 0)
        {
            // a level bar of ten steps between the arrows, the percentage after it
            QFontMetrics fm(font);
            const int pctW = fm.horizontalAdvance("100%  ▶"), arrowW = fm.horizontalAdvance("◀  ");
            const int barW = std::min(int(in.width() * 0.42), int(unit * 9)), barH = int(rh * 0.34);
            QRect bar(in.right() - pctW - barW, r.center().y() - barH / 2, barW, barH);
            PanelStyle::OutlinedText(p, QRect(bar.x() - arrowW, in.y(), arrowW, in.height()), Qt::AlignLeft | Qt::AlignVCenter, "◀", QColor(255, 224, 120));
            const qreal step = (bar.width() - 9 * 2.0) / 10;
            p.save();   // (the brush and pen go back after: the next row's button would take them)
            for (int k = 0; k < 10; k++)
            {
                QRectF b(bar.x() + k * (step + 2), bar.y(), step, bar.height());
                bool lit = k < rw.level / 10;
                p.setPen(Qt::NoPen);
                p.setBrush(lit ? QColor(64, 200, 255) : QColor(40, 46, 66));
                p.drawRoundedRect(b, 2, 2);
            }
            p.restore();
            PanelStyle::OutlinedText(p, QRect(bar.right() + unit / 3, in.y(), pctW, in.height()), Qt::AlignLeft | Qt::AlignVCenter,
                                     QString("%1%  ▶").arg(rw.level), QColor(255, 224, 120));
        }
        else
        {
            QString v = tabNow == 4 || (tabNow == 3 && i == ControlsKeysRow && KeyBindingsPage::Offered()) ? rw.value + "  ▶" : QString("◀  %1  ▶").arg(rw.value);   // (More: actions)
            PanelStyle::OutlinedText(p, in, Qt::AlignRight | Qt::AlignVCenter, v, rw.enabled ? QColor(255, 224, 120) : QColor(150, 150, 160));
        }
        if (i == cursorNow)
        {
            QPainterPath hl;
            hl.addRoundedRect(r.adjusted(-5, -5, 5, 5), rh * 0.3 + 5, rh * 0.3 + 5);
            p.setPen(QPen(PanelStyle::Duo::Pink, 5));
            p.setBrush(Qt::NoBrush);
            p.drawPath(hl);
        }
    }
    p.restore();
    if (cursorNow == n)
    {
        QPainterPath hl;
        hl.addRoundedRect(hits.close.adjusted(-4, -4, 4, 4), head.height() * 0.3 + 4, head.height() * 0.3 + 4);
        p.setPen(QPen(PanelStyle::Duo::Pink, 4));
        p.setBrush(Qt::NoBrush);
        p.drawPath(hl);
    }
    PanelStyle::SetGameFont(font, std::max(PanelStyle::MinTextPx(9), int(unit * 0.55)));
    p.setFont(font);
    PanelStyle::OutlinedText(p, QRect(card.x(), card.bottom() - unit * 1.3, card.width(), unit), Qt::AlignCenter,
                             "Tap the left half: less, the right half: more    L / R: tabs    B: close", QColor(220, 220, 230));
    p.restore();
}

QJsonObject SettingsPage::state() const
{
    QJsonArray at;
    for (int i = 0; i < std::min(rowCount(), MaxRows); i++) at.append(MenuGadgets::RectJson(hits.rows[i]));
    return QJsonObject{{"open", openNow}, {"tab", tabNow}, {"cursor", cursorNow}, {"rows", rowCount()}, {"credits", creditsShown()},
                       {"rows_at", at}, {"values", QJsonArray::fromStringList(hits.values)}, {"scroller", rowsScroll.json()}, {"close", MenuGadgets::RectJson(hits.close)}};
}

QString SettingsPage::act(const QJsonObject& args)
{
    return QString("the Settings page has no act '%1' (control settings opens a tab)").arg(args["act"].toString());
}
