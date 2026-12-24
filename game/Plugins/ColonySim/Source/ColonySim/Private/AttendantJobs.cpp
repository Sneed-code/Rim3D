// The concubine role's work on the job system (docs/design/concubines.md "The role"): finding who would be glad of a visit,
// walking over and looking after them. Clothed service work, nothing else.
#include "ColonySim/Jobs.h"

#include "ColonySim/Attendants.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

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

// The nearest free seat of the service's best kind with room for her beside it. A stool: on any side. Something one lies on, its
// head end at the far end of its footprint: at the left of whoever lies on it face down.
bool JobSystem::attendSeat(Entity pawn, Entity client, int service, Entity& seat, CellPos& seatCell, CellPos& stand) const {
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(client);
    const CellPos from = cellOf(at);
    const CellPos hers = cellOf(reg.get<Position>(pawn));
    const float range = attendants_->rules().seatRange;
    for (const DefId kind : attendants_->rules().services[static_cast<size_t>(service)].seats) {
        float best = range * range;
        bool found = false;
        for (const auto [thing, info, footprint] : reg.view<const Thing, const Footprint>().each()) {
            if (info.def != kind || !things_.spawned(thing) || reg.any_of<Toppled, Unowned>(thing)) {
                continue;
            }
            const CellRect rect = footprint.rect();
            const CellPos on{rect.minX, rect.minY, rect.level};
            const float dx = static_cast<float>(rect.minX) + 0.5f * static_cast<float>(rect.sizeX) - at.x;
            const float dy = static_cast<float>(rect.minY) + 0.5f * static_cast<float>(rect.sizeY) - at.y;
            const float dist = dx * dx + dy * dy;
            if (on.level != from.level || dist >= best || !map_.walkable(on) || reservedByOther(JobTarget{kNoEntity, on}, client) ||
                !canReach(from, on)) {
                continue;
            }
            std::vector<CellPos> beside;
            if (footprint.sizeX == footprint.sizeY) {
                beside = {CellPos{on.x + 1, on.y, on.level}, CellPos{on.x - 1, on.y, on.level}, CellPos{on.x, on.y + 1, on.level},
                          CellPos{on.x, on.y - 1, on.level}};
            } else {
                for (int i = 0; i < footprint.sizeY; ++i) {
                    float x = 0.0f;
                    float y = 0.0f;
                    footprintPoint(rect, footprint.sizeX, footprint.sizeY, footprint.rotation, static_cast<float>(footprint.sizeX) + 0.5f,
                                   static_cast<float>(i) + 0.5f, x, y);
                    beside.push_back(CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), on.level});
                }
            }
            for (const CellPos& c : beside) {
                if (map_.inBounds(c) && map_.walkable(c) && map_.buildingAt(c) == kNoEntity && !reservedByOther(JobTarget{kNoEntity, c}, pawn) &&
                    canReach(hers, c)) {
                    found = true;
                    best = dist;
                    seat = thing;
                    seatCell = on;
                    stand = c;
                    break;
                }
            }
        }
        if (found) {
            return true;
        }
    }
    return false;
}

// The free chair nearest to them, for her to sit on.
bool JobSystem::attendChair(Entity pawn, Entity client, Entity& chair, CellPos& cell) const {
    const entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(client);
    const CellPos hers = cellOf(reg.get<Position>(pawn));
    float best = attendants_->rules().sitRange * attendants_->rules().sitRange;
    bool found = false;
    for (const auto [thing, info, footprint] : reg.view<const Thing, const Footprint>().each()) {
        if (isChair_[info.def.value] == 0 || !things_.spawned(thing) || reg.any_of<Toppled, Unowned>(thing)) {
            continue;
        }
        const CellRect rect = footprint.rect();
        for (int i = 0; i < rect.sizeX * rect.sizeY; ++i) {
            const CellPos c{rect.minX + i % rect.sizeX, rect.minY + i / rect.sizeX, rect.level};
            const float dx = static_cast<float>(c.x) + 0.5f - at.x;
            const float dy = static_cast<float>(c.y) + 0.5f - at.y;
            const float dist = dx * dx + dy * dy;
            if (c.level != at.level || c == cellOf(at) || dist >= best || !map_.walkable(c) || reservedByOther(JobTarget{kNoEntity, c}, pawn) ||
                !canReach(hers, c)) {
                continue;
            }
            found = true;
            best = dist;
            chair = thing;
            cell = c;
        }
    }
    return found;
}

JobSystem::StepResult JobSystem::attendInvite(Entity pawn, Job& job) {
    entt::registry& reg = things_.registry();
    const AttendantRules& rules = attendants_->rules();
    const AttendantService& service = rules.services[static_cast<size_t>(job.count)];
    job.cell = cellOf(reg.get<Position>(pawn));
    job.progress = 0.0f;
    const JobType doing = reg.get<Worker>(job.site).job.type;
    const bool idle = doing == JobType::None || doing == JobType::Wait || doing == JobType::Recreate;
    Entity seat = kNoEntity;
    CellPos seatCell;
    CellPos stand;
    std::string ignored;
    if (idle && attendSeat(pawn, job.site, job.count, seat, seatCell, stand) &&
        startParty(job.site, seatCell, time_.seconds + static_cast<int64_t>(rules.inviteSeconds) + service.seconds, 0.0f, ignored, seat)) {
        job.thing = seat;
        job.cell = stand;
    } else if (service.sits && attendChair(pawn, job.site, seat, seatCell)) {
        job.chair = seat;
        job.cell = seatCell;
        reserve(pawn, job);
    }
    return StepResult::Next;
}

JobSystem::StepResult JobSystem::attendWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const Entity client = job.site;
    const Position& at = reg.get<Position>(pawn);
    const Position& there = reg.get<Position>(client);
    const AttendantService& service = attendants_->rules().services[static_cast<size_t>(job.count)];
    if (job.thing != kNoEntity) {
        // They come along to the seat and stay on it, or it is off.
        const Job& theirs = reg.get<Worker>(client).job;
        if (theirs.type != JobType::Party || theirs.chair != job.thing) {
            why = "they thought better of it";
            return StepResult::Failed;
        }
        if (job.walk == 0 && !atItsPlace(client)) {
            job.progress += 1.0f;
            if (job.progress > attendants_->rules().inviteSeconds) {
                why = "they never came";
                return StepResult::Failed;
            }
            return StepResult::Running;
        }
    }
    const float reach = 2.0f * kAttendReach + (job.chair != kNoEntity ? attendants_->rules().sitRange : 0.0f);
    if (there.level != at.level || attendDistSq(at, there) > reach * reach) {
        if (job.chair == kNoEntity && job.repaths < maxRepaths_) {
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
        Worker* worker = reg.try_get<Worker>(client);
        if (job.thing != kNoEntity) {
            job.progress = 0.0f;
            worker->job.until = until + 1;
        } else if (worker != nullptr && (worker->job.type == JobType::None || worker->job.type == JobType::Wait)) {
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
