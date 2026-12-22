#pragma once

#include "ColonySim/Api.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace colony {

class DefDatabase;
class Map;
class Plants;

// Which plant model stands for a game plant at one spot (docs/design/plant-library.md). The sim grows the same few plant defs as
// ever; this only picks how one looks, from its climate, soil and wetness, so a creek bank, a dry ridge and a beach don't
// share a single leaf. Pure and deterministic: the same spot, seed and age always give the same model. Never read by the
// sim itself, so it can't change a game or a save.

enum class PlantAge : uint8_t { Young = 0, Grown, Old, Dying, Dead };
inline constexpr size_t kPlantAgeCount = 5;

enum class PlantAttach : uint8_t {
    Ground = 0,
    Water,       // floats: the origin is the water's surface
    TrunkBase,   // origin on the ground at the trunk's skin, running outward along +Y
    TrunkSide,   // origin on the bark, facing outward along +Y
    CanopyHang,  // origin at the top, hanging down
    LogTop,      // origin on top of a fallen log
};

// What one spot is like.
struct PlantSite {
    float tempC = 26.0f;      // mean over the year
    float rainMm = 2200.0f;   // a year
    float wet = 0.5f;         // ground wetness: 0 bone dry, 1 standing water
    float fertility = 1.0f;   // the terrain's, as RimWorld's (soil 1, rich soil 1.4)
    float shade = 0.0f;       // 0 open sky, 1 deep under a closed canopy
    float salt = 0.0f;        // 0 inland, 1 in the sea spray or brackish mud
    float altitudeM = 0.0f;   // above the plain, on the game's own scale
};

// Never below, best from, best to, never above.
struct PlantRange {
    float low = 0.0f;
    float bestLow = 0.0f;
    float bestHigh = 1.0f;
    float high = 1.0f;
    float fit(float value) const {
        if (value < low || value > high) return 0.0f;
        if (value < bestLow) return (value - low) / (bestLow - low);
        if (value > bestHigh) return (high - value) / (high - bestHigh);
        return 1.0f;
    }
};

struct PlantModel {
    std::string mesh;        // the static mesh's name, "SM_Kapok_grown_0"
    float heightM = 1.0f;    // foot to top; for hanging things, top to bottom
    float radiusM = 0.5f;    // widest reach from the origin
};

struct PlantSpecies {
    std::string id;
    std::string label;
    PlantAttach attach = PlantAttach::Ground;
    float weight = 1.0f;
    float clumpM = 0.0f;     // how wide its patches are; 0 = evenly spread
    // Temperature, rain, wetness, fertility, shade, salt, altitude: the order of PlantSite.
    std::array<PlantRange, 7> niche{};
    std::array<std::vector<uint32_t>, kPlantAgeCount> models;  // indexes into PlantLibrary::models()
};

struct PlantPick {
    int species = -1;
    int model = -1;
    float scale = 1.0f;
    bool valid() const { return model >= 0; }
};

class COLONY_API PlantLibrary {
public:
    // From Rules/PlantLibrary (niches) and Rules/PlantModels (what tools/plants/build.py made). Empty if either is absent.
    static PlantLibrary from(const DefDatabase& defs);

    bool empty() const { return species_.empty(); }
    const std::vector<PlantSpecies>& species() const { return species_; }
    const std::vector<PlantModel>& models() const { return models_; }

    // Share of plants that keep the look they had before the library, so nothing the game had is lost.
    float keepOld() const { return keepOld_; }

    // A draw is a name something in the world asks by: a plant def ("Plant_Bush") or a forest prop group ("Epiphyte").
    // -1 when no species answers to it.
    int drawIndex(const std::string& name) const;

    // 0 (can't live there) to 1 (at home).
    float fit(int species, const PlantSite& site) const;

    // The model for one plant at (x, y) metres. targetHeightM > 0 also sets the scale that brings the model to that height,
    // and prefers species that are about that tall. Not valid() when nothing in the library can live there: keep the old look.
    PlantPick pick(int draw, const PlantSite& site, float x, float y, PlantAge age, uint64_t seed, float targetHeightM = 0.0f) const;
    PlantPick pick(const std::string& drawName, const PlantSite& site, float x, float y, PlantAge age, uint64_t seed, float targetHeightM = 0.0f) const {
        return pick(drawIndex(drawName), site, x, y, age, seed, targetHeightM);
    }

private:
    struct Candidate {
        uint32_t species = 0;
        float share = 1.0f;
    };
    std::vector<PlantSpecies> species_;
    std::vector<PlantModel> models_;
    std::unordered_map<std::string, int> drawByName_;
    std::vector<std::vector<Candidate>> draws_;
    float minFit_ = 0.02f;
    float patchStrength_ = 0.85f;
    float keepOld_ = 0.0f;
};

// What every spot of a map is like, worked out once from the finished map on a grid of 4 m tiles: near water it is wet, a
// ridge is dry, under trees it is shady, by the sea it is salty, and the hills are cooler.
class COLONY_API PlantSites {
public:
    // tempC and rainMm are the world tile's yearly mean and rainfall; `coast`: still water that runs off the map is the sea.
    static PlantSites from(const Map& map, const Plants& plants, float tempC, float rainMm, bool coast);
    bool empty() const { return tiles_.empty(); }
    // The spot at (x, y) metres on the ground, whose own soil has this fertility.
    PlantSite at(float x, float y, float fertility) const;

private:
    struct Tile {
        float wet = 0.5f;
        float shade = 0.0f;
        float salt = 0.0f;
        float altitudeM = 0.0f;
    };
    const Tile& tile(int x, int y) const;
    int width_ = 0;
    int height_ = 0;
    float tempC_ = 26.0f;
    float rainMm_ = 2200.0f;
    std::vector<Tile> tiles_;
};

// How old a plant looks. growth and the shares are 0..1: lifeShare is age over lifespan, health hit points over the most.
COLONY_API PlantAge plantAgeOf(float growth, float lifeShare, float health, bool dead);

}  // namespace colony
