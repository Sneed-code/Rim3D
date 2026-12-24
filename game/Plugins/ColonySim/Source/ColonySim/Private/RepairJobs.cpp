// Repairing buildings (docs/design/construction.md "Repair"; RimWorld's WorkGiver_Repair and JobDriver_Repair): a
// constructor walks beside a damaged building and puts its hit points back, one at a time. No materials.
#include "ColonySim/BaseWear.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Things.h"
#include "ColonySim/Topple.h"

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
        reg.all_of<NoRepair>(building) || reg.all_of<Unowned>(building) || reg.all_of<MarkedForDeconstruct>(building) || reg.all_of<Burning>(building)) {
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
    const int hadHp = hp.current;
    while (job.progress >= static_cast<float>(kRepairWarmupTicks) && hp.current < hp.max) {
        job.progress -= static_cast<float>(kRepairTicksPerHitPoint);
        ++hp.current;
    }
    // Holes knocked in it close as it is mended, the newest first (docs/design/wall-holes.md).
    Holes::trim(reg, job.thing, hp.current, hp.max);
    if (baseWear_ != nullptr && hp.current > hadHp) {
        baseWear_->mended(job.thing, hp.current - hadHp, hp.max, hp.current >= hp.max);
    }
    return hp.current >= hp.max ? StepResult::Next : StepResult::Running;
}

// ---- Standing knocked-over buildings up (docs/design/solids.md "Knocked over") --------------------------------------

bool JobSystem::wantsUpright(Entity building) const {
    const entt::registry& reg = things_.registry();
    return topple_ != nullptr && reg.valid(building) && reg.all_of<UprightMarked, Toppled, Footprint, Position>(building) &&
           things_.spawned(building) && !reg.all_of<MovePlan>(building) && !reg.all_of<MarkedForDeconstruct>(building) &&
           !reg.all_of<Burning>(building);
}

bool JobSystem::failCheckUpright(Entity pawn, Job& job, std::string& why) {
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    if (!wantsUpright(job.thing)) {
        why = "the building isn't to be stood up";
        return false;
    }
    return true;
}

// job.progress counts game seconds of work at construction speed 1, to the topple system's uprightWork (its weight).
JobSystem::StepResult JobSystem::uprightWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (cellOf(reg.get<Position>(pawn)) != job.cell) {
        why = "the pawn left its place beside the building";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        job.walk = 2;
        pawnDid(pawn, PawnAction::Build, job.thing);
    }
    job.progress += static_cast<float>(constructionSpeed(pawn));
    learnSkill(pawn, "Construction", gather_.constructionXpPerSecond * gather_.constructionSpeed);
    if (job.progress < topple_->uprightWork(job.thing)) {
        return StepResult::Running;
    }
    topple_->upright(job.thing);
    return StepResult::Next;
}

}  // namespace colony

// ---- Moving buildings (docs/design/construction.md "Moving"; RimWorld's reinstall) ---------------------------------

namespace colony {

namespace {

// RimWorld's BuildingProperties.uninstallWork default: 200 ticks of ConstructionSpeed.
constexpr double kMoveUninstallTicks = 200.0;

}  // namespace

bool JobSystem::movable(Entity building) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(building) || !reg.all_of<Footprint, Position, Thing>(building) || reg.all_of<ConstructionSite>(building)) {
        return false;
    }
    const Footprint& footprint = reg.get<Footprint>(building);
    const Def& def = defs_.get(reg.get<Thing>(building).def);
    const std::string category = def.text("designationCategory");
    if (footprint.isDoor || def.flag("building.isPlaceOverableWall") || category.empty() || category == "Structure" ||
        category == "Floors" || category == "Ship" || category == "Earthworks") {
        return false;
    }
    return def.number("building.minifiable", 1.0) != 0.0;  // a def can say no
}

std::string JobSystem::whyNotMove(Entity building, CellPos to, Rot4 rot) const {
    const entt::registry& reg = things_.registry();
    if (!movable(building)) {
        return "that can't be moved";
    }
    const Footprint& footprint = reg.get<Footprint>(building);
    const CellRect rect = footprintRect(to, footprint.sizeX, footprint.sizeY, rot);
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, rect.level};
            if (!map_.inBounds(c) || !map_.groundWalkable(c)) {
                return "it can't stand there";
            }
            const Entity there = map_.buildingAt(c);
            if (there != kNoEntity && there != building) {
                return "something is built there";
            }
            if (construction_.siteAt(c) != kNoEntity) {
                return "something is planned there";
            }
        }
    }
    return std::string();
}

bool JobSystem::orderMove(Entity building, CellPos to, Rot4 rot, bool cancel, std::string& error) {
    entt::registry& reg = things_.registry();
    if (cancel) {
        if (!reg.valid(building) || !reg.all_of<MovePlan>(building)) {
            error = "that isn't being moved";
            return false;
        }
        reg.remove<MovePlan>(building);
        return true;
    }
    error = whyNotMove(building, to, rot);
    if (!error.empty()) {
        return false;
    }
    const Footprint& footprint = reg.get<Footprint>(building);
    if (footprint.origin == to && footprint.rotation == rot) {
        reg.remove<MovePlan>(building);  // put back where it is: nothing to do
        return true;
    }
    reg.emplace_or_replace<MovePlan>(building, MovePlan{to, rot});
    return true;
}

bool JobSystem::failCheckMove(Entity pawn, Job& job, std::string& why) {
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    const entt::registry& reg = things_.registry();
    if (!reg.valid(job.thing) || !reg.all_of<MovePlan>(job.thing) || !things_.spawned(job.thing)) {
        why = "the building isn't to be moved any more";
        return false;
    }
    return true;
}

// Taking it up: 200 RimWorld ticks of construction work. Then the walk goes to a cell beside its new place.
JobSystem::StepResult JobSystem::uninstallWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (cellOf(reg.get<Position>(pawn)) != job.cell) {
        why = "the pawn left its place beside the building";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        job.walk = 2;
        pawnDid(pawn, PawnAction::Deconstruct, job.thing);
    }
    job.progress += static_cast<float>(constructionSpeed(pawn) / rimWorldTicksToSeconds(1.0));
    learnSkill(pawn, "Construction", gather_.constructionXpPerSecond * gather_.constructionSpeed);
    if (job.progress < static_cast<float>(kMoveUninstallTicks)) {
        return StepResult::Running;
    }
    const MovePlan plan = reg.get<MovePlan>(job.thing);
    const Footprint& footprint = reg.get<Footprint>(job.thing);
    if (const std::string whyNot = whyNotMove(job.thing, plan.to, plan.rot); !whyNot.empty()) {
        why = whyNot;
        return StepResult::Failed;
    }
    CellPos stand;
    if (!construction_.workCell(footprintRect(plan.to, footprint.sizeX, footprint.sizeY, plan.rot), cellOf(reg.get<Position>(pawn)), stand)) {
        why = "there is nowhere to stand by its new place";
        return StepResult::Failed;
    }
    job.cell = stand;
    return StepResult::Next;
}

// Putting it down: the building leaves its old place and stands in the new one, as it was (hit points, contents, stuff).
JobSystem::StepResult JobSystem::installWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (cellOf(reg.get<Position>(pawn)) != job.cell) {
        why = "the pawn left its place beside the new spot";
        return StepResult::Failed;
    }
    const MovePlan plan = reg.get<MovePlan>(job.thing);
    if (const std::string whyNot = whyNotMove(job.thing, plan.to, plan.rot); !whyNot.empty()) {
        why = whyNot;
        return StepResult::Failed;
    }
    const Footprint before = reg.get<Footprint>(job.thing);
    things_.despawn(job.thing);
    if (!things_.spawnAt(job.thing, plan.to, plan.rot)) {
        things_.spawnAt(job.thing, before.origin, before.rotation);  // its old cells are free again
        why = "it doesn't fit there";
        return StepResult::Failed;
    }
    reg.remove<MovePlan>(job.thing);
    if (topple_ != nullptr) {
        topple_->upright(job.thing);  // reinstalled: it stands in its new place (solids.md)
    }
    pawnDid(pawn, PawnAction::Build, job.thing);
    return StepResult::Next;
}

}  // namespace colony
