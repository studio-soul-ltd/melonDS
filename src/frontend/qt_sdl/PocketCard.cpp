/*
    Duotone: the Pocket Dimension's load card (PocketCard.h).
*/
#include "PocketCard.h"

#include <algorithm>

#include <QFontMetricsF>
#include <QJsonArray>

#include "EmuInstance.h"
#include "MenuScreens.h"
#include "PanelStyle.h"
#include "PocketWarnings.h"

using melonDS::u32;
using namespace PanelStyle;

namespace
{
// the DS buttons that say OK
const u32 OkButtons = DsButton::A | DsButton::B | DsButton::Start | DsButton::X;
}

void PocketCard::frame(const AppFrame& f)
{
    if (!f.inst) return;
    PocketWarnings& w = f.inst->pocket.warnings();
    if (okHanded != okSeq)
    {
        // what the player saw goes; a notice that came after the OK stays for its own card
        w.dismissLoadCard(okGeneration, okNotices, okKept);
        okHanded = okSeq;
    }
    const PocketWarnings::LoadCard& c = w.loadCard();
    // (only a game whose store answers: a save without the Pocket Dimension hears nothing of the files
    // an older game left in its slot, and they stay where they are)
    const bool now = !c.empty() && f.inst->pocket.whereNow(f.nds) != PocketWarnings::Goes::NoStore;
    if (now == waiting && c.seq == seq && c.generation == shownGeneration) return;
    waiting = now;
    seq = c.seq;
    title = PocketWarnings::CardTitle();
    lines = PocketWarnings::CardLines(c);
    kept = PocketWarnings::CardKept(c);
    shownGeneration = c.generation;
    shownNotices = int(c.notices.size());
    shownKept = int(c.kept.size());
    ver++;
    host.redraw();
}

bool PocketCard::visible() const
{
    const GameFacts& g = host.game();
    return waiting && okSeq != seq && g.field && !g.fieldEvent && !g.seasonCard && !g.training && !g.naming;
}

bool PocketCard::buttons(const AppFrame& f, u32& mask, const AppButtons& b)
{
    (void)f;
    if (!visible()) return false;
    mask |= DsButton::All;   // (the player doesn't move while the card is up)
    if (b.pressed & OkButtons) ok();
    return true;
}

void PocketCard::ok()
{
    okSeq = seq;   // (the emulator thread's next frame() tells PocketWarnings)
    okGeneration = shownGeneration;
    okNotices = shownNotices;
    okKept = shownKept;
    ver++;
    host.redraw();
}

void PocketCard::paint(QPainter& p, const AppView& v)
{
    const MenuStyle::Canvas c = MenuStyle::MakeCanvas(v.winW, v.winH, v.phone);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    MenuStyle::Dim(p, c, 0.45);
    // the card: 600 units wide (a phone: most of the safe area), its height from the words
    const qreal pad = c.u(28), w = std::min(c.u(c.phone ? 760 : 600), c.safe.width() - c.u(32));
    const qreal textW = w - 2 * pad;
    MenuStyle::Font(p, c, 17);
    const QFontMetricsF body(p.font());
    std::vector<qreal> heights;
    qreal textH = 0;
    for (const QString& l : lines)
    {
        heights.push_back(body.boundingRect(QRectF(0, 0, textW, 1e5), Qt::TextWordWrap, l).height());
        textH += heights.back() + c.u(12);
    }
    MenuStyle::Font(p, c, 13);
    const QFontMetricsF small(p.font());
    const qreal keptH = kept.isEmpty() ? 0 : small.boundingRect(QRectF(0, 0, textW, 1e5), Qt::TextWordWrap, kept).height() + c.u(8);
    const qreal titleH = c.u(40), okH = c.u(c.phone ? 56 : 48);
    const qreal h = pad + titleH + c.u(10) + textH + keptH + c.u(14) + okH + pad;
    const QRectF card(c.safe.center().x() - w / 2, c.safe.center().y() - h / 2, w, h);
    DuoCard(p, card, c.u(18));
    qreal y = card.top() + pad;
    MenuStyle::Font(p, c, 24);
    MenuStyle::Text(p, QRectF(card.left() + pad, y, textW, titleH), Qt::AlignLeft | Qt::AlignVCenter, title, Duo::Amber);
    y += titleH + c.u(10);
    MenuStyle::Font(p, c, 17);
    for (size_t i = 0; i < size_t(lines.size()); i++)
    {
        MenuStyle::Text(p, QRectF(card.left() + pad, y, textW, heights[i] + 1), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, lines[int(i)], Duo::Text);
        y += heights[i] + c.u(12);
    }
    if (!kept.isEmpty())
    {
        MenuStyle::Font(p, c, 13);
        MenuStyle::Text(p, QRectF(card.left() + pad, y, textW, keptH), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, kept, Duo::Dim);
    }
    // OK: the only button, so the controller is always on it
    const qreal okW = c.u(160);
    const QRect okR(int(card.right() - pad - okW), int(card.bottom() - pad - okH), int(okW), int(okH));
    GameButton(p, okR, Duo::Blue, c.u(10));
    DuoHighlight(p, QRectF(okR).adjusted(-c.u(4), -c.u(4), c.u(4), c.u(4)), c.u(13), c.u(3));
    MenuStyle::Font(p, c, 18);
    MenuStyle::Text(p, okR, Qt::AlignCenter, "OK", Duo::Text);
    if (!c.phone)
    {
        MenuStyle::Font(p, c, 11);
        MenuStyle::Text(p, QRectF(card.left() + pad, okR.top(), textW - okW - c.u(12), okH), Qt::AlignLeft | Qt::AlignVCenter,
                        "A / Enter  OK", Duo::Dim);
    }
    if (v.keeps()) { hits.ok = okR; hits.card = card.toRect(); }
    p.restore();
}

bool PocketCard::press(QPoint at)
{
    if (hits.ok.contains(at)) ok();
    return true;
}

bool PocketCard::key(int qtKey, const QString& text)
{
    (void)text;
    if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter || qtKey == Qt::Key_Space || qtKey == Qt::Key_Escape)
    {
        ok();
        return true;
    }
    return false;
}

QJsonObject PocketCard::state() const
{
    auto rect = [](const QRect& r) { return QJsonArray{r.x(), r.y(), r.width(), r.height()}; };
    return QJsonObject{{"shown", visible()}, {"waiting", waiting && okSeq != seq}, {"title", title},
                       {"lines", QJsonArray::fromStringList(lines)}, {"kept", kept}, {"seq", int(seq)},
                       {"ok", rect(hits.ok)}, {"card", rect(hits.card)}};
}

QString PocketCard::act(const QJsonObject& args)
{
    if (args["act"].toString() != "ok") return "the Pocket card's acts: ok";
    if (!visible()) return "no card up";
    ok();
    return QString();
}
