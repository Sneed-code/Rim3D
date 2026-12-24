// Getting a gathering ready (docs/design/gatherings.md): meals and drink are carried to its table (LayTable) and bunting goes
// up on poles (HangBunting). Part of the job system.
#include "ColonySim/Construction.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Gatherings.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

namespace colony {

namespace {

float gatherPrepDistSq(const Position& a, float x, float y) { return (a.x - x) * (a.x - x) + (a.y - y) * (a.y - y); }

// Where a pawn stands to put something on the table; false if it can't get to it.
bool gatherPrepStand(JobSystem& jobs, Entity site, CellPos from, CellPos& stand) {
    const entt::registry& reg = jobs.things().registry();
    return jobs.things().spawned(site) && reg.all_of<Footprint>(site) && jobs.construction().workCell(reg.get<Footprint>(site).rect(), from, stand);
}

class LayTableGiver final : public WorkGiver {
public:
    const char* task() const override { return "LayTable"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const GatheringSystem* gatherings = jobs.gatherings();
        const Gathering* g = gatherings != nullptr ? gatherings->current() : nullptr;
        if (g == nullptr || g->state != GatherState::Preparing || !jobs.canUseHands(pawn) || !jobs.facilities()->isColonist(pawn) ||
            (gatherings->roomFor("MealSimple") <= 0 && gatherings->roomFor("Beer") <= 0)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        CellPos stand;
        if (!gatherPrepStand(jobs, g->site, cellOf(at), stand)) {
            return;
        }
        for (const auto [item, thing, stack, pos] : reg.view<const Thing, const StackCount, const Position>().each()) {
            if (thing.category == ThingCategory::Item && !jobs.offLevel(pos.level, at.level) && gatherings->wantsItem(item)) {
                out.push_back(WorkCandidate{JobTarget{item, CellPos{}}, gatherPrepDistSq(at, pos.x, pos.y), 0, 0, false, stand});
            }
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const entt::registry& reg = jobs.things().registry();
        const Entity item = candidate.target.thing;
        const Gathering* g = jobs.gatherings()->current();
        CellPos stand;
        if (g == nullptr || !jobs.things().spawned(item) || !jobs.gatherings()->wantsItem(item) ||
            !gatherPrepStand(jobs, g->site, cellOf(reg.get<Position>(pawn)), stand)) {
            return false;
        }
        const DefId def = reg.get<Thing>(item).def;
        out = Job{};
        out.type = JobType::LayTable;
        out.thing = item;
        out.site = g->site;
        out.cell = stand;
        out.count = std::min({jobs.gatherings()->roomFor(jobs.things().defs().get(def).defName()), jobs.carryLimit(pawn, def), reg.get<StackCount>(item).count});
        return out.count > 0;
    }
};

class HangBuntingGiver final : public WorkGiver {
public:
    const char* task() const override { return "HangBunting"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const GatheringSystem* gatherings = jobs.gatherings();
        int index = 0;
        CellPos cell;
        if (gatherings == nullptr || !gatherings->poleToHang(index, cell) || !jobs.canUseHands(pawn) || !jobs.facilities()->isColonist(pawn)) {
            return;
        }
        const Position& at = jobs.things().registry().get<Position>(pawn);
        out.push_back(WorkCandidate{JobTarget{kNoEntity, cell}, gatherPrepDistSq(at, static_cast<float>(cell.x) + 0.5f, static_cast<float>(cell.y) + 0.5f), 0, 0,
                                    false, cell});
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        int index = 0;
        CellPos cell;
        if (!jobs.gatherings()->poleToHang(index, cell) || cell != candidate.target.cell) {
            return false;
        }
        out = Job{};
        out.type = JobType::HangBunting;
        out.cell = cell;
        out.count = index;
        return true;
    }
};

}  // namespace

void addGatherPrepGivers(std::vector<std::unique_ptr<WorkGiver>>& givers) {
    givers.push_back(std::make_unique<LayTableGiver>());
    givers.push_back(std::make_unique<HangBuntingGiver>());
}

bool JobSystem::failCheckGatherPrep(Entity pawn, Job& job, std::string& why) {
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    const Gathering* g = gatherings_ != nullptr ? gatherings_->current() : nullptr;
    if (g == nullptr || g->state != GatherState::Preparing) {
        why = "nobody is getting ready for anything";
        return false;
    }
    if (job.type == JobType::HangBunting) {
        int index = 0;
        CellPos cell;
        if (!gatherings_->poleToHang(index, cell) || index != job.count || cell != job.cell) {
            why = "that pole is up already";
            return false;
        }
        return true;
    }
    if (job.site != g->site || !things_.spawned(job.site)) {
        why = "the table is gone";
        return false;
    }
    const entt::registry& reg = things_.registry();
    if (job.step <= kRefuelPickUpStep ? !things_.spawned(job.thing) : !(reg.valid(job.thing) && reg.all_of<Carrying>(pawn) && reg.get<Carrying>(pawn).thing == job.thing)) {
        why = "the food is gone";
        return false;
    }
    if (gatherings_->roomFor(defs_.get(reg.get<Thing>(job.thing).def).defName()) <= 0) {
        why = "there is enough on the table";
        return false;
    }
    return true;
}

JobSystem::StepResult JobSystem::layTableWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    job.walk = 2;
    job.progress += 1.0f;
    if (job.progress < gatherings_->rules().laySeconds) {
        return StepResult::Running;
    }
    const Entity carried = job.thing;
    const int count = reg.get<StackCount>(carried).count;
    const int laid = gatherings_->lay(carried, count);
    if (laid <= 0) {
        why = "there is enough on the table";
        return StepResult::Failed;
    }
    if (laid == count) {
        reg.remove<Carrying>(pawn);
        things_.destroy(carried);
    } else {
        reg.get<StackCount>(carried).count -= laid;
    }
    return StepResult::Next;
}

JobSystem::StepResult JobSystem::hangBuntingWork(Entity pawn, Job& job, std::string& why) {
    if (job.walk == 0) {
        job.walk = 2;
        gatherEvent(pawn, PawnAction::Build, job.cell, DefId{}, "bunting");
    }
    job.progress += std::max(0.25f, static_cast<float>(health_.capacityValue(pawn, "Manipulation")));
    if (job.progress < gatherings_->rules().hangSeconds) {
        return StepResult::Running;
    }
    if (!gatherings_->hang(job.count)) {
        why = "that pole is up already";
        return StepResult::Failed;
    }
    return StepResult::Next;
}

}  // namespace colony
