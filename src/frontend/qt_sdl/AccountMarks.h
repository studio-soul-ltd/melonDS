/*
    Duotone: what the settings remember of the account (Duotone docs/ACCOUNT_CLIENT.md). GPL-3.0, like melonDS.

    Two marks of the connection, not of a save. Neither says how old the player is, and nothing else about them is
    written anywhere (the session: AccountKeys.h).
*/
#ifndef ACCOUNTMARKS_H
#define ACCOUNTMARKS_H

#include <memory>

class AccountMarks
{
public:
    virtual ~AccountMarks() = default;

    // The questions after connecting were asked, or weren't to be: not again until the player is disconnected. (Connecting
    // again after a Mac's update isn't that. Whether it is the same account then nobody knows: who it was isn't stored)
    virtual bool questionsDone() const = 0;
    virtual void setQuestionsDone(bool done) = 0;
    // The thank-you is in a saved file: a new save doesn't bring it again. It goes with the connection
    virtual bool thanksGiven() const = 0;
    virtual void setThanksGiven(bool given) = 0;

    // The app's settings (Duotone.Account...)
    static std::unique_ptr<AccountMarks> InSettings();
};

#endif
