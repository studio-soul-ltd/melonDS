/*
    Duotone: the Trainer Card in the new look (MenuCardLook.h; Duotone docs/UI_LOOK_BUILD.md): its front, its back, the
    badges and the signature, each alone, without a game behind them:
      - what can be tapped is on the page, where it is drawn, on a computer and on every phone, and nothing else is;
      - everything a page says is on it and in its key: whatever changes alone changes the picture;
      - the card has a colour of its own for each rank; the badges and leaders the player hasn't got stay dark;
      - on a phone the page is as large as it can be, readable, and says that the back scrolls;
      - what one paint keeps stays within what a screen may; the longest words of each place fit.

        cmake --build <build> --target duotone-cardlook-tests && [DUO_ROM=<ROM>] <build>/duotone-cardlook-tests
        (Duotone: make emulator-look-test)

    With DUO_MOCKUPS = the mock-ups' art folder the player has the game's picture, and DUO_LOOK_PICTURES = a folder
    gets the approved pictures' own states to lay beside them. Prints each failure and "N checks, M failed"; exit 1
    when any failed. GPL-3.0, like melonDS.
*/
#include <array>
#include <cmath>
#include <set>

#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "BagShapesTests.h"
#include "MenuCardLook.h"
#include "MenuPictures.h"
#include "PokeSprite.h"

namespace
{
using Side = CardView::Side;

QImage mockup(const QString& name, QSize size)
{
    const QImage img(qEnvironmentVariable("DUO_MOCKUPS", "/no/such") + "/" + name + ".png");
    return img.isNull() ? fromMockups(name, size) : img;
}

// a leader as the page has them: the ROM's, or a plain picture
QImage leader(int trainer)
{
    static const QByteArray rom = [] {
        QFile file(qEnvironmentVariable("DUO_ROM", "/no/such.nds"));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }();
    PokeSprite ps;
    PokeSprite::Anim a;
    if (!rom.isEmpty())
    {
        ps.setRom(reinterpret_cast<const melonDS::u8*>(rom.constData()), melonDS::u32(rom.size()));
        if (ps.renderTrainer(trainer, a)) return PokeSprite::Trim(PokeSprite::Picture(a, 1, -1));
    }
    return fromMockups(QString("leader%1").arg(trainer), QSize(72, 66));
}

// "Nate" as the approved picture writes it, a pen two wide
QImage nate()
{
    std::array<unsigned char, CardLook::SignWide * CardLook::SignHigh> bits{};
    const std::vector<std::vector<QPoint>> strokes = {{{18, 50}, {22, 14}, {40, 50}, {46, 10}}, {{70, 32}, {60, 28}, {52, 38}, {56, 48}, {66, 44}, {71, 31}, {71, 46}, {78, 48}},
                                                      {{92, 12}, {88, 42}, {94, 49}, {102, 44}}, {{80, 26}, {104, 24}}, {{106, 38}, {120, 34}, {116, 28}, {108, 32}, {108, 46}, {118, 50}, {134, 42}}, {{20, 58}, {150, 58}}};
    for (const auto& stroke : strokes)
        for (size_t i = 0; i + 1 < stroke.size(); i++)
            for (int k = 0, n = std::max(std::abs(stroke[i + 1].x() - stroke[i].x()), std::abs(stroke[i + 1].y() - stroke[i].y())); k <= n; k++)
                for (int dot = 0; dot < 4; dot++)
                {
                    const QPoint p = stroke[i] + (stroke[i + 1] - stroke[i]) * k / std::max(1, n) + QPoint(dot % 2, dot / 2);
                    bits[size_t(p.y()) * CardLook::SignWide + p.x()] = 1;
                }
    static const QImage drawn = CardLook::Signature(bits.data());
    return drawn;
}

CardView front(bool rosa = false)
{
    CardView v;
    v.rank = 0;
    v.name = rosa ? "Rosa" : "Nate";
    v.kind = rosa ? "Pokémon Breeder" : "Pokémon Trainer";
    v.nature = rosa ? "Lonely" : "Hardy";
    v.dex = "15";
    v.badges = "3 / 8";
    v.cap = "36";
    v.money = "₽10,444";
    v.time = "4:12";
    v.changes = true;
    v.greeting = QStringList{"I am TRAINER!", "I’m pleased to meet you."};
    v.player = mockup(rosa ? "c-rosa-intro" : "c-nate-intro", QSize(80, 180));
    v.earned = 7;
    return v;
}

CardView readOnly()
{
    CardView v = front();
    v.changes = false;
    v.rank = 2;
    return v;
}

CardView cap()
{
    CardView v = front();
    v.picked = 2;
    v.greeting = QStringList{"No Pokémon grows past this level until the next badge."};
    return v;
}

CardView back()
{
    CardView v = front();
    v.side = Side::Back;
    v.facts = {{"ID No.", "11866"}, {"TIME", "4:12"}, {"ADVENTURE STARTED", "12/3/2026"}, {"HALL OF FAME DEBUT", "--"}, {"TIMES LINKED", "6"}, {"LINK BATTLES", "9"}, {"LINK BATTLE WINS", "5"},
               {"LINK BATTLE LOSSES", "4"}, {"LINK TRADES", "2"}, {"WILD POKÉMON ENCOUNTERS", "141"}, {"TRAINERS BATTLED", "38"}, {"PEOPLE PASSED BY", "0"}, {"FEELING CHECKS", "0"}, {"USABLE PASS POWERS", "0"},
               {"MUSICAL PERFORMANCES", "0"}, {"Poké Transfer HIGH SCORE", "0"}, {"Battle Test HIGH SCORE", "0"}, {"CLEARED FUNFEST MISSIONS", "0"}, {"MOVIE SHOOTS", "0"}, {"WINS AT THE PWT", "0"}, {"CUSTOMERS RECOMMENDED TO", "0"}};
    v.signature = nate();
    return v;
}

CardView badges(int badge = 1)
{
    CardView v = front();
    v.side = Side::Badges;
    v.badge = badge;
    v.gym = "Virbank City Gym Leader";
    v.leader = "Roxie";
    v.motto = QStringList{"A Little Poison in Your Days,", "a Little Poison on the Stage"};
    v.badgeName = "Toxic Badge";
    v.received = "12/14/2026";
    v.badgeCap = "30";
    v.obey = "Lv. 30";
    static const QImage roxie = leader(98);
    v.figure = roxie;
    return v;
}

CardView notYet()
{
    CardView v = badges(3);
    v.gym = "Nimbasa City Gym Leader";
    v.leader = "?????";
    v.motto.clear();
    v.badgeName = "Bolt Badge";
    v.received = "Not yet";
    v.figure = QImage();
    return v;
}

CardView sign()
{
    CardView v = front();
    v.side = Side::Sign;
    v.signature = nate();
    v.undo = true;
    return v;
}

const std::map<std::string, CardView>& all()
{
    static const std::map<std::string, CardView> v = {{"front", front()}, {"rosa", front(true)}, {"readonly", readOnly()}, {"cap", cap()}, {"back", back()}, {"badges", badges()}, {"notyet", notYet()}, {"sign", sign()}};
    return v;
}

std::vector<QString> names(const CardView& v)
{
    std::vector<QString> n = {"card.close", "card.back"};
    const auto add = [&](const std::vector<QString>& more) { n.insert(n.end(), more.begin(), more.end()); };
    if (v.side == Side::Front) add({"card.badges", "card.flip", "card.cap"});
    if (v.side == Side::Front && v.changes) add({"card.kind", "card.nature"});
    if (v.side == Side::Back) add({"card.play", "card.sign", "card.flip"});
    if (v.side == Side::Badges) add({"card.card"});
    for (int i = 0; v.side == Side::Badges && i < 8; i++) n.push_back(QString("card.badge.%1").arg(i));
    if (v.side == Side::Sign) add({"card.play", "card.pen", "card.eraser", "card.undo", "card.clear", "card.save", "card.pad"});
    return n;
}

UiPrompts tips(Side side)
{
    using namespace UiButton;
    if (side == Side::Front) return prompts({{{A}, "CHANGE"}, {{L, R}, "FLIP"}, {{X}, "BADGES"}, {{B}, "BACK"}});
    if (side == Side::Back) return prompts({{{Up, Down}, "MORE"}, {{L, R}, "FLIP"}, {{Y}, "SIGN"}, {{B}, "BACK"}, {{A}, "PLAY"}});
    if (side == Side::Badges) return prompts({{{Left, Right}, "BADGES"}, {{X}, "CARD"}, {{B}, "BACK"}});
    return prompts({{{Up, Down, Left, Right}, "MOVE"}, {{A}, "PEN DOWN OR UP"}, {{Y}, "ERASER"}, {{X}, "UNDO"}, {{Start}, "SAVE"}, {{B}, "BACK"}});
}

struct Drawn { QImage picture; UiTargets targets; };
Drawn paint(const CardView& v, QSize size = {1920, 1080})
{
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(0xFF4A8A4A);
    QPainter p(&img);
    UiTargets targets;
    UiPage page(p, QRectF(QPointF(), size), art(), false, targets, true);
    CardLook::Paint(page, art(), v, tips(v.side));
    p.end();
    return {img, targets};
}

void reached(const CardView& v, const UiTargets& targets, const QRectF& room, const std::string& where)
{
    std::set<QString> wanted;
    for (const QString& name : names(v))
    {
        wanted.insert(name);
        const QRectF r = targets.rect(name);
        check(!r.isEmpty() && room.adjusted(-0.1, -0.1, 0.1, 0.1).contains(r) && targets.at(r.center()) == name, where + name.toStdString());
    }
    for (const char* name : {"card.kind", "card.nature", "card.cap", "card.badges", "card.flip", "card.play", "card.sign", "card.card", "card.badge.0", "card.pen", "card.eraser", "card.undo", "card.clear", "card.save", "card.pad"})
        check(wanted.count(name) || targets.rect(name).isEmpty(), where + "no " + name);
}

void places()
{
    for (const QSize size : {QSize(1920, 1080), QSize(1280, 720), QSize(1024, 768), QSize(2560, 1080)})
        for (const auto& [what, v] : all())
            reached(v, paint(v, size).targets, QRectF(QPointF(), size), std::to_string(size.width()) + " x " + std::to_string(size.height()) + ", " + what + ": ");
    // a finger on the card itself turns it over, on what lies on it does what that does
    const UiTargets targets = paint(front()).targets;
    const QRectF card = targets.rect("card.face");
    check(targets.at(QPointF(card.right() - 30, card.center().y())) == "card.face", "the card beside its rows");
}

void onPhones()
{
    for (const Phone& phone : phones())
        for (const auto& one : all())
        {
            const std::string& what = one.first;
            const CardView& v = one.second;
            const std::string where = std::string(phone.name) + ", " + what + ": ";
            bool signs = false;
            int rows = 0;
            UiScroll more;
            const auto draw = [&](QPainter&, UiPage& page) {
                const CardLook::Places at(page.high());
                rows = at.rows;
                CardLook::Paint(page, art(), v, UiPrompts({}, {}));
                if (v.side == Side::Back) more.paint(page, at.list(), {qreal(v.facts.size()), qreal(at.rows), v.at}, 0, true);
                signs = more.state()["shown"].toBool();
            };
            const OnPhone d = onPhone(phone, false, false, draw);
            onThePhone(phone, d, where);
            readable(phone, draw, where);
            reached(v, d.targets, phone.room, where);
            check(signs == (v.side == Side::Back), where + "the sign is there when there is more, and only then");
            check(rows >= 9, where + std::to_string(rows) + " rows of the back");
            if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty() && &phone == &phones()[0])
                check(d.picture.save(dir + "/card-phone-" + QString::fromStdString(what) + ".png"), where + "saved");
        }
}

void ranks()
{
    if (!art().whole()) return;
    std::set<QRgb> cards;
    for (int rank = 0; rank <= 6; rank++)
    {
        CardView v = front();
        v.rank = rank;
        const QImage img = paint(v).picture;
        cards.insert(img.pixel(1210, 900));
        if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty()) check(img.save(dir + QString("/card-rank%1.png").arg(rank)), "a rank is saved");
    }
    check(cards.size() == 7, "seven ranks, seven colours: " + std::to_string(cards.size()));
}

void dark()
{
    if (!art().whole()) return;
    // the big badge is the game's 3D one; without a ROM the page has the small one in its place
    for (int i = 0; i < 8; i++)
        check(art().has(qPrintable(QString("badge.big.%1").arg(i))) != art().ours(), "badge " + std::to_string(i) + " is made from its 3D model, with a ROM");
    // each badge and its leader's face: another picture once it is the player's, and only there
    CardView none = badges(0);
    none.earned = 0;
    const Drawn before = paint(none);
    for (int i = 0; i < 8; i++)
    {
        CardView v = none;
        v.earned = 1 << i;
        v.badge = 0;
        const QRectF column = before.targets.rect(QString("card.badge.%1").arg(i)), whole = paint(v).targets.rect("card.badge.0") | before.targets.rect("card.badge.7");
        const QRect r = changed(before.picture.copy(whole.toAlignedRect()), paint(v).picture.copy(whole.toAlignedRect())).translated(whole.toAlignedRect().topLeft());
        check(!r.isEmpty() && column.adjusted(-1, -20, 1, 20).contains(QRectF(r)), "badge " + std::to_string(i) + " lights its own column");
    }
}

void facts()
{
    using Fact = FactOf<CardView>;
    const auto differ = [](const CardView& v, const std::vector<Fact>& facts, const std::string& where) { eachShows(v, facts, where, [](const CardView& v) { return paint(v).picture; }); };
    const Fact said = {"what is said", [](CardView& v) { v.said = "The card can’t be changed here."; }, true};
    differ(front(), {{"the name", [](CardView& v) { v.name = "Nata"; }, true}, {"the kind", [](CardView& v) { v.kind = "Hiker"; }, true}, {"the nature", [](CardView& v) { v.nature = "Bold"; }, true},
                     {"the Pokedex", [](CardView& v) { v.dex = "16"; }, true}, {"the badges", [](CardView& v) { v.badges = "4 / 8"; }, true}, {"the cap", [](CardView& v) { v.cap = "None"; }, true},
                     {"the money", [](CardView& v) { v.money = "₽10,445"; }, true}, {"the time", [](CardView& v) { v.time = "4:13"; }, true}, {"the greeting", [](CardView& v) { v.greeting[1] = "Hello."; }, true},
                     {"who plays", [](CardView& v) { v.player = front(true).player; }}, {"that it can be changed", [](CardView& v) { v.changes = false; }}, {"the kind picked", [](CardView& v) { v.picked = 0; }},
                     {"the nature picked", [](CardView& v) { v.picked = 1; }}, {"the level cap picked", [](CardView& v) { v.picked = 2; }}, {"the rank", [](CardView& v) { v.rank = 1; }, true}, said}, "the front: ");
    differ(back(), {{"a row's name", [](CardView& v) { v.facts[2].first = "STARTED"; }, true}, {"a row's value", [](CardView& v) { v.facts[2].second = "12/4/2026"; }, true}, {"where the list stands", [](CardView& v) { v.at = 3; }, true},
                    {"the list on its way", [](CardView& v) { v.at = 0.5; }, true}, {"the signature", [](CardView& v) { v.signature = QImage(); }}, {"a part of the signature", [](CardView& v) { v.columns = 60; }}, {"the rank", [](CardView& v) { v.rank = 1; }, true}, said}, "the back: ");
    differ(badges(), {{"the badge picked", [](CardView& v) { v.badge = 2; }}, {"a badge more", [](CardView& v) { v.earned = 15; }, true}, {"the Gym", [](CardView& v) { v.gym = "Castelia City Gym Leader"; }, true}, {"the leader", [](CardView& v) { v.leader = "Burgh"; }, true},
                      {"the motto", [](CardView& v) { v.motto = QStringList("Premier Insect Artist"); }, true}, {"the badge's name", [](CardView& v) { v.badgeName = "Insect Badge"; }, true}, {"the date", [](CardView& v) { v.received = "12/15/2026"; }, true},
                      {"its cap", [](CardView& v) { v.badgeCap = "None"; }, true}, {"who obeys", [](CardView& v) { v.obey = "All"; }, true}, {"the leader's picture", [](CardView& v) { v.figure = QImage(); }}, said}, "the badges: ");
    differ(sign(), {{"the signature", [](CardView& v) { v.signature = QImage(); }}, {"the eraser in hand", [](CardView& v) { v.eraser = true; }}, {"nothing to undo", [](CardView& v) { v.undo = false; }, true}, {"the pen", [](CardView& v) { v.cursor = true; v.pen = QPoint(150, 20); }},
                    {"UNDO picked", [](CardView& v) { v.button = 0; }}, {"the eraser picked", [](CardView& v) { v.button = 5; }}, {"a part of it", [](CardView& v) { v.columns = 60; }}, said}, "the signature: ");
    CardView pen = sign();
    pen.cursor = true;
    pen.pen = QPoint(150, 20);
    differ(pen, {{"the pen elsewhere", [](CardView& v) { v.pen = QPoint(152, 20); }}, {"the pen drawing", [](CardView& v) { v.down = true; }}, {"the pen a rubber", [](CardView& v) { v.eraser = true; }}, {"the pen in a corner", [](CardView& v) { v.pen = QPoint(0, 63); }}}, "the pen: ");
}

void kept()
{
    for (const auto& one : all()) piecesOf(one.first, [&] { paint(one.second); });
}

void words()
{
    if (!art().whole()) return;
    CardView v = front();
    v.name = "WWWWWWWW";
    v.kind = "Pokémon Trainer";
    v.nature = "Adamant";
    v.dex = "1025";
    v.badges = "8 / 8";
    v.cap = "None";
    v.money = "₽9,999,999";
    v.time = "999:59";
    v.rank = 6;
    paint(v);
    for (const char* said : {"Signature saved. Save the game to keep it.", "The card can’t be changed here.", "The game didn't take that (reason 100)."})
        for (CardView page : {front(), back(), badges(), sign()})
        {
            page.said = said;
            paint(page);
        }
    v = back();
    v.at = double(v.facts.size()) - 12;
    for (auto& fact : v.facts) if (fact.second.size() < 4) fact.second = "9,999,999";
    v.facts[3].second = "12/28/2028";
    paint(v);
    const std::vector<std::array<const char*, 5>> leaders = {{"Aspertia City Gym Leader", "Cheren", "A Leader Who Seeks the Right Path", "", "Basic Badge"}, {"Mistralton City Gym Leader", "Skyla", "The Highflying Girl", "", "Quake Badge"},
                                                             {"Opelucid City Gym Leader", "Drayden", "The Spartan Mayor", "", "Legend Badge"}, {"Humilau City Gym Leader", "Marlon", "A Bigger Splash Than the Sea!", "", "Wave Badge"}};
    for (const auto& l : leaders)
    {
        v = badges();
        v.gym = l[0];
        v.leader = l[1];
        v.motto = QStringList(l[2]);
        v.badgeName = l[4];
        v.received = "12/28/2028";
        v.obey = "Lv. 100";
        paint(v);
    }
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    places();
    onPhones();
    ranks();
    dark();
    kept();
    facts();
    words();
    if (const QString dir = qEnvironmentVariable("DUO_LOOK_PICTURES"); !dir.isEmpty())   // to look at beside the approved ones
    {
        for (const auto& [name, v] : all()) check(paint(v).picture.save(dir + "/card-" + QString::fromStdString(name) + ".png"), name + " is saved");
        for (int i = 0; i < 8; i++)
        {
            CardView v = badges(i);
            v.earned = 255;
            v.figure = leader(std::array{97, 98, 95, 94, 99, 96, 100, 101}[size_t(i)]);
            check(paint(v).picture.save(dir + QString("/card-badge%1.png").arg(i)), "a badge is saved");
        }
    }
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
