#include "RomArt.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>

#include <QFont>
#include <QFontMetrics>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QStringList>

#include "PanelStyle.h"

namespace
{
std::mutex MistakesLock;
QStringList Mistakes;

// What stands where a part couldn't be made
QImage Plate(QSize size)
{
    QImage plate(size.isEmpty() ? QSize(8, 8) : size, QImage::Format_ARGB32);
    plate.fill(qRgb(0x41, 0x41, 0x41));
    return plate;
}

// ---- StandIn(): ours -----------------------------------------------------------------------------

// A letter of our font, at its own 16 pixels, on the line the game's font of that number stands on
constexpr int Baseline[] = {12, 9, 11}, CellHigh[] = {15, 10, 13};
constexpr int Outlined = 2;   // the font whose shadow goes all round
constexpr int Side = 16;      // DuoGlyph's room

DuoGlyph DrawLetter(int face, char32_t c, const QFont& font, int advance)
{
    QImage img(Side, Side, QImage::Format_ARGB32_Premultiplied);
    img.fill(0);
    QPainter p(&img);
    p.setFont(font);
    p.setPen(Qt::white);
    const int rim = face == Outlined;   // (room for its left side)
    p.drawText(QPoint(rim, Baseline[face]), QString::fromUcs4(&c, 1));
    p.end();
    DuoGlyph g{};
    g.wide = Side;
    g.high = CellHigh[face];
    auto there = [&](int x, int y) { return x >= 0 && y >= 0 && x < Side && y < Side && qAlpha(img.pixel(x, y)) > 127; };
    for (int y = 0; y < g.high; y++)
        for (int x = 0; x < Side; x++)
        {
            bool shadow = there(x - 1, y) || there(x, y - 1) || there(x - 1, y - 1);
            for (int by = -1; face == Outlined && by <= 1; by++)
                for (int bx = -1; bx <= 1; bx++) shadow = shadow || there(x + bx, y + by);
            const int shade = there(x, y) ? 1 : shadow ? 2 : 0;
            g.shades[y * Side + x] = uint8_t(shade);
            if (shade) g.width = std::max(g.width, uint8_t(x + 1));   // (the widest row, not the lowest: a p is more than its stem)
        }
    g.advance = uint8_t(advance + rim);
    return g;
}

RomArt::Letter OurLetter(int face, char32_t c, DuoGlyph& out)
{
    if (face < 0 || face > Outlined) return RomArt::Letter::None;
    struct Drawn { DuoGlyph glyph; RomArt::Letter how; };
    static std::mutex lock;
    static std::map<std::pair<int, char32_t>, Drawn> letters;
    std::lock_guard<std::mutex> held(lock);
    auto found = letters.find({face, c});
    if (found == letters.end())
    {
        QFont font;
        PanelStyle::SetGameFont(font, PanelStyle::GameFontEm);
        font.setStyleStrategy(QFont::StyleStrategy(QFont::NoAntialias | QFont::NoFontMerging));
        const QFontMetrics metrics(font);
        const bool has = metrics.inFontUcs4(c);
        const char32_t shown = has ? c : U'?';
        found = letters.emplace(std::pair{face, c}, Drawn{DrawLetter(face, shown, font, metrics.horizontalAdvance(QString::fromUcs4(&shown, 1))),
                                                          has ? RomArt::Letter::Itself : RomArt::Letter::StandIn}).first;
    }
    out = found->second.glyph;
    return found->second.how;
}

QRgb ToneOf(const RomArt::Tones& tones, const char* role, QRgb own)
{
    for (const auto& [name, colour] : tones) if (!strcmp(name, role)) return colour;
    return own;
}

// The game's button as its approved picture has it: a frame of three lines round its face, the corners cut
QImage OurPill(QSize size, const RomArt::Tones& tones)
{
    const QRgb edge = ToneOf(tones, "edge", 0xFF202028), rim = ToneOf(tones, "rim", 0xFF9A9AAA), face = ToneOf(tones, "face", 0xFF383851);
    QImage img(size, QImage::Format_ARGB32);
    img.fill(0);
    const int cut = std::clamp(size.height() / 2 - 2, 0, 6);
    for (int y = 0; y < size.height(); y++)
    {
        const int fromEnd = std::min(y, size.height() - 1 - y), in = std::max(0, cut - fromEnd);
        for (int x = in; x < size.width() - in; x++)
        {
            const int deep = std::min(fromEnd, std::min(x, size.width() - 1 - x) - in);
            img.setPixel(x, y, deep == 1 ? rim : deep <= 2 ? edge : face);
        }
    }
    return img;
}

// There is more this way: a triangle of 8 x 4 with its edge, in the middle of 8 x 8
QImage OurArrow(bool down, const RomArt::Tones& tones)
{
    const QRgb edge = ToneOf(tones, "edge", 0xFF202028), face = ToneOf(tones, "face", 0xFFF8F8F8);
    QImage img(8, 8, QImage::Format_ARGB32);
    img.fill(0);
    for (int row = 0; row < 4; row++)   // (from its broad end to its tip)
        for (int x = row; x < 8 - row; x++)
            img.setPixel(x, down ? 2 + row : 5 - row, row == 0 || x == row || x == 7 - row ? edge : face);
    return img;
}

// A badge that is won: a stone in its colour
QImage OurBadge(int number)
{
    constexpr QRgb Stones[8] = {0xFFC4C8D6, 0xFFA85CCC, 0xFF84C440, 0xFFFAD240, 0xFFC48C54, 0xFF70C4F4, 0xFF9678C4, 0xFF4080EC};
    QImage img(32, 64, QImage::Format_ARGB32);
    img.fill(0);
    for (int y = 18; y < 46; y++)
    {
        const int half = std::min(y - 17, 46 - y);
        for (int x = 16 - half; x < 16 + half; x++)
            img.setPixel(x, y, x == 16 - half || x == 15 + half ? QColor(Stones[number]).lighter(150).rgb() : Stones[number]);
    }
    return img;
}
}

const RomArt& RomArt::StandIn()
{
    static const RomArt ours;
    return ours;
}

RomArt::Letter RomArt::letter(int face, char32_t c, DuoGlyph& out) const
{
    return ours() ? OurLetter(face, c, out) : Letter(duo_screen_art_glyph(art, face, c, &out));
}

void RomArt::Mistake(const QString& what)
{
#ifndef IRON_RELEASE
    std::lock_guard<std::mutex> lock(MistakesLock);
    if (Mistakes.contains(what)) return;
    Mistakes << what;
    fprintf(stderr, "Duotone: the new look: %s\n", qPrintable(what));
#endif
}

RomArt::RomArt(const QString& romFile) : art(duo_screen_art_open(romFile.toUtf8().constData())) {}

bool RomArt::has(const char* name) const
{
    int w = 0, h = 0;
    return !ours() && duo_screen_art_part(art, name, nullptr, 0, &w, &h, nullptr, 0) == 1;
}

QImage RomArt::part(const char* name, QSize size, const Tones& tones) const
{
    if (ours())
    {
        if (!strcmp(name, "pill")) return OurPill(size == QSize() ? QSize(22, 24) : size, tones);
        if (!strncmp(name, "badge.", 6) && name[6] >= '0' && name[6] <= '7') return OurBadge(name[6] - '0');
        if (!strcmp(name, "more.up") || !strcmp(name, "more.down")) return OurArrow(!strcmp(name, "more.down"), tones);
        Mistake(QString("there is no \"%1\" of ours").arg(name));
        return Plate(size);
    }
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
    return Plate(size);
}

QJsonObject RomArt::report() const
{
    QJsonObject o{{"ours", true}};
    if (!ours())
    {
        char* text = duo_screen_art_report(art);
        o = QJsonDocument::fromJson(text).object();
        duo_string_free(text);
    }
    std::lock_guard<std::mutex> lock(MistakesLock);
    o["mistakes"] = QJsonArray::fromStringList(Mistakes);
    return o;
}
