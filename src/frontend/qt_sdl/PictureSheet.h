/*
    Duotone: where each of a frame's pictures stands on one texture (GPL-3.0, same as melonDS): in rows, the
    highest pictures first, each in the first row with room for it. So the fewest pixels are wasted, and if
    it is ever full a small one is left out.
*/
#ifndef PICTURESHEET_H
#define PICTURESHEET_H

#include <algorithm>
#include <vector>

struct PictureSheet
{
    static constexpr int Wide = 512, High = 256;
    struct Picture { int w = 0, h = 0, x = 0, y = 0; bool placed = false; };

    // Sets where each stands (`placed` false: no room).
    static void Place(std::vector<Picture>& pictures)
    {
        std::vector<Picture*> order;
        for (Picture& p : pictures) order.push_back(&p);
        std::stable_sort(order.begin(), order.end(), [](const Picture* a, const Picture* b) { return a->h > b->h; });
        struct Row { int y, high, used; };
        std::vector<Row> rows;
        int high = 0;
        for (Picture* p : order)
        {
            auto row = std::find_if(rows.begin(), rows.end(), [p](const Row& r) { return r.used + p->w <= Wide; });
            if (row == rows.end())
            {
                if (p->w > Wide || high + p->h > High) continue;
                row = rows.insert(rows.end(), {high, p->h, 0});
                high += p->h;
            }
            p->x = row->used;
            p->y = row->y;
            p->placed = true;
            row->used += p->w;
        }
    }
};

#endif
