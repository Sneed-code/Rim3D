// The town brain: towns plan AI phases T0 to T9 (docs/design/town-ai.md).
#include "ColonySim/Towns.h"

#include "ColonySim/Clock.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Random.h"
#include "TownsInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr const char* kTownSiteKindNames[] = {"Seat",     "Housing",  "Barracks", "Mess",        "Clinic",
                                              "Storage",  "ColdStore", "Workshop", "Lab",        "Refinery",
                                              "Power",    "Barn",     "Hydroponics", "Trade",    "Gate",
                                              "Tower",    "Recreation", "Field",   "Square",     "Yard",     "Shed",
                                              "Landing"};
static_assert(sizeof(kTownSiteKindNames) / sizeof(kTownSiteKindNames[0]) == static_cast<size_t>(TownSiteKind::Count),
              "a name for every site kind");
constexpr const char* kTownRoleNames[] = {"Leader", "Trader", "Guard", "Doctor", "Cook", "Farmer", "Crafter", "Hauler"};
constexpr const char* kTownTaskNames[] = {"None",   "Sow",    "Harvest", "Haul",  "Cook", "Craft",
                                          "Tend",   "Repair", "Build",   "Trade", "Lead"};
constexpr const char* kTownActivityNames[] = {"Idle",    "Sleep",  "Eat",    "Relax",     "Work",
                                              "GuardPost", "Shelter", "Defend", "Firefight", "Dead"};
constexpr const char* kTownSkillNames[] = {"Plants", "Cooking", "Medicine", "Crafting", "Construction", "Shooting", "Social"};

// Hours from `from` (inclusive) to `to` (exclusive) on the 24-hour clock, across midnight when to < from.
bool townInHours(int hour, int from, int to) {
    if (from <= to) {
        return hour >= from && hour < to;
    }
    return hour >= from || hour < to;
}

int townHourOfDay(int64_t hour) { return static_cast<int>(((hour % 24) + 24) % 24); }

float townDistance(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }

bool townSkillFromName(const std::string& name, TownSkill& out) {
    for (size_t i = 0; i < static_cast<size_t>(TownSkill::Count); ++i) {
        if (name == kTownSkillNames[i]) {
            out = static_cast<TownSkill>(i);
            return true;
        }
    }
    return false;
}

std::vector<std::string> townTexts(const Def& def, const std::string& path) {
    std::vector<std::string> out;
    for (size_t i = 0; i < def.count(path.c_str()); ++i) {
        out.push_back(def.textAt(path.c_str(), i));
    }
    return out;
}

// Food eaten first: lavish, fine, simple, awful meals, then raw food.
int townEatRank(const std::string& preferability) {
    if (preferability == "MealLavish") return 6;
    if (preferability == "MealFine") return 5;
    if (preferability == "MealSimple") return 4;
    if (preferability == "MealAwful") return 3;
    if (preferability == "RawTasty") return 2;
    if (preferability == "RawBad") return 1;
    return -1;
}

constexpr double kTownSecondsPerHour = static_cast<double>(kSecondsPerHour);

// How many plantings a running town's fields start in, evenly spread from just sown to ripe.
constexpr int kTownStartPlantings = 8;

bool townIsBuilding(const TownSite& s) {
    return s.kind != TownSiteKind::Field && s.kind != TownSiteKind::Square && s.kind != TownSiteKind::Yard && s.kind != TownSiteKind::Landing;
}

}  // namespace

const char* townSiteKindName(TownSiteKind kind) {
    const size_t i = static_cast<size_t>(kind);
    return i < static_cast<size_t>(TownSiteKind::Count) ? kTownSiteKindNames[i] : "?";
}
const char* townRoleName(TownRole role) {
    const size_t i = static_cast<size_t>(role);
    return i < static_cast<size_t>(TownRole::Count) ? kTownRoleNames[i] : "?";
}
const char* townActivityName(TownActivity activity) {
    const size_t i = static_cast<size_t>(activity);
    return i < sizeof(kTownActivityNames) / sizeof(kTownActivityNames[0]) ? kTownActivityNames[i] : "?";
}
const char* townTaskName(TownTask task) {
    const size_t i = static_cast<size_t>(task);
    return i < sizeof(kTownTaskNames) / sizeof(kTownTaskNames[0]) ? kTownTaskNames[i] : "?";
}
const char* townSkillName(TownSkill skill) {
    const size_t i = static_cast<size_t>(skill);
    return i < static_cast<size_t>(TownSkill::Count) ? kTownSkillNames[i] : "?";
}
bool townSiteKindFromName(const std::string& name, TownSiteKind& out) {
    for (size_t i = 0; i < static_cast<size_t>(TownSiteKind::Count); ++i) {
        if (name == kTownSiteKindNames[i]) {
            out = static_cast<TownSiteKind>(i);
            return true;
        }
    }
    return false;
}
bool townRoleFromName(const std::string& name, TownRole& out) {
    for (size_t i = 0; i < static_cast<size_t>(TownRole::Count); ++i) {
        if (name == kTownRoleNames[i]) {
            out = static_cast<TownRole>(i);
            return true;
        }
    }
    return false;
}
bool townTaskFromName(const std::string& name, TownTask& out) {
    for (size_t i = 0; i < sizeof(kTownTaskNames) / sizeof(kTownTaskNames[0]); ++i) {
        if (name == kTownTaskNames[i]) {
            out = static_cast<TownTask>(i);
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------
// Rules

TownRules TownRules::read(const DefDatabase& defs) {
    TownRules r;
    if (const Def* life = defs.find("Rules", "TownLife")) {
        for (const std::string& style : life->keys("hoursLater")) {
            r.hoursLater[style] = static_cast<int>(life->integer(("hoursLater." + style).c_str(), 0));
        }
    }
    if (const Def* need = defs.find("Rules", "NeedRules")) {
        r.foodPerDay = need->number("food.defaultFoodPerDay", r.foodPerDay);
        r.foodSeekBelow = need->number("food.seekBelow", r.foodSeekBelow);
        r.hungryBelow = need->number("food.hungryBelow", r.hungryBelow);
        r.ravenousBelow = need->number("food.ravenousBelow", r.ravenousBelow);
        r.hungryFallFactor = need->number("food.fallFactor.Hungry", r.hungryFallFactor);
        r.ravenousFallFactor = need->number("food.fallFactor.Ravenous", r.ravenousFallFactor);
        r.malnutritionPerDay = need->number("food.malnutritionPerDay", r.malnutritionPerDay);
        for (const std::string& k : need->keys("food.nutritionFactor")) {
            r.mealFactor[k] = need->number(("food.nutritionFactor." + k).c_str(), 1.0);
        }
        r.restFallPerDay = need->number("rest.fallPerDay.Rested", r.restFallPerDay);
        r.restGainPerDay = need->number("rest.gainPerDay", r.restGainPerDay);
        r.restGroundFactor = need->number("rest.groundEffectiveness", r.restGroundFactor);
        r.exhaustedPerformance = need->number("rest.exhaustedPerformance", r.exhaustedPerformance);
        r.sleepFromHour = static_cast<int>(need->integer("schedule.sleepFromHour", r.sleepFromHour));
        r.sleepToHour = static_cast<int>(need->integer("schedule.sleepToHour", r.sleepToHour));
    }
    if (const Def* joy = defs.find("Rules", "JoyRules")) {
        r.joyFallHigh = joy->number("fallPerHourHigh", r.joyFallHigh);
        r.joyFallMid = joy->number("fallPerHourMid", r.joyFallMid);
        r.joyFallLow = joy->number("fallPerHourLow", r.joyFallLow);
        r.joyFromHour = static_cast<int>(joy->numberAt("joyHours", 0, r.joyFromHour));
        r.joyToHour = static_cast<int>(joy->numberAt("joyHours", 1, r.joyToHour));
    }
    if (const Def* rec = defs.find("Rules", "RecreationRules")) {
        r.joySeekBelow = rec->number("seekBelow", r.joySeekBelow);
        r.joyUntil = rec->number("joyHoursUntil", r.joyUntil);
        r.dayFromHour = static_cast<int>(rec->integer("dayFromHour", r.dayFromHour));
        r.dayToHour = static_cast<int>(rec->integer("dayToHour", r.dayToHour));
    }
    // The town's people relax at the square, the bar and the rec hall: the joy of a game there (chess, horseshoes).
    if (const Def* chess = defs.find("RecreationActivities", "Chess")) {
        r.joyPerHour = chess->number("joyPerHour", r.joyPerHour);
    }
    if (const Def* bill = defs.find("Rules", "BillRules")) {
        r.skillSpeedBase = bill->number("skillSpeedBase", r.skillSpeedBase);
        r.skillSpeedPerLevel = bill->number("skillSpeedPerLevel", r.skillSpeedPerLevel);
    }
    if (const Def* health = defs.find("Rules", "HealthRules")) {
        r.healPerRealSecond = health->number("healPerSecond", r.healPerRealSecond);
        r.healAsleepFactor = health->number("healAsleepFactor", r.healAsleepFactor);
    }
    if (const Def* trade = defs.find("Rules", "TradeRules")) {
        r.townSellsAt = trade->number("colonyBuysAt", r.townSellsAt);
        r.townBuysAt = trade->number("colonySellsAt", r.townBuysAt);
    }
    if (const Def* faction = defs.find("Rules", "FactionRules")) {
        r.hostileAtOrBelow = static_cast<int>(faction->integer("hostileAtOrBelow", r.hostileAtOrBelow));
        r.residentKilledGoodwill =
            static_cast<int>(faction->integer("goodwillChanges.visitorKilled", r.residentKilledGoodwill));
    }

    const Def* town = defs.find("Rules", "TownRules");
    if (town == nullptr) {
        return r;
    }
    r.workShare = std::clamp(town->number("workShare", r.workShare), 0.05, 1.0);
    r.haulKgPerHour = std::max(1.0, town->number("haulKgPerHour", r.haulKgPerHour));
    r.repairPerHour = std::max(0.0, town->number("repairPerHour", r.repairPerHour));
    r.tendSeconds = std::max(1.0, town->number("tendSeconds", r.tendSeconds));
    r.startNeeds = std::clamp(town->number("startNeeds", r.startNeeds), 0.0, 1.0);
    r.startFill = static_cast<float>(std::clamp(town->number("startFill", r.startFill), 0.0, 1.0));
    r.arrivalEveryDays[0] = std::max(0.1, town->numberAt("arrivalEveryDays", 0, r.arrivalEveryDays[0]));
    r.arrivalEveryDays[1] = std::max(r.arrivalEveryDays[0], town->numberAt("arrivalEveryDays", 1, r.arrivalEveryDays[1]));
    r.alarmClearHours = std::max(0.0, town->number("alarmClearHours", r.alarmClearHours));
    r.guardShiftStartHour = static_cast<int>(town->integer("guardShiftStartHour", r.guardShiftStartHour)) % 24;
    r.guardShiftHours = std::clamp(static_cast<int>(town->integer("guardShiftHours", r.guardShiftHours)), 1, 24);
    r.firefighters = std::max(0, static_cast<int>(town->integer("firefighters", r.firefighters)));
    r.growAfterFullDays = std::max(0.0, town->number("growAfterFullDays", r.growAfterFullDays));
    r.growPreset = town->text("growPreset", r.growPreset);
    r.startSkill[0] = static_cast<int>(town->numberAt("startSkill", 0, r.startSkill[0]));
    r.startSkill[1] = std::max(r.startSkill[0], static_cast<int>(town->numberAt("startSkill", 1, r.startSkill[1])));
    for (size_t i = 0; i < town->count("bells"); ++i) {
        r.bells.push_back(static_cast<int>(town->numberAt("bells", i, 0)) % 24);
    }
    for (const std::string& k : town->keys("crops")) {
        r.crops[k] = town->text(("crops." + k).c_str());
    }
    r.sitePlantFertility["Hydroponics"] = town->number("hydroponics.fertility", 1.0);
    r.crops["hydroponics"] = town->text("hydroponics.plant", "Plant_Rice");
    for (const std::string& k : town->keys("hydroponics.cells")) {
        r.hydroponicsCells[k] = static_cast<int>(town->integer(("hydroponics.cells." + k).c_str(), 0));
    }
    for (const std::string& name : town->keys("presets")) {
        const std::string at = "presets." + name + ".";
        TownPresetInfo p;
        if (!townSiteKindFromName(town->text((at + "kind").c_str()), p.kind)) {
            continue;
        }
        p.beds = std::max(0, static_cast<int>(town->integer((at + "beds").c_str(), 0)));
        p.guardPosts = std::max(0, static_cast<int>(town->integer((at + "guardPosts").c_str(), 0)));
        p.blueprint = town->text((at + "blueprint").c_str());
        p.buildWork = static_cast<float>(std::max(0.0, town->number((at + "buildWork").c_str(), 0.0)));
        for (const std::string& m : town->keys((at + "buildCost").c_str())) {
            p.buildCost[m] = static_cast<int>(town->integer((at + "buildCost." + m).c_str(), 0));
        }
        r.presets[name] = p;
    }
    // The buildings every people has, by purpose (TownPurposes def, laid out by TownGen.cpp): presets of the name "tp_<id>".
    if (const Def* shared = defs.find("Rules", "TownPurposes")) {
        for (size_t i = 0; i < shared->count("purposes"); ++i) {
            const std::string at = "purposes." + std::to_string(i) + ".";
            const std::string preset = "tp_" + shared->text((at + "id").c_str());
            TownPresetInfo p;
            if (!townSiteKindFromName(shared->text((at + "kind").c_str()), p.kind)) {
                continue;
            }
            p.beds = std::max(0, static_cast<int>(shared->integer((at + "beds").c_str(), 0)));
            p.guardPosts = std::max(0, static_cast<int>(shared->integer((at + "guardPosts").c_str(), 0)));
            p.open = shared->flag((at + "open").c_str());
            p.buildWork = static_cast<float>(std::max(0.0, shared->number((at + "buildWork").c_str(), 9000.0)));
            p.buildCost["WoodLog"] = static_cast<int>(shared->integer((at + "wood").c_str(), 150));
            if (const int steel = static_cast<int>(shared->integer((at + "steel").c_str(), 0)); steel > 0) {
                p.buildCost["Steel"] = steel;
            }
            for (size_t k = 0; k < shared->count((at + "orders").c_str()); ++k) {
                const std::string line = at + "orders." + std::to_string(k) + ".";
                TownOrder o;
                o.thing = shared->text((line + "thing").c_str());
                o.keep = std::max(0, static_cast<int>(shared->integer((line + "keep").c_str(), 0)));
                o.recipe = shared->text((line + "recipe").c_str());
                o.at = p.kind;
                o.preset = preset;
                r.presetOrders[preset].push_back(std::move(o));
            }
            r.presets[preset] = std::move(p);
        }
    }
    for (size_t i = 0; i < town->count("roles"); ++i) {
        const std::string at = "roles." + std::to_string(i) + ".";
        TownRoleShare s;
        if (!townRoleFromName(town->text((at + "role").c_str()), s.role)) {
            continue;
        }
        s.min = std::max(0, static_cast<int>(town->integer((at + "min").c_str(), 0)));
        s.max = std::max(0, static_cast<int>(town->integer((at + "max").c_str(), 0)));
        s.share = static_cast<float>(std::clamp(town->number((at + "share").c_str(), 0.0), 0.0, 1.0));
        townSkillFromName(town->text((at + "skill").c_str()), s.skill);
        for (const std::string& task : townTexts(*town, at + "tasks")) {
            TownTask t;
            if (townTaskFromName(task, t)) {
                s.tasks.push_back(t);
            }
        }
        r.roles.push_back(std::move(s));
    }
    for (const std::string& templ : town->keys("orders")) {
        const std::string base = "orders." + templ;
        std::vector<TownOrder>& list = r.orders[templ];
        for (size_t i = 0; i < town->count(base.c_str()); ++i) {
            const std::string at = base + "." + std::to_string(i) + ".";
            TownOrder o;
            o.thing = town->text((at + "thing").c_str());
            o.keep = std::max(0, static_cast<int>(town->integer((at + "keep").c_str(), 0)));
            o.recipe = town->text((at + "recipe").c_str());
            townSiteKindFromName(town->text((at + "at").c_str(), "Workshop"), o.at);
            if (!o.thing.empty()) {
                list.push_back(std::move(o));
            }
        }
    }
    for (const std::string& templ : town->keys("startStock")) {
        for (const std::string& thing : town->keys(("startStock." + templ).c_str())) {
            r.startStock[templ][thing] =
                std::max(0, static_cast<int>(town->integer(("startStock." + templ + "." + thing).c_str(), 0)));
        }
    }
    for (const std::string& kind : town->keys("roadFloors")) {
        r.roadFloors[kind] = townTexts(*town, "roadFloors." + kind);
    }
    r.squareFloor = town->text("squareFloor", r.squareFloor);
    r.wallStuff = town->text("wallStuff", r.wallStuff);
    r.furnitureStuff = town->text("furnitureStuff", r.furnitureStuff);
    for (const std::string& kind : town->keys("furnish")) {
        r.furnish[kind] = townTexts(*town, "furnish." + kind);
    }
    r.hostileCheckSeconds = std::max(1, static_cast<int>(town->integer("hostileCheckSeconds", r.hostileCheckSeconds)));
    for (const std::string& role : town->keys("roleWork")) {
        r.roleWork[role];  // a role with nothing of its own still takes the work everybody does
        for (const std::string& work : town->keys(("roleWork." + role).c_str())) {
            r.roleWork[role][work] =
                std::clamp(static_cast<int>(town->integer(("roleWork." + role + "." + work).c_str(), 0)), 0, 4);
        }
    }
    for (const std::string& work : town->keys("alwaysWork")) {
        r.alwaysWork[work] = std::clamp(static_cast<int>(town->integer(("alwaysWork." + work).c_str(), 0)), 0, 4);
    }
    for (const std::string& task : town->keys("taskWork")) {
        r.taskWork[task] = town->text(("taskWork." + task).c_str());
    }
    r.worldTownsMin = std::clamp(static_cast<int>(town->integer("world.towns.0", r.worldTownsMin)), 0, 100);
    r.worldTownsMax = std::clamp(static_cast<int>(town->integer("world.towns.1", r.worldTownsMax)), r.worldTownsMin, 100);
    r.worldMinApart = std::clamp(static_cast<int>(town->integer("world.minApartTiles", r.worldMinApart)), 1, 50);
    for (const std::string& tech : town->keys("world.layouts")) {
        r.worldLayouts[tech] = townTexts(*town, "world.layouts." + tech);
    }
    r.worldHilliness = townTexts(*town, "world.hilliness");
    r.debugFaction = town->text("debugFaction", r.debugFaction);
    for (const std::string& kind : townTexts(*town, "rebuildOrder")) {
        TownSiteKind k;
        if (townSiteKindFromName(kind, k)) {
            r.rebuildOrder.push_back(k);
        }
    }
    return r;
}

const TownRoleShare* TownRules::role(TownRole r) const {
    for (const TownRoleShare& s : roles) {
        if (s.role == r) {
            return &s;
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------------------------------------------
// Def caches

const TownItemInfo& TownBrain::Items::get(const std::string& thing) const {
    auto it = cache.find(thing);
    if (it != cache.end()) {
        return it->second;
    }
    TownItemInfo info;
    if (const Def* def = defs != nullptr ? defs->find("Things", thing) : nullptr) {
        info.known = true;
        info.nutrition = def->number("stats.nutrition", 0.0);
        info.marketValue = def->number("stats.marketValue", 0.0);
        info.mass = std::max(0.001, def->number("stats.mass", 1.0));
        info.categories = townTexts(*def, "thingCategories");
        info.preferability = def->text("ingestible.preferability");
        info.eatRank = info.nutrition > 0.0 ? townEatRank(info.preferability) : -1;
    }
    return cache.emplace(thing, std::move(info)).first->second;
}

bool TownBrain::Items::inCategory(const std::string& thing, const std::vector<std::string>& categories) const {
    const TownItemInfo& info = get(thing);
    for (const std::string& c : categories) {
        if (std::find(info.categories.begin(), info.categories.end(), c) != info.categories.end()) {
            return true;
        }
    }
    return false;
}

const TownRecipe& TownBrain::Recipes::get(const std::string& recipe) const {
    auto it = cache.find(recipe);
    if (it != cache.end()) {
        return it->second;
    }
    TownRecipe r;
    if (const Def* def = defs != nullptr ? defs->find("Recipes", recipe) : nullptr) {
        r.known = true;
        r.work = std::max(1.0, def->number("workAmount", 1.0));
        std::string skill = def->text("workSkill");
        if (skill.empty()) {
            const std::vector<std::string> users = townTexts(*def, "recipeUsers");
            const bool stove = std::find(users.begin(), users.end(), "FueledStove") != users.end() ||
                               std::find(users.begin(), users.end(), "ElectricStove") != users.end();
            skill = stove ? "Cooking" : "Crafting";
        }
        townSkillFromName(skill, r.skill);
        for (size_t i = 0; i < def->count("ingredients"); ++i) {
            const std::string at = "ingredients." + std::to_string(i) + ".";
            TownIngredient ing;
            ing.items = townTexts(*def, at + "items");
            ing.categories = townTexts(*def, at + "categories");
            ing.count = static_cast<int>(def->integer((at + "count").c_str(), 0));
            ing.nutrition = def->number((at + "nutrition").c_str(), 0.0);
            r.ingredients.push_back(std::move(ing));
        }
        for (const std::string& p : def->keys("products")) {
            r.products[p] = static_cast<int>(def->integer(("products." + p).c_str(), 1));
        }
    }
    return cache.emplace(recipe, std::move(r)).first->second;
}

const TownPlantInfo& TownBrain::Recipes::plant(const std::string& plantDef) const {
    auto it = plants.find(plantDef);
    if (it != plants.end()) {
        return it->second;
    }
    TownPlantInfo p;
    if (const Def* def = defs != nullptr ? defs->find("Things", plantDef) : nullptr) {
        p.known = def->has("plant.growDays");
        p.growDays = std::max(0.1, def->number("plant.growDays", 1.0));
        p.sowWork = std::max(1.0, def->number("plant.sowWork", 1.0));
        p.harvestWork = std::max(1.0, def->number("plant.harvestWork", 1.0));
        p.yield = static_cast<int>(def->integer("plant.harvestYield", 0));
        p.product = def->text("plant.harvestedThingDef");
    }
    return plants.emplace(plantDef, std::move(p)).first->second;
}

// ---------------------------------------------------------------------------------------------------------------
// Town helpers

int TownSite::sown() const {
    int n = 0;
    for (const TownCrop& c : crops) {
        n += c.cells;
    }
    return n;
}

TownSite* Town::site(uint32_t siteId) {
    for (TownSite& s : sites) {
        if (s.id == siteId) {
            return &s;
        }
    }
    return nullptr;
}
const TownSite* Town::site(uint32_t siteId) const {
    for (const TownSite& s : sites) {
        if (s.id == siteId) {
            return &s;
        }
    }
    return nullptr;
}
TownResident* Town::resident(uint32_t residentId) {
    for (TownResident& r : residents) {
        if (r.id == residentId) {
            return &r;
        }
    }
    return nullptr;
}
int Town::alive() const {
    return static_cast<int>(std::count_if(residents.begin(), residents.end(), [](const TownResident& r) { return r.alive; }));
}
int Town::freeBeds() const {
    int beds = 0;
    for (const TownSite& s : sites) {
        if (!s.destroyed) {
            beds += s.beds;
        }
    }
    return std::max(0, beds - alive());
}
int Town::count(const std::string& thing) const {
    auto it = stock.find(thing);
    return it == stock.end() ? 0 : it->second;
}

// ---------------------------------------------------------------------------------------------------------------
// The brain

TownBrain::TownBrain(std::shared_ptr<const DefDatabase> defs)
    : defs_(std::move(defs)), items_(std::make_unique<Items>()), recipes_(std::make_unique<Recipes>()) {
    if (defs_ != nullptr) {
        rules_ = TownRules::read(*defs_);
        items_->defs = defs_.get();
        recipes_->defs = defs_.get();
    }
}

TownBrain::~TownBrain() = default;

Town* TownBrain::town(uint32_t townId) {
    for (Town& t : towns_) {
        if (t.id == townId) {
            return &t;
        }
    }
    return nullptr;
}
const Town* TownBrain::town(uint32_t townId) const {
    for (const Town& t : towns_) {
        if (t.id == townId) {
            return &t;
        }
    }
    return nullptr;
}

uint32_t TownBrain::nextRandom(Town& t, uint32_t bound) {
    Rng rng(0);
    rng.restore(t.rngState, t.rngInc);
    const uint32_t v = rng.below(bound);
    t.rngState = rng.state();
    t.rngInc = rng.increment();
    return v;
}

void TownBrain::emit(TownEventKind kind, const Town& t, uint32_t resident, uint32_t site, const std::string& thing,
                     int amount) {
    TownEvent e;
    e.kind = kind;
    e.town = t.id;
    e.resident = resident;
    e.site = site;
    e.thing = thing;
    e.amount = amount;
    events_.push_back(std::move(e));
}

std::vector<TownEvent> TownBrain::takeEvents() {
    std::vector<TownEvent> out;
    out.swap(events_);
    return out;
}

TownResident TownBrain::makeResident(Town& t) {
    TownResident r;
    r.id = t.nextResident++;
    const int lo = rules_.startSkill[0];
    const int span = rules_.startSkill[1] - lo + 1;
    for (int& s : r.skills) {
        s = lo + static_cast<int>(nextRandom(t, static_cast<uint32_t>(std::max(1, span))));
    }
    r.food = r.rest = static_cast<float>(rules_.startNeeds);
    r.joy = static_cast<float>(rules_.startNeeds);
    r.role = TownRole::Count;  // assignRoles gives one
    return r;
}

uint32_t TownBrain::addTown(const TownSpec& spec, int64_t nowSeconds) {
    Town t;
    t.id = towns_.empty() ? 1 : towns_.back().id + 1;
    t.name = spec.name;
    t.faction = spec.faction;
    t.templateId = spec.templateId;
    t.hour = nowSeconds / kSecondsPerHour;
    Rng rng(splitMix64(spec.seed ^ (static_cast<uint64_t>(t.id) * 0x9e3779b97f4a7c15ull)), 0x70776e);
    t.rngState = rng.state();
    t.rngInc = rng.increment();
    for (TownSite s : spec.sites) {
        s.id = t.nextSite++;
        auto p = rules_.presets.find(s.preset);
        if (p != rules_.presets.end()) {
            s.kind = p->second.kind;
            s.beds = p->second.beds;
            s.guardPosts = p->second.guardPosts;
        }
        if (s.kind == TownSiteKind::Hydroponics) {
            auto cells = rules_.hydroponicsCells.find(s.preset);
            if (s.cells == 0 && cells != rules_.hydroponicsCells.end()) {
                s.cells = cells->second;
            }
            if (s.plant.empty()) {
                s.plant = rules_.crops["hydroponics"];
            }
            auto f = rules_.sitePlantFertility.find("Hydroponics");
            s.fertility = f != rules_.sitePlantFertility.end() ? f->second : 1.0;
        }
        if (s.kind == TownSiteKind::Tower && s.guardPosts == 0) {
            s.guardPosts = 1;
        }
        // A town has been running before the player finds it: its fields are sown in plantings a few days apart, the
        // oldest ripe.
        if (!s.plant.empty() && s.cells > 0 && s.crops.empty()) {
            const int plantings = kTownStartPlantings;
            for (int i = 0; i < plantings; ++i) {
                const int cells = s.cells / plantings + (i < s.cells % plantings ? 1 : 0);
                if (cells > 0) {
                    s.crops.push_back(TownCrop{cells, static_cast<double>(plantings - 1 - i) / (plantings - 1)});
                }
            }
        }
        t.sites.push_back(std::move(s));
    }
    auto orders = rules_.orders.find(spec.templateId);
    if (orders != rules_.orders.end()) {
        t.orders = orders->second;
    }
    // And what its own workshops make: one order of each, however many of them there are.
    for (const auto& [preset, list] : rules_.presetOrders) {
        if (std::none_of(t.sites.begin(), t.sites.end(), [&](const TownSite& s) { return s.preset == preset; })) continue;
        for (const TownOrder& o : list) {
            if (std::none_of(t.orders.begin(), t.orders.end(), [&](const TownOrder& other) { return other.thing == o.thing; })) t.orders.push_back(o);
        }
    }
    auto stock = rules_.startStock.find(spec.templateId);
    if (stock != rules_.startStock.end()) {
        t.stock = stock->second;
    }
    int beds = 0;
    for (const TownSite& s : t.sites) {
        beds += s.beds;
    }
    // A large town with few people: the houses with the most beds keep fewer of them made up.
    while (spec.people > 0 && std::lround(static_cast<double>(beds) * rules_.startFill) > spec.people) {
        TownSite* most = nullptr;
        for (TownSite& s : t.sites) {
            if (s.beds > 0 && (most == nullptr || s.beds > most->beds)) most = &s;
        }
        if (most == nullptr) break;
        --most->beds;
        --beds;
    }
    const int people = spec.residents >= 0 ? spec.residents
                                           : static_cast<int>(std::lround(static_cast<double>(beds) * rules_.startFill));
    for (int i = 0; i < people; ++i) {
        t.residents.push_back(makeResident(t));
    }
    buildPosts(t);
    assignBeds(t);
    assignRoles(t);
    const double days = rules_.arrivalEveryDays[0];
    t.nextArrivalHour = static_cast<double>(t.hour) + days * 24.0;
    towns_.push_back(std::move(t));
    Town& added = towns_.back();
    planHour(added);
    return added.id;
}

// T0 ownership ------------------------------------------------------------------------------------------------

void TownBrain::claim(uint32_t townId, uint64_t thing) {
    if (town(townId) != nullptr) {
        owned_[thing] = townId;
    }
}
void TownBrain::release(uint64_t thing) { owned_.erase(thing); }
void TownBrain::startle(uint32_t townId, int64_t until) {
    for (Town& t : towns_) {
        if (t.id == townId) {
            t.startledUntil = std::max(t.startledUntil, until);
        }
    }
}
uint32_t TownBrain::ownerOf(uint64_t thing) const {
    auto it = owned_.find(thing);
    return it == owned_.end() ? 0 : it->second;
}

// T4 roles, beds, posts ------------------------------------------------------------------------------------------

void TownBrain::buildPosts(Town& t) {
    t.posts.clear();
    for (const TownSite& s : t.sites) {
        const int priority = s.kind == TownSiteKind::Gate ? 0 : s.kind == TownSiteKind::Tower ? 1 : 2;
        for (int i = 0; i < s.guardPosts; ++i) {
            t.posts.push_back(TownPost{s.id, priority});
        }
    }
    t.posts.push_back(TownPost{0, 3});  // the wall patrol
    std::stable_sort(t.posts.begin(), t.posts.end(),
                     [](const TownPost& a, const TownPost& b) { return a.priority < b.priority; });
}

void TownBrain::assignBeds(Town& t) {
    std::map<uint32_t, int> used;
    for (TownResident& r : t.residents) {
        if (!r.alive) {
            r.bed = 0;
            continue;
        }
        const TownSite* bed = r.bed != 0 ? t.site(r.bed) : nullptr;
        if (bed == nullptr || bed->destroyed || used[r.bed] >= bed->beds) {
            r.bed = 0;
        } else {
            ++used[r.bed];
        }
    }
    // Guards and the leader first take the barracks and the hall; everyone else the houses.
    auto wantsKind = [](const TownResident& r, const TownSite& s) {
        const bool guard = r.role == TownRole::Guard;
        const bool leader = r.role == TownRole::Leader;
        if (s.kind == TownSiteKind::Barracks) return guard ? 0 : 2;
        if (s.kind == TownSiteKind::Seat) return leader || guard ? 0 : 3;
        return guard ? 1 : 0;
    };
    for (TownResident& r : t.residents) {
        if (!r.alive || r.bed != 0) {
            continue;
        }
        const TownSite* best = nullptr;
        int bestRank = 1 << 20;
        for (const TownSite& s : t.sites) {
            if (s.destroyed || s.beds <= used[s.id]) {
                continue;
            }
            const int rank = wantsKind(r, s);
            if (rank < bestRank) {
                best = &s;
                bestRank = rank;
            }
        }
        if (best != nullptr) {
            r.bed = best->id;
            ++used[best->id];
        }
    }
}

void TownBrain::assignRoles(Town& t) {
    std::vector<TownResident*> people;
    for (TownResident& r : t.residents) {
        if (r.alive) {
            people.push_back(&r);
        }
    }
    const int n = static_cast<int>(people.size());
    const size_t roleCount = static_cast<size_t>(TownRole::Count);
    std::array<int, static_cast<size_t>(TownRole::Count)> target{};
    int given = 0;
    for (const TownRoleShare& s : rules_.roles) {
        const int want = std::min(s.min, n - given);
        target[static_cast<size_t>(s.role)] = std::max(0, want);
        given += std::max(0, want);
    }
    const int rest = n - given;
    for (const TownRoleShare& s : rules_.roles) {
        int extra = static_cast<int>(std::floor(static_cast<double>(s.share) * rest));
        int& have = target[static_cast<size_t>(s.role)];
        if (s.max > 0) {
            extra = std::min(extra, std::max(0, s.max - have));
        }
        extra = std::min(extra, n - given);
        have += extra;
        given += extra;
    }
    // Whoever is left over hauls (or, without a hauler role, takes the last role).
    const TownRole spare = rules_.role(TownRole::Hauler) != nullptr ? TownRole::Hauler
                           : rules_.roles.empty()                   ? TownRole::Hauler
                                                                    : rules_.roles.back().role;
    target[static_cast<size_t>(spare)] += n - given;

    // Keep people in their roles where they fit; the least skilled extras lose theirs.
    std::array<int, static_cast<size_t>(TownRole::Count)> have{};
    std::vector<TownResident*> free;
    std::map<uint32_t, TownRole> before;
    for (TownResident* r : people) {
        before[r->id] = r->role;
    }
    auto skillFor = [this](const TownResident& r, TownRole role) {
        const TownRoleShare* s = rules_.role(role);
        return s != nullptr ? r.skill(s->skill) : 0;
    };
    std::vector<TownResident*> sorted = people;
    std::stable_sort(sorted.begin(), sorted.end(), [&](const TownResident* a, const TownResident* b) {
        if (a->role != b->role) return a->role < b->role;
        return skillFor(*a, a->role) > skillFor(*b, b->role);
    });
    for (TownResident* r : sorted) {
        const size_t role = static_cast<size_t>(r->role);
        if (role < roleCount && have[role] < target[role]) {
            ++have[role];
        } else {
            free.push_back(r);
        }
    }
    for (const TownRoleShare& s : rules_.roles) {
        const size_t role = static_cast<size_t>(s.role);
        while (have[role] < target[role] && !free.empty()) {
            auto best = std::max_element(free.begin(), free.end(), [&](const TownResident* a, const TownResident* b) {
                const int sa = a->skill(s.skill);
                const int sb = b->skill(s.skill);
                return sa != sb ? sa < sb : a->id > b->id;
            });
            (*best)->role = s.role;
            free.erase(best);
            ++have[role];
        }
    }
    for (TownResident* r : free) {
        r->role = spare;
    }
    // Guards alternate between the day and night shift, by id.
    int guards = 0;
    for (TownResident* r : people) {
        if (r->role == TownRole::Guard) {
            r->shift = guards++ % 2;
        }
        auto old = before.find(r->id);
        if (old != before.end() && old->second != TownRole::Count && old->second != r->role) {
            emit(TownEventKind::RoleChanged, t, r->id, 0, townRoleName(r->role));
        }
    }
}

// Where a resident is now: the site of their plan, else their bed, else the town's middle.
void TownBrain::here(const Town& t, const TownResident& r, float& x, float& y) const {
    const TownSite* s = t.site(r.now.site != 0 ? r.now.site : r.bed);
    if (s != nullptr) {
        x = s->cx();
        y = s->cy();
        return;
    }
    x = y = 0.0f;
    for (const TownSite& site : t.sites) {
        x = std::max(x, site.cx());
        y = std::max(y, site.cy());
    }
    x *= 0.5f;
    y *= 0.5f;
}

uint32_t TownBrain::nearestSite(const Town& t, float x, float y, TownSiteKind kind, const std::string& preset) const {
    uint32_t best = 0;
    float bestD = 0.0f;
    for (const TownSite& s : t.sites) {
        if (s.kind != kind || s.destroyed || s.burning || (!preset.empty() && s.preset != preset)) {
            continue;
        }
        const float d = townDistance(x, y, s.cx(), s.cy());
        if (best == 0 || d < bestD) {
            best = s.id;
            bestD = d;
        }
    }
    return best;
}

int TownBrain::keepOf(const Town& t, const std::string& thing) const {
    int keep = 0;
    for (const TownOrder& o : t.orders) {
        if (o.thing == thing) {
            keep = std::max(keep, o.keep);
        }
    }
    return keep;
}

double TownBrain::workSpeed(const TownResident& r, TownSkill s) const {
    double speed = std::max(0.05, rules_.skillSpeedBase + rules_.skillSpeedPerLevel * r.skill(s));
    if (r.rest <= 0.0f) {
        speed *= rules_.exhaustedPerformance;
    }
    return speed * std::max(0.1, 1.0 - static_cast<double>(r.injury));
}

// T2 and T3: is there work of this kind for this resident?
bool TownBrain::hasWork(const Town& t, const TownResident& r, TownTask task, TownAssignment& out) const {
    float x = 0.0f, y = 0.0f;
    here(t, r, x, y);
    out = TownAssignment{};
    out.activity = TownActivity::Work;
    out.task = task;
    auto nearestOf = [&](auto pred) {
        uint32_t best = 0;
        float bestD = 0.0f;
        for (const TownSite& s : t.sites) {
            if (s.destroyed || s.burning || !pred(s)) {
                continue;
            }
            const float d = townDistance(x, y, s.cx(), s.cy());
            if (best == 0 || d < bestD) {
                best = s.id;
                bestD = d;
            }
        }
        return best;
    };
    switch (task) {
        case TownTask::Sow:
            out.site = nearestOf([&](const TownSite& s) {
                return !s.plant.empty() && s.sown() < s.cells && recipes_->plant(s.plant).known;
            });
            return out.site != 0;
        case TownTask::Harvest:
            out.site = nearestOf([](const TownSite& s) {
                return std::any_of(s.crops.begin(), s.crops.end(), [](const TownCrop& c) { return c.growth >= 1.0; });
            });
            return out.site != 0;
        case TownTask::Haul:
            out.site = nearestOf([](const TownSite& s) { return !s.loose.empty(); });
            return out.site != 0;
        case TownTask::Cook:
        case TownTask::Craft:
            for (const TownOrder& o : t.orders) {
                const bool kitchen = o.at == TownSiteKind::Mess;
                if (o.recipe.empty() || kitchen != (task == TownTask::Cook) || t.count(o.thing) >= o.keep ||
                    !canCraft(t, o.recipe)) {
                    continue;
                }
                out.site = nearestSite(t, x, y, o.at, o.preset);
                if (out.site != 0) {
                    out.thing = o.recipe;
                    return true;
                }
            }
            return false;
        case TownTask::Tend: {
            const bool someone = std::any_of(t.residents.begin(), t.residents.end(), [](const TownResident& o) {
                return o.alive && o.injury > 0.0f && !o.tended;
            });
            if (!someone) {
                return false;
            }
            out.site = nearestSite(t, x, y, TownSiteKind::Clinic);
            return true;
        }
        case TownTask::Repair:
            out.site = nearestOf([](const TownSite& s) { return townIsBuilding(s) && s.hp < 1.0f; });
            return out.site != 0;
        case TownTask::Build:
            for (TownSiteKind kind : rules_.rebuildOrder) {
                for (const TownSite& s : t.sites) {
                    if (s.kind != kind || !s.destroyed || s.burning) {
                        continue;
                    }
                    bool have = s.materialsIn;
                    if (!have) {
                        have = true;
                        auto p = rules_.presets.find(s.preset);
                        if (p != rules_.presets.end()) {
                            for (const auto& [thing, n] : p->second.buildCost) {
                                have = have && t.count(thing) >= n;
                            }
                        }
                    }
                    if (have) {
                        out.site = s.id;
                        return true;
                    }
                }
            }
            return false;
        case TownTask::Trade:
            out.site = nearestSite(t, x, y, TownSiteKind::Trade);
            return out.site != 0;
        case TownTask::Lead:
            out.site = nearestSite(t, x, y, TownSiteKind::Seat);
            return true;
        case TownTask::None:
            break;
    }
    return false;
}

bool TownBrain::canCraft(const Town& t, const std::string& recipe) const {
    const TownRecipe& r = recipes_->get(recipe);
    if (!r.known) {
        return false;
    }
    for (const TownIngredient& ing : r.ingredients) {
        if (ing.nutrition > 0.0) {
            double have = 0.0;
            for (const auto& [thing, n] : t.stock) {
                if (n > 0 && items_->inCategory(thing, ing.categories)) {
                    have += n * items_->get(thing).nutrition;
                }
            }
            if (have + 1e-9 < ing.nutrition) {
                return false;
            }
            continue;
        }
        int have = 0;
        for (const auto& [thing, n] : t.stock) {
            const bool match = std::find(ing.items.begin(), ing.items.end(), thing) != ing.items.end() ||
                               (!ing.categories.empty() && items_->inCategory(thing, ing.categories));
            if (match) {
                have += n;
            }
        }
        if (have < ing.count) {
            return false;
        }
    }
    return true;
}

bool TownBrain::craftOnce(Town& t, const std::string& recipe) {
    if (!canCraft(t, recipe)) {
        return false;
    }
    const TownRecipe& r = recipes_->get(recipe);
    for (const TownIngredient& ing : r.ingredients) {
        if (ing.nutrition > 0.0) {
            double need = ing.nutrition;
            for (auto& [thing, n] : t.stock) {
                if (need <= 1e-9) break;
                if (n <= 0 || !items_->inCategory(thing, ing.categories)) continue;
                const double each = items_->get(thing).nutrition;
                const int take = std::min(n, static_cast<int>(std::ceil(need / each - 1e-9)));
                n -= take;
                need -= take * each;
            }
            continue;
        }
        int need = ing.count;
        for (auto& [thing, n] : t.stock) {
            if (need <= 0) break;
            const bool match = std::find(ing.items.begin(), ing.items.end(), thing) != ing.items.end() ||
                               (!ing.categories.empty() && items_->inCategory(thing, ing.categories));
            if (!match) continue;
            const int take = std::min(n, need);
            n -= take;
            need -= take;
        }
    }
    for (const auto& [thing, n] : r.products) {
        t.stock[thing] += n;
    }
    for (auto it = t.stock.begin(); it != t.stock.end();) {
        it = it->second <= 0 ? t.stock.erase(it) : std::next(it);
    }
    return true;
}

// T1 and T2..T6: one hour's plan for every resident.
void TownBrain::planHour(Town& t) {
    if (t.ruined) {
        for (TownResident& r : t.residents) {
            r.now = TownAssignment{};
            r.now.activity = r.alive ? TownActivity::Idle : TownActivity::Dead;
        }
        return;
    }
    const int hod = hourOfTown(t);
    const bool alarm = t.alarm == TownAlarm::Alarm;
    const bool dayShift =
        townInHours(hod, rules_.guardShiftStartHour, (rules_.guardShiftStartHour + rules_.guardShiftHours) % 24) ||
        rules_.guardShiftHours >= 24;
    // Guards for the posts: in order of id, on-duty guards fill the posts by priority; on alarm every guard does.
    std::vector<TownResident*> onDuty;
    for (TownResident& r : t.residents) {
        if (r.alive && r.role == TownRole::Guard && (alarm || (r.shift == 0) == dayShift)) {
            onDuty.push_back(&r);
        }
    }
    const bool foodInStock = hasFood(t);
    std::map<uint32_t, int> guardPost;
    {
        std::vector<int> open;
        for (size_t i = 0; i < t.posts.size(); ++i) {
            const TownPost& p = t.posts[i];
            const TownSite* s = p.site != 0 ? t.site(p.site) : nullptr;
            if (p.site == 0 || (s != nullptr && !s->destroyed)) {
                open.push_back(static_cast<int>(i));
            }
        }
        for (size_t i = 0; i < onDuty.size(); ++i) {
            guardPost[onDuty[i]->id] = open.empty() ? -1 : open[std::min(i, open.size() - 1)];
        }
    }

    for (TownResident& r : t.residents) {
        const TownTask oldTask = r.now.task;
        const std::string oldThing = r.now.thing;
        TownAssignment a;
        float x = 0.0f, y = 0.0f;
        here(t, r, x, y);
        if (!r.alive) {
            a.activity = TownActivity::Dead;
        } else if (guardPost.count(r.id) != 0) {
            a.activity = alarm ? TownActivity::Defend : TownActivity::GuardPost;
            a.post = guardPost[r.id];
            a.site = a.post >= 0 ? t.posts[static_cast<size_t>(a.post)].site : 0;
        } else if (alarm) {
            // T6: everyone else goes indoors; the doctor to the clinic.
            a.activity = TownActivity::Shelter;
            if (r.role == TownRole::Doctor) {
                a.site = nearestSite(t, x, y, TownSiteKind::Clinic);
            }
            for (TownSiteKind k : {TownSiteKind::Seat, TownSiteKind::Housing, TownSiteKind::Barracks}) {
                if (a.site != 0) break;
                a.site = nearestSite(t, x, y, k);
            }
            if (a.site == 0) {
                a.site = r.bed;
            }
        } else {
            // T1 timetable. Guards sleep in the 7 hours that start 16 hours after their shift starts.
            int sleepFrom = rules_.sleepFromHour;
            int sleepTo = rules_.sleepToHour;
            if (r.role == TownRole::Guard) {
                const int start = (rules_.guardShiftStartHour + r.shift * rules_.guardShiftHours) % 24;
                const int len = (rules_.sleepToHour - rules_.sleepFromHour + 24) % 24;
                sleepFrom = (start + 16) % 24;
                sleepTo = (sleepFrom + len) % 24;
            }
            const bool sleepTime = townInHours(hod, sleepFrom, sleepTo);
            const bool joyTime = r.role != TownRole::Guard && townInHours(hod, rules_.joyFromHour, rules_.joyToHour + 1);
            if (sleepTime || r.rest <= 0.0f) {
                a.activity = TownActivity::Sleep;
                a.site = r.bed;
            } else if (r.food < rules_.foodSeekBelow && foodInStock) {
                a.activity = TownActivity::Eat;
                a.site = nearestSite(t, x, y, TownSiteKind::Mess);
                if (a.site == 0) a.site = nearestSite(t, x, y, TownSiteKind::Storage);
            } else if (joyTime && r.joy < rules_.joyUntil) {
                a.activity = TownActivity::Relax;
            } else if (r.role == TownRole::Guard) {
                a.activity = r.joy < rules_.joySeekBelow ? TownActivity::Relax : TownActivity::Idle;
            } else {
                // T2: the role's tasks, then anyone's useful work.
                bool found = false;
                if (const TownRoleShare* share = rules_.role(r.role)) {
                    for (TownTask task : share->tasks) {
                        if (hasWork(t, r, task, a)) {
                            found = true;
                            break;
                        }
                    }
                }
                for (TownTask task : {TownTask::Haul, TownTask::Harvest, TownTask::Repair}) {
                    if (found) break;
                    found = hasWork(t, r, task, a);
                }
                if (!found) {
                    a = TownAssignment{};
                    a.activity = r.joy < rules_.joyUntil ? TownActivity::Relax : TownActivity::Idle;
                }
            }
            if (a.activity == TownActivity::Relax) {
                // Not everybody to the same house: one of the town's places to sit, another one each day.
                std::vector<uint32_t> places;
                for (const TownSite& s : t.sites) {
                    if (s.kind == TownSiteKind::Recreation && !s.destroyed && !s.burning) places.push_back(s.id);
                }
                if (!places.empty()) a.site = places[static_cast<size_t>((r.id + static_cast<uint64_t>(t.hour / 24)) % places.size())];
                if (a.site == 0) a.site = nearestSite(t, x, y, TownSiteKind::Square);
            }
        }
        if (a.task != oldTask || a.thing != oldThing) {
            r.progress = 0.0;
        }
        r.now = std::move(a);
    }

    // Fires: the nearest awake residents not at a post leave what they do.
    if (!alarm) {
        for (const TownSite& s : t.sites) {
            if (!s.burning || s.destroyed) {
                continue;
            }
            std::vector<std::pair<float, TownResident*>> near;
            for (TownResident& r : t.residents) {
                const TownActivity act = r.now.activity;
                if (!r.alive || act == TownActivity::GuardPost || act == TownActivity::Firefight) {
                    continue;
                }
                float x = 0.0f, y = 0.0f;
                here(t, r, x, y);
                near.emplace_back(townDistance(x, y, s.cx(), s.cy()), &r);
            }
            std::stable_sort(near.begin(), near.end(),
                             [](const auto& a, const auto& b) { return a.first < b.first; });
            for (size_t i = 0; i < near.size() && static_cast<int>(i) < rules_.firefighters; ++i) {
                TownResident& r = *near[i].second;
                r.now = TownAssignment{};
                r.now.activity = TownActivity::Firefight;
                r.now.site = s.id;
                r.progress = 0.0;
            }
        }
    }
}

bool TownBrain::hasFood(const Town& t) const {
    for (const auto& [thing, n] : t.stock) {
        if (n > 0 && items_->get(thing).eatRank >= 0) {
            return true;
        }
    }
    return false;
}

bool TownBrain::eat(Town& t, TownResident& r) {
    bool ate = false;
    // Best food first: meals before raw food; ties by name so it is the same every run.
    std::vector<std::pair<int, std::string>> foods;
    for (const auto& [thing, n] : t.stock) {
        const TownItemInfo& info = items_->get(thing);
        if (n > 0 && info.eatRank >= 0) {
            foods.emplace_back(info.eatRank, thing);
        }
    }
    std::stable_sort(foods.begin(), foods.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& [rank, thing] : foods) {
        if (r.food >= 0.9f) break;
        const TownItemInfo& info = items_->get(thing);
        auto f = rules_.mealFactor.find(info.preferability);
        const double each = info.nutrition * (f != rules_.mealFactor.end() ? f->second : 1.0);
        int& n = t.stock[thing];
        while (n > 0 && r.food < 0.9f) {
            --n;
            r.food = static_cast<float>(std::min(1.0, r.food + each));
            ate = true;
        }
    }
    for (auto it = t.stock.begin(); it != t.stock.end();) {
        it = it->second <= 0 ? t.stock.erase(it) : std::next(it);
    }
    return ate;
}

void TownBrain::doWork(Town& t, TownResident& r, double seconds) {
    TownSite* s = t.site(r.now.site);
    switch (r.now.task) {
        case TownTask::Sow: {
            if (s == nullptr) return;
            const TownPlantInfo& plant = recipes_->plant(s->plant);
            r.progress += seconds * workSpeed(r, TownSkill::Plants);
            const int cells = std::min(s->cells - s->sown(), static_cast<int>(r.progress / plant.sowWork));
            if (cells <= 0) return;
            r.progress -= cells * plant.sowWork;
            if (s->crops.empty() || s->crops.back().growth > 0.0) {
                s->crops.push_back(TownCrop{});
            }
            s->crops.back().cells += cells;
            return;
        }
        case TownTask::Harvest: {
            if (s == nullptr) return;
            const TownPlantInfo& plant = recipes_->plant(s->plant);
            r.progress += seconds * workSpeed(r, TownSkill::Plants);
            for (TownCrop& c : s->crops) {
                if (c.growth < 1.0) continue;
                const int cells = std::min(c.cells, static_cast<int>(r.progress / plant.harvestWork));
                if (cells <= 0) break;
                r.progress -= cells * plant.harvestWork;
                c.cells -= cells;
                if (!plant.product.empty()) {
                    s->loose[plant.product] += cells * plant.yield;
                }
            }
            s->crops.erase(std::remove_if(s->crops.begin(), s->crops.end(), [](const TownCrop& c) { return c.cells <= 0; }),
                           s->crops.end());
            return;
        }
        case TownTask::Haul: {
            if (s == nullptr) return;
            double kg = rules_.haulKgPerHour * seconds / kTownSecondsPerHour / rules_.workShare;
            for (auto it = s->loose.begin(); it != s->loose.end() && kg > 0.0;) {
                const double mass = items_->get(it->first).mass;
                const int n = std::min(it->second, static_cast<int>(kg / mass));
                if (n <= 0) break;
                kg -= n * mass;
                t.stock[it->first] += n;
                it->second -= n;
                it = it->second <= 0 ? s->loose.erase(it) : std::next(it);
            }
            return;
        }
        case TownTask::Cook:
        case TownTask::Craft: {
            const TownRecipe& recipe = recipes_->get(r.now.thing);
            if (!recipe.known) return;
            r.progress += seconds * workSpeed(r, recipe.skill);
            std::string made;
            for (const auto& [thing, n] : recipe.products) {
                made = thing;
                (void)n;
            }
            while (r.progress >= recipe.work) {
                if (!made.empty() && t.count(made) >= keepOf(t, made)) break;
                if (!craftOnce(t, r.now.thing)) {
                    emit(TownEventKind::OrderShort, t, r.id, r.now.site, made);
                    break;
                }
                r.progress -= recipe.work;
            }
            r.progress = std::min(r.progress, recipe.work);
            return;
        }
        case TownTask::Tend: {
            r.progress += seconds * workSpeed(r, TownSkill::Medicine);
            for (TownResident& o : t.residents) {
                if (r.progress < rules_.tendSeconds) break;
                if (!o.alive || o.injury <= 0.0f || o.tended) continue;
                for (const char* med : {"MedicineIndustrial", "MedicineHerbal"}) {
                    auto it = t.stock.find(med);
                    if (it != t.stock.end() && it->second > 0) {
                        if (--it->second == 0) t.stock.erase(it);
                        break;
                    }
                }
                o.tended = true;
                r.progress -= rules_.tendSeconds;
            }
            return;
        }
        case TownTask::Repair:
            if (s != nullptr) {
                s->hp = static_cast<float>(std::min(
                    1.0, s->hp + rules_.repairPerHour * seconds / kTownSecondsPerHour / rules_.workShare *
                                     workSpeed(r, TownSkill::Construction)));
            }
            return;
        case TownTask::Build: {
            if (s == nullptr || !s->destroyed) return;
            auto p = rules_.presets.find(s->preset);
            if (!s->materialsIn) {
                if (p != rules_.presets.end()) {
                    for (const auto& [thing, n] : p->second.buildCost) {
                        if (t.count(thing) < n) return;
                    }
                    for (const auto& [thing, n] : p->second.buildCost) {
                        t.stock[thing] -= n;
                        if (t.stock[thing] <= 0) t.stock.erase(thing);
                    }
                    s->buildLeft = p->second.buildWork;
                }
                s->materialsIn = true;
            }
            s->buildLeft -= static_cast<float>(seconds * workSpeed(r, TownSkill::Construction));
            if (s->buildLeft <= 0.0f) {
                const bool grew = s->kind == TownSiteKind::Housing && s->beds == 0;
                s->destroyed = false;
                s->materialsIn = false;
                s->buildLeft = 0.0f;
                s->hp = 1.0f;
                if (p != rules_.presets.end()) {
                    s->beds = p->second.beds;
                    s->guardPosts = p->second.guardPosts;
                }
                buildPosts(t);
                assignBeds(t);
                emit(grew ? TownEventKind::TownGrew : TownEventKind::SiteRebuilt, t, r.id, s->id, s->preset);
            }
            return;
        }
        case TownTask::Trade:
        case TownTask::Lead:
        case TownTask::None:
            return;
    }
}

// What the hour did. `all`: every resident (the town is away); else only the background crowd.
void TownBrain::resolveHour(Town& t, bool all) {
    const int hod = townHourOfDay(t.hour);
    const double h = 1.0 / 24.0;
    for (TownResident& r : t.residents) {
        if (!r.alive || (!all && !r.background)) {
            continue;
        }
        const TownActivity act = r.now.activity;
        // Food
        const double band = r.food < rules_.ravenousBelow ? rules_.ravenousFallFactor
                            : r.food < rules_.hungryBelow ? rules_.hungryFallFactor
                                                          : 1.0;
        r.food = static_cast<float>(std::max(0.0, r.food - rules_.foodPerDay * h * band));
        if (act == TownActivity::Eat || (r.food < rules_.hungryBelow && act != TownActivity::Sleep)) {
            eat(t, r);
        }
        if (r.food <= 0.0f) {
            r.malnutrition = static_cast<float>(r.malnutrition + rules_.malnutritionPerDay * h);
            if (all) {
                emit(TownEventKind::Starving, t, r.id);
            }
        } else {
            r.malnutrition = static_cast<float>(std::max(0.0, r.malnutrition - rules_.malnutritionPerDay * h));
        }
        if (r.malnutrition >= 1.0f) {
            killResident(t, r);
            continue;
        }
        // Rest
        if (act == TownActivity::Sleep) {
            const TownSite* bed = t.site(r.bed);
            const double factor = bed != nullptr && !bed->destroyed ? 1.0 : rules_.restGroundFactor;
            r.rest = static_cast<float>(std::min(1.0, r.rest + rules_.restGainPerDay * h * factor));
        } else {
            r.rest = static_cast<float>(std::max(0.0, r.rest - rules_.restFallPerDay * h));
        }
        // Recreation
        if (act == TownActivity::Relax) {
            r.joy = static_cast<float>(std::min(1.0, r.joy + rules_.joyPerHour));
        } else if (act != TownActivity::Sleep && r.joy > 0.0f) {
            const double fall = r.joy >= 0.3f ? rules_.joyFallHigh : r.joy >= 0.15f ? rules_.joyFallMid : rules_.joyFallLow;
            r.joy = static_cast<float>(std::max(0.0, r.joy - fall));
        }
        // Healing: a tended injury heals healPerRealSecond of what is missing each real second (30 game seconds).
        if (r.injury > 0.0f && r.tended) {
            const double realSeconds = kTownSecondsPerHour / static_cast<double>(kStepsPerRealSecondAt1x) *
                                       (act == TownActivity::Sleep ? rules_.healAsleepFactor : 1.0);
            r.injury = static_cast<float>(r.injury * std::pow(1.0 - rules_.healPerRealSecond, realSeconds));
            if (r.injury < 0.005f) {
                r.injury = 0.0f;
            }
        }
        // Work
        if (act == TownActivity::Work) {
            doWork(t, r, kTownSecondsPerHour * rules_.workShare);
        } else if (act == TownActivity::Firefight) {
            if (TownSite* s = t.site(r.now.site)) {
                s->burning = false;  // away from the map a fire is put out within the hour
            }
        }
    }
    // Crops grow in the daylight hours (RimWorld: growDays of 24 growing hours, light 6:00 to 19:00).
    if (all && townInHours(hod, rules_.dayFromHour, rules_.dayToHour)) {
        for (TownSite& s : t.sites) {
            if (s.crops.empty() || s.destroyed) continue;
            const TownPlantInfo& plant = recipes_->plant(s.plant);
            for (TownCrop& c : s.crops) {
                c.growth = std::min(1.0, c.growth + s.fertility / (plant.growDays * 24.0));
            }
        }
    }
}

void TownBrain::killResident(Town& t, TownResident& r) {
    if (!r.alive) {
        return;
    }
    r.alive = false;
    r.now = TownAssignment{};
    r.now.activity = TownActivity::Dead;
    r.bed = 0;
    emit(TownEventKind::ResidentDied, t, r.id);
    if (t.alive() == 0) {
        t.ruined = true;
        t.alarm = TownAlarm::Calm;
        emit(TownEventKind::TownRuined, t);
        return;
    }
    assignRoles(t);
}

// T8: a new resident every 2 to 3 days while beds are empty.
void TownBrain::arrivals(Town& t) {
    if (t.ruined || static_cast<double>(t.hour) < t.nextArrivalHour) {
        return;
    }
    const double lo = rules_.arrivalEveryDays[0];
    const double span = rules_.arrivalEveryDays[1] - lo;
    const double days = lo + span * (nextRandom(t, 1000) / 1000.0);
    t.nextArrivalHour = static_cast<double>(t.hour) + days * 24.0;
    if (t.freeBeds() <= 0 || t.alarm == TownAlarm::Alarm || !hasFood(t)) {
        return;
    }
    t.residents.push_back(makeResident(t));
    const uint32_t id = t.residents.back().id;
    assignRoles(t);
    assignBeds(t);
    emit(TownEventKind::ResidentArrived, t, id);
}

// T9: a full, well-fed town builds a new house on a yard.
void TownBrain::growTown(Town& t) {
    if (t.ruined || t.onMap || rules_.growAfterFullDays <= 0.0) {
        return;  // a town that stands on a map has the houses that stand there
    }
    bool fed = true;
    for (const TownOrder& o : t.orders) {
        if (items_->get(o.thing).eatRank >= 0) {
            fed = fed && t.count(o.thing) >= o.keep;
        }
    }
    t.fullHours = t.freeBeds() == 0 && fed ? t.fullHours + 1.0 : 0.0;
    if (t.fullHours < rules_.growAfterFullDays * 24.0) {
        return;
    }
    auto p = rules_.presets.find(rules_.growPreset);
    if (p == rules_.presets.end()) {
        return;
    }
    for (TownSite& s : t.sites) {
        if (s.kind != TownSiteKind::Yard) {
            continue;
        }
        s.kind = p->second.kind;
        s.preset = rules_.growPreset;
        s.beds = 0;  // until it is built
        s.destroyed = true;
        s.materialsIn = false;
        s.buildLeft = p->second.buildWork;
        t.fullHours = 0.0;
        return;
    }
}

void TownBrain::raiseAlarm(Town& t) {
    t.quietHours = 0.0;
    if (t.alarm == TownAlarm::Alarm || t.ruined) {
        return;
    }
    t.alarm = TownAlarm::Alarm;
    emit(TownEventKind::AlarmRaised, t);
    planHour(t);
}

void TownBrain::stepHour(Town& t) {
    const int hod = townHourOfDay(t.hour);
    if (t.live && !t.ruined && std::find(rules_.bells.begin(), rules_.bells.end(), hod) != rules_.bells.end()) {
        emit(TownEventKind::Bell, t, 0, 0, {}, hod);
    }
    planHour(t);
    resolveHour(t, !t.live);
    arrivals(t);
    growTown(t);
    if (t.alarm == TownAlarm::Alarm) {
        t.quietHours += 1.0;
        if (t.quietHours >= rules_.alarmClearHours) {
            t.alarm = TownAlarm::Calm;
            emit(TownEventKind::AllClear, t);
        }
    }
    assignBeds(t);
    ++t.hour;
}

void TownBrain::advance(int64_t nowSeconds) {
    lastSeconds_ = nowSeconds;
    const int64_t nowHour = nowSeconds / kSecondsPerHour;
    for (Town& t : towns_) {
        // A town the player is not on waits; it catches up when the player comes back (T7).
        if (!t.live) {
            continue;
        }
        while (t.hour < nowHour) {
            stepHour(t);
        }
    }
}

void TownBrain::catchUp(uint32_t townId, int64_t hours) {
    Town* t = town(townId);
    if (t == nullptr) {
        return;
    }
    const bool live = t->live;
    t->live = false;
    for (int64_t i = 0; i < hours; ++i) {
        stepHour(*t);
    }
    t->live = live;
}

void TownBrain::setLive(uint32_t townId, bool live, int64_t nowSeconds) {
    Town* t = town(townId);
    if (t == nullptr) {
        return;
    }
    if (live && !t->live) {
        // Two years at most: past that the town has long settled.
        const int64_t missed = std::min<int64_t>(nowSeconds / kSecondsPerHour - t->hour, 2 * kDaysPerYear * 24);
        if (missed > 0) {
            catchUp(townId, missed);
        }
        t->hour = std::max(t->hour, nowSeconds / kSecondsPerHour);
    }
    t->live = live;
    planHour(*t);
}

int TownBrain::hourOfTown(const Town& t) const {
    const auto later = rules_.hoursLater.find(t.style);
    return townHourOfDay(t.hour - (later != rules_.hoursLater.end() ? later->second : 0));
}

void TownBrain::replan(uint32_t townId) {
    if (Town* t = town(townId)) {
        planHour(*t);
    }
}

// T6 and T8 reports ------------------------------------------------------------------------------------------------

void TownBrain::reportHostiles(uint32_t townId, int seen) {
    Town* t = town(townId);
    if (t != nullptr && seen > 0) {
        raiseAlarm(*t);
    }
}

void TownBrain::reportAttackByColony(uint32_t townId) {
    Town* t = town(townId);
    if (t == nullptr || t->ruined) {
        return;
    }
    if (!t->hostile) {
        t->hostile = true;
        emit(TownEventKind::TurnedHostile, *t, 0, 0, t->faction, rules_.hostileAtOrBelow);
    }
    raiseAlarm(*t);
}

void TownBrain::reportPeace(uint32_t townId) {
    Town* t = town(townId);
    if (t == nullptr || t->ruined || !t->hostile) {
        return;
    }
    t->hostile = false;
    t->quietHours = 0.0;
    if (t->alarm == TownAlarm::Alarm) {
        t->alarm = TownAlarm::Calm;
        emit(TownEventKind::AllClear, *t);
    }
    planHour(*t);
}

void TownBrain::reportDeath(uint32_t townId, uint32_t residentId) {
    Town* t = town(townId);
    TownResident* r = t != nullptr ? t->resident(residentId) : nullptr;
    if (r != nullptr) {
        killResident(*t, *r);
        assignBeds(*t);
        planHour(*t);
    }
}

void TownBrain::reportInjury(uint32_t townId, uint32_t residentId, float share) {
    Town* t = town(townId);
    TownResident* r = t != nullptr ? t->resident(residentId) : nullptr;
    if (r == nullptr || !r->alive) {
        return;
    }
    r->injury = std::clamp(r->injury + share, 0.0f, 1.0f);
    r->tended = r->injury <= 0.0f;
}

void TownBrain::reportSiteDamage(uint32_t townId, uint32_t siteId, float hpShare, bool destroyed) {
    Town* t = town(townId);
    TownSite* s = t != nullptr ? t->site(siteId) : nullptr;
    if (s == nullptr) {
        return;
    }
    s->hp = std::clamp(hpShare, 0.0f, 1.0f);
    if (destroyed && !s->destroyed) {
        s->destroyed = true;
        s->burning = false;
        s->materialsIn = false;
        s->hp = 0.0f;
        auto p = rules_.presets.find(s->preset);
        s->buildLeft = p != rules_.presets.end() ? p->second.buildWork : 0.0f;
        buildPosts(*t);
        assignBeds(*t);
        planHour(*t);
    }
}

void TownBrain::reportFire(uint32_t townId, uint32_t siteId, bool burning) {
    Town* t = town(townId);
    TownSite* s = t != nullptr ? t->site(siteId) : nullptr;
    if (s != nullptr && s->burning != burning) {
        s->burning = burning;
        planHour(*t);
    }
}

void TownBrain::addStock(uint32_t townId, const std::string& thing, int count) {
    if (Town* t = town(townId); t != nullptr && count > 0) {
        t->stock[thing] += count;
    }
}

int TownBrain::takeStock(uint32_t townId, const std::string& thing, int count) {
    Town* t = town(townId);
    if (t == nullptr || count <= 0) {
        return 0;
    }
    auto it = t->stock.find(thing);
    if (it == t->stock.end()) {
        return 0;
    }
    const int took = std::min(count, it->second);
    it->second -= took;
    if (it->second <= 0) {
        t->stock.erase(it);
    }
    return took;
}

}  // namespace colony
