#include "BugCorner.h"

#include <algorithm>

#include <QJsonArray>

#include "MenuGadgets.h"
#include "MenuScreens.h"

const std::vector<BugCorner::Report>& BugCorner::Reports()
{
    static const std::vector<Report> all = {
        {"send", "Send a bug report", "Tell us what went wrong", ShellPage::SendBug},
        {"save", "Save debug report", "Keeps it on this device", ShellPage::DebugReport},
        {"log", "Save battle log", "The last battle, turn by turn", ShellPage::BattleLog},
    };
    return all;
}

BugCorner::BugCorner()
{
    for (const Report& r : Reports()) rows.push_back({r.key, QString(r.label).toUpper(), r.sub});
}

void BugCorner::extra(const std::optional<BugCornerView::Row>& row)
{
    rows.resize(Reports().size());
    if (row) rows.push_back(*row);
    focus = std::min(focus, int(rows.size()) - 1);
}

void BugCorner::setOpen(bool on, bool byPad)
{
    open = on;
    focus = 0;
    padShown = on && byPad;
}

BugCornerView BugCorner::view() const
{
    BugCornerView v;
    v.open = open;
    v.rows = rows;
    v.picked = picked();
    return v;
}

int BugCorner::rowOf(const QString& name) const
{
    for (int i = 0; i < int(rows.size()); i++)
        if (name == "corner." + QString::fromStdString(rows[i].key)) return i;
    return -1;
}

BugCorner::Did BugCorner::tap(const QString& name, bool canOpen)
{
    if (!open)
    {
        if (name != "corner.button") return {};
        if (canOpen) setOpen(true);
        return {true};
    }
    const int row = rowOf(name);
    if (row < 0 && name != "corner.card") shut();   // the button again, or beside the menu
    return {true, row};
}

BugCorner::Did BugCorner::pad(const MenuPad& p, bool canOpen)
{
    if (!open)
    {
        if (!p.select) return {};
        if (canOpen) setOpen(true, true);
        return {true};
    }
    if (p.any()) padShown = true;
    if (p.b || p.select) { shut(); return {true}; }
    if (p.a) return {true, focus};
    const int n = int(rows.size());
    if (p.dy) focus = (focus + (p.dy > 0 ? 1 : n - 1)) % n;
    return {true};
}

bool BugCorner::key(int qtKey)
{
    if (!open || qtKey != Qt::Key_Escape) return false;
    shut();
    return true;
}

QJsonObject BugCorner::state(const std::function<QRectF(const QString& name)>& where) const
{
    QJsonArray all;
    for (int i = 0; i < int(rows.size()); i++)
    {
        const QString key = QString::fromStdString(rows[i].key);
        all.append(QJsonObject{{"key", key}, {"label", rows[i].label}, {"rect", MenuGadgets::RectJson(where("corner." + key))}, {"check", rows[i].check}, {"on", rows[i].on}});
    }
    return QJsonObject{{"open", open}, {"focus", focus}, {"pad_shown", padShown}, {"button", MenuGadgets::RectJson(where("corner.button"))},
                       {"card", MenuGadgets::RectJson(where("corner.card"))}, {"rows", all}};
}

BugCorner::Did BugCorner::act(const QJsonObject& a)
{
    if (a.contains("open"))
    {
        setOpen(a["open"].toBool());
        return {true};
    }
    const int row = rowOf("corner." + a["pick"].toString());
    return {row >= 0, row};
}
