/*
    Duotone: the new game's "Nate or Rosa" picker (GPL-3.0, same as melonDS). CharacterPicker.h.
*/
#include "CharacterPicker.h"

#include <QJsonArray>

#include "IRONNEWG_reader.h"
#include "CharacterPickerLook.h"
#include "NewGameSetup.h"

using namespace melonDS;
using namespace IronMailbox::Newg;

void CharacterPicker::open()
{
    pick = GenderBoy;
    confirmed = false;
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

QString CharacterPicker::nameAt(QPointF at) const
{
    if (cards[0].contains(at)) return Nate;
    if (cards[1].contains(at)) return Rosa;
    return startRect.contains(at) ? Start : QString();
}

// Nate / Rosa picks, Start confirms
void CharacterPicker::act(const QString& name)
{
    if (name == Start) confirm();
    else if (name == Nate || name == Rosa) move(name == Nate ? -1 : 1);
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

void CharacterPicker::paintLook(UiPage& page, PickerView& v, const UiPrompts& tips) const
{
    v.rosa = pick == GenderGirl;
    v.starting = confirmed;
    PickerLook::Paint(page, v, tips);
}

// state.new_game.picker: the choice and where Nate, Rosa and Start are
QJsonObject CharacterPicker::state(const UiTargets* look) const
{
    auto at = [&](const QString& name, const QRectF& today) { return NewGamePage::RectJson(look ? look->rect(name) : today); };
    return QJsonObject{{"choice", pick == GenderGirl ? "girl" : "boy"}, {"done", confirmed},
                       {"nate", at(Nate, cards[0])}, {"rosa", at(Rosa, cards[1])}, {"start", at(Start, startRect)}};
}
