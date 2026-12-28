/*
    Duotone text overlay for melonDS (GPL-3.0, same as melonDS).
    The map's talk, its answers and the field popups in the new look (UiLook::Screen::Popups): the game's state
    as SpeechLook's and FieldPopupsLook's views, and where they were drawn, for the taps and the tests. TextUI.h;
    today's look: TextUIMessages.cpp and FieldPopupsPaint.cpp.
*/

#include <algorithm>

#include "GameData.h"
#include "RomArt.h"
#include "TextUI.h"
#include "TextUIShared.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "UiPage.h"

using namespace melonDS;
using namespace TextUIShared;

namespace
{
constexpr int LowerHalf = 12;          // a window from this row of tiles on is one at the foot
constexpr int PokeBall = 4;            // the item in the middle of Bianca's second card
}

std::optional<bool> TextUI::boxAtFoot()
{
    std::lock_guard<std::mutex> lock(mutex);
    if (state.starter.valid) return UiLook::For(UiLook::Screen::Starter, TouchControls::PhoneLayout()) != nullptr;
    if (!state.look)
    {
        if (state.messages.empty() && !state.menu.valid && !state.shopList.valid && !state.bag.valid) return {};
        return false;
    }
    bool foot = state.menu.valid || !popupCardRect.isEmpty();   // (the item's window also while it fades)
    for (const Message& m : state.messages)
    {
        if (m.panel) continue;
        if (!m.cardHidden && m.box.y < LowerHalf) return false;   // (a talk along the top: the button would be on it there)
        foot = true;
    }
    if (foot) return true;
    return {};
}

// tail: whether it may point at who speaks (not under Bianca's two cards, which stand where it would)
SpeechLook::Placed TextUI::paintSpeech(UiPage& page, const RomArt& art, const Message& m, bool tail)
{
    SpeechLook::View v;
    for (const Line& line : m.lines)
    {
        UiLine words;
        for (const Run& run : line) words.push_back({run.text, SpeechLook::Ink(run.color), true});
        v.lines.push_back(std::move(words));
    }
    v.atTop = m.box.y < LowerHalf;
    v.kind = m.style == Sign ? SpeechLook::Kind::Sign : SpeechLook::Kind::Talk;
    v.scrolled = m.scrollPx;
    v.more = m.more && !state.menu.valid;
    if (tail && m.style == Speech && state.tail && !shopTalkNow) v.speaker = paintW * *state.tail / 256.0;
    return SpeechLook::Paint(page, art, v);
}

TextUI::PaintedMessage TextUI::paintedAs(const UiPage& page, const RomArt& art, const Message& m, const SpeechLook::Placed& at) const
{
    PaintedMessage pm;
    pm.look = true;
    pm.box = page.toWindow(at.box, at.place).translated(-safeOff);
    pm.game = frameRect(m.box, paintW, paintH).translated(-safeOff);
    pm.fontPx = qRound(UiText::High(UiType::Speech) * page.unit());
    pm.lineH = SpeechLook::Pitch * page.unit();
    pm.style = m.style;
    pm.more = m.more && !state.menu.valid;
    for (const UiLine& line : at.lines)
    {
        qreal wide = 0;
        for (const UiRun& run : line)
        {
            wide += UiText::Width(art, run.words, UiType::Speech) * page.unit();
            pm.text += run.words;
        }
        pm.lineW.push_back(wide);
        pm.text += QChar('\n');
    }
    return pm;
}

UiRoom TextUI::phoneRoom() const { return UiRoom::Phone(TouchControls::ContentArea(paintW, paintH, 0), UiPage::Low); }

// A phone's talk box is higher than today's: the opening's figures stand above it (IntroDream::standAbove)
std::optional<qreal> TextUI::talkBoxTop(QPainter& p) const
{
    if (!state.look || !TouchControls::PhoneLayout()) return std::nullopt;
    const UiPage page(p, phoneRoom(), *state.look, false);
    return page.toWindow(SpeechLook::Box(false), UiPage::Foot).top();
}

// The painter is at the safe area's corner; the look's page is the whole window (a phone's: its own safe area),
// so it is drawn from the window's corner and what is recorded goes back to the safe area's
void TextUI::paintLook(QPainter& p)
{
    const RomArt& art = *state.look;
    p.save();
    p.translate(-safeOff);
    const QRectF window(0, 0, paintW, paintH);
    // (in the opening the field popups haven't read the player yet)
    const bool rosa = state.intro.valid ? state.intro.sel == 1 : fieldPopups.playsRosa();
    UiPage page(p, TouchControls::PhoneLayout() ? phoneRoom() : UiRoom(window), art, rosa);

    FieldPopups::MenuView menu;
    if (state.menu.valid) menu = {QStringList(state.menu.items.begin(), state.menu.items.end()), state.menu.top, state.menu.rows, state.menu.cursor};
    const bool biancasCards = !state.intro.valid && FieldPopups::IsYesNo(menu.items) && fieldPopups.asksBianca();
    if (biancasCards) FieldPopupsLook::Dim(page);

    FieldPopupsLook::Clear clear;
    UiLine found;                      // what the item's window says in a talk's place
    std::vector<PaintedMessage> paintedNow;
    for (const Message& m : state.messages)
    {
        if (m.panel) continue;
        if (m.cardHidden)
        {
            for (const Line& line : m.lines)
            {
                if (!found.empty()) found.push_back({" ", UiInks::Found});
                for (const Run& run : line) found.push_back({run.text, run.color ? UiInks::FoundName : UiInks::Found, true});
            }
            continue;
        }
        const SpeechLook::Placed at = paintSpeech(page, art, m, !biancasCards);
        clear.add(at);
        paintedNow.push_back(paintedAs(page, art, m, at));
        messageRects.push_back(paintedNow.back().box);
    }
    {
        std::lock_guard<std::mutex> lk(paintedLock);
        painted = std::move(paintedNow);
    }

    popupCardRect = QRectF();
    if (!state.intro.valid)
        popupCardRect = fieldPopups.paintCards(p, page, art, clear, found, [](int item) { return GameData::ItemIcon(item); }, itemName).translated(-safeOff);
    if (state.menu.valid)
        for (const QRectF& r : fieldPopups.paintMenu(page, art, menu, clear, GameData::ItemIcon(PokeBall), controlHint))
            rowRects.push_back(r.isEmpty() ? QRectF() : r.translated(-safeOff));
    p.restore();
}

// ---- a list with rows that have no room in ours, though the game's window shows them: a drag or the wheel
// walks the game's cursor, and ours shows the rows round it

bool TextUI::rowsHidden() const
{
    return std::any_of(rowRects.begin(), rowRects.end(), [](const QRectF& r) { return r.isEmpty(); });
}

int TextUI::middleRow() const
{
    int first = -1, last = -1;
    for (int i = 0; i < int(rowRects.size()); i++)
        if (!rowRects[i].isEmpty())
        {
            if (first < 0) first = i;
            last = i;
        }
    return state.menu.top + (first + last + 1) / 2;
}

int TextUI::menuWalkTo(int from, int rows) const { return std::clamp(from + rows, 0, std::max(0, int(state.menu.items.size()) - 1)); }
