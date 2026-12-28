/*
    Duotone: the Trainer Card in the new look, what the page says to its picture and what its controls do (GPL-3.0,
    same as melonDS; the page: MenuCardPage.h, the paint: MenuCardLook.h).

    The buttons are the approved picture's, not today's list down the side: the D-pad stands on what can be changed
    (the front), scrolls (the back), walks along the badges, moves the pen (the signature).
*/
#include "MenuCardPage.h"

#include <cmath>
#include <cstring>

#include <QDateTime>
#include <QLocale>

#include "AppShell.h"
#include "PokeSprite.h"

namespace CardScreen
{
namespace
{
// The game's texts (a/0/0/2): the card's own, the Trainers' kinds. Lines of the first
constexpr int CardText = 379, KindText = 383;
enum { LineId = 5, LineTime = 6, LineStarted = 7, LineHof = 8, LineRecords = 9, LineNatures = 35, Natures = 25, LineLeaders = 65 };
// The leaders' pictures (PokeSprite::renderTrainer), in the badges' order
constexpr int Leaders[8] = {97, 98, 95, 94, 99, 96, 100, 101};

QString Number(qulonglong n) { return QLocale(QLocale::English).toString(n); }
}

// Once per ROM, and only when the new look is on
void MenuCard::readForLook(const u8* rom, u32 length)
{
    if (rom == lookRom) return;
    lookRom = rom;
    cardText.clear();
    kindText.clear();
    PokeSprite ps;
    ps.setRom(rom, length);
    u32 n = 0;
    if (const u8* narc = ps.romFile("a/0/0/2", n))
    {
        cardText = GameData::TextLines(narc, n, CardText);
        kindText = GameData::TextLines(narc, n, KindText, ' ');
        for (QString& kind : kindText) kind.replace("PKMN", "Pokémon");   // (one sign of the game's each, PK and MN)
    }
    for (int i = 0; i < 8; i++)
    {
        PokeSprite::Anim a;
        figures[i] = ps.renderTrainer(Leaders[i], a) ? PokeSprite::Trim(PokeSprite::Picture(a, 1, -1)) : QImage();
    }
}

QString MenuCard::textLine(int line, const char* without) const { return line >= 0 && line < int(cardText.size()) ? cardText[line] : QString(without); }

const QImage& MenuCard::Drawn::of(const std::array<u8, SigW * SigH>& now)
{
    if (picture.isNull() || now != bits)
    {
        bits = now;
        picture = CardLook::Signature(now.data());
    }
    return picture;
}

std::vector<std::pair<QString, QString>> MenuCard::facts() const
{
    std::vector<std::pair<QString, QString>> rows = {{textLine(LineId, "ID No."), QString("%1").arg(data.id, 5, 10, QChar('0'))},
                                                     {textLine(LineTime, "TIME"), Clock(data.hours, data.minutes)},
                                                     {textLine(LineStarted, "ADVENTURE STARTED"), Date(data.started.y, data.started.m, data.started.d)},
                                                     {textLine(LineHof, "HALL OF FAME DEBUT"), data.hof.m ? Date(data.hof.y, data.hof.m, data.hof.d) : QString("--")}};
    if (data.hof.m) rows.push_back({"", Clock(data.hof.h, data.hof.mi)});   // (both don't fit on one line)
    for (size_t i = 0; i < data.records.size() && i < std::size(Records); i++) rows.push_back({textLine(LineRecords + int(i), Records[i].label), Number(data.records[i])});
    return rows;
}

CardView MenuCard::viewNow()
{
    CardView v;
    v.side = CardView::Side(view);
    v.rank = data.rank;
    v.said = message;
    v.earned = int(data.badges & 0xFF);
    v.badges = QString("%1 / 8").arg(__builtin_popcount(v.earned));
    switch (view)
    {
    case ViewFront:
        v.name = data.name;
        v.kind = data.kind >= 0 && data.kind < int(kindText.size()) ? kindText[data.kind] : QString("Pokémon Trainer");
        v.nature = textLine(LineNatures + data.nature, "—");
        v.dex = QString::number(data.dex);
        v.cap = CapText(capNow());
        v.money = "₽" + Number(data.money);
        v.time = Clock(data.hours, data.minutes);
        v.greeting = picks(LineCap) ? QStringList{capMeans()} : QStringList{"I am TRAINER!", "I’m pleased to meet you."};
        v.player = art[data.rosa ? 1 : 0];
        v.changes = data.changes;
        v.picked = padShown && (data.changes || line == LineCap) ? line : -1;
        break;
    case ViewBack:
        v.facts = facts();
        v.at = backScroll.at();
        v.signature = kept.of(data.sig);
        v.columns = int(std::lround(SigW * playback()));
        break;
    case ViewBadges:
    {
        const BadgeInfo& b = Badges[badgeSel];
        const bool his = v.earned >> badgeSel & 1;
        const QStringList who = textLine(LineLeaders + 3 * badgeSel, "").split('\n');
        v.badge = badgeSel;
        v.gym = who.size() == 2 ? who[0] : QString("%1 Leader").arg(b.gym);
        v.leader = his ? QString(b.leader) : QString("?????");
        if (his) v.motto = textLine(LineLeaders + 3 * badgeSel + 1, "").split('\n', Qt::SkipEmptyParts);
        v.badgeName = b.name;
        const Ymd& on = data.badgeDate[badgeSel];
        v.received = his ? Date(on.y, on.m, on.d) : QString("Not yet");
        v.badgeCap = CapText(badgeCap(badgeSel));
        v.obey = b.obey ? QString("Lv. %1").arg(b.obey) : QString("All");
        if (his) v.figure = figures[badgeSel];
        break;
    }
    case ViewSign:
        v.signature = drawn.of(edit);
        v.columns = int(std::lround(SigW * playback()));
        v.eraser = eraser;
        v.undo = !undoStack.empty();
        v.cursor = padShown || penDown;
        v.down = penDown;
        v.pen = pen;
        v.button = focus;
        break;
    }
    return v;
}

std::vector<UiPrompt> MenuCard::prompts() const
{
    using namespace UiButton;
    if (view == ViewFront && data.changes && !picks(LineCap)) return {{{A}, "CHANGE"}, {{L, R}, "FLIP"}, {{X}, "BADGES"}, {{B}, "BACK"}};
    if (view == ViewFront) return {{{L, R}, "FLIP"}, {{X}, "BADGES"}, {{B}, "BACK"}};
    if (view == ViewBadges) return {{{Left, Right}, "BADGES"}, {{X}, "CARD"}, {{B}, "BACK"}};
    if (view == ViewSign)
        return {{{Up, Down, Left, Right}, "MOVE"}, {{A}, "PEN DOWN OR UP"}, {{Y}, "ERASER"}, {{X}, "UNDO"}, {{Start}, "SAVE"}, {{B}, "BACK"}, {{L, R}, "BUTTONS"}, {{Select}, "PRESS"}};
    std::vector<UiPrompt> tips;
    if (backScroll.maxTop() > 0) tips.push_back({{Up, Down}, "MORE"});
    tips.push_back({{L, R}, "FLIP"});
    if (data.editable) tips.push_back({{Y}, "SIGN"});
    tips.push_back({{B}, "BACK"});
    tips.push_back({{A}, "PLAY"});
    return tips;
}

void MenuCard::paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep)
{
    UiPage page(p, c.room(UiPage::Low), *look, h.theme().rosa, targets, keep);
    const CardLook::Places at(page.high());
    if (view == ViewBack)
    {
        backScroll.layout(16 * 4 * page.unit(), at.rows, int(facts().size()));
        backScroll.step();
    }
    const CardView v = viewNow();
    CardLook::Paint(page, *look, v, UiPrompts([&](int a) { return h.controlHint(a); }, prompts()));
    if (view == ViewBack) more.paint(page, at.list(), {qreal(v.facts.size()), qreal(at.rows), v.at}, h.shell() ? h.shell()->clock().nowMs() : 0, keep);
    if (playStart) h.redraw();   // (the signature is written again)
    if (!keep) return;
    Hits hits;
    hits.panel = targets.rect("card.window");
    hits.card = targets.rect("card.face");
    hits.close = targets.rect("card.close");
    if (view == ViewSign) hits.sig = targets.rect("card.pad");
    for (int i = 0; view == ViewBadges && i < 8; i++) hits.badges.push_back(targets.rect(QString("card.badge.%1").arg(i)));
    keptBackList = view == ViewBack ? page.toWindow(at.list()) : QRectF();
    keptBackBar = QRectF();
    lastHits = hits;
}

// ---- input ---------------------------------------------------------------------------------------------
void MenuCard::padLook(MenuHost& h, const MenuPad& p)
{
    if (!p.any()) return;
    message.clear();
    h.redraw();
    if (p.start) { h.close(); return; }
    if (view == ViewBadges)
    {
        if (p.b || p.x || p.a) view = ViewFront;
        else if (p.dx) badgeSel = std::clamp(badgeSel + p.dx, 0, 7);
        return;
    }
    if (p.b) { leave(h); return; }
    if (p.x) { openBadges(); return; }
    if (p.l || p.r) { flip(); return; }
    if (view == ViewFront)
    {
        if (!p.dy && !(p.a && data.changes)) return;
        // (the first press shows where it stands)
        line = std::clamp(line + (padShown ? p.dy : 0), int(data.changes ? LineKind : LineCap), int(LineCap));
        padShown = true;
        if (p.a && line != LineCap) change(h, line);
        return;
    }
    if (p.y) press(h, "sign");
    else if (p.a) press(h, "play");
    else if (p.dy) backScroll.wheel(p.dy);
}

// The next kind, the next nature: the game's own card changes them so, one step for each touch
void MenuCard::change(MenuHost& h, int which)
{
    line = which;
    changing = true;
    h.answer(CmdCardChange, u32(which));
}

void MenuCard::leave(MenuHost& h)
{
    changing = false;
    h.answer(CmdCardBack);
}

// The signature's buttons with L and R; Select presses the one it stands on
void MenuCard::walkButtons(int by) { focus = focus < 0 ? 0 : std::clamp(focus + by, 0, int(std::size(CardLook::Buttons)) - 1); }

QString MenuCard::tappedInLook(QPointF from, QPointF to)
{
    const bool beside = targets.at(from).isEmpty() && targets.at(to).isEmpty();
    const QString tapped = targets.lift(to);
    return beside ? "card.away" : tapped;
}

void MenuCard::tap(MenuHost& h, const QString& name)
{
    message.clear();
    h.redraw();
    const QString what = name.mid(int(std::strlen("card.")));
    if (what == "close") h.close();
    else if (what == "back") { MenuPad p; p.b = true; pad(h, p); }
    else if (what == "away") { if (view != ViewSign) leave(h); }   // (a stroke that slips off the page must not lose the signature)
    else if (what == "face" || what == "flip") flip();
    else if (what == "kind" || what == "nature") { padShown = false; change(h, what == "kind" ? LineKind : LineNature); }
    else if (what == "cap") { padShown = !picks(LineCap); line = LineCap; }
    else if (what == "card") view = ViewFront;
    else if (what.startsWith("badge.")) badgeSel = std::clamp(what.mid(6).toInt(), 0, 7);
    else if (what != "window" && what != "pad") press(h, what);
}

bool MenuCard::scrollStick(MenuHost& h, float y)
{
    if (!look || view != ViewBack || !h.shell() || backScroll.maxTop() <= 0) return false;
    if (backScroll.stick(y, h.shell()->clock().nowMs())) h.redraw();
    return true;
}
}  // namespace CardScreen
