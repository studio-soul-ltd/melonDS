/*
    Duotone: the move offer's card: input, the hint and the control port (GPL-3.0, same as
    melonDS). What it is: MoveOfferScreen.h; the drawing: MoveOfferPaint.cpp.
*/
#include "MoveOfferScreen.h"

#include <QDateTime>
#include <QJsonArray>
#include <algorithm>

#include "DsRam.h"
#include "GameData.h"
#include "IRONMOVE_reader.h"

using namespace melonDS;
namespace Mb = IronMailbox::Move;

namespace
{
const u32 KeyA = 1u << 0, KeyB = 1u << 1, KeyRight = 1u << 4, KeyLeft = 1u << 5, KeyUp = 1u << 6, KeyDown = 1u << 7;
// the hint's story variable (src/events_vars.json; DsRam.h StoryVar)
const u32 HintVar = 0x4080;

}

MoveOfferScreen::MoveOfferScreen(AppShellHost& host, MoveOfferLink& link, std::function<bool()> battleShows)
    : host(host), link(link), battleShows(std::move(battleShows))
{
}

void MoveOfferScreen::step(NDS* nds, u32 playerState)
{
    if (link.serial() != seen)
    {
        seen = link.serial();
        sel = -1;
        onLearn = false;
        padUsed = false;
        openedAt = host.clock().nowMs();
        pad.swallow();
        ver++;
    }
    hintStep(nds, playerState);
}

void MoveOfferScreen::hintStep(NDS* nds, u32 ps)
{
    if (!MovesRom::InRAM(ps)) return;
    const u32 ew = EventWork(nds, ps);
    if (!ew) return;
    if (hintWrite >= 0)
    {
        SetStoryVar(nds, ew, HintVar, u8(hintWrite));
        hintWrite = -1;
    }
    hintVar = StoryVar(nds, ew, HintVar);
}

// The battle panel is the one owner of "where": its side panel when it shows the offer, else our card.
bool MoveOfferScreen::cardUp() const
{
    return link.waiting() && !(battleShows && battleShows());
}

bool MoveOfferScreen::wantsSide() const
{
    return link.waiting() && link.current().where == Mb::WhereBattle;
}

bool MoveOfferScreen::coopOffer(int& species, QString& name) const
{
    species = 0;
    name.clear();
    if (!wantsSide()) return false;
    species = link.mon().species;
    name = link.mon().name;
    return species > 0;
}

bool MoveOfferScreen::visible() const
{
    return cardUp() || (hintAt >= 0 && host.clock().nowMs() - hintAt < HintMs);
}

bool MoveOfferScreen::animating()
{
    const qint64 now = host.clock().nowMs();
    if (hintAt >= 0 && now - hintAt < HintMs + 100) return true;
    return cardUp() && now - openedAt < 400;   // (the card's fade in)
}

void MoveOfferScreen::choose(int choice)
{
    if (choice < 0) return;   // (nothing picked yet)
    const int move = link.current().move;
    if (!link.answer(choice)) return;
    if (choice == Mb::ChoiceDontLearn && hintVar != 1)
    {
        // the first Skip of this save: the line once (story variable 0x4080; written on the field)
        hintText = QString("%1 skipped. You can learn it any time: Party › Moves.").arg(GameData::MoveName(move));
        hintAt = host.clock().nowMs();
        hintWrite = 1;
        hintVar = 1;
    }
    ver++;
    host.redraw();
}

void MoveOfferScreen::moveSel(int dx, int dy)
{
    if (sel < 0) { sel = 0; ver++; return; }   // (the first press picks the first)
    int c = sel % 2, r = sel / 2;
    c = std::clamp(c + dx, 0, 1);
    r = std::clamp(r + dy, 0, 1);
    if (r * 2 + c != sel) { sel = r * 2 + c; ver++; }
}

void MoveOfferScreen::onPad(int dx, int dy, bool a, bool b)
{
    if (dx || dy)
    {
        padUsed = true;
        if (!onLearn) moveSel(dx, dy);   // (from Learn: back to the move picked)
        onLearn = false;
    }
    else if (a && tooSoon()) { learnPress.pressed(host.clock().nowMs()); return; }   // (A mashed: the pause starts again)
    else if (a && onLearn) choose(sel);
    else if (a)
    {
        padUsed = true;
        if (sel < 0) sel = 0;   // (the first press picks the first)
        else { onLearn = true; learnPress.pressed(host.clock().nowMs()); }
    }
    else if (b && onLearn) onLearn = false;
    else if (b) choose(Mb::ChoiceDontLearn);
    else return;
    ver++;
    host.redraw();
}

void MoveOfferScreen::sidePad(u32 pressed)
{
    if (!wantsSide()) return;
    const int dx = (pressed & KeyRight) ? 1 : (pressed & KeyLeft) ? -1 : 0, dy = (pressed & KeyDown) ? 1 : (pressed & KeyUp) ? -1 : 0;
    onPad(dx, dy, pressed & KeyA, pressed & KeyB);
}

void MoveOfferScreen::sideAction(int id)
{
    if (id >= PartBase && id < PartBase + 4) { sel = id - PartBase; onLearn = false; padUsed = false; ver++; host.redraw(); }
    else if (id == PartLearn) choose(sel);
    else if (id == PartSkip) choose(Mb::ChoiceDontLearn);
}

bool MoveOfferScreen::buttons(const AppFrame& f, u32& mask, const AppButtons& b)
{
    (void)f;
    const MenuPad p = pad.step(~b.held & 0xFFF);   // (every frame: a held direction repeats as in the menus)
    if (!cardUp()) return false;
    onPad(p.dx, p.dy, p.a, p.b);
    mask |= 0xFFF;   // (no button reaches the game meanwhile)
    return true;
}

bool MoveOfferScreen::press(QPoint at)
{
    if (!cardUp()) return false;
    pressId = -1;
    for (const Hit& h : hits) if (h.r.contains(at)) { pressId = h.id; break; }
    return true;
}

void MoveOfferScreen::release(QPoint at, bool lost)
{
    const int id = pressId;
    pressId = -1;
    if (lost || id < 0) return;
    bool still = false;
    for (const Hit& h : hits) if (h.id == id && h.r.contains(at)) still = true;
    if (!still) return;
    padUsed = false;
    sideAction(id);
    ver++;
    host.redraw();
}

bool MoveOfferScreen::key(int qtKey, const QString& text)
{
    (void)text;
    if (!cardUp()) return false;
    if (qtKey == Qt::Key_Escape) { onPad(0, 0, false, true); return true; }
    return false;   // (the keyboard plays the DS buttons: buttons() takes them)
}

// --- the control port ----------------------------------------------------------------------------

void MoveOfferScreen::addState(QJsonObject& o) const
{
    o["battle_panel"] = link.waiting() && !cardUp();   // (the battle panel shows it: BattlePanel::showsSide)
    o["look"] = art ? "new" : "today";
    o["sel"] = sel;
    o["on_learn"] = onLearn;
    o["too_soon"] = tooSoon();   // (an A now does nothing: DoublePress)
    o["pad_used"] = padUsed;
    o["say"] = sayLine();
    o["hint"] = QJsonObject{{"var", hintVar}, {"text", hintText}, {"shown", hintAt >= 0 && host.clock().nowMs() - hintAt < HintMs}, {"pending_write", hintWrite}};
}

QJsonArray MoveOfferScreen::hitsJson() const
{
    QJsonArray hs;
    for (const Hit& h : hits) hs.append(QJsonArray{int(h.r.x()), int(h.r.y()), int(h.r.width()), int(h.r.height()), h.id});
    return hs;
}

QString MoveOfferScreen::act(const QJsonObject& a)
{
    const QString what = a["act"].toString();
    if (what == "hint_reset") { hintVar = 0; hintAt = -1; hintWrite = 0; return {}; }   // (story variable 0x4080 back to 0 on the field)
    if (what == "pad") { padUsed = a["on"].toBool(true); ver++; return {}; }
    if (!link.open()) return "no offer";
    if (what == "select") { sel = std::clamp(a["slot"].toInt(), 0, 3); ver++; return {}; }
    if (what == "learn") { if (a.contains("slot")) sel = std::clamp(a["slot"].toInt(), 0, 3); choose(sel); return {}; }
    if (what == "skip" || what == "close") { choose(Mb::ChoiceDontLearn); return {}; }
    return "unknown act";
}
