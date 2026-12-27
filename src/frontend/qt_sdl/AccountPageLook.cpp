#include "AccountPageLook.h"
#include "UiCentred.h"

#include <algorithm>
#include <utility>

// What only these pages have
namespace AccountColours
{
constexpr UiInk Words = {0xFFFBFBFB, 0xFF717171}, Asks = {0xFF6CACFF, 0xFF1A3A70}, Gold = {0xFFFBD338, 0xFF6A5010},
                Good = {0xFF61FB61, 0xFF186818}, Bad = {0xFFFB7161, 0xFF6A1810}, Off = {0xFF696961, 0xFF383838};
constexpr QRgb Line = 0xFF61B2B2, LinePicked = 0xFFC3EBFB, Face = 0xFF283030, FacePicked = 0xFF30496A;
constexpr QRgb GreyEdge = 0xFF202028, GreyRim = 0xFF515159, GreyFace = 0xFF383841;   // a button that can't be pressed now
constexpr QRgb Point = 0xFF4A90FF, Plate = 0xFF1C50A8;
constexpr QRgb Blue = 0xFF4A90FF, BlueDark = 0xFF284F8C, Pink = 0xFFFF5C8A, PinkDark = 0xFF8C324B, White = 0xFFFFFFFF, WhiteDark = 0xFF96B4E6;
// The point before ON and OFF: round it, its middle, its corners
struct Bullet { QRgb edge, middle, corner; };
constexpr Bullet On = {0xFF202028, 0xFF51B29A, 0xFF386151}, OnPicked = {0xFF105159, 0xFFFBFBFB, 0xFFAAD3D3}, Not = {0xFF202028, 0xFF515159, 0xFF383841};
}

namespace AccountLook
{
namespace
{
// ---- where things are: the approved picture's numbers, the game's pixels from the corner inside the frame ----
constexpr int Dot = 4;
constexpr int X(int at) { return 160 + at * Dot; }
constexpr int Y(int at) { return 124 + at * Dot; }
constexpr QRect At(int x, int y, int w, int h) { return QRect(X(x), Y(y), w * Dot, h * Dot); }

constexpr QRect Window(154, 118, 1612, 844), Title = At(0, 0, 400, 24), Foot = At(0, 184, 400, 24);
constexpr QRect Close(1558, 870, 84, 84), Back(1654, 870, 84, 84), Tips(700, 138, 1024, UiPrompts::High);
// The pieces: the bar at the top, what is under it, the bar at the foot
constexpr QRect Top(154, 118, 1612, 102), Middle(154, 220, 1612, 636), Bottom(154, 856, 1612, 106);

constexpr UiType Digit = {UiType::Large.face, 8}, Letter = {UiType::Large.face, 7};
constexpr UiInk Dim = UiInks::Row(UiState::Locked);

// Our own sign, two speech bubbles: the front one, the one behind it; a light and a dark tone each
const std::vector<const char*> SignArt = {
    "                            ",
    "           ooooooooii       ",
    "          oo    iiooooooo   ",
    "         io            ioo  ",
    "         oo              oo ",
    "         oi              io ",
    "         o               ioi",
    "           xx####        ioi",
    "    x#########xx##       ooi",
    "  #####x         ##      oo ",
    " ##               #      oo ",
    " #                ##     oo ",
    "x#           x#   ##   iooo ",
    "x#    x  ##  ##   ## ooooo  ",
    "x#   ##  ##  ##   ## oooo   ",
    " #   ##  x        x# oo     ",
    " #                ##xoo     ",
    " #x               ##xoo     ",
    " ##            x####  i     ",
    "  ##      #########x        ",
    "   ####  #########          ",
    "    ### ####x               ",
    "      #x###                 ",
    "     x####                  ",
    "     ####                   ",
    "     ###                    "};

void drawSign(UiPainter& ui, int x, int y, bool white)
{
    using namespace AccountColours;
    ui.pixels(QPoint(X(x), Y(y)), Dot, SignArt, {{'#', white ? White : Blue}, {'x', white ? WhiteDark : BlueDark}, {'o', white ? White : Pink}, {'i', white ? WhiteDark : PinkDark}});
}

// ---- lines of words ----
void line(UiPainter& ui, int x, int y, const QString& words, UiInk ink = AccountColours::Words, UiType type = UiType::Body)
{
    ui.text(QRect(X(x), Y(y), X(394) - X(x), UiText::High(type)), words, ink, type);
}

void centred(UiPainter& ui, int y, const UiLine& words, UiType type = UiType::Body)
{
    ui.text(QRect(X(4), Y(y), 392 * Dot, UiText::High(type)), words, type, UiPainter::Centre);
}

void centred(UiPainter& ui, const QStringList& lines, int y, int step, UiInk ink = AccountColours::Words)
{
    for (const QString& l : lines)
    {
        centred(ui, y, {{l, ink}});
        y += step;
    }
}

void lines(UiPainter& ui, int x, int y, int step, const QStringList& all, UiInk ink = AccountColours::Words)
{
    for (const QString& l : all)
    {
        line(ui, x, y, l, ink);
        y += step;
    }
}

// What is kept, what stays: small print in a sunk frame
QRect factsAt(Page page)
{
    if (page == Page::Offer) return At(6, 116, 388, 68);
    if (page == Page::Share) return At(6, 147, 388, 33);
    if (page == Page::ShareOn) return At(6, 120, 388, 33);
    return QRect();
}

// ---- controls ----
void drawBox(UiPainter& ui, const QRect& r, bool picked)
{
    ui.fill(r, picked ? AccountColours::LinePicked : AccountColours::Line);
    ui.fill(r.adjusted(Dot, Dot, -Dot, -Dot), picked ? AccountColours::FacePicked : AccountColours::Face);
}

// PRIVACY and TERMS in the bar at the top (a player without buttons; the others have a hint there)
std::vector<std::pair<Button, QRect>> papersOf(Page page)
{
    if (page == Page::Offer) return {{{"privacy", "PRIVACY"}, At(228, 2, 84, 20)}, {{"terms", "TERMS"}, At(316, 2, 78, 20)}};
    if (page == Page::Share || page == Page::ShareOn) return {{{"privacy", "PRIVACY"}, At(310, 2, 84, 20)}};
    return {};
}

QRect buttonAt(int i, int count) { return At(202 - 67 * count + 134 * i, 186, 130, 20); }
QRect rowAt(int i, int top = 72) { return At(6, top + 24 * i, 388, 21); }
int rowsTop(Page page) { return page == Page::Gifts ? 32 : 72; }
QRect placeAt(int i) { return At(150 + 52 * i, 96, 48, 52); }
QRect arrowAt(int place, bool down) { return QRect(placeAt(place).x(), Y(down ? 151 : 84), 48 * Dot, 8 * Dot); }

void drawBullet(UiPainter& ui, QPoint at, const AccountColours::Bullet& b)
{
    ui.fill(QRect(at.x() + Dot, at.y(), 3 * Dot, 7 * Dot), b.edge);
    ui.fill(QRect(at.x(), at.y() + Dot, 5 * Dot, 5 * Dot), b.edge);
    ui.fill(QRect(at.x() + Dot, at.y() + Dot, 3 * Dot, 5 * Dot), b.corner);
    ui.fill(QRect(at.x() + 2 * Dot, at.y() + Dot, Dot, 5 * Dot), b.middle);
    ui.fill(QRect(at.x() + Dot, at.y() + 2 * Dot, 3 * Dot, 3 * Dot), b.middle);
}

void drawRow(UiPainter& ui, int i, const Row& row, bool picked, int top = 72)
{
    const int y = top + 24 * i;
    const UiInk ink = UiInks::Row(picked ? UiState::Picked : UiState::Plain);
    const UiInk words = picked ? AccountColours::Words : ink;
    drawBox(ui, rowAt(i, top), picked);
    if (!row.toggle)
    {
        ui.pixels(QPoint(X(12), Y(y + 6)), Dot, {" oo     ", "o##oo   ", "o####oo ", "o######o", "o######o", "o####oo ", "o##oo   ", " oo     "},
                  {{'#', UiColours::More()[1].second}, {'o', UiColours::More()[0].second}});
        const bool mail = row.name.startsWith("mail.");
        ui.text(QRect(X(24), Y(y + 3), X(394) - X(24), UiText::High(UiType::Large)), UiLine{{row.words, words, mail}}, UiType::Large);
        const UiInk note = row.message ? AccountColours::Gold : picked ? AccountColours::Words : Dim;
        if (mail) ui.text(QRect(X(200), Y(y + 5), X(390) - X(200), UiText::High(UiType::Body)), row.note, note, UiType::Body, UiPainter::Right);
        else line(ui, 180, y + 5, row.note, note);
        return;
    }
    line(ui, 12, y + 3, row.words, words, UiType::Large);
    for (int k = 0; k < 2; k++)
    {
        const bool set = (k == 0) == row.on;
        drawBullet(ui, QPoint(X(316 + 40 * k), Y(y + 7)), !set ? AccountColours::Not : picked ? AccountColours::OnPicked : AccountColours::On);
        line(ui, 323 + 40 * k, y + 3, k ? "OFF" : "ON", set ? words : AccountColours::Off, UiType::Large);
    }
}

// A button that can't be pressed now, UiPainter::tab's words in the same place
void greyTab(UiPainter ui, const QRect& at, const QString& words)
{
    ui.part(at, "tab", {{"edge", AccountColours::GreyEdge}, {"rim", AccountColours::GreyRim}, {"face", AccountColours::GreyFace}});
    ui.text(at.adjusted(0, 3 * Dot, 0, -2 * Dot), words, AccountColours::Off, UiType::Large, UiPainter::Centre);
}

// ---- the pages ----
void drawAge(UiPainter& ui, const View& v)
{
    centred(ui, 32, {{"How old are you?", AccountColours::Asks}}, UiType::Large);
    centred(ui, {"We only use this once, on your device.", "It isn't saved and it isn't sent to anyone."}, 48, 12, Dim);
    for (int i = 0; i < 2; i++)
    {
        const bool picked = i == v.place;
        const QRect r = placeAt(i);
        drawBox(ui, r, picked);
        ui.text(QRect(r.x(), Y(107), r.width(), UiText::High(Digit)), v.age[i] < 0 ? QString("-") : QString::number(v.age[i]),
                picked ? AccountColours::Words : UiInks::Row(UiState::Plain), Digit, UiPainter::Centre);
        if (!picked) continue;
        for (bool down : {false, true}) ui.at(Dot).moreArrow(QPoint(r.x() + 20 * Dot, arrowAt(i, down).y()), down);
    }
}

void drawYoung(UiPainter& ui)
{
    drawSign(ui, 186, 34, false);
    centred(ui, 70, {{"You can play the whole game without this!", AccountColours::Asks}}, UiType::Large);
    centred(ui, {"Connecting an account is for players of 13 and over", "(older in some countries)."}, 94, 14);
    centred(ui, 132, {{"Have fun in Unova!", AccountColours::Gold}});
}

void drawOffer(UiPainter& ui, const View& v)
{
    drawSign(ui, 11, 30, false);
    line(ui, 44, 29, "Connect your Discord account?", AccountColours::Asks, UiType::Large);
    line(ui, 44, 43, "It's up to you. If you do:", AccountColours::Words, UiType::Large);
    for (int k = 0; k < int(v.promises.size()); k++)
    {
        ui.fill(QRect(X(12), Y(65 + 14 * k), 4 * Dot, 4 * Dot), AccountColours::Point);
        line(ui, 20, 58 + 14 * k, v.promises[k], AccountColours::Words, UiType::Large);
    }
    ui.at(Dot).well(factsAt(v.page));
    lines(ui, 12, 119, 12, {"We keep your Discord number and name, your choices,", "and which gifts you took. Pictures of your team only if you switch",
                            "that on. Disconnect and we delete it. You sign in on Discord's own", "page: we never see your password."}, Dim);
    line(ui, 12, 167, "You must be 13 or older, or as old as Discord asks for in your country.");
}

void drawBrowser(UiPainter& ui, const View& v)
{
    centred(ui, 30, {{"Finish in your browser", AccountColours::Asks}}, UiType::Large);
    centred(ui, {"Does the page there show these four letters?"}, 52, 14);
    for (int k = 0; k < int(v.code.size()); k++)
    {
        const QRect r = At(128 + 37 * k, 74, 33, 32);
        drawBox(ui, r, false);
        ui.text(QRect(r.x(), Y(77), r.width(), UiText::High(Letter)), v.code.mid(k, 1), AccountColours::Words, Letter, UiPainter::Centre);
    }
    centred(ui, {"Yes: sign in there, then come back here.", "No, or other letters: close that page and choose CANCEL."}, 114, 14);
    centred(ui, {"Nothing opened? Choose OPEN AGAIN."}, 150, 14, Dim);
}

void drawShare(UiPainter& ui, const View& v, const Pictures& pictures)
{
    line(ui, 12, 29, "Share how you play?", AccountColours::Asks, UiType::Large);
    lines(ui, 12, 46, 12, {"It helps us balance Pok\u00e9mon and moves and make the game better.", "We don't store your name with it. You can turn it off at any time."});
    lines(ui, 12, 75, 12, {"We get your team when you win a badge, and otherwise once a day", "at most: the Pok\u00e9mon, their moves, items and EVs, your badges and", "the game's version."});
    if (v.candies)
    {
        ui.icon(QPoint(X(26), Y(127)), Dot, pictures.item(SmallCandy));
        line(ui, 44, 120, "You get 5 Small Candies as a thank-you.", AccountColours::Gold);
    }
    const QRect facts = factsAt(v.page);
    ui.at(Dot).well(facts);
    ui.text(QRect(X(12), facts.y() + 3 * Dot, 376 * Dot, UiText::High(UiType::Body)), "Teams you've already sent can't be taken back, because we don't", Dim);
    ui.text(QRect(X(12), facts.y() + 16 * Dot, 376 * Dot, UiText::High(UiType::Body)), "know whose they are. They're deleted after 12 months.", Dim);
}

void drawConnected(UiPainter& ui, const View& v)
{
    const QRect plate = At(8, 27, 40, 40);
    ui.fill(plate, AccountColours::Point);
    ui.fill(plate.adjusted(Dot / 2, Dot / 2, -Dot / 2, -Dot / 2), AccountColours::Plate);
    drawSign(ui, 14, 34, true);
    ui.text(QRect(X(54), Y(28), X(394) - X(54), UiText::High(UiType::Large)), UiLine{{v.name, AccountColours::Words, true}}, UiType::Large);
    line(ui, 54, 46, "Connected", AccountColours::Good);
    if (!v.trainer.isEmpty()) ui.text(QRect(X(110), Y(46), X(394) - X(110), UiText::High(UiType::Body)), UiLine{{"Trainer: ", Dim}, {v.trainer, Dim, true}});
    for (int i = 0; i < int(v.rows.size()); i++) drawRow(ui, i, v.rows[i], v.rows[i].name == v.lit);
    line(ui, 8, 168, v.help, v.unchanged ? AccountColours::Bad : AccountColours::Words);
}

// The sign, what there is to say, and two lines about it
void drawSaid(UiPainter& ui, bool white, const QString& said, UiInk ink, const QStringList& more)
{
    drawSign(ui, 186, 34, white);
    centred(ui, 72, {{said, ink}}, UiType::Large);
    centred(ui, more, 98, 14);
}

void drawGifts(UiPainter& ui, const View& v)
{
    if (v.rows.empty())
    {
        drawSign(ui, 186, 48, false);
        centred(ui, 88, {{"Nothing here right now.", AccountColours::Words}}, UiType::Large);
        centred(ui, {"When there's a gift or a message for you, you'll see it here."}, 112, 14, Dim);
        return;
    }
    for (int i = 0; i < int(v.rows.size()); i++) drawRow(ui, i, v.rows[i], v.rows[i].name == v.lit, rowsTop(v.page));
    if (v.help.isEmpty()) return;
    // (two lines as drawn; a gift of many things needs a third)
    const int wide = 376 * Dot, step = 13 * Dot;
    const bool three = ui.width(v.help) > 2 * wide * 9 / 10;
    ui.at(Dot).well(At(6, 136, 388, three ? 45 : 33));
    ui.paragraph(QRect(X(12), Y(139), wide, (three ? 3 : 2) * step), v.help, AccountColours::Words, UiType::Body, step - UiText::High(UiType::Body));
}

// A gift's or a message's card
void drawCard(UiPainter& ui, int high, const QString& title, const QString& note)
{
    drawBox(ui, At(6, 30, 388, high), true);
    ui.text(QRect(X(12), Y(33), 188 * Dot, UiText::High(UiType::Large)), UiLine{{title, AccountColours::Gold, true}}, UiType::Large);
    ui.text(QRect(X(200), Y(35), X(390) - X(200), UiText::High(UiType::Body)), note, AccountColours::Words, UiType::Body, UiPainter::Right);
}

void drawGift(UiPainter& ui, const AccountMail::Gift& gift, bool saves, const Pictures& pictures)
{
    using Can = AccountMail::Gift::Can;
    const QString until = gift.until ? " until " + AccountMail::Day(*gift.until) + "." : QString(".");
    drawCard(ui, 150, gift.title.toUpper(), gift.welcome() ? QString("For connecting your account") : gift.from());
    const QString say = gift.can == Can::NeedsUpdate ? "This gift needs a newer Duotone." : gift.can == Can::NoRoom ? "There's no room for it." : saves ? "" : "You can't save here.";
    const QString then = gift.can == Can::NeedsUpdate ? "Update the game, then come back. It waits for you" + until : gift.can == Can::NoRoom ? "Make some room in your Bag, then come back. It waits" + until
                       : saves ? gift.message : "Taking a gift saves the game. It waits for you" + until;
    if (gift.welcome())
    {
        ui.icon(QPoint(X(43), Y(85)), 2, pictures.eevee);
        line(ui, 84, 66, "A shiny Eevee", AccountColours::Gold, UiType::Large);
        line(ui, 84, 84, "Lv. 5, Gifted: Wished by Jirachi, the Swift");
        line(ui, 84, 98, "It goes to your PC if your party is full.", Dim);
        // (its first item with its name, the six others side by side: they come in the same number)
        for (int k = 0; k < int(gift.items.size()); k++) ui.icon(QPoint(X(k ? 150 + 26 * k : 30), Y(140)), Dot, pictures.item(gift.items[k].id));
        if (!gift.items.empty()) line(ui, 44, 133, QString("%1 x%2").arg(gift.items.front().name).arg(gift.items.front().count));
        if (gift.items.size() > 1) line(ui, 320, 133, QString("x%1 each").arg(gift.items.back().count));
        if (say.isEmpty()) line(ui, 16, 161, "EXP to level up, and candies that make one stat stronger.", Dim);
        else line(ui, 16, 161, say + " " + then.section(". ", 0, 0) + ".", AccountColours::Gold);
        return;
    }
    // One or two things as drawn; more of them smaller, in two columns
    const int count = int(gift.items.size());
    for (int k = 0; k < count; k++)
    {
        const auto& item = gift.items[k];
        const QString words = QString("%1 x%2").arg(item.name).arg(item.count);
        if (count <= 2)
        {
            ui.icon(QPoint(X(32), Y(70 + 30 * k)), Dot, pictures.item(item.id));
            line(ui, 50, 63 + 30 * k, words, AccountColours::Words, UiType::Large);
            continue;
        }
        const int x = 16 + 190 * (k % 2), y = 54 + 17 * (k / 2);
        ui.icon(QPoint(X(x + 8), Y(y + 6)), Dot / 2, pictures.item(item.id));
        ui.text(QRect(X(x + 20), Y(y), 166 * Dot, UiText::High(UiType::Body)), words, AccountColours::Words);
    }
    if (!say.isEmpty()) centred(ui, 126, {{say, AccountColours::Gold}}, UiType::Large);
    centred(ui, 146, {{then, AccountColours::Words, true}});
}

void drawMessage(UiPainter& ui, const View& v)
{
    drawCard(ui, 122, "FROM PLAYWRIGHT", v.sent);
    for (int k = 0; k < int(v.lines.size()); k++)
        ui.text(QRect(X(16), Y(56 + 15 * k), MessageWide(), UiText::High(UiType::Body)), UiLine{{v.lines[k], AccountColours::Words, true}});
    centred(ui, {v.last ? "Once you close this, the message is deleted." : "There's more of it."}, 162, 14, Dim);
}

void drawThanks(UiPainter& ui, const View& v, const Pictures& pictures)
{
    centred(ui, 34, {{"Thank you!", AccountColours::Asks}}, UiType::Large);
    struct Given { QImage picture; const char* words; };
    std::vector<Given> given{{pictures.item(SmallCandy), "5 Small Candies"}};
    if (v.balls) given.push_back({pictures.item(MasterBall), "3 Master Balls"});
    for (int k = 0; k < int(given.size()); k++)
    {
        const int middle = 200 - 90 * (int(given.size()) - 1) + 180 * k;
        ui.icon(QPoint(X(middle), Y(82)), 6, given[k].picture);
        ui.text(At(middle - 90, 108, 180, 15), given[k].words, AccountColours::Words, UiType::Large, UiPainter::Centre);
    }
    centred(ui, {v.balls ? "You're connected. They're in your Bag." : "They're in your Bag, and yours to keep if you turn it off again."}, 138, 14, Dim);
}

void drawLeaving(UiPainter& ui, const View& v)
{
    centred(ui, 29, {{"Disconnect ", AccountColours::Words}, {v.name, AccountColours::Words, true}, {"?", AccountColours::Words}}, UiType::Large);
    centred(ui, {"We delete your Discord number and name, your choices,", "pictures of your team, the list of gifts you took and messages waiting for you.",
                 "Your save and everything in it stay as they are."}, 49, 13);
    ui.at(Dot).well(At(6, 96, 388, 76));
    line(ui, 12, 99, "What stays:", UiInks::Row(UiState::Plain));
    lines(ui, 12, 112, 13, {"Teams you posted on Discord, and your name on bug reports there.", "Ask us and we'll delete them.",
                            "Team data you shared, without your name, until it's 12 months old.", "Backups, for up to 30 days."}, Dim);
}

void drawFailed(UiPainter& ui)
{
    centred(ui, 66, {{"Couldn't connect.", AccountColours::Bad}}, UiType::Large);
    centred(ui, {"Check your internet connection and try again.", "You can keep playing without it."}, 92, 14);
}

void drawFrame(UiPainter& ui)
{
    ui.window(Window, UiGround::Flat(UiColours::Well), UiColours::RowOf(UiState::Plain).line);
    ui.at(Dot).titleBar(Title);
    ui.at(Dot).promptBar(Foot);
}

void drawPage(UiPainter& ui, const View& v, const Pictures& pictures)
{
    switch (v.page)
    {
    case Page::Checking: centred(ui, 86, {{"One moment...", AccountColours::Words}}, UiType::Large); break;
    case Page::Age: drawAge(ui, v); break;
    case Page::Young: drawYoung(ui); break;
    case Page::Offer: drawOffer(ui, v); break;
    case Page::Browser: drawBrowser(ui, v); break;
    case Page::Share:
    case Page::ShareOn: drawShare(ui, v, pictures); break;
    case Page::Connected:
    case Page::Choices: drawConnected(ui, v); break;
    case Page::Gifts: drawGifts(ui, v); break;
    case Page::Gift: drawGift(ui, v.gift, v.saves, pictures); break;
    case Page::Message: drawMessage(ui, v); break;
    case Page::Thanks: drawThanks(ui, v, pictures); break;
    case Page::Leaving: drawLeaving(ui, v); break;
    case Page::Failed: drawFailed(ui); break;
    case Page::Once: drawSaid(ui, true, "You're connected!", AccountColours::Good, {"This device can't store your sign-in safely, so we don't store it.", "You'll have to connect again the next time you start the game."}); break;
    case Page::SignedOut: drawSaid(ui, false, "Not connected any more.", AccountColours::Words, {"You can connect again whenever you like.", "To delete what may still be there, type /account delete on Discord."}); break;
#ifdef __APPLE__
    case Page::Again: drawSaid(ui, true, "Please connect again after the update.", AccountColours::Words, {"The updated game can't read your old sign-in on this Mac.", "Your account, your choices and your gifts are all still there."}); break;
#else
    case Page::Again: drawSaid(ui, true, "Please connect again.", AccountColours::Words, {"The game can't read your old sign-in on this device.", "Your account, your choices and your gifts are all still there."}); break;
#endif
    }
}

PictureKey middleKey(const View& v, const Pictures& pictures)
{
    PictureKey key("account.middle");
    key << int(v.page) << v.age[0] << v.age[1] << v.place << v.promises.join('\n') << v.code << v.name << v.trainer << v.help << v.unchanged << v.candies << v.balls << v.lines.join('\n') << v.sent << v.last;
    if (v.page == Page::Gift)
    {
        key << v.gift.id << v.gift.title << v.gift.message << v.gift.pokemon << v.gift.from() << int(v.gift.can) << v.saves;
        for (const auto& i : v.gift.items) key << i.id << i.count << i.name;
    }
    for (const Row& r : v.rows) key << r.name << r.on << r.note << (r.name == v.lit);
    key << quint64(pictures.eevee.cacheKey());
    for (const auto& [id, p] : pictures.items) key << id << quint64(p.cacheKey());
    return key;
}
}

int MessageWide() { return 374 * Dot; }

void Paint(UiPage& page, const View& v, const Pictures& pictures, const UiPrompts& tips)
{
    const UiCentred window(page);
    const auto touch = [&](const QString& name, const QRect& r) { window.touch("account." + name, r); };

    const auto title = [](Page p) { return QString(p == Page::Gift || p == Page::Gifts ? "GIFTS" : p == Page::Message ? "A MESSAGE FOR YOU" : "ACCOUNT SYNC"); };
    page.back(UiColours::Shade);
    const auto papers = tips.empty() ? papersOf(v.page) : std::vector<std::pair<Button, QRect>>();
    PictureKey top("account.top");
    top << title(v.page) << v.lit;
    for (const auto& p : papers) top << p.first.name;
    window.piece(Top, top, [&](UiPainter& ui) {
        drawFrame(ui);
        ui.text(QRect(X(10), Y(3), Tips.x() - X(10), UiText::High(UiType::Large)), title(v.page), AccountColours::Words, UiType::Large);
        for (const auto& [b, at] : papers) ui.at(Dot).tab(at, b.words, b.name == v.lit);
    });
    window.piece(Middle, middleKey(v, pictures), [&](UiPainter& ui) { drawFrame(ui); drawPage(ui, v, pictures); });
    const int count = int(v.buttons.size());
    PictureKey foot("account.foot");
    foot << v.lit;
    for (const Button& b : v.buttons) foot << b.words << b.locked;
    window.piece(Bottom, foot, [&](UiPainter& ui) {
        drawFrame(ui);
        for (int i = 0; i < count; i++)
            if (const Button& b = v.buttons[i]; b.locked) greyTab(ui.at(Dot), buttonAt(i, count), b.words);
            else ui.at(Dot).tab(buttonAt(i, count), b.words, b.name == v.lit);
        ui.part(Close.topLeft() + QPoint(10, 10), Dot, "sign.close");
        ui.part(Back.topLeft() + QPoint(10, 10), Dot, "sign.back");
    });
    if (!tips.empty()) window.piece(Tips, PictureKey("account.tips") << tips.key(), [&](UiPainter& ui) { drawFrame(ui); tips.draw(ui, Tips, UiPainter::Right); });

    for (const auto& [b, at] : papers) touch(b.name, at);
    for (int i = 0; i < int(v.rows.size()); i++) touch(v.rows[i].name, rowAt(i, rowsTop(v.page)));
    if (v.page == Page::Age)
    {
        for (int i = 0; i < 2; i++) touch(QString("place.%1").arg(i), placeAt(i));
        // (an arrow is small and near its number: it is tapped in all the room away from it)
        const QRect number = placeAt(v.place);
        const int tall = page.finger();
        touch("up", QRect(number.x(), number.y() - tall, number.width(), tall));
        touch("down", QRect(number.x(), number.y() + number.height(), number.width(), tall));
    }
    for (int i = 0; i < count; i++) touch(v.buttons[i].name, buttonAt(i, count));
    touch("cross", Close);
    touch("arrow", Back);
}
}
