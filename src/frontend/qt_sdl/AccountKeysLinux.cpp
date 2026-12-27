/*
    Duotone: the session in the desktop's Secret Service, through libsecret (see AccountKeys.h). GPL-3.0, like melonDS.

    libsecret is loaded when it is first needed, so the app starts without it. Its few types are written out here instead
    of asking everyone who builds for its headers; they are part of its fixed interface (libsecret-1.so.0).
*/
#include "AccountKeys.h"

#include <QLibrary>

namespace
{
struct SchemaAttribute { const char* name; int type; };   // SecretSchemaAttribute (type 0 = a string)
struct Schema                                              // SecretSchema
{
    const char* name;
    int flags;
    SchemaAttribute attributes[32];
    int reserved;
    void* reserved1; void* reserved2; void* reserved3; void* reserved4; void* reserved5; void* reserved6; void* reserved7;
};

using StoreFn = int (*)(const Schema*, const char* collection, const char* label, const char* password, void* cancellable, void** error, ...);
using LookupFn = char* (*)(const Schema*, void* cancellable, void** error, ...);
using ClearFn = int (*)(const Schema*, void* cancellable, void** error, ...);
using FreeFn = void (*)(char*);

const Schema& TheSchema()
{
    static const Schema schema{"net.studiosoul.duotone.Account", 0, {{"entry", 0}, {nullptr, 0}}, 0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    return schema;
}

class LinuxKeys : public AccountKeys
{
public:
    explicit LinuxKeys(const QString& entry) : name(entry.toUtf8()), library("secret-1", 0)
    {
        store = reinterpret_cast<StoreFn>(library.resolve("secret_password_store_sync"));
        lookup = reinterpret_cast<LookupFn>(library.resolve("secret_password_lookup_sync"));
        clear = reinterpret_cast<ClearFn>(library.resolve("secret_password_clear_sync"));
        release = reinterpret_cast<FreeFn>(library.resolve("secret_password_free"));
        there = store && lookup && clear && release;
    }

    // (an error isn't asked for: each function then only says no)
    bool save(const QByteArray& session) override
    {
        if (!there) return false;
        forget();
        return store(&TheSchema(), nullptr, name.constData(), session.constData(), nullptr, nullptr, "entry", name.constData(), nullptr) && read().session == session;
    }

    // (libsecret doesn't say whether there is one it can't give out: that is "none" here)
    Stored read() override
    {
        char* found = there ? lookup(&TheSchema(), nullptr, nullptr, "entry", name.constData(), nullptr) : nullptr;
        const QByteArray session(found);
        if (found) release(found);
        return {session};
    }

    void forget() override
    {
        if (there) clear(&TheSchema(), nullptr, nullptr, "entry", name.constData(), nullptr);
    }

private:
    QByteArray name;
    QLibrary library;
    StoreFn store = nullptr;
    LookupFn lookup = nullptr;
    ClearFn clear = nullptr;
    FreeFn release = nullptr;
    bool there = false;
};
}

std::unique_ptr<AccountKeys> AccountKeys::System(const QString& entry) { return std::make_unique<LinuxKeys>(entry); }
