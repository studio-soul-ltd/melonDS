/*
    Duotone: the session on Android (see AccountKeys.h): DuotoneKeys.java does it. GPL-3.0, like melonDS.
*/
#include "AccountKeys.h"

#include <QCoreApplication>
#include <QJniObject>

namespace
{
constexpr const char* JavaKeys = "com/duotone/melonds/DuotoneKeys";

class AndroidKeys : public AccountKeys
{
public:
    explicit AndroidKeys(const QString& entry) : name(entry) {}

    bool save(const QByteArray& session) override
    {
        return QJniObject::callStaticMethod<jboolean>(JavaKeys, "save", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Z", context().object(),
                                                      QJniObject::fromString(name).object<jstring>(), QJniObject::fromString(QString::fromLatin1(session)).object<jstring>());
    }

    QByteArray read() override
    {
        return QJniObject::callStaticObjectMethod(JavaKeys, "read", "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;", context().object(),
                                                  QJniObject::fromString(name).object<jstring>()).toString().toLatin1();
    }

    void forget() override
    {
        QJniObject::callStaticMethod<void>(JavaKeys, "forget", "(Landroid/content/Context;Ljava/lang/String;)V", context().object(),
                                           QJniObject::fromString(name).object<jstring>());
    }

private:
    static QJniObject context() { return QNativeInterface::QAndroidApplication::context(); }
    QString name;
};
}

std::unique_ptr<AccountKeys> AccountKeys::System(const QString& entry) { return std::make_unique<AndroidKeys>(entry); }
