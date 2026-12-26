#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Grid.h"
#include "ColonySim/TerrainRules.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class Map;

// A crop field round a settlement (docs/design/coast-farms.md): a rectangle of the plant sown at one growth, or left
// fallow, with an optional fence one cell outside it and its gate on the side facing the base.
struct FarmField {
    CellRect rect;
    std::string plant;  // a Plants def; empty when fallow
    float growth = 0.0f;
    bool fence = false;
    CellPos gate;          // the fence's gate cell (when fenced)
    bool stack = false;    // a harvested stack by the gate
    CellPos stackCell;
};

// Lays out fields in a band round `base` by TerrainRules "farms": on open level ground that `good` accepts (soil, no
// building, rock or ore), crops that suit `temperatureC`, `known` filtering out plants the defs lack. Pure: the same
// inputs give the same fields.
COLONY_API std::vector<FarmField> planFarmFields(const Map& map, const CellRect& base, const TerrainRules& rules, float temperatureC,
                                                 uint64_t seed, const std::function<bool(CellPos)>& good,
                                                 const std::function<bool(const std::string&)>& known);

}  // namespace colony
