// The planet from physical causes (docs/design/world-map.md): plates that push up mountain chains, island arcs
// and rifts, running water that wears valleys and collects into rivers, wind that carries rain off the sea and
// drops it on the windward slopes. Only + - * / and sqrt on floats, so every platform makes the same planet.
#include "Planet.h"

#include "ColonySim/Hash.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <string>
#include <utility>

namespace colony {

namespace {

constexpr float kPlanetRowStep = 0.8660254f;  // the rows of the hexagon map lie this far apart, in tile widths

float planetClamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// 0 below lo, 1 above hi, smooth between.
float planetSmooth(float lo, float hi, float v) {
    const float t = planetClamp((v - lo) / (hi - lo), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// A hill of height 1 at d = 0 that falls smoothly to 0 at |d| = width.
float planetBump(float d, float width) {
    const float q = d / width;
    const float k = 1.0f - q * q;
    return k <= 0.0f ? 0.0f : k * k;
}

float planetLattice(uint64_t seed, int ix, int iy) {
    const uint64_t h = splitMix64(seed ^ splitMix64(static_cast<uint64_t>(static_cast<int64_t>(ix)) * 0x9E3779B1ULL +
                                                    static_cast<uint64_t>(static_cast<int64_t>(iy)) * 0x85EBCA6BULL));
    return static_cast<float>(h >> 40) * (1.0f / 16777216.0f);
}

// Value noise 0..1 over the planet; x runs 0..1 round it (and wraps), y is in the same measure, so the
// noise is as wide as it is high. `cells` across the way round.
float planetNoise(uint64_t seed, float x, float y, int cells) {
    const float fx = x * static_cast<float>(cells);
    const float fy = y * static_cast<float>(cells);
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    float tx = fx - static_cast<float>(x0);
    float ty = fy - static_cast<float>(y0);
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    const int xa = ((x0 % cells) + cells) % cells;
    const int xb = (xa + 1) % cells;
    const float a = planetLattice(seed, xa, y0) * (1.0f - tx) + planetLattice(seed, xb, y0) * tx;
    const float b = planetLattice(seed, xa, y0 + 1) * (1.0f - tx) + planetLattice(seed, xb, y0 + 1) * tx;
    return a * (1.0f - ty) + b * ty;
}

float planetFbm(uint64_t seed, float x, float y, int cells, int octaves, float gain = 0.5f) {
    float sum = 0.0f;
    float amp = 1.0f;
    float total = 0.0f;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * planetNoise(splitMix64(seed + static_cast<uint64_t>(o)), x, y, cells);
        total += amp;
        amp *= gain;
        cells *= 2;
    }
    return sum / total;
}

float planetQuantile(std::vector<float> values, float q) {
    if (values.empty()) {
        return 0.0f;
    }
    const size_t k = std::min(values.size() - 1, static_cast<size_t>(q * static_cast<float>(values.size())));
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(k), values.end());
    return values[k];
}

struct PlanetPlate {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;  // drift, -1..1
    float vy = 0.0f;
    bool land = false;  // carries a continent
};

struct PlanetBuilder {
    const Def& cfg;
    uint64_t seed;
    int W;
    int H;
    std::vector<WorldTile>& tiles;
    std::vector<float>& swamp;

    std::vector<PlanetPlate> plates;
    std::vector<float> ground;    // the land before metres: 0 about the middle
    std::vector<float> chain;     // 0..1 and over: how much of a mountain chain stands here
    std::vector<float> metres;    // land height, over 0
    std::vector<int> down;        // where a tile's water goes, -1 for the sea
    std::vector<uint8_t> downDir;
    std::vector<float> flow;
    std::vector<int> order;       // land tiles and lakes from the sea up

    float num(const char* path, float fallback) const { return static_cast<float>(cfg.number(path, fallback)); }
    uint64_t salt(uint64_t k) const { return splitMix64(seed ^ (k * 0x1000193ULL)); }
    size_t at(int x, int y) const { return static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x); }
    int tileCount() const { return W * H; }

    // A tile's middle on the map the player sees, as a share of the way round the planet.
    float px(int x, int y) const { return (static_cast<float>(x) + 0.5f + ((y & 1) != 0 ? 0.5f : 0.0f)) / static_cast<float>(W); }
    float py(int y) const { return (static_cast<float>(y) + 0.5f) * kPlanetRowStep / static_cast<float>(W); }
    float latitude(int y) const { return (static_cast<float>(y) + 0.5f) / static_cast<float>(H) * 2.0f - 1.0f; }
    float tropicLatitude(int y) const {
        const float extra = num("tropicsExtraTiles", 0.0f) * 2.0f / static_cast<float>(H);
        return std::max(0.0f, std::fabs(latitude(y)) - extra);
    }
    static float wrap(float dx) { return dx > 0.5f ? dx - 1.0f : (dx < -0.5f ? dx + 1.0f : dx); }

    int across(int i, int side, int* dirOut = nullptr) const {
        const int x = i % W;
        const int y = i / W;
        const int dir = planetHexDir(y & 1, side);
        const int ny = y + World::kNeighbourDy[dir];
        if (dirOut != nullptr) {
            *dirOut = dir;
        }
        if (ny < 0 || ny >= H) {
            return -1;
        }
        return static_cast<int>(at(((x + World::kNeighbourDx[dir]) % W + W) % W, ny));
    }

    void run() {
        const size_t n = static_cast<size_t>(tileCount());
        ground.assign(n, 0.0f);
        chain.assign(n, 0.0f);
        metres.assign(n, 0.0f);
        down.assign(n, -1);
        downDir.assign(n, kNoDirection);
        flow.assign(n, 0.0f);
        swamp.assign(n, 0.0f);
        makePlates();
        raiseLand();
        fillSea();
        drawnValleys();
        wearDown();
        settleWater();
        temperature();
        rainfall();
        rivers();
        hilliness();
        swampiness();
    }

    // ---- Plates ------------------------------------------------------------------------------------------------

    void makePlates() {
        Rng rng(salt(21), 21);
        const int count = std::max(2, static_cast<int>(num("plates.count", 15)));
        const float tall = static_cast<float>(H) * kPlanetRowStep / static_cast<float>(W);
        for (int k = 0; k < count; ++k) {
            // The candidate furthest from the plates so far: plates of like size.
            PlanetPlate best;
            float bestD = -1.0f;
            for (int c = 0; c < 8; ++c) {
                PlanetPlate p;
                p.x = rng.unit();
                p.y = rng.unit() * tall;
                float near = 1e9f;
                for (const PlanetPlate& q : plates) {
                    const float dx = wrap(p.x - q.x);
                    const float dy = p.y - q.y;
                    near = std::min(near, dx * dx + dy * dy);
                }
                if (near > bestD) {
                    bestD = near;
                    best = p;
                }
            }
            float len = 0.0f;
            do {
                best.vx = rng.unit() * 2.0f - 1.0f;
                best.vy = rng.unit() * 2.0f - 1.0f;
                len = best.vx * best.vx + best.vy * best.vy;
            } while (len > 1.0f || len < 0.1f);
            plates.push_back(best);
        }
        // Continents: a share of the plates, the ones nearest the equator a little sooner.
        std::vector<std::pair<float, size_t>> rank;
        for (size_t k = 0; k < plates.size(); ++k) {
            const float lat = std::fabs(plates[k].y / tall * 2.0f - 1.0f);
            rank.push_back({rng.unit() + lat * num("plates.landNearEquator", 0.5f), k});
        }
        std::sort(rank.begin(), rank.end());
        const size_t land = static_cast<size_t>(num("plates.landShare", 0.5f) * static_cast<float>(count) + 0.5f);
        for (size_t k = 0; k < rank.size() && k < land; ++k) {
            plates[rank[k].second].land = true;
        }
    }

    // ---- The home world's own land (docs/design/start-location.md) -----------------------------------------------

    struct Blob {  // a piece of continent (lift over 0) or of sea (under 0): an ellipse, in shares of the way round
        float x = 0.0f, y = 0.0f, rx = 1.0f, ry = 1.0f, c = 1.0f, s = 0.0f, lift = 0.0f;
    };
    struct Range {  // a mountain chain along a line of points
        std::vector<std::pair<float, float>> line;
        float width = 0.0f, height = 0.0f;
    };

    float item(const char* list, size_t i, const char* field, float fallback) const {
        return num((std::string(list) + "." + std::to_string(i) + "." + field).c_str(), fallback);
    }

    // The continent, inner seas and ranges as the def draws them (in tiles: columns and rows), with coasts and crests
    // roughened by noise. The rest of the planet's maths (sea, rivers, wind, rain, hills) then runs over it as always.
    void raiseDrawnLand() {
        const float tile = 1.0f / static_cast<float>(W);
        std::vector<Blob> blobs;
        for (size_t i = 0; i < cfg.count("lands"); ++i) {
            Blob b;
            b.x = (item("lands", i, "x", 0) + 0.5f) * tile;
            b.y = (item("lands", i, "y", 0) + 0.5f) * kPlanetRowStep * tile;
            b.rx = item("lands", i, "rx", 1) * tile;
            b.ry = item("lands", i, "ry", 1) * kPlanetRowStep * tile;
            // The slant as a slope (run over rise), so no angle functions are needed.
            const float slope = item("lands", i, "slope", 0);
            b.c = 1.0f / std::sqrt(1.0f + slope * slope);
            b.s = slope * b.c;
            b.lift = item("lands", i, "lift", 0.3f);
            blobs.push_back(b);
        }
        std::vector<Range> ranges;
        for (size_t i = 0; i < cfg.count("ranges"); ++i) {
            const std::string line = "ranges." + std::to_string(i) + ".line";
            Range r;
            r.width = item("ranges", i, "width", 2.2f) * tile;
            r.height = item("ranges", i, "height", 1.0f);
            for (size_t k = 0; k + 1 < cfg.count(line.c_str()); k += 2) {
                r.line.push_back({(static_cast<float>(cfg.numberAt(line.c_str(), k, 0)) + 0.5f) * tile,
                                  (static_cast<float>(cfg.numberAt(line.c_str(), k + 1, 0)) + 0.5f) * kPlanetRowStep * tile});
            }
            ranges.push_back(std::move(r));
        }
        const float coast = num("coast.wander", 0.05f);
        const float noiseLift = num("elevation.noiseLift", 1.0f);
        const float floor = num("coast.seaFloor", -0.3f);
        const int cells = static_cast<int>(num("elevation.baseNoiseCells", 5));
        const int oct = static_cast<int>(num("elevation.octaves", 5));
        const float gain = num("elevation.noiseGain", 0.5f);
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t i = at(x, y);
                const float x0 = px(x, y);
                const float y0 = py(y);
                const float wx = x0 + (planetFbm(salt(22), x0, y0, 14, 5, 0.6f) - 0.5f) * coast;
                const float wy = y0 + (planetFbm(salt(23), x0, y0, 14, 5, 0.6f) - 0.5f) * coast;
                float land = floor;
                for (const Blob& b : blobs) {
                    const float dx = wrap(wx - b.x);
                    const float dy = wy - b.y;
                    const float u = (dx * b.c + dy * b.s) / b.rx;
                    const float v = (dy * b.c - dx * b.s) / b.ry;
                    const float in = planetSmooth(1.35f, 0.65f, std::sqrt(u * u + v * v));  // half way at the ellipse
                    if (b.lift > 0.0f) {
                        land = std::max(land, floor + (b.lift - floor) * in);
                    } else {
                        land += (b.lift - land) * in * (land > b.lift ? 1.0f : 0.0f);  // the seas come after the lands they cut
                    }
                }
                float up = 0.0f;
                for (const Range& r : ranges) {
                    float near = 1e9f;
                    for (size_t k = 0; k + 1 < r.line.size(); ++k) {
                        const float ax = r.line[k].first;
                        const float ay = r.line[k].second;
                        const float lx = wrap(r.line[k + 1].first - ax);
                        const float ly = r.line[k + 1].second - ay;
                        const float qx = wrap(x0 + (wx - x0) * 0.4f - ax);
                        const float qy = y0 + (wy - y0) * 0.4f - ay;
                        const float t = planetClamp((qx * lx + qy * ly) / std::max(1e-9f, lx * lx + ly * ly), 0.0f, 1.0f);
                        const float ex = qx - lx * t;
                        const float ey = qy - ly * t;
                        near = std::min(near, std::sqrt(ex * ex + ey * ey));
                    }
                    up = std::max(up, r.height * planetBump(near, r.width));
                }
                const float along = 0.7f + 0.6f * planetFbm(salt(24), x0, y0, 14, 3);
                const float old = 1.0f - std::fabs(planetFbm(salt(26), x0, y0, 5, 3) - 0.5f) * 2.0f;
                up = std::max(up, num("mountains.oldRanges", 0.4f) * planetSmooth(0.90f, 0.985f, old));
                up *= along;
                const float noise = (planetFbm(salt(1), x0, y0, cells, oct, gain) - 0.5f) * noiseLift;
                ground[i] = land + noise + 0.22f * up;
                chain[i] = up;
            }
        }
        hotSpots(1.0f / 120.0f);
    }

    void raiseLand() {
        if (cfg.count("lands") > 0) {
            raiseDrawnLand();
            return;
        }
        const float tile = 1.0f / 120.0f;  // widths are in tiles of the usual planet, whatever this one's size
        const float landLift = num("plates.landLift", 0.2f);
        const float noiseLift = num("elevation.noiseLift", 1.0f);
        const int cells = static_cast<int>(num("elevation.baseNoiseCells", 5));
        const int oct = static_cast<int>(num("elevation.octaves", 5));
        const float gain = num("elevation.noiseGain", 0.5f);
        const float chainWidth = num("mountains.widthTiles", 2.6f) * tile;
        const float plateauWidth = num("mountains.plateauTiles", 6.0f) * tile;
        const float arcLift = num("islands.arcLift", 0.5f);
        for (int y = 0; y < H; ++y) {
            const float lat = latitude(y);
            for (int x = 0; x < W; ++x) {
                const size_t i = at(x, y);
                const float x0 = px(x, y);
                const float y0 = py(y);
                // Plate edges wander: the point is looked up a little aside.
                const float wx = x0 + (planetFbm(salt(22), x0, y0, 7, 5, 0.6f) - 0.5f) * 0.24f;
                const float wy = y0 + (planetFbm(salt(23), x0, y0, 7, 5, 0.6f) - 0.5f) * 0.24f;
                size_t home = 0;
                float homeD = 1e9f;
                for (size_t k = 0; k < plates.size(); ++k) {
                    const float dx = wrap(wx - plates[k].x);
                    const float dy = wy - plates[k].y;
                    const float d = dx * dx + dy * dy;
                    if (d < homeD) {
                        homeD = d;
                        home = k;
                    }
                }
                const PlanetPlate& p = plates[home];
                const float hx = wrap(wx - p.x);
                const float hy = wy - p.y;
                // How the chain's height runs along it: peaks and saddles, so ranges have passes.
                const float along = 0.55f + 0.9f * planetFbm(salt(24), x0, y0, 14, 3);
                float base = p.land ? landLift : -landLift;
                float up = 0.0f;     // chains
                float gentle = 0.0f; // plateaus, rifts, trenches
                float nearest = 1e9f;
                float nearestLift = 0.0f;
                for (size_t k = 0; k < plates.size(); ++k) {
                    if (k == home) {
                        continue;
                    }
                    const PlanetPlate& q = plates[k];
                    const float nx = wrap(q.x - p.x);
                    const float ny = q.y - p.y;
                    const float len = std::sqrt(nx * nx + ny * ny);
                    if (len < 1e-5f) {
                        continue;
                    }
                    // Metres to the edge between the two plates (its straight bisector, bent by the lookup above).
                    const float d = len * 0.5f - (hx * nx + hy * ny) / len;
                    if (d < nearest) {
                        nearest = d;
                        nearestLift = q.land ? landLift : -landLift;
                    }
                    if (d > plateauWidth * 1.5f) {
                        continue;
                    }
                    const float push = ((p.vx - q.vx) * nx + (p.vy - q.vy) * ny) / len;  // over 0: they meet
                    if (push > 0.0f) {
                        const float force = planetSmooth(0.0f, 0.9f, push);
                        if (p.land && q.land) {  // two continents: a wide high range and a plateau behind it
                            up = std::max(up, 1.15f * force * planetBump(d, chainWidth * 1.25f));
                            gentle += 0.16f * force * planetBump(d, plateauWidth);
                        } else if (p.land) {  // the sea floor dives under: a chain just in from the coast
                            up = std::max(up, force * planetBump(d - chainWidth * 0.75f, chainWidth));
                            gentle += 0.10f * force * planetBump(d, plateauWidth);
                        } else if (q.land) {  // the deep trench before that coast
                            gentle -= 0.25f * force * planetBump(d, chainWidth * 0.7f);
                        } else if (home < k) {  // two sea floors: an arc of volcanic islands
                            const float beads = planetSmooth(0.42f, 0.72f, planetNoise(salt(25), x0, y0, 34));
                            const float arc = force * planetBump(d - chainWidth * 0.8f, chainWidth * 0.7f);
                            gentle += arcLift * arc * (0.55f + 0.75f * beads);
                            up = std::max(up, 0.55f * arc * beads);
                        } else {
                            gentle -= 0.22f * force * planetBump(d, chainWidth * 0.8f);
                        }
                    } else {
                        const float force = planetSmooth(0.1f, 1.0f, -push);
                        if (p.land && q.land) {  // a rift valley between raised shoulders
                            gentle -= 0.20f * force * planetBump(d, chainWidth * 0.6f);
                            up = std::max(up, 0.45f * force * planetBump(d - chainWidth * 0.9f, chainWidth * 0.6f));
                        } else if (!p.land && !q.land) {  // a ridge on the sea floor
                            gentle += 0.08f * force * planetBump(d, chainWidth);
                        }
                    }
                }
                // The continent's edge is a slope, not a step.
                const float edge = planetSmooth(-0.05f, 0.05f, nearest);
                base = nearestLift + (base - nearestLift) * edge;
                // Worn-down ranges from older plates: low, long, inside the continents.
                const float old = 1.0f - std::fabs(planetFbm(salt(26), x0, y0, 5, 3) - 0.5f) * 2.0f;
                up = std::max(up, num("mountains.oldRanges", 0.4f) * planetSmooth(0.90f, 0.985f, old));
                up *= along;
                const float noise = (planetFbm(salt(1), x0, y0, cells, oct, gain) - 0.5f) * noiseLift;
                const float warm = num("elevation.tropicLift", 0.1f) * planetSmooth(0.62f, 0.2f, std::fabs(lat)) -
                                   num("elevation.poleDip", 0.08f) * planetSmooth(0.75f, 1.0f, std::fabs(lat));
                ground[i] = base + noise + gentle + warm + 0.22f * up;
                chain[i] = up;
            }
        }
        hotSpots(tile);
    }

    // Chains of volcanic islands a plate carries off a hot spot, each older one lower.
    void hotSpots(float tile) {
        Rng rng(salt(27), 27);
        const float tall = static_cast<float>(H) * kPlanetRowStep / static_cast<float>(W);
        const int count = static_cast<int>(num("islands.hotSpots", 6));
        for (int k = 0; k < count; ++k) {
            float cx = rng.unit();
            float cy = tall * (0.5f + (rng.unit() - 0.5f) * 0.65f);
            const PlanetPlate* under = nullptr;
            float bestD = 1e9f;
            for (const PlanetPlate& p : plates) {
                const float dx = wrap(cx - p.x);
                const float d = dx * dx + (cy - p.y) * (cy - p.y);
                if (d < bestD) {
                    bestD = d;
                    under = &p;
                }
            }
            const int islands = 4 + static_cast<int>(rng.below(5));
            float size = 1.5f + 1.0f * rng.unit();
            const float turn = (rng.unit() - 0.5f) * 0.5f;
            float vx = under->vx;
            float vy = under->vy;
            const float len = std::sqrt(vx * vx + vy * vy);
            vx /= len;
            vy /= len;
            for (int s = 0; s < islands; ++s) {
                const float reach = size * tile;
                for (int y = 0; y < H; ++y) {
                    if (std::fabs(py(y) - cy) > reach) {
                        continue;
                    }
                    for (int x = 0; x < W; ++x) {
                        const float dx = wrap(px(x, y) - cx);
                        const float dy = py(y) - cy;
                        const float b = planetBump(std::sqrt(dx * dx + dy * dy), reach);
                        if (b > 0.0f) {
                            const size_t i = at(x, y);
                            ground[i] += b * num("islands.hotSpotLift", 0.7f) * planetSmooth(0.35f, -0.2f, ground[i]);
                            chain[i] = std::max(chain[i], 0.6f * b);
                        }
                    }
                }
                const float gap = (size + 0.7f + 1.2f * rng.unit()) * tile;
                cx += vx * gap;
                cx = cx < 0.0f ? cx + 1.0f : (cx >= 1.0f ? cx - 1.0f : cx);
                cy += vy * gap;
                const float ox = vx;
                vx -= vy * turn * 0.4f;
                vy += ox * turn * 0.4f;
                size = std::max(0.9f, size * 0.86f);
            }
        }
    }

    // ---- Sea and height ----------------------------------------------------------------------------------------

    void fillSea() {
        const float landShare = num("landFraction", 0.4f);
        // Shallow warm seas broken into archipelagos: fine noise where the ground is near the water line.
        const float first = planetQuantile(ground, 1.0f - landShare);
        const float breakUp = num("islands.archipelago", 0.55f);
        for (int y = 0; y < H; ++y) {
            const float warm = planetSmooth(0.65f, 0.35f, std::fabs(latitude(y)));
            for (int x = 0; x < W; ++x) {
                const size_t i = at(x, y);
                const float shelf = planetBump(ground[i] - first + 0.05f, 0.24f);
                const float where = planetSmooth(0.46f, 0.62f, planetFbm(salt(28), px(x, y), py(y), 6, 2));
                ground[i] += breakUp * warm * shelf * where * (planetNoise(salt(29), px(x, y), py(y), 44) - 0.5f);
            }
        }
        const float sea = planetQuantile(ground, 1.0f - landShare);
        const float lo = *std::min_element(ground.begin(), ground.end());
        const float hi = *std::max_element(ground.begin(), ground.end());
        const float plain = num("elevation.plainHeight", 900);
        const float peak = num("elevation.highestPeak", 4500);
        const float deep = num("elevation.seaFloorDepth", 4000);
        for (size_t i = 0; i < ground.size(); ++i) {
            WorldTile& t = tiles[i];
            t.water = ground[i] <= sea;
            if (t.water) {
                const float f = (sea - ground[i]) / std::max(1e-6f, sea - lo);
                t.elevation = static_cast<int16_t>(-(f * deep) - 1.0f);
                metres[i] = 0.0f;
            } else {
                const float f = (ground[i] - sea) / std::max(1e-6f, hi - sea);
                const float c = chain[i];
                metres[i] = 4.0f + f * plain + c * (0.45f + 0.55f * planetSmooth(0.0f, 0.25f, f)) * peak * 0.85f;
            }
        }
    }

    // The home world's drawn valleys: a line of neighbouring tiles worn down from `from` metres at its head to the
    // coast, so the water of the land round it runs that way and makes the river by itself.
    void drawnValleys() {
        for (size_t v = 0; v < cfg.count("valleys"); ++v) {
            const std::string line = "valleys." + std::to_string(v) + ".line";
            const size_t n = cfg.count(line.c_str()) / 2;
            for (size_t k = 0; k < n; ++k) {
                const size_t i = at(static_cast<int>(cfg.numberAt(line.c_str(), k * 2, 0)), static_cast<int>(cfg.numberAt(line.c_str(), k * 2 + 1, 0)));
                const float left = 1.0f - static_cast<float>(k) / static_cast<float>(n);
                if (!tiles[i].water) {
                    metres[i] = std::min(metres[i], 6.0f + item("valleys", v, "from", 500.0f) * left * left);
                }
            }
        }
    }

    // Water's way down from every tile: a flood from the sea up finds the lowest way out of every hollow
    // (Barnes' priority flood), so all water reaches the sea. `level` gets each tile's height with its hollows filled.
    void drain(std::vector<float>& level) {
        using Node = std::pair<float, int>;
        std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
        const size_t n = metres.size();
        level = metres;
        std::vector<uint8_t> seen(n, 0);
        order.clear();
        for (size_t i = 0; i < n; ++i) {
            down[i] = -1;
            downDir[i] = kNoDirection;
            if (tiles[i].water && tiles[i].elevation < 0) {
                seen[i] = 1;
                open.push({0.0f, static_cast<int>(i)});
            }
        }
        while (!open.empty()) {
            const auto [h, i] = open.top();
            open.pop();
            if (!(tiles[static_cast<size_t>(i)].water && tiles[static_cast<size_t>(i)].elevation < 0)) {
                order.push_back(i);
            }
            for (int side = 0; side < 6; ++side) {
                const int j = across(i, side);
                if (j < 0 || seen[static_cast<size_t>(j)] != 0) {
                    continue;
                }
                seen[static_cast<size_t>(j)] = 1;
                level[static_cast<size_t>(j)] = std::max(level[static_cast<size_t>(j)], h + 0.02f);
                open.push({level[static_cast<size_t>(j)], j});
            }
        }
        // Each tile runs to its lowest neighbour on the filled ground: there is always one lower.
        for (const int i : order) {
            float best = level[static_cast<size_t>(i)];
            for (int side = 0; side < 6; ++side) {
                int dir = 0;
                const int j = across(i, side, &dir);
                if (j < 0) {
                    continue;
                }
                const bool sea = tiles[static_cast<size_t>(j)].water && tiles[static_cast<size_t>(j)].elevation < 0;
                // Among sea tiles the nearest straight way; else the lowest.
                const float h = sea ? -1.0f - planetLattice(salt(30), i, j) : level[static_cast<size_t>(j)];
                if (h < best) {
                    best = h;
                    down[static_cast<size_t>(i)] = j;
                    downDir[static_cast<size_t>(i)] = static_cast<uint8_t>(dir);
                }
            }
        }
    }

    // Rivers cut the land: more where more water runs and the slope is steeper, from the sea up.
    void wearDown() {
        const int rounds = static_cast<int>(num("erosion.rounds", 8));
        const float cut = num("erosion.cut", 0.05f);
        std::vector<float> level;
        for (int r = 0; r < rounds; ++r) {
            drain(level);
            std::fill(flow.begin(), flow.end(), 1.0f);
            for (size_t k = order.size(); k-- > 0;) {
                const int i = order[k];
                if (down[static_cast<size_t>(i)] >= 0) {
                    flow[static_cast<size_t>(down[static_cast<size_t>(i)])] += flow[static_cast<size_t>(i)];
                }
            }
            for (const int i : order) {
                const int d = down[static_cast<size_t>(i)];
                if (d < 0) {
                    continue;
                }
                const float below = tiles[static_cast<size_t>(d)].elevation < 0 ? 0.0f : metres[static_cast<size_t>(d)];
                float& h = metres[static_cast<size_t>(i)];
                if (h > below) {
                    const float f = cut * std::sqrt(flow[static_cast<size_t>(i)]);
                    h = (h + f * below) / (1.0f + f);
                }
            }
        }
    }

    // The land's final heights, and lakes in the hollows deep enough to hold one.
    void settleWater() {
        std::vector<float> level;
        drain(level);
        const float lakeDepth = num("rivers.lakeDepth", 60);
        int budget = static_cast<int>(num("rivers.lakesPer100Land", 1.2f) * static_cast<float>(order.size()) / 100.0f);
        std::vector<std::pair<float, int>> hollows;
        for (const int i : order) {
            const float d = level[static_cast<size_t>(i)] - metres[static_cast<size_t>(i)];
            if (d > lakeDepth) {
                hollows.push_back({-d, i});
            }
        }
        std::sort(hollows.begin(), hollows.end());
        for (const auto& [d, i] : hollows) {
            (void)d;
            if (budget-- <= 0) {
                break;
            }
            tiles[static_cast<size_t>(i)].water = true;
        }
        metres = level;
        for (const int i : order) {
            tiles[static_cast<size_t>(i)].elevation = static_cast<int16_t>(planetClamp(metres[static_cast<size_t>(i)], 1.0f, 8000.0f));
        }
    }

    // ---- Climate -----------------------------------------------------------------------------------------------

    void temperature() {
        for (int y = 0; y < H; ++y) {
            const float lat = tropicLatitude(y);
            const float drop = lat * std::sqrt(lat) * num("temperature.poleDrop", 44);
            for (int x = 0; x < W; ++x) {
                WorldTile& t = tiles[at(x, y)];
                const float noise = planetFbm(salt(2), px(x, y), py(y), 5, 3) * 2.0f - 1.0f;
                float temp = num("temperature.equator", 31) - drop + noise * num("temperature.noiseSwing", 3);
                if (t.elevation < 0) {
                    temp *= num("temperature.waterModeration", 0.9f);
                } else {
                    temp -= static_cast<float>(t.elevation) / 1000.0f * num("temperature.lapsePerKm", 6.5f);
                }
                t.temperature = temp;
            }
        }
    }

    // Wind carries water off the sea and drops it over land: most where the ground rises, little behind a range.
    // Trade winds blow from the east in the tropics, westerlies from the west beyond them, polar winds from the east.
    void rainfall() {
        const size_t n = tiles.size();
        const float trades = num("wind.tradesTo", 0.38f);
        const float westerlies = num("wind.westerliesTo", 0.74f);
        const float pick = num("wind.seaPickup", 0.3f);
        const float landRate = num("wind.landRain", 0.075f);
        const float liftRate = num("wind.liftRainPerKm", 0.55f);
        const float recycle = num("wind.forestReturn", 0.5f);
        const float scale = num("rainfall.scale", 9000);
        const float slant01 = num("wind.slant", 0.42f);
        // How ready the air of each tile is to rain: the belts of the planet, wandering north and south.
        std::vector<float> belt(n, 0.0f);
        const float extra = num("tropicsExtraTiles", 0.0f) * 2.0f / static_cast<float>(H);
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const float a = std::fabs(latitude(y) + (planetFbm(salt(31), px(x, y), py(y), 6, 3) - 0.5f) * num("wind.beltWander", 0.5f));
                belt[at(x, y)] = num("rainfall.equatorBand", 1.5f) * planetBump(std::max(0.0f, a - extra), num("rainfall.equatorWidth", 0.42f)) +
                                 num("rainfall.midLatitudeBand", 0.9f) *
                                     planetBump(a - num("rainfall.midLatitude", 0.62f), num("rainfall.midLatitudeWidth", 0.34f)) +
                                 num("rainfall.dryBeltFloor", 0.22f);
            }
        }
        std::vector<float> wet(n, 0.0f);
        std::vector<float> rain(n, 0.0f);
        for (int pass = 0; pass < 4; ++pass) {
            for (int y = 0; y < H; ++y) {
                const float lat = latitude(y);
                const float a = std::fabs(lat);
                const bool east = a > trades && a < westerlies;       // blows toward the east
                const int upX = east ? -1 : 1;                        // the tile the wind comes from
                const bool poleward = east;
                const int pole = lat < 0.0f ? -1 : 1;
                const int upY = poleward ? -pole : pole;              // and the row it slants in from
                const int start = east ? 0 : W - 1;
                const int step = east ? 1 : -1;
                for (int k = 0; k < W * 2; ++k) {
                    const int x = ((start + step * k) % W + W) % W;
                    const size_t i = at(x, y);
                    const size_t upwind = at(((x + upX) % W + W) % W, y);
                    const int sy = y + upY;
                    float air = wet[upwind];
                    float from = std::max(0.0f, static_cast<float>(tiles[upwind].elevation));
                    if (sy >= 0 && sy < H) {
                        // The slanting neighbour: half a tile upwind in the next row.
                        const int shift = (y & 1) != 0 ? (upX > 0 ? 1 : 0) : (upX > 0 ? 0 : -1);
                        const size_t slant = at(((x + shift) % W + W) % W, sy);
                        air = (1.0f - slant01) * air + slant01 * wet[slant];
                        from = (1.0f - slant01) * from + slant01 * std::max(0.0f, static_cast<float>(tiles[slant].elevation));
                    }
                    if (y - upY >= 0 && y - upY < H) {
                        // Weather stirs in some from the other side too, so no belt ends at a line.
                        const int shift = (y & 1) != 0 ? (upX > 0 ? 1 : 0) : (upX > 0 ? 0 : -1);
                        air += (wet[at(((x + shift) % W + W) % W, y - upY)] - air) * num("wind.stir", 0.3f);
                    }
                    const WorldTile& t = tiles[i];
                    const float zonal = belt[i];
                    const float hold = planetClamp((t.temperature + 14.0f) / 42.0f, 0.06f, 1.1f);
                    const float cap = hold * hold;  // warm air holds more
                    if (t.elevation < 0) {
                        wet[i] = air + (cap - air) * pick;
                        rain[i] = air * landRate * zonal;
                        continue;
                    }
                    const float rise = (static_cast<float>(t.elevation) - from) / 1000.0f;
                    float rate = landRate * zonal;
                    rate = rise > 0.0f ? rate + liftRate * rise * (0.35f + 0.65f * planetClamp(zonal, 0.0f, 1.0f)) : rate / (1.0f - 1.8f * rise);
                    rate = planetClamp(rate, 0.0f, 0.7f);
                    const float falls = air * rate;
                    rain[i] = falls;
                    wet[i] = air - falls * (1.0f - recycle * planetSmooth(5.0f, 24.0f, t.temperature)) + (t.water ? 0.1f * cap : 0.0f);
                }
            }
        }
        std::vector<float> spread(n, 0.0f);
        for (int round = 0; round < 2; ++round) {
            for (size_t i = 0; i < n; ++i) {
                float sum = rain[i] * 3.0f;
                float weight = 3.0f;
                for (int side = 0; side < 6; ++side) {
                    const int j = across(static_cast<int>(i), side);
                    if (j >= 0) {
                        sum += rain[static_cast<size_t>(j)] * 0.5f;
                        weight += 0.5f;
                    }
                }
                spread[i] = sum / weight;
            }
            rain.swap(spread);
        }
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t i = at(x, y);
                const float noise = planetFbm(salt(3), px(x, y), py(y), 9, 4);
                tiles[i].rainfall = std::min(num("rainfall.most", 5200), num("rainfall.base", 25) + scale * rain[i] * (0.45f + 1.1f * noise));
            }
        }
    }

    // ---- Rivers, hills, swamps ---------------------------------------------------------------------------------

    void rivers() {
        std::fill(flow.begin(), flow.end(), 0.0f);
        const float perFlow = num("rivers.rainfallPerFlow", 1000);
        for (size_t k = order.size(); k-- > 0;) {
            const size_t i = static_cast<size_t>(order[k]);
            const WorldTile& t = tiles[i];
            // What the sun does not dry up runs off.
            const float dries = planetClamp(t.temperature * 24.0f + 180.0f, 60.0f, 900.0f);
            const float runs = std::max(t.rainfall * 0.04f, t.rainfall - dries);
            flow[i] += runs / perFlow;
            if (down[i] >= 0) {
                flow[static_cast<size_t>(down[i])] += flow[i];
            }
        }
        const float unit = std::max(1.0f, std::sqrt(static_cast<float>(order.size())) * num("rivers.sizeUnit", 0.0187f));
        for (const int o : order) {
            const size_t i = static_cast<size_t>(o);
            WorldTile& t = tiles[i];
            if (t.water) {
                t.river = RiverSize::None;
                t.riverFlowsTo = downDir[i];  // where a lake spills over
                continue;
            }
            const float f = flow[i] / unit;
            t.river = f >= num("rivers.hugeRiver", 60)       ? RiverSize::HugeRiver
                      : f >= num("rivers.largeRiver", 22)    ? RiverSize::LargeRiver
                      : f >= num("rivers.river", 7)          ? RiverSize::River
                      : f >= num("rivers.creek", 2)          ? RiverSize::Creek
                                                             : RiverSize::None;
            t.riverFlowsTo = t.river != RiverSize::None ? downDir[i] : kNoDirection;
        }
    }

    void hilliness() {
        std::vector<float> score(tiles.size(), 0.0f);
        std::vector<float> land;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t i = at(x, y);
                if (tiles[i].water) {
                    continue;
                }
                float steep = 0.0f;
                for (int side = 0; side < 6; ++side) {
                    const int j = across(static_cast<int>(i), side);
                    if (j >= 0) {
                        steep = std::max(steep, std::fabs(metres[static_cast<size_t>(j)] - metres[i]));
                    }
                }
                score[i] = num("hilliness.chainWeight", 1.0f) * chain[i] + num("hilliness.steepWeight", 0.5f) * steep / 1500.0f +
                           num("hilliness.heightWeight", 0.3f) * metres[i] / 3000.0f +
                           num("hilliness.ruggednessWeight", 0.35f) * planetFbm(salt(5), px(x, y), py(y), 12, 3);
                land.push_back(score[i]);
            }
        }
        float cut[4];
        for (size_t k = 0; k < 4; ++k) {
            cut[k] = planetQuantile(land, static_cast<float>(cfg.numberAt("hilliness.quantiles", k, 0.5)));
        }
        for (size_t i = 0; i < tiles.size(); ++i) {
            WorldTile& t = tiles[i];
            if (t.water) {
                continue;
            }
            t.hilliness = score[i] < cut[0]   ? Hilliness::Flat
                          : score[i] < cut[1] ? Hilliness::SmallHills
                          : score[i] < cut[2] ? Hilliness::LargeHills
                          : score[i] < cut[3] ? Hilliness::Mountainous
                                              : Hilliness::Impassable;
            // A river has worn a way through: a valley, never a wall of rock.
            if (t.hilliness == Hilliness::Impassable && t.river >= RiverSize::River) {
                t.hilliness = Hilliness::Mountainous;
            }
        }
    }

    // Standing water: flat low ground, along big rivers and at the coast.
    void swampiness() {
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t i = at(x, y);
                const WorldTile& t = tiles[i];
                if (t.water) {
                    continue;
                }
                float shore = 0.0f;
                for (int side = 0; side < 6; ++side) {
                    const int j = across(static_cast<int>(i), side);
                    shore = j >= 0 && tiles[static_cast<size_t>(j)].water ? 1.0f : shore;
                }
                swamp[i] = 0.9f * planetFbm(salt(4), px(x, y), py(y), 14, 3) - 0.3f * static_cast<float>(static_cast<int>(t.hilliness)) +
                           0.09f * static_cast<float>(static_cast<int>(t.river)) + 0.1f * shore +
                           0.25f * planetSmooth(350.0f, 30.0f, static_cast<float>(t.elevation));
            }
        }
    }
};

}  // namespace

int planetHexDir(int odd, int side) {
    // World's directions: 0 N, 1 NE, 2 E, 3 SE, 4 S, 5 SW, 6 W, 7 NW.
    static constexpr int kEven[6] = {2, 4, 5, 6, 7, 0};
    static constexpr int kOdd[6] = {2, 3, 4, 6, 0, 1};
    return odd != 0 ? kOdd[side] : kEven[side];
}

void planetShape(const Def& cfg, uint64_t seed, int width, int height, std::vector<WorldTile>& tiles, std::vector<float>& swamp) {
    PlanetBuilder builder{cfg, seed, width, height, tiles, swamp, {}, {}, {}, {}, {}, {}, {}, {}};
    builder.run();
}

}  // namespace colony
