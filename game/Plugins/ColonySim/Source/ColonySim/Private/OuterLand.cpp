#include "ColonySim/OuterLand.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/World.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace colony {

namespace {

constexpr float kOuterNaN = std::numeric_limits<float>::quiet_NaN();
// The rock block the terrain draws on a rock cell (TerrainDraw::RockHeightM): the edge meets its top.
constexpr float kOuterRockTopM = 4.0f;
// How many cells in from the edge, and how far along it each way, the smoothed edge profile looks.
constexpr int kOuterBandDepth = 12;
constexpr int kOuterBandHalf = 16;
// Water is looked for in a narrower window, so a creek a few metres wide still counts.
constexpr int kOuterWaterDepth = 6;
constexpr int kOuterWaterHalf = 4;

uint64_t outerHash(uint64_t v) {
    v += 0x9E3779B97F4A7C15ULL;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ULL;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EBULL;
    return v ^ (v >> 31);
}

double outerLattice(uint64_t seed, int64_t x, int64_t y) {
    const uint64_t h = outerHash(seed ^ outerHash(static_cast<uint64_t>(x) * 0x632BE59BD9B4E019ULL + static_cast<uint64_t>(y)));
    return static_cast<double>(h >> 11) * (1.0 / 9007199254740992.0);
}

double outerFade(double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); }

// Value noise 0..1 at a point measured in lattice cells.
double outerNoise(uint64_t seed, double x, double y) {
    const double fx = std::floor(x);
    const double fy = std::floor(y);
    const int64_t ix = static_cast<int64_t>(fx);
    const int64_t iy = static_cast<int64_t>(fy);
    const double tx = outerFade(x - fx);
    const double ty = outerFade(y - fy);
    const double a = outerLattice(seed, ix, iy);
    const double b = outerLattice(seed, ix + 1, iy);
    const double c = outerLattice(seed, ix, iy + 1);
    const double d = outerLattice(seed, ix + 1, iy + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

// Fractal value noise 0..1: `octaves` layers, each half the size and half the weight of the one before.
double outerFbm(uint64_t seed, double x, double y, int octaves) {
    double sum = 0.0;
    double weight = 0.5;
    double total = 0.0;
    for (int o = 0; o < octaves; ++o) {
        sum += outerNoise(seed + static_cast<uint64_t>(o) * 7919ULL, x, y) * weight;
        total += weight;
        weight *= 0.5;
        x = x * 2.03 + 17.1;
        y = y * 2.03 - 9.7;
    }
    return sum / total;
}

// Ridged fractal noise 0..1: sharp crests where the noise crosses its middle (mountain ridges).
double outerRidged(uint64_t seed, double x, double y, int octaves) {
    double sum = 0.0;
    double weight = 0.5;
    double total = 0.0;
    double prev = 1.0;
    for (int o = 0; o < octaves; ++o) {
        double n = 1.0 - std::fabs(outerNoise(seed + static_cast<uint64_t>(o) * 104729ULL, x, y) * 2.0 - 1.0);
        n *= n;
        sum += n * weight * prev;
        total += weight;
        prev = std::clamp(n * 1.6, 0.0, 1.0);
        weight *= 0.5;
        x = x * 2.07 - 3.3;
        y = y * 2.07 + 5.9;
    }
    return sum / total;
}

// The same for ranges drawn near: each octave turned a little and the whole bent, so no crest follows the noise's grid.
double outerPeaks(uint64_t seed, double x, double y, int octaves) {
    const double bx = x + (outerFbm(seed + 31, x * 0.9, y * 0.9, 3) - 0.5) * 0.9;
    const double by = y + (outerFbm(seed + 32, x * 0.9, y * 0.9, 3) - 0.5) * 0.9;
    x = bx * 0.8 - by * 0.6;
    y = bx * 0.6 + by * 0.8;
    double sum = 0.0;
    double weight = 0.5;
    double total = 0.0;
    double prev = 1.0;
    for (int o = 0; o < octaves; ++o) {
        double n = 1.0 - std::fabs(outerNoise(seed + static_cast<uint64_t>(o) * 104729ULL, x, y) * 2.0 - 1.0);
        n *= n;
        sum += n * weight * prev;
        total += weight;
        prev = std::clamp(n * 1.6, 0.0, 1.0);
        weight *= 0.5;
        const double turned = (x * 0.8 - y * 0.6) * 2.07 - 3.3;
        y = (x * 0.6 + y * 0.8) * 2.07 + 5.9;
        x = turned;
    }
    return sum / total;
}

double outerSmooth(double a, double b, double v) {
    if (a == b) {
        return v < a ? 0.0 : 1.0;
    }
    const double t = std::clamp((v - a) / (b - a), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

float outerLerp(float a, float b, double t) { return static_cast<float>(a + (b - a) * t); }

// Hill heights by world hilliness (Flat, SmallHills, LargeHills, Mountainous, Impassable): ours, by eye.
constexpr double kOuterHillAmpM[5] = {35.0, 110.0, 260.0, 750.0, 1400.0};

double outerHillAmp(double hills) {
    const double h = std::clamp(hills, 0.0, 4.0);
    const int i = std::min(static_cast<int>(h), 3);
    return kOuterHillAmpM[i] + (kOuterHillAmpM[i + 1] - kOuterHillAmpM[i]) * (h - i);
}

}  // namespace

OuterLandSettings outerLandSettingsFor(const World* world, int tile, const DefDatabase& defs) {
    OuterLandSettings s;
    const Def* def = world != nullptr && tile >= 0 && tile == world->homeTile() ? defs.find("WorldGen", "Homeworld") : nullptr;
    if (def == nullptr) {
        return s;
    }
    // The land's own numbers, then those the atlas changes for its start.
    const Def* atlas = world->generator() == World::kHomeGenerator ? defs.find("WorldGen", "HomeAtlas") : nullptr;
    for (const Def* from : {def, atlas}) {
        if (from == nullptr) {
            continue;
        }
        s.tileSpanM = from->number("outlook.tileSpanM", s.tileSpanM);
        s.reliefScale = from->number("outlook.reliefScale", s.reliefScale);
        s.regionFullM = from->number("outlook.regionFullM", s.regionFullM);
        s.regionFadeM = from->number("outlook.regionFadeM", s.regionFadeM);
        s.hillRampM = from->number("outlook.hillRampM", s.hillRampM);
        s.distantRangeM = from->number("outlook.distantRangeM", s.distantRangeM);
        s.worldReach = static_cast<int>(from->integer("outlook.worldReach", s.worldReach));
        s.elevationShare = from->number("outlook.elevationShare", s.elevationShare);
        s.peakScale = from->number("outlook.peakScale", s.peakScale);
        s.ridgeM = from->number("outlook.ridgeM", s.ridgeM);
        s.rangeSolid = from->number("outlook.rangeSolid", s.rangeSolid);
        s.riverWanderM = from->number("outlook.riverWanderM", s.riverWanderM);
        s.strayTiles = from->number("outlook.strayTiles", s.strayTiles);
    }
    return s;
}

void OuterLand::copyMap(const Map& map, const Plants* plants, std::vector<uint8_t>* treeCell) {
    const int w = width_;
    const int h = height_;
    const size_t cells = static_cast<size_t>(w) * static_cast<size_t>(h);

    // The map as it is now.
    mapGround_.assign(cells, 0.0f);
    mapWater_.assign(cells, kOuterNaN);
    mapKind_.assign(cells, 0);
    mapFertility_.assign(cells, 1.0f);
    mapRockTop_.assign(cells, 0.0f);
    if (treeCell != nullptr) {
        treeCell->assign(cells, 0);
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const CellPos c{x, y, 0};
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
            const Terrain t = map.terrain(c);
            mapRockTop_[i] = t == Terrain::Rock ? map.rockHeight(c) : 0.0f;
            mapGround_[i] = map.groundHeight(c) + mapRockTop_[i];
            const float surface = map.waterSurface(c);
            const bool wet = t == Terrain::Water || t == Terrain::ShallowWater;
            mapWater_[i] = wet ? surface : kOuterNaN;
            mapKind_[i] = static_cast<uint8_t>(wet                             ? 4
                                               : t == Terrain::Sand           ? 1
                                               : t == Terrain::Rock           ? 2
                                               : t == Terrain::RoughStone || t == Terrain::Mud ? 3
                                                                                : 0);
            if (plants) {
                mapFertility_[i] = plants->fertility(c);
                if (treeCell != nullptr) {
                    (*treeCell)[i] = plants->isTree(c) ? 1 : 0;
                }
            }
        }
    }
}

void OuterLand::setupWithin(const Map& map, const Plants* plants, const OuterLand& parent, int x, int y, float z) {
    settings_ = parent.settings_;
    width_ = map.width();
    height_ = map.height();
    seed_ = parent.seed_;
    plain_ = parent.plain_;
    seaLevel_ = parent.seaLevel_;
    parent_ = &parent;
    parentX_ = x;
    parentY_ = y;
    parentZ_ = z;
    copyMap(map, plants, nullptr);
}

void OuterLand::setup(const Map& map, const Plants* plants, const World* world, int tile, uint64_t seed,
                      const OuterLandSettings& settings) {
    settings_ = settings;
    width_ = map.width();
    height_ = map.height();
    seed_ = outerHash(seed ^ 0x4F757465724C616EULL);
    railExits_ = map.railExits();
    const int w = width_;
    const int h = height_;
    std::vector<uint8_t> treeCell;
    copyMap(map, plants, &treeCell);

    // The edge, side by side. Cell (along, depth) of a side in map cells.
    const auto cellOf = [w, h](int side, int along, int depth, int& cx, int& cy) {
        switch (side) {
            case 0: cx = along; cy = depth; break;
            case 1: cx = w - 1 - depth; cy = along; break;
            case 2: cx = along; cy = h - 1 - depth; break;
            default: cx = depth; cy = along; break;
        }
        cx = std::clamp(cx, 0, w - 1);
        cy = std::clamp(cy, 0, h - 1);
    };
    std::vector<float> allGround;
    double treeSum = 0.0;
    double fertSum = 0.0;
    int edgeSamples = 0;
    for (int side = 0; side < 4; ++side) {
        const int length = side % 2 == 0 ? w : h;
        Side& s = sides_[static_cast<size_t>(side)];
        const size_t n = static_cast<size_t>(length) + 1;
        for (std::vector<float>* v : {&s.exactGround, &s.exactWater, &s.ground, &s.waterLevel, &s.water, &s.sand, &s.rock,
                                      &s.gravel, &s.fertility, &s.trees, &s.waterRun, &s.waterDist}) {
            v->assign(n, 0.0f);
        }
        for (int u = 0; u <= length; ++u) {
            // The exact edge: the corner height the terrain mesh draws at this vertex (the cell beside it, clamped).
            int cx = 0;
            int cy = 0;
            cellOf(side, std::min(u, length - 1), 0, cx, cy);
            const size_t ei = static_cast<size_t>(cy) * static_cast<size_t>(w) + static_cast<size_t>(cx);
            const int gx = side == 1 ? w : side == 3 ? 0 : u;
            const int gy = side == 2 ? h : side == 0 ? 0 : u;
            float exact = map.groundHeight(std::clamp(gx, 0, w - 1), std::clamp(gy, 0, h - 1));
            if (mapKind_[ei] == 2) {
                exact += map.rockHeight(CellPos{cx, cy, 0});
            }
            s.exactGround[static_cast<size_t>(u)] = exact;
            s.exactWater[static_cast<size_t>(u)] = mapWater_[ei];

            // The smoothed edge: cells a band deep and a window wide.
            double g = 0.0, sand = 0.0, rock = 0.0, gravel = 0.0, fert = 0.0, trees = 0.0, wet = 0.0, level = 0.0;
            int count = 0;
            int levels = 0;
            for (int a = u - kOuterBandHalf; a < u + kOuterBandHalf; ++a) {
                for (int dpt = 0; dpt < kOuterBandDepth; ++dpt) {
                    cellOf(side, std::clamp(a, 0, length - 1), dpt, cx, cy);
                    const size_t i = static_cast<size_t>(cy) * static_cast<size_t>(w) + static_cast<size_t>(cx);
                    const uint8_t kind = mapKind_[i];
                    g += mapGround_[i];
                    sand += kind == 1 ? 1.0 : 0.0;
                    rock += kind == 2 ? 1.0 : 0.0;
                    gravel += kind == 3 ? 1.0 : 0.0;
                    fert += mapFertility_[i];
                    trees += treeCell[i];
                    if (kind == 4 && mapWater_[i] == mapWater_[i] && dpt < kOuterWaterDepth && a >= u - kOuterWaterHalf && a < u + kOuterWaterHalf) {
                        wet += 1.0;
                        level += mapWater_[i];
                        ++levels;
                    }
                    ++count;
                }
            }
            const double inv = 1.0 / count;
            s.ground[static_cast<size_t>(u)] = static_cast<float>(g * inv);
            s.sand[static_cast<size_t>(u)] = static_cast<float>(sand * inv);
            s.rock[static_cast<size_t>(u)] = static_cast<float>(rock * inv);
            s.gravel[static_cast<size_t>(u)] = static_cast<float>(gravel * inv);
            s.fertility[static_cast<size_t>(u)] = static_cast<float>(fert * inv);
            s.trees[static_cast<size_t>(u)] = static_cast<float>(trees * inv);
            s.water[static_cast<size_t>(u)] = static_cast<float>(wet / (kOuterWaterDepth * kOuterWaterHalf * 2));
            s.waterLevel[static_cast<size_t>(u)] = levels > 0 ? static_cast<float>(level / levels) : kOuterNaN;
            if (s.water[static_cast<size_t>(u)] < 0.05f) {
                allGround.push_back(s.ground[static_cast<size_t>(u)]);
            }
            treeSum += trees * inv;
            fertSum += fert * inv;
            ++edgeSamples;
        }
        // Unbroken stretches of water along the edge: a creek or river is narrow, a lake wide.
        for (int u = 0; u <= length;) {
            if (s.water[static_cast<size_t>(u)] <= 0.0f) {
                ++u;
                continue;
            }
            int end = u;
            while (end <= length && s.water[static_cast<size_t>(end)] > 0.0f) {
                ++end;
            }
            // Water that flows is a river however long its stretch (one crossing the edge at a slant runs a long way
            // along it): counted as no wider than a lake starts, so it runs on as a river, not a short lake.
            bool flows = false;
            for (int k = u; k < end && !flows; ++k) {
                for (int dpt = 0; dpt < kOuterWaterDepth && !flows; ++dpt) {
                    int fx = 0;
                    int fy = 0;
                    cellOf(side, std::min(k, length - 1), dpt, fx, fy);
                    float vx = 0.0f;
                    float vy = 0.0f;
                    map.flowAt(CellPos{fx, fy, 0}, vx, vy);
                    flows = vx != 0.0f || vy != 0.0f;
                }
            }
            const double run = flows ? std::min(static_cast<double>(end - u), settings_.lakeFromM) : static_cast<double>(end - u);
            for (int k = u; k < end; ++k) {
                s.waterRun[static_cast<size_t>(k)] = static_cast<float>(run);
            }
            u = end;
        }
        // Distance along the edge to the nearest wet vertex, both ways, and that water's level for every vertex.
        const float far = 1.0e6f;
        std::vector<float> nearLevel(n, kOuterNaN);
        std::vector<float> nearRun(n, 0.0f);
        float last = far;
        float lastLevel = kOuterNaN;
        float lastRun = 0.0f;
        for (int u = 0; u <= length; ++u) {
            const size_t k = static_cast<size_t>(u);
            if (s.water[k] > 0.0f && s.waterLevel[k] == s.waterLevel[k]) {
                last = 0.0f;
                lastLevel = s.waterLevel[k];
                lastRun = s.waterRun[k];
            } else {
                last += 1.0f;
            }
            s.waterDist[k] = last;
            nearLevel[k] = lastLevel;
            nearRun[k] = lastRun;
        }
        last = far;
        lastLevel = kOuterNaN;
        lastRun = 0.0f;
        for (int u = length; u >= 0; --u) {
            const size_t k = static_cast<size_t>(u);
            if (s.water[k] > 0.0f && s.waterLevel[k] == s.waterLevel[k]) {
                last = 0.0f;
                lastLevel = s.waterLevel[k];
                lastRun = s.waterRun[k];
            } else {
                last += 1.0f;
            }
            if (last < s.waterDist[k]) {
                s.waterDist[k] = last;
                nearLevel[k] = lastLevel;
                nearRun[k] = lastRun;
            }
        }
        s.waterLevel = nearLevel;
        s.waterRun = nearRun;
    }
    if (allGround.empty()) {
        allGround.push_back(sides_[0].ground.empty() ? 16.0f : sides_[0].ground[0]);
    }
    std::nth_element(allGround.begin(), allGround.begin() + static_cast<std::ptrdiff_t>(allGround.size() / 2), allGround.end());
    plain_ = allGround[allGround.size() / 2];
    edgeTrees_ = edgeSamples ? static_cast<float>(treeSum / edgeSamples) : 0.0f;
    edgeFertility_ = edgeSamples ? static_cast<float>(fertSum / edgeSamples) : 1.0f;

    region_ = map.genField();

    // The world round the start tile.
    hasWorld_ = world && !world->empty() && tile >= 0 && tile < world->tileCount();
    mapHills_ = 0.0f;
    seaLevel_ = kOuterNaN;
    if (hasWorld_) {
        const int sx = world->tileX(tile);
        const int sy = world->tileY(tile);
        const WorldTile& start = world->tile(tile);
        startElevation_ = static_cast<float>(std::max<int>(start.elevation, 1));
        startRain_ = start.rainfall;
        startTemperature_ = start.temperature;
        mapHills_ = static_cast<float>(start.hilliness);
        bool anySea = false;
        const int reach = std::clamp(settings_.worldReach, 1, kWorldReach);
        for (std::vector<float>* values : {&elevation_, &hills_, &rain_, &temperature_}) {
            values->assign(static_cast<size_t>(kWorldSide) * static_cast<size_t>(kWorldSide), 0.0f);
        }
        for (int dy = -reach; dy <= reach; ++dy) {
            for (int dx = -reach; dx <= reach; ++dx) {
                const int wx = ((sx + dx) % world->width() + world->width()) % world->width();
                const int wy = std::clamp(sy + dy, 0, world->height() - 1);
                const WorldTile& t = world->tile(world->index(wx, wy));
                const size_t k = static_cast<size_t>((dy + kWorldReach) * kWorldSide + dx + kWorldReach);
                // Land never drawn under the sea and sea never over land: a coast tile is a metre up at least.
                elevation_[k] = t.water ? static_cast<float>(std::min<int>(t.elevation, -30)) : static_cast<float>(std::max<int>(t.elevation, 2));
                hills_[k] = t.water ? 0.0f : static_cast<float>(t.hilliness);
                rain_[k] = t.rainfall;
                temperature_[k] = t.temperature;
                anySea = anySea || t.water;
            }
        }
        if (anySea && map.coast().on) {
            // A map with a shore: the sea out there is the map's own sea, at its level, whatever its edges' hills say.
            plain_ = static_cast<float>(map.waterTable() + startElevation_ * settings_.reliefScale);
        }
        if (anySea) {
            seaLevel_ = static_cast<float>(plain_ - startElevation_ * settings_.reliefScale);
        }
    } else {
        startElevation_ = 50.0f;
        startRain_ = 2000.0f;
        startTemperature_ = 26.0f;
        // Without a world, the hill share the map was made with says how hilly the land round is.
        mapHills_ = 0.0f;
    }
}

void OuterLand::tileValues(double tx, double ty, float& elevation, float& hills, float& rain, float& temperature) const {
    // tx, ty in tiles from the start tile's middle; values bilinear between tile middles with a soft step.
    const int reach = std::clamp(settings_.worldReach, 1, kWorldReach);
    const double fx = std::clamp(tx, -static_cast<double>(reach), static_cast<double>(reach));
    const double fy = std::clamp(ty, -static_cast<double>(reach), static_cast<double>(reach));
    const double bx = std::floor(fx);
    const double by = std::floor(fy);
    const int ix = std::clamp(static_cast<int>(bx) + kWorldReach, 0, kWorldReach + reach);
    const int iy = std::clamp(static_cast<int>(by) + kWorldReach, 0, kWorldReach + reach);
    const int ix1 = std::min(ix + 1, kWorldReach + reach);
    const int iy1 = std::min(iy + 1, kWorldReach + reach);
    const double ax = outerSmooth(0.0, 1.0, fx - bx);
    const double ay = outerSmooth(0.0, 1.0, fy - by);
    if (settings_.rowShift != 0.0) {
        // One connected world: every other row of tiles lies half a tile over, as on the world map.
        const auto row = [&](const std::vector<float>& v, int r) {
            const double at = std::clamp(tx - (((r - kWorldReach) & 1) != 0 ? settings_.rowShift : 0.0), -static_cast<double>(reach), static_cast<double>(reach));
            const double left = std::floor(at);
            const int c = std::clamp(static_cast<int>(left) + kWorldReach, 0, kWorldReach + reach);
            const int c1 = std::min(c + 1, kWorldReach + reach);
            return outerLerp(v[static_cast<size_t>(r * kWorldSide + c)], v[static_cast<size_t>(r * kWorldSide + c1)], outerSmooth(0.0, 1.0, at - left));
        };
        const auto rows = [&](const std::vector<float>& v) { return outerLerp(row(v, iy), row(v, iy1), ay); };
        elevation = rows(elevation_);
        hills = rows(hills_);
        rain = rows(rain_);
        temperature = rows(temperature_);
        return;
    }
    const auto mix = [&](const std::vector<float>& v) {
        const float a = v[static_cast<size_t>(iy * kWorldSide + ix)];
        const float b = v[static_cast<size_t>(iy * kWorldSide + ix1)];
        const float c = v[static_cast<size_t>(iy1 * kWorldSide + ix)];
        const float d = v[static_cast<size_t>(iy1 * kWorldSide + ix1)];
        return outerLerp(outerLerp(a, b, ax), outerLerp(c, d, ax), ay);
    };
    elevation = mix(elevation_);
    hills = mix(hills_);
    rain = mix(rain_);
    temperature = mix(temperature_);
}

double OuterLand::outsideDistance(double x, double y) const {
    const double dx = x < 0.0 ? -x : x > width_ ? x - width_ : 0.0;
    const double dy = y < 0.0 ? -y : y > height_ ? y - height_ : 0.0;
    return std::sqrt(dx * dx + dy * dy);
}

double OuterLand::curvatureDrop(double x, double y) const {
    const double d = outsideDistance(x, y);
    return d * d / (2.0 * settings_.planetRadiusM) * settings_.curvatureScale;
}

OuterLand::Near OuterLand::sideAt(int side, double along) const {
    const Side& s = sides_[static_cast<size_t>(side)];
    const int last = static_cast<int>(s.ground.size()) - 1;
    const double a = std::clamp(along, 0.0, static_cast<double>(last));
    const int i0 = std::min(static_cast<int>(a), last);
    const int i1 = std::min(i0 + 1, last);
    const double t = a - i0;
    const auto lin = [&](const std::vector<float>& v) { return outerLerp(v[static_cast<size_t>(i0)], v[static_cast<size_t>(i1)], t); };
    const auto pick = [&](const std::vector<float>& v) {
        // Water levels: NaN where none; take the nearer vertex's.
        const float v0 = v[static_cast<size_t>(i0)];
        const float v1 = v[static_cast<size_t>(i1)];
        if (v0 != v0 || v1 != v1) {
            return t < 0.5 ? v0 : v1;
        }
        return outerLerp(v0, v1, t);
    };
    Near n{};
    n.exactGround = lin(s.exactGround);
    n.ground = lin(s.ground);
    n.sand = lin(s.sand);
    n.rock = lin(s.rock);
    n.gravel = lin(s.gravel);
    n.fertility = lin(s.fertility);
    n.trees = lin(s.trees);
    n.water = lin(s.water);
    n.waterRun = std::max(s.waterRun[static_cast<size_t>(i0)], s.waterRun[static_cast<size_t>(i1)]);
    n.waterDist = lin(s.waterDist);
    n.waterLevel = pick(s.waterLevel);
    n.exactWater = pick(s.exactWater);
    return n;
}

OuterLand::Near OuterLand::nearAt(double x, double y, double& outside, int& side, double& along) const {
    const double ex = x < 0.0 ? -x : x > width_ ? x - width_ : 0.0;
    const double ey = y < 0.0 ? -y : y > height_ ? y - height_ : 0.0;
    outside = std::sqrt(ex * ex + ey * ey);
    const int sideX = x < 0.0 ? 3 : 1;
    const int sideY = y < 0.0 ? 0 : 2;
    if (ex == 0.0 && ey == 0.0) {
        // Right on the far sides' line (x == width or y == height): that side, not the corner.
        side = y >= height_ ? 2 : 1;
        along = side == 2 ? std::clamp(x, 0.0, static_cast<double>(width_)) : std::clamp(y, 0.0, static_cast<double>(height_));
        return sideAt(side, along);
    }
    if (ey == 0.0) {
        side = sideX;
        along = std::clamp(y, 0.0, static_cast<double>(height_));
        return sideAt(side, along);
    }
    if (ex == 0.0) {
        side = sideY;
        along = std::clamp(x, 0.0, static_cast<double>(width_));
        return sideAt(side, along);
    }
    // Past a corner: the two sides' ends, mixed by direction so it joins both sides without a seam.
    const double ax = std::clamp(y, 0.0, static_cast<double>(height_));
    const double ay = std::clamp(x, 0.0, static_cast<double>(width_));
    const Near a = sideAt(sideX, ax);
    const Near b = sideAt(sideY, ay);
    const double t = ey / (ex + ey);
    side = t < 0.5 ? sideX : sideY;
    along = t < 0.5 ? ax : ay;
    Near n{};
    n.exactGround = outerLerp(a.exactGround, b.exactGround, t);
    n.ground = outerLerp(a.ground, b.ground, t);
    n.sand = outerLerp(a.sand, b.sand, t);
    n.rock = outerLerp(a.rock, b.rock, t);
    n.gravel = outerLerp(a.gravel, b.gravel, t);
    n.fertility = outerLerp(a.fertility, b.fertility, t);
    n.trees = outerLerp(a.trees, b.trees, t);
    n.water = 0.0f;  // rivers don't run on past a corner
    n.waterRun = 0.0f;
    n.waterDist = 1.0e6f;
    n.waterLevel = kOuterNaN;
    n.exactWater = kOuterNaN;
    return n;
}

OuterLand::Far OuterLand::farAt(double x, double y, double outside) const {
    Far f{};
    const double cx = x - width_ * 0.5;
    const double cy = y - height_ * 0.5;
    float elevation = startElevation_;
    float hills = mapHills_;
    float rain = startRain_;
    float temperature = startTemperature_;
    if (hasWorld_) {
        // The tile grid warped a little, so coasts and ranges don't follow it.
        const double span = settings_.tileSpanM;
        const double bend = span / 1.5;
        const double wx = (outerFbm(seed_ + 11, cx / bend, cy / bend, 3) - 0.5) * settings_.strayTiles;
        const double wy = (outerFbm(seed_ + 12, cx / bend, cy / bend, 3) - 0.5) * settings_.strayTiles;
        tileValues(cx / span + wx, cy / span + wy, elevation, hills, rain, temperature);
    }
    const double relief = settings_.reliefScale;
    const double base = plain_ + (elevation - startElevation_) * relief * (elevation > startElevation_ ? settings_.elevationShare : 1.0);

    // Hills: rolling ground everywhere, ridged ranges in clusters, all lower near the map.
    const double ramp = settings_.nearHillShare + (1.0 - settings_.nearHillShare) * outerSmooth(0.0, settings_.hillRampM, outside);
    const double amp = outerHillAmp(hills) * relief * ramp * (1.0 + (settings_.peakScale - 1.0) * outerSmooth(1.5, 3.0, hills));
    const double rolling = outerFbm(seed_ + 21, x / 1800.0, y / 1800.0, 4) - 0.5;
    const double ridge = settings_.rangeSolid > 0.0 ? outerPeaks(seed_ + 22, x / settings_.ridgeM, y / settings_.ridgeM, 7)
                                                    : outerRidged(seed_ + 22, x / settings_.ridgeM, y / settings_.ridgeM, 5);
    const double cluster = std::max(outerSmooth(0.42, 0.72, outerFbm(seed_ + 23, x / 11000.0, y / 11000.0, 3)),
                                    settings_.rangeSolid * outerSmooth(1.5, 2.8, hills));
    const double land = elevation > 0.0f ? 1.0 : outerSmooth(-60.0, 0.0, elevation);
    double hill = amp * (cluster * ridge * 1.1 + 0.18 * ridge + 0.35 * rolling) * land;
    // Distant ranges: long ridged mountains in some directions, crests about a kilometre up.
    // The noise is read only where a range can be: the near land, where most samples are, skips it (range stays 0).
    const double rangeIn = outerSmooth(settings_.distantRangeFromM, settings_.distantRangeFullM, outside);
    double rangeRidge = 0.0;
    double range = 0.0;
    if (rangeIn > 0.0 && land > 0.0 && settings_.distantRangeM > 0.0f) {
        const double rangeCluster = outerSmooth(0.42, 0.62, outerFbm(seed_ + 27, x / 30000.0, y / 30000.0, 3));
        if (rangeCluster > 0.0) {
            rangeRidge = outerRidged(seed_ + 26, x / 9000.0, y / 9000.0, 5);
            range = settings_.distantRangeM * relief * rangeIn * rangeCluster * land;
        }
    }
    hill += range * rangeRidge;
    // Small rolls like the map's plain, growing in from the edge.
    hill += (outerFbm(seed_ + 24, x / 160.0, y / 160.0, 3) - 0.5) * 3.0 * outerSmooth(0.0, 120.0, outside);
    f.ground = static_cast<float>(base + hill);

    f.sea = seaLevel_ == seaLevel_ && f.ground < seaLevel_;
    const double above = seaLevel_ == seaLevel_ ? f.ground - seaLevel_ : 1000.0;
    const double heightAboveSea = (f.ground - plain_) / std::max(relief, 0.01) + startElevation_;
    const double temp = temperature - 0.0065 * (heightAboveSea - elevation);
    f.snow = static_cast<float>(outerSmooth(-1.0, -7.0, temp));
    const double peak = cluster * ridge;
    f.rock = static_cast<float>(std::max({outerSmooth(0.45, 0.8, peak) * std::min(1.0, amp / 250.0), outerSmooth(2500.0, 3500.0, heightAboveSea),
                                          outerSmooth(0.35, 0.7, rangeRidge) * std::min(1.0, range / 400.0)}));
    f.sand = static_cast<float>(std::max(outerSmooth(3.5, 0.5, above), outerSmooth(450.0, 150.0, rain)));
    f.fertility = static_cast<float>(std::clamp(rain / 1600.0, 0.5, 1.4));
    // Woods: the edge's own, more or less with the rain, none on rock, snow, sand, water or above the tree line.
    const double wet = std::clamp(rain / std::max(startRain_, 100.0f), 0.0f, 1.4f);
    const double treeLine = outerSmooth(2.0, 7.0, temp);
    const double patch = 0.6 + 0.8 * outerFbm(seed_ + 25, x / 700.0, y / 700.0, 3);
    f.trees = static_cast<float>(edgeTrees_ * wet * treeLine * patch * (1.0 - f.rock) * (1.0 - f.snow) * (1.0 - 0.85 * f.sand) * (f.sea ? 0.0 : 1.0));
    return f;
}

bool OuterLand::regionAt(double x, double y, double outside, Far& out, double& share, float& lake) const {
    lake = kOuterNaN;
    share = region_.valid() ? 1.0 - outerSmooth(settings_.regionFullM, settings_.regionFadeM, outside) : 0.0;
    if (share <= 0.0) {
        return false;
    }
    // More of the map's own country: its generator's ground, bare rock where its hills stand highest (a rock cell's
    // 4 m block, eased in over a metre of hill), its lakes at the water table, beaches round them.
    const MapGenLand g = region_.at(x, y);
    out = Far{};
    out.rockTop = std::max(kOuterRockTopM * g.rock, g.mountainM);
    out.ground = g.ground + out.rockTop;
    out.rock = g.rock;
    const float above = g.ground - g.waterTable;
    out.sand = static_cast<float>(outerSmooth(1.6, 0.6, above));
    out.sea = false;
    out.snow = 0.0f;
    out.fertility = edgeFertility_;
    // Woods as thick as the map's edge, in patches: dense stands, open glades and clearings (none on rock, beach or water).
    const double patch = outerFbm(seed_ + 41, x / 220.0, y / 220.0, 3);
    const double glade = outerSmooth(0.36, 0.5, patch);
    const double dense = 0.25 + 1.25 * glade + 0.35 * (outerFbm(seed_ + 42, x / 60.0, y / 60.0, 2) - 0.5);
    lake = above < 0.0f ? g.waterTable : kOuterNaN;
    out.trees = static_cast<float>(std::max(0.0, edgeTrees_ * dense) * (1.0 - g.rock) * (1.0 - out.sand) * (above < 0.0f ? 0.0 : 1.0));
    return true;
}

OuterLandPoint OuterLand::mapPoint(int x, int y) const {
    OuterLandPoint p;
    const size_t i = static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x);
    p.ground = mapGround_[i];
    p.waterLevel = mapWater_[i];
    p.shoreLevel = kOuterNaN;
    const uint8_t kind = mapKind_[i];
    p.sand = kind == 1 ? 1.0f : 0.0f;
    p.rock = kind == 2 ? 1.0f : 0.0f;
    p.gravel = kind == 3 ? 1.0f : 0.0f;
    p.fertility = mapFertility_[i];
    p.rockTop = mapRockTop_[i];
    p.trees = 0.0f;
    p.outside = 0.0f;
    return p;
}

constexpr double kValleyBlock = 250.0;

void OuterLand::setGates(std::vector<RouteGate> gates, std::vector<RouteValley> valleys) {
    gates_ = std::move(gates);
    valleys_ = std::move(valleys);
    valleyFrom_.clear();
    valleyList_.clear();
    valleyWide_ = valleyHigh_ = 0;
    if (valleys_.empty()) {
        return;
    }
    double x0 = 1.0e12, y0 = 1.0e12, x1 = -1.0e12, y1 = -1.0e12;
    for (const RouteValley& v : valleys_) {
        const double r = v.reach;
        x0 = std::min(x0, std::min<double>(v.x0, v.x1) - r);
        y0 = std::min(y0, std::min<double>(v.y0, v.y1) - r);
        x1 = std::max(x1, std::max<double>(v.x0, v.x1) + r);
        y1 = std::max(y1, std::max<double>(v.y0, v.y1) + r);
    }
    valleyX_ = x0;
    valleyY_ = y0;
    valleyWide_ = static_cast<int>((x1 - x0) / kValleyBlock) + 1;
    valleyHigh_ = static_cast<int>((y1 - y0) / kValleyBlock) + 1;
    std::vector<std::vector<uint32_t>> in(static_cast<size_t>(valleyWide_) * static_cast<size_t>(valleyHigh_));
    for (size_t k = 0; k < valleys_.size(); ++k) {
        const RouteValley& v = valleys_[k];
        const auto block = [](double at, double from) { return static_cast<int>((at - from) / kValleyBlock); };
        for (int by = block(std::min(v.y0, v.y1) - v.reach, y0); by <= block(std::max(v.y0, v.y1) + v.reach, y0); ++by) {
            for (int bx = block(std::min(v.x0, v.x1) - v.reach, x0); bx <= block(std::max(v.x0, v.x1) + v.reach, x0); ++bx) {
                if (bx >= 0 && by >= 0 && bx < valleyWide_ && by < valleyHigh_) {
                    in[static_cast<size_t>(by) * static_cast<size_t>(valleyWide_) + static_cast<size_t>(bx)].push_back(static_cast<uint32_t>(k));
                }
            }
        }
    }
    for (const std::vector<uint32_t>& list : in) {
        valleyFrom_.push_back(static_cast<uint32_t>(valleyList_.size()));
        valleyList_.insert(valleyList_.end(), list.begin(), list.end());
    }
    valleyFrom_.push_back(static_cast<uint32_t>(valleyList_.size()));
}

// The land comes down to the lines that go through it. Where it lies lower already nothing changes.
void OuterLand::valleyOn(double x, double y, OuterLandPoint& p) const {
    const int bx = static_cast<int>(std::floor((x - valleyX_) / kValleyBlock));
    const int by = static_cast<int>(std::floor((y - valleyY_) / kValleyBlock));
    if (bx < 0 || by < 0 || bx >= valleyWide_ || by >= valleyHigh_) {
        return;
    }
    const size_t block = static_cast<size_t>(by) * static_cast<size_t>(valleyWide_) + static_cast<size_t>(bx);
    double share = 0.0;
    double sum = 0.0;
    double of = 0.0;
    double bare = 0.0;
    for (uint32_t i = valleyFrom_[block]; i < valleyFrom_[block + 1]; ++i) {
        const RouteValley& v = valleys_[valleyList_[i]];
        const double ax = v.x1 - v.x0;
        const double ay = v.y1 - v.y0;
        const double t = std::clamp(((x - v.x0) * ax + (y - v.y0) * ay) / std::max(1.0e-6, ax * ax + ay * ay), 0.0, 1.0);
        const double d = std::hypot(x - v.x0 - ax * t, y - v.y0 - ay * t);
        if (d >= v.reach) {
            continue;
        }
        const double near = 1.0 - outerSmooth(v.floor, v.reach, d);
        const double weight = near / ((d + 4.0) * (d + 4.0));  // the nearest line's height, and between two something between
        share = std::max(share, near);
        sum += weight * (v.z0 + (v.z1 - v.z0) * t);
        of += weight;
        bare = std::max(bare, 1.0 - outerSmooth(v.floor * 0.4, v.floor * 1.5, d));
    }
    if (of <= 0.0) {
        return;
    }
    share *= outerSmooth(2.0, 120.0, p.outside);  // the colony's own map stays as it is
    if (settings_.volcano.on) {
        share *= 1.0 - settings_.volcano.at(static_cast<float>(x), static_cast<float>(y)).own;
    }
    // Its floor rolls a little, as the plain does.
    const double low = sum / of + (outerFbm(seed_ + 51, x / 90.0, y / 90.0, 3) - 0.55) * 2.0;
    const float down = static_cast<float>(share * std::max(0.0, static_cast<double>(p.ground) - low));
    if (down <= 0.0f) {
        return;
    }
    p.ground -= down;
    p.rockTop = std::max(0.0f, p.rockTop - down);
    p.rock *= static_cast<float>(1.0 - bare * share);
    p.snow *= static_cast<float>(1.0 - bare * share);
    // A river in it comes down with its bed; the sea does not.
    if (!(p.waterLevel <= seaLevel_ + 0.01f)) {
        p.waterLevel -= down;  // NaN stays NaN
    }
    if (!(p.shoreLevel <= seaLevel_ + 0.01f)) {
        p.shoreLevel -= down;
    }
}

const RouteGate* OuterLand::gateAt(double x, double y, bool rail) const {
    constexpr double kNear = 6.0;
    for (const RouteGate& g : gates_) {
        if (g.rail == rail && std::fabs(g.x - x) < kNear && std::fabs(g.y - y) < kNear) {
            return &g;
        }
    }
    return nullptr;
}

// The railway runs on past the edge on its own bank or in its own cutting, then fades into the land.
void OuterLand::railOn(double x, double y, OuterLandPoint& p) const {
    for (const MapRailExit& e : railExits_) {
        const double dx = x - e.x;
        const double dy = y - e.y;
        const double ahead = dx * e.dirX + dy * e.dirY;
        const double side = std::fabs(dy * e.dirX - dx * e.dirY);
        if (ahead < -1.0 || ahead > settings_.railGoneM || side > 60.0) {
            continue;
        }
        const double out = std::max(0.0, side - 5.0);
        const double keep = 1.0 - outerSmooth(settings_.railFullM, settings_.railGoneM, ahead);
        const float low = static_cast<float>(e.ground - out / 1.6);
        const float high = static_cast<float>(e.ground + std::max(0.0, out - 2.5) / 1.6);
        p.ground = outerLerp(p.ground, std::clamp(p.ground, low, high), keep);
        const double near = keep * outerSmooth(11.0, 7.0, side);
        p.trees = static_cast<float>(p.trees * (1.0 - near));
        p.rock = static_cast<float>(p.rock * (1.0 - near));
        p.gravel = std::max(p.gravel, static_cast<float>(keep * outerSmooth(6.5, 4.5, side)));
        if (p.waterLevel < p.ground) {
            p.waterLevel = kOuterNaN;
        }
    }
}

void OuterLand::volcanoOn(double x, double y, OuterLandPoint& p) const {
    const VolcanoShape::Here h = settings_.volcano.at(static_cast<float>(x), static_cast<float>(y));
    if (h.own <= 0.0f && h.rise <= 0.0f) {
        return;
    }
    // Its foot runs out before the map's edge: there the land is the map's.
    const float in = static_cast<float>(outerSmooth(2.0, 70.0, p.outside));
    const float own = h.own * in;
    p.ground = outerLerp(p.ground, settings_.volcano.ground, own) + h.rise * in;
    p.rock *= 1.0f - own;
    p.rockTop *= 1.0f - own;
    p.sand *= 1.0f - own;
    p.snow *= 1.0f - own;
    p.gravel = std::max(p.gravel, h.bare * in);
    p.lavaRock = std::max(p.lavaRock, h.bare * in * (1.0f + h.stain));
    p.glass = h.glass - h.cinder * (1.0f - h.glass);
    p.trees *= 1.0f - h.bare * in;
    if (p.hasWater() && p.waterLevel < p.ground + 0.02f) {
        p.waterLevel = kOuterNaN;
    }
    if (own > 0.5f) {
        p.shore = 1.0e6f;
        p.shoreLevel = kOuterNaN;
    }
}

OuterLandPoint OuterLand::at(double x, double y) const {
    OuterLandPoint p = landAt(x, y);
    if (parent_ == nullptr && settings_.volcano.on && p.outside > 0.0f) {
        volcanoOn(x, y, p);
    }
    if (!railExits_.empty() && p.outside > 0.0f) {
        railOn(x, y, p);
    }
    const OuterLandSettings::Flat& flat = settings_.flat;
    if (flat.size > 0.0 && p.outside > 0.0f) {
        const double dx = std::max({flat.x - x, 0.0, x - flat.x - flat.size});
        const double dy = std::max({flat.y - y, 0.0, y - flat.y - flat.size});
        const double d = std::sqrt(dx * dx + dy * dy);
        if (d < flat.lowReach && !std::isnan(seaLevel_) && p.ground > seaLevel_) {
            const float share = outerLerp(flat.lowShare, 1.0f, outerSmooth(0.0, flat.lowReach, d));
            p.ground = seaLevel_ + (p.ground - seaLevel_) * share;
            if (p.waterLevel > seaLevel_) {
                p.waterLevel = seaLevel_ + (p.waterLevel - seaLevel_) * share;
            }
            if (p.rockTop > seaLevel_) {
                p.rockTop = seaLevel_ + (p.rockTop - seaLevel_) * share;
            }
        }
        double level = d;  // to the nearest of the squares
        for (const std::array<double, 2>& more : flat.also) {
            const double mx = std::max({more[0] - x, 0.0, x - more[0] - flat.size});
            const double my = std::max({more[1] - y, 0.0, y - more[1] - flat.size});
            level = std::min(level, std::sqrt(mx * mx + my * my));
        }
        if (level < flat.rim) {
            const double t = 1.0 - outerSmooth(0.0, flat.rim, level);
            const float bare = static_cast<float>(1.0 - outerSmooth(flat.rim * 0.15, flat.rim * 0.4, level));
            p.ground = outerLerp(p.ground, flat.height, t);
            p.rock = outerLerp(p.rock, 0.0f, bare);
            p.trees = outerLerp(p.trees, 0.0f, bare);
            if (p.waterLevel < p.ground + 0.02f) {
                p.waterLevel = kOuterNaN;
            }
        }
    }
    if (!valleys_.empty() && p.outside > 0.0f) {
        valleyOn(x, y, p);
    }
    return p;
}

OuterLandPoint OuterLand::landAt(double x, double y) const {
    OuterLandPoint p;
    if (width_ <= 0) {
        p.waterLevel = kOuterNaN;
        p.shoreLevel = kOuterNaN;
        return p;
    }
    if (x >= 0.0 && y >= 0.0 && x < width_ && y < height_) {
        return mapPoint(static_cast<int>(x), static_cast<int>(y));
    }
    if (parent_ != nullptr) {
        OuterLandPoint out = parent_->at(x + parentX_, y + parentY_);
        out.outside = static_cast<float>(outsideDistance(x, y));
        out.ground -= parentZ_;
        out.waterLevel -= parentZ_;  // NaN stays NaN
        out.shoreLevel -= parentZ_;
        return out;
    }
    double outside = 0.0;
    int side = 0;
    double along = 0.0;
    const Near n = nearAt(x, y, outside, side, along);
    Far f = farAt(x, y, outside);
    // Regions: the map's own generated country goes on past the edge, fading into the far land further out.
    Far region;
    double regionShare = 0.0;
    float lakeLevel = kOuterNaN;
    if (regionAt(x, y, outside, region, regionShare, lakeLevel)) {
        const float t = static_cast<float>(regionShare);
        if (regionShare <= 0.5) {
            lakeLevel = kOuterNaN;
        }
        f.ground = outerLerp(f.ground, region.ground, t);
        f.rock = outerLerp(f.rock, region.rock, t);
        f.rockTop = outerLerp(f.rockTop, region.rockTop, t);
        f.sand = outerLerp(f.sand, region.sand, t);
        f.snow = outerLerp(f.snow, 0.0f, t);
        f.fertility = outerLerp(f.fertility, region.fertility, t);
        f.trees = outerLerp(f.trees, region.trees, t);
        f.sea = f.sea && regionShare < 0.5;
    }
    const double blend = region_.valid() ? settings_.regionEdgeBlendM : settings_.edgeBlendM;
    const double w = outerSmooth(0.0, blend, outside);
    const double wc = outerSmooth(0.0, region_.valid() ? std::min(blend, settings_.coverBlendM) : settings_.coverBlendM, outside);
    // Right at the edge the exact corner heights, smoothing out over the first tens of metres.
    const float nearGround = outerLerp(n.exactGround, n.ground, outerSmooth(0.0, 24.0, outside));
    p.ground = outerLerp(nearGround, f.ground, w);
    p.sand = outerLerp(n.sand, f.sand, wc);
    p.rock = outerLerp(n.rock, f.rock, wc);
    p.gravel = outerLerp(n.gravel, 0.0f, wc);
    p.rockTop = std::max(0.0f, outerLerp(kOuterRockTopM * n.rock, f.rockTop, w));
    p.snow = static_cast<float>(f.snow * w);
    p.fertility = outerLerp(n.fertility, f.fertility, wc);
    p.trees = outerLerp(n.trees, f.trees, wc);
    p.outside = static_cast<float>(outside);
    p.waterLevel = kOuterNaN;
    p.shoreLevel = kOuterNaN;

    const float open = p.ground;  // before a river's banks are laid
    // A river or lake that meets the edge runs on, wandering and narrowing to nothing.
    if (outside < settings_.riverReachM && n.waterDist < settings_.riverWanderM + 30.0) {
        const double wander = (outerFbm(seed_ + 31 + static_cast<uint64_t>(side), outside / 260.0, 0.5, 3) - 0.5) * 2.0 *
                              settings_.riverWanderM * outerSmooth(0.0, 150.0, outside);
        // How far the point is from the water's edge (negative inside), measured along the map's edge after the wander.
        // A river widens a little away from the map (up to 6 m each side); toward its reach it narrows to nothing.
        const Near r = sideAt(side, along + wander);
        const double reach = r.waterRun > settings_.lakeFromM ? r.waterRun * settings_.lakeReach : settings_.riverReachM;
        const double widen = std::min(outside / 150.0, 6.0);
        const double narrow = outerSmooth(reach * 0.4, reach, outside) * (r.waterRun * 0.5 + widen + 1.0);
        const double fromWater = r.waterDist - widen + narrow;
        const bool exact = outside < 2.0 && r.exactWater == r.exactWater;
        // Dry ground right at the edge stays the map's own; the banks dip in over the first metres out.
        // The water's surface: the map's at the edge; further out it follows the land up (a river comes down from
        // higher ground) instead of cutting a trench through the hills at the map's level.
        const float edgeLevel = exact ? r.exactWater : r.waterLevel;
        const float level = exact || edgeLevel != edgeLevel
                                ? edgeLevel
                                : std::max(edgeLevel, outerLerp(edgeLevel, p.ground - 0.8f, outerSmooth(20.0, 400.0, outside)));
        const double bank = exact ? 1.0 : outerSmooth(18.0, 0.0, fromWater) * (fromWater <= 0.5 ? 1.0 : outerSmooth(0.0, 10.0, outside));
        if (bank > 0.0 && level == level && outside < reach) {
            const float bed = outerLerp(std::min(r.exactGround, level - 0.4f), level - 1.5f, outerSmooth(0.0, 30.0, outside));
            // Full depth a metre inside the water line, so a narrow river is a river, not a wet film over its bed.
            const double under = exact ? 1.0 : outerSmooth(0.5, -1.0, fromWater);
            const float shore = outerLerp(level + 0.3f, bed, under);
            // Under the water the bed is dug down; on the dry bank the ground meets the shore, raised where it lay below
            // the water's surface (else the river would end in a dry hollow beside a lip of water).
            const bool underWater = exact || fromWater <= 0.5;
            p.ground = outerLerp(p.ground, underWater ? std::min(p.ground, shore) : shore, bank);
            const bool wet = exact || (underWater && p.ground < level);
            p.shore = static_cast<float>(exact ? -1.0 : fromWater);
            p.shoreLevel = level;
            p.sand = std::max(p.sand, static_cast<float>(0.4 * bank));
            if (wet) {
                p.waterLevel = level;
                p.trees = 0.0f;
            } else {
                p.trees = static_cast<float>(p.trees * (1.0 - bank));
            }
        }
    }
    // A lake of the map's country (its water table), clear of the map's own edge band, or running on from water at the edge
    // (else a bar of dry sand lay across it where the band ends).
    const bool lakeRunsOn = n.water > 0.5f && open < lakeLevel;
    if (lakeLevel == lakeLevel && !p.hasWater() && (lakeRunsOn || (p.ground < lakeLevel && outside > blend))) {
        p.ground = std::min(p.ground, lakeRunsOn ? open : p.ground);
        p.waterLevel = lakeLevel;
        p.trees = 0.0f;
    }
    // The sea.
    if (seaLevel_ == seaLevel_ && p.ground < seaLevel_ && !p.hasWater()) {
        p.waterLevel = seaLevel_;
        p.trees = 0.0f;
    }
    return p;
}

bool OuterLand::treeAt(int cellX, int cellY, uint32_t* variant) const {
    if (width_ <= 0 || (cellX >= 0 && cellY >= 0 && cellX < width_ && cellY < height_)) {
        return false;
    }
    if (parent_ != nullptr) {
        return parent_->treeAt(cellX + parentX_, cellY + parentY_, variant);
    }
    // Only the middle cell of each block can hold a tree.
    const auto floorDiv = [](int v, int d) { return v >= 0 ? v / d : -((-v + d - 1) / d); };
    const int bx = floorDiv(cellX, kTreeBlock);
    const int by = floorDiv(cellY, kTreeBlock);
    if (cellX != bx * kTreeBlock + kTreeBlock / 2 || cellY != by * kTreeBlock + kTreeBlock / 2) {
        return false;
    }
    const OuterLandPoint p = at(cellX + 0.5, cellY + 0.5);
    if (p.hasWater() || p.trees <= 0.0f) {
        return false;
    }
    const uint64_t h = outerHash(seed_ ^ outerHash((static_cast<uint64_t>(static_cast<uint32_t>(cellX)) << 32) | static_cast<uint32_t>(cellY)));
    const double roll = static_cast<double>(h & 0xFFFFFFULL) / 16777216.0;
    if (roll >= static_cast<double>(p.trees) * kTreeBlock * kTreeBlock) {
        return false;
    }
    if (variant) {
        *variant = static_cast<uint32_t>(h >> 32);
    }
    return true;
}

}  // namespace colony
