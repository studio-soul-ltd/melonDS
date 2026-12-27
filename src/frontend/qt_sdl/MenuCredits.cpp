/*
    Duotone: the Credits & licences page (GPL-3.0, same as melonDS). What it is and how its files
    divide it: MenuCredits.h. Here: the data, the buttons, touch and keys, the control port.
*/
#include "MenuCredits.h"

#include <map>
#include <set>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

#include "FirstStart.h"
#include "SpriteCredits.h"

namespace CreditsScreen
{
const char* const FanLine = "A free fan project. Not affiliated with or endorsed by Nintendo, Game Freak, Creatures or The Pokémon Company.";
const char* const EmuLine = "Duotone's app is a modified melonDS (GPL-3.0) by Arisotura and the melonDS team.";

namespace
{
const char* const TabKeys[TabCount] = {"duotone", "artists", "licences"};
const char* const ZoneNames[] = {"field", "list", "pane", "keys"};

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }

// ---- the data ------------------------------------------------------------------------------------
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

// What a block's row leaves out is what its card says; one without a name goes by its words. The line at the
// page's foot isn't a row too
void AsRow(Block& b)
{
    if (b.row.name.isEmpty()) b.row.name = b.title.isEmpty() ? b.text : b.title;
    if (b.row.value.isEmpty()) b.row.value = b.sub.startsWith("by ") ? b.sub.mid(3) : b.sub;
    if (b.row.licence.isEmpty()) b.row.licence = b.tag;
    if (b.row.help.isEmpty()) b.row.help = b.text;
    if (b.text == FanLine) b.row.shown = false;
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
            const QJsonObject row = it.value("row").toObject();
            b.row = {row.value("name").toString(), row.value("value").toString(), row.value("licence").toString(), row.value("help").toString(),
                     it.value("row") != QJsonValue(false)};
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
    for (Block& b : out) AsRow(b);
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
}  // namespace

// ---- the screen ----------------------------------------------------------------------------------
void MenuCredits::opened()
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
    signs.clear();
    loaded = false;   // (read the files again: a test may have changed them)
    wheelPane = true;
    grab = Drag();
}

void MenuCredits::ensure(MenuHost& h)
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
    duoLines.clear();
    for (const Block& b : duotone)
        if (b.row.shown && (b.kind != Block::Heading || b.title != TabNames[TabDuotone])) duoLines.push_back({&b, b.kind == Block::Heading});
    duoSel = -1;
    choose(0);
    spritesOf = columnOf.first = -1;
}

void MenuCredits::filter()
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

void MenuCredits::setQuery(const QString& q)
{
    query = q.left(16);
    filter();
    // the picked Pokemon stays while it is still listed; else the first match shows
    monSel = query.trimmed().isEmpty() || results.empty() ? -1 : results[0];
    sMonPane.reset();
}

void MenuCredits::pickMon(int resultIndex)
{
    if (resultIndex < 0 || resultIndex >= int(results.size())) return;
    monCursor = resultIndex;
    if (monSel != results[resultIndex]) sMonPane.reset();
    monSel = results[resultIndex];
    showCursor = true;
}

void MenuCredits::pickLicence(int i)
{
    if (components.empty()) return;
    i = std::clamp(i, 0, int(components.size()) - 1);
    if (i != licSel) sLicPane.reset();
    licSel = i;
    showCursor = true;
}

void MenuCredits::setTab(int t)
{
    tab = std::clamp(t, 0, int(TabCount) - 1);
    keysOpen = false;
    zone = tab == TabArtists ? ZField : ZList;
    wheelPane = tab != TabArtists;
    grab = Drag();
}

std::vector<Block> MenuCredits::monBlocks(const Mon& m) const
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

void MenuCredits::allArtists()
{
    setQuery(QString());
    keysOpen = false;
    zone = ZField;
}

void MenuCredits::pressKey(int i)
{
    if (i < 26) setQuery(query + (query.isEmpty() ? QChar('A' + i) : QChar('a' + i)));
    else if (i == 26) setQuery(query.left(query.size() - 1));
    else { keysOpen = false; zone = results.empty() ? ZField : ZList; if (!results.empty()) pickMon(0); }
}

void MenuCredits::pad(MenuHost& h, const MenuPad& p)
{
    ensure(h);
    const qreal stepPx = 90 * lastK;
    if (p.start || p.x) { h.close(); return; }
    if (p.l || p.r) { setTab((tab + (p.r ? 1 : TabCount - 1)) % TabCount); h.redraw(); return; }
    if (tab == TabDuotone)
    {
        if (p.b) { h.close(); return; }
        if (p.dy && duo) choose(duoSel + p.dy);
        else if (p.dy) sDuotone.by(p.dy * stepPx);
        h.redraw();
        return;
    }
    Scroll& pane = tab == TabArtists ? sMonPane : sLicPane;
    if (zone == ZKeys && tab == TabArtists)
    {
        if (p.b) { keysOpen = false; zone = ZField; }
        else if (p.y) setQuery(QString());
        else if (duo) { if (p.a) pressKey(27); }   // (a computer's keys type: no letters to move on; A is Done)
        else if (p.a) pressKey(keyAt);
        else if (p.dx) keyAt = std::clamp(keyAt + p.dx, keyAt / KeyCols * KeyCols, std::min(KeyCount - 1, keyAt / KeyCols * KeyCols + KeyCols - 1));
        else if (p.dy < 0 && keyAt < KeyCols) { zone = ZField; }
        else if (p.dy) keyAt = std::clamp(keyAt + p.dy * KeyCols, keyAt % KeyCols, KeyCount - KeyCols + keyAt % KeyCols);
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
        if (p.y) { allArtists(); h.redraw(); return; }
        if (zone == ZField)
        {
            if (p.a && keysOpen) keysOpen = false;
            else if (p.a) openSearch(h);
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

void MenuCredits::buildDoc(int i)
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

void MenuCredits::paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    ensure(h);
    if (const RomArt* art = look(h)) { paintLook(p, c, *art, h, keep); return; }
    if (keep) targets = {};
    paintToday(p, c, h, keep);
}

bool MenuCredits::animating()
{
    return sDuotone.moving() || sMons.moving() || sMonPane.moving() || sLics.moving() || sLicPane.moving() || (tab == TabArtists && keysOpen);
}

Scroll* MenuCredits::scrollAt(const QPointF& at)
{
    if (tab == TabDuotone) return hits.body.contains(at) ? &sDuotone : nullptr;
    if (hits.pane.contains(at)) return tab == TabArtists ? &sMonPane : &sLicPane;
    if (hits.list.contains(at)) return tab == TabArtists ? &sMons : &sLics;
    return nullptr;
}

void MenuCredits::press(MenuHost& h, QPointF at)
{
    grab = Drag();
    grab.on = true;
    grab.from = at;
    grab.s = scrollAt(at);
    if (grab.s)
    {
        showCursor = false;   // (the hand has the last word: the picked row doesn't pull the list back)
        grab.s->vel = 0;
        grab.s->target = grab.s->pos;   // (a touch stops a rolling list)
        grab.start = grab.s->pos;
        wheelPane = hits.pane.contains(at);
    }
    targets.press(at);
    h.redraw();
}

void MenuCredits::drag(MenuHost& h, QPointF from, QPointF to)
{
    targets.drag(to);
    if (!grab.on || !grab.s) return;
    const qreal dy = to.y() - from.y();
    if (!grab.moved && std::abs(dy) < std::max<qreal>(6, 8 * lastK)) return;
    grab.moved = true;
    targets.lost();   // (the list follows the finger now: no tap)
    grab.s->jump(grab.start - dy);
    const qint64 now = NowMs();
    if (grab.count < 6) grab.samples[grab.count++] = {now, to.y()};
    else { std::copy(grab.samples + 1, grab.samples + 6, grab.samples); grab.samples[5] = {now, to.y()}; }
    h.redraw();
}

void MenuCredits::wheel(MenuHost& h, int steps)
{
    Scroll* s = tab == TabDuotone ? &sDuotone : tab == TabArtists ? (wheelPane ? &sMonPane : &sMons) : (wheelPane ? &sLicPane : &sLics);
    showCursor = false;
    s->by(steps * 60 * lastK);
    h.redraw();
}

void MenuCredits::lift(MenuHost& h, QPointF from, QPointF to)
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
    QString tapped;
    bool beside;   // a tap outside the page
    if (newPainted())
    {
        beside = targets.at(from).isEmpty() && targets.at(to).isEmpty();
        tapped = targets.lift(to);
    }
    else
    {
        beside = !hits.panel.isEmpty() && !hits.panel.contains(from) && !hits.panel.contains(to);
        for (const auto& [name, r] : todayPlaces())
            if (r.contains(from) && r.contains(to)) { tapped = name; break; }
    }
    if (!tapped.isEmpty()) tap(h, tapped);
    else if (beside) h.close();
}

QString MenuCredits::rowName(int i) const
{
    if (tab == TabArtists) return QString("credits.mon.%1").arg(results[i]);
    return QString(tab == TabDuotone ? "credits.row.%1" : "credits.licence.%1").arg(i);
}

std::vector<std::pair<QString, QRectF>> MenuCredits::todayPlaces() const
{
    std::vector<std::pair<QString, QRectF>> out;
    const auto add = [&](const QString& name, const QRectF& r) { if (!r.isEmpty()) out.emplace_back(name, r); };
    for (int i = 0; i < TabCount; i++) add(QString("credits.tab.%1").arg(i), hits.tabs[i]);
    add("credits.close", hits.close);
    if (tab == TabArtists)
    {
        add("credits.clear", hits.clear);
        add("credits.field", hits.field);
        for (int i = 0; keysOpen && i < int(hits.keys.size()); i++) add(QString("credits.key.%1").arg(i), hits.keys[i]);
        if (monSel >= 0) add("credits.unpick", hits.all);
    }
    if (tab != TabDuotone)
        for (const auto& [i, r] : hits.rows)
            if (i < listCount()) add(rowName(i), r);
    return out;
}

void MenuCredits::tap(MenuHost& h, const QString& name)
{
    const int n = name.section('.', -1).toInt();
    const auto is = [&](const char* what) { return name.startsWith(QString("credits.%1.").arg(what)); };
    if (name == "credits.close") h.close();
    else if (name == "credits.back") { MenuPad b; b.b = true; pad(h, b); }
    else if (name == "credits.clear") setQuery(QString());
    else if (name == "credits.all") allArtists();
    else if (name == "credits.unpick") { monSel = -1; sMonPane.reset(); }
    else if (name == "credits.field")
    {
        if (keysOpen) { keysOpen = false; zone = ZField; }
        else openSearch(h);
    }
    else if (is("tab")) setTab(n);
    else if (is("key")) { keyAt = n; zone = ZKeys; pressKey(n); }
    else if (is("row")) { choose(n); showCursor = false; }
    else if (is("licence")) { pickLicence(n); showCursor = false; zone = ZList; }
    else if (is("mon"))
    {
        const auto at = std::find(results.begin(), results.end(), n);
        if (at == results.end()) return;
        pickMon(int(at - results.begin()));
        showCursor = false;
        zone = ZList;
    }
}

void MenuCredits::lost(MenuHost& h)
{
    grab = Drag();
    targets.lost();
    h.redraw();
}

bool MenuCredits::key(MenuHost& h, int qtKey, const QString& text)
{
    if (typing())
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
    if (text == "/") { setTab(TabArtists); openSearch(h); h.redraw(); return true; }
    return false;
}

bool MenuCredits::numberKey(MenuHost& h, int digit)
{
    if (keysOpen) return false;   // (the search is being typed)
    if (digit < 1 || digit > TabCount) return false;
    setTab(digit - 1);
    h.redraw();
    return true;
}

QJsonObject MenuCredits::state() const
{
    QJsonArray tabs, rows, keys, res, lics, detail;
    const auto at = [&](const QString& name, const QRectF& today) { return RectJson(newPainted() ? targets.rect(name) : today); };
    for (int i = 0; i < TabCount; i++) tabs.append(QJsonObject{{"key", TabKeys[i]}, {"name", TabNames[i]}, {"rect", at(QString("credits.tab.%1").arg(i), hits.tabs[i])}});
    for (const auto& [i, r] : hits.rows) rows.append(QJsonObject{{"index", i}, {"rect", RectJson(r)}});
    for (int i = 0; newPainted() && i < listCount(); i++)
        if (const QRectF r = targets.rect(rowName(i)); !r.isEmpty()) rows.append(QJsonObject{{"index", i}, {"rect", RectJson(r)}});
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
                  {"field", at("credits.field", hits.field)}, {"clear", RectJson(hits.clear)}, {"list", RectJson(hits.list)}, {"pane", RectJson(hits.pane)},
                  {"all", at("credits.all", hits.all)}, {"close", at("credits.close", hits.close)}, {"panel", at("credits.page", hits.panel)}, {"strip", tab == TabLicences ? EmuLine : FanLine}};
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
    o["row"] = duoSel >= 0 ? duoLines[duoSel].block->row.name : QString();   // (the Duotone tab's picked row: the new look)
    o["sprites"] = spritesOf == monSel && !spriteFront.isNull() && !spriteBack.isNull();   // the picked Pokemon's, from the ROM
    o["pressed"] = targets.pressed();
    o["back"] = RectJson(targets.rect("credits.back"));
    o["scroll"] = QJsonObject{{"pos", pane.pos}, {"max", pane.max}, {"moving", pane.moving()}};
    o["list_scroll"] = QJsonObject{{"pos", list.pos}, {"max", list.max}, {"moving", list.moving()}};
    if (newPainted())
    {
        const auto sign = [&](const Scroll& s) { const auto it = signs.find(&s); return it == signs.end() ? QJsonObject{{"shown", false}} : it->second.state(); };
        o["list_sign"] = sign(tab == TabDuotone ? sDuotone : list);
        if (tab != TabDuotone) o["pane_sign"] = sign(pane);
    }
    o["flick"] = flick;   // the last drag that was let go: its samples, how long the finger rested before lifting
    if (tab == TabLicences)
    {
        QString head;
        for (size_t i = 0; i < doc.lines.size() && i < 12; i++) head += doc.lines[i].s + "\n";
        o["text"] = QJsonObject{{"lines", int(doc.lines.size())}, {"height", doc.total}, {"head", head}};
    }
    return o;
}

QString MenuCredits::act(MenuHost& h, const QJsonObject& a)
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
    if (what == "keys") { setTab(TabArtists); if (a["on"].toBool(true)) openSearch(h); return {}; }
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
}  // namespace CreditsScreen

using CreditsScreen::MenuCredits;
DUO_MENU_SCREEN(51, "credits", MenuCredits);
