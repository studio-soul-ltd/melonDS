/*
    Duotone crash reports: what is taken out of a report (see ReportPrivacy.h). GPL-3.0, like melonDS.
*/
#include "ReportPrivacy.h"

#include <QDir>
#include <QRegularExpression>
#include <QString>

namespace ReportPrivacy
{
std::string Scrub(const std::string& text, const std::string& home)
{
    QString s = QString::fromUtf8(text.data(), int(text.size()));
    if (home.size() > 3)
    {
        const QString h = QString::fromStdString(home);
        s.replace(h, "~");
        s.replace(QDir::toNativeSeparators(h), "~");
        s.replace(QDir::fromNativeSeparators(h), "~");
    }
    // a home folder: the user's name runs to the next separator, quote or the line's end (Windows
    // names may hold spaces: "C:\Users\<first> <last>\...")
    static const QRegularExpression homes(R"((/Users/|/home/)[^/"'\r\n]+|[A-Za-z]:[\\/]Users[\\/][^\\/"'\r\n]+)");
    s.replace(homes, "~");
    static const QRegularExpression v4(R"((?<![\d.])(?:25[0-5]|2[0-4]\d|1?\d?\d)(?:\.(?:25[0-5]|2[0-4]\d|1?\d?\d)){3}(?![\d.]))");
    s.replace(v4, "<address>");
    // a MAC address written with dashes (Windows' way: AA-BB-CC-DD-EE-FF)
    static const QRegularExpression macDashes(R"((?<![0-9A-Fa-f-])[0-9A-Fa-f]{2}(?:-[0-9A-Fa-f]{2}){5}(?![0-9A-Fa-f-]))");
    s.replace(macDashes, "<address>");
    // IPv6 (and MAC addresses with colons): hex groups and colons; a time (22:33:48) is left alone
    static const QRegularExpression v6(R"((?<![\w:.])[0-9A-Fa-f]{1,4}:(?:[0-9A-Fa-f]{0,4}:){1,6}[0-9A-Fa-f]{0,4}(?![\w:]))");
    static const QRegularExpression hexLetter("[A-Fa-f]");
    QString out;
    qsizetype at = 0;
    for (auto it = v6.globalMatch(s); it.hasNext();)
    {
        const QRegularExpressionMatch m = it.next();
        const QString t = m.captured();
        const qsizetype colons = t.count(':');
        if (!(t.contains("::") || colons >= 5 || t.contains(hexLetter))) continue;
        out += s.mid(at, m.capturedStart() - at) + "<address>";
        at = m.capturedEnd();
    }
    out += s.mid(at);
    const QByteArray u = out.toUtf8();
    return std::string(u.constData(), size_t(u.size()));
}

void BlankFirmwareUser(std::string& ram)
{
    const std::size_t size = ram.size();
    if (size < FirmwareUserSize || (size & (size - 1)) != 0) return;   // (not a whole main RAM dump)
    const std::size_t at = (FirmwareUserAddress - 0x02000000u) & (size - 1);   // (main RAM is mirrored every `size`)
    if (at + FirmwareUserSize > size) return;
    ram.replace(at, FirmwareUserSize, FirmwareUserSize, '\0');
}
}  // namespace ReportPrivacy
