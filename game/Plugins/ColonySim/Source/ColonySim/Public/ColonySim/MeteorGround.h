#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// The ground a meteor has broken up (docs/design/abilities.md "Meteor"): slabs of turf heaved up round the rim, clods, cracks, a crust of
// melted soil in the hollow. The map keeps the hollow itself (Map::dent, a metre a corner); this lays the fine relief over it, much finer
// than the map, for the screen (UMeteorSubsystem) and the films (tools/meteor). Metres. Only looks: nothing in the sim asks it.

namespace colony {

// Where one struck soft ground. Kept with the game.
struct MeteorScar {
    float x = 0.0f, y = 0.0f;
    float radius = 4.4f;                  // of the hollow
    float dirX = 0.0f, dirY = 0.0f;       // the way it came along the ground
    uint32_t seed = 0;
    int64_t at = 0;                       // the step it struck
};

namespace meteor {

inline constexpr float kUnder = -0.045f;  // where none of it shows it lies this far under the ground

struct Broken {
    float up = 0.0f;     // over the map's own ground; under 0 where none of it shows
    float burnt = 0.0f;  // 0 raw soil .. 1 charred black
    float crust = 0.0f;  // 0 loose soil .. 1 melted together
    float skin = 0.0f;   // how hot its surface was when it was new, 0..1
    float crack = 0.0f;  // and the inside, seen in the cracks
    float deep = 0.0f;   // 0..1: how much of the sky a crack or a gap between clods doesn't see
};

namespace ground {

inline float chance(int x, int y, uint32_t salt) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + salt * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xffffu) / 65535.0f;
}

inline float smooth(float from, float to, float v) {
    const float t = std::clamp((v - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float noise(float x, float y, uint32_t salt) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    float u = x - fx, v = y - fy;
    u = u * u * (3.0f - 2.0f * u);
    v = v * v * (3.0f - 2.0f * v);
    const float a = chance(ix, iy, salt) + (chance(ix + 1, iy, salt) - chance(ix, iy, salt)) * u;
    const float b = chance(ix, iy + 1, salt) + (chance(ix + 1, iy + 1, salt) - chance(ix, iy + 1, salt)) * u;
    return a + (b - a) * v;
}

// Broken in pieces: how far (x, y) is from the middle of its piece, how near the gap to the next, and which piece it is.
struct Piece {
    float gap = 0.0f;  // 0 in the gap between two
    float dx = 0.0f, dy = 0.0f;
    int ix = 0, iy = 0;
};
inline Piece piece(float x, float y, uint32_t salt) {
    const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y));
    float best = 1e9f, next = 1e9f;
    Piece out;
    for (int j = cy - 1; j <= cy + 1; ++j) {
        for (int i = cx - 1; i <= cx + 1; ++i) {
            const float dx = x - (static_cast<float>(i) + 0.15f + 0.7f * chance(i, j, salt));
            const float dy = y - (static_cast<float>(j) + 0.15f + 0.7f * chance(i, j, salt + 1u));
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < best) {
                next = best;
                best = d;
                out = Piece{0.0f, dx, dy, i, j};
            } else {
                next = std::min(next, d);
            }
        }
    }
    out.gap = next - best;
    return out;
}

}  // namespace ground

// Whatever of it there is lies within this many metres of its middle.
inline float brokenReach(const MeteorScar& s) { return 2.0f * s.radius; }

inline Broken broken(const MeteorScar& s, float x, float y) {
    using namespace ground;
    const float dx = x - s.x, dy = y - s.y;
    const float d = std::max(0.001f, std::sqrt(dx * dx + dy * dy));
    const float u = d / s.radius;
    const float cs = dx / d, sn = dy / d;
    const uint32_t salt = s.seed & 0xffffu;
    // Rays: thrown farther here than there, and farther on the far side of the way it came.
    const float ray = 0.6f * noise(cs * 2.6f + 20.0f, sn * 2.6f + 20.0f, salt) + 0.4f * noise(cs * 7.5f + 40.0f, sn * 7.5f + 40.0f, salt + 5u);
    const float ahead = cs * s.dirX + sn * s.dirY;
    const float edge = 1.42f + 0.95f * (ray - 0.5f) + 0.20f * ahead;
    const float rough = 0.55f * noise(x * 1.9f, y * 1.9f, salt + 7u) + 0.30f * noise(x * 5.3f, y * 5.3f, salt + 8u) + 0.15f * noise(x * 13.0f, y * 13.0f, salt + 9u);
    const float crumbs = noise(x * 9.0f, y * 9.0f, salt + 13u);
    const float sheet = edge - u + 0.45f * (rough - 0.5f);
    const float cover = sheet + 0.55f * smooth(0.9f, 1.25f, u) * (crumbs - 0.62f);  // under 0: outside
    Broken b;
    if (cover < -0.12f || u > 1.98f) {
        b.up = kUnder;
        return b;
    }
    const float there = smooth(-0.06f, 0.24f, cover) * smooth(-0.01f, 0.13f, sheet) * (0.30f + 0.70f * smooth(0.0f, 0.55f, sheet));  // it thins out: only crumbs lie at the edge
    const float wx = x + 0.35f * (noise(x * 1.3f, y * 1.3f, salt + 11u) - 0.5f), wy = y + 0.35f * (noise(x * 1.3f, y * 1.3f, salt + 12u) - 0.5f);
    // Slabs of the old ground, torn loose round the rim and tipped outwards.
    const float rim = smooth(0.74f, 0.94f, u) * (1.0f - smooth(1.10f, 1.42f, u + 0.3f * (rough - 0.5f)));
    const Piece slab = piece(wx / 0.95f, wy / 0.95f, salt + 21u);
    const float lift = chance(slab.ix, slab.iy, salt + 23u);
    const float tip = (slab.dx * cs + slab.dy * sn) * 0.95f * (0.04f + 0.24f * lift) + (slab.dy * cs - slab.dx * sn) * 0.95f * 0.24f * (chance(slab.ix, slab.iy, salt + 24u) - 0.5f);
    const float slabGap = 1.0f - smooth(0.02f, 0.30f, slab.gap);
    const float slabs = rim * there * ((0.02f + 0.11f * lift + tip) * (1.0f - slabGap) - 0.05f * slabGap);
    // Clods: larger ones and crumbs, most of them on the wall and the rim, fewer in the hollow and far out.
    const float loose = there * (0.35f + 0.65f * smooth(0.35f, 0.85f, u));
    const Piece big = piece(wx / 0.42f + 9.0f, wy / 0.42f, salt + 31u);
    const Piece small = piece(wx / 0.17f, wy / 0.17f + 5.0f, salt + 41u);
    const auto dome = [&](const Piece& p, float size, uint32_t own, float share) {
        const float has = chance(p.ix, p.iy, own) < share ? 0.35f + 0.65f * chance(p.ix, p.iy, own + 1u) : 0.0f;
        return has * size * std::sqrt(std::max(0.0f, 1.0f - 4.6f * (p.dx * p.dx + p.dy * p.dy))) * smooth(0.0f, 0.12f, p.gap);
    };
    const float clods = loose * (dome(big, 0.105f, salt + 33u, 0.34f) + dome(small, 0.058f, salt + 43u, 0.66f) + 0.035f * (crumbs - 0.4f));
    // The floor of the hollow: melted and set, cracked as it shrank, blown into a few blisters.
    const float melt = smooth(0.78f, 0.42f, u + 0.42f * (rough - 0.5f) + 0.25f * (ray - 0.5f));
    const Piece plate = piece(wx / 0.62f + 3.0f, wy / 0.62f, salt + 51u);
    const Piece fine = piece(wx / 0.21f, wy / 0.21f, salt + 61u);
    const float wide = 0.09f + 0.16f * noise(x * 0.9f, y * 0.9f, salt + 53u);
    const float split = std::max(1.0f - smooth(0.0f, wide, plate.gap), 0.7f * (1.0f - smooth(0.0f, 0.14f, fine.gap)) * smooth(0.45f, 0.6f, noise(x * 1.7f, y * 1.7f, salt + 54u)));
    const float plates = melt * (0.09f * chance(plate.ix, plate.iy, salt + 55u) + 0.10f * (plate.dx * (chance(plate.ix, plate.iy, salt + 56u) - 0.5f) + plate.dy * (chance(plate.ix, plate.iy, salt + 57u) - 0.5f)) - 0.085f * split);
    b.up = kUnder * (1.0f - there) + there * (0.035f + 0.05f * rough) + slabs + clods * (1.0f - 0.75f * melt) + plates;
    b.crust = melt;
    b.burnt = std::clamp(smooth(1.25f, 0.55f, u + 0.75f * (rough - 0.5f) - 0.35f * (ray - 0.5f)) + 0.25f * (rough - 0.4f), 0.0f, 1.0f);
    // Hottest in the middle, in nests, not all over.
    const float nest = noise(x * 0.75f + 3.0f, y * 0.75f, salt + 71u) * 0.6f + noise(x * 2.3f, y * 2.3f, salt + 72u) * 0.4f;
    const float warm = smooth(0.95f, 0.15f, u + 0.8f * (nest - 0.5f));
    b.skin = std::clamp(warm * (0.35f + 1.1f * (nest - 0.25f)), 0.0f, 1.0f);
    b.crack = std::clamp(warm * std::max(split * melt, 0.8f * (1.0f - smooth(0.02f, 0.16f, big.gap)) * (1.0f - melt)) * (0.75f + 0.9f * nest), 0.0f, 1.0f);
    b.deep = std::clamp(std::max({split * melt, rim * slabGap, 0.7f * loose * (1.0f - smooth(0.0f, 0.13f, small.gap)), 0.8f * loose * (1.0f - smooth(0.0f, 0.10f, big.gap))}), 0.0f, 1.0f);
    return b;
}

// All of it as one skin over the ground, with the clods that flew farther: `height(x, y)` is the ground's own height there,
// `open(x, y)` whether it may show there (no floor, no wall, no rock). x, y as the map has them, z in the ground's metres.
struct BrokenSkin {
    struct Corner {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float nx = 0.0f, ny = 0.0f, nz = 1.0f;
        Broken is;
    };
    std::vector<Corner> corners;
    std::vector<uint32_t> triangles;  // three each, counterclockwise seen from above with x to the right and y up
};

template <typename Height, typename Open>
BrokenSkin brokenSkin(const MeteorScar& s, float grain, Height&& height, Open&& open) {
    using namespace ground;
    BrokenSkin out;
    const float reach = brokenReach(s);
    const int n = std::max(8, static_cast<int>(std::ceil(2.0f * reach / grain)));
    const int side = n + 1;
    std::vector<Broken> all(static_cast<size_t>(side * side));
    std::vector<float> high(all.size());
    std::vector<uint8_t> may(all.size());
    const auto at = [side](int i, int j) { return static_cast<size_t>(j * side + i); };
    const auto place = [&](int i, int j, float& x, float& y) {
        // Not on a grid: a crack along a row of corners would show its steps.
        x = s.x - reach + (static_cast<float>(i) + 0.55f * (chance(i, j, 3u) - 0.5f)) * grain;
        y = s.y - reach + (static_cast<float>(j) + 0.55f * (chance(i, j, 4u) - 0.5f)) * grain;
    };
    for (int j = 0; j < side; ++j) {
        for (int i = 0; i < side; ++i) {
            float x = 0.0f, y = 0.0f;
            place(i, j, x, y);
            const size_t k = at(i, j);
            all[k] = broken(s, x, y);
            may[k] = open(x, y) ? 1 : 0;
            high[k] = height(x, y) + all[k].up;
        }
    }
    std::vector<uint32_t> own(all.size(), 0xffffffffu);
    const auto corner = [&](int i, int j) {
        const size_t k = at(i, j);
        if (own[k] == 0xffffffffu) {
            own[k] = static_cast<uint32_t>(out.corners.size());
            BrokenSkin::Corner c;
            place(i, j, c.x, c.y);
            c.z = high[k];
            c.nx = c.ny = c.nz = 0.0f;
            c.is = all[k];
            out.corners.push_back(c);
        }
        return own[k];
    };
    const auto face = [&](uint32_t a, uint32_t b, uint32_t c) {
        BrokenSkin::Corner &p = out.corners[a], &q = out.corners[b], &r = out.corners[c];
        const float ux = q.x - p.x, uy = q.y - p.y, uz = q.z - p.z, vx = r.x - p.x, vy = r.y - p.y, vz = r.z - p.z;
        const float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        for (BrokenSkin::Corner* v : {&p, &q, &r}) {
            v->nx += nx;
            v->ny += ny;
            v->nz += nz;
        }
        out.triangles.insert(out.triangles.end(), {a, b, c});
    };
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            const size_t k[4] = {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)};
            bool shows = false, whole = true;
            for (const size_t q : k) {
                shows = shows || all[q].up > -0.012f;
                whole = whole && may[q] != 0;
            }
            if (shows && whole) {
                const uint32_t a = corner(i, j), b = corner(i + 1, j), c = corner(i + 1, j + 1), d = corner(i, j + 1);
                if ((i + j) % 2 == 0) {
                    face(a, b, c);
                    face(a, c, d);
                } else {
                    face(a, b, d);
                    face(b, c, d);
                }
            }
        }
    }
    // Clods that lie by themselves, out to three times the hollow: lumps with flat sides, a third in the ground.
    for (int i = 0; i < 150; ++i) {
        const float turn = 6.2832f * chance(i, 1, s.seed), far = s.radius * (1.0f + 2.0f * std::pow(chance(i, 2, s.seed), 1.7f));
        const float half = (0.025f + 0.13f * std::pow(chance(i, 3, s.seed), 3.0f)) * (1.25f - 0.25f * far / s.radius);
        const float mx = s.x + far * std::cos(turn), my = s.y + far * std::sin(turn);
        if (!open(mx, my)) {
            continue;
        }
        const float mz = std::max(height(mx, my), height(mx, my) + broken(s, mx, my).up) + 0.35f * half;
        const uint32_t first = static_cast<uint32_t>(out.corners.size());
        constexpr int kRound = 9, kHigh = 5;
        for (int v = 0; v <= kHigh; ++v) {
            for (int h = 0; h < kRound; ++h) {
                const float up = 3.14159f * static_cast<float>(v) / static_cast<float>(kHigh), about = 6.2832f * (static_cast<float>(h) + 0.5f * static_cast<float>(v % 2)) / static_cast<float>(kRound);
                float px = std::sin(up) * std::cos(about), py = std::sin(up) * std::sin(about), pz = -std::cos(up);
                for (int cut = 0; cut < 7; ++cut) {  // broken faces
                    float ax = chance(i, 10 + cut, s.seed) - 0.5f, ay = chance(i, 20 + cut, s.seed) - 0.5f, az = chance(i, 30 + cut, s.seed) - 0.5f;
                    const float l = std::max(0.05f, std::sqrt(ax * ax + ay * ay + az * az)), off = 0.45f + 0.4f * chance(i, 40 + cut, s.seed);
                    ax /= l;
                    ay /= l;
                    az /= l;
                    const float over = std::max(0.0f, px * ax + py * ay + pz * az - off);
                    px -= over * ax;
                    py -= over * ay;
                    pz -= over * az;
                }
                BrokenSkin::Corner c;
                c.x = mx + half * px;
                c.y = my + half * py;
                c.z = mz + 0.75f * half * pz;
                c.nx = c.ny = c.nz = 0.0f;
                c.is.burnt = std::clamp(0.9f * chance(i, 5, s.seed) - 0.25f, 0.0f, 0.6f);
                out.corners.push_back(c);
            }
        }
        for (uint32_t v = 0; v < kHigh; ++v) {
            for (uint32_t h = 0; h < kRound; ++h) {
                const uint32_t h1 = (h + 1u) % kRound, a = first + v * kRound + h, b = first + v * kRound + h1, c = a + kRound, d = b + kRound;
                if (v % 2 == 0) {
                    face(a, b, c);
                    face(b, d, c);
                } else {
                    face(a, b, d);
                    face(a, d, c);
                }
            }
        }
    }
    for (BrokenSkin::Corner& c : out.corners) {
        const float l = std::sqrt(c.nx * c.nx + c.ny * c.ny + c.nz * c.nz);
        if (l > 1e-12f) {
            c.nx /= l;
            c.ny /= l;
            c.nz /= l;
        } else {
            c.nz = 1.0f;
        }
    }
    return out;
}

}  // namespace meteor
}  // namespace colony
