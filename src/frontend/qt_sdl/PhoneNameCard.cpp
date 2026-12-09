/*
    Duotone: a phone's name card (GPL-3.0, same as melonDS). What and why: PhoneNameCard.h. Sizes
    are the mock-up's design pixels (build/mockups/caught/PhoneName).
*/
#include "PhoneNameCard.h"

#include "CardPaint.h"
#include "PanelStyle.h"

using namespace PanelStyle;
using namespace CardPaint;

namespace PhoneNameCard
{
// the name box: the name (selected, or with the caret) and the count
void NameBox(QPainter& p, const QRectF& box, qreal s, const Name& name)
{
    const qreal px = 22 * s;
    Rounded(p, box, 12 * s, Duo::Card, Duo::Blue, 2 * s);
    const QRectF tr = box.adjusted(16 * s, 0, -16 * s, 0);
    const qreal w = WriteWidth(p, name.text, px);
    if (name.selected)
    {
        QColor sel = Duo::Blue;
        sel.setAlpha(90);
        Rounded(p, QRectF(tr.left() - 2 * s, box.center().y() - px * 0.62, w + 4 * s, px * 1.24), 3 * s, sel);
    }
    Write(p, tr, Qt::AlignLeft | Qt::AlignVCenter, name.text, px, Duo::Text);
    if (name.caret)
        p.fillRect(QRectF(tr.left() + w + 2 * s, box.center().y() - px * 0.55, std::max<qreal>(2, 2 * s), px * 1.1), Duo::Text);
    Write(p, tr, Qt::AlignRight | Qt::AlignVCenter, QString("%1 / %2").arg(name.count).arg(name.max), 13 * s, Duo::Dim);
}

Parts Paint(QPainter& p, const QRectF& card, qreal s, const QString& question, const Name& name,
            const std::vector<Button>& buttons)
{
    auto R = [&](qreal x, qreal y, qreal w, qreal h) { return At(card, s, x, y, w, h); };
    const qreal colR = 150, left = 14, right = PhoneW - 14 - colR - 12, cx = PhoneW - 14 - colR;
    Parts out;
    out.who = R(left, 18, 44, 44);
    out.box = R(left + 54, 16, right - left - 54, 48);
    out.keys = R(left, 72, right - left, 194);

    NameBox(p, out.box, s, name);

    // right: the question, the buttons at the foot (the primary one 56 tall, the others 52)
    Write(p, R(cx, 10, colR, 60), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, question, 17 * s, Duo::Text);
    qreal y = PhoneH - 14 + 8;
    for (size_t i = 0; i < buttons.size(); i++) y -= (i ? 52 : 56) + 8;
    for (size_t i = 0; i < buttons.size(); i++)
    {
        const qreal h = i ? 52 : 56;
        const QRectF r = R(cx, y, colR, h);
        CardPaint::Button(p, r, s, buttons[i].label, i == 0, buttons[i].focused);
        out.buttons.push_back(r);
        y += h + 8;
    }
    return out;
}
}  // namespace PhoneNameCard
