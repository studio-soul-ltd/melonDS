/*
    Duotone: the Credits & licences page in the new look (GPL-3.0, same as melonDS): what it shows, from
    MenuCredits' data. Its painting: MenuCreditsLook.h; the data, the buttons
    and what a tap does, shared with today's look: MenuCredits.cpp.

    Three things differ from today's look, because the page is another one there: the Duotone tab is a list
    with a picked row (Up / Down choose, and its words stand under the list), the letters of the search are
    a computer's own keys or the keyboard that slides up (UiKeySheet.h), and a list or a text comes to
    rest on a whole row or line.
*/
#include "MenuCredits.h"

#include <algorithm>

#include <QRegularExpression>

#include "AppScreen.h"
#include "GameData.h"
#include "NDS.h"
#include "NDSCart.h"
#include "SpriteCredits.h"
#include "UiKeySheet.h"
#include "UiLook.h"

namespace CreditsScreen
{
namespace
{
// A licence's name beside a component's: short in the list, in words over its text
QString ShortLicence(QString s)
{
    static const QRegularExpression likeAnother("^LicenseRef-\\S+ \\((\\S+) style\\)$");   // "LicenseRef-FatFs (BSD-1 style)"
    if (s == "THIRD_PARTY_NOTICES.txt") return "Notices";
    if (const auto m = likeAnother.match(s); m.hasMatch()) return m.captured(1);
    return s.remove("-or-later").remove("-only").remove("-Clause");
}
QString LongLicence(QString s) { return s.replace("-or-later", " or later").replace("-only", " only"); }

// The name before the note in its brackets, and the note
std::pair<QString, QString> NameAndNote(const QString& name)
{
    const int b = int(name.indexOf(" ("));
    if (b <= 0) return {name, QString()};
    QString note = name.mid(b + 2);
    if (note.endsWith(')')) note.chop(1);
    return {name.left(b), note.left(1).toUpper() + note.mid(1)};
}

QStringList People(const QString& list)
{
    QStringList out;
    for (const QString& s : list.split(';'))
        if (!s.trimmed().isEmpty()) out << s.trimmed();
    return out;
}

// One side of a Pokemon's sprite: the hold card's facts (SpriteCredits::CardFor), a name a line
CreditsLook::Column::Side SideOf(const SpriteCredits::Side& s, bool back, const QImage& picture)
{
    CreditsLook::Column::Side side{back ? "Back" : "Front", s.animated ? "Animated" : "Idle motion", {}, picture};
    auto add = [&](const char* what, const QStringList& who) {
        for (int i = 0; i < int(who.size()); i++) side.names.emplace_back(i ? "" : what, who[i]);
    };
    add("Sprite", People(s.artists));
    if (s.confidence == "inferred") side.names.emplace_back("", "(from the base form)");
    QStringList animators = s.animated ? People(s.animators) : QStringList{"Duotone"};
    if (animators.isEmpty()) animators << "Not known yet";
    else if (s.animated && s.confidence == "likely") animators.last() += " (likely)";
    add(s.animated ? "Animation" : "Movement", animators);
    add("Shiny", People(s.shiny));
    return side;
}

QString Sentence(const QString& s) { return s.left(1).toUpper() + s.mid(1); }

// Is `line` the rest of the sentence `before` ends in? (the licence files break their lines at some 75 signs)
bool GoesOn(const QString& before, const QString& line)
{
    constexpr int Broken = 50;   // a shorter line ended where its writer wanted
    const auto indent = [](const QString& s) { return s.size() - QStringView(s).trimmed().size(); };
    return before.trimmed().size() >= Broken && !line.trimmed().isEmpty() && indent(line) <= indent(before) + 1 && !line.trimmed().startsWith('-') && !line.trimmed().startsWith('*');
}

bool Ruler(const QString& line)   // "=====": a line drawn with signs
{
    const QString s = line.trimmed();
    return s.size() > 8 && s.count(s[0]) == s.size() && !s[0].isLetterOrNumber();
}
}

const RomArt* MenuCredits::look(MenuHost& h) { return UiLook::For(UiLook::Screen::Credits, h.phone()); }

void MenuCredits::choose(int row)
{
    const int way = row < duoSel ? -1 : 1, count = int(duoLines.size());
    while (row >= 0 && row < count && duoLines[row].heading) row += way;
    if (row < 0 || row >= count) return;
    duoSel = row;
    showCursor = true;
}

// ---- the search ----------------------------------------------------------------------------------

bool MenuCredits::searchOver(MenuHost& h) const { return tab == TabArtists && h.isUp(*this) && h.shell() && h.shell()->keySheet().isOpen(); }

void MenuCredits::openSearch(MenuHost& h)
{
    const RomArt* art = look(h);
    if (art && h.shell() && h.shell()->keySheet().wanted())
    {
        zone = ZField;
        UiKeySheet::Field f;
        f.text = [this] { return query; };
        f.type = [this](const QString& s) { setQuery(query + (query.isEmpty() ? s.toUpper() : s)); };
        f.erase = [this] { setQuery(query.left(query.size() - 1)); };
        f.done = [this] { pressKey(27); };
        f.may = [](QChar c) { return c.isLetter() || c == ' ' || c == '-' || c == '.' || c == '\''; };
        f.letters = UiKeySheet::Letters::Words;
        f.most = 16;
        f.over = room;
        h.shell()->keySheet().open(*art, [this, &h] { return h.isUp(*this) && tab == TabArtists; }, std::move(f));
        return;
    }
    keysOpen = true;
    keyAt = 0;
    zone = ZKeys;
}

// ---- the picked Pokemon's battle sprites ---------------------------------------------------------

void MenuCredits::tick(MenuHost& h)
{
    duo = look(h) != nullptr;
    if (!duo || !loaded || tab != TabArtists) return;
    auto* cart = nds ? nds->NDSCartSlot.GetCart() : nullptr;
    const u8* rom = cart ? cart->GetROM() : nullptr;
    if (rom != spriteRom)
    {
        spriteRom = rom;
        sprites.setRom(rom, rom ? cart->GetROMLength() : 0);
        if (rom) GameData::SpriteForms(sprites);
        spritesOf = -1;
    }
    if (monSel == spritesOf) return;
    spritesOf = monSel;
    spriteFront = spriteBack = QImage();
    if (monSel >= 0 && rom)
    {
        const Mon& m = mons[monSel];
        PokeSprite::Anim front, back;
        if (sprites.render(m.species, m.form, false, false, false, front, back))
        {
            spriteFront = PokeSprite::Trim(PokeSprite::Picture(front, 1));
            spriteBack = PokeSprite::Trim(PokeSprite::Picture(back, 1));
        }
    }
    h.redraw();
}

// ---- the right side ------------------------------------------------------------------------------

CreditsLook::Column MenuCredits::monColumn(const RomArt& art, const Mon& m) const
{
    CreditsLook::Column c(art);
    c.title(m.name, m.formName);
    CreditsLook::Column::Side sides[2];
    QString earlier, checked;
    for (int back = 0; back < 2; back++)
        if (const SpriteCredits::Side* s = SpriteCredits::Find(m.species, m.form, back))
        {
            sides[back] = SideOf(*s, back, spritesOf == monSel ? (back ? spriteBack : spriteFront) : QImage());
            if (!s->earlier.isEmpty()) earlier = s->earlier;
            if (!s->reviewers.isEmpty()) checked = s->reviewers;
        }
    c.sides(sides[0], sides[1]);
    constexpr int Step = 14;
    if (!earlier.isEmpty()) c.text(Sentence(earlier), false, Step);
    if (!checked.isEmpty()) c.text("Checked by " + SpriteCredits::Names(checked), false, Step);
    c.text("Smogon Sprite Project, X/Y Sprite Project", false, Step);
    return c;
}

CreditsLook::Column MenuCredits::artistsColumn(const RomArt& art) const
{
    CreditsLook::Column c(art);
    for (const Block& b : artists)   // the people first, then what is to be known about them
        if (b.kind == Block::Card)
        {
            c.head(b.title, b.tag);
            c.text(b.text);
            c.gap(7);
        }
    for (const Block& b : artists)
        if (b.kind == Block::Note || b.kind == Block::Dim)
        {
            c.text(b.text);
            c.gap(7);
        }
    return c;
}

CreditsLook::Column MenuCredits::licenceColumn(const RomArt& art, const Component& of)
{
    constexpr int Below = 20;
    if (docKey != licSel) buildDoc(licSel);
    CreditsLook::Column c(art);
    const auto [name, note] = NameAndNote(of.name);
    c.head(name, LongLicence(of.licence), Below);
    if (!note.isEmpty() && !of.whole) c.text(note + ".");
    QString paragraph;
    bool dim = false, began = false;
    auto end = [&] { if (!paragraph.isEmpty()) c.text(paragraph.trimmed(), dim); paragraph.clear(); };
    for (size_t i = of.whole ? 0 : 1; i < doc.lines.size(); i++)   // (its first line is the name)
    {
        const Doc::Line& l = doc.lines[i];
        if (i == 1 && !of.whole && l.s.startsWith("Licence: ")) continue;
        const bool empty = l.s.trimmed().isEmpty() || Ruler(l.s);
        if (l.kind == 1 || empty || (l.kind == 2) != dim || i == 0 || !GoesOn(doc.lines[i - 1].s, l.s)) end();
        if (empty) { if (began) c.gap(7); began = false; continue; }
        if (l.kind == 1) { c.head(l.s, QString(), Below); began = false; continue; }
        dim = l.kind == 2;
        began = true;
        paragraph += (paragraph.isEmpty() ? QString() : QString(" ")) + l.s.trimmed();
    }
    end();
    return c;
}

const CreditsLook::Column& MenuCredits::column(const RomArt& art)
{
    const int what = tab == TabLicences ? licSel : monSel;
    const std::pair<int, qint64> of = {what * TabCount + tab, tab == TabArtists && spritesOf == monSel ? spriteFront.cacheKey() : 0};
    if (shownColumn && of == columnOf) return *shownColumn;
    columnOf = of;
    shownColumn = std::make_unique<CreditsLook::Column>(tab == TabLicences ? licenceColumn(art, components[licSel])
                                                       : monSel >= 0       ? monColumn(art, mons[monSel])
                                                                           : artistsColumn(art));
    return *shownColumn;
}

// ---- what the page shows -------------------------------------------------------------------------

int MenuCredits::listCount() const { return int(tab == TabDuotone ? duoLines.size() : tab == TabArtists ? results.size() : components.size()); }

int MenuCredits::listPicked() const
{
    if (tab == TabDuotone) return duoSel;
    if (tab == TabLicences) return licSel;
    const bool there = monSel >= 0 && (zone == ZList || zone == ZPane) && monCursor < int(results.size()) && results[monCursor] == monSel;
    return there ? monCursor : -1;
}

void MenuCredits::follow(const RomArt& art, const UiPage& page)
{
    const qreal unit = page.unit();
    if (unit != gridUnit)   // (another window size: the same rows and lines stay)
    {
        for (Scroll* s : {&sDuotone, &sMons, &sMonPane, &sLics, &sLicPane})
            for (qreal* at : {&s->pos, &s->target}) *at *= unit / gridUnit;
        gridUnit = unit;
    }
    const auto held = [&](const Scroll& s) { return s.vel != 0 || s.pushed() || (grab.moved && grab.s == &s); };

    const CreditsLook::List list = CreditsLook::ListOf(tab, page.high());
    const qreal step = list.step * unit;
    Scroll& s = listScroll();
    s.max = std::max(0, listCount() - list.seen) * step;
    if (const int picked = listPicked(); showCursor && picked >= 0)
    {
        const int above = tab == TabDuotone && picked > 0 && duoLines[picked - 1].heading ? 1 : 0;   // (a section's name shows with its first row)
        const qreal top = (picked - above) * step, last = (picked - list.seen + 1) * step;
        if (top < s.target) s.by(top - s.target);
        else if (last > s.target) s.by(last - s.target);
    }
    showCursor = false;
    // (after the step: a flick that dies away in it still has its row to go to, or nobody would paint again)
    s.step(20 * lastK);
    if (!held(s)) s.rest(std::round(s.target / step) * step);
    if (tab == TabDuotone) return;

    Scroll& pane = tab == TabArtists ? sMonPane : sLicPane;
    const CreditsLook::Column& text = column(art);
    const int shown = CreditsLook::ColumnHigh(page.high());
    pane.max = std::max(0, text.high() - shown) * unit;
    pane.step(20 * lastK);
    if (!held(pane)) pane.rest(text.lineAt(int(std::lround(pane.target / unit)), shown) * unit);
}

CreditsLook::Row MenuCredits::rowOf(int i) const
{
    const QString name = rowName(i);
    if (tab == TabDuotone)
    {
        const auto& r = duoLines[i].block->row;
        return {name, duoLines[i].heading ? r.name.toUpper() : r.name, r.licence, r.value, duoLines[i].heading, {}};
    }
    if (tab == TabLicences) return {name, NameAndNote(components[i].name).first, ShortLicence(components[i].licence), {}, false, {}};
    const Mon& m = mons[results[i]];
    QString form = m.formName;
    if (form.endsWith(" Pattern")) form.chop(8);
    return {name, m.name, form, {}, false, GameData::MonIcon(m.species)};
}

CreditsLook::View MenuCredits::view(const RomArt& art, MenuHost& h, int high)
{
    CreditsLook::View v;
    v.tab = tab;
    v.says = FanLine;

    const CreditsLook::List list = CreditsLook::ListOf(tab, high);
    const int count = listCount(), most = std::max(0, count - list.seen) * list.step;
    constexpr int Dot = 4;
    const int at = std::clamp(int(std::lround(listScroll().pos / gridUnit / Dot)) * Dot, 0, most), from = at / list.step;
    v.count = count;
    v.at = at;
    v.first = -(at % list.step);
    v.picked = listPicked() >= from ? listPicked() - from : -1;
    for (int i = from; i < std::min(count, from + list.seen + 1); i++) v.rows.push_back(rowOf(i));

    if (tab == TabDuotone)
    {
        if (duoSel < 0) return v;
        const Block& b = *duoLines[duoSel].block;
        v.link = b.link;
        v.link.remove(QRegularExpression("^https?://(www\\.)?")).remove(QRegularExpression("/$"));
        v.help = b.row.help;
        // (a library with no words of its own; only said when it is there)
        const auto listed = [&](const Component& c) { return c.name.contains(b.row.name, Qt::CaseInsensitive); };
        if (v.help.isEmpty() && b.link.isEmpty() && std::any_of(components.begin(), components.end(), listed)) v.help = "Its licence is on the LICENCES tab.";
        return v;
    }
    if (tab == TabArtists)
    {
        if (results.empty())
            v.none = mons.empty() ? QString("No sprite credits were found.")
                                  : QString("No Pokémon with a fan-made sprite matches \"%1\". #1-649 use the original game's sprites.").arg(query);
        const bool over = searchOver(h);
        if (keysOpen) v.asks = "TYPE A NAME";
        v.field = {query, zone == ZField || keysOpen || over, over || (keysOpen && (NowMs() / 500) % 2 == 0), keysOpen || over, !query.isEmpty() || monSel >= 0};
    }
    v.column = &column(art);
    const Scroll& pane = tab == TabArtists ? sMonPane : sLicPane;
    v.from = std::clamp(int(std::lround(pane.pos / gridUnit)), 0, std::max(0, v.column->high() - CreditsLook::ColumnHigh(high)));
    return v;
}

void MenuCredits::paintLook(QPainter& p, const Canvas& c, const RomArt& art, MenuHost& h, bool keep)
{
    const UiRoom now = c.room(UiPage::Low);
    if (keep) { lastK = c.k; room = now; }
    UiPage page(p, now, art, h.theme().rosa, targets, keep);
    if (keep)
    {
        follow(art, page);
        hits = Hits();
        hits.list = hits.body = page.toWindow(CreditsLook::ListAt(tab, page.high()));
        if (tab != TabDuotone) hits.pane = page.toWindow(CreditsLook::ColumnAt(page.high()));
    }
    const CreditsLook::View v = view(art, h, page.high());

    const auto hint = [&](int action) { return h.controlHint(action); };
    const UiPrompt choose{{UiButton::Up, UiButton::Down}, "CHOOSE"}, tabs{{UiButton::L, UiButton::R}, "TABS"}, leave{{UiButton::B}, "BACK"},
                   read{{UiButton::Right}, "READ"}, search{{UiButton::A}, "SEARCH"};
    std::vector<UiPrompt> shown;
    if (tab == TabDuotone) shown = {choose, tabs, leave};
    else if (zone == ZPane) shown = {{{UiButton::Up, UiButton::Down}, "SCROLL"}, {{UiButton::Left}, "LIST"}, tabs, leave};
    else if (tab == TabLicences) shown = {read, choose, tabs, leave};
    else if (zone == ZField) shown = {search, choose, read, tabs, leave};
    else shown = {{{UiButton::Y}, "ALL ARTISTS"}, read, choose, tabs, leave};
    // (a computer's keys type now: what ends it is on them, whatever they are in the game)
    const auto typed = [&](int action) {
        KeyBindings::Hint key;
        if (!h.phone()) key.name = action == UiButton::A ? "Enter" : "Esc";
        return key;
    };
    if (v.field.typing) shown.clear();   // (the keyboard that slides up says itself what to press)
    CreditsLook::Paint(page, art, v, keysOpen ? UiPrompts(typed, {{{UiButton::A}, "DONE"}, {{UiButton::B}, "CLOSE"}}) : UiPrompts(hint, shown));
    if (h.shell()) CreditsLook::PaintSigns(page, v, signOf(listScroll()), signOf(tab == TabArtists ? sMonPane : sLicPane), h.shell()->clock().nowMs(), keep);
}

bool MenuCredits::scrollStick(MenuHost& h, float y)
{
    if (!duo || !h.shell()) return false;
    Scroll& s = zone != ZPane ? listScroll() : tab == TabArtists ? sMonPane : sLicPane;
    if (s.stick(y, h.shell()->clock().nowMs(), (&s == &listScroll() ? hits.list : hits.pane).height()))
    {
        showCursor = false;
        h.redraw();
    }
    return true;
}
}
