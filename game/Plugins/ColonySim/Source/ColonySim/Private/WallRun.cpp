// Creatures that run on walls: docs/design/wall-running.md.
#include "ColonySim/WallRun.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <string>
#include <utility>

namespace colony {

namespace {

constexpr float kWallSteps = static_cast<float>(kStepsPerRealSecondAt1x);
constexpr float kWallDt = 1.0f / kWallSteps;
constexpr float kWallGravity = 9.81f;
constexpr float kWallOff = 0.05f;       // metres off the face its feet are kept: no point of the way lies in the wall
constexpr float kWallLeast = 1.2f;      // a face lower than this is stepped over, not run on
constexpr float kWallStepUp = 0.6f;     // a step no higher than this is no wall
constexpr float kWallTurn = 0.45f;      // a corner is rounded over this much either side of it
constexpr float kWallEvery = 0.15f;     // metres between the points of a way
constexpr float kWallNose = 0.4f;       // it looks this far ahead along its way
constexpr float kWallTrunkThick = 0.14f;  // the thinnest trunk it runs round, metres of radius
constexpr float kWallTrunkHigh = 2.4f;
constexpr float kWallBodyUp = 0.3f;     // the middle of a body over its feet
constexpr float kWallTurnStep = 0.8f;   // cosine of the most its up turns in one step
constexpr int kWallWindow = 26;         // cells looked at round the two ends of a way
constexpr int kWallWindowMost = 72;     // cells across, at most
constexpr int kWallPops = 9000;
constexpr float kWallHit = 1.35f;       // from where it comes down: its prey is under it
constexpr int kWallDx[4] = {1, -1, 0, 0};
constexpr int kWallDy[4] = {0, 0, 1, -1};
constexpr int kWallNodes = 11;          // per cell: the ground, the top, four faces from each, a trunk
constexpr const char* kWallParts[] = {"head", "torso", "right arm", "left arm"};

float wallLen(float x, float y, float z = 0.0f) { return std::sqrt(x * x + y * y + z * z); }

void wallUnit(float& x, float& y, float& z) {
    const float n = wallLen(x, y, z);
    if (n > 1.0e-5f) {
        x /= n;
        y /= n;
        z /= n;
    }
}

float wallDist(const WallPoint& a, const WallPoint& b) { return wallLen(a.x - b.x, a.y - b.y, a.z - b.z); }

// Between two places: the up turns with it. `lean` tips it toward the sky, for a leap between two walls that face each other.
WallPoint wallBetween(const WallPoint& a, const WallPoint& b, float t, float lean = 0.0f) {
    WallPoint p;
    p.x = a.x + (b.x - a.x) * t;
    p.y = a.y + (b.y - a.y) * t;
    p.z = a.z + (b.z - a.z) * t;
    p.nx = a.nx + (b.nx - a.nx) * t;
    p.ny = a.ny + (b.ny - a.ny) * t;
    p.nz = a.nz + (b.nz - a.nz) * t + lean;
    if (wallLen(p.nx, p.ny, p.nz) < 1.0e-3f) {
        p.nz = 1.0f;
    }
    wallUnit(p.nx, p.ny, p.nz);
    return p;
}

bool wallSame(const WallPoint& a, const WallPoint& b) { return a.nx * b.nx + a.ny * b.ny + a.nz * b.nz > 0.999f; }

// Steps a leap over `d` metres takes.
int wallLeapSteps(float d, float speed) { return std::max(6, static_cast<int>(std::ceil(d / std::max(1.0f, speed) * kWallSteps))); }

// How far over the straight line a leap of `steps` steps is after `done` of them.
float wallArc(int done, int steps) {
    const float t = static_cast<float>(done) * kWallDt;
    const float all = static_cast<float>(steps) * kWallDt;
    return 0.5f * kWallGravity * t * (all - t);
}

}  // namespace

int64_t WallRunSystem::now() const { return time_.steps; }

WallRunSystem::WallRunSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, ParkourSystem& parkour, const Plants& plants,
                             ThrowSystem& thrown, const DefDatabase& defs, const GameTime& time)
    : things_(things), map_(map), combat_(combat), health_(health), parkour_(parkour), plants_(plants), thrown_(thrown), defs_(defs), time_(time) {
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& d = defs.get(id);
        if (!d.has("wallRun")) {
            continue;
        }
        WallRunSpec s;
        const auto num = [&](const char* path, float& out) { out = static_cast<float>(d.number(path, static_cast<double>(out))); };
        num("wallRun.speed", s.speed);
        num("wallRun.ride", s.ride);
        num("wallRun.liking", s.liking);
        num("wallRun.climb", s.climb);
        num("wallRun.leap", s.leap);
        num("wallRun.leapSpeed", s.leapSpeed);
        num("wallRun.strikeMin", s.strikeMin);
        num("wallRun.strikeMax", s.strikeMax);
        num("wallRun.power", s.power);
        num("wallRun.penetration", s.penetration);
        num("race.massKg", s.bodyKg);
        s.staySteps = static_cast<int>(std::lround(d.number("wallRun.staySeconds", 1.5) * static_cast<double>(kWallSteps)));
        s.damage = defs.idOf("DamageTypes", d.text("wallRun.damage", "Bite"));
        s.speed = std::clamp(s.speed, 1.0f, 20.0f);
        s.leapSpeed = std::clamp(s.leapSpeed, 3.0f, 25.0f);
        specs_.emplace(id.value, s);
    }
}

const WallRunSpec* WallRunSystem::specOf(Entity pawn) const {
    if (specs_.empty() || !things_.registry().valid(pawn)) {
        return nullptr;
    }
    const Thing* thing = things_.registry().try_get<Thing>(pawn);
    const auto it = thing != nullptr ? specs_.find(thing->def.value) : specs_.end();
    return it != specs_.end() ? &it->second : nullptr;
}

const WallRunner* WallRunSystem::of(Entity pawn) const {
    return things_.registry().valid(pawn) ? things_.registry().try_get<WallRunner>(pawn) : nullptr;
}

bool WallRunSystem::running(Entity pawn) const {
    const WallRunner* w = of(pawn);
    return w != nullptr && w->move != WallMove::Ground;
}

// ---- What stands there ----------------------------------------------------------------------------------------------

WallRunSystem::Column WallRunSystem::column(int x, int y) const {
    Column out;
    const CellPos c{x, y, 0};
    if (!map_.inBounds(c)) {
        out.ground = out.top = out.solid = out.ceiling = -1000.0f;
        return out;
    }
    const float mx = static_cast<float>(x) + 0.5f;
    const float my = static_cast<float>(y) + 0.5f;
    out.ground = map_.heightAt(mx, my);
    out.top = out.solid = out.ceiling = out.ground;
    int solid = 0;
    while (solid < Map::kLevels - 1 && (parkour_.tallBlocker(CellPos{x, y, solid}) || map_.isDoor(CellPos{x, y, solid}))) {
        ++solid;
    }
    for (int level = 1; level < Map::kLevels; ++level) {
        const CellPos up{x, y, level};
        const float t = parkour_.topSurface(up);
        if (std::isfinite(t)) {
            out.top = std::max(out.top, t);
        } else if (map_.walkable(up)) {
            out.top = std::max(out.top, map_.heightAt(mx, my, level));
        } else if (!parkour_.tallBlocker(up)) {
            break;
        }
    }
    if (pitched_ != nullptr) {
        int level = 0;
        float z = 0.0f;
        if (pitched_->coverAt(mx, my, 0, level, z)) {
            out.top = std::max(out.top, z);
        }
    }
    if (out.top <= out.ground + kWallStepUp) {
        out.top = out.ground;
    }
    if (solid > 0 && out.top > out.ground) {
        out.solid = map_.terrain(c) == Terrain::Rock ? out.top : std::min(out.top, out.ground + static_cast<float>(solid) * Map::kLevelHeightM);
    } else {
        out.floor = map_.walkable(c) && !map_.isDoor(c);
        out.inside = map_.roof(c) != Roof::None || out.top > out.ground;
        if (out.inside) {
            out.ceiling = out.ground + Map::kLevelHeightM;
        }
    }
    float height = 0.0f;
    if (map_.hasTrunk(c) && !out.inside && plants_.trunkOf(c, out.tx, out.ty, out.tr, height) && out.tr >= kWallTrunkThick && height >= kWallTrunkHigh) {
        out.trunk = true;
        out.th = height;
    }
    return out;
}

bool WallRunSystem::clear(const WallPoint& a, const WallPoint& b, const WallRunSpec& spec) const {
    const float across = wallLen(b.x - a.x, b.y - a.y);
    const float d = wallDist(a, b);
    const int steps = wallLeapSteps(d, spec.leapSpeed);
    const int looks = std::max(2, static_cast<int>(std::ceil(d / 0.3f)));
    int cx = std::numeric_limits<int>::min();
    int cy = 0;
    Column at;
    for (int i = 1; i < looks; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(looks);
        const float x = a.x + (b.x - a.x) * t;
        const float y = a.y + (b.y - a.y) * t;
        const float s = t * static_cast<float>(steps) * kWallDt;
        const float z = a.z + (b.z - a.z) * t + 0.5f * kWallGravity * s * (static_cast<float>(steps) * kWallDt - s);
        const int qx = static_cast<int>(std::floor(x));
        const int qy = static_cast<int>(std::floor(y));
        if (qx != cx || qy != cy) {
            cx = qx;
            cy = qy;
            at = column(cx, cy);
        }
        if (z < at.ground - 0.05f || z < at.solid) {
            return false;
        }
        if (at.inside && z < at.top + 0.05f && z + 2.0f * kWallBodyUp > at.ceiling) {
            return false;  // through a roof
        }
        // Trunks beside its line, but not the one it leaves or comes to.
        if (at.trunk && z < at.ground + at.th) {
            const float off = wallLen(x - at.tx, y - at.ty);
            const float own = std::min(wallLen(a.x - at.tx, a.y - at.ty), wallLen(b.x - at.tx, b.y - at.ty));
            if (off < at.tr + 0.2f && own > at.tr + 0.3f) {
                return false;
            }
        }
        if (across > 1.0f && t * across > 0.4f && (1.0f - t) * across > 0.4f && !map_.inBounds(CellPos{qx, qy, 0})) {
            return false;
        }
    }
    return true;
}

// ---- Finding a way --------------------------------------------------------------------------------------------------

// The places of one part of the map and the steps between them. A place is a cell's ground (0), its top (1), one of the
// four faces round it seen from its ground (2 to 5) or from its top (6 to 9), or the trunk that stands in it (10).
struct WallRunSystem::Search {
    struct Step {
        int node = -1;
        float cost = 0.0f;
        bool leap = false;
    };

    const WallRunSystem& sys;
    const WallRunSpec& spec;
    int x0 = 0;
    int y0 = 0;
    int w = 0;
    int h = 0;
    std::vector<Column> cols;
    std::vector<uint8_t> have;

    Search(const WallRunSystem& system, const WallRunSpec& s, float ax, float ay, float bx, float by) : sys(system), spec(s) {
        const auto span = [](float a, float b, int size, int& from, int& count) {
            int lo = static_cast<int>(std::floor(std::min(a, b))) - kWallWindow / 2;
            int hi = static_cast<int>(std::floor(std::max(a, b))) + kWallWindow / 2;
            if (hi - lo + 1 > kWallWindowMost) {  // a long way off: the part of the way next to it
                const int own = static_cast<int>(std::floor(a));
                lo = a <= b ? own - kWallWindow / 2 : own - kWallWindowMost + kWallWindow / 2;
                hi = lo + kWallWindowMost - 1;
            }
            lo = std::max(1, lo);
            hi = std::min(size - 2, hi);
            from = lo;
            count = std::max(0, hi - lo + 1);
        };
        span(ax, bx, system.map_.width(), x0, w);
        span(ay, by, system.map_.height(), y0, h);
        cols.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
        have.assign(cols.size(), 0);
    }

    bool in(int x, int y) const { return x >= x0 && y >= y0 && x < x0 + w && y < y0 + h; }
    int cellOfXY(int x, int y) const { return (y - y0) * w + (x - x0); }
    const Column& col(int x, int y) {
        const size_t i = static_cast<size_t>(cellOfXY(x, y));
        if (have[i] == 0) {
            have[i] = 1;
            cols[i] = sys.column(x, y);
        }
        return cols[i];
    }
    int node(int x, int y, int kind) const { return cellOfXY(x, y) * kWallNodes + kind; }
    int nodeX(int n) const { return x0 + (n / kWallNodes) % w; }
    int nodeY(int n) const { return y0 + (n / kWallNodes) / w; }
    static int kindOf(int n) { return n % kWallNodes; }

    // The stretch of wall one sees from (x, y), standing on its ground (`top` false) or on its top, looking `dir`.
    bool face(int x, int y, bool top, int dir, float& lo, float& hi) {
        const int bx = x + kWallDx[dir];
        const int by = y + kWallDy[dir];
        if (!in(x, y) || !in(bx, by)) {
            return false;
        }
        const Column a = col(x, y);
        const Column& b = col(bx, by);
        if (top ? a.top <= a.ground : a.solid > a.ground) {
            return false;
        }
        lo = top ? a.top : a.ground;
        hi = b.solid;
        if (!top && a.inside) {
            hi = std::min(hi, a.ceiling);
        }
        return b.solid > b.ground && hi - lo >= kWallLeast;
    }
    float rideAt(int x, int y, float lo, float hi) const {
        // Not all along one line: a slow rise and fall that is the same for everyone.
        const int along = (x + y) % 12;
        const float wave = 0.35f * (static_cast<float>(std::abs(along - 6)) / 3.0f - 1.0f);
        return std::clamp(lo + spec.ride + wave, lo + 0.45f, std::max(lo + 0.45f, hi - 0.4f));
    }

    bool place(int n, WallPoint& p) {
        const int x = nodeX(n);
        const int y = nodeY(n);
        const int kind = kindOf(n);
        const Column& c = col(x, y);
        p = WallPoint{};
        p.x = static_cast<float>(x) + 0.5f;
        p.y = static_cast<float>(y) + 0.5f;
        if (kind == 0 || kind == 1) {
            p.z = kind == 0 ? c.ground : c.top;
            return kind == 0 ? c.floor : c.top > c.ground;
        }
        if (kind == 10) {
            p.x = c.tx;
            p.y = c.ty;
            p.z = c.ground + std::min(spec.ride + 0.3f, c.th - 0.6f);
            return c.trunk;
        }
        const int dir = (kind - 2) % 4;
        float lo = 0.0f;
        float hi = 0.0f;
        if (!face(x, y, kind >= 6, dir, lo, hi)) {
            return false;
        }
        p.x += static_cast<float>(kWallDx[dir]) * (0.5f - kWallOff);
        p.y += static_cast<float>(kWallDy[dir]) * (0.5f - kWallOff);
        p.z = rideAt(x, y, lo, hi);
        p.nx = -static_cast<float>(kWallDx[dir]);
        p.ny = -static_cast<float>(kWallDy[dir]);
        p.nz = 0.0f;
        return true;
    }
    // A trunk is met on the side that looks at whoever comes.
    WallPoint seen(int n, const WallPoint& p, float x, float y) {
        if (kindOf(n) != 10) {
            return p;
        }
        const Column& c = col(nodeX(n), nodeY(n));
        WallPoint q = p;
        float dx = x - c.tx;
        float dy = y - c.ty;
        float dz = 0.0f;
        if (wallLen(dx, dy) < 1.0e-3f) {
            dx = 1.0f;
        }
        wallUnit(dx, dy, dz);
        q.x = c.tx + dx * (c.tr + kWallOff);
        q.y = c.ty + dy * (c.tr + kWallOff);
        q.nx = dx;
        q.ny = dy;
        q.nz = 0.0f;
        return q;
    }

    void leapTo(int from, const WallPoint& a, int to, std::vector<Step>& out) {
        WallPoint b;
        if (!place(to, b)) {
            return;
        }
        const WallPoint p = seen(from, a, b.x, b.y);
        const WallPoint q = seen(to, b, a.x, a.y);
        const float d = wallDist(p, q);
        if (d > spec.leap || d < 0.8f || q.z - p.z > 1.4f || !sys.clear(p, q, spec)) {
            return;
        }
        out.push_back(Step{to, 0.45f + d * 0.7f * (kindOf(to) == 0 ? 1.0f : spec.liking), true});
    }

    // Leaps from a wall, a trunk or a roof the way (sx, sy) goes: onto the first thing it comes to.
    void leapsAlong(int from, const WallPoint& a, int sx, int sy, std::vector<Step>& out) {
        const int x = nodeX(from);
        const int y = nodeY(from);
        const int most = static_cast<int>(std::floor(spec.leap)) + 1;
        bool down = false;
        for (int k = 1; k <= most; ++k) {
            const int qx = x + sx * k;
            const int qy = y + sy * k;
            if (!in(qx, qy)) {
                return;
            }
            const Column c = col(qx, qy);
            if (c.solid > c.ground && c.solid > a.z - 0.2f) {
                // Something to land on the side of.
                for (int dir = 0; dir < 4; ++dir) {
                    if (kWallDx[dir] * sx + kWallDy[dir] * sy <= 0 || !in(qx - kWallDx[dir], qy - kWallDy[dir])) {
                        continue;
                    }
                    const Column& before = col(qx - kWallDx[dir], qy - kWallDy[dir]);
                    const bool top = before.top > before.ground;
                    const int to = node(qx - kWallDx[dir], qy - kWallDy[dir], (top && !before.inside ? 6 : top ? 6 : 2) + dir);
                    if (to != from) {
                        leapTo(from, a, to, out);
                    }
                }
                return;
            }
            if (c.top > c.ground) {
                if (c.top <= a.z + 1.2f && k > 1 && a.z - c.top < 5.0f) {
                    leapTo(from, a, node(qx, qy, 1), out);
                }
                if (c.top > a.z + 1.2f) {
                    return;  // under a roof
                }
                continue;
            }
            if (c.trunk) {
                leapTo(from, a, node(qx, qy, 10), out);
            }
            if (!down && k >= 2 && c.floor && a.z - c.ground < 9.0f) {
                down = true;
                leapTo(from, a, node(qx, qy, 0), out);
            }
        }
    }

    void steps(int n, std::vector<Step>& out) {
        out.clear();
        const int x = nodeX(n);
        const int y = nodeY(n);
        const int kind = kindOf(n);
        const Column c = col(x, y);
        WallPoint here;
        if (!place(n, here)) {
            return;
        }
        if (kind == 0 || kind == 1) {
            const bool top = kind == 1;
            const float z = top ? c.top : c.ground;
            const float worth = top ? spec.liking : 1.0f;
            for (int sy = -1; sy <= 1; ++sy) {
                for (int sx = -1; sx <= 1; ++sx) {
                    if ((sx == 0 && sy == 0) || !in(x + sx, y + sy)) {
                        continue;
                    }
                    const auto level = [&](int qx, int qy) {
                        const Column& q = col(qx, qy);
                        return top ? q.top > q.ground && std::fabs(q.top - z) < 1.2f : q.floor && std::fabs(q.ground - z) < 1.2f;
                    };
                    if (level(x + sx, y + sy) && (sx == 0 || sy == 0 || (level(x + sx, y) && level(x, y + sy)))) {
                        const Column& q = col(x + sx, y + sy);
                        const float trunk = !top && q.trunk ? 1.5f : 0.0f;
                        out.push_back(Step{node(x + sx, y + sy, kind), (sx != 0 && sy != 0 ? 1.414f : 1.0f) * worth + trunk, false});
                    }
                }
            }
            for (int dir = 0; dir < 4; ++dir) {
                float lo = 0.0f;
                float hi = 0.0f;
                if (face(x, y, top, dir, lo, hi)) {
                    out.push_back(Step{node(x, y, (top ? 6 : 2) + dir), (0.5f + spec.ride) * spec.liking, false});
                }
                // Over its edge and down the face under it.
                const int ax = x + kWallDx[dir];
                const int ay = y + kWallDy[dir];
                if (top && in(ax, ay) && c.solid > c.ground && c.top - c.solid < 1.6f) {
                    const Column& a = col(ax, ay);
                    const bool roofed = a.top > a.ground;
                    const int back = dir ^ 1;
                    if (face(ax, ay, roofed, back, lo, hi) && hi >= c.solid - 0.1f && hi - lo <= spec.climb + 2.0f) {
                        out.push_back(Step{node(ax, ay, (roofed ? 6 : 2) + back), 0.5f + (hi - lo) * 0.5f * spec.liking, false});
                    }
                }
            }
            if (!top && c.trunk) {
                out.push_back(Step{node(x, y, 10), (0.6f + spec.ride) * spec.liking, false});
            }
            if (top) {
                for (int sy = -1; sy <= 1; ++sy) {
                    for (int sx = -1; sx <= 1; ++sx) {
                        if ((sx == 0 && sy == 0) || !in(x + sx, y + sy)) {
                            continue;
                        }
                        const Column& q = col(x + sx, y + sy);
                        if (q.top < z - 1.2f || q.top <= q.ground) {  // only off an edge
                            leapsAlong(n, here, sx, sy, out);
                        }
                    }
                }
            }
            return;
        }
        if (kind == 10) {
            if (c.floor) {
                out.push_back(Step{node(x, y, 0), 0.6f + spec.ride, false});
            }
            const int reach = static_cast<int>(std::ceil(spec.leap));
            for (int qy = y - reach; qy <= y + reach; ++qy) {
                for (int qx = x - reach; qx <= x + reach; ++qx) {
                    if ((qx != x || qy != y) && in(qx, qy) && col(qx, qy).trunk) {
                        leapTo(n, here, node(qx, qy, 10), out);
                    }
                }
            }
            for (int sy = -1; sy <= 1; ++sy) {
                for (int sx = -1; sx <= 1; ++sx) {
                    if (sx != 0 || sy != 0) {
                        leapsAlong(n, here, sx, sy, out);
                    }
                }
            }
            return;
        }
        const bool top = kind >= 6;
        const int base = top ? 6 : 2;
        const int dir = (kind - 2) % 4;
        const int dx = kWallDx[dir];
        const int dy = kWallDy[dir];
        float lo = 0.0f;
        float hi = 0.0f;
        (void)face(x, y, top, dir, lo, hi);
        // Down off it, and over the top of it.
        if (top || c.floor) {
            out.push_back(Step{node(x, y, top ? 1 : 0), 0.5f + (here.z - lo) * 0.8f, false});
        }
        const Column b = col(x + dx, y + dy);
        if (hi >= b.solid - 0.1f && b.top - b.solid < 1.6f && hi - here.z <= spec.climb) {
            out.push_back(Step{node(x + dx, y + dy, 1), 0.4f + (hi - here.z) * 0.8f * spec.liking, false});
        }
        for (int other = 0; other < 4; ++other) {
            if (other / 2 == dir / 2) {
                continue;
            }
            const int tx = kWallDx[other];
            const int ty = kWallDy[other];
            float lo2 = 0.0f;
            float hi2 = 0.0f;
            // Into an inner corner, on along the same wall, or round an outer corner.
            if (face(x, y, top, other, lo2, hi2)) {
                out.push_back(Step{node(x, y, base + other), 0.8f * spec.liking, false});
                continue;
            }
            if (!in(x + tx, y + ty)) {
                continue;
            }
            const Column next = col(x + tx, y + ty);
            const bool nextTop = next.top > next.ground;
            const int nextBase = nextTop ? 6 : 2;
            if ((nextTop && (next.inside != c.inside && !top)) || (nextTop ? next.top : next.ground) > here.z - 0.4f) {
                continue;
            }
            if (face(x + tx, y + ty, nextTop, dir, lo2, hi2)) {
                if (std::min(hi, hi2) - std::max(lo, lo2) > 0.8f) {
                    out.push_back(Step{node(x + tx, y + ty, nextBase + dir), spec.liking, false});
                }
                continue;
            }
            const int ox = x + tx + dx;
            const int oy = y + ty + dy;
            if (!in(ox, oy)) {
                continue;
            }
            const Column round = col(ox, oy);
            const bool roundTop = round.top > round.ground;
            if (roundTop && round.inside) {
                continue;
            }
            const int back = other ^ 1;
            if (face(ox, oy, roundTop, back, lo2, hi2) && std::min(hi, hi2) - std::max(lo, lo2) > 0.8f) {
                out.push_back(Step{node(ox, oy, (roundTop ? 6 : 2) + back), 1.1f * spec.liking, false});
            }
        }
        // Off it, straight out and to either side.
        leapsAlong(n, here, -dx, -dy, out);
        if (dx != 0) {
            leapsAlong(n, here, -dx, 1, out);
            leapsAlong(n, here, -dx, -1, out);
        } else {
            leapsAlong(n, here, 1, -dy, out);
            leapsAlong(n, here, -1, -dy, out);
        }
    }

    // The nearest place to where something is.
    int nearest(const WallPoint& at) {
        const int x = std::clamp(static_cast<int>(std::floor(at.x + at.nx * 0.1f)), x0, x0 + std::max(0, w - 1));
        const int y = std::clamp(static_cast<int>(std::floor(at.y + at.ny * 0.1f)), y0, y0 + std::max(0, h - 1));
        int best = -1;
        float least = 1.0e9f;
        for (int qy = y - 1; qy <= y + 1; ++qy) {
            for (int qx = x - 1; qx <= x + 1; ++qx) {
                if (!in(qx, qy)) {
                    continue;
                }
                for (int kind = 0; kind < kWallNodes; ++kind) {
                    WallPoint p;
                    const int n = node(qx, qy, kind);
                    if (!place(n, p)) {
                        continue;
                    }
                    p = seen(n, p, at.x, at.y);
                    const float turned = 1.0f - (p.nx * at.nx + p.ny * at.ny + p.nz * at.nz);
                    const float d = wallLen(p.x - at.x, p.y - at.y, 0.6f * (p.z - at.z)) + 1.6f * turned;
                    if (d < least) {
                        least = d;
                        best = n;
                    }
                }
            }
        }
        return best;
    }
};

bool WallRunSystem::plan(Entity pawn, Aim aim, Entity prey, float goalX, float goalY) {
    entt::registry& reg = things_.registry();
    const WallRunSpec* spec = specOf(pawn);
    if (spec == nullptr || !reg.all_of<Position>(pawn)) {
        return false;
    }
    const Position pos = reg.get<Position>(pawn);
    if (pos.level != 0) {
        return false;
    }
    const WallRunner* was = reg.try_get<WallRunner>(pawn);
    const bool under = was != nullptr && was->move == WallMove::Run;  // on its way already: the new way goes on from a little ahead
    WallPoint start;
    std::vector<WallPoint> way;
    if (under) {
        start = was->at;
        float left = 0.5f;
        for (size_t i = static_cast<size_t>(was->next); i < was->way.size() && left > 0.0f && !was->way[i].leap; ++i) {
            left -= wallDist(start, was->way[i]);
            start = was->way[i];
            way.push_back(start);
        }
    } else {
        start.x = pos.x;
        start.y = pos.y;
        start.z = map_.heightAt(pos.x, pos.y);
    }
    Search s(*this, *spec, start.x, start.y, aim == Aim::Perch || aim == Aim::Down ? start.x : goalX, aim == Aim::Perch || aim == Aim::Down ? start.y : goalY);
    if (s.w < 3 || s.h < 3) {
        return false;
    }
    const int first = s.nearest(start);
    if (first < 0) {
        return false;
    }
    // Where a goal lies outside what is looked at, the nearest cell of it to the goal does.
    const float gx = std::clamp(goalX, static_cast<float>(s.x0) + 1.0f, static_cast<float>(s.x0 + s.w) - 1.0f);
    const float gy = std::clamp(goalY, static_cast<float>(s.y0) + 1.0f, static_cast<float>(s.y0 + s.h) - 1.0f);
    const bool whole = std::fabs(gx - goalX) + std::fabs(gy - goalY) < 0.01f;
    const bool strikes = (aim == Aim::Prey || aim == Aim::Perch) && whole;
    WallPoint prize;
    prize.x = goalX;
    prize.y = goalY;
    prize.z = map_.heightAt(goalX, goalY) + 0.3f;

    const size_t count = static_cast<size_t>(s.w) * static_cast<size_t>(s.h) * static_cast<size_t>(kWallNodes) + 1;
    const int last = static_cast<int>(count) - 1;  // the leap at the prey itself
    std::vector<float> cost(count, 1.0e9f);
    std::vector<int> from(count, -1);
    std::vector<uint8_t> flew(count, 0);
    std::vector<uint8_t> done(count, 0);
    const auto guess = [&](int n) {
        if (aim == Aim::Perch || aim == Aim::Down || n == last) {
            return 0.0f;
        }
        const float d = wallLen(static_cast<float>(s.nodeX(n)) + 0.5f - gx, static_cast<float>(s.nodeY(n)) + 0.5f - gy);
        return std::max(0.0f, d - (strikes ? spec->strikeMax : 0.0f)) * std::min(1.0f, spec->liking) * 0.7f;
    };
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
    cost[static_cast<size_t>(first)] = 0.0f;
    open.emplace(guess(first), first);
    std::vector<Search::Step> next;
    int goal = -1;
    const int pops = aim == Aim::Perch ? kWallPops / 3 : kWallPops;
    const float perchLeast = 4.0f * spec->liking;
    for (int popped = 0; !open.empty() && popped < pops; ++popped) {
        const int n = open.top().second;
        open.pop();
        if (done[static_cast<size_t>(n)] != 0) {
            continue;
        }
        done[static_cast<size_t>(n)] = 1;
        const float so = cost[static_cast<size_t>(n)];
        if (n == last) {
            goal = n;
            break;
        }
        const int kind = Search::kindOf(n);
        const float away = wallLen(static_cast<float>(s.nodeX(n)) + 0.5f - gx, static_cast<float>(s.nodeY(n)) + 0.5f - gy);
        if (kind == 0 && aim != Aim::Perch && (aim == Aim::Down ? n != first || !under : away < 1.0f)) {
            goal = n;
            break;
        }
        const auto offer = [&](int to, float c, bool leap) {
            const size_t t = static_cast<size_t>(to);
            if (done[t] == 0 && c < cost[t] - 1.0e-5f) {
                cost[t] = c;
                from[t] = n;
                flew[t] = leap ? 1 : 0;
                open.emplace(c + guess(to), to);
            }
        };
        if (strikes && kind != 0 && (aim != Aim::Perch || so >= perchLeast)) {
            WallPoint p;
            if (s.place(n, p)) {
                p = s.seen(n, p, prize.x, prize.y);
                const float d = wallLen(p.x - prize.x, p.y - prize.y);
                const float outward = (prize.x - p.x) * p.nx + (prize.y - p.y) * p.ny;
                if (d >= spec->strikeMin && d <= spec->strikeMax && (p.nz > 0.5f || outward > 0.35f * d) && clear(p, prize, *spec)) {
                    offer(last, so + 0.3f + d * 0.6f * spec->liking, true);
                }
            }
        }
        s.steps(n, next);
        for (const Search::Step& step : next) {
            offer(step.node, so + step.cost, step.leap);
        }
    }
    if (goal < 0) {
        return false;
    }
    std::vector<int> nodes;
    for (int n = goal; n >= 0; n = from[static_cast<size_t>(n)]) {
        nodes.push_back(n);
    }
    std::reverse(nodes.begin(), nodes.end());
    const bool strikesNow = goal == last;
    if (strikesNow) {
        nodes.pop_back();
    }
    // Over the ground the whole way: that is what its feet and the pathfinder are for.
    if (!under && std::all_of(nodes.begin(), nodes.end(), [](int n) { return Search::kindOf(n) == 0; })) {
        return false;
    }

    // From places to a line over them: corners first, each stretch with its own up.
    struct Raw {
        WallPoint p;  // its normal is that of the stretch that ends here
    };
    std::vector<Raw> raw;
    raw.push_back(Raw{start});
    const auto add = [&](WallPoint p, const WallPoint& up, bool leap) {
        p.nx = up.nx;
        p.ny = up.ny;
        p.nz = up.nz;
        p.leap = leap;
        if (leap || wallDist(raw.back().p, p) > 0.02f) {
            raw.push_back(Raw{p});
        }
    };
    for (size_t i = 0; i < nodes.size(); ++i) {
        const int n = nodes[i];
        WallPoint p;
        if (!s.place(n, p)) {
            return false;
        }
        const int kind = Search::kindOf(n);
        const int before = i > 0 ? nodes[i - 1] : -1;
        const bool leap = i > 0 && flew[static_cast<size_t>(n)] != 0;
        const WallPoint prev = raw.back().p;
        const Column c = s.col(s.nodeX(n), s.nodeY(n));
        if (kind == 10) {
            // Onto a trunk on the side it comes from, round it, and off on the side it goes to.
            WallPoint on = s.seen(n, p, prev.x, prev.y);
            if (!leap) {
                WallPoint foot = on;
                foot.z = c.ground;
                add(foot, prev, false);
            }
            add(on, on, leap);
            WallPoint to = strikesNow ? prize : on;
            if (i + 1 < nodes.size()) {
                (void)s.place(nodes[i + 1], to);
            }
            const WallPoint off = s.seen(n, p, to.x, to.y);
            // By the shorter way round; straight through to the other side, by its left.
            const float same = on.nx * off.nx + on.ny * off.ny;
            const float side = on.nx * off.ny - on.ny * off.nx >= 0.0f ? 1.0f : -1.0f;
            const float hx = same > 0.3f ? on.nx + off.nx : -on.ny * side + 0.5f * (on.nx + off.nx);
            const float hy = same > 0.3f ? on.ny + off.ny : on.nx * side + 0.5f * (on.ny + off.ny);
            const int bits = same > 0.99f ? 1 : same > 0.3f ? 4 : 10;
            const float rise = std::min(0.7f, std::max(0.0f, c.ground + c.th - 0.5f - on.z));
            const float hn = std::max(1.0e-3f, wallLen(hx, hy));
            for (int k = 1; k <= bits; ++k) {
                const float t = static_cast<float>(k) / static_cast<float>(bits);
                const float u = t < 0.5f ? 2.0f * t : 2.0f * t - 1.0f;
                WallPoint q = on;
                q.nx = t < 0.5f ? on.nx + (hx / hn - on.nx) * u : hx / hn + (off.nx - hx / hn) * u;
                q.ny = t < 0.5f ? on.ny + (hy / hn - on.ny) * u : hy / hn + (off.ny - hy / hn) * u;
                q.nz = 0.0f;
                wallUnit(q.nx, q.ny, q.nz);
                q.x = c.tx + q.nx * (c.tr + kWallOff);
                q.y = c.ty + q.ny * (c.tr + kWallOff);
                q.z = on.z + rise * t;
                add(q, q, false);
            }
            if (i + 1 < nodes.size() && flew[static_cast<size_t>(nodes[i + 1])] == 0) {
                WallPoint foot = raw.back().p;
                foot.z = c.ground;
                add(foot, raw.back().p, false);
            }
            continue;
        }
        if (before < 0) {
            add(p, wallSame(start, p) ? p : start, false);
            continue;
        }
        if (leap || Search::kindOf(before) == 10) {
            add(p, p, leap);
            continue;
        }
        const bool flat = kind < 2;
        WallPoint q;
        (void)s.place(before, q);
        const bool wasFlat = Search::kindOf(before) < 2;
        if (flat != wasFlat) {
            // The foot or the edge of a wall.
            const WallPoint& wall = flat ? q : p;
            WallPoint corner = wall;
            corner.z = flat ? p.z : q.z;
            add(corner, q, false);
        } else if (!flat && !wallSame(p, q)) {
            WallPoint corner = p;
            if (std::fabs(p.nx) > 0.5f) {
                corner.y = q.y;
            } else {
                corner.x = q.x;
            }
            corner.z = 0.5f * (p.z + q.z);
            add(corner, q, false);
        }
        add(p, p, false);
    }

    // The line itself: a point every so often, corners rounded, the rest drawn out smooth.
    std::vector<uint8_t> fixed(way.size(), 1);
    const auto put = [&](const WallPoint& p, bool keep) {
        way.push_back(p);
        fixed.push_back(keep ? 1 : 0);
    };
    WallPoint at = raw.front().p;
    if (raw.size() > 1) {
        at.nx = raw[1].p.nx;
        at.ny = raw[1].p.ny;
        at.nz = raw[1].p.nz;
    }
    for (size_t i = 1; i < raw.size(); ++i) {
        const WallPoint end = raw[i].p;
        if (end.leap) {
            WallPoint land = end;
            put(land, true);
            at = land;
            continue;
        }
        const float d = wallDist(at, end);
        const bool corner = i + 1 < raw.size() && !raw[i + 1].p.leap && !wallSame(end, raw[i + 1].p);
        float cut = 0.0f;
        if (corner) {
            cut = std::min({kWallTurn, 0.5f * d, 0.5f * wallDist(end, raw[i + 1].p)});
        }
        const int bits = std::max(1, static_cast<int>(std::round((d - cut) / kWallEvery)));
        for (int k = 1; k <= bits; ++k) {
            WallPoint p = wallBetween(at, end, (d > 1.0e-4f ? (d - cut) / d : 1.0f) * static_cast<float>(k) / static_cast<float>(bits));
            p.nx = end.nx;
            p.ny = end.ny;
            p.nz = end.nz;
            put(p, k == bits && (corner || i + 1 == raw.size() || raw[i + 1].p.leap));
        }
        if (!corner) {
            at = end;
            continue;
        }
        const WallPoint a = way.back();
        const WallPoint& after = raw[i + 1].p;
        const float d2 = std::max(1.0e-4f, wallDist(end, after));
        WallPoint b = wallBetween(end, after, cut / d2);
        b.nx = after.nx;
        b.ny = after.ny;
        b.nz = after.nz;
        // Round an outer corner the line swings wide of it, into an inner one it cuts across.
        const float inX = end.x - a.x;
        const float inY = end.y - a.y;
        const float inZ = end.z - a.z;
        WallPoint mid = end;
        if (inX * after.nx + inY * after.ny + inZ * after.nz > 0.0f) {
            float bx = end.nx + after.nx;
            float by = end.ny + after.ny;
            float bz = end.nz + after.nz;
            wallUnit(bx, by, bz);
            const float wide = 0.71f * cut + 0.08f;
            mid.x += bx * wide;
            mid.y += by * wide;
            mid.z += bz * wide;
        }
        for (int k = 1; k <= 6; ++k) {
            const float t = static_cast<float>(k) / 6.0f;
            const float u = 1.0f - t;
            WallPoint p = wallBetween(a, b, t);
            p.x = u * u * a.x + 2.0f * u * t * mid.x + t * t * b.x;
            p.y = u * u * a.y + 2.0f * u * t * mid.y + t * t * b.y;
            p.z = u * u * a.z + 2.0f * u * t * mid.z + t * t * b.z;
            put(p, true);
        }
        at = b;
    }
    for (int round = 0; round < 6; ++round) {
        const std::vector<WallPoint> old = way;
        for (size_t i = 1; i + 1 < way.size(); ++i) {
            if (fixed[i] == 0 && !old[i].leap && !old[i + 1].leap && wallSame(old[i - 1], old[i + 1])) {
                way[i].x = 0.25f * old[i - 1].x + 0.5f * old[i].x + 0.25f * old[i + 1].x;
                way[i].y = 0.25f * old[i - 1].y + 0.5f * old[i].y + 0.25f * old[i + 1].y;
                way[i].z = 0.25f * old[i - 1].z + 0.5f * old[i].z + 0.25f * old[i + 1].z;
            }
        }
    }
    // Feet on the ground lie on the ground, whatever its shape between two cells.
    for (size_t i = 0; i < way.size(); ++i) {
        if (fixed[i] == 0 && way[i].nz > 0.99f) {
            const Column c = column(static_cast<int>(std::floor(way[i].x)), static_cast<int>(std::floor(way[i].y)));
            if (std::fabs(way[i].z - c.ground) < 1.0f && c.solid <= c.ground) {
                way[i].z = map_.heightAt(way[i].x, way[i].y);
            }
        }
    }
    if (way.empty()) {
        return false;
    }
    // Its body starts to turn before a corner and is done after it, however short the leg between two of them.
    for (int round = 0; round < 10; ++round) {
        WallPoint before = start;
        for (size_t i = 0; i + 1 < way.size(); ++i) {
            const WallPoint own = way[i];
            const WallPoint& after = way[i + 1];
            if (!own.leap && !after.leap) {
                WallPoint& p = way[i];
                p.nx = 0.25f * before.nx + 0.5f * own.nx + 0.25f * after.nx;
                p.ny = 0.25f * before.ny + 0.5f * own.ny + 0.25f * after.ny;
                p.nz = 0.25f * before.nz + 0.5f * own.nz + 0.25f * after.nz;
                if (wallLen(p.nx, p.ny, p.nz) < 1.0e-3f) {
                    p = own;
                }
                wallUnit(p.nx, p.ny, p.nz);
            }
            before = own;
        }
    }

    WallRunner& w = reg.get_or_emplace<WallRunner>(pawn);
    if (!under) {
        w.at = start;
        w.step = 0;
        w.move = WallMove::Run;
        if (const Posture* posture = reg.try_get<Posture>(pawn)) {
            w.fx = posture->facingX;
            w.fy = posture->facingY;
            w.fz = 0.0f;
        }
        ++runs_;
        if (Mover* mover = reg.try_get<Mover>(pawn)) {
            mover->path.clear();
            mover->next = 0;
            mover->vx = mover->vy = 0.0f;
        }
        combat_.setStance(pawn, Stance::Standing);
    }
    w.way = std::move(way);
    w.next = 0;
    w.strikes = strikesNow;
    w.prey = strikesNow ? prey : kNoEntity;
    w.aimX = goalX;
    w.aimY = goalY;
    w.thinkAt = now() + 12;
    return true;
}

bool WallRunSystem::chase(Entity pawn, Entity prey) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(prey) || !reg.all_of<Position>(prey) || reg.get<Position>(prey).level != 0) {
        return false;
    }
    const Position& at = reg.get<Position>(prey);
    const WallRunner* w = reg.try_get<WallRunner>(pawn);
    if (w != nullptr && (w->move == WallMove::Leap || now() < w->thinkAt)) {
        return w->move != WallMove::Ground;
    }
    if (w != nullptr && w->move == WallMove::Run && w->strikes && w->prey == prey && wallLen(w->aimX - at.x, w->aimY - at.y) < 1.2f) {
        return true;
    }
    if (w != nullptr && w->move == WallMove::Ground && specOf(pawn) != nullptr) {
        reg.get<WallRunner>(pawn).thinkAt = now() + 15;
    }
    return plan(pawn, Aim::Prey, prey, at.x, at.y);
}

bool WallRunSystem::go(Entity pawn, float x, float y) {
    const WallRunner* w = of(pawn);
    if (w != nullptr && (w->move == WallMove::Leap || now() < w->thinkAt)) {
        return w->move != WallMove::Ground;
    }
    if (w != nullptr && w->move == WallMove::Run && !w->strikes && wallLen(w->aimX - x, w->aimY - y) < 2.0f) {
        return true;
    }
    if (w != nullptr && w->move == WallMove::Ground) {
        things_.registry().get<WallRunner>(pawn).thinkAt = now() + 30;
    }
    return plan(pawn, Aim::Place, kNoEntity, x, y);
}

bool WallRunSystem::perch(Entity pawn, Entity prey) {
    entt::registry& reg = things_.registry();
    if (running(pawn) || !reg.valid(prey) || !reg.all_of<Position>(prey) || reg.get<Position>(prey).level != 0) {
        return false;
    }
    const Position& at = reg.get<Position>(prey);
    return plan(pawn, Aim::Perch, prey, at.x, at.y);
}

bool WallRunSystem::comeDown(Entity pawn) {
    const WallRunner* w = of(pawn);
    if (w == nullptr || w->move != WallMove::Run) {
        return false;
    }
    return plan(pawn, Aim::Down, kNoEntity, w->at.x, w->at.y);
}

// ---- On its way -----------------------------------------------------------------------------------------------------

void WallRunSystem::put(Entity pawn, WallRunner& w, const WallPoint& p) {
    entt::registry& reg = things_.registry();
    w.vx = (p.x - w.at.x) * kWallSteps;
    w.vy = (p.y - w.at.y) * kWallSteps;
    w.vz = (p.z - w.at.z) * kWallSteps;
    w.at = p;
    w.lift = std::max(0.0f, p.z - map_.heightAt(p.x, p.y));
    Position& pos = reg.get<Position>(pawn);
    pos.x = p.x;
    pos.y = p.y;
    pos.level = 0;
    if (Posture* posture = reg.try_get<Posture>(pawn)) {
        const float n = wallLen(w.fx, w.fy);
        if (n > 0.2f) {
            posture->facingX = w.fx / n;
            posture->facingY = w.fy / n;
        }
    }
}

void WallRunSystem::setOffLeap(Entity pawn, WallRunner& w, const WallRunSpec& spec) {
    w.from = w.at;
    w.to = w.way[static_cast<size_t>(w.next)];
    w.leapSteps = wallLeapSteps(wallDist(w.from, w.to), spec.leapSpeed);
    w.move = WallMove::Leap;
    w.step = 0;
    ++w.leaps;
    ++leaps_;
    (void)pawn;
}

void WallRunSystem::advance(Entity pawn, WallRunner& w, const WallRunSpec& spec, Rng& rng) {
    entt::registry& reg = things_.registry();
    float left = spec.speed * kWallDt;
    WallPoint p = w.at;
    while (left > 0.0f && static_cast<size_t>(w.next) < w.way.size()) {
        const WallPoint& to = w.way[static_cast<size_t>(w.next)];
        if (to.leap) {
            break;
        }
        const float d = wallDist(p, to);
        if (d <= left) {
            left -= d;
            p = to;
            ++w.next;
        } else {
            p = wallBetween(p, to, left / d);
            left = 0.0f;
        }
    }
    // No body goes over in one step, however sharp the corner.
    const float with = w.at.nx * p.nx + w.at.ny * p.ny + w.at.nz * p.nz;
    if (with < kWallTurnStep) {
        const WallPoint own = p;
        float lo = 0.0f;
        float hi = 1.0f;
        for (int k = 0; k < 8; ++k) {
            const float t = 0.5f * (lo + hi);
            p.nx = w.at.nx + (own.nx - w.at.nx) * t;
            p.ny = w.at.ny + (own.ny - w.at.ny) * t;
            p.nz = w.at.nz + (own.nz - w.at.nz) * t + (with < -0.95f ? 0.2f * t : 0.0f);
            wallUnit(p.nx, p.ny, p.nz);
            (w.at.nx * p.nx + w.at.ny * p.ny + w.at.nz * p.nz < kWallTurnStep ? hi : lo) = t;
        }
    }
    // Its nose follows the way a little ahead of it.
    float ahead = kWallNose;
    WallPoint look = p;
    for (size_t i = static_cast<size_t>(w.next); i < w.way.size() && ahead > 0.0f; ++i) {
        const float d = wallDist(look, w.way[i]);
        look = d <= ahead ? w.way[i] : wallBetween(look, w.way[i], ahead / d);
        ahead -= d;
    }
    float fx = look.x - p.x;
    float fy = look.y - p.y;
    float fz = look.z - p.z;
    if (wallLen(fx, fy, fz) > 0.05f) {
        wallUnit(fx, fy, fz);
        w.fx += (fx - w.fx) * 0.45f;
        w.fy += (fy - w.fy) * 0.45f;
        w.fz += (fz - w.fz) * 0.45f;
        if (wallLen(w.fx, w.fy, w.fz) < 0.1f) {  // straight back the way it came
            w.fx = fx;
            w.fy = fy;
            w.fz = fz;
        }
    }
    const float up = w.fx * p.nx + w.fy * p.ny + w.fz * p.nz;
    float ox = w.fx - up * p.nx;
    float oy = w.fy - up * p.ny;
    float oz = w.fz - up * p.nz;
    if (wallLen(ox, oy, oz) > 0.05f) {
        wallUnit(ox, oy, oz);
        w.fx = ox;
        w.fy = oy;
        w.fz = oz;
    }
    put(pawn, w, p);
    if (static_cast<size_t>(w.next) < w.way.size()) {
        if (w.way[static_cast<size_t>(w.next)].leap && left > 0.0f) {
            setOffLeap(pawn, w, spec);
        }
        return;
    }
    if (w.strikes) {
        // At its prey, where that will be when it lands.
        w.strikes = false;
        if (reg.valid(w.prey) && things_.spawned(w.prey) && reg.all_of<Position>(w.prey) && reg.get<Position>(w.prey).level == 0) {
            const Position at = reg.get<Position>(w.prey);
            const Mover* mover = reg.try_get<Mover>(w.prey);
            const float d = wallLen(at.x - w.at.x, at.y - w.at.y, 0.0f);
            const float steps = static_cast<float>(wallLeapSteps(d, spec.leapSpeed));
            WallPoint to;
            to.x = at.x + (mover != nullptr ? mover->vx * steps * 0.8f : 0.0f);
            to.y = at.y + (mover != nullptr ? mover->vy * steps * 0.8f : 0.0f);
            const float far = wallLen(to.x - w.at.x, to.y - w.at.y);
            if (far > 0.9f) {  // it comes down with its forefeet on them, not through them
                to.x -= (to.x - w.at.x) / far * 0.55f;
                to.y -= (to.y - w.at.y) / far * 0.55f;
            }
            to.z = map_.heightAt(to.x, to.y);
            const CellPos cell{static_cast<int>(std::floor(to.x)), static_cast<int>(std::floor(to.y)), 0};
            WallPoint aim = to;
            aim.z += 0.3f;
            if (far <= spec.strikeMax + 1.5f && map_.inBounds(cell) && map_.walkable(cell) && clear(w.at, aim, spec)) {
                to.leap = true;
                w.way.push_back(to);
                w.strikes = true;
                setOffLeap(pawn, w, spec);
                return;
            }
        }
        w.prey = kNoEntity;
    }
    const Column c = column(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)));
    if (p.nz > 0.7f && std::fabs(p.z - c.ground) < 0.5f && c.floor) {
        touchDown(pawn, w);
    } else if (w.step > 2 && now() >= w.thinkAt && !comeDown(pawn)) {
        fall(pawn, w);
    }
    (void)rng;
}

void WallRunSystem::airStep(Entity pawn, WallRunner& w, const WallRunSpec& spec, Rng& rng) {
    const int done = std::min(w.step, w.leapSteps);
    const float t = static_cast<float>(done) / static_cast<float>(std::max(1, w.leapSteps));
    // Its feet come round in the middle of the leap, over the top when the two places face each other.
    const float turn = t * t * (3.0f - 2.0f * t);
    WallPoint p = wallBetween(w.from, w.to, turn, 3.6f * t * (1.0f - t) * (w.strikes ? 0.4f : 1.0f));
    p.x = w.from.x + (w.to.x - w.from.x) * t;
    p.y = w.from.y + (w.to.y - w.from.y) * t;
    p.z = w.from.z + (w.to.z - w.from.z) * t + wallArc(done, w.leapSteps);
    float fx = w.to.x - w.from.x;
    float fy = w.to.y - w.from.y;
    float fz = (w.to.z - w.from.z) * 0.5f;
    const float up = fx * p.nx + fy * p.ny + fz * p.nz;
    fx -= up * p.nx;
    fy -= up * p.ny;
    fz -= up * p.nz;
    if (wallLen(fx, fy, fz) > 0.2f) {
        wallUnit(fx, fy, fz);
        w.fx += (fx - w.fx) * 0.3f;
        w.fy += (fy - w.fy) * 0.3f;
        w.fz += (fz - w.fz) * 0.3f;
    }
    const float along = w.fx * p.nx + w.fy * p.ny + w.fz * p.nz;  // straight at a wall there is nothing ahead, only this to keep
    w.fx -= along * p.nx;
    w.fy -= along * p.ny;
    w.fz -= along * p.nz;
    if (wallLen(w.fx, w.fy, w.fz) < 0.1f) {
        w.fx = fx;
        w.fy = fy;
        w.fz = fz;
        if (wallLen(fx, fy, fz) < 0.1f) {  // head on: it lands with its nose up
            w.fx = -p.nz * p.nx;
            w.fy = -p.nz * p.ny;
            w.fz = 1.0f - p.nz * p.nz;
        }
    }
    wallUnit(w.fx, w.fy, w.fz);
    put(pawn, w, p);
    if (done < w.leapSteps) {
        return;
    }
    if (w.strikes) {
        strike(pawn, w, spec, rng);
        return;
    }
    w.move = WallMove::Run;
    w.step = 0;
    ++w.next;
}

void WallRunSystem::touchDown(Entity pawn, WallRunner& w) {
    w.move = WallMove::Ground;
    w.step = 0;
    w.way.clear();
    w.next = 0;
    w.strikes = false;
    w.lift = 0.0f;
    w.vx = w.vy = w.vz = 0.0f;
    w.at.nx = w.at.ny = 0.0f;
    w.at.nz = 1.0f;
    if (Mover* mover = things_.registry().try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = mover->vy = 0.0f;
    }
}

void WallRunSystem::strike(Entity pawn, WallRunner& w, const WallRunSpec& spec, Rng& rng) {
    entt::registry& reg = things_.registry();
    const Entity prey = w.prey;
    touchDown(pawn, w);
    w.landedAt = now();
    w.prey = kNoEntity;
    w.perchAt = now() + spec.staySteps + static_cast<int>(rng.below(static_cast<uint32_t>(std::max(1, spec.staySteps / 2))));
    if (!reg.valid(prey) || !things_.spawned(prey) || !reg.all_of<Position, Health>(prey) || reg.get<Position>(prey).level != 0 || reg.get<Health>(prey).dead) {
        return;
    }
    const Position at = reg.get<Position>(prey);
    Event e;
    e.type = EventType::MeleeHit;
    e.thing = pawn;
    e.def = reg.get<Thing>(pawn).def;
    e.target = prey;
    e.hit = ProjectileHitKind::Pawn;
    e.x = at.x;
    e.y = at.y;
    e.z = w.at.z + 0.7f;
    e.cell = cellOf(at);
    e.message = "hit";
    if (wallLen(at.x - w.at.x, at.y - w.at.y) > kWallHit || combat_.rollLocked(prey) || !spec.damage.valid()) {
        return;  // out of the way in time
    }
    ++strikes_;
    const HitFrom way{true, w.from.x, w.from.y, true};
    int part = combat_.hitboxPart(prey, kWallParts[rng.below(4)]);
    if (part >= 0 && !health_.hasPart(prey, part)) {
        part = combat_.hitboxPart(prey, "torso");
    }
    combat_.noteHurt(prey, pawn);
    if (part < 0) {
        e.amount = spec.power;
        if (events_ != nullptr) {
            events_->push_back(std::move(e));
        }
        health_.applyDamage(prey, spec.damage, spec.power, -1, rng);
    } else {
        const uint64_t seed = (static_cast<uint64_t>(rng.next()) << 32) ^ rng.next();
        const PawnHitResult result = combat_.hitPawn(prey, part, spec.damage, spec.power, spec.penetration, seed, way);
        e.part = result.part;
        e.amount = result.deflected ? 0.0f : result.amount;
        if (result.deflected) {
            e.hit = ProjectileHitKind::Armor;
            e.message = "deflected";
            e.stopped = spec.power;
        }
        if (events_ != nullptr) {
            events_->push_back(std::move(e));
        }
        if (!result.deflected) {
            health_.applyHit(prey, result.damageType, result.amount, result.part);
        }
        combat_.wearApparel(prey, result);
    }
    if (landed_ && reg.valid(prey) && reg.all_of<Health>(prey) && !reg.get<Health>(prey).dead) {
        landed_(pawn, prey);
    }
}

// Shot off a wall, stunned or killed on it: from here on it is a body in the air like any other.
void WallRunSystem::fall(Entity pawn, WallRunner& w) {
    entt::registry& reg = things_.registry();
    const float up = w.lift + kWallBodyUp;
    const bool high = w.lift > 0.35f;
    // A little off the face, or it would come down inside it.
    const float vx = 0.5f * w.vx + 1.2f * w.at.nx;
    const float vy = 0.5f * w.vy + 1.2f * w.at.ny;
    const float vz = 0.3f * w.vz;
    touchDown(pawn, w);
    if (high && things_.spawned(pawn) && reg.all_of<Position>(pawn) && !health_.gibbed(pawn)) {
        ++falls_;
        thrown_.fling(pawn, vx, vy, vz, up, ThrowCause::Flight, kNoEntity);
    }
}

void WallRunSystem::step(Rng& rng) {
    if (specs_.empty()) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<Entity> all;
    for (const auto [e, w] : reg.view<WallRunner>().each()) {
        if (w.move != WallMove::Ground) {
            all.push_back(e);
        }
    }
    std::sort(all.begin(), all.end());
    for (const Entity e : all) {
        WallRunner& w = reg.get<WallRunner>(e);
        const WallRunSpec* spec = specOf(e);
        if (spec == nullptr || !things_.spawned(e) || health_.incapacitated(e) || reg.any_of<KnockedDown, Stunned, Held, Mount>(e) ||
            thrown_.flying(e)) {
            fall(e, w);
            continue;
        }
        ++w.step;
        if (w.move == WallMove::Leap) {
            airStep(e, w, *spec, rng);
        } else {
            advance(e, w, *spec, rng);
        }
    }
}

void WallRunSystem::hashThing(Entity e, StateHasher& h) const {
    const WallRunner* w = things_.registry().try_get<WallRunner>(e);
    if (w == nullptr) {
        return;
    }
    h.add(static_cast<int>(w->move));
    h.add(w->step);
    h.add(w->at.x);
    h.add(w->at.y);
    h.add(w->at.z);
    h.add(w->fx);
    h.add(w->fy);
    h.add(w->fz);
    h.add(static_cast<int>(w->way.size()));
    h.add(w->next);
    h.add(w->strikes ? 1 : 0);
    h.add(static_cast<uint64_t>(entt::to_integral(w->prey)));
    h.add(w->thinkAt);
    h.add(w->perchAt);
    h.add(w->leaps);
}

}  // namespace colony
