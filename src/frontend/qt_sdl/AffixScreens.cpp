/*
    Duotone: a Pokemon's rarity and affixes on the summary and party screens (GPL-3.0, same as
    melonDS). What, why and the RAM facts: AffixScreens.h.
*/
#include "AffixScreens.h"
#include "AffixStats.h"

#include <QFontMetricsF>
#include <QJsonArray>
#include <QPainterPath>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "GameData.h"
#include "NDS.h"
#include "NDSCart.h"
#include "MenuScreens.h"
#include "DsRam.h"
#include "PanelStyle.h"
#include "SpriteCredits.h"
#include "TouchControls.h"
#include "Wardrobe.h"

using namespace melonDS;
using namespace PanelStyle;

namespace
{
// --- RAM ------------------------------------------------------------------------------------
// The game's heap: a block in use has the u16 0x5544 at its header, its source file's name 0x14
// after it, and its data 0x18 or 0x1C after the name (as TextUI's HeapBlockUsed).
const u32 HeapNameToData[2] = {0x1C, 0x18}, HeapNameFromHeader = 0x14;
const u16 HeapUsed = 0x5544;
const char ProcsysName[] = "procsys.c", StaSubName[] = "p_sta_sub.c", PlateName[] = "plist_plate.c";
const char BoxSeqName[] = "box2_seq.c", BoxSaveName[] = "box_savedata.c";
// the PC's box screen (AffixScreens.h): proc +0x00 set-up, +0x2C work, u8 +0x14 the box shown;
// set-up +0x04 box_savedata.c, +0x08 the party; work u8 +0xA548 the cursor's cell
const u32 BoxProcSetup = 0x00, BoxProcWork = 0x2C, BoxProcShown = 0x14, BoxSetupSave = 0x04, BoxSetupParty = 0x08,
          BoxCursor = 0xA548, BoxesAt = 0x400, BoxSize = 0x1000;
const int BoxCount = 24;
// summary work (a procsys.c block): +0x08 its set-up data, u8 +0x18 the Pokemon shown
const u32 SumData = 0x08, SumPos = 0x18;
// the party: u32 capacity (6), u32 count, then 220-byte records
const u32 PartyRecord = 220, BoxRecord = 136;
// the save's data, kept whole in RAM: the party at save 0x18E00, the badges at save 0x21104
const u32 SaveParty = 0x18E00, SaveBadges = 0x21104;
const u32 GameDataFromPlayerState = 0x114, GameDataParty = 0x194;
// a plate (plist_plate.c): +0x00 its party record, u8 +0x04 its place
const u32 PlateRecord = 0x00, PlatePlace = 0x04;
// the party screen's work (procsys.c): +0x164 the six plates, u8 +0x30 the cursor, u8 +0x08 touch mode
const u32 PartyWorkPlates = 0x164, PartyCursor = 0x30, PartyTouchMode = 0x08;

bool InRAM(u32 a) { return a >= 0x02000000 && a < 0x02400000; }
u32 Get32(const u8* p) { u32 v; memcpy(&v, p, 4); return v; }

bool HeapBlockUsed(NDS* nds, u32 data, const char* name)
{
    if (!InRAM(data)) return false;
    for (u32 d : HeapNameToData)
    {
        u32 at = data - d;
        if (memcmp(&nds->MainRAM[at & nds->MainRAMMask], name, strlen(name)) == 0)
            return Rd16(nds, at - HeapNameFromHeader) == HeapUsed;
    }
    return false;
}

const char* Natures[25] = {"Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish",
                           "Lax", "Timid", "Hasty", "Serious", "Jolly", "Naive", "Modest", "Mild", "Quiet",
                           "Bashful", "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky"};
// the stats in the order shown (the game keeps HP, Atk, Def, Spe, SpA, SpD)
const int ShowOrder[6] = {0, 1, 2, 4, 5, 3};
const char* StatShort[6] = {"HP", "Attack", "Defense", "Speed", "Sp. Atk", "Sp. Def"};
// the battle panel's type colours (TextUI MonTypeColors), the game's type order (17 = Fairy)
const QColor TypeColors[18] = {
    QColor(0x9F, 0xA1, 0x9F), QColor(0xFF, 0x80, 0x00), QColor(0x81, 0xB9, 0xEF),
    QColor(0x91, 0x41, 0xCB), QColor(0x91, 0x51, 0x21), QColor(0xAF, 0xA9, 0x81),
    QColor(0x91, 0xA1, 0x19), QColor(0x70, 0x41, 0x70), QColor(0x60, 0xA1, 0xB8),
    QColor(0xE6, 0x28, 0x29), QColor(0x29, 0x80, 0xEF), QColor(0x3F, 0xA1, 0x29),
    QColor(0xFA, 0xC0, 0x00), QColor(0xEF, 0x41, 0x79), QColor(0x3D, 0xCE, 0xF3),
    QColor(0x50, 0x60, 0xE1), QColor(0x62, 0x4D, 0x4E), QColor(0xEF, 0x70, 0xEF)};

// --- drawing --------------------------------------------------------------------------------
// The mockup's 1024 x 576 canvas scaled to fit the window, centred.
struct Canvas
{
    QPointF o; qreal s = 1;
    QRectF r(qreal x, qreal y, qreal w, qreal h) const { return QRectF(o.x() + x * s, o.y() + y * s, w * s, h * s); }
};
Canvas Fit(qreal w, qreal h)
{
    Canvas c;
    c.s = std::min(w / 1024.0, h / 576.0);
    c.o = QPointF((w - 1024 * c.s) / 2, (h - 576 * c.s) / 2);
    return c;
}

// (DeviceScale / DeviceGameFont: PanelStyle.h)
QFont DeviceFont(const QPainter& p, qreal px, qreal d) { return DeviceGameFont(p, px, d); }

// While the summary's content paints: where its text's ink lands (world coordinates; AffixScreens
// inkDrawn, the control port's text_rects), so the type name's label can be put where it covers
// none (paintTypeTip). Null otherwise, also while the overlays are drawn over it
// (paintSummaryOverlays: the label's own word and the credits are no summary text).
std::vector<QRectF>* InkOut = nullptr;
void NoteInk(const QPainter& p, const QFont& f, const QRectF& rd, int flags, const QString& t, qreal d)
{
    if (!InkOut || t.isEmpty()) return;
    const QRectF b = QFontMetricsF(f).boundingRect(rd, flags, t);   // (device pixels, as drawn)
    InkOut->push_back(p.transform().mapRect(QRectF(b.x() / d, b.y() / d, b.width() / d, b.height() / d)));
}

// the pixel font at `px` canvas units with a faint shadow; drawn in device pixels
void Text(QPainter& p, const QRectF& r, int flags, const QString& s, qreal px, qreal scale, const QColor& c, bool elide = true)
{
    const qreal d = DeviceScale(p);
    const QFont f = DeviceFont(p, px * scale, d);
    const QRectF rd(r.x() * d, r.y() * d, r.width() * d, r.height() * d);
    QString t = elide && !(flags & Qt::TextWordWrap) ? QFontMetrics(f).elidedText(s, Qt::ElideRight, int(rd.width())) : s;
    const qreal sh = std::round(std::max<qreal>(1, scale * 0.8) * d);
    NoteInk(p, f, rd, flags, t, d);
    p.save();
    p.scale(1 / d, 1 / d);
    p.setFont(f);
    p.setPen(QColor(0, 0, 0, 150));
    p.drawText(rd.translated(sh, sh), flags, t);
    p.setPen(c);
    p.drawText(rd, flags, t);
    p.restore();
}
// a small label (no shadow) at `px` painter units, in device pixels; and its width
void Label(QPainter& p, const QRectF& r, int flags, const QString& s, qreal px, const QColor& c)
{
    const qreal d = DeviceScale(p);
    NoteInk(p, DeviceFont(p, px, d), QRectF(r.x() * d, r.y() * d, r.width() * d, r.height() * d), flags, s, d);
    p.save();
    p.scale(1 / d, 1 / d);
    p.setFont(DeviceFont(p, px, d));
    p.setPen(c);
    p.drawText(QRectF(r.x() * d, r.y() * d, r.width() * d, r.height() * d), flags, s);
    p.restore();
}
qreal LabelWidth(const QPainter& p, const QString& s, qreal px)
{
    const qreal d = DeviceScale(p);
    return QFontMetricsF(DeviceFont(p, px, d)).horizontalAdvance(s) / d;
}
// the height `s` takes wrapped into `w` at `px` (painter units)
qreal WrappedHeight(QPainter& p, const QString& s, qreal w, qreal px, qreal scale)
{
    const qreal d = DeviceScale(p);
    const QFont f = DeviceFont(p, px * scale, d);
    return QFontMetricsF(f).boundingRect(QRectF(0, 0, w * d, 100000), Qt::TextWordWrap, s).height() / d;
}
void Pixels(QPainter& p, const QRectF& dst, const QImage& img, const QRect& src)
{
    if (img.isNull()) return;
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(dst, img, src);
    p.restore();
}
// A type icon (the game's 32 x 16 pictures, <ROM dir>/type_icons/type_N.png) pixel-sharp: the
// largest whole number of device pixels per icon pixel that fits `box` (at least 1), left-aligned and
// centred down `box`, its corner on a whole device pixel (the painter's origin is on one: paint()).
// Returns where it went (painter units; empty = no picture). (2026-12-03: the icons had been
// stretched into 64 x 24, 2 : 1.5, at a fractional scale.)
QRectF TypeIconSharp(QPainter& p, const QRectF& box, const QImage& img)
{
    if (img.isNull()) return QRectF();
    const qreal d = DeviceScale(p);
    const int k = std::max(1, int(std::floor(std::min(box.width() * d / img.width(), box.height() * d / img.height()) + 0.02)));
    const qreal w = qreal(img.width() * k) / d, h = qreal(img.height() * k) / d;
    const QRectF r(std::round(box.left() * d) / d, std::round((box.center().y() - h / 2) * d) / d, w, h);
    Pixels(p, r, img, img.rect());
    return r;
}
// A type on the summary (2026-12-03, the lead): our own badge (PanelStyle::TypeBadge, the battle
// screen's move pills' ringed symbol: a white symbol in a circle of the type's colour), `d` across,
// its left edge at `left`, centred on `cy`, its middle on a whole device pixel; where the battle
// screen would show the game's icon (IRON_TYPE_SYMBOLS=0) or the type has no symbol of ours (past
// 17), the game's icon pixel-sharp in a 2d x d box instead. Returns where it went (painter units;
// a badge's rect is square: the tap area and the name's ring follow its shape).
QRectF TypeMark(QPainter& p, qreal left, qreal cy, qreal d, int type, const QImage& icon)
{
    if (!HasTypeSymbol(type)) return TypeIconSharp(p, QRectF(left, cy - d / 2, 2 * d, d), icon);
    const qreal dv = DeviceScale(p);
    const QPointF c(std::round((left + d / 2) * dv) / dv, std::round(cy * dv) / dv);
    TypeBadge(p, c, d / 2, type);
    return QRectF(c.x() - d / 2, c.y() - d / 2, d, d);
}
// how far apart two type marks sit on a row (a badge `d` across, else the game's 2d-wide icon)
qreal TypeMarkStep(int type, qreal d, qreal gap)
{
    return (HasTypeSymbol(type) ? d : 2 * d) + gap;
}
void Rounded(QPainter& p, const QRectF& r, qreal rad, const QBrush& fill, const QColor& line = QColor(), qreal lw = 0)
{
    QPainterPath path;
    path.addRoundedRect(r, rad, rad);
    p.fillPath(path, fill);
    if (line.isValid() && lw > 0)
    {
        p.setPen(QPen(line, lw));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}
}

// --- data -------------------------------------------------------------------------------------

QString AffixScreens::TierName(int rarity)
{
    switch (rarity)
    {
    case 1: return "Trained";
    case 2: return "Gifted";
    case 3: return "Champion";
    case 4: return "Legendary";
    default: return QString();
    }
}

QColor AffixScreens::TierColor(int rarity)
{
    switch (rarity)
    {
    case 1: return Duo::Green;
    case 2: return Duo::Blue;
    case 3: return Duo::Pink;
    case 4: return Duo::Amber;
    default: return Duo::Line;
    }
}

void AffixScreens::load(const std::string& romDir)
{
    if (loaded || romDir.empty()) return;
    loaded = true;
    GameData::Open(romDir);
    GameData::SpriteForms(sprites);
    clock.start();
    holdClock.start();
}

std::optional<AffixScreens::Affix> AffixScreens::affixOf(int id)
{
    const QString kind = GameData::Text(DUO_TEXT_AFFIX_KIND, id);
    if (kind.isEmpty()) return std::nullopt;
    return Affix{id, kind == "prefix", GameData::Text(DUO_TEXT_AFFIX_WEIGHT, id), GameData::Text(DUO_TEXT_AFFIX_NAME, id),
                 GameData::Text(DUO_TEXT_AFFIX_TEXT, id)};
}

std::optional<AffixScreens::Affix> AffixScreens::affixByName(const QString& name)
{
    for (int id : GameData::List(DUO_LIST_AFFIXES))
    {
        const QString n = GameData::Text(DUO_TEXT_AFFIX_NAME, id);
        const int at = n.indexOf("%type%");
        bool match = n == name;
        if (!match && at >= 0)
        {
            const QString head = n.left(at), tail = n.mid(at + 6);
            match = name.startsWith(head) && name.endsWith(tail) && name.size() > head.size() + tail.size();
        }
        if (match) return affixOf(id);
    }
    return std::nullopt;
}

QString AffixScreens::speciesName(int sp) const
{
    const QString n = GameData::SpeciesName(sp);
    return n.isEmpty() ? QString("#%1").arg(sp) : n;
}

QString AffixScreens::affixName(const Mon& m, int id) const
{
    return WithType(GameData::Text(DUO_TEXT_AFFIX_NAME, id), m.veteranType);
}

QString AffixScreens::WithType(QString words, int veteranType)
{
    if (!words.contains("%type%")) return words;
    QString type = veteranType >= 0 ? GameData::TypeName(veteranType) : QString();
    if (type.isEmpty()) type = veteranType == 17 ? "Fairy" : "?";   // (tables without a Fairy line)
    return words.replace("%type%", type);
}

// "Touched by Dialga Lillipup the Swift": its first prefix, the species, its first suffix
QString AffixScreens::fullName(const Mon& m) const
{
    QString s = speciesName(m.species);
    if (!m.prefixes.empty()) s = affixName(m, m.prefixes.front()) + " " + s;
    if (!m.suffixes.empty()) s += " " + affixName(m, m.suffixes.front());
    return s;
}

// The record at `at` read by the game data reader (a box's has its level and stats worked out
// from the tables there); the screen keeps its own view of it (Mon).
bool AffixScreens::readMon(NDS* nds, u32 at, bool boxForm, Mon& m) const
{
    m = Mon();
    DuoMon d;
    if (!InRAM(at) || !GameData::Record(nds, at, d, !boxForm)) return false;
    m.valid = true;
    m.boxForm = boxForm;
    m.pid = d.pid;
    m.species = d.species;
    m.item = d.item;
    m.tid = d.tid;
    m.sid = d.sid;
    m.shiny = d.shiny;
    m.exp = d.experience;
    m.banked = d.banked_exp;   // the level cap's banked EXP (docs/SAVE_BLOCK.md "Banked EXP")
    m.ability = d.ability;
    for (int i = 0; i < 4; i++) { m.moves[i] = d.moves[i]; m.pp[i] = d.pp[i]; m.ppUps[i] = d.pp_ups[i]; }
    for (int i = 0; i < 6; i++) { m.evs[i] = d.evs[i]; m.ivs[i] = d.ivs[i]; m.stats[i] = d.stats[i]; }
    m.egg = d.egg;
    m.nicknamed = d.nicknamed;
    m.gender = d.gender;
    m.form = d.form;
    m.nature = d.nature % 25;
    // Engine 9 (docs/SAVE_BLOCK.md): rarity, Veteran type and the affixes this build knows
    m.rarity = d.rarity;
    m.veteranType = GameData::Signed(d.veteran_type);
    m.prefixes.assign(d.prefixes, d.prefixes + std::min<int>(d.prefix_count, 4));
    m.suffixes.assign(d.suffixes, d.suffixes + std::min<int>(d.suffix_count, 4));
    if (!affixesOn) { m.rarity = 0; m.prefixes.clear(); m.suffixes.clear(); }   // (the new-game settings: affixes off)
    m.nickname = GameData::Name(d.nickname, 11);
    m.ot = GameData::Name(d.ot_name, 8);
    m.metPlace = d.met_place;
    m.metLevel = d.met_level;
    // the Trainer Memo and the rest (AffixScreens.h Mon)
    for (int i = 0; i < 3; i++) { m.eggDate[i] = d.egg_date[i]; m.metDate[i] = d.met_date[i]; }
    m.eggPlace = d.egg_place;
    m.pokerus = d.pokerus;
    m.ball = d.ball;
    m.otFemale = d.ot_female;
    m.fateful = d.fateful;
    m.markings = d.markings;
    m.ribbons = d.ribbons;
    m.level = d.level;
    m.hp = d.hp;
    return m.species > 0 && m.level > 0 && m.level <= 100;
}

// --- finding the screens ------------------------------------------------------------------

void AffixScreens::scan(NDS* nds)
{
    procsys.clear();
    staSub.clear();
    plates.clear();
    boxSeq.clear();
    struct Target { const char* name; u32 len; u32 key; std::vector<u32>* out; };
    Target targets[] = {{ProcsysName, (u32)strlen(ProcsysName), 0, &procsys},
                        {StaSubName, (u32)strlen(StaSubName), 0, &staSub},
                        {PlateName, (u32)strlen(PlateName), 0, &plates},
                        {BoxSeqName, (u32)strlen(BoxSeqName), 0, &boxSeq}};
    for (Target& t : targets) memcpy(&t.key, t.name, 4);
    const u8* ram = nds->MainRAM;
    const u32 size = std::min<u32>(nds->MainRAMMask + 1, 0x400000);
    for (u32 o = 0; o + 16 <= size; o += 4)
    {
        if (ram[o] != 'p' && ram[o] != 'b') continue;   // every name starts with 'p' or 'b': one compare rules out nearly every word
        u32 v;
        memcpy(&v, ram + o, 4);
        for (Target& t : targets)
        {
            if (v != t.key || o + t.len + 1 > size || memcmp(ram + o, t.name, t.len) != 0 || ram[o + t.len] != 0) continue;
            for (u32 d : HeapNameToData)
                if (HeapBlockUsed(nds, 0x02000000 + o + d, t.name)) t.out->push_back(0x02000000 + o + d);
            break;
        }
    }
}

// The Pokemon a summary work shows: its set-up data's list at the work's place (the party's
// 220-byte records, else a box's 136-byte ones). false = not a summary work / nothing readable.
bool AffixScreens::readShown(NDS* nds, u32 work, u32& record, Mon& m) const
{
    const u32 data = Rd32(nds, work + SumData);
    if (!InRAM(data) || (data & 3)) return false;
    const u32 list = Rd32(nds, data);
    const u32 pos = Rd8(nds, work + SumPos);
    if (!InRAM(list) || (list & 3)) return false;
    if (Rd32(nds, list) == 6 && Rd32(nds, list + 4) >= 1 && Rd32(nds, list + 4) <= 6)
    {
        if (pos >= Rd32(nds, list + 4)) return false;
        record = list + 8 + PartyRecord * pos;
        return readMon(nds, record, false, m);
    }
    if (pos >= 30) return false;
    record = list + BoxRecord * pos;
    return readMon(nds, record, true, m);
}

bool AffixScreens::update(NDS* nds, bool inBattle, u32 playerState, bool cap, int capNow, bool affixesNow)
{
    gameCap = capNow;
    affixesOn = affixesNow;
    const Summary oldSum = summary;
    const bool oldParty = party.valid;
    const size_t oldCount = party.mons.size();
    capOn = cap;
    const bool oldBox = pcBox.valid;
    if (inBattle || !nds)
    {
        summary = Summary();
        party = Party();
        pcBox = Box();
        return oldSum.valid || oldParty || oldBox;
    }
    // still the same screens? (cheap checks every frame; a scan only when nothing is up)
    bool sumLive = summary.valid && HeapBlockUsed(nds, summary.block, StaSubName) && HeapBlockUsed(nds, summary.work, ProcsysName);
    bool partyLive = party.valid && !party.plates.empty() && HeapBlockUsed(nds, party.plates[0], PlateName);
    const bool boxLive = pcBox.valid && HeapBlockUsed(nds, pcBox.proc, ProcsysName) && HeapBlockUsed(nds, pcBox.work, BoxSeqName)
                         && Rd32(nds, pcBox.proc + BoxProcWork) == pcBox.work;
    if (!boxLive) pcBox.valid = false;
    if (!sumLive && !partyLive)   // (with the box screen up too: a summary opened from it is looked for)
    {
        if (--scanWait <= 0)
        {
            scanWait = 15;
            scan(nds);
            summary = Summary();
            party = Party();
            if (!staSub.empty())
            {
                // the summary's work: a procsys block whose set-up data starts with a Pokemon list
                // (the first procsys block whose Pokemon reads as one: the others' +0x08 is no list)
                for (u32 w : procsys)
                {
                    u32 rec = 0;
                    Mon m;
                    if (!readShown(nds, w, rec, m)) continue;
                    summary.valid = true;
                    summary.work = w;
                    summary.block = staSub.front();
                    break;
                }
            }
            // the PC's box screen: a procsys block (its proc) whose work is a box2_seq.c block and
            // whose set-up holds the box data and the party (the summary opened from it wins)
            // (old plist_plate.c blocks may still read as used: the box screen is looked for first)
            if (!summary.valid && !boxSeq.empty())
            {
                for (u32 w : procsys)
                {
                    const u32 work = Rd32(nds, w + BoxProcWork), setup = Rd32(nds, w + BoxProcSetup);
                    if (std::find(boxSeq.begin(), boxSeq.end(), work) == boxSeq.end() || !InRAM(setup)) continue;
                    if (!HeapBlockUsed(nds, Rd32(nds, setup + BoxSetupSave), BoxSaveName)) continue;
                    const u32 partyAt = Rd32(nds, setup + BoxSetupParty);
                    if (!InRAM(partyAt) || Rd32(nds, partyAt) != 6) continue;
                    if (!pcBox.valid || pcBox.proc != w) pcBox = Box();
                    pcBox.valid = true;
                    pcBox.proc = w;
                    pcBox.work = work;
                    pcBox.base = partyAt - SaveParty;
                    break;
                }
            }
            else pcBox = Box();
            if (!summary.valid && !pcBox.valid && !plates.empty())
            {
                party.valid = true;
                party.plates = plates;
            }
        }
        else { summary = Summary(); party = Party(); }
    }
    if (summary.valid)
    {
        // what the player changed here (moves swapped, markings) goes into the record first
        // (SummaryExtras.inl), so the card reads it back this frame
        if (!edits.empty()) { readShown(nds, summary.work, summary.record, summary.mon); applyEdits(nds); }
        // the Pokemon shown: the list's record at the work's place (the party, else a box)
        Mon m;
        u32 rec = summary.record;
        const bool ok = readShown(nds, summary.work, rec, m);
        if (ok) { summary.record = rec; summary.mon = m; readMiss = 0; }
        else if (oldSum.valid && summary.work == oldSum.work && HeapBlockUsed(nds, summary.work, ProcsysName) && ++readMiss <= ReadMissHold)
            summaryHeld = true;   // (the game stepping to the next Pokemon: the last picture stays)
        else { summary.valid = false; readMiss = 0; }
    }
    if (summaryHeld)
    {
        // The Pokemon the game steps to doesn't read for a frame (2026-12-03: on the frame its place
        // u8 +0x18 changes, Up / Down / the strip, its record fails its checksum: the game has it
        // open), and the card wasn't drawn then: the game's own summary flashed. The card and all of
        // it (place, strip) stay as they were until the new one reads (ReadMissHold frames at most).
        summary = oldSum;
        summaryHeld = false;
    }
    else if (summary.valid)
    {
        // the set-up data, the list and the place (SummaryExtras: the party strip); the party's
        // Pokemon for the strip's icons
        summary.setup = Rd32(nds, summary.work + SumData);
        for (u32 i = 0; i < summary.setupBytes.size(); i++) summary.setupBytes[i] = Rd8(nds, summary.setup + i);
        summary.list = Rd32(nds, summary.setup);
        summary.pos = Rd8(nds, summary.work + SumPos);
        std::vector<int> strip;
        if (!summary.mon.boxForm)
        {
            summary.count = int(Rd32(nds, summary.list + 4));
            for (int k = 0; k < summary.count && k < 6; k++)
            {
                Mon o;
                strip.push_back(readMon(nds, summary.list + 8 + PartyRecord * k, false, o) ? (o.egg ? -1 : o.species) : 0);
            }
        }
        else summary.count = 0;
        if (strip != summary.strip) { summary.strip = strip; ver++; }
        if (summary.mon.pid != oldSum.mon.pid || !oldSum.valid)
            { moveMode = markMode = false; grab = -1; moveFocus = markFocus = 0; touch = Touch(); hideTip(); }
        if (summary.mon.markings != oldSum.mon.markings || memcmp(summary.mon.moves, oldSum.mon.moves, sizeof summary.mon.moves)
            || memcmp(summary.mon.pp, oldSum.mon.pp, sizeof summary.mon.pp)) ver++;
    }
    else { edits.clear(); keyQueue.clear(); stepTarget = -1; moveMode = markMode = false; grab = -1; }
    // the card's battle sprite: read from the ROM the emulator runs (PokeSprite.h). Taken before
    // anything reads it: a second ROM opened over the game freed the one these still point at
    // (a player's crash, report 20261226-083742-apemey)
    auto* cart = nds->NDSCartSlot.GetCart();
    const u8* rom = cart ? cart->GetROM() : nullptr;   // (ejected: none, not the one that's gone)
    const u32 romLen = cart ? cart->GetROMLength() : 0;
    sprites.setRom(rom, romLen);
    outfits.setRom(rom, romLen);
    loadRomText();
    if (nds->GetNDSSaveLength() > 0x19421) rosa = nds->GetNDSSave()[0x19421] == 1;   // (the save's player block +0x21: the card's colours)
    // the player as the game has them now (docs/MENUS.md: player state +0x20 -> the player's info,
    // u8 +0x1D sex, 1 = Rosa), which a new game has before its first save; IRON_PANEL_SEX (tests)
    if (playerState && InRAM(playerState) && InRAM(Rd32(nds, playerState + 0x20))) rosa = Rd8(nds, Rd32(nds, playerState + 0x20) + 0x1D) == 1;
    if (const char* sx = getenv("IRON_PANEL_SEX")) rosa = std::atoi(sx) == 1;
    if (holdStart >= 0 && !creditsShown && holdClock.elapsed() - holdStart >= SpriteCredits::HoldMs) showCredits();
    tickTip();   // a type's name: a picture every frame while it fades, gone after its time
    if (creditsShown && (!summary.valid || summary.mon.species != oldSum.mon.species || summary.mon.pid != oldSum.mon.pid))
        { hideCredits(); holdStart = -1; }
    if (summary.valid)
    {
        spriteFor(nds, summary.mon);
        const qreal f = flipProgress();
        if (flipStart >= 0 && f < 0) { flipStart = -1; showBack = !showBack; ver++; }   // the flip is over: on the other side
        else if (f >= 0) ver++;                                   // the hop: a picture every frame
        const PokeSprite::Anim& a = showBack ? back : front;
        const int step = spriteOk && a.ok ? a.frameAt(spriteStep()) : -1;
        if (step != shownStep) { shownStep = step; ver++; }
    }
    else if (spriteKey != std::make_tuple(-1, -1, false, false, false))
    {
        spriteKey = {-1, -1, false, false, false};
        front = back = PokeSprite::Anim();
        worn.reset();
        spriteOk = false;
        showBack = false;
        flipStart = -1;
    }
    if (party.valid)
    {
        // its work: the procsys block whose six plate pointers are all plates (a block's data is
        // 0x18 or 0x1C past its name, so both are tried: only one has all six); looked for every
        // frame until found (the screen may still be being built)
        if (!party.work)
            for (u32 w : procsys)
            {
                bool all = true;
                for (u32 k = 0; k < 6 && all; k++) all = HeapBlockUsed(nds, Rd32(nds, w + PartyWorkPlates + 4 * k), PlateName);
                if (all) { party.work = w; break; }
            }
        // the plates from the screen's work when it's known (a scan made while the screen was
        // being built may have found only some of them)
        if (party.work && HeapBlockUsed(nds, party.work, ProcsysName))
        {
            std::vector<u32> pl;
            for (u32 k = 0; k < 6; k++)
            {
                const u32 a = Rd32(nds, party.work + PartyWorkPlates + 4 * k);
                if (HeapBlockUsed(nds, a, PlateName)) pl.push_back(a);
            }
            if (!pl.empty()) party.plates = pl;
        }
        party.mons.clear();
        party.places.clear();
        std::vector<std::pair<int, u32>> order;
        for (u32 pl : party.plates)
        {
            const u32 rec = Rd32(nds, pl + PlateRecord);
            if (rec && HeapBlockUsed(nds, pl, PlateName)) order.push_back({Rd8(nds, pl + PlatePlace), rec});
        }
        std::sort(order.begin(), order.end());
        for (const auto& [place, rec] : order)
        {
            Mon m;
            if (readMon(nds, rec, false, m)) { party.mons.push_back(m); party.places.push_back(place); }
        }
        if (party.mons.empty()) party.valid = false;
        // the game's cursor (none while the screen is in touch mode)
        int cur = -1;
        if (party.work && HeapBlockUsed(nds, party.work, ProcsysName) && !Rd8(nds, party.work + PartyTouchMode))
        {
            const int c = Rd8(nds, party.work + PartyCursor);
            if (c < 6) cur = c;
        }
        if (cur != party.cursor) { party.cursor = cur; ver++; }
    }
    // the PC's box screen: the box shown, the cursor, each cell's rarity
    if (pcBox.valid)
    {
        const int b = Rd8(nds, pcBox.proc + BoxProcShown);
        if (b >= BoxCount) pcBox.valid = false;
        else
        {
            if (b != pcBox.box) { if (pcBox.box >= 0) pcBox.quiet = 30; pcBox.box = b; ver++; }   // (the grid slides over)
            else if (pcBox.quiet > 0 && --pcBox.quiet == 0) ver++;
            const int cur = Rd8(nds, pcBox.work + BoxCursor);
            if (cur != pcBox.cursor) { pcBox.cursor = cur; ver++; }
            for (int k = 0; k < 30; k++)
            {
                Mon m;
                const int r = readMon(nds, pcBox.base + BoxesAt + BoxSize * u32(b) + BoxRecord * u32(k), true, m) ? m.rarity : 0;
                if (r != pcBox.rarity[k]) { pcBox.rarity[k] = r; ver++; }
                if (k == cur) pcBox.shown = m;
            }
            if (cur >= 30) pcBox.shown = Mon();
        }
    }
    if (pcBox.valid != oldBox) ver++;
    // the badges (the level cap): the save's data in RAM, found from the party's place in it
    if (playerState && InRAM(playerState))
    {
        const u32 partyAt = Rd32(nds, playerState - GameDataFromPlayerState + GameDataParty);
        if (InRAM(partyAt) && InRAM(partyAt - SaveParty + SaveBadges))
        {
            const u8 bits = Rd8(nds, partyAt - SaveParty + SaveBadges);
            int n = 0;
            for (int b = 0; b < 8; b++) n += (bits >> b) & 1;
            badges = n;
        }
    }
    // a gap in the card (state flashes: the frames the game's own summary showed between two of
    // ours, a gap of up to 30 frames; the test wants 0 through Up / Down / the strip)
    {
        const bool now = summaryShown();
        updFrames++;
        if (wasShown && !now) gapFrom = updFrames;
        if (!wasShown && now && gapFrom >= 0 && updFrames - gapFrom <= 30) { flashes++; flashFrames += int(updFrames - gapFrom); }
        if (now) gapFrom = -1;
        wasShown = now;
    }
    const bool changed = summary.valid != oldSum.valid || party.valid != oldParty || party.mons.size() != oldCount
                         || (summary.valid && (summary.mon.pid != oldSum.mon.pid || summary.mon.hp != oldSum.mon.hp
                                               || summary.mon.rarity != oldSum.mon.rarity || summary.mon.exp != oldSum.mon.exp));
    if (changed) ver++;
    return changed;
}

bool AffixScreens::Phone()
{
#if defined(__ANDROID__) || defined(IRON_PHONE_LAYOUT)
    return true;
#else
    static const bool phone = qEnvironmentVariableIsSet("IRON_PHONE_LAYOUT");
    return phone;
#endif
}

u32 AffixScreens::pad(u32 mask)
{
    // a phone button's key: held 4 frames, then let go 2 (the game reads a press on its edge)
    if (pendFrames > 0)
    {
        if (pendFrames > 2) mask &= ~pendKey;
        if (--pendFrames == 0) pendKey = 0;
    }
    const u32 L = 1u << 9, R = 1u << 8;
    const u32 down = ~mask & lastMask;   // pressed this frame (active low)
    lastMask = mask;
    if (!summaryShown()) return mask;
    const int cur = tab < 0 ? (summary.mon.rarity ? 3 : 0) : tab;
    if (down & R) { tab = (cur + 1) % tabCount(); moveMode = markMode = false; grab = -1; hideTip(); ver++; }
    if (down & L) { tab = (cur + tabCount() - 1) % tabCount(); moveMode = markMode = false; grab = -1; hideTip(); ver++; }
    padExtras(down, mask);   // the moves' / markings' modes, the strip's steps (SummaryExtras.inl)
    const u32 Y = 1u << 11, B = 1u << 1;
    // Y: a tap flips; held HoldMs (Settings, Game "Hold a sprite to see its artists") = the
    // sprite's credits while it's held (SpriteCredits.h); B closes them (the game doesn't see it)
    const bool yHeld = !(mask & Y);
    if (!SpriteCredits::HoldEnabled()) { if (down & Y) flip(); }
    else if (down & Y) yDownAt = holdClock.elapsed();
    else if (!yHeld && yDownAt >= 0)
    {
        if (creditsFromY && creditsShown) hideCredits();
        else if (!creditsShown) flip();
        yDownAt = -1;
        creditsFromY = false;
    }
    else if (yHeld && yDownAt >= 0 && !creditsShown && holdClock.elapsed() - yDownAt >= SpriteCredits::HoldMs)
        { showCredits(); creditsFromY = true; }
    if (creditsShown && (down & B)) { hideCredits(); holdStart = -1; yDownAt = -1; swallowB = true; }
    if (swallowB) { if (mask & B) swallowB = false; else mask |= B; }   // (the B that closed them: never the game's)
    return mask | L | R | Y;   // (the game's summary never sees L / R / Y)
}

bool AffixScreens::press(int x, int y)
{
    if (!summaryShown()) return false;
    // a type icon: its name (a second tap hides it); a tap anywhere else hides the name and does
    // what it does. The move rows' icons are decided when lifted (releaseExtras: a drag reorders).
    const int typeHit = typeHitAt(x, y);
    if (tipSlot >= 0 && typeHit != tipSlot) hideTip();
    if (typeHit >= 0 && typeHit < 4 && !creditsShown) { if (tipSlot == typeHit) hideTip(); else showTip(typeHit); return true; }
    for (int i = 0; i < 4; i++)
        if (tabRects[i].contains(x, y)) { if (tab != i) { moveMode = markMode = false; grab = -1; } tab = i; ver++; return true; }
    if (!creditsShown && pressExtras(x, y)) return true;   // moves, markings, the strip, a swipe (SummaryExtras.inl)
    if (creditsShown) { hideCredits(); holdStart = -1; if (!spriteRect.contains(x, y)) return true; }   // (a tap elsewhere closes the credits)
    if (spriteRect.contains(x, y))
    {
        // a tap flips (decided when lifted: release()); held HoldMs = its credits (SpriteCredits.h)
        if (SpriteCredits::HoldEnabled()) holdStart = holdClock.elapsed();
        else flip();
        return true;
    }
    if (!phoneButtons[0].isEmpty())   // (the phone; a PC window showing both screens)
    {
        static const u32 Keys[3] = {1u << 6, 1u << 7, 1u << 1};   // Up, Down, B
        for (int i = 0; i < 3; i++)
            if (phoneButtons[i].contains(x, y) && !pendFrames) { pendKey = Keys[i]; pendFrames = 6; ver++; return true; }
        return true;   // (the rest of the summary takes the touch: nothing under it)
    }
    return false;
}

bool AffixScreens::release(int x, int y)
{
    if (releaseExtras(x, y)) { holdStart = -1; return true; }   // (a swipe that started on the sprite: no flip)
    if (holdStart < 0) return false;
    holdStart = -1;
    if (creditsShown) hideCredits();   // (a hold: the credits go when it's let go)
    else if (x >= 0) flip();           // a tap (x < 0: the touch was lost)
    return true;
}

void AffixScreens::showCredits()
{
    if (!summaryShown() || summary.mon.egg) return;
    creditsShown = true;
    creditsBack = showBack;   // (the side shown now)
    ver++;
}

void AffixScreens::hideCredits()
{
    if (!creditsShown) return;
    creditsShown = false;
    creditsFromY = false;
    ver++;
}

// --- the card's battle sprite -------------------------------------------------------------------
// The game's summary lets you tap the Pokemon on the touch screen: it hops and cries. Here a press
// (tap, click, Y) makes it hop and turn over like a card at the top of the hop, showing its back
// (its own idle loop); another press turns it back. FlipMs long: a crouch (squash), the jump with
// the turn (across scale |cos|, the side swapping at the top), a landing squash.
namespace
{
const int FlipMs = 640;
const qreal Crouch = 0.14, Land = 0.86;
}

void AffixScreens::flip()
{
    if (!summaryShown()) return;
    if (flipStart >= 0) return;            // (one at a time: the press during a flip is dropped)
    flipStart = clock.elapsed();
    if (summary.mon.species > 0 && !summary.mon.egg) cryReq = summary.mon.species;
    ver++;
}

qreal AffixScreens::flipProgress() const
{
    if (flipStart < 0) return -1;
    const qint64 t = clock.elapsed() - flipStart;
    return t >= FlipMs ? -1 : qreal(t) / FlipMs;
}

long long AffixScreens::spriteStep() const { return (clock.elapsed() - animStart) * 60 / 1000; }

static bool SameOutfit(const std::optional<DuoOutfit>& a, const std::optional<DuoOutfit>& b)
{
    return a.has_value() == b.has_value() && (!a || !std::memcmp(&*a, &*b, sizeof *a));   // (bytes alone: no gaps)
}

void AffixScreens::spriteFor(NDS* nds, const Mon& m)
{
    const auto key = std::make_tuple(m.species, m.form, m.gender == 1, m.shiny, m.egg);
    const int form = outfits.spriteForm(m.species, m.form);
    std::optional<DuoOutfit> outfit;
    if (outfits.props() && !m.egg) outfit = Wardrobe::Of(nds, DuoOutfitWho{m.pid, u32(m.tid) | u32(m.sid) << 16, u16(m.species), u8(form)});
    if (key == spriteKey && SameOutfit(outfit, worn)) return;
    const bool samePokemon = std::get<0>(key) == std::get<0>(spriteKey) && std::get<1>(key) == std::get<1>(spriteKey);
    spriteKey = key;
    spriteOk = sprites.hasRom() && sprites.render(m.species, m.form, m.gender == 1, m.shiny, m.egg, front, back);
    worn = outfit;
    if (worn)
    {
        front = outfits.dress(front, {m.species, form, false}, *worn);
        back = outfits.dress(back, {m.species, form, true}, *worn);
    }
    if (!samePokemon) { showBack = false; flipStart = -1; }   // a new Pokemon starts on its front
    animStart = clock.elapsed();
    shownStep = -1;
    ver++;
}

void AffixScreens::paintSprite(QPainter& p, const QRectF& area, qreal s, const Mon& m, bool keepRects)
{
    const qreal f = flipProgress();
    // the side shown: during a flip the old side until the top of the hop, then the new one
    bool side = showBack;
    if ((f >= 0 && f >= 0.5) || (f < 0 && flipStart >= 0)) side = !showBack;   // (ended, not yet noted by update())
    const PokeSprite::Anim* a = side ? &back : &front;
    if (!a->ok) a = &front;                 // (no back: the front both ways)
    if (keepRects) spriteRect = area;
    if (!spriteOk || !a->ok || a->frames.empty())
    {
        // no sprite (no ROM yet): the party icon, big and pixel-sharp
        const QImage& ic = icon(m.species);
        if (!ic.isNull()) Pixels(p, QRectF(area.center().x() - 80 * s, area.top() + 4 * s, 160 * s, 160 * s), ic, QRect(0, 0, 32, 32));
        return;
    }
    // one placement for both sides (the union of their boxes), so the flip doesn't jump
    QRect box = front.box;
    if (back.ok) box = box.united(back.box);
    const qreal hopRoom = 30 * s;           // (the hop may rise over the panel's top margin)
    // (in device pixels: d per painter unit, so a Retina Mac / the phone get whole steps of theirs)
    const qreal d = DeviceScale(p);
    qreal k = std::min({area.width() / box.width(), (area.height() - 12 * s) / box.height(), 3.2 * s});
    if (k * d >= 4) k = std::floor(k * d) / d;   // whole device pixels per DS pixel when that costs little
                                                 // (below, flooring made one Pokemon a third smaller than the next)
    const qreal cx = std::round((area.center().x() - (box.x() + box.width() / 2.0) * k) * d) / d;   // the feet (origin)
    const qreal feet = std::round((area.bottom() - (box.y() + box.height()) * k) * d) / d;
    const qreal mid = cx + (box.x() + box.width() / 2.0) * k;
    // the flip: crouch, jump with the turn, land
    qreal sx = 1, sy = 1, hop = 0;
    if (f >= 0)
    {
        if (f < Crouch) { const qreal q = std::sin(f / Crouch * M_PI); sx = 1 + 0.07 * q; sy = 1 - 0.10 * q; }
        else if (f < Land)
        {
            const qreal q = (f - Crouch) / (Land - Crouch);
            hop = std::sin(q * M_PI) * hopRoom;
            sx = std::max(0.02, std::fabs(std::cos(q * M_PI)));
            sy = 1 + 0.06 * std::sin(q * M_PI);
        }
        else { const qreal q = std::sin((f - Land) / (1 - Land) * M_PI); sx = 1 + 0.08 * q; sy = 1 - 0.09 * q; }
    }
    // its shadow: smaller and fainter in the air
    {
        const qreal air = hopRoom > 0 ? hop / hopRoom : 0;
        const qreal w = std::max(24 * s, box.width() * k * 0.62) * (1 - 0.35 * air);
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, int(70 * (1 - 0.5 * air))));
        p.drawEllipse(QPointF(mid, feet - 2 * s), w / 2, w * 0.11);
        p.restore();
    }
    const QImage& img = a->frames[std::clamp(a->frameAt(spriteStep()), 0, int(a->frames.size()) - 1)];
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.translate(mid, feet - hop);
    p.scale(sx, sy);
    p.translate(-mid, -feet);
    p.drawImage(QRectF(cx + a->box.x() * k, feet + a->box.y() * k, a->box.width() * k, a->box.height() * k), img);
    p.restore();
}

QString AffixScreens::capLine(const Mon& m, bool& capped) const
{
    capped = false;
    if (!capOn) return QString();
    uint32_t leader = 0;
    const int cap = GameData::LevelCapNow(gameCap, badges, &leader);
    if (cap == 0 || cap >= 100) return QString();   // not known yet, or none: the Champion beaten
    const QString who = leader ? GameData::Text(DUO_TEXT_TRAINER_NAME, int(leader)) : QString();
    const QString until = who.isEmpty() ? QString() : " until " + who + " is beaten";
    QString s;
    if (m.level >= cap) { capped = true; s = "Capped" + until; }
    else s = QString("Cap Lv %1").arg(cap) + until;
    if (m.banked) s += QString(" · %1 EXP banked").arg(m.banked);
    return s;
}

QJsonObject AffixScreens::state() const
{
    QJsonObject o;
    o["screen"] = summaryShown() ? "summary" : partyShown() ? "party" : "none";
    o["found"] = summary.valid ? "summary" : party.valid ? "party" : "none";
    o["top_only"] = topOnly;
    o["flashes"] = flashes;           // gaps of <= 30 frames in the summary's card (update)
    o["flash_frames"] = flashFrames;  // the frames in them
    auto monJson = [&](const Mon& m) {
        QJsonObject j;
        j["species"] = m.species;
        j["level"] = m.level;
        j["rarity"] = m.rarity;
        j["tier"] = TierName(m.rarity);
        QJsonArray names;
        for (int id : m.prefixes) names.append(affixName(m, id));
        for (int id : m.suffixes) names.append(affixName(m, id));
        j["affixes"] = names;
        const AffixStats with = AffixStats::Of(m.prefixes, m.suffixes, m.stats);
        j["stats"] = with.shownJson();   // (tests: the Stats tab's numbers and the affix's line under each)
        j["stat_lines"] = with.linesJson();
        j["name"] = fullName(m);
        j["nickname"] = m.nickname;   // (tests: as the card draws it, GameData::Name)
        return j;
    };
    if (summary.valid)
    {
        QJsonObject s = monJson(summary.mon);
        s["tab"] = tab < 0 ? (summary.mon.rarity ? 3 : 0) : tab;
        s["box"] = summary.mon.boxForm;
        // the card's battle sprite: "front" / "back", the frame shown, flipping
        QJsonObject sp;
        const PokeSprite::Anim& a = showBack ? back : front;
        sp["ok"] = spriteOk;
        sp["side"] = showBack ? "back" : "front";
        sp["frame"] = spriteOk && a.ok ? a.frameAt(spriteStep()) : -1;
        sp["frames"] = int(a.frames.size());
        sp["loop"] = a.total;
        sp["flipbook"] = a.flipbook;
        sp["back_ok"] = back.ok;
        sp["box"] = QJsonArray{a.box.x(), a.box.y(), a.box.width(), a.box.height()};   // (the side shown, DS pixels from the feet)
        if (worn) sp["worn"] = Wardrobe::ToJson(*worn);   // its outfit (it widens the box)
        sp["shiny"] = summary.mon.shiny;
        sp["form"] = summary.mon.form;
        sp["flipping"] = flipProgress() >= 0;
        sp["rect"] = QJsonArray{spriteRect.x(), spriteRect.y(), spriteRect.width(), spriteRect.height()};   // (window: where to hold)
        if (creditsShown)   // its credits (SpriteCredits.h), as the card says them
        {
            const SpriteCredits::Card card = SpriteCredits::CardFor(summary.mon.species, summary.mon.form, creditsBack, summary.mon.shiny, summary.mon.egg);
            sp["credits"] = QJsonObject{{"subtitle", card.subtitle}, {"lines", QJsonArray::fromStringList(card.lines)}, {"ours", card.ours}};
        }
        sp["rect"] = QJsonArray{int(spriteRect.x()), int(spriteRect.y()), int(spriteRect.width()), int(spriteRect.height())};
        s["sprite"] = sp;
        bool capped = false;
        s["cap"] = capLine(summary.mon, capped);
        stateExtras(s);
        o["summary"] = s;
    }
    if (party.valid)
    {
        QJsonArray a;
        for (const Mon& m : party.mons) a.append(monJson(m));
        o["party"] = a;
        o["party_cursor"] = party.cursor;
        o["party_work"] = int(party.work);
    }
    if (pcBox.valid)
    {
        QJsonObject b;
        b["box"] = pcBox.box;
        b["cursor"] = pcBox.cursor;
        b["quiet"] = pcBox.quiet;
        QJsonArray tiers;
        for (int k = 0; k < 30; k++) tiers.append(TierName(pcBox.rarity[k]));
        b["tiers"] = tiers;
        if (pcBox.shown.valid) b["shown"] = monJson(pcBox.shown);
        o["pc_box"] = b;
    }
    o["badges"] = badges;
    {
        QJsonArray pb;   // the phone summary's buttons (window pixels; tests)
        for (const QRectF& r : phoneButtons)
            if (!r.isEmpty()) pb.append(QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())});
        o["phone_buttons"] = pb;
    }
    // (the last RAM scan's heap blocks: procsys.c, p_sta_sub.c, plist_plate.c, box2_seq.c)
    o["scan"] = QJsonArray{int(procsys.size()), int(staSub.size()), int(plates.size()), int(boxSeq.size())};
    return o;
}

// --- painting -------------------------------------------------------------------------------

QImage AffixScreens::icon(int sp) { return GameData::MonIconSheet(sp); }
QImage AffixScreens::typeIcon(int t) { return GameData::TypeIcon(t); }

void AffixScreens::paint(QPainter& p, int winW, int winH, bool keepRects)
{
    // into the top screen's place (all of the window in "top only"); a picture of another size
    // (screenshot, recorder) is the top screen alone
    QRectF a = keepRects && !area.isEmpty() ? area : QRectF(0, 0, winW, winH);
    // Both screens shown (the user's Mac: "Even" sizing, 2026-12-01): the top screen is a small
    // 4:3 box (a quarter of a big window or less), and the 16:9 summary fitted into it came out at
    // under half size. The summary takes the whole window instead, with the phone's button column
    // (previous / next Pokemon, Back: the touch screen's buttons are under it), like the battle
    // panel and the bag, which use the whole window too. The party card keeps the top screen's
    // band across the window (the plates on the touch screen are what's used there).
    const bool both = keepRects && !area.isEmpty() && !bottomArea.isEmpty() && !Phone();
    const bool stacked = both && (bottomArea.top() >= area.bottom() - 2 || bottomArea.bottom() <= area.top() + 2);
    if (stacked && !summaryShown()) a = QRectF(0, area.top(), winW, area.height());
    QRectF strip;   // the summary's button column (phone; both screens shown)
    if (keepRects && (Phone() || both))
    {
        if (summaryShown())
        {
            // the whole window less the cutout (the controls are hidden), buttons down the right
            const QRectF full = Phone() ? TouchControls::FullArea(winW, winH) : QRectF(0, 0, winW, winH);
            const qreal sw = std::clamp(full.width() * 0.11, 64.0, 110.0);
            strip = QRectF(full.right() - sw, full.top(), sw, full.height());
            a = QRectF(full.left(), full.top(), full.width() - sw, full.height());
        }
        else if (Phone())
        {
            const QRectF safe = TouchControls::SafeArea(winW, winH);
            if (!safe.isEmpty()) a = a.intersected(safe);   // the party card: clear of the controls
        }
    }
    // on whole device pixels (a fraction left a line of the game's picture at an edge, and moved
    // the sprite's pixels off the device's)
    {
        const qreal d = DeviceScale(p);
        const qreal l = std::floor(a.left() * d) / d, t = std::floor(a.top() * d) / d;
        a = QRectF(l, t, std::ceil(a.right() * d) / d - l, std::ceil(a.bottom() * d) / d - t);
    }
    if (keepRects) drawnArea = strip.isEmpty() ? a : a.united(strip);
    for (TypeHit& h : typeDrawn) h = TypeHit();   // (paintSummary / its tabs fill the ones drawn)
    tipDrawn = QRectF();
    p.save();
    if (!strip.isEmpty()) p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);
    p.translate(a.topLeft());
    p.setClipRect(QRectF(0, 0, a.width(), a.height()));
    inkDrawn.clear();
    affixCardsDrawn.clear();
    affixCardsInkDrawn.clear();
    InkOut = &inkDrawn;   // (the summary's own text only: where the type name's label mustn't go)
    if (summaryShown()) paintSummary(p, a.width(), a.height(), keepRects);
    else if (partyShown()) paintParty(p, a.width(), a.height());
    InkOut = nullptr;
    if (summaryShown()) paintSummaryOverlays(p, a.width(), a.height());   // (drawn over it, not noted)
    p.restore();
    if (keepRects)
    {
        for (QRectF& r : tabRects) r.translate(a.topLeft());
        spriteRect.translate(a.topLeft());
        // the extras' tap areas (SummaryExtras.inl), drawn at the summary's origin
        for (QRectF& r : moveRects) r.translate(a.topLeft());
        for (QRectF& r : markRects) r.translate(a.topLeft());
        for (QRectF& r : stripRects) r.translate(a.topLeft());
        swapButton.translate(a.topLeft());
        changeButton.translate(a.topLeft());
        detailRect.translate(a.topLeft());
        cardRect.translate(a.topLeft());
        // the type icons' tap areas and the name's label (window coordinates)
        for (int i = 0; i < TypeSlots; i++) { typeRects[i] = typeDrawn[i]; typeRects[i].rect.translate(a.topLeft()); }
        tipRect = tipDrawn.isEmpty() ? QRectF() : tipDrawn.translated(a.topLeft());
        inkRects = inkDrawn;   // (already window units: the painter's world coordinates)
        affixCardRects = affixCardsDrawn;
        for (QRectF& r : affixCardRects) r.translate(a.topLeft());
        affixCardsInk = affixCardsInkDrawn;
    }
    if (keepRects)
    {
        for (QRectF& r : phoneButtons) r = QRectF();
        if (!strip.isEmpty()) paintPhoneButtons(p, strip);
    }
}

// The phone summary's buttons (a column on the right): previous / next Pokemon and Back, in the
// game-style buttons (GameButton) with the Duotone outline; ~44+ units tall each.
void AffixScreens::paintPhoneButtons(QPainter& p, const QRectF& strip)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal gap = 10, bw = strip.width() - 2 * gap;
    const qreal bh = std::min<qreal>((strip.height() - 4 * gap) / 3, 110);
    const qreal top = strip.top() + (strip.height() - (3 * bh + 2 * gap)) / 2;
    static const char* Labels[3] = {"\u25B2", "\u25BC", "Back"};
    const QColor colors[3] = {Duo::Blue, Duo::Blue, Duo::Pink};
    for (int i = 0; i < 3; i++)
    {
        const QRectF r(strip.left() + gap, top + i * (bh + gap), bw, bh);
        phoneButtons[i] = r;
        const bool held = pendFrames > 0 && pendKey == (i == 0 ? 1u << 6 : i == 1 ? 1u << 7 : 1u << 1);
        GameButton(p, r.toRect(), held ? colors[i].lighter(130) : colors[i], 10);
        Text(p, r, Qt::AlignCenter, QString::fromUtf8(Labels[i]), i == 2 ? 16 : 22, 1, Duo::Text, false);
    }
    p.restore();
}

// "Summary A · Tabs" (the user's pick, 2026-12-01): the Pokemon's card on the left, tabs right.
void AffixScreens::paintSummary(QPainter& p, qreal winW, qreal winH, bool keepRects)
{
    const Mon& m = summary.mon;
    const Canvas c = Fit(winW, winH);
    const qreal s = c.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);
    const QColor tier = TierColor(m.rarity);
    const bool plain = m.rarity == 0;

    // ---- the card: border + glow in the tier colour (plain: the Duotone line, no glow)
    const QRectF card = c.r(32, 22, 330, 532);
    if (!plain)
        for (int k = 6; k >= 1; k--)
        {
            QColor g = tier;
            g.setAlpha(14);
            Rounded(p, card.adjusted(-k * 4 * s, -k * 4 * s, k * 4 * s, k * 4 * s), (18 + k * 4) * s, g);
        }
    Rounded(p, card.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 21 * s, Duo::Edge);
    QLinearGradient cg(card.topLeft(), card.bottomRight());
    cg.setColorAt(0, plain ? Duo::Card : QColor((tier.red() + 3 * 30) / 4, (tier.green() + 3 * 40) / 4, (tier.blue() + 3 * 64) / 4));
    cg.setColorAt(1, QColor(26, 28, 36));
    Rounded(p, card, 18 * s, cg, plain ? Duo::Line : tier, 3 * s);
    // the sprite panel: the Pokemon's icon, big and pixel-sharp
    const QRectF pic = c.r(46, 36, 302, 230);
    QRadialGradient rg(pic.center() + QPointF(0, 20 * s), pic.width() * 0.6);
    rg.setColorAt(0, QColor(42, 53, 80));
    rg.setColorAt(1, QColor(31, 36, 48));
    Rounded(p, pic, 12 * s, rg, QColor(44, 58, 90), 1 * s);
    paintSprite(p, c.r(56, 46, 282, 184), s, m, keepRects);
    if (m.shiny && !m.egg) Text(p, QRectF(pic.right() - 96 * s, pic.top() + 8 * s, 86 * s, 18 * s), Qt::AlignRight | Qt::AlignVCenter, "SHINY", 13, s, Duo::Pink);
    QString where = m.gender == 0 ? QString::fromUtf8("♂") : m.gender == 1 ? QString::fromUtf8("♀") : QString();
    where += (where.isEmpty() ? "" : " · ") + QString(Natures[m.nature]);
    const QString pl = GameData::Text(DUO_TEXT_PLACE, m.metPlace);
    if (!pl.isEmpty() && m.metLevel) where += QString(" · Caught on %1, Lv %2").arg(pl).arg(m.metLevel);
    Text(p, QRectF(pic.left() + 8 * s, pic.bottom() - 34 * s, pic.width() - 16 * s, 24 * s), Qt::AlignCenter, where, 13, s, Duo::Dim);
    // the tier word, the nickname, the full affixed name
    if (!plain) Text(p, c.r(46, 278, 302, 20), Qt::AlignLeft | Qt::AlignVCenter, TierName(m.rarity).toUpper(), 15, s, tier);
    Text(p, c.r(46, 298, 302, 34), Qt::AlignLeft | Qt::AlignVCenter, m.nicknamed ? m.nickname : speciesName(m.species), 26, s, Duo::Text);
    Text(p, c.r(46, 334, 302, 40), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, fullName(m), 15, s, Duo::Dim, false);
    // its types, ability and held item
    {
        DuoSpeciesFacts ty;
        if (duo_data_species(u16(m.species), &ty))
        {
            // our type badges, 30 across, on the line under the full name (tap one: its name,
            // paintTypeTip; slots 0-1 = the card's)
            qreal x = 46;
            for (int k = 0; k < (ty.types[0] == ty.types[1] ? 1 : 2); k++)
            {
                const int t = ty.types[k];
                const QRectF at = c.r(x, 375, 30, 30);
                typeDrawn[k] = TypeHit{TypeMark(p, at.left(), at.center().y(), at.height(), t, typeIcon(t)), t};
                x += TypeMarkStep(t, 30, 10);
            }
        }
        Text(p, c.r(46, 408, 302, 20), Qt::AlignLeft | Qt::AlignVCenter, GameData::AbilityName(m.ability), 14, s, Duo::Text);
        const QString item = m.item ? GameData::ItemName(m.item) : QString();
        Text(p, c.r(46, 408, 302, 20), Qt::AlignRight | Qt::AlignVCenter, item.isEmpty() ? QString("No item") : item, 14, s, Duo::Dim);
    }
    // level, the level cap and the EXP bar (amber and full when capped)
    bool capped = false;
    const QString capText = capLine(m, capped);
    Text(p, c.r(46, 440, 90, 24), Qt::AlignLeft | Qt::AlignVCenter, QString("Lv %1").arg(m.level), 16, s, Duo::Text);
    Text(p, c.r(120, 436, 228, 34), Qt::AlignRight | Qt::AlignVCenter | Qt::TextWordWrap, capText, 12, s, Duo::Amber, false);
    const QRectF bar = c.r(46, 474, 302, 8);
    Rounded(p, bar, 4 * s, QColor(39, 45, 59));
    double frac = 1;
    if (!capped && m.level < 100)
    {
        const u32 lo = duo_data_level_exp(u16(m.species), u8(m.level)), hi = duo_data_level_exp(u16(m.species), u8(m.level + 1));
        frac = hi > lo ? std::clamp(double(m.exp - std::min(m.exp, lo)) / double(hi - lo), 0.0, 1.0) : 1.0;
    }
    if (frac > 0) Rounded(p, QRectF(bar.x(), bar.y(), bar.width() * frac, bar.height()), 4 * s, capped ? Duo::Amber : Duo::Blue);
    Text(p, c.r(46, 484, 302, 20), Qt::AlignLeft | Qt::AlignVCenter, capped ? QString("EXP held at the cap") :
         m.level < 100 ? QString("%1 EXP to Lv %2").arg(duo_data_level_exp(u16(m.species), u8(m.level + 1)) - std::min(m.exp, duo_data_level_exp(u16(m.species), u8(m.level + 1)))).arg(m.level + 1) : QString(), 12, s, Duo::Dim);

    paintStrip(p, c.o, s, m, keepRects);   // the party strip (SummaryExtras.inl)

    // ---- tabs: Info / Stats / Moves / Affixes N
    const int cur = tab < 0 ? (m.rarity ? 3 : 0) : tab;
    const int total = int(m.prefixes.size() + m.suffixes.size());
    const QString tabNames[4] = {"Info", "Stats", "Moves", total ? QString("Affixes %1").arg(total) : QString("Affixes")};
    // Phone (2026-12-03, the lead's mock-up build/mockups/A/summary-phone.png): the tabs are 56
    // units tall (a finger's size; the PC's 40), so the panel below starts 16 lower and the tabs'
    // contents start 16 lower too (paintMovesTab packs its rows on the phone to fit). PC unchanged.
    const bool tallTabs = Phone();
    const qreal tabH = tallTabs ? 56 : 40, drop = tabH - 40;
    qreal tx = 384;
    for (int i = 0; i < 4; i++)
    {
        const qreal tw = i == 3 ? 128 : 92;
        const QRectF r = c.r(tx, 22, tw, tabH);
        if (keepRects) tabRects[i] = r;
        if (i == cur)
        {
            Rounded(p, r.adjusted(-2 * s, -2 * s, 2 * s, 2 * s), 12 * s, Duo::Blue);
            Rounded(p, r, 10 * s, QColor(42, 36, 64), Duo::Pink, 2 * s);
        }
        else Rounded(p, r, 10 * s, Duo::Card, Duo::Line, 2 * s);
        if (i == cur)   // the screen's accent (STYLE.md: Summary = the Pokemon icon's orange) under the tab
            Rounded(p, QRectF(r.left() + 10 * s, r.bottom() - 6 * s, r.width() - 20 * s, 4 * s), 2 * s,
                    MenuStyle::ForPlayer(rosa).accent(MenuStyle::AccentPokemon));
        Text(p, r, Qt::AlignCenter, tabNames[i], tallTabs ? 18 : 16, s, i == cur ? Duo::Text : Duo::Dim);
        tx += tw + 8;
    }
    if (!Phone())
    {
        QString hint = QString::fromUtf8("L/R: tabs · ▲▼: Pokémon");
        if (moveMode) hint = grab >= 0 ? QString::fromUtf8("▲▼, A: swap · B: cancel") : QString::fromUtf8("▲▼ · A: pick up · B: done");
        else if (markMode) hint = QString::fromUtf8("◀▶ · A: mark · B: done");
        else if (cur == 2 && extrasOn()) hint = QString::fromUtf8("A: reorder · L/R: tabs");
        else if (cur == 0 && extrasOn()) hint = QString::fromUtf8("A: markings · L/R: tabs");
        Text(p, c.r(tx, 22, 992 - tx, 40), Qt::AlignRight | Qt::AlignVCenter, hint, 13, s, Duo::Dim);
    }

    // ---- the tab's panel (a DuoCard: dark, the blue-to-pink line on top)
    const QRectF panel = c.r(384, 74 + drop, 608, 480 - drop);
    DuoCard(p, panel, 14 * s);
    const qreal px = 404, pw = 568;
    qreal y = 96 + drop;
    if (cur == 0) paintInfoTab(p, c.o, s, px, pw, y, m, keepRects);   // Info + the Trainer Memo (SummaryExtras.inl)
    else if (cur == 1)   // Stats: the value, the EV bar and the EVs (IVs are 31 in Duotone)
    {
        int evTotal = 0;
        const int inc = m.nature / 5, dec = m.nature % 5;
        const AffixStats with = AffixStats::Of(m.prefixes, m.suffixes, m.stats);   // (the battle's numbers)
        for (int k : ShowOrder)
        {
            evTotal += m.evs[k];
            QColor lab = Duo::Dim;
            if (k > 0 && inc != dec && k - 1 == inc) lab = QColor(240, 120, 110);
            if (k > 0 && inc != dec && k - 1 == dec) lab = Duo::Blue;
            Text(p, c.r(px, y, 120, 30), Qt::AlignLeft | Qt::AlignVCenter, StatShort[k], 16, s, lab);
            const QString v = k == 0 ? QString("%1/%2").arg(m.hp).arg(m.stats[0]) : QString::number(with.shown[k]);
            Text(p, c.r(px + 120, y, 100, 30), Qt::AlignRight | Qt::AlignVCenter, v, 17, s, with.changed(k) ? Duo::Pink : Duo::Text);
            if (with.changed(k))   // what the affix adds, under the EV bar
                Text(p, c.r(px + 240, y + 23, 328, 18), Qt::AlignLeft | Qt::AlignVCenter, with.line(k), 13, s, Duo::Pink);
            const QRectF eb = c.r(px + 240, y + 11, 220, 8);
            Rounded(p, eb, 4 * s, QColor(39, 45, 59));
            if (m.evs[k]) Rounded(p, QRectF(eb.x(), eb.y(), eb.width() * std::min(1.0, m.evs[k] / 252.0), eb.height()), 4 * s, Duo::Green);
            Text(p, c.r(px + 470, y, 98, 30), Qt::AlignRight | Qt::AlignVCenter, QString("%1 EV").arg(m.evs[k]), 14, s, Duo::Dim);
            y += 46;
        }
        y += 6;
        int ivMin = 31;
        for (int v : m.ivs) ivMin = std::min(ivMin, v);
        Text(p, c.r(px, y, pw, 26), Qt::AlignLeft | Qt::AlignVCenter, QString("EVs %1 / 510").arg(evTotal), 16, s, Duo::Text);
        Text(p, c.r(px, y, pw, 26), Qt::AlignRight | Qt::AlignVCenter,
             ivMin == 31 ? QString("IVs 31 in every stat") : QString("IVs %1 %2 %3 %4 %5 %6").arg(m.ivs[0]).arg(m.ivs[1]).arg(m.ivs[2]).arg(m.ivs[4]).arg(m.ivs[5]).arg(m.ivs[3]),
             14, s, Duo::Dim);
    }
    else if (cur == 2) paintMovesTab(p, c.o, s, px, pw, y, m, keepRects);   // the moves, their details, reordering
    else   // Affixes: prefixes (blue), then suffixes (pink), each name + its effect
    {
        if (plain)
        {
            Text(p, c.r(px, y + 150, pw, 30), Qt::AlignCenter, "A plain Pokémon: no rarity, no affixes.", 17, s, Duo::Dim);
        }
        else
        {
            const bool twoCols = total > 4;
            const qreal colW = twoCols ? (pw - 12) / 2 : pw;
            const qreal nameH = twoCols ? 15 : 18, textPx = twoCols ? 12 : 14;
            auto section = [&](const char* title, const std::vector<int>& ids, const QColor& col) {
                if (ids.empty()) return;
                Text(p, c.r(px, y, pw, 18), Qt::AlignLeft | Qt::AlignVCenter, title, 13, s, Duo::Dim);
                y += 22;
                qreal rowY = y, rowH = 0;
                for (size_t k = 0; k < ids.size(); k++)
                {
                    const int col2 = twoCols ? int(k % 2) : 0;
                    if (col2 == 0 && k) { rowY += rowH + 8; rowH = 0; }
                    const Affix a = affixOf(ids[k]).value_or(Affix{ids[k]});
                    const qreal x = px + col2 * (colW + 12);
                    QString weight = a.weight == "rare" ? " · rare" : a.weight == "uncommon" ? " · uncommon" : "";
                    const qreal th = WrappedHeight(p, a.text, (colW - 28) * s, textPx, s) / s;
                    const qreal h = 12 + nameH + 6 + th + 10;
                    Rounded(p, c.r(x, rowY, colW, h), 10 * s, Duo::Card);
                    affixCardsDrawn.push_back(c.r(x, rowY, colW, h));   // (tests: state)
                    affixCardsInkDrawn.push_back(p.transform().mapRect(c.r(x, rowY, colW, h)));
                    Text(p, c.r(x + 14, rowY + 8, colW - 28, nameH + 4), Qt::AlignLeft | Qt::AlignVCenter, affixName(m, a.id), nameH, s, col);
                    if (!weight.isEmpty())
                        Text(p, c.r(x + 14, rowY + 8, colW - 28, nameH + 4), Qt::AlignRight | Qt::AlignVCenter, weight.mid(3), 11, s, Duo::Dim);
                    Text(p, c.r(x + 14, rowY + 12 + nameH + 4, colW - 28, th + 4), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, a.text, textPx, s, Duo::Dim, false);
                    rowH = std::max(rowH, h);
                }
                y = rowY + rowH + 12;
            };
            Text(p, c.r(px, y, pw, 18), Qt::AlignRight | Qt::AlignVCenter,
                 QString("%1 rarity · %2 prefix%3, %4 suffix%5").arg(TierName(m.rarity)).arg(m.prefixes.size()).arg(m.prefixes.size() == 1 ? "" : "es")
                     .arg(m.suffixes.size()).arg(m.suffixes.size() == 1 ? "" : "es"), 12, s, tier);
            section("PREFIXES", m.prefixes, Duo::Blue);
            section("SUFFIXES", m.suffixes, Duo::Pink);
        }
    }
    p.restore();
}

// What's drawn over the summary once its content has been painted and its text noted (paint():
// InkOut is off by then, so none of this counts as the summary's text): a tapped type icon's name,
// placed where it covers none of that text, then the sprite's credits while they're held.
void AffixScreens::paintSummaryOverlays(QPainter& p, qreal winW, qreal winH)
{
    const Mon& m = summary.mon;
    const Canvas c = Fit(winW, winH);
    const qreal s = c.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);   // (as inside paintSummary, where these were drawn before)
    paintTypeTip(p, s, winW, winH);   // (SummaryExtras.inl)
    // the sprite's credits (SpriteCredits.h): beside the sprite, over the card
    if (creditsShown && !m.egg)
        SpriteCredits::PaintCard(p, c.r(56, 46, 282, 184), QRectF(8 * s, 8 * s, winW - 16 * s, winH - 16 * s),
                                 SpriteCredits::CardFor(m.species, m.form, creditsBack, m.shiny, m.egg), s, rosa);
    p.restore();
}

// The game's party plates (measured on the plist screen's raw bottom picture, 2026-12-01: their
// white rims): two columns of 126 x 43 DS pixels at x 1 / 129, rows 48 apart from y 12, the right
// column 8 lower.
void AffixScreens::paintPlates(QPainter& p, const QRectF& bottomArea)
{
    if (pcBox.valid && !party.valid) { paintBoxGrid(p, bottomArea); return; }
    if (!party.valid || bottomArea.isEmpty()) return;
    const qreal sx = bottomArea.width() / 256.0, sy = bottomArea.height() / 192.0;
    auto ds = [&](qreal x, qreal y, qreal w, qreal h) { return QRectF(bottomArea.x() + x * sx, bottomArea.y() + y * sy, w * sx, h * sy); };
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (size_t i = 0; i < party.mons.size(); i++)
    {
        const Mon& m = party.mons[i];
        const int place = i < party.places.size() ? party.places[i] : int(i);
        if (!m.rarity || place < 0 || place > 5) continue;
        const int col = place % 2, row = place / 2;
        const QRectF plate = ds(1 + 128 * col, 12 + 48 * row + 8 * col, 126, 43);
        const QColor tier = TierColor(m.rarity);
        // the plate the game's cursor is on: a wider glow and a white line inside the tier's (the
        // tier outline covers the game's own cyan cursor border)
        const bool sel = place == party.cursor;
        QColor glow = tier;
        glow.setAlpha(sel ? 150 : 70);
        p.setPen(QPen(glow, (sel ? 7 : 4) * sx));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(plate, 4 * sx, 4 * sx);
        p.setPen(QPen(tier, (sel ? 2 : 1.2) * sx));
        p.drawRoundedRect(plate, 4 * sx, 4 * sx);
        if (sel)
        {
            p.setPen(QPen(QColor(255, 255, 255, 220), 1 * sx));
            p.drawRoundedRect(plate.adjusted(1.6 * sx, 1.6 * sx, -1.6 * sx, -1.6 * sx), 3 * sx, 3 * sx);
        }
        // the tier word: a small tag on the plate's top edge, left
        const qreal px = std::max(7.0, 8 * sy);
        const QString word = TierName(m.rarity);
        const qreal tw = LabelWidth(p, word, px) + 6 * sx;
        const QRectF tag(plate.x() + 30 * sx, plate.y() - 5 * sy, tw, 10 * sy);
        Rounded(p, tag, 3 * sx, Duo::Edge, tier, 1 * sx);
        Label(p, tag, Qt::AlignCenter, word, px, tier);
    }
    p.restore();
}

// The PC's box grid (the touch screen): each Pokemon with a rarity gets a rounded square in its tier
// colour round its icon (a soft glow, the cell the cursor is on brighter) and a dot in the corner.
// Hidden while the grid slides to another box.
void AffixScreens::paintBoxGrid(QPainter& p, const QRectF& bottomArea)
{
    if (bottomArea.isEmpty() || pcBox.quiet > 0 || pcBox.box < 0) return;
    const qreal sx = bottomArea.width() / 256.0, sy = bottomArea.height() / 192.0;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    for (int k = 0; k < 30; k++)
    {
        const int r = pcBox.rarity[k];
        if (!r) continue;
        const qreal cx = 24 + 24 * (k % 6), cy = 52 + 24 * (k / 6);
        const QRectF cell(bottomArea.x() + (cx - 11) * sx, bottomArea.y() + (cy - 11) * sy, 22 * sx, 22 * sy);
        const QColor tier = TierColor(r);
        const bool sel = k == pcBox.cursor;
        QColor glow = tier;   // (no fill: it would wash out the icon under it)
        glow.setAlpha(sel ? 150 : 80);
        p.setPen(QPen(glow, (sel ? 4 : 3) * sx));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(cell, 4 * sx, 4 * sx);
        p.setPen(QPen(tier, 1.2 * sx));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(cell, 4 * sx, 4 * sx);
        // the tier's dot (top right), with a dark rim so it reads on the grass
        p.setPen(QPen(Duo::Edge, 0.8 * sx));
        p.setBrush(tier);
        p.drawEllipse(QPointF(cell.right() - 1.5 * sx, cell.top() + 1.5 * sy), 2.6 * sx, 2.6 * sy);
    }
    p.restore();
}

void AffixScreens::paintBoxTop(QPainter& p, const QRectF& top)
{
    if (!pcBox.valid || top.isEmpty() || pcBox.quiet > 0 || !pcBox.shown.valid || !pcBox.shown.rarity) return;
    // the tier word, a pill in its colour at the top right of the game's top screen (above the
    // Pokemon's picture: the game draws nothing else there)
    const qreal sx = top.width() / 256.0, sy = top.height() / 192.0;
    const QColor tier = TierColor(pcBox.shown.rarity);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal px = std::max(7.0, 10 * sy);
    const QString word = TierName(pcBox.shown.rarity);
    const qreal tw = LabelWidth(p, word, px) + 10 * sx;
    const QRectF tag(top.x() + 250 * sx - tw, top.y() + 24 * sy, tw, 13 * sy);
    QColor glow = tier;
    glow.setAlpha(60);
    Rounded(p, tag.adjusted(-2 * sx, -2 * sy, 2 * sx, 2 * sy), 6 * sx, glow);
    Rounded(p, tag, 5 * sx, Duo::Edge, tier, 1.2 * sx);
    Label(p, tag, Qt::AlignCenter, word, px, tier);
    p.restore();
}

// The party list (the field's plist screen): every Pokemon with its tier word and affixes.
void AffixScreens::paintParty(QPainter& p, qreal winW, qreal winH)
{
    const Canvas c = Fit(winW, winH);
    const qreal s = c.s;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);
    DuoCard(p, c.r(32, 22, 960, 532), 16 * s);
    Text(p, c.r(56, 38, 600, 32), Qt::AlignLeft | Qt::AlignVCenter, "Party", 22, s, Duo::Text);
    Text(p, c.r(400, 38, 568, 32), Qt::AlignRight | Qt::AlignVCenter, "Summary: every affix and what it does", 13, s, Duo::Dim);
    for (size_t i = 0; i < party.mons.size() && i < 6; i++)
    {
        const Mon& m = party.mons[i];
        const qreal x = 56 + (i % 2) * 468, y = 84 + (i / 2) * 154;
        const QRectF r = c.r(x, y, 444, 140);
        const QColor tier = TierColor(m.rarity);
        if (m.rarity)
        {
            QColor g = tier;
            g.setAlpha(40);
            Rounded(p, r.adjusted(-4 * s, -4 * s, 4 * s, 4 * s), 16 * s, g);
        }
        Rounded(p, r, 12 * s, Duo::Card, m.rarity ? tier : Duo::Line, 2 * s);
        const int place = i < party.places.size() ? party.places[i] : int(i);
        if (place == party.cursor) DuoHighlight(p, r.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 14 * s, 3 * s);   // the game's cursor
        const QImage& ic = icon(m.species);
        if (!ic.isNull()) Pixels(p, c.r(x + 10, y + 10, 64, 64), ic, QRect(0, 0, 32, 32));
        const QString name = m.egg ? QString("Egg") : m.nicknamed ? m.nickname : speciesName(m.species);
        Text(p, c.r(x + 84, y + 12, 250, 28), Qt::AlignLeft | Qt::AlignVCenter, name, 20, s, Duo::Text);
        Text(p, c.r(x + 334, y + 12, 96, 28), Qt::AlignRight | Qt::AlignVCenter, QString("Lv %1").arg(m.level), 16, s, Duo::Dim);
        if (m.rarity) Text(p, c.r(x + 84, y + 42, 340, 22), Qt::AlignLeft | Qt::AlignVCenter, TierName(m.rarity), 15, s, tier);
        else Text(p, c.r(x + 84, y + 42, 340, 22), Qt::AlignLeft | Qt::AlignVCenter, "Plain", 14, s, Duo::Dim);
        // its affixes' names: prefixes blue, suffixes pink
        qreal ay = y + 76;
        QString pre, suf;
        for (int id : m.prefixes) pre += (pre.isEmpty() ? "" : ", ") + affixName(m, id);
        for (int id : m.suffixes) suf += (suf.isEmpty() ? "" : ", ") + affixName(m, id);
        if (!pre.isEmpty()) { Text(p, c.r(x + 16, ay, 412, 22), Qt::AlignLeft | Qt::AlignVCenter, pre, 13, s, Duo::Blue); ay += 26; }
        if (!suf.isEmpty()) Text(p, c.r(x + 16, ay, 412, 22), Qt::AlignLeft | Qt::AlignVCenter, suf, 13, s, Duo::Pink);
    }
    p.restore();
}

// the game's summary pages the card lacked: moves (details, reorder), the Trainer Memo, markings,
// the party strip (shares this file's drawing helpers)
#include "SummaryExtras.inl"
