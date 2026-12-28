/*
    Duotone: the tests of what the account sends and fetches on its own (AccountErrands; part of duotone-account-tests).
    GPL-3.0, like melonDS.
*/
#ifndef ACCOUNTERRANDSTESTS_H
#define ACCOUNTERRANDSTESTS_H

#include <QString>

void errandsWithTrouble();                          // against a service that goes wrong on purpose
void errandsAtTheService(const QString& script);    // against the service's own code

#endif
