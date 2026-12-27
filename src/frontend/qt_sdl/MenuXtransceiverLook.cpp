#include "MenuXtransceiverLook.h"

#include <algorithm>
#include <cmath>

#include "MenuGadgetsLook.h"

// What only this page has. The game's own, taken from its Xtransceiver
namespace XtransceiverColours
{
constexpr QRgb TitleEdge = 0xFF590008, TitleLine = 0xFFD32030, TitleFace = 0xFF303030,
               PaperEdge = 0xFF181818, PaperLine = 0xFF717171, PaperShade = 0xFFC3C3C3, PaperFace = 0xFFFBFBFB;
constexpr UiInk Words = {0xFFFBFBFB, 0xFF717171}, Off = {0xFF717171, 0xFF333333};
}

namespace XtransceiverLook
{
using namespace GadgetsLook;
namespace
{
// ---- where things are: the approved picture's numbers, in the game's pixels ----------------------
constexpr int RowHigh = 24, LineStep = 16;
constexpr QRect List = At(4, 32, 212, 27 * (Rows - 1) + RowHigh), Paper = At(226, 140, 228, 62),
                Call = At(4, 226, 116, 24), Game = At(124, 226, 116, 24);
constexpr QRect Glass(59, 18, 138, 74);        // the box round the device's screen, on the device's picture
constexpr QPoint GlassOnPage(P(263), P(52));
// How far the device, its screen and the paper move up on a page of so many rows: over the screen is nothing
constexpr int DeviceUp(int high) { return std::min(UiLower::Less(high), 38 * Dot); }
// an incoming call: the device at its own size, in a window of its own
constexpr QRect Alone(410, 66, 1036, 780);
constexpr QPoint Device(416, 72);
constexpr QRect On(int x, int y, int w, int h) { return QRect(Device.x() + x * Dot, Device.y() + y * Dot, w * Dot, h * Dot); }
constexpr QRect Note = On(14, 100, 228, 36), Answer = On(70, 150, 116, 24);

struct Shown { const char *who, *behind; };
constexpr Shown FaceOf(Face f)
{
    if (f == Face::Juniper) return {"xtr.face.juniper", "xtr.behind.juniper"};
    if (f == Face::Hugh) return {"xtr.face.hugh", "xtr.behind.hugh"};
    if (f == Face::Cheren) return {"xtr.face.cheren", "xtr.behind.cheren"};
    if (f == Face::Bianca) return {"xtr.face.bianca", "xtr.behind.bianca"};
    if (f == Face::Mom) return {"xtr.face.mom", "xtr.behind.mom"};
    if (f == Face::Audio) return {"xtr.audio", nullptr};
    return {"xtr.static", nullptr};
}

// What the device's screen shows, in the screen's shape: on each line the black of the device's picture that
// is nearest to its middle, to both sides (the glass is hollow at its top)
QImage onGlass(const RomArt& art, Face face)
{
    const Shown s = FaceOf(face);
    QImage all(Glass.size(), QImage::Format_ARGB32), out(Glass.size(), QImage::Format_ARGB32);
    all.fill(Qt::transparent);
    out.fill(Qt::transparent);
    {
        QPainter p(&all);
        if (s.behind) p.drawImage(0, 0, art.part(s.behind));
        p.drawImage(0, 0, art.part(s.who));
    }
    const QImage device = art.part("xtr.device");
    if (!device.rect().contains(Glass)) return out;   // (no ROM: the tests')
    const int middle = Glass.width() / 2;
    for (int y = 0; y < Glass.height(); y++)
        for (const int step : {-1, 1})
        {
            const auto in = [&](int x) { return x >= 0 && x < Glass.width(); };
            const auto black = [&](int x) { return device.pixel(Glass.x() + x, Glass.y() + y) == UiColours::Black; };
            int x = middle;
            while (in(x) && !black(x)) x += step;
            for (; in(x) && black(x); x += step) out.setPixel(x, y, all.pixel(x, y));
        }
    return out;
}

void drawPaper(UiPainter& ui, const QRect& r)
{
    using namespace XtransceiverColours;
    const auto in = [&](int across, int down) { return r.adjusted(across * Dot, down * Dot, -across * Dot, -down * Dot); };
    ui.fill(r, PaperEdge);
    ui.fill(in(1, 1), PaperLine);
    ui.fill(in(1, 3), PaperShade);
    ui.fill(in(2, 4), PaperFace);
}

void drawTitle(UiPainter& ui)
{
    using namespace XtransceiverColours;
    ui.fill(At(4, 3, 202, 22), TitleEdge);
    ui.fill(At(5, 4, 200, 20), TitleLine);
    ui.fill(At(6, 5, 198, 18), TitleFace);
    Write(ui, QPoint(P(12), P(7)), 180 * Dot, "XTRANSCEIVER", Words, UiType::Large, false);
}

void drawRow(UiPainter& ui, const QRect& r, const QString& name, const char* row, const char* box, UiInk ink)
{
    ui.at(Dot).part(r, row);
    ui.part(r.topLeft() + QPoint(6, 4) * Dot, Dot, box);
    Write(ui, r.topLeft() + QPoint(29, 4) * Dot, r.width() - 36 * Dot, name, ink, UiType::Large);
}

void drawAbout(UiPainter& ui, const View& v, const QRect& paper)
{
    drawPaper(ui, paper);
    const int up = Paper.y() - paper.y();
    const int x = P(233), wide = 214 * Dot, gap = LineStep * Dot - UiText::High(UiType::Large);
    if (!v.says.isEmpty()) { ui.paragraph(QRect(x, P(146) - up, wide, 3 * LineStep * Dot), v.says, UiInks::Soft, UiType::Large, gap); return; }
    const int role = WriteTo(ui, QPoint(x + wide, P(150) - up), 100 * Dot, v.role, UiInks::Soft, UiType::Note, false);
    Write(ui, QPoint(x, P(146) - up), wide - role - 4 * Dot, v.name, UiInks::Soft, UiType::Large);
    ui.paragraph(QRect(x, P(165) - up, wide, 2 * LineStep * Dot), v.about, UiInks::Soft, UiType::Large, gap);
}

void incoming(UiPage& page, const RomArt& art)
{
    // (in the middle of a page of fewer rows)
    const QPointF up(0, std::min(0, (page.high() - Alone.height()) / 2 - Alone.y()));
    page.touch("xtr.page", Alone, UiPage::Middle, up);
    page.piece(Alone, PictureKey("xtr.incoming"), [&](UiPainter& ui) {
        ui.window(Alone, UiGround::Flat(UiColours::Black), UiColours::RowOf(UiState::Plain).line);
        ui.part(Device, Dot, "xtr.device");
        ui.picture(Device + Glass.topLeft() * Dot, Dot, onGlass(art, Face::None));
        drawPaper(ui, Note);
        const auto line = [&](int y, const char* words) { ui.text(QRect(Note.x(), On(0, y, 1, 1).y(), Note.width(), UiText::High(UiType::Large)), words, UiInks::Soft, UiType::Large, UiPainter::Centre); };
        line(105, "Incoming call");
        line(119, "Someone is calling you.");
        ui.at(Dot).pill(Answer, "ANSWER", UiState::Picked);
    }, UiPage::Middle, up);
    page.touch("xtr.answer", Answer, UiPage::Middle, up);
}
}

int SeenOn(int high) { return Rows - (std::max(0, UiLower::Less(high) - 4 * Dot) + Step - 1) / Step; }   // (four of the game's pixels are free under them)
QRect ListAt(int high) { return QRect(List.topLeft(), QSize(List.width(), SeenOn(high) * Step - 3 * Dot)); }

void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips)
{
    page.back(UiColours::Shade);
    if (v.incoming) { incoming(page, art); return; }
    const int high = page.high(), n = std::min(int(v.contacts.size()), Rows - 1), up = DeviceUp(high);
    const QRect window = UiLower::Body(Window, high), list = UiScroll::beside(page, ListAt(high), v.list), paper = Paper.translated(0, -up),
                glass(GlassOnPage - QPoint(0, up), Glass.size() * Dot), call = UiLower::Foot(Call, high), game = UiLower::Foot(Game, high);
    // (the chat keeps its place under the six where all fit; in a list that scrolls it follows the last one)
    const int chat = SeenOn(high) == Rows ? Rows - 1 : n, moved = int(std::lround(v.list.at * Step / Dot)) * Dot;
    const auto rowAt = [&](int i) { return QRect(list.x(), list.y() + i * Step - moved, list.width(), RowHigh * Dot); };
    const auto inSight = [&](int i) { return list.contains(rowAt(i)); };   // (a row only as a whole; the list comes to rest on one)
    page.touch("xtr.page", window);
    page.piece(window, PictureKey("xtr.page"), [&](UiPainter& ui) {
        Frame(ui, high, UiColours::Black, false);
        ui.picture(Page.topLeft(), Dot, art.part("xtr.device", Page.size() / Dot), QRect(0, up / Dot, Page.width() / Dot, UiLower::Body(Page, high).height() / Dot));
        drawTitle(ui);
    });
    PictureKey rows("xtr.rows");
    rows << v.picked << moved << chat << list.width();
    for (const QString& name : v.contacts) rows << name;
    page.piece(list, rows, [&](UiPainter& ui) {
        for (int i = 0; i < n; i++)
            if (inSight(i)) drawRow(ui, rowAt(i), v.contacts[i], i == v.picked ? "xtr.row.on" : "xtr.row", i == v.picked ? "xtr.tick" : "xtr.box", XtransceiverColours::Words);
        if (inSight(chat)) drawRow(ui, rowAt(chat), "Video chat with players", "xtr.row.off", "xtr.box", XtransceiverColours::Off);
    });
    for (int i = 0; i < n; i++)
        if (inSight(i)) page.touch(QString("xtr.contact.%1").arg(i), rowAt(i));
    if (inSight(chat)) page.touch("xtr.video", rowAt(chat));
    page.piece(glass, PictureKey("xtr.glass") << v.face, [&](UiPainter& ui) { ui.picture(glass.topLeft(), Dot, onGlass(art, v.face)); });
    page.piece(paper, PictureKey("xtr.about") << v.name << v.role << v.about << v.says, [&](UiPainter& ui) { drawAbout(ui, v, paper); });
    page.piece(call | game, PictureKey("xtr.buttons") << (n > 0), [&](UiPainter& ui) {
        ui.at(Dot).pill(call, "CALL", n > 0 ? UiState::Picked : UiState::Locked);
        ui.at(Dot).pill(game, "GAME’S LIST", UiState::Plain);
    });
    page.touch("xtr.call", call);
    page.touch("xtr.game", game);
    page.touch("xtr.back", UiLower::Foot(Back, high));
    Prompts(page, "xtr.tips", P(244), P(424), tips);
}
}
