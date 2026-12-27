#include "RomArt.h"

#include <cstdio>
#include <mutex>

#include <QJsonArray>
#include <QJsonDocument>
#include <QStringList>

namespace
{
// A slip in a screen's code: a wrong name, role or size. Said once each in a developer's build
std::mutex MistakesLock;
QStringList Mistakes;

void Mistake(const QString& what)
{
#ifndef IRON_RELEASE
    std::lock_guard<std::mutex> lock(MistakesLock);
    if (Mistakes.contains(what)) return;
    Mistakes << what;
    fprintf(stderr, "Duotone: the new look: %s\n", qPrintable(what));
#endif
}
}

RomArt::RomArt(const QString& romFile) : art(duo_screen_art_open(romFile.toUtf8().constData())) {}

QImage RomArt::part(const char* name, QSize size, const Tones& tones) const
{
    std::vector<DuoTone> list;
    for (const auto& [role, colour] : tones) list.push_back({role, colour});
    const bool own = size == QSize();
    int w = own ? 0 : size.width(), h = own ? 0 : size.height();
    auto ask = [&](uint32_t* out, size_t cap) { return duo_screen_art_part(art, name, list.data(), list.size(), &w, &h, out, cap) == 1; };
    if (!own && size.isEmpty())   // (0 x 0 would be answered with its own size)
        Mistake(QString("%1 is asked for %2 x %3").arg(name).arg(w).arg(h));
    else
    {
        if (ask(nullptr, 0))
        {
            QImage img(w, h, QImage::Format_ARGB32);   // (4 bytes a pixel: its rows have no gaps)
            if (!img.isNull() && ask(reinterpret_cast<uint32_t*>(img.bits()), size_t(w) * h)) return img;
        }
        Mistake(QString::fromUtf8(duo_last_error()));
    }
    QImage plate(size.isEmpty() ? QSize(8, 8) : size, QImage::Format_ARGB32);
    plate.fill(qRgb(0x41, 0x41, 0x41));
    return plate;
}

QJsonObject RomArt::report() const
{
    char* text = duo_screen_art_report(art);
    QJsonObject o = QJsonDocument::fromJson(text).object();
    duo_string_free(text);
    std::lock_guard<std::mutex> lock(MistakesLock);
    o["mistakes"] = QJsonArray::fromStringList(Mistakes);
    return o;
}
