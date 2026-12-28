/*
    Duotone: where the account service is (Duotone docs/ACCOUNT_CLIENT.md). GPL-3.0, like melonDS.

    <data folder>/account_service.txt, three lines "name = address": service, privacy, terms. A player's bundle brings
    it; a developer's IRON_ACCOUNT_SERVICE names another file. All three or nothing: without the privacy page and the
    terms nobody may be asked to connect, so then there is no account page.

    https only. A developer's build also takes http on this machine (the service's stand-in).
*/
#ifndef ACCOUNTADDRESS_H
#define ACCOUNTADDRESS_H

#include <optional>

#include <QByteArray>
#include <QString>
#include <QUrl>

struct AccountAddress
{
    QUrl service, privacy, terms;

    static std::optional<AccountAddress> Parse(const QByteArray& file);
    static std::optional<AccountAddress> Find(const QString& dataDir);

    // `url` is a page of the service's own: the only kind the sign-in may open in the browser
    bool ownPage(const QUrl& url) const;
};

#endif
