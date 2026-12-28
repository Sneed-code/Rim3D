#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Map.h"
#include "ColonySim/VolcanoShape.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace colony {

class DefDatabase;
class Map;
class Plants;
class World;

// The land outside the playable map (docs/design/outer-land.md): what the ground is like at any point past the map's
// edge, so the planet goes on to the horizon instead of a grey void. It is only a picture: nothing in the sim stands,
// walks or happens there. It is made from the map's own edge (so it meets the map exactly), the world tile and its
// neighbours (elevation, hills, rain, temperature, sea) and the seed, and is the same every time for the same inputs.
//
// setup() copies what it needs from the map, so an OuterLand can be sampled from any thread afterwards and outlives the
// map. Unreal's horizon backdrop samples it coarsely out to the horizon; walkable land past the edge (the travel work)
// can sample it at 1 m.

struct OuterLandSettings {
    // The planet's radius in metres and how much stronger the drawn curvature is than a real planet's (1 real; more
    // gives a "small planet" look). The drop is d^2 / (2 R) at d metres from the map.
    double planetRadiusM = 6371000.0;
    double curvatureScale = 1.0;
    // How far apart neighbouring world tiles are drawn, in metres (cosmetic: a real tile is hundreds of km across, but
    // then nothing of the neighbours would show). The start tile's middle is the map's middle.
    double tileSpanM = 60000.0;
    // Over this many metres past the edge the map's own edge heights fade into the far land; its ground cover and
    // plants fade over coverBlendM.
    double edgeBlendM = 320.0;
    double coverBlendM = 140.0;
    // Height of the world's elevation differences (1 real).
    double reliefScale = 1.0;
    // Distant mountain ranges on the horizon (sneed 2026-12-16, docs/design/mountains.md): ridges up to about this
    // high (their crests reach about 1 km) on every kind of land, growing in from distantRangeFromM to
    // distantRangeFullM past the edge, so the country round the map stays the map's own.
    double distantRangeM = 1400.0;
    double distantRangeFromM = 5000.0;
    double distantRangeFullM = 14000.0;
    // Hills are this much lower at the edge and reach full height this far out, so the land next to the map stays
    // as flat as the map's own plain (docs/design/mapgen.md "Flat ground").
    double nearHillShare = 0.12;
    double hillRampM = 3000.0;
    // Rivers that leave the map run on and wander for this many metres, narrowing to nothing at the end. Water wider
    // along the edge than lakeFromM is a lake: it reaches out lakeReach times its width.
    double riverReachM = 7000.0;
    double lakeFromM = 40.0;
    double lakeReach = 0.6;
    double riverWanderM = 60.0;
    // Regions (sneed 2026-12-07, docs/design/outer-land.md "Regions"): out to regionFullM the land is more of the map's
    // own generated country (Map::genField: its plain, hills, rock tops, lakes, beaches, woods and clearings), fading into
    // the world's far land by regionFadeM. With it the map's edge blends in over regionEdgeBlendM, not edgeBlendM.
    double regionFullM = 6000.0;
    double regionFadeM = 9000.0;
    double regionEdgeBlendM = 60.0;
    // For a world drawn near (tileSpanM small), where whole ranges and coasts stand in view: how many tiles each way
    // are drawn (past them the last one goes on), how much of a tile's own height the ground takes above the start's
    // (the rest shows as peaks, not a tableland), how high and how far apart the peaks are, how solid a range in
    // mountain country is (0 broken into clusters, 1 one wall), and how far coasts and ranges stray, in tiles.
    int worldReach = 3;
    double elevationShare = 1.0;
    double peakScale = 1.0;
    double ridgeM = 5000.0;
    double rangeSolid = 0.0;
    double strayTiles = 0.7;
    // How far past the map's edge the railway's bed goes on: to its full width, and till it is gone.
    double railFullM = 700.0;
    double railGoneM = 1100.0;
    // One connected world (docs/design/joined-world.md): the odd rows of tiles, counted from this one, lie this much of a tile over
    // (0.5 or -0.5; 0: straight rows, as before)...
    double rowShift = 0.0;
    // ...and one square is level, for the big city's paving, with the land coming up to it over `rim` metres.
    struct Flat {
        double x = 0.0, y = 0.0, size = 0.0;  // no size: none
        std::vector<std::array<double, 2>> also;  // corners of more squares, as big and as high (the city's other districts)
        float height = 0.0f;
        double rim = 160.0;
        // A harbour town lies low: land over the sea stands only `lowShare` of its height here, all of it `lowReach` metres out.
        float lowShare = 1.0f;
        double lowReach = 0.0;
    } flat;
    // A volcano stands in this land (docs/design/volcano.md), in the map's own metres: on the next tile, or drawn on the horizon.
    VolcanoShape volcano;
};

// The settings for a map on a world tile: the defaults, but on the one start tile the world's own "outlook"
// (docs/design/start-location.md): its neighbours are drawn near, so the coast and the big range can be seen from it.
COLONY_API OuterLandSettings outerLandSettingsFor(const World* world, int tile, const DefDatabase& defs);

// The ground at a point. Heights in metres in the same frame as Map::groundHeight (no curvature: see curvatureDrop).
struct OuterLandPoint {
    float ground = 0.0f;
    // The water's surface over the ground; NaN where there is no water (sea, a river running on, a lake on the edge).
    float waterLevel = 0.0f;
    // Ground cover weights 0..1 (the rest is soil): as the terrain material's layers.
    float sand = 0.0f;
    float rock = 0.0f;
    float gravel = 0.0f;
    float snow = 0.0f;
    // The volcano's own rock (volcano.md): how much of it, over 1 stained with sulphur; and obsidian (1) or cinder (-1) instead of lava rock.
    float lavaRock = 0.0f;
    float glass = 0.0f;
    // Soil richness as Plants::fertility (1 plain soil), for the tint.
    float fertility = 1.0f;
    // How wooded it is: the share of cells with a tree, as the map's edge has it (far land scaled from the edge's mean).
    float trees = 0.0f;
    // Of `ground`, the metres that are rock standing on it (a rock cell's block, a mountain).
    float rockTop = 0.0f;
    // Metres outside the map (0 on it).
    float outside = 0.0f;
    // Near a river or lake running on past the edge: metres from its water line (negative in the water) and its
    // surface there; 1e6 and NaN elsewhere. A coarse drawing whose samples straddle a narrow river uses these to keep it.
    float shore = 1.0e6f;
    float shoreLevel = 0.0f;
    bool hasWater() const { return waterLevel == waterLevel; }
};

// Where a railway or a highway goes over the side from one tile to the next, and how high (RouteGates.h).
struct RouteGate {
    double x = 0.0;       // in the colony's map metres
    double y = 0.0;
    float z = 0.0f;       // the top of the rails, or the paving
    bool rail = false;
    size_t point = 0;     // while they are planned
};

// A piece of a line's planned way over the land. The land keeps down to it on both sides: railways and highways follow valleys and
// passes, and where the world has none on the way there is one (docs/design/railway.md "Slopes").
struct RouteValley {
    float x0 = 0.0f, y0 = 0.0f, z0 = 0.0f;
    float x1 = 0.0f, y1 = 0.0f, z1 = 0.0f;
    float floor = 60.0f;   // half the width of the valley's floor
    float reach = 600.0f;  // from its middle to where the hills are as they were
};

class COLONY_API OuterLand {
public:
    // Reads the map's edge (and plants for fertility and woods; may be null) and the world (may be null, or tile < 0:
    // then the land round is the map's own kind of plain and hills, with no sea).
    void setup(const Map& map, const Plants* plants, const World* world, int tile, uint64_t seed,
               const OuterLandSettings& settings = {});
    // The land round a map that was itself cut out of `parent` with its corner at (x, y) there (docs/design/joined-world.md):
    // on the map its own ground, off it the parent's, so every tile stands in one and the same land. `parent` must outlive it.
    void setupWithin(const Map& map, const Plants* plants, const OuterLand& parent, int x, int y, float z = 0.0f);
    bool ready() const { return width_ > 0; }

    // The ground at a point in map metres (the map's corner is 0, 0). On the map it is the map's own ground as setup saw
    // it; just outside, the map's edge; further out the far land.
    OuterLandPoint at(double x, double y) const;
    // Whether a tree stands in a cell outside the map (false on the map: the sim's own plants are there). One candidate
    // per kTreeBlock x kTreeBlock block, at its middle cell, kept by a hash of the seed and cell against the trees
    // share there, so trees stand at least kTreeBlock m apart. `variant` (may be null) gets other bits of the hash, for
    // picking a kind. The same every time: drawn trees and any solid trunks agree.
    static constexpr int kTreeBlock = 3;
    bool treeAt(int cellX, int cellY, uint32_t* variant = nullptr) const;
    // Metres to lower a point for the planet's curvature (0 on the map).
    double curvatureDrop(double x, double y) const;
    // Metres from the map's rectangle (0 inside).
    double outsideDistance(double x, double y) const;

    int mapWidth() const { return width_; }
    int mapHeight() const { return height_; }
    // The ground height the plain round the map is drawn from (the median of the edge).
    float plainHeight() const { return plain_; }
    // Where the sea lies, in map metres, if the world has sea near enough to matter; NaN otherwise.
    float seaLevel() const { return seaLevel_; }
    const OuterLandSettings& settings() const { return settings_; }

    void setVolcano(const VolcanoShape& volcano) { settings_.volcano = volcano; }
    void setFlat(const OuterLandSettings::Flat& flat) { settings_.flat = flat; }

    // One connected world: every place a line goes from tile to tile. null: none of that kind here.
    void setGates(std::vector<RouteGate> gates, std::vector<RouteValley> valleys);
    const std::vector<RouteGate>& gates() const { return gates_; }
    const RouteGate* gateAt(double x, double y, bool rail) const;

private:
    // One side of the map, by vertex along it (0..length): side 0 is y = 0 (outwards -y), 1 is x = width (outwards +x),
    // 2 is y = height (outwards +y), 3 is x = 0 (outwards -x).
    struct Side {
        std::vector<float> exactGround;  // the corner height the terrain draws there (rock: its top)
        std::vector<float> exactWater;   // the water surface of the edge cell, NaN if none
        std::vector<float> ground;       // smoothed over a few tens of metres
        std::vector<float> waterLevel;   // the nearest water's surface along the edge, NaN if the side has none
        std::vector<float> water;        // share of water cells in the edge's first few cells
        std::vector<float> waterRun;     // metres of unbroken water along the edge in the nearest water (a river: at most lakeFromM)
        std::vector<float> waterDist;    // metres along the edge to the nearest wet vertex (0 on one)
        std::vector<float> sand;
        std::vector<float> rock;
        std::vector<float> gravel;
        std::vector<float> fertility;
        std::vector<float> trees;        // share of cells with a tree
    };
    struct Near {
        float exactGround, ground, sand, rock, gravel, fertility, trees, water, waterRun, waterDist, waterLevel, exactWater;
    };
    struct Far {
        float ground, sand, rock, snow, fertility, trees;
        float rockTop;
        bool sea;
    };

    Near nearAt(double x, double y, double& outside, int& side, double& along) const;
    Near sideAt(int side, double along) const;
    Far farAt(double x, double y, double outside) const;
    // The map's own country there (regions), as a Far, its share against the far land and a lake's surface (NaN for
    // none); false past the regions or without a generator field.
    bool regionAt(double x, double y, double outside, Far& out, double& share, float& lake) const;
    void tileValues(double tx, double ty, float& elevation, float& hills, float& rain, float& temperature) const;
    OuterLandPoint mapPoint(int x, int y) const;
    void copyMap(const Map& map, const Plants* plants, std::vector<uint8_t>* treeCell);
    OuterLandPoint landAt(double x, double y) const;  // without the railway
    void railOn(double x, double y, OuterLandPoint& p) const;
    void volcanoOn(double x, double y, OuterLandPoint& p) const;
    void valleyOn(double x, double y, OuterLandPoint& p) const;

    std::vector<MapRailExit> railExits_;
    std::vector<RouteGate> gates_;
    std::vector<RouteValley> valleys_;
    // Which valleys reach into each square of the land: valleyList_[valleyFrom_[k] .. valleyFrom_[k + 1]).
    double valleyX_ = 0.0;
    double valleyY_ = 0.0;
    int valleyWide_ = 0;
    int valleyHigh_ = 0;
    std::vector<uint32_t> valleyFrom_;
    std::vector<uint32_t> valleyList_;

    OuterLandSettings settings_;
    const OuterLand* parent_ = nullptr;
    int parentX_ = 0;
    int parentY_ = 0;
    float parentZ_ = 0.0f;  // the height this map calls 0
    int width_ = 0;
    int height_ = 0;
    uint64_t seed_ = 0;
    float plain_ = 16.0f;
    float seaLevel_ = 0.0f;
    float edgeTrees_ = 0.0f;  // the edge's mean tree share
    float edgeFertility_ = 1.0f;
    std::array<Side, 4> sides_;
    MapGenField region_;  // the map's generator, to go on past the edge (regions)

    // The world round the start tile, copied (5 x 5 tiles about it, wrapping east-west, clamped at the poles).
    bool hasWorld_ = false;
    static constexpr int kWorldReach = 60;  // tiles each way, at most: right round our world (OuterLandSettings::worldReach)
    static constexpr int kWorldSide = kWorldReach * 2 + 1;
    std::vector<float> elevation_;
    std::vector<float> hills_;
    std::vector<float> rain_;
    std::vector<float> temperature_;
    float startElevation_ = 0.0f;
    float startRain_ = 2000.0f;
    float startTemperature_ = 26.0f;
    float mapHills_ = 0.0f;

    // The map itself as setup saw it (heights, water surface and cover), so at() works on the map too.
    std::vector<float> mapGround_;
    std::vector<float> mapWater_;
    std::vector<uint8_t> mapKind_;  // 0 soil, 1 sand, 2 rock, 3 gravel, 4 water
    std::vector<float> mapFertility_;
    std::vector<float> mapRockTop_;
};

}  // namespace colony
