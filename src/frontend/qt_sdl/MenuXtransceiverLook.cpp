#include "MenuXtransceiverLook.h"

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
constexpr int RowWide = 212, RowHigh = 24, RowStep = 27, Rows = 6, LineStep = 16;
constexpr QRect Row(int i) { return At(4, 32 + RowStep * i, RowWide, RowHigh); }
constexpr QRect List = At(4, 32, RowWide, RowStep * (Rows - 1) + RowHigh), Video = Row(Rows), Paper = At(226, 140, 228, 62),
                Call = At(4, 226, 116, 24), Game = At(124, 226, 116, 24);
constexpr QRect Glass(59, 18, 138, 74);        // the box round the device's screen, on the device's picture
constexpr QPoint GlassOnPage(P(263), P(52));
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
    Write(ui, r.topLeft() + QPoint(29, 4) * Dot, (RowWide - 36) * Dot, name, ink, UiType::Large);
}

void drawAbout(UiPainter& ui, const View& v)
{
    drawPaper(ui, Paper);
    const int x = P(233), wide = 214 * Dot, gap = LineStep * Dot - UiText::High(UiType::Large);
    if (!v.says.isEmpty()) { ui.paragraph(QRect(x, P(146), wide, 3 * LineStep * Dot), v.says, UiInks::Soft, UiType::Large, gap); return; }
    const int role = WriteTo(ui, QPoint(x + wide, P(150)), 100 * Dot, v.role, UiInks::Soft, UiType::Note, false);
    Write(ui, QPoint(x, P(146)), wide - role - 4 * Dot, v.name, UiInks::Soft, UiType::Large);
    ui.paragraph(QRect(x, P(165), wide, 2 * LineStep * Dot), v.about, UiInks::Soft, UiType::Large, gap);
}

void incoming(UiPage& page, const RomArt& art)
{
    page.touch("xtr.page", Alone);
    page.piece(Alone, PictureKey("xtr.incoming"), [&](UiPainter& ui) {
        ui.window(Alone, UiGround::Flat(UiColours::Black), UiColours::RowOf(UiState::Plain).line);
        ui.part(Device, Dot, "xtr.device");
        ui.picture(Device + Glass.topLeft() * Dot, Dot, onGlass(art, Face::None));
        drawPaper(ui, Note);
        const auto line = [&](int y, const char* words) { ui.text(QRect(Note.x(), On(0, y, 1, 1).y(), Note.width(), UiText::High(UiType::Large)), words, UiInks::Soft, UiType::Large, UiPainter::Centre); };
        line(105, "Incoming call");
        line(119, "Someone is calling you.");
        ui.at(Dot).pill(Answer, "ANSWER", UiState::Picked);
    });
    page.touch("xtr.answer", Answer);
}
}

void Paint(UiPage& page, const RomArt& art, const View& v, const UiPrompts& tips)
{
    page.back(UiColours::Shade);
    if (v.incoming) { incoming(page, art); return; }
    const int n = std::min(int(v.contacts.size()), Rows);
    page.touch("xtr.page", Window);
    page.piece(Window, PictureKey("xtr.page"), [&](UiPainter& ui) {
        Frame(ui, UiColours::Black, false);
        ui.at(Dot).part(Page, "xtr.device");
        drawTitle(ui);
        drawRow(ui, Video, "Video chat with players", "xtr.row.off", "xtr.box", XtransceiverColours::Off);
    });
    PictureKey rows("xtr.rows");
    rows << v.picked;
    for (const QString& name : v.contacts) rows << name;
    if (n > 0)
        page.piece(List, rows, [&](UiPainter& ui) {
            for (int i = 0; i < n; i++)
                drawRow(ui, Row(i), v.contacts[i], i == v.picked ? "xtr.row.on" : "xtr.row", i == v.picked ? "xtr.tick" : "xtr.box", XtransceiverColours::Words);
        });
    for (int i = 0; i < n; i++) page.touch(QString("xtr.contact.%1").arg(i), Row(i));
    page.touch("xtr.video", Video);
    page.piece(QRect(GlassOnPage, Glass.size() * Dot), PictureKey("xtr.glass") << v.face, [&](UiPainter& ui) { ui.picture(GlassOnPage, Dot, onGlass(art, v.face)); });
    page.piece(Paper, PictureKey("xtr.about") << v.name << v.role << v.about << v.says, [&](UiPainter& ui) { drawAbout(ui, v); });
    page.piece(Call | Game, PictureKey("xtr.buttons") << (n > 0), [&](UiPainter& ui) {
        ui.at(Dot).pill(Call, "CALL", n > 0 ? UiState::Picked : UiState::Locked);
        ui.at(Dot).pill(Game, "GAME’S LIST", UiState::Plain);
    });
    page.touch("xtr.call", Call);
    page.touch("xtr.game", Game);
    page.touch("xtr.back", Back);
    Prompts(page, "xtr.tips", P(244), P(424), tips);
}
}
