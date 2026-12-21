// Crop fields round settlements (docs/design/coast-farms.md), laid out by the TerrainRules "farms" numbers.
#include "ColonySim/Farmland.h"

#include "ColonySim/Map.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace colony {

namespace {

bool farmOverlaps(const CellRect& a, const CellRect& b, int pad) {
    return a.minX < b.minX + b.sizeX + pad && b.minX < a.minX + a.sizeX + pad && a.minY < b.minY + b.sizeY + pad &&
           b.minY < a.minY + a.sizeY + pad;
}

}  // namespace

std::vector<FarmField> planFarmFields(const Map& map, const CellRect& base, const TerrainRules& rules, float temperatureC,
                                      uint64_t seed, const std::function<bool(CellPos)>& good,
                                      const std::function<bool(const std::string&)>& known) {
    std::vector<FarmField> fields;
    std::vector<const TerrainRules::FarmCrop*> crops;
    float total = 0.0f;
    for (const TerrainRules::FarmCrop& c : rules.farmCrops) {
        if (c.weight > 0.0f && temperatureC >= c.minTempC && temperatureC <= c.maxTempC && known(c.plant)) {
            crops.push_back(&c);
            total += c.weight;
        }
    }
    if (crops.empty() || rules.farmMaxFields <= 0 || rules.farmRingM <= 0.0f) {
        return fields;
    }
    Rng rng(seed, 23);
    const int gap = static_cast<int>(std::lround(rules.farmGapM));
    const int ring = static_cast<int>(std::lround(rules.farmRingM));
    const int path = static_cast<int>(std::lround(rules.farmPathM));
    const int minSide = static_cast<int>(std::lround(rules.farmFieldMinM));
    const int maxSide = static_cast<int>(std::lround(rules.farmFieldMaxM));
    const int margin = 8;  // the map edge stays free for caravans
    const int tries = rules.farmMaxFields * 24;
    for (int t = 0; t < tries && static_cast<int>(fields.size()) < rules.farmMaxFields; ++t) {
        // Nearer bands first: the distance out grows with the attempts.
        const int band = std::min(ring, gap + (ring * t) / std::max(1, tries / 2));
        const int w = minSide + static_cast<int>(rng.below(static_cast<uint32_t>(maxSide - minSide + 1)));
        const int h = minSide + static_cast<int>(rng.below(static_cast<uint32_t>(maxSide - minSide + 1)));
        const int out = gap + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, band - gap + 1))));
        const int side = static_cast<int>(rng.below(4));
        const int alongSpan = (side < 2 ? base.sizeX : base.sizeY) + 2 * out;
        const int along = static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, alongSpan)))) - out;
        CellRect r{0, 0, w, h, 0};
        switch (side) {
            case 0: r.minX = base.minX + along; r.minY = base.minY + base.sizeY + out; break;   // north
            case 1: r.minX = base.minX + along; r.minY = base.minY - out - h; break;            // south
            case 2: r.minX = base.minX + base.sizeX + out; r.minY = base.minY + along; break;   // east
            default: r.minX = base.minX - out - w; r.minY = base.minY + along; break;           // west
        }
        if (r.minX < margin || r.minY < margin || r.minX + w > map.width() - margin || r.minY + h > map.height() - margin) {
            continue;
        }
        if (farmOverlaps(r, base, gap) || std::any_of(fields.begin(), fields.end(), [&](const FarmField& f) {
                return farmOverlaps(r, f.rect, path + 2);
            })) {
            continue;
        }
        int fine = 0;
        float lo = 1.0e9f;
        float hi = -1.0e9f;
        for (int y = r.minY; y < r.minY + h; ++y) {
            for (int x = r.minX; x < r.minX + w; ++x) {
                const CellPos c{x, y, 0};
                if (good(c)) {
                    ++fine;
                    lo = std::min(lo, map.groundHeight(c));
                    hi = std::max(hi, map.groundHeight(c));
                }
            }
        }
        if (static_cast<float>(fine) < rules.farmMinFill * static_cast<float>(w * h) ||
            hi - lo > rules.farmMaxGrade * static_cast<float>(std::max(w, h))) {
            continue;
        }
        FarmField f;
        f.rect = r;
        if (rng.unit() >= rules.farmFallowChance) {
            float pick = rng.unit() * total;
            f.plant = crops.back()->plant;
            for (const TerrainRules::FarmCrop* c : crops) {
                if (pick < c->weight) {
                    f.plant = c->plant;
                    break;
                }
                pick -= c->weight;
            }
            f.growth = rng.range(rules.farmGrowthMin, rules.farmGrowthMax);
        }
        f.fence = rng.unit() < rules.farmFenceChance;
        // The gate and the stack sit on the side facing the base, in the middle.
        const int mx = r.minX + w / 2;
        const int my = r.minY + h / 2;
        switch (side) {
            case 0: f.gate = {mx, r.minY - 1, 0}; break;
            case 1: f.gate = {mx, r.minY + h, 0}; break;
            case 2: f.gate = {r.minX - 1, my, 0}; break;
            default: f.gate = {r.minX + w, my, 0}; break;
        }
        f.stack = !f.plant.empty() && rng.unit() < rules.farmStackChance;
        // One step from the gate toward the base, one to the side: off the fence line and the gate's way.
        const int stepX = side == 2 ? -1 : side == 3 ? 1 : 0;
        const int stepY = side == 0 ? -1 : side == 1 ? 1 : 0;
        f.stackCell = {f.gate.x + stepX + (side < 2 ? 1 : 0), f.gate.y + stepY + (side < 2 ? 0 : 1), 0};
        fields.push_back(f);
    }
    return fields;
}

}  // namespace colony
