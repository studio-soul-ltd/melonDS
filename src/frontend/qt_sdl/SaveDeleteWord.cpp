#include "SaveDeleteWord.h"

#include <algorithm>

#include "GameData.h"
#include "NameSigns.h"

DeleteWord DeleteWord::For(const QString& name)
{
    constexpr QChar TextStyle(0xFE0E);   // (after a picture, so that it isn't drawn as an emoji: GameData::Glyph)
    QString codes;
    for (QChar c : name)
        if (c != TextStyle) codes += QChar(GameData::GlyphCode(c.unicode()));
    codes = codes.trimmed();
    const bool can = !codes.isEmpty() && std::all_of(codes.begin(), codes.end(), [](QChar c) { return NameSigns::Has(c.unicode()); });
    return {can ? codes : QString("DELETE"), can, {}};
}

void DeleteWord::type(QChar sign)
{
    const QChar code = isName ? QChar(GameData::GlyphCode(sign.unicode())) : sign.toUpper();
    if (typed.size() < word.size() && (!isName || NameSigns::Has(code.unicode()))) typed += code;
}
