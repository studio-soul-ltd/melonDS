#include "UiKeyCursor.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

using namespace melonDS;

u32 UiKeyCursor::heard(const AppButtons& b)
{
    using namespace DsButton;
    constexpr u32 Repeats = Up | Down | Left | Right | B;
    constexpr int Wait = 20, Every = 5;                // frames before a held one goes on, and between its steps
    heldFor = b.held & Repeats && !(b.pressed & Repeats) ? heldFor + 1 : 0;
    return b.pressed | (heldFor >= Wait && (heldFor - Wait) % Every == 0 ? b.held & Repeats : 0);
}

int UiKeyCursor::picked(const std::vector<QRect>& keys) const
{
    int best = -1, nearest = std::numeric_limits<int>::max();
    for (int i = 0; i < int(keys.size()); i++)
    {
        // (in its row first, then across: a wide key is as near as its nearest part)
        const QRect& k = keys[i];
        const int across = std::max({0, k.left() - at.x(), at.x() - k.right()}), far = std::abs(k.center().y() - at.y()) * 16 + across;
        if (far < nearest) { best = i; nearest = far; }
    }
    return best;
}

void UiKeyCursor::move(const std::vector<QRect>& keys, u32 ways)
{
    using namespace DsButton;
    const int now = picked(keys);
    if (!on || now < 0) { on = true; return; }
    const int dx = ways & Left ? -1 : ways & Right ? 1 : 0, dy = ways & Up ? -1 : ways & Down ? 1 : 0;
    // (each row's keys are of one height, so their middles are on one line)
    if (dy)
    {
        std::vector<int> rows;
        for (const QRect& k : keys) rows.push_back(k.center().y());
        std::sort(rows.begin(), rows.end());
        rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
        const int row = int(std::find(rows.begin(), rows.end(), keys[now].center().y()) - rows.begin()), n = int(rows.size());
        at.setY(rows[(row + dy + n) % n]);
    }
    if (dx)
    {
        std::vector<QRect> row;
        for (const QRect& k : keys) if (k.center().y() == keys[now].center().y()) row.push_back(k);
        std::sort(row.begin(), row.end(), [](const QRect& a, const QRect& b) { return a.x() < b.x(); });
        const int place = int(std::find(row.begin(), row.end(), keys[now]) - row.begin()), n = int(row.size());
        at = row[(place + dx + n) % n].center();
    }
}
