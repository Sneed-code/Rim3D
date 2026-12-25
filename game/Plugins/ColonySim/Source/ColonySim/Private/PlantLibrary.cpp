#include "ColonySim/PlantLibrary.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr std::array<const char*, kPlantAgeCount> kPlantLibAges = {"young", "grown", "old", "dying", "dead"};
constexpr std::array<const char*, 7> kPlantLibNiche = {"tempC", "rainMm", "wet", "fertility", "shade", "salt", "altitudeM"};

PlantAttach plantLibAttach(const std::string& name) {
    if (name == "Water") return PlantAttach::Water;
    if (name == "TrunkBase") return PlantAttach::TrunkBase;
    if (name == "TrunkSide") return PlantAttach::TrunkSide;
    if (name == "CanopyHang") return PlantAttach::CanopyHang;
    if (name == "LogTop") return PlantAttach::LogTop;
    return PlantAttach::Ground;
}

float plantLibUnit(uint64_t h) { return static_cast<float>(splitMix64(h) >> 40) * (1.0f / 16777216.0f); }

uint64_t plantLibCell(int64_t x, int64_t y, uint64_t seed) {
    return splitMix64(splitMix64(seed ^ static_cast<uint64_t>(x)) ^ (static_cast<uint64_t>(y) * 0x9E3779B97F4A7C15ULL));
}

// Smooth 0..1 noise with lumps about one unit wide.
float plantLibNoise(float x, float y, uint64_t seed) {
    const float fx = std::floor(x);
    const float fy = std::floor(y);
    const auto ix = static_cast<int64_t>(fx);
    const auto iy = static_cast<int64_t>(fy);
    float u = x - fx;
    float v = y - fy;
    u = u * u * (3.0f - 2.0f * u);
    v = v * v * (3.0f - 2.0f * v);
    const auto at = [&](int64_t dx, int64_t dy) { return plantLibUnit(plantLibCell(ix + dx, iy + dy, seed)); };
    const float a = at(0, 0) + (at(1, 0) - at(0, 0)) * u;
    const float b = at(0, 1) + (at(1, 1) - at(0, 1)) * u;
    return a + (b - a) * v;
}

// The ages to try, nearest look first.
constexpr std::array<std::array<uint8_t, kPlantAgeCount>, kPlantAgeCount> kPlantLibFallback = {{
    {0, 1, 2, 3, 4},
    {1, 2, 0, 3, 4},
    {2, 1, 0, 3, 4},
    {3, 4, 2, 1, 0},
    {4, 3, 2, 1, 0},
}};

const std::vector<uint32_t>* plantLibModels(const PlantSpecies& s, PlantAge age) {
    for (const uint8_t a : kPlantLibFallback[static_cast<size_t>(age)]) {
        if (!s.models[a].empty()) return &s.models[a];
    }
    return nullptr;
}

}  // namespace

PlantLibrary PlantLibrary::from(const DefDatabase& defs) {
    PlantLibrary lib;
    const Def* rules = defs.find("Rules", "PlantLibrary");
    const Def* made = defs.find("Rules", "PlantModels");
    if (rules == nullptr || made == nullptr) return lib;
    lib.minFit_ = static_cast<float>(rules->number("minFit", lib.minFit_));
    lib.patchStrength_ = static_cast<float>(rules->number("patchStrength", lib.patchStrength_));
    lib.keepOld_ = static_cast<float>(rules->number("keepOld", 0.0));
    const size_t count = rules->count("species");
    for (size_t i = 0; i < count; ++i) {
        const std::string at = "species." + std::to_string(i) + ".";
        PlantSpecies s;
        s.id = rules->text((at + "id").c_str());
        s.label = rules->text((at + "label").c_str(), s.id);
        s.weight = static_cast<float>(rules->number((at + "weight").c_str(), 1.0));
        s.clumpM = static_cast<float>(rules->number((at + "clumpM").c_str(), 0.0));
        for (size_t n = 0; n < kPlantLibNiche.size(); ++n) {
            const std::string path = at + "niche." + kPlantLibNiche[n];
            PlantRange& r = s.niche[n];
            r.low = static_cast<float>(rules->numberAt(path.c_str(), 0, -1.0e9));
            r.bestLow = static_cast<float>(rules->numberAt(path.c_str(), 1, -1.0e9));
            r.bestHigh = static_cast<float>(rules->numberAt(path.c_str(), 2, 1.0e9));
            r.high = static_cast<float>(rules->numberAt(path.c_str(), 3, 1.0e9));
        }
        const std::string from = "species." + s.id + ".";
        s.attach = plantLibAttach(made->text((from + "attach").c_str()));
        bool any = false;
        for (size_t a = 0; a < kPlantAgeCount; ++a) {
            const std::string list = from + "ages." + kPlantLibAges[a];
            const size_t n = made->count(list.c_str());
            for (size_t m = 0; m < n; ++m) {
                const std::string one = list + "." + std::to_string(m) + ".";
                PlantModel model;
                model.mesh = made->text((one + "mesh").c_str());
                const auto top = static_cast<float>(made->number((one + "top").c_str(), 1.0));
                const auto bottom = static_cast<float>(made->number((one + "bottom").c_str(), 0.0));
                const bool hangs = s.attach == PlantAttach::CanopyHang || s.attach == PlantAttach::TrunkSide;
                model.heightM = std::max(0.02f, hangs ? top - bottom : top);
                model.radiusM = static_cast<float>(made->number((one + "radius").c_str(), 0.5));
                s.models[a].push_back(static_cast<uint32_t>(lib.models_.size()));
                lib.models_.push_back(std::move(model));
                any = true;
            }
        }
        if (!any) continue;
        const auto index = static_cast<uint32_t>(lib.species_.size());
        for (const std::string& draw : rules->keys((at + "draws").c_str())) {
            const auto [it, added] = lib.drawByName_.emplace(draw, static_cast<int>(lib.draws_.size()));
            if (added) lib.draws_.emplace_back();
            const auto share = static_cast<float>(rules->number((at + "draws." + draw).c_str(), 1.0));
            lib.draws_[static_cast<size_t>(it->second)].push_back({index, share});
        }
        lib.species_.push_back(std::move(s));
    }
    return lib;
}

int PlantLibrary::drawIndex(const std::string& name) const {
    const auto it = drawByName_.find(name);
    return it == drawByName_.end() ? -1 : it->second;
}

float PlantLibrary::fit(int species, const PlantSite& site) const {
    if (species < 0 || static_cast<size_t>(species) >= species_.size()) return 0.0f;
    const PlantSpecies& s = species_[static_cast<size_t>(species)];
    const std::array<float, 7> v = {site.tempC, site.rainMm, site.wet, site.fertility, site.shade, site.salt, site.altitudeM};
    float f = 1.0f;
    for (size_t i = 0; i < v.size() && f > 0.0f; ++i) f *= s.niche[i].fit(v[i]);
    return f;
}

PlantPick PlantLibrary::pick(int draw, const PlantSite& site, float x, float y, PlantAge age, uint64_t seed, float targetHeightM) const {
    PlantPick out;
    if (draw < 0 || static_cast<size_t>(draw) >= draws_.size()) return out;
    const std::vector<Candidate>& list = draws_[static_cast<size_t>(draw)];
    const auto weigh = [&](const Candidate& c) {
        const PlantSpecies& s = species_[c.species];
        const float f = fit(static_cast<int>(c.species), site);
        if (f < minFit_) return 0.0f;
        float w = c.share * s.weight * f;
        if (s.clumpM > 0.0f) {  // each kind has its own patches, so neighbours match and the next hollow doesn't
            const float n = plantLibNoise(x / s.clumpM, y / s.clumpM, seed + 0x51ED270B9F2BULL * (c.species + 1));
            const float lump = n * n * n * 4.0f;
            w *= 1.0f - patchStrength_ + patchStrength_ * lump;
        }
        if (targetHeightM > 0.0f) {
            const std::vector<uint32_t>* own = plantLibModels(s, age);
            const float off = std::log(targetHeightM / models_[(*own)[0]].heightM) / 0.8f;
            w /= 1.0f + off * off * off * off;
        }
        return w;
    };
    float total = 0.0f;
    for (const Candidate& c : list) total += weigh(c);
    if (!(total > 0.0f)) return out;
    // Quarter-metre cells: a plant that sways or settles a little keeps its look.
    const uint64_t cell = plantLibCell(static_cast<int64_t>(std::floor(x * 4.0f)), static_cast<int64_t>(std::floor(y * 4.0f)), seed);
    float left = plantLibUnit(cell) * total;
    for (const Candidate& c : list) {
        const float w = weigh(c);
        if (w <= 0.0f) continue;
        out.species = static_cast<int>(c.species);
        left -= w;
        if (left < 0.0f) break;
    }
    const std::vector<uint32_t>& own = *plantLibModels(species_[static_cast<size_t>(out.species)], age);
    out.model = static_cast<int>(own[static_cast<size_t>(splitMix64(cell ^ 0xA5A5ULL) % own.size())]);
    if (targetHeightM > 0.0f) out.scale = targetHeightM / models_[static_cast<size_t>(out.model)].heightM;
    return out;
}

namespace {

constexpr int kPlantSiteTile = 4;            // metres
constexpr float kPlantSiteWaterReach = 22.0f;  // how far from open water the ground stays wetter
constexpr float kPlantSiteSaltReach = 45.0f;   // how far the sea's salt carries
constexpr float kPlantSiteCoolPerM = 0.3f;     // degrees lost per metre up: the game's hills stand for far higher ones
constexpr int kPlantSiteSeaCells = 1500;       // still water smaller than this is a pond, even at the map's edge

// Distance in metres from each tile to the nearest marked one, two sweeps (near enough for looks).
std::vector<float> plantSiteDistance(const std::vector<uint8_t>& marked, int w, int h) {
    std::vector<float> d(marked.size(), 1.0e6f);
    const auto at = [w](int x, int y) { return static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x); };
    for (size_t i = 0; i < marked.size(); ++i) {
        if (marked[i] != 0) d[i] = 0.0f;
    }
    const float side = static_cast<float>(kPlantSiteTile);
    const float slant = side * 1.4142f;
    const auto pull = [&](int x, int y, int fx, int fy, float step) {
        if (fx >= 0 && fy >= 0 && fx < w && fy < h) d[at(x, y)] = std::min(d[at(x, y)], d[at(fx, fy)] + step);
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            pull(x, y, x - 1, y, side);
            pull(x, y, x, y - 1, side);
            pull(x, y, x - 1, y - 1, slant);
            pull(x, y, x + 1, y - 1, slant);
        }
    }
    for (int y = h - 1; y >= 0; --y) {
        for (int x = w - 1; x >= 0; --x) {
            pull(x, y, x + 1, y, side);
            pull(x, y, x, y + 1, side);
            pull(x, y, x + 1, y + 1, slant);
            pull(x, y, x - 1, y + 1, slant);
        }
    }
    return d;
}

// Tiles of the sea: still water in one body with the map's edge.
std::vector<uint8_t> plantSiteSea(const Map& map, int w, int h) {
    std::vector<uint8_t> out(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    std::vector<uint8_t> seen(static_cast<size_t>(map.width()) * static_cast<size_t>(map.height()), 0);
    const auto still = [&](int x, int y) {
        const CellPos c{x, y, 0};
        const Terrain t = map.terrain(c);
        return (t == Terrain::Water || t == Terrain::ShallowWater) && !map.flowing(c);
    };
    std::vector<int> body;
    const auto flood = [&](int x0, int y0) {
        const int first = map.index(CellPos{x0, y0, 0});
        if (seen[static_cast<size_t>(first)] != 0 || !still(x0, y0)) return;
        body.assign(1, first);
        seen[static_cast<size_t>(first)] = 1;
        for (size_t i = 0; i < body.size(); ++i) {
            const CellPos c = map.cellAt(body[i]);
            constexpr std::array<std::array<int, 2>, 4> kSteps = {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
            for (const auto& step : kSteps) {
                const CellPos n{c.x + step[0], c.y + step[1], 0};
                if (!map.inBounds(n) || !still(n.x, n.y)) continue;
                const int k = map.index(n);
                if (seen[static_cast<size_t>(k)] != 0) continue;
                seen[static_cast<size_t>(k)] = 1;
                body.push_back(k);
            }
        }
        if (body.size() < static_cast<size_t>(kPlantSiteSeaCells)) return;
        for (const int k : body) {
            const CellPos c = map.cellAt(k);
            out[static_cast<size_t>(c.y / kPlantSiteTile) * static_cast<size_t>(w) + static_cast<size_t>(c.x / kPlantSiteTile)] = 1;
        }
    };
    for (int x = 0; x < map.width(); ++x) {
        flood(x, 0);
        flood(x, map.height() - 1);
    }
    for (int y = 0; y < map.height(); ++y) {
        flood(0, y);
        flood(map.width() - 1, y);
    }
    return out;
}

float plantSiteClamp(float v) { return std::clamp(v, 0.0f, 1.0f); }

}  // namespace

PlantSites PlantSites::from(const Map& map, const Plants& plants, float tempC, float rainMm, bool coast) {
    PlantSites s;
    s.tempC_ = tempC;
    s.rainMm_ = rainMm;
    s.width_ = (map.width() + kPlantSiteTile - 1) / kPlantSiteTile;
    s.height_ = (map.height() + kPlantSiteTile - 1) / kPlantSiteTile;
    const int w = s.width_;
    const int h = s.height_;
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h);
    s.tiles_.resize(count);
    const float table = std::isnan(map.waterTable()) ? 0.0f : map.waterTable();
    std::vector<uint8_t> water(count, 0);
    std::vector<float> soak(count, 0.0f);   // marsh, mud and sand
    std::vector<float> trees(count, 0.0f);
    for (int ty = 0; ty < h; ++ty) {
        for (int tx = 0; tx < w; ++tx) {
            const size_t i = static_cast<size_t>(ty) * static_cast<size_t>(w) + static_cast<size_t>(tx);
            int cells = 0;
            int wetCells = 0;
            for (int y = ty * kPlantSiteTile; y < std::min(map.height(), (ty + 1) * kPlantSiteTile); ++y) {
                for (int x = tx * kPlantSiteTile; x < std::min(map.width(), (tx + 1) * kPlantSiteTile); ++x) {
                    const CellPos c{x, y, 0};
                    ++cells;
                    switch (map.terrain(c)) {
                        case Terrain::Water:
                        case Terrain::ShallowWater: ++wetCells; break;
                        case Terrain::Marsh: soak[i] += 0.5f; break;
                        case Terrain::Mud: soak[i] += 0.4f; break;
                        case Terrain::Sand: soak[i] -= 0.25f; break;
                        case Terrain::Rock:
                        case Terrain::RoughStone: soak[i] -= 0.2f; break;
                        default: break;
                    }
                    if (plants.has(c) && plants.isTree(c)) trees[i] += plants.growth(c);
                }
            }
            soak[i] /= static_cast<float>(cells);
            water[i] = wetCells * 3 >= cells ? 1 : 0;
            s.tiles_[i].altitudeM = map.heightAt((static_cast<float>(tx) + 0.5f) * kPlantSiteTile, (static_cast<float>(ty) + 0.5f) * kPlantSiteTile) - table;
        }
    }
    const std::vector<float> toWater = plantSiteDistance(water, w, h);
    const std::vector<float> toSea = coast ? plantSiteDistance(plantSiteSea(map, w, h), w, h) : std::vector<float>(count, 1.0e6f);
    // Wetter the more it rains, by itself: 0.35 in a dry land to 0.6 under 4 m of rain a year.
    const float base = 0.35f + 0.25f * plantSiteClamp((rainMm - 800.0f) / 3200.0f);
    for (int ty = 0; ty < h; ++ty) {
        for (int tx = 0; tx < w; ++tx) {
            const size_t i = static_cast<size_t>(ty) * static_cast<size_t>(w) + static_cast<size_t>(tx);
            Tile& t = s.tiles_[i];
            // How it lies against the land 12 m round it (a hollow gathers water, a ridge sheds it), and the trees overhead.
            float around = 0.0f;
            float stems = 0.0f;
            int near = 0;
            int close = 0;
            for (int dy = -3; dy <= 3; ++dy) {
                for (int dx = -3; dx <= 3; ++dx) {
                    const int x = tx + dx;
                    const int y = ty + dy;
                    if (x < 0 || y < 0 || x >= w || y >= h) continue;
                    const size_t k = static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x);
                    around += s.tiles_[k].altitudeM;
                    ++near;
                    if (std::abs(dx) <= 1 && std::abs(dy) <= 1) {
                        stems += trees[k];
                        ++close;
                    }
                }
            }
            const float hollow = std::clamp(around / static_cast<float>(near) - t.altitudeM, -2.5f, 2.5f) * 0.12f;
            const float bank = plantSiteClamp(1.0f - toWater[i] / kPlantSiteWaterReach) * plantSiteClamp(1.0f - std::max(t.altitudeM, 0.0f) / 4.0f);
            t.wet = plantSiteClamp(base + hollow + soak[i] + (0.95f - base) * bank * bank);
            t.shade = 0.95f * plantSiteClamp(stems / static_cast<float>(close) / 0.9f);  // nearly a tree every 16 m2 closes the canopy
            t.salt = plantSiteClamp(1.0f - toSea[i] / kPlantSiteSaltReach) * plantSiteClamp(1.0f - std::max(t.altitudeM, 0.0f) / 9.0f);
        }
    }
    return s;
}

const PlantSites::Tile& PlantSites::tile(int x, int y) const {
    return tiles_[static_cast<size_t>(std::clamp(y, 0, height_ - 1)) * static_cast<size_t>(width_) + static_cast<size_t>(std::clamp(x, 0, width_ - 1))];
}

PlantSite PlantSites::at(float x, float y, float fertility) const {
    PlantSite out;
    out.fertility = fertility;
    out.tempC = tempC_;
    out.rainMm = rainMm_;
    if (tiles_.empty()) return out;
    const float gx = x / kPlantSiteTile - 0.5f;
    const float gy = y / kPlantSiteTile - 0.5f;
    const int ix = static_cast<int>(std::floor(gx));
    const int iy = static_cast<int>(std::floor(gy));
    const float u = gx - static_cast<float>(ix);
    const float v = gy - static_cast<float>(iy);
    const Tile& a = tile(ix, iy);
    const Tile& b = tile(ix + 1, iy);
    const Tile& c = tile(ix, iy + 1);
    const Tile& d = tile(ix + 1, iy + 1);
    const auto mix = [&](float Tile::*m) { return (a.*m * (1.0f - u) + b.*m * u) * (1.0f - v) + (c.*m * (1.0f - u) + d.*m * u) * v; };
    out.wet = mix(&Tile::wet);
    out.shade = mix(&Tile::shade);
    out.salt = mix(&Tile::salt);
    out.altitudeM = mix(&Tile::altitudeM);
    out.tempC -= std::max(out.altitudeM, 0.0f) * kPlantSiteCoolPerM;
    return out;
}

PlantAge plantAgeOf(float growth, float lifeShare, float health, bool dead) {
    if (dead) return PlantAge::Dead;
    if (health < 0.5f || lifeShare > 0.95f) return PlantAge::Dying;
    if (growth < 0.45f) return PlantAge::Young;
    return lifeShare > 0.6f ? PlantAge::Old : PlantAge::Grown;
}

}  // namespace colony
