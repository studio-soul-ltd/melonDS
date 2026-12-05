/*
    Duotone: the save screen's music. See IronSaveMusic.h.
*/

#include "IronSaveMusic.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "Platform.h"

namespace
{
const char* const StreamName = "STRM_TITLE";   // the title screen's music (the lead's choice)
const double FadeInSecs = 1.0, CrossfadeSecs = 0.5;
// the stream's own level: its samples run near full scale (the game plays it at volume 127), which
// was much louder than the game's sequenced music at the same settings (the lead, 2026-12-02:
// "way too loud"); -6 dB
const float StreamLevel = 0.5f;

quint32 Rd32(const uchar* p) { quint32 v; memcpy(&v, p, 4); return v; }
quint16 Rd16(const uchar* p) { quint16 v; memcpy(&v, p, 2); return v; }

const double Pi = 3.14159265358979323846;
#define SAVE_MUSIC_LOG(...) melonDS::Platform::Log(melonDS::Platform::LogLevel::Info, __VA_ARGS__)

QByteArray ReadAt(QFile& f, qint64 at, qint64 len)
{
    if (len <= 0 || !f.seek(at)) return {};
    QByteArray b = f.read(len);
    return b.size() == len ? b : QByteArray();
}

// the output's pull device: every read renders that many frames
class Pull : public QIODevice
{
public:
    explicit Pull(IronSaveMusic* m) : music(m) {}
    qint64 readData(char* out, qint64 len) override
    {
        const int frames = int(len / 4);
        if (frames <= 0) return 0;
        music->render((qint16*)out, frames);
        return qint64(frames) * 4;
    }
    qint64 writeData(const char*, qint64) override { return -1; }
    qint64 bytesAvailable() const override { return 1 << 16; }
    bool isSequential() const override { return true; }
private:
    IronSaveMusic* music;
};

void WavHeader(QFile& f, int rate, qint64 frames)
{
    const quint32 bytes = quint32(frames * 4);
    uchar h[44];
    auto w32 = [&](int o, quint32 v) { memcpy(h + o, &v, 4); };
    auto w16 = [&](int o, quint16 v) { memcpy(h + o, &v, 2); };
    memcpy(h, "RIFF", 4); w32(4, 36 + bytes); memcpy(h + 8, "WAVEfmt ", 8);
    w32(16, 16); w16(20, 1); w16(22, 2); w32(24, rate); w32(28, rate * 4); w16(32, 4); w16(34, 16);
    memcpy(h + 36, "data", 4); w32(40, bytes);
    f.seek(0);
    f.write((const char*)h, 44);
}
}

IronSaveMusic* IronSaveMusic::Start(const QString& romPath, float gain, QObject* parent)
{
    const QString dump = qEnvironmentVariable("IRON_SAVE_MUSIC_DUMP");   // (tests)
    if (getenv("IRON_MUTE") && dump.isEmpty()) return nullptr;   // muted test windows: nothing opened
    auto* m = new IronSaveMusic(parent);
    m->gain = m->shownGain = std::clamp(gain, 0.f, 1.f);
    if (!m->open(romPath)) { delete m; return nullptr; }

    if (!dump.isEmpty())
    {
        // no sound device: render in real time into the WAV (10 ms steps, by the clock)
        m->wav.setFileName(dump);
        if (!m->wav.open(QIODevice::WriteOnly | QIODevice::Truncate)) { delete m; return nullptr; }
        WavHeader(m->wav, m->outRate, 0);
        m->dumpClock.start();
        connect(&m->dumpTimer, &QTimer::timeout, m, [m]() { m->dumpTick(); });
        m->dumpTimer.start(10);
        SAVE_MUSIC_LOG("save music: %s -> dump %s\n", StreamName, dump.toUtf8().constData());
        return m;
    }

    const QAudioDevice dev = QMediaDevices::defaultAudioOutput();
    if (dev.isNull()) { delete m; return nullptr; }
    QAudioFormat fmt;
    fmt.setSampleRate(48000);
    fmt.setChannelCount(2);
    fmt.setSampleFormat(QAudioFormat::Int16);
    if (!dev.isFormatSupported(fmt)) fmt.setSampleRate(dev.preferredFormat().sampleRate());
    m->outRate = std::max(8000, fmt.sampleRate());
    m->device = new Pull(m);
    m->device->open(QIODevice::ReadOnly);
    m->sink = new QAudioSink(dev, fmt, m);
    m->sink->setBufferSize(4 * 1024 * 4);
    m->sink->start(m->device);
    SAVE_MUSIC_LOG("save music: %s playing (%d Hz)\n", StreamName, m->outRate);
    return m;
}

// The stream in the ROM file: header 0x48 / 0x4C = the file table (FAT); the largest file that
// starts with "SDAT" is the sound archive. In it: SYMB record 7 = stream names, INFO record 7 =
// stream entries (u32 low 24 bits = the SDAT's file id), the SDAT's FAT (16 B per file: offset,
// size). The STRM file: HEAD at 0x10 (+0x08 encoding 1 = PCM16, +0x0A channels, +0x0C u16
// rate, +0x14 samples, +0x18 data offset, +0x1C blocks, +0x20 block length).
bool IronSaveMusic::open(const QString& romPath)
{
    rom.setFileName(romPath);
    if (!rom.open(QIODevice::ReadOnly)) return false;
    const qint64 romSize = rom.size();
    const QByteArray hdr = ReadAt(rom, 0, 0x200);
    if (hdr.size() != 0x200) return false;
    const quint32 fatOff = Rd32((const uchar*)hdr.constData() + 0x48), fatSize = Rd32((const uchar*)hdr.constData() + 0x4C);
    const QByteArray fat = ReadAt(rom, fatOff, fatSize);
    if (fat.isEmpty()) return false;
    std::vector<std::pair<quint32, quint32>> files;   // (size, start), largest first
    for (quint32 e = 0; e + 8 <= fatSize; e += 8)
    {
        const quint32 s = Rd32((const uchar*)fat.constData() + e), en = Rd32((const uchar*)fat.constData() + e + 4);
        if (en > s && en <= romSize && en - s >= 0x40) files.push_back({en - s, s});
    }
    std::sort(files.rbegin(), files.rend());
    qint64 sdat = -1;
    quint32 sdatSize = 0;
    for (auto& f : files)
        if (ReadAt(rom, f.second, 4) == "SDAT") { sdat = f.second; sdatSize = f.first; break; }
    if (sdat < 0) return false;

    const QByteArray sh = ReadAt(rom, sdat, 0x40);
    if (sh.isEmpty()) return false;
    const uchar* h = (const uchar*)sh.constData();
    const quint32 symbOff = Rd32(h + 0x10), symbSize = Rd32(h + 0x14), infoOff = Rd32(h + 0x18),
                  infoSize = Rd32(h + 0x1C), fatBlk = Rd32(h + 0x20), fatBlkSize = Rd32(h + 0x24);
    if (!symbOff || symbOff + symbSize > sdatSize || infoOff + infoSize > sdatSize || fatBlk + fatBlkSize > sdatSize) return false;
    const QByteArray symbB = ReadAt(rom, sdat + symbOff, symbSize), infoB = ReadAt(rom, sdat + infoOff, infoSize),
                     fatB = ReadAt(rom, sdat + fatBlk, fatBlkSize);
    if (symbB.isEmpty() || infoB.isEmpty() || fatB.isEmpty()) return false;
    const uchar *symb = (const uchar*)symbB.constData(), *info = (const uchar*)infoB.constData(), *sfat = (const uchar*)fatB.constData();

    // the stream's number by its name
    const quint32 symRec = Rd32(symb + 8 + 7 * 4);
    if (!symRec || symRec + 4 > symbSize) return false;
    int id = -1;
    for (quint32 i = 0, n = Rd32(symb + symRec); i < n && symRec + 8 + i * 4 <= symbSize; i++)
    {
        const quint32 no = Rd32(symb + symRec + 4 + i * 4);
        if (no && no < symbSize && !strncmp((const char*)symb + no, StreamName, symbSize - no) ) { id = int(i); break; }
    }
    if (id < 0) return false;
    const quint32 infRec = Rd32(info + 8 + 7 * 4);
    if (!infRec || infRec + 8 + id * 4 > infoSize || quint32(id) >= Rd32(info + infRec)) return false;
    const quint32 ent = Rd32(info + infRec + 4 + id * 4);
    if (!ent || ent + 4 > infoSize) return false;
    const quint32 fileId = Rd32(info + ent) & 0xFFFFFF;
    if (fileId >= Rd32(sfat + 8) || 12 + fileId * 16 + 8 > fatBlkSize) return false;
    const quint32 fo = Rd32(sfat + 12 + fileId * 16), fs = Rd32(sfat + 12 + fileId * 16 + 4);
    if (fo + fs > sdatSize || fs < 0x68) return false;

    const QByteArray stB = ReadAt(rom, sdat + fo, 0x40);
    if (stB.isEmpty()) return false;
    const uchar* st = (const uchar*)stB.constData();
    if (memcmp(st, "STRM", 4) || memcmp(st + 0x10, "HEAD", 4)) return false;
    const uchar* hd = st + 0x10;
    const int encoding = hd[8], channels = hd[10];
    srcRate = Rd16(hd + 0x0C);
    count = Rd32(hd + 0x14);
    const quint32 dataOff = Rd32(hd + 0x18), blocks = Rd32(hd + 0x1C);
    blockLen = Rd32(hd + 0x20);
    // (Black 2's title stream: PCM16, stereo, one block; other layouts aren't handled)
    if (encoding != 1 || channels != 2 || blocks != 1 || srcRate < 8000 || count < 2 * quint32(srcRate)
        || blockLen < count * 2 || dataOff + 2 * qint64(blockLen) > fs)
        return false;
    data = rom.map(sdat + fo + dataOff, 2 * qint64(blockLen));   // not copied
    if (!data) return false;

    // where it comes in: the first sample louder than 1/256, less 0.1 s
    quint32 first = 0;
    while (first < count / 2 && std::abs((int)(qint16)Rd16(data + first * 2)) < 128
           && std::abs((int)(qint16)Rd16(data + blockLen + first * 2)) < 128) first++;
    head = std::max(0.0, first - 0.1 * srcRate);
    xfade = CrossfadeSecs * srcRate;
    pos = head;
    return true;
}

IronSaveMusic::~IronSaveMusic()
{
    close();
}

// one channel at a fractional sample (Catmull-Rom), -1..1
float IronSaveMusic::sampleAt(int ch, double p) const
{
    const uchar* b = data + (ch ? blockLen : 0);
    const qint64 i = qint64(p);
    const float t = float(p - i);
    auto s = [&](qint64 k) { return k < 0 || k >= qint64(count) ? 0.f : (qint16)Rd16(b + k * 2) / 32768.f; };
    const float a = s(i - 1), c0 = s(i), c1 = s(i + 1), d = s(i + 2);
    return c0 + 0.5f * t * (c1 - a + t * (2 * a - 5 * c0 + 4 * c1 - d + t * (3 * (c0 - c1) + d - a)));
}

void IronSaveMusic::render(qint16* out, int frames)
{
    std::lock_guard<std::mutex> g(lock);
    if (!data || finished) { memset(out, 0, size_t(frames) * 4); return; }
    const double step = double(srcRate) / outRate, n = count;
    const qint64 inFrames = qint64(FadeInSecs * outRate);
    for (int f = 0; f < frames; f++)
    {
        float env = played < inFrames ? float(played) / inFrames : 1.f;
        played++;
        if (fadeLeft >= 0)
        {
            env *= fadeFrames > 0 ? float(fadeLeft) / fadeFrames : 0.f;
            if (fadeLeft > 0) fadeLeft--;
            else finished = true;
        }
        float l = 0, r = 0;
        if (!finished)
        {
            if (pos >= n - xfade)
            {
                // the end crossfades into the start (equal power)
                const double t = (pos - (n - xfade)) / xfade, hp = head + (pos - (n - xfade));
                const float a = float(std::cos(t * Pi / 2)), b = float(std::sin(t * Pi / 2));
                l = sampleAt(0, pos) * a + sampleAt(0, hp) * b;
                r = sampleAt(1, pos) * a + sampleAt(1, hp) * b;
            }
            else { l = sampleAt(0, pos); r = sampleAt(1, pos); }
            pos += step;
            if (pos >= n) pos = head + xfade + (pos - n);
        }
        shownGain += (gain - shownGain) * 0.0015f;   // a volume change glides (~15 ms)
        const float k = env * shownGain * StreamLevel * 32767.f;
        out[f * 2] = (qint16)std::clamp(int(std::lround(l * k)), -32768, 32767);
        out[f * 2 + 1] = (qint16)std::clamp(int(std::lround(r * k)), -32768, 32767);
    }
    if (finished && !closed)
        QMetaObject::invokeMethod(this, [this]() { close(); }, Qt::QueuedConnection);
}

void IronSaveMusic::setGain(float g)
{
    std::lock_guard<std::mutex> lk(lock);
    gain = std::clamp(g, 0.f, 1.f);
}

void IronSaveMusic::fadeOut(int ms)
{
    std::lock_guard<std::mutex> g(lock);
    if (finished) return;
    const qint64 frames = std::max<qint64>(1, qint64(ms) * outRate / 1000);
    if (fadeLeft >= 0 && fadeLeft <= frames) return;   // already fading out faster
    fadeFrames = fadeLeft = frames;
}

void IronSaveMusic::stopNow()
{
    bool done;
    {
        std::lock_guard<std::mutex> g(lock);
        done = finished;
    }
    if (done || wav.isOpen()) { close(); return; }   // after the fade (or a test dump): at once
    // still playing: a 20 ms ramp, then the output stops (well before the game makes a sound)
    fadeOut(20);
    QTimer::singleShot(40, this, [this]() { close(); });
}

void IronSaveMusic::detachAndFade(int ms)
{
    setParent(nullptr);
    fadeOut(ms);
    QTimer::singleShot(ms + 60, this, [this]() { deleteLater(); });
}

void IronSaveMusic::dumpTick()
{
    if (!wav.isOpen()) return;
    const qint64 want = dumpClock.elapsed() * outRate / 1000;
    if (want > dumpWritten)
    {
        std::vector<qint16> buf(size_t(want - dumpWritten) * 2);
        render(buf.data(), int(want - dumpWritten));
        wav.write((const char*)buf.data(), qint64(buf.size()) * 2);
        dumpWritten = want;
    }
}

void IronSaveMusic::close()
{
    if (closed) return;
    closed = true;
    {
        std::lock_guard<std::mutex> g(lock);
        finished = true;
    }
    if (sink) { sink->stop(); delete sink; sink = nullptr; }
    if (device) { device->close(); delete device; device = nullptr; }
    dumpTimer.stop();
    if (wav.isOpen())
    {
        dumpTick();   // (renders silence now: finished)
        WavHeader(wav, outRate, dumpWritten);
        wav.close();
    }
    {
        std::lock_guard<std::mutex> g(lock);
        if (data) { rom.unmap(const_cast<uchar*>(data)); data = nullptr; }
    }
    rom.close();
    SAVE_MUSIC_LOG("save music: closed\n");
}
