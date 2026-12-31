/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): the direct controls' choices.
    Members of BattlePanel (BattlePanel.h).
*/

#include <algorithm>

#include "BattlePanel.h"
#include "EmuInstance.h"
#include "GameData.h"
#include "IRONDIRC_reader.h"
#include "IronDebug.h"
#include "IronEngine.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PokeSprite.h"
#include "BattlePanelParts.h"
#include "BattlePanelDraw.h"

// --- Direct battle controls (docs/BATTLE_PANEL_DIRECT.md) -----------------------------------
//
// direct.cpp's IRONDIRC mailbox (DirectMailbox.h: finding it, its counters, the answers) holds
// the player's current choice while the game's Fight / Bag / Pokemon / Run menu waits; these are
// the Battle panel's screens for it.

// A new question: the last one's side panel goes (an outside one stays: BattleSide.h).
void BattlePanel::closeLastSide()
{
    if (sideUp() && sidePanel != Side::Outside && !driveHidden) { sidePanel = Side::None; sideUseItem = 0; }
}

// The game's question as the panel's battle state: while it waits for us, the panel shows its
// own screens (directMode) whatever the game's touch screen shows (its root menu, untouched).
void BattlePanel::directState(NDS* nds, State& s)
{
    s.etherMember = -1;
    const u32 mb = dirc.addr();
    if (!mb) return;
    // a replacement (direct.cpp's replacement step: the game's party screen isn't shown): the
    // Pokemon panel, one pick per position that needs someone
    if (Rd8(nds, mb + Dirc::OffReplWaiting))
    {
        const u32 ask = Rd32(nds, mb + Dirc::OffReplAsk);
        if (ask != dirc.replAsk) { dirc.replAsk = ask; dirc.replPicks.clear(); replOpened = false; }
        s.direct = true;
        s.mode = Hidden;
        if (dirc.replSent == ask) return;
        s.replace = true;
        s.replCount = std::clamp<int>(Rd8(nds, mb + Dirc::OffReplCount), 1, 3);
        s.replPicked = int(dirc.replPicks.size());
        for (int i = 0; i < 6; i++)
        {
            s.partyFlags[i] = Rd8(nds, mb + Dirc::OffReplOk + i) ? 1 : 0;
            if (std::find(dirc.replPicks.begin(), dirc.replPicks.end(), i) != dirc.replPicks.end()) s.partyFlags[i] = 4;
        }
        if (!replOpened) { replOpened = true; sideCameUp(Side::Mon); }
        return;
    }
    // "Use the next Pokemon?" (a wild single, ours fainted): on the battle's own buttons; the
    // replacement above follows
    if (Rd8(nds, mb + Dirc::OffNextWaiting))
    {
        const u32 ask = Rd32(nds, mb + Dirc::OffNextAsk);
        if (ask != dirc.nextAsk) { dirc.nextAsk = ask; closeLastSide(); }
        s.direct = true;
        if (Rd32(nds, mb + Dirc::OffNextAnswer) == dirc.nextAsk) { s.mode = Hidden; return; }
        s.mode = UseNext;
        const u32 fainted = ram.ourParty ? Rd32(nds, ram.ourParty) : 0;   // (the first member is the one on the field)
        if (fainted && ValidRecord(nds, fainted + RecStartFromSpecies, ram.engineMons))
        {
            s.species = Rd16(nds, fainted + RecStartFromSpecies);
            readNickname(nds, fainted, s.nick);
        }
        return;
    }
    if (s.screen != HandlerMain) return;
    const u32 ask = Rd32(nds, mb + Dirc::OffAsk);
    const bool waiting = Rd8(nds, mb + Dirc::OffWaiting) != 0;
    if (ask != dirc.ask)
    {
        dirc.ask = ask; directMode = Actions; directSlot = -1; chosenMove = 0; directEtherItem = directEtherMember = -1; directBallItem = -1; directMegaArmed = false;
        closeLastSide();
    }
    // refused (the game wouldn't take it): ask again
    if (dirc.sent == ask && Rd32(nds, mb + Dirc::OffDone) == ~ask) dirc.sent = 0;
    s.direct = true;
    if (!waiting || dirc.sent == ask || s.sub != SubMainReady) { s.mode = Hidden; return; }
    s.mode = directMode;
    // who's choosing: the field entry at the question's position, matched to our Pokemon
    const u8 pos = Rd8(nds, mb + Dirc::OffPos);
    const u32 meMon = dirc.readField(nds, pos);
    for (int k = 0; k < 3; k++)
        if (meMon && ram.ourActive[k] == meMon) { s.chooser = k; break; }
    if (meMon && ValidRecord(nds, meMon + RecStartFromSpecies, ram.engineMons))
    {
        u32 rec = meMon + RecStartFromSpecies;
        s.species = Rd16(nds, rec); s.maxHP = Rd16(nds, rec + 2); s.hp = Rd16(nds, rec + 4);
        readNickname(nds, meMon, s.nick);
        for (int i = 0; i < 4; i++)
        {
            u32 m = rec + RecMoves + MoveSlotSize * i;
            s.moves[i] = {Rd16(nds, m), Rd8(nds, m + 2), Rd8(nds, m + 3)};
        }
    }
    // the game's own verdicts (direct.cpp: IsUnselectableMove, CanMonSwitch, IsForbidEscape)
    for (int i = 0; i < 4; i++) s.moves[i].locked = s.moves[i].id && !Rd8(nds, mb + Dirc::OffMoveOk + i);
    s.canSwitch = Rd8(nds, mb + Dirc::OffCanSwitch) != 0;
    s.canRun = Rd8(nds, mb + Dirc::OffCanRun) != 0;
    s.runAsks = Rd8(nds, mb + Dirc::OffCanRun) == 2;
    s.struggle = Rd8(nds, mb + Dirc::OffStruggle) != 0;
    s.canBag = s.vs ? 0 : Rd8(nds, mb + Dirc::OffCanBag);
    s.runRefusesItems = IronEngine::RunRefusesItems(nds);
    for (int i = 0; i < 6; i++) s.partyFlags[i] = i < Rd8(nds, mb + Dirc::OffPartyCount) ? Rd8(nds, mb + Dirc::OffMember + i) : 0;
    // the bag with the game's verdicts: listed when the Bag panel opens (ItemGetParam reads each
    // item's data file, ~22 reads an item: once a question)
    // (and under a run's No Medicine at every question: whether a ball can be thrown greys the Bag)
    if (sidePanel == Side::Bag || sideUseItem || directEtherItem >= 0 || directBallItem >= 0 || s.runRefusesItems)
    {
        if (Rd32(nds, mb + Dirc::OffBagDone) != ask) Wr32(nds, mb + Dirc::OffBagWant, ask);
        else
        {
            s.bagReady = true;
            s.canBall = Rd8(nds, mb + Dirc::OffCanBall) != 0;
            s.ballFoes = Rd8(nds, mb + Dirc::OffBallFoes);
            s.dbagCount = std::min<int>(Rd8(nds, mb + Dirc::OffBagCount), 64);
            for (int i = 0; i < s.dbagCount; i++)
            {
                namespace Item = Dirc::DirectBagItem;
                const u32 e = mb + Dirc::OffBag + Item::Size * i;
                s.dbag[i] = {Rd16(nds, e + Item::OffItem), Rd16(nds, e + Item::OffCount), Rd8(nds, e + Item::OffPocket),
                             Rd8(nds, e + Item::OffUse), Rd8(nds, e + Item::OffTargets)};
            }
        }
    }
    // an Ether picked for a Pokemon: the move list shows that Pokemon's moves, the full ones greyed
    if (directMode == Moves && directEtherMember >= 0 && ram.ourParty)
    {
        s.etherMember = directEtherMember;
        const u32 bm = Rd32(nds, ram.ourParty + 4 * directEtherMember);
        if (bm >= 0x02000000 && bm < 0x02400000)
        {
            const u32 rec = bm + RecStartFromSpecies;
            s.species = Rd16(nds, rec); s.maxHP = Rd16(nds, rec + 2); s.hp = Rd16(nds, rec + 4);
            readNickname(nds, bm, s.nick);
            for (int i = 0; i < 4; i++)
            {
                u32 m = rec + RecMoves + MoveSlotSize * i;
                s.moves[i] = {Rd16(nds, m), Rd8(nds, m + 2), Rd8(nds, m + 3)};
                s.moves[i].locked = s.moves[i].id && s.moves[i].pp >= s.moves[i].maxPP;
            }
        }
    }
}

int BattlePanel::directBagIndex(int item) const
{
    for (int i = 0; i < state.dbagCount; i++) if (state.dbag[i].item == item) return i;
    return -1;
}

// A bag item the game would let us use now: a Poke Ball when one may be thrown (wild, a foe in
// sight: two = the target screen picks one), else an item that would help someone (the game listed whom)
bool BattlePanel::directItemUsable(int item) const
{
    if (!state.bagReady || state.canBag != 1) return false;
    const int i = directBagIndex(item);
    if (i < 0) return false;
    const auto& b = state.dbag[i];
    if (state.runRefusesItems && !(b.use & 64)) return false;   // (a run's No Medicine: balls only, Q8)
    return (b.use & 64) ? state.canBall : b.targets != 0;
}

bool BattlePanel::directMonOk(int m) const
{
    if (m < 0 || m >= 6 || !state.party[m].valid || state.party[m].egg) return false;   // (an Egg never battles, and no item is used on it)
    if (state.replace) return state.partyFlags[m] == 1;
    if (sideUseItem)
    {
        const int i = directBagIndex(sideUseItem);
        return i >= 0 && (state.dbag[i].targets >> m & 1);
    }
    return state.canSwitch && (state.partyFlags[m] & 7) == 1;
}

int BattlePanel::directPos(int panelSlot) const
{
    if (panelSlot < 0 || panelSlot >= Targets6 || !state.targets[panelSlot].valid) return 0xFF;
    const Mon& t = state.targets[panelSlot];
    return dirc.position(t.id, t.ptr);   // (matched to the game's field list: DirectMailbox::position)
}

void BattlePanel::directSend(int kind, int slot, int target, int move)
{
    // this Pokemon Mega Evolves before its move (the engine's host). The Mega button is on the move
    // list: a move sent from the target screen carries what it said when the move was picked
    // (canMega is only worked out on the move list; 2026-12-01: in a double every Mega was lost)
    const bool mega = kind == Dirc::KindFight && ((megaOn && state.canMega) || (directMegaArmed && !state.megaTaken));
    directMegaArmed = false;
    if (mega)
    {
        IronEngine::SetMega(inst ? inst->getNDS() : nullptr, unsigned(state.chooser & 1), true);
        megaUsed = true;
    }
    if (kind == Dirc::KindFight) megaOn = false;
    if (kind != Dirc::KindBack) noteSent(mega);
    dirc.send(kind, slot, target, move);
    host.redraw();
}

// A choice handed to the game this turn (Back takes the last one back: its Mega too)
void BattlePanel::noteSent(bool mega)
{
    if (state.pokeIdx >= 0) sentThisTurn.push_back({state.pokeIdx, state.chooser, mega});
}

// Back on a later Pokemon's Fight / Bag / Pokemon / Run: the previous Pokemon's choice is taken
// back and it chooses again (its last move / target highlighted: A, A repeats it). Direct
// controls: kind 6 (direct.cpp takeBack, as the game's own Back); off: a tap on the game's Run
// button, which is Back on every Pokemon but the turn's first. Its Mega goes back to off.
void BattlePanel::backAction()
{
    if (state.mode != Actions || !state.canBack) return;
    int last = -1;
    for (int i = 0; i < int(sentThisTurn.size()); i++)
        if (sentThisTurn[i].pokeIdx < state.pokeIdx && (last < 0 || sentThisTurn[i].pokeIdx > sentThisTurn[last].pokeIdx)) last = i;
    if (last >= 0)
    {
        if (sentThisTurn[last].mega)
        {
            IronEngine::SetMega(inst ? inst->getNDS() : nullptr, unsigned(sentThisTurn[last].chooser & 1), false);
            megaUsed = false;
        }
        sentThisTurn.erase(sentThisTurn.begin() + last);
    }
    IronDebug::Event(inst ? inst->getInstanceID() : 0, "panel", "back: pokeIdx %d to an earlier one", state.pokeIdx);
    if (state.direct) directSend(Dirc::KindBack, 0, 0);
    else if (ram.slot && script.empty()) { queueWait(HandlerMain, SubMainReady); queueTap(TapAction[3]); }
}

void BattlePanel::openGameScreen(int action)
{
    queueWait(HandlerMain, SubMainReady);
    queueTap(TapAction[action]);
    showGameScreen();
}

void BattlePanel::showGameScreen()
{
    overlayShownByPanel = true;
    overlayVisible = false;
    overlayScreen = 0;
    overlayWait = 0;
    pressWatch.reset();
}

QString BattlePanel::question() const
{
    return state.mode == UseNext ? QString::fromUtf8("Use the next Pokémon?") : giveUpQuestion;
}

// The game asks on its touch screen, with the words on the top screen, which our panel covers: so
// the panel asks itself, in the game's words (its battle text's line 77, as its Run screen 0x21B4281
// asks), and answers with KindGiveUp.
void BattlePanel::askGiveUp()
{
    const int battleText = 19, giveUpLine = 77;
    giveUpQuestion = "Do you want to give up?";
    if (auto* cart = inst ? inst->getNDS()->NDSCartSlot.GetCart() : nullptr)
    {
        PokeSprite rom;
        rom.setRom(cart->GetROM(), cart->GetROMLength());
        u32 n = 0;
        if (const u8* narc = rom.romFile("a/0/0/2", n))
            if (const auto lines = GameData::TextLines(narc, n, battleText, ' '); giveUpLine < int(lines.size()))
                giveUpQuestion = lines[giveUpLine];
    }
    directMode = GiveUp;
    host.redraw();
}

// The battle screen's buttons in direct mode: its own screens (moves, targets) change here; a
// finished choice goes to the game (directSend); Bag / Pokemon open our panels (directSide).
void BattlePanel::directHandle(int r)
{
    const int who = state.chooser & 3;
    if (state.replace || state.mode == Hidden) return;
    if (r >= ReqAnswer)
    {
        if (state.mode == UseNext) { dirc.nextPick = r - ReqAnswer; host.redraw(); return; }
        if (state.mode != GiveUp) return;
        if (r == ReqAnswer) directSend(Dirc::KindGiveUp, 0, 0);
        else { directMode = Actions; host.redraw(); }
        return;
    }
    if (r >= ReqMega)
    {
        if (state.mode == Moves && state.canMega && directEtherMember < 0) { megaOn = !megaOn; state.megaOn = megaOn; host.redraw(); }
        return;
    }
    if (r >= ReqShift)
    {
        if (state.mode == Moves && state.canShift && directEtherMember < 0) directSend(Dirc::KindShift, 0, 0);
        return;
    }
    if (r >= ReqBack)
    {
        if (state.mode == Actions) { backAction(); return; }   // the previous Pokemon chooses again
        if (directMode == Targets && directBallItem >= 0)   // a ball's foe: back to the bag
        {
            directBallItem = -1;
            directMode = Actions;
            sideOpen(Side::Bag);
        }
        else if (directMode == Targets) { directMode = Moves; directMegaArmed = false; }
        else if (directMode == Moves && directEtherMember >= 0)   // an Ether's move list: back to the bag
        {
            directEtherItem = directEtherMember = -1;
            directMode = Actions;
            sideOpen(Side::Bag);
        }
        else directMode = Actions;
        host.redraw();
        return;
    }
    if (r >= ReqAction)
    {
        const int a = r - ReqAction;
        if (state.mode != Actions || actionOff(a)) return;
        if (a == 0) { if (state.struggle) directSend(Dirc::KindFight, 0xFF, 0xFF); else { directMode = Moves; host.redraw(); } }
        else if (a == 3) { if (state.runAsks) askGiveUp(); else directSend(Dirc::KindRun, 0, 0); }
        else if (!battleUpright && !gameScreensOnce.exchange(false) && state.canBag != 2 && (a == 1 ? state.bagKnown : state.partyKnown) && !driveHidden) sideOpen(a == 1 ? Side::Bag : Side::Mon);
        else if (ram.slot && script.empty()) openGameScreen(a);   // (upright, the setup's other bag screen)
        return;
    }
    if (r >= ReqTarget)
    {
        const int t = r - ReqTarget;
        if (state.mode != Targets || t < 0 || t >= Targets6 || !state.allowed[t]) return;
        if (directBallItem >= 0)   // the foe the ball goes to
        {
            const int item = directBallItem;
            directBallItem = -1;
            directSend(Dirc::KindItem, item, directPos(t));
            return;
        }
        if (directSlot < 0) return;
        lastTarget[who] = t;
        directSend(Dirc::KindFight, directSlot, directPos(t));
        return;
    }
    if (!state.canUse(r)) return;
    if (directEtherMember >= 0)   // the Ether's move
    {
        directSend(Dirc::KindItem, directEtherItem, directEtherMember, r);
        return;
    }
    lastMove[who] = r;
    chosenMove = state.moves[r].id;
    directMegaArmed = megaOn && state.canMega;   // (kept for the target screen: directSend)
    // the targets this move can go to; a choice only when there's a real one
    State t = state;
    t.mode = Targets;
    allowTargets(t);
    const std::optional<MoveInfo> info = moveOf(chosenMove);
    std::string kind = info ? info->target : "adjacent";
    bool choose = !state.noTargets && (kind == "adjacent" || kind == "adjacent_foe" || kind == "ally" || kind == "self_or_ally");
    int n = 0, only = -1;
    for (int k = 0; k < Targets6; k++) if (t.allowed[k]) { n++; only = k; }
    if (choose && n > 1) { directSlot = r; directMode = Targets; host.redraw(); return; }
    directSend(Dirc::KindFight, r, choose && only >= 0 ? directPos(only) : 0xFF);
}

// The Bag / Pokemon panels in direct mode: Use, the item's Pokemon, Switch in and a
// replacement's picks go to the game; the rest (moving round the panels, Summary) is theirs.
bool BattlePanel::directSide(int id)
{
    if (state.replace)   // a replacement can't be called off: Back takes the last pick back
    {
        if (id == SideOutside || id == SideClose || id == SideBack)
        {
            if (sideMon >= 0) sideUnpickMon();
            else if (!dirc.replPicks.empty())   // the last pick taken back, the highlight on it
            {
                sideCursorOn(SideMon + dirc.replPicks.back());
                dirc.replPicks.pop_back();
            }
            return true;
        }
        if (id == SideSummary) return true;
        if (id == SideSwitch && sideMon >= 0)
        {
            if (!directMonOk(sideMon)) return true;
            dirc.replPicks.push_back(sideMon);
            sideUnpickMon();
            if (int(dirc.replPicks.size()) >= state.replCount) { dirc.replPending = true; sidePanel = Side::None; }
            return true;
        }
        return false;
    }
    if (id == SideUse && sideUseReady())
    {
        const int item = state.bag[sideCat][sideItem].item;
        const int i = directBagIndex(item);
        if (!directItemUsable(item)) return true;   // (greyed: it wouldn't do anything now)
        if ((state.dbag[i].use & 64) && __builtin_popcount(state.ballFoes) > 1)   // a Poke Ball, two foes: which one
        {
            directBallItem = i; directMode = Targets;
            sidePanel = Side::None;
            return true;
        }
        if (state.dbag[i].use & (64 | 32)) { directSend(Dirc::KindItem, i, 0); sidePanel = Side::None; return true; }   // a Poke Ball (the only foe), a battle item (the user)
        sideUseItem = item; sidePanel = Side::Mon; sideMon = -1; sideCursor = 0;   // who gets it
        return true;
    }
    if (sidePanel == Side::Mon && sideUseItem && id >= SideMon && id < SideMon + 6)
    {
        const int m = id - SideMon, i = directBagIndex(sideUseItem);
        if (i < 0 || !directMonOk(m)) return true;
        if (state.dbag[i].use & 8)   // an Ether: which move (our move list, that Pokemon's moves)
        {
            directEtherItem = i; directEtherMember = m; directMode = Moves;
            sidePanel = Side::None; sideUseItem = 0;
            return true;
        }
        directSend(Dirc::KindItem, i, m);
        sidePanel = Side::None; sideUseItem = 0;
        return true;
    }
    if (sidePanel == Side::Mon && !sideUseItem && id == SideSwitch && sideMon >= 0)
    {
        if (directMonOk(sideMon)) { directSend(Dirc::KindSwitch, sideMon, 0); sidePanel = Side::None; }
        return true;
    }
    return false;
}
