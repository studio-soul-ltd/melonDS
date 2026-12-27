#include "RomArt.h"

#include <mutex>

#include <QJsonArray>
#include <QJsonDocument>
#include <QStringList>

namespace
{
// A slip in a screen's code: a wrong name, role or size. Said once each in a developer's build
std::mutex MistakesLock;
QStringList Mistakes;

void Mistake()
{
#ifndef IRON_RELEASE
    const QString what = QString::fromUtf8(duo_last_error());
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
    int w = size.isValid() ? size.width() : 0, h = size.isValid() ? size.height() : 0;
    auto ask = [&](uint32_t* out) { return duo_screen_art_part(art, name, list.data(), list.size(), &w, &h, out, size_t(w) * h) == 1; };
    if (ask(nullptr))   // (its own size, or: can it be this one?)
    {
        QImage img(w, h, QImage::Format_ARGB32);   // (4 bytes a pixel: its rows have no gaps)
        if (!img.isNull() && ask(reinterpret_cast<uint32_t*>(img.bits()))) return img;
    }
    Mistake();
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
