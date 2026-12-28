/*
    Duotone: what the game sends and fetches for a connected player on its own (see AccountErrands.h). GPL-3.0, like
    melonDS.
*/
#include "AccountErrands.h"

#include <utility>

#include <QTimer>

using Kind = AccountService::Kind;
using Way = Account::Line::Way;

AccountErrands::AccountErrands(Account& account, AccountPieces pieces, Parts p, QObject* parent)
    : QObject(parent), account(account), pieces(pieces), parts(std::move(p)), service(account.serviceAddress(), parts.limitMs),
      pictures(account, service, parts.pictures)
{
    // (a moment later: the account is still in the middle of what changed it)
    account.onChange([this] {
        pictures.accountChanged(this->account.view());
        here([this] { step(); });
    });
}

AccountErrands::~AccountErrands() { account.onChange({}); }

// (always a moment later: who says it may hold the shell's lock, which parts.messages takes)
void AccountErrands::here(std::function<void()> what) { QMetaObject::invokeMethod(this, std::move(what), Qt::QueuedConnection); }

void AccountErrands::step()
{
    clearMessages();
    sendReports();
    fetchMessages();
    tellRead();
    sendPlayData();
    if (team && pieces.has(AccountPiece::SyncTeam)) pictures.step(*team);
}

void AccountErrands::clearMessages()
{
    if (!showsMessages) return;
    const Account::View v = account.view();
    const bool off = v.phase == Account::Phase::Connected && !v.changing && !v.on[Account::MayMessage];
    if (!off && v.phase != Account::Phase::NotConnected) return;
    showsMessages = false;
    parts.messages({});
}

// ---- the name on a report -------------------------------------------------------------------------

void AccountErrands::reportSent(const QString& id)
{
    here([this, id] {
        if (!pieces.has(AccountPiece::ReportName)) return;
        reports << id;
        step();
    });
}

void AccountErrands::sendReports()
{
    if (reports.isEmpty()) return;
    const Account::Line line = account.line(Account::ReportName);
    if (line.way == Way::Later) return;
    const QStringList now = std::exchange(reports, {});
    if (line.way == Way::Shut) return;
    for (const QString& id : now)
        service.reportIsMine(line.session, id, [this, id, session = line.session](const auto& a) {
            if (over(a, session)) return;
            const bool again = a.kind == Kind::Later && a.status != AccountService::TooMany && !reportsAgain.contains(id);
            if (!again) { reportsAgain.removeAll(id); return; }
            reportsAgain << id;
            QTimer::singleShot(parts.reportAgainMs, this, [this, id] { reports << id; step(); });
        });
}

// ---- messages ------------------------------------------------------------------------------------

void AccountErrands::opened()
{
    here([this] {
        wantsMessages = pieces.has(AccountPiece::Messages);
        step();
    });
}

void AccountErrands::fetchMessages()
{
    if (!wantsMessages) return;
    const Account::Line line = account.line(Account::MayMessage);
    if (line.way != Way::Open) return;
    wantsMessages = false;
    service.messages(line.session, [this, session = line.session](const auto& a) {
        if (over(a, session) || a.kind != Kind::Ok) return;
        const Account::Line now = account.line(Account::MayMessage);
        if (now.way == Way::Open && now.session == session) take(a.yes);
        else wantsMessages = true;   // (a switch was touched meanwhile: asked again once it is settled)
    });
}

void AccountErrands::take(const std::vector<AccountMail::Message>& waiting)
{
    std::vector<AccountMail::Message> fresh;
    for (const auto& m : waiting)
    {
        if (!closed.contains(m.id)) fresh.push_back(m);
        else if (!read.contains(m.id)) read << m.id;   // (the service hasn't heard that it was read)
    }
    showsMessages = !fresh.empty();
    parts.messages(std::move(fresh));
    tellRead();
}

void AccountErrands::seen(const QString& id)
{
    here([this, id] {
        if (!pieces.has(AccountPiece::Messages)) return;
        closed << id;
        read << id;
        step();
    });
}

void AccountErrands::tellRead()
{
    if (read.isEmpty()) return;
    const Account::Line line = account.line(Account::MayMessage);
    if (line.way == Way::Later) return;
    const QStringList now = std::exchange(read, {});
    if (line.way == Way::Shut) return;
    for (const QString& id : now)
        service.messageRead(line.session, id, [this, session = line.session](const auto& a) { over(a, session); });
}

// ---- the team -------------------------------------------------------------------------------------

void AccountErrands::playing(const AccountTeam& now)
{
    here([this, now] {
        // (another save may have one more too)
        if (team && now.save == team->save && now.badges == team->badges + 1) badgeWon = true;
        team = now;
        step();
    });
}

void AccountErrands::sendPlayData()
{
    if (!team || !pieces.has(AccountPiece::PlayData)) return;
    const QString day = parts.today().toString(Qt::ISODate);
    if (!badgeWon && account.remembered().playDataDay() == day) return;
    const QJsonObject entry = team->playData(parts.version);
    if (entry.isEmpty()) return;
    const Account::Line line = account.line(Account::Telemetry);
    if (line.way != Way::Open) return;
    // (marked before it is sent: one that got lost isn't worth a second one of the same day)
    account.remembered().setPlayDataDay(day);
    badgeWon = false;
    service.playData(line.session, entry, [this, session = line.session](const auto& a) { over(a, session); });
}
