/*
    Duotone Android build: a small stand-in for the parts of SDL2 the melonDS Qt frontend
    uses (GPL-3.0, same as melonDS).

    Real SDL2 on Android needs its own Java activity (SDLActivity), which can't share the app
    with Qt's activity. melonDS only uses SDL for mutexes, a timer, audio output, joysticks and
    loading a WAV file for the microphone, so this shim provides those: threads from the C++
    standard library, sound through Qt Multimedia (sdl_shim.cpp), and no joysticks, no audio
    capture, no WAV loading. On-screen buttons and touch replace the controller.
*/

#ifndef DUOTONE_SDL_SHIM_H
#define DUOTONE_SDL_SHIM_H

#include <cstddef>
#include <cstdint>

typedef uint8_t Uint8;
typedef int8_t Sint8;
typedef uint16_t Uint16;
typedef int16_t Sint16;
typedef uint32_t Uint32;
typedef int32_t Sint32;
typedef uint64_t Uint64;
typedef int64_t Sint64;

typedef enum { SDL_FALSE = 0, SDL_TRUE = 1 } SDL_bool;

#define SDL_INIT_AUDIO 0x00000010u
#define SDL_INIT_VIDEO 0x00000020u
#define SDL_INIT_JOYSTICK 0x00000200u
#define SDL_INIT_HAPTIC 0x00001000u
#define SDL_INIT_SENSOR 0x00008000u

#define SDL_HINT_APP_NAME "SDL_APP_NAME"
#define SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS "SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS"
#define SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS "SDL_GAMECONTROLLER_USE_BUTTON_LABELS"
#define SDL_ENABLE 1
#define SDL_MUTEX_TIMEDOUT 1
#define SDL_STANDARD_GRAVITY 9.80665f

#define SDL_HAT_UP 0x01
#define SDL_HAT_RIGHT 0x02
#define SDL_HAT_DOWN 0x04
#define SDL_HAT_LEFT 0x08

// --- core ------------------------------------------------------------------------------------
int SDL_Init(Uint32 flags);
int SDL_InitSubSystem(Uint32 flags);
void SDL_Quit();
SDL_bool SDL_SetHint(const char* name, const char* value);
const char* SDL_GetError();
int SDL_SetError(const char* fmt, ...);
void SDL_free(void* mem);
struct SDL_version { Uint8 major, minor, patch; };
void SDL_GetVersion(SDL_version* ver);
void SDL_Delay(Uint32 ms);
Uint64 SDL_GetPerformanceCounter();
Uint64 SDL_GetPerformanceFrequency();
void SDL_EnableScreenSaver();
void SDL_DisableScreenSaver();

// --- threads (SDL mutexes are recursive) -----------------------------------------------------
struct SDL_mutex;
struct SDL_cond;
SDL_mutex* SDL_CreateMutex();
void SDL_DestroyMutex(SDL_mutex* m);
int SDL_LockMutex(SDL_mutex* m);
int SDL_UnlockMutex(SDL_mutex* m);
SDL_cond* SDL_CreateCond();
void SDL_DestroyCond(SDL_cond* c);
int SDL_CondSignal(SDL_cond* c);
int SDL_CondWaitTimeout(SDL_cond* c, SDL_mutex* m, Uint32 ms);

// --- shared libraries ------------------------------------------------------------------------
void* SDL_LoadObject(const char* file);
void* SDL_LoadFunction(void* handle, const char* name);
void SDL_UnloadObject(void* handle);

// --- audio -----------------------------------------------------------------------------------
typedef Uint16 SDL_AudioFormat;
#define AUDIO_S16LSB 0x8010
#define AUDIO_S16SYS AUDIO_S16LSB
#define SDL_AUDIO_ALLOW_FREQUENCY_CHANGE 0x00000001
typedef Uint32 SDL_AudioDeviceID;
typedef void (*SDL_AudioCallback)(void* userdata, Uint8* stream, int len);

struct SDL_AudioSpec
{
    int freq;
    SDL_AudioFormat format;
    Uint8 channels;
    Uint8 silence;
    Uint16 samples;
    Uint16 padding;
    Uint32 size;
    SDL_AudioCallback callback;
    void* userdata;
};

struct SDL_AudioCVT
{
    int needed;
    SDL_AudioFormat src_format, dst_format;
    double rate_incr;
    Uint8* buf;
    int len, len_cvt, len_mult;
    double len_ratio;
};

int SDL_GetNumAudioDevices(int iscapture);
const char* SDL_GetAudioDeviceName(int index, int iscapture);
SDL_AudioDeviceID SDL_OpenAudioDevice(const char* device, int iscapture, const SDL_AudioSpec* desired,
                                      SDL_AudioSpec* obtained, int allowed_changes);
void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on);
void SDL_LockAudioDevice(SDL_AudioDeviceID dev);
void SDL_UnlockAudioDevice(SDL_AudioDeviceID dev);
void SDL_CloseAudioDevice(SDL_AudioDeviceID dev);
SDL_AudioSpec* SDL_LoadWAV(const char* file, SDL_AudioSpec* spec, Uint8** audio_buf, Uint32* audio_len);
void SDL_FreeWAV(Uint8* audio_buf);
int SDL_BuildAudioCVT(SDL_AudioCVT* cvt, SDL_AudioFormat src_format, Uint8 src_channels, int src_rate,
                      SDL_AudioFormat dst_format, Uint8 dst_channels, int dst_rate);
int SDL_ConvertAudio(SDL_AudioCVT* cvt);

// --- joysticks / controllers (none on Android: touch controls instead) ------------------------
struct SDL_Joystick;
struct SDL_GameController;
typedef Sint32 SDL_JoystickID;
struct SDL_JoystickGUID { Uint8 data[16]; };
#define SDL_JOYSTICK_AXIS_MIN -32768
typedef enum { SDL_JOYSTICK_TYPE_UNKNOWN, SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_JOYSTICK_TYPE_FLIGHT_STICK = 4 } SDL_JoystickType;

// The numbers are SDL2's own: EmuInstanceInput.cpp checks KeyBindings' against them as it compiles.
typedef enum
{
    SDL_CONTROLLER_TYPE_UNKNOWN, SDL_CONTROLLER_TYPE_XBOX360, SDL_CONTROLLER_TYPE_XBOXONE, SDL_CONTROLLER_TYPE_PS3,
    SDL_CONTROLLER_TYPE_PS4, SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO, SDL_CONTROLLER_TYPE_PS5 = 7,
    SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT = 11, SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT,
    SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR
} SDL_GameControllerType;
typedef enum
{
    SDL_CONTROLLER_AXIS_INVALID = -1, SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX,
    SDL_CONTROLLER_AXIS_RIGHTY, SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, SDL_CONTROLLER_AXIS_MAX
} SDL_GameControllerAxis;
typedef enum
{
    SDL_CONTROLLER_BUTTON_INVALID = -1, SDL_CONTROLLER_BUTTON_DPAD_UP = 11, SDL_CONTROLLER_BUTTON_MISC1 = 15,
    SDL_CONTROLLER_BUTTON_TOUCHPAD = 20, SDL_CONTROLLER_BUTTON_MAX
} SDL_GameControllerButton;
typedef enum
{
    SDL_CONTROLLER_BINDTYPE_NONE, SDL_CONTROLLER_BINDTYPE_BUTTON, SDL_CONTROLLER_BINDTYPE_AXIS, SDL_CONTROLLER_BINDTYPE_HAT
} SDL_GameControllerBindType;
struct SDL_GameControllerButtonBind
{
    SDL_GameControllerBindType bindType;
    union { int button; int axis; struct { int hat; int hat_mask; } hat; } value;
};

typedef enum { SDL_SENSOR_INVALID = -1, SDL_SENSOR_UNKNOWN, SDL_SENSOR_ACCEL, SDL_SENSOR_GYRO } SDL_SensorType;

int SDL_NumJoysticks();
const char* SDL_JoystickNameForIndex(int index);
SDL_Joystick* SDL_JoystickOpen(int index);
void SDL_JoystickClose(SDL_Joystick* j);
SDL_bool SDL_JoystickGetAttached(SDL_Joystick* j);
int SDL_JoystickNumButtons(SDL_Joystick* j);
int SDL_JoystickNumAxes(SDL_Joystick* j);
int SDL_JoystickNumHats(SDL_Joystick* j);
Uint8 SDL_JoystickGetButton(SDL_Joystick* j, int button);
Sint16 SDL_JoystickGetAxis(SDL_Joystick* j, int axis);
Uint8 SDL_JoystickGetHat(SDL_Joystick* j, int hat);
void SDL_JoystickUpdate();
int SDL_JoystickEventState(int state);
SDL_bool SDL_IsGameController(int index);
SDL_GameController* SDL_GameControllerOpen(int index);
void SDL_GameControllerClose(SDL_GameController* c);
SDL_bool SDL_GameControllerHasSensor(SDL_GameController* c, SDL_SensorType type);
int SDL_GameControllerSetSensorEnabled(SDL_GameController* c, SDL_SensorType type, SDL_bool enabled);
int SDL_GameControllerGetSensorData(SDL_GameController* c, SDL_SensorType type, float* data, int num_values);
SDL_bool SDL_GameControllerHasRumble(SDL_GameController* c);
int SDL_GameControllerRumble(SDL_GameController* c, Uint16 low, Uint16 high, Uint32 duration_ms);
const char* SDL_JoystickName(SDL_Joystick* j);
Uint16 SDL_JoystickGetVendor(SDL_Joystick* j);
SDL_JoystickID SDL_JoystickInstanceID(SDL_Joystick* j);
SDL_JoystickID SDL_JoystickGetDeviceInstanceID(int index);
SDL_JoystickGUID SDL_JoystickGetDeviceGUID(int index);
void SDL_JoystickGetGUIDString(SDL_JoystickGUID guid, char* text, int size);
SDL_GameControllerType SDL_GameControllerGetType(SDL_GameController* c);
SDL_bool SDL_GameControllerHasButton(SDL_GameController* c, SDL_GameControllerButton button);
Uint8 SDL_GameControllerGetButton(SDL_GameController* c, SDL_GameControllerButton button);
Sint16 SDL_GameControllerGetAxis(SDL_GameController* c, SDL_GameControllerAxis axis);
SDL_GameControllerButtonBind SDL_GameControllerGetBindForAxis(SDL_GameController* c, SDL_GameControllerAxis axis);
SDL_GameControllerButtonBind SDL_GameControllerGetBindForButton(SDL_GameController* c, SDL_GameControllerButton button);
char* SDL_GameControllerMapping(SDL_GameController* c);
int SDL_GameControllerAddMapping(const char* mapping);

// SDL's pretend controllers (the `virtual_pad` test command): none here, attaching one fails.
#define SDL_VIRTUAL_JOYSTICK_DESC_VERSION 1
struct SDL_VirtualJoystickDesc
{
    Uint16 version, type, naxes, nbuttons, nhats, vendor_id, product_id, padding;
    Uint32 button_mask, axis_mask;
    const char* name;
};
int SDL_JoystickAttachVirtualEx(const SDL_VirtualJoystickDesc* desc);
int SDL_JoystickDetachVirtual(int index);
SDL_bool SDL_JoystickIsVirtual(int index);
int SDL_JoystickSetVirtualAxis(SDL_Joystick* j, int axis, Sint16 value);
int SDL_JoystickSetVirtualButton(SDL_Joystick* j, int button, Uint8 value);

#endif
