// Fighting from a horse, a motorcycle or a vehicle (docs/design/riding.md): a rider keeps moving. It closes in until its
// gun carries, then rides rings round its target, shooting as it goes; hurt or told to, it breaks away. A drafted rider
// goes where it is sent and shoots from there. Without a gun it gets off and fights on foot (no melee from the saddle).
#include "ColonySim/Fighters.h"

#include "RideFit.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace colony {

namespace {

constexpr int kRideFightSeenSteps = 45;    // seen this lately: it rides round it; longer ago, it goes and looks
constexpr int kRideFightRepathSteps = 90;  // a target on the move: the way to it is asked for again no sooner than this
constexpr int kRideFitEvery = 15;          // steps between two looks for a way that a machine fits through
constexpr float kRideFightEdgeM = 3.0f;    // rings keep this far off the map's edge

float rideFightDist(float ax, float ay, float bx, float by) { return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)); }

CellPos rideFightCell(float x, float y) { return CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), 0}; }

// Metres left of a route.
float rideFightLeft(const Mover& mover, float x, float y) {
    float left = 0.0f;
    for (size_t i = mover.next; i < mover.path.size(); ++i) {
        const float nx = static_cast<float>(mover.path[i].x) + 0.5f;
        const float ny = static_cast<float>(mover.path[i].y) + 0.5f;
        left += rideFightDist(x, y, nx, ny);
        x = nx;
        y = ny;
    }
    return left;
}

}  // namespace

bool FighterSystem::rideStep(Entity pawn, Fighter& f) {
    if (riding_ == nullptr) {
        return false;
    }
    entt::registry& reg = things_.registry();
    if (rideOnTrain(reg.get<Rider>(pawn).craft)) {
        if (f.walk != 0) {
            stop(pawn, f);  // it was on its way to the train
        }
        f.hasSpot = false;
        return true;  // it sits and waits
    }
    std::string ignored;
    const auto getOff = [&] {
        stop(pawn, f);
        f.hasSpot = false;
        f.nextPlan = now();
        riding_->dismount(pawn, ignored);
        return false;
    };
    const float range = riding_->range(pawn);
    const bool aboard = reg.get<Rider>(pawn).craft != 0 && reg.get<Rider>(pawn).seat > 0;
    // Called up by the alarm on its way to a job, hiding, robbing, carrying a friend: that is done on foot. So is breaking a
    // building down, with or without a gun.
    if (f.defending || f.mode == FightMode::Shelter || f.mode == FightMode::Seize || f.mode == FightMode::Rescue || f.forcedBuilding != kNoEntity) {
        return getOff();
    }
    if (now() >= f.nextPlan) {
        f.nextPlan = now() + rules_.planEvery;
        ridePlan(pawn, f);
    }
    if (aboard) {
        rideShoot(pawn, f);  // someone else drives
        return true;
    }
    Mover& mover = reg.get<Mover>(pawn);
    const Position pos = reg.get<Position>(pawn);
    // The way it was going has come to a door, a wall or a fence: on from there on foot.
    if (f.walk == 2 && !mover.arrived()) {
        bool ends = false;
        if (riding_->openWay(pawn, mover, 2.0f, ends) < 1.2f && !ends) {
            const bool drafted = f.drafted;
            if (const Rider& r = reg.get<Rider>(pawn); r.craft != 0 && r.stay && !drafted) {
                stop(pawn, f);  // the machine is the weapon: it stands and shoots, and looks for another way
                f.hasSpot = false;
                rideShoot(pawn, f);
                return true;
            }
            getOff();
            return drafted;  // a drafted one finishes its order at its next plan
        }
    }
    if (f.mode == FightMode::Flee) {
        rideRoute(pawn, f);  // off the map as fast as the horse goes (planGoal picked where)
        // A guest that has got where it was going gets off; at the map's edge it is on its way out.
        const float edge = std::min(std::min(pos.x, pos.y), std::min(static_cast<float>(map_.width()) - pos.x, static_cast<float>(map_.height()) - pos.y));
        if (f.walk == 0 && f.hasSpot && mover.arrived() && edge > kRideFightEdgeM && reg.all_of<OwnRide>(pawn)) {
            return getOff();
        }
        return true;
    }
    const PawnInfo* target = info(f.target);
    float tx = 0.0f;
    float ty = 0.0f;
    int64_t seenAt = 0;
    if (target != nullptr) {
        tx = target->x;
        ty = target->y;
        for (const KnownEnemy& k : f.known) {
            if (k.pawn == f.target) {
                tx = k.x;
                ty = k.y;
                seenAt = k.seenAt;
            }
        }
    }
    const bool ordered = f.drafted && f.forcedTarget == kNoEntity;
    if (ordered) {
        // Where the player put it: it goes there and holds, and shoots what comes in range on the way and from there.
        const float ax = static_cast<float>(f.anchor.x) + 0.5f;
        const float ay = static_cast<float>(f.anchor.y) + 0.5f;
        const float near = riding_->onAnimal(pawn) ? 1.5f : 3.0f;
        if (f.anchor.level != 0) {
            return getOff();  // upstairs: on foot
        }
        if (f.moveOrdered && rideFightDist(pos.x, pos.y, ax, ay) > near) {
            if (rideTo(pawn, f, f.anchor, near)) {
                rideShoot(pawn, f);
                return true;
            }
        } else if (f.walk != 0 || !mover.arrived()) {
            stop(pawn, f);
        }
        rideShoot(pawn, f);
        return true;
    }
    if (target == nullptr) {
        // Nobody to fight: on to where its side is heading.
        if (f.hasGoal && f.goal.level == 0 && !f.drafted) {
            rideTo(pawn, f, f.goal, 4.0f);
        } else if (f.moveOrdered && f.anchor.level == 0 && !f.drafted) {
            rideTo(pawn, f, f.anchor, 3.0f);  // its place in a squad under a commander: the others wait for it
        } else if (f.walk != 0 || !mover.arrived()) {
            stop(pawn, f);
        }
        return true;
    }
    const float d = rideFightDist(pos.x, pos.y, tx, ty);
    // A mount is for getting there: they fight on foot, unless this is a mounted attack, the player said so, or the machine is the weapon.
    const bool stays = f.drafted || reg.get<Rider>(pawn).stay || !riding_->shootsOwnGun(pawn);
    if (!stays && !f.fallingBack && d <= std::max(riding_->rules().fightOff, riding_->rules().approachShare * range)) {
        return getOff();
    }
    if (range <= 0.0f) {
        // A blade or bare hands: the horse only brings it there.
        if (d <= riding_->rules().meleeOff || target->level != 0) {
            return getOff();
        }
        if (!rideTo(pawn, f, rideFightCell(tx, ty), 1.0f)) {
            return getOff();
        }
        return true;
    }
    if (f.fallingBack && rideAway(pawn, f)) {
        rideShoot(pawn, f);
        return true;
    }
    if (target->level != 0 || d > riding_->rules().approachShare * range || now() - seenAt > kRideFightSeenSteps) {
        if (!rideTo(pawn, f, rideFightCell(tx, ty), 3.0f) && now() - seenAt > kRideFightSeenSteps * 4) {
            return getOff();  // no way there for a horse
        }
        rideShoot(pawn, f);
        return true;
    }
    rideCircle(pawn, f, tx, ty, range);
    rideShoot(pawn, f);
    return true;
}

// Whom it fights and whether it has had enough: the plan on foot without the search for cover.
void FighterSystem::ridePlan(Entity pawn, Fighter& f) {
    ++plans_;
    const PawnInfo* selfInfo = info(pawn);
    if (selfInfo == nullptr) {
        return;
    }
    const PawnInfo self = *selfInfo;
    if (f.mode != FightMode::Fight) {
        planGoal(pawn, f, self);
        return;
    }
    see(pawn, f, self);
    const Entity previous = f.target;
    f.target = chooseTarget(pawn, f, self);
    if (f.target != previous && f.target != kNoEntity) {
        f.reactUntil = now() + combat_.reactionSteps(pawn);
    }
    f.role = TeamRole::None;
    f.fallingBack = f.retreat || now() < f.cowerUntil || (!f.known.empty() && badlyHurt(pawn));
}

void FighterSystem::rideRoute(Entity pawn, Fighter& f) {
    entt::registry& reg = things_.registry();
    Mover& mover = reg.get<Mover>(pawn);
    const Position& pos = reg.get<Position>(pawn);
    if (f.walk == 1) {
        if (pathfinder_.status(f.path) == PathStatus::Queued) {
            return;
        }
        std::vector<CellPos> route;
        const bool found = pathfinder_.takePath(f.path, route);
        f.path = PathTicket{};
        if (!found) {
            f.walk = 0;
            f.hasSpot = false;
            return;
        }
        smoothPath(map_, pos.x, pos.y, route, pos.level);
        if (defense_ != nullptr) {
            defense_->detour(factionOf(pawn), pos.x, pos.y, route);
        }
        mover.walkTo(pos.x, pos.y, std::move(route));
        f.walk = 2;
        // Somebody who stays at the wheel takes the way the machine fits through.
        if (const Rider& r = reg.get<Rider>(pawn); r.craft != 0 && r.stay) {
            if (std::vector<CellPos> fitting = rideFitting(*riding_, map_, r, pos.x, pos.y, f.spot); !fitting.empty()) {
                mover.walkTo(pos.x, pos.y, std::move(fitting));
            }
        }
    }
    if (f.walk == 2 && (mover.gaveUp || mover.arrived())) {
        if (mover.gaveUp) {
            f.hasSpot = false;
            ++f.repaths;
        }
        mover.gaveUp = false;
        f.walk = 0;
    }
}

// On its way to `goal`, or there (within `near`). False if there is no way.
bool FighterSystem::rideTo(Entity pawn, Fighter& f, CellPos goal, float near) {
    entt::registry& reg = things_.registry();
    Mover& mover = reg.get<Mover>(pawn);
    const Position& pos = reg.get<Position>(pawn);
    const float gx = static_cast<float>(goal.x) + 0.5f;
    const float gy = static_cast<float>(goal.y) + 0.5f;
    if (rideFightDist(pos.x, pos.y, gx, gy) <= near) {
        if (f.walk != 0 || !mover.arrived()) {
            stop(pawn, f);
        }
        return true;
    }
    rideRoute(pawn, f);
    const bool under = f.walk == 1 || (f.walk == 2 && !mover.arrived());
    if (under && f.hasSpot) {
        // Kept while the goal has not gone far from where the way leads, for the length still to go.
        const float off = rideFightDist(static_cast<float>(f.spot.x), static_cast<float>(f.spot.y), static_cast<float>(goal.x), static_cast<float>(goal.y));
        const bool ask = (now() + static_cast<int64_t>(entt::to_integral(pawn))) % kRideFightRepathSteps == 0;
        if (off <= std::max(1.0f, 0.2f * rideFightDist(pos.x, pos.y, gx, gy)) || (f.walk == 1) || (!ask && off < 12.0f)) {
            return true;
        }
    }
    const Rider& r = reg.get<Rider>(pawn);
    if (!under && r.craft != 0 && r.stay && (now() + static_cast<int64_t>(entt::to_integral(pawn))) % kRideFitEvery != 0) {
        return true;  // it stands before something it can't pass: it doesn't look for a way every step
    }
    if (pos.level == 0 && riding_->straightClear(r, pos.x, pos.y, gx, gy)) {
        if (f.walk == 1) {
            pathfinder_.cancel(f.path);
            f.path = PathTicket{};
        }
        mover.walkTo(pos.x, pos.y, std::vector<CellPos>{goal});
        f.hasSpot = true;
        f.spot = goal;
        f.fireCell = goal;
        f.walk = 2;
        return true;
    }
    if (f.repaths >= 3) {
        f.repaths = 0;
        return false;
    }
    if (f.walk == 1) {
        pathfinder_.cancel(f.path);
    }
    if (!map_.walkable(goal) || !map_.regions().canReach(cellOf(pos), goal)) {
        f.path = PathTicket{};
        f.walk = 0;
        return false;
    }
    f.hasSpot = true;
    f.spot = goal;
    f.fireCell = goal;
    f.path = pathfinder_.request(cellOf(pos), goal);  // it rides on along the old way meanwhile
    f.walk = 1;
    return true;
}

// Round and round the target at a share of its gun's reach, a leg at a time.
void FighterSystem::rideCircle(Entity pawn, Fighter& f, float tx, float ty, float range) {
    entt::registry& reg = things_.registry();
    Mover& mover = reg.get<Mover>(pawn);
    const Position& pos = reg.get<Position>(pawn);
    Rider& r = reg.get<Rider>(pawn);
    const RidingRules& ride = riding_->rules();
    const float speed = r.pace * static_cast<float>(kStepsPerRealSecondAt1x);
    const bool craft = r.craft != 0;
    if (f.walk == 1) {
        pathfinder_.cancel(f.path);
        f.path = PathTicket{};
        f.walk = 0;
    }
    const bool stuck = mover.gaveUp;
    mover.gaveUp = false;
    // On the way in, the last leg was the target itself: that one is dropped at once.
    const bool ring = f.walk == 2 && f.hasSpot && rideFightDist(static_cast<float>(f.spot.x) + 0.5f, static_cast<float>(f.spot.y) + 0.5f, tx, ty) > 0.5f * ride.circleMin;
    if (ring && !stuck && rideFightLeft(mover, pos.x, pos.y) > std::max(craft ? 7.0f : 3.5f, speed * 0.6f)) {
        return;
    }
    // Every rider has its own ring, so a troop doesn't ride in one file.
    const uint64_t own = splitMix64(uint64_t{entt::to_integral(pawn)} * 0x9E3779B97F4A7C15ULL ^ seed_);
    const float mine = 0.85f + 0.3f * static_cast<float>(own & 0xFFu) / 255.0f;
    const float radius = std::clamp(range * ride.circleShare * mine, craft ? std::max(ride.circleMin, 14.0f) : ride.circleMin, ride.circleMax * mine);
    float ox = pos.x - tx;
    float oy = pos.y - ty;
    float d = std::sqrt(ox * ox + oy * oy);
    if (d < 0.5f) {
        ox = -r.headX;
        oy = -r.headY;
        d = 1.0f;
    }
    ox /= d;
    oy /= d;
    if (stuck) {
        r.way = static_cast<int8_t>(-r.way);
    }
    const float stride = craft ? 1.35f * ride.circleStride : ride.circleStride;
    // Tries, in order: on round, wider, tighter, a shorter leg; then the same the other way.
    static constexpr float kRings[4] = {1.0f, 1.3f, 0.75f, 1.0f};
    static constexpr float kLegs[4] = {1.0f, 1.0f, 1.0f, 0.5f};
    const float w = static_cast<float>(map_.width()) - kRideFightEdgeM;
    const float h = static_cast<float>(map_.height()) - kRideFightEdgeM;
    for (int turn = 0; turn < 2; ++turn) {
        const int way = turn == 0 ? r.way : -r.way;
        for (int k = 0; k < 4; ++k) {
            const float ringR = radius * kRings[k];
            // It comes onto its ring over a leg or two, not in one jump across it.
            const float to = d + std::clamp(ringR - d, -0.6f * stride, 0.6f * stride);
            const float turnBy = std::min(1.2f, stride * kLegs[k] / std::max(6.0f, ringR));
            float s = 0.0f;
            float c = 1.0f;
            rideSinCos(turnBy, s, c);
            s *= static_cast<float>(way);
            const float x1 = tx + (ox * c - oy * s) * to;
            const float y1 = ty + (ox * s + oy * c) * to;
            if (x1 < kRideFightEdgeM || y1 < kRideFightEdgeM || x1 > w || y1 > h) {
                continue;
            }
            const CellPos cell = rideFightCell(x1, y1);
            if ((defense_ != nullptr && defense_->avoidsCell(factionOf(pawn), cell)) ||
                !riding_->straightClear(r, pos.x, pos.y, static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f)) {
                continue;
            }
            std::vector<CellPos> route{cell};
            // The leg after it as well, if there is room: a rider looks ahead, and doesn't slow for the end of each leg.
            const float next = to + std::clamp(ringR - to, -0.6f * stride, 0.6f * stride);
            float s2 = 0.0f;
            float c2 = 1.0f;
            rideSinCos(2.0f * turnBy, s2, c2);
            s2 *= static_cast<float>(way);
            const CellPos on = rideFightCell(tx + (ox * c2 - oy * s2) * next, ty + (ox * s2 + oy * c2) * next);
            if (riding_->straightClear(r, static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f, static_cast<float>(on.x) + 0.5f,
                                       static_cast<float>(on.y) + 0.5f)) {
                route.push_back(on);
            }
            r.way = static_cast<int8_t>(way);
            f.hasSpot = true;
            f.spot = route.back();
            f.fireCell = route.back();
            f.walk = 2;
            mover.walkTo(pos.x, pos.y, std::move(route));
            return;
        }
    }
    // Hemmed in: it stands and shoots, and looks again when it next thinks.
    if (mover.arrived()) {
        f.walk = 0;
    }
}

// Straight away from the enemies near it, bending round what is in the way. False when it is hemmed in.
bool FighterSystem::rideAway(Entity pawn, Fighter& f) {
    entt::registry& reg = things_.registry();
    Mover& mover = reg.get<Mover>(pawn);
    const Position& pos = reg.get<Position>(pawn);
    const Rider& r = reg.get<Rider>(pawn);
    float ax = 0.0f;
    float ay = 0.0f;
    float nearest = 1.0e9f;
    for (const KnownEnemy& k : f.known) {
        const PawnInfo* p = info(k.pawn);
        if (p == nullptr || !p->able) {
            continue;
        }
        const float d = std::max(1.0f, rideFightDist(k.x, k.y, pos.x, pos.y));
        ax += (pos.x - k.x) / (d * d);
        ay += (pos.y - k.y) / (d * d);
        nearest = std::min(nearest, d);
    }
    const float len = std::sqrt(ax * ax + ay * ay);
    if (len < 1.0e-5f || nearest > 60.0f) {
        if (f.walk != 0 || !mover.arrived()) {
            stop(pawn, f);  // far enough
        }
        return true;
    }
    // On its way out already, or a way out is being looked for (never the old way in).
    const bool out = f.hasSpot && (static_cast<float>(f.spot.x) + 0.5f - pos.x) * ax + (static_cast<float>(f.spot.y) + 0.5f - pos.y) * ay > 0.0f;
    if (out) {
        rideRoute(pawn, f);
        // A short leg (the map's edge or a wall cuts it off) is ridden to half its length before the next is picked.
        const float leg = rideFightDist(mover.fromX, mover.fromY, static_cast<float>(f.spot.x) + 0.5f, static_cast<float>(f.spot.y) + 0.5f);
        if (f.walk == 1 || (f.walk == 2 && !mover.gaveUp && rideFightLeft(mover, pos.x, pos.y) > std::min(6.0f, 0.5f * leg))) {
            return true;
        }
    }
    // The way it was on (or waits for) is dropped only once there is a way out: hemmed in, the way past them that rideTo asked
    // for would otherwise be cancelled every step, and it would stand waiting for it for good.
    const auto drop = [&] {
        if (f.walk == 1) {
            pathfinder_.cancel(f.path);
            f.path = PathTicket{};
        }
        mover.gaveUp = false;
        f.hasSpot = true;
    };
    ax /= len;
    ay /= len;
    static constexpr float kBends[7] = {0.0f, 0.4f, -0.4f, 0.8f, -0.8f, 1.2f, -1.2f};
    const float w = static_cast<float>(map_.width()) - 1.0f;
    const float h = static_cast<float>(map_.height()) - 1.0f;
    for (const float far : {riding_->rules().breakAway, 0.5f * riding_->rules().breakAway}) {
        for (const float bend : kBends) {
            float s = 0.0f;
            float c = 1.0f;
            rideSinCos(bend, s, c);
            const CellPos cell = rideFightCell(std::clamp(pos.x + (ax * c - ay * s) * far, 1.0f, w), std::clamp(pos.y + (ax * s + ay * c) * far, 1.0f, h));
            const float cx = static_cast<float>(cell.x) + 0.5f;
            const float cy = static_cast<float>(cell.y) + 0.5f;
            // Really away from them: with its back to the map's edge a way along it can lead back towards them, and it rode to
            // and fro on the spot, a new way every step.
            if (rideFightDist(cx, cy, pos.x, pos.y) < 4.0f || (cx - pos.x) * ax + (cy - pos.y) * ay <= 0.0f || !riding_->straightClear(r, pos.x, pos.y, cx, cy)) {
                continue;
            }
            drop();
            f.spot = cell;
            f.fireCell = cell;
            f.walk = 2;
            mover.walkTo(pos.x, pos.y, std::vector<CellPos>{cell});
            return true;
        }
    }
    // Nothing straight: the pathfinder's way to somewhere on that side.
    for (const float bend : kBends) {
        float s = 0.0f;
        float c = 1.0f;
        rideSinCos(bend, s, c);
        const float far = riding_->rules().breakAway;
        const CellPos cell = rideFightCell(std::clamp(pos.x + (ax * c - ay * s) * far, 1.0f, w), std::clamp(pos.y + (ax * s + ay * c) * far, 1.0f, h));
        const float cx = static_cast<float>(cell.x) + 0.5f;
        const float cy = static_cast<float>(cell.y) + 0.5f;
        if (rideFightDist(cx, cy, pos.x, pos.y) < 8.0f || (cx - pos.x) * ax + (cy - pos.y) * ay <= 0.0f || !riding_->openCell(cell) ||
            !map_.regions().canReach(cellOf(pos), cell)) {
            continue;
        }
        drop();
        f.spot = cell;
        f.fireCell = cell;
        f.path = pathfinder_.request(cellOf(pos), cell);
        f.walk = 1;
        return true;
    }
    return false;
}

// A shot from the saddle, whenever the gun is ready, the target shows and it is not behind the rider's back.
void FighterSystem::rideShoot(Entity pawn, Fighter& f) {
    entt::registry& reg = things_.registry();
    const Shooter* shooter = reg.try_get<Shooter>(pawn);
    const ShotPhase phase = shooter != nullptr ? shooter->phase : ShotPhase::Ready;
    const Position& pos = reg.get<Position>(pawn);
    const PawnInfo* target = info(f.target);
    f.canFire = false;
    if (riding_->boarding(pawn)) {
        return;  // climbing up
    }
    if (target == nullptr || !(target->able || f.forcedTarget == target->pawn) || panicked(pawn, f)) {
        return;
    }
    const float range = riding_->range(pawn);
    const float d = rideFightDist(pos.x, pos.y, target->x, target->y);
    Rider& r = reg.get<Rider>(pawn);
    if (!riding_->shootsOwnGun(pawn)) {
        // A gun truck's driver lays the truck's gun; it fires while the target shows.
        if (range <= 0.0f || d > range || now() < f.reactUntil) {
            return;
        }
        float muzzle = 0.0f;
        float aim = 0.0f;
        combat_.shotHeights(target->pawn, target->stance, muzzle, aim);
        r.gunOn = true;
        r.gunX = target->x;
        r.gunY = target->y;
        r.gunZ = map_.heightAt(target->x, target->y) + aim;
        if (!target->turret) {  // ahead of one on the move
            combat_.leadPointFrom(pos.x, pos.y, riding_->mountedGun(pawn), target->pawn, 1.0f, r.gunX, r.gunY, r.gunZ);
        }
        ++sightChecks_;
        const Viewpoint eye{pos.x, pos.y, 0, Stance::Standing};
        const Viewpoint them{target->x, target->y, target->level, target->able ? Stance::Standing : target->stance, target->lift};
        r.trigger = map_.cover().lineOfSight(eye, them) && !friendInLine(pawn, pos.x, pos.y, 0, Stance::Standing, *target);
        f.canFire = r.trigger;
        return;
    }
    if (phase == ShotPhase::Aiming) {
        if (shooter->target != kNoEntity) {
            const PawnInfo* aimedAt = info(shooter->target);
            if (aimedAt != nullptr && (!riding_->inArc(pawn, aimedAt->x, aimedAt->y) ||
                                       friendInLine(pawn, pos.x, pos.y, pos.level, Stance::Standing, *aimedAt))) {
                combat_.cancelAim(pawn);  // it has ridden past, or a friend came between
            }
        }
        return;
    }
    if (phase != ShotPhase::Ready) {
        return;
    }
    chooseWeapon(pawn, f);
    if (range <= 0.0f || d > range || now() < f.reactUntil || !riding_->inArc(pawn, target->x, target->y) || combat_.switching(pawn)) {
        return;
    }
    ++sightChecks_;
    const Viewpoint eye{pos.x, pos.y, pos.level, Stance::Standing};
    const Viewpoint them{target->x, target->y, target->level, target->able ? Stance::Standing : target->stance, target->lift};
    if (!map_.cover().lineOfSight(eye, them) || !shotClearsGround(pawn, pos.x, pos.y, pos.level, Stance::Standing, *target) ||
        friendInLine(pawn, pos.x, pos.y, pos.level, Stance::Standing, *target)) {
        return;
    }
    f.canFire = true;
    combat_.setStance(pawn, Stance::Standing);
    fireAt(pawn, *target);
}

}  // namespace colony
