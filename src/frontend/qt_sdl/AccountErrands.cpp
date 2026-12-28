/*
    Duotone: what the game sends and fetches for a connected player on its own (see AccountErrands.h). GPL-3.0, like
    melonDS.
*/
#include "AccountErrands.h"

#include <memory>
#include <utility>

#include <QThread>
#include <QTimer>

using Kind = AccountService::Kind;
using Way = Account::Line::Way;

AccountErrands::AccountErrands(Account& account, AccountPieces pieces, Parts p, QObject* parent)
    : QObject(parent), account(account), pieces(pieces), parts(std::move(p)), service(account.serviceAddress(), parts.limitMs)
{
    // (a moment later: the account is still in the middle of what changed it)
    account.onChange([this] { here([this] { step(); }); });
}

AccountErrands::~AccountErrands()
{
    account.onChange({});
    if (!drawing) return;
    drawing->wait();
    delete drawing;
}

// (always a moment later: who says it may hold the shell's lock, which parts.messages takes)
void AccountErrands::here(std::function<void()> what) { QMetaObject::invokeMethod(this, std::move(what), Qt::QueuedConnection); }

void AccountErrands::step()
{
    tidy(account.view());
    sendReports();
    fetchMessages();
    tellRead();
    sendPlayData();
    drawTeam();
    sendPictures();
}

void AccountErrands::tidy(const Account::View& v)
{
    const bool connected = v.phase == Account::Phase::Connected && !v.changing;
    const bool gone = v.phase == Account::Phase::NotConnected;
    if (showsMessages && (gone || (connected && !v.on[Account::MayMessage])))
    {
        showsMessages = false;
        parts.messages({});
    }
    // (switched off, the service deleted the pictures: switched on again they are sent again)
    if (gone || (connected && !v.on[Account::SyncTeam])) givenUp.clear();
    if (connected && !v.on[Account::SyncTeam]) account.remembered().setTeamSent({});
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
            const bool again = a.kind == Kind::Later && !reportsAgain.contains(id);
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
        // (one more than a moment ago: won. Any other step is another save)
        if (badges >= 0 && now.badges == badges + 1) badgeWon = true;
        badges = now.badges;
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

void AccountErrands::drawTeam()
{
    if (!team || !pieces.has(AccountPiece::SyncTeam) || drawing || sending) return;
    const Account::Line line = account.line(Account::SyncTeam);
    if (line.way != Way::Open) return;
    const QString player = account.view().name;
    const QByteArray seen = team->pictureKey(player);
    if (seen != key)
    {
        key = seen;
        still.start();
    }
    if (key == givenUp || key == account.remembered().teamSent()) return;
    if (still.elapsed() < parts.teamStillMs || (drawnAt.isValid() && drawnAt.elapsed() < parts.teamEveryMs)) return;
    drawnAt.start();
    const auto pictures = std::make_shared<std::vector<QByteArray>>();
    drawing = QThread::create([pictures, draw = parts.draw, what = *team, player] { *pictures = draw(what, player); });
    connect(drawing, &QThread::finished, this, [this, pictures, session = line.session, drawn = key] {
        drawing->deleteLater();
        drawing = nullptr;
        if (pictures->size() < 2) return;
        sending = Sending{session, drawn, std::move(*pictures)};
        sendPictures();
    });
    drawing->start(QThread::LowPriority);
}

// Each Pokemon's, then the whole team's, then a longer team's rest goes: /team never shows more than there is
void AccountErrands::sendPictures()
{
    if (!sending || sending->asking) return;
    const Account::Line line = account.line(Account::SyncTeam);
    if (line.way == Way::Later) return;
    if (line.way == Way::Shut || line.session != sending->session) { sending.reset(); return; }

    const auto answered = [this](const auto& a) {
        const Sending was = *sending;
        sending->asking = false;
        sending->done++;
        if (a.kind == Kind::Ok) { sendPictures(); return; }
        sending.reset();   // (no answer: drawn and sent again in a while, all of them)
        if (!over(a, was.session) && a.kind == Kind::Refused) givenUp = was.key;
    };
    const size_t mons = sending->pictures.size() - 1;
    const size_t at = sending->done;
    const bool drop = at == mons + 1 && mons < 6;
    if (at > mons && !drop)
    {
        account.remembered().setTeamSent(sending->key);
        sending.reset();
        return;
    }
    sending->asking = true;
    if (drop) service.dropPictures(sending->session, int(mons) + 1, answered);
    else
    {
        const size_t number = at < mons ? at + 1 : 0;
        service.putPicture(sending->session, int(number), sending->pictures[number], answered);
    }
}
