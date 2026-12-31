/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): the panel itself.
    Its part of the control port's "state", the start and end of a paint, the level-up card's place,
    the player's theme. The rest of the class is in BattlePanelInput.cpp, BattlePanelNumbers.cpp,
    BattlePanelBoxes.cpp, BattlePanelUpright.cpp, BattlePanelWide.cpp, BattlePanelSide.cpp,
    BattlePanelDirect.cpp, BattleApp.cpp and BattleRead.cpp (docs/EMULATOR_BATTLE_UI.md).
    Members of BattlePanel (BattlePanel.h).
*/

#include <algorithm>
#include <cmath>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainterPath>

#include "BattlePanel.h"
#include "AffixHelp.h"
#include "EmuInstance.h"
#include "GameData.h"
#include "IRONDIRC_reader.h"
#include "IronDebug.h"
#include "IronEngine.h"
#include "NDS.h"
#include "PanelStyle.h"
#include "SpriteCredits.h"
#include "BattlePanelParts.h"

using namespace PanelStyle;

const PanelStyle::PlayerTheme& PanelStyle::ThemeFor(int sex)
{
    auto make = [](bool rosa) {
        const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
        return PlayerTheme{t.you, t.youLight, t.primary, t.youDark, t.onAccent, t.selection, t.selectionDeep, t.selectionRim, t.selectionPale, t};
    };
    static const PlayerTheme nate = make(false), rosa = make(true);
    return sex == 1 ? rosa : nate;
}


// The level-up card (LevelUpCard.h) above `above` (its bottom left and width) at the battle
// screen's scale k; the shell keeps redrawing while it slides and lists where it was drawn
void BattlePanel::paintLevelUp(QPainter& p, const QRectF& above, qreal k)
{
    levelUp.setPlace({above, k, &theme(), picture == AppPicture::Window, picture == AppPicture::Shot, host.clock().nowMs()});
    levelUp.paint(p, MenuStyle::MakeCanvas(int(paintWin.width()), int(paintWin.height()), PhoneLayout()), menus, picture != AppPicture::Recording);
    if (levelUp.sliding()) msgFading = true;   // (keeps the window redrawing)
    if (!levelUp.drawn().isNull()) drawnPart("levelup", levelUp.drawn());
}

QJsonArray BattlePanel::shotParts()
{
    QJsonArray a;
    for (const auto& [n, r] : shotPartsKept)
        a.append(QJsonArray{n, std::round(r.x() * 10) / 10, std::round(r.y() * 10) / 10, std::round(r.width() * 10) / 10, std::round(r.height() * 10) / 10});
    return a;
}
// (moved from the shell's file, Refactor 6b: the battle panel's own)
void BattlePanel::champDemoFrame(NDS* nds, State& s)
{
    static const bool envOff = qEnvironmentVariableIntValue("IRON_NO_BIANCA") == 1;
    const bool on = !envOff && !(host.game().gameSettings & NewGameSetup::NoAffixes);
    std::vector<QRectF> boxes;
    if (s.battleLoaded && (champDemo.champion() || champDemo.showing()))
    {
        SpriteBox box[SpriteSlots];
        spriteBoxes(nds, box);
        for (const SpriteBox& b : box)
            if (b.n > 0) boxes.push_back(QRectF(b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0));
    }
    const QString msg = s.showMessage && s.messageLen > 0
                        ? FlatText(QString::fromUtf16(reinterpret_cast<const char16_t*>(s.message), s.messageLen)) : QString();
    const bool was = champDemo.showing();
    champDemo.frame(nds, s.battleLoaded, on, s.showMessage, msg, boxes);
    if (!was && champDemo.showing())
        IronDebug::Event(inst ? inst->getInstanceID() : 0, "fx", "bianca: the demo's Champion %d", champDemo.species());
    // (the catch is the game's own script, not a battle on the engine: its Purrloin's place comes from here)
    if (champDemo.champion()) stageNext.places = {{WildPosition, DemoMon, false}};
    if (was || champDemo.showing()) host.redraw();
}

u32 BattlePanel::MessageHash(const State& s)
{
    u32 h = 2166136261u ^ u32(s.messageLen);
    for (int i = 0; i < s.messageLen && i < 256; i++) h = (h ^ s.message[i]) * 16777619u;
    return h;
}

// The battle's part of the control port's "state" (tests, tools/debug): what the panel shows,
// the direct controls, the battle's message as plain text, the buttons as last painted, the
// engine's numbers. Moved out of AppShell::controlState (Refactor 6b step 4); the shell calls it
// with its lock held. JSON objects keep their keys sorted, so where the shell calls it changes nothing.
void BattlePanel::controlState(QJsonObject& o, NDS* nds)
{
    o["ball_out"] = state.ballOut;   // a thrown Poke Ball on the field (its OBJs shown, the text box at the top)
    o["text_box_top"] = msgTop;
    o["panel"] = ModeName(state.mode);
    if (Asks(state.mode)) o["question"] = question();
    o["bag_or_party_screen"] = state.subMenu;
    o["engine_ending"] = state.engineEnding;   // the engine's closing: the game waits for A (tap anywhere = A)
    o["replacement"] = faintShown;   // one of our Pokemon fainted: the game's party screen asks for the next
    // direct battle controls (docs/BATTLE_PANEL_DIRECT.md): this choice is answered straight into
    // the battle; the game's verdicts; a replacement asked through our Pokemon panel
    o["direct"] = state.direct;
    o["replace"] = state.replace;
    o["can_back"] = state.canBack;   // Back on this action menu: the previous Pokemon chooses again
    o["poke_idx"] = state.pokeIdx;
    o["actions_off"] = QJsonArray{actionOff(0), actionOff(1), actionOff(2), actionOff(3)};   // Fight, Bag, Pokemon, Run greyed
    if (state.direct)
    {
        QJsonArray flags, usable;
        for (int i = 0; i < 6; i++) flags.append(int(state.partyFlags[i]));
        for (const Move& m : state.moves) usable.append(m.id && !m.locked);
        QJsonArray bag;
        for (int i = 0; i < state.dbagCount; i++)
            bag.append(QJsonObject{{"item", state.dbag[i].item}, {"count", state.dbag[i].count}, {"use", state.dbag[i].use},
                                   {"targets", state.dbag[i].targets}, {"usable", directItemUsable(state.dbag[i].item)}});
        o["direct_info"] = QJsonObject{{"party_flags", flags}, {"moves_usable", usable}, {"can_switch", state.canSwitch},
                                       {"can_run", state.canRun}, {"run_asks", state.runAsks}, {"can_bag", state.canBag}, {"can_ball", state.canBall}, {"ball_foes", int(state.ballFoes)}, {"ball_foe_pick", directBallItem >= 0}, {"run_refuses_items", state.runRefusesItems},
                                       {"can_back", state.canBack}, {"poke_idx", state.pokeIdx},
                                       {"struggle", state.struggle}, {"bag_ready", state.bagReady}, {"bag", bag},
                                       {"repl_count", state.replCount}, {"repl_picked", state.replPicked},
                                       {"ether_member", directEtherMember}, {"ask", int(dirc.ask)}, {"sent", int(dirc.sent)},
                                       {"field", dirc.fieldState()},
                                       {"target_ids", [&] { QJsonArray f; for (int i = 0; i < Targets6; i++)
                                           f.append(QJsonArray{state.targets[i].valid, QString::number(state.targets[i].ptr, 16), int(state.targets[i].id)}); return f; }()}};
    }
    if (const u32 mb = dirc.addr())   // what direct.cpp saw (debugging)
        o["direct_mb"] = QJsonObject{{"addr", QString::number(mb, 16)}, {"enabled", int(Rd32(nds, mb + Dirc::OffEnabled))},
                                     {"ask", int(Rd32(nds, mb + Dirc::OffAsk))}, {"done", int(Rd32(nds, mb + Dirc::OffDone))},
                                     {"waiting", int(Rd8(nds, mb + Dirc::OffWaiting))}, {"repl_ask", int(Rd32(nds, mb + Dirc::OffReplAsk))},
                                     {"repl_waiting", int(Rd8(nds, mb + Dirc::OffReplWaiting))}, {"repl_calls", int(Rd32(nds, mb + Dirc::OffReplCalls))},
                                     {"repl_cmd", int(Rd8(nds, mb + Dirc::OffReplCmd))}, {"ball_why", int(Rd8(nds, mb + Dirc::OffBallWhy))},
                                     {"next_ask", int(Rd32(nds, mb + Dirc::OffNextAsk))}, {"next_waiting", int(Rd8(nds, mb + Dirc::OffNextWaiting))}};
    const QString msg = GameData::Plain(state.message, std::min(state.messageLen, 256), '\n');   // (GameData::Plain)
    o["message"] = state.showMessage ? msg : QString();
    o["message_raw"] = msg;   // the battle's message buffer, shown or not (debugging)
    o["message_printed"] = state.messagePrinted;   // how far the game's printer is (-1: the whole message; the text speed)
    o["message_len"] = state.messageLen;
    // the sideways battle screen's message box fade (0 .. 1) and the buttons' dimming: also during
    // the battle's intro (Go! ...), before the menu is found
    if (host.game().inBattle || host.game().battleLoaded) { o["panel_text_alpha"] = msgAlpha; o["panel_button_alpha"] = btnAlpha; }
    if (host.game().inBattle || host.game().battleLoaded)
    {
        auto rf = [](const QRectF& r) { return QJsonArray{std::round(r.x() * 10) / 10, std::round(r.y() * 10) / 10, std::round(r.width() * 10) / 10, std::round(r.height() * 10) / 10}; };
        o["ff"] = QJsonObject{{"rect", rf(ffRect)}, {"on", ffOn}, {"locked", ffLocked}, {"speed", ffSpeed},
                              {"fps", inst ? inst->curFPS : 0.0}, {"hint", host.clock().nowMs() < ffHintUntil}};
        QJsonArray parts;
        for (const auto& [n, r] : drawnParts) parts.append(QJsonArray{n, rf(r)[0], rf(r)[1], rf(r)[2], rf(r)[3]});
        o["drawn_parts"] = parts;
        QJsonArray tabs;   // the ability tabs shown (also during the intro, before the menu)
        for (const AbilityTab& t : abilityTabs)
            tabs.append(QJsonObject{{"side", t.side ? "foe" : "ours"}, {"who", t.who}, {"ability", t.ability}, {"out", t.outMs != 0}});
        o["ability_tabs"] = tabs;
        o["foe_layer"] = QJsonObject{{"use", BattleLayers::Name(foeLayer)}, {"hidden", foeLayerHidden}};   // (BattleLayers.h)
        o["levelup"] = levelUp.state();   // (LevelUpCard.h)
    }
    if (host.game().inBattle)
    {
        o["choosing"] = displayName(state.species, state.nick);
        o["chooser"] = state.chooser;   // our field position choosing: 0 left, 1 right, 2 centre (a triple)
        o["triple"] = state.triple;
        o["cursor"] = state.cursor;   // the controller's highlight: 0-5, 6 Back, 7 Shift, 8 Mega, -1 none
        // the Mega button (battles on the engine): shown, on, where it was painted (window px)
        {
            o["mega"] = QJsonObject{{"can", state.canMega}, {"on", state.megaOn}, {"used", megaUsed}, {"taken", state.megaTaken},
                                    {"rect", QJsonArray{megaRect.x(), megaRect.y(), megaRect.width(), megaRect.height()}}};
        }
        // the battle panel's buttons as last painted in the window (tests tap them with panel_click):
        // the 2 x 2 grid (Fight / Bag / Pokemon / Run, the moves, or the targets; 6 in a triple), Back, Shift
        {
            auto rect = [](const QRect& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
            QJsonArray b;
            for (const QRect& r : buttonRects) b.append(rect(r));
            o["panel_buttons"] = QJsonObject{{"grid", b}, {"back", rect(backRect)}, {"shift", rect(shiftRect)}};
            o["panel_cursor"] = state.cursor;   // the controller's highlight (grid index; -1 hidden, else Back / Shift / Mega)
            // the sideways battle screen: the message box's fade (0 .. 1), the buttons' dimming,
            // each side's party balls (0 none, 1 able, 2 fainted, 0x10 | status), the setting
            o["panel_wide"] = !battleUpright;
            o["hp_scale"] = hsShown;
            o["text_box"] = QJsonArray{wideTextRect.x(), wideTextRect.y(), wideTextRect.width(), wideTextRect.height()};   // (empty: none)   // the HP boxes' size as painted (Settings, Game "HP box size", fitted per moment)
            o["move_held"] = heldMove() >= 0 && heldShown ? QJsonValue(heldMove()) : QJsonValue();   // a move held for its details
            o["box_held"] = heldButton >= BoxButton && heldShown;   // an HP box held long enough: letting go uses nothing
            o["move_described"] = describedMove();   // the move whose details show (-1: none)
            o["targets_by_circle"] = targetsByCircle;
            o["panel_mega_rect"] = rect(megaRect);
            QJsonArray balls;
            for (int side = 0; side < 2; side++)
            {
                QJsonArray b6;
                for (int k = 0; k < 6; k++) b6.append(int(state.balls[side][k]));
                balls.append(b6);
            }
            o["balls"] = balls;
            // the Bag / Pokemon panels (tests): what's open, the parts' tap areas (window px, id), the data
            QJsonArray hits, party, bag;
            QJsonArray drawn;   // (the same parts as the window last drew them: tests check they match)
            for (const auto& [r, id] : sideHits()) hits.append(QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height()), id});
            for (const auto& [r, id] : sideDrawn) drawn.append(QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height()), id});
            for (const auto& c : state.party) party.append(c.valid ? QJsonObject{{"species", c.m.species}, {"hp", c.m.hp}, {"out", c.out}, {"egg", c.egg}, {"gender", c.m.gender}} : QJsonObject());
            for (int c = 0; c < 4; c++)
            {
                QJsonArray items;
                for (int i = 0; i < state.bagCount[c]; i++) items.append(QJsonArray{state.bag[c][i].item, state.bag[c][i].count});
                bag.append(items);
            }
            o["side_panel"] = QJsonObject{{"open", int(sidePanel)}, {"cat", sideCat}, {"page", sidePage}, {"item", sideItem}, {"mon", sideMon},
                                          {"use_item", sideUseItem}, {"driving", int(drive.size())}, {"hidden", driveHidden}, {"sliding", sideSliding}, {"sex", playerSex},
                                          {"cursor", sideCursor}, {"cursor_id", sideCursorId()}, {"hits", hits}, {"drawn", drawn}, {"party", party}, {"bag", bag},
                                          // (debugging the drive: the step it's on, its frames, the touch screen's change % / still frames)
                                          {"drive", drive.empty() ? QJsonArray() : QJsonArray{drive.front().kind, drive.front().timer, drive.front().tries}},
                                          {"watch", QJsonArray{driveWatch.changed, driveWatch.stillFrames, driveWatch.quietFrames, driveWatch.lastPct}}};
        }
        if (ram.slot) o["chooser_byte"] = int(Rd8(nds, ram.slot - ChooserFromSlot));   // (debugging)
        o["screen"] = QString::number(state.screen, 16); o["sub"] = int(state.sub); o["script"] = int(script.size());
        if (ram.messageHolder) o["choosing_record"] = QString::number(Rd32(nds, ram.messageHolder + MessageFromRecordPtr), 16);
        o["our_active"] = QJsonArray{QString::number(ram.ourActive[0], 16), QString::number(ram.ourActive[1], 16), QString::number(ram.ourActive[2], 16)};
        QJsonArray moves;
        for (const Move& m : state.moves)
        {
            const std::optional<MoveInfo> it = moveOf(m.id);
            moves.append(m.id ? QString::fromStdString(it ? it->name : std::to_string(m.id)) : QString());
        }
        o["moves"] = moves;
        QJsonArray locked;   // greyed: the game or the engine refuses it (tests; with the direct controls off too)
        for (const Move& m : state.moves) locked.append(m.locked);
        o["moves_locked"] = locked;
        // Engine 7: the engine's numbers (tests): per move slot, per panel target slot
        o["engine_numbers"] = state.engine;   // ("engine" is the shared battle's state)
        if (state.engine)
        {
            QJsonArray cells;
            for (int k = 0; k < 4; k++)
            {
                QJsonArray row;
                for (int i = 0; i < Targets6; i++)
                {
                    const EngineCell& c = state.cells[k][i];
                    QJsonObject o2{{"reach", bool(c.flags & 2)}};
                    if (c.flags & 32) o2["eff"] = c.eff4 / 4.0;
                    if (c.flags & 1) { o2["min_pct"] = c.minPct10 / 10.0; o2["max_pct"] = c.maxPct10 / 10.0; o2["ko"] = bool(c.flags & 4); o2["can_ko"] = bool(c.flags & 8); }
                    if (c.flags & (CellSub | CellBlocked | CellDisguise)) o2["tag"] = engineTag(c);
                    row.append(o2);
                }
                cells.append(row);
            }
            o["engine_cells"] = cells;
            o["engine_field"] = QJsonArray{QString::fromUtf8(state.fieldAll), QString::fromUtf8(state.fieldOurs), QString::fromUtf8(state.fieldTheirs)};
            QJsonArray st;
            for (int i = 0; i < Targets6; i++)
            {
                QJsonArray g;
                for (int k = 0; k < 7; k++) g.append(int(state.targets[i].stages[k]) - 6);
                st.append(QJsonObject{{"valid", state.targets[i].valid}, {"types", QJsonArray{state.targets[i].types[0], state.targets[i].types[1]}},
                                      {"status", state.targets[i].status}, {"stages", g}});
            }
            o["engine_mons"] = st;
        }
        QJsonArray field;
        for (const Mon& t : state.targets)
            if (t.valid) field.append(QString("%1 %2/%3").arg(displayName(t.species, t.nick)).arg(t.hp).arg(t.maxHP));
        o["on_field"] = field;
        // Engine 9: each Pokemon on the field's tier word as the HP box shows it ("" = plain)
        QJsonArray tiers;
        for (const Mon& t : state.targets)
            if (t.valid) tiers.append(QString("%1 %2").arg(displayName(t.species, t.nick)).arg(TierName(t.rarity)).trimmed());
        o["tiers"] = tiers;
        QJsonArray caught;   // the foes on the field, the new look's mark on their boxes
        for (int i : {0, 1, FoeCentre})
            if (state.targets[i].valid) caught.append(QJsonObject{{"id", state.targets[i].id}, {"species", state.targets[i].species}, {"caught", state.targets[i].caught}});
        o["foes_caught"] = caught;
        if (state.mode == Targets)
        {
            QJsonArray allowed;
            for (int i = 0; i < (state.triple ? Targets6 : 4); i++) allowed.append(bool(state.allowed[i]));
            // panel order: foe left, foe right, ours, the partner's (a triple: foe left, foe right,
            // ally left, ally right, foe centre, ally centre)
            o["targets_allowed"] = allowed;
        }
    }
    o["vs"] = state.vs;
    o["waiting_partner"] = state.waitingPartner;
    {
        // Engine 9: the HP boxes' tap areas and the open affix pop-up
        QJsonArray boxes;
        for (const auto& [r, id, ours] : hpBoxRects)
            boxes.append(QJsonObject{{"id", id}, {"ours", ours}, {"rect", QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}}});
        o["hp_boxes"] = boxes;
        o["affix_view"] = QJsonDocument::fromJson(QByteArray::fromStdString(affixJson)).array();   // (the host's view, as read)
        o["synced"] = QJsonDocument::fromJson(QByteArray::fromStdString(syncedJson)).array();   // level sync: the "Synced" marks
        QJsonArray field;   // the Pokemon on the field as their HP boxes show them (panel order)
        for (const Mon& m : state.targets)
            if (m.valid)
                field.append(QJsonObject{{"id", m.id}, {"species", m.species}, {"level", m.level}, {"hp", m.hp},
                                         {"max_hp", m.maxHP}, {"synced", m.synced}});
        o["field_mons"] = field;
        o["bars_hover"] = QJsonObject{{"id", barsHover.id}, {"waiting", barsHover.waiting}, {"opened", detailsHovered}};   // the mouse on a Pokemon's bars
        o["details_of"] = affixPopup;   // whose details are open (-1 nobody's); affix_popup says more of one with affixes, and is null for a plain one
        auto it = affixPopup >= 0 ? affixInfo.find(affixPopup) : affixInfo.end();
        if (it != affixInfo.end())
        {
            QJsonArray names;
            QJsonArray lines;   // (as each says itself now)
            for (const AffixLines::Line& l : it->second.affixes)
            {
                names.append(l.plain.name);
                lines.append(AffixLines::Json(l.shown(affixNumbers(int(lines.size())))));
            }
            QJsonObject rows;   // where those with numbers to see are (window pixels), by their place
            for (size_t i = 0; i < affixAsked.places().size(); i++)
                if (const QRectF& at = affixAsked.places()[i]; !at.isEmpty())
                    rows[QString::number(i)] = QJsonArray{int(at.x()), int(at.y()), int(at.width()), int(at.height())};
            const QRectF r = affixPopupRect;
            o["affix_popup"] = QJsonObject{{"id", affixPopup}, {"tier", TierName(it->second.rarity)}, {"affixes", names}, {"big", affixPopupBig},
                                           {"lines", lines}, {"rows", rows}, {"help", rows.isEmpty() ? QString() : AffixLines::HelpFor(host.affixKey(), "an affix").full()},
                                           {"who", affixWho(it->second)},
                                           {"rect", QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}}};
        }
        else o["affix_popup"] = QJsonValue();
    }
}

// A debug report's line (AppShell::saveReport, in battle): which Pokemon the panel thinks is
// choosing and where it found that, for reports like "the moves were another Pokemon's". (Reads
// the emulator thread's `ram` from the GUI thread, as the shell's report always did: numbers for
// a person to read, never acted on.)
void BattlePanel::reportLine(int id) const
{
    IronDebug::Event(id, "panel", "report: choosing species %u (chooser %u, mode %d) rec0 %08x ourActive %08x %08x "
                     "frontTable %08x pokeCon %08x (client %d, style %d) battleMailbox %08x ourParty %08x moves %u %u %u %u",
                     unsigned(state.species), unsigned(state.chooser), int(state.mode), ram.rec0, ram.ourActive[0], ram.ourActive[1], ram.frontTable, ram.mbPokeCon,
                     ram.mbMyClient, ram.mbStyle, ram.btlMb, ram.ourParty, unsigned(state.moves[0].id),
                     unsigned(state.moves[1].id), unsigned(state.moves[2].id), unsigned(state.moves[3].id));
}

void BattlePanel::creditsState(QJsonObject& sc) const
{
    QJsonArray spr;
    for (const CreditSprite& c : creditSprites)
    {
        const QRectF w = topScreen.mapRect(c.ds);
        spr.append(QJsonObject{{"species", c.species}, {"form", c.form}, {"shiny", c.shiny}, {"ours", c.ours},
                               {"rect", QJsonArray{w.x(), w.y(), w.width(), w.height()}}});
    }
    sc["battle_sprites"] = spr;
    sc["holding"] = spriteHold.on;
    if (spriteHold.shown)
    {
        const SpriteCredits::Card card = SpriteCredits::CardFor(spriteHold.who.species, spriteHold.who.form, spriteHold.who.ours, spriteHold.who.shiny, false);
        sc["card"] = QJsonObject{{"species", spriteHold.who.species}, {"subtitle", card.subtitle},
                                 {"lines", QJsonArray::fromStringList(card.lines)}, {"ours", card.ours}};
    }
}

// The start of the shell's paint(): last paint's tap areas and painted parts are forgotten (each is
// set again as the battle paints, or stays empty when it doesn't). upright = the window is taller
// than wide. Moved out of AppShell::paint (Refactor 6b step 4).
void BattlePanel::beginPaint(const AppView& v)
{
    const QSize size(v.winW, v.winH);
    picture = v.picture;
    paintNow = size;
    onPhone = v.phone;
    if (picture == AppPicture::Window) lookShown = false;   // (paintLook)
    if (picture != AppPicture::Recording) paintWin = size;
    battleUpright = size.height() > size.width();   // (dock(): the battle UI across the lower part, big)
    for (auto& r : buttonRects) r = QRect();
    if (picture != AppPicture::Recording) { drawnParts.clear(); if (picture != AppPicture::Shot) ffRect = QRectF(); }   // (set again as the battle screen paints)
    if (picture != AppPicture::Recording) hpBoxRects.clear();   // (Engine 9: the HP boxes' tap areas, set again as they're painted)
    if (picture == AppPicture::Window) sideDrawn.clear();   // (tests: the Bag / Pokemon panel as drawn, set again as it paints)
    backRect = shiftRect = megaRect = QRect();
    if (picture == AppPicture::Window) wideTextRect = QRectF();   // (tests: the text box over our HP boxes, as painted)
    for (auto& sh : buttonShapes) sh = QPainterPath();
    backShape = shiftShape = megaShape = QPainterPath();
}

// After the battle painted at battleOff (paint() translated the painter there): its tap areas and
// parts, kept in the battle's own units, move to window pixels. Moved out of AppShell::paint.
void BattlePanel::partsToWindow()
{
    for (auto& r : buttonRects) if (!r.isNull()) r.translate(battleOff);
    if (!backRect.isNull()) backRect.translate(battleOff);
    if (!shiftRect.isNull()) shiftRect.translate(battleOff);
    if (!megaRect.isNull()) megaRect.translate(battleOff);
    for (auto& sh : buttonShapes) if (!sh.isEmpty()) sh.translate(battleOff);
    if (picture == AppPicture::Window && !wideTextRect.isEmpty()) wideTextRect.translate(battleOff);
    if (picture == AppPicture::Window && !ffRect.isEmpty()) ffRect.translate(battleOff);
    if (picture != AppPicture::Recording) for (auto& pr : drawnParts) pr.second.translate(battleOff);
    for (QPainterPath* sh : {&backShape, &shiftShape, &megaShape}) if (!sh->isEmpty()) sh->translate(battleOff);
    if (picture != AppPicture::Recording) for (auto& b : hpBoxRects) std::get<0>(b).translate(battleOff);
    if (picture == AppPicture::Window) for (auto& h : sideDrawn) h.first.translate(battleOff);
}
