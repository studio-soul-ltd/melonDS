/*
    Duotone: Pick four's question and tutorial (see PickLesson.h). GPL-3.0, like melonDS.
*/
#include "PickLesson.h"

#include <QPainterPath>
#include <algorithm>
#include <cmath>

#include "PanelStyle.h"
#include "PickFourStyle.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace PickFourStyle;

namespace
{
const QString AskedOnce = QString::fromUtf8("Asked once. Settings › Game can show the tutorial again.");

// a count in words, as the tutorial says it ("all six of theirs"); digits past six
QString Words(int n)
{
    static const char* const words[] = {"none", "one", "two", "three", "four", "five", "six"};
    return n >= 0 && n <= 6 ? QString(words[n]) : QString::number(n);
}

// the window dimmed round `hole` (nothing dimmed there when it's empty)
void DimAround(QPainter& p, int winW, int winH, const QRectF& hole, qreal radius)
{
    QPainterPath dim;
    dim.setFillRule(Qt::OddEvenFill);
    dim.addRect(QRectF(0, 0, winW, winH));
    if (!hole.isEmpty()) dim.addRoundedRect(hole, radius, radius);
    QColor shade = Duo::Edge;
    shade.setAlpha(200);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(dim, shade);
    p.restore();
}
}

// ---- what it is doing ----

void PickLesson::open(bool ask, const Counts& c)
{
    counts = c;
    phase = ask ? Phase::Question : Phase::Off;
    stepNow = 0;
    answered = false;
    focus = Left;   // (the question's first: "No, show me")
    padShown = false;
    pressTarget = None;
    leftRect = rightRect = spotRect = QRectF();   // (nothing to tap before it is painted)
    ver++;
}

void PickLesson::close()
{
    if (phase == Phase::Off) return;
    phase = Phase::Off;
    pressTarget = None;
    ver++;
}

int PickLesson::examplePicks() const
{
    if (phase != Phase::Tutorial) return 0;
    if (stepNow == 2) return counts.leads;
    if (stepNow == 3) return counts.bring;
    return 0;
}

bool PickLesson::takeAnswered()
{
    const bool was = answered;
    answered = false;
    return was;
}

void PickLesson::answer(bool knowsIt)
{
    answered = true;   // (either way: asked once a save)
    if (knowsIt) { close(); return; }
    phase = Phase::Tutorial;
    stepNow = 0;
    focus = Right;   // (Next)
    ver++;
}

void PickLesson::next()
{
    if (stepNow + 1 >= Steps) { close(); return; }
    stepNow++;
    ver++;
}

void PickLesson::skip() { close(); }

void PickLesson::activate(int button)
{
    if (phase == Phase::Question) answer(button == Right);
    else if (phase == Phase::Tutorial) { if (button == Right) next(); else if (button == Left) skip(); }
}

// ---- input ----

void PickLesson::pad(u32 edge)
{
    if (phase == Phase::Off) return;
    const u32 BtnA = 1 << 0, Start = 1 << 3, BtnRight = 1 << 4, BtnLeft = 1 << 5;
    if (edge & (BtnLeft | BtnRight))
    {
        const int to = edge & BtnLeft ? Left : Right;
        if (!padShown || focus != to) { padShown = true; focus = to; ver++; }
    }
    if (edge & BtnA) activate(focus);
    else if ((edge & Start) && phase == Phase::Tutorial) skip();
}

int PickLesson::hit(int x, int y) const
{
    const QPointF pt(x, y);
    if (leftRect.contains(pt)) return Left;
    if (rightRect.contains(pt)) return Right;
    return None;
}

void PickLesson::press(int x, int y) { pressTarget = hit(x, y); }

void PickLesson::lift(int x, int y)
{
    const int pressed = pressTarget;
    pressTarget = None;
    if (x < 0 || y < 0 || pressed == None || hit(x, y) != pressed) return;   // (a lost touch, or slid off)
    if (padShown) { padShown = false; ver++; }   // a touch: the highlight hides until the controller's back
    focus = pressed;
    activate(pressed);
}

bool PickLesson::typeKey(int qtKey)
{
    if (phase == Phase::Off) return false;
    if (qtKey == Qt::Key_Left || qtKey == Qt::Key_Right)
    {
        padShown = true;
        focus = qtKey == Qt::Key_Left ? Left : Right;
        ver++;
    }
    else if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) activate(focus);
    else if (qtKey == Qt::Key_Escape && phase == Phase::Tutorial) skip();
    return true;   // (the pick screen under it takes no key meanwhile)
}

// ---- the words ----

QString PickLesson::title() const
{
    if (phase == Phase::Question) return "Played VGC-style battles before?";
    switch (stepNow)
    {
    case 0: return "You see their whole team";
    case 1: return QString("You bring %1 of your %2").arg(counts.bring).arg(counts.ours);
    case 2: return counts.leads == 1 ? QString("Your first pick leads") : QString("Your first %1 picks lead").arg(Words(counts.leads));
    default:
    {
        const int first = counts.leads + 1, last = counts.bring;
        if (first == last) return QString("Pick %1 waits on the bench").arg(first);
        return QString(last == first + 1 ? "Picks %1 and %2 wait on the bench" : "Picks %1 to %2 wait on the bench").arg(first).arg(last);
    }
    }
}

QString PickLesson::body() const
{
    // "VGC" in the question only: plain words everywhere else (card 2el81a6e). The numbers are the
    // battle's (`counts`); the usual six and four read as Playwright's agreed line: "This battle
    // works like VGC: both sides see each other's six, and each brings four."
    if (phase == Phase::Question)
    {
        const QString seen = counts.ours == counts.theirs
                                 ? QString("both sides see each other's %1").arg(Words(counts.ours))
                                 : QString("you see their %1, they see your %2").arg(Words(counts.theirs), Words(counts.ours));
        return QString("This battle works like VGC: %1, and each brings %2.").arg(seen, Words(counts.bring));
    }
    switch (stepNow)
    {
    case 0:
        return QString("You see all %1 of theirs, and they see yours. Neither side sees which %2 the other brings.")
            .arg(Words(counts.theirs), Words(counts.bring));
    case 1: return "Tap to pick, and tap again to put one back.";
    case 2: return counts.leads == 1 ? "It starts on the field." : "They start on the field.";
    default:
    {
        const int left = counts.ours - counts.bring;
        const QString behind = left == 1 ? QString("The one you leave behind sits this one out.")
                                         : QString("The %1 you leave behind sit this one out.").arg(Words(left));
        return "Switch them in during the battle. " + behind;
    }
    }
}

QString PickLesson::leftLabel() const { return phase == Phase::Question ? "No, show me" : "Skip"; }

QString PickLesson::rightLabel() const
{
    if (phase == Phase::Question) return "Yes, I know it";
    return stepNow + 1 >= Steps ? "Got it, let me pick" : "Next";
}

PickLesson::Says PickLesson::says() const
{
    // (the game's letters have no "›")
    return {phase == Phase::Tutorial ? stepNow + 1 : 0, Steps, title(), body(), leftLabel(), rightLabel(), QString(AskedOnce).replace(QChar(0x203A), '>'), padShown ? focus : -1};
}

void PickLesson::placed(const QRectF& left, const QRectF& right, const Spots& spots)
{
    leftRect = left;
    rightRect = right;
    spotRect = phase == Phase::Tutorial ? spot(spots) : QRectF();
}

QRectF PickLesson::spot(const Spots& sp) const
{
    const QRectF r = stepNow == 0 ? sp.theirs : stepNow == 1 ? sp.ours : stepNow == 2 ? sp.leads : sp.bench;
    const qreal pad = 5 * sp.scale;
    return r.isEmpty() ? r : r.adjusted(-pad, -pad, pad, pad);
}

// ---- painting ----

void PickLesson::paint(QPainter& p, const Spots& sp, int winW, int winH, bool keepRects)
{
    if (phase == Phase::Off) return;
    const QRectF l = leftRect, r = rightRect, s = spotRect;
    p.save();
    if (phase == Phase::Question) paintQuestion(p, sp, winW, winH);
    else paintStep(p, sp, winW, winH);
    p.restore();
    if (!keepRects) { leftRect = l; rightRect = r; spotRect = s; }
}

void PickLesson::paintQuestion(QPainter& p, const Spots& sp, int winW, int winH)
{
    const qreal s = sp.scale;
    DimAround(p, winW, winH, QRectF(), 0);
    spotRect = QRectF();
    // the card in the middle of the pick screen (mock-up "The question": 540 of 960 wide)
    const qreal w = std::min(360 * s, sp.screen.width() - 40 * s), h = 184 * s;
    const QRectF card(sp.screen.center().x() - w / 2, sp.screen.center().y() - h / 2, w, h);
    DuoCard(p, card, 12 * s, 252);
    const qreal x = card.x() + 20 * s, iw = card.width() - 40 * s;
    Text(p, QRectF(x, card.y() + 16 * s, iw, 12 * s), Qt::AlignLeft | Qt::AlignVCenter, "BEFORE YOU PICK", 8, s, Duo::Dim);
    Text(p, QRectF(x, card.y() + 30 * s, iw, 24 * s), Qt::AlignLeft | Qt::AlignVCenter, title(), 17, s, Duo::Pastel);
    Text(p, QRectF(x, card.y() + 58 * s, iw, 32 * s), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, body(), 10, s, Duo::Text);
    const qreal by = card.y() + 100 * s, bh = 36 * s, gap = 10 * s, bw = (iw - gap) / 2;
    leftRect = QRectF(x, by, bw, bh);
    rightRect = QRectF(x + bw + gap, by, bw, bh);
    GameButton(p, leftRect.toRect(), Duo::Blue, 9 * s, true);
    Text(p, leftRect, Qt::AlignCenter, leftLabel(), 12, s, Duo::Text);
    GameButton(p, rightRect.toRect(), Duo::Green, 9 * s, true);
    Text(p, rightRect, Qt::AlignCenter, rightLabel(), 12, s, Duo::Text);
    Text(p, QRectF(x, card.y() + 146 * s, iw, 26 * s), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
         AskedOnce, 8, s, Duo::Dim);
    if (padShown)
    {
        const QRectF f = focus == Left ? leftRect : rightRect;
        DuoHighlight(p, f.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 11 * s, std::max<qreal>(3, 3 * s));
    }
}

void PickLesson::paintStep(QPainter& p, const Spots& sp, int winW, int winH)
{
    const qreal s = sp.scale;
    spotRect = spot(sp);
    DimAround(p, winW, winH, spotRect, 12 * s);
    if (!spotRect.isEmpty())
    {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Duo::Blue, std::max<qreal>(2, 2 * s)));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(spotRect, 12 * s, 12 * s);
        p.restore();
    }
    // the caption bar along the pick screen's bottom (over its buttons, which wait meanwhile)
    const QRectF bar(sp.screen.x() + 12 * s, sp.screen.bottom() - 62 * s, sp.screen.width() - 24 * s, 52 * s);
    DuoCard(p, bar, 10 * s, 252);
    const qreal cy = bar.center().y();
    Pill(p, QRectF(bar.x() + 12 * s, cy - 7 * s, 36 * s, 14 * s), QString("%1 / %2").arg(stepNow + 1).arg(Steps), Duo::Blue);
    const bool last = stepNow + 1 >= Steps;
    const qreal nextW = (last ? 128 : 76) * s, skipW = 44 * s;
    rightRect = QRectF(bar.right() - 10 * s - nextW, cy - 16 * s, nextW, 32 * s);
    leftRect = QRectF(rightRect.x() - 8 * s - skipW, cy - 16 * s, skipW, 32 * s);
    const qreal tx = bar.x() + 58 * s, tw = leftRect.x() - 10 * s - tx;
    Text(p, QRectF(tx, bar.y() + 6 * s, tw, 16 * s), Qt::AlignLeft | Qt::AlignVCenter, title(), 13, s, Duo::Pastel);
    Text(p, QRectF(tx, bar.y() + 22 * s, tw, 26 * s), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, body(), 9, s, Duo::Text);
    Text(p, leftRect, Qt::AlignCenter, leftLabel(), 11, s, Duo::Dim);
    GameButton(p, rightRect.toRect(), Duo::Blue, 8 * s, true);
    Text(p, rightRect, Qt::AlignCenter, rightLabel(), 12, s, Duo::Text);
    if (padShown)
    {
        const QRectF f = focus == Left ? leftRect : rightRect;
        DuoHighlight(p, f.adjusted(-3 * s, -3 * s, 3 * s, 3 * s), 10 * s, std::max<qreal>(3, 3 * s));
    }
}

QJsonObject PickLesson::state() const
{
    QJsonObject o;
    o["phase"] = phase == Phase::Question ? "question" : phase == Phase::Tutorial ? "tutorial" : "off";
    o["step"] = phase == Phase::Tutorial ? stepNow + 1 : 0;   // 1-4 as shown
    o["example_picks"] = examplePicks();
    if (phase == Phase::Off) return o;
    o["title"] = title();
    o["body"] = body();
    o["left_text"] = leftLabel();
    o["right_text"] = rightLabel();
    o["left"] = RectJson(leftRect);     // No, show me / Skip
    o["right"] = RectJson(rightRect);   // Yes, I know it / Next (the last: Got it, let me pick)
    o["spot"] = RectJson(spotRect);
    o["focus"] = focus == Left ? "left" : "right";
    o["pad_shown"] = padShown;
    return o;
}
