/*
    Duotone: the field popups in the new look (GPL-3.0, same as melonDS): what is up now as FieldPopupsLook's
    views, and the record of what was drawn. Today's look: FieldPopupsPaint.cpp. See FieldPopups.h.
*/

#include <QElapsedTimer>

#include "FieldPopups.h"

using namespace FieldPopupsLook;

namespace
{
constexpr int KeyItems = 4;            // the pocket whose things aren't counted
const char* const Pockets[] = {"ITEMS", "MEDICINE", "TMs & HMs", "BERRIES", "KEY ITEMS"};
}

std::vector<QRectF> FieldPopups::paintMenu(UiPage& page, const RomArt& art, const MenuView& m, const Clear& clear, const QImage& ball, const Hint& hint)
{
    QElapsedTimer timer;
    timer.start();
    const bool yesNo = IsYesNo(m.items);
    bool ask;
    QImage bianca;
    {
        std::lock_guard<std::mutex> g(lock);
        ask = yesNo && askBianca;
        bianca = biancaPic;
    }
    const UiPrompt ok{{UiButton::A}, "OK"}, back{{UiButton::B}, "BACK"};
    std::vector<QRectF> rects;
    if (ask)
    {
        yesNoSideways = true;
        rects = Paint(page, art, Lesson{bianca, ball, m.cursor, playsRosa()}, clear, UiPrompts(hint, {{{UiButton::Left, UiButton::Right}, "CHOOSE"}, ok}));
    }
    else
    {
        const Answers answers{m.items, m.top, m.rows, m.cursor, yesNo};
        yesNoSideways = Sideways(page, answers);
        rects = Paint(page, art, answers, clear, UiPrompts(hint, {{{UiButton::Up, UiButton::Down}, "CHOOSE"}, ok, back}));
    }
    notePaint(yesNo ? 3 : 4, timer.nsecsElapsed() / 1e6);
    menuDrawn(rects, ask ? "bianca_ask" : yesNo ? "yesno" : "list", m.cursor - m.top, true);
    return rects;
}

QRectF FieldPopups::paintCards(QPainter& p, UiPage& page, const RomArt& art, const Clear& clear, const UiLine& said,
                               const std::function<QImage(int)>& icon, const std::function<QString(int)>& name)
{
    const Up up = cardsUp(clock.nowMs());
    QRectF item, drawn;
    if (up.cardUp)
    {
        QElapsedTimer timer;
        timer.start();
        const Card& c = up.card;
        Item v;
        {
            std::lock_guard<std::mutex> g(lock);
            if (!said.empty())
            {
                lastSaid = said;
                lastSaidOf = c.startMs;
            }
            if (c.standsIn && lastSaidOf == c.startMs) v.words = {lastSaid};
        }
        if (v.words.empty()) v.words = {{{name(c.item), UiInks::FoundName}, {QString::fromUtf8(" ×%1").arg(c.count), UiInks::Found}}};
        if (c.pocket >= 0) v.pocket = Pockets[c.pocket];
        v.held = c.pocket == KeyItems ? 0 : c.total;
        v.icon = icon(c.item);
        v.waiting = c.on && c.standsIn && c.waiting;
        p.setOpacity(up.cardAlpha);
        drawn = item = Paint(page, art, v, clear);
        notePaint(1, timer.nsecsElapsed() / 1e6);
    }
    int noteHigh = 0;
    if (up.noteUp)
    {
        p.setOpacity(up.noteAlpha);
        drawn |= Paint(page, art, FieldPopupsLook::Note{up.note.title, up.note.line}, clear, noteHigh);
    }
    p.setOpacity(1);
    cardsDrawn(p, up, drawn, noteHigh, false);
    return item;
}
