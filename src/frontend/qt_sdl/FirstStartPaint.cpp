/*
    Duotone: the first start page's painting (GPL-3.0, same as melonDS).
    FirstStart.h. The places it fills (chooseRect, retryRect) are what FirstStart.cpp taps.
*/
#include "FirstStart.h"

#include <algorithm>

#include <QDateTime>
#include <QDir>
#include <QFontMetrics>
#include <QImage>
#include <QMainWindow>
#include <QPainter>
#include <QPainterPath>

#include "EmuInstance.h"
#include "FirstStartLook.h"
#include "PanelStyle.h"
#include "TouchControls.h"
#include "Window.h"

using namespace PanelStyle;

void FirstStart::loadLogo()
{
    if (!logo.isNull()) return;
    const QDir ld(dir + "/assets/logos");
    const QStringList files = LogoFiles(ld);
    if (!files.isEmpty()) logo.load(ld.filePath(files.first()));
}

// ---- the new look --------------------------------------------------------------------------------

// The folder as the player knows it: their home is ~ where that is written so
static QString FolderShown(const QString& dir)
{
    const QString path = QDir::cleanPath(dir);
#if defined(Q_OS_MACOS) || (defined(Q_OS_LINUX) && !defined(__ANDROID__))
    if (path.startsWith(QDir::homePath() + "/")) return "~" + path.mid(QDir::homePath().size());
#endif
    return QDir::toNativeSeparators(path);
}

FirstStartView FirstStart::view(const Shown& now)
{
    loadLogo();
    FirstStartView v;
    v.page = now.state != -1 ? FirstStartView::Page::Works : now.ask ? FirstStartView::Page::Asks : FirstStartView::Page::Failed;
    if (now.state != -1)
    {
        v.step = now.step;
        v.progress = now.progress;
    }
    else v.error = now.error;
    if (now.ask)
    {
        v.folder = FolderShown(dir);
        v.onRetry = focusBtn == BtnRetry;
    }
    v.logo = logo;
    return v;
}

UiPrompts FirstStart::prompts(const Shown& now) const
{
    using namespace UiButton;
    auto* window = qobject_cast<MainWindow*>(parentWidget());
    EmuInstance* inst = window ? window->getEmuInstance() : nullptr;
    auto hint = [inst](int action) { return inst ? inst->controlHint(action) : KeyBindings::Hint(); };
    if (now.state != -1) return UiPrompts(hint, {});
    if (now.ask) return UiPrompts(hint, {{{Up, Down}, "CHOOSE"}, {{A}, "OK"}});
    return UiPrompts(hint, {{{A}, "OK"}});
}

void FirstStart::paintLook(QPainter& p, QSizeF size, const Shown& now, bool keep)
{
    FirstStartLook::Paint(p, QRectF(QPointF(), size), view(now), prompts(now), targets, keep);
}

// ---- today's -------------------------------------------------------------------------------------

void FirstStart::paintScreen(QPainter& p, const Shown& now)
{
    const int w = width(), h = height();
    p.fillRect(rect(), Duo::Bg);

    // one layout unit: the card (52 x 30 units) and everything on it fit the window at any size
    // (a fixed minimum of 8 px made a small window's buttons run over each other and the text);
    // a phone: the card fills the window less its cutout (bigger letters, finger-sized buttons)
    const bool phone = TouchControls::PhoneLayout();
    const QRect area = phone ? TouchControls::FullArea(w, h).toRect() : rect();
    const int aw = area.width(), ah = area.height();
    const int u = phone ? std::max(3, std::min(aw / 46, ah / 31)) : std::max(3, std::min({std::min(w, h) / 40, w / 56, h / 34}));
    const int cw = std::min(aw - 2 * u, u * (phone ? 44 : 52)), ch = std::min(ah - 2 * u, u * 30);
    const QRect card(area.x() + (aw - cw) / 2, area.y() + (ah - ch) / 2, cw, ch);
    DuoCard(p, card, u * 1.2);

    const int state = now.state;
    const bool ask = now.ask;

    // the logo (smaller while asking: the words and the button need the room)
    int y = card.y() + u * 2;
    loadLogo();
    QFont font = p.font();
    if (!logo.isNull())
    {
        const int lw = cw * (ask ? 0.42 : 0.55), lh = logo.height() * lw / std::max(1, logo.width());
        const int lhMax = ch * (ask ? 0.2 : 0.34), lh2 = std::min(lh, lhMax), lw2 = lw * lh2 / std::max(1, lh);
        p.drawImage(QRect(card.center().x() - lw2 / 2, y, lw2, lh2), logo);
        y += lh2 + u;
    }
    else
    {
        SetGameFont(font, u * 3);
        p.setFont(font);
        OutlinedText(p, QRect(card.x(), y, cw, u * 4), Qt::AlignCenter, "DUOTONE");
        y += u * 5;
    }

    const QString &step = now.step, &error = now.error;
    const QRect inner = card.adjusted(u * 2, 0, -u * 2, 0);
    retryRect = chooseRect = QRect();
    if (state != -1)
    {
        SetGameFont(font, std::max(7, int(u * 1.6)));
        p.setFont(font);
        OutlinedText(p, QRect(inner.x(), y, inner.width(), u * 2.5), Qt::AlignCenter, "Setting up Duotone");
        y += u * 3;
        SetGameFont(font, std::max(7, int(u * 1.2)));
        p.setFont(font);
        p.setPen(Duo::Dim);
        p.drawText(QRect(inner.x(), y, inner.width(), u * 2), Qt::AlignCenter, step.isEmpty() ? "Starting" : step);
        y += u * 3;
        // the bar: a dark track, the blue-to-pink fill
        const QRectF track(inner.x() + u * 2, y, inner.width() - u * 4, u * 1.2);
        QPainterPath tp;
        tp.addRoundedRect(track, track.height() / 2, track.height() / 2);
        p.fillPath(tp, Duo::Card2);
        const qreal f = std::clamp(now.progress, 0, 100) / 100.0;
        if (f > 0)
        {
            QRectF fill = track;
            fill.setWidth(std::max(track.height(), track.width() * f));
            QPainterPath fp;
            fp.addRoundedRect(fill, fill.height() / 2, fill.height() / 2);
            p.fillPath(fp, DuoGradient(track));
        }
        y += u * 2.5;
        Spinner(p, QPointF(card.center().x(), std::min<qreal>(y + u * 1.5, card.bottom() - u * 2)), u * 1.2,
                QDateTime::currentMSecsSinceEpoch());   // (real time: before the game starts, no video)
        return;
    }

    if (ask)
    {
        // "Choose your Black 2 file...": one plain sentence, what was wrong with the last file
        // (if one was tried), the big button; at the bottom the old way (copy it into the folder)
        SetGameFont(font, std::max(7, int(u * 1.6)));
        p.setFont(font);
        OutlinedText(p, QRect(inner.x(), y, inner.width(), u * 2.5), Qt::AlignCenter, "Your Pokémon Black 2 is needed");
        y += u * 2.8;
        SetGameFont(font, std::max(7, int(u * 1.2)));
        p.setFont(font);
        p.setPen(Duo::Text);
        p.drawText(QRect(inner.x(), y, inner.width(), u * 2.6), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                   "Pick the Black 2 (.nds) file you dumped from your cartridge.");
        y += u * 2.8;
        if (!error.isEmpty())
        {
            SetGameFont(font, std::max(7, int(u * 1.1)));
            p.setFont(font);
            p.setPen(Duo::Amber);
            p.drawText(QRect(inner.x(), y, inner.width(), u * 3.4), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, error);
        }
        y += u * 3.4;
        // the big button
        const int bw = std::min(inner.width(), u * 30), bh = u * 4.6;
        chooseRect = QRect(card.center().x() - bw / 2, y, bw, bh);
        GameButton(p, chooseRect, Duo::Blue, bh * 0.3);
        if (pressedBtn == BtnChoose) p.fillRect(chooseRect.adjusted(u / 2, u / 2, -u / 2, -u / 2), QColor(255, 255, 255, 24));
        if (padUsed && focusBtn == BtnChoose) DuoHighlight(p, QRectF(chooseRect).adjusted(-u * 0.5, -u * 0.5, u * 0.5, u * 0.5), bh * 0.36, std::max(2, u / 3));
        SetGameFont(font, std::max(8, int(bh * 0.42)));
        p.setFont(font);
        OutlinedText(p, chooseRect, Qt::AlignCenter, "Choose your Black 2 file...");
        // the old way, small: the folder it's found in, and Look again
        const int rh = u * 2.6, rw = u * 11;
        const int ry = card.bottom() - u * 1.5 - rh;
        retryRect = QRect(inner.right() - rw, ry, rw, rh);
        GameButton(p, retryRect, Duo::Pink, rh * 0.3);
        if (pressedBtn == BtnRetry) p.fillRect(retryRect.adjusted(u / 3, u / 3, -u / 3, -u / 3), QColor(255, 255, 255, 24));
        if (padUsed && focusBtn == BtnRetry) DuoHighlight(p, QRectF(retryRect).adjusted(-u * 0.4, -u * 0.4, u * 0.4, u * 0.4), rh * 0.36, std::max(2, u / 3));
        SetGameFont(font, std::max(7, int(rh * 0.42)));
        p.setFont(font);
        OutlinedText(p, retryRect, Qt::AlignCenter, "Look again");
        SetGameFont(font, std::max(6, int(u * 0.85)));
        p.setFont(font);
        p.setPen(Duo::Dim);
        const QRect fr(inner.x(), ry - u * 0.4, inner.width() - rw - u, rh + u * 0.8);
        const QString folder = QFontMetrics(font).elidedText(QDir::toNativeSeparators(dir), Qt::ElideMiddle, fr.width());
        p.drawText(fr, Qt::AlignLeft | Qt::AlignVCenter, "Or copy it into this folder, then press Look again:\n" + folder);
        return;
    }

    // another problem (making the game, its files): its words and Try again
    SetGameFont(font, std::max(7, int(u * 1.5)));
    p.setFont(font);
    OutlinedText(p, QRect(inner.x(), y, inner.width(), u * 2.5), Qt::AlignCenter, "Something went wrong");
    y += u * 3;
    SetGameFont(font, std::max(7, int(u * 1.1)));
    p.setFont(font);
    p.setPen(Duo::Text);
    const int by = card.bottom() - u * 5;
    p.drawText(QRect(inner.x(), y, inner.width(), by - y - u), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, error);
    const int bw = u * 13, bh = u * 3;
    retryRect = QRect(card.center().x() - bw / 2, by, bw, bh);
    GameButton(p, retryRect, Duo::Pink, bh * 0.3);
    if (padUsed) DuoHighlight(p, QRectF(retryRect).adjusted(-u * 0.4, -u * 0.4, u * 0.4, u * 0.4), bh * 0.36, std::max(2, u / 3));
    SetGameFont(font, std::max(7, int(bh * 0.45)));
    p.setFont(font);
    OutlinedText(p, retryRect, Qt::AlignCenter, "Try again");
}
