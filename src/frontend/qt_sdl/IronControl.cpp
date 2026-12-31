/*
    Duotone remote control for tests (see IronControl.h). GPL-3.0, like melonDS.
*/
#include <condition_variable>
#include <deque>
#include <thread>
#include "IronControl.h"
#include "IronFx.h"
#include "IronLeave.h"
#include "WatchedFiles.h"
#include "MenuTownMap.h"
#include <QJsonArray>
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QHash>
#include <QSet>
#include <QKeySequence>
#include <QMenuBar>
#include <QDropEvent>
#include <QMessageBox>
#include <QMimeData>
#include <QUrl>
#include <QMouseEvent>
namespace melonDS { extern u32 IronWatchAddr; extern u32 IronWatchHits[16][27]; extern u32 IronWatchCount; }

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QImage>
#include <QTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <QJsonObject>
#include <QPainter>

#include "EmuInstance.h"
#include "EmuThread.h"
#include "IRONRUNS_reader.h"   // (run_find's LootKind)
#include "TextAudit.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "Wardrobe.h"
#include "WindowDevice.h"
#include "MenuScreens.h"
#include "ReportPage.h"
#include "SaveFile.h"
#include "SaveSelect.h"
#include "Screen.h"
#include "Window.h"
#include "PanelStyle.h"
#ifdef OGLRENDERER_ENABLED
#include "OpenGLSupport.h"
#include "GPU3D_OpenGL.h"
#endif
#include "IronDebug.h"
#include "CrashNow.h"
#include "DuoReport.h"
#include "main.h"
#include "IronStickGame.h"
#include "IronEngine.h"
#include "GameData.h"
#include "duo_engine.h"
#include "NDS.h"
#include "GPU.h"

#ifdef _WIN32
// Windows: Winsock (ws2_32, linked by melonDS's own net code); a socket is a SOCKET there, closed
// with closesocket, and Winsock must be started once per process (WSAStartup)
#include <winsock2.h>
#include <ws2tcpip.h>
using IronSocket = SOCKET;
static bool ironSocketValid(IronSocket s) { return s != INVALID_SOCKET; }
static void ironCloseSocket(IronSocket s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>
using IronSocket = int;
static bool ironSocketValid(IronSocket s) { return s >= 0; }
static void ironCloseSocket(IronSocket s) { close(s); }
#endif

using namespace melonDS;

#include <QFontMetricsF>
#include <QPaintEngine>
#include <QPainterPath>
#include <QPaintDevice>
#include <QTextItem>

// ---- ui_audit (tests, 2026-12-03): every piece of text the overlays draw, where and how big ------
// A paint device that draws nothing and writes down each text item: its rect in window units (cut
// by the painter's clip; nothing for a fully clipped or invisible one) and its size in window
// pixels (the font's pixel size x the painter's scale). tools/debug/phone_ui.py checks a phone's
// pages with it: every text inside the safe rect (TouchControls::ContentArea), none too small.
namespace
{
class AuditEngine : public QPaintEngine
{
public:
    AuditEngine() : QPaintEngine(QPaintEngine::AllFeatures) {}
    QJsonArray texts;
    bool begin(QPaintDevice*) override { return true; }
    bool end() override { return true; }
    void updateState(const QPaintEngineState&) override {}
    void drawPixmap(const QRectF&, const QPixmap&, const QRectF&) override {}
    void drawImage(const QRectF&, const QImage&, const QRectF&, Qt::ImageConversionFlags) override {}
    void drawTiledPixmap(const QRectF&, const QPixmap&, const QPointF&) override {}
    void drawPath(const QPainterPath&) override {}
    void drawPolygon(const QPointF*, int, PolygonDrawMode) override {}
    void drawPolygon(const QPoint*, int, PolygonDrawMode) override {}
    void drawRects(const QRectF*, int) override {}
    void drawRects(const QRect*, int) override {}
    void drawLines(const QLineF*, int) override {}
    void drawLines(const QLine*, int) override {}
    void drawEllipse(const QRectF&) override {}
    void drawPoints(const QPointF*, int) override {}
    void drawTextItem(const QPointF& at, const QTextItem& ti) override
    {
        QPainter* p = painter();
        const QString s = ti.text();
        if (!p || s.trimmed().isEmpty() || p->opacity() <= 0.02 || p->pen().color().alpha() < 8) return;
        const QFont f = ti.font();
        const QFontMetricsF fm(f);
        QRectF r(at.x(), at.y() - fm.ascent(), fm.horizontalAdvance(s), fm.ascent() + fm.descent());
        if (p->hasClipping())
        {
            r = r.intersected(p->clipBoundingRect());
            if (r.isEmpty()) return;
        }
        const QTransform& t = p->worldTransform();
        const qreal scale = std::sqrt(std::fabs(t.determinant()));
        r = t.mapRect(r);
        const qreal px = (f.pixelSize() > 0 ? f.pixelSize() : f.pointSizeF() * 96.0 / 72.0) * (scale > 0 ? scale : 1);
        texts.append(QJsonObject{{"t", s.left(60)}, {"r", QJsonArray{r.x(), r.y(), r.width(), r.height()}}, {"px", px}});
    }
    Type type() const override { return QPaintEngine::User; }
};
class AuditDevice : public QPaintDevice
{
public:
    AuditDevice(int w, int h, qreal dpr) : w(w), h(h), dpr(dpr) {}
    mutable AuditEngine engine;
    QPaintEngine* paintEngine() const override { return &engine; }
protected:
    int metric(PaintDeviceMetric m) const override
    {
        switch (m)
        {
        case PdmWidth: return w;
        case PdmHeight: return h;
        case PdmWidthMM: return w * 254 / 960;
        case PdmHeightMM: return h * 254 / 960;
        case PdmNumColors: return 0;
        case PdmDepth: return 32;
        case PdmDpiX: case PdmDpiY: case PdmPhysicalDpiX: case PdmPhysicalDpiY: return 96;
        case PdmDevicePixelRatio: return int(dpr);
        case PdmDevicePixelRatioScaled: return int(dpr * devicePixelRatioFScale());
        case PdmDevicePixelRatioF_EncodedA: case PdmDevicePixelRatioF_EncodedB: return encodeMetricF(m, dpr);
        default: return QPaintDevice::metric(m);
        }
    }
private:
    int w, h;
    qreal dpr;
};

}

namespace IronControl
{
namespace
{
// one command from the socket, answered by the emulator thread
struct Request
{
    QJsonObject cmd;
    std::promise<std::string> reply;
};

// a command still running on the emulator thread (press, walk, wait, until...)
struct Op
{
    std::shared_ptr<Request> req;
    u32 mask = 0;          // DS buttons held (bit set = held)
    int frames = 0;        // frames left (-1: until released / until the condition)
    bool touch = false;
    int tx = 0, ty = 0;
    QString until;         // "battle", "map", "not battle", "free", "change", "menu", "message", "input", "at"
    // until (2026-12-01): the condition must hold `settle` frames; "change" compares with `first`
    int settle = 1, calm = 0;
    std::string first;
    int atZone = -1, atX = 0, atZ = 0;
    bool turbo = false;    // the emulator at full speed (silent) while this runs
    // "go" (walk a path, steering by the player's tile every frame) / "pace" (back and forth until a battle)
    QString kind;          // "go", "pace" ("" = the others)
    std::vector<std::pair<int, int>> path;
    int idx = 0, stuck = 0, lastX = 0, lastZ = 0, lastZone = -1, offField = 0, after = -1, paceK = 0, paceBlocked = 0;
    bool seen = false;     // a first position was read
    u32 pushMask = 0, runMask = 0, paceDir[2] = {0, 0};
    QJsonObject result;    // go / pace: the answer once settled
};

struct Port
{
    bool started = false;
    std::mutex mutex;
    std::deque<std::shared_ptr<Request>> queue;
    std::vector<Op> ops;
    u32 holdMask = 0;      // "hold" (until "release")
    int turboOps = 0;      // running ops that asked for turbo
    bool turboPrev = false;
};

std::map<int, Port> g_ports;
std::mutex g_portsMutex;

std::string answer(QJsonObject o)
{
    if (!o.contains("ok")) o["ok"] = true;
    return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString();
}

// The `virtual_pad` command's controller (SDL's virtual joystick; one per app): the app reads it in
// inputProcess like any other, whatever real ones are plugged in. False: SDL_GetError says why.
bool virtualPad(EmuInstance* inst, const QJsonObject& c)
{
    static SDL_Joystick* pad = nullptr;
    if (c["attach"].toBool())
    {
        SDL_VirtualJoystickDesc desc{};
        desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        // (known: false: a joystick that is no GameController to SDL, so read by its own numbers)
        desc.type = c["known"].toBool(true) ? SDL_JOYSTICK_TYPE_GAMECONTROLLER : SDL_JOYSTICK_TYPE_FLIGHT_STICK;
        desc.naxes = SDL_CONTROLLER_AXIS_MAX;
        desc.nbuttons = Uint16(c["buttons"].toInt(SDL_CONTROLLER_BUTTON_MAX));
        desc.vendor_id = Uint16(c["vendor"].toInt());
        desc.product_id = Uint16(c["product"].toInt());
        static std::string name;
        name = c["name"].toString("Virtual Controller").toStdString();
        desc.name = name.c_str();
        const int index = pad ? -1 : SDL_JoystickAttachVirtualEx(&desc);
        if (!pad && index < 0) return false;
        if (index >= 0 && c.contains("mapping"))   // (SDL's description of it, for a controller with its inputs in other places: "dpup:-a1,...")
        {
            char guid[33];
            SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(index), guid, sizeof(guid));
            if (SDL_GameControllerAddMapping((std::string(guid) + "," + name + "," + c["mapping"].toString().toStdString()).c_str()) < 0) return false;
        }
        if (!pad) pad = SDL_JoystickOpen(index);
        if (!pad) return false;
        for (int axis : {SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT})
            SDL_JoystickSetVirtualAxis(pad, axis, SDL_JOYSTICK_AXIS_MIN);   // (let go: a raw trigger rests at its lowest)
        if (index >= 0) inst->setJoystick(index);
        return true;
    }
    if (!pad)
    {
        SDL_SetError("not attached");
        return false;
    }
    if (c["detach"].toBool())
    {
        const SDL_JoystickID id = SDL_JoystickInstanceID(pad);
        SDL_JoystickClose(pad);
        pad = nullptr;
        for (int i = 0; i < SDL_NumJoysticks(); i++)
            if (SDL_JoystickGetDeviceInstanceID(i) == id) return SDL_JoystickDetachVirtual(i) == 0;
        return true;
    }
    if (c.contains("button")) return SDL_JoystickSetVirtualButton(pad, c["button"].toInt(), c["down"].toBool(true)) == 0;
    return SDL_JoystickSetVirtualAxis(pad, c["axis"].toInt(), Sint16(c["value"].toInt())) == 0;
}

std::string failure(const QString& why)
{
    return answer(QJsonObject{{"ok", false}, {"error", why}});
}

u32 number(const QJsonValue& v)
{
    if (v.isString()) return u32(v.toString().toUInt(nullptr, 0));
    return u32(v.toDouble());
}

// DS key bits (active low in the mask): A B Select Start Right Left Up Down R L X Y
u32 buttons(const QJsonValue& v, QString& bad)
{
    static const std::map<QString, int> bits = {{"a", 0}, {"b", 1}, {"select", 2}, {"start", 3}, {"right", 4}, {"left", 5},
                                                {"up", 6}, {"down", 7}, {"r", 8}, {"l", 9}, {"x", 10}, {"y", 11}};
    u32 m = 0;
    QJsonArray list = v.isArray() ? v.toArray() : QJsonArray{v};
    for (const QJsonValue& b : list)
    {
        auto it = bits.find(b.toString().toLower());
        if (it == bits.end()) bad = b.toString();
        else m |= 1u << it->second;
    }
    return m;
}

// ---- moving and waiting without round trips (2026-12-01, tools/debug/walker.py, docs/DEBUGGING.md
// "Moving in tests"): the conditions `until` checks every frame, and the D-pad steering of "go"

// what "change" compares: the parts of the state a test acts on (the same keys as walker.signature)
std::string signature(const QJsonObject& st)
{
    static const char* keys[] = {"battle", "battle_loaded", "field", "panel", "message", "replacement", "bag_or_party_screen",
                                 "engine_ending", "zone", "x", "z", "dialogue", "chooser", "menu_rows"};
    QJsonArray a;
    for (const char* k : keys) a.append(st.value(k));
    return QJsonDocument(a).toJson(QJsonDocument::Compact).toStdString();
}

bool untilMet(const Op& op, const QJsonObject& st, NDS* nds)
{
    const bool battle = st["battle"].toBool(), field = st["field"].toBool();
    const bool free = field && !battle && !st["battle_loaded"].toBool() && st.contains("zone")
        && st["dialogue"].toString().isEmpty() && nds->GPU.GPU2D_A.MasterBrightness == 0 && nds->GPU.GPU2D_B.MasterBrightness == 0;
    const QString panel = st["panel"].toString();
    const bool menu = battle && (panel == "actions" || panel == "moves" || panel == "targets" || panel == "give_up" || panel == "use_next" || st["replacement"].toBool());
    const bool message = !st["message"].toString().isEmpty() || !st["dialogue"].toString().isEmpty();
    const QString& w = op.until;
    if (w == "battle") return battle;
    if (w == "map") return field && !battle;
    if (w == "not battle") return !battle;
    if (w == "free") return free;
    if (w == "menu") return menu || !battle;
    if (w == "message") return message;
    if (w == "input") return free || menu || message || st["engine_ending"].toBool();
    if (w == "change") return signature(st) != op.first;
    if (w == "at") return free && st["zone"].toInt(-1) == op.atZone && st["x"].toInt() == op.atX && st["z"].toInt() == op.atZ;
    return false;
}

bool knownUntil(const QString& w)
{
    for (const char* k : {"battle", "map", "not battle", "free", "menu", "message", "input", "change", "at"})
        if (w == k) return true;
    return false;
}

// DS key bit of the way from (0, 0) to (dx, dz): the longer axis first
u32 dirTo(int dx, int dz)
{
    if (dx != 0 && std::abs(dx) >= std::abs(dz)) return dx > 0 ? 1u << 4 : 1u << 5;   // right / left
    if (dz != 0) return dz > 0 ? 1u << 7 : 1u << 6;                                     // down / up
    return 0;
}

QJsonObject where(const AppShell::FieldInfo& f)
{
    QJsonObject o{{"x", f.x}, {"z", f.z}};
    if (f.zone >= 0) o["zone"] = f.zone;
    return o;
}

// One frame of "go": the keys to hold, or sets op.result when it's over. The player state's tile
// changes half way through a step, so each frame the player is looked for on the path from where
// they were seen last, and the D-pad points at the next path tile (off the path, e.g. one tile too
// far: back at the last one). A ledge's jump skips a tile: same direction, it just takes longer.
u32 stepGo(Op& op, const AppShell::FieldInfo& f)
{
    const int n = int(op.path.size());
    if (f.battle || f.loaded) { op.result = where(f); op.result["result"] = "battle"; return 0; }
    if (f.dialogue) { op.result = where(f); op.result["result"] = "event"; return 0; }
    const bool pushing = op.pushMask && op.idx >= n - 1;
    if (f.fading && !(pushing && op.seen))
    {
        // a fade the walk didn't ask for (a wild battle's flash, a script): wait, it isn't "stuck"
        if (++op.offField > 900) { op.result = where(f); op.result["result"] = "event"; }
        return 0;
    }
    if (pushing && op.seen && f.fading) { op.result = where(f); op.result["result"] = "warped"; return 0; }
    if (!f.field || f.zone < 0)
    {
        // a door's fade, or a scene that took the map away
        if (pushing && op.seen) { op.result = where(f); op.result["result"] = "warped"; return 0; }
        if (++op.offField > 60) { op.result = where(f); op.result["result"] = "event"; }
        return 0;
    }
    op.offField = 0;
    if (op.seen && (std::abs(f.x - op.lastX) + std::abs(f.z - op.lastZ) > 2 || (pushing && f.zone != op.lastZone)))
    {
        op.result = where(f);
        op.result["result"] = pushing ? "warped" : "moved";   // (moved: a script warped the player)
        return 0;
    }
    if (op.seen && f.x == op.lastX && f.z == op.lastZ) op.stuck++;
    else op.stuck = 0;
    op.seen = true;
    op.lastX = f.x; op.lastZ = f.z; op.lastZone = f.zone;
    for (int k = op.idx; k < n; k++)
        if (op.path[k].first == f.x && op.path[k].second == f.z) { op.idx = k; break; }
    const bool on = op.path[op.idx].first == f.x && op.path[op.idx].second == f.z;
    std::pair<int, int> next;
    u32 dir;
    if (on && op.idx == n - 1)
    {
        if (!op.pushMask)
        {
            op.result = where(f);
            op.result["result"] = "arrived";
            return 0;
        }
        next = {f.x + ((op.pushMask >> 4) & 1) - ((op.pushMask >> 5) & 1), f.z + ((op.pushMask >> 7) & 1) - ((op.pushMask >> 6) & 1)};
        dir = op.pushMask;
    }
    else
    {
        next = on ? op.path[op.idx + 1] : op.path[op.idx];
        dir = dirTo(next.first - f.x, next.second - f.z);
    }
    // a step takes 8 (running) / 16 frames, a turn a few, a ledge's jump ~20: 60 frames on one tile = stuck
    if (op.stuck > (pushing ? 120 : 60))
    {
        op.result = where(f);
        op.result["result"] = "blocked";
        op.result["next"] = QJsonArray{next.first, next.second};
        return 0;
    }
    return dir | op.runMask;
}

// One frame of "pace": back and forth (the two ways given) until a battle starts
u32 stepPace(Op& op, const AppShell::FieldInfo& f)
{
    if (f.battle || f.loaded) { op.result = where(f); op.result["result"] = "battle"; return 0; }
    if (f.dialogue) { op.result = where(f); op.result["result"] = "event"; return 0; }
    if (!f.field || f.zone < 0 || f.fading)
    {
        // a wild battle's start (its flash, then the map left before the battle code loads)
        if (++op.offField > 900) { op.result = where(f); op.result["result"] = "event"; }
        return 0;
    }
    op.offField = 0;
    if (op.seen && (f.x != op.lastX || f.z != op.lastZ)) { op.paceK ^= 1; op.stuck = 0; op.paceBlocked = 0; }
    else if (op.seen && ++op.stuck > 60) { op.paceK ^= 1; op.stuck = 0; if (++op.paceBlocked >= 2) { op.result = where(f); op.result["result"] = "blocked"; return 0; } }
    op.seen = true;
    op.lastX = f.x; op.lastZ = f.z;
    return op.paceDir[op.paceK] | op.runMask;
}

void serve(int instance, int port)
{
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        fprintf(stderr, "Duotone control: Winsock didn't start\n");
        return;
    }
#endif
    IronSocket srv = socket(AF_INET, SOCK_STREAM, 0);
    if (!ironSocketValid(srv)) { fprintf(stderr, "Duotone control: no socket\n"); return; }
#ifdef _WIN32
    // (Windows' SO_REUSEADDR lets another program take a port in use: exclusive instead)
    BOOL one = TRUE;
    setsockopt(srv, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&one, sizeof one);
#else
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#endif
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   // this machine only
    if (bind(srv, (sockaddr*)&addr, sizeof addr) != 0 || listen(srv, 1) != 0)
    {
        fprintf(stderr, "Duotone control: can't listen on port %d\n", port);
        ironCloseSocket(srv);
        return;
    }
    fprintf(stderr, "Duotone control: player %d listening on 127.0.0.1:%d\n", instance + 1, port);
    for (;;)
    {
        IronSocket c = accept(srv, nullptr, nullptr);
        if (!ironSocketValid(c)) continue;
        std::string buf;
        char tmp[4096];
        for (;;)
        {
            int n = (int)recv(c, tmp, sizeof tmp, 0);
            if (n <= 0) break;
            buf.append(tmp, size_t(n));
            size_t nl;
            while ((nl = buf.find('\n')) != std::string::npos)
            {
                std::string line = buf.substr(0, nl);
                buf.erase(0, nl + 1);
                auto req = std::make_shared<Request>();
                QJsonParseError err;
                QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(line), &err);
                std::string out;
                if (!doc.isObject()) out = failure("not a JSON object: " + err.errorString());
                else
                {
                    req->cmd = doc.object();
                    std::future<std::string> f = req->reply.get_future();
                    {
                        std::lock_guard<std::mutex> lock(g_portsMutex);
                        Port& p = g_ports[instance];
                        std::lock_guard<std::mutex> l2(p.mutex);
                        p.queue.push_back(req);
                    }
                    try { out = f.get(); }   // the emulator thread answers (it may take frames)
                    catch (const std::future_error&) { out = failure("the window closed before it answered"); }
                }
                out += "\n";
                send(c, out.data(), (int)out.size(), 0);
            }
        }
        ironCloseSocket(c);
    }
}

// The two screens as the game shows them. With the software renderer the 2D framebuffers are the
// picture; with the OpenGL one they hold layer data for the GL compositor (they looked like
// garbage in battle), so the finished picture is read back from the compositor's output texture:
// both screens stacked, 256 x (384 + 2) times the scale, top first, 2 rows apart.
bool screensGL(EmuInstance* inst, NDS* nds, QImage& top, QImage& bottom, bool full = false)
{
#if defined(OGLRENDERER_ENABLED) && !defined(__ANDROID__)
    auto* gl = dynamic_cast<GLRenderer*>(&nds->GPU.GetRenderer3D());
    if (!gl || !inst->usesOpenGL()) return false;
    inst->makeCurrentGL();
    GLuint tex = gl->GetOutputTextureID(nds->GPU.FrontBuffer);
    if (!tex) return false;
    GLint w = 0, h = 0;
    glBindTexture(GL_TEXTURE_2D, tex);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
    if (w < 256 || h < 386) return false;
    QImage all(w, h, QImage::Format_RGBA8888);
    // (pack state as plain rows: other GL code may have left a row length or alignment set)
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, all.bits());
    if (getenv("IRON_CONTROL_RAWSHOT")) all.save("/tmp/iron_rawshot.png");
    int scale = w / 256;
    // (the compositor writes BGR order into an RGBA texture, like the screen view expects)
    all = all.rgbSwapped().convertToFormat(QImage::Format_RGB32);
    top = all.copy(0, 0, w, 192 * scale);
    bottom = all.copy(0, 194 * scale, w, 192 * scale);
    if (!full)
    {
        top = top.scaled(256, 192, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        bottom = bottom.scaled(256, 192, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    return true;
#else
    (void)inst; (void)nds; (void)top; (void)bottom;
    return false;
#endif
}

// A screen effect running (IronFx.h, e.g. Mega Evolution's burst): the top screen as the window
// shows it, drawn through the effect's shader into a picture of `size` (a screenshot's 1024 x 576,
// a recording's own frame), so tests and videos see what the player sees.
// Same GL context as the renderer (the emulator thread's). false = no effect now / no OpenGL.
bool fxTop(EmuInstance* inst, NDS* nds, QImage& out, QSize size = {1024, 576})
{
#if defined(OGLRENDERER_ENABLED) && !defined(__ANDROID__)
    IronFx::Params fx;
    const int W = size.width(), H = size.height();
    if (!IronFx::Current(float(W) / H, fx)) return false;
    auto* gl = dynamic_cast<GLRenderer*>(&nds->GPU.GetRenderer3D());
    if (!gl || !inst->usesOpenGL()) return false;
    inst->makeCurrentGL();
    GLuint tex = gl->GetOutputTextureID(nds->GPU.FrontBuffer);
    if (!tex) return false;
    // (each window has an OpenGL context of its own, current on its emulator's thread)
    thread_local GLuint prog = 0, vao = 0, vbo = 0, fbo = 0, color = 0;
    thread_local QSize colorSize;
    thread_local WatchedFiles files;
    if (files.changed(IronFx::ShaderFiles()))
    {
        std::string error, fs = IronFx::BuildFragment(false, "fTexcoord", error);
        if (fs.empty()) { files.refused(); IronFx::ReportError(error); return false; }
        static const char* vs = R"(#version 140
uniform vec2 uScreenSize;
uniform mat2x3 uTransform;
in vec2 vPosition;
in vec2 vTexcoord;
smooth out vec2 fTexcoord;
void main()
{
    vec4 fpos;
    fpos.xy = vec3(vPosition, 1.0) * uTransform;
    fpos.xy = ((fpos.xy * 2.0) / uScreenSize) - 1.0;
    fpos.y *= -1.0;
    fpos.z = 0.0;
    fpos.w = 1.0;
    gl_Position = fpos;
    fTexcoord = vTexcoord;
}
)";
        GLuint p2 = 0;
        if (!OpenGL::CompileVertexFragmentProgram(p2, vs, fs, "DuotoneFxShot", {{"vPosition", 0}, {"vTexcoord", 1}}, {{"oColor", 0}}))
        { IronFx::ReportError("the effect shaders didn't compile (screenshots)"); if (prog) glDeleteProgram(prog); prog = 0; return false; }
        if (prog) glDeleteProgram(prog);
        prog = p2;
    }
    if (!prog) return false;
    if (!vao)
    {
        const float pad = 1.f / (192 * 2 + 2);
        const float v[] = {0, 0, 0, 0,  0, 192, 0, 0.5f - pad,  256, 192, 1, 0.5f - pad,
                           0, 0, 0, 0,  256, 192, 1, 0.5f - pad,  256, 0, 1, 0};
        glGenBuffers(1, &vbo);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STATIC_DRAW);
        glGenVertexArrays(1, &vao);
        glBindVertexArray(vao);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * 4, (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * 4, (void*)(2 * 4));
        glGenTextures(1, &color);
        glBindTexture(GL_TEXTURE_2D, color);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    }
    if (colorSize != size)
    {
        glBindTexture(GL_TEXTURE_2D, color);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        colorSize = size;
    }
    // (the renderer's own state is restored by it each frame; keep ours to what we touch)
    GLint oldFbo = 0, oldVp[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo);
    glGetIntegerv(GL_VIEWPORT, oldVp);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, W, H);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glUseProgram(prog);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    const float m[6] = {W / 256.f, 0, 0, H / 192.f, 0, 0};   // (QTransform order: m11 m12 m21 m22 dx dy)
    glUniform2f(glGetUniformLocation(prog, "uScreenSize"), W, H);
    glUniformMatrix2x3fv(glGetUniformLocation(prog, "uTransform"), 1, GL_TRUE, m);
    glUniform1i(glGetUniformLocation(prog, "ScreenTex"), 0);
    glUniform1f(glGetUniformLocation(prog, "duo_time"), fx.time);
    glUniform2f(glGetUniformLocation(prog, "duo_resolution"), W, H);
    glUniform2f(glGetUniformLocation(prog, "duo_scene_size"), W, H);
    glUniform1f(glGetUniformLocation(prog, "duo_progress"), fx.progress);
    glUniform2f(glGetUniformLocation(prog, "duo_focus"), fx.focusX, fx.focusY);
    glUniform4f(glGetUniformLocation(prog, "duo_color"), fx.color[0], fx.color[1], fx.color[2], fx.color[3]);
    glUniform1f(glGetUniformLocation(prog, "duo_strength"), fx.strength);
    glUniform1i(glGetUniformLocation(prog, "duo_effect"), fx.effect);
    glUniform4fv(glGetUniformLocation(prog, "duo_leave"), 1, fx.leave);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    QImage img(W, H, QImage::Format_RGBA8888);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, img.bits());
    glBindFramebuffer(GL_FRAMEBUFFER, oldFbo);
    glViewport(oldVp[0], oldVp[1], oldVp[2], oldVp[3]);
    glBindVertexArray(0);
    glUseProgram(0);
    // (GL rows run bottom-up; the vertex shader flips y like the screen's, so DS row 0 is last)
    out = img.mirrored(false, true).convertToFormat(QImage::Format_RGB32);
    return true;
#else
    (void)inst; (void)nds; (void)out;
    return false;
#endif
}

void screenshot(EmuInstance* inst, NDS* nds, const QString& path)
{
    int fb = nds->GPU.FrontBuffer;
    QImage top, bottom;
    if (!screensGL(inst, nds, top, bottom))
    {
        top = QImage((const uchar*)nds->GPU.Framebuffer[fb][0].get(), 256, 192, QImage::Format_RGB32).copy();
        bottom = QImage((const uchar*)nds->GPU.Framebuffer[fb][1].get(), 256, 192, QImage::Format_RGB32).copy();
    }
    fxTop(inst, nds, top);   // a screen effect running: as the window shows it
    top.save(path + ".top.png");
    bottom.save(path + ".bottom.png");
    // the overlay the window draws (battle panel, text overlay, co-op page...), over the top
    // screen stretched to 16:9 as in the game window
    QImage img(1024, 576, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::black);
    {
        QPainter p(&img);
        p.drawImage(QRect(0, 0, 1024, 576), top);
        // the top screen fills this picture: DS pixels scaled 4 x 3 (256 x 192 -> 1024 x 576)
        inst->appShell.paintAs(p, 1024, 576, QTransform::fromScale(1024.0 / 256.0, 576.0 / 192.0), AppAudience::Player);   // (tests check what the window shows)
    }
    img.save(path + ".panel.png");
}
}  // namespace

// ---------------------------------------------------------------- frame capture (F10)

namespace
{
std::atomic<int> g_captureAsk{0};
struct Burst
{
    std::string dir;
    int left = 0, done = 0, total = 0;
    std::vector<QImage> small;
};
std::map<int, Burst> g_bursts;   // emulator thread only

void captureFrame(int instance, EmuInstance* inst, NDS* nds)
{
    Burst& b = g_bursts[instance];
    int ask = instance == 0 ? g_captureAsk.exchange(0) : 0;
    if (ask > 0 && b.left == 0)
    {
        b = Burst();
        b.dir = IronDebug::NewFolder("frames");
        b.left = b.total = b.dir.empty() ? 0 : ask;
        if (b.dir.empty()) inst->appShell.noteFrames(false, 0, "");
    }
    if (b.left <= 0) return;
    QImage top, bottom;
    if (!screensGL(inst, nds, top, bottom, true))
        top = QImage((const uchar*)nds->GPU.Framebuffer[nds->GPU.FrontBuffer][0].get(), 256, 192, QImage::Format_RGB32).copy();
    char name[32];
    snprintf(name, sizeof name, "/frame_%03d.png", b.done);
    top.save(QString::fromStdString(b.dir) + name);
    b.small.push_back(top.scaled(256, 192, Qt::IgnoreAspectRatio, Qt::FastTransformation));
    b.done++;
    if (--b.left > 0) return;
    // all of them small, 10 a row, numbered
    const int cols = 10, rows = (int(b.small.size()) + cols - 1) / cols;
    QImage sheet(cols * 256, rows * 192, QImage::Format_RGB32);
    sheet.fill(Qt::black);
    {
        QPainter p(&sheet);
        QFont f = p.font();
        f.setPixelSize(14);
        p.setFont(f);
        for (int i = 0; i < int(b.small.size()); i++)
        {
            QPoint at((i % cols) * 256, (i / cols) * 192);
            p.drawImage(at, b.small[i]);
            p.setPen(Qt::black);
            p.drawText(at + QPoint(5, 17), QString::number(i));
            p.setPen(Qt::yellow);
            p.drawText(at + QPoint(4, 16), QString::number(i));
        }
    }
    sheet.save(QString::fromStdString(b.dir) + "/sheet.png");
    IronDebug::Event(instance, "panel", "captured %d frames to %s", b.total, b.dir.c_str());
    inst->appShell.noteFrames(true, b.total, b.dir);
    b = Burst();
}
}  // namespace

// ---------------------------------------------------------------- video recording (F9 / record_start)
//
// A real video, not screenshots stitched together: every frame the game draws (the top screen as
// the window shows it, overlays included, like "screenshot"'s .panel.png; optionally the bottom
// screen beside it) is piped as raw pixels to ffmpeg, which encodes H.264 at 30 fps (every 2nd
// frame, to keep files small: the user's choice). Two emulated frames = one video frame, so the video plays at the game's own speed even when the emulator runs
// slower (a busy machine) or faster (fast forward): the video is always at the game's real speed.
// record_start's fps 60 (2026-12-03, showcase videos) keeps every emulated frame (ffmpeg -r 60),
// still at game speed; crf (0-51, lower = better, default 24) and preset (x264's, default
// veryfast) set the quality. Both stay off by default: F9 and the tests record as before.
// The frames go to ffmpeg from a writer thread (FrameWriter), so the emulator thread only paints:
// writing 8 MB a frame into the pipe on the emulator thread held 1080p60 recordings at 0.4-0.7x
// real time on Windows (the overlays' wall-time animations then ran fast in the video).
// Sound (record_start's sound, F9 always; 2026-12-11, marketing videos): everything a player hears,
// mixed in the game's time by RecorderSound (RecorderSound.h: the clock, the levels, the speakers
// meanwhile): one frame's block each emulated frame, written raw (s16 stereo, the SPU's 48000 Hz)
// beside the video as <name>.sound.pcm while the video goes to <name>.video.<ext>; record_stop
// joins them into <name>.<ext> (the video copied, the sound AAC 192k) and deletes both. A join that
// fails keeps the silent video at the path and the .pcm beside it (and says so in the event log).
// Off (record_start's default): the same file as before, written directly.
// What a video leaves out (2026-12-11, card a172xi85; F9 and record_start alike): the overlays are
// painted again for each frame, apart from the window's own paint, for Viewers (AppAudience in
// AppScreen.h): what is the player's alone stays on the window and out of the video (the co-op
// status line with its room code and the partner's place, the co-op page, the C-Gear's room and
// address rows, the tools' notes, the editor's banner). It costs nothing: those just aren't painted.
// Which screen (2026-12-11, card ps1glfed): the one the window shows. The window shows the touch
// screen alone during Bianca's starter scene and the title (3D drawn there, stretched to the
// window's shape) and the battle Bag's plain switch (MainWindow::onOverlayRequest); the recorder
// asks the window's layout (AppShell::dsLayout, Screen.cpp's) and draws that screen where the
// window has it, scaled to the frame, the overlays over it with no top screen (as the window).
// Before, those scenes were recorded as the top screen: Bianca's reveal was ~6 s of black.

#include <condition_variable>
#include <deque>
#include <thread>

namespace
{
struct FrameWriter
{
    FILE* pipe;
    std::mutex m;
    std::condition_variable cv;
    std::deque<QImage> queue;   // at most MaxQueued frames wait (then the emulator thread waits)
    bool done = false;
    std::atomic<bool> failed{false};
    std::thread thread;   // (last: started once the members above exist)
    static constexpr size_t MaxQueued = 12;

    explicit FrameWriter(FILE* p) : pipe(p), thread([this]() { run(); }) {}
    void run()
    {
        for (;;)
        {
            QImage img;
            {
                std::unique_lock<std::mutex> lock(m);
                cv.wait(lock, [this]() { return done || !queue.empty(); });
                if (queue.empty()) return;
                img = std::move(queue.front());
                queue.pop_front();
            }
            cv.notify_all();
            // (ARGB32 rows are w * 4 bytes, no padding: the whole frame in one write)
            if (!failed && fwrite(img.constBits(), size_t(img.bytesPerLine()), img.height(), pipe) != size_t(img.height()))
                failed = true;
        }
    }
    bool push(QImage img)
    {
        std::unique_lock<std::mutex> lock(m);
        cv.wait(lock, [this]() { return queue.size() < MaxQueued; });
        if (failed) return false;
        queue.push_back(std::move(img));
        lock.unlock();
        cv.notify_all();
        return true;
    }
    void finish()   // every queued frame written, the thread ended
    {
        { std::lock_guard<std::mutex> lock(m); done = true; }
        cv.notify_all();
        if (thread.joinable()) thread.join();
    }
};

std::string ffmpegPath()
{
    if (const char* e = getenv("FFMPEG")) return e;
    for (const char* p : {"/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg", "/usr/bin/ffmpeg"})
        if (QFile::exists(p)) return p;
    return "ffmpeg";
}

// What a recording is asked for: record_start's fields (IronControl.h), F9's defaults otherwise.
// w x h: the top screen's frame size (a phone's window, e.g. 869 x 400, with controls = its
// on-screen buttons: the overlays are laid out for that window as the phone does).
struct RecordOptions
{
    bool both = false;        // bottom screen beside the top (the frame is then 1024 x 576 + 768)
    int w = 1024, h = 576;
    bool controls = false;
    int fps = 30;             // 30 = every 2nd emulated frame, 60 = every one
    int crf = 24;             // x264's quality, 0-51 (lower = better)
    std::string preset = "veryfast";   // x264's preset (only its own names are taken)
    bool sound = false;       // the sound track too (RecorderSound.h)
    double asSeen = 0;        // more than 1: fast forward goes as fast in the video as for the player (the
                              // number: the fastest it gets, for Max, which is as fast as the machine);
                              // 0: the video stays at the game's speed
    bool music = true;        // the sound track's music (the game's songs, the app's own); false =
                              // the DS's sound effects, cries and jingles only (a trailer's own music)
    bool overlays = true;     // false = the game's own picture alone on both screens, without the panel, menus and HP
                              // boxes (controls still draws the phone's buttons)
                              // (a trailer puts its own words beside a battle)
};

// A recording's sound track (RecorderSound.h): the video goes to videoPath and the sound, raw,
// to soundPath until record_stop joins them at the recording's path.
struct SoundTrack
{
    std::string videoPath, soundPath;
    FILE* file = nullptr;
    int rate = 48000;
    std::vector<s16> block;   // (reused: one frame's sound)

    // what record_stop answers about it
    struct Result { RecorderSound::Stats stats; int rate = 48000; bool joined = false; };

    // the two paths beside `path` (<name>.video.<ext>, <name>.sound.pcm) and the .pcm opened
    bool open(const QString& path, std::string& err)
    {
        const QFileInfo fi(path);
        const QString stem = fi.absolutePath() + "/" + fi.completeBaseName();
        const QString ext = fi.suffix().isEmpty() ? QString("mp4") : fi.suffix();
        videoPath = (stem + ".video." + ext).toStdString();
        soundPath = (stem + ".sound.pcm").toStdString();
        file = fopen(soundPath.c_str(), "wb");
        if (!file) err = "can't write " + soundPath;
        return file != nullptr;
    }
    // the recording never started (ffmpeg didn't): the .pcm deleted
    void abandon()
    {
        if (file) fclose(file);
        file = nullptr;
        QFile::remove(QString::fromStdString(soundPath));
    }
    // the speakers' callback hands the mix to the emulator thread (EmuInstance::audioRecordStart)
    void start(EmuInstance* inst, NDS* nds, bool music)
    {
        inst->audioRecordStart(nds, music);   // (the next frame's sound is the first: recordFrame)
        rate = inst->recorderSound.rate();
    }
    // one emulated frame's sound into the .pcm; "" = written, else why not: the window's
    // RecorderSound isn't running for it (a recording left over from a closed window), or the
    // file couldn't be written
    std::string write(EmuInstance* inst, NDS* nds, double speed)
    {
        if (!inst->recorderSound.active()) return "this window's sound isn't recording (a recording left from another window)";
        inst->recorderSound.frame(nds, inst->ironMusic, block, speed);
        if (fwrite(block.data(), sizeof(s16), block.size(), file) != block.size()) return "can't write " + soundPath;
        return "";
    }
    // before the video's ffmpeg is closed: the mix back to the speakers, the .pcm closed
    Result close(EmuInstance* inst, NDS* nds)
    {
        Result res;
        res.stats = inst->recorderSound.stats();
        res.rate = rate;
        inst->audioRecordStop(nds);
        fclose(file);
        file = nullptr;
        return res;
    }
    // after it: the silent video and the raw sound -> `path` (the video stream copied, the sound
    // AAC). false = ffmpeg failed or took too long: the silent video moved to `path` if it can be
    // (else left where it is), the .pcm kept; the event log says where both are.
    bool join(int instance, const std::string& path, double seconds) const
    {
        const QString video = QString::fromStdString(videoPath), sound = QString::fromStdString(soundPath),
                      out = QString::fromStdString(path);
        QProcess ff;
        // -nostdin: ffmpeg doesn't poll our (open) pipe for keys
        ff.start(QString::fromStdString(ffmpegPath()),
                 {"-nostdin", "-loglevel", "error", "-y", "-i", video,
                  "-f", "s16le", "-ar", QString::number(rate), "-ac", "2", "-i", sound,
                  "-map", "0:v:0", "-map", "1:a:0", "-c:v", "copy", "-c:a", "aac", "-b:a", "192k",
                  "-movflags", "+faststart", out});
        ff.closeWriteChannel();
        // the join takes about a second a minute of video; a hung ffmpeg mustn't freeze the game for
        // good: 2 minutes plus 10 s a minute of video, then the failure path
        const int limitMs = int(std::min(120000.0 + seconds * 10000.0 / 60.0, 3600000.0));
        const bool finished = ff.waitForFinished(limitMs);
        if (!finished) { ff.kill(); ff.waitForFinished(5000); }
        if (finished && ff.exitStatus() == QProcess::NormalExit && ff.exitCode() == 0 && QFileInfo(out).size() > 0)
        {
            QFile::remove(video);
            QFile::remove(sound);
            return true;
        }
        QFile::remove(out);
        const bool moved = QFile::rename(video, out);
        IronDebug::Event(instance, "panel", "recording: couldn't add the sound (%s); the silent video is %s, the sound %s",
                         finished ? ff.readAllStandardError().trimmed().constData() : "ffmpeg took too long",
                         (moved ? path : videoPath).c_str(), soundPath.c_str());
        return false;
    }
};

struct Recording
{
    FILE* pipe = nullptr;
    std::unique_ptr<FrameWriter> writer;
    std::string path;          // the finished video
    std::optional<SoundTrack> sound;   // none = no sound (the video is written at `path`)
    int frames = 0;      // frames written (every 2nd emulated frame: 30 fps; every one at fps 60)
    double played = 0;    // the video so far, in 60ths of a second: the emulated frames, less in fast forward as seen
    double asSeen = 0;    // RecordOptions::asSeen
    int fps = 30;         // 30 = every 2nd emulated frame, 60 = every one
    bool both = false;    // bottom screen beside the top
    bool controls = false;   // the phone's on-screen buttons drawn under the overlays (as panel_shot's)
    bool overlays = true;    // RecordOptions::overlays
    int w = 1024, h = 576;
    int topW = 1024;      // the top screen's part of the frame (w, or 1024 with both)
};
std::map<int, Recording> g_recs;   // emulator thread only
std::atomic<int> g_recordToggle{0};

bool recordStart(int instance, EmuInstance* inst, NDS* nds, const std::string& path, const RecordOptions& o, std::string& err)
{
    Recording& r = g_recs[instance];
    if (r.pipe) { err = "already recording to " + r.path; return false; }
    // A path ffmpeg can't open made it quit at once, and the next frame written into its closed
    // pipe killed the whole emulator with SIGPIPE (Kanban 6jfd699v, 2026-11-29). So: refuse a
    // relative path (its folder would be the window's, not the repo's: say so), a folder that
    // doesn't exist or can't be written, and never let a broken pipe end the process (the write
    // then fails and the recording stops: recordFrame).
    const QString qpath = QString::fromStdString(path);
    if (qpath.isEmpty()) { err = "no path given"; return false; }
    if (QFileInfo(qpath).isRelative()) { err = "give an absolute path (a relative one would land in the window's own folder): " + path; return false; }
    const QFileInfo dir(QFileInfo(qpath).absolutePath());
    if (!dir.isDir()) { err = "no such folder: " + dir.absoluteFilePath().toStdString(); return false; }
    if (!dir.isWritable()) { err = "can't write in " + dir.absoluteFilePath().toStdString(); return false; }
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);
#endif
    r = Recording();
    r.both = o.both;
    int w = std::clamp(o.w & ~1, 160, 3840);   // (even sizes: yuv420p)
    int h = std::clamp(o.h & ~1, 120, 2160);
    if (o.both) { w = 1024; h = 576; }
    r.topW = w;
    r.w = o.both ? 1024 + 768 : w;   // bottom screen 4:3 at the same height
    r.h = h;
    r.controls = o.controls && !o.both;
    r.overlays = o.overlays;
    r.path = path;
    r.fps = o.fps == 60 ? 60 : 30;
    r.asSeen = o.asSeen;
    const int crf = std::clamp(o.crf, 0, 51);
    // only x264's own preset names reach the command line (it goes through a shell)
    static const char* const presets[] = {"ultrafast", "superfast", "veryfast", "faster", "fast",
                                          "medium", "slow", "slower", "veryslow"};
    const char* pre = "veryfast";
    for (const char* x : presets)
        if (o.preset == x) pre = x;
    // with sound: the video and the sound beside the path until record_stop joins them there
    if (o.sound)
    {
        r.sound.emplace();
        if (!r.sound->open(qpath, err)) { r = Recording(); return false; }
    }
    const std::string videoOut = r.sound ? r.sound->videoPath : path;
    // raw BGRA frames on stdin (QImage ARGB32 on a little-endian machine), H.264, plays anywhere
    char cmd[2048];
    snprintf(cmd, sizeof cmd,
             "\"%s\" -loglevel error -y -f rawvideo -pix_fmt bgra -s %dx%d -r %d -i - "
             "-c:v libx264 -preset %s -crf %d -pix_fmt yuv420p -movflags +faststart \"%s\"",
             ffmpegPath().c_str(), r.w, r.h, r.fps, pre, crf, videoOut.c_str());
#ifdef _WIN32
    // binary mode: a text-mode pipe would turn every 0x0A byte of the frames into 0x0D 0x0A;
    // cmd.exe drops the outer quotes of a line that starts with one, so the line is quoted again
    std::string line = std::string("\"") + cmd + "\"";
    r.pipe = _popen(line.c_str(), "wb");
#else
    r.pipe = popen(cmd, "w");
#endif
    if (!r.pipe)
    {
        err = "couldn't start ffmpeg";
        if (r.sound) r.sound->abandon();
        r = Recording();
        return false;
    }
    // a big buffer: a frame (1920 x 1080 x 4 = 8 MB at 60 fps) in a few writes, not thousands
    setvbuf(r.pipe, nullptr, _IOFBF, 4 << 20);
    r.writer = std::make_unique<FrameWriter>(r.pipe);
    if (r.sound) r.sound->start(inst, nds, o.music);
    // the overlays animate on the game's clock while it records: the video shows them at their
    // designed speed however fast the emulator runs (OverlayClock.h)
    inst->appShell.overlayClock().setRecording(true);
    return true;
}

// -1 = not recording, else the frames written; soundOut = the sound's result (none without sound)
int recordStop(int instance, EmuInstance* inst, NDS* nds, int* fpsOut = nullptr,
               std::optional<SoundTrack::Result>* soundOut = nullptr)
{
    Recording& r = g_recs[instance];
    if (!r.pipe) return -1;
    if (fpsOut) *fpsOut = r.fps;
    std::optional<SoundTrack::Result> snd;
    if (r.sound) snd = r.sound->close(inst, nds);
    if (r.writer) { r.writer->finish(); r.writer.reset(); }   // the queued frames first
#ifdef _WIN32
    _pclose(r.pipe);   // waits for ffmpeg to finish the file
#else
    pclose(r.pipe);   // waits for ffmpeg to finish the file
#endif
    const int n = r.frames;
    if (snd)
    {
        snd->joined = r.sound->join(instance, r.path, n / double(r.fps));
        IronDebug::Event(instance, "panel", "recorded %d frames (%.1f s) with %.1f s of sound (%s; padded %ld, trimmed %ld samples) to %s",
                         n, n / double(r.fps), snd->stats.written / double(snd->rate), snd->joined ? "joined" : "NOT joined",
                         snd->stats.padded, snd->stats.trimmed, r.path.c_str());
    }
    else
        IronDebug::Event(instance, "panel", "recorded %d frames (%.1f s) to %s", n, n / double(r.fps), r.path.c_str());
    if (soundOut) *soundOut = snd;
    r = Recording();
    inst->appShell.overlayClock().setRecording(false);   // (back on real time: OverlayClock.h)
    return n;
}

void recordFrame(int instance, EmuInstance* inst, NDS* nds)
{
    // F9 / the feature menu: start or stop a recording into build/debug/<date>-<time>-video/, with
    // its sound (a person's video of the game: what they heard). The first frame is the next one,
    // as with record_start (its sound starts there: RecorderSound::start).
    if (instance == 0 && g_recordToggle.exchange(0))
    {
        if (g_recs[instance].pipe) { std::string at = g_recs[instance].path; int n = recordStop(instance, inst, nds); inst->appShell.noteFrames(true, n, at); }
        else
        {
            RecordOptions f9;
            f9.sound = true;
            std::string dir = IronDebug::NewFolder("video"), err;
            if (dir.empty() || !recordStart(instance, inst, nds, QFileInfo(QString::fromStdString(dir + "/video.mp4")).absoluteFilePath().toStdString(), f9, err))
                inst->appShell.noteFrames(false, 0, "");
            return;
        }
    }
    Recording& r = g_recs[instance];
    if (!r.pipe) return;
    const double speed = r.asSeen > 1 && inst->ironFastForward ? std::clamp(inst->curFPS / inst->targetFPS, 1.0, r.asSeen) : 1;
    inst->appShell.overlayClock().frameEmulated(speed);   // (the overlays' clock: one more game frame, before it is painted)
    // the sound: every emulated frame, a picture or not (30 fps: 2 frames' sound a picture)
    if (r.sound)
    {
        const std::string why = r.sound->write(inst, nds, speed);
        if (!why.empty())
        {
            IronDebug::Event(instance, "panel", "recording: sound stopped: %s; the recording stops", why.c_str());
            recordStop(instance, inst, nds);
            return;
        }
    }
    // a picture when one is due: at 60 fps every frame, at 30 every 2nd (smaller files, still game speed)
    const double pictures = r.fps / 60.0, before = r.played;
    r.played += 1 / speed;
    if (std::ceil(before * pictures) == std::ceil(r.played * pictures)) return;
    QImage top, bottom;
    if (!screensGL(inst, nds, top, bottom, true))
    {
        int fb = nds->GPU.FrontBuffer;
        top = QImage((const uchar*)nds->GPU.Framebuffer[fb][0].get(), 256, 192, QImage::Format_RGB32).copy();
        bottom = QImage((const uchar*)nds->GPU.Framebuffer[fb][1].get(), 256, 192, QImage::Format_RGB32).copy();
    }
    // the screen the window shows (see "Which screen" above; both = the two side by side, as asked)
    const AppDsLayout shown = inst->appShell.dsLayout();
    const bool touchAlone = !r.both && shown.touchAlone();
    if (!touchAlone) fxTop(inst, nds, top, QSize(r.topW, r.h));   // a screen effect running: as the window shows it
    QImage img(r.w, r.h, QImage::Format_ARGB32);
    img.fill(Qt::black);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        // the touch screen at `at`, with what the screens show on it (the party plates' tier words,
        // a cover's backdrop)
        auto drawTouch = [&](const QRectF& at)
        {
            p.drawImage(at, bottom);
            if (r.overlays) inst->appShell.paintTouchPicture(p, at, AppAudience::Viewers);
        };
        std::optional<QTransform> topAt;   // where the frame shows the top screen (none: it doesn't)
        if (touchAlone)
            drawTouch(shown.inPicture(shown.touch, QSizeF(r.topW, r.h)));
        else
        {
            p.drawImage(QRect(0, 0, r.topW, r.h), top);
            topAt = QTransform::fromScale(r.topW / 256.0, r.h / 192.0);
        }
        if (r.controls && !inst->appShell.hidesControls() && !inst->appShell.trainingOpen())
        {
            TouchControls tc;
            tc.paint(p, r.topW, r.h, 0, !inst->appShell.menuShown(), false, inst->appShell.menuKeyX(), inst->appShell.playerIsRosa());
        }
        // (for Viewers: see "What a video leaves out" above)
        if (r.overlays) inst->appShell.paintAs(p, r.topW, r.h, topAt, AppAudience::Viewers);
        if (r.both) drawTouch(QRectF(1024, 0, 768, 576));
    }
    if (!r.writer || !r.writer->push(std::move(img))) { recordStop(instance, inst, nds); return; }
    r.frames++;
}
}  // namespace

void Capture(int frames)
{
    g_captureAsk = frames;
}

void ToggleRecording()
{
    g_recordToggle = 1;
}

bool IsRecording(int instance)
{
    auto it = g_recs.find(instance);
    return it != g_recs.end() && it->second.pipe;
}

namespace
{
// The `pocket` command (tests: tools/debug/pocket_store.py; PocketKeeper.h), the whole test
// protocol here so the keeper stays only the handle:
//   {do: "info"} (the default)        -> {info}
//   {do: "commit", trainer}           -> {tie {generation, pokemon, hash}, save_memory_sha256, info}
//                                        (what the save gate does: the save memory written to the
//                                        .sav first, then the store)
//   {do: "import", path}              -> {info, store: "" or why its store didn't come}  (Import savefile)
//   {do: "link", serve, room_cap}     -> {info}  the Pocket link's test switches (tools/debug/pocket_game.py):
//                                        serve false = it answers nothing (an app that hangs);
//                                        room_cap >= 0 caps the store's room, -1 or none = no cap
//   {do: "island"}                    -> {info}  the island opened now, as a PC used with the Pocket
//                                        Key opens it (PocketKeeper::openIsland): for the tests
//                                        that need it open with no key in the Bag, where the PC is
//                                        a plain PC (tools/debug/pocket_island.py). Writes to the
//                                        save: refused unless the window has its own config folder
//                                        (IRON_CONFIG_DIR: testapp.py's test windows)
//   {do: "play", what, times}         -> {info}  the island's clock moved on as for what the player
//                                        did, `times` times (1 by default): what "battle" 2 min,
//                                        "room" 15, "gym" 30 (PocketKeeper::play; tools/debug/
//                                        pocket_land.py: a clearing done without waiting)
//   {do: "badges", n}                 -> {info}  the island's rules count n Gym badges (0-8; -1 = the
//                                        game's own count again), so a test can unlock the Mine
//                                        (duo_pocket_test_badges; tools/debug/pocket_ore.py). Test
//                                        windows only (IRON_CONFIG_DIR); refused in release builds
//   {do: "materials", material, count} -> {info} `count` (1-999) of material `material` (its
//                                        catalog id: 0 Stone, 1 Iron Ore, 4 Planks, 5 Bricks...)
//                                        put in the player's Materials as a dungeon's drops are
//                                        (duo_pocket_test_materials; tools/debug/pocket_ore.py:
//                                        paying for the Mine). Writes to the save: test windows only
//   {do: "warn", bits, frames, notices, problem} -> {info}  the player's warnings as if an open
//                                        had said `notices` and each of the next `frames` frames
//                                        (1 by default) `bits` (PocketKeeper::warnTest;
//                                        tools/debug/pocket_warnings.py: the cases a window can't make)
// Every answer has `warnings` (PocketWarnings::state: the load card waiting, the save's note,
// the last Pokemon sent to the box).
// "" = done, else why not.
QString PocketControl(EmuInstance* inst, const QJsonObject& c, QJsonObject& out)
{
    const QString what = c["do"].toString("info");
    if (what == "import")
    {
        QString storeError;
        if (inst->importSave(c["path"].toString().toStdString(), &storeError) == EmuInstance::ImportFailed)
            return "couldn't read " + c["path"].toString();
        out["store"] = storeError;
    }
    else if (what == "commit")
    {
        if (!c.contains("trainer")) return "commit needs the game's trainer (trainer + secret ID, save +0x19414)";
        DuoPocketTie tie{};
        NDS* nds = inst->getNDS();
        const QString why = inst->pocket.commit(u32(c["trainer"].toDouble()), &tie, nds, inst->ndsSave.get());
        if (!why.isEmpty()) return "not written: " + why;
        out["tie"] = QJsonObject{{"generation", double(tie.generation)}, {"pokemon", double(tie.pokemon)},
                                 {"hash", QString::fromLatin1(QByteArray((const char*)tie.hash, 16).toHex())}};
        // the save memory as the commit wrote it out (tools/debug/pocket_store.py `flush`
        // compares the .sav on the disk with it at once)
        if (nds && nds->GetNDSSave())
            out["save_memory_sha256"] = QString::fromLatin1(QCryptographicHash::hash(
                QByteArray::fromRawData((const char*)nds->GetNDSSave(), int(nds->GetNDSSaveLength())),
                QCryptographicHash::Sha256).toHex());
    }
    else if (what == "link")
        inst->pocket.linkTest(c["serve"].toBool(true), (long long)c["room_cap"].toDouble(-1));
    else if (what == "island")
    {
        if (qEnvironmentVariable("IRON_CONFIG_DIR").isEmpty()) return "the island switch writes to the save: test windows only (IRON_CONFIG_DIR)";
        const QString why = inst->pocket.openIsland();
        if (!why.isEmpty()) return "the island didn't open: " + why;
    }
    else if (what == "play")
    {
        const QString kind = c["what"].toString();
        const int code = kind == "battle" ? 0 : kind == "room" ? 1 : kind == "gym" ? 2 : -1;
        if (code < 0) return "play: what is battle, room or gym";
        for (int i = 0; i < std::clamp(c["times"].toInt(1), 1, 48); i++)   // (a day of Gyms at most)
            if (!inst->pocket.play(code)) return "the island's clock didn't move (no island?)";
    }
    else if (what == "badges")
    {
        if (qEnvironmentVariable("IRON_CONFIG_DIR").isEmpty()) return "badges: test windows only (IRON_CONFIG_DIR)";
        const QString why = inst->pocket.badgesTest(c["n"].toInt(-1));
        if (!why.isEmpty()) return "badges: " + why;
    }
    else if (what == "materials")
    {
        if (qEnvironmentVariable("IRON_CONFIG_DIR").isEmpty()) return "materials write to the save: test windows only (IRON_CONFIG_DIR)";
        const QString why = inst->pocket.materialsTest(c["material"].toInt(-1), c["count"].toInt(0));
        if (!why.isEmpty()) return "materials: " + why;
    }
    else if (what == "warn")
    {
        if (!inst->pocket.isOpen()) return "no store open (no game loaded)";
        QStringList notices;
        for (const auto& n : c["notices"].toArray()) notices << n.toString();
        inst->pocket.warnTest(u32(c["bits"].toDouble()), notices, c["problem"].toString(), c["frames"].toInt(1));
    }
    else if (what != "info")
        return "unknown pocket action (info, commit, import, link, island, play, badges, materials, warn)";
    if (!inst->pocket.isOpen()) return "no store open (no game loaded)";
    out["info"] = inst->pocket.info();
    out["warnings"] = inst->pocket.warnings().state();
    return "";
}
}  // namespace

namespace
{
// This window's port; null without IRON_CONTROL
Port* portOf(int instance)
{
    static const bool enabled = getenv("IRON_CONTROL") != nullptr;
    if (!enabled) return nullptr;
    std::lock_guard<std::mutex> lock(g_portsMutex);
    return &g_ports[instance];
}

// Tests: what the player did just before `win` closes, in the same turn of the event loop. Each call waits in Qt's queue
// as the emulator thread's does (EmuThread::attachWindow), so it arrives when the window is already closed
void askedBeforeClosing(MainWindow* win, const QString& what)
{
    if (what == "touch_button") QMetaObject::invokeMethod(win, "onMenuButtonPressed", Qt::QueuedConnection);
    else if (what == "swap_key") QMetaObject::invokeMethod(win->actScreenSwap, "trigger", Qt::QueuedConnection);
    else if (what == "limit_key") QMetaObject::invokeMethod(win->actLimitFramerate, "trigger", Qt::QueuedConnection);
}

// ... and what the system or the player can still say once it is closed: at once, before Qt deletes it (MainWindow::letGo)
void toldAfterClosing(MainWindow* win, const QString& what)
{
    if (what == "inactive") emit qApp->applicationStateChanged(Qt::ApplicationInactive);
    else if (what == "active") emit qApp->applicationStateChanged(Qt::ApplicationActive);
    else if (what == "mouse_leaves" && win->panel)
    {
        QEvent e(QEvent::Leave);
        QCoreApplication::sendEvent(win->panel, &e);
    }
    else if (what == "key_up")
    {
        QKeyEvent e(QEvent::KeyRelease, Qt::Key_X, Qt::NoModifier);
        QCoreApplication::sendEvent(win, &e);
    }
    else if (what == "video_settings")   // (changed in the window it was opened from)
    {
        if (auto* first = qobject_cast<MainWindow*>(win->parentWidget()))
            QMetaObject::invokeMethod(first, "onUpdateVideoSettings", Qt::DirectConnection, Q_ARG(bool, true));
    }
}

// Runs the commands: answers each, or adds it to the port's running ones (Frame counts those down)
void runCommands(int instance, EmuInstance* inst, NDS* nds, u32& inputMask, Port* port, const std::deque<std::shared_ptr<Request>>& incoming)
{
    for (auto& req : incoming)
    {
        const QJsonObject& c = req->cmd;
        const QString cmd = c["cmd"].toString();
        QString bad;
        if (cmd == "engine_relay")
        {
            // who answers the game's relay (IronEngine.h): mode 0 = the emulator says "no engine",
            // 1 = a test script drives it; no mode = just report
            if (c.contains("mode")) IronEngine::SetRelayMode(c["mode"].toInt());
            req->reply.set_value(answer({{"mode", IronEngine::RelayMode()},
                                         {"mailbox", QString::asprintf("0x%08X", IronEngine::RelayMailbox())}}));
            continue;
        }
        if (cmd == "engine_selftest")
        {
            // the battle engine (IronEngine.h): load it if needed and run one Mega battle, off
            // this (the emulator's) thread so the game keeps running meanwhile
            std::thread([req] { req->reply.set_value(answer(IronEngine::SelfTest())); }).detach();
            continue;
        }
        if (cmd == "save_file")
        {
            // tests: {full_at} the disk is full after that many bytes, -1 the real disk; {flush_error} it doesn't take
            // the file (5: a broken disk; 0 the real one); {rescues_fine} Duotone's folder is on another disk (SaveFile.h);
            // -> what the .sav's last write came to; {card}: and how many Pokemon the start screen's card shows
            if (c.contains("full_at")) SaveFile::FullAt = qint64(c["full_at"].toDouble());
            if (c.contains("flush_error")) SaveFile::FlushError = c["flush_error"].toInt();
            if (c.contains("rescues_fine")) SaveFile::RescuesFine = c["rescues_fine"].toBool();
            static const char* troubles[] = {"fine", "no_room", "cant_write"};
            QJsonObject o{{"trouble", inst->ndsSave ? troubles[int(inst->ndsSave->trouble())] : "no_save"},
                          {"pending", inst->ndsSave && inst->ndsSave->Pending()}};
            if (c["card"].toBool() && inst->ndsSave) o["card_party"] = int(SaveSelect::Read(inst->ndsSave->GetPath(), 1).party.size());
            req->reply.set_value(answer(o));
            continue;
        }
        if (cmd == "state")
        {
            QJsonObject o = inst->appShell.controlState(nds);
            o["frame"] = double(nds->NumFrames);
            o["cpu_mode"] = int(nds->ARM9.CPSR & 0x1F);
            o["pc"] = QString::number(nds->ARM9.R[15], 16);
            o["brightness_top"] = nds->GPU.GPU2D_A.MasterBrightness;
            // the game's card writes not yet in the .sav (SaveManager waits 2 s after the last):
            // tests wait for false after a save (tools/debug/game_save.py wait_written)
            o["save_pending"] = inst->ndsSave && inst->ndsSave->Pending();
            o["sound"] = inst->audioState();   // (tools/debug/sound_kept.py: nothing is kept without a device)
            {   // tests: the touch screen shown over the top screen ("top only" + swap: the DS X / TOUCH SCREEN toggle)
                Config::Table wc = inst->getLocalConfig().GetTable("Window0");
                o["touch_overlay"] = wc.GetInt("ScreenSizing") == 4 && wc.GetBool("ScreenSwap");
                o["touch_shown"] = inst->appShell.dsLayout().overlay;   // (... and not left out for being black: TouchBlank.h)
                o["screen_sizing"] = wc.GetInt("ScreenSizing");
            }
            {   // the new game's introduction (the event editor skips it: tools/events/debug.py)
                const TextUI::IntroInfo in = inst->appShell.introInfo();
                o["intro"] = QJsonObject{{"on", in.intro}, {"choosing", in.choosing}, {"input", in.input}, {"sel", in.sel},
                                       {"who", in.who}, {"cmd", QString::number(in.cmd, 16)},
                                       {"gender_k", QJsonArray{in.genderK[0], in.genderK[1]}}};   // boy / girl sizes (tests: the tween)
                {
                    auto rj = [](const QRectF& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
                    QJsonObject io = o["intro"].toObject();
                    io["area"] = rj(in.area);           // the text's area as last painted (tests: one size through the start)
                    io["message"] = rj(in.message);     // the message box
                    io["keyboard"] = rj(in.keyboard);   // the name keyboard's keys, all together
                    QJsonArray bs;                      // the intro's big buttons (tests: tap them)
                    for (const auto& b : in.buttons) bs.append(QJsonArray{b.first.x(), b.first.y(), b.first.width(), b.first.height(), b.second});
                    io["buttons"] = bs;
                    o["intro"] = io;
                }
                if (!in.genderLog.empty())
                {
                    QJsonArray gl;
                    for (const auto& e : in.genderLog) gl.append(QJsonArray{e[0], e[1], e[2]});
                    QJsonObject io = o["intro"].toObject();
                    io["gender_log"] = gl;   // the last paints' (ms, size 0, size 1)
                    o["intro"] = io;
                }
                // Juniper's dream (IntroDream.h; tools/debug/intro_dream.py): up, its town is the
                // prologue's picture, Juniper and her Pokemon as painted on her talk, the player
                // alone as painted on theirs (window pixels; null: not there)
                auto figure = [](const QRectF& r, int scale) {
                    return r.isEmpty() ? QJsonValue()
                                       : QJsonValue(QJsonObject{{"x", r.x()}, {"y", r.y()}, {"w", r.width()}, {"h", r.height()}, {"scale", scale}});
                };
                if (in.dream)
                    o["dream"] = QJsonObject{{"town", in.dreamTown}, {"juniper", figure(in.juniperRect, in.juniperScale)},
                                             {"pokemon", figure(in.pokemonRect, in.pokemonScale)},
                                             {"player", figure(in.playerRect, in.playerScale)}};
                if (!in.rivalRect.isEmpty())   // Hugh as painted on his screens (tests: whole, inside the window)
                    o["rival"] = QJsonObject{{"x", in.rivalRect.x()}, {"y", in.rivalRect.y()}, {"w", in.rivalRect.width()},
                                             {"h", in.rivalRect.height()}, {"scale", in.rivalScale}};
                // a choice screen drawn by the overlay (the starter's / the gift's, boy or girl, the
                // name screen) or the starter's opening: the map reads as free under them (tests)
                o["selection"] = inst->appShell.selectionScreen() || inst->appShell.starterOpening();
                QJsonObject nm{{"on", in.naming}, {"rival", in.rival}, {"species", in.species}, {"name", in.name}};
                if (in.naming)
                {
                    // the name keyboard (tests): page, the controller's key, each key's centre + code
                    const NameKeyboard::Info kb = inst->appShell.namingKeyboard();
                    QJsonArray keys;
                    for (const auto& k : kb.keys)
                        keys.append(QJsonArray{k.second, int(k.first.center().x()), int(k.first.center().y())});
                    nm["kb"] = QJsonObject{{"page", kb.page}, {"sel", kb.sel}, {"pad", kb.pad}, {"flat", kb.flat}, {"keys", keys}};
                    if (!in.done.isEmpty())   // a phone's name card's Done (its centre)
                        nm["done"] = QJsonArray{int(in.done.center().x()), int(in.done.center().y())};
                }
                o["naming"] = nm;
                if (in.choiceSet >= 0)   // the starter's (set 0) / the gift's (set 1) choice screen (tests)
                    o["choice"] = QJsonObject{{"set", in.choiceSet}, {"sel", in.choiceSel}, {"step", in.choiceStep}, {"chosen", in.choiceChosen}, {"open", in.choiceOpen}, {"no", in.choiceNo}, {"waits", in.choiceWaits}};
            }
            o["caught"] = inst->appShell.caughtState();   // the caught screen (CaughtScreen.h)
            o["cutscene"] = inst->appShell.cutsceneState();   // a cutscene a script asked for (FieldCutscene.h)
            o["world"] = inst->appShell.worldState();   // the light on the game's map (IronWorld.h)
            o["effects"] = inst->appShell.objectsState();   // the game's own effects and their shaders (IronObjects.h)
            req->reply.set_value(answer(o));
        }
        else if (cmd == "press" || cmd == "walk")
        {
            Op op;
            op.req = req;
            if (cmd == "press")
            {
                op.mask = buttons(c["buttons"], bad);
                op.frames = c.contains("frames") ? c["frames"].toInt() : 6;
            }
            else
            {
                op.mask = buttons(c["dir"], bad) | (c["run"].toBool() ? 2u : 0u);
                op.frames = std::max(1, c["tiles"].toInt(1)) * (c["run"].toBool() ? 8 : 16) + 2;
            }
            if (!bad.isEmpty()) req->reply.set_value(failure("unknown button " + bad));
            else port->ops.push_back(op);
        }
        else if (cmd == "hold") { port->holdMask = buttons(c["buttons"], bad); req->reply.set_value(bad.isEmpty() ? answer({}) : failure("unknown button " + bad)); }
        else if (cmd == "release") { port->holdMask = 0; req->reply.set_value(answer({})); }
        else if (cmd == "tap")
        {
            Op op;
            op.req = req;
            op.touch = true;
            op.tx = c["x"].toInt();
            op.ty = c["y"].toInt();
            op.frames = c.contains("frames") ? c["frames"].toInt() : 6;
            port->ops.push_back(op);
        }
        else if (cmd == "panel")   // a key on the battle panel; Bag (2) / Pokemon (3) open the game's own screens unless `side: true` (our panels)
        {
            const int k = c["key"].toInt();
            if ((k == 2 || k == 3) && !c["side"].toBool()) inst->appShell.setGameScreensOnce(true);
            const bool ok = inst->appShell.testKey(k);
            if (!ok) inst->appShell.setGameScreensOnce(false);
            req->reply.set_value(ok ? answer({}) : failure("the panel didn't take it"));
        }
        else if (cmd == "read")
        {
            u32 a = number(c["addr"]), n = std::min<u32>(number(c["len"]), 0x10000);
            QByteArray b;
            for (u32 i = 0; i < n; i++) b.append(char(nds->MainRAM[(a + i) & nds->MainRAMMask]));
            req->reply.set_value(answer({{"hex", QString::fromLatin1(b.toHex())}}));
        }
        else if (cmd == "write")   // tests / research: bytes (hex) into main RAM; with `was`, only while those bytes lie there
        {
            const u32 a = number(c["addr"]), mask = nds->MainRAMMask;
            const QByteArray b = QByteArray::fromHex(c["hex"].toString().toLatin1());
            const QByteArray was = QByteArray::fromHex(c["was"].toString().toLatin1());
            bool same = true;
            for (int i = 0; i < was.size() && same; i++) same = nds->MainRAM[(a + u32(i)) & mask] == u8(was[i]);
            for (int i = 0; i < b.size() && same; i++) nds->MainRAM[(a + u32(i)) & mask] = u8(b[i]);
            req->reply.set_value(answer({{"written", same}}));
        }
        else if (cmd == "watch")   // research: a write watchpoint on one word of main RAM (0 = off)
        {
            melonDS::IronWatchAddr = number(c["addr"]) & ~3u;
            melonDS::IronWatchCount = 0;
            req->reply.set_value(answer({}));
        }
        else if (cmd == "watch_hits")
        {
            QJsonArray hits;
            const u32 n = std::min<u32>(melonDS::IronWatchCount, 16);
            for (u32 k = 0; k < n; k++)
            {
                const u32* h = melonDS::IronWatchHits[(melonDS::IronWatchCount - n + k) & 15];
                {
                    QJsonArray one{QString::number(h[0], 16), QString::number(h[1], 16), QString::number(h[2], 16)};
                    for (u32 w = 3; w < 27; w++) one.append(QString::number(h[w], 16));   // the stack
                    hits.append(one);
                }
            }
            req->reply.set_value(answer({{"count", double(melonDS::IronWatchCount)}, {"hits", hits}}));
        }
        else if (cmd == "wait")
        {
            Op op;
            op.req = req;
            op.frames = std::max(1, c["frames"].toInt(1));
            port->ops.push_back(op);
        }
        else if (cmd == "until")
        {
            // what: battle, map, not battle, free, menu, message, input, change, at (zone x z); settle = frames it
            // must hold; turbo = full speed meanwhile (2026-12-01: tests wait for events, not fixed pauses)
            Op op;
            op.req = req;
            op.until = c["what"].toString();
            op.frames = c.contains("timeout") ? c["timeout"].toInt() : 3600;
            op.settle = std::max(1, c["settle"].toInt(1));
            op.turbo = c["turbo"].toBool();
            op.atZone = c["zone"].toInt(-1); op.atX = c["x"].toInt(); op.atZ = c["z"].toInt();
            if (!knownUntil(op.until)) req->reply.set_value(failure("unknown condition " + op.until));
            else
            {
                if (op.until == "change") op.first = signature(inst->appShell.controlState(nds));
                if (op.turbo && port->turboOps++ == 0) { port->turboPrev = inst->appShell.turboRequested(); inst->appShell.setTurbo(true); }
                port->ops.push_back(op);
            }
        }
        else if (cmd == "features")   // what this control port knows beyond the basics (tools/debug/walker.py)
            req->reply.set_value(answer({{"features", QJsonArray{"go", "pace", "until+", "menus"}}}));
        else if (cmd == "go" || cmd == "pace")
        {
            // go: {path: [[x, z], ...] (the player's tile first), push: dir at the end (a door), run, turbo, timeout}
            //     walks the path steering by the player's tile every frame; answers result arrived / warped /
            //     battle / event / blocked (+ next: the tile in the way) / moved / timeout, with zone x z
            // pace: {dirs: [dir, dir], run, turbo, timeout}: back and forth until a battle (result battle / event / blocked)
            Op op;
            op.req = req;
            op.kind = cmd;
            op.frames = c.contains("timeout") ? c["timeout"].toInt() : 7200;
            op.turbo = c["turbo"].toBool(true);
            op.runMask = c["run"].toBool(true) ? 2u : 0u;
            if (cmd == "go")
            {
                for (const QJsonValue& v : c["path"].toArray())
                    op.path.push_back({v.toArray()[0].toInt(), v.toArray()[1].toInt()});
                if (!c["push"].toString().isEmpty()) op.pushMask = buttons(c["push"], bad);
                if (op.path.empty()) bad = "(an empty path)";
            }
            else
            {
                const QJsonArray d = c["dirs"].toArray();
                op.paceDir[0] = buttons(d.size() > 0 ? d[0] : QJsonValue("up"), bad);
                op.paceDir[1] = buttons(d.size() > 1 ? d[1] : QJsonValue("down"), bad);
            }
            if (!bad.isEmpty()) req->reply.set_value(failure("bad " + cmd + ": " + bad));
            else
            {
                if (op.turbo && port->turboOps++ == 0) { port->turboPrev = inst->appShell.turboRequested(); inst->appShell.setTurbo(true); }
                port->ops.push_back(op);
            }
        }
        else if (cmd == "screenshot") { screenshot(inst, nds, c["path"].toString()); req->reply.set_value(answer({})); }
        else if (cmd == "reset")   // tests: as System → Reset (its message, not waited for: this is the emulator thread)
        {
            inst->getEmuThread()->sendMessage(EmuThread::msg_EmuReset);
            req->reply.set_value(answer({}));
        }
        else if (cmd == "eject_cart")   // tests: as System → Eject cart, and Insert cart (path), not waited for, as reset
        {
            inst->getEmuThread()->sendMessage(EmuThread::msg_EjectCart);
            req->reply.set_value(answer({}));
        }
        else if (cmd == "insert_cart")
        {
            inst->getEmuThread()->sendMessage({.type = EmuThread::msg_InsertCart, .param = QStringList{c["path"].toString()}});
            req->reply.set_value(answer({}));
        }
        else if (cmd == "open_rom")   // tests: as File → Open ROM over the running game (not waited for, as reset)
        {
            inst->getEmuThread()->sendMessage({.type = EmuThread::msg_BootROM, .param = QStringList{c["path"].toString()}});
            req->reply.set_value(answer({}));
        }
        else if (cmd == "record_start")   // a real video of every frame: path (.mp4), both = bottom screen beside;
                                          // w / h = the frame (a phone's window), controls = its on-screen buttons,
                                          // fps 60 = every emulated frame, crf / preset = x264's quality,
                                          // sound = the sound track too (default off: a test's video stays
                                          // the file it was; F9 records sound), music = its music (default on;
                                          // false = effects, cries and jingles only), as_seen = fast
                                          // forward as the player sees and hears it (RecordOptions),
                                          // overlays = the panel, menus and HP boxes, on both screens (default
                                          // on; off leaves the phone's buttons, which are controls')
        {
            RecordOptions o;
            o.both = c["both"].toBool(o.both);
            o.w = c["w"].toInt(o.w);
            o.h = c["h"].toInt(o.h);
            o.controls = c["controls"].toBool(o.controls);
            o.fps = c["fps"].toInt(o.fps);
            o.crf = c["crf"].toInt(o.crf);
            o.preset = c["preset"].toString(QString::fromStdString(o.preset)).toStdString();
            o.sound = c["sound"].toBool(o.sound);
            o.music = c["music"].toBool(o.music);
            o.overlays = c["overlays"].toBool(o.overlays);
            o.asSeen = c["as_seen"].toDouble(o.asSeen);
            std::string err;
            if (recordStart(instance, inst, nds, c["path"].toString().toStdString(), o, err))
                req->reply.set_value(answer({}));
            else
                req->reply.set_value(failure(QString::fromStdString(err)));
        }
        else if (cmd == "record_stop")
        {
            int fps = 30;
            std::optional<SoundTrack::Result> snd;
            int n = recordStop(instance, inst, nds, &fps, &snd);
            if (n < 0) req->reply.set_value(failure("not recording"));
            else
            {
                QJsonObject o{{"frames", n}, {"seconds", n / double(fps)}, {"fps", fps}};
                // with sound: its length, whether it joined the video, samples padded / trimmed
                // (RecorderSound::Stats: a few at most; many = the clock went wrong)
                if (snd)
                    o["sound"] = QJsonObject{{"seconds", snd->stats.written / double(snd->rate)}, {"joined", snd->joined},
                                             {"padded", double(snd->stats.padded)}, {"trimmed", double(snd->stats.trimmed)}};
                req->reply.set_value(answer(o));
            }
        }
        else if (cmd == "panel_shot")   // the overlays alone, painted into an image (never the screen)
        {
            int w = c["w"].toInt(1280), h = c["h"].toInt(720);
            // dpr: device pixels per window unit (a Retina Mac 2, the user's phone ~2.75): the image
            // is w x h units at that density, painted as the window paints it (laid out in units, the
            // painter's device the window: WindowDevice)
            const qreal dpr = std::clamp(c["dpr"].toDouble(1.0), 0.5, 4.0);
            QImage img(int(std::ceil(w * dpr)), int(std::ceil(h * dpr)), QImage::Format_ARGB32_Premultiplied);
            img.setDevicePixelRatio(dpr);
            img.fill(c["transparent"].toBool() ? QColor(0, 0, 0, 0) : QColor(0, 0, 0));   // transparent: to lay over a screenshot
            {
                WindowDevice window(img, w, h);
                QPainter p(&window);
                // controls: the phone's on-screen buttons under the overlays, as the phone shows them
                // (ScreenPanel's paint: a held one lit, not while an overlay hides them)
                if (c["controls"].toBool() && !inst->appShell.hidesControls() && !inst->appShell.trainingOpen())
                {
                    TouchControls tc;
                    tc.paint(p, w, h, 0xFFF & ~inst->touchInputMask, !inst->appShell.menuShown(), inst->ironFastForward, inst->appShell.menuKeyX(), inst->appShell.playerIsRosa());
                }
                // viewers: true = as a video shows them (the player's private overlays left out: AppAudience)
                inst->appShell.paintShot(p, w, h, c["viewers"].toBool() ? AppAudience::Viewers : AppAudience::Player);   // (the window's tap areas stay the window's)
                if (c["mask"].toBool())
                {
                    // the phone's own edges (tests: as the phone shows it): the cutout's band and the
                    // rounded corners in black (TouchControls::Insets, set with "insets")
                    const TouchControls::ScreenInsets in = TouchControls::Insets();
                    p.setRenderHint(QPainter::Antialiasing);
                    QPainterPath shown;
                    shown.addRoundedRect(QRectF(0, 0, w, h), in.corner, in.corner);
                    QPainterPath all;
                    all.addRect(QRectF(-1, -1, w + 2, h + 2));
                    p.fillPath(all.subtracted(shown), Qt::black);
                    const QColor band(0, 0, 0, 235);
                    if (in.left > 0) p.fillRect(QRectF(0, h * 0.42, in.left * 0.55, h * 0.16), band);   // (the camera's notch)
                    if (in.right > 0) p.fillRect(QRectF(w - in.right * 0.55, h * 0.42, in.right * 0.55, h * 0.16), band);
                }
            }
            // (the battle screen's parts as this picture drew them: tests check they never overlap)
            req->reply.set_value(img.save(c["path"].toString()) ? answer({{"parts", inst->appShell.shotParts()}}) : failure("couldn't save"));
        }
        else if (cmd == "gui_paints")
        {
            // tests (tools/debug/paint_lock.py; Duotone docs/EMULATOR_UI.md "Painting off the lock"):
            // the window's paint (AppShell::paint) made on the GUI thread `hz` times a second into
            // a picture of w x h window units at pixel ratio dpr (default: the window panel's size
            // at 1), as a window without OpenGL or Android's view paints it, whether or not the
            // system shows the window (a headless test window, a PC's locked screen: no paint
            // events). Its tap areas are the window's (a headless window has no other paint), so
            // taps at the painted buttons work. on: false stops it.
            const bool on = c["on"].toBool(true);
            const int hz = std::clamp(c["hz"].toInt(60), 1, 240);
            const int w = c["w"].toInt(0), h = c["h"].toInt(0);
            const qreal dpr = std::clamp(c["dpr"].toDouble(1.0), 0.5, 4.0);
            MainWindow* win = inst->getMainWindow();
            EmuInstance* in = inst;
            QMetaObject::invokeMethod(win, [win, in, on, hz, w, h, dpr]() {
                delete win->findChild<QTimer*>("duotone_gui_paints");
                if (!on) return;
                QTimer* t = new QTimer(win);
                t->setObjectName("duotone_gui_paints");
                // (one picture kept for the timer's life, made again only when the size changes:
                // a new one each paint was ~25 MB at 60 a second)
                QObject::connect(t, &QTimer::timeout, win, [win, in, w, h, dpr, img = QImage()]() mutable {
                    if (!win->panel) return;
                    const QSize size = w > 0 && h > 0 ? QSize(w, h) : win->panel->size();
                    const QSize pixels(int(std::ceil(size.width() * dpr)), int(std::ceil(size.height() * dpr)));
                    if (img.size() != pixels)
                    {
                        img = QImage(pixels, QImage::Format_ARGB32_Premultiplied);
                        img.setDevicePixelRatio(dpr);
                    }
                    img.fill(Qt::transparent);
                    QPainter p(&img);
                    in->appShell.paint(p, size.width(), size.height());
                });
                t->start(1000 / hz);
            }, Qt::QueuedConnection);
            req->reply.set_value(answer({}));
        }
        else if (cmd == "paint_check")
        {
            // tests (tools/debug/paint_lock.py; Duotone docs/EMULATOR_UI.md "Painting off the lock"):
            // the overlays as a w x h window at pixel ratio dpr, painted directly and through a
            // PaintRecord (as the window's paint draws them off the lock), and directly again:
            // differ = pixels where the record's picture isn't the direct one (by up to worst in a
            // channel); moving = pixels where the two direct ones differ (an animation: no verdict).
            // path: the three pictures saved there as <path>-direct.png / -recorded.png / -again.png.
            const int w = c["w"].toInt(1280), h = c["h"].toInt(720);
            const qreal dpr = std::clamp(c["dpr"].toDouble(1.0), 0.5, 4.0);
            const AppShell::PaintCheck pc = inst->appShell.paintCheck(w, h, dpr);
            const ImageDiff recorded = ImageDiff::Of(pc.direct, pc.recorded);
            const ImageDiff moving = ImageDiff::Of(pc.direct, pc.again);
            if (const QString path = c["path"].toString(); !path.isEmpty())
            {
                pc.direct.save(path + "-direct.png");
                pc.recorded.save(path + "-recorded.png");
                pc.again.save(path + "-again.png");
            }
            req->reply.set_value(answer({{"differ", recorded.pixels}, {"worst", recorded.worst}, {"moving", moving.pixels}, {"steps", pc.steps}}));
        }
        else if (cmd == "object_shaders")   // tests: our shaders on the game's effects on / off (off: the DS's look)
        {
            inst->appShell.setObjectShaders(c["on"].toBool(true));
            req->reply.set_value(answer({}));
        }
        else if (cmd == "world")   // tests: the world effects' strength, weather, part of the day, grid (IronWorld::set)
        {
            const std::string wrong = inst->appShell.setWorld(c);
            req->reply.set_value(wrong.empty() ? answer({}) : failure(QString::fromStdString(wrong)));
        }
        else if (cmd == "poly3d")   // research / tests: the 3D engine's last frame, polygon by polygon (screen x / y)
        {
            QJsonArray polys;
            const GPU3D& g3 = nds->GPU.GPU3D;
            for (u32 i = 0; i < g3.RenderNumPolygons && i < 2048; i++)
            {
                const melonDS::Polygon* p = g3.RenderPolygonRAM[i];
                if (!p) continue;
                QJsonArray vs, st, z;
                for (u32 v = 0; v < p->NumVertices && v < 10; v++)
                {
                    st.append(QJsonArray{p->Vertices[v]->TexCoords[0], p->Vertices[v]->TexCoords[1]});
                    z.append(p->FinalZ[v]);
                    vs.append(QJsonArray{p->Vertices[v]->FinalPosition[0], p->Vertices[v]->FinalPosition[1],
                                         p->Vertices[v]->FinalColor[0], p->Vertices[v]->FinalColor[1], p->Vertices[v]->FinalColor[2]});
                }
                polys.append(QJsonObject{{"i", int(i)}, {"attr", qint64(p->Attr)}, {"tex", qint64(p->TexParam)}, {"pal", qint64(p->TexPalette)},
                                         {"translucent", p->Translucent}, {"tail", GPU3D::IronIsTail(p)}, {"v", vs}, {"st", st}, {"z", z}, {"wbuffer", p->WBuffer}});
            }
            const GPU3D::IronFrameStats last = g3.IronLastFrame();
            QJsonObject byId;
            for (int id = 0; id < 64; id++)
                if (g3.IronLastRejectedById[id]) byId[QString::number(id)] = int(g3.IronLastRejectedById[id]);
            req->reply.set_value(answer({{"polys", polys}, {"count", int(g3.RenderNumPolygons)}, {"dropped", int(g3.IronDropped)}, {"drop_tail", g3.IronDropTail},
                                         {"vertices", int(last.Vertices)}, {"rejected", int(last.Rejected)}, {"rejected_by_id", byId}}));
        }
        else if (cmd == "poly_stats")   // tests: the DS's per-frame 3D budget (2,048 polygons / 6,144 vertices) over the last `frames` frames (GPU3D::IronFrameStats)
        {
            const GPU3D& g3 = nds->GPU.GPU3D;
            const u32 n = std::min<u32>(u32(std::max(1, c["frames"].toInt(60))), g3.IronHistoryCount);
            QJsonArray ps, vs, rs;
            int maxP = 0, maxV = 0, rejectedFrames = 0, rejected = 0;
            for (u32 k = n; k > 0; k--)   // (oldest first)
            {
                const GPU3D::IronFrameStats& f = g3.IronHistory[(g3.IronHistoryNext + GPU3D::IronHistoryLength - k) % GPU3D::IronHistoryLength];
                ps.append(int(f.Polygons)); vs.append(int(f.Vertices)); rs.append(int(f.Rejected));
                maxP = std::max(maxP, int(f.Polygons)); maxV = std::max(maxV, int(f.Vertices));
                rejected += int(f.Rejected); rejectedFrames += f.Rejected ? 1 : 0;
            }
            req->reply.set_value(answer({{"frames", int(n)}, {"polygons", ps}, {"vertices", vs}, {"rejected", rs},
                                         {"max_polygons", maxP}, {"max_vertices", maxV}, {"rejected_total", rejected}, {"rejected_frames", rejectedFrames},
                                         {"limit_polygons", 2048}, {"limit_vertices", 6144}}));
        }
        else if (cmd == "gpu2d")   // research / tests: both 2D engines' display registers (A = unit 0)
        {
            QJsonArray units;
            for (int u = 0; u < 2; u++)
            {
                const GPU2D::Unit& g = u == 0 ? nds->GPU.GPU2D_A : nds->GPU.GPU2D_B;
                QJsonArray bg;
                for (int i = 0; i < 4; i++) bg.append(int(g.BGCnt[i]));
                units.append(QJsonObject{{"dispcnt", qint64(g.DispCnt)}, {"bgcnt", bg}, {"bldcnt", int(g.BlendCnt)},
                                         {"bldalpha", int(g.BlendAlpha)}, {"evy", int(g.EVY)}, {"master", int(g.MasterBrightness)},
                                         {"wincnt", QJsonArray{g.WinCnt[0], g.WinCnt[1], g.WinCnt[2], g.WinCnt[3]}},
                                         {"win0", QJsonArray{g.Win0Coords[0], g.Win0Coords[1], g.Win0Coords[2], g.Win0Coords[3]}},
                                         {"hide_layers", qint64(g.HideLayers)}, {"no_dim", g.NoDim}, {"hide_rects", g.NumHideRects}});
            }
            req->reply.set_value(answer({{"units", units}, {"powcnt1", int(nds->PowerControl9)}}));
        }
        else if (cmd == "vram")   // texture memory (512 KB as the 3D engine sees it, with our pictures in it) to a file + the bank map + the outfits drawn in that frame
        {
            QByteArray b(512 * 1024, 0);
            for (u32 a = 0; a < 512 * 1024; a += 4) *(u32*)(b.data() + a) = nds->GPU.ReadVRAM_Texture<u32>(a);
            if (const AddedPolygons* added = nds->GPU.GPU3D.IronAdded.get(); added && added->InPicture())
                for (const AddedPolygons::TextureSlot& t : added->Textures) memcpy(b.data() + t.At, t.Texels, t.Used);
            QFile f(c["path"].toString());
            bool ok = f.open(QIODevice::WriteOnly) && f.write(b) == b.size();
            f.close();   // (the file is whole before the answer)
            QJsonArray map, cnt;
            for (int i = 0; i < 4; i++) map.append(int(nds->GPU.VRAMMap_Texture[i]));
            for (int i = 0; i < 9; i++) cnt.append(int(nds->GPU.VRAMCNT[i]));
            req->reply.set_value(ok ? answer({{"map", map}, {"vramcnt", cnt}, {"battle_outfits", inst->appShell.outfitsState()}}) : failure("couldn't save"));
        }
        else if (cmd == "panel_click")   // tests: a click on the overlay at window (x, y), as the mouse would
        {
            const bool forMessage = inst->appShell.messageTapNow();   // (meant for the message just gone: MessageTaps.h)
            bool took = inst->appShell.click(c["x"].toInt(), c["y"].toInt());
            if (c["release"].toBool()) inst->appShell.release(c["x"].toInt(), c["y"].toInt());   // (and lifted there: a tap)
            // anywhere: true = a click the panel didn't take goes on to "tap anywhere", as in the
            // window when it's off the DS touch screen (Screen.cpp)
            bool anywhere = false;
            if (!took && c["anywhere"].toBool()) anywhere = inst->appShell.tapAnywhere();
            req->reply.set_value(answer({{"took", took}, {"anywhere", anywhere}, {"for_message", forMessage}}));
        }
        else if (cmd == "stat_training")   // tests: the EV mini-games (StatTraining.h): open / hold buttons for it / a party half open for so many readings / its state
        {
            if (c["open"].toBool()) inst->appShell.trainingForTests().requestToggle();
            if (c.contains("hold"))
            {
                u32 m = buttons(c["hold"], bad);
                inst->appShell.trainingForTests().testHold(m, c["frames"].toInt(0));
            }
            if (c.contains("half_open")) inst->appShell.trainingForTests().testHalfOpen(c["half_open"].toInt());
            if (c.contains("no_stamp")) inst->appShell.trainingForTests().testWithoutStamp(c["no_stamp"].toBool());
            if (!bad.isEmpty()) req->reply.set_value(failure("unknown button " + bad));
            else req->reply.set_value(answer(inst->appShell.trainingForTests().controlState()));
        }
        else if (cmd == "panel_pad")   // tests: buttons as the controller presses them (through the panel, which "press" goes round)
        {
            u32 m = 0xFFF & ~buttons(c["buttons"], bad);
            if (!bad.isEmpty()) req->reply.set_value(failure("unknown button " + bad));
            else { inst->appShell.gamepad(nds, m); req->reply.set_value(answer({})); }
        }
        else if (cmd == "team_preview_pick")   // tests: Pick four's picks (party places, leads first) as the screen's Confirm
        {
            std::vector<int> picks;
            for (const QJsonValue& v : c["picks"].toArray()) picks.push_back(v.toInt());
            QString err = inst->appShell.teamPreviewPick(picks);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        else if (cmd == "new_game_pick")   // tests: the new-game setup page: {"off": ["affixes", "level_cap", "numbers", "pick_four"], "start": true}
        {
            QString err = inst->appShell.newGamePick(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        else if (cmd == "panel_wheel") { inst->appShell.wheel(c["steps"].toInt(1)); req->reply.set_value(answer({})); }   // tests: the mouse wheel (+ = down)
        else if (cmd == "panel_drag") { inst->appShell.drag(c["x"].toInt(), c["y"].toInt()); req->reply.set_value(answer({})); }   // tests: the finger moved
        else if (cmd == "panel_release") { inst->appShell.release(c["x"].toInt(-1), c["y"].toInt(-1)); req->reply.set_value(answer({})); }   // tests: lifted
        else if (cmd == "menu") { inst->appShell.toggleMenu(); req->reply.set_value(answer({})); }
        else if (cmd == "account")   // tests: the account pages (AccountPage::act): {"open": bool} | {"tap": name}; how they are: state's "account"
        {
            const QString err = inst->appShell.accountAct(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        else if (cmd == "vs_prompt")   // tests: the partner's VS question on the map (VsPrompt::act): {"act": "stand_for", "ms": n}
        {
            const QString err = inst->appShell.vsPromptAct(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        else if (cmd == "battle_bug")   // the "!" in battles (BattleBugButton.h): {"open": true | false}, {"pick": "send" | ...}
        {
            const QString err = inst->appShell.battleBugAct(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        else if (cmd == "camera_bar")   // tests: the bar where a phone's camera is (CameraBar.h): {"act": "battery", "percent", "charging"}
        {
            const QString err = inst->appShell.cameraBarAct(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        else if (cmd == "run_card")   // a dungeon run's card (RunCard.h): {"act": "open" | "close" | "preview"}
        {
            const QString err = inst->appShell.runCardAct(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
#ifndef IRON_RELEASE
        // tests: the day the Rifts take for today (RiftLink::setTestDay): {"day": days since 1970-01-01 | 0 none | -1 the device's}
        else if (cmd == "rift_day")
        {
            const qint64 day = c["day"].toInteger(-1);
            inst->appShell.riftDay(day < 0 ? std::nullopt : std::optional<u32>(u32(day)));
            req->reply.set_value(answer({}));
        }
        // tests: the account's gifts (Gifts::act): {"action": "visit" | "take", "id", "period" | "thank", "balls"}. What came of it: state.gifts
        else if (cmd == "gifts")
        {
            const QString err = inst->appShell.giftsAct(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        // tests: the follower Pokemon runs off now, to a find if it has one (FollowerLink::comeNow), and the player is there at once:
        // {"only": true} = it only runs off (Duotone's docs/FOLLOWERS_PLAN.md "Built: the finds"). What came of it: state.follower_finds
        else if (cmd == "follower_find")
        {
            inst->appShell.followerFind(c["only"].toBool());
            req->reply.set_value(answer({}));
        }
        // tests: a Pokemon of the party dressed, or undressed with nothing worn (Wardrobe.h):
        // {"place": 0-5, "worn": [{"slot", "prop", "front": [x, y, hidden, tilt], "back": [...]}]}. Writes to the save.
        else if (cmd == "outfit")
        {
            const QString err = qEnvironmentVariable("IRON_CONFIG_DIR").isEmpty() ? "outfit: test windows only (IRON_CONFIG_DIR)" : Wardrobe::DressTest(nds, c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        // tests: more of a prop for the player (Wardrobe::GiveTest): {"prop": id, "count": N}. Writes to the save.
        else if (cmd == "props_give")
        {
            const QString err = qEnvironmentVariable("IRON_CONFIG_DIR").isEmpty() ? "props_give: test windows only (IRON_CONFIG_DIR)" : Wardrobe::GiveTest(nds, c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        // tests: the dressing room without its screen (DressingRoom::test): {"act": "open" | "view" | "put_on" ...}.
        // Writes to the save.
        else if (cmd == "dressing")
        {
            if (qEnvironmentVariable("IRON_CONFIG_DIR").isEmpty()) req->reply.set_value(failure("dressing: test windows only (IRON_CONFIG_DIR)"));
            else req->reply.set_value(answer(inst->appShell.dressingTest(nds, c)));
        }
        // tests: a find handed to the game's run loot as a run battle's would be (RunLink::addTestFind):
        // {"kind": "material" | "item", "id": N, "count": N, "kept": true (the player's at once)} (Duotone's docs/DUNGEON_REVAMP.md "Built: run-loot")
        else if (cmd == "run_find")
        {
            const QString kind = c["kind"].toString("item");
            const int id = c["id"].toInt(), count = c["count"].toInt(1);
            if ((kind != "item" && kind != "material") || id <= 0 || id > 0xFFFF || count <= 0 || count > 255)
                req->reply.set_value(failure("run_find: kind item | material, id 1-65535, count 1-255"));
            else
            {
                const u8 what = kind == "material" ? IronMailbox::Runs::LootMaterial : IronMailbox::Runs::LootItem;
                inst->appShell.runFind(what | (c["kept"].toBool() ? IronMailbox::Runs::FindKept : 0), u16(id), u16(count));
                req->reply.set_value(answer({}));
            }
        }
#endif
        else if (cmd == "moves")   // the Moves screen (Moves.h): {"act": "offer" | "learn" | "skip" | "anytime" | "swap" | "close" | "enable" ...}
        {
            const QString err = inst->appShell.movesAct(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        else if (cmd == "menu_state")   // our menu screens: what state.menus says (the mailbox, the screen, its rects), and the frame it is of
            req->reply.set_value(answer({{"menus", inst->appShell.menuState()}, {"frame", double(nds->NumFrames)}}));
        else if (cmd == "opening")   // the opening (OpeningScreen.h): {"act": "play" (file) | "skip" | "pick" (who) | "hold" (t) | "stop"}
        {
            const QString err = inst->appShell.openingAct(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        else if (cmd == "ui_look")   // the new look (UiLook.h): {"on": ["xmenu", "bag:phone"]} which screens have it, for this run; how it is
        {
            QString wrong;
            if (c.contains("on"))
            {
                QStringList on;
                for (const QJsonValue& v : c["on"].toArray()) on << v.toString();
                wrong = c["on"].isArray() ? UiLook::Switch(on) : "\"on\" is a list of screens";
                inst->appShell.repaint();
            }
            req->reply.set_value(wrong.isEmpty() ? answer({{"look", UiLook::State()}}) : failure(wrong));
        }
        else if (cmd == "menu_act")   // our menu screens (MenuScreens.h): {"act": "choose" | "duotone" | "focus" | "close" | "enable", ...}
        {
            const QString err = inst->appShell.menuAct(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }   // tests: the round button (M)
        else if (cmd == "hp_box_size")   // tests: Settings, Game "HP box size" for this window (0 Auto .. 4 Extra large; not saved)
        {
            inst->appShell.setHpBoxSize(c["size"].toInt());
            req->reply.set_value(answer({}));
        }
        else if (cmd == "ability_tab")   // tests: the ability tabs at a fixed point of their slide (show 0..1, -1 = live), hold = stay up
        {
            inst->appShell.setAbilityTab(c.contains("show") ? c["show"].toDouble() : -1, c.contains("hold") ? int(c["hold"].toBool()) : -1);
            req->reply.set_value(answer({}));
        }
        else if (cmd == "type_sheet")   // tests: every type's badge (PanelStyle::TypeSheet) as a PNG
        {
            const QString path = c["path"].toString();
            const int size = std::clamp(c["size"].toInt(96), 12, 512);
            const bool ok = PanelStyle::TypeSheet(size).save(path);
            req->reply.set_value(ok ? answer({{"path", path}}) : failure("couldn't write " + path));
        }
        else if (cmd == "ui_audit")   // tests: every text the overlays draw at w x h (window units): rect + pixel size; the new look's targets;
                                      // viewers: true = as a video paints them (AppAudience: what is left out);
                                      // dpr: the screen's pixels per window unit (the new look's scale depends on it)
        {
            const int w = c["w"].toInt(869), h = c["h"].toInt(400);
            AuditDevice dev(w, h, std::clamp(c["dpr"].toDouble(1.0), 0.5, 4.0));
            QJsonArray targets;
            bool bare = false;
            {
                QPainter p(&dev);
                TextAudit pictured(dev.engine.texts, targets);   // (the new look's letters)
                inst->appShell.paintShot(p, w, h, c["viewers"].toBool() ? AppAudience::Viewers : AppAudience::Player);
                bare = pictured.missedTargets();
            }
            const QRectF safe = TouchControls::ContentArea(w, h);
            req->reply.set_value(answer({{"texts", dev.engine.texts}, {"targets", targets}, {"no_targets", bare},   // (a page of the new look that is tapped, and lists nothing)
                                         {"safe", QJsonArray{safe.x(), safe.y(), safe.width(), safe.height()}},
                                         {"min_px", MenuStyle::PhoneTextMin()}}));
        }
        else if (cmd == "insets")   // tests: a phone's cutout / rounded corners on a PC (TouchControls::SetInsets)
        {
            TouchControls::ScreenInsets in;
            in.left = c["left"].toDouble(); in.top = c["top"].toDouble(); in.right = c["right"].toDouble();
            in.bottom = c["bottom"].toDouble(); in.corner = c["corner"].toDouble();
            QMetaObject::invokeMethod(inst->getMainWindow(), [inst, in]() { TouchControls::SetInsets(in); inst->appShell.repaint(); }, Qt::QueuedConnection);
            req->reply.set_value(answer({}));
        }
        else if (cmd == "naming_pad")   // tests: controller buttons for the name keyboard (pressed in turn, 3 frames each)
        {
            QJsonArray list = c["buttons"].toArray();
            for (const QJsonValue& b : list) inst->appShell.namingPadTest(buttons(b, bad));
            req->reply.set_value(bad.isEmpty() ? answer({}) : failure("unknown button " + bad));
        }
        else if (cmd == "banner")   // the event editor's debug mode: "Reached step n" at the top of the game
        {
            inst->appShell.showBanner(c["title"].toString(), c["sub"].toString(), c["event"].toString());
            req->reply.set_value(answer({}));
        }
        else if (cmd == "save_state" || cmd == "load_state")   // the event editor's debug mode: a state to / from a file
        {
            const std::string path = c["path"].toString().toStdString();
            const bool ok = path.empty() ? false : cmd == "save_state" ? inst->ironSaveState(path) : inst->ironLoadState(path);
            req->reply.set_value(ok ? answer({}) : failure(QString("couldn't ") + (cmd == "save_state" ? "save" : "load") + " the state " + c["path"].toString()));
        }
        else if (cmd == "test_menu") { inst->appShell.openTestBattles(c["view"].toInt(0)); req->reply.set_value(answer({})); }   // view: 0 Battle, 1 Problems
        else if (cmd == "test_menu_close") { inst->appShell.toggleTestBattles(); req->reply.set_value(answer({})); }   // (toggles)
        else if (cmd == "window_size")   // tests: the window's size (e.g. a phone held upright)
        {
            int w = c["w"].toInt(450), h = c["h"].toInt(975);
            // the screen panel gets w x h: what the window has beside it (a menu bar inside the window
            // on Windows / Linux, none on a Mac) is added (the PCs' test windows came out 25 px short)
            QMetaObject::invokeMethod(inst->getMainWindow(), [inst, w, h]() {
                MainWindow* mw = inst->getMainWindow();
                const QWidget* panel = mw->centralWidget();
                const int ew = panel ? std::max(0, mw->width() - panel->width()) : 0;
                const int eh = panel ? std::max(0, mw->height() - panel->height()) : 0;
                mw->resize(w + ew, h + eh);
            }, Qt::QueuedConnection);
            req->reply.set_value(answer({}));
        }
        else if (cmd == "report_page")   // tests: the report page worked as a hand does, and how it is (ReportPage::test has the words); "up": false = there is none
        {
            QMetaObject::invokeMethod(inst->getMainWindow(), [inst, req, c]() {
                auto* page = inst->getMainWindow()->findChild<ReportPage*>(QString(), Qt::FindDirectChildrenOnly);
                const QJsonObject now = page && page->isVisible() ? page->test(c) : QJsonObject{};
                req->reply.set_value(now.contains("wrong") ? failure(now["wrong"].toString()) : answer({{"up", page && page->isVisible()}, {"page", now}}));
            }, Qt::QueuedConnection);
        }
        else if (cmd == "window_state")   // tests: {full_screen, size, place, display, menu_bar, paused, affix_key}, as the window has it now; size: the whole window's; place: its corner's, with its frame (Wayland tells none); menu_bar: how tall ours is; affix_key: the affix numbers' key is down for the screens (paused: only what Paused() names is answered)
        {
            QMetaObject::invokeMethod(inst->getMainWindow(), [inst, req]() {
                EmuThread* emu = inst->getEmuThread();
                MainWindow* win = inst->getMainWindow();
                const QSize display = win->screen()->size();
                req->reply.set_value(answer({{"full_screen", win->isFullScreen()}, {"size", QJsonArray{win->width(), win->height()}}, {"place", QJsonArray{win->x(), win->y()}}, {"display", QJsonArray{display.width(), display.height()}},
                                             {"menu_bar", win->hasMenu ? win->menuBar()->height() : 0}, {"paused", emu->emuIsActive() && !emu->emuIsRunning()}, {"affix_key", inst->appShell.affixKeyDown()}}));
            }, Qt::QueuedConnection);
        }
        else if (cmd == "system_full_screen")   // tests: {on}: the window in or out of full screen as the system does it (the green button of a Mac's window, a window manager), without asking us
        {
            QMetaObject::invokeMethod(inst->getMainWindow(), [inst, req, on = c["on"].toBool()]() {
                QWindow* native = inst->getMainWindow()->windowHandle();
                native->setWindowStates(on ? native->windowStates() | Qt::WindowFullScreen : native->windowStates() & ~Qt::WindowFullScreen);
                req->reply.set_value(answer({}));
            }, Qt::QueuedConnection);
        }
        else if (cmd == "reload_data")   // tests: the game data reader reads battle_data.tsv and the icon folders again now (GameData.h)
        {
            // 1 read again and swapped in (generation moves on), 0 nothing to read (no ROM folder yet, no
            // battle_data.tsv), -1 the file doesn't read whole (the old tables stay)
            const int r = duo_data_reload_now();
            QJsonObject o{{"result", r > 0 ? "swapped" : r == 0 ? "nothing" : "refused"}, {"generation", qint64(duo_data_generation())}};
            if (char* e = duo_data_last_error())
            {
                o["error"] = QString::fromUtf8(e);
                duo_string_free(e);
            }
            req->reply.set_value(answer(o));
        }
        else if (cmd == "touch_screen") { inst->appShell.requestTouchToggle(); req->reply.set_value(answer({})); }   // as the Touch screen button
        else if (cmd == "settings") { inst->appShell.openSettings(c["tab"].toInt(0)); req->reply.set_value(answer({})); }   // tests: the Settings page
        else if (cmd == "end_test") { inst->appShell.endTestBattleNow(); req->reply.set_value(answer({})); }   // "End test battle"
        else if (cmd == "dev_room") { inst->appShell.devRoom(!c["leave"].toBool()); req->reply.set_value(answer({})); }   // tests: as the menu's Dev room
        else if (cmd == "jump")   // the event editor's "Jump here": story values set, then a warp (devjump.h)
        {
            // {zone, x, z, dir, badges (-1 keep), give: [species, species], level, sets: [[id, value], ...]}
            std::vector<u16> w = {u16(c["zone"].toInt()), u16(c["x"].toInt()), u16(c["z"].toInt()), u16(c["dir"].toInt(0)),
                                  u16(c["badges"].toInt(-1)), 0, 0, 0, u16(c["level"].toInt(5)), 0};
            const QJsonArray give = c["give"].toArray(), sets = c["sets"].toArray();
            for (int i = 0; i < 2 && i < give.size(); i++) w[6 + i] = u16(give[i].toInt());
            int n = 0;
            for (const QJsonValue& v : sets)
            {
                if (n == 128) break;
                const QJsonArray p = v.toArray();
                w.push_back(u16(p[0].toInt()));
                w.push_back(u16(p[1].toInt()));
                n++;
            }
            w[5] = u16(n);
            inst->appShell.jumpTo(w);
            req->reply.set_value(sets.size() > 128 ? failure("only 128 story values fit: the rest were left out") : answer({{"sets", n}}));
        }
        else if (cmd == "type")   // the name screen: letters typed on the game's keyboard (as the PC keyboard does), enter = OK;
                                  // key = one key by its name ("Esc", "D", "Left": QKeySequence's), first
        {
            bool ok = true;
            if (c.contains("key"))
            {
                const QKeySequence k = QKeySequence::fromString(c["key"].toString());
                ok = !k.isEmpty() && inst->appShell.typeKey(QString(), k[0].key());
            }
            const QString t = c["text"].toString();
            if (!t.isEmpty()) ok = inst->appShell.typeKey(t, 0) && ok;
            if (c["backspace"].toInt() > 0) for (int i = 0; i < c["backspace"].toInt(); i++) ok = inst->appShell.typeKey("", Qt::Key_Backspace) && ok;
            if (c["enter"].toBool()) ok = inst->appShell.typeKey("", Qt::Key_Return) && ok;
            req->reply.set_value(ok ? answer({}) : failure("no name screen"));
        }
        else if (cmd == "capture")   // the next n frames' top screen as the renderer drew it (F10's burst; the run's debug folder, *-frames)
        {
            Capture(std::max(1, std::min(600, c["frames"].toInt(120))));
            req->reply.set_value(answer({}));
        }
        else if (cmd == "route_dex" && c.contains("forget"))   // tests: a place walked through counts as never visited (its first visit again: the route Pokedex's NEW)
        {
            inst->appShell.forgetPlace(c["forget"].toString().toStdString());
            req->reply.set_value(answer({}));
        }
        else if (cmd == "route_dex") { inst->appShell.toggleRouteDex(); req->reply.set_value(answer({})); }   // opens / closes it
        else if (cmd == "town_map")   // our Town Map over the map (fly: choosing where to fly; again closes it); choice: the place chosen in fly mode, once
        {
            if (c["choice"].toBool())
            {
                TownMap::FlyChoice fc;
                const bool got = TownMap::TakeFlyChoice(fc);
                req->reply.set_value(answer({{"choice", got ? QJsonValue(QJsonObject{{"zone", fc.zone}, {"row", fc.row}, {"name", QString::fromStdString(fc.name)}}) : QJsonValue()}}));
            }
            else { inst->appShell.openTownMap(c["fly"].toBool()); req->reply.set_value(answer({})); }
        }
        else if (cmd == "test_wild")   // a wild battle against `species` at `level` (as "Test battles")
        {
            if (c["mine"].toBool() || c["list"].toBool())   // as the list's As mine / Fight buttons
                inst->appShell.testWildFromList(u16(c["species"].toInt()), c["mine"].toBool());
            else inst->appShell.testWild(u16(c["species"].toInt()), u16(c["level"].toInt(30)));
            req->reply.set_value(answer({}));
        }
        else if (cmd == "coop")
        {
            QString err = inst->appShell.controlCoop(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        else if (cmd == "boost_party")
        {
            int n = inst->appShell.testBoostParty(nds, c["level"].toInt(10), c["lead"].toInt(0));
            req->reply.set_value(n ? answer({{"edited", n}}) : failure("no party Pokemon found"));
        }
        else if (cmd == "grow_party")   // tests only: every party copy filled to `count` with copies of its members (same PIDs)
        {
            const u32 want = std::clamp(c["count"].toInt(3), 1, 6);
            int n = 0;
            for (u32 o : GameData::FindParties(nds))
            {
                u8* base = nds->MainRAM + o;
                u32 have;
                memcpy(&have, base + 4, 4);
                if (have < 1 || have >= want) continue;
                for (u32 k = have; k < want; k++) memcpy(base + 8 + k * 220, base + 8 + (k % have) * 220, 220);
                memcpy(base + 4, &want, 4);
                n++;
            }
            req->reply.set_value(n ? answer({{"edited", n}}) : failure("no party to grow"));
        }
        else if (cmd == "fx")   // tests: a screen effect now (IronFx.h): effect "mega" / "leave"; mega: side 0 ours / 1 foe, slot 0 left / 1 right, single
        {
            const QString effect = c["effect"].toString("mega");
            if (effect == "leave")
            {
                // a trainer leaving (IronLeave.h): style "time" / "rift" at dx / dz / dh tiles from the player
                const int style = c["style"].toString("time") == "rift" ? 2 : 1;
                IronLeave::Test(style, float(c["dx"].toDouble(0)), float(c["dz"].toDouble(-2)), float(c["dh"].toDouble(0)));
                if (c["sound"].toBool(true)) inst->ironMusic.playSe(nds, IronLeave::SoundName(style), 1.0f);
                req->reply.set_value(IronFx::BattleEffects() ? answer({}) : failure("battle effects are off (Settings, Video)"));
            }
            else if (effect != "mega") req->reply.set_value(failure("unknown effect (mega, leave)"));
            else
            {
                IronFx::StartMega(c["side"].toInt(1), c["slot"].toInt(0), c["single"].toBool(true), false);
                req->reply.set_value(IronFx::BattleEffects() ? answer({}) : failure("battle effects are off (Settings, Video)"));
            }
        }
        else if (cmd == "battle_effects")   // tests: Settings, Video "Battle effects" for this run (not saved)
        {
            IronFx::SetBattleEffects(c["on"].toBool(true));
            req->reply.set_value(answer({{"on", IronFx::BattleEffects()}}));
        }
        else if (cmd == "affix_act")   // tests: the battle's screen is told that an affix acts, as the engine tells it
                                       // {mon, affix, ours, changed: a bit for each ID, spent}
        {
            inst->appShell.testAffixAct({c["mon"].toInt(), c["affix"].toInt(), c["ours"].toBool(true), uint32_t(c["changed"].toInt()), c["spent"].toBool()});
            req->reply.set_value(answer({}));
        }
        else if (cmd == "sprite_boxes")   // tests: the battle sprites' screen boxes (BattlePanel::spriteBoxes)
        {
            BattlePanel::SpriteBox b[BattlePanel::SpriteSlots];
            BattlePanel::spriteBoxes(nds, b);
            QJsonArray a;
            for (int i = 0; i < BattlePanel::SpriteSlots; i++)
                if (b[i].n) a.append(QJsonObject{{"slot", i}, {"n", b[i].n}, {"box", QJsonArray{b[i].x0, b[i].y0, b[i].x1, b[i].y1}}});
            req->reply.set_value(answer({{"sprites", a}}));
        }
        else if (cmd == "season_card") { inst->appShell.forceSeasonCard(c["season"].toInt(0), c["hold"].toBool(false)); req->reply.set_value(answer({})); }   // tests: the season card for season 0-3 (-1 closes it; PlaceBanner.h)
        else if (cmd == "beaten_for_now")   // "You've beaten Duotone - for now!" (screen 95): show / cheren / reset / auto
        {
            const QString err = inst->appShell.beatenControl(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        else if (cmd == "pocket")   // tests: the store file beside the save (PocketControl below)
        {
            QJsonObject o;
            const QString err = PocketControl(inst, c, o);
            req->reply.set_value(err.isEmpty() ? answer(o) : failure(err));
        }
        else if (cmd == "bianca")   // Bianca's lesson (BiancaLesson.h): deck / reset / arm / auto / champion_any
        {
            const QString err = inst->appShell.biancaControl(c);
            req->reply.set_value(err.isEmpty() ? answer({}) : failure(err));
        }
        else if (cmd == "field_popups") { inst->appShell.setFieldPopups(c["on"].toBool(true)); req->reply.set_value(answer({})); }   // tests: the field popups on / off (not saved)
        else if (cmd == "turbo") { inst->appShell.setTurbo(c["on"].toBool()); req->reply.set_value(answer({})); }   // full speed, no sound
        else if (cmd == "fastforward")
        {
            inst->fastForward.switchTo(c["on"].toBool());
            req->reply.set_value(answer({}));
        }
        else if (cmd == "stick")
        {
            // tests (IronStick.h, tools/debug/analog_stick.py): a stick position {x, y} (-1 .. 1,
            // x right / y down) and / or D-pad keys {pad: [...]} held as a player holds them, through
            // the stick / fast-forward shaping (`press` goes round it); {scroll: y}: the stick that doesn't walk; {off: true}
            // lets go of all.
            // Settings for this run (not saved): stick, side, deadzone, strength, exact_ff
            inst->ironTestStickOwned = true;   // (the machine's own controller is ignored from now on)
            if (c["off"].toBool()) { inst->ironTestStick = false; inst->ironTestPad = 0; inst->ironTestScroll = 0; }
            if (c.contains("scroll")) inst->ironTestScroll = int(std::lround(std::clamp(c["scroll"].toDouble(), -1.0, 1.0) * 1000));
            if (c.contains("x") || c.contains("y"))
            {
                inst->ironTestStickX = int(std::lround(std::clamp(c["x"].toDouble(), -1.0, 1.0) * 1000));
                inst->ironTestStickY = int(std::lround(std::clamp(c["y"].toDouble(), -1.0, 1.0) * 1000));
                inst->ironTestStick = true;
            }
            if (c.contains("pad")) inst->ironTestPad = buttons(c["pad"], bad);
            IronStick::Settings st = IronStick::Current();
            if (c.contains("stick")) st.stick = c["stick"].toBool();
            if (c.contains("side")) st.side = c["side"].toInt();
            if (c.contains("deadzone")) st.deadzone = float(c["deadzone"].toDouble());
            if (c.contains("strength")) st.strength = c["strength"].toBool();
            if (c.contains("exact_ff")) st.exactFF = c["exact_ff"].toBool();
            IronStick::Set(st);
            req->reply.set_value(bad.isEmpty() ? answer({}) : failure("unknown button " + bad));
        }
        else if (cmd == "touch")
        {
            // tests (docs/CONTROLLER.md "The on-screen stick"): fingers on the window as a touch
            // event brings them (ScreenPanel::fingers: on-screen buttons, the stick, overlays):
            // {points: [{id, x, y, state: down|move|up}], end: bool (every finger up)};
            // {show: bool} shows the phone's on-screen controls on a PC (as IRON_TOUCH_CONTROLS);
            // {touch_stick: 0|1|2, touch_look: 0|1, touch_solid: bool} settings for this run (not saved).
            // Done on the GUI thread after the reply: wait a frame or two before reading.
            IronStick::Settings st = IronStick::Current();
            if (c.contains("touch_stick")) st.touchStick = std::clamp(c["touch_stick"].toInt(), 0, 2);
            if (c.contains("touch_look")) st.touchLook = std::clamp(c["touch_look"].toInt(), 0, 1);
            if (c.contains("touch_solid")) st.touchSolid = c["touch_solid"].toBool();
            IronStick::Set(st);
            std::vector<ScreenPanel::Finger> pts;
            for (const QJsonValue& v : c["points"].toArray())
            {
                const QJsonObject o = v.toObject();
                const QString s = o["state"].toString("move");
                pts.push_back({o["id"].toInt(), QPointF(o["x"].toDouble(), o["y"].toDouble()), s == "down", s == "up"});
            }
            const bool show = c["show"].toBool(), hasShow = c.contains("show"), end = c["end"].toBool();
            const bool any = !pts.empty() || end;
            MainWindow* win = inst->getMainWindow();
            QMetaObject::invokeMethod(win, [win, pts, show, hasShow, end, any]() {
                if (!win->panel) return;
                if (hasShow) win->panel->setTouchControlsShown(show);
                if (any) win->panel->fingers(pts, end, !end);
            }, Qt::QueuedConnection);
            req->reply.set_value(answer({}));
        }
        else if (cmd == "window_key")   // {key: "1", down: bool, with: "Shift", repeat: true, no_focus: true}: a key of the PC keyboard, through the window's own key events
        {                               // (the player's mapping and the shortcuts decide; "type" and "panel" skip both; no_focus: with no widget focused, as in a window never in front)
            static const QHash<QString, int> alone{{"Shift", Qt::Key_Shift}, {"Ctrl", KeyBindings::ControlKey()}, {"Alt", Qt::Key_Alt}};
            static const QHash<QString, int> held{{"Shift", Qt::ShiftModifier}, {"Ctrl", KeyBindings::ControlHeld()}, {"Alt", Qt::AltModifier}};   // (a Mac's Control)
            const QKeySequence k = QKeySequence::fromString(c["key"].toString());   // (it names no modifier by itself: `alone`)
            MainWindow* win = inst->getMainWindow();
            const int key = alone.value(c["key"].toString(), k.isEmpty() ? 0 : int(k[0].key()));
            const Qt::KeyboardModifiers with = QFlag(held.value(c["with"].toString(), 0));   // (held with it, as Qt says of a real one)
            const auto type = c["down"].toBool(true) ? QEvent::KeyPress : QEvent::KeyRelease;
            if (!key || !win) req->reply.set_value(failure("no such key, or no window"));
            else QMetaObject::invokeMethod(win, [win, key, type, with, nowhere = c["no_focus"].toBool(), again = c["repeat"].toBool(), req]() {
                if (QWidget* focused = win->focusWidget(); nowhere && focused) focused->clearFocus();
                QKeyEvent e(type, key, with, key < 0x80 ? QString(QChar(key)).toLower() : QString(), again);
                QWidget* to = win->focusWidget();   // (as Qt does: the widget with the focus first, then the window)
                QCoreApplication::sendEvent(to ? to : win, &e);
                req->reply.set_value(answer({}));
            }, Qt::QueuedConnection);
        }
        else if (cmd == "window_focus_lost")   // another window takes the keyboard (a dialog of ours), as the panel hears of it
        {
            MainWindow* win = inst->getMainWindow();
            if (!win) req->reply.set_value(failure("no window"));
            else QMetaObject::invokeMethod(win, [win, req]() {
                QFocusEvent e(QEvent::FocusOut);
                if (win->panel) QCoreApplication::sendEvent(win->panel, &e);
                req->reply.set_value(win->panel ? answer({}) : failure("no panel"));
            }, Qt::QueuedConnection);
        }
        else if (cmd == "window_close")   // tests: the player closes the window (a question may come up first: "question"). {before}: what the player does just before (askedBeforeClosing); {then}: what the system says right after (toldAfterClosing); {pause_lost_focus}: that setting first, in every window
        {
            QMetaObject::invokeMethod(inst->getMainWindow(), [win = inst->getMainWindow(), before = c["before"].toArray(), then = c["then"].toArray(), pause = c["pause_lost_focus"]]() {
                if (pause.isBool())
                {
                    Config::GetGlobalTable().SetBool("PauseLostFocus", pause.toBool());
                    for (QWidget* w : QApplication::topLevelWidgets())
                        if (auto* open = qobject_cast<MainWindow*>(w); open && open->getEmuInstance())
                            QMetaObject::invokeMethod(open, "onUpdateInterfaceSettings", Qt::DirectConnection);
                }
                for (const auto what : before) askedBeforeClosing(win, what.toString());
                if (!win->close()) return;
                for (const auto what : then) toldAfterClosing(win, what.toString());
            }, Qt::QueuedConnection);
            req->reply.set_value(answer({{"before", c["before"].toArray()}, {"then", c["then"].toArray()}}));
        }
        else if (cmd == "menu_pick")   // tests: {entry}: the player picks the window's menu entry that begins so (a question may come up: "question")
        {
            QMetaObject::invokeMethod(inst->getMainWindow(), [req, win = inst->getMainWindow(), entry = c["entry"].toString()]() {
                QAction* found = nullptr;
                for (QAction* a : win->findChildren<QAction*>())
                    if (!found && a->isEnabled() && a->text().remove('&').startsWith(entry)) found = a;
                req->reply.set_value(found ? answer({}) : failure("no such menu entry"));
                if (found) found->trigger();   // (after the answer: it may wait for a question's)
            }, Qt::QueuedConnection);
        }
        else if (cmd == "window_drop")   // tests: {path}: the player drops that file on the window (a question may come up: "question")
        {
            QMetaObject::invokeMethod(inst->getMainWindow(), [req, win = inst->getMainWindow(), path = c["path"].toString()]() {
                req->reply.set_value(answer({}));   // (before the drop: it may wait for a box's button)
                QMimeData file;
                file.setUrls({QUrl::fromLocalFile(path)});
                QDropEvent e(QPointF(win->width() / 2.0, win->height() / 2.0), Qt::CopyAction, &file, Qt::LeftButton, Qt::NoModifier);
                static_cast<QObject*>(win)->event(&e);   // (Qt keeps back a drop that no drag began)
            }, Qt::QueuedConnection);
        }
        else if (cmd == "question")   // tests: the message box that is up -> {text, buttons} ({} none); {press}: that button of it
        {
            QMetaObject::invokeMethod(qApp, [req, press = c["press"].toString()]() {
                auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                QJsonArray names;
                QAbstractButton* pressed = nullptr;
                for (QAbstractButton* b : box ? box->buttons() : QList<QAbstractButton*>())
                {
                    names.append(b->text());
                    if (b->text() == press) pressed = b;
                }
                if (!press.isEmpty() && !pressed) req->reply.set_value(failure("no such button is up"));
                else req->reply.set_value(answer(box ? QJsonObject{{"text", box->text()}, {"buttons", names}} : QJsonObject{}));
                if (pressed) pressed->click();   // (after the answer: it may close Duotone)
            }, Qt::QueuedConnection);
        }
        else if (cmd == "virtual_pad")   // a pretend SDL controller, read as a plugged-in one is: {attach: true, [vendor, product: USB, buttons, name, known: false: not one SDL knows, mapping: SDL's description of it]}, {button: n, down: bool},
        {                                // {axis: n, value: -32768..32767} (its own numbers: SDL's GameController ones, but a Switch pad's face buttons are by place), {detach: true}
            req->reply.set_value(virtualPad(inst, c) ? answer({}) : failure(QString("virtual pad: ") + SDL_GetError()));
        }
        else if (cmd == "window_hover")   // {x, y} in window pixels: the mouse there, no button down, through the window's own mouse events. {then: [[x, y], ...]}: on to those at once; {touch: true}: as Qt sends a finger's touch; {leave: true}: out of the window
        {
            MainWindow* win = inst->getMainWindow();
            std::vector<QPointF> way;
            if (c.contains("x")) way.emplace_back(c["x"].toDouble(), c["y"].toDouble());
            for (const QJsonValue& to : c["then"].toArray()) way.emplace_back(to[0].toDouble(), to[1].toDouble());
            const bool leave = c["leave"].toBool();
            const auto source = c["touch"].toBool() ? Qt::MouseEventSynthesizedByQt : Qt::MouseEventNotSynthesized;
            if (!win) req->reply.set_value(failure("no window"));
            else QMetaObject::invokeMethod(win, [win, way, leave, source, req]() {
                for (const QPointF& at : win->panel ? way : std::vector<QPointF>())
                {
                    QMouseEvent e(QEvent::MouseMove, at, at, win->panel->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier, source);
                    QCoreApplication::sendEvent(win->panel, &e);
                }
                if (win->panel && leave)
                {
                    QEvent e(QEvent::Leave);
                    QCoreApplication::sendEvent(win->panel, &e);
                }
                req->reply.set_value(win->panel ? answer({}) : failure("no panel"));
            }, Qt::QueuedConnection);
        }
        else if (cmd == "stick_state")
        {
            QJsonObject o = IronStick::DebugState(instance);
            o["frame"] = double(nds->NumFrames);
            o["scroll"] = QJsonObject{{"y", inst->ironScroll}, {"taken", inst->ironScrollTaken}};   // the stick that doesn't walk
            o["fps"] = inst->curFPS;
            o["fast_forward"] = inst->ironFastForward.load();
            o["fast_forward_fps"] = inst->fastForward.fps();   // the speed it has, on or off (`fps`: what runs now)
            o["ds_held"] = int(~inst->ironInputMask() & 0xFFF);   // the DS buttons held, bit 0 = A (GBATEK's order), as the game gets them: none while a menu has them
            QJsonArray hotkeys;
            for (int i = 0; i < HK_MAX; i++)
                if (inst->ironHotkeys() >> i & 1) hotkeys.append(KeyBindings::Info(KeyBindings::Buttons + i).config);
            o["hotkeys_held"] = hotkeys;
            {   // the window's draws (PresentPacer.h; tools/debug/menu_fps.py): how many, the gaps between the last ones
                const PresentPacer::Gaps g = inst->presentPacer.gaps();
                o["present"] = QJsonObject{{"draws", double(g.draws)}, {"gaps", g.n}, {"median_ms", g.medianMs}, {"p95_ms", g.p95Ms}, {"max_ms", g.maxMs}};
            }
            o["touch_mask"] = int(inst->touchInputMask);   // the on-screen buttons held (active low, 0xFFF = none)
            if (MainWindow* win = inst->getMainWindow(); win && win->panel)
            {
                o["panel"] = QJsonArray{win->panel->width(), win->panel->height()};
                o["on_screen"] = win->panel->touchControlsState();   // (the on-screen buttons' look and places)
            }
            req->reply.set_value(answer(o));
        }
        else if (cmd == "android_pad")
        {
            // tests (docs/CONTROLLER.md "Android"): what DuotoneActivity.java hands over through JNI,
            // on any build: {axes: [lx, ly, rx, ry, hx, hy, lt, rt]}, {key: <KEYCODE_*>, down: bool},
            // {devices: n, name}, {by_label, hides_touch} (settings for this run, not saved).
            // The phone's own path from Android's events: `adb shell input gamepad keyevent ...`.
            if (c.contains("axes"))
            {
                const QJsonArray a = c["axes"].toArray();
                auto v = [&](int i) { return i < a.size() ? float(std::clamp(a[i].toDouble(), -1.0, 1.0)) : 0.f; };
                IronStick::PadAxes(v(0), v(1), v(2), v(3), v(4), v(5), v(6), v(7));
            }
            bool known = true;
            if (c.contains("key")) known = IronStick::PadKey(c["key"].toInt(), c["down"].toBool(true));
            if (c.contains("devices")) IronStick::PadDevices(c["devices"].toInt(), c["name"].toString());
            IronStick::Settings st = IronStick::Current();
            if (c.contains("by_label")) st.padByLabel = c["by_label"].toBool();
            if (c.contains("hides_touch")) st.padHidesTouch = c["hides_touch"].toBool();
            IronStick::Set(st);
            req->reply.set_value(known ? answer(IronStick::DebugState(instance)) : failure("not a controller key"));
        }
        else if (cmd == "ff_speed")   // tests: the fast-forward speed (fps; 120 = 2x .. 1000 = Max) for this run
        {
            inst->fastForward.pick(c["fps"].toDouble(240));
            req->reply.set_value(answer({}));
        }
        else if (cmd == "crash_now")
        {
            // Duotone crash reports' tests (Duotone docs/CRASH_REPORTS.md "The developer's crash now
            // switch"; tools/debug/crash_paths.py): one way of dying, taken at the next frame or on
            // the GUI thread. The reply comes first (the app may be gone a moment later).
            const std::string kind = c["kind"].toString().toStdString();
            const std::string why = CrashNow::Check(kind);
            req->reply.set_value(why.empty() ? answer({{"kind", QString::fromStdString(kind)}}) : failure(QString::fromStdString(why)));
            if (why.empty()) CrashNow::Queue(kind);
        }
        else if (cmd == "duoreport")
        {
            // Duotone crash reports' tests: a report folder ("dir"; default: write one now) made
            // into a .duoreport with a note, as Send does (DuoReport.h)
            std::string dir = c["dir"].toString().toStdString();
            if (dir.empty()) dir = IronDebug::Report(instance, "manual", "requested by a test script");
            DuoReport::About about{dir, c.contains("kind") ? c["kind"].toString().toStdString() : "manual",
                                   c["note"].toString().toStdString(), emuDirectory.toStdString()};
            std::string error;
            const std::string path = dir.empty() ? std::string() : DuoReport::Make(about, error);
            req->reply.set_value(path.empty() ? failure(QString::fromStdString(dir.empty() ? "no report written" : error))
                                              : answer({{"path", QString::fromStdString(path)},
                                                        {"summary", QString::fromStdString(DuoReport::SummaryJson(about))}}));
        }
        else if (cmd == "report")
        {
            std::string dir = IronDebug::Report(instance, c.contains("reason") ? c["reason"].toString().toStdString() : "manual", "requested by a test script");
            req->reply.set_value(dir.empty() ? failure("no report written") : answer({{"dir", QString::fromStdString(dir)}}));
        }
        else if (cmd == "battle_logs")
        {
            // Engine 11: the kept engine battles; with "dir" also written there as battle-N.json
            QJsonObject out;
            if (c.contains("dir")) out["saved"] = IronEngine::SaveBattleLogs(c["dir"].toString().toStdString());
            out["battles"] = QJsonDocument::fromJson(QByteArray::fromStdString(IronEngine::BattleLogsJson())).array();
            req->reply.set_value(answer(out));
        }
        else req->reply.set_value(failure("unknown command " + cmd));
    }
}
}  // namespace

void Paused(int instance, EmuInstance* inst, NDS* nds)
{
    // (the others count frames, or read a game that should be running: they wait for the game to go on)
    static const QSet<QString> answered{"window_state", "window_key", "virtual_pad", "stick_state", "report_page", "ui_look", "window_size", "save_file", "question"};
    Port* port = portOf(instance);
    if (!port) return;
    std::deque<std::shared_ptr<Request>> now, later;
    {
        std::lock_guard<std::mutex> lock(port->mutex);
        for (auto& req : port->queue) (answered.contains(req->cmd["cmd"].toString()) ? now : later).push_back(req);
        port->queue.swap(later);
    }
    u32 noKeys = 0xFFF;   // (the game reads none now)
    runCommands(instance, inst, nds, noKeys, port, now);
}

void Frame(int instance, EmuInstance* inst, NDS* nds, u32& inputMask)
{
    captureFrame(instance, inst, nds);
    recordFrame(instance, inst, nds);
    Port* port = portOf(instance);
    if (!port) return;
    if (!port->started)
    {
        port->started = true;
        // (IRON_CONTROL_PORT moves the base: test windows use another one than the player's own)
        const char* base = getenv("IRON_CONTROL_PORT");
        std::thread(serve, instance, (base ? atoi(base) : 7790) + instance).detach();
    }
    std::deque<std::shared_ptr<Request>> incoming;
    {
        std::lock_guard<std::mutex> lock(port->mutex);
        incoming.swap(port->queue);
    }
    runCommands(instance, inst, nds, inputMask, port, incoming);
    // the running ones
    u32 held = port->holdMask;
    bool touching = false;
    int tx = 0, ty = 0;
    for (auto it = port->ops.begin(); it != port->ops.end();)
    {
        bool done = false;
        if (!it->kind.isEmpty())   // go / pace
        {
            if (it->after >= 0)
            {
                // over: a few frames with nothing held, so the last step ends before the answer
                if (it->after-- == 0) { it->req->reply.set_value(answer(it->result)); done = true; }
            }
            else
            {
                const AppShell::FieldInfo f = inst->appShell.fieldInfo(nds);
                const u32 keys = it->kind == "go" ? stepGo(*it, f) : stepPace(*it, f);
                if (it->result.isEmpty() && --it->frames <= 0) { it->result = where(f); it->result["result"] = "timeout"; }
                if (!it->result.isEmpty())
                {
                    it->result["idx"] = it->idx;
                    it->after = it->result["result"].toString() == "arrived" ? 10 : 0;
                }
                else held |= keys;
            }
            if (done && it->turbo && --port->turboOps == 0) inst->appShell.setTurbo(port->turboPrev);
        }
        else if (!it->until.isEmpty())
        {
            bool met;
            const QString& w = it->until;
            if (w == "free" || w == "at" || w == "map" || w == "battle" || w == "not battle")
            {
                // the cheap ones from the field info (the full state, built as JSON, cost frames a second)
                const AppShell::FieldInfo f = inst->appShell.fieldInfo(nds);
                const bool free = f.field && !f.battle && !f.loaded && f.zone >= 0 && !f.dialogue && !f.fading;
                met = w == "free" ? free : w == "at" ? free && f.zone == it->atZone && f.x == it->atX && f.z == it->atZ
                    : w == "map" ? f.field && !f.battle : w == "battle" ? f.battle : !f.battle;
            }
            else met = untilMet(*it, inst->appShell.controlState(nds), nds);
            it->calm = met ? it->calm + 1 : 0;
            if (it->calm >= it->settle) { it->req->reply.set_value(answer({{"frames_left", it->frames}})); done = true; }
            else if (--it->frames <= 0) { it->req->reply.set_value(failure("timed out waiting for " + it->until)); done = true; }
            if (done && it->turbo && --port->turboOps == 0) inst->appShell.setTurbo(port->turboPrev);
        }
        else
        {
            held |= it->mask;
            if (it->touch) { touching = true; tx = it->tx; ty = it->ty; }
            if (--it->frames <= 0) { it->req->reply.set_value(answer({})); done = true; }
        }
        it = done ? port->ops.erase(it) : it + 1;
    }
    inputMask &= ~held;   // active low
    static bool wasTouching[8] = {};
    if (touching) inst->touchScreen(tx, ty);
    else if (wasTouching[instance & 7]) inst->releaseScreen();
    wasTouching[instance & 7] = touching;
}
}  // namespace IronControl
