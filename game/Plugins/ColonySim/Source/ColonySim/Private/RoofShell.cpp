#include "ColonySim/RoofShell.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr double kShellPi = 3.14159265358979;
constexpr double kShellWallInset = kRoofPartLow;  // a wall's outer face, from its cell's edge
constexpr double kShellCoverLift = 0.045;         // the cover's surface over the roof's underside
constexpr double kShellEave = 0.14;               // past the edge of the cells over a wall: about half a metre off its face
constexpr double kShellEaveBare = 0.35;           // where no wall stands under the edge
constexpr double kShellVerge = 0.0;
constexpr double kShellVergeBeside = 0.36;        // up to the face of a wall on the roof's own level
constexpr int kShellMaxPieces = 4;                // more rectangles than this: a hipped roof

struct P2 {
    double x = 0.0;
    double y = 0.0;
};
struct P3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};
P3 operator+(const P3& a, const P3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3 operator-(const P3& a, const P3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P3 operator*(const P3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot3(const P3& a, const P3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
P3 cross3(const P3& a, const P3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double length3(const P3& a) { return std::sqrt(dot3(a, a)); }
P3 unit3(const P3& a) {
    const double n = length3(a);
    return n > 1.0e-12 ? a * (1.0 / n) : P3{0.0, 0.0, 1.0};
}

uint32_t shellHash(int64_t a, int64_t b) {
    uint64_t v = static_cast<uint64_t>(a) * 0x9E3779B97F4A7C15ull ^ (static_cast<uint64_t>(b) + 0x632BE59BD9B4E019ull) * 0xBF58476D1CE4E5B9ull;
    v = (v ^ (v >> 29)) * 0x94D049BB133111EBull;
    return static_cast<uint32_t>(v >> 32);
}
double shellShare(int64_t a, int64_t b) { return static_cast<double>(shellHash(a, b) & 0xFFFFu) / 65536.0; }

void addTri(RoofSurface& s, const P3& a, P3 b, P3 c, const P2& ua, P2 ub, P2 uc, const P3& facing) {
    P3 n = cross3(c - a, b - a);
    if (length3(n) < 1.0e-9) {
        return;
    }
    if (dot3(n, facing) < 0.0) {
        std::swap(b, c);
        std::swap(ub, uc);
        n = n * -1.0;
    }
    n = unit3(n);
    const uint32_t first = static_cast<uint32_t>(s.vertices.size());
    const P3* const p[3] = {&a, &b, &c};
    const P2* const uv[3] = {&ua, &ub, &uc};
    for (int i = 0; i < 3; ++i) {
        RoofVertex v;
        v.x = static_cast<float>(p[i]->x);
        v.y = static_cast<float>(p[i]->y);
        v.z = static_cast<float>(p[i]->z);
        v.nx = static_cast<float>(n.x);
        v.ny = static_cast<float>(n.y);
        v.nz = static_cast<float>(n.z);
        v.u = static_cast<float>(uv[i]->x);
        v.v = static_cast<float>(uv[i]->y);
        s.vertices.push_back(v);
        s.indices.push_back(first + static_cast<uint32_t>(i));
    }
}

void addQuad(RoofSurface& s, const P3& a, const P3& b, const P3& c, const P3& d, const P2& ua, const P2& ub, const P2& uc, const P2& ud,
             const P3& facing) {
    addTri(s, a, b, c, ua, ub, uc, facing);
    addTri(s, a, c, d, ua, uc, ud, facing);
}

// A board or beam: `from` to `to` along its middle, `across` and `up` its half sizes as vectors. Grain along u; every board
// takes its own strip of the picture.
void addBoard(RoofSurface& s, const P3& from, const P3& to, const P3& across, const P3& up, bool ends = true) {
    const double len = length3(to - from);
    if (len < 1.0e-4) {
        return;
    }
    const int64_t key = static_cast<int64_t>(std::floor((from.x + to.x) * 37.0)) * 131071 + static_cast<int64_t>(std::floor((from.y + to.y) * 37.0));
    const double u0 = shellShare(key, 11) * 3.0;
    const double v0 = shellShare(key, 17) * 3.0;
    const double w = 2.0 * length3(across);
    const double h = 2.0 * length3(up);
    const P3 a = from - across - up, b = from + across - up, c = from + across + up, d = from - across + up;
    const P3 along = to - from;
    const auto side = [&](const P3& p, const P3& q, double v, double size, const P3& facing) {
        addQuad(s, p, p + along, q + along, q, {u0, v}, {u0 + len, v}, {u0 + len, v + size}, {u0, v + size}, facing);
    };
    side(a, b, v0, w, up * -1.0);
    side(b, c, v0 + w, h, across);
    side(c, d, v0 + w + h, w, up);
    side(d, a, v0 + 2.0 * w + h, h, across * -1.0);
    if (ends) {
        addQuad(s, a, b, c, d, {u0, v0}, {u0 + w, v0}, {u0 + w, v0 + h}, {u0, v0 + h}, along * -1.0);
        addQuad(s, a + along, b + along, c + along, d + along, {u0, v0}, {u0 + w, v0}, {u0 + w, v0 + h}, {u0, v0 + h}, along);
    }
}

// A round pipe along a line of points.
void addPipe(RoofSurface& s, const std::vector<P3>& line, double radius) {
    constexpr int sides = 8;
    double along = 0.0;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        // Each joint's ring lies between the two stretches it joins.
        const auto ring = [&](size_t k, int n) {
            const P3 before = unit3(line[k] - line[k == 0 ? 0 : k - 1]);
            const P3 after = unit3(line[k + 1 < line.size() ? k + 1 : k] - line[k]);
            const P3 way = k == 0 ? after : k + 1 == line.size() ? before : unit3(before + after);
            const P3 side = unit3(cross3(way, std::abs(way.z) > 0.9 ? P3{1.0, 0.0, 0.0} : P3{0.0, 0.0, 1.0}));
            const P3 other = cross3(way, side);
            const double g = 2.0 * kShellPi * n / sides;
            return side * (std::cos(g) * radius) + other * (std::sin(g) * radius);
        };
        const double len = length3(line[i + 1] - line[i]);
        for (int n = 0; n < sides; ++n) {
            const P3 a = ring(i, n), b = ring(i, n + 1), c = ring(i + 1, n + 1), d = ring(i + 1, n);
            const double v = 2.0 * kShellPi * radius / sides;
            addQuad(s, line[i] + a, line[i] + b, line[i + 1] + c, line[i + 1] + d, {along, v * n}, {along, v * (n + 1)}, {along + len, v * (n + 1)},
                    {along + len, v * n}, a + b + c + d);
        }
        along += len;
    }
}

// ---- Flat polygons in plan -----------------------------------------------------------------------------------------

using Poly = std::vector<P2>;

struct HalfPlane {  // inside: nx * x + ny * y <= d
    double nx = 0.0;
    double ny = 0.0;
    double d = 0.0;
};

double polyArea(const Poly& p) {
    double sum = 0.0;
    for (size_t i = 0; i < p.size(); ++i) {
        const P2& a = p[i];
        const P2& b = p[(i + 1) % p.size()];
        sum += a.x * b.y - b.x * a.y;
    }
    return sum * 0.5;
}

Poly clipPoly(const Poly& p, const HalfPlane& h, bool inside) {
    Poly out;
    const double sign = inside ? 1.0 : -1.0;
    for (size_t i = 0; i < p.size(); ++i) {
        const P2& a = p[i];
        const P2& b = p[(i + 1) % p.size()];
        const double da = sign * (h.nx * a.x + h.ny * a.y - h.d);
        const double db = sign * (h.nx * b.x + h.ny * b.y - h.d);
        if (da <= 0.0) {
            out.push_back(a);
        }
        if ((da < 0.0 && db > 0.0) || (da > 0.0 && db < 0.0)) {
            const double t = da / (da - db);
            out.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t});
        }
    }
    if (out.size() < 3 || std::abs(polyArea(out)) < 1.0e-7) {
        out.clear();
    }
    return out;
}

// Takes a convex area out of a convex polygon; what is left, as convex polygons.
void subtractConvex(const Poly& p, const std::vector<HalfPlane>& area, std::vector<Poly>& out) {
    Poly left = p;
    std::vector<Poly> parts;
    for (const HalfPlane& h : area) {
        Poly outside = clipPoly(left, h, false);
        if (!outside.empty()) {
            parts.push_back(std::move(outside));
        }
        left = clipPoly(left, h, true);
        if (left.empty()) {
            break;
        }
    }
    if (left.empty()) {
        // Nothing of it was inside after all: keep the polygon whole.
        out.push_back(p);
        return;
    }
    for (Poly& part : parts) {
        out.push_back(std::move(part));
    }
}

std::vector<HalfPlane> rectPlanes(double x0, double y0, double x1, double y1) {
    return {{-1.0, 0.0, -x0}, {1.0, 0.0, x1}, {0.0, -1.0, -y0}, {0.0, 1.0, y1}};
}

struct Facet {
    Poly p;
    double a = 0.0, b = 0.0, c = 0.0;  // height = a x + b y + c
    double h(double x, double y) const { return a * x + b * y + c; }
    bool contains(double x, double y, double slack) const {
        const double turn = polyArea(p) >= 0.0 ? 1.0 : -1.0;
        for (size_t i = 0; i < p.size(); ++i) {
            const P2& s = p[i];
            const P2& e = p[(i + 1) % p.size()];
            const double len = std::hypot(e.x - s.x, e.y - s.y);
            if (len > 1.0e-9 && turn * ((e.x - s.x) * (y - s.y) - (e.y - s.y) * (x - s.x)) < -slack * len) {
                return false;
            }
        }
        return true;
    }
};

// Facets by the cells they touch, so an irregular roof stays quick.
class FacetIndex {
public:
    FacetIndex(const std::vector<Facet>& facets, int minX, int minY, int sizeX, int sizeY)
        : facets_(facets), x_(minX - 2), y_(minY - 2), w_(sizeX + 4), h_(sizeY + 4), cells_(static_cast<size_t>(w_) * static_cast<size_t>(h_)) {
        for (size_t i = 0; i < facets.size(); ++i) {
            double lx = 1.0e30, ly = 1.0e30, hx = -1.0e30, hy = -1.0e30;
            for (const P2& q : facets[i].p) {
                lx = std::min(lx, q.x);
                ly = std::min(ly, q.y);
                hx = std::max(hx, q.x);
                hy = std::max(hy, q.y);
            }
            for (int y = clampY(ly - 0.01); y <= clampY(hy + 0.01); ++y) {
                for (int x = clampX(lx - 0.01); x <= clampX(hx + 0.01); ++x) {
                    cells_[static_cast<size_t>(y) * static_cast<size_t>(w_) + static_cast<size_t>(x)].push_back(static_cast<int>(i));
                }
            }
        }
    }
    const std::vector<int>& near(double x, double y) const {
        return cells_[static_cast<size_t>(clampY(y)) * static_cast<size_t>(w_) + static_cast<size_t>(clampX(x))];
    }
    int at(double x, double y, int skip) const {
        for (const int i : near(x, y)) {
            if (i != skip && facets_[static_cast<size_t>(i)].contains(x, y, 1.0e-6)) {
                return i;
            }
        }
        return -1;
    }

private:
    int clampX(double x) const { return std::clamp(static_cast<int>(std::floor(x)) - x_, 0, w_ - 1); }
    int clampY(double y) const { return std::clamp(static_cast<int>(std::floor(y)) - y_, 0, h_ - 1); }
    const std::vector<Facet>& facets_;
    int x_, y_, w_, h_;
    std::vector<std::vector<int>> cells_;
};

}  // namespace

// ---- RoofMesh, RoofGrid --------------------------------------------------------------------------------------------

void RoofMesh::clear() {
    for (int i = 0; i < kRoofSlots; ++i) {
        body[static_cast<size_t>(i)] = RoofSurface{};
        trim[static_cast<size_t>(i)] = RoofSurface{};
    }
}

size_t RoofMesh::triangles() const {
    size_t n = 0;
    for (int i = 0; i < kRoofSlots; ++i) {
        n += (body[static_cast<size_t>(i)].indices.size() + trim[static_cast<size_t>(i)].indices.size()) / 3;
    }
    return n;
}

void RoofGrid::reset(int x, int y, int w, int h) {
    minX = x;
    minY = y;
    sizeX = std::max(0, w);
    sizeY = std::max(0, h);
    cells.assign(static_cast<size_t>(sizeX) * static_cast<size_t>(sizeY), 0);
}

uint8_t RoofGrid::at(int x, int y) const {
    if (x < minX || y < minY || x >= minX + sizeX || y >= minY + sizeY) {
        return 0;
    }
    return cells[static_cast<size_t>(y - minY) * static_cast<size_t>(sizeX) + static_cast<size_t>(x - minX)];
}

void RoofGrid::add(int x, int y, uint8_t bits) {
    if (x < minX || y < minY || x >= minX + sizeX || y >= minY + sizeY) {
        return;
    }
    uint8_t& cell = cells[static_cast<size_t>(y - minY) * static_cast<size_t>(sizeX) + static_cast<size_t>(x - minX)];
    cell = static_cast<uint8_t>(cell | bits);
}

bool RoofGrid::roofed(int x, int y) const {
    const uint8_t here = at(x, y);
    if ((here & (RoofCell::kCovered | RoofCell::kOther)) != 0) {
        return true;
    }
    if ((here & RoofCell::kWallBelow) == 0 || (here & RoofCell::kWallBeside) != 0) {
        return false;
    }
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const uint8_t side = at(x + dx, y + dy);
            // Carried by an inside cell beside it (another wall's own top doesn't count, or a roof would creep along a fence).
            if ((side & RoofCell::kCovered) != 0 && ((side & RoofCell::kWallBelow) == 0 || dx == 0 || dy == 0)) {
                return true;
            }
        }
    }
    return false;
}

uint16_t roofParts(const RoofGrid& grid, int x, int y) {
    if (!grid.roofed(x, y)) {
        return 0;
    }
    if ((grid.at(x, y) & RoofCell::kWallBelow) == 0) {
        return 0x1FF;
    }
    uint16_t bits = 0;
    for (int j = 0; j < 3; ++j) {
        for (int i = 0; i < 3; ++i) {
            const int dx = i - 1;
            const int dy = j - 1;
            const bool here = (dx == 0 || grid.roofed(x + dx, y)) && (dy == 0 || grid.roofed(x, y + dy)) &&
                              (dx == 0 || dy == 0 || grid.roofed(x + dx, y + dy));
            if (here) {
                bits = static_cast<uint16_t>(bits | (1u << (j * 3 + i)));
            }
        }
    }
    return bits;
}

namespace {

// The thirds of the cells as one fine grid: where the covered area ends, and what is on the other side.
struct Parts {
    const RoofGrid& grid;
    std::vector<uint16_t> bits;
    explicit Parts(const RoofGrid& g) : grid(g), bits(g.cells.size(), 0) {
        for (int y = 0; y < g.sizeY; ++y) {
            for (int x = 0; x < g.sizeX; ++x) {
                bits[static_cast<size_t>(y) * static_cast<size_t>(g.sizeX) + static_cast<size_t>(x)] = roofParts(g, g.minX + x, g.minY + y);
            }
        }
    }
    // Fine coordinates count from the grid's corner, three to a cell.
    bool on(int fx, int fy) const {
        if (fx < 0 || fy < 0 || fx >= grid.sizeX * 3 || fy >= grid.sizeY * 3) {
            return false;
        }
        const uint16_t cell = bits[static_cast<size_t>(fy / 3) * static_cast<size_t>(grid.sizeX) + static_cast<size_t>(fx / 3)];
        return (cell >> ((fy % 3) * 3 + fx % 3) & 1u) != 0;
    }
    static double line(int origin, int f) {
        constexpr double at[3] = {0.0, kRoofPartLow, kRoofPartHigh};
        return static_cast<double>(origin + f / 3) + at[f % 3];
    }
    double x(int f) const { return line(grid.minX, f); }
    double y(int f) const { return line(grid.minY, f); }
};

struct Edge {  // one stretch of the covered area's outline, with the covered side on its inside
    P2 a;
    P2 b;
    P2 out;
    bool cornerA = false;  // the outline turns outward there (a convex corner)
    bool cornerB = false;
    int cellX = 0;
    int cellY = 0;
};

// The outline, one stretch per cell and straight run within it.
std::vector<Edge> outlineOf(const Parts& parts) {
    std::vector<Edge> out;
    const int w = parts.grid.sizeX * 3;
    const int h = parts.grid.sizeY * 3;
    for (int side = 0; side < 4; ++side) {
        const bool alongX = side < 2;  // the edge runs along x (its outside is -y or +y)
        const int step = side % 2 == 0 ? -1 : 1;
        const int lines = alongX ? h : w;
        const int run = alongX ? w : h;
        const auto covered = [&](int along, int across) { return alongX ? parts.on(along, across) : parts.on(across, along); };
        for (int across = 0; across < lines; ++across) {
            int start = -1;
            for (int along = 0; along <= run; ++along) {
                const bool edge = along < run && covered(along, across) && !covered(along, across + step);
                if (start >= 0 && (!edge || along % 3 == 0)) {
                    const double level = alongX ? parts.y(step < 0 ? across : across + 1) : parts.x(step < 0 ? across : across + 1);
                    const double s0 = alongX ? parts.x(start) : parts.y(start);
                    const double s1 = alongX ? parts.x(along) : parts.y(along);
                    Edge e;
                    e.a = alongX ? P2{s0, level} : P2{level, s0};
                    e.b = alongX ? P2{s1, level} : P2{level, s1};
                    e.out = alongX ? P2{0.0, static_cast<double>(step)} : P2{static_cast<double>(step), 0.0};
                    e.cornerA = !covered(start - 1, across);
                    e.cornerB = !covered(along, across);
                    e.cellX = parts.grid.minX + (alongX ? start : across) / 3;
                    e.cellY = parts.grid.minY + (alongX ? across : start) / 3;
                    out.push_back(e);
                    start = -1;
                }
                if (edge && start < 0) {
                    start = along;
                }
            }
        }
    }
    return out;
}

// Walls that run corner to corner: the half of the diagonal wall that the square cells leave open.
void diagonalStrips(const RoofGrid& grid, int x, int y, std::vector<Poly>& out) {
    const auto wall = [&](int cx, int cy) { return (grid.at(cx, cy) & RoofCell::kWallBelow) != 0; };
    if (!wall(x, y) || !grid.roofed(x, y)) {
        return;
    }
    for (int dy = -1; dy <= 1; dy += 2) {
        for (int dx = -1; dx <= 1; dx += 2) {
            if (!wall(x + dx, y + dy) || !grid.roofed(x + dx, y + dy) || wall(x + dx, y) || wall(x, y + dy)) {
                continue;
            }
            const bool sideX = grid.roofed(x + dx, y);
            const bool sideY = grid.roofed(x, y + dy);
            if (sideX && sideY) {
                continue;  // covered on both sides already
            }
            // From the wall's middle to the cell's corner, as wide as the wall.
            const double half = (0.5 - kShellWallInset) * std::sqrt(0.5);
            const double mx = x + 0.5, my = y + 0.5;
            const double ex = mx + dx * 0.5, ey = my + dy * 0.5;
            const double px = -dy * half, py = dx * half;
            out.push_back({{mx - px, my - py}, {ex - px, ey - py}, {ex + px, ey + py}, {mx + px, my + py}});
        }
    }
}

}  // namespace

// ---- Decks ---------------------------------------------------------------------------------------------------------

void buildRoofDeck(const RoofGrid& grid, const RoofDeck& deck, const RoofGround& ground, RoofMesh& out) {
    const Parts parts(grid);
    const auto drawn = [&](int x, int y) {
        if ((grid.at(x, y) & RoofCell::kOther) != 0) {
            return false;
        }
        return deck.onlySizeX <= 0 || (x >= deck.onlyX && y >= deck.onlyY && x < deck.onlyX + deck.onlySizeX && y < deck.onlyY + deck.onlySizeY);
    };
    const auto z = [&](double x, double y) { return static_cast<double>(ground(static_cast<float>(x), static_cast<float>(y))); };
    const auto at = [&](double x, double y, double lift) { return P3{x, y, z(x, y) + lift}; };
    const P3 up{0.0, 0.0, 1.0};
    const P3 down{0.0, 0.0, -1.0};
    const double t = static_cast<double>(deck.thickness);
    RoofSurface& top = out.body[static_cast<size_t>(deck.top)];
    RoofSurface& boards = out.body[static_cast<size_t>(RoofSlot::Boards)];
    RoofSurface& timber = out.body[static_cast<size_t>(RoofSlot::Timber)];
    const auto rect = [&](double x0, double y0, double x1, double y1) {
        addQuad(top, at(x0, y0, 0.0), at(x1, y0, 0.0), at(x1, y1, 0.0), at(x0, y1, 0.0), {x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, up);
        // The boards underneath lie across the beams, half a picture away from the ones on top.
        addQuad(boards, at(x0, y0, -t), at(x1, y0, -t), at(x1, y1, -t), at(x0, y1, -t), {x0 + 0.83, y0 + 1.07}, {x1 + 0.83, y0 + 1.07},
                {x1 + 0.83, y1 + 1.07}, {x0 + 0.83, y1 + 1.07}, down);
    };
    for (int cy = 0; cy < grid.sizeY; ++cy) {
        for (int cx = 0; cx < grid.sizeX; ++cx) {
            const int x = grid.minX + cx;
            const int y = grid.minY + cy;
            const uint16_t bits = parts.bits[static_cast<size_t>(cy) * static_cast<size_t>(grid.sizeX) + static_cast<size_t>(cx)];
            if (bits == 0 || !drawn(x, y)) {
                continue;
            }
            if (bits == 0x1FF) {
                rect(x, y, x + 1.0, y + 1.0);
            } else {
                for (int j = 0; j < 3; ++j) {
                    for (int i = 0; i < 3;) {
                        if ((bits >> (j * 3 + i) & 1u) == 0) {
                            ++i;
                            continue;
                        }
                        int e = i;
                        while (e < 3 && (bits >> (j * 3 + e) & 1u) != 0) {
                            ++e;
                        }
                        rect(parts.x(cx * 3 + i), parts.y(cy * 3 + j), parts.x(cx * 3 + e), parts.y(cy * 3 + j + 1));
                        i = e;
                    }
                }
                std::vector<Poly> strips;
                diagonalStrips(grid, x, y, strips);
                for (const Poly& s : strips) {
                    const double lift = -0.001;
                    addQuad(top, at(s[0].x, s[0].y, lift), at(s[1].x, s[1].y, lift), at(s[2].x, s[2].y, lift), at(s[3].x, s[3].y, lift), s[0], s[1], s[2],
                            s[3], up);
                    addQuad(boards, at(s[0].x, s[0].y, 0.001 - t), at(s[1].x, s[1].y, 0.001 - t), at(s[2].x, s[2].y, 0.001 - t),
                            at(s[3].x, s[3].y, 0.001 - t), s[0], s[1], s[2], s[3], down);
                    for (int k = 0; k < 4; k += 2) {
                        const P2& a = s[static_cast<size_t>(k)];
                        const P2& b = s[static_cast<size_t>(k + 1)];
                        const P2& far = s[static_cast<size_t>((k + 2) % 4)];
                        const P3 face{a.x - far.x + b.x - s[static_cast<size_t>((k + 3) % 4)].x, a.y - far.y + b.y - s[static_cast<size_t>((k + 3) % 4)].y, 0.0};
                        addQuad(timber, at(a.x, a.y, -t), at(b.x, b.y, -t), at(b.x, b.y, 0.0), at(a.x, a.y, 0.0), {0.0, 0.0}, {0.71, 0.0}, {0.71, t},
                                {0.0, t}, face);
                    }
                }
            }
            // Beams under it, on the lines between cells so lamps in the middle of a cell hang free.
            if (deck.beams && x % 2 == 0 && bits == 0x1FF && parts.on(cx * 3 - 1, cy * 3 + 1)) {
                const double sag = t + 0.06;
                addBoard(out.trim[static_cast<size_t>(RoofSlot::Timber)], at(x, y, -sag), at(x, y + 1.0, -sag), {0.055, 0.0, 0.0}, {0.0, 0.0, 0.06}, false);
            }
        }
    }
    // The fascia: a board round every edge, a little proud of the deck and of the wall under it.
    constexpr double proud = 0.028;
    for (const Edge& e : outlineOf(parts)) {
        if (!drawn(e.cellX, e.cellY)) {
            continue;
        }
        const P2 dir{e.b.x - e.a.x, e.b.y - e.a.y};
        const double len = std::hypot(dir.x, dir.y);
        const P2 d{dir.x / len, dir.y / len};
        const double ea = e.cornerA ? proud : 0.0;
        const double eb = e.cornerB ? proud : 0.0;
        const P3 a = at(e.a.x, e.a.y, 0.0) + P3{e.out.x * proud * 0.5 - d.x * ea, e.out.y * proud * 0.5 - d.y * ea, 0.006 - t * 0.5};
        const P3 b = at(e.b.x, e.b.y, 0.0) + P3{e.out.x * proud * 0.5 + d.x * eb, e.out.y * proud * 0.5 + d.y * eb, 0.006 - t * 0.5};
        addBoard(timber, a, b, {e.out.x * proud * 0.5, e.out.y * proud * 0.5, 0.0}, {0.0, 0.0, t * 0.5 + 0.012}, e.cornerA || e.cornerB);
    }
}

// ---- How a pitched roof rises --------------------------------------------------------------------------------------

double RoofPiece::height(double x, double y) const {
    return rise * (1.0 - std::abs((ridgeAlongX ? y : x) - middle) / half);
}

bool RoofPiece::covers(double x, double y) const {
    const double along = ridgeAlongX ? x : y;
    const double across = ridgeAlongX ? y : x;
    return along >= from && along <= to && std::abs(across - middle) <= half;
}

bool RoofPlan::wants(int x, int y) const {
    return x >= minX_ && y >= minY_ && x < minX_ + sizeX_ && y < minY_ + sizeY_ &&
           wanted_[static_cast<size_t>(y - minY_) * static_cast<size_t>(sizeX_) + static_cast<size_t>(x - minX_)] != 0;
}

void RoofPlan::build(int minX, int minY, int sizeX, int sizeY, const std::vector<uint8_t>& wanted, const RoofPitch& pitch) {
    // Only the part of the grid that has roof on it: a lean-to rises over exactly that.
    int lx = sizeX, ly = sizeY, hx = -1, hy = -1;
    const auto given = [&](int x, int y) {
        const size_t i = static_cast<size_t>(y) * static_cast<size_t>(sizeX) + static_cast<size_t>(x);
        return i < wanted.size() && wanted[i] != 0;
    };
    for (int y = 0; y < sizeY; ++y) {
        for (int x = 0; x < sizeX; ++x) {
            if (given(x, y)) {
                lx = std::min(lx, x);
                ly = std::min(ly, y);
                hx = std::max(hx, x);
                hy = std::max(hy, y);
            }
        }
    }
    minX_ = minX + (hx < 0 ? 0 : lx);
    minY_ = minY + (hy < 0 ? 0 : ly);
    sizeX_ = hx < 0 ? 0 : hx - lx + 1;
    sizeY_ = hy < 0 ? 0 : hy - ly + 1;
    wanted_.assign(static_cast<size_t>(sizeX_) * static_cast<size_t>(sizeY_), 0);
    for (int y = 0; y < sizeY_; ++y) {
        for (int x = 0; x < sizeX_; ++x) {
            wanted_[static_cast<size_t>(y) * static_cast<size_t>(sizeX_) + static_cast<size_t>(x)] = given(lx + x, ly + y) ? 1 : 0;
        }
    }
    pitch_ = pitch;
    pieces_.clear();
    hip_.clear();
    hipped_ = false;
    rise_ = 0.0;
    if (sizeX_ == 0) {
        return;
    }
    if (pitch_.shed) {
        const bool alongX = pitch_.shedUp == 1 || pitch_.shedUp == 3;
        rise_ = std::min(pitch_.maxRise, static_cast<double>(alongX ? sizeX_ : sizeY_) * pitch_.slope);
        return;
    }
    split();
    if (pieces_.size() > static_cast<size_t>(kShellMaxPieces)) {
        pieces_.clear();
        hip();
    }
}

void RoofPlan::split() {
    std::vector<uint8_t> left = wanted_;
    const auto open = [&](int x, int y) { return left[static_cast<size_t>(y) * static_cast<size_t>(sizeX_) + static_cast<size_t>(x)] != 0; };
    struct Box {
        int x0, y0, x1, y1;
    };
    std::vector<Box> boxes;
    std::vector<int> tall(static_cast<size_t>(sizeX_), 0);
    while (static_cast<int>(boxes.size()) <= kShellMaxPieces) {
        // The best rectangle of cells still open: big, and rather wide than long and thin.
        std::fill(tall.begin(), tall.end(), 0);
        Box best{0, 0, 0, 0};
        int64_t bestScore = 0;
        for (int y = 0; y < sizeY_; ++y) {
            for (int x = 0; x < sizeX_; ++x) {
                tall[static_cast<size_t>(x)] = open(x, y) ? tall[static_cast<size_t>(x)] + 1 : 0;
            }
            for (int x = 0; x < sizeX_; ++x) {
                int h = tall[static_cast<size_t>(x)];
                for (int x0 = x; x0 >= 0 && h > 0; --x0) {
                    h = std::min(h, tall[static_cast<size_t>(x0)]);
                    const int w = x - x0 + 1;
                    const int64_t score = static_cast<int64_t>(w) * h * std::min(w, h);
                    if (h > 0 && score > bestScore) {
                        bestScore = score;
                        best = Box{x0, y - h + 1, x + 1, y + 1};
                    }
                }
            }
        }
        if (bestScore == 0) {
            break;
        }
        for (int y = best.y0; y < best.y1; ++y) {
            for (int x = best.x0; x < best.x1; ++x) {
                left[static_cast<size_t>(y) * static_cast<size_t>(sizeX_) + static_cast<size_t>(x)] = 0;
            }
        }
        boxes.push_back(best);
    }
    for (size_t i = 0; i < boxes.size(); ++i) {
        const Box& b = boxes[i];
        RoofPiece p;
        p.x0 = minX_ + b.x0;
        p.y0 = minY_ + b.y0;
        p.x1 = minX_ + b.x1;
        p.y1 = minY_ + b.y1;
        // Which earlier rectangle it leans against, and on which side.
        int host = -1;
        bool hostSideX = false;  // it touches the host's left or right side
        double contact = 0.0;
        for (size_t k = 0; k < i; ++k) {
            const RoofPiece& q = pieces_[k];
            const double overX = std::min(p.x1, q.x1) - std::max(p.x0, q.x0);
            const double overY = std::min(p.y1, q.y1) - std::max(p.y0, q.y0);
            const bool sideX = std::abs(overX) < 0.5 && overY > 0.5;
            const bool sideY = std::abs(overY) < 0.5 && overX > 0.5;
            const double touch = sideX ? overY : sideY ? overX : 0.0;
            if (touch > contact) {
                contact = touch;
                host = static_cast<int>(k);
                hostSideX = sideX;
            }
        }
        const int w = b.x1 - b.x0;
        const int h = b.y1 - b.y0;
        double cap = pitch_.maxRise;
        if (host < 0) {
            p.ridgeAlongX = w > h;
        } else {
            // Away from the host's eave its ridge runs straight out; at the host's end it carries the host's ridge on.
            p.ridgeAlongX = hostSideX;
            cap = std::min(cap, pieces_[static_cast<size_t>(host)].rise);
        }
        p.half = (p.ridgeAlongX ? h : w) * 0.5;
        p.middle = p.ridgeAlongX ? (p.y0 + p.y1) * 0.5 : (p.x0 + p.x1) * 0.5;
        p.rise = std::min(cap, p.half * pitch_.slope);
        p.from = p.ridgeAlongX ? p.x0 : p.y0;
        p.to = p.ridgeAlongX ? p.x1 : p.y1;
        pieces_.push_back(p);
        rise_ = std::max(rise_, p.rise);
    }
    // Every end that meets a neighbour's eave reaches in under its slope as far as the neighbour's ridge.
    const std::vector<RoofPiece> plain = pieces_;
    for (size_t i = 0; i < pieces_.size(); ++i) {
        RoofPiece& p = pieces_[i];
        for (size_t k = 0; k < plain.size(); ++k) {
            const RoofPiece& q = plain[k];
            if (k == i) {
                continue;
            }
            const double lo = p.ridgeAlongX ? p.y0 : p.x0, hi = p.ridgeAlongX ? p.y1 : p.x1;
            const double qlo = p.ridgeAlongX ? q.y0 : q.x0, qhi = p.ridgeAlongX ? q.y1 : q.x1;
            if (std::min(hi, qhi) - std::max(lo, qlo) < 0.5) {
                continue;
            }
            const double qFrom = p.ridgeAlongX ? q.x0 : q.y0, qTo = p.ridgeAlongX ? q.x1 : q.y1;
            const bool whole = qlo <= lo + 0.01 && qhi >= hi - 0.01;
            const bool reach = q.ridgeAlongX != p.ridgeAlongX && whole && q.rise >= p.rise - 1.0e-9 && (k < i || q.rise > p.rise + 1.0e-9);
            if (std::abs(qFrom - (p.ridgeAlongX ? p.x1 : p.y1)) < 0.01) {
                p.joinedTo = p.joinedTo || whole;
                if (reach) {
                    p.to = q.middle;
                }
            }
            if (std::abs(qTo - (p.ridgeAlongX ? p.x0 : p.y0)) < 0.01) {
                p.joinedFrom = p.joinedFrom || whole;
                if (reach) {
                    p.from = q.middle;
                }
            }
        }
    }
}

void RoofPlan::hip() {
    hipped_ = true;
    const int w = sizeX_ * 2 + 1;
    const int h = sizeY_ * 2 + 1;
    // Steps to the nearest outside point, king's moves: slopes rise evenly from every edge.
    constexpr int far = 1 << 20;
    hip_.assign(static_cast<size_t>(w) * static_cast<size_t>(h), far);
    const auto idx = [w](int x, int y) { return static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x); };
    const auto in = [&](int hx, int hy) {  // a half-cell square is part of the roof
        return hx >= 0 && hy >= 0 && hx < w - 1 && hy < h - 1 && wanted_[static_cast<size_t>(hy / 2) * static_cast<size_t>(sizeX_) + static_cast<size_t>(hx / 2)] != 0;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (!in(x, y) || !in(x - 1, y) || !in(x, y - 1) || !in(x - 1, y - 1)) {
                hip_[idx(x, y)] = 0;
            }
        }
    }
    for (int pass = 0; pass < 2; ++pass) {
        for (int k = 0; k < w * h; ++k) {
            const int i = pass == 0 ? k : w * h - 1 - k;
            const int x = i % w;
            const int y = i / w;
            int& here = hip_[idx(x, y)];
            const int s = pass == 0 ? -1 : 1;
            const int nx[4] = {x + s, x - 1, x, x + 1};
            const int ny[4] = {y, y + s, y + s, y + s};
            for (int n = 0; n < 4; ++n) {
                if (nx[n] >= 0 && ny[n] >= 0 && nx[n] < w && ny[n] < h) {
                    here = std::min(here, hip_[idx(nx[n], ny[n])] + 1);
                }
            }
        }
    }
    for (const int d : hip_) {
        rise_ = std::max(rise_, std::min(pitch_.maxRise, d * 0.5 * pitch_.slope));
    }
}

double RoofPlan::hipAt(int halfX, int halfY) const {
    const int w = sizeX_ * 2 + 1;
    const int h = sizeY_ * 2 + 1;
    if (hip_.empty() || halfX < 0 || halfY < 0 || halfX >= w || halfY >= h) {
        return 0.0;
    }
    return std::min(pitch_.maxRise, hip_[static_cast<size_t>(halfY) * static_cast<size_t>(w) + static_cast<size_t>(halfX)] * 0.5 * pitch_.slope);
}

double RoofPlan::heightAt(double x, double y) const {
    if (!wants(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)))) {
        return 0.0;
    }
    if (pitch_.shed) {
        switch (pitch_.shedUp) {
            case 1: return rise_ * (x - minX_) / sizeX_;
            case 2: return rise_ * (1.0 - (y - minY_) / sizeY_);
            case 3: return rise_ * (1.0 - (x - minX_) / sizeX_);
            default: return rise_ * (y - minY_) / sizeY_;
        }
    }
    if (hipped_) {
        const double fx = (x - minX_) * 2.0;
        const double fy = (y - minY_) * 2.0;
        const int ix = static_cast<int>(std::floor(fx));
        const int iy = static_cast<int>(std::floor(fy));
        const double u = fx - ix;
        const double v = fy - iy;
        const double a = hipAt(ix, iy) * (1.0 - u) + hipAt(ix + 1, iy) * u;
        const double b = hipAt(ix, iy + 1) * (1.0 - u) + hipAt(ix + 1, iy + 1) * u;
        return a * (1.0 - v) + b * v;
    }
    double best = 0.0;
    for (const RoofPiece& p : pieces_) {
        if (p.covers(x, y)) {
            best = std::max(best, p.height(x, y));
        }
    }
    return best;
}

// ---- Pitched roofs -------------------------------------------------------------------------------------------------

namespace {

struct Ends {
    double from = 0.0, to = 0.0, low = 0.0, high = 0.0;  // how far a piece hangs over its cells at each side
};

class PitchedBuilder {
public:
    PitchedBuilder(const RoofPitchedInput& in, const RoofGround& ground, RoofMesh& out) : in_(in), grid_(in.grid), ground_(ground), out_(out) {}
    void run();

private:
    double base(double x, double y) const { return static_cast<double>(ground_(static_cast<float>(x), static_cast<float>(y))); }
    P3 at(double x, double y, double h) const { return {x, y, base(x, y) + h}; }
    RoofSurface& body(RoofSlot s) { return out_.body[static_cast<size_t>(s)]; }
    RoofSurface& trim(RoofSlot s) { return out_.trim[static_cast<size_t>(s)]; }
    bool wanted(int x, int y) const { return plan_.wants(x, y); }
    double overhang(double x, double y, double nx, double ny, bool eave) const;
    void makeFacets();
    void cutMissing();
    void drawCover(const Facet& f);
    void drawEdges(size_t index);
    void drawRidge(const P2& a, const P2& b, const Facet& f, const Facet& g, bool valley, int64_t key);
    void drawEave(const P2& a, const P2& b, const P2& out, const Facet& f);
    void drawSides();
    void drawVents();
    bool inMissing(double x, double y) const;

    const RoofPitchedInput& in_;
    RoofGrid grid_;
    const RoofGround& ground_;
    RoofMesh& out_;
    RoofPlan plan_;
    std::vector<Facet> facets_;
    const FacetIndex* index_ = nullptr;
};

// How far the roof hangs over a side, from what is under and beside its middle.
double PitchedBuilder::overhang(double x, double y, double nx, double ny, bool eave) const {
    const int ox = static_cast<int>(std::floor(x + nx * 0.5));
    const int oy = static_cast<int>(std::floor(y + ny * 0.5));
    if ((grid_.at(ox, oy) & RoofCell::kWallBeside) != 0) {
        return kShellVergeBeside;
    }
    if (wanted(ox, oy)) {
        return 0.0;
    }
    const int ix = static_cast<int>(std::floor(x - nx * 0.5));
    const int iy = static_cast<int>(std::floor(y - ny * 0.5));
    const bool wall = (grid_.at(ix, iy) & RoofCell::kWallBelow) != 0;
    if (eave) {
        return wall ? kShellEave : kShellEaveBare;
    }
    return wall ? kShellVerge : kShellEaveBare;
}

void PitchedBuilder::makeFacets() {
    if (plan_.pitch().shed) {
        // One plane over all the cells, row by row.
        const int up = plan_.pitch().shedUp;
        const double x0 = plan_.minX(), y0 = plan_.minY(), x1 = x0 + plan_.sizeX(), y1 = y0 + plan_.sizeY();
        Facet f;
        const double r = plan_.rise();
        if (up == 0) {
            f.b = r / (y1 - y0);
            f.c = -f.b * y0;
        } else if (up == 2) {
            f.b = -r / (y1 - y0);
            f.c = -f.b * y1;
        } else if (up == 1) {
            f.a = r / (x1 - x0);
            f.c = -f.a * x0;
        } else {
            f.a = -r / (x1 - x0);
            f.c = -f.a * x1;
        }
        // Runs of cells of one row that repeat below join into one rectangle; the outer ones hang over.
        std::vector<uint8_t> done(static_cast<size_t>(plan_.sizeX()) * static_cast<size_t>(plan_.sizeY()), 0);
        const auto seen = [&](int x, int y) -> uint8_t& {
            return done[static_cast<size_t>(y - plan_.minY()) * static_cast<size_t>(plan_.sizeX()) + static_cast<size_t>(x - plan_.minX())];
        };
        for (int y = plan_.minY(); y < plan_.minY() + plan_.sizeY(); ++y) {
            for (int x = plan_.minX(); x < plan_.minX() + plan_.sizeX(); ++x) {
                if (!wanted(x, y) || seen(x, y) != 0) {
                    continue;
                }
                int ex = x;
                while (wanted(ex, y) && seen(ex, y) == 0) {
                    ++ex;
                }
                int ey = y + 1;
                const auto rowSame = [&](int row) {
                    if (wanted(x - 1, row) || wanted(ex, row)) {
                        return false;
                    }
                    for (int k = x; k < ex; ++k) {
                        if (!wanted(k, row) || seen(k, row) != 0) {
                            return false;
                        }
                    }
                    return true;
                };
                while (rowSame(ey)) {
                    ++ey;
                }
                for (int j = y; j < ey; ++j) {
                    for (int k = x; k < ex; ++k) {
                        seen(k, j) = 1;
                    }
                }
                const double mx = (x + ex) * 0.5, my = (y + ey) * 0.5;
                const double l = overhang(x, my, -1.0, 0.0, up == 1), rr = overhang(ex, my, 1.0, 0.0, up == 3);
                const auto side = [&](double line, double dir, bool eave) {
                    // Only where the whole edge is free: a longer neighbour row would lie under it.
                    for (int k = x; k < ex; ++k) {
                        if (wanted(k, static_cast<int>(std::floor(line + dir * 0.5)))) {
                            return 0.0;
                        }
                    }
                    return overhang(mx, line, 0.0, dir, eave);
                };
                const double d = side(y, -1.0, up == 0), u = side(ey, 1.0, up == 2);
                Facet g = f;
                g.p = {{x - l, y - d}, {ex + rr, y - d}, {ex + rr, ey + u}, {x - l, ey + u}};
                facets_.push_back(std::move(g));
            }
        }
        return;
    }
    if (plan_.hipped()) {
        for (int y = 0; y < plan_.sizeY() * 2; ++y) {
            for (int x = 0; x < plan_.sizeX() * 2; ++x) {
                if (!wanted(plan_.minX() + x / 2, plan_.minY() + y / 2)) {
                    continue;
                }
                const double x0 = plan_.minX() + x * 0.5, y0 = plan_.minY() + y * 0.5;
                const P2 c[4] = {{x0, y0}, {x0 + 0.5, y0}, {x0 + 0.5, y0 + 0.5}, {x0, y0 + 0.5}};
                const double h[4] = {plan_.hipAt(x, y), plan_.hipAt(x + 1, y), plan_.hipAt(x + 1, y + 1), plan_.hipAt(x, y + 1)};
                const auto add = [&](std::initializer_list<int> corners) {
                    const int* k = corners.begin();
                    const P2 &p = c[k[0]], &q = c[k[1]], &r = c[k[2]];
                    const double hp = h[k[0]], hq = h[k[1]], hr = h[k[2]];
                    const double det = (q.x - p.x) * (r.y - p.y) - (r.x - p.x) * (q.y - p.y);
                    Facet f;
                    f.a = ((hq - hp) * (r.y - p.y) - (hr - hp) * (q.y - p.y)) / det;
                    f.b = ((q.x - p.x) * (hr - hp) - (r.x - p.x) * (hq - hp)) / det;
                    f.c = hp - f.a * p.x - f.b * p.y;
                    for (const int i : corners) {
                        f.p.push_back(c[i]);
                    }
                    facets_.push_back(std::move(f));
                };
                if (std::abs(h[0] + h[2] - h[1] - h[3]) < 1.0e-9) {
                    add({0, 1, 2, 3});
                } else if (std::abs(h[0] - h[2]) > std::abs(h[1] - h[3])) {
                    add({0, 1, 2});
                    add({0, 2, 3});
                } else {
                    add({1, 2, 3});
                    add({1, 3, 0});
                }
            }
        }
        // The eaves: a strip out from every outer edge, on the same slope.
        const double drop = kShellEave * plan_.pitch().slope;
        for (int y = plan_.minY(); y < plan_.minY() + plan_.sizeY(); ++y) {
            for (int x = plan_.minX(); x < plan_.minX() + plan_.sizeX(); ++x) {
                if (!wanted(x, y)) {
                    continue;
                }
                constexpr int kDx[4] = {1, -1, 0, 0};
                constexpr int kDy[4] = {0, 0, 1, -1};
                for (int k = 0; k < 4; ++k) {
                    if (wanted(x + kDx[k], y + kDy[k])) {
                        continue;
                    }
                    const double nx = kDx[k], ny = kDy[k];
                    const double tx = -ny, ty = nx;
                    const double cx = x + 0.5 + nx * 0.5, cy = y + 0.5 + ny * 0.5;
                    const auto corner = [&](double sign) {
                        // Mitred at an outer corner, met by the neighbour's strip at an inner one.
                        const int sx = static_cast<int>(std::lround(tx * sign)), sy = static_cast<int>(std::lround(ty * sign));
                        const bool ahead = wanted(x + kDx[k] + sx, y + kDy[k] + sy);
                        const bool beside = wanted(x + sx, y + sy);
                        const double grow = ahead ? -kShellEave : beside ? 0.0 : kShellEave;
                        return P2{cx + tx * sign * (0.5 + grow) + nx * kShellEave, cy + ty * sign * (0.5 + grow) + ny * kShellEave};
                    };
                    Facet f;
                    f.a = -nx * drop / kShellEave;
                    f.b = -ny * drop / kShellEave;
                    f.c = -f.a * cx - f.b * cy;
                    f.p = {{cx - tx * 0.5, cy - ty * 0.5}, {cx + tx * 0.5, cy + ty * 0.5}, corner(1.0), corner(-1.0)};
                    facets_.push_back(std::move(f));
                }
            }
        }
        return;
    }
    const std::vector<RoofPiece>& pieces = plan_.pieces();
    struct Side {  // one slope of one piece, over the whole of its rectangle
        size_t piece;
        double a, b, c;
        double x0, y0, x1, y1;       // the slope's half, hanging over
        double wx0, wy0, wx1, wy1;   // the whole piece, hanging over
    };
    std::vector<Side> sides;
    for (size_t i = 0; i < pieces.size(); ++i) {
        const RoofPiece& p = pieces[i];
        Ends e;
        const auto endOver = [&](double line, double dir, bool joined) {
            if (joined) {
                return 0.0;
            }
            return p.ridgeAlongX ? overhang(line, p.middle, dir, 0.0, false) : overhang(p.middle, line, 0.0, dir, false);
        };
        const double edgeFrom = p.ridgeAlongX ? p.x0 : p.y0;
        const double edgeTo = p.ridgeAlongX ? p.x1 : p.y1;
        e.from = std::abs(p.from - edgeFrom) > 0.01 ? 0.0 : endOver(edgeFrom, -1.0, p.joinedFrom);
        e.to = std::abs(p.to - edgeTo) > 0.01 ? 0.0 : endOver(edgeTo, 1.0, p.joinedTo);
        const auto sideOver = [&](double line, double dir) {
            // Along an eave the free cells decide: where a neighbour's roof joins, the valley takes over by itself.
            double most = 0.0;
            for (double s = edgeFrom + 0.5; s < edgeTo; s += 1.0) {
                most = std::max(most, p.ridgeAlongX ? overhang(s, line, 0.0, dir, true) : overhang(line, s, dir, 0.0, true));
            }
            return most;
        };
        e.low = sideOver(p.middle - p.half, -1.0);
        e.high = sideOver(p.middle + p.half, 1.0);
        const double s = p.rise / p.half;
        const double f0 = p.from - e.from, f1 = p.to + e.to;
        const double lo = p.middle - p.half - e.low, hi = p.middle + p.half + e.high;
        for (int k = 0; k < 2; ++k) {
            Side side{};
            side.piece = i;
            const double g = k == 0 ? s : -s;
            const double c0 = k == 0 ? lo : p.middle, c1 = k == 0 ? p.middle : hi;
            if (p.ridgeAlongX) {
                side.b = g;
                side.x0 = f0, side.x1 = f1, side.y0 = c0, side.y1 = c1;
                side.wx0 = f0, side.wx1 = f1, side.wy0 = lo, side.wy1 = hi;
            } else {
                side.a = g;
                side.x0 = c0, side.x1 = c1, side.y0 = f0, side.y1 = f1;
                side.wx0 = lo, side.wx1 = hi, side.wy0 = f0, side.wy1 = f1;
            }
            side.c = p.rise - g * p.middle;
            sides.push_back(side);
        }
    }
    for (const Side& s : sides) {
        std::vector<Poly> left{{{s.x0, s.y0}, {s.x1, s.y0}, {s.x1, s.y1}, {s.x0, s.y1}}};
        for (size_t j = 0; j < pieces.size(); ++j) {
            if (j == s.piece) {
                continue;
            }
            // Where piece j lies higher: inside its rectangle, under neither of its slopes.
            const Side& q0 = sides[j * 2];
            const Side& q1 = sides[j * 2 + 1];
            const double edge = j < s.piece ? 1.0e-7 : -1.0e-7;
            std::vector<HalfPlane> area = rectPlanes(q0.wx0, q0.wy0, q0.wx1, q0.wy1);
            const Side* const both[2] = {&q0, &q1};
            bool never = false;
            for (const Side* q : both) {
                HalfPlane h{s.a - q->a, s.b - q->b, q->c - s.c + edge};
                if (std::abs(h.nx) + std::abs(h.ny) < 1.0e-9) {
                    never = never || h.d < 0.0;
                    continue;
                }
                area.push_back(h);
            }
            if (never) {
                continue;
            }
            std::vector<Poly> next;
            for (const Poly& poly : left) {
                subtractConvex(poly, area, next);
            }
            left = std::move(next);
        }
        for (Poly& poly : left) {
            Facet f;
            f.p = std::move(poly);
            f.a = s.a;
            f.b = s.b;
            f.c = s.c;
            facets_.push_back(std::move(f));
        }
    }
}

bool PitchedBuilder::inMissing(double x, double y) const {
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    if (wanted(cx, cy)) {
        return (grid_.at(cx, cy) & RoofCell::kMissing) != 0;
    }
    // Hanging over: it goes with the cell it hangs from.
    int best = -1;
    double near = 1.0e30;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (wanted(cx + dx, cy + dy)) {
                const double d = std::hypot(cx + dx + 0.5 - x, cy + dy + 0.5 - y);
                if (d < near) {
                    near = d;
                    best = (grid_.at(cx + dx, cy + dy) & RoofCell::kMissing) != 0 ? 1 : 0;
                }
            }
        }
    }
    return best == 1;
}

void PitchedBuilder::cutMissing() {
    for (int y = plan_.minY(); y < plan_.minY() + plan_.sizeY(); ++y) {
        for (int x = plan_.minX(); x < plan_.minX() + plan_.sizeX(); ++x) {
            const auto gone = [&](int cx, int cy) { return wanted(cx, cy) && (grid_.at(cx, cy) & RoofCell::kMissing) != 0; };
            if (!gone(x, y) || gone(x - 1, y)) {
                continue;
            }
            int ex = x;
            while (gone(ex, y)) {
                ++ex;
            }
            // Out over the edge where nothing else of the roof is.
            const auto freeRow = [&](int row) {
                for (int k = x; k < ex; ++k) {
                    if (wanted(k, row)) {
                        return false;
                    }
                }
                return true;
            };
            const double l = wanted(x - 1, y) ? 0.0 : 0.6;
            const double r = wanted(ex, y) ? 0.0 : 0.6;
            const double d = freeRow(y - 1) ? 0.6 : 0.0;
            const double u = freeRow(y + 1) ? 0.6 : 0.0;
            const std::vector<HalfPlane> hole = rectPlanes(x - l, y - d, ex + r, y + 1 + u);
            std::vector<Facet> next;
            for (const Facet& f : facets_) {
                std::vector<Poly> parts;
                subtractConvex(f.p, hole, parts);
                for (Poly& p : parts) {
                    // subtractConvex keeps a polygon it never cut whole; one that lies wholly inside leaves nothing.
                    Facet g = f;
                    g.p = std::move(p);
                    next.push_back(std::move(g));
                }
            }
            facets_ = std::move(next);
        }
    }
}

void PitchedBuilder::drawCover(const Facet& f) {
    const double grad = std::hypot(f.a, f.b);
    const P3 up{0.0, 0.0, 1.0};
    const P3 down{0.0, 0.0, -1.0};
    // The underside: boards that run level along the roof.
    {
        const P2 t = grad > 1.0e-6 ? P2{-f.b / grad, f.a / grad} : P2{1.0, 0.0};
        const double stretch = std::sqrt(1.0 + grad * grad);
        const auto uv = [&](const P2& p) {
            return P2{p.x * t.x + p.y * t.y, (p.x * -t.y + p.y * t.x) * stretch};
        };
        for (size_t i = 1; i + 1 < f.p.size(); ++i) {
            const P2 &a = f.p[0], &b = f.p[i], &c = f.p[i + 1];
            addTri(body(RoofSlot::Boards), at(a.x, a.y, f.h(a.x, a.y)), at(b.x, b.y, f.h(b.x, b.y)), at(c.x, c.y, f.h(c.x, c.y)), uv(a), uv(b), uv(c), down);
        }
    }
    const RoofCover& cover = in_.cover;
    RoofSurface& top = body(cover.slot);
    if (grad < 1.0e-6) {
        for (size_t i = 1; i + 1 < f.p.size(); ++i) {
            const P2 &a = f.p[0], &b = f.p[i], &c = f.p[i + 1];
            const double h = f.c + kShellCoverLift + cover.lap;
            const auto uv = [&](const P2& p) { return P2{p.x / cover.textureWidth, p.y / (cover.course * cover.textureRows)}; };
            addTri(top, at(a.x, a.y, h), at(b.x, b.y, h), at(c.x, c.y, h), uv(a), uv(b), uv(c), up);
        }
        return;
    }
    // Rows of shingles or tiles, level all round the roof: each row's lower edge stands proud of the row below.
    const double slope = std::sqrt(1.0 + grad * grad);
    const double rowRise = cover.course * grad / slope;
    double lo = 1.0e30, hi = -1.0e30;
    for (const P2& p : f.p) {
        lo = std::min(lo, f.h(p.x, p.y));
        hi = std::max(hi, f.h(p.x, p.y));
    }
    const P2 t{-f.b / grad, f.a / grad};
    const P3 butt{-f.a / grad, -f.b / grad, 0.0};
    const int first = static_cast<int>(std::floor(lo / rowRise + 1.0e-6));
    const int last = static_cast<int>(std::ceil(hi / rowRise - 1.0e-6));
    const int64_t side = static_cast<int64_t>(std::lround(std::atan2(f.b, f.a) * 100.0));
    for (int k = first; k < last; ++k) {
        const double z0 = k * rowRise;
        const double z1 = z0 + rowRise;
        Poly row = clipPoly(f.p, {-f.a, -f.b, f.c - z0}, true);
        if (row.empty()) {
            continue;
        }
        row = clipPoly(row, {f.a, f.b, z1 - f.c}, true);
        if (row.empty()) {
            continue;
        }
        // Another row of the picture, shifted along, so no two rows are alike.
        const int pick = static_cast<int>(shellHash(k, side) % static_cast<uint32_t>(std::max(1, cover.textureRows)));
        const double shift = cover.aligned ? 0.0 : shellShare(k, side + 7);
        const double along = cover.aligned ? static_cast<double>(-k) : 0.0;
        const auto lift = [&](const P2& p) { return kShellCoverLift + cover.lap * (1.0 - std::clamp((f.h(p.x, p.y) - z0) / rowRise, 0.0, 1.0)); };
        const auto uv = [&](const P2& p) {
            const double share = std::clamp((f.h(p.x, p.y) - z0) / rowRise, 0.0, 1.0);
            return P2{(p.x * t.x + p.y * t.y) / cover.textureWidth + shift, (pick + 1.0 - share + along) / cover.textureRows + cover.textureShift};
        };
        const auto pt = [&](const P2& p) { return at(p.x, p.y, f.h(p.x, p.y) + lift(p)); };
        for (size_t i = 1; i + 1 < row.size(); ++i) {
            addTri(top, pt(row[0]), pt(row[i]), pt(row[i + 1]), uv(row[0]), uv(row[i]), uv(row[i + 1]), up);
        }
        const double rowLow = std::max(z0, lo);
        for (size_t i = 0; i < row.size(); ++i) {
            const P2& a = row[i];
            const P2& b = row[(i + 1) % row.size()];
            if (std::abs(f.h(a.x, a.y) - rowLow) < 1.0e-6 && std::abs(f.h(b.x, b.y) - rowLow) < 1.0e-6) {
                const P3 pa = pt(a), pb = pt(b);
                const double deep = rowLow > lo + 1.0e-6 ? cover.lap + 0.002 : cover.lap + kShellCoverLift;
                const P2 ua = uv(a), ub = uv(b);
                const double dv = 0.12 / cover.textureRows;
                addQuad(top, pa, pb, pb - P3{0.0, 0.0, deep}, pa - P3{0.0, 0.0, deep}, ua, ub, {ub.x, ub.y - dv}, {ua.x, ua.y - dv}, butt);
            }
        }
    }
}

void PitchedBuilder::drawRidge(const P2& a, const P2& b, const Facet& f, const Facet& g, bool valley, int64_t key) {
    const double len = std::hypot(b.x - a.x, b.y - a.y);
    const P2 d{(b.x - a.x) / len, (b.y - a.y) / len};
    const P2 n{-d.y, d.x};
    const double mx = (a.x + b.x) * 0.5, my = (a.y + b.y) * 0.5;
    const bool fLeft = f.contains(mx + n.x * 0.01, my + n.y * 0.01, 1.0e-6);
    const Facet& left = fLeft ? f : g;
    const Facet& right = fLeft ? g : f;
    const RoofCover& cover = in_.cover;
    const double lift = kShellCoverLift + cover.lap;
    // The height over the slopes, `w` metres to the left (+) or right (-) of the line, `s` along it.
    const auto point = [&](double s, double w, double over) {
        const double x = a.x + d.x * s + n.x * w;
        const double y = a.y + d.y * s + n.y * w;
        return at(x, y, (w >= 0.0 ? left : right).h(x, y) + lift + over);
    };
    if (valley) {
        RoofSurface& metal = body(RoofSlot::Metal);
        constexpr double w = 0.13;
        for (int k = 0; k < 2; ++k) {
            const double e = k == 0 ? w : -w;
            addQuad(metal, point(0.0, 0.0, 0.006), point(len, 0.0, 0.006), point(len, e, 0.012), point(0.0, e, 0.012), {0.0, 0.0}, {len, 0.0}, {len, w},
                    {0.0, w}, {0.0, 0.0, 1.0});
        }
        return;
    }
    const int count = std::max(1, static_cast<int>(std::lround(len / 0.36)));
    const double wide = cover.roundCaps ? 0.125 : 0.15;
    const int arcs = cover.roundCaps ? 6 : 2;
    RoofSurface& caps = cover.roundCaps ? body(cover.slot) : body(cover.slot == RoofSlot::Sheet ? RoofSlot::Metal : RoofSlot::Timber);
    for (int i = 0; i < count; ++i) {
        const double s0 = len * i / count;
        const double s1 = std::min(len, len * (i + 1) / count + 0.03);
        const double u0 = shellShare(key, i) * 2.0;
        const auto over = [&](double w, double s) {
            const double q = w / wide;
            const double bump = cover.roundCaps ? 0.085 * std::sqrt(std::max(0.0, 1.0 - q * q)) - 0.012 : 0.02;
            return bump + 0.014 * (1.0 - (s - s0) / (s1 - s0));  // tipped, so each laps the next
        };
        for (int k = 0; k < arcs; ++k) {
            const auto wAt = [&](int m) {
                return cover.roundCaps ? -wide * std::cos(kShellPi * m / arcs) : wide * (static_cast<double>(m) - 1.0);
            };
            const double w0 = wAt(k), w1 = wAt(k + 1);
            const P3 pa = point(s0, w0, over(w0, s0)), pb = point(s0, w1, over(w1, s0));
            const P3 pc = point(s1, w1, over(w1, s1)), pd = point(s1, w0, over(w0, s1));
            const double v0 = w0 + wide, v1 = w1 + wide;
            if (cover.roundCaps) {
                // One tile of the picture, lengthways.
                const double rows = cover.textureRows;
                addQuad(caps, pa, pb, pc, pd, {u0 + v0 * 0.6, 0.98 / rows}, {u0 + v1 * 0.6, 0.98 / rows}, {u0 + v1 * 0.6, 0.3 / rows},
                        {u0 + v0 * 0.6, 0.3 / rows}, {0.0, 0.0, 1.0});
            } else {
                addQuad(caps, pa, pb, pc, pd, {u0, v0}, {u0, v1}, {u0 + s1 - s0, v1}, {u0 + s1 - s0, v0}, {0.0, 0.0, 1.0});
            }
            const P3 ground0 = point(s0, w0, -cover.lap), ground1 = point(s0, w1, -cover.lap);
            addQuad(caps, pa, pb, ground1, ground0, {u0, v0}, {u0, v1}, {u0 + 0.04, v1}, {u0 + 0.04, v0}, {-d.x, -d.y, 0.0});
            if (i + 1 == count) {
                const P3 end0 = point(s1, w0, -cover.lap), end1 = point(s1, w1, -cover.lap);
                addQuad(caps, pd, pc, end1, end0, {u0, v0}, {u0, v1}, {u0 + 0.04, v1}, {u0 + 0.04, v0}, {d.x, d.y, 0.0});
            }
        }
        // The outer lips.
        for (int k = 0; k < 2; ++k) {
            const double w = k == 0 ? wide : -wide;
            addQuad(caps, point(s0, w, over(w, s0)), point(s1, w, over(w, s1)), point(s1, w, -cover.lap), point(s0, w, -cover.lap), {u0, 0.0},
                    {u0 + s1 - s0, 0.0}, {u0 + s1 - s0, 0.04}, {u0, 0.04}, {n.x * w, n.y * w, 0.0});
        }
    }
}

void PitchedBuilder::drawEave(const P2& a, const P2& b, const P2& out, const Facet& f) {
    const double len = std::hypot(b.x - a.x, b.y - a.y);
    const P2 d{(b.x - a.x) / len, (b.y - a.y) / len};
    const double h = f.h(a.x, a.y);
    const P3 o{out.x, out.y, 0.0};
    // The fascia board, and the half-round gutter on it with a bracket every metre or so.
    addBoard(body(RoofSlot::Timber), at(a.x, a.y, h - 0.035) + o * 0.012, at(b.x, b.y, h - 0.035) + o * 0.012, o * 0.014, {0.0, 0.0, 0.085});
    RoofSurface& metal = trim(RoofSlot::Metal);
    constexpr double radius = 0.062;
    constexpr int arcs = 7;
    const auto ring = [&](const P2& p, double r, int k) {
        const double g = kShellPi * k / arcs;
        return at(p.x, p.y, h - 0.002) + o * (0.03 + radius - r * std::cos(g)) + P3{0.0, 0.0, -r * std::sin(g)};
    };
    const P2 g0{a.x, a.y}, g1{b.x, b.y};
    for (int k = 0; k < arcs; ++k) {
        const double v0 = radius * kShellPi * k / arcs, v1 = radius * kShellPi * (k + 1) / arcs;
        const double mid = kShellPi * (k + 0.5) / arcs;
        const P3 facing = o * -std::cos(mid) + P3{0.0, 0.0, -std::sin(mid)};
        addQuad(metal, ring(g0, radius, k), ring(g1, radius, k), ring(g1, radius, k + 1), ring(g0, radius, k + 1), {0.0, v0}, {len, v0}, {len, v1}, {0.0, v1}, facing);
        addQuad(metal, ring(g0, radius - 0.006, k), ring(g1, radius - 0.006, k), ring(g1, radius - 0.006, k + 1), ring(g0, radius - 0.006, k + 1), {0.0, v0},
                {len, v0}, {len, v1}, {0.0, v1}, facing * -1.0);
        for (int e = 0; e < 2; ++e) {
            const P2& p = e == 0 ? g0 : g1;
            const P3 c = at(p.x, p.y, h - 0.002) + o * (0.03 + radius);
            addTri(metal, c, ring(p, radius, k), ring(p, radius, k + 1), {0.0, 0.0}, {0.05, v0}, {0.05, v1}, P3{d.x, d.y, 0.0} * (e == 0 ? -1.0 : 1.0));
        }
    }
    // The rolled lip.
    addBoard(metal, ring(g0, radius, arcs) + P3{0.0, 0.0, 0.002}, ring(g1, radius, arcs) + P3{0.0, 0.0, 0.002}, o * 0.007, {0.0, 0.0, 0.007}, false);
    // A downpipe at one end of the run, where the building's corner is: back to the wall and down it.
    const int cellX = static_cast<int>(std::floor(a.x + d.x * 0.3 - out.x * 0.5)), cellY = static_cast<int>(std::floor(a.y + d.y * 0.3 - out.y * 0.5));
    if (len > 0.6 && (grid_.at(cellX, cellY) & RoofCell::kWallBelow) != 0 && index_->at(a.x - d.x * 0.3, a.y - d.y * 0.3, -1) < 0 &&
        index_->at(a.x - d.x * 0.3 - out.x * 0.5, a.y - d.y * 0.3 - out.y * 0.5, -1) < 0) {
        const bool alongX = std::abs(d.x) > 0.5;
        const double face = (alongX ? (out.y > 0.0 ? cellY + 1 : cellY) : (out.x > 0.0 ? cellX + 1 : cellX)) - (alongX ? out.y : out.x) * kShellWallInset;
        const double back = (alongX ? (a.y - face) * out.y : (a.x - face) * out.x) - 0.075;
        const double start = (alongX ? (d.x > 0.0 ? cellX - a.x : a.x - cellX - 1) : (d.y > 0.0 ? cellY - a.y : a.y - cellY - 1)) + kShellWallInset + 0.09;
        const P2 q{a.x + d.x * start, a.y + d.y * start};
        const P3 top = at(q.x, q.y, h - 0.05) + o * (0.03 + radius);
        const P3 wall = at(q.x, q.y, h) - o * back;
        const double foot = base(q.x, q.y) - static_cast<double>(in_.groundDrop);
        std::vector<P3> line{top, top - P3{0.0, 0.0, 0.07}, P3{wall.x, wall.y, wall.z - 0.42}, P3{wall.x, wall.y, foot + 0.2}, P3{wall.x, wall.y, foot + 0.12} + o * 0.12};
        addPipe(metal, line, 0.034);
        for (double z = wall.z - 0.6; z > foot + 0.4; z -= 1.1) {
            const P3 c{wall.x, wall.y, z};
            addPipe(metal, {c, c - P3{0.0, 0.0, 0.05}}, 0.042);
            addBoard(metal, c - P3{0.0, 0.0, 0.025}, c - P3{0.0, 0.0, 0.025} - o * 0.075, {d.x * 0.03, d.y * 0.03, 0.0}, {0.0, 0.0, 0.012});
        }
    }
    const double along0 = a.x * d.x + a.y * d.y;
    for (double s = std::ceil(along0 / 0.9 + 0.2) * 0.9 - 0.18; s < along0 + len - 0.05; s += 0.9) {
        const double q = s - along0;
        if (q < 0.05) {
            continue;
        }
        const P2 p{a.x + d.x * q, a.y + d.y * q};
        const P3 half{d.x * 0.012, d.y * 0.012, 0.0};
        for (int k = 0; k < arcs; k += 1) {
            addBoard(metal, ring(p, radius + 0.004, k), ring(p, radius + 0.004, k + 1), half, unit3(ring(p, 1.0, k) - ring(p, 0.0, k)) * 0.004, false);
        }
        // The rafter's end under the eave, back to the wall.
        const double back = 0.62;
        const P3 tip = at(p.x - out.x * 0.02, p.y - out.y * 0.02, h - 0.055);
        const P3 root = at(p.x - out.x * back, p.y - out.y * back, f.h(p.x - out.x * back, p.y - out.y * back) - 0.055);
        const P3 dirn = unit3(tip - root);
        const P3 sideways{d.x, d.y, 0.0};
        addBoard(trim(RoofSlot::Timber), root, tip, sideways * 0.035, unit3(cross3(sideways, dirn)) * 0.055);
    }
}

void PitchedBuilder::drawEdges(size_t index) {
    const Facet& f = facets_[index];
    const double turn = polyArea(f.p) >= 0.0 ? 1.0 : -1.0;
    const double thick = kShellCoverLift + in_.cover.lap;
    for (size_t i = 0; i < f.p.size(); ++i) {
        const P2 a = f.p[i];
        const P2 b = f.p[(i + 1) % f.p.size()];
        const double len = std::hypot(b.x - a.x, b.y - a.y);
        if (len < 1.0e-4) {
            continue;
        }
        const P2 d{(b.x - a.x) / len, (b.y - a.y) / len};
        const P2 out{d.y * turn, -d.x * turn};
        // Split where other facets' corners touch it.
        std::vector<double> cuts{0.0, len};
        for (double s = 0.0; s < len + 0.5; s += 0.5) {
            const double q = std::min(s, len);
            for (const int k : index_->near(a.x + d.x * q + out.x * 0.02, a.y + d.y * q + out.y * 0.02)) {
                if (k == static_cast<int>(index)) {
                    continue;
                }
                for (const P2& p : facets_[static_cast<size_t>(k)].p) {
                    const double along = (p.x - a.x) * d.x + (p.y - a.y) * d.y;
                    const double off = (p.x - a.x) * out.x + (p.y - a.y) * out.y;
                    if (std::abs(off) < 1.0e-4 && along > 1.0e-3 && along < len - 1.0e-3) {
                        cuts.push_back(along);
                    }
                }
                // And where the two surfaces cross: one is the higher before it, the other after.
                const Facet& g = facets_[static_cast<size_t>(k)];
                const double d0 = f.h(a.x, a.y) - g.h(a.x, a.y);
                const double d1 = f.h(b.x, b.y) - g.h(b.x, b.y);
                if (d0 * d1 < 0.0) {
                    cuts.push_back(len * d0 / (d0 - d1));
                }
            }
        }
        std::sort(cuts.begin(), cuts.end());
        for (size_t c = 0; c + 1 < cuts.size(); ++c) {
            const double s0 = cuts[c], s1 = cuts[c + 1];
            if (s1 - s0 < 1.0e-6) {
                continue;
            }
            const P2 pa{a.x + d.x * s0, a.y + d.y * s0};
            const P2 pb{a.x + d.x * s1, a.y + d.y * s1};
            const P2 m{(pa.x + pb.x) * 0.5, (pa.y + pb.y) * 0.5};
            const int other = index_->at(m.x + out.x * 0.004, m.y + out.y * 0.004, static_cast<int>(index));
            const double ha = f.h(pa.x, pa.y), hb = f.h(pb.x, pb.y);
            const P3 o{out.x, out.y, 0.0};
            if (other >= 0) {
                const Facet& g = facets_[static_cast<size_t>(other)];
                const double ga = g.h(pa.x, pa.y), gb = g.h(pb.x, pb.y);
                if (ha + hb > ga + gb + 0.004) {
                    // The higher roof's end over the lower one: closed down to it.
                    const double low0 = std::min(ga, ha), low1 = std::min(gb, hb);
                    addQuad(body(RoofSlot::Wall), at(pa.x, pa.y, low0), at(pb.x, pb.y, low1), at(pb.x, pb.y, hb), at(pa.x, pa.y, ha), {s0, low0}, {s1, low1}, {s1, hb},
                            {s0, ha}, o);
                    addBoard(body(RoofSlot::Timber), at(pa.x, pa.y, ha + thick * 0.5 - 0.04) + o * 0.012, at(pb.x, pb.y, hb + thick * 0.5 - 0.04) + o * 0.012,
                             o * 0.014, {0.0, 0.0, thick * 0.5 + 0.055});
                    continue;
                }
                if (static_cast<int>(index) > other || std::abs(ha - ga) + std::abs(hb - gb) > 0.02) {
                    continue;
                }
                const double e = 0.05;
                const double bend = f.h(m.x - out.x * e, m.y - out.y * e) + g.h(m.x + out.x * e, m.y + out.y * e) - 2.0 * f.h(m.x, m.y);
                if (std::abs(bend) > 0.012) {
                    drawRidge(pa, pb, f, g, bend > 0.0, static_cast<int64_t>(shellHash(std::lround(m.x * 50.0), std::lround(m.y * 50.0))));
                }
                continue;
            }
            const double up = thick;
            if (inMissing(m.x + out.x * 0.02, m.y + out.y * 0.02)) {
                // A hole: the cut edge of the boards and the cover.
                addQuad(body(RoofSlot::Timber), at(pa.x, pa.y, ha), at(pb.x, pb.y, hb), at(pb.x, pb.y, hb + up), at(pa.x, pa.y, ha + up), {s0, 0.0}, {s1, 0.0}, {s1, up},
                        {s0, up}, o);
                continue;
            }
            const double steep = std::abs(hb - ha) / (s1 - s0);
            const double grad = std::hypot(f.a, f.b);
            if (steep < 0.02 && grad > 0.02 && f.h(m.x + out.x, m.y + out.y) < f.h(m.x, m.y)) {
                drawEave(pa, pb, out, f);
            } else {
                // The barge board up a gable's edge (and along a lean-to's top), with a capping strip over the cover's end.
                addBoard(body(RoofSlot::Timber), at(pa.x, pa.y, ha + up * 0.5 - 0.055) + o * 0.013, at(pb.x, pb.y, hb + up * 0.5 - 0.055) + o * 0.013, o * 0.016,
                         {0.0, 0.0, up * 0.5 + 0.075});
                addBoard(trim(RoofSlot::Timber), at(pa.x, pa.y, ha + up + 0.012) - o * 0.02, at(pb.x, pb.y, hb + up + 0.012) - o * 0.02, o * 0.055, {0.0, 0.0, 0.012});
            }
        }
    }
}

// The sides: a wall along the outer face of the walls below, from the ceiling up to the roof's underside.
void PitchedBuilder::drawSides() {
    RoofGrid own = grid_;
    for (int y = own.minY; y < own.minY + own.sizeY; ++y) {
        for (int x = own.minX; x < own.minX + own.sizeX; ++x) {
            uint8_t& cell = own.cells[static_cast<size_t>(y - own.minY) * static_cast<size_t>(own.sizeX) + static_cast<size_t>(x - own.minX)];
            cell = wanted(x, y) ? static_cast<uint8_t>(RoofCell::kCovered | (cell & RoofCell::kWallBelow)) : static_cast<uint8_t>(0);
        }
    }
    const Parts parts(own);
    RoofSurface& wall = body(RoofSlot::Wall);
    for (const Edge& e : outlineOf(parts)) {
        const double len = std::hypot(e.b.x - e.a.x, e.b.y - e.a.y);
        const P2 d{(e.b.x - e.a.x) / len, (e.b.y - e.a.y) / len};
        const P3 o{e.out.x, e.out.y, 0.0};
        std::vector<int> close;
        for (int k = 0; k <= 4; ++k) {
            for (const int i : index_->near(e.a.x + d.x * len * k / 4.0 - e.out.x * 0.002, e.a.y + d.y * len * k / 4.0 - e.out.y * 0.002)) {
                if (std::find(close.begin(), close.end(), i) == close.end()) {
                    close.push_back(i);
                }
            }
        }
        for (const int i : close) {
            // The stretch of the edge under this facet.
            const Facet& f = facets_[static_cast<size_t>(i)];
            const double turn = polyArea(f.p) >= 0.0 ? 1.0 : -1.0;
            double s0 = 0.0, s1 = len;
            const P2 a{e.a.x - e.out.x * 0.002, e.a.y - e.out.y * 0.002};
            for (size_t k = 0; k < f.p.size() && s0 < s1; ++k) {
                const P2& p = f.p[k];
                const P2& q = f.p[(k + 1) % f.p.size()];
                const double nx = (q.y - p.y) * turn, ny = -(q.x - p.x) * turn;  // outwards
                const double at0 = nx * (a.x - p.x) + ny * (a.y - p.y);
                const double rate = nx * d.x + ny * d.y;
                if (std::abs(rate) < 1.0e-12) {
                    if (at0 > 1.0e-9) {
                        s1 = s0;
                    }
                } else if (rate > 0.0) {
                    s1 = std::min(s1, -at0 / rate);
                } else {
                    s0 = std::max(s0, -at0 / rate);
                }
            }
            if (s1 - s0 < 1.0e-6) {
                continue;
            }
            const P2 pa{e.a.x + d.x * s0, e.a.y + d.y * s0}, pb{e.a.x + d.x * s1, e.a.y + d.y * s1};
            const double ha = std::max(0.0, f.h(pa.x, pa.y)), hb = std::max(0.0, f.h(pb.x, pb.y));
            if (ha + hb < 1.0e-6) {
                continue;
            }
            const double w0 = pa.x * d.x + pa.y * d.y, w1 = pb.x * d.x + pb.y * d.y;
            constexpr double tuck = 0.01;  // up into the roof's boards, so no light comes between
            addQuad(wall, at(pa.x, pa.y, -tuck), at(pb.x, pb.y, -tuck), at(pb.x, pb.y, hb + tuck), at(pa.x, pa.y, ha + tuck), {w0, 0.0}, {w1, 0.0}, {w1, hb},
                    {w0, ha}, o);
            // The same from inside the loft.
            const P3 in = o * -0.12;
            addQuad(body(RoofSlot::Boards), at(pa.x, pa.y, -tuck) + in, at(pb.x, pb.y, -tuck) + in, at(pb.x, pb.y, hb + tuck) + in, at(pa.x, pa.y, ha + tuck) + in,
                    {w0, 0.0}, {w1, 0.0}, {w1, hb}, {w0, ha}, o * -1.0);
        }
    }
}

// A louvred vent high in every open gable wide enough for one.
void PitchedBuilder::drawVents() {
    for (const RoofPiece& p : plan_.pieces()) {
        for (int end = 0; end < 2; ++end) {
            const double edge = end == 0 ? (p.ridgeAlongX ? p.x0 : p.y0) : (p.ridgeAlongX ? p.x1 : p.y1);
            const double reach = end == 0 ? p.from : p.to;
            const double dir = end == 0 ? -1.0 : 1.0;
            const P2 mid = p.ridgeAlongX ? P2{edge, p.middle} : P2{p.middle, edge};
            const P2 out = p.ridgeAlongX ? P2{dir, 0.0} : P2{0.0, dir};
            if ((end == 0 ? p.joinedFrom : p.joinedTo) || std::abs(reach - edge) > 0.01 || p.rise < 0.95 || wanted(static_cast<int>(std::floor(mid.x + out.x * 0.5)), static_cast<int>(std::floor(mid.y + out.y * 0.5)))) {
                continue;
            }
            const int cx = static_cast<int>(std::floor(mid.x - out.x * 0.5)), cy = static_cast<int>(std::floor(mid.y - out.y * 0.5));
            if ((grid_.at(cx, cy) & RoofCell::kMissing) != 0) {
                continue;
            }
            const double inset = (grid_.at(cx, cy) & RoofCell::kWallBelow) != 0 ? kShellWallInset : 0.0;
            const P3 o{out.x, out.y, 0.0};
            const P3 along{-out.y, out.x, 0.0};
            const double w = 0.24;
            const double tall = std::min(0.32, p.rise * 0.17);
            const P3 c = at(mid.x - out.x * inset, mid.y - out.y * inset, p.rise * 0.5);
            const P3 up{0.0, 0.0, 1.0};
            RoofSurface& timber = trim(RoofSlot::Timber);
            addBoard(timber, c - along * (w + 0.06) + up * tall + o * 0.03, c + along * (w + 0.06) + up * tall + o * 0.03, o * 0.035, up * 0.03);
            addBoard(timber, c - along * (w + 0.08) - up * tall + o * 0.04, c + along * (w + 0.08) - up * tall + o * 0.04, o * 0.05, up * 0.025);
            addBoard(timber, c - along * w - up * tall + o * 0.03, c - along * w + up * tall + o * 0.03, along * 0.03, o * 0.03);
            addBoard(timber, c + along * w - up * tall + o * 0.03, c + along * w + up * tall + o * 0.03, along * 0.03, o * 0.03);
            const int slats = std::max(3, static_cast<int>(tall * 2.0 / 0.075));
            for (int k = 0; k < slats; ++k) {
                const double z = -tall + tall * 2.0 * (k + 0.5) / slats;
                addBoard(trim(RoofSlot::Metal), c - along * w + up * z + o * 0.022, c + along * w + up * z + o * 0.022, o * 0.022 - up * 0.022, up * 0.004 + o * 0.004, false);
            }
        }
    }
}

void PitchedBuilder::run() {
    // The roof reaches out over the walls that carry it, whether or not its cells were laid there.
    const RoofGrid& g = in_.grid;
    std::vector<uint8_t> want(g.cells.size(), 0);
    for (int y = g.minY; y < g.minY + g.sizeY; ++y) {
        for (int x = g.minX; x < g.minX + g.sizeX; ++x) {
            const size_t i = static_cast<size_t>(y - g.minY) * static_cast<size_t>(g.sizeX) + static_cast<size_t>(x - g.minX);
            if ((g.at(x, y) & RoofCell::kCovered) != 0) {
                want[i] = 1;
            } else if (g.roofed(x, y)) {
                // A wall's top beside it. It goes with the cell it was reached from.
                bool all = true;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const uint8_t side = g.at(x + dx, y + dy);
                        all = all && ((side & RoofCell::kCovered) == 0 || (side & RoofCell::kMissing) != 0);
                    }
                }
                want[i] = 1;
                if (all) {
                    grid_.cells[i] = static_cast<uint8_t>(grid_.cells[i] | RoofCell::kMissing);
                }
            }
        }
    }
    plan_.build(g.minX, g.minY, g.sizeX, g.sizeY, want, in_.pitch);
    if (plan_.sizeX() == 0) {
        return;
    }
    makeFacets();
    cutMissing();
    const FacetIndex index(facets_, g.minX, g.minY, g.sizeX, g.sizeY);
    index_ = &index;
    for (size_t i = 0; i < facets_.size(); ++i) {
        drawCover(facets_[i]);
        drawEdges(i);
    }
    drawSides();
    drawVents();
    index_ = nullptr;
}

}  // namespace

void buildPitchedRoof(const RoofPitchedInput& in, const RoofGround& ground, RoofMesh& out) {
    PitchedBuilder(in, ground, out).run();
}

}  // namespace colony
