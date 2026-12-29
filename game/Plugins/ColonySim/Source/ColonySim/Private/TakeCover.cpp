// Taking cover: back to a wall or sandbags, sliding along it, leaning out at its ends to aim (docs/design/take-cover.md).

#include "ColonySim/TakeCover.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Things.h"

#include <entt/entity/registry.hpp>

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kTakeCoverStepsPerSecond = static_cast<float>(kStepsPerRealSecondAt1x);

int takeCoverSteps(float seconds) {
    return std::max(1, static_cast<int>(std::lround(seconds * kTakeCoverStepsPerSecond)));
}

// The body's coordinate along the cover (on its right's axis) and out from it (on its facing's axis).
float takeCoverAlong(const InCover& c, float x, float y) {
    return x * static_cast<float>(-c.ny) + y * static_cast<float>(c.nx);
}

}  // namespace

CoverRules coverRulesFrom(const DefDatabase& defs) {
    CoverRules r;
    const Def* def = defs.find("Rules", "CoverRules");
    if (def == nullptr) {
        return r;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, out)); };
    r.enabled = def->flag("enabled", r.enabled);
    num("reachM", r.reachM);
    r.lowMinDm = static_cast<int>(def->number("lowMinDm", r.lowMinDm));
    num("wallGapM", r.wallGapM);
    num("enterSeconds", r.enterSeconds);
    num("moveSpeed", r.moveSpeed);
    num("edgeM", r.edgeM);
    num("endM", r.endM);
    num("peekM", r.peekM);
    num("peekOutM", r.peekOutM);
    num("peekSeconds", r.peekSeconds);
    num("leaveSeconds", r.leaveSeconds);
    r.wallGapM = std::clamp(r.wallGapM, kPawnRadius * 0.8f, 0.9f);
    r.lowMinDm = std::clamp(r.lowMinDm, 1, 254);
    return r;
}

CoverTaker::CoverTaker(Map& map, Things& things, HealthSystem& health, CombatSystem& combat)
    : map_(map), things_(things), health_(health), combat_(combat) {}

int CoverTaker::coverClass(CellPos c) const {
    if (!map_.inBounds(c)) {
        return 0;
    }
    if (c.level == 0 && map_.terrain(c) == Terrain::Rock) {
        return 2;
    }
    if (map_.walkable(c) && map_.buildingAt(c) == kNoEntity) {
        return 0;
    }
    const int dm = map_.obstacleDm(c);
    if (dm >= kObstacleTallDm) {
        return 2;
    }
    return dm >= rules_.lowMinDm ? 1 : 0;
}

bool CoverTaker::extent(const InCover& c, float x, float y, float& lo, float& hi) const {
    // The cover cell behind the body, then along its right both ways while the cover is the same kind.
    const CellPos behind{static_cast<int>(std::floor(x - static_cast<float>(c.nx) * (rules_.wallGapM + 0.2f))),
                         static_cast<int>(std::floor(y - static_cast<float>(c.ny) * (rules_.wallGapM + 0.2f))), c.level};
    const int cls = coverClass(behind);
    if (cls == 0) {
        return false;
    }
    const int rx = -c.ny;
    const int ry = c.nx;
    int up = 0;
    while (up < 32 && coverClass(CellPos{behind.x + rx * (up + 1), behind.y + ry * (up + 1), c.level}) == cls) {
        ++up;
    }
    int down = 0;
    while (down < 32 && coverClass(CellPos{behind.x - rx * (down + 1), behind.y - ry * (down + 1), c.level}) == cls) {
        ++down;
    }
    // A cell's span on the right's axis: [k, k + 1] for a positive axis, [-(k + 1), -k] for a negative one.
    const int axisCell = rx != 0 ? behind.x : behind.y;
    const int sign = rx != 0 ? rx : ry;
    const float cellLo = sign > 0 ? static_cast<float>(axisCell) : -static_cast<float>(axisCell + 1);
    lo = cellLo - static_cast<float>(down);
    hi = cellLo + 1.0f + static_cast<float>(up);
    return true;
}

int8_t CoverTaker::edgeOf(const InCover& c, float x, float y) const {
    float lo = 0.0f;
    float hi = 0.0f;
    if (!extent(c, x, y, lo, hi)) {
        return 0;
    }
    const float t = takeCoverAlong(c, x, y);
    if (t >= hi - rules_.endM - rules_.edgeM) {
        return 1;
    }
    if (t <= lo + rules_.endM + rules_.edgeM) {
        return -1;
    }
    return 0;
}

bool CoverTaker::take(Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!rules_.enabled) {
        error = "cover is switched off";
        return false;
    }
    if (!reg.valid(pawn) || !reg.all_of<Position, Mover, Posture>(pawn)) {
        error = "no such pawn";
        return false;
    }
    if (reg.all_of<InCover>(pawn)) {
        error = "already in cover";
        return false;
    }
    if (health_.incapacitated(pawn) || reg.any_of<KnockedDown, Stunned>(pawn)) {
        error = "that pawn can't take cover now";
        return false;
    }
    const Position pos = reg.get<Position>(pawn);
    const Posture& posture = reg.get<Posture>(pawn);
    const CellPos here = cellOf(pos);
    static constexpr int kWayX[4] = {1, -1, 0, 0};
    static constexpr int kWayY[4] = {0, 0, 1, -1};
    float best = 1.0e9f;
    InCover found;
    float foundX = 0.0f;
    float foundY = 0.0f;
    for (int w = 0; w < 4; ++w) {
        const int dx = kWayX[w];
        const int dy = kWayY[w];
        // The cover face that way: the next cell's side, or the one after if the next is open ground.
        for (int k = 1; k <= 2; ++k) {
            const CellPos c{here.x + dx * k, here.y + dy * k, pos.level};
            const int cls = coverClass(c);
            if (cls == 0) {
                if (!map_.walkable(c)) {
                    break;
                }
                continue;
            }
            // The face is the side of c toward the body.
            const float face = dx > 0 ? static_cast<float>(c.x) : dx < 0 ? static_cast<float>(c.x + 1)
                             : dy > 0 ? static_cast<float>(c.y) : static_cast<float>(c.y + 1);
            const float bodyAxis = dx != 0 ? pos.x : pos.y;
            const float distance = std::fabs(face - bodyAxis);
            if (distance > rules_.reachM) {
                break;
            }
            // Where the body stands: off the face by the gap, at its own place along it (kept on the cover).
            float tx = pos.x;
            float ty = pos.y;
            if (dx != 0) {
                tx = face - static_cast<float>(dx) * rules_.wallGapM;
                ty = std::clamp(pos.y, static_cast<float>(c.y) + 0.1f, static_cast<float>(c.y) + 0.9f);
            } else {
                ty = face - static_cast<float>(dy) * rules_.wallGapM;
                tx = std::clamp(pos.x, static_cast<float>(c.x) + 0.1f, static_cast<float>(c.x) + 0.9f);
            }
            const CellPos stand{static_cast<int>(std::floor(tx)), static_cast<int>(std::floor(ty)), pos.level};
            if (!map_.walkable(stand) || !pawnFitsAt(map_, tx, ty, kPawnRadius * 0.9f, pos.level)) {
                break;
            }
            // Nearest first; the way it faces counts for half a metre.
            const float score = distance - 0.5f * (posture.facingX * static_cast<float>(dx) + posture.facingY * static_cast<float>(dy));
            if (score < best) {
                best = score;
                found = InCover{};
                found.nx = -dx;
                found.ny = -dy;
                found.level = pos.level;
                found.low = cls == 1;
                found.line = face;
                foundX = tx;
                foundY = ty;
            }
            break;
        }
    }
    if (best > 1.0e8f) {
        error = "no cover in reach";
        return false;
    }
    found.before = posture.stance;
    found.enterLeft = takeCoverSteps(rules_.enterSeconds);
    found.fromX = pos.x;
    found.fromY = pos.y;
    found.homeX = foundX;
    found.homeY = foundY;
    reg.emplace_or_replace<InCover>(pawn, found);
    combat_.setStance(pawn, found.low ? Stance::Crouching : Stance::Standing);
    if (Posture* p = reg.try_get<Posture>(pawn)) {
        p->facingX = static_cast<float>(found.nx);
        p->facingY = static_cast<float>(found.ny);
    }
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    ++taken_;
    return true;
}

void CoverTaker::leave(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn)) {
        return;
    }
    const InCover* c = reg.try_get<InCover>(pawn);
    if (c == nullptr) {
        return;
    }
    const Stance before = c->before;
    // Leaning out, it stays where it is (out in the open): the move from there is the player's own.
    reg.remove<InCover>(pawn);
    if (!health_.incapacitated(pawn)) {
        combat_.setStance(pawn, before);
    }
}

bool CoverTaker::inCover(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.all_of<InCover>(pawn);
}

bool CoverTaker::aim(Entity pawn, bool aiming, std::string& error) {
    entt::registry& reg = things_.registry();
    InCover* c = reg.valid(pawn) ? reg.try_get<InCover>(pawn) : nullptr;
    if (c == nullptr) {
        error = "not in cover";
        return false;
    }
    c->aiming = aiming;
    if (!aiming || c->enterLeft > 0 || c->peek != 0) {
        return true;
    }
    const Position& pos = reg.get<Position>(pawn);
    const int8_t edge = edgeOf(*c, pos.x, pos.y);
    if (edge == 0) {
        return true;  // not at an end: nothing to lean round (no shooting over the top, sneed)
    }
    // Room to lean out there.
    const float rx = static_cast<float>(-c->ny) * static_cast<float>(edge);
    const float ry = static_cast<float>(c->nx) * static_cast<float>(edge);
    const float ox = pos.x + rx * rules_.peekM + static_cast<float>(c->nx) * rules_.peekOutM;
    const float oy = pos.y + ry * rules_.peekM + static_cast<float>(c->ny) * rules_.peekOutM;
    const CellPos out{static_cast<int>(std::floor(ox)), static_cast<int>(std::floor(oy)), pos.level};
    if (!map_.walkable(out) || !pawnFitsAt(map_, ox, oy, kPawnRadius * 0.9f, pos.level) ||
        !clearOfTrunks(map_, ox, oy, kTrunkBodyRadius, pos.level)) {
        error = "no room to lean out";
        return true;
    }
    c->homeX = pos.x;
    c->homeY = pos.y;
    c->peek = edge;
    c->peekSteps = 0;
    ++peeks_;
    return true;
}

bool CoverTaker::move(Entity pawn, float dx, float dy) {
    entt::registry& reg = things_.registry();
    InCover* c = reg.valid(pawn) ? reg.try_get<InCover>(pawn) : nullptr;
    if (c == nullptr) {
        return false;
    }
    Position& pos = reg.get<Position>(pawn);
    Mover& mover = reg.get<Mover>(pawn);
    mover.vx = 0.0f;
    mover.vy = 0.0f;
    const float len = std::sqrt(dx * dx + dy * dy);
    const float nx = static_cast<float>(c->nx);
    const float ny = static_cast<float>(c->ny);
    // Pushing away from it: held long enough, it breaks cover and the move goes on as usual.
    if (len > 0.3f / kTakeCoverStepsPerSecond && (dx * nx + dy * ny) > 0.7f * len) {
        if (++c->awaySteps >= takeCoverSteps(rules_.leaveSeconds)) {
            leave(pawn);
            return false;
        }
        return true;
    }
    c->awaySteps = 0;
    if (c->enterLeft > 0 || c->peek != 0 || len < 1.0e-5f) {
        return true;  // stepping in, or leaning out: the body stays
    }
    // Along it: the right's share of the move, as fast as moveSpeed, stopping endM short of either end.
    const float rx = -ny;
    const float ry = nx;
    const float most = rules_.moveSpeed / kTakeCoverStepsPerSecond;
    float along = std::clamp(dx * rx + dy * ry, -most, most);
    float lo = 0.0f;
    float hi = 0.0f;
    if (!extent(*c, pos.x, pos.y, lo, hi)) {
        return true;
    }
    const float t = takeCoverAlong(*c, pos.x, pos.y);
    const float wanted = std::clamp(t + along, lo + rules_.endM, hi - rules_.endM);
    along = wanted - t;
    const float px = pos.x + rx * along;
    const float py = pos.y + ry * along;
    const CellPos to{static_cast<int>(std::floor(px)), static_cast<int>(std::floor(py)), pos.level};
    if (std::fabs(along) < 1.0e-5f || !map_.walkable(to) || !pawnFitsAt(map_, px, py, kPawnRadius * 0.9f, pos.level) ||
        !clearOfTrunks(map_, px, py, kTrunkBodyRadius, pos.level)) {
        return true;
    }
    pos.x = px;
    pos.y = py;
    mover.vx = rx * along;
    mover.vy = ry * along;
    c->homeX = px;
    c->homeY = py;
    c->slide = along;
    c->slid = true;
    return true;
}

void CoverTaker::step() {
    entt::registry& reg = things_.registry();
    order_.clear();
    for (const Entity pawn : reg.view<InCover, Position>()) {
        order_.push_back(pawn);
    }
    std::sort(order_.begin(), order_.end());
    things_.dropStill(order_);
    const int peekMax = takeCoverSteps(rules_.peekSeconds);
    const int enterSteps = takeCoverSteps(rules_.enterSeconds);
    for (const Entity pawn : order_) {
        InCover& c = reg.get<InCover>(pawn);
        Position& pos = reg.get<Position>(pawn);
        if (health_.incapacitated(pawn) || reg.any_of<KnockedDown, Stunned>(pawn)) {
            leave(pawn);
            continue;
        }
        // The cover behind it must still be there (blown up, deconstructed, a door opened).
        const CellPos behind{static_cast<int>(std::floor(c.homeX - static_cast<float>(c.nx) * (rules_.wallGapM + 0.2f))),
                             static_cast<int>(std::floor(c.homeY - static_cast<float>(c.ny) * (rules_.wallGapM + 0.2f))), pos.level};
        if (coverClass(behind) == 0) {
            leave(pawn);
            continue;
        }
        if (c.enterLeft > 0) {
            --c.enterLeft;
            const float a = 1.0f - static_cast<float>(c.enterLeft) / static_cast<float>(enterSteps);
            const float e = a * a * (3.0f - 2.0f * a);
            const float px = pos.x;
            const float py = pos.y;
            pos.x = c.fromX + (c.homeX - c.fromX) * e;
            pos.y = c.fromY + (c.homeY - c.fromY) * e;
            if (Mover* mover = reg.try_get<Mover>(pawn)) {
                mover->vx = pos.x - px;
                mover->vy = pos.y - py;
            }
            continue;
        }
        if (!c.slid) {
            c.slide = 0.0f;
        }
        c.slid = false;
        // Leaning out while the aim is held, back in when it is let go.
        if (c.peek != 0) {
            c.peekSteps = std::clamp(c.peekSteps + (c.aiming ? 1 : -1), 0, peekMax);
            const float a = static_cast<float>(c.peekSteps) / static_cast<float>(peekMax);
            const float e = a * a * (3.0f - 2.0f * a);
            const float rx = static_cast<float>(-c.ny) * static_cast<float>(c.peek);
            const float ry = static_cast<float>(c.nx) * static_cast<float>(c.peek);
            const float px = pos.x;
            const float py = pos.y;
            pos.x = c.homeX + (rx * rules_.peekM + static_cast<float>(c.nx) * rules_.peekOutM) * e;
            pos.y = c.homeY + (ry * rules_.peekM + static_cast<float>(c.ny) * rules_.peekOutM) * e;
            if (Mover* mover = reg.try_get<Mover>(pawn)) {
                mover->vx = pos.x - px;
                mover->vy = pos.y - py;
            }
            if (c.peekSteps == 0 && !c.aiming) {
                c.peek = 0;
                pos.x = c.homeX;
                pos.y = c.homeY;
            }
        }
    }
}

CoverView CoverTaker::view(Entity pawn) const {
    CoverView v;
    const entt::registry& reg = things_.registry();
    const InCover* c = reg.valid(pawn) ? reg.try_get<InCover>(pawn) : nullptr;
    if (c == nullptr) {
        return v;
    }
    v.on = true;
    v.low = c->low;
    v.nx = static_cast<float>(c->nx);
    v.ny = static_cast<float>(c->ny);
    v.edge = c->enterLeft > 0 ? 0 : edgeOf(*c, c->homeX, c->homeY);
    v.peek = c->peek;
    v.peekShare = static_cast<float>(c->peekSteps) / static_cast<float>(takeCoverSteps(rules_.peekSeconds));
    v.entering = 1.0f - static_cast<float>(c->enterLeft) / static_cast<float>(takeCoverSteps(rules_.enterSeconds));
    v.slide = c->slide * kTakeCoverStepsPerSecond;
    return v;
}

CoverView CoverTaker::viewToward(Entity pawn, float tx, float ty) const {
    CoverView v;
    const entt::registry& reg = things_.registry();
    if (!rules_.enabled || !reg.valid(pawn) || !reg.all_of<Position>(pawn)) {
        return v;
    }
    const Position& pos = reg.get<Position>(pawn);
    const CellPos here = cellOf(pos);
    // The side of its cell facing the target most squarely, and the cell beyond it.
    const bool alongX = std::fabs(tx) >= std::fabs(ty);
    const int cx = alongX ? (tx > 0.0f ? 1 : -1) : 0;
    const int cy = alongX ? 0 : (ty > 0.0f ? 1 : -1);
    const CellPos beyond{here.x + cx, here.y + cy, here.level};
    if (!map_.inBounds(beyond)) {
        return v;
    }
    const int cls = coverClass(beyond);
    if (cls == 0) {
        return v;
    }
    // Close enough to it to have its back to it (within the reach the player takes cover from).
    const float gap = cx > 0 ? static_cast<float>(here.x + 1) - pos.x
                      : cx < 0 ? pos.x - static_cast<float>(here.x)
                      : cy > 0 ? static_cast<float>(here.y + 1) - pos.y
                               : pos.y - static_cast<float>(here.y);
    if (gap > rules_.reachM * 0.5f) {
        return v;
    }
    v.on = true;
    v.low = cls == 1;
    v.nx = static_cast<float>(-cx);
    v.ny = static_cast<float>(-cy);
    v.entering = 1.0f;
    return v;
}

void CoverTaker::hash(StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const Entity pawn : reg.view<InCover>()) {
        pawns.push_back(pawn);
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity pawn : pawns) {
        const InCover& c = reg.get<InCover>(pawn);
        h.add(static_cast<uint32_t>(entt::to_integral(pawn)));
        h.add(c.nx);
        h.add(c.ny);
        h.add(c.homeX);
        h.add(c.homeY);
        h.add(static_cast<int>(c.peek));
        h.add(c.peekSteps);
        h.add(c.enterLeft);
    }
}

}  // namespace colony
