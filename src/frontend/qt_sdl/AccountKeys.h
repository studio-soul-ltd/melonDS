/*
    Duotone: the account's session in the system's key store (Duotone docs/ACCOUNT_CLIENT.md). GPL-3.0, like melonDS.

        Mac      the login keychain
        Windows  the Credential Manager
        Android  a file of the app's own that is in no backup, encrypted with a key the Android Keystore never gives out
        Linux    the desktop's Secret Service through libsecret, when it is there

    Nothing else ever holds it: with no store, or one that says no, it is only in memory and the player connects again
    after the next start. The store never asks the player anything on a Mac: after an update the entry is still there but
    not given out (the app is signed ad hoc, so to the keychain each version is another program): `unreadable`.

    Each call may wait for the system (Linux may ask the player to unlock their keyring): not on the GUI or the emulator
    thread. AccountVault is the way to them from there.
*/
#ifndef ACCOUNTKEYS_H
#define ACCOUNTKEYS_H

#include <functional>
#include <memory>

#include <QByteArray>
#include <QObject>
#include <QString>

class AccountKeys
{
public:
    virtual ~AccountKeys() = default;
    // The session is in the store now (what was there before is gone, also when it says no)
    virtual bool save(const QByteArray& session) = 0;
    struct Stored
    {
        QByteArray session;        // {}: none to be had
        bool unreadable = false;   // there is one, but the store doesn't give it out. It stays until the next save()
    };
    virtual Stored read() = 0;
    virtual void forget() = 0;

    // This system's. entry: its name there ("Duotone account"; a test's own is another)
    static std::unique_ptr<AccountKeys> System(const QString& entry);
#ifndef IRON_RELEASE
    // A test's: a file that holds the session as it is, or one of the words "refuses" (it stores nothing) and "unreadable"
    static std::unique_ptr<AccountKeys> InFile(const QString& path);
#endif
};

// The store on a thread of its own, one call after the other in the order they were made. Answers come on the thread of
// `to`, never after `to` is gone. A store that waits for the player holds up nothing, not even the app's end.
class AccountVault
{
public:
    explicit AccountVault(std::unique_ptr<AccountKeys> keys);
    ~AccountVault();
    AccountVault(const AccountVault&) = delete;
    AccountVault& operator=(const AccountVault&) = delete;

    void save(const QByteArray& session, QObject* to, std::function<void(bool)> done);
    void read(QObject* to, std::function<void(AccountKeys::Stored)> done);
    void forget();

private:
    struct Work;
    std::shared_ptr<Work> work;
};

#endif
