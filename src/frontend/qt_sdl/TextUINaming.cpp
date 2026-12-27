/*
    Duotone: the name screen's painting (GPL-3.0, same as melonDS): the card with who is named, the question and
    the name, above the keys (NameKeyboard.h). TextUI.h; TextUI.cpp reads the screen and works its keys.
*/
#include "TextUI.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QFont>
#include <QFontMetricsF>
#include <QPainterPath>

#include "CardPaint.h"
#include "GameData.h"
#include "MenuScreens.h"
#include "PanelStyle.h"
#include "PhoneNameCard.h"

using namespace melonDS;

namespace
{
const QColor TextColor(64, 64, 72);   // (as TextUI.cpp's)

// A species' name from the reader's tables, `fallback` when they don't have it. (As TextUI.cpp's)
QString SpeciesOr(int species, const QString& fallback)
{
    const QString n = GameData::SpeciesName(species);
    return n.isEmpty() ? fallback : n;
}
}

// A portrait from a whole standing figure (the intro art, trimmed): its top 34 % (the head and the
// shoulders), about square, centred on the head (the middle of the top fifth's opaque pixels:
// the arms and the bag reach out lower down)
QImage TextUI::HeadAndShoulders(const QImage& figure)
{
    if (figure.isNull()) return QImage();
    const int w = figure.width(), h = figure.height(), ch = std::max(1, int(std::lround(h * 0.34)));
    long long sum = 0, n = 0;
    for (int y = 0; y < h / 5; y++)
        for (int x = 0; x < w; x++)
            if (qAlpha(figure.pixel(x, y)) > 0) { sum += x; n++; }
    const int cw = std::min(w, ch), mid = n ? int(sum / n) : w / 2;
    return figure.copy(std::clamp(mid - cw / 2, 0, w - cw), 0, cw, ch);
}

// Who is being named, in `box` (whole device pixels): a starter's picture (a Pokemon's nickname,
// from the ROM: as tall as the box) or the trainer (the player, Hugh: his battle intro once when
// the card shows, then he stands, feet on the box's foot). Returns the width drawn (0: none).
qreal TextUI::paintNamingWho(QPainter& p, const QRectF& box, bool centred)
{
    const Naming& nm = state.naming;
    if (nm.species)
    {
        static const std::pair<int, const char*> pics[] = {{495, "snivy"}, {498, "tepig"}, {501, "oshawott"}};
        for (int k = 0; k < 3; k++)
            if (pics[k].first == nm.species)
            {
                loadStarterImages(0);
                const QImage& mon = starterImg[k];
                if (mon.isNull()) return 0;
                const qreal h = box.height(), w = h * mon.width() / mon.height();
                p.save();
                p.setRenderHint(QPainter::SmoothPixmapTransform, true);
                p.drawImage(QRectF(centred ? box.center().x() - w / 2 : box.left(), box.top(), w, h), mon);
                p.restore();
                return w;
            }
        return 0;
    }
    const int who = nm.rival ? 2 : nm.gender;
    if (who < 0 || who > 2) return 0;
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    if (who <= 1 && !namePortrait[who].isNull())
    {
        // the player: their intro art's head and shoulders, whole pixels, at most 85 % of the box
        // high, a little room above the hair (Playwright, 2026-12-10: "a bit higher ... so it can
        // breathe"; on the box's foot the hair nearly touched the card's top)
        const QImage& face = namePortrait[who];
        const qreal room = box.height() * 0.08;
        const int k = std::max(1, int(std::floor(std::min((box.height() * 0.85) / face.height(), box.width() / face.width()) * dpr)));
        const qreal w = face.width() * k / dpr, h = face.height() * k / dpr;
        const qreal y = box.top() + std::max(room, (box.height() - h) * 0.35);
        DrawSprite(p, face, QPointF(centred ? box.center().x() - w / 2 : box.left(), y), k, dpr);
        return w;
    }
    const long long now = clock.nowMs();
    const QImage* img = trainerFrame(who, playCard.elapsed(who, now), now);
    if (!img) return 0;
    // whole, inside the box (2026-12-03: was 112% of the card's height, the head stuck out over its top)
    const int k = std::max(1, int(std::floor(box.height() * dpr / img->height())));
    const qreal w = img->width() * k / dpr, h = img->height() * k / dpr;
    DrawSprite(p, *img, QPointF(centred ? box.center().x() - w / 2 : box.left(), box.bottom() - h), k, dpr);
    return w;
}

// The backdrop behind a name card: Hugh's red, else blue to dark (unless the caller filled it)
// The name card's backdrop: Hugh's red behind his, Juniper's dream behind the player's (with the
// choice cut), else the blue gradient. paintScene draws it over the whole window when the card
// sits in a safe area (fullBackdrop), the name screen otherwise.
void TextUI::paintNamingBackdrop(QPainter& p, int winW, int winH)
{
    if (fullBackdrop) return;
    if (state.naming.rival)
    {
        const long long nowMs = clock.nowMs();
        paintRivalBackdrop(p, winW, winH, nowMs);
        return;
    }
    if (dreamScene()) { paintDreamBackdrop(p, winW, winH); return; }   // the player's: in Juniper's dream
    QLinearGradient bg(0, 0, 0, winH);
    bg.setColorAt(0, QColor(40, 84, 150));
    bg.setColorAt(0.4, QColor(22, 28, 44));
    bg.setColorAt(1, QColor(14, 16, 24));
    p.fillRect(QRectF(0, 0, winW, winH), bg);
}

QString TextUI::namingQuestion() const
{
    const Naming& nm = state.naming;
    return nm.species ? QString("What do you want to name %1?").arg(SpeciesOr(nm.species, QString("it")))
         : nm.rival   ? QString("What's his name?")
                      : QString("What's your name?");
}

// The name screen. On a PC: a small name card along the top (who, the question, the name read
// back from the game with a caret and the count, a hint) and our full keys below it (2026-11-28).
// On a phone (card ku0k6y6i): the caught screen's name card (PhoneNameCard), placed as the caught
// screen places it (CardPaint::PlacePhoneCard in the window's safe rect; we paint in TextUI's safe
// area, so less safeOff); who is being named in the picture's place, then Done (the flat keys have
// no OK; START is Done too).
void TextUI::paintNaming(QPainter& p, int winW, int winH)
{
    syncRomPictures();
    const Naming& nm = state.naming;
    if (keyboard.flat())
    {
        paintNamingBackdrop(p, winW, winH);
        qreal s = 1;
        const QRectF card = CardPaint::PlacePhoneCard(MenuStyle::MakeCanvas(paintW, paintH, true).safe.translated(-safeOff), s);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        CardPaint::Frame(p, card, s);
        const PhoneNameCard::Parts parts = PhoneNameCard::Paint(p, card, s, namingQuestion(), {nm.name, nm.len, nm.max, false, nm.len < nm.max}, {{"Done", false}});
        QPainterPath who;
        who.addRoundedRect(parts.who, 16 * s, 16 * s);
        CardPaint::Rounded(p, parts.who, 16 * s, PanelStyle::Duo::Card, PanelStyle::Duo::Line, 2 * s);
        p.save();
        p.setClipPath(who);
        paintNamingWho(p, parts.who.adjusted(4 * s, 4 * s, -4 * s, -4 * s), true);
        p.restore();
        keyboard.paint(p, parts.keys);
        namingDone = parts.buttons[0];
        p.restore();
        return;
    }
    const qreal margin = std::max<qreal>(6, winH * 0.025);
    // the card keeps the top ~30% (no buttons: the keys have them)
    const qreal s = std::min(panelScale(winH), (winH * 0.29 - margin) / 92.0);
    const int unit = std::max(1, int(s + 0.5));
    paintNamingBackdrop(p, winW, winH);

    // the card: who on the left, the name on the right
    const qreal cw = std::min<qreal>(winW - 20 * s, (nm.species ? 400 : 330) * s),   // (wider for "What do you want to name ...?")
                ch = 92 * s;
    QRectF card(winW / 2 - cw / 2, margin, cw, ch);
    QPainterPath cp;
    cp.addRoundedRect(card, 10 * s, 10 * s);
    p.fillPath(cp, QColor(250, 250, 252, 248));
    p.setPen(QPen(QColor(96, 112, 136), std::max(1.5, 1.2 * s)));
    p.drawPath(cp);

    qreal left = card.left() + 12 * s;
    {
        p.save();
        p.setClipPath(cp);
        const QRectF box = nm.species ? QRectF(card.left() + 10 * s, card.center().y() - ch * 0.4, 0, ch * 0.8)
                                      : QRectF(card.left() + 8 * s, card.top() + 5 * s, 0, ch - 10 * s);
        if (const qreal w = paintNamingWho(p, box, false)) left = card.left() + w + (nm.species ? 20 : 18) * s;
        p.restore();
    }
    QFont big = pixelFont(unit), small = pixelFont(std::max(1, unit * 2 / 3)), name = pixelFont(unit * 2);
    qreal right = card.right() - 12 * s;
    const QString title = namingQuestion();
    {
        // the title in the pixel font, scaled down only if it still doesn't fit
        QFont tf = big;
        qreal tw = QFontMetricsF(tf).horizontalAdvance(title);
        if (tw > right - left) tf.setPixelSize(std::max(8, int(big.pixelSize() * (right - left) / tw)));
        p.setFont(tf);
    }
    p.setPen(TextColor);
    p.drawText(QRectF(left, card.top() + 10 * s, right - left, 18 * s), Qt::AlignLeft | Qt::AlignVCenter, title);

    // the name field, read back from the game, with a caret and the count
    QRectF field(left, card.top() + 34 * s, right - left, 40 * s);
    QPainterPath fp;
    fp.addRoundedRect(field, 6 * s, 6 * s);
    p.fillPath(fp, QColor(236, 242, 252));
    p.setPen(QPen(QColor(40, 104, 224), std::max(1.5, s)));
    p.drawPath(fp);
    QFontMetricsF nfm(name);
    p.setFont(name);
    p.setPen(TextColor);
    QRectF tr = field.adjusted(10 * s, 0, -10 * s, 0);
    p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter, nm.name);
    qreal caretX = tr.left() + nfm.horizontalAdvance(nm.name) + 2 * s;
    if (nm.len < nm.max)
        p.fillRect(QRectF(caretX, field.center().y() - nfm.height() * 0.4, std::max(2.0, 1.5 * s), nfm.height() * 0.8), QColor(40, 104, 224));
    p.setFont(small);
    p.setPen(QColor(120, 128, 146));
    p.drawText(QRectF(left, field.bottom() + 2 * s, right - left, 12 * s), Qt::AlignRight | Qt::AlignVCenter,
               QString("%1 / %2").arg(nm.len).arg(nm.max));
    const QString hint = keyboard.padShown() ? "A type  B delete  L shift  R symbols  START OK" : "Type, or click the keys below";
    p.drawText(QRectF(left, field.bottom() + 2 * s, right - left, 12 * s), Qt::AlignLeft | Qt::AlignVCenter, hint);
    // the keyboard: below the card, to the window's foot
    keyboard.paint(p, QRectF(margin, card.bottom() + margin, winW - 2 * margin, winH - card.bottom() - 2 * margin),
                   dreamScene() ? 150 : 235);   // (frosted over Juniper's dream: the mockup's)
}
