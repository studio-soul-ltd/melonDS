/*
    Duotone: where the account service is (see AccountAddress.h). GPL-3.0, like melonDS.
*/
#include "AccountAddress.h"

#include <QFile>

namespace
{
QUrl Checked(const QByteArray& text)
{
    const QUrl url(QString::fromUtf8(text), QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty()) return {};
    if (url.scheme() == "https") return url;
#ifndef IRON_RELEASE
    if (url.scheme() == "http" && url.host() == "127.0.0.1") return url;
#endif
    return {};
}
}

std::optional<AccountAddress> AccountAddress::Parse(const QByteArray& file)
{
    AccountAddress a;
    for (const QByteArray& line : file.split('\n'))
    {
        const qsizetype is = line.indexOf('=');
        if (is < 0) continue;
        const QByteArray name = line.left(is).trimmed();
        const QUrl url = Checked(line.mid(is + 1).trimmed());
        if (name == "service") a.service = url;
        else if (name == "privacy") a.privacy = url;
        else if (name == "terms") a.terms = url;
    }
    if (a.service.isEmpty() || a.privacy.isEmpty() || a.terms.isEmpty()) return {};
    // (its paths are ours: "/v1/me" and so on)
    a.service.setPath({});
    a.service.setQuery(QString());
    a.service.setFragment(QString());
    return a;
}

std::optional<AccountAddress> AccountAddress::Find(const QString& dataDir)
{
    QString path = dataDir + "/account_service.txt";
#ifndef IRON_RELEASE
    if (qEnvironmentVariableIsSet("IRON_ACCOUNT_SERVICE")) path = qEnvironmentVariable("IRON_ACCOUNT_SERVICE");
#endif
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return Parse(f.read(4096));
}

bool AccountAddress::ownPage(const QUrl& url) const
{
    const auto port = [](const QUrl& u) { return u.port(u.scheme() == "https" ? 443 : 80); };   // (":443" said or not)
    return url.isValid() && url.userInfo().isEmpty() && url.scheme() == service.scheme() && url.host() == service.host() && port(url) == port(service);
}
