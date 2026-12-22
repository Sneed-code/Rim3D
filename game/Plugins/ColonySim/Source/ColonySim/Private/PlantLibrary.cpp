#include "ColonySim/PlantLibrary.h"

#include "ColonySim/Defs.h"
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

PlantAge plantAgeOf(float growth, float lifeShare, float health, bool dead) {
    if (dead) return PlantAge::Dead;
    if (health < 0.5f || lifeShare > 0.95f) return PlantAge::Dying;
    if (growth < 0.45f) return PlantAge::Young;
    return lifeShare > 0.6f ? PlantAge::Old : PlantAge::Grown;
}

}  // namespace colony
