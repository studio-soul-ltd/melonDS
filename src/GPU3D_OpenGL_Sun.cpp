/*
    Duotone: the sun's shadow map (GPU3D_OpenGL_Sun.h).
*/
#include "GPU3D_OpenGL_Sun.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace melonDS
{

// The renderer's reading of the DS's textures (GPU3D_OpenGL_shaders.h, which only GPU3D_OpenGL.cpp
// can include: it defines them): TextureLookup_Nearest, and the varyings it is given.
extern const char* kRenderFSCommon;

namespace
{
constexpr float Tile = 16;
// What a picture shows lies between these heights round the ground the camera looks at, and no
// further from it than this (a camera that looks along the ground sees to the end of the world).
constexpr float Lowest = -4 * Tile, Highest = 8 * Tile, Furthest = 40 * Tile;
// The sheet's side goes up in steps, so that it doesn't change with every step of the camera.
constexpr float SideStep = 8 * Tile;

const char* kSunVS = R"(#version 140

in vec3 vPosition;
in ivec2 vTexcoord;
in ivec2 vTexture;
in float vShades;
in float vAcross;

uniform vec3 duo_sheet;     // the sheet's corner and side
uniform vec2 duo_fall;
uniform vec3 duo_turn;      // from a standing picture's own right to the one it has here

smooth out vec4 fColor;
smooth out vec2 fTexcoord;
flat out ivec3 fPolygonAttr;
flat out ivec4 fTexRect;

void main()
{
    fColor = vec4(1.0);
    fTexcoord = vec2(vTexcoord) / 16.0;
    fPolygonAttr = ivec3(0, vTexture);
    fTexRect = ivec4(0);
    vec3 stands = vPosition + vAcross * duo_turn;
    vec2 at = (stands.xz + stands.y * duo_fall - duo_sheet.xy) / duo_sheet.z;
    gl_Position = vec4(at * 2.0 - 1.0, -vShades / )" DUO_SUN_HEIGHTS R"(, 1.0);
}
)";

const char* kSunFS = R"(
void main()
{
    bool textured = ((fPolygonAttr.y >> 26) & 7) != 0;
    if (textured && TextureLookup_Nearest(fTexcoord).a < 0.5) discard;
    oColor = vec4(0.0);
    oAttr = vec4(0.0);
}
)";
}

GLSunMap::~GLSunMap()
{
    if (Program) glDeleteProgram(Program);
    glDeleteTextures(1, &Map);
    glDeleteFramebuffers(1, &Framebuffer);
    glDeleteBuffers(1, &Buffer);
    glDeleteVertexArrays(1, &Array);
}

bool GLSunMap::Ready()
{
    if (!Tried)
    {
        Tried = true;
        GLint program, unit, texture, array, buffer, drawn, read;
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &array);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawn);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
        Build();
        glUseProgram(program);
        glActiveTexture(unit);
        glBindTexture(GL_TEXTURE_2D, texture);
        glBindVertexArray(array);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawn);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    }
    return Why.empty();
}

void GLSunMap::Build()
{
    GLuint id = 0;
    if (!OpenGL::CompileVertexFragmentProgram(id, kSunVS, std::string("#version 140") + kRenderFSCommon + kSunFS, "SunMap",
            {{"vPosition", 0}, {"vTexcoord", 1}, {"vTexture", 2}, {"vShades", 3}, {"vAcross", 4}}, {{"oColor", 0}, {"oAttr", 1}}))
    {
        Why = "the sun's shadow map doesn't compile (melonDS's log has the compiler's message)";
        return;
    }
    Program = id;
    glUseProgram(id);
    glUniform1i(glGetUniformLocation(id, "TexMem"), 0);
    glUniform1i(glGetUniformLocation(id, "TexPalMem"), 1);
    SheetAt = glGetUniformLocation(id, "duo_sheet");
    Fall = glGetUniformLocation(id, "duo_fall");
    Turn = glGetUniformLocation(id, "duo_turn");

    glGenTextures(1, &Map);
    glBindTexture(GL_TEXTURE_2D, Map);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, MapSize, MapSize, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);

    glGenFramebuffers(1, &Framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, Framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, Map, 0);
    const GLenum none = GL_NONE;
    glDrawBuffers(1, &none);
    glReadBuffer(GL_NONE);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
        Why = "this graphics card can't draw the sun's shadow map (framebuffer status " + std::to_string(status) + ")";
        return;
    }

    glGenBuffers(1, &Buffer);
    glGenVertexArrays(1, &Array);
    glBindVertexArray(Array);
    glBindBuffer(GL_ARRAY_BUFFER, Buffer);
    using Corner = SunCasters::Corner;
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Corner), (void*)offsetof(Corner, World));
    glEnableVertexAttribArray(1);
    glVertexAttribIPointer(1, 2, GL_SHORT, sizeof(Corner), (void*)offsetof(Corner, S));
    glEnableVertexAttribArray(2);
    glVertexAttribIPointer(2, 2, GL_INT, sizeof(Corner), (void*)offsetof(Corner, TexParam));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(Corner), (void*)offsetof(Corner, Shades));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, sizeof(Corner), (void*)offsetof(Corner, Across));
}

// The square of the sheet that holds all the picture shows.
GLSunMap::Sheet GLSunMap::Under(const ScenePlaces& view, const float fall[2])
{
    float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    for (float height : {view.Target.y + Lowest, view.Target.y + Highest})
        for (float sx : {-1.0f, 1.0f})
            for (float sy : {-1.0f, 1.0f})
            {
                const WorldVec ray = view.Ray(sx, sy);
                float along = ray.y < -1e-3f ? (height - view.Eye.y) / ray.y : Furthest;
                along = std::clamp(along, 0.0f, Furthest);
                const WorldVec at = view.Eye + ray * along;
                const float x = at.x + height * fall[0], z = at.z + height * fall[1];
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                z0 = std::min(z0, z); z1 = std::max(z1, z);
            }
    Sheet s;
    s.Size = std::ceil((std::max(x1 - x0, z1 - z0) + Tile) / SideStep) * SideStep;
    const float spot = s.Size / MapSize;
    s.X = std::floor((x0 + x1 - s.Size) / 2 / spot) * spot;
    s.Z = std::floor((z0 + z1 - s.Size) / 2 / spot) * spot;
    return s;
}

// Ready to draw: the map cleared, the casters handed over, the program in use.
void GLSunMap::Start(const std::vector<SunCasters::Corner>& casters, GLuint textures, GLuint palettes)
{
    glBindFramebuffer(GL_FRAMEBUFFER, Framebuffer);
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glClear(GL_DEPTH_BUFFER_BIT);

    glUseProgram(Program);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, palettes);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textures);
    glBindVertexArray(Array);
    glBindBuffer(GL_ARRAY_BUFFER, Buffer);
    glBufferData(GL_ARRAY_BUFFER, casters.size() * sizeof(SunCasters::Corner), casters.data(), GL_STREAM_DRAW);
}

void GLSunMap::DrawSun(const std::vector<SunCasters::Corner>& casters, const ScenePlaces& view, const float fall[2],
                       GLuint textures, GLuint palettes)
{
    At = Under(view, fall);
    Start(casters, textures, palettes);
    glViewport(0, 0, MapSize, MapSize);
    glUniform3f(SheetAt, At.X, At.Z, At.Size);
    glUniform2f(Fall, fall[0], fall[1]);
    glUniform3f(Turn, 0, 0, 0);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(casters.size()));
}

void GLSunMap::DrawRoom(const std::vector<SunCasters::Corner>& casters, const ScenePlaces& view,
                        const WorldLook::ShadowSheet* sheets, int count, GLuint textures, GLuint palettes)
{
    constexpr int side = MapSize / RoomCells;
    Start(casters, textures, palettes);
    for (int i = 0; i < count; i++)
    {
        const WorldLook::ShadowSheet& sheet = sheets[i];
        const WorldVec turn = SunCasters::FacingLight(view.Right, sheet.Fall) - view.Right;
        glViewport(i % RoomCells * side, i / RoomCells * side, side, side);
        glUniform3f(SheetAt, sheet.X, sheet.Z, sheet.Size);
        glUniform2f(Fall, sheet.Fall[0], sheet.Fall[1]);
        glUniform3f(Turn, turn.x, turn.y, turn.z);
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(casters.size()));
    }
}

}
