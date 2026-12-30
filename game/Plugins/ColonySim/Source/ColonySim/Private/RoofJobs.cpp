// Roof areas (sneed 2026-12-06; docs/design/roofs.md "Roof areas"): pawns build the roof over cells in the build-roof
// area and take the built roof off cells in the no-roof area, in the Construction work type (RimWorld's
// WorkGiver_BuildRoof and WorkGiver_RemoveRoof, JobDriver_BuildRoof and JobDriver_RemoveRoof). Part of the job system.
#include "ColonySim/Construction.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Things.h"

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

class RoofJobsGiver final : public WorkGiver {
public:
    explicit RoofJobsGiver(bool build) : build_(build) {}

    const char* task() const override { return build_ ? "BuildRoofs" : "RemoveRoofs"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const Rooms* rooms = jobs.rooms();
        if (rooms == nullptr || rooms->roofWork().empty() || !jobs.canUseHands(pawn)) {
            return;
        }
        const Position& at = jobs.things().registry().get<Position>(pawn);
        for (const CellPos& cell : rooms->roofWork()) {
            if (jobs.offLevel(cell.level, at.level) || (rooms->roofMark(cell) == RoofMark::Build) != build_) {
                continue;
            }
            const float dx = static_cast<float>(cell.x) + 0.5f - at.x;
            const float dy = static_cast<float>(cell.y) + 0.5f - at.y;
            out.push_back(WorkCandidate{JobTarget{kNoEntity, cell}, dx * dx + dy * dy, 0, 0, false, CellPos{}});
        }
    }

    bool makeJob(JobSystem&, Entity, const WorkCandidate& candidate, Job& out) override {
        out = Job{};
        out.type = JobType::AffectRoof;
        out.cell = candidate.target.cell;
        return true;
    }

private:
    bool build_ = true;
};

}  // namespace

void addRoofWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers) {
    givers.push_back(std::make_unique<RoofJobsGiver>(true));
    givers.push_back(std::make_unique<RoofJobsGiver>(false));
}

bool JobSystem::failCheckRoof(Entity pawn, Job& job, std::string& why) {
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    bool build = false;
    if (rooms_ != nullptr && !rooms_->roofWorkWanted(job.cell, build) && job.step == 0) {
        // Done by a builder next door (one build roofs the cells round it) or unmarked: skip the walk, and the work
        // step ends the job as done rather than failed.
        job.step = 1;
        job.walk = 0;
    }
    return true;
}

// RimWorld's affect-roof toil: 65 ticks of work at 1.7 x construction speed (RoomRules roofWork, at buildWorkPerSecond),
// then the roof is up (with the marked cells round it) or off. No materials either way.
JobSystem::StepResult JobSystem::roofWork(Entity pawn, Job& job, std::string& why) {
    if (rooms_ == nullptr) {
        why = "there are no roofs here";
        return StepResult::Failed;
    }
    bool build = false;
    if (!rooms_->roofWorkWanted(job.cell, build)) {
        return StepResult::Next;  // someone else's build covered it, or the mark is gone
    }
    if (job.walk == 0) {
        job.walk = 2;  // work steps don't walk: this marks that the animation event went out
        gatherEvent(pawn, PawnAction::Build, job.cell, DefId{}, "roof");
    }
    job.progress += constructionSpeed(pawn) * static_cast<float>(construction_.numbers().buildWorkPerSecond);
    learnSkill(pawn, "Construction", gather_.constructionXpPerSecond * gather_.constructionSpeed);
    if (static_cast<double>(job.progress) < rooms_->numbers().roofWork) {
        return StepResult::Running;
    }
    rooms_->affectRoof(job.cell);
    return StepResult::Next;
}

}  // namespace colony
