// The drawn shape of the insect lair, and what stands in it (docs/design/insect-lair.md "The drawn lair").
#include "ColonySim/LairMesh.h"
#include "ColonySim/Map.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace colony {

namespace {

constexpr uint32_t kLairNone = 0xFFFFFFFFu;

float lairMeshHash(int x, int y, int z) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + static_cast<uint32_t>(z) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}

// Smooth noise, 0 to 1, in blobs of `size` metres.
float lairMeshNoise(float x, float y, float z, float size) {
    const float qx = x / size;
    const float qy = y / size;
    const float qz = z / size;
    const int ix = static_cast<int>(std::floor(qx));
    const int iy = static_cast<int>(std::floor(qy));
    const int iz = static_cast<int>(std::floor(qz));
    const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
    const float fx = ease(qx - static_cast<float>(ix));
    const float fy = ease(qy - static_cast<float>(iy));
    const float fz = ease(qz - static_cast<float>(iz));
    float out = 0.0f;
    for (int k = 0; k < 8; ++k) {
        const int dx = k & 1;
        const int dy = (k >> 1) & 1;
        const int dz = (k >> 2) & 1;
        out += (dx != 0 ? fx : 1.0f - fx) * (dy != 0 ? fy : 1.0f - fy) * (dz != 0 ? fz : 1.0f - fz) * lairMeshHash(ix + dx, iy + dy, iz + dz);
    }
    return out;
}

struct LairColumn {
    float floor = 0.0f;
    float ceiling = 0.0f;
    float deep = 0.0f;
};

// Earth above 0, open below. The walls are dug in scoops: only ever a little further out than the shape one walks in.
float lairMeshField(const LairColumn& c, float x, float y, float z) {
    if (c.deep < -1.2f) {
        return 1.0f;
    }
    if (z < c.floor) {
        return c.floor - z;  // no scoop reaches below the floor...
    }
    if (z > c.ceiling + 0.6f && c.deep > 0.0f) {
        return z - c.ceiling - 0.55f;  // ...or so far over the ceiling
    }
    const float up = std::clamp((z - c.floor) * 0.8f, 0.0f, 1.0f);
    const float scoop = lairMeshNoise(x, y, z * 1.25f, 1.7f);
    const float claw = lairMeshNoise(x * 1.0f, y * 1.0f, z * 0.45f, 0.62f);
    const float bite = std::clamp((scoop - 0.32f) * 2.6f, 0.0f, 1.0f);  // scoops with an edge between them, not waves
    const float out = up * (0.40f * bite * bite * (3.0f - 2.0f * bite) + 0.15f * claw);
    // Above the floor's edge the wall is a face, not a line where floor and ceiling touch: that is what `deep` is for.
    const float wall = -(c.deep + out);
    const float roof = z - (c.ceiling + out);
    return std::max({c.floor - z, c.deep > 0.0f ? roof : std::max(wall, roof), wall});
}

}  // namespace

std::vector<CellRect> lairBlocks(const InsectLair& lair) {
    std::vector<CellRect> out;
    if (lair.empty()) {
        return out;
    }
    const CellRect b = lair.bounds();
    for (int y = b.minY; y < b.minY + b.sizeY; y += kLairBlock) {
        for (int x = b.minX; x < b.minX + b.sizeX; x += kLairBlock) {
            const CellRect r{x, y, std::min(kLairBlock, b.minX + b.sizeX - x), std::min(kLairBlock, b.minY + b.sizeY - y)};
            bool any = false;
            for (int cy = r.minY - 2; cy < r.minY + r.sizeY + 2 && !any; ++cy) {
                for (int cx = r.minX - 2; cx < r.minX + r.sizeX + 2 && !any; ++cx) {
                    any = lair.in(static_cast<float>(cx) + 0.5f, static_cast<float>(cy) + 0.5f) > -0.6f;
                }
            }
            if (any) {
                out.push_back(r);
            }
        }
    }
    return out;
}

LairMesh lairMesh(const InsectLair& lair, const CellRect& block, float voxel) {
    LairMesh out;
    // One cube over the block's edge all round, on a grid the whole lair shares: neighbours make the same vertices there.
    const int nx = static_cast<int>(std::lround(static_cast<float>(block.sizeX) / voxel)) + 4;
    const int ny = static_cast<int>(std::lround(static_cast<float>(block.sizeY) / voxel)) + 4;
    const float x0 = static_cast<float>(block.minX) - voxel;
    const float y0 = static_cast<float>(block.minY) - voxel;
    const size_t row = static_cast<size_t>(nx);
    const size_t layer = row * static_cast<size_t>(ny);
    std::vector<LairColumn> columns(layer);
    float low = std::numeric_limits<float>::max();
    float high = -low;
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            const float x = x0 + voxel * static_cast<float>(i);
            const float y = y0 + voxel * static_cast<float>(j);
            LairColumn& c = columns[static_cast<size_t>(j) * row + static_cast<size_t>(i)];
            c = LairColumn{lair.floorAt(x, y), lair.ceilingAt(x, y), lair.in(x, y)};
            if (c.deep > -1.2f) {
                low = std::min(low, c.floor);
                high = std::max(high, std::max(c.floor + 2.0f, c.ceiling));
            }
        }
    }
    if (low > high) {
        return out;
    }
    const int k0 = static_cast<int>(std::floor(low / voxel)) - 2;
    const int nz = static_cast<int>(std::ceil(high / voxel)) + 4 - k0;
    std::vector<float> under(layer);
    std::vector<float> over(layer);
    std::vector<uint32_t> before(layer, kLairNone);
    std::vector<uint32_t> now(layer, kLairNone);
    const auto fill = [&](std::vector<float>& to, int k) {
        const float z = voxel * static_cast<float>(k0 + k);
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                const size_t c = static_cast<size_t>(j) * row + static_cast<size_t>(i);
                to[c] = lairMeshField(columns[c], x0 + voxel * static_cast<float>(i), y0 + voxel * static_cast<float>(j), z);
            }
        }
    };
    const auto quad = [&](uint32_t a, uint32_t b, uint32_t c, uint32_t d, bool flip) {
        if (a == kLairNone || b == kLairNone || c == kLairNone || d == kLairNone) {
            return;
        }
        // Open where the ground begins: the mouth has no wall across it.
        float mx = 0.0f;
        float my = 0.0f;
        for (const uint32_t v : {a, b, c, d}) {
            mx += out.position[v][0] * 0.25f;
            my += out.position[v][1] * 0.25f;
        }
        if (lair.pastSeam(mx, my) < -0.55f) {
            return;
        }
        const auto dist = [&](uint32_t p, uint32_t q) {
            const std::array<float, 3>& u = out.position[p];
            const std::array<float, 3>& v = out.position[q];
            return (u[0] - v[0]) * (u[0] - v[0]) + (u[1] - v[1]) * (u[1] - v[1]) + (u[2] - v[2]) * (u[2] - v[2]);
        };
        std::array<uint32_t, 6> t = dist(a, c) <= dist(b, d) ? std::array<uint32_t, 6>{a, b, c, a, c, d} : std::array<uint32_t, 6>{b, c, d, b, d, a};
        if (flip) {
            std::swap(t[1], t[2]);
            std::swap(t[4], t[5]);
        }
        out.index.insert(out.index.end(), t.begin(), t.end());
    };
    fill(under, 0);
    for (int k = 0; k + 1 < nz; ++k) {
        fill(over, k + 1);
        std::fill(now.begin(), now.end(), kLairNone);
        for (int j = 0; j + 1 < ny; ++j) {
            for (int i = 0; i + 1 < nx; ++i) {
                const size_t c = static_cast<size_t>(j) * row + static_cast<size_t>(i);
                const std::array<float, 8> v{under[c], under[c + 1], under[c + row], under[c + row + 1], over[c], over[c + 1], over[c + row], over[c + row + 1]};
                int inside = 0;
                for (const float f : v) {
                    inside += f > 0.0f ? 1 : 0;
                }
                if (inside == 0 || inside == 8) {
                    continue;
                }
                static constexpr int kEdges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
                std::array<float, 3> p{};
                int n = 0;
                for (const auto& e : kEdges) {
                    const float a = v[static_cast<size_t>(e[0])];
                    const float b = v[static_cast<size_t>(e[1])];
                    if ((a > 0.0f) == (b > 0.0f)) {
                        continue;
                    }
                    const float t = a / (a - b);
                    for (int axis = 0; axis < 3; ++axis) {
                        const float from = static_cast<float>((e[0] >> axis) & 1);
                        const float to = static_cast<float>((e[1] >> axis) & 1);
                        p[static_cast<size_t>(axis)] += from + (to - from) * t;
                    }
                    ++n;
                }
                const float share = 1.0f / static_cast<float>(n);
                now[c] = static_cast<uint32_t>(out.position.size());
                out.position.push_back({x0 + voxel * (static_cast<float>(i) + p[0] * share), y0 + voxel * (static_cast<float>(j) + p[1] * share),
                                        voxel * (static_cast<float>(k0 + k) + p[2] * share)});
                std::array<float, 3> g{(v[0] + v[2] + v[4] + v[6]) - (v[1] + v[3] + v[5] + v[7]), (v[0] + v[1] + v[4] + v[5]) - (v[2] + v[3] + v[6] + v[7]),
                                       (v[0] + v[1] + v[2] + v[3]) - (v[4] + v[5] + v[6] + v[7])};
                const float len = std::max(1.0e-6f, std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]));
                out.normal.push_back({g[0] / len, g[1] / len, g[2] / len});
            }
        }
        for (int j = 1; j + 2 < ny; ++j) {
            for (int i = 1; i + 2 < nx; ++i) {
                const size_t c = static_cast<size_t>(j) * row + static_cast<size_t>(i);
                const bool solid = under[c] > 0.0f;
                if (solid != (over[c] > 0.0f)) {
                    quad(now[c], now[c - 1], now[c - row - 1], now[c - row], !solid);
                }
                if (k > 0) {
                    if (solid != (under[c + 1] > 0.0f)) {
                        quad(now[c], now[c - row], before[c - row], before[c], !solid);
                    }
                    if (solid != (under[c + row] > 0.0f)) {
                        quad(now[c], before[c], before[c - 1], now[c - 1], !solid);
                    }
                }
            }
        }
        std::swap(under, over);
        std::swap(before, now);
    }
    return out;
}

std::vector<LairPiece> lairPieces(const InsectLair& lair) {
    std::vector<LairPiece> out;
    out.reserve(lair.props().size());
    for (const LairProp& p : lair.props()) {
        if (p.kind == LairPropKind::Mound || p.kind == LairPropKind::Loot || p.kind == LairPropKind::Column) {
            continue;  // buildings, items, and part of the lair's own shape
        }
        LairPiece q;
        q.kind = p.kind;
        q.name = std::string("LK_") + lairPropName(p.kind) + "_" + static_cast<char>('A' + static_cast<int>(p.seed % 3u));
        q.x = p.x;
        q.y = p.y;
        q.z = p.z;
        q.room = p.room;
        q.scale = p.scale;
        q.scaleUp = p.scale;
        q.yawDeg = p.yawDeg;
        if (p.nx != 0.0f || p.ny != 0.0f) {
            // Its front (-y) looks along (nx, ny).
            q.yawDeg = std::atan2(p.ny, p.nx) * 57.29578f + 90.0f;
        }
        const float high = lair.ceilingAt(p.x, p.y) - p.z;
        if (p.kind == LairPropKind::Strand || p.kind == LairPropKind::Root) {
            // Hangs from the ceiling: its top at the origin, a metre long as made; never into a walker's head.
            q.z = p.z + high + 0.25f;
            q.scaleUp = std::clamp((high - 2.1f) * (0.35f + 0.5f * static_cast<float>(p.seed % 97u) / 97.0f) + 0.25f, 0.3f, 5.0f);
        } else if (p.kind == LairPropKind::Resin) {
            // Grows up the wall and over: made 2.5 m tall.
            q.scaleUp = std::clamp(high + 0.3f, 1.6f, 5.5f) / 2.5f;
        }
        out.push_back(std::move(q));
    }
    return out;
}

namespace {

// A ground cell with the lair's tunnel, or the rock round its mouth, under it.
bool lairMouthCovered(const InsectLair& lair, int x, int y) {
    return lair.mouthRock(x, y) || (lair.onSeam(x, y) && lair.pastSeam(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) > 0.0f);
}

// How high the earth over the mouth stands at a cell corner.
float lairLidAt(const Map& map, int x, int y) {
    const InsectLair& lair = map.lair();
    float roof = -1.0e9f;
    for (int k = 0; k < 9; ++k) {
        roof = std::max(roof, lair.ceilingAt(static_cast<float>(x) + 0.5f * static_cast<float>(k % 3 - 1), static_cast<float>(y) + 0.5f * static_cast<float>(k / 3 - 1)));
    }
    const bool inside = lairMouthCovered(lair, x, y) && lairMouthCovered(lair, x - 1, y) && lairMouthCovered(lair, x, y - 1) && lairMouthCovered(lair, x - 1, y - 1);
    return std::max(map.groundHeight(x, y), roof + 0.6f) + (inside ? 0.45f * lairMeshHash(x, y, 74) : 0.0f);
}

}  // namespace

LairMesh lairMouthLid(const Map& map) {
    LairMesh out;
    if (!map.hasDeepLevel()) {
        return out;
    }
    const InsectLair& lair = map.lair();
    const CellPos hole = lair.entrance();
    const int reach = static_cast<int>(lair.holeRadius()) + 8;
    const auto normalAt = [&](int x, int y) {
        const auto h = [&](int cx, int cy) {
            const bool on = lairMouthCovered(lair, cx, cy) || lairMouthCovered(lair, cx - 1, cy) || lairMouthCovered(lair, cx, cy - 1) || lairMouthCovered(lair, cx - 1, cy - 1);
            return on ? lairLidAt(map, cx, cy) : lairLidAt(map, x, y);  // it ends here: as if it went on level
        };
        const float nx = 0.5f * (h(x - 1, y) - h(x + 1, y));
        const float ny = 0.5f * (h(x, y - 1) - h(x, y + 1));
        const float len = std::sqrt(nx * nx + ny * ny + 1.0f);
        return std::array<float, 3>{nx / len, ny / len, 1.0f / len};
    };
    const auto quad = [&](const std::array<std::array<float, 3>, 4>& p, const std::array<std::array<float, 3>, 4>& n) {
        const uint32_t first = static_cast<uint32_t>(out.position.size());
        out.position.insert(out.position.end(), p.begin(), p.end());
        out.normal.insert(out.normal.end(), n.begin(), n.end());
        for (const uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) {
            out.index.push_back(first + k);
        }
    };
    for (int y = hole.y - reach; y <= hole.y + reach; ++y) {
        for (int x = hole.x - reach; x <= hole.x + reach; ++x) {
            if (!map.inBounds(CellPos{x, y, 0}) || !lairMouthCovered(lair, x, y)) {
                continue;
            }
            const auto corner = [&](int cx, int cy) { return std::array<float, 3>{static_cast<float>(cx), static_cast<float>(cy), lairLidAt(map, cx, cy)}; };
            quad({corner(x, y), corner(x + 1, y), corner(x + 1, y + 1), corner(x, y + 1)}, {normalAt(x, y), normalAt(x + 1, y), normalAt(x + 1, y + 1), normalAt(x, y + 1)});
            // Its sides: down to the ground, or to the tunnel's roof where the way goes in under it.
            const bool under = !lair.mouthRock(x, y);
            const auto foot = [&](int cx, int cy) {
                const float roof = under ? lair.ceilingAt(static_cast<float>(cx), static_cast<float>(cy)) - 0.2f : -1.0e9f;
                return std::array<float, 3>{static_cast<float>(cx), static_cast<float>(cy), std::min(lairLidAt(map, cx, cy), std::max(map.groundHeight(cx, cy), roof))};
            };
            const int sides[4][6] = {{0, -1, 0, 0, 1, 0}, {1, 0, 1, 0, 1, 1}, {0, 1, 1, 1, 0, 1}, {-1, 0, 0, 1, 0, 0}};
            for (const auto& s : sides) {
                if (lairMouthCovered(lair, x + s[0], y + s[1])) {
                    continue;
                }
                const auto a = foot(x + s[2], y + s[3]);
                const auto b = foot(x + s[4], y + s[5]);
                const auto topA = corner(x + s[2], y + s[3]);
                const auto topB = corner(x + s[4], y + s[5]);
                if (topA[2] - a[2] < 0.02f && topB[2] - b[2] < 0.02f) {
                    continue;
                }
                const std::array<float, 3> n{static_cast<float>(s[0]), static_cast<float>(s[1]), 0.0f};
                quad({a, b, topB, topA}, {n, n, n, n});
            }
        }
    }
    return out;
}

std::vector<LairPiece> lairMouthRocks(const Map& map) {
    std::vector<LairPiece> out;
    const InsectLair& lair = map.lair();
    if (lair.empty() || lair.seam().empty()) {
        return out;
    }
    // The middle of the mouth, on the line between the ground and the lair.
    float mx = 0.0f;
    float my = 0.0f;
    for (const CellPos& c : lair.seam()) {
        mx += static_cast<float>(c.x) + 0.5f;
        my += static_cast<float>(c.y) + 0.5f;
    }
    mx /= static_cast<float>(lair.seam().size());
    my /= static_cast<float>(lair.seam().size());
    const float dx = static_cast<float>(lair.mouthDx());
    const float dy = static_cast<float>(lair.mouthDy());
    const float floor = lair.floorAt(mx + dx, my + dy);
    const float high = std::max(2.4f, lair.ceilingAt(mx + dx, my + dy) - floor);
    // An arch of them: up one side, over the top and down the other. (x, z) on it by a table, no trigonometry.
    static constexpr float kArch[][2] = {{-1.00f, 0.04f}, {-1.05f, 0.34f}, {-0.98f, 0.66f}, {-0.70f, 0.93f}, {-0.30f, 1.04f}, {0.12f, 1.08f},
                                         {0.52f, 0.99f},  {0.90f, 0.78f},  {1.04f, 0.47f},  {1.00f, 0.13f},  {-1.42f, 0.10f}, {1.45f, 0.14f},
                                         {-0.50f, 1.32f}, {0.35f, 1.36f}};
    int n = 0;
    for (const auto& at : kArch) {
        const float a = lairMeshHash(lair.entrance().x + n, lair.entrance().y, 71);
        const float b = lairMeshHash(lair.entrance().x, lair.entrance().y + n, 72);
        const float size = 1.15f + 0.9f * a;
        // Outside the opening by half its own size, so it hides the edge and stands in nobody's way.
        const float len = std::max(0.2f, std::sqrt(at[0] * at[0] + (at[1] - 0.4f) * (at[1] - 0.4f)));
        const float side = at[0] * 2.5f + at[0] / len * size * 0.42f;
        const float up = at[1] * high + (at[1] - 0.4f) / len * size * 0.34f;
        const float back = 0.25f + 0.55f * b;
        LairPiece q;
        q.kind = LairPropKind::Column;
        q.name = "boulder";
        q.x = mx + dx * back - dy * side;
        q.y = my + dy * back + dx * side;
        q.z = floor + std::max(size * 0.22f, up);
        q.yawDeg = 360.0f * lairMeshHash(n, lair.entrance().x, 73);
        q.scale = size;
        q.scaleUp = size * (0.8f + 0.3f * b);
        out.push_back(std::move(q));
        ++n;
    }
    // And a heap of them on the earth over it, where nobody walks, and up its bare sides.
    const auto add = [&](float x, float y, float z, int key, int layer) {
        LairPiece q;
        q.kind = LairPropKind::Column;
        q.name = "boulder";
        q.x = x;
        q.y = y;
        q.scale = 1.2f + 1.1f * lairMeshHash(key, layer, 77);
        q.scaleUp = q.scale * (0.75f + 0.35f * lairMeshHash(key, layer, 78));
        q.z = z + 0.2f * q.scaleUp;
        q.yawDeg = 360.0f * lairMeshHash(key, layer, 79);
        const bool room = std::none_of(out.begin(), out.end(), [&](const LairPiece& o) {
            const float dz = 0.8f * (o.z - q.z);
            const float gap = 0.36f * (o.scale + q.scale);
            return (o.x - q.x) * (o.x - q.x) + (o.y - q.y) * (o.y - q.y) + dz * dz < gap * gap;
        });
        if (room) {
            out.push_back(std::move(q));
        }
    };
    const int reach = static_cast<int>(lair.holeRadius()) + 8;
    for (int y = lair.entrance().y - reach; y <= lair.entrance().y + reach; ++y) {
        for (int x = lair.entrance().x - reach; x <= lair.entrance().x + reach; ++x) {
            if (!lairMouthCovered(lair, x, y)) {
                continue;
            }
            const int key = x * 4099 + y;
            const float cx = static_cast<float>(x) + 0.5f;
            const float cy = static_cast<float>(y) + 0.5f;
            const float top = std::min(lairLidAt(map, x, y), lairLidAt(map, x + 1, y + 1));
            for (const auto& s : {std::array<int, 2>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                if (lairMouthCovered(lair, x + s[0], y + s[1]) || !lair.mouthRock(x, y)) {
                    continue;
                }
                const float fx = cx + 0.25f * static_cast<float>(s[0]);
                const float fy = cy + 0.25f * static_cast<float>(s[1]);
                int layer = 1;
                // Up from the lower of the ground's two corners along this side.
                const int ex = x + (s[0] > 0 ? 1 : 0);
                const int ey = y + (s[1] > 0 ? 1 : 0);
                const float low = std::min(map.groundHeight(ex, ey), map.groundHeight(ex + (s[0] == 0 ? 1 : 0), ey + (s[1] == 0 ? 1 : 0)));
                for (float z = low; z < top - 0.4f; z += 0.85f) {
                    add(fx, fy, z, key, layer++);
                }
            }
            // Where it falls away steeply, from the low corner to the high one, or it would show as a bare slab.
            CellPos lowAt{x, y, 0};
            CellPos highAt{x, y, 0};
            for (int k = 1; k < 4; ++k) {
                const CellPos c{x + k % 2, y + k / 2, 0};
                lowAt = lairLidAt(map, c.x, c.y) < lairLidAt(map, lowAt.x, lowAt.y) ? c : lowAt;
                highAt = lairLidAt(map, c.x, c.y) > lairLidAt(map, highAt.x, highAt.y) ? c : highAt;
            }
            const float foot = lairLidAt(map, lowAt.x, lowAt.y);
            const float fall = lairLidAt(map, highAt.x, highAt.y) - foot;
            int step = 20;
            for (float up = 0.2f; fall > 1.2f && up < fall; up += 0.8f) {
                const float t = up / fall;
                add(static_cast<float>(lowAt.x) + t * static_cast<float>(highAt.x - lowAt.x), static_cast<float>(lowAt.y) + t * static_cast<float>(highAt.y - lowAt.y), foot + up, key, step++);
            }
            add(cx - 0.25f + 0.5f * lairMeshHash(x, y, 75), cy - 0.25f + 0.5f * lairMeshHash(x, y, 76), top, key, 0);
        }
    }
    return out;
}

}  // namespace colony
