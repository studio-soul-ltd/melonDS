/*
    Duotone battle panel for melonDS (GPL-3.0, same as melonDS): what it knows of the battle on the engine.
    The engine's numbers, tiers, affixes and level sync read into its State, and the words made
    of them (ranges, "breaks sub", effectiveness).
    Members of BattlePanel (BattlePanel.h).
*/

#include <algorithm>
#include <cmath>
#include <map>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "BattlePanel.h"
#include "AffixScreens.h"
#include "GameData.h"
#include "IRONDIRC_reader.h"
#include "IronEngine.h"
#include "NDS.h"
#include "NewGameSetup.h"
#include "PanelStyle.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "BattlePanelParts.h"

// ---------------------------------------------------------------------------------------------
// Engine 7: the panel reads the engine (docs/BATTLE_ENGINE.md "Engine 7: the panel reads the
// engine"). In battles on the engine the host works out, when we're asked to choose, everything
// the panel shows about the matchups: duo_link_panel's JSON (IronEngine::PanelJson). Here it goes
// into the State (so a change redraws, like everything else the panel reads):
//  - each Pokemon on the field: its types now, status, stat stages (only while we choose: during
//    a turn the engine is already at the end of it while the game still plays it out);
//  - for each of our moves and each Pokemon on the field: whether the move reaches it, the
//    multiplier (abilities and type changes counted) and the damage range as % of its HP;
//  - the field strip's three lines.
// Nothing here reveals what the player can't see: the host's numbers come from what the player
// knows (a foe's hidden item / EVs / ability are a fair estimate, panel.rs). Battles on the game's
// own code (link battles, IRON_ENGINE_BATTLES=0) keep the RAM path: s.engine stays false.

// The game's battle position of each panel target slot (State::targets): a double / single (foe
// left = the foes' 2nd = 3, foe right = 1, ours 0 / 2) and a triple (foe left 5, foe right 1,
// ally left 0, ally right 4, foe centre 3, ally centre 2: readTargets' order).
static const int EnginePosDouble[6] = {3, 1, 0, 2, -1, -1};
static const int EnginePosTriple[6] = {5, 1, 0, 4, 3, 2};

// "Vise Grip" -> "visegrip" (battler's ids), to check the engine's move slot is the game's.
static QString EngineId(const std::string& name)
{
    QString out;
    for (QChar c : QString::fromStdString(name)) if (c.isLetterOrNumber() && c.unicode() < 128) out += c.toLower();
    return out;
}

// The field strip's words for an engine effect id ("rainweather" -> "Rain"), with its turns left
// or layers.
static QString EngineEffect(const QJsonObject& e)
{
    static const std::map<QString, const char*> names = {
        {"rainweather", "Rain"}, {"heavyrainweather", "Heavy rain"}, {"harshsunlight", "Sun"},
        {"extremelyharshsunlight", "Harsh sun"}, {"sandstormweather", "Sandstorm"}, {"hailweather", "Hail"},
        {"snowweather", "Snow"}, {"strongwinds", "Strong winds"}, {"electricterrain", "Electric Terrain"},
        {"grassyterrain", "Grassy Terrain"}, {"mistyterrain", "Misty Terrain"}, {"psychicterrain", "Psychic Terrain"},
        {"trickroom", "Trick Room"}, {"gravity", "Gravity"}, {"magicroom", "Magic Room"}, {"wonderroom", "Wonder Room"},
        {"mudsport", "Mud Sport"}, {"watersport", "Water Sport"}, {"fairylock", "Fairy Lock"}, {"iondeluge", "Ion Deluge"},
        {"tailwind", "Tailwind"}, {"reflect", "Reflect"}, {"lightscreen", "Light Screen"}, {"auroraveil", "Aurora Veil"},
        {"safeguard", "Safeguard"}, {"mist", "Mist"}, {"stealthrock", "Stealth Rock"}, {"spikes", "Spikes"},
        {"toxicspikes", "Toxic Spikes"}, {"stickyweb", "Sticky Web"}, {"quickguard", "Quick Guard"},
        {"wideguard", "Wide Guard"}, {"luckychant", "Lucky Chant"}, {"craftyshield", "Crafty Shield"},
        {"matblock", "Mat Block"}, {"gmaxsteelsurge", "Steelsurge"}};
    const QString id = e["id"].toString();
    auto it = names.find(id);
    QString t = it != names.end() ? QString::fromUtf8(it->second) : id;
    if (e.contains("layers") && e["layers"].toInt() > 1) t += QString::fromUtf8(" ×%1").arg(e["layers"].toInt());
    if (e.contains("turns") && e["turns"].toInt() > 0) t += QString(" %1").arg(e["turns"].toInt());
    return t;
}

QString BattlePanel::TierName(int rarity)
{
    static const char* names[5] = {"", "Trained", "Gifted", "Champion", "Legendary"};
    return rarity >= 1 && rarity <= 4 ? QString(names[rarity]) : QString();
}

QColor BattlePanel::TierColor(int rarity)
{
    switch (rarity)
    {
    case 1: return PanelStyle::Duo::Green;
    case 2: return PanelStyle::Duo::Blue;
    case 3: return PanelStyle::Duo::Pink;
    case 4: return PanelStyle::Duo::Amber;
    default: return QColor(248, 248, 248);
    }
}

// Level sync (Duotone docs/PARTY_TIER.md "Built: branch 4", decision Q6): a Pokemon above its
// player's level cap battles at the cap, and its HP box says so with a small "Synced" mark, so a
// player knows why their Lv 30 shows Lv 17. Which ones: the engine's host decides (each player's
// own cap; a guest's game gets the host's marks from its side), read with the affixes.
// (the mark is a neutral BattleDraw::Chip: the tier words own the colours)
const QString BattlePanel::SyncedWord = QStringLiteral("SYNCED");

void BattlePanel::applySynced(NDS* nds, State& s)
{
    if (!(s.inBattle || s.battleLoaded))
    {
        syncedIds.clear();
        syncedJson.clear();
        return;
    }
    if (--syncedRefresh <= 0)   // (every 10 frames, as the affixes)
    {
        syncedRefresh = 10;
        std::string j = IronEngine::SyncedJson(nds);
        if (j != syncedJson)
        {
            syncedJson = j;
            syncedIds.clear();
            for (const QJsonValue& v : QJsonDocument::fromJson(QByteArray::fromStdString(j)).array()) syncedIds.insert(v.toInt());
        }
    }
    for (Mon& m : s.targets) m.synced = m.valid && syncedIds.count(m.id) > 0;
}

// What only the new look shows of a Pokemon on the field (Mon's last members), from its own record. Decoded once
// for each Pokemon that comes in. A synced one's record holds its own level only until the engine's view of the
// party is made, so the first one seen in a battle is kept
void BattlePanel::applyOwn(NDS* nds, State& s)
{
    if (!(s.inBattle || s.battleLoaded)) { ownRecords.clear(); return; }
    if (!UiLook::For(UiLook::Screen::Battle, TouchControls::PhoneLayout())) return;
    for (Mon& m : s.targets)
    {
        if (!m.valid || !m.ptr) continue;
        OwnRecord& own = ownRecords[m.id];
        if (own.species != m.species)
        {
            DuoMon d;
            if (!GameData::Record(nds, Rd32(nds, m.ptr), d)) continue;
            // (asked once: catching its twin, or a Transform, doesn't change what the battle began with)
            const bool foe = &m - s.targets < 2 || &m - s.targets == FoeCentre;
            const bool caught = own.species ? own.caught : foe && caughtInDex && IronEngine::WildBattle(nds) && caughtInDex(nds, m.species);
            own = {m.species, d.gender, own.level ? own.level : d.level, d.shiny != 0, caught};
        }
        m.gender = own.gender;
        m.shiny = own.shiny;
        m.caught = own.caught;
        m.form = Rd8(nds, m.ptr + FieldForm);
        m.real = m.synced && own.level != m.level ? own.level : 0;
        const u32 from = duo_data_level_exp(m.species, m.level), to = m.level < 100 ? duo_data_level_exp(m.species, u8(m.level + 1)) : from;
        const u32 now = Rd32(nds, m.ptr + FieldExp);
        m.exp = to > from ? u8(std::clamp<s64>((s64(now) - from) * 100 / (to - from), 0, 100)) : 0;
    }
}

// Engine 9 (docs/BATTLE_ENGINE.md "Engine 9: affixes"): the host's view of the battle's rarities
// (IronEngine::AffixJson: every Pokemon with a rarity, ours with all its affixes, a foe's once they
// showed themselves). Each Pokemon on the field gets its tier for the HP box, and a send-out message
// ("A wild Lillipup appeared!", "Cheren sent out Herdier!", "Go! Tepig!") gets the tier word before
// the name ("A wild Gifted Lillipup appeared!"). The message is the game's own text, read every frame,
// so the word is put in again each frame (never twice).
void BattlePanel::applyAffixes(NDS* nds, State& s)
{
    if (!(s.inBattle || s.battleLoaded))
    {
        if (!affixInfo.empty()) { affixInfo.clear(); affixJson.clear(); }
        openAffixPopup(-1);
        return;
    }
    if (--affixRefresh <= 0)
    {
        affixRefresh = 10;
        std::string j = IronEngine::AffixJson(nds);
        if (j != affixJson)
        {
            affixJson = j;
            affixInfo.clear();
            for (const QJsonValue& v : QJsonDocument::fromJson(QByteArray::fromStdString(j)).array())
            {
                QJsonObject o = v.toObject();
                AffixInfo a;
                a.rarity = o["rarity"].toInt();
                a.species = (u16)o["species"].toInt();
                a.nickname = o["nickname"].toString();
                for (const QJsonValue& aura : o["auras"].toArray()) a.auras.push_back(aura.toInt());
                a.affixes = AffixLines::ReadView(o["affixes"].toArray(), o["numbers"].toArray(), [](const QString& shown) -> std::optional<AffixLines::Words> {
                    const auto def = AffixScreens::affixByName(shown);
                    if (!def) return std::nullopt;
                    return AffixLines::Words{def->prefix, def->weight, def->name, def->text};
                });
                affixInfo[o["id"].toInt()] = a;
            }
        }
    }
    if (champDemo.champion())   // Bianca's demo: its Purrloin is a Champion (BiancaLesson.h; only the words, no affixes)
    {
        AffixInfo a;
        a.rarity = 3;
        a.species = (u16)champDemo.species();
        affixInfo.emplace(DemoMon, a);
    }
    if (affixInfo.empty()) return;
    for (Mon& m : s.targets)
    {
        auto it = m.valid ? affixInfo.find(m.id) : affixInfo.end();
        m.rarity = it != affixInfo.end() ? (u8)it->second.rarity : 0;
    }
    if (!s.showMessage || s.messageLen <= 0) return;
    QString msg = QString::fromUtf16(reinterpret_cast<const char16_t*>(s.message), s.messageLen);
    // (the words are matched with the game's line breaks (0xFFFE) read as spaces: a single battle's
    // "Youngster Pedro sent\nout Herdier!" breaks inside "sent out"; same length, so places match)
    const QString flat = FlatText(msg);
    static const char* sendOut[] = {"appeared", "sent out", "Go! ", "Go for it", "You're in charge", "Get 'em",
                                    "Hang in there", "Do it", "withdrew"};
    bool isSendOut = false;
    for (const char* k : sendOut) isSendOut |= flat.contains(QString::fromUtf8(k));
    if (!isSendOut) return;
    // Whose Pokemon it names: the player's own words ("Go! X!", "Go for it, X!") only ours
    // (client 0: battle IDs 0-5), a trainer's "sent out" / "withdrew" and a wild "appeared" only
    // the others' (card azngzijr: a foe's Gifted Stoutland made our plain one "Go! Gifted Stoutland!")
    const bool playerWords = !flat.contains(QLatin1String("sent out")) && !flat.contains(QLatin1String("withdrew"))
                             && !flat.contains(QLatin1String("appeared"));
    bool changed = false;
    // (two of one name, "Patrat and Patrat": each takes its own place in turn, by battle ID; names
    // come after "sent out" / "Go!": the trainer's own name before them may hold one, "Old Statue Dialga")
    std::map<QString, int> from;
    const int namesFrom = SendOutNamesFrom(flat);
    for (const auto& [id, a] : affixInfo)
    {
        if ((id / 6 == 0) != playerWords) continue;
        QString name = a.nickname.isEmpty() ? displayName(a.species, nullptr) : a.nickname;
        QString tier = TierName(a.rarity);
        if (name.isEmpty() || tier.isEmpty()) continue;
        int at = FlatText(msg).indexOf(name, std::max(from[name], namesFrom));
        if (at < 0) continue;
        bool tagged = false;
        for (int r = 1; r <= 4; r++)
        {
            const QString t = TierName(r) + " ";
            if (at >= t.size() && FlatText(msg).mid(at - t.size(), t.size()) == t) tagged = true;
        }
        if (!tagged)
        {
            msg.insert(at, tier + " ");
            // (the game's printer counts the game's own text: a word put in where it has printed
            // to moves its count on with it, or the end of the message was never shown)
            if (s.messagePrinted >= at) s.messagePrinted += int(tier.size()) + 1;
            at += tier.size() + 1;
            changed = true;
        }
        from[name] = at + name.size();
    }
    if (!changed) return;
    s.messageLen = std::min<int>(msg.size(), 255);
    for (int i = 0; i < s.messageLen; i++) s.message[i] = msg[i].unicode();
}

void BattlePanel::applyEngine(NDS* nds, State& s)
{
    if (!s.inBattle) caughtPlaces = 0;
    if (!ram.engineMons || !s.inBattle) return;
    const int* pos = s.triple ? EnginePosTriple : EnginePosDouble;
    const int n = s.triple ? Targets6 : 4;
    // a foe caught while the other fights on (balls in wild doubles): the game names its place as
    // the ball closes and keeps it there at 0 HP: no HP box (it isn't fainted). As the game has them
    // now, not added up: a state loaded from before a catch takes it back
    if (dirc.addr()) caughtPlaces = Rd8(nds, dirc.addr() + Dirc::OffCaughtFoes);
    for (int i = 0; i < n; i++)
        if (pos[i] >= 0 && (caughtPlaces >> pos[i] & 1) && s.targets[i].hp == 0) s.targets[i].valid = false;
    if (s.mode == Hidden || s.subMenu) return;
    const std::string j = IronEngine::PanelJson(nds);
    if (j.empty()) return;   // (not hosted here, or still being worked out)
    if (j != engineJson)
    {
        engineJson = j;
        engineDoc = QJsonDocument::fromJson(QByteArray::fromStdString(j)).object();
    }
    if (engineDoc.isEmpty()) return;
    const QJsonArray mons = engineDoc["mons"].toArray();
    auto monAt = [&](int p) {
        for (const QJsonValue& v : mons) if (v.toObject()["pos"].toInt() == p) return v.toObject();
        return QJsonObject();
    };
    // the Pokemon on the field as the engine has them now
    for (int i = 0; i < n; i++)
    {
        if (!s.targets[i].valid || pos[i] < 0) continue;
        const QJsonObject m = monAt(pos[i]);
        if (m.isEmpty()) continue;
        const QJsonArray types = m["types"].toArray();
        if (!types.isEmpty())
        {
            s.targets[i].types[0] = u8(types[0].toInt());
            s.targets[i].types[1] = u8(types.size() > 1 ? types[1].toInt() : types[0].toInt());
        }
        const QString st = m["status"].toString();
        s.targets[i].status = st == "par" ? 1 : st == "slp" ? 2 : st == "frz" ? 3 : st == "brn" ? 4 : (st == "psn" || st == "tox") ? 5 : 0;
        const QJsonArray b = m["boosts"].toArray();
        for (int k = 0; k < 7 && k < b.size(); k++) s.targets[i].stages[k] = u8(std::clamp(b[k].toInt() + 6, 0, 12));
    }
    s.engine = true;
    // The new-game settings may have turned the numbers off for this save (NewGameSetup: no field
    // strip, no effectiveness, no damage ranges, no substitute / Disguise tags); what the targets
    // reach still comes from the engine, so the target screen stays right.
    const bool numbers = !(host.game().gameSettings & NewGameSetup::NoNumbers);
    // the field strip: weather / terrain / field-wide, then each side's
    if (numbers)
    {
        const QJsonObject f = engineDoc["field"].toObject();
        QStringList all, sides[2];
        if (f.contains("weather")) all << EngineEffect(f["weather"].toObject());
        if (f.contains("terrain")) all << EngineEffect(f["terrain"].toObject());
        for (const QJsonValue& v : f["field"].toArray()) all << EngineEffect(v.toObject());
        const QJsonArray sa = f["sides"].toArray();
        for (int k = 0; k < 2 && k < sa.size(); k++)
            for (const QJsonValue& v : sa[k].toArray()) sides[k] << EngineEffect(v.toObject());
        auto put = [](char* out, const QStringList& l) {
            const QByteArray u = l.join(QString::fromUtf8(" · ")).toUtf8();
            std::snprintf(out, 96, "%s", u.constData());
        };
        put(s.fieldAll, all);
        put(s.fieldOurs, sides[0]);
        put(s.fieldTheirs, sides[1]);
    }
    // the chooser's moves against each Pokemon on the field (an Ether's list: another Pokemon's, not for attacking)
    if (s.etherMember >= 0) return;
    const int place = s.triple ? (s.chooser == 0 ? 0 : s.chooser == 1 ? 2 : 1) : ram.tagLayout ? 0 : (s.chooser & 1);
    QJsonObject ch;
    for (const QJsonValue& v : engineDoc["choosers"].toArray()) if (v.toObject()["place"].toInt() == place) ch = v.toObject();
    if (ch.isEmpty()) return;
    const QJsonArray moves = ch["moves"].toArray();
    for (int k = 0; k < 4; k++)
    {
        if (!s.moves[k].id) continue;
        QJsonObject em;
        for (const QJsonValue& v : moves) if (v.toObject()["slot"].toInt() == k) em = v.toObject();
        if (em.isEmpty()) continue;
        const std::optional<MoveInfo> mi = moveOf(s.moves[k].id);
        if (mi && EngineId(mi->name) != em["id"].toString()) continue;   // (not the same move: trust nothing)
        // the engine's own refusals greyed as the game's (Taunt, Disable): any rule that disables a
        // move (a dungeon run's No Reset, Hesitant, Off Guard)
        if (em["disabled"].toBool()) s.moves[k].locked = true;
        const bool fixed = em["fixed"].toBool();
        for (const QJsonValue& tv : em["targets"].toArray())
        {
            const QJsonObject t = tv.toObject();
            for (int i = 0; i < n; i++)
            {
                if (pos[i] != t["pos"].toInt()) continue;
                EngineCell& c = s.cells[k][i];
                c.flags = 0;
                if (t["reach"].toBool()) c.flags |= 2;
                if (!numbers) continue;
                if (t["blocked"].toBool()) c.flags |= CellBlocked;
                if (t["disguise"].toBool()) c.flags |= CellDisguise;
                if (t["sub"].toBool()) c.flags |= CellSub;
                if (t["breaks"].toBool()) c.flags |= CellBreaks;
                if (t["can_break"].toBool()) c.flags |= CellCanBreak;
                if (t.contains("eff")) { c.flags |= 32; c.eff4 = s8(std::lround(t["eff"].toDouble() * 4)); }
                if (t.contains("min_pct"))
                {
                    c.flags |= 1;
                    c.minPct10 = u16(std::lround(t["min_pct"].toDouble() * 10));
                    c.maxPct10 = u16(std::lround(t["max_pct"].toDouble() * 10));
                    if (t["ko"].toBool()) c.flags |= 4;
                    if (t["can_ko"].toBool()) c.flags |= 8;
                    if (fixed) c.flags |= 16;
                }
            }
        }
    }
    // the target screen: the Pokemon the chosen move reaches, by the engine's own rule (a
    // damaging move; status moves keep allowTargets' kinds, the user's own slot isn't a target here)
    if (s.mode == Targets)
    {
        int slot = -1;
        for (int k = 0; k < 4; k++) if (chosenMove && s.moves[k].id == chosenMove) slot = k;
        const std::optional<MoveInfo> mi = moveOf(chosenMove);
        // (a random foe's move: the game's screen takes only the user's own button: allowTargets)
        if (slot >= 0 && mi && mi->category != "status" && (s.triple || mi->target != "random_foe"))
        {
            bool any = false;
            for (int i = 0; i < n; i++) any |= (s.cells[slot][i].flags & 2) != 0;
            if (any) for (int i = 0; i < n; i++) s.allowed[i] = s.targets[i].valid && (s.cells[slot][i].flags & 2);
        }
    }
}

// The move list's line for move `slot`: what it does to each Pokemon it reaches (the foes first),
// e.g. "Bronzor x0 · Vaporeon 38-46% · Blastoise x4 74-90%". Empty = nothing to say.
QString BattlePanel::engineRanges(int slot) const
{
    if (slot < 0 || slot > 3) return QString();
    QStringList parts;
    for (int i : foesThenOurs())
    {
        const EngineCell& c = state.cells[slot][i];
        if (!state.targets[i].valid || !(c.flags & 2) || !(c.flags & (1 | 32 | CellBlocked | CellDisguise))) continue;
        QString t = displayName(state.targets[i].species, state.targets[i].nick);
        if (c.flags & (CellBlocked | CellDisguise | CellSub)) { parts << t + " " + engineTag(c); continue; }
        const int e = (c.flags & 32) ? c.eff4 : 4;
        if (e == 0) { parts << t + QString::fromUtf8(" ×0"); continue; }
        if (e == 16) t += QString::fromUtf8(" ×4");
        else if (e == 8) t += QString::fromUtf8(" ×2");
        else if (e == 2) t += QString::fromUtf8(" ×½");
        else if (e == 1) t += QString::fromUtf8(" ×¼");
        if (c.flags & 1)
        {
            if (c.flags & 4) t += " KO";
            else if (c.flags & 16 || c.minPct10 == c.maxPct10) t += QString(" %1%").arg(int(c.maxPct10 / 10.0 + 0.5));
            else t += QString::fromUtf8(" %1–%2%").arg(int(c.minPct10 / 10.0 + 0.5)).arg(int(c.maxPct10 / 10.0 + 0.5));
        }
        parts << t;
    }
    return parts.join(QString::fromUtf8(" · "));
}

// A cell's words when a substitute or Disguise is in the way (Engine 7): "x2 breaks sub",
// "x½ 40–48% of sub", "blocked" (a status move the substitute stops), "Disguise" (the first hit
// does nothing); else the effectiveness and range as before.
QString BattlePanel::engineTag(const EngineCell& c)
{
    if (c.flags & CellDisguise) return "Disguise";
    if (c.flags & CellBlocked) return "blocked";
    QString eff;
    if (c.flags & 32)
        switch (c.eff4)
        {
        case 16: eff = QString::fromUtf8("\u00d74 "); break;
        case 8: eff = QString::fromUtf8("\u00d72 "); break;
        case 2: eff = QString::fromUtf8("\u00d7\u00bd "); break;
        case 1: eff = QString::fromUtf8("\u00d7\u00bc "); break;
        case 0: return QString::fromUtf8("\u00d70");
        default: break;
        }
    return (eff + subWords(c)).trimmed();
}

QString BattlePanel::subWords(const EngineCell& c)
{
    if (!(c.flags & CellSub) || !(c.flags & 1)) return {};
    if (c.flags & CellBreaks) return "breaks sub";
    const int lo = int(c.minPct10 / 10.0 + 0.5), hi = int(c.maxPct10 / 10.0 + 0.5);
    return lo == hi ? QString("%1% of sub").arg(hi) : QString::fromUtf8("%1\u2013%2% of sub").arg(lo).arg(hi);
}

using namespace PanelStyle;

namespace
{
// x4 units (16 = x4 .. 0 = immune) as the user wants them written (the pixel font draws ½ badly)
QString EffWord(int e)
{
    switch (e)
    {
    case 16: return QString::fromUtf8("×4");
    case 8:  return QString::fromUtf8("×2");
    case 4:  return QString::fromUtf8("×1");
    case 2:  return QString::fromUtf8("×0.5");
    case 1:  return QString::fromUtf8("×0.25");
    case 0:  return QString::fromUtf8("×0");
    default: return QString();
    }
}
QColor EffColour(int e)
{
    return e >= 16 ? QColor(255, 90, 106) : e >= 8 ? Duo::Amber : e == 4 ? Duo::Text : e == 2 ? Duo::Blue : e == 1 ? QColor(120, 140, 230) : Duo::Dim;
}
}

// What the panel may show for move `slot` against panel target `t`: the effectiveness word, the
// damage range (fractions of the target's max HP, lo..hi) and its words. On the engine its own
// numbers (Engine 7: abilities, type changes counted); else the species-type guess for damaging
// moves (no range). Nothing with the new-game setting "no numbers".
BattlePanel::HitInfo BattlePanel::hitInfo(int slot, int t) const
{
    HitInfo h;
    if (slot < 0 || slot > 3 || t < 0 || t >= Targets6 || !state.targets[t].valid) return h;
    if (host.game().gameSettings & NewGameSetup::NoNumbers) return h;
    const Move& mv = state.moves[slot];
    const std::optional<MoveInfo> mi = moveOf(mv.id);
    if (state.engine)
    {
        const EngineCell& c = state.cells[slot][t];
        if (c.flags & (CellBlocked | CellDisguise | CellSub))
        {
            h.shown = true;
            h.pct = engineTag(c);
            h.effCol = Duo::Dim;
            return h;
        }
        if (c.flags & 32) { h.eff = EffWord(c.eff4); h.effCol = EffColour(c.eff4); h.times4 = c.eff4; h.shown = true; }
        if ((c.flags & 1) && !((c.flags & 32) && c.eff4 == 0))
        {
            h.shown = true;
            if (c.flags & 4) h.pct = "KO";
            else if (c.minPct10 == c.maxPct10 || (c.flags & 16)) h.pct = QString("%1%").arg(c.maxPct10 / 10.0, 0, 'f', c.maxPct10 < 100 ? 1 : 0);
            else h.pct = QString::fromUtf8("%1–%2%").arg(int(c.minPct10 / 10.0 + 0.5)).arg(int(c.maxPct10 / 10.0 + 0.5));
            h.lo = c.minPct10 / 1000.0;
            h.hi = c.maxPct10 / 1000.0;
            h.range = h.hi > 0;
        }
        return h;
    }
    if (!mi || mi->category == "status" || mi->power == 0) return h;
    const int e = effectiveness(mi->type, state.targets[t]);
    if (e < 0 || e > 16) return h;
    h.shown = true;
    h.eff = EffWord(e);
    h.effCol = EffColour(e);
    h.times4 = e;
    return h;
}
