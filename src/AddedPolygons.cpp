/*
    Duotone: polygons of our own in the game's 3D picture (GPL-3.0, same as melonDS). AddedPolygons.h.
*/
#include "AddedPolygons.h"

#include <algorithm>

#include "GPU.h"

namespace melonDS
{

bool AddedPolygons::Room(const GPU& gpu)
{
    const bool pictureBehind = gpu.GPU3D.RenderDispCnt & (1 << 14);   // (it is read from slots 2 and 3)
    return gpu.GPU3D.GetCurrentRenderer().IronDrawsAdded() && !gpu.VRAMMap_Texture[TextureSlot] && !pictureBehind;
}

bool AddedPolygons::Keep(GPU& gpu)
{
    if (Quads.empty() || Room(gpu)) return true;
    TakeOut(gpu.GPU3D);
    return false;
}

AddedPolygons::Games AddedPolygons::GamesOwn(const GPU3D& gpu3d) const
{
    Games games;
    size_t at = 0;
    for (size_t i = 0; i < games.List.size(); i++)
    {
        Polygon* polygon = gpu3d.RenderPolygonRAM[i];
        if (Mine(polygon)) continue;
        if (i < gpu3d.RenderNumPolygons) games.Count++;
        games.List[at++] = polygon;
    }
    return games;
}

void AddedPolygons::TakeOut(GPU3D& gpu3d)
{
    Quads.clear();
    const Games games = GamesOwn(gpu3d);
    gpu3d.RenderPolygonRAM = games.List;
    gpu3d.RenderNumPolygons = games.Count;
}

void AddedPolygons::Insert(GPU3D& gpu3d)
{
    auto& list = gpu3d.RenderPolygonRAM;
    std::stable_sort(Quads.begin(), Quads.end(), [](const AddedQuad& a, const AddedQuad& b) { return a.Before < b.Before; });

    struct Made { Polygon* Poly; u32 Before; };
    std::vector<Made> made;
    for (const AddedQuad& quad : Quads)
    {
        if (made.size() >= MaxQuads || gpu3d.RenderNumPolygons + made.size() >= list.size()) break;
        Polygon& polygon = Polygons[made.size()];
        if (gpu3d.IronBuildPolygon(quad, polygon, Vertices[made.size()])) made.push_back({&polygon, quad.Before});
    }

    // from the end, so that each of the game's moves once
    u32 from = gpu3d.RenderNumPolygons, to = from + u32(made.size());
    gpu3d.RenderNumPolygons = to;
    while (!made.empty())
    {
        if (from > made.back().Before) list[--to] = list[--from];
        else
        {
            list[--to] = made.back().Poly;
            made.pop_back();
        }
    }
}

}
