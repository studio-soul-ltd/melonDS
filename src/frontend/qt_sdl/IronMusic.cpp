/*
    Duotone: the game's music played by the emulator. See IronMusic.h.
*/

#include "IronMusic.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "NDS.h"
#include "NDSCart.h"
#include "sseq/SDAT.h"
#include "sseq/Player.h"

using namespace melonDS;

namespace
{
const u32 PlayerBase = 0x380A4FC, PlayerSize = 0x24, PlayerCount = 16;
const u32 TrackBase = 0x380A73C, TrackSize = 0x40, TrackCount = 32;
const u32 ExChannelBase = 0x3809FBC, ExChannelSize = 0x54;
const u32 TrackDataStart = 0x24, ExChannelOwner = 0x4C;
const u32 SignatureBytes = 16, CompareBytes = 512;

u32 Rd32(const u8* p) { u32 v; memcpy(&v, p, 4); return v; }
u16 Rd16(const u8* p) { u16 v; memcpy(&v, p, 2); return v; }

u32 Signature(const u8* p)   // FNV-1a over the first data bytes
{
    u32 h = 2166136261u;
    for (u32 i = 0; i < SignatureBytes; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
}

IronMusic::IronMusic() = default;
IronMusic::~IronMusic() = default;

// The sound archive is the ROM file whose data starts with "SDAT" (the largest one); its
// INFO block gives each sequence's file and volume, FAT the file offsets, SYMB the names.
bool IronMusic::loadArchive(NDS* nds)
{
    archiveTried = true;
    auto* cart = nds->NDSCartSlot.GetCart();
    if (!cart) return false;
    rom = cart->GetROM();
    romLength = cart->GetROMLength();
    if (!rom || romLength < 0x200) return false;
    u32 fatOff = Rd32(rom + 0x48), fatSize = Rd32(rom + 0x4C);
    for (u32 e = 0; e + 8 <= fatSize && fatOff + e + 8 <= romLength; e += 8)
    {
        u32 start = Rd32(rom + fatOff + e), end = Rd32(rom + fatOff + e + 4);
        if (end <= start || end > romLength || end - start < 0x40) continue;
        if (memcmp(rom + start, "SDAT", 4) == 0 && end - start > sdatSize)
        {
            sdatData = rom + start;
            sdatSize = end - start;
        }
    }
    if (!sdatData) return false;

    const u8* s = sdatData;
    u32 symbOff = Rd32(s + 0x10), infoOff = Rd32(s + 0x18), fatBlock = Rd32(s + 0x20);
    if (infoOff + 0x28 > sdatSize || fatBlock + 12 > sdatSize) { sdatData = nullptr; return false; }
    const u8* info = s + infoOff;
    const u8* seqRec = info + Rd32(info + 8);           // record 0: sequences
    u32 count = Rd32(seqRec);
    u32 fatCount = Rd32(s + fatBlock + 8);
    const u8* fat = s + fatBlock + 12;
    const u8* symbSeq = nullptr;
    if (symbOff && symbOff + 0x28 <= sdatSize)
    {
        const u8* symb = s + symbOff;
        u32 r0 = Rd32(symb + 8);
        if (r0) symbSeq = symb + r0;
    }
    seqs.assign(count, SeqInfo());
    for (u32 i = 0; i < count; i++)
    {
        u32 entOff = Rd32(seqRec + 4 + i * 4);
        if (!entOff || infoOff + entOff + 12 > sdatSize) continue;
        const u8* ent = info + entOff;
        u16 fileID = Rd16(ent);
        if (fileID >= fatCount) continue;
        u32 fileOff = Rd32(fat + fileID * 16), fileSize = Rd32(fat + fileID * 16 + 4);
        if (fileOff + 0x20 > sdatSize || fileOff + fileSize > sdatSize) continue;
        u32 dataRel = Rd32(s + fileOff + 0x18);
        if (dataRel >= fileSize) continue;
        SeqInfo& si = seqs[i];
        si.dataOffset = fileOff + dataRel;
        si.dataSize = fileSize - dataRel;
        si.volume = ent[6];
        if (symbSeq && i < Rd32(symbSeq))
        {
            u32 nameOff = Rd32(symbSeq + 4 + i * 4);
            if (nameOff && symbOff + nameOff < sdatSize)
            {
                const char* n = (const char*)(s + symbOff + nameOff);
                si.name.assign(n, strnlen(n, std::min<size_t>(64, sdatSize - symbOff - nameOff)));
            }
        }
        // only the music is taken over
        if (si.name.rfind("SEQ_BGM_", 0) == 0 && si.dataSize >= SignatureBytes)
            bySignature[Signature(s + si.dataOffset)].push_back(i);
    }
    return !bySignature.empty();
}

void IronMusic::cartGoes()
{
    rom = sdatData = nullptr;
    romLength = sdatSize = 0;
    archiveTried = false;
    seqs.clear();
    bySignature.clear();
    knownBase.clear();
    failed.clear();
    musicTracks.clear();
    std::lock_guard<std::mutex> g(lock);
    instances.clear();
}

// The sequence whose data sits at `base` in main RAM (-1: not one of the music sequences).
int IronMusic::identify(NDS* nds, u32 base)
{
    if (base < 0x02000000 || base >= 0x02400000) return -1;
    const u8* ram = nds->MainRAM;
    u32 mask = nds->MainRAMMask;
    u8 head[CompareBytes];
    for (u32 i = 0; i < CompareBytes; i++) head[i] = ram[(base + i) & mask];
    u32 sig = Signature(head);
    auto known = knownBase.find(base);
    if (known != knownBase.end() && known->second >= 0 && Signature(sdatData + seqs[known->second].dataOffset) == sig)
        return known->second;
    int found = -1;
    auto it = bySignature.find(sig);
    if (it != bySignature.end())
        for (int id : it->second)
        {
            const SeqInfo& si = seqs[id];
            u32 n = std::min(CompareBytes, si.dataSize);
            if (memcmp(head, sdatData + si.dataOffset, n) == 0) { found = id; break; }
        }
    knownBase[base] = found;
    return found;
}

void IronMusic::frame(NDS* nds)
{
    if (!enabled || !nds)
    {
        std::lock_guard<std::mutex> g(lock);
        instances.clear();
        musicTracks.clear();
        return;
    }
    if (!archiveTried) loadArchive(nds);
    if (!sdatData) return;

    const u8* a7 = nds->ARM7WRAM;
    auto at = [&](u32 addr) { return a7 + (addr & 0xFFFF); };
    std::set<u32> tracks;
    std::set<int> seen;
    for (u32 p = 0; p < PlayerCount; p++)
    {
        const u8* P = at(PlayerBase + p * PlayerSize);
        if (!(P[0] & 1)) continue;   // not active
        u8 t0 = P[8];
        if (t0 >= TrackCount) continue;
        u32 base = Rd32(at(TrackBase + t0 * TrackSize + TrackDataStart));
        int id = identify(nds, base);
        if (id < 0 || failed.count(id)) continue;

        // the game's volume (0-127, the decibel curve) plus its fader, in 0.1 dB
        int db = Cnv_Sust(P[5]) + (s16)Rd16(P + 6);
        float gain = db <= -723 ? 0.0f : (float)std::pow(10.0, db / 200.0);
        bool paused = P[0] & 4;
        u16 ratio = Rd16(P + 0x1A);

        bool have;
        {
            std::lock_guard<std::mutex> g(lock);
            auto it = instances.find(p);
            have = it != instances.end() && it->second->seq == id;
            if (have)
            {
                it->second->gain = gain;
                it->second->paused = paused;
                it->second->tempoRatio = ratio;
            }
        }
        if (!have)
        {
            // load outside the lock (decoding the samples takes a moment)
            auto inst = std::make_unique<Instance>();
            inst->seq = id;
            try
            {
                PseudoFile pf;
                pf.data = sdatData; pf.size = sdatSize; pf.pos = 0;
                inst->sdat = std::make_unique<SDAT>(pf, (uint32_t)id);
                inst->player = std::make_unique<Player>();
                inst->player->sampleRate = rate.load() > 0 ? rate.load() : 48000;
                inst->player->interpolation = INTERPOLATION_SINC;
                if (!inst->player->Setup(inst->sdat->sseq.get())) { failed.insert(id); continue; }
            }
            catch (...) { failed.insert(id); continue; }   // couldn't load: leave this music to the game
            inst->gain = inst->shownGain = gain;
            inst->paused = paused;
            inst->tempoRatio = ratio;
            std::lock_guard<std::mutex> g(lock);
            instances[p] = std::move(inst);
        }
        seen.insert(p);
        for (u32 k = 0; k < 16; k++)
            if (P[8 + k] < TrackCount) tracks.insert(TrackBase + P[8 + k] * TrackSize);
    }
    std::lock_guard<std::mutex> g(lock);
    for (auto it = instances.begin(); it != instances.end();)
        if (!seen.count(it->first)) it = instances.erase(it);   // stopped: forget it
        else ++it;
    musicTracks = std::move(tracks);
}

bool IronMusic::muteChannel(NDS* nds, u32 ch)
{
    if (!enabled || !nds || ch >= 16 || !sdatData) return false;
    const u8* a7 = nds->ARM7WRAM;
    const u8* e = a7 + ((ExChannelBase + ch * ExChannelSize) & 0xFFFF);
    if (e[0] != ch) return false;   // not a driver channel record
    u32 owner = Rd32(e + ExChannelOwner);
    if (musicTracks.count(owner)) return true;
    // music that started since the last frame: find the owner track's player and check its
    // sequence now, so its first notes are muted too (frame() starts playing it)
    if (owner < TrackBase || owner >= TrackBase + TrackCount * TrackSize || (owner - TrackBase) % TrackSize) return false;
    u8 trackNo = (owner - TrackBase) / TrackSize;
    for (u32 p = 0; p < PlayerCount; p++)
    {
        const u8* P = a7 + ((PlayerBase + p * PlayerSize) & 0xFFFF);
        if (!(P[0] & 1) || !memchr(P + 8, trackNo, 16)) continue;
        u8 t0 = P[8];
        if (t0 >= TrackCount) return false;
        int id = identify(nds, Rd32(a7 + ((TrackBase + t0 * TrackSize + TrackDataStart) & 0xFFFF)));
        return id >= 0 && !failed.count(id);
    }
    return false;
}

namespace
{
std::vector<float> LoudnessOf(const std::vector<float>& pcm, int rate)
{
    std::vector<float> out(pcm.size() * IronMusic::LoudnessSteps / rate + 1);
    for (size_t i = 0; i < pcm.size(); i++)
    {
        float& most = out[i * IronMusic::LoudnessSteps / rate];
        most = std::max(most, std::fabs(pcm[i]));
    }
    const float loudest = *std::max_element(out.begin(), out.end());
    if (loudest > 0) for (float& v : out) v /= loudest;
    return out;
}
}

bool IronMusic::playCry(NDS* nds, int species, bool overMusic, std::vector<float>* loudness)
{
    if (!archiveTried && nds) loadArchive(nds);
    if (!sdatData || species < 1 || species > 649) return false;
    const u8* s = sdatData;
    const u32 infoOff = Rd32(s + 0x18), fatBlock = Rd32(s + 0x20);
    const u8* info = s + infoOff;
    const u32 recOff = Rd32(info + 8 + 3 * 4);                  // record 3: wave archives
    if (!recOff || infoOff + recOff + 4 > sdatSize) return false;
    const u8* rec = info + recOff;
    if ((u32)species >= Rd32(rec)) return false;
    const u32 entOff = Rd32(rec + 4 + species * 4);
    if (!entOff || infoOff + entOff + 4 > sdatSize) return false;
    const u32 fileID = Rd32(info + entOff) & 0xFFFFFF;
    if (fileID >= Rd32(s + fatBlock + 8)) return false;
    const u8* fat = s + fatBlock + 12 + fileID * 16;
    const u32 fileOff = Rd32(fat), fileSize = Rd32(fat + 4);
    if (fileOff + fileSize > sdatSize || fileSize < 0x48) return false;
    const u8* swar = s + fileOff;
    if (memcmp(swar, "SWAR", 4) || Rd32(swar + 0x38) < 1) return false;
    // its first wave: u8 type (0 PCM8, 1 PCM16, 2 IMA-ADPCM), u8 loop, u16 rate, u16 timer,
    // u16 loop start + u32 loop length (in words), then the samples
    const u32 w0 = Rd32(swar + 0x3C);
    const u32 w1 = Rd32(swar + 0x38) > 1 ? Rd32(swar + 0x40) : fileSize;
    if (w0 + 12 > fileSize || w1 > fileSize || w1 <= w0 + 12) return false;
    const u8* w = swar + w0;
    const int type = w[0];
    Cry c;
    c.overMusic = overMusic;
    c.rate = Rd16(w + 2);
    const u8* d = w + 12;
    const u32 n = std::min<u32>(w1 - w0 - 12, (Rd16(w + 6) + Rd32(w + 8)) * 4);
    if (c.rate < 1000) return false;
    if (type == 0) for (u32 i = 0; i < n; i++) c.pcm.push_back((s8)d[i] / 128.f);
    else if (type == 1) for (u32 i = 0; i + 1 < n; i += 2) c.pcm.push_back((s16)Rd16(d + i) / 32768.f);
    else if (type == 2 && n > 4)
    {
        static const int Steps[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60,
            66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598,
            658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026,
            4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
            22385, 24623, 27086, 29794, 32767};
        static const int Index[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
        int pred = (s16)Rd16(d), idx = std::clamp<int>(Rd16(d + 2), 0, 88);
        for (u32 i = 4; i < n; i++)
            for (int h = 0; h < 2; h++)
            {
                const int nib = (d[i] >> (4 * h)) & 15, st = Steps[idx];
                int diff = st >> 3;
                if (nib & 1) diff += st >> 2;
                if (nib & 2) diff += st >> 1;
                if (nib & 4) diff += st;
                pred = std::clamp(nib & 8 ? pred - diff : pred + diff, -32767, 32767);
                idx = std::clamp(idx + Index[nib & 7], 0, 88);
                c.pcm.push_back(pred / 32768.f);
            }
    }
    else return false;
    if (c.pcm.empty()) return false;
    if (loudness) *loudness = LoudnessOf(c.pcm, c.rate);
    std::lock_guard<std::mutex> g(lock);
    for (Cry& last : cries) last.leaving = true;   // (one at a time: a new one takes over from the last)
    cries.push_back(std::move(c));
    return true;
}

bool IronMusic::loadSeq(NDS* nds, const std::string& name, std::unique_ptr<SDAT>& sdat, std::unique_ptr<Player>& player)
{
    if (!archiveTried && nds) loadArchive(nds);
    if (!sdatData) return false;
    int id = -1;
    for (size_t i = 0; i < seqs.size(); i++) if (seqs[i].name == name) { id = int(i); break; }
    if (id < 0) return false;
    try
    {
        PseudoFile pf;
        pf.data = sdatData; pf.size = sdatSize; pf.pos = 0;
        sdat = std::make_unique<SDAT>(pf, (uint32_t)id);
        player = std::make_unique<Player>();
        player->sampleRate = rate.load() > 0 ? rate.load() : 48000;
        player->interpolation = INTERPOLATION_SINC;
        if (!player->Setup(sdat->sseq.get())) return false;
    }
    catch (...) { return false; }
    return true;
}

bool IronMusic::playSe(NDS* nds, const std::string& name, float gain)
{
    auto se = std::make_unique<Se>();
    if (!loadSeq(nds, name, se->sdat, se->player)) return false;
    se->gain = gain;
    std::lock_guard<std::mutex> g(lock);
    ses.push_back(std::move(se));
    return true;
}

bool IronMusic::playBgm(NDS* nds, const std::string& name, float fadeIn)
{
    if (!enabled || name.rfind("SEQ_BGM_", 0) != 0) return false;
    auto b = std::make_unique<Bgm>();   // (loaded outside the lock: decoding the samples takes a moment)
    if (!loadSeq(nds, name, b->sdat, b->player)) return false;
    b->ramp.gain = 0.f;
    b->ramp.to(1.f, fadeIn);
    std::lock_guard<std::mutex> g(lock);
    bgm = std::move(b);
    gameRamp.to(0.f, fadeIn);
    return true;
}

void IronMusic::stopBgm(float secs)
{
    std::lock_guard<std::mutex> g(lock);
    if (!bgm) return;
    bgm->ramp.to(0.f, secs);
    gameRamp.to(1.f, secs);
}

void IronMusic::dropEffects()
{
    std::lock_guard<std::mutex> g(lock);
    ses.clear();
    cries.clear();
}

int IronMusic::effectsWaiting()
{
    std::lock_guard<std::mutex> g(lock);
    return int(ses.size() + cries.size());
}

void IronMusic::Ramp::to(float t, float secs)
{
    target = t;
    perSecond = secs > 0 ? std::fabs(t - gain) / secs : 0.f;
}

float IronMusic::Ramp::next(int outRate)
{
    if (perSecond <= 0) gain = target;
    else if (gain < target) gain = std::min(target, gain + perSecond / std::max(1, outRate));
    else gain = std::max(target, gain - perSecond / std::max(1, outRate));
    return gain;
}

// A cry over the music (playCry `overMusic`): the cry's full scale, the music's gain under it, and how long
// the music takes to step back or return, seconds. Battle music peaks near 0.77 of full scale: 0.52 + 0.39.
static constexpr float CryOverMusic = 17000.f, MusicUnderCry = 0.5f, UnderCryEase = 0.06f;
static constexpr float CryLeaves = 0.05f;   // seconds: a cry cut off by the next one fades out, or it clicks

void IronMusic::mix(s16* out, int frames, int outRate, int volume256, bool muted, int fxVolume256)
{
    std::lock_guard<std::mutex> g(lock);
    rate = outRate;
    // the sound effects (playSe): played to their end (every track ended, every channel quiet)
    // or for 4 s at most, at the effects volume
    if (!ses.empty())
    {
        std::vector<uint8_t> sb(frames * 4);
        for (auto& sp : ses)
        {
            Se& se = *sp;
            Player& pl = *se.player;
            if ((int)pl.sampleRate != outRate) { pl.sampleRate = outRate; pl.secondsPerSample = 1.0 / outRate; }
            pl.GenerateSamples(sb, 0, frames);
            se.secs += double(frames) / std::max(1, outRate);
            if (muted) continue;
            for (int i = 0; i < frames * 2; i++)
            {
                const s16 v = (s16)(sb[i * 2] | (sb[i * 2 + 1] << 8));
                const s32 add = s32(v * se.gain) * fxVolume256 >> 8;
                out[i] = (s16)std::clamp(out[i] + add, -32768, 32767);
            }
        }
        ses.erase(std::remove_if(ses.begin(), ses.end(), [](const std::unique_ptr<Se>& sp) {
            if (sp->secs > 4.0) return true;
            const Player& pl = *sp->player;
            for (int c = 0; c < 16; c++) if (pl.channels[c].state != CS_NONE) return false;
            for (int t = 0; t < pl.nTracks; t++) if (!pl.tracks[pl.trackIds[t]].state[TS_END]) return false;
            return sp->secs > 0.05;
        }), ses.end());
    }
    // the cries (playCry): mono, resampled (linear) to the output rate, at the effects volume
    for (Cry& c : cries)
    {
        const double step = double(c.rate) / std::max(1, outRate);
        for (int i = 0; i < frames && c.pos < c.pcm.size(); i++, c.pos += step)
        {
            if (c.leaving && (c.gain -= 1 / (CryLeaves * outRate)) <= 0) { c.pos = double(c.pcm.size()); break; }
            if (muted) continue;
            const size_t k = size_t(c.pos);
            const float fr = float(c.pos - k);
            const float v = c.pcm[k] * (1 - fr) + (k + 1 < c.pcm.size() ? c.pcm[k + 1] : 0.f) * fr;
            const s32 add = s32(v * c.gain * (c.overMusic ? CryOverMusic : 26000.f)) * fxVolume256 >> 8;
            out[i * 2] = (s16)std::clamp(out[i * 2] + add, -32768, 32767);
            out[i * 2 + 1] = (s16)std::clamp(out[i * 2 + 1] + add, -32768, 32767);
        }
    }
    const float under = std::any_of(cries.begin(), cries.end(), [](const Cry& c) { return c.overMusic; }) ? MusicUnderCry : 1.f;
    cries.erase(std::remove_if(cries.begin(), cries.end(), [](const Cry& c) { return c.pos >= c.pcm.size(); }), cries.end());
    if (instances.empty() && !bgm) { underCry = under; return; }
    std::vector<uint8_t> buf(frames * 4);
    std::vector<s32> acc(frames * 2, 0);
    bool any = false;
    // the app's own music (playBgm), eased by its ramp; gone once faded out
    if (bgm)
    {
        Player& pl = *bgm->player;
        if ((int)pl.sampleRate != outRate) { pl.sampleRate = outRate; pl.secondsPerSample = 1.0 / outRate; }
        pl.GenerateSamples(buf, 0, frames);
        for (int i = 0; i < frames; i++)
        {
            const float k = bgm->ramp.next(outRate);
            s16 l = (s16)(buf[i * 4] | (buf[i * 4 + 1] << 8)), r = (s16)(buf[i * 4 + 2] | (buf[i * 4 + 3] << 8));
            acc[i * 2] += (s32)(l * k);
            acc[i * 2 + 1] += (s32)(r * k);
        }
        any = true;
        if (bgm->ramp.silent()) bgm.reset();
    }
    // the game's music under it: one gain per sample, shared by all its players
    std::vector<float> game(frames);
    for (int i = 0; i < frames; i++) game[i] = gameRamp.next(outRate);
    const bool gameSilent = gameRamp.silent();
    for (auto& kv : instances)
    {
        Instance& in = *kv.second;
        if (in.paused || !in.player) continue;
        Player& pl = *in.player;
        if ((int)pl.sampleRate != outRate)
        {
            pl.sampleRate = outRate;
            pl.secondsPerSample = 1.0 / outRate;
        }
        pl.tempoRate = in.tempoRatio;
        pl.GenerateSamples(buf, 0, frames);
        if (gameSilent) continue;   // (played on underneath the app's music, not heard)
        const float step = 1.0f / 256;   // fades follow the game smoothly (~5 ms)
        for (int i = 0; i < frames; i++)
        {
            in.shownGain += (in.gain - in.shownGain) * step * 16;
            const float k = in.shownGain * game[i];
            s16 l = (s16)(buf[i * 4] | (buf[i * 4 + 1] << 8)), r = (s16)(buf[i * 4 + 2] | (buf[i * 4 + 3] << 8));
            acc[i * 2] += (s32)(l * k);
            acc[i * 2 + 1] += (s32)(r * k);
        }
        any = true;
    }
    if (!any || muted) { underCry = under; return; }
    const float ease = (1 - MusicUnderCry) / (UnderCryEase * std::max(1, outRate));
    for (int i = 0; i < frames * 2; i++)
    {
        if (i % 2 == 0) underCry += std::clamp(under - underCry, -ease, ease);
        const s32 v = out[i] + s32(((acc[i] * volume256) >> 8) * underCry);
        out[i] = (s16)std::clamp(v, -32768, 32767);
    }
}
