/*
    Duotone: the Xtransceiver in the Duotone look (GPL-3.0, same as melonDS). Screen 92 on the menu
    framework (MenuScreens.h, docs/MENUS.md "The gadgets"), from mock-up B (build/mockups/B/
    xtransceiver.html).

    What the game's Xtransceiver does (overlay 259): the item opens a list of the people the save
    has registered (the contact block, save block 66 +0xB4: +8 + contact; 0 the Professor, 1 the
    rival, 2 Cheren, 3 Bianca, 4 Mom, 5 Curtis / Yancy; names = system text 393) and calls one: a
    call scene with the game's own talk (Cheren's type advice, Bianca's friendship check, the
    Professor's evolution notes ...). Its four-way video chat between players used DS wireless /
    Nintendo WFC and is gone. The story's own calls (script command CallXTransceiver, 8 scenes)
    run the same app.

    Ours: part 1 = the contacts with a Call button; Call hands over to the GAME'S call scene for
    that person (the game's side runs the game's own app in its "call now" mode: src/code/menu/
    gadget_screens.h; faces and talk on the top screen, what you can say on the touch screen, which is
    shown meanwhile) and this page comes back when the call ends. Part 2 = an incoming story
    call: a card with Answer, then the game's scene. The player-to-player chat is shown greyed
    with the reason (co-op's chat takes its place).

    The game's data (the mailbox's +0x40 block): +0 part (1 the item, 2 an incoming call), +1
    contacts, +2 times a call came back, +3 the contact last called, +4 GameData, +8 the player's
    info, +0xC the contact block, +0x14 u8 contacts[6] (0xFF unused), +0x1A u16 scene, +0x1C its
    second value. Commands: 90 Back, 92 Call (contact), 93 Game (the game's own list), 94 Answer.
*/
#include "MenuGadgets.h"

#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QPainterPath>
#include <map>

#include "PanelStyle.h"

using namespace melonDS;
using namespace PanelStyle;
using namespace MenuStyle;
using namespace IronMailbox::Menu;   // IRONMENU's layout and numbers (src/mailboxes/IRONMENU.json)
using namespace MenuGadgets;

namespace
{
const QColor CallGreen(0x3f, 0xa8, 0x62);

struct Who { const char* name; const char* role; const char* about; const char* portrait; };
// (the rival's name is the player's choice in the introduction; Hugh is the game's own)
const Who People[6] = {
    {"Professor Juniper", "The Pokémon Professor", "Ask her how one of your Pokémon evolves, and about your Pokédex.", "juniper"},
    {"Hugh", "Your rival", "Hugh tells you where he is and what he is up to.", "hugh"},
    {"Cheren", "Aspertia's Gym Leader", "Cheren explains type match-ups and Abilities.", "cheren"},
    {"Bianca", "The Professor's assistant", "Bianca checks how friendly your Pokémon are, and what their held items do.", "bianca"},
    {"Mom", "Home, Aspertia City", "Mom has a word for you.", "mom"},
    {"Yancy", "A friend from Nimbasa City", "The owner of the Xtransceiver you found.", "yancy"},
};

class MenuXtransceiver : public MenuScreen
{
public:
    bool read(const MenuReader& r) override
    {
        if (!MenuGadgetsWanted()) return false;
        const int pt = r.d8(GadgetData::OffPart);
        if (pt != 1 && pt != 2) return false;
        std::vector<int> list;
        for (int i = 0; i < 6; i++) if (r.d8(GadgetData::OffContacts + i) < 6) list.push_back(r.d8(GadgetData::OffContacts + i));
        const int rn = r.d8(GadgetData::OffRuns), sc = r.d16(GadgetData::OffScene);
        const u32 info = r.d32(GadgetData::OffPlayerInfo);
        const bool ro = MenuReader::ram(info) && r.rd8(info + 0x1D) == 1;
        if (pt != part || list != contacts || rn != runs || sc != scene || ro != rosa) changed = true;
        if (rn != runs && pt == 1) message = "The call has ended.";
        part = pt; contacts = list; runs = rn; scene = sc; rosa = ro;
        return true;
    }
    void tick(MenuHost& host) override { if (changed || (part == 2 && ++ticks % 20 == 0)) { changed = false; host.redraw(); } }
    void opened() override { padShown = false; if (focus >= int(contacts.size())) focus = 0; onCall = true; }

    void pad(MenuHost& host, const MenuPad& pd) override
    {
        if (part == 2) { if (pd.a || pd.start) host.answer(CmdGadgetAnswer); return; }   // (a story call can only be answered)
        if (pd.b || pd.x || pd.start) { host.answer(CmdGadgetBack); return; }
        const int n = int(contacts.size());
        if (pd.dx || pd.dy)
        {
            message.clear();
            if (!padShown) padShown = true;
            else if (zone == 0)
            {
                if (pd.dy < 0 && focus > 0) focus--;
                else if (pd.dy > 0 && focus + 1 < n) focus++;
                else if (pd.dy > 0) { zone = 1; button = 1; }
                else if (pd.dx > 0 && n > 0) { zone = 1; button = 0; }
            }
            else
            {
                const std::vector<QRectF> B = buttons(lastCanvas);
                const int at = Navigate(B, button, pd.dx, pd.dy);
                if (at != button) button = at;
                else if ((pd.dx < 0 || pd.dy < 0) && n > 0) zone = 0;
            }
            host.redraw();
        }
        if (pd.a) { padShown = true; if (zone == 0) { zone = 1; button = 0; host.redraw(); } else press(host, button); }
        if (pd.y && n > 0) press(host, 0);
    }

    void paint(QPainter& p, const Canvas& c, MenuHost& host, bool keep) override
    {
        const Theme& t = host.theme();
        const Frame f = MakeFrame(c);
        if (part == 2) { paintIncoming(p, c, host, keep); return; }
        const int n = int(contacts.size());
        const std::vector<QRectF> B = buttons(c);
        auto bsel = [&](int i) { return padShown && zone == 1 && button == i; };
        PaintFrame(p, c, t, f, "Xtransceiver", t.title, "calls", hint(), c.phone ? QString() : "↑↓ choose · A call · B close", bsel(2));
        const QRectF list = listRect(c);
        std::vector<QRectF> rows;
        const qreal gap = c.u(8), rh = std::min(c.u(c.phone ? 62 : 64), (list.height() - c.u(52) - 5 * gap) / 6);
        if (n == 0)
        {
            Card(p, c, QRectF(list.left(), list.top(), list.width(), rh * 1.6), t);
            Font(p, c, 15);
            Text(p, QRectF(list.left() + c.u(20), list.top(), list.width() - c.u(40), rh * 1.6), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
                 "Nobody to call yet. People are added as you meet them in the story.", t.textDim);
        }
        for (int i = 0; i < n; i++)
        {
            const Who& w = who(contacts[i]);
            const QRectF r(list.left(), list.top() + i * (rh + gap), list.width(), rh);
            rows.push_back(r);
            const bool on = i == focus;
            MenuStyle::Tile(p, c, r, c.u(14), t, true, on);
            const QRectF face(r.left() + c.u(12), r.top() + rh * 0.12, rh * 0.76, rh * 0.76);
            drawFace(p, c, host, face, w, false);
            const qreal tx = face.right() + c.u(14);
            Font(p, c, 18);
            Text(p, QRectF(tx, r.top() + rh * 0.10, r.width() - tx + r.left(), rh * 0.45), Qt::AlignLeft | Qt::AlignVCenter, w.name, t.text);
            Font(p, c, 12);
            Text(p, QRectF(tx, r.top() + rh * 0.52, r.width() - tx + r.left(), rh * 0.36), Qt::AlignLeft | Qt::AlignVCenter, w.role, on ? t.text : t.textDim);
        }
        // the players' own chat: gone
        const QRectF dead(list.left(), list.bottom() - c.u(44), list.width(), c.u(44));
        Card(p, c, dead, t);
        Font(p, c, 12);
        Text(p, dead.adjusted(c.u(16), 0, -c.u(16), 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
             "Video chat with other players used DS wireless and Nintendo WFC: gone. Co-op's waves and battles take its place.", t.textDim);
        // the one chosen
        const QRectF card = cardRect(c);
        Card(p, c, card, t);
        if (n > 0)
        {
            const Who& w = who(contacts[std::clamp(focus, 0, n - 1)]);
            const QRectF pic(card.left() + c.u(16), card.top() + c.u(16), card.width() - c.u(32), B[0].top() - card.top() - c.u(16) - c.u(c.phone ? 92 : 100));
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            QPainterPath pp;
            pp.addRoundedRect(pic, c.u(14), c.u(14));
            p.fillPath(pp, t.surface);
            p.setPen(QPen(t.frame, std::max<qreal>(1, c.u(2))));
            p.drawPath(pp);
            p.restore();
            const qreal side = std::min(pic.width(), pic.height()) * 0.82;
            drawFace(p, c, host, QRectF(pic.center().x() - side / 2, pic.center().y() - side / 2, side, side), w, true);
            Font(p, c, 22);
            Text(p, QRectF(pic.left(), pic.bottom() + c.u(8), pic.width(), c.u(30)), Qt::AlignLeft | Qt::AlignVCenter, w.name, t.text);
            Font(p, c, 13);
            Text(p, QRectF(pic.left(), pic.bottom() + c.u(38), pic.width(), c.u(46)), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, w.about, t.textDim);
        }
        Button(p, c, B[0], t, "Call", n > 0, bsel(0) || (!padShown && n > 0), false, 18, n > 0 ? CallGreen : QColor());
        Button(p, c, B[1], t, "The game's list", true, bsel(1), false, 14);
        if (keep) { lastCanvas = c; keptRows = rows; keptButtons = B; }
    }

    void lift(MenuHost& host, QPointF from, QPointF to) override
    {
        auto hit = [&](QPointF pt) {
            for (int i = 0; i < int(keptRows.size()); i++) if (keptRows[i].contains(pt)) return i;
            for (int i = 0; i < int(keptButtons.size()); i++) if (keptButtons[i].contains(pt)) return 100 + i;
            return -1;
        };
        const int a = hit(from);
        if (a < 0 || a != hit(to)) return;
        padShown = false;
        message.clear();
        if (part == 2) { if (a == 100) host.answer(CmdGadgetAnswer); return; }
        if (a < 100) { focus = a; zone = 0; host.redraw(); return; }
        press(host, a - 100);
    }
    bool key(MenuHost& host, int qtKey, const QString&) override
    {
        if (qtKey == Qt::Key_Escape && part == 1) { host.answer(CmdGadgetBack); return true; }
        return false;
    }
    void refused(int why) override { message = why == 90 ? QString("They can't be called now.") : QString("The game didn't take that (reason %1).").arg(why); }

    QJsonObject state() const override
    {
        QJsonArray list;
        for (size_t i = 0; i < contacts.size(); i++)
        {
            QJsonObject o{{"contact", contacts[i]}, {"name", who(contacts[i]).name}};
            if (i < keptRows.size()) o["rect"] = RectJson(keptRows[i]);
            list.append(o);
        }
        QJsonObject o{{"part", part}, {"contacts", list}, {"focus", focus}, {"zone", zone}, {"button", button}, {"runs", runs},
                      {"scene", scene}, {"message", message}, {"pad_shown", padShown}};
        static const char* keys[3] = {"call", "game", "close"};
        for (int i = 0; i < 3 && i < int(keptButtons.size()); i++) o[part == 2 && i == 0 ? "answer" : keys[i]] = RectJson(keptButtons[i]);
        return o;
    }
    // menu_act: {"act": "call", "contact": n}, {"act": "press", "item": "call" | "game" | "close" | "answer"}, {"act": "focus", "to": row}
    QString act(MenuHost& host, const QJsonObject& a) override
    {
        const QString what = a["act"].toString();
        if (what == "focus") { focus = std::clamp(a["to"].toInt(), 0, std::max(0, int(contacts.size()) - 1)); zone = 0; padShown = true; host.redraw(); return {}; }
        if (what == "call")
        {
            if (part != 1) return "an incoming call is up";
            host.answer(CmdGadgetCall, u32(a["contact"].toInt()));   // (tests: any contact, the game refuses the unlisted)
            return {};
        }
        if (what != "press") return "unknown act (call, press, focus)";
        const QString item = a["item"].toString();
        if (item == "answer") { if (part != 2) return "no incoming call"; host.answer(CmdGadgetAnswer); return {}; }
        if (part != 1) return "an incoming call is up (answer)";
        const int i = item == "call" ? 0 : item == "game" ? 1 : item == "close" ? 2 : -1;
        if (i < 0) return "no such item (call, game, close, answer)";
        press(host, i);
        return {};
    }

private:
    Who who(int contact) const
    {
        Who w = People[std::clamp(contact, 0, 5)];
        if (contact == 5 && rosa) { w.name = "Curtis"; w.portrait = "curtis"; }   // (Rosa's friend is Curtis)
        return w;
    }
    QRectF listRect(const Canvas& c) const
    {
        const Frame f = MakeFrame(c);
        const qreal rightW = f.body.width() * 0.38;
        return QRectF(f.body.left(), f.body.top(), f.body.width() - rightW - c.u(20), f.body.height());
    }
    QRectF cardRect(const Canvas& c) const
    {
        const Frame f = MakeFrame(c);
        const qreal rightW = f.body.width() * 0.38;
        return QRectF(f.body.right() - rightW, f.body.top(), rightW, f.body.height());
    }
    // 0 Call (Answer on an incoming call), 1 the game's list, 2 Close
    std::vector<QRectF> buttons(const Canvas& c) const
    {
        const Frame f = MakeFrame(c);
        std::vector<QRectF> B(3);
        if (part == 2)
        {
            const QRectF card = incomingRect(c);
            const qreal bw = card.width() * 0.5, bh = c.u(c.phone ? 60 : 56);
            B[0] = QRectF(card.center().x() - bw / 2, card.bottom() - c.u(28) - bh, bw, bh);
            return B;
        }
        const QRectF card = cardRect(c);
        const qreal bh = c.u(c.phone ? 52 : 48), gap = c.u(10), w = card.width() - c.u(32);
        B[0] = QRectF(card.left() + c.u(16), card.bottom() - c.u(16) - bh, w * 0.5 - gap / 2, bh);
        B[1] = QRectF(B[0].right() + gap, B[0].top(), w * 0.5 - gap / 2, bh);
        B[2] = f.close;
        return B;
    }
    QRectF incomingRect(const Canvas& c) const
    {
        const qreal w = c.u(c.phone ? 560 : 520), h = c.u(c.phone ? 330 : 320);
        return QRectF(c.area.center().x() - w / 2, c.area.center().y() - h / 2, w, h);
    }
    void paintIncoming(QPainter& p, const Canvas& c, MenuHost& host, bool keep)
    {
        const Theme& t = host.theme();
        const QRectF card = incomingRect(c);
        const std::vector<QRectF> B = buttons(c);
        MenuStyle::Dim(p, c.area.adjusted(-4000, -4000, 4000, 4000), 0.85);
        MenuStyle::Panel(p, c, card, t);
        Caption(p, c, QRectF(card.left() + c.u(28), card.top() + c.u(20), card.width() - c.u(56), c.u(18)), t, "XTRANSCEIVER");
        // the ring: three arcs that pulse (about twice a second)
        const QPointF ctr(card.center().x(), card.top() + card.height() * 0.36);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const int beat = (ticks / 20) % 3;
        for (int i = 0; i < 3; i++)
        {
            QColor ring = i <= beat ? t.you : t.frame;
            p.setPen(QPen(ring, std::max<qreal>(1.5, c.u(4)), Qt::SolidLine, Qt::RoundCap));
            const qreal rr = c.u(26 + 14 * i);
            p.drawArc(QRectF(ctr.x() - rr, ctr.y() - rr, 2 * rr, 2 * rr), 45 * 16, 90 * 16);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(t.you);
        p.drawEllipse(ctr, c.u(9), c.u(9));
        p.restore();
        Font(p, c, 24);
        Text(p, QRectF(card.left(), card.top() + card.height() * 0.46, card.width(), c.u(36)), Qt::AlignCenter, "Incoming call", t.text);
        Font(p, c, 13);
        Text(p, QRectF(card.left() + c.u(28), card.top() + card.height() * 0.46 + c.u(38), card.width() - c.u(56), c.u(22)), Qt::AlignCenter,
             "Someone is calling your Xtransceiver.", t.textDim);
        Button(p, c, B[0], t, "Answer", true, true, false, 20, CallGreen);
        if (keep) { lastCanvas = c; keptRows.clear(); keptButtons = B; }
    }
    void drawFace(QPainter& p, const Canvas& c, MenuHost& host, const QRectF& box, const Who& w, bool big)
    {
        // a portrait from assets/portraits (the lead's own pictures: only some people have one),
        // else a round badge with the first letter
        auto it = faces.find(w.portrait);
        if (it == faces.end())
            it = faces.emplace(w.portrait, QImage(QString::fromStdString(host.dataDir() + "/../assets/portraits/" + w.portrait + ".png"))).first;
        const QImage& img = it->second;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath round;
        if (big) round.addRoundedRect(box, c.u(12), c.u(12)); else round.addEllipse(box);
        if (!img.isNull())
        {
            // the top of the picture (head and shoulders), cropped square
            const int side = std::min(img.width(), img.height());
            const QRect src((img.width() - side) / 2, 0, side, side);
            p.setClipPath(round);
            p.fillPath(round, host.theme().surfaceBand);
            p.drawImage(box, img, src);
            p.setClipping(false);
        }
        else
        {
            p.fillPath(round, host.theme().surfaceBand);
            QFont f = p.font();
            SetGameFont(f, std::max(1, int(box.height() * 0.5)));
            p.setFont(f);
            Text(p, box, Qt::AlignCenter, QString(w.name).left(1), host.theme().youLight);
        }
        p.setPen(QPen(host.theme().frame, std::max<qreal>(1, c.u(2))));
        p.setBrush(Qt::NoBrush);
        p.drawPath(round);
        p.restore();
    }
    QString hint() const
    {
        if (!message.isEmpty()) return message;
        const int n = int(contacts.size());
        if (padShown && zone == 1 && button == 1) return "The game's own Xtransceiver list.";
        if (padShown && zone == 1 && button == 2) return "Back.";
        if (n == 0) return "Nobody to call yet.";
        return QString("Call %1? Calls play the game's own call scene.").arg(who(contacts[std::clamp(focus, 0, n - 1)]).name);
    }
    void press(MenuHost& host, int i)
    {
        const int n = int(contacts.size());
        if (i == 0)
        {
            if (n == 0) return;
            // the call scene is the game's: faces and talk on the top screen, and what you can say
            // ("I'd like to talk." / ... / "Good-bye.") as buttons on the touch screen: shown
            host.showGameScreen();
            host.answer(CmdGadgetCall, u32(contacts[std::clamp(focus, 0, n - 1)]));
        }
        else if (i == 1) { host.showGameScreen(); host.answer(CmdGadgetGame); }
        else host.answer(CmdGadgetBack);
    }

    int part = 1, runs = 0, scene = 0, focus = 0, zone = 0, button = 0, ticks = 0;
    bool rosa = false, padShown = false, changed = false, onCall = false;
    std::vector<int> contacts;
    QString message;
    std::map<std::string, QImage> faces;   // GUI thread
    Canvas lastCanvas = MakeCanvas(1024, 576, false);
    std::vector<QRectF> keptRows, keptButtons;
};
}  // namespace

DUO_MENU_SCREEN(ScreenXtransceiver, "xtransceiver", MenuXtransceiver);
