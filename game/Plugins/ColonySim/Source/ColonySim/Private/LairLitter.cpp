// What lies about in the insect lair (docs/design/insect-lair.md "Underfoot"): looks only, from the lair's shape alone, so it needs no
// saving and is the same every time.
#include "ColonySim/LairMesh.h"
#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <utility>

namespace colony {

namespace {

float litterHash(int x, int y, int salt) {
    const uint64_t key = static_cast<uint64_t>(static_cast<uint32_t>(x)) | (static_cast<uint64_t>(static_cast<uint32_t>(y)) << 32);
    return static_cast<float>(splitMix64(key ^ (static_cast<uint64_t>(salt) * 0x9E3779B97F4A7C15ULL)) >> 40) / 16777216.0f;
}

// Smooth, 0 to 1, in blobs of `size` metres: litter lies in drifts, not evenly.
float litterDrift(float x, float y, float size, int salt) {
    const float gx = std::floor(x / size);
    const float gy = std::floor(y / size);
    const float fx = x / size - gx;
    const float fy = y / size - gy;
    const float tx = fx * fx * (3.0f - 2.0f * fx);
    const float ty = fy * fy * (3.0f - 2.0f * fy);
    const int ix = static_cast<int>(gx);
    const int iy = static_cast<int>(gy);
    const float low = litterHash(ix, iy, salt) * (1.0f - tx) + litterHash(ix + 1, iy, salt) * tx;
    const float high = litterHash(ix, iy + 1, salt) * (1.0f - tx) + litterHash(ix + 1, iy + 1, salt) * tx;
    return low * (1.0f - ty) + high * ty;
}

}  // namespace

std::vector<LairPiece> lairLitter(const InsectLair& lair, const CellRect& block) {
    std::vector<LairPiece> out;
    if (lair.empty()) {
        return out;
    }
    const auto inBlock = [&block](int x, int y) { return x >= block.minX - 1 && y >= block.minY - 1 && x <= block.minX + block.sizeX && y <= block.minY + block.sizeY; };
    std::set<std::pair<int, int>> taken;
    for (const LairProp& p : lair.props()) {
        if (p.gone || p.cold) {
            continue;
        }
        const int cx = static_cast<int>(std::floor(p.x));
        const int cy = static_cast<int>(std::floor(p.y));
        const int wide = p.kind == LairPropKind::Mound ? 2 : p.kind == LairPropKind::Strand || p.kind == LairPropKind::Root || p.kind == LairPropKind::Loot ? -1 : 0;
        for (int dy = -wide; dy <= wide; ++dy) {
            for (int dx = -wide; dx <= wide; ++dx) {
                if (inBlock(cx + dx, cy + dy)) {
                    taken.emplace(cx + dx, cy + dy);
                }
            }
        }
        for (int s = p.firstSolid; s < p.firstSolid + p.solidCount; ++s) {
            const CellPos& at = lair.solids()[static_cast<size_t>(s)].first;
            taken.emplace(at.x, at.y);
        }
    }
    for (int y = block.minY; y < block.minY + block.sizeY; ++y) {
        for (int x = block.minX; x < block.minX + block.sizeX; ++x) {
            const float px = static_cast<float>(x) + 0.15f + 0.7f * litterHash(x, y, 1);
            const float py = static_cast<float>(y) + 0.15f + 0.7f * litterHash(x, y, 2);
            const float deep = lair.in(px, py);
            if (deep < 0.12f || !lair.floorCell(x, y) || lair.pastSeam(px, py) < 3.0f || taken.count({x, y}) != 0) {
                continue;
            }
            const int id = lair.roomAt(px, py);
            const LairRoomKind room = id >= 0 ? lair.rooms()[static_cast<size_t>(id)].kind : LairRoomKind::Pocket;
            const bool breeds = room == LairRoomKind::Queen || room == LairRoomKind::Brood || room == LairRoomKind::Nursery || room == LairRoomKind::Larder;
            const bool lived = room == LairRoomKind::Den || room == LairRoomKind::Midden || room == LairRoomKind::Gate || room == LairRoomKind::Larder;
            const float torn = lair.cutAt(px, py);
            const float wall = std::clamp(1.0f - (deep - 0.3f) / 1.6f, 0.0f, 1.0f);  // 1 at the foot of a wall
            const auto put = [&](const char* what, float sx, float sy, float sz, float yaw, float scale, bool lies) {
                LairPiece q;
                q.kind = LairPropKind::Husks;
                q.name = std::string("LK_") + what + "_" + static_cast<char>('A' + static_cast<int>(litterHash(x, y, 3) * 2.999f));
                q.x = sx;
                q.y = sy;
                q.z = sz;
                q.yawDeg = yaw;
                q.scale = q.scaleUp = scale;
                q.room = id;
                if (lies) {
                    constexpr float kArm = 0.4f;
                    q.upX = std::clamp((lair.floorAt(sx - kArm, sy) - lair.floorAt(sx + kArm, sy)) / (2.0f * kArm), -0.5f, 0.5f);
                    q.upY = std::clamp((lair.floorAt(sx, sy - kArm) - lair.floorAt(sx, sy + kArm)) / (2.0f * kArm), -0.5f, 0.5f);
                }
                out.push_back(std::move(q));
            };
            const float size = 0.7f + 0.55f * litterHash(x, y, 4);
            const float yaw = 360.0f * litterHash(x, y, 5);
            const float z = lair.floorAt(px, py);
            // Overhead, where the roots of the forest reach.
            if (torn < 0.5f && deep > 0.7f && lair.ceilingAt(px, py) - z > 2.5f && lair.ceilingAt(px, py) > lair.groundAtHole() - 15.0f &&
                litterHash(x, y, 6) < 0.16f * litterDrift(px, py, 4.0f, 7) + 0.02f) {
                put("hair", px, py, lairRoofAt(lair, px, py) + 0.02f, yaw, std::min(size, (lair.ceilingAt(px, py) - z - 1.95f) / 0.62f), false);
            }
            // Underfoot one thing a cell.
            const float pick = litterHash(x, y, 8);
            const float drift = litterDrift(px, py, 3.1f, 9);
            if (deep < 1.1f && litterHash(x, y, 10) < 0.09f + 0.60f * torn) {
                // Earth come down: its back stands in the wall. Where that is, the way in from the wall tells.
                const float gx = lair.in(px + 0.4f, py) - lair.in(px - 0.4f, py);
                const float gy = lair.in(px, py + 0.4f) - lair.in(px, py - 0.4f);
                const float len = std::sqrt(gx * gx + gy * gy);
                if (len > 0.35f) {
                    const float back = deep - 0.22f;
                    const float hx = px - gx / len * back;
                    const float hy = py - gy / len * back;
                    if (std::fabs(lair.in(hx, hy) - 0.22f) < 0.15f && taken.count({static_cast<int>(std::floor(hx)), static_cast<int>(std::floor(hy))}) == 0) {
                        put("heap", hx, hy, lair.floorAt(hx, hy), std::atan2(gy, gx) * 57.29578f + 90.0f, 0.55f + 0.40f * litterHash(x, y, 4), true);
                        continue;
                    }
                }
            }
            if (torn > 0.35f) {
                if (pick < 0.9f) {
                    put("crumbs", px, py, z, yaw, size * 1.35f, true);
                }
                continue;
            }
            const float wet = litterDrift(px, py, 2.3f, 11);
            float upTo = 0.0f;
            const auto chance = [&](float share) {
                upTo += share;
                return pick < upTo;
            };
            if (chance((breeds ? 0.16f : 0.05f) * std::clamp((wet - 0.45f) * 4.0f, 0.0f, 1.0f)) && deep > 0.55f) {
                put("puddle", px, py, z, yaw, size, true);
            } else if (chance((breeds ? 0.50f : 0.14f) * wall * (1.0f - 0.6f * drift)) && deep > 0.25f && deep < 1.0f) {
                put("warts", px, py, z, yaw, 0.6f + 0.4f * litterHash(x, y, 4), true);
            } else if (chance((lived ? 0.13f : 0.045f) * (0.4f + 1.2f * drift))) {
                put("shreds", px, py, z, yaw, size, true);
            } else if (chance(0.20f + 0.45f * wall * drift + 0.15f * drift)) {
                put("crumbs", px, py, z, yaw, size, true);
            }
        }
    }
    return out;
}

}  // namespace colony
