#include "UiText.h"

#include <algorithm>

#include <QImage>

#include "TextAudit.h"

namespace
{
// Per font: a line's rows, the blank ones above every letter left out; a capital's rows
constexpr int BlankTop[] = {0, 0, 1}, LineRows[] = {15, 10, 12}, CapitalRows[] = {10, 7, 9};

// `words` as the font can have them, a letter each: accents put together, every space the plain one
QList<uint> Signs(const QString& words)
{
    QList<uint> letters;
    for (uint c : words.normalized(QString::NormalizationForm_C).toUcs4())
        letters << (QChar::isSpace(c) ? uint(' ') : c);
    return letters;
}

int Columns(const RomArt& art, const QString& words, int face)
{
    int n = 0;
    DuoGlyph g;
    for (uint c : Signs(words))
        if (art.letter(face, c, g) != RomArt::Letter::None) n += g.advance;
    return n;
}
}

int UiText::Width(const RomArt& art, const QString& words, UiType type) { return Columns(art, words, type.face) * type.scale; }
int UiText::High(UiType type) { return LineRows[type.face] * type.scale; }

QStringList UiText::Wrap(const RomArt& art, const QString& words, int wide, UiType type)
{
    QStringList lines;
    if (words.isEmpty()) return lines;
    for (const QString& paragraph : words.split('\n'))
    {
        QString line;
        for (QString word : paragraph.split(' ', Qt::SkipEmptyParts))
        {
            const QString longer = line.isEmpty() ? word : line + ' ' + word;
            if (Width(art, longer, type) <= wide) { line = longer; continue; }
            if (!line.isEmpty()) lines << line;
            while (word.size() > 1 && Width(art, word, type) > wide)
            {
                qsizetype n = word.size() - 1;
                while (n > 1 && Width(art, word.left(n), type) > wide) n--;
                if (n > 1 && word[n - 1].isHighSurrogate()) n--;
                lines << word.left(n);
                word = word.mid(n);
            }
            line = word;
        }
        lines << line;
    }
    return lines;
}

std::vector<UiLine> UiText::Wrap(const RomArt& art, const UiLine& words, int wide, UiType type)
{
    QString all;
    for (const UiRun& run : words) all += run.words;
    std::vector<UiLine> lines;
    size_t run = 0;
    qsizetype in = 0, at = 0;   // the next sign: in words[run], in all of them
    auto next = [&] {
        while (run < words.size() && in >= words[run].words.size()) { run++; in = 0; }
    };
    for (const QString& wrapped : Wrap(art, all, wide, type))
    {
        UiLine line;
        size_t last = words.size();   // the run its last sign is of
        for (const QChar sign : wrapped)
        {
            // what the break swallowed: spaces and the \n
            while (at < all.size() && all[at] != sign) { next(); in++; at++; }
            next();
            if (run >= words.size()) break;
            if (run != last) line.push_back({QString(), words[run].ink, words[run].theirs});
            last = run;
            line.back().words += sign;
            in++; at++;
        }
        lines.push_back(line);
    }
    return lines;
}

UiLine UiText::Fit(const RomArt& art, const UiLine& line, int wide, UiType type)
{
    int all = 0;
    for (const UiRun& run : line) all += Width(art, run.words, type);
    if (all - type.scale <= wide) return line;   // (the gap after the last letter needs no room)
    const QString dots = QStringLiteral("\u2026");
    int left = wide - Width(art, dots, type) + type.scale;
    UiLine cut;
    for (const UiRun& run : line)
    {
        UiRun part = run;
        while (!part.words.isEmpty() && Width(art, part.words, type) > left) part.words.chop(part.words.back().isLowSurrogate() ? 2 : 1);
        left -= Width(art, part.words, type);
        const bool whole = part.words == run.words;
        if (!whole) part.words += dots;
        cut.push_back(part);
        if (!whole) break;
    }
    return cut;
}

QString UiText::Lacks(const RomArt& art, const QString& words, UiType type)
{
    DuoGlyph g;
    for (uint c : Signs(words))
        if (art.letter(type.face, c, g) == RomArt::Letter::StandIn) return QString::fromUcs4(reinterpret_cast<const char32_t*>(&c), 1);
    return QString();
}

void UiText::Draw(QPainter& p, const RomArt& art, QPoint topLeft, const UiLine& line, UiType type)
{
    QString all;
    for (const UiRun& run : line) all += run.words;
    const int columns = Columns(art, all, type.face), top = BlankTop[type.face], rows = LineRows[type.face];
    if (columns <= 0) return;
    constexpr int Reach = 16;   // (a letter's shadow may go past its distance)
    QImage picture(columns + Reach, rows, QImage::Format_ARGB32_Premultiplied);
    picture.fill(0);
    int pen = 0;
    DuoGlyph g;
    for (const UiRun& run : line)
        for (uint c : Signs(run.words))
        {
            if (art.letter(type.face, c, g) == RomArt::Letter::None) continue;
            for (int y = top; y < std::min<int>(g.high, top + rows); y++)
                for (int x = 0; x < g.width; x++)
                {
                    const int shade = g.shades[y * g.wide + x], at = pen + g.left + x;
                    if (shade && at < picture.width()) picture.setPixel(at, y - top, shade == 1 ? run.ink.letter : run.ink.shadow);
                }
            pen += g.advance;
        }
    p.drawImage(QRect(topLeft, picture.size() * type.scale), picture);
    TextAudit::Wrote(p, all, QRectF(topLeft, QSize(columns, rows) * type.scale), CapitalRows[type.face] * type.scale);
}
