/*
    Duotone: a Pokemon's affixes drawn in the menus' look (GPL-3.0, same as melonDS): MenuAffixes.h.
*/
#include "MenuAffixes.h"

#include <algorithm>

#include "AffixHelp.h"
#include "AffixRoom.h"
#include "PanelStyle.h"

using namespace MenuStyle;

namespace MenuAffixes
{
namespace
{
struct Fit { int columns; qreal name, text; };
// tried in this order; the last is used whether they fit or not
const Fit Fits[] = {{1, 17, 15}, {2, 17, 15}, {1, 15, 13}, {2, 15, 13}, {1, 14, 12}, {2, 14, 12}, {1, 13, 11}, {2, 13, 11}, {2, 12, 10}, {2, 11, 9}, {2, 10, 8}};
constexpr qreal ColumnGap = 14, RowGap = 8, CloseRowGap = 3, SplitGap = 1, NameSpace = 8;   // (NameSpace: between a name and a subtitle beside it)

// (in the painter's font as it is then)
AffixLines::Measure Lines(QPainter& p, qreal w)
{
    return [&p, w](const QString& words) { return p.fontMetrics().boundingRect(QRect(0, 0, int(w), 100000), Qt::TextWordWrap, words).height(); };
}

qreal NameHeight(const Canvas& c, const Fit& f) { return c.u(f.name * 1.35); }

// `lines`: what is drawn at `places`. beside[i]: the subtitle after affix i's name; often empty
struct Laid { const Fit* fit; std::vector<QRectF> places; bool fits; std::vector<AffixLines::Line> lines; std::vector<QString> beside; };

// Takes the subtitle out of `line`'s words: what of it stands after the name in w (empty: no room for it)
QString TakeBeside(QPainter& p, const Canvas& c, const Fit& f, qreal w, AffixLines::Line& line)
{
    const QString subtitle = line.plain.subtitle;
    line.plain.subtitle.clear();
    line.numbered.subtitle.clear();
    if (subtitle.isEmpty()) return {};
    Font(p, c, f.name);
    const int name = std::max(p.fontMetrics().horizontalAdvance(line.plain.name), p.fontMetrics().horizontalAdvance(line.numbered.name));
    Font(p, c, f.text);
    return name + c.u(NameSpace) + p.fontMetrics().horizontalAdvance(subtitle) <= w ? subtitle : QString();
}

// The biggest fit whose rows stay in r (none: the last, `fits` false)
Laid LayOut(QPainter& p, const Canvas& c, const QRectF& r, const std::vector<AffixLines::Line>& lines, const AffixRoom& as = {})
{
    const qreal rowGap = c.u(as.closer ? CloseRowGap : RowGap);
    Laid laid{};
    for (const Fit& f : Fits)
    {
        laid = {&f, {}, false, lines, std::vector<QString>(lines.size())};
        const qreal w = (r.width() - (f.columns - 1) * c.u(ColumnGap)) / f.columns;
        qreal y = r.top(), row = 0;
        Font(p, c, f.text);
        for (size_t i = 0; i < lines.size(); i++)
        {
            const int column = int(i) % f.columns;
            if (i && column == 0) { y += row + rowGap; row = 0; }
            AffixLines::Line& line = laid.lines[i];
            if (as.beside) laid.beside[i] = TakeBeside(p, c, f, w, line);
            if (as.unbroken) for (QString* text : {&line.plain.text, &line.numbered.text}) text->replace('\n', ' ');
            const qreal h = NameHeight(c, f) + AffixLines::WordsHeight(line, Lines(p, w), c.u(SplitGap));
            laid.places.push_back(QRectF(r.left() + column * (w + c.u(ColumnGap)), y, w, h));
            row = std::max(row, h);
        }
        laid.fits = y + row <= r.bottom();
        if (laid.fits) break;
    }
    return laid;
}
}

bool FitsIn(QPainter& p, const Canvas& c, const QRectF& r, const std::vector<AffixLines::Line>& lines) { return LayOut(p, c, r, lines).fits; }

std::vector<QRectF> Paint(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, const std::vector<AffixLines::Line>& lines,
                          const std::function<bool(int)>& numbers)
{
    const bool gives = std::any_of(lines.begin(), lines.end(), [](const AffixLines::Line& l) { return AffixRoom::CanGive(l.plain.subtitle, l.plain.text + l.numbered.text); });
    Laid laid = LayOut(p, c, r, lines);
    if (gives) laid = AffixRoom::GiveWay(laid, [&](const AffixRoom& step) { return LayOut(p, c, r, lines, step); });
    const Fit& f = *laid.fit;
    for (size_t i = 0; i < lines.size(); i++)
    {
        const AffixLines::Shown& a = laid.lines[i].shown(numbers(int(i)));
        const QString& beside = laid.beside[i];
        const QRectF& at = laid.places[i];
        Font(p, c, f.name);
        Text(p, QRectF(at.left(), at.top(), at.width(), NameHeight(c, f)), Qt::AlignLeft | Qt::AlignVCenter,
             p.fontMetrics().elidedText(a.name, Qt::ElideRight, int(at.width())),
             lines[i].prefix ? PanelStyle::Duo::Blue : PanelStyle::Duo::Pink);
        const qreal after = p.fontMetrics().horizontalAdvance(a.name) + c.u(NameSpace);
        Font(p, c, f.text);
        if (!beside.isEmpty()) Text(p, QRectF(at.left() + after, at.top(), at.width() - after, NameHeight(c, f)), Qt::AlignLeft | Qt::AlignVCenter, beside, t.textDim);
        AffixLines::PaintWords(at.adjusted(0, NameHeight(c, f), 0, 0), a, Lines(p, at.width()), [&](const QRectF& to, const QString& words, bool quiet) {
            // (not clipped: Qt cuts at `to` once the words are a fraction too big, and an "I" at its left edge
            // was gone. LayOut made the room)
            Text(p, to, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap | Qt::TextDontClip, words, (a.bright() || !lines[i].plain.subtitle.isEmpty()) && !quiet ? t.text : t.textDim);
        }, c.u(SplitGap));
    }
    return laid.places;
}

void Help(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, bool right, const AffixLines::Key& key, const QString& what, const QString& shows)
{
    Font(p, c, 12);
    AffixHelp::Paint(p, QRectF(r.left(), r.center().y() - c.u(9), r.width(), c.u(18)), right, AffixLines::HelpFor(key, what, shows), key.pads,
                     [&](const QRectF& at, int flags, const QString& s) { Text(p, at, flags, s, t.textDim); },
                     [&](const QString& s) { return p.fontMetrics().horizontalAdvance(s); });
}
}
