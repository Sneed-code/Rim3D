// Firefighting (task E4, docs/design/fire.md): the ExtinguishFire job walks next to a burning cell and beats the
// fire down. Nothing is reserved, so several colonists fight one fire together.
#include "ColonySim/Fire.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Things.h"

namespace colony {

bool JobSystem::failCheckExtinguish(Entity pawn, Job& job, std::string& why) {
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    if (fire_ == nullptr) {
        why = "there is no fire layer";
        return false;
    }
    if (!fire_->burning(job.cell)) {
        // Out before the pawn got there (or while it beat): that is the job done, not a failure. Skip to the last step, which
        // ends the job at once.
        job.step = static_cast<uint8_t>(jobStepCount(JobType::ExtinguishFire) - 1);
    }
    return true;
}

// Each game second the pawn beats `beatPerSecond` of fire size off. The job is done when the
// fire is out.
JobSystem::StepResult JobSystem::extinguishWork(Entity pawn, Job& job, std::string& why) {
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return StepResult::Failed;
    }
    if (fire_ == nullptr || !fire_->burning(job.cell)) {
        return StepResult::Next;
    }
    if (job.progress == 0.0f) {
        gatherEvent(pawn, PawnAction::Extinguish, job.cell);
        job.progress = 1.0f;
    }
    // The same beat whatever the hands are like, as in RimWorld: times Manipulation, hands under about 11% beat slower than
    // the fire grows, and the pawn stood at it for good.
    return fire_->extinguish(job.cell, fire_->beatPerSecond()) ? StepResult::Next : StepResult::Running;
}

}  // namespace colony
