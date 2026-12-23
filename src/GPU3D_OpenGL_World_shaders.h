/*
    Duotone: the world pass's own GLSL (GPU3D_OpenGL_World.h): what the frontend's hooks are given,
    and the stages round them. Written for GLSL 1.40; OpenGL ES 3.0 through ToGLES.
*/
#pragma once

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

smooth in vec2 fUv;
out vec4 oColor;

uniform sampler2D DuoSceneTex;      // the picture, B G R
uniform sampler2D DuoDepthTex;
uniform sampler2D DuoAttrTex;       // r polygon ID / 63, b the polygon's fog bit

uniform vec4 duo_values[24];        // the look's numbers (the frontend names them)
uniform float duo_time;             // emulated seconds
uniform vec2 duo_resolution;        // the picture's pixels (this stage's)
uniform float duo_aspect;           // the picture's shape as the player sees it: width / height
uniform int duo_wbuffer;
uniform vec4 duo_unproject;         // the projection's x scale, y scale, z scale (m10), z shift (m14)
uniform vec2 duo_pan;               // its shifts a unit of depth (m8, m9: the X menu's pan, portrait)
uniform float duo_depth_scale;      // clip w a unit of distance
uniform mat3 duo_camera;            // the camera's right, up and backward (columns)
uniform vec3 duo_camera_pos;        // world units
uniform vec3 duo_camera_target;     // the point it looks at: about the player's feet

struct DuoPixel
{
    vec2 uv;            // 0..1, (0, 0) the picture's top left
    ivec2 at;           // the pixel
    vec3 color;         // what the DS drew
    vec3 world;         // its place
    float distance;     // from the camera, along its view
    bool sky;           // nothing drawn there (the clear colour): `world` is far away
    int polygon;        // the polygon's ID
};

vec3 duo_scene_at(vec2 uv) { return texture(DuoSceneTex, uv).bgr; }
float duo_depth_at(vec2 uv) { return texture(DuoDepthTex, uv).r; }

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
    int polygon = int(texelFetch(DuoAttrTex, at, 0).r * 63.0 + 0.5);
    if (polygon == 63) discard;     // the speech bubble's tail

    DuoPixel p;
    p.uv = fUv;
    p.at = at;
    p.color = before;
    p.sky = depth > 0.99996;
    p.distance = duo_distance_of(min(depth, 0.9999));
    p.world = duo_world_at(fUv, min(depth, 0.9999));
    p.polygon = polygon;

    vec3 after = clamp(duo_world(p), 0.0, 1.0);
    vec3 was = floor(before * 63.0);
    vec3 level = floor(was + (after - before) * 63.0 + duo_pattern(at));
    oColor = vec4((clamp(level, 0.0, 63.0) + 0.5).bgr / 63.0, 1.0);
}
)";

}
