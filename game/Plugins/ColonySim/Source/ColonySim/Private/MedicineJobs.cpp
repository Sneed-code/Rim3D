// Doctors, patients and rescue (task H1, docs/design/medicine.md): the TendPatient, Rescue and BedRest jobs and the
// bed and medicine searches their scanners use. Part of the job system.
#include "ColonySim/Jobs.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Events.h"
#include "ColonySim/Executions.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/FieldCare.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/GearChoice.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Health.h"
#include "ColonySim/Inspirations.h"
#include "ColonySim/Map.h"
#include "ColonySim/Medicine.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Power.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Trade.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace colony {

namespace {

// A vitals monitor beside a bed, added to the bed's own numbers (RimWorld wiki: +7% tend quality, +5% surgery success,
// +2% immunity gain speed).
constexpr float kVitalsTendOffset = 0.07f;

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr uint8_t kMedTendPickUpStep = 1;
constexpr uint8_t kMedTendGotoPatientStep = 2;
constexpr uint8_t kMedRescueGotoStep = 0;
// How close (metres) a doctor must be to its patient to tend it, or a rescuer to lift it.
constexpr float kMedReach = 1.8f;
// Whoever takes somebody up in both arms kneels this far from them (metres), and goes there by so much a step.
constexpr float kMedKneelAt = 0.62f;
constexpr float kMedNearly = 0.04f;
// How often (game seconds) a pawn on a droppable job looks for emergency work.
constexpr int64_t kMedEmergencyEvery = 10;

// Another level counts as some way further (levels.md), so nobody tends or lifts somebody through a floor.
float medDistSq(const Position& a, const Position& b) {
    return levelDistSq(a.x - b.x, a.y - b.y, a.level - b.level);
}

float medDistSq(const Position& a, CellPos c) {
    const float dx = a.x - (static_cast<float>(c.x) + 0.5f);
    const float dy = a.y - (static_cast<float>(c.y) + 0.5f);
    return levelDistSq(dx, dy, a.level - c.level);
}

}  // namespace

// ---- Searches -----------------------------------------------------------------------------------

bool JobSystem::isMedicalBed(Entity bed) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(bed) && reg.all_of<Thing>(bed) && isMedical_[reg.get<Thing>(bed).def.value] != 0;
}

Entity JobSystem::bedUnder(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Position* pos = reg.valid(pawn) ? reg.try_get<Position>(pawn) : nullptr;
    if (pos == nullptr) {
        return kNoEntity;
    }
    const CellPos cell = cellOf(*pos);
    if (!map_.inBounds(cell)) {
        return kNoEntity;
    }
    const Entity building = map_.buildingAt(cell);
    return building != kNoEntity && reg.valid(building) && reg.all_of<Bed>(building) ? building : kNoEntity;
}

bool JobSystem::bedMonitored(Entity bed) const {
    const entt::registry& reg = things_.registry();
    if (bed == kNoEntity || !reg.valid(bed) || !reg.all_of<Footprint>(bed)) {
        return false;
    }
    const CellRect rect = reg.get<Footprint>(bed).rect();
    for (int y = rect.minY - 1; y <= rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX - 1; x <= rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, rect.level};
            const Entity monitor = map_.inBounds(c) ? map_.buildingAt(c) : kNoEntity;
            if (monitor != kNoEntity && defs_.get(reg.get<Thing>(monitor).def).flag("building.vitalsMonitor") &&
                !reg.all_of<ConstructionSite>(monitor) && (power_ == nullptr || power_->running(monitor))) {
                return true;
            }
        }
    }
    return false;
}

bool JobSystem::bedOccupied(CellPos cell, Entity except) const {
    const entt::registry& reg = things_.registry();
    for (const auto [pawn, health, pos] : reg.view<const Health, const Position>().each()) {
        if (pawn != except && !health.dead && health.downed && cellOf(pos) == cell) {
            return true;
        }
    }
    for (const auto [pawn, worker] : reg.view<const Worker>().each()) {
        const Job& job = worker.job;
        if (pawn != except && job.cell == cell &&
            (jobIsLyingDown(job) || (job.type == JobType::BedRest && job.step >= 1))) {
            return true;
        }
    }
    return false;
}

// RimWorld's emergency work, asked before the needs: a colonist that can doctor, not exhausted or starving, tends a
// bleeding colonist or carries a downed one to bed before it goes to sleep or eats. In the year run (ninth pass) a raid
// ended at 2 at night, everyone went to bed, and a colonist shot in the fight bled out before the doctor got up at 5.
bool JobSystem::thinkEmergency(Entity pawn, Job& out) {
    entt::registry& reg = things_.registry();
    const Faction* side = reg.try_get<Faction>(pawn);
    if (medicine_ == nullptr || reg.all_of<Animal>(pawn) || reg.all_of<Prisoner>(pawn) || reg.all_of<Visitor>(pawn) ||
        (side != nullptr && side->id != kPlayerFaction)) {
        return false;
    }
    const Needs* needs = reg.try_get<Needs>(pawn);
    if (needs != nullptr && (needs->rest < rules_.restTiredBelow || needs->food < rules_.foodRavenousBelow)) {
        return false;
    }
    bool someone = false;
    for (const auto [patient, health, pos] : reg.view<const Health, const Position>().each()) {
        (void)pos;
        if (patient == pawn || health.dead || !reg.all_of<Worker>(patient) || reg.all_of<ColonyMech>(patient)) {
            continue;
        }
        const Faction* faction = reg.try_get<Faction>(patient);
        if (faction != nullptr && faction->id != kPlayerFaction) {
            continue;
        }
        if ((needsRescue(patient) || (health_.urgentlyNeedsTending(patient) && medicine_->careOf(patient) != MedicalCare::NoCare)) &&
            !tooRiskyToReach(pawn, patient)) {
            someone = true;
            break;
        }
    }
    if (!someone) {
        return false;
    }
    if (emergencyWork_ < 0) {
        emergencyWork_ = workTypeIndex(defs_.idOf("WorkTypes", "Doctor"));
        if (emergencyWork_ < 0) {
            return false;
        }
    }
    return thinkWorkPass(pawn, out, true, -1, emergencyWork_);
}

// Self-tending (sneed 2026-12-07): a colonist on its feet tends its own wounds, any of them, without medicine, as soon as
// it is free, whether or not it doctors; on by default, off per pawn (GearChoice::selfTend, the health tab's switch).
bool JobSystem::thinkSelfTend(Entity pawn, Job& out) {
    entt::registry& reg = things_.registry();
    const Faction* side = reg.try_get<Faction>(pawn);
    if (medicine_ == nullptr || reg.any_of<Animal, Prisoner, Visitor, PlayerControl>(pawn) || (side != nullptr && side->id != kPlayerFaction) ||
        !reg.all_of<Colonist>(pawn)) {
        return false;
    }
    const GearChoice* choice = reg.try_get<GearChoice>(pawn);
    if ((choice != nullptr && !choice->selfTend) || health_.incapacitated(pawn) || !health_.needsTending(pawn) || !canUseHands(pawn)) {
        return false;
    }
    const MentalBreaker* breaker = reg.try_get<MentalBreaker>(pawn);
    if (breaker != nullptr && breaker->active) {
        return false;
    }
    // Only its own wounds: an illness is left to bed rest and a doctor.
    if (!health_.woundsNeedTending(pawn)) {
        return false;
    }
    // Starving and not bleeding: it eats first. With fifty bruises tending takes hours, and one starved over it.
    const Needs* needs = reg.try_get<Needs>(pawn);
    if (needs != nullptr && needs->food < rules_.foodRavenousBelow && now() >= needs->foodSearchAfter && !health_.urgentlyNeedsTending(pawn) &&
        findFood(pawn, out)) {
        return true;
    }
    out = Job{};
    out.type = JobType::TendPatient;
    out.thing = pawn;
    out.site = kNoEntity;  // tending never uses medicine (sneed 2026-12-07)
    return true;
}

bool JobSystem::tooRiskyToReach(Entity pawn, Entity patient) const {
    const Position* at = things_.registry().try_get<Position>(patient);
    return dangerNear_ && at != nullptr && pawn != patient && !lyingInBed(patient) &&
           (fieldCare_ == nullptr || fieldCare_->dutyWorkType(pawn) < 0) && dangerNear_(*at);
}

bool JobSystem::needsRescue(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Health, Position, Worker>(pawn) || reg.all_of<ColonyMech>(pawn)) {
        return false;
    }
    const Health& health = reg.get<Health>(pawn);
    const Faction* faction = reg.try_get<Faction>(pawn);
    if (reg.all_of<Kidnapped>(pawn)) {
        return false;  // a raider is carrying it off
    }
    if (reg.all_of<HandCarried>(pawn)) {
        return false;  // the player's colonist has it on its back (pawn-carry.md)
    }
    if (reg.any_of<Held, Thrown, ExecutionVictim>(pawn)) {
        return false;  // in a beast's jaws, still in the air (thrown-bodies.md) or in an executioner's hands (executions.md)
    }
    return health.downed && !health.dead && (faction == nullptr || faction->id == kPlayerFaction || reg.all_of<Prisoner>(pawn)) &&
           bedUnder(pawn) == kNoEntity && rescuerOf(reg, pawn) == kNoEntity;  // a fighter fetching it to cover (F10)
}

bool JobSystem::findPatientBed(Entity patient, Entity helper, bool medicalOnly, Entity& bed, CellPos& cell) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(patient) || !reg.all_of<Position>(patient) || !reg.valid(helper) || !reg.all_of<Position>(helper)) {
        return false;
    }
    const Position& at = reg.get<Position>(patient);
    const CellPos from = cellOf(reg.get<Position>(helper));
    int bestRank = -1;
    float bestDist = 0.0f;
    Entity bestBed = kNoEntity;
    CellPos bestCell;
    for (const auto [candidate, thing, owners, footprint] : reg.view<const Thing, const Bed, const Footprint>().each()) {
        if (!things_.spawned(candidate) || reg.any_of<Toppled, Unowned>(candidate)) {
            continue;
        }
        const bool medical = isMedical_[thing.def.value] != 0;
        if (medicalOnly && !medical) {
            continue;
        }
        // Prison beds are for prisoners and nobody else.
        if (reg.all_of<PrisonBed>(candidate) != reg.all_of<Prisoner>(patient)) {
            continue;
        }
        const int slots = std::max(1, static_cast<int>(defs_.get(thing.def).integer("building.sleepingSlots", 1)));
        const CellRect rect = footprint.rect();
        const int cells = rect.sizeX * rect.sizeY;
        for (int i = 0; i < slots && i < cells; ++i) {
            const bool owned = static_cast<size_t>(i) < owners.owners.size();
            if (owned && owners.owners[static_cast<size_t>(i)] != patient) {
                continue;
            }
            const CellPos c{rect.minX + i % rect.sizeX, rect.minY + i / rect.sizeX, rect.level};
            if (!map_.walkable(c) || bedOccupied(c, patient) ||
                reservedByOther(JobTarget{kNoEntity, c}, helper) || avoiding(helper, JobTarget{candidate, CellPos{}}) ||
                !canReach(from, c)) {
                continue;
            }
            const int rank = medical ? 2 : (owned ? 1 : 0);
            const float dist = medDistSq(at, c);
            const bool better = rank > bestRank || (rank == bestRank && (dist < bestDist || (dist == bestDist && candidate < bestBed)));
            if (bestRank < 0 || better) {
                bestRank = rank;
                bestDist = dist;
                bestBed = candidate;
                bestCell = c;
            }
        }
    }
    bed = bestBed;
    cell = bestCell;
    return bestRank >= 0;
}

Entity JobSystem::findMedicine(Entity doctor, Entity patient) const {
    if (medicine_ == nullptr) {
        return kNoEntity;
    }
    const entt::registry& reg = things_.registry();
    const MedicalCare care = medicine_->careOf(patient);
    const Position& at = reg.get<Position>(doctor);
    const CellPos from = cellOf(at);
    Entity best = kNoEntity;
    float bestPotency = 0.0f;
    float bestDist = 0.0f;
    for (const auto [item, thing, pos, stack] : reg.view<const Thing, const Position, const StackCount>().each()) {
        (void)stack;
        const MedicineKind* kind = medicine_->kindOf(thing.def);
        if (kind == nullptr || pos.level != at.level || !medicine_->allows(care, *kind)) {
            continue;
        }
        const float dist = medDistSq(at, pos);
        const bool better = best == kNoEntity || kind->potency > bestPotency ||
                            (kind->potency == bestPotency && (dist < bestDist || (dist == bestDist && item < best)));
        if (!better) {
            continue;
        }
        const JobTarget target{item, CellPos{}};
        if (reservedByOther(target, doctor) || avoiding(doctor, target) || !canReach(from, cellOf(pos))) {
            continue;
        }
        best = item;
        bestPotency = kind->potency;
        bestDist = dist;
    }
    return best;
}

// A downed pawn lies on the bed under it (or on the ground): that decides how fast it heals.
void JobSystem::restUnderPawn(Entity pawn) {
    entt::registry& reg = things_.registry();
    Health* health = reg.try_get<Health>(pawn);
    if (health == nullptr || health->dead) {
        return;
    }
    const Entity bed = bedUnder(pawn);
    health->rest = bed == kNoEntity ? RestKind::Ground : (isMedicalBed(bed) ? RestKind::HospitalBed : RestKind::Bed);
}

void JobSystem::interruptForEmergency(Entity pawn) {
    entt::registry& reg = things_.registry();
    const Job& current = reg.get<Worker>(pawn).job;
    if (medicine_ == nullptr || current.forced || current.handsOn != 0 ||
        (current.type != JobType::Wait && current.type != JobType::HaulToCell && current.type != JobType::Recreate &&
         current.type != JobType::Research && current.type != JobType::DeepWork && current.type != JobType::CleanFilth && !jobIsGather(current.type))) {
        return;
    }
    if ((now() + static_cast<int64_t>(entt::to_integral(pawn))) % kMedEmergencyEvery != 0) {
        return;
    }
    Job job;
    if (!thinkWorkPass(pawn, job, true)) {
        return;
    }
    endJob(pawn, JobEnd::Interrupted, "emergency");
    startJob(pawn, std::move(job));
}

// ---- Tending ------------------------------------------------------------------------------------

bool JobSystem::failCheckTend(Entity pawn, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    if (medicine_ == nullptr || !things_.spawned(job.thing) || !reg.all_of<Health>(job.thing) ||
        reg.get<Health>(job.thing).dead) {
        why = "the patient is gone";
        return false;
    }
    if (medicine_->careOf(job.thing) == MedicalCare::NoCare) {
        why = "the patient wants no care";
        return false;
    }
    if (health_.capacityValue(pawn, "Manipulation") <= 0.0f) {
        why = "it can't use its hands";
        return false;
    }
    if (job.site != kNoEntity) {
        if (job.step <= kMedTendPickUpStep) {
            if (!things_.spawned(job.site)) {
                why = "the medicine is gone";
                return false;
            }
        } else {
            const Carrying* carrying = reg.try_get<Carrying>(pawn);
            if (carrying == nullptr || carrying->thing != job.site || !reg.valid(job.site)) {
                why = "it lost the medicine";
                return false;
            }
        }
    }
    return true;
}

JobSystem::StepResult JobSystem::walkToMedicine(Entity pawn, Job& job, std::string& why) {
    if (job.site == kNoEntity) {
        return StepResult::Next;
    }
    return walkTo(pawn, job, cellOf(things_.registry().get<Position>(job.site)), why);
}

JobSystem::StepResult JobSystem::pickUpMedicine(Entity pawn, Job& job, std::string& why) {
    if (job.site == kNoEntity) {
        return StepResult::Next;
    }
    entt::registry& reg = things_.registry();
    if (cellOf(reg.get<Position>(job.site)) != cellOf(reg.get<Position>(pawn))) {
        if (job.repaths < maxRepaths_) {
            ++job.repaths;
            ++stats_.repaths;
            job.step = 0;  // the stack was moved while the pawn walked: go to where it is now
            job.walk = 0;
            return StepResult::Running;
        }
        why = "the medicine isn't where the pawn stands";
        return StepResult::Failed;
    }
    Entity carried = job.site;
    if (reg.get<StackCount>(job.site).count > 1) {
        carried = things_.splitOff(job.site, 1);
        if (carried == kNoEntity) {
            why = "it couldn't take one medicine from the stack";
            return StepResult::Failed;
        }
    } else {
        things_.despawn(job.site);
    }
    release(pawn, job);
    job.site = carried;
    reserve(pawn, job);
    reg.emplace_or_replace<Carrying>(pawn, Carrying{carried});
    pawnDid(pawn, PawnAction::PickUp, carried);
    return StepResult::Next;
}

// Walks to the patient (or, for a rescue, to the downed pawn): done when the pawn is within reach of it.
JobSystem::StepResult JobSystem::walkToPatient(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (job.thing == pawn) {
        return StepResult::Next;  // tending itself
    }
    const Position& at = reg.get<Position>(pawn);
    const Position& there = reg.get<Position>(job.thing);
    const CellPos a = cellOf(at);
    const CellPos b = cellOf(there);
    const bool beside = std::abs(a.x - b.x) <= 1 && std::abs(a.y - b.y) <= 1;  // not through a wall it walks along
    if ((job.walk == 0 || (job.walk == 2 && beside)) && medDistSq(at, there) <= kMedReach * kMedReach) {
        // Caught up with it: here, not at the end of the path, which leads to where the patient was when it set off.
        Mover& mover = reg.get<Mover>(pawn);
        mover.path.clear();
        mover.next = 0;
        return StepResult::Next;
    }
    return walkTo(pawn, job, b, why);
}

// ---- RepairLimb (sneed 2026-12-04, docs/design/artificial-limbs.md) ----------------------------------------------
// Anyone who can craft mends a damaged artificial limb where its owner stands: no bed, no doctor, no surgery. The work is
// MedicineRules artificialLimbs.repairSeconds for a fully broken limb, done in repairStepSeconds chunks so a patient who
// walks off keeps what was done.

bool JobSystem::failCheckRepairLimb(Entity pawn, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(job.thing) || !reg.all_of<Health>(job.thing) || reg.get<Health>(job.thing).dead) {
        why = "the patient is gone";
        return false;
    }
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    if (health_.repairable(job.thing).empty()) {
        why = "nothing left to repair";
        return false;
    }
    return true;
}

JobSystem::StepResult JobSystem::limbRepairWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const Entity patient = job.thing;
    const std::vector<LimbRepair> damaged = health_.repairable(patient);
    if (damaged.empty()) {
        return StepResult::Next;
    }
    if (patient != pawn && medDistSq(reg.get<Position>(pawn), reg.get<Position>(patient)) > kMedReach * kMedReach) {
        if (job.repaths < maxRepaths_) {
            ++job.repaths;
            ++stats_.repaths;
            job.step = 0;  // it walked off: follow it
            job.walk = 0;
            return StepResult::Running;
        }
        why = "the patient moved away";
        return StepResult::Failed;
    }
    const double speed = health_.capacityValue(pawn, "Manipulation") * workFactor(pawn);
    if (speed <= 0.0) {
        why = "it can't see to work";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        job.walk = 2;
        pawnDid(pawn, PawnAction::Repair, patient);
    }
    const Def* rules = defs_.find("Rules", "MedicineRules");
    const float total = rules != nullptr ? static_cast<float>(rules->number("artificialLimbs.repairSeconds", 240.0)) : 240.0f;
    const float chunk = rules != nullptr ? static_cast<float>(rules->number("artificialLimbs.repairStepSeconds", 30.0)) : 30.0f;
    job.progress += static_cast<float>(speed);
    if (job.progress < std::max(1.0f, chunk)) {
        return StepResult::Running;
    }
    job.progress = 0.0f;
    const LimbRepair& worst = damaged.front();
    const float fixed = health_.repairPart(patient, worst.part, worst.maxHp * std::max(1.0f, chunk) / std::max(1.0f, total));
    if (fixed > 0.0f) {
        Event e;
        e.type = EventType::ArtificialLimbRepaired;
        e.thing = pawn;
        e.target = patient;
        e.part = worst.part;
        e.amount = fixed;
        events_.push_back(std::move(e));
        learnSkill(pawn, "Crafting", fixed * 2.0f);
    }
    return health_.repairable(patient).empty() ? StepResult::Next : StepResult::Running;
}

JobSystem::StepResult JobSystem::tendWork(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const Entity patient = job.thing;
    if (!health_.needsTending(patient)) {
        return StepResult::Next;  // someone else did, or it healed: nothing left to do
    }
    if (patient != pawn && medDistSq(reg.get<Position>(pawn), reg.get<Position>(patient)) > kMedReach * kMedReach) {
        if (job.repaths < maxRepaths_) {
            ++job.repaths;
            ++stats_.repaths;
            job.step = kMedTendGotoPatientStep;  // it walked off: follow it
            job.walk = 0;
            return StepResult::Running;
        }
        why = "the patient moved away";
        return StepResult::Failed;
    }
    const MedicineRules& rules = medicine_->rules();
    const double manipulation = health_.capacityValue(pawn, "Manipulation");
    const double speed = manipulation > 0.0 ? std::max(rules.tendSpeedMin, manipulation) * workFactor(pawn) : 0.0;
    if (speed <= 0.0) {
        why = "it can't see to work";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        job.walk = 2;
        pawnDid(pawn, PawnAction::Tend, patient);
    }
    job.progress += static_cast<float>(speed * toolkitFactor(pawn));
    if (job.progress < static_cast<float>(rules.tendWorkSeconds)) {
        return StepResult::Running;
    }

    const Carrying* carrying = reg.try_get<Carrying>(pawn);
    const Entity medicineItem = job.site != kNoEntity && carrying != nullptr && carrying->thing == job.site ? job.site : kNoEntity;
    const MedicineKind* kind = medicineItem != kNoEntity ? medicine_->kindOf(reg.get<Thing>(medicineItem).def) : nullptr;
    const Entity bed = bedUnder(patient);
    const float bedOffset = (bed != kNoEntity ? static_cast<float>(defs_.get(reg.get<Thing>(bed).def).number("stats.medicalTendQualityOffset", 0.0)) : 0.0f) +
                            (bedMonitored(bed) ? kVitalsTendOffset : 0.0f);
    // The roll comes from the second, the doctor and the patient, so it doesn't depend on who is asked first.
    Rng rng(splitMix64(static_cast<uint64_t>(now()) ^ (static_cast<uint64_t>(entt::to_integral(pawn)) << 32) ^
                       static_cast<uint64_t>(entt::to_integral(patient)) ^ 0x7E4D1C8AULL));
    const float quality = medicine_->tendQuality(skillLevel(pawn, "Medicine"), static_cast<float>(manipulation), kind, bedOffset,
                                                 patient == pawn, rng.unit());
    const int tended = health_.tendAll(patient, quality);
    DefId used;
    // An inspired doctor's tend uses no medicine (the inspiration is used up).
    const bool free = tended > 0 && medicineItem != kNoEntity && inspirations_ != nullptr && inspirations_->takeFreeMedicine(pawn);
    if (tended > 0 && medicineItem != kNoEntity) {
        used = reg.get<Thing>(medicineItem).def;
    }
    if (tended > 0 && medicineItem != kNoEntity) {
        release(pawn, job);
        job.site = kNoEntity;
        reserve(pawn, job);
        if (free) {
            dropCarried(pawn);  // kept: it lies where the doctor stands
        } else {
            reg.remove<Carrying>(pawn);
            things_.destroy(medicineItem);
        }
    }
    if (tended > 0) {
        Event event;
        event.type = EventType::PawnTended;
        event.thing = pawn;
        event.target = patient;
        event.def = used;
        event.cell = cellOf(reg.get<Position>(patient));
        event.amount = quality;
        event.message = used.valid() ? "medicine" : "no medicine";
        events_.push_back(std::move(event));
        learnSkill(pawn, "Medicine", rules.tendXp);
    }
    return StepResult::Next;
}

// ---- Rescue -------------------------------------------------------------------------------------

bool JobSystem::failCheckRescue(Entity, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(job.thing) || !reg.all_of<Health>(job.thing) || !reg.get<Health>(job.thing).downed ||
        reg.get<Health>(job.thing).dead) {
        why = "the patient is up or gone";
        return false;
    }
    if (reg.all_of<Kidnapped>(job.thing)) {
        why = "a raider carried the patient off";
        return false;
    }
    if (!things_.spawned(job.chair) || !reg.all_of<Bed>(job.chair)) {
        why = "the bed is gone";
        return false;
    }
    if (bedOccupied(job.cell, job.thing)) {
        why = "someone lies in the bed";
        return false;
    }
    return true;
}

bool JobSystem::carriesInFront(Entity pawn, const Job& job) const {
    const entt::registry& reg = things_.registry();
    if (job.type == JobType::CapturePrisoner) {
        return frontCapture_;
    }
    const Fighter* fighter = reg.try_get<Fighter>(pawn);
    const Position* at = reg.try_get<Position>(pawn);
    const bool fights = (fighter != nullptr && fighter->drafted) || (dangerNear_ && at != nullptr && dangerNear_(*at));
    return fights ? frontInDanger_ : frontRescue_;
}

JobSystem::StepResult JobSystem::liftPawn(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    Position& there = reg.get<Position>(job.thing);
    if (medDistSq(at, there) > kMedReach * kMedReach && job.repaths < maxRepaths_) {
        ++job.repaths;
        ++stats_.repaths;
        job.step = kMedRescueGotoStep;  // it was moved: go to it again
        job.walk = 0;
        return StepResult::Running;
    }
    if (Mover* mover = reg.try_get<Mover>(job.thing)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    // A person is lifted onto the back over the carry's lift time, standing still (pawn-carry.md); a corpse goes up at once.
    const bool timed = liftSteps_ > 0 && (job.type == JobType::Rescue || job.type == JobType::CapturePrisoner);
    if (timed && job.progress <= 0.0f) {
        job.count = carriesInFront(pawn, job) ? 1 : 0;
    }
    if (timed && job.progress < static_cast<float>(job.count == 1 ? frontLiftSteps_ : liftSteps_)) {
        Mover* own = reg.try_get<Mover>(pawn);
        if (own != nullptr) {
            own->vx = 0.0f;
            own->vy = 0.0f;
        }
        if (job.count == 1) {
            // Right before them, looking at them: the last steps, then it kneels down.
            Position& mine = reg.get<Position>(pawn);
            const float dx = there.x - mine.x;
            const float dy = there.y - mine.y;
            const float far = std::sqrt(dx * dx + dy * dy);
            Posture* posture = reg.try_get<Posture>(pawn);
            if (posture != nullptr && far > 0.05f && job.progress <= 0.0f) {
                posture->facingX = dx / far;
                posture->facingY = dy / far;
            }
            if (job.progress <= 0.0f && std::fabs(far - kMedKneelAt) > kMedNearly) {
                const float goes = std::clamp(far - kMedKneelAt, -kMedNearly, kMedNearly);
                const float wayX = far > 0.05f ? dx / far : posture != nullptr ? posture->facingX : 1.0f;
                const float wayY = far > 0.05f ? dy / far : posture != nullptr ? posture->facingY : 0.0f;
                const float x = mine.x + wayX * goes;
                const float y = mine.y + wayY * goes;
                if (map_.walkable(CellPos{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), mine.level})) {
                    if (own != nullptr) {
                        own->vx = wayX * goes;
                        own->vy = wayY * goes;
                    }
                    mine.x = x;
                    mine.y = y;
                    return StepResult::Running;
                }
            }
        }
        job.progress += 1.0f;
        return StepResult::Running;
    }
    job.progress = 0.0f;
    there.x = at.x;
    there.y = at.y;
    there.level = at.level;
    pawnDid(pawn, PawnAction::LiftPawn, job.thing);
    if (job.type == JobType::CapturePrisoner && prisoners_ != nullptr) {
        // An arrest: the pawn stops what it is doing and is carried, unless it resists.
        if (!prisoners_->seize(job.thing, pawn)) {
            why = "it resisted arrest";
            return StepResult::Failed;
        }
    }
    return StepResult::Next;
}

// The carried pawn goes where the rescuer goes: its position follows the rescuer's every second.
JobSystem::StepResult JobSystem::carryPawn(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    const Position& at = reg.get<Position>(pawn);
    Position& there = reg.get<Position>(job.thing);
    there.x = at.x;
    there.y = at.y;
    there.level = at.level;
    return walkTo(pawn, job, job.cell, why);
}

JobSystem::StepResult JobSystem::layPawn(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    Position& there = reg.get<Position>(job.thing);
    // Set down over the carry's lay time, still on the back until then (pawn-carry.md).
    if (laySteps_ > 0 && job.progress < static_cast<float>(job.count == 1 ? frontLaySteps_ : laySteps_)) {
        there = reg.get<Position>(pawn);
        if (Mover* own = reg.try_get<Mover>(pawn)) {
            own->vx = 0.0f;
            own->vy = 0.0f;
        }
        job.progress += 1.0f;
        return StepResult::Running;
    }
    job.progress = 0.0f;
    there.x = static_cast<float>(job.cell.x) + 0.5f;
    there.y = static_cast<float>(job.cell.y) + 0.5f;
    there.level = job.cell.level;
    if (Health* health = reg.try_get<Health>(job.thing)) {
        health->rest = isMedicalBed(job.chair) ? RestKind::HospitalBed : RestKind::Bed;
    }
    pawnDid(pawn, PawnAction::LayPawn, job.thing);
    if (job.type == JobType::CapturePrisoner) {
        std::string error;
        if (prisoners_ == nullptr || !prisoners_->imprison(job.thing, job.chair, pawn, error)) {
            why = error.empty() ? "there are no prisoners here" : error;
            return StepResult::Failed;
        }
    }
    return StepResult::Next;
}

// ---- Bed rest -----------------------------------------------------------------------------------

bool JobSystem::failCheckBedRest(Entity pawn, Job& job, std::string& why) {
    const entt::registry& reg = things_.registry();
    if (!things_.spawned(job.thing) || !reg.all_of<Bed, Footprint>(job.thing)) {
        why = "the bed is gone";
        return false;
    }
    const CellRect rect = reg.get<Footprint>(job.thing).rect();
    if (job.cell.x < rect.minX || job.cell.x >= rect.minX + rect.sizeX || job.cell.y < rect.minY ||
        job.cell.y >= rect.minY + rect.sizeY || job.cell.level != rect.level) {
        why = "the bed moved";
        return false;
    }
    (void)pawn;
    return true;
}

JobSystem::StepResult JobSystem::bedRest(Entity pawn, Job& job, std::string&) {
    entt::registry& reg = things_.registry();
    if (!needsBedRest(pawn)) {
        return StepResult::Next;
    }
    // Fire beside the bed, or the patient alight: it gets up (as a sleeper does, NeedJobs.cpp).
    if (now() % 15 == 0 && fireNear(job.cell, kFireBedRadius, pawn)) {
        return StepResult::Next;
    }
    if (Health* health = reg.try_get<Health>(pawn)) {
        health->rest = isMedicalBed(job.thing) ? RestKind::HospitalBed : RestKind::Bed;
    }
    if (job.until == 0) {
        job.until = now() + 1;  // marks that the pawn has lain down
        pawnDid(pawn, PawnAction::LieDown, job.thing);
    }
    return StepResult::Running;
}

}  // namespace colony
