#include "ColonySim/FireSolids.h"

#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Doors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Windows.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// A door's opening, metres: what is above it is wall (the drawn door frames).
constexpr float kFireDoorHeadM = 2.15f;
constexpr float kFireRoofThickM = 0.16f;

void fireBox(std::vector<FireBlock>& out, float x0, float y0, float x1, float y1, float z0, float z1) {
    if (x1 - x0 < 0.01f || y1 - y0 < 0.01f || z1 - z0 < 0.01f) {
        return;
    }
    FireBlock b;
    b.corners = 4;
    b.x[0] = x0; b.y[0] = y0;
    b.x[1] = x1; b.y[1] = y0;
    b.x[2] = x1; b.y[2] = y1;
    b.x[3] = x0; b.y[3] = y1;
    b.zMin = z0;
    b.zMax = z1;
    out.push_back(b);
}

// What a cell is to the fire: nothing, a piece of a wall's run (door and window too), or full rock.
enum class FireSolidCell : uint8_t { Open, Wall, Rock };

struct FireWall {
    FireSolidCell kind = FireSolidCell::Open;
    float thick = 1.0f;
    float gapLow = 0.0f;   // the hole in it, metres over its floor; none when gapHigh is 0
    float gapHigh = 0.0f;
};

FireWall fireWallAt(const Sim& sim, const WindowNumbers& windows, CellPos c) {
    const Map& map = sim.map();
    FireWall w;
    if (!map.inBounds(c)) {
        return w;
    }
    if (map.terrain(c) == Terrain::Rock) {
        w.kind = FireSolidCell::Rock;
        return w;
    }
    const Entity building = map.buildingAt(c);
    const entt::registry& reg = sim.things().registry();
    if (building == kNoEntity || !reg.valid(building) || !reg.all_of<Thing>(building)) {
        return w;
    }
    const Door* door = reg.try_get<Door>(building);
    const Window* window = reg.try_get<Window>(building);
    if (door == nullptr && window == nullptr && map.obstacleDm(c) != kObstacleTallDm) {
        return w;  // lower things stand there with their own shape (SolidLayer)
    }
    const Def& def = sim.defs().get(reg.get<Thing>(building).def);
    w.kind = FireSolidCell::Wall;
    w.thick = def.has("visual.link") || door != nullptr ? std::clamp(static_cast<float>(def.number("visual.link.thickness", 0.25)), 0.1f, 1.0f) : 1.0f;
    if (door != nullptr && door->open) {
        w.gapHigh = kFireDoorHeadM;
    }
    if (window != nullptr && window->broken) {
        w.gapLow = 0.1f * static_cast<float>(windows.sillDm);
        w.gapHigh = 0.1f * static_cast<float>(windows.lintelDm);
    }
    return w;
}

}  // namespace

void fireBlocks(const Sim& sim, float x, float y, float reach, int level, std::vector<FireBlock>& out) {
    out.clear();
    const Map& map = sim.map();
    const WindowNumbers windows = WindowNumbers::read(sim.defs());
    const int x0 = static_cast<int>(std::floor(x - reach));
    const int x1 = static_cast<int>(std::floor(x + reach));
    const int y0 = static_cast<int>(std::floor(y - reach));
    const int y1 = static_cast<int>(std::floor(y + reach));
    std::vector<int> seen;
    const int top = std::min(level + 1, Map::kLevels - 1);  // the floor above, for flames out of a window
    for (int l = std::max(level, 0); l <= top; ++l) {
        for (int cy = y0; cy <= y1; ++cy) {
            for (int cx = x0; cx <= x1; ++cx) {
                const CellPos c{cx, cy, l};
                if (!map.inBounds(c) || (l > level && !map.hasUpperChunk(c))) {
                    continue;
                }
                const float floor = map.groundHeight(c);
                const float fx = static_cast<float>(cx);
                const float fy = static_cast<float>(cy);
                const FireWall w = fireWallAt(sim, windows, c);
                if (w.kind == FireSolidCell::Rock) {
                    fireBox(out, fx, fy, fx + 1.0f, fy + 1.0f, floor - 0.5f, floor + map.rockHeight(c));
                } else if (w.kind == FireSolidCell::Wall) {
                    const float half = 0.5f * w.thick;
                    const auto slab = [&](float ax, float ay, float bx, float by) {
                        if (w.gapHigh <= 0.0f) {
                            fireBox(out, ax, ay, bx, by, floor - 0.3f, floor + Map::kLevelHeightM);
                            return;
                        }
                        fireBox(out, ax, ay, bx, by, floor - 0.3f, floor + w.gapLow);
                        fireBox(out, ax, ay, bx, by, floor + w.gapHigh, floor + Map::kLevelHeightM);
                    };
                    // From its middle to every neighbour that goes on with it, as walls are drawn.
                    const auto on = [&](int dx, int dy) { return fireWallAt(sim, windows, CellPos{cx + dx, cy + dy, l}).kind != FireSolidCell::Open; };
                    if (w.thick >= 0.99f) {
                        slab(fx, fy, fx + 1.0f, fy + 1.0f);
                    } else {
                        const float mx = fx + 0.5f;
                        const float my = fy + 0.5f;
                        const bool west = on(-1, 0);
                        const bool east = on(1, 0);
                        const bool south = on(0, -1);
                        const bool north = on(0, 1);
                        const bool along = west || east || !(south || north);
                        if (along) {
                            slab(west || !east ? fx : mx - half, my - half, east || !west ? fx + 1.0f : mx + half, my + half);
                        }
                        if (south || north) {
                            slab(mx - half, south || along ? (south ? fy : my) : fy, mx + half, north || along ? (north ? fy + 1.0f : my) : fy + 1.0f);
                        }
                    }
                }
                const Roof roof = map.roof(c);
                if (roof != Roof::None && w.kind != FireSolidCell::Rock) {
                    // Rock over a cave is thick; a room's roof is a slab where its walls end.
                    fireBox(out, fx, fy, fx + 1.0f, fy + 1.0f, floor + Map::kLevelHeightM, floor + Map::kLevelHeightM + (roof == Roof::Thick ? 6.0f : kFireRoofThickM));
                }
                const std::vector<int>& plates = map.solids().platesInCell(c);
                seen.insert(seen.end(), plates.begin(), plates.end());
                if (plates.empty() && w.kind == FireSolidCell::Open && map.obstacleDm(c) > 0) {
                    // Low cover without a shape of its own (sandbags): as high as it covers.
                    fireBox(out, fx + 0.05f, fy + 0.05f, fx + 0.95f, fy + 0.95f, floor - 0.3f, floor + 0.1f * static_cast<float>(map.obstacleDm(c)));
                }
                if (l == 0) {
                    float tx = 0.0f;
                    float ty = 0.0f;
                    float radius = 0.0f;
                    float height = 0.0f;
                    if (sim.plants().has(c) && sim.plants().trunkOf(c, tx, ty, radius, height) && radius > 0.08f) {
                        const float base = map.heightAt(tx, ty);
                        const float r = radius * 0.89f;  // a square as big as the round trunk
                        fireBox(out, tx - r, ty - r, tx + r, ty + r, base - 0.3f, base + height);
                    }
                }
            }
        }
    }
    std::sort(seen.begin(), seen.end());
    seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
    for (const int index : seen) {
        const SolidPlate& plate = map.solids().plate(index);
        if (plate.corners < 3 || plate.zMax - plate.zMin < 0.12f) {
            continue;  // a mat or a sheet: nothing the gas would notice
        }
        const float mx = 0.5f * (plate.minX + plate.maxX);
        const float my = 0.5f * (plate.minY + plate.maxY);
        const CellPos under{static_cast<int>(std::floor(mx)), static_cast<int>(std::floor(my)), plate.level};
        const float floor = map.inBounds(under) ? map.groundHeight(under) : 0.0f;
        FireBlock b;
        b.corners = plate.corners;
        b.x = plate.x;
        b.y = plate.y;
        b.zMin = floor + plate.zMin;
        b.zMax = floor + plate.zMax;
        out.push_back(b);
    }
}

uint64_t fireBlocksKey(const Sim& sim, float x, float y, float reach, int level) {
    const Map& map = sim.map();
    const entt::registry& reg = sim.things().registry();
    uint64_t key = map.solids().changes() * 1099511628211ull;
    for (int cy = static_cast<int>(std::floor(y - reach)); cy <= static_cast<int>(std::floor(y + reach)); ++cy) {
        for (int cx = static_cast<int>(std::floor(x - reach)); cx <= static_cast<int>(std::floor(x + reach)); ++cx) {
            const CellPos c{cx, cy, level};
            if (!map.inBounds(c)) {
                continue;
            }
            uint64_t here = map.obstacleDm(c) + (map.terrain(c) == Terrain::Rock ? 512u : 0u) + (map.roof(c) != Roof::None ? 1024u : 0u);
            const Entity building = map.buildingAt(c);
            if (building != kNoEntity && reg.valid(building)) {
                const Door* door = reg.try_get<Door>(building);
                const Window* window = reg.try_get<Window>(building);
                here += (door != nullptr && door->open ? 2048u : 0u) + (window != nullptr && window->broken ? 4096u : 0u);
            }
            key = (key ^ here) * 1099511628211ull;
        }
    }
    return key;
}

// How high the ground of a net is in the middle of column (x, y) of a box `n` cells wide.
static float fireGroundAt(const std::vector<float>& ground, int net, int n, int x, int y) {
    const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(n) * static_cast<float>(net - 1);
    const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(n) * static_cast<float>(net - 1);
    const int i = std::min(static_cast<int>(u), net - 2);
    const int j = std::min(static_cast<int>(v), net - 2);
    const auto at = [&](int a, int b) { return ground[static_cast<size_t>(b) * static_cast<size_t>(net) + static_cast<size_t>(a)]; };
    const float a = u - static_cast<float>(i);
    const float b = v - static_cast<float>(j);
    return (at(i, j) * (1.0f - a) + at(i + 1, j) * a) * (1.0f - b) + (at(i, j + 1) * (1.0f - a) + at(i + 1, j + 1) * a) * b;
}

// The blocks into a box of `n` x `n` x `tall` cells whose column (x, y) begins at lowOf(x, y).
template <typename LowOf>
static void fireBlocksInto(const std::vector<FireBlock>& blocks, float lowX, float lowY, float cell, int n, int tall, const LowOf& lowOf,
                           std::vector<uint8_t>& out) {
    const size_t side = static_cast<size_t>(n);
    for (const FireBlock& b : blocks) {
        // Its sides as lines, and how thin it is: thinner than a cell it is made one thick, or the gas would slip through.
        std::array<float, kSolidMaxCorners> nx{};
        std::array<float, kSolidMaxCorners> ny{};
        std::array<float, kSolidMaxCorners> far{};
        float thin = 1.0e9f;
        float minX = 1.0e9f;
        float maxX = -1.0e9f;
        float minY = 1.0e9f;
        float maxY = -1.0e9f;
        int sides = 0;
        for (size_t i = 0; i < b.corners; ++i) {
            const size_t j = (i + 1) % b.corners;
            minX = std::min(minX, b.x[i]);
            maxX = std::max(maxX, b.x[i]);
            minY = std::min(minY, b.y[i]);
            maxY = std::max(maxY, b.y[i]);
            const float ex = b.x[j] - b.x[i];
            const float ey = b.y[j] - b.y[i];
            const float len = std::sqrt(ex * ex + ey * ey);
            if (len < 1.0e-4f) {
                continue;
            }
            const size_t s = static_cast<size_t>(sides++);
            nx[s] = ey / len;
            ny[s] = -ex / len;
            far[s] = b.x[i] * nx[s] + b.y[i] * ny[s];
            float deepest = 0.0f;
            for (size_t k = 0; k < b.corners; ++k) {
                deepest = std::max(deepest, far[s] - (b.x[k] * nx[s] + b.y[k] * ny[s]));
            }
            thin = std::min(thin, deepest);
        }
        const float fat = std::max(0.0f, 0.5f * (1.05f * cell - thin));
        float z0 = b.zMin;
        float z1 = b.zMax;
        if (z1 - z0 < 1.05f * cell) {
            const float mid = 0.5f * (z0 + z1);
            z0 = mid - 0.525f * cell;
            z1 = mid + 0.525f * cell;
        }
        const auto first = [&](float v, float low, int most) { return std::clamp(static_cast<int>(std::ceil((v - low) / cell - 0.5f)), 0, most); };
        const int ax = first(minX - fat, lowX, n);
        const int bx = first(maxX + fat, lowX, n);
        const int ay = first(minY - fat, lowY, n);
        const int by = first(maxY + fat, lowY, n);
        for (int y = ay; y < by; ++y) {
            for (int x = ax; x < bx; ++x) {
                const float px = lowX + (static_cast<float>(x) + 0.5f) * cell;
                const float py = lowY + (static_cast<float>(y) + 0.5f) * cell;
                bool in = true;
                for (int s = 0; s < sides && in; ++s) {
                    const size_t k = static_cast<size_t>(s);
                    in = px * nx[k] + py * ny[k] - far[k] <= fat;
                }
                if (!in) {
                    continue;
                }
                const float low = lowOf(x, y);
                const int az = first(z0, low, tall);
                const int bz = first(z1, low, tall);
                for (int z = az; z < bz; ++z) {
                    out[(static_cast<size_t>(z) * side + static_cast<size_t>(y)) * side + static_cast<size_t>(x)] = 255;
                }
            }
        }
    }
}

void fireCells(const std::vector<FireBlock>& blocks, const std::vector<float>& ground, int net, float lowX, float lowY, float lowZ,
               float cell, int n, std::vector<uint8_t>& out) {
    const size_t side = static_cast<size_t>(n);
    out.assign(side * side * side, 0);
    // The ground: a column at a time, between the net's corners.
    if (net >= 2 && ground.size() >= static_cast<size_t>(net) * static_cast<size_t>(net)) {
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                const float h = fireGroundAt(ground, net, n, x, y);
                const int full = std::clamp(static_cast<int>(std::floor((h - lowZ) / cell + 0.5f)), 0, n);
                for (int z = 0; z < full; ++z) {
                    out[(static_cast<size_t>(z) * side + static_cast<size_t>(y)) * side + static_cast<size_t>(x)] = 255;
                }
            }
        }
    }
    fireBlocksInto(blocks, lowX, lowY, cell, n, n, [lowZ](int, int) { return lowZ; }, out);
}

FireGround fireCellsOver(const std::vector<FireBlock>& blocks, const std::vector<float>& ground, int net, float lowX, float lowY, float cell,
                         int n, int high, std::vector<uint8_t>& out) {
    FireGround about;
    const size_t floor = static_cast<size_t>(n) * static_cast<size_t>(n);
    out.assign(floor * static_cast<size_t>(high), 0);
    if (net < 2 || ground.size() < static_cast<size_t>(net) * static_cast<size_t>(net)) {
        return about;
    }
    fireBlocksInto(blocks, lowX, lowY, cell, n, high, [&](int x, int y) { return fireGroundAt(ground, net, n, x, y); }, out);
    const auto [least, most] = std::minmax_element(ground.begin(), ground.end());
    about.low = *least;
    about.span = std::max(0.05f, *most - *least);
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            const float share = std::clamp((fireGroundAt(ground, net, n, x, y) - about.low) / about.span, 0.0f, 1.0f);
            const int step = static_cast<int>(share * 102.0f + 0.5f);
            for (size_t i = static_cast<size_t>(y) * static_cast<size_t>(n) + static_cast<size_t>(x); i < out.size(); i += floor) {
                out[i] = static_cast<uint8_t>(out[i] > 127 ? 153 + step : step);
            }
        }
    }
    return about;
}
    const auto [least, most] = std::minmax_element(ground.begin(), ground.end());
    out.low = *least;
    out.span = std::max(0.05f, *most - *least);
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            const float share = std::clamp((fireGroundAt(ground, net, n, x, y) - out.low) / out.span, 0.0f, 1.0f);
            const int step = static_cast<int>(share * 102.0f + 0.5f);
            for (size_t i = static_cast<size_t>(y) * static_cast<size_t>(n) + static_cast<size_t>(x); i < cells.size(); i += floor) {
                cells[i] = static_cast<uint8_t>(cells[i] > 127 ? 153 + step : step);
            }
        }
    }
    return out;
}

}  // namespace colony
