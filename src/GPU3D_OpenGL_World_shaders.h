/*
    Duotone: the world pass's own GLSL (GPU3D_OpenGL_World.h): what the frontend's hooks are given,
    and the stages round them. Written for GLSL 1.40; OpenGL ES 3.0 through ToGLES.
*/
#pragma once

#include "GPU3D_OpenGL_Fog.h"      // kFogGLSL
#include "GPU3D_OpenGL_Sun.h"      // DUO_SUN_HEIGHTS

namespace melonDS
{

const char* kWorldVS = R"(#version 140

in vec2 vPosition;
smooth out vec2 fUv;

void main()
{
    fUv = vPosition * 0.5 + 0.5;
    gl_Position = vec4(vPosition, 0.0, 1.0);
}
)";

// Before the frontend's part. World units are the game's: 16 a tile, x east, y up, z south.
const char* kWorldPrelude = R"(#version 140
#define DUO_STAGE_WORLD 1
#define DUO_HOST_MELONDS 1
#define DUO_SURFACE_STANDING 15     // DuoPixel.surface: a person, a Pokemon (SurfaceKinds::Standing)
#define DUO_ROOM_CELLS 2            // GLSunMap::RoomCells

smooth in vec2 fUv;
out vec4 oColor;

uniform sampler2D DuoSceneTex;      // the picture, B G R
uniform sampler2D DuoDepthTex;
uniform sampler2D DuoAttrTex;       // r polygon ID / 63, g its surface's kind / 255, b its fog bit
uniform sampler2D DuoGlowTex0;
uniform sampler2D DuoGlowTex1;
uniform sampler2D DuoGlowTex2;
uniform sampler2DShadow DuoSunTex;  // GPU3D_OpenGL_Sun.h

uniform vec4 duo_values[24];        // the look's numbers (the frontend names them)
uniform vec4 duo_lights[48];        // the place's lights, six each (the frontend's part knows them)
uniform int duo_light_count;
uniform int duo_room_sheet_count;   // the sheets with people's shadows in those lights (0: there are none)
uniform vec3 duo_room_sheets[4];    // each one's north-west corner and side
uniform vec2 duo_room_falls[4];     // ... and as duo_sun_fall
uniform vec2 duo_resolution;        // the picture's pixels (this stage's)
uniform float duo_aspect;           // the picture's shape as the player sees it: width / height
uniform int duo_wbuffer;
uniform vec4 duo_unproject;         // the projection's x scale, y scale, z scale (m10), z shift (m14)
uniform vec2 duo_pan;               // its shifts a unit of depth (m8, m9: the X menu's pan, portrait)
uniform float duo_depth_scale;      // clip w a unit of distance
uniform mat3 duo_camera;            // the camera's right, up and backward (columns)
uniform vec3 duo_camera_pos;        // world units
uniform vec3 duo_camera_target;     // the point it looks at: about the player's feet
uniform float duo_sun;              // how far the sun's shadows are up, 0..1 (0: there is no map)
uniform vec3 duo_sun_sheet;         // the shadow map's north-west corner and side
uniform vec2 duo_sun_fall;          // where a shadow falls: east and south, a unit of height
)" kFogGLSL R"(
struct DuoPixel
{
    vec2 uv;            // 0..1, (0, 0) the picture's top left
    ivec2 at;           // the pixel
    vec3 color;         // what the DS drew
    vec3 world;         // its place
    float distance;     // from the camera, along its view
    bool sky;           // nothing drawn there (the clear colour): `world` is far away
    int polygon;        // the polygon's ID
    int surface;        // what it is made of: DUO_SURFACE_..., 0 nothing known (a see-through one's over what is under it)
    float fog;          // how much of its colour is the DS's fog already, 0..1
};

vec3 duo_scene_at(vec2 uv) { return texture(DuoSceneTex, uv).bgr; }
float duo_depth_at(vec2 uv) { return texture(DuoDepthTex, uv).r; }
int duo_surface_at(vec2 uv) { return int(texture(DuoAttrTex, uv).g * 255.0 + 0.5); }

// the distance along the view of a depth buffer value
float duo_distance_of(float depth)
{
    if (duo_wbuffer != 0) return depth * 4096.0 / duo_depth_scale;
    // (the DS's Z: ((z / w) * 0x4000 + 0x3FFF) * 0x200 of 24 bits)
    float ndc = (depth * 32768.0 - 16383.0) / 16384.0;
    // clip z = -d * zscale + zshift, clip w = d * wscale
    return duo_unproject.w / (ndc * duo_depth_scale + duo_unproject.z);
}

vec3 duo_world_at(vec2 uv, float depth)
{
    float d = duo_distance_of(depth);
    float w = d * duo_depth_scale;
    vec2 ndc = uv * 2.0 - 1.0;
    ndc.y = -ndc.y;
    // clip x = x * xscale - d * pan.x
    vec3 view = vec3((ndc * w + d * duo_pan) / duo_unproject.xy, -d);
    return duo_camera_pos + duo_camera * view;
}

// a place in the world on the picture: uv, and the distance (behind the camera: <= 0)
vec3 duo_project(vec3 world)
{
    vec3 view = (world - duo_camera_pos) * duo_camera;   // (the transpose: the camera's axes are square)
    float d = -view.z;
    vec2 ndc = (view.xy * duo_unproject.xy - d * duo_pan) / (max(d, 0.001) * duo_depth_scale);
    return vec3(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5, d);
}

// Which way a pixel's surface faces, from the depths beside it: of the two neighbours across (and
// down) the one on the same surface.
vec3 duo_normal_at(vec2 uv, float depth)
{
    vec2 across = vec2(1.0 / duo_resolution.x, 0.0), down = vec2(0.0, 1.0 / duo_resolution.y);
    float e = duo_depth_at(uv + across), w = duo_depth_at(uv - across);
    float s = duo_depth_at(uv + down), n = duo_depth_at(uv - down);
    vec3 here = duo_world_at(uv, depth);
    vec3 x = abs(e - depth) < abs(w - depth) ? duo_world_at(uv + across, e) - here : here - duo_world_at(uv - across, w);
    vec3 y = abs(s - depth) < abs(n - depth) ? duo_world_at(uv + down, s) - here : here - duo_world_at(uv - down, n);
    return normalize(cross(y, x));
}

// How much of a room's light on a sheet of the shadow map gets past the people to a place, 0..1. As
// duo_sunlit, on the sheet's own part of the map; all of it on a sheet that isn't there.
float duo_room_sunlit(int sheet, vec3 world, float soft, float above)
{
    if (sheet < 0 || sheet >= duo_room_sheet_count) return 1.0;
    const float CELLS = float(DUO_ROOM_CELLS);
    vec3 where = duo_room_sheets[sheet];
    vec2 at = (world.xz + world.y * duo_room_falls[sheet] - where.xy) / where.z;
    vec2 cell = vec2(float(sheet % DUO_ROOM_CELLS), float(sheet / DUO_ROOM_CELLS));
    vec2 edge = vec2(1.5 / float(textureSize(DuoSunTex, 0).x));
    float height = 0.5 - (world.y + above) / (2.0 * )" DUO_SUN_HEIGHTS R"(), reach = soft * 16.0 / where.z, lit = 0.0;
    for (int i = 0; i < 9; i++)
    {
        vec2 tap = (at + (vec2(float(i % 3), float(i / 3)) - 1.0) * reach + cell) / CELLS;
        lit += texture(DuoSunTex, vec3(clamp(tap, cell / CELLS + edge, (cell + 1.0) / CELLS - edge), height));
    }
    return lit / 9.0;
}

// How much of the sunlight reaches a place, 0..1, looked up over a square `soft` tiles to each side
// (a shadow's edge is twice that wide). `above`: what is less than this many units over the
// place doesn't shade it (its own surface doesn't).
float duo_sunlit(vec3 world, float soft, float above)
{
    vec2 at = (world.xz + world.y * duo_sun_fall - duo_sun_sheet.xy) / duo_sun_sheet.z;
    if (any(lessThan(at, vec2(0.0))) || any(greaterThan(at, vec2(1.0)))) return 1.0;
    float height = 0.5 - (world.y + above) / (2.0 * )" DUO_SUN_HEIGHTS R"(), reach = soft * 16.0 / duo_sun_sheet.z, lit = 0.0;
    for (int i = 0; i < 25; i++)
        lit += texture(DuoSunTex, vec3(at + (vec2(float(i % 5), float(i / 5)) - 2.0) / 2.0 * reach, height));
    return lit / 25.0;
}

// the glow round a pixel: `sizes` weighs the narrow, middle and wide blur
vec3 duo_glow_at(vec2 uv, vec3 sizes)
{
    return texture(DuoGlowTex0, uv).rgb * sizes.x + texture(DuoGlowTex1, uv).rgb * sizes.y
         + texture(DuoGlowTex2, uv).rgb * sizes.z;
}

)";

// After it: the picture. The compositor cuts colours to the DS's 6 bits a channel, which turns a
// soft gradient into bands: what the hook changed is spread over a 4 x 4 pattern of pixels
// instead. A pixel the hook leaves alone comes out as it was.
const char* kWorldFS = R"(
#line 1 100
float duo_pattern(ivec2 at)
{
    int x = at.x & 3, y = at.y & 3;
    int v = ((x ^ y) & 1) * 8 + (y & 1) * 4 + (((x ^ y) >> 1) & 1) * 2 + ((y >> 1) & 1);
    return (float(v) + 0.5) / 16.0;
}

void main()
{
    ivec2 at = ivec2(gl_FragCoord.xy);
    vec3 before = texelFetch(DuoSceneTex, at, 0).bgr;
    float depth = texelFetch(DuoDepthTex, at, 0).r;
    vec4 attr = texelFetch(DuoAttrTex, at, 0);
    int polygon = int(attr.r * 63.0 + 0.5);
    if (polygon == 63) discard;     // the speech bubble's tail

    DuoPixel p;
    p.uv = fUv;
    p.at = at;
    p.color = before;
    p.sky = depth > 0.99996;
    p.distance = duo_distance_of(min(depth, 0.9999));
    p.world = duo_world_at(fUv, min(depth, 0.9999));
    p.polygon = polygon;
    p.surface = int(attr.g * 255.0 + 0.5);
    p.fog = (uDispCnt & 0xC0) == 0x80 && attr.b != 0.0 ? CalculateFog(depth).r : 0.0;

    vec3 after = clamp(duo_world(p), 0.0, 1.0);
    vec3 was = floor(before * 63.0);
    vec3 level = floor(was + (after - before) * 63.0 + duo_pattern(at));
    oColor = vec4((clamp(level, 0.0, 63.0) + 0.5).bgr / 63.0, 1.0);
}
)";

const char* kWorldGlowFS = R"(
#line 1 101
void main()
{
    // four samples a DS pixel, so a small lamp keeps its share at any resolution
    vec2 s = 0.25 / duo_resolution;
    vec3 c = duo_glow_source(fUv + vec2(-s.x, -s.y)) + duo_glow_source(fUv + vec2(s.x, -s.y))
           + duo_glow_source(fUv + vec2(-s.x, s.y)) + duo_glow_source(fUv + vec2(s.x, s.y));
    oColor = vec4(c * 0.25, 1.0);
}
)";

// one direction of a 9-wide blur (five samples between pixels)
const char* kWorldBlurFS = R"(#version 140

smooth in vec2 fUv;
out vec4 oColor;
uniform sampler2D DuoSceneTex;
uniform vec2 duo_step;

void main()
{
    vec3 c = texture(DuoSceneTex, fUv).rgb * 0.2270270270;
    c += (texture(DuoSceneTex, fUv + duo_step * 1.3846153846).rgb + texture(DuoSceneTex, fUv - duo_step * 1.3846153846).rgb) * 0.3162162162;
    c += (texture(DuoSceneTex, fUv + duo_step * 3.2307692308).rgb + texture(DuoSceneTex, fUv - duo_step * 3.2307692308).rgb) * 0.0702702703;
    oColor = vec4(c, 1.0);
}
)";

}
