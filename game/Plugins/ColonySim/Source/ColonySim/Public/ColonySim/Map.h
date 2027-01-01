#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/MapPlan.h"
#include "ColonySim/VolcanoShape.h"

#include <array>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <unordered_set>
#include <utility>
#include <unordered_map>
#include <vector>

namespace colony {

struct TerrainRules;
class Cover;
class Flood;
class OuterLand;
class Regions;
class Rooms;
class InsectLair;
class SkyRocks;
struct LairRules;
struct SkyRockRules;
class SolidLayer;

// Placeholder terrain types until terrain defs are loaded from data/defs. Rock is solid until
// it is mined (docs/design/mining.md), and leaves RoughStone: walkable, nothing grows on it.
// The last two are only ever on upper levels (docs/design/levels.md): Air where nothing has been
// built, UpperFloor where an upper floor is laid and can be walked and built on.
// `Water` is deep water (nobody crosses it). Shallow water, marsh and mud can be walked, slowly; the
// `Terrain` defs of the same names carry their path costs (docs/design/mapgen.md).
// New values go at the end.
enum class Terrain : uint8_t { Water, Sand, Soil, Rock, RoughStone, Air, UpperFloor, ShallowWater, Marsh, Mud };
constexpr int kTerrainCount = 10;

// How the building in a cell affects movement. A door can be walked through but is a region of
// its own (docs/design/regions.md).
enum class Passage : uint8_t { Open, Blocked, Door };

// The roof over a cell. Rock is the mountain's own roof (thick) and stays when a cell is mined
// out; Thin is the roof that Rooms puts over enclosed rooms (docs/design/rooms.md), and what an
// upper floor is to the cell under it (docs/design/levels.md).
enum class Roof : uint8_t { None, Thin, Thick };

// A way between two levels: stairs or a ladder (task M2, docs/design/levels.md). A pawn steps on
// from `low`, the cell in front of its foot on the building's own level, and steps off at `high`,
// the cell beyond its head one level up; the two are side by side seen from above. Things keeps
// these in step with the buildings, and regions link the regions of the two cells.
struct MapRailExit {
    float x = 0.0f, y = 0.0f;        // on the map's edge
    float dirX = 0.0f, dirY = 0.0f;  // outwards
    float ground = 0.0f;             // the top of the ballast there
};

struct LevelLink {
    CellPos low;
    CellPos high;
    Entity building = kNoEntity;
    float length = 0.0f;       // metres from the middle of `low` to the middle of `high`, climbing
    float speedFactor = 1.0f;  // share of its walking speed a pawn keeps on it
    bool wall = false;         // climbed up the face of a wall, not stairs or a ladder (docs/design/climbing.md)
    bool level = false;        // both ends are one place: walked over without a pause (the lair's mouth)

    // What the link costs a path, in metres of flat walking.
    float cost() const { return length / speedFactor; }
};

// How far apart two places are when choosing the nearest target, in square metres: the flat
// distance, and each level between them counts as kLevelDetourM more (ours: the walk round to the
// stairs and up them). Work scanners that look across levels use it (docs/design/levels.md).
inline constexpr float kLevelDetourM = 10.0f;
inline float levelDistSq(float dx, float dy, int levels) {
    const float up = kLevelDetourM * static_cast<float>(levels < 0 ? -levels : levels);
    return dx * dx + dy * dy + up * up;
}

// The rivers a map takes from the world map (docs/design/mapgen.md "Rivers from the world"): how big (RiverSize as a
// number, 0 none) over each of its eight sides (World::kNeighbourDx/Dy order; y 0 is the north side), where along the
// side each crosses (0..1), and the side the water leaves by (-1: no river).
struct MapWorldRiver {
    bool on = false;  // the map has these rivers and no others; off: rivers from the map's own seed
    std::array<uint8_t, 8> size{};
    std::array<float, 8> cross{};
    int out = -1;
};

struct MapSettings {
    int width = 512;   // cells, 1 m each
    int height = 512;  // cells, 1 m each
    uint64_t seed = 0;
    bool flat = false;  // every cell soil at height 0, for tests
    // How much river and how much marsh the biome gets, as multiples of the usual (0: none).
    float river = 1.0f;
    float marsh = 1.0f;
    // Share of a map of 192 m or more that lies in its hill areas; the rest is flat open ground
    // (sneed: about 15% on a flat tile, in a few big patches; docs/design/mapgen.md "Flat ground").
    float hills = 0.15f;
    // Share of a map of 400 m or more under mountain ranges: tall rock that rises from the plain, sometimes as a sheer
    // cliff, with a waterfall or two off its faces (sneed 2026-12-16: 5 to 15% of the world by hilliness;
    // docs/design/mountains.md). 0 here (tests); the Sim sets it from the world tile.
    float mountains = 0.0f;
    // Floating rocks (docs/design/sky-rocks.md): the chance that this map has them (a biome's mapGen.skyRocks) and their
    // rules, borrowed for generation only. None without both.
    float skyRocks = 0.0f;
    const SkyRockRules* skyRules = nullptr;
    // Over 0: a town stands in the air here, on an island with flat ground this far round its middle (docs/design/sky-towns.md).
    float skyTown = 0.0f;
    // The great insect lair (docs/design/insect-lair.md): its rules, borrowed for generation only; none without. `lairAt` in
    // bounds puts its hole there, else a place is looked for.
    const LairRules* lairRules = nullptr;
    CellPos lairAt{-1, -1, 0};
    const TerrainRules* terrainRules = nullptr;  // borrowed for generation only, null for the original land
    // A sea coast (docs/design/coast-farms.md): the way to the sea in degrees (0 = +X, 90 = +Y, north), NaN for none,
    // and the share of the map under sea. Needs the terrain rules ("coast") and a map of 400 m or more.
    float coastDeg = std::numeric_limits<float>::quiet_NaN();
    float coastShare = 0.0f;
    // Coral reefs and their lagoon only where the sea is warm (the tile's yearly mean); a cool coast gets a narrow
    // wading shelf, then the slope down to the sea.
    bool coastReefs = true;
    MapWorldRiver worldRiver{};
    // A tile of the joined world (docs/design/joined-world.md): the ground is this land's, with the map's corner at
    // (landX, landY) on it, and nothing above applies. Borrowed for generation only.
    const OuterLand* land = nullptr;
    int landX = 0;
    int landY = 0;
    // A volcano stands on it (docs/design/volcano.md), over whatever the generator has made there. A joined tile's comes with `land`.
    VolcanoShape volcano{};
    std::shared_ptr<const MapPlan> plan{};  // the hand-planned map, for the one start location; null on every other map
};

// The hill share for a world tile's hilliness (ours: sneed's 15% for flat, a little more for hillier tiles).
COLONY_API float mapHillShare(int hilliness);
// The mountain share for a world tile's hilliness (sneed: 5% on a flat tile up to 15% on a mountainous one).
COLONY_API float mapMountainShare(int hilliness);

// A waterfall off a mountain's face (docs/design/mountains.md "Waterfalls"), made with the map. A stream runs down
// the rock from `path` front to back (metres, on the rock's top), leaves the lip (the last point) and falls `drop`
// metres into the plunge pool dug at the foot of the face. Cosmetic in the sim apart from the pool, which is real
// water at the water table; Unreal draws the stream, the falling sheet, spray and sound.
struct Waterfall {
    float x = 0.0f, y = 0.0f;    // the lip, metres (on the face, the middle of the fall)
    float nx = 0.0f, ny = 0.0f;  // the face's outward direction (unit, along x or y)
    float topM = 0.0f;           // the lip's height
    float bottomM = 0.0f;        // the pool's surface
    float widthM = 0.0f;         // how wide the falling sheet is
    float poolX = 0.0f, poolY = 0.0f, poolRadiusM = 0.0f;
    std::vector<std::array<float, 3>> path;  // the stream over the rock, source to lip (x, y, z in metres)
};

// A sea coast along one side of the map (docs/design/coast-farms.md): dunes, beach or rocky shore, a shallow lagoon,
// a reef crest broken by passes, then the reef's fore slope down to deep sea. Plain numbers from TerrainRules "coast"
// and the world tile, and analytic, so the land past the edge (MapGenField) goes on with the same shore.
enum class CoastZone : uint8_t { Inland, Back, Dune, Beach, Wrack, Lagoon, ReefCrest, ForeReef, Deep };

struct COLONY_API MapCoast {
    bool on = false;
    uint64_t seed = 0;
    float dirX = 0.0f, dirY = 0.0f;  // unit vector from the map's middle toward the sea
    float midX = 0.0f, midY = 0.0f;
    float shoreAt = 0.0f;  // metres from the middle, along dir, to the mean shoreline
    float waterTable = 0.0f;
    // Shape, metres (TerrainRules "coast").
    float bayM = 0.0f, baySpanM = 1.0f, coveM = 0.0f, coveSpanM = 1.0f;
    float beachMinM = 0.0f, beachMaxM = 0.0f, beachTopM = 0.0f, foreshoreGrade = 0.06f, backM = 1.0f, backGrade = 0.0f;
    float duneM = 0.0f, duneWidthM = 1.0f, duneSpanM = 1.0f;
    float wrackM = 0.0f;
    float lagoonMinM = 0.0f, lagoonMaxM = 0.0f, lagoonDepthMinM = 0.0f, lagoonDepthMaxM = 0.0f;
    float reefMinM = 0.0f, reefMaxM = 0.0f, reefDepthM = 0.0f, reefPassSpanM = 1.0f, reefPassShare = 0.0f;
    float foreGrade = 0.0f, seaDepthM = 0.0f, rockyShare = 0.0f, rockySpanM = 1.0f, widthSpanM = 1.0f;

    struct Here {
        float s = 0.0f;  // metres seaward of the shoreline (negative inland)
        float beachW = 0.0f, lagoonW = 0.0f, reefW = 0.0f, lagoonDepth = 0.0f, dune = 0.0f;
        bool reef = false;   // a reef crest here (false in a pass)
        bool rocky = false;  // a rocky stretch of shore: narrow beach, rocks
        float reefAmt = 0.0f, rockyAmt = 0.0f;  // 0..1, fading in and out along the shore
        CoastZone zone = CoastZone::Inland;
    };
    Here at(float x, float y) const;
    // The ground at a point with the coast laid on, given the land's own ground there.
    float ground(const Here& h, float land) const;
};
// A map's coast from the rules' shape, the way to the sea (degrees, NaN for none) and the share of the map under sea.
COLONY_API MapCoast mapCoastFor(const MapCoast& shape, float deg, float share, float keepMiddleM, int width, int height, uint64_t seed,
                                 bool reefs = true, float coolShelfShare = 0.3f);

// The map generator's own country at any point, on the map or far off it (sneed 2026-12-07; docs/design/outer-land.md
// "Regions"): the plain, hills, bare rock tops, lakes and beaches generateFlatLand makes, from the same noise and this
// map's own thresholds, so the land past the edge goes on as more of this map's kind of land with no seam. Rivers,
// wetlands, roads and everything on the ground (ore, ruins, plants) are the map's alone. Made by Map::genField; plain
// numbers, so it can be sampled from any thread.
struct MapGenLand {
    float ground = 0.0f;  // metres, as Map::groundHeight
    float rise = 0.0f;    // metres of hill over the plain
    float rock = 0.0f;    // 0..1: bare rock (1 where the map would have a Rock cell), smoothed over a metre of rise
    float mountainM = 0.0f;  // metres a mountain range's rock stands over `ground` (0 off the ranges)
    float waterTable = 0.0f;
    Terrain terrain = Terrain::Soil;
};
class COLONY_API MapGenField {
public:
    bool valid() const { return valid_; }
    MapGenLand at(double x, double y) const;

private:
    friend class Map;
    bool valid_ = false;
    uint64_t seed_ = 0;
    float midX_ = 0.0f;
    float midY_ = 0.0f;
    float hillAtMap_ = 0.0f;
    float lakeAtMap_ = 0.0f;
    float rockAtMap_ = 0.0f;
    float farHillAt_ = 0.0f;
    float farLakeAt_ = 0.0f;
    float farRockAt_ = 0.0f;
    float mountains_ = 0.0f;
    float mtnAtMap_ = 0.0f;
    float farMtnAt_ = 0.0f;
    float mtnAngle_ = 0.0f;
    float width_ = 0.0f;
    float height_ = 0.0f;
    MapCoast coast_;
    std::shared_ptr<const MapPlan> plan_;
};

// The map grid: one flat array per layer, generated from a seed.
//
// The ground (level 0) is stored whole. Levels 1 to kLevels - 1 stack kLevelHeightM above it and
// are stored sparsely, in 16 m chunks made when something is first built there, so empty sky costs
// nothing (docs/design/levels.md). A cell on an upper level is Air until an upper floor is laid on
// it; then it can be walked and built on like ground, and is the roof of the cell below.
//
// The map owns its regions and tells them when a cell's passage changes. It can't be copied or
// moved, because its regions point back at it.
// Where it burns on the ground, for finding a way round (fire.md "Going round a fire"). Kept by Fire, cell by cell.
struct FireLayer {
    static constexpr uint8_t kAlight = 0x80;
    static constexpr uint8_t kMolten = 0x40;  // lava, or rock still glowing (docs/design/volcano.md): nobody walks there if there is any other way
    static constexpr float kMoltenCost = 4000.0f;
    // RimWorld's path cost of a cell with a fire and of one beside a fire (each), 1000 and 150 ticks, over the 13 of a step.
    static constexpr float kAlightCost = 1000.0f / 13.0f;
    static constexpr float kBesideCost = 150.0f / 13.0f;
    std::vector<uint8_t> cells;  // by cell index: kAlight, plus how many of its neighbours are alight
    size_t alight = 0;
    size_t molten = 0;
    uint64_t changes = 0;
    float cost(size_t index) const {
        const uint8_t c = cells[index];
        return c == 0 ? 0.0f : ((c & kAlight) != 0 ? kAlightCost : 0.0f) + ((c & kMolten) != 0 ? kMoltenCost : 0.0f) + kBesideCost * static_cast<float>(c & 0x0F);
    }
};

class COLONY_API Map {
public:
    explicit Map(const MapSettings& settings);
    ~Map();
    Map(const Map&) = delete;
    Map& operator=(const Map&) = delete;

    // Levels the map can hold: the ground and the upper levels above it.
    static constexpr int kLevels = 4;
    // The tops of the floating rocks (docs/design/sky-rocks.md) are one level more, on maps that have them: real ground
    // with its own height per cell, hung far over everything. Nothing leads there from the storeys below, and nothing is
    // built up to it. kAllLevels sizes whatever is kept by level.
    static constexpr int kSkyLevel = kLevels;
    // The great insect lair (docs/design/insect-lair.md) is another, on maps that have it: its floors, far under the
    // ground. One walks onto it from the ground at its mouth, where both levels lie at one height (levelAcross).
    static constexpr int kDeepLevel = kLevels + 1;
    static constexpr int kAllLevels = kLevels + 2;
    // How far each level is above the one below, in metres (ours: RimWorld has no levels).
    static constexpr float kLevelHeightM = 3.0f;
    // Side of an upper-level storage chunk, in cells; the same as a region block.
    static constexpr int kUpperChunk = 16;

    uint64_t seed() const { return seed_; }
    uint8_t runoff(CellPos c) const {
        return runoff_.empty() || !onGround(c) ? 0 : runoff_[static_cast<size_t>(index(c))];
    }
    // One timestamp per 16 m ground block. Independent readers can catch up without consuming events.
    uint64_t terrainRevision() const { return terrainRevision_; }
    const std::vector<uint64_t>& terrainBlocks() const { return terrainBlocks_; }
    int width() const { return width_; }
    int height() const { return height_; }
    int levels() const { return levels_; }
    // The floating rocks: empty() on a map without them.
    const SkyRocks& skyRocks() const { return *sky_; }
    // The volcano this land was made with, in this map's metres (volcano.md); its middle may lie far off the map.
    const VolcanoShape& volcano() const { return volcano_; }
    bool hasSkyLevel() const { return !skyTerrain_.empty(); }
    // The insect lair: empty() on a map without one.
    const InsectLair& lair() const { return *lair_; }
    bool hasDeepLevel() const { return !deepTerrain_.empty(); }
    // The level one is on after a step from (x0, y0) to (x1, y1) on `level`: the ground and the lair change over in the
    // middle of the mouth, everywhere else it stays. For everything that moves or flies without a path.
    int levelAcross(float x0, float y0, float x1, float y1, int level) const;
    // The same by where one stands, for bodies: in the mouth the outer half is the ground, the inner half the lair.
    int levelStanding(float x, float y, int level) const;
    // A raised floor of the land itself, over its streets (docs/design/city-layers.md): walked on like an upper floor, but nobody built
    // it, it is in no save (the land makes it again) and nobody takes it up. All of it is on level kRaisedLevel.
    static constexpr int kRaisedLevel = 3;
    // It lies kLevelHeightM * kRaisedLevel over the ground of the map's first cell, whatever is under it.
    void layRaised(CellPos c);
    // A step of a stair: the ground of the cell stays as it is, one stands `height` over the map's first cell in its middle and
    // that much more a metre further along x and y.
    void layStair(CellPos c, float height, float alongX, float alongY);
    bool isRaised(CellPos c) const { return c.level == kRaisedLevel && !raised_.empty() && inBounds(c) && (raised_[static_cast<size_t>(c.y * width_ + c.x)] & 1) != 0; }
    // True where one stands on that floor or on a stair up to it: there `heightAt` is the height of the feet, not the land's own.
    bool standsRaised(float x, float y, int level) const {
        return !raised_.empty() && x >= 0.0f && y >= 0.0f && x < static_cast<float>(width_) && y < static_cast<float>(height_) && (level == 0 || level == kRaisedLevel) &&
               (raised_[static_cast<size_t>(static_cast<int>(y) * width_ + static_cast<int>(x))] & (level == 0 ? 8 : 1)) != 0;
    }
    // Where a stair whose ground climbs to that floor meets it: `top` on the ground beside `floor` on the raised level. One walks on
    // from the one to the other; under `floor` nobody can stand.
    void joinRaised(CellPos top, CellPos floor);
    // Metres between two places as sound carries and insects count it: straight, or through the lair's mouth when one of them
    // is under the ground and the other isn't.
    float apart(float x0, float y0, int level0, float x1, float y1, int level1) const;
    // A cell of the mouth on the level it does not belong to: nobody has business there, but a body crossing over fits.
    bool mouthCell(CellPos c) const;
    // Where the line between two points on the ground and in the lair passes through the mouth, 0..1 along it. False if it
    // does not.
    bool throughMouth(float x0, float y0, float x1, float y1, float& t) const;
    // Ground under the open sky: level 0, and the floating tops. What keeps one entry per cell of it (floors, light,
    // felled trees) goes by `surfaceIndex`: the ground's cells first, then the tops'; -1 for a storey or off the map.
    bool surface(CellPos c) const { return inBounds(c) && (c.level == 0 || (c.level == kSkyLevel && hasSkyLevel())); }
    int surfaceIndex(CellPos c) const { return surface(c) ? index(c) + (c.level == 0 ? 0 : width_ * height_) : -1; }
    CellPos surfaceCell(int i) const {
        const int ground = width_ * height_;
        return i < ground ? cellAt(i) : cellAt(i - ground, kSkyLevel);
    }
    int surfaceCells() const { return width_ * height_ * (hasSkyLevel() ? 2 : 1); }

    // Made ground on a floating top (docs/design/sky-rocks.md "Building on the tops"): the rock isn't dug, stone and earth
    // are laid on it until what is built stands level. `skyNatural` is the rock's own height at a corner, `skyBase` the
    // height a cell was made level at; NaN where there is none.
    float skyNatural(int corner) const;
    float skyBase(CellPos c) const;
    // The highest corner of the rock itself in a cell of a top.
    float skyCellTop(CellPos c) const;
    // Fills the cells up to `base` metres (whole centimetres). A corner of the rock that stands higher stays as it is.
    void fillSky(const std::vector<CellPos>& cells, float base);
    // Every corner made higher (corner, centimetres) and every cell made level (cell index, centimetres), for saves and drawing.
    struct SkyFill {
        std::map<int, int> corners;
        std::map<int, int> cells;
    };
    const SkyFill& skyFill() const { return skyFill_; }
    uint64_t skyFillChanges() const { return skyFillChanges_; }
    // Puts back a save's. False, changing nothing, if a corner or cell isn't on a top.
    bool restoreSkyFill(const SkyFill& fill);
    // The passage of a cell of a top whose tree was felled (or stands again).
    void setSkyTree(CellPos c, bool standing);
    // The level to read heights at for someone's feet where only the ground and the floating tops matter.
    static constexpr int footLevel(int level) { return level >= kSkyLevel ? level : 0; }
    // Whether something on level `a` can meet something on level `b` by their true heights: always on one level, and
    // between the floating tops and whatever flies or stands below them.
    static constexpr bool levelsMeet(int a, int b) {
        return a == b || ((a == kSkyLevel || b == kSkyLevel) && a != kDeepLevel && b != kDeepLevel);
    }
    // The level a blast or a fall at a height belongs to: the floating top's when it is by one, else `level` as it was.
    int levelNear(float x, float y, float z, int level) const;
    // False where a floating rock hangs over the point: nothing comes down from the sky there.
    bool openToSky(float x, float y) const;
    // Puts a floating top's cell down by hand (tests and test scenes): ground of a kind at a height.
    void setSkyCell(CellPos c, Terrain terrain, float metres);
    bool inBounds(CellPos c) const {
        return c.level >= 0 && (c.level < kLevels || levelThere(c.level)) && c.x >= 0 && c.y >= 0 && c.x < width_ && c.y < height_;
    }
    // Whether this map has the floating tops, or the lair: either can be there without the other.
    bool levelThere(int level) const { return level == kSkyLevel ? hasSkyLevel() : level == kDeepLevel && hasDeepLevel(); }
    // In bounds and on the ground level. Systems that only know the ground so far (plants, zones,
    // filth, lights, cover...) use this instead of inBounds (docs/design/levels.md).
    bool onGround(CellPos c) const { return c.level == 0 && inBounds(c); }
    // Index of the cell within its level's layers. The cell must be in bounds.
    int index(CellPos c) const { return c.y * width_ + c.x; }
    CellPos cellAt(int index, int level = 0) const { return CellPos{index % width_, index / width_, level}; }

    // Placeholder until terrain defs: water and rock can't be walked or built on, and neither can
    // the air of an upper level with no floor laid.
    // Deep water can be walked where a bridge deck spans it (docs/design/roads-bridges.md).
    bool groundWalkable(CellPos c) const {
        const Terrain t = terrain(c);
        return t != Terrain::Rock && t != Terrain::Air && (t != Terrain::Water || hasDeck(c));
    }
    // Pawns can stand here: in bounds, walkable ground and no building that blocks movement.
    bool walkable(CellPos c) const { return inBounds(c) && groundWalkable(c) && passage(c) != Passage::Blocked; }
    // On a generated map of 192 m or more: the cell is in one of the hill areas (its ground stands
    // over kHillGroundM; the plain lies 15 to 17 m up). Always false on smaller and flat maps.
    static constexpr float kHillGroundM = 18.0f;
    // Water deeper than this off the map can't be waded (outland.md); ours.
    static constexpr float kOuterDeepWaterM = 1.1f;
    bool hillGround(CellPos c) const {
        return std::min(width_, height_) >= 192 && !std::isnan(waterTable_) && onGround(c) &&
               groundHeight_[static_cast<size_t>(index(c))] > kHillGroundM;
    }
    // A walkable cell with a door in it.
    bool isDoor(CellPos c) const { return walkable(c) && passage(c) == Passage::Door; }
    // A walkable ground cell with a fence or a fence gate in it (docs/design/husbandry.md, Fences): people step over
    // it, animals can't. Kept up to date by Things with the building layer.
    bool isFence(CellPos c) const {
        return c.level == 0 && !fence_.empty() && inBounds(c) && fence_[static_cast<size_t>(index(c))] != 0 && walkable(c);
    }
    // A fence gate (a fence cell that is a gate): a tame animal outside its pen is let in through it.
    bool isFenceGate(CellPos c) const { return isFence(c) && fence_[static_cast<size_t>(index(c))] == 2; }
    // What an animal can't walk into: a door (animals don't open doors) or a fence.
    bool blocksAnimals(CellPos c) const { return isDoor(c) || isFence(c); }
    // `kind` 0 clears the cell, 1 is a fence, 2 a fence gate.
    void setFence(CellPos c, int kind);

    // Tree trunks (docs/design/structure-damage.md "Trees in the way"): the ground layer of standing trunks that walkers
    // steer round and paths avoid. Plants keeps it up to date (Plants::attachTrunks); nothing else should call setTrunk.
    // A trunk stands at plantSpot(cell) with its radius in metres (0 clears the cell; kept to the centimetre).
    // True if the stored radius changed.
    bool setTrunk(CellPos c, float radius);
    // A solid that is not a plant (a wreck, a cave column) standing where plants put trunks: the cell's trunk is never
    // thinner than this. Set once when the map is made (Procgen::placeSolids).
    void setStandingSolid(CellPos c, float radius);
    // Broken away again: walkers and paths go through.
    void clearStandingSolid(CellPos c);
    bool hasStandingSolid(CellPos c) const { return c.level == 0 && inBounds(c) && standing_.count(index(c)) != 0; }

    // What breaks underground (docs/design/insect-lair.md "Everything breaks"). `digDeep` opens a wall cell of the insect
    // lair: floor to stand on, and the earth behind it turns to wall. False if it is no wall.
    bool digDeep(CellPos c);
    // Whether a wall cell of the lair may be opened: not what holds up the way in, nor right under the ground.
    bool canDigDeep(CellPos c) const;
    void breakLairProp(size_t prop);
    // How badly blasts and picks have scarred a cell of a cave or of the lair, 0 to 255: from kScarLoose on, what hung or
    // lay there loose is gone. Kept for the ground and the lair; saved.
    static constexpr int kScarLoose = 128;
    uint8_t scar(CellPos c) const;
    void addScar(CellPos c, int amount);
    const std::map<int, uint8_t>& scars() const { return scars_; }  // cell index, the lair's after the ground's
    bool restoreScars(const std::map<int, uint8_t>& scars);

    bool hasTrunk(CellPos c) const {
        return c.level == 0 && !trunk_.empty() && inBounds(c) && trunk_[static_cast<size_t>(index(c))] != 0;
    }
    // The trunk in a ground cell: where it stands and its radius, metres. False where there is none.
    bool trunkAt(CellPos c, float& x, float& y, float& radius) const {
        if (!hasTrunk(c)) {
            return false;
        }
        plantSpot(index(c), c.x, c.y, x, y);
        radius = static_cast<float>(trunk_[static_cast<size_t>(index(c))]) * 0.01f;
        return true;
    }
    // Raw trunk layer of the ground (radius in cm, 0 none) for the pathfinder's inner loop; null while there are none.
    const uint8_t* groundTrunks() const { return trunk_.empty() ? nullptr : trunk_.data(); }
    size_t trunkCount() const { return trunkCount_; }
    // The fires' layer, null while nothing is alight; and a number that goes up with every fire that starts or goes out.
    void setFireLayer(const FireLayer* layer) { fireLayer_ = layer; }
    const FireLayer* fireLayer() const { return fireLayer_ != nullptr && fireLayer_->alight + fireLayer_->molten > 0 ? fireLayer_ : nullptr; }
    uint64_t fireChanges() const { return fireLayer_ != nullptr ? fireLayer_->changes : 0; }
    // Steps out of a ground cell too tight between trunks for a walker (Movement.h refreshTrunkSteps): bit d for the step
    // to the neighbour (kStepDx[d], kStepDy[d]). Null while there are none. The pathfinder makes them dear.
    static constexpr int kStepDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static constexpr int kStepDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    const uint8_t* groundTightSteps() const { return tight_.empty() ? nullptr : tight_.data(); }
    uint8_t tightSteps(CellPos c) const {
        return c.level == 0 && !tight_.empty() && inBounds(c) ? tight_[static_cast<size_t>(index(c))] : uint8_t{0};
    }
    void setTightSteps(CellPos c, uint8_t steps);
    // Where in its cell a plant stands: the cell's centre moved up to 0.35 m each way by a hash of the cell's index.
    // Unreal draws the plant there (TerrainSubsystem, through Plants::stemPoint), so trunks and drawn trees agree.
    static void plantSpot(int cellIndex, int x, int y, float& px, float& py);

    // Height in metres of what a pawn stands on in the cell: the ground on level 0, the ground
    // plus kLevelHeightM per level above it (an upper floor runs parallel to the ground under it).
    // The cell must be in bounds.
    float groundHeight(CellPos c) const {
        if (c.level >= kSkyLevel) {
            return c.level == kSkyLevel ? skyHeight(c) : deepHeight(c);
        }
        return groundHeight_[static_cast<size_t>(index(c))] + static_cast<float>(c.level) * kLevelHeightM;
    }
    Terrain terrain(CellPos c) const {
        if (c.level == 0) [[likely]] {
            return terrain_[static_cast<size_t>(index(c))];
        }
        if (c.level >= kSkyLevel) {
            const std::vector<Terrain>& own = c.level == kSkyLevel ? skyTerrain_ : deepTerrain_;
            return own.empty() ? Terrain::Air : own[static_cast<size_t>(index(c))];
        }
        const UpperChunk* chunk = upperChunk(c);
        return chunk != nullptr && chunk->floor[upperSlot(c)] != 0 ? Terrain::UpperFloor : Terrain::Air;
    }
    // Moves one corner of the ground for good, a blast's hollow (Meteors.h): kept with a save and drawn again like levelled ground.
    void dent(CellPos corner, float metres);
    // Changes a cell's ground (mining turns Rock into RoughStone). Regions and cover are told when
    // that changes what can be walked or seen through. Does not touch the ground height. Ground
    // level only: upper floors are laid with setUpperFloor.
    void setTerrain(CellPos c, Terrain terrain);
    // The ground's height at a cell's corner is another from now on, for good (lava that has gone hard: volcano.md). Saved, as
    // whole centimetres, with the ground building has levelled.
    void raiseGround(CellPos c, float metres);
    // Sets a ground cell's height in metres (tests that need a hill; the map generator makes the real ones). Cover is told.
    void setGroundHeight(CellPos c, float metres);
    // Height in metres at any point of a level: THE ground, the one everything stands on and the terrain mesh is drawn
    // from. The heights kept at the grid corners (corner (x, y) is the point x metres by y metres) only steer it: open
    // ground is one smooth curve through its neighbourhood (GroundCurve.h, docs/design/smooth-ground.md) with no points and
    // no straight edges, and firm ground (setFirm) keeps the corners' own heights with flat faces between them, so built
    // floors and dug edges stay sharp. So a corner's own height (groundHeight) can lie some centimetres off the ground.
    // Clamped to the map.
    // Off the map, with the land outside attached (setOuterLand), it is the outer land's ground (docs/design/outland.md).
    float heightAt(float x, float y, int level = 0) const;
    // The ground itself at a point, under any bridge; clamped to the map.
    float landHeight(float x, float y) const;

    // Why a ground cell is firm: its ground is made, not grown (docs/design/smooth-ground.md).
    enum Firm : uint8_t {
        kFirmBuilt = 1,     // a building stands on it (setBuilding)
        kFirmLevelled = 2,  // dug or planned to a base (levelling.md, earthworks.md)
        kFirmFloor = 4,     // a floor or a paved road is laid on it (Floors)
        kFirmWorks = 8,     // the railway's bed, the insect lair's mouth
    };
    void setFirm(CellPos c, Firm why, bool on);
    bool firm(CellPos c) const { return c.level == 0 && inBounds(c) && firm_[static_cast<size_t>(index(c))] != 0; }
    // The ground's own shape round a cell can't be told from flat faces (within `slackM`): a coarse mesh will do.
    bool plainGround(CellPos c, float slackM) const;
    // Every corner round which the ground changed its shape since the map was made, in order (one can come more than once):
    // a height moved, or ground became firm or open. The surface changed at most two cells away from it. Unreal redraws.
    const std::vector<uint32_t>& reshapedCorners() const { return reshapeLog_; }

    // The land past the map's edge (docs/design/outland.md): the Sim attaches its OuterLand on maps of 192 m or more, with
    // how far past the edge people may go. Null (and nothing outside) on smaller maps.
    // Where the railway leaves the map (Railway.cpp), so that the land outside carries it on.
    void setRailExits(std::vector<MapRailExit> exits) { railExits_ = std::move(exits); }
    const std::vector<MapRailExit>& railExits() const { return railExits_; }
    // The railway's own ground, by cell: its bed, platforms and the strip beside them (RailGround in Railway.h, 0 for none).
    // Whoever puts something on a new map keeps off it.
    void setRailGround(std::vector<uint8_t> ground);
    bool onRailway(CellPos c) const { return c.level == 0 && !railGround_.empty() && railGround_[static_cast<size_t>(index(c))] != 0; }
    // On the ballast or a platform, not only beside it.
    bool onRailBed(CellPos c) const { return onRailway(c) && railGround_[static_cast<size_t>(index(c))] < 3; }
    // The same for a highway (Highway.cpp): its paving and the shoulders beside it.
    void setHighwayGround(std::vector<uint8_t> ground);
    bool onHighway(CellPos c) const { return c.level == 0 && !highwayGround_.empty() && highwayGround_[static_cast<size_t>(index(c))] != 0; }
    void setOuterLand(const OuterLand* outer, float reachM) {
        outer_ = outer;
        outerReach_ = reachM;
    }
    const OuterLand* outerLand() const { return outer_; }
    float outerReach() const { return outer_ != nullptr ? outerReach_ : 0.0f; }
    // True for a point off the map but within the reach past its edge (and land is attached).
    bool inOuterReach(float x, float y) const;
    // True if a ground cell off the map can be stood in: within reach, not deep water, no tree trunk (OuterLand::treeAt).
    bool outsideOpen(int x, int y) const;
    // Ground-column shorthands for code that only reads the ground surface (the terrain mesh).
    float groundHeight(int x, int y) const { return groundHeight(CellPos{x, y, 0}); }
    Terrain terrain(int x, int y) const { return terrain(CellPos{x, y, 0}); }

    // Upper floors (docs/design/levels.md). True if the cell is on an upper level and has a floor.
    bool upperFloor(CellPos c) const { return c.level > 0 && terrain(c) == Terrain::UpperFloor; }
    // True if the cell one level up has an upper floor: that floor is this cell's roof.
    bool floorAbove(CellPos c) const {
        return c.level + 1 < kLevels && upperFloor(CellPos{c.x, c.y, c.level + 1});
    }
    // Lays or takes up the floor of an upper-level cell, with no checks of support or of what
    // stands on it (UpperFloors does those). False for a cell off the map or on the ground.
    bool setUpperFloor(CellPos c, bool floor);
    // True if the cell's layers are stored: always on the ground, on an upper level only once
    // something was built in its 16 m chunk. Regions skip chunks that aren't.
    bool hasUpperChunk(CellPos c) const { return c.level == 0 || (inBounds(c) && upperChunk(c) != nullptr); }
    // The look of an upper floor (sneed 2026-12-13, the vehicle workshop's grating decks and roof tiles): the def that
    // laid it when that def has `building.floorStyle`, else none (a plain ceiling). Set by Construction when the floor
    // is built; taken away with the floor.
    DefId upperFloorStyle(CellPos c) const;
    // False if the cell has no upper floor or the map already knows 254 styles.
    bool setUpperFloorStyle(CellPos c, DefId style);
    // Every upper floor, by level then row, and how many times one was laid or taken up.
    std::vector<CellPos> upperFloorCells() const;
    // Every cell upstairs with a building in it, in the same order: a wall's upper storey has no floor under it.
    std::vector<CellPos> upperBuildingCells() const;
    uint64_t upperFloorChanges() const { return upperFloorChanges_; }
    // Hash of the upper floors, for Sim::stateHash; cheap, it only visits chunks that exist.
    uint64_t upperFloorHash() const;

    // Stairs and ladders (docs/design/levels.md), sorted by `low` then `high` (row order, levels
    // first). Adding or removing one tells the regions at both ends.
    void addLevelLink(const LevelLink& link);
    void removeLevelLinks(Entity building);
    const std::vector<LevelLink>& levelLinks() const { return levelLinks_; }
    // The link with `a` at one end and `b` at the other, either way round; null if none.
    const LevelLink* levelLinkBetween(CellPos a, CellPos b) const;
    // Whether any stairs, ladder or wall climb starts or ends in the cell (a quick test before a scan).
    bool linkAt(CellPos c) const { return linkCells_.count(linkCellKey(c)) != 0; }
    // The cell is over stairs or a ladder (the building one level down climbs: sneed 2026-12-07, stairs poke a hole in
    // the ceiling). No ceiling goes there, and the open air of a stairwell doesn't open an upper room to the sky.
    bool stairwell(CellPos c) const;

    // Wall climbing (docs/design/climbing.md): with a speed above 0, the outside face of every
    // full-height wall is a climb from the cell in front of it, under open air, up to the upper floor
    // laid over the wall: a LevelLink with `wall` set, `length` metres long at `speedFactor` of walking.
    // The links follow walls, floors and ground as they change. 0 (the default) climbs no walls.
    void setWallClimb(float speedFactor, float length);
    float wallClimbSpeed() const { return wallClimbSpeed_; }

    // Building layer: the building covering each cell, kNoEntity if none. Kept up to date by
    // Things when buildings spawn and despawn; nothing else should call the setters.
    Entity buildingAt(CellPos c) const {
        if (c.level == 0) [[likely]] {
            return building_[static_cast<size_t>(index(c))];
        }
        const UpperChunk* chunk = upperChunk(c);
        return chunk != nullptr ? chunk->building[upperSlot(c)] : kNoEntity;
    }
    // `obstacleDm` is how tall the building is for sight and cover (see Cover.h); 0 for a
    // building that is neither.
    void setBuilding(CellPos c, Entity building, Passage passage, uint8_t obstacleDm = 0);
    void clearBuilding(CellPos c);
    // Changes only the height for sight and cover of the building in a cell; a door does it when it
    // opens (it stops blocking sight) and closes (docs/design/rooms.md).
    void setObstacle(CellPos c, uint8_t obstacleDm);
    Passage passage(CellPos c) const {
        if (c.level == 0) [[likely]] {
            return passage_[static_cast<size_t>(index(c))];
        }
        const UpperChunk* chunk = upperChunk(c);
        return chunk != nullptr ? chunk->passage[upperSlot(c)] : Passage::Open;
    }
    // How tall what stands in the cell is for sight and cover, in decimetres above the ground
    // (docs/design/cover.md). Rock is always the tallest value, 255, which blocks everything.
    uint8_t obstacleDm(CellPos c) const {
        if (c.level == 0) [[likely]] {
            return terrain_[static_cast<size_t>(index(c))] == Terrain::Rock ? uint8_t{255}
                                                                            : obstacle_[static_cast<size_t>(index(c))];
        }
        if (c.level >= kSkyLevel && terrain(c) == Terrain::Rock) {
            return 255;
        }
        const UpperChunk* chunk = upperChunk(c);
        return chunk != nullptr ? chunk->obstacle[upperSlot(c)] : uint8_t{0};
    }

    // Raw passage layer of the ground, indexed by `index`, for the pathfinder's inner loop. Upper
    // levels have no whole layer; there the pathfinder asks the regions which cells are doors.
    const Passage* groundPassage() const { return passage_.data(); }
    // Counts up every time a building is set or cleared in any cell, so a system that reads the
    // building layer can tell its picture is stale (Rooms).
    uint64_t buildingChanges() const { return buildingChanges_; }
    // Counts a change to a building that keeps its cells (a window cut in a wall): the light is worked out again.
    void noteBuildingChange() { ++buildingChanges_; }

    // Steam geysers (ground level): a geothermal generator over one makes power (docs/design/power.md).
    // Map generation (S8) places them from the seed; they are not saved, so whoever places them must do
    // it again the same way after a load.
    void setGeyser(CellPos c, bool present);
    // Moving water (ground level): water cells of a river. A watermill is built on these and nowhere
    // else, and a moisture pump leaves them alone. The world's river (carveWorldRiver) marks its cells; the older
    // rivers (carveRivers) never did, so that a pump's work in an old save stays as it was. Not saved, like geysers.
    void setFlowing(CellPos c, bool present);
    bool flowing(CellPos c) const {
        return c.level == 0 && inBounds(c) && !flowing_.empty() && flowing_[static_cast<size_t>(index(c))] != 0 &&
               terrain(c) == Terrain::Water;
    }
    // Bridge decks (docs/design/roads-bridges.md): a ground cell of water, marsh or mud with a bridge built over it.
    // The deck is a flat walking surface kDeckLiftM above the water (or the cell's highest corner, if that is higher):
    // heightAt gives the deck's height there, so pawns walk on it dry and shots and blasts meet it; deep water under a
    // deck can be walked. Things lays and lifts decks with the bridge buildings; nothing else should call these.
    static constexpr float kDeckLiftM = 0.25f;  // ours
    bool hasDeck(CellPos c) const {
        return c.level == 0 && !deck_.empty() && !std::isnan(deck_[static_cast<size_t>(index(c))]);
    }
    // The deck's walking height in metres, NaN where there is none.
    float deckHeight(CellPos c) const {
        return hasDeck(c) ? deck_[static_cast<size_t>(index(c))] : std::nanf("");
    }
    // Where a bridge can be built: a ground cell of shallow water, marsh or mud; `deepRiver` adds the deep water of a
    // river (a heavy bridge), `anyWater` any deep water (the old bridges map generation lays).
    bool bridgeable(CellPos c, bool deepRiver, bool anyWater) const;
    void setDeck(CellPos c);
    // The height a bridge laid here later gets, if it is above its usual one: a railway bridge lies as high as its line does
    // (Railway.cpp). Set again when a game loads, before its bridges are.
    void setDeckHeight(CellPos c, float metres);
    void clearDeck(CellPos c);
    // Every deck (ground cell by index, height in metres) for a save, and one put back at its height once its bridge stands
    // again. A deck keeps the height it was built at when the ground or the water beside it changes later. False off the map.
    std::vector<std::pair<int, float>> decks() const;
    bool restoreDeck(int cell, float metres);
    // Ground cells (by index) whose deck went since the last call, in order; the sim drops what stood on them.
    std::vector<uint32_t> takeLostDecks();
    size_t deckCount() const { return deckCount_; }

    // Dug pools (docs/design/pools.md): a ground cell whose floor was dug out and tiled. Its bottom is a plane, `floor` metres
    // high at the cell's middle and leaning by `slopeX` and `slopeY` a metre; the ground round it, whose edge stands at `rim`,
    // stays as it was. heightAt gives the bottom there. PoolSystem sets and clears these; nothing else should.
    struct PoolFloor {
        float floor = 0.0f;
        float slopeX = 0.0f;
        float slopeY = 0.0f;
        float rim = 0.0f;
        bool operator==(const PoolFloor&) const = default;
    };
    bool hasPool(CellPos c) const { return c.level == 0 && !poolOf_.empty() && poolOf_[static_cast<size_t>(index(c))] != 0; }
    const PoolFloor& poolFloor(CellPos c) const { return pools_[poolOf_[static_cast<size_t>(index(c))] - 1]; }  // only where hasPool
    void setPool(CellPos c, const PoolFloor& pool);
    void clearPool(CellPos c);

    // Water as a surface (docs/design/water.md). The height in metres of the water's surface over a
    // ground cell, NaN where there is none. Lakes, rivers and their shallow rims share one water
    // table on a generated map (kWaterTableShare of the top height, 13.2 m); water put down by hand
    // (tests, flat maps), or above that table, stands kHandDeepM or kHandShallowM over its ground.
    // Marsh has a film kMarshFilmM deep. Upper levels have none.
    static constexpr float kHandDeepM = 2.5f;     // ours
    static constexpr float kHandShallowM = 0.5f;  // ours
    static constexpr float kMarshFilmM = 0.1f;    // ours: ankle-deep standing water in a marsh
    float waterSurface(CellPos c) const;
    // How deep the water is at a point of a level (metres): the cell's surface above the ground
    // under the point (heightAt), 0 where there is no water or the ground stands above it.
    float waterDepthAt(float x, float y, int level = 0) const;
    // The same counting only the rivers' and lakes' fixed water (no flood).
    float fixedWaterDepthAt(float x, float y) const;
    // How fast the water in a ground cell moves, metres per real second at 1x (30 steps), as a vector; zero in lakes,
    // marsh and dry cells. A river flows along its course, fastest in the middle of the channel.
    // Made from the seed with the map, not saved. With a Flood attached, the river's current is routed round whatever
    // stands in it (docs/design/flood.md, River currents): faster through gaps, slack behind piers and walls.
    void flowAt(CellPos c, float& vx, float& vy) const;
    // The river's own current, as the map generator made it (nothing in the way).
    void baseFlowAt(CellPos c, float& vx, float& vy) const {
        if (flow_.empty() || !onGround(c)) {
            vx = 0.0f;
            vy = 0.0f;
            return;
        }
        const size_t i = static_cast<size_t>(index(c)) * 2;
        vx = static_cast<float>(flow_[i]) * 0.01f;
        vy = static_cast<float>(flow_[i + 1]) * 0.01f;
    }
    // Sets a ground cell's flow, metres per real second at 1x (tests; the map generator sets the rivers').
    void setFlow(CellPos c, float vx, float vy);
    bool hasFlow() const { return !flow_.empty(); }
    // Moving water (docs/design/flood.md): the Sim attaches its Flood, which the map tells about every cell whose ground,
    // terrain, building or door changes, and whose water waterDepthAt counts. Null: only the fixed water.
    void setFlood(Flood* flood) { flood_ = flood; }
    const Flood* flood() const { return flood_; }
    // The water table's height in metres; NaN on a flat map.
    float waterTable() const { return waterTable_; }
    // Sets the water table by hand (tests; the map generator sets a generated map's).
    void setWaterTable(float metres) { waterTable_ = metres; }
    // Where a building can stand: walkable ground, or for a building made for moving water, moving water.
    bool groundBuildable(CellPos c, bool onFlowingWater) const {
        return onFlowingWater ? flowing(c) : groundWalkable(c);
    }
    // A moisture pump turns a water cell into soil. The cells it dried are kept (in order), because the
    // terrain is made again from the seed on loading and `restoreDried` puts them back.
    void dryWater(CellPos c);
    const std::vector<uint32_t>& dried() const { return dried_; }
    void restoreDried(const std::vector<uint32_t>& cells);
    // Level ground for structures (docs/design/levelling.md). A building or floor on the ground digs out
    // or fills its footprint to one height, its "base": the lowest corner under it rounded to
    // kLevelStepM, or the base of a structure beside it when that is within kLevelJoinM, so joined
    // walls share one base and their tops line up. An enclosed, roofed room is levelled to its walls'
    // base. A corner that a cell with another base also touches is left alone (it ramps between the two).
    static constexpr float kLevelStepM = 0.25f;
    static constexpr float kLevelJoinM = 1.0f;
    bool levelled(CellPos c) const {
        return c.level == 0 && inBounds(c) && !levelBase_.empty() && !std::isnan(levelBase_[static_cast<size_t>(index(c))]);
    }
    bool anyLevelled() const { return !levelBase_.empty(); }
    // The base a levelled ground cell was dug to; NaN if it was never levelled.
    float levelBase(CellPos c) const;
    // Levels a footprint on the ground (nothing above it) and returns its base, NaN off the ground.
    // `atLeast` (NaN: none) is the lowest base it may take: a town beside a river stays over the water table.
    float levelGround(CellRect rect, float atLeast = std::numeric_limits<float>::quiet_NaN());
    // Levels the given ground cells to `base`.
    void levelCells(const std::vector<CellPos>& cells, float base);
    // Earthworks (docs/design/earthworks.md): planning ground sets the cells' bases at once (so later plans
    // join them) but moves no corner; each corner that must move gets a target, and pawns dig or fill it
    // one unit (kEarthUnitM up or down) at a time with digEarth. levelGround/levelCells still level at once
    // (map generation, scenarios, dev floors) and drop any target on the corners they move.
    static constexpr float kEarthUnitM = 0.25f;
    // Like levelGround, but only plans: returns the base, NaN off the ground.
    float planGround(CellRect rect);
    // Plans the given ground cells to `base`.
    void planCells(const std::vector<CellPos>& cells, float base);
    // The lowest and highest corner under a footprint (for "too steep" and the earthworks limits).
    void cornerRange(CellRect rect, float& lowest, float& highest) const;
    // A corner of the cell waits for earthworks.
    bool earthPending(CellPos c) const;
    // Units of work left on the cell's corners (a corner shared by two cells counts in both).
    int earthUnits(CellPos c) const;
    int earthUnits(CellRect rect) const;
    // The target of a corner (by index, like groundHeight), NaN if none.
    float earthTarget(int corner) const;
    // One unit of work on the cell: its corner farthest from its target moves kEarthUnitM (or what is
    // left) towards it. Returns the corner moved, or -1 if the cell has nothing left.
    // `allowed`, if given, says which corners may be worked now (not under a tree or a building plan).
    int digEarth(CellPos c, const std::function<bool(int)>& allowed = {});
    // Drops the plans on these cells: their bases where none of their corners moved yet, and every
    // target that no other planned cell still wants. Corners already dug stay where they are.
    void cancelEarth(const std::vector<CellPos>& cells);
    // Every corner waiting for earthworks, by index; and a count that goes up whenever that changes.
    const std::vector<uint32_t>& earthCorners() const { return earthList_; }
    uint64_t earthChanges() const { return earthChanges_; }
    struct EarthState {
        std::vector<uint32_t> corners;
        std::vector<int32_t> targetCm;
    };
    EarthState earthState() const;
    bool restoreEarthState(const EarthState& state);
    // Every corner the levelling moved, in order (a corner can come more than once): Unreal redraws
    // the ground around the ones it has not seen yet.
    const std::vector<uint32_t>& levelledCorners() const { return levelLog_; }
    // For saves: the levelled cells with their bases, and the moved corners with their heights, both in cm.
    struct LevelState {
        std::vector<uint32_t> cells;
        std::vector<int32_t> cellBaseCm;
        std::vector<uint32_t> corners;
        std::vector<int32_t> cornerCm;
    };
    LevelState levelState() const;
    bool restoreLevelState(const LevelState& state);
    uint64_t levelHash() const;
    bool geyser(CellPos c) const { return c.level == 0 && inBounds(c) && !geyser_.empty() && geyser_[static_cast<size_t>(index(c))] != 0; }

    // The generator's country, to sample past the edge (MapGenField). Invalid for maps under 192 m (the old generator).
    // Works out this map's hill, lake and rock thresholds again from the seed: a pass over the map (tens of ms).
    MapGenField genField() const;
    // The sea coast the map was made with (on false for none; docs/design/coast-farms.md).
    const MapCoast& coast() const { return coast_; }
    // The hand-drawn plan the map was made with (docs/design/start-location.md), null on every other map.
    const MapPlan* plan() const { return plan_.get(); }

    // The roof over a cell. Thick over the rock the map was generated with (and over it for good,
    // even once mined out); Thin where Rooms roofed an enclosed room or where the cell above has an
    // upper floor; else None. The cell must be in bounds.
    Roof roof(CellPos c) const {
        Roof stored = Roof::None;
        if (c.level == 0) [[likely]] {
            stored = roof_[static_cast<size_t>(index(c))];
        } else if (const UpperChunk* chunk = upperChunk(c)) {
            stored = chunk->roof[upperSlot(c)];
        }
        return stored == Roof::None && (floorAbove(c) || covered(c)) ? Roof::Thin : stored;
    }

    // A ground cell under something that is no building of the game: a room in one of the city's houses (CityGround.h). It counts
    // as roofed for rain, light and shells; Rooms has nothing to do with it, and it isn't saved.
    void setCovered(CellPos c) {
        covers_.resize(roof_.size(), 0);
        covers_[static_cast<size_t>(index(c))] = 1;
    }
    bool covered(CellPos c) const { return !covers_.empty() && c.level == 0 && covers_[static_cast<size_t>(index(c))] != 0; }

    // The mountain's thick roof over a ground cell (M3, docs/design/roofs.md): generation puts it over
    // all rock; it stays when the rock is mined out, held up by rock and walls within the roof support
    // radius, and RoofCollapse takes it away when nothing holds it. `false` clears it.
    void setThickRoof(CellPos c, bool thick);
    // Ground cells (by `index`) that are no longer rock but still have the thick roof: the only thick
    // roofs that can fall. In the order they were mined out.
    const std::vector<int>& hollowRoofCells() const { return hollow_; }
    // Goes up whenever rock is mined out under a thick roof or a thick roof is cleared.
    uint64_t rockChanges() const { return rockChanges_; }

    // How far the rock of a cell stands over its ground, in metres (docs/design/mountains.md): a lone rock cell or a
    // hilltop's is a 4 m block (kRockBlockM); a mountain's rises with the range, to 100 m and more, sometimes straight
    // up from the plain as a cliff. A mined-out cell keeps its number: the mountain still stands over the tunnel
    // (whose own ceiling is kRockBlockM up). Any ground cell.
    static constexpr float kRockBlockM = 4.0f;
    float rockHeight(CellPos c) const {
        return rockHeight_.empty() || c.level != 0 ? kRockBlockM : rockHeight_[static_cast<size_t>(index(c))];
    }
    // Sets it by hand (tests and test scenes); at least kRockBlockM.
    void setRockHeight(CellPos c, float metres);
    // The waterfalls generation made (docs/design/mountains.md).
    const std::vector<Waterfall>& waterfalls() const { return waterfalls_; }
    // Share of the map under mountain ranges, as made (MapSettings::mountains).
    float mountainShare() const { return mountains_; }

    // Regions and reachability groups of the walkable cells (docs/design/regions.md).
    Regions& regions();
    // Cover from the eight sides and line of sight (docs/design/cover.md).
    Cover& cover();
    const Cover& cover() const;  // for what only looks (sight)
    // What every building's model fills (docs/design/solids.md, Solids.h). Things keeps it up to date.
    SolidLayer& solids() { return *solids_; }
    const SolidLayer& solids() const { return *solids_; }

    // Hash of every layer, for determinism tests.
    uint64_t contentHash() const;

private:
    friend class Rooms;  // the only writer of the thin roof

    // The layers of one 16 m chunk of an upper level, indexed by upperSlot.
    struct UpperChunk {
        static constexpr int kCells = kUpperChunk * kUpperChunk;
        UpperChunk() { building.fill(kNoEntity); }
        std::array<uint8_t, kCells> floor{};  // 1 where an upper floor is laid, 2 + n for floorStyles_[n]
        std::array<Entity, kCells> building;
        std::array<Passage, kCells> passage{};
        std::array<uint8_t, kCells> obstacle{};
        std::array<Roof, kCells> roof{};
    };

    // The chunk holding an upper-level cell, or null if nothing was ever built there.
    const UpperChunk* upperChunk(CellPos c) const {
        if (upper_.empty()) {
            return nullptr;
        }
        return upper_[upperChunkIndex(c)].get();
    }
    UpperChunk& upperChunkFor(CellPos c);
    size_t upperChunkIndex(CellPos c) const {
        return (static_cast<size_t>(c.level - 1) * static_cast<size_t>(chunksY_) + static_cast<size_t>(c.y / kUpperChunk)) *
                   static_cast<size_t>(chunksX_) +
               static_cast<size_t>(c.x / kUpperChunk);
    }
    static size_t upperSlot(CellPos c) {
        return static_cast<size_t>((c.y % kUpperChunk) * kUpperChunk + c.x % kUpperChunk);
    }
    // The stored roof of a cell, for Rooms to write.
    Roof& roofSlot(CellPos c);

    void raiseSkyRocks(const MapSettings& settings);
    void makeSkyLevel();
    float skyHeight(CellPos c) const;
    void digLair(const MapSettings& settings);
    float deepHeight(CellPos c) const;
    void generate(const TerrainRules* rules, const MapWorldRiver& river);
    std::vector<float> generateFlatLand();
    void shapeTerrain(const TerrainRules& rules, const std::vector<float>& rise);
    void noteTerrain(CellPos c);
    std::vector<uint8_t> runoff_;
    std::map<int, uint8_t> scars_;
    std::map<int, uint8_t> standing_;  // cells with a standing solid, its radius in centimetres
    std::vector<uint64_t> terrainBlocks_;
    uint64_t terrainRevision_ = 0;
    void carveRivers();
    void raiseVolcano(const VolcanoShape& shape);  // JoinedGround.cpp
    VolcanoShape volcano_;
    void cutFromLand(const OuterLand& land, int landX, int landY);  // JoinedGround.cpp
    void carveWorldRiver(const MapWorldRiver& river);
    void addWetlands();
    void shapeCoast();
    void raiseMountains();
    void addWaterfalls();

    int width_;
    int height_;
    int levels_ = kLevels;
    std::unique_ptr<SkyRocks> sky_;
    std::vector<float> skyCorner_;     // per ground corner, the floating tops' height, NaN where there is none; empty without them
    SkyFill skyFill_;
    std::map<int, float> skyRock_;  // the rock's own height at the corners filled over
    uint64_t skyFillChanges_ = 0;
    std::vector<Terrain> skyTerrain_;  // per cell, Air off the tops
    std::unique_ptr<InsectLair> lair_;
    std::vector<float> deepCorner_;     // per ground corner, the lair's floor; empty without it
    std::vector<Terrain> deepTerrain_;  // per cell, Rock round the lair's floors, Air further off
    uint64_t seed_;
    std::vector<float> groundHeight_;
    std::vector<uint8_t> firm_;          // per ground cell, Firm bits
    std::vector<uint32_t> reshapeLog_;
    float curvedAt(int x0, int y0, float fx, float fy) const;  // heightAt on the open and firm ground, inside the map
    std::vector<Terrain> terrain_;
    std::vector<Entity> building_;
    std::vector<Passage> passage_;
    std::vector<uint8_t> obstacle_;
    std::vector<uint8_t> trunk_;  // per ground cell, a standing trunk's radius in cm (0 none); empty until the first
    void noteWalkable(CellPos c);  // the cell can be walked now, can't any more, or got or lost a door
    std::vector<uint8_t> tight_;  // per ground cell, the steps out of it too tight between trunks; empty until the first
    size_t trunkCount_ = 0;
    std::vector<uint8_t> fence_;  // per ground cell, 1 under a fence or fence gate; empty until the first
    std::vector<Roof> roof_;
    std::vector<uint8_t> covers_;  // setCovered; empty where there is none
    int chunksX_ = 0;
    int chunksY_ = 0;
    // Upper-level chunks, level 1 first then row order; empty until the first is needed, and a
    // chunk is null until something is built in it.
    std::vector<std::unique_ptr<UpperChunk>> upper_;
    uint64_t upperFloorChanges_ = 0;
    std::vector<DefId> floorStyles_;  // upper floor looks in the order first used (upperFloorStyle)
    uint64_t buildingChanges_ = 0;
    uint64_t rockChanges_ = 0;
    std::vector<float> deck_;       // per ground cell: the bridge deck's height, NaN where none; empty until the first
    std::vector<uint32_t> deckLost_;
    std::vector<float> deckWant_;   // per ground cell: setDeckHeight; empty until the first
    std::vector<MapRailExit> railExits_;
    std::vector<uint8_t> railGround_;
    std::vector<uint8_t> highwayGround_;
    size_t deckCount_ = 0;
    std::vector<uint32_t> poolOf_;  // per ground cell: its place in pools_ plus one, 0 where none; empty until the first pool
    std::vector<PoolFloor> pools_;
    std::vector<uint32_t> poolsFree_;  // places in pools_ let go
    std::vector<uint8_t> geyser_;  // 1 where a steam geyser vents
    std::vector<uint8_t> flowing_;  // 1 where the water moves (a river)
    std::vector<int16_t> flow_;     // per ground cell: x then y flow in cm/s; empty until a river is made
    const OuterLand* outer_ = nullptr;  // the land past the edge (not owned; the Sim's)
    float outerReach_ = 0.0f;
    float waterTable_ = std::nanf("");  // the water table's height, NaN on a flat map (docs/design/water.md)
    std::vector<uint32_t> dried_;   // cells a moisture pump dried, in the order it did
    std::vector<float> levelBase_;     // per ground cell, NaN where nothing levelled it; empty until first used
    std::vector<uint8_t> levelMoved_;  // 1 where the levelling moved a corner
    std::vector<uint32_t> levelLog_;   // corners moved, in order
    std::vector<float> earthTarget_;   // per corner, NaN where no earthworks wait; empty until first used
    std::vector<uint32_t> earthList_;  // corners with a target, sorted
    uint64_t earthChanges_ = 0;
    void setEarthTarget(int corner, float metres);  // NaN clears
    void assignBases(const std::vector<CellPos>& cells, float base, bool plan);
    void setLevelCorner(int corner, float metres);
    std::vector<int> hollow_;  // mined-out ground cells that still have the thick roof
    std::vector<LevelLink> levelLinks_;
    std::vector<uint8_t> raised_;  // by ground cell: 1 the raised floor, 2 the last of a stair, 4 the first of the floor behind it, 8 a stair
    struct StairStep {
        float height, alongX, alongY;
    };
    std::unordered_map<int, StairStep> stairs_;  // by ground cell
    std::unordered_set<uint64_t> linkCells_;  // linkCellKey of both ends of every link
    float wallClimbSpeed_ = 0.0f;
    float wallClimbLength_ = 3.0f;
    static uint64_t linkCellKey(CellPos c) {
        return (static_cast<uint64_t>(static_cast<uint32_t>(c.level)) << 48) | (static_cast<uint64_t>(static_cast<uint32_t>(c.y)) << 24) |
               static_cast<uint64_t>(static_cast<uint32_t>(c.x));
    }
    void rebuildLinkCells();
    // Makes the wall climbs onto the cell above `wall` again (none if `wall` is not a full-height wall
    // with a floor over it), and those of the four walls beside it when `around` is set.
    void refreshWallClimbs(CellPos wall, bool around);
    void refreshWallClimb(CellPos wall);
    std::unique_ptr<Regions> regions_;
    std::unique_ptr<Cover> cover_;
    Flood* flood_ = nullptr;  // not owned (the Sim's)
    void noteFlood(CellPos c);
    std::unique_ptr<SolidLayer> solids_;
    float river_;
    float marsh_;
    float hills_;
    float mountains_;
    std::vector<float> rockHeight_;  // per ground cell, metres of rock over the ground; empty when all are kRockBlockM
    std::vector<float> mountainDepth_;  // generation only (emptied after): 0..1 how far into a range, -1 off them
    std::vector<Waterfall> waterfalls_;
    bool worldGenerated_ = false;  // made by generateFlatLand (genField can go on with it)
    MapCoast coast_;
    std::shared_ptr<const MapPlan> plan_;
    const FireLayer* fireLayer_ = nullptr;
};

}  // namespace colony
