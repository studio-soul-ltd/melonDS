/*
    Duotone: what waits for the player at the account service, gifts and messages, as the account pages show it (Duotone
    docs/ACCOUNT_SYNC.md "Gifts", "Messages"; docs/ACCOUNT_CLIENT.md "The pages"). GPL-3.0, like melonDS.

    Only what is to be shown: who asks the service for it, and what taking a gift does to the save, is another piece's
    (AccountPieces: Gifts, Receive, Messages), which gives it to AccountPage::setMail.
*/
#ifndef ACCOUNTMAIL_H
#define ACCOUNTMAIL_H

#include <optional>
#include <vector>

#include <QJsonObject>
#include <QString>
#include <QStringList>

struct AccountMail
{
    struct Item { int id = 0, count = 0; QString name; };
    struct Gift
    {
        enum class Can { Take, NeedsUpdate, NoRoom, ListFull };   // the game's side says it: something in it this version doesn't know; a full Bag; the save's list of gifts it had is full
        QString id, period, title, message;
        std::vector<Item> items;
        QString pokemon;                  // the prepared one's name; none: only items
        std::optional<qint64> until;      // Unix seconds
        Can can = Can::Take;
        bool welcome() const { return pokemon == "welcome-eevee"; }   // the one Pokemon there is so far: its page is drawn for it
        QString from() const;             // "until 31 January"
        QString contents() const;         // in words
    };
    struct Message
    {
        QString id, text;
        qint64 sent = 0;
        QStringList lines;                // the text broken to the page's width (whoever has the letters does it)
    };
    std::vector<Gift> gifts;
    std::vector<Message> messages;
    static QString Day(qint64 seconds);   // "31 January", where the player is
    static QString Cut(const QString& text, int most);   // its first `most` letters, never half of one (an emoji is two)
    int count() const { return int(gifts.size() + messages.size()); }

    // {"gifts": [...], "messages": [...]} as the service writes them. A gift's "can": "update", "room" or "full" (not the service's:
    // a test says it for the game). What isn't as it should be is left out. The items' names are still to be filled in
    static AccountMail From(const QJsonObject& answer);
};

#endif
