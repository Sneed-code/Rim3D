#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

// The world map (docs/design/world-map.md): a planet of tiles as a wrapping grid (east wraps to
// west, the top and bottom rows are the poles), made from a seed and the WorldGen def. It is a
// pure function of (seed, size, defs), so it is regenerated, not stored; a save keeps only the
// seed, size and the start tile.

enum class Hilliness : uint8_t { Flat, SmallHills, LargeHills, Mountainous, Impassable };
enum class RiverSize : uint8_t { None, Creek, River, LargeRiver, HugeRiver };
enum class RoadKind : uint8_t { None, Dirt, Stone, Asphalt, Highway };
enum class PlaceKind : uint8_t { Camp, Village, Town, City };

COLONY_API const char* hillinessName(Hilliness h);
COLONY_API const char* riverSizeName(RiverSize r);
COLONY_API const char* roadKindName(RoadKind r);
COLONY_API const char* placeKindName(PlaceKind k);

constexpr uint8_t kNoBiome = 255;
constexpr int kNoSettlement = -1;
constexpr uint8_t kNoDirection = 255;

struct WorldTile {
    int16_t elevation = 0;         // metres above sea level; negative under water
    float temperature = 0.0f;      // yearly mean, degrees C
    float rainfall = 0.0f;         // mm per year
    uint8_t biome = kNoBiome;      // index into World::biomeName; kNoBiome for open water
    Hilliness hilliness = Hilliness::Flat;
    RiverSize river = RiverSize::None;
    // 0..7 into World::kNeighbourDx/Dy; kNoDirection if no river. On a lake (no river of its own): where it spills over.
    uint8_t riverFlowsTo = kNoDirection;
    RoadKind road = RoadKind::None;       // best road on any edge of this tile
    bool water = false;            // ocean or lake (sea ice is water with a biome)
    bool rail = false;             // the railway runs through it
    int32_t settlement = kNoSettlement;  // index into World::settlements()
};

struct WorldSettlement {
    int tile = 0;
    std::string faction;  // Factions defName
    std::string name;
    PlaceKind kind = PlaceKind::Town;  // how big it is; worlds made by rule have only towns and their city
};

struct WorldRoad {  // one road edge between two neighbouring tiles
    int tileA = 0;
    int tileB = 0;
    RoadKind kind = RoadKind::Dirt;
    int route = -1;  // index into World::routes() of the named road it belongs to; -1: a road without a name
};

// A road with a name (docs/design/home-atlas.md): only the home world has them.
struct WorldRoute {
    std::string name;
    RoadKind kind = RoadKind::Asphalt;
};

// A name on the map: a sea, a range, a country. Looks only.
struct WorldLandmark {
    std::string name;
    std::string kind;    // Sea, Lake, Range, Pass, Land
    float x = 0.0f;      // its middle, in tiles across (as WorldRailPoint)
    float y = 0.0f;
    float span = 4.0f;   // how many tiles across it is
};

struct WorldRail {  // one stretch of railway between two neighbouring tiles
    int tileA = 0;
    int tileB = 0;
};

// Where the trains stop (docs/design/railway.md). The first is the big city, where every line starts.
struct WorldRailStop {
    int tile = 0;
    bool city = false;
    bool port = false;  // the port town: its goods come and go by sea and rail
};

// What a map made for a tile needs to know about where it is (the S8 map generator reads this).
struct WorldSite {
    int tile = 0;
    std::string biome;
    Hilliness hilliness = Hilliness::Flat;
    RiverSize river = RiverSize::None;
    RoadKind road = RoadKind::None;
    // The road on each of the tile's eight edges (by World::kNeighbourDx/Dy direction), None where there is none:
    // the map's roads come in from those sides (docs/design/roads-bridges.md).
    std::array<RoadKind, 8> roadEdges{};
    // Which of the eight neighbouring tiles (same order) are sea or lake: the map gets a coast on that side
    // (docs/design/coast-farms.md).
    std::array<bool, 8> waterEdges{};
    float temperature = 0.0f;
    float rainfall = 0.0f;
    int elevation = 0;
    // The rivers over each of the tile's edges (same order), the one it leaves by, and where along that side of the
    // map each crosses, 0..1 (west to east, or by rising y): the neighbour's map has it at the same place. For a slanting
    // neighbour that is near the corner of the north or south side. All None on a tile without a river.
    std::array<RiverSize, 8> riverEdges{};
    std::array<float, 8> riverCross{};
    uint8_t riverFlowsTo = kNoDirection;
    // Where along its side each road crosses (as riverCross); the neighbour's map has it at the same place. 0: no matter.
    std::array<float, 8> roadCross{};
    // The railway over each side, and where it crosses. railWays are the ways trains go through, as pairs of sides
    // (0..7): from the side towards the city to the side away from it; -1: the line starts or ends on this tile.
    std::array<bool, 8> railEdges{};
    std::array<float, 8> railCross{};
    std::vector<std::array<int8_t, 2>> railWays;
    bool railStop = false;
    bool joined = false;   // a tile of one connected world (joinedRouteSides)
    bool port = false;     // the port town
    bool planet = false;   // made by the planet generator: the map has the world's rivers and no others
    bool home = false;     // the home world's start tile: its map is laid out by hand (MapPlans, docs/design/start-location.md)
    uint64_t mapSeed = 0;  // seeds the tile's 1 km map: same world and tile give the same map
};

// What a start tile must be like. Empty fields mean "don't care".
struct StartCriteria {
    std::string biome;
    float minTemperature = -1000.0f;
    float maxTemperature = 1000.0f;
    bool needRiver = false;
    bool needRoad = false;
    uint64_t seed = 1;  // which of the matching tiles comes first
};

class COLONY_API World {
public:
    static constexpr int kNeighbourDx[8] = {0, 1, 1, 1, 0, -1, -1, -1};  // N, NE, E, SE, S, SW, W, NW
    static constexpr int kNeighbourDy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

    // The ways a world is made. Games saved before the planet generator (2026-12-22) keep their noise worlds, and those saved
    // before the wider cast of factions (2026-12-23, docs/design/factions.md) keep who lived where.
    static constexpr int kNoiseGenerator = 1;   // WorldGen "Default"
    static constexpr int kFirstCastPlanet = 2;  // WorldGen "Planet" with the first factions only
    // WorldGen "Homeworld": the one world every new game is on (docs/design/start-location.md). The same planet maths
    // with the continent, ranges, towns and start tile laid down in the def, and the def's own seed whatever `seed` says.
    static constexpr int kFirstHomeGenerator = 3;
    // The same land with every place, road and railway stop set by hand (WorldGen "HomeAtlas", docs/design/home-atlas.md): what new
    // games are on. Games saved on the first home world keep its towns by rule.
    static constexpr int kHomeGenerator = 5;
    static constexpr int kPlanetGenerator = 4;  // WorldGen "Planet": plates, wind, running water (docs/design/world-map.md)

    // Empty world (no tiles) when the defs have no WorldGen def for the generator. width and height 0 take the def's.
    static World generate(const DefDatabase& defs, uint64_t seed, int width = 0, int height = 0, int generator = kPlanetGenerator);

    uint64_t seed() const { return seed_; }
    int generator() const { return generator_; }
    int width() const { return width_; }
    int height() const { return height_; }
    int tileCount() const { return width_ * height_; }
    bool empty() const { return tiles_.empty(); }

    int index(int x, int y) const { return y * width_ + x; }
    int tileX(int index) const { return index % width_; }
    int tileY(int index) const { return index / width_; }
    const WorldTile& tile(int index) const { return tiles_[static_cast<size_t>(index)]; }
    // The neighbour across side (0..5) of the hexagon the map draws: pointy-top, odd rows half a unit to the right.
    // 0 east, 1 south-east, 2 south-west, 3 west, 4 north-west, 5 north-east. -1 past a pole; east and west wrap.
    int hexNeighbour(int index, int side) const;
    // The settlement index of a hex-adjacent settlement, or -1 (a colony cannot start next to one).
    int nearSettlement(int index) const;
    // The neighbour in direction dir (0..7), or -1 past a pole. East and west wrap.
    int neighbour(int index, int dir) const;

    const std::string& biomeName(const WorldTile& t) const;  // "" for open water
    const std::vector<std::string>& biomeNames() const { return biomes_; }
    const std::vector<WorldSettlement>& settlements() const { return settlements_; }
    const std::vector<WorldRoad>& roads() const { return roads_; }
    const std::vector<WorldRoute>& routes() const { return routes_; }
    const std::vector<WorldLandmark>& landmarks() const { return landmarks_; }
    // A tile the home world keeps free for something that comes later in the story ("lizard village"); -1 if there is none.
    int reservedTile(const std::string& what) const;
    // Where the atlas puts the railway over the side between two tiles, below 0 where it leaves that to the rule.
    float railSideAt(int a, int b) const;
    bool isReserved(int index) const;
    // The railway (docs/design/railway.md): empty on worlds without a city, and on the older noise worlds.
    const std::vector<WorldRail>& rails() const { return rails_; }
    const std::vector<WorldRailStop>& railStops() const { return railStops_; }
    // Every line trains run on, as the tiles from the city to its last town.
    const std::vector<std::vector<int>>& railLines() const { return railLines_; }
    int portTile() const;  // -1: no port town
    // The side (0..7) of tile `a` that `b` lies over; -1 when they aren't neighbours.
    int directionTo(int a, int b) const;
    int landTileCount() const;

    // The start tile: -1 until chosen. A tile may start a colony when it is land, not impassable
    // mountain, not open sea ice, has no settlement and is not hex-adjacent to one.
    int startTile() const { return startTile_; }
    bool canStartAt(int index) const;
    // The tile every new game on the home world starts on, and the one its big city stands on; -1 on other worlds.
    int homeTile() const { return homeTile_; }
    int cityTile() const { return cityTile_; }
    bool chooseStartTile(int index);
    // Another map's tile (W5, docs/design/other-maps.md): any land a caravan can stand on, settlements too.
    bool canVisit(int index) const;
    // Makes `index` the tile this world's sim is the map of, for a visit; false (and nothing changes) if it can't be visited.
    bool chooseVisitTile(int index);
    // The same for the open water a ship floats over (ShipDeck.h): nobody can walk there, but one can be aboard.
    bool boardTile(int index);
    // A place that comes up during the game (a village of the story, docs/design/story.md), last in the list so that nobody
    // else's number changes. False when nobody can live there or somebody does already.
    bool addSettlement(int tile, const std::string& faction, const std::string& name);
    int suggestStartTile(const StartCriteria& criteria) const;  // -1 if nothing matches

    WorldSite siteFor(int index) const;
    // A hash of every tile, settlement and road, for tests and replays.
    uint64_t hash() const;

private:
    uint64_t seed_ = 0;
    int generator_ = kPlanetGenerator;
    int width_ = 0;
    int height_ = 0;
    std::vector<WorldTile> tiles_;
    std::vector<std::string> biomes_;
    std::vector<WorldSettlement> settlements_;
    std::vector<WorldRoad> roads_;
    std::vector<WorldRail> rails_;
    std::vector<WorldRailStop> railStops_;
    std::vector<std::vector<int>> railLines_;
    int startTile_ = -1;
    int homeTile_ = -1;
    std::vector<WorldRoute> routes_;
    std::vector<WorldLandmark> landmarks_;
    std::vector<std::pair<std::string, int>> reserved_;
    struct RailSide {
        int a = -1;
        int b = -1;
        float at = 0.5f;  // along the side they share, from its west or north end
    };
    std::vector<RailSide> railSides_;  // where the railway goes over it, set by hand
    int cityTile_ = -1;
    int maxStartHilliness_ = 2;

    friend struct WorldBuilder;
    friend struct WorldRouter;
};

// One connected world (docs/design/joined-world.md): the rows of tiles lie half a tile over, so a road or track to the row above
// or below crosses in the half of the side that the other tile lies along.
COLONY_API void joinedRouteSides(const World& world, int tile, WorldSite& site);

}  // namespace colony
