#include "RomArt.h"

#include <QJsonDocument>

RomArt::RomArt(const QString& romFile, const QString& ownPictures)
    : art(duo_screen_art_open(romFile.toUtf8().constData(), ownPictures.toUtf8().constData()))
{
}

QImage RomArt::part(const char* name, QSize size, const Tones& tones) const
{
    std::vector<DuoTone> list;
    for (const auto& [role, colour] : tones) list.push_back({role, colour});
    auto ask = [&](int& w, int& h, uint32_t* out, size_t cap) {
        return duo_screen_art_part(art, name, list.data(), list.size(), &w, &h, out, cap) == 1;
    };
    int w = size.isEmpty() ? 0 : size.width(), h = size.isEmpty() ? 0 : size.height();
    if (!ask(w, h, nullptr, 0))
    {
        QImage plate(size.isEmpty() ? QSize(8, 8) : size, QImage::Format_ARGB32);
        plate.fill(qRgb(0x41, 0x41, 0x41));
        return plate;
    }
    QImage img(w, h, QImage::Format_ARGB32);   // (4 bytes a pixel: its rows have no gaps)
    ask(w, h, reinterpret_cast<uint32_t*>(img.bits()), size_t(w) * h);
    return img;
}

QJsonObject RomArt::report() const
{
    char* text = duo_screen_art_report(art);
    const QJsonObject o = QJsonDocument::fromJson(text).object();
    duo_string_free(text);
    return o;
}
