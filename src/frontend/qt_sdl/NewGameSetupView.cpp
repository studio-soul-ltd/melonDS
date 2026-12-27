/*
    Duotone: the new-game setup page and its picker in the new look: what they show (GPL-3.0, same as
    melonDS). NewGameSetup.h. The drawing is NewGameSetupLook.cpp's and CharacterPickerLook.cpp's; here
    their views are filled.
*/
#include "NewGameSetup.h"

#include <QDir>

#include "AppScreen.h"
#include "CharacterPickerLook.h"
#include "GameData.h"
#include "IRONNEWG_reader.h"
#include "KyuremView.h"
#include "NDS.h"
#include "NewGameSetupLook.h"
#include "NewGameWords.h"
#include "PanelStyle.h"
#include "PokeSprite.h"
#include "TouchControls.h"
#include "UiLook.h"

using namespace melonDS;
using namespace NewGameWords;
using namespace NewGamePage;
using namespace IronMailbox::Newg;

const RomArt* NewGameSetup::look() const
{
    return UiLook::For(phase == Picking ? UiLook::Screen::Picker : UiLook::Screen::NewGame, PhoneLayout());
}

void NewGameSetup::readArt(NDS* nds)
{
    if (phase != Picking || !art) return;
    auto* cart = nds->NDSCartSlot.GetCart();
    if (!cart || cart->GetROM() == playersFrom) return;
    playersFrom = cart->GetROM();
    PokeSprite rom;
    rom.setRom(cart->GetROM(), cart->GetROMLength());
    players = PlayerArt::Read(rom);
    ver++;
}

u32 NewGameSetup::runnerStep() const
{
    return phase == Picking && art ? u32(host.clock().nowMs() / PlayerArt::StepMs) : 0;
}

QString NewGameSetup::cursorName() const
{
    if (!padShown || startPressed) return QString();
    const char* key = area == AreaPresets ? PresetText[preset].key : area == AreaRows ? ::Features[row].key : area == AreaPocket ? "pocket"
                    : area == AreaStart ? "start" : modeRow == 0 ? ModeText[mode].key : modeRow == 1 ? Starters[starter].key : Partners[partner].key;
    return Named(key);
}

NewGameView NewGameSetup::view() const
{
    auto curly = [](const char* words) { return QString::fromUtf8(words).replace('\'', QChar(0x2019)); };   // (as the game writes it)
    NewGameView v;
    for (int i = 0; i < Presets; i++) v.presets.push_back({Named(PresetText[i].key), PresetText[i].name, LookPresetLines[i]});
    v.preset = preset;
    for (int i = 0; i < Modes; i++) v.starts.push_back({Named(ModeText[i].key), LookModeNames[i], QString()});
    v.start = mode;
    if (mode == ModeVeteran)
    {
        v.picksLine = LookModeLines[mode];
        auto row = [&](const char* heading, const Pick (&mons)[3], const int (&species)[3], int picked) {
            NewGameView::Picks picks{heading, {}, picked};
            for (int i = 0; i < 3; i++) picks.mons.push_back({Named(mons[i].key), mons[i].name, GameData::MonIconSheet(species[i])});
            v.picks.push_back(picks);
        };
        row("YOUR FIRST POKÉMON", Starters, StarterSpecies, starter);
        row("BIANCA’S PARTNER", Partners, PartnerSpecies, partner);
    }
    else
    {
        v.startTitle = ModeText[mode].name;
        v.startLines = QString(LookModeLines[mode]).split('\n');
    }
    v.summary = Describe(bits());
    for (int i = 0; i < Features; i++)
    {
        const bool on = !(bits() & (1 << i));
        v.rules.push_back({Named(::Features[i].key), ::Features[i].name, curly(!on ? ::Features[i].off : i == 0 ? LookAffixesOn : ::Features[i].on), on, preset == PresetCustom});
    }
    if (pocketOffered)
        v.rules.push_back({Named("pocket"), PocketName, pocket ? QString("Unfinished. ") + PocketLine : curly(PocketNote), pocket, true, true});
    v.cursor = cursorName();
    for (int i = NewGameLook::Seen; i < int(v.rules.size()); i++) if (v.rules[i].name == v.cursor) v.first = i - NewGameLook::Seen + 1;
    v.starting = startPressed;
    return v;
}

// What the controller's buttons do where it is
UiPrompts NewGameSetup::prompts() const
{
    using namespace UiButton;
    auto hint = [this](int action) { return host.controlHint(action); };
    if (phase == Picking) return UiPrompts(hint, {{{Left, Right}, "CHOOSE"}, {{A}, "BEGIN"}});
    const UiPrompt begin{{Start}, "BEGIN"}, back{{B}, "BACK"};
    if (area == AreaPresets) return UiPrompts(hint, {{{A}, "CHOOSE"}, {{Right}, "RULES"}, begin});
    if (area == AreaMode) return UiPrompts(hint, {{{Left, Right}, "PICK"}, {{Up, Down}, "ROW"}, begin});
    if (area == AreaStart) return UiPrompts(hint, {{{A}, "BEGIN"}, back});
    return UiPrompts(hint, {{{A}, "ON OR OFF"}, back, begin});
}

void NewGameSetup::paintLook(QPainter& p, int winW, int winH, bool keep)
{
    if (!logoTried)
    {
        logoTried = true;
        const QDir dir(QString::fromStdString(host.dataDir() + "/../assets/logos"));
        for (const QString& f : PanelStyle::LogoFiles(dir))
            if (logo.load(dir.filePath(f))) break;
    }
    const bool phone = PhoneLayout(), rosa = phase == Picking && picker.choice() == GenderGirl;
    const QRectF window(0, 0, winW, winH);
    UiPage page(p, phone ? TouchControls::ContentArea(winW, winH, 0) : window, *art, rosa, targets, keep);
    const BeforeGame::Behind behind{Kyurem::Still(), window};
    BeforeGame::Around(p, page, behind);
    if (phase == Picking)
    {
        PickerView v;
        v.step = int(runnerStep() % 4);
        v.art = &players;
        v.behind = behind;
        v.logo = logo;
        picker.paintLook(page, v, prompts());
        return;
    }
    NewGameView v = view();
    v.behind = behind;
    v.logo = logo;
    NewGameLook::Paint(page, v, prompts());
}
