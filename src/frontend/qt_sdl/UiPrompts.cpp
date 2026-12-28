#include "UiPrompts.h"

#include <algorithm>
#include <cstring>
#include <map>

#include "TextAudit.h"
#include "TouchControls.h"

namespace PromptColours { constexpr UiInk OnMapEdge = {0xFF101018, 0xFF101018}; }

namespace
{
constexpr int Scale = 3;          // grid pixels per picture pixel
constexpr int AnyRoom = 1 << 20;
constexpr int BetweenButtons = 6, BetweenPrompts = 28;
constexpr int Edge = 2;           // the dark edge on the map

using Rows = std::vector<const char*>;

// ---- what is written on a button -----------------------------------------------------------------

// The big letters: one alone on a button
const std::map<QString, Rows> Alone = {
    {"A", {"..#..", ".#.#.", ".#.#.", "#####", "#...#"}}, {"B", {"####.", "#...#", "####.", "#...#", "####."}},
    {"X", {"#...#", ".#.#.", "..#..", ".#.#.", "#...#"}}, {"Y", {"#...#", ".#.#.", "..#..", "..#..", "..#.."}},
    {"D", {"####.", "#...#", "#...#", "#...#", "####."}}, {"J", {"...##", "....#", "....#", "#...#", ".###."}},
    {"K", {"#..#.", "#.#..", "##...", "#.#..", "#..#."}}, {"S", {".####", "#....", ".###.", "....#", "####."}},
    {"U", {"#...#", "#...#", "#...#", "#...#", ".###."}}, {"W", {"#...#", "#...#", "#.#.#", "#.#.#", ".#.#."}},
    {"circle", {".###.", "#...#", "#...#", "#...#", ".###."}}, {"square", {"#####", "#...#", "#...#", "#...#", "#####"}},
    {"triangle", {"..#..", ".#.#.", ".#.#.", "#...#", "#####"}},
    {"view", {"#####..", "#...#..", "#.#####", "#.#...#", "###...#", "..#...#", "..#####"}},
    {"menu", {"#####", ".....", "#####", ".....", "#####"}}, {"minus", {".....", ".....", "#####", ".....", "....."}},
    {"plus", {"..#..", "..#..", "#####", "..#..", "..#.."}}, {"home", {"..#..", ".###.", "#####", ".#.#.", ".#.#."}},
    {"share", {"..#..", ".###.", "..#..", "#.#.#", "#####"}}, {"up", {"..#..", ".###.", "#####", "..#..", "..#.."}},
    {"down", {"..#..", "..#..", "#####", ".###.", "..#.."}}, {"left", {"..#..", ".##..", "#####", ".##..", "..#.."}},
    {"right", {"..#..", "..##.", "#####", "..##.", "..#.."}}};

// The small ones: a word on a keycap, two letters on a shoulder button
const std::map<QChar, Rows> Small = {
    {'A', {".##.", "#..#", "####", "#..#", "#..#"}}, {'B', {"###.", "#..#", "###.", "#..#", "###."}}, {'C', {".###", "#...", "#...", "#...", ".###"}},
    {'D', {"###.", "#..#", "#..#", "#..#", "###."}}, {'E', {"####", "#...", "###.", "#...", "####"}}, {'F', {"####", "#...", "###.", "#...", "#..."}},
    {'G', {".###", "#...", "#.##", "#..#", ".###"}}, {'H', {"#..#", "#..#", "####", "#..#", "#..#"}}, {'I', {"###", ".#.", ".#.", ".#.", "###"}},
    {'J', {"..##", "...#", "...#", "#..#", ".##."}}, {'K', {"#..#", "#.#.", "##..", "#.#.", "#..#"}}, {'L', {"#...", "#...", "#...", "#...", "####"}},
    {'M', {"#...#", "##.##", "#.#.#", "#...#", "#...#"}}, {'N', {"#..#", "##.#", "#.##", "#..#", "#..#"}}, {'O', {".##.", "#..#", "#..#", "#..#", ".##."}},
    {'P', {"###.", "#..#", "###.", "#...", "#..."}}, {'Q', {".##.", "#..#", "#..#", "#.#.", ".#.#"}}, {'R', {"###.", "#..#", "###.", "#.#.", "#..#"}},
    {'S', {".###", "#...", ".##.", "...#", "###."}}, {'T', {"###", ".#.", ".#.", ".#.", ".#."}}, {'U', {"#..#", "#..#", "#..#", "#..#", ".##."}},
    {'V', {"#.#", "#.#", "#.#", "#.#", ".#."}}, {'W', {"#...#", "#...#", "#.#.#", "#.#.#", ".#.#."}}, {'X', {"#.#", "#.#", ".#.", "#.#", "#.#"}},
    {'Y', {"#.#", "#.#", ".#.", ".#.", ".#."}}, {'Z', {"####", "...#", ".##.", "#...", "####"}}, {'0', {".###.", "#..##", "#.#.#", "##..#", ".###."}},
    {'1', {".#.", "##.", ".#.", ".#.", "###"}}, {'2', {"###.", "...#", ".##.", "#...", "####"}}, {'3', {"###.", "...#", ".##.", "...#", "###."}},
    {'4', {"#..#", "#..#", "####", "...#", "...#"}}, {'5', {"####", "#...", "###.", "...#", "###."}}, {'6', {".##.", "#...", "###.", "#..#", ".##."}},
    {'7', {"####", "...#", "..#.", ".#..", ".#.."}}, {'8', {".##.", "#..#", ".##.", "#..#", ".##."}}, {'9', {".##.", "#..#", ".###", "...#", ".##."}},
    {' ', {"..", "..", "..", "..", ".."}}, {'+', {"...", ".#.", "###", ".#.", "..."}}, {'-', {"...", "...", "###", "...", "..."}},
    {'=', {"...", "###", "...", "###", "..."}}, {',', {"..", "..", "..", ".#", "#."}}, {'.', {".", ".", ".", ".", "#"}},
    {'/', {"..#", "..#", ".#.", "#..", "#.."}}, {'\\', {"#..", "#..", ".#.", "..#", "..#"}}, {';', {"..", ".#", "..", ".#", "#."}},
    {'\'', {"#", "#", ".", ".", "."}}, {'[', {"##", "#.", "#.", "#.", "##"}}, {']', {"##", ".#", ".#", ".#", "##"}}, {'`', {"#.", ".#", "..", "..", ".."}}};

// Signs of `label` as pictures; empty: ours don't have them all (a German keyboard's Ä)
std::vector<Rows> LettersOf(const QString& label)
{
    if (const auto one = Alone.find(label); one != Alone.end()) return {one->second};
    std::vector<Rows> all;
    for (QChar c : label)
    {
        const auto small = Small.find(c);
        if (small == Small.end()) return {};
        all.push_back(small->second);
    }
    return all;
}

// What a key has on its cap: its name, short, or an arrow
struct Cap { QString words; const char* arrow = ""; };
Cap OnCap(const QString& name)
{
    static const std::pair<const char*, const char*> shorter[] = {
        {"Backspace", "BKSP"}, {"Delete", "DEL"}, {"Insert", "INS"}, {"Caps Lock", "CAPS"}, {"Page Up", "PGUP"}, {"Page Down", "PGDN"},
        {"Command", "CMD"}, {"Control", "CTRL"}, {"Option", "OPT"}, {"Windows", "WIN"}};
    const int plus = int(name.lastIndexOf('+', -2));   // ("Ctrl+Right arrow", "Ctrl++": what is held, then the key)
    QString held = name.left(plus + 1), key = name.mid(plus + 1);
    for (const auto& [from, to] : shorter) held.replace(from, to);
    for (const char* way : {"up", "down", "left", "right"})
        if (key.compare(QString(way) + " arrow", Qt::CaseInsensitive) == 0) return {held.toUpper(), way};
    if (key.startsWith("Right ")) key.replace(0, 6, "R ");
    if (key.startsWith("Numpad ")) key.replace(0, 7, "NUM ");
    for (const auto& [from, to] : shorter) key.replace(from, to);
    return {(held + key).toUpper()};
}

enum class Outline { Round, Stick, LeftShoulder, RightShoulder, Cap };

// A controller's buttons (PadPictureNames): their shape, and what is on them by its kind: Xbox, PlayStation, Nintendo
struct PadButton { const char* name; Outline outline; const char* on[KeyBindings::PadStyles]; };
constexpr PadButton PadButtons[] = {
    {"a", Outline::Round, {"A", "X", "A"}}, {"b", Outline::Round, {"B", "circle", "B"}}, {"x", Outline::Round, {"X", "square", "X"}}, {"y", Outline::Round, {"Y", "triangle", "Y"}},
    {"select", Outline::Round, {"view", "view", "minus"}}, {"start", Outline::Round, {"menu", "menu", "plus"}}, {"home", Outline::Round, {"home", "PS", "home"}},
    {"share", Outline::Round, {"share", "PAD", "share"}}, {"l3", Outline::Round, {"LS", "L3", "LS"}}, {"r3", Outline::Round, {"RS", "R3", "RS"}},
    {"l1", Outline::LeftShoulder, {"LB", "L1", "L"}}, {"r1", Outline::RightShoulder, {"RB", "R1", "R"}},
    {"l2", Outline::LeftShoulder, {"LT", "L2", "ZL"}}, {"r2", Outline::RightShoulder, {"RT", "R2", "ZR"}},
    {"up", Outline::Round, {"up", "up", "up"}}, {"down", Outline::Round, {"down", "down", "down"}},
    {"left", Outline::Round, {"left", "left", "left"}}, {"right", Outline::Round, {"right", "right", "right"}}};

// ---- one button's picture ------------------------------------------------------------------------

struct Button
{
    Outline outline = Outline::Cap;
    std::vector<Rows> letters;
    QString words;                // in the game's small letters: a key whose sign ours don't have (a German keyboard's)
    int wide = 0, high = 0, lettersWide = 0;

    // of a controller: the button where there is one (the D-pad's arrow says the stick's way too), else the axis
    void pad(const KeyBindings::Hint& hint)
    {
        using namespace KeyBindings;
        const int button = hint.code & 0xFFFF, axis = hint.code >> 24 & 0xF, way = hint.code >> 20 & 0xF;
        const bool known = hint.code & ByLayout, pressed = button != NoButton;
        outline = Outline::Round;
        if (pressed && button & Hat) { letters = LettersOf(button & 1 ? "up" : button & 2 ? "right" : button & 4 ? "down" : "left"); return; }
        if (known && !pressed && axis < 4)   // a stick: which, and its way
        {
            outline = Outline::Stick;
            letters = {Small.at(axis < 2 ? 'L' : 'R'), Alone.at(axis % 2 ? (way == 1 ? "up" : "down") : (way == 1 ? "left" : "right"))};
            return;
        }
        for (const PadButton& b : PadButtons)
            if (!hint.pictures.empty() && std::strcmp(b.name, hint.pictures.front()) == 0)
            {
                outline = b.outline;
                letters = LettersOf(b.on[int(hint.style)]);
                return;
            }
        // one without a picture: its name (a paddle); on a controller nobody knows its number
        letters = LettersOf(known ? hint.name.section(" / ", 0, 0).toUpper() : pressed ? QString::number(button + 1) : QString("%1%2").arg(axis + 1).arg(way == 1 ? "-" : "+"));
    }

    void key(const QString& name)
    {
        const Cap on = OnCap(name);
        letters = LettersOf(on.words);
        if (letters.empty()) words = on.words;
        if (*on.arrow) letters.push_back(Alone.at(on.arrow));
    }

    Button(const KeyBindings::Hint& hint, const UiPainter& ui)
    {
        if (hint.device == KeyBindings::Controller) pad(hint);
        else key(hint.name);
        for (const Rows& l : letters) lettersWide += int(std::strlen(l[0])) + 1;
        lettersWide = words.isEmpty() ? lettersWide - 1 : ui.width(words, UiType::Small) / Scale;
        wide = std::max(13, lettersWide + 8);
        if (outline == Outline::Round && lettersWide <= 7) wide = 13;
        high = outline == Outline::Round || outline == Outline::Stick ? 13 : words.isEmpty() ? 11 : 15;
    }

    // The row's first pixel and how many are cut off its other end
    std::pair<int, int> ends(int y) const
    {
        static constexpr int RoundCut[4] = {4, 2, 1, 1};
        const int row = std::min(y, high - 1 - y), corner = row == 0 ? 1 : 0;
        if (outline == Outline::Round || outline == Outline::Stick) { const int in = row < 4 ? RoundCut[row] : 0; return {in, in}; }
        const int slope = y == 0 ? 3 : y == 1 ? 1 : 0;   // (a shoulder button slopes on its outer side)
        if (outline == Outline::LeftShoulder && y < high / 2) return {slope, corner};
        if (outline == Outline::RightShoulder && y < high / 2) return {corner, slope};
        return {corner, corner};
    }
    // In the shape, `deep` pixels or more from its edge
    bool in(int x, int y, int deep) const
    {
        if (y < 0 || y >= high) return false;
        const auto [from, off] = ends(y);
        if (x < from || x >= wide - off) return false;
        return deep == 0 || (in(x - 1, y, deep - 1) && in(x + 1, y, deep - 1) && in(x, y - 1, deep - 1) && in(x, y + 1, deep - 1));
    }

    void draw(UiPainter& ui, QPoint at, const UiInk& ink) const
    {
        for (int y = 0; y < high; y++)
            for (int x = 0; x < wide; x++)
                if (in(x, y, 0))   // a dark plate, the ring one pixel in from its edge
                    ui.fill(QRect(at.x() + x * Scale, at.y() + y * Scale, Scale, Scale), in(x, y, 1) && !in(x, y, 2) ? ink.letter : ink.shadow);
        if (!words.isEmpty())
        {
            ui.text(QRect(at.x(), at.y(), wide * Scale, high * Scale), words, ink, UiType::Small, UiPainter::Centre);
            return;
        }
        int x = at.x() + (wide - lettersWide) / 2 * Scale;
        for (const Rows& l : letters)
        {
            ui.pixels(QPoint(x, at.y() + (high - int(l.size())) / 2 * Scale), Scale, l, {{'#', ink.letter}});
            x += (int(std::strlen(l[0])) + 1) * Scale;
        }
    }
};
}

UiPrompts::UiPrompts(const std::function<KeyBindings::Hint(int action)>& hint, const std::vector<UiPrompt>& prompts)
{
    for (const UiPrompt& prompt : prompts)
    {
        Shown s{{}, prompt.words};
        for (int action : prompt.actions)
        {
            KeyBindings::Hint h = hint(action);
            if (h.name.isEmpty() || (h.device == KeyBindings::Keyboard && TouchControls::PhoneLayout())) continue;
            s.buttons.push_back(std::move(h));
        }
        if (!s.buttons.empty() || (prompt.actions.empty() && !TouchControls::PhoneLayout())) shown.push_back(std::move(s));
    }
}

QString UiPrompts::key() const
{
    QString all;
    for (const Shown& s : shown)
    {
        for (const KeyBindings::Hint& h : s.buttons)
            all += QString("%1\n%2\n%3\n%4\n").arg(int(h.device)).arg(int(h.style)).arg(h.code).arg(h.name);
        all += '\t' + s.words + '\t';
    }
    return all;
}

struct UiPrompts::Row
{
    struct Placed { Button button; int x; };
    struct Words { QString words; int x, wide; };
    std::vector<Placed> buttons;
    std::vector<Words> words;
    int wide = 0;
};

// The prompts side by side from 0, as many as `room` has place for
UiPrompts::Row UiPrompts::row(const UiPainter& ui, int room) const
{
    Row all;
    for (const Shown& s : shown)
    {
        Row next = all;
        int x = all.wide ? all.wide + BetweenPrompts : 0;
        for (const KeyBindings::Hint& h : s.buttons)
        {
            const Button b(h, ui);
            if (!ui.has(b.words, UiType::Small)) continue;   // (a Russian key's letter: nothing to show it with)
            next.buttons.push_back({b, x});
            x += b.wide * Scale + BetweenButtons;
        }
        if (next.buttons.size() == all.buttons.size() && !s.buttons.empty()) continue;
        if (s.words.isEmpty()) x -= BetweenButtons;
        else
        {
            const QString said = s.buttons.empty() ? s.words : ": " + s.words;
            next.words.push_back({said, x, ui.width(said, UiType::Note)});
            x += next.words.back().wide;
        }
        if (x > room) break;
        next.wide = x;
        all = std::move(next);
    }
    return all;
}

int UiPrompts::width(const UiPainter& ui, bool onMap) const
{
    const int wide = row(ui, AnyRoom).wide;
    return wide ? wide + (onMap ? 2 * Edge : 0) : 0;
}

void UiPrompts::place(UiPainter& ui, const QRect& r, UiPainter::Align align, const Row& row, const UiInk& ink) const
{
    const int left = align == UiPainter::Left ? r.x() : align == UiPainter::Right ? r.x() + r.width() - row.wide : r.x() + (r.width() - row.wide) / 2;
    for (const Row::Placed& b : row.buttons) b.button.draw(ui, QPoint(left + b.x, r.y() + (r.height() - b.button.high * Scale) / 2), ink);
    for (const Row::Words& w : row.words) ui.text(QRect(left + w.x, r.y(), w.wide, r.height()), w.words, ink, UiType::Note);
}

void UiPrompts::draw(UiPainter& ui, const QRect& r, UiPainter::Align align, bool onMap) const
{
    if (!onMap) { draw(ui, r, align, UiInks::White); return; }
    const QRect in = r.adjusted(Edge, 0, -Edge, 0);
    const Row row = this->row(ui, in.width());
    if (!TextAudit::Listening())   // (the tests' ui_audit: the words once)
        for (const QPoint& by : {QPoint(Edge, 0), QPoint(-Edge, 0), QPoint(0, Edge), QPoint(0, -Edge)}) place(ui, in.translated(by), align, row, PromptColours::OnMapEdge);
    place(ui, in, align, row, UiInks::OnMap);
}

void UiPrompts::draw(UiPainter& ui, const QRect& r, UiPainter::Align align, const UiInk& ink) const { place(ui, r, align, row(ui, r.width()), ink); }
