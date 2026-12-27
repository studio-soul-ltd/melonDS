/*
    Duotone: the key store's own thread (see AccountKeys.h). GPL-3.0, like melonDS.
*/
#include "AccountKeys.h"

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>

#include <QMetaObject>
#include <QPointer>

struct AccountVault::Work
{
    std::unique_ptr<AccountKeys> keys;
    std::mutex mutex;
    std::condition_variable changed;
    std::deque<std::function<void(AccountKeys&)>> todo;
    bool closing = false, ended = false;

    void add(std::function<void(AccountKeys&)> f)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            todo.push_back(std::move(f));
        }
        changed.notify_all();
    }

    void run()
    {
        std::unique_lock<std::mutex> lock(mutex);
        for (;;)
        {
            changed.wait(lock, [this] { return closing || !todo.empty(); });
            if (todo.empty()) break;   // (closing: what was asked for is done first)
            const auto next = std::move(todo.front());
            todo.pop_front();
            lock.unlock();
            next(*keys);
            lock.lock();
        }
        ended = true;
        changed.notify_all();
    }
};

namespace
{
// `done` on the thread of `to`, if `to` is still there then. (A QPointer is only safe to look at on that thread, so a
// messenger takes it there unread)
template <class Value>
std::function<void(Value)> OnThreadOf(QObject* to, std::function<void(Value)> done)
{
    auto alive = std::make_shared<QPointer<QObject>>(to);
    return [alive, thread = to->thread(), done = std::move(done)](Value v) {
        auto* messenger = new QObject;
        messenger->moveToThread(thread);
        QMetaObject::invokeMethod(messenger, [messenger, alive, done, v] {
            messenger->deleteLater();
            if (*alive) done(v);
        }, Qt::QueuedConnection);
    };
}
}

AccountVault::AccountVault(std::unique_ptr<AccountKeys> keys) : work(std::make_shared<Work>())
{
    work->keys = std::move(keys);
    std::thread([w = work] { w->run(); }).detach();   // (it holds `work` itself: see the end)
}

AccountVault::~AccountVault()
{
    std::unique_lock<std::mutex> lock(work->mutex);
    work->closing = true;
    work->changed.notify_all();
    // a save just asked for still gets there; a store that waits for the player doesn't keep the app open
    work->changed.wait_for(lock, std::chrono::seconds(2), [this] { return work->ended; });
}

void AccountVault::save(const QByteArray& session, QObject* to, std::function<void(bool)> done)
{
    work->add([session, answer = OnThreadOf<bool>(to, std::move(done))](AccountKeys& k) { answer(k.save(session)); });
}

void AccountVault::read(QObject* to, std::function<void(AccountKeys::Stored)> done)
{
    work->add([answer = OnThreadOf<AccountKeys::Stored>(to, std::move(done))](AccountKeys& k) { answer(k.read()); });
}

void AccountVault::forget()
{
    work->add([](AccountKeys& k) { k.forget(); });
}
