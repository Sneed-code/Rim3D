#include "ColonySim/Animals.h"
#include "ColonySim/Towns.h"

#include "ColonySim/Colonist.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Wildlife.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace colony {

namespace {

constexpr int64_t kAnimalSecondsPerYear = kDaysPerYear * kSecondsPerDay;
constexpr int kAnimalWalkCheck = 5;        // seconds between looks at an animal that is walking
constexpr int kAnimalContentSteps = 150;   // steps (5 s at 1x) of walking without getting a metre on, after which it stays
constexpr int kAnimalSleepCheck = 120;     // and at one that is asleep
constexpr int kAnimalDownedCheck = 10;
constexpr int kAnimalNoticeEvery = 15;     // seconds between looks round for predators and people
constexpr int kAnimalUnrestEvery = 600;    // seconds between looks at where people are about
constexpr int kAnimalTries = 6;            // spots tried for one walk
constexpr int kAnimalWayOut = 6;           // cells round it looked at for a way out of a building it ended up in
constexpr uint16_t kAnimalWayOutSteps = 300;  // and the steps it may walk through its walls (10 s at 1x)
constexpr int64_t kAnimalEntryGrace = 2 * kSecondsPerHour;  // a newcomer stays this long before it may leave

int64_t animalYearsToSeconds(double years) {
    return static_cast<int64_t>(years * static_cast<double>(kAnimalSecondsPerYear));
}

float animalDist2(float ax, float ay, float bx, float by) {
    return (ax - bx) * (ax - bx) + (ay - by) * (ay - by);
}

// Each decision gets a stream of its own from the animal and the second, so the order animals are
// visited in can't change anything (docs/design/animal-life.md).
Rng animalRngFor(uint64_t seed, Entity e, int64_t now) {
    return Rng(splitMix64(seed ^ (static_cast<uint64_t>(entt::to_integral(e)) * 0x9E3779B97F4A7C15ULL) ^
                          (static_cast<uint64_t>(now) << 17)),
               7);
}

bool animalDead(const entt::registry& reg, Entity e) {
    const Health* h = reg.try_get<Health>(e);
    return h != nullptr && h->dead;
}

bool animalAble(const entt::registry& reg, Entity e) {
    const Health* h = reg.try_get<Health>(e);
    return h == nullptr || !h->incapacitated();
}

// The cell `t` steps round the square ring of Chebyshev radius `r` about `centre` (r >= 1; 8r cells).
CellPos animalRingCell(CellPos centre, int r, int t) {
    const int side = 2 * r;
    const int k = t / side;
    const int i = t % side;
    switch (k) {
        case 0: return CellPos{centre.x - r + i, centre.y - r, centre.level};
        case 1: return CellPos{centre.x + r, centre.y - r + i, centre.level};
        case 2: return CellPos{centre.x + r - i, centre.y + r, centre.level};
        default: return CellPos{centre.x - r, centre.y + r - i, centre.level};
    }
}

}  // namespace

Animal makeAnimalFor(const Def& def) {
    Animal a;
    const size_t stages = def.count("race.lifeStages");
    double adultYears = 0.0;
    if (stages > 0) {
        adultYears = def.number(("race.lifeStages." + std::to_string(stages - 1) + ".minAgeYears").c_str(), 0.0);
    }
    a.bornAt = -(animalYearsToSeconds(adultYears) + kSecondsPerDay);
    return a;
}

AnimalSystem::AnimalSystem(Things& things, Map& map, Plants& plants, HealthSystem& health,
                           const DefDatabase& defs, const GameTime& time, uint64_t seed, const std::string& biome)
    : things_(things),
      map_(map),
      plants_(plants),
      health_(health),
      defs_(defs),
      time_(time),
      seed_(seed),
      rng_(splitMix64(seed ^ 0x616E696D616CULL)) {
    if (const Def* r = defs.find("Rules", "AnimalRules")) {
        rules_.idleMin = static_cast<int>(r->number("idleMin", rules_.idleMin));
        rules_.idleMax = static_cast<int>(r->number("idleMax", rules_.idleMax));
        rules_.wanderChance = static_cast<float>(r->number("wanderChance", static_cast<double>(rules_.wanderChance)));
        rules_.wanderMin = static_cast<float>(r->number("wanderMin", static_cast<double>(rules_.wanderMin)));
        rules_.wanderMax = static_cast<float>(r->number("wanderMax", static_cast<double>(rules_.wanderMax)));
        rules_.wanderSpeed = static_cast<float>(r->number("wanderSpeed", static_cast<double>(rules_.wanderSpeed)));
        rules_.herdRadius = static_cast<float>(r->number("herdRadius", static_cast<double>(rules_.herdRadius)));
        rules_.herdPull = static_cast<float>(r->number("herdPull", static_cast<double>(rules_.herdPull)));
        rules_.grazeRadius = static_cast<float>(r->number("grazeRadius", static_cast<double>(rules_.grazeRadius)));
        rules_.hungryBelow = static_cast<float>(r->number("hungryBelow", static_cast<double>(rules_.hungryBelow)));
        rules_.fullAt = static_cast<float>(r->number("fullAt", static_cast<double>(rules_.fullAt)));
        rules_.minPlantGrowth = static_cast<float>(r->number("minPlantGrowth", static_cast<double>(rules_.minPlantGrowth)));
        rules_.eatSeconds = static_cast<int>(r->number("eatSeconds", rules_.eatSeconds));
        rules_.sleepStartHour = static_cast<int>(r->number("sleepStartHour", rules_.sleepStartHour));
        rules_.sleepEndHour = static_cast<int>(r->number("sleepEndHour", rules_.sleepEndHour));
        rules_.nocturnalStartHour = static_cast<int>(r->number("nocturnalStartHour", rules_.nocturnalStartHour));
        rules_.nocturnalEndHour = static_cast<int>(r->number("nocturnalEndHour", rules_.nocturnalEndHour));
        for (size_t i = 0; i < r->count("nocturnal"); ++i) {
            rules_.nocturnal.push_back(r->textAt("nocturnal", i));
        }
        rules_.edgeReach = static_cast<float>(r->number("edgeReach", static_cast<double>(rules_.edgeReach)));
        rules_.leaveChance = static_cast<float>(r->number("leaveChance", static_cast<double>(rules_.leaveChance)));
        rules_.entryChance = static_cast<float>(r->number("entryChance", static_cast<double>(rules_.entryChance)));
        rules_.underTarget = static_cast<float>(r->number("underTarget", static_cast<double>(rules_.underTarget)));
        rules_.overTarget = static_cast<float>(r->number("overTarget", static_cast<double>(rules_.overTarget)));
        rules_.areaPerDensity = static_cast<float>(r->number("areaPerDensity", static_cast<double>(rules_.areaPerDensity)));
        rules_.groupSpread = static_cast<float>(r->number("groupSpread", static_cast<double>(rules_.groupSpread)));
        rules_.startClearRadius = static_cast<float>(r->number("startClearRadius", static_cast<double>(rules_.startClearRadius)));
        rules_.corpseDays = static_cast<int>(r->number("corpseDays", rules_.corpseDays));
        rules_.startAgeMax = static_cast<float>(r->number("startAgeMax", static_cast<double>(rules_.startAgeMax)));
        rules_.scareRadius = static_cast<float>(r->number("scareRadius", static_cast<double>(rules_.scareRadius)));
        rules_.fleeDistance = static_cast<float>(r->number("fleeDistance", static_cast<double>(rules_.fleeDistance)));
        rules_.fleeSteps = static_cast<int>(r->number("fleeSteps", rules_.fleeSteps));
        rules_.herdAlert = static_cast<float>(r->number("herdAlert", static_cast<double>(rules_.herdAlert)));
        rules_.manhunterChanceFlagged = static_cast<float>(r->number("manhunterChanceFlagged", static_cast<double>(rules_.manhunterChanceFlagged)));
        rules_.manhunterChancePredator = static_cast<float>(r->number("manhunterChancePredator", static_cast<double>(rules_.manhunterChancePredator)));
        rules_.manhunterChanceOther = static_cast<float>(r->number("manhunterChanceOther", static_cast<double>(rules_.manhunterChanceOther)));
        rules_.manhunterSteps = static_cast<int>(r->number("manhunterSteps", rules_.manhunterSteps));
        rules_.revengeSteps = static_cast<int>(r->number("revengeSteps", rules_.revengeSteps));
        rules_.manhunterSight = static_cast<float>(r->number("manhunterSight", static_cast<double>(rules_.manhunterSight)));
        rules_.chaseGiveUp = static_cast<float>(r->number("chaseGiveUp", static_cast<double>(rules_.chaseGiveUp)));
        rules_.revengeGiveUp = static_cast<float>(r->number("revengeGiveUp", static_cast<double>(rules_.revengeGiveUp)));
        rules_.huntChaseSteps = static_cast<int>(r->number("huntChaseSteps", rules_.huntChaseSteps));
        rules_.preyFleeSpeed = static_cast<float>(r->number("preyFleeSpeed", static_cast<double>(rules_.preyFleeSpeed)));
        rules_.huntCooldown = static_cast<int>(r->number("huntCooldown", rules_.huntCooldown));
        rules_.huntLook = static_cast<int>(r->number("huntLook", rules_.huntLook));
        rules_.predatorHungryBelow = static_cast<float>(r->number("predatorHungryBelow", static_cast<double>(rules_.predatorHungryBelow)));
        rules_.huntRadius = static_cast<float>(r->number("huntRadius", static_cast<double>(rules_.huntRadius)));
        rules_.preyMaxRatio = static_cast<float>(r->number("preyMaxRatio", static_cast<double>(rules_.preyMaxRatio)));
        rules_.loneRadius = static_cast<float>(r->number("loneRadius", static_cast<double>(rules_.loneRadius)));
        rules_.gorgeSteps = static_cast<int>(r->number("gorgeSteps", rules_.gorgeSteps));
        rules_.seizedSteps = static_cast<int>(r->number("seizedSteps", rules_.seizedSteps));
        rules_.meatNutrition = static_cast<float>(r->number("meatNutrition", static_cast<double>(rules_.meatNutrition)));
        const auto share = [r](const char* name, float& value) { value = static_cast<float>(r->number(name, static_cast<double>(value))); };
        const auto whole = [r](const char* name, int& value) { value = static_cast<int>(r->number(name, value)); };
        share("strollPace", rules_.strollPace);
        share("trotBeyond", rules_.trotBeyond);
        share("starvingBelow", rules_.starvingBelow);
        share("youngShare", rules_.youngShare);
        share("restChance", rules_.restChance);
        share("noticePredator", rules_.noticePredator);
        share("noticeStalker", rules_.noticeStalker);
        share("noticeChase", rules_.noticeChase);
        share("noticePerson", rules_.noticePerson);
        share("noticeAsleep", rules_.noticeAsleep);
        share("bolderAt", rules_.bolderAt);
        share("shyDistance", rules_.shyDistance);
        share("shySpeed", rules_.shySpeed);
        share("hearShot", rules_.hearShot);
        share("blastScare", rules_.blastScare);
        share("quietScare", rules_.quietScare);
        share("fireRadius", rules_.fireRadius);
        share("pounceRange", rules_.pounceRange);
        share("roarBeyond", rules_.roarBeyond);
        share("stalkSpeed", rules_.stalkSpeed);
        share("packRange", rules_.packRange);
        share("packPrey", rules_.packPrey);
        share("trekPace", rules_.trekPace);
        share("trekLeg", rules_.trekLeg);
        share("bornOnMap", rules_.bornOnMap);
        share("unrestShy", rules_.unrestShy);
        share("unrestTame", rules_.unrestTame);
        share("pastureRadius", rules_.pastureRadius);
        share("waterRadius", rules_.waterRadius);
        share("cropRadius", rules_.cropRadius);
        share("cropChance", rules_.cropChance);
        share("carrionRadius", rules_.carrionRadius);
        share("carrionBelow", rules_.carrionBelow);
        share("trailRadius", rules_.trailRadius);
        whole("trekSteps", rules_.trekSteps);
        whole("cropGraceDays", rules_.cropGraceDays);
        whole("cropsPerDay", rules_.cropsPerDay);
        whole("carrionDays", rules_.carrionDays);
        share("bodyLength", rules_.bodyLength);
        share("bodySide", rules_.bodySide);
        share("bodyLeast", rules_.bodyLeast);
        share("turnSlowKg", rules_.turnSlowKg);
        share("turnDegrees", rules_.turnDegrees);
        share("turnHurried", rules_.turnHurried);
        share("gatherSeconds", rules_.gatherSeconds);
        share("neverTrotKg", rules_.neverTrotKg);
        share("calmFroude", rules_.calmFroude);
        share("tripFroude", rules_.tripFroude);
        whole("nuzzleRange", rules_.nuzzleRange);
        whole("nuzzleWalkSeconds", rules_.nuzzleWalkSeconds);
        whole("pettedSeconds", rules_.pettedSeconds);
        whole("drinkEvery", rules_.drinkEvery);
        whole("drinkSeconds", rules_.drinkSeconds);
        whole("drinkRadius", rules_.drinkRadius);
        whole("drinkRetry", rules_.drinkRetry);
        whole("restMin", rules_.restMin);
        whole("restMax", rules_.restMax);
        whole("restStartHour", rules_.restStartHour);
        whole("restEndHour", rules_.restEndHour);
        whole("duskNightStart", rules_.duskNightStart);
        whole("duskNightEnd", rules_.duskNightEnd);
        whole("duskDayStart", rules_.duskDayStart);
        whole("duskDayEnd", rules_.duskDayEnd);
        whole("alertSeconds", rules_.alertSeconds);
        whole("alertCooldown", rules_.alertCooldown);
        whole("stalkSteps", rules_.stalkSteps);
        whole("sprintSteps", rules_.sprintSteps);
    }
    rules_.idleMin = std::max(1, rules_.idleMin);
    rules_.idleMax = std::max(rules_.idleMin, rules_.idleMax);
    rules_.restMin = std::max(1, rules_.restMin);
    rules_.restMax = std::max(rules_.restMin, rules_.restMax);
    rules_.drinkEvery = std::max(1, rules_.drinkEvery);
    rules_.drinkRadius = std::clamp(rules_.drinkRadius, 1, 100);

    // What animals eat: any plant that is not a tree, has nutrition, and isn't picked by hand (berry
    // bushes and crops are the colony's).
    nutrition_.assign(defs.size(), 0.0f);
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (def.text("category") == "Plant" && !def.flag("plant.isTree") && !def.has("plant.harvestedThingDef")) {
            nutrition_[id.value] = static_cast<float>(def.number("stats.nutrition", 0.0));
        }
    }
    // Crops people or cattle could eat are food for a wild animal in a field; cotton and herbs are not.
    cropMeal_.assign(defs.size(), 0.0f);
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (def.text("category") == "Plant" && !def.flag("plant.isTree") && def.has("plant.harvestedThingDef")) {
            const Def* gives = defs.find("Things", def.text("plant.harvestedThingDef"));
            if (gives != nullptr && gives->number("stats.nutrition", 0.0) > 0.0) {
                cropMeal_[id.value] = 0.5f;
            }
        }
    }

    noise_.assign(defs.size(), 0.0f);
    for (const DefId id : defs.idsOfKind("Things")) {
        noise_[id.value] = static_cast<float>(defs.get(id).number("noiseRadius", 0.0));
    }

    const Def* biomeDef = defs.find("Biomes", biome);
    hasBiome_ = biomeDef != nullptr;
    density_ = hasBiome_ ? static_cast<float>(biomeDef->number("animalDensity", 0.0)) : 0.0f;
    kindOfDef_.assign(defs.size(), -1);
    const double pace = std::max(0.01, defs.tuning(kPaceLifeTuning));
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (def.text("category") != "Pawn" || def.text("race.intelligence") != "Animal") {
            continue;
        }
        Kind k;
        k.def = id;
        k.topSpeed = static_cast<float>(def.number("stats.moveSpeed", 0.1));
        k.bodySize = static_cast<float>(def.number("race.baseBodySize", 1.0));
        k.foodPerDay = static_cast<float>(def.number("race.foodPerDay", 1.6 * static_cast<double>(k.bodySize)));
        const std::string diet = def.text("race.diet");
        k.grazer = diet == "Herbivore" || diet == "Omnivore";
        k.omnivore = diet == "Omnivore";
        k.fisher = def.flag("race.fisher");
        const std::string hours = def.text("race.activity");
        const bool byNight = std::find(rules_.nocturnal.begin(), rules_.nocturnal.end(), def.defName()) != rules_.nocturnal.end();
        k.hours = byNight || hours == "Night" ? AnimalHours::Night : (hours == "Dusk" ? AnimalHours::Dusk : AnimalHours::Day);
        k.wildness = std::clamp(static_cast<float>(def.number("race.wildness", 0.5)), 0.0f, 1.0f);
        k.look = readAnimalLook(def);
        k.domestic = def.flag("race.domestic");
        k.predator = def.flag("race.predator");
        k.tusker = def.flag("race.manhunterOnDamage");
        readBody(def, k);
        k.roarSteps = std::max(0, static_cast<int>(def.number("race.roarSteps", 0.0)));
        k.pounces = def.has("pounce");
        k.nuzzleHours = std::max(0.0, def.number("race.nuzzleMtbHours", 0.0));
        k.tracker = def.flag("race.tracker");
        if (def.has("burrow")) {
            k.burrower = true;
            k.diveSteps = std::max(1, static_cast<int>(def.number("burrow.diveSteps", k.diveSteps)));
            k.emergeSteps = std::max(1, static_cast<int>(def.number("burrow.emergeSteps", k.emergeSteps)));
            k.maxUnderSteps = std::max(1, static_cast<int>(def.number("burrow.maxUnderSteps", k.maxUnderSteps)));
            k.burrowCooldown = std::max(0, static_cast<int>(def.number("burrow.cooldownSteps", k.burrowCooldown)));
            k.underSpeed = std::max(0.01f, static_cast<float>(def.number("burrow.underSpeed", k.underSpeed)));
            k.burrowMinDistance = static_cast<float>(def.number("burrow.minDistance", k.burrowMinDistance));
            k.emergeDistance = std::max(0.3f, static_cast<float>(def.number("burrow.emergeDistance", k.emergeDistance)));
            k.burstRadius = static_cast<float>(def.number("burrow.burstRadius", k.burstRadius));
            k.burstDamage = static_cast<float>(def.number("burrow.burstDamage", 0.0));
            k.burstType = defs.idOf("DamageTypes", def.text("burrow.burstDamageDef", "Blunt"));
        }
        if (def.has("race.herd")) {
            k.herdMin = std::max(1, static_cast<int>(def.number("race.herd.minSize", 1.0)));
            k.herdMax = std::max(k.herdMin, static_cast<int>(def.number("race.herd.maxSize", static_cast<double>(k.herdMin))));
        }
        // The life pace (Clock.h) makes animals grow up and age that many times faster.
        k.lifeExpectancyDays = def.number("race.lifeExpectancy", 10.0) * static_cast<double>(kDaysPerYear) / pace;
        const size_t stages = def.count("race.lifeStages");
        for (size_t i = 0; i < stages; ++i) {
            const std::string at = "race.lifeStages." + std::to_string(i) + ".";
            Stage s;
            s.minAgeSeconds = animalYearsToSeconds(def.number((at + "minAgeYears").c_str(), 0.0) / pace);
            s.bodySizeFactor = static_cast<float>(def.number((at + "bodySizeFactor").c_str(), 1.0));
            s.healthFactor = std::max(0.05f, static_cast<float>(def.number((at + "healthScaleFactor").c_str(), 1.0)));
            s.foodFactor = static_cast<float>(def.number((at + "foodFactor").c_str(), 1.0));
            k.stages.push_back(s);
        }
        if (k.stages.empty()) {
            k.stages.push_back(Stage{});
        }
        k.adultAgeSeconds = k.stages.back().minAgeSeconds;
        if (hasBiome_ && !k.domestic) {
            // The biome's own list (RimWorld's numbers) decides; an animal's `race.wildBiomes` (ours) is
            // used only for a biome that has no list.
            if (biomeDef->count("animals") > 0) {
                k.commonality = biomeDef->number(("animals." + def.defName()).c_str(), 0.0);
            } else {
                k.commonality = def.number(("race.wildBiomes." + biome).c_str(), 0.0);
            }
        }
        totalCommonality_ += k.commonality;
        kindOfDef_[id.value] = static_cast<int>(kinds_.size());
        kinds_.push_back(std::move(k));
    }
}

AnimalSystem::~AnimalSystem() = default;

// ---- Questions ------------------------------------------------------------------------------

const AnimalSystem::Kind* AnimalSystem::kindOf(Entity animal) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(animal) || !reg.all_of<Animal, Thing>(animal)) {
        return nullptr;
    }
    const uint32_t def = reg.get<Thing>(animal).def.value;
    if (def >= kindOfDef_.size() || kindOfDef_[def] < 0) {
        return nullptr;
    }
    return &kinds_[static_cast<size_t>(kindOfDef_[def])];
}

int AnimalSystem::stageAt(const Kind& kind, int64_t ageSeconds) const {
    for (size_t i = kind.stages.size(); i-- > 0;) {
        if (ageSeconds >= kind.stages[i].minAgeSeconds) {
            return static_cast<int>(i);
        }
    }
    return 0;
}

float AnimalSystem::capacity(const Kind& kind, int64_t ageSeconds) const {
    return kind.bodySize * kind.stages[static_cast<size_t>(stageAt(kind, ageSeconds))].bodySizeFactor;
}

float AnimalSystem::foodFallPerSecond(const Kind& kind, int64_t ageSeconds) const {
    return kind.foodPerDay * kind.stages[static_cast<size_t>(stageAt(kind, ageSeconds))].foodFactor /
           static_cast<float>(kSecondsPerDay);
}

int AnimalSystem::lifeStage(Entity animal) const {
    const Kind* kind = kindOf(animal);
    return kind != nullptr ? stageAt(*kind, time_.seconds - things_.registry().get<Animal>(animal).bornAt) : -1;
}

bool AnimalSystem::isAdult(Entity animal) const {
    const Kind* kind = kindOf(animal);
    return kind != nullptr &&
           stageAt(*kind, time_.seconds - things_.registry().get<Animal>(animal).bornAt) == static_cast<int>(kind->stages.size()) - 1;
}

float AnimalSystem::bodySize(Entity animal) const {
    const Kind* kind = kindOf(animal);
    return kind != nullptr ? capacity(*kind, time_.seconds - things_.registry().get<Animal>(animal).bornAt) : 0.0f;
}

float AnimalSystem::foodShare(Entity animal) const {
    const Kind* kind = kindOf(animal);
    if (kind == nullptr) {
        return -1.0f;
    }
    const Animal& a = things_.registry().get<Animal>(animal);
    const int64_t age = time_.seconds - a.bornAt;
    const float cap = capacity(*kind, age);
    if (!a.started || cap <= 0.0f || !(kind->grazer || !a.wild || kind->predator)) {
        return 1.0f;
    }
    const float now = a.food - foodFallPerSecond(*kind, age) * static_cast<float>(time_.seconds - a.foodAt);
    return std::clamp(now / cap, 0.0f, 1.0f);
}

bool AnimalSystem::asleep(Entity animal) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(animal) && reg.all_of<Animal>(animal) && reg.get<Animal>(animal).mode == AnimalMode::Sleep;
}

Entity AnimalSystem::leaderOf(Entity animal) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(animal) || !reg.all_of<Animal>(animal)) {
        return kNoEntity;
    }
    const uint32_t herd = reg.get<Animal>(animal).herd;
    if (herd == 0) {
        return animal;
    }
    Entity best = kNoEntity;
    for (const auto [e, a] : reg.view<const Animal>().each()) {
        if (a.herd == herd && animalAble(reg, e) && (best == kNoEntity || e < best)) {
            best = e;
        }
    }
    return best != kNoEntity ? best : animal;
}

size_t AnimalSystem::livingCount() const {
    size_t n = 0;
    const entt::registry& reg = things_.registry();
    for (const Entity e : reg.view<const Animal>()) {
        n += animalDead(reg, e) ? 0 : 1;
    }
    return n;
}

size_t AnimalSystem::wildCount() const {
    size_t n = 0;
    const entt::registry& reg = things_.registry();
    for (const auto [e, a] : reg.view<const Animal>().each()) {
        n += a.wild && !reg.all_of<TownOwned>(e) && !animalDead(reg, e) ? 1 : 0;
    }
    return n;
}

float AnimalSystem::wildWeight() const {
    float w = 0.0f;
    const entt::registry& reg = things_.registry();
    for (const auto [e, a] : reg.view<const Animal>().each()) {
        if (!a.wild || reg.all_of<TownOwned>(e) || animalDead(reg, e)) {
            continue;
        }
        const Kind* kind = kindOf(e);
        if (kind != nullptr) {
            w += capacity(*kind, time_.seconds - a.bornAt);
        }
    }
    return w;
}

float AnimalSystem::targetWeight() const {
    const float area = static_cast<float>(map_.width()) * static_cast<float>(map_.height());
    return density_ * (area / rules_.areaPerDensity) * static_cast<float>(saved_.percent) / 100.0f;
}

// ---- Saving ---------------------------------------------------------------------------------

AnimalSaved AnimalSystem::saved() const {
    AnimalSaved s = saved_;
    s.rngState = rng_.state();
    s.rngIncrement = rng_.increment();
    return s;
}

void AnimalSystem::restore(const AnimalSaved& state) {
    saved_ = state;
    const size_t squares = static_cast<size_t>((map_.width() + 15) / 16) * static_cast<size_t>((map_.height() + 15) / 16);
    if (saved_.unrest.size() != squares) {
        saved_.unrest.clear();
    }
    rng_.restore(state.rngState, state.rngIncrement);
}

void AnimalSystem::hashState(StateHasher& h) const {
    if (!saved_.populated) {
        return;
    }
    h.add(saved_.percent);
    h.add(rng_.state());
    h.add(rng_.increment());
    h.add(saved_.nextHerd);
    h.add(saved_.over);
    h.add(saved_.stats.arrived);
    h.add(saved_.stats.left);
    h.add(saved_.stats.grazed);
    h.add(saved_.stats.cleared);
    const AnimalStats& s = saved_.stats;
    if (s.manhunters != 0 || s.revenges != 0 || s.hunts != 0 || s.kills != 0 || s.meals != 0 || s.scares != 0) {
        h.add(s.manhunters);
        h.add(s.revenges);
        h.add(s.hunts);
        h.add(s.kills);
        h.add(s.meals);
        h.add(s.scares);
    }
    if (s.drinks != 0 || s.alerts != 0 || s.shied != 0 || s.stalks != 0 || s.packHunts != 0 || s.fireFlights != 0) {
        h.add(s.drinks);
        h.add(s.alerts);
        h.add(s.shied);
        h.add(s.stalks);
        h.add(s.packHunts);
        h.add(s.fireFlights);
    }
    if (s.born != 0 || s.treks != 0 || s.scavenged != 0 || s.crops != 0) {
        h.add(s.born);
        h.add(s.treks);
        h.add(s.scavenged);
        h.add(s.crops);
        h.add(saved_.cropDay);
        h.add(saved_.cropsEaten);
    }
    for (size_t i = 0; i < saved_.unrest.size(); ++i) {
        if (saved_.unrest[i] != 0) {
            h.add(static_cast<uint64_t>(i) << 16 | saved_.unrest[i]);
        }
    }
}

void AnimalSystem::hashThing(Entity e, StateHasher& h) const {
    const Animal* a = things_.registry().try_get<Animal>(e);
    if (a == nullptr) {
        return;
    }
    h.add(a->started);
    h.add(a->wild);
    h.add(a->feeding);
    h.add(static_cast<int>(a->sleepShift));
    h.add(a->herd);
    h.add(a->bornAt);
    h.add(a->diedAt);
    h.add(a->food);
    h.add(a->foodAt);
    h.add(static_cast<int>(a->mode));
    h.add(a->until);
    h.add(a->nextThink);
    h.add(a->staysUntil);
    h.add(a->goal.x);
    h.add(a->goal.y);
    h.add(a->goal.level);
    if (a->temper != AnimalTemper::Calm || a->enemy != kNoEntity || a->temperUntil != 0 || a->huntAfter != 0) {
        h.add(static_cast<int>(a->temper));
        h.add(static_cast<uint64_t>(entt::to_integral(a->enemy)));
        h.add(a->temperUntil);
        h.add(a->huntAfter);
    }
    if (a->burrow != BurrowPhase::None || a->burrowAfter != 0) {
        h.add(static_cast<int>(a->burrow));
        h.add(a->burrowSteps);
        h.add(a->burrowX);
        h.add(a->burrowY);
        h.add(a->burrowAfter);
    }
    if (const InsectTrack* t = things_.registry().try_get<InsectTrack>(e)) {
        h.add(static_cast<int>(t->phase) + 8 * static_cast<int>(t->task));
        h.add(t->goal.x);
        h.add(t->goal.y);
        h.add(entt::to_integral(t->blocker));
        h.add(t->again);
    }
    if (a->drinkAt != 0 || a->alertAfter != 0 || a->fleeLegs != 0) {
        h.add(a->drinkAt);
        h.add(a->alertAfter);
        h.add(a->fleeX);
        h.add(a->fleeY);
        h.add(static_cast<int>(a->fleeLegs));
    }
    if (a->trek != TrekWhy::None || a->raider || a->eaten > 0.0f) {
        h.add(static_cast<int>(a->trek));
        h.add(a->trekTo.x);
        h.add(a->trekTo.y);
        h.add(a->trekUntil);
        h.add(a->raider);
        h.add(a->eaten);
    }
}

// ---- Filling the map ------------------------------------------------------------------------

int AnimalSystem::pickKind(Rng& rng) const {
    double r = static_cast<double>(rng.unit()) * totalCommonality_;
    int last = -1;
    for (size_t i = 0; i < kinds_.size(); ++i) {
        if (kinds_[i].commonality <= 0.0) {
            continue;
        }
        last = static_cast<int>(i);
        if (r < kinds_[i].commonality) {
            return last;
        }
        r -= kinds_[i].commonality;
    }
    return last;
}

bool AnimalSystem::pickGroundCell(Rng& rng, bool clearOfColonists, CellPos& out) const {
    const int margin = 4;
    const int w = map_.width() - 2 * margin;
    const int h = map_.height() - 2 * margin;
    if (w <= 0 || h <= 0) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const float clear2 = rules_.startClearRadius * rules_.startClearRadius;
    for (int tries = 0; tries < 40; ++tries) {
        const CellPos c{margin + static_cast<int>(rng.below(static_cast<uint32_t>(w))),
                        margin + static_cast<int>(rng.below(static_cast<uint32_t>(h))), 0};
        if (!map_.walkable(c)) {
            continue;
        }
        bool near = false;
        if (clearOfColonists) {
            for (const Entity pawn : reg.view<const Colonist>()) {
                const Position* pos = reg.try_get<Position>(pawn);
                near = near || (pos != nullptr && animalDist2(pos->x, pos->y, static_cast<float>(c.x) + 0.5f,
                                                              static_cast<float>(c.y) + 0.5f) < clear2);
            }
        }
        if (!near) {
            out = c;
            return true;
        }
    }
    return false;
}

bool AnimalSystem::pickEdgeCell(Rng& rng, CellPos& out) const {
    const int w = map_.width();
    const int h = map_.height();
    if (wish_ != nullptr && wish_->hasCell) {
        for (int ring = 0; ring <= 20; ++ring) {
            for (int dy = -ring; dy <= ring; ++dy) {
                for (int dx = -ring; dx <= ring; ++dx) {
                    const CellPos c{wish_->cell.x + dx, wish_->cell.y + dy, 0};
                    if (std::max(std::abs(dx), std::abs(dy)) == ring && map_.inBounds(c) && map_.walkable(c)) {
                        out = c;
                        return true;
                    }
                }
            }
        }
        return false;
    }
    // Its sides are bottom, top, left, right; the wish's north, east, south, west.
    static const int kSideOf[4] = {1, 3, 0, 2};
    const int asked = wish_ != nullptr && wish_->edge >= 0 && wish_->edge < 4 ? kSideOf[wish_->edge] : -1;
    for (int tries = 0; tries < (asked >= 0 ? 80 : 20); ++tries) {
        const int side = asked >= 0 ? asked : static_cast<int>(rng.below(4));
        const int along = static_cast<int>(rng.below(static_cast<uint32_t>(side < 2 ? w : h)));
        for (int in = 0; in < 6; ++in) {
            CellPos c{};
            switch (side) {
                case 0: c = CellPos{along, in, 0}; break;
                case 1: c = CellPos{along, h - 1 - in, 0}; break;
                case 2: c = CellPos{in, along, 0}; break;
                default: c = CellPos{w - 1 - in, along, 0}; break;
            }
            if (map_.walkable(c)) {
                out = c;
                return true;
            }
        }
    }
    return false;
}

float AnimalSystem::placeGroup(int kindIndex, CellPos centre, Rng& rng, bool adultsOnly, bool entering, int countOverride,
                               std::vector<Entity>* placed, int64_t stayFor) {
    const Kind& kind = kinds_[static_cast<size_t>(kindIndex)];
    entt::registry& reg = things_.registry();
    const int n = countOverride > 0
                      ? countOverride
                      : kind.herdMin + static_cast<int>(rng.below(static_cast<uint32_t>(kind.herdMax - kind.herdMin + 1)));
    const uint32_t herd = n >= 2 ? saved_.nextHerd++ : 0;
    const int64_t now = time_.seconds;
    const double adultYears = static_cast<double>(kind.adultAgeSeconds) / static_cast<double>(kAnimalSecondsPerYear);
    const double lifeYears = kind.lifeExpectancyDays / static_cast<double>(kDaysPerYear);
    const double oldest = std::max(adultYears + 0.01, lifeYears * static_cast<double>(rules_.startAgeMax));
    std::vector<CellPos> used;
    float weight = 0.0f;
    for (int i = 0; i < n; ++i) {
        for (int tries = 0; tries < 12; ++tries) {
            CellPos c = centre;
            if (i > 0) {
                const int spread = static_cast<int>(std::max(rules_.groupSpread, herdReach(kind, n - 1) - kind.ahead));
                c.x += static_cast<int>(rng.below(static_cast<uint32_t>(2 * spread + 1))) - spread;
                c.y += static_cast<int>(rng.below(static_cast<uint32_t>(2 * spread + 1))) - spread;
            }
            if (!map_.walkable(c) || std::find(used.begin(), used.end(), c) != used.end()) {
                continue;
            }
            // Big ones are put down with room to turn round, as long as there is any.
            const float apart = kind.ahead + kind.side;
            if (kind.ahead > 0.0f && tries < 9 && std::any_of(used.begin(), used.end(), [&](const CellPos& u) {
                    return static_cast<float>((u.x - c.x) * (u.x - c.x) + (u.y - c.y) * (u.y - c.y)) < apart * apart;
                })) {
                continue;
            }
            const Entity e = things_.spawn(kind.def, c);
            if (e == kNoEntity) {
                continue;
            }
            used.push_back(c);
            Animal& a = reg.get<Animal>(e);
            a.herd = herd;
            double ageYears = adultsOnly ? adultYears + static_cast<double>(rng.unit()) * (oldest - adultYears) : 0.0;
            if (adultsOnly && (countOverride == 0 || stayFor < 0) && i >= 2 && rng.unit() < rules_.youngShare) {
                ageYears = static_cast<double>(rng.unit()) * adultYears;  // a herd has its young with it
            }
            a.bornAt = now - animalYearsToSeconds(ageYears);
            a.staysUntil = entering ? now + (stayFor >= 0 ? stayFor : kAnimalEntryGrace) : 0;
            if (placed != nullptr) {
                placed->push_back(e);
            }
            weight += capacity(kind, now - a.bornAt);
            break;
        }
    }
    return weight;
}

std::vector<Entity> AnimalSystem::arrive(const std::string& animalDef, int count, int stayHours, CellPos& entry) {
    std::vector<Entity> placed;
    if (count <= 0 || !hasBiome_) {
        return placed;
    }
    int kind = -1;
    if (animalDef.empty()) {
        // A herd of something that eats plants and doesn't bite, as the biome has it.
        for (int tries = 0; tries < 40 && kind < 0; ++tries) {
            const int k = pickKind(rng_);
            if (k >= 0 && kinds_[static_cast<size_t>(k)].grazer && !kinds_[static_cast<size_t>(k)].predator &&
                !kinds_[static_cast<size_t>(k)].tusker && !kinds_[static_cast<size_t>(k)].domestic) {
                kind = k;
            }
        }
    } else {
        const DefId want = defs_.idOf("Things", animalDef);
        for (size_t i = 0; i < kinds_.size(); ++i) {
            if (kinds_[i].def == want) {
                kind = static_cast<int>(i);
            }
        }
    }
    CellPos edge;
    if (kind < 0 || !pickEdgeCell(rng_, edge)) {
        return placed;
    }
    entry = edge;
    placeGroup(kind, edge, rng_, true, true, count, &placed, static_cast<int64_t>(stayHours) * kSecondsPerHour);
    saved_.stats.arrived += placed.size();
    return placed;
}

void AnimalSystem::populate(int percent) {
    if (saved_.populated || percent <= 0 || !hasBiome_ || totalCommonality_ <= 0.0) {
        return;
    }
    saved_.populated = true;
    saved_.percent = percent;
    const float target = targetWeight();
    float total = 0.0f;
    for (int attempts = 0; total < target && attempts < 5000; ++attempts) {
        const int kind = pickKind(rng_);
        CellPos c;
        if (kind < 0 || !pickGroundCell(rng_, true, c)) {
            continue;
        }
        total += placeGroup(kind, c, rng_, true, false);
    }
}

// ---- Each step ------------------------------------------------------------------------------

void AnimalSystem::rebuildLeaders() {
    leaders_.clear();
    const entt::registry& reg = things_.registry();
    for (const auto [e, a] : reg.view<const Animal>().each()) {
        if (a.herd == 0 || !animalAble(reg, e)) {
            continue;
        }
        const auto it = leaders_.find(a.herd);
        if (it == leaders_.end()) {
            leaders_.emplace(a.herd, e);
        } else if (e < it->second) {
            it->second = e;
        }
    }
}

void AnimalSystem::step() {
    entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    due_.clear();
    bool herds = false;
    // Burrowers in a dive, a tunnel or an emergence: the burrow moves them (off the map under the ground), not their mind.
    for (const auto [e, a] : reg.view<Animal>().each()) {
        if (a.burrow != BurrowPhase::None) {
            due_.push_back(e);
        }
    }
    if (!due_.empty()) {
        std::sort(due_.begin(), due_.end());
        for (const Entity e : due_) {
            if (!reg.valid(e) || !reg.all_of<Animal>(e)) {
                continue;
            }
            Animal& a = reg.get<Animal>(e);
            if (const Kind* kind = kindOf(e)) {
                burrowStep(e, a, *kind, now);
            } else {
                a.burrow = BurrowPhase::None;
            }
        }
        due_.clear();
    }
    for (const auto [e, a, mover] : reg.view<Animal, Mover>().each()) {
        if (a.burrow != BurrowPhase::None || reg.all_of<Mount>(e)) {
            continue;  // (one under a rider goes where the rider goes: riding.md)
        }
        if (fire_ != nullptr && reg.all_of<Burning>(e)) {
            burning_.push_back(e);  // also one that is held for somebody
            continue;
        }
        mover.hold = a.mode == AnimalMode::Sleep || a.mode == AnimalMode::Eat || a.mode == AnimalMode::EatItem ||
                     a.mode == AnimalMode::Fight || a.mode == AnimalMode::Gorge || a.mode == AnimalMode::Seized ||
                     a.mode == AnimalMode::Drink || a.mode == AnimalMode::Alert || a.mode == AnimalMode::Roar ||
                     (a.mode == AnimalMode::Chase && fighters_ != nullptr && fighters_->pouncing(e));
        if (husbandry_ != nullptr) {
            const AnimalCare* care = reg.try_get<AnimalCare>(e);
            mover.hold = mover.hold || (care != nullptr && care->heldUntil > now);
        }
        if (a.nextThink <= now) {
            due_.push_back(e);
            herds = herds || a.herd != 0;
        }
    }
    // One that is alight runs about like anyone else until it is out, instead of grazing on in the flames.
    std::sort(burning_.begin(), burning_.end());
    for (const Entity e : burning_) {
        panic(e);
    }
    burning_.clear();
    if (!due_.empty()) {
        std::sort(due_.begin(), due_.end());
        if (herds) {
            rebuildLeaders();
        }
        for (const Entity e : due_) {
            // One that thought before it may have eaten it up in this very step (a carcass due for its own look at the clock).
            if (reg.valid(e) && reg.all_of<Animal, Mover>(e)) {
                think(e);
            }
        }
    }
    if (now % kAnimalNoticeEvery == 0) {
        notice();
    }
    if (saved_.populated && wildlife_ != nullptr && now % kAnimalUnrestEvery == 0) {
        noteUnrest();
    }
    if (saved_.populated && now > 0 && now % kSecondsPerHour == 0) {
        hourly(now);
    }
}

void AnimalSystem::hold(Entity animal, int64_t until) {
    entt::registry& reg = things_.registry();
    if (husbandry_ == nullptr || !reg.valid(animal) || !reg.all_of<Animal, Mover>(animal)) {
        return;
    }
    AnimalCare* care = husbandry_->careFor(animal);
    if (care == nullptr) {
        return;
    }
    care->heldUntil = std::max(care->heldUntil, until);
    // It stops where it is: a walk, a wait for a path or a sleep ends, and it looks round again once let go.
    Animal& a = reg.get<Animal>(animal);
    if (a.mode == AnimalMode::WaitPath) {
        cancelPath(*care);
    }
    if (a.mode != AnimalMode::Idle) {
        Mover& mover = reg.get<Mover>(animal);
        mover.path.clear();
        mover.next = 0;
        mover.vx = 0.0f;
        mover.vy = 0.0f;
        a.mode = AnimalMode::Idle;
        a.until = time_.seconds;
        a.nextThink = std::min(a.nextThink, care->heldUntil);
    }
}

void AnimalSystem::panic(Entity animal) {
    entt::registry& reg = things_.registry();
    if (!things_.spawned(animal) || health_.incapacitated(animal)) {
        return;
    }
    Animal& a = reg.get<Animal>(animal);
    Mover& mover = reg.get<Mover>(animal);
    mover.hold = false;
    if (a.mode != AnimalMode::Idle) {
        AnimalCare* care = reg.try_get<AnimalCare>(animal);
        if (a.mode == AnimalMode::WaitPath && care != nullptr) {
            cancelPath(*care);
        }
        mover.path.clear();
        mover.next = 0;
        a.mode = AnimalMode::Idle;
        a.until = time_.seconds;
    }
    a.nextThink = time_.seconds;
    fire_->panicStep(animal, time_.steps);
}

void AnimalSystem::wake(Entity animal) {
    entt::registry& reg = things_.registry();
    if (reg.valid(animal) && reg.all_of<Animal>(animal)) {
        Animal& a = reg.get<Animal>(animal);
        if (a.mode == AnimalMode::Sleep) {
            a.mode = AnimalMode::Idle;
            a.nextThink = time_.seconds;
        }
    }
}

void AnimalSystem::hourly(int64_t now) {
    if (wildlife_ != nullptr) {
        rangeHour(now);
        return;
    }
    const float target = targetWeight();
    const float w = wildWeight();
    saved_.over = w > target * rules_.overTarget;
    if (w < target * rules_.underTarget && rng_.unit() < rules_.entryChance) {
        const int kind = pickKind(rng_);
        CellPos c;
        if (kind >= 0 && pickEdgeCell(rng_, c)) {
            const size_t before = livingCount();
            placeGroup(kind, c, rng_, true, true);
            saved_.stats.arrived += livingCount() - before;
        }
    }
    (void)now;
}

bool AnimalSystem::sleepNow(const Kind& kind, const Animal& a, int64_t now) const {
    const int hour = static_cast<int>((now % kSecondsPerDay) / kSecondsPerHour);
    const auto within = [&](int from, int to) {
        const int start = (from + a.sleepShift) % 24;
        const int end = (to + a.sleepShift) % 24;
        return start < end ? (hour >= start && hour < end) : (hour >= start || hour < end);
    };
    switch (kind.hours) {
        case AnimalHours::Night: return within(rules_.nocturnalStartHour, rules_.nocturnalEndHour);
        case AnimalHours::Dusk: return within(rules_.duskNightStart, rules_.duskNightEnd) || within(rules_.duskDayStart, rules_.duskDayEnd);
        default: return within(rules_.sleepStartHour, rules_.sleepEndHour);
    }
}

int64_t AnimalSystem::sleepEnd(const Kind& kind, const Animal& a, int64_t now) const {
    int64_t t = now - now % kSecondsPerHour + kSecondsPerHour;
    for (int hours = 0; hours < 24 && sleepNow(kind, a, t); ++hours) {
        t += kSecondsPerHour;
    }
    return t;
}

void AnimalSystem::begin(Entity e, Animal& a, const Kind& kind) {
    const int64_t now = time_.seconds;
    Rng rng = animalRngFor(seed_, e, now);
    a.started = true;
    a.sleepShift = static_cast<uint8_t>(rng.below(3));
    a.food = capacity(kind, now - a.bornAt) * (0.6f + 0.4f * rng.unit());
    a.foodAt = now;
    a.drinkAt = now + static_cast<int64_t>(rng.below(static_cast<uint32_t>(rules_.drinkEvery)));
    if (Health* body = things_.registry().try_get<Health>(e)) {
        const float share = kind.stages[static_cast<size_t>(stageAt(kind, now - a.bornAt))].healthFactor;
        if (body->stageHp != share) {
            body->stageHp = share;
            a.bodyShare = share;
            body->dirty = true;
        }
    }
    a.nextThink = now + 1 + static_cast<int64_t>(rng.below(static_cast<uint32_t>(rules_.idleMax)));
    things_.registry().emplace_or_replace<Faction>(e, Faction{a.wild ? kWildFaction : kPlayerFaction});
}

// Animals can't open doors or cross fences: true when the straight line crosses one.
bool animalLineCrossesDoor(const Map& map, float x0, float y0, float x1, float y1, int level) {
    const float length = std::hypot(x1 - x0, y1 - y0);
    const int samples = std::max(1, static_cast<int>(std::ceil(length * 4.0f)));
    for (int i = 0; i <= samples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(samples);
        const CellPos c{static_cast<int>(std::floor(x0 + (x1 - x0) * t)), static_cast<int>(std::floor(y0 + (y1 - y0) * t)), level};
        if (map.inBounds(c) && map.blocksAnimals(c) && !(c.x == static_cast<int>(std::floor(x0)) && c.y == static_cast<int>(std::floor(y0)))) {
            return true;
        }
    }
    return false;
}

bool AnimalSystem::walkTo(Entity e, Animal& a, const Kind& kind, float x, float y, AnimalMode mode) {
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    const CellPos cell{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), pos.level};
    if (!map_.walkable(cell)) {
        return false;
    }
    const float cx = static_cast<float>(cell.x) + 0.5f;
    const float cy = static_cast<float>(cell.y) + 0.5f;
    // Standing where another of the big ones stands is no place to go (but a way out of the map or to food is taken).
    if (mode == AnimalMode::Wander && !roomAt(e, kind, cx, cy)) {
        return false;
    }
    // Idly it takes a way broad enough for its flanks, and only now and then squeezes through (thick woods).
    const bool narrow = mode != AnimalMode::Wander || (static_cast<int64_t>(entt::to_integral(e)) + time_.seconds) % 3 == 0;
    if (!wayFits(e, pos.x, pos.y, cx, cy, pos.level, narrow) ||
        animalLineCrossesDoor(map_, pos.x, pos.y, cx, cy, pos.level)) {
        return false;
    }
    Mover& mover = reg.get<Mover>(e);
    mover.metresPerStep = walkPace(kind, a, std::sqrt(animalDist2(pos.x, pos.y, cx, cy)), a.food, capacity(kind, time_.seconds - a.bornAt));
    mover.walkTo(pos.x, pos.y, std::vector<CellPos>{cell});
    a.goal = cell;
    a.mode = mode;
    return true;
}

bool AnimalSystem::walkOutOfSolid(Entity e, Animal& a, const Kind& kind) {
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(e);
    const CellPos here = cellOf(pos);
    if (map_.walkable(here)) {
        return false;
    }
    CellPos out;
    float best = std::numeric_limits<float>::max();
    for (int dy = -kAnimalWayOut; dy <= kAnimalWayOut; ++dy) {
        for (int dx = -kAnimalWayOut; dx <= kAnimalWayOut; ++dx) {
            const CellPos c{here.x + dx, here.y + dy, here.level};
            const float d2 = animalDist2(pos.x, pos.y, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f);
            if (map_.walkable(c) && !map_.isDoor(c) && d2 < best) {
                best = d2;
                out = c;
            }
        }
    }
    if (best == std::numeric_limits<float>::max()) {
        return false;
    }
    Mover& mover = reg.get<Mover>(e);
    mover.metresPerStep = walkPace(kind, a, std::sqrt(best), a.food, capacity(kind, time_.seconds - a.bornAt));
    mover.walkTo(pos.x, pos.y, std::vector<CellPos>{out});
    mover.phaseSteps = kAnimalWayOutSteps;
    a.goal = out;
    a.mode = AnimalMode::Wander;
    return true;
}

bool AnimalSystem::findFood(Entity e, const Kind& kind, Rng& rng, CellPos& out) const {
    (void)kind;
    const bool raider = things_.registry().get<Animal>(e).raider && mayRaidFields();
    const Position& pos = things_.registry().get<Position>(e);
    const CellPos here = cellOf(pos);
    const int reach = static_cast<int>(rules_.grazeRadius);
    for (int r = 0; r <= reach; ++r) {
        const int cells = r == 0 ? 1 : 8 * r;
        const int first = r == 0 ? 0 : static_cast<int>(rng.below(static_cast<uint32_t>(cells)));
        for (int i = 0; i < cells; ++i) {
            const CellPos c = r == 0 ? here : animalRingCell(here, r, (first + i) % cells);
            if (!map_.inBounds(c) || !plants_.has(c)) {
                continue;
            }
            if (mealOf(c, raider) <= 0.0f || plants_.growth(c) < rules_.minPlantGrowth || !map_.walkable(c)) {
                continue;
            }
            if (r > 0 && !straightWalkIsClear(map_, pos.x, pos.y, static_cast<float>(c.x) + 0.5f,
                                              static_cast<float>(c.y) + 0.5f, kPawnRadius, pos.level)) {
                continue;
            }
            out = c;
            return true;
        }
    }
    return false;
}

void AnimalSystem::finishEating(Entity e, Animal& a, const Kind& kind) {
    const int64_t now = time_.seconds;
    const CellPos c = a.goal;
    if (map_.inBounds(c) && plants_.has(c)) {
        const DefId plant = plants_.defAt(c);
        const float nutrition = mealOf(c, a.raider) * plants_.growth(c);
        if (nutrition > 0.0f && cropMeal_[plant.value] > 0.0f) {
            ++saved_.stats.crops;
            if (++saved_.cropsEaten == 1 && events_ != nullptr) {
                Event event;
                event.type = EventType::WildlifeNews;
                event.thing = e;
                event.cell = c;
                event.def = things_.registry().get<Thing>(e).def;
                event.message = "in the crops";
                event.count = 1;
                events_->push_back(std::move(event));
            }
        }
        if (nutrition > 0.0f) {
            a.food = std::min(capacity(kind, now - a.bornAt), a.food + nutrition);
            plants_.remove(c);
            ++saved_.stats.grazed;
            if (events_ != nullptr) {
                Event event;
                event.type = EventType::PlantRemoved;
                event.thing = e;
                event.cell = c;
                event.def = plant;
                event.message = "grazed";
                events_->push_back(std::move(event));
            }
        }
    }
    a.mode = AnimalMode::Idle;
}

bool AnimalSystem::tryLeave(Entity e, Animal& a, const Kind& kind, Rng& rng) {
    (void)rng;
    const Position& pos = things_.registry().get<Position>(e);
    const float w = static_cast<float>(map_.width());
    const float h = static_cast<float>(map_.height());
    const float toLeft = pos.x;
    const float toRight = w - pos.x;
    const float toTop = pos.y;
    const float toBottom = h - pos.y;
    const float nearest = std::min(std::min(toLeft, toRight), std::min(toTop, toBottom));
    if (nearest > rules_.edgeReach) {
        return false;
    }
    float tx = pos.x;
    float ty = pos.y;
    if (nearest == toLeft) {
        tx = 0.5f;
    } else if (nearest == toRight) {
        tx = w - 0.5f;
    } else if (nearest == toTop) {
        ty = 0.5f;
    } else {
        ty = h - 0.5f;
    }
    return walkTo(e, a, kind, tx, ty, AnimalMode::Leave);
}

void AnimalSystem::decide(Entity e, Animal& a, const Kind& kind, Rng& rng, bool strolled) {
    if (walkOutOfSolid(e, a, kind)) {
        a.nextThink = time_.seconds + kAnimalWalkCheck;
        return;
    }
    if (!a.wild && husbandry_ != nullptr) {
        decideTamed(e, a, kind, rng);
        return;
    }
    entt::registry& reg = things_.registry();
    const int64_t now = time_.seconds;
    const Position pos = reg.get<Position>(e);
    const float cap = capacity(kind, now - a.bornAt);

    // Hungry: eat what is close.
    if (kind.grazer) {
        if (a.food < rules_.hungryBelow * cap) {
            a.feeding = true;
        } else if (a.food >= rules_.fullAt * cap) {
            a.feeding = false;
            a.raider = false;
        }
        CellPos plant;
        if (a.feeding && findFood(e, kind, rng, plant)) {
            if (cellOf(pos) == plant) {
                a.goal = plant;
                a.mode = AnimalMode::Eat;
                a.until = now + rules_.eatSeconds;
                a.nextThink = a.until;
                return;
            }
            if (walkTo(e, a, kind, static_cast<float>(plant.x) + 0.5f, static_cast<float>(plant.y) + 0.5f, AnimalMode::GoToFood)) {
                a.nextThink = now + kAnimalWalkCheck;
                return;
            }
        }
    }

    // Meat lying about is easier than a hunt, and fish easier still (wildlife.md).
    if (wildlife_ != nullptr && a.wild) {
        if ((kind.predator || kind.omnivore) && now >= a.huntAfter && a.food < (kind.predator ? rules_.carrionBelow : rules_.hungryBelow) * cap &&
            startCarrion(e, a, kind, now)) {
            return;
        }
        if (kind.fisher && fish_ && a.food < rules_.carrionBelow * cap && now >= a.drinkAt - rules_.drinkEvery / 2 && startDrink(e, a, kind, rng)) {
            return;
        }
    }

    // A hungry predator goes after prey, or a lone colonist (N5).
    if (kind.predator && a.wild && now >= a.huntAfter && a.food < rules_.predatorHungryBelow * cap && startHunt(e, a, kind, rng)) {
        return;
    }
    if (wildlife_ != nullptr && kind.predator && a.wild && a.trek == TrekWhy::None && a.food < rules_.predatorHungryBelow * cap && startTrail(e, a, kind, now)) {
        return;
    }

    // Thirsty: a leader or a loner looks for water and its herd goes with it; one that is parched goes by itself.
    const auto lead = a.herd != 0 ? leaders_.find(a.herd) : leaders_.end();
    const Animal* leader = lead != leaders_.end() && lead->second != e && reg.valid(lead->second) ? reg.try_get<Animal>(lead->second) : nullptr;
    const bool herdDrinks = leader != nullptr && (leader->mode == AnimalMode::GoToWater || leader->mode == AnimalMode::Drink);
    const int64_t patience = leader == nullptr ? 0 : (herdDrinks ? -rules_.drinkEvery / 2 : rules_.drinkEvery / 2);
    const bool kept = reg.all_of<TownOwned>(e);  // a town's own: watered by its people, and it goes nowhere
    if (a.wild && !kept && now >= a.drinkAt + patience && startDrink(e, a, kind, rng)) {
        if (leader == nullptr) {
            callHerd(e, a);
        }
        return;
    }

    // On a long walk (wildlife.md): each of the herd goes on by itself, so none is left behind at the edge.
    if (a.wild && a.trek != TrekWhy::None && trekStep(e, a, kind, rng)) {
        return;
    }
    if (wildlife_ != nullptr && a.wild && leader == nullptr && a.trek == TrekWhy::None && moveOn(e, a, kind, rng, cap)) {
        return;
    }

    // A herd follower keeps near its leader.
    bool followed = false;
    if (a.herd != 0) {
        const auto it = leaders_.find(a.herd);
        if (it != leaders_.end() && it->second != e && reg.valid(it->second) && reg.all_of<Position, Animal>(it->second)) {
            const Position& lp = reg.get<Position>(it->second);
            const Animal& la = reg.get<Animal>(it->second);
            const bool leaderWalking = !reg.get<Mover>(it->second).arrived() &&
                                       (la.mode == AnimalMode::Wander || la.mode == AnimalMode::GoToFood || la.mode == AnimalMode::Leave ||
                                        la.mode == AnimalMode::GoToWater || la.mode == AnimalMode::Trek);
            const float ax = leaderWalking ? static_cast<float>(la.goal.x) + 0.5f : lp.x;
            const float ay = leaderWalking ? static_cast<float>(la.goal.y) + 0.5f : lp.y;
            // Its own place in the herd (the young in the middle), else anywhere near.
            float placeX = 0.0f;
            float placeY = 0.0f;
            const float reach = herdReach(kind, herdPlace(e, kind, a, placeX, placeY));
            const float pull = rules_.herdPull * std::max(1.0f, reach / rules_.herdRadius);
            if (animalDist2(pos.x, pos.y, ax, ay) > reach * reach || animalDist2(pos.x, pos.y, lp.x, lp.y) > pull * pull) {
                followed = walkTo(e, a, kind, ax + placeX, ay + placeY, AnimalMode::Wander);
                for (int tries = 0; tries < kAnimalTries && !followed; ++tries) {
                    const float tx = ax + rng.range(-reach, reach) * 0.8f;
                    const float ty = ay + rng.range(-reach, reach) * 0.8f;
                    followed = walkTo(e, a, kind, tx, ty, AnimalMode::Wander);
                }
                if (followed) {
                    a.nextThink = now + kAnimalWalkCheck;
                    return;
                }
            }
            followed = true;  // close enough: stands about, doesn't lead
        }
    }

    // Wild animals near the map edge may walk off it.
    if (a.wild && !kept && wildlife_ == nullptr && now >= a.staysUntil) {
        const float chance = rules_.leaveChance * (saved_.over ? 4.0f : 1.0f);
        if (rng.unit() < chance && tryLeave(e, a, kind, rng)) {
            a.nextThink = now + kAnimalWalkCheck;
            return;
        }
    }

    // A leader or a loner wanders now and then; a follower only shuffles a little.
    const float reachMax = followed ? 2.0f * rules_.wanderMin : (a.feeding ? 2.0f * rules_.wanderMax : rules_.wanderMax);
    if (!(strolled && a.wild) && rng.unit() < (followed ? rules_.wanderChance * 0.5f : rules_.wanderChance)) {
        for (int tries = 0; tries < kAnimalTries; ++tries) {
            const float dx = rng.range(-reachMax, reachMax);
            const float dy = rng.range(-reachMax, reachMax);
            const float d2 = dx * dx + dy * dy;
            if (d2 < rules_.wanderMin * rules_.wanderMin * (followed ? 0.1f : 1.0f) || d2 > reachMax * reachMax) {
                continue;
            }
            if (wildlife_ != nullptr && a.wild) {
                const int there = unrestAt(pos.x + dx, pos.y + dy);
                if (there > unrestLimit(kind) && there > unrestAt(pos.x, pos.y)) {
                    continue;  // not any nearer to people than it likes
                }
            }
            if (walkTo(e, a, kind, pos.x + dx, pos.y + dy, AnimalMode::Wander)) {
                a.nextThink = now + kAnimalWalkCheck;
                if (!followed && a.herd != 0) {
                    callHerd(e, a);
                }
                return;
            }
        }
    }
    // Fed and at ease: the midday rest, and a predator most of the time it isn't hungry.
    const int hour = static_cast<int>((now % kSecondsPerDay) / kSecondsPerHour);
    const bool midday = kind.hours == AnimalHours::Day && hour >= rules_.restStartHour && hour < rules_.restEndHour;
    if (a.wild && a.temper == AnimalTemper::Calm && !a.feeding && (midday || (kind.predator && a.food > 0.6f * cap)) && rng.unit() < rules_.restChance) {
        a.mode = AnimalMode::Rest;
        a.until = now + rules_.restMin + static_cast<int64_t>(rng.below(static_cast<uint32_t>(rules_.restMax - rules_.restMin + 1)));
        a.nextThink = a.until;
        return;
    }
    a.mode = AnimalMode::Idle;
    a.until = now + rules_.idleMin + static_cast<int64_t>(rng.below(static_cast<uint32_t>(rules_.idleMax - rules_.idleMin + 1)));
    a.nextThink = a.until;
}

void AnimalSystem::think(Entity e) {
    entt::registry& reg = things_.registry();
    const Kind* kindPtr = kindOf(e);
    Animal& a = reg.get<Animal>(e);
    if (kindPtr == nullptr) {
        a.nextThink = time_.seconds + kSecondsPerHour;  // an animal whose def the data no longer has
        return;
    }
    const Kind& kind = *kindPtr;
    const int64_t now = time_.seconds;
    const bool strolled = a.mode == AnimalMode::Wander;
    if (!a.started) {
        begin(e, a, kind);
        return;
    }
    Mover& mover = reg.get<Mover>(e);
    const Health* health = reg.try_get<Health>(e);

    // The dead lie where they fell until they rot away.
    if (health != nullptr && health->dead) {
        const int64_t gone = kSecondsPerDay * (a.eaten > 0.5f ? std::min(rules_.carrionDays, rules_.corpseDays) : rules_.corpseDays);
        if (a.diedAt < 0) {
            if (AnimalCare* dying = husbandry_ != nullptr ? reg.try_get<AnimalCare>(e) : nullptr) {
                cancelPath(*dying);
            }
            dropTrack(e);
            a.diedAt = now;
            a.mode = AnimalMode::Idle;
            a.nextThink = now + gone;
            return;
        }
        if (now - a.diedAt >= gone) {
            ++saved_.stats.cleared;
            things_.destroy(e);
        } else {
            a.nextThink = a.diedAt + gone;
        }
        return;
    }
    if (health != nullptr && health->downed) {
        a.nextThink = now + kAnimalDownedCheck;
        return;
    }

    // Food falls all the time; it is worked out when the animal looks up.
    const int64_t age = now - a.bornAt;
    // Young animals have a share of their adult hit points; a change of stage makes the health work itself out again.
    if (Health* body = reg.try_get<Health>(e)) {
        const float share = kind.stages[static_cast<size_t>(stageAt(kind, age))].healthFactor;
        if (body->stageHp != share) {
            body->stageHp = share;
            a.bodyShare = share;
            body->dirty = true;
        }
    }
    // Wild predators get hungry and hunt (N5); other meat eaters stay fed. A tame one eats what it is given (N3).
    // A town feeds its own.
    a.food = (kind.grazer || !a.wild || kind.predator) && !reg.all_of<TownOwned>(e) ? std::max(0.0f, a.food - foodFallPerSecond(kind, age) * static_cast<float>(now - a.foodAt))
                                    : capacity(kind, age);
    a.foodAt = now;

    // A handler is with it: it stands still. One that works (a trained hauler) is busy with its job.
    AnimalCare* care = husbandry_ != nullptr ? reg.try_get<AnimalCare>(e) : nullptr;
    if (care != nullptr && care->heldUntil > now) {
        if (a.mode == AnimalMode::Sleep) {
            a.mode = AnimalMode::Idle;
        }
        a.nextThink = std::min(care->heldUntil, now + kAnimalWalkCheck);
        return;
    }
    if (const Worker* worker = reg.try_get<Worker>(e); worker != nullptr && worker->job.type != JobType::None && worker->job.type != JobType::Wait) {
        mover.metresPerStep = kind.topSpeed;
        a.nextThink = now + 2;
        return;
    }
    if (thinkFight(e, a, kind, now)) {
        return;
    }
    if (!a.wild && husbandry_ != nullptr) {
        if (AnimalCare* tameCare = husbandry_->careFor(e)) {
            starveCheck(e, a, kind, *tameCare);
            if (health != nullptr && health->dead) {
                return;
            }
        }
    }

    const bool hurt = health != nullptr && !health->injuries.empty();
    // A tame animal sleeps on its animal bed, and a hurt one rests there and heals as in a bed (docs/design/husbandry.md).
    const bool tame = !a.wild && husbandry_ != nullptr;
    const bool inBed = tame && onOwnBed(e);
    if (a.mode != AnimalMode::Sleep || !inBed) {
        if (Health* body = reg.try_get<Health>(e); body != nullptr && body->rest != RestKind::Ground) {
            body->rest = RestKind::Ground;
        }
    }
    if (a.mode == AnimalMode::Sleep) {
        if (now < a.until && (!hurt || inBed)) {
            a.nextThink = std::min(a.until, now + kAnimalSleepCheck);
            return;
        }
        a.mode = AnimalMode::Idle;
    }
    const bool goingRound = a.temper == AnimalTemper::Manhunter && now < a.huntAfter;  // on its way to an enemy (goRound)
    const bool sleepy = sleepNow(kind, a, now) && a.mode != AnimalMode::Eat && a.mode != AnimalMode::Drink &&
                        a.mode != AnimalMode::Alert && !goingRound;
    if ((sleepy && !hurt) || (hurt && tame)) {
        if (tame && !inBed && walkToBed(e, a, kind, now)) {
            return;
        }
        if (!hurt || inBed) {
            mover.path.clear();
            mover.next = 0;
            mover.vx = 0.0f;
            mover.vy = 0.0f;
            a.mode = AnimalMode::Sleep;
            a.until = sleepy ? sleepEnd(kind, a, now) : now + kSecondsPerHour;
            a.nextThink = std::min(a.until, now + kAnimalSleepCheck);
            if (inBed) {
                if (Health* body = reg.try_get<Health>(e)) {
                    body->rest = RestKind::Bed;
                }
            }
            return;
        }
    }
    if (a.mode == AnimalMode::Eat) {
        if (now < a.until) {
            a.nextThink = a.until;
            return;
        }
        finishEating(e, a, kind);
    }
    if (a.mode == AnimalMode::Drink || a.mode == AnimalMode::Alert) {
        if (now < a.until) {
            a.nextThink = a.until;
            return;
        }
        if (a.mode == AnimalMode::Drink) {
            ++saved_.stats.drinks;
            if (kind.fisher && fish_ && a.wild) {
                a.food = std::min(capacity(kind, age), a.food + std::max(0.0f, fish_(cellOf(reg.get<Position>(e)), capacity(kind, age) - a.food)));
            }
            a.drinkAt = now + rules_.drinkEvery * 4 / 5 + static_cast<int64_t>(animalRngFor(seed_, e, a.until).below(static_cast<uint32_t>(rules_.drinkEvery * 2 / 5 + 1)));
        }
        a.mode = AnimalMode::Idle;
    }
    if (a.mode == AnimalMode::EatItem) {
        if (now < a.until) {
            a.nextThink = a.until;
            return;
        }
        finishEatingItem(e, a, kind);
    }
    if (a.mode == AnimalMode::WaitPath) {
        AnimalCare* waiting = husbandry_ != nullptr ? husbandry_->careFor(e) : nullptr;
        if (waiting == nullptr) {
            a.mode = AnimalMode::Idle;
        } else if (!pollPath(e, a, kind, *waiting)) {
            return;
        }
    }
    if (a.mode == AnimalMode::Wander || a.mode == AnimalMode::GoToFood || a.mode == AnimalMode::Leave ||
        a.mode == AnimalMode::GoToItem || a.mode == AnimalMode::GoToWater || a.mode == AnimalMode::Trek) {
        // A large one whose place is taken doesn't push for it: strolling, it is as well off where it stands.
        const bool contentHere = a.mode == AnimalMode::Wander && mover.stuckSteps > kAnimalContentSteps && body(e).side > kPawnRadius;
        if (!mover.arrived() && !mover.gaveUp && !contentHere) {
            a.nextThink = now + kAnimalWalkCheck;
            return;
        }
        const bool gaveUp = mover.gaveUp;
        mover.gaveUp = false;
        mover.path.clear();
        mover.next = 0;
        if (!gaveUp && a.mode == AnimalMode::GoToFood && cellOf(reg.get<Position>(e)) == a.goal && plants_.has(a.goal)) {
            a.mode = AnimalMode::Eat;
            a.until = now + rules_.eatSeconds;
            a.nextThink = a.until;
            return;
        }
        if (!gaveUp && a.mode == AnimalMode::GoToWater && cellOf(reg.get<Position>(e)) == a.goal && bankCell(a.goal)) {
            a.mode = AnimalMode::Drink;
            a.until = now + rules_.drinkSeconds;
            a.nextThink = a.until;
            for (const auto& [ox, oy] : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                const CellPos n{a.goal.x + ox, a.goal.y + oy, 0};
                if (map_.inBounds(n) && (map_.terrain(n) == Terrain::Water || map_.terrain(n) == Terrain::ShallowWater)) {
                    faceToward(e, static_cast<float>(n.x) + 0.5f, static_cast<float>(n.y) + 0.5f);
                    break;
                }
            }
            return;
        }
        if (!gaveUp && a.mode == AnimalMode::GoToItem && cellOf(reg.get<Position>(e)) == a.goal &&
            edibleItemAt(e, a.goal) != kNoEntity) {
            a.mode = AnimalMode::EatItem;
            a.until = now + rules_.eatSeconds;
            a.nextThink = a.until;
            return;
        }
        if (!gaveUp && a.mode == AnimalMode::Leave) {
            const Position& pos = reg.get<Position>(e);
            const float edge = std::min(std::min(pos.x, static_cast<float>(map_.width()) - pos.x),
                                        std::min(pos.y, static_cast<float>(map_.height()) - pos.y));
            if (edge <= 1.5f) {
                ++saved_.stats.left;
                if (wildlife_ != nullptr) {
                    wildlife_->moved(kind.range, -1);  // it lives on out there
                }
                things_.destroy(e);
                return;
            }
        }
        a.mode = AnimalMode::Idle;
    }
    Rng rng = animalRngFor(seed_, e, now);
    decide(e, a, kind, rng, strolled);
    if (a.temper == AnimalTemper::Manhunter) {
        a.nextThink = std::min(a.nextThink, now + kAnimalWalkCheck);  // keeps looking for someone to hunt
    }
}

}  // namespace colony
