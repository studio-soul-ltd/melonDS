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

// Before the frontend's part (GLWorldPass's WorldPrelude adds the lists' lengths, DUO_VALUES ...). World units are the game's: 16 a tile, x east, y up, z south.
const char* kWorldPrelude = R"(#version 140
#define DUO_STAGE_WORLD 1
#define DUO_HOST_MELONDS 1
#define DUO_SURFACE_STANDING 15     // DuoPixel.surface: a person, a Pokemon (SurfaceKinds::Standing)

smooth in vec2 fUv;
out vec4 oColor;

uniform sampler2D DuoSceneTex;      // the picture, B G R
uniform sampler2D DuoDepthTex;
uniform sampler2D DuoAttrTex;       // r polygon ID / 63, g its surface's kind / 255, b its fog bit
uniform sampler2D DuoGlowTex0;
uniform sampler2D DuoGlowTex1;
uniform sampler2D DuoGlowTex2;
uniform sampler2DShadow DuoSunTex;  // GPU3D_OpenGL_Sun.h
uniform sampler2D DuoPeopleTex;     // GPU3D_OpenGL_People.h
uniform sampler2D DuoViewsTex;      // the places behind a room's ways out (WorldLook::View), side by side
uniform sampler2D DuoFarTex;        // what duo_far gave, times its cover (duo_far_at: blurred)
uniform sampler2D DuoAirTex;        // what duo_air gave

uniform vec4 duo_values[DUO_VALUES];        // the look's numbers (the frontend names them)
uniform vec4 duo_lights[DUO_LIGHTS];        // the place's lights, six each (the frontend's part knows them)
uniform int duo_light_count;
uniform vec4 duo_lamps[DUO_LAMPS];         // ... and its lamps and screens, four each
uniform int duo_lamp_count;
uniform vec3 duo_people_map;        // the map of people's shadows: its north-west corner and side (0: there is none)
uniform vec4 duo_views[DUO_VIEWS * 4];          // ... each one's camera: the eye, scale x; right, scale y; up, near; back, far
// small things in the air, two each, and the wind's lines, four each (GLWorldPass::UsePieces)
layout(std140) uniform uPieces { vec4 duo_pieces[DUO_PIECES]; vec4 duo_lines[DUO_LINES]; };
uniform int duo_piece_count;
uniform int duo_line_count;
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
uniform float duo_place_kept;       // how much of a painted place the game's fades leave, 0..1 (PlaceFade)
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

// How much of a person's shadow lies on a place of a room, 0..1, a little more at their feet: on the floor they stand on, no more than
// a few units over or under it.
float duo_people_shadow(vec3 world)
{
    if (duo_people_map.z <= 0.0) return 0.0;
    vec2 at = (world.xz - duo_people_map.xy) / duo_people_map.z;
    if (any(lessThan(at, vec2(0.002))) || any(greaterThan(at, vec2(0.998)))) return 0.0;
    float most = 0.0;       // (where the shadows of two sides meet, the darker: no blot at the feet)
    for (int side = 0; side < 2; side++)
    {
        // how much of one lies there; times that, how dark it is and the floor's height
        vec3 shadow = texture(DuoPeopleTex, vec2((at.x + float(side)) * 0.5, at.y)).rgb;
        if (shadow.r < 0.002) continue;
        most = max(most, min(shadow.r, 1.0) * shadow.g / shadow.r * (1.0 - smoothstep(2.0, 6.0, abs(world.y - shadow.b / shadow.r))));
    }
    return most;
}

// What the line of sight along `way` (one long) from `from` meets in a view of the place outside: its colour, and how far
// from there it is, world units (< 0: nothing); `lamps`: how much of a lamp is seen there, how much light they throw
// there. The picture was drawn from one spot and is looked at from another, so the line is followed until it goes behind
// what the picture shows there.
vec4 duo_view_outside(int view, vec3 from, vec3 way, out vec2 lamps)
{
    lamps = vec2(0.0);
    vec4 eye = duo_views[view * 4], right = duo_views[view * 4 + 1], up = duo_views[view * 4 + 2], back = duo_views[view * 4 + 3];
    vec2 parts = vec2(1.0 / float(DUO_VIEWS), 0.5), pixels = vec2(textureSize(DuoViewsTex, 0)) * parts, at = vec2(0.0);
    float near = 0.0, far = -1.0, step_on = 3.0, along = 0.0;
    for (int i = 0; i < 80; i++)
    {
        vec3 to = from + way * along - eye.xyz;
        float ahead = -dot(to, back.xyz);
        at = vec2(dot(to, right.xyz) * eye.w, dot(to, up.xyz) * right.w) / max(ahead, 1.0) * vec2(0.5, -0.5) + 0.5;
        bool in_it = all(greaterThan(at, vec2(0.0))) && all(lessThan(at, vec2(1.0)));
        vec3 there = in_it ? texelFetch(DuoViewsTex, ivec2(at * pixels) + ivec2(view * int(pixels.x), int(pixels.y)), 0).rgb : vec3(1.0);
        bool behind = there.b < 0.5 && ahead >= mix(up.w, back.w, (there.r * 256.0 + there.g) * 255.0 / 65535.0);
        if (behind) far = along;
        else near = along;
        if (far < 0.0) { along += step_on; if (along > 220.0) return vec4(0.0, 0.0, 0.0, -1.0); }
        else if (far - near < 0.1 || far == 0.0) break;
        else along = (near + far) * 0.5;
    }
    if (far < 0.0) return vec4(0.0, 0.0, 0.0, -1.0);
    // (always from the near side of where it went in: what the picture couldn't see behind a tree is the tree's)
    vec3 met = from + way * far - eye.xyz;
    at = vec2(dot(met, right.xyz) * eye.w, dot(met, up.xyz) * right.w) / max(-dot(met, back.xyz), 1.0) * vec2(0.5, -0.5) + 0.5;
    vec2 edge = 0.5 / pixels;       // (not a colour of the other view)
    at = clamp(at, edge, 1.0 - edge);
    vec4 seen = texture(DuoViewsTex, (at + vec2(float(view), 0.0)) * parts);
    lamps = vec2(seen.a, texture(DuoViewsTex, (at + vec2(float(view), 1.0)) * parts).a);
    return vec4(seen.rgb, far);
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

// the far things out of the lens's focus: their colour, and how much of one there is
vec4 duo_far_at(vec2 uv)
{
    vec4 c = texture(DuoFarTex, uv);
    return vec4(c.rgb / max(c.a, 0.004), c.a);
}
vec4 duo_air_at(vec2 uv) { return texture(DuoAirTex, uv); }

)";

// What a stage's `main` hands to the frontend's part.
#define DUO_PIXEL_GLSL R"(
DuoPixel duo_pixel(ivec2 at, vec2 uv)
{
    float depth = texelFetch(DuoDepthTex, at, 0).r;
    vec4 attr = texelFetch(DuoAttrTex, at, 0);
    DuoPixel p;
    p.uv = uv;
    p.at = at;
    p.color = texelFetch(DuoSceneTex, at, 0).bgr;
    p.sky = depth > 0.99996;
    p.distance = duo_distance_of(min(depth, 0.9999));
    p.world = duo_world_at(uv, min(depth, 0.9999));
    p.polygon = int(attr.r * 63.0 + 0.5);
    p.surface = int(attr.g * 255.0 + 0.5);
    p.fog = (uDispCnt & 0xC0) == 0x80 && attr.b != 0.0 ? CalculateFog(depth).r : 0.0;
    return p;
}
)"

// After it: the picture. The compositor cuts colours to the DS's 6 bits a channel, which turns a
// soft gradient into bands: what the hook changed is spread over a 4 x 4 pattern of pixels
// instead. A pixel the hook leaves alone comes out as it was.
const char* kWorldFS = R"(
#line 1 100
)" DUO_PIXEL_GLSL R"(
float duo_pattern(ivec2 at)
{
    int x = at.x & 3, y = at.y & 3;
    int v = ((x ^ y) & 1) * 8 + (y & 1) * 4 + (((x ^ y) >> 1) & 1) * 2 + ((y >> 1) & 1);
    return (float(v) + 0.5) / 16.0;
}

void main()
{
    ivec2 at = ivec2(gl_FragCoord.xy);
    DuoPixel p = duo_pixel(at, fUv);
    if (p.polygon == 63) discard;     // the speech bubble's tail

    vec3 before = p.color;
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

// A place of the frontend's own (WorldLook::Painter), where nothing opaque stands before it. On who fights there, the
// light their edges catch: added to what is there (alpha 0), where the place covers it (alpha 1).
const char* kWorldPasteFS = R"(#version 140
uniform sampler2D DuoSceneTex;      // the place, the usual way up (the picture's first row is its top)
uniform sampler2D DuoAttrTex;
uniform vec2 duo_texels[8];         // each fighter's: a texel towards the sun, one up (BattleFighters)
uniform vec3 duo_rim;
uniform vec4 duo_fade;              // the game's fade of its surroundings (PlaceFade): what is added; how much is kept

const float EDGE = 0.52;

smooth in vec2 fUv;
out vec4 oColor;

// What stands at a pixel: 0 the place, 1..8 a fighter, 15 something else.
int surface_at(ivec2 at)
{
    return int(texelFetch(DuoAttrTex, clamp(at, ivec2(0), textureSize(DuoAttrTex, 0) - 1), 0).g * 255.0 + 0.5);
}

void main()
{
    ivec2 at = ivec2(gl_FragCoord.xy);
    int surface = surface_at(at);
    if (surface == 15) discard;     // (SurfaceKinds::Standing)
    if (surface > 0)
    {
        vec2 texel = duo_texels[surface - 1];
        float edge = surface_at(at + ivec2(round(texel.x), 0)) != surface ? 1.0
                   : surface_at(at + ivec2(0, round(texel.y))) != surface ? 0.75 : 0.0;
        if (edge == 0.0) discard;
        oColor = vec4(duo_rim.bgr * (edge * EDGE * duo_fade.a), 0.0);
        return;
    }
    vec3 place = texture(DuoSceneTex, vec2(fUv.x, 1.0 - fUv.y)).rgb;
    oColor = vec4((place * duo_fade.a + duo_fade.rgb).bgr, 1.0);
}
)";

// The place, before anything see-through is drawn on it.
const char* kWorldPlaceFS = R"(
#line 1 102
)" DUO_PIXEL_GLSL R"(
void main()
{
    ivec2 at = ivec2(gl_FragCoord.xy);
    if (!duo_is_place(texelFetch(DuoDepthTex, at, 0).r)) discard;
    oColor = vec4(clamp(duo_place(duo_pixel(at, fUv)), 0.0, 1.0).bgr, 1.0);
}
)";

// What of it is far, for the lens.
const char* kWorldFarFS = R"(
#line 1 103
)" DUO_PIXEL_GLSL R"(
void main()
{
    ivec2 at = ivec2(fUv * vec2(textureSize(DuoSceneTex, 0)));
    vec4 c = duo_is_place(texelFetch(DuoDepthTex, at, 0).r) ? duo_far(duo_pixel(at, fUv)) : vec4(0.0);
    oColor = vec4(clamp(c.rgb, 0.0, 1.0) * c.a, c.a);
}
)";

// ... through a wide opening: a disc, in which bright points weigh more. What isn't far has no cover, and so no share in it.
const char* kWorldLensFS = R"(
#line 1 104
void main()
{
    const int TAPS = 22;
    const mat2 ROUND = mat2(-0.73737, 0.67549, -0.67549, -0.73737);     // the golden angle
    vec2 reach = duo_lens(fUv) * vec2(1.0 / duo_aspect, 1.0), way = vec2(1.0, 0.0);
    vec4 sum = vec4(0.0);
    for (int i = 0; i < TAPS; i++)
    {
        vec4 c = texture(DuoFarTex, fUv + way * sqrt((float(i) + 0.5) / float(TAPS)) * reach);
        sum += c * (1.0 + 5.0 * dot(c.rgb, vec3(0.2126, 0.7152, 0.0722)) / max(c.a, 0.004));
        way = ROUND * way;
    }
    float cover = min(sum.a, 1.0);
    oColor = vec4(sum.rgb / max(sum.a, 0.004) * cover, cover);
}
)";

const char* kWorldAirFS = R"(
#line 1 105
void main() { oColor = vec4(0.0, 0.0, 0.0, clamp(duo_air(fUv), 0.0, 1.0)); }
)";

// The specks: each piece a square of its own, added to the air. As wide as it is out of focus, and as much thinner.
const char* kWorldSpecksVS = R"(#version 140

in vec2 vPosition;
smooth out vec2 fUv;
smooth out vec2 fOn;
flat out vec2 fSpeck;

layout(std140) uniform uPieces { vec4 duo_pieces[DUO_PIECES]; vec4 duo_lines[DUO_LINES]; };
uniform int duo_piece_count;
uniform float duo_aspect;
uniform vec2 duo_speck_focus;

void main()
{
    vec4 at = duo_pieces[gl_InstanceID * 2], how = duo_pieces[gl_InstanceID * 2 + 1];
    float wide = 1.0 + duo_speck_focus.y * abs(at.z - duo_speck_focus.x);
    fUv = at.xy + vPosition * how.w * at.w * wide * vec2(1.0 / duo_aspect, 1.0);
    fOn = vPosition;
    fSpeck = vec2(at.z, how.y / (wide * wide));
    // (those behind the camera aren't in the list: nothing for them)
    gl_Position = gl_InstanceID < duo_piece_count ? vec4(fUv * 2.0 - 1.0, 0.0, 1.0) : vec4(2.0, 2.0, 0.0, 1.0);
}
)";
const char* kWorldSpecksFS = R"(
#line 1 106
smooth in vec2 fOn;
flat in vec2 fSpeck;    // its distance, how much of it there is

void main() { oColor = vec4(duo_speck(fUv, fSpeck.x) * (1.0 - smoothstep(0.35, 1.0, length(fOn))) * fSpeck.y, 0.0); }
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
