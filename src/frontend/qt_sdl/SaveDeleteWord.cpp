#include "SaveDeleteWord.h"

#include <algorithm>
#include <string_view>

#include "GameData.h"
#include "NameSigns.h"

// A sign every computer's keyboard types with one key, or Shift and one. Not ' " ^ ` ~: on many they only put an accent
// on the next letter
static bool OnEveryKeyboard(char16_t code)
{
    constexpr std::u16string_view Accents = u"'\"^`~";
    return code >= ' ' && code < 0x7F && Accents.find(code) == Accents.npos;
}

DeleteWord DeleteWord::For(const QString& name, Keys keys)
{
    constexpr QChar TextStyle(0xFE0E);   // (after a picture, so that it isn't drawn as an emoji: GameData::Glyph)
    QString codes;
    for (QChar c : name)
        if (c != TextStyle) codes += QChar(GameData::GlyphCode(c.unicode()));
    codes = codes.trimmed();
    const bool can = !codes.isEmpty() && std::all_of(codes.begin(), codes.end(), [keys](QChar c) {
        return NameSigns::Has(c.unicode()) && (keys == Keys::Ours || OnEveryKeyboard(c.unicode()));
    });
    return {can ? codes : QString("DELETE"), can, {}};
}

void DeleteWord::type(QChar sign)
{
    const QChar code = isName ? QChar(GameData::GlyphCode(sign.unicode())) : sign.toUpper();
    if (typed.size() < word.size() && (!isName || NameSigns::Has(code.unicode()))) typed += code;
}
