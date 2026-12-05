/*
    Duotone: the caught screen (GPL-3.0, same as melonDS). What and why: CaughtScreen.h and
    docs/MENUS.md "The caught screen".
*/
#include "CaughtScreen.h"

#include <QFile>
#include <QJsonArray>
#include <QPainterPath>
#include <QTextLayout>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "AffixScreens.h"
#include "MenuScreens.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PanelStyle.h"
#include "TextUI.h"

using namespace melonDS;

namespace
{
// the game's facts (CaughtScreen.h)
const u32 SetupResult = 0xA8, SetupPlace = 0xAC, SetupFoeParty = 0x28;
const u32 ResultCaught = 5;
const u32 GameDataParty = 0x194, SaveParty = 0x18E00, SaveDex = 0x21400, DexCaught = 8, DexBytes = 0x54;
const u32 PartyRecord = 220;
const char SetupName[] = "btl_setup.c";
const u32 HeapNameToData[2] = {0x18, 0x1C}, HeapNameFromHeader = 0x14;
const u16 HeapUsed = 0x5544;
const int RegionalFile = 826, NotRegional = 999;
const int BtnA = 1 << 0, BtnStart = 1 << 3;

bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }
u32 Rd32(NDS* nds, u32 a) { u32 v; memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 4); return v; }
u16 Rd16(NDS* nds, u32 a) { u16 v; memcpy(&v, &nds->MainRAM[a & nds->MainRAMMask], 2); return v; }
u8 Rd8(NDS* nds, u32 a) { return nds->MainRAM[a & nds->MainRAMMask]; }
u16 Get16(const u8* p) { return u16(p[0] | p[1] << 8); }
u32 Get32(const u8* p) { return u32(p[0] | p[1] << 8 | p[2] << 16 | u32(p[3]) << 24); }

const char* Orders[24] = {"ABCD", "ABDC", "ACBD", "ACDB", "ADBC", "ADCB", "BACD", "BADC",
                          "BCAD", "BCDA", "BDAC", "BDCA", "CABD", "CADB", "CBAD", "CBDA",
                          "CDAB", "CDBA", "DABC", "DACB", "DBAC", "DBCA", "DCAB", "DCBA"};
void Crypt(u16* w, int n, u32 seed)
{
    u32 x = seed;
    for (int i = 0; i < n; i++) { x = x * 0x41C64E6D + 0x6073; w[i] ^= x >> 16; }
}

const char* NatureNames[25] = {"Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish",
                               "Lax", "Timid", "Hasty", "Serious", "Jolly", "Naive", "Modest", "Mild", "Quiet",
                               "Bashful", "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky"};

bool Disabled()
{
    static const bool off = qEnvironmentVariable("IRON_NO_CAUGHT") == "1";
    return off;
}

// a system text file's lines (MenuPokedex.cpp's reader: per line an XOR key that turns)
std::vector<QString> TextFile(const u8* narc, u32 n, int file)
{
    std::vector<QString> out;
    const std::vector<u8> t = PokeSprite::NarcMember(narc, n, file);
    if (t.size() <= 16) return out;
    auto u16at = [&](size_t o) { return o + 1 < t.size() ? u16(t[o] | t[o + 1] << 8) : u16(0); };
    auto u32at = [&](size_t o) { return u32(u16at(o)) | u32(u16at(o + 2)) << 16; };
    const int lines = u16at(2);
    const size_t base = u32at(12);
    for (int i = 0; i < lines; i++)
    {
        const size_t off = base + u32at(base + 4 + 8 * i);
        const int units = u16at(base + 4 + 8 * i + 4);
        u16 key = u16(0x7C89 + i * 0x2983);
        QString s;
        for (int k = 0; k < units && off + 2 * k + 1 < t.size(); k++)
        {
            const u16 ch = u16at(off + 2 * k) ^ key;
            key = u16(key << 3 | key >> 13);
            if (ch == 0xFFFF) break;
            if (ch == 0xFFFE) s += '\n';
            else if (ch == 0x246D) s += QChar(0x2642);
            else if (ch == 0x246E) s += QChar(0x2640);
            else if (ch == 0xF000) break;
            else s += QChar(ch);
        }
        out.push_back(s);
    }
    return out;
}

const QString& Line(const std::vector<QString>& v, int i)
{
    static const QString none;
    return i >= 0 && i < int(v.size()) ? v[i] : none;
}

qint64 NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}  // namespace

// ---------------------------------------------------------------- data

void CaughtScreen::load(const std::string& romDir)
{
    if (loaded || romDir.empty()) return;
    loaded = true;
    QFile f(QString::fromStdString(romDir + "/battle_data.tsv"));
    if (!f.open(QIODevice::ReadOnly)) return;
    while (!f.atEnd())
    {
        const QList<QByteArray> c = f.readLine().trimmed().split('\t');
        if (c.size() < 3 || c[0].size() != 1) continue;
        const int id = c[1].toInt();
        switch (c[0][0])
        {
        case 'S': names[id] = QString::fromUtf8(c[2]); break;
        case 'T': typeNames[id] = QString::fromUtf8(c[2]); break;
        case 'K': abilityNames[id] = QString::fromUtf8(c[2]); break;
        case 'Y':
        {
            const QList<QByteArray> t = c[2].split(' ');
            if (t.size() >= 2) speciesTypes[id] = {t[0].toInt(), t[1].toInt()};
            break;
        }
        case 'A':   // id, prefix|suffix, weight, name, text
            if (c.size() >= 5) affixes[id] = Affix{c[2] == "prefix", QString::fromUtf8(c[4])};
            break;
        case 'X':   // a form's battle sprite entries: species, form, base, palette, shiny palette
            if (c.size() >= 6) sprites.setForm(id, c[2].toInt(), PokeSprite::Entries{c[3].toInt(), c[4].toInt(), c[5].toInt()});
            break;
        default: break;
        }
    }
}

void CaughtScreen::loadRom(const u8* r, u32 len)
{
    if (r == rom) return;
    rom = r;
    chain.clear(); regional.clear(); categories.clear(); entries.clear(); heights.clear(); weights.clear();
    if (!r) return;
    sprites.setRom(r, len);
    auto words = [](const std::vector<u8>& d) {
        std::vector<u16> out(d.size() / 2);
        for (size_t i = 0; i < out.size(); i++) out[i] = u16(d[2 * i] | d[2 * i + 1] << 8);
        return out;
    };
    u32 n = 0;
    if (const u8* lists = sprites.romFile("a/0/9/7", n)) chain = words(PokeSprite::NarcMember(lists, n, 0));
    if (const u8* narc = sprites.romFile("a/0/1/6", n)) regional = words(PokeSprite::NarcMember(narc, n, RegionalFile));
    if (const u8* narc = sprites.romFile("a/0/0/2", n))
    {
        categories = TextFile(narc, n, 464);
        entries = TextFile(narc, n, 442);
        heights = TextFile(narc, n, 451);
        weights = TextFile(narc, n, 471);
    }
}

QString CaughtScreen::speciesName(int sp) const
{
    auto it = names.find(sp);
    return it != names.end() ? it->second : QString("Pokémon %1").arg(sp);
}

QString CaughtScreen::affixName(int id) const
{
    auto it = affixes.find(id);
    if (it == affixes.end()) return QString();
    QString s = it->second.name;
    if (s.contains("%type%"))
    {
        auto t = typeNames.find(mon.veteranType);
        s.replace("%type%", t != typeNames.end() ? t->second : QString("?"));
    }
    return s;
}

// a form's Pokedex index (its text): the species itself for form 0, else along the chain
int CaughtScreen::dexIndex(int species, int form) const
{
    int i = species;
    for (int f = 0; f < form; f++)
    {
        if (i < 0 || i >= int(chain.size()) || chain[i] == 0) return species;
        i = chain[i];
    }
    return i;
}

// one 220-byte record (party form), decrypted (AffixScreens::readMon's layout)
bool CaughtScreen::readMon(NDS* nds, u32 at, Mon& m) const
{
    m = Mon();
    if (!InRAM(at)) return false;
    u8 rec[PartyRecord];
    for (u32 i = 0; i < PartyRecord; i++) rec[i] = Rd8(nds, at + i);
    const u32 pid = Get32(rec);
    const u16 chk = Get16(rec + 6);
    u16 w[64];
    memcpy(w, rec + 8, 128);
    Crypt(w, 64, chk);
    u16 sum = 0;
    for (u16 v : w) sum += v;
    if (sum != chk || chk == 0) return false;
    u8 abcd[128];
    const char* o = Orders[((pid & 0x3E000) >> 13) % 24];
    for (int j = 0; j < 4; j++) memcpy(abcd + 32 * (o[j] - 'A'), (u8*)w + 32 * j, 32);
    const u8 *A = abcd, *B = abcd + 32, *C = abcd + 64;
    u16 st[42];
    memcpy(st, rec + 0x88, 84);
    Crypt(st, 42, pid);   // the battle stats part: level at +4
    m.valid = true;
    m.species = Get16(A);
    const u32 tid = Get16(A + 4), sid = Get16(A + 6);
    m.shiny = (tid ^ sid ^ (pid >> 16) ^ (pid & 0xFFFF)) < 8;
    m.ability = A[0x0D] | ((B[0x1A] >> 2) & 3) << 8;
    m.gender = (B[0x18] & 4) ? 2 : (B[0x18] & 2) ? 1 : 0;
    m.form = B[0x18] >> 3;
    m.nature = B[0x19] % 25;
    m.level = ((const u8*)st)[4];
    m.rarity = B[0x1B] & 7;
    m.veteranType = (B[0x1B] >> 3) - 1;
    for (int i = 0; i < 4; i++)
    {
        if (B[0x1C + i] && affixes.count(B[0x1C + i])) m.prefixes.push_back(B[0x1C + i]);
        if (C[0x1C + i] && affixes.count(C[0x1C + i])) m.suffixes.push_back(C[0x1C + i]);
    }
    if (m.rarity > 4) { m.rarity = 0; m.prefixes.clear(); m.suffixes.clear(); }
    return m.species > 0;
}

// The battle's BtlSetup: the heap block named "btl_setup.c" in use (its data 0x18 after the name,
// 2026-12-03; 0x1C also tried), checked by its foe party pointer
u32 CaughtScreen::findSetup(NDS* nds, u32* header) const
{
    const u8* ram = nds->MainRAM;
    const u32 size = std::min<u32>(nds->MainRAMMask + 1, 0x400000);
    const u32 len = sizeof(SetupName);   // (with its 0)
    u32 first = 0, firstHeader = 0;
    for (u32 o = HeapNameFromHeader; o + len <= size; o += 4)
    {
        if (ram[o] != 'b' || memcmp(ram + o, SetupName, len) != 0) continue;
        u16 used;
        memcpy(&used, ram + o - HeapNameFromHeader, 2);
        if (used != HeapUsed) continue;
        for (u32 d : HeapNameToData)
        {
            const u32 s = 0x02000000 + o + d;
            const u32 party = Rd32(nds, s + SetupFoeParty);
            if (!InRAM(party) || Rd32(nds, party) != 6 || Rd32(nds, party + 4) > 6) continue;
            // (more than one live setup: the one that says "caught" wins)
            if (Rd32(nds, s + SetupResult) == ResultCaught) { if (header) *header = 0x02000000 + o - HeapNameFromHeader; return s; }
            if (!first) { first = s; firstHeader = 0x02000000 + o - HeapNameFromHeader; }
        }
    }
    if (header) *header = firstHeader;
    return first;
}

// ---------------------------------------------------------------- the flow (emulator thread)

void CaughtScreen::start(NDS* nds, u32 setup)
{
    const u32 party = Rd32(nds, setup + SetupFoeParty);
    const u32 place = Rd32(nds, setup + SetupPlace);
    Mon m;
    if (place >= 6 || !readMon(nds, party + 8 + PartyRecord * place, m))
    {
        // (the record may still be being written as the result is set: try again for ~1.5 s,
        // then leave it to the game's own screens)
        if (++readTries > 90) { phase = Done; ver++; }
        return;
    }
    mon = m;
    isNew = mon.species >= 1 && (mon.species - 1) / 8 < int(caughtBefore.size())
            && !(caughtBefore[(mon.species - 1) / 8] >> ((mon.species - 1) & 7) & 1);
    spriteOk = sprites.hasRom() && sprites.render(mon.species, mon.form, mon.gender == 1, mon.shiny, false, front, back);
    phase = Starting;
    startFrames = finishFrames = pressTimer = namingFrames = 0;
    pressA = false;
    finalName.clear();
    nameLen = 0;
    nameMax = 10;
    early.clear();
    earlyA = 0;
    keepPending = false;
    clock.restart();
    ver++;
}

void CaughtScreen::frame(NDS* nds, bool inBattle, bool battleLoaded, bool onField, u32 playerState, TextUI& text)
{
    if (Disabled()) return;
    if (auto* cart = nds->NDSCartSlot.GetCart()) loadRom(cart->GetROM(), cart->GetROMLength());
    // a battle starts: forget the last one; note what the Pokedex and the party hold now
    if (inBattle && !wasLoaded)
    {
        wasLoaded = true;
        setupAddr = setupHdr = 0;
        readTries = 0;
        if (phase == Done) phase = Idle;
        caughtBefore.clear();
        partyBefore = -1;
        if (playerState)
        {
            const u32 party = Rd32(nds, playerState - 0x114 + GameDataParty);
            if (InRAM(party) && Rd32(nds, party) == 6)
            {
                partyBefore = int(Rd32(nds, party + 4));
                const u32 dex = party - SaveParty + SaveDex + DexCaught;
                for (u32 i = 0; i < DexBytes; i++) caughtBefore.push_back(Rd8(nds, dex + i));
            }
        }
    }
    // The battle's proc lives (its closing, the Pokedex page, the name screen, "sent to the PC")
    // as long as its BtlSetup heap block is in use. That, not the battle overlay's code (which
    // the Pokedex page can load over: seen on Windows test windows, 2026-12-03) nor the field
    // flag (which follows it), says when the battle is really over.
    (void)battleLoaded;
    if (setupAddr && !(InRAM(setupHdr) && Rd16(nds, setupHdr) == HeapUsed)) setupAddr = setupHdr = 0;
    // found while the battle runs, so the hand-over is seen the frame the result says "caught"
    if (inBattle && !setupAddr && (scanFrames++ % 30) == 0) setupAddr = findSetup(nds, &setupHdr);
    bool over = false;
    if (!inBattle && wasLoaded && (!setupAddr || Rd32(nds, setupAddr + SetupResult) != ResultCaught)
        && (scanFrames++ % 8) == 0)
    {
        setupAddr = findSetup(nds, &setupHdr);
        over = !setupAddr;
    }
    if (!inBattle && (over || (!wasLoaded && onField)))
    {
        if (shown()) ver++;
        if (phase != Idle && phase != Done) pressA = false;
        phase = Idle;
        wasLoaded = false;
        setupAddr = setupHdr = 0;
        return;
    }
    if (phase == Idle && !inBattle && wasLoaded)
    {
        // the battle's closing has handed over: was it a catch?
        if (setupAddr && Rd32(nds, setupAddr + SetupResult) == ResultCaught) start(nds, setupAddr);
        return;
    }
    if (phase == Idle || phase == Done) return;
    QString name;
    int len = 0, max = 10;
    const bool nameUp = text.namingText(name, len, max);
    switch (phase)
    {
    case Starting:
        startFrames++;
        if (nameUp)
        {
            // the game's name screen is up: our keyboard drives it from here
            phase = Naming;
            namingFrames = 0;
            text.namingFocusOK();
            for (int i = 0; i < len; i++) text.typeKey(QString(), Qt::Key_Backspace);   // (an A of ours that typed)
            for (const auto& [k, s] : early) text.typeKey(s, k);
            early.clear();
            if (earlyA >= 2 || keepPending) sendKeep(text, true);
            cryReq = mon.species;
            pressA = false;
            ver++;
            break;
        }
        // A through the Pokedex page and the nickname question (A = Yes): held 4 frames of 20
        pressA = startFrames > 6 && (pressTimer++ % 20) < 4;
        if (startFrames > 1800) { phase = Done; pressA = false; ver++; }   // never came: the game's screens
        break;
    case Naming:
        namingFrames++;
        if (!nameUp) { phase = Finishing; finishFrames = 0; pressTimer = 0; ver++; break; }
        if (name != finalName || len != nameLen) { finalName = name; nameLen = len; nameMax = max; ver++; }
        break;
    case Finishing:
        finishFrames++;
        // the game's last lines (where it went) at full speed: A held 4 frames of 20
        pressA = finishFrames > 50 && (pressTimer++ % 20) < 4;
        if (finishFrames > 1500) { phase = Done; pressA = false; ver++; }
        break;
    default: break;
    }
}

void CaughtScreen::pad(u32& mask)
{
    if (!shown()) { lastMask = mask; return; }
    const u32 pressed = lastMask & ~mask;
    lastMask = mask;
    if (phase == Starting && (pressed & (BtnA | BtnStart))) { earlyA++; ver++; }
    mask = 0xFFF;   // nothing of the player's reaches the game: the keyboard taps it, we press A
    if (pressA) mask &= ~u32(BtnA);
}

void CaughtScreen::sendKeep(TextUI& text, bool keep)
{
    if (keep) for (int i = 0; i < std::max(nameLen, 10); i++) text.typeKey(QString(), Qt::Key_Backspace);
    text.typeKey(QString(), Qt::Key_Return);
}

// ---------------------------------------------------------------- input (GUI thread)

bool CaughtScreen::click(int x, int y, TextUI& text)
{
    if (!shown()) return false;
    const bool keep = keepRect.contains(x, y), done = doneRect.contains(x, y);
    if (phase == Starting)
    {
        if (keep || done) { keepPending = keep; earlyA = done ? 2 : earlyA; ver++; }
        return true;
    }
    if (phase == Naming)
    {
        if (keep) { sendKeep(text, true); ver++; return true; }
        if (done) { sendKeep(text, false); ver++; return true; }
        text.click(x, y);   // our keys (TextUI's): typed when lifted
    }
    return true;
}

bool CaughtScreen::typeKey(const QString& s, int qtKey, TextUI& text)
{
    if (!shown()) return false;
    if (phase == Starting)
    {
        if (early.size() < 32) early.push_back({qtKey, s});
        return true;
    }
    if (phase == Naming) text.typeKey(s, qtKey);
    return true;
}

QJsonObject CaughtScreen::state() const
{
    static const char* names[] = {"idle", "starting", "naming", "finishing", "done"};
    QJsonObject o;
    o["phase"] = names[phase];
    o["shown"] = shown();
    o["species"] = mon.species;
    o["form"] = mon.form;
    o["level"] = mon.level;
    o["nature"] = NatureNames[mon.nature % 25];
    o["rarity"] = mon.rarity;
    o["new"] = isNew;
    o["to_pc"] = partyBefore >= 6;
    o["name"] = finalName;
    o["sprite"] = spriteOk;
    auto rect = [](const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; };
    o["keep"] = rect(keepRect);
    o["done"] = rect(doneRect);
    o["field"] = rect(fieldRect);
    return o;
}

// ---------------------------------------------------------------- painting (GUI thread)

void CaughtScreen::paint(QPainter& p, int winW, int winH, bool phone, bool rosa, TextUI& text, bool keepRects)
{
    using namespace PanelStyle;
    const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
    // the page's frame: the desk's menu area (a card at the menu size), a phone's safe rect (inside
    // the cutout and the corners); 1024 x 576 design units, wider frames get wider pages
    MenuStyle::Canvas c = MenuStyle::MakeCanvas(winW, winH, phone);
    const QRectF frame = phone ? c.safe : c.area;
    c.k = std::max<qreal>(0.1, std::min(frame.width() / 1024.0, frame.height() / 576.0));
    const qint64 ms = clock.isValid() ? clock.elapsed() : 0;
    const qreal in = std::min<qreal>(1, ms / 260.0), ease = 1 - (1 - in) * (1 - in) * (1 - in);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);

    // the backdrop: the whole window (nothing of the game's screens shows through)
    p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);
    const QColor tier = mon.rarity > 0 ? AffixScreens::TierColor(mon.rarity) : t.you;
    {
        QRadialGradient g(QPointF(frame.left() + c.u(230), frame.center().y() - c.u(78)), c.u(360));
        QColor a = tier;
        a.setAlpha(70);
        g.setColorAt(0, a);
        g.setColorAt(1, QColor(0, 0, 0, 0));
        p.fillRect(QRectF(0, 0, winW, winH), g);
    }
    const qreal X = frame.left(), Y = frame.center().y() - c.u(288), W = frame.width();
    auto R = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(X + c.u(x), Y + c.u(y), c.u(w), c.u(h)); };
    const qreal right = W / c.k - 24;   // the design's right edge in units (wider phones: wider)

    // the page: a panel slid up a little as it opens
    p.translate(0, c.u(18) * (1 - ease));
    p.setOpacity(ease);
    const QRectF panel = R(16, 12, right - 8, 552);
    MenuStyle::Panel(p, c, panel, t);
    if (keepRects) cardRect = panel;

    // header: Caught! + NEW
    MenuStyle::Font(p, c, 30);
    MenuStyle::Text(p, R(44, 26, 300, 40), Qt::AlignLeft | Qt::AlignVCenter, "Caught!", t.title);
    if (isNew)
    {
        const QRectF tag = R(190, 32, 232, 28);
        QPainterPath tp;
        tp.addRoundedRect(tag, c.u(14), c.u(14));
        p.fillPath(tp, Duo::Green);
        MenuStyle::Font(p, c, 15);
        MenuStyle::Text(p, tag, Qt::AlignCenter, "NEW REGISTRATION", Duo::Edge);
    }

    // the Pokemon: its animated battle sprite on a soft platform, the tier word under it
    const QPointF feet(X + c.u(206), Y + c.u(272));
    {
        QRadialGradient pg(feet, c.u(110));
        QColor a = tier;
        a.setAlpha(90);
        pg.setColorAt(0, a);
        pg.setColorAt(1, QColor(0, 0, 0, 0));
        p.save();
        p.translate(feet);
        p.scale(1, 0.26);
        p.translate(-feet);
        p.setPen(Qt::NoPen);
        p.setBrush(pg);
        p.drawEllipse(feet, c.u(130), c.u(130));
        p.restore();
    }
    if (spriteOk && !front.frames.empty())
    {
        const int f = front.frameAt(ms * 60 / 1000);
        const QImage& img = front.frames[f];
        const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
        const int k = std::max(1, int(std::floor(c.u(210) * dpr / std::max(48, front.box.height()))));
        const qreal s = k / dpr;
        p.save();
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        const QPointF tl(std::round((feet.x() + front.box.left() * s) * dpr) / dpr, std::round((feet.y() + front.box.top() * s) * dpr) / dpr);
        p.drawImage(QRectF(tl, QSizeF(img.width() * s, img.height() * s)), img);
        p.restore();
    }
    if (mon.rarity > 0)
    {
        const QRectF tg = R(44, 80, 120, 26);
        QPainterPath tp;
        tp.addRoundedRect(tg, c.u(13), c.u(13));
        p.fillPath(tp, tier);
        MenuStyle::Font(p, c, 15);
        MenuStyle::Text(p, tg, Qt::AlignCenter, AffixScreens::TierName(mon.rarity).toUpper(), Duo::Edge);
    }

    // its Pokedex entry, right of it
    const qreal ix = 400, iw = right - ix - 20;
    const int idx = dexIndex(mon.species, mon.form);
    MenuStyle::Font(p, c, 32);
    const QString nm = speciesName(mon.species);
    MenuStyle::Text(p, R(ix, 74, iw, 40), Qt::AlignLeft | Qt::AlignVCenter, nm, t.text);
    {
        QFontMetricsF fm(p.font());
        qreal nx = ix + fm.horizontalAdvance(nm) / c.k + 10;
        if (mon.gender < 2)
        {
            MenuStyle::Text(p, R(nx, 74, 30, 40), Qt::AlignLeft | Qt::AlignVCenter, mon.gender ? QString(QChar(0x2640)) : QString(QChar(0x2642)),
                            mon.gender ? Duo::Pink : Duo::Blue);
            nx += 26;
        }
        if (mon.shiny) MenuStyle::Text(p, R(nx, 74, 30, 40), Qt::AlignLeft | Qt::AlignVCenter, QString(QChar(0x2605)), Duo::Amber);
        const int no = mon.species < int(regional.size()) && regional[mon.species] != NotRegional ? regional[mon.species] : mon.species;
        MenuStyle::Font(p, c, 18);
        MenuStyle::Text(p, R(ix, 74, iw, 40), Qt::AlignRight | Qt::AlignVCenter, QString("No. %1").arg(no, 3, 10, QChar('0')), t.textDim);
    }
    MenuStyle::Font(p, c, 18);
    QString cat = Line(categories, idx);
    if (!cat.isEmpty() && !cat.contains("Pok")) cat += " Pokémon";
    MenuStyle::Text(p, R(ix, 112, iw, 26), Qt::AlignLeft | Qt::AlignVCenter, cat, t.textDim);
    // types (our symbols), height, weight
    {
        auto ty = speciesTypes.find(mon.species);
        qreal x = ix;
        if (ty != speciesTypes.end())
            for (int k = 0; k < 2; k++)
            {
                const int type = k == 0 ? ty->second.first : ty->second.second;
                if (k == 1 && type == ty->second.first) break;
                if (HasTypeSymbol(type)) TypeBadge(p, QPointF(X + c.u(x + 13), Y + c.u(156)), c.u(13), type);
                else { p.setPen(Qt::NoPen); p.setBrush(TypeColour(type)); p.drawEllipse(QPointF(X + c.u(x + 13), Y + c.u(156)), c.u(11), c.u(11)); }
                const QString tn = typeNames.count(type) ? typeNames.at(type) : QString();
                MenuStyle::Font(p, c, 17);
                MenuStyle::Text(p, R(x + 32, 142, 120, 28), Qt::AlignLeft | Qt::AlignVCenter, tn, t.text);
                x += 40 + QFontMetricsF(p.font()).horizontalAdvance(tn) / c.k + 14;
            }
        MenuStyle::Font(p, c, 17);
        const QString hw = QString("HT %1    WT %2").arg(Line(heights, idx), Line(weights, idx));
        MenuStyle::Text(p, R(ix, 142, iw, 28), Qt::AlignRight | Qt::AlignVCenter, hw, t.textDim);
    }
    // the entry (the ROM's own words), wrapped
    {
        QString e = Line(entries, idx);
        e.replace('\n', ' ');
        MenuStyle::Font(p, c, 17);
        const QRectF er = R(ix, 180, iw, 64);
        QPainterPath ep;
        ep.addRoundedRect(er.adjusted(-c.u(10), -c.u(6), c.u(10), c.u(6)), c.u(10), c.u(10));
        p.fillPath(ep, t.surfaceBand);
        p.setPen(t.text);
        p.drawText(er, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, e);
    }
    // level, nature, ability; then its affixes
    {
        MenuStyle::Font(p, c, 17);
        const QString ab = abilityNames.count(mon.ability) ? abilityNames.at(mon.ability) : QString();
        QString row = QString("Lv. %1  ·  %2").arg(mon.level).arg(NatureNames[mon.nature % 25]);
        if (!ab.isEmpty()) row += "  ·  " + ab;
        MenuStyle::Text(p, R(ix, 256, iw, 26), Qt::AlignLeft | Qt::AlignVCenter, row, t.text);
        QStringList pre, suf;
        for (int id : mon.prefixes) pre << affixName(id);
        for (int id : mon.suffixes) suf << affixName(id);
        if (!pre.isEmpty() || !suf.isEmpty())
        {
            MenuStyle::Font(p, c, 15);
            qreal x = ix;
            auto chip = [&](const QString& s, const QColor& col) {
                const qreal w = QFontMetricsF(p.font()).horizontalAdvance(s) / c.k + 20;
                if (x + w > ix + iw) return;
                const QRectF r = R(x, 284, w, 24);
                QPainterPath cp;
                cp.addRoundedRect(r, c.u(12), c.u(12));
                QColor fill = col;
                fill.setAlpha(46);
                p.fillPath(cp, fill);
                p.setPen(QPen(col, std::max(1.0, c.u(1.5))));
                p.drawPath(cp);
                MenuStyle::Text(p, r, Qt::AlignCenter, s, col);
                x += w + 8;
            };
            for (const QString& s : pre) chip(s, Duo::Blue);
            for (const QString& s : suf) chip(s, Duo::Pink);
        }
    }

    // the nickname: the field, Keep name, Done
    const bool phoneKb = text.namingPhoneKeyboard();
    const qreal fy = 330;
    {
        MenuStyle::Font(p, c, 15);
        MenuStyle::Text(p, R(44, fy - 22, 300, 20), Qt::AlignLeft | Qt::AlignVCenter, "NICKNAME", t.textDim);
        const QRectF fr = R(44, fy, right - 44 - 300, 44);
        QPainterPath fp;
        fp.addRoundedRect(fr, c.u(10), c.u(10));
        p.fillPath(fp, t.surfaceRaised);
        p.setPen(QPen(phase == Naming ? t.you : t.frame, std::max(1.5, c.u(2))));
        p.drawPath(fp);
        MenuStyle::Font(p, c, 26);
        const bool typed = phase != Starting && nameLen > 0;
        const QString shown = typed ? finalName : nm;
        const QRectF tr = fr.adjusted(c.u(14), 0, -c.u(14), 0);
        MenuStyle::Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, shown, typed ? t.text : t.textDim);
        if (phase == Naming && (ms / 500) % 2 == 0)
        {
            const qreal cx = tr.left() + (typed ? QFontMetricsF(p.font()).horizontalAdvance(shown) + c.u(2) : 0);
            p.fillRect(QRectF(cx, fr.center().y() - c.u(13), std::max(2.0, c.u(2.5)), c.u(26)), t.you);
        }
        MenuStyle::Font(p, c, 14);
        if (phase == Naming)
            MenuStyle::Text(p, R(44, fy + 46, right - 44 - 300, 18), Qt::AlignRight | Qt::AlignVCenter,
                            QString("%1 / %2").arg(nameLen).arg(nameMax), t.textDim);
        if (keepRects) fieldRect = fr;
        // the buttons
        const QRectF kr = R(right - 288, fy, 136, 44), dr = R(right - 144, fy, 136, 44);
        if (phase != Finishing)
        {
            MenuStyle::Flat(p, c, kr, c.u(10), t);
            MenuStyle::Font(p, c, 18);
            MenuStyle::Text(p, kr, Qt::AlignCenter, "Keep name", t.text);
            QPainterPath dp;
            dp.addRoundedRect(dr, c.u(10), c.u(10));
            p.fillPath(dp, t.primary);
            MenuStyle::Text(p, dr, Qt::AlignCenter, "Done", t.onAccent);
        }
        if (keepRects) { keepRect = phase != Finishing ? kr : QRectF(); doneRect = phase != Finishing ? dr : QRectF(); }
    }

    // the keyboard (TextUI's keys), or what's happening
    const QRectF kb = R(36, fy + 66, right - 28, 552 + 12 - (fy + 66) - 4);
    if (phase == Naming && !phoneKb)
    {
        p.setOpacity(1);
        text.paintNameKeys(p, kb);
        p.setOpacity(ease);
    }
    else if (phase == Naming)
    {
        MenuStyle::Font(p, c, 17);
        MenuStyle::Text(p, kb, Qt::AlignCenter, "Type the nickname on your keyboard", t.textDim);
    }
    else
    {
        QString msg;
        if (phase == Starting) msg = "Getting things ready…";
        else if (partyBefore >= 6) msg = QString("%1 was sent to the PC.").arg(nameLen > 0 ? finalName : nm);
        else if (partyBefore >= 0) msg = QString("%1 joined your party!").arg(nameLen > 0 ? finalName : nm);
        else msg = QString("%1 is yours!").arg(nameLen > 0 ? finalName : nm);
        MenuStyle::Font(p, c, phase == Starting ? 17 : 24);
        MenuStyle::Text(p, kb.adjusted(0, -c.u(20), 0, -c.u(20)), Qt::AlignCenter, msg, phase == Starting ? t.textDim : t.text);
        Spinner(p, QPointF(kb.center().x(), kb.center().y() + c.u(36)), c.u(10), t.you);
    }
    // the controller / keys hint along the bottom
    if (phase == Starting || phase == Naming)
    {
        MenuStyle::Font(p, c, 13);
        const QString hint = phone ? QString("Tap the keys  ·  Done when ready")
                                   : QString("Type a nickname  ·  A on OK / START = done  ·  A, A = keep the name");
        MenuStyle::Text(p, R(44, 26, right - 44 - 8, 40), Qt::AlignRight | Qt::AlignVCenter, hint, t.textDim);
    }
    p.restore();
}
