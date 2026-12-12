/*
    Duotone: the Pocket Dimension's load card (GPL-3.0, same as melonDS). docs/POCKET_DIMENSION.md
    "Built: the Store's warnings", docs/MENUS.md "The Pocket Dimension's warnings".

    When the store had something to say as the save loaded (a backup loaded, a copy kept aside, a
    newer Duotone's file, ...: PocketWarnings::LoadCard), one card in the middle of the map once the
    player stands free on it, before they can move: "Your Pocket Dimension", a short paragraph per
    notice, where the kept copies are, and OK. It takes every DS button and tap meanwhile (A, B, X
    or Start = OK; a tap on OK; Enter, Space or Escape), so the player can't walk off first.
    Also shown when the notices change later (a new game's first save in a used slot keeps the
    slot's old files aside): it waits for the next free moment on the map.

    An App screen (AppScreen.h) in the shell's list just behind the Menus (a Menu over the map
    hides it and keeps the buttons; it shows again once the player is back on the map), reading
    the instance's PocketWarnings in frame() (AppShell::frameAtEnd). OK on the GUI thread (a tap,
    a key) is noted and handed to PocketWarnings at the next frame(), on the emulator thread.

    Threads: frame() / buttons() on the emulator thread, the rest on the GUI thread, all with the
    shell's mutex held.
*/
#ifndef POCKETCARD_H
#define POCKETCARD_H

#include <QRect>
#include <QStringList>

#include "AppScreen.h"

class PocketCard : public AppScreen
{
public:
    explicit PocketCard(AppShellHost& host) : host(host) {}
    const char* name() const override { return "pocket_card"; }

    void frame(const AppFrame& f) override;
    bool buttons(const AppFrame& f, melonDS::u32& mask, const AppButtons& b) override;

    // up while a card waits and the player stands free on the map (no event, no season card,
    // stat training or name screen)
    bool visible() const override;
    bool takesEveryTap() const override { return true; }
    melonDS::u32 version() const override { return ver; }

    void beginPaint(const AppView&) override { hits = {}; }
    void saveHits() override { savedHits = hits; }
    void restoreHits() override { hits = savedHits; }
    void paint(QPainter& p, const AppView& v) override;
    bool press(QPoint at) override;   // a tap on OK says OK; any other tap is taken (nothing behind)
    bool key(int qtKey, const QString& text) override;

    // control port: state.pocket_card {shown, title, lines, kept, ok}; act {"act": "ok"}
    QJsonObject state() const override;
    QString act(const QJsonObject& args) override;

private:
    void ok();
    AppShellHost& host;
    bool waiting = false;          // a card is waiting (its words below)
    melonDS::u32 seq = 0;          // which card (PocketWarnings::LoadCard::seq)
    melonDS::u32 okSeq = 0;        // the card the player said OK to (handed over at the next frame())
    melonDS::u32 okHanded = 0;     // the last okSeq handed over
    int shownNotices = 0, shownKept = 0;   // what the card shows (its notices, its kept copies)
    melonDS::u32 shownGeneration = 0;      // ... of which PocketWarnings::LoadCard::generation
    int okNotices = 0, okKept = 0;         // what it showed when the player said OK
    melonDS::u32 okGeneration = 0;
    QString title, kept;
    QStringList lines;
    melonDS::u32 ver = 0;
    struct Hits { QRect ok, card; } hits, savedHits;
};

#endif
