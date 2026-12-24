// The jobs of docs/design/burials.md: filling graves in, digging them up and lighting pyres (GraveWork), and standing at a
// graveside (Funeral).
#include "ColonySim/Burials.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

namespace colony {

namespace {

class GraveWorkGiver final : public WorkGiver {
public:
    const char* task() const override { return "GraveWork"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const Burials* burials = jobs.burials();
        const entt::registry& reg = jobs.things().registry();
        if (burials == nullptr || !jobs.facilities()->isColonist(pawn) || !jobs.canUseHands(pawn)) {
            return;
        }
        const Position& at = reg.get<Position>(pawn);
        for (const Entity b : reg.view<const Grave, const Position>()) {
            const Position& pos = reg.get<Position>(b);
            if (pos.level == at.level && burials->task(b) != GraveTask::None) {
                const float dx = pos.x - at.x;
                const float dy = pos.y - at.y;
                out.push_back(WorkCandidate{JobTarget{b, CellPos{}}, dx * dx + dy * dy, 0, 0, false, CellPos{}});
            }
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const entt::registry& reg = jobs.things().registry();
        const Entity b = candidate.target.thing;
        CellPos stand;
        if (jobs.burials()->task(b) == GraveTask::None ||
            !jobs.construction().workCell(reg.get<Footprint>(b).rect(), cellOf(reg.get<Position>(pawn)), stand)) {
            return false;
        }
        out = Job{};
        out.type = JobType::GraveWork;
        out.thing = b;
        out.cell = stand;
        return true;
    }
};

}  // namespace

void addBurialWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers) {
    givers.push_back(std::make_unique<GraveWorkGiver>());
}

bool JobSystem::failCheckGrave(Entity pawn, Job& job, std::string& why) {
    if (burials_ == nullptr || !things_.spawned(job.thing)) {
        why = "the grave is gone";
        return false;
    }
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    if (burials_->task(job.thing) == GraveTask::None) {
        why = "there is nothing left to do there";
        return false;
    }
    return true;
}

JobSystem::StepResult JobSystem::graveWork(Entity pawn, Job& job, std::string& why) {
    if (job.walk == 0) {
        job.walk = 2;
        gatherEvent(pawn, PawnAction::Build, job.cell, DefId{}, "earth");  // a spade, as in the earthworks
    }
    // At the pace of the hands, like cutting up a carcass.
    const double pace = std::max(0.25, static_cast<double>(health_.capacityValue(pawn, "Manipulation")));
    if (burials_->work(job.thing, pace, why)) {
        return StepResult::Next;
    }
    return why.empty() ? StepResult::Running : StepResult::Failed;
}

// ---- Funerals -----------------------------------------------------------------------------------

bool JobSystem::startFuneral(Entity pawn, Entity grave, CellPos cell) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(pawn) || !reg.all_of<Worker>(pawn) || reg.any_of<PlayerControl, Fighter>(pawn) || !partyCellOk(pawn, cell)) {
        return false;
    }
    if (std::string ignored; !takesOrders(pawn, ignored)) {
        return false;
    }
    if (reg.get<Worker>(pawn).job.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, "off to a funeral");
    }
    Job job;
    job.type = JobType::Funeral;
    job.site = grave;
    job.thing = grave;  // what it looks at
    job.cell = cell;
    job.forced = true;  // hunger and tiredness wait
    startJob(pawn, std::move(job));
    return true;
}

bool JobSystem::failCheckFuneral(Entity pawn, Job& job, std::string& why) {
    if (burials_ == nullptr || !things_.spawned(job.site)) {
        why = "the grave is gone";
        return false;
    }
    if (things_.registry().all_of<PlayerControl>(pawn)) {
        why = "taken over by the player";
        return false;
    }
    return true;
}

// Stands there until the funeral is over.
JobSystem::StepResult JobSystem::funeralWork(Entity, Job& job, std::string&) {
    const Grave* grave = burials_->grave(job.site);
    return grave != nullptr && grave->funeral == FuneralState::Underway ? StepResult::Running : StepResult::Next;
}

}  // namespace colony
