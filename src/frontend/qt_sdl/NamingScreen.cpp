#include "NamingScreen.h"

#include <algorithm>

#include "GameData.h"
#include "NDS.h"
#include "NDSCart.h"
#include "PlayerArt.h"
#include "PokeSprite.h"
#include "TouchControls.h"
#include "UiLook.h"
#include "UiPrompts.h"

using namespace melonDS;

namespace { constexpr QPoint IconFoot{140, 168}; }     // the approved picture's: a Pokemon's icon, a little further left

// ---- once a frame ----------------------------------------------------------------------------------

void NamingScreen::frame(const AppFrame& f)
{
    const TextUI::NamingShown now = text.namingShown();
    // (in a battle the caught screen has it)
    if (!now.up || f.game.inBattle || f.game.battleLoaded)
    {
        if (gone <= Gap) gone++;
        return;   // (its look stays: it still fades out)
    }
    const bool fresh = gone > Gap;
    gone = 0;
    const RomArt* const was = art;
    art = UiLook::For(UiLook::Screen::Naming, TouchControls::PhoneLayout());
    if (fresh || art != was)
    {
        if (art) text.setNamingPainter([this](QPainter& p, int w, int h, const TextUI::NamingShown& n) { paint(p, w, h, n); });
        else text.setNamingPainter(nullptr);
        if (art) begin(f, now);
        host.redraw();
    }
    // (the same name with keys left isn't the answer: a letter typed and taken back at once is still to come)
    if (sent.frames < Unheard) sent.frames = now.name == sent.name && !now.keysLeft ? Unheard : sent.frames + 1;
    sheetUp();
}

void NamingScreen::begin(const AppFrame& f, const TextUI::NamingShown& now)
{
    sent = {};
    closedFor = Again;
    // (a new game's player isn't in a save yet: the choice just made)
    rosa = now.species || now.gender < 0 ? f.game.rosa : now.gender == 1;
    who = now.species ? GameData::MonIcon(now.species) : QImage();
    auto* cart = f.nds ? f.nds->NDSCartSlot.GetCart() : nullptr;
    if (!now.species && cart)
    {
        PokeSprite rom;
        rom.setRom(cart->GetROM(), cart->GetROMLength());
        who = PlayerArt::Stands(rom, now.rival ? PlayerArt::Hugh : rosa ? PlayerArt::Rosa : PlayerArt::Nate);
    }
    page.begin(field(), host.padInUse());
}

// A phone's keyboard: up as long as the name isn't given
void NamingScreen::sheetUp()
{
    slides = art && TouchControls::PhoneLayout();
    UiKeySheet& sheet = host.keySheet();
    if (!slides) return;   // (one that is up goes by itself: `art` is what it asks)
    if (sheet.isOpen()) closedFor = 0;
    else if (closedFor++ >= Again) sheet.open(*art, [this] { return art && gone <= Gap; }, field());
}

// ---- what is typed ---------------------------------------------------------------------------------

// A tap on the game's own keyboard takes some frames to be a letter of the name
QString NamingScreen::typed() { return sent.frames < Unheard ? sent.name : text.namingShown().name; }
void NamingScreen::send(const QString& after) { sent = {after, 0}; }

UiNamePage::Field NamingScreen::field()
{
    UiNamePage::Field f;
    f.text = [this] { return typed(); };
    f.type = [this](const QString& s) { send(typed() + s); text.typeKey(s, 0); };
    f.erase = [this] { send(typed().chopped(std::min<int>(1, typed().size()))); text.typeKey(QString(), Qt::Key_Backspace); };
    f.done = [this] { text.typeKey(QString(), Qt::Key_Return); };
    f.letters = UiKeySheet::Letters::Name;
    f.most = text.namingShown().most;
    f.stays = true;
    f.over = UiRoom::Phone(QRectF(), UiPage::Low);   // (the page's rows; the sheet works out where, for each paint)
    f.rosa = rosa;
    return f;
}

// ---- input ----------------------------------------------------------------------------------------

void NamingScreen::press(QPoint at) { if (page.press(at)) host.redraw(); }
void NamingScreen::drag(QPoint at) { if (page.drag(at)) host.redraw(); }
void NamingScreen::release(QPoint at, bool lost) { if (page.release(at, lost, field())) host.redraw(); }

bool NamingScreen::key(int qtKey, const QString& typed)
{
    if (!page.key(qtKey, typed, field())) return false;
    host.redraw();
    return true;
}

// None of them is the game's, whose own keyboard would move. (A phone's controller types on the sheet, which has them
// first; here only what is pressed while the game takes the name)
void NamingScreen::buttons(u32& mask, const AppButtons& b)
{
    using namespace DsButton;
    mask |= A | B | Start | Up | Down | Left | Right | L | R | Y;
    if (!slides && page.buttons(b, field())) host.redraw();
}

// ---- its picture ----------------------------------------------------------------------------------

void NamingScreen::paint(QPainter& p, int winW, int winH, const TextUI::NamingShown& now)
{
    if (!art) return;
    const QRectF window(0, 0, winW, winH);
    // (with the sheet there is nothing on it to tap)
    const UiRoom room = view.phone ? TouchControls::PageRoom(winW, winH, UiPage::Low) : UiRoom(window);
    UiPage ui = slides ? UiPage(p, room, *art, rosa) : UiPage(p, room, *art, rosa, page.targets, view.keeps());
    UiNamePage::Field asks;   // (what the page draws by: none of it calls TextUI)
    asks.done = [] {};
    asks.letters = UiKeySheet::Letters::Name;
    asks.most = now.most;
    asks.rosa = rosa;
    const bool pad = !view.phone && host.padInUse();
    std::vector<UiPrompt> says = {{{UiButton::B}, "DELETE"}, {{UiButton::Start}, "OK"}};
    if (pad)
    {
        says.insert(says.begin(), {{UiButton::A}, "TYPE"});
        says.insert(says.end() - 1, {{UiButton::R}, page.onSigns() ? "LETTERS" : "SIGNS"});
        if (!page.onSigns()) says.insert(says.begin() + 2, {{UiButton::L}, "SHIFT"});
    }
    const UiPrompts tips([&](int action) {
        if (pad) return host.controlHint(action);
        KeyBindings::Hint h;   // (a computer's keys type here: what isn't a letter on them, whatever they are in the game)
        if (!view.phone) h.name = action == UiButton::Start ? "Enter" : action == UiButton::B ? "Backspace" : "";
        return h;
    }, says);
    page.paint(ui, window, {now.question, who, now.name, !slides, now.species ? IconFoot : UiNamePage::View::Foot}, asks, tips);
}

QJsonObject NamingScreen::state() const
{
    QJsonObject o = page.state();
    o["look"] = art ? "new" : "today";
    o["on"] = on();
    o["fades"] = text.sceneFades();   // (the white it comes out of)
    o["sheet"] = slides;
    o["who"] = !who.isNull();
    o["rosa"] = rosa;
    return o;
}
