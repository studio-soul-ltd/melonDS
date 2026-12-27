/*
    Duotone: what the sun's shadows are made from (GPL-3.0, same as melonDS): the polygons the game
    sent for a picture of its map (GPU3D::IronSent: whole, those out of view and turned away too, so
    a house beyond the picture's edge still throws its shadow into it), sorted into what stands in
    the light and what is the game's own painted shadow. For GPU3D_OpenGL_Sun.h and the renderer;
    Duotone's docs/WORLD_EFFECTS.md "Sun shadows".

    A painted shadow is known by what it is, never by a place or a texture's address: a see-through
    polygon that lies on something (it faces up, and not at the camera), whose picture is near black
    wherever it is see-through. The game paints houses' and trees' shadows and the disc under people that way.
*/
#pragma once

#include <unordered_map>
#include <vector>

#include "DsPicture.h"
#include "GPU3D.h"
#include "ScenePlaces.h"
#include "SunFloors.h"
#include "SurfaceKinds.h"

namespace melonDS
{

class SunCasters
{
public:
    // A caster's corner, as the shadow map's shader takes it.
    struct Corner
    {
        WorldVec World;
        float Shades;           // it shades what lies below this height: its own, or a card's foot
        s16 S, T;               // the texture's place, 1/16 texels
        u32 TexParam, TexPalette;
    };

    // A new picture: its camera, and nothing known of its textures yet. Not asked again while the DS
    // shows the same picture (every second frame on the map): what is known of it stays.
    void Begin(const TextureMemory& textures, const GPU3D::Scene& scene);

    // What of a polygon of the picture (its clip coordinates) is a shadow the game painted. One picture
    // can hold a tree's roots, solid, and its shadow round them: only what is see-through is shadow.
    enum class Paint { None, Shadow, ShadowAndSolid };
    Paint Painted(u32 attr, u32 texParam, u32 texPalette, const s32* const corners[3]);
    Paint Painted(const Polygon& p);

    // Three corners a triangle of all that stands in the light. A picture that faces the camera (a
    // person, a Pokemon) leans back to do so: it is stood up, on its own feet, or where the player sees
    // them stand when the game draws the ground lower than people walk on it (Castelia's streets).
    // A card (a picture with much of it cut out, hung in the world: a tree is three or four of them, a
    // fence one) has no inside and no thickness: it shades what lies at its foot, never the other
    // cards it makes a tree with.
    // A sheet on the ground (snow, tyre tracks, fallen leaves, foam: flat, a quarter of it or more not
    // solid, close over a floor that lies as it does) casts none: it is part of that floor.
    // A board over a roof (a school's sign on its stays: solid, upright, a sloping roof close under it from
    // end to end, nearer than it is tall) reaches down to that roof: its shadow is one with the building's,
    // not a strip by itself.
    const std::vector<Corner>& Gather(const std::vector<GPU3D::SentPolygon>& sent, SurfaceKinds& kinds);

    // The people and Pokemon alone, stood up likewise, for a room's shadows (GPU3D_OpenGL_People.h).
    struct Person
    {
        WorldVec Feet;                              // on the floor
        struct Corner { float Across, Up; s16 S, T; } Corners[4];   // from there, to the right and up, units
        u32 Count, TexParam, TexPalette;
    };
    const std::vector<Person>& People(const std::vector<GPU3D::SentPolygon>& sent, SurfaceKinds& kinds);

    // Whether a polygon of the picture is the disc the game painted under one of them: their own shadow takes its place.
    // (By the disc People found under their feet, whole or cut by the picture's edge.)
    bool UnderPerson(const Polygon& p, const std::vector<GPU3D::SentPolygon>& sent, SurfaceKinds& kinds);

    // Whether a polygon of the picture is a person or a Pokemon, whole or cut by the picture's edge
    // (IsPersonsPicture).
    bool Stands(const Polygon& p) const;

    const ScenePlaces& Places() const { return View; }

private:
    // A polygon the game sent, with what all the rules ask of it.
    struct Shape
    {
        const GPU3D::SentPolygon* Sent;
        WorldVec At[4], Normal;
        bool Shut;          // no light goes through the polygon (its picture may have holes yet)
        bool FacesUp;       // ... or down: ground, a sheet on it, a roof
        bool FacesCamera;   // a person or a Pokemon does (IsPersonsPicture); so may a side of a turning thing
        bool Holed;         // enough of its picture isn't solid
        bool Card;          // ... but cut out, not see-through

        u32 Count() const { return Sent->NumVertices; }
        WorldVec Middle() const;
        float Lowest() const;
        WorldVec Foot() const;
    };

    Paint Dark(const DsPicture& picture, u32 texPalette, u32 alpha);
    bool Holed(u32 texParam);
    bool Holes(const DsPicture& picture);
    void Load(const DsPicture& picture);
    bool IsPersonsPicture(const WorldVec* at, u32 count) const;
    void FindShapes(const std::vector<GPU3D::SentPolygon>& sent);
    void FindFeet();
    void FindDiscs();
    void FindFloors(SurfaceKinds& kinds);
    bool LiesOnFloor(const Shape& s) const;
    void ReachRoof(Shape& board) const;
    float FootOf(const Shape& card) const;
    const WorldVec* DiscUnder(const Shape& person, WorldVec feet, float off) const;
    float OverGround(const Shape& person, WorldVec feet) const;
    WorldVec StandAt(const Shape& person, WorldVec feet) const;
    void StandUp(Shape& person) const;
    bool Casts(const Shape& s, SurfaceKinds& kinds);

    const TextureMemory* From = nullptr;
    std::vector<u8> Texels;                         // the picture being looked at (Load)
    ScenePlaces View {GPU3D::Scene {}};
    std::unordered_map<u64, Paint> DarkPictures;     // this picture's: a texture's address says nothing in the next
    std::unordered_map<u32, bool> HoledPictures;    // (as DarkPictures)
    std::unordered_map<u64, float> Feet;            // by tile: the lower edge of the upright cards in it
    std::vector<WorldVec> Discs;                    // the middles of the shadows painted under people
    std::vector<Shape> Shapes;                      // this picture's polygons
    SunFloors Floors;
    std::vector<Corner> Corners;
    std::vector<Person> Persons;
    std::vector<WorldVec> PersonDiscs;              // of Discs, those under Persons
    bool Gathered = false, Peopled = false;         // ... are this picture's
};

}
