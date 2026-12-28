/*
    Duotone Android build: implementation of the SDL2 stand-in (see SDL2/SDL.h).
    GPL-3.0, same as melonDS.
*/

#include "SDL2/SDL.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <thread>

#include <QAudioFormat>
#include <QAudioSink>
#include <QCoreApplication>
#include <QIODevice>
#include <cstdlib>
#include <QMediaDevices>
#include <QMetaObject>
#include <QThread>

struct SDL_mutex { std::recursive_mutex m; };
struct SDL_cond { std::condition_variable_any c; };

int SDL_Init(Uint32) { return 0; }
int SDL_InitSubSystem(Uint32) { return 0; }
void SDL_Quit() {}
SDL_bool SDL_SetHint(const char*, const char*) { return SDL_TRUE; }
const char* SDL_GetError() { return "not available on Android"; }
int SDL_SetError(const char*, ...) { return -1; }
void SDL_free(void* mem) { free(mem); }
void SDL_GetVersion(SDL_version* ver) { *ver = {}; }
void SDL_Delay(Uint32 ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
Uint64 SDL_GetPerformanceCounter()
{
    return (Uint64)std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
Uint64 SDL_GetPerformanceFrequency() { return 1000000000ull; }
void SDL_EnableScreenSaver() {}
void SDL_DisableScreenSaver() {}

SDL_mutex* SDL_CreateMutex() { return new SDL_mutex; }
void SDL_DestroyMutex(SDL_mutex* m) { delete m; }
int SDL_LockMutex(SDL_mutex* m) { if (m) m->m.lock(); return 0; }
int SDL_UnlockMutex(SDL_mutex* m) { if (m) m->m.unlock(); return 0; }
SDL_cond* SDL_CreateCond() { return new SDL_cond; }
void SDL_DestroyCond(SDL_cond* c) { delete c; }
int SDL_CondSignal(SDL_cond* c) { if (c) c->c.notify_one(); return 0; }
int SDL_CondWaitTimeout(SDL_cond* c, SDL_mutex* m, Uint32 ms)
{
    // like SDL: called with the mutex locked once; waits and relocks it
    auto r = c->c.wait_for(m->m, std::chrono::milliseconds(ms));
    return r == std::cv_status::timeout ? SDL_MUTEX_TIMEDOUT : 0;
}

void* SDL_LoadObject(const char* file) { return dlopen(file, RTLD_NOW); }
void* SDL_LoadFunction(void* handle, const char* name) { return handle ? dlsym(handle, name) : nullptr; }
void SDL_UnloadObject(void* handle) { if (handle) dlclose(handle); }

// --- audio: one output device through Qt Multimedia, pulling from SDL's callback -------------
namespace
{
class CallbackDevice : public QIODevice
{
public:
    SDL_AudioSpec spec {};
    std::atomic<bool> paused {true};
    std::mutex lock;   // held around each callback: SDL_LockAudioDevice waits for it, as SDL's does

    qint64 readData(char* data, qint64 maxlen) override
    {
        int frame = spec.channels * 2;
        // hand Qt about one SDL buffer at a time, whole frames only
        qint64 len = std::min<qint64>(maxlen, (qint64)spec.samples * frame);
        len -= len % frame;
        if (len <= 0) return 0;
        if (paused || !spec.callback) memset(data, 0, (size_t)len);
        else
        {
            std::lock_guard<std::mutex> g(lock);
            spec.callback(spec.userdata, (Uint8*)data, (int)len);
        }
        return len;
    }
    qint64 writeData(const char*, qint64) override { return -1; }
    qint64 bytesAvailable() const override { return (qint64)spec.samples * spec.channels * 2 + QIODevice::bytesAvailable(); }
    bool isSequential() const override { return true; }
};

CallbackDevice* g_device = nullptr;
QAudioSink* g_sink = nullptr;

// Qt audio objects belong to the GUI thread
template <typename F> void OnGuiThread(F f)
{
    QCoreApplication* app = QCoreApplication::instance();
    if (!app || QThread::currentThread() == app->thread()) f();
    else QMetaObject::invokeMethod(app, f, Qt::BlockingQueuedConnection);
}
}

int SDL_GetNumAudioDevices(int iscapture) { return iscapture ? 0 : 1; }
const char* SDL_GetAudioDeviceName(int, int iscapture) { return iscapture ? nullptr : "Default"; }

SDL_AudioDeviceID SDL_OpenAudioDevice(const char*, int iscapture, const SDL_AudioSpec* desired,
                                      SDL_AudioSpec* obtained, int)
{
    if (iscapture || !desired || g_device) return 0;   // no microphone on Android
    SDL_AudioSpec spec = *desired;
    spec.format = AUDIO_S16LSB;
    if (!spec.channels) spec.channels = 2;
    if (!spec.samples) spec.samples = 1024;
    if (obtained) *obtained = spec;
    OnGuiThread([&]() {
        QAudioFormat fmt;
        fmt.setSampleRate(spec.freq);
        fmt.setChannelCount(spec.channels);
        fmt.setSampleFormat(QAudioFormat::Int16);
        g_device = new CallbackDevice;
        g_device->spec = spec;
        g_device->open(QIODevice::ReadOnly);
        g_sink = new QAudioSink(QMediaDevices::defaultAudioOutput(), fmt);
        g_sink->setBufferSize(spec.samples * spec.channels * 2 * 4);
        g_sink->start(g_device);
    });
    return g_device ? 1 : 0;
}

void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on)
{
    if (dev == 1 && g_device) g_device->paused = pause_on != 0;
}

// no callback runs between these two (the recorder's sound switches the mix over: RecorderSound.h)
void SDL_LockAudioDevice(SDL_AudioDeviceID dev)
{
    if (dev == 1 && g_device) g_device->lock.lock();
}

void SDL_UnlockAudioDevice(SDL_AudioDeviceID dev)
{
    if (dev == 1 && g_device) g_device->lock.unlock();
}

void SDL_CloseAudioDevice(SDL_AudioDeviceID dev)
{
    if (dev != 1 || !g_device) return;
    OnGuiThread([]() {
        if (g_sink) { g_sink->stop(); delete g_sink; g_sink = nullptr; }
        delete g_device;
        g_device = nullptr;
    });
}

SDL_AudioSpec* SDL_LoadWAV(const char*, SDL_AudioSpec*, Uint8**, Uint32*) { return nullptr; }
void SDL_FreeWAV(Uint8*) {}
int SDL_BuildAudioCVT(SDL_AudioCVT* cvt, SDL_AudioFormat, Uint8, int, SDL_AudioFormat, Uint8, int)
{
    if (cvt) { memset(cvt, 0, sizeof(*cvt)); cvt->len_mult = 1; cvt->len_ratio = 1; }
    return -1;
}
int SDL_ConvertAudio(SDL_AudioCVT*) { return -1; }

// --- no joysticks ----------------------------------------------------------------------------
int SDL_NumJoysticks() { return 0; }
const char* SDL_JoystickNameForIndex(int) { return nullptr; }
SDL_Joystick* SDL_JoystickOpen(int) { return nullptr; }
void SDL_JoystickClose(SDL_Joystick*) {}
SDL_bool SDL_JoystickGetAttached(SDL_Joystick*) { return SDL_FALSE; }
int SDL_JoystickNumButtons(SDL_Joystick*) { return 0; }
int SDL_JoystickNumAxes(SDL_Joystick*) { return 0; }
int SDL_JoystickNumHats(SDL_Joystick*) { return 0; }
Uint8 SDL_JoystickGetButton(SDL_Joystick*, int) { return 0; }
Sint16 SDL_JoystickGetAxis(SDL_Joystick*, int) { return 0; }
Uint8 SDL_JoystickGetHat(SDL_Joystick*, int) { return 0; }
void SDL_JoystickUpdate() {}
int SDL_JoystickEventState(int) { return 0; }
SDL_bool SDL_IsGameController(int) { return SDL_FALSE; }
SDL_GameController* SDL_GameControllerOpen(int) { return nullptr; }
void SDL_GameControllerClose(SDL_GameController*) {}
SDL_bool SDL_GameControllerHasSensor(SDL_GameController*, SDL_SensorType) { return SDL_FALSE; }
int SDL_GameControllerSetSensorEnabled(SDL_GameController*, SDL_SensorType, SDL_bool) { return -1; }
int SDL_GameControllerGetSensorData(SDL_GameController*, SDL_SensorType, float*, int) { return -1; }
SDL_bool SDL_GameControllerHasRumble(SDL_GameController*) { return SDL_FALSE; }
int SDL_GameControllerRumble(SDL_GameController*, Uint16, Uint16, Uint32) { return -1; }
const char* SDL_JoystickName(SDL_Joystick*) { return nullptr; }
Uint16 SDL_JoystickGetVendor(SDL_Joystick*) { return 0; }
SDL_JoystickID SDL_JoystickInstanceID(SDL_Joystick*) { return -1; }
SDL_JoystickID SDL_JoystickGetDeviceInstanceID(int) { return -1; }
SDL_JoystickGUID SDL_JoystickGetDeviceGUID(int) { return {}; }
void SDL_JoystickGetGUIDString(SDL_JoystickGUID, char* text, int size) { if (text && size > 0) text[0] = 0; }
SDL_GameControllerType SDL_GameControllerGetType(SDL_GameController*) { return SDL_CONTROLLER_TYPE_UNKNOWN; }
SDL_bool SDL_GameControllerHasButton(SDL_GameController*, SDL_GameControllerButton) { return SDL_FALSE; }
Uint8 SDL_GameControllerGetButton(SDL_GameController*, SDL_GameControllerButton) { return 0; }
Sint16 SDL_GameControllerGetAxis(SDL_GameController*, SDL_GameControllerAxis) { return 0; }
SDL_GameControllerButtonBind SDL_GameControllerGetBindForAxis(SDL_GameController*, SDL_GameControllerAxis) { return {}; }
SDL_GameControllerButtonBind SDL_GameControllerGetBindForButton(SDL_GameController*, SDL_GameControllerButton) { return {}; }
char* SDL_GameControllerMapping(SDL_GameController*) { return nullptr; }
int SDL_GameControllerAddMapping(const char*) { return -1; }
int SDL_JoystickAttachVirtualEx(const SDL_VirtualJoystickDesc*) { return -1; }
int SDL_JoystickDetachVirtual(int) { return -1; }
SDL_bool SDL_JoystickIsVirtual(int) { return SDL_FALSE; }
int SDL_JoystickSetVirtualAxis(SDL_Joystick*, int, Sint16) { return -1; }
int SDL_JoystickSetVirtualButton(SDL_Joystick*, int, Uint8) { return -1; }
