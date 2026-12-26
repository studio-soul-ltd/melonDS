/*
    Duotone: people's shadows on a room's floor (GPU3D_OpenGL_People.h).
*/
#include "GPU3D_OpenGL_People.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "PeopleShadows.h"

namespace melonDS
{

extern const char* kRenderFSCommon;     // (GPU3D_OpenGL_Sun.cpp says what and why)

namespace
{
// How many times a person is laid down. (Text for the shader: this many.)
#define DUO_PEOPLE_TIMES "24"
constexpr int Times = 24;
// How soft the shadow's edge is at the feet, and how much softer a unit further up (units each way).
constexpr float SoftFeet = 0.7f, Softer = 0.13f;
// ... and how much of its darkness is left this far up (units: a head's height, of what it is at the feet).
constexpr float HeadHigh = 28, AtHead = 0.72f;

const char* kPeopleVS = R"(#version 140

in vec2 vPosition;
in vec3 vShadow;            // how soft, how dark, the floor's height
in ivec2 vTexcoord;
in ivec2 vTexture;

uniform vec3 duo_map;       // its corner and side

smooth out vec4 fColor;
smooth out vec2 fTexcoord;
flat out ivec3 fPolygonAttr;
flat out ivec4 fTexRect;

void main()
{
    // evenly over a disc, as a sunflower's seeds
    float n = float(gl_InstanceID), turn = n * 2.39996;
    vec2 beside = vec2(cos(turn), sin(turn)) * sqrt((n + 0.5) / )" DUO_PEOPLE_TIMES R"(.0);
    float dark = vShadow.y / )" DUO_PEOPLE_TIMES R"(.0;
    fColor = vec4(dark, dark * vShadow.z, 0.0, 0.0);
    fTexcoord = vec2(vTexcoord) / 16.0;
    fPolygonAttr = ivec3(0, vTexture);
    fTexRect = ivec4(0);
    gl_Position = vec4((vPosition + beside * vShadow.x - duo_map.xy) / duo_map.z * 2.0 - 1.0, 0.0, 1.0);
}
)";

const char* kPeopleFS = R"(
void main()
{
    bool textured = ((fPolygonAttr.y >> 26) & 7) != 0;
    if (textured && TextureLookup_Nearest(fTexcoord).a < 0.5) discard;
    oColor = fColor;
    oAttr = vec4(0.0);
}
)";
}

GLPeopleShadows::~GLPeopleShadows()
{
    if (Program) glDeleteProgram(Program);
    glDeleteTextures(1, &Map);
    glDeleteFramebuffers(1, &Framebuffer);
    glDeleteBuffers(1, &Buffer);
    glDeleteVertexArrays(1, &Array);
}

bool GLPeopleShadows::Ready()
{
    if (!Tried)
    {
        Tried = true;
        Build();
    }
    return Why.empty();
}

void GLPeopleShadows::Build()
{
    GLuint id = 0;
    if (!OpenGL::CompileVertexFragmentProgram(id, kPeopleVS, std::string("#version 140") + kRenderFSCommon + kPeopleFS, "PeopleShadows",
            {{"vPosition", 0}, {"vShadow", 1}, {"vTexcoord", 2}, {"vTexture", 3}}, {{"oColor", 0}, {"oAttr", 1}}))
    {
        Why = "people's shadows don't compile (melonDS's log has the compiler's message)";
        return;
    }
    Program = id;
    glUseProgram(id);
    glUniform1i(glGetUniformLocation(id, "TexMem"), 0);
    glUniform1i(glGetUniformLocation(id, "TexPalMem"), 1);
    MapAt = glGetUniformLocation(id, "duo_map");

    glGenTextures(1, &Map);
    glBindTexture(GL_TEXTURE_2D, Map);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, MapSize, MapSize, 0, GL_RG, GL_HALF_FLOAT, nullptr);

    glGenFramebuffers(1, &Framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, Framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Map, 0);
    const GLenum to = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &to);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        Why = "this graphics card can't draw people's shadows (framebuffer status " + std::to_string(status) + ")";
        return;
    }

    glGenBuffers(1, &Buffer);
    glGenVertexArrays(1, &Array);
    glBindVertexArray(Array);
    glBindBuffer(GL_ARRAY_BUFFER, Buffer);
    for (GLuint i = 0; i < 4; i++) glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Corner), (void*)offsetof(Corner, X));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Corner), (void*)offsetof(Corner, Soft));
    glVertexAttribIPointer(2, 2, GL_SHORT, sizeof(Corner), (void*)offsetof(Corner, S));
    glVertexAttribIPointer(3, 2, GL_INT, sizeof(Corner), (void*)offsetof(Corner, TexParam));
}

void GLPeopleShadows::Draw(const std::vector<SunCasters::Person>& people, const WorldLook::RoomShadows& room, const ScenePlaces& view,
                           GLuint textures, GLuint palettes)
{
    // (on the map's own spots, so that a shadow keeps still under a moving camera; the picture shows more of the far side)
    constexpr float Spot = Size / MapSize;
    X = std::floor((view.Target.x - Size * 0.5f) / Spot) * Spot;
    Z = std::floor((view.Target.z - Size * 0.6f) / Spot) * Spot;

    Corners.clear();
    for (const SunCasters::Person& person : people)
    {
        const PersonShadow shadow = ShadowIn(room, person.Feet.x, person.Feet.z);
        const float length = std::sqrt(shadow.East * shadow.East + shadow.South * shadow.South);
        if (shadow.Dark <= 0 || length <= 0) continue;
        const float rightX = shadow.South / length, rightZ = -shadow.East / length;     // (it lies with its head away: turned, never mirrored)
        const auto corner = [&](u32 i) {
            const SunCasters::Person::Corner& c = person.Corners[i];
            return Corner {person.Feet.x + rightX * c.Across + shadow.East * c.Up, person.Feet.z + rightZ * c.Across + shadow.South * c.Up,
                           SoftFeet + Softer * std::max(c.Up, 0.0f), shadow.Dark * (1 + (AtHead - 1) * std::max(c.Up, 0.0f) / HeadHigh), person.Feet.y, c.S, c.T, person.TexParam, person.TexPalette};
        };
        for (u32 second = 1; second + 1 < person.Count; second++)
            for (const u32 i : {0u, second, second + 1}) Corners.push_back(corner(i));
    }

    glBindFramebuffer(GL_FRAMEBUFFER, Framebuffer);
    glViewport(0, 0, MapSize, MapSize);
    glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    if (Corners.empty()) return;

    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE);
    glUseProgram(Program);
    glUniform3f(MapAt, X, Z, Size);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, palettes);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textures);
    glBindVertexArray(Array);
    glBindBuffer(GL_ARRAY_BUFFER, Buffer);
    glBufferData(GL_ARRAY_BUFFER, Corners.size() * sizeof(Corner), Corners.data(), GL_STREAM_DRAW);
    glDrawArraysInstanced(GL_TRIANGLES, 0, GLsizei(Corners.size()), Times);
}

}
