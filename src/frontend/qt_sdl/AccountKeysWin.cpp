/*
    Duotone: the session in Windows' Credential Manager (see AccountKeys.h). GPL-3.0, like melonDS.
*/
#include "AccountKeys.h"

#include <windows.h>
#include <wincred.h>

namespace
{
class WinKeys : public AccountKeys
{
public:
    explicit WinKeys(const QString& entry) : name(entry.toStdWString()) {}

    bool save(const QByteArray& session) override
    {
        forget();
        QByteArray bytes = session;
        std::wstring who = L"session";
        CREDENTIALW c{};
        c.Type = CRED_TYPE_GENERIC;
        c.TargetName = name.data();
        c.UserName = who.data();
        c.CredentialBlob = reinterpret_cast<LPBYTE>(bytes.data());
        c.CredentialBlobSize = DWORD(bytes.size());
        c.Persist = CRED_PERSIST_LOCAL_MACHINE;   // (this user on this machine: not carried to others)
        return CredWriteW(&c, 0) && read().session == session;
    }

    Stored read() override
    {
        PCREDENTIALW c = nullptr;
        if (!CredReadW(name.c_str(), CRED_TYPE_GENERIC, 0, &c))
        {
            const DWORD why = GetLastError();
            return {{}, why != ERROR_NOT_FOUND && why != ERROR_NO_SUCH_LOGON_SESSION};   // (the second: no store at all)
        }
        const QByteArray session(reinterpret_cast<const char*>(c->CredentialBlob), qsizetype(c->CredentialBlobSize));
        CredFree(c);
        return {session};
    }

    void forget() override { CredDeleteW(name.c_str(), CRED_TYPE_GENERIC, 0); }

private:
    std::wstring name;
};
}

std::unique_ptr<AccountKeys> AccountKeys::System(const QString& entry) { return std::make_unique<WinKeys>(entry); }
