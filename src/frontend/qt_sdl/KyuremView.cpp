// Duotone: the save screen's 3D Black Kyurem (see KyuremView.h).
#include "KyuremView.h"
#include "Platform.h"
#include "Sharpness.h"

#include <QElapsedTimer>
#include <QImage>
#include <QMatrix4x4>
#include <QOpenGLFunctions>
#include <QOffscreenSurface>
#include <QWidget>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QPainter>
#include <QQuaternion>
#include <QSoundEffect>
#include <QUrl>
#include <QTimer>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <vector>

class QOpenGLShaderProgram;
class QOpenGLVertexArrayObject;

// Not a widget (2026-11-25): a QOpenGLWidget anywhere in the main window made Qt compose that
// window itself for good, and the emulator's own native OpenGL screen stayed white after the
// pick. So he's drawn off-screen (his own context, a framebuffer object) and each frame is read
// back into an image that the save screen paints under its cards (Kyurem::Paint).
class KyuremView : public QObject, protected QOpenGLFunctions
{
    Q_OBJECT

public:
    // dir = the folder with title_b_01.gltf (build/kyurem/gltf)
    KyuremView(const QString& dir, QObject* parent);
    ~KyuremView() override;
    static bool Available(const QString& dir);
    void startPick(float cryVolume);
    void setSize(QSize pixels) { pixelSize = pixels; }
    void stand() { stands = true; }
    const QImage& frame() const { return image; }
    bool works() const { return ok && glReady; }

signals:
    void pickDone();
    void frameReady();

private:
    void initializeGL();
    void paintGL();
    void renderFrame();      // one frame into the framebuffer object, read back into `image`
    QOpenGLContext* ctx = nullptr;
    QOffscreenSurface* surface = nullptr;
    QOpenGLFramebufferObject* fbo = nullptr;
    QSize pixelSize;
    QImage image;
    bool glReady = false;

    // How sharp he's drawn (2026-12-01: on a Pixel 9 Pro XL he ran slowly). Every frame is made
    // off-screen, read back to the CPU and painted stretched over the save screen, so its cost grows
    // with the pixels made: sharp.scale x the screen's pixels. Sharpness.h has the rule (shared
    // with the opening): a phone starts at about a million pixels (the Pixel's screen is ~4
    // million); while frames stay under ~45 fps the scale steps down (to about 300,000 pixels),
    // then the effects thin out (fxLevel). It never steps back up, so the picture doesn't flick
    // between sharpnesses. IRON_KYUREM_SCALE=<0.1..1> fixes the scale (tests); the choices go to
    // the log ("Kyurem:").
    void adapt();
    Sharpness sharp;
    bool scaleChosen = false;
    int fxLevel = 0;            // 0 every effect, 1 half the particles and mist, 2 a quarter
    QSize renderSize;           // what the framebuffer object is (pixelSize x sharp.scale)
    QElapsedTimer frameClock;   // time between frames, painting included (all on the GUI thread)
    QByteArray gpuName;

private:
    struct Prim
    {
        unsigned vbo[6] = {0, 0, 0, 0, 0, 0};   // pos, uv, colour, joints, weights, normals
        unsigned ibo = 0;
        int count = 0;
        int material = -1;
    };
    // glowBand: bq_body2, the texture with his tail's band (GlowRect in it)
    // glowTip: bq_head, the texture with his ear's white tip (GlowRect2 in it)
    struct Material { int image = -1; bool mask = false; bool doubleSided = false; bool glowBand = false, glowTip = false; };
    struct Node
    {
        QVector3D t, s{1, 1, 1};
        QQuaternion r;
        std::vector<int> children;
    };
    struct Channel { int node = 0; bool rotation = false; std::vector<float> times, values; };

    bool load();
    std::vector<float> accessor(int index, int& comps) const;
    void makeNormals();        // smooth normals for the lighting (the model has none)
    void sample(float t);      // smoothed (four frames averaged)
    void sampleRaw(float t);   // as the data has it
    // the roar (user, 2026-11-25: "the animation where he roars and shows his mouth and teeth"):
    // the story cutscene's animation bk_b03 (a/1/5/8 #34, tools/kyurem_model.py writes it as
    // roar.gltf), its bone rotations put on this model's bones of the same names
    bool loadRoar();
    void sampleRoar(float t);              // `nodes` = the roar's rotations at t (smoothed)
    void applyChannels(float t, const std::vector<Channel>& set, bool rotationsOnly);
    std::vector<Channel> roarChannels;
    float roarLength = 0;
    std::vector<QString> nodeNames;
    // the room (user, 2026-11-25: "put him in the scene where he's found ... no walls, completely
    // black other than the floor and the stalagmites"): the Giant Chasm chamber's map model
    // (tools/kyurem_model.py: chasm.gltf), only its floor materials and what stands on the floor
    // (stalactites hanging from the ceiling are dropped), with him where he stands in the game
    struct EnvData { std::vector<float> pos, uv, col; std::vector<unsigned short> idx; int image = -1; };
    struct EnvPrim { unsigned vbo[3] = {0, 0, 0}; unsigned ibo = 0; int count = 0; int image = -1; };
    bool loadChasm();
    std::vector<EnvData> envData;
    std::vector<EnvPrim> envPrims;
    std::vector<QImage> envImages;
    std::vector<unsigned> envTextures;
    QOpenGLShaderProgram* envProgram = nullptr;
    float floorY = 0.f;             // the room's floor height (where his feet are)
    QVector3D glowBind;             // the tail band's middle (bind pose) and its bone (-1: none)
    int glowJoint = -1;
    QVector3D earBind, earWorld;    // the glowing ear's middle (bind pose / this frame) and its bone
    int earJoint = -1;
    QVector3D glowWorld;            // ...where it is this frame, and how bright (for its light + halo)
    float glowNow = 0.f;
    void globals(int node, const QMatrix4x4& parent);

    QString dir;
    bool ok = false;
    QByteArray json, bin;
    std::vector<QImage> images;
    std::vector<Material> materials;
    std::vector<Node> nodes, rest;
    std::vector<int> roots, joints;
    std::vector<QMatrix4x4> inverseBind, global;
    std::vector<Channel> channels;
    float length = 1;
    QVector3D boundsMin, boundsMax;
    // the mesh's data, read in load(), uploaded in initializeGL()
    struct PrimData { std::vector<float> pos, uv, col, joint, weight, normal; std::vector<unsigned short> idx; int material = -1; };
    std::vector<PrimData> primData;
    std::vector<Prim> prims;
    std::vector<unsigned> textures;
    QOpenGLShaderProgram* program = nullptr;
    QOpenGLShaderProgram* backProgram = nullptr;   // the backdrop (glow + motes)
    QOpenGLShaderProgram* fxProgram = nullptr;     // the effects (ice, sparks, lightning)
    unsigned fxVbo = 0;
    struct Fx { QVector3D pos, vel; float life = 0, maxLife = 1, size = 1; bool spark = false, yellow = false, snow = false; };
    // an arc between two joints, or (outward) from a joint out into the air to `tip` past it
    struct Arc { int from = 0, to = 0; float life = 0; bool yellow = false, outward = false; QVector3D tip; };
    // the cold mist (user, 2026-11-25: "steamish, icy gas round the room"; the pixel-art version
    // looked messy, so plain soft mist): puffs drifting low over the floor, thicker round his
    // feet, rising a little
    struct Mist { QVector3D pos, vel; float life = 0, maxLife = 1, size = 1; };
    std::vector<Mist> mist;
    float mistDebt = 0.f, fxNextZap = 0.f;
    bool mistSeeded = false;
    // the roar's storm, 0..1 (set by paintGL during the pick): lightning crackling off him in every
    // direction, a blizzard swirling round him, a burst of sparks as it starts
    float storm = 0.f;
    bool stormBurst = false;
    std::vector<Fx> fx;
    std::vector<Arc> arcs;
    float fxLast = 0, fxIceDebt = 0, fxSparkDebt = 0, fxNextArc = 1.f, fxSnowDebt = 0, fxNextStormArc = 0;
    quint32 fxSeed = 0x2468ACE1u;
    void drawEffects(float t, const QMatrix4x4& view, const QMatrix4x4& proj, float size, float flash);
    unsigned quadVbo = 0;
    QOpenGLVertexArrayObject* vao = nullptr;
    QElapsedTimer clock, pickClock;
    QTimer ticker;
    bool stands = false;             // the camera doesn't circle
    bool picking = false, pickSignalled = false;
    // the pick (user, 2026-11-25: "zoom into his face, on the right so you can see it", his cry):
    // the orbit where Play was pressed, eased from there to a three-quarter view of his head
    bool pickInit = false, cried = false;
    float pickYaw0 = 0, pickYaw1 = 0, pickPitch0 = 0, pickDist0 = 0, pickLast = 0;
    QVector3D pickLook;             // where the camera looks during the pick (eased to his head)
    int headNode = -1;              // the "head" bone
    int jawNode = -1;               // the "jaw" bone (opens a little after the body moves)
    QSoundEffect* cry = nullptr;    // build/kyurem/gltf/cry.wav (tools/kyurem_model.py)
    float cryVolume = 1.f;
    QVector3D aim;                  // where the camera looks (eased toward the bones' middle)
    bool aimSet = false;
};



#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QOpenGLContext>
#include <QSurfaceFormat>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>

namespace
{
const char* const ModelFile = "title_b_01.gltf";
// his tail's glowing part in bq_body2.png (u0, v0, u1, v1): the tapering section behind the drum
// (between the drum with the round emblem and the band with the spikes, not that band; the user
// pointed it out, 2026-11-25)
const float GlowRect[4] = {0.565f, 0.385f, 0.690f, 0.600f};
// ...and the white tip of his ear (the black horn left of his face), in bq_head.png: four triangles,
// nothing else uses that area (the user: "the white tip is the only thing that should glow, not
// the sides of the ear")
const float GlowRect2[4] = {0.620f, 0.800f, 0.745f, 0.980f};
// ...and the tip of his tail (the cone past the band with the spikes; the user, 2026-11-25)
const float GlowRect3[4] = {0.322f, 0.398f, 0.455f, 0.552f};
const float NoRect[4] = {2.f, 2.f, 3.f, 3.f};   // (a material without that glowing part: off the texture, not 0 wide, the veins divide by its size)
// the roar's pose the pick moves him to (s into bk_b03: jaw wide, head thrown back)
const float RoarPose = 16.4f;

// The shaders, written once and given the header the context needs: OpenGL ES (the phone), a
// desktop core profile (3.2+) or a desktop compatibility one (2.1).
const char* const VertexBody = R"(
attribute vec3 aPos;
attribute vec2 aUv;
attribute vec4 aCol;
attribute vec4 aJoint;
attribute vec4 aWeight;
attribute vec3 aNormal;
uniform mat4 uJoints[32];
uniform mat4 uViewProj;
varying vec2 vUv;
varying vec4 vCol;
varying float vDepth;
varying float vHeight;
varying vec3 vWorld;
varying vec3 vNormal;
varying vec3 vBind;   // the model's own (bind pose) position: where on him a pixel is
void main()
{
    mat4 skin = aWeight.x * uJoints[int(aJoint.x)] + aWeight.y * uJoints[int(aJoint.y)]
              + aWeight.z * uJoints[int(aJoint.z)] + aWeight.w * uJoints[int(aJoint.w)];
    vec4 p = skin * vec4(aPos, 1.0);
    gl_Position = uViewProj * p;
    vUv = aUv;
    vCol = aCol;
    vDepth = gl_Position.w;
    vHeight = p.y;
    vWorld = p.xyz;
    vNormal = (skin * vec4(aNormal, 0.0)).xyz;
    vBind = aPos;
}
)";

// His look (user, 2026-11-25: "his black parts look see-through"): the model is unlit and his
// body texture is a mottled navy, which drawn flat read as blue glass in front of the blue night.
// So he's shaded with smooth normals made at load (makeNormals): a key light from the front above,
// the far sides in shadow, a cold fill from behind and a cold rim on his outline; the navy is
// pulled toward Black Kyurem's charcoal while his white ice keeps its colour; and the fog only
// tints him a little.
const char* const FragmentBody = R"(
uniform sampler2D uTex;
uniform float uAlphaCut;
uniform vec3 uFog;
uniform float uFogNear;
uniform float uFogFar;
uniform float uFlash;
uniform vec3 uEye;
uniform float uGlow;      // his tail's band lighting up (0..1; only on the material that has it)
uniform vec4 uGlowRect;   // where the band is in that texture (u0, v0, u1, v1)
uniform vec4 uGlowRect2;  // ...and his ear (the horn left of his face)
uniform vec4 uGlowRect3;  // ...and the tip of his tail (only out there: two triangles by his mouth share the area)
uniform float uTime;      // (the band's electricity moves)
uniform vec3 uGlowPos;    // the band's middle, in the world: it lights what's near it
uniform vec3 uGlowPos2;   // the ear's
uniform float uGlowLight; // how bright that light is now (0..1)
varying vec2 vUv;
varying vec4 vCol;
varying float vDepth;
varying float vHeight;
varying vec3 vWorld;
varying vec3 vNormal;
varying vec3 vBind;
void main()
{
    vec4 c = texture2D(uTex, vUv) * vCol;
    if (c.a < uAlphaCut) discard;
    float lum = dot(c.rgb, vec3(0.299, 0.587, 0.114));
    // dark texels (his body) toward a blue-tinted charcoal; light ones (ice) untouched
    float dark = 1.0 - smoothstep(0.18, 0.45, lum);
    // (grey, not blue: a blue body melted into the blue night behind him)
    vec3 charcoal = vec3(0.085, 0.09, 0.105) + vec3(lum) * vec3(0.75, 0.8, 0.95);
    c.rgb = mix(c.rgb, charcoal, 0.85 * dark);
    vec3 n = normalize(vNormal);
    vec3 v = normalize(uEye - vWorld);
    if (dot(n, v) < 0.0) n = -n;   // (inner faces of double-sided pieces)
    vec3 key = normalize(vec3(-0.35, 0.8, 0.5));
    float diff = max(dot(n, key), 0.0);
    float back = max(dot(n, normalize(vec3(0.5, 0.2, -0.8))), 0.0);   // a cold fill from behind
    // the body takes the light strongly (solid, with form); the ice only a little (stays bright)
    float shade = mix(0.85 + 0.3 * diff, 0.5 + 1.0 * diff, dark);
    float rim = pow(1.0 - max(dot(n, v), 0.0), 3.0);
    c.rgb = c.rgb * shade + vec3(0.3, 0.6, 0.95) * (rim * mix(0.2, 0.7, dark) + back * 0.12 * dark);
    // the band's light on him: blue, falling off with distance, brighter on faces turned to it
    vec3 toGlow = uGlowPos - vWorld;
    float near = uGlowLight * pow(clamp(1.0 - length(toGlow) / 34.0, 0.0, 1.0), 2.0);   // (~2 tiles round it)
    c.rgb += vec3(0.1, 0.5, 1.0) * near * 0.9 * (0.3 + 0.7 * max(dot(n, normalize(toGlow)), 0.0));
    vec3 toEar = uGlowPos2 - vWorld;
    float nearEar = uGlowLight * pow(clamp(1.0 - length(toEar) / 18.0, 0.0, 1.0), 2.0);
    c.rgb += vec3(0.1, 0.5, 1.0) * nearEar * 0.7 * (0.3 + 0.7 * max(dot(n, normalize(toEar)), 0.0));
    float fog = clamp((vDepth - uFogNear) / (uFogFar - uFogNear), 0.0, 0.35);
    c.rgb = mix(c.rgb, uFog, fog);
    // the glowing band round his tail: lights up blue, its lighter lines the most (not shaded)
    if (uGlow > 0.0)
    {
        vec2 t = fract(vUv);
        float inTail = step(uGlowRect.x, t.x) * step(t.x, uGlowRect.z) * step(uGlowRect.y, t.y) * step(t.y, uGlowRect.w);
        float inEar = step(uGlowRect2.x, t.x) * step(t.x, uGlowRect2.z) * step(uGlowRect2.y, t.y) * step(t.y, uGlowRect2.w);
        float inTip = step(uGlowRect3.x, t.x) * step(t.x, uGlowRect3.z) * step(uGlowRect3.y, t.y) * step(t.y, uGlowRect3.w)
                    * step(vBind.z, -40.0);
        inTail = max(inTail, inTip);
        vec3 texel = texture2D(uTex, vUv).rgb;
        float inBand = max(inTail, inEar);
        vec4 rect = inEar > 0.0 ? uGlowRect2 : inTip > 0.0 ? uGlowRect3 : uGlowRect;
        float lines = clamp(dot(texel, vec3(0.3, 0.6, 0.1)) * 4.0, 0.0, 1.0);
        // electricity inside it, as in his artwork: thin bright veins that wander and flicker
        vec2 b = (t - rect.xy) / (rect.zw - rect.xy);
        float vein = abs(sin(b.y * 23.0 + sin(b.x * 17.0 + uTime * 5.0) * 2.2 + sin(b.y * 9.0 - uTime * 3.0)));
        float vein2 = abs(sin(b.x * 19.0 - sin(b.y * 13.0 - uTime * 4.0) * 2.5 + uTime * 2.0));
        float crackle = max(pow(1.0 - vein, 10.0), pow(1.0 - vein2, 14.0)) * (0.6 + 0.4 * sin(uTime * 31.0 + b.x * 7.0));
        // (the ear's tip is white: adding light would leave it white, so it's tinted to the glow)
        c.rgb = mix(c.rgb, vec3(0.25, 0.75, 1.25), inEar * uGlow * 0.85);
        c.rgb += vec3(0.1, 0.65, 1.3) * uGlow * inTail * (0.65 + 1.8 * lines);
        c.rgb += vec3(0.75, 0.95, 1.2) * uGlow * inBand * crackle * 2.0;
    }
    c.rgb = mix(c.rgb, vec3(1.0), uFlash);
    gl_FragColor = vec4(c.rgb, 1.0);
}
)";

// the backdrop, a full-screen pass before him: a deep blue glow round where he stands fading to
// near-black, and ice motes drifting up slowly (hashed points that loop)
const char* const BackVertex = R"(
attribute vec2 aPos;
varying vec2 vPos;
void main() { vPos = aPos; gl_Position = vec4(aPos, 0.999, 1.0); }
)";
const char* const BackFragment = R"(
uniform float uTime;
uniform float uAspect;
uniform float uFlash;
uniform float uDark;   // 1 with the room: plain black behind it
varying vec2 vPos;
float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
void main()
{
    vec2 p = vec2(vPos.x * uAspect, vPos.y);
    float r = length(p - vec2(0.0, 0.05));
    vec3 c = mix(vec3(0.05, 0.12, 0.24), vec3(0.012, 0.016, 0.03), smoothstep(0.0, 1.25, r));
    c += vec3(0.02, 0.05, 0.09) * (1.0 - smoothstep(0.0, 0.5, abs(vPos.y + 0.75)));   // mist low down
    // motes: a grid of cells, one drifting point in each, rising and looping
    vec2 q = vec2(p.x * 7.0, p.y * 7.0 - uTime * 0.25);
    vec2 cell = floor(q);
    vec2 f = fract(q) - 0.5;
    float h = hash(cell);
    vec2 o = vec2(hash(cell + 3.1) - 0.5, hash(cell + 7.7) - 0.5) * 0.6;
    o.x += 0.12 * sin(uTime * 0.6 + h * 6.28);
    float d = length(f - o);
    float tw = 0.5 + 0.5 * sin(uTime * (1.0 + h * 2.0) + h * 6.28);
    c += vec3(0.45, 0.75, 1.0) * smoothstep(0.11, 0.0, d) * step(0.6, h) * tw * 0.6;
    c += vec3(0.25, 0.45, 0.8) * smoothstep(0.3, 0.0, d) * step(0.6, h) * tw * 0.12;   // (a soft halo)
    c = mix(c, vec3(0.0), uDark);
    c = mix(c, vec3(1.0), uFlash);
    gl_FragColor = vec4(c, 1.0);
}
)";

// the room's floor and rocks: texture x vertex colour, cut-out edges, fading into black away from
// him (no walls: past the floor's edge it's dark) and with distance; a cold glow round his feet
const char* const EnvVertex = R"(
attribute vec3 aPos;
attribute vec2 aUv;
attribute vec4 aCol;
uniform mat4 uViewProj;
varying vec2 vUv;
varying vec4 vCol;
varying vec3 vWorld;
varying float vDepth;
void main()
{
    gl_Position = uViewProj * vec4(aPos, 1.0);
    vUv = aUv;
    vCol = aCol;
    vWorld = aPos;
    vDepth = gl_Position.w;
}
)";
const char* const EnvFragment = R"(
uniform sampler2D uTex;
uniform float uReach;
uniform float uFogNear;
uniform float uFogFar;
uniform float uFlash;
uniform vec3 uGlowPos;    // his tail band's light (in the room's own space)
uniform float uGlowLight;
varying vec2 vUv;
varying vec4 vCol;
varying vec3 vWorld;
varying float vDepth;
void main()
{
    vec4 c = texture2D(uTex, vUv) * vCol;
    if (c.a < 0.5) discard;
    float r = length(vWorld.xz);
    float light = 1.0 - smoothstep(uReach * 0.45, uReach, r);          // dark past the room
    light *= 1.0 - clamp((vDepth - uFogNear) / (uFogFar - uFogNear), 0.0, 0.9);
    vec3 rgb = c.rgb * (0.35 + 0.75 * light) * light;
    rgb += vec3(0.05, 0.10, 0.16) * (1.0 - smoothstep(0.0, uReach * 0.35, r));   // cold glow near him
    vec3 toGlow = uGlowPos - vWorld;
    rgb += c.rgb * vec3(0.2, 0.75, 1.5) * uGlowLight * 1.3 * pow(clamp(1.0 - length(toGlow) / 50.0, 0.0, 1.0), 2.0);   // the band lights the floor
    rgb = mix(rgb, vec3(1.0), uFlash);
    gl_FragColor = vec4(rgb, 1.0);
}
)";

// glowing particles and arcs (ice shards, sparks, lightning): camera-facing quads, added on
// top (additive), soft-edged. Each vertex: a centre in the world, a corner offset in view space
// (0 for arcs, already in the world), a colour, and where it is on the quad (for the soft edge)
const char* const FxVertex = R"(
attribute vec3 aCentre;
attribute vec2 aCorner;
attribute vec4 aColour;
attribute vec2 aUv;
uniform mat4 uView;
uniform mat4 uProj;
varying vec4 vColour;
varying vec2 vUv;
void main()
{
    vec4 c = uView * vec4(aCentre, 1.0);
    vec4 v = c;
    v.xy += aCorner;
    gl_Position = uProj * v;
    vColour = aColour;
    vUv = aUv;
}
)";
const char* const FxFragment = R"(
uniform float uFlash;
uniform float uSoft;    // 1: the cold mist (a soft wide puff, normal blending)
varying vec4 vColour;
varying vec2 vUv;
void main()
{
    float a = vColour.a * smoothstep(1.0, 0.15, length(vUv));
    if (uSoft > 0.5)   // mist: a gentle falloff to its edge (the quad is a wide ellipse)
    {
        float r = length(vUv);
        a = vColour.a * pow(clamp(1.0 - r, 0.0, 1.0), 1.6);
    }
    vec3 c = mix(vColour.rgb, vec3(1.0), uFlash);
    gl_FragColor = vec4(c * a, a);
}
)";

QQuaternion slerp(const QQuaternion& a, const QQuaternion& b, float t) { return QQuaternion::slerp(a, b, t); }

float smooth(float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); }
}

bool KyuremView::Available(const QString& dir)
{
    return QFile::exists(dir + "/" + ModelFile);
}

KyuremView::KyuremView(const QString& dir, QObject* parent) : QObject(parent), dir(dir)
{
    ok = load();
    if (ok) loadRoar();
    if (ok && !qEnvironmentVariableIsSet("IRON_KYUREM_NO_ROOM")) loadChasm();
    if (QFile::exists(dir + "/cry.wav"))
    {
        cry = new QSoundEffect(this);
        cry->setSource(QUrl::fromLocalFile(dir + "/cry.wav"));
    }
    if (ok)
    {
        // the camera's point: the middle of his bones, averaged over the whole animation (a fixed
        // point: following him made every movement shake the view)
        QVector3D sum;
        int count = 0;
        for (int k = 0; k < 120; k++)
        {
            sample(length * k / 120.f);
            for (int r : roots) globals(r, QMatrix4x4());
            for (int j : joints) { sum += global[j].map(QVector3D(0, 0, 0)); count++; }
        }
        aim = count ? sum / float(count) : (boundsMin + boundsMax) * 0.5f;
        aimSet = true;
        // where his feet are: the lowest point of the skinned mesh at 24 moments, the middle one
        // of those (the room's floor goes there; the title animation crouches below the origin)
        std::vector<float> lows;
        for (int k = 0; k < 24; k++)
        {
            sample(length * k / 24.f);
            for (int r : roots) globals(r, QMatrix4x4());
            std::vector<QMatrix4x4> jm(joints.size());
            for (size_t j = 0; j < joints.size(); j++) jm[j] = global[joints[j]] * inverseBind[j];
            float low = 1e9f;
            for (const PrimData& d : primData)
                for (size_t i = 0; i * 3 < d.pos.size(); i += 3)   // (every 3rd vertex is plenty)
                {
                    QVector3D q(d.pos[i * 3], d.pos[i * 3 + 1], d.pos[i * 3 + 2]), out;
                    for (int w = 0; w < 4; w++)
                    {
                        const float wt = d.weight[i * 4 + w];
                        if (wt > 0) out += jm[size_t(d.joint[i * 4 + w]) % jm.size()].map(q) * wt;
                    }
                    low = std::min(low, out.y());
                }
            lows.push_back(low);
        }
        std::nth_element(lows.begin(), lows.begin() + lows.size() / 2, lows.end());
        floorY = lows[lows.size() / 2];
    }
    clock.start();
    // its own OpenGL context on an off-screen surface (with a depth buffer: the framebuffer object
    // gets one), shared with nothing
    if (ok)
    {
        QSurfaceFormat f = QSurfaceFormat::defaultFormat();
        f.setDepthBufferSize(24);
        ctx = new QOpenGLContext(this);
        ctx->setFormat(f);
        surface = new QOffscreenSurface(nullptr, this);
        if (ctx->create())
        {
            surface->setFormat(ctx->format());
            surface->create();
            if (ctx->makeCurrent(surface)) { initializeGL(); glReady = true; ctx->doneCurrent(); }
        }
    }
    // (the log: why a save screen shows no Kyurem, e.g. a test window with no OpenGL)
    fprintf(stderr, "Kyurem: model %s, OpenGL %s\n", ok ? "loaded" : "not loaded", glReady ? "ready" : "not ready");
    // redrawn about 60 times a second
    connect(&ticker, &QTimer::timeout, this, [this]() { renderFrame(); });
    ticker.start(16);
}

void KyuremView::renderFrame()
{
    if (!glReady || pixelSize.isEmpty() || !ctx->makeCurrent(surface)) return;
    if (gpuName.isEmpty())
    {
        const GLubyte* r = glGetString(GL_RENDERER);
        gpuName = r ? QByteArray(reinterpret_cast<const char*>(r)) : QByteArray("?");
    }
    adapt();
    renderSize = QSize(std::max(64, int(std::lround(pixelSize.width() * sharp.scale))),
                       std::max(36, int(std::lround(pixelSize.height() * sharp.scale))));
    if (!fbo || fbo->size() != renderSize)
    {
        delete fbo;
        fbo = new QOpenGLFramebufferObject(renderSize, QOpenGLFramebufferObject::Depth);
    }
    fbo->bind();
    paintGL();
    image = fbo->toImage(true);
    fbo->release();
    ctx->doneCurrent();
    emit frameReady();
}

void KyuremView::adapt()
{
    const double pixels = double(pixelSize.width()) * pixelSize.height();
    if (!scaleChosen)
    {
        scaleChosen = true;
        bool ok = false;
        const float fixed = qEnvironmentVariable("IRON_KYUREM_SCALE").toFloat(&ok);
#ifdef __ANDROID__
        sharp.begin(pixels, ok ? fixed : 0.f, true);
#else
        sharp.begin(pixels, ok ? fixed : 0.f, false);
#endif
        melonDS::Platform::Log(melonDS::Platform::LogLevel::Info,
            "Kyurem: screen %dx%d, drawn at %.0f%% (%dx%d), GPU %s\n", pixelSize.width(), pixelSize.height(),
            sharp.scale * 100.0, int(pixelSize.width() * sharp.scale), int(pixelSize.height() * sharp.scale),
            gpuName.constData());
    }
    if (!frameClock.isValid()) { frameClock.start(); return; }
    if (!sharp.slow(double(frameClock.restart()))) return;
    const char* what;
    if (sharp.canLower(pixels)) { sharp.lower(); what = "sharpness"; }
    else if (fxLevel < 2) { fxLevel++; what = "effects"; }
    else return;
    melonDS::Platform::Log(melonDS::Platform::LogLevel::Info,
        "Kyurem: %.1f ms a frame, less %s: drawn at %.0f%% (%dx%d), effects level %d\n", sharp.frameAvg, what,
        sharp.scale * 100.0, int(pixelSize.width() * sharp.scale), int(pixelSize.height() * sharp.scale), fxLevel);
}

KyuremView::~KyuremView()
{
    ticker.stop();
    if (!glReady || !ctx->makeCurrent(surface)) return;
    delete fbo;
    for (Prim& p : prims)
    {
        glDeleteBuffers(6, p.vbo);
        glDeleteBuffers(1, &p.ibo);
    }
    if (!textures.empty()) glDeleteTextures(int(textures.size()), textures.data());
    delete program;
    delete backProgram;
    delete fxProgram;
    delete envProgram;
    for (EnvPrim& e : envPrims) { glDeleteBuffers(3, e.vbo); glDeleteBuffers(1, &e.ibo); }
    if (!envTextures.empty()) glDeleteTextures(int(envTextures.size()), envTextures.data());
    if (fxVbo) glDeleteBuffers(1, &fxVbo);
    if (quadVbo) glDeleteBuffers(1, &quadVbo);
    delete vao;
    ctx->doneCurrent();
}

// one accessor's data as floats (normalised integers become 0..1), `comps` per element
std::vector<float> KyuremView::accessor(int index, int& comps) const
{
    QJsonObject g = QJsonDocument::fromJson(json).object();
    QJsonObject a = g["accessors"].toArray()[index].toObject();
    QJsonObject v = g["bufferViews"].toArray()[a["bufferView"].toInt()].toObject();
    const QString type = a["type"].toString();
    comps = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : type == "MAT4" ? 16 : 1;
    const int ct = a["componentType"].toInt(), count = a["count"].toInt();
    const bool norm = a["normalized"].toBool();
    const int size = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : 1;
    const int stride = v["byteStride"].toInt(size * comps);
    const qint64 base = v["byteOffset"].toInt() + a["byteOffset"].toInt();
    std::vector<float> out(size_t(count) * comps);
    const uchar* d = (const uchar*)bin.constData();
    for (int i = 0; i < count; i++)
        for (int k = 0; k < comps; k++)
        {
            const qint64 o = base + qint64(i) * stride + k * size;
            if (o + size > bin.size()) return {};
            float f = 0;
            switch (ct)
            {
            case 5126: { float x; memcpy(&x, d + o, 4); f = x; break; }
            case 5125: { quint32 x; memcpy(&x, d + o, 4); f = float(x); break; }
            case 5123: { quint16 x; memcpy(&x, d + o, 2); f = norm ? x / 65535.f : x; break; }
            case 5122: { qint16 x; memcpy(&x, d + o, 2); f = norm ? std::max(x / 32767.f, -1.f) : x; break; }
            case 5121: f = norm ? d[o] / 255.f : d[o]; break;
            case 5120: f = norm ? std::max(qint8(d[o]) / 127.f, -1.f) : qint8(d[o]); break;
            }
            out[size_t(i) * comps + k] = f;
        }
    return out;
}

bool KyuremView::load()
{
    QFile f(dir + "/" + ModelFile);
    if (!f.open(QIODevice::ReadOnly)) return false;
    json = f.readAll();
    QJsonObject g = QJsonDocument::fromJson(json).object();
    if (g.isEmpty()) return false;
    QFile b(dir + "/" + g["buffers"].toArray()[0].toObject()["uri"].toString());
    if (!b.open(QIODevice::ReadOnly)) return false;
    bin = b.readAll();

    // textures: the image of each texture (all with the model's own wrap and filtering)
    QJsonArray texs = g["textures"].toArray(), imgs = g["images"].toArray();
    for (const QJsonValue& v : imgs)
        images.push_back(QImage(dir + "/" + v.toObject()["uri"].toString()).convertToFormat(QImage::Format_RGBA8888));
    for (const QJsonValue& v : g["materials"].toArray())
    {
        QJsonObject m = v.toObject();
        Material mat;
        QJsonObject pbr = m["pbrMetallicRoughness"].toObject();
        if (pbr.contains("baseColorTexture"))
            mat.image = texs[pbr["baseColorTexture"].toObject()["index"].toInt()].toObject()["source"].toInt();
        mat.mask = m["alphaMode"].toString() == "MASK" || m["alphaMode"].toString() == "BLEND";
        mat.doubleSided = m["doubleSided"].toBool();
        mat.glowBand = m["name"].toString().startsWith("bq_body2");
        mat.glowTip = m["name"].toString().startsWith("bq_head");
        materials.push_back(mat);
    }

    // nodes
    for (const QJsonValue& v : g["nodes"].toArray())
    {
        QJsonObject o = v.toObject();
        Node n;
        if (o.contains("translation")) { QJsonArray a = o["translation"].toArray(); n.t = QVector3D(a[0].toDouble(), a[1].toDouble(), a[2].toDouble()); }
        if (o.contains("rotation")) { QJsonArray a = o["rotation"].toArray(); n.r = QQuaternion(a[3].toDouble(), a[0].toDouble(), a[1].toDouble(), a[2].toDouble()); }
        if (o.contains("scale")) { QJsonArray a = o["scale"].toArray(); n.s = QVector3D(a[0].toDouble(), a[1].toDouble(), a[2].toDouble()); }
        for (const QJsonValue& c : o["children"].toArray()) n.children.push_back(c.toInt());
        if (o["name"].toString() == "head") headNode = int(nodes.size());
        if (o["name"].toString() == "jaw") jawNode = int(nodes.size());
        nodeNames.push_back(o["name"].toString());
        nodes.push_back(n);
    }
    rest = nodes;
    for (const QJsonValue& v : g["scenes"].toArray()[g["scene"].toInt()].toObject()["nodes"].toArray()) roots.push_back(v.toInt());

    // the skin
    QJsonObject skin = g["skins"].toArray()[0].toObject();
    for (const QJsonValue& v : skin["joints"].toArray()) joints.push_back(v.toInt());
    int comps = 0;
    std::vector<float> ibm = accessor(skin["inverseBindMatrices"].toInt(), comps);
    for (size_t k = 0; k + 16 <= ibm.size(); k += 16)
    {
        QMatrix4x4 m(ibm.data() + k);
        inverseBind.push_back(m.transposed());   // (glTF is column-major, QMatrix4x4(float*) reads rows)
    }
    if (joints.size() > 32 || inverseBind.size() != joints.size()) return false;

    // the mesh
    boundsMin = QVector3D(1e9f, 1e9f, 1e9f);
    boundsMax = -boundsMin;
    for (const QJsonValue& pv : g["meshes"].toArray()[0].toObject()["primitives"].toArray())
    {
        QJsonObject p = pv.toObject(), at = p["attributes"].toObject();
        PrimData d;
        int c = 0;
        d.pos = accessor(at["POSITION"].toInt(), c);
        d.uv = accessor(at["TEXCOORD_0"].toInt(), c);
        d.col = accessor(at["COLOR_0"].toInt(), c);
        if (c == 3)   // RGB: add alpha 1
        {
            std::vector<float> rgba;
            for (size_t i = 0; i + 3 <= d.col.size(); i += 3) { rgba.insert(rgba.end(), {d.col[i], d.col[i + 1], d.col[i + 2], 1.f}); }
            d.col = rgba;
        }
        d.joint = accessor(at["JOINTS_0"].toInt(), c);
        d.weight = accessor(at["WEIGHTS_0"].toInt(), c);
        std::vector<float> idx = accessor(p["indices"].toInt(), c);
        for (float x : idx) d.idx.push_back((unsigned short)x);
        d.material = p["material"].toInt(-1);
        const size_t n = d.pos.size() / 3;
        if (d.uv.size() != n * 2 || d.col.size() != n * 4 || d.joint.size() != n * 4 || d.weight.size() != n * 4) return false;
        for (size_t i = 0; i < n; i++)
        {
            QVector3D q(d.pos[i * 3], d.pos[i * 3 + 1], d.pos[i * 3 + 2]);
            boundsMin = QVector3D(std::min(boundsMin.x(), q.x()), std::min(boundsMin.y(), q.y()), std::min(boundsMin.z(), q.z()));
            boundsMax = QVector3D(std::max(boundsMax.x(), q.x()), std::max(boundsMax.y(), q.y()), std::max(boundsMax.z(), q.z()));
        }
        primData.push_back(std::move(d));
    }
    makeNormals();
    // the glowing band's middle in the bind pose and the bone it rides on (its light follows it)
    {
        QVector3D sum;
        int count = 0;
        std::unordered_map<int, int> votes;
        for (const PrimData& d : primData)
        {
            if (d.material < 0 || d.material >= int(materials.size()) || !materials[d.material].glowBand) continue;
            for (size_t i = 0; i * 2 < d.uv.size(); i++)
            {
                const float u = d.uv[i * 2] - std::floor(d.uv[i * 2]), v = d.uv[i * 2 + 1] - std::floor(d.uv[i * 2 + 1]);
                if (u < GlowRect[0] || u > GlowRect[2] || v < GlowRect[1] || v > GlowRect[3]) continue;
                const int j = int(d.joint[i * 4]);   // (only the tail's: other parts use that texture area too)
                if (j < 0 || j >= int(joints.size()) || nodeNames[joints[j]] != "tail") continue;
                sum += QVector3D(d.pos[i * 3], d.pos[i * 3 + 1], d.pos[i * 3 + 2]);
                count++;
                votes[int(d.joint[i * 4])]++;
            }
        }
        // the ear tip's middle the same way (head-bone vertices of bq_head in its area)
        QVector3D esum;
        int ecount = 0;
        for (const PrimData& d : primData)
        {
            if (d.material < 0 || d.material >= int(materials.size()) || !materials[d.material].glowTip) continue;
            for (size_t i = 0; i * 2 < d.uv.size(); i++)
            {
                const float u = d.uv[i * 2] - std::floor(d.uv[i * 2]), v = d.uv[i * 2 + 1] - std::floor(d.uv[i * 2 + 1]);
                if (u < GlowRect2[0] || u > GlowRect2[2] || v < GlowRect2[1] || v > GlowRect2[3]) continue;
                const int j = int(d.joint[i * 4]);
                if (j < 0 || j >= int(joints.size()) || nodeNames[joints[j]] != "head") continue;
                esum += QVector3D(d.pos[i * 3], d.pos[i * 3 + 1], d.pos[i * 3 + 2]);
                ecount++;
                earJoint = j;
            }
        }
        if (ecount) earBind = esum / float(ecount);
        if (count)
        {
            glowBind = sum / float(count);
            glowJoint = std::max_element(votes.begin(), votes.end(), [](auto& a, auto& b) { return a.second < b.second; })->first;
        }
    }

    // the animation (the title screen's: about a minute)
    QJsonArray anims = g["animations"].toArray();
    if (!anims.isEmpty())
    {
        QJsonObject a = anims[0].toObject();
        QJsonArray samplers = a["samplers"].toArray();
        for (const QJsonValue& cv : a["channels"].toArray())
        {
            QJsonObject ch = cv.toObject(), tg = ch["target"].toObject();
            QString path = tg["path"].toString();
            if (path != "rotation" && path != "translation") continue;
            QJsonObject s = samplers[ch["sampler"].toInt()].toObject();
            Channel c;
            c.node = tg["node"].toInt();
            c.rotation = path == "rotation";
            int k = 0;
            c.times = accessor(s["input"].toInt(), k);
            c.values = accessor(s["output"].toInt(), k);
            if (!c.times.empty()) length = std::max(length, c.times.back());
            channels.push_back(std::move(c));
        }
    }
    global.resize(nodes.size());
    return !primData.empty();
}

// Smooth normals (the model has none; user, 2026-11-25: lit face by face he looked like cut glass):
// each triangle's normal, weighted by its area, added to every vertex at the same place (across all
// pieces, so seams between materials don't show), then normalised. Positions are in the bind pose,
// which the vertex shader skins like the positions.
void KyuremView::makeNormals()
{
    auto key = [](const float* v) {
        auto q = [](float x) { return (long long)std::lround(x * 64.f) & 0x1FFFFF; };
        return (q(v[0]) << 42) | (q(v[1]) << 21) | q(v[2]);
    };
    std::unordered_map<long long, QVector3D> sum;
    for (const PrimData& d : primData)
        for (size_t t = 0; t + 3 <= d.idx.size(); t += 3)
        {
            const float* a = &d.pos[d.idx[t] * 3];
            const float* b = &d.pos[d.idx[t + 1] * 3];
            const float* c = &d.pos[d.idx[t + 2] * 3];
            QVector3D n = QVector3D::crossProduct(QVector3D(b[0] - a[0], b[1] - a[1], b[2] - a[2]),
                                                  QVector3D(c[0] - a[0], c[1] - a[1], c[2] - a[2]));
            for (const float* v : {a, b, c}) sum[key(v)] += n;
        }
    for (PrimData& d : primData)
    {
        d.normal.resize(d.pos.size());
        for (size_t i = 0; i * 3 < d.pos.size(); i++)
        {
            QVector3D n = sum[key(&d.pos[i * 3])].normalized();
            d.normal[i * 3] = n.x(); d.normal[i * 3 + 1] = n.y(); d.normal[i * 3 + 2] = n.z();
        }
    }
}

// every animated node at time t, smoothed: the average of four poses a frame (1/60 s) apart. The
// title animation shakes his whole body up and down about 2 units every frame (a 4-frame cycle:
// +1.7, +2, -1.7, -2; on the DS a trembling, drawn large and sharp it looks like jumping), and an
// average over exactly 4 frames cancels it while keeping his real movements (user, 2026-11-25).
void KyuremView::sample(float t)
{
    const float dt = 1.f / 60.f;
    std::vector<QVector3D> tsum(rest.size());
    std::vector<QQuaternion> rfirst(rest.size());
    std::vector<QVector4D> rsum(rest.size());
    for (int k = 0; k < 4; k++)
    {
        float tk = t + (k - 1.5f) * dt;
        if (tk < 0) tk += length;
        if (tk > length) tk -= length;
        sampleRaw(tk);
        for (size_t n = 0; n < nodes.size(); n++)
        {
            tsum[n] += nodes[n].t;
            QQuaternion q = nodes[n].r;
            if (k == 0) rfirst[n] = q;
            else if (QQuaternion::dotProduct(q, rfirst[n]) < 0) q = -q;   // (the same half of the sphere)
            rsum[n] += q.toVector4D();
        }
    }
    for (size_t n = 0; n < nodes.size(); n++)
    {
        nodes[n].t = tsum[n] / 4.f;
        nodes[n].r = QQuaternion(rsum[n]).normalized();
    }
}

// the roar's pose at t (clamped to its length), smoothed like the title animation; rotations
// only (its translations place him in the cutscene's world; the title's stay)
void KyuremView::sampleRoar(float t)
{
    const float dt = 1.f / 60.f;
    std::vector<QQuaternion> rfirst(rest.size());
    std::vector<QVector4D> rsum(rest.size());
    const std::vector<Node> keep = nodes;
    for (int k = 0; k < 4; k++)
    {
        nodes = keep;
        applyChannels(std::clamp(t + (k - 1.5f) * dt, 0.f, roarLength), roarChannels, true);
        for (size_t n = 0; n < nodes.size(); n++)
        {
            QQuaternion q = nodes[n].r;
            if (k == 0) rfirst[n] = q;
            else if (QQuaternion::dotProduct(q, rfirst[n]) < 0) q = -q;
            rsum[n] += q.toVector4D();
        }
    }
    for (size_t n = 0; n < nodes.size(); n++) nodes[n].r = QQuaternion(rsum[n]).normalized();
}

// The chamber: materials kept by name (the floor, its edge patches, the rocks with their ice
// spikes); of the rocks, pieces whose lowest point is well off the floor are the ceiling's
// stalactites and go. Map units: him at tile (15, 16) of the 32 x 32 map = (-8, 8), the floor at 0;
// the map is placed so that spot is under his feet (the model's origin), at the same scale (a
// tile = 16 units; he's ~59 tall, as tall as the room's big ice spikes).
bool KyuremView::loadChasm()
{
    static const char* const Keep[] = {"d0yuka_001", "in51_yuka2", "in51_futi", "in51_rock"};
    const QVector3D spot(-8.f, 0.f, 8.f);
    QFile f(dir + "/chasm.gltf");
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray envJson = f.readAll();
    QJsonObject g = QJsonDocument::fromJson(envJson).object();
    QFile b(dir + "/" + g["buffers"].toArray()[0].toObject()["uri"].toString());
    if (g.isEmpty() || !b.open(QIODevice::ReadOnly) || g["meshes"].toArray().isEmpty()) return false;
    const QByteArray keepJson = json, keepBin = bin;
    json = envJson;
    bin = b.readAll();
    QJsonArray texs = g["textures"].toArray(), imgs = g["images"].toArray(), mats = g["materials"].toArray();
    std::vector<int> imageOf(imgs.size(), -1);
    for (const QJsonValue& pv : g["meshes"].toArray()[0].toObject()["primitives"].toArray())
    {
        QJsonObject p = pv.toObject(), at = p["attributes"].toObject();
        QJsonObject m = mats[p["material"].toInt()].toObject();
        const QString name = m["name"].toString();
        if (std::none_of(std::begin(Keep), std::end(Keep), [&](const char* k) { return name == k; })) continue;
        const int ti = m["pbrMetallicRoughness"].toObject()["baseColorTexture"].toObject()["index"].toInt(-1);
        const int src = ti >= 0 ? texs[ti].toObject()["source"].toInt() : -1;
        if (src < 0) continue;
        EnvData d;
        int c = 0;
        std::vector<float> pos = accessor(at["POSITION"].toInt(), c);
        std::vector<float> uv = accessor(at["TEXCOORD_0"].toInt(), c);
        std::vector<float> col = at.contains("COLOR_0") ? accessor(at["COLOR_0"].toInt(), c) : std::vector<float>();
        const int colComps = at.contains("COLOR_0") ? c : 0;
        std::vector<float> idx = accessor(p["indices"].toInt(), c);
        const size_t n = pos.size() / 3;
        // connected pieces (by shared places), each piece's lowest point
        std::vector<int> parent(n);
        for (size_t i = 0; i < n; i++) parent[i] = int(i);
        std::function<int(int)> root = [&](int i) { while (parent[i] != i) i = parent[i] = parent[parent[i]]; return i; };
        std::unordered_map<long long, int> at3;
        auto key = [&](size_t i) { auto q = [](float x) { return (long long)std::lround(x * 4.f) & 0x1FFFFF; };
                                   return (q(pos[i * 3]) << 42) | (q(pos[i * 3 + 1]) << 21) | q(pos[i * 3 + 2]); };
        for (size_t i = 0; i < n; i++)
        {
            auto it = at3.find(key(i));
            if (it == at3.end()) at3[key(i)] = int(i);
            else parent[root(int(i))] = root(it->second);
        }
        for (size_t t = 0; t + 3 <= idx.size(); t += 3)
        {
            parent[root(int(idx[t + 1]))] = root(int(idx[t]));
            parent[root(int(idx[t + 2]))] = root(int(idx[t]));
        }
        std::unordered_map<int, float> lowest;
        for (size_t t = 0; t < idx.size(); t++)
        {
            const int v = int(idx[t]), r = root(v);
            auto it = lowest.find(r);
            if (it == lowest.end() || pos[v * 3 + 1] < it->second) lowest[r] = pos[v * 3 + 1];
        }
        for (size_t i = 0; i < n; i++)
        {
            d.pos.insert(d.pos.end(), {pos[i * 3] - spot.x(), pos[i * 3 + 1] - spot.y(), pos[i * 3 + 2] - spot.z()});
            d.uv.insert(d.uv.end(), {uv[i * 2], uv[i * 2 + 1]});
            if (colComps >= 3) d.col.insert(d.col.end(), {col[i * colComps], col[i * colComps + 1], col[i * colComps + 2], 1.f});
            else d.col.insert(d.col.end(), {1.f, 1.f, 1.f, 1.f});
        }
        for (size_t t = 0; t + 3 <= idx.size(); t += 3)
        {
            if (lowest[root(int(idx[t]))] > 12.f) continue;   // hanging from the ceiling
            for (int k = 0; k < 3; k++) d.idx.push_back((unsigned short)idx[t + k]);
        }
        if (d.idx.empty()) continue;
        if (imageOf[src] < 0)
        {
            imageOf[src] = int(envImages.size());
            envImages.push_back(QImage(dir + "/" + imgs[src].toObject()["uri"].toString()).convertToFormat(QImage::Format_RGBA8888));
        }
        d.image = imageOf[src];
        envData.push_back(std::move(d));
    }
    json = keepJson;
    bin = keepBin;
    return !envData.empty();
}

bool KyuremView::loadRoar()
{
    QFile f(dir + "/roar.gltf");
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray roarJson = f.readAll();
    QJsonObject g = QJsonDocument::fromJson(roarJson).object();
    QFile b(dir + "/" + g["buffers"].toArray()[0].toObject()["uri"].toString());
    if (g.isEmpty() || !b.open(QIODevice::ReadOnly)) return false;
    // (accessor() reads the model's own file: lend it the roar's for this)
    const QByteArray keepJson = json, keepBin = bin;
    json = roarJson;
    bin = b.readAll();
    QJsonArray roarNodes = g["nodes"].toArray();
    QJsonArray anims = g["animations"].toArray();
    if (!anims.isEmpty())
    {
        QJsonObject a = anims[0].toObject();
        QJsonArray samplers = a["samplers"].toArray();
        for (const QJsonValue& cv : a["channels"].toArray())
        {
            QJsonObject ch = cv.toObject(), tg = ch["target"].toObject();
            if (tg["path"].toString() != "rotation" || !tg.contains("node")) continue;
            const QString name = roarNodes[tg["node"].toInt()].toObject()["name"].toString();
            auto it = std::find(nodeNames.begin(), nodeNames.end(), name);
            if (it == nodeNames.end()) continue;   // (the cutscene's own bones: pipes)
            QJsonObject sm = samplers[ch["sampler"].toInt()].toObject();
            Channel c;
            c.node = int(it - nodeNames.begin());
            c.rotation = true;
            int k = 0;
            c.times = accessor(sm["input"].toInt(), k);
            c.values = accessor(sm["output"].toInt(), k);
            if (!c.times.empty()) roarLength = std::max(roarLength, c.times.back());
            roarChannels.push_back(std::move(c));
        }
    }
    json = keepJson;
    bin = keepBin;
    return !roarChannels.empty();
}

// every animated node at time t, as the data has it (linear between keys; rotations slerped)
void KyuremView::sampleRaw(float t)
{
    nodes = rest;
    applyChannels(t, channels, false);
}

void KyuremView::applyChannels(float t, const std::vector<Channel>& set, bool rotationsOnly)
{
    for (const Channel& c : set)
    {
        if (rotationsOnly && !c.rotation) continue;
        const size_t n = c.times.size();
        if (!n || c.node < 0 || c.node >= int(nodes.size())) continue;
        size_t i = std::upper_bound(c.times.begin(), c.times.end(), t) - c.times.begin();
        size_t i0 = i == 0 ? 0 : i - 1, i1 = std::min(i, n - 1);
        float f = (i1 == i0 || c.times[i1] <= c.times[i0]) ? 0.f : (t - c.times[i0]) / (c.times[i1] - c.times[i0]);
        if (c.rotation)
        {
            const float* a = &c.values[i0 * 4];
            const float* b = &c.values[i1 * 4];
            nodes[c.node].r = slerp(QQuaternion(a[3], a[0], a[1], a[2]), QQuaternion(b[3], b[0], b[1], b[2]), f);
        }
        else
        {
            const float* a = &c.values[i0 * 3];
            const float* b = &c.values[i1 * 3];
            nodes[c.node].t = QVector3D(a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f);
        }
    }
}

void KyuremView::globals(int node, const QMatrix4x4& parent)
{
    const Node& n = nodes[node];
    QMatrix4x4 m = parent;
    m.translate(n.t);
    m.rotate(n.r);
    m.scale(n.s);
    global[node] = m;
    for (int c : n.children) globals(c, m);
}

void KyuremView::startPick(float volume)
{
    if (picking) return;
    picking = true;
    pickInit = false;
    cried = false;
    cryVolume = volume;
    pickSignalled = false;
    pickClock.start();
    if (!ok) { pickSignalled = true; QTimer::singleShot(0, this, [this]() { emit pickDone(); }); }
}

void KyuremView::initializeGL()
{
    initializeOpenGLFunctions();
    QOpenGLContext* ctx = QOpenGLContext::currentContext();
    const bool es = ctx->isOpenGLES();
    const bool core = !es && ctx->format().profile() == QSurfaceFormat::CoreProfile;
    QByteArray vs, fs;
    if (es)
    {
        vs = QByteArray("#version 100\n") + VertexBody;
        fs = QByteArray("#version 100\nprecision mediump float;\n") + FragmentBody;
    }
    else if (core)
    {
        vs = QByteArray("#version 150\n#define attribute in\n#define varying out\n") + VertexBody;
        fs = QByteArray("#version 150\n#define varying in\n#define texture2D texture\nout vec4 fragColor;\n#define gl_FragColor fragColor\n") + FragmentBody;
    }
    else
    {
        vs = QByteArray("#version 120\n") + VertexBody;
        fs = QByteArray("#version 120\n") + FragmentBody;
    }
    program = new QOpenGLShaderProgram;
    program->addShaderFromSourceCode(QOpenGLShader::Vertex, vs);
    program->addShaderFromSourceCode(QOpenGLShader::Fragment, fs);
    program->bindAttributeLocation("aPos", 0);
    program->bindAttributeLocation("aUv", 1);
    program->bindAttributeLocation("aCol", 2);
    program->bindAttributeLocation("aJoint", 3);
    program->bindAttributeLocation("aWeight", 4);
    program->bindAttributeLocation("aNormal", 5);
    if (!program->link()) { qWarning("KyuremView: %s", qPrintable(program->log())); ok = false; return; }
    QByteArray bvs, bfs;
    if (es) { bvs = QByteArray("#version 100\n") + BackVertex; bfs = QByteArray("#version 100\nprecision mediump float;\n") + BackFragment; }
    else if (core)
    {
        bvs = QByteArray("#version 150\n#define attribute in\n#define varying out\n") + BackVertex;
        bfs = QByteArray("#version 150\n#define varying in\nout vec4 fragColor;\n#define gl_FragColor fragColor\n") + BackFragment;
    }
    else { bvs = QByteArray("#version 120\n") + BackVertex; bfs = QByteArray("#version 120\n") + BackFragment; }
    backProgram = new QOpenGLShaderProgram;
    backProgram->addShaderFromSourceCode(QOpenGLShader::Vertex, bvs);
    backProgram->addShaderFromSourceCode(QOpenGLShader::Fragment, bfs);
    backProgram->bindAttributeLocation("aPos", 0);
    if (!backProgram->link()) { qWarning("KyuremView backdrop: %s", qPrintable(backProgram->log())); delete backProgram; backProgram = nullptr; }
    {
        QByteArray fvs, ffs;
        if (es) { fvs = QByteArray("#version 100\n") + FxVertex; ffs = QByteArray("#version 100\nprecision mediump float;\n") + FxFragment; }
        else if (core)
        {
            fvs = QByteArray("#version 150\n#define attribute in\n#define varying out\n") + FxVertex;
            ffs = QByteArray("#version 150\n#define varying in\nout vec4 fragColor;\n#define gl_FragColor fragColor\n") + FxFragment;
        }
        else { fvs = QByteArray("#version 120\n") + FxVertex; ffs = QByteArray("#version 120\n") + FxFragment; }
        fxProgram = new QOpenGLShaderProgram;
        fxProgram->addShaderFromSourceCode(QOpenGLShader::Vertex, fvs);
        fxProgram->addShaderFromSourceCode(QOpenGLShader::Fragment, ffs);
        fxProgram->bindAttributeLocation("aCentre", 0);
        fxProgram->bindAttributeLocation("aCorner", 1);
        fxProgram->bindAttributeLocation("aColour", 2);
        fxProgram->bindAttributeLocation("aUv", 3);
        if (!fxProgram->link()) { qWarning("KyuremView fx: %s", qPrintable(fxProgram->log())); delete fxProgram; fxProgram = nullptr; }
    }
    if (!envData.empty())
    {
        QByteArray evs, efs;
        if (es) { evs = QByteArray("#version 100\n") + EnvVertex; efs = QByteArray("#version 100\nprecision mediump float;\n") + EnvFragment; }
        else if (core)
        {
            evs = QByteArray("#version 150\n#define attribute in\n#define varying out\n") + EnvVertex;
            efs = QByteArray("#version 150\n#define varying in\n#define texture2D texture\nout vec4 fragColor;\n#define gl_FragColor fragColor\n") + EnvFragment;
        }
        else { evs = QByteArray("#version 120\n") + EnvVertex; efs = QByteArray("#version 120\n") + EnvFragment; }
        envProgram = new QOpenGLShaderProgram;
        envProgram->addShaderFromSourceCode(QOpenGLShader::Vertex, evs);
        envProgram->addShaderFromSourceCode(QOpenGLShader::Fragment, efs);
        envProgram->bindAttributeLocation("aPos", 0);
        envProgram->bindAttributeLocation("aUv", 1);
        envProgram->bindAttributeLocation("aCol", 2);
        if (!envProgram->link()) { qWarning("KyuremView room: %s", qPrintable(envProgram->log())); delete envProgram; envProgram = nullptr; }
    }
    vao = new QOpenGLVertexArrayObject;
    vao->create();
    vao->bind();
    // the room's textures (sharp: the map's pixel art) and buffers
    envTextures.resize(envImages.size(), 0);
    if (!envImages.empty()) glGenTextures(int(envTextures.size()), envTextures.data());
    for (size_t i = 0; i < envImages.size(); i++)
    {
        const QImage& im = envImages[i];
        glBindTexture(GL_TEXTURE_2D, envTextures[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, im.width(), im.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, im.constBits());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    for (const EnvData& d : envData)
    {
        EnvPrim e;
        glGenBuffers(3, e.vbo);
        const std::vector<float>* src[3] = {&d.pos, &d.uv, &d.col};
        for (int k = 0; k < 3; k++)
        {
            glBindBuffer(GL_ARRAY_BUFFER, e.vbo[k]);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(src[k]->size() * sizeof(float)), src[k]->data(), GL_STATIC_DRAW);
        }
        glGenBuffers(1, &e.ibo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, e.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(d.idx.size() * sizeof(unsigned short)), d.idx.data(), GL_STATIC_DRAW);
        e.count = int(d.idx.size());
        e.image = d.image;
        envPrims.push_back(e);
    }
    glGenBuffers(1, &fxVbo);
    {
        const float quad[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
        glGenBuffers(1, &quadVbo);
        glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
    }
    // textures: smooth (the model is seen much larger than on a DS), repeating
    textures.resize(images.size(), 0);
    if (!images.empty()) glGenTextures(int(images.size()), textures.data());
    for (size_t i = 0; i < images.size(); i++)
    {
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        const QImage& im = images[i];
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, im.width(), im.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, im.constBits());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    for (const PrimData& d : primData)
    {
        Prim p;
        glGenBuffers(6, p.vbo);
        const std::vector<float>* src[6] = {&d.pos, &d.uv, &d.col, &d.joint, &d.weight, &d.normal};
        for (int k = 0; k < 6; k++)
        {
            glBindBuffer(GL_ARRAY_BUFFER, p.vbo[k]);
            glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(src[k]->size() * sizeof(float)), src[k]->data(), GL_STATIC_DRAW);
        }
        glGenBuffers(1, &p.ibo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(d.idx.size() * sizeof(unsigned short)), d.idx.data(), GL_STATIC_DRAW);
        p.count = int(d.idx.size());
        p.material = d.material;
        prims.push_back(p);
    }
    vao->release();
}


void KyuremView::paintGL()
{
    const int w = renderSize.width(), h = renderSize.height();   // the framebuffer object's size (adapt())
    glViewport(0, 0, w, h);
    // the state every frame starts from, set here, not assumed (user, 2026-11-25: he turned
    // see-through a moment after the screen came up): blending was found back on at the start of
    // later frames, with the effects' added-light mode, so his body was added onto the backdrop and
    // onto itself (every triangle behind showed through); and a clear only clears depth while
    // depth writes are on
    glDisable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ZERO);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    const QVector3D fog(0.03f, 0.06f, 0.11f);   // the night behind him (the backdrop's glow)
    glClearColor(fog.x(), fog.y(), fog.z(), 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!ok || !program || prims.empty()) return;

    const float t = clock.elapsed() / 1000.f;
    static const float testAnim = qEnvironmentVariableIsSet("IRON_KYUREM_ANIM_AT") ? qEnvironmentVariable("IRON_KYUREM_ANIM_AT").toFloat() : -1.f;   // (tests: hold one pose)
    sample(testAnim >= 0 ? testAnim : std::fmod(t, length));
    // during the pick: one smooth move from the pose he was in to the roar's final pose (head
    // thrown back, jaw wide). The cutscene's own frames snap between poses (camera cuts), which
    // looked choppy (user, 2026-11-25), so only its end pose is used: the body eases there over
    // ~1.1 s, the jaw opens a little later with the cry, then he holds it with a slow push back
    if (picking && !roarChannels.empty())
    {
        const float pt = pickClock.elapsed() / 1000.f;
        const std::vector<Node> title = nodes;
        sampleRoar(RoarPose);
        const float body = smooth((pt - 0.05f) / 0.7f);
        const float jaw = smooth((pt - 0.3f) / 0.3f);
        for (size_t n = 0; n < nodes.size(); n++)
            nodes[n].r = slerp(title[n].r, nodes[n].r, int(n) == jawNode ? jaw : body);
        if (headNode >= 0 && pt > 0.75f)   // the roar goes on: the head keeps pushing back
            nodes[headNode].r = nodes[headNode].r * QQuaternion::fromAxisAndAngle(1, 0, 0, -6.f * smooth((pt - 0.75f) / 1.0f));
    }
    for (int r : roots) globals(r, QMatrix4x4());
    std::vector<QMatrix4x4> jm(joints.size());
    for (size_t k = 0; k < joints.size(); k++) jm[k] = global[joints[k]] * inverseBind[k];

    // the camera (user, 2026-11-25: "show his face, then the back, his wings, both sides"): a full
    // orbit about every 50 s starting at his face, lingering a little there (the yaw's speed dips
    // at the front), rising and dipping, coming in and out; it pulls back over the first seconds.
    // It looks at a fixed point (his bones' middle over the whole animation, worked out once).
    // Upright windows step back so he still fits across.
    const QVector3D centre = aim;
    const float size = (boundsMax - boundsMin).length();
    const float aspect = h > 0 ? float(w) / h : 1.f;
    const float twoPi = 2 * float(M_PI);
    const float circled = stands ? 0.f : t, lap = circled / 50.f;
    float dist = size * (0.78f + 0.25f * smooth(circled / 9.f) + 0.08f * std::sin(lap * twoPi * 2.f))
               * (aspect < 1.f ? 1.f / std::max(0.45f, aspect) : 1.f);
    float yaw = twoPi * lap - 0.30f * std::sin(twoPi * lap);
    float pitch = 0.10f + 0.12f * std::sin(twoPi * lap * 1.5f + 0.6f);
    float flash = 0.f;
    QVector3D look = centre + QVector3D(0, size * 0.05f, 0);
    float pickU = 0.f;   // 0 orbiting -> 1 at his face
    if (picking)
    {
        // the pick (2.75 s): from wherever the orbit was, the camera swings round to a
        // three-quarter view of his face (the shorter way), comes down level with it and closes
        // in on his head, which sits on the right of a wide screen (the save cards fade out on the
        // left) or high up on an upright one; at 0.55 s he cries; at 2.2 s it goes white
        const float pt = pickClock.elapsed() / 1000.f;
        const QVector3D head = headNode >= 0 ? global[headNode].map(QVector3D(0, 0, 0)) : look;
        if (!pickInit)
        {
            pickInit = true;
            pickYaw0 = yaw;
            pickPitch0 = pitch;
            pickDist0 = dist;
            pickLook = look;
            pickLast = pt;
            // his face is toward yaw 0; stand 0.5 rad to whichever side is nearer
            auto wrap = [&](float a) { return a - twoPi * std::round(a / twoPi); };
            const float a = wrap(0.5f - yaw), b = wrap(-0.5f - yaw);
            pickYaw1 = yaw + (std::fabs(a) < std::fabs(b) ? a : b);
        }
        const float dt = std::clamp(pt - pickLast, 0.f, 0.1f);
        pickLast = pt;
        pickLook += (head - pickLook) * std::min(1.f, dt * 5.f);   // follows his head, smoothly
        pickU = smooth(pt / 0.9f);
        yaw = pickYaw0 + (pickYaw1 - pickYaw0) * pickU;
        pitch = pickPitch0 + (-0.04f - pickPitch0) * pickU;   // a little below: looking up at him
        dist = pickDist0 + (size * 0.38f - pickDist0) * pickU;
        look = pickLook;
        storm = roarChannels.empty() ? 0.f : smooth((pt - 0.3f) / 0.25f);   // with the jaw opening
        if (!cried && pt >= (roarChannels.empty() ? 0.55f : 0.3f))   // (with the roar: as his jaw opens)
        {
            cried = true;
            if (cry && cryVolume > 0.f) { cry->setVolume(cryVolume); cry->play(); }
        }
        const float end = roarChannels.empty() ? 2.75f : 2.4f;   // (the roar: held a moment, then white)
        flash = smooth((pt - (end - 0.55f)) / 0.5f);
        if (pt > end && !pickSignalled) { pickSignalled = true; QTimer::singleShot(0, this, [this]() { emit pickDone(); }); }
    }
    QVector3D eye = look + QVector3D(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)) * dist;
    // the roar shakes the screen (user, 2026-11-25: "really frightening"): a hard jolt as his jaw
    // opens, then a heavy rumble that eases off; the camera and where it looks jump together
    // (several fast waves of different speeds, so it never settles into a rhythm), and it rolls
    QVector3D up(0, 1, 0);
    if (picking && storm > 0.f)
    {
        const float pt = pickClock.elapsed() / 1000.f;
        const float hit = std::exp(-std::max(0.f, pt - 0.3f) * 6.f);           // the jolt
        const float amp = storm * (0.35f + 0.65f * hit) * dist * 0.055f;
        const QVector3D jolt(std::sin(pt * 53.f) + 0.6f * std::sin(pt * 97.f + 1.3f),
                             std::sin(pt * 61.f + 2.1f) + 0.6f * std::sin(pt * 83.f),
                             std::sin(pt * 47.f + 0.7f) + 0.5f * std::sin(pt * 109.f + 2.9f));
        eye += jolt * amp;
        look += jolt * amp * 0.7f;
        const float roll = storm * (0.3f + 0.7f * hit) * 0.05f * std::sin(pt * 41.f + 0.4f);
        const QVector3D fwd = (look - eye).normalized();
        const QVector3D side = QVector3D::crossProduct(fwd, up).normalized();
        up = (up * std::cos(roll) + side * std::sin(roll)).normalized();
    }
    QMatrix4x4 view, proj;
    view.lookAt(eye, look, up);
    proj.perspective(38.f, aspect, dist * 0.05f, dist * 6.f);
    // on the right of a wide screen (the save list is on the left; further right at his face);
    // upright: centred, his face raised above the cards during the pick
    {
        QMatrix4x4 shift;
        if (aspect > 1.05f) shift.translate(0.28f + 0.14f * pickU, 0.f, 0.f);
        else shift.translate(0.f, 0.30f * pickU, 0.f);
        proj = shift * proj;
    }

    if (backProgram)
    {
        vao->bind();
        backProgram->bind();
        backProgram->setUniformValue("uTime", t);
        backProgram->setUniformValue("uAspect", aspect);
        backProgram->setUniformValue("uFlash", flash);
        backProgram->setUniformValue("uDark", envProgram && !envPrims.empty() ? 1.f : 0.f);
        glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glDisableVertexAttribArray(0);
        backProgram->release();
        vao->release();
    }
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    if (envProgram && !envPrims.empty())   // the room under him
    {
        vao->bind();
        envProgram->bind();
        QMatrix4x4 lift;
        lift.translate(0.f, floorY, 0.f);
        envProgram->setUniformValue("uViewProj", proj * view * lift);
        envProgram->setUniformValue("uTex", 0);
        envProgram->setUniformValue("uReach", 230.f);
        envProgram->setUniformValue("uFogNear", dist * 0.8f);
        envProgram->setUniformValue("uFogFar", dist * 3.0f);
        envProgram->setUniformValue("uFlash", flash);
        envProgram->setUniformValue("uGlowPos", glowWorld - QVector3D(0.f, floorY, 0.f));   // (the room's space)
        envProgram->setUniformValue("uGlowLight", glowNow);
        glActiveTexture(GL_TEXTURE0);
        for (const EnvPrim& e : envPrims)
        {
            glBindTexture(GL_TEXTURE_2D, envTextures[e.image]);
            const int sizes[3] = {3, 2, 4};
            for (int k = 0; k < 3; k++)
            {
                glBindBuffer(GL_ARRAY_BUFFER, e.vbo[k]);
                glEnableVertexAttribArray(k);
                glVertexAttribPointer(k, sizes[k], GL_FLOAT, GL_FALSE, 0, nullptr);
            }
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, e.ibo);
            glDrawElements(GL_TRIANGLES, e.count, GL_UNSIGNED_SHORT, nullptr);
        }
        for (int k = 0; k < 3; k++) glDisableVertexAttribArray(k);
        envProgram->release();
        vao->release();
    }
    program->bind();
    program->setUniformValue("uViewProj", proj * view);
    program->setUniformValueArray("uJoints", jm.data(), int(jm.size()));
    program->setUniformValue("uTex", 0);
    program->setUniformValue("uFog", fog);
    program->setUniformValue("uFogNear", dist * 0.9f);
    program->setUniformValue("uFogFar", dist * 2.2f);
    program->setUniformValue("uFlash", flash);
    program->setUniformValue("uEye", eye);
    // the tail band (user, 2026-11-25: "parts of him glow"): a faint glow always, lighting up now
    // and then (a soft pulse every ~4 s), full during the roar
    const float cyc = std::fmod(t, 4.2f) - 1.0f;
    float glow = 0.35f + 0.65f * std::exp(-cyc * cyc * 3.5f);
    if (picking) glow = std::max(glow, storm);
    glowNow = glowJoint >= 0 ? glow : 0.f;
    if (glowJoint >= 0 && glowJoint < int(jm.size())) glowWorld = jm[glowJoint].map(glowBind);
    if (earJoint >= 0 && earJoint < int(jm.size())) earWorld = jm[earJoint].map(earBind);
    program->setUniformValue("uGlowPos", glowWorld);
    program->setUniformValue("uGlowPos2", earJoint >= 0 ? earWorld : QVector3D(0, -1e4f, 0));
    program->setUniformValue("uGlowLight", glowNow);

    program->setUniformValue("uTime", t);
    vao->bind();
    glActiveTexture(GL_TEXTURE0);
    for (const Prim& p : prims)
    {
        const Material* m = p.material >= 0 && p.material < int(materials.size()) ? &materials[p.material] : nullptr;
        if (m && m->image >= 0 && m->image < int(textures.size())) glBindTexture(GL_TEXTURE_2D, textures[m->image]);
        else continue;   // (an untextured helper piece)
        program->setUniformValue("uAlphaCut", m->mask ? 0.5f : -1.f);
        program->setUniformValue("uGlow", m->glowBand || m->glowTip ? glow : 0.f);
        const float* tr = m->glowBand ? GlowRect : NoRect;
        const float* er = m->glowTip ? GlowRect2 : NoRect;
        program->setUniformValue("uGlowRect", QVector4D(tr[0], tr[1], tr[2], tr[3]));
        program->setUniformValue("uGlowRect2", QVector4D(er[0], er[1], er[2], er[3]));
        const float* pr = m->glowBand ? GlowRect3 : NoRect;
        program->setUniformValue("uGlowRect3", QVector4D(pr[0], pr[1], pr[2], pr[3]));
        // the model's own culling: single-sided materials (his body, head, eyes) hide their back
        // faces as on the DS; double-sided ones (inner body, teeth) show both
        if (m->doubleSided) glDisable(GL_CULL_FACE);
        else { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW); }
        const int sizes[6] = {3, 2, 4, 4, 4, 3};
        for (int k = 0; k < 6; k++)
        {
            glBindBuffer(GL_ARRAY_BUFFER, p.vbo[k]);
            glEnableVertexAttribArray(k);
            glVertexAttribPointer(k, sizes[k], GL_FLOAT, GL_FALSE, 0, nullptr);
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ibo);
        glDrawElements(GL_TRIANGLES, p.count, GL_UNSIGNED_SHORT, nullptr);
    }
    for (int k = 0; k < 6; k++) glDisableVertexAttribArray(k);
    program->release();
    drawEffects(t, view, proj, size, flash);
    vao->release();
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
}

// --- effects: ice shards and sparks coming off him, lightning arcs between parts of him ---------

namespace
{
float frand(quint32& s) { s = s * 1664525u + 1013904223u; return (s >> 8) / 16777216.f; }
}

void KyuremView::drawEffects(float t, const QMatrix4x4& view, const QMatrix4x4& proj, float size, float flash)
{
    if (!fxProgram || joints.empty()) return;
    static const bool noFx = qEnvironmentVariableIsSet("IRON_KYUREM_NOFX");   // (tests: the model alone)
    if (noFx) return;
    const float dt = std::clamp(t - fxLast, 0.f, 0.1f);
    fxLast = t;
    // fewer particles when the device can't keep up (adapt(): fxLevel 1 = half, 2 = a quarter)
    const float fxRate = fxLevel == 0 ? 1.f : fxLevel == 1 ? 0.5f : 0.25f;
    // where they come from: his joints, the wings, tail and head more often
    auto jointPos = [&](int k) { return global[joints[size_t(k) % joints.size()]].map(QVector3D(0, 0, 0)); };
    auto pickJoint = [&]() {
        int k = int(frand(fxSeed) * (joints.size() + 6));
        if (k >= int(joints.size())) { static const int favourite[6] = {7, 17, 24, 10, 7, 17}; k = favourite[k - joints.size()]; }
        return k;
    };
    const float unit = size / 100.f;
    // spawn: ice shards ~26 a second, sparks ~14 a second
    fxIceDebt += dt * 26.f * fxRate;
    fxSparkDebt += dt * 14.f * fxRate;
    while (fxIceDebt >= 1.f && fx.size() < 1600)
    {
        fxIceDebt -= 1.f;
        Fx p;
        // they start a little way out from the joint, past his surface, and drift on outward
        // (user, 2026-11-25: shards fading in on top of his body piled up into what looked like a
        // see-through glass body)
        QVector3D dir = QVector3D(frand(fxSeed) - 0.5f, frand(fxSeed) * 0.8f - 0.1f, frand(fxSeed) - 0.5f).normalized();
        p.pos = jointPos(pickJoint()) + dir * unit * (11 + frand(fxSeed) * 6);
        p.vel = dir * unit * (6 + frand(fxSeed) * 10) + QVector3D(0, unit * 3, 0);
        p.life = p.maxLife = 1.6f + frand(fxSeed) * 1.8f;
        p.size = unit * (0.9f + frand(fxSeed) * 1.6f);
        p.spark = false;
        fx.push_back(p);
    }
    while (fxSparkDebt >= 1.f && fx.size() < 1600)
    {
        fxSparkDebt -= 1.f;
        Fx p;
        p.pos = jointPos(pickJoint());
        QVector3D dir(frand(fxSeed) - 0.5f, frand(fxSeed) - 0.5f, frand(fxSeed) - 0.5f);
        p.vel = dir.normalized() * unit * (18 + frand(fxSeed) * 25);
        p.life = p.maxLife = 0.25f + frand(fxSeed) * 0.35f;
        p.size = unit * (0.8f + frand(fxSeed) * 0.9f);
        p.spark = true;
        p.yellow = frand(fxSeed) < 0.45f;
        fx.push_back(p);
    }
    // the cold mist: ~9 puffs a second (filled at once the first time), on the floor near him
    auto spawnMist = [&](float age) {
        Mist m;
        const float ang = frand(fxSeed) * 6.2832f;
        const float r = frand(fxSeed) < 0.4f ? 8.f + frand(fxSeed) * 50.f : 40.f + frand(fxSeed) * 170.f;
        m.pos = QVector3D(std::cos(ang) * r, floorY + 1.f + frand(fxSeed) * 6.f, std::sin(ang) * r);
        QVector3D round = QVector3D::crossProduct(QVector3D(0, 1, 0), QVector3D(m.pos.x(), 0, m.pos.z()).normalized());
        m.vel = round * (3.f + frand(fxSeed) * 5.f) + QVector3D(frand(fxSeed) - 0.5f, 0.3f + frand(fxSeed) * 0.6f, frand(fxSeed) - 0.5f) * 3.f;
        m.maxLife = 5.f + frand(fxSeed) * 5.f;
        m.life = m.maxLife - age;
        m.size = 8.f + frand(fxSeed) * 12.f;
        m.pos += m.vel * age;
        mist.push_back(m);
    };
    if (!mistSeeded)
    {
        mistSeeded = true;
        for (int i = 0; i < int(60 * fxRate); i++) spawnMist(frand(fxSeed) * 5.f);
    }
    mistDebt += dt * 8.f * fxRate;
    while (mistDebt >= 1.f && mist.size() < size_t(100 * fxRate)) { mistDebt -= 1.f; spawnMist(0.f); }
    for (Mist& m : mist) { m.life -= dt; m.pos += m.vel * dt; }
    mist.erase(std::remove_if(mist.begin(), mist.end(), [](const Mist& m) { return m.life <= 0; }), mist.end());
    // small zaps crackling off him all the time (short bolts out from a joint)
    if (t >= fxNextZap)
    {
        fxNextZap = t + 0.12f + frand(fxSeed) * 0.3f;
        Arc a;
        a.from = a.to = pickJoint();
        a.outward = true;
        a.tip = QVector3D(frand(fxSeed) - 0.5f, frand(fxSeed) - 0.4f, frand(fxSeed) - 0.5f).normalized() * unit * (6 + frand(fxSeed) * 10);
        a.life = 0.07f + frand(fxSeed) * 0.1f;
        a.yellow = frand(fxSeed) < 0.5f;
        arcs.push_back(a);
    }
    // the roar's storm: a burst of sparks as it starts, a blizzard round him, lightning everywhere
    if (storm > 0.f)
    {
        if (!stormBurst)
        {
            stormBurst = true;
            for (int i = 0; i < 140 && fx.size() < 1600; i++)
            {
                Fx p;
                p.pos = jointPos(pickJoint());
                QVector3D dir(frand(fxSeed) - 0.5f, frand(fxSeed) - 0.3f, frand(fxSeed) - 0.5f);
                p.vel = dir.normalized() * unit * (35 + frand(fxSeed) * 45);
                p.life = p.maxLife = 0.35f + frand(fxSeed) * 0.45f;
                p.size = unit * (1.0f + frand(fxSeed) * 1.2f);
                p.spark = true;
                p.yellow = frand(fxSeed) < 0.5f;
                fx.push_back(p);
            }
        }
        // the blizzard: ice blown round him (a whirl about his middle, rising), fast and thick
        fxSnowDebt += dt * 260.f * storm * fxRate;
        while (fxSnowDebt >= 1.f && fx.size() < 1600)
        {
            fxSnowDebt -= 1.f;
            Fx p;
            const float ang = frand(fxSeed) * 6.2832f, r = unit * (12 + frand(fxSeed) * 55);
            p.pos = aim + QVector3D(std::cos(ang) * r, unit * (frand(fxSeed) * 70 - 30), std::sin(ang) * r);
            QVector3D out = QVector3D(p.pos.x() - aim.x(), 0, p.pos.z() - aim.z()).normalized();
            QVector3D round = QVector3D::crossProduct(QVector3D(0, 1, 0), out);
            p.vel = round * unit * (45 + frand(fxSeed) * 40) + out * unit * 12 + QVector3D(0, unit * (6 + frand(fxSeed) * 10), 0);
            p.life = p.maxLife = 0.6f + frand(fxSeed) * 0.7f;
            p.size = unit * (0.7f + frand(fxSeed) * 1.8f);
            p.snow = true;
            fx.push_back(p);
        }
        // lightning: arcs every few hundredths of a second, most of them out into the air
        if (t >= fxNextStormArc)
          for (int bolt = 0; bolt < 3; bolt++)   // (three at a time)
        {
            fxNextStormArc = t + (0.03f + frand(fxSeed) * 0.05f) / std::max(0.3f, storm);
            Arc a;
            a.from = pickJoint();
            a.outward = frand(fxSeed) < 0.65f;
            a.to = a.outward ? a.from : pickJoint();
            if (!a.outward && a.to == a.from) a.to = (a.from + 5) % int(joints.size());
            a.tip = QVector3D(frand(fxSeed) - 0.5f, frand(fxSeed) - 0.35f, frand(fxSeed) - 0.5f).normalized() * unit * (22 + frand(fxSeed) * 38);
            a.life = 0.12f + frand(fxSeed) * 0.2f;
            a.yellow = frand(fxSeed) < 0.5f;
            arcs.push_back(a);
        }
    }
    // lightning: every 0.7-2.2 s an arc between two joints, flickering for ~0.3 s
    if (t >= fxNextArc)
    {
        fxNextArc = t + 0.7f + frand(fxSeed) * 1.5f;
        Arc a;
        a.from = pickJoint();
        a.to = pickJoint();
        if (a.to == a.from) a.to = (a.from + 5) % int(joints.size());
        a.life = 0.22f + frand(fxSeed) * 0.18f;
        a.yellow = frand(fxSeed) < 0.5f;
        arcs.push_back(a);
    }
    // move them (shards drift and slow, sparks fly fast), drop the dead
    for (Fx& p : fx)
    {
        p.life -= dt;
        p.pos += p.vel * dt;
        p.vel *= p.spark ? (1.f - 2.5f * dt) : p.snow ? (1.f - 0.15f * dt) : (1.f - 0.6f * dt);
    }
    fx.erase(std::remove_if(fx.begin(), fx.end(), [](const Fx& p) { return p.life <= 0; }), fx.end());
    for (Arc& a : arcs) a.life -= dt;
    arcs.erase(std::remove_if(arcs.begin(), arcs.end(), [](const Arc& a) { return a.life <= 0; }), arcs.end());

    // build the quads: 6 vertices each, 11 floats a vertex (centre 3, corner 2, colour 4, uv 2)
    std::vector<float> v;
    v.reserve((fx.size() + arcs.size() * 12) * 66);
    auto vert = [&](const QVector3D& c, float cx, float cy, const QVector4D& col, float u, float w) {
        v.insert(v.end(), {c.x(), c.y(), c.z(), cx, cy, col.x(), col.y(), col.z(), col.w(), u, w});
    };
    auto billboard = [&](const QVector3D& c, float r, const QVector4D& col) {
        vert(c, -r, -r, col, -1, -1); vert(c, r, -r, col, 1, -1); vert(c, r, r, col, 1, 1);
        vert(c, -r, -r, col, -1, -1); vert(c, r, r, col, 1, 1); vert(c, -r, r, col, -1, 1);
    };
    const QVector3D eyePos = QVector3D(view.inverted().column(3));
    // the mist first (its own pass: normal blending, soft): pale ice-blue puffs that
    // fade in and out over their life and away from him
    for (const Mist& m : mist)
    {
        const float f = m.life / m.maxLife;
        const float a = std::min(1.f, (1 - f) * 4.f) * std::min(1.f, f * 3.f)
                      * (1.f - smooth((QVector2D(m.pos.x(), m.pos.z()).length() - 140.f) / 110.f));
        if (a <= 0.01f) continue;
        const float r = m.size * (0.8f + 0.4f * (1 - f));   // a wide flat bank, not a ball
        const QVector4D col(0.72f, 0.86f, 1.0f, a * 0.30f);
        const float rx = r * 2.6f, ry = r * 0.9f;
        vert(m.pos, -rx, -ry, col, -1, -1); vert(m.pos, rx, -ry, col, 1, -1); vert(m.pos, rx, ry, col, 1, 1);
        vert(m.pos, -rx, -ry, col, -1, -1); vert(m.pos, rx, ry, col, 1, 1); vert(m.pos, -rx, ry, col, -1, 1);
    }
    const size_t mistVerts = v.size() / 11;
    // a thin camera-facing ribbon from p0 to p1 (streaks: fast snow, flying sparks)
    auto streak = [&](const QVector3D& p0, const QVector3D& p1, float width, const QVector4D& col) {
        QVector3D across = QVector3D::crossProduct(p1 - p0, p0 - eyePos).normalized() * width;
        QVector3D A = p0 - across, B = p0 + across, C = p1 + across, D = p1 - across;
        vert(A, 0, 0, col, 0, -1); vert(B, 0, 0, col, 0, 1); vert(C, 0, 0, col, 0, 1);
        vert(A, 0, 0, col, 0, -1); vert(C, 0, 0, col, 0, 1); vert(D, 0, 0, col, 0, -1);
    };
    for (const Fx& p : fx)
    {
        float f = p.life / p.maxLife;   // 1 new -> 0 gone
        if (p.spark)
        {
            QVector4D col = p.yellow ? QVector4D(1.0f, 0.85f, 0.35f, f) : QVector4D(0.55f, 0.8f, 1.0f, f);
            billboard(p.pos, p.size * 0.8f, col);
        }
        else
        {
            if (p.snow)   // the blizzard: thin wind-blown streaks of white ice, in at once
            {
                float a = std::min(1.f, (1 - f) * 10.f) * std::min(1.f, f * 2.5f);
                streak(p.pos, p.pos - p.vel * 0.06f, p.size * 0.22f, QVector4D(0.85f, 0.95f, 1.0f, a * 0.85f));
                continue;
            }
            float a = std::min(1.f, (1 - f) * 3.f) * f;   // fades in (while it leaves him), then out
            billboard(p.pos, p.size * (0.7f + 0.3f * f), QVector4D(0.62f, 0.88f, 1.0f, a * 0.7f));
        }
    }
    // the tail band's halo: a wide soft blue glow round it and a brighter heart
    if (glowNow > 0.f)
    {
        // (drawn out in front of the tail's surface, toward the camera: from its middle the tail hid it)
        const QVector3D front = glowWorld + (eyePos - glowWorld).normalized() * 16.f;
        billboard(front, unit * 18.f, QVector4D(0.12f, 0.5f, 1.0f, 0.28f * glowNow));
        billboard(front, unit * 8.f, QVector4D(0.35f, 0.8f, 1.0f, 0.30f * glowNow));
        if (earJoint >= 0)   // the ear's, smaller
        {
            const QVector3D earFront = earWorld + (eyePos - earWorld).normalized() * 6.f;
            billboard(earFront, unit * 8.f, QVector4D(0.12f, 0.5f, 1.0f, 0.25f * glowNow));
        }
    }
    // arcs: a jagged line (redrawn every frame: it flickers) as a camera-facing ribbon
    const QVector3D eyeDir = QVector3D(view.inverted().column(3)).normalized();
    for (const Arc& a : arcs)
    {
        QVector3D p0 = jointPos(a.from), p1 = a.outward ? p0 + a.tip : jointPos(a.to);
        QVector3D axis = p1 - p0;
        float len = axis.length();
        if (len < 1e-3f) continue;
        QVector3D side = QVector3D::crossProduct(axis / len, QVector3D(0, 1, 0)).normalized();
        QVector3D up2 = QVector3D::crossProduct(axis / len, side).normalized();
        const int n = 10;
        std::vector<QVector3D> pts;
        for (int i = 0; i <= n; i++)
        {
            float s2 = float(i) / n, bend = std::sin(s2 * float(M_PI));
            QVector3D jag = (side * (frand(fxSeed) - 0.5f) + up2 * (frand(fxSeed) - 0.5f)) * len * 0.22f * bend;
            pts.push_back(p0 + axis * s2 + jag);
        }
        QVector4D col = a.yellow ? QVector4D(1.0f, 0.9f, 0.5f, 0.95f) : QVector4D(0.6f, 0.85f, 1.0f, 0.95f);
        for (int i = 0; i < n; i++)
        {
            QVector3D d = pts[i + 1] - pts[i];
            QVector3D across = QVector3D::crossProduct(d, eyeDir).normalized() * unit * (a.outward ? 0.8f * (1.f - 0.7f * float(i) / n) : 0.8f);   // (outward ones taper)
            QVector3D A = pts[i] - across, B = pts[i] + across, C = pts[i + 1] + across, D = pts[i + 1] - across;
            vert(A, 0, 0, col, 0, -1); vert(B, 0, 0, col, 0, 1); vert(C, 0, 0, col, 0, 1);
            vert(A, 0, 0, col, 0, -1); vert(C, 0, 0, col, 0, 1); vert(D, 0, 0, col, 0, -1);
            if (storm > 0.f)   // the roar's bolts glow: a wide faint ribbon under each
            {
                const QVector4D glow(col.x(), col.y(), col.z(), 0.22f);
                QVector3D wide = across * 4.f;
                A = pts[i] - wide; B = pts[i] + wide; C = pts[i + 1] + wide; D = pts[i + 1] - wide;
                vert(A, 0, 0, glow, 0, -1); vert(B, 0, 0, glow, 0, 1); vert(C, 0, 0, glow, 0, 1);
                vert(A, 0, 0, glow, 0, -1); vert(C, 0, 0, glow, 0, 1); vert(D, 0, 0, glow, 0, -1);
            }
        }
    }
    if (v.empty()) return;
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);   // added light
    glDepthMask(GL_FALSE);
    fxProgram->bind();
    fxProgram->setUniformValue("uView", view);
    fxProgram->setUniformValue("uProj", proj);
    fxProgram->setUniformValue("uFlash", flash);
    glBindBuffer(GL_ARRAY_BUFFER, fxVbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STREAM_DRAW);
    const int stride = 11 * sizeof(float);
    const int comps[4] = {3, 2, 4, 2}, offs[4] = {0, 3, 5, 9};
    for (int i = 0; i < 4; i++)
    {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, comps[i], GL_FLOAT, GL_FALSE, stride, (void*)(intptr_t(offs[i]) * sizeof(float)));
    }
    if (mistVerts)   // the mist: see-through pale ice-blue, soft
    {
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        fxProgram->setUniformValue("uSoft", 1.f);
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(mistVerts));
        glBlendFunc(GL_ONE, GL_ONE);
    }
    fxProgram->setUniformValue("uSoft", 0.f);
    glDrawArrays(GL_TRIANGLES, GLint(mistVerts), GLsizei(v.size() / 11 - mistVerts));
    for (int i = 0; i < 4; i++) glDisableVertexAttribArray(i);
    fxProgram->release();
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_ONE, GL_ZERO);
    glDisable(GL_BLEND);
}

namespace Kyurem
{
bool Available(const QString& dir) { return KyuremView::Available(dir); }
QObject* Create(const QString& dir, QWidget* screen)
{
    return Create(dir, screen, [screen]() { screen->update(); });
}
QObject* Create(const QString& dir, QObject* parent, std::function<void()> drew)
{
    auto* k = new KyuremView(dir, parent);
    QObject::connect(k, &KyuremView::frameReady, parent, std::move(drew));
    return k;
}
bool Works(QObject* view) { return static_cast<KyuremView*>(view)->works(); }
QImage Frame(QObject* view) { return static_cast<KyuremView*>(view)->frame(); }
void SetSize(QObject* view, QSize pixels) { static_cast<KyuremView*>(view)->setSize(pixels); }
void Stand(QObject* view) { static_cast<KyuremView*>(view)->stand(); }
void Paint(QObject* view, QPainter& p, const QRectF& target)
{
    const QImage& im = static_cast<KyuremView*>(view)->frame();
    if (im.isNull()) { p.fillRect(target, QColor(8, 15, 28)); return; }
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(target, im);
    p.restore();
}
namespace
{
std::mutex g_stillLock;   // (made on the GUI thread; a recording paints the setup page on the emulator's)
QImage g_still;
}
QImage Still()
{
    const std::lock_guard<std::mutex> lock(g_stillLock);
    return g_still;
}
void StartPick(QObject* view, std::function<void()> done, float cryVolume, bool keepStill)
{
    auto* k = static_cast<KyuremView*>(view);
    const QImage& now = k->frame();
    if (keepStill && !now.isNull())
    {
        const QImage still = now.width() > 1280 ? now.scaledToWidth(1280, Qt::SmoothTransformation) : now.copy();
        const std::lock_guard<std::mutex> lock(g_stillLock);
        g_still = still;
    }
    QObject::connect(k, &KyuremView::pickDone, k, [done]() { done(); }, Qt::SingleShotConnection);
    k->startPick(cryVolume);
}
}

#include "KyuremView.moc"
