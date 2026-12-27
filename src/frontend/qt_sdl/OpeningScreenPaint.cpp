/*
    Duotone: how the opening is painted (OpeningScreen.h; GPL-3.0, same as melonDS): its picture, the title
    cards, the choice and a phone's Skip button. What they do is in OpeningScreen.cpp.
*/
#include "OpeningScreen.h"

#include <algorithm>
#include <tuple>

#include <QDir>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QRadialGradient>

#include "OpeningLook.h"
#include "PanelStyle.h"

namespace
{
// the cards' sizes, as Map Studio's preview draws them (mapstudio/studio/src/cardpaint.rs), by
// the picture's shorter side: the main line, the small line, the logo's width, the veil behind
const qreal CardLine = 0.055, CardSmall = 0.022, CardLogo = 0.62, CardVeil = 0.38;
}

void OpeningScreen::paint(QPainter& p, const AppView& v)
{
    const qreal dpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;
    const QSize px(std::max(1, int(v.winW * dpr)), std::max(1, int(v.winH * dpr)));
    if (fading())
    {
        const qreal k = fadeClock.elapsed() / double(FadeMs);
        if (handover == Handover::ThroughWhite)   // (to white, white until stepThroughWhite lets go)
        {
            const qreal white = revealClock.isValid() ? 1 - std::min<qreal>(1, revealClock.elapsed() / double(RevealMs))
                                                      : std::min<qreal>(1, k);
            if (!shown.image.isNull()) paintPicture(p, v, shown.image, 1.0);
            p.fillRect(QRectF(0, 0, v.winW, v.winH), QColor(255, 255, 255, int(255 * white)));
            return;
        }
        if (k >= 1) { fadeClock.invalidate(); shown.image = QImage(); return; }
        paintPicture(p, v, shown.image, 1 - k * k * (3 - 2 * k));
        return;
    }
    if (!link) return;
    {
        // the size to draw at: IRON_OPENING_SIZE's; else a recording's while it runs (its paints
        // come every other frame), else the window's. A test's shot (another size) asks nothing:
        // it shows the picture drawn for the window, fitted
        QMutexLocker g(&link->lock);
        if (v.picture == AppPicture::Recording) { recordSize = px; recordSeen.start(); }
        if (!fixedSize.isEmpty()) link->ask.pixels = fixedSize;
        else if (v.picture == AppPicture::Recording || (recordSeen.isValid() && recordSeen.elapsed() < 500)) link->ask.pixels = recordSize;
        else if (v.keeps()) link->ask.pixels = px;
    }
    if (shown.image.isNull())
    {
        // loading (~0.1 s on a Mac): the Duotone dark with the spinner, as the loading cover
        p.fillRect(QRect(0, 0, v.winW, v.winH), PanelStyle::Duo::Bg);
        const int m = std::min(v.winW, v.winH);
        PanelStyle::Spinner(p, QPointF(v.winW / 2.0, v.winH / 2.0), m * 0.035, host.clock().nowMs());
        return;
    }
    fit(v);
    paintPicture(p, v, shown.image, 1.0);
    if (art) { paintLook(p, v); return; }
    paintCards(p, v);
    paintChoice(p, v);
    paintSkip(p, v);
}

// The picture fills the window, its shape kept (cut at the sides or the top and bottom if a
// recording's shape differs for a moment)
void OpeningScreen::paintPicture(QPainter& p, const AppView& v, const QImage& img, qreal opacity)
{
    if (img.isNull()) return;
    const qreal k = std::max(v.winW / qreal(img.width()), v.winH / qreal(img.height()));
    const QPointF at((v.winW - img.width() * k) / 2, (v.winH - img.height() * k) / 2);
    p.save();
    p.setOpacity(opacity);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(at, QSizeF(img.width() * k, img.height() * k)), img);
    p.restore();
}

void OpeningScreen::loadLogo()
{
    if (logoTried) return;
    logoTried = true;
    const QDir dir(QString::fromStdString(host.dataDir() + "/../assets/logos"));
    for (const QString& f : PanelStyle::LogoFiles(dir))
        if (logo.load(dir.filePath(f))) break;
}

// The title cards (the words from the library: flyview's cards), in our font, over a veil
void OpeningScreen::paintCards(QPainter& p, const AppView& v)
{
    if (shown.cards.empty()) return;
    const QRectF a = v.area;
    const qreal m = std::min(a.width(), a.height());
    for (const Opening::Card& c : shown.cards)
    {
        if (c.opacity <= 0.f) continue;
        p.save();
        p.setOpacity(c.opacity);
        QColor veil = PanelStyle::Duo::Edge;
        veil.setAlphaF(CardVeil);
        p.fillRect(QRect(0, 0, v.winW, v.winH), veil);
        if (c.kind == Opening::CardKind::Logo)
        {
            loadLogo();
            if (!logo.isNull())
            {
                const qreal w = std::min(m * CardLogo, a.width() * 0.9), h = w * logo.height() / logo.width();
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.drawImage(QRectF(a.center().x() - w / 2, a.center().y() - h / 2, w, h), logo);
                p.restore();
                continue;
            }
        }
        QFont font = p.font();
        const int linePx = std::max(PanelStyle::MinTextPx(14), int(m * CardLine));
        const int smallPx = std::max(PanelStyle::MinTextPx(9), int(m * CardSmall));
        PanelStyle::SetGameFont(font, linePx);
        p.setFont(font);
        qreal y = a.center().y() - (c.small.isEmpty() ? 0 : smallPx);
        const QRect line(int(a.x()), int(y - linePx), int(a.width()), linePx * 2);
        PanelStyle::OutlinedText(p, line, Qt::AlignCenter, c.line, PanelStyle::Duo::Pastel, PanelStyle::Duo::Edge);
        if (!c.small.isEmpty())
        {
            PanelStyle::SetGameFont(font, smallPx);
            p.setFont(font);
            const QRect small(int(a.x() + a.width() * 0.05), int(y + linePx * 0.95 - smallPx), int(a.width() * 0.9), smallPx * 3);
            PanelStyle::OutlinedText(p, small, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, c.small,
                                     PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
        }
        p.restore();
    }
}

// The chosen character's look (Playwright picked mockup E, 2026-12-10: "the spotlight with the
// marker's small ring"), as fractions of the actor's sprite rectangle (its 32-pixel frame:
// the feet sit about 90 % down it, the figure fills about the middle 60 % of its width)
namespace Spot
{
constexpr qreal FeetDown = 0.90;           // the feet, down the rectangle
constexpr qreal RingWide = 0.40;           // the ring's half-width, of the rectangle's width
constexpr qreal RingHigh = 0.14;           // its half-height, of the rectangle's height (lying on the floor)
constexpr qreal FigureWide = 0.30;         // half the figure's width, of the rectangle's (the ring's back arc hides behind it)
constexpr qreal LightUp = 0.50;            // the light's middle, above the feet, of the rectangle's height
constexpr qreal LightReach = 1.70;         // where the dark is full, of the rectangle's height
constexpr int Dark = 150;                  // the dark's alpha far from the light
constexpr int Warm = 30;                   // the light's tint (the character's colour) at its middle
}

// The spotlight on `r` (an actor's rectangle on screen): the scene darkens away from it, with a
// faint tint of `col` where the light falls (no colour: none). Two window-sized gradient fills are too dear for
// every frame of a phone's software paint, so they go into `cache` at a quarter of the size,
// drawn again only when the window, the spot or the colour changes (`key`), and stretched
static void paintSpotlight(QPainter& p, const QRectF& all, const QRectF& r, const QColor& col, QImage& cache, QString& key)
{
    constexpr qreal Shrink = 0.25;
    const QString want = QString("%1x%2 %3,%4,%5 %6").arg(all.width()).arg(all.height())
        .arg(qRound(r.center().x())).arg(qRound(r.bottom())).arg(qRound(r.height())).arg(col.rgba());
    if (want != key || cache.isNull())
    {
        const QSize small(std::max(1, qRound(all.width() * Shrink)), std::max(1, qRound(all.height() * Shrink)));
        cache = QImage(small, QImage::Format_ARGB32_Premultiplied);
        cache.fill(Qt::transparent);
        QPainter q(&cache);
        q.scale(Shrink, Shrink);
        const QPointF c(r.center().x(), r.top() + r.height() * (Spot::FeetDown - Spot::LightUp));
        const qreal reach = r.height() * Spot::LightReach;
        QRadialGradient dark(c, reach);
        dark.setColorAt(0.0, QColor(0, 0, 0, 0));
        dark.setColorAt(0.35, QColor(0, 0, 0, 0));
        dark.setColorAt(1.0, QColor(0, 0, 0, Spot::Dark));   // (past the radius the gradient pads with this)
        q.fillRect(all, dark);
        if (col.isValid())
        {
            QRadialGradient warm(c, reach * 0.6);
            warm.setColorAt(0.0, QColor(col.red(), col.green(), col.blue(), Spot::Warm));
            warm.setColorAt(1.0, QColor(col.red(), col.green(), col.blue(), 0));
            q.fillRect(all, warm);
        }
        key = want;
    }
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(all, cache);
    p.restore();
}

// The small ring on the floor round `r`'s feet: the front half over everything, the back half
// left off where the figure stands (it is behind the legs)
static void paintRing(QPainter& p, const QRectF& all, const QRectF& r, const QColor& col, qreal width)
{
    const QPointF feet(r.center().x(), r.top() + r.height() * Spot::FeetDown);
    const qreal rx = r.width() * Spot::RingWide, ry = r.height() * Spot::RingHigh;
    const QRectF ell(feet.x() - rx, feet.y() - ry, rx * 2, ry * 2);
    QPainterPath open;
    open.addRect(all);
    QPainterPath figure;
    figure.addRect(QRectF(r.center().x() - r.width() * Spot::FigureWide, r.top(), r.width() * Spot::FigureWide * 2, r.height()));
    const QColor glow(col.red(), col.green(), col.blue(), 90);
    for (int half = 0; half < 2; half++)   // 0: the back arc (top half), 1: the front arc
    {
        p.save();
        if (half == 0) p.setClipPath(open.subtracted(figure));
        p.setPen(QPen(glow, width * 3, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(ell, half * 180 * 16, 180 * 16);
        p.setPen(QPen(col, width, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(ell, half * 180 * 16, 180 * 16);
        p.restore();
    }
}

// The name under the chosen one, on a pill in the Duotone look with its colour round it
static void paintNameTag(QPainter& p, const QRectF& r, const QString& name, const QColor& col, qreal m)
{
    QFont font = p.font();
    const int px = std::max(PanelStyle::MinTextPx(12), int(m * 0.035));
    PanelStyle::SetGameFont(font, px);
    p.setFont(font);
    const qreal w = QFontMetricsF(font).horizontalAdvance(name) + px * 1.6, h = px * 1.7;
    const qreal top = r.top() + r.height() * (Spot::FeetDown + Spot::RingHigh) + px * 0.4;
    const QRectF tag(r.center().x() - w / 2, top, w, h);
    PanelStyle::DuoCard(p, tag, h / 2);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(col, std::max<qreal>(2, px * 0.12)));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(tag, h / 2, h / 2);
    p.restore();
    PanelStyle::OutlinedText(p, tag.toRect(), Qt::AlignCenter, name, PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
}

// The name the choice shows for a character (its tag, "Play as <name>?")
static const char* RoleName(Opening::Role who)
{
    return who == Opening::Role::Girl ? "Rosa" : "Nate";
}

// The choice: a spotlight on the one the cursor is on (once picked, the picked one), a small
// ring at its feet and its name below, in its colour (pink for Rosa, blue for Nate: the lead,
// 2026-12-03); the other stands in the dimmed scene
void OpeningScreen::paintChoice(QPainter& p, const AppView& v)
{
    const bool picked = shown.pick != Opening::Role::None;
    if (shown.phase != Opening::Phase::Choosing && !picked) return;
    const qreal m = std::min(v.area.width(), v.area.height());
    const QRectF all(0, 0, v.winW, v.winH);
    for (const Opening::Actor& a : shown.actors)
    {
        if (a.role != Opening::Role::Boy && a.role != Opening::Role::Girl) continue;
        if (a.role != (picked ? shown.pick : cursor)) continue;
        const bool girl = a.role == Opening::Role::Girl;
        const QColor col = girl ? PanelStyle::Duo::Pink : PanelStyle::Duo::Blue;
        const QRectF r(paintOffset + a.rect.topLeft() * paintScale, a.rect.size() * paintScale);
        if (r.isEmpty()) continue;   // (an actor with no picture: its spotlight would cover everything)
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        paintSpotlight(p, all, r, col, spot, spotKey);
        paintRing(p, all, r, col, std::max<qreal>(2, m * 0.005));
        p.restore();
        paintNameTag(p, r, RoleName(a.role), col, m);
    }
    if (v.keeps()) yesRect = noRect = QRect();
    if (picked) return;
    // the question, on a card at the bottom of the area (Juniper no longer asks it); once one is
    // picked, "Play as <name>?" with Yes / No on the card's right (the answer's highlight)
    QFont font = p.font();
    const int px = std::max(PanelStyle::MinTextPx(12), int(m * 0.045));
    PanelStyle::SetGameFont(font, px);
    p.setFont(font);
    const bool asked = asking != Opening::Role::None;
    const QString line = !asked ? QString("Pick your character")
                                : QString("Play as %1?").arg(RoleName(asking));
    const qreal h = px * (asked ? 2.6 : 2.0), bw = px * 3.6, bh = px * 1.8, gap = px * 0.6;
    const qreal textW = QFontMetricsF(font).horizontalAdvance(line) + px * 2.0;
    const qreal w = std::min(v.area.width() * 0.9, textW + (asked ? 2 * bw + gap * 2 : 0));
    const QRectF card(v.area.center().x() - w / 2, v.area.bottom() - h - m * 0.04, w, h);
    PanelStyle::DuoCard(p, card, h * 0.25);
    const QRectF text = asked ? QRectF(card.x(), card.y(), textW, h) : card;
    PanelStyle::OutlinedText(p, text.toRect(), Qt::AlignCenter, line, PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
    if (!asked) return;
    const QColor col = asking == Opening::Role::Girl ? PanelStyle::Duo::Pink : PanelStyle::Duo::Blue;
    const qreal by = card.center().y() - bh / 2;
    const QRect yes(int(card.right() - gap - 2 * bw - gap), int(by), int(bw), int(bh));
    const QRect no(int(card.right() - gap - bw), int(by), int(bw), int(bh));
    for (const auto& [r, word, isYes] : {std::tuple{yes, "Yes", true}, std::tuple{no, "No", false}})
    {
        PanelStyle::GameButton(p, r, isYes ? col : PanelStyle::Duo::Line, bh * 0.3);   // (No neutral: Nate's Yes is blue too)
        PanelStyle::OutlinedText(p, r, Qt::AlignCenter, word, PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
        if (isYes == askYes) PanelStyle::DuoHighlight(p, QRectF(r).adjusted(-3, -3, 3, 3), bh * 0.35);
    }
    if (v.keeps()) { yesRect = yes; noRect = no; }
}

// A phone has no Start key under the cover (its on-screen buttons are hidden): a Skip button in the
// area's corner while the flight plays
void OpeningScreen::paintSkip(QPainter& p, const AppView& v)
{
    if (v.keeps()) skipRect = QRect();
    if (!v.phone || shown.phase != Opening::Phase::Playing) return;
    const qreal m = std::min(v.area.width(), v.area.height());
    QFont font = p.font();
    const int px = std::max(PanelStyle::MinTextPx(12), int(m * 0.04));
    PanelStyle::SetGameFont(font, px);
    p.setFont(font);
    const QString word = "Skip";
    const int w = int(QFontMetricsF(font).horizontalAdvance(word) + px * 2.2), h = int(px * 2.0);
    const QRect r(int(v.area.right() - w - m * 0.03), int(v.area.bottom() - h - m * 0.03), w, h);
    PanelStyle::GameButton(p, r, PanelStyle::Duo::Blue, h * 0.3);
    PanelStyle::OutlinedText(p, r, Qt::AlignCenter, word, PanelStyle::Duo::Text, PanelStyle::Duo::Edge);
    if (v.keeps()) skipRect = r;
}

void OpeningScreen::paintLook(QPainter& p, const AppView& v)
{
    using namespace UiButton;
    using Says = OpeningShown::Says;
    OpeningShown o;
    o.cards = shown.cards;
    for (const Opening::Card& c : shown.cards)
        if (c.kind == Opening::CardKind::Logo) loadLogo();
    o.logo = logo;
    o.chosen = lit();
    o.name = RoleName(o.chosen);
    o.says = !choosing() ? Says::Nothing : asking != Opening::Role::None ? Says::Ask : Says::Pick;
    o.yes = askYes;
    const bool flies = shown.phase == Opening::Phase::Playing;
    o.skip = v.phone && flies;
    if (o.chosen != Opening::Role::None)
        for (const Opening::Actor& a : shown.actors)
        {
            if (a.role != Opening::Role::Boy && a.role != Opening::Role::Girl) continue;
            const QRectF r(paintOffset + a.rect.topLeft() * paintScale, a.rect.size() * paintScale);
            if (r.isEmpty()) continue;   // (an actor with no picture)
            o.figures.push_back({a.role, r});
            if (a.role == o.chosen) paintSpotlight(p, QRectF(0, 0, v.winW, v.winH), r, QColor(), spot, spotKey);
        }
    std::vector<UiPrompt> tips;
    if (o.says == Says::Pick) tips = {{{Left, Right}, "CHOOSE"}, {{A}, "OK"}};
    else if (o.says == Says::Ask) tips = {{{Up, Down}, "CHOOSE"}, {{A}, "OK"}, {{B}, "BACK"}};
    else if (flies) tips = {{{Start}, "SKIP"}};
    OpeningLook::Paint(p, v.area, *art, o, UiPrompts([this](int action) { return host.controlHint(action); }, tips), targets, v.keeps());
}
