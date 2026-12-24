// The concubine role's work on the job system (docs/design/concubines.md "The role"): finding who would be glad of a visit,
// walking over and looking after them. Clothed service work, nothing else.
#include "ColonySim/Jobs.h"

#include "ColonySim/Attendants.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

namespace colony {

namespace {

constexpr float kAttendReach = 1.8f;
constexpr float kAttendBedM = 0.45f;  // a bed without `visual.sleepHeight`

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

// Where to stand beside something one lies on, in the middle of its length first: at the side of its local -x or +x (`sides`: which
// have a motion). `column`: the lying one's place across it; the other has to be next to that.
bool JobSystem::attendBeside(Entity pawn, const Footprint& footprint, int column, const bool (&sides)[2], bool preferPlus, CellPos& stand) const {
    const CellRect rect = footprint.rect();
    const CellPos hers = cellOf(things_.registry().get<Position>(pawn));
    for (const bool plus : {preferPlus, !preferPlus}) {
        if (!sides[plus ? 1 : 0] || column != (plus ? footprint.sizeX - 1 : 0)) {
            continue;
        }
        for (int k = 0; k < footprint.sizeY; ++k) {
            const int along = (footprint.sizeY / 2 + k) % footprint.sizeY;
            float x = 0.0f;
            float y = 0.0f;
            footprintPoint(rect, footprint.sizeX, footprint.sizeY, footprint.rotation, plus ? static_cast<float>(footprint.sizeX) + 0.5f : -0.5f,
                           static_cast<float>(along) + 0.5f, x, y);
            const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), rect.level};
            if (map_.inBounds(c) && map_.walkable(c) && map_.buildingAt(c) == kNoEntity && !reservedByOther(JobTarget{kNoEntity, c}, pawn) &&
                canReach(hers, c)) {
                stand = c;
                return true;
            }
        }
    }
    return false;
}

// The nearest free place of the service's best kind with room beside it for whoever does it. A stool: on any side; a chair:
// behind its back; a table or their own bed: on a side there is a motion for.
bool JobSystem::attendSeat(Entity pawn, Entity client, int service, Entity& seat, CellPos& seatCell, CellPos& stand) const {
    const entt::registry& reg = things_.registry();
    const AttendantService& serves = attendants_->rules().services[static_cast<size_t>(service)];
    const Position& at = reg.get<Position>(client);
    const CellPos from = cellOf(at);
    const CellPos hers = cellOf(reg.get<Position>(pawn));
    const float range = serves.seatRange >= 0.0f ? serves.seatRange : attendants_->rules().seatRange;
    // On the front one day, on the back another, where there is room on both sides.
    const bool preferPlus = ((static_cast<uint64_t>(entt::to_integral(client)) * 0x9E3779B9ULL + static_cast<uint64_t>(time_.seconds / kSecondsPerDay)) & 1U) != 0;
    for (const AttendantSeat& kind : serves.seats) {
        if (!kind.kind.valid()) {
            // Their own bed, with nobody asleep in it: not a bunk, and at a height one can lean over.
            const Entity bed = bedOf(client);
            CellPos slot;
            if (bed == kNoEntity || reg.all_of<Unowned>(bed) || !bedSlotCell(bed, client, slot)) {
                continue;
            }
            const Def& def = defs_.get(reg.get<Thing>(bed).def);
            const double height = def.number("visual.sleepHeight", static_cast<double>(kAttendBedM));
            const float dx = static_cast<float>(slot.x) + 0.5f - at.x;
            const float dy = static_cast<float>(slot.y) + 0.5f - at.y;
            if (def.flag("building.bunk") || height < 0.35 || height > 0.75 || slot.level != from.level || dx * dx + dy * dy > range * range ||
                reservedByOther(JobTarget{kNoEntity, slot}, client) || !canReach(from, slot)) {
                continue;
            }
            const std::vector<Entity>& owners = reg.get<Bed>(bed).owners;
            if (std::any_of(owners.begin(), owners.end(), [&](Entity owner) {
                    const Worker* other = reg.valid(owner) ? reg.try_get<Worker>(owner) : nullptr;
                    return other != nullptr && jobIsLyingDown(other->job) && other->job.thing == bed;
                })) {
                continue;
            }
            const Footprint& footprint = reg.get<Footprint>(bed);
            // Their place across it goes by the order of the owners, as they sleep in it (SimMotions.cpp).
            const int column = static_cast<int>(std::find(owners.begin(), owners.end(), client) - owners.begin()) % footprint.sizeX;
            if (attendBeside(pawn, footprint, column, kind.sides, preferPlus, stand)) {
                seat = bed;
                seatCell = slot;
                return true;
            }
            continue;
        }
        const Def& def = defs_.get(kind.kind);
        const bool anySide = def.flag("visual.seatAnyWay");
        float best = range * range;
        bool found = false;
        for (const auto [thing, info, footprint] : reg.view<const Thing, const Footprint>().each()) {
            if (info.def != kind.kind || !things_.spawned(thing) || reg.any_of<Toppled, Unowned>(thing)) {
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
            bool room = false;
            CellPos where;
            if (footprint.sizeX != footprint.sizeY) {
                room = attendBeside(pawn, footprint, 0, kind.sides, preferPlus, where);
            } else {
                // Behind the back first; that is the only place at a chair with one.
                for (const auto& [lx, ly] : {std::pair<float, float>{0.5f, -0.5f}, {1.5f, 0.5f}, {-0.5f, 0.5f}, {0.5f, 1.5f}}) {
                    float x = 0.0f;
                    float y = 0.0f;
                    footprintPoint(rect, footprint.sizeX, footprint.sizeY, footprint.rotation, lx, ly, x, y);
                    const CellPos c{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), rect.level};
                    if (map_.inBounds(c) && map_.walkable(c) && map_.buildingAt(c) == kNoEntity && !reservedByOther(JobTarget{kNoEntity, c}, pawn) &&
                        canReach(hers, c)) {
                        room = true;
                        where = c;
                    }
                    if (room || !anySide) {
                        break;
                    }
                }
            }
            if (room) {
                found = true;
                best = dist;
                seat = thing;
                seatCell = on;
                stand = where;
            }
        }
        if (found) {
            return true;
        }
    }
    return false;
}

bool JobSystem::massageFits(Entity giver, Entity client) const {
    const int service = attendants_ != nullptr ? attendants_->casualFor(giver, client) : -1;
    Entity seat = kNoEntity;
    CellPos seatCell;
    CellPos stand;
    return service >= 0 && !reservedByOther(JobTarget{client, CellPos{}}, giver) && attendSeat(giver, client, service, seat, seatCell, stand);
}

bool JobSystem::startMassage(Entity giver, Entity client) {
    if (!massageFits(giver, client)) {
        return false;
    }
    if (things_.registry().get<Worker>(giver).job.type != JobType::None) {
        endJob(giver, JobEnd::Interrupted, "off to give a massage");
    }
    Job job;
    job.type = JobType::Attend;
    job.site = client;
    job.count = attendants_->casualFor(giver, client);
    job.cell = cellOf(things_.registry().get<Position>(client));
    startJob(giver, std::move(job));
    return true;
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

JobSystem::StepResult JobSystem::attendInvite(Entity pawn, Job& job, std::string& why) {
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
    } else if (service.casual) {
        why = "there is no place for it now";
        return StepResult::Failed;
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
