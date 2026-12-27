#include "SaveAge.h"

#include <algorithm>

#include <QFile>
#include <QFileInfo>

SaveAge::Saved SaveAge::of(const std::string& save)
{
    QFile file(QString::fromStdString(save));
    const QDateTime written = QFileInfo(file).lastModified();
    if (!written.isValid()) return {};   // (no file)
    if (save != path || written != date)
    {
        if (file.open(QIODevice::ReadOnly))
        {
            path = save;
            date = written;
            game = HoldsGame(file);
        }
        else if (save != path) return {false, false};   // (another program holds it: asked again next time. A save read before keeps its game)
    }
    const qint64 seconds = written.secsTo(QDateTime::currentDateTime());
    return {game, true, seconds < -60 ? -1 : int(std::max<qint64>(0, seconds) / 60)};
}

bool SaveAge::HoldsGame(QIODevice& save)
{
    constexpr qint64 Name = 0x19404, Copy = 0x26000;   // the player block's name (u16 characters), and the second copy of it all
    for (const qint64 at : {Name, Name + Copy})
    {
        unsigned char first[2];
        if (!save.seek(at) || save.read(reinterpret_cast<char*>(first), 2) != 2) continue;
        const int character = first[0] | first[1] << 8;
        if (character != 0 && character != 0xFFFF) return true;
    }
    return false;
}

QString SaveAge::Words(int minutes)
{
    const auto ago = [](int n, const char* one, const char* more) { return QString("%1 %2 ago").arg(n).arg(n == 1 ? one : more); };
    if (minutes < 0) return {};
    if (minutes < 1) return "just now";
    if (minutes < 60) return ago(minutes, "min", "min");
    if (minutes < 60 * 24) return ago(minutes / 60, "hour", "hours");
    return ago(minutes / (60 * 24), "day", "days");
}
