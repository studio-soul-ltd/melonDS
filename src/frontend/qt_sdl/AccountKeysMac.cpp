/*
    Duotone: the session in a Mac's login keychain (see AccountKeys.h). GPL-3.0, like melonDS.

    To the keychain, an app signed ad hoc is another program after each update. It then (macOS 26, tried with two builds):
      - refuses to give out the entry the older version made (errSecAuthFailed), and would ask the player for their
        password first: switched off here, so it is `unreadable` at once;
      - lets the newer version change the entry, says it went well, and still doesn't give it out afterwards. So an entry
        is never changed: the old one is deleted and a new one made;
      - doesn't delete the entry with SecItemDelete when the app lies somewhere else than before (errSecInvalidOwnerEdit).
        SecKeychainItemDelete does.
*/
#include "AccountKeys.h"

#include <Security/Security.h>

// (the questions' switch is the old keychain's, and so is the login keychain; the newer one needs a paid certificate)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace
{
template <class Ref>
struct Held   // a CoreFoundation object, let go at the end
{
    Ref ref;
    explicit Held(Ref ref) : ref(ref) {}
    ~Held() { if (ref) CFRelease(ref); }
    Held(const Held&) = delete;
    Held& operator=(const Held&) = delete;
};

// No question to the player while it lives; the app's other uses of the keychain (https) keep theirs
struct NoQuestions
{
    Boolean before = true;
    NoQuestions() { SecKeychainGetUserInteractionAllowed(&before); SecKeychainSetUserInteractionAllowed(false); }
    ~NoQuestions() { SecKeychainSetUserInteractionAllowed(before); }
};

class MacKeys : public AccountKeys
{
public:
    explicit MacKeys(const QString& entry) : name(entry.toCFString()) {}

    bool save(const QByteArray& session) override
    {
        const NoQuestions quiet;
        remove();
        const Held<CFMutableDictionaryRef> item(entry());
        const Held<CFDataRef> data(session.toCFData());
        CFDictionarySetValue(item.ref, kSecValueData, data.ref);
        CFDictionarySetValue(item.ref, kSecAttrLabel, name.ref);
        return SecItemAdd(item.ref, nullptr) == errSecSuccess && get() == session;
    }

    Stored read() override
    {
        const NoQuestions quiet;
        const QByteArray session = get();
        return {session, session.isEmpty() && isThere()};
    }

    void forget() override
    {
        const NoQuestions quiet;
        remove();
    }

private:
    CFMutableDictionaryRef entry() const
    {
        CFMutableDictionaryRef d = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(d, kSecClass, kSecClassGenericPassword);
        CFDictionarySetValue(d, kSecAttrService, name.ref);
        CFDictionarySetValue(d, kSecAttrAccount, CFSTR("session"));
        return d;
    }

    QByteArray get() const
    {
        const Held<CFMutableDictionaryRef> item(entry());
        CFDictionarySetValue(item.ref, kSecReturnData, kCFBooleanTrue);
        CFTypeRef found = nullptr;
        const OSStatus status = SecItemCopyMatching(item.ref, &found);
        const Held<CFTypeRef> data(found);
        return status == errSecSuccess && found ? QByteArray::fromCFData(static_cast<CFDataRef>(found)) : QByteArray();
    }

    // (without its data: the keychain tells every program that much)
    bool isThere() const
    {
        const Held<CFMutableDictionaryRef> item(entry());
        return SecItemCopyMatching(item.ref, nullptr) == errSecSuccess;
    }

    void remove() const
    {
        const Held<CFMutableDictionaryRef> item(entry());
        CFDictionarySetValue(item.ref, kSecReturnRef, kCFBooleanTrue);
        CFTypeRef found = nullptr;
        if (SecItemCopyMatching(item.ref, &found) != errSecSuccess) return;
        const Held<CFTypeRef> old(found);
        SecKeychainItemDelete(reinterpret_cast<SecKeychainItemRef>(const_cast<void*>(old.ref)));
    }

    Held<CFStringRef> name;
};
}

std::unique_ptr<AccountKeys> AccountKeys::System(const QString& entry) { return std::make_unique<MacKeys>(entry); }
