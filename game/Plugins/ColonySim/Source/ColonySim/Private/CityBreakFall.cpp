// The houses of a city district when they are hit (docs/design/city-breaking.md): holes in walls with a room behind, walls that go,
// and what comes down when too little is left to carry it. Every house is a stack of cells, a bay wide and a storey high.
#include <algorithm>
#include <cmath>

#include "CityBreakTurn.h"

namespace colony::district {
namespace {

constexpr int kFallShownRooms = 48;    // laid open where a part of one house broke off
constexpr double kFallDay = 86400.0;
constexpr float kFallBare = 1.8f;      // so many times what takes a wall, and the last of it is out of its corners too
constexpr float kFallCracked = 0.97f;  // the wear of walls beside a hole as wide as a bay: damaged, by the measure of assets/condition.json
constexpr double kFallPile = 2.2;    // as high as the models are (tools/citygen/district/break_kit.py)
constexpr double kFallSpill = 1.6;

bool fallHangsOnWall(const BreakKind& k) {  // goes with the wall behind it; a balcony hangs on the floor
    return k.act == BreakAct::Part && k.house && k.name != "balcony" && k.name.rfind("rail", 0) != 0 && k.name.rfind("roof", 0) != 0 && k.name != "room" &&
           k.name != "furniture" && k.name != "band" && k.name != "strip" && k.name != "post";
}

}  // namespace

void Breaking::cellOf(const House& h, int cell, int& i, int& j, int& k) const {
    i = cell % h.nx;
    j = cell / h.nx % h.ny;
    k = cell / (h.nx * h.ny);
}

Vec3 Breaking::toHouse(const House& h, const Vec3& p) const {
    const double x = p.x - h.x, y = p.y - h.y;
    return {x * h.c + y * h.s, y * h.c - x * h.s, p.z};
}

Vec3 Breaking::fromHouse(const House& h, const Vec3& p) const { return {h.x + p.x * h.c - p.y * h.s, h.y + p.x * h.s + p.y * h.c, p.z}; }

void Breaking::cellBox(const House& h, int i, int j, int k, double lo[3], double hi[3]) const {
    lo[0] = h.edge(i, h.nx, h.w);
    hi[0] = h.edge(i + 1, h.nx, h.w);
    lo[1] = h.edge(j, h.ny, h.d);
    hi[1] = h.edge(j + 1, h.ny, h.d);
    lo[2] = h.floor(k);
    hi[2] = h.floor(k + 1);
}

std::string Breaking::look(int house) const { return houses_[static_cast<std::size_t>(house)].finish; }

Breaking::Ruin& Breaking::ruin(int house) {
    const auto found = ruins_.find(house);
    if (found != ruins_.end()) {
        return found->second;
    }
    Ruin& r = ruins_[house];
    const House& h = houses_[static_cast<std::size_t>(house)];
    const std::size_t cells = static_cast<std::size_t>(h.nx * h.ny * h.ns);
    r.state.assign(cells, 0);
    r.frame.assign(cells, 0.0f);
    r.day.assign(cells, 0);
    for (const int n : near(h.x, h.y, std::hypot(h.w, h.d) * 0.5 + 2.0)) {
        Piece& p = pieces_[static_cast<std::size_t>(n)];
        const BreakKind& k = how_.kinds[static_cast<std::size_t>(p.kind)];
        if (p.fallen || (p.house >= 0 && p.house != house) || (!k.house && static_cast<double>(p.at.z) < 1.5)) {
            continue;
        }
        if (p.house == house || seat(p) == house) {
            p.house = house;
            r.own.push_back(n);
            if (k.act == BreakAct::Core) {
                r.cores.push_back(n);
            }
        }
    }
    for (std::size_t c = 0; c < cells; ++c) {
        int i = 0, j = 0, k = 0;
        cellOf(h, static_cast<int>(c), i, j, k);
        bool there = !h.wide || h.whole >= 0 || r.cores.empty();
        if (!there) {
            double lo[3], hi[3];
            cellBox(h, i, j, k, lo, hi);
            const Vec3 mid = fromHouse(h, {(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, (lo[2] + hi[2]) * 0.5});
            double t = 0.0;
            there = std::any_of(r.cores.begin(), r.cores.end(), [&](int n) { return rayPiece(pieces_[static_cast<std::size_t>(n)], mid, mid, 0.3, t); });
        }
        if (there) {
            r.state[c] = kBreakStands | kBreakBuilt;
            ++r.built;
        }
    }
    r.left = r.built;
    return r;
}

bool Breaking::stands(int house, int i, int j, int k) const {
    const House& h = houses_[static_cast<std::size_t>(house)];
    if (i < 0 || j < 0 || k < 0 || i >= h.nx || j >= h.ny || k >= h.ns) {
        return false;
    }
    const auto found = ruins_.find(house);
    return found == ruins_.end() || (found->second.state[static_cast<std::size_t>(cellIndex(h, i, j, k))] & kBreakStands) != 0;
}

double Breaking::standing(int house) const {
    const auto found = ruins_.find(house);
    return found == ruins_.end() || found->second.built == 0 ? 1.0 : static_cast<double>(found->second.left) / found->second.built;
}

double Breaking::plane(int house, int cell, int side) const {
    const House& h = houses_[static_cast<std::size_t>(house)];
    int i = 0, j = 0, k = 0;
    cellOf(h, cell, i, j, k);
    double lo[3], hi[3];
    cellBox(h, i, j, k, lo, hi);
    const double edge = side == 0 ? -lo[1] : side == 1 ? hi[0] : side == 2 ? hi[1] : -lo[0];
    const auto found = ruins_.find(house);
    const auto within = [&](int a, int b) {  // something of the house once stood further out: this wall was an inner one
        return a >= 0 && b >= 0 && a < h.nx && b < h.ny && found != ruins_.end() && (found->second.state[static_cast<std::size_t>(cellIndex(h, a, b, k))] & kBreakBuilt) != 0;
    };
    if (within(i + kBreakSideX[side], j + kBreakSideY[side])) {
        return edge;
    }
    if (!h.wide || h.whole >= 0 || found == ruins_.end()) {
        return edge;
    }
    const Vec3 mid{(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, (lo[2] + hi[2]) * 0.5};
    const double far = h.w + h.d;
    const Vec3 a = fromHouse(h, {mid.x + far * kBreakSideX[side], mid.y + far * kBreakSideY[side], mid.z}), b = fromHouse(h, mid);
    double best = 2.0;
    for (const int n : found->second.cores) {
        double t = 0.0;
        if (rayPiece(pieces_[static_cast<std::size_t>(n)], a, b, 0.0, t)) {
            best = std::min(best, t);
        }
    }
    if (best > 1.0) {
        return edge;
    }
    return (side % 2 == 0 ? kBreakSideY[side] * mid.y : kBreakSideX[side] * mid.x) + far * (1.0 - best) + 0.4;  // the solid, and the bay before it
}

Vec3 Breaking::faceAt(int house, const Spot& s) const {
    const House& h = houses_[static_cast<std::size_t>(house)];
    int i = 0, j = 0, k = 0;
    cellOf(h, s.cell, i, j, k);
    double lo[3], hi[3];
    cellBox(h, i, j, k, lo, hi);
    const double out = plane(house, s.cell, s.side);
    return {kBreakSideX[s.side] != 0 ? out * kBreakSideX[s.side] : (lo[0] + hi[0]) * 0.5, kBreakSideY[s.side] != 0 ? out * kBreakSideY[s.side] : (lo[1] + hi[1]) * 0.5,
            (lo[2] + hi[2]) * 0.5};
}

Breaking::Spot Breaking::spotOf(int house, const Vec3& at, const Vec3& dir) {
    ruin(house);
    const House& h = houses_[static_cast<std::size_t>(house)];
    const Vec3 q = toHouse(h, at);
    const double dx = dir.x * h.c + dir.y * h.s, dy = dir.y * h.c - dir.x * h.s;
    int k = 0;
    while (k + 1 < h.ns && q.z >= h.floor(k + 1)) {
        ++k;
    }
    const auto cellX = [&](double x) { return h.cellAlong(x, h.nx, h.w); };
    const auto cellY = [&](double y) { return h.cellAlong(y, h.ny, h.d); };
    Spot out;
    int i = cellX(q.x), j = cellY(q.y);
    for (double s = 0.5; s < 14.0 && !stands(house, i, j, k); s += 0.5) {  // the ring over it steps back
        i = cellX(q.x + dx * s);
        j = cellY(q.y + dy * s);
    }
    if (!stands(house, i, j, k)) {
        return out;
    }
    out.cell = cellIndex(h, i, j, k);
    double least = 1.0e9;
    for (int side = 0; side < 4; ++side) {
        if (stands(house, i + kBreakSideX[side], j + kBreakSideY[side], k)) {
            continue;
        }
        const double away = std::abs(plane(house, out.cell, side) - (q.x * kBreakSideX[side] + q.y * kBreakSideY[side])) + 0.8 * (dx * kBreakSideX[side] + dy * kBreakSideY[side]);
        if (away < least) {
            least = away;
            out.side = side;
        }
    }
    // Deep inside, through a hole or in a room that is open: the frame takes it, not a wall on some other side.
    if (least > 1.0e8 || plane(house, out.cell, out.side) - (q.x * kBreakSideX[out.side] + q.y * kBreakSideY[out.side]) > (k == 0 ? 3.6 : 1.7)) {
        out.side = -1;
    }
    return out;
}

std::vector<int> Breaking::wallsOf(int house, const Spot& s, bool all) const {
    // The panels that close this wall; `all`: and what is fixed to them.
    std::vector<int> out;
    const House& h = houses_[static_cast<std::size_t>(house)];
    int i = 0, j = 0, k = 0;
    cellOf(h, s.cell, i, j, k);
    double lo[3], hi[3];
    cellBox(h, i, j, k, lo, hi);
    const Vec3 mid = faceAt(house, s);
    const double nx = kBreakSideX[s.side], ny = kBreakSideY[s.side];
    const double wide = (kBreakSideX[s.side] != 0 ? hi[1] - lo[1] : hi[0] - lo[0]) * 0.5;
    const Vec3 a = fromHouse(h, {mid.x + nx * 1.3, mid.y + ny * 1.3, mid.z}), b = fromHouse(h, {mid.x - nx * 1.0, mid.y - ny * 1.0, mid.z});
    const auto found = ruins_.find(house);
    if (found == ruins_.end()) {
        return out;
    }
    for (const int n : found->second.own) {
        const Piece& p = pieces_[static_cast<std::size_t>(n)];
        if (p.gone) {
            continue;
        }
        const BreakKind& kind = how_.kinds[static_cast<std::size_t>(p.kind)];
        double t = 0.0;
        if (kind.act == BreakAct::Wall || kind.act == BreakAct::Whole) {
            if (rayPiece(p, a, b, 0.0, t)) {
                out.push_back(n);
            }
        } else if (all && fallHangsOnWall(kind)) {
            const Vec3 q = toHouse(h, {static_cast<double>(p.at.x), static_cast<double>(p.at.y), static_cast<double>(p.at.z)});
            const double off = q.x * nx + q.y * ny - (mid.x * nx + mid.y * ny), along = kBreakSideX[s.side] != 0 ? q.y - mid.y : q.x - mid.x;
            if (std::abs(off) < 1.3 && std::abs(along) < wide + 0.05 && q.z > lo[2] - 0.2 && q.z < hi[2] - 0.1) {
                out.push_back(n);
            }
        }
    }
    return out;
}

// ---- walls ----

// A place that is worked out anew after a load must come to the same number, or the loaded game is another one: to half a millimetre.
static float fallExact(double v) {
    return static_cast<float>(std::round(v * 512.0) / 512.0);
}

float Breaking::hurtWall(int house, const Spot& s, const Vec3& at, const Vec3& dir, float amount) {
    if (s.cell < 0) {
        return 0.0f;
    }
    Ruin& r = ruin(house);
    if ((r.state[static_cast<std::size_t>(s.cell)] & kBreakStands) == 0) {
        return 0.0f;
    }
    if (s.side < 0) {
        hurtFrame(house, s.cell, amount, dir);
        return amount;
    }
    const House& h = houses_[static_cast<std::size_t>(house)];
    Face& f = r.faces[s.cell * 4 + s.side];
    ++changes_;
    f.day = day_;
    r.day[static_cast<std::size_t>(s.cell)] = day_;
    if (f.gone) {
        f.taken += amount;
        if (!f.bare && f.taken >= how_.wallGone * kFallBare) {
            wallGone(house, s, dir, true);
        }
        hurtFrame(house, s.cell, amount, dir);
        return amount;
    }
    const float before = f.taken;
    f.taken += amount;
    for (const int n : wallsOf(house, s, false)) {
        Piece& p = pieces_[static_cast<std::size_t>(n)];
        const float glass = glassOf(p);
        if (glass > 0.0f && p.at.lit >= 0.0f && f.taken >= glass) {
            built_.emplace(n, p.at);
            p.at.lit = -1.0f;
            redraw(n);
            burst(at, dir, 1.2, "glass");
        }
    }
    if (f.taken >= how_.wallGone) {
        wallGone(house, s, dir, f.taken >= how_.wallGone * kFallBare);
        if (f.taken > how_.wallGone) {
            hurtFrame(house, s.cell, f.taken - how_.wallGone, dir);  // `f` may be gone after it
        }
        return amount;
    }
    const auto holes = [&](float taken) { return taken < how_.wallHole ? 0 : 1 + static_cast<int>((taken - how_.wallHole) / (how_.wallHole * 0.5f)); };
    if (holes(f.taken) > holes(before)) {
        const double r0 = std::clamp(how_.holeLeast * std::sqrt(static_cast<double>(std::max(1.0f, amount / (how_.wallHole * 0.5f)))), how_.holeLeast, how_.holeMost);
        Vec3 q = toHouse(h, at);
        const Vec3 mid = faceAt(house, s);
        (kBreakSideX[s.side] != 0 ? q.x : q.y) = kBreakSideX[s.side] != 0 ? mid.x : mid.y;
        double lo[3], hi[3];
        int i = 0, j = 0, k = 0;
        cellOf(h, s.cell, i, j, k);
        cellBox(h, i, j, k, lo, hi);
        q.z = std::clamp(q.z, lo[2] + r0 * 0.7, hi[2] - r0 * 0.9);
        double& along = kBreakSideX[s.side] != 0 ? q.y : q.x;
        const int axis = kBreakSideX[s.side] != 0 ? 1 : 0;
        along = std::clamp(along, std::min(lo[axis] + r0 * 0.8, (lo[axis] + hi[axis]) * 0.5), std::max(hi[axis] - r0 * 0.8, (lo[axis] + hi[axis]) * 0.5));
        double wide = r0;
        for (std::size_t n = 0; n < f.holes.size(); ++n) {  // into one that is there already: that one grows
            const auto [old, had] = f.holes[n];
            if (breakLength({old.x - q.x, old.y - q.y, old.z - q.z}) > had + wide * 0.6) {
                continue;
            }
            const double share = wide * wide / (wide * wide + had * had);
            q = {old.x + (q.x - old.x) * share, old.y + (q.y - old.y) * share, old.z + (q.z - old.z) * share};
            wide = std::min(how_.holeMost, std::sqrt(wide * wide + had * had) + 0.1);
            const Vec3 was = fromHouse(h, old);
            for (const int o : std::vector<int>(r.own)) {
                const Piece& p = pieces_[static_cast<std::size_t>(o)];
                if (!p.gone && meshes_[static_cast<std::size_t>(p.mesh)].name.rfind("BR_Rim", 0) == 0 &&
                    breakLength({static_cast<double>(p.at.x) - was.x, static_cast<double>(p.at.y) - was.y, static_cast<double>(p.at.z) - was.z}) < 0.1) {
                    remove(o, 0);
                }
            }
            f.holes.erase(f.holes.begin() + static_cast<std::ptrdiff_t>(n));
            break;
        }
        // As the save will give it back, so that a loaded game goes on just like this one.
        const Vec3 exact = fromHouse(h, q);
        q = toHouse(h, {static_cast<double>(fallExact(exact.x)), static_cast<double>(fallExact(exact.y)), static_cast<double>(fallExact(exact.z))});
        wide = static_cast<double>(static_cast<float>(wide));
        f.holes.push_back({q, wide});
        biteWall(house, s, q, wide);
        burst(fromHouse(h, q), {-dir.x, -dir.y, -dir.z}, r0 * 1.3, "masonry");
    }
    return amount;
}

void Breaking::openRoom(int house, const Spot& s, bool wall) {
    Ruin& r = ruin(house);
    std::uint8_t& state = r.state[static_cast<std::size_t>(s.cell)];
    if ((state & breakOpen(s.side)) != 0) {
        return;
    }
    const bool first = (state & ~(kBreakStands | kBreakBuilt)) == 0;
    state = static_cast<std::uint8_t>(state | breakOpen(s.side));
    const House h = houses_[static_cast<std::size_t>(house)];
    int i = 0, j = 0, k = 0;
    cellOf(h, s.cell, i, j, k);
    double lo[3], hi[3];
    cellBox(h, i, j, k, lo, hi);
    const Vec3 mid = faceAt(house, s);
    const double nx = kBreakSideX[s.side], ny = kBreakSideY[s.side];
    const double wide = kBreakSideX[s.side] != 0 ? hi[1] - lo[1] : hi[0] - lo[0], deepest = kBreakSideX[s.side] != 0 ? h.w : h.d;
    const double deep = std::min(how_.roomDeep + (h.wide ? 0.4 : 0.0), deepest - 0.6);
    if (k == 0) {
        BreakGround g;
        g.what = BreakGround::What::Opened;
        g.middle = fromHouse(h, {mid.x - nx * deep * 0.5, mid.y - ny * deep * 0.5, 0.0});
        g.yaw = h.yaw + 90.0 * s.side;
        g.hx = wide * 0.5;
        g.hy = deep * 0.5;
        g.house = house;
        ground_.push_back(std::move(g));
        const Vec3 in = fromHouse(h, {mid.x - nx * 2.0, mid.y - ny * 2.0, 0.0});
        for (const Room& room : rooms_) {
            const double c = std::cos(room.yaw * kBreakRad), sn = std::sin(room.yaw * kBreakRad);
            const double x = in.x - room.x, y = in.y - room.y;
            if (std::abs(x * c + y * sn) < room.w * 0.5 && y * c - x * sn > -0.3 && y * c - x * sn < room.d) {
                return;  // a real room is there already
            }
        }
    }
    if (!wall) {  // laid open by what broke off beside it
        if (r.shown >= kFallShownRooms) {
            return;
        }
        ++r.shown;
    }
    // Panels first: a bare side of the house gets one to break.
    if (wall && h.whole < 0 && wallsOf(house, s, false).empty()) {
        put(house, "BR_Wall" + look(house), {mid.x, mid.y, lo[2]}, 90.0 * s.side, wide / 3.0, 1.0, (hi[2] - lo[2]) / 3.0);
    }
    const double skin = 0.02;
    double a[3] = {mid.x - nx * deep, mid.y - ny * deep, lo[2] + skin}, b[3] = {mid.x + nx * 0.4, mid.y + ny * 0.4, hi[2] - skin};
    if (kBreakSideX[s.side] != 0) {
        a[1] = lo[1] + skin;
        b[1] = hi[1] - skin;
    } else {
        a[0] = lo[0] + skin;
        b[0] = hi[0] - skin;
    }
    for (int c = 0; c < 3; ++c) {
        if (a[c] > b[c]) {
            std::swap(a[c], b[c]);
        }
    }
    const std::vector<int> own = r.own;
    for (const int n : own) {
        const Piece& p = pieces_[static_cast<std::size_t>(n)];
        if (!p.gone && how_.kinds[static_cast<std::size_t>(p.kind)].act == BreakAct::Core) {
            cut(house, n, a, b, "xyz", 0);
        }
    }
    if (first || !wall) {
        const Vec3 where{mid.x - nx * (wall ? 0.22 : 0.0), mid.y - ny * (wall ? 0.22 : 0.0), lo[2] + skin};
        const std::uint32_t pick = breakHash(h.x + mid.x, h.y + mid.y, lo[2]);
        put(house, "BR_Room" + std::to_string(pick % 4u), where, 90.0 * s.side, wide / 3.0, (deep - 0.22) / 3.0, (hi[2] - lo[2]) / 3.0);
    }
}

void Breaking::biteWall(int house, const Spot& s, const Vec3& local, double radius) {
    openRoom(house, s, true);
    const House h = houses_[static_cast<std::size_t>(house)];
    const Vec3 at = fromHouse(h, local);
    const double nx = kBreakSideX[s.side], ny = kBreakSideY[s.side];
    for (const int n : wallsOf(house, s, true)) {
        const Piece& p = pieces_[static_cast<std::size_t>(n)];
        const BreakKind& k = how_.kinds[static_cast<std::size_t>(p.kind)];
        double t = 0.0;
        if (!rayPiece(p, fromHouse(h, {local.x + nx * 1.3, local.y + ny * 1.3, local.z}), fromHouse(h, {local.x - nx, local.y - ny, local.z}), radius * 0.8, t)) {
            continue;
        }
        if (k.act == BreakAct::Part) {
            breakPiece(n, {nx, ny, 0.0});
            continue;
        }
        const Vec3 q = toPiece(p, at);
        Bite b;
        b.x = static_cast<float>(q.x);
        b.y = static_cast<float>(q.y);
        b.z = static_cast<float>(q.z);
        const auto by = [](double v, float scale) { return static_cast<float>(v / std::max(0.05, static_cast<double>(std::abs(scale)))); };
        b.rx = by(radius, p.at.sx);
        b.ry = by(std::max(radius, 1.6), p.at.sy);  // through a deep bay too
        b.rz = by(radius, p.at.sz);
        bitePiece(n, b);
    }
    put(house, "BR_Rim" + look(house), {local.x, local.y, local.z}, 90.0 * s.side, radius, 1.0, radius);
    if (!ruin(house).faces[s.cell * 4 + s.side].litter && s.cell < h.nx * h.ny * 3) {
        ruin(house).faces[s.cell * 4 + s.side].litter = true;
        const Vec3 mid = faceAt(house, s);
        put(house, "BR_Scatter", {mid.x + nx * 0.9, mid.y + ny * 0.9, 0.0}, 90.0 * s.side, 1.0, 1.0, 1.0);
    }
}

// The bay is out: a ragged hole from floor to ceiling, with broken brick all round and pieces that hold on in its corners. `bare`: struck again
// after that, or so hard that nothing holds on.
void Breaking::wallGone(int house, const Spot& s, const Vec3& dir, bool bare) {
    openRoom(house, s, true);
    const House h = houses_[static_cast<std::size_t>(house)];
    int i = 0, j = 0, k = 0;
    cellOf(h, s.cell, i, j, k);
    double lo[3], hi[3];
    cellBox(h, i, j, k, lo, hi);
    const Vec3 mid = faceAt(house, s);
    const double nx = kBreakSideX[s.side], ny = kBreakSideY[s.side];
    const bool across = kBreakSideX[s.side] != 0;
    const double wide = (across ? hi[1] - lo[1] : hi[0] - lo[0]) * 0.5, high = (hi[2] - lo[2]) * 0.5;
    const std::uint32_t pick = breakHash(h.x + mid.x, h.y + mid.y, lo[2]);
    // No two holes alike; one at the ground goes down to it, so that one can walk in.
    const double reachX = wide * (0.88 + 0.12 * static_cast<double>(pick % 11u) / 10.0), reachZ = high * (k == 0 ? 1.12 : 0.93);
    const double shift = (static_cast<double>(pick / 11u % 9u) / 8.0 - 0.5) * 0.3, up = k == 0 ? -high * 0.24 : -high * 0.04;
    const Vec3 heart{mid.x + (across ? 0.0 : shift), mid.y + (across ? shift : 0.0), mid.z + up};
    bool ragged = false;
    for (const int n : wallsOf(house, s, true)) {
        const Piece& p = pieces_[static_cast<std::size_t>(n)];
        const BreakKind& kind = how_.kinds[static_cast<std::size_t>(p.kind)];
        double plo[3], phi[3];
        localBox(p, plo, phi);
        const double pw = (phi[0] - plo[0]) * static_cast<double>(p.at.sx), ph = (phi[2] - plo[2]) * static_cast<double>(p.at.sz);
        const bool small = pw < wide * 2.6 && ph < high * 2.6;
        if (kind.act == BreakAct::Part || (bare && kind.act == BreakAct::Wall && small)) {
            breakPiece(n, dir);
            continue;
        }
        const Vec3 q = toPiece(p, fromHouse(h, bare ? mid : heart));
        Bite b;
        b.round = !bare;
        b.x = static_cast<float>(q.x);
        b.y = static_cast<float>(q.y);
        b.z = static_cast<float>(q.z);
        const auto by = [](double v, float scale) { return static_cast<float>(v / std::max(0.05, static_cast<double>(std::abs(scale)))); };
        b.rx = by(bare ? wide - 0.05 : reachX, p.at.sx);
        b.ry = by(bare ? 1.6 : 2.4, p.at.sy);
        b.rz = by(bare ? high - 0.05 : reachZ, p.at.sz);
        if (small) {
            bites_.erase(n);  // the holes that were in it are in this one
        }
        bitePiece(n, b);
        ragged = ragged || !bare;
        if (small && meshes_[static_cast<std::size_t>(p.mesh)].solid) {  // what holds on in the corners is no wall to anybody
            BreakGround g;
            g.mesh = meshes_[static_cast<std::size_t>(p.mesh)].name;
            g.at = p.at;
            g.house = house;
            ground_.push_back(std::move(g));
        }
    }
    for (const int n : std::vector<int>(ruin(house).own)) {  // the rims of holes that were in it
        const Piece& p = pieces_[static_cast<std::size_t>(n)];
        if (!p.gone && meshes_[static_cast<std::size_t>(p.mesh)].name.rfind("BR_Rim", 0) == 0) {
            const Vec3 q = toHouse(h, {static_cast<double>(p.at.x), static_cast<double>(p.at.y), static_cast<double>(p.at.z)});
            if (std::abs((q.x - mid.x) * nx + (q.y - mid.y) * ny) < 0.3 && std::abs(across ? q.y - mid.y : q.x - mid.x) < wide && std::abs(q.z - mid.z) < high) {
                remove(n, 0);
            }
        }
    }
    Face& f = ruin(house).faces[s.cell * 4 + s.side];
    f.gone = true;
    f.bare = !ragged;
    f.day = day_;
    if (ragged) {
        put(house, "BR_Rim" + look(house), heart, 90.0 * s.side, reachX, 1.0, reachZ);
        crackRound(house, s);
    } else {
        put(house, "BR_Edge" + look(house), {mid.x, mid.y, lo[2]}, 90.0 * s.side, wide / 1.5, 1.0, high / 1.5);
    }
    if (!f.litter && k < 4) {
        f.litter = true;
        put(house, "BR_Scatter", {mid.x + nx * 0.9, mid.y + ny * 0.9, 0.0}, 90.0 * s.side, 1.2, 1.2, 1.3);
    }
    if (!f.heaped && k < 4) {  // what the wall was made of lies under it
        f.heaped = true;
        put(house, "BR_Heap", {mid.x + nx * 0.05, mid.y + ny * 0.05, 0.0}, 90.0 * s.side, wide / 1.5, 1.0 + 0.12 * k, 1.0);
    }
    burst(fromHouse(h, mid), dir, std::min(wide, high) * 1.3, "masonry");
}

// The walls beside, over and under a hole that size do not stay whole: they show what the damaged houses of the city show.
void Breaking::crackRound(int house, const Spot& s) {
    const House& h = houses_[static_cast<std::size_t>(house)];
    int i = 0, j = 0, k = 0;
    cellOf(h, s.cell, i, j, k);
    double lo[3], hi[3];
    cellBox(h, i, j, k, lo, hi);
    const Vec3 mid = faceAt(house, s);
    const double nx = kBreakSideX[s.side], ny = kBreakSideY[s.side];
    const double wide = kBreakSideX[s.side] != 0 ? hi[1] - lo[1] : hi[0] - lo[0], high = hi[2] - lo[2];
    const std::vector<int> own = ruin(house).own;
    for (const int n : own) {
        Piece& p = pieces_[static_cast<std::size_t>(n)];
        const BreakAct act = how_.kinds[static_cast<std::size_t>(p.kind)].act;
        if (p.gone || p.at.wear >= kFallCracked || (act != BreakAct::Wall && act != BreakAct::Part)) {
            continue;
        }
        double plo[3], phi[3];
        localBox(p, plo, phi);
        const Vec3 q = toHouse(h, {static_cast<double>(p.at.x), static_cast<double>(p.at.y), static_cast<double>(p.at.z)});
        const double off = (q.x - mid.x) * nx + (q.y - mid.y) * ny, along = kBreakSideX[s.side] != 0 ? q.y - mid.y : q.x - mid.x;
        const double rise = q.z + (plo[2] + phi[2]) * 0.5 * static_cast<double>(p.at.sz) - mid.z;
        if (std::abs(off) > 1.4 || std::abs(along) > wide * 1.15 || std::abs(rise) > high * 1.15) {
            continue;
        }
        built_.emplace(n, p.at);
        p.at.wear = kFallCracked;
        redraw(n);
    }
}

void Breaking::hurtFrame(int house, int cell, float amount, const Vec3& dir) {
    Ruin& r = ruin(house);
    float& taken = r.frame[static_cast<std::size_t>(cell)];
    taken += amount;
    r.day[static_cast<std::size_t>(cell)] = day_;
    ++changes_;
    if (taken >= how_.frame) {
        loseCells(house, {cell}, dir, 0);
        settle(house, dir);
    }
}

// ---- floors and whole houses ----

int Breaking::put(int house, const std::string& mesh, const Vec3& local, double yaw, double sx, double sy, double sz) {
    const House& h = houses_[static_cast<std::size_t>(house)];
    const Vec3 w = fromHouse(h, local);
    Instance i{};
    i.x = static_cast<float>(w.x);
    i.y = static_cast<float>(w.y);
    i.z = static_cast<float>(w.z);
    i.yaw = static_cast<float>(h.yaw + yaw);
    i.sx = static_cast<float>(sx);
    i.sy = static_cast<float>(sy);
    i.sz = static_cast<float>(sz);
    i.seed = static_cast<float>(breakHash(w.x, w.y, w.z) % 1000u) / 1000.0f;
    i.wear = 1.0f;
    i.lit = 1.0f;  // the bulb of a room
    return add(mesh, i, house);
}

void Breaking::cut(int house, int piece, const double lo[3], const double hi[3], const std::string& axes, int group) {
    const Piece p = pieces_[static_cast<std::size_t>(piece)];
    const House h = houses_[static_cast<std::size_t>(house)];
    double plo[3], phi[3];
    localBox(p, plo, phi);
    double qlo[3] = {1.0e18, 1.0e18, 1.0e18}, qhi[3] = {-1.0e18, -1.0e18, -1.0e18};
    const Vec3 mid{(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, 0.0};
    // A solid that stands askew to its house is cut a little less, not a lot more.
    const double askew = std::abs(std::sin((static_cast<double>(p.at.yaw) - h.yaw) * 2.0 * kBreakRad)) > 0.1 ? 0.8 : 1.0;
    for (int c = 0; c < 8; ++c) {
        const Vec3 corner{mid.x + (((c & 1) != 0 ? hi[0] : lo[0]) - mid.x) * askew, mid.y + (((c & 2) != 0 ? hi[1] : lo[1]) - mid.y) * askew, (c & 4) != 0 ? hi[2] : lo[2]};
        const Vec3 q = toPiece(p, fromHouse(h, corner));
        const double v[3] = {q.x, q.y, q.z};
        for (int a = 0; a < 3; ++a) {
            qlo[a] = std::min(qlo[a], v[a]);
            qhi[a] = std::max(qhi[a], v[a]);
        }
    }
    const double scale[3] = {static_cast<double>(p.at.sx), static_cast<double>(p.at.sy), static_cast<double>(p.at.sz)};
    for (int a = 0; a < 3; ++a) {
        if (axes.find("xyz"[a]) == std::string::npos) {
            const double at = (plo[a] + phi[a]) * 0.5;
            if (at < qlo[a] - 0.6 || at > qhi[a] + 0.6) {
                return;
            }
            qlo[a] = plo[a];
            qhi[a] = phi[a];
        }
        qlo[a] = std::max(qlo[a], plo[a]);
        qhi[a] = std::min(qhi[a], phi[a]);
        if ((qhi[a] - qlo[a]) * scale[a] < 0.03) {
            return;
        }
    }
    remove(piece, 0);
    const BreakTurn turn = BreakTurn::of(p.at);
    const auto part = [&](const double a[3], const double b[3]) {
        for (int c = 0; c < 3; ++c) {
            if ((b[c] - a[c]) * scale[c] < 0.12 && (b[c] - a[c]) < (phi[c] - plo[c]) * 0.999) {
                return -1;
            }
        }
        Instance i = p.at;
        double s[3], off[3];
        for (int c = 0; c < 3; ++c) {
            s[c] = (b[c] - a[c]) / std::max(1.0e-6, phi[c] - plo[c]) * scale[c];
            off[c] = a[c] * scale[c] - plo[c] * s[c];
        }
        const Vec3 to = turn.turn({off[0], off[1], off[2]});
        i.x += static_cast<float>(to.x);
        i.y += static_cast<float>(to.y);
        i.z += static_cast<float>(to.z);
        i.sx = static_cast<float>(s[0]);
        i.sy = static_cast<float>(s[1]);
        i.sz = static_cast<float>(s[2]);
        return add(meshes_[static_cast<std::size_t>(p.mesh)].name, i, house);
    };
    if (group > 0) {  // the very part that falls
        const int falls = part(qlo, qhi);
        if (falls >= 0) {
            remove(falls, group);
        }
    }
    const double full[3][2] = {{plo[0], phi[0]}, {plo[1], phi[1]}, {plo[2], phi[2]}};
    double from[3] = {full[0][0], full[1][0], full[2][0]}, to[3] = {full[0][1], full[1][1], full[2][1]};
    for (const int c : {2, 0, 1}) {  // slabs over and under it, then its sides
        double a[3] = {from[0], from[1], from[2]}, b[3] = {to[0], to[1], to[2]};
        b[c] = qlo[c];
        part(a, b);
        b[c] = to[c];
        a[c] = qhi[c];
        part(a, b);
        from[c] = qlo[c];
        to[c] = qhi[c];
    }
}

void Breaking::clear(int house, const double lo[3], const double hi[3], int group) {
    const House h = houses_[static_cast<std::size_t>(house)];
    double out[3], in[3];
    for (int c = 0; c < 3; ++c) {
        out[c] = hi[c];
        in[c] = lo[c];
    }
    const double e = 0.05;
    in[0] -= lo[0] < -h.w * 0.5 + e ? 2.6 : 0.0;
    out[0] += hi[0] > h.w * 0.5 - e ? 2.6 : 0.0;
    in[1] -= lo[1] < -h.d * 0.5 + e ? 2.6 : 0.0;
    out[1] += hi[1] > h.d * 0.5 - e ? 2.6 : 0.0;
    in[2] -= lo[2] < 0.1 ? 0.5 : 0.12;
    out[2] += hi[2] > h.top() - e ? 40.0 : -0.12;
    for (const int n : std::vector<int>(ruin(house).own)) {
        const Piece p = pieces_[static_cast<std::size_t>(n)];
        if (p.gone) {
            continue;
        }
        const BreakKind& k = how_.kinds[static_cast<std::size_t>(p.kind)];
        const std::string& name = meshes_[static_cast<std::size_t>(p.mesh)].name;
        double plo[3], phi[3];
        localBox(p, plo, phi);
        // Its own oblong in the house's frame.
        const BreakTurn turn = BreakTurn::of(p.at);
        double alo[3] = {1.0e18, 1.0e18, 1.0e18}, ahi[3] = {-1.0e18, -1.0e18, -1.0e18};
        for (int c = 0; c < 8; ++c) {
            const Vec3 q = turn.turn({((c & 1) != 0 ? phi[0] : plo[0]) * static_cast<double>(p.at.sx), ((c & 2) != 0 ? phi[1] : plo[1]) * static_cast<double>(p.at.sy),
                                      ((c & 4) != 0 ? phi[2] : plo[2]) * static_cast<double>(p.at.sz)});
            const Vec3 w = toHouse(h, {q.x + static_cast<double>(p.at.x), q.y + static_cast<double>(p.at.y), q.z + static_cast<double>(p.at.z)});
            const double v[3] = {w.x, w.y, w.z};
            for (int a = 0; a < 3; ++a) {
                alo[a] = std::min(alo[a], v[a]);
                ahi[a] = std::max(ahi[a], v[a]);
            }
        }
        double share = 1.0;
        bool inside = true;
        for (int a = 0; a < 3; ++a) {
            const double mid = (alo[a] + ahi[a]) * 0.5;
            inside = inside && mid >= in[a] && mid <= out[a];
            share *= std::max(0.0, std::min(ahi[a], out[a]) - std::max(alo[a], in[a])) / std::max(0.01, ahi[a] - alo[a]);
        }
        const bool heaped = name.rfind("BR_Pile", 0) == 0 || name.rfind("BR_Spill", 0) == 0 || name.rfind("BR_Scatter", 0) == 0 || name == "BR_Heap";
        if (share < (k.stretch.empty() ? 0.02 : 1.0e-7) || heaped) {  // one cell is little of a core that fills the whole house
            continue;
        }
        if (inside && share > 0.7) {
            remove(n, group);
        } else if (!k.stretch.empty()) {
            const double low[3] = {in[0], in[1], lo[2] < 0.1 ? in[2] : lo[2]}, over[3] = {out[0], out[1], hi[2] > h.top() - e ? out[2] : hi[2]};
            cut(house, n, low, over, k.stretch, group);
        } else if (k.act == BreakAct::Wall || k.act == BreakAct::Whole) {
            if (share < 0.05) {
                continue;
            }
            const Vec3 a = toPiece(p, fromHouse(h, {in[0], in[1], in[2]})), b = toPiece(p, fromHouse(h, {out[0], out[1], out[2]}));
            Bite bite;
            bite.round = false;
            bite.x = static_cast<float>((a.x + b.x) * 0.5);
            bite.y = static_cast<float>((a.y + b.y) * 0.5);
            bite.z = static_cast<float>((a.z + b.z) * 0.5);
            bite.rx = static_cast<float>(std::abs(b.x - a.x) * 0.5);
            bite.ry = static_cast<float>(std::abs(b.y - a.y) * 0.5);
            bite.rz = static_cast<float>(std::abs(b.z - a.z) * 0.5);
            bitePiece(n, bite);
        } else if (inside || share > 0.5) {
            remove(n, group);
        }
    }
}

void Breaking::loseCells(int house, const std::vector<int>& cells, const Vec3& dir, int group) {
    Ruin& r = ruin(house);
    const House h = houses_[static_cast<std::size_t>(house)];
    std::vector<std::uint8_t> lost(r.state.size(), 0);
    int count = 0;
    for (const int c : cells) {
        const auto n = static_cast<std::size_t>(c);
        if ((r.state[n] & kBreakStands) != 0) {
            r.state[n] = kBreakBuilt;
            r.frame[n] = 0.0f;
            r.day[n] = day_;
            lost[n] = 1;
            --r.left;
            ++count;
            for (int side = 0; side < 4; ++side) {
                r.faces.erase(c * 4 + side);
            }
        }
    }
    if (count == 0) {
        return;
    }
    ++changes_;
    std::vector<std::uint8_t> open = lost;
    const auto isOpen = [&](int i, int j, int k) { return open[static_cast<std::size_t>(cellIndex(h, i, j, k))] != 0; };
    for (int k = 0; k < h.ns; ++k) {  // as few oblongs as will do
        for (int j = 0; j < h.ny; ++j) {
            for (int i = 0; i < h.nx; ++i) {
                if (!isOpen(i, j, k)) {
                    continue;
                }
                int i1 = i, j1 = j, k1 = k;
                while (i1 + 1 < h.nx && isOpen(i1 + 1, j, k)) {
                    ++i1;
                }
                const auto row = [&](int jj, int kk) {
                    for (int a = i; a <= i1; ++a) {
                        if (!isOpen(a, jj, kk)) {
                            return false;
                        }
                    }
                    return true;
                };
                while (j1 + 1 < h.ny && row(j1 + 1, k)) {
                    ++j1;
                }
                const auto floorFull = [&](int kk) {
                    for (int b = j; b <= j1; ++b) {
                        if (!row(b, kk)) {
                            return false;
                        }
                    }
                    return true;
                };
                while (k1 + 1 < h.ns && floorFull(k1 + 1)) {
                    ++k1;
                }
                for (int c = k; c <= k1; ++c) {
                    for (int b = j; b <= j1; ++b) {
                        for (int a = i; a <= i1; ++a) {
                            open[static_cast<std::size_t>(cellIndex(h, a, b, c))] = 0;
                        }
                    }
                }
                double lo[3], hi[3], a[3], b[3];
                cellBox(h, i, j, k, lo, a);
                cellBox(h, i1, j1, k1, b, hi);
                clear(house, lo, hi, group);
                const Vec3 mid = fromHouse(h, {(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, (lo[2] + hi[2]) * 0.5});
                burst(mid, dir, std::min(9.0, 0.5 * std::max(hi[0] - lo[0], hi[2] - lo[2])), "masonry");
            }
        }
    }
    // What is laid open: the rooms beside it, and the floor on top of what still stands.
    for (std::size_t n = 0; n < lost.size(); ++n) {
        if (lost[n] == 0) {
            continue;
        }
        int i = 0, j = 0, k = 0;
        cellOf(h, static_cast<int>(n), i, j, k);
        for (int side = 0; side < 4; ++side) {
            const int a = i + kBreakSideX[side], b = j + kBreakSideY[side];
            if (stands(house, a, b, k)) {
                openRoom(house, {cellIndex(h, a, b, k), (side + 2) % 4}, false);
            }
        }
        if (k > 0 && stands(house, i, j, k - 1)) {
            double lo[3], hi[3];
            cellBox(h, i, j, k, lo, hi);
            put(house, "BR_Floor", {(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, lo[2]}, 0.0, (hi[0] - lo[0]) / 3.0, (hi[1] - lo[1]) / 3.0, 1.0);
        }
    }
    // Where it goes: down its own column as far as something stands.
    Falling f;
    f.house = house;
    f.dir = dir;
    double drop = 0.0;
    for (int j = 0; j < h.ny; ++j) {
        for (int i = 0; i < h.nx; ++i) {
            int lowest = -1, many = 0;
            for (int k = 0; k < h.ns; ++k) {
                if (lost[static_cast<std::size_t>(cellIndex(h, i, j, k))] != 0) {
                    lowest = lowest < 0 ? k : lowest;
                    ++many;
                }
            }
            if (many == 0) {
                continue;
            }
            int on = lowest;
            while (on > 0 && !stands(house, i, j, on - 1)) {
                --on;
            }
            Heap p;
            p.house = house;
            p.i = i;
            p.j = j;
            p.rest = h.floor(on);
            p.high = std::min(on > 0 ? 0.9 : how_.pileMost, many * h.storey * how_.pileShare);
            drop = std::max(drop, h.floor(lowest) - p.rest);
            f.heaps.push_back(p);
        }
    }
    if (quiet_) {
        return;  // the heaps have marks of their own
    }
    f.due = now_ + (group > 0 ? how_.creak + std::sqrt(2.0 * std::max(1.0, drop) / 9.81) : std::sqrt(2.0 * std::max(0.3, drop) / 9.81));
    if (group > 0) {
        BreakOp op;
        op.what = BreakOp::What::Fall;
        op.group = group;
        op.wait = static_cast<float>(how_.creak);
        op.power = static_cast<float>(drop + h.storey);
        op.dir = dir;
        op.at.x = static_cast<float>(h.x);
        op.at.y = static_cast<float>(h.y);
        op.at.yaw = static_cast<float>(h.yaw);
        op.made = "masonry";
        ops_.push_back(std::move(op));
        BreakGround g;
        g.what = BreakGround::What::Falls;
        g.middle = {h.x, h.y, 0.0};
        g.yaw = h.yaw;
        g.hx = h.w * 0.5 + 4.0;
        g.hy = h.d * 0.5 + 4.0;
        g.high = drop;
        g.house = house;
        ground_.push_back(std::move(g));
    }
    falls_.push_back(std::move(f));
}

void Breaking::settle(int house, const Vec3& dir) {
    const House h = houses_[static_cast<std::size_t>(house)];
    if (h.kept) {
        return;
    }
    for (int turn = 0; turn < 6; ++turn) {
        const Ruin& r = ruin(house);
        std::vector<int> hang(r.state.size(), -1);  // storeys it hangs over nothing; -1: nothing holds it
        const auto at = [&](int i, int j, int k) -> int& { return hang[static_cast<std::size_t>(cellIndex(h, i, j, k))]; };
        std::vector<int> falls;
        int lowest = h.ns, levels = 0;
        std::vector<std::uint8_t> gone(static_cast<std::size_t>(h.nx * h.ny), 0);
        bool over = false;  // everything from here up comes down
        for (int k = 0; k < h.ns; ++k) {
            int left = 0, built = 0, here = 0;
            for (int j = 0; j < h.ny; ++j) {
                for (int i = 0; i < h.nx; ++i) {
                    if (stands(house, i, j, k) && (k == 0 || at(i, j, k - 1) >= 0)) {
                        at(i, j, k) = k == 0 ? 0 : at(i, j, k - 1);
                    }
                }
            }
            std::vector<int> held;
            for (int j = 0; j < h.ny; ++j) {
                for (int i = 0; i < h.nx; ++i) {
                    if (!stands(house, i, j, k) || at(i, j, k) >= 0) {
                        continue;
                    }
                    int beside = 0;
                    for (int side = 0; side < 4; ++side) {
                        const int a = i + kBreakSideX[side], b = j + kBreakSideY[side];
                        beside += a >= 0 && b >= 0 && a < h.nx && b < h.ny && at(a, b, k) >= 0 ? 1 : 0;
                    }
                    int above = 1;  // storeys stacked on it that it would have to carry
                    while (stands(house, i, j, k + above)) {
                        ++above;
                    }
                    if (beside >= 2 || (beside == 1 && above <= how_.overhang)) {
                        held.push_back(cellIndex(h, i, j, k));
                    }
                }
            }
            for (const int c : held) {
                hang[static_cast<std::size_t>(c)] = 1;
            }
            for (int j = 0; j < h.ny; ++j) {
                for (int i = 0; i < h.nx; ++i) {
                    const int c = cellIndex(h, i, j, k);
                    built += (r.state[static_cast<std::size_t>(c)] & kBreakBuilt) != 0 ? 1 : 0;
                    if (!stands(house, i, j, k)) {
                        continue;
                    }
                    if (over || at(i, j, k) < 0) {
                        at(i, j, k) = -1;
                        falls.push_back(c);
                        gone[static_cast<std::size_t>(j * h.nx + i)] = 1;
                        ++here;
                    } else {
                        ++left;
                    }
                }
            }
            if (here > 0) {
                lowest = std::min(lowest, k);
                levels += here * 2 >= built ? 1 : 0;
            }
            over = over || (built > 0 && static_cast<double>(left) < how_.standShare * built);
        }
        if (falls.empty()) {
            return;
        }
        if (levels >= how_.crush) {  // that much coming down takes along what is under it
            for (int k = 0; k < lowest; ++k) {
                for (int j = 0; j < h.ny; ++j) {
                    for (int i = 0; i < h.nx; ++i) {
                        if (gone[static_cast<std::size_t>(j * h.nx + i)] != 0 && stands(house, i, j, k)) {
                            falls.push_back(cellIndex(h, i, j, k));
                        }
                    }
                }
            }
        }
        std::sort(falls.begin(), falls.end());
        loseCells(house, falls, dir, ++groups_);
    }
}

void Breaking::heap(const Heap& p) {
    for (auto& [old, day] : heaps_) {  // more on the same heap
        if (old.house == p.house && old.i == p.i && old.j == p.j && std::abs(old.rest - p.rest) < 0.5) {
            Heap more = p;
            more.high = std::min(p.rest > 0.5 ? 1.2 : how_.pileMost, old.high + p.high);
            if (more.high - old.high < 0.15) {
                return;
            }
            old.high = more.high;
            day = day_;
            const House& h = houses_[static_cast<std::size_t>(p.house)];
            double lo[3], hi[3];
            cellBox(h, p.i, p.j, 0, lo, hi);
            for (const int n : std::vector<int>(ruin(p.house).own)) {
                const Piece& q = pieces_[static_cast<std::size_t>(n)];
                const Vec3 at = toHouse(h, {static_cast<double>(q.at.x), static_cast<double>(q.at.y), static_cast<double>(q.at.z)});
                if (!q.gone && meshes_[static_cast<std::size_t>(q.mesh)].name.rfind("BR_Pile", 0) == 0 && at.x > lo[0] && at.x < hi[0] && at.y > lo[1] && at.y < hi[1] &&
                    std::abs(at.z - p.rest) < 0.5) {
                    Instance bigger = q.at;
                    bigger.sz = static_cast<float>(more.high / kFallPile);
                    const std::string mesh = meshes_[static_cast<std::size_t>(q.mesh)].name;
                    remove(n, 0);
                    ops_.back().quiet = true;
                    add(mesh, bigger, p.house);
                    return;
                }
            }
            return;
        }
    }
    heaps_.push_back({p, day_});
    const House h = houses_[static_cast<std::size_t>(p.house)];
    double lo[3], hi[3];
    cellBox(h, p.i, p.j, 0, lo, hi);
    const Vec3 mid{(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, p.rest};
    const std::uint32_t pick = breakHash(h.x + mid.x, h.y + mid.y, p.rest);
    put(p.house, "BR_Pile" + std::to_string(pick % 3u), mid, 90.0 * static_cast<double>(pick / 3u % 4u), (hi[0] - lo[0]) / 2.7, (hi[1] - lo[1]) / 2.7, p.high / kFallPile);
    if (p.rest < 0.1) {
        BreakGround g;
        g.what = BreakGround::What::Landed;
        g.middle = fromHouse(h, mid);
        g.yaw = h.yaw;
        g.hx = (hi[0] - lo[0]) * 0.5;
        g.hy = (hi[1] - lo[1]) * 0.5;
        g.high = p.high;
        g.inside = true;
        g.house = p.house;
        ground_.push_back(g);
        for (int side = 0; side < 4 && p.high > 0.9; ++side) {  // and out into the street
            const int a = p.i + kBreakSideX[side], b = p.j + kBreakSideY[side];
            if (a >= 0 && b >= 0 && a < h.nx && b < h.ny) {
                continue;
            }
            const double wide = kBreakSideX[side] != 0 ? hi[1] - lo[1] : hi[0] - lo[0], out = std::clamp(p.high * 0.8, 1.2, 3.2);
            const Vec3 at{kBreakSideX[side] != 0 ? (side == 1 ? hi[0] : lo[0]) : mid.x, kBreakSideY[side] != 0 ? (side == 2 ? hi[1] : lo[1]) : mid.y, 0.0};
            put(p.house, "BR_Spill" + std::to_string((pick >> 4u) % 2u), at, 90.0 * side, wide / 2.8, out / 2.0, p.high * 0.75 / kFallSpill);
            g.middle = fromHouse(h, {at.x + kBreakSideX[side] * out * 0.5, at.y + kBreakSideY[side] * out * 0.5, 0.0});
            g.hx = kBreakSideX[side] != 0 ? out * 0.5 : wide * 0.5;
            g.hy = kBreakSideX[side] != 0 ? wide * 0.5 : out * 0.5;
            g.high = p.high * 0.4;
            g.inside = false;
            ground_.push_back(g);
        }
    }
}

void Breaking::land(const Falling& f) {
    const House h = houses_[static_cast<std::size_t>(f.house)];
    double deepest = 0.0;
    for (const Heap& p : f.heaps) {
        heap(p);
        deepest = std::max(deepest, p.high);
        if (p.rest < 0.1 && p.high > 0.9) {  // what stood in the street under it
            double lo[3], hi[3];
            cellBox(h, p.i, p.j, 0, lo, hi);
            const Vec3 mid = fromHouse(h, {(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, 0.0});
            for (const int n : near(mid.x, mid.y, 4.5)) {
                const Piece& q = pieces_[static_cast<std::size_t>(n)];
                const BreakKind& k = how_.kinds[static_cast<std::size_t>(q.kind)];
                const Vec3 at = toHouse(h, {static_cast<double>(q.at.x), static_cast<double>(q.at.y), 0.0});
                if (!q.gone && !k.house && q.at.z < 1.0f && (k.act == BreakAct::Part || k.act == BreakAct::Topple) && at.x > lo[0] - 2.5 && at.x < hi[0] + 2.5 && at.y > lo[1] - 2.5 &&
                    at.y < hi[1] + 2.5) {
                    hurtPiece(n, {static_cast<double>(q.at.x), static_cast<double>(q.at.y), 0.5}, f.dir, k.hp * 3.0f);
                }
            }
        }
        if (!quiet_) {
            double lo[3], hi[3];
            cellBox(h, p.i, p.j, 0, lo, hi);
            burst(fromHouse(h, {(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, p.rest + p.high * 0.5}), {0.0, 0.0, 1.0}, 1.0 + p.high, "masonry");
        }
    }
    ++changes_;
}

void Breaking::step(double now) {
    now_ = now;
    for (std::size_t n = 0; n < falls_.size();) {
        if (falls_[n].due <= now) {
            const Falling f = falls_[n];
            falls_.erase(falls_.begin() + static_cast<std::ptrdiff_t>(n));
            land(f);
        } else {
            ++n;
        }
    }
}

// ---- saving ----

std::vector<BreakMark> Breaking::marks() const {
    std::vector<BreakMark> out;
    std::vector<int> ids;
    for (const auto& [n, taken] : hurt_) {
        if (static_cast<std::size_t>(n) < original_) {
            ids.push_back(n);
        }
    }
    std::sort(ids.begin(), ids.end());
    for (const int n : ids) {
        const Piece& p = pieces_[static_cast<std::size_t>(n)];
        const BreakKind& k = how_.kinds[static_cast<std::size_t>(p.kind)];
        const auto& [taken, day] = hurt_.at(n);
        const auto stood = built_.find(n);
        const Instance& was = stood == built_.end() ? p.at : stood->second;
        BreakMark m;
        m.kind = k.name;
        m.x = was.x;
        m.y = was.y;
        m.z = was.z;
        m.taken = taken;
        m.day = day;
        if (p.fallen) {
            const Vec3 up = BreakTurn::of(p.at).turn({0.0, 0.0, 1.0});
            m.yaw = static_cast<float>(std::atan2(up.y, up.x) / kBreakRad);
            m.size = static_cast<float>(std::acos(std::clamp(up.z, -1.0, 1.0)) / kBreakRad);
        }
        if (p.gone && p.fallen) {
            m.size = 0.0f;
        }
        out.push_back(m);
        const auto bitten = bites_.find(n);
        if (bitten != bites_.end() && !p.gone) {
            for (const Bite& b : bitten->second) {
                const Vec3 w = BreakTurn::of(p.at).turn({static_cast<double>(b.x * p.at.sx), static_cast<double>(b.y * p.at.sy), static_cast<double>(b.z * p.at.sz)});
                BreakMark q = m;
                q.what = 3;
                q.x = fallExact(static_cast<double>(p.at.x) + w.x);
                q.y = fallExact(static_cast<double>(p.at.y) + w.y);
                q.z = fallExact(static_cast<double>(p.at.z) + w.z);
                q.size = b.rx * std::abs(p.at.sx);
                out.push_back(q);
            }
        }
    }
    for (const auto& [n, r] : ruins_) {
        const House& h = houses_[static_cast<std::size_t>(n)];
        for (const auto& [key, f] : r.faces) {
            const Spot s{key / 4, key % 4};
            const Vec3 mid = faceAt(n, s), w = fromHouse(h, mid);
            BreakMark m;
            m.what = 1;
            m.x = static_cast<float>(w.x);
            m.y = static_cast<float>(w.y);
            m.z = static_cast<float>(w.z);
            m.yaw = static_cast<float>(h.yaw + 90.0 * s.side);
            m.taken = f.taken;
            m.day = f.day;
            if (f.taken > 0.0f) {
                out.push_back(m);
            }
            for (const auto& [q, radius] : f.holes) {
                if (f.gone) {
                    break;
                }
                const Vec3 o = fromHouse(h, q);
                m.what = 3;
                m.x = fallExact(o.x);
                m.y = fallExact(o.y);
                m.z = fallExact(o.z);
                m.size = static_cast<float>(radius);
                out.push_back(m);
            }
        }
        for (std::size_t c = 0; c < r.state.size(); ++c) {
            const bool lost = (r.state[c] & kBreakBuilt) != 0 && (r.state[c] & kBreakStands) == 0;
            if (!lost && r.frame[c] <= 0.0f) {
                continue;
            }
            int i = 0, j = 0, k = 0;
            cellOf(h, static_cast<int>(c), i, j, k);
            double lo[3], hi[3];
            cellBox(h, i, j, k, lo, hi);
            const Vec3 w = fromHouse(h, {(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, (lo[2] + hi[2]) * 0.5});
            BreakMark m;
            m.what = 2;
            m.x = static_cast<float>(w.x);
            m.y = static_cast<float>(w.y);
            m.z = static_cast<float>(w.z);
            m.taken = lost ? -1.0f : r.frame[c];
            m.day = r.day[c];
            out.push_back(m);
        }
    }
    const auto heapMark = [&](const Heap& p, std::int64_t day) {
        const House& h = houses_[static_cast<std::size_t>(p.house)];
        double lo[3], hi[3];
        cellBox(h, p.i, p.j, 0, lo, hi);
        const Vec3 w = fromHouse(h, {(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, p.rest});
        BreakMark m;
        m.what = 4;
        m.x = static_cast<float>(w.x);
        m.y = static_cast<float>(w.y);
        m.z = static_cast<float>(w.z);
        m.size = static_cast<float>(p.high);
        m.day = day;
        out.push_back(m);
    };
    for (const auto& [p, day] : heaps_) {
        heapMark(p, day);
    }
    for (const Falling& f : falls_) {  // saved in the middle of a fall: it lies
        for (const Heap& p : f.heaps) {
            heapMark(p, day_);
        }
    }
    return out;
}

void Breaking::restore(const std::vector<BreakMark>& marks) {
    reset();
    quiet_ = true;
    const std::int64_t today = day_;
    const auto cellAt = [&](int house, const BreakMark& m) {
        ruin(house);
        const House& h = houses_[static_cast<std::size_t>(house)];
        const Vec3 q = toHouse(h, {static_cast<double>(m.x), static_cast<double>(m.y), static_cast<double>(m.z)});
        int k = 0;
        while (k + 1 < h.ns && q.z >= h.floor(k + 1)) {
            ++k;
        }
        return cellIndex(h, h.cellAlong(q.x, h.nx, h.w), h.cellAlong(q.y, h.ny, h.d), k);
    };
    const auto wallAt = [&](const BreakMark& m, Spot& s) {
        const double a = static_cast<double>(m.yaw) * kBreakRad;
        const Vec3 in{-std::sin(a), std::cos(a), 0.0};  // front walls look along local -y
        const Vec3 at{static_cast<double>(m.x), static_cast<double>(m.y), static_cast<double>(m.z)};
        const int house = houseAt(at.x + in.x * 0.5, at.y + in.y * 0.5);
        if (house >= 0) {
            s = spotOf(house, at, in);
        }
        return s.cell >= 0 && s.side >= 0 ? house : -1;
    };
    std::map<int, std::vector<int>> lost;
    for (const BreakMark& m : marks) {  // gone parts first: they lay walls open
        if (m.what == 2) {
            const int house = houseAt(static_cast<double>(m.x), static_cast<double>(m.y));
            if (house < 0) {
                continue;
            }
            const int c = cellAt(house, m);
            ruin(house).day[static_cast<std::size_t>(c)] = m.day;
            if (m.taken < 0.0f) {
                lost[house].push_back(c);
            } else {
                ruin(house).frame[static_cast<std::size_t>(c)] = m.taken;
            }
        }
    }
    for (const auto& [house, cells] : lost) {
        std::vector<std::int64_t> days = ruin(house).day;
        loseCells(house, cells, {}, 0);
        ruin(house).day = std::move(days);
    }
    for (const BreakMark& m : marks) {
        Spot s;
        day_ = m.day;
        if (m.what == 1) {
            const int house = wallAt(m, s);
            if (house < 0) {
                continue;
            }
            Face& f = ruin(house).faces[s.cell * 4 + s.side];
            f.taken = m.taken;
            f.day = m.day;
            for (const int n : wallsOf(house, s, false)) {
                Piece& p = pieces_[static_cast<std::size_t>(n)];
                const float glass = glassOf(p);
                if (glass > 0.0f && p.at.lit >= 0.0f && m.taken >= glass) {
                    built_.emplace(n, p.at);
                    p.at.lit = -1.0f;
                    redraw(n);
                }
            }
            if (m.taken >= how_.wallGone) {
                wallGone(house, s, {}, m.taken >= how_.wallGone * kFallBare);
            }
        } else if (m.what == 3 && m.kind.empty()) {
            const int house = wallAt(m, s);
            if (house >= 0) {
                Face& f = ruin(house).faces[s.cell * 4 + s.side];
                const Vec3 q = toHouse(houses_[static_cast<std::size_t>(house)], {static_cast<double>(m.x), static_cast<double>(m.y), static_cast<double>(m.z)});
                f.holes.push_back({q, static_cast<double>(m.size)});
                biteWall(house, s, q, static_cast<double>(m.size));
            }
        } else if (m.what == 4) {
            Heap p;
            p.house = houseAt(static_cast<double>(m.x), static_cast<double>(m.y));
            if (p.house >= 0) {
                const House& h = houses_[static_cast<std::size_t>(p.house)];
                const int c = cellAt(p.house, m) % (h.nx * h.ny);
                p.i = c % h.nx;
                p.j = c / h.nx;
                p.rest = static_cast<double>(m.z);
                p.high = static_cast<double>(m.size);
                heap(p);
            }
        } else if (m.what == 0 || m.what == 3) {
            int best = -1;
            double least = m.what == 0 ? 0.4 : 0.6;
            const Vec3 at{static_cast<double>(m.x), static_cast<double>(m.y), static_cast<double>(m.z)};
            for (const int n : near(at.x, at.y, 0.6, m.what == 0)) {
                const Piece& p = pieces_[static_cast<std::size_t>(n)];
                if (static_cast<std::size_t>(n) >= original_ || (m.what == 0 && hurt_.count(n) != 0) ||  // two of a kind in one place
                     how_.kinds[static_cast<std::size_t>(p.kind)].name != m.kind) {
                    continue;
                }
                double t = 0.0;
                const double away = m.what == 0 ? breakLength({static_cast<double>(p.at.x) - at.x, static_cast<double>(p.at.y) - at.y, static_cast<double>(p.at.z) - at.z})
                                                : rayPiece(p, at, at, 0.4, t) ? 0.1 : 1.0;
                if (away < least) {
                    least = away;
                    best = n;
                }
            }
            if (best < 0) {
                continue;
            }
            Piece& p = pieces_[static_cast<std::size_t>(best)];
            const BreakKind& k = how_.kinds[static_cast<std::size_t>(p.kind)];
            if (m.what == 3) {
                const Vec3 q = toPiece(p, at);
                const auto by = [](float v, float scale) { return v / std::max(0.05f, std::abs(scale)); };
                bitePiece(best, {static_cast<float>(q.x), static_cast<float>(q.y), static_cast<float>(q.z), by(m.size, p.at.sx), by(m.size, p.at.sy), by(m.size, p.at.sz), true});
                continue;
            }
            hurt_[best] = {m.taken, m.day};
            if (p.gone) {  // its part of the house went
                continue;
            }
            if (glassOf(p) > 0.0f && m.taken >= glassOf(p)) {
                built_.emplace(best, p.at);
                p.at.lit = -1.0f;
                redraw(best);
            }
            if (k.act == BreakAct::Topple && m.taken >= k.hp) {
                if (m.size > 0.0f) {
                    const double a = static_cast<double>(m.yaw) * kBreakRad;
                    topple(best, {std::cos(a), std::sin(a), 0.0}, m.size);
                } else {
                    p.fallen = true;
                    remove(best, 0);
                }
            } else if ((k.act == BreakAct::Part && m.taken >= k.hp) || (k.act == BreakAct::Wall && m.taken >= how_.wallGone * k.tough)) {
                remove(best, 0);
            }
        }
    }
    day_ = today;
    quiet_ = false;
}

std::vector<BreakMark> Breaking::mended(const std::vector<BreakMark>& marks, const BreakRules& how, std::int64_t day) {
    std::vector<BreakMark> out;
    for (const BreakMark& m : marks) {
        const bool house = m.what == 2 || m.what == 4;
        const double days = house ? how.mendHouse : m.what == 0 && m.taken < how.wallHole ? how.mendSmall : how.mendWall;
        if (static_cast<double>(day - m.day) < days * kFallDay) {
            out.push_back(m);
        }
    }
    return out;
}

}  // namespace colony::district
