/*
    Duotone: gifts and messages out of the service's answers (see AccountMail.h). GPL-3.0, like melonDS.
*/
#include "AccountMail.h"

#include <QDateTime>
#include <QJsonArray>
#include <QLocale>

QString AccountMail::Day(qint64 seconds) { return QLocale(QLocale::English).toString(QDateTime::fromSecsSinceEpoch(seconds).date(), "d MMMM"); }

QString AccountMail::Cut(const QString& text, int most)
{
    QString cut = text.left(most);
    if (cut.size() < text.size() && !cut.isEmpty() && cut.back().isHighSurrogate()) cut.chop(1);
    return cut;
}

QString AccountMail::Gift::from() const
{
    return welcome() ? QString("for connecting your account") : until ? "until " + Day(*until) : QString();
}

QString AccountMail::Gift::contents() const
{
    if (welcome()) return "A shiny Eevee, 10 Small Candies and 5 of each candy that makes a stat stronger.";
    QStringList all;
    for (const Item& i : items) all << QString("%1 x%2").arg(i.name).arg(i.count);
    return all.join(", ");
}

AccountMail AccountMail::From(const QJsonObject& answer)
{
    AccountMail mail;
    for (const QJsonValue& each : answer["gifts"].toArray())
    {
        const QJsonObject o = each.toObject();
        Gift g;
        g.id = o["id"].toString();
        g.period = o["period"].toString();
        g.title = Cut(o["title"].toString(), 24);
        g.message = Cut(o["message"].toString(), 80);
        g.pokemon = o["pokemon"].toString();
        if (o["until"].isDouble()) g.until = o["until"].toInteger();
        if (o["can"] == "update") g.can = Gift::Can::NeedsUpdate;
        if (o["can"] == "room") g.can = Gift::Can::NoRoom;
        if (o["can"] == "full") g.can = Gift::Can::ListFull;
        for (const QJsonValue& item : o["items"].toArray())
            if (const int id = item["id"].toInt(), count = item["count"].toInt(); id > 0 && count > 0 && g.items.size() < 7) g.items.push_back({id, count, QString()});
        if (!g.id.isEmpty() && !g.title.isEmpty()) mail.gifts.push_back(std::move(g));
    }
    for (const QJsonValue& each : answer["messages"].toArray())
    {
        Message m;
        m.id = each["id"].toString();
        m.text = Cut(each["text"].toString(), 500);
        m.sent = each["sent"].toInteger();
        if (!m.id.isEmpty() && !m.text.isEmpty()) mail.messages.push_back(std::move(m));
    }
    return mail;
}
