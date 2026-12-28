#include "MenuBagArt.h"

#include <utility>
#include <vector>

// Generated placeholders, ours: a human artist's pictures replace them (Duotone docs/legal/generated_art.md)
namespace BagArtColours
{
// A sign for each colour, and rows of them; '.' is empty
using Tones = std::vector<std::pair<char, QRgb>>;
struct Drawing { Tones tones; std::vector<const char*> rows; };

const Drawing Stone = {
    {{'#', 0xFF292931}, {'a', 0xFF9A9AA6}, {'b', 0xFFD2D2DC}, {'c', 0xFF6A6A78}},
    {"..........#...........",
     "........##a###........",
     "......##aabaaa###.....",
     "....##aabbbbbaaaa#....",
     "...#aabbbbbbbbbbaa#...",
     "...#bbbbbbbbbbbaaa#...",
     "..#aabbbbbbbbaaaaaa#..",
     "..#aabbbbbbbaaaaaaa#..",
     ".#aaaabbbaaaaaaaaaaa#.",
     ".#aaaabaaaaaaaaaaaaa#.",
     "#aaaaaaaaaaaaaaaaaaac#",
     "#aaaaaaaaaaaaaacccccc#",
     "#aaaaaaaaaaaaacccccc#.",
     ".#aaaaaaaaaaaccccccc#.",
     ".#aaaaaaaaaacccccccc#.",
     "..#aaaaaaaacccccccc#..",
     "..#aaaaaaaccccccccc#..",
     "...##aaacccccccc###...",
     ".....##cccccc###......",
     ".......######........."}};
const Drawing IronOre = {
    {{'#', 0xFF292931}, {'a', 0xFF80747C}, {'b', 0xFFACA0A8}, {'c', 0xFFFFF0D0}, {'d', 0xFFE08848}, {'e', 0xFF584C58}, {'f', 0xFFC06830}},
    {"..........#...........",
     "........##a###........",
     "......##aabaaa###.....",
     "....##aabbbbbaaaa#....",
     "...#aabbbbbbbbbbaa#...",
     "...#bbbbbbbbbbbaaa#...",
     "..#aabbbbbbbcdaaaaa#..",
     "..#aabbbbbbbddaaaaa#..",
     ".#aaaabbbaaaaaaaaaaa#.",
     ".#aaaabaaaaaaaaaaaaa#.",
     "#aaaaacdaaaaaaaaaaaae#",
     "#aaaaaddaaaaaaaeeeeee#",
     "#aaaaaaaaaaaaaeecdee#.",
     ".#aaaaaaaaacfeeeddee#.",
     ".#aaaaaaaaaffeeeeeee#.",
     "..#aaaaaaaaeeeeeeee#..",
     "..#aaaaaaaeeeeeeeee#..",
     "...##aaaeeeeeeee###...",
     ".....##eeeeee###......",
     ".......######........."}};
const Drawing RiftCrystal = {
    {{'#', 0xFF292931}, {'a', 0xFFD0A8FF}, {'b', 0xFFA06AE0}, {'c', 0xFFFFFFFF}, {'d', 0xFF6A38B0}, {'e', 0xFF8048C8}},
    {"...........#............",
     "..........#a#...........",
     ".........#aab#..........",
     "........#aaabb#.........",
     "........#aaabb#.........",
     ".......#aaaabbb#........",
     "......#aacaabbbb#.......",
     ".....#aaacaabbbbb#......",
     ".....#aaacaabbbbb##.....",
     "....##aaacaabbbbb#d#....",
     "...#e#aaacaabbbbbddd#...",
     "..#eee#aacaabbbb#dddd#..",
     "..#eee#aacaabbbbdddddd#.",
     ".#eeeeeaaaaabbbbddddddd#",
     "#eeeeeeeaaaabbbbddddddd#",
     "#eeeeeeeaaaabbbbdddddd#.",
     ".#eeeeeeaaaabbbbdddddd#.",
     ".#eeeeeeaaaabbbddddddd#.",
     ".#eeeeeeaaaabbbddddddd#.",
     "..#eeeeeaaaabbbdddddd#..",
     "..#eeeeeaaaabbbdddddd#..",
     "...##################..."}};
const Drawing Wood = {
    {{'#', 0xFF292931}, {'a', 0xFFC89058}, {'b', 0xFFF0CC90}, {'c', 0xFFA06A38}, {'d', 0xFFB88850}, {'e', 0xFF704420}},
    {".......###########......",
     "......#abbbaaaaaaa#.....",
     "......#bbbbbcccccc#.....",
     ".....#bbbdbbbccccc#.....",
     ".....#bbdbdbbccccc#.....",
     ".....#bbdbdbbccccc#.....",
     ".....#bbbdbbbccccc#.....",
     "......#bbbbbeeeeee#.....",
     "..#####cbbbccccccc#####.",
     ".#abbbaaaaaaabbbaaaaaaa#",
     ".#bbbbbcccccbbbbbcccccc#",
     "#bbbdbbbcccbbbdbbbccccc#",
     "#bbdbdbbcccbbdbdbbccccc#",
     "#bbdbdbbcccbbdbdbbccccc#",
     "#bbbdbbbcccbbbdbbbccccc#",
     ".#bbbbbeeeeebbbbbeeeeee#",
     ".#cbbbcccccccbbbccccccc#",
     "..#####################."}};
const Drawing Planks = {
    {{'#', 0xFF292931}, {'a', 0xFFF0CC90}, {'b', 0xFF8A5A2C}, {'c', 0xFFC89058}},
    {".........################.",
     "........#aaaaaaaaaaaaaaab#",
     "......##aaaaaaaaaaaaaaabb#",
     ".....#aaaaaaaaaaaaaaabbbb#",
     "....#cccccccccccccccbbbb#.",
     "....#cccccccccccccccbb##..",
     "....#cccccccccccccccb##...",
     ".....##aaaaaaaaaaaaaaab#..",
     "....##aaaaaaaaaaaaaaabb#..",
     "...#aaaaaaaaaaaaaaabbbb#..",
     "..#cccccccccccccccbbbb#...",
     "..#cccccccccccccccbb##....",
     "..#cccccccccccccccb##.....",
     "...##aaaaaaaaaaaaaaab#....",
     "..##aaaaaaaaaaaaaaabb#....",
     ".#aaaaaaaaaaaaaaabbbb#....",
     "#cccccccccccccccbbbb#.....",
     "#cccccccccccccccbb##......",
     "#cccccccccccccccb#........",
     ".################........."}};
const Drawing Bricks = {
    {{'#', 0xFF292931}, {'a', 0xFFF08860}, {'b', 0xFF803020}, {'c', 0xFFC85838}},
    {"......##########.......",
     ".....#aaaaaaaaab#......",
     ".....#aaaaaaaaab#......",
     ".....#cccccccccb#......",
     ".....#cccccccccb#......",
     ".....#cccccccccb#......",
     ".....#cccccccccb#......",
     ".#####bbbbbbbbbb######.",
     "#aaaaaaaaab#aaaaaaaaab#",
     "#aaaaaaaaab#aaaaaaaaab#",
     "#cccccccccb#cccccccccb#",
     "#cccccccccb#cccccccccb#",
     "#cccccccccb#cccccccccb#",
     "#cccccccccb#cccccccccb#",
     "#bbbbbbbbbb#bbbbbbbbbb#",
     ".##########.##########."}};
const Drawing Clay = {
    {{'#', 0xFF292931}, {'a', 0xFFC8A090}, {'b', 0xFFE8C8B8}, {'c', 0xFFA88070}, {'d', 0xFF785448}},
    {".........#####..........",
     "........#aaaaa#.........",
     ".......#bbbbaaa#........",
     "......#bbbbbbaaa#.......",
     ".....#abbbbbbaaaa#......",
     "....#aabbbbbbaaaaa#.....",
     "....#aaabbbbaaaaaa#.....",
     "....#aaaaaaaaaaaaa#.....",
     "....#aaaaaaaaaaaaac#....",
     "..##caaaaaaaaaaaaacc##..",
     ".#ccccaaaaaaaccccccccc#.",
     ".#cccccaaacccaaacccccc#.",
     "#cccccccaaaaaaacccccccc#",
     "#ccccccccaaaaaccccccccc#",
     "#cccccccccccccccccccccc#",
     ".#ccccccccccccccccccdc#.",
     ".#ccdccccccccccccccdcc#.",
     "..##cdddccccccccdddc##..",
     "....#cccddddddddccc#....",
     ".....###cccccccc###.....",
     "........########........"}};
const Drawing RedApricorn = {
    {{'#', 0xFF292931}, {'a', 0xFF80562C}, {'b', 0xFF58A040}, {'c', 0xFF90D070}, {'d', 0xFFE04848}, {'e', 0xFFFFA8A0}, {'f', 0xFFA02830}},
    {"..........#...........",
     ".........#a#..........",
     ".........#a#..........",
     ".........#a#..........",
     "........#bcb##........",
     "......##bcabbb#.......",
     ".....#bbcbbbbbb##.....",
     "....#bbcbbbbbbbbb#....",
     "...#ddbbbbbbbbbbdd#...",
     "..#dddbbbdddbbbdddd#..",
     ".#dddeebdddddbdddddd#.",
     ".#dddeeedddddddddddd#.",
     "#ddddeeeddddddddddddd#",
     "#ddddeddddddddddddddd#",
     "#dddddddddddddddddddd#",
     "#dddddddddddddddddddd#",
     "#dddddddddddddddddddf#",
     "#dddddddddddddddddfff#",
     ".#dddddddddddddddfff#.",
     ".#ddddddddddddddffff#.",
     "..#fffffddddddfffff#..",
     "...#ffffffffffffff#...",
     "....##ffffffffff##....",
     "......##ffffff##......",
     "........######........"}};
const Drawing ClayBottle = {
    {{'#', 0xFF292931}, {'a', 0xFFE8A880}, {'b', 0xFFC07850}, {'c', 0xFFF0DCC0}, {'d', 0xFF804428}},
    {".....##########.....",
     "....#aaaaaaaaaa#....",
     "....#aaaaaaaaaa#....",
     "....#aaaaaaaaaa#....",
     ".....#bbbbbbbb#.....",
     ".....#bbbbbbbb#.....",
     ".....#bbbbbbbb#.....",
     ".....#bbbbbbbb#.....",
     "....#bbbbbbbbbb#....",
     "...#baabbbbbbbbb#...",
     "..#baaaabbbbbbbbb#..",
     ".#baaaaaabbbbbbbbb#.",
     ".#baaaaaabbbbbbbbb#.",
     "#bbaaaaaabbbbbbbbbb#",
     "#bccccccccccccccccb#",
     "#bbbaaaabbbbbbbbbdb#",
     "#bbbbaabbbbbbbbbbdb#",
     ".#bbbbbbbbbbbbbbdb#.",
     ".#bbbbbbbbbbbbbbdb#.",
     "..#bbbbbbbbbbbbdb#..",
     "...#bbdbbbbbbddb#...",
     "....#bbddddddbb#....",
     ".....##bbbbbb##.....",
     ".......######......."}};
const Drawing CrateShut = {
    {{'#', 0xFF83CDFF}, {'a', 0xFF004AA4}, {'b', 0xFF52CDFF}, {'c', 0xFF94E6FF}, {'d', 0xFF1083E6}, {'e', 0xFF31BDFF}, {'f', 0xFFDEFFFF}},
    {".......################################.......",
     "......#aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa#......",
     ".....#abccccccccccccccccccccccccccccccba#.....",
     "....#abccccccccccccccccccccccccccccccccba#....",
     "....#abccccccccccccccccccccccccccccccccba#....",
     "...#abccccccccccccccccccccccccccccccccccba#...",
     "...#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#...",
     "..#adddddddddddddddddddddddddddddddddddddda#..",
     ".#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#.",
     ".#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#.",
     "#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#",
     "#acccccccccccccccccccccccccccccccccccccccccca#",
     "#acccccccccccccccccccccccccccccccccccccccccca#",
     "#acbbbbbdeeeeeeeeeeeeeeeeeeeeeeeedbbbcbbbbbda#",
     "#acbbabbdeeeeeeeeeeeeeeeeeeeeeedbbbbbcbbabbda#",
     "#acbbbbbdeeeeeeeeeeeeeeeeeeeeedbbbbbbcbbbbbda#",
     "#acbbbbbdeeeeeeeeeeeeeeeeeeeedbbbbbbbcbbbbbda#",
     "#acbbbbbdeeeeeeeeeeeeeeeeeedbbbbbbbddcbbbbbda#",
     "#acbbbbbdddddddddddddddddddbbbbbbbdddcbbbbbda#",
     "#acbbbbbdeeeeeeeeeeeeeeeedbbbbbbbdeeecbbbbbda#",
     "#acbbbbbdeeeeeeeeeeeeeedbbbbbbbddeeeecbbbbbda#",
     "#acbbbbbdeeeeffffffffedbbbbbbbdeeeeeecbbbbbda#",
     "#acbbbbbdeeeeffffffffdbbbbbbbdeeeeeeecbbbbbda#",
     "#acbbbbbdeeeeffffffffbbbbbbddeeeeeeeecbbbbbda#",
     "#acbbbbbdeeeeffffffffbbbbbdeeeeeeeeeecbbbbbda#",
     "#acbbbbbdeeeeeeeffbbbbbbbdeeeeeeeeeeecbbbbbda#",
     "#acbbbbbddddddddffbbbbbddddddddddddddcbbbbbda#",
     "#acbbbbbdeeeeedbffbbbbdeeeeeeeeeeeeeecbbbbbda#",
     "#acbbbbbdeeeedbbffbbbdeefeeeeeeeeeeeecbbbbbda#",
     "#acbbbbbdeedbbbbffbddeefffeeeeeeeeeeecbbbbbda#",
     "#acbbbbbdedbbbbbffdeeeeefeeeeeeeeeeeecbbbbbda#",
     "#acbbbbbddbbbbbbffeeeeeeeeeeeeeeeeeeecbbbbbda#",
     "#acbbbbbdbbbbbbddeeeeeeeeeeeeeeeeeeeecbbbbbda#",
     "#acbbbbbdbbbbbdeeeeeeeeeeeeeeeeeeeeeecbbbbbda#",
     "#acbbabbdbbbbddddddddddddddddddddddddcbbabbda#",
     "#acbbbbbdbbddeeeeeeeeeeeeeeeeeeeeeeeecbbbbbda#",
     "#acbbbbbdbdeeeeeeeeeeeeeeeeeeeeeeeeeecbbbbbda#",
     "#adddddddddddddddddddddddddddddddddddddddddda#",
     ".#aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa#.",
     "..##########################################.."}};
const Drawing CrateOpen = {
    {{'#', 0xFF9CDEFF}, {'a', 0xFF313952}, {'b', 0xFFD59C52}, {'c', 0xFFF6CD8B}, {'d', 0xFF7B4A20}, {'e', 0xFFC8C8D4}, {'f', 0xFF392018}, {'g', 0xFF8A8A96}, {'h', 0xFFF0CC90}, {'i', 0xFFD0A060}, {'j', 0xFFB47B39}, {'k', 0xFFFFF6E6}},
    {".......################################.......",
     "......#aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa#......",
     ".....#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#.....",
     ".....#abccccccccccccccccccccccccccccccba#.....",
     "....#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#....",
     "....#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#....",
     "....#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#....",
     "....#adddddddddddddddddddddddddddddddddda#....",
     "...#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#...",
     "...#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#...",
     "...#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#...",
     "..#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#..",
     "..#abbbbbbbbbbbbbbbeeeeeeeeebbbbbbbbbbbbbba#..",
     ".#affddddddddddddddgggggggggdddddddddddddffa#.",
     ".#affffffhhhhhhhhhhgggggggggfffffffffffffffa#.",
     ".#affffffiiiiiiiiiiggggggggghhhhhhhhhffffffa#.",
     ".#affffffiiiiiiiiiigggggggggiiiiiiiiiffffffa#.",
     ".#affffffiiiiiiiiiigggggggggiiiiiiiiiffffffa#.",
     "#acccccccccccccccccccccccccccccccccccccccccca#",
     "#acccccccccccccccccccccccccccccccccccccccccca#",
     "#acbbbbbdjjjjjjjjjjjjjjjjjjjjjjjjdbbbcbbbbbda#",
     "#acbbabbdjjjjjjjjjjjjjjjjjjjjjjdbbbbbcbbabbda#",
     "#acbbbbbdjjjjjjjjjjjjjjjjjjjjjdbbbbbbcbbbbbda#",
     "#acbbbbbdjjjjjjjjjjjjjjjjjjjjdbbbbbbbcbbbbbda#",
     "#acbbbbbdjjjjjjjjjjjjjjjjjjdbbbbbbbddcbbbbbda#",
     "#acbbbbbdddddddddddddddddddbbbbbbbdddcbbbbbda#",
     "#acbbbbbdjjjjjjjjjjjjjjjjdbbbbbbbdjjjcbbbbbda#",
     "#acbbbbbdjjjjjjjjjjjjjjdbbbbbbbddjjjjcbbbbbda#",
     "#acbbbbbdjjjjkkkkkkkkjdbbbbbbbdjjjjjjcbbbbbda#",
     "#acbbbbbdjjjjkkkkkkkkdbbbbbbbdjjjjjjjcbbbbbda#",
     "#acbbbbbdjjjjkkkkkkkkbbbbbbddjjjjjjjjcbbbbbda#",
     "#acbbbbbdjjjjkkkkkkkkbbbbbdjjjjjjjjjjcbbbbbda#",
     "#acbbbbbdjjjjjjjkkbbbbbbbdjjjjjjjjjjjcbbbbbda#",
     "#acbbbbbddddddddkkbbbbbddddddddddddddcbbbbbda#",
     "#acbbbbbdjjjjjdbkkbbbbdjjjjjjjjjjjjjjcbbbbbda#",
     "#acbbbbbdjjjjdbbkkbbbdjjkjjjjjjjjjjjjcbbbbbda#",
     "#acbbbbbdjjdbbbbkkbddjjkkkjjjjjjjjjjjcbbbbbda#",
     "#acbbbbbdjdbbbbbkkdjjjjjkjjjjjjjjjjjjcbbbbbda#",
     "#acbbbbbddbbbbbbkkjjjjjjjjjjjjjjjjjjjcbbbbbda#",
     "#acbbbbbdbbbbbbddjjjjjjjjjjjjjjjjjjjjcbbbbbda#",
     "#acbbbbbdbbbbbdjjjjjjjjjjjjjjjjjjjjjjcbbbbbda#",
     "#acbbabbdbbbbddddddddddddddddddddddddcbbabbda#",
     "#acbbbbbdbbddjjjjjjjjjjjjjjjjjjjjjjjjcbbbbbda#",
     "#acbbbbbdbdjjjjjjjjjjjjjjjjjjjjjjjjjjcbbbbbda#",
     "#adddddddddddddddddddddddddddddddddddddddddda#",
     ".#aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa#.",
     "..##########################################.."}};
const Drawing CrateEmpty = {
    {{'#', 0xFF9CDEFF}, {'a', 0xFF313952}, {'b', 0xFFD59C52}, {'c', 0xFFF6CD8B}, {'d', 0xFF7B4A20}, {'e', 0xFF392018}, {'f', 0xFFB47B39}, {'g', 0xFFFFF6E6}},
    {".......################################.......",
     "......#aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa#......",
     ".....#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#.....",
     ".....#abccccccccccccccccccccccccccccccba#.....",
     "....#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#....",
     "....#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#....",
     "....#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#....",
     "....#adddddddddddddddddddddddddddddddddda#....",
     "...#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#...",
     "...#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#...",
     "...#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#...",
     "..#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#..",
     "..#abbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbba#..",
     ".#aeeddddddddddddddddddddddddddddddddddddeea#.",
     ".#aeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeea#.",
     ".#aeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeea#.",
     ".#aeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeea#.",
     ".#aeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeea#.",
     "#acccccccccccccccccccccccccccccccccccccccccca#",
     "#acccccccccccccccccccccccccccccccccccccccccca#",
     "#acbbbbbdffffffffffffffffffffffffdbbbcbbbbbda#",
     "#acbbabbdffffffffffffffffffffffdbbbbbcbbabbda#",
     "#acbbbbbdfffffffffffffffffffffdbbbbbbcbbbbbda#",
     "#acbbbbbdffffffffffffffffffffdbbbbbbbcbbbbbda#",
     "#acbbbbbdffffffffffffffffffdbbbbbbbddcbbbbbda#",
     "#acbbbbbdddddddddddddddddddbbbbbbbdddcbbbbbda#",
     "#acbbbbbdffffffffffffffffdbbbbbbbdfffcbbbbbda#",
     "#acbbbbbdffffffffffffffdbbbbbbbddffffcbbbbbda#",
     "#acbbbbbdffffggggggggfdbbbbbbbdffffffcbbbbbda#",
     "#acbbbbbdffffggggggggdbbbbbbbdfffffffcbbbbbda#",
     "#acbbbbbdffffggggggggbbbbbbddffffffffcbbbbbda#",
     "#acbbbbbdffffggggggggbbbbbdffffffffffcbbbbbda#",
     "#acbbbbbdfffffffggbbbbbbbdfffffffffffcbbbbbda#",
     "#acbbbbbddddddddggbbbbbddddddddddddddcbbbbbda#",
     "#acbbbbbdfffffdbggbbbbdffffffffffffffcbbbbbda#",
     "#acbbbbbdffffdbbggbbbdffgffffffffffffcbbbbbda#",
     "#acbbbbbdffdbbbbggbddffgggfffffffffffcbbbbbda#",
     "#acbbbbbdfdbbbbbggdfffffgffffffffffffcbbbbbda#",
     "#acbbbbbddbbbbbbggfffffffffffffffffffcbbbbbda#",
     "#acbbbbbdbbbbbbddffffffffffffffffffffcbbbbbda#",
     "#acbbbbbdbbbbbdffffffffffffffffffffffcbbbbbda#",
     "#acbbabbdbbbbddddddddddddddddddddddddcbbabbda#",
     "#acbbbbbdbbddffffffffffffffffffffffffcbbbbbda#",
     "#acbbbbbdbdffffffffffffffffffffffffffcbbbbbda#",
     "#adddddddddddddddddddddddddddddddddddddddddda#",
     ".#aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa#.",
     "..##########################################.."}};

// The seven Apricorns are one drawing: the fruit, its light, its shade
const Tones Apricorns[] = {
    {{'d', 0xFFE04848}, {'e', 0xFFFFA8A0}, {'f', 0xFFA02830}},   // red, blue, black, white, yellow, green, pink
    {{'d', 0xFF4878E0}, {'e', 0xFFA8C8FF}, {'f', 0xFF2848A0}},
    {{'d', 0xFF585864}, {'e', 0xFF9898A8}, {'f', 0xFF383844}},
    {{'d', 0xFFF0F0F0}, {'e', 0xFFFFFFFF}, {'f', 0xFFB8B8C8}},
    {{'d', 0xFFF0C838}, {'e', 0xFFFFF0A0}, {'f', 0xFFB88C18}},
    {{'d', 0xFF58B858}, {'e', 0xFFB0F0A0}, {'f', 0xFF308038}},
    {{'d', 0xFFF090B8}, {'e', 0xFFFFD0E0}, {'f', 0xFFC05888}},
};
// Rosa's crate: shut in her pockets' colours, open in the same wood with her edge
const Tones RosaShut = {{'#', 0xFFFF7BA4}, {'a', 0xFF410010}, {'b', 0xFFFF94AC}, {'c', 0xFFFFB4C5}, {'d', 0xFFCD1039}, {'e', 0xFFFF6294}, {'f', 0xFFFFEEF6}};
const Tones RosaEdge = {{'#', 0xFFFFB4C5}, {'a', 0xFF410010}};
}

namespace
{
using namespace BagArtColours;

// `tones`: colours put in the place of the drawing's own
QImage Made(const Drawing& d, const Tones& tones = {})
{
    size_t wide = 0;
    for (const char* row : d.rows) wide = std::max(wide, std::char_traits<char>::length(row));
    QImage img(int(wide), int(d.rows.size()), QImage::Format_ARGB32_Premultiplied);
    img.fill(0);
    for (const Tones& set : {d.tones, tones})
        for (int y = 0; y < img.height(); y++)
            for (int x = 0; d.rows[y][x]; x++)
                for (const auto& [sign, colour] : set)
                    if (d.rows[y][x] == sign) img.setPixel(x, y, colour);
    return img;
}
}

namespace
{
QImage MadeMaterial(int id)
{
    constexpr int FirstApricorn = 7, LastApricorn = 13;
    static const Drawing* const before[FirstApricorn] = {&Stone, &IronOre, &RiftCrystal, &Wood, &Planks, &Bricks, &Clay};
    if (id < FirstApricorn) return Made(*before[id]);
    return id <= LastApricorn ? Made(RedApricorn, Apricorns[id - FirstApricorn]) : Made(ClayBottle);
}

QImage MadeCrate(BagArt::Crate crate, bool rosa)
{
    using BagArt::Crate;
    if (crate == Crate::Shut) return Made(CrateShut, rosa ? RosaShut : Tones{});
    return Made(crate == Crate::Open ? CrateOpen : CrateEmpty, rosa ? RosaEdge : Tones{});
}
}

// (made once each: a page that shows them asks at every paint, and knows a picture by its cacheKey)
QImage BagArt::Material(int id)
{
    static const std::vector<QImage> all = [] {
        std::vector<QImage> made;
        for (int i = 0; i < Materials; i++) made.push_back(MadeMaterial(i));
        return made;
    }();
    return id >= 0 && id < Materials ? all[id] : QImage();
}

QImage BagArt::MaterialCrate(Crate crate, bool rosa)
{
    static const std::vector<QImage> all = [] {
        std::vector<QImage> made;
        for (bool hers : {false, true})
            for (Crate c : {Crate::Shut, Crate::Open, Crate::Empty}) made.push_back(MadeCrate(c, hers));
        return made;
    }();
    return all[(rosa ? 3 : 0) + int(crate)];
}
