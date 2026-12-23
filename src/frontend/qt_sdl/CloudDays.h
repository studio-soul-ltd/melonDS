/*
    Duotone: the clouds of a day (GPL-3.0, same as melonDS): one sky a day, drawn from the date alone,
    so it is the same all day, after a reload, and for two players on the same date. A season only
    says how far its days may go, in the "skies" of Duotone's shaders/world_look.json
    (docs/WORLD_EFFECTS.md):

    "skies": {"spring": {"clear": 0.17, "size": [6, 12], "cover": [0.35, 0.5], "soft": [0.08, 0.12],
              "wind": [1, 1.5]}, "summer": ..., "autumn": ..., "winter": ...}
    clear: the share of its days without a cloud; the rest [least, most] of clouds.size, cover and
    soft, and of times clouds.wind. cover is at most 1, soft at most 0.5. All four seasons, or
    no "skies" at all (every day the same).
*/
#ifndef CLOUDDAYS_H
#define CLOUDDAYS_H

#include <array>
#include <optional>
#include <string>

#include <QJsonValue>

namespace WorldLooks
{
enum Season { Spring, Summer, Autumn, Winter, Seasons };    // the game's numbers
const char* Name(Season s);

// What one day's clouds are like.
struct DayClouds
{
    bool clear = false;     // none at all
    float size = 0, cover = 0, soft = 0;    // the look's numbers of these names
    float wind = 1;                         // times the look's wind
};

class CloudDays
{
public:
    // The file's "skies". "" = fine; else what is wrong with it (nothing is changed then).
    std::string load(const QJsonValue& skies);
    // The clouds of a day (`day`: any count of days, the calendar's), none without "skies".
    std::optional<DayClouds> at(Season season, long long day) const;

private:
    using Range = std::array<float, 2>;
    struct Days { float clear = 0; Range size {}, cover {}, soft {}, wind {}; };
    std::optional<std::array<Days, Seasons>> seasons;
};
}

#endif
