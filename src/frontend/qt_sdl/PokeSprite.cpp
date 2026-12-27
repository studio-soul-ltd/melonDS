/*
    Duotone: a Pokemon's battle sprite rendered from the loaded ROM (GPL-3.0, same as melonDS).
    What and why: PokeSprite.h. The renderer is tools/extract_sprite.py's, ported line by line
    (draw_cell, frame_at, timeline, render), so the two agree pixel for pixel.
*/
#include "PokeSprite.h"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace melonDS;

namespace
{
u16 Rd16(const u8* p) { return u16(p[0] | p[1] << 8); }
u32 Rd32(const u8* p) { return p[0] | p[1] << 8 | p[2] << 16 | u32(p[3]) << 24; }
s16 RdS16(const u8* p) { return s16(Rd16(p)); }
s32 RdS32(const u8* p) { return s32(Rd32(p)); }

const char* const Nitro[] = {"RGCN", "RECN", "RNAN", "RCMN", "RAMN", "RLCN"};
bool IsNitro(const std::vector<u8>& d)
{
    if (d.size() < 4) return false;
    for (const char* m : Nitro) if (!memcmp(d.data(), m, 4)) return true;
    return false;
}

// Nintendo LZ11 / LZ10 (false = not valid). `n` = the unpacked size from the header.
bool Lz11(const u8* d, u32 len, std::vector<u8>& o)
{
    if (len < 4) return false;
    u32 n = d[1] | d[2] << 8 | d[3] << 16, i = 4;
    if (n == 0) { if (len < 8) return false; n = Rd32(d + 4); i = 8; }
    if (n > 0x400000) return false;
    o.clear();
    o.reserve(n);
    while (o.size() < n)
    {
        if (i >= len) return false;
        u8 flags = d[i++];
        for (int bit = 0; bit < 8 && o.size() < n; bit++)
        {
            if (!(flags & (0x80 >> bit))) { if (i >= len) return false; o.push_back(d[i++]); continue; }
            if (i + 1 >= len) return false;
            u8 a = d[i];
            u32 t = a >> 4, length, dist;
            if (t == 0) { if (i + 2 >= len) return false; length = ((a & 15) << 4 | d[i + 1] >> 4) + 0x11; dist = ((d[i + 1] & 15) << 8 | d[i + 2]) + 1; i += 3; }
            else if (t == 1) { if (i + 3 >= len) return false; length = ((a & 15) << 12 | d[i + 1] << 4 | d[i + 2] >> 4) + 0x111; dist = ((d[i + 2] & 15) << 8 | d[i + 3]) + 1; i += 4; }
            else { length = t + 1; dist = ((a & 15) << 8 | d[i + 1]) + 1; i += 2; }
            if (dist > o.size()) return false;
            for (u32 k = 0; k < length && o.size() < n; k++) o.push_back(o[o.size() - dist]);
        }
    }
    return true;
}
bool Lz10(const u8* d, u32 len, std::vector<u8>& o)
{
    if (len < 4 || d[0] != 0x10) return false;
    u32 n = d[1] | d[2] << 8 | d[3] << 16, i = 4;
    o.clear();
    o.reserve(n);
    while (o.size() < n)
    {
        if (i >= len) return false;
        u8 flags = d[i++];
        for (int bit = 0; bit < 8 && o.size() < n; bit++, flags <<= 1)
        {
            if (flags & 0x80)
            {
                if (i + 1 >= len) return false;
                u32 v = u32(d[i]) << 8 | d[i + 1];
                i += 2;
                u32 length = (v >> 12) + 3, disp = (v & 0xFFF) + 1;
                if (disp > o.size()) return false;
                for (u32 k = 0; k < length && o.size() < n; k++) o.push_back(o[o.size() - disp]);
            }
            else { if (i >= len) return false; o.push_back(d[i++]); }
        }
    }
    return true;
}

// a Nitro file's section data (after its 8-byte header), or -1
long Section(const std::vector<u8>& f, const char* magic)
{
    if (f.size() < 16) return -1;
    u32 off = Rd16(&f[12]), count = Rd16(&f[14]);
    for (u32 k = 0; k < count; k++)
    {
        if (off + 8 > f.size()) break;
        u32 size = Rd32(&f[off + 4]);
        if (!memcmp(&f[off], magic, 4)) return long(off + 8);
        if (size < 8) break;
        off += size;
    }
    return -1;
}

// --- the formats (extract_sprite.py: palettes, ncgr, anim_bank, nmcr, ncec) -----------------
struct Sheet { int w = 0, h = 0; std::vector<u8> px; };
bool Ncgr(const std::vector<u8>& f, Sheet& s)
{
    long c = Section(f, "RAHC");
    if (c < 0 || c + 24 > (long)f.size()) return false;
    u32 th = Rd16(&f[c]), tw = Rd16(&f[c + 2]), depth = Rd32(&f[c + 4]), linear = Rd32(&f[c + 12]), size = Rd32(&f[c + 16]);
    if (depth != 3) return false;   // 4bpp only (every battle sprite sheet)
    if (c + 24 + size > f.size()) size = u32(f.size() - c - 24);
    if (tw == 0xFFFF || th == 0xFFFF) { tw = 32; th = size * 2 / 64 / 32; }
    s.w = tw * 8; s.h = th * 8;
    if (s.w <= 0 || s.h <= 0 || s.w > 1024 || s.h > 1024) return false;
    s.px.assign(size_t(s.w) * s.h, 0);
    const u8* data = &f[c + 24];
    const u32 n = std::min<u32>(size * 2, u32(s.w * s.h));
    for (u32 i = 0; i < n; i++)
    {
        const u8 v = (data[i >> 1] >> (4 * (i & 1))) & 15;
        if (linear) s.px[i] = v;
        else
        {
            const u32 t = i / 64, r = i % 64, ty = t / tw, tx = t % tw;
            s.px[(ty * 8 + r / 8) * s.w + tx * 8 + r % 8] = v;
        }
    }
    return true;
}
bool Nclr(const std::vector<u8>& f, QRgb pal[16])
{
    long p = Section(f, "TTLP");
    if (p < 0 || p + 16 + 32 > (long)f.size()) return false;
    for (int i = 0; i < 16; i++)
    {
        const u16 c = Rd16(&f[p + 16 + 2 * i]);
        pal[i] = qRgba((c & 31) * 255 / 31, (c >> 5 & 31) * 255 / 31, (c >> 10 & 31) * 255 / 31, 255);
    }
    pal[0] = 0;
    return true;
}
struct Frame { int index = 0, duration = 0; double rot = 0, sx = 1, sy = 1, x = 0, y = 0; };
struct Seq { std::vector<Frame> frames; int total = 0; };
bool AnimBank(const std::vector<u8>& f, std::vector<Seq>& out)
{
    long a = Section(f, "KNBA");
    if (a < 0 || a + 16 > (long)f.size()) return false;
    const u8* b = &f[a];
    const u32 room = u32(f.size() - a);
    const u32 nSeq = Rd16(b), seqOff = Rd32(b + 4), frameOff = Rd32(b + 8), elemOff = Rd32(b + 12);
    out.assign(nSeq, Seq());
    for (u32 s = 0; s < nSeq; s++)
    {
        if (seqOff + s * 16 + 16 > room) return false;
        const u8* q = b + seqOff + s * 16;
        const u32 count = Rd16(q), typ = Rd32(q + 4), off = Rd32(q + 12);
        const u32 etype = typ & 0xFFFF;
        for (u32 j = 0; j < count; j++)
        {
            if (frameOff + off + j * 8 + 8 > room) return false;
            const u8* fr = b + frameOff + off + j * 8;
            const u32 e = elemOff + Rd32(fr);
            Frame x;
            x.duration = Rd16(fr + 4);
            if (e + (etype == 1 ? 16u : etype == 0 ? 2u : 8u) > room) return false;
            const u8* el = b + e;
            if (etype == 0) x.index = Rd16(el);
            else if (etype == 1)
            {
                x.index = Rd16(el);
                x.rot = Rd16(el + 2) * 360.0 / 65536;
                x.sx = RdS32(el + 4) / 4096.0;
                x.sy = RdS32(el + 8) / 4096.0;
                x.x = RdS16(el + 12);
                x.y = RdS16(el + 14);
            }
            else { x.index = Rd16(el); x.x = RdS16(el + 4); x.y = RdS16(el + 6); }
            out[s].frames.push_back(x);
            out[s].total += x.duration;
        }
    }
    return true;
}
struct Node { int cellAnim = 0, x = 0, y = 0; };
bool Nmcr(const std::vector<u8>& f, std::vector<std::vector<Node>>& out)
{
    long m = Section(f, "KBCM");
    if (m < 0 || m + 12 > (long)f.size()) return false;
    const u8* b = &f[m];
    const u32 room = u32(f.size() - m);
    const u32 count = Rd16(b), mcOff = Rd32(b + 4), nodeOff = Rd32(b + 8);
    out.assign(count, {});
    for (u32 i = 0; i < count; i++)
    {
        if (mcOff + i * 8 + 8 > room) return false;
        const u8* q = b + mcOff + i * 8;
        const u32 n = Rd16(q), off = Rd32(q + 4);
        for (u32 j = 0; j < n; j++)
        {
            if (nodeOff + off + j * 8 + 8 > room) return false;
            const u8* nd = b + nodeOff + off + j * 8;
            out[i].push_back(Node{Rd16(nd), RdS16(nd + 2), RdS16(nd + 4)});
        }
    }
    return true;
}
using Rect = PokeSprite::CellPicture;
bool Ncec(const std::vector<u8>& f, std::vector<std::vector<Rect>>& cells)
{
    if (f.size() < 12) return false;
    const u32 count = std::min<u32>(Rd32(&f[0]), 1024);
    cells.assign(count, {});
    for (u32 i = 0; i < count; i++)
        for (int k = 0; k < 2; k++)
        {
            const size_t o = 12 + 48 * i + 24 * k;
            if (o + 24 > f.size()) return i > 0;
            const s32 x = RdS32(&f[o]), y = RdS32(&f[o + 4]), w = RdS32(&f[o + 8]), h = RdS32(&f[o + 12]);
            const s32 u = RdS32(&f[o + 16]), v = RdS32(&f[o + 20]);
            if (w && h) cells[i].push_back(Rect{x / 256.0, -y / 256.0, w / 4096.0, h / 4096.0, u / 4096.0, v / 4096.0});
        }
    return true;
}

// --- drawing (2x3 matrices: a b tx / c d ty) ---------------------------------------------------
struct M { double a, b, tx, c, d, ty; };
M Srt(double rot = 0, double sx = 1, double sy = 1, double tx = 0, double ty = 0)
{
    const double r = rot * M_PI / 180, co = std::cos(r), si = std::sin(r);   // positive = clockwise (y down)
    return M{co * sx, -si * sy, tx, si * sx, co * sy, ty};
}
M Mul(const M& a, const M& b)   // a after b
{
    return M{a.a * b.a + a.b * b.c, a.a * b.b + a.b * b.d, a.a * b.tx + a.b * b.ty + a.tx,
             a.c * b.a + a.d * b.c, a.c * b.b + a.d * b.d, a.c * b.tx + a.d * b.ty + a.ty};
}
QTransform ToQt(const M& m) { return QTransform(m.a, m.c, m.b, m.d, m.tx, m.ty); }
M FrameM(const Frame& f) { return Srt(f.rot, f.sx, f.sy, f.x, f.y); }

void DrawCell(std::vector<u8>& cv, const Sheet& sh, const std::vector<Rect>& cell, const M& m)
{
    const double det = m.a * m.d - m.b * m.c;
    if (std::fabs(det) < 1e-9) return;
    const double i0 = m.d / det, i1 = -m.b / det, i2 = -m.c / det, i3 = m.a / det;
    const int N = PokeSprite::Canvas;
    for (const Rect& r : cell)
    {
        const double cx[4] = {r.x, r.x + r.w, r.x, r.x + r.w}, cy[4] = {r.y, r.y, r.y + r.h, r.y + r.h};
        double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
        for (int k = 0; k < 4; k++)
        {
            const double X = m.a * cx[k] + m.b * cy[k] + m.tx, Y = m.c * cx[k] + m.d * cy[k] + m.ty;
            x0 = std::min(x0, X); x1 = std::max(x1, X); y0 = std::min(y0, Y); y1 = std::max(y1, Y);
        }
        const int X0 = std::max(0, (int)std::floor(x0)), X1 = std::min(N, (int)std::ceil(x1));
        const int Y0 = std::max(0, (int)std::floor(y0)), Y1 = std::min(N, (int)std::ceil(y1));
        for (int Y = Y0; Y < Y1; Y++)
            for (int X = X0; X < X1; X++)
            {
                const double dx = X + 0.5 - m.tx, dy = Y + 0.5 - m.ty;
                const double lx = i0 * dx + i1 * dy - r.x, ly = i2 * dx + i3 * dy - r.y;
                if (lx < 0 || lx >= r.w || ly < 0 || ly >= r.h) continue;
                const int tx = int(r.u + lx), ty = int(r.v + ly);
                if (tx < 0 || tx >= sh.w || ty < 0 || ty >= sh.h) continue;
                const u8 v = sh.px[size_t(ty) * sh.w + tx];
                if (v) cv[size_t(Y) * N + X] = v;
            }
    }
}
const Frame* FrameAt(const Seq& s, long long t)
{
    if (s.frames.empty()) return nullptr;
    const int total = std::max(1, s.total);
    t %= total;
    for (const Frame& f : s.frames)
    {
        if (t < f.duration) return &f;
        t -= f.duration;
    }
    return &s.frames.back();
}
// the body frame at step t and how long its puppet has been showing
const Frame* Timeline(const Seq& body, long long t, long long& local)
{
    if (body.frames.empty()) return nullptr;
    const int total = std::max(1, body.total);
    t %= total;
    long long start = 0, runStart = 0;
    int prev = -1;
    const Frame* bf = nullptr;
    for (const Frame& f : body.frames)
    {
        bf = &f;
        if (f.index != prev) { runStart = start; prev = f.index; }
        if (t < start + f.duration) break;
        start += f.duration;
    }
    local = t - runStart;
    return bf;
}
}  // namespace

int PokeSprite::Anim::frameAt(long long t) const
{
    if (dur.empty()) return 0;
    t %= std::max(1, total);
    for (size_t i = 0; i < dur.size(); i++)
    {
        if (t < dur[i]) return int(i);
        t -= dur[i];
    }
    return int(dur.size()) - 1;
}

void PokeSprite::setRom(const u8* r, u32 len)
{
    if (r == rom && len == romLen) return;
    rom = r;
    romLen = len;
    lastKey = {-1, -1, false, false, false};
    lastOk = false;
}

const u8* PokeSprite::romFile(const std::string& path, u32& len) const
{
    return RomFile(rom, romLen, path, len);
}

const u8* PokeSprite::RomFile(const u8* rom, u32 romLen, const std::string& path, u32& len)
{
    len = 0;
    if (!rom || romLen < 0x200) return nullptr;
    const u32 fntOff = Rd32(rom + 0x40), fntSize = Rd32(rom + 0x44), fatOff = Rd32(rom + 0x48), fatSize = Rd32(rom + 0x4C);
    if (fntOff + fntSize > romLen || fatOff + fatSize > romLen) return nullptr;
    const u8* fnt = rom + fntOff;
    u32 dir = 0;
    size_t at = 0;
    while (at <= path.size())
    {
        size_t slash = path.find('/', at);
        const bool last = slash == std::string::npos;
        const std::string name = path.substr(at, last ? std::string::npos : slash - at);
        if (dir * 8 + 8 > fntSize) return nullptr;
        u32 sub = Rd32(fnt + dir * 8), file = Rd16(fnt + dir * 8 + 4);
        bool found = false;
        while (sub < fntSize)
        {
            const u8 b = fnt[sub];
            if (!b) break;
            const u32 n = b & 0x7F;
            const bool isDir = b & 0x80;
            if (sub + 1 + n + (isDir ? 2 : 0) > fntSize) return nullptr;
            const bool match = n == name.size() && !memcmp(fnt + sub + 1, name.data(), n);
            if (isDir)
            {
                const u32 id = Rd16(fnt + sub + 1 + n) & 0xFFF;
                if (match && !last) { dir = id; found = true; break; }
                sub += 1 + n + 2;
            }
            else
            {
                if (match && last)
                {
                    if (file * 8 + 8 > fatSize) return nullptr;
                    const u32 s = Rd32(rom + fatOff + file * 8), e = Rd32(rom + fatOff + file * 8 + 4);
                    if (e < s || e > romLen) return nullptr;
                    len = e - s;
                    return rom + s;
                }
                sub += 1 + n;
                file++;
            }
        }
        if (!found) return nullptr;
        at = slash + 1;
    }
    return nullptr;
}

std::vector<u8> PokeSprite::Unpack(const u8* d, u32 len)
{
    std::vector<u8> o;
    if (len >= 4 && d[0] == 0x11 && Lz11(d, len, o) && IsNitro(o)) return o;
    if (len >= 4 && d[0] == 0x10 && Lz10(d, len, o) && IsNitro(o)) return o;
    return std::vector<u8>(d, d + len);
}

const u8* PokeSprite::NarcMemberAt(const u8* narc, u32 len, int index, u32& size)
{
    size = 0;
    if (!narc || len < 0x10 || memcmp(narc, "NARC", 4) || index < 0) return nullptr;
    const u32 hdr = Rd16(narc + 0xC);
    if (hdr + 12 > len || memcmp(narc + hdr, "BTAF", 4)) return nullptr;
    const u8* fat = narc + hdr;
    const u32 fatSize = Rd32(fat + 4), count = Rd16(fat + 8);
    if (hdr + fatSize + 8 > len || u32(index) >= count || 12 + u32(index) * 8 + 8 > fatSize) return nullptr;
    const u8* fnt = fat + fatSize;
    const u32 fntSize = Rd32(fnt + 4);
    const u32 gmif = hdr + fatSize + fntSize;
    if (gmif + 8 > len || memcmp(narc + gmif, "GMIF", 4)) return nullptr;
    const u32 s = Rd32(fat + 12 + index * 8), e = Rd32(fat + 12 + index * 8 + 4);
    if (e < s || gmif + 8 + e > len) return nullptr;
    size = e - s;
    return narc + gmif + 8 + s;
}

std::vector<u8> PokeSprite::NarcMember(const u8* narc, u32 len, int index)
{
    u32 size = 0;
    const u8* d = NarcMemberAt(narc, len, index, size);
    if (!d || size == 0) return {};
    return Unpack(d, size);
}

bool PokeSprite::renderSide(const u8* narc, u32 len, const Entries& e, int side, bool female, bool shiny, Anim& out,
                            bool trainer) const
{
    // a Pokemon's side: +2 sheet (+3 female), +4 NCER, +5 NANR, +6 NMCR, +7 NMAR, +8 NCEC;
    // a trainer's 8 files: +1 sheet, +2 NCER, +3 NANR, +4 NMCR, +5 NMAR, +6 NCEC, +7 NCLR
    // (tools/data/pokegra.py _TRAINER_ROLES): the sheet one file earlier, the rest two
    const int base = trainer ? e.base - 2 : e.base + FilesPerSide * side;
    SetFiles f;
    f.sheet = trainer ? e.base + 1 : base + 2;
    f.femaleSheet = female && !trainer ? base + 3 : -1;
    f.cellAnims = base + 5;
    f.puppets = base + 6;
    f.body = base + 7;
    f.cells = base + CellsFile;
    f.pal = shiny ? e.shiny : e.pal;
    return renderSet(narc, len, f, 0, out);   // body sequence 0: the battle idle loop (a trainer's intro)
}

bool PokeSprite::introProfessor(int seq, Anim& out) const
{
    out = Anim();
    u32 len = 0;
    const u8* narc = romFile("a/1/6/8", len);
    if (!narc) return false;
    // the intro archive's one MCSS set (ov294 0x21A3FA8), found 2026-12-10 by drawing it:
    // 24 NANR, 25 sheet, 26 NCEC, 27 NCER (unused here, as for every set), 28 NCLR, 29 NMAR, 30 NMCR
    SetFiles f;
    f.sheet = 25;
    f.cellAnims = 24;
    f.puppets = 30;
    f.body = 29;
    f.cells = 26;
    f.pal = 28;
    return renderSet(narc, len, f, seq, out);
}

bool PokeSprite::renderSet(const u8* narc, u32 len, const SetFiles& files, int seqIndex, Anim& out) const
{
    out = Anim();
    std::vector<u8> sheetFile;
    if (files.femaleSheet >= 0) sheetFile = NarcMember(narc, len, files.femaleSheet);   // the female sheet, when there is one
    if (sheetFile.empty()) sheetFile = NarcMember(narc, len, files.sheet);
    Sheet sheet;
    QRgb pal[16];
    std::vector<Seq> cellAnims, body;
    std::vector<std::vector<Node>> puppets;
    std::vector<std::vector<Rect>> cells;
    if (!Ncgr(sheetFile, sheet) || !Nclr(NarcMember(narc, len, files.pal), pal)
        || !AnimBank(NarcMember(narc, len, files.cellAnims), cellAnims) || !Nmcr(NarcMember(narc, len, files.puppets), puppets)
        || !AnimBank(NarcMember(narc, len, files.body), body) || !Ncec(NarcMember(narc, len, files.cells), cells)
        || seqIndex < 0 || seqIndex >= (int)body.size())
        return false;

    // a flipbook: the PILF block after the CHAR block (flipbook.cpp's layout)
    struct Flip { int w = 0, h = 0, sx = 0, sy = 0; std::vector<std::pair<int, int>> steps; std::vector<std::vector<u8>> frames; int total = 0; } flip;
    {
        long c = Section(sheetFile, "RAHC");
        size_t b = c >= 8 ? size_t(c - 8) : sheetFile.size();
        for (int k = 0; k < 3 && b + 8 <= sheetFile.size(); k++)
        {
            const u32 size = Rd32(&sheetFile[b + 4]);
            if (size < 8) break;
            b += size;
            if (b + 8 + 16 > sheetFile.size() || memcmp(&sheetFile[b], "PILF", 4)) continue;
            const u8* p = &sheetFile[b + 8];
            const size_t room = sheetFile.size() - b - 8;
            const int nFrames = Rd16(p + 2), nSteps = Rd16(p + 4), pathLen = Rd16(p + 14);
            flip.w = Rd16(p + 6); flip.h = Rd16(p + 8); flip.sx = Rd16(p + 10); flip.sy = Rd16(p + 12);
            if (16 + size_t(pathLen) + nSteps * 4 + nFrames * 8 > room) break;
            const std::string path((const char*)p + 16, strnlen((const char*)p + 16, pathLen));
            const u8* steps = p + 16 + pathLen;
            const u8* table = steps + nSteps * 4;
            u32 flen = 0;
            const u8* ff = romFile(path, flen);
            if (!ff) break;
            for (int i = 0; i < nFrames; i++)
            {
                const u32 off = Rd32(table + 8 * i), n = Rd32(table + 8 * i + 4);
                std::vector<u8> fr;
                if (off + n > flen || !Lz10(ff + off, n, fr) || fr.size() < size_t(flip.w / 2) * flip.h) { flip.frames.clear(); break; }
                flip.frames.push_back(std::move(fr));
            }
            if (flip.frames.empty()) break;
            for (int i = 0; i < nSteps; i++)
            {
                flip.steps.push_back({Rd16(steps + 4 * i), Rd16(steps + 4 * i + 2)});
                flip.total += flip.steps.back().second;
            }
            break;
        }
        if (flip.total <= 0) flip.steps.clear();
    }

    const Seq& seq = body[seqIndex];
    const int total = !flip.steps.empty() ? flip.total : std::max(1, seq.total);
    const int N = Canvas;
    std::vector<std::vector<u8>> uniq;
    std::vector<Pose> poses;
    int shownFlip = -1;
    for (int t = 0; t < total; t++)
    {
        if (!flip.steps.empty())
        {
            // the flipbook frame of this step, written over the sheet where the still's cell reads it
            long long tt = t;
            int f = flip.steps.back().first;
            for (const auto& [fi, d] : flip.steps) { if (tt < d) { f = fi; break; } tt -= d; }
            if (f != shownFlip && f >= 0 && f < (int)flip.frames.size())
            {
                shownFlip = f;
                const std::vector<u8>& fr = flip.frames[f];
                for (int y = 0; y < flip.h; y++)
                    for (int x = 0; x < flip.w; x++)
                    {
                        const int X = flip.sx + x, Y = flip.sy + y;
                        if (X < sheet.w && Y < sheet.h) sheet.px[size_t(Y) * sheet.w + X] = (fr[y * (flip.w / 2) + x / 2] >> (4 * (x & 1))) & 15;
                    }
            }
        }
        std::vector<u8> cv(size_t(N) * N, 0);
        Pose pose;
        pose.flipFrame = std::max(0, shownFlip);
        long long local = 0;
        const Frame* bf = Timeline(seq, t, local);
        if (bf && bf->index >= 0 && bf->index < (int)puppets.size())
        {
            const M origin = Srt(0, 1, 1, OriginX, OriginY), whole = FrameM(*bf);
            const auto& nodes = puppets[bf->index];
            for (auto it = nodes.rbegin(); it != nodes.rend(); ++it)   // node 0 on top
            {
                if (it->cellAnim < 0 || it->cellAnim >= (int)cellAnims.size()) continue;
                const Frame* fr = FrameAt(cellAnims[it->cellAnim], local);
                if (!fr || fr->index < 0 || fr->index >= (int)cells.size()) continue;
                const M at = Mul(whole, Mul(Srt(0, 1, 1, it->x, it->y), FrameM(*fr)));
                DrawCell(cv, sheet, cells[fr->index], Mul(origin, at));
                if (std::fabs(at.a * at.d - at.b * at.c) > 1e-6) pose.parts.push_back(Part{fr->index, ToQt(at)});
            }
            std::reverse(pose.parts.begin(), pose.parts.end());
        }
        if (!uniq.empty() && uniq.back() == cv) out.dur.back()++;
        else { uniq.push_back(std::move(cv)); poses.push_back(std::move(pose)); out.dur.push_back(1); }
    }
    // crop every frame to the loop's bounding box
    int x0 = N, y0 = N, x1 = -1, y1 = -1;
    for (const auto& cv : uniq)
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++)
                if (cv[size_t(y) * N + x]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    if (x1 < 0) return false;
    out.box = QRect(x0 - OriginX, y0 - OriginY, x1 - x0 + 1, y1 - y0 + 1);
    for (const auto& cv : uniq)
    {
        QImage img(x1 - x0 + 1, y1 - y0 + 1, QImage::Format_ARGB32_Premultiplied);
        for (int y = y0; y <= y1; y++)
        {
            QRgb* row = (QRgb*)img.scanLine(y - y0);
            for (int x = x0; x <= x1; x++) row[x - x0] = pal[cv[size_t(y) * N + x]];
        }
        out.frames.push_back(img);
    }
    out.poses = std::move(poses);
    out.total = total;
    out.flipbook = !flip.steps.empty();
    out.ok = true;
    return true;
}

bool PokeSprite::renderTrainer(int sprite, Anim& out) const
{
    out = Anim();
    u32 len = 0;
    const u8* narc = romFile("a/0/7/1", len);
    if (!narc || sprite < 0) return false;
    return renderSide(narc, len, Entries{8 * sprite, 8 * sprite + 7, 8 * sprite + 7}, 0, false, false, out, true);
}

QImage PokeSprite::Picture(const Anim& a, int scale, int frame)
{
    if (!a.ok || a.frames.empty()) return QImage();
    const QImage& f = a.frames[frame < 0 || frame >= (int)a.frames.size() ? a.frames.size() - 1 : frame];
    QImage big = f.scaled(f.width() * scale, f.height() * scale, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    return big.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

// a Nitro info block (apicula's nitro/info_block.rs): u8 0, u8 count, u16 size; u16, u16, u32,
// count x u32 (the name tree); u16 datum size, u16; count data; count 16-byte names. Returns the
// datum's offset for `name` (null: the first one's), 0 when not there.
static u32 InfoFind(const u8* d, u32 len, u32 at, const char* name)
{
    if (at + 4 > len || d[at] != 0) return 0;
    const u32 count = d[at + 1];
    u32 p = at + 4 + 8 + 4 * count;
    if (p + 4 > len) return 0;
    const u32 size = Rd16(d + p);
    const u32 data = p + 4, names = data + count * size;
    if (names + 16 * count > len) return 0;
    if (!name) return count ? data : 0;
    const size_t n = strlen(name);
    for (u32 i = 0; i < count; i++)
    {
        const u8* nm = d + names + 16 * i;
        if (n <= 16 && !memcmp(nm, name, n) && (n == 16 || nm[n] == 0)) return data + i * size;
    }
    return 0;
}

// The TEX0 block of a BMD0 / BTX0 file (`magic`), 0 when there is none
static u32 Tex0Block(const u8* file, u32 len, const char* magic)
{
    if (!file || len < 0x14 || memcmp(file, magic, 4)) return 0;
    const u32 blocks = Rd16(file + 0xE);
    for (u32 i = 0; i < blocks && 0x10 + 4 * i + 4 <= len; i++)
    {
        const u32 o = Rd32(file + 0x10 + 4 * i);
        if (o + 0x3C <= len && !memcmp(file + o, "TEX0", 4)) return o;
    }
    return 0;
}

// One texture of a TEX0 block `t`: the texture whose info datum is at `ti`, in the palette whose
// datum is at `pi` (offsets into t; 0 = none: a null image). 2, 4 and 8 bits a texel only. Colour 0
// is clear when the texture says so, or always (`clearFirst`).
static QImage Tex0Image(const u8* t, u32 tlen, u32 ti, u32 pi, bool clearFirst = false)
{
    if (!ti || !pi) return QImage();
    const u32 texData = Rd32(t + 0x14);
    const u32 palLen = u32(Rd16(t + 0x30)) << 3, palData = Rd32(t + 0x38);
    const u32 params = Rd32(t + ti);
    const int w = 8 << ((params >> 20) & 7), h = 8 << ((params >> 23) & 7), fmt = (params >> 26) & 7;
    const bool clear0 = clearFirst || ((params >> 29) & 1);
    const int bits = fmt == 2 ? 2 : fmt == 3 ? 4 : fmt == 4 ? 8 : 0;
    if (!bits) return QImage();
    const u32 off = texData + ((params & 0xFFFF) << 3), bytes = u32(w * h * bits / 8);
    const u32 poff = palData + (u32(Rd16(t + pi)) << 3);
    if (off + bytes > tlen || poff >= tlen) return QImage();
    const u32 colours = std::min<u32>(1u << bits, (std::min(tlen, palData + palLen) - poff) / 2);
    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; y++)
    {
        QRgb* row = (QRgb*)img.scanLine(y);
        for (int x = 0; x < w; x++)
        {
            const u32 i = u32(y * w + x);
            const u32 c = (t[off + i * bits / 8] >> ((i * bits) % 8)) & ((1u << bits) - 1);
            if ((clear0 && c == 0) || c >= colours) { row[x] = 0; continue; }
            const u16 v = Rd16(t + poff + 2 * c);
            // BGR555 -> 8 bits a channel as the 3D engine shows it (x << 3 | x >> 2)
            auto ch = [](u32 x) { return int(x << 3 | x >> 2); };
            row[x] = qRgb(ch(v & 31), ch((v >> 5) & 31), ch((v >> 10) & 31));
        }
    }
    return img;
}

QImage PokeSprite::BmdTexture(const u8* bmd, u32 len, const char* name)
{
    const u32 tex = Tex0Block(bmd, len, "BMD0");
    if (!tex) return QImage();
    const u8* t = bmd + tex;
    const u32 tlen = len - tex;
    const std::string pn = std::string(name) + "_pl";
    return Tex0Image(t, tlen, InfoFind(t, tlen, Rd16(t + 0x0E), name), InfoFind(t, tlen, Rd32(t + 0x34), pn.c_str()));
}

QImage PokeSprite::BtxTexture(const u8* btx, u32 len)
{
    const u32 tex = Tex0Block(btx, len, "BTX0");
    if (!tex) return QImage();
    const u8* t = btx + tex;
    const u32 tlen = len - tex;
    return Tex0Image(t, tlen, InfoFind(t, tlen, Rd16(t + 0x0E), nullptr), InfoFind(t, tlen, Rd32(t + 0x34), nullptr), true);
}

std::vector<QImage> PokeSprite::mapSprite(int model) const
{
    std::vector<QImage> out;
    u32 tableLen = 0, setsLen = 0;
    const u8* table = romFile("a/0/4/7", tableLen);
    const u8* sets = romFile("a/0/4/8", setsLen);
    if (!table || !sets) return out;
    // u32 count, then 28 bytes a model: its id, and at +16 its file (u16 each; Duotone docs/FOLLOWERS_PLAN.md)
    constexpr u32 Entry = 28, Id = 0, File = 16;
    const std::vector<u8> models = NarcMember(table, tableLen, 0);
    for (u32 at = 4; at + Entry <= models.size(); at += Entry)
    {
        if (Rd16(models.data() + at + Id) != model) continue;
        const std::vector<u8> set = NarcMember(sets, setsLen, Rd16(models.data() + at + File));
        const u32 tex = Tex0Block(set.data(), u32(set.size()), "BTX0");
        if (!tex) return out;
        const u8* t = set.data() + tex;
        const u32 tlen = u32(set.size()) - tex, names = Rd16(t + 0x0E), palette = InfoFind(t, tlen, Rd32(t + 0x34), nullptr);
        if (names + 2 > tlen) return out;
        // Named by how many there are: "t4x4x24.0" to "t4x4x24.23" the player's, "t4x4x17.0" ... Hugh's
        const std::string each = "t4x4x" + std::to_string(t[names + 1]) + ".";
        for (int i = 0;; i++)
        {
            const QImage img = Tex0Image(t, tlen, InfoFind(t, tlen, names, (each + std::to_string(i)).c_str()), palette, true);
            if (img.isNull()) return out;
            out.push_back(img);
        }
    }
    return out;
}

QImage PokeSprite::Trim(const QImage& img)
{
    if (img.isNull()) return img;
    const QRect drawn = DrawnRect(img);
    return drawn.isEmpty() ? QImage() : img.convertToFormat(QImage::Format_ARGB32_Premultiplied).copy(drawn);
}

QRect PokeSprite::DrawnRect(const QImage& img)
{
    const QImage f = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    int x0 = f.width(), y0 = f.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < f.height(); y++)
    {
        const QRgb* row = (const QRgb*)f.constScanLine(y);
        for (int x = 0; x < f.width(); x++)
            if (qAlpha(row[x])) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    }
    return QRect(QPoint(x0, y0), QPoint(x1, y1));
}

QImage PokeSprite::introArt(int gender, bool dim) const
{
    u32 len = 0;
    const u8* narc = romFile("a/1/6/8", len);
    if (!narc) return QImage();
    const char* name = gender == 1 ? (dim ? "int_swan_f.1" : "int_swan_f.2") : (dim ? "int_swan_m.1" : "int_swan_m.2");
    for (int i = 0; i < 64; i++)
    {
        const std::vector<u8> m = NarcMember(narc, len, i);
        if (m.empty()) { if (i > 32) break; continue; }
        if (m.size() < 4 || memcmp(m.data(), "BMD0", 4)) continue;
        QImage img = BmdTexture(m.data(), u32(m.size()), name);
        if (!img.isNull()) return img;
    }
    return QImage();
}

PokeSprite::Which PokeSprite::spriteOf(int cellsFile) const
{
    const auto side = [&](int base) { return cellsFile == base + CellsFile ? 0 : cellsFile == base + FilesPerSide + CellsFile ? 1 : -1; };
    // (a form that differs only in its colours has its species' files: that comes first in the map)
    for (const auto& [who, files] : forms)
        if (who.first > 0 && side(files.base) >= 0) return {who.first, who.second, side(files.base) == 1};
    const int species = cellsFile / FilesPerSpecies;
    if (species < 1 || side(FilesPerSpecies * species) < 0) return {};
    return {species, 0, side(FilesPerSpecies * species) == 1};
}

std::vector<std::vector<PokeSprite::CellPicture>> PokeSprite::cells(int cellsFile) const
{
    std::vector<std::vector<CellPicture>> out;
    u32 len = 0;
    if (const u8* narc = romFile("a/0/0/4", len)) Ncec(NarcMember(narc, len, cellsFile), out);
    return out;
}

bool PokeSprite::render(int species, int form, bool female, bool shiny, bool egg, Anim& front, Anim& back)
{
    const auto key = std::make_tuple(egg ? -1 : species, egg ? (species == 490 ? 1 : 0) : form, female, shiny, egg);
    if (key == lastKey) { front = lastFront; back = lastBack; return lastOk; }
    lastKey = key;
    lastOk = false;
    lastFront = lastBack = Anim();
    u32 len = 0;
    const u8* narc = romFile("a/0/0/4", len);
    if (!narc) return false;
    Entries e{FilesPerSpecies * species, FilesPerSpecies * species + 18, FilesPerSpecies * species + 19};
    auto f = forms.find({std::get<0>(key), std::get<1>(key)});
    if (f != forms.end()) e = f->second;
    else if (egg) return false;
    renderSide(narc, len, e, 0, female, shiny, lastFront);
    renderSide(narc, len, e, 1, female, shiny, lastBack);
    lastOk = lastFront.ok;
    front = lastFront;
    back = lastBack;
    return lastOk;
}
