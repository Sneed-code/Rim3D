// A city district as ground one can walk on (docs/design/city-district-rules.md "On a tile's map"): one coastal town of the
// world is Thalassa, and its map is the district the rules of CityDistrict.h make: flat paving, buildings and props solid as
// their measured shapes, people in the crowd places. A pure function of the scene file, so nothing of it is saved: the map
// is stamped again when a game loads. Unreal draws the same scene over it (UDistrictSubsystem).
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Arena.h"
#include "ColonySim/CityBreak.h"
#include "ColonySim/CityDistrict.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Railway.h"

#include <memory>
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
    int mapSize = 384;    // a whole tile (WorldTravelRules tileMetres): the districts meet along their maps' sides
    std::vector<District> districts;
    float railHighM = 9.0f;    // a railway through the city runs on a viaduct this high over the streets,
    float railOverM = 7.5f;    // this high over a raised road's surface,
    float railSlope = 0.04f;   // and no steeper than this
    float highwayM = 14.0f;    // how wide the world's highway comes in, and its other roads
    float roadM = 9.0f;
    int people = 60;      // living pawns; they go from one crowd place to the next
    std::vector<std::string> workAt;    // pieces of a pre-made building somebody of the city works at, on the side one uses,
    std::vector<std::string> workBehind;  // and those one stands behind: counters
    // What its people are (docs/design/city-districts.md "Who lives here").
    struct Races {
        struct Share {
            std::string lineage;
            float weight = 1.0f;
        };
        float human = 1.0f;         // the share of plain humans in this district
        std::vector<Share> others;  // everybody else's race, by weight
    };
    static CityRules read(const DefDatabase& defs);
};

// Who lives in the district round `scene`: every Lineages def that isn't the plain human is among the others unless the rules say no.
// Without the rule everybody is human.
COLONY_API CityRules::Races cityRaces(const DefDatabase& defs, const std::string& scene);
// One of them, by a drawn number: a Lineages defName.
COLONY_API const std::string& cityRace(const CityRules::Races& races, uint64_t roll);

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

// The other districts on the tiles beside this one, their middles as metres from its own (every other row of the world lies half a tile
// over). None when this isn't the city.
COLONY_API std::vector<district::LinkAsk::Next> cityNeighbours(const World& world, const DefDatabase& defs, int tile);

struct CrowdPlace {
    CellPos cell;
    float x = 0.0f;  // map metres
    float y = 0.0f;
    float yaw = 0.0f;  // degrees
    std::string action;  // walk, browse, vendor, sit, chat, lean, stand; in a room or the garrison see `lives` below
    std::string act;     // what one is seen doing there (Motions' acts, or Sleep); empty: stands and looks
    float seatM = 0.0f;  // the height of what one sits or lies on, just at x and y; 0: on one's feet
    int from = 0;        // the hours it is somebody's place; both the same: always
    int to = 0;
    int room = -1;       // in CityGround::rooms
    std::string race;    // the Lineages def whoever has this place must be of (a race's own stall); empty: anybody
};

// A pre-made building of the game that stands in the city as a real one (Venue::preset): the Sim raises it (Sim::raiseCityPresets).
struct CityPreset {
    std::string id;
    std::string blueprint;   // data/blueprints/<this>.json
    CellPos corner;          // the lowest corner of its box
    int turns = 0;           // quarter turns clockwise from the file's own way (its front to +y)
    int sizeX = 0;           // as turned
    int sizeY = 0;
};

// A named place of the city one can fast travel to once one has been there (Rules/CityLandmarks.json, docs/design/fast-travel.md).
struct CityLandmark {
    std::string id;
    std::string name;
    CellPos cell;          // open ground before it, walked to from `arrival`, off the road where there is room
    float x = 0.0f;        // its own ground, map metres: the middle, half its width and depth, and its turn in degrees
    float y = 0.0f;
    float halfWidth = 0.0f;
    float halfDepth = 0.0f;
    float yaw = 0.0f;
    COLONY_API float distance(float px, float py) const;  // from a point to that ground; 0 on it
};

struct CityGround {
    std::vector<CityLandmark> landmarks;
    RailLayout rail;       // the railway station's line above the streets; empty without one (docs/design/railway.md)
    district::Links links;  // the world's roads and railways through it; Unreal adds the same before it builds the scene
    std::string scene;
    float originX = 0.0f;  // where the city generator's (0, 0) lies on the map, metres
    float originY = 0.0f;
    CellPos arrival;       // where the square opens, under the raised road
    float arrivalYaw = 0.0f;
    std::shared_ptr<district::Breaking> breaking;  // how it breaks (docs/design/city-breaking.md); null when data/city/breaking.json is no good
    std::vector<CrowdPlace> places;  // on open ground one can walk to from `arrival`
    std::vector<CrowdPlace> posts;   // where those who work in the open rooms stand (docs/design/city-rooms.md)
    std::vector<CrowdPlace> cast;    // the story's people have their places here: `action` is the key of one (RoomCast::who)
    std::vector<CrowdPlace> stalls;  // where the keepers of the other races' stalls stand, behind them (district::Rules::keepers)
    std::vector<CrowdPlace> homes;   // where those who live in the open homes eat, sit and sleep
    std::vector<CrowdPlace> garrison;  // the garrison's posts and quarters, by `action` (docs/design/garrison.md): post, patrol, mess, drill, rest, bunk
    std::vector<district::GuardedArea> guarded;  // in map metres
    std::vector<district::Room> rooms;  // in map metres; every one can be walked into
    std::vector<CityPreset> presets;
    std::vector<CellPos> doors;      // open ground right outside house doors one can walk to (TownChildren.h)
    bool hasMarket = false;
    SlaveMarketSpots market;         // where the slave market's people stand (docs/design/slave-market.md)
    ArenaSpots arena;                // where the stadium's bouts are fought (docs/design/arena.md)
    int blockedCells = 0;
    int shapes = 0;
};

// Adds the posts of those who work in the pre-made buildings (CityRules workAt, workBehind), read from their blueprints. stampCity does it.
COLONY_API void cityPresetPosts(const DefDatabase& defs, const Map& map, CityGround& out);

// Turns a flat map into the city's ground. False, with the reason, when the scene can't be read or doesn't fit. `scene` names
// one of the other districts (CityDistrictSpot); empty: the city's own. With a `site` the roads and railways of its tile come in over
// the map's sides. With a `world` too the streets run on into the districts beside it.
COLONY_API bool stampCity(const DefDatabase& defs, Map& map, CityGround& out, std::string& error, const std::string& scene = std::string(),
                          const WorldSite* site = nullptr, const World* world = nullptr);

}  // namespace colony
