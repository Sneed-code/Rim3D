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

// Broken earth: each clod came away as a whole and left its own flat, tilted face, 0 to 1 deep.
float lairMeshClod(float x, float y, float z) {
    constexpr float kSize = 0.95f;
    const float qx = x / kSize;
    const float qy = y / kSize;
    const float qz = z / (kSize * 0.75f);
    const int ix = static_cast<int>(std::floor(qx));
    const int iy = static_cast<int>(std::floor(qy));
    const int iz = static_cast<int>(std::floor(qz));
    float nearest = 1.0e9f;
    float deep = 0.0f;
    for (int k = 0; k < 27; ++k) {
        const int cx = ix + k % 3 - 1;
        const int cy = iy + (k / 3) % 3 - 1;
        const int cz = iz + k / 9 - 1;
        const float dx = static_cast<float>(cx) + lairMeshHash(cx, cy, cz) - qx;
        const float dy = static_cast<float>(cy) + lairMeshHash(cy + 71, cz, cx) - qy;
        const float dz = static_cast<float>(cz) + lairMeshHash(cz, cx + 37, cy) - qz;
        const float d = dx * dx + dy * dy + dz * dz;
        if (d < nearest) {
            nearest = d;
            const float tilt = lairMeshHash(cx + 5, cy, cz + 13) - 0.5f;
            const float turn = lairMeshHash(cx, cy + 9, cz + 29) - 0.5f;
            deep = lairMeshHash(cx + 113, cy, cz) + 0.5f * (tilt * (dx + dy) + turn * dz);
        }
    }
    return std::clamp(deep, 0.0f, 1.0f);
}

struct LairColumn {
    float floor = 0.0f;
    float ceiling = 0.0f;
    float deep = 0.0f;
    float torn = 0.0f;  // dug or blasted here: broken faces, not scoops
    float most = 9.0f;  // how far open it may look: a wall one cell thick stays a wall
};

LairColumn lairMeshColumn(const InsectLair& lair, float x, float y) {
    LairColumn c{lair.floorAt(x, y), lair.ceilingAt(x, y), lair.in(x, y)};
    // The face of a dug wall stands in earth nobody has touched: look a step round for what was dug.
    constexpr float kStep = 0.8f;
    const float cut = std::max({lair.cutAt(x, y), lair.cutAt(x - kStep, y), lair.cutAt(x + kStep, y), lair.cutAt(x, y - kStep), lair.cutAt(x, y + kStep)});
    c.torn = std::min(1.0f, cut * 1.6f);
    if (c.torn > 0.05f && c.deep > -1.2f) {
        // The hive's walls arch down to the floor; a broken one stands up straight, and it is the clods that shape its face.
        c.ceiling = std::max(c.ceiling, c.floor + c.torn * (2.15f + 0.5f * lairMeshNoise(x, y, 3.0f, 1.6f)));
    }
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    if (c.torn > 0.05f && !lair.floorCell(cx, cy)) {
        const float tx = x - static_cast<float>(cx);
        const float ty = y - static_cast<float>(cy);
        if (lair.floorCell(cx - 1, cy) && lair.floorCell(cx + 1, cy)) {
            c.most = std::min(c.most, 0.30f - std::min(tx, 1.0f - tx));
        }
        if (lair.floorCell(cx, cy - 1) && lair.floorCell(cx, cy + 1)) {
            c.most = std::min(c.most, 0.30f - std::min(ty, 1.0f - ty));
        }
    }
    return c;
}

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
    float out = up * (0.40f * bite * bite * (3.0f - 2.0f * bite) + 0.15f * claw);
    if (c.torn > 0.05f) {
        // Clods have come out of it, some deep and some hardly: broken faces with ledges between them.
        const float broken = up * (0.95f * lairMeshClod(x, y, z) + 0.12f * claw);
        out += c.torn * (broken - out);
    }
    // Above the floor's edge the wall is a face, not a line where floor and ceiling touch: that is what `deep` is for.
    const float wall = -std::min(c.deep + out, c.most);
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

namespace {

// The grid a field is meshed on: its corner, how many points each way, and the lowest layer.
struct LairGrid {
    float x0 = 0.0f, y0 = 0.0f, voxel = 0.4f;
    int nx = 0, ny = 0, k0 = 0, nz = 0;
};

// The surface where `field(column, x, y, z)` (above 0: earth) turns from earth to open. `keep(x, y)`: which of it is wanted.
template <typename Field, typename Keep>
LairMesh lairNet(const LairGrid& g, const Field& field, const Keep& keep) {
    LairMesh out;
    const auto [x0, y0, voxel, nx, ny, k0, nz] = g;
    const size_t row = static_cast<size_t>(nx);
    const size_t layer = row * static_cast<size_t>(ny);
    std::vector<float> under(layer);
    std::vector<float> over(layer);
    std::vector<uint32_t> before(layer, kLairNone);
    std::vector<uint32_t> now(layer, kLairNone);
    const auto fill = [&](std::vector<float>& to, int k) {
        const float z = voxel * static_cast<float>(k0 + k);
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                const size_t c = static_cast<size_t>(j) * row + static_cast<size_t>(i);
                to[c] = field(c, x0 + voxel * static_cast<float>(i), y0 + voxel * static_cast<float>(j), z);
            }
        }
    };
    const auto quad = [&](uint32_t a, uint32_t b, uint32_t c, uint32_t d, bool flip) {
        if (a == kLairNone || b == kLairNone || c == kLairNone || d == kLairNone) {
            return;
        }
        float mx = 0.0f;
        float my = 0.0f;
        for (const uint32_t v : {a, b, c, d}) {
            mx += out.position[v][0] * 0.25f;
            my += out.position[v][1] * 0.25f;
        }
        if (!keep(mx, my)) {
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
                std::array<float, 3> way{(v[0] + v[2] + v[4] + v[6]) - (v[1] + v[3] + v[5] + v[7]), (v[0] + v[1] + v[4] + v[5]) - (v[2] + v[3] + v[6] + v[7]),
                                       (v[0] + v[1] + v[2] + v[3]) - (v[4] + v[5] + v[6] + v[7])};
                const float len = std::max(1.0e-6f, std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]));
                out.normal.push_back({way[0] / len, way[1] / len, way[2] / len});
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

}  // namespace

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
            c = lairMeshColumn(lair, x, y);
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
    // Open where the ground begins: the mouth has no wall across it.
    return lairNet(
        LairGrid{x0, y0, voxel, nx, ny, k0, nz}, [&](size_t c, float x, float y, float z) { return lairMeshField(columns[c], x, y, z); },
        [&](float x, float y) { return lair.pastSeam(x, y) >= -0.55f; });
}

// Clusters in the hive's hide, never in a walker's way.
void lairPlaceSacs(const InsectLair& lair, std::vector<LairProp>& out) {
    const CellRect b = lair.bounds();
    const size_t before = out.size();
    for (size_t r = 0; r < lair.rooms().size(); ++r) {
        const LairRoom& room = lair.rooms()[r];
        const bool breeds = room.kind == LairRoomKind::Queen || room.kind == LairRoomKind::Brood || room.kind == LairRoomKind::Nursery;
        const int want = room.kind == LairRoomKind::Queen ? 14 : breeds ? 6 : room.kind == LairRoomKind::Larder || room.kind == LairRoomKind::Den ? 2 : 0;
        const float half = std::max(room.rx, room.ry) + 2.0f;
        int made = 0;
        for (int k = 0; k < want * 60 && made < want; ++k) {
            // Out from the middle until the wall, at a height over people's heads.
            float x = room.x + half * (2.0f * lairMeshHash(k, static_cast<int>(r), 81) - 1.0f);
            float y = room.y + half * (2.0f * lairMeshHash(k, static_cast<int>(r), 82) - 1.0f);
            if (x < static_cast<float>(b.minX + 1) || y < static_cast<float>(b.minY + 1) || lair.in(x, y) < 0.1f || lair.in(x, y) > 1.6f) {
                continue;
            }
            const float gx = lair.in(x + 0.5f, y) - lair.in(x - 0.5f, y);
            const float gy = lair.in(x, y + 0.5f) - lair.in(x, y - 0.5f);
            const float len = std::sqrt(gx * gx + gy * gy);
            if (len < 0.4f) {
                continue;
            }
            float z = lair.floorAt(x, y) + 2.45f + 1.1f * lairMeshHash(k, static_cast<int>(r), 83);
            for (int step = 0; step < 30 && lairMeshField(lairMeshColumn(lair, x, y), x, y, z) < 0.0f; ++step) {
                x -= gx / len * 0.08f;
                y -= gy / len * 0.08f;
            }
            if (lair.in(x, y) > 0.3f) {
                continue;  // that was the ceiling, not a wall
            }
            z = std::max(z, lair.floorAt(x, y) + 2.3f);  // the floor may climb toward the wall
            LairProp q;
            q.kind = LairPropKind::Glow;
            q.cold = true;
            q.x = x;
            q.y = y;
            q.z = z;
            q.room = static_cast<int>(r);
            q.nx = gx / len;
            q.ny = gy / len;
            q.scale = 0.75f + 0.55f * lairMeshHash(k, static_cast<int>(r), 84);
            q.seed = static_cast<uint32_t>(k);
            const bool apart = std::none_of(out.begin() + static_cast<std::ptrdiff_t>(before), out.end(), [&](const LairProp& o) {
                return (o.x - q.x) * (o.x - q.x) + (o.y - q.y) * (o.y - q.y) < 1.5f * 1.5f;
            });
            if (apart) {
                out.push_back(q);
                ++made;
            }
        }
    }
}

bool lairOpenAt(const InsectLair& lair, float x, float y, float z) { return lairMeshField(lairMeshColumn(lair, x, y), x, y, z) < 0.0f; }

float lairRoofAt(const InsectLair& lair, float x, float y) {
    const LairColumn c = lairMeshColumn(lair, x, y);
    float z = c.ceiling;
    while (z < c.ceiling + 0.8f && lairMeshField(c, x, y, z) < 0.0f) {
        z += 0.05f;
    }
    return z;
}

std::vector<LairPiece> lairPieces(const InsectLair& lair) {
    std::vector<LairPiece> out;
    out.reserve(lair.props().size());
    for (size_t i = 0; i < lair.props().size(); ++i) {
        const LairProp& p = lair.props()[i];
        if (p.gone || p.kind == LairPropKind::Mound || p.kind == LairPropKind::Loot || p.kind == LairPropKind::Column) {
            continue;  // buildings, items, and part of the lair's own shape
        }
        LairPiece q;
        q.kind = p.kind;
        q.cold = p.cold;
        q.prop = static_cast<int>(i);
        q.name = std::string("LK_") + (p.cold ? "sac" : lairPropName(p.kind)) + "_" + static_cast<char>('A' + static_cast<int>(p.seed % 3u));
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
            q.z = std::max(p.z + high, lairRoofAt(lair, p.x, p.y) + 0.02f);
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

namespace {

// The earth and rock over the mouth: one rounded mass, out of the crater's side, with the tunnel cut through it.
class LairMouthMass {
public:
    explicit LairMouthMass(const Map& map) : map_(map), lair_(map.lair()) {}

    struct Column {
        LairColumn lair;
        float deep = -9.0f;  // metres in from the edge of the cells it stands on
        float top = -1.0e9f;
        float ground = 0.0f;
        float past = 0.0f;  // the seam
    };

    Column column(float x, float y) const {
        Column c;
        c.lair = LairColumn{lair_.floorAt(x, y), lair_.ceilingAt(x, y), lair_.in(x, y)};
        c.ground = groundAt(x, y);
        c.past = lair_.pastSeam(x, y);
        const int cx = static_cast<int>(std::floor(x));
        const int cy = static_cast<int>(std::floor(y));
        const bool on = lairMouthCovered(lair_, cx, cy);
        float near = 3.0f;
        float sum = 0.0f;
        float height = 0.0f;
        for (int j = cy - 3; j <= cy + 3; ++j) {
            for (int i = cx - 3; i <= cx + 3; ++i) {
                const bool covered = lairMouthCovered(lair_, i, j);
                if (covered != on) {
                    const float dx = std::max({static_cast<float>(i) - x, x - static_cast<float>(i + 1), 0.0f});
                    const float dy = std::max({static_cast<float>(j) - y, y - static_cast<float>(j + 1), 0.0f});
                    near = std::min(near, std::sqrt(dx * dx + dy * dy));
                }
                if (covered) {
                    const float dx = static_cast<float>(i) + 0.5f - x;
                    const float dy = static_cast<float>(j) + 0.5f - y;
                    const float w = 1.0f / ((dx * dx + dy * dy) * (dx * dx + dy * dy) + 0.4f);
                    sum += w;
                    height += w * 0.5f * (lairLidAt(map_, i, j) + lairLidAt(map_, i + 1, j + 1));
                }
            }
        }
        c.top = sum > 0.0f ? height / sum : -1.0e9f;
        c.deep = on ? near : -near;
        if (on) {
            // The land isn't drawn on its cells, and falls to the crater's floor under them: it takes the land's height along
            // its edge, or a trench would show there.
            sum = 0.0f;
            float edge = 0.0f;
            for (int j = cy - 3; j <= cy + 4; ++j) {
                for (int i = cx - 3; i <= cx + 4; ++i) {
                    const int many = (lairMouthCovered(lair_, i, j) ? 1 : 0) + (lairMouthCovered(lair_, i - 1, j) ? 1 : 0) + (lairMouthCovered(lair_, i, j - 1) ? 1 : 0) +
                                     (lairMouthCovered(lair_, i - 1, j - 1) ? 1 : 0);
                    if (many == 0 || many == 4) {
                        continue;
                    }
                    const float dx = static_cast<float>(i) - x;
                    const float dy = static_cast<float>(j) - y;
                    const float w = 1.0f / ((dx * dx + dy * dy) * (dx * dx + dy * dy) + 0.0001f);
                    sum += w;
                    edge += w * map_.groundHeight(i, j);
                }
            }
            c.ground = sum > 0.0f ? edge / sum + 0.03f : c.ground;
        }
        return c;
    }

    // Earth above 0, open below.
    float at(const Column& c, float x, float y, float z) const {
        const float lump = lairMeshNoise(x, y, z, 1.3f) - 0.45f;
        const float chip = lairMeshNoise(x, y, z, 0.5f) - 0.5f;
        // Beside a walker it stands no further out than its own cells and a hand; over their head it may lean.
        const float high = std::clamp((z - c.ground - 2.0f) * 0.8f, 0.0f, 1.0f);
        const float side = c.deep + 0.06f + (0.20f + 0.55f * high) * lump + 0.12f * chip + 0.25f * high;
        const float over = c.top + 1.1f * lump + 0.2f * chip - z;
        // Rounded where top and side meet.
        const float h = std::clamp(0.5f + 0.5f * (over - side) / 0.8f, 0.0f, 1.0f);
        float s = over + (side - over) * h - 0.8f * h * (1.0f - h);
        s = std::max(s, c.ground - 0.012f - z);
        // Past the seam the tunnel's own skin shows on the floor, this one a hand over it everywhere else.
        return std::min(s, lairMeshField(c.lair, x, y, z) + (z > c.lair.floor + 0.25f ? 0.05f : c.past > -0.45f ? -0.10f : -0.012f));
    }

private:
    float groundAt(float x, float y) const {
        const int ix = static_cast<int>(std::floor(x));
        const int iy = static_cast<int>(std::floor(y));
        const float fx = x - static_cast<float>(ix);
        const float fy = y - static_cast<float>(iy);
        return (map_.groundHeight(ix, iy) * (1.0f - fx) + map_.groundHeight(ix + 1, iy) * fx) * (1.0f - fy) +
               (map_.groundHeight(ix, iy + 1) * (1.0f - fx) + map_.groundHeight(ix + 1, iy + 1) * fx) * fy;
    }

    const Map& map_;
    const InsectLair& lair_;
};

}  // namespace

LairMesh lairMouthLid(const Map& map) {
    if (!map.hasDeepLevel()) {
        return LairMesh();
    }
    const InsectLair& lair = map.lair();
    const CellPos hole = lair.entrance();
    const int reach = static_cast<int>(lair.holeRadius()) + 8;
    int minX = hole.x + reach;
    int minY = hole.y + reach;
    int maxX = hole.x - reach;
    int maxY = hole.y - reach;
    float low = std::numeric_limits<float>::max();
    float high = -low;
    for (int y = hole.y - reach; y <= hole.y + reach; ++y) {
        for (int x = hole.x - reach; x <= hole.x + reach; ++x) {
            if (map.inBounds(CellPos{x, y, 0}) && lairMouthCovered(lair, x, y)) {
                minX = std::min(minX, x);
                minY = std::min(minY, y);
                maxX = std::max(maxX, x + 1);
                maxY = std::max(maxY, y + 1);
                low = std::min(low, map.groundHeight(x, y));
                high = std::max(high, lairLidAt(map, x, y));
            }
        }
    }
    if (low > high) {
        return LairMesh();
    }
    constexpr float kVoxel = 0.25f;
    constexpr int kEdge = 2;  // metres round it
    LairGrid grid;
    grid.voxel = kVoxel;
    grid.x0 = static_cast<float>(minX - kEdge);
    grid.y0 = static_cast<float>(minY - kEdge);
    grid.nx = static_cast<int>(static_cast<float>(maxX - minX + 2 * kEdge) / kVoxel) + 1;
    grid.ny = static_cast<int>(static_cast<float>(maxY - minY + 2 * kEdge) / kVoxel) + 1;
    grid.k0 = static_cast<int>(std::floor((low - 1.0f) / kVoxel));
    grid.nz = static_cast<int>(std::ceil((high + 2.0f) / kVoxel)) - grid.k0;
    const LairMouthMass mass(map);
    std::vector<LairMouthMass::Column> columns;
    columns.reserve(static_cast<size_t>(grid.nx) * static_cast<size_t>(grid.ny));
    for (int j = 0; j < grid.ny; ++j) {
        for (int i = 0; i < grid.nx; ++i) {
            columns.push_back(mass.column(grid.x0 + kVoxel * static_cast<float>(i), grid.y0 + kVoxel * static_cast<float>(j)));
        }
    }
    return lairNet(
        grid, [&](size_t c, float x, float y, float z) { return mass.at(columns[c], x, y, z); },
        [&](float x, float y) { return mass.column(x, y).deep > -1.3f; });
}

std::vector<LairPiece> lairMouthRocks(const Map& map) {
    std::vector<LairPiece> out;
    const LairMesh lid = lairMouthLid(map);
    if (lid.index.empty()) {
        return out;
    }
    const InsectLair& lair = map.lair();
    const LairMouthMass mass(map);
    // Every place on the mass in an order of its own; a boulder where there is room for it, sunk a third into the earth. The
    // big ones first.
    std::vector<std::pair<uint32_t, uint32_t>> order;
    for (uint32_t i = 0; i < lid.position.size(); ++i) {
        const std::array<float, 3>& p = lid.position[i];
        order.emplace_back(static_cast<uint32_t>(lairMeshHash(static_cast<int>(p[0] * 8.0f), static_cast<int>(p[1] * 8.0f), static_cast<int>(p[2] * 8.0f)) * 65535.0f), i);
    }
    std::sort(order.begin(), order.end());
    for (const float big : {2.3f, 1.5f, 0.85f}) {
        const size_t most = out.size() + (big > 2.0f ? 7u : big > 1.0f ? 14u : 26u);
        for (const auto& [key, i] : order) {
            if (out.size() >= most) {
                break;
            }
            const std::array<float, 3>& p = lid.position[i];
            const std::array<float, 3>& n = lid.normal[i];
            if (n[2] < -0.1f) {
                continue;  // the underside of the arch
            }
            LairPiece q;
            q.kind = LairPropKind::Column;
            q.name = "boulder";
            q.scale = big * (0.8f + 0.4f * static_cast<float>(key % 101u) / 101.0f);
            q.scaleUp = q.scale * (0.70f + 0.30f * static_cast<float>(key % 37u) / 37.0f);
            const float sunk = 0.10f * q.scale;
            q.x = p[0] - n[0] * sunk;
            q.y = p[1] - n[1] * sunk;
            q.z = p[2] - n[2] * sunk;
            q.yawDeg = 360.0f * static_cast<float>(key % 359u) / 359.0f;
            // Nothing of it in a walker's way: neither in the tunnel, nor beside the mass up to over their head.
            const float r = 0.5f * q.scale;
            bool free = true;
            for (int k = 0; k < 9 && free; ++k) {
                const float x = q.x + r * static_cast<float>(k % 3 - 1);
                const float y = q.y + r * static_cast<float>(k / 3 - 1);
                const LairMouthMass::Column c = mass.column(x, y);
                const float foot = q.z - 0.5f * q.scaleUp;
                free = c.deep > -0.15f || foot > c.ground + 2.3f || q.z + 0.5f * q.scaleUp < c.ground;
                free = free && (c.lair.deep < -0.1f || lair.pastSeam(x, y) < -1.0f || foot > c.lair.ceiling + 0.05f);
            }
            free = free && mass.column(q.x, q.y).deep > -0.3f;
            free = free && std::none_of(out.begin(), out.end(), [&](const LairPiece& o) {
                const float gap = 0.40f * (o.scale + q.scale);
                return (o.x - q.x) * (o.x - q.x) + (o.y - q.y) * (o.y - q.y) + (o.z - q.z) * (o.z - q.z) < gap * gap;
            });
            if (free) {
                out.push_back(std::move(q));
            }
        }
    }
    return out;
}

}  // namespace colony
