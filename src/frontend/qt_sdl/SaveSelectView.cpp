/*
    Duotone: the save screen in the new look: what it shows, and what is tapped, by name, in both looks
    (GPL-3.0, same as melonDS). SaveSelect.h; the drawing is SaveSelectLook.cpp's.
*/
#include <QLocale>
#include <QPainter>

#include "SaveSelect.h"
#include "SaveSelectLook.h"
#include "SaveSelectParts.h"
#include "EmuInstance.h"
#include "GameData.h"
#include "NewGameSetup.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;
using namespace SaveSelectParts;

// which look it has, once a frame: its paint, its taps and its state go by it
void SaveSelect::chooseLook()
{
    const RomArt* now = UiLook::ForAny(UiLook::Screen::Saves, TouchControls::PhoneLayout());
    if (now == art) return;
    art = now;
    confirming = false;
    targets.lost();
    sliding = false;
    list.letGo();
    list.show(sel);
    more.opened();
    placeVolume();
    update();
}

SaveView SaveSelect::view()
{
    SaveView v;
    v.picked = sel;
    v.at = list.at();
    for (const SaveInfo& save : saves)
    {
        SaveView::Save slot{save.valid, save.exists, {}, {}, {}, {}};
        if (save.valid)
        {
            slot.name = save.name;
            slot.place = place(save.zone);
            slot.time = PlayTime(save);
        }
        for (const SaveInfo::Mon& m : save.party)
        {
            QString name = m.egg ? QString("Egg") : !m.name.isEmpty() ? m.name : GameData::SpeciesName(m.species);
            if (name.isEmpty()) name = QString("#%1").arg(m.species);
            slot.party.push_back({name, m.egg ? QString() : QString("Lv.%1").arg(m.level), GameData::MonIcon(m.egg ? 0 : m.species)});
        }
        v.saves.push_back(slot);
    }
    const SaveInfo& cur = saves[sel];
    if (cur.valid)
    {
        const QLocale english(QLocale::English);
        v.rosa = cur.gender;
        v.badges = cur.badges;
        v.money = QString::fromUtf8("₽") + english.toString(cur.money);
        v.dex = QString("%1 caught, %2 seen").arg(cur.caught).arg(cur.seen);
        v.last = SavedWhen(cur.saved).replace("day, ", "day ");   // ("Today 20:44")
        v.settings = NewGameSetup::Describe(u16(cur.settings), true);
        v.portrait = portraitSrc[cur.gender];
        v.whole = portraitArt[cur.gender];
    }
    v.asks = confirming && !writesOnKeys();   // (else the question is on the keys)
    v.word = word;
    v.onDelete = confirmDelete;
    v.notice = notice;
    v.logo = logo;
    return v;
}

UiPrompts SaveSelect::prompts() const
{
    using namespace UiButton;
    auto hint = [this](int action) { return inst->controlHint(action); };
    if (confirming && writesOnKeys()) return UiPrompts(hint, {});
    if (confirming)   // (its letters are being typed: what isn't one, whatever it is in the game)
        return UiPrompts([](int) { KeyBindings::Hint h; h.name = "Esc"; return h; }, {{{}, word.isName ? "TYPE THE NAME" : "TYPE THE WORD"}, {{B}, "KEEP IT"}});
    std::vector<UiPrompt> list = {{{A}, saves[sel].valid ? "PLAY" : "NEW GAME"}};
    if (saves[sel].exists) list.push_back({{X}, "DELETE"});
    if (kyurem) list.push_back({{Y}, "HIDE"});
    return UiPrompts(hint, list);
}

void SaveSelect::paintLook(QPainter& p, QSizeF size, qreal cards, bool keep)
{
    UiPage page(p, TouchControls::PageRoom(int(size.width()), int(size.height()), UiPage::Low), *art, saves[sel].valid && saves[sel].gender, targets, keep);
    if (!kyurem) page.back(UiColours::Black);
    if (cards > 0)
    {
        p.setOpacity(cards);
        const SaveLook::List place(page);
        {
            const MenuScroll::Painting painting(keep);
            list.layout(SaveLook::List::Step * page.unit(), place.rows, Slots);
        }
        if (keep)
        {
            list.step();
            listAt = page.toWindow(place.view);
        }
        SaveLook::Paint(p, page, view(), prompts());
        more.paint(page, place.view, {qreal(Slots), qreal(place.rows), list.at()}, QDateTime::currentMSecsSinceEpoch(), keep);
    }
    if (picked) return;   // (the pick runs: he alone)
    // the volume stays while the rest is hidden, faint then unless it is used
    const bool used = sliding || !targets.pressed().isEmpty() || (volumeUsed.isValid() && volumeUsed.elapsed() < 900);
    p.setOpacity(uiHidden && !used ? 0.4 : 1.0);
    SaveLook::PaintVolume(page, {masterVolume(), kyurem != nullptr, uiHidden});
    p.setOpacity(1);
    if (!keys.shows()) return;
    SaveLook::Dim(page, keys.risen());
    keys.paint(p, TouchControls::PageRoom(int(size.width()), int(size.height()), UiPage::Low), size, false, keep);
}

// ---- what is tapped ------------------------------------------------------------------------------

// (today's look; the new one's: targets)
QString SaveSelect::nameAt(QPointF at) const
{
    if (confirming) return deleteRect.contains(at) ? QString(SaveNames::DeleteYes) : keepRect.contains(at) ? QString(SaveNames::Keep) : QString();
    for (int i = 0; i < Slots; i++) if (rowRect[i].contains(at)) return SaveNames::Slot(i);
    return playRect.contains(at) ? QString(SaveNames::Play) : deleteRect.contains(at) ? QString(SaveNames::Delete) : QString();
}

// was: the save that was picked when the finger came down; a tap on it plays it
void SaveSelect::act(const QString& name, int was)
{
    if (picked) return;                                                  // (the pick is running)
    if (name == SaveNames::Mute) { toggleMute(); return; }
    if (name == SaveNames::Hide) { toggleUi(); return; }
    if (uiHidden) return;                                                // hidden: only these answer
    if (confirming)
    {
        if (name == SaveNames::DeleteYes) doDelete();
        else if (name == SaveNames::Keep) keepSave();
        return;
    }
    for (int i = 0; i < Slots; i++)
        if (name == SaveNames::Slot(i))
        {
            if (i == was && i == sel) play();   // (a key or the controller may have picked another one meanwhile)
            else pick(i);
        }
    if (name == SaveNames::Play) play();
    else if (name == SaveNames::Delete) askDelete();
}
