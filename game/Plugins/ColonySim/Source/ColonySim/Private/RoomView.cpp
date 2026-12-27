#include "ColonySim/RoomView.h"

#include "ColonySim/Map.h"
#include "ColonySim/PitchedRoofs.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace colony {

bool coveredOver(const Map& map, CellPos c) {
    if (!map.inBounds(c)) {
        return false;
    }
    return map.roof(c) == Roof::Thin || (c.level + 1 < Map::kLevels && map.upperFloor(CellPos{c.x, c.y, c.level + 1}));
}

std::vector<CellPos> buildingAround(const Map& map, const PitchedRoofs& roofs, CellPos at, size_t cap) {
    std::vector<CellPos> out;
    if (!coveredOver(map, at)) {
        return out;
    }
    std::unordered_set<int> seen;
    out.push_back(at);
    seen.insert(map.index(at));
    for (size_t i = 0; i < out.size() && out.size() < cap; ++i) {
        const CellPos c = out[i];
        for (int k = 0; k < 4; ++k) {
            constexpr int dx[4] = {1, -1, 0, 0};
            constexpr int dy[4] = {0, 0, 1, -1};
            const CellPos n{c.x + dx[k], c.y + dy[k], c.level};
            if (coveredOver(map, n) && seen.insert(map.index(n)).second) {
                out.push_back(n);
            }
        }
    }
    // Walls no ceiling was laid over: the ceiling is drawn over them all the same.
    const size_t covered = out.size();
    for (size_t i = 0; i < covered; ++i) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const CellPos n{out[i].x + dx, out[i].y + dy, out[i].level};
                if (map.inBounds(n) && seen.count(map.index(n)) == 0 && roofs.wallAt(n)) {
                    seen.insert(map.index(n));
                    out.push_back(n);
                }
            }
        }
    }
    return out;
}

std::vector<CellPos> wallsBetween(const Map& map, const PitchedRoofs& roofs, RoomEye eye, RoomEye feet, int level) {
    std::vector<CellPos> out;
    const float ax = feet.x - eye.x;
    const float ay = feet.y - eye.y;
    const float flat = std::sqrt(ax * ax + ay * ay);
    if (flat < 0.2f) {
        return out;  // straight from above: no wall in the way
    }
    const float sx = -ay / flat * 0.8f;
    const float sy = ax / flat * 0.8f;
    const RoomEye targets[4] = {
        {feet.x, feet.y, feet.z + 1.7f}, {feet.x, feet.y, feet.z + 0.2f}, {feet.x + sx, feet.y + sy, feet.z + 1.0f}, {feet.x - sx, feet.y - sy, feet.z + 1.0f}};
    for (const RoomEye& t : targets) {
        const float dx = t.x - eye.x;
        const float dy = t.y - eye.y;
        const float dz = t.z - eye.z;
        const int steps = std::max(1, static_cast<int>(std::ceil(std::sqrt(dx * dx + dy * dy) / 0.1f)));
        for (int i = 0; i <= steps; ++i) {
            const float s = static_cast<float>(i) / static_cast<float>(steps);
            const float x = eye.x + dx * s;
            const float y = eye.y + dy * s;
            const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), level};
            if (!map.inBounds(c)) {
                continue;
            }
            // A hand's breadth round the wall itself (it stands in the middle of its cell), or a line past its end would open it.
            const float ox = std::abs(x - (static_cast<float>(c.x) + 0.5f));
            const float oy = std::abs(y - (static_cast<float>(c.y) + 0.5f));
            if (std::min(ox, oy) > 0.2f || eye.z + dz * s > map.heightAt(x, y, level) + Map::kLevelHeightM) {
                continue;
            }
            // The wall somebody stands at the foot of, or in the doorway of, hides nothing of them.
            const bool own = c.x == static_cast<int>(std::floor(feet.x)) && c.y == static_cast<int>(std::floor(feet.y));
            if (!own && std::find_if(out.begin(), out.end(), [&](const CellPos& w) { return w.x == c.x && w.y == c.y; }) == out.end() && roofs.wallAt(c)) {
                out.push_back(c);
            }
        }
    }
    return out;
}

}  // namespace colony
