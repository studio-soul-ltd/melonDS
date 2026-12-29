/*
    Duotone: what the settings remember of the account (see AccountMarks.h). GPL-3.0, like melonDS.
*/
#include "AccountMarks.h"

#include "Config.h"

namespace
{
constexpr const char* QuestionsDone = "Duotone.AccountQuestionsDone";
constexpr const char* ThanksGiven = "Duotone.AccountThanksGiven";
constexpr const char* PlayDataDay = "Duotone.AccountPlayDataDay";
constexpr const char* TeamSent = "Duotone.AccountTeamSent";
constexpr const char* TeamSentAt = "Duotone.AccountTeamSentAt";

class InConfig : public AccountMarks
{
public:
    bool questionsDone() const override { return is(QuestionsDone); }
    void setQuestionsDone(bool done) override { set(QuestionsDone, done); }
    bool thanksGiven() const override { return is(ThanksGiven); }
    void setThanksGiven(bool given) override { set(ThanksGiven, given); }
    QString playDataDay() const override { return text(PlayDataDay); }
    void setPlayDataDay(const QString& day) override { set(PlayDataDay, day); }
    Team teamSent() const override { return {text(TeamSent).toLatin1(), Config::GetGlobalTable().GetInt64(TeamSentAt)}; }
    void setTeamSent(const Team& team) override
    {
        const Team before = teamSent();
        if (before.key == team.key && before.at == team.at) return;
        Config::GetGlobalTable().SetInt64(TeamSentAt, team.at);
        Config::GetGlobalTable().SetQString(TeamSent, QString::fromLatin1(team.key));
        Config::Save();
    }

private:
    static bool is(const char* name) { return Config::GetGlobalTable().GetBool(name); }
    static QString text(const char* name) { return Config::GetGlobalTable().GetQString(name); }
    static void set(const char* name, bool value)
    {
        if (is(name) == value) return;
        Config::GetGlobalTable().SetBool(name, value);
        Config::Save();
    }
    static void set(const char* name, const QString& value)
    {
        if (text(name) == value) return;
        Config::GetGlobalTable().SetQString(name, value);
        Config::Save();
    }
};
}

std::unique_ptr<AccountMarks> AccountMarks::InSettings() { return std::make_unique<InConfig>(); }
