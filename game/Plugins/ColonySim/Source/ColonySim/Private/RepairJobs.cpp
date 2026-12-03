// Repairing buildings (docs/design/construction.md "Repair"; RimWorld's WorkGiver_Repair and JobDriver_Repair): a
// constructor walks beside a damaged building and puts its hit points back, one at a time. No materials.
#include "ColonySim/Clock.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Things.h"

#include <algorithm>

namespace colony {

namespace {

// RimWorld's JobDriver_Repair: 80 ticks of warm-up, then a hit point every 20 ticks, the countdown going down by
// ConstructionSpeed x 1.7 a tick.
constexpr double kRepairWarmupTicks = 80.0;
constexpr double kRepairTicksPerHitPoint = 20.0;
constexpr double kRepairSpeedPerTick = 1.7;

}  // namespace

bool JobSystem::wantsRepair(Entity building) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(building) || !reg.all_of<Footprint, Position>(building) || reg.all_of<ConstructionSite>(building) ||
        reg.all_of<NoRepair>(building) || reg.all_of<MarkedForDeconstruct>(building) || reg.all_of<Burning>(building)) {
        return false;
    }
    const HitPoints* hp = reg.try_get<HitPoints>(building);
    return hp != nullptr && hp->max > 0 && hp->current > 0 && hp->current < hp->max;
}

bool JobSystem::failCheckRepair(Entity pawn, Job& job, std::string& why) {
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    if (!wantsRepair(job.thing)) {
        why = "the building doesn't need repairing";
        return false;
    }
    return true;
}

// job.progress counts RimWorld ticks of work: the warm-up first, then a hit point for every 20.
JobSystem::StepResult JobSystem::repairWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (cellOf(reg.get<Position>(pawn)) != job.cell) {
        why = "the pawn left its place beside the building";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        job.walk = 2;
        pawnDid(pawn, PawnAction::Repair, job.thing);
    }
    const double ticks = 1.0 / rimWorldTicksToSeconds(1.0);  // RimWorld ticks in one game second
    job.progress += static_cast<float>(ticks * kRepairSpeedPerTick * constructionSpeed(pawn));
    learnSkill(pawn, "Construction", gather_.constructionXpPerSecond * gather_.constructionSpeed);
    HitPoints& hp = reg.get<HitPoints>(job.thing);
    while (job.progress >= static_cast<float>(kRepairWarmupTicks) && hp.current < hp.max) {
        job.progress -= static_cast<float>(kRepairTicksPerHitPoint);
        ++hp.current;
    }
    return hp.current >= hp.max ? StepResult::Next : StepResult::Running;
}

}  // namespace colony
