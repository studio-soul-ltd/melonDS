// Duotone: what the battle's parts in the new look share (BattleLook.h). GPL-3.0, same as melonDS.
#include "BattleLook.h"

#include <iterator>
#include <utility>
#include <vector>

namespace BattleColours
{
constexpr QRgb Tags[] = {0xFFC8A000, 0xFF808080, 0xFF40A8C8, 0xFFD84818, 0xFF9040B0, 0xFF404040, 0xFFE83020, 0xFF2060E0,
                         0xFFD01818, 0xFFE07010, 0xFF2878D8, 0xFF183C90, 0xFF686868};
static_assert(std::size(Tags) == BattleLook::Tag::Kinds, "every kind of tag has its colour");
constexpr QRgb Edge = 0xFF000000;
}

namespace BattleLook
{
namespace
{
constexpr int Pad = 3;
bool IsArrow(QChar c) { return c == QChar(0x25B2) || c == QChar(0x25BC); }

// `words` as what stands between its arrows, and the arrows
QStringList Pieces(const QString& words)
{
    QStringList out;
    bool joined = false;
    for (const QChar c : words)
    {
        if (IsArrow(c) || !joined) out << QString(c);
        else out.last() += c;
        joined = !IsArrow(c);
    }
    return out;
}
}

QRgb ColourOf(Tag::Kind kind) { return BattleColours::Tags[kind]; }

Tag StatusTag(int status)
{
    static const char* const Words[] = {"PAR", "SLP", "FRZ", "BRN", "PSN"};
    return {Tag::Kind(status - 1), Words[status - 1]};
}

void Arrow(UiPainter& ui, QPoint at, int k, bool up, UiInk ink)
{
    constexpr int Rows[] = {1, 3, 3, 5, 5, 7, 7}, Count = int(std::size(Rows));
    for (const auto& [by, colour] : {std::pair(1, ink.shadow), std::pair(0, ink.letter)})
        for (int y = 0; y < Count; y++)
        {
            const int wide = Rows[up ? y : Count - 1 - y];
            ui.fill(QRect(at.x() + (1 + (7 - wide) / 2 + by) * k, at.y() + (y + by) * k, wide * k, k), colour);
        }
}

QString TimesWord(int times4)
{
    switch (times4)
    {
    case 16: return QStringLiteral("×4");
    case 8: return QStringLiteral("×2");
    case 4: return QStringLiteral("×1");
    case 2: return QStringLiteral("×0.5");
    case 1: return QStringLiteral("×0.25");
    case 0: return QStringLiteral("×0");
    default: return QString();
    }
}

int TagWidth(const UiPainter& ui, const Tag& tag, int k)
{
    int wide = 2 * Pad * k;
    for (const QString& s : Pieces(tag.words)) wide += IsArrow(s[0]) ? ArrowWide * k : ui.width(s, {UiType::Body.face, k});
    return wide;
}

int DrawTag(UiPainter& ui, QPoint at, const Tag& tag, int k)
{
    const QRect r(at, QSize(TagWidth(ui, tag, k), Tag::High * k));
    ui.fill(r, BattleColours::Edge);
    ui.fill(r.adjusted(k, k, -k, -k), ColourOf(tag.kind));
    int x = r.x() + Pad * k;
    for (const QString& s : Pieces(tag.words))
        if (IsArrow(s[0]))
        {
            Arrow(ui, QPoint(x, r.y() + 4 * k), k, s[0] == QChar(0x25B2), OnTag);
            x += ArrowWide * k;
        }
        else x += ui.text(QRect(x, r.y(), r.right() + 1 - x, r.height()), s, OnTag, {UiType::Body.face, k});
    return r.width();
}

namespace
{
Tag TimesTag(int times4)
{
    const Tag::Kind kind = times4 == 16 ? Tag::Times4 : times4 == 8 ? Tag::Times2 : times4 == 2 ? Tag::Half : times4 == 1 ? Tag::Quarter : Tag::None;
    return {kind, TimesWord(times4)};
}

// The pieces of `reach` from its left on: put(from, words, on a tag) draws one and gives back its width. The whole width
template <typename Put> int Lay(const Reach& reach, ReachStyle style, int k, const Put& put)
{
    int x = 0, gap = 0;
    const auto next = [&](const QString& words, bool tag)
    {
        if (words.isEmpty()) return;
        x += gap;
        x += put(x, words, tag);
        gap = (tag ? AfterTag : ReachGap) * k;
    };
    next(reach.ally ? QStringLiteral("ally") : QString(), false);
    next(TimesWord(reach.times4), style == ReachStyle::Tags && reach.times4 != 4);   // (×1 is nothing to point out)
    next(reach.words, false);
    return x;
}
}

int ReachWidth(const UiPainter& ui, const Reach& reach, ReachStyle style, int k)
{
    return Lay(reach, style, k, [&](int, const QString& words, bool tag) { return tag ? TagWidth(ui, TimesTag(reach.times4), k) : ui.width(words, {UiType::Body.face, k}); });
}

Reach FitReach(const UiPainter& ui, Reach reach, int wide, ReachStyle style, int k)
{
    const auto fits = [&] { return ReachWidth(ui, reach, style, k) <= wide; };
    if (!fits()) reach.ally = false;
    if (!fits()) reach.words.replace(QStringLiteral(" of sub"), QStringLiteral(" sub"));
    if (!fits()) reach.times4 = -1;
    return reach;
}

void DrawReach(UiPainter& ui, const QRect& in, const Reach& reach, ReachStyle style, int k)
{
    Lay(reach, style, k, [&](int from, const QString& words, bool tag)
    {
        const int x = in.x() + from;
        if (tag) return DrawTag(ui, QPoint(x, in.y() + (in.height() - Tag::High * k) / 2), TimesTag(reach.times4), k);
        const UiType type{UiType::Body.face, k};
        const bool aside = style == ReachStyle::Tags && words != reach.words;
        const int wide = ui.width(words, type);
        ui.text(QRect(x, in.y(), wide, in.height()), words, aside ? Grey : White, type);
        return wide;
    });
}

void Brackets(UiPainter& ui, const QRect& round, int k, bool rosa)
{
    constexpr int Long = 7, Thick = 2;
    const QRect r = round.adjusted(-3 * k, -3 * k, 3 * k, 3 * k);
    const auto corners = [&](int out, QRgb colour)
    {
        for (const bool right : {false, true})
            for (const bool low : {false, true})
            {
                const int longer = Long * k + 2 * out, thick = Thick * k + 2 * out;
                const auto corner = [&](int w, int h)
                {
                    ui.fill(QRect(right ? r.x() + r.width() + out - w : r.x() - out, low ? r.y() + r.height() + out - h : r.y() - out, w, h), colour);
                };
                corner(longer, thick);
                corner(thick, longer);
            }
    };
    corners(k, BattleColours::Edge);
    corners(0, You(rosa));
}
}
