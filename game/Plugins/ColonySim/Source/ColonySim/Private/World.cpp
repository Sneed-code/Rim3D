#include "ColonySim/World.h"

#include "Planet.h"
#include "WorldRoutes.h"

#include "ColonySim/Hash.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <queue>
#include <set>
#include <utility>

namespace colony {

const char* hillinessName(Hilliness h) {
    switch (h) {
        case Hilliness::Flat: return "Flat";
        case Hilliness::SmallHills: return "SmallHills";
        case Hilliness::LargeHills: return "LargeHills";
        case Hilliness::Mountainous: return "Mountainous";
        case Hilliness::Impassable: return "Impassable";
    }
    return "Flat";
}

const char* riverSizeName(RiverSize r) {
    switch (r) {
        case RiverSize::None: return "None";
        case RiverSize::Creek: return "Creek";
        case RiverSize::River: return "River";
        case RiverSize::LargeRiver: return "LargeRiver";
        case RiverSize::HugeRiver: return "HugeRiver";
    }
    return "None";
}

const char* roadKindName(RoadKind r) {
    switch (r) {
        case RoadKind::None: return "None";
        case RoadKind::Dirt: return "Dirt";
        case RoadKind::Stone: return "Stone";
        case RoadKind::Asphalt: return "Asphalt";
        case RoadKind::Highway: return "Highway";
    }
    return "None";
}

namespace {

// Only + - * / and sqrt are used on floats (no pow, exp or trig), so the world is the same on
// every compiler and platform, like the rest of the sim.

float worldLattice(uint64_t seed, int ix, int iy) {
    const uint64_t h = splitMix64(seed ^ splitMix64(static_cast<uint64_t>(ix) * 0x9E3779B1ULL + static_cast<uint64_t>(iy) * 0x85EBCA6BULL));
    return static_cast<float>(h >> 40) * (1.0f / 16777216.0f);
}

// Value noise in [0, 1), wrapping east to west. u and v run over the whole map (0..1).
float worldNoise(uint64_t seed, float u, float v, int cellsX, int cellsY) {
    const float fx = u * static_cast<float>(cellsX);
    const float fy = v * static_cast<float>(cellsY);
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = std::min(static_cast<int>(std::floor(fy)), cellsY - 1);
    float tx = fx - static_cast<float>(x0);
    float ty = fy - static_cast<float>(y0);
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    const int xa = ((x0 % cellsX) + cellsX) % cellsX;
    const int xb = (xa + 1) % cellsX;
    const float a = worldLattice(seed, xa, y0) * (1.0f - tx) + worldLattice(seed, xb, y0) * tx;
    const float b = worldLattice(seed, xa, y0 + 1) * (1.0f - tx) + worldLattice(seed, xb, y0 + 1) * tx;
    return a * (1.0f - ty) + b * ty;
}

float worldFbm(uint64_t seed, float u, float v, int baseCells, int octaves, int height, int width) {
    float sum = 0.0f;
    float amp = 1.0f;
    float total = 0.0f;
    int cx = std::max(1, baseCells);
    for (int o = 0; o < octaves; ++o) {
        const int cy = std::max(1, cx * height / std::max(1, width));
        sum += amp * worldNoise(splitMix64(seed + static_cast<uint64_t>(o)), u, v, cx, cy);
        total += amp;
        amp *= 0.5f;
        cx *= 2;
    }
    return sum / total;
}

float worldClamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float worldBump(float d, float width) {
    const float q = d / width;
    return 1.0f / (1.0f + q * q);
}

// The k-th smallest of a copy of the values (k in 0..n-1).
float worldQuantile(std::vector<float> values, float q) {
    if (values.empty()) {
        return 0.0f;
    }
    const size_t k = std::min(values.size() - 1, static_cast<size_t>(q * static_cast<float>(values.size())));
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(k), values.end());
    return values[k];
}

struct WorldRule {
    std::string biome;
    float tempMin = -1000.0f;  // matches when temperature > tempMin ...
    float tempMax = 1000.0f;   // ... and <= tempMax
    float rainMin = -1.0f;     // rainfall >= rainMin ...
    float rainMax = 1e9f;      // ... and < rainMax
    int swampy = -1;           // -1 don't care, 0 must not be swampy, 1 must be
};

std::vector<WorldRule> worldReadRules(const Def& def, const char* field) {
    std::vector<WorldRule> rules;
    const size_t n = def.count(field);
    for (size_t i = 0; i < n; ++i) {
        const std::string base = std::string(field) + "." + std::to_string(i) + ".";
        WorldRule r;
        r.biome = def.text((base + "biome").c_str());
        r.tempMin = static_cast<float>(def.number((base + "tempMin").c_str(), r.tempMin));
        r.tempMax = static_cast<float>(def.number((base + "tempMax").c_str(), r.tempMax));
        r.rainMin = static_cast<float>(def.number((base + "rainMin").c_str(), r.rainMin));
        r.rainMax = static_cast<float>(def.number((base + "rainMax").c_str(), r.rainMax));
        if (def.has((base + "swampy").c_str())) {
            r.swampy = def.flag((base + "swampy").c_str()) ? 1 : 0;
        }
        rules.push_back(r);
    }
    return rules;
}

bool worldRuleMatches(const WorldRule& r, float t, float rain, bool swampy) {
    return t > r.tempMin && t <= r.tempMax && rain >= r.rainMin && rain < r.rainMax &&
           (r.swampy < 0 || (r.swampy == 1) == swampy);
}

Hilliness worldHillinessFromName(const std::string& name, Hilliness fallback) {
    for (const Hilliness h : {Hilliness::Flat, Hilliness::SmallHills, Hilliness::LargeHills, Hilliness::Mountainous,
                              Hilliness::Impassable}) {
        if (name == hillinessName(h)) {
            return h;
        }
    }
    return fallback;
}

}  // namespace

int worldRoadStepCost(const WorldTile& t) {
    if (t.water || t.hilliness == Hilliness::Impassable) {
        return -1;
    }
    int cost = 10;
    switch (t.hilliness) {
        case Hilliness::SmallHills: cost = 15; break;
        case Hilliness::LargeHills: cost = 25; break;
        case Hilliness::Mountainous: cost = 60; break;
        default: break;
    }
    switch (t.river) {
        case RiverSize::River: cost += 10; break;
        case RiverSize::LargeRiver: cost += 30; break;
        case RiverSize::HugeRiver: cost += 60; break;
        default: break;
    }
    return cost;
}

namespace {

const char* const kWorldSyllablesA[] = {"Ar", "Bel", "Cor", "Dun", "Eld", "Fal", "Gor", "Har", "Ith", "Jor", "Kel", "Lor", "Mar",
                                        "Nor", "Or", "Pel", "Quen", "Ros", "Sar", "Tor", "Ul", "Ver", "Wyn", "Yor", "Zan"};
const char* const kWorldSyllablesB[] = {"ford", "holm", "wick", "stead", "ton", "mere", "gate", "fell", "haven", "burg"};

}  // namespace

const char* placeKindName(PlaceKind k) {
    switch (k) {
        case PlaceKind::Camp: return "Camp";
        case PlaceKind::Village: return "Village";
        case PlaceKind::Town: return "Town";
        case PlaceKind::City: return "City";
    }
    return "Town";
}

float World::railSideAt(int a, int b) const {
    for (const RailSide& s : railSides_) {
        if ((s.a == a && s.b == b) || (s.a == b && s.b == a)) {
            return s.at;
        }
    }
    return -1.0f;
}

int World::reservedTile(const std::string& what) const {
    for (const auto& [use, tile] : reserved_) {
        if (use == what) {
            return tile;
        }
    }
    return -1;
}

bool World::isReserved(int index) const {
    return std::any_of(reserved_.begin(), reserved_.end(), [index](const std::pair<std::string, int>& r) { return r.second == index; });
}

struct WorldBuilder {
    World& w;
    const DefDatabase& defs;
    const Def& cfg;
    bool planet = false;     // the planet of plates, wind and rivers (Planet.cpp); else the old noise worlds
    std::vector<float> key;  // elevation with a tiny per-tile jitter: strictly ordered, so water flows without ties

    WorldBuilder(World& world, const DefDatabase& d, const Def& c) : w(world), defs(d), cfg(c) {}

    float num(const char* path, float fallback = 0.0f) const { return static_cast<float>(cfg.number(path, fallback)); }

    void run() {
        const int W = w.width_;
        const int H = w.height_;
        const int n = W * H;
        w.tiles_.assign(static_cast<size_t>(n), WorldTile{});

        // Biome palette: every Biomes def, in id order.
        for (const DefId id : defs.idsOfKind("Biomes")) {
            w.biomes_.push_back(defs.get(id).defName());
        }

        if (planet) {
            std::vector<float> swamp;
            planetShape(cfg, w.seed_, W, H, w.tiles_, swamp);
            if (w.generator_ == World::kHomeGenerator) {
                atlasLand();
            }
            biomes(&swamp);
            if (w.generator_ == World::kHomeGenerator) {
                atlasPlaces();
                return;
            }
            settlementsAndRoads();
            return;
        }
        elevation();
        temperature();
        rainfall();
        biomes(nullptr);
        hilliness();
        rivers();
        settlementsAndRoads();
    }

    float u(int x) const { return (static_cast<float>(x) + 0.5f) / static_cast<float>(w.width_); }
    float v(int y) const { return (static_cast<float>(y) + 0.5f) / static_cast<float>(w.height_); }
    float latitude(int y) const { return v(y) * 2.0f - 1.0f; }  // -1 north pole .. 1 south pole
    // |latitude| with the tropics widened: the hot, wet belt reaches "tropicsExtraTiles" tiles further each way.
    float tropicLatitude(int y) const {
        const float extra = num("tropicsExtraTiles", 0.0f) * 2.0f / static_cast<float>(w.height_);
        return std::max(0.0f, std::fabs(latitude(y)) - extra);
    }

    uint64_t salt(uint64_t k) const { return splitMix64(w.seed_ ^ (k * 0x1000193ULL)); }

    void elevation() {
        const int W = w.width_;
        const int H = w.height_;
        const int n = W * H;
        const int cells = static_cast<int>(num("elevation.baseNoiseCells", 4));
        const int oct = static_cast<int>(num("elevation.octaves", 5));
        std::vector<float> e(static_cast<size_t>(n));
        key.assign(static_cast<size_t>(n), 0.0f);
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                e[static_cast<size_t>(w.index(x, y))] = worldFbm(salt(1), u(x), v(y), cells, oct, H, W);
            }
        }
        const float sea = worldQuantile(e, 1.0f - num("landFraction", 0.4f));
        const float lo = *std::min_element(e.begin(), e.end());
        const float hi = *std::max_element(e.begin(), e.end());
        const float peak = num("elevation.highestPeak", 4500);
        const float deep = num("elevation.seaFloorDepth", 4000);
        elev01_.assign(static_cast<size_t>(n), 0.0f);
        for (int i = 0; i < n; ++i) {
            WorldTile& t = w.tiles_[static_cast<size_t>(i)];
            const float ev = e[static_cast<size_t>(i)];
            key[static_cast<size_t>(i)] = ev + static_cast<float>(splitMix64(w.seed_ + static_cast<uint64_t>(i)) % 100000ULL) * 1e-9f;
            if (ev > sea) {
                const float f = (ev - sea) / std::max(1e-6f, hi - sea);
                elev01_[static_cast<size_t>(i)] = f;
                t.elevation = static_cast<int16_t>(f * std::sqrt(f) * peak + 1.0f);
                t.water = false;
            } else {
                const float f = (sea - ev) / std::max(1e-6f, sea - lo);
                t.elevation = static_cast<int16_t>(-(f * deep) - 1.0f);
                t.water = true;
            }
        }
    }

    void temperature() {
        const int W = w.width_;
        const int H = w.height_;
        for (int y = 0; y < H; ++y) {
            const float lat = tropicLatitude(y);
            const float drop = lat * std::sqrt(lat) * num("temperature.poleDrop", 52);
            for (int x = 0; x < W; ++x) {
                WorldTile& t = w.tiles_[static_cast<size_t>(w.index(x, y))];
                const float noise = worldFbm(salt(2), u(x), v(y), 3, 3, H, W) * 2.0f - 1.0f;
                float temp = num("temperature.equator", 29) - drop + noise * num("temperature.noiseSwing", 3);
                if (t.water) {
                    temp *= num("temperature.waterModeration", 0.9f);
                } else {
                    temp -= static_cast<float>(t.elevation) / 1000.0f * num("temperature.lapsePerKm", 6.5f);
                }
                t.temperature = temp;
            }
        }
    }

    void rainfall() {
        const int W = w.width_;
        const int H = w.height_;
        const int radius = static_cast<int>(num("rainfall.coastRadius", 3));
        const int noiseCells = static_cast<int>(num("rainfall.noiseCells", 5));
        for (int y = 0; y < H; ++y) {
            const float lat = std::fabs(latitude(y));
            const float tropicLat = tropicLatitude(y);
            const float zonal = num("rainfall.equatorBand", 0.55f) * worldBump(tropicLat, num("rainfall.equatorWidth", 0.12f)) +
                                num("rainfall.midLatitudeBand", 0.35f) *
                                    worldBump(lat - num("rainfall.midLatitude", 0.65f), num("rainfall.midLatitudeWidth", 0.15f));
            for (int x = 0; x < W; ++x) {
                WorldTile& t = w.tiles_[static_cast<size_t>(w.index(x, y))];
                int wet = 0;
                int seen = 0;
                for (int dy = -radius; dy <= radius; ++dy) {
                    for (int dx = -radius; dx <= radius; ++dx) {
                        const int yy = y + dy;
                        if (yy < 0 || yy >= H) {
                            continue;
                        }
                        ++seen;
                        wet += w.tiles_[static_cast<size_t>(w.index(((x + dx) % W + W) % W, yy))].water ? 1 : 0;
                    }
                }
                const float coastal = seen > 0 ? static_cast<float>(wet) / static_cast<float>(seen) : 0.0f;
                const float noise = worldFbm(salt(3), u(x), v(y), noiseCells, 3, H, W);
                float rain = num("rainfall.base", 150) + num("rainfall.scale", 2400) * zonal * (0.4f + 1.2f * noise) +
                             num("rainfall.coastBonus", 400) * coastal;
                const float cold = worldClamp((t.temperature + 20.0f) / 40.0f, num("rainfall.coldDryFactor", 0.3f), 1.0f);
                t.rainfall = rain * cold;
            }
        }
    }

    int paletteIndex(const std::string& name) const {
        for (size_t i = 0; i < w.biomes_.size(); ++i) {
            if (w.biomes_[i] == name) {
                return static_cast<int>(i);
            }
        }
        for (size_t i = 0; i < w.biomes_.size(); ++i) {
            if (w.biomes_[i] == "TemperateForest") {
                return static_cast<int>(i);
            }
        }
        return w.biomes_.empty() ? kNoBiome : 0;
    }

    // `swampScore`: how wet each tile's ground is, when the planet worked it out; else it is noise.
    void biomes(const std::vector<float>* swampScore) {
        const int W = w.width_;
        const int H = w.height_;
        const std::vector<WorldRule> land = worldReadRules(cfg, "biomeRules");
        const std::vector<WorldRule> sea = worldReadRules(cfg, "waterRules");
        const float swampLimit = swampScore != nullptr ? 1e9f : num("swampiness.threshold", 0.62f);
        const int swampCells = static_cast<int>(num("swampiness.noiseCells", 6));
        std::vector<float> swampNoise(w.tiles_.size(), 0.0f);
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t i = static_cast<size_t>(w.index(x, y));
                swampNoise[i] = swampScore != nullptr ? (*swampScore)[i] : worldFbm(salt(4), u(x), v(y), swampCells, 3, H, W);
            }
        }
        // Each swampy rule's own limit: the wet places a swamp needs are thin bands, so a world
        // whose swamp noise missed them had no swamps at all (seed 42). With `minRuleShare`, at
        // least that share of the land tiles fitting a swampy rule's temperature and rainfall are
        // swampy for it; a world that already had more keeps the plain threshold.
        const float minShare = num("swampiness.minRuleShare", 0.0f);
        std::vector<float> ruleLimit(land.size(), swampLimit);
        for (size_t k = 0; k < land.size() && minShare > 0.0f; ++k) {
            if (land[k].swampy != 1) {
                continue;
            }
            std::vector<float> fits;
            for (size_t i = 0; i < w.tiles_.size(); ++i) {
                const WorldTile& t = w.tiles_[i];
                if (!t.water && worldRuleMatches(land[k], t.temperature, t.rainfall, true)) {
                    fits.push_back(swampNoise[i]);
                }
            }
            if (!fits.empty()) {
                ruleLimit[k] = std::min(swampLimit, worldQuantile(fits, 1.0f - minShare));
            }
        }
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                WorldTile& t = w.tiles_[static_cast<size_t>(w.index(x, y))];
                const float noise = swampNoise[static_cast<size_t>(w.index(x, y))];
                const std::vector<WorldRule>& rules = t.water ? sea : land;
                for (size_t k = 0; k < rules.size(); ++k) {
                    const WorldRule& r = rules[k];
                    // The home world's start is dry jungle whatever the ground says (sneed: not a swamp tile).
                    const bool swampy = noise > (t.water ? swampLimit : ruleLimit[k]) && w.index(x, y) != w.homeTile_;
                    if (worldRuleMatches(r, t.temperature, t.rainfall, swampy)) {
                        t.biome = static_cast<uint8_t>(paletteIndex(r.biome));
                        break;
                    }
                }
            }
        }
    }

    void hilliness() {
        const int W = w.width_;
        const int H = w.height_;
        const int n = W * H;
        std::vector<float> score(static_cast<size_t>(n), 0.0f);
        std::vector<float> landScores;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const int i = w.index(x, y);
                if (w.tiles_[static_cast<size_t>(i)].water) {
                    continue;
                }
                const float s = num("hilliness.elevationWeight", 0.6f) * elev01_[static_cast<size_t>(i)] +
                                num("hilliness.ruggednessWeight", 0.6f) * worldFbm(salt(5), u(x), v(y), 8, 3, H, W);
                score[static_cast<size_t>(i)] = s;
                landScores.push_back(s);
            }
        }
        float cut[4];
        for (size_t k = 0; k < 4; ++k) {
            cut[k] = worldQuantile(landScores, static_cast<float>(cfg.numberAt("hilliness.quantiles", k, 0.5)));
        }
        for (int i = 0; i < n; ++i) {
            WorldTile& t = w.tiles_[static_cast<size_t>(i)];
            if (t.water) {
                continue;
            }
            const float s = score[static_cast<size_t>(i)];
            t.hilliness = s < cut[0]   ? Hilliness::Flat
                          : s < cut[1] ? Hilliness::SmallHills
                          : s < cut[2] ? Hilliness::LargeHills
                          : s < cut[3] ? Hilliness::Mountainous
                                       : Hilliness::Impassable;
        }
    }

    // Water runs from every land tile to its lowest neighbour; a tile's river size is how much
    // water passes through it. A big pit with no way out becomes a lake.
    void rivers() {
        const int n = w.width_ * w.height_;
        std::vector<int> order;
        for (int i = 0; i < n; ++i) {
            if (!w.tiles_[static_cast<size_t>(i)].water) {
                order.push_back(i);
            }
        }
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            const float ka = key[static_cast<size_t>(a)];
            const float kb = key[static_cast<size_t>(b)];
            return ka != kb ? ka > kb : a < b;
        });
        const float unit = std::max(1.0f, std::sqrt(static_cast<float>(order.size())) * num("rivers.sizeUnit", 0.25f));
        std::vector<float> flow(static_cast<size_t>(n), 0.0f);
        std::vector<int> down(static_cast<size_t>(n), -1);
        std::vector<uint8_t> downDir(static_cast<size_t>(n), kNoDirection);
        const float perFlow = num("rivers.rainfallPerFlow", 1500);
        for (const int i : order) {
            flow[static_cast<size_t>(i)] += 1.0f + w.tiles_[static_cast<size_t>(i)].rainfall / perFlow;
            int best = -1;
            int bestDir = 0;
            for (int d = 0; d < 8; ++d) {
                const int j = w.neighbour(i, d);
                if (j < 0 || key[static_cast<size_t>(j)] >= key[static_cast<size_t>(i)]) {
                    continue;
                }
                if (best < 0 || key[static_cast<size_t>(j)] < key[static_cast<size_t>(best)]) {
                    best = j;
                    bestDir = d;
                }
            }
            if (best >= 0) {
                down[static_cast<size_t>(i)] = best;
                downDir[static_cast<size_t>(i)] = static_cast<uint8_t>(bestDir);
                flow[static_cast<size_t>(best)] += flow[static_cast<size_t>(i)];
            }
        }
        for (const int i : order) {
            WorldTile& t = w.tiles_[static_cast<size_t>(i)];
            const float f = flow[static_cast<size_t>(i)] / unit;
            if (down[static_cast<size_t>(i)] < 0) {
                if (f >= num("rivers.lakeSinkAtLeast", 3)) {
                    t.water = true;
                    t.biome = kNoBiome;
                    t.hilliness = Hilliness::Flat;
                }
                continue;
            }
            t.river = f >= num("rivers.hugeRiver", 20)        ? RiverSize::HugeRiver
                      : f >= num("rivers.largeRiver", 8)      ? RiverSize::LargeRiver
                      : f >= num("rivers.river", 3)           ? RiverSize::River
                      : f >= num("rivers.creek", 1)           ? RiverSize::Creek
                                                              : RiverSize::None;
            if (t.river != RiverSize::None) {
                t.riverFlowsTo = downDir[static_cast<size_t>(i)];
            }
        }
        // A river into a lake that was just made ends there; one that flows from a lake tile has no bed.
        for (WorldTile& t : w.tiles_) {
            if (t.water) {
                t.river = RiverSize::None;
                t.riverFlowsTo = kNoDirection;
            }
        }
    }

    int distance(int a, int b) const {
        int dx = std::abs(w.tileX(a) - w.tileX(b));
        dx = std::min(dx, w.width_ - dx);
        return std::max(dx, std::abs(w.tileY(a) - w.tileY(b)));
    }

    // How good a tile is to live on (WorldGen "settlements.sites").
    float livable(int i) const {
        const WorldTile& t = w.tiles_[static_cast<size_t>(i)];
        float s = t.river != RiverSize::None ? num("settlements.sites.river", 0.3f) + 0.05f * static_cast<float>(static_cast<int>(t.river)) : 0.0f;
        bool coast = false;
        for (int side = 0; side < 6; ++side) {
            const int j = w.hexNeighbour(i, side);
            coast = coast || (j >= 0 && w.tiles_[static_cast<size_t>(j)].water);
        }
        s += coast ? num("settlements.sites.coast", 0.3f) : 0.0f;
        s -= num("settlements.sites.perHilliness", 0.2f) * static_cast<float>(static_cast<int>(t.hilliness));
        s += t.temperature > 8.0f && t.temperature < 30.0f ? num("settlements.sites.mild", 0.3f) : 0.0f;
        s -= t.rainfall < 250.0f && t.river == RiverSize::None ? num("settlements.sites.parched", 0.6f) : 0.0f;
        return s;
    }

    // The home world's places, all of them set by hand; WorldRoutes.cpp lays its roads.
    // What the atlas changes of the home world's land: `sea`, bays cut into it, and `land`, tiles with a height or a river of
    // their own (`flowsTo`: N, NE, E and so on).
    void atlasLand() {
        const Def* atlas = defs.find("WorldGen", "HomeAtlas");
        for (size_t i = 0; atlas != nullptr && i < atlas->count("sea"); ++i) {
            const std::string base = "sea." + std::to_string(i) + ".";
            const int x = static_cast<int>(atlas->integer((base + "x").c_str(), -1));
            const int y = static_cast<int>(atlas->integer((base + "y").c_str(), -1));
            if (x < 0 || x >= w.width_ || y < 0 || y >= w.height_) {
                continue;
            }
            WorldTile& t = w.tiles_[static_cast<size_t>(w.index(x, y))];
            t.water = true;
            t.elevation = -40;  // shallow, as a bay is
            t.hilliness = Hilliness::Flat;
            t.river = RiverSize::None;
            t.riverFlowsTo = kNoDirection;
        }
        static constexpr const char* kWays[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        for (size_t i = 0; atlas != nullptr && i < atlas->count("land"); ++i) {
            const std::string base = "land." + std::to_string(i) + ".";
            const int x = static_cast<int>(atlas->integer((base + "x").c_str(), -1));
            const int y = static_cast<int>(atlas->integer((base + "y").c_str(), -1));
            if (x < 0 || x >= w.width_ || y < 0 || y >= w.height_) {
                continue;
            }
            WorldTile& t = w.tiles_[static_cast<size_t>(w.index(x, y))];
            t.elevation = static_cast<int16_t>(atlas->integer((base + "elevation").c_str(), t.elevation));
            const std::string river = atlas->text((base + "river").c_str());
            for (const RiverSize size : {RiverSize::Creek, RiverSize::River, RiverSize::LargeRiver, RiverSize::HugeRiver}) {
                t.river = river == riverSizeName(size) ? size : t.river;
            }
            const std::string way = atlas->text((base + "flowsTo").c_str());
            for (int dir = 0; dir < 8; ++dir) {
                if (way == kWays[dir]) {
                    t.riverFlowsTo = static_cast<decltype(t.riverFlowsTo)>(dir);
                }
            }
        }
    }

    void atlasPlaces() {
        const Def* atlas = defs.find("WorldGen", "HomeAtlas");
        if (atlas == nullptr) {
            return;
        }
        const auto tileOf = [&](const std::string& base) {
            return w.index(static_cast<int>(atlas->integer((base + "x").c_str(), 0)), static_cast<int>(atlas->integer((base + "y").c_str(), 0)));
        };
        for (size_t i = 0; i < atlas->count("places"); ++i) {
            const std::string base = "places." + std::to_string(i) + ".";
            WorldSettlement s;
            s.tile = tileOf(base);
            s.name = atlas->text((base + "name").c_str());
            s.faction = atlas->text((base + "faction").c_str());
            const std::string kind = atlas->text((base + "kind").c_str());
            for (const PlaceKind k : {PlaceKind::Camp, PlaceKind::Village, PlaceKind::Town, PlaceKind::City}) {
                s.kind = kind == placeKindName(k) ? k : s.kind;
            }
            if (!w.canVisit(s.tile) || w.tiles_[static_cast<size_t>(s.tile)].settlement != kNoSettlement) {
                continue;  // the tests see to it that this never happens
            }
            if (atlas->flag((base + "city").c_str())) {
                w.cityTile_ = s.tile;
            }
            w.tiles_[static_cast<size_t>(s.tile)].settlement = static_cast<int32_t>(w.settlements_.size());
            w.settlements_.push_back(std::move(s));
        }
        for (size_t i = 0; i < atlas->count("reserved"); ++i) {
            const std::string base = "reserved." + std::to_string(i) + ".";
            w.reserved_.push_back({atlas->text((base + "for").c_str()), tileOf(base)});
        }
        for (size_t i = 0; i < atlas->count("landmarks"); ++i) {
            const std::string base = "landmarks." + std::to_string(i) + ".";
            WorldLandmark m;
            m.name = atlas->text((base + "name").c_str());
            m.kind = atlas->text((base + "kind").c_str());
            // The def counts columns and rows; rows lie sqrt(3)/2 of a tile apart (as WorldRailPoint).
            m.x = 0.75f + static_cast<float>(atlas->number((base + "x").c_str(), 0.0));
            m.y = 0.5773503f + 0.8660254f * static_cast<float>(atlas->number((base + "y").c_str(), 0.0));
            m.span = static_cast<float>(atlas->number((base + "span").c_str(), 4.0));
            w.landmarks_.push_back(std::move(m));
        }
    }

    void settlementsAndRoads() {
        // Factions that live in settlements: the humanlike ones.
        struct Slot {
            std::string name;
            float weight = 1.0f;
            int home = 0;
            bool people = true;  // false for the sleepers in sealed pods: they have nobody to live in a town
        };
        std::vector<Slot> slots;
        for (const DefId id : defs.idsOfKind("Factions")) {
            const Def& f = defs.get(id);
            if (w.generator_ == World::kNoiseGenerator || w.generator_ == World::kFirstCastPlanet) {  // a world from before the wider cast: who lived there then
                if (f.has("firstCastWeight")) {
                    slots.push_back(Slot{f.defName(), static_cast<float>(f.number("firstCastWeight", 1.0)), 0});
                }
            } else if (f.flag("humanlike", true) && f.flag("settlements", true)) {  // the Vigil has none (docs/design/story.md)
                slots.push_back(Slot{f.defName(), f.flag("permanentEnemy") ? num("settlements.permanentEnemyWeight", 0.5f)
                                                                              : static_cast<float>(f.number("settlementWeight", 1.0)), 0, f.count("pawnKinds") > 0});
            }
        }
        const int minTemp = static_cast<int>(num("settlements.minTemperature", -10));
        std::vector<int> candidates;
        for (int i = 0; i < w.tileCount(); ++i) {
            const WorldTile& t = w.tiles_[static_cast<size_t>(i)];
            if (!t.water && t.hilliness != Hilliness::Impassable && t.temperature > static_cast<float>(minTemp)) {
                candidates.push_back(i);
            }
        }
        if (slots.empty() || candidates.empty()) {
            return;
        }
        Rng rng(w.seed_, 11);
        for (size_t i = candidates.size(); i > 1; --i) {  // Fisher-Yates
            std::swap(candidates[i - 1], candidates[rng.below(static_cast<uint32_t>(i))]);
        }
        if (planet) {
            // People settle by water, on level ground, where it is neither frozen nor parched; the shuffle breaks ties.
            std::vector<std::pair<float, int>> ranked;
            for (const int c : candidates) {
                ranked.push_back({-(livable(c) + num("settlements.chance", 1.0f) * rng.unit()), c});
            }
            std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (size_t i = 0; i < ranked.size(); ++i) {
                candidates[i] = ranked[i].second;
            }
        }
        for (Slot& s : slots) {
            s.home = candidates[rng.below(static_cast<uint32_t>(candidates.size()))];
        }
        const int want = static_cast<int>(static_cast<float>(w.landTileCount()) * num("settlements.per100Land", 3) / 100.0f + 0.5f);
        const int spacing = static_cast<int>(num("settlements.minSpacing", 3));
        std::set<std::string> used;
        // The home world's own towns stand where the def puts them; the rest find their places round them.
        for (size_t i = 0; i < cfg.count("towns"); ++i) {
            const std::string base = "towns." + std::to_string(i) + ".";
            WorldSettlement s;
            s.tile = w.index(static_cast<int>(cfg.integer((base + "x").c_str(), 0)), static_cast<int>(cfg.integer((base + "y").c_str(), 0)));
            s.faction = cfg.text((base + "faction").c_str());
            s.name = cfg.text((base + "name").c_str());
            if (!w.canVisit(s.tile) || w.tiles_[static_cast<size_t>(s.tile)].settlement != kNoSettlement || !used.insert(s.name).second) {
                continue;
            }
            if (cfg.flag((base + "city").c_str())) {
                w.cityTile_ = s.tile;
            }
            w.tiles_[static_cast<size_t>(s.tile)].settlement = static_cast<int32_t>(w.settlements_.size());
            w.settlements_.push_back(s);
        }
        const int homeRoom = static_cast<int>(num("settlements.homeRoom", 0));  // tiles round the start left to the def's own towns
        for (const int c : candidates) {
            if (static_cast<int>(w.settlements_.size()) >= want) {
                break;
            }
            bool near = w.homeTile_ >= 0 && distance(w.homeTile_, c) < homeRoom;
            for (const WorldSettlement& s : w.settlements_) {
                if (distance(s.tile, c) < spacing) {
                    near = true;
                    break;
                }
            }
            if (near) {
                continue;
            }
            size_t best = 0;
            float bestScore = 1e30f;
            for (size_t k = 0; k < slots.size(); ++k) {
                const float score = static_cast<float>(distance(c, slots[k].home) + 1) * (0.6f + 0.8f * rng.unit()) / slots[k].weight;
                if (slots[k].people && score < bestScore) {
                    bestScore = score;
                    best = k;
                }
            }
            WorldSettlement s;
            s.tile = c;
            s.faction = slots[best].name;
            do {
                s.name = std::string(kWorldSyllablesA[rng.below(25)]) + kWorldSyllablesB[rng.below(10)];
            } while (!used.insert(s.name).second);
            w.tiles_[static_cast<size_t>(c)].settlement = static_cast<int32_t>(w.settlements_.size());
            w.settlements_.push_back(s);
        }
        const bool wideCast = w.generator_ != World::kNoiseGenerator && w.generator_ != World::kFirstCastPlanet;
        if (wideCast) {
            ownPlaces("homes", candidates, used);
        }
        roads();
        if (wideCast) {
            ownPlaces("hideouts", candidates, used);
        }
    }

    // Peoples with places of their own, by name (`homes` or `hideouts` of a faction), a few tiles from everybody else's town
    // and `apart` from each other. `homes`: a race's towns, in its `biomes` where there is room, the first (its one full town)
    // within `reach` tiles of the start if it can be; roads lead there. `hideouts`: far from the start and off every road. By the
    // seed's own hash, so that nobody else's town moves for them.
    void ownPlaces(const std::string& what, const std::vector<int>& candidates, std::set<std::string>& used) {
        for (const DefId id : defs.idsOfKind("Factions")) {
            const Def& f = defs.get(id);
            const auto at = [&what](const char* field) { return what + "." + field; };
            const size_t names = f.count(at("names").c_str());
            if (names == 0) {
                continue;
            }
            uint64_t hide = w.seed_ ^ 0x68696465ULL;
            for (const char c : f.defName()) {
                hide = splitMix64(hide ^ static_cast<uint64_t>(static_cast<unsigned char>(c)));
            }
            const int least = static_cast<int>(f.numberAt(at("count").c_str(), 0, 3.0)), most = static_cast<int>(f.numberAt(at("count").c_str(), 1, 3.0));
            const int count = least + static_cast<int>(splitMix64(hide) % static_cast<uint64_t>(std::max(1, most - least + 1)));
            const int room = static_cast<int>(f.number(at("homeRoom").c_str(), 9.0)), apart = static_cast<int>(f.number(at("apart").c_str(), 7.0));
            const int reach = static_cast<int>(f.number(at("reach").c_str(), 0.0));
            const auto liked = [&](int c) {
                const WorldTile& t = w.tiles_[static_cast<size_t>(c)];
                const std::string biome = t.biome != kNoBiome ? w.biomes_[static_cast<size_t>(t.biome)] : std::string();
                for (size_t i = 0; i < f.count(at("biomes").c_str()); ++i) {
                    if (f.textAt(at("biomes").c_str(), i) == biome) {
                        return true;
                    }
                }
                return false;
            };
            struct Place {
                int rank;  // 0: the right country
                uint64_t roll;
                int tile;
            };
            std::vector<Place> order;
            for (const int c : candidates) {
                const WorldTile& t = w.tiles_[static_cast<size_t>(c)];
                if (t.road == RoadKind::None && t.settlement == kNoSettlement && t.hilliness < Hilliness::Mountainous && (w.homeTile_ < 0 || distance(w.homeTile_, c) >= room)) {
                    order.push_back({f.count(at("biomes").c_str()) == 0 || liked(c) ? 0 : 1, splitMix64(hide ^ (static_cast<uint64_t>(c) << 16)), c});
                }
            }
            std::sort(order.begin(), order.end(), [](const Place& a, const Place& b) {
                return a.rank != b.rank ? a.rank < b.rank : a.roll != b.roll ? a.roll < b.roll : a.tile < b.tile;
            });
            std::vector<int> own;
            const auto settle = [&](int c) {
                const bool near = std::any_of(w.settlements_.begin(), w.settlements_.end(), [&](const WorldSettlement& s) { return distance(s.tile, c) < 3; }) ||
                                  std::any_of(own.begin(), own.end(), [&](int o) { return distance(o, c) < apart; });
                WorldSettlement s;
                s.tile = c;
                s.faction = f.defName();
                s.name = f.textAt(at("names").c_str(), own.size() % names);
                if (near || !used.insert(s.name).second) {
                    return;
                }
                own.push_back(c);
                w.tiles_[static_cast<size_t>(c)].settlement = static_cast<int32_t>(w.settlements_.size());
                w.settlements_.push_back(s);
            };
            for (const Place& p : order) {
                if (own.empty() && count > 0 && reach > 0 && w.homeTile_ >= 0 && distance(w.homeTile_, p.tile) <= reach) {
                    settle(p.tile);
                }
            }
            for (const Place& p : order) {
                if (static_cast<int>(own.size()) < count) {
                    settle(p.tile);
                }
            }
        }
    }

    void roads() {
        const int n = w.tileCount();
        const int limit = static_cast<int>(num("settlements.roadCostLimit", 400));
        const int perSettlement = static_cast<int>(num("settlements.roadsPerSettlement", 2));
        std::map<std::pair<int, int>, int> uses;
        std::set<std::pair<int, int>> linked;
        std::vector<int> dist(static_cast<size_t>(n));
        std::vector<int> parent(static_cast<size_t>(n));
        const auto hangs = [&](const WorldSettlement& s) {  // a town in the air: no road leads there (docs/design/sky-towns.md)
            const Def* f = defs.find("Factions", s.faction);
            return f != nullptr && f->flag("homes.air");
        };
        std::set<int> under;  // nor past the foot of its rock
        for (const WorldSettlement& s : w.settlements_) {
            if (hangs(s)) under.insert(s.tile);
        }
        for (size_t si = 0; si < w.settlements_.size(); ++si) {
            if (hangs(w.settlements_[si])) continue;
            std::fill(dist.begin(), dist.end(), INT32_MAX);
            std::fill(parent.begin(), parent.end(), -1);
            using Node = std::pair<int, int>;  // cost, tile
            std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
            const int start = w.settlements_[si].tile;
            dist[static_cast<size_t>(start)] = 0;
            open.push({0, start});
            while (!open.empty()) {
                const auto [cost, at] = open.top();
                open.pop();
                if (cost > dist[static_cast<size_t>(at)] || cost > limit) {
                    continue;
                }
                for (int k = 0; k < (planet ? 6 : 8); ++k) {
                    const int d = planet ? planetHexDir(w.tileY(at) & 1, k) : k;  // across a hexagon's side, as the map draws it
                    const int to = w.neighbour(at, d);
                    if (to < 0) {
                        continue;
                    }
                    const int step = worldRoadStepCost(w.tiles_[static_cast<size_t>(to)]);
                    if (step < 0 || to == w.homeTile_ || under.count(to) != 0) {  // no road over the home world's start: it is wild land
                        continue;
                    }
                    const int total = cost + ((d % 2 == 1 && !planet) ? step * 14 / 10 : step);
                    if (total < dist[static_cast<size_t>(to)]) {
                        dist[static_cast<size_t>(to)] = total;
                        parent[static_cast<size_t>(to)] = at;
                        open.push({total, to});
                    }
                }
            }
            std::vector<std::pair<int, size_t>> reached;  // cost, settlement
            for (size_t sj = 0; sj < w.settlements_.size(); ++sj) {
                const int c = dist[static_cast<size_t>(w.settlements_[sj].tile)];
                if (sj != si && c != INT32_MAX && c <= limit && !hangs(w.settlements_[sj])) {
                    reached.push_back({c, sj});
                }
            }
            std::sort(reached.begin(), reached.end());
            for (size_t k = 0; k < reached.size() && static_cast<int>(k) < perSettlement; ++k) {
                const size_t sj = reached[k].second;
                if (!linked.insert({static_cast<int>(std::min(si, sj)), static_cast<int>(std::max(si, sj))}).second) {
                    continue;
                }
                for (int at = w.settlements_[sj].tile; parent[static_cast<size_t>(at)] >= 0; at = parent[static_cast<size_t>(at)]) {
                    const int p = parent[static_cast<size_t>(at)];
                    ++uses[{std::min(at, p), std::max(at, p)}];
                }
            }
        }
        const int stoneUses = static_cast<int>(num("settlements.roadStoneUses", 2));
        const int asphaltUses = static_cast<int>(num("settlements.roadAsphaltUses", 4));
        for (const auto& [edge, count] : uses) {
            WorldRoad r;
            r.tileA = edge.first;
            r.tileB = edge.second;
            r.kind = count >= asphaltUses ? RoadKind::Asphalt : (count >= stoneUses ? RoadKind::Stone : RoadKind::Dirt);
            w.roads_.push_back(r);
            for (const int t : {r.tileA, r.tileB}) {
                WorldTile& tile = w.tiles_[static_cast<size_t>(t)];
                if (static_cast<uint8_t>(r.kind) > static_cast<uint8_t>(tile.road)) {
                    tile.road = r.kind;
                }
            }
        }
    }

    std::vector<float> elev01_;
};

World World::generate(const DefDatabase& defs, uint64_t seed, int width, int height, int generator) {
    World w;
    const bool planet = generator != kNoiseGenerator;
    const bool home = generator == kHomeGenerator || generator == kFirstHomeGenerator;
    const Def* cfg = defs.find("WorldGen", home ? "Homeworld" : planet ? "Planet" : "Default");
    if (cfg == nullptr) {
        return w;
    }
    w.generator_ = home || generator == kFirstCastPlanet || generator == kNoiseGenerator ? generator : kPlanetGenerator;
    // The home world is one world: its places are named by tile, so neither its seed nor its size can differ.
    w.seed_ = home ? static_cast<uint64_t>(cfg->integer("seed", 1)) : seed;
    w.width_ = width > 0 && !home ? width : static_cast<int>(cfg->integer("width", 120));
    w.height_ = height > 0 && !home ? height : static_cast<int>(cfg->integer("height", 60));
    if (home) {
        // The atlas has a start of its own; the first home world (kFirstHomeGenerator) keeps the one it was made with.
        const Def* atlas = generator == kHomeGenerator ? defs.find("WorldGen", "HomeAtlas") : nullptr;
        const Def* from = atlas != nullptr && atlas->count("start") == 2 ? atlas : cfg;
        if (from->count("start") == 2) {
            w.homeTile_ = w.index(static_cast<int>(from->numberAt("start", 0, 0)), static_cast<int>(from->numberAt("start", 1, 0)));
        }
    }
    w.maxStartHilliness_ = static_cast<int>(worldHillinessFromName(cfg->text("startTile.maxHilliness"), Hilliness::Mountainous));
    WorldBuilder builder(w, defs, *cfg);
    builder.planet = planet;
    builder.run();
    if (planet) {
        layWorldRoutes(w, defs, *cfg);
    }
    return w;
}

int World::neighbour(int index, int dir) const {
    const int y = tileY(index) + kNeighbourDy[dir];
    if (y < 0 || y >= height_) {
        return -1;
    }
    const int x = ((tileX(index) + kNeighbourDx[dir]) % width_ + width_) % width_;
    return this->index(x, y);
}

const std::string& World::biomeName(const WorldTile& t) const {
    static const std::string kNone;
    return t.biome < biomes_.size() ? biomes_[t.biome] : kNone;
}

int World::hexNeighbour(int index, int side) const {
    const int x = tileX(index);
    const int y = tileY(index);
    const int odd = y & 1;
    int nx = x;
    int ny = y;
    switch (side) {
        case 0: nx = x + 1; break;
        case 1: nx = x + odd; ny = y + 1; break;
        case 2: nx = x - 1 + odd; ny = y + 1; break;
        case 3: nx = x - 1; break;
        case 4: nx = x - 1 + odd; ny = y - 1; break;
        default: nx = x + odd; ny = y - 1; break;
    }
    if (ny < 0 || ny >= height_) {
        return -1;
    }
    return this->index(((nx % width_) + width_) % width_, ny);
}

int World::landTileCount() const {
    int n = 0;
    for (const WorldTile& t : tiles_) {
        n += t.water ? 0 : 1;
    }
    return n;
}

bool World::canStartAt(int index) const {
    if (index < 0 || index >= tileCount()) {
        return false;
    }
    const WorldTile& t = tiles_[static_cast<size_t>(index)];
    if (t.water || t.biome == kNoBiome || static_cast<int>(t.hilliness) > maxStartHilliness_ ||
        t.hilliness == Hilliness::Impassable || t.settlement != kNoSettlement) {
        return false;
    }
    return nearSettlement(index) < 0;
}

int World::nearSettlement(int index) const {
    for (int side = 0; side < 6; ++side) {
        const int n = hexNeighbour(index, side);
        if (n >= 0 && tiles_[static_cast<size_t>(n)].settlement != kNoSettlement) {
            return static_cast<int>(tiles_[static_cast<size_t>(n)].settlement);
        }
    }
    return -1;
}

bool World::chooseStartTile(int index) {
    if (!canStartAt(index)) {
        return false;
    }
    startTile_ = index;
    return true;
}

bool World::canVisit(int index) const {
    if (index < 0 || index >= tileCount()) {
        return false;
    }
    const WorldTile& t = tiles_[static_cast<size_t>(index)];
    return !t.water && t.biome != kNoBiome && t.hilliness != Hilliness::Impassable;
}

bool World::addSettlement(int tile, const std::string& faction, const std::string& name) {
    if (!canVisit(tile) || tiles_[static_cast<size_t>(tile)].settlement != kNoSettlement) {
        return false;
    }
    WorldSettlement s;
    s.tile = tile;
    s.faction = faction;
    s.name = name;
    tiles_[static_cast<size_t>(tile)].settlement = static_cast<int32_t>(settlements_.size());
    settlements_.push_back(std::move(s));
    return true;
}

bool World::chooseVisitTile(int index) {
    if (!canVisit(index)) {
        return false;
    }
    startTile_ = index;
    return true;
}

bool World::boardTile(int index) {
    if (index < 0 || index >= tileCount() || !tiles_[static_cast<size_t>(index)].water) {
        return false;
    }
    startTile_ = index;
    return true;
}

int World::suggestStartTile(const StartCriteria& c) const {
    std::vector<int> matches;
    for (int i = 0; i < tileCount(); ++i) {
        const WorldTile& t = tiles_[static_cast<size_t>(i)];
        if (!canStartAt(i) || t.temperature < c.minTemperature || t.temperature > c.maxTemperature ||
            (c.needRiver && t.river == RiverSize::None) || (c.needRoad && t.road == RoadKind::None) ||
            (!c.biome.empty() && biomeName(t) != c.biome)) {
            continue;
        }
        matches.push_back(i);
    }
    if (matches.empty()) {
        return -1;
    }
    // Not on an islet with nobody to walk to, unless there is nothing else.
    const auto company = [this](int from) {
        std::vector<uint8_t> seen(tiles_.size(), 0);
        std::vector<int> open{from};
        seen[static_cast<size_t>(from)] = 1;
        for (size_t k = 0; k < open.size(); ++k) {
            if (tiles_[static_cast<size_t>(open[k])].settlement != kNoSettlement) return true;
            for (int d = 0; d < 8; ++d) {  // as a caravan walks
                const int to = neighbour(open[k], d);
                if (to < 0 || seen[static_cast<size_t>(to)] != 0 || !canVisit(to)) continue;
                seen[static_cast<size_t>(to)] = 1;
                open.push_back(to);
            }
        }
        return false;
    };
    Rng rng(c.seed, 12);
    const int first = matches[rng.below(static_cast<uint32_t>(matches.size()))];
    int pick = first;
    for (int tries = 0; tries < 40 && !company(pick); ++tries) pick = matches[rng.below(static_cast<uint32_t>(matches.size()))];
    return company(pick) ? pick : first;
}

WorldSite World::siteFor(int index) const {
    WorldSite s;
    const WorldTile& t = tiles_[static_cast<size_t>(index)];
    s.tile = index;
    s.biome = biomeName(t);
    s.hilliness = t.hilliness;
    s.river = t.river;
    s.road = t.road;
    for (const WorldRoad& r : roads_) {
        if (r.tileA != index && r.tileB != index) {
            continue;
        }
        const int other = r.tileA == index ? r.tileB : r.tileA;
        for (int dir = 0; dir < 8; ++dir) {
            if (neighbour(index, dir) == other && r.kind > s.roadEdges[static_cast<size_t>(dir)]) {
                s.roadEdges[static_cast<size_t>(dir)] = r.kind;
            }
        }
    }
    for (int dir = 0; dir < 8; ++dir) {
        const int other = neighbour(index, dir);
        s.waterEdges[static_cast<size_t>(dir)] = other >= 0 && tiles_[static_cast<size_t>(other)].water;
    }
    s.temperature = t.temperature;
    s.rainfall = t.rainfall;
    s.elevation = t.elevation;
    s.port = index == portTile();
    s.planet = generator_ != kNoiseGenerator;
    s.home = index == homeTile_ && homeTile_ >= 0;
    if (s.planet && t.river != RiverSize::None) {
        for (int dir = 0; dir < 8; ++dir) {
            const int other = neighbour(index, dir);
            if (other < 0) {
                continue;
            }
            const WorldTile& o = tiles_[static_cast<size_t>(other)];
            const size_t d = static_cast<size_t>(dir);
            if (dir == t.riverFlowsTo) {
                s.riverEdges[d] = t.river;
                s.riverFlowsTo = t.riverFlowsTo;
            } else if (o.riverFlowsTo == (dir + 4) % 8) {
                // In from a tile whose water comes this way: its river, or the lake this river spills from.
                s.riverEdges[d] = o.water ? t.river : o.river;
            }
            if (s.riverEdges[d] != RiverSize::None) {
                // The same place on the shared side for both tiles: along a straight side somewhere in its middle half,
                // for a slanting neighbour near that corner of the north or south side.
                const uint64_t lo = static_cast<uint64_t>(std::min(index, other));
                const uint64_t hi = static_cast<uint64_t>(std::max(index, other));
                const float r = static_cast<float>(splitMix64(seed_ ^ splitMix64(lo * 0x9E3779B1ULL + hi)) >> 40) * (1.0f / 16777216.0f);
                const float corner = 0.10f + 0.12f * r;
                s.riverCross[d] = dir % 2 == 0 ? 0.27f + 0.46f * r : (kNeighbourDx[dir] > 0 ? 1.0f - corner : corner);
            }
        }
    }
    if (s.planet) {
        worldRouteSides(*this, index, s);
    }
    s.mapSeed = splitMix64(seed_ ^ (static_cast<uint64_t>(index) + 1) * 0x9E3779B97F4A7C15ULL);
    return s;
}

uint64_t World::hash() const {
    StateHasher h;
    h.add(seed_);
    h.add(width_);
    h.add(height_);
    for (const WorldTile& t : tiles_) {
        h.add(static_cast<int>(t.elevation));
        h.add(t.temperature);
        h.add(t.rainfall);
        h.add(static_cast<int>(t.biome));
        h.add(static_cast<int>(t.hilliness));
        h.add(static_cast<int>(t.river));
        h.add(static_cast<int>(t.riverFlowsTo));
        h.add(static_cast<int>(t.road));
        h.add(t.water);
        h.add(static_cast<int>(t.settlement));
    }
    for (const WorldSettlement& s : settlements_) {
        h.add(s.tile);
        h.add(s.faction.data(), s.faction.size());
        h.add(s.name.data(), s.name.size());
    }
    for (const WorldRoad& r : roads_) {
        h.add(r.tileA);
        h.add(r.tileB);
        h.add(static_cast<int>(r.kind));
    }
    for (const WorldRail& r : rails_) {
        h.add(r.tileA);
        h.add(r.tileB);
    }
    for (const WorldRailStop& r : railStops_) {
        h.add(r.tile);
        h.add(r.port);
    }
    if (generator_ == kHomeGenerator) {  // (older worlds keep the hash their saves have)
        for (const WorldSettlement& s : settlements_) {
            h.add(static_cast<int>(s.kind));
        }
        for (const auto& [what, tile] : reserved_) {
            h.add(tile);
        }
    }
    return h.value();
}

}  // namespace colony
