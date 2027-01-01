#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class Sim;

// Fast travel between named places the player's character has got to by itself (sneed 2026-12-23 and 2027-01-01,
// docs/design/fast-travel.md). The colony is always the first point; Thalassa's station and landmarks, towns and special places
// become points when the character gets there, and stay points whatever happens to them. Travelling is instant, no time passes,
// and one arrives at the point itself. Not in a fight.
//
// Unreal reads `Sim::fastTravel()` and `Sim::fastTravelProblem()` and sends TravelToPointCommand.

// The point of the colony itself; every other point has an id of its own.
inline constexpr uint32_t kBasePoint = 0;

enum class TravelPointKind : uint8_t {
    Town,   // a settlement's tile, standing or razed
    Place,  // any other tile whose map the character walked on: only in saves from before 2027, bare land is no point any more
    Site,   // a place to explore on a map (Sites.h), the insect lair's hole: the colony's own map too
    Landmark,  // the station, a square, a great building of the city (CityGround::landmarks)
};

struct TravelPoint {
    uint32_t id = kBasePoint;
    TravelPointKind kind = TravelPointKind::Place;
    int tile = -1;      // the world tile; -1 the colony's own map
    CellPos cell;       // where the character first stood there (Site: outside its way in; Landmark: its own spot)
    std::string name;   // kept, so a razed town keeps its name
    int64_t foundAt = 0;  // game second
    std::string key;    // Landmark: CityLandmark::id
};

// Saved in the "fastTravel" section.
struct FastTravelState {
    uint32_t nextId = 1;
    std::vector<TravelPoint> points;  // in the order they were found
    int64_t foughtAt = -1;            // the step the character last struck, shot, or was hurt; -1 never
};

// The numbers (WorldTravelRules in data/defs/Rules). All of them ours.
struct FastTravelRules {
    double tileMetres = 1000.0;  // how wide a world tile is: everything that crosses the world takes its time from it
    float enemyRadius = 60.0f;   // an enemy on its feet and alert within this many metres: a fight
    float calmSeconds = 10.0f;   // real seconds at 1x since the character's last blow, shot or wound
    float minDistance = 20.0f;   // a point on the same map nearer than this: walk
    float reachMetres = 20.0f;   // this near to a landmark, a town's houses or a hole in the ground: the character has got there
    int noteSteps = 15;          // how often the sim looks where the character stands
    static FastTravelRules read(const DefDatabase& defs);
};

// RimWorld's travel times are per tile; a caravan at them is as quick as people on foot when a tile is 1 km wide
// (docs/design/fast-travel.md "Real time"). Times per tile are multiplied by this, so they follow the tile's size.
COLONY_API double worldTileScale(const DefDatabase& defs);

}  // namespace colony
