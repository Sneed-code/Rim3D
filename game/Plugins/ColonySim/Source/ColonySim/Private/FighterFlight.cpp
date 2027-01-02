// Fighters on their own wings (docs/design/flight.md "How a flyer fights"): when they take to the air and come down, the circling,
// and which attack comes next. The flying itself and what an attack does are FlightSystem's.
#include "ColonySim/Fighters.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flight.h"
#include "ColonySim/FlightPose.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hold.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace colony {

namespace {

constexpr float kFlyFightNear = 5.0f;      // metres: an enemy this close it fights where it stands, unless it runs
constexpr float kFlyFightFar = 15.0f;      // further than this from where it is going, it flies
constexpr float kFlyFightLine = 0.6f;      // radians off its heading at which it goes into its dive
constexpr float kFlyFightOut = 28.0f;      // metres it draws off to for the next run
constexpr float kFlyFightLandNear = 24.0f; // from what it has come to carry off it starts down
constexpr float kFlyFightStoneFalls = 45.0f;  // steps, about, from its height
constexpr int64_t kFlyFightRunMost = 420;  // steps it tries for one attack before it thinks of another
constexpr int kFlyFightLooks = 600;        // steps it circles with nobody to fight and nowhere to go before it comes down

float flyFightDist(float ax, float ay, float bx, float by) { return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)); }

float flyFightAngle(float yaw, float dx, float dy) {
    const float along = dx * std::cos(yaw) + dy * std::sin(yaw);
    const float across = -dx * std::sin(yaw) + dy * std::cos(yaw);
    return std::fabs(std::atan2(across, along));
}

// One that keeps a place (a nest) goes only for who comes within its leash of it, and lets the rest of the map be.
bool flyFightKeeps(const Fighter& f, float x, float y) {
    return f.leash <= 0.0f || flyFightDist(x, y, static_cast<float>(f.anchor.x) + 0.5f, static_cast<float>(f.anchor.y) + 0.5f) <= f.leash;
}

// A number from 0 to 1 that stays the same until its next attack.
float flyFightRoll(Entity pawn, uint32_t attacks, uint64_t salt) {
    const uint64_t roll = splitMix64((static_cast<uint64_t>(entt::to_integral(pawn)) << 32) ^ (static_cast<uint64_t>(attacks) * 0x9E3779B9ULL) ^ salt);
    return static_cast<float>(roll % 10000U) / 10000.0f;
}

}  // namespace

bool FighterSystem::flyStep(Entity pawn, Fighter& f) {
    const FlightSpec* spec = flight_->specOf(pawn);
    if (spec == nullptr) {
        return false;
    }
    entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(pawn);
    const Flight* wing = flight_->of(pawn);
    const Raider* raider = reg.try_get<Raider>(pawn);
    if (wing != nullptr && wing->phase == FlightPhase::Ground && flight_->gripping(pawn)) {
        stop(pawn, f);  // over whom it has taken, until its feet have their hold
        f.hasSpot = false;
        f.canFire = false;
        return true;
    }
    if (wing != nullptr && wing->phase == FlightPhase::Ground && wing->prey != kNoEntity && (raider == nullptr || raider->loot == kNoEntity)) {
        // Somebody in its arms: up and away with them, or down with them again when it can't.
        if (!flight_->takeOff(pawn, pos.x + 40.0f * std::cos(wing->yaw), pos.y + 40.0f * std::sin(wing->yaw))) {
            flight_->putDown(pawn);
        }
        stop(pawn, f);
        f.hasSpot = false;
        f.canFire = false;
        return true;
    }
    if (wing == nullptr || wing->phase == FlightPhase::Ground) {
        if (!flight_->canFly(pawn)) {
            return false;  // a wing gone or broken: it fights on foot like anyone
        }
        // Its owner says where one of the colony's stands; and one nobody has roused keeps its feet on the ground.
        if (f.drafted || f.defending || f.onJob || factionOf(pawn) == kPlayerFaction || f.alert != Alert::Alerted || f.mode == FightMode::Shelter ||
            f.mode == FightMode::Rescue || f.forcedBuilding != kNoEntity || now() < f.panicUntil || (melee_ != nullptr && !melee_->ready(pawn))) {
            return false;
        }
        if (!spec->holds() && raider != nullptr && raider->loot != kNoEntity) {
            return false;  // its arms are full, and its feet hold nothing: it walks off with what it took
        }
        const float breath = wing != nullptr ? wing->stamina : 1.0f;
        float toX = pos.x;
        float toY = pos.y;
        bool up = false;
        const auto headFor = [&](float x, float y, float over) {
            toX = x;
            toY = y;
            up = flyFightDist(pos.x, pos.y, x, y) > over;
        };
        if (f.mode == FightMode::Flee) {
            // A guest or a townsman going about its day walks to any place on this map it can walk to; it flies off over the edge.
            const bool edge = f.goal.x <= 0 || f.goal.y <= 0 || f.goal.x >= map_.width() - 1 || f.goal.y >= map_.height() - 1;
            const bool walks = !edge && reg.all_of<Visitor>(pawn) && map_.regions().canWalk(cellOf(pos), f.goal);
            if (!walks && f.hasGoal && breath > flight_->rules().tired * 1.3f) {
                headFor(static_cast<float>(f.goal.x) + 0.5f, static_cast<float>(f.goal.y) + 0.5f, 6.0f);
            }
        } else if (breath >= flight_->rules().rested) {
            const PawnInfo* target = info(f.target);
            if (f.mode == FightMode::Fight && target != nullptr && flyFightKeeps(f, target->x, target->y) && flyArmed(pawn, *spec)) {
                headFor(target->x, target->y, kFlyFightNear);
            } else if (f.hasGoal) {
                headFor(static_cast<float>(f.goal.x) + 0.5f, static_cast<float>(f.goal.y) + 0.5f, kFlyFightFar);
            }
        }
        if (!up || !flight_->takeOff(pawn, toX, toY)) {
            return false;
        }
        stop(pawn, f);
        f.hasSpot = false;
        f.canFire = false;
        return true;
    }

    // In the air.
    if (f.walk != 0 || f.hasSpot) {
        stop(pawn, f);
        f.hasSpot = false;
    }
    if (f.mode == FightMode::Fight && now() >= f.nextPlan) {
        f.nextPlan = now() + rules_.planEvery;
        ridePlan(pawn, f);
    }
    wing = flight_->of(pawn);
    if (wing->phase == FlightPhase::TakeOff || wing->phase == FlightPhase::Dive || wing->phase == FlightPhase::PullOut || wing->phase == FlightPhase::Land) {
        return true;
    }
    const bool keeps = raider != nullptr && raider->loot != kNoEntity;
    if (wing->prey != kNoEntity && !keeps) {
        // Somebody hangs from its feet: straight on and up with them.
        flight_->flyTo(pawn, pos.x + 40.0f * std::cos(wing->yaw), pos.y + 40.0f * std::sin(wing->yaw), flight_->rules().dropHeight + 6.0f);
        return true;
    }
    if (f.drafted || f.defending || f.mode == FightMode::Shelter || f.mode == FightMode::Rescue || f.forcedBuilding != kNoEntity) {
        flight_->land(pawn, pos.x, pos.y);
        return true;
    }
    if (f.mode == FightMode::Flee) {
        if (f.hasGoal) {
            const float x = static_cast<float>(f.goal.x) + 0.5f;
            const float y = static_cast<float>(f.goal.y) + 0.5f;
            // Home to a nest on this map, it comes down there; else it flies on, out over the edge.
            const bool edge = f.goal.x <= 0 || f.goal.y <= 0 || f.goal.x >= map_.width() - 1 || f.goal.y >= map_.height() - 1;
            if (edge || flyFightDist(pos.x, pos.y, x, y) > kFlyFightLandNear || !flight_->land(pawn, x, y, f.goal.level)) {
                flight_->flyTo(pawn, x, y, spec->cruiseHeight * (keeps ? 0.6f : 1.2f));
            }
        }
        return true;
    }
    if (f.mode == FightMode::Seize) {
        float x = static_cast<float>(f.goal.x) + 0.5f;
        float y = static_cast<float>(f.goal.y) + 0.5f;
        if (raider != nullptr && raider->goalThing != kNoEntity && things_.spawned(raider->goalThing)) {
            const Position& at = reg.get<Position>(raider->goalThing);
            x = at.x;
            y = at.y;
        }
        if (flyFightDist(pos.x, pos.y, x, y) > kFlyFightLandNear || !flight_->land(pawn, x, y)) {
            flight_->flyTo(pawn, x, y, spec->cruiseHeight * 0.7f);
        }
        return true;
    }
    if (wing->stamina < flight_->rules().tired && flyRest(pawn)) {
        combat_.cancelAim(pawn);
        return true;
    }
    flyFight(pawn, f, *wing, *spec);
    return true;
}

// Down to get its breath back, as far from its enemies as it can find near by.
bool FighterSystem::flyRest(Entity pawn) {
    const Position pos = things_.registry().get<Position>(pawn);
    const Fighter& f = things_.registry().get<Fighter>(pawn);
    if (f.hasGoal && f.goal.level != 0) {
        // One that keeps a nest up on a rock rests there, not on the ground far below.
        const float x = static_cast<float>(f.goal.x) + 0.5f;
        const float y = static_cast<float>(f.goal.y) + 0.5f;
        if (flyFightDist(pos.x, pos.y, x, y) <= kFlyFightLandNear) {
            return flight_->land(pawn, x, y, f.goal.level);
        }
        flight_->flyTo(pawn, x, y, 6.0f);
        return true;
    }
    float bestScore = -1.0e9f;
    float bestX = pos.x;
    float bestY = pos.y;
    for (int i = 0; i < 24; ++i) {
        const float a = 0.785398f * static_cast<float>(i % 8);
        const float r = 10.0f + 12.0f * static_cast<float>(i / 8);
        const float x = pos.x + r * std::cos(a);
        const float y = pos.y + r * std::sin(a);
        if (x < 6.0f || y < 6.0f || x > static_cast<float>(map_.width()) - 6.0f || y > static_cast<float>(map_.height()) - 6.0f) {
            continue;
        }
        float nearest = 60.0f;
        for (const KnownEnemy& k : f.known) {
            nearest = std::min(nearest, flyFightDist(x, y, k.x, k.y));
        }
        const float score = std::min(nearest, flight_->rules().landClear * 2.0f) - 0.35f * r;
        if (score > bestScore) {
            bestScore = score;
            bestX = x;
            bestY = y;
        }
    }
    return flight_->land(pawn, bestX, bestY);
}

// Whether it can hurt anyone from the air: with talons, a weapon in its hands or a stone to drop.
bool FighterSystem::flyArmed(Entity pawn, const FlightSpec& spec) const {
    DefId type;
    float power = 0.0f;
    float penetration = 0.0f;
    const Flight* wing = flight_->of(pawn);
    return spec.talons || weaponRange(pawn) > 0.0f || (melee_ != nullptr && melee_->passingBlow(pawn, type, power, penetration)) ||
           (wing != nullptr ? wing->stones : spec.stones) > 0;
}

void FighterSystem::flyFight(Entity pawn, Fighter& f, const Flight& flight, const FlightSpec& spec) {
    const Position pos = things_.registry().get<Position>(pawn);
    // No two hold the same height or ring, so a flock doesn't fly through itself.
    const float own = flyFightRoll(pawn, 0U, 0x51ULL);
    const float height = spec.cruiseHeight * (0.75f + 0.5f * own);
    const float radius = spec.circleRadius * (0.85f + 0.4f * own);
    f.canFire = false;
    const PawnInfo* target = info(f.target);
    // Whoever has just lost their footing or their balance near by is easier prey than whom it was after.
    float nearest = radius * 2.0f;
    for (const KnownEnemy& k : f.known) {
        const PawnInfo* p = info(k.pawn);
        if (p == nullptr || !p->able || p->turret || p->animal || !flight_->open(k.pawn) || !flyFightKeeps(f, p->x, p->y)) {
            continue;
        }
        if (const float away = flyFightDist(pos.x, pos.y, p->x, p->y); away < nearest) {
            nearest = away;
            target = p;
        }
    }
    if (target == nullptr || !flyFightKeeps(f, target->x, target->y)) {
        if (f.hasGoal) {
            const float gx = static_cast<float>(f.goal.x) + 0.5f;
            const float gy = static_cast<float>(f.goal.y) + 0.5f;
            if (flyFightDist(pos.x, pos.y, gx, gy) > radius * 1.6f) {
                flight_->flyTo(pawn, gx, gy, height);
            } else {
                flight_->circle(pawn, gx, gy, height, radius);
            }
        } else if (flight.phase != FlightPhase::Circle) {
            flight_->circle(pawn, pos.x, pos.y, height, radius);  // round the place where it lost them, not round itself as it goes
        } else if (flight.step > kFlyFightLooks) {
            flight_->land(pawn, flight.goalX, flight.goalY);  // nobody to be seen: down again
        }
        return;
    }
    const float dx = target->x - pos.x;
    const float dy = target->y - pos.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    const float range = weaponRange(pawn);
    if (range > 0.0f) {
        flyShoot(pawn, f, *target);
    }
    if (d > radius * 2.2f) {
        flight_->flyTo(pawn, target->x, target->y, height);
        return;
    }
    const bool may = (target->level == 0 || target->level == f.goal.level) && now() >= flight.readyAt && now() >= f.reactUntil && !panicked(pawn, f) &&
                     flight.stamina > flight_->rules().tired * 1.4f && flight_->hunters(target->pawn) < flight_->rules().preyMost;
    if (!may || (range > 0.0f && flyFightRoll(pawn, flight.attacks, 0xB0ULL) < 0.7f && target->able)) {
        const Shooter* shooter = things_.registry().try_get<Shooter>(pawn);
        if (range > 0.0f && shooter != nullptr && (shooter->phase == ShotPhase::Aiming || shooter->phase == ShotPhase::Firing)) {
            // On its run with the weapon up: past them on the side it is already going, so that they stay before its chest.
            const float across = -dx * std::sin(flight.yaw) + dy * std::cos(flight.yaw);
            const float side = (across > 0.0f ? 1.0f : -1.0f) * radius * 0.4f / std::max(1.0f, d);
            flight_->flyTo(pawn, target->x + dy * side + dx * 0.5f, target->y - dx * side + dy * 0.5f, height * 0.9f);
        } else {
            flyAbout(pawn, flight, spec, target->x, target->y);
        }
        return;
    }
    // Which attack: drawn anew after each one, and again when a run comes to nothing.
    const uint64_t again = static_cast<uint64_t>((now() - flight.readyAt) / kFlyFightRunMost);
    const float roll = flyFightRoll(pawn, flight.attacks, 0xA7ULL + again * 31U);
    DefId type;
    float power = 0.0f;
    float penetration = 0.0f;
    const bool armed = range <= 0.0f && melee_ != nullptr && melee_->passingBlow(pawn, type, power, penetration);
    // Only one that is down or off balance can be snatched up, and then that is what it goes for.
    const bool lifts = spec.holds() && target->able && !target->turret && f.alert == Alert::Alerted && flight_->open(target->pawn);
    FlightAttack attack = FlightAttack::Talons;
    if (lifts && roll < 0.85f) {
        if (spec.arms && d < kFlyFightLandNear) {
            // Down beside them, with nothing in the way of its arms.
            if (flight_->fetch(pawn, target->pawn)) {
                combat_.cancelAim(pawn);
                return;
            }
        }
        attack = FlightAttack::Grab;
    } else if (flight.stones > 0 && roll < 0.27f && target->able) {
        attack = FlightAttack::Stones;
    } else if (armed && roll < 0.75f) {
        attack = FlightAttack::Weapon;
    } else if (!spec.talons) {
        // A person's feet are no weapon: the blade again, or the last stones, or down to fight on foot.
        if (!armed && (flight.stones <= 0 || !target->able)) {
            if (range > 0.0f || !flyRest(pawn)) {
                flyAbout(pawn, flight, spec, target->x, target->y);
            }
            return;
        }
        attack = armed ? FlightAttack::Weapon : FlightAttack::Stones;
    }
    if (attack == FlightAttack::Grab && spec.arms) {
        flight_->flyTo(pawn, target->x, target->y, height * 0.7f);
        return;
    }
    const float off = flyFightAngle(flight.yaw, dx, dy);
    if (attack == FlightAttack::Stones) {
        // Over them in a straight line, letting go when what it lets go would strike.
        if (off < 1.4f || d > kFlyFightOut) {
            // Whoever walks is somewhere else by the time a stone is down.
            const Mover* walks = things_.registry().try_get<Mover>(target->pawn);
            const float toX = dx + (walks != nullptr ? walks->vx * kFlyFightStoneFalls : 0.0f);
            const float toY = dy + (walks != nullptr ? walks->vy * kFlyFightStoneFalls : 0.0f);
            // It steers past the line to them by as much as it is still off it, or it would come round too late and pass beside them.
            const float line = std::max(1.0f, flyFightDist(0.0f, 0.0f, toX, toY));
            const float wayX = 2.0f * toX / line - std::cos(flight.yaw);
            const float wayY = 2.0f * toY / line - std::sin(flight.yaw);
            flight_->flyTo(pawn, pos.x + wayX * (line + 25.0f), pos.y + wayY * (line + 25.0f), height * 0.85f);
        } else {
            flight_->flyTo(pawn, pos.x + 30.0f * std::cos(flight.yaw), pos.y + 30.0f * std::sin(flight.yaw), height);
        }
        if (flyRng_ != nullptr) {
            flight_->dropStone(pawn, target->pawn, *flyRng_);
        }
        return;
    }
    // One on its feet is taken from where it isn't looking, when there is time for that: any other near by whose back is already
    // turned to it as it comes along will do as well.
    if (target->able && !target->turret && attack != FlightAttack::Grab && flyUnseen(pawn, f, flight, attack)) {
        combat_.cancelAim(pawn);
        return;
    }
    if (target->able && !target->turret && flyRound(pawn, f, flight, *target, height)) {
        return;
    }
    if (off <= kFlyFightLine && (flight_->dive(pawn, target->pawn, attack) || (attack == FlightAttack::Grab && flight_->dive(pawn, target->pawn, FlightAttack::Talons)))) {
        combat_.cancelAim(pawn);
        return;
    }
    if ((off > 1.5707963f && d < kFlyFightOut) || (off <= 1.5707963f && d < flight.lift * 1.2f)) {
        // Off and away first, for the room a dive takes.
        flight_->flyTo(pawn, pos.x + 30.0f * std::cos(flight.yaw), pos.y + 30.0f * std::sin(flight.yaw), height);
        return;
    }
    flight_->flyTo(pawn, target->x, target->y, height);
}

// About somebody as crows are about a hawk: never an even ring, but from one place round or over them to the next, higher and lower,
// each flyer in its own time. The places come from the clock and who it is, so nothing has to be remembered.
void FighterSystem::flyAbout(Entity pawn, const Flight& flight, const FlightSpec& spec, float x, float y) {
    const FlightRules& r = flight_->rules();
    const int64_t shift = static_cast<int64_t>(flyFightRoll(pawn, 0U, 0xC1ULL) * static_cast<float>(r.crowSteps));
    const uint32_t leg = static_cast<uint32_t>((now() + shift) / r.crowSteps);
    const float bearing = 6.2831853f * flyFightRoll(pawn, leg, 0xC2ULL);
    const float out = spec.circleRadius * (r.crowNear + (r.crowFar - r.crowNear) * flyFightRoll(pawn, leg, 0xC3ULL));
    const float up = spec.cruiseHeight * (r.crowLow + (r.crowHigh - r.crowLow) * flyFightRoll(pawn, leg, 0xC4ULL));
    float toX = std::clamp(x + out * std::cos(bearing), 4.0f, static_cast<float>(map_.width()) - 4.0f);
    float toY = std::clamp(y + out * std::sin(bearing), 4.0f, static_cast<float>(map_.height()) - 4.0f);
    const Position& pos = things_.registry().get<Position>(pawn);
    if (flyFightDist(pos.x, pos.y, toX, toY) < 6.0f) {
        toX = pos.x + 20.0f * std::cos(flight.yaw);  // there already: straight on until the next
        toY = pos.y + 20.0f * std::sin(flight.yaw);
    }
    flight_->flyTo(pawn, toX, toY, up, spec.glideSpeed * (0.9f + 0.3f * flyFightRoll(pawn, leg, 0xC5ULL)));
}

// What it wants to come from this time, radians off the way they face: behind them, their side, or 0 for wherever it is.
float FighterSystem::flyNeed(Entity pawn, const Flight& flight) const {
    const FlightRules& r = flight_->rules();
    const float roll = flyFightRoll(pawn, flight.attacks, 0xD1ULL);
    return roll < r.behindShare ? r.behindFrom : (roll < r.behindShare + r.flankShare ? r.flankFrom : 0.0f);
}

// Straight down on somebody before it who looks the other way. False when there is nobody like that.
bool FighterSystem::flyUnseen(Entity pawn, const Fighter& f, const Flight& flight, FlightAttack attack) {
    const float need = flyNeed(pawn, flight);
    if (need <= 0.0f) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(pawn);
    const PawnInfo* best = nullptr;
    float bestOff = kFlyFightLine;
    for (const KnownEnemy& k : f.known) {
        const PawnInfo* p = info(k.pawn);
        if (p == nullptr || !p->able || p->turret || p->animal || p->level != 0 || !flyFightKeeps(f, p->x, p->y)) {
            continue;
        }
        const float off = flyFightAngle(flight.yaw, p->x - pos.x, p->y - pos.y);
        const float d = flyFightDist(pos.x, pos.y, p->x, p->y);
        if (off >= bestOff || d < flight.lift * 1.05f || d > flight.lift * 3.0f) {
            continue;
        }
        const Posture* them = reg.try_get<Posture>(k.pawn);
        if (them != nullptr && flyFightAngle(std::atan2(them->facingY, them->facingX), pos.x - p->x, pos.y - p->y) >= need && flight_->hunters(k.pawn) < flight_->rules().preyMost) {
            best = p;
            bestOff = off;
        }
    }
    return best != nullptr && flight_->dive(pawn, best->pawn, attack);
}

// On its way round to their side or their back before it dives (flight.md "Round behind them"). False when it is where it wants to
// come from, wants to come as it is, or has tried for long enough.
bool FighterSystem::flyRound(Entity pawn, const Fighter& f, const Flight& flight, const PawnInfo& target, float height) {
    const FlightRules& r = flight_->rules();
    const float need = flyNeed(pawn, flight);
    const Posture* them = things_.registry().try_get<Posture>(target.pawn);
    if (need <= 0.0f || them == nullptr || now() - flight.readyAt >= r.roundSteps) {
        return false;
    }
    const Position& pos = things_.registry().get<Position>(pawn);
    const float d = flyFightDist(pos.x, pos.y, target.x, target.y);
    const float looks = std::atan2(them->facingY, them->facingX);
    const float here = std::atan2(pos.y - target.y, pos.x - target.x);
    const float run = std::max(16.0f, flight.lift * r.runOut);
    if (flyFightAngle(looks, pos.x - target.x, pos.y - target.y) >= need && d >= flight.lift * 1.15f) {
        return false;
    }
    // The way in: out of their sight, over as few of their friends as may be, and not far round.
    float bestScore = -1.0e9f;
    float bestTurn = 0.0f;
    for (int i = -8; i <= 8; ++i) {
        const float turn = 0.3926991f * static_cast<float>(i);
        const float a = here + turn;
        const float cx = std::cos(a);
        const float cy = std::sin(a);
        const float ex = target.x + run * cx;
        const float ey = target.y + run * cy;
        if (flyFightAngle(looks, cx, cy) < need + 0.15f || ex < 4.0f || ey < 4.0f || ex > static_cast<float>(map_.width()) - 4.0f ||
            ey > static_cast<float>(map_.height()) - 4.0f) {
            continue;
        }
        float under = 0.0f;
        for (const KnownEnemy& k : f.known) {
            under += k.pawn != target.pawn && flyFightDist(k.x, k.y, target.x + 0.5f * run * cx, target.y + 0.5f * run * cy) < 0.5f * run ? 1.0f : 0.0f;
        }
        const float score = -std::fabs(turn) - 0.25f * std::min(under, 6.0f);
        if (score > bestScore) {
            bestScore = score;
            bestTurn = turn;
        }
    }
    if (bestScore <= -1.0e9f) {
        return false;
    }
    // Round them at its run's length, a part of the way at a time, so that it never crosses before their eyes.
    const float next = here + std::clamp(bestTurn, -0.9f, 0.9f);
    flight_->flyTo(pawn, target.x + run * 1.1f * std::cos(next), target.y + run * 1.1f * std::sin(next), height);
    return true;
}

// Whom a flyer has its gun or bow up for now, for whoever draws it: it takes aim as soon as they come within its arms' reach and
// its weapon's, and holds it until they are behind it, not only for the moment of a shot.
FighterSystem::FlyAim FighterSystem::flyAim(Entity pawn) const {
    FlyAim aim;
    const Flight* wing = flight_->of(pawn);
    const entt::registry& reg = things_.registry();
    const Fighter* f = reg.try_get<Fighter>(pawn);
    const Shooter* shooter = reg.try_get<Shooter>(pawn);
    const Gear* gear = reg.try_get<Gear>(pawn);
    const Position* pos = reg.try_get<Position>(pawn);
    const float range = weaponRange(pawn);
    if (wing == nullptr || wing->phase == FlightPhase::Ground || wing->phase == FlightPhase::Dive || wing->phase == FlightPhase::Land || wing->prey != kNoEntity ||
        range <= 0.0f || f == nullptr || gear == nullptr || pos == nullptr || !reg.valid(gear->weapon) || f->mode == FightMode::Flee) {
        return aim;
    }
    const bool shoots = shooter != nullptr && (shooter->phase == ShotPhase::Aiming || shooter->phase == ShotPhase::Firing);
    const Entity target = shoots && shooter->target != kNoEntity ? shooter->target : f->target;
    if ((shooter != nullptr && shooter->phase == ShotPhase::Reloading) || !reg.valid(target) || !things_.spawned(target)) {
        return aim;
    }
    const Position* them = reg.try_get<Position>(target);
    if (them == nullptr) {
        return aim;
    }
    const float dx = them->x - pos->x;
    const float dy = them->y - pos->y;
    if (flyFightDist(0.0f, 0.0f, dx, dy) > range || flyFightAngle(wing->yaw, dx, dy) > flight_->rules().fireArc + (shoots ? 0.35f : 0.0f)) {
        return aim;
    }
    WeaponHold hold;
    if (!holdFor(defs_, reg.get<Thing>(gear->weapon).def, hold) || (hold.grip != HoldGrip::Bow && hold.grip != HoldGrip::Gun)) {
        return aim;  // a spear to throw is thrown by its own clip
    }
    aim.on = true;
    aim.kind = hold.grip == HoldGrip::Bow ? FlightAimKind::Bow : (hold.hands == 1 ? FlightAimKind::Pistol : FlightAimKind::Long);
    aim.x = dx;
    aim.y = dy;
    aim.z = map_.heightAt(them->x, them->y, them->level) + rideLift(reg, target) - wing->z;  // from chest to chest
    return aim;
}

// A bow on the wing: it draws while it circles and looses when nothing is in the way.
void FighterSystem::flyShoot(Entity pawn, Fighter& f, const PawnInfo& target) {
    entt::registry& reg = things_.registry();
    const Shooter* shooter = reg.try_get<Shooter>(pawn);
    const ShotPhase phase = shooter != nullptr ? shooter->phase : ShotPhase::Ready;
    const Flight* wing = flight_->of(pawn);
    const Position& pos = reg.get<Position>(pawn);
    const float off = wing != nullptr ? flyFightAngle(wing->yaw, target.x - pos.x, target.y - pos.y) : 0.0f;
    if (phase == ShotPhase::Aiming && off > flight_->rules().fireArc + 0.35f) {
        combat_.cancelAim(pawn);  // past them: its arms don't reach round behind its own wings
        return;
    }
    if (off > flight_->rules().fireArc) {
        return;
    }
    if (phase != ShotPhase::Ready || !(target.able || f.forcedTarget == target.pawn) || panicked(pawn, f) || combat_.switching(pawn) || now() < f.reactUntil) {
        return;
    }
    if (flyFightDist(pos.x, pos.y, target.x, target.y) > weaponRange(pawn)) {
        return;
    }
    ++sightChecks_;
    const Viewpoint eye{pos.x, pos.y, pos.level, Stance::Standing, wing != nullptr ? wing->lift : 0.0f};
    const Viewpoint them{target.x, target.y, target.level, target.able ? Stance::Standing : target.stance, target.lift};
    if (!map_.cover().lineOfSight(eye, them) || friendInLine(pawn, pos.x, pos.y, pos.level, Stance::Standing, target)) {
        return;
    }
    f.canFire = true;
    combat_.setStance(pawn, Stance::Standing);
    fireAt(pawn, target);
}

}  // namespace colony
