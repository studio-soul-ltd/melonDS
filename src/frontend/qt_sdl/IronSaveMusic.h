/*
    Duotone: the save screen's music (GPL-3.0, same as melonDS; 2026-12-02, the lead's choice:
    the title screen's music under the 3D Black Kyurem).

    The title theme is a stream in the game's sound archive (STRM_TITLE: stream 0 of the SDAT
    `swan_sound_data.sdat`; PCM16, 2 channels, 32728 Hz, one block = all of channel L, then all
    of channel R; ~112 s with ~1 s of silence at the start and a fade at the end; no loop flag:
    the game replays the opening). The save screen runs before the emulator boots anything, so
    the music is read from the ROM file on disk (the SDAT found by the ROM's file table, as
    IronMusic finds it in the loaded game; the stream by its name in the SDAT's SYMB block),
    memory-mapped, never copied or written anywhere, and played through its own Qt audio output
    (the emulator's audio device stays paused until the game runs, and EmuThread owns it).

    It loops: near the end the tail crossfades (0.5 s, equal power) into the start just before
    the music comes in (the leading silence is skipped, also at the first start). Fades in over
    1 s; fadeOut() when a slot is picked; stopNow() closes the output before the game boots, so
    it never plays over the game's own music.

    IRON_MUTE (test windows) = Start() opens nothing. Volume 0 (muted) keeps the output open, silent, so
    the save screen's slider brings it back at once. Tests: IRON_SAVE_MUSIC_DUMP=<file.wav>
    renders in real time into that WAV instead of a sound device (so muted windows can be
    checked); the file is ROM-made: keep it in a test folder, never commit it.
*/

#ifndef IRONSAVEMUSIC_H
#define IRONSAVEMUSIC_H

#include <QElapsedTimer>
#include <QFile>
#include <QObject>
#include <QString>
#include <QTimer>
#include <atomic>
#include <mutex>

class QAudioSink;
class QIODevice;

class IronSaveMusic : public QObject
{
public:
    // romPath = the Duotone ROM; gain = master x music x Audio.Volume (0-1). nullptr = no music
    // (muted, no ROM, no stream, no audio output).
    static IronSaveMusic* Start(const QString& romPath, float gain, QObject* parent);
    ~IronSaveMusic() override;

    void setGain(float gain);     // the save screen's volume slider (master x music x Audio.Volume)
    void fadeOut(int ms);         // fade to silence over ms, then the output closes
    void stopNow();               // closed now (after a fade: at once; else a 20 ms ramp first)
    void detachAndFade(int ms);   // the owner goes away: fade over ms, then delete itself

    // audio side (the output's pull device / the dump timer): stereo s16 frames
    void render(qint16* out, int frames);

private:
    IronSaveMusic(QObject* parent) : QObject(parent) {}
    bool open(const QString& romPath);
    void close();                 // GUI thread: output stopped, file unmapped / WAV finished
    float sampleAt(int ch, double pos) const;
    void dumpTick();

    QFile rom;
    const uchar* data = nullptr;  // the stream's samples (mapped): L block, then R block
    quint32 count = 0;            // samples per channel
    quint32 blockLen = 0;         // bytes per channel block
    int srcRate = 32728;
    double head = 0;              // where the music comes in (leading silence skipped)
    double xfade = 0;             // the loop's crossfade, in source samples

    std::mutex lock;              // the state below: GUI thread vs the audio thread
    double pos = 0;
    int outRate = 48000;
    float gain = 1.f, shownGain = 1.f;   // shownGain follows gain smoothly
    qint64 played = 0;            // output frames so far (the fade in)
    qint64 fadeFrames = 0, fadeLeft = -1;   // fading out: -1 = not
    bool finished = false;        // faded to silence

    QAudioSink* sink = nullptr;
    QIODevice* device = nullptr;
    QFile wav;                    // IRON_SAVE_MUSIC_DUMP
    QTimer dumpTimer;
    QElapsedTimer dumpClock;
    qint64 dumpWritten = 0;
    std::atomic<bool> closed {false};
};

#endif
