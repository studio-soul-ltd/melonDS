/*
    Duotone: the red "!" in battles (GPL-3.0, same as melonDS). BattleBugButton.h.
*/
#include "BattleBugButton.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "BattlePanel.h"
#include "MenuScreens.h"
#include "PanelStyle.h"
#include "RoundMenu.h"
#include "RunCard.h"
#include "UiLook.h"
#include "UiPrompts.h"

using namespace melonDS;

namespace
{
constexpr UiPlace Corner{UiPlace::Left, UiPlace::Top};
constexpr int Under = 14;                      // from what is above it: the menu button, in a dungeon run the badge
constexpr int Clear = 24;                      // the words' distance from the foes' HP boxes
constexpr const char* WordsRow = "words";
}

bool BattleBugButton::up() const
{
    return host.game().scene == GameScene::Battle && battle.cornerFree() && !roundMenu.isOpen();
}

bool BattleBugButton::ownsSelect() const { return up() && !run.visible(); }

QPointF BattleBugButton::place(const UiPage& page, const AppView& v, qreal density) const
{
    const QPointF page0 = page.toWindow(QRect(0, 0, 1, 1), Corner).topLeft();
    const QRectF menu = RoundMenu::battleButton(QSizeF(v.winW, v.winH), v.phone, density);
    const qreal over = run.visible() ? std::max(menu.bottom(), run.badgeFoot(v, density)) : menu.bottom();
    // (in whole pixels of the page: the new look's are, but for the sums' last digits)
    return QPoint(qRound((menu.left() - page0.x()) / page.unit()), int(std::ceil((over - page0.y()) / page.unit() - 0.01)) + Under) - BugCornerLook::Button.topLeft();
}

void BattleBugButton::setWords(bool on)
{
    if (std::exchange(wordsOn, on) != on) rowsNow();
}

void BattleBugButton::setBadges(std::optional<int> n)
{
    // (read again every second on the map: the same number paints nothing again)
    const int now = n.value_or(-1);
    if (std::exchange(badges, now) != now) rowsNow();
}

void BattleBugButton::rowsNow()
{
    if (fullAllowed()) corner.extra(BugCornerView::Row{WordsRow, "SHOW FULL BUTTON", "", true, wordsOn});
    else corner.extra(std::nullopt);
    ver++;
}

void BattleBugButton::close()
{
    corner.shut();
    guardEnds = {};
    ver++;
}

void BattleBugButton::frame(const AppFrame&)
{
    const bool now = up();
    if (corner.isOpen() && !now)
    {
        corner.shut();
        guardEnds = Clock::now() + Guard;
        ver++;
    }
    if (now != upWas) { upWas = now; ver++; }
}

bool BattleBugButton::buttons(const AppFrame&, u32& mask, const AppButtons&)
{
    MenuPad pad = repeat.step(mask);
    if (guarding()) return true;
    if (corner.isOpen())
    {
        if (corner.picked() < 0) pad.a = false;   // (no row is marked yet: an A meant for the battle picks none)
        if (pad.any()) did(corner.pad(pad));
        return true;
    }
    if (!ownsSelect()) return false;
    mask |= DsButton::Select;
    // (a keyboard's Select is its Backspace, the battle's way back: that opens nothing)
    if (!pad.select || !host.padInUse()) return false;
    did(corner.pad(pad));
    return true;
}

void BattleBugButton::did(const BugCorner::Did& what)
{
    if (what.row >= int(BugCorner::Reports().size()))
    {
        setWords(!wordsOn);
        if (keepWords) keepWords(wordsOn);
    }
    else if (what.row >= 0)
    {
        corner.shut();
        host.activate(BugCorner::Reports()[what.row].page);
    }
    ver++;
}

void BattleBugButton::beginPaint(const AppView& v)
{
    if (v.keeps() && !up()) targets = {};
}

void BattleBugButton::paint(QPainter& p, const AppView& v)
{
    const RomArt* art = v.upright ? nullptr : UiLook::For(UiLook::Screen::Battle, v.phone);
    if (!art || !up())
    {
        if (v.keeps()) targets = {};
        return;
    }
    UiPage page(p, RoundMenu::room(QSizeF(v.winW, v.winH), v.phone), *art, v.game.rosa, targets, v.keeps());
    const QPointF at = place(page, v, PanelStyle::DeviceScale(p));
    BugCornerView view = corner.view();
    const QRectF words = page.toWindow(BugCornerLook::Words.translated(at.toPoint()), Corner);
    view.words = fullAllowed() && wordsOn && words.right() + Clear * page.unit() < battle.foesLeft();
    if (v.keeps()) wordsShown = view.words;
    const UiPrompts select([this](int action) { return host.controlHint(action); }, {{{UiButton::Select}, ""}});
    BugCornerLook::Paint(page, view, ownsSelect() && host.padInUse() ? select : UiPrompts({}, {}), Corner, at, at);
}

bool BattleBugButton::wantsPoint(QPoint at) const
{
    return takesEveryTap() || (up() && targets.at(at) == "corner.button");
}

bool BattleBugButton::press(QPoint at)
{
    if (!wantsPoint(at)) return false;
    if (guarding()) return true;
    host.messageTaps().tapped();   // (a move offer that comes up now doesn't take the next one)
    downAt = at;
    targets.press(at);
    return true;
}

void BattleBugButton::release(QPoint at, bool lost)
{
    const std::optional<QPoint> from = std::exchange(downAt, std::nullopt);
    const QString name = from && !lost ? targets.lift(at) : QString();
    const bool beside = from && !lost && targets.at(*from).isEmpty() && targets.at(at).isEmpty();
    targets.lost();
    if (!up() || guarding()) return;
    if (!name.isEmpty() || beside) did(corner.tap(name));
}

bool BattleBugButton::key(int qtKey, const QString&)
{
    if (guarding()) return true;
    if (!corner.key(qtKey)) return false;
    ver++;
    return true;
}

bool BattleBugButton::numberKey(int digit)
{
    if (guarding()) return true;
    if (!corner.isOpen()) return false;
    if (digit == 0) corner.shut();
    else if (const auto rows = corner.view().rows; digit <= int(rows.size())) did(corner.tap("corner." + QString::fromStdString(rows[digit - 1].key)));
    ver++;
    return true;
}

QJsonObject BattleBugButton::state() const
{
    QJsonObject s = corner.state([this](const QString& name) { return targets.rect(name); });
    s["up"] = up();
    s["words"] = up() && wordsShown;
    s["words_setting"] = wordsOn;
    s["badges"] = badges;
    s["guard"] = guarding();
    return s;
}

QString BattleBugButton::act(const QJsonObject& args)
{
#ifndef IRON_RELEASE
    if (args.contains("badges"))
    {
        setBadges(args["badges"].toInt());
        return {};
    }
#endif
    if (args["open"].toBool() && !up()) return "the button doesn't show now";
    const BugCorner::Did what = corner.act(args);
    if (!what.taken) return "battle_bug: {\"open\": true | false} or {\"pick\": \"send\" | \"save\" | \"log\" | \"words\"}";
    did(what);
    return {};
}
