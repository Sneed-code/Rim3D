// The jobs at graves, pods, the supercharger and the lectern (docs/design/facilities.md): people walking to use one, and
// haulers carrying the dead to a grave or a helpless person to a pod.
#include "ColonySim/Burials.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Things.h"

#include <memory>
#include <utility>

namespace colony {

namespace {

constexpr float kFacJobReachSq = 2.0f * 2.0f;
constexpr int64_t kFacJobThinkEvery = 120;  // how often a colonist looks for a charged supercharger, game seconds

float facJobDistSq(const Position& a, const Position& b) {
    return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
}

class CarryToFacilityGiver final : public WorkGiver {
public:
    const char* task() const override { return "CarryToFacility"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const Facilities* fac = jobs.facilities();
        const entt::registry& reg = jobs.things().registry();
        if (fac == nullptr || !fac->isColonist(pawn) || !jobs.canUseHands(pawn)) {
            return;
        }
        const Position& at = reg.get<Position>(pawn);
        const auto offer = [&](Entity who) {
            const Position& pos = reg.get<Position>(who);
            CellPos stand;
            if (who != pawn && pos.level == at.level && fac->placeFor(who, pawn, stand) != kNoEntity) {
                out.push_back(WorkCandidate{JobTarget{who, CellPos{}}, facJobDistSq(at, pos), 0, 0, false, CellPos{}});
            }
        };
        // Our own dead and those the player gave an order for. Of all the strangers lying about after a battle only the
        // nearest is looked at, and only for an empty cage (burials.md: enemies are not buried).
        const bool cage = fac->cageWaits();
        Entity nearest = kNoEntity;
        float nearestDist = 0.0f;
        for (const Entity body : reg.view<const LyingDead, const Position>()) {
            if (!fac->strangerBody(body) || reg.all_of<BodyMark>(body)) {
                offer(body);
                continue;
            }
            if (cage && fac->forCage(body)) {
                const float dist = facJobDistSq(at, reg.get<Position>(body));
                if (nearest == kNoEntity || dist < nearestDist || (dist == nearestDist && body < nearest)) {
                    nearest = body;
                    nearestDist = dist;
                }
            }
        }
        if (nearest != kNoEntity) {
            offer(nearest);
        }
        for (const auto [building, facility] : reg.view<const Facility>().each()) {
            if (facility.wanted != kNoEntity && jobs.things().spawned(facility.wanted)) {
                offer(facility.wanted);
            }
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const Entity who = candidate.target.thing;
        CellPos stand;
        const Entity place = jobs.facilities()->placeFor(who, pawn, stand);
        if (place == kNoEntity) {
            return false;
        }
        out = Job{};
        out.type = JobType::CarryToFacility;
        out.thing = who;
        out.site = place;
        out.cell = stand;
        return true;
    }
};

}  // namespace

void addFacilityWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers) {
    givers.push_back(std::make_unique<CarryToFacilityGiver>());
}

bool JobSystem::orderUse(Entity pawn, Entity building, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Worker, Position, Mover>(pawn)) {
        error = "that isn't a pawn who works";
        return false;
    }
    if (!takesOrders(pawn, error)) {
        return false;
    }
    if (health_.incapacitated(pawn)) {
        error = "they can't walk";
        return false;
    }
    if (reg.any_of<PlayerControl, Fighter>(pawn)) {
        error = reg.all_of<PlayerControl>(pawn) ? "the player is controlling that pawn" : "that pawn is drafted";
        return false;
    }
    const CellPos at = cellOf(reg.get<Position>(pawn));
    CellPos stand;
    if (!construction_.workCell(reg.get<Footprint>(building).rect(), at, stand)) {
        error = "they can't get to it";
        return false;
    }
    if (const Entity other = reservedBy(JobTarget{building, CellPos{}}); other != kNoEntity && other != pawn) {
        interrupt(other, "someone else was sent there");
    }
    if (reg.get<Worker>(pawn).job.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, "ordered to use a building");
    }
    Job job;
    job.type = JobType::UseFacility;
    job.site = building;
    job.cell = stand;
    job.forced = true;
    startJob(pawn, std::move(job));
    return true;
}

// A colonist with nothing pressing goes and charges up when a supercharger is ready.
bool JobSystem::thinkFacility(Entity pawn, Job& out) {
    if (facilities_ == nullptr || (now() + static_cast<int64_t>(entt::to_integral(pawn))) % kFacJobThinkEvery != 0 ||
        !facilities_->isColonist(pawn)) {
        return false;
    }
    CellPos stand;
    const Entity building = facilities_->superchargerFor(pawn, stand);
    if (building == kNoEntity) {
        return false;
    }
    out = Job{};
    out.type = JobType::UseFacility;
    out.site = building;
    out.cell = stand;
    return true;
}

bool JobSystem::failCheckFacility(Entity pawn, Job& job, std::string& why) {
    if (facilities_ == nullptr || !things_.spawned(job.site)) {
        why = "the building is gone";
        return false;
    }
    if (job.type == JobType::UseFacility) {
        return facilities_->canUse(job.site, pawn, why);
    }
    if (!things_.spawned(job.thing)) {
        why = "the body is gone";
        return false;
    }
    if (!facilities_->isBody(job.thing) && !health_.incapacitated(job.thing)) {
        why = "they can walk again";
        return false;
    }
    return facilities_->takes(job.site, job.thing, &why);
}

JobSystem::StepResult JobSystem::facilityUse(Entity pawn, Job& job, std::string& why) {
    return facilities_->arrive(job.site, pawn, why) ? StepResult::Next : StepResult::Failed;
}

JobSystem::StepResult JobSystem::facilityPut(Entity pawn, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    if (facJobDistSq(reg.get<Position>(pawn), reg.get<Position>(job.thing)) > kFacJobReachSq) {
        why = "it lost the body";
        return StepResult::Failed;
    }
    pawnDid(pawn, PawnAction::DropCorpse, job.thing);
    return facilities_->putIn(job.site, job.thing, why) ? StepResult::Next : StepResult::Failed;
}

}  // namespace colony
