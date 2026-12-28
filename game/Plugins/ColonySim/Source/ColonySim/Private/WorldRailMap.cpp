#include "ColonySim/WorldRailMap.h"

#include "ColonySim/World.h"

#include <cstddef>
#include <cstdlib>
#include <map>
#include <vector>

namespace colony {

WorldRailPoint worldRailSign(const World& world, int tile) {
    return WorldRailPoint{static_cast<float>(world.tileX(tile)) + ((world.tileY(tile) & 1) != 0 ? 1.0f : 0.5f),
                          0.5773503f + static_cast<float>(world.tileY(tile)) * 0.8660254f - kWorldRailLift};
}

std::vector<std::vector<WorldRailPoint>> worldRailCurves(const World& world) {
    std::map<int, std::vector<int>> joins;  // in tile order: the same picture every time
    for (const WorldRail& r : world.rails()) {
        if (std::abs(world.tileX(r.tileA) - world.tileX(r.tileB)) <= 1) {  // not across the map's seam
            joins[r.tileA].push_back(r.tileB);
            joins[r.tileB].push_back(r.tileA);
        }
    }
    const auto mid = [](WorldRailPoint a, WorldRailPoint b) { return WorldRailPoint{0.5f * (a.x + b.x), 0.5f * (a.y + b.y)}; };
    constexpr int kParts = 8;
    std::vector<std::vector<WorldRailPoint>> out;
    for (const auto& [tile, others] : joins) {
        const WorldRailPoint c = worldRailSign(world, tile);
        if (others.size() == 1) {
            const WorldRailPoint m = mid(c, worldRailSign(world, others[0]));
            std::vector<WorldRailPoint> line;
            for (int i = 0; i <= kParts / 2; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(kParts / 2);
                line.push_back(WorldRailPoint{c.x + (m.x - c.x) * t, c.y + (m.y - c.y) * t});
            }
            out.push_back(std::move(line));
            continue;
        }
        // The first is a branch's own way in; the rest bend off it.
        for (size_t k = 1; k < others.size(); ++k) {
            const WorldRailPoint a = mid(c, worldRailSign(world, others[0]));
            const WorldRailPoint b = mid(c, worldRailSign(world, others[k]));
            std::vector<WorldRailPoint> line;
            for (int i = 0; i <= kParts; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(kParts);
                const float u = 1.0f - t;
                line.push_back(WorldRailPoint{u * u * a.x + 2.0f * u * t * c.x + t * t * b.x, u * u * a.y + 2.0f * u * t * c.y + t * t * b.y});
            }
            out.push_back(std::move(line));
        }
    }
    return out;
}

}  // namespace colony
