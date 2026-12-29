/*
    Duotone: the account pages' paint (AccountPageLook.h; Duotone docs/UI_LOOK_BUILD.md), alone, with a pretend account:
      - every page has all it can be tapped on, inside the window at every size; on a phone none too near another;
      - what a paint keeps: a second paint of the same page draws nothing anew;
      - every word fits its line.

        cmake --build <build> --target duotone-accountlook-tests && [DUO_ROM=<ROM>] <build>/duotone-accountlook-tests
        (Duotone: make emulator-look-test; DUO_LOOK_PICTURES=<folder>: its pictures)

    Prints each failure and "N checks, M failed"; exit 1 when any failed. GPL-3.0, like melonDS.
*/
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "AccountCardLook.h"
#include "AccountFlow.h"
#include "AccountPageLook.h"
#include "AccountPng.h"
#include "MenuPictures.h"
#include "PhoneGlasses.h"
#include "TextAudit.h"
#include "TouchControls.h"
#include "UiRarityTests.h"
#include "UiText.h"

bool TouchControls::PhoneLayout() { return false; }

namespace
{
int g_checks = 0, g_failed = 0;

void check(bool ok, const std::string& what)
{
    g_checks++;
    if (ok) return;
    g_failed++;
    fprintf(stderr, "FAIL: %s\n", what.c_str());
}

const RomArt& art()
{
    static const RomArt a(qEnvironmentVariable("DUO_ROM", "/no/such.nds"));
    return a;
}

using AccountLook::Page;
struct Shown { std::string name; AccountLook::View view; std::vector<UiPrompt> prompts; };

// Every page, as the steps really bring it up
std::vector<Shown> pages()
{
    std::vector<Shown> all;
    Account::View now;
    AccountFlow::Acts acts;
    const auto none = [] {};
    acts.visit = acts.connect = acts.openAgain = acts.cancel = acts.disconnect = acts.retry = none;
    acts.read = [](AccountFlow::Paper) {};
    acts.change = [](Account::Switch, bool, int) {};
    acts.answered = [&] { now.questionsDone = true; now.shown++; };
    acts.thanked = [&] { now.thanksGiven = true; now.shown++; };
    acts.thank = [](bool) {};
    acts.seen = [](const QString&) {};
    AccountFlow flow(AccountPieces::Of("all"), acts);
    flow.standFor(UiFreshGuard::StandsMs);
    const auto tap = [&](const char* name) { flow.pressed(); flow.tap(name); };
    const auto is = [&](Account::Phase p) { now.phase = p; now.shown++; flow.see(now); flow.see(now); };
    const auto keep = [&](const char* name, Page page) {
        check(flow.page() == page, std::string("the page that came up is ") + name);
        all.push_back({name, flow.view({}, false, {}), flow.prompts()});
    };
    now.code = "KQTM";
    now.name = "route19_runner";
    flow.open();
    keep("0-checking", Page::Checking);
    is(Account::Phase::NotConnected);
    keep("1-age", Page::Age);
    flow.digit(1);
    flow.digit(6);
    keep("1-age-typed", Page::Age);
    flow.a();
    keep("3-offer", Page::Offer);
    is(Account::Phase::Waiting);
    keep("4-browser", Page::Browser);
    is(Account::Phase::Connected);
    flow.thankedNow(AccountFlow::Thanked::Saved);
    is(Account::Phase::Connected);
    keep("8-thanks-13", Page::Thanks);
    flow.a();
    keep("6-connected", Page::Connected);
    flow.move(0, 1);
    keep("6-connected-team", Page::Connected);
    flow.move(0, 1);
    keep("6-connected-play", Page::Connected);
    tap("play");
    keep("13-share-on", Page::ShareOn);
    flow.b();
    tap("choices");
    keep("6-choices", Page::Choices);
    flow.b();
    AccountMail mail = AccountMail::From(QJsonDocument::fromJson(R"({"gifts": [
        {"id": "welcome", "title": "Welcome gift", "pokemon": "welcome-eevee", "items": [{"id": 718, "count": 10}, {"id": 700, "count": 5}, {"id": 703, "count": 5}, {"id": 706, "count": 5}, {"id": 709, "count": 5}, {"id": 712, "count": 5}, {"id": 715, "count": 5}]},
        {"id": "1", "title": "New Year gift", "message": "A happy new year to you and your team!", "until": 1801396800, "items": [{"id": 718, "count": 5}, {"id": 1, "count": 1}]},
        {"id": "2", "title": "WWWWWWWWWWWWWWWWWWWWWWWW", "message": "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", "until": 1801396800, "items": [{"id": 1, "count": 99}, {"id": 2, "count": 99}, {"id": 3, "count": 99}, {"id": 4, "count": 99}, {"id": 5, "count": 99}, {"id": 6, "count": 99}, {"id": 7, "count": 99}]}],
        "messages": [{"id": "m", "sent": 1798372800, "text": "Hi! I saw your report about the bridge on Route 4. It's fixed in the next update. If you're stuck there now, walk back to Castelia City and in again."}]})").object());
    for (auto& g : mail.gifts)
        for (auto& i : g.items) i.name = i.id == 718 ? "Small Candy" : i.id == 1 ? "Master Ball" : "Metal Coat Two";
    for (auto& m : mail.messages) m.lines = UiText::Wrap(art(), m.text, AccountLook::MessageWide(), UiType::Body);
    tap("gifts");
    keep("15-none", Page::Gifts);
    flow.b();
    flow.mailIs(mail);
    tap("gifts");
    keep("14-list", Page::Gifts);
    tap("mail.2");
    keep("7-gift-of-seven", Page::Gift);
    flow.b();
    flow.move(0, 1);
    flow.move(0, 1);
    keep("14-list-three-lines", Page::Gifts);
    tap("mail.3");
    keep("18-message", Page::Message);
    flow.b();
    using Can = AccountMail::Gift::Can;
    for (const auto& [can, name] : {std::pair(Can::Take, "7-gift-new-year"), std::pair(Can::NeedsUpdate, "16-update"), std::pair(Can::ListFull, "19-list-full"), std::pair(Can::NoRoom, "17-room")})
    {
        mail.gifts[0].can = mail.gifts[1].can = can;
        flow.mailIs(mail);
        tap("mail.1");
        keep(name, Page::Gift);
        flow.b();
    }
    tap("mail.0");
    keep("7-welcome-no-room", Page::Gift);
    flow.b();
    mail.gifts[0].can = mail.gifts[1].can = Can::Take;
    flow.close();
    flow.open(false);
    is(Account::Phase::Connected);
    flow.mailIs(mail);
    for (const auto& [which, name] : {std::pair("mail.0", "7-welcome-no-saving"), std::pair("mail.1", "7-gift-no-saving")})
    {
        tap("gifts");
        tap(which);
        keep(name, Page::Gift);
        flow.b();
        flow.b();
    }
    flow.close();
    flow.open();
    is(Account::Phase::Connected);
    tap("gifts");
    mail.messages[0].lines = QStringList{"1", "2", "3", "4", "5", "6", "7"};
    flow.mailIs(mail);
    tap("mail.3");
    keep("18-message-long", Page::Message);
    flow.b();
    mail.gifts = {mail.gifts[0]};
    mail.gifts[0].can = Can::Take;
    mail.messages.clear();
    flow.mailIs(mail);
    flow.b();
    tap("gifts");
    keep("7-gift", Page::Gift);
    flow.b();
    tap("team");
    now.changeFailed = true;
    is(Account::Phase::Connected);
    now.changeFailed = false;
    keep("20-switch", Page::Connected);
    now.kept = false;
    is(Account::Phase::Connected);
    keep("19-once", Page::Once);
    now.kept = true;
    is(Account::Phase::Connected);
    tap("leave");
    keep("9-leaving", Page::Leaving);
    flow.close();
    now = {};
    flow.open();
    is(Account::Phase::Failed);
    keep("9-failed", Page::Failed);
    is(Account::Phase::NotConnected);
    flow.move(1, 0);
    flow.digit(9);
    flow.a();
    keep("2-young", Page::Young);
    flow.close();
    flow.open();
    is(Account::Phase::Connected);
    flow.digit(1);
    flow.digit(8);
    flow.a();
    keep("5-share", Page::Share);
    now.ended = Account::Ended::SignedOut;
    is(Account::Phase::NotConnected);
    keep("21-signed-out", Page::SignedOut);
    now.connectAgain = true;
    is(Account::Phase::NotConnected);
    keep("22-again", Page::Again);
    return all;
}

// A build without gifts: the pages that would speak of them
std::vector<Shown> withoutGifts()
{
    std::vector<Shown> all;
    Account::View now;
    now.name = "route19_runner";
    AccountFlow::Acts acts;
    const auto none = [] {};
    acts.visit = acts.connect = acts.openAgain = acts.cancel = acts.disconnect = acts.retry = acts.thanked = none;
    acts.change = [](Account::Switch, bool, int) {};
    acts.answered = [&] { now.questionsDone = true; now.shown++; };
    AccountFlow flow(AccountPieces::Of("sync_team,play_data,report_name,messages"), acts);
    flow.standFor(UiFreshGuard::StandsMs);
    const auto tap = [&](const char* name) { flow.pressed(); flow.tap(name); };
    const auto is = [&](Account::Phase p) { now.phase = p; now.shown++; flow.see(now); flow.see(now); };
    const auto keep = [&](const char* name, Page page) {
        check(flow.page() == page, std::string("without gifts, the page that came up is ") + name);
        all.push_back({std::string("nogifts-") + name, flow.view({}, false, "Nate"), flow.prompts()});
    };
    flow.open();
    is(Account::Phase::NotConnected);
    keep("age", Page::Age);
    flow.digit(1);
    flow.digit(8);
    flow.a();
    keep("offer", Page::Offer);
    is(Account::Phase::Connected);
    keep("share", Page::Share);
    tap("no");
    is(Account::Phase::Connected);
    keep("connected", Page::Connected);
    tap("gifts");
    keep("messages", Page::Gifts);
    flow.b();
    tap("play");
    keep("share-on", Page::ShareOn);
    flow.b();
    tap("leave");
    keep("leaving", Page::Leaving);
    now.connectAgain = true;
    is(Account::Phase::NotConnected);
    keep("again", Page::Again);
    return all;
}

struct Drawn { QImage picture; UiTargets targets; };

Drawn paint(const Shown& s, const Glass& on)
{
    const bool phone = on.room.phone;
    Drawn d{QImage(on.pixels, QImage::Format_ARGB32_Premultiplied), {}};
    d.picture.setDevicePixelRatio(on.density);
    d.picture.fill(0xFF4A8A4A);
    QPainter p(&d.picture);
    UiPage page(p, on.room, art(), false, d.targets, true);
    const UiPrompts tips([phone](int a) { KeyBindings::Hint h; if (!phone) h.name = QString("Xwqsrlud..cv").mid(a, 1); return h; }, s.prompts);
    AccountLook::Paint(page, s.view, {}, tips);
    return d;
}

// Everything a page can be tapped on
QStringList names(const AccountLook::View& v, bool phone)
{
    QStringList all{"cross", "arrow"};
    for (const auto& b : v.buttons) all << b.name;
    for (const auto& r : v.rows) all << r.name;
    if (v.page == Page::Age) all << "place.0" << "place.1" << "up" << "down";
    const bool offer = v.page == Page::Offer;
    if (phone && (offer || v.page == Page::Share || v.page == Page::ShareOn)) all << "privacy";
    if (phone && offer) all << "terms";
    return all;
}

// ---- the pictures for /team (AccountCardLook) ----------------------------------------------------------

QImage blot(int side, QRgb colour)   // where a picture of the game's would be
{
    QImage one(side, side, QImage::Format_ARGB32_Premultiplied);
    one.fill(colour);
    return one;
}

MonAffix affix(bool prefix, const char* name, const char* text)
{
    MonAffix a;
    a.prefix = prefix;
    a.name = name;
    a.text = a.plain = text;
    return a;
}

std::vector<AccountCardLook::Mon> team()
{
    const QImage type = blot(32, 0xFF8888AA).scaled(32, 14);
    const MonAffix swift = affix(true, "the Swift", "Its Speed is higher while it has more than half of its HP."), veteran = affix(true, "the Veteran", "Hits Fire-type Pokémon harder and takes less from them."),
        brief = affix(true, "the Bodyguard", "Its partner's attacks are stronger."), fox = affix(false, "of the Fox", "It heals a little when its moves work, more with status moves, and may cure its own status at the end of each turn."),   // (the longest text there is)
        stout = affix(false, "the Stout", "Its HP is higher.");
    AccountCardLook::Mon one;
    one.plate.ball = blot(32, 0xFFCC4444);
    one.plate.species = "Pokémon";
    one.plate.level = 1;
    one.icon = blot(32, 0xFF66AA66);
    one.figure = MonFigure::Of(blot(80, 0xFF66AA66));
    one.types = {type, QImage()};
    one.strips.ability = "Regenerator";
    one.strips.abilityWords = "Restores a little HP when withdrawn from battle.";
    for (auto& move : one.moves) move = {"Thunderbolt", type};
    one.stats.fill({100, 100, 100, 0});
    std::vector<AccountCardLook::Mon> all(6, one);
    const auto called = [&](int i, const QString& name, int gender, int rarity, std::vector<MonAffix> affixes) {
        all[i].plate.name = name;
        all[i].plate.gender = gender;
        all[i].plate.rarity = rarity;
        all[i].affixes = std::move(affixes);
    };
    // every piece of it full, and as long as they come
    called(1, "Crabominable", 1, 4, {swift, veteran, swift, veteran, fox, fox, fox, fox});
    all[1].plate.level = 100;
    all[1].plate.before = "Prophesied by Xerneas";
    all[1].plate.behind = "the Quicksilver";
    all[1].plate.shiny = true;
    all[1].types[1] = type;
    all[1].strips.item = "Never-Melt Ice";
    all[1].strips.itemPicture = blot(32, 0xFF88CCEE);
    all[1].strips.itemWords = "A Berry to be consumed by Pokémon. If a Pokémon holds one, it can recover its own HP by a little in battle.";
    all[1].strips.abilityWords = "Raises one stat by a lot and lowers another at the end of each turn, and does so until it leaves the battle.";
    all[1].nature = 3;
    all[1].stats = {{{641, 704, 774, 252}, {299, 368, 368, 252}, {196, 196, 196, 0}, {180, 181, 199, 4}, {104, 104, 104, 0}, {170, 170, 153, 0}}};
    called(0, "Lillipup", 0, 2, {swift, stout});
    all[0].plate.level = 14;
    all[0].moves = {{{"Tackle", type}}};
    called(2, "Klink", 2, 1, {swift, brief, swift, brief, stout, stout, stout, stout});
    called(3, "WWWWWWWWWW", 1, 3, {fox});
    called(4, QString(QChar(0x6F22)) + "Nidoran", 0, 0, {});
    all[4].stats.fill({});   // (nothing known of it: still a picture)
    called(5, "Pidove", 2, -1, {});
    all[5].affixesOn = false;
    return all;
}

void cards(const QString& folder)
{
    const std::vector<AccountCardLook::Mon> six = team(), two(six.begin(), six.begin() + 2);
    const auto drawn = [&](const std::string& name, const std::function<QImage()>& draw, bool ours, bool whole) {
        QJsonArray texts, targets;
        QImage picture;
        QStringList words;
        {
            TextAudit audit(texts, targets);
            picture = draw();
        }
        check(!texts.isEmpty(), name + ": it says something");
        if (ours)
            for (const QJsonValue& t : texts) check(!t["t"].toString().contains(QChar(0x2026)), name + ": every word fits: " + t["t"].toString().toStdString());
        for (const QJsonValue& t : texts) words << t["t"].toString();
        const auto foot = std::find_if(texts.begin(), texts.end(), [](const QJsonValue& t) { return t["t"].toString().startsWith("/team "); });
        if (!whole && foot != texts.end())
            for (const QJsonValue& t : texts)
                if (const QString said = t["t"].toString(); said != "Duotone" && !said.startsWith("/team "))
                    check(t["r"][1].toDouble() + t["r"][3].toDouble() <= QJsonValue(*foot)["r"][1].toDouble(), name + ": it stands over the foot: " + said.toStdString());
        check(whole ? picture.size() == AccountCardLook::Size : picture.width() == AccountCardLook::OneWide && picture.height() <= AccountCardLook::OneMost, name + ": its size");
        const QByteArray png = AccountPng::Of(picture);
        check(!png.isEmpty(), name + ": as a PNG it is small enough");
        check(QImage::fromData(png, "PNG").convertToFormat(QImage::Format_RGB888) == picture.convertToFormat(QImage::Format_RGB888), name + ": the PNG is the same picture");
        for (const char* part : {"pHYs", "tEXt", "iTXt", "tIME", "eXIf"}) check(!png.contains(part), name + ": nothing beside the picture (" + part + ")");
        if (!folder.isEmpty()) picture.save(folder + "/card-" + QString::fromStdString(name) + ".png");
        return words;
    };
    drawn("team", [&] { return AccountCardLook::Team(art(), {"route19_runner", "Nate", false}, six); }, true, true);
    drawn("two", [&] { return AccountCardLook::Team(art(), {"route19_runner", "Rosa", true}, two); }, true, true);
    drawn("no-trainer", [&] { return AccountCardLook::Team(art(), {"a_very_long_name_of_32_characters", {}, false}, two); }, false, true);
    for (int i = 0; i < 6; i++)
    {
        const AccountCardLook::Mon& mon = six[i];
        const std::string name = "one-" + std::to_string(i + 1);
        const QStringList words = drawn(name, [&] { return AccountCardLook::One(art(), {"route19_runner", "Nate", false}, six, i); }, i != 3, false);
        const auto count = [&](const QString& what) { return int(std::count(words.begin(), words.end(), what)); };
        for (const MonAffix& a : mon.affixes)
        {
            const auto same = std::count_if(mon.affixes.begin(), mon.affixes.end(), [&](const MonAffix& b) { return b.name == a.name; });
            check(count(a.name) == same, name + ": every affix is there: " + a.name.toStdString());
            check(count(a.text.section(' ', -1)) + int(std::count_if(words.begin(), words.end(), [&](const QString& w) { return w.endsWith(' ' + a.text.section(' ', -1)); })) >= same, name + ": ... with its text to the end");
        }
        for (const AccountCardLook::Mon::Move& m : mon.moves) check(count(m.name.isEmpty() ? QString("-") : m.name) > 0, name + ": its moves: " + m.name.toStdString());
        check(count(mon.strips.item.isEmpty() ? QString("None") : mon.strips.item) > 0, name + ": what it holds");
        for (const AccountCardLook::Mon::Stat& stat : mon.stats) check(count(QString("%1 EVs").arg(stat.evs)) > 0, name + ": its EVs: " + std::to_string(stat.evs));
        check((count("Rarity") == 1 && count("Affixes") >= 1) == mon.affixesOn, name + ": affixes only where the save plays with them");
    }
    // each of what a stat is made of shows, and a change to it is in the picture
    for (int part = 0; part < 4; part++)
    {
        std::vector<AccountCardLook::Mon> other = two;
        AccountCardLook::Mon::Stat& s = other[1].stats[1];
        *std::array{&s.own, &s.trained, &s.now, &s.evs}[part] += 40;
        const AccountCardLook::Who who{"route19_runner", "Nate", false};
        check(AccountCardLook::One(art(), who, other, 1) != AccountCardLook::One(art(), who, two, 1), "one: part " + std::to_string(part) + " of a stat is drawn");
        check(AccountCardLook::Team(art(), who, other) == AccountCardLook::Team(art(), who, two), "... and the whole team's picture doesn't have it");
    }
    const auto with = [&](bool whole) {
        return [&two, whole](int rarity) {
            std::vector<AccountCardLook::Mon> mons = two;
            mons[0].plate.rarity = rarity;
            const AccountCardLook::Who who{"route19_runner", "Nate", false};
            return whole ? AccountCardLook::Team(art(), who, mons) : AccountCardLook::One(art(), who, mons, 0);
        };
    };
    rarityInInk(check, "one: the plate", UiInks::RarityOn::Band, with(false));
    rarityInInk(check, "one: the affixes' table", UiInks::RarityOn::Paper, with(false));
    rarityInInk(check, "the whole team: a card", UiInks::RarityOn::Dark, with(true));
    check(AccountPng::Bare("nothing").isEmpty() && AccountPng::Bare(QByteArray::fromHex("89504e470d0a1a0a")).isEmpty(), "no PNG: none");
}
}

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    std::vector<Shown> all = pages();
    check(all.size() == 33, "every page came up (" + std::to_string(all.size()) + ")");
    for (Shown& s : withoutGifts()) all.push_back(std::move(s));
    const QString folder = qEnvironmentVariable("DUO_LOOK_PICTURES");
    cards(folder);
    const Glass desktop = WindowGlass({1920, 1080}), hand = PhoneGlasses(AccountLook::PhoneRows).front();
    std::vector<Glass> glasses = AllGlasses(AccountLook::PhoneRows);
    for (const QSize size : {QSize(1440, 900), QSize(1728, 1117)}) glasses.push_back(WindowGlass(size));
    for (const Shown& s : all)
        for (const Glass& glass : glasses)
        {
            const bool phone = glass.room.phone;
            const std::string at = s.name + ", " + glass.name + ": ";
            const Drawn d = paint(s, glass);
            for (const QString& n : names(s.view, phone))
            {
                const QRectF r = d.targets.rect("account." + n);
                check(!r.isEmpty() && glass.room.at.adjusted(-0.5, -0.5, 0.5, 0.5).contains(r), at + n.toStdString() + " is there, inside the window");
                check(d.targets.at(r.center()) == "account." + n, at + n.toStdString() + " is what a tap in its middle finds");
            }
            // (in a window higher than 16:9 nothing slides away from the page to the window's edge; the arrows' room is a
            // finger's, on every glass another number of rows)
            const auto spread = [&](const Drawn& on) {
                const QRectF cross = on.targets.rect("account.cross"), arrow = on.targets.rect("account.arrow");
                QRectF all;
                for (const QString& n : names(s.view, phone))
                    if (n != "up" && n != "down") all |= on.targets.rect("account." + n);
                return all.height() / (arrow.x() - cross.x());
            };
            check(std::abs(spread(d) - spread(paint(s, phone ? hand : desktop))) < 0.05, at + "all of it keeps together");
            if (phone) check(d.targets.crowded().isEmpty(), at + "none too near another (" + d.targets.crowded().join(' ').toStdString() + ")");
            {
                QJsonArray texts, targets;
                TextAudit audit(texts, targets);
                paint(s, glass);
                bool whole = !texts.isEmpty();
                std::string cut;
                for (const QJsonValue& t : texts)
                    if (t["t"].toString().contains(QChar(0x2026))) { whole = false; cut += " " + t["t"].toString().toStdString(); }
                check(whole, at + "every word fits its line" + cut);
                if (s.view.page == Page::Offer)   // (what a player agrees to: no line may lie on another)
                    for (int i = 0; i < texts.size(); i++)
                        for (int k = 0; k < i; k++)
                        {
                            const auto rect = [&](int n) { const QJsonArray r = texts.at(n)["r"].toArray(); return QRectF(r[0].toDouble(), r[1].toDouble(), r[2].toDouble(), r[3].toDouble()); };
                            const QRectF both = rect(i).intersected(rect(k));
                            check(both.height() < 0.3 * std::min(rect(i).height(), rect(k).height()), at + "\"" + texts.at(i)["t"].toString().toStdString() + "\" lies on \"" + texts.at(k)["t"].toString().toStdString() + "\"");
                        }
                if (!s.view.gifts)
                    for (const QJsonValue& t : texts)
                        for (const char* word : {"gift", "candies", "candy"}) check(!t["t"].toString().contains(word, Qt::CaseInsensitive), at + "no gifts here, and not a word about them: " + t["t"].toString().toStdString());
                if (s.view.page == Page::SignedOut)
                    for (const QJsonValue& t : texts) check(!t["t"].toString().contains("deleted"), at + "it never says that anything is deleted");
            }
            if (!folder.isEmpty() && (glass.name == desktop.name || glass.name == hand.name)) d.picture.save(QString("%1/account-%2-%3.png").arg(folder, QString::fromStdString(s.name), phone ? "phone" : "desktop"));
        }
    // What a page keeps, on a computer and on a phone (one page may not push its own pieces out)
    for (const Shown& s : all)
        for (const Glass& glass : {desktop, hand})
        {
            MenuPictures::ClearThisThread();
            paint(s, glass);
            const MenuPictures::Counts first = MenuPictures::ThisThread();
            paint(s, glass);
            const MenuPictures::Counts again = MenuPictures::ThisThread();
            const std::string at = s.name + ", " + glass.name + ": ";
            check(first.kept > 0 && first.kept <= PixelCanvas::MostPieces && qreal(first.bytes) / (4 * PixelCanvas::Wide * PixelCanvas::High) <= PixelCanvas::MostCovered,
                  at + std::to_string(first.kept) + " pieces are kept");
            check(again.made == first.made, at + "the same page again: nothing is drawn anew");
        }
    const QJsonArray mistakes = art().report()["mistakes"].toArray();
    check(!art().whole() || mistakes.isEmpty(), "every part and word drawn is asked for as it can be: " + QJsonDocument(mistakes).toJson(QJsonDocument::Compact).toStdString());
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
