// The drawn shape of the floating rocks (docs/design/sky-rocks.md).
#include "ColonySim/SkyMesh.h"

#include "ColonySim/SkyRocks.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace colony {

namespace {

// Keeps the biggest piece: the shape leaves a few loose crumbs off the tips of its teeth.
void skyDropCrumbs(SkyMesh& mesh) {
    std::vector<uint32_t> root(mesh.position.size());
    for (size_t i = 0; i < root.size(); ++i) {
        root[i] = static_cast<uint32_t>(i);
    }
    const auto find = [&](uint32_t v) {
        while (root[v] != v) {
            root[v] = root[root[v]];
            v = root[v];
        }
        return v;
    };
    for (size_t t = 0; t < mesh.index.size(); t += 3) {
        for (size_t e = 1; e < 3; ++e) {
            const uint32_t a = find(mesh.index[t]);
            const uint32_t b = find(mesh.index[t + e]);
            root[std::max(a, b)] = std::min(a, b);
        }
    }
    std::vector<uint32_t> count(root.size(), 0);
    uint32_t best = 0;
    for (size_t i = 0; i < root.size(); ++i) {
        const uint32_t r = find(static_cast<uint32_t>(i));
        best = ++count[r] > count[best] ? r : best;
    }
    std::vector<uint32_t> to(root.size(), 0);
    uint32_t kept = 0;
    for (size_t i = 0; i < root.size(); ++i) {
        if (find(static_cast<uint32_t>(i)) == best) {
            mesh.position[kept] = mesh.position[i];
            mesh.normal[kept] = mesh.normal[i];
            to[i] = kept++;
        }
    }
    size_t at = 0;
    for (size_t t = 0; t < mesh.index.size(); t += 3) {
        if (find(mesh.index[t]) == best) {
            for (size_t e = 0; e < 3; ++e) {
                mesh.index[at + e] = to[mesh.index[t + e]];
            }
            at += 3;
        }
    }
    mesh.position.resize(kept);
    mesh.normal.resize(kept);
    mesh.index.resize(at);
}

}  // namespace

std::array<float, 3> skyRockNormal(const SkyRocks& rocks, int id, float x, float y, float z, float reach) {
    const auto at = [&](float px, float py, float pz) { return rocks.field(id, rocks.column(id, px, py), pz); };
    const SkyRocks::Column here = rocks.column(id, x, y);
    std::array<float, 3> n{at(x - reach, y, z) - at(x + reach, y, z), at(x, y - reach, z) - at(x, y + reach, z),
                           rocks.field(id, here, z - reach) - rocks.field(id, here, z + reach)};
    const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (len < 1.0e-6f) {
        return {0.0f, 0.0f, 1.0f};
    }
    for (float& v : n) {
        v /= len;
    }
    return n;
}

SkyMesh skyRockMesh(const SkyRocks& rocks, int id, float voxel) {
    SkyMesh out;
    const SkyRock& r = rocks.rock(id);
    const int nx = static_cast<int>(std::ceil(2.0f * (r.radiusM + voxel) / voxel)) + 2;
    const int nz = static_cast<int>(std::ceil((r.topM - r.bottomM) / voxel)) + 5;
    const float x0 = r.x - r.radiusM - voxel;
    const float y0 = r.y - r.radiusM - voxel;
    const float z0 = r.bottomM - 2.0f * voxel;
    const size_t row = static_cast<size_t>(nx);
    const size_t layer = row * row;
    std::vector<SkyRocks::Column> columns(layer);
    for (int j = 0; j < nx; ++j) {
        for (int i = 0; i < nx; ++i) {
            columns[static_cast<size_t>(j) * row + static_cast<size_t>(i)] = rocks.column(id, x0 + voxel * static_cast<float>(i), y0 + voxel * static_cast<float>(j));
        }
    }
    // Two layers of field values at a time, and the vertices of the cells between them and of the layer before.
    constexpr uint32_t kNone = 0xFFFFFFFFu;
    std::vector<float> low(layer);
    std::vector<float> high(layer);
    std::vector<uint32_t> before(layer, kNone);
    std::vector<uint32_t> now(layer, kNone);
    const auto fill = [&](std::vector<float>& to, int k) {
        const float z = z0 + voxel * static_cast<float>(k);
        for (size_t c = 0; c < layer; ++c) {
            to[c] = rocks.field(id, columns[c], z);
        }
    };
    const auto quad = [&](uint32_t a, uint32_t b, uint32_t c, uint32_t d, bool flip) {
        if (a == kNone || b == kNone || c == kNone || d == kNone) {
            return;
        }
        // Split along the shorter diagonal.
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
    fill(low, 0);
    for (int k = 0; k + 1 < nz; ++k) {
        fill(high, k + 1);
        std::fill(now.begin(), now.end(), kNone);
        for (int j = 0; j + 1 < nx; ++j) {
            for (int i = 0; i + 1 < nx; ++i) {
                const size_t c = static_cast<size_t>(j) * row + static_cast<size_t>(i);
                const std::array<float, 8> v{low[c], low[c + 1], low[c + row], low[c + row + 1], high[c], high[c + 1], high[c + row], high[c + row + 1]};
                int inside = 0;
                for (const float f : v) {
                    inside += f > 0.0f ? 1 : 0;
                }
                if (inside == 0 || inside == 8) {
                    continue;
                }
                // The middle of the crossings on the cube's edges.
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
                const std::array<float, 3> at{x0 + voxel * (static_cast<float>(i) + p[0] * share), y0 + voxel * (static_cast<float>(j) + p[1] * share),
                                              z0 + voxel * (static_cast<float>(k) + p[2] * share)};
                now[c] = static_cast<uint32_t>(out.position.size());
                out.position.push_back(at);
                // Out of the rock: down the slope of the field over the cube.
                std::array<float, 3> g{(v[0] + v[2] + v[4] + v[6]) - (v[1] + v[3] + v[5] + v[7]), (v[0] + v[1] + v[4] + v[5]) - (v[2] + v[3] + v[6] + v[7]),
                                       (v[0] + v[1] + v[2] + v[3]) - (v[4] + v[5] + v[6] + v[7])};
                const float len = std::max(1.0e-6f, std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]));
                out.normal.push_back({g[0] / len, g[1] / len, g[2] / len});
            }
        }
        for (int j = 1; j + 1 < nx; ++j) {
            for (int i = 1; i + 1 < nx; ++i) {
                const size_t c = static_cast<size_t>(j) * row + static_cast<size_t>(i);
                const bool solid = low[c] > 0.0f;
                if (solid != (high[c] > 0.0f)) {  // an upright edge: the four cells round it on this layer
                    quad(now[c], now[c - 1], now[c - row - 1], now[c - row], !solid);
                }
                if (k > 0) {
                    if (solid != (low[c + 1] > 0.0f)) {
                        quad(now[c], now[c - row], before[c - row], before[c], !solid);
                    }
                    if (solid != (low[c + row] > 0.0f)) {
                        quad(now[c], before[c], before[c - 1], now[c - 1], !solid);
                    }
                }
            }
        }
        std::swap(low, high);
        std::swap(before, now);
    }
    skyDropCrumbs(out);
    return out;
}

}  // namespace colony
