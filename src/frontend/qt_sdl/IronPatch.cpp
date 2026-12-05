// Duotone: applying a BPS patch (see IronPatch.h; format in tools/bps.py):
//   "BPS1", number(source size), number(target size), number(metadata size), metadata,
//   actions, then u32 CRC32 of the source, of the target and of the patch before that last CRC.
//   number: 7 bits a byte, the high bit ends it, each continuation adds one more (+ shift).
//   action: number((length - 1) << 2 | command): 0 SourceRead (source at the output position),
//   1 TargetRead (literal bytes follow), 2 SourceCopy / 3 TargetCopy (number(|d| << 1 | sign)
//   moves that cursor; a TargetCopy may overlap what it writes: runs).
// Then Duotone's text recipe (tools/text_recipe.py, same format): the BPS makes the text files we
// change as zeros, and they're rebuilt here from the player's own text lines (decrypted, put
// together with our own words, encrypted again), so the patch carries none of the game's text.
// The recipe sits in the BPS's metadata after a 0 byte; the finished game's CRC32 is in it.
#include "IronPatch.h"

#include <QFile>
#include <QByteArray>
#include <cstring>
#include <vector>

namespace IronPatch
{

namespace
{

quint32 crcTable[256];

void initCrc()
{
    if (crcTable[1]) return;
    for (quint32 i = 0; i < 256; i++)
    {
        quint32 c = i;
        for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crcTable[i] = c;
    }
}

quint32 crc32(const uchar* data, qint64 size)
{
    initCrc();
    quint32 c = 0xFFFFFFFFu;
    for (qint64 i = 0; i < size; i++) c = crcTable[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

quint32 u32At(const uchar* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (quint32(p[3]) << 24); }

// BPS's variable-length number; false when the patch ends first
bool readNumber(const uchar* data, qint64 size, qint64& pos, quint64& n)
{
    n = 0;
    quint64 shift = 1;
    while (pos < size)
    {
        uchar x = data[pos++];
        n += (x & 0x7F) * shift;
        if (x & 0x80) return true;
        shift <<= 7;
        n += shift;
    }
    return false;
}

quint16 u16At(const uchar* p) { return quint16(p[0] | (p[1] << 8)); }

// a message file's line (tools/data/text.py): XOR with a key from its number, rotated left 3 bits
// after every code unit
void crypt(quint16* units, size_t n, quint32 index)
{
    quint16 k = quint16(0x7C89 + index * 0x2983);
    for (size_t i = 0; i < n; i++)
    {
        units[i] ^= k;
        k = quint16((k << 3) | (k >> 13));
    }
}

// The player's text file at `data` (one section): its line `j`, decrypted, without the 0xFFFF end.
bool sourceLine(const uchar* data, quint32 size, quint32 j, std::vector<quint16>& out)
{
    if (size < 16) return false;
    const quint32 lines = u16At(data + 2), base = u32At(data + 12);
    if (j >= lines || base + 4 + 8 * quint64(lines) > size) return false;
    const quint32 off = u32At(data + base + 4 + 8 * j), len = u16At(data + base + 8 + 8 * j);
    if (len == 0 || quint64(base) + off + 2 * quint64(len) > size) return false;
    out.resize(len);
    const uchar* p = data + base + off;
    for (quint32 i = 0; i < len; i++) out[i] = u16At(p + 2 * i);
    crypt(out.data(), len, j);
    if (out.back() != 0xFFFF) return false;
    out.pop_back();
    return true;
}

// The text recipe `r` (size `n`): every file it describes written into `o` (the BPS's result,
// `osize` bytes) from the player's game `s`. False when it's damaged or the result's CRC differs.
bool applyTextRecipe(const uchar* r, quint64 n, const uchar* s, quint64 ssize, uchar* o, quint64 osize)
{
    quint64 at = 0;
    bool ok = true;
    auto need = [&](quint64 k) { if (at + k > n) ok = false; return ok; };
    auto rd16 = [&]() -> quint32 { if (!need(2)) return 0; quint32 v = u16At(r + at); at += 2; return v; };
    auto rd32 = [&]() -> quint32 { if (!need(4)) return 0; quint32 v = u32At(r + at); at += 4; return v; };
    if (!need(12) || std::memcmp(r, "DTXR", 4) || u32At(r + 4) != 1) return false;
    at = 8;
    const quint32 crc = rd32();
    const quint32 nsrc = rd32();
    std::vector<std::pair<quint32, quint32>> sources;
    for (quint32 i = 0; i < nsrc && ok; i++)
    {
        const quint32 off = rd32(), len = rd32();
        if (quint64(off) + len > ssize) return false;
        sources.push_back({off, len});
    }
    const quint32 nfiles = rd32();
    std::vector<quint16> line, piece;
    std::vector<uchar> file;
    for (quint32 f = 0; f < nfiles && ok; f++)
    {
        const quint32 off = rd32(), len = rd32(), unk = rd32(), lines = rd32(), npad = rd32();
        if (!ok || quint64(off) + len > osize || lines > 0xFFFF || !need(npad)) return false;
        const uchar* pad = r + at;
        at += npad;
        // header (16) + section size (4) + the line table, then the lines
        file.assign(20 + 8 * size_t(lines), 0);
        std::vector<uchar> data;
        for (quint32 i = 0; i < lines && ok; i++)
        {
            const quint32 flags = rd16(), npieces = rd16();
            line.clear();
            for (quint32 k = 0; k < npieces && ok; k++)
            {
                if (!need(1)) return false;
                const uchar kind = r[at++];
                if (kind == 0 || kind == 1)
                {
                    const quint32 sid = rd16(), j = rd16();
                    quint32 start = 0, count = 0;
                    if (kind == 1) { start = rd16(); count = rd16(); }
                    if (!ok || sid >= sources.size() ||
                        !sourceLine(s + sources[sid].first, sources[sid].second, j, piece))
                        return false;
                    if (kind == 0) { start = 0; count = (quint32)piece.size(); }
                    if (quint64(start) + count > piece.size()) return false;
                    line.insert(line.end(), piece.begin() + start, piece.begin() + start + count);
                }
                else if (kind == 2)
                {
                    const quint32 count = rd16();
                    if (!need(2 * quint64(count))) return false;
                    for (quint32 u = 0; u < count; u++) line.push_back(u16At(r + at + 2 * u));
                    at += 2 * quint64(count);
                }
                else return false;
            }
            line.push_back(0xFFFF);
            if (line.size() > 0xFFFF) return false;
            crypt(line.data(), line.size(), i);
            uchar* e = file.data() + 20 + 8 * size_t(i);
            const quint32 where = 4 + 8 * lines + (quint32)data.size();
            for (int b = 0; b < 4; b++) e[b] = uchar(where >> (8 * b));
            e[4] = uchar(line.size()); e[5] = uchar(line.size() >> 8);
            e[6] = uchar(flags); e[7] = uchar(flags >> 8);
            for (quint16 u : line) { data.push_back(uchar(u)); data.push_back(uchar(u >> 8)); }
        }
        if (!ok) return false;
        file.insert(file.end(), data.begin(), data.end());
        file.insert(file.end(), pad, pad + npad);
        const quint32 section = (quint32)file.size() - 16;
        const quint32 head[4] = {1u | (lines << 16), section, unk, 16};
        for (int w = 0; w < 4; w++)
            for (int b = 0; b < 4; b++) file[4 * w + b] = uchar(head[w] >> (8 * b));
        for (int b = 0; b < 4; b++) file[16 + b] = uchar(section >> (8 * b));
        if (file.size() != len) return false;
        std::memcpy(o + off, file.data(), len);
    }
    return ok && at == n && crc32(o, osize) == crc;
}

QByteArray readAll(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return f.readAll();
}

}  // namespace

quint32 SourceCrc(const QString& patch)
{
    QByteArray p = readAll(patch);
    if (p.size() < 19 || std::memcmp(p.constData(), "BPS1", 4)) return 0;
    return u32At((const uchar*)p.constData() + p.size() - 12);
}

quint32 PatchCrc(const QString& patch)
{
    QFile f(patch);
    if (!f.open(QIODevice::ReadOnly) || f.size() < 19) return 0;
    f.seek(f.size() - 4);
    QByteArray t = f.read(4);
    return t.size() == 4 ? u32At((const uchar*)t.constData()) : 0;
}

bool Apply(const QString& sourcePath, const QString& patchPath, const QString& outPath, QString* error)
{
    auto fail = [&](const QString& why) { if (error) *error = why; return false; };
    QByteArray patchBytes = readAll(patchPath);
    const uchar* p = (const uchar*)patchBytes.constData();
    const qint64 psize = patchBytes.size();
    if (psize < 19 || std::memcmp(p, "BPS1", 4)) return fail("The Duotone patch is missing or damaged.");
    if (crc32(p, psize - 4) != u32At(p + psize - 4)) return fail("The Duotone patch is damaged.");

    QFile src(sourcePath);
    if (!src.open(QIODevice::ReadOnly)) return fail("Your game file can't be read.");
    const qint64 ssize = src.size();
    const uchar* s = src.map(0, ssize);          // the game is large: read it in place
    QByteArray srcCopy;
    if (!s) { srcCopy = src.readAll(); s = (const uchar*)srcCopy.constData(); }

    qint64 pos = 4;
    quint64 sourceSize, targetSize, metaSize;
    if (!readNumber(p, psize, pos, sourceSize) || !readNumber(p, psize, pos, targetSize) ||
        !readNumber(p, psize, pos, metaSize))
        return fail("The Duotone patch is damaged.");
    const qint64 metaAt = pos;
    if ((quint64)(psize - 12 - pos) < metaSize) return fail("The Duotone patch is damaged.");
    pos += (qint64)metaSize;
    if ((quint64)ssize != sourceSize || crc32(s, ssize) != u32At(p + psize - 12))
        return fail("This isn't a clean Pokemon Black 2 (US) game: Duotone needs an unmodified "
                    "dump of the US Black 2 cartridge.");

    QByteArray out((qsizetype)targetSize, Qt::Uninitialized);
    uchar* o = (uchar*)out.data();
    quint64 at = 0, srcRel = 0, tgtRel = 0;
    const qint64 end = psize - 12;
    while (pos < end)
    {
        quint64 word;
        if (!readNumber(p, end, pos, word)) return fail("The Duotone patch is damaged.");
        const quint64 cmd = word & 3, length = (word >> 2) + 1;
        if (at + length > targetSize) return fail("The Duotone patch is damaged.");
        if (cmd == 0)
        {
            if (at + length > sourceSize) return fail("The Duotone patch is damaged.");
            std::memcpy(o + at, s + at, length);
        }
        else if (cmd == 1)
        {
            if (pos + (qint64)length > end) return fail("The Duotone patch is damaged.");
            std::memcpy(o + at, p + pos, length);
            pos += length;
        }
        else
        {
            quint64 d;
            if (!readNumber(p, end, pos, d)) return fail("The Duotone patch is damaged.");
            const qint64 delta = (d & 1) ? -(qint64)(d >> 1) : (qint64)(d >> 1);
            if (cmd == 2)
            {
                srcRel += delta;
                if (srcRel + length > sourceSize) return fail("The Duotone patch is damaged.");
                std::memcpy(o + at, s + srcRel, length);
                srcRel += length;
            }
            else
            {
                tgtRel += delta;
                if (tgtRel >= at) return fail("The Duotone patch is damaged.");
                for (quint64 k = 0; k < length; k++) o[at + k] = o[tgtRel + k];   // may overlap
                tgtRel += length;
            }
        }
        at += length;
    }
    if (at != targetSize || crc32(o, targetSize) != u32At(p + psize - 8))
        return fail("Making Duotone went wrong (the result's checksum differs).");

    // the text recipe: after the description's 0 byte (a patch without one is a plain BPS)
    const uchar* meta = p + metaAt;
    const uchar* zero = (const uchar*)std::memchr(meta, 0, (size_t)metaSize);
    if (zero && zero + 5 <= meta + metaSize && !std::memcmp(zero + 1, "DTXR", 4) &&
        !applyTextRecipe(zero + 1, (quint64)(meta + metaSize - zero - 1), s, (quint64)ssize, o, targetSize))
        return fail("Making Duotone's text from your game went wrong.");

    // written to a temporary file first, so a cut-off write never leaves half a game
    QFile f(outPath + ".part");
    if (!f.open(QIODevice::WriteOnly) || f.write(out) != out.size()) return fail("There's no room to save Duotone.");
    f.close();
    QFile::remove(outPath);
    if (!QFile::rename(outPath + ".part", outPath)) return fail("Duotone couldn't be saved.");
    return true;
}

}
