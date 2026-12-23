// The drawn shape of the insect lair, and what stands in it (docs/design/insect-lair.md "The drawn lair").
#include "ColonySim/LairMesh.h"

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
    const float out = up * (0.42f * scoop * scoop + 0.13f * claw);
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

std::vector<LairPiece> lairMouthRocks(const InsectLair& lair) {
    std::vector<LairPiece> out;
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
    return out;
}

}  // namespace colony
