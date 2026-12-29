/*
    Duotone: the Moves screen's parts, together (GPL-3.0, same as melonDS). What it is: Moves.h.
*/
#include "Moves.h"

#include <QJsonArray>
#include <utility>

#include "GameData.h"
#include "IRONMOVE_reader.h"

using namespace melonDS;
namespace Mb = IronMailbox::Move;

Moves::Moves(AppShellHost& host, std::function<bool()> battleShows) : offer(host, link, std::move(battleShows)), page(host, rom)
{
    link.setEnabled(qEnvironmentVariableIntValue("IRON_NO_MOVES_SCREEN") != 1);
}

void Moves::step(NDS* nds, const PartyInPlay& inPlay)
{
    if (!nds) return;
    rom.load(nds);
    link.step(nds);
    offer.step(nds, inPlay.playerState);
    page.step(nds, inPlay, link.open());
}

void Moves::cartGoes()
{
    rom.cartGoes();
    page.cartGoes();
}

QJsonObject Moves::state() const
{
    QJsonObject o;
    o["enabled"] = link.enabled();
    o["listening"] = link.listening();
    o["mode"] = link.open() ? "offer" : page.up() ? "anytime" : "none";
    o["mailbox"] = link.box() ? QString::number(link.box(), 16) : QString();
    o["offers"] = link.offers();
    o["declined"] = link.declined();
    const MoveOfferLink::Offer& of = link.current();
    o["offer"] = QJsonObject{{"ask", double(of.ask)}, {"where", of.where}, {"move", of.move}, {"move_name", GameData::MoveName(of.move)},
                             {"item", of.item}, {"battle_id", of.battleId}, {"pretend", of.pretend}, {"answered", of.answered}, {"sent", of.sent}};
    const MovesMon& mon = page.up() ? page.mon() : link.mon();
    QJsonArray known;
    for (const MoveKnown& k : mon.known) known.append(QJsonObject{{"move", k.move}, {"name", GameData::MoveName(k.move)}, {"pp", k.pp}, {"max_pp", k.maxPp}});
    o["mon"] = QJsonObject{{"valid", mon.valid}, {"name", mon.name}, {"species", mon.species}, {"form", mon.form}, {"level", mon.level},
                           {"slot", mon.slot}, {"record", QString::number(mon.record, 16)}, {"known", known}};
    // the keys both screens have: from the one up (the page and an offer are never up together: step())
    o["visible"] = offer.visible() || page.visible();
    o["card"] = offer.cardUp() || page.up();
    o["hits"] = page.up() ? page.hitsJson() : offer.hitsJson();
    offer.addState(o);
    page.addState(o);
    return o;
}

QString Moves::act(const QJsonObject& a)
{
    const QString what = a["act"].toString();
    if (what == "enable") { link.setEnabled(a["on"].toBool(true)); return {}; }
    if (what == "listen") { link.setListening(a["on"].toBool(true)); return {}; }   // (tests: MoveOfferLink::setListening)
    if (what == "offer")   // a pretend offer from the party: {"slot": 0, "move": 488, "where": 1}
    {
        link.pretend(a["slot"].toInt(0), a["move"].toInt(488), a["where"].toInt(Mb::WhereLevelUp));
        return {};
    }
    if (what == "pad") { offer.act(a); page.act(a); return {}; }
    if (what == "select" || what == "learn" || what == "skip" || what == "hint_reset") return offer.act(a);
    if (what == "anytime" || what == "pick" || what == "swap" || what == "scroll") return page.act(a);
    if (what == "close") return page.up() ? page.act(a) : link.open() ? offer.act(a) : QString();
    return "unknown act (enable, listen, offer, select, learn, skip, anytime, pick, swap, scroll, close, hint_reset, pad)";
}
