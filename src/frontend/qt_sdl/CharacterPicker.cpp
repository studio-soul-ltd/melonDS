/*
    Duotone: the new game's "Nate or Rosa" picker (GPL-3.0, same as melonDS). CharacterPicker.h.
*/
#include "CharacterPicker.h"

#include <QJsonArray>
#include <algorithm>

#include "IRONNEWG_reader.h"
#include "NewGameSetup.h"
#include "PanelStyle.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace IronMailbox::Newg;
using NewGamePage::Text;

void CharacterPicker::open()
{
    pick = GenderBoy;
    confirmed = false;
    pressTarget = HitNone;
    ver++;
}

void CharacterPicker::move(int dx)
{
    if (confirmed || !dx) return;
    pick = dx < 0 ? GenderBoy : GenderGirl;
    ver++;
}

void CharacterPicker::confirm()
{
    if (confirmed) return;
    confirmed = true;
    ver++;
}

void CharacterPicker::pad(u32 edge)
{
    const u32 BtnA = 1 << 0, Start = 1 << 3, Right = 1 << 4, Left = 1 << 5;
    if (edge & Left) move(-1);
    if (edge & Right) move(1);
    if (edge & (BtnA | Start)) confirm();
}

int CharacterPicker::hit(int x, int y) const
{
    const QPointF pt(x, y);
    if (cards[0].contains(pt)) return HitNate;
    if (cards[1].contains(pt)) return HitRosa;
    return startRect.contains(pt) ? HitStart : HitNone;
}

void CharacterPicker::press(int x, int y) { pressTarget = hit(x, y); }

// a tap (decided on lift, on the card it began on): Nate / Rosa picks, Start confirms
void CharacterPicker::lift(int x, int y)
{
    const int t = x < 0 || y < 0 ? HitNone : hit(x, y);   // (a lost touch acts on nothing)
    const int was = pressTarget;
    pressTarget = HitNone;
    if (t == HitNone || t != was) return;
    if (t == HitStart) confirm();
    else move(t == HitNate ? -1 : 1);
}

bool CharacterPicker::typeKey(int qtKey)
{
    if (qtKey != Qt::Key_Left && qtKey != Qt::Key_Right) return false;
    move(qtKey == Qt::Key_Left ? -1 : 1);
    return true;
}

QString CharacterPicker::testPick(const QJsonObject& a)
{
    const QString c = a["character"].toString().toLower();
    if (c != "boy" && c != "girl") return "the picker is up: give \"character\": \"boy\" or \"girl\"";
    move(c == "boy" ? -1 : 1);
    confirm();
    return QString();
}

// The page's 1024 x 576 canvas, fitted (landscape only): the question, Nate's and Rosa's cards side
// by side (the choice highlighted), Start
void CharacterPicker::paint(QPainter& p, int winW, int winH, bool keepRects)
{
    const QRectF keep[3] = {cards[0], cards[1], startRect};
    p.save();
    p.fillRect(QRectF(0, 0, winW, winH), Duo::Bg);
    const NewGamePage::Canvas cv = NewGamePage::Fit(winW, winH, NewGamePage::LandW, NewGamePage::LandH);
    const qreal s = cv.s;
    p.setRenderHint(QPainter::Antialiasing);
    Text(p, cv.r(112, 70, 800, 44), Qt::AlignCenter, "Who are you?", 30, s, Duo::Text);
    Text(p, cv.r(112, 116, 800, 26), Qt::AlignCenter, "Professor Juniper is about to meet you.", 15, s, Duo::Dim);
    const char* const names[2] = {"Nate", "Rosa"};
    for (int i = 0; i < 2; i++)
    {
        cards[i] = cv.r(i == 0 ? 222 : 542, 170, 260, 200);
        const bool sel = pick == (i == 0 ? GenderBoy : GenderGirl);
        DuoCard(p, cards[i], 14 * s, 250);
        Text(p, cards[i], Qt::AlignCenter, names[i], 30, s, sel ? Duo::Text : Duo::Dim);
        if (sel) DuoHighlight(p, cards[i].adjusted(-5 * s, -5 * s, 5 * s, 5 * s), 16 * s, std::max<qreal>(3, 3 * s));
    }
    startRect = cv.r(427, 410, 170, 46);
    GameButton(p, startRect.toRect(), Duo::Green, 10 * s, !confirmed);
    Text(p, startRect, Qt::AlignCenter, confirmed ? "Starting…" : "Start", 20, s, confirmed ? Duo::Dim : Duo::Text);
    Text(p, cv.r(112, 490, 800, 24), Qt::AlignCenter, "You can't change this after you start.", 14, s, Duo::Dim);
    p.restore();
    if (!keepRects) { cards[0] = keep[0]; cards[1] = keep[1]; startRect = keep[2]; }
}

// state.new_game.picker: the choice and where Nate, Rosa and Start are
QJsonObject CharacterPicker::state() const
{
    return QJsonObject{{"choice", pick == GenderGirl ? "girl" : "boy"}, {"done", confirmed},
                       {"nate", NewGamePage::RectJson(cards[0])}, {"rosa", NewGamePage::RectJson(cards[1])},
                       {"start", NewGamePage::RectJson(startRect)}};
}
