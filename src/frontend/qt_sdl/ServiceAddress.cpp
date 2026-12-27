/*
    Duotone: where one of our own services is (ServiceAddress.h).
*/
#include "ServiceAddress.h"

#include <QFile>
#include <QUrl>

QString ServiceAddress(const QString& chosen, const QString& file)
{
    QString address = chosen;
    if (address.isEmpty())
    {
        QFile f(file);
        if (f.open(QIODevice::ReadOnly)) address = QString::fromUtf8(f.readLine()).trimmed();
    }
    while (address.endsWith('/')) address.chop(1);
    const QUrl url(address);
    const bool here = url.host() == "127.0.0.1" || url.host() == "localhost";
    const bool good = !url.host().isEmpty() && (url.scheme() == "https" || (url.scheme() == "http" && here));
    return good ? address : QString();
}
