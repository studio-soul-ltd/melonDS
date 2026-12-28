/*
    Duotone: the PC page in the new look (GPL-3.0, same as melonDS; the page: MenuPC.h): what it shows, from
    MenuPC's data. Its painting: MenuPCLook.h; its windows: MenuPCWindowsLook.cpp; what a tap or a button does,
    shared with today's look: MenuPCInput.cpp.

    Only the game's boxes: with the Pocket Dimension's store (or its island) the page looks as it did.
*/
#include "MenuPC.h"

#include "AppScreen.h"
#include "NDSCart.h"
#include "UiKeySheet.h"
#include "UiLook.h"

namespace PcScreen
{
namespace
{
constexpr const char* Actions[ActCount] = {"MOVE", "ITEM", "MARKING", "RELEASE", "DETAILS", "GAME'S PC"};

PcLook::Slot slotOf(const Mon* m)
{
    PcLook::Slot s;
    if (!m) return s;
    s.there = true;
    s.egg = m->egg;
    s.icon = m->egg ? QImage() : Db().icon(m->species);
    s.tier = m->rarity;
    s.item = m->item != 0;
    return s;
}
}

const RomArt* MenuPC::look(MenuHost& host) const { return storeGrid.serving() ? nullptr : UiLook::For(UiLook::Screen::PC, host.phone()); }

// ---- what can be tapped --------------------------------------------------------------------------

int MenuPC::idOf(const QString& target)
{
    if (target.startsWith("pc.affix.")) return -1;   // (held, not tapped: PcWindow::hold)
    bool number = false;
    const int id = target.section('.', -1).toInt(&number);
    return number ? id : -1;
}

std::vector<std::pair<int, QRectF>> MenuPC::places() const
{
    if (!newPainted()) return hits;
    std::vector<std::pair<int, QRectF>> all;
    for (const QString& name : offered)
        if (const QRectF r = targets.rect(name); !r.isEmpty()) all.push_back({idOf(name), r});
    return all;
}

WinRects MenuPC::windowPlaces() const
{
    if (!newPainted()) return windows.rects();
    WinRects all;
    for (const auto& [id, r] : places()) if (IsWindowHit(id)) all.push_back({id - HitOv, r});
    return all;
}

// The names the page gives its places (their rectangles are the targets')
static std::vector<QString> Offered(const PcLook::View& v)
{
    std::vector<QString> names = {QString("pc.close.%1").arg(HitClose), QString("pc.back.%1").arg(HitBack)};
    if (v.over == PcLook::View::Over::None)
    {
        for (int k = 0; k < Slots; k++) names.push_back(QString("pc.cell.%1").arg(HitCell + k));
        for (int k = 0; k < 6; k++) names.push_back(QString("pc.party.%1").arg(HitParty + k));
        for (const PcLook::Button& b : v.actions) names.push_back(b.target);
        for (int id : {HitPrev, HitNext, HitName}) names.push_back(QString("pc.box.%1").arg(id));
        names.push_back(v.search.target);
        names.push_back(v.boxes.target);
        return names;
    }
    for (const PcLook::Button& b : v.buttons) names.push_back(b.target);
    for (const auto& i : v.items) names.push_back(i.target);
    for (const auto& b : v.all) names.push_back(b.target);
    for (const auto& w : v.walls) names.push_back(w.target);
    for (const PcLook::Button& t : v.tiers) names.push_back(t.target);
    for (const auto& t : v.types) names.push_back(t.target);
    for (int k = 0; k < 6 && v.over == PcLook::View::Over::Marks; k++) names.push_back(QString("pc.win.%1").arg(HitOv + 10 + k));
    if (v.over == PcLook::View::Over::Rename || v.over == PcLook::View::Over::Search) names.push_back(QString("pc.win.%1").arg(HitOv + LookAt::Field));
    names.erase(std::remove(names.begin(), names.end(), QString()), names.end());
    return names;
}

// ---- typing ----------------------------------------------------------------------------------------

bool MenuPC::sheetUp() const { return shell && shell->keySheet().isOpen(); }

void MenuPC::typeHere(MenuHost& host)
{
    const RomArt* art = look(host);
    PcWindow* w = windows.top();
    if (!art || !w || !w->typing() || !shell || !shell->keySheet().wanted()) return;
    UiKeySheet::Field f;
    f.text = [w] { return w->typed(); };
    f.type = [w](const QString& s) { for (QChar c : s) w->type(c); };
    f.erase = [w] { w->backspace(); };
    f.done = [this, w] { if (w == &options) w->enter(); };   // (the search is used as it is typed)
    f.may = [](QChar c) { return c.isLetterOrNumber() || QString(" -.'").contains(c); };
    f.letters = UiKeySheet::Letters::Words;
    f.most = w == &options ? BoxNameMax : SearchTextMax;
    shell->keySheet().open(*art, [this, w, &host] { return host.isUp(*this) && windows.top() == w && w->typing(); }, std::move(f));
}

// ---- once a frame ----------------------------------------------------------------------------------

void MenuPC::tickLook(MenuHost& host)
{
    shell = host.shell();
    duo = look(host) != nullptr;
    windows.setGuarded(duo);
    if (windows.top() != talkedOver) { talkedOver = windows.top(); saidBefore = message; }
    if (!duo) return;
    auto* cart = nds ? nds->NDSCartSlot.GetCart() : nullptr;
    const u8* rom = cart ? cart->GetROM() : nullptr;
    if (rom != spriteRom)
    {
        spriteRom = rom;
        sprites.setRom(rom, rom ? cart->GetROMLength() : 0);
        if (rom) GameData::SpriteForms(sprites);
        spriteOf = {};
    }
    const Mon* m = monAt(selected);
    const std::array<int, 5> of = m ? std::array<int, 5>{m->species, m->form, m->gender == 1, m->shiny, m->egg} : std::array<int, 5>{};
    if (of == spriteOf) return;
    spriteOf = of;
    sprite = QImage();
    PokeSprite::Anim front, back;
    if (m && rom && sprites.render(of[0], of[1], of[2], of[3], of[4], front, back)) sprite = PokeSprite::Trim(PokeSprite::Picture(front, 1));
    host.redraw();
}

// ---- what it shows ---------------------------------------------------------------------------------

PcLook::Facts MenuPC::factsOf(const Mon* m) const
{
    PcLook::Facts f;
    if (!m) return f;
    f.there = true;
    f.egg = m->egg;
    f.name = f.species = monName(*m);
    f.sprite = !sprite.isNull() || m->egg ? sprite : Db().icon(m->species);
    if (m->egg) return f;
    f.shiny = m->shiny;
    f.number = QString("No.%1").arg(m->species, 3, 10, QChar('0'));
    f.species = Db().speciesName(m->species);
    f.nature = Natures[m->nature];
    f.ability = Db().abilityName(m->ability);
    f.item = m->item ? Db().itemName(m->item) : QString("None");
    f.level = QString("Lv.%1").arg(m->level);
    f.gender = m->gender;
    const auto types = Db().typesOf(m->species);
    f.types = {GameData::TypeIcon(types[0])};
    if (types[1] != types[0]) f.types.push_back(GameData::TypeIcon(types[1]));
    f.marks = m->marks;
    f.tier = m->rarity;
    f.tierName = AffixScreens::TierName(m->rarity);
    return f;
}

QString MenuPC::asks(const Mon* sel, const Mon* moving) const
{
    if (moving) return QString("Moving %1. Where should it go?").arg(monName(*moving));
    if (sel) return QString("%1 is selected.").arg(monName(*sel));
    if (!filters.any()) return "Choose a Pokémon.";
    const int found = int(boxGrid.find([this](const Mon& m) { return filters.matches(m); }).size());
    return found ? QString("%1 found. The others are faded.").arg(found) : QString("None found.");
}

PcLook::View MenuPC::view(MenuHost& host, bool keep, const UiPage& page)
{
    using Over = PcLook::View::Over;
    PcLook::View v;
    v.rosa = host.theme().rosa;
    v.phone = host.phone();
    v.title = game.mode == ModeBattleBox ? "BATTLE BOX" : "POKÉMON STORAGE";
    if (game.mode == ModeBattleBox && game.locked) v.aside = "LOCKED";

    const Mon* sel = monAt(selected);
    const Mon* moving = held >= 0 ? monAt(held) : nullptr;
    v.facts = factsOf(sel);
    PcWindow* const top = windows.top();
    if (top && (sel || !top->aboutPicked())) top->look(v, {padShown ? windows.focus() : -1, keep, page.unit(), PcLook::ItemStep(page)});
    const bool open = v.over != Over::None;

    // the party and the box; behind a question everyone else is faded
    const auto slot = [&](int key) {
        PcLook::Slot s = slotOf(monAt(key));
        const Mon* m = monAt(key);
        s.lifted = moving && key == held;
        s.dim = m && ((open && key != selected && !isParty(key)) || (filters.any() && !filters.matches(*m)));
        return s;
    };
    const int box = boxGrid.box();
    const auto shownAt = [&](int key) { return isParty(key) ? HitParty + key - int(PlaceParty) : key >= 0 && key >> 5 == box ? key & 31 : -1; };
    for (int k = 0; k < 6; k++)
    {
        const Mon& m = game.left[size_t(k)];
        v.party[size_t(k)].slot = slot(int(PlaceParty) + k);
        if (!m.valid) continue;
        v.party[size_t(k)].name = monName(m);
        if (m.egg) continue;
        v.party[size_t(k)].level = QString("Lv.%1").arg(m.level);
        v.party[size_t(k)].hp = std::max(0, m.hp);
        v.party[size_t(k)].most = std::max(0, m.maxHp);
    }
    for (int k = 0; k < Slots; k++) v.cells[size_t(k)] = slot(PcGame::cellPlace(box, k));
    v.wall = game.walls[size_t(box)];
    v.box = game.names[size_t(box)];
    v.count = QString("%1 / %2").arg(game.monsIn(box)).arg(Slots);
    v.where = QString("%1 of %2").arg(box + 1).arg(game.boxCount);
    const int at = padShown ? focus : -1;
    if (!moving) v.picked = shownAt(selected);
    if (moving)
    {
        v.carried = slotOf(moving);
        v.byFinger = dragging;
        v.finger = dragAt;
        const int under = dragging ? hitAt(dragAt) : at;
        v.put = placeOfHit(under) >= 0 ? under : dragging ? -1 : shownAt(held);
    }

    // the buttons: the pad's is lit; without it Move, when there is someone to move
    const auto button = [&](const char* group, int id, const QString& words, bool can, bool primary) {
        const bool lit = !open && (at == id || (at < 0 && primary));
        return PcLook::Button{QString("pc.%1.%2").arg(group).arg(id), words, can && !open ? (lit ? UiState::Picked : UiState::Plain) : lit ? UiState::LockedPicked : UiState::Locked};
    };
    for (int a = 0; a < ActCount; a++) v.actions[size_t(a)] = button("action", HitAction + a, a == ActMove && moving ? "PUT DOWN" : Actions[a], actionEnabled(a), a == ActMove && (sel || moving));
    v.search = button("box", HitSearch, "SEARCH", true, false);
    if (filters.any() && !open && at < 0) v.search.state = UiState::Picked;   // (some are faded: this is why)
    v.boxes = button("box", HitOptions, "BOXES", true, false);
    v.boxFocus = open ? 0 : at == HitPrev ? 1 : at == HitNext ? 2 : at == HitName ? 3 : 0;

    // what the page has to say goes first: a refusal, what was done (over a window: what was said since it opened)
    if (!message.isEmpty() && (!open || (top == talkedOver && message != saidBefore))) v.message = message;
    else if (!open) v.message = asks(sel, moving);
    return v;
}

UiPrompts MenuPC::prompts(MenuHost& host, const PcLook::View& v) const
{
    using Over = PcLook::View::Over;
    const auto one = [](int button, const char* words) { return UiPrompt{{button}, words}; };
    std::vector<UiPrompt> shown;
    const char* does = "CHOOSE";
    const char* leave = "BACK";
    if (v.over == Over::None)
    {
        const UiPrompt box{{UiButton::L, UiButton::R}, "BOX"};
        if (held >= 0) shown = {one(UiButton::A, "PUT DOWN"), box, one(UiButton::B, "CANCEL")};
        else shown = {one(UiButton::A, "PICK, MOVE"), box, one(UiButton::Y, filters.any() ? "CHANGE SEARCH" : "SEARCH"), one(UiButton::Start, "BOXES"), one(UiButton::B, "BACK")};
        return UiPrompts([&](int a) { return host.controlHint(a); }, shown);
    }
    if (v.over == Over::Items) { does = "GIVE"; leave = "CANCEL"; }
    else if (v.over == Over::Marks) { does = "MARK"; leave = "CANCEL"; }
    else if (v.over == Over::Jump) does = "GO";
    else if (v.over == Over::Ask) leave = "NO";
    // (while a computer's keys type, what ends it is on them, whatever they are in the game)
    const bool keys = typing() && !host.phone() && host.controlHint(UiButton::A).device == KeyBindings::Keyboard;
    if (keys) does = v.over == Over::Search ? "SHOW" : "SAVE";
    if (v.over != Over::Details) shown.push_back(one(UiButton::A, does));
    shown.push_back(one(UiButton::B, leave));
    return UiPrompts([&](int a) {
        KeyBindings::Hint h;
        if (!keys) return host.controlHint(a);
        h.name = a == UiButton::A ? "Enter" : "Esc";
        return h;
    }, shown);
}

// ---- the paint ------------------------------------------------------------------------------------

namespace
{
// The PC switching on (a beam that opens) and off (it closes to a line, the line to a point): the part of the
// window that shows, 0-1 each way, and how much of the map is darkened. Never squeezed: the pixels stay whole
struct Beam { qreal wide = 1, high = 1, shade = 1, glow = 0; };
Beam BeamAt(qint64 onFor, qint64 offFor)
{
    constexpr qreal Line = 0.006, LineMs = 160, OpenMs = 300, CloseMs = 280, NarrowMs = 220, GoneMs = 260;
    if (offFor >= 0)
    {
        Beam b;
        b.shade = std::max(0.0, 1 - offFor / qreal(OffMs));
        const qreal closed = std::min(1.0, offFor / CloseMs), narrow = std::clamp((offFor - CloseMs) / NarrowMs, 0.0, 1.0), gone = std::clamp((offFor - CloseMs - NarrowMs) / GoneMs, 0.0, 1.0);
        b.high = std::max(Line, 1 - closed * closed);
        b.wide = std::max(0.02, 1 - narrow) * (1 - gone);
        b.glow = closed >= 1 ? 1 - gone : 0;
        return b;
    }
    Beam b;
    b.shade = std::min(1.0, onFor / 200.0);
    const qreal open = std::clamp((onFor - LineMs) / OpenMs, 0.0, 1.0);
    b.wide = std::clamp(onFor / LineMs, 0.02, 1.0);
    b.high = std::max(Line, 1 - (1 - open) * (1 - open));
    b.glow = open <= 0 ? 1 : 0;
    return b;
}
}

void MenuPC::paintLook(QPainter& p, const Canvas& c, const RomArt& art, MenuHost& host, bool keep)
{
    const qint64 now = clock.elapsed();
    const bool on = onAt >= 0 && now - onAt < OnMs, off = offAt >= 0;
    const UiRoom room = c.room(PcLook::LowRows);
    keep = keep && !on && !off;   // (nothing to tap yet, or any more)
    if (on || off)
    {
        const Beam b = BeamAt(now - onAt, off ? now - offAt : -1);
        QColor shade = QColor::fromRgba(UiColours::Shade);
        shade.setAlphaF(shade.alphaF() * b.shade);
        p.fillRect(c.screen, shade);
        UiPage whole(p, room, art, host.theme().rosa);
        const QRectF window = PcLook::Window(whole);
        const QSizeF size(window.width() * b.wide, window.height() * b.high);
        const QRectF seen(window.center() - QPointF(size.width() / 2, size.height() / 2), size);
        if (seen.isEmpty()) return;
        if (b.glow > 0)   // only the line: Duotone's blue, white, pink
        {
            const qreal third = seen.width() / 3;
            for (int i = 0; i < 3; i++)
            {
                QColor part = QColor::fromRgba(i == 0 ? UiColours::RingBlue : i == 1 ? UiColours::Box : UiColours::RingPink);
                part.setAlphaF(b.glow);
                p.fillRect(QRectF(seen.x() + i * third, seen.y(), third, seen.height()), part);
            }
            return;
        }
        p.save();
        p.setClipRect(seen, Qt::IntersectClip);
    }
    {
        UiPage page(p, room, art, host.theme().rosa, targets, keep);
        PcLook::View v = view(host, keep, page);
        v.shade = !on && !off;
        PcLook::Paint(page, art, v, prompts(host, v));
        if (host.shell()) PcLook::PaintSign(page, v, item.sign(), host.shell()->clock().nowMs(), keep);
        if (keep)
        {
            offered = Offered(v);
            std::vector<QRectF> affixes;
            for (int i = 0; i < int(v.affixes.size()); i++) affixes.push_back(targets.rect(QString("pc.affix.%1").arg(i)));
            if (windows.top() == &details) details.placed(affixes, targets.rect("pc.dialog"));
            if (windows.top() == &item) item.placed(PcLook::ItemsAt(page));
        }
    }
    if (on || off) p.restore();
}
}  // namespace PcScreen
