/*
    Duotone: the party tier as the screens show it (GPL-3.0, same as melonDS). PartyTierView.h.
*/
#include "PartyTierView.h"

#include <QJsonDocument>
#include <algorithm>
#include <utility>

#include "DsRam.h"
#include "NewGameSetup.h"

using namespace melonDS;

extern "C" {
char* duo_party_tier_json(const u8* records, int count, int partner, int affixes_off);
int duo_partner_tier_var(void);
void duo_string_free(char* s);
}

QJsonObject PartyTierView::Now::json() const
{
    return QJsonObject{{"known", known},  {"affixes_off", affixesOff}, {"tier", tier},  {"word", word},
                       {"own", own},      {"partner", partner},        {"next", next},  {"next_word", nextWord},
                       {"reach", reach},  {"min_count", minCount}};
}

bool PartyTierView::update(NDS* nds, u32 ps)
{
    using GameRam::PartyRecords, GameRam::RecordBytes;
    const Now before = current;
    const u32 party = GameRam::Party(nds, ps);
    if (!party)
    {
        current = Now();
        asked.clear();
        return current != before;
    }
    const u32 count = std::min<u32>(Rd32(nds, party + GameRam::PartyCount), 6);
    const bool off = NewGameSetup::CurrentSettings(nds, ps) & NewGameSetup::NoAffixes;
    const u32 ew = EventWork(nds, ps);
    const u16 partner = ew ? StoryVar(nds, ew, u32(duo_partner_tier_var())) : 0;
    // what the answer depends on: ask the engine again only when it changed
    std::vector<u8> key(count * RecordBytes + 3);
    for (u32 i = 0; i < count * RecordBytes; i++) key[i] = Rd8(nds, party + PartyRecords + i);
    key[count * RecordBytes] = u8(partner);
    key[count * RecordBytes + 1] = u8(partner >> 8);
    key[count * RecordBytes + 2] = off;
    if (key == asked && current.known) return false;
    asked = key;
    Now n;
    if (char* text = duo_party_tier_json(key.data(), int(count), partner, off))
    {
        const QJsonObject o = QJsonDocument::fromJson(QByteArray(text)).object();
        duo_string_free(text);
        n.known = true;
        n.affixesOff = o["affixes_off"].toBool();
        n.tier = o["tier_index"].toInt();
        n.word = o["tier_word"].toString();
        n.own = o["own_index"].toInt();
        n.partner = o["partner_index"].toInt();
        n.next = o["next_index"].toInt(-1);   // (null at Legendary / affixes off)
        n.nextWord = o["next_word"].toString();
        n.reach = o["reach"].toInt();
        n.minCount = o["min_count"].toInt();
    }
    current = std::move(n);
    return current != before;
}
