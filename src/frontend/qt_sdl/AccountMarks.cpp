/*
    Duotone: what the settings remember of the account (see AccountMarks.h). GPL-3.0, like melonDS.
*/
#include "AccountMarks.h"

#include "Config.h"

namespace
{
constexpr const char* QuestionsDone = "Duotone.AccountQuestionsDone";
constexpr const char* ThanksGiven = "Duotone.AccountThanksGiven";

class InConfig : public AccountMarks
{
public:
    bool questionsDone() const override { return get(QuestionsDone); }
    void setQuestionsDone(bool done) override { set(QuestionsDone, done); }
    bool thanksGiven() const override { return get(ThanksGiven); }
    void setThanksGiven(bool given) override { set(ThanksGiven, given); }

private:
    static bool get(const char* name) { return Config::GetGlobalTable().GetBool(name); }
    static void set(const char* name, bool value)
    {
        if (get(name) == value) return;
        Config::GetGlobalTable().SetBool(name, value);
        Config::Save();
    }
};
}

std::unique_ptr<AccountMarks> AccountMarks::InSettings() { return std::make_unique<InConfig>(); }
