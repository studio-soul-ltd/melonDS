/*
    Duotone: people's shadows on a room's floor (GPU3D_OpenGL_People.h).
*/
#include "GPU3D_OpenGL_People.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

#include "PeopleShadows.h"

namespace melonDS
{

extern const char* kRenderFSCommon;     // (GPU3D_OpenGL_Sun.cpp says what and why)

namespace
{
// How many times a person is laid down. (Text for the shader: this many.)
#define DUO_PEOPLE_TIMES "24"
constexpr int Times = 24;
// How soft the shadow's end is at the feet, and how much softer a unit further up (units each way). Its sides
// are as soft (WIDE) all the way.
constexpr float SoftFeet = 1.2f, Softer = 0.11f;
#define DUO_PEOPLE_WIDE "4.0"
// Near the feet it is filled up: so many times over (FILL) there, less and less up to here (FILLED, units).
#define DUO_PEOPLE_FILL "3.0"
#define DUO_PEOPLE_FILLED "13.0"
// ... and darker: so much more (TOUCH) there, up to here (TOUCHES).
#define DUO_PEOPLE_TOUCH "0.4"
#define DUO_PEOPLE_TOUCHES "9.0"
// ... and how much of its darkness is left this far up (units: a head's height, of what it is at the feet).
constexpr float HeadHigh = 28, AtHead = 0.72f;

const char* kPeopleVS = R"(#version 140

in vec2 vPosition;
in vec3 vSpread;            // the person's right, and how soft along the shadow
in vec3 vShadow;            // how far up the person, how dark, the floor's height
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
    vec2 right = vSpread.xy, back = vec2(-right.y, right.x);
    fColor = vec4(vShadow, 1.0);
    fTexcoord = vec2(vTexcoord) / 16.0;
    fPolygonAttr = ivec3(0, vTexture);
    fTexRect = ivec4(0);
    gl_Position = vec4((vPosition + right * beside.x * )" DUO_PEOPLE_WIDE R"( + back * beside.y * vSpread.z - duo_map.xy) / duo_map.z * 2.0 - 1.0, 0.0, 1.0);
}
)";

const char* kPeopleFS = R"(
void main()
{
    bool textured = ((fPolygonAttr.y >> 26) & 7) != 0;
    if (textured && TextureLookup_Nearest(fTexcoord).a < 0.5) discard;
    vec2 near = clamp(1.0 - fColor.xx / vec2()" DUO_PEOPLE_FILLED ", " DUO_PEOPLE_TOUCHES R"(), 0.0, 1.0);
    float much = (1.0 + )" DUO_PEOPLE_FILL R"( * near.x) / )" DUO_PEOPLE_TIMES R"(.0;
    oColor = much * vec4(1.0, fColor.y * (1.0 + )" DUO_PEOPLE_TOUCH R"( * near.y), fColor.z, 0.0);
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
        const OpenGL::KeepBindings kept;
        Build();
    }
    return Why.empty();
}

void GLPeopleShadows::Build()
{
    GLuint id = 0;
    if (!OpenGL::CompileVertexFragmentProgram(id, kPeopleVS, std::string("#version 140") + kRenderFSCommon + kPeopleFS, "PeopleShadows",
            {{"vPosition", 0}, {"vSpread", 1}, {"vShadow", 2}, {"vTexcoord", 3}, {"vTexture", 4}}, {{"oColor", 0}, {"oAttr", 1}}))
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
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, MapSize * 2, MapSize, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);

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
    for (GLuint i = 0; i < 5; i++) glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Corner), (void*)offsetof(Corner, X));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Corner), (void*)offsetof(Corner, RightX));
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Corner), (void*)offsetof(Corner, Up));
    glVertexAttribIPointer(3, 2, GL_SHORT, sizeof(Corner), (void*)offsetof(Corner, S));
    glVertexAttribIPointer(4, 2, GL_INT, sizeof(Corner), (void*)offsetof(Corner, TexParam));
}

// Where the feet touch the floor.
void GLPeopleShadows::Touch(const SunCasters::Person& person, std::vector<Corner>& to) const
{
    constexpr float Wide = 3.5f, Deep = 1.2f, Soft = 0.75f, SoftDeep = 2.2f;     // half its size, and its edge
    const auto corner = [&](float x, float z) {
        return Corner {person.Feet.x + x * Wide, person.Feet.z + z * Deep, Soft, 0, SoftDeep, 0, 1, person.Feet.y, 0, 0, 0, 0};
    };
    for (const auto& [x, z] : {std::pair {-1, -1}, {-1, 1}, {1, 1}, {-1, -1}, {1, 1}, {1, -1}}) to.push_back(corner(float(x), float(z)));
}

// A person's picture on the floor as one of their shadows: turned, never mirrored, with its head away from the light.
void GLPeopleShadows::Lay(const SunCasters::Person& person, const PersonShadow& shadow, std::vector<Corner>& to) const
{
    constexpr float Least = 0.02f;      // (nobody sees one fainter)
    const float length = std::sqrt(shadow.East * shadow.East + shadow.South * shadow.South);
    if (shadow.Dark < Least || length <= 0) return;
    const float rightX = shadow.South / length, rightZ = -shadow.East / length;
    const auto corner = [&](u32 i) {
        const SunCasters::Person::Corner& c = person.Corners[i];
        const float up = std::max(c.Up, 0.0f);
        return Corner {person.Feet.x + rightX * c.Across + shadow.East * c.Up, person.Feet.z + rightZ * c.Across + shadow.South * c.Up,
                       rightX * shadow.Soft, rightZ * shadow.Soft, SoftFeet + Softer * up,
                       c.Up, shadow.Dark * (1 + (AtHead - 1) * up / HeadHigh), person.Feet.y, c.S, c.T, person.TexParam, person.TexPalette};
    };
    for (u32 second = 1; second + 1 < person.Count; second++)
        for (const u32 i : {0u, second, second + 1}) to.push_back(corner(i));
}

void GLPeopleShadows::Draw(const std::vector<SunCasters::Person>& people, const WorldLook::RoomShadows& room, const ScenePlaces& view,
                           GLuint textures, GLuint palettes)
{
    // (on the map's own spots, so that a shadow keeps still under a moving camera; the picture shows more of the far side)
    constexpr float Spot = Size / MapSize;
    X = std::floor((view.Target.x - Size * 0.5f) / Spot) * Spot;
    Z = std::floor((view.Target.z - Size * 0.6f) / Spot) * Spot;

    for (std::vector<Corner>& corners : Corners) corners.clear();
    for (const SunCasters::Person& person : people)
    {
        const PersonShadows shadows = ShadowsIn(room, person.Feet.x, person.Feet.z);
        if (shadows[0].Dark > 0) Touch(person, Corners[0]);
        for (size_t i = 0; i < shadows.size(); i++) Lay(person, shadows[i], Corners[std::min(i, size_t(1))]);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, Framebuffer);
    glViewport(0, 0, MapSize * 2, MapSize);
    glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    if (Corners[0].empty()) return;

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
    for (int i = 0; i < 2; i++)
    {
        if (Corners[i].empty()) continue;
        glViewport(MapSize * i, 0, MapSize, MapSize);
        glBufferData(GL_ARRAY_BUFFER, Corners[i].size() * sizeof(Corner), Corners[i].data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLES, 0, GLsizei(Corners[i].size()), Times);
    }
}

}
