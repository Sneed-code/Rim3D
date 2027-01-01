// What the player's party does with its hands and feet (docs/design/party.md): walks along with him, does what he does, looks
// for something useful round him. Part of the job system; PlayerParty says who, where and what for.
#include "ColonySim/Jobs.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Needs.h"
#include "ColonySim/PlayerParty.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr int64_t kFollowLookEvery = 45;    // game seconds between two looks for work, standing by him
constexpr int64_t kFollowPathEvery = 2;     // and between two ways asked for
constexpr int64_t kFollowRetryAfter = 45;   // after there was none
constexpr float kFollowTendRadius = 12.0f;  // metres from him a bleeding friend is seen to while he only stops for a moment
constexpr float kFollowKeepM = 50.0f;       // somebody tending or eating finishes while he is this near

}  // namespace

// Any work of one kind within `radius` of (x, y), whatever its Work tab says: the player does the same.
bool JobSystem::thinkWorkNear(Entity pawn, Job& out, int workType, bool whatever) {
    entt::registry& reg = things_.registry();
    const WorkSettings* settings = reg.try_get<WorkSettings>(pawn);
    if (settings == nullptr || workType < 0 || static_cast<size_t>(workType) >= workTypes_.size() || static_cast<size_t>(workType) >= settings->entries.size()) {
        return false;
    }
    const WorkPriority& entry = settings->entries[static_cast<size_t>(workType)];
    if (entry.disabled || (!whatever && entry.priority == 0) ||
        (reg.all_of<Colonist>(pawn) && !fitToWork(pawn))) {
        return false;
    }
    candidates_.clear();
    const WorkType& type = workTypes_[static_cast<size_t>(workType)];
    for (size_t g = 0; g < type.givers.size(); ++g) {
        const size_t first = candidates_.size();
        type.givers[g]->scan(*this, pawn, candidates_);
        for (size_t i = first; i < candidates_.size(); ++i) {
            candidates_[i].workType = static_cast<uint16_t>(workType);
            candidates_[i].giver = static_cast<uint16_t>(g);
        }
    }
    return pickCandidate(pawn, out, -1);
}

// Something useful round the player: what he does, else its own work, else carrying.
bool JobSystem::thinkPartyWork(Entity pawn, Job& out) {
    const PartyRules& rules = party_->rules();
    const PartyCopy copy = party_->copying();
    bool found = false;
    if (copy.type != JobType::None && copy.workType.valid()) {
        const int work = workTypeIndex(copy.workType);
        const bool marks = copy.type == JobType::Mine || copy.type == JobType::CutPlant || copy.type == JobType::HarvestPlant;
        nearOnly_.r = marks ? rules.markRadius : rules.workRadius;
        found = thinkWorkNear(pawn, out, work, true);
        if (!found && marks && canDoWork(pawn, work)) {
            CellPos cell;
            found = party_->pickLike(pawn, copy, cell) && thinkWorkNear(pawn, out, work, true);
        }
    }
    nearOnly_.r = rules.workRadius;
    found = found || thinkWorkPass(pawn, out, false);
    if (!found) {
        found = thinkWorkNear(pawn, out, workTypeIndex(defs_.idOf("WorkTypes", "Hauling")), true);
    }
    return found;
}

bool JobSystem::canDoWork(Entity pawn, int workType) const {
    const entt::registry& reg = things_.registry();
    const WorkSettings* settings = reg.try_get<WorkSettings>(pawn);
    return settings != nullptr && workType >= 0 && static_cast<size_t>(workType) < settings->entries.size() &&
           !settings->entries[static_cast<size_t>(workType)].disabled && (!reg.all_of<Colonist>(pawn) || fitToWork(pawn));
}

void JobSystem::partyStep(Entity pawn) {
    entt::registry& reg = things_.registry();
    const PartyDo todo = party_->todo(pawn);
    const PartyMember& m = reg.get<PartyMember>(pawn);
    const Position& pos = reg.get<Position>(pawn);
    Mover& mover = reg.get<Mover>(pawn);
    const bool machine = reg.all_of<ColonyMech>(pawn);
    const Needs* needs = reg.try_get<Needs>(pawn);
    const bool starving = needs != nullptr && needs->food < rules_.foodRavenousBelow;
    nearOnly_ = NearOnly{};
    if (todo == PartyDo::Stay) {
        nearOnly_.x = static_cast<float>(m.post.x) + 0.5f;
        nearOnly_.y = static_cast<float>(m.post.y) + 0.5f;
        nearOnly_.r = party_->rules().workRadius;
    } else {
        party_->centre(nearOnly_.x, nearOnly_.y);
        nearOnly_.r = party_->rules().workRadius;
    }
    const float away = std::hypot(pos.x - nearOnly_.x, pos.y - nearOnly_.y);

    if (todo == PartyDo::Sit) {
        if (reg.get<Worker>(pawn).job.type != JobType::None) {
            endJob(pawn, JobEnd::Interrupted, "it rides along");
        }
        nearOnly_ = NearOnly{};
        return;
    }
    const auto current = [&]() -> const Job& { return reg.get<Worker>(pawn).job; };
    // He goes on: whatever it was at stays there, but a friend being bandaged is, and a starving one finishes its meal.
    if (todo == PartyDo::Follow && current().type != JobType::None && current().type != JobType::FollowPlayer && !current().forced &&
        !((current().type == JobType::TendPatient || (current().type == JobType::Ingest && current().step > 0)) && away < kFollowKeepM &&
          !party_->lead().over)) {
        endJob(pawn, JobEnd::Interrupted, "goes along with the player");
        dropCarried(pawn);
    }
    // Called from the other side of the base: it comes, unless it is in the middle of something nobody should be called from.
    if (todo == PartyDo::Near && current().type != JobType::None && !current().forced && away > party_->rules().workRadius + 8.0f &&
        !reg.all_of<Carrying>(pawn)) {
        switch (current().type) {
            case JobType::FollowPlayer:
            case JobType::TendPatient:
            case JobType::Operate:
            case JobType::Rescue:
            case JobType::Ingest:
            case JobType::SeekWarmth:
            case JobType::SeekShelter:
                break;
            case JobType::LayDown:
                if (needs != nullptr && needs->rest < rules_.napBelow) {
                    break;  // dead tired
                }
                [[fallthrough]];
            default: endJob(pawn, JobEnd::Interrupted, "called by the player"); break;
        }
    }
    if (todo == PartyDo::Stay && current().type == JobType::None && away > 3.0f) {
        Job back;
        back.type = JobType::FollowPlayer;
        back.cell = CellPos{-1, -1, 0};
        startJob(pawn, std::move(back));
    }
    const bool standing = current().type == JobType::None || (current().type == JobType::FollowPlayer && current().walk == 0);
    const bool look = current().type == JobType::None ||
                      (standing && (now() + static_cast<int64_t>(entt::to_integral(pawn))) % kFollowLookEvery == 0);
    if (look && !party_->lead().over) {
        Job job;
        bool found = false;
        if (!machine && todo == PartyDo::Follow) {
            // Only what can't wait, and only while he stands still or walks no further than round the corner.
            const float wide = nearOnly_.r;
            nearOnly_.r = kFollowTendRadius;
            if (away < kFollowTendRadius && m.carry == kNoEntity && !m.ride && !reg.any_of<HandCarry, Rider, MountUp>(pawn) && mover.arrived()) {
                found = thinkSelfTend(pawn, job) || thinkEmergency(pawn, job);
            }
            nearOnly_.r = wide;
            if (!found && starving && now() >= needs->foodSearchAfter && !m.behind) {
                found = findFood(pawn, job) && std::hypot(static_cast<float>(job.cell.x) - nearOnly_.x, static_cast<float>(job.cell.y) - nearOnly_.y) < nearOnly_.r;
                if (!found) {
                    job = Job{};
                    reg.get<Needs>(pawn).foodSearchAfter = now() + idleSeconds_;
                }
            }
        } else if (!machine) {
            found = thinkEmergency(pawn, job) || thinkSelfTend(pawn, job) || thinkNeeds(pawn, job);
            if (!found && party_->lead().pawn != kNoEntity && reg.valid(party_->lead().pawn) && reg.all_of<Worker>(party_->lead().pawn) &&
                reg.get<Worker>(party_->lead().pawn).job.type == JobType::LayDown) {
                found = thinkSchedule(pawn, job);  // he sleeps: so may they
            }
            found = found || thinkTemperature(pawn, job);
        }
        if (!found && todo == PartyDo::Near) {
            found = thinkPartyWork(pawn, job);
        }
        if (found) {
            if (current().type != JobType::None) {
                endJob(pawn, JobEnd::Interrupted, "found something to do");
            }
            startJob(pawn, std::move(job));
        }
    }
    if (current().type == JobType::None) {
        Job follow;
        follow.type = JobType::FollowPlayer;
        follow.cell = CellPos{-1, -1, 0};
        startJob(pawn, std::move(follow));
    } else if (current().type != JobType::FollowPlayer && !machine && todo != PartyDo::Follow) {
        interruptForNeeds(pawn);
        interruptForCold(pawn);
        interruptForEmergency(pawn);
        // The same sense as at home: who can't any more lets go.
        if (const Job& job = reg.get<Worker>(pawn).job; job.type != JobType::None && job.workType.valid() && reg.all_of<Colonist>(pawn) && !fitToWork(pawn)) {
            endJob(pawn, JobEnd::Interrupted, "it is too ill to work");
        }
    }
    nearOnly_ = NearOnly{};
    if (reg.get<Worker>(pawn).job.type != JobType::None) {
        tickJob(pawn);
        reg.get<Mover>(pawn).hold = atItsPlace(pawn) && reg.get<Worker>(pawn).job.type != JobType::FollowPlayer;
    }
}

// Walking to where it belongs, which moves: a new way whenever that is far enough from where this one ends. It never waits for
// one standing still: it goes on along the old way until the new one is there.
JobSystem::StepResult JobSystem::followWork(Entity pawn, Job& job) {
    entt::registry& reg = things_.registry();
    const PartyMember* m = reg.try_get<PartyMember>(pawn);
    if (party_ == nullptr || m == nullptr || !m->with) {
        return StepResult::Next;  // no longer with the player: its own life goes on
    }
    Mover& mover = reg.get<Mover>(pawn);
    const Position& pos = reg.get<Position>(pawn);
    const CellPos to = m->to;
    const auto go = [&] {
        const int64_t wait = job.until;
        if (party_->careful()) {
            mover.walkTo(pos.x, pos.y, std::move(mover.path));  // cell by cell: no corner cut
        } else {
            std::vector<CellPos> way = std::move(mover.path);
            smoothPath(map_, pos.x, pos.y, way, pos.level);
            mover.walkTo(pos.x, pos.y, std::move(way));
        }
        job.until = wait;
        job.walk = 2;
    };
    if (job.walk == 1) {
        if (pathfinder_.status(job.path) == PathStatus::Queued) {
            return StepResult::Running;
        }
        std::vector<CellPos> way;
        const bool found = pathfinder_.takePath(job.path, way);
        job.path = PathTicket{};
        if (found) {
            mover.path = std::move(way);
            mover.next = 0;
            mover.gaveUp = false;
            go();
        } else {
            job.walk = mover.arrived() ? 0 : 2;
            job.until = now() + kFollowRetryAfter;
            job.cell = to;  // there is no way: asked again when the place has moved, or after a while
        }
        return StepResult::Running;
    }
    if (to.x < 0) {
        return StepResult::Running;
    }
    if (job.walk == 2 && (mover.arrived() || mover.gaveUp)) {
        job.walk = 0;
        if (mover.gaveUp) {
            mover.gaveUp = false;
            job.cell = CellPos{-1, -1, 0};
        }
    }
    const float fromPlace = std::hypot(static_cast<float>(to.x) + 0.5f - pos.x, static_cast<float>(to.y) + 0.5f - pos.y);
    const bool there = to.level == pos.level && fromPlace < (job.walk == 0 ? 1.3f : 0.0f);
    if (there) {
        return StepResult::Running;
    }
    // The further off, the less a metre matters to the way.
    const float moved = job.cell.x < 0 || job.cell.level != to.level ? 1.0e6f : std::hypot(static_cast<float>(job.cell.x - to.x), static_cast<float>(job.cell.y - to.y));
    const bool stale = job.walk == 0 ? (moved > 0.5f || now() >= job.until) : moved > std::max(0.9f, fromPlace * 0.2f);
    if (!stale || (job.walk == 2 && now() < job.until)) {
        return StepResult::Running;
    }
    job.cell = to;
    job.until = now() + kFollowPathEvery;
    std::vector<CellPos> way;
    if (party_->route(pawn, to, way)) {
        mover.path = std::move(way);
        mover.next = 0;
        mover.gaveUp = false;
        go();
    } else if (!(cellOf(pos) == to)) {
        job.path = pathfinder_.request(cellOf(pos), to);
        job.walk = 1;
    }
    return StepResult::Running;
}

}  // namespace colony
