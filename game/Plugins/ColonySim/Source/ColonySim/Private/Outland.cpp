#include "ColonySim/Outland.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace colony {

namespace {

constexpr float kOutlandEdgeReach = 1.0f;   // metres from the edge cell's centre that count as at it
constexpr int kOutlandMaxRepaths = 4;
constexpr uint8_t kOutlandGiveUpSteps = 240; // 8 s at 1x with no way forward: it gives up and stands

// The turns tried, in order, when the straight way is shut (degrees either side, nearest first).
constexpr float kOutlandTurns[] = {0.0f, 25.0f, -25.0f, 50.0f, -50.0f, 80.0f, -80.0f, 115.0f, -115.0f};

constexpr float kOutlandProbeM = 0.5f;  // how far ahead a walker feels
// Metres along a thing's side before it turns back and tries the other way round: each time further, then it gives up.
constexpr float kOutlandFollowM[] = {120.0f, 400.0f, 1200.0f};

}  // namespace

OutlandRules OutlandRules::read(const DefDatabase& defs) {
    OutlandRules r;
    const Def* rules = defs.find("Rules", "OutlandRules");
    if (rules == nullptr) {
        return r;
    }
    r.reachM = std::max(0.0f, static_cast<float>(rules->number("reachM", r.reachM)));
    r.arriveM = std::max(0.3f, static_cast<float>(rules->number("arriveM", r.arriveM)));
    r.hungryAt = static_cast<float>(rules->number("hungryAt", r.hungryAt));
    r.tiredAt = static_cast<float>(rules->number("tiredAt", r.tiredAt));
    return r;
}

OutlandSystem::OutlandSystem(Things& things, Map& map, Pathfinder& pathfinder, HealthSystem& health, const DefDatabase& defs)
    : things_(things), map_(map), pathfinder_(pathfinder), health_(health), rules_(OutlandRules::read(defs)) {}

bool OutlandSystem::offMap(const Map& map, float x, float y) {
    return !(x >= 0.0f && y >= 0.0f && x < static_cast<float>(map.width()) && y < static_cast<float>(map.height()));
}

CellPos OutlandSystem::edgeCellToward(float x, float y, CellPos reach) {
    // The edge cell nearest the point, or the walkable edge cell nearest that along the same edge (then the others).
    const int w = map_.width();
    const int h = map_.height();
    const int cx = std::clamp(static_cast<int>(std::floor(x)), 0, w - 1);
    const int cy = std::clamp(static_cast<int>(std::floor(y)), 0, h - 1);
    // Which edge: the one the point lies past by most (on the map: the nearest edge).
    const float past[4] = {-y, x - static_cast<float>(w), y - static_cast<float>(h), -x};  // north(y<0), east, south, west
    int side = 0;
    if (offMap(map_, x, y)) {
        for (int s = 1; s < 4; ++s) {
            if (past[s] > past[side]) {
                side = s;
            }
        }
    } else {
        const int d[4] = {cy, w - 1 - cx, h - 1 - cy, cx};
        for (int s = 1; s < 4; ++s) {
            if (d[s] < d[side]) {
                side = s;
            }
        }
    }
    for (int k = 0; k < 4; ++k) {
        const int s = (side + k) % 4;
        const int along = (s == 0 || s == 2) ? cx : cy;
        const int length = (s == 0 || s == 2) ? w : h;
        for (int off = 0; off < length; ++off) {
            for (const int sign : {1, -1}) {
                const int a = along + sign * off;
                if (a < 0 || a >= length) {
                    continue;
                }
                const CellPos c = s == 0 ? CellPos{a, 0, 0} : s == 1 ? CellPos{w - 1, a, 0} : s == 2 ? CellPos{a, h - 1, 0} : CellPos{0, a, 0};
                if (map_.walkable(c) && (reach.x < 0 || map_.regions().canReach(reach, c))) {
                    return c;
                }
                if (off == 0) {
                    break;
                }
            }
        }
    }
    return CellPos{-1, -1, 0};
}

bool OutlandSystem::send(Entity pawn, float x, float y) {
    entt::registry& reg = things_.registry();
    if (!reg.all_of<Position, Mover>(pawn) || reg.all_of<Outing>(pawn) || health_.incapacitated(pawn) || (busy_ && busy_(pawn)) ||
        map_.outerLand() == nullptr || !offMap(map_, x, y)) {
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    Outing o;
    o.tx = x;
    o.ty = y;
    o.leg = OutingLeg::Out;
    if (!offMap(map_, pos.x, pos.y)) {
        o.leg = OutingLeg::ToEdge;
        o.edge = edgeCellToward(x, y, cellOf(pos));
        if (o.edge.x < 0) {
            return false;
        }
    }
    Mover& mover = reg.get<Mover>(pawn);
    mover.path.clear();
    mover.next = 0;
    reg.emplace<Outing>(pawn, o);
    return true;
}

bool OutlandSystem::order(Entity pawn, float x, float y, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!std::isfinite(x) || !std::isfinite(y)) {
        error = "that place isn't a number";
        return false;
    }
    if (!reg.valid(pawn) || !reg.all_of<Colonist, Position, Mover>(pawn)) {
        error = "only a colonist can be sent there";
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "that colonist is downed or dead";
        return false;
    }
    if (busy_ && busy_(pawn)) {
        error = "that colonist is busy (controlled, riding or travelling)";
        return false;
    }
    if (map_.outerLand() == nullptr) {
        error = "this map has no land past its edge";
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    const bool out = offMap(map_, pos.x, pos.y);
    if (offMap(map_, x, y)) {
        if (!map_.inOuterReach(x, y)) {
            error = "that is too far past the edge";
            return false;
        }
        if (!swimmerFitsAt(map_, x, y, kPawnRadius, 0)) {
            error = "nobody can stand there";
            return false;
        }
        Outing o;
        o.tx = x;
        o.ty = y;
        if (out) {
            o.leg = OutingLeg::Out;
        } else {
            o.leg = OutingLeg::ToEdge;
            o.edge = edgeCellToward(x, y, cellOf(pos));
            if (o.edge.x < 0) {
                error = "there is no way off the map";
                return false;
            }
        }
        if (const Outing* old = reg.try_get<Outing>(pawn); old != nullptr && old->walk == 1) {
            pathfinder_.cancel(old->path);
        }
        Mover& mover = reg.get<Mover>(pawn);
        mover.path.clear();
        mover.next = 0;
        reg.emplace_or_replace<Outing>(pawn, o);
        return true;
    }
    // Back onto the map.
    const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0};
    if (!map_.walkable(cell)) {
        error = "nobody can stand there";
        return false;
    }
    if (!out && !reg.all_of<Outing>(pawn)) {
        error = "that colonist isn't out past the edge";
        return false;
    }
    Outing o = reg.all_of<Outing>(pawn) ? reg.get<Outing>(pawn) : Outing{};
    if (o.walk == 1) {
        pathfinder_.cancel(o.path);
        o.path = PathTicket{};
    }
    o.walk = 0;
    o.repaths = 0;
    o.byItself = false;
    reg.emplace_or_replace<Outing>(pawn, o);
    startHome(pawn, reg.get<Outing>(pawn), cell);
    return true;
}

void OutlandSystem::startHome(Entity pawn, Outing& o, CellPos cell) {
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(pawn);
    o.cell = cell;
    o.walk = 0;
    o.repaths = 0;
    o.blocked = 0;
    o.follow = 0;
    if (offMap(map_, pos.x, pos.y)) {
        o.leg = OutingLeg::Home;
        o.edge = edgeCellToward(cell.x >= 0 ? static_cast<float>(cell.x) + 0.5f : pos.x, cell.x >= 0 ? static_cast<float>(cell.y) + 0.5f : pos.y, cell);
        // Coming home from out there: the edge cell nearest where it stands, unless it was sent to a cell.
        if (cell.x < 0) {
            o.edge = edgeCellToward(pos.x, pos.y);
        }
    } else {
        o.leg = OutingLeg::ToCell;
    }
}

void OutlandSystem::finish(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (const Outing* o = reg.try_get<Outing>(pawn); o != nullptr && o->walk == 1) {
        pathfinder_.cancel(o->path);
    }
    reg.remove<Outing>(pawn);
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
}

void OutlandSystem::forget(Entity pawn) {
    if (things_.registry().valid(pawn) && things_.registry().all_of<Outing>(pawn)) {
        finish(pawn);
    }
}

bool OutlandSystem::walkToward(Entity pawn, float tx, float ty) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position, Mover>(pawn)) {
        return false;
    }
    Mover& mover = reg.get<Mover>(pawn);
    const Health* health = reg.try_get<Health>(pawn);
    const float speed = std::max(0.02f, mover.metresPerStep * (health != nullptr ? health->movingFactor : 1.0f));
    mover.path.clear();
    mover.next = 0;
    return steer(pawn, tx, ty, speed);
}

bool OutlandSystem::steer(Entity pawn, float tx, float ty, float speed) {
    entt::registry& reg = things_.registry();
    Position& pos = reg.get<Position>(pawn);
    Mover& mover = reg.get<Mover>(pawn);
    const float dx = tx - pos.x;
    const float dy = ty - pos.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    const float stepLen = std::min(speed, d);
    if (d < 1.0e-4f || stepLen <= 0.0f) {
        mover.vx = 0.0f;
        mover.vy = 0.0f;
        return true;
    }
    const float base = std::atan2(dy, dx);
    for (const float turn : kOutlandTurns) {
        const float a = base + turn * 3.14159265f / 180.0f;
        const float mx = std::cos(a) * stepLen;
        const float my = std::sin(a) * stepLen;
        const float nx = pos.x + mx;
        const float ny = pos.y + my;
        // Out there only the outer land's own rules hold (trees, deep water, the reach); on the map its cells do.
        if (!swimmerFitsAt(map_, nx, ny, kPawnRadius, 0)) {
            continue;
        }
        if (!offMap(map_, nx, ny) && !map_.walkable(cellOf(Position{nx, ny, 0}))) {
            continue;
        }
        pos.x = nx;
        pos.y = ny;
        mover.vx = mx;
        mover.vy = my;
        return true;
    }
    mover.vx = 0.0f;
    mover.vy = 0.0f;
    return false;
}

bool OutlandSystem::free(float x, float y) const {
    return swimmerFitsAt(map_, x, y, kPawnRadius, 0) && (offMap(map_, x, y) || map_.walkable(cellOf(Position{x, y, 0})));
}

bool OutlandSystem::guide(Entity pawn, Outing& o, float tx, float ty, float speed) {
    entt::registry& reg = things_.registry();
    Position& pos = reg.get<Position>(pawn);
    Mover& mover = reg.get<Mover>(pawn);
    constexpr float kPi = 3.14159265f;
    const float dx = tx - pos.x;
    const float dy = ty - pos.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    const float stepLen = std::min(speed, d);
    mover.vx = 0.0f;
    mover.vy = 0.0f;
    if (d < 1.0e-4f || stepLen <= 0.0f) {
        return true;
    }
    const auto open = [&](float angle) {
        const float probe = std::max(stepLen, std::min(kOutlandProbeM, d));
        return free(pos.x + std::cos(angle) * stepLen, pos.y + std::sin(angle) * stepLen) &&
               free(pos.x + std::cos(angle) * probe, pos.y + std::sin(angle) * probe);
    };
    const auto go = [&](float angle) {
        mover.vx = std::cos(angle) * stepLen;
        mover.vy = std::sin(angle) * stepLen;
        pos.x += mover.vx;
        pos.y += mover.vy;
        return true;
    };
    const float base = std::atan2(dy, dx);
    if (open(base) && (o.follow == 0 || d < o.hitM - 0.3f)) {
        o.follow = 0;
        o.turns = 0;
        return go(base);
    }
    if (o.follow == 0) {
        // The way round that turns less.
        o.follow = 1;
        for (int k = 1; k <= 9; ++k) {
            const float turn = static_cast<float>(k) * kPi / 9.0f;
            if (open(base + turn)) {
                break;
            }
            if (open(base - turn)) {
                o.follow = -1;
                break;
            }
        }
        o.turns = 0;
        o.heading = base;
        o.hitM = d;
        o.followed = 0.0f;
    }
    if (o.followed > kOutlandFollowM[o.turns]) {
        if (o.turns + 1 >= static_cast<int>(std::size(kOutlandFollowM))) {
            return false;
        }
        ++o.turns;
        o.follow = static_cast<int8_t>(-o.follow);
        o.heading += kPi;
        o.followed = 0.0f;
    }
    // From the thing's side outward: the first way that is open keeps it at hand. Toward it no sharper than a circle of a
    // stride's width, so it goes round a corner instead of turning on the spot where the side falls away.
    const float inward = std::min(stepLen / 0.6f, kPi * 0.5f);
    for (int k = 0; k < 18; ++k) {
        const float angle = o.heading + static_cast<float>(o.follow) * (static_cast<float>(k) * kPi / 9.0f - inward);
        if (open(angle)) {
            o.heading = std::remainder(angle, 2.0f * kPi);
            o.followed += stepLen;
            return go(angle);
        }
    }
    return false;
}

void OutlandSystem::walkPath(Entity pawn, Outing& o, CellPos goal, bool& arrived, bool& failed) {
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(pawn);
    Mover& mover = reg.get<Mover>(pawn);
    arrived = false;
    failed = false;
    const float gx = static_cast<float>(goal.x) + 0.5f - pos.x;
    const float gy = static_cast<float>(goal.y) + 0.5f - pos.y;
    if (gx * gx + gy * gy <= kOutlandEdgeReach * kOutlandEdgeReach) {
        mover.path.clear();
        mover.next = 0;
        arrived = true;
        return;
    }
    if (o.walk == 0) {
        o.path = pathfinder_.request(cellOf(pos), goal);
        o.walk = 1;
    } else if (o.walk == 1) {
        if (pathfinder_.status(o.path) == PathStatus::Queued) {
            return;
        }
        std::vector<CellPos> route;
        const bool found = pathfinder_.takePath(o.path, route);
        o.path = PathTicket{};
        if (!found) {
            failed = true;
            return;
        }
        smoothPath(map_, pos.x, pos.y, route);
        mover.walkTo(pos.x, pos.y, std::move(route));
        o.walk = 2;
    } else if (mover.gaveUp || mover.arrived()) {
        mover.gaveUp = false;
        if (o.repaths >= kOutlandMaxRepaths) {
            failed = true;
            return;
        }
        ++o.repaths;
        o.path = pathfinder_.request(cellOf(pos), goal);
        o.walk = 1;
    }
}

void OutlandSystem::walkOut(Entity pawn, Outing& o, float speed) {
    const Position& pos = things_.registry().get<Position>(pawn);
    const float dx = o.tx - pos.x;
    const float dy = o.ty - pos.y;
    if (dx * dx + dy * dy <= rules_.arriveM * rules_.arriveM) {
        o.leg = OutingLeg::Waiting;
        o.blocked = 0;
        Mover& mover = things_.registry().get<Mover>(pawn);
        mover.vx = 0.0f;
        mover.vy = 0.0f;
        return;
    }
    if (guide(pawn, o, o.tx, o.ty, speed)) {
        o.blocked = 0;
    } else if (++o.blocked >= kOutlandGiveUpSteps) {
        o.leg = OutingLeg::Waiting;  // no way on: it stands where it got to
        o.blocked = 0;
    }
}

void OutlandSystem::walkHome(Entity pawn, Outing& o, float speed) {
    const Position& pos = things_.registry().get<Position>(pawn);
    if (o.edge.x < 0 || !map_.walkable(o.edge)) {
        o.edge = edgeCellToward(pos.x, pos.y);
        if (o.edge.x < 0) {
            return;
        }
    }
    const float ex = static_cast<float>(o.edge.x) + 0.5f;
    const float ey = static_cast<float>(o.edge.y) + 0.5f;
    if (!offMap(map_, pos.x, pos.y)) {
        // Back on the map.
        o.leg = OutingLeg::ToCell;
        o.walk = 0;
        o.repaths = 0;
        return;
    }
    if (guide(pawn, o, ex, ey, speed)) {
        o.blocked = 0;
    } else if (++o.blocked >= kOutlandGiveUpSteps) {
        // Shut out at this edge cell: try the one nearest from where it now stands, a little along.
        o.follow = 0;
        o.blocked = 0;
        o.edge = edgeCellToward(pos.x + (pos.y < 0.0f || pos.y >= static_cast<float>(map_.height()) ? 8.0f : 0.0f),
                                pos.y + (pos.x < 0.0f || pos.x >= static_cast<float>(map_.width()) ? 8.0f : 0.0f));
    }
}

void OutlandSystem::step() {
    entt::registry& reg = things_.registry();
    if (map_.outerLand() == nullptr) {
        return;
    }
    // A colonist off the map that nobody walks (it was let go out there, or a game was loaded): it walks home.
    order_.clear();
    for (const auto [pawn, colonist, pos, mover] : reg.view<const Colonist, const Position, const Mover>().each()) {
        (void)colonist;
        (void)mover;
        if (reg.all_of<Outing>(pawn) || !offMap(map_, pos.x, pos.y)) {
            continue;
        }
        order_.push_back(pawn);
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity pawn : order_) {
        if ((busy_ && busy_(pawn)) || health_.incapacitated(pawn) || reg.get<Position>(pawn).level != 0) {
            continue;
        }
        Outing o;
        reg.emplace<Outing>(pawn, o);
        startHome(pawn, reg.get<Outing>(pawn), CellPos{-1, -1, 0});
        reg.get<Outing>(pawn).byItself = true;
    }

    order_.clear();
    for (const auto [pawn, o] : reg.view<const Outing>().each()) {
        (void)o;
        order_.push_back(pawn);
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity pawn : order_) {
        if (!reg.valid(pawn) || !reg.all_of<Position, Mover>(pawn) || (busy_ && busy_(pawn)) || health_.incapacitated(pawn)) {
            if (reg.valid(pawn)) {
                finish(pawn);
            }
            continue;
        }
        Outing& o = reg.get<Outing>(pawn);
        Mover& mover = reg.get<Mover>(pawn);
        const Health* health = reg.try_get<Health>(pawn);
        const float speed = std::max(0.02f, mover.metresPerStep * (health != nullptr ? health->movingFactor : 1.0f));
        switch (o.leg) {
            case OutingLeg::ToEdge: {
                bool arrived = false;
                bool failed = false;
                walkPath(pawn, o, o.edge, arrived, failed);
                if (failed) {
                    finish(pawn);
                } else if (arrived) {
                    o.leg = OutingLeg::Out;
                    o.walk = 0;
                    mover.path.clear();
                    mover.next = 0;
                }
                break;
            }
            case OutingLeg::Out:
                mover.path.clear();
                walkOut(pawn, o, speed);
                break;
            case OutingLeg::Waiting: {
                mover.vx = 0.0f;
                mover.vy = 0.0f;
                float food = 1.0f;
                float rest = 1.0f;
                if (needs_ && needs_(pawn, food, rest) && (food < rules_.hungryAt || rest < rules_.tiredAt) &&
                    !(drafted_ && drafted_(pawn))) {
                    startHome(pawn, o, CellPos{-1, -1, 0});
                    o.byItself = true;
                }
                break;
            }
            case OutingLeg::Home:
                mover.path.clear();
                walkHome(pawn, o, speed);
                break;
            case OutingLeg::ToCell: {
                if (o.cell.x < 0) {
                    finish(pawn);  // home: back to work
                    break;
                }
                bool arrived = false;
                bool failed = false;
                walkPath(pawn, o, o.cell, arrived, failed);
                if (arrived || failed) {
                    finish(pawn);
                }
                break;
            }
        }
    }
}

void OutlandSystem::hashState(StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const auto [pawn, o] : reg.view<const Outing>().each()) {
        (void)o;
        pawns.push_back(pawn);
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity pawn : pawns) {
        const Outing& o = reg.get<Outing>(pawn);
        h.add(entt::to_integral(pawn));
        h.add(static_cast<int>(o.leg));
        h.add(o.tx);
        h.add(o.ty);
        h.add(o.edge.x);
        h.add(o.edge.y);
        h.add(o.cell.x);
        h.add(o.cell.y);
        if (o.follow != 0) {
            h.add(static_cast<int>(o.follow));
            h.add(static_cast<int>(o.turns));
            h.add(o.heading);
            h.add(o.hitM);
            h.add(o.followed);
        }
    }
}

}  // namespace colony
