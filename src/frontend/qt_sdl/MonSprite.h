/*
    Duotone: a Pokemon's battle sprite as the new look's pages show it (GPL-3.0, same as melonDS): its idle loop
    from the ROM (PokeSprite.h), or its icon while there is no ROM to read. One Pokemon at a time.
*/
#ifndef MONSPRITE_H
#define MONSPRITE_H

#include <tuple>

#include <QDateTime>

#include "GameData.h"
#include "MonShapes.h"
#include "PokeSprite.h"

class MonSprite
{
public:
    MonFigure now(const melonDS::u8* rom, melonDS::u32 len, const DuoMon& mon)
    {
        const Which which{rom, mon.species, mon.form, mon.gender == 1, mon.shiny != 0};
        if (which != shown)
        {
            shown = which;
            if (rom && !sprites.hasRom()) GameData::SpriteForms(sprites);
            sprites.setRom(rom, len);
            PokeSprite::Anim back;
            read = rom && sprites.render(mon.species, mon.form, mon.gender == 1, mon.shiny, false, front, back) && front.ok && !front.frames.empty();
        }
        if (!read) return MonFigure::Of(GameData::MonIcon(mon.species));
        const int frame = front.frameAt(QDateTime::currentMSecsSinceEpoch() * 60 / 1000);
        return {front.frames[std::clamp(frame, 0, int(front.frames.size()) - 1)], front.box.topLeft(), front.box};
    }
    // The ROM goes: nothing of it is read again
    void clear() { *this = MonSprite(); }

private:
    using Which = std::tuple<const melonDS::u8*, int, int, bool, bool>;
    PokeSprite sprites;
    PokeSprite::Anim front;
    Which shown{};
    bool read = false;
};

#endif
