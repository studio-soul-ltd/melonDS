/*
    Duotone: the team's pictures for /team, drawn and sent (see AccountTeamPictures.h). GPL-3.0, like melonDS.
*/
#include "AccountTeamPictures.h"

#include <utility>

#include <QThread>

using Kind = AccountService::Kind;
using Way = Account::Line::Way;

AccountTeamPictures::AccountTeamPictures(Account& account, AccountService& service, Parts parts) : account(account), service(service), parts(std::move(parts)) {}

AccountTeamPictures::~AccountTeamPictures()
{
    if (!drawing) return;
    drawing->wait();
    delete drawing;
}

void AccountTeamPictures::accountChanged(const Account::View& v)
{
    const bool gone = v.phase == Account::Phase::NotConnected;
    const bool off = v.phase == Account::Phase::Connected && !v.changing && !v.on[Account::SyncTeam];
    if (!gone && !off) return;
    job.reset();
    givenUp.clear();
    tried.invalidate();   // (on again, or connected again: at once)
    // (the service deleted them: switched on again they are sent again)
    if (off) account.remembered().setTeamSent({});
}

void AccountTeamPictures::step(const AccountTeam& team)
{
    if (job) { send(); return; }
    if (drawing) return;
    const Account::Line line = account.line(Account::SyncTeam);
    if (line.way != Way::Open) return;
    const QString player = account.view().name;
    const QByteArray seen = team.pictureKey(player);
    if (seen != key)
    {
        key = seen;
        still.start();
    }
    if (key == givenUp || key == account.remembered().teamSent().key) return;
    if (still.elapsed() < parts.stillMs || tooSoon()) return;
    draw(team, player, line.session);
}

bool AccountTeamPictures::tooSoon() const
{
    if (tried.isValid() && tried.elapsed() < parts.againMs) return true;
    const AccountMarks::Team sent = account.remembered().teamSent();
    if (sent.key.isEmpty()) return false;
    const qint64 ago = parts.now() - sent.at;
    return ago >= 0 && ago < parts.everyS;   // (less than nothing: the clock was set back)
}

void AccountTeamPictures::draw(const AccountTeam& team, const QString& player, const QByteArray& session)
{
    tried.start();
    job = std::make_shared<Job>(Job{session, key});
    const auto pictures = std::make_shared<Drawn>();
    drawing = QThread::create([pictures, draw = parts.draw, team, player] { *pictures = draw(team, player); });
    connect(drawing, &QThread::finished, this, [this, pictures, of = job] {
        drawing->deleteLater();
        drawing = nullptr;
        drawn(of, std::move(*pictures));
    });
    drawing->start(QThread::LowPriority);
}

void AccountTeamPictures::drawn(const std::shared_ptr<Job>& of, Drawn pictures)
{
    if (job != of) return;
    if (pictures && !pictures->empty())
    {
        job->pictures = std::move(*pictures);
        send();
        return;
    }
    if (pictures) givenUp = job->key;
    job.reset();
}

// Each Pokemon's, then the whole team's, then a longer team's rest goes: /team never shows more than there is
void AccountTeamPictures::send()
{
    if (job->pictures.empty() || job->asking) return;
    const Account::Line line = account.line(Account::SyncTeam);
    if (line.way == Way::Later) return;
    if (line.way == Way::Shut || line.session != job->session) { job.reset(); return; }

    const size_t mons = job->pictures.size() - 1;
    const size_t at = job->done;
    const bool drop = at == mons + 1 && mons < 6;
    if (at > mons && !drop)
    {
        account.remembered().setTeamSent({job->key, parts.now()});
        job.reset();
        return;
    }
    // From its first picture on the service no longer has the team before whole, also when this one breaks off
    if (at == 0) account.remembered().setTeamSent({});
    job->asking = true;
    const auto told = [this, of = job](const auto& a) { answered(of, a); };
    if (drop) { service.dropPictures(job->session, int(mons) + 1, told); return; }
    const size_t number = at < mons ? at + 1 : 0;
    service.putPicture(job->session, int(number), job->pictures[number], told);
}

void AccountTeamPictures::answered(const std::shared_ptr<Job>& of, const AccountService::Answer<AccountService::Sent>& a)
{
    if (job != of) return;
    job->asking = false;
    job->done++;
    if (a.kind == Kind::Ok) { send(); return; }
    job.reset();   // (no answer: drawn and sent again in a while, all of them)
    if (a.kind == Kind::SignedOut) account.over(of->session);
    else if (a.status == AccountService::SwitchedOff) account.lookAgain(of->session);
    else if (a.kind == Kind::Refused) givenUp = of->key;
}
