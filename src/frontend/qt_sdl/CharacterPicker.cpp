/*
    Duotone: the new game's "Nate or Rosa" picker (GPL-3.0, same as melonDS). CharacterPicker.h.
*/
#include "CharacterPicker.h"

#include <QJsonArray>

#include "IRONNEWG_reader.h"
#include "NewGameSetup.h"

using namespace melonDS;
using namespace IronMailbox::Newg;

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

void CharacterPicker::paint(QPainter& p, int winW, int winH, bool keepRects)
{
    const QRectF keep[3] = {cards[0], cards[1], startRect};
    paintScreen(p, winW, winH);
    if (!keepRects) { cards[0] = keep[0]; cards[1] = keep[1]; startRect = keep[2]; }
}

// state.new_game.picker: the choice and where Nate, Rosa and Start are
QJsonObject CharacterPicker::state() const
{
    return QJsonObject{{"choice", pick == GenderGirl ? "girl" : "boy"}, {"done", confirmed},
                       {"nate", NewGamePage::RectJson(cards[0])}, {"rosa", NewGamePage::RectJson(cards[1])},
                       {"start", NewGamePage::RectJson(startRect)}};
}
