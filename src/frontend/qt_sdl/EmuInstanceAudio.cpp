#include <QDateTime>
#include <cstdlib>
#include <cmath>
#include <algorithm>
/*
    Copyright 2016-2025 melonDS team

    This file is part of melonDS.

    melonDS is free software: you can redistribute it and/or modify it under
    the terms of the GNU General Public License as published by the Free
    Software Foundation, either version 3 of the License, or (at your option)
    any later version.

    melonDS is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
    FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with melonDS. If not, see http://www.gnu.org/licenses/.
*/

#include "Config.h"
#include "NDS.h"
#include "SPU.h"
#include "Platform.h"
#include "main.h"

#include "mic_blow.h"

using namespace melonDS;

#define INTERNAL_FRAME_RATE 59.8260982880808f

// --- AUDIO OUTPUT -----------------------------------------------------------


void EmuInstance::audioInit()
{
    audioVolume = localCfg.GetInt("Audio.Volume");
    applyIronVolumes();   // Duotone: the Settings page's master / music / effects volumes
    audioDSiVolumeSync = localCfg.GetBool("Audio.DSiVolumeSync");

    audioMuted = false;
    audioSyncCond = SDL_CreateCond();
    audioSyncLock = SDL_CreateMutex();

    audioFreq = 48000; // TODO: make both of these configurable?
    audioBufSize = 512;

    SDL_AudioSpec whatIwant, whatIget;
    memset(&whatIwant, 0, sizeof(SDL_AudioSpec));
    whatIwant.freq = audioFreq;
    whatIwant.format = AUDIO_S16LSB;
    whatIwant.channels = 2;
    whatIwant.samples = audioBufSize;
    whatIwant.callback = audioCallback;
    whatIwant.userdata = this;
    // Duotone: a fast, muted test window (IRON_TEST_FAST + IRON_MUTE, tools/debug/testapp.py)
    // opens no sound device: nothing would be heard, and the sound callback's mixing is skipped
    const bool ironNoAudio = getenv("IRON_TEST_FAST") && atoi(getenv("IRON_TEST_FAST")) != 0 && getenv("IRON_MUTE");
    audioDevice = ironNoAudio ? 0 : SDL_OpenAudioDevice(NULL, 0, &whatIwant, &whatIget, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (ironNoAudio) Platform::Log(Platform::LogLevel::Info, "Duotone: fast muted test window: no sound device\n");
    else if (!audioDevice)
    {
        Platform::Log(Platform::LogLevel::Error, "Audio init failed: %s\n", SDL_GetError());
    }
    else
    {
        audioFreq = whatIget.freq;
        audioBufSize = whatIget.samples;
        Platform::Log(Platform::LogLevel::Info, "Audio output frequency: %d Hz\n", audioFreq);
        Platform::Log(Platform::LogLevel::Info, "Audio output buffer size: %d samples\n", audioBufSize);
        SDL_PauseAudioDevice(audioDevice, 1);
    }

    audioSampleFrac = 0;

    micStarted = false;
    micDevice = 0;
    micWavBuffer = nullptr;
    micBuffer = nullptr;

    micLock = SDL_CreateMutex();

    setupMicInputData();
}

void EmuInstance::audioDeInit()
{
    if (audioDevice) SDL_CloseAudioDevice(audioDevice);
    audioDevice = 0;
    micClose();
    micStarted = false;

    if (audioSyncCond) SDL_DestroyCond(audioSyncCond);
    audioSyncCond = nullptr;

    if (audioSyncLock) SDL_DestroyMutex(audioSyncLock);
    audioSyncLock = nullptr;

    if (micWavBuffer) delete[] micWavBuffer;
    micWavBuffer = nullptr;

    if (micLock) SDL_DestroyMutex(micLock);
    micLock = nullptr;
}

void EmuInstance::audioMute()
{
    audioMuted = false;
    if (numEmuInstances() < 2) return;

    switch (mpAudioMode)
    {
        case 1: // only instance 1
            if (instanceID > 0) audioMuted = true;
            break;

        case 2: // only currently focused instance
            audioMuted = true;
            for (int i = 0; i < kMaxWindows; i++)
            {
                if (!windowList[i]) continue;
                if (windowList[i]->isFocused())
                {
                    audioMuted = false;
                    break;
                }
            }
            break;
    }
}

void EmuInstance::audioSync()
{
    if (audioDevice)
    {
        SDL_LockMutex(audioSyncLock);
        // (Duotone: while a recording with sound runs the speakers play its blocks, not the SPU's:
        // RecorderSound.h; the pacing waits on that queue the same way)
        auto queued = [this]() { return recorderSound.active() ? recorderSound.monitorQueued() : nds->SPU.GetOutputSize(); };
        while (queued() >= audioFreq / INTERNAL_FRAME_RATE)
        {
            int ret = SDL_CondWaitTimeout(audioSyncCond, audioSyncLock, 500);
            if (ret == SDL_MUTEX_TIMEDOUT) break;
        }
        SDL_UnlockMutex(audioSyncLock);
    }
}

int EmuInstance::audioGetNumSamplesOut(int outlen)
{
    float f_len_in = outlen * (curFPS/targetFPS);
    f_len_in += audioSampleFrac;
    int len_in = (int)floor(f_len_in);
    audioSampleFrac = f_len_in - len_in;

    return len_in;
}

void EmuInstance::audioCallback(void* data, Uint8* stream, int len)
{
    EmuInstance* inst = (EmuInstance*)data;
    // Duotone: IRON_MUTE=1 (scripted test windows): everything runs as usual, the output is silence
    static const bool testMute = getenv("IRON_MUTE") != nullptr;
    // (and while a test battle starts or ends at full speed: inst->ironTurbo)
    struct Silence { Uint8* s; int n; ~Silence() { if (s) memset(s, 0, n); } } silence{testMute || inst->ironTurbo ? stream : nullptr, len};
    // Duotone: a fade in from silence (ironFadeInStart): every sample of this buffer, game sound
    // and music alike, scaled once it's all mixed (when the callback returns)
    float fadeGain = 1.f;
    if (qint64 start = inst->ironFadeInStart.load())
    {
        qint64 dt = QDateTime::currentMSecsSinceEpoch() - start;
        if (dt >= inst->ironFadeInMs) inst->ironFadeInStart = 0;
        else fadeGain = std::max(0.f, float(dt) / inst->ironFadeInMs);
        fadeGain *= fadeGain;   // (eased: loudness rises gently)
    }
    // ...and the master volume (Settings page), on the same pass
    fadeGain *= inst->ironVolMaster.load() / 100.f;
    struct Fade { s16* s; int n; float g; ~Fade() { if (s && g < 1.f) for (int i = 0; i < n; i++) s[i] = s16(s[i] * g); } }
        fade{(s16*)stream, len / int(sizeof(s16)), fadeGain};
    // the game's own sound (effects and cries: its music is muted and ours is mixed in after) at the
    // effects volume, and our music at the music volume
    const int fx = inst->ironVolEffects.load(), musicVol = inst->audioVolume * inst->ironVolMusic.load() / 100;
    auto scaleGame = [fx](s16* p, int n) { if (fx < 100) for (int i = 0; i < n; i++) p[i] = s16(p[i] * fx / 100); };
    len /= (sizeof(s16) * 2);
    // the window's DS volume (Audio.Volume, 256 = as made) on n samples
    auto applyDsVolume = [inst](s16* samples, int n) {
        if (inst->audioVolume < 256)
            for (int i = 0; i < n; i++) samples[i] = ((s32)samples[i] * inst->audioVolume) >> 8;
    };

    // Duotone: a recording with sound (RecorderSound.h): the emulator thread mixes the DS's sound
    // and the music in the game's time for the video; the speakers play the same blocks as they
    // come, at the window's DS volume (and the master volume / mute above). Nothing here reads the
    // SPU, IronMusic or sets the SPU's skew meanwhile: the recording owns them (the switch is made
    // with the device locked, audioRecordStart / audioRecordStop, so no callback straddles it).
    if (inst->recorderSound.active())
    {
        inst->recorderSound.monitor((s16*)stream, len);
        SDL_LockMutex(inst->audioSyncLock);
        SDL_CondSignal(inst->audioSyncCond);
        SDL_UnlockMutex(inst->audioSyncLock);
        if (inst->audioMuted) memset(stream, 0, len * sizeof(s16) * 2);
        else applyDsVolume((s16*)stream, len * 2);
        return;
    }

    double skew = std::clamp(inst->targetFPS / INTERNAL_FRAME_RATE, 0.995, 1.005);
    inst->nds->SPU.SetOutputSkew(skew);

    // Duotone: fast forward plays the sound faster at its normal pitch
    if (inst->ironFastForward)
    {
        inst->audioFFStretch((s16*)stream, len);
        scaleGame((s16*)stream, len * 2);
        inst->ironMusic.mix((s16*)stream, len, inst->audioFreq, musicVol, inst->audioMuted, inst->audioVolume * fx / 100);   // music at its normal speed
        return;
    }
    if (inst->ffActive) inst->audioFFReset();

    int len_in = inst->audioGetNumSamplesOut(len);
    if (len_in > inst->audioBufSize) len_in = inst->audioBufSize;
    s16 buf_in[inst->audioBufSize*2];

    SDL_LockMutex(inst->audioSyncLock);
    int num_in = inst->nds->SPU.ReadOutput((s16*) stream, len_in);
    SDL_CondSignal(inst->audioSyncCond);
    SDL_UnlockMutex(inst->audioSyncLock);

    if ((num_in < 1) || inst->audioMuted)
    {
        memset(stream, 0, len*sizeof(s16)*2);
        inst->ironMusic.mix((s16*)stream, len, inst->audioFreq, musicVol, inst->audioMuted, inst->audioVolume * fx / 100);
        return;
    }

    applyDsVolume((s16*)stream, num_in * 2);

    int margin = 6;
    if (num_in < len_in-margin)
    {
        int last = num_in-1;

        for (int i = num_in; i < len_in-margin; i++)
            ((u32*)stream)[i] = ((u32*)stream)[last];
    }
    // Duotone: the game's music, played by the emulator
    scaleGame((s16*)stream, len * 2);
    inst->ironMusic.mix((s16*)stream, len, inst->audioFreq, musicVol, inst->audioMuted, inst->audioVolume * fx / 100);
}


// Duotone: fast forward with the normal pitch (WSOLA time stretching).
// The DS makes sound N times faster than it's played. Pieces of WIN frames (about 42 ms) are
// taken from the collected sound every HOP output frames, but HOP x rate input frames apart, each
// moved up to +-SEARCH frames so its waveform lines up with the previous piece, Hann-windowed and
// overlap-added: tempo goes up, pitch stays. The rate follows how fast sound arrives, and the
// backlog is kept to about half a second (older sound is dropped) so it stays with the picture.
namespace
{
const int FFWin = 2048, FFHop = FFWin / 2, FFSearch = 512;
}

void EmuInstance::audioRecordStart(NDS* nds, bool music)
{
    // (no device: a muted fast test window; nothing else reads the SPU or IronMusic then)
    if (audioDevice) SDL_LockAudioDevice(audioDevice);
    recorderSound.start(nds, music);
    if (audioDevice) SDL_UnlockAudioDevice(audioDevice);
}

void EmuInstance::audioRecordStop(NDS* nds)
{
    if (audioDevice) SDL_LockAudioDevice(audioDevice);
    recorderSound.stop(nds);
    if (audioDevice) SDL_UnlockAudioDevice(audioDevice);
}

void EmuInstance::audioFFReset()
{
    std::lock_guard<std::mutex> lock(ffLock);
    ffIn.clear(); ffTail.clear(); ffOut.clear();
    ffBase = 0; ffPrev = -1; ffRate = 1.0; ffCollected = ffPlayed = 0;
    ffActive = false;
}

void EmuInstance::audioFFCollect()
{
    if (!audioDevice || recorderSound.active()) return;   // (audioWithoutDevice; a recording with sound reads the SPU itself: RecorderSound.h)
    int avail = nds->SPU.GetOutputSize();
    if (avail <= 0) return;
    std::vector<s16> buf(avail * 2);
    int got = nds->SPU.ReadOutput(buf.data(), avail);
    if (got <= 0) return;
    std::lock_guard<std::mutex> lock(ffLock);
    size_t old = ffIn.size();
    ffIn.resize(old + got * 2);
    for (int i = 0; i < got * 2; i++) ffIn[old + i] = buf[i];
    ffCollected += got;
    ffActive = true;
}

// Only the device's callback plays sound out, or a recording. With neither (a muted fast test
// window; a player's device that didn't open) nothing would ever take it away again: fast
// forward's sound grew by 6 KB a frame, 57 MB a minute (measured, 2026-12-24), and each sound
// effect stayed with its samples. So the frame's sound goes here, whichever way it was kept.
void EmuInstance::audioWithoutDevice()
{
    if (audioDevice || recorderSound.active()) return;
    nds->SPU.DrainOutput();
    ironMusic.dropEffects();
}

QJsonObject EmuInstance::audioState()
{
    std::lock_guard<std::mutex> lock(ffLock);
    return {{"device", audioDevice != 0}, {"ff_kept", double(ffIn.size())}, {"effects", ironMusic.effectsWaiting()}};
}

void EmuInstance::audioFFStretch(s16* out, int frames)
{
    std::lock_guard<std::mutex> lock(ffLock);
    static float hann[FFWin];
    static bool hannReady = false;
    if (!hannReady)
    {
        for (int i = 0; i < FFWin; i++) hann[i] = 0.5f - 0.5f * std::cos(2.0 * M_PI * i / FFWin);   // periodic: 50% overlaps sum to 1
        hannReady = true;
    }
    const long rate = audioFreq > 0 ? audioFreq : 48000;
    auto avail = [&]() { return long(ffIn.size() / 2); };

    // rate: input frames per output frame, measured over about half a second, nudged by the backlog
    ffPlayed += frames;
    if (ffPlayed >= rate / 2)
    {
        double measured = double(ffCollected) / ffPlayed;
        if (measured > 0.2) ffRate += (std::clamp(measured, 1.0, 16.0) - ffRate) * 0.5;
        ffCollected = ffPlayed = 0;
    }
    double backlog = avail() - ffBase;
    double target = rate * 0.15;
    double speed = std::clamp(ffRate * (1.0 + 0.5 * (backlog - target) / target), 0.8, 16.0);
    if (backlog > rate * 0.6) ffBase = avail() - target;   // too far behind the picture: drop old sound

    if (ffTail.empty()) ffTail.assign(FFHop * 2, 0.0f);
    while ((long)ffOut.size() < frames * 2)
    {
        long ideal = long(ffBase);
        if (ideal < 0) ideal = 0;
        if (ideal + FFWin + FFSearch > avail()) break;   // not enough sound yet
        long best = ideal;
        if (ffPrev >= 0 && ffPrev + FFHop + FFHop <= avail())
        {
            // line up with the natural continuation of the previous piece
            long nat = ffPrev + FFHop;
            double bestScore = -1e300;
            for (long d = -FFSearch; d <= FFSearch; d += 2)
            {
                long c = ideal + d;
                if (c < 0 || c + FFWin > avail()) continue;
                double dot = 0, energy = 1e-9;
                for (int k = 0; k < FFHop; k += 4)
                {
                    float a = ffIn[(c + k) * 2] + ffIn[(c + k) * 2 + 1];
                    float b = ffIn[(nat + k) * 2] + ffIn[(nat + k) * 2 + 1];
                    dot += a * b; energy += a * a;
                }
                double score = dot / std::sqrt(energy);
                if (score > bestScore) { bestScore = score; best = c; }
            }
        }
        // overlap-add: the first half joins the previous piece's second half
        for (int k = 0; k < FFHop; k++)
            for (int ch = 0; ch < 2; ch++)
            {
                float v = ffTail[k * 2 + ch] + ffIn[(best + k) * 2 + ch] * hann[k];
                float g = audioMuted ? 0.0f : audioVolume / 256.0f;
                ffOut.push_back(s16(std::clamp(v * g, -32768.0f, 32767.0f)));
            }
        for (int k = 0; k < FFHop; k++)
            for (int ch = 0; ch < 2; ch++)
                ffTail[k * 2 + ch] = ffIn[(best + FFHop + k) * 2 + ch] * hann[FFHop + k];
        ffPrev = best;
        ffBase += FFHop * speed;
    }

    int n = std::min<int>(frames, ffOut.size() / 2);
    memcpy(out, ffOut.data(), n * 4);
    for (int i = n; i < frames; i++) { out[i * 2] = n ? out[(n - 1) * 2] : 0; out[i * 2 + 1] = n ? out[(n - 1) * 2 + 1] : 0; }
    ffOut.erase(ffOut.begin(), ffOut.begin() + n * 2);

    // forget sound that can't be used any more
    long drop = std::min<long>(long(ffBase), ffPrev < 0 ? long(ffBase) : ffPrev) - FFSearch - 16;
    if (drop > rate / 4)
    {
        ffIn.erase(ffIn.begin(), ffIn.begin() + drop * 2);
        ffBase -= drop;
        if (ffPrev >= 0) ffPrev -= drop;
    }
}


// --- MIC INPUT --------------------------------------------------------------


void EmuInstance::micOpen()
{
    memset(micExtBuffer, 0, sizeof(micExtBuffer));
    micExtBufferWritePos = 0;
    micExtBufferCount = 0;
    micBufferReadPos = 0;

    if (micDevice) return;

    if (micInputType != micInputType_External)
    {
        micDevice = 0;
        return;
    }

    int numMics = SDL_GetNumAudioDevices(1);
    if (numMics == 0)
        return;

    micFreq = 48000;
    micBufSize = 1024;
    SDL_AudioSpec whatIwant, whatIget;
    memset(&whatIwant, 0, sizeof(SDL_AudioSpec));
    whatIwant.freq = micFreq;
    whatIwant.format = AUDIO_S16LSB;
    whatIwant.channels = 1;
    whatIwant.samples = micBufSize;
    whatIwant.callback = micCallback;
    whatIwant.userdata = this;
    const char* mic = NULL;
    if (micDeviceName != "")
    {
        mic = micDeviceName.c_str();
    }
    micDevice = SDL_OpenAudioDevice(mic, 1, &whatIwant, &whatIget, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (!micDevice)
    {
        Platform::Log(Platform::LogLevel::Error, "Mic init failed: %s\n", SDL_GetError());
    }
    else
    {
        micFreq = whatIget.freq;
        micBufSize = whatIget.samples;
        Platform::Log(Platform::LogLevel::Info, "Mic output frequency: %d Hz\n", micFreq);
        Platform::Log(Platform::LogLevel::Info, "Mic output buffer size: %d samples\n", micBufSize);
        SDL_PauseAudioDevice(micDevice, 0);
    }

    micSampleFrac = 0;
}

void EmuInstance::micClose()
{
    if (micDevice)
        SDL_CloseAudioDevice(micDevice);

    micDevice = 0;
}

void EmuInstance::micStart()
{
    micStarted = true;
    micOpen();
}

void EmuInstance::micStop()
{
    micClose();
    micStarted = false;
}

void EmuInstance::micLoadWav(const std::string& name)
{
    SDL_AudioSpec format;
    memset(&format, 0, sizeof(SDL_AudioSpec));

    if (micWavBuffer) delete[] micWavBuffer;
    micWavBuffer = nullptr;
    micWavLength = 0;

    u8* buf;
    u32 len;
    if (!SDL_LoadWAV(name.c_str(), &format, &buf, &len))
        return;

    if (len > 0x4000000)
    {
        SDL_FreeWAV(buf);
        return;
    }

    SDL_AudioCVT cvt;
    int cvtres = SDL_BuildAudioCVT(&cvt,
        format.format, format.channels, format.freq,
        AUDIO_S16LSB, 1, 47743);

    if (cvtres < 0)
    {
        // failure
        SDL_FreeWAV(buf);
        return;
    }

    if (cvtres == 0)
    {
        // no conversion needed
        micWavLength = len >> 1;
        micWavBuffer = new s16[micWavLength];
        memcpy(micWavBuffer, buf, len);
    }
    else
    {
        // apply conversion
        cvt.len = len;
        cvt.buf = new u8[cvt.len * cvt.len_mult];
        memcpy(cvt.buf, buf, len);

        if (SDL_ConvertAudio(&cvt) < 0)
        {
            delete[] cvt.buf;
            SDL_FreeWAV(buf);
            return;
        }

        micWavLength = cvt.len_cvt >> 1;
        micWavBuffer = new s16[micWavLength];
        memcpy(micWavBuffer, cvt.buf, cvt.len_cvt);
        delete[] cvt.buf;
    }

    SDL_FreeWAV(buf);
}

void EmuInstance::setupMicInputData()
{
    if (micWavBuffer != nullptr)
    {
        delete[] micWavBuffer;
        micWavBuffer = nullptr;
        micWavLength = 0;
    }

    micInputType = globalCfg.GetInt("Mic.InputType");
    micDeviceName = globalCfg.GetString("Mic.Device");
    micWavPath = globalCfg.GetString("Mic.WavPath");

    switch (micInputType)
    {
        case micInputType_Silence:
            micBuffer = nullptr;
            micBufferLength = 0;
            break;
        case micInputType_External:
            micBuffer = micExtBuffer;
            micBufferLength = sizeof(micExtBuffer) / sizeof(s16);
            break;
        case micInputType_Noise:
            micBuffer = (s16*)&mic_blow[0];
            micBufferLength = sizeof(mic_blow) / sizeof(s16);
            break;
        case micInputType_Wav:
            micLoadWav(micWavPath);
            micBuffer = micWavBuffer;
            micBufferLength = micWavLength;
            break;
    }

    micBufferReadPos = 0;
}

int EmuInstance::micReadInput(s16* data, int maxlength)
{
    int type = micInputType;
    if ((type == micInputType_External) && (micExtBufferCount == 0))
        return 0;

    bool cmd = hotkeyDown(HK_Mic);

    if ((!micBuffer) ||
        ((type != micInputType_External) && (!cmd)))
    {
        type = micInputType_Silence;
    }

    if (type == micInputType_Silence)
    {
        micBufferReadPos = 0;
        memset(data, 0, maxlength * sizeof(s16));
        return maxlength;
    }

    if (type == micInputType_External)
        SDL_LockMutex(micLock);

    int readlength = 0;
    while (readlength < maxlength)
    {
        int thislen = maxlength - readlength;
        if ((micBufferReadPos + thislen) > micBufferLength)
            thislen = micBufferLength - micBufferReadPos;

        if (type == micInputType_External)
        {
            if (thislen > micExtBufferCount)
                thislen = micExtBufferCount;

            micExtBufferCount -= thislen;
        }

        if (!thislen)
            break;

        memcpy(data, &micBuffer[micBufferReadPos], thislen * sizeof(s16));
        data += thislen;
        micBufferReadPos += thislen;
        if (micBufferReadPos >= micBufferLength)
            micBufferReadPos -= micBufferLength;

        readlength += thislen;
    }

    if (type == micInputType_External)
        SDL_UnlockMutex(micLock);

    return readlength;
}

int EmuInstance::micGetNumSamplesIn(int inlen)
{
    float f_len_out = (inlen * 47743.4659091 * (curFPS/60.0)) / (float)micFreq;
    f_len_out += micSampleFrac;
    int len_out = (int)floor(f_len_out);
    micSampleFrac = f_len_out - len_out;

    return len_out;
}

void EmuInstance::micResample(s16* inbuf, int inlen)
{
    int maxlen = sizeof(micExtBuffer) / sizeof(s16);
    int outlen = micGetNumSamplesIn(inlen);

    // alter output length slightly to keep the buffer happy
    if (micExtBufferCount < (maxlen >> 2))
        outlen += 6;
    else if (micExtBufferCount > (3 * (maxlen >> 2)))
        outlen -= 6;

    float res_incr = inlen / (float)outlen;
    float res_timer = -0.5;
    int res_pos = 0;

    for (int i = 0; i < outlen; i++)
    {
        if (micExtBufferCount >= maxlen)
            break;

        s16 s1 = inbuf[res_pos];
        s16 s2 = inbuf[res_pos + 1];

        float s = (float)s1 + ((s2 - s1) * res_timer);

        micExtBuffer[micExtBufferWritePos] = (s16)round(s);
        micExtBufferWritePos++;
        if (micExtBufferWritePos >= maxlen)
            micExtBufferWritePos = 0;

        micExtBufferCount++;

        res_timer += res_incr;
        while (res_timer >= 1.0)
        {
            res_timer -= 1.0;
            res_pos++;
        }
    }
}

void EmuInstance::micCallback(void* data, Uint8* stream, int len)
{
    EmuInstance* inst = (EmuInstance*)data;
    s16* input = (s16*)stream;
    len /= sizeof(s16);

    SDL_LockMutex(inst->micLock);
    inst->micResample(input, len);
    SDL_UnlockMutex(inst->micLock);
}





void EmuInstance::audioUpdateSettings()
{
    if (micStarted) micClose();

    if (nds != nullptr)
    {
        int audiointerp = globalCfg.GetInt("Audio.Interpolation");
        nds->SPU.SetInterpolation(static_cast<AudioInterpolation>(audiointerp));
    }

    setupMicInputData();
    if (micStarted) micOpen();
}

void EmuInstance::audioEnable()
{
    if (audioDevice) SDL_PauseAudioDevice(audioDevice, 0);
    if (micStarted) micOpen();
}

void EmuInstance::audioDisable()
{
    if (audioDevice) SDL_PauseAudioDevice(audioDevice, 1);
    if (micStarted) micClose();
}
