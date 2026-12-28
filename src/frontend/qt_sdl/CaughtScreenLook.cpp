/*
    Duotone: the caught screen in the new look (GPL-3.0, same as melonDS). See CaughtScreenLook.h.
*/
#include "CaughtScreenLook.h"

#include <algorithm>

#include <QJsonArray>

#include "AffixScreens.h"
#include "GameData.h"
#include "MonShapes.h"
#include "TouchControls.h"
#include "UiColours.h"
#include "UiKeySheet.h"
#include "UiLook.h"
#include "UiPrompts.h"

using namespace melonDS;

namespace
{
constexpr int StatsTab = 1, MovesTab = 2, AffixesTab = 3, Tabs = 4;   // CaughtScreen::tab; the Summary has its stats on Info
constexpr const char* TabNames[] = {"info", nullptr, "moves", "affixes"};
constexpr QPoint IconFoot{140, 168};                   // as every nickname's (NamingScreen.cpp)

// The Pokedex's footprint, black on clear: a member of a/1/6/5 for every National number, 16 x 16 at the start of its
// tiles, the lower half first. Null: the ROM has none for it (150 of them, and all that are newer than it)
QImage Footprint(const PokeSprite& rom, int species)
{
    constexpr int Members = 5, Last = 649, Pixels = 48, TileBytes = 32, Side = 16, Used = 6;
    if (species < 1 || species > Last) return {};
    u32 len = 0;
    const u8* narc = rom.romFile("a/1/6/5", len);
    if (!narc) return {};
    const std::vector<u8> data = PokeSprite::NarcMember(narc, len, species + Members);
    if (data.size() < size_t(Pixels + Used * TileBytes)) return {};
    QImage out(Side, Side, QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    bool any = false;
    for (int y = 0; y < Side; y++)
        for (int x = 0; x < Side; x++)
        {
            const int tile = (y < 8 ? 4 : 0) + x / 8;
            const u8 two = data[Pixels + tile * TileBytes + (y % 8) * 4 + (x % 8) / 2];
            if (!(x % 2 ? two >> 4 : two & 15)) continue;
            out.setPixel(x, y, UiColours::Black);
            any = true;
        }
    return any ? out : QImage();
}
}

// ---- what the caught screen tells it --------------------------------------------------------------

// A phone's and a computer's are switched one by one; an upright window has today's card
void CaughtScreen::NewLook::choose() { art = upright ? nullptr : UiLook::For(UiLook::Screen::Caught, TouchControls::PhoneLayout()); }

void CaughtScreen::NewLook::begin()
{
    choose();
    rosa = host.game().rosa;
    targets = {};
    icon = caught.spriteOk ? QImage() : GameData::MonIcon(caught.mon.species);
    foot = Footprint(caught.sprites, caught.mon.species);
    types.clear();
    DuoSpeciesFacts facts{};
    if (duo_data_species(u16(caught.mon.species), &facts))
        for (int i = 0; i < (facts.types[0] == facts.types[1] ? 1 : 2); i++) types.push_back(GameData::TypeIcon(facts.types[i]));
    summary.reset();
    moveFocus = 0;
    heard.clear();
    sent = {};
    stepped();
}

void CaughtScreen::NewLook::stepped()
{
    targets.lost();
    scroll.reset();
    scrollSign.opened();
    closedFor = Again;
    if (caught.step == Step::Name) page.begin(field(), host.padInUse());
}

void CaughtScreen::NewLook::nameScreenUp() { send(caught.earlyName); }

void CaughtScreen::NewLook::frame()
{
    choose();
    const TextUI::NamingShown game = text.namingShown();
    if (caught.phase == Naming) heard = game.name;
    // (the same name with keys left isn't the answer: a letter typed and taken back at once is still to come)
    if (sent.frames < Unheard) sent.frames = heard == sent.name && !game.keysLeft ? Unheard : sent.frames + 1;
    // A phone's keyboard, once the game's own screen is up: an open sheet has the buttons first, and until then the
    // caught screen presses A through the game's pages
    if (!art || !TouchControls::PhoneLayout() || !takesName()) return;
    UiKeySheet& sheet = host.keySheet();
    if (sheet.isOpen()) closedFor = 0;
    else if (closedFor++ >= Again) sheet.open(*art, [this] { return art && takesName(); }, field());
}

// ---- the nickname ---------------------------------------------------------------------------------

// A tap on the game's own keyboard takes some frames to be a letter of the name
QString CaughtScreen::NewLook::typed() const
{
    if (caught.phase == Starting) return caught.earlyName;
    return sent.frames < Unheard ? sent.name : heard;
}

UiNamePage::Field CaughtScreen::NewLook::field()
{
    UiNamePage::Field f;
    f.text = [this] { return typed(); };
    f.type = [this](const QString& s) {
        if (caught.phase == Starting) return caught.typeEarly(0, s);
        send(typed() + s);
        text.typeKey(s, 0);
    };
    f.erase = [this] {
        if (caught.phase == Starting) return caught.typeEarly(Qt::Key_Backspace, QString());
        send(typed().chopped(std::min<int>(1, typed().size())));
        text.typeKey(QString(), Qt::Key_Backspace);
    };
    f.done = [this] { caught.finish(text, typed().isEmpty() ? Ask::Keep : Ask::Done); };
    f.letters = UiKeySheet::Letters::Name;
    f.most = caught.nameMax;
    f.stays = true;
    f.over = UiRoom::Phone(QRectF(), UiPage::Low);
    f.rosa = rosa;
    f.empty = "KEEP NAME";
    return f;
}

// ---- input ----------------------------------------------------------------------------------------

// What the finger is near enough to counts as touched (UiTargets::Least)
QPointF CaughtScreen::NewLook::felt(QPointF at) const
{
    const QRectF r = targets.rect(targets.at(at));
    if (r.isEmpty() || r.contains(at)) return at;
    return {std::clamp(at.x(), r.left() + 1, r.right() - 1), std::clamp(at.y(), r.top() + 1, r.bottom() - 1)};
}

void CaughtScreen::NewLook::press(QPoint at)
{
    if (!asks()) return;
    if (caught.step == Step::Name) { page.press(at); return; }
    targets.press(at);
    if (caught.step != Step::Details) return;
    const QPointF on = felt(at);
    scroll.letGo();
    if (scroll.scrolls() && scrollView.contains(on)) scroll.press(on, AffixLines::NowMs());
    if (caught.tab == AffixesTab) caught.asked.press(on, AffixLines::NowMs());
}

void CaughtScreen::NewLook::drag(QPoint at)
{
    if (caught.step == Step::Name) { page.drag(at); return; }
    targets.drag(at);
    if (caught.step != Step::Details || !scroll.drag(at, AffixLines::NowMs())) return;
    targets.lost();   // (it scrolls: no tap)
    caught.asked.release(true, AffixLines::NowMs());
}

void CaughtScreen::NewLook::release(QPoint at, bool lost)
{
    lost = lost || !asks();
    if (caught.step == Step::Name) { page.release(at, lost, field()); return; }
    if (lost) scroll.letGo();
    else if (caught.step == Step::Details) lost = scroll.lift(at, AffixLines::NowMs());
    caught.asked.release(lost, AffixLines::NowMs());
    if (lost) targets.lost();
    else tapped(targets.lift(at));
}

void CaughtScreen::NewLook::tapped(const QString& name)
{
    if (caught.step == Step::Caught)
    {
        constexpr Hit does[] = {Hit::Nickname, Hit::Details, Hit::Done};
        for (int i = 0; i < 3; i++)
            if (name == CaughtLook::Buttons[i]) return caught.press(does[i], 0, text, false);
        return;
    }
    if (name == "summary.back") return caught.go(Step::Caught, false, text);
    for (int i = 0; i < Tabs; i++)
        if (TabNames[i] && name == QString("summary.tab.%1").arg(TabNames[i]) && i != caught.tab) return showTab(i);
    for (int i = 0; i < 4; i++)
        if (name == QString("summary.move.%1").arg(i)) moveFocus = i;
}

void CaughtScreen::NewLook::key(int qtKey, const QString& typed)
{
    if (!asks()) return;
    const bool enter = qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter;
    if (caught.step == Step::Name)
    {
        if (qtKey == Qt::Key_Escape) keepName();
        else page.key(qtKey, typed, field());
        return;
    }
    u32 as = enter ? DsButton::A : 0;
    if (qtKey == Qt::Key_Left) as = DsButton::Left;
    if (qtKey == Qt::Key_Right) as = DsButton::Right;
    if (qtKey == Qt::Key_Up) as = DsButton::Up;
    if (qtKey == Qt::Key_Down) as = DsButton::Down;
    if (qtKey == Qt::Key_Escape) as = caught.step == Step::Caught ? DsButton::Start : DsButton::B;
    if (qtKey == Qt::Key_Backspace && caught.step == Step::Details) as = DsButton::B;
    if (as) buttons(as, 0);
}

void CaughtScreen::NewLook::buttons(u32 pressed, u32 held)
{
    if (!asks()) return;
    if (caught.step == Step::Name)
    {
        if ((pressed & DsButton::B) && typed().isEmpty()) keepName();
        // (a phone's keys are the sheet's, which has the buttons itself: until it is up only OK counts)
        else if (TouchControls::PhoneLayout()) { if (pressed & DsButton::Start) field().done(); }
        else page.buttons({pressed, held}, field());
    }
    else if (caught.step == Step::Caught) caughtButtons(pressed);
    else detailButtons(pressed);
}

void CaughtScreen::NewLook::caughtButtons(u32 pressed)
{
    using namespace DsButton;
    // (the one picked is always lit: a direction moves at once)
    if (pressed & Left) caught.focus = (caught.focus + 2) % 3;
    if (pressed & Right) caught.focus = (caught.focus + 1) % 3;
    if (pressed & Start) keepName();
    else if (pressed & A) tapped(CaughtLook::Buttons[caught.focus]);
}

// It is alone: up and down never go to another Pokemon
void CaughtScreen::NewLook::detailButtons(u32 pressed)
{
    using namespace DsButton;
    if (pressed & B) return caught.go(Step::Caught, true, text);
    if (pressed & (L | Left)) return turnTab(-1);
    if (pressed & (R | Right)) return turnTab(1);
    if ((pressed & (Up | Down)) && caught.tab == MovesTab)
    {
        const int to = moveFocus + (pressed & Down ? 1 : -1);
        if (to >= 0 && to < 4 && caught.mon.moves[to]) moveFocus = to;
        if (scroll.scrolls()) scroll.go(SummaryLook::MoveTop(moveFocus));
    }
    // (a player with buttons alone reads all of a phone's page)
    else if ((pressed & A) && scroll.scrolls()) scroll.go(scroll.at() * 2 < scroll.end() ? scroll.end() : 0);
}

void CaughtScreen::NewLook::turnTab(int by)
{
    int to = (caught.tab + by + Tabs) % Tabs;
    if (to == StatsTab) to += by;
    showTab(to);
}

void CaughtScreen::NewLook::showTab(int tab)
{
    caught.setTab(tab);
    scroll.reset();
    scrollSign.opened();
}

bool CaughtScreen::NewLook::scrollStick(float y)
{
    if (!art || !asks() || caught.step != Step::Details || !scroll.scrolls()) return false;
    scroll.stick(y, caught.clock.elapsed());
    return true;
}

// ---- the pictures ---------------------------------------------------------------------------------

bool CaughtScreen::NewLook::paint(QPainter& p, const AppView& v)
{
    if (v.keeps() && upright != v.upright)
    {
        upright = v.upright;
        choose();
    }
    const RomArt* parts = v.upright ? nullptr : UiLook::For(UiLook::Screen::Caught, v.phone);
    if (!parts) return false;
    const Step step = asks() ? caught.step : Step::Caught;
    if (step == Step::Details) paintDetails(p, v, *parts);
    else if (step == Step::Name) paintName(p, v, *parts);
    else paintCaught(p, v, *parts);
    return true;
}

MonFigure CaughtScreen::NewLook::figure() const
{
    if (!caught.spriteOk || caught.front.frames.empty()) return MonFigure::Of(icon);
    MonFigure f;
    f.picture = caught.front.frames[caught.front.frameAt(caught.clock.elapsed() * 60 / 1000)];
    f.at = caught.front.box.topLeft();
    f.room = caught.front.box;
    return f;
}

CaughtLook::View CaughtScreen::NewLook::caughtView() const
{
    constexpr int FlashMs = 250, Flashes = 4, LightMs = 50;   // (two flashes a second: slow enough for everybody's eyes)
    const Mon& mon = caught.mon;
    const qint64 ms = caught.clock.elapsed();
    const QString name = caught.speciesName(mon.species);
    const int index = caught.dexIndex(mon.species, mon.form), unova = caught.unovaNumber(), affixes = mon.affixCount();
    CaughtLook::View v;
    v.head = caught.isNew ? QString("Pokédex registration completed.") : QString("Gotcha! %1 was caught!").arg(name);
    v.lit = caught.isNew && (ms >= FlashMs * Flashes || ms / FlashMs % 2 == 1);
    const MonFigure shape = figure();
    v.figure = shape.picture;
    v.at = shape.at;
    v.room = shape.room;
    v.light = int(std::min<qint64>(CaughtLook::View::LightMost, ms / LightMs));
    v.number = QString("%1").arg(unova ? unova : mon.species, 3, 10, QChar('0'));
    v.name = name;
    v.kind = caught.category();
    if (v.kind.startsWith("the ")) v.kind.remove(0, 4);
    v.gender = mon.gender;
    v.level = QString("Lv. %1").arg(mon.level);
    v.types = types;
    v.tall = Line(caught.heights, index).trimmed();
    v.heavy = Line(caught.weights, index).trimmed();
    if (caught.affixesOn)
    {
        v.rarity = mon.rarity;
        v.rarityWord = MonShapes::RarityWord(mon.rarity);
    }
    v.anyAffix = affixes > 0;
    v.affix = !affixes ? QString("None") : affixes == 1 ? mon.affixes[0].plain.name : QString("%1 affixes").arg(affixes);
    v.foot = foot;
    v.waits = !asks();
    if (v.waits) v.words = caught.waitingWords();
    else
    {
        v.words = Line(caught.entries, index);
        v.words.replace('\n', ' ');
        if (caught.toPC()) v.goes = PocketWarnings::CatchGoes(caught.goes);
    }
    v.nickname = "Give a nickname";
    v.details = "Details";
    v.done = "Done";
    v.picked = caught.focus;
    for (int i = 0; i < 3; i++)
        if (targets.pressed() == CaughtLook::Buttons[i]) v.picked = i;   // (the finger's)
    return v;
}

void CaughtScreen::NewLook::paintCaught(QPainter& p, const AppView& v, const RomArt& parts)
{
    const QRectF window(0, 0, v.winW, v.winH);
    UiPage ui(p, v.phone ? TouchControls::PageRoom(v.winW, v.winH, UiPage::Low) : UiRoom(window), parts, rosa, targets, v.keeps());
    CaughtLook::Paint(ui, window, caughtView(), rosa);
}

SummaryView CaughtScreen::NewLook::summaryView()
{
    if (!summary || summary->move != moveFocus) summary = caught.summaryOf(caught.mon.record, moveFocus);
    summary->move = moveFocus;
    SummaryView v = *summary;
    v.tab = caught.tab == MovesTab ? SummaryView::Tab::Moves : caught.tab == AffixesTab ? SummaryView::Tab::Affixes : SummaryView::Tab::Info;
    v.figure = figure();
    v.alone = v.buttons = true;
    v.place = !caught.toPC() ? QString("It joins your party.") : caught.goes == PocketWarnings::Goes::Store ? QString("Goes to the Pocket Dimension.") : QString("Goes to the PC.");
    AffixScreens::viewAffixes(v, caught.mon.affixes, caught.asked);
    const KeyBindings::Hint key = host.controlHint(KeyBindings::Buttons + HK_AffixNumbers);
    if (!v.affixes.empty() && UiPrompts([&](int) { return key; }, {{{0}, "NUMBERS"}}).empty()) v.foot = AffixLines::HelpFor(caught.affixKey, "an affix").full();
    return v;
}

void CaughtScreen::NewLook::paintDetails(QPainter& p, const AppView& v, const RomArt& parts)
{
    const QRectF window(0, 0, v.winW, v.winH);
    const bool keep = v.keeps();
    UiPage ui(p, v.phone ? TouchControls::PageRoom(v.winW, v.winH, UiPage::Low) : UiRoom(window), parts, rosa, targets, keep);
    if (v.phone)
    {
        const QRectF view = SummaryLook::PaintPhone(p, ui, parts, rosa, summaryView(), scroll, scrollSign, caught.clock.elapsed(), keep);
        if (keep) scrollView = view;
    }
    else
    {
        std::vector<UiPrompt> tips = {{{UiButton::L, UiButton::R}, "TABS"}, {{UiButton::B}, "BACK"}};
        if (caught.tab == AffixesTab && caught.mon.affixCount()) tips.push_back({{KeyBindings::Buttons + HK_AffixNumbers}, "HOLD FOR NUMBERS"});
        SummaryLook::Paint(ui, parts, rosa, summaryView(), UiPrompts([&](int action) { return host.controlHint(action); }, tips));
    }
    if (!keep) return;
    // (on a phone the first ones may have scrolled away: each keeps its number)
    std::vector<QRectF> places;
    for (int i = 0; i < caught.mon.affixCount(); i++) places.push_back(targets.rect(QString("summary.affix.%1").arg(i)));
    while (!places.empty() && places.back().isEmpty()) places.pop_back();
    caught.asked.setPlaces(std::move(places));
}

void CaughtScreen::NewLook::paintName(QPainter& p, const AppView& v, const RomArt& parts)
{
    const QRectF window(0, 0, v.winW, v.winH);
    const UiRoom room = v.phone ? TouchControls::PageRoom(v.winW, v.winH, UiPage::Low) : UiRoom(window);
    // (on a phone the sheet has the keys: nothing on the page to tap)
    UiPage ui(p, room, parts, rosa, page.targets, v.keeps());
    const bool pad = !v.phone && host.padInUse(), empty = typed().isEmpty();
    std::vector<UiPrompt> says;
    if (pad)
    {
        says.push_back({{UiButton::A}, "TYPE"});
        if (!page.onSigns()) says.push_back({{UiButton::L}, "SHIFT"});
        says.push_back({{UiButton::R}, page.onSigns() ? "LETTERS" : "SIGNS"});
    }
    if (!empty) says.push_back({{UiButton::B}, "DELETE"});
    says.push_back({{UiButton::Start}, empty ? "KEEP NAME" : "OK"});
    const UiPrompts tips([&](int action) {
        if (pad) return host.controlHint(action);
        KeyBindings::Hint h;   // (a computer's keys type here: what isn't a letter on them, whatever they are in the game)
        if (!v.phone) h.name = action == UiButton::Start ? "Enter" : action == UiButton::B ? "Backspace" : "";
        return h;
    }, says);
    const QString name = caught.speciesName(caught.mon.species);
    page.paint(ui, window, {QString("What do you want to name %1?").arg(name), GameData::MonIcon(caught.mon.species), typed(), !v.phone, IconFoot}, field(), tips);
}

// ---- for tests -----------------------------------------------------------------------------------

void CaughtScreen::NewLook::addTo(QJsonObject& o) const
{
    o["look"] = art ? "new" : "today";
    if (!art) return;
    const auto rect = [](const QRectF& r) { return QJsonArray{int(r.x()), int(r.y()), int(r.width()), int(r.height())}; };
    QJsonObject b;
    const auto add = [&](const QString& name, const QString& target) {
        if (const QRectF r = targets.rect(target); !r.isEmpty()) b[name] = rect(r);
    };
    const Step step = asks() ? caught.step : Step::Caught;
    if (step == Step::Caught)
    {
        constexpr const char* names[] = {"nickname", "details", "done"};
        for (int i = 0; i < 3; i++) add(names[i], CaughtLook::Buttons[i]);
        const CaughtLook::View v = caughtView();
        o["head"] = v.head;
        o["words"] = v.words;
        o["goes_words"] = v.goes;
        o["waits"] = v.waits;
        o["foot"] = !foot.isNull();
    }
    else if (step == Step::Details)
    {
        add("back", "summary.back");
        add("up", "summary.up");
        add("down", "summary.down");
        for (int i = 0; i < Tabs; i++)
            if (TabNames[i]) add(QString("tab%1").arg(i), QString("summary.tab.%1").arg(TabNames[i]));
        for (int i = 0; i < 4; i++) add(QString("move%1").arg(i), QString("summary.move.%1").arg(i));
        for (int i = 0; i < caught.mon.affixCount(); i++) add(QString("affix%1").arg(i), QString("summary.affix.%1").arg(i));
        o["move"] = moveFocus;
        o["scroll"] = scroll.json();
    }
    else
    {
        o["page"] = page.state();
        o["sheet"] = TouchControls::PhoneLayout();
        o["shown_name"] = typed();
        o["name_selected"] = typed().isEmpty();
    }
    o["buttons"] = b;
    o["focus"] = caught.focus;
}
