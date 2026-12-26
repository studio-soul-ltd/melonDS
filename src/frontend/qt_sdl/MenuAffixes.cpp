/*
    Duotone: a Pokemon's affixes drawn in the menus' look (GPL-3.0, same as melonDS): MenuAffixes.h.
*/
#include "MenuAffixes.h"

#include <algorithm>

#include "AffixHelp.h"
#include "PanelStyle.h"

using namespace MenuStyle;

namespace MenuAffixes
{
namespace
{
struct Fit { int columns; qreal name, text; };
// tried in this order; the last is used whether they fit or not
const Fit Fits[] = {{1, 17, 15}, {2, 17, 15}, {1, 15, 13}, {2, 15, 13}, {1, 14, 12}, {2, 14, 12}, {1, 13, 11}, {2, 13, 11}, {2, 12, 10}, {2, 11, 9}, {2, 10, 8}};
constexpr qreal ColumnGap = 14, RowGap = 8, SplitGap = 1;

qreal Lines(QPainter& p, const QString& words, qreal w)
{
    return words.isEmpty() ? 0 : p.fontMetrics().boundingRect(QRect(0, 0, int(w), 100000), Qt::TextWordWrap, words).height();
}

qreal WordsHeight(QPainter& p, const Canvas& c, const AffixLines::Shown& a, qreal w)
{
    return Lines(p, a.text, w) + (a.split.isEmpty() ? 0 : c.u(SplitGap) + Lines(p, a.split, w));
}

qreal NameHeight(const Canvas& c, const Fit& f) { return c.u(f.name * 1.35); }

struct Laid { const Fit* fit; std::vector<QRectF> places; bool fits; };

// The biggest fit whose rows stay in r (none: the last, `fits` false)
Laid LayOut(QPainter& p, const Canvas& c, const QRectF& r, const std::vector<AffixLines::Line>& lines)
{
    Laid laid{};
    for (const Fit& f : Fits)
    {
        laid = {&f, {}, false};
        const qreal w = (r.width() - (f.columns - 1) * c.u(ColumnGap)) / f.columns;
        qreal y = r.top(), row = 0;
        Font(p, c, f.text);
        for (size_t i = 0; i < lines.size(); i++)
        {
            const int column = int(i) % f.columns;
            if (i && column == 0) { y += row + c.u(RowGap); row = 0; }
            const qreal h = NameHeight(c, f) + std::max(WordsHeight(p, c, lines[i].shown(false), w), WordsHeight(p, c, lines[i].shown(true), w));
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
    const Laid laid = LayOut(p, c, r, lines);
    const Fit& f = *laid.fit;
    for (size_t i = 0; i < lines.size(); i++)
    {
        const AffixLines::Shown& a = lines[i].shown(numbers(int(i)));
        const QRectF& at = laid.places[i];
        Font(p, c, f.name);
        Text(p, QRectF(at.left(), at.top(), at.width(), NameHeight(c, f)), Qt::AlignLeft | Qt::AlignVCenter,
             p.fontMetrics().elidedText(a.name, Qt::ElideRight, int(at.width())),
             lines[i].prefix ? PanelStyle::Duo::Blue : PanelStyle::Duo::Pink);
        Font(p, c, f.text);
        const QRectF words = at.adjusted(0, NameHeight(c, f), 0, 0);
        Text(p, words, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, a.text, a.numbers ? t.text : t.textDim);
        if (!a.split.isEmpty())
            Text(p, words.adjusted(0, Lines(p, a.text, at.width()) + c.u(SplitGap), 0, 0), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, a.split, t.textDim);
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
