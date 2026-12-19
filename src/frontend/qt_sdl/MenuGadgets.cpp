/*
    Duotone: what the gadget screens share (GPL-3.0, same as melonDS). MenuGadgets.h.
*/
#include "MenuGadgets.h"

#include <QDateTime>
#include <QFile>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QTextStream>
#include <atomic>
#include <cmath>
#include <mutex>

#include "IronCoop.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;

namespace
{
std::atomic<bool> g_wanted{!qEnvironmentVariableIsSet("IRON_NO_MENU_GADGETS")};
std::atomic<bool> g_finder{false};
std::mutex g_coopMutex;
MenuGadgets::CoopFacts g_coop;
std::string g_partnersFile;
bool g_partnersLoaded = false;
QStringList g_peersNow;          // the peers of the connection up now (each counted once a session)

QColor mix(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

void loadPartners(const std::string& file)
{
    g_coop.partners.clear();
    QFile f(QString::fromStdString(file));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    QTextStream in(&f);
    while (!in.atEnd())
    {
        const QStringList c = in.readLine().split('\t');
        if (c.size() < 4 || c[0].isEmpty()) continue;
        MenuGadgets::Partner p;
        p.name = c[0];
        p.last = c[1].toLongLong();
        p.sessions = c[2].toInt();
        p.battles = c[3].toInt();
        g_coop.partners.push_back(p);
    }
}

void savePartners()
{
    if (g_partnersFile.empty()) return;
    QFile f(QString::fromStdString(g_partnersFile));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) return;
    QTextStream out(&f);
    for (const MenuGadgets::Partner& p : g_coop.partners)
        out << p.name << '\t' << p.last << '\t' << p.sessions << '\t' << p.battles << '\n';
}

// `name` to the top of the list (a new session when `session`)
MenuGadgets::Partner& touchPartner(const QString& name, bool session)
{
    auto& list = g_coop.partners;
    MenuGadgets::Partner p;
    p.name = name;
    for (size_t i = 0; i < list.size(); i++)
        if (list[i].name == name) { p = list[i]; list.erase(list.begin() + i); break; }
    p.last = QDateTime::currentSecsSinceEpoch();
    if (session) p.sessions++;
    list.insert(list.begin(), p);
    if (list.size() > 24) list.resize(24);
    return list.front();
}
}  // namespace

bool MenuGadgetsWanted() { return g_wanted; }
void MenuGadgetsSetWanted(bool on) { g_wanted = on; }

namespace MenuGadgets
{
Frame MakeFrame(const Canvas& c)
{
    Frame f;
    const qreal m = c.u(20), px = c.u(20);
    f.panel = c.phone ? c.safe : c.area.adjusted(m, m, -m, -m);   // (a phone: clear of the cutout and the corners)
    const qreal x = f.panel.left() + px, w = f.panel.width() - 2 * px;
    f.title = QRectF(x, f.panel.top() + c.u(18), w, c.u(40));
    const qreal footH = c.u(c.phone ? 52 : 46), closeW = c.u(c.phone ? 150 : 118), hintsW = c.phone ? 0 : c.u(200);
    f.close = QRectF(f.panel.right() - px - closeW, f.panel.bottom() - c.u(16) - footH, closeW, footH);
    f.hints = QRectF(f.close.left() - c.u(12) - hintsW, f.close.top(), hintsW, footH);
    f.strip = QRectF(x, f.close.top(), f.hints.left() - (c.phone ? 0 : c.u(12)) - x, footH);
    const qreal top = f.title.bottom() + c.u(12);
    f.body = QRectF(x, top, w, f.close.top() - c.u(14) - top);
    return f;
}

void PaintFrame(QPainter& p, const Canvas& c, const Theme& t, const Frame& f, const QString& title, const QColor& titleColour,
                const QString& sub, const QString& message, const QString& hints, bool closeOn)
{
    MenuStyle::Dim(p, c, 0.8);
    MenuStyle::Panel(p, c, f.panel, t);
    Font(p, c, 26);
    Text(p, f.title, Qt::AlignLeft | Qt::AlignVCenter, title, titleColour);
    const qreal tw = p.fontMetrics().horizontalAdvance(title);
    Font(p, c, 14);
    Text(p, f.title.adjusted(tw + c.u(14), c.u(4), 0, 0), Qt::AlignLeft | Qt::AlignVCenter, sub, t.textDim);
    MenuStyle::Strip(p, c, f.strip, t, message);
    if (!f.hints.isEmpty())
    {
        Font(p, c, 11);
        Text(p, f.hints, Qt::AlignRight | Qt::AlignVCenter | Qt::TextWordWrap, hints, t.textDim);
    }
    Button(p, c, f.close, t, "Close", true, closeOn);
}

void Card(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(r, c.u(16), c.u(16));
    p.fillPath(path, t.surfaceBand);
    p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
    p.drawPath(path);
    p.restore();
}

void Button(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, const QString& label, bool enabled, bool selected,
            bool primary, qreal font, const QColor& fill)
{
    const qreal rad = c.u(12);
    if ((primary || fill.isValid()) && enabled)
    {
        // a solid button: the player's colour (or `fill`) under a white label, the dark edge round it
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const QColor base = fill.isValid() ? fill : t.primary;
        QPainterPath edge, path;
        edge.addRoundedRect(r.adjusted(-c.u(3), -c.u(3), c.u(3), c.u(3)), rad + c.u(3), rad + c.u(3));
        path.addRoundedRect(r, rad, rad);
        p.fillPath(edge, t.edge);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, mix(base, QColor(255, 255, 255), 0.12));
        g.setColorAt(1, mix(base, QColor(0, 0, 0), 0.22));
        p.fillPath(path, g);
        p.setPen(QPen(mix(base, QColor(255, 255, 255), 0.35), std::max<qreal>(1, c.u(2))));
        p.drawPath(path);
        p.restore();
        if (selected) MenuStyle::Focus(p, c, r, rad, t);
    }
    else MenuStyle::Tile(p, c, r, rad, t, enabled, selected);
    Font(p, c, font);
    // a label that fits the button draws whole, as always; a wider one keeps its start and ends in
    // "…" inside the button's padding (centred and too wide, it lost both ends: the Pocket's Build
    // rows at a phone's size lost their names, Duotone card ifss81pm)
    const QFontMetricsF m(p.font());
    const QString shown = m.horizontalAdvance(label) <= r.width() ? label : m.elidedText(label, Qt::ElideRight, r.width() - 2 * c.u(8));
    Text(p, r, Qt::AlignCenter, shown, enabled ? t.text : t.textDim);
}

void TitleTile(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, const QString& title, const QString& sub, bool enabled,
               bool selected, qreal inset)
{
    MenuStyle::Tile(p, c, r, c.u(14), t, enabled, selected);
    const QRectF in = r.adjusted(c.u(inset), c.u(10), -c.u(inset), -c.u(10));
    Font(p, c, r.height() > c.u(90) ? 20 : 17);
    Text(p, QRectF(in.left(), in.top(), in.width(), in.height() * 0.55), Qt::AlignLeft | Qt::AlignVCenter, title, enabled ? t.text : t.textDim);
    Font(p, c, 12);
    Text(p, QRectF(in.left(), in.top() + in.height() * 0.55, in.width(), in.height() * 0.45), Qt::AlignLeft | Qt::AlignVCenter, sub,
         enabled && selected ? t.text : t.textDim);
}

void Chip(QPainter& p, const Canvas& c, const QRectF& r, const QString& text, const QColor& fill, const QColor& ink)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(r, r.height() / 2, r.height() / 2);
    p.fillPath(path, fill);
    p.restore();
    Font(p, c, 11);
    Text(p, r, Qt::AlignCenter, text, ink);
}

void Row(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, const QString& label, const QString& value, bool caps)
{
    Font(p, c, caps ? 11 : 15);
    Text(p, r, Qt::AlignLeft | Qt::AlignVCenter, label, caps ? t.textDim : t.text);
    Font(p, c, 15);
    Text(p, r, Qt::AlignRight | Qt::AlignVCenter, value, t.text);
}

void Caption(QPainter& p, const Canvas& c, const QRectF& r, const Theme& t, const QString& text)
{
    QFont f = p.font();
    Font(p, c, 11);
    QFont sp = p.font();
    sp.setLetterSpacing(QFont::AbsoluteSpacing, c.u(1.5));
    p.setFont(sp);
    Text(p, r, Qt::AlignLeft | Qt::AlignVCenter, text, t.textDim);
    p.setFont(f);
}

int Navigate(const std::vector<QRectF>& rects, int from, int dx, int dy)
{
    if (from < 0 || from >= int(rects.size()) || rects[from].isEmpty())
    {
        for (size_t i = 0; i < rects.size(); i++) if (!rects[i].isEmpty()) return int(i);
        return from;
    }
    const QPointF a = rects[from].center();
    int best = from;
    qreal bestCost = 1e18;
    for (size_t i = 0; i < rects.size(); i++)
    {
        if (int(i) == from || rects[i].isEmpty()) continue;
        const QRectF& r = rects[i];
        // the nearest point of the other rect's span across the direction (a wide neighbour counts as near)
        const qreal bx = std::clamp(a.x(), r.left(), r.right()), by = std::clamp(a.y(), r.top(), r.bottom());
        const qreal along = dx ? (r.center().x() - a.x()) * dx : (r.center().y() - a.y()) * dy;
        const qreal across = dx ? std::abs(by - a.y()) : std::abs(bx - a.x());
        if (along <= 1) continue;
        const qreal cost = along + across * 3;
        if (cost < bestCost) { bestCost = cost; best = int(i); }
    }
    return best;
}

QJsonArray RectJson(const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; }

void CoopFeed(CoopSession& coop, const std::string& partnersFile)
{
    const CoopSession::Status s = coop.status();
    const int nearby = g_finder ? int(coop.nearby().size()) : -1;
    std::lock_guard<std::mutex> lock(g_coopMutex);
    if (!g_partnersLoaded || partnersFile != g_partnersFile)
    {
        g_partnersFile = partnersFile;
        g_partnersLoaded = true;
        loadPartners(partnersFile);
        g_peersNow.clear();
    }
    g_coop.available = CoopSession::available();
    g_coop.phase = int(s.phase);
    g_coop.host = s.host;
    g_coop.lanHost = s.lanHost;
    g_coop.reconnecting = s.reconnecting;
    g_coop.room = QString::fromStdString(s.room);
    g_coop.message = QString::fromStdString(s.message);
    g_coop.lanAddress = QString::fromStdString(s.lanAddress);
    g_coop.tailAddress = QString::fromStdString(s.tailAddress);
    g_coop.hostPort = s.hostPort;
    g_coop.nearby = nearby;
    QStringList peers;
    if (s.phase == CoopSession::Connected)
        for (const CoopSession::Peer& p : s.peers) if (!p.name.empty()) peers << QString::fromStdString(p.name);
    g_coop.peers = peers;
    // the Pal Pad's list: a partner met in this connection is one more session with them
    bool changed = false;
    if (s.phase != CoopSession::Connected && !s.reconnecting) g_peersNow.clear();
    for (const QString& name : peers)
        if (!g_peersNow.contains(name)) { g_peersNow << name; touchPartner(name, true); changed = true; }
    // (battles together were counted from the link battle's mailbox; it went on 2026-12-06 and the
    // engine's shared battles aren't counted yet: `battles` keeps what it had. Board card av17883n:
    // "Pal Pad: count shared engine battles (IronEngine::SharedBattle)")
    if (changed) savePartners();
}

CoopFacts Coop()
{
    std::lock_guard<std::mutex> lock(g_coopMutex);
    return g_coop;
}

bool WantsFinder() { return g_finder; }
void SetWantsFinder(bool on) { g_finder = on; }

QString Ago(qint64 then)
{
    if (then <= 0) return "—";
    const QDate a = QDateTime::fromSecsSinceEpoch(then).date(), b = QDate::currentDate();
    const qint64 days = a.daysTo(b);
    if (days <= 0) return "today";
    if (days == 1) return "yesterday";
    if (days < 60) return QString("%1 days ago").arg(days);
    return a.toString("d MMM yyyy");
}
}  // namespace MenuGadgets
