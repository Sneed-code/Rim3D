// Eating, sleeping and the schedule on the job system (task C6, docs/design/needs.md).
#include "ColonySim/Jobs.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Power.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Protagonist.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Social.h"
#include "ColonySim/Spoilage.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

float needJobsDistSq(CellPos a, CellPos b) {
    const float dx = static_cast<float>(a.x - b.x);
    const float dy = static_cast<float>(a.y - b.y);
    return dx * dx + dy * dy;
}

// Across levels a level counts as kLevelDetourM metres more (docs/design/levels.md).
float needJobsDistSq(const Position& a, CellPos b) {
    return levelDistSq(a.x - (static_cast<float>(b.x) + 0.5f), a.y - (static_cast<float>(b.y) + 0.5f), a.level - b.level);
}

// How far a pawn looks for shelter (cells), how long it stays, and how often a busy pawn checks.
constexpr int kNeedJobsShelterRadius = 30;
constexpr int64_t kNeedJobsShelterSeconds = 120;
constexpr int64_t kNeedJobsShelterCheckEvery = 30;
constexpr float kNeedJobsFireHeatC = 20.0f;  // a room this much hotter than outside was heated by a fire (ours)

}  // namespace

// ---- The think list ---------------------------------------------------------------------------

ScheduleKind JobSystem::scheduleNow(Entity pawn) const {
    const Schedule* schedule = things_.registry().try_get<Schedule>(pawn);
    return schedule != nullptr ? schedule->hours[static_cast<size_t>(time_.hourOfDay())] : ScheduleKind::Anything;
}

// The rest level below which a pawn goes to bed in this hour's schedule.
float JobSystem::sleepBelow(ScheduleKind slot) const {
    switch (slot) {
        case ScheduleKind::Sleep: return rules_.fallAsleepBelow;
        case ScheduleKind::Work: return rules_.napBelowWork;
        case ScheduleKind::Anything:
        case ScheduleKind::Joy: break;
    }
    return rules_.napBelow;
}

// Urgent needs: eat when the stomach is under the seek level, sleep when worn out. Whatever the
// schedule says, a pawn that is hungry or exhausted looks after it first.
bool JobSystem::thinkNeeds(Entity pawn, Job& out) {
    entt::registry& reg = things_.registry();
    if (makeShelterJob(pawn, out)) {
        return true;
    }
    Needs* needs = reg.try_get<Needs>(pawn);
    if (needs == nullptr) {
        return false;
    }
    if (needs->food < rules_.foodSeekBelow && now() >= needs->foodSearchAfter) {
        if (findFood(pawn, out)) {
            return true;
        }
        needs->foodSearchAfter = now() + idleSeconds_;  // nothing to eat now: look again in a minute
    }
    const ScheduleKind slot = scheduleNow(pawn);
    if (!mindIsPlayersOwn(reg, pawn) && needs->rest < (slot == ScheduleKind::Work ? rules_.napBelowWork : rules_.napBelow)) {
        return makeSleepJob(pawn, out);
    }
    return false;
}

// The schedule: a Sleep hour sends a pawn that isn't well rested to bed; a Joy hour keeps it from
// working and sends it to play, sit or stroll until its recreation is full (RecreationJobs.cpp),
// else it waits about.
bool JobSystem::thinkSchedule(Entity pawn, Job& out) {
    const Needs* needs = things_.registry().try_get<Needs>(pawn);
    if (needs == nullptr) {
        return false;
    }
    switch (scheduleNow(pawn)) {
        case ScheduleKind::Sleep:
            if (mindIsPlayersOwn(things_.registry(), pawn)) {
                break;  // no rest need: a sleep hour is a free hour (the player may still sleep the night away)
            }
            return needs->rest < rules_.fallAsleepBelow && makeSleepJob(pawn, out);
        case ScheduleKind::Joy:
            if (mindIsPlayersOwn(things_.registry(), pawn)) {
                break;  // no recreation need: a joy hour is a free hour
            }
            if (makeRecreationJob(pawn, out, recreation_.joyHoursUntil)) {
                return true;
            }
            out = Job{};
            out.type = JobType::Wait;
            out.until = now() + idleSeconds_;
            return true;
        case ScheduleKind::Anything:
        case ScheduleKind::Work: break;
    }
    return false;
}

// RimWorld's SeekSafeTemperature: a pawn outside its safe range goes to the nearest cell it would find comfortable (a
// heated room, a cool cellar), searching outwards in rings, and stays there for `kNeedJobsShelterSeconds`.
bool JobSystem::makeShelterJob(Entity pawn, Job& out) {
    if (temperature_ == nullptr || !temperature_->outsideSafeRange(pawn)) {
        return false;
    }
    float comfortMin = 0.0f;
    float comfortMax = 0.0f;
    float safeMin = 0.0f;
    float safeMax = 0.0f;
    if (!temperature_->comfortRange(pawn, comfortMin, comfortMax) || !temperature_->safeRange(pawn, safeMin, safeMax)) {
        return false;
    }
    const CellPos from = cellOf(things_.registry().get<Position>(pawn));
    // Pass 0 wants a comfortable cell, pass 1 settles for a safe one.
    for (int pass = 0; pass < 2; ++pass) {
        const float lo = pass == 0 ? comfortMin : safeMin;
        const float hi = pass == 0 ? comfortMax : safeMax;
        if (!temperature_->mayBeBetween(lo, hi)) {
            continue;
        }
        for (int ring = 1; ring <= kNeedJobsShelterRadius; ++ring) {
            for (int dy = -ring; dy <= ring; ++dy) {
                for (int dx = -ring; dx <= ring; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != ring) {
                        continue;
                    }
                    const CellPos c{from.x + dx, from.y + dy, from.level};
                    if (!map_.inBounds(c) || !map_.walkable(c)) {
                        continue;
                    }
                    const float t = temperature_->temperatureAt(c);
                    if (t < lo || t > hi || (unsafe_ && unsafe_(c)) || avoiding(pawn, JobTarget{kNoEntity, c}) || !canReach(from, c)) {
                        continue;
                    }
                    out = Job{};
                    out.type = JobType::SeekShelter;
                    out.cell = c;
                    out.until = now() + kNeedJobsShelterSeconds;
                    return true;
                }
            }
        }
    }
    return false;
}

// A pawn on a job it may drop (hauling, waiting) who has become hungry enough to eat or tired
// enough to sleep puts that job down. Player orders and the need jobs themselves run to the end.
void JobSystem::interruptForNeeds(Entity pawn) {
    entt::registry& reg = things_.registry();
    const Job& current = reg.get<Worker>(pawn).job;
    if (current.type == JobType::Recreate && scheduleNow(pawn) == ScheduleKind::Work) {
        endJob(pawn, JobEnd::Interrupted, "time to work");
        return;
    }
    // Out in the cold or heat: off to shelter. Looked at every half minute, not every second, as the search is wide.
    // With a serious hypothermia or heatstroke (RimWorld's JobGiver_SeekSafeTemperature) any job of its own is
    // dropped, firefighting and sleep included: a colonist doesn't keep beating flames in a room at 400 degrees.
    if (!current.forced && current.type != JobType::SeekShelter &&
        (current.type == JobType::Wait || current.type == JobType::HaulToCell || current.type == JobType::Recreate ||
         jobIsGather(current.type) || (temperature_ != nullptr && temperature_->seriousTemperatureInjury(pawn))) &&
        (now() + static_cast<int64_t>(entt::to_integral(pawn))) % kNeedJobsShelterCheckEvery == 0) {
        Job shelter;
        if (makeShelterJob(pawn, shelter)) {
            endJob(pawn, JobEnd::Interrupted, "too cold or hot here");
            startJob(pawn, std::move(shelter));
            return;
        }
    }
    if (current.forced || (current.type != JobType::Wait && current.type != JobType::HaulToCell &&
                           current.type != JobType::Recreate && current.type != JobType::BedRest &&
                           current.type != JobType::Butcher && current.type != JobType::HaulCorpse &&
                           current.type != JobType::CarryToFacility && current.type != JobType::Hunt &&
                           !jobIsGather(current.type))) {
        return;
    }
    const Needs* needs = reg.try_get<Needs>(pawn);
    if (needs == nullptr) {
        return;
    }
    const bool hungry = needs->food < rules_.foodSeekBelow && now() >= needs->foodSearchAfter;
    // A patient resting in bed gets up to eat but not to sleep: it is in bed already.
    const bool sleepy = current.type != JobType::BedRest && needs->rest < sleepBelow(scheduleNow(pawn));
    if (!hungry && !sleepy) {
        return;
    }
    Job job;
    if (thinkEmergency(pawn, job)) {  // a bleeding friend before bed or a meal (MedicineJobs.cpp)
        endJob(pawn, JobEnd::Interrupted, "emergency");
        startJob(pawn, std::move(job));
        return;
    }
    if (!(thinkNeeds(pawn, job) || thinkSchedule(pawn, job)) || (job.type != JobType::Ingest && job.type != JobType::LayDown)) {
        return;
    }
    endJob(pawn, JobEnd::Interrupted, job.type == JobType::Ingest ? "hungry" : "tired");
    startJob(pawn, std::move(job));
}

// ---- Cold --------------------------------------------------------------------------------------

namespace {

// Jobs a pawn may drop when the cold gets to it (outdoor work, hauling, idling). The rest are short or in the middle
// of something (eating, sleeping, tending, refuelling the fire) and finish first. Ours.
bool needJobsYieldsToCold(JobType type) {
    switch (type) {
        case JobType::Wait:
        case JobType::HaulToCell:
        case JobType::Recreate:
        case JobType::Mine:
        case JobType::CutPlant:
        case JobType::HarvestPlant:
        case JobType::RemoveFloor:
        case JobType::Earthworks:
        case JobType::WindowWork:
        case JobType::AffectRoof:
        case JobType::RepairBuilding:
        case JobType::SowCrop:
        case JobType::DeliverResources:
        case JobType::BuildFrame:
        case JobType::Deconstruct:
        case JobType::CleanFilth:
        case JobType::Hunt:
        case JobType::HaulCorpse:
        case JobType::GraveWork:
        case JobType::StringWire:
        case JobType::WireWork:
        case JobType::CarryToFacility:
            return true;
        default:
            return false;
    }
}

}  // namespace

// RimWorld's SeekSafeTemperature, cold side: a pawn outside its safe range (its comfortable range widened by 10 degrees)
// whose hypothermia has set in (`seekWarmthSeverity`) goes to the nearest enclosed room warm enough to recover in and
// stays there until the hypothermia is under `warmEnoughSeverity`. Out of the safe range the illness grows, in it
// shrinks (temperature.md), so a pawn with no warm room near just carries on. Heat is not looked after yet.
bool JobSystem::seekWarmthJob(Entity pawn, Job& out) {
    if (temperature_ == nullptr || rooms_ == nullptr) {
        return false;
    }
    entt::registry& reg = things_.registry();
    float comfyMin = 0.0f;
    float comfyMax = 0.0f;
    if (!reg.all_of<Colonist>(pawn) || !temperature_->comfortRange(pawn, comfyMin, comfyMax)) {
        return false;
    }
    const DefId hypothermia = defs_.idOf("Hediffs", "Hypothermia");
    const TemperatureNumbers& numbers = temperature_->numbers();
    const float safeMin = comfyMin - numbers.safeMarginC;
    const float ambient = temperature_->ambientOf(pawn);
    if (!hypothermia.valid() || ambient >= safeMin + 3.0f ||
        health_.environmentSeverity(pawn, hypothermia) < numbers.seekWarmthSeverity) {
        return false;
    }
    const Position& at = reg.get<Position>(pawn);
    const CellPos from = cellOf(at);
    bool found = false;
    float bestDist = 0.0f;
    CellPos best;
    for (const Room& room : rooms_->rooms()) {
        if (!room.enclosed() || room.outdoors() || room.bounds.level != from.level) {
            continue;
        }
        const float warmth = temperature_->roomTemperature(room.id);
        if (warmth < safeMin + 4.0f || warmth < ambient + 3.0f) {
            continue;
        }
        for (const CellPos c : rooms_->cellsOf(room)) {
            if (!map_.walkable(c) || (unsafe_ && unsafe_(c)) || reservedByOther(JobTarget{kNoEntity, c}, pawn) ||
                avoiding(pawn, JobTarget{kNoEntity, c})) {
                continue;
            }
            const float dist = needJobsDistSq(at, c);
            if ((!found || dist < bestDist) && canReach(from, c)) {
                found = true;
                bestDist = dist;
                best = c;
            }
        }
    }
    if (!found) {
        return false;
    }
    out = Job{};
    out.type = JobType::SeekWarmth;
    out.cell = best;
    out.until = now() + 8 * kSecondsPerHour;
    return true;
}

bool JobSystem::thinkTemperature(Entity pawn, Job& out) {
    return seekWarmthJob(pawn, out);
}

// Every 15 steps a pawn on a job it may drop looks at the cold.
void JobSystem::interruptForCold(Entity pawn) {
    if (temperature_ == nullptr || (static_cast<uint64_t>(now()) + entt::to_integral(pawn)) % 15 != 0) {
        return;
    }
    const Job& current = things_.registry().get<Worker>(pawn).job;
    if (current.forced || !needJobsYieldsToCold(current.type)) {
        return;
    }
    Job job;
    if (seekWarmthJob(pawn, job)) {
        endJob(pawn, JobEnd::Interrupted, "cold");
        startJob(pawn, std::move(job));
    }
}

// Stands in the warm room until the hypothermia is nearly gone, the eight hours are up or the room has gone cold.
JobSystem::StepResult JobSystem::warmWait(Entity pawn, Job& job, std::string& why) {
    (void)why;
    if (temperature_ == nullptr || now() >= job.until) {
        return StepResult::Next;
    }
    const DefId hypothermia = defs_.idOf("Hediffs", "Hypothermia");
    const TemperatureNumbers& numbers = temperature_->numbers();
    float comfyMin = 0.0f;
    float comfyMax = 0.0f;
    if (!hypothermia.valid() || health_.environmentSeverity(pawn, hypothermia) <= numbers.warmEnoughSeverity ||
        !temperature_->comfortRange(pawn, comfyMin, comfyMax) ||
        temperature_->ambientOf(pawn) < comfyMin - numbers.safeMarginC) {
        return StepResult::Next;
    }
    return StepResult::Running;
}

// ---- Eating -----------------------------------------------------------------------------------

// RimWorld's "best food": the tastiest kind the pawn can reach, the nearest of that kind. Food only
// good for desperate times is eaten only when the pawn is ravenous.
bool JobSystem::findFood(Entity pawn, Job& out, bool commit) {
    const entt::registry& reg = things_.registry();
    const Needs& needs = reg.get<Needs>(pawn);
    const Position& at = reg.get<Position>(pawn);
    const CellPos pawnCell = cellOf(at);
    Entity best = kNoEntity;
    int bestTier = -1;
    float bestDist = 0.0f;
    for (const auto [item, thing, pos, stack] : reg.view<const Thing, const Position, const StackCount>().each()) {
        (void)stack;
        const int tier = thing.def.value < foodTier_.size() ? foodTier_[thing.def.value] : -1;
        if (tier < 0 || (tier == 0 && needs.food >= rules_.foodRavenousBelow)) {
            continue;
        }
        const float dist = needJobsDistSq(at, cellOf(pos));
        const bool better = best == kNoEntity || tier > bestTier || (tier == bestTier && (dist < bestDist || (dist == bestDist && item < best)));
        if (!better) {
            continue;
        }
        const JobTarget target{item, CellPos{}};
        if (reservedByOther(target, pawn) || avoiding(pawn, target) || !canReach(pawnCell, cellOf(pos))) {
            continue;
        }
        best = item;
        bestTier = tier;
        bestDist = dist;
    }
    // A powered dispenser with raw food in its hoppers counts as a meal of its kind at the cell the pawn would stand on.
    Entity dispenser = kNoEntity;
    CellPos dispenserSpot;
    for (const auto [building, thing, footprint] : reg.view<const Thing, const Footprint>().each()) {
        (void)footprint;
        const float cost = thing.def.value < pasteCost_.size() ? pasteCost_[thing.def.value] : 0.0f;
        const DefId meal = cost > 0.0f ? pasteMeal_[thing.def.value] : DefId{};
        if (!meal.valid() || foodTier_[meal.value] < bestTier || (power_ != nullptr && !power_->running(building)) ||
            pasteStock(building) < cost) {
            continue;
        }
        CellPos spot;
        if (!pasteSpot(building, pawn, spot)) {
            continue;
        }
        const int tier = foodTier_[meal.value];
        const float dist = needJobsDistSq(at, spot);
        if (best == kNoEntity || tier > bestTier || (tier == bestTier && dist < bestDist)) {
            dispenser = building;
            dispenserSpot = spot;
            best = building;
            bestTier = tier;
            bestDist = dist;
        }
    }
    if (best == kNoEntity) {
        return false;
    }
    if (dispenser != kNoEntity) {
        if (!commit) {
            out = Job{};
            out.type = JobType::Ingest;
            return true;
        }
        best = dispensePaste(dispenser, dispenserSpot);
    }
    const DefId def = reg.get<Thing>(best).def;
    const float nutrition = nutrition_[def.value];
    // As many as it takes to fill the stomach, up to what a pawn eats at once.
    const int wanted = std::max(1, static_cast<int>(std::ceil((1.0f - needs.food) / nutrition - 0.001f)));
    const CellPos foodCell = cellOf(reg.get<Position>(best));
    out = Job{};
    out.type = JobType::Ingest;
    out.thing = best;
    out.count = std::min({reg.get<StackCount>(best).count, static_cast<int>(maxIngest_[def.value]), wanted});
    out.chair = findChair(pawn, foodCell, out.cell);
    if (out.chair == kNoEntity) {
        out.cell = foodCell;  // no table to sit at: eat where the food lies
    }
    return true;
}

// The protagonist's bag (sneed, 2026-11-16): below the seek level, before it gets hungry, it eats the best food it
// carries at once, wherever it is and whatever it is doing, steered by the player or not: the best kind first (the
// food tiers, tastiest last), the most filling of that kind next. Like any meal, as many as fill the stomach, up to
// what is eaten at once. Food for desperate times only when ravenous. Not while down.
bool JobSystem::autoEatFromBag(Entity pawn) {
    entt::registry& reg = things_.registry();
    if (!mindIsPlayersOwn(reg, pawn)) {
        return false;
    }
    Needs* needs = reg.try_get<Needs>(pawn);
    Gear* gear = reg.try_get<Gear>(pawn);
    if (needs == nullptr || gear == nullptr || gear->inventory.empty() || needs->food >= rules_.foodSeekBelow ||
        health_.incapacitated(pawn)) {
        return false;
    }
    Entity best = kNoEntity;
    int bestTier = -1;
    float bestNutrition = 0.0f;
    for (const Entity item : gear->inventory) {
        if (!reg.valid(item) || !reg.all_of<Thing>(item)) {
            continue;
        }
        const DefId def = reg.get<Thing>(item).def;
        const int tier = def.value < foodTier_.size() ? foodTier_[def.value] : -1;
        if (tier < 0 || (tier == 0 && needs->food >= rules_.foodRavenousBelow) || (drugs_ != nullptr && drugs_->isDrug(def))) {
            continue;
        }
        const float nutrition = nutrition_[def.value];
        if (best == kNoEntity || tier > bestTier || (tier == bestTier && (nutrition > bestNutrition || (nutrition == bestNutrition && item < best)))) {
            best = item;
            bestTier = tier;
            bestNutrition = nutrition;
        }
    }
    if (best == kNoEntity || bestNutrition <= 0.0f) {
        return false;
    }
    const DefId def = reg.get<Thing>(best).def;
    const StackCount* stack = reg.try_get<StackCount>(best);
    const int have = stack != nullptr ? stack->count : 1;
    const int wanted = std::max(1, static_cast<int>(std::ceil((1.0f - needs->food) / bestNutrition - 0.001f)));
    const int count = std::min({have, static_cast<int>(maxIngest_[def.value]), wanted});
    Entity eaten = best;
    if (count < have) {
        eaten = things_.splitOff(best, count);  // the rest stays in the bag
        if (eaten == kNoEntity) {
            return false;
        }
    } else {
        gear->inventory.erase(std::find(gear->inventory.begin(), gear->inventory.end(), best));
        reg.remove<EquippedBy>(best);
    }
    const float before = needs->food;
    needs->food = std::min(1.0f, needs->food + bestNutrition * static_cast<float>(count));
    needs->foodSearchAfter = 0;
    if (spoilage_ != nullptr) {
        spoilage_->eaten(pawn, eaten);
    }
    const bool humanIngredient = spoilage_ != nullptr && spoilage_->humanlikeIngredient(eaten);
    things_.destroy(eaten);
    Event event;
    event.type = EventType::PawnAte;
    event.thing = pawn;
    event.def = def;
    event.cell = cellOf(reg.get<Position>(pawn));
    event.amount = needs->food - before;
    event.message = "bag";
    event.part = humanIngredient ? 1 : -1;
    events_.push_back(std::move(event));
    return true;
}

Entity JobSystem::findChair(Entity pawn, CellPos from, CellPos& cell) const {
    const entt::registry& reg = things_.registry();
    Entity best = kNoEntity;
    float bestDist = 0.0f;
    const float radiusSq = rules_.eatSpotRadius * rules_.eatSpotRadius;
    for (const auto [chair, thing, footprint] : reg.view<const Thing, const Footprint>().each()) {
        if (isChair_[thing.def.value] == 0 || !reg.all_of<Position>(chair) || reg.any_of<Toppled, Unowned>(chair)) {
            continue;
        }
        const CellRect rect = footprint.rect();
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                const CellPos c{x, y, rect.level};
                const float dist = needJobsDistSq(from, c);
                if (c.level != from.level || dist > radiusSq || !map_.walkable(c)) {
                    continue;
                }
                if (best != kNoEntity && (dist > bestDist || (dist == bestDist && chair >= best))) {
                    continue;
                }
                bool besideTable = false;
                const CellPos around[4] = {{c.x + 1, c.y, c.level}, {c.x - 1, c.y, c.level}, {c.x, c.y + 1, c.level}, {c.x, c.y - 1, c.level}};
                for (const CellPos& n : around) {
                    const Entity building = map_.inBounds(n) ? map_.buildingAt(n) : kNoEntity;
                    besideTable = besideTable || (building != kNoEntity && isTable_[reg.get<Thing>(building).def.value] != 0 && !reg.all_of<Toppled>(building));
                }
                if (!besideTable || reservedByOther(JobTarget{kNoEntity, c}, pawn) ||
                    avoiding(pawn, JobTarget{kNoEntity, c}) || !canReach(from, c)) {
                    continue;
                }
                best = chair;
                bestDist = dist;
                cell = c;
            }
        }
    }
    return best;
}

bool JobSystem::failCheckIngest(Entity pawn, Job& job, std::string& why) {
    entt::registry& reg = things_.registry();
    if (job.step <= kIngestPickUpStep) {
        if (!things_.spawned(job.thing)) {
            why = "the food is gone";
            return false;
        }
    } else {
        const Carrying* carrying = reg.try_get<Carrying>(pawn);
        if (carrying == nullptr || carrying->thing != job.thing || !reg.valid(job.thing)) {
            why = "it lost the food";
            return false;
        }
    }
    if (job.chair != kNoEntity && !things_.spawned(job.chair)) {
        // The chair was taken away: eat wherever the pawn is, once it has the food.
        release(pawn, job);
        job.chair = kNoEntity;
        job.cell = job.step <= kIngestPickUpStep ? cellOf(reg.get<Position>(job.thing)) : cellOf(reg.get<Position>(pawn));
        reserve(pawn, job);
    }
    return true;
}

JobSystem::StepResult JobSystem::eat(Entity pawn, Job& job, std::string&) {
    entt::registry& reg = things_.registry();
    const Entity food = job.thing;
    const DefId def = reg.get<Thing>(food).def;
    if (job.until == 0) {
        // Sitting down to it. The pawn eats all it carries in one sitting, as RimWorld's.
        job.until = now() + std::max<int64_t>(1, static_cast<int64_t>(std::lround(ingestSeconds_[def.value])));
        pawnDid(pawn, PawnAction::Eat, food);
        return StepResult::Running;
    }
    if (now() < job.until) {
        return StepResult::Running;
    }
    if (drugs_ != nullptr && drugs_->isDrug(def)) {
        // A drug: one dose per item, no nutrition (docs/design/drugs.md).
        const int doses = reg.get<StackCount>(food).count;
        reg.remove<Carrying>(pawn);
        things_.destroy(food);
        for (int i = 0; i < doses; ++i) {
            drugs_->takeDose(pawn, def, now());
        }
        return StepResult::Next;
    }
    const int count = reg.get<StackCount>(food).count;
    Needs& needs = reg.get<Needs>(pawn);
    const float before = needs.food;
    needs.food = std::min(1.0f, needs.food + nutrition_[def.value] * static_cast<float>(count));
    reg.remove<Carrying>(pawn);
    const bool humanIngredient = spoilage_ != nullptr && spoilage_->humanlikeIngredient(food);
    if (spoilage_ != nullptr) {
        spoilage_->eaten(pawn, food);
    }
    things_.destroy(food);
    Event event;
    event.type = EventType::PawnAte;
    event.thing = pawn;
    event.def = def;
    event.cell = cellOf(reg.get<Position>(pawn));
    event.amount = needs.food - before;
    event.message = job.chair != kNoEntity ? "table" : "ground";
    event.part = humanIngredient ? 1 : -1;  // 1: cooked from human flesh (the mood minds)
    events_.push_back(std::move(event));
    return StepResult::Next;
}

// ---- Sleeping ---------------------------------------------------------------------------------

// The dead, and pawns gone for good, own no bed: the next one who needs it may have it.
void JobSystem::freeBedsOfTheDead() {
    const entt::registry& reg = things_.registry();
    for (const auto [bed, owned] : things_.registry().view<Bed>().each()) {
        owned.owners.erase(std::remove_if(owned.owners.begin(), owned.owners.end(),
                                          [&](Entity owner) {
                                              const Health* health = reg.valid(owner) ? reg.try_get<Health>(owner) : nullptr;
                                              return !reg.valid(owner) || (health != nullptr && health->dead);
                                          }),
                           owned.owners.end());
    }
}

Entity JobSystem::bedOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const ConcubineVisit* visit = reg.valid(pawn) ? reg.try_get<ConcubineVisit>(pawn) : nullptr;
    for (const auto [bed, owners] : reg.view<const Bed>().each()) {
        if (visit != nullptr && visit->guest && visit->bed == bed) {
            continue;  // only lent for a visit (docs/design/lovin.md "Concubines")
        }
        if (std::find(owners.owners.begin(), owners.owners.end(), pawn) != owners.owners.end()) {
            return bed;
        }
    }
    return kNoEntity;
}

// The cell of the bed that is `pawn`'s: its slot's cell, the i-th cell of the bed's footprint.
bool JobSystem::bedSlotCell(Entity bed, Entity pawn, CellPos& out) const {
    const entt::registry& reg = things_.registry();
    // A knocked-over bed is slept beside, not in (docs/design/solids.md).
    if (!things_.spawned(bed) || !reg.all_of<Bed, Footprint>(bed) || reg.all_of<Toppled>(bed)) {
        return false;
    }
    const std::vector<Entity>& owners = reg.get<Bed>(bed).owners;
    const auto it = std::find(owners.begin(), owners.end(), pawn);
    if (it == owners.end()) {
        return false;
    }
    const CellRect rect = reg.get<Footprint>(bed).rect();
    const int index = static_cast<int>(it - owners.begin());
    if (index >= rect.sizeX * rect.sizeY) {
        return false;
    }
    out = CellPos{rect.minX + index % rect.sizeX, rect.minY + index / rect.sizeX, rect.level};
    return true;
}

// The pawn's own bed, or else the nearest free one, which then becomes its own (RimWorld's
// colonists claim a bed by sleeping in it). A pawn whose partner's bed has a slot free moves in with it, and
// colonists who are not partners don't share a bed (docs/design/lovin.md). False: sleep on the ground.
bool JobSystem::findBed(Entity pawn, Entity& bed, CellPos& cell) {
    entt::registry& reg = things_.registry();
    if (beforeFindBed_) {
        beforeFindBed_(pawn);  // harems: tonight's turn in the man's bed
    }
    const Position& at = reg.get<Position>(pawn);
    const CellPos pawnCell = cellOf(at);
    const auto usable = [&](Entity candidate, CellPos c) {
        return map_.walkable(c) && !reservedByOther(JobTarget{kNoEntity, c}, pawn) &&
               !avoiding(pawn, JobTarget{candidate, CellPos{}}) && canReach(pawnCell, c) &&
               !bedOccupied(c, pawn);  // a downed patient carried here has no job, so nothing is reserved
    };

    const auto slotsOf = [&](Entity candidate) {
        return std::max(1, static_cast<int>(defs_.get(reg.get<Thing>(candidate).def).integer("building.sleepingSlots", 1)));
    };
    const Entity partner = partnerOf_ ? partnerOf_(pawn) : kNoEntity;
    // Two colonists with a social life share a bed only if they are partners (RimWorld's rule); pawns without one
    // (no social rules) share as before.
    const auto sharable = [&](const Bed& owners) {
        if (!reg.all_of<Social>(pawn)) {
            return true;
        }
        return std::all_of(owners.owners.begin(), owners.owners.end(),
                           [&](Entity o) { return o == pawn || o == partner || !reg.valid(o) || !reg.all_of<Social>(o); });
    };

    const Entity owned = bedOf(pawn);
    // A partner's bed with a slot free (a double bed): the pawn moves into it, giving up its own.
    if (partner != kNoEntity && things_.spawned(partner)) {
        const Entity theirs = bedOf(partner);
        if (theirs != kNoEntity && theirs != owned && things_.spawned(theirs) && isMedical_[reg.get<Thing>(theirs).def.value] == 0 &&
            reg.all_of<PrisonBed>(theirs) == reg.all_of<Prisoner>(pawn)) {
            Bed& shared = reg.get<Bed>(theirs);
            const CellRect rect = reg.get<Footprint>(theirs).rect();
            const int index = static_cast<int>(shared.owners.size());
            const CellPos c{rect.minX + index % rect.sizeX, rect.minY + index / rect.sizeX, rect.level};
            if (index < slotsOf(theirs) && index < rect.sizeX * rect.sizeY && sharable(shared) && usable(theirs, c)) {
                if (owned != kNoEntity) {
                    auto& mine = reg.get<Bed>(owned).owners;
                    mine.erase(std::remove(mine.begin(), mine.end(), pawn), mine.end());
                }
                shared.owners.push_back(pawn);
                bed = theirs;
                cell = c;
                return true;
            }
        }
    }
    if (owned != kNoEntity) {
        CellPos c;
        if (bedSlotCell(owned, pawn, c) && usable(owned, c)) {
            bed = owned;
            cell = c;
            return true;
        }
        return false;
    }

    Entity best = kNoEntity;
    float bestDist = 0.0f;
    bool bestPreferred = false;
    for (const auto [candidate, thing, owners, footprint] : reg.view<const Thing, const Bed, const Footprint>().each()) {
        const int slots = std::max(1, static_cast<int>(defs_.get(thing.def).integer("building.sleepingSlots", 1)));
        // A medical bed is for patients: nobody claims one to sleep in (RimWorld's rule).
        if (static_cast<int>(owners.owners.size()) >= slots || !things_.spawned(candidate) || reg.all_of<Toppled>(candidate) || isMedical_[thing.def.value] != 0 ||
            !sharable(owners)) {
            continue;
        }
        // Prison beds are for prisoners and nobody else, and nobody walks off to sleep in a ruin.
        if (reg.all_of<Unowned>(candidate) || reg.all_of<PrisonBed>(candidate) != reg.all_of<Prisoner>(pawn)) {
            continue;
        }
        const CellRect rect = footprint.rect();
        const int index = static_cast<int>(owners.owners.size());
        if (index >= rect.sizeX * rect.sizeY) {
            continue;
        }
        const CellPos c{rect.minX + index % rect.sizeX, rect.minY + index / rect.sizeX, rect.level};
        const float dist = needJobsDistSq(at, c);
        const bool preferred = bedPreferred_ && bedPreferred_(pawn, candidate);
        if (best != kNoEntity && bestPreferred && !preferred) {
            continue;
        }
        const bool better = best == kNoEntity || (preferred && !bestPreferred) || dist < bestDist || (dist == bestDist && candidate < best);
        if (!better || !usable(candidate, c)) {
            continue;
        }
        best = candidate;
        bestDist = dist;
        bestPreferred = preferred;
        cell = c;
    }
    if (best == kNoEntity) {
        return false;
    }
    reg.get<Bed>(best).owners.push_back(pawn);
    bed = best;
    return true;
}

// ---- Visits (docs/design/lovin.md "Concubines") -----------------------------------------------------

Entity JobSystem::visitBed(Entity a, Entity b) const {
    const entt::registry& reg = things_.registry();
    const CellPos from[2] = {cellOf(reg.get<Position>(a)), cellOf(reg.get<Position>(b))};
    const auto fits = [&](Entity bed) {
        if (!things_.spawned(bed) || !reg.all_of<Bed, Footprint>(bed) || reg.any_of<Toppled, Unowned, PrisonBed>(bed) ||
            isMedical_[reg.get<Thing>(bed).def.value] != 0) {
            return false;
        }
        const std::vector<Entity>& owners = reg.get<Bed>(bed).owners;
        const CellRect rect = reg.get<Footprint>(bed).rect();
        const int slots = std::min(rect.sizeX * rect.sizeY,
                                   static_cast<int>(defs_.get(reg.get<Thing>(bed).def).integer("building.sleepingSlots", 1)));
        int next = static_cast<int>(owners.size());
        for (int i = 0; i < 2; ++i) {
            const Entity pawn = i == 0 ? a : b;
            const auto it = std::find(owners.begin(), owners.end(), pawn);
            const int index = it != owners.end() ? static_cast<int>(it - owners.begin()) : next++;
            const CellPos c{rect.minX + index % rect.sizeX, rect.minY + index / rect.sizeX, rect.level};
            if (index >= slots || !map_.walkable(c) || reservedByOther(JobTarget{kNoEntity, c}, pawn) || bedOccupied(c, pawn) ||
                !canReach(from[i], c)) {
                return false;
            }
        }
        return true;
    };
    for (const Entity bed : {bedOf(a), bedOf(b)}) {
        if (bed != kNoEntity && fits(bed)) {
            return bed;
        }
    }
    Entity best = kNoEntity;
    float bestDist = 0.0f;
    for (const auto [bed, owned, footprint] : reg.view<const Bed, const Footprint>().each()) {
        const float dist = needJobsDistSq(reg.get<Position>(a), CellPos{footprint.rect().minX, footprint.rect().minY, footprint.rect().level});
        if (owned.owners.empty() && (best == kNoEntity || dist < bestDist || (dist == bestDist && bed < best)) && fits(bed)) {
            best = bed;
            bestDist = dist;
        }
    }
    return best;
}

bool JobSystem::startBedVisit(Entity pawn, Entity bed, bool& guest, std::string& error) {
    entt::registry& reg = things_.registry();
    guest = false;
    if (!takesOrders(pawn, error)) {
        return false;
    }
    std::vector<Entity>& owners = reg.get<Bed>(bed).owners;
    guest = std::find(owners.begin(), owners.end(), pawn) == owners.end();
    if (guest) {
        owners.push_back(pawn);
    }
    CellPos cell;
    if (!bedSlotCell(bed, pawn, cell)) {
        endBedVisit(pawn, bed, guest);
        error = "the bed is gone";
        return false;
    }
    Worker& worker = reg.get<Worker>(pawn);
    if (worker.job.type == JobType::LayDown && worker.job.thing == bed && worker.job.cell == cell && worker.job.step + 1 < jobStepCount(worker.job.type)) {
        return true;  // in it already, or on its way there
    }
    if (worker.job.type != JobType::None) {
        endJob(pawn, JobEnd::Interrupted, "off to bed");
    }
    Job job;
    job.type = JobType::LayDown;
    job.thing = bed;
    job.cell = cell;
    job.forced = true;
    startJob(pawn, std::move(job));
    return true;
}

void JobSystem::endBedVisit(Entity pawn, Entity bed, bool guest) {
    entt::registry& reg = things_.registry();
    if (!guest) {
        return;  // its own bed: it sleeps on, or gets up when it isn't tired
    }
    if (const Worker* worker = reg.valid(pawn) ? reg.try_get<Worker>(pawn) : nullptr;
        worker != nullptr && worker->job.type == JobType::LayDown && worker->job.thing == bed) {
        endJob(pawn, JobEnd::Interrupted, "back to its own bed");
    }
    if (reg.valid(bed) && reg.all_of<Bed>(bed)) {
        std::vector<Entity>& owners = reg.get<Bed>(bed).owners;
        owners.erase(std::remove(owners.begin(), owners.end(), pawn), owners.end());
    }
}

bool JobSystem::fireNear(CellPos cell, int radius, Entity pawn) const {
    if (fire_ == nullptr) {
        return false;
    }
    if (pawn != kNoEntity && things_.registry().all_of<Burning>(pawn)) {
        return true;
    }
    // A room a fire has heated past what the pawn can stand counts as fire too. Not one that is only as hot as the day: in a
    // heat wave nobody slept for as long as it lasted, on their feet at no rest at all (the soak runs, arid 512 seed 7 day 19).
    float safeMin = 0.0f;
    float safeMax = 0.0f;
    if (pawn != kNoEntity && temperature_ != nullptr && temperature_->safeRange(pawn, safeMin, safeMax) &&
        temperature_->temperatureAt(cell) > std::max(safeMax, temperature_->outdoor() + kNeedJobsFireHeatC)) {
        return true;
    }
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            const CellPos c{cell.x + dx, cell.y + dy, cell.level};
            if (map_.inBounds(c) && fire_->burning(c)) {
                return true;
            }
        }
    }
    return false;
}

bool JobSystem::makeSleepJob(Entity pawn, Job& out) {
    Entity bed = kNoEntity;
    CellPos cell;
    out = Job{};
    out.type = JobType::LayDown;
    if (findBed(pawn, bed, cell)) {
        out.thing = bed;
        out.cell = cell;
    } else {
        out.cell = cellOf(things_.registry().get<Position>(pawn));  // the ground, right here
        // Not in a doorway, where it would hold the door open and stand in everyone's way (the year run, colony-scenario.md):
        // the first free cell beside it.
        if (map_.isDoor(out.cell)) {
            for (const auto& [dx, dy] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
                const CellPos c{out.cell.x + dx, out.cell.y + dy, out.cell.level};
                if (map_.inBounds(c) && map_.walkable(c) && map_.obstacleDm(c) == 0 && !map_.isDoor(c)) {
                    out.cell = c;
                    break;
                }
            }
        }
    }
    // Nobody lies down beside a fire, or while alight: it does something else (fights the fire, gets away) first.
    if (fireNear(out.cell, kFireBedRadius, pawn) || fireNear(cellOf(things_.registry().get<Position>(pawn)), kFireBedRadius)) {
        out = Job{};
        return false;
    }
    return true;
}

bool JobSystem::failCheckLayDown(Entity pawn, Job& job, std::string& why) {
    if (job.thing == kNoEntity) {
        return true;
    }
    CellPos cell;
    if (!bedSlotCell(job.thing, pawn, cell) || cell != job.cell) {
        why = "the bed is gone or no longer its own";
        return false;
    }
    return true;
}

JobSystem::StepResult JobSystem::lie(Entity pawn, Job& job, std::string&) {
    entt::registry& reg = things_.registry();
    if (Health* health = reg.try_get<Health>(pawn)) {
        health->rest = job.thing != kNoEntity ? RestKind::Bed : RestKind::Ground;
    }
    if (job.until == 0) {
        job.until = now() + 1;  // marks that the pawn has lain down
        pawnDid(pawn, PawnAction::LieDown, job.thing);
        return StepResult::Running;
    }
    // Fire beside the bed, or the sleeper alight: it wakes (RimWorld wakes a sleeper that is hurt).
    if (now() % 15 == 0 && fireNear(job.cell, kFireBedRadius, pawn)) {
        return StepResult::Next;
    }
    // During lovin the pawn stays in bed with its partner whatever its rest (docs/design/lovin.md).
    if (reg.any_of<Lovin, ConcubineVisit>(pawn)) {
        return StepResult::Running;
    }
    // The player's own sleep (SleepCommand): only passes the night, ends at morning or when woken.
    if (job.handsOn != 0) {
        return time_.hourOfDay() == rules_.nightToHour ? StepResult::Next : StepResult::Running;
    }
    Needs& needs = reg.get<Needs>(pawn);
    const bool sleepHour = scheduleNow(pawn) == ScheduleKind::Sleep;
    if (needs.rest >= rules_.wakeAt && !(sleepHour && rules_.sleepThroughNight)) {
        return StepResult::Next;
    }
    if (!sleepHour && needs.rest >= rules_.wakeOutsideSleepAt) {
        return StepResult::Next;
    }
    // A pawn that is starving wakes to eat, if there is something to eat. Not a prisoner: it only eats what a warden brings, and
    // got up and lay down again every two seconds all night (the soak runs, swamp 256 seed 6 day 5).
    if (needs.food < rules_.foodRavenousBelow && now() >= needs.foodSearchAfter && !reg.all_of<Prisoner>(pawn)) {
        Job food;
        if (findFood(pawn, food, false)) {
            return StepResult::Next;
        }
        needs.foodSearchAfter = now() + idleSeconds_;
    }
    return StepResult::Running;
}

// Awake: the pawn sits up, stretches and gets out of bed before it goes about its day. At once from the bare ground, when
// something is wrong (a raid alarm, a fire at home or beside the bed, hunger that woke it), even half up, or when the player's own colonist slept.
JobSystem::StepResult JobSystem::rise(Entity pawn, Job& job) {
    const bool hurry = (emergency_ && emergency_()) || fireNear(job.cell, kFireBedRadius, pawn);
    if (job.progress == 0.0f) {
        wakeUp(pawn, job);
        const Needs* needs = things_.registry().try_get<Needs>(pawn);
        if (rules_.riseSeconds <= 0.0f || job.thing == kNoEntity || job.handsOn != 0 || hurry ||
            (needs != nullptr && needs->food < rules_.foodRavenousBelow)) {
            return StepResult::Next;
        }
        job.progress = 1.0f;
        job.until = now() + static_cast<int64_t>(std::lround(rules_.riseSeconds));
    }
    return now() < job.until && !hurry ? StepResult::Running : StepResult::Next;
}

void JobSystem::wakeUp(Entity pawn, const Job& job) {
    entt::registry& reg = things_.registry();
    if (Health* health = reg.try_get<Health>(pawn)) {
        health->rest = RestKind::Ground;
    }
    if (job.until == 0) {
        return;  // never lay down
    }
    pawnDid(pawn, PawnAction::GetUp, job.thing);
    Event event;
    event.type = EventType::PawnWokeUp;
    event.thing = pawn;
    event.def = reg.get<Thing>(pawn).def;
    event.cell = job.cell;
    event.target = job.thing;
    event.message = job.thing != kNoEntity ? "bed" : "ground";
    if (const Needs* needs = reg.try_get<Needs>(pawn)) {
        event.amount = needs->rest;
    }
    events_.push_back(std::move(event));
}

// ---- Commands ---------------------------------------------------------------------------------

bool JobSystem::setSchedule(Entity pawn, int hour, ScheduleKind kind, std::string& error) {
    entt::registry& reg = things_.registry();
    Schedule* schedule = reg.valid(pawn) ? reg.try_get<Schedule>(pawn) : nullptr;
    if (schedule == nullptr) {
        error = "that pawn has no schedule";
        return false;
    }
    if (hour < 0 || hour > 23) {
        error = "an hour is 0 to 23";
        return false;
    }
    schedule->hours[static_cast<size_t>(hour)] = kind;
    return true;
}

bool JobSystem::assignBed(Entity bed, Entity pawn, std::string& error) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(bed) || !reg.all_of<Bed, Thing>(bed)) {
        error = "that isn't a bed";
        return false;
    }
    Bed& owned = reg.get<Bed>(bed);
    if (pawn == kNoEntity) {
        owned.owners.clear();
        return true;
    }
    if (!reg.valid(pawn) || !reg.all_of<Needs>(pawn)) {
        error = "that pawn doesn't sleep";
        return false;
    }
    if (reg.all_of<PrisonBed>(bed) != reg.all_of<Prisoner>(pawn)) {
        error = reg.all_of<PrisonBed>(bed) ? "that is a prison bed, for prisoners only" : "a prisoner sleeps only in a prison bed";
        return false;
    }
    if (std::find(owned.owners.begin(), owned.owners.end(), pawn) != owned.owners.end()) {
        return true;
    }
    const int slots = std::max(1, static_cast<int>(defs_.get(reg.get<Thing>(bed).def).integer("building.sleepingSlots", 1)));
    if (static_cast<int>(owned.owners.size()) >= slots) {
        error = "that bed is full";
        return false;
    }
    // A pawn has one bed: it gives up the one it had.
    for (const auto [other, beds] : reg.view<Bed>().each()) {
        (void)other;
        beds.owners.erase(std::remove(beds.owners.begin(), beds.owners.end(), pawn), beds.owners.end());
    }
    owned.owners.push_back(pawn);
    return true;
}

}  // namespace colony
