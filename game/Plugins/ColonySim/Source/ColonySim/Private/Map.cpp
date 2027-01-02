#include "ColonySim/Map.h"
#include "ColonySim/Solids.h"

#include "ColonySim/Cover.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Movement.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Random.h"
#include "ColonySim/GroundCurve.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/TerrainRules.h"
#include "ColonySim/Regions.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
uint64_t mapGenHash(uint64_t seed, int64_t x, int64_t y, uint64_t octave) {
    uint64_t h = splitMix64(seed ^ (octave * 0xD1B54A32D192ED03ULL));
    h = splitMix64(h ^ static_cast<uint64_t>(x));
    return splitMix64(h ^ static_cast<uint64_t>(y));
}

float mapGenLattice(uint64_t seed, int64_t x, int64_t y, uint64_t octave) {
    return static_cast<float>(mapGenHash(seed, x, y, octave) >> 40) * (1.0f / 16777216.0f);
}

float mapGenSmooth(float t) { return t * t * (3.0f - 2.0f * t); }

// Value noise in [0, 1), with lattice points every cellSize metres.
float mapGenValueNoise(uint64_t seed, float fx, float fy, float cellSize, uint64_t octave) {
    const float gx = fx / cellSize;
    const float gy = fy / cellSize;
    const float x0f = std::floor(gx);
    const float y0f = std::floor(gy);
    const int64_t x0 = static_cast<int64_t>(x0f);
    const int64_t y0 = static_cast<int64_t>(y0f);
    const float tx = mapGenSmooth(gx - x0f);
    const float ty = mapGenSmooth(gy - y0f);
    const float a = mapGenLattice(seed, x0, y0, octave);
    const float b = mapGenLattice(seed, x0 + 1, y0, octave);
    const float c = mapGenLattice(seed, x0, y0 + 1, octave);
    const float d = mapGenLattice(seed, x0 + 1, y0 + 1, octave);
    const float top = a + (b - a) * tx;
    const float bottom = c + (d - c) * tx;
    return top + (bottom - top) * ty;
}

constexpr int kMapGenOctaves = 5;
constexpr float kMapGenBaseCell = 128.0f;  // metres between the largest hills
constexpr float kMapGenMaxHeight = 60.0f;  // metres
constexpr float kDeepBelow = 0.195f;       // fractions of max height
constexpr float kWaterBelow = 0.22f;       // below this: water, shallow near the shore
constexpr float kSandBelow = 0.26f;
constexpr float kRockAbove = 0.62f;

// Rivers (docs/design/mapgen.md). Distances are metres from the river's middle line.
constexpr float kRiverDeepBed = 0.17f;     // fractions of max height
constexpr float kRiverShallowBed = 0.20f;
constexpr float kRiverBank = 8.0f;         // the ground slopes up to its old height over this far
constexpr float kRiverBankLift = 0.15f;    // metres: a bank never sinks below the water table plus this
constexpr float kRiverEdgeDepth = 0.25f;   // metres of water at the outer edge of the shallows
constexpr float kRiverFlowMax = 1.0f;      // m/s in the middle of the channel (ours: a lowland tropical river)
constexpr float kRiverFlowEdge = 0.35f;    // share of that at the edge of the shallows
constexpr int kMapGenWorldMin = 192;       // maps smaller than this (test maps) are made as before S8: no
                                           // shallow shores, rivers, marsh or mud
constexpr float kRiverFordHalf = 8.0f;     // along the river: no deep water this far from the ford
constexpr float kRiverFordFade = 12.0f;

// Flat ground (maps of 192 m or more; docs/design/mapgen.md "Flat ground"). Ours, in metres: most of
// the map is open plain a couple of metres above the water table, the hills are a few big patches
// (MapSettings::hills of the map) that rise gently from the plain, and a few lakes sink into it.
constexpr float kPlainLowM = 15.0f;        // the plain's lowest ground
constexpr float kPlainRiseM = 2.0f;        // and how much higher it rolls, over hundreds of metres
constexpr float kHillFootprint = 1.7f;    // the hill share is ground over 2 m above the plain; the foot slopes are this much more
constexpr float kHillRamp = 0.20f;         // hill noise from the edge of a hill area to its full height
constexpr float kHillTopM = 26.0f;         // how high the tallest hills stand over the plain
constexpr float kRockOfHills = 1.0f / 6.0f; // of the hill share, the highest ground is bare rock
constexpr float kHillRockMinM = 8.0f;      // but only ground standing this far over the plain
constexpr float kHillRockMaxM = 14.0f;     // and always ground standing this far over it
constexpr float kLakeShare = 0.025f;       // of the map, times the biome's river (at most 1)
constexpr float kLakeRamp = 0.18f;
constexpr float kLakeBedM = 10.5f;         // the deepest lake bed
constexpr float kBeachAboveWaterM = 1.2f;  // sand up to this far over the water table
constexpr float kMiddleClearM = 150.0f;    // hills and lakes keep away from the middle, where colonies start
constexpr float kRiverBankSlope = 0.3f;    // a river bank never falls faster than this (rise over run, on average)
constexpr float kRiverBankMax = 60.0f;     // metres: the widest bank, down from a hill

// Marsh and mud: low ground where a slow noise is high, and the shores of water.
constexpr float kMarshBelow = 15.5f / 60.0f;  // fractions of max height: the plain's lowest third and lakesides
constexpr float kMarshAbove = 0.58f;       // wetness times the biome's marsh, from here it is marsh
constexpr float kMudAbove = 0.72f;
constexpr float kShoreMarshAbove = 0.35f;
constexpr float kShoreMudAbove = 0.55f;

float mapGenClamp01(float v) { return std::min(1.0f, std::max(0.0f, v)); }

// Mountain ranges (docs/design/mountains.md). Ours, by eye: long ranges near the map's edges that go on past them,
// never near the middle where colonies land; the rock climbs about as steep as it is far in, to 100 m and more, and in
// a few stretches stands straight up from the plain as a cliff.
constexpr int kMountainMapMin = 400;        // maps smaller than this get no ranges
constexpr float kMtnClearM = 180.0f;       // no range this close to the middle
constexpr float kMtnClearFadeM = 90.0f;    // and fewer for this far beyond
constexpr float kMtnEdgeM = 220.0f;        // ranges lean towards the map's edges, from this far in
constexpr float kMtnRamp = 0.12f;          // field from a range's foot to its heart
constexpr float kMountainTopM = 120.0f;    // the highest rock over the ground, deep in a range
constexpr float kMtnSlope = 1.0f;          // metres the rock climbs for each metre in (45 degrees), times 0.7..1.4
constexpr float kCliffM = 36.0f;           // a cliff's sheer face, over what the slope gives
constexpr float kCliffFrom = 0.70f;        // cliff noise over this (a few stretches of each range's foot)
constexpr float kCliffRamp = 0.08f;
// Waterfalls: a few per map off tall faces, into a plunge pool dug below the water table.
constexpr float kFallMinM = 14.0f;         // the face at the lip stands at least this high
constexpr float kFallPoolR = 5.0f;         // pool radius, metres
constexpr float kFallBankM = 6.0f;         // the bank round it
constexpr float kFallSpacingM = 90.0f;     // apart
constexpr int kFallStreamCells = 14;       // the stream over the rock above the lip, at most

// The mountain field at a point: over the map's threshold a range stands. `edgeIn` is metres in from the nearest map
// edge (0 or less past it), `fromMiddle` metres from the map's middle.
// The clear middle's radius on a map (smaller maps keep a smaller middle clear, so they still have room for a range).
float mapGenMountainClear(int width, int height) { return std::min(kMtnClearM, 0.35f * static_cast<float>(std::min(width, height))); }

// Rock outlines are broken, never one long smooth curve: the point a field is read at wanders by up to about 20 m, so
// a range's foot has bays, spurs and the odd outlier (docs/design/natural-cliffs.md).
constexpr float kOutlineM = 34.0f;      // the broad wander, side to side, metres
constexpr float kOutlineFineM = 13.0f;  // the small one
constexpr float kRockEdgeM = 17.0f;     // a hilltop's rock starts this much higher or lower along its rim

float mapGenOutline(uint64_t seed, float fx, float fy, uint64_t octave) {
    return kOutlineM * (mapGenValueNoise(seed, fx, fy, 52.0f, octave) - 0.5f) +
           kOutlineFineM * (mapGenValueNoise(seed, fx, fy, 17.0f, octave + 1) - 0.5f);
}

float mapGenRockEdge(uint64_t seed, float fx, float fy) {
    return kRockEdgeM * (0.65f * mapGenValueNoise(seed, fx, fy, 40.0f, 110) + 0.35f * mapGenValueNoise(seed, fx, fy, 14.0f, 111) - 0.5f);
}

float mapGenMountainField(uint64_t seed, float angle, float fx, float fy, float edgeIn, float fromMiddle, float clearM) {
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    const float wx = fx + mapGenOutline(seed, fx, fy, 112);
    const float wy = fy + mapGenOutline(seed, fx, fy, 114);
    const float u = wx * c + wy * s;
    const float v = (-wx * s + wy * c) * 2.6f;  // stretched across: ranges run long along u
    const float ridge = 1.0f - std::fabs(2.0f * mapGenValueNoise(seed, u, v, 420.0f, 90) - 1.0f);
    const float ridge2 = 1.0f - std::fabs(2.0f * mapGenValueNoise(seed, u, v, 190.0f, 91) - 1.0f);
    const float cluster = mapGenValueNoise(seed, fx, fy, 700.0f, 92);
    const float edge = mapGenSmooth(mapGenClamp01(1.0f - edgeIn / kMtnEdgeM));
    // The clear middle's edge wanders, so no range ends on a circle.
    const float wander = 70.0f * (mapGenValueNoise(seed, fx, fy, 120.0f, 89) - 0.5f);
    const float fade = kMtnClearFadeM * clearM / kMtnClearM;
    const float middle = mapGenSmooth(mapGenClamp01((clearM + fade - fromMiddle - wander * clearM / kMtnClearM) / fade));
    return 0.6f * ridge + 0.22f * ridge2 + 0.2f * cluster + 0.15f * edge - 0.9f * middle;
}

// The angle the ranges run at, from the seed.
float mapGenMountainAngle(uint64_t seed) { return 3.14159265f * mapGenLattice(seed, 7, 11, 93); }

// How high a range's rock stands at its deepest here (before the slope from its foot caps it), 0..kMountainTopM.
float mapGenMountainPeak(uint64_t seed, float fx, float fy, float depth) {
    const float detail = 0.7f * mapGenValueNoise(seed, fx, fy, 60.0f, 95) + 0.3f * mapGenValueNoise(seed, fx, fy, 22.0f, 96);
    return kMountainTopM * (0.15f + 0.85f * mapGenSmooth(depth)) * (0.65f + 0.35f * detail);
}

// Mountains aren't domes: sharp crests run down from the top with gullies between them (ridged noise), 0 in a gully to
// 1 on a crest.
float mapGenCrest(uint64_t seed, float fx, float fy) {
    const float wx = fx + mapGenOutline(seed, fx, fy, 116);
    const float wy = fy + mapGenOutline(seed, fx, fy, 118);
    const float broad = 1.0f - std::fabs(2.0f * mapGenValueNoise(seed, wx, wy, 62.0f, 120) - 1.0f);
    const float fine = 1.0f - std::fabs(2.0f * mapGenValueNoise(seed, wx, wy, 23.0f, 121) - 1.0f);
    return 0.7f * broad * broad + 0.3f * fine * broad;
}

// Beds of hard and soft rock: hard ones stand as cliff bands, soft ones weather back to ledges between. Turns a height
// over the foot into the stepped one; the beds dip and thin along the range, and fade out in places.
float mapGenBeds(uint64_t seed, float fx, float fy, float h) {
    const float thick = 9.0f + 6.0f * mapGenValueNoise(seed, fx, fy, 260.0f, 122);
    const float dip = 16.0f * mapGenValueNoise(seed, fx, fy, 95.0f, 123) + 2.5f * mapGenValueNoise(seed, fx, fy, 14.0f, 124);
    const float strength = mapGenSmooth(mapGenClamp01(1.8f * mapGenValueNoise(seed, fx, fy, 75.0f, 125) - 0.25f));
    const float at = (h + dip) / thick;
    const float bed = std::floor(at);
    const float t = at - bed;
    constexpr float kLedge = 0.62f;  // of a bed's height on the old slope: the ledge, gently rising
    const float step = t < kLedge ? 0.22f * t / kLedge : 0.22f + 0.78f * mapGenSmooth((t - kLedge) / (1.0f - kLedge));
    return std::max(0.0f, std::lerp(h, (bed + step) * thick - dip, strength * mapGenClamp01(h / 8.0f)));
}

// The slope factor (0.7..1.4) and the cliff share (0..1) of a range's foot here.
float mapGenMountainSlope(uint64_t seed, float fx, float fy) { return kMtnSlope * (0.7f + 0.7f * mapGenValueNoise(seed, fx, fy, 90.0f, 97)); }
float mapGenCliff(uint64_t seed, float fx, float fy) {
    return mapGenSmooth(mapGenClamp01((mapGenValueNoise(seed, fx, fy, 60.0f, 94) - kCliffFrom) / kCliffRamp));
}

}  // namespace

namespace {

float mapPlanHill(const MapPlan* plan, float fx, float fy) { return plan != nullptr ? plan->hillLean(fx, fy) : 0.0f; }
float mapPlanLake(const MapPlan* plan, float fx, float fy) { return plan != nullptr ? plan->lakeLean(fx, fy) : 0.0f; }
float mapPlanRoll(const MapPlan* plan, float fx, float fy) { return plan != nullptr ? plan->rollAt(fx, fy) : 0.0f; }
float mapPlanHillShare(const MapPlan* plan, float fx, float fy) { return plan != nullptr ? plan->hillShareAt(fx, fy) : 1.0f; }
float mapPlanMountain(const MapPlan* plan, float fx, float fy) { return plan != nullptr ? plan->mountainLean(fx, fy) : 0.0f; }

}  // namespace

float mapMountainShare(int hilliness) {
    static constexpr float kShares[] = {0.05f, 0.08f, 0.11f, 0.15f, 0.15f};  // Flat ... Impassable (sneed: 5 to 15%)
    return kShares[std::clamp(hilliness, 0, 4)];
}

void Map::noteTerrain(CellPos c) {
    if (terrainBlocks_.empty()) {
        terrainBlocks_.resize(static_cast<size_t>(chunksX_ * chunksY_));
    }
    terrainBlocks_[static_cast<size_t>((c.y / kUpperChunk) * chunksX_ + c.x / kUpperChunk)] = ++terrainRevision_;
}

void Map::setRockHeight(CellPos c, float metres) {
    if (c.level != 0 || !inBounds(c)) {
        return;
    }
    if (rockHeight_.empty()) {
        rockHeight_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), kRockBlockM);
    }
    rockHeight_[static_cast<size_t>(index(c))] = std::max(kRockBlockM, metres);
    noteTerrain(c);
    ++rockChanges_;
}

Map::Map(const MapSettings& settings)
    : width_(settings.width),
      height_(settings.height),
      sky_(std::make_unique<SkyRocks>()),
      lair_(std::make_unique<InsectLair>()),
      seed_(settings.seed),
      groundHeight_(static_cast<size_t>(settings.width) * static_cast<size_t>(settings.height), 0.0f),
      firm_(static_cast<size_t>(settings.width) * static_cast<size_t>(settings.height), 0),
      terrain_(static_cast<size_t>(settings.width) * static_cast<size_t>(settings.height), Terrain::Soil),
      building_(static_cast<size_t>(settings.width) * static_cast<size_t>(settings.height), kNoEntity),
      passage_(static_cast<size_t>(settings.width) * static_cast<size_t>(settings.height), Passage::Open),
      obstacle_(static_cast<size_t>(settings.width) * static_cast<size_t>(settings.height), 0),
      roof_(static_cast<size_t>(settings.width) * static_cast<size_t>(settings.height), Roof::None),
      chunksX_((settings.width + kUpperChunk - 1) / kUpperChunk),
      chunksY_((settings.height + kUpperChunk - 1) / kUpperChunk),
      regions_(std::make_unique<Regions>(*this)),
      cover_(std::make_unique<Cover>(*this)),
      solids_(std::make_unique<SolidLayer>()),
      river_(settings.river),
      marsh_(settings.marsh),
      hills_(settings.hills),
      // Maps under 400 m have no room for a range and a colony (they still see the distant ranges past the edge).
      mountains_(std::min(settings.width, settings.height) >= kMountainMapMin ? settings.mountains : 0.0f),
      plan_(settings.plan) {
    if (plan_ != nullptr) {
        hills_ = plan_->hillShare >= 0.0f ? plan_->hillShare : hills_;
        mountains_ = plan_->mountainShare >= 0.0f && mountains_ > 0.0f ? plan_->mountainShare : mountains_;
        marsh_ = plan_->marsh >= 0.0f ? plan_->marsh : marsh_;
    }
    solids_->resize(width_, height_);
    if (!settings.flat && settings.land == nullptr && settings.terrainRules != nullptr && std::min(width_, height_) >= kMountainMapMin) {
        MapCoast shape = settings.terrainRules->coastShape;
        float deg = settings.coastDeg;
        const MapPlan::Shore* drawn = plan_ != nullptr && plan_->shore.on && deg == deg ? &plan_->shore : nullptr;
        if (drawn != nullptr) {
            shape.bayM = drawn->bayM;
            shape.baySpanM = drawn->baySpanM;
            shape.coveM = drawn->coveM;
            shape.coveSpanM = drawn->coveSpanM;
            shape.beachMinM = drawn->beachMinM;
            shape.beachMaxM = drawn->beachMaxM;
            shape.rockyShare = drawn->rockyShare;
            deg = drawn->deg;
        }
        coast_ = mapCoastFor(shape, deg, settings.coastShare, settings.terrainRules->coastKeepMiddleM, width_, height_, seed_, settings.coastReefs,
                             settings.terrainRules->coastCoolShelfShare);
        if (drawn != nullptr) {
            coast_.shoreAt = drawn->away;
        }
    }
    if (!settings.flat && settings.land != nullptr) {
        cutFromLand(*settings.land, settings.landX, settings.landY);
    } else if (!settings.flat) {
        generate(settings.terrainRules, settings.worldRiver);
        raiseVolcano(settings.volcano);
        digLair(settings);
        raiseSkyRocks(settings);
    }
}

Map::~Map() = default;

namespace {
constexpr uint8_t kMapSkyTreeDm = 25;  // how tall a trunk on a floating top is for sight and cover
}

// The floating rocks, last of all, over the finished land; their tops become the sky level.
void Map::raiseSkyRocks(const MapSettings& settings) {
    const float share = plan_ != nullptr && plan_->skyRocks >= 0.0f ? plan_->skyRocks : settings.skyRocks;
    const bool town = settings.skyTown > 0.0f;
    if (settings.skyRules == nullptr || (!town && (!(share > 0.0f) || mapGenLattice(seed_, 0, 0, 140) >= share))) {
        return;
    }
    SkyRocks::Tops tops;
    SkyRockPlan plan;
    plan.townRadius = settings.skyTown;
    if (plan_ != nullptr) {
        plan.keepClear = [this](float x, float y) { return plan_->keepClear(x, y); };
        plan.hasMain = plan_->skyRockX >= 0.0f;
        plan.mainX = plan_->skyRockX;
        plan.mainY = plan_->skyRockY;
    }
    const auto landTop = [this](int x, int y) {
        const CellPos c{x, y, 0};
        const float ground = std::max(groundHeight_[static_cast<size_t>(index(c))], waterTable_);
        return terrain(c) == Terrain::Rock ? ground + rockHeight(c) : ground;
    };
    sky_->build(*settings.skyRules, seed_, width_, height_, landTop, tops, plan);
    if (std::none_of(tops.ground.begin(), tops.ground.end(), [](uint8_t g) { return g != 0; })) {
        return;
    }
    makeSkyLevel();
    skyCorner_ = std::move(tops.corner);
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const CellPos c{x, y, kSkyLevel};
            const size_t i = static_cast<size_t>(index(c));
            const uint8_t ground = tops.ground[i];
            if (ground == 0) {
                continue;
            }
            // Ore stays plain bare ground here: the Mineables make its cells rock.
            skyTerrain_[i] = ground == 3 ? Terrain::ShallowWater : ground == 2 || ground == 4 ? Terrain::RoughStone : Terrain::Soil;
            UpperChunk& chunk = upperChunkFor(c);
            if (ground == 5) {
                chunk.passage[upperSlot(c)] = Passage::Blocked;  // a tree
                chunk.obstacle[upperSlot(c)] = kMapSkyTreeDm;
            }
        }
    }
}

void Map::makeSkyLevel() {
    if (hasSkyLevel()) {
        return;
    }
    levels_ = std::max(levels_, kSkyLevel + 1);
    skyCorner_.assign(groundHeight_.size(), std::nanf(""));
    skyTerrain_.assign(groundHeight_.size(), Terrain::Air);
    regions_ = std::make_unique<Regions>(*this);  // with room for the level
}

int Map::levelNear(float x, float y, float z, int level) const {
    if (!hasSkyLevel() || (level != 0 && level != kSkyLevel)) {
        return level;
    }
    const float top = sky_->topAt(x, y, z + 3.0f);
    return top == top && z > top - 3.0f && z < top + 6.0f ? kSkyLevel : 0;
}

bool Map::openToSky(float x, float y) const {
    return !hasSkyLevel() || std::isnan(sky_->topAt(x, y, std::numeric_limits<float>::max()));
}

// The insect lair: its hole in the ground, and its floors as the deep level.
void Map::digLair(const MapSettings& settings) {
    if (settings.lairRules == nullptr) {
        return;
    }
    InsectLair::Land land;
    land.width = width_;
    land.height = height_;
    land.ground = [this](int x, int y) { return groundHeight_[static_cast<size_t>(std::clamp(y, 0, height_ - 1) * width_ + std::clamp(x, 0, width_ - 1))]; };
    land.open = [this](int x, int y) {
        const CellPos c{x, y, 0};
        if (!inBounds(c)) {
            return false;
        }
        const Terrain t = terrain(c);
        return t == Terrain::Soil || t == Terrain::Sand || t == Terrain::RoughStone;
    };
    if (!lair_->plan(*settings.lairRules, splitMix64(seed_ ^ 0x4C414952ULL), land, settings.lairAt)) {
        return;
    }
    const InsectLair& lair = *lair_;
    const CellPos hole = lair.entrance();
    const int reach = static_cast<int>(settings.lairRules->rimOut) + 2;
    for (int y = std::max(0, hole.y - reach); y <= std::min(height_ - 1, hole.y + reach); ++y) {
        for (int x = std::max(0, hole.x - reach); x <= std::min(width_ - 1, hole.x + reach); ++x) {
            const size_t i = static_cast<size_t>(y * width_ + x);
            groundHeight_[i] = lair.craterGround(x, y, groundHeight_[i]);
            const float dx = static_cast<float>(x - hole.x);
            const float dy = static_cast<float>(y - hole.y);
            if (lair.mouthRock(x, y)) {
                terrain_[i] = Terrain::Rock;
            } else if (dx * dx + dy * dy < (lair.holeRadius() + 1.5f) * (lair.holeRadius() + 1.5f)) {
                terrain_[i] = Terrain::RoughStone;  // bare trodden earth: nothing grows in it
            } else if (lair.clearsGround(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f)) {
                terrain_[i] = Terrain::Soil;
            }
        }
    }
    // The earth and the boulders over the mouth (lairMouthLid, lairMouthRocks): a low heap, not a 4 m block of rock.
    if (rockHeight_.empty()) {
        rockHeight_.assign(groundHeight_.size(), kRockBlockM);
    }
    for (int y = std::max(0, hole.y - reach); y <= std::min(height_ - 1, hole.y + reach); ++y) {
        for (int x = std::max(0, hole.x - reach); x <= std::min(width_ - 1, hole.x + reach); ++x) {
            if (!lair.mouthRock(x, y)) {
                continue;
            }
            float roof = -1.0e9f;
            for (int k = 0; k < 9; ++k) {
                roof = std::max(roof, lair.ceilingAt(static_cast<float>(x) + 0.5f * static_cast<float>(k % 3), static_cast<float>(y) + 0.5f * static_cast<float>(k / 3)));
            }
            const size_t i = static_cast<size_t>(y * width_ + x);
            rockHeight_[i] = std::max(roof + 1.8f - groundHeight_[i], 1.2f);
        }
    }
    // The lair's own shape meets the ground's corners round the mouth (LairMesh), and its floor meets the ground on the seam.
    for (int y = std::max(0, hole.y - reach); y <= std::min(height_ - 1, hole.y + reach); ++y) {
        for (int x = std::max(0, hole.x - reach); x <= std::min(width_ - 1, hole.x + reach); ++x) {
            setFirm(CellPos{x, y, 0}, kFirmWorks, lair.mouthRock(x, y) || lair.onSeam(x, y));
        }
    }
    levels_ = std::max(levels_, kDeepLevel + 1);
    deepTerrain_.assign(groundHeight_.size(), Terrain::Air);
    deepCorner_.assign(groundHeight_.size(), std::nanf(""));
    regions_ = std::make_unique<Regions>(*this);  // with room for the level
    const CellRect b = lair.bounds();
    for (int y = b.minY; y < b.minY + b.sizeY; ++y) {
        for (int x = b.minX; x < b.minX + b.sizeX; ++x) {
            const CellPos c{x, y, kDeepLevel};
            const size_t i = static_cast<size_t>(index(c));
            deepCorner_[i] = lair.floorAt(static_cast<float>(x), static_cast<float>(y));
            if (lair.floorCell(x, y) && lair.pastSeam(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) > 0.0f) {
                deepTerrain_[i] = Terrain::RoughStone;
                UpperChunk& chunk = upperChunkFor(c);
                chunk.roof[upperSlot(c)] = Roof::Thick;
                continue;
            }
            bool wall = false;
            for (int dy = -1; dy <= 1 && !wall; ++dy) {
                for (int dx = -1; dx <= 1 && !wall; ++dx) {
                    wall = lair.floorCell(x + dx, y + dy);
                }
            }
            if (wall) {
                deepTerrain_[i] = Terrain::Rock;
            }
        }
    }
    for (const auto& [at, tall] : lair.solids()) {
        const CellPos c{at.x, at.y, kDeepLevel};
        UpperChunk& chunk = upperChunkFor(c);
        chunk.passage[upperSlot(c)] = Passage::Blocked;
        chunk.obstacle[upperSlot(c)] = tall;
    }
    for (const CellPos& c : lair.seam()) {
        if (lair.pastSeam(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f) < 0.0f) {
            // The last cell of the ground, joined to the first of the lair behind it.
            LevelLink link;
            link.low = CellPos{c.x + lair.mouthDx(), c.y + lair.mouthDy(), kDeepLevel};
            link.high = c;
            link.length = 1.0f;
            link.level = true;
            addLevelLink(link);
        } else {
            passage_[static_cast<size_t>(index(c))] = Passage::Blocked;
        }
    }
}

int Map::levelAcross(float x0, float y0, float x1, float y1, int level) const {
    if (const int on = levelStanding(x1, y1, level); !raised_.empty() && (level == 0 || level == kRaisedLevel) && on != level && on != kDeepLevel) {
        // Over the top of a stair, if it comes from there and not from under the floor.
        const int cx = static_cast<int>(std::floor(x0));
        const int cy = static_cast<int>(std::floor(y0));
        return inBounds(CellPos{cx, cy, 0}) && (raised_[static_cast<size_t>(cy * width_ + cx)] & 6) != 0 ? on : level;
    }
    if ((level != 0 && level != kDeepLevel) || !hasDeepLevel()) {
        return level;
    }
    float t = 0.0f;
    if ((level == 0) != (lair_->pastSeam(x0, y0) < 0.0f) || !throughMouth(x0, y0, x1, y1, t)) {
        return level;
    }
    return lair_->pastSeam(x1, y1) >= 0.0f ? kDeepLevel : 0;
}

float Map::apart(float x0, float y0, int level0, float x1, float y1, int level1) const {
    if ((level0 == kDeepLevel) == (level1 == kDeepLevel) || !hasDeepLevel()) {
        return std::hypot(x0 - x1, y0 - y1);
    }
    const CellPos& c = lair_->seam().front();
    const float mx = static_cast<float>(c.x) + 0.5f;
    const float my = static_cast<float>(c.y) + 0.5f;
    return std::hypot(x0 - mx, y0 - my) + std::hypot(x1 - mx, y1 - my);
}

void Map::layStair(CellPos c, float height, float alongX, float alongY) {
    if (!onGround(c)) {
        return;
    }
    if (raised_.empty()) {
        raised_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
    }
    raised_[static_cast<size_t>(c.y * width_ + c.x)] |= 8;
    stairs_[c.y * width_ + c.x] = StairStep{height + groundHeight(0, 0), alongX, alongY};
}

void Map::layRaised(CellPos c) {
    const CellPos at{c.x, c.y, kRaisedLevel};
    if (!inBounds(at)) {
        return;
    }
    if (raised_.empty()) {
        raised_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
    }
    raised_[static_cast<size_t>(c.y * width_ + c.x)] |= 1;
    setUpperFloor(at, true);
}

void Map::joinRaised(CellPos top, CellPos floor) {
    if (!isRaised(floor) || !inBounds(top) || top.level != 0) {
        return;
    }
    raised_[static_cast<size_t>(top.y * width_ + top.x)] |= 2;
    raised_[static_cast<size_t>(floor.y * width_ + floor.x)] |= 4;
    LevelLink link;
    link.low = top;
    link.high = floor;
    link.length = 1.0f;
    link.level = true;
    addLevelLink(link);
}

int Map::levelStanding(float x, float y, int level) const {
    if (!raised_.empty() && (level == 0 || level == kRaisedLevel)) {
        const int cx = static_cast<int>(std::floor(x));
        const int cy = static_cast<int>(std::floor(y));
        if (inBounds(CellPos{cx, cy, 0})) {
            const uint8_t seam = raised_[static_cast<size_t>(cy * width_ + cx)];
            if ((seam & 6) != 0) {
                return (seam & 2) != 0 ? 0 : kRaisedLevel;
            }
        }
    }
    if ((level != 0 && level != kDeepLevel) || !hasDeepLevel() || !lair_->onSeam(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)))) {
        return level;
    }
    return lair_->pastSeam(x, y) >= 0.0f ? kDeepLevel : 0;
}

bool Map::mouthCell(CellPos c) const {
    if (!raised_.empty() && (c.level == 0 || c.level == kRaisedLevel) && inBounds(c) &&
        (raised_[static_cast<size_t>(c.y * width_ + c.x)] & (c.level == 0 ? 4 : 2)) != 0) {
        return true;
    }
    return hasDeepLevel() && (c.level == 0 || c.level == kDeepLevel) && lair_->onSeam(c.x, c.y);
}

bool Map::throughMouth(float x0, float y0, float x1, float y1, float& t) const {
    if (!hasDeepLevel()) {
        return false;
    }
    const float a = lair_->pastSeam(x0, y0);
    const float b = lair_->pastSeam(x1, y1);
    if ((a < 0.0f) == (b < 0.0f)) {
        return false;
    }
    t = a / (a - b);
    // A hair to one side: the line itself is the edge of two rows.
    return lair_->onSeam(static_cast<int>(std::floor(x0 + (x1 - x0) * t)), static_cast<int>(std::floor(y0 + (y1 - y0) * t)));
}

float Map::deepHeight(CellPos c) const {
    const float z = deepCorner_.empty() ? std::nanf("") : deepCorner_[static_cast<size_t>(index(c))];
    return std::isnan(z) ? groundHeight_[static_cast<size_t>(index(c))] : z;
}

float Map::skyHeight(CellPos c) const {
    if (skyCorner_.empty()) {
        return groundHeight_[static_cast<size_t>(index(c))];
    }
    const float z = skyCorner_[static_cast<size_t>(index(c))];
    return std::isnan(z) ? heightAt(static_cast<float>(c.x), static_cast<float>(c.y), kSkyLevel) : z;
}

float Map::skyNatural(int corner) const {
    const auto it = skyRock_.find(corner);
    return it != skyRock_.end() ? it->second : skyCorner_.empty() ? std::nanf("") : skyCorner_[static_cast<size_t>(corner)];
}

float Map::skyBase(CellPos c) const {
    const auto it = c.level == kSkyLevel && inBounds(c) ? skyFill_.cells.find(index(c)) : skyFill_.cells.end();
    return it != skyFill_.cells.end() ? static_cast<float>(it->second) * 0.01f : std::nanf("");
}

float Map::skyCellTop(CellPos c) const {
    float top = std::nanf("");
    for (int cy = c.y; cy <= std::min(c.y + 1, height_ - 1); ++cy) {
        for (int cx = c.x; cx <= std::min(c.x + 1, width_ - 1); ++cx) {
            top = std::fmax(top, skyNatural(cy * width_ + cx));
        }
    }
    return top;
}

void Map::fillSky(const std::vector<CellPos>& cells, float base) {
    if (!hasSkyLevel() || !std::isfinite(base)) {
        return;
    }
    const int cm = static_cast<int>(std::lround(base * 100.0f));
    const float z = static_cast<float>(cm) * 0.01f;
    for (const CellPos& c : cells) {
        if (c.level != kSkyLevel || !inBounds(c) || skyTerrain_[static_cast<size_t>(index(c))] == Terrain::Air) {
            continue;
        }
        skyFill_.cells[index(c)] = cm;
        for (int cy = c.y; cy <= std::min(c.y + 1, height_ - 1); ++cy) {
            for (int cx = c.x; cx <= std::min(c.x + 1, width_ - 1); ++cx) {
                const int corner = cy * width_ + cx;
                float& now = skyCorner_[static_cast<size_t>(corner)];
                if (!(z > now + 0.004f)) {
                    continue;  // the rock, or a higher filling beside it, stands above; or off the rock (NaN)
                }
                skyRock_.emplace(corner, now);
                skyFill_.corners[corner] = cm;
                now = z;
            }
        }
    }
    ++skyFillChanges_;
}

bool Map::restoreSkyFill(const SkyFill& fill) {
    const int count = hasSkyLevel() ? width_ * height_ : 0;
    const auto known = [count](const std::map<int, int>& at) { return at.empty() || (at.begin()->first >= 0 && at.rbegin()->first < count); };
    if (!known(fill.corners) || !known(fill.cells)) {
        return false;
    }
    for (const auto& [corner, cm] : fill.corners) {
        if (std::isnan(skyCorner_[static_cast<size_t>(corner)])) {
            return false;
        }
    }
    for (const auto& [corner, own] : skyRock_) {
        skyCorner_[static_cast<size_t>(corner)] = own;
    }
    skyRock_.clear();
    for (const auto& [corner, cm] : fill.corners) {
        float& now = skyCorner_[static_cast<size_t>(corner)];
        skyRock_.emplace(corner, now);
        now = static_cast<float>(cm) * 0.01f;
    }
    skyFill_ = fill;
    ++skyFillChanges_;
    return true;
}

void Map::setSkyTree(CellPos c, bool standing) {
    if (c.level != kSkyLevel || !surface(c)) {
        return;
    }
    UpperChunk& chunk = upperChunkFor(c);
    if (chunk.building[upperSlot(c)] != kNoEntity) {
        return;  // loading: what was built there since is up already
    }
    chunk.passage[upperSlot(c)] = standing ? Passage::Blocked : Passage::Open;
    chunk.obstacle[upperSlot(c)] = standing ? kMapSkyTreeDm : uint8_t{0};
    noteWalkable(c);
    ++buildingChanges_;
}

void Map::setSkyCell(CellPos c, Terrain terrain, float metres) {
    if (c.x < 0 || c.y < 0 || c.x + 1 >= width_ || c.y + 1 >= height_) {
        return;
    }
    makeSkyLevel();
    c.level = kSkyLevel;
    for (int dy = 0; dy <= 1; ++dy) {
        for (int dx = 0; dx <= 1; ++dx) {
            skyCorner_[static_cast<size_t>((c.y + dy) * width_ + c.x + dx)] = metres;
        }
    }
    upperChunkFor(c);
    setTerrain(c, terrain);
    noteWalkable(c);
}

Regions& Map::regions() {
    return *regions_;
}

Cover& Map::cover() {
    return *cover_;
}

const Cover& Map::cover() const {
    return *cover_;
}

Map::UpperChunk& Map::upperChunkFor(CellPos c) {
    if (upper_.empty()) {
        upper_.resize(static_cast<size_t>(kAllLevels - 1) * static_cast<size_t>(chunksX_) * static_cast<size_t>(chunksY_));
    }
    std::unique_ptr<UpperChunk>& chunk = upper_[upperChunkIndex(c)];
    if (!chunk) {
        chunk = std::make_unique<UpperChunk>();
    }
    return *chunk;
}

Roof& Map::roofSlot(CellPos c) {
    return c.level == 0 ? roof_[static_cast<size_t>(index(c))] : upperChunkFor(c).roof[upperSlot(c)];
}

void Map::setGeyser(CellPos c, bool present) {
    if (!onGround(c)) {
        return;
    }
    if (geyser_.empty()) {
        geyser_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
    }
    geyser_[static_cast<size_t>(index(c))] = present ? 1 : 0;
}

void Map::setFlowing(CellPos c, bool present) {
    if (!onGround(c)) {
        return;
    }
    if (flowing_.empty()) {
        flowing_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
    }
    flowing_[static_cast<size_t>(index(c))] = present ? 1 : 0;
}

void Map::flowAt(CellPos c, float& vx, float& vy) const {
    if (flood_ != nullptr && flood_->riverCurrent(c, vx, vy)) {
        return;
    }
    baseFlowAt(c, vx, vy);
}

void Map::setFlow(CellPos c, float vx, float vy) {
    if (!onGround(c)) {
        return;
    }
    if (flood_ != nullptr) {
        flood_->noteRiver();
    }
    if (flow_.empty()) {
        flow_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_) * 2, 0);
    }
    const size_t i = static_cast<size_t>(index(c)) * 2;
    flow_[i] = static_cast<int16_t>(std::lround(std::clamp(vx, -300.0f, 300.0f) * 100.0f));
    flow_[i + 1] = static_cast<int16_t>(std::lround(std::clamp(vy, -300.0f, 300.0f) * 100.0f));
}

float Map::waterSurface(CellPos c) const {
    if (!onGround(c)) {
        return std::nanf("");
    }
    const Terrain t = terrain_[static_cast<size_t>(index(c))];
    const float ground = groundHeight_[static_cast<size_t>(index(c))];
    if (t == Terrain::Marsh) {
        return ground + kMarshFilmM;
    }
    if (t != Terrain::Water && t != Terrain::ShallowWater) {
        return std::nanf("");
    }
    const float own = ground + (t == Terrain::Water ? kHandDeepM : kHandShallowM);
    // The table, unless the cell's ground stands above it (water put down by hand up a hill).
    return !std::isnan(waterTable_) && waterTable_ > ground ? waterTable_ : own;
}

bool Map::bridgeable(CellPos c, bool deepRiver, bool anyWater) const {
    if (!onGround(c) || hasDeck(c)) {
        return false;
    }
    const Terrain t = terrain(c);
    if (t == Terrain::ShallowWater || t == Terrain::Marsh || t == Terrain::Mud) {
        return true;
    }
    return t == Terrain::Water && (anyWater || (deepRiver && flowing(c)));
}

void Map::noteWalkable(CellPos c) {
    regions_->markDirty(c);
    // What was worked out from the walls here: the free spots beside solid shapes, and the steps too tight between trunks.
    solids_->walkableChanged(c, *this);
    if (c.level == 0) {
        refreshTrunkSteps(*this, c.x - 2, c.y - 2, c.x + 2, c.y + 2);
    }
}

void Map::setDeckHeight(CellPos c, float metres) {
    if (!onGround(c)) {
        return;
    }
    if (deckWant_.empty()) {
        deckWant_.assign(groundHeight_.size(), std::numeric_limits<float>::lowest());
    }
    deckWant_[static_cast<size_t>(index(c))] = metres;
}

void Map::setDeck(CellPos c) {
    if (!onGround(c)) {
        return;
    }
    if (deck_.empty()) {
        deck_.assign(groundHeight_.size(), std::nanf(""));
    }
    const size_t i = static_cast<size_t>(index(c));
    float top = groundHeight_[i];
    const int x1 = std::min(c.x + 1, width_ - 1);
    const int y1 = std::min(c.y + 1, height_ - 1);
    top = std::max({top, groundHeight_[static_cast<size_t>(c.y * width_ + x1)], groundHeight_[static_cast<size_t>(y1 * width_ + c.x)],
                    groundHeight_[static_cast<size_t>(y1 * width_ + x1)]});
    const float surface = waterSurface(c);
    if (!std::isnan(surface)) {
        top = std::max(top, surface);
    }
    const bool had = !std::isnan(deck_[i]);
    // A railway's or highway's bridge lies at its line's own height, level with the banks it runs on to.
    const bool wanted = !deckWant_.empty() && deckWant_[i] > std::numeric_limits<float>::lowest();
    deck_[i] = wanted ? std::max(top, deckWant_[i]) : top + kDeckLiftM;
    noteTerrain(c);
    if (!had) {
        ++deckCount_;
        noteWalkable(c);
        cover_->markDirty(c);
    }
}

void Map::clearDeck(CellPos c) {
    if (!hasDeck(c)) {
        return;
    }
    const size_t i = static_cast<size_t>(index(c));
    deck_[i] = std::nanf("");
    noteTerrain(c);
    --deckCount_;
    deckLost_.push_back(static_cast<uint32_t>(i));
    noteWalkable(c);
    cover_->markDirty(c);
}

std::vector<std::pair<int, float>> Map::decks() const {
    std::vector<std::pair<int, float>> out;
    for (size_t i = 0; i < deck_.size(); ++i) {
        if (!std::isnan(deck_[i])) {
            out.emplace_back(static_cast<int>(i), deck_[i]);
        }
    }
    return out;
}

bool Map::restoreDeck(int cell, float metres) {
    if (cell < 0 || cell >= width_ * height_) {
        return false;
    }
    const CellPos c = cellAt(cell);
    if (hasDeck(c)) {  // its bridge may be left out of the load (a def that is gone)
        deck_[static_cast<size_t>(cell)] = metres;
        noteTerrain(c);
        cover_->markDirty(c);
    }
    return true;
}

void Map::setPool(CellPos c, const PoolFloor& pool) {
    if (!onGround(c) || (hasPool(c) && poolFloor(c) == pool)) {
        return;
    }
    if (poolOf_.empty()) {
        poolOf_.assign(groundHeight_.size(), 0);
    }
    uint32_t& at = poolOf_[static_cast<size_t>(index(c))];
    if (at == 0) {
        if (poolsFree_.empty()) {
            pools_.emplace_back();
            at = static_cast<uint32_t>(pools_.size());
        } else {
            at = poolsFree_.back();
            poolsFree_.pop_back();
        }
    }
    pools_[at - 1] = pool;
    noteTerrain(c);
    noteFlood(c);
    cover_->markDirty(c);
}

void Map::clearPool(CellPos c) {
    if (!hasPool(c)) {
        return;
    }
    uint32_t& at = poolOf_[static_cast<size_t>(index(c))];
    poolsFree_.push_back(at);
    at = 0;
    noteTerrain(c);
    noteFlood(c);
    cover_->markDirty(c);
}

std::vector<uint32_t> Map::takeLostDecks() {
    std::vector<uint32_t> lost;
    lost.swap(deckLost_);
    return lost;
}

float Map::waterDepthAt(float x, float y, int level) const {
    if (level != 0 || flood_ != nullptr) {
        // Moving water (docs/design/flood.md) stands over the fixed water or on its own, on any storey.
        float flood = 0.0f;
        if (flood_ != nullptr && x >= 0.0f && y >= 0.0f && x < static_cast<float>(width_) && y < static_cast<float>(height_)) {
            const CellPos c{static_cast<int>(x), static_cast<int>(y), level};
            const float s = inBounds(c) && !flood_->hidden(c) ? flood_->surface(c) : std::nanf("");
            if (!std::isnan(s)) {
                flood = std::max(0.0f, s - heightAt(x, y, level));
            }
        }
        if (level == kDeepLevel) {
            return flood;
        }
        if (level == kSkyLevel) {
            const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
            return inBounds(c) && terrain(c) == Terrain::ShallowWater ? kHandShallowM : 0.0f;  // the streams on the tops
        }
        if (level != 0) {
            return flood;
        }
        return std::max(flood, fixedWaterDepthAt(x, y));
    }
    return fixedWaterDepthAt(x, y);
}

float Map::fixedWaterDepthAt(float x, float y) const {
    if (inOuterReach(x, y)) {
        const OuterLandPoint p = outer_->at(x, y);
        return std::isnan(p.waterLevel) ? 0.0f : std::max(0.0f, static_cast<float>(p.waterLevel - p.ground));
    }
    const CellPos c{std::clamp(static_cast<int>(std::floor(x)), 0, width_ - 1), std::clamp(static_cast<int>(std::floor(y)), 0, height_ - 1), 0};
    const float surface = waterSurface(c);
    if (std::isnan(surface)) {
        return 0.0f;
    }
    return std::max(0.0f, surface - heightAt(x, y, 0));
}

void Map::dryWater(CellPos c) {
    if (!onGround(c) || terrain(c) != Terrain::Water || flowing(c)) {
        return;
    }
    setTerrain(c, Terrain::Soil);
    dried_.push_back(static_cast<uint32_t>(index(c)));
}

void Map::restoreDried(const std::vector<uint32_t>& cells) {
    dried_.clear();
    for (const uint32_t i : cells) {
        if (i < static_cast<uint32_t>(width_) * static_cast<uint32_t>(height_)) {
            dryWater(cellAt(static_cast<int>(i)));
        }
    }
}

float Map::levelBase(CellPos c) const {
    return levelled(c) ? levelBase_[static_cast<size_t>(index(c))] : std::nanf("");
}

void Map::setLevelCorner(int corner, float metres) {
    const size_t i = static_cast<size_t>(corner);
    if (groundHeight_[i] == metres) {
        return;
    }
    if (levelMoved_.empty()) {
        levelMoved_.assign(groundHeight_.size(), 0);
    }
    groundHeight_[i] = metres;
    noteTerrain(cellAt(static_cast<int>(i)));
    levelMoved_[i] = 1;
    levelLog_.push_back(static_cast<uint32_t>(corner));
    reshapeLog_.push_back(static_cast<uint32_t>(corner));
    // A corner is shared by the four cells round it; cover and sight look at all of them.
    const CellPos c = cellAt(corner);
    for (int dy = -1; dy <= 0; ++dy) {
        for (int dx = -1; dx <= 0; ++dx) {
            const CellPos n{c.x + dx, c.y + dy, 0};
            if (inBounds(n)) {
                cover_->markDirty(n);
                noteFlood(n);
            }
        }
    }
}

void Map::raiseGround(CellPos c, float metres) {
    if (c.level == 0 && inBounds(c) && std::isfinite(metres)) {
        setLevelCorner(index(c), std::round(metres * 100.0f) / 100.0f);
    }
}

void Map::noteFlood(CellPos c) {
    if (flood_ != nullptr && c.level < kLevels) {  // no flood on the floating tops: it runs off
        flood_->noteCell(c);
    }
}

void Map::levelCells(const std::vector<CellPos>& cells, float base) { assignBases(cells, base, false); }

void Map::planCells(const std::vector<CellPos>& cells, float base) { assignBases(cells, base, true); }

void Map::assignBases(const std::vector<CellPos>& cells, float base, bool plan) {
    if (levelBase_.empty()) {
        levelBase_.assign(groundHeight_.size(), std::nanf(""));
    }
    for (const CellPos& c : cells) {
        if (onGround(c)) {
            levelBase_[static_cast<size_t>(index(c))] = base;
            setFirm(c, kFirmLevelled, true);
        }
    }
    for (const CellPos& c : cells) {
        if (!onGround(c)) {
            continue;
        }
        // Cell (x, y) spans corners x to x + 1 and y to y + 1; the last row and column of corners are the map's edge.
        for (int cy = c.y; cy <= std::min(c.y + 1, height_ - 1); ++cy) {
            for (int cx = c.x; cx <= std::min(c.x + 1, width_ - 1); ++cx) {
                bool shared = false;
                for (int ny = cy - 1; ny <= cy && !shared; ++ny) {
                    for (int nx = cx - 1; nx <= cx; ++nx) {
                        const CellPos n{nx, ny, 0};
                        if (inBounds(n)) {
                            const float other = levelBase_[static_cast<size_t>(index(n))];
                            if (!std::isnan(other) && other != base) {
                                shared = true;
                                break;
                            }
                        }
                    }
                }
                if (shared) {
                    continue;
                }
                const int corner = index(CellPos{cx, cy, 0});
                if (plan) {
                    setEarthTarget(corner, std::fabs(groundHeight_[static_cast<size_t>(corner)] - base) < 1.0e-4f ? std::nanf("") : base);
                } else {
                    setEarthTarget(corner, std::nanf(""));
                    setLevelCorner(corner, base);
                }
            }
        }
    }
}

namespace {
// The lowest corner of a footprint by the lie of the land: corners a structure beside it has already dug to its own base
// don't count, or a wall built on up a hill cell by cell would never step up and be dug in ever deeper. With no other corner
// left it is `lowest`.
float mapNaturalLowest(const Map& map, CellRect rect, float lowest) {
    float found = 1.0e9f;
    for (int cy = rect.minY; cy <= rect.minY + rect.sizeY; ++cy) {
        for (int cx = rect.minX; cx <= rect.minX + rect.sizeX; ++cx) {
            if (!map.inBounds(CellPos{cx, cy, 0})) {
                continue;
            }
            const float height = map.groundHeight(cx, cy);
            bool dug = false;
            for (int y = cy - 1; y <= cy && !dug; ++y) {
                for (int x = cx - 1; x <= cx && !dug; ++x) {
                    const CellPos c{x, y, 0};
                    dug = map.inBounds(c) && !rect.contains(c) && map.levelBase(c) == height;  // NaN (not levelled) equals nothing
                }
            }
            if (!dug) {
                found = std::min(found, height);
            }
        }
    }
    return found < 1.0e9f ? found : lowest;
}

// The base for a footprint: its lowest corner snapped to the step, or a planned base beside it within the join.
float mapChooseBase(const Map& map, CellRect rect, float natural) {
    const float snapped = std::round(natural / Map::kLevelStepM) * Map::kLevelStepM;
    float base = snapped;
    float bestDiff = Map::kLevelJoinM + 1.0f;
    for (int y = rect.minY - 1; y <= rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX - 1; x <= rect.minX + rect.sizeX; ++x) {
            const float other = map.levelBase(CellPos{x, y, 0});
            if (std::isnan(other)) {
                continue;
            }
            const float diff = std::fabs(other - snapped);
            if (diff <= Map::kLevelJoinM && (diff < bestDiff || (diff == bestDiff && other < base))) {
                base = other;
                bestDiff = diff;
            }
        }
    }
    return base;
}
}  // namespace

void Map::cornerRange(CellRect rect, float& lowest, float& highest) const {
    lowest = 1.0e9f;
    highest = -1.0e9f;
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            if (!inBounds(CellPos{x, y, 0})) {
                continue;
            }
            for (int cy = y; cy <= std::min(y + 1, height_ - 1); ++cy) {
                for (int cx = x; cx <= std::min(x + 1, width_ - 1); ++cx) {
                    const float h = groundHeight_[static_cast<size_t>(cy * width_ + cx)];
                    lowest = std::min(lowest, h);
                    highest = std::max(highest, h);
                }
            }
        }
    }
}

float Map::levelGround(CellRect rect, float atLeast) {
    if (rect.level != 0) {
        return std::nanf("");
    }
    std::vector<CellPos> cells;
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            if (inBounds(CellPos{x, y, 0})) {
                cells.push_back(CellPos{x, y, 0});
            }
        }
    }
    if (cells.empty()) {
        return std::nanf("");
    }
    float natural = 0.0f;
    float highest = 0.0f;
    cornerRange(rect, natural, highest);
    float base = mapChooseBase(*this, rect, mapNaturalLowest(*this, rect, natural));
    if (base < atLeast) {
        base = atLeast;
    }
    levelCells(cells, base);
    return base;
}

float Map::planGround(CellRect rect) {
    if (rect.level != 0) {
        return std::nanf("");
    }
    std::vector<CellPos> cells;
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            if (inBounds(CellPos{x, y, 0})) {
                cells.push_back(CellPos{x, y, 0});
            }
        }
    }
    if (cells.empty()) {
        return std::nanf("");
    }
    float natural = 0.0f;
    float highest = 0.0f;
    cornerRange(rect, natural, highest);
    // Ground all planned to one height already (Level earth, a blueprint's own ground) keeps it: the earth isn't moved yet, so
    // its lie says nothing, and a wall put on a raised plinth would take the plinth away again under it.
    float base = levelBase(cells.front());
    for (const CellPos& c : cells) {
        if (levelBase(c) != base) {
            base = std::nanf("");  // NaN (not planned) equals nothing either
        }
    }
    if (std::isnan(base)) {
        base = mapChooseBase(*this, rect, mapNaturalLowest(*this, rect, natural));
    }
    planCells(cells, base);
    return base;
}

void Map::setEarthTarget(int corner, float metres) {
    const size_t i = static_cast<size_t>(corner);
    const bool had = !earthTarget_.empty() && !std::isnan(earthTarget_[i]);
    if (std::isnan(metres)) {
        if (!had) {
            return;
        }
        earthTarget_[i] = metres;
        const auto it = std::lower_bound(earthList_.begin(), earthList_.end(), static_cast<uint32_t>(corner));
        if (it != earthList_.end() && *it == static_cast<uint32_t>(corner)) {
            earthList_.erase(it);
        }
        ++earthChanges_;
        return;
    }
    if (earthTarget_.empty()) {
        earthTarget_.assign(groundHeight_.size(), std::nanf(""));
    }
    if (had && earthTarget_[i] == metres) {
        return;
    }
    earthTarget_[i] = metres;
    if (!had) {
        earthList_.insert(std::lower_bound(earthList_.begin(), earthList_.end(), static_cast<uint32_t>(corner)), static_cast<uint32_t>(corner));
    }
    ++earthChanges_;
}

float Map::earthTarget(int corner) const {
    return earthTarget_.empty() || corner < 0 || static_cast<size_t>(corner) >= earthTarget_.size() ? std::nanf("")
                                                                                                       : earthTarget_[static_cast<size_t>(corner)];
}

namespace {
int mapEarthUnitsOf(float height, float target) {
    return static_cast<int>(std::ceil(std::fabs(target - height) / Map::kEarthUnitM - 1.0e-3f));
}
}  // namespace

bool Map::earthPending(CellPos c) const {
    if (earthList_.empty() || !onGround(c)) {
        return false;
    }
    for (int cy = c.y; cy <= std::min(c.y + 1, height_ - 1); ++cy) {
        for (int cx = c.x; cx <= std::min(c.x + 1, width_ - 1); ++cx) {
            if (!std::isnan(earthTarget_[static_cast<size_t>(cy * width_ + cx)])) {
                return true;
            }
        }
    }
    return false;
}

int Map::earthUnits(CellPos c) const {
    if (earthList_.empty() || !onGround(c)) {
        return 0;
    }
    int units = 0;
    for (int cy = c.y; cy <= std::min(c.y + 1, height_ - 1); ++cy) {
        for (int cx = c.x; cx <= std::min(c.x + 1, width_ - 1); ++cx) {
            const size_t i = static_cast<size_t>(cy * width_ + cx);
            if (!std::isnan(earthTarget_[i])) {
                units += std::max(1, mapEarthUnitsOf(groundHeight_[i], earthTarget_[i]));
            }
        }
    }
    return units;
}

int Map::earthUnits(CellRect rect) const {
    if (earthList_.empty() || rect.level != 0) {
        return 0;
    }
    // Each corner once, though four cells share it.
    int units = 0;
    for (int cy = std::max(rect.minY, 0); cy <= std::min(rect.minY + rect.sizeY, height_ - 1); ++cy) {
        for (int cx = std::max(rect.minX, 0); cx <= std::min(rect.minX + rect.sizeX, width_ - 1); ++cx) {
            const size_t i = static_cast<size_t>(cy * width_ + cx);
            if (!std::isnan(earthTarget_[i])) {
                units += std::max(1, mapEarthUnitsOf(groundHeight_[i], earthTarget_[i]));
            }
        }
    }
    return units;
}

int Map::digEarth(CellPos c, const std::function<bool(int)>& allowed) {
    if (earthList_.empty() || !onGround(c)) {
        return -1;
    }
    int best = -1;
    float bestDiff = -1.0f;
    for (int cy = c.y; cy <= std::min(c.y + 1, height_ - 1); ++cy) {
        for (int cx = c.x; cx <= std::min(c.x + 1, width_ - 1); ++cx) {
            const size_t i = static_cast<size_t>(cy * width_ + cx);
            if (std::isnan(earthTarget_[i]) || (allowed && !allowed(static_cast<int>(i)))) {
                continue;
            }
            const float diff = std::fabs(earthTarget_[i] - groundHeight_[i]);
            if (diff > bestDiff) {
                best = static_cast<int>(i);
                bestDiff = diff;
            }
        }
    }
    if (best < 0) {
        return -1;
    }
    const size_t i = static_cast<size_t>(best);
    const float target = earthTarget_[i];
    const float h = groundHeight_[i];
    if (bestDiff <= kEarthUnitM + 1.0e-4f) {
        setEarthTarget(best, std::nanf(""));
        setLevelCorner(best, target);
    } else {
        // Whole centimetres, so a save (in cm) puts back exactly this height.
        const float moved = h + (target > h ? kEarthUnitM : -kEarthUnitM);
        setLevelCorner(best, std::round(moved * 100.0f) / 100.0f);
    }
    return best;
}

void Map::cancelEarth(const std::vector<CellPos>& cells) {
    if (levelBase_.empty()) {
        return;
    }
    std::vector<int> corners;
    for (const CellPos& c : cells) {
        if (!onGround(c)) {
            continue;
        }
        bool moved = false;
        for (int cy = c.y; cy <= std::min(c.y + 1, height_ - 1); ++cy) {
            for (int cx = c.x; cx <= std::min(c.x + 1, width_ - 1); ++cx) {
                const size_t i = static_cast<size_t>(cy * width_ + cx);
                moved = moved || (!levelMoved_.empty() && levelMoved_[i] != 0);
                corners.push_back(static_cast<int>(i));
            }
        }
        if (!moved) {
            levelBase_[static_cast<size_t>(index(c))] = std::nanf("");
            setFirm(c, kFirmLevelled, false);
        }
    }
    for (const int corner : corners) {
        const float target = earthTarget(corner);
        if (std::isnan(target)) {
            continue;
        }
        const CellPos k = cellAt(corner);
        bool wanted = false;
        for (int ny = k.y - 1; ny <= k.y && !wanted; ++ny) {
            for (int nx = k.x - 1; nx <= k.x; ++nx) {
                if (levelBase(CellPos{nx, ny, 0}) == target) {
                    wanted = true;
                    break;
                }
            }
        }
        if (!wanted) {
            setEarthTarget(corner, std::nanf(""));
        }
    }
}

Map::EarthState Map::earthState() const {
    EarthState state;
    for (const uint32_t corner : earthList_) {
        state.corners.push_back(corner);
        state.targetCm.push_back(static_cast<int32_t>(std::lround(earthTarget_[corner] * 100.0f)));
    }
    return state;
}

bool Map::restoreEarthState(const EarthState& state) {
    earthTarget_.clear();
    earthList_.clear();
    if (state.corners.size() != state.targetCm.size()) {
        return false;
    }
    for (size_t k = 0; k < state.corners.size(); ++k) {
        if (state.corners[k] >= groundHeight_.size()) {
            return false;
        }
        setEarthTarget(static_cast<int>(state.corners[k]), static_cast<float>(state.targetCm[k]) / 100.0f);
    }
    return true;
}

Map::LevelState Map::levelState() const {
    LevelState state;
    for (size_t i = 0; i < levelBase_.size(); ++i) {
        if (!std::isnan(levelBase_[i])) {
            state.cells.push_back(static_cast<uint32_t>(i));
            state.cellBaseCm.push_back(static_cast<int32_t>(std::lround(levelBase_[i] * 100.0f)));
        }
    }
    for (size_t i = 0; i < levelMoved_.size(); ++i) {
        if (levelMoved_[i] != 0) {
            state.corners.push_back(static_cast<uint32_t>(i));
            state.cornerCm.push_back(static_cast<int32_t>(std::lround(groundHeight_[i] * 100.0f)));
        }
    }
    return state;
}

bool Map::restoreLevelState(const LevelState& state) {
    const size_t n = groundHeight_.size();
    if (state.cells.size() != state.cellBaseCm.size() || state.corners.size() != state.cornerCm.size()) {
        return false;
    }
    levelBase_.clear();
    levelMoved_.clear();
    levelLog_.clear();
    for (uint8_t& bits : firm_) {
        bits = static_cast<uint8_t>(bits & ~kFirmLevelled);
    }
    if (!state.cells.empty()) {
        levelBase_.assign(n, std::nanf(""));
    }
    for (size_t k = 0; k < state.cells.size(); ++k) {
        if (state.cells[k] >= n) {
            return false;
        }
        levelBase_[state.cells[k]] = static_cast<float>(state.cellBaseCm[k]) / 100.0f;
        firm_[state.cells[k]] = static_cast<uint8_t>(firm_[state.cells[k]] | kFirmLevelled);
    }
    std::vector<uint8_t> moved(state.corners.empty() ? 0 : n, 0);
    for (size_t k = 0; k < state.corners.size(); ++k) {
        if (state.corners[k] >= n) {
            return false;
        }
        setLevelCorner(static_cast<int>(state.corners[k]), static_cast<float>(state.cornerCm[k]) / 100.0f);
        moved[state.corners[k]] = 1;  // also when the height was already right
    }
    levelMoved_ = std::move(moved);
    return true;
}

uint64_t Map::levelHash() const {
    uint64_t hash = 0xCBF29CE484222325ULL;
    const auto mix = [&hash](uint64_t value) {
        hash ^= value;
        hash *= 0x100000001B3ULL;
    };
    for (size_t i = 0; i < levelBase_.size(); ++i) {
        if (!std::isnan(levelBase_[i])) {
            mix(i);
            mix(static_cast<uint64_t>(std::lround(levelBase_[i] * 100.0f)));
        }
    }
    for (size_t i = 0; i < levelMoved_.size(); ++i) {
        if (levelMoved_[i] != 0) {
            mix(i);
            mix(static_cast<uint64_t>(std::lround(groundHeight_[i] * 100.0f)));
        }
    }
    for (const uint32_t corner : earthList_) {
        mix(0xEA27ULL + corner);
        mix(static_cast<uint64_t>(std::lround(earthTarget_[corner] * 100.0f)));
    }
    return hash;
}

void Map::setBuilding(CellPos c, Entity building, Passage passage, uint8_t obstacleDm) {
    ++buildingChanges_;
    noteFlood(c);
    if (c.level != 0) {
        UpperChunk& chunk = upperChunkFor(c);
        const size_t i = upperSlot(c);
        chunk.building[i] = building;
        chunk.obstacle[i] = obstacleDm;  // cover is worked out for the ground only so far
        if (chunk.passage[i] != passage) {
            chunk.passage[i] = passage;
            noteWalkable(c);
        }
        refreshWallClimbs(c, true);
        refreshWallClimbs(CellPos{c.x, c.y, c.level - 1}, false);  // a building on the wall's top
        return;
    }
    const size_t i = static_cast<size_t>(index(c));
    building_[i] = building;
    setFirm(c, kFirmBuilt, building != kNoEntity);
    if (obstacle_[i] != obstacleDm) {
        obstacle_[i] = obstacleDm;
        cover_->markDirty(c);
    }
    if (passage_[i] != passage) {
        passage_[i] = passage;
        noteWalkable(c);
    }
    refreshWallClimbs(c, true);
}

void Map::setObstacle(CellPos c, uint8_t obstacleDm) {
    noteFlood(c);  // a door opening or closing
    if (c.level != 0) {
        upperChunkFor(c).obstacle[upperSlot(c)] = obstacleDm;
        return;
    }
    const size_t i = static_cast<size_t>(index(c));
    if (obstacle_[i] != obstacleDm) {
        obstacle_[i] = obstacleDm;
        cover_->markDirty(c);
    }
}

void Map::addLevelLink(const LevelLink& link) {
    const auto before = [](const LevelLink& a, const LevelLink& b) {
        const auto key = [](CellPos c) { return std::make_tuple(c.level, c.y, c.x); };
        return key(a.low) != key(b.low) ? key(a.low) < key(b.low) : key(a.high) < key(b.high);
    };
    levelLinks_.insert(std::upper_bound(levelLinks_.begin(), levelLinks_.end(), link, before), link);
    linkCells_.insert(linkCellKey(link.low));
    linkCells_.insert(linkCellKey(link.high));
    regions_->markDirty(link.low);
    regions_->markDirty(link.high);
}

void Map::rebuildLinkCells() {
    linkCells_.clear();
    for (const LevelLink& link : levelLinks_) {
        linkCells_.insert(linkCellKey(link.low));
        linkCells_.insert(linkCellKey(link.high));
    }
}

void Map::setWallClimb(float speedFactor, float length) {
    wallClimbSpeed_ = std::max(0.0f, speedFactor);
    wallClimbLength_ = std::max(0.5f, length);
    // Every wall climb is made again: drop them all, then look at every wall cell with a floor over it.
    const size_t before = levelLinks_.size();
    for (const LevelLink& link : levelLinks_) {
        if (link.wall) {
            regions_->markDirty(link.low);
            regions_->markDirty(link.high);
        }
    }
    levelLinks_.erase(std::remove_if(levelLinks_.begin(), levelLinks_.end(), [](const LevelLink& l) { return l.wall; }), levelLinks_.end());
    if (levelLinks_.size() != before) {
        rebuildLinkCells();
    }
    if (wallClimbSpeed_ <= 0.0f) {
        return;
    }
    for (const CellPos& floor : upperFloorCells()) {
        refreshWallClimb(CellPos{floor.x, floor.y, floor.level - 1});
    }
}

void Map::refreshWallClimb(CellPos wall) {
    if (!inBounds(wall)) {
        return;
    }
    const CellPos top{wall.x, wall.y, wall.level + 1};
    bool removed = false;
    for (auto it = levelLinks_.begin(); it != levelLinks_.end();) {
        if (it->wall && it->high == top) {
            regions_->markDirty(it->low);
            regions_->markDirty(it->high);
            it = levelLinks_.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    if (removed) {
        rebuildLinkCells();
    }
    if (wallClimbSpeed_ <= 0.0f || !inBounds(top) || passage(wall) != Passage::Blocked || buildingAt(wall) == kNoEntity ||
        obstacleDm(wall) < kObstacleTallDm || !walkable(top)) {
        return;
    }
    static constexpr int kDx[4] = {0, 1, 0, -1};
    static constexpr int kDy[4] = {1, 0, -1, 0};
    for (int d = 0; d < 4; ++d) {
        const CellPos low{wall.x + kDx[d], wall.y + kDy[d], wall.level};
        const CellPos above{low.x, low.y, low.level + 1};
        // From open air outside the wall: not from under a floor, where the climb would go through the ceiling.
        if (!walkable(low) || !inBounds(above) || terrain(above) != Terrain::Air) {
            continue;
        }
        LevelLink link;
        link.low = low;
        link.high = top;
        link.building = buildingAt(wall);
        link.length = wallClimbLength_;
        link.speedFactor = wallClimbSpeed_;
        link.wall = true;
        addLevelLink(link);
    }
}

void Map::refreshWallClimbs(CellPos wall, bool around) {
    if (wallClimbSpeed_ <= 0.0f) {
        return;
    }
    refreshWallClimb(wall);
    if (around) {
        refreshWallClimb(CellPos{wall.x + 1, wall.y, wall.level});
        refreshWallClimb(CellPos{wall.x - 1, wall.y, wall.level});
        refreshWallClimb(CellPos{wall.x, wall.y + 1, wall.level});
        refreshWallClimb(CellPos{wall.x, wall.y - 1, wall.level});
    }
}

void Map::removeLevelLinks(Entity building) {
    for (auto it = levelLinks_.begin(); it != levelLinks_.end();) {
        if (it->building == building) {
            regions_->markDirty(it->low);
            regions_->markDirty(it->high);
            it = levelLinks_.erase(it);
        } else {
            ++it;
        }
    }
    rebuildLinkCells();
}

bool Map::stairwell(CellPos c) const {
    if (c.level < 1 || !inBounds(c)) {
        return false;
    }
    const Entity below = buildingAt(CellPos{c.x, c.y, c.level - 1});
    if (below == kNoEntity) {
        return false;
    }
    for (const LevelLink& link : levelLinks_) {
        if (!link.wall && link.building == below) {
            return true;
        }
    }
    return false;
}

const LevelLink* Map::levelLinkBetween(CellPos a, CellPos b) const {
    for (const LevelLink& link : levelLinks_) {
        if ((link.low == a && link.high == b) || (link.low == b && link.high == a)) {
            return &link;
        }
    }
    return nullptr;
}

void Map::clearBuilding(CellPos c) {
    setBuilding(c, kNoEntity, Passage::Open, 0);
    setFence(c, 0);
}

void Map::setFence(CellPos c, int kind) {
    if (c.level != 0 || !inBounds(c)) {
        return;
    }
    if (fence_.empty()) {
        if (kind == 0) {
            return;
        }
        fence_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
    }
    uint8_t& slot = fence_[static_cast<size_t>(index(c))];
    if (slot != static_cast<uint8_t>(kind)) {
        slot = static_cast<uint8_t>(kind);
        ++buildingChanges_;
    }
}

void Map::setStandingSolid(CellPos c, float radius) {
    if (c.level != 0 || !inBounds(c) || radius <= 0.0f) {
        return;
    }
    standing_[index(c)] = static_cast<uint8_t>(std::clamp(std::lround(radius * 100.0f), 1L, 255L));
    setTrunk(c, 0.0f);
}

void Map::clearStandingSolid(CellPos c) {
    if (hasStandingSolid(c)) {
        standing_.erase(index(c));
        setTrunk(c, 0.0f);
    }
}

bool Map::canDigDeep(CellPos c) const {
    if (c.level != kDeepLevel || !inBounds(c) || terrain(c) != Terrain::Rock || !lair_->canDig(c.x, c.y)) {
        return false;
    }
    constexpr float kRoofM = 4.5f;  // a gallery's height and the earth that has to stay over it
    return lair_->floorAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f) + kRoofM < groundHeight(CellPos{c.x, c.y, 0});
}

bool Map::digDeep(CellPos c) {
    if (!canDigDeep(c)) {
        return false;
    }
    lair_->dig(c.x, c.y);
    setTerrain(c, Terrain::RoughStone);
    upperChunkFor(c).roof[upperSlot(c)] = Roof::Thick;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const CellPos n{c.x + dx, c.y + dy, kDeepLevel};
            if (!inBounds(n)) {
                continue;
            }
            if (terrain(n) == Terrain::Air && !mouthCell(n)) {
                setTerrain(n, Terrain::Rock);
            }
            addScar(n, 255);  // the hive's hide goes with the earth it grew on
        }
    }
    return true;
}

void Map::breakLairProp(size_t prop) {
    if (!hasDeepLevel() || prop >= lair_->props().size() || lair_->props()[prop].gone) {
        return;
    }
    lair_->breakProp(prop);
    const LairProp& p = lair_->props()[prop];
    for (int i = p.firstSolid; i < p.firstSolid + p.solidCount; ++i) {
        const CellPos& at = lair_->solids()[static_cast<size_t>(i)].first;
        const CellPos c{at.x, at.y, kDeepLevel};
        if (buildingAt(c) == kNoEntity) {
            setBuilding(c, kNoEntity, Passage::Open, 0);
        }
    }
}

uint8_t Map::scar(CellPos c) const {
    if (scars_.empty() || !inBounds(c) || (c.level != 0 && c.level != kDeepLevel)) {
        return 0;
    }
    const auto it = scars_.find(index(c) + (c.level == 0 ? 0 : width_ * height_));
    return it == scars_.end() ? uint8_t{0} : it->second;
}

void Map::addScar(CellPos c, int amount) {
    if (amount <= 0 || !inBounds(c) || (c.level != 0 && c.level != kDeepLevel)) {
        return;
    }
    uint8_t& slot = scars_[index(c) + (c.level == 0 ? 0 : width_ * height_)];
    slot = static_cast<uint8_t>(std::min(255, static_cast<int>(slot) + amount));
    if (c.level == kDeepLevel) {
        lair_->setCut(c.x, c.y, slot);
    }
}

bool Map::restoreScars(const std::map<int, uint8_t>& scars) {
    const int ground = width_ * height_;
    for (const auto& [i, amount] : scars) {
        if (i < 0 || i >= ground * (hasDeepLevel() ? 2 : 1) || amount == 0) {
            return false;
        }
    }
    scars_ = scars;
    for (const auto& [i, amount] : scars_) {
        if (i >= ground) {
            const CellPos c = cellAt(i - ground);
            lair_->setCut(c.x, c.y, amount);
        }
    }
    return true;
}

bool Map::setTrunk(CellPos c, float radius) {
    if (c.level != 0 || !inBounds(c)) {
        return false;
    }
    uint8_t cm = radius > 0.0f ? static_cast<uint8_t>(std::clamp(std::lround(radius * 100.0f), 1L, 255L)) : uint8_t{0};
    if (!standing_.empty()) {
        if (const auto it = standing_.find(index(c)); it != standing_.end()) {
            cm = std::max(cm, it->second);
        }
    }
    if (trunk_.empty()) {
        if (cm == 0) {
            return false;
        }
        trunk_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
    }
    uint8_t& slot = trunk_[static_cast<size_t>(index(c))];
    if (slot == cm) {
        return false;
    }
    trunkCount_ += (cm != 0 ? 1 : 0) - (slot != 0 ? 1 : 0);
    slot = cm;
    return true;
}

void Map::setTightSteps(CellPos c, uint8_t steps) {
    if (c.level != 0 || !inBounds(c)) {
        return;
    }
    if (tight_.empty()) {
        if (steps == 0) {
            return;
        }
        tight_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
    }
    tight_[static_cast<size_t>(index(c))] = steps;
}

void Map::plantSpot(int cellIndex, int x, int y, float& px, float& py) {
    // The same hash and spread as UTerrainSubsystem's plant placement (TerrHash of the index + 0x517CC1B7).
    uint64_t v = static_cast<uint64_t>(cellIndex) + 0x517CC1B7ULL;
    v += 0x9E3779B97F4A7C15ULL;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ULL;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EBULL;
    v = v ^ (v >> 31);
    const float r1 = static_cast<float>(v & 0xFFFF) / 65535.0f;
    const float r2 = static_cast<float>((v >> 16) & 0xFFFF) / 65535.0f;
    px = static_cast<float>(x) + 0.5f + (r1 - 0.5f) * 0.7f;
    py = static_cast<float>(y) + 0.5f + (r2 - 0.5f) * 0.7f;
}

void Map::dent(CellPos corner, float metres) {
    if (corner.level == 0 && inBounds(corner) && std::isfinite(metres)) {
        setLevelCorner(index(corner), std::round(metres * 100.0f) / 100.0f);  // whole centimetres, as a save keeps them
    }
}

void Map::setGroundHeight(CellPos c, float metres) {
    if (c.level != 0 || !inBounds(c)) {
        return;
    }
    groundHeight_[static_cast<size_t>(index(c))] = metres;
    noteTerrain(c);
    cover_->markDirty(c);
    // A height is a corner shared by the four cells round it.
    noteFlood(c);
    noteFlood(CellPos{c.x - 1, c.y, 0});
    noteFlood(CellPos{c.x, c.y - 1, 0});
    noteFlood(CellPos{c.x - 1, c.y - 1, 0});
}

void Map::setTerrain(CellPos c, Terrain terrain) {
    if (c.level >= kSkyLevel && inBounds(c)) {
        std::vector<Terrain>& own = c.level == kSkyLevel ? skyTerrain_ : deepTerrain_;
        if (own.empty()) {
            return;
        }
        Terrain& slot = own[static_cast<size_t>(index(c))];
        if (slot != terrain) {
            upperChunkFor(c);
            slot = terrain;
            noteWalkable(c);
        }
        return;
    }
    if (c.level != 0 || terrain == Terrain::Air || terrain == Terrain::UpperFloor) {
        return;  // upper floors are laid with setUpperFloor
    }
    const size_t i = static_cast<size_t>(index(c));
    if (terrain_[i] == terrain) {
        return;
    }
    const bool walkableBefore = groundWalkable(c);
    const uint8_t obstacleBefore = obstacleDm(c);
    const bool wasRock = terrain_[i] == Terrain::Rock;
    terrain_[i] = terrain;
    noteTerrain(c);
    noteFlood(c);
    if (wasRock && terrain != Terrain::Rock && roof_[i] == Roof::Thick) {
        hollow_.push_back(static_cast<int>(i));  // mined out under the mountain's roof
        ++rockChanges_;
    } else if (!wasRock && terrain == Terrain::Rock) {
        hollow_.erase(std::remove(hollow_.begin(), hollow_.end(), static_cast<int>(i)), hollow_.end());
    }
    if (groundWalkable(c) != walkableBefore) {
        noteWalkable(c);
        refreshWallClimbs(c, true);
    }
    if (obstacleDm(c) != obstacleBefore) {
        cover_->markDirty(c);
    }
}

void Map::setThickRoof(CellPos c, bool thick) {
    if (c.level != 0 || !inBounds(c)) {
        return;
    }
    const size_t i = static_cast<size_t>(index(c));
    if ((roof_[i] == Roof::Thick) == thick) {
        return;
    }
    noteTerrain(c);
    roof_[i] = thick ? Roof::Thick : Roof::None;
    ++rockChanges_;
    if (terrain_[i] != Terrain::Rock) {
        if (thick) {
            hollow_.push_back(static_cast<int>(i));
        } else {
            hollow_.erase(std::remove(hollow_.begin(), hollow_.end(), static_cast<int>(i)), hollow_.end());
        }
    }
}

bool Map::setUpperFloor(CellPos c, bool floor) {
    if (c.level < 1 || !inBounds(c)) {
        return false;
    }
    if (upperFloor(c) == floor) {
        return true;
    }
    if (!floor && isRaised(c)) {
        return false;  // part of the land
    }
    upperChunkFor(c).floor[upperSlot(c)] = floor ? 1 : 0;
    ++upperFloorChanges_;
    noteFlood(c);
    noteWalkable(c);
    refreshWallClimbs(CellPos{c.x, c.y, c.level - 1}, true);  // the wall under it, and the walls it roofs the front of
    refreshWallClimbs(c, true);                                // a wall standing on this floor, and its neighbours'
    // The cell below gained or lost its roof; rooms below see it through buildingChanges.
    ++buildingChanges_;
    return true;
}

DefId Map::upperFloorStyle(CellPos c) const {
    if (c.level < 1 || !inBounds(c)) {
        return DefId{};
    }
    const UpperChunk* chunk = upperChunk(c);
    const int value = chunk != nullptr ? chunk->floor[upperSlot(c)] : 0;
    return value >= 2 && static_cast<size_t>(value - 2) < floorStyles_.size() ? floorStyles_[static_cast<size_t>(value - 2)] : DefId{};
}

bool Map::setUpperFloorStyle(CellPos c, DefId style) {
    if (!upperFloor(c)) {
        return false;
    }
    uint8_t value = 1;
    if (style.valid()) {
        auto it = std::find(floorStyles_.begin(), floorStyles_.end(), style);
        if (it == floorStyles_.end()) {
            if (floorStyles_.size() >= 254) {
                return false;
            }
            floorStyles_.push_back(style);
            it = floorStyles_.end() - 1;
        }
        value = static_cast<uint8_t>(2 + (it - floorStyles_.begin()));
    }
    uint8_t& slot = upperChunkFor(c).floor[upperSlot(c)];
    if (slot != value) {
        slot = value;
        ++upperFloorChanges_;
    }
    return true;
}

std::vector<CellPos> Map::upperFloorCells() const {
    std::vector<CellPos> out;
    for (size_t k = 0; k < upper_.size(); ++k) {
        const UpperChunk* chunk = upper_[k].get();
        if (chunk == nullptr) {
            continue;
        }
        const int perLevel = chunksX_ * chunksY_;
        const int level = static_cast<int>(k) / perLevel + 1;
        const int x0 = static_cast<int>(k) % perLevel % chunksX_ * kUpperChunk;
        const int y0 = static_cast<int>(k) % perLevel / chunksX_ * kUpperChunk;
        for (int i = 0; i < UpperChunk::kCells; ++i) {
            if (chunk->floor[static_cast<size_t>(i)] != 0) {
                const CellPos c{x0 + i % kUpperChunk, y0 + i / kUpperChunk, level};
                if (!isRaised(c)) {  // that is land, nobody's floor
                    out.push_back(c);
                }
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const CellPos& a, const CellPos& b) {
        return a.level != b.level ? a.level < b.level : (a.y != b.y ? a.y < b.y : a.x < b.x);
    });
    return out;
}

std::vector<CellPos> Map::upperBuildingCells() const {
    std::vector<CellPos> out;
    for (size_t k = 0; k < upper_.size(); ++k) {
        const UpperChunk* chunk = upper_[k].get();
        if (chunk == nullptr) {
            continue;
        }
        const int perLevel = chunksX_ * chunksY_;
        const int level = static_cast<int>(k) / perLevel + 1;
        const int x0 = static_cast<int>(k) % perLevel % chunksX_ * kUpperChunk;
        const int y0 = static_cast<int>(k) % perLevel / chunksX_ * kUpperChunk;
        for (int i = 0; i < UpperChunk::kCells; ++i) {
            if (chunk->building[static_cast<size_t>(i)] != kNoEntity) {
                out.push_back(CellPos{x0 + i % kUpperChunk, y0 + i / kUpperChunk, level});
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const CellPos& a, const CellPos& b) {
        return a.level != b.level ? a.level < b.level : (a.y != b.y ? a.y < b.y : a.x < b.x);
    });
    return out;
}

uint64_t Map::upperFloorHash() const {
    uint64_t hash = 0xCBF29CE484222325ULL;
    for (size_t k = 0; k < upper_.size(); ++k) {
        const UpperChunk* chunk = upper_[k].get();
        if (chunk == nullptr) {
            continue;
        }
        for (int i = 0; i < UpperChunk::kCells; ++i) {
            if (chunk->floor[static_cast<size_t>(i)] != 0) {
                hash ^= static_cast<uint64_t>(k) * static_cast<uint64_t>(UpperChunk::kCells) + static_cast<uint64_t>(i);
                hash *= 0x100000001B3ULL;
                if (const uint8_t value = chunk->floor[static_cast<size_t>(i)]; value >= 2) {
                    // A floor's look (the def that laid it), by def id, not the order the map met them in.
                    hash ^= static_cast<uint64_t>(floorStyles_[static_cast<size_t>(value - 2)].value) + 0x51ULL;
                    hash *= 0x100000001B3ULL;
                }
            }
        }
    }
    return hash;
}

float mapHillShare(int hilliness) {
    static constexpr float kShares[] = {0.15f, 0.20f, 0.25f, 0.30f, 0.35f};  // Flat ... Impassable
    return kShares[std::clamp(hilliness, 0, 4)];
}

namespace {

// The value of `field` that `share` of the cells are above, from every fourth cell each way.
float mapGenThreshold(const std::vector<float>& field, int width, int height, float share) {
    std::vector<float> sample;
    sample.reserve(static_cast<size_t>((width / 4 + 1) * (height / 4 + 1)));
    for (int y = 0; y < height; y += 4) {
        for (int x = 0; x < width; x += 4) {
            sample.push_back(field[static_cast<size_t>(y * width + x)]);
        }
    }
    const float keep = mapGenClamp01(1.0f - share);
    const size_t k = std::min(sample.size() - 1, static_cast<size_t>(keep * static_cast<float>(sample.size())));
    std::nth_element(sample.begin(), sample.begin() + static_cast<std::ptrdiff_t>(k), sample.end());
    return sample[k];
}

}  // namespace

std::vector<float> Map::generateFlatLand() {
    const size_t cells = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    const float midX = static_cast<float>(width_) * 0.5f;
    const float midY = static_cast<float>(height_) * 0.5f;
    std::vector<float> hill(cells);
    std::vector<float> lake(cells);
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);
            const float dx = fx - midX;
            const float dy = fy - midY;
            const float middle = mapGenSmooth(mapGenClamp01(1.0f - std::sqrt(dx * dx + dy * dy) / kMiddleClearM));
            const size_t i = static_cast<size_t>(y * width_ + x);
            hill[i] = 0.65f * mapGenValueNoise(seed_, fx, fy, 260.0f, 70) + 0.35f * mapGenValueNoise(seed_, fx, fy, 110.0f, 71) -
                      0.5f * middle + mapPlanHill(plan_.get(), fx, fy);
            lake[i] = 0.8f * mapGenValueNoise(seed_, fx, fy, 170.0f, 80) + 0.2f * mapGenValueNoise(seed_, fx, fy, 60.0f, 81) -
                      0.6f * middle + mapPlanLake(plan_.get(), fx, fy);
        }
    }
    const float hillAt = mapGenThreshold(hill, width_, height_, hills_ * kHillFootprint);
    // Mountain ranges (docs/design/mountains.md): the share of the map over the threshold.
    std::vector<float> mtn;
    float mtnAt = 0.0f;
    if (mountains_ > 0.0f) {
        mtn.resize(cells);
        const float angle = mapGenMountainAngle(seed_);
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                const float fx = static_cast<float>(x);
                const float fy = static_cast<float>(y);
                const float edgeIn = static_cast<float>(std::min(std::min(x, width_ - 1 - x), std::min(y, height_ - 1 - y)));
                mtn[static_cast<size_t>(y * width_ + x)] =
                    mapGenMountainField(seed_, angle, fx, fy, edgeIn, std::hypot(fx - midX, fy - midY), mapGenMountainClear(width_, height_)) +
                    mapPlanMountain(plan_.get(), fx, fy);
            }
        }
        mtnAt = mapGenThreshold(mtn, width_, height_, mountains_);
    }
    // Lakes stay out of the hill areas and the ranges, so they are chosen from the rest (pushed down smoothly, so no
    // lake shore is cut off sharp at a hill's foot).
    for (size_t i = 0; i < cells; ++i) {
        lake[i] -= mapGenSmooth(mapGenClamp01((hill[i] - (hillAt - 2.0f * kHillRamp)) / kHillRamp));
        if (!mtn.empty()) {
            lake[i] -= mapGenSmooth(mapGenClamp01((mtn[i] - (mtnAt - 0.08f)) / 0.06f));
        }
    }
    const float lakeAt = mapGenThreshold(lake, width_, height_, kLakeShare * std::min(1.0f, river_));
    const float deepBelowM = kDeepBelow * kMapGenMaxHeight;
    std::vector<float> rise(cells, 0.0f);
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);
            const size_t i = static_cast<size_t>(y * width_ + x);
            const float roll = 0.75f * mapGenValueNoise(seed_, fx, fy, 220.0f, 60) + 0.25f * mapGenValueNoise(seed_, fx, fy, 90.0f, 61);
            float ground = kPlainLowM + kPlainRiseM * roll + mapPlanRoll(plan_.get(), fx, fy);
            const float up = mapGenClamp01((hill[i] - hillAt) / kHillRamp);
            if (up > 0.0f) {
                const float detail = 0.7f * mapGenValueNoise(seed_, fx, fy, 48.0f, 72) + 0.3f * mapGenValueNoise(seed_, fx, fy, 20.0f, 73);
                rise[i] = kHillTopM * mapGenSmooth(up) * (0.6f + 0.4f * detail) * mapPlanHillShare(plan_.get(), fx, fy);
                ground += rise[i];
            }
            const float down = mapGenClamp01((lake[i] - lakeAt) / kLakeRamp);
            if (down > 0.0f) {
                ground += (kLakeBedM - ground) * mapGenSmooth(down);
            }
            groundHeight_[i] = ground;
        }
    }
    // The highest hilltops are bare rock: a share of the map that follows the hills, so every seed has
    // stone and ore to mine, but never on a low mound nor only on the very tops.
    const float rockAt = std::clamp(mapGenThreshold(rise, width_, height_, hills_ * kRockOfHills), kHillRockMinM, kHillRockMaxM);
    for (size_t i = 0; i < cells; ++i) {
        const float ground = groundHeight_[i];
        if (ground < deepBelowM) {
            terrain_[i] = Terrain::Water;
        } else if (ground < waterTable_) {
            terrain_[i] = Terrain::ShallowWater;
        } else if (ground < waterTable_ + kBeachAboveWaterM) {
            terrain_[i] = Terrain::Sand;
        } else if ((rise[i] > 0.0f && rise[i] + mapGenRockEdge(seed_, static_cast<float>(i % static_cast<size_t>(width_)),
                                                              static_cast<float>(i / static_cast<size_t>(width_))) > rockAt) || (!mtn.empty() && mtn[i] > mtnAt)) {
            terrain_[i] = Terrain::Rock;
            roof_[i] = Roof::Thick;
        } else {
            terrain_[i] = Terrain::Soil;
        }
    }
    if (!mtn.empty()) {
        mountainDepth_.assign(cells, -1.0f);
        for (size_t i = 0; i < cells; ++i) {
            if (terrain_[i] == Terrain::Rock && mtn[i] > mtnAt) {
                mountainDepth_[i] = mapGenClamp01((mtn[i] - mtnAt) / kMtnRamp);
            }
        }
    }
    return rise;
}

// The ranges' rock rises (docs/design/mountains.md): each rock cell of a range stands as high as its slope from the
// nearest open ground allows, up to the range's peak there; in the cliff stretches it starts with a sheer face. Run
// after the rivers, so a valley cut through a range gets rock walls. Past the map's edge counts as more rock, so a
// range at the edge goes on at full height into the land beyond.
void Map::raiseMountains() {
    if (mountainDepth_.empty()) {
        return;
    }
    const size_t cells = mountainDepth_.size();
    // Chamfer distance (3-4) from the nearest cell that isn't rock, in metres.
    constexpr float kFar = 1.0e6f;
    std::vector<float> dist(cells, kFar);
    std::vector<int> foot(cells, -1);  // the open cell each rock cell is nearest: its stretch of the range's foot
    for (size_t i = 0; i < cells; ++i) {
        if (terrain_[i] != Terrain::Rock) {
            dist[i] = 0.0f;
            foot[i] = static_cast<int>(i);
        }
    }
    const auto relax = [&](int x, int y, int dx, int dy, float step) {
        const int nx = x + dx;
        const int ny = y + dy;
        if (nx < 0 || ny < 0 || nx >= width_ || ny >= height_) {
            return;
        }
        const size_t i = static_cast<size_t>(y * width_ + x);
        const size_t n = static_cast<size_t>(ny * width_ + nx);
        if (dist[n] + step < dist[i]) {
            dist[i] = dist[n] + step;
            foot[i] = foot[n];
        }
    };
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            relax(x, y, -1, 0, 1.0f);
            relax(x, y, 0, -1, 1.0f);
            relax(x, y, -1, -1, 1.4142f);
            relax(x, y, 1, -1, 1.4142f);
        }
    }
    for (int y = height_ - 1; y >= 0; --y) {
        for (int x = width_ - 1; x >= 0; --x) {
            relax(x, y, 1, 0, 1.0f);
            relax(x, y, 0, 1, 1.0f);
            relax(x, y, 1, 1, 1.4142f);
            relax(x, y, -1, 1, 1.4142f);
        }
    }
    rockHeight_.assign(cells, kRockBlockM);
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const size_t i = static_cast<size_t>(y * width_ + x);
            const float depth = mountainDepth_[i];
            if (terrain_[i] != Terrain::Rock || depth < 0.0f) {
                continue;
            }
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);
            const float in = std::min(dist[i], kFar) - 0.5f;
            const float peak = mapGenMountainPeak(seed_, fx, fy, depth);
            // A cliff is a stretch of the foot: every cell behind it that is nearest to it stands on it.
            float cliff = 0.0f;
            if (foot[i] >= 0) {
                cliff = mapGenCliff(seed_, static_cast<float>(foot[i] % width_), static_cast<float>(foot[i] / width_));
            }
            const float rise = cliff * kCliffM + mapGenMountainSlope(seed_, fx, fy) * in;
            // Rough rock: the surface wanders a little, more the higher it stands.
            const float rough = 0.7f * mapGenValueNoise(seed_, fx, fy, 23.0f, 87) + 0.3f * mapGenValueNoise(seed_, fx, fy, 8.0f, 88) - 0.5f;
            const float crest = 0.5f + 0.75f * mapGenCrest(seed_, fx, fy);
            const float h = std::max(0.0f, std::min(peak * crest, cliff * kCliffM + (rise - cliff * kCliffM) * std::lerp(1.0f, crest, 0.7f)));
            rockHeight_[i] = kRockBlockM + std::max(0.0f, h + rough * 0.25f * std::min(h, 40.0f));
        }
    }
    // Soften the inside of the ranges (the distance field draws straight creases), keeping the foot and the cliffs crisp.
    std::vector<float> top(cells);
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t i = 0; i < cells; ++i) {
            top[i] = groundHeight_[i] + rockHeight_[i];
        }
        for (int y = 1; y < height_ - 1; ++y) {
            for (int x = 1; x < width_ - 1; ++x) {
                const size_t i = static_cast<size_t>(y * width_ + x);
                if (terrain_[i] != Terrain::Rock || mountainDepth_[i] < 0.0f || dist[i] < 3.5f) {
                    continue;
                }
                float sum = 0.0f;
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const size_t j = static_cast<size_t>((y + dy) * width_ + x + dx);
                        if (terrain_[j] == Terrain::Rock) {
                            sum += top[j];
                            ++n;
                        }
                    }
                }
                rockHeight_[i] = std::max(kRockBlockM, sum / static_cast<float>(n) - groundHeight_[i]);
            }
        }
    }
    // The rock's beds step the slopes into cliff bands and ledges. Fading out at the map's edge, where the land beyond
    // is drawn from the plain field.
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const size_t i = static_cast<size_t>(y * width_ + x);
            if (terrain_[i] != Terrain::Rock || mountainDepth_[i] < 0.0f || dist[i] < 1.5f) {
                continue;
            }
            const float over = rockHeight_[i] - kRockBlockM;
            const float edgeIn = static_cast<float>(std::min({x, y, width_ - 1 - x, height_ - 1 - y}));
            const float stepped = mapGenBeds(seed_, static_cast<float>(x), static_cast<float>(y), over);
            rockHeight_[i] = kRockBlockM + std::lerp(over, stepped, mapGenClamp01(edgeIn / 24.0f));
        }
    }
}

// Waterfalls off the tallest straight faces of the ranges (docs/design/mountains.md "Waterfalls"): a few per map,
// none in a dry biome, each falling into a plunge pool dug below the water table at the face's foot, so the pool is
// real water like a lake's.
void Map::addWaterfalls() {
    if (mountainDepth_.empty() || rockHeight_.empty() || std::isnan(waterTable_) || river_ < 0.05f) {
        return;
    }
    const int want = std::clamp(static_cast<int>(std::lround(mountains_ / 0.05f)), 1, 3);
    const float midX = static_cast<float>(width_) * 0.5f;
    const float midY = static_cast<float>(height_) * 0.5f;
    const auto at = [&](int x, int y) { return static_cast<size_t>(y * width_ + x); };
    const auto open = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= width_ || y >= height_) {
            return false;
        }
        const Terrain t = terrain_[at(x, y)];
        return t == Terrain::Soil || t == Terrain::Sand || t == Terrain::Marsh || t == Terrain::Mud;
    };
    struct Candidate {
        float score;
        int x, y, dx, dy;
    };
    std::vector<Candidate> found;
    constexpr int kMargin = 16;
    for (int y = kMargin; y < height_ - kMargin; ++y) {
        for (int x = kMargin; x < width_ - kMargin; ++x) {
            const size_t i = at(x, y);
            if (terrain_[i] != Terrain::Rock || mountainDepth_[i] < 0.0f || rockHeight_[i] < kFallMinM) {
                continue;
            }
            if (std::hypot(static_cast<float>(x) - midX, static_cast<float>(y) - midY) < kMiddleClearM + 20.0f) {
                continue;
            }
            static constexpr int kDirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            for (const auto& d : kDirs) {
                // A straight face three cells wide, open ground in front of all of it and the pool's ground.
                const int sx = d[1] != 0 ? 1 : 0;
                const int sy = d[0] != 0 ? 1 : 0;
                bool ok = true;
                for (int k = -1; k <= 1 && ok; ++k) {
                    const int fx = x + sx * k;
                    const int fy = y + sy * k;
                    ok = terrain_[at(fx, fy)] == Terrain::Rock && rockHeight_[at(fx, fy)] >= kFallMinM * 0.8f && open(fx + d[0], fy + d[1]);
                }
                if (!ok) {
                    continue;
                }
                int rock = 0;
                int total = 0;
                const float cx = static_cast<float>(x) + 0.5f + static_cast<float>(d[0]) * (kFallPoolR + 0.5f);
                const float cy = static_cast<float>(y) + 0.5f + static_cast<float>(d[1]) * (kFallPoolR + 0.5f);
                for (int py = static_cast<int>(cy - kFallPoolR); py <= static_cast<int>(cy + kFallPoolR); ++py) {
                    for (int px = static_cast<int>(cx - kFallPoolR); px <= static_cast<int>(cx + kFallPoolR); ++px) {
                        if (std::hypot(static_cast<float>(px) + 0.5f - cx, static_cast<float>(py) + 0.5f - cy) > kFallPoolR) {
                            continue;
                        }
                        ++total;
                        if (px < 0 || py < 0 || px >= width_ || py >= height_ || terrain_[at(px, py)] == Terrain::Rock ||
                            terrain_[at(px, py)] == Terrain::Water) {
                            ++rock;
                        }
                    }
                }
                if (total == 0 || rock * 8 > total) {
                    continue;
                }
                const float noise = mapGenLattice(seed_, x, y, 98);
                found.push_back({rockHeight_[i] + 20.0f * noise, x, y, d[0], d[1]});
            }
        }
    }
    std::sort(found.begin(), found.end(), [](const Candidate& a, const Candidate& b) {
        return a.score != b.score ? a.score > b.score : (a.y != b.y ? a.y < b.y : a.x < b.x);
    });
    const float deepBelowM = kDeepBelow * kMapGenMaxHeight;
    for (const Candidate& c : found) {
        if (static_cast<int>(waterfalls_.size()) >= want) {
            break;
        }
        const float lipX = static_cast<float>(c.x) + 0.5f + 0.5f * static_cast<float>(c.dx);
        const float lipY = static_cast<float>(c.y) + 0.5f + 0.5f * static_cast<float>(c.dy);
        bool near = false;
        for (const Waterfall& w : waterfalls_) {
            near = near || std::hypot(w.x - lipX, w.y - lipY) < kFallSpacingM;
        }
        if (near || terrain_[at(c.x, c.y)] != Terrain::Rock) {
            continue;
        }
        Waterfall w;
        w.x = lipX;
        w.y = lipY;
        w.nx = static_cast<float>(c.dx);
        w.ny = static_cast<float>(c.dy);
        w.widthM = 1.6f + 2.4f * mapGenLattice(seed_, c.x, c.y, 99);
        w.poolX = static_cast<float>(c.x) + 0.5f + static_cast<float>(c.dx) * (kFallPoolR + 0.5f);
        w.poolY = static_cast<float>(c.y) + 0.5f + static_cast<float>(c.dy) * (kFallPoolR + 0.5f);
        w.poolRadiusM = kFallPoolR;
        w.bottomM = waterTable_;
        // The pool: deep in the middle, shallows round it, a bank up to the old ground. Rock in reach keeps its top but
        // its foot goes down with the pool, so the face meets the water.
        const float reach = kFallPoolR + kFallBankM;
        for (int py = static_cast<int>(w.poolY - reach) - 1; py <= static_cast<int>(w.poolY + reach) + 1; ++py) {
            for (int px = static_cast<int>(w.poolX - reach) - 1; px <= static_cast<int>(w.poolX + reach) + 1; ++px) {
                if (px < 0 || py < 0 || px >= width_ || py >= height_) {
                    continue;
                }
                const float r = std::hypot(static_cast<float>(px) + 0.5f - w.poolX, static_cast<float>(py) + 0.5f - w.poolY);
                if (r > reach) {
                    continue;
                }
                const size_t i = at(px, py);
                const float old = groundHeight_[i];
                float target;
                if (r <= kFallPoolR) {
                    target = waterTable_ - (0.5f + 1.6f * mapGenSmooth(1.0f - r / kFallPoolR));
                } else {
                    const float bank = waterTable_ + 0.25f;
                    target = bank + (std::max(old, bank) - bank) * mapGenSmooth((r - kFallPoolR) / kFallBankM);
                }
                if (target >= old) {
                    continue;
                }
                if (terrain_[i] == Terrain::Rock) {
                    rockHeight_[i] += old - target;  // the top stays where it was
                    groundHeight_[i] = target;
                    continue;
                }
                groundHeight_[i] = target;
                roof_[i] = Roof::None;
                if (target < deepBelowM) {
                    terrain_[i] = Terrain::Water;
                } else if (target < waterTable_) {
                    terrain_[i] = Terrain::ShallowWater;
                } else if (target < waterTable_ + kBeachAboveWaterM) {
                    terrain_[i] = Terrain::Sand;
                }
                if (target < waterTable_) {
                    // The water churns out from the foot of the fall.
                    const float ox = static_cast<float>(px) + 0.5f - lipX;
                    const float oy = static_cast<float>(py) + 0.5f - lipY;
                    const float len = std::max(0.5f, std::hypot(ox, oy));
                    const float speed = 1.8f * mapGenClamp01(1.0f - len / (kFallPoolR * 2.0f + 1.0f)) + 0.15f;
                    setFlow(CellPos{px, py, 0}, ox / len * speed, oy / len * speed);
                }
            }
        }
        // A notch in the lip where the water spills, and a groove the stream runs down from higher up the range.
        const int sx = c.dy != 0 ? 1 : 0;
        const int sy = c.dx != 0 ? 1 : 0;
        const int half = static_cast<int>(w.widthM * 0.5f);
        for (int k = -half; k <= half; ++k) {
            const int lx = c.x + sx * k;
            const int ly = c.y + sy * k;
            if (lx >= 0 && ly >= 0 && lx < width_ && ly < height_ && terrain_[at(lx, ly)] == Terrain::Rock) {
                rockHeight_[at(lx, ly)] = std::max(kRockBlockM, rockHeight_[at(lx, ly)] - 1.0f);
            }
        }
        std::vector<std::array<float, 3>> back;  // lip first
        int x = c.x;
        int y = c.y;
        for (int n = 0; n < kFallStreamCells; ++n) {
            const size_t i = at(x, y);
            const float top = groundHeight_[i] + rockHeight_[i];
            back.push_back({static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, top});
            // Up the range: the highest of the three cells further in.
            int bx = -1;
            int by = -1;
            float best = top + 0.5f;
            for (int k = -1; k <= 1; ++k) {
                const int nx = x - c.dx + sx * k;
                const int ny = y - c.dy + sy * k;
                if (nx < 0 || ny < 0 || nx >= width_ || ny >= height_ || terrain_[at(nx, ny)] != Terrain::Rock) {
                    continue;
                }
                const float h = groundHeight_[at(nx, ny)] + rockHeight_[at(nx, ny)];
                if (h > best) {
                    best = h;
                    bx = nx;
                    by = ny;
                }
            }
            if (bx < 0) {
                break;
            }
            x = bx;
            y = by;
        }
        const size_t lip = at(c.x, c.y);
        w.topM = groundHeight_[lip] + rockHeight_[lip];
        back.front() = {lipX, lipY, w.topM};
        w.path.assign(back.rbegin(), back.rend());
        waterfalls_.push_back(std::move(w));
    }
}

// ---- The generator's country past the edge (docs/design/outer-land.md "Regions") ----------------------------------
// The same formulas as generateFlatLand, term for term, so a point on the map gives what it was generated with.

// How far past the map edge its own hill, lake and rock thresholds give way to the land round's.
constexpr float kFarFromM = 300.0f;

MapGenField Map::genField() const {
    MapGenField f;
    if (!worldGenerated_ || std::min(width_, height_) < kMapGenWorldMin) {
        return f;  // a flat test map or the old generator's
    }
    f.seed_ = seed_;
    f.midX_ = static_cast<float>(width_) * 0.5f;
    f.midY_ = static_cast<float>(height_) * 0.5f;
    const size_t cells = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    std::vector<float> hill(cells);
    std::vector<float> lake(cells);
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const float fx = static_cast<float>(x);
            const float fy = static_cast<float>(y);
            const float dx = fx - f.midX_;
            const float dy = fy - f.midY_;
            const float middle = mapGenSmooth(mapGenClamp01(1.0f - std::sqrt(dx * dx + dy * dy) / kMiddleClearM));
            const size_t i = static_cast<size_t>(y * width_ + x);
            hill[i] = 0.65f * mapGenValueNoise(seed_, fx, fy, 260.0f, 70) + 0.35f * mapGenValueNoise(seed_, fx, fy, 110.0f, 71) - 0.5f * middle +
                      mapPlanHill(plan_.get(), fx, fy);
            lake[i] = 0.8f * mapGenValueNoise(seed_, fx, fy, 170.0f, 80) + 0.2f * mapGenValueNoise(seed_, fx, fy, 60.0f, 81) - 0.6f * middle +
                      mapPlanLake(plan_.get(), fx, fy);
        }
    }
    f.hillAtMap_ = mapGenThreshold(hill, width_, height_, hills_ * kHillFootprint);
    for (size_t i = 0; i < cells; ++i) {
        lake[i] -= mapGenSmooth(mapGenClamp01((hill[i] - (f.hillAtMap_ - 2.0f * kHillRamp)) / kHillRamp));
    }
    f.lakeAtMap_ = mapGenThreshold(lake, width_, height_, kLakeShare * std::min(1.0f, river_));
    std::vector<float> rise(cells, 0.0f);
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const size_t i = static_cast<size_t>(y * width_ + x);
            const float up = mapGenClamp01((hill[i] - f.hillAtMap_) / kHillRamp);
            if (up > 0.0f) {
                const float fx = static_cast<float>(x);
                const float fy = static_cast<float>(y);
                const float detail = 0.7f * mapGenValueNoise(seed_, fx, fy, 48.0f, 72) + 0.3f * mapGenValueNoise(seed_, fx, fy, 20.0f, 73);
                rise[i] = kHillTopM * mapGenSmooth(up) * (0.6f + 0.4f * detail) * mapPlanHillShare(plan_.get(), fx, fy);
            }
        }
    }
    f.rockAtMap_ = std::clamp(mapGenThreshold(rise, width_, height_, hills_ * kRockOfHills), kHillRockMinM, kHillRockMaxM);

    // Past the edge there is no cleared middle, so this map's thresholds would raise hills nearly everywhere: the land
    // round gets its own, from a wide stretch of it (8 km across, every 16 m), so its hills cover the same share.
    constexpr int kSide = 512;
    constexpr float kStep = 16.0f;
    const float origin = f.midX_ - kSide * kStep * 0.5f;
    const float originY = f.midY_ - kSide * kStep * 0.5f;
    std::vector<float> farHill(static_cast<size_t>(kSide) * kSide);
    std::vector<float> farLake(farHill.size());
    for (int j = 0; j < kSide; ++j) {
        for (int k = 0; k < kSide; ++k) {
            const float fx = origin + k * kStep;
            const float fy = originY + j * kStep;
            const size_t i = static_cast<size_t>(j * kSide + k);
            farHill[i] = 0.65f * mapGenValueNoise(seed_, fx, fy, 260.0f, 70) + 0.35f * mapGenValueNoise(seed_, fx, fy, 110.0f, 71);
            farLake[i] = 0.8f * mapGenValueNoise(seed_, fx, fy, 170.0f, 80) + 0.2f * mapGenValueNoise(seed_, fx, fy, 60.0f, 81);
        }
    }
    f.farHillAt_ = mapGenThreshold(farHill, kSide, kSide, hills_ * kHillFootprint);
    for (size_t i = 0; i < farHill.size(); ++i) {
        farLake[i] -= mapGenSmooth(mapGenClamp01((farHill[i] - (f.farHillAt_ - 2.0f * kHillRamp)) / kHillRamp));
    }
    f.farLakeAt_ = mapGenThreshold(farLake, kSide, kSide, kLakeShare * std::min(1.0f, river_));
    std::vector<float> farRise(farHill.size(), 0.0f);
    for (int j = 0; j < kSide; ++j) {
        for (int k = 0; k < kSide; ++k) {
            const size_t i = static_cast<size_t>(j * kSide + k);
            const float up = mapGenClamp01((farHill[i] - f.farHillAt_) / kHillRamp);
            if (up > 0.0f) {
                const float fx = origin + k * kStep;
                const float fy = originY + j * kStep;
                const float detail = 0.7f * mapGenValueNoise(seed_, fx, fy, 48.0f, 72) + 0.3f * mapGenValueNoise(seed_, fx, fy, 20.0f, 73);
                farRise[i] = kHillTopM * mapGenSmooth(up) * (0.6f + 0.4f * detail);
            }
        }
    }
    f.farRockAt_ = std::clamp(mapGenThreshold(farRise, kSide, kSide, hills_ * kRockOfHills), kHillRockMinM, kHillRockMaxM);
    // The ranges: the map's own threshold, and past the edge one from the same wide stretch (all of it counted as
    // past the edge, so as near an edge), for the same share of mountains.
    f.mountains_ = mountains_;
    if (mountains_ > 0.0f) {
        f.mtnAngle_ = mapGenMountainAngle(seed_);
        std::vector<float> mtn(cells);
        for (int y = 0; y < height_; ++y) {
            for (int x = 0; x < width_; ++x) {
                const float fx = static_cast<float>(x);
                const float fy = static_cast<float>(y);
                const float edgeIn = static_cast<float>(std::min(std::min(x, width_ - 1 - x), std::min(y, height_ - 1 - y)));
                mtn[static_cast<size_t>(y * width_ + x)] =
                    mapGenMountainField(seed_, f.mtnAngle_, fx, fy, edgeIn, std::hypot(fx - f.midX_, fy - f.midY_), mapGenMountainClear(width_, height_)) +
                    mapPlanMountain(plan_.get(), fx, fy);
            }
        }
        f.mtnAtMap_ = mapGenThreshold(mtn, width_, height_, mountains_);
        std::vector<float> farMtn(static_cast<size_t>(kSide) * kSide);
        for (int j = 0; j < kSide; ++j) {
            for (int k = 0; k < kSide; ++k) {
                farMtn[static_cast<size_t>(j * kSide + k)] =
                    mapGenMountainField(seed_, f.mtnAngle_, origin + k * kStep, originY + j * kStep, -1.0f, 1.0e6f, kMtnClearM);
            }
        }
        f.farMtnAt_ = mapGenThreshold(farMtn, kSide, kSide, mountains_);
    }
    f.width_ = static_cast<float>(width_);
    f.height_ = static_cast<float>(height_);
    f.coast_ = coast_;
    f.plan_ = plan_;
    f.valid_ = true;
    return f;
}

MapGenLand MapGenField::at(double x, double y) const {
    MapGenLand out;
    out.waterTable = kWaterBelow * kMapGenMaxHeight;
    if (!valid_) {
        return out;
    }
    const float fx = static_cast<float>(x);
    const float fy = static_cast<float>(y);
    const float dx = fx - midX_;
    const float dy = fy - midY_;
    const float middle = mapGenSmooth(mapGenClamp01(1.0f - std::sqrt(dx * dx + dy * dy) / kMiddleClearM));
    // On the map its own thresholds; from the edge out to kFarFromM the land round's (see genField).
    const float ex = fx < 0.0f ? -fx : fx > width_ ? fx - width_ : 0.0f;
    const float ey = fy < 0.0f ? -fy : fy > height_ ? fy - height_ : 0.0f;
    const float away = mapGenSmooth(mapGenClamp01(std::sqrt(ex * ex + ey * ey) / kFarFromM));
    const float gHillAt = hillAtMap_ + (farHillAt_ - hillAtMap_) * away;
    const float gLakeAt = lakeAtMap_ + (farLakeAt_ - lakeAtMap_) * away;
    const float gRockAt = rockAtMap_ + (farRockAt_ - rockAtMap_) * away;
    const float hill = 0.65f * mapGenValueNoise(seed_, fx, fy, 260.0f, 70) + 0.35f * mapGenValueNoise(seed_, fx, fy, 110.0f, 71) - 0.5f * middle +
                       mapPlanHill(plan_.get(), fx, fy);
    float lake = 0.8f * mapGenValueNoise(seed_, fx, fy, 170.0f, 80) + 0.2f * mapGenValueNoise(seed_, fx, fy, 60.0f, 81) - 0.6f * middle +
                 mapPlanLake(plan_.get(), fx, fy);
    lake -= mapGenSmooth(mapGenClamp01((hill - (gHillAt - 2.0f * kHillRamp)) / kHillRamp));
    const float roll = 0.75f * mapGenValueNoise(seed_, fx, fy, 220.0f, 60) + 0.25f * mapGenValueNoise(seed_, fx, fy, 90.0f, 61);
    float ground = kPlainLowM + kPlainRiseM * roll + mapPlanRoll(plan_.get(), fx, fy);
    const float up = mapGenClamp01((hill - gHillAt) / kHillRamp);
    if (up > 0.0f) {
        const float detail = 0.7f * mapGenValueNoise(seed_, fx, fy, 48.0f, 72) + 0.3f * mapGenValueNoise(seed_, fx, fy, 20.0f, 73);
        out.rise = kHillTopM * mapGenSmooth(up) * (0.6f + 0.4f * detail) * mapPlanHillShare(plan_.get(), fx, fy);
        ground += out.rise;
    }
    const float down = mapGenClamp01((lake - gLakeAt) / kLakeRamp);
    if (down > 0.0f) {
        ground += (kLakeBedM - ground) * mapGenSmooth(down);
    }
    out.ground = ground;
    const float rocky = out.rise > 0.0f ? out.rise + mapGenRockEdge(seed_, fx, fy) : out.rise;
    out.rock = mapGenSmooth(mapGenClamp01((rocky - gRockAt + 2.0f) / 4.0f));
    const float deepBelowM = kDeepBelow * kMapGenMaxHeight;
    out.terrain = ground < deepBelowM                                ? Terrain::Water
                  : ground < out.waterTable                         ? Terrain::ShallowWater
                  : ground < out.waterTable + kBeachAboveWaterM     ? Terrain::Sand
                  : rocky > gRockAt                                  ? Terrain::Rock
                                                                     : Terrain::Soil;
    if (mountains_ > 0.0f && ground >= out.waterTable + kBeachAboveWaterM) {
        // A range: as on the map, but with no distance field out here its foot is judged from how far over the
        // threshold the field stands (about 350 m of ground for each unit of field).
        const float edgeIn = std::min(std::min(fx, width_ - 1.0f - fx), std::min(fy, height_ - 1.0f - fy));
        const float gMtnAt = mtnAtMap_ + (farMtnAt_ - mtnAtMap_) * away;
        const float m = mapGenMountainField(seed_, mtnAngle_, fx, fy, edgeIn, std::sqrt(dx * dx + dy * dy),
                                            mapGenMountainClear(static_cast<int>(width_), static_cast<int>(height_))) +
                        mapPlanMountain(plan_.get(), fx, fy);
        const float over = m - gMtnAt;
        if (over > -0.01f) {
            const float share = mapGenSmooth(mapGenClamp01((over + 0.01f) / 0.02f));
            const float depth = mapGenClamp01(over / kMtnRamp);
            const float rise = mapGenCliff(seed_, fx, fy) * kCliffM + mapGenMountainSlope(seed_, fx, fy) * std::max(0.0f, over) * 350.0f;
            out.mountainM = share * (Map::kRockBlockM + std::max(0.0f, std::min(mapGenMountainPeak(seed_, fx, fy, depth), rise)));
            out.rock = std::max(out.rock, share);
            if (over > 0.0f) {
                out.terrain = Terrain::Rock;
            }
        }
    }
    // The sea coast goes on past the edge, as on the map: everything but range rock takes the coast's ground.
    if (coast_.on && out.mountainM <= 0.0f) {
        const MapCoast::Here h = coast_.at(fx, fy);
        if (h.zone != CoastZone::Inland) {
            const float shaped = coast_.ground(h, out.ground);
            out.ground = out.ground < out.waterTable && h.s < 0.0f ? std::min(shaped, out.ground) : shaped;  // lakes keep their beds
            if (h.s > 0.0f) {
                out.rise = 0.0f;
                out.rock = 0.0f;
            }
            out.terrain = out.ground < deepBelowM                          ? Terrain::Water
                          : out.ground < out.waterTable                     ? Terrain::ShallowWater
                          : h.rocky && h.s < 0.0f && h.s >= -h.beachW       ? Terrain::RoughStone
                          : out.ground < out.waterTable + kBeachAboveWaterM ? Terrain::Sand
                                                                            : Terrain::Soil;
        }
    }
    return out;
}

void Map::generate(const TerrainRules* rules, const MapWorldRiver& river) {
    const bool world = std::min(width_, height_) >= kMapGenWorldMin;
    waterTable_ = kWaterBelow * kMapGenMaxHeight;  // every water cell lies below it (docs/design/water.md)
    if (world) {
        worldGenerated_ = true;
        const auto rise = generateFlatLand();
        if (river.on) {
            carveWorldRiver(river);
        } else {
            carveRivers();
        }
        raiseMountains();
        addWaterfalls();
        if (rules) {
            shapeTerrain(*rules, rise);
        }
        coast_.waterTable = waterTable_;
        shapeCoast();
        mountainDepth_.clear();
        mountainDepth_.shrink_to_fit();
        addWetlands();
        return;
    }
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            float sum = 0.0f;
            float amplitude = 1.0f;
            float total = 0.0f;
            float cell = kMapGenBaseCell;
            for (int octave = 0; octave < kMapGenOctaves; ++octave) {
                sum += amplitude * mapGenValueNoise(seed_, static_cast<float>(x), static_cast<float>(y), cell,
                                                    static_cast<uint64_t>(octave));
                total += amplitude;
                amplitude *= 0.5f;
                cell *= 0.5f;
            }
            const float h = sum / total;
            const size_t i = static_cast<size_t>(index(CellPos{x, y, 0}));
            groundHeight_[i] = h * kMapGenMaxHeight;
            if (h < kWaterBelow) {
                terrain_[i] = Terrain::Water;
            } else if (h < kSandBelow) {
                terrain_[i] = Terrain::Sand;
            } else if (h > kRockAbove) {
                terrain_[i] = Terrain::Rock;
                roof_[i] = Roof::Thick;
            } else {
                terrain_[i] = Terrain::Soil;
            }
        }
    }
}

void Map::carveRivers() {
    const int shortSide = std::min(width_, height_);
    if (river_ <= 0.0f) {
        return;
    }
    const int count = shortSide >= 768 ? 2 : 1;
    const bool alongY = (mapGenHash(seed_, 0, 0, 100) & 1) == 0;  // all rivers of a map run the same way
    const int length = alongY ? height_ : width_;
    const int across = alongY ? width_ : height_;
    std::vector<float> centre(static_cast<size_t>(length));
    std::vector<float> deepHalf(static_cast<size_t>(length));
    std::vector<float> shallowHalf(static_cast<size_t>(length));
    float firstShare = 0.5f;
    for (int r = 0; r < count; ++r) {
        const uint64_t id = 100 + static_cast<uint64_t>(r) * 10;
        const float jitter = mapGenLattice(seed_, r, 1, id);
        float share = 0.2f + 0.6f * jitter;
        if (r == 0) {
            firstShare = share;
        } else {
            // The second river keeps well away from the first.
            share = firstShare < 0.5f ? firstShare + 0.3f + 0.1f * jitter : firstShare - 0.3f - 0.1f * jitter;
        }
        const float fordAt = static_cast<float>(length) * (0.25f + 0.5f * mapGenLattice(seed_, r, 2, id));
        const float acrossF = static_cast<float>(across);
        for (int a = 0; a < length; ++a) {
            const float af = static_cast<float>(a);
            const float meander = (mapGenValueNoise(seed_, af, 0.0f, 200.0f, id + 1) - 0.5f) * 0.30f * acrossF +
                                  (mapGenValueNoise(seed_, af, 0.0f, 50.0f, id + 2) - 0.5f) * 40.0f;
            centre[static_cast<size_t>(a)] = std::min(acrossF - 13.0f, std::max(12.0f, acrossF * share + meander));
            const float width = mapGenValueNoise(seed_, af, 0.0f, 90.0f, id + 3);
            const float ford = mapGenClamp01((std::fabs(af - fordAt) - kRiverFordHalf) / kRiverFordFade);
            const float deep = width < 0.38f ? 0.0f : (width - 0.38f) * 6.0f * river_ * ford;
            deepHalf[static_cast<size_t>(a)] = deep;
            shallowHalf[static_cast<size_t>(a)] = deep + (2.0f + 2.0f * mapGenValueNoise(seed_, af, 0.0f, 60.0f, id + 4)) * river_;
        }
        // Which way it flows along its length, from the seed (docs/design/water.md).
        const float downstream = (mapGenHash(seed_, r, 3, id) & 1) == 0 ? 1.0f : -1.0f;
        if (flow_.empty()) {
            flow_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_) * 2, 0);
        }
        for (int a = 0; a < length; ++a) {
            const float mid = centre[static_cast<size_t>(a)];
            const float deepH = deepHalf[static_cast<size_t>(a)];
            const float shallowH = shallowHalf[static_cast<size_t>(a)];
            const float reach = shallowH + kRiverBankMax;
            // The course's direction here: along the river, turned by how its middle line wanders.
            const float bend = (centre[static_cast<size_t>(std::min(a + 1, length - 1))] -
                                centre[static_cast<size_t>(std::max(a - 1, 0))]) * 0.5f;
            const float courseLen = std::sqrt(1.0f + bend * bend);
            const float alongU = downstream / courseLen;
            const float acrossU = downstream * bend / courseLen;
            const int from = std::max(0, static_cast<int>(std::floor(mid - reach)));
            const int to = std::min(across - 1, static_cast<int>(std::ceil(mid + reach)));
            for (int c = from; c <= to; ++c) {
                const float d = std::fabs(static_cast<float>(c) + 0.5f - mid);
                if (d > reach) {
                    continue;
                }
                const int x = alongY ? c : a;
                const int y = alongY ? a : c;
                const size_t i = static_cast<size_t>(y * width_ + x);
                const float old = groundHeight_[i];
                if (d <= shallowH) {
                    const bool deep = d <= deepH;
                    // The shallows' bed rises from the channel's edge to just under the water table at the shore.
                    const float shelf = shallowH > deepH ? mapGenClamp01((d - deepH) / (shallowH - deepH)) : 1.0f;
                    const float shallowBed = kRiverShallowBed * kMapGenMaxHeight +
                                             (waterTable_ - kRiverEdgeDepth - kRiverShallowBed * kMapGenMaxHeight) * shelf;
                    const float bed = deep ? kRiverDeepBed * kMapGenMaxHeight : shallowBed;
                    groundHeight_[i] = std::min(old, bed);
                    terrain_[i] = deep ? Terrain::Water : Terrain::ShallowWater;
                    roof_[i] = Roof::None;
                    const float across01 = d / std::max(shallowH, 0.5f);
                    const float speed = kRiverFlowMax * (kRiverFlowEdge + (1.0f - kRiverFlowEdge) * (1.0f - across01 * across01));
                    const float fx = alongY ? acrossU * speed : alongU * speed;
                    const float fy = alongY ? alongU * speed : acrossU * speed;
                    flow_[i * 2] = static_cast<int16_t>(std::lround(fx * 100.0f));
                    flow_[i * 2 + 1] = static_cast<int16_t>(std::lround(fy * 100.0f));
                } else {
                    const float bed = waterTable_ + kRiverBankLift;  // dry banks stand above the water
                    // The bank widens where the ground stands high (a hill), so it never drops as a cliff.
                    const float bank = std::clamp((old - bed) / kRiverBankSlope, kRiverBank, kRiverBankMax);
                    if (d - shallowH > bank) {
                        continue;
                    }
                    const float t = 1.0f - mapGenSmooth(mapGenClamp01((d - shallowH) / bank));
                    groundHeight_[i] = old + (std::min(old, bed) - old) * t;
                    if (terrain_[i] == Terrain::Rock && t > 0.2f) {
                        terrain_[i] = Terrain::Soil;  // the river cuts a valley through the mountain
                        roof_[i] = Roof::None;
                    }
                }
            }
        }
    }
}

// The world map's river on this map: in over the sides it comes from, out over the side it leaves by, at the places the
// neighbouring tiles' maps have it too; a tributary joins the main stream inside the map, a spring starts there.
void Map::carveWorldRiver(const MapWorldRiver& river) {
    if (river.out < 0 || river.out > 7) {
        return;
    }
    const float w = static_cast<float>(width_);
    const float h = static_cast<float>(height_);
    const float side = std::min(w, h);
    // Half the width of a creek, river, large river, huge river on a full 1 km map; less on a small one.
    static constexpr float kHalfWidth[5] = {0.0f, 2.4f, 6.0f, 13.0f, 24.0f};
    const float scale = 0.4f + 0.6f * std::min(1.0f, side / 1000.0f);
    const auto halfOf = [&](uint8_t size) { return kHalfWidth[std::min<size_t>(size, 4)] * scale; };
    struct Point {
        float x = 0.0f;
        float y = 0.0f;
    };
    const auto edgePoint = [&](int dir) {
        const float at = river.cross[static_cast<size_t>(dir)];
        switch (dir) {  // 0 N, 1 NE, 2 E, 3 SE, 4 S, 5 SW, 6 W, 7 NW; a slanting side's river crosses north or south
            case 2: return Point{w, at * h};
            case 6: return Point{0.0f, at * h};
            case 0: case 1: case 7: return Point{at * w, 0.0f};
            default: return Point{at * w, h};
        }
    };
    struct Stream {
        Point a, c, b;  // a curve from a to b, pulled toward c
        float from = 0.0f;  // half width at a and at b
        float to = 0.0f;
        bool spring = false;
    };
    std::vector<Stream> streams;
    const Point out = edgePoint(river.out);
    const Point middle{w * 0.5f, h * 0.5f};
    const float outHalf = halfOf(river.size[static_cast<size_t>(river.out)]);
    int trunk = -1;
    for (int dir = 0; dir < 8; ++dir) {
        if (dir != river.out && river.size[static_cast<size_t>(dir)] > 0 &&
            (trunk < 0 || river.size[static_cast<size_t>(dir)] > river.size[static_cast<size_t>(trunk)])) {
            trunk = dir;
        }
    }
    const std::vector<std::array<float, 2>> way = plan_ != nullptr ? plan_->river() : std::vector<std::array<float, 2>>();
    if (!way.empty()) {  // a planned river comes in by the side its first point lies nearest to
        float best = 1e9f;
        for (int dir = 0; dir < 8; ++dir) {
            if (dir != river.out && river.size[static_cast<size_t>(dir)] > 0) {
                const Point p = edgePoint(dir);
                const float dx = p.x - way.front()[0];
                const float dy = p.y - way.front()[1];
                const float d2 = dx * dx + dy * dy;
                if (d2 < best) {
                    best = d2;
                    trunk = dir;
                }
            }
        }
    }
    Stream main;
    main.b = out;
    main.to = outHalf;
    if (trunk >= 0) {
        main.a = edgePoint(trunk);
        main.from = std::min(outHalf, halfOf(river.size[static_cast<size_t>(trunk)]));
    } else {
        // A spring in the far part of the map.
        main.a = Point{middle.x + (middle.x - out.x) * (0.45f + 0.2f * mapGenLattice(seed_, 1, 1, 120)),
                       middle.y + (middle.y - out.y) * (0.45f + 0.2f * mapGenLattice(seed_, 1, 2, 120))};
        main.a.x = std::clamp(main.a.x + (mapGenLattice(seed_, 1, 3, 120) - 0.5f) * 0.4f * w, 0.1f * w, 0.9f * w);
        main.a.y = std::clamp(main.a.y + (mapGenLattice(seed_, 1, 4, 120) - 0.5f) * 0.4f * h, 0.1f * h, 0.9f * h);
        main.from = 0.8f;
        main.spring = true;
    }
    {
        // Bowed well off the map's middle, where a colony lands.
        const Point mid{(main.a.x + main.b.x) * 0.5f, (main.a.y + main.b.y) * 0.5f};
        const float ox = mid.x - middle.x;
        const float oy = mid.y - middle.y;
        const float off = std::sqrt(ox * ox + oy * oy);
        if (off < 0.2f * side) {
            const float lx = main.b.x - main.a.x;
            const float ly = main.b.y - main.a.y;
            const float len = std::max(1.0f, std::sqrt(lx * lx + ly * ly));
            float sign = (mapGenHash(seed_, 2, 2, 120) & 1) == 0 ? 1.0f : -1.0f;
            if (off > 0.05f * side) {  // to the side it already lies on
                sign = -ly * ox + lx * oy > 0.0f ? 1.0f : -1.0f;
            }
            const float pull = (0.42f + 0.12f * mapGenLattice(seed_, 2, 3, 120)) * side;
            main.c = Point{middle.x - ly / len * sign * pull, middle.y + lx / len * sign * pull};
        } else {
            main.c = Point{mid.x - ox * 0.5f, mid.y - oy * 0.5f};
        }
    }
    if (way.empty()) {
        streams.push_back(main);
    } else {
        // The planned way: one curve for each point of it, pulled toward the point, meeting halfway to the next.
        for (size_t i = 0; i < way.size(); ++i) {
            Stream s;
            const Point at{way[i][0], way[i][1]};
            s.a = i == 0 ? main.a : Point{(way[i - 1][0] + at.x) * 0.5f, (way[i - 1][1] + at.y) * 0.5f};
            s.b = i + 1 == way.size() ? main.b : Point{(way[i + 1][0] + at.x) * 0.5f, (way[i + 1][1] + at.y) * 0.5f};
            s.c = at;
            const float share = static_cast<float>(way.size());
            s.from = main.from + (main.to - main.from) * static_cast<float>(i) / share;
            s.to = main.from + (main.to - main.from) * static_cast<float>(i + 1) / share;
            streams.push_back(s);
        }
    }
    const size_t trunkParts = streams.size();
    const auto curveAt = [](const Stream& s, float t) {
        const float u = 1.0f - t;
        return Point{u * u * s.a.x + 2.0f * u * t * s.c.x + t * t * s.b.x, u * u * s.a.y + 2.0f * u * t * s.c.y + t * t * s.b.y};
    };
    // The bends: a stream strays from its curve most in the middle and not at all where it meets a side or another stream.
    const auto strayAt = [&](const Stream& s, size_t id, float t) {
        if (!way.empty() && id < trunkParts) {  // a planned river's parts bend as one stream, and less, to keep to the plan
            const float whole = (static_cast<float>(id) + t) / static_cast<float>(trunkParts);
            const float along = whole * 1.3f * side;
            return std::min(1.0f, 12.0f * whole * (1.0f - whole)) *
                   ((mapGenValueNoise(seed_, along, 0.0f, 0.12f * side, 130) - 0.5f) * 0.09f * side +
                    (mapGenValueNoise(seed_, along, 0.0f, 0.05f * side, 131) - 0.5f) * 0.02f * side);
        }
        const float len = std::max(1.0f, std::sqrt((s.b.x - s.a.x) * (s.b.x - s.a.x) + (s.b.y - s.a.y) * (s.b.y - s.a.y)));
        const float free = std::min(1.0f, 5.0f * t * (1.0f - t));
        const uint64_t salt = 130 + static_cast<uint64_t>(id) * 4;
        return free * ((mapGenValueNoise(seed_, t * len, 0.0f, 170.0f, salt) - 0.5f) * 0.16f * side +
                       (mapGenValueNoise(seed_, t * len, 0.0f, 55.0f, salt + 1) - 0.5f) * 34.0f * scale);
    };
    const auto place = [&](const Stream& s, size_t id, float t) {
        Point p = curveAt(s, t);
        const Point n = curveAt(s, std::min(1.0f, t + 0.01f));
        const Point l = curveAt(s, std::max(0.0f, t - 0.01f));
        const float dx = n.x - l.x;
        const float dy = n.y - l.y;
        const float len = std::max(1e-3f, std::sqrt(dx * dx + dy * dy));
        const float stray = strayAt(s, id, t);
        p.x += -dy / len * stray;
        p.y += dx / len * stray;
        return p;
    };
    float join = 0.42f;
    for (int dir = 0; dir < 8; ++dir) {
        if (dir == river.out || dir == trunk || river.size[static_cast<size_t>(dir)] == 0) {
            continue;
        }
        Stream s;
        s.a = edgePoint(dir);
        // The stretch of the main river it joins (the only one, unless the river is planned), and where on it.
        const float along = join * static_cast<float>(trunkParts);
        const size_t part = std::min(trunkParts - 1, static_cast<size_t>(along));
        const float on = along - static_cast<float>(part);
        s.b = place(streams[part], part, on);
        const Point ahead = place(streams[part], part, std::min(1.0f, on + 0.12f));
        // Comes in slanting downstream, as tributaries do.
        s.c = Point{(s.a.x + s.b.x) * 0.5f - (ahead.x - s.b.x) * 0.8f, (s.a.y + s.b.y) * 0.5f - (ahead.y - s.b.y) * 0.8f};
        s.from = halfOf(river.size[static_cast<size_t>(dir)]);
        s.to = s.from;
        streams.push_back(s);
        join = std::min(0.75f, join + 0.13f);
    }

    // For every cell near a stream: how far it is past the water's edge, and the nearest stream's shape there.
    struct Near {
        float past = 1e9f;  // metres from the water's edge; under 0 in the water
        float middle = 0.0f;
        float deep = 0.0f;
        float half = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
    };
    std::vector<Near> near(static_cast<size_t>(width_) * static_cast<size_t>(height_));
    for (size_t id = 0; id < streams.size(); ++id) {
        const Stream& s = streams[id];
        const float len = std::sqrt((s.c.x - s.a.x) * (s.c.x - s.a.x) + (s.c.y - s.a.y) * (s.c.y - s.a.y)) +
                          std::sqrt((s.b.x - s.c.x) * (s.b.x - s.c.x) + (s.b.y - s.c.y) * (s.b.y - s.c.y));
        const int steps = std::max(8, static_cast<int>(len / 5.0f));
        const float fordAt = (0.2f + 0.15f * mapGenLattice(seed_, static_cast<int>(id), 5, 120)) * len;
        const float fordAt2 = (0.68f + 0.15f * mapGenLattice(seed_, static_cast<int>(id), 6, 120)) * len;
        const auto shape = [&](float t, float& half, float& deep) {
            const float along = t * len;
            const float vary = 0.8f + 0.4f * mapGenValueNoise(seed_, along, 0.0f, 90.0f, 133 + static_cast<uint64_t>(id) * 4);
            // Full width at the sides, so it meets the neighbour's.
            const float free = std::min(1.0f, 12.0f * t * (1.0f - t));
            half = (s.from + (s.to - s.from) * t) * (1.0f + (vary - 1.0f) * free);
            const float ford = std::min(mapGenClamp01((std::fabs(along - fordAt) - kRiverFordHalf) / kRiverFordFade),
                                        mapGenClamp01((std::fabs(along - fordAt2) - kRiverFordHalf) / kRiverFordFade));
            const float shelf = 1.8f + 0.12f * half;
            deep = half < 3.2f ? 0.0f : (half - shelf) * ford;
        };
        Point a = place(s, id, 0.0f);
        float halfA = 0.0f;
        float deepA = 0.0f;
        shape(0.0f, halfA, deepA);
        for (int k = 1; k <= steps; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(steps);
            const Point b = place(s, id, t);
            float halfB = 0.0f;
            float deepB = 0.0f;
            shape(t, halfB, deepB);
            const float lx = b.x - a.x;
            const float ly = b.y - a.y;
            const float len2 = std::max(1e-3f, lx * lx + ly * ly);
            const float segment = std::sqrt(len2);
            const float reach = std::max(halfA, halfB) + kRiverBankMax;
            const int x0 = std::max(0, static_cast<int>(std::floor(std::min(a.x, b.x) - reach)));
            const int x1 = std::min(width_ - 1, static_cast<int>(std::ceil(std::max(a.x, b.x) + reach)));
            const int y0 = std::max(0, static_cast<int>(std::floor(std::min(a.y, b.y) - reach)));
            const int y1 = std::min(height_ - 1, static_cast<int>(std::ceil(std::max(a.y, b.y) + reach)));
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    const float px = static_cast<float>(x) + 0.5f - a.x;
                    const float py = static_cast<float>(y) + 0.5f - a.y;
                    const float on = mapGenClamp01((px * lx + py * ly) / len2);
                    const float ex = px - lx * on;
                    const float ey = py - ly * on;
                    const float d = std::sqrt(ex * ex + ey * ey);
                    const float half = halfA + (halfB - halfA) * on;
                    Near& n = near[static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)];
                    if (d - half < n.past) {
                        n = Near{d - half, d, deepA + (deepB - deepA) * on, half, lx / segment, ly / segment};
                    }
                }
            }
            a = b;
            halfA = halfB;
            deepA = deepB;
        }
    }

    if (flow_.empty()) {
        flow_.assign(near.size() * 2, 0);
    }
    flowing_.assign(near.size(), 0);  // where a watermill can stand
    const float bankFoot = waterTable_ + kRiverBankLift;  // dry banks stand above the water
    for (size_t i = 0; i < near.size(); ++i) {
        const Near& n = near[i];
        if (n.past > kRiverBankMax) {
            continue;
        }
        const float old = groundHeight_[i];
        if (n.past <= 0.0f) {
            const bool deep = n.middle < n.deep;
            const float shelf = n.half > n.deep ? mapGenClamp01((n.middle - n.deep) / (n.half - n.deep)) : 1.0f;
            const float shallowBed = kRiverShallowBed * kMapGenMaxHeight + (waterTable_ - kRiverEdgeDepth - kRiverShallowBed * kMapGenMaxHeight) * shelf;
            groundHeight_[i] = std::min(old, deep ? kRiverDeepBed * kMapGenMaxHeight : shallowBed);
            terrain_[i] = deep ? Terrain::Water : Terrain::ShallowWater;
            flowing_[i] = 1;
            roof_[i] = Roof::None;
            const float across = n.middle / std::max(n.half, 0.5f);
            const float speed = kRiverFlowMax * (kRiverFlowEdge + (1.0f - kRiverFlowEdge) * (1.0f - across * across));
            flow_[i * 2] = static_cast<int16_t>(std::lround(n.vx * speed * 100.0f));
            flow_[i * 2 + 1] = static_cast<int16_t>(std::lround(n.vy * speed * 100.0f));
        } else {
            // The bank widens where the ground stands high (a hill), so it never drops as a cliff.
            const float bank = std::clamp((old - bankFoot) / kRiverBankSlope, kRiverBank, kRiverBankMax);
            if (n.past > bank) {
                continue;
            }
            const float t = 1.0f - mapGenSmooth(mapGenClamp01(n.past / bank));
            groundHeight_[i] = old + (std::min(old, bankFoot) - old) * t;
            if (terrain_[i] == Terrain::Rock && t > 0.2f) {
                terrain_[i] = Terrain::Soil;  // the river cuts a valley through the mountain
                roof_[i] = Roof::None;
            }
        }
    }
}

void Map::addWetlands() {
    if (marsh_ <= 0.0f) {
        return;
    }
    const std::vector<Terrain> before = terrain_;
    const auto wet = [this](int x, int y) {
        const float fx = static_cast<float>(x);
        const float fy = static_cast<float>(y);
        return 0.65f * mapGenValueNoise(seed_, fx, fy, 48.0f, 30) + 0.35f * mapGenValueNoise(seed_, fx, fy, 16.0f, 31);
    };
    const auto isWater = [&before](Terrain t) { return t == Terrain::Water || t == Terrain::ShallowWater; };
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const size_t i = static_cast<size_t>(y * width_ + x);
            if (before[i] != Terrain::Soil && before[i] != Terrain::Sand) {
                continue;
            }
            const float open = plan_ != nullptr ? std::max(0.0f, plan_->openAt(static_cast<float>(x), static_cast<float>(y))) : 0.0f;
            const float w = wet(x, y) * marsh_ * (1.0f - open);  // no marsh on a planned clearing
            if (before[i] == Terrain::Soil && groundHeight_[i] < kMarshBelow * kMapGenMaxHeight) {
                if (w > kMudAbove) {
                    terrain_[i] = Terrain::Mud;
                    continue;
                }
                if (w > kMarshAbove) {
                    terrain_[i] = Terrain::Marsh;
                    continue;
                }
            }
            if (w <= kShoreMarshAbove) {
                continue;
            }
            bool shore = false;
            for (int dy = -1; dy <= 1 && !shore; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = x + dx;
                    const int ny = y + dy;
                    if (nx >= 0 && ny >= 0 && nx < width_ && ny < height_ &&
                        isWater(before[static_cast<size_t>(ny * width_ + nx)])) {
                        shore = true;
                        break;
                    }
                }
            }
            if (shore) {
                terrain_[i] = w > kShoreMudAbove ? Terrain::Mud : Terrain::Marsh;
            }
        }
    }
}

bool Map::inOuterReach(float x, float y) const {
    if (outer_ == nullptr || !std::isfinite(x) || !std::isfinite(y)) {
        return false;
    }
    const float w = static_cast<float>(width_);
    const float h = static_cast<float>(height_);
    if (x >= 0.0f && y >= 0.0f && x < w && y < h) {
        return false;
    }
    const float dx = x < 0.0f ? -x : (x >= w ? x - w : 0.0f);
    const float dy = y < 0.0f ? -y : (y >= h ? y - h : 0.0f);
    return std::max(dx, dy) <= outerReach_;
}

bool Map::outsideOpen(int x, int y) const {
    const float cx = static_cast<float>(x) + 0.5f;
    const float cy = static_cast<float>(y) + 0.5f;
    if (!inOuterReach(cx, cy)) {
        return false;
    }
    const OuterLandPoint p = outer_->at(cx, cy);
    if (!std::isnan(p.waterLevel) && p.waterLevel - p.ground > kOuterDeepWaterM) {
        return false;  // deep water: nobody swims out there
    }
    return !outer_->treeAt(x, y, nullptr);
}

void Map::setFirm(CellPos c, Firm why, bool on) {
    if (c.level != 0 || !inBounds(c)) {
        return;
    }
    uint8_t& bits = firm_[static_cast<size_t>(index(c))];
    const uint8_t next = static_cast<uint8_t>(on ? bits | why : bits & ~why);
    const bool turned = (next != 0) != (bits != 0);
    bits = next;
    if (!turned) {
        return;
    }
    // Only ground that isn't flat looks any different.
    float lo = groundHeight_[static_cast<size_t>(index(c))];
    float hi = lo;
    for (int cy = std::max(c.y - 2, 0); cy <= std::min(c.y + 3, height_ - 1); ++cy) {
        for (int cx = std::max(c.x - 2, 0); cx <= std::min(c.x + 3, width_ - 1); ++cx) {
            const float h = groundHeight_[static_cast<size_t>(cy * width_ + cx)];
            lo = std::min(lo, h);
            hi = std::max(hi, h);
        }
    }
    if (hi - lo > 0.001f) {
        reshapeLog_.push_back(static_cast<uint32_t>(index(c)));
        reshapeLog_.push_back(static_cast<uint32_t>(index(CellPos{std::min(c.x + 1, width_ - 1), std::min(c.y + 1, height_ - 1), 0})));
        noteTerrain(c);
    }
}

void Map::setRailGround(std::vector<uint8_t> ground) {
    railGround_ = std::move(ground);
    for (size_t i = 0; i < railGround_.size() && i < firm_.size(); ++i) {
        if (railGround_[i] != 0) {
            setFirm(cellAt(static_cast<int>(i)), kFirmWorks, true);
        }
    }
}

void Map::setHighwayGround(std::vector<uint8_t> ground) {
    highwayGround_ = std::move(ground);
    for (size_t i = 0; i < highwayGround_.size() && i < firm_.size(); ++i) {
        if (highwayGround_[i] != 0) {
            setFirm(cellAt(static_cast<int>(i)), kFirmWorks, true);
        }
    }
}

float Map::curvedAt(int x0, int y0, float fx, float fy) const {
    const int x1 = std::min(x0 + 1, width_ - 1);
    const int y1 = std::min(y0 + 1, height_ - 1);
    const auto h = [this](int cx, int cy) { return groundHeight_[static_cast<size_t>(cy * width_ + cx)]; };
    // Nearly everywhere: open land away from the map's edge and from cliffs.
    if (x0 >= 1 && y0 >= 1 && x0 + 2 < width_ && y0 + 2 < height_) {
        const float* ground = groundHeight_.data() + static_cast<ptrdiff_t>(y0 - 1) * width_ + x0 - 1;
        const uint8_t* firm = firm_.data() + static_cast<ptrdiff_t>(y0 - 1) * width_ + x0 - 1;
        float low = ground[0];
        float high = ground[0];
        int closed = 0;
        for (int j = 0; j < 4; ++j) {
            for (int i = 0; i < 4; ++i) {
                const float z = ground[j * width_ + i];
                low = std::min(low, z);
                high = std::max(high, z);
                closed |= i < 3 && j < 3 ? firm[j * width_ + i] : 0;
            }
        }
        if (high <= low) {
            return low;
        }
        if (closed == 0 && high - low <= kGroundSlopeM) {
            return groundCurve([ground, this, x0, y0](int cx, int cy) { return ground[(cy - y0 + 1) * width_ + cx - x0 + 1]; }, x0, y0, fx, fy);
        }
    }
    const float flat = groundFlat(h(x0, y0), h(x1, y0), h(x0, y1), h(x1, y1), fx, fy);
    // The map's outermost corners are the edge the land outside is joined to: firm.
    if (x0 >= width_ - 1 || y0 >= height_ - 1 || firm_[static_cast<size_t>(y0 * width_ + x0)] != 0) {
        return flat;
    }
    std::array<float, 16> near;
    float lo = flat;
    float hi = flat;
    for (int j = 0; j < 4; ++j) {
        for (int i = 0; i < 4; ++i) {
            const float z = h(std::clamp(x0 - 1 + i, 0, width_ - 1), std::clamp(y0 - 1 + j, 0, height_ - 1));
            near[static_cast<size_t>(j * 4 + i)] = z;
            lo = std::min(lo, z);
            hi = std::max(hi, z);
        }
    }
    if (hi - lo <= 0.0f) {
        return flat;
    }
    const bool cliff = hi - lo > kGroundSlopeM;
    const auto corner = [&near, x0, y0](int cx, int cy) { return near[static_cast<size_t>((cy - y0 + 1) * 4 + cx - x0 + 1)]; };
    return groundBlend(
        flat, corner,
        [this, cliff, &corner](int cx, int cy) {
            const bool open = cx > 0 && cy > 0 && cx < width_ - 1 && cy < height_ - 1 &&
                              (firm_[static_cast<size_t>(cy * width_ + cx)] | firm_[static_cast<size_t>(cy * width_ + cx - 1)] |
                               firm_[static_cast<size_t>((cy - 1) * width_ + cx)] | firm_[static_cast<size_t>((cy - 1) * width_ + cx - 1)]) == 0;
            return !open ? 0.0f : cliff ? groundSlopeShare(corner, cx, cy) : 1.0f;
        },
        x0, y0, fx, fy);
}

float Map::landHeight(float x, float y) const {
    x = std::clamp(x, 0.0f, static_cast<float>(width_ - 1));
    y = std::clamp(y, 0.0f, static_cast<float>(height_ - 1));
    const int x0 = static_cast<int>(x);
    const int y0 = static_cast<int>(y);
    return curvedAt(x0, y0, x - static_cast<float>(x0), y - static_cast<float>(y0));
}

bool Map::plainGround(CellPos c, float slackM) const {
    const auto at = [this, c](float fx, float fy) { return landHeight(static_cast<float>(c.x) + fx, static_cast<float>(c.y) + fy); };
    const float z00 = at(0.0f, 0.0f);
    const float z10 = at(1.0f, 0.0f);
    const float z01 = at(0.0f, 1.0f);
    const float z11 = at(1.0f, 1.0f);
    // The curve leaves the faces between its own corners the most in the middles.
    return std::fabs(at(0.5f, 0.0f) - 0.5f * (z00 + z10)) <= slackM && std::fabs(at(0.0f, 0.5f) - 0.5f * (z00 + z01)) <= slackM &&
           std::fabs(at(1.0f, 0.5f) - 0.5f * (z10 + z11)) <= slackM && std::fabs(at(0.5f, 1.0f) - 0.5f * (z01 + z11)) <= slackM &&
           std::fabs(at(0.5f, 0.5f) - 0.25f * (z00 + z10 + z01 + z11)) <= slackM;
}

float Map::heightAt(float x, float y, int level) const {
    if (outer_ != nullptr && (x < 0.0f || y < 0.0f || x >= static_cast<float>(width_) || y >= static_cast<float>(height_)) &&
        std::isfinite(x) && std::isfinite(y)) {
        // Off the map: the land outside, which meets the edge.
        return static_cast<float>(outer_->at(x, y).ground) + static_cast<float>(level) * kLevelHeightM;
    }
    x = std::clamp(x, 0.0f, static_cast<float>(width_ - 1));
    y = std::clamp(y, 0.0f, static_cast<float>(height_ - 1));
    const int x0 = static_cast<int>(x);
    const int y0 = static_cast<int>(y);
    const int x1 = std::min(x0 + 1, width_ - 1);
    const int y1 = std::min(y0 + 1, height_ - 1);
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);
    if (!raised_.empty() && (level == 0 || level == kRaisedLevel)) {
        const size_t at = static_cast<size_t>(y0 * width_ + x0);
        if (level == kRaisedLevel && (raised_[at] & 1) != 0) {
            return groundHeight(0, 0) + static_cast<float>(kRaisedLevel) * kLevelHeightM;
        }
        if (level == 0 && (raised_[at] & 8) != 0) {
            const StairStep& step = stairs_.at(static_cast<int>(at));
            return step.height + step.alongX * (fx - 0.5f) + step.alongY * (fy - 0.5f);
        }
    }
    if (!deck_.empty() && level == 0) {
        const float deck = deck_[static_cast<size_t>(y0 * width_ + x0)];
        if (!std::isnan(deck)) {
            return deck;  // a bridge deck is flat
        }
    }
    if (!poolOf_.empty() && level == 0) {
        if (const uint32_t pool = poolOf_[static_cast<size_t>(y0 * width_ + x0)]; pool != 0) {
            const PoolFloor& p = pools_[pool - 1];
            return p.floor + p.slopeX * (fx - 0.5f) + p.slopeY * (fy - 0.5f);  // a dug pool's bottom
        }
    }
    if (level == kSkyLevel && !skyCorner_.empty()) {
        // A floating top; beside one the edge goes on level, and with none about it is the ground.
        std::array<float, 4> z{};
        float edge = std::nanf("");
        for (size_t i = 0; i < 4; ++i) {
            z[i] = skyCorner_[static_cast<size_t>((i < 2 ? y0 : y1) * width_ + (i % 2 == 0 ? x0 : x1))];
            edge = std::isnan(edge) ? z[i] : std::isnan(z[i]) ? edge : std::max(edge, z[i]);
        }
        if (std::isnan(edge)) {
            return heightAt(x, y, 0);
        }
        for (float& corner : z) {
            corner = std::isnan(corner) ? edge : corner;
        }
        const float nearRow = z[0] + (z[1] - z[0]) * fx;
        const float farRow = z[2] + (z[3] - z[2]) * fx;
        return nearRow + (farRow - nearRow) * fy;
    }
    const bool deep = level == kDeepLevel && !deepCorner_.empty() && !std::isnan(deepCorner_[static_cast<size_t>(y0 * width_ + x0)]) &&
                      !std::isnan(deepCorner_[static_cast<size_t>(y1 * width_ + x1)]) && !std::isnan(deepCorner_[static_cast<size_t>(y1 * width_ + x0)]) &&
                      !std::isnan(deepCorner_[static_cast<size_t>(y0 * width_ + x1)]);
    if (!deep) {
        return curvedAt(x0, y0, fx, fy) + (level >= kSkyLevel ? 0.0f : static_cast<float>(level) * kLevelHeightM);
    }
    const auto h = [this](int cx, int cy) { return deepCorner_[static_cast<size_t>(cy * width_ + cx)]; };
    return groundFlat(h(x0, y0), h(x1, y0), h(x0, y1), h(x1, y1), fx, fy);
}

uint64_t Map::contentHash() const {
    // FNV-1a over heights (to the centimetre), terrain and the building layer.
    uint64_t hash = 0xCBF29CE484222325ULL;
    const auto mix = [&hash](uint64_t value) {
        hash ^= value;
        hash *= 0x100000001B3ULL;
    };
    mix(static_cast<uint64_t>(width_));
    mix(static_cast<uint64_t>(height_));
    for (size_t i = 0; i < groundHeight_.size(); ++i) {
        mix(static_cast<uint64_t>(static_cast<int64_t>(std::lround(groundHeight_[i] * 100.0f))));
        mix(static_cast<uint64_t>(terrain_[i]));
        mix(static_cast<uint64_t>(entt::to_integral(building_[i])));
        mix(static_cast<uint64_t>(passage_[i]));
        mix(static_cast<uint64_t>(obstacle_[i]));
        mix(static_cast<uint64_t>(roof_[i]));
        if (!rockHeight_.empty()) {
            mix(static_cast<uint64_t>(static_cast<int64_t>(std::lround(rockHeight_[i] * 100.0f))));
        }
    }
    if (hasDeepLevel()) {
        mix(lair_->contentHash());
    }
    if (hasSkyLevel()) {
        mix(sky_->contentHash());
        for (size_t i = 0; i < skyTerrain_.size(); ++i) {
            if (skyTerrain_[i] != Terrain::Air) {
                mix(static_cast<uint64_t>(i));
                mix(static_cast<uint64_t>(skyTerrain_[i]));
                mix(static_cast<uint64_t>(static_cast<int64_t>(std::lround(skyCorner_[i] * 100.0f))));
            }
        }
    }
    return hash;
}

}  // namespace colony
