/*
    Duotone: who made each battle sprite, shown in the game (GPL-3.0, same as melonDS).
    See SpriteCredits.h.
*/
#include "SpriteCredits.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainterPath>
#include <QRegularExpression>
#include <QStringList>
#include <QTextStream>
#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <tuple>

#include "MenuScreens.h"
#include "PanelStyle.h"

namespace SpriteCredits
{
namespace
{
std::mutex loadMutex;
std::string loadedFrom;
qint64 loadedStamp = -1;
std::map<std::tuple<int, int, int>, Side> credits;   // (species, form, back)
std::map<int, QString> speciesNames;
bool holdOn = true;

// the page: made once per data load (and credits.json), laid out per width
std::vector<PageLine> page;
bool pageMade = false;
struct Laid { qreal y = 0, h = 0; };
std::vector<Laid> laid;
qreal laidW = -1, laidUnit = -1, laidH = 0;

QString SpeciesName(int sp)
{
    auto it = speciesNames.find(sp);
    return it != speciesNames.end() ? it->second : QString("#%1").arg(sp);
}
}

bool& HoldEnabled() { return holdOn; }

void Load(const std::string& romDir)
{
    std::lock_guard<std::mutex> lock(loadMutex);
    const QString path = QString::fromStdString(romDir) + "/battle_data.tsv";
    const QFileInfo fi(path);
    const qint64 stamp = fi.exists() ? fi.lastModified().toMSecsSinceEpoch() ^ fi.size() : 0;
    if (romDir == loadedFrom && stamp == loadedStamp) return;
    loadedFrom = romDir;
    loadedStamp = stamp;
    credits.clear();
    speciesNames.clear();
    pageMade = false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    QTextStream in(&f);
    in.setEncoding(QStringConverter::Utf8);
    while (!in.atEnd())
    {
        const QString line = in.readLine();
        if (line.startsWith("S\t"))
        {
            const QStringList c = line.split('\t');
            if (c.size() >= 3) speciesNames[c[1].toInt()] = c[2];
        }
        else if (line.startsWith("V\t"))
        {
            const QStringList c = line.split('\t');
            if (c.size() < 9) continue;
            Side s;
            s.animated = c[4] == "animated";
            s.artists = c[5];
            s.animators = c[6];
            s.shiny = c[7];
            s.confidence = c[8];
            if (c.size() > 9) s.reviewers = c[9];
            if (c.size() > 10) s.earlier = c[10];
            if (c.size() > 11) s.formName = c[11];
            credits[{c[1].toInt(), c[2].toInt(), c[3] == "back" ? 1 : 0}] = s;
        }
    }
}

const Side* Find(int species, int form, bool back)
{
    auto it = credits.find({species, form, back ? 1 : 0});
    return it != credits.end() ? &it->second : nullptr;
}

std::vector<Entry> Entries()
{
    std::vector<Entry> out;
    for (const auto& [key, s] : credits)   // (the map's order: species, form, front before back)
    {
        const int sp = std::get<0>(key), form = std::get<1>(key);
        if (!out.empty() && out.back().species == sp && out.back().form == form) continue;
        out.push_back({sp, form, SpeciesName(sp), s.formName});
    }
    return out;
}

QString Names(const QString& list)
{
    QStringList n;
    for (const QString& s : list.split(';')) if (!s.trimmed().isEmpty()) n << s.trimmed();
    if (n.isEmpty()) return QString();
    if (n.size() == 1) return n[0];
    const QString last = n.takeLast();
    return n.join(", ") + " and " + last;
}

// "Animation by X" with how sure we are; a still side: our idle motion moves it
static QString AnimationLine(const Side& s, bool lower)
{
    QString t;
    if (!s.animated) t = "Movement by Duotone (idle motion)";
    else if (s.animators.isEmpty()) t = "Animation: not known yet";
    else t = "Animation by " + Names(s.animators) + (s.confidence == "likely" ? " (likely)" : "");
    if (lower) t[0] = t[0].toLower();
    return t;
}

static QString SpriteLine(const Side& s)
{
    return "Sprite by " + Names(s.artists) + (s.confidence == "inferred" ? " (from the base form)" : "");
}

Card CardFor(int species, int form, bool back, bool shiny, bool egg)
{
    Card c;
    c.title = "SPRITE CREDITS";
    QString who = egg ? QString("Egg") : SpeciesName(species);
    const Side* s = egg ? nullptr : Find(species, form, back);
    if (s && !s->formName.isEmpty()) who += " · " + s->formName;
    c.subtitle = who + (back ? " · back" : " · front") + (shiny ? " · shiny" : "");
    if (!s)
    {
        c.lines << "Original game sprite";
        c.notes << "Full credits in Settings → More → Credits";
        return c;
    }
    c.ours = true;
    c.lines << SpriteLine(*s) << AnimationLine(*s, false);
    if (shiny) c.lines << "Shiny colours by " + Names(s->shiny.isEmpty() ? s->artists : s->shiny);
    c.notes << "Smogon Sprite Project (X/Y Sprite Project)" << "Full credits in Settings → More → Credits";
    return c;
}

QString PokedexLine(int species, int form)
{
    const Side* s = Find(species, form, false);
    if (!s) return "Original game sprite";
    return SpriteLine(*s) + " · " + AnimationLine(*s, true);
}

// --- the hold card -------------------------------------------------------------------------------

void PaintCard(QPainter& p, const QRectF& anchor, const QRectF& bounds, const Card& c, qreal unit, bool rosa)
{
    const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
    const qreal u = std::max<qreal>(0.5, unit);
    QFont fTitle = p.font(), fSub = p.font(), fLine = p.font(), fNote = p.font();
    PanelStyle::SetGameFont(fTitle, std::max(9, int(15 * u)));
    PanelStyle::SetGameFont(fSub, std::max(9, int(16 * u)));
    PanelStyle::SetGameFont(fLine, std::max(10, int(19 * u)));
    PanelStyle::SetGameFont(fNote, std::max(9, int(14 * u)));
    const qreal pad = 14 * u, gap = 4 * u;
    const qreal maxW = std::min<qreal>(bounds.width() - 2 * pad, 420 * u);
    struct Item { QString s; QFont* f; QColor col; qreal h = 0; };
    std::vector<Item> items;
    items.push_back({c.title, &fTitle, t.youText});
    items.push_back({c.subtitle, &fSub, t.textDim});
    for (const QString& l : c.lines) items.push_back({l, &fLine, t.text});
    for (const QString& l : c.notes) items.push_back({l, &fNote, t.textDim});
    qreal w = 0, h = 0;
    for (Item& it : items)
    {
        const QFontMetricsF fm(*it.f);
        const QRectF b = fm.boundingRect(QRectF(0, 0, maxW, 4000), Qt::TextWordWrap, it.s);
        w = std::max(w, b.width());
        it.h = b.height();
        h += it.h + gap;
    }
    h += 8 * u;   // (the gap before the notes)
    const QSizeF size(w + 2 * pad, h + 2 * pad);
    // beside the sprite: its right side when there's room, else its left; level with its middle
    qreal x = anchor.right() + 10 * u;
    if (x + size.width() > bounds.right()) x = anchor.left() - 10 * u - size.width();
    x = std::clamp(x, bounds.left(), std::max(bounds.left(), bounds.right() - size.width()));
    qreal y = std::clamp(anchor.center().y() - size.height() / 2, bounds.top(), std::max(bounds.top(), bounds.bottom() - size.height()));
    const QRectF card(QPointF(x, y), size);

    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal r = 12 * u;
    QPainterPath path;
    path.addRoundedRect(card, r, r);
    QColor fill = t.surface;
    fill.setAlpha(240);
    p.fillPath(path, fill);
    p.setClipPath(path);
    QLinearGradient g(card.topLeft(), card.topRight());
    g.setColorAt(0, t.frameTop[0]);
    g.setColorAt(0.45, t.frameTop[1]);
    g.setColorAt(1, t.frameTop[2]);
    p.fillRect(QRectF(card.x(), card.y(), card.width(), 3 * u), g);
    p.setClipping(false);
    p.setPen(QPen(t.frame, std::max<qreal>(1.5, 2 * u)));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    qreal ty = card.y() + pad;
    for (size_t i = 0; i < items.size(); i++)
    {
        const Item& it = items[i];
        if (i == 2 + size_t(c.lines.size())) ty += 8 * u;
        p.setFont(*it.f);
        p.setPen(it.col);
        p.drawText(QRectF(card.x() + pad, ty, w + 1, it.h + 1), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, it.s);
        ty += it.h + gap;
    }
    p.restore();
}

// --- the Credits page ----------------------------------------------------------------------------

static QString FindCreditsJson(const std::string& romDir)
{
    const QString rd = QString::fromStdString(romDir);
    const QString app = QCoreApplication::applicationDirPath();
    const QStringList tries = {rd + "/credits.json", rd + "/../credits.json", app + "/credits.json",
                               app + "/../Resources/credits.json", app + "/../credits.json",
                               rd + "/../tools/release/credits.json"};
    for (const QString& f : tries) if (QFileInfo::exists(f)) return f;
    return QString();
}

const std::vector<PageLine>& PageLines(const std::string& romDir)
{
    Load(romDir);
    if (pageMade) return page;
    pageMade = true;
    laidW = -1;
    page.clear();
    auto add = [](int kind, const QString& s) { page.push_back({kind, s}); };

    add(0, "Battle sprites");
    add(3, "Pokémon #650 onwards and the newer forms (Mega Evolutions, Primal Reversions, patterns, "
           "trims ...) are fan-made sprites from the Smogon Sprite Project's X/Y Sprite Project. "
           "The others are the original game's sprites, from your own copy of Black 2. "
           "Hold a Pokémon's sprite (the summary, a battle) to see who made it.");
    std::set<QString> artists, animators, colours, reviewers;
    auto collect = [](std::set<QString>& into, const QString& list) {
        for (const QString& s : list.split(';')) if (!s.trimmed().isEmpty()) into.insert(s.trimmed());
    };
    for (const auto& [key, s] : credits)
    {
        collect(artists, s.artists);
        if (s.animated) collect(animators, s.animators);
        collect(colours, s.shiny);
        collect(reviewers, s.reviewers);
    }
    auto list = [](const std::set<QString>& names) {
        QStringList v(names.begin(), names.end());
        std::sort(v.begin(), v.end(), [](const QString& a, const QString& b) { return a.compare(b, Qt::CaseInsensitive) < 0; });
        return v.join(", ");
    };
    add(1, "The artists");
    if (!artists.empty()) add(2, "Sprites: " + list(artists));
    if (!animators.empty()) add(2, "Animation: " + list(animators));
    if (!colours.empty()) add(2, "Shiny colours: " + list(colours));
    if (!reviewers.empty()) add(3, "Checked by: " + list(reviewers));
    add(3, "Sides that don't move in the original sprite move with Duotone's idle motion. "
           "\"Likely\" = the animator is named only in the project's first chart.");

    add(0, "By Pokémon");
    std::set<std::pair<int, int>> mons;
    for (const auto& [key, s] : credits) mons.insert({std::get<0>(key), std::get<1>(key)});
    for (const auto& [sp, form] : mons)
    {
        const Side* f = Find(sp, form, false);
        const Side* b = Find(sp, form, true);
        const Side* any = f ? f : b;
        add(1, SpeciesName(sp) + (any && !any->formName.isEmpty() ? " · " + any->formName : QString()));
        for (int side = 0; side < 2; side++)
        {
            const Side* s = side ? b : f;
            if (!s) continue;
            QString t = QString(side ? "Back: " : "Front: ") + SpriteLine(*s).mid(0, 1).toLower() + SpriteLine(*s).mid(1)
                      + "; " + AnimationLine(*s, true);
            if (!s->shiny.isEmpty()) t += "; shiny colours by " + Names(s->shiny);
            add(2, t);
        }
        if (any && !any->earlier.isEmpty()) add(3, any->earlier[0].toUpper() + any->earlier.mid(1));
    }

    // the other credits (tools/release/credits.json, copied into every bundle by notices.py)
    const QString cj = FindCreditsJson(romDir);
    QFile f(cj);
    if (!cj.isEmpty() && f.open(QIODevice::ReadOnly))
    {
        const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        for (const QJsonValue& sv : root.value("sections").toArray())
        {
            const QJsonObject sec = sv.toObject();
            add(0, sec.value("heading").toString());
            for (const QJsonValue& iv : sec.value("items").toArray())
            {
                const QJsonObject it = iv.toObject();
                const QString name = it.value("name").toString(), by = it.value("by").toString();
                const QString lic = it.value("licence").toString(), text = it.value("text").toString();
                if (!name.isEmpty())
                {
                    QString l = name;
                    if (!by.isEmpty()) l += " — " + by;
                    if (!lic.isEmpty()) l += " (" + lic + ")";
                    add(2, l);
                    if (!text.isEmpty()) add(3, text);
                }
                else if (!text.isEmpty() && !text.contains("<credits link>"))
                    add(2, QString(text).remove(QRegularExpression(" ?<[a-z ]+>")));
            }
        }
    }
    else
    {
        add(0, "Duotone");
        add(2, "A free fan project. Not affiliated with or endorsed by Nintendo, Game Freak, Creatures or The Pokémon Company.");
        add(2, "melonDS — Arisotura and the melonDS team (GPL-3.0). battler — Jackson Nestelroad (MIT). Pixelbasel — GGBotNet (OFL 1.1).");
    }
    return page;
}

qreal PaintPage(QPainter& p, const QRectF& area, qreal scroll, qreal unit, bool rosa, const std::string& romDir)
{
    // (the text a little in from the clip: the pixel font's first column reaches left of its box)
    const QRectF r = area.adjusted(4 * std::max<qreal>(0.5, unit), 0, -4 * std::max<qreal>(0.5, unit), 0);
    const std::vector<PageLine>& lines = PageLines(romDir);
    const MenuStyle::Theme t = MenuStyle::ForPlayer(rosa);
    const qreal u = std::max<qreal>(0.5, unit);
    QFont fonts[4] = {p.font(), p.font(), p.font(), p.font()};
    PanelStyle::SetGameFont(fonts[0], std::max(11, int(24 * u)));
    PanelStyle::SetGameFont(fonts[1], std::max(10, int(19 * u)));
    PanelStyle::SetGameFont(fonts[2], std::max(9, int(16 * u)));
    PanelStyle::SetGameFont(fonts[3], std::max(9, int(14 * u)));
    const qreal before[4] = {22 * u, 12 * u, 3 * u, 3 * u};
    if (laidW != r.width() || laidUnit != u || laid.size() != lines.size())
    {
        laid.assign(lines.size(), Laid());
        qreal y = 0;
        for (size_t i = 0; i < lines.size(); i++)
        {
            const int k = std::clamp(lines[i].kind, 0, 3);
            if (i) y += before[k];
            const QFontMetricsF fm(fonts[k]);
            const qreal h = fm.boundingRect(QRectF(0, 0, r.width(), 1e6), Qt::TextWordWrap, lines[i].text).height();
            laid[i] = {y, h};
            y += h;
        }
        laidW = r.width();
        laidUnit = u;
        laidH = y;
    }
    p.save();
    p.setClipRect(area);
    for (size_t i = 0; i < lines.size(); i++)
    {
        const qreal y = r.top() + laid[i].y - scroll;
        if (y + laid[i].h < r.top() || y > r.bottom()) continue;
        const int k = std::clamp(lines[i].kind, 0, 3);
        p.setFont(fonts[k]);
        p.setPen(k == 0 ? t.youText : k == 1 ? t.text : k == 2 ? t.text : t.textDim);
        if (k == 0)   // a section: its heading over a line in the player's colour
        {
            QColor line = t.you;
            line.setAlpha(140);
            p.fillRect(QRectF(r.left(), y + laid[i].h + 2 * u, r.width(), std::max<qreal>(1, 2 * u)), line);
        }
        p.drawText(QRectF(r.left(), y, r.width(), laid[i].h + 1), Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop, lines[i].text);
    }
    p.restore();
    return laidH + 8 * u;
}
}
