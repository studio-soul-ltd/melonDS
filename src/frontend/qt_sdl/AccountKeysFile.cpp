/*
    Duotone: a key store for tests, a file as it is (see AccountKeys.h). Not in a player build. GPL-3.0, like melonDS.
*/
#ifndef IRON_RELEASE
#include "AccountKeys.h"

#include <QFile>

namespace
{
class FileKeys : public AccountKeys
{
public:
    explicit FileKeys(const QString& path) : path(path) {}

    bool save(const QByteArray& session) override { return content() != Refuses && write(session); }

    Stored read() override
    {
        const QByteArray now = content();
        if (now == Unreadable) return {{}, true};
        return {now == Refuses ? QByteArray() : now};
    }

    void forget() override { if (content() != Refuses) write({}); }

private:
    static constexpr const char* Refuses = "refuses";
    static constexpr const char* Unreadable = "unreadable";

    QByteArray content() const
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

    bool write(const QByteArray& what) const
    {
        QFile f(path);
        return f.open(QIODevice::WriteOnly) && f.write(what) == what.size();
    }

    QString path;
};
}

std::unique_ptr<AccountKeys> AccountKeys::InFile(const QString& path) { return std::make_unique<FileKeys>(path); }
#endif
