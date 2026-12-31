// Real rock on the ceilings and floors of what is dug out under a mountain (docs/design/cave-kit.md "Dug rock").
#include "ColonySim/DugRock.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/ProcDress.h"
#include "ColonySim/Random.h"
#include "ColonySim/TerrainDress.h"
#include "TerrainField.h"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace colony {

namespace {

constexpr int kDugBlock = 2;        // cells: one ceiling and one floor piece for every such square with something dug in it
constexpr float kDugTurn = 180.0f / std::numbers::pi_v<float>;
constexpr float kDugOutM = 0.15f;   // a ceiling piece shows this far out of a tunnel's mouth at most
constexpr float kDugSteepest = 0.6f;

bool dugOpen(const Map& map, int x, int y) {
    const CellPos c{x, y};
    return map.onGround(c) && map.terrain(c) != Terrain::Rock && map.roof(c) == Roof::Thick;
}

bool dugMass(const Map& map, int x, int y) {
    const CellPos c{x, y};
    return !map.onGround(c) || map.terrain(c) == Terrain::Rock || map.roof(c) == Roof::Thick;
}

// The floor under a piece as one tilted plane: z = z0 + gx * (x - cx) + gy * (y - cy).
struct DugPlane {
    float cx = 0.0f, cy = 0.0f, z0 = 0.0f, gx = 0.0f, gy = 0.0f;
    float at(float x, float y) const { return z0 + gx * (x - cx) + gy * (y - cy); }
};

DugPlane dugPlane(const Map& map, float cx, float cy) {
    DugPlane p{cx, cy, 0.0f, 0.0f, 0.0f};
    // Over the corners of the dug cells within reach.
    const int ix = static_cast<int>(std::floor(cx)), iy = static_cast<int>(std::floor(cy));
    float n = 0, sx = 0, sy = 0, sz = 0, xx = 0, yy = 0, xy = 0, xz = 0, yz = 0;
    for (int y = iy - 1; y <= iy + 1; ++y) {
        for (int x = ix - 1; x <= ix + 1; ++x) {
            if (!dugOpen(map, x, y)) {
                continue;
            }
            for (int k = 0; k < 4; ++k) {
                const float px = static_cast<float>(x + k % 2), py = static_cast<float>(y + k / 2);
                const float u = px - cx, v = py - cy, z = map.landHeight(px, py);
                n += 1.0f;
                sx += u;
                sy += v;
                sz += z;
                xx += u * u;
                yy += v * v;
                xy += u * v;
                xz += u * z;
                yz += v * z;
            }
        }
    }
    if (n < 1.0f) {
        p.z0 = map.landHeight(cx, cy);
        return p;
    }
    const float mx = sx / n, my = sy / n, mz = sz / n;
    const float cxx = xx / n - mx * mx, cyy = yy / n - my * my, cxy = xy / n - mx * my;
    const float cxz = xz / n - mx * mz, cyz = yz / n - my * mz;
    const float det = cxx * cyy - cxy * cxy;
    if (det > 1e-4f) {
        p.gx = std::clamp((cxz * cyy - cyz * cxy) / det, -kDugSteepest, kDugSteepest);
        p.gy = std::clamp((cyz * cxx - cxz * cxy) / det, -kDugSteepest, kDugSteepest);
    }
    p.z0 = mz - p.gx * mx - p.gy * my;
    return p;
}

// Turns a piece to lie along the plane.
void dugLay(ProcPiece& p, const DugPlane& plane, float yawDeg) {
    const float a = yawDeg / kDugTurn;
    const float u = plane.gx * std::cos(a) + plane.gy * std::sin(a), v = plane.gy * std::cos(a) - plane.gx * std::sin(a);
    p.yawDeg = yawDeg;
    p.rollDeg = -std::atan(u) * kDugTurn;
    p.leanDeg = std::atan2(v, std::sqrt(1.0f + u * u)) * kDugTurn;
}

struct DugWork {
    const Map& map;
    const TerrainDress* terrain;
    const DugRockRules& r;
    const std::vector<uint8_t>& has;
    const std::vector<uint16_t>& kinds;
    uint64_t seed;
    std::vector<ProcPiece>& out;

    uint8_t hasAt(int x, int y) const {
        const CellPos c{x, y};
        return map.onGround(c) && !has.empty() ? has[static_cast<size_t>(map.index(c))] : uint8_t{0};
    }
    bool mine(int x, int y) const { return dugOpen(map, x, y) && (hasAt(x, y) & DugRockHas::kCave) == 0; }
    bool near(float x, float y, float reach, uint8_t what) const {
        for (int v = static_cast<int>(std::floor(y - reach)); v <= static_cast<int>(std::floor(y + reach)); ++v) {
            for (int u = static_cast<int>(std::floor(x - reach)); u <= static_cast<int>(std::floor(x + reach)); ++u) {
                if ((hasAt(u, v) & what) != 0) {
                    return true;
                }
            }
        }
        return false;
    }

    ProcPiece piece(uint16_t kind, float x, float y, Rng& rng, float damp) const {
        ProcPiece p;
        p.kind = kind;
        p.flags = static_cast<uint8_t>(rng.below(2));
        p.x = x;
        p.y = y;
        p.wet = static_cast<uint8_t>(20.0f + 170.0f * damp);
        p.weather = 40;
        p.tint = static_cast<uint8_t>(96 + rng.below(64));
        return p;
    }

    // How a ceiling piece's height may be stretched at a spot (0: it doesn't fit), so that it hangs over everybody's head,
    // stays inside the mountain and doesn't stick out of a tunnel's mouth.
    float ceilingFit(const DugPlane& plane, float yawDeg, float size, float head) const {
        const float a = yawDeg / kDugTurn, c = std::cos(a), s = std::sin(a);
        const float half = 0.5f * r.pieceM * size;
        float tall = 1.2f;
        constexpr int kSteps = 6;
        for (int j = 0; j <= kSteps; ++j) {
            for (int i = 0; i <= kSteps; ++i) {
                const float u = (2.0f * static_cast<float>(i) / kSteps - 1.0f) * half, v = (2.0f * static_cast<float>(j) / kSteps - 1.0f) * half;
                const float x = plane.cx + u * c - v * s, y = plane.cy + u * s + v * c;
                const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
                if (!dugMass(map, ix, iy)) {
                    // Open land: only a hand past the rock's edge.
                    float past = 1.0f;
                    past = dugMass(map, ix - 1, iy) ? std::min(past, x - static_cast<float>(ix)) : past;
                    past = dugMass(map, ix + 1, iy) ? std::min(past, static_cast<float>(ix + 1) - x) : past;
                    past = dugMass(map, ix, iy - 1) ? std::min(past, y - static_cast<float>(iy)) : past;
                    past = dugMass(map, ix, iy + 1) ? std::min(past, static_cast<float>(iy + 1) - y) : past;
                    if (past > kDugOutM) {
                        return 0.0f;
                    }
                    continue;
                }
                if (!map.onGround({ix, iy})) {
                    continue;
                }
                const float flat = plane.at(x, y) + Map::kRockBlockM;
                const float top = terrain != nullptr ? terrain->rockTop(map, x, y) : map.groundHeight({ix, iy}) + map.rockHeight({ix, iy});
                tall = std::min(tall, (top - 0.03f - flat) / r.highM);
                if (map.terrain({ix, iy}) != Terrain::Rock) {
                    tall = std::min(tall, (flat - map.landHeight(x, y) - head) / r.planeM);
                }
                if (tall < 0.3f) {
                    return 0.0f;
                }
            }
        }
        return tall;
    }

    void ceiling(float cx, float cy, Rng rng, float patch, float damp) const {
        const size_t n = r.ceilings.size();
        // The same sort of rock over a stretch, another now and then.
        const size_t main = std::min(n - 1, static_cast<size_t>(patch * static_cast<float>(n)));
        const size_t pick = rng.unit() < 0.7f ? main : rng.below(static_cast<uint32_t>(n));
        ProcPiece p = piece(kinds[pick], cx, cy, rng, damp);
        const float yaw = rng.unit() * 360.0f, size = rng.range(0.95f, 1.15f), deep = rng.range(0.8f, 1.2f);
        // Away from the open, where it would stick out.
        float ox = 0.0f, oy = 0.0f;
        for (int v = -3; v <= 3; ++v) {
            for (int u = -3; u <= 3; ++u) {
                const int x = static_cast<int>(std::floor(cx)) + u, y = static_cast<int>(std::floor(cy)) + v;
                if (!dugMass(map, x, y)) {
                    ox += static_cast<float>(u);
                    oy += static_cast<float>(v);
                }
            }
        }
        const float away = std::hypot(ox, oy);
        for (const float small : {1.0f, 0.82f, 0.66f, 0.5f}) {
            for (const float back : {0.0f, 0.5f, 1.0f}) {
                if (back > 0.0f && away < 0.5f) {
                    break;
                }
                p.x = cx - (away < 0.5f ? 0.0f : ox / away * back);
                p.y = cy - (away < 0.5f ? 0.0f : oy / away * back);
                if (!map.inBounds({static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0})) {
                    continue;  // off the map: a piece is shown or hidden by the cell it lies in
                }
                const DugPlane plane = dugPlane(map, p.x, p.y);
                const float reach = 0.5f * r.pieceM * size * small;
                const float head = near(p.x, p.y, reach, DugRockHas::kTimber) ? r.mineHeadM : r.headM;
                const float most = ceilingFit(plane, yaw, size * small, head);
                if (most <= 0.0f) {
                    continue;
                }
                p.sx = p.sy = size * small;
                p.sz = std::min(deep, most);
                dugLay(p, plane, yaw);
                p.z = plane.z0 + Map::kRockBlockM - r.planeM * p.sz;
                p.hold = ProcPiece::Hold::Ceiling;
                out.push_back(p);
                return;
            }
        }
    }

    void floor(float cx, float cy, Rng rng, float patch, float damp) const {
        if (near(cx, cy, 0.5f * r.floorM, DugRockHas::kRail)) {
            return;  // sleepers and ballast lie there
        }
        const size_t n = r.floors.size();
        const size_t pick = std::min(n - 1, static_cast<size_t>(patch * static_cast<float>(n)));
        ProcPiece p = piece(kinds[r.ceilings.size() + pick], cx, cy, rng, damp);
        const DugPlane plane = dugPlane(map, cx, cy);
        dugLay(p, plane, rng.unit() * 360.0f);
        p.sx = p.sy = rng.range(0.92f, 1.15f);
        p.sz = r.floorUp;
        p.z = plane.z0 - 0.005f;
        p.hold = ProcPiece::Hold::DugFloor;
        out.push_back(p);
    }

    // What has crumbled off the walls round a cell, and loose stones.
    void crumbs(int x, int y) const {
        const size_t feet = r.ceilings.size() + r.floors.size(), stones = feet + r.feet.size();
        Rng rng(terrainSeed(seed ^ 0x6372756dULL, x, y));
        const auto set = [&](size_t kind, float px, float py, float yaw, float sx, float sy, float sz) {
            ProcPiece p = piece(kinds[kind], px, py, rng, 0.2f);
            dugLay(p, dugPlane(map, px, py), yaw);
            p.sx = sx;
            p.sy = sy;
            p.sz = sz;
            p.z = map.landHeight(px, py) - 0.01f;
            p.hold = ProcPiece::Hold::Cave;
            out.push_back(p);
        };
        for (const CellPos d : {CellPos{1, 0}, CellPos{-1, 0}, CellPos{0, 1}, CellPos{0, -1}}) {
            const bool want = rng.unit() < r.footChance;
            const float along = rng.range(-0.3f, 0.3f), wide = rng.range(0.55f, 0.85f), tall = rng.range(0.5f, 0.8f);
            const size_t kind = feet + (r.feet.empty() ? 0 : rng.below(static_cast<uint32_t>(r.feet.size())));
            const CellPos wall{x - d.x, y - d.y};
            if (!want || r.feet.empty() || !map.onGround(wall) || map.terrain(wall) != Terrain::Rock) {
                continue;
            }
            // Its back to the wall, on the scanned rock that stands a hand out of it; thin where the other wall is near.
            const bool narrow = map.onGround({x + d.x, y + d.y}) && map.terrain(CellPos{x + d.x, y + d.y}) == Terrain::Rock;
            const float px = static_cast<float>(x) + 0.5f - 0.32f * static_cast<float>(d.x) + along * static_cast<float>(d.y);
            const float py = static_cast<float>(y) + 0.5f - 0.32f * static_cast<float>(d.y) + along * static_cast<float>(d.x);
            set(kind, px, py, std::atan2(static_cast<float>(d.x), -static_cast<float>(d.y)) * kDugTurn, wide, narrow ? 0.2f : 0.42f, tall);
        }
        const bool loose = rng.unit() < r.pebbleChance;
        if (loose && !r.pebbles.empty()) {
            const size_t kind = stones + rng.below(static_cast<uint32_t>(r.pebbles.size()));
            const float px = static_cast<float>(x) + rng.range(0.2f, 0.8f), py = static_cast<float>(y) + rng.range(0.2f, 0.8f);
            set(kind, px, py, rng.unit() * 360.0f, rng.range(0.7f, 1.0f), rng.range(0.7f, 1.0f), rng.range(0.6f, 0.9f));
        }
    }
};

}  // namespace

DugRockRules readDugRock(const Def& caveRules, const Def& caveProps) {
    DugRockRules r;
    const nlohmann::json rules = nlohmann::json::parse(caveRules.json(), nullptr, false);
    const nlohmann::json props = nlohmann::json::parse(caveProps.json(), nullptr, false);
    if (rules.is_discarded() || props.is_discarded() || !rules.contains("dug") || !rules["dug"].is_object() || !props.contains("props")) {
        return r;
    }
    const nlohmann::json& dug = rules["dug"];
    const auto kinds = [&](const char* key, std::vector<std::pair<std::string, std::string>>& to) {
        for (const nlohmann::json& name : dug.value(key, nlohmann::json::array())) {
            for (const nlohmann::json& prop : props["props"]) {
                if (name.is_string() && prop.value("kind", "") == name.get<std::string>()) {
                    to.emplace_back(name.get<std::string>(), prop.value("meshPath", ""));
                    break;
                }
            }
        }
    };
    kinds("ceilings", r.ceilings);
    kinds("floors", r.floors);
    kinds("feet", r.feet);
    kinds("pebbles", r.pebbles);
    r.headM = dug.value("headM", r.headM);
    r.mineHeadM = dug.value("mineHeadM", r.mineHeadM);
    r.floorUp = dug.value("floorUp", r.floorUp);
    r.footChance = dug.value("footChance", r.footChance);
    r.pebbleChance = dug.value("pebbleChance", r.pebbleChance);
    r.dampM = dug.value("dampM", r.dampM);
    return r;
}

void dugRock(const Map& map, const TerrainDress* terrain, const DugRockRules& rules, const std::vector<uint8_t>& has, const std::vector<uint16_t>& kinds,
             uint64_t seed, int x0, int y0, int x1, int y1, std::vector<ProcPiece>& out) {
    if (!rules.on() || rules.floors.empty()) {
        return;
    }
    const DugWork w{map, terrain, rules, has, kinds, seed, out};
    for (int by = y0; by < y1; by += kDugBlock) {
        for (int bx = x0; bx < x1; bx += kDugBlock) {
            float sx = 0.0f, sy = 0.0f;
            int n = 0;
            for (int y = by; y < std::min(y1, by + kDugBlock); ++y) {
                for (int x = bx; x < std::min(x1, bx + kDugBlock); ++x) {
                    if (w.mine(x, y)) {
                        sx += static_cast<float>(x) + 0.5f;
                        sy += static_cast<float>(y) + 0.5f;
                        ++n;
                        w.crumbs(x, y);
                    }
                }
            }
            if (n == 0) {
                continue;
            }
            // In the middle of what is dug here, so a tunnel one cell wide has its rock too.
            Rng rng(terrainSeed(seed ^ 0x64756721ULL, bx, by));
            const float cx = sx / static_cast<float>(n) + rng.range(-0.2f, 0.2f), cy = sy / static_cast<float>(n) + rng.range(-0.2f, 0.2f);
            const float patch = terrainNoise(seed ^ 0x70617463ULL, bx, by, 9.0f);
            const float damp = std::clamp(2.4f * terrainNoise(seed ^ 0x64616d70ULL, bx, by, rules.dampM) - 1.1f, 0.0f, 1.0f);
            w.ceiling(cx, cy, Rng(terrainSeed(seed ^ 0x6365696cULL, bx, by)), patch, damp);
            w.floor(cx, cy, Rng(terrainSeed(seed ^ 0x666c6f6fULL, bx, by)), patch, damp);
        }
    }
}

}  // namespace colony
