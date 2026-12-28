/*
    Duotone: the player's account as the gifts need it (GiftAccount.h).
*/
#include "GiftAccount.h"

#include <QMetaObject>

#include "Account.h"

Gifts::Service GiftsFrom(Account* account)
{
    Gifts::Service s;
    s.connected = [account] { return account->view().phase == Account::Phase::Connected; };
    s.list = [account](const QString& save, AccountService::Done<AccountService::Gifts> done) {
        QMetaObject::invokeMethod(account, [=] { account->gifts(save, done); }, Qt::QueuedConnection);
    };
    s.take = [account](const QString& save, const QString& id, const QString& period, AccountService::Done<AccountService::Gift> done) {
        QMetaObject::invokeMethod(account, [=] { account->takeGift(save, id, period, done); }, Qt::QueuedConnection);
    };
    s.confirm = [account](const QString& save, const QString& id, const QString& period, AccountService::Done<AccountService::Confirmed> done) {
        QMetaObject::invokeMethod(account, [=] { account->confirmGift(save, id, period, done); }, Qt::QueuedConnection);
    };
    return s;
}
