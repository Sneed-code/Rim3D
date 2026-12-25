// Natural cliffs from scanned rock (docs/design/natural-cliffs.md): the surface the rock is drawn with, and the big
// scanned cliffs laid along every natural wall, the same way inland and on the coast.
#include "ColonySim/GroundCurve.h"
#include "ColonySim/Map.h"
#include "ColonySim/Random.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/TerrainRules.h"
#include "TerrainField.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <vector>

namespace colony {

namespace {

constexpr int kCliffHalo = 12;       // skin corners known round a chunk
constexpr int kCliffDepthCap = 8;    // metres in from the edge that matter
constexpr int kCliffFat = 4;         // how thick the rock is, is looked for this far round
constexpr float kCliffNothing = 98.0f;  // a front bin over this holds no rock
constexpr float kCliffRad = std::numbers::pi_v<float> / 180.0f;
constexpr float kCliffFallSideM = 4.0f;  // the wall stays sheer this far to each side of a waterfall
constexpr float kCliffFallBackM = 9.0f;
constexpr float kCliffFallOutM = 0.1f;   // rock behind the water stands out this far at most (the sheet hangs 0.12 m off)
// Indexes into kit.names (TerrainRules.json): ferns, taro and ginger, for the ledges.
constexpr std::array<uint16_t, 8> kCliffLedgePlants = {25, 26, 79, 80, 81, 82, 83, 84};

// The mountain's own mass: rock, and what was dug out under it (a mined cell keeps its thick roof). Its edge is where the
// land had its walls before anyone dug, so the cliffs don't move when a tunnel goes in.
bool cliffMass(const Map& map, int x, int y) {
    const CellPos c{x, y};
    return !map.onGround(c) || map.terrain(c) == Terrain::Rock || map.roof(c) == Roof::Thick;
}

bool cliffHollow(const Map& map, int x, int y) {
    const CellPos c{x, y};
    return map.onGround(c) && map.terrain(c) != Terrain::Rock && map.roof(c) == Roof::Thick;
}

// The ground at a corner as it is drawn (Map::landHeight).
float cliffGround(const Map& map, int x, int y) { return map.landHeight(static_cast<float>(x), static_cast<float>(y)); }

// The rock's drawn surface round a chunk, corner by corner.
struct CliffSkin {
    int x0 = 0, y0 = 0, side = 0;
    std::vector<float> z;      // NaN where no rock touches the corner
    std::vector<float> depth;  // metres in from the mass's edge
    std::vector<float> full;   // z, and the ground where no rock touches the corner
    std::vector<float> lift;   // full, over the ground
    std::vector<const Waterfall*> falls;  // those near enough to matter here
    std::vector<uint8_t> mass;  // per cell: rock, dug out under it, or off the map
    bool any = false;

    // Rock, or off the map.
    bool rock(const Map& map, int x, int y) const {
        if (x >= x0 && y >= y0 && x < x0 + side && y < y0 + side) {
            return mass[static_cast<size_t>(at(x, y))] != 0;
        }
        return cliffMass(map, x, y);
    }
    int at(int x, int y) const { return (y - y0) * side + x - x0; }
    bool has(int x, int y) const { return x >= x0 && y >= y0 && x < x0 + side && y < y0 + side; }
    float height(int x, int y) const {
        return full[static_cast<size_t>(at(std::clamp(x, x0, x0 + side - 1), std::clamp(y, y0, y0 + side - 1)))];
    }
    // The drawn surface at a point: the ground's own curve (GroundCurve.h), and the rock's above it, as rockTop below.
    float sample(const Map& map, float x, float y) const {
        const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
        if (!rock(map, ix, iy)) {
            return map.landHeight(x, y);
        }
        const float fx = x - static_cast<float>(ix), fy = y - static_cast<float>(iy);
        // Deep in the rock, where nearly all questions are asked.
        if (ix > x0 && iy > y0 && ix + 2 < x0 + side && iy + 2 < y0 + side) {
            const size_t first = static_cast<size_t>(at(ix - 1, iy - 1));
            const uint8_t* cells = mass.data() + first;
            int solid = 1;
            for (int j = 0; j < 3; ++j) {
                solid &= cells[j * side] & cells[j * side + 1] & cells[j * side + 2];
            }
            if (solid != 0) {
                return groundCurve([top = full.data() + first, this, ix, iy](int u, int v) { return top[(v - iy + 1) * side + u - ix + 1]; }, ix, iy, fx, fy);
            }
        }
        const auto surface = [this](int u, int v) { return height(u, v); };
        const auto inside = [&](int u, int v) { return rock(map, u, v) && rock(map, u - 1, v) && rock(map, u, v - 1) && rock(map, u - 1, v - 1); };
        if (inside(ix, iy) && inside(ix + 1, iy) && inside(ix, iy + 1) && inside(ix + 1, iy + 1)) {
            return groundCurve(surface, ix, iy, fx, fy);
        }
        const auto over = [this](int u, int v) { return lift[static_cast<size_t>(at(std::clamp(u, x0, x0 + side - 1), std::clamp(v, y0, y0 + side - 1)))]; };
        const float flat = map.landHeight(x, y) + groundFlat(over(ix, iy), over(ix + 1, iy), over(ix, iy + 1), over(ix + 1, iy + 1), fx, fy);
        return groundBlend(flat, surface, inside, ix, iy, fx, fy);
    }
};

CliffSkin cliffSkin(const Map& map, const TerrainRules::Cliffs& c, uint64_t seed, int chunkX, int chunkY) {
    CliffSkin s;
    s.x0 = chunkX - kCliffHalo;
    s.y0 = chunkY - kCliffHalo;
    s.side = TerrainDress::kChunk + 1 + 2 * kCliffHalo;
    // Distance in from the edge, exact, over a wider square: first along the rows, then across them.
    const int pad = kCliffFat;
    const int n = s.side + 2 * pad;
    const int bx = s.x0 - pad, by = s.y0 - pad;
    const int rows = n + 1 + 2 * kCliffDepthCap;  // cell rows that can matter to the corners
    constexpr float kCap = static_cast<float>(kCliffDepthCap);
    std::vector<uint8_t> mass(static_cast<size_t>((n + 1 + 2 * kCliffDepthCap) * rows));
    const int pitch = n + 1 + 2 * kCliffDepthCap;
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < pitch; ++i) {
            const bool m = cliffMass(map, bx - kCliffDepthCap - 1 + i, by - kCliffDepthCap - 1 + j);
            mass[static_cast<size_t>(j * pitch + i)] = m ? 1 : 0;
            s.any |= m && map.onGround({bx - kCliffDepthCap - 1 + i, by - kCliffDepthCap - 1 + j});
        }
    }
    if (!s.any) {
        return s;
    }
    std::vector<float> along(static_cast<size_t>(n * rows), kCap);
    for (int j = 0; j < rows; ++j) {
        float d = kCap;
        for (int i = 0; i < pitch - 1; ++i) {  // corner i + 1 lies right of cell i
            d = mass[static_cast<size_t>(j * pitch + i)] ? d + 1.0f : 0.0f;
            const int k = i - kCliffDepthCap;
            if (k >= 0 && k < n) {
                along[static_cast<size_t>(j * n + k)] = std::min(d, kCap);
            }
        }
        d = kCap;
        for (int i = pitch - 1; i > 0; --i) {
            d = mass[static_cast<size_t>(j * pitch + i)] ? d + 1.0f : 0.0f;
            const int k = i - 1 - kCliffDepthCap;
            if (k >= 0 && k < n) {
                float& a = along[static_cast<size_t>(j * n + k)];
                a = std::min(a, d);
            }
        }
    }
    std::vector<float> in(static_cast<size_t>(n * n));
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            float best = kCap * kCap;
            for (int k = -kCliffDepthCap; k < kCliffDepthCap; ++k) {
                const float dy = static_cast<float>(k < 0 ? -k - 1 : k);  // from the corner to the cell row's near side
                const float dx = along[static_cast<size_t>((y + kCliffDepthCap + 1 + k) * n + x)];
                best = std::min(best, dx * dx + dy * dy);
            }
            in[static_cast<size_t>(y * n + x)] = std::sqrt(best);
        }
    }
    s.z.assign(static_cast<size_t>(s.side * s.side), std::numeric_limits<float>::quiet_NaN());
    s.depth.assign(s.z.size(), 0.0f);
    for (int y = s.y0; y < s.y0 + s.side; ++y) {
        for (int x = s.x0; x < s.x0 + s.side; ++x) {
            if (x < 0 || y < 0 || x > map.width() || y > map.height()) {
                continue;
            }
            float top = 0.0f;
            int count = 0;
            bool dug = false;
            for (int dy = -1; dy <= 0; ++dy) {
                for (int dx = -1; dx <= 0; ++dx) {
                    const CellPos cell{x + dx, y + dy};
                    if (map.onGround(cell) && cliffMass(map, cell.x, cell.y)) {
                        top += map.groundHeight(cell) + map.rockHeight(cell);
                        ++count;
                        dug |= cliffHollow(map, cell.x, cell.y);
                    }
                }
            }
            if (count == 0) {
                continue;
            }
            top /= static_cast<float>(count);
            const int u = x - bx, v = y - by;
            const float d = in[static_cast<size_t>(v * n + u)];
            const float ground = cliffGround(map, x, y);
            const float rise = top - ground;
            float share = 1.0f;
            if (d < kCap - 0.5f && !dug && rise > 0.0f) {
                float fat = d;
                for (int k = -kCliffFat; k <= kCliffFat; ++k) {
                    fat = std::max({fat, in[static_cast<size_t>(v * n + u + k)], in[static_cast<size_t>((v + k) * n + u)]});
                }
                const float waver = c.waverM * (terrainNoise(seed ^ 0x736b696eULL, x, y, c.waverSpanM) - 0.5f);
                const float reach = std::min(std::clamp(rise * c.reachPerM, c.reachMinM, c.reachMaxM) + waver, std::max(0.6f, 0.8f * fat));
                // A low bank at the foot, then steep, then a rounded brow. The scans of the lowest course stand on the
                // bank, clear of the ground people walk on.
                const float bank = std::min(c.bankM, 0.4f * fat);
                const float t = std::clamp((d - bank) / std::max(0.5f, reach), 0.0f, 1.0f);
                share = std::clamp(std::pow(t, c.curve) * (2.0f - t), 0.0f, 1.0f);
                share = std::max(share, std::min(1.0f, std::min(d, bank) * c.bankGrade / rise));
            }
            for (const Waterfall& f : map.waterfalls()) {
                const float rx = static_cast<float>(x) - f.x, ry = static_cast<float>(y) - f.y;
                const float back = -(rx * f.nx + ry * f.ny);
                if (std::abs(rx * f.ny - ry * f.nx) <= kCliffFallSideM && back >= -0.6f && back <= kCliffFallBackM) {
                    share = 1.0f;
                }
            }
            s.z[static_cast<size_t>(s.at(x, y))] = ground + rise * share;
            s.depth[static_cast<size_t>(s.at(x, y))] = d;
        }
    }
    // No single corner stands up as a needle: a crest is at most a little over its neighbours.
    const std::vector<float> raw = s.z;
    for (int y = s.y0 + 1; y < s.y0 + s.side - 1; ++y) {
        for (int x = s.x0 + 1; x < s.x0 + s.side - 1; ++x) {
            const size_t i = static_cast<size_t>(s.at(x, y));
            const std::array<float, 4> near = {raw[i - 1], raw[i + 1], raw[i - static_cast<size_t>(s.side)], raw[i + static_cast<size_t>(s.side)]};
            if (std::isnan(raw[i]) || std::any_of(near.begin(), near.end(), [](float v) { return std::isnan(v); })) {
                continue;
            }
            const float mean = 0.25f * (near[0] + near[1] + near[2] + near[3]);
            s.z[i] = std::min(raw[i], std::max(mean + 0.8f, cliffGround(map, x, y)));
        }
    }
    s.mass.resize(s.z.size());
    for (int y = 0; y < s.side; ++y) {
        for (int x = 0; x < s.side; ++x) {
            const int i = s.x0 + x - (bx - kCliffDepthCap - 1), j = s.y0 + y - (by - kCliffDepthCap - 1);
            s.mass[static_cast<size_t>(y * s.side + x)] = mass[static_cast<size_t>(j * pitch + i)];
        }
    }
    s.full = s.z;
    s.lift.resize(s.z.size());
    for (int y = s.y0; y < s.y0 + s.side; ++y) {
        for (int x = s.x0; x < s.x0 + s.side; ++x) {
            float& v = s.full[static_cast<size_t>(s.at(x, y))];
            const float ground = cliffGround(map, x, y);
            v = std::isnan(v) ? ground : v;
            s.lift[static_cast<size_t>(s.at(x, y))] = v - ground;
        }
    }
    const float mid = 0.5f * static_cast<float>(s.side);
    for (const Waterfall& f : map.waterfalls()) {
        if (std::max(std::abs(f.x - static_cast<float>(s.x0) - mid), std::abs(f.y - static_cast<float>(s.y0) - mid)) < mid + 16.0f) {
            s.falls.push_back(&f);
        }
    }
    return s;
}

struct CliffSpot {
    float x, y, z;
    float nx, ny;   // downhill, unit
    float lean;     // degrees back from upright
    float crown;    // the top of the wall here
    float cliffM;   // how high the wall is
};

struct CliffPlacer {
    const Map& map;
    const TerrainRules& r;
    const TerrainRules::Cliffs& c;
    const CliffSkin& skin;
    std::vector<TerrainPiece>& out;
    Rng rng;
    uint64_t seed;
    float green;

    // The scans laid so far, ready to be asked what they cover.
    struct Laid {
        TerrainPiece piece;
        const TerrainRules::CliffScan* scan;
        float cosYaw, sinYaw, cosLean, sinLean, reach;
    };
    std::vector<Laid>& laid;

    void add(const TerrainPiece& p, const TerrainRules::CliffScan& s) {
        out.push_back(p);
        const float yaw = p.yawDeg * kCliffRad, lean = p.leanDeg * kCliffRad;
        const float reach = std::hypot(0.5f * s.w * p.sx, std::max(s.back, s.d) * p.sy, s.h * p.sz);
        laid.push_back({p, &s, std::cos(yaw), std::sin(yaw), std::cos(lean), std::sin(lean), reach});
    }

    // Where a point of the piece (its own metres, scaled) lands.
    struct Turn {
        float cosYaw, sinYaw, cosLean, sinLean;
        explicit Turn(const TerrainPiece& p)
            : cosYaw(std::cos(p.yawDeg * kCliffRad)), sinYaw(std::sin(p.yawDeg * kCliffRad)), cosLean(std::cos(p.leanDeg * kCliffRad)),
              sinLean(std::sin(p.leanDeg * kCliffRad)) {}
    };
    static std::array<float, 3> world(const TerrainPiece& p, const Turn& t, float lx, float ly, float lz) {
        const float mx = p.flags & 1 ? -lx : lx;
        const float y1 = ly * t.cosLean - lz * t.sinLean;
        const float z1 = ly * t.sinLean + lz * t.cosLean;
        return {p.x + mx * t.cosYaw - y1 * t.sinYaw, p.y + mx * t.sinYaw + y1 * t.cosYaw, p.z + z1};
    }

    // Walkable ground may have nothing of the piece on it up to over a person's head; no part may cross a dug-out cell.
    enum class Fit { Good, Push, Never };
    Fit fits(const TerrainPiece& p, const TerrainRules::CliffScan& s, float& shown) const {
        const Turn turn(p);
        const float bw = s.w / static_cast<float>(c.frontNx), bh = s.h / static_cast<float>(c.frontNz);
        const float half = 0.5f * bw * p.sx;
        const float ex = (p.flags & 1 ? -half : half) * turn.cosYaw, ey = (p.flags & 1 ? -half : half) * turn.sinYaw;
        for (int zi = 0; zi < c.frontNz; ++zi) {
            for (int xi = 0; xi < c.frontNx; ++xi) {
                const float front = s.front[static_cast<size_t>(zi * c.frontNx + xi)];
                if (front > kCliffNothing) {
                    continue;
                }
                const float lx = (static_cast<float>(xi) + 0.5f) * bw - s.w * 0.5f;
                const auto mid = world(p, turn, lx * p.sx, front * p.sy, static_cast<float>(zi) * bh * p.sz);
                for (const float edge : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f}) {
                    const float x = mid[0] + edge * ex, y = mid[1] + edge * ey, z = mid[2];
                    const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y))};
                    if (skin.rock(map, cell.x, cell.y)) {
                        continue;
                    }
                    for (const Waterfall* near : skin.falls) {
                        const Waterfall& f = *near;
                        const float rx = x - f.x, ry = y - f.y;
                        const float ahead = rx * f.nx + ry * f.ny;
                        if (std::abs(rx * f.ny - ry * f.nx) <= f.widthM * 0.5f + 0.7f && ahead < 3.0f && z < f.topM + 3.0f &&
                            (ahead > kCliffFallOutM || z > f.topM - 0.3f)) {
                            return Fit::Push;  // the falling water, and the stream to its lip, stay in front
                        }
                    }
                    if (map.terrain(cell) == Terrain::Water) {
                        continue;
                    }
                    if (z < map.groundHeight(cell) + c.walkClearM && intoOpen(x, y, cell) > c.walkInM) {
                        return Fit::Push;
                    }
                }
            }
        }
        int seen = 0, bins = 0;
        for (int zi = 0; zi < c.frontNz; ++zi) {
            for (int xi = 0; xi < c.frontNx; ++xi) {
                const float front = s.front[static_cast<size_t>(zi * c.frontNx + xi)];
                if (front > kCliffNothing) {
                    continue;
                }
                ++bins;
                const auto face = world(p, turn, ((static_cast<float>(xi) + 0.5f) * bw - s.w * 0.5f) * p.sx, front * p.sy,
                                        (static_cast<float>(zi) + 0.5f) * bh * p.sz);
                seen += face[2] > skin.sample(map, face[0], face[1]) ? 1 : 0;
            }
        }
        shown = bins ? static_cast<float>(seen) / static_cast<float>(bins) : 0.0f;
        const float back = s.back * p.sy;
        const int across = std::max(1, static_cast<int>(std::ceil(s.w * p.sx)));
        for (int i = 0; i <= across; ++i) {
            const float lx = (static_cast<float>(i) / static_cast<float>(across) - 0.5f) * s.w * p.sx;
            for (float ly = -1.0f; ly <= back; ly += 0.8f) {
                const auto at = world(p, turn, lx, ly, 0.0f);
                const CellPos cell{static_cast<int>(std::floor(at[0])), static_cast<int>(std::floor(at[1]))};
                if (cliffHollow(map, cell.x, cell.y) && at[2] < map.groundHeight(cell) + Map::kRockBlockM + 0.3f) {
                    return Fit::Never;
                }
            }
        }
        return Fit::Good;
    }

    // How far a point in an open cell stands in from the rock next to it.
    float intoOpen(float x, float y, CellPos cell) const {
        const float u = x - static_cast<float>(cell.x), v = y - static_cast<float>(cell.y);
        float in = 1.0f;
        in = cliffMass(map, cell.x - 1, cell.y) ? std::min(in, u) : in;
        in = cliffMass(map, cell.x + 1, cell.y) ? std::min(in, 1.0f - u) : in;
        in = cliffMass(map, cell.x, cell.y - 1) ? std::min(in, v) : in;
        in = cliffMass(map, cell.x, cell.y + 1) ? std::min(in, 1.0f - v) : in;
        return in;
    }

    // The share of the piece's cut back and ends that hangs outside the rock.
    float loose(const TerrainPiece& p, const TerrainRules::CliffScan& s) const {
        const Turn turn(p);
        int out3 = 0, all = 0;
        for (const float up : {0.12f, 0.42f, 0.7f}) {
            for (const float side : {-0.5f, -0.28f, 0.0f, 0.28f, 0.5f}) {
                const auto at = world(p, turn, side * s.w * p.sx, s.back * p.sy * 0.8f, up * s.h * p.sz);
                out3 += at[2] > skin.sample(map, at[0], at[1]) + 0.2f ? 1 : 0;
                ++all;
            }
        }
        // Its face, too, must have rock close behind it, or it stands up like a loose plate.
        int free = 0, bins = 0;
        float ends = 0.0f;
        const float bw = s.w / static_cast<float>(c.frontNx), bh = s.h / static_cast<float>(c.frontNz);
        for (int xi = 0; xi < c.frontNx; ++xi) {
            int columnFree = 0, column = 0;
            for (int zi = 0; zi < c.frontNz; ++zi) {
                const float front = s.front[static_cast<size_t>(zi * c.frontNx + xi)];
                if (front > kCliffNothing) {
                    continue;
                }
                const auto at = world(p, turn, ((static_cast<float>(xi) + 0.5f) * bw - s.w * 0.5f) * p.sx, front * p.sy + 2.4f,
                                      (static_cast<float>(zi) + 0.5f) * bh * p.sz);
                const int hangs = at[2] > skin.sample(map, at[0], at[1]) + 0.6f ? 1 : 0;
                columnFree += hangs;
                ++column;
                if (zi >= c.frontNz / 2) {
                    free += hangs;
                    ++bins;
                }
            }
            if (column && (xi < 2 || xi >= c.frontNx - 2)) {
                ends = std::max(ends, 0.7f * static_cast<float>(columnFree) / static_cast<float>(column));
            }
        }
        const float plate = bins ? static_cast<float>(free) / static_cast<float>(bins) : 0.0f;
        return std::max({static_cast<float>(out3) / static_cast<float>(all), plate, ends});
    }

    // How far the piece's lower edge stands out from the rock under it, on average.
    float footGap(const TerrainPiece& p, const TerrainRules::CliffScan& s, float nx, float ny) const {
        const Turn turn(p);
        const float bw = s.w / static_cast<float>(c.frontNx), bh = s.h / static_cast<float>(c.frontNz);
        float sum = 0.0f;
        int columns = 0;
        for (int xi = 0; xi < c.frontNx; ++xi) {
            for (int zi = 0; zi <= c.frontNz / 3; ++zi) {
                const float front = s.front[static_cast<size_t>(zi * c.frontNx + xi)];
                if (front > kCliffNothing) {
                    continue;
                }
                const auto at = world(p, turn, ((static_cast<float>(xi) + 0.5f) * bw - s.w * 0.5f) * p.sx, front * p.sy, static_cast<float>(zi) * bh * p.sz);
                float gap = 0.0f;
                while (gap < 2.5f && skin.sample(map, at[0] - nx * gap, at[1] - ny * gap) < at[2]) {
                    gap += 0.25f;
                }
                sum += gap;
                ++columns;
                break;
            }
        }
        return columns ? sum / static_cast<float>(columns) : 0.0f;
    }

    // Slides the piece into the wall until it keeps clear, and on until its lower edge doesn't hang out over the course
    // under it. False: it doesn't fit here.
    bool settle(TerrainPiece& p, const TerrainRules::CliffScan& s, float nx, float ny, float pushMax, float minShown) const {
        constexpr float kStep = 0.3f;
        for (float pushed = 0.0f; pushed <= pushMax; pushed += kStep) {
            float shown = 0.0f;
            const Fit fit = fits(p, s, shown);
            if (fit == Fit::Never) {
                return false;
            }
            if (fit == Fit::Good) {
                if (shown < minShown) {
                    return false;
                }
                TerrainPiece in = p;
                for (float tucked = pushed; tucked < pushMax && footGap(in, s, nx, ny) > c.footGapM; tucked += kStep) {
                    in.x -= nx * kStep;
                    in.y -= ny * kStep;
                    if (fits(in, s, shown) != Fit::Good || shown < std::max(minShown, c.tuckShown)) {
                        break;
                    }
                    p = in;
                }
                return minShown <= 0.0f || footGap(p, s, nx, ny) <= c.footGapMaxM;
            }
            p.x -= nx * kStep;
            p.y -= ny * kStep;
        }
        return false;
    }

    TerrainPiece piece(const TerrainRules::CliffScan& s, const CliffSpot& at, float scale) {
        TerrainPiece p{};
        p.kind = s.kind;
        p.flags = static_cast<uint8_t>(rng.below(2));
        const int cx = std::clamp(static_cast<int>(at.x), 0, map.width() - 1), cy = std::clamp(static_cast<int>(at.y), 0, map.height() - 1);
        const float table = map.waterTable();
        const float over = std::isfinite(table) ? at.z - table : 100.0f;
        const float flow = static_cast<float>(map.runoff({cx, cy})) / 255.0f;
        // Splash and tide wet a wall's foot by the water; gullies run wet.
        const float wet = std::max(std::clamp(1.0f - over / 2.5f, 0.0f, 1.0f), flow * 0.8f);
        const float shade = 0.5f - 0.5f * at.ny;
        const float salt = std::clamp(over / std::max(0.1f, c.coastM), 0.0f, 1.0f);
        const auto byte = [](float v) { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
        p.moss = byte((0.25f + 0.5f * shade * terrainNoise(seed ^ 0x6d6f7373ULL, cx, cy, 17.0f) + 0.4f * flow) * salt);
        p.wet = byte(wet);
        p.weather = byte(0.5f + 0.5f * terrainNoise(seed ^ 0x77656174ULL, cx, cy, 26.0f));
        p.tint = byte(terrainNoise(seed ^ 0x74696e74ULL, cx, cy, 60.0f));
        p.x = at.x;
        p.y = at.y;
        p.yawDeg = std::atan2(at.nx, -at.ny) / kCliffRad;
        p.sx = scale * rng.range(0.94f, 1.08f);
        p.sy = scale;
        p.sz = scale * rng.range(0.94f, 1.08f);
        return p;
    }

    void ledges(const TerrainPiece& p, const TerrainRules::CliffScan& s) {
        if (std::abs(p.leanDeg) > 26.0f) {
            return;
        }
        const Turn turn(p);
        for (const auto& l : s.ledges) {
            const auto at = world(p, turn, l[0] * p.sx, l[1] * p.sy, l[2] * p.sz);
            const float roll = rng.unit();
            const float scale = rng.range(c.plantScaleMin, c.plantScaleMax);
            const float yaw = rng.unit() * 360.0f;
            uint16_t kind = kCliffLedgePlants[rng.below(static_cast<uint32_t>(kCliffLedgePlants.size()))];
            float grown = 1.0f;
            if (!c.plants.empty() && rng.unit() < c.ledgeBushShare) {  // a bush or a small tree has got hold here
                const TerrainRules::CliffPlant& bush = c.plants[rng.below(static_cast<uint32_t>(c.plants.size()))];
                kind = bush.kind;
                grown = std::lerp(bush.scaleMin, bush.scaleMax, 0.6f * rng.unit()) / scale;
            }
            const int cx = static_cast<int>(std::floor(at[0])), cy = static_cast<int>(std::floor(at[1]));
            if (!map.onGround({cx, cy}) || !cliffMass(map, cx, cy) || cliffHollow(map, cx, cy) || at[2] < skin.sample(map, at[0], at[1])) {
                continue;  // over open ground, or under the rock
            }
            const float table = map.waterTable();
            const float over = std::isfinite(table) ? at[2] - table : 100.0f;
            const float chance = over < 2.0f ? 0.0f : std::lerp(c.coastChance, c.ledgeChance, std::clamp((over - 2.0f) / std::max(0.1f, c.coastM), 0.0f, 1.0f));
            if (roll >= chance * green) {
                continue;
            }
            TerrainPiece plant{};
            plant.kind = kind;
            plant.moss = p.moss;
            plant.wet = p.wet;
            plant.weather = p.weather;
            plant.tint = p.tint;
            plant.x = at[0];
            plant.y = at[1];
            plant.z = at[2] - 0.06f;
            plant.yawDeg = yaw;
            plant.sx = plant.sy = plant.sz = scale * grown;
            out.push_back(plant);
        }
    }

    // One course of the wall at a spot. Returns how high it reaches over the spot.
    float course(const CliffSpot& at, const std::vector<int>& rock) {
        const float need = std::max(0.8f, at.crown - at.z);
        // Prefer a scan about as tall as the wall over here; one that doesn't sit well makes room for the next.
        std::array<float, 32> weight{};
        const size_t n = std::min(weight.size(), rock.size());
        for (size_t i = 0; i < n; ++i) {
            const float h = c.scans[static_cast<size_t>(rock[i])].h;
            const float ratio = std::log2(h / std::clamp(need, 1.8f, 17.0f));
            weight[i] = std::exp(-1.1f * ratio * ratio) + 0.02f;
        }
        const bool lay = rng.unit() < c.coverage * static_cast<float>(c.blockM) / 10.0f;
        if (!lay) {
            return 4.0f * c.courseStep;
        }
        float scale = rng.range(c.scaleMin, c.scaleMax);
        for (int attempt = 0; attempt < c.tries; ++attempt, scale *= 0.88f) {
            float total = 0.0f;
            for (size_t i = 0; i < n; ++i) {
                total += weight[i];
            }
            float pick = rng.unit() * total;
            size_t chosen = 0;
            while (chosen + 1 < n && pick >= weight[chosen]) {
                pick -= weight[chosen++];
            }
            weight[chosen] *= 0.15f;
            const TerrainRules::CliffScan& s = c.scans[static_cast<size_t>(rock[chosen])];
            const float tall = s.h * scale;
            const float sink = rng.range(c.sinkMin, c.sinkMax);
            const float proud = c.proudM * rng.range(0.4f, 1.6f);
            TerrainPiece p = piece(s, at, scale);
            p.yawDeg += rng.range(-c.yawJitterDeg, c.yawJitterDeg);
            p.leanDeg = -at.lean;
            const float up = std::cos(at.lean * kCliffRad);
            p.z = std::min(at.z - sink * tall, at.crown + 0.35f - tall * p.sz / scale * up);
            // The face's middle stands a little in front of the drawn rock.
            const float mid = std::max(at.z, p.z + 0.5f * tall * up);
            float back = 0.0f;
            while (back < 6.0f && skin.sample(map, at.x - at.nx * back, at.y - at.ny * back) < std::min(mid, at.crown - 0.4f)) {
                back += 0.25f;
            }
            const float leanBack = (mid - p.z) * std::tan(at.lean * kCliffRad);
            p.x -= at.nx * (back - leanBack - proud);
            p.y -= at.ny * (back - leanBack - proud);
            if (settle(p, s, at.nx, at.ny, c.pushMaxM, c.minShown) && loose(p, s) <= c.looseMax) {
                add(p, s);
                ledges(p, s);
                return std::max(1.0f, (p.z + tall * up - at.z)) * c.courseStep;
            }
        }
        return 1.5f;
    }

    // A smaller scan over a steep spot the courses left bare.
    void patch(const CliffSpot& at, const std::vector<int>& rock) {
        const float up = std::cos(at.lean * kCliffRad);
        for (int attempt = 0; attempt < c.patchTries; ++attempt) {
            const TerrainRules::CliffScan& s = c.scans[static_cast<size_t>(rock[rng.below(static_cast<uint32_t>(rock.size()))])];
            if (s.w < c.patchMaxM) {
                continue;  // a lone block would sit there like a crate
            }
            const float shrink = 1.0f - 0.18f * static_cast<float>(attempt);
            const float scale = std::clamp(rng.range(c.patchMinM, c.patchMaxM) * shrink / s.h, 0.2f, c.scaleMax);
            const float tall = s.h * scale;
            TerrainPiece p = piece(s, at, scale);
            p.yawDeg += rng.range(-c.yawJitterDeg, c.yawJitterDeg);
            p.leanDeg = -at.lean;
            p.z = at.z - rng.range(0.35f, 0.6f) * tall * up;
            const float leanBack = (at.z - p.z) * std::tan(at.lean * kCliffRad);
            const float proud = c.proudM * rng.range(0.3f, 0.9f);
            p.x += at.nx * (leanBack + proud);
            p.y += at.ny * (leanBack + proud);
            if (settle(p, s, at.nx, at.ny, 1.8f, c.patchShown) && loose(p, s) <= c.patchLooseMax) {
                add(p, s);
                return;
            }
        }
    }

    // A scan pressed flat against a sheer face, to fill a rectangle of it: its relief goes from outM in front of the face to
    // deepM behind it. x, y: the middle of the face's foot; z: the foot.
    void slab(const std::vector<int>& rock, float x, float y, float nx, float ny, float z, float width, float height, float outM, float deepM,
              bool indoors, uint8_t wet = 0) {
        // Whole walls only, and rather one about this size, so its grain isn't squeezed.
        float total = 0.0f;
        std::array<float, 32> weight{};
        const size_t n = std::min(weight.size(), rock.size());
        for (size_t i = 0; i < n; ++i) {
            const TerrainRules::CliffScan& s = c.scans[static_cast<size_t>(rock[i])];
            const auto gaps = std::count_if(s.front.begin(), s.front.end(), [](float v) { return v > kCliffNothing; });
            const float a = std::log2(s.w / width), b = std::log2(s.h / height);
            weight[i] = gaps * 25 <= static_cast<long>(s.front.size()) ? std::exp(-0.35f * (a * a + b * b) - 0.8f * (a - b) * (a - b)) + 0.001f : 0.0f;
            total += weight[i];
        }
        if (total <= 0.0f) {
            return;
        }
        float pick = rng.unit() * total;
        size_t chosen = 0;
        while (chosen + 1 < n && pick >= weight[chosen]) {
            pick -= weight[chosen++];
        }
        const TerrainRules::CliffScan& s = c.scans[static_cast<size_t>(rock[chosen])];
        float lo = kCliffNothing, hi = -kCliffNothing;
        for (const float v : s.front) {
            if (v <= kCliffNothing) {
                lo = std::min(lo, v);
                hi = std::max(hi, v);
            }
        }
        TerrainPiece p = piece(s, {x, y, z, nx, ny, 0.0f, z + height, height}, 1.0f);
        p.sx = width / s.w;
        p.sz = height / s.h;
        // Not through a thin wall into the next room.
        p.sy = std::min({(outM + deepM) / std::max(0.1f, hi - lo), (outM + 0.9f) / std::max(0.1f, s.back - lo), 1.5f * std::max(p.sx, p.sz)});
        p.x += nx * (outM + lo * p.sy);
        p.y += ny * (outM + lo * p.sy);
        p.z = z;
        if (!indoors && !settle(p, s, nx, ny, 1.2f, 0.0f)) {
            return;
        }
        if (indoors) {
            p.moss = 0;
            p.weather = static_cast<uint8_t>(p.weather / 3);
        }
        p.wet = std::max(p.wet, wet);
        add(p, s);
    }

    // The walls of what was dug out: the map's rock, cut rough. In blocks of four cells of a straight wall, else two, else one,
    // on fixed lines, so digging elsewhere changes nothing here.
    void dug(const std::vector<int>& rock, int x0, int y0, int x1, int y1) {
        for (const CellPos d : {CellPos{1, 0}, CellPos{-1, 0}, CellPos{0, 1}, CellPos{0, -1}}) {
            const auto face = [&](int x, int y) {
                const CellPos cell{x, y};
                return map.onGround(cell) && map.terrain(cell) == Terrain::Rock && cliffHollow(map, x + d.x, y + d.y);
            };
            const int ax = d.x != 0 ? 0 : 1, ay = 1 - ax;  // along the wall
            const auto block = [&](auto&& self, int x, int y, int size) -> void {
                bool whole = true, some = false;
                for (int k = 0; k < size; ++k) {
                    const bool here = face(x + ax * k, y + ay * k);
                    whole &= here;
                    some |= here;
                }
                if (!some) {
                    return;
                }
                if (!whole) {
                    self(self, x, y, size / 2);
                    self(self, x + ax * size / 2, y + ay * size / 2, size / 2);
                    return;
                }
                float low = std::numeric_limits<float>::infinity(), high = -low;
                for (int k = 0; k < size; ++k) {
                    const float g = map.groundHeight(CellPos{x + ax * k + d.x, y + ay * k + d.y});
                    low = std::min(low, g);
                    high = std::max(high, g);
                }
                // It runs on into the rock at its ends; at a corner of the wall it stops a hand past the edge.
                const auto past = [&](int k) {
                    const CellPos cell{x + ax * k, y + ay * k};
                    return map.onGround(cell) && map.terrain(cell) == Terrain::Rock ? 0.3f : 0.08f;
                };
                const float before = past(-1), after = past(size);
                const float mid = 0.5f * (static_cast<float>(size) + after - before);
                const float fx = static_cast<float>(x) + (d.x > 0 ? 1.0f : 0.0f) + static_cast<float>(ax) * mid;
                const float fy = static_cast<float>(y) + (d.y > 0 ? 1.0f : 0.0f) + static_cast<float>(ay) * mid;
                slab(rock, fx, fy, static_cast<float>(d.x), static_cast<float>(d.y), low - 0.12f, static_cast<float>(size) + before + after,
                     high - low + Map::kRockBlockM + 0.3f, c.walkInM * 0.9f, c.dugDeepM, true);
            };
            for (int y = y0; y < y1; y += ay ? 4 : 1) {
                for (int x = x0; x < x1; x += ax ? 4 : 1) {
                    block(block, x, y, 4);
                }
            }
        }
    }

    // The sheer wall a waterfall comes down: the same rock behind the water and to both sides of it.
    void fall(const std::vector<int>& rock, const Waterfall& f) {
        constexpr float kWide = 3.6f, kStep = 2.7f, kTall = 4.4f, kRise = 3.3f;
        for (int k = -1; k <= 1; ++k) {
            const float side = static_cast<float>(k) * kStep;
            const float sx = f.x - f.ny * side, sy = f.y + f.nx * side;
            // Where the rock starts here.
            float in = 4.0f;
            const auto mass = [&](float at) { return cliffMass(map, static_cast<int>(std::floor(sx + f.nx * at)), static_cast<int>(std::floor(sy + f.ny * at))); };
            while (in > -4.0f && !mass(in - 0.5f)) {
                in -= 1.0f;
            }
            if (in <= -4.0f || in >= 4.0f) {
                continue;
            }
            const float px = sx + f.nx * in, py = sy + f.ny * in;
            const float crown = k == 0 ? f.topM - 0.05f : skin.sample(map, px - f.nx, py - f.ny) + 0.3f;
            const float foot = f.bottomM - 0.8f;
            const int rows = std::max(1, static_cast<int>(std::ceil((crown - foot - kTall) / kRise)) + 1);
            const float rise = rows > 1 ? (crown - foot - kTall) / static_cast<float>(rows - 1) : 0.0f;
            const float tall = rows > 1 ? kTall : crown - foot;
            for (int row = 0; row < rows; ++row) {
                const float shift = row % 2 ? 0.25f : -0.25f;
                slab(rock, px - f.ny * shift, py + f.nx * shift, f.nx, f.ny, foot + rise * static_cast<float>(row), kWide, tall,
                     k == 0 ? kCliffFallOutM - 0.03f : kCliffFallOutM + 0.15f * rng.unit(), c.fallDeepM, false,
                     k == 0 ? 255 : 190);
            }
        }
    }

    // A plant rooted this far inside a laid scan would only poke a leaf out of its face.
    bool buried(float x, float y, float z, float deepM) const { return behind(x, y, z, deepM) > deepM; }

    // How far a point lies behind the face of the scan that covers it best (negative: in front of it), looking no further
    // once it is more than enough. Far in front where none covers it.
    float behind(float x, float y, float z, float enoughM) const {
        float best = -kCliffNothing;
        for (const Laid& l : laid) {
            const TerrainPiece& p = l.piece;
            const TerrainRules::CliffScan* s = l.scan;
            const float dx = x - p.x, dy = y - p.y, dz = z - p.z;
            if (dx * dx + dy * dy + dz * dz > l.reach * l.reach) {
                continue;
            }
            const float lx = (dx * l.cosYaw + dy * l.sinYaw) * (p.flags & 1 ? -1.0f : 1.0f) / p.sx;
            const float across = dy * l.cosYaw - dx * l.sinYaw;
            const float ly = (across * l.cosLean + dz * l.sinLean) / p.sy;
            const float lz = (dz * l.cosLean - across * l.sinLean) / p.sz;
            const int xi = static_cast<int>(std::floor((lx / s->w + 0.5f) * static_cast<float>(c.frontNx)));
            const int zi = static_cast<int>(std::floor(lz / s->h * static_cast<float>(c.frontNz)));
            if (xi < 0 || zi < 0 || xi >= c.frontNx || zi >= c.frontNz || ly > s->back) {
                continue;
            }
            const float front = s->front[static_cast<size_t>(zi * c.frontNx + xi)];
            if (front < kCliffNothing) {
                best = std::max(best, (ly - front) * p.sy);
                if (best > enoughM) {
                    break;
                }
            }
        }
        return best;
    }

    // A loose block lying on the rock at a spot, turned any way. small: rubble on the bank along a wall's foot.
    void talus(const CliffSpot& at, bool small) {
        if (c.talus.empty() || (!small && at.cliffM < c.talusMinCliffM)) {
            return;
        }
        const TerrainRules::CliffScan& s = c.scans[static_cast<size_t>(c.talus[rng.below(static_cast<uint32_t>(c.talus.size()))])];
        const float scale = small ? rng.range(c.rubbleMin, c.rubbleMax) * 2.0f / std::max(s.w, s.d) : rng.range(c.talusScaleMin, c.talusScaleMax);
        const float sink = rng.range(c.talusSinkMin, c.talusSinkMax);
        CliffSpot spot = at;
        TerrainPiece p = piece(s, spot, scale);
        p.yawDeg += small ? rng.range(-180.0f, 180.0f) : rng.range(-70.0f, 70.0f);
        p.leanDeg = rng.range(-14.0f, 14.0f);
        if (!small) {
            p.x -= at.nx * s.back * scale * 0.5f;
            p.y -= at.ny * s.back * scale * 0.5f;
        }
        p.z = skin.sample(map, p.x, p.y) - sink * s.h * scale;
        // A loose block shows its sides too: its whole footprint keeps to the rock.
        const float radius = 0.42f * std::max(s.w, s.d) * scale;
        int hanging = 0;  // points of its rim with nothing under them
        for (int k = 0; k < 8; ++k) {
            const float a = static_cast<float>(k) * std::numbers::pi_v<float> / 4.0f;
            const float px = p.x + radius * std::cos(a), py = p.y + radius * std::sin(a);
            const CellPos cell{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py))};
            if (!map.onGround(cell) || cliffHollow(map, cell.x, cell.y) ||
                (!cliffMass(map, cell.x, cell.y) && map.terrain(cell) != Terrain::Water)) {
                return;
            }
            hanging += skin.sample(map, px, py) < p.z - 0.15f ? 1 : 0;
        }
        float shown = 0.0f;
        if (hanging <= 1 && fits(p, s, shown) == Fit::Good) {
            add(p, s);
        }
    }
};

// Plants rooted in the rock's soil pockets: thick where it lies easy, none on the sheer parts, few by the salt water.
void cliffPlants(const Map& map, const CliffPlacer& laid, const CliffSkin& skin, uint64_t seed, float green, int x0, int y0, int chunk,
                 std::vector<TerrainPiece>& out) {
    const TerrainRules::Cliffs& c = laid.c;
    if (c.plants.empty() || green <= 0.0f) {
        return;
    }
    float bushes = 0.0f, all = 0.0f;
    for (const TerrainRules::CliffPlant& p : c.plants) {
        all += p.weight;
        bushes += p.tree ? 0.0f : p.weight;
    }
    const float table = map.waterTable();
    const int across = static_cast<int>(std::ceil(static_cast<float>(chunk) / c.plantSpacingM));
    const float step = static_cast<float>(chunk) / static_cast<float>(across);
    for (int j = 0; j < across; ++j) {
        for (int i = 0; i < across; ++i) {
            Rng rng(terrainSeed(seed ^ 0x67726f77ULL, x0 * 8 + i, y0 * 8 + j));
            const float x = static_cast<float>(x0) + (static_cast<float>(i) + rng.unit()) * step;
            const float y = static_cast<float>(y0) + (static_cast<float>(j) + rng.unit()) * step;
            const float roll = rng.unit(), which = rng.unit(), size = rng.unit(), yaw = rng.unit() * 360.0f;
            const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y));
            if (!map.onGround({cx, cy}) || map.terrain({cx, cy}) != Terrain::Rock) {
                continue;
            }
            bool dug = false;
            for (int v = -2; v <= 2; ++v) {
                for (int u = -2; u <= 2; ++u) {
                    dug |= cliffHollow(map, cx + u, cy + v);
                }
            }
            if (dug) {
                continue;
            }
            const float z = skin.sample(map, x, y);
            const float grade = std::hypot(skin.sample(map, x + 1.0f, y) - skin.sample(map, x - 1.0f, y),
                                           skin.sample(map, x, y + 1.0f) - skin.sample(map, x, y - 1.0f)) * 0.5f;
            const float salt = std::isfinite(table) ? std::clamp((z - table - 2.0f) / std::max(0.1f, c.coastM), 0.0f, 1.0f) : 1.0f;
            const float patch = std::clamp(2.2f * terrainNoise(seed ^ 0x70617463ULL, cx, cy, 13.0f) - 0.35f, 0.0f, 1.0f);
            if (roll >= c.plantChance * green * salt * (0.3f + 0.7f * patch) * (1.0f - grade / c.plantMaxGrade)) {
                continue;
            }
            const bool trees = grade <= c.treeMaxGrade && skin.depth[static_cast<size_t>(skin.at(cx, cy))] >= c.treeInM;
            float pick = which * (trees ? all : bushes);
            const TerrainRules::CliffPlant* chosen = nullptr;
            for (const TerrainRules::CliffPlant& p : c.plants) {
                if (p.tree && !trees) {
                    continue;
                }
                chosen = &p;
                pick -= p.weight;
                if (pick < 0.0f) {
                    break;
                }
            }
            if (!chosen || laid.buried(x, y, z + 0.3f, chosen->tree ? c.treeBuriedM : c.bushBuriedM)) {
                continue;
            }
            TerrainPiece plant{};
            plant.kind = chosen->kind;
            plant.x = x;
            plant.y = y;
            plant.z = z - (0.08f + 0.25f * std::min(grade, 1.0f));
            plant.yawDeg = yaw;
            plant.sx = plant.sy = plant.sz = std::lerp(chosen->scaleMin, chosen->scaleMax, size);
            out.push_back(plant);
        }
    }
}

}  // namespace

float TerrainDress::rockTop(const Map& map, float x, float y) const {
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(ix), fy = y - static_cast<float>(iy);
    const auto mass = [&](int u, int v) {
        const CellPos c{u, v};
        return map.onGround(c) && (map.terrain(c) == Terrain::Rock || map.roof(c) == Roof::Thick);
    };
    const auto corner = [&](int u, int v) { return rockCorner(map, u, v); };
    const auto inside = [&](int u, int v) { return mass(u, v) && mass(u - 1, v) && mass(u, v - 1) && mass(u - 1, v - 1); };
    if (inside(ix, iy) && inside(ix + 1, iy) && inside(ix, iy + 1) && inside(ix + 1, iy + 1)) {
        return groundCurve(corner, ix, iy, fx, fy);
    }
    const float c00 = corner(ix, iy), c10 = corner(ix + 1, iy), c01 = corner(ix, iy + 1), c11 = corner(ix + 1, iy + 1);
    float flat = groundFlat(c00, c10, c01, c11, fx, fy);
    if (naturalCliffs()) {
        // The skin comes down to the ground at its foot, so there it follows the ground's curve.
        flat = map.landHeight(x, y) + groundFlat(c00 - cliffGround(map, ix, iy), c10 - cliffGround(map, ix + 1, iy), c01 - cliffGround(map, ix, iy + 1),
                                                 c11 - cliffGround(map, ix + 1, iy + 1), fx, fy);
    }
    // A corner past the mass (only asked for beside open corners) goes on level.
    return groundBlend(flat, corner, inside, ix, iy, fx, fy);
}

float TerrainDress::rockCorner(const Map& map, int x, int y) const {
    if (const float skin = rockSkin(x, y); std::isfinite(skin)) {
        return skin;
    }
    float sum = 0.0f;
    int n = 0;
    for (int v = y - 1; v <= y; ++v) {
        for (int u = x - 1; u <= x; ++u) {
            const CellPos c{u, v};
            if (map.onGround(c) && (map.terrain(c) == Terrain::Rock || map.roof(c) == Roof::Thick)) {
                sum += map.groundHeight(c) + map.rockHeight(c);
                ++n;
            }
        }
    }
    return n > 0 ? sum / static_cast<float>(n) : cliffGround(map, x, y);
}

float TerrainDress::rockSkin(int x, int y) const {
    if (skin_.empty() || x < 0 || y < 0 || x > width_ || y > height_) {
        return std::numeric_limits<float>::quiet_NaN();
    }
    return skin_[static_cast<size_t>(y * (width_ + 1) + x)];
}

void TerrainDress::cliffs(const Map& map, int cx, int cy, std::vector<TerrainPiece>& out) {
    const TerrainRules::Cliffs& c = rules_.cliffs;
    const int x0 = cx * kChunk, y0 = cy * kChunk;
    const CliffSkin skin = cliffSkin(map, c, seed_, x0, y0);
    for (int y = y0; y <= std::min(height_, y0 + kChunk); ++y) {
        for (int x = x0; x <= std::min(width_, x0 + kChunk); ++x) {
            skin_[static_cast<size_t>(y * (width_ + 1) + x)] =
                skin.any ? skin.z[static_cast<size_t>(skin.at(x, y))] : std::numeric_limits<float>::quiet_NaN();
        }
    }
    if (!skin.any) {
        return;
    }
    const std::vector<int>& rock = c.rocks[static_cast<size_t>(rock_)].second;
    const auto z = [&](int x, int y) { return skin.height(x, y); };
    // Which way the wall faces at a spot, how high it goes on and how it leans. False: no wall to speak of.
    const auto face = [&](CliffSpot& at) {
        const int x = static_cast<int>(at.x), y = static_cast<int>(at.y);
        // The way down, over a few metres, so a wall doesn't turn at every cell.
        float gx = 0.0f, gy = 0.0f;
        for (int v = -3; v <= 3; ++v) {
            for (int u = -3; u <= 3; ++u) {
                const float h = z(x + u, y + v) - at.z;
                gx += static_cast<float>(u) * h;
                gy += static_cast<float>(v) * h;
            }
        }
        const float length = std::hypot(gx, gy);
        if (length < 1.0f) {
            return false;
        }
        at.nx = -gx / length;
        at.ny = -gy / length;
        // The wall's top: up the slope while it stays steep.
        float crown = at.z, low = at.z;
        for (float k = 0.5f; k <= 9.0f; k += 0.5f) {
            const float here = skin.sample(map, at.x - at.nx * k, at.y - at.ny * k);
            if (here < crown + 0.25f && k > 2.0f) {
                break;
            }
            crown = std::max(crown, here);
        }
        float run = 0.0f;
        while (run < 9.0f && skin.sample(map, at.x - at.nx * run, at.y - at.ny * run) < crown - 0.3f) {
            run += 0.25f;
        }
        for (float k = 0.5f; k <= 6.0f; k += 0.5f) {
            low = std::min(low, skin.sample(map, at.x + at.nx * k, at.y + at.ny * k));
        }
        at.crown = crown;
        at.cliffM = crown - low;
        const float slope = std::atan2(crown - at.z, std::max(0.4f, run)) / kCliffRad;
        at.lean = std::clamp(0.75f * (90.0f - slope), 0.0f, c.leanMaxDeg);
        return true;
    };
    std::vector<CliffPlacer::Laid> laid;
    std::vector<CliffSpot> spots;
    for (int by = y0; by < std::min(height_, y0 + kChunk); by += c.blockM) {
        for (int bx = x0; bx < std::min(width_, x0 + kChunk); bx += c.blockM) {
            // The block's steep corners, low to high.
            spots.clear();
            for (int y = by; y < std::min(height_, by + c.blockM); ++y) {
                for (int x = bx; x < std::min(width_, bx + c.blockM); ++x) {
                    if (std::isnan(skin.z[static_cast<size_t>(skin.at(x, y))]) || x < 1 || y < 1) {
                        continue;
                    }
                    const float gx = (z(x + 1, y) - z(x - 1, y)) * 0.5f, gy = (z(x, y + 1) - z(x, y - 1)) * 0.5f;
                    if (std::hypot(gx, gy) < c.steepGrade) {
                        continue;
                    }
                    spots.push_back({static_cast<float>(x), static_cast<float>(y), z(x, y), gx, gy, 0.0f, 0.0f, 0.0f});
                }
            }
            if (spots.empty()) {
                continue;
            }
            std::sort(spots.begin(), spots.end(), [](const CliffSpot& a, const CliffSpot& b) {
                return a.z != b.z ? a.z < b.z : a.x != b.x ? a.x < b.x : a.y < b.y;
            });
            CliffPlacer placer{map, rules_, c, skin, out, Rng(terrainSeed(seed_ ^ 0x636c6966ULL, bx, by)), seed_, green_, laid};
            float next = spots.front().z;
            bool foot = true;
            for (int n = 0; n < 24 && next <= spots.back().z; ++n) {
                // One of the corners about this high.
                size_t from = 0;
                while (from + 1 < spots.size() && spots[from].z < next - 0.01f) {
                    ++from;
                }
                size_t to = from;
                while (to + 1 < spots.size() && spots[to + 1].z < next + 2.0f) {
                    ++to;
                }
                CliffSpot at = spots[from + placer.rng.below(static_cast<uint32_t>(to - from + 1))];
                if (!face(at)) {
                    next = at.z + 2.0f;
                    continue;
                }
                next = at.z + placer.course(at, rock);
                if (foot && placer.rng.unit() < c.talusChance) {
                    placer.talus(at, false);
                }
                foot = false;
            }
        }
    }
    CliffPlacer rest{map, rules_, c, skin, out, Rng(terrainSeed(seed_ ^ 0x66616c6cULL, x0, y0)), seed_, green_, laid};
    for (const Waterfall& f : map.waterfalls()) {
        if (static_cast<int>(f.x) / kChunk == cx && static_cast<int>(f.y) / kChunk == cy) {
            rest.fall(rock, f);
        }
    }
    rest.dug(rock, x0, y0, std::min(width_, x0 + kChunk), std::min(height_, y0 + kChunk));
    // What the courses left bare.
    for (int y = std::max(1, y0); c.patchTries > 0 && y < std::min(height_, y0 + kChunk); ++y) {
        for (int x = std::max(1, x0); x < std::min(width_, x0 + kChunk); ++x) {
            if (std::isnan(skin.z[static_cast<size_t>(skin.at(x, y))]) ||
                std::hypot(z(x + 1, y) - z(x - 1, y), z(x, y + 1) - z(x, y - 1)) * 0.5f < c.steepGrade || rest.buried(static_cast<float>(x), static_cast<float>(y), z(x, y), 0.03f)) {
                continue;
            }
            CliffSpot at{static_cast<float>(x), static_cast<float>(y), z(x, y), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
            if (face(at)) {
                rest.rng = Rng(terrainSeed(seed_ ^ 0x70617463ULL, x, y));
                rest.patch(at, rock);
            }
        }
    }
    // The drawn rock draws back behind the scans on it, or its plain ridges would stand out between them. The corners shared
    // with the next chunk stay, so it doesn't matter which is built first.
    for (int y = y0 + 1; y < std::min(height_, y0 + kChunk); ++y) {
        for (int x = x0 + 1; x < std::min(width_, x0 + kChunk); ++x) {
            const float here = z(x, y);
            const float grade = std::hypot(z(x + 1, y) - z(x - 1, y), z(x, y + 1) - z(x, y - 1)) * 0.5f;
            if (std::isnan(skin.z[static_cast<size_t>(skin.at(x, y))]) || grade < c.steepGrade) {
                continue;
            }
            const float deep = rest.behind(static_cast<float>(x), static_cast<float>(y), here, c.skinBackM);
            if (deep > -c.skinBackM * 2.0f && deep < c.skinBackM) {
                const float ground = cliffGround(map, x, y);
                skin_[static_cast<size_t>(y * (width_ + 1) + x)] = std::max(ground, here - std::min(2.0f, (c.skinBackM - deep) * grade));
            }
        }
    }
    // Rubble along the bank.
    if (c.bankM > 0.0f && c.rubbleChance > 0.0f) {
        for (int y = y0; y < std::min(height_, y0 + kChunk); ++y) {
            for (int x = x0; x < std::min(width_, x0 + kChunk); ++x) {
                const size_t i = static_cast<size_t>(skin.at(x, y));
                if (std::isnan(skin.z[i]) || skin.depth[i] < 0.5f || skin.depth[i] > c.bankM + 0.8f || x < 1 || y < 1) {
                    continue;
                }
                CliffPlacer placer{map, rules_, c, skin, out, Rng(terrainSeed(seed_ ^ 0x72756262ULL, x, y)), seed_, green_, laid};
                if (placer.rng.unit() >= c.rubbleChance) {
                    continue;
                }
                CliffSpot at{static_cast<float>(x) + placer.rng.range(-0.4f, 0.4f), static_cast<float>(y) + placer.rng.range(-0.4f, 0.4f), z(x, y), 0.0f, -1.0f, 0.0f, 0.0f, 0.0f};
                placer.talus(at, true);
            }
        }
    }
    // Ledge plants that a later scan covered go, all but the ones in the open.
    std::vector<uint8_t> covered(out.size(), 0);
    for (size_t i = 0; i < out.size(); ++i) {
        const TerrainPiece& p = out[i];
        const bool plant = std::find(kCliffLedgePlants.begin(), kCliffLedgePlants.end(), p.kind) != kCliffLedgePlants.end() ||
                           std::any_of(c.plants.begin(), c.plants.end(), [&](const TerrainRules::CliffPlant& v) { return v.kind == p.kind; });
        covered[i] = plant && rest.buried(p.x, p.y, p.z + 0.3f, c.bushBuriedM) ? 1 : 0;
    }
    size_t kept = 0;
    for (size_t i = 0; i < out.size(); ++i) {
        if (!covered[i]) {
            out[kept++] = out[i];
        }
    }
    out.resize(kept);
    std::vector<TerrainPiece> grown;
    cliffPlants(map, rest, skin, seed_, green_, x0, y0, kChunk, grown);
    out.insert(out.end(), grown.begin(), grown.end());
}

}  // namespace colony
