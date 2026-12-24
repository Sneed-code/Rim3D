// Mining, felling and picking (task C3, docs/design/mining.md): the jobs on designated rock and
// plants, and the skill maths behind them.
#include "ColonySim/Facilities.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Wires.h"

#include "ColonySim/Attendants.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Things.h"
#include "ColonySim/UpperFloors.h"
#include "ColonySim/Windows.h"
#include "ColonySim/Traits.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

// RimWorld's Mining yield curve by skill level (60% at 0, 100% at 8, 113% at 20), used when the
// WorkRules def is missing (the test defs).
constexpr double kGatherYield[] = {0.6,  0.7,  0.8,  0.85, 0.9,  0.925, 0.95, 0.975, 1.0,  1.01, 1.02,
                                   1.03, 1.04, 1.05, 1.06, 1.07, 1.08,  1.09, 1.1,   1.12, 1.13};
constexpr double kGatherMinPlantSpeed = 0.1;  // RimWorld's floor for plant work speed

float gatherDistSq(CellPos a, CellPos b) {
    const float dx = static_cast<float>(a.x - b.x);
    const float dy = static_cast<float>(a.y - b.y);
    return dx * dx + dy * dy;
}

// The Manipulation capacity (1 for a pawn with no body or no such capacity).
double gatherManipulation(const entt::registry& reg, Entity pawn, int index) {
    const Health* health = reg.try_get<Health>(pawn);
    if (health == nullptr || index < 0 || static_cast<size_t>(index) >= health->capacities.size()) {
        return 1.0;
    }
    return std::max(0.0, static_cast<double>(health->capacities[static_cast<size_t>(index)]));
}

}  // namespace

void JobSystem::loadGatherRules() {
    for (const double v : kGatherYield) {
        gather_.yieldByLevel.push_back(v);
    }
    workTools_ = WorkToolRules::read(defs_);
    gather_.treeFellingSpeed = defs_.tuning("work.treeFellingSpeed");
    gather_.plantSpeed = defs_.tuning("work.plantSpeed");
    gather_.constructionSpeed = defs_.tuning("work.constructionSpeed");
    gather_.miningSpeed = defs_.tuning("work.miningSpeed");
    gather_.craftingSpeed = defs_.tuning("work.craftingSpeed");
    if (const Def* rules = defs_.find("Rules", "WorkRules")) {
        gather_.miningSpeedBase = rules->number("mining.speedBase", gather_.miningSpeedBase);
        gather_.miningSpeedPerLevel = rules->number("mining.speedPerLevel", gather_.miningSpeedPerLevel);
        gather_.hitDamage = rules->number("mining.hitDamage", gather_.hitDamage);
        gather_.hitSeconds = rules->number("mining.hitSeconds", gather_.hitSeconds);
        gather_.miningXpPerSecond = rules->number("mining.xpPerSecond", gather_.miningXpPerSecond);
        gather_.plantSpeedBase = rules->number("plants.speedBase", gather_.plantSpeedBase);
        gather_.plantSpeedPerLevel = rules->number("plants.speedPerLevel", gather_.plantSpeedPerLevel);
        gather_.plantXpPerSecond = rules->number("plants.xpPerSecond", gather_.plantXpPerSecond);
        gather_.miningYieldBase = rules->number("mining.yieldBase", gather_.miningYieldBase);
        gather_.miningYieldPerLevel = rules->number("mining.yieldPerLevel", gather_.miningYieldPerLevel);
        gather_.plantYieldBase = rules->number("plants.yieldBase", gather_.plantYieldBase);
        gather_.plantYieldPerLevel = rules->number("plants.yieldPerLevel", gather_.plantYieldPerLevel);
        if (rules->has("plants.skillCurve.highLevel")) {
            gather_.plantCurveLow = static_cast<int>(rules->integer("plants.skillCurve.lowLevel", gather_.plantCurveLow));
            gather_.plantCurveHigh = static_cast<int>(rules->integer("plants.skillCurve.highLevel", 20));
            gather_.plantCurveNormal = static_cast<int>(rules->integer("plants.skillCurve.normalLevel", gather_.plantCurveNormal));
            gather_.plantCurveLowFraction =
                std::clamp(rules->number("plants.skillCurve.lowFraction", gather_.plantCurveLowFraction), 0.01, 1.0);
            if (gather_.plantCurveHigh <= gather_.plantCurveLow) {
                gather_.plantCurveHigh = 0;  // a broken curve: RimWorld's line
            }
        }
        gather_.constructionXpPerSecond = rules->number("construction.xpPerSecond", gather_.constructionXpPerSecond);
        gather_.growthYieldFloor = rules->number("growthYieldFloor", gather_.growthYieldFloor);
        gather_.unskilledLevel = static_cast<int>(rules->integer("unskilledSkillLevel", gather_.unskilledLevel));
        if (rules->count("yieldByLevel") > 0) {
            gather_.yieldByLevel.clear();
            for (size_t i = 0; i < rules->count("yieldByLevel"); ++i) {
                gather_.yieldByLevel.push_back(rules->numberAt("yieldByLevel", i, 1.0));
            }
        }
    }
    skillRules_ = SkillRules::read(defs_);
    const std::vector<DefId> capacities = defs_.idsOfKind("Capacities");
    for (size_t i = 0; i < capacities.size(); ++i) {
        if (defs_.get(capacities[i]).defName() == "Manipulation") {
            manipulationIndex_ = static_cast<int>(i);
        }
    }
}

// ---- Skill maths ------------------------------------------------------------------------------

int JobSystem::skillLevel(Entity pawn, const char* skill) const {
    const entt::registry& reg = things_.registry();
    const Colonist* colonist = reg.valid(pawn) ? reg.try_get<Colonist>(pawn) : nullptr;
    const SkillRecord* record = colonist != nullptr ? colonist->skill(skill) : nullptr;
    int level = record != nullptr ? record->level : gather_.unskilledLevel;
    if (colonist == nullptr && reg.valid(pawn) && reg.all_of<ColonyMech, Thing>(pawn)) {
        level = static_cast<int>(defs_.get(reg.get<Thing>(pawn).def).integer("race.worker.skill", level));
    }
    // Genes add skill levels (aptitudes); a pawn's own level and its gene bonus stay apart.
    const PawnGenes* genes = reg.valid(pawn) ? reg.try_get<PawnGenes>(pawn) : nullptr;
    return genes != nullptr ? std::max(0, level + geneAptitude(*genes, skill)) : level;
}

double JobSystem::yieldFactor(int level, bool plants) const {
    const double perLevel = plants ? gather_.plantYieldPerLevel : gather_.miningYieldPerLevel;
    if (perLevel >= 0.0) {
        return std::max(0.0, (plants ? gather_.plantYieldBase : gather_.miningYieldBase) + perLevel * std::max(0, level));
    }
    if (gather_.yieldByLevel.empty()) {
        return 1.0;
    }
    const size_t i = static_cast<size_t>(std::clamp(level, 0, static_cast<int>(gather_.yieldByLevel.size()) - 1));
    return gather_.yieldByLevel[i];
}

bool JobSystem::canUseHands(Entity pawn) const {
    return gatherManipulation(things_.registry(), pawn, manipulationIndex_) > 0.0;
}

bool JobSystem::fitToWork(Entity pawn) const { return canUseHands(pawn) && !health_.barelyConscious(pawn); }

float JobSystem::machineSpeed(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<ColonyMech, Thing>(pawn)) {
        return 1.0f;
    }
    return static_cast<float>(defs_.get(reg.get<Thing>(pawn).def).number("race.worker.speed", 1.0));
}

float JobSystem::workFactor(Entity pawn) const {
    const Position* at = lights_ != nullptr ? things_.registry().try_get<Position>(pawn) : nullptr;
    const PawnGenes* genes = things_.registry().valid(pawn) ? things_.registry().try_get<PawnGenes>(pawn) : nullptr;
    const GeneEffects* fx = genes != nullptr ? &genes->effects : nullptr;
    // The light on the pawn (none of its slowdown with dark vision), its drugs and its own nature: industrious works
    // faster, lazy slower (TraitStats). Its lineage: Orcoid slower, drow faster in the dark and slower in sunlight.
    float light = 1.0f;
    float lineage = fx != nullptr ? fx->workSpeed : 1.0f;
    if (at != nullptr) {
        const CellPos cell = cellOf(*at);
        light = talentFactor(pawn, "darkVision") > 1.0f ? 1.0f : geneLightFactor(fx, lights_->workSpeedAt(cell));
        if (fx != nullptr) {
            const bool sunlit = lights_->skyGlow() > fx->sunAbove && lights_->underOpenSky(cell);
            lineage = geneWorkFactor(*fx, lights_->lightAt(cell), sunlit);
        }
    }
    return light * lineage * machineSpeed(pawn) * health_.workSpeedFactor(pawn) * (traits_ != nullptr ? traits_->of(pawn).workSpeed : 1.0f) *
           (gearWorkFactor_ ? gearWorkFactor_(pawn) : 1.0f) *
           talentFactor(pawn, "workSpeed") *  // practised hands
           (attendants_ != nullptr ? attendants_->workSpeedFactor(pawn) : 1.0f) *  // somebody took good care of them
           (prisoners_ != nullptr ? prisoners_->workSpeedFactor(pawn) : 1.0f);  // a slave works at 85%
}

double JobSystem::manipulationOf(Entity pawn) const { return gatherManipulation(things_.registry(), pawn, manipulationIndex_); }

double JobSystem::miningSpeed(Entity pawn) const {
    const double speed = gather_.miningSpeedBase + gather_.miningSpeedPerLevel * skillLevel(pawn, "Mining");
    const PawnGenes* genes = things_.registry().valid(pawn) ? things_.registry().try_get<PawnGenes>(pawn) : nullptr;
    return std::max(0.0, speed) * gatherManipulation(things_.registry(), pawn, manipulationIndex_) * workFactor(pawn) *
           (genes != nullptr ? genes->effects.miningSpeed : 1.0) * gather_.miningSpeed;
}

WorkToolChoice JobSystem::workTool(Entity pawn) const {
    // The melee weapon it carries: the one in its hands if that is a melee weapon, else the one on its belt's melee slot.
    Entity melee = kNoEntity;
    if (combat_ != nullptr && things_.registry().valid(pawn)) {
        melee = combat_->weaponIn(pawn, WeaponSlot::Melee);
    }
    return chooseWorkTool(things_, defs_, workTools_, pawn, melee);
}

bool JobSystem::atWork(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Worker* worker = reg.valid(pawn) ? reg.try_get<Worker>(pawn) : nullptr;
    if (worker == nullptr) {
        return false;
    }
    switch (worker->job.type) {
        case JobType::Mine:
        case JobType::CutPlant:
        case JobType::HarvestPlant:
        case JobType::SowCrop:
        case JobType::BuildFrame:
        case JobType::Deconstruct:
        case JobType::RemoveFloor:
        case JobType::WindowWork:
        case JobType::Earthworks:
        case JobType::AffectRoof:
        case JobType::GraveWork:
        case JobType::Fish:
        case JobType::HangBunting:
            // Their last step is the work; the steps before it walk there.
            return worker->job.step + 1 >= static_cast<uint8_t>(jobStepCount(worker->job.type)) && worker->job.walk != 1;
        case JobType::StringWire:
        case JobType::WireWork: return wirePose(pawn).working;
        default: return false;
    }
}

double JobSystem::plantWorkSpeed(Entity pawn) const {
    const int level = skillLevel(pawn, "Plants");
    double speed = gather_.plantSpeedBase + gather_.plantSpeedPerLevel * level;
    if (gather_.plantCurveHigh > 0) {
        // Our curve (sneed): a straight line from `lowFraction` at the low level to 1 at the high level,
        // capped there, never below a quarter of the top; then scaled so the normal level keeps RimWorld's speed.
        const auto along = [this](int at) {
            const double t = static_cast<double>(std::min(at, gather_.plantCurveHigh) - gather_.plantCurveLow) /
                             static_cast<double>(gather_.plantCurveHigh - gather_.plantCurveLow);
            return std::max(0.25 * gather_.plantCurveLowFraction,
                            gather_.plantCurveLowFraction + (1.0 - gather_.plantCurveLowFraction) * t);
        };
        const double normal = gather_.plantSpeedBase + gather_.plantSpeedPerLevel * gather_.plantCurveNormal;
        speed = normal * along(level) / along(gather_.plantCurveNormal);
    }
    const double manip = gatherManipulation(things_.registry(), pawn, manipulationIndex_);
    const PawnGenes* genes = things_.registry().valid(pawn) ? things_.registry().try_get<PawnGenes>(pawn) : nullptr;
    return manip > 0.0 ? std::max(kGatherMinPlantSpeed, speed * manip) * workFactor(pawn) *
                             (genes != nullptr ? genes->effects.plantWorkSpeed : 1.0)
                       : 0.0;
}

double JobSystem::plantWorkFactor(DefId plant) const {
    return plant.valid() && defs_.get(plant).flag("plant.isTree") ? gather_.treeFellingSpeed : gather_.plantSpeed;
}

// Experience, as RimWorld's Learn (Skills.cpp has the maths: passion, the daily cap, levels).
void JobSystem::learnSkill(Entity pawn, const char* skill, double xp) {
    Colonist* colonist = things_.registry().try_get<Colonist>(pawn);
    if (colonist == nullptr) {
        return;
    }
    for (SkillRecord& record : colonist->skills) {
        if (record.def == skill) {
            // Learners learn faster, and so does a lineage: baseline +20%, Orcoid -10% (docs/design/races.md).
            const PawnGenes* learnerGenes = things_.registry().try_get<PawnGenes>(pawn);
            const double geneLearn = learnerGenes != nullptr ? learnerGenes->effects.learning : 1.0;
            learnSkillXp(skillRules_, record, (traits_ != nullptr ? xp * traits_->of(pawn).learningFactor : xp) * geneLearn *
                                                        (facilities_ != nullptr ? static_cast<double>(facilities_->learningFactor(pawn)) : 1.0));
            return;
        }
    }
}

// Midnight: every colonist's skills start a new day (the cap resets, high skills decay).
void JobSystem::skillsNewDay() {
    for (const Entity pawn : things_.registry().view<Colonist>()) {
        for (SkillRecord& record : things_.registry().get<Colonist>(pawn).skills) {
            skillDayPassed(skillRules_, record, traits_ != nullptr ? traits_->of(pawn).skillLossFactor : 1.0f);
        }
    }
}

std::string JobSystem::activeSkill(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Worker* worker = reg.valid(pawn) ? reg.try_get<Worker>(pawn) : nullptr;
    if (worker == nullptr) {
        return std::string();
    }
    const Job& job = worker->job;
    switch (job.type) {
        case JobType::Mine:
            return "Mining";
        case JobType::CutPlant:
        case JobType::HarvestPlant:
            return "Plants";
        case JobType::BuildFrame:
            return reg.valid(job.thing) && construction_.isArt(reg.get<Thing>(job.thing).def) ? "Artistic" : "Construction";
        case JobType::Deconstruct:
        case JobType::RemoveFloor:
        case JobType::Earthworks:
        case JobType::WindowWork:
        case JobType::AffectRoof:
            return "Construction";
        case JobType::DoBill: {
            const Bill* bill = bills_->find(job.site, job.bill);
            const Recipe* recipe = bill != nullptr ? bills_->recipe(bill->recipe) : nullptr;
            return recipe != nullptr ? recipe->skill : std::string();
        }
        default:
            return std::string();
    }
}

// ---- Plants and reach -------------------------------------------------------------------------

bool JobSystem::harvestableNow(CellPos cell) const {
    if (!plants_.has(cell)) {
        return false;
    }
    const Def& def = defs_.get(plants_.defAt(cell));
    return def.has("plant.harvestedThingDef") && plants_.growth(cell) >= static_cast<float>(def.number("plant.harvestMinGrowth", 0.65));
}

// What a pawn gets from the plant in the cell now: the def's `harvestYield`, scaled by how grown it is
// (a plant at its harvest threshold gives half, a fully grown one all) and by the pawn's Plants level
// (60% at 0, 100% at 8), rounded to the nearest whole item. Below the threshold it gives nothing: a
// sapling felled is just gone.
int JobSystem::plantYield(Entity pawn, CellPos cell) const {
    if (!harvestableNow(cell)) {
        return 0;
    }
    const Def& def = defs_.get(plants_.defAt(cell));
    const double minGrowth = def.number("plant.harvestMinGrowth", 0.65);
    const double along = minGrowth >= 1.0 ? 1.0 : (static_cast<double>(plants_.growth(cell)) - minGrowth) / (1.0 - minGrowth);
    const double byGrowth = gather_.growthYieldFloor + (1.0 - gather_.growthYieldFloor) * std::clamp(along, 0.0, 1.0);
    const double amount = def.number("plant.harvestYield", 0.0) * byGrowth * yieldFactor(skillLevel(pawn, "Plants"), true);
    return std::max(0, static_cast<int>(std::floor(amount + 0.5)));
}

bool JobSystem::touchCell(CellPos from, CellPos target, CellPos& out) const {
    std::vector<CellPos> around = {{target.x, target.y - 1, target.level},
                                   {target.x + 1, target.y, target.level},
                                   {target.x, target.y + 1, target.level},
                                   {target.x - 1, target.y, target.level}};
    // The giant tree of a floating top stands on nine cells: from beside any of them.
    const std::vector<CellPos> foot = plants_.topTreeCells(target);
    for (size_t i = 1; i < foot.size(); ++i) {
        around.insert(around.end(), {{foot[i].x, foot[i].y - 1, target.level}, {foot[i].x + 1, foot[i].y, target.level}, {foot[i].x, foot[i].y + 1, target.level}, {foot[i].x - 1, foot[i].y, target.level}});
    }
    bool found = false;
    float best = 0.0f;
    for (const CellPos& n : around) {
        if (!map_.walkable(n) || !canReach(from, n)) {
            continue;
        }
        const float d = gatherDistSq(from, n);
        if (!found || d < best) {
            found = true;
            best = d;
            out = n;
        }
    }
    if (found) {
        return true;
    }
    if (map_.walkable(target) && canReach(from, target)) {
        out = target;
        return true;
    }
    return false;
}

void JobSystem::dropItems(DefId def, int count, CellPos cell) {
    const int limit = stackLimit(def);
    while (count > 0) {
        const int n = std::min(count, limit);
        if (things_.spawn(def, cell, n) == kNoEntity) {
            return;
        }
        count -= n;
    }
}

void JobSystem::gatherEvent(Entity pawn, PawnAction action, CellPos cell, DefId plant, const char* message) {
    Event event;
    event.type = EventType::PawnAction;
    event.thing = pawn;
    event.def = things_.registry().get<Thing>(pawn).def;
    event.action = action;
    event.cell = cell;
    event.struckDef = plant;  // the plant or crop, for the sound (a tree is chopped, a bush cut)
    if (message != nullptr) event.message = message;
    events_.push_back(std::move(event));
}

void JobSystem::cancelGatherAt(CellPos cell) {
    entt::registry& reg = things_.registry();
    std::vector<Entity> pawns;
    for (const auto [pawn, worker] : reg.view<const Worker>().each()) {
        if (jobIsGather(worker.job.type) && worker.job.cell == cell) {
            pawns.push_back(pawn);
        }
    }
    std::sort(pawns.begin(), pawns.end());
    for (const Entity pawn : pawns) {
        endJob(pawn, JobEnd::Interrupted, "the order was cancelled");
    }
}

// ---- Fail checks and steps --------------------------------------------------------------------

bool JobSystem::failCheckGather(Entity pawn, Job& job, std::string& why) {
    if (!canUseHands(pawn)) {
        why = "it can't use its hands";
        return false;
    }
    switch (job.type) {
        case JobType::Mine:
            if (designations_.at(job.cell) != DesignationKind::Mine) {
                why = "the order was cancelled";
                return false;
            }
            if (!mineables_.has(job.cell)) {
                why = "the rock is gone";
                return false;
            }
            return true;
        case JobType::WindowWork: {
            const DesignationKind mark = designations_.at(CellPos{job.cell.x, job.cell.y, 0});
            if (mark == DesignationKind::RemoveCeiling) {
                if (upperFloors_ == nullptr || upperFloors_->ceilingToRemove(job.cell.x, job.cell.y) != job.cell.level + 1) {
                    why = "the ceiling can't be taken up";
                    return false;
                }
                return true;
            }
            if (mark != DesignationKind::AddWindow && mark != DesignationKind::RemoveWindow) {
                why = "the order was cancelled";
                return false;
            }
            if (windows_ == nullptr) {
                why = "no windows here";
                return false;
            }
            why = mark == DesignationKind::AddWindow ? windows_->whyNotAdd(job.cell) : windows_->whyNotRemove(job.cell);
            return why.empty();
        }
        case JobType::RemoveFloor:
            if (designations_.at(job.cell) != DesignationKind::RemoveFloor) {
                why = "the order was cancelled";
                return false;
            }
            if (construction_.floors() == nullptr || !construction_.floors()->at(job.cell).valid()) {
                why = "the floor is gone";
                return false;
            }
            return true;
        case JobType::CutPlant:
            if (designations_.at(job.cell) != DesignationKind::CutPlant) {
                why = "the order was cancelled";
                return false;
            }
            break;
        case JobType::SowCrop: {
            const std::string blocker = farming_ != nullptr ? farming_->sowBlocker(job.cell) : std::string("no farming");
            if (!blocker.empty()) {
                why = blocker;
                return false;
            }
            return true;
        }
        default:
            // A mark, or a crop in a growing zone that is fully grown.
            if (designations_.at(job.cell) != DesignationKind::HarvestPlant && !(farming_ != nullptr && farming_->readyToHarvest(job.cell))) {
                why = "the order was cancelled";
                return false;
            }
            break;
    }
    if (!plants_.has(job.cell)) {
        why = "the plant is gone";
        return false;
    }
    if (job.type == JobType::HarvestPlant && !harvestableNow(job.cell)) {
        why = "the plant isn't ready";
        return false;
    }
    return true;
}

// Walks to the cell the pawn works from. Already standing next to the target at the start: no walk.
JobSystem::StepResult JobSystem::goToTouch(Entity pawn, Job& job, std::string& why) {
    if (job.handsOn != 0) {
        return StepResult::Next;  // the player is already within reach (checked every step)
    }
    const CellPos from = cellOf(things_.registry().get<Position>(pawn));
    CellPos stand;
    if (!touchCell(from, job.cell, stand)) {
        // Vaulting over a turret it is for a moment in a cell nobody can walk from: asked again on the far side.
        const Mover& mover = things_.registry().get<Mover>(pawn);
        if (job.walk == 2 && !map_.walkable(from) && !mover.arrived() && !mover.gaveUp) {
            return StepResult::Running;
        }
        why = "it found no way there";
        return StepResult::Failed;
    }
    if (job.walk == 0 && from == stand) {
        return StepResult::Next;
    }
    return walkTo(pawn, job, stand, why);
}

// RimWorld's mining toil: the pick falls every 100 ticks at 100% speed (144 game seconds), 80 damage
// a hit, until the rock's hit points are gone. The damage stays on the rock if the pawn leaves.
JobSystem::StepResult JobSystem::mineRock(Entity pawn, Job& job, std::string& why) {
    const double speed = miningSpeed(pawn);
    if (!(speed > 0.0)) {
        why = "it can't use its hands";
        return StepResult::Failed;
    }
    // The tool in the hand (docs/design/work-tools.md): a Mineaxe's pick, a melee weapon or a stone.
    job.progress += static_cast<float>(speed * workTool(pawn).factor);
    // A faster dig learns as much a rock as before.
    learnSkill(pawn, "Mining", gather_.miningXpPerSecond * gather_.miningSpeed);
    if (static_cast<double>(job.progress) < gather_.hitSeconds) {
        return StepResult::Running;
    }
    job.progress -= static_cast<float>(gather_.hitSeconds);
    gatherEvent(pawn, PawnAction::Mine, job.cell);

    const DefId rock = mineables_.defAt(job.cell);
    const int damage = static_cast<int>(gather_.hitDamage);
    const MineDrop drop = mineables_.hitPoints(job.cell) <= damage ? mineables_.dropOf(job.cell) : MineDrop{};
    if (!mineables_.hit(job.cell, damage)) {
        return StepResult::Running;
    }

    designations_.set(job.cell, DesignationKind::None);
    Event mined;
    mined.type = EventType::CellMined;
    mined.cell = job.cell;
    mined.def = rock;
    mined.amount = static_cast<float>(mineables_.maxHitPoints(rock));
    events_.push_back(std::move(mined));
    Event changed;
    changed.type = EventType::DesignationsChanged;
    events_.push_back(std::move(changed));
    if (drop.def.valid()) {
        // The miner's yield rounds to the nearest whole item, and a hit always leaves something.
        const double amount = static_cast<double>(drop.count) * yieldFactor(skillLevel(pawn, "Mining"));
        dropItems(drop.def, std::max(1, static_cast<int>(std::floor(amount + 0.5))), job.cell);
    }
    return StepResult::Next;
}

// RimWorld's remove-floor toil (JobDriver_RemoveFloor): 200 ticks of work at construction speed, then the
// floor is gone and part of what it cost lies beside the cell (Construction::removeFloor).
JobSystem::StepResult JobSystem::removeFloorWork(Entity pawn, Job& job, std::string& why) {
    if (job.walk == 0) {
        job.walk = 2;  // work steps don't walk: this marks that the animation event went out
        gatherEvent(pawn, PawnAction::Build, job.cell);
    }
    job.progress += constructionSpeed(pawn) * static_cast<float>(construction_.numbers().buildWorkPerSecond);
    learnSkill(pawn, "Construction", gather_.constructionXpPerSecond * gather_.constructionSpeed);
    if (static_cast<double>(job.progress) < construction_.numbers().removeFloorWork) {
        return StepResult::Running;
    }
    if (!construction_.removeFloor(job.cell)) {
        why = "the floor is gone";
        return StepResult::Failed;
    }
    designations_.set(job.cell, DesignationKind::None);
    Event changed;
    changed.type = EventType::DesignationsChanged;
    events_.push_back(std::move(changed));
    return StepResult::Next;
}

// A window (docs/design/windows.md): `WindowRules` addWork or removeWork game seconds at construction speed, like taking
// up a floor; then the wall has its window (or a broken one is glazed again), or is whole again. No materials either way.
JobSystem::StepResult JobSystem::windowWork(Entity pawn, Job& job, std::string& why) {
    const DesignationKind mark = designations_.at(CellPos{job.cell.x, job.cell.y, 0});
    if (mark == DesignationKind::RemoveCeiling) {
        return ceilingRemoveWork(pawn, job, why);
    }
    if (windows_ == nullptr || (mark != DesignationKind::AddWindow && mark != DesignationKind::RemoveWindow)) {
        why = "the order was cancelled";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        job.walk = 2;  // work steps don't walk: this marks that the animation event went out
        gatherEvent(pawn, PawnAction::Build, job.cell);
    }
    job.progress += constructionSpeed(pawn) * static_cast<float>(construction_.numbers().buildWorkPerSecond);
    learnSkill(pawn, "Construction", gather_.constructionXpPerSecond * gather_.constructionSpeed);
    const bool adding = mark == DesignationKind::AddWindow;
    if (static_cast<double>(job.progress) < (adding ? windows_->numbers().addWork : windows_->numbers().removeWork)) {
        return StepResult::Running;
    }
    const Window* before = windows_->at(job.cell);
    const bool glazing = adding && before != nullptr && before->broken;
    if (!(adding ? windows_->add(job.cell) : windows_->remove(job.cell))) {
        why = adding ? windows_->whyNotAdd(job.cell) : windows_->whyNotRemove(job.cell);
        return StepResult::Failed;
    }
    designations_.set(job.cell, DesignationKind::None);
    Event done;
    done.type = EventType::WindowChanged;
    done.thing = windows_->wallAt(job.cell);
    done.cell = job.cell;
    done.message = glazing ? "glazed" : adding ? "added" : "removed";
    events_.push_back(std::move(done));
    Event changed;
    changed.type = EventType::DesignationsChanged;
    events_.push_back(std::move(changed));
    return StepResult::Next;
}

// "Remove ceiling" (sneed 2026-12-10): RimWorld's remove-roof work (RoomRules roofWork at buildWorkPerSecond), done from
// the cell under the ceiling; then the ceiling is gone. Nothing comes back, like a roof in RimWorld.
JobSystem::StepResult JobSystem::ceilingRemoveWork(Entity pawn, Job& job, std::string& why) {
    const CellPos ceiling{job.cell.x, job.cell.y, job.cell.level + 1};
    if (upperFloors_ == nullptr || rooms_ == nullptr || upperFloors_->ceilingToRemove(job.cell.x, job.cell.y) != ceiling.level) {
        why = "the ceiling can't be taken up";
        return StepResult::Failed;
    }
    if (job.walk == 0) {
        job.walk = 2;
        gatherEvent(pawn, PawnAction::Build, job.cell);
    }
    job.progress += constructionSpeed(pawn) * static_cast<float>(construction_.numbers().buildWorkPerSecond);
    learnSkill(pawn, "Construction", gather_.constructionXpPerSecond * gather_.constructionSpeed);
    if (static_cast<double>(job.progress) < rooms_->numbers().roofWork) {
        return StepResult::Running;
    }
    if (!upperFloors_->remove(ceiling, &why)) {
        return StepResult::Failed;
    }
    designations_.set(CellPos{job.cell.x, job.cell.y, 0}, DesignationKind::None);
    Event changed;
    changed.type = EventType::DesignationsChanged;
    events_.push_back(std::move(changed));
    return StepResult::Next;
}

// RimWorld's plant work toil: work piles up at the pawn's plant work speed until it reaches the
// plant's `harvestWork`. Cutting a tree gives its wood; cutting anything else gives nothing. Picking
// from a plant that regrows (a berry bush) sets it back to `harvestAfterGrowth`; picking from one
// that doesn't (a tree) takes it down.
JobSystem::StepResult JobSystem::plantWork(Entity pawn, Job& job, std::string& why) {
    const double speed = plantWorkSpeed(pawn);
    if (!(speed > 0.0)) {
        why = "it can't use its hands";
        return StepResult::Failed;
    }
    if (job.type == JobType::SowCrop) {
        return sowWork(pawn, job, why);
    }
    const bool harvest = job.type == JobType::HarvestPlant;
    if (job.walk == 0) {
        job.walk = 2;  // work steps don't walk: this marks that the animation event went out
        gatherEvent(pawn, harvest ? PawnAction::Harvest : PawnAction::Cut, job.cell, plants_.defAt(job.cell));
    }
    const DefId plant = plants_.defAt(job.cell);
    const Def& def = defs_.get(plant);
    // Plant work goes faster than RimWorld's (tuning `work.treeFellingSpeed` for a tree, `work.plantSpeed`
    // for the rest); a plant teaches as much as before.
    const double fellFactor = plantWorkFactor(plant);
    // A tree goes at the tool's pace too (docs/design/work-tools.md): a Mineaxe's axe, a melee weapon or fists.
    // Anything else at the toolkit's sickle's pace when the pawn carries one.
    const double toolFactor = !harvest && def.flag("plant.isTree") ? workTool(pawn).factor : toolkitFactor(pawn);
    job.progress += static_cast<float>(speed * fellFactor * toolFactor);
    learnSkill(pawn, "Plants", gather_.plantXpPerSecond * fellFactor);
    if (static_cast<double>(job.progress) < def.number("plant.harvestWork", 1.0)) {
        return StepResult::Running;
    }

    const bool tree = def.flag("plant.isTree");
    const int yield = harvest || tree ? plantYield(pawn, job.cell) : 0;
    const DefId item = yield > 0 ? defs_.idOf("Things", def.text("plant.harvestedThingDef")) : DefId{};
    const bool regrows = harvest && def.has("plant.harvestAfterGrowth");
    Event event;
    event.cell = job.cell;
    event.def = plant;
    event.amount = static_cast<float>(item.valid() ? yield : 0);
    if (regrows) {
        plants_.setGrowth(job.cell, static_cast<float>(def.number("plant.harvestAfterGrowth", 0.0)));
        event.type = EventType::PlantHarvested;
        event.message = "picked";
    } else {
        if (tree) {
            // It falls away from the one who cut it (docs/design/structure-damage.md "Falling trees"): Unreal topples it.
            float tx = 0.0f;
            float ty = 0.0f;
            float radius = 0.0f;
            float height = 0.0f;
            plants_.trunkOf(job.cell, tx, ty, radius, height);
            const Position& at = things_.registry().get<Position>(pawn);
            fallDirection(tx - at.x, ty - at.y, event.x, event.y);
            event.thing = pawn;
        }
        // Its growth: Unreal topples a tree of that size, or breaks up a cut grass or bush of it (PlantBreakSubsystem).
        event.count = static_cast<int>(plants_.growthPpm(job.cell));
        plants_.remove(job.cell);
        event.type = EventType::PlantRemoved;
        event.message = tree ? "felled" : (harvest ? "harvested" : "cut");
        if (harvest && farming_ != nullptr && farming_->cropAt(job.cell).valid()) {
            farming_->noteHarvested();
        }
    }
    events_.push_back(std::move(event));
    designations_.set(job.cell, DesignationKind::None);
    Event changed;
    changed.type = EventType::DesignationsChanged;
    events_.push_back(std::move(changed));
    if (item.valid()) {
        dropItems(item, yield, job.cell);
    }
    return StepResult::Next;
}

// RimWorld's sowing toil: work piles up at the pawn's plant work speed until it reaches the crop's
// `sowWork`; the seedling goes in at growth 0, replacing a wild plant that was in the way. Needs the
// crop's `sowMinSkill` (checked by the scanner).
JobSystem::StepResult JobSystem::sowWork(Entity pawn, Job& job, std::string& why) {
    const double speed = plantWorkSpeed(pawn);
    if (!(speed > 0.0)) {
        why = "it can't use its hands";
        return StepResult::Failed;
    }
    const DefId crop = farming_->cropAt(job.cell);
    const Def& def = defs_.get(crop);
    if (job.walk == 0) {
        job.walk = 2;
        gatherEvent(pawn, PawnAction::Harvest, job.cell, crop, "sow");
    }
    const double sowFactor = gather_.plantSpeed;  // sowing is plant work, a sapling too (not the felling speed-up)
    job.progress += static_cast<float>(speed * sowFactor * toolkitFactor(pawn));
    learnSkill(pawn, "Plants", gather_.plantXpPerSecond * sowFactor);
    if (static_cast<double>(job.progress) < def.number("plant.sowWork", 1.0)) {
        return StepResult::Running;
    }
    if (plants_.has(job.cell)) {
        Event removed;
        removed.type = EventType::PlantRemoved;
        removed.cell = job.cell;
        removed.def = plants_.defAt(job.cell);
        removed.count = static_cast<int>(plants_.growthPpm(job.cell));
        removed.message = "cut";
        plants_.remove(job.cell);
        events_.push_back(std::move(removed));
    }
    if (!plants_.place(job.cell, crop, 0.0f)) {
        why = "it can't be sown there";
        return StepResult::Failed;
    }
    farming_->noteSown();
    Event sown;
    sown.type = EventType::PlantSown;
    sown.cell = job.cell;
    sown.def = crop;
    events_.push_back(std::move(sown));
    return StepResult::Next;
}

}  // namespace colony
