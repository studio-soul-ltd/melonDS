#include "FieldPopupsLook.h"

#include <algorithm>

namespace FieldPopupsLook
{
namespace
{
constexpr int Dot = 4, High = 1080;
constexpr UiPlace RightTop{UiPlace::Right, UiPlace::Top}, RightFoot{UiPlace::Right, UiPlace::Foot}, LeftFoot{UiPlace::Left, UiPlace::Foot};
// The answers' pills: at the right edge, with no gap between them
constexpr int Pill = 96, PillWide = 432, ListWide = 560, ListMost = 1000, Edge = 1892;
constexpr int UnderTalk = 36, OverTalk = 16, ListOverTalk = 176, ByTail = 16;
constexpr int Band = 60, BandHigh = 52, MoreWide = 200;    // "▲ 3 more", with what is free between it and the rows

// Rows on the game's four-dot grid
int Even(int y) { return y / Dot * Dot; }

void Pills(UiPage& page, const char* name, const QRect& r, const QString& words, bool picked, UiPlace place)
{
    page.piece(r, PictureKey(name) << words << picked, [&](UiPainter& ui) {
        ui.at(Dot).pill(r, words, picked ? UiState::Picked : UiState::Plain, UiPainter::Left);
    }, place);
}

// How many of a long list aren't seen, over or under the ones that are
void More(UiPage& page, const QRect& band, int count, bool down, UiPlace place)
{
    // no wider than its words: what is see-through over the map and ends where nothing does looks like a slip
    const QRect r(band.x() + (band.width() - MoreWide) / 2 / Dot * Dot, band.y(), MoreWide, band.height());
    page.piece(r, PictureKey("popups.more") << count << down, [&](UiPainter& ui) {
        ui.fill(r, UiColours::FoundFace);
        for (int row = 0; row < 4; row++)
        {
            const int in = Dot * (down ? row : 3 - row);
            ui.fill(QRect(r.x() + 24 + in, r.y() + 18 + Dot * row, 28 - 2 * in, Dot), UiInks::Found.letter);
        }
        ui.text(QRect(r.x() + 80, r.y(), MoreWide - 80, r.height()), QString("%1 more").arg(count), UiInks::White, UiType::Note);
    }, place);
}

void Keys(UiPage& page, const UiPrompts& prompts, const QRect& r, UiPainter::Align align, UiPlace place)
{
    if (prompts.empty()) return;
    page.piece(r, PictureKey("popups.keys") << prompts.key() << align, [&](UiPainter& ui) { prompts.draw(ui, r, align, true); }, place);
}

// Under a talk at the top they are at the foot's right; else at the left, over the talk and what hangs over it
void Keys(UiPage& page, const UiPrompts& prompts, const Clear& clear)
{
    if (clear.top()) return Keys(page, prompts, QRect(680, 1006, 1200, UiPrompts::High), UiPainter::Right, RightFoot);
    QRect r(40, High - clear.under - 58, 1100, UiPrompts::High);
    if (!clear.tail.isEmpty() && clear.tail.left() < 40 + 700) r.moveTop(clear.tail.top() - UiPrompts::High - 8);
    Keys(page, prompts, r, UiPainter::Left, LeftFoot);
}

std::vector<QRectF> Sidelong(UiPage& page, const Answers& v, const Clear& clear)
{
    // a phone's: in the middle of what is free, clear of the thumbs' controls
    constexpr int Gap = 40;
    const int free = page.high() - clear.over - clear.under;
    const int y = Even(clear.over + (free - Pill) / 2);
    std::vector<QRectF> rects;
    for (int n = 0; n < 2; n++)
    {
        const QRect r(960 - Gap / 2 - PillWide + n * (PillWide + Gap), y, PillWide, Pill);
        Pills(page, "popups.answer", r, v.words[n], v.cursor == n, UiPage::Top);
        rects.push_back(page.toWindow(r, UiPage::Top));
    }
    return rects;
}
}

void Clear::add(const SpeechLook::Placed& box)
{
    if (box.place.down == UiPlace::Top) over = std::max(over, box.box.y() + box.box.height());
    else under = std::max(under, High - box.box.y());
    if (!box.tail.isEmpty()) tail = box.tail;
}

bool Sideways(const UiPage& page, const Answers& v) { return v.yesNo && page.onPhone(); }

std::vector<QRectF> Paint(UiPage& page, const RomArt& art, const Answers& v, const Clear& clear, const UiPrompts& prompts)
{
    if (Sideways(page, v)) return Sidelong(page, v, clear);

    const int count = std::min<int>(v.rows, v.words.size() - v.first);
    if (count <= 0) return {};
    int wide = PillWide;
    if (!v.yesNo)
    {
        wide = ListWide;
        for (const QString& words : v.words) wide = std::max(wide, UiText::Width(art, words, UiType::Large) + 16 * Dot);
        wide = (std::min(wide, ListMost) + 7) / 8 * 8;
    }

    // Under the talk, else over it; `most` rows have room, less the bands' where some have not
    const bool under = clear.top();
    const bool byTail = !clear.tail.isEmpty() && clear.tail.right() > Edge - wide - ByTail;
    const int tail = byTail ? clear.tail.height() + ByTail : 0;
    int gap = under ? std::max(UnderTalk, tail) : std::max(v.yesNo ? OverTalk : ListOverTalk, tail);
    const int all = page.high() - clear.over - clear.under;
    auto most = [&](int bands) { return std::max(1, (all - gap - 2 * Dot - (under ? 64 : 0) - bands * Band) / Pill); };
    if (!under && count > most(0)) gap = std::max(OverTalk, tail);
    // the game's window shows `count` of the list, ours as many of those as have room, round the cursor
    int shown = std::min(count, most(v.words.size() > count ? 2 : 0));
    if (shown < count) shown = std::min(count, most(2));
    const int from = std::clamp(v.cursor - shown / 2, v.first, v.first + count - shown);
    const int over = from, beyond = v.words.size() - from - shown;   // how many aren't seen

    const UiPlace place = under ? RightTop : RightFoot;
    const int y = Even(under ? clear.over + gap + (over ? Band - 8 : 0) : High - clear.under - gap - (beyond ? Band : 0) - shown * Pill);
    const int x = Edge - wide;
    if (over) More(page, QRect(x, y - Band, wide, BandHigh), over, false, place);
    if (beyond) More(page, QRect(x, y + shown * Pill + Band - BandHigh, wide, BandHigh), beyond, true, place);
    std::vector<QRectF> rects(count);
    for (int n = 0; n < shown; n++)
    {
        const QRect r(x, y + n * Pill, wide, Pill);
        const int row = from + n;
        Pills(page, "popups.answer", r, v.words[row], row == v.cursor, place);
        rects[row - v.first] = page.toWindow(r, place);
    }
    Keys(page, prompts, clear);
    return rects;
}

void Dim(UiPage& page) { page.back(0x59080818); }

std::vector<QRectF> Paint(UiPage& page, const RomArt& art, const Lesson& v, const Clear& clear, const UiPrompts& prompts)
{
    static constexpr struct { const char* title; const char* words[2]; } Cards[] = {
        {"WATCH BIANCA", {"She catches one", "and shows you how."}}, {"I KNOW HOW", {"Skip her catch:", "just the tips."}}};
    constexpr int Wide = 536, Most = 672, Texts = 256;     // Texts: the card's foot, under its picture
    constexpr int Margin = 12;                             // round Bianca, in her frame
    // the picture gives way where the window is low
    const int free = page.high() - clear.over - clear.under;
    const int high = Even(std::min(Most, free - 2 * 28));
    const int y = Even(clear.over + std::min(40, (free - high) / 2));
    std::vector<QRectF> rects;
    for (int n = 0; n < 2; n++)
    {
        const bool picked = v.cursor == n;
        const QRect card(400 + n * 584, y, Wide, high);
        page.piece(card, PictureKey("popups.lesson") << n << picked << high << v.bianca.width() << v.ball.width() << v.rosa, [&](UiPainter& ui) {
            ui.at(Dot).octagon(card, 4, picked ? UiColours::LessonPicked(v.rosa) : UiColours::Lesson);
            const QRect well(card.x() + 36, card.y() + 36, Wide - 72, high - 36 - Texts);
            ui.fill(well, 0x38000000);
            const QImage& img = n ? v.ball : v.bianca;
            if (!img.isNull())
            {
                const int scale = std::max(1, std::min(well.width() / img.width(), (n ? 180 : well.height() - 2 * Margin) / img.height()));
                if (n) ui.icon(well.center(), scale, img);
                else ui.standing(QPoint(well.center().x(), well.y() + well.height() - Margin), scale, img);
            }
            const int foot = card.y() + high;
            ui.text(QRect(card.x(), foot - 232, Wide, 60), Cards[n].title, UiInks::Button(UiState::Plain, true), UiType::Large, UiPainter::Centre);
            for (int line = 0; line < 2; line++)
                ui.text(QRect(card.x(), foot - 152 + 56 * line, Wide, 60), Cards[n].words[line], UiInks::LessonWords, UiType::Large, UiPainter::Centre);
        }, UiPage::Top);
        rects.push_back(page.toWindow(card, UiPage::Top));
    }
    if (page.onPhone()) return rects;
    // at the right, as other questions have them; between the cards and a talk at the foot they stand in the middle
    const QRect under(400, y + high + 4, clear.top() ? 1480 : 1120, UiPrompts::High);
    Keys(page, prompts, under, clear.top() ? UiPainter::Right : UiPainter::Centre, UiPage::Top);
    return rects;
}

QRectF Paint(UiPage& page, const RomArt& art, const Item& v, const Clear& clear)
{
    constexpr int WordsX = 292, WordsWide = 1552, Pitch = 100, Letters = 90, TwoRows = 292;
    std::vector<UiLine> lines;
    for (const UiLine& words : v.words)
        for (const UiLine& line : UiText::Wrap(art, words, WordsWide, UiType::Speech)) lines.push_back(line);
    const int high = TwoRows + Pitch * std::max<int>(0, int(lines.size()) - 1);
    const bool top = clear.foot();                          // (the next talk is where it would be)
    const QRect r(12, top ? 12 + clear.over : High - 12 - high, 1896, high);
    const UiPlace place = top ? UiPage::Top : UiPage::Foot;
    PictureKey key("popups.item");
    key << high << v.pocket << v.held << v.waiting << v.icon.cacheKey();
    page.piece(r, SpeechLook::Lines(key, lines), [&](UiPainter& ui) {
        ui.mapWindow(r);
        const QRect box(r.x() + 44, r.y() + 44, 204, 204);
        ui.fill(box, UiColours::FoundBox);
        ui.fill(box.adjusted(8, 8, -8, -8), UiColours::FoundBoxFace);
        ui.icon(QPoint(box.x() + 102, box.y() + 102), 6, v.icon);
        int y = r.y() + 44;
        for (const UiLine& line : lines)
        {
            ui.text(QRect(r.x() + WordsX, y, WordsWide, Letters), line, UiType::Speech);
            y += Pitch;
        }
        const QRect second(r.x() + WordsX, y + 14, WordsWide, 60);
        int x = 0;
        if (!v.pocket.isEmpty())
            x = 80 + ui.text(second, {{v.pocket, UiInks::FoundName}, {" Case", UiInks::Found}}, UiType::Large);
        if (v.held) ui.text(second.adjusted(x, 0, 0, 0), QString("In Bag: %1").arg(v.held), UiInks::Found, UiType::Large);
        if (v.waiting) SpeechLook::MoreArrow(ui, QPoint(r.x() + 1812, r.y() + high - 68), UiInks::Found.letter);
    }, place);
    return page.toWindow(r, place);
}

QRectF Paint(UiPage& page, const RomArt& art, const Note& v, const Clear& clear, int& high)
{
    constexpr int Pitch = 60, Wide = 1352, Title = 48;
    const QStringList lines = UiText::Wrap(art, v.line, Wide, UiType::Large);
    const int title = v.title.isEmpty() ? 0 : Title, count = std::max<int>(1, lines.size());
    high = (count == 1 ? 160 : 108 + Pitch * count) - (Title - title);
    const QRect r(240, clear.top() ? clear.over + UnderTalk : 28, 1440, high);
    page.piece(r, PictureKey("popups.note") << v.title << v.line, [&](UiPainter& ui) {
        ui.mapWindow(r);
        if (title) ui.text(QRect(r.x() + 44, r.y() + 26, Wide, 30), v.title, UiInks::FoundHead, UiType::Note);
        int y = r.y() + 26 + title;
        for (const QString& line : lines)
        {
            ui.text(QRect(r.x() + 44, y, Wide, Pitch), line, UiInks::Found, UiType::Large);
            y += Pitch;
        }
    }, UiPage::Top);
    return page.toWindow(r, UiPage::Top);
}
}
