// Hunting and butchering (task N2, docs/design/hunting.md): the Hunting work type's scanner and the Hunt job, the Hauling work
// type's corpse scanner and the HaulCorpse job, and the Butcher job a butcher table's bill makes.
#include "ColonySim/Animals.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Things.h"
#include "ColonySim/Zones.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

// How close a pawn must be to lift a corpse (the same as for lifting a downed colonist).
constexpr float kHuntLiftReach = 1.8f;

// The range of the gun in the pawn's hands, in metres; 0 for a pawn with no gun (a melee weapon is no hunting weapon).
float huntGunRange(JobSystem& jobs, Entity pawn) {
    CombatSystem* combat = jobs.combat();
    const entt::registry& reg = jobs.things().registry();
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (combat == nullptr || gear == nullptr || gear->weapon == kNoEntity || !reg.valid(gear->weapon)) {
        return 0.0f;
    }
    GunStats stats;
    return combat->gunStats(reg.get<Thing>(gear->weapon).def, stats) ? stats.range : 0.0f;
}

// How big the animal looks to a shooter against a standing man: the height of the point shooters aim at on it (its chest) over
// a man's. 1 when it can't be told.
constexpr float kHuntManAimHeight = 1.15f;  // HumanHitboxes, standing

float huntTargetScale(JobSystem& jobs, Entity animal) {
    CombatSystem* combat = jobs.combat();
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    if (combat == nullptr || !combat->aimPoint(animal, x, y, z)) {
        return 1.0f;
    }
    const Position& pos = jobs.things().registry().get<Position>(animal);
    return std::clamp((z - jobs.map().heightAt(pos.x, pos.y, Map::footLevel(pos.level))) / kHuntManAimHeight, 0.05f, 1.0f);
}

bool huntDead(const entt::registry& reg, Entity e) {
    const Health* h = reg.try_get<Health>(e);
    return h != nullptr && h->dead;
}

float huntDistSq(const Position& a, const Position& b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return dx * dx + dy * dy;
}

// Hunting (RimWorld's WorkGiver_HunterHunt): a colonist with a gun in its hands goes after a wild animal marked for the hunt.
class HuntGiver final : public WorkGiver {
public:
    const char* task() const override { return "HuntDesignated"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        if (jobs.husbandry() == nullptr || !jobs.canUseHands(pawn) || huntGunRange(jobs, pawn) <= 0.0f) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        const double avoidChance = jobs.husbandry()->rules().huntAvoidManhunterChance;
        reg.view<const Animal, const AnimalCare, const Position>().each(
            [&](Entity animal, const Animal& a, const AnimalCare& care, const Position& pos) {
                if (!care.markHunt || !a.wild || pos.level != at.level || huntDead(reg, animal)) {
                    return;
                }
                // A bear or a boar that turns on its hunter is no animal to send a colonist after.
                if (static_cast<double>(jobs.husbandry()->animals().manhunterChanceOf(animal)) >= avoidChance) {
                    return;
                }
                out.push_back(WorkCandidate{JobTarget{animal, CellPos{}}, huntDistSq(at, pos), 0, 0, false, CellPos{}});
            });
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        const entt::registry& reg = jobs.things().registry();
        const Entity animal = candidate.target.thing;
        if (!reg.valid(animal) || huntDead(reg, animal)) {
            return false;
        }
        out = Job{};
        out.type = JobType::Hunt;
        out.site = animal;
        out.cell = cellOf(reg.get<Position>(animal));
        out.count = static_cast<int>(reg.get<Health>(animal).injuries.size());  // a new wound restarts the hunt's clock
        return true;
    }
};

// Carrying a hunted or slaughtered animal's corpse to a stockpile (the corpses of RimWorld's WorkGiver_HaulGeneral).
class HaulCorpsesGiver final : public WorkGiver {
public:
    const char* task() const override { return "HaulCorpses"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const Husbandry* hu = jobs.husbandry();
        const entt::registry& reg = jobs.things().registry();
        if (hu == nullptr || jobs.zones().stockpiles().empty() || reg.all_of<Animal>(pawn) || !jobs.canUseHands(pawn)) {
            return;
        }
        const Position& at = reg.get<Position>(pawn);
        reg.view<const Animal, const Position>().each([&](Entity animal, const Animal&, const Position& pos) {
            if (pos.level != at.level || !hu->wantsHauling(animal) || jobs.zones().stockpileAt(cellOf(pos)) != nullptr) {
                return;
            }
            out.push_back(WorkCandidate{JobTarget{animal, CellPos{}}, huntDistSq(at, pos), 0, 0, false, CellPos{}});
        });
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const entt::registry& reg = jobs.things().registry();
        const Entity corpse = candidate.target.thing;
        if (!jobs.husbandry()->wantsHauling(corpse)) {
            return false;
        }
        const Position& there = reg.get<Position>(corpse);
        const CellPos from = cellOf(there);
        const DefId def = reg.get<Thing>(corpse).def;
        // Cells where another corpse lies already.
        std::vector<CellPos> taken;
        reg.view<const Animal, const Position>().each([&](Entity other, const Animal&, const Position& pos) {
            if (other != corpse && huntDead(reg, other)) {
                taken.push_back(cellOf(pos));
            }
        });
        bool found = false;
        float bestDist = 0.0f;
        CellPos best;
        for (const StockpileZone& zone : jobs.zones().stockpiles()) {
            if (!zone.allows(def)) {
                continue;
            }
            for (const CellPos& cell : zone.cells) {
                const float dx = static_cast<float>(cell.x - from.x);
                const float dy = static_cast<float>(cell.y - from.y);
                const float dist = dx * dx + dy * dy;
                if ((found && dist >= bestDist) || cell.level != there.level || !jobs.map().walkable(cell) ||
                    !jobs.things().itemsAt(cell).empty() || std::find(taken.begin(), taken.end(), cell) != taken.end() ||
                    jobs.reservedByOther(JobTarget{kNoEntity, cell}, pawn) || !jobs.canReach(cellOf(reg.get<Position>(pawn)), from) ||
                    !jobs.canReach(from, cell)) {
                    continue;
                }
                found = true;
                bestDist = dist;
                best = cell;
            }
        }
        if (!found) {
            return false;
        }
        out = Job{};
        out.type = JobType::HaulCorpse;
        out.thing = corpse;
        out.cell = best;
        return true;
    }
};

// Butchering in the field (sneed 2026-12-10, hunting.md "Butchering in the field"): a dead animal marked for it (hunted,
// slaughtered, marked for the hunt or with the Butcher mark) is cut up where it lies. In the Hunting work type (so a hunter
// cuts up what it shot before the next hunt) and in Cooking.
class ButcherInFieldGiver final : public WorkGiver {
public:
    const char* task() const override { return "ButcherInField"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const Husbandry* hu = jobs.husbandry();
        const entt::registry& reg = jobs.things().registry();
        if (hu == nullptr || !hu->rules().fieldButcher || reg.all_of<Animal>(pawn) || !jobs.canUseHands(pawn)) {
            return;
        }
        const Position& at = reg.get<Position>(pawn);
        reg.view<const Animal, const Position>().each([&](Entity corpse, const Animal&, const Position& pos) {
            if (pos.level != at.level || !hu->wantsFieldButcher(corpse)) {
                return;
            }
            out.push_back(WorkCandidate{JobTarget{corpse, CellPos{}}, huntDistSq(at, pos), 0, 0, false, CellPos{}});
        });
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        const Entity corpse = candidate.target.thing;
        if (jobs.husbandry() == nullptr || !jobs.husbandry()->wantsFieldButcher(corpse)) {
            return false;
        }
        out = Job{};
        out.type = JobType::ButcherField;
        out.thing = corpse;
        out.cell = cellOf(jobs.things().registry().get<Position>(corpse));
        return true;
    }
};

// A colonist with meat or leather in its bag (from butchering in the field) takes it to a stockpile, one stack a trip. In
// Hunting (straight after the cut) and Hauling. Never the player's own colonist: its bag is the player's.
class UnloadBagGiver final : public WorkGiver {
public:
    const char* task() const override { return "UnloadBag"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        Entity stack = kNoEntity;
        CellPos cell;
        if (!jobs.bagStackToUnload(pawn, stack, cell)) {
            return;
        }
        // First of all: what the hunter carries goes home before the next hunt.
        out.push_back(WorkCandidate{JobTarget{kNoEntity, cell}, 0.0f, 0, 0, false, CellPos{}});
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate&, Job& out) override {
        Entity stack = kNoEntity;
        CellPos cell;
        if (!jobs.bagStackToUnload(pawn, stack, cell)) {
            return false;
        }
        out = Job{};
        out.type = JobType::UnloadBag;
        out.thing = stack;
        out.cell = cell;
        out.count = jobs.things().registry().all_of<StackCount>(stack) ? jobs.things().registry().get<StackCount>(stack).count : 1;
        return true;
    }
};

}  // namespace

void addHuntWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers) {
    givers.push_back(std::make_unique<HuntGiver>());
    givers.push_back(std::make_unique<HaulCorpsesGiver>());
    givers.push_back(std::make_unique<ButcherInFieldGiver>());
    givers.push_back(std::make_unique<UnloadBagGiver>());
}

// A butcher table's bill: the corpse nearest to the table that the bill's radius allows, carried to the cell beside the table.
bool makeButcherJob(JobSystem& jobs, Entity pawn, Entity building, const Bill& bill, CellPos stand, Job& out) {
    const Husbandry* hu = jobs.husbandry();
    if (hu == nullptr) {
        return false;
    }
    const entt::registry& reg = jobs.things().registry();
    const Recipe* recipe = jobs.bills().recipe(bill.recipe);
    const bool fire = recipe != nullptr && recipe->cremate;
    const Position& at = reg.get<Position>(pawn);
    const Position& table = reg.get<Position>(building);
    const float radiusSq = bill.radius * bill.radius;
    const CellPos from = cellOf(at);
    Entity best = kNoEntity;
    float bestDist = 0.0f;
    reg.view<const Health, const Position>().each([&](Entity corpse, const Health&, const Position& pos) {
        if (pos.level != at.level || !hu->isCorpse(corpse) || !BillSystem::allowsIngredient(bill, reg.get<Thing>(corpse).def)) {
            return;  // the bill's filter leaves this race out (people, by default)
        }
        if (fire && jobs.burials() != nullptr && jobs.burials()->keptFromFire(corpse)) {
            return;  // our own dead aren't burnt unless the player says so (burials.md)
        }
        const float dist = huntDistSq(table, pos);
        if ((bill.radius > 0.0f && dist > radiusSq) || (best != kNoEntity && (dist > bestDist || (dist == bestDist && corpse > best)))) {
            return;
        }
        const JobTarget target{corpse, CellPos{}};
        if (jobs.reservedByOther(target, pawn) || jobs.avoiding(pawn, target) || !jobs.canReach(from, cellOf(pos))) {
            return;
        }
        best = corpse;
        bestDist = dist;
    });
    if (best == kNoEntity) {
        return false;
    }
    out = Job{};
    out.type = JobType::Butcher;
    out.site = building;
    out.cell = stand;
    out.bill = bill.id;
    out.thing = best;
    return true;
}

// ---- Hunt -----------------------------------------------------------------------------------

bool JobSystem::failCheckHunt(Entity pawn, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    const Entity animal = job.site;
    if (husbandry_ == nullptr || combat_ == nullptr) {
        why = "there is no hunting here";
        return false;
    }
    if (!reg.valid(animal) || !reg.all_of<Animal, Position, Health>(animal)) {
        why = "the animal is gone";
        return false;
    }
    if (reg.get<Health>(animal).dead) {
        return true;  // the hunt is over: the step sees to it
    }
    const AnimalCare* care = husbandry_->care(animal);
    if (care == nullptr || !care->markHunt || !reg.get<Animal>(animal).wild) {
        why = "the animal is no longer marked for the hunt";
        return false;
    }
    if (huntGunRange(*this, pawn) <= 0.0f) {
        why = "it has no gun in its hands";
        return false;
    }
    // The walk to a far animal has a limit of its own: 15 minutes are 60 m or so, and half the hunts ended on the way.
    const HusbandryRules& rules = husbandry_->rules();
    const double limit = job.progress > 0.0f ? rules.huntMaxSeconds : rules.huntReachSeconds;
    if (static_cast<double>(now() - job.startedAt) - static_cast<double>(job.progress) > limit) {
        why = "it could not bring the animal down";
        return false;
    }
    return true;
}

// Walks at the animal until it is within shooting range and in sight, then shoots it until it is dead. The step does not end
// before the animal is dead, so a shot that missed or a runner is followed.
JobSystem::StepResult JobSystem::huntWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const HusbandryRules& rules = husbandry_->rules();
    const Entity animal = job.site;
    Mover& mover = reg.get<Mover>(pawn);
    if (reg.get<Health>(animal).dead) {
        if (job.walk == 1) {
            pathfinder_.cancel(job.path);
        }
        mover.path.clear();
        mover.next = 0;
        job.walk = 0;
        husbandry_->finishHunt(pawn, animal);
        return StepResult::Next;
    }
    const auto stand = [&] {
        if (job.walk == 1) {
            pathfinder_.cancel(job.path);
        }
        job.walk = 0;
        mover.path.clear();
        mover.next = 0;
    };
    // The time limit counts from the last hit: a hunt that is wearing the animal down goes on (a deer often takes more
    // than 15 minutes, and giving up on it to start again was most of the hunts given up in the year run).
    const int wounds = static_cast<int>(reg.get<Health>(animal).injuries.size());
    if (wounds > job.count) {
        job.progress = static_cast<float>(now() - job.startedAt);  // seconds into the hunt of the last hit
    }
    job.count = wounds;  // (fewer: an old wound has healed)
    const Shooter* shooter = reg.try_get<Shooter>(pawn);
    if (shooter != nullptr && (shooter->phase == ShotPhase::Aiming || shooter->phase == ShotPhase::Firing)) {
        stand();
        return StepResult::Running;  // holds still until the burst is out
    }
    const Position& pp = reg.get<Position>(pawn);
    const Position& ap = reg.get<Position>(animal);
    const double range = static_cast<double>(huntGunRange(*this, pawn));
    // Closer for small game: at the usual distance a hare is a tenth of a man's target and nearly every shot misses.
    const double size = std::pow(static_cast<double>(huntTargetScale(*this, animal)), std::max(0.0, rules.huntSizeExponent));
    const double shootRange = std::min(range, std::max(rules.huntMinRange, range * rules.huntRangeShare * size));
    const double dx = static_cast<double>(pp.x - ap.x);
    const double dy = static_cast<double>(pp.y - ap.y);
    if (pp.level == ap.level && dx * dx + dy * dy <= shootRange * shootRange &&
        map_.cover().lineOfSight(Viewpoint{pp.x, pp.y, pp.level, Stance::Standing}, Viewpoint{ap.x, ap.y, ap.level, Stance::Standing})) {
        stand();
        if (job.progress <= 0.0f) {
            job.progress = std::max(1.0f, static_cast<float>(now() - job.startedAt));  // the first chance of a shot: the clock starts
        }
        combat_->shoot(pawn, animal, 0.0f, 0.0f, 0.0f, false);  // refused while the gun cools down or reloads: tried again next second
        return StepResult::Running;
    }
    // Close in. The animal moves: after a few cells or seconds the walk is planned again towards where it is now.
    const CellPos target = cellOf(ap);
    if (job.walk != 0 && (std::abs(target.x - job.cell.x) > 2 || std::abs(target.y - job.cell.y) > 2 ||
                          (job.walk == 2 && now() >= job.until))) {
        if (job.walk == 1) {
            pathfinder_.cancel(job.path);
        }
        job.walk = 0;
    }
    if (job.walk == 0) {
        job.cell = target;
        job.until = now() + static_cast<int64_t>(std::max(1.0, rules.huntRepathSeconds));
    }
    const StepResult result = walkTo(pawn, job, job.cell, why);
    if (result == StepResult::Next) {
        job.walk = 0;  // arrived, but not within sight of a shot: look again
        return StepResult::Running;
    }
    return result;
}

// ---- HaulCorpse -----------------------------------------------------------------------------

bool JobSystem::failCheckHaulCorpse(Entity, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    if (husbandry_ == nullptr || !husbandry_->isCorpse(job.thing)) {
        why = "the corpse is gone";
        return false;
    }
    if (zones_.stockpileAt(job.cell) == nullptr) {
        why = "the stockpile is gone";
        return false;
    }
    (void)reg;
    return true;
}

JobSystem::StepResult JobSystem::dropCorpse(Entity pawn, Job& job, std::string&) {
    entt::registry& reg = things_.registry();
    Position& there = reg.get<Position>(job.thing);
    there.x = static_cast<float>(job.cell.x) + 0.5f;
    there.y = static_cast<float>(job.cell.y) + 0.5f;
    there.level = job.cell.level;
    pawnDid(pawn, PawnAction::DropCorpse, job.thing);
    return StepResult::Next;
}

// ---- Butcher --------------------------------------------------------------------------------

bool JobSystem::failCheckButcher(Entity pawn, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    if (husbandry_ == nullptr || !canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    if (!things_.spawned(job.site) || !reg.all_of<BillList>(job.site)) {
        why = "the butcher table is gone";
        return false;
    }
    if (!buildingRuns(job.site)) {
        why = "the butcher table has no power";
        return false;
    }
    const Bill* bill = bills_->find(job.site, job.bill);
    if (bill == nullptr || bill->suspended) {
        why = "the bill is gone or suspended";
        return false;
    }
    if (!husbandry_->isCorpse(job.thing)) {
        why = "the corpse is gone";
        return false;
    }
    return true;
}

double JobSystem::butcherEfficiency(Entity pawn) const {
    const HusbandryRules& rules = husbandry_->rules();
    const double skill = rules.butcherEfficiencyBase + rules.butcherEfficiencyPerLevel * skillLevel(pawn, "Cooking");
    const double manipulation = health_.capacityValue(pawn, "Manipulation");
    const double hands = std::max(0.0, 1.0 + rules.butcherManipulationImportance * (manipulation - 1.0));
    return std::clamp(skill * hands, 0.0, rules.butcherMaxEfficiency);
}

JobSystem::StepResult JobSystem::butcherWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (cellOf(reg.get<Position>(pawn)) != job.cell) {
        why = "the pawn left its place beside the butcher table";
        return StepResult::Failed;
    }
    const Bill* bill = bills_->find(job.site, job.bill);
    const Recipe* recipe = bill != nullptr ? bills_->recipe(bill->recipe) : nullptr;
    if (recipe == nullptr) {
        why = "the bill is gone";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        job.walk = 2;
        pawnDid(pawn, PawnAction::Butcher, job.thing);
    }
    // The corpse lies on the table: it stays where the pawn stands.
    Position& there = reg.get<Position>(job.thing);
    const Position& at = reg.get<Position>(pawn);
    there.x = at.x;
    there.y = at.y;
    there.level = at.level;
    job.progress += static_cast<float>(health_.capacityValue(pawn, "Manipulation") * toolkitFactor(pawn)) * workFactor(pawn);
    return job.progress < recipe->work ? StepResult::Running : StepResult::Next;
}

JobSystem::StepResult JobSystem::butcherFinish(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const Bill* bill = bills_->find(job.site, job.bill);
    const Recipe* recipe = bill != nullptr ? bills_->recipe(bill->recipe) : nullptr;
    if (recipe == nullptr) {
        why = "the bill is gone";
        return StepResult::Failed;
    }
    const Entity corpse = job.thing;
    if (recipe->cremate) {
        // Ash: no meat, no leather, no butcher's memory.
        combat_->dropGear(corpse);  // stripped first, as in RimWorld
        things_.destroy(corpse);
        const bool burntLast = bills_->iterationDone(job.site, job.bill);
        Event burnt;
        burnt.type = EventType::RecipeDone;
        burnt.thing = pawn;
        burnt.def = recipe->def;
        burnt.target = job.site;
        burnt.cell = job.cell;
        burnt.amount = 1.0f;
        burnt.message = burntLast ? "bill finished" : std::string();
        events_.push_back(std::move(burnt));
        return StepResult::Next;
    }
    const DefId animalDef = reg.get<Thing>(corpse).def;
    const Husbandry::ButcherYield yield = husbandry_->butcherYield(corpse, butcherEfficiency(pawn));
    // The corpse is gone for good; the meat and leather lie by the pawn, where haulers find them.
    combat_->dropGear(corpse);  // stripped first, as in RimWorld
    things_.destroy(corpse);
    if (yield.meatCount > 0) {
        dropNewItems(pawn, yield.meat, yield.meatCount, nullptr, nullptr, bill->storeZone);
    }
    if (yield.leatherCount > 0) {
        dropNewItems(pawn, yield.leather, yield.leatherCount, nullptr, nullptr, bill->storeZone);
    }
    learnSkill(pawn, "Cooking", husbandry_->rules().butcherXp);
    const DefId recipeDef = recipe->def;
    const bool ended = bills_->iterationDone(job.site, job.bill);
    Event butchered;
    butchered.type = EventType::AnimalButchered;
    butchered.thing = pawn;
    butchered.def = animalDef;
    butchered.target = job.site;
    butchered.cell = job.cell;
    butchered.amount = static_cast<float>(yield.meatCount);
    butchered.part = yield.leatherCount;
    events_.push_back(std::move(butchered));
    Event done;
    done.type = EventType::RecipeDone;
    done.thing = pawn;
    done.def = recipeDef;
    done.target = job.site;
    done.cell = job.cell;
    done.amount = static_cast<float>(yield.meatCount + yield.leatherCount);
    done.message = ended ? "bill finished" : std::string();
    events_.push_back(std::move(done));
    return StepResult::Next;
}

// ---- Butchering in the field ----------------------------------------------------------------------------------------

bool JobSystem::failCheckButcherField(Entity pawn, Job& job, std::string& why) {
    if (husbandry_ == nullptr || !canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    if (!husbandry_->isCorpse(job.thing)) {
        why = "the corpse is gone";
        return false;
    }
    // The player's own colonist cuts up whatever it is told to; the others only what is marked.
    if (job.handsOn == 0 && !husbandry_->wantsFieldButcher(job.thing)) {
        why = "the corpse is no longer marked to be butchered";
        return false;
    }
    return true;
}

JobSystem::StepResult JobSystem::fieldButcherWork(Entity pawn, Job& job, std::string&) {
    if (job.walk == 0) {
        job.walk = 2;
        pawnDid(pawn, PawnAction::Butcher, job.thing);
    }
    // A short cast (sneed: "a 3 second cast"), at the pawn's hands' pace.
    job.progress += static_cast<float>(std::max(0.25f, static_cast<float>(health_.capacityValue(pawn, "Manipulation"))));
    return static_cast<double>(job.progress) < husbandry_->rules().fieldButcherSeconds ? StepResult::Running : StepResult::Next;
}

JobSystem::StepResult JobSystem::fieldButcherFinish(Entity pawn, Job& job, std::string&) {
    entt::registry& reg = things_.registry();
    const Entity corpse = job.thing;
    const DefId animalDef = reg.get<Thing>(corpse).def;
    const CellPos where = cellOf(reg.get<Position>(corpse));
    const Husbandry::ButcherYield yield = husbandry_->butcherYield(corpse, butcherEfficiency(pawn));
    forget(corpse);
    combat_->dropGear(corpse);  // stripped first, as in RimWorld
    things_.destroy(corpse);
    if (yield.meatCount > 0) {
        bagNewItems(pawn, yield.meat, yield.meatCount);
    }
    if (yield.leatherCount > 0) {
        bagNewItems(pawn, yield.leather, yield.leatherCount);
    }
    learnSkill(pawn, "Cooking", husbandry_->rules().butcherXp);
    Event butchered;
    butchered.type = EventType::AnimalButchered;
    butchered.thing = pawn;
    butchered.def = animalDef;
    butchered.target = kNoEntity;  // no table: cut up where it lay
    butchered.cell = where;
    butchered.amount = static_cast<float>(yield.meatCount);
    butchered.part = yield.leatherCount;
    events_.push_back(std::move(butchered));
    return StepResult::Next;
}

int JobSystem::bagNewItems(Entity pawn, DefId def, int count) {
    entt::registry& reg = things_.registry();
    if (count <= 0 || !def.valid() || !reg.valid(pawn)) {
        return 0;
    }
    const double each = std::max(massFor(pawn, def), 1e-9);
    const double room = carryCapacity(pawn) - loadMass(pawn);
    const int fits = room <= 0.0 ? 0 : static_cast<int>(std::min<double>(count, std::floor(room / each + 1e-9)));
    Gear& gear = reg.get_or_emplace<Gear>(pawn);
    int left = fits;
    // On to stacks of the same def already in the bag, as far as a stack goes.
    const int limit = std::max(1, stackLimit(def));
    for (const Entity mine : gear.inventory) {
        if (left <= 0) {
            break;
        }
        if (!reg.valid(mine) || reg.get<Thing>(mine).def != def || !reg.all_of<StackCount>(mine)) {
            continue;
        }
        const int join = std::min(left, limit - reg.get<StackCount>(mine).count);
        if (join > 0) {
            reg.get<StackCount>(mine).count += join;
            left -= join;
        }
    }
    while (left > 0) {
        const Entity item = things_.make(def, std::min(left, limit));
        if (item == kNoEntity) {
            break;
        }
        left -= reg.all_of<StackCount>(item) ? reg.get<StackCount>(item).count : 1;
        gear.inventory.push_back(item);
        reg.emplace_or_replace<EquippedBy>(item, EquippedBy{pawn});
    }
    const int bagged = fits - std::max(0, left);
    if (count > bagged) {
        dropNewItems(pawn, def, count - bagged);  // too heavy: the rest lies where it was cut up
    }
    return bagged;
}

bool JobSystem::isButcherProduct(DefId def) const {
    if (butcherProducts_.empty()) {
        butcherProducts_.assign(defs_.size(), 0);
        for (const DefId id : defs_.idsOfKind("Things")) {
            const Def& d = defs_.get(id);
            for (const char* key : {"race.meatDef", "race.leatherDef"}) {
                if (d.has(key)) {
                    const DefId product = defs_.idOf("Things", d.text(key));
                    if (product.valid() && product.value < butcherProducts_.size()) {
                        butcherProducts_[product.value] = 1;
                    }
                }
            }
        }
    }
    return def.valid() && def.value < butcherProducts_.size() && butcherProducts_[def.value] != 0;
}

bool JobSystem::bagStackToUnload(Entity pawn, Entity& stack, CellPos& cell) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || reg.all_of<PlayerControl>(pawn) || reg.all_of<Animal>(pawn) || !canUseHands(pawn) ||
        zones_.stockpiles().empty()) {
        return false;
    }
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (gear == nullptr) {
        return false;
    }
    const CellPos from = cellOf(reg.get<Position>(pawn));
    for (const Entity item : gear->inventory) {
        if (!reg.valid(item) || !reg.all_of<Thing>(item) || !isButcherProduct(reg.get<Thing>(item).def)) {
            continue;
        }
        if (findStorageCell(reg.get<Thing>(item).def, from, StoragePriority::Unstored, pawn, cell)) {
            stack = item;
            return true;
        }
    }
    return false;
}

bool JobSystem::failCheckUnloadBag(Entity pawn, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(job.thing)) {
        why = "the stack is gone";
        return false;
    }
    const Carrying* carrying = reg.try_get<Carrying>(pawn);
    const bool carried = carrying != nullptr && carrying->thing == job.thing;
    const Gear* gear = reg.try_get<Gear>(pawn);
    const bool bagged = gear != nullptr && std::find(gear->inventory.begin(), gear->inventory.end(), job.thing) != gear->inventory.end();
    if (!carried && !bagged) {
        why = "it no longer has the stack";
        return false;
    }
    const DefId def = reg.get<Thing>(job.thing).def;
    if ((!storageCellTakes(job.cell, def) || roomFor(def, job.cell) <= 0) && !(carried && retargetStorage(pawn, job))) {
        why = "the stockpile can't take it any more";
        return false;
    }
    return true;
}

JobSystem::StepResult JobSystem::unloadTake(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const Carrying* carrying = reg.try_get<Carrying>(pawn);
    if (carrying != nullptr && carrying->thing == job.thing) {
        return StepResult::Next;  // in the hands already
    }
    if (carrying != nullptr) {
        why = "its hands are full";
        return StepResult::Failed;
    }
    Gear* gear = reg.try_get<Gear>(pawn);
    const auto it = gear != nullptr ? std::find(gear->inventory.begin(), gear->inventory.end(), job.thing) : std::vector<Entity>::iterator{};
    if (gear == nullptr || it == gear->inventory.end()) {
        why = "it no longer has the stack";
        return StepResult::Failed;
    }
    gear->inventory.erase(it);
    reg.remove<EquippedBy>(job.thing);
    reg.emplace_or_replace<Carrying>(pawn, Carrying{job.thing});
    pawnDid(pawn, PawnAction::PickUp, job.thing);
    return StepResult::Next;
}

}  // namespace colony
