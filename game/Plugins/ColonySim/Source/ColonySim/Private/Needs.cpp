#include "ColonySim/Needs.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Protagonist.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <string>

namespace colony {

float mattressTop(const Def& bed, size_t bunk) {
    if (bed.count("visual.sleepHeights") > bunk) {
        return static_cast<float>(bed.numberAt("visual.sleepHeights", bunk, 0.0));
    }
    if (bed.has("visual.sleepHeight")) {
        return static_cast<float>(bed.number("visual.sleepHeight", 0.0));
    }
    const std::string& name = bed.defName();
    return name.find("Bedroll") != std::string::npos ? 0.08f : name.find("Spot") != std::string::npos ? 0.0f : 0.45f;
}

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

float needsFloat(const Def& def, const char* path, float fallback) {
    return static_cast<float>(def.number(path, fallback));
}

// A trait stat for a pawn: `base` times the `statFactors.<stat>` and plus the `statOffsets.<stat>` of each of the
// pawn's trait degrees (Gourmand's hunger factor, Quick sleeper's rest offset).
float needsTraitStat(const DefDatabase& defs, const entt::registry& reg, Entity pawn, const char* stat, float base) {
    const Colonist* colonist = reg.try_get<Colonist>(pawn);
    if (colonist == nullptr) {
        return base;
    }
    float factor = 1.0f;
    float offset = 0.0f;
    for (const TraitRecord& record : colonist->traits) {
        const Def* trait = defs.find("Traits", record.def);
        if (trait == nullptr) {
            continue;
        }
        for (size_t i = 0; i < trait->count("degreeDatas"); ++i) {
            const std::string path = "degreeDatas." + std::to_string(i);
            if (trait->integer((path + ".degree").c_str(), 0) == record.degree) {
                factor *= static_cast<float>(trait->number((path + ".statFactors." + stat).c_str(), 1.0));
                offset += static_cast<float>(trait->number((path + ".statOffsets." + stat).c_str(), 0.0));
            }
        }
    }
    return base * factor + offset;
}

// Work that builds muscle: digging, felling, building, hauling, fighting fires.
bool needsHardWork(JobType type) {
    switch (type) {
        case JobType::HaulToCell:
        case JobType::DeliverResources:
        case JobType::BuildFrame:
        case JobType::Deconstruct:
        case JobType::Mine:
        case JobType::CutPlant:
        case JobType::ExtinguishFire:
        case JobType::HaulCorpse:
        case JobType::DeepWork:
        case JobType::RemoveFloor:
        case JobType::Earthworks:
        case JobType::MoveBuilding:
        case JobType::UprightBuilding:
        case JobType::GraveWork: return true;
        default: return false;
    }
}

}  // namespace

PhysiqueRules PhysiqueRules::read(const DefDatabase& defs) {
    PhysiqueRules r;
    const Def* def = defs.find("Rules", "NeedRules");
    if (def == nullptr || !def->has("physique")) {
        return r;
    }
    r.present = true;
    r.fatPerDay = std::clamp(needsFloat(*def, "physique.ratePerDay.fat", 0.0f), 0.0f, 1.0f);
    r.musclePerDay = std::clamp(needsFloat(*def, "physique.ratePerDay.muscle", 0.0f), 0.0f, 1.0f);
    r.fatFed = needsFloat(*def, "physique.fat.Fed", 0.0f);
    r.fatHungry = needsFloat(*def, "physique.fat.Hungry", 0.0f);
    r.fatStarving = needsFloat(*def, "physique.fat.Starving", 0.0f);
    r.fatHardWork = needsFloat(*def, "physique.fat.hardWork", 0.0f);
    r.muscleHardWork = needsFloat(*def, "physique.muscle.hardWork", 0.0f);
    r.muscleRest = needsFloat(*def, "physique.muscle.otherwise", 0.0f);
    r.muscleStarving = needsFloat(*def, "physique.muscle.Starving", 0.0f);
    r.most = std::clamp(needsFloat(*def, "physique.most", 0.0f), 0.0f, 1.0f);
    r.meleePerMuscle = needsFloat(*def, "physique.effects.meleePerMuscle", 0.0f);
    r.meleePerFat = needsFloat(*def, "physique.effects.meleePerFat", 0.0f);
    r.carryPerMuscle = needsFloat(*def, "physique.effects.carryPerMuscle", 0.0f);
    r.hungerPerMuscle = needsFloat(*def, "physique.effects.hungerPerMuscle", 0.0f);
    r.hungerPerFat = needsFloat(*def, "physique.effects.hungerPerFat", 0.0f);
    return r;
}

const char* scheduleKindName(ScheduleKind kind) {
    switch (kind) {
        case ScheduleKind::Anything: return "Anything";
        case ScheduleKind::Work: return "Work";
        case ScheduleKind::Joy: return "Joy";
        case ScheduleKind::Sleep: return "Sleep";
    }
    return "?";
}

NeedRules NeedRules::read(const DefDatabase& defs) {
    NeedRules r;
    const Def* def = defs.find("Rules", "NeedRules");
    if (def == nullptr) {
        return r;
    }
    r.present = true;
    r.foodSeekBelow = needsFloat(*def, "food.seekBelow", r.foodSeekBelow);
    r.foodHungryBelow = needsFloat(*def, "food.hungryBelow", r.foodHungryBelow);
    r.foodRavenousBelow = needsFloat(*def, "food.ravenousBelow", r.foodRavenousBelow);
    r.foodFallFactorFed = needsFloat(*def, "food.fallFactor.Fed", r.foodFallFactorFed);
    r.foodFallFactorHungry = needsFloat(*def, "food.fallFactor.Hungry", r.foodFallFactorHungry);
    r.foodFallFactorRavenous = needsFloat(*def, "food.fallFactor.Ravenous", r.foodFallFactorRavenous);
    r.defaultFoodPerDay = needsFloat(*def, "food.defaultFoodPerDay", r.defaultFoodPerDay);
    r.malnutritionPerDay = needsFloat(*def, "food.malnutritionPerDay", r.malnutritionPerDay);
    r.ingestSeconds = def->number("food.ingestSeconds", r.ingestSeconds);
    r.maxNumToIngestAtOnce = std::max(1, static_cast<int>(def->integer("food.maxNumToIngestAtOnce", r.maxNumToIngestAtOnce)));
    r.eatSpotRadius = needsFloat(*def, "food.eatSpotRadius", r.eatSpotRadius);
    static constexpr const char* kNeedsPreferabilities[] = {"DesperateOnly", "DesperateOnlyForHumanlikes", "RawBad", "RawTasty",
                                                            "MealAwful", "MealSimple", "MealFine", "MealLavish"};
    for (const char* name : kNeedsPreferabilities) {
        const std::string key = std::string("food.nutritionFactor.") + name;
        if (def->has(key.c_str())) {
            r.nutritionFactors.emplace_back(name, std::max(0.0f, needsFloat(*def, key.c_str(), 1.0f)));
        }
    }
    r.starvingSpeedFactor = std::clamp(needsFloat(*def, "food.starvingSpeedFactor", r.starvingSpeedFactor), 0.05f, 1.0f);
    r.restFallPerDayRested = needsFloat(*def, "rest.fallPerDay.Rested", r.restFallPerDayRested);
    r.restFallPerDayDrowsy = needsFloat(*def, "rest.fallPerDay.Drowsy", r.restFallPerDayDrowsy);
    r.restFallPerDayTired = needsFloat(*def, "rest.fallPerDay.Tired", r.restFallPerDayTired);
    r.restFallPerDayExhausted = needsFloat(*def, "rest.fallPerDay.Exhausted", r.restFallPerDayExhausted);
    r.restDrowsyBelow = needsFloat(*def, "rest.drowsyBelow", r.restDrowsyBelow);
    r.restTiredBelow = needsFloat(*def, "rest.tiredBelow", r.restTiredBelow);
    r.restExhaustedBelow = needsFloat(*def, "rest.exhaustedBelow", r.restExhaustedBelow);
    r.restGainPerDay = needsFloat(*def, "rest.gainPerDay", r.restGainPerDay);
    r.groundRestEffectiveness = needsFloat(*def, "rest.groundEffectiveness", r.groundRestEffectiveness);
    r.fallAsleepBelow = needsFloat(*def, "rest.fallAsleepBelow", r.fallAsleepBelow);
    r.wakeAt = needsFloat(*def, "rest.wakeAt", r.wakeAt);
    r.wakeOutsideSleepAt = needsFloat(*def, "rest.wakeOutsideSleepAt", r.wakeOutsideSleepAt);
    r.riseSeconds = needsFloat(*def, "rest.riseSeconds", r.riseSeconds);
    r.sleepThroughNight = def->flag("rest.sleepThroughNight", r.sleepThroughNight);
    r.napBelow = needsFloat(*def, "rest.napBelow", r.restDrowsyBelow);
    r.napBelowWork = needsFloat(*def, "rest.napBelowWork", r.restTiredBelow);
    r.exhaustedPerformance = std::clamp(needsFloat(*def, "rest.exhaustedPerformance", r.exhaustedPerformance), 0.05f, 1.0f);
    r.nightFromHour = std::clamp(static_cast<int>(def->integer("rest.nightFromHour", r.nightFromHour)), 0, 23);
    r.nightToHour = std::clamp(static_cast<int>(def->integer("rest.nightToHour", r.nightToHour)), 0, 23);
    r.sleepFromHour = std::clamp(static_cast<int>(def->integer("schedule.sleepFromHour", r.sleepFromHour)), 0, 23);
    r.sleepToHour = std::clamp(static_cast<int>(def->integer("schedule.sleepToHour", r.sleepToHour)), 0, 23);
    if (const Def* joy = defs.find("Rules", "JoyRules"); joy != nullptr && joy->count("joyHours") >= 2) {
        r.joyFromHour = std::clamp(static_cast<int>(joy->numberAt("joyHours", 0, -1)), 0, 23);
        r.joyToHour = std::clamp(static_cast<int>(joy->numberAt("joyHours", 1, -1)), 0, 23);
    }
    return r;
}

float NeedRules::nutritionFactor(const std::string& preferability) const {
    for (const auto& [name, factor] : nutritionFactors) {
        if (name == preferability) {
            return factor;
        }
    }
    return 1.0f;
}

bool isStarving(const entt::registry& reg, Entity pawn) {
    const Needs* needs = reg.valid(pawn) ? reg.try_get<Needs>(pawn) : nullptr;
    return needs != nullptr && needs->food <= 0.0f;
}

Schedule NeedRules::standardSchedule() const {
    Schedule schedule;
    for (int hour = 0; hour < 24; ++hour) {
        const bool sleeps = sleepFromHour <= sleepToHour ? (hour >= sleepFromHour && hour <= sleepToHour)
                                                         : (hour >= sleepFromHour || hour <= sleepToHour);
        const bool joys = joyFromHour >= 0 && (joyFromHour <= joyToHour ? (hour >= joyFromHour && hour <= joyToHour)
                                                                        : (hour >= joyFromHour || hour <= joyToHour));
        schedule.hours[static_cast<size_t>(hour)] = sleeps ? ScheduleKind::Sleep : joys ? ScheduleKind::Joy : ScheduleKind::Anything;
    }
    return schedule;
}

FoodBand foodBandOf(const NeedRules& rules, float food) {
    if (food <= 0.0f) return FoodBand::Malnourished;
    if (food < rules.foodRavenousBelow) return FoodBand::Ravenous;
    if (food < rules.foodHungryBelow) return FoodBand::Hungry;
    return FoodBand::Fed;
}

RestBand restBandOf(const NeedRules& rules, float rest) {
    if (rest < rules.restExhaustedBelow) return RestBand::Exhausted;
    if (rest < rules.restTiredBelow) return RestBand::Tired;
    if (rest < rules.restDrowsyBelow) return RestBand::Drowsy;
    return RestBand::Rested;
}

NeedsSystem::NeedsSystem(Things& things, HealthSystem& health, const DefDatabase& defs)
    : things_(things), health_(health), defs_(defs), rules_(NeedRules::read(defs)), physique_(PhysiqueRules::read(defs)) {}

float NeedsSystem::restGainPerDay(Entity bed) const {
    float effectiveness = rules_.groundRestEffectiveness;
    const entt::registry& reg = things_.registry();
    if (bed != kNoEntity && reg.valid(bed) && reg.all_of<Thing>(bed)) {
        effectiveness = static_cast<float>(defs_.get(reg.get<Thing>(bed).def).number("stats.bedRestEffectiveness", 1.0));
    }
    return rules_.restGainPerDay * effectiveness;
}

float NeedsSystem::performanceFactor(Entity pawn) const {
    if (!rules_.present || rules_.exhaustedPerformance >= 1.0f) {
        return 1.0f;
    }
    const entt::registry& reg = things_.registry();
    const Needs* needs = reg.valid(pawn) ? reg.try_get<Needs>(pawn) : nullptr;
    if (needs == nullptr || mindIsPlayersOwn(reg, pawn)) {
        return 1.0f;
    }
    return restBandOf(rules_, needs->rest) == RestBand::Exhausted ? rules_.exhaustedPerformance : 1.0f;
}

void NeedsSystem::step() {
    if (!rules_.present) {
        return;
    }
    entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const Entity pawn : reg.view<Needs>()) {
        pawns.push_back(pawn);
    }
    std::sort(pawns.begin(), pawns.end());
    constexpr float kPerSecond = 1.0f / static_cast<float>(kSecondsPerDay);
    for (const Entity pawn : pawns) {
        if (health_.tracks(pawn) && reg.get<Health>(pawn).dead) {
            continue;
        }
        if (paused_ && paused_(pawn)) {
            continue;
        }
        Needs& needs = reg.get<Needs>(pawn);

        // Food falls slower the hungrier the pawn is (RimWorld's hunger bands).
        float perDay = rules_.defaultFoodPerDay;
        if (const Thing* thing = reg.try_get<Thing>(pawn)) {
            perDay = static_cast<float>(defs_.get(thing->def).number("race.foodPerDay", perDay));
        }
        if (const PawnGenes* genes = reg.try_get<PawnGenes>(pawn)) {
            perDay *= genes->effects.foodRate;
        }
        perDay *= health_.foodRateFactor(pawn);  // gut worms
        perDay *= needsTraitStat(defs_, reg, pawn, "hungerRateMultiplier", 1.0f);
        perDay *= health_.hungerFactor(pawn);
        perDay *= physique_.hunger(&needs);
        if (const Worker* sleeper = reg.try_get<Worker>(pawn);
            bedHunger_ && sleeper != nullptr && jobIsLyingDown(sleeper->job) && sleeper->job.thing != kNoEntity) {
            perDay *= bedHunger_(sleeper->job.thing);
        }
        switch (foodBandOf(rules_, needs.food)) {
            case FoodBand::Fed: perDay *= rules_.foodFallFactorFed; break;
            case FoodBand::Hungry: perDay *= rules_.foodFallFactorHungry; break;
            case FoodBand::Ravenous: perDay *= rules_.foodFallFactorRavenous; break;
            case FoodBand::Malnourished: perDay = 0.0f; break;
        }
        needs.food = std::max(0.0f, needs.food - perDay * kPerSecond);
        if (needs.food <= 0.0f) {
            needs.malnutrition = std::min(1.0f, needs.malnutrition + rules_.malnutritionPerDay * kPerSecond);
        } else {
            needs.malnutrition = std::max(0.0f, needs.malnutrition - rules_.malnutritionPerDay * kPerSecond);
        }

        // The colony's own people grow with what they eat and do (docs/design/body-builds.md).
        if (physique_.present && reg.all_of<Colonist>(pawn)) {
            const Worker* labour = reg.try_get<Worker>(pawn);
            const bool hard = labour != nullptr && needsHardWork(labour->job.type);
            const FoodBand band = foodBandOf(rules_, needs.food);
            const bool starving = band == FoodBand::Ravenous || band == FoodBand::Malnourished;
            const float fatTo = (starving ? physique_.fatStarving : band == FoodBand::Hungry ? physique_.fatHungry : physique_.fatFed) +
                                (hard ? physique_.fatHardWork : 0.0f);
            const float muscleTo = starving ? physique_.muscleStarving : hard ? physique_.muscleHardWork : physique_.muscleRest;
            needs.fat = std::clamp(needs.fat + (fatTo - needs.fat) * physique_.fatPerDay * kPerSecond, -physique_.most, physique_.most);
            needs.muscle = std::clamp(needs.muscle + (muscleTo - needs.muscle) * physique_.musclePerDay * kPerSecond, -physique_.most, physique_.most);
        }

        // Rest rises while lying down and falls otherwise, by band. The protagonist has no rest need. A patient on bed rest and
        // somebody who is down lie there too, and sleep when they are tired (RimWorld): a prisoner healing in bed was at no
        // rest at all for a day (soak, boreal forest 256 seed 51 day 10).
        const Worker* worker = reg.try_get<Worker>(pawn);
        const bool patient = worker != nullptr && worker->job.type == JobType::BedRest && worker->job.step >= 1;
        const bool down = health_.incapacitated(pawn);
        const bool elsewhere = restingElsewhere_ && restingElsewhere_(pawn);
        if (mindIsPlayersOwn(reg, pawn)) {
            needs.rest = 1.0f;
        } else if ((worker != nullptr && jobIsLyingDown(worker->job)) || patient || down || elsewhere) {
            // Quick sleeper: `restRateMultiplier` +0.5 rests half as fast again.
            const float restRate = std::max(0.0f, needsTraitStat(defs_, reg, pawn, "restRateMultiplier", 1.0f));
            const Entity bed = elsewhere ? kNoEntity : down ? (bedUnder_ ? bedUnder_(pawn) : kNoEntity) : worker->job.thing;
            needs.rest = std::min(1.0f, needs.rest + restGainPerDay(bed) * restRate * (bedRest_ && bed != kNoEntity ? bedRest_(bed) : 1.0f) * kPerSecond);
        } else {
            float fall = 0.0f;
            switch (restBandOf(rules_, needs.rest)) {
                case RestBand::Rested: fall = rules_.restFallPerDayRested; break;
                case RestBand::Drowsy: fall = rules_.restFallPerDayDrowsy; break;
                case RestBand::Tired: fall = rules_.restFallPerDayTired; break;
                case RestBand::Exhausted: fall = rules_.restFallPerDayExhausted; break;
            }
            if (restFallFactor_) {
                fall *= restFallFactor_(pawn);
            }
            needs.rest = std::max(0.0f, needs.rest - fall * health_.restFallFactor(pawn) * kPerSecond);  // sleeping sickness and drugs
        }

        if (needs.malnutrition >= 1.0f) {
            health_.kill(pawn, DeathCause::Starvation);
        }
    }
}

}  // namespace colony
