// Fighters that run on walls (docs/design/wall-running.md "How one fights"): when they take to the walls, whom they leap at from there, and
// when they go back up. The running itself is WallRunSystem's.
#include "ColonySim/Fighters.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hunter.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Things.h"
#include "ColonySim/WallRun.h"

#include <cmath>

namespace colony {

namespace {

constexpr float kWallFightNear = 2.4f;  // metres: an enemy this close it fights where it stands
constexpr float kWallFightFar = 4.0f;   // a place further off than this it may go to over the walls

float wallFightDist(float ax, float ay, float bx, float by) { return std::sqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)); }

}  // namespace

bool FighterSystem::wallStep(Entity pawn, Fighter& f) {
    if (walls_->specOf(pawn) == nullptr) {
        return false;
    }
    entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(pawn);
    const bool up = walls_->running(pawn);
    if (!up && (f.drafted || f.onJob || factionOf(pawn) == kPlayerFaction || f.alert != Alert::Alerted || f.mode == FightMode::Shelter ||
                f.mode == FightMode::Rescue || f.forcedBuilding != kNoEntity || now() < f.panicUntil || pos.level != 0)) {
        return false;
    }
    if (up) {
        if (f.walk != 0 || f.hasSpot) {
            stop(pawn, f);
            f.hasSpot = false;
        }
        f.canFire = false;
        if (now() >= f.nextPlan) {
            f.nextPlan = now() + rules_.planEvery;
            if (const Hunter* h = reg.try_get<Hunter>(pawn); h == nullptr || h->phase == HuntPhase::Strike) {
                ridePlan(pawn, f);
            }
        }
    }
    const Hunter* hunter = reg.try_get<Hunter>(pawn);
    const bool stalks = hunter != nullptr && hunter->phase != HuntPhase::Strike && hunter->hasLair;
    const PawnInfo* target = f.mode == FightMode::Fight && !stalks ? info(f.target) : nullptr;
    bool goes = false;
    if (target != nullptr) {
        const float d = wallFightDist(pos.x, pos.y, target->x, target->y);
        const WallRunner* was = walls_->of(pawn);
        if (up) {
            goes = walls_->chase(pawn, target->pawn);
        } else if (melee_ == nullptr || melee_->winding(pawn)) {
            return false;
        } else if (d > kWallFightNear) {
            goes = walls_->chase(pawn, target->pawn);
        } else if (was == nullptr || was->perchAt == 0) {
            reg.get_or_emplace<WallRunner>(pawn).perchAt = now() + walls_->specOf(pawn)->staySteps;
        } else if (now() >= was->perchAt) {
            // Long enough at arm's length: back up the nearest thing, and at them again from there.
            reg.get<WallRunner>(pawn).perchAt = now() + 60;
            goes = walls_->perch(pawn, target->pawn);
        }
    } else {
        CellPos to{0, 0, 0};
        bool somewhere = false;
        if (stalks) {
            to = hunter->lair;
            somewhere = true;
        } else if (f.hasGoal) {
            to = f.goal;
            somewhere = true;
        }
        const float x = static_cast<float>(to.x) + 0.5f;
        const float y = static_cast<float>(to.y) + 0.5f;
        if (somewhere && to.level == 0 && (up || wallFightDist(pos.x, pos.y, x, y) > kWallFightFar)) {
            goes = walls_->go(pawn, x, y);
        }
    }
    if (!up && goes) {
        stop(pawn, f);
        f.hasSpot = false;
        f.canFire = false;
        combat_.cancelAim(pawn);
        ++wallRuns_;
        return true;
    }
    return up;  // with nowhere to go it runs out its way, and comes down at the end of it
}

}  // namespace colony
