// The concubine role's work on the job system (docs/design/concubines.md "The role"): finding who would be glad of a visit,
// walking over and looking after them. Clothed service work, nothing else.
#include "ColonySim/Jobs.h"

#include "ColonySim/Attendants.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"

namespace colony {

namespace {

constexpr float kAttendReach = 1.8f;

float attendDistSq(const Position& a, const Position& b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return dx * dx + dy * dy;
}

class AttendPeopleGiver final : public WorkGiver {
public:
    const char* task() const override { return "AttendPeople"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const AttendantSystem* attendants = jobs.attendants();
        if (attendants == nullptr || !attendants->hasRole(pawn)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        for (const auto [client, colonist, pos] : reg.view<const Colonist, const Position>().each()) {
            (void)colonist;
            if (pos.level == at.level && attendants->serviceFor(pawn, client) >= 0) {
                out.push_back(WorkCandidate{JobTarget{client, CellPos{}}, attendDistSq(at, pos), 0, 0, false, CellPos{}});
            }
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const Entity client = candidate.target.thing;
        const int service = jobs.attendants() != nullptr ? jobs.attendants()->serviceFor(pawn, client) : -1;
        if (service < 0) {
            return false;
        }
        out = Job{};
        out.type = JobType::Attend;
        out.site = client;
        out.count = service;
        out.cell = cellOf(jobs.things().registry().get<Position>(client));
        return true;
    }
};

}  // namespace

void addAttendantWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers) {
    givers.push_back(std::make_unique<AttendPeopleGiver>());
}

bool JobSystem::failCheckAttend(Entity pawn, Job& job, std::string& why) {
    if (attendants_ == nullptr || !attendants_->stillWanted(pawn, job.site, job.count)) {
        why = "they need nothing now";
        return false;
    }
    return true;
}

JobSystem::StepResult JobSystem::attendWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const Entity client = job.site;
    const Position& at = reg.get<Position>(pawn);
    const Position& there = reg.get<Position>(client);
    const AttendantService& service = attendants_->rules().services[static_cast<size_t>(job.count)];
    if (there.level != at.level || attendDistSq(at, there) > 4.0f * kAttendReach * kAttendReach) {
        if (job.repaths < maxRepaths_) {
            ++job.repaths;
            ++stats_.repaths;
            job.step = 0;  // they moved: walk up to them again
            job.walk = 0;
            job.progress = 0.0f;
            return StepResult::Running;
        }
        why = "they moved away";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        job.walk = 2;
        const int64_t until = time_.seconds + service.seconds;
        // Somebody standing about stays for it; at a game or at work they go on with that.
        const Worker* worker = reg.try_get<Worker>(client);
        if (worker != nullptr && (worker->job.type == JobType::None || worker->job.type == JobType::Wait)) {
            std::string ignored;
            startParty(client, cellOf(there), until + 1, 0.0f, ignored);
        }
        reg.emplace_or_replace<Talking>(pawn, Talking{service.talk, client, until, true, true});
        reg.emplace_or_replace<Talking>(client, Talking{service.talk, pawn, until, false, true});
    }
    job.progress += 1.0f;
    if (job.progress < static_cast<float>(service.seconds)) {
        return StepResult::Running;
    }
    attendants_->finish(pawn, client, job.count);
    learnSkill(pawn, "Social", static_cast<double>(attendants_->rules().xp));
    return StepResult::Next;
}

void JobSystem::setWorkAllowed(Entity pawn, const std::string& workType, bool on) {
    WorkSettings* settings = things_.registry().valid(pawn) ? things_.registry().try_get<WorkSettings>(pawn) : nullptr;
    for (size_t w = 0; settings != nullptr && w < workTypes_.size() && w < settings->entries.size(); ++w) {
        if (workTypes_[w].defName == workType) {
            settings->entries[w].disabled = !on;
            settings->entries[w].priority = on ? defaultPriority_ : uint8_t{0};
        }
    }
}

}  // namespace colony
