#include "UiPrompts.h"

#include <algorithm>
#include <cstring>
#include <map>

#include "TextAudit.h"

namespace PromptColours { constexpr UiInk OnMapEdge = {0xFF101018, 0xFF101018}; }

namespace
{
constexpr int Scale = 3;          // grid pixels per picture pixel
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

// A key's name as it is on a keycap
QString OnCap(const QString& name)
{
    static const std::pair<const char*, const char*> shorter[] = {
        {"Right ", "R "}, {"Numpad ", "NUM "}, {"Backspace", "BKSP"}, {"Delete", "DEL"}, {"Insert", "INS"}, {"Caps Lock", "CAPS"}, {"Page Up", "PGUP"},
        {"Page Down", "PGDN"}, {"Command", "CMD"}, {"Control", "CTRL"}, {"Option", "OPT"}, {"Windows", "WIN"}};
    for (const char* way : {"up", "down", "left", "right"})
        if (name.compare(QString(way) + " arrow", Qt::CaseInsensitive) == 0) return way;
    QString cap = name;
    for (const auto& [from, to] : shorter) cap.replace(from, to);
    return cap.toUpper();
}

// What a controller's button has on it (PadPictureNames), by its kind: Xbox, PlayStation, Nintendo
QString OnPad(const char* button, KeyBindings::PadStyle style)
{
    struct Button { const char* name; const char* on[KeyBindings::PadStyles]; };
    static constexpr Button buttons[] = {
        {"a", {"A", "X", "A"}}, {"b", {"B", "circle", "B"}}, {"x", {"X", "square", "X"}}, {"y", {"Y", "triangle", "Y"}},
        {"select", {"view", "view", "minus"}}, {"start", {"menu", "menu", "plus"}}, {"home", {"home", "PS", "home"}}, {"share", {"share", "PAD", "share"}},
        {"l1", {"LB", "L1", "L"}}, {"r1", {"RB", "R1", "R"}}, {"l2", {"LT", "L2", "ZL"}}, {"r2", {"RT", "R2", "ZR"}},
        {"l3", {"LS", "L3", "LS"}}, {"r3", {"RS", "R3", "RS"}}, {"stick", {"LS", "LS", "LS"}}};
    for (const Button& b : buttons)
        if (std::strcmp(b.name, button) == 0) return b.on[int(style)];
    return button;   // (up, down, left, right)
}

// ---- one button's picture ------------------------------------------------------------------------

struct Button
{
    enum Outline { Round, LeftShoulder, RightShoulder, Cap } outline = Cap;
    std::vector<Rows> letters;
    QString words;                // in the game's small letters: a key whose sign ours don't have (a German keyboard's)
    int wide = 0, high = 0, lettersWide = 0;

    Button(const KeyBindings::Hint& hint, const UiPainter& ui)
    {
        const bool pad = !hint.pictures.empty();
        const char* const picture = pad ? hint.pictures.front() : "";   // (the D-pad's and the stick's way: the D-pad's says it)
        const QString on = pad ? OnPad(picture, hint.style) : OnCap(hint.name);
        if (pad) outline = picture[0] == 'l' && (picture[1] == '1' || picture[1] == '2') ? LeftShoulder
                         : picture[0] == 'r' && (picture[1] == '1' || picture[1] == '2') ? RightShoulder : Round;
        const bool shoulder = outline == LeftShoulder || outline == RightShoulder;
        if (const auto one = Alone.find(on); one != Alone.end() && !shoulder) letters = {one->second};
        else
            for (QChar c : on)
            {
                const auto small = Small.find(c);
                if (small == Small.end()) { words = on; letters.clear(); break; }
                letters.push_back(small->second);
            }
        for (const Rows& l : letters) lettersWide += int(std::strlen(l[0])) + 1;
        lettersWide = words.isEmpty() ? lettersWide - 1 : ui.width(words, UiType::Small) / Scale;
        wide = std::max(13, lettersWide + 8);
        if (outline == Round && lettersWide <= 7) wide = 13;
        high = outline == Round ? 13 : words.isEmpty() ? 11 : 15;
    }

    // The row's first pixel and how many are cut off its other end
    std::pair<int, int> ends(int y) const
    {
        static constexpr int RoundCut[4] = {4, 2, 1, 1};
        const int row = std::min(y, high - 1 - y), corner = row == 0 ? 1 : 0;
        if (outline == Round) { const int in = row < 4 ? RoundCut[row] : 0; return {in, in}; }
        const int slope = y == 0 ? 3 : y == 1 ? 1 : 0;   // (a shoulder button slopes on its outer side)
        if (outline == LeftShoulder && y < high / 2) return {slope, corner};
        if (outline == RightShoulder && y < high / 2) return {corner, slope};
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
            if (KeyBindings::Hint h = hint(action); !h.name.isEmpty()) s.buttons.push_back(std::move(h));
        if (!s.buttons.empty()) shown.push_back(std::move(s));
    }
}

QString UiPrompts::key() const
{
    QString all;
    for (const Shown& s : shown)
    {
        for (const KeyBindings::Hint& h : s.buttons)
        {
            all += h.name + '\n' + QString::number(int(h.style)) + '\n';
            for (const char* picture : h.pictures) all += QString(picture) + '\n';
        }
        all += '\t' + s.words + '\t';
    }
    return all;
}

void UiPrompts::draw(UiPainter& ui, const QRect& r, UiPainter::Align align, bool onMap) const
{
    struct Placed { Button button; int x; };
    struct Words { QString words; int x, wide; };
    std::vector<Placed> buttons;
    std::vector<Words> words;
    int x = 0;
    for (const Shown& s : shown)
    {
        for (const KeyBindings::Hint& h : s.buttons)
        {
            const Button b(h, ui);
            buttons.push_back({b, x});
            x += b.wide * Scale + BetweenButtons;
        }
        if (s.words.isEmpty()) x -= BetweenButtons;
        else
        {
            const QString said = ": " + s.words;
            words.push_back({said, x, ui.width(said, UiType::Note)});
            x += words.back().wide;
        }
        x += BetweenPrompts;
    }
    const int wide = x - BetweenPrompts;
    const int left = align == UiPainter::Left ? r.x() + (onMap ? Edge : 0) : align == UiPainter::Right ? r.x() + r.width() - wide - (onMap ? Edge : 0) : r.x() + (r.width() - wide) / 2;
    auto all = [&](QPoint by, const UiInk& ink) {
        for (const Placed& b : buttons) b.button.draw(ui, QPoint(left + b.x, r.y() + (r.height() - b.button.high * Scale) / 2) + by, ink);
        for (const Words& w : words) ui.text(QRect(left + w.x, r.y(), w.wide, r.height()).translated(by), w.words, ink, UiType::Note);
    };
    if (onMap && !TextAudit::Listening())   // (the tests' ui_audit: the words once)
        for (const QPoint& by : {QPoint(Edge, 0), QPoint(-Edge, 0), QPoint(0, Edge), QPoint(0, -Edge)}) all(by, PromptColours::OnMapEdge);
    all({}, onMap ? UiInks::OnMap : UiInks::White);
}
