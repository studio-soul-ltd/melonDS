/*
    Duotone crash reports: the "Something went wrong" screen's layout and painting (see ReportPage.h).
    GPL-3.0, like melonDS.
*/
#include "ReportPage.h"

#include <QDateTime>
#include <QPainter>
#include <algorithm>

#include "PanelStyle.h"
#include "ReportBox.h"
#include "ReportKind.h"
#include "ReportSender.h"
#include "TouchControls.h"

using namespace PanelStyle;

namespace
{
// The page's one layout unit and its card (FirstStart's sizes: everything fits any window; a
// phone's card fills the window less its cutout)
struct Layout
{
    int u;
    QRect card, inner;
};

Layout layoutFor(int w, int h)
{
    const bool phone = TouchControls::PhoneLayout();
    const QRect area = phone ? TouchControls::FullArea(w, h).toRect() : QRect(0, 0, w, h);
    const int aw = area.width(), ah = area.height();
    const int u = phone ? std::max(3, std::min(aw / 50, ah / 33)) : std::max(3, std::min({std::min(w, h) / 40, w / 64, h / 37}));
    const int cw = std::min(aw - 2 * u, u * (phone ? 48 : 60)), ch = std::min(ah - 2 * u, u * 34);
    Layout l;
    l.u = u;
    l.card = QRect(area.x() + (aw - cw) / 2, area.y() + (ah - ch) / 2, cw, ch);
    l.inner = l.card.adjusted(u * 2.5, 0, -u * 2.5, 0);
    return l;
}
}  // namespace

// The text box is a real Qt widget (the phone's keyboard, selection, paste): placed where the
// paint leaves room for it
void ReportPage::layoutBox()
{
    if (art) { layoutBoxLook(); return; }
    const Layout l = layoutFor(width(), height());
    const int u = l.u;
    boxRect = QRect(l.inner.x(), l.card.y() + int(u * 10.4), l.inner.width(), int(u * 6.4));
    box->setGeometry(boxRect);
    QFont f = box->font();
    SetGameFont(f, std::max(8, int(u * 1.15)));
    box->setFont(f);
}

void ReportPage::paintToday(QPainter& p)
{
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), Duo::Bg);
    const Layout l = layoutFor(width(), height());
    const int u = l.u;
    const QRect& card = l.card;
    const QRect& inner = l.inner;
    DuoCard(p, card, u * 1.2);
    QFont font = p.font();

    int y = card.y() + u * 2;
    SetGameFont(font, std::max(9, int(u * 2.1)));
    p.setFont(font);
    OutlinedText(p, QRect(inner.x(), y, inner.width(), u * 3), Qt::AlignCenter, QString::fromStdString(ReportKind::Title(kind.toStdString())));
    y += int(u * 3.6);
    SetGameFont(font, std::max(7, int(u * 1.25)));
    p.setFont(font);
    p.setPen(Duo::Dim);
    p.drawText(QRect(inner.x(), y, inner.width(), u * 2), Qt::AlignCenter, QString::fromStdString(ReportKind::Describe(kind.toStdString())));
    y += int(u * 2.6);

    const QVector<Button> bs = buttons();
    if (state == State::Asking)
    {
        SetGameFont(font, std::max(7, int(u * 1.2)));
        p.setFont(font);
        p.setPen(Duo::Text);
        p.drawText(QRect(inner.x(), y, inner.width(), u * 2), Qt::AlignLeft | Qt::AlignVCenter,
                   QString::fromStdString(ReportKind::Question(kind.toStdString())));
        // (the text box: boxRect, from y + 2.2 u)
        y = boxRect.bottom() + u;
        SetGameFont(font, std::max(6, int(u * 0.95)));
        p.setFont(font);
        p.setPen(Duo::Dim);
        p.drawText(QRect(inner.x(), y, inner.width(), int(u * 3.4)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                   "The report holds what the game was doing (its memory, with your trainer's name and team), "
                   "the app's last steps and your device's type (model, system, memory). Nothing else about you.");
        y += int(u * 3.6);
        SetGameFont(font, std::max(7, int(u * 1.15)));
        p.setFont(font);
        p.setPen(Duo::Text);
        p.drawText(QRect(inner.x(), y, inner.width(), u * 2), Qt::AlignLeft | Qt::AlignVCenter,
                   "Send uploads this report to the Duotone developer.");
    }
    else if (state == State::Sending)
    {
        Spinner(p, QPointF(card.center().x(), y + u * 4), u * 1.6, QDateTime::currentMSecsSinceEpoch());   // (real time: no video shows this)
        SetGameFont(font, std::max(7, int(u * 1.3)));
        p.setFont(font);
        p.setPen(Duo::Text);
        p.drawText(QRect(inner.x(), y + u * 7, inner.width(), u * 2), Qt::AlignCenter, "Sending...");
    }
    else
    {
        const bool ok = state == State::Sent;
        SetGameFont(font, std::max(8, int(u * 1.6)));
        p.setFont(font);
        p.setPen(ok ? Duo::Green : Duo::Amber);
        p.drawText(QRect(inner.x(), y + u, inner.width(), u * 4), Qt::AlignCenter | Qt::TextWordWrap,
                   ok ? QString("Sent. Thank you!") : "Couldn't send it: " + failure + ".");
        SetGameFont(font, std::max(7, int(u * 1.1)));
        p.setFont(font);
        p.setPen(Duo::Dim);
        const QString more = ok                  ? "The developer will look at it."
                             : !notice.isEmpty() ? notice
                             : ReportSender::CanShare()
                                      ? "The report is saved on this phone. Share sends it another way (an email, a chat)."
                                      : "The report is saved on this computer. Show the file opens its folder: send it to the "
                                        "developer another way (an email, a chat).";
        p.drawText(QRect(inner.x(), y + u * 5.5, inner.width(), u * 4.5), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, more);
    }

    // the buttons, along the bottom
    shown.clear();
    if (bs.isEmpty()) return;
    const int bh = int(u * 3.4), bw = std::min(u * 15, (inner.width() - u * 2 * (int(bs.size()) - 1)) / int(bs.size()));
    const int total = bw * int(bs.size()) + u * 2 * (int(bs.size()) - 1);
    int x = card.center().x() - total / 2;
    const int by = card.bottom() - u * 2 - bh;
    for (int i = 0; i < bs.size(); i++)
    {
        const QRect r(x, by, bw, bh);
        const bool main = bs[i] == Button::Send || (bs[i] == Button::Close && bs.size() == 1) || bs[i] == Button::Share
                          || bs[i] == Button::Show;
        const QColor& base = main ? Duo::Blue : Duo::Pink;
        // (held down: the same button shaded toward the page's background, Duo tokens only)
        GameButton(p, r, pressed == word(bs[i]) ? Tint(base, Duo::Bg, 0.3) : base, bh * 0.3);
        if (keysUsed && focus == i && !box->hasFocus())
            DuoHighlight(p, QRectF(r).adjusted(-u * 0.45, -u * 0.45, u * 0.45, u * 0.45), bh * 0.36, std::max(2, u / 3));
        SetGameFont(font, std::max(8, int(bh * 0.42)));
        p.setFont(font);
        OutlinedText(p, r, Qt::AlignCenter, label(bs[i]));
        shown.push_back({bs[i], r});
        x += bw + u * 2;
    }
}
