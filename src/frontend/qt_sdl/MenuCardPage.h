/*
    Duotone: the Trainer Card, its page's class (GPL-3.0, same as melonDS). What the page is and does, its data,
    input and state: MenuCard.cpp; today's look: MenuCardPaint.cpp; the new one: MenuCardView.cpp (what it shows, its
    controls) and MenuCardLook.h (its paint). This header is these files' alone.
*/
#pragma once

#include "MenuScreens.h"

#include <algorithm>
#include <array>
#include <vector>

#include <QImage>

#include "GameData.h"
#include "MenuCardLook.h"
#include "MenuScroll.h"
#include "UiScroll.h"

namespace CardScreen
{
using namespace melonDS;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)

constexpr u32 CardSize = 0x6C4, CardSignature = 0x74, SignatureSize = 0x600, BadgeDates = 0x604, KindChosen = 0x602;
constexpr u32 KindClasses = 0x2091DB6;   // the game's list of the card's 16 kinds, 4 bytes each: the Trainers' class
constexpr int SigW = 192, SigH = 64;

// the rows of the card's back (system text 379 lines 5-25, the order the game draws them)
struct Record { const char* label; u32 off; int bytes; bool always; };
inline const Record Records[] = {
    {"Times linked", 0x38, 4, true}, {"Link battles", 0x3C, 4, true}, {"Link battle wins", 0x40, 4, true},
    {"Link battle losses", 0x44, 4, true}, {"Link trades", 0x4C, 4, true}, {"Wild Pokémon encounters", 0x50, 4, true},
    {"Trainers battled", 0x54, 4, true}, {"People passed by", 0x58, 4, false}, {"Feeling Checks", 0x5C, 2, false},
    {"Usable Pass Powers", 0x5E, 2, false}, {"Musical performances", 0x60, 2, false}, {"Poké Transfer high score", 0x62, 2, false},
    {"Battle Test high score", 0x64, 2, false}, {"Cleared Funfest Missions", 0x684, 4, false}, {"Movie shoots", 0x688, 2, false},
    {"Wins at the PWT", 0x68C, 4, false}, {"Customers recommended to", 0x68A, 2, false}};

// the badges (system text 379 lines 65-112)
struct BadgeInfo { const char* name; const char* leader; const char* gym; QRgb colour; int obey; };
inline const BadgeInfo Badges[8] = {
    {"Basic Badge", "Cheren", "Aspertia City Gym", 0xc9ccd6, 20}, {"Toxic Badge", "Roxie", "Virbank City Gym", 0xb65cd8, 30},
    {"Insect Badge", "Burgh", "Castelia City Gym", 0x84cc5c, 40}, {"Bolt Badge", "Elesa", "Nimbasa City Gym", 0xffd23c, 50},
    {"Quake Badge", "Clay", "Driftveil City Gym", 0xc8935c, 60}, {"Jet Badge", "Skyla", "Mistralton City Gym", 0x72c8ff, 70},
    {"Legend Badge", "Drayden", "Opelucid City Gym", 0xe85c5c, 80}, {"Wave Badge", "Marlon", "Humilau City Gym", 0x3c8cff, 0}};

inline QString Date(int y, int m, int d) { return m && d ? QString("%1/%2/%3").arg(m).arg(d).arg(2000 + y) : QString("—"); }
inline QString Clock(int h, int m) { return QString("%1:%2").arg(h).arg(m, 2, 10, QChar('0')); }

class MenuCard : public Menu
{
public:
    bool read(const MenuReader& r) override;
    void opened() override;

    // ---- input ---------------------------------------------------------------------------------
    void pad(MenuHost& h, const MenuPad& p) override;
    void press(MenuHost& h, QPointF at) override;
    void drag(MenuHost& h, QPointF from, QPointF at) override;
    void lift(MenuHost& h, QPointF from, QPointF to) override;
    void lost(MenuHost& h) override;
    void wheel(MenuHost& h, int steps) override { if (view == ViewBack) { backScroll.wheel(steps); h.redraw(); } }
    bool animating() override { return view == ViewBack && backScroll.moving(); }
    bool key(MenuHost& h, int qtKey, const QString& text) override;
    bool scrollStick(MenuHost& h, float y) override;   // the new look's back
    void refused(int why) override;
    bool keepWhileWaiting() const override { return changing; }

    void paint(QPainter& p, const Canvas& c, MenuHost& h, bool keep) override;
    void paintToday(QPainter& p, const Canvas& c, MenuHost& h, bool keep);
    void paintLook(QPainter& p, const Canvas& c, MenuHost& h, bool keep);
    QJsonObject state() const override;
    QString act(MenuHost& h, const QJsonObject& a) override;

private:
    enum View { ViewFront = 0, ViewBack, ViewBadges, ViewSign };
    struct Ymd { int y = 0, m = 0, d = 0; };
    struct Hof { int y = 0, m = 0, d = 0, h = 0, mi = 0; };
    struct Data
    {
        u32 card = 0, money = 0, dex = 0, id = 0, badges = 0, results = 0;
        int kind = 0, nature = 0;   // the Trainer's kind (a line of the game's list), the nature
        int rank = 0, hours = 0, minutes = 0, seconds = 0;
        QString name;
        Ymd started;
        Hof hof;
        std::vector<u32> records;
        std::array<u8, SigW * SigH> sig{};
        Ymd badgeDate[8];
        bool editable = false, rosa = false;
        int levelCap = 0;      // CardData.levelCap: IronLevelCap() (100 = none); 0 = the game didn't write it
        bool capOff = false;   // CardData.capOff: the save has no level cap at all
        bool changes = false;  // the kind and the nature can be changed: the game is new enough, the card isn't locked
    };
    struct Btn { QString key, label; QColor colour; bool solid = false, centre = false, enabled = true, toggle = false; };
    enum HitKind { HitNone, HitButton, HitBadge, HitCard, HitClose, HitOutside };
    struct Hit { HitKind kind = HitNone; int index = -1; QString key; };
    struct Hits
    {
        std::vector<std::pair<QString, QRectF>> buttons;
        std::vector<QRectF> badges;
        QRectF card, sig, close, panel;
    };
    struct BtnHit { QString key; QRectF rect; };
    struct Layout
    {
        QRectF panel, title, card, side, strip, hint, close;
        qreal bx = 0, bw = 0, by = 0, bh = 0, gap = 0;
        QRectF button(int i, bool sign) const
        {
            if (sign && i < 2) return QRectF(bx + i * (bw / 2 + gap / 2), by, bw / 2 - gap / 2, bh * 0.8);
            const int j = sign ? i - 1 : i;
            return QRectF(bx, by + j * (bh + gap) + (sign ? gap * 0.6 : 0), bw, bh);
        }
    };

    Layout layout(const Canvas& c) const;
    std::vector<Btn> buttons() const;
    void press(MenuHost& h, const QString& key);
    void flip() { view = view == ViewBack ? ViewFront : ViewBack; focus = 0; message.clear(); }
    void openBadges();

    // ---- the signature editor ------------------------------------------------------------------
    void padSign(MenuHost& h, const MenuPad& p);
    void pushUndo();
    void undo();
    // a line of the pen (2 x 2) or the eraser (7 x 7) from a to b
    void stroke(QPoint a, QPoint b);
    // a window point -> a signature pixel ((-1, -1) outside; `clamp` keeps it on the edge)
    QPoint sigPixel(QPointF at, bool clamp = false) const;
    int editPixels() const { int n = 0; for (u8 v : edit) n += v; return n; }

    // ---- painting --------------------------------------------------------------------------------
    void paintCardFrame(QPainter& p, const Canvas& c, const Theme& t, const QRectF& r) const;
    void paintDiamond(QPainter& p, QPointF ctr, qreal s, const QColor& fill, const QColor& line, qreal lw) const;
    const QImage& bust(int g, QSize size);
    void paintFront(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits);
    struct BackRow { QString label, value; };
    std::vector<BackRow> backRows() const;
    int visibleRows() const { return 5; }
    int maxScroll() const { return std::max(0, int(backRows().size()) - visibleRows()); }
    void paintSignature(QPainter& p, const Canvas& c, const QRectF& box, const std::array<u8, SigW * SigH>& bits, qreal reveal) const;
    QRectF sigBoxIn(const QRectF& area) const;
    qreal playback() const;
    void paintBack(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits);
    void paintBadges(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits);
    void paintSign(QPainter& p, const Canvas& c, const Theme& t, const Layout& L, Hits& hits);
    QString stripText() const;

    // ---- the new look (MenuCardView.cpp) -----------------------------------------------------------
    // What is tapped, by name: "card.flip", "card.face" (the card: it flips too), "card.badges", "card.sign", "card.play",
    // "card.kind", "card.nature" (the next one), "card.cap" (what it means), "card.card" (from the badges to the card), "card.badge.<i>", "card.pad" (drawn on), "card.pen", "card.eraser",
    // "card.undo", "card.clear", "card.save", "card.back" (a step back, as B), "card.close", "card.away" (beside the page)
    void readForLook(const u8* rom, u32 length);
    QString textLine(int line, const char* without) const;
    std::vector<std::pair<QString, QString>> facts() const;
    CardView viewNow();
    std::vector<UiPrompt> prompts() const;
    void padLook(MenuHost& h, const MenuPad& p);
    void walkButtons(int by);
    enum Line { LineKind = 0, LineNature, LineCap };   // the first two: CmdCardChange's first number too
    bool picks(Line which) const { return padShown && line == which; }
    void change(MenuHost& h, int which);
    void leave(MenuHost& h);
    QString tappedInLook(QPointF from, QPointF to);
    void tap(MenuHost& h, const QString& name);
    // a signature's picture, made again when it is another one
    struct Drawn
    {
        std::array<u8, SigW * SigH> bits{};
        QImage picture;
        const QImage& of(const std::array<u8, SigW * SigH>& now);
    };

    Hit hit(QPointF pt) const;
    // the level cap with n badges (battle_data.tsv L lines, through the game data reader; 0 unknown)
    static int capWith(int n) { return GameData::LevelCapNow(0, n); }
    // The cap the battles and Rare Candies obey now: the game's IronLevelCap(); a game too old to
    // write it, the L line for the badges earned (that one can't see the Champion or the setting).
    int capNow() const { return GameData::LevelCapNow(data.levelCap, __builtin_popcount(data.badges & 0xFF)); }
    // The cap badge i (0-7) brings: none (100) when the save has no cap at all.
    int badgeCap(int i) const { return data.capOff ? 100 : capWith(i + 1); }
    QString capLine() const { return capSays("Your Pokémon can't grow past the level cap until you earn the next badge."); }
    QString capMeans() const { return capSays("No Pokémon grows past this level until the next badge."); }   // the new look's: in one line
    QString capSays(const char* capped) const;   // ... `capped`: the words while there is a cap
    // A cap as the card writes it: 100 or more = none; 0 = unknown (no L line).
    static QString CapText(int cap) { return cap >= 100 ? QString("None") : cap > 0 ? QString::number(cap) : QString("?"); }

    MenuHost* host = nullptr;
    Data data;
    View view = ViewFront;
    int focus = 0, badgeSel = 0;
    mutable MenuScroll backScroll;   // the back's rows (MenuScroll.h)
    mutable QRectF keptBackList, keptBackBar;
    bool padShown = false, signSent = false;
    QString message;
    mutable qint64 playStart = 0;
    // the editor
    std::array<u8, SigW * SigH> edit{};
    std::vector<std::array<u8, SigW * SigH>> undoStack;
    bool eraser = false, drawing = false, penDown = false;
    QPoint pen{SigW / 2, SigH / 2}, lastPx;
    // the picture, the level caps
    const u8* artRom = nullptr;
    QImage art[2];
    bool artIntro[2] = {false, false};   // art[g] is the intro picture (else the battle sprite)
    QImage bustImg[2];                   // painting thread: art[g] framed for the box (bust())
    QSize bustFor[2];
    qint64 bustKey[2] = {0, 0};
    Hits lastHits;
    // the new look
    int line = LineKind;            // the front's line the D-pad stands on; shown once the D-pad or A was used (padShown)
    bool changing = false;          // the game carries out a change of this page's: it stays up meanwhile
    const RomArt* look = nullptr;   // its parts while it is on, else null: asked once a frame (read()), the answer for all of the page
    UiTargets targets;              // as last painted
    UiScroll more;                  // on a phone: the sign that the back scrolls
    const u8* lookRom = nullptr;
    std::vector<QString> cardText, kindText;
    QImage figures[8];              // the leaders
    Drawn kept, drawn;              // the card's signature, the one being drawn
};
}  // namespace CardScreen
