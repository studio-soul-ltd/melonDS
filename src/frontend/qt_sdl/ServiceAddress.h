/*
    Duotone: where one of our own services is (GPL-3.0, same as melonDS): the crash reports'
    (ReportSender.h), the gates' live lines (BoardsFeed.h).

    An address is https, or plain http to this computer (a test's stand-in); anything else counts as none.
*/
#ifndef SERVICEADDRESS_H
#define SERVICEADDRESS_H

#include <QString>

// `chosen` (a developer's or the config's), else the first line of `file` (the player's bundle has it).
// "" = nowhere set up; no / at the end.
QString ServiceAddress(const QString& chosen, const QString& file);

#endif
