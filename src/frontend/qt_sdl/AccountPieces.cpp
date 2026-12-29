/*
    Duotone: which pieces of the account exist (see AccountPieces.h). GPL-3.0, like melonDS.
*/
#include "AccountPieces.h"

#include <iterator>

#include <QStringList>

namespace
{
constexpr const char* Released = "gifts,receive,thank_you,sync_team,play_data,report_name,messages";
constexpr const char* Names[] = {"gifts", "receive", "thank_you", "sync_team", "play_data", "report_name", "messages"};
static_assert(std::size(Names) == size_t(AccountPiece::Count), "every piece has a name");
}

AccountPieces AccountPieces::Of(const QString& names)
{
    AccountPieces p;
    const QStringList asked = names.split(',');
    for (int i = 0; i < int(AccountPiece::Count); i++)
        if (asked.contains("all") || asked.contains(Names[i])) p.bits |= 1u << i;
    return p;
}

AccountPieces AccountPieces::Here()
{
#ifndef IRON_RELEASE
    if (qEnvironmentVariableIsSet("IRON_ACCOUNT_PIECES")) return Of(qEnvironmentVariable("IRON_ACCOUNT_PIECES"));
#endif
    return Of(Released);
}
