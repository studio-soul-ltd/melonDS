/*
    Duotone: which pieces of the account exist (Duotone docs/ACCOUNT_CLIENT.md). GPL-3.0, like melonDS.

    The one place that says so. The account pages ask here before they show a row, a promise or a question, so a player
    never sees a switch that does nothing. A piece's own branch adds it to Released when it works.

    Developers (not in a player build): IRON_ACCOUNT_PIECES=all, or some: gifts,play_data
*/
#ifndef ACCOUNTPIECES_H
#define ACCOUNTPIECES_H

#include <QString>

enum class AccountPiece
{
    Gifts,        // the list of gifts is read from the service
    Receive,      // ... and one can be written into the save
    ThankYou,     // the game writes the thank-you into the save
    SyncTeam,     // the team's pictures are sent
    PlayData,     // the play data is sent
    ReportName,   // the name goes on bug reports
    Messages,     // waiting messages are shown
    Count
};

class AccountPieces
{
public:
    static AccountPieces Here();                              // this build's
    static AccountPieces Of(const QString& names);            // "all", or names with commas; one it doesn't know is left out

    bool has(AccountPiece p) const { return bits & (1u << int(p)); }
    // Players may be asked to connect: not before what the first page promises is there
    bool enough() const { return has(AccountPiece::Gifts) && has(AccountPiece::Receive) && has(AccountPiece::PlayData); }

private:
    unsigned bits = 0;
};

#endif
