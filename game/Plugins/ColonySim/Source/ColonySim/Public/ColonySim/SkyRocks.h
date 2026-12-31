#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

// Floating rocks and mountains (docs/design/sky-rocks.md): made with the map from its seed, one biggest, a few isles and
// many fragments, all at least 50 m over the ground, and giants far past the edge that are only looked at. Every rock is
// one formula (field), so what stops a craft or a shot is the rock the player sees, at any detail.
enum class SkyRockKind : uint8_t { Main, Isle, Fragment, Distant };

struct SkyRock {
    int id = 0;
    SkyRockKind kind = SkyRockKind::Fragment;
    float x = 0.0f, y = 0.0f;  // its middle, metres
    float topM = 0.0f, bottomM = 0.0f;
    float radiusM = 0.0f;  // everything of it lies within this of the middle, seen from above
    bool walkable = false;  // its top is ground on Map::kSkyLevel
    float plateauM = 0.0f;  // a town's island: the ground within this of the middle is flat and bare, for its houses
};

// A place for a harpy nest: level walkable ground, clear for `radius` round it.
struct SkyNest {
    int rock = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float radius = 0.0f;
    float size = 0.0f;  // 0 small .. 1 the biggest place of the map
};

// Spheres that cover a rock, for steering round it.
struct SkyLump {
    int rock = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f, radius = 0.0f;
};

// Water off a rock: a stream from a spring pool over the top (`path`, water surface, spring to lip), then a sheet that
// falls from the lip and blows away as mist before it reaches the ground.
struct SkyWater {
    int rock = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;  // the lip
    float nx = 0.0f, ny = 0.0f;           // outward
    float widthM = 0.0f, dropM = 0.0f;
    float outM = 0.0f;  // the furthest the rock under the lip stands out past it: the sheet falls clear of that
    float poolRadiusM = 0.0f;  // round path.front()
    std::vector<std::array<float, 3>> path;
};

// A thick living root slung from one rock to another.
struct SkyRoot {
    int from = 0, to = 0;
    std::array<float, 3> a{}, b{};
    float sagM = 0.0f, radiusM = 0.0f;
    uint32_t seed = 0;
};

// A standing tree on a walkable top; its trunk blocks its cell. `kind`: 0 the giant, 1 canopy, 2 mid, 3 small.
struct SkyTree {
    int rock = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float yawDeg = 0.0f, scale = 1.0f, trunkM = 0.3f;
    uint8_t kind = 0;
    uint8_t pick = 0;  // which species and variant, 0..255
};

struct SkyOre {
    CellPos cell;
    std::string def;  // "Ore_Uranium"
};

struct COLONY_API SkyRockRules {
    struct Ore {
        std::string def;
        float mainLumps = 0.0f, isleLumps = 0.0f;
        int sizeMin = 1, sizeMax = 1;
    };
    bool on = false;
    int minMap = 256;
    float clearM = 52.0f;
    float mainPerMap = 0.11f, mainMin = 34.0f, mainMax = 75.0f, mainClearMin = 62.0f, mainClearMax = 84.0f, awayMin = 150.0f, awayMax = 260.0f;
    int mainNests = 4, mainFalls = 3;
    int nearMin = 2, nearMax = 4;
    float loosePer100Ha = 4.0f, isleMin = 11.0f, isleMax = 27.0f, gapMin = 7.0f, gapMax = 26.0f, looseTopMax = 230.0f;
    int fragMin = 24, fragMax = 52;
    float fragPer100Ha = 22.0f, fragRadiusMin = 1.4f, fragRadiusMax = 9.0f;
    // The island of a town of flyers (SkyRockPlan::townRadius), in place of the main rock.
    float townRimM = 9.0f, townHeightMin = 1.15f, townHeightMax = 1.35f, townClearMin = 85.0f, townClearMax = 115.0f, townAway = 40.0f;
    int townFalls = 3, townCrags = 2;
    int farCount = 20;
    float farNear = 1500.0f, farFar = 11000.0f, farRadiusMin = 90.0f, farRadiusMax = 620.0f, farLow = 170.0f, farHigh = 900.0f;
    std::vector<Ore> ores;

    static SkyRockRules read(const DefDatabase& defs);
};

// What a map drawn by hand asks of them (MapPlan.h): ground nothing may hang over, and where the biggest hangs.
struct SkyRockPlan {
    std::function<bool(float, float)> keepClear;  // unset: nowhere
    bool hasMain = false;
    float mainX = 0.0f, mainY = 0.0f;
    float townRadius = 0.0f;  // over 0: the biggest is an island with flat ground this far round its middle, near the map's
};

class COLONY_API SkyRocks {
public:
    // The walking surface of the tops, kept by Map as its sky level. Corners as the ground's; NaN where there is no top.
    struct Tops {
        int width = 0, height = 0;
        std::vector<float> corner;    // width x height
        std::vector<uint8_t> ground;  // per cell: 0 air, 1 soil, 2 bare rock, 3 shallow water, 4 a lump of ore, 5 a tree
    };

    // What a rock is like over one point, everything that doesn't depend on height. field() is quick once it is known.
    struct Column {
        float x = 0.0f, y = 0.0f;
        float in = 0.0f;       // metres in from the outline (negative outside)
        float plateau = 0.0f;  // the top's height away from the edge
        float browDrop = 0.0f;
        float depth = 0.0f;  // how far under the belt the rock would reach at full depth
        float cleft = 0.0f;  // 0..1 in a joint between two blocks
        float bed = 0.0f;    // the beds' own height here, added to z
        float ledge = 1.0f;  // how far the beds stand out in this block, as a share
    };

    void build(const SkyRockRules& rules, uint64_t seed, int mapWidth, int mapHeight, const std::function<float(int, int)>& landTop, Tops& tops,
               const SkyRockPlan& plan = {});

    bool empty() const { return rocks_.empty(); }
    const std::vector<SkyRock>& rocks() const { return rocks_; }
    const std::vector<SkyRock>& distant() const { return distant_; }  // ids go on after rocks()
    // The island of the map's town of flyers, if it has one.
    const SkyRock* townIsland() const { return !rocks_.empty() && rocks_.front().plateauM > 0.0f ? &rocks_.front() : nullptr; }
    const std::vector<SkyNest>& nests() const { return nests_; }
    const std::vector<SkyLump>& lumps() const { return lumps_; }
    const std::vector<SkyWater>& falls() const { return falls_; }
    const std::vector<SkyRoot>& roots() const { return roots_; }
    const std::vector<SkyTree>& trees() const { return trees_; }
    const std::vector<SkyOre>& ores() const { return ores_; }

    // The highest rock surface at or under belowZ over a point; NaN if there is none.
    float topAt(float x, float y, float belowZ) const;
    // True inside a rock (the rocks over the map only, not the distant ones).
    bool solidAt(float x, float y, float z) const;
    // True if a straight line meets rock; `at` gets how far along (0..1).
    bool hit(float x0, float y0, float z0, float x1, float y1, float z1, float* at = nullptr) const;

    // The shape, for whoever draws it: over 0 inside, 0 on the surface; near the surface about metres.
    Column column(int id, float x, float y) const;
    float field(int id, const Column& c, float z) const;
    const SkyRock& rock(int id) const { return static_cast<size_t>(id) < rocks_.size() ? rocks_[static_cast<size_t>(id)] : distant_[static_cast<size_t>(id) - rocks_.size()]; }
    uint64_t rockSeed(int id) const { return shapes_[static_cast<size_t>(id)].seed; }
    // Height of the widest belt, where the wall ends and the underside begins.
    float beltM(int id) const { return shapes_[static_cast<size_t>(id)].belt; }

    uint64_t contentHash() const;

private:
    struct Lobe {
        float x = 0.0f, y = 0.0f, r = 0.0f;
    };
    struct Tier {
        float x = 0.0f, y = 0.0f, r = 0.0f, h = 0.0f, edge = 1.0f;
    };
    struct Groove {  // a stream bed cut in the top
        std::vector<std::array<float, 2>> path;
        float half = 1.0f, pool = 0.0f;
    };
    struct Shape {
        uint64_t seed = 0;
        std::vector<Lobe> lobes;
        std::vector<Tier> tiers;
        std::vector<Groove> grooves;
        float size = 1.0f;  // the radius asked for
        float blend = 1.0f, top = 0.0f, belt = 0.0f, under = 0.0f, brow = 1.0f, browDrop = 1.0f, thick = 1.0f;
        float block = 10.0f;  // the joints' spacing
        float plateau = 0.0f;  // radius of a town's flat ground, 0 for a wild rock
        float ledge = 1.0f, bedM = 5.0f, tiltX = 0.0f, tiltY = 0.0f, dome = 0.0f, roll = 0.0f, rough = 1.0f;
    };
    Shape makeShape(uint64_t seed, float x, float y, float radius, float height, SkyRockKind kind, float plateau, int crags) const;
    int addRock(Shape shape, SkyRockKind kind);
    float surfaceTop(int id, const Column& c, float from) const;
    void addStream(int id, uint64_t seed, const SkyRockRules& rules);
    void addRoots(const std::function<float(int, int)>& landTop, int mapWidth, int mapHeight, float clearM);
    void layTops(const SkyRockRules& rules, uint64_t seed, Tops& tops);
    void addLumps(int id);

    std::vector<SkyRock> rocks_, distant_;
    std::vector<Shape> shapes_;
    std::vector<SkyNest> nests_;
    std::vector<SkyLump> lumps_;
    std::vector<SkyWater> falls_;
    std::vector<SkyRoot> roots_;
    std::vector<SkyTree> trees_;
    std::vector<SkyOre> ores_;
};

}  // namespace colony
