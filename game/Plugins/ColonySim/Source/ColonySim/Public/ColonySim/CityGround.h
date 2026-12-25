// A city district as ground one can walk on (docs/design/city-district-rules.md "On a tile's map"): one coastal town of the
// world is Thalassa, and its map is the district the rules of CityDistrict.h make: flat paving, buildings and props solid as
// their measured shapes, people in the crowd places. A pure function of the scene file, so nothing of it is saved: the map
// is stamped again when a game loads. Unreal draws the same scene over it (UDistrictSubsystem).
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Arena.h"
#include "ColonySim/CityDistrict.h"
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
struct WorldSite;

// Whose the city's solid shapes are in the SolidLayer: no thing of the game, so nothing topples, damages or passes them.
inline constexpr Entity kCitySolids = static_cast<Entity>(0xFFFFEu);

// The numbers (CityRules in data/defs/Rules). All ours.
struct CityRules {
    // One more tile of the city: its own scene, its own name, and where it lies from the city's own tile.
    struct District {
        std::string scene;
        std::string name;
        int east = 0;
        int south = 0;
    };
    std::string scene;    // data/city/scenes/<scene>.json; empty: the world has no city
    std::string name;     // what the town is called
    std::string faction;  // whose town it should be, if one of theirs fits
    std::vector<std::string> biomes;  // where it should stand
    int mapSize = 384;
    std::vector<District> districts;
    float railHighM = 9.0f;    // a railway through the city runs on a viaduct this high over the streets,
    float railOverM = 7.5f;    // this high over a raised road's surface,
    float railSlope = 0.04f;   // and no steeper than this
    float highwayM = 14.0f;    // how wide the world's highway comes in, and its other roads
    float roadM = 9.0f;
    int people = 60;      // living pawns; they go from one crowd place to the next
    static CityRules read(const DefDatabase& defs);
};

// The world tile of the city: the best-fitting town (on the coast, in the right biome, of the right faction, flat), the
// first of equals; -1 when there is no city. The same world always gives the same tile.
COLONY_API int cityTile(const World& world, const DefDatabase& defs);

// Which part of the city a tile is: the district round the city's own tile, or one of CityRules' districts beside it. Empty for
// every other tile. Pure, like cityTile: ask it wherever a tile might be the city's.
struct CityDistrictSpot {
    std::string scene;
    std::string name;
    bool any() const { return !scene.empty(); }
};
COLONY_API CityDistrictSpot cityDistrictAt(const World& world, const DefDatabase& defs, int tile);

struct CrowdPlace {
    CellPos cell;
    float x = 0.0f;  // map metres
    float y = 0.0f;
    float yaw = 0.0f;  // degrees
    std::string action;  // walk, browse, vendor, sit, chat, lean, stand
};

struct CityGround {
    RailLayout rail;       // the railway station's line above the streets; empty without one (docs/design/railway.md)
    district::Links links;  // the world's roads and railways through it; Unreal adds the same before it builds the scene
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

// Turns a flat map into the city's ground. False, with the reason, when the scene can't be read or doesn't fit. `scene` names
// one of the other districts (CityDistrictSpot); empty: the city's own. With a `site` the roads and railways of its tile come in over
// the map's sides.
COLONY_API bool stampCity(const DefDatabase& defs, Map& map, CityGround& out, std::string& error, const std::string& scene = std::string(),
                          const WorldSite* site = nullptr);

}  // namespace colony
