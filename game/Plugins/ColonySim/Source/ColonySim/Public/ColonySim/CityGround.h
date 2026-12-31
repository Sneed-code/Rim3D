// A city district as ground one can walk on (docs/design/city-district-rules.md "On a tile's map"): one coastal town of the
// world is Thalassa, and its map is the district the rules of CityDistrict.h make: flat paving, buildings and props solid as
// their measured shapes, people in the crowd places. A pure function of the scene file, so nothing of it is saved: the map
// is stamped again when a game loads. Unreal draws the same scene over it (UDistrictSubsystem).
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Arena.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Railway.h"

#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class Map;
class World;

// Whose the city's solid shapes are in the SolidLayer: no thing of the game, so nothing topples, damages or passes them.
inline constexpr Entity kCitySolids = static_cast<Entity>(0xFFFFEu);

// The numbers (CityRules in data/defs/Rules). All ours.
struct CityRules {
    std::string scene;    // data/city/scenes/<scene>.json; empty: the world has no city
    std::string name;     // what the town is called
    std::string faction;  // whose town it should be, if one of theirs fits
    std::vector<std::string> biomes;  // where it should stand
    int mapSize = 384;
    int people = 60;      // living pawns; they go from one crowd place to the next
    static CityRules read(const DefDatabase& defs);
};

// The world tile of the city: the best-fitting town (on the coast, in the right biome, of the right faction, flat), the
// first of equals; -1 when there is no city. The same world always gives the same tile.
COLONY_API int cityTile(const World& world, const DefDatabase& defs);

struct CrowdPlace {
    CellPos cell;
    float x = 0.0f;  // map metres
    float y = 0.0f;
    float yaw = 0.0f;  // degrees
    std::string action;  // walk, browse, vendor, sit, chat, lean, stand
};

struct CityGround {
    RailLayout rail;       // the railway station's line above the streets; empty without one (docs/design/railway.md)
    std::string scene;
    float originX = 0.0f;  // where the city generator's (0, 0) lies on the map, metres
    float originY = 0.0f;
    CellPos arrival;       // where the square opens, under the raised road
    float arrivalYaw = 0.0f;
    std::vector<CrowdPlace> places;  // on open ground one can walk to from `arrival`
    std::vector<CellPos> doors;      // open ground right outside house doors one can walk to (TownChildren.h)
    bool hasMarket = false;
    SlaveMarketSpots market;         // where the slave market's people stand (docs/design/slave-market.md)
    ArenaSpots arena;                // where the stadium's bouts are fought (docs/design/arena.md)
    int blockedCells = 0;
    int shapes = 0;
};

// Turns a flat map into the city's ground. False, with the reason, when the scene can't be read or doesn't fit.
COLONY_API bool stampCity(const DefDatabase& defs, Map& map, CityGround& out, std::string& error);

}  // namespace colony
