/*
    Duotone: the app's side of the game data reader (GPL-3.0, same as melonDS). GameData.h says
    what is here; Duotone's docs/GAME_DATA_READER.md the rest.
*/
#include "GameData.h"

#include <cstring>
#include <map>
#include <mutex>
#include <vector>

#include "NDS.h"

using namespace melonDS;

namespace
{
const u32 MainRam = 0x02000000, MainRamSize = 0x400000;

// The reader's read function: `user` is the NDS; only main RAM is readable.
int ReadRam(void* user, uint32_t addr, uint8_t* out, uint32_t len)
{
    const auto* nds = static_cast<const NDS*>(user);
    if (!nds || addr < MainRam || len > MainRamSize || addr - MainRam > MainRamSize - len) return 0;
    std::memcpy(out, nds->MainRAM + ((addr - MainRam) & nds->MainRAMMask), len);
    return 1;
}

// The one icon cache: pictures by folder and number, emptied when the reader's generation moves
// on (new tables or a changed icon folder). Screens draw from the GUI thread, but a screen's
// emulator-thread code may ask too: one lock.
struct Icons
{
    std::mutex lock;
    std::string dir;
    uint32_t generation = 0;
    std::map<std::pair<int, int>, QImage> pictures;   // (folder, number)
};
Icons& Cache()
{
    static Icons icons;
    return icons;
}

enum Folder { MonFolder, ItemFolder, TypeFolder };

QImage Picture(Folder folder, int id)
{
    Icons& c = Cache();
    std::lock_guard<std::mutex> hold(c.lock);
    const uint32_t now = duo_data_generation();
    if (now != c.generation) { c.pictures.clear(); c.generation = now; }
    auto it = c.pictures.find({folder, id});
    if (it != c.pictures.end()) return it->second;
    static const char* names[] = {"/icons/%1.png", "/item_icons/%1.png", "/type_icons/type_%1.png"};
    QImage img(QString::fromStdString(c.dir) + QString(names[folder]).arg(id));
    if (folder == MonFolder && img.width() >= 32 && img.height() >= 64) img = img.copy(0, 0, 32, 32);
    c.pictures.emplace(std::make_pair(int(folder), id), img);
    return img;
}
}  // namespace

namespace GameData
{
DuoGameMemory Memory(NDS* nds) { return DuoGameMemory{nds, ReadRam}; }

void Open(const std::string& dir)
{
    if (dir.empty()) return;
    {
        Icons& c = Cache();
        std::lock_guard<std::mutex> hold(c.lock);
        if (c.dir == dir) return;
        c.dir = dir;
        c.pictures.clear();
    }
    duo_data_open(dir.c_str());
}

QString Text(int kind, int id)
{
    char small[128];
    const size_t n = duo_data_text(kind, id, small, sizeof small);
    if (n < sizeof small) return QString::fromUtf8(small, int(n));
    std::vector<char> big(n + 1);
    duo_data_text(kind, id, big.data(), big.size());
    return QString::fromUtf8(big.data(), int(n));
}

QString Name(const u16* units, int max)
{
    QString s;
    for (int i = 0; i < max && units[i] && units[i] != 0xFFFF; i++)
    {
        const u16 c = units[i];
        if (c == 0x246D) s += QChar(0x2642);        // the game's own male sign
        else if (c == 0x246E) s += QChar(0x2640);   // and female
        else if (c >= 0x20 && !(c >= 0xE000 && c < 0xF900)) s += QChar(c);
    }
    return s;
}

QImage MonIcon(int species) { return Picture(MonFolder, species); }
QImage ItemIcon(int item) { return Picture(ItemFolder, item); }
QImage TypeIcon(int type) { return Picture(TypeFolder, type); }
}  // namespace GameData
