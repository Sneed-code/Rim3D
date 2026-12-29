#pragma once

#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

// What a faction knows of the colony's map (docs/design/commander.md "Plans and memory"). Only what its people saw and somebody
// lived to tell: a raid's notes become the faction's memory when the first of them gets off the map, or are lost with them.
// Kept and saved by the commander (Commander.h).

using RaidStrategyId = uint8_t;  // a RaidStrategy, without its header

enum class WarSpotKind : uint8_t { Gun, Fallen };  // a turret or a manned gun; a place where one of theirs went down

struct WarSpot {
    WarSpotKind kind = WarSpotKind::Gun;
    float x = 0.0f;
    float y = 0.0f;
    float weight = 1.0f;
    int64_t at = 0;  // game second it was last seen
};

// What beat it the last time.
enum class WarLesson : uint8_t { None, Guns, People, Vanished };  // Vanished: nobody came home
inline constexpr int kWarLessonCount = 4;

struct WarMemory {
    std::string faction;          // Factions defName
    std::vector<WarSpot> spots;   // at most kWarSpots, the oldest forgotten first
    int people = 0;               // most of the colony's fighters seen at once, the last time
    int raids = 0;                // that came
    int beaten = 0;               // in a row, up to now
    WarLesson lesson = WarLesson::None;
    int64_t scoutedAt = -1;       // game second somebody last had a good look, -1 never
    int64_t lastRaid = -1;
};
inline constexpr size_t kWarSpots = 64;

// What a raid that is on the map has seen.
struct RaidNotes {
    uint32_t raid = 0;     // its Squad id
    std::string faction;
    bool scouts = false;
    bool told = false;     // somebody got away with it
    bool done = false;     // it got what it came for
    int started = 0;
    int people = 0;
    int guns = 0;          // of theirs hurt or facing it when most of them fell
    CellPos entry;
    CellPos target;
    std::vector<WarSpot> spots;
    std::vector<Entity> fallen;  // counted already
};

}  // namespace colony
