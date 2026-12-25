#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class SkyRocks;

// What the floating rocks wear (docs/design/sky-rocks.md "The dressing"): scanned cliffs on the faces, plants on the tops
// and ledges, ivy and vine curtains over the brims, roots down the sides, between the rocks and into the air, and banks
// of mist. Looks only, made from the rock's own shape and seed whenever it is drawn, never saved.
struct COLONY_API SkyDressRules {
    struct Scan {
        std::string name;  // CliffScans.json
        float w = 1.0f, d = 1.0f, h = 1.0f, back = 1.0f;
        float front = 0.0f;  // how far its face lies behind its origin, in the middle
    };
    struct Plant {
        std::string species, age;  // PlantModels.json
        int models = 1;
        float weight = 1.0f;
        float tallM = 1.0f;  // climbers: how much wall they need behind them
    };
    enum Group { Giant, Canopy, Mid, Small, Floor, Ledge, Wall, Brim, Hang, Drape, kGroups };
    bool on = false;
    std::vector<Scan> scans;  // the faces', then the loose rocks'
    size_t faces = 0;
    std::vector<Plant> plants;  // every group's, one after another
    std::array<std::pair<size_t, size_t>, kGroups> group{};  // first and one past the last in `plants`
    std::array<float, 3> color{0.3f, 0.25f, 0.2f};
    float pull = 0.8f;
    std::vector<std::pair<std::string, std::array<float, 3>>> ores;  // the lumps of ore, by def
    float scanCover = 0.85f, scanMin = 0.75f, scanMax = 1.35f;
    float floorPerM2 = 1.0f, ledgePerM2 = 1.0f, wallPerM2 = 0.1f, brimPerM = 0.5f, hangPer100 = 2.0f, rootsPer100 = 1.0f;

    static SkyDressRules read(const DefDatabase& defs);
};

struct SkyPiece {
    uint16_t kind = 0;   // index into SkyDressRules::scans, or ::plants
    uint8_t model = 0;   // plants: which of its models
    uint8_t group = 0;   // plants: SkyDressRules::Group
    std::array<float, 3> at{};
    std::array<float, 3> out{};  // a scan's and a climbing plant's front; else its bearing (level)
    std::array<float, 3> up{};
    float sx = 1.0f, sy = 1.0f, sz = 1.0f;  // along, out, up
    int tree = -1;  // a tree of the sim's own: its number in SkyRocks::trees() (felled, it is no longer drawn)
};

struct SkyStrand {
    std::vector<std::array<float, 4>> path;  // x, y, z, radius
    bool woody = true;  // a root; else a green vine
};

struct SkyMist {
    float x = 0.0f, y = 0.0f, z = 0.0f, radius = 1.0f, height = 1.0f, density = 0.5f;
};

struct SkyDress {
    std::vector<SkyPiece> scans, plants;
    std::vector<SkyStrand> strands;
    std::vector<SkyMist> mist;
};

// `landTop` gives the highest land under a point, so nothing hangs lower than 50 m over it; unset for the distant ones.
COLONY_API SkyDress skyDress(const SkyRocks& rocks, const SkyDressRules& rules, int id, const std::function<float(float, float)>& landTop);
// The roots slung between the rocks, with what hangs from them.
COLONY_API SkyDress skyRootDress(const SkyRocks& rocks, const SkyDressRules& rules);
// How far each point of a strand swings in a fresh breeze, metres: nothing where it lies on rock or grows from, more the
// further it hangs free, thick roots less than thin vines.
COLONY_API std::vector<float> skyStrandPlay(const SkyRocks& rocks, const SkyStrand& strand);

}  // namespace colony
