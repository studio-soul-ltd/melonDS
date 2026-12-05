/*
    Duotone: the Credits & licences page (GPL-3.0, same as melonDS). A local screen on the menu
    framework (MenuScreens.h, docs/MENUS.md "Credits & licences"): nothing of the game's is behind
    it, so it is opened with MenuScreens::openLocal(51) (Options -> More -> Credits, and the old
    Settings page's Credits row; the old page, SpriteCredits::PaintPage, stays as the fallback where
    a menu screen can't come up: in battle, before the map, IRON_NO_MENUS).

    Three tabs:
      Duotone         tools/release/credits.json's sections as cards (name, by, licence, text, link)
      Sprite artists  left: a search field (type letters: the PC's keyboard, or the on-screen
                      letters for a touch / the controller) over every Pokemon / form that has a
                      credit (battle_data.tsv's V lines, SpriteCredits.h); right: the artists A-Z by
                      role, or the picked Pokemon's front / back credits
      Licences        left: every third-party component with its licence's name; right: its notice
                      and the full licence text(s), scrolling

    Where the words come from (never written here, so the page can't drift from the files):
      a player build   the app's bundle (FirstStart::BundleDir): credits.json (this platform's
                       items), THIRD_PARTY_NOTICES.txt (parsed: "-- name [id]" blocks, "crate:"
                       lines) and LICENSES/ (tools/release/notices.py made all three)
      a developer's    the repository's tools/release/: credits.json (items filtered by platform
                       here), components.json and licences/ (found by walking up from the ROM's
                       folder; IRON_CREDITS_DIR = another folder of either layout, tests)
    Without any of them the page still says the two things it must: a fan project not affiliated
    with Nintendo / Game Freak / Creatures / The Pokemon Company, and the app is a modified melonDS.

    Scrolling is in window pixels and smooth: a drag moves the list / text under the finger, a
    flick keeps it rolling (friction e^-2.6t, as the route Pokedex's lists), the wheel and the
    D-pad ease to their target. Sizes are canvas units (c.u()); a phone's touch targets >= 44 units.

    Threads: pad() on the emulator thread, the rest on the GUI thread, all under the battle panel's
    mutex (MenuScreens.h).
*/
#include "MenuScreens.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainterPath>
#include <QRegularExpression>

#include "FirstStart.h"
#include "MenuIcons.h"
#include "PanelStyle.h"
#include "SpriteCredits.h"

using namespace melonDS;
using namespace MenuStyle;

namespace
{
enum Tab : int { TabDuotone = 0, TabArtists, TabLicences, TabCount };
const char* const TabNames[TabCount] = {"Duotone", "Sprite artists", "Licences"};
const char* const TabKeys[TabCount] = {"duotone", "artists", "licences"};
// where the controller is (Sprite artists / Licences): the search field, the list, the right
// pane, the on-screen letters
enum Zone : int { ZField = 0, ZList, ZPane, ZKeys };
const char* const ZoneNames[] = {"field", "list", "pane", "keys"};

// The two lines the page always carries (the bottom strip, every tab)
const char* const FanLine = "A free fan project. Not affiliated with or endorsed by Nintendo, Game Freak, Creatures or The Pokémon Company.";
const char* const EmuLine = "Duotone's app is a modified melonDS (GPL-3.0) by Arisotura and the melonDS team.";

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }
qint64 NowMs() { return QDateTime::currentMSecsSinceEpoch(); }

QFont FontAt(const QPainter& p, const Canvas& c, qreal px)
{
    QFont f = p.font();
    PanelStyle::SetGameFont(f, MenuStyle::FontPx(c, px));   // (a phone: bigger, never under the minimum)
    return f;
}

// A list / text that scrolls smoothly (window pixels)
struct Scroll
{
    qreal pos = 0, target = 0, vel = 0, max = 0;
    qint64 at = 0;
    void reset() { pos = target = vel = 0; }
    void by(qreal d)
    {
        if (!moving()) at = NowMs();   // (the move starts now: step() goes by real time since)
        vel = 0;
        target = std::clamp(target + d, 0.0, std::max<qreal>(0, max));
    }
    void jump(qreal v) { vel = 0; pos = target = std::clamp(v, 0.0, std::max<qreal>(0, max)); }
    bool moving() const { return vel != 0 || std::abs(target - pos) > 0.5; }
    // the movement since the last paint, by real time (a window that paints seldom still arrives)
    void step(qreal slowest)
    {
        const qint64 now = NowMs();
        const qreal dt = std::clamp((now - at) / 1000.0, 0.0, 10.0);
        at = now;
        max = std::max<qreal>(0, max);
        if (vel != 0)
        {
            // (the exact distance of a speed dying off as e^-2.6t, whatever the gap between paints)
            pos += vel * (1 - std::exp(-2.6 * dt)) / 2.6;
            vel *= std::exp(-2.6 * dt);
            if (pos <= 0 || pos >= max || std::abs(vel) < slowest) vel = 0;
            pos = std::clamp(pos, 0.0, max);
            target = pos;
        }
        else
        {
            target = std::clamp(target, 0.0, max);
            if (std::abs(target - pos) > 0.5) pos += (target - pos) * (1 - std::exp(-16 * dt));
            else pos = target;
            pos = std::clamp(pos, 0.0, max);
        }
    }
};

// ---- the data ------------------------------------------------------------------------------------
struct Block   // one piece of a scrolling column
{
    enum Kind { Heading, Card, Note, Dim } kind = Card;
    QString title, tag, sub, text, link;
    bool wide = false;   // a card that takes the whole width (else cards pair up in two columns)
};
struct Mon { int species = 0, form = 0; QString name, formName; };
struct Component
{
    QString name, licence, home, version, how, notice;
    QStringList files;   // licence / copyright files (full paths), read when picked
    bool whole = false;  // the notices file itself (shown as it is)
};

const char* Platform()
{
#if defined(__ANDROID__)
    return "android";
#elif defined(_WIN32)
    return "windows";
#else
    return "mac";
#endif
}

QString ReadText(const QString& path, qint64 limit = 600 * 1024)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    QString s = QString::fromUtf8(f.read(limit));
    s.remove('\r');
    s.remove(QChar(0x0C));   // (the GPL's page breaks)
    s.replace('\t', "    ");
    return s;
}

// The folder with the credits' files and its layout: 1 = a bundle (credits.json,
// THIRD_PARTY_NOTICES.txt, LICENSES/), 2 = the repository's tools/release (credits.json,
// components.json, licences/), 0 = none found.
int FindFiles(const std::string& romDir, QString& dir)
{
    auto kind = [](const QString& d) {
        if (d.isEmpty()) return 0;
        if (QFileInfo::exists(d + "/components.json")) return 2;
        if (QFileInfo::exists(d + "/THIRD_PARTY_NOTICES.txt") || QFileInfo::exists(d + "/credits.json")) return 1;
        return 0;
    };
    QStringList tries;
#ifndef IRON_RELEASE
    if (qEnvironmentVariableIsSet("IRON_CREDITS_DIR")) tries << qEnvironmentVariable("IRON_CREDITS_DIR");   // (tests)
#endif
    tries << FirstStart::BundleDir();
    const QString rd = QString::fromStdString(romDir), app = QCoreApplication::applicationDirPath();
    tries << rd << rd + "/.." << app << app + "/../Resources";
#ifndef IRON_RELEASE
    // a developer's tree: tools/release above the ROM's folder (build/, or a test run's
    // build/test-runs/<name>/rom/) or above the app
    for (const QString& from : {rd, app})
    {
        QDir d(QFileInfo(from).absoluteFilePath());
        for (int up = 0; up < 8; up++)
        {
            tries << d.absoluteFilePath("tools/release");
            if (!d.cdUp()) break;
        }
    }
#endif
    for (const QString& t : tries)
        if (const int k = kind(t)) { dir = QDir(t).absolutePath(); if (t.startsWith("assets:")) dir = t; return k; }
    dir.clear();
    return 0;
}

// credits.json -> blocks (the Duotone tab)
std::vector<Block> CreditBlocks(const QString& dir)
{
    std::vector<Block> out;
    static const QRegularExpression placeholder(" ?<[a-z :./-]+>");
    const QJsonObject root = dir.isEmpty() ? QJsonObject() : QJsonDocument::fromJson(ReadText(dir + "/credits.json").toUtf8()).object();
    for (const QJsonValue& sv : root.value("sections").toArray())
    {
        const QJsonObject sec = sv.toObject();
        std::vector<Block> items;
        for (const QJsonValue& iv : sec.value("items").toArray())
        {
            const QJsonObject it = iv.toObject();
            if (it.contains("platforms"))   // (a bundle's copy is filtered already; the repository's isn't)
            {
                bool mine = false;
                for (const QJsonValue& pv : it.value("platforms").toArray()) mine |= pv.toString() == Platform();
                if (!mine) continue;
            }
            Block b;
            b.title = it.value("name").toString();
            b.tag = it.value("licence").toString();
            b.sub = it.value("by").toString();
            b.text = it.value("text").toString();
            b.link = it.value("link").toString();
            // placeholders filled before a release ("<source link>") never show
            if (b.link.startsWith('<')) b.link.clear();
            if (b.text.contains("<credits link>")) continue;
            b.text.remove(placeholder);
            if (b.title.isEmpty()) { if (b.text.isEmpty()) continue; b.kind = Block::Note; }
            else if (!b.sub.isEmpty()) b.sub = "by " + b.sub;
            items.push_back(b);
        }
        if (items.empty()) continue;
        Block h;
        h.kind = Block::Heading;
        h.title = sec.value("heading").toString();
        out.push_back(h);
        out.insert(out.end(), items.begin(), items.end());
    }
    if (out.empty())   // no file: what must always be said
    {
        out.push_back({Block::Heading, "Duotone"});
        out.push_back({Block::Note, {}, {}, {}, FanLine});
        out.push_back({Block::Note, {}, {}, {}, "You need your own copy of Pokémon Black 2 (US) to play. Duotone contains none of the original game's files."});
        out.push_back({Block::Heading, "Made with"});
        out.push_back({Block::Card, "melonDS", "GPL-3.0", "by Arisotura and the melonDS team", "Duotone's app is a modified melonDS. Its full source is public.",
                       "https://github.com/melonDS-emu/melonDS"});
        out.push_back({Block::Card, "battler", "MIT", "by Jackson Nestelroad", "The battle engine.", "https://github.com/jackson-nestelroad/battler"});
        out.push_back({Block::Card, "Pixelbasel", "SIL Open Font License 1.1", "by GGBotNet", "The pixel font."});
        out.push_back({Block::Note, {}, {}, {}, "Pokémon and all related names are trademarks of Nintendo, Game Freak, Creatures and The Pokémon Company."});
    }
    return out;
}

// The repository's components.json (a developer's build)
std::vector<Component> ComponentsFromRepo(const QString& dir)
{
    std::vector<Component> out;
    const QJsonObject root = QJsonDocument::fromJson(ReadText(dir + "/components.json", 4 << 20).toUtf8()).object();
    for (const QJsonValue& cv : root.value("components").toArray())
    {
        const QJsonObject o = cv.toObject();
        bool mine = false;
        for (const QJsonValue& pv : o.value("platforms").toArray()) mine |= pv.toString() == Platform();
        if (!mine) continue;
        Component c;
        c.name = o.value("name").toString();
        c.licence = o.value("licence").toString();
        c.home = o.value("url").toString();
        c.notice = o.value("notice").toString();
        const QJsonObject ver = o.value("version").toObject();
        c.version = ver.value("all").toString();   // (the per-platform entries name a package, not a version)
        const QString how = o.value("how").toString();
        c.how = how == "static" ? "built into the program" : how == "part" ? "part of melonDS's source, built into the program"
                : how == "dynamic" ? "its own library file(s) beside the program" : how;
        for (const QJsonValue& t : o.value("texts").toArray()) c.files << dir + "/licences/texts/" + t.toString() + ".txt";
        for (const QJsonValue& f : o.value("licence_files").toArray()) c.files << dir + "/licences/" + f.toString();
        out.push_back(c);
    }
    for (const QJsonValue& cv : root.value("credits_only").toArray())
    {
        const QJsonObject o = cv.toObject();
        Component c;
        c.name = o.value("name").toString();
        c.licence = "credit";
        c.home = o.value("url").toString();
        c.notice = o.value("notice").toString();
        static const QRegularExpression placeholder(" ?(Each artist: )?the credits list at <[^>]+>\\.?");
        c.notice.remove(placeholder);
        out.push_back(c);
    }
    Component rust;
    rust.name = "Rust crates (the battle engine's and co-op's libraries)";
    rust.licence = "MIT / Apache-2.0 and others";
    rust.notice = "A player build lists every Rust crate inside the app with its licence files here (tools/release/notices.py "
                  "finds them when the app is packaged). This is a developer's build: run that tool for the list.";
    out.push_back(rust);
    return out;
}

// A bundle's THIRD_PARTY_NOTICES.txt (tools/release/notices.py render()):
//   "-- <name> [<id>]" then indented "Licence: X    Version: Y", "Home:", "In this app:", "Files:",
//   "Licence text: LICENSES/a, LICENSES/b" and the notice's wrapped lines, ended by a blank line;
//   "  crate: <name> <version>  [<licence>]  LICENSES/rust/<dir>/";  "  build: <name> ..."
std::vector<Component> ComponentsFromNotices(const QString& dir)
{
    std::vector<Component> out;
    const QString path = dir + "/THIRD_PARTY_NOTICES.txt";
    const QString all = ReadText(path, 4 << 20);
    if (all.isEmpty()) return out;
    Component whole;
    whole.name = "Everything (the notices file)";
    whole.licence = "THIRD_PARTY_NOTICES.txt";
    whole.files << path;
    whole.whole = true;
    out.push_back(whole);
    const QString lic = dir + "/LICENSES/";
    QStringList builders;
    Component cur;
    bool in = false;
    auto flush = [&]() { if (in) out.push_back(cur); in = false; cur = Component(); };
    static const QRegularExpression head("^-- (.*) \\[[^\\]]+\\]$");
    static const QRegularExpression crate("^  crate: (\\S+) (\\S+)  \\[([^\\]]*)\\]  (.*)$");
    for (const QString& raw : all.split('\n'))
    {
        const QString line = raw.trimmed();
        if (const auto m = head.match(raw); m.hasMatch())
        {
            flush();
            in = true;
            cur.name = m.captured(1);
            continue;
        }
        if (const auto m = crate.match(raw); m.hasMatch())
        {
            flush();
            Component c;
            c.name = m.captured(1) + " " + m.captured(2);
            c.licence = m.captured(3);
            c.how = "a Rust crate inside the app's Rust library";
            QString where = m.captured(4).trimmed();
            if (where.contains(' ')) where = where.left(where.indexOf(' '));   // ("LICENSES/texts/GPL-3.0.txt (ours)")
            if (where.endsWith('/'))
            {
                const QString d = dir + "/" + where;
                const QStringList names = QDir(d).entryList(QDir::Files, QDir::Name);
                for (const QString& n : names) c.files << d + n;
                if (names.size() <= 1)   // (only its README: the standard texts it names)
                    for (const QString& tok : c.licence.split(QRegularExpression("[^A-Za-z0-9.+-]+"), Qt::SkipEmptyParts))
                        if (QFileInfo::exists(lic + "texts/" + tok + ".txt")) c.files << lic + "texts/" + tok + ".txt";
            }
            else if (!where.isEmpty()) c.files << dir + "/" + where;
            out.push_back(c);
            continue;
        }
        if (raw.startsWith("  build: ")) { flush(); builders << line.mid(7); continue; }
        if (!in) continue;
        if (line.isEmpty() || line.startsWith("====")) { flush(); continue; }
        if (line.startsWith("Licence: "))
        {
            const int v = line.indexOf("    Version: ");
            cur.licence = (v < 0 ? line.mid(9) : line.mid(9, v - 9)).trimmed();
            if (v >= 0) cur.version = line.mid(v + 13).trimmed();
        }
        else if (line.startsWith("Home: ")) cur.home = line.mid(6);
        else if (line.startsWith("In this app: ")) cur.how = line.mid(13);
        else if (line.startsWith("Files: ")) {}
        else if (line.startsWith("Licence text: "))
            for (const QString& f : line.mid(14).split(", ", Qt::SkipEmptyParts)) cur.files << dir + "/" + f.trimmed();
        else cur.notice += (cur.notice.isEmpty() ? "" : " ") + line;
    }
    flush();
    for (Component& c : out)
        if (c.licence.isEmpty() && !c.whole) c.licence = "credit";
    if (!builders.isEmpty())
    {
        Component b;
        b.name = "Used only to build (not in the app)";
        b.licence = QString("%1 tools").arg(builders.size());
        b.notice = "Code generators and build scripts: they run while the app is built, their code is not in it.\n\n" + builders.join("\n");
        out.push_back(b);
    }
    return out;
}

// ---- the screen ----------------------------------------------------------------------------------
class MenuCredits : public MenuScreen
{
public:
    bool read(const MenuReader&) override { return true; }

    void opened() override
    {
        tab = TabDuotone;
        zone = ZList;
        query.clear();
        keysOpen = false;
        monSel = -1;
        monCursor = 0;
        licSel = 0;
        keyAt = 0;
        for (Scroll* s : {&sDuotone, &sMons, &sMonPane, &sLics, &sLicPane}) s->reset();
        loaded = false;   // (read the files again: a test may have changed them)
        wheelPane = true;
        grab = Drag();
    }

    // ---- loading (either thread, under the panel's mutex) ---------------------------------------
    void ensure(MenuHost& h)
    {
        if (loaded) return;
        loaded = true;
        layout = FindFiles(h.dataDir(), dir);
        duotone = CreditBlocks(layout ? dir : QString());
        components = layout == 2 ? ComponentsFromRepo(dir) : layout == 1 ? ComponentsFromNotices(dir) : std::vector<Component>();
        if (components.empty())
        {
            Component c;
            c.name = "melonDS";
            c.licence = "GPL-3.0-or-later";
            c.home = "https://github.com/melonDS-emu/melonDS";
            c.notice = QString(EmuLine) + " The licences file (THIRD_PARTY_NOTICES.txt) and the LICENSES folder weren't found beside the app.";
            components.push_back(c);
        }
        SpriteCredits::Load(h.dataDir());
        mons.clear();
        for (const SpriteCredits::Entry& e : SpriteCredits::Entries()) mons.push_back({e.species, e.form, e.name, e.formName});
        // the people, A-Z by what they did
        std::set<QString> roles[4];
        auto collect = [](std::set<QString>& into, const QString& list) {
            for (const QString& s : list.split(';')) if (!s.trimmed().isEmpty()) into.insert(s.trimmed());
        };
        for (const Mon& m : mons)
            for (int back = 0; back < 2; back++)
                if (const SpriteCredits::Side* s = SpriteCredits::Find(m.species, m.form, back))
                {
                    collect(roles[0], s->artists);
                    if (s->animated) collect(roles[1], s->animators);
                    collect(roles[2], s->shiny);
                    collect(roles[3], s->reviewers);
                }
        static const char* const roleNames[4] = {"Sprites", "Animation", "Shiny colours", "Checked by"};
        artists.clear();
        artists.push_back({Block::Heading, "The artists"});
        Block intro;
        intro.kind = Block::Note;
        intro.text = "Pokémon #650 onwards and the newer forms (Mega Evolutions, Primal Reversions, patterns, trims ...) are fan-made sprites "
                     "from the Smogon Sprite Project's X/Y Sprite Project. The others are the original game's sprites, from your own copy of Black 2.";
        artists.push_back(intro);
        for (int r = 0; r < 4; r++)
        {
            if (roles[r].empty()) continue;
            QStringList v(roles[r].begin(), roles[r].end());
            std::sort(v.begin(), v.end(), [](const QString& a, const QString& b) { return a.compare(b, Qt::CaseInsensitive) < 0; });
            Block b;
            b.kind = Block::Card;
            b.wide = true;
            b.title = roleNames[r];
            b.tag = QString("%1 %2").arg(v.size()).arg(v.size() == 1 ? "person" : "people");
            b.text = v.join(", ");
            artists.push_back(b);
        }
        if (mons.empty())
        {
            Block b;
            b.kind = Block::Note;
            b.text = "The sprite credits weren't found (battle_data.tsv has no V lines).";
            artists.push_back(b);
        }
        Block foot;
        foot.kind = Block::Dim;
        foot.text = "Sides that don't move in the original sprite move with Duotone's idle motion. \"Likely\" = the animator is named only in the "
                    "project's first chart. Search a Pokémon on the left for its own credits, or hold its sprite in the summary or a battle.";
        artists.push_back(foot);
        filter();
        docKey = -1;
    }

    // the Pokemon the search field leaves: every one, or the names / forms holding the letters
    // (names that start with them first)
    void filter()
    {
        results.clear();
        const QString q = query.trimmed();
        std::vector<int> rest;
        for (int i = 0; i < int(mons.size()); i++)
        {
            const Mon& m = mons[i];
            if (q.isEmpty() || m.name.startsWith(q, Qt::CaseInsensitive)) results.push_back(i);
            else if ((m.name + " " + m.formName).contains(q, Qt::CaseInsensitive)) rest.push_back(i);
        }
        results.insert(results.end(), rest.begin(), rest.end());
        monCursor = 0;
        sMons.reset();
    }
    void setQuery(const QString& q)
    {
        query = q.left(16);
        filter();
        // the picked Pokemon stays while it is still listed; else the first match shows
        monSel = query.trimmed().isEmpty() || results.empty() ? -1 : results[0];
        sMonPane.reset();
    }
    void pickMon(int resultIndex)
    {
        if (resultIndex < 0 || resultIndex >= int(results.size())) return;
        monCursor = resultIndex;
        if (monSel != results[resultIndex]) sMonPane.reset();
        monSel = results[resultIndex];
        showCursor = true;
    }
    void pickLicence(int i)
    {
        if (components.empty()) return;
        i = std::clamp(i, 0, int(components.size()) - 1);
        if (i != licSel) sLicPane.reset();
        licSel = i;
        showCursor = true;
    }
    void setTab(int t)
    {
        tab = std::clamp(t, 0, int(TabCount) - 1);
        keysOpen = false;
        zone = tab == TabArtists ? ZField : ZList;
        wheelPane = tab != TabArtists;
        grab = Drag();
    }

    // one Pokemon's credits as blocks (the right pane)
    std::vector<Block> monBlocks(const Mon& m) const
    {
        std::vector<Block> out;
        Block h;
        h.kind = Block::Heading;
        h.title = m.name + (m.formName.isEmpty() ? QString() : " · " + m.formName);
        out.push_back(h);
        QString earlier, checked;
        for (int back = 0; back < 2; back++)
        {
            const SpriteCredits::Side* s = SpriteCredits::Find(m.species, m.form, back);
            if (!s) continue;
            const SpriteCredits::Card card = SpriteCredits::CardFor(m.species, m.form, back, !s->shiny.isEmpty(), false);
            Block b;
            b.kind = Block::Card;
            b.title = back ? "Back" : "Front";
            b.tag = s->animated ? "animated" : "still + idle motion";
            b.text = card.lines.join("\n");
            out.push_back(b);
            if (!s->earlier.isEmpty()) earlier = s->earlier;
            if (!s->reviewers.isEmpty()) checked = s->reviewers;
        }
        if (!earlier.isEmpty()) { Block b; b.kind = Block::Dim; b.text = earlier[0].toUpper() + earlier.mid(1) + "."; out.push_back(b); }
        if (!checked.isEmpty()) { Block b; b.kind = Block::Dim; b.text = "Checked by " + SpriteCredits::Names(checked) + "."; out.push_back(b); }
        Block f;
        f.kind = Block::Dim;
        f.text = "From the Smogon Sprite Project (X/Y Sprite Project). Community art used with credit, for a free fan project.";
        out.push_back(f);
        return out;
    }

    // ---- the buttons (emulator thread) ----------------------------------------------------------
    static constexpr int KeyCols = 7, KeyCount = 28;   // A-Z, delete, Done
    static QString keyLabel(int i) { return i < 26 ? QString(QChar('A' + i)) : i == 26 ? QString("⌫") : QString("Done"); }
    void pressKey(int i)
    {
        if (i < 26) setQuery(query + (query.isEmpty() ? QChar('A' + i) : QChar('a' + i)));
        else if (i == 26) setQuery(query.left(query.size() - 1));
        else { keysOpen = false; zone = results.empty() ? ZField : ZList; if (!results.empty()) pickMon(0); }
    }

    void pad(MenuHost& h, const MenuPad& p) override
    {
        ensure(h);
        const qreal stepPx = 90 * lastK;
        if (p.start || p.x) { h.close(); return; }
        if (p.l || p.r) { setTab((tab + (p.r ? 1 : TabCount - 1)) % TabCount); h.redraw(); return; }
        if (tab == TabDuotone)
        {
            if (p.b) { h.close(); return; }
            if (p.dy) sDuotone.by(p.dy * stepPx);
            h.redraw();
            return;
        }
        Scroll& pane = tab == TabArtists ? sMonPane : sLicPane;
        if (zone == ZKeys && tab == TabArtists)
        {
            if (p.b) { keysOpen = false; zone = ZField; }
            else if (p.a) pressKey(keyAt);
            else if (p.dx) keyAt = std::clamp(keyAt + p.dx, keyAt / KeyCols * KeyCols, std::min(KeyCount - 1, keyAt / KeyCols * KeyCols + KeyCols - 1));
            else if (p.dy < 0 && keyAt < KeyCols) { zone = ZField; }
            else if (p.dy) keyAt = std::clamp(keyAt + p.dy * KeyCols, keyAt % KeyCols, KeyCount - KeyCols + keyAt % KeyCols);
            else if (p.y) setQuery(QString());
            h.redraw();
            return;
        }
        if (zone == ZPane)
        {
            wheelPane = true;
            if (p.b || p.dx < 0) zone = tab == TabArtists && (monSel < 0 || results.empty()) ? ZField : ZList;
            else if (p.dy) pane.by(p.dy * stepPx);
            else if (p.y && tab == TabArtists) { setQuery(QString()); zone = ZField; }
            h.redraw();
            return;
        }
        if (p.b) { h.close(); return; }
        if (tab == TabArtists)
        {
            if (p.y) { setQuery(QString()); keysOpen = false; zone = ZField; h.redraw(); return; }   // all the artists again
            if (zone == ZField)
            {
                if (p.a) { keysOpen = !keysOpen; keyAt = 0; if (keysOpen) zone = ZKeys; }
                else if (p.dy > 0) { if (keysOpen) zone = ZKeys; else if (!results.empty()) { zone = ZList; pickMon(monCursor); } }
                else if (p.dx > 0) zone = ZPane;
            }
            else   // the list
            {
                wheelPane = false;
                if (p.dy < 0 && monCursor == 0) zone = ZField;
                else if (p.dy) pickMon(std::clamp(monCursor + p.dy, 0, int(results.size()) - 1));
                else if (p.a || p.dx > 0) zone = ZPane;
            }
        }
        else   // licences: the list
        {
            wheelPane = false;
            zone = ZList;
            if (p.dy) pickLicence(licSel + p.dy);
            else if (p.a || p.dx > 0) zone = ZPane;
        }
        h.redraw();
    }

    // ---- drawing (GUI thread) -------------------------------------------------------------------
    struct Hits
    {
        QRectF tabs[TabCount], close, panel, field, clear, list, pane, all, body;
        std::vector<std::pair<int, QRectF>> rows;   // (result / component index, rect) of the rows drawn
        std::vector<QRectF> keys;
    };

    static void segment(QPainter& p, const Canvas& c, const Theme& t, const QColor& accent, const QRectF& r, const QString& label, bool chosen, qreal px)
    {
        p.save();
        QPainterPath path;
        path.addRoundedRect(r, c.u(12), c.u(12));
        if (chosen)   // (STYLE.md: a chosen tab = the crisp white fill, the accent's bar under it)
        {
            p.fillPath(path, White);
            QPainterPath bar;
            bar.addRoundedRect(QRectF(r.left() + c.u(4), r.bottom() - c.u(7), r.width() - c.u(8), c.u(5)), c.u(2.5), c.u(2.5));
            p.fillPath(bar, accent);
            Font(p, c, px);
            Text(p, r.adjusted(0, -c.u(2), 0, -c.u(2)), Qt::AlignCenter, label, QColor(24, 28, 38));
        }
        else
        {
            p.fillPath(path, t.surfaceRaised);
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
            p.setBrush(Qt::NoBrush);
            p.drawPath(path);
            Font(p, c, px);
            Text(p, r, Qt::AlignCenter, label, t.text);
        }
        p.restore();
    }

    // Blocks laid out in a column `w` wide: each block's rect (y from 0); returns the height.
    qreal layBlocks(QPainter& p, const Canvas& c, const std::vector<Block>& bs, qreal w, bool twoCols, std::vector<QRectF>& out) const
    {
        const QFontMetricsF fTitle(FontAt(p, c, 18)), fSub(FontAt(p, c, 13)), fText(FontAt(p, c, 15)), fHead(FontAt(p, c, 22)), fDim(FontAt(p, c, 13));
        const qreal pad = c.u(14), gap = c.u(10);
        auto wrapH = [](const QFontMetricsF& fm, const QString& s, qreal width) {
            return s.isEmpty() ? 0.0 : fm.boundingRect(QRectF(0, 0, std::max<qreal>(10, width), 1e6), Qt::TextWordWrap, s).height();
        };
        auto cardH = [&](const Block& b, qreal width) {
            qreal hh = pad * 2 + fTitle.height();
            if (!b.sub.isEmpty()) hh += fSub.height() + c.u(2);
            if (!b.text.isEmpty()) hh += wrapH(fText, b.text, width - pad * 2) + c.u(6);
            if (!b.link.isEmpty()) hh += fDim.height() + c.u(4);
            return hh;
        };
        out.assign(bs.size(), QRectF());
        qreal y = 0;
        for (size_t i = 0; i < bs.size();)
        {
            const Block& b = bs[i];
            if (b.kind == Block::Heading)
            {
                if (i) y += c.u(12);
                out[i] = QRectF(0, y, w, fHead.height() + c.u(8));
                y += out[i].height() + gap;
                i++;
            }
            else if (b.kind == Block::Card)
            {
                const bool pair = twoCols && !b.wide && i + 1 < bs.size() && bs[i + 1].kind == Block::Card && !bs[i + 1].wide;
                const qreal cw = twoCols && !b.wide ? (w - gap) / 2 : w;
                const qreal hh = std::max(cardH(b, cw), pair ? cardH(bs[i + 1], cw) : 0.0);
                out[i] = QRectF(0, y, cw, hh);
                if (pair) out[i + 1] = QRectF(cw + gap, y, cw, hh);
                y += hh + gap;
                i += pair ? 2 : 1;
            }
            else if (b.kind == Block::Note)
            {
                out[i] = QRectF(0, y, w, wrapH(fText, b.text, w - pad * 2) + pad * 1.4);
                y += out[i].height() + gap;
                i++;
            }
            else
            {
                out[i] = QRectF(0, y, w, wrapH(fDim, b.text, w - c.u(8)) + c.u(2));
                y += out[i].height() + gap;
                i++;
            }
        }
        return std::max<qreal>(0, y - gap);
    }

    // The blocks in `view` (clipped), scrolled; keeps the scroll's limit
    void paintBlocks(QPainter& p, const Canvas& c, const Theme& t, const QColor& accent, const QRectF& view, const std::vector<Block>& bs, bool twoCols,
                     Scroll& s, qreal headCut = 0) const
    {
        std::vector<QRectF> rects;
        const qreal total = layBlocks(p, c, bs, view.width(), twoCols, rects);
        s.max = std::max<qreal>(0, total - view.height());
        s.step(c.u(20));
        const qreal pad = c.u(14);
        p.save();
        p.setClipRect(view.adjusted(-c.u(4), 0, c.u(4), 0));
        for (size_t i = 0; i < bs.size(); i++)
        {
            const Block& b = bs[i];
            QRectF r = rects[i].translated(view.left(), view.top() - s.pos);
            if (r.bottom() < view.top() || r.top() > view.bottom()) continue;
            if (b.kind == Block::Heading)
            {
                if (i == 0) r.setWidth(r.width() - headCut);   // (a button sits at its right end)
                p.setFont(FontAt(p, c, 22));
                Text(p, r, Qt::AlignLeft | Qt::AlignTop, QFontMetricsF(p.font()).elidedText(b.title, Qt::ElideRight, r.width()), accent);
                QColor line = accent;
                line.setAlpha(120);
                p.fillRect(QRectF(r.left(), r.bottom() - c.u(2), r.width(), std::max<qreal>(1, c.u(2))), line);
            }
            else if (b.kind == Block::Card)
            {
                QPainterPath path;
                path.addRoundedRect(r, c.u(14), c.u(14));
                p.fillPath(path, t.surfaceRaised);
                p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
                p.setBrush(Qt::NoBrush);
                p.drawPath(path);
                const QFont fTitle = FontAt(p, c, 18), fSub = FontAt(p, c, 13), fText = FontAt(p, c, 15), fTag = FontAt(p, c, 12);
                qreal titleRight = r.right() - pad;
                if (!b.tag.isEmpty())   // the licence's name (or a count): a quiet chip at the right
                {
                    const QFontMetricsF fm(fTag);
                    const qreal maxTag = r.width() * 0.55;
                    const QString tag = fm.elidedText(b.tag, Qt::ElideRight, maxTag);
                    const QRectF tr(r.right() - pad - fm.horizontalAdvance(tag) - c.u(16), r.top() + pad - c.u(1), fm.horizontalAdvance(tag) + c.u(16), c.u(22));
                    QPainterPath tp;
                    tp.addRoundedRect(tr, c.u(8), c.u(8));
                    p.fillPath(tp, t.surface);
                    p.setFont(fTag);
                    Text(p, tr, Qt::AlignCenter, tag, t.textDim);
                    titleRight = tr.left() - c.u(8);
                }
                qreal y = r.top() + pad;
                const QFontMetricsF fmT(fTitle), fmS(fSub), fmX(fText);
                p.setFont(fTitle);
                Text(p, QRectF(r.left() + pad, y, titleRight - r.left() - pad, fmT.height()), Qt::AlignLeft | Qt::AlignVCenter,
                     fmT.elidedText(b.title, Qt::ElideRight, titleRight - r.left() - pad), t.text);
                y += fmT.height();
                if (!b.sub.isEmpty())
                {
                    p.setFont(fSub);
                    Text(p, QRectF(r.left() + pad, y + c.u(2), r.width() - pad * 2, fmS.height()), Qt::AlignLeft | Qt::AlignVCenter,
                         fmS.elidedText(b.sub, Qt::ElideRight, r.width() - pad * 2), t.youText);
                    y += fmS.height() + c.u(2);
                }
                if (!b.text.isEmpty())
                {
                    p.setFont(fText);
                    const qreal hh = fmX.boundingRect(QRectF(0, 0, r.width() - pad * 2, 1e6), Qt::TextWordWrap, b.text).height();
                    Text(p, QRectF(r.left() + pad, y + c.u(6), r.width() - pad * 2, hh + 1), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, b.text,
                         b.sub.isEmpty() && b.tag.isEmpty() ? t.text : mixText(t));
                    y += hh + c.u(6);
                }
                if (!b.link.isEmpty())
                {
                    p.setFont(fSub);
                    Text(p, QRectF(r.left() + pad, y + c.u(4), r.width() - pad * 2, fmS.height()), Qt::AlignLeft | Qt::AlignVCenter,
                         fmS.elidedText(b.link, Qt::ElideMiddle, r.width() - pad * 2), t.textDim);
                }
            }
            else if (b.kind == Block::Note)
            {
                QPainterPath path;
                path.addRoundedRect(r, c.u(12), c.u(12));
                p.fillPath(path, t.surfaceBand);
                p.fillRect(QRectF(r.left(), r.top() + c.u(10), std::max<qreal>(2, c.u(4)), r.height() - c.u(20)), accent);
                p.setFont(FontAt(p, c, 15));
                Text(p, r.adjusted(pad, 0, -pad, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, b.text, t.text);
            }
            else
            {
                p.setFont(FontAt(p, c, 13));
                Text(p, r.adjusted(c.u(4), 0, -c.u(4), 0), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, b.text, t.textDim);
            }
        }
        p.restore();
        scrollBar(p, c, t, QRectF(view.right() + c.u(6), view.top(), c.u(4), view.height()), s, view.height());
    }
    static QColor mixText(const Theme& t)   // a card's body text: a little softer than its title
    {
        return QColor((t.text.red() * 3 + t.textDim.red()) / 4, (t.text.green() * 3 + t.textDim.green()) / 4, (t.text.blue() * 3 + t.textDim.blue()) / 4);
    }
    static void scrollBar(QPainter& p, const Canvas& c, const Theme& t, const QRectF& track, const Scroll& s, qreal viewH)
    {
        if (s.max <= 0) return;
        const qreal bh = std::max(c.u(24), track.height() * viewH / (viewH + s.max));
        const qreal by = track.top() + (track.height() - bh) * (s.pos / s.max);
        QPainterPath bp;
        bp.addRoundedRect(QRectF(track.left(), by, track.width(), bh), c.u(2), c.u(2));
        p.fillPath(bp, t.textDim);
    }

    const QImage& monIcon(MenuHost& h, int species)
    {
        auto it = icons.find(species);
        if (it != icons.end()) return it->second;
        QImage img(QString::fromStdString(h.dataDir()) + QString("/icons/%1.png").arg(species));
        if (!img.isNull()) img = img.copy(0, 0, img.width(), std::min(img.height(), img.width())).convertToFormat(QImage::Format_ARGB32);   // (the first frame)
        return icons[species] = img;
    }

    // a list row's card: picked = the player's selection (fill + the travelling rim)
    static void rowCard(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r, bool picked, bool rim)
    {
        QPainterPath path;
        path.addRoundedRect(r, c.u(12), c.u(12));
        if (picked) p.fillPath(path, SelectionFill(r, t));
        else p.fillPath(path, t.surfaceRaised);
        p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        if (picked && rim) DrawSelection(p, path, c.u(3), t, false);
    }

    // the licence text of the picked component: its lines, laid out for a width
    struct Doc
    {
        struct Line { int kind; QString s; };   // 0 text, 1 a heading (a file's name, the component), 2 dim
        std::vector<Line> lines;
        std::vector<qreal> y, hgt;
        qreal total = 0, w = -1, k = -1;
    };
    void buildDoc(int i)
    {
        doc = Doc();
        docKey = i;
        if (i < 0 || i >= int(components.size())) return;
        const Component& cmp = components[i];
        auto add = [&](int kind, const QString& s) { doc.lines.push_back({kind, s}); };
        if (cmp.whole)
        {
            for (const QString& l : ReadText(cmp.files.value(0), 4 << 20).split('\n')) add(l.startsWith("==") ? 2 : 0, l);
            return;
        }
        add(1, cmp.name);
        if (!cmp.licence.isEmpty()) add(0, "Licence: " + cmp.licence);
        if (!cmp.version.isEmpty()) add(2, "Version: " + cmp.version);
        if (!cmp.home.isEmpty()) add(2, cmp.home);
        if (!cmp.how.isEmpty()) add(2, "In this app: " + cmp.how);
        if (!cmp.notice.isEmpty()) { add(0, ""); for (const QString& l : cmp.notice.split('\n')) add(0, l); }
        QString root = dir;
        for (const QString& f : cmp.files)
        {
            QString shown = f.startsWith(root) ? f.mid(root.size() + 1) : QFileInfo(f).fileName();
            add(0, "");
            add(1, shown);
            const QString text = ReadText(f);
            if (text.isEmpty()) { add(2, "(this file wasn't found beside the app)"); continue; }
            QStringList ls = text.split('\n');
            while (!ls.isEmpty() && ls.last().trimmed().isEmpty()) ls.removeLast();
            for (const QString& l : ls) add(0, l);
        }
        if (cmp.files.isEmpty() && cmp.notice.isEmpty()) add(2, "No licence text travels with this entry.");
    }
    void layDoc(QPainter& p, const Canvas& c, qreal w)
    {
        if (doc.w == w && doc.k == c.k) return;
        doc.w = w;
        doc.k = c.k;
        const QFontMetricsF fText(FontAt(p, c, 14)), fHead(FontAt(p, c, 18));
        doc.y.assign(doc.lines.size(), 0);
        doc.hgt.assign(doc.lines.size(), 0);
        qreal y = 0;
        for (size_t i = 0; i < doc.lines.size(); i++)
        {
            const Doc::Line& l = doc.lines[i];
            const QFontMetricsF& fm = l.kind == 1 ? fHead : fText;
            qreal hh;
            if (l.s.trimmed().isEmpty()) hh = fText.height() * 0.6;
            else if (fm.horizontalAdvance(l.s) <= w) hh = fm.height();
            else hh = fm.boundingRect(QRectF(0, 0, w, 1e6), Qt::TextWordWrap, l.s).height();
            doc.y[i] = y;
            doc.hgt[i] = hh;
            y += hh + (l.kind == 1 ? c.u(4) : 0);
        }
        doc.total = y;
    }

    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override
    {
        ensure(h);
        const Theme& t = h.theme();
        const QColor accent = t.youText;   // (no X-menu icon of its own: the player's colour, STYLE.md "Screen accents")
        Hits H;
        lastK = c.k;
        p.setRenderHint(QPainter::Antialiasing);
        Dim(p, QRectF(0, 0, p.device()->width(), p.device()->height()));
        const qreal ox = c.area.center().x() - c.u(c.phone ? 640 : 512), oy = c.top576();
        const qreal E = c.extraH();   // (height past the 576 design: to the body, the strip on the bottom)
        auto at = [&](qreal x, qreal y, qreal w, qreal hh) { return QRectF(ox + c.u(x), oy + c.u(y), c.u(w), c.u(hh)); };
        const QRectF panel = c.phone ? at(64, 16, 1200, 544 + E) : at(18, 18, 988, 540 + E);
        Panel(p, c, panel, t);
        H.panel = panel;
        const qreal L = c.phone ? 88 : 40, R = c.phone ? 1240 : 984;

        // header: the title, the tabs (a phone: the X too)
        const qreal headY = c.phone ? 36 : 38, headH = c.phone ? 48 : 40;
        Font(p, c, 28);
        Text(p, at(L, headY, 360, headH), Qt::AlignLeft | Qt::AlignVCenter, "Credits & licences", accent);
        const qreal tabW = c.phone ? 180 : 150, tabGap = 8, closeW = c.phone ? 56 : 0;
        const qreal tabsRight = R - (c.phone ? closeW + 12 : 0);
        const qreal tabsLeft = tabsRight - TabCount * tabW - (TabCount - 1) * tabGap;
        for (int i = 0; i < TabCount; i++)
        {
            H.tabs[i] = at(tabsLeft + i * (tabW + tabGap), headY, tabW, headH);
            segment(p, c, t, accent, H.tabs[i], TabNames[i], i == tab, c.phone ? 16 : 15);
        }
        if (c.phone)
        {
            H.close = at(R - closeW, headY - 4, closeW, closeW);
            Flat(p, c, H.close, c.u(14), t);
            p.setPen(QPen(t.text, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
            const QRectF x = H.close.adjusted(H.close.width() * 0.32, H.close.height() * 0.32, -H.close.width() * 0.32, -H.close.height() * 0.32);
            p.drawLine(x.topLeft(), x.bottomRight());
            p.drawLine(x.topRight(), x.bottomLeft());
        }

        const qreal bodyTop = headY + headH + (c.phone ? 16 : 14), bodyBottom = (c.phone ? 474 : 470) + E;
        const QRectF body = at(L, bodyTop, R - L, bodyBottom - bodyTop);
        H.body = body;
        const qreal leftW = c.phone ? 430 : 330, colGap = 16;
        const QRectF left = at(L, bodyTop, leftW, bodyBottom - bodyTop);
        const QRectF right = at(L + leftW + colGap, bodyTop, R - L - leftW - colGap, bodyBottom - bodyTop);
        const qreal rowH = c.u(c.phone ? 54 : 46), rowGap = c.u(6);

        auto paneFrame = [&](const QRectF& r) {
            QPainterPath path;
            path.addRoundedRect(r, c.u(14), c.u(14));
            p.fillPath(path, t.surfaceBand);
            if (zone == ZPane && tab != TabDuotone) Focus(p, c, r.adjusted(c.u(4), c.u(4), -c.u(4), -c.u(4)), c.u(12), t);
        };

        if (tab == TabDuotone)
        {
            H.pane = body;
            paintBlocks(p, c, t, accent, body.adjusted(0, 0, -c.u(12), 0), duotone, true, sDuotone);
        }
        else if (tab == TabArtists)
        {
            // the search field
            const QRectF field(left.left(), left.top(), left.width(), c.u(c.phone ? 52 : 44));
            H.field = field;
            Flat(p, c, field, c.u(12), t);
            {
                // a magnifier, drawn (the pixel font has none)
                const qreal m = field.height() * 0.2;
                const QPointF mc(field.left() + c.u(24), field.center().y() - m * 0.2);
                p.setPen(QPen(t.textDim, std::max<qreal>(1.5, c.u(3)), Qt::SolidLine, Qt::RoundCap));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(mc, m, m);
                p.drawLine(mc + QPointF(m * 0.75, m * 0.75), mc + QPointF(m * 1.7, m * 1.7));
                Font(p, c, c.phone ? 18 : 17);
                const QRectF tr = field.adjusted(c.u(46), 0, -c.u(48), 0);
                const bool caret = keysOpen && (NowMs() / 500) % 2 == 0;
                if (query.isEmpty()) Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, keysOpen ? QString(caret ? "|" : "") : QString("Search a Pokémon"), t.textDim);
                else Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, query + (caret ? "|" : ""), t.text);
                if (!query.isEmpty())   // clear: an x at the right end
                {
                    H.clear = QRectF(field.right() - field.height(), field.top(), field.height(), field.height());
                    p.setPen(QPen(t.textDim, std::max<qreal>(1.5, c.u(3)), Qt::SolidLine, Qt::RoundCap));
                    const QRectF x = H.clear.adjusted(H.clear.width() * 0.36, H.clear.height() * 0.36, -H.clear.width() * 0.36, -H.clear.height() * 0.36);
                    p.drawLine(x.topLeft(), x.bottomRight());
                    p.drawLine(x.topRight(), x.bottomLeft());
                }
            }
            if (zone == ZField) Focus(p, c, field, c.u(12), t);

            // the letters (when the field is being typed in), at the bottom of the column
            qreal listBottom = left.bottom();
            if (keysOpen)
            {
                const qreal kg = c.u(6), kw = (left.width() - kg * (KeyCols - 1)) / KeyCols, kh = c.u(c.phone ? 46 : 40);
                const int rows = (KeyCount + KeyCols - 1) / KeyCols;
                const qreal top = left.bottom() - rows * kh - (rows - 1) * kg;
                listBottom = top - c.u(10);
                H.keys.resize(KeyCount);
                for (int i = 0; i < KeyCount; i++)
                {
                    const QRectF kr(left.left() + (i % KeyCols) * (kw + kg), top + (i / KeyCols) * (kh + kg), kw, kh);
                    H.keys[i] = kr;
                    Flat(p, c, kr, c.u(10), t, grab.on && !grab.moved && kr.contains(grab.from));
                    Font(p, c, i < 26 ? 18 : 13);
                    Text(p, kr, Qt::AlignCenter, keyLabel(i), i == 27 ? accent : t.text);
                    if (zone == ZKeys && i == keyAt) Focus(p, c, kr, c.u(10), t);
                }
            }

            // the Pokemon the letters leave
            const QRectF list(left.left(), field.bottom() + c.u(10), left.width() - c.u(10), listBottom - field.bottom() - c.u(10));
            H.list = list;
            const int n = int(results.size());
            sMons.max = std::max<qreal>(0, n * (rowH + rowGap) - rowGap - list.height());
            if (showCursor && n)   // (the controller's row stays in view)
            {
                const qreal top = monCursor * (rowH + rowGap);
                if (top < sMons.target) sMons.by(top - sMons.target);
                else if (top + rowH > sMons.target + list.height()) sMons.by(top + rowH - list.height() - sMons.target);
            }
            sMons.step(c.u(20));
            p.save();
            p.setClipRect(list.adjusted(-c.u(6), 0, c.u(6), 0));
            for (int i = 0; i < n; i++)
            {
                const QRectF r(list.left(), list.top() + i * (rowH + rowGap) - sMons.pos, list.width(), rowH);
                if (r.bottom() < list.top() || r.top() > list.bottom()) continue;
                const Mon& m = mons[results[i]];
                const bool picked = results[i] == monSel;
                rowCard(p, c, t, r, picked, zone == ZList);
                if (const QImage& ic = monIcon(h, m.species); !ic.isNull()) MenuIcons::Draw(p, QRectF(r.left() + c.u(6), r.top() + c.u(2), c.u(40), r.height() - c.u(6)), ic);
                const QRectF tr = r.adjusted(c.u(54), 0, -c.u(10), 0);
                if (m.formName.isEmpty())
                {
                    Font(p, c, 17);
                    Text(p, tr, Qt::AlignLeft | Qt::AlignVCenter, m.name, t.text);
                }
                else
                {
                    Font(p, c, 17);
                    Text(p, QRectF(tr.left(), r.center().y() - c.u(21), tr.width(), c.u(22)), Qt::AlignLeft | Qt::AlignBottom, m.name, t.text);
                    Font(p, c, 12);
                    Text(p, QRectF(tr.left(), r.center().y() + c.u(2), tr.width(), c.u(18)), Qt::AlignLeft | Qt::AlignTop,
                         QFontMetricsF(p.font()).elidedText(m.formName, Qt::ElideRight, tr.width()), picked ? t.text : t.textDim);
                }
                H.rows.push_back({i, r.intersected(list)});
            }
            p.restore();
            if (n == 0)
            {
                Font(p, c, 15);
                Text(p, list.adjusted(c.u(8), c.u(8), -c.u(8), 0), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                     mons.empty() ? QString("No sprite credits were found.")
                                  : QString("No Pokémon with a fan-made sprite matches \"%1\". #1–649 use the original game's sprites.").arg(query),
                     t.textDim);
            }
            scrollBar(p, c, t, QRectF(left.right() - c.u(4), list.top(), c.u(4), list.height()), sMons, list.height());

            // the right pane: the artists by role, or the picked Pokemon
            paneFrame(right);
            H.pane = right;
            QRectF view = right.adjusted(c.u(16), c.u(14), -c.u(22), -c.u(12));
            if (monSel >= 0 && monSel < int(mons.size()))
            {
                // back to everyone: a button over the Pokemon's credits
                const qreal bw = c.u(c.phone ? 150 : 130);
                H.all = QRectF(view.right() - bw, right.top() + c.u(8), bw, c.u(c.phone ? 46 : 36));
                // (the heading's first line is elided short of the button; lower blocks pass under nothing: it is at the top)
                view.setTop(view.top() + (c.phone ? c.u(10) : 0));
                paintBlocks(p, c, t, accent, view, monBlocks(mons[monSel]), view.width() > c.u(520), sMonPane, bw + c.u(10));
                Flat(p, c, H.all, c.u(10), t);
                Font(p, c, 14);
                Text(p, H.all, Qt::AlignCenter, "All artists", t.text);
            }
            else paintBlocks(p, c, t, accent, view, artists, false, sMonPane);
        }
        else   // licences
        {
            const QRectF list(left.left(), left.top(), left.width() - c.u(10), left.height());
            H.list = list;
            const int n = int(components.size());
            licSel = std::clamp(licSel, 0, std::max(0, n - 1));
            sLics.max = std::max<qreal>(0, n * (rowH + rowGap) - rowGap - list.height());
            if (showCursor && n)
            {
                const qreal top = licSel * (rowH + rowGap);
                if (top < sLics.target) sLics.by(top - sLics.target);
                else if (top + rowH > sLics.target + list.height()) sLics.by(top + rowH - list.height() - sLics.target);
            }
            sLics.step(c.u(20));
            p.save();
            p.setClipRect(list.adjusted(-c.u(6), 0, c.u(6), 0));
            for (int i = 0; i < n; i++)
            {
                const QRectF r(list.left(), list.top() + i * (rowH + rowGap) - sLics.pos, list.width(), rowH);
                if (r.bottom() < list.top() || r.top() > list.bottom()) continue;
                const Component& cmp = components[i];
                const bool picked = i == licSel;
                rowCard(p, c, t, r, picked, zone == ZList);
                const QRectF tr = r.adjusted(c.u(14), 0, -c.u(10), 0);
                // (the long names carry a note in brackets: the list shows the name before it)
                QString name = cmp.name;
                if (const int b = name.indexOf(" ("); b > 0) name = name.left(b);
                Font(p, c, 16);
                Text(p, QRectF(tr.left(), r.center().y() - c.u(21), tr.width(), c.u(22)), Qt::AlignLeft | Qt::AlignBottom,
                     QFontMetricsF(p.font()).elidedText(name, Qt::ElideRight, tr.width()), t.text);
                Font(p, c, 12);
                Text(p, QRectF(tr.left(), r.center().y() + c.u(2), tr.width(), c.u(18)), Qt::AlignLeft | Qt::AlignTop,
                     QFontMetricsF(p.font()).elidedText(cmp.licence, Qt::ElideRight, tr.width()), picked ? t.text : t.youText);
                H.rows.push_back({i, r.intersected(list)});
            }
            p.restore();
            scrollBar(p, c, t, QRectF(left.right() - c.u(4), list.top(), c.u(4), list.height()), sLics, list.height());

            // the picked component's notice and full licence text
            paneFrame(right);
            H.pane = right;
            const QRectF view = right.adjusted(c.u(16), c.u(12), -c.u(22), -c.u(12));
            if (docKey != licSel) buildDoc(licSel);
            layDoc(p, c, view.width());
            sLicPane.max = std::max<qreal>(0, doc.total - view.height());
            sLicPane.step(c.u(20));
            p.save();
            p.setClipRect(view);
            const QFont fText = FontAt(p, c, 14), fHead = FontAt(p, c, 18);
            // (the lines in view: found by halving, a licence is hundreds of lines)
            const auto first = std::upper_bound(doc.y.begin(), doc.y.end(), sLicPane.pos) - doc.y.begin();
            for (size_t i = first > 0 ? size_t(first - 1) : 0; i < doc.lines.size(); i++)
            {
                const qreal y = view.top() + doc.y[i] - sLicPane.pos;
                if (y > view.bottom()) break;
                const Doc::Line& l = doc.lines[i];
                if (l.s.isEmpty()) continue;
                p.setFont(l.kind == 1 ? fHead : fText);
                Text(p, QRectF(view.left(), y, view.width(), doc.hgt[i] + 1), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, l.s,
                     l.kind == 1 ? accent : l.kind == 2 ? t.textDim : t.text);
            }
            p.restore();
            scrollBar(p, c, t, QRectF(right.right() - c.u(12), view.top(), c.u(4), view.height()), sLicPane, view.height());
        }
        showCursor = false;

        // the bottom: what must always be said, the keys, Close
        const QString strip = tab == TabLicences ? QString(EmuLine) + " Pokémon is a trademark of Nintendo, Game Freak, Creatures and The Pokémon Company."
                                                 : QString(FanLine);
        auto stripText = [&](const QRectF& r) {
            p.save();
            QPainterPath path;
            path.addRoundedRect(r, c.u(14), c.u(14));
            p.fillPath(path, t.surfaceRaised);
            Font(p, c, 13);
            Text(p, r.adjusted(c.u(14), c.u(4), -c.u(14), -c.u(4)), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, strip, t.text);
            p.restore();
        };
        if (c.phone) stripText(at(L, 488 + E, R - L, 52));
        else
        {
            stripText(at(L, 490 + E, 560, 46));
            Font(p, c, 11);
            const QString keys = tab == TabDuotone ? "↑↓ scroll · L / R tabs · B back"
                                 : tab == TabArtists ? (keysOpen ? "type a name · Enter done · Y all artists" : "↑↓ choose · A search / read · Y all artists · L / R tabs · B back")
                                                     : "↑↓ choose · A / → read · ← list · L / R tabs · B back";
            Text(p, at(L + 574, 490 + E, 250, 46), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, keys, t.textDim);
            H.close = at(R - 120, 490 + E, 120, 46);
            Flat(p, c, H.close, c.u(14), t);
            Font(p, c, 16);
            Text(p, H.close, Qt::AlignCenter, "Close", t.text);
        }
        if (keep) hits = H;
    }

    bool animating() override
    {
        return sDuotone.moving() || sMons.moving() || sMonPane.moving() || sLics.moving() || sLicPane.moving() || (tab == TabArtists && keysOpen);
    }

    // ---- touch (GUI thread) ---------------------------------------------------------------------
    struct Drag
    {
        bool on = false, moved = false;
        QPointF from;
        Scroll* s = nullptr;
        qreal start = 0;
        // the finger's last places (for the flick's speed)
        struct Sample { qint64 ms; qreal y; } samples[6] = {};
        int count = 0;
    };
    Scroll* scrollAt(const QPointF& at)
    {
        if (tab == TabDuotone) return hits.body.contains(at) ? &sDuotone : nullptr;
        if (hits.pane.contains(at)) return tab == TabArtists ? &sMonPane : &sLicPane;
        if (hits.list.contains(at)) return tab == TabArtists ? &sMons : &sLics;
        return nullptr;
    }
    void press(MenuHost& h, QPointF at) override
    {
        grab = Drag();
        grab.on = true;
        grab.from = at;
        grab.s = scrollAt(at);
        if (grab.s)
        {
            grab.s->vel = 0;
            grab.s->target = grab.s->pos;   // (a touch stops a rolling list)
            grab.start = grab.s->pos;
            wheelPane = hits.pane.contains(at);
        }
        h.redraw();
    }
    void drag(MenuHost& h, QPointF from, QPointF to) override
    {
        if (!grab.on || !grab.s) return;
        const qreal dy = to.y() - from.y();
        if (!grab.moved && std::abs(dy) < std::max<qreal>(6, 8 * lastK)) return;
        grab.moved = true;
        grab.s->jump(grab.start - dy);
        const qint64 now = NowMs();
        if (grab.count < 6) grab.samples[grab.count++] = {now, to.y()};
        else { std::copy(grab.samples + 1, grab.samples + 6, grab.samples); grab.samples[5] = {now, to.y()}; }
        h.redraw();
    }
    void wheel(MenuHost& h, int steps) override
    {
        Scroll* s = tab == TabDuotone ? &sDuotone : tab == TabArtists ? (wheelPane ? &sMonPane : &sMons) : (wheelPane ? &sLicPane : &sLics);
        s->by(steps * 60 * lastK);
        h.redraw();
    }

    void lift(MenuHost& h, QPointF from, QPointF to) override
    {
        const Drag d = grab;
        grab = Drag();
        h.redraw();
        if (d.moved && d.s)
        {
            // a flick: the finger's speed over its last ~0.12 s keeps the list rolling (not when it
            // rested before lifting)
            const qint64 now = NowMs();
            const Drag::Sample& last = d.samples[std::max(0, d.count - 1)];
            flick = QJsonObject{{"samples", d.count}, {"rest_ms", int(now - last.ms)}, {"span_ms", int(last.ms - d.samples[0].ms)}};   // (tests)
            if (d.count >= 2 && now - last.ms < 150)
                for (int i = 0; i < d.count - 1; i++)
                {
                    if (last.ms - d.samples[i].ms > 120 && i < d.count - 2) continue;
                    const qreal dt = std::max<qreal>(8, last.ms - d.samples[i].ms);
                    const qreal v = -(last.y - d.samples[i].y) * 1000.0 / dt;
                    if (std::abs(v) > 200 * lastK) { d.s->vel = std::clamp(v, -6000 * lastK, 6000 * lastK); d.s->at = now; }
                    break;
                }
            return;
        }
        const Hits& H = hits;
        auto same = [&](const QRectF& r) { return !r.isEmpty() && r.contains(from) && r.contains(to); };
        for (int i = 0; i < TabCount; i++)
            if (same(H.tabs[i])) { setTab(i); return; }
        if (same(H.close)) { h.close(); return; }
        if (tab == TabArtists)
        {
            if (same(H.clear)) { setQuery(QString()); return; }
            if (same(H.field)) { keysOpen = !keysOpen; keyAt = 0; zone = keysOpen ? ZKeys : ZField; return; }
            if (keysOpen)
                for (int i = 0; i < int(H.keys.size()); i++)
                    if (same(H.keys[i])) { keyAt = i; zone = ZKeys; pressKey(i); return; }
            if (monSel >= 0 && same(H.all)) { monSel = -1; sMonPane.reset(); return; }
            for (const auto& [i, r] : H.rows)
                if (same(r)) { pickMon(i); showCursor = false; zone = ZList; return; }
        }
        else if (tab == TabLicences)
        {
            for (const auto& [i, r] : H.rows)
                if (same(r)) { pickLicence(i); showCursor = false; zone = ZList; return; }
        }
        if (!H.panel.isEmpty() && !H.panel.contains(from) && !H.panel.contains(to)) h.close();   // a tap outside the page
    }

    // The PC's keyboard: while the search field is open its letters type (the key never reaches
    // the DS's buttons); else Esc closes, 1-3 pick a tab, "/" opens the search.
    bool key(MenuHost& h, int qtKey, const QString& text) override
    {
        if (tab == TabArtists && keysOpen)
        {
            if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) { pressKey(27); h.redraw(); return true; }
            if (qtKey == Qt::Key_Escape) { keysOpen = false; zone = ZField; h.redraw(); return true; }
            if (qtKey == Qt::Key_Backspace) { setQuery(query.left(query.size() - 1)); h.redraw(); return true; }
            if (text.size() == 1 && (text[0].isLetter() || text[0] == ' ' || text[0] == '-' || text[0] == '.' || text[0] == '\''))
            {
                setQuery(query + (query.isEmpty() ? text[0].toUpper() : text[0]));
                h.redraw();
                return true;
            }
            return false;
        }
        if (qtKey == Qt::Key_Escape) { h.close(); return true; }
        const int digit = text.size() == 1 && text[0].isDigit() ? text[0].digitValue() : -1;
        if (digit >= 1 && digit <= TabCount) { setTab(digit - 1); h.redraw(); return true; }
        if (text == "/") { setTab(TabArtists); keysOpen = true; keyAt = 0; zone = ZKeys; h.redraw(); return true; }
        return false;
    }

    // ---- control port ---------------------------------------------------------------------------
    QJsonObject state() const override
    {
        QJsonArray tabs, rows, keys, res, lics, detail;
        for (int i = 0; i < TabCount; i++) tabs.append(QJsonObject{{"key", TabKeys[i]}, {"name", TabNames[i]}, {"rect", RectJson(hits.tabs[i])}});
        for (const auto& [i, r] : hits.rows) rows.append(QJsonObject{{"index", i}, {"rect", RectJson(r)}});
        for (int i = 0; i < int(hits.keys.size()); i++) keys.append(QJsonObject{{"key", keyLabel(i)}, {"rect", RectJson(hits.keys[i])}});
        for (int i = 0; i < int(results.size()) && i < 40; i++)
        {
            const Mon& m = mons[results[i]];
            res.append(QJsonObject{{"species", m.species}, {"form", m.form}, {"name", m.name}, {"form_name", m.formName}});
        }
        for (const Component& c : components) lics.append(QJsonObject{{"name", c.name}, {"licence", c.licence}, {"files", c.files.size()}});
        QJsonObject o{{"tab", TabKeys[tab]}, {"tabs", tabs}, {"zone", ZoneNames[zone]}, {"query", query}, {"keys_open", keysOpen}, {"keys", keys},
                      {"results", res}, {"result_count", int(results.size())}, {"pokemon", int(mons.size())}, {"rows", rows},
                      {"components", lics}, {"licence", licSel}, {"layout", layout == 1 ? "bundle" : layout == 2 ? "repo" : "none"}, {"dir", dir},
                      {"field", RectJson(hits.field)}, {"clear", RectJson(hits.clear)}, {"list", RectJson(hits.list)}, {"pane", RectJson(hits.pane)},
                      {"all", RectJson(hits.all)}, {"close", RectJson(hits.close)}, {"panel", RectJson(hits.panel)}, {"strip", tab == TabLicences ? EmuLine : FanLine}};
        if (monSel >= 0 && monSel < int(mons.size()))
        {
            const Mon& m = mons[monSel];
            for (const Block& b : monBlocks(m)) detail.append(QJsonObject{{"title", b.title}, {"tag", b.tag}, {"text", b.text}});
            o["picked"] = QJsonObject{{"species", m.species}, {"form", m.form}, {"name", m.name}, {"form_name", m.formName}, {"blocks", detail}};
        }
        QJsonArray duo;
        for (const Block& b : duotone)
            duo.append(QJsonObject{{"kind", b.kind == Block::Heading ? "heading" : b.kind == Block::Card ? "card" : "note"}, {"title", b.title},
                                   {"tag", b.tag}, {"sub", b.sub}, {"text", b.text}});
        o["duotone"] = duo;
        const Scroll& pane = tab == TabDuotone ? sDuotone : tab == TabArtists ? sMonPane : sLicPane;
        const Scroll& list = tab == TabArtists ? sMons : sLics;
        o["scroll"] = QJsonObject{{"pos", pane.pos}, {"max", pane.max}, {"moving", pane.moving()}};
        o["list_scroll"] = QJsonObject{{"pos", list.pos}, {"max", list.max}, {"moving", list.moving()}};
        o["flick"] = flick;   // the last drag that was let go: its samples, how long the finger rested before lifting
        if (tab == TabLicences)
        {
            QString head;
            for (size_t i = 0; i < doc.lines.size() && i < 12; i++) head += doc.lines[i].s + "\n";
            o["text"] = QJsonObject{{"lines", int(doc.lines.size())}, {"height", doc.total}, {"head", head}};
        }
        return o;
    }

    // menu_act: {"act": "tab", "to": n | key}, {"act": "search", "text": "viv"}, {"act": "pick",
    // "index": n} (a result) or {"species", "form"}, {"act": "all"}, {"act": "licence", "index": n |
    // "name": "..."}, {"act": "scroll", "by": px | "to": px}, {"act": "keys", "on": bool}, {"act": "back"}
    QString act(MenuHost& h, const QJsonObject& a) override
    {
        ensure(h);
        const QString what = a["act"].toString();
        h.redraw();
        if (what == "back") { h.close(); return {}; }
        if (what == "tab")
        {
            const QJsonValue v = a["to"];
            for (int i = 0; i < TabCount; i++)
                if ((v.isDouble() && v.toInt() == i) || (v.isString() && v.toString() == TabKeys[i])) { setTab(i); return {}; }
            return "no such tab";
        }
        if (what == "search") { setTab(TabArtists); setQuery(a["text"].toString()); return {}; }
        if (what == "keys") { setTab(TabArtists); keysOpen = a["on"].toBool(true); keyAt = 0; zone = keysOpen ? ZKeys : ZField; return {}; }
        if (what == "all") { setTab(TabArtists); setQuery(QString()); return {}; }
        if (what == "pick")
        {
            if (tab != TabArtists) setTab(TabArtists);
            int at = a.contains("index") ? a["index"].toInt() : -1;
            if (a.contains("species"))
                for (int i = 0; i < int(results.size()); i++)
                    if (mons[results[i]].species == a["species"].toInt() && mons[results[i]].form == a["form"].toInt()) at = i;
            if (at < 0 || at >= int(results.size())) return "no such Pokémon in the list";
            pickMon(at);
            zone = ZList;
            return {};
        }
        if (what == "licence")
        {
            setTab(TabLicences);
            int at = a.contains("index") ? a["index"].toInt() : -1;
            if (a.contains("name"))
                for (int i = 0; i < int(components.size()); i++)
                    if (components[i].name.startsWith(a["name"].toString(), Qt::CaseInsensitive)) { at = i; break; }
            if (at < 0 || at >= int(components.size())) return "no such component";
            pickLicence(at);
            return {};
        }
        if (what == "scroll")
        {
            Scroll& s = tab == TabDuotone ? sDuotone : tab == TabArtists ? sMonPane : sLicPane;
            if (a.contains("to")) s.jump(a["to"].toDouble());
            else s.by(a["by"].toDouble());
            return {};
        }
        return "unknown act (tab, search, pick, all, licence, scroll, keys, back)";
    }

private:
    // the data
    bool loaded = false;
    int layout = 0;       // 1 a bundle, 2 the repository's tools/release, 0 nothing found
    QString dir;
    std::vector<Block> duotone, artists;
    std::vector<Mon> mons;
    std::vector<Component> components;
    std::map<int, QImage> icons;
    // what shows
    int tab = TabDuotone, zone = ZList;
    QString query;
    bool keysOpen = false;
    int keyAt = 0;
    std::vector<int> results;   // indexes into mons
    int monSel = -1, monCursor = 0, licSel = 0;
    Scroll sDuotone, sMons, sMonPane, sLics, sLicPane;
    bool showCursor = false;    // the next paint brings the controller's row into view
    bool wheelPane = true;      // the wheel turns the right pane (else the list): the one last touched
    Doc doc;
    int docKey = -1;
    qreal lastK = 1;
    Hits hits;
    Drag grab;
    QJsonObject flick;
};
}  // namespace

DUO_MENU_SCREEN(51, "credits", MenuCredits);
