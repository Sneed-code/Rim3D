// Work on the water (docs/design/fishing.md, boats.md): Fish with a line from a bank or a jetty, or empty a trap or a set net;
// CrewBoat takes a boat out to the fishing ground (BoatSystem sails it from there); LoadBoat carries goods into a hold.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Boats.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

namespace colony {

namespace {

constexpr float kWaterTrapSteps = 240.0f;   // up with it, out with the fish, down again: eight seconds
constexpr float kWaterNibbleSteps = 300.0f;  // how often it is worked out how they bite
constexpr int kWaterSpotsLooked = 60;

float waterDistSq(CellPos a, CellPos b) { return static_cast<float>((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

class FishGiver final : public WorkGiver {
public:
    const char* task() const override { return "Fish"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const FishingSystem* fishing = jobs.fishing();
        if (fishing == nullptr || !jobs.canUseHands(pawn)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const CellPos from = cellOf(reg.get<Position>(pawn));
        // Traps and nets worth coming for.
        for (const auto [e, trap, thing, pos] : reg.view<const TrapCatch, const Thing, const Position>().each()) {
            const TrapSpec& spec = fishing->trapSpec(thing.def);
            CellPos stand;
            if (spec.valid && trap.held() >= spec.emptyAt && jobs.things().spawned(e) && !reg.all_of<Forbidden>(e) &&
                jobs.construction().workCell(reg.get<Footprint>(e).rect(), from, stand)) {
                out.push_back(WorkCandidate{JobTarget{e, CellPos{}}, waterDistSq(from, cellOf(pos)), 0, 0, true, stand});
            }
        }
        for (const FishingZone& z : fishing->zones()) {
            if (!z.on) {
                continue;
            }
            // The nearest few free places on its banks. A long shore isn't looked over whole for every pawn.
            const std::vector<FishingSystem::Spot>& spots = fishing->spots(z);
            const size_t every = std::max<size_t>(1, spots.size() / static_cast<size_t>(kWaterSpotsLooked));
            for (size_t i = static_cast<size_t>(entt::to_integral(pawn)) % every; i < spots.size(); i += every) {
                const FishingSystem::Spot& s = spots[i];
                if (static_cast<double>(fishing->densityAt(s.water)) <= z.keep) {
                    continue;
                }
                const JobTarget target{kNoEntity, s.stand};
                if (!jobs.reservedByOther(target, pawn)) {
                    out.push_back(WorkCandidate{target, waterDistSq(from, s.stand), 0, 0, true, s.stand});
                }
            }
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const FishingSystem* fishing = jobs.fishing();
        const entt::registry& reg = jobs.things().registry();
        const CellPos from = cellOf(reg.get<Position>(pawn));
        out = Job{};
        out.type = JobType::Fish;
        if (candidate.target.thing != kNoEntity) {
            out.site = candidate.target.thing;
            return jobs.things().spawned(out.site) && jobs.construction().workCell(reg.get<Footprint>(out.site).rect(), from, out.cell) &&
                   jobs.canReach(from, out.cell);
        }
        out.cell = candidate.target.cell;
        CellPos water;
        if (!jobs.canReach(from, out.cell) || !fishing->floatFrom(out.cell, water)) {
            return false;
        }
        for (const FishingZone& z : fishing->zones()) {
            if (z.on && z.rect.contains(water)) {
                out.bill = z.id;
                break;
            }
        }
        // Under ice, or nothing that bites at this depth and hour.
        return out.bill != 0 && fishing->secondsPerFish(water, 1.0, jobs.calendarNow()) > 0.0;
    }
};

class CrewBoatGiver final : public WorkGiver {
public:
    const char* task() const override { return "CrewBoats"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const BoatSystem* boats = jobs.boats();
        if (boats == nullptr || boats->all().empty() || !jobs.canUseHands(pawn)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        for (const BoatState& b : boats->all()) {
            const Aircraft* a = jobs.boatHulls()->find(b.craft);
            CellPos stand;
            if (a == nullptr || spokenFor(jobs, b.craft, pawn) || !boats->wantsCrew(b.craft) || !jobs.boatHulls()->boatLanding(*a, at.x, at.y, stand)) {
                continue;
            }
            out.push_back(WorkCandidate{JobTarget{kNoEntity, stand}, waterDistSq(cellOf(at), stand), 0, 0, true, stand});
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const BoatSystem* boats = jobs.boats();
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        for (const BoatState& b : boats->all()) {
            const Aircraft* a = jobs.boatHulls()->find(b.craft);
            CellPos stand;
            if (a == nullptr || spokenFor(jobs, b.craft, pawn) || !boats->wantsCrew(b.craft) ||
                !jobs.boatHulls()->boatLanding(*a, at.x, at.y, stand) || stand != candidate.target.cell || !jobs.canReach(cellOf(at), stand)) {
                continue;
            }
            out = Job{};
            out.type = JobType::CrewBoat;
            out.bill = b.craft;
            out.cell = stand;
            return true;
        }
        return false;
    }

private:
    static bool spokenFor(JobSystem& jobs, uint32_t craft, Entity pawn) {
        for (const auto [e, w] : jobs.things().registry().view<const Worker>().each()) {
            if (e != pawn && w.job.type == JobType::CrewBoat && w.job.bill == craft) {
                return true;
            }
        }
        return false;
    }
};

class LoadBoatGiver final : public WorkGiver {
public:
    const char* task() const override { return "LoadBoats"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const BoatSystem* boats = jobs.boats();
        if (boats == nullptr || !jobs.canUseHands(pawn) ||
            std::none_of(boats->all().begin(), boats->all().end(), [](const BoatState& b) { return !b.wanted.empty(); })) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const CellPos from = cellOf(reg.get<Position>(pawn));
        for (const auto [e, thing, pos, stack] : reg.view<const Thing, const Position, const StackCount>().each()) {
            (void)stack;
            if (pos.level != 0 || reg.all_of<Forbidden>(e) || !jobs.things().spawned(e)) {
                continue;
            }
            for (const BoatState& b : boats->all()) {
                if (boats->wantedOf(b.craft, thing.def) > onTheWay(jobs, b.craft, thing.def, pawn)) {
                    out.push_back(WorkCandidate{JobTarget{e, CellPos{}}, waterDistSq(from, cellOf(pos)), 0, 0, false, CellPos{}});
                    break;
                }
            }
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const BoatSystem* boats = jobs.boats();
        const entt::registry& reg = jobs.things().registry();
        const Entity stack = candidate.target.thing;
        if (!jobs.things().spawned(stack) || jobs.reservedByOther(JobTarget{stack, CellPos{}}, pawn)) {
            return false;
        }
        const DefId item = reg.get<Thing>(stack).def;
        const Position& pos = reg.get<Position>(stack);
        for (const BoatState& b : boats->all()) {
            const int need = boats->wantedOf(b.craft, item) - onTheWay(jobs, b.craft, item, pawn);
            const Aircraft* a = jobs.boatHulls()->find(b.craft);
            CellPos stand;
            if (need <= 0 || a == nullptr || !jobs.boatHulls()->boatLanding(*a, pos.x, pos.y, stand) || !jobs.canReach(cellOf(pos), stand)) {
                continue;
            }
            out = Job{};
            out.type = JobType::LoadBoat;
            out.thing = stack;
            out.bill = b.craft;
            out.cell = stand;
            out.count = std::min({need, jobs.carryLimit(pawn, item), reg.get<StackCount>(stack).count});
            return out.count > 0;
        }
        return false;
    }

private:
    // What others are bringing already.
    static int onTheWay(JobSystem& jobs, uint32_t craft, DefId item, Entity pawn) {
        const entt::registry& reg = jobs.things().registry();
        int n = 0;
        for (const auto [e, w] : reg.view<const Worker>().each()) {
            if (e != pawn && w.job.type == JobType::LoadBoat && w.job.bill == craft && reg.valid(w.job.thing) &&
                reg.get<Thing>(w.job.thing).def == item) {
                n += w.job.count;
            }
        }
        return n;
    }
};

}  // namespace

void addWaterWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers) {
    givers.push_back(std::make_unique<FishGiver>());
    givers.push_back(std::make_unique<CrewBoatGiver>());
    givers.push_back(std::make_unique<LoadBoatGiver>());
}

bool JobSystem::failCheckWater(Entity pawn, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    if (job.type == JobType::Fish) {
        if (job.site != kNoEntity) {
            const TrapCatch* trap = things_.spawned(job.site) ? reg.try_get<TrapCatch>(job.site) : nullptr;
            if (trap == nullptr || trap->held() == 0) {
                why = "the trap is empty";
                return false;
            }
            return true;
        }
        const FishingZone* z = fishing_ != nullptr ? fishing_->zone(job.bill) : nullptr;
        if (z == nullptr || !z->on) {
            why = "nobody is to fish there any more";
            return false;
        }
        return true;
    }
    const Aircraft* a = boatHulls_ != nullptr ? boatHulls_->find(job.bill) : nullptr;
    if (a == nullptr || boats_->find(job.bill) == nullptr || boatHulls_->hullGap(*a, static_cast<float>(job.cell.x) + 0.5f, static_cast<float>(job.cell.y) + 0.5f) > 3.0f) {
        why = "the boat has gone";
        return false;
    }
    if (job.type == JobType::CrewBoat) {
        if (a->rider != kNoEntity) {
            why = "somebody else took it out";
            return false;
        }
        return true;
    }
    if (job.step > kLoadBoatPickUpStep) {
        const Carrying* carrying = reg.try_get<Carrying>(pawn);
        if (carrying == nullptr || carrying->thing != job.thing || !reg.valid(job.thing)) {
            why = "it lost what it carried";
            return false;
        }
    } else if (!things_.spawned(job.thing) || boats_->wantedOf(job.bill, reg.get<Thing>(job.thing).def) <= 0) {
        why = "the boat wants no more of it";
        return false;
    }
    return true;
}

double JobSystem::fishingSpeed(Entity pawn) const {
    return fishing_->speedFor(skillLevel(pawn, "Animals"), manipulationOf(pawn)) * workFactor(pawn);
}

double JobSystem::fishingYield(Entity pawn) const { return fishing_->yieldFor(skillLevel(pawn, "Animals"), manipulationOf(pawn)); }

JobSystem::StepResult JobSystem::fishWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (cellOf(reg.get<Position>(pawn)) != job.cell) {
        why = "the pawn left its place by the water";
        return StepResult::Failed;
    }
    const CellRect feet{job.cell.x, job.cell.y, 1, 1, job.cell.level};
    if (job.site != kNoEntity) {
        if (job.progress <= 0.0f) {
            pawnDid(pawn, PawnAction::Build, job.site);
        }
        job.progress += static_cast<float>(std::max(0.1f, workFactor(pawn)));
        if (job.progress < kWaterTrapSteps) {
            return StepResult::Running;
        }
        for (const auto& [item, count] : fishing_->emptyTrap(job.site)) {
            construction_.dropNear(item, count, feet);
        }
        learnSkill(pawn, "Animals", fishing_->numbers().xpPerSecond * static_cast<double>(kWaterTrapSteps));
        return StepResult::Next;
    }
    CellPos water;
    if (!fishing_->floatFrom(job.cell, water)) {
        why = "there is no water to fish from here";
        return StepResult::Failed;
    }
    if (Posture* posture = reg.try_get<Posture>(pawn)) {
        const float dx = static_cast<float>(water.x - job.cell.x);
        const float dy = static_cast<float>(water.y - job.cell.y);
        const float d = std::max(0.01f, std::sqrt(dx * dx + dy * dy));
        posture->facingX = dx / d;
        posture->facingY = dy / d;
    }
    // `until` counts the steps with the line in; `progress` is the share of the next fish.
    const double speed = fishingSpeed(pawn);
    learnSkill(pawn, "Animals", fishing_->numbers().xpPerSecond);
    if (static_cast<double>(++job.until) * speed >= fishing_->numbers().batchSeconds) {
        return StepResult::Next;
    }
    if (job.until % static_cast<int64_t>(kWaterNibbleSteps) != 0) {
        return StepResult::Running;
    }
    const double each = fishing_->secondsPerFish(water, fishingYield(pawn), calendarNow());
    const FishingZone* z = fishing_->zone(job.bill);
    if (each <= 0.0 || z == nullptr || static_cast<double>(fishing_->densityAt(water)) <= z->keep) {
        return StepResult::Next;  // they have stopped biting, or enough is taken
    }
    job.progress += static_cast<float>(static_cast<double>(kWaterNibbleSteps) * speed / each);
    while (job.progress >= 1.0f) {
        job.progress -= 1.0f;
        const FishHaul haul = fishing_->land(water, FishGear::Line, each / fishing_->numbers().batchSeconds, calendarNow());
        if (!haul.item.valid()) {
            return StepResult::Next;
        }
        ++job.count;
        construction_.dropNear(haul.item, haul.count, feet);
        if (haul.hurt > 0.0f && fishBite_) {
            fishBite_(pawn, haul.hurts, haul.hurt);
        }
    }
    return StepResult::Running;
}

JobSystem::StepResult JobSystem::boardBoat(Entity pawn, Job& job, std::string& why) {
    const uint32_t craft = job.bill;
    if (riding_ == nullptr || !boats_->wantsCrew(craft)) {
        why = "the boat isn't going out";
        return StepResult::Failed;
    }
    if (!riding_->mountCraft(pawn, craft, 0, true, why)) {
        return StepResult::Failed;
    }
    if (!boats_->startTrip(craft)) {
        std::string ignored;
        riding_->dismount(pawn, ignored);
        why = "there is no way to the fishing ground by water";
        return StepResult::Failed;
    }
    return StepResult::Next;
}

JobSystem::StepResult JobSystem::stowInBoat(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (cellOf(reg.get<Position>(pawn)) != job.cell) {
        why = "the pawn left its place beside the boat";
        return StepResult::Failed;
    }
    const Entity carried = job.thing;
    const int count = reg.get<StackCount>(carried).count;
    const int in = boats_->load(job.bill, reg.get<Thing>(carried).def, count);
    if (in <= 0) {
        why = "the hold is full";
        return StepResult::Failed;
    }
    pawnDid(pawn, PawnAction::PutDown, carried);
    if (in < count) {
        reg.get<StackCount>(carried).count = count - in;
        dropCarried(pawn);
        return StepResult::Next;
    }
    reg.remove<Carrying>(pawn);
    things_.destroy(carried);
    return StepResult::Next;
}

}  // namespace colony
