// The work scanners, one per task name in the WorkTypes defs (docs/design/jobs.md).
#include "ColonySim/Animals.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Jobs.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/Areas.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Crafting.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Defense.h"
#include "ColonySim/DeepResources.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/GearChoice.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Health.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Map.h"
#include "ColonySim/Medicine.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Surgery.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Repair.h"
#include "ColonySim/Towns.h"
#include "ColonySim/Research.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Things.h"
#include "ColonySim/Wires.h"
#include "ColonySim/Topple.h"
#include "ColonySim/UpperFloors.h"
#include "ColonySim/Windows.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

// Hauling (RimWorld's WorkGiver_HaulGeneral): items that lie outside storage, or in storage worse
// than a stockpile that would take them, go to the best stockpile cell with room.
class HaulToStockpileGiver final : public WorkGiver {
public:
    const char* task() const override { return "HaulToStockpile"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        noRoom_.clear();
        StoragePriority best = StoragePriority::Unstored;
        for (const StockpileZone& zone : jobs.zones().stockpiles()) {
            best = std::max(best, zone.priority);
        }
        if (!jobs.storageBuildings().empty()) {
            best = std::max(best, jobs.storageBuildingPriority());  // shelves (docs/design/storage-buildings.md)
        }
        if (best == StoragePriority::Unstored) {
            return;  // no stockpiles or shelves
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        reg.view<const Position, const StackCount>().each([&](Entity item, const Position& pos, const StackCount&) {
            // On any level: stairs and ladders join them (docs/design/levels.md).
            if (jobs.storedPriority(item) >= best && !wantsOtherZone(jobs, item)) {
                return;
            }
            // A chunk lies where it is until the player marks it to be hauled (sneed 2026-12-06, RimWorld's chunks).
            if (!reg.all_of<HaulMarked>(item) && jobs.storedPriority(item) == StoragePriority::Unstored &&
                thingNeedsHaulMark(jobs.defs().get(reg.get<Thing>(item).def))) {
                return;
            }
            out.push_back(WorkCandidate{JobTarget{item, CellPos{}}, levelDistSq(pos.x - at.x, pos.y - at.y, pos.level - at.level), 0, 0, false,
                                        CellPos{}});
        });
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        // Once one item of a def finds no room from one place, the rest of this think skips the
        // same def from the same reachability group and storage level: the answer would be the same.
        const entt::registry& reg = jobs.things().registry();
        const Entity item = candidate.target.thing;
        if (wantsOtherZone(jobs, item)) {
            return makeHaulJob(jobs, pawn, item, out);  // a product bound for its bill's stockpile: its own answer
        }
        const DefId def = reg.get<Thing>(item).def;
        const uint32_t group = jobs.map().regions().groupAt(cellOf(reg.get<Position>(item)));
        const auto key = std::make_tuple(def.value, group, static_cast<int>(jobs.storedPriority(item)));
        if (std::find(noRoom_.begin(), noRoom_.end(), key) != noRoom_.end()) {
            return false;
        }
        if (makeHaulJob(jobs, pawn, item, out)) {
            return true;
        }
        noRoom_.push_back(key);
        return false;
    }

private:
    // A product marked for a stockpile (a bill's "store in") that doesn't lie in it yet.
    static bool wantsOtherZone(JobSystem& jobs, Entity item) {
        const entt::registry& reg = jobs.things().registry();
        const StoreIn* store = reg.try_get<StoreIn>(item);
        return store != nullptr && jobs.zones().find(store->zone) != nullptr &&
               jobs.zones().zoneAt(cellOf(reg.get<Position>(item))) != store->zone;
    }

    std::vector<std::tuple<uint32_t, uint32_t, int>> noRoom_;  // def, group, stored priority
};

// Stripping (RimWorld's WorkGiver_Strip, under Hauling): a downed or dead pawn the player marked has its
// clothes and weapon taken off where it lies; hauling then carries them to a stockpile.
class StripGiver final : public WorkGiver {
public:
    const char* task() const override { return "Strip"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        ApparelSystem* apparel = jobs.apparel();
        if (apparel == nullptr) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        reg.view<const StripMark, const Position>().each([&](Entity target, const Position& pos) {
            if (target == pawn || pos.level != at.level) {
                return;
            }
            const float dx = pos.x - at.x;
            const float dy = pos.y - at.y;
            out.push_back(WorkCandidate{JobTarget{target, CellPos{}}, dx * dx + dy * dy, 0, 0, false, CellPos{}});
        });
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        const ApparelSystem* apparel = jobs.apparel();
        const Entity target = candidate.target.thing;
        if (apparel == nullptr || !apparel->stripMarked(target) || !apparel->hasGear(target)) {
            return false;
        }
        out = Job{};
        out.type = JobType::StripPawn;
        out.thing = target;
        out.cell = cellOf(jobs.things().registry().get<Position>(target));
        return true;
    }
};

// Across levels a level counts as kLevelDetourM metres more (docs/design/levels.md).
float workGiverDistSq(const Position& a, const Position& b) {
    return levelDistSq(a.x - b.x, a.y - b.y, a.level - b.level);
}

// Construction (docs/design/construction.md). A pawn builds from a cell beside the footprint, so these
// scanners hand the job system that cell to check reachability with (`WorkCandidate::reach`).

// Materials to blueprints and frames (RimWorld's WorkGiver_ConstructDeliverResources): the nearest
// stack of a material a site still needs, carried to a cell beside the site.
class ConstructDeliverGiver final : public WorkGiver {
public:
    const char* task() const override { return "ConstructDeliverResources"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        noSource_.clear();
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        reg.view<const ConstructionSite, const Position>().each([&](Entity site, const ConstructionSite& s, const Position& pos) {
            // A door planned over a wall gets nothing until the wall is down (RimWorld's blocking thing).
            if (s.hasAllMaterials() || jobs.deliveryReservedByOther(site, pawn) || jobs.construction().replacing(site) != kNoEntity ||
                jobs.construction().waitingForSupport(site) || jobs.construction().waitingForFloorRemoval(site) ||
                (!reg.all_of<TownOwned>(site) && !jobs.construction().skilledEnough(pawn, reg.get<Thing>(site).def))) {  // RimWorld's constructionSkillPrerequisite; a town knows its own things
                return;
            }
            CellPos stand;
            if (!jobs.construction().workCell(s.rect(), cellOf(at), stand)) {
                return;
            }
            out.push_back(WorkCandidate{JobTarget{site, CellPos{}}, workGiverDistSq(at, pos), 0, 0, true, stand});
        });
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const entt::registry& reg = jobs.things().registry();
        const Entity site = candidate.target.thing;
        const ConstructionSite* s = reg.try_get<ConstructionSite>(site);
        if (s == nullptr || jobs.deliveryReservedByOther(site, pawn)) {
            return false;
        }
        const Position& at = reg.get<Position>(pawn);
        const CellPos from = cellOf(at);
        for (const MaterialCount& m : s->materials) {
            if (m.have >= m.needed || std::find(noSource_.begin(), noSource_.end(), m.item.value) != noSource_.end()) {
                continue;
            }
            Entity best = kNoEntity;
            float bestDist = 0.0f;
            reg.view<const Thing, const Position, const StackCount>().each(
                [&](Entity item, const Thing& thing, const Position& pos, const StackCount&) {
                    if (thing.def != m.item) {
                        return;
                    }
                    const float dist = workGiverDistSq(at, pos);
                    if (best != kNoEntity && (dist > bestDist || (dist == bestDist && item > best))) {
                        return;
                    }
                    const JobTarget target{item, CellPos{}};
                    if (jobs.reservedByOther(target, pawn) || jobs.avoiding(pawn, target) || !jobs.canReach(from, cellOf(pos))) {
                        return;
                    }
                    best = item;
                    bestDist = dist;
                });
            if (best == kNoEntity) {
                noSource_.push_back(m.item.value);
                continue;
            }
            out = Job{};
            out.type = JobType::DeliverResources;
            out.thing = best;
            out.site = site;
            out.cell = candidate.reach;
            out.count = std::min({m.needed - m.have, jobs.carryLimit(pawn, m.item), reg.get<StackCount>(best).count});
            return out.count > 0;
        }
        return false;
    }

private:
    std::vector<uint32_t> noSource_;  // item defs with no stack to fetch, this think
};

// Frames with all their materials (RimWorld's WorkGiver_ConstructFinishFrames).
class ConstructFinishGiver : public WorkGiver {
public:
    const char* task() const override { return "ConstructFinishFrames"; }
    // Sculptures are art: the Art work type's giver builds those, this one every other frame.
    virtual bool wantsArt() const { return false; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        reg.view<const ConstructionSite, const Position>().each([&](Entity site, const ConstructionSite& s, const Position& pos) {
            if (!jobs.construction().canWork(s, reg.get<Thing>(site).def) ||
                jobs.construction().isArt(reg.get<Thing>(site).def) != wantsArt() || jobs.construction().replacing(site) != kNoEntity ||
                jobs.construction().waitingForSupport(site) || jobs.construction().waitingForFloorRemoval(site) ||
                (!reg.all_of<TownOwned>(site) && !jobs.construction().skilledEnough(pawn, reg.get<Thing>(site).def))) {  // RimWorld's constructionSkillPrerequisite; a town knows its own things
                return;
            }
            CellPos stand;
            if (jobs.builderPlace(site, pawn, nullptr) < 0 || !jobs.construction().workCell(s.rect(), cellOf(at), stand)) {
                return;
            }
            out.push_back(WorkCandidate{JobTarget{site, CellPos{}}, workGiverDistSq(at, pos), 0, 0, true, stand, true});
        });
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        out = Job{};
        out.type = JobType::BuildFrame;
        out.thing = candidate.target.thing;
        std::vector<CellPos> others;
        out.count = jobs.builderPlace(out.thing, pawn, &others);
        return out.count >= 0 &&
               jobs.construction().buildCell(out.thing, cellOf(jobs.things().registry().get<Position>(pawn)), others, false, out.cell);
    }
};

// Sculptures (docs/design/art.md): the same frames, built by artists.
class ConstructArtGiver final : public ConstructFinishGiver {
public:
    const char* task() const override { return "BuildArt"; }
    bool wantsArt() const override { return true; }
};

// Buildings marked to be taken down (RimWorld's WorkGiver_Deconstruct).
class DeconstructGiver final : public WorkGiver {
public:
    const char* task() const override { return "Deconstruct"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        reg.view<const MarkedForDeconstruct, const Footprint, const Position>().each(
            [&](Entity building, const Footprint& footprint, const Position& pos) {
                if (jobs.wires() != nullptr && jobs.wires()->holdsUp(building)) {
                    return;  // its hanging wires come down first (WireJobs.cpp)
                }
                CellPos stand;
                if (!jobs.construction().workCell(footprint.rect(), cellOf(at), stand)) {
                    return;
                }
                out.push_back(WorkCandidate{JobTarget{building, CellPos{}}, workGiverDistSq(at, pos), 0, 0, true, stand});
            });
        // A wall a door's plan stands over comes down first (RimWorld's HandleBlockingThingJob): the builder
        // deconstructs it, with the usual refund, before the door's materials are brought.
        reg.view<const ConstructionSite>().each([&](Entity site, const ConstructionSite&) {
            const Entity wall = jobs.construction().replacing(site);
            if (wall == kNoEntity || reg.all_of<MarkedForDeconstruct>(wall) || !reg.all_of<Footprint, Position>(wall)) {
                return;  // a marked wall is in the list above already
            }
            CellPos stand;
            if (!jobs.construction().workCell(reg.get<Footprint>(wall).rect(), cellOf(at), stand)) {
                return;
            }
            out.push_back(WorkCandidate{JobTarget{wall, CellPos{}}, workGiverDistSq(at, reg.get<Position>(wall)), 0, 0, true, stand});
        });
    }

    bool makeJob(JobSystem&, Entity, const WorkCandidate& candidate, Job& out) override {
        out = Job{};
        out.type = JobType::Deconstruct;
        out.thing = candidate.target.thing;
        out.cell = candidate.reach;
        return true;
    }
};

// Mining (RimWorld's WorkGiver_Miner): designated rock and ore. The target is the rock cell; the pawn
// works from a cell next to it, which the job system checks it can reach.
class MineGiver final : public WorkGiver {
public:
    const char* task() const override { return "Mine"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        if (!jobs.canUseHands(pawn)) {
            return;
        }
        const Position& at = jobs.things().registry().get<Position>(pawn);
        for (const auto& [index, kind] : jobs.designations().all()) {
            if (kind != DesignationKind::Mine) {
                continue;
            }
            const CellPos cell = jobs.designations().cellOf(index);
            // One walks into the insect lair from the ground: a mark there sends somebody down.
            const bool walkIn = (cell.level == Map::kDeepLevel && at.level == 0) || (cell.level == 0 && at.level == Map::kDeepLevel);
            if ((jobs.offLevel(cell.level, at.level) && !walkIn) || !jobs.mineables().has(cell)) {
                continue;
            }
            const float dx = static_cast<float>(cell.x) + 0.5f - at.x;
            const float dy = static_cast<float>(cell.y) + 0.5f - at.y;
            out.push_back(WorkCandidate{JobTarget{kNoEntity, cell}, dx * dx + dy * dy, 0, 0, false, CellPos{}});
        }
    }

    bool makeJob(JobSystem&, Entity, const WorkCandidate& candidate, Job& out) override {
        out = Job{};
        out.type = JobType::Mine;
        out.cell = candidate.target.cell;
        return true;
    }
};

// Taking up floors marked for it (RimWorld's WorkGiver_RemoveFloor, in the Construction work type).
class RemoveFloorGiver final : public WorkGiver {
public:
    const char* task() const override { return "RemoveFloor"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const Floors* floors = jobs.construction().floors();
        if (!jobs.canUseHands(pawn) || floors == nullptr) {
            return;
        }
        const Position& at = jobs.things().registry().get<Position>(pawn);
        for (const auto& [index, kind] : jobs.designations().all()) {
            if (kind != DesignationKind::RemoveFloor) {
                continue;
            }
            const CellPos cell = jobs.designations().cellOf(index);
            if (jobs.offLevel(cell.level, at.level) || !floors->at(cell).valid()) {
                continue;
            }
            const float dx = static_cast<float>(cell.x) + 0.5f - at.x;
            const float dy = static_cast<float>(cell.y) + 0.5f - at.y;
            out.push_back(WorkCandidate{JobTarget{kNoEntity, cell}, dx * dx + dy * dy, 0, 0, false, CellPos{}});
        }
    }

    bool makeJob(JobSystem&, Entity, const WorkCandidate& candidate, Job& out) override {
        out = Job{};
        out.type = JobType::RemoveFloor;
        out.cell = candidate.target.cell;
        return true;
    }
};

// Cutting a window in a wall, glazing a broken one or filling one in (docs/design/windows.md), in the Construction work type.
class WindowGiver final : public WorkGiver {
public:
    const char* task() const override { return "WindowWork"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const Windows* windows = jobs.windows();
        if (!jobs.canUseHands(pawn) || windows == nullptr) {
            return;
        }
        const Position& at = jobs.things().registry().get<Position>(pawn);
        for (const auto& [index, kind] : jobs.designations().all()) {
            if (kind == DesignationKind::RemoveCeiling && jobs.upperFloors() != nullptr) {
                // Taken off from the level under it (sneed 2026-12-10): the job's cell is the one below the ceiling.
                const CellPos column = jobs.designations().cellOf(index);
                const int level = jobs.upperFloors()->ceilingToRemove(column.x, column.y);
                if (level <= 0 || level - 1 != at.level) {
                    continue;
                }
                const CellPos cell{column.x, column.y, level - 1};
                const float dx = static_cast<float>(cell.x) + 0.5f - at.x;
                const float dy = static_cast<float>(cell.y) + 0.5f - at.y;
                out.push_back(WorkCandidate{JobTarget{kNoEntity, cell}, dx * dx + dy * dy, 0, 0, false, CellPos{}});
                continue;
            }
            if (kind != DesignationKind::AddWindow && kind != DesignationKind::RemoveWindow) {
                continue;
            }
            const CellPos cell = jobs.designations().cellOf(index);
            if (jobs.offLevel(cell.level, at.level) ||
                !(kind == DesignationKind::AddWindow ? windows->whyNotAdd(cell) : windows->whyNotRemove(cell)).empty()) {
                continue;
            }
            const float dx = static_cast<float>(cell.x) + 0.5f - at.x;
            const float dy = static_cast<float>(cell.y) + 0.5f - at.y;
            out.push_back(WorkCandidate{JobTarget{kNoEntity, cell}, dx * dx + dy * dy, 0, 0, false, CellPos{}});
        }
    }

    bool makeJob(JobSystem&, Entity, const WorkCandidate& candidate, Job& out) override {
        out = Job{};
        out.type = JobType::WindowWork;
        out.cell = candidate.target.cell;
        return true;
    }
};

// Cutting and picking designated plants (RimWorld's WorkGiver_PlantsCut and Harvest, in the
// Plant cut work type). A harvest mark waits until the plant has grown enough.
class CutOrHarvestPlantsGiver final : public WorkGiver {
public:
    const char* task() const override { return "CutOrHarvestDesignatedPlants"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        if (!jobs.canUseHands(pawn)) {
            return;
        }
        const Position& at = jobs.things().registry().get<Position>(pawn);
        for (const auto& [index, kind] : jobs.designations().all()) {
            if (kind != DesignationKind::CutPlant && kind != DesignationKind::HarvestPlant) {
                continue;
            }
            const CellPos cell = jobs.designations().cellOf(index);
            if (jobs.offLevel(cell.level, at.level) || !jobs.plants().has(cell) ||
                (kind == DesignationKind::HarvestPlant && !jobs.harvestableNow(cell))) {
                continue;
            }
            const float dx = static_cast<float>(cell.x) + 0.5f - at.x;
            const float dy = static_cast<float>(cell.y) + 0.5f - at.y;
            out.push_back(WorkCandidate{JobTarget{kNoEntity, cell}, dx * dx + dy * dy, 0, 0, false, CellPos{}});
        }
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        const DesignationKind kind = jobs.designations().at(candidate.target.cell);
        if (kind != DesignationKind::CutPlant && kind != DesignationKind::HarvestPlant) {
            return false;
        }
        out = Job{};
        out.type = kind == DesignationKind::CutPlant ? JobType::CutPlant : JobType::HarvestPlant;
        out.cell = candidate.target.cell;
        return true;
    }
};

// Growing (RimWorld's WorkGiver_GrowerSow and GrowerHarvest, in the Growing work type): colonists sow the
// zone's crop on its cells and harvest it when it is fully grown (docs/design/farming.md).
class SowCropsGiver final : public WorkGiver {
public:
    const char* task() const override { return "SowCrops"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const Farming* farming = jobs.farming();
        if (farming == nullptr || farming->zones().empty() || !jobs.canUseHands(pawn)) {
            return;
        }
        const Position& at = jobs.things().registry().get<Position>(pawn);
        const int skill = jobs.skillLevel(pawn, "Plants");
        for (const GrowingZone& zone : farming->zones()) {
            const Def& crop = jobs.defs().get(zone.crop);
            if (skill < static_cast<int>(crop.integer("plant.sowMinSkill", 0))) {
                continue;
            }
            for (const CellPos& cell : zone.cells) {
                if (jobs.offLevel(cell.level, at.level) || (jobs.plants().has(cell) && jobs.plants().defAt(cell) == zone.crop)) {
                    continue;
                }
                const std::string why = farming->sowBlocker(cell);
                if (!why.empty()) {
                    if (why == "the weather is wrong for it") {
                        break;  // the same for the rest of the zone, give or take a roof
                    }
                    continue;
                }
                const float dx = static_cast<float>(cell.x) + 0.5f - at.x;
                const float dy = static_cast<float>(cell.y) + 0.5f - at.y;
                out.push_back(WorkCandidate{JobTarget{kNoEntity, cell}, dx * dx + dy * dy, 0, 0, false, CellPos{}});
            }
        }
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        if (jobs.farming() == nullptr || !jobs.farming()->sowBlocker(candidate.target.cell).empty()) {
            return false;
        }
        out = Job{};
        out.type = JobType::SowCrop;
        out.cell = candidate.target.cell;
        return true;
    }
};

class HarvestCropsGiver final : public WorkGiver {
public:
    const char* task() const override { return "HarvestCrops"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const Farming* farming = jobs.farming();
        if (farming == nullptr || farming->zones().empty() || !jobs.canUseHands(pawn)) {
            return;
        }
        const Position& at = jobs.things().registry().get<Position>(pawn);
        for (const GrowingZone& zone : farming->zones()) {
            for (const CellPos& cell : zone.cells) {
                if (jobs.offLevel(cell.level, at.level) || !farming->readyToHarvest(cell)) {
                    continue;
                }
                const float dx = static_cast<float>(cell.x) + 0.5f - at.x;
                const float dy = static_cast<float>(cell.y) + 0.5f - at.y;
                out.push_back(WorkCandidate{JobTarget{kNoEntity, cell}, dx * dx + dy * dy, 0, 0, false, CellPos{}});
            }
        }
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        if (jobs.farming() == nullptr || !jobs.farming()->readyToHarvest(candidate.target.cell)) {
            return false;
        }
        out = Job{};
        out.type = JobType::HarvestPlant;
        out.cell = candidate.target.cell;
        return true;
    }
};

// Bills on a work building (RimWorld's WorkGiver_DoBill): the first bill in the building's list that should
// be done now, that the pawn is skilled enough for, and whose ingredients it can fetch. The
// ingredients are the nearest free stacks to the building; the pawn carries them one stack at a
// time (docs/design/bills.md). One giver per bench kind: a building def's `workGiver` names the
// giver (DoBillsCookStove, DoBillsSmithy, DoBillsTailor...), which the work types list (crafting.md).
class DoBillsGiver final : public WorkGiver {
public:
    explicit DoBillsGiver(const char* task) : task_(task) {}

    const char* task() const override { return task_; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        if (!jobs.canUseHands(pawn)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        reg.view<const BillList, const Footprint, const Position, const Thing>().each(
            [&](Entity building, const BillList& list, const Footprint&, const Position& pos, const Thing& thing) {
                if (jobs.offLevel(pos.level, at.level) || reg.all_of<MarkedForDeconstruct>(building) || !jobs.buildingRuns(building) ||
                    !mine(jobs, thing.def)) {
                    return;
                }
                // Cheap check only: some bill that isn't suspended (the stock of an "until you
                // have" bill is counted when the job is made).
                const bool any = std::any_of(list.bills.begin(), list.bills.end(), [](const Bill& bill) {
                    return !bill.suspended && (bill.mode != BillMode::Count || bill.count > 0);
                });
                CellPos stand;
                // A stove with less fuel than one use takes is stopped until it is refuelled.
                if (!any || !jobs.fuel().canUse(building, jobs.fuel().specOf(building).perUse) ||
                    !jobs.construction().useCell(building, cellOf(at), stand)) {
                    return;
                }
                out.push_back(WorkCandidate{JobTarget{building, CellPos{}}, workGiverDistSq(at, pos), 0, 0, true, stand});
            });
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const entt::registry& reg = jobs.things().registry();
        const Entity building = candidate.target.thing;
        const BillList* list = reg.try_get<BillList>(building);
        if (list == nullptr) {
            return false;
        }
        const float fuelPerProduct = jobs.fuel().specOf(building).perUse;
        const BillSystem& bills = jobs.bills();
        for (const Bill& bill : list->bills) {
            const Recipe* recipe = bills.recipe(bill.recipe);
            if (recipe == nullptr || recipe->work <= 0.0f || !bills.shouldDo(bill) || !bills.gateOpen(building, *recipe)) {
                continue;
            }
            const int skill = bills.skillLevel(pawn, recipe->skill);
            if (skill < recipe->minSkill || skill < bill.skillMin || skill > bill.skillMax ||
                !jobs.fuel().canUse(building, fuelPerProduct * static_cast<float>(recipe->fuelUses()))) {
                continue;
            }
            if (recipe->butcher || recipe->cremate) {
                if (makeButcherJob(jobs, pawn, building, bill, candidate.reach, out)) {
                    return true;
                }
                continue;
            }
            std::vector<BillPick> picks;
            if (!planIngredients(jobs, pawn, building, bill, *recipe, picks)) {
                continue;
            }
            out = Job{};
            out.type = JobType::DoBill;
            out.site = building;
            out.cell = candidate.reach;
            out.bill = bill.id;
            out.thing = picks.front().item;
            out.count = picks.front().count;
            out.picks.assign(picks.begin() + 1, picks.end());
            return true;
        }
        return false;
    }

private:
    struct Stack {
        float distSq = 0.0f;
        Entity item = kNoEntity;
    };

    // Whether a building def names this giver.
    bool mine(JobSystem& jobs, DefId def) {
        if (def.value >= known_.size()) {
            known_.resize(jobs.defs().size(), kUnknown);
        }
        if (known_[def.value] == kUnknown) {
            known_[def.value] = jobs.defs().get(def).text("workGiver") == task_ ? kYes : kNo;
        }
        return known_[def.value] == kYes;
    }

    // Takes stacks nearest first to cover `left` (nutrition or count). False if they don't.
    // `whole`: this ingredient is all the recipe takes, so one item far too big for it is cooked up whole (BillSystem::batches);
    // else it would be wasted, and is left alone.
    static bool cover(JobSystem& jobs, Entity pawn, const RecipeIngredient& ingredient, const std::vector<Stack>& stacks,
                      std::vector<BillPick>& picks, bool whole) {
        const entt::registry& reg = jobs.things().registry();
        const BillSystem& bills = jobs.bills();
        double left = ingredient.amount;
        for (const Stack& stack : stacks) {
            if (left <= 1.0e-6) {
                break;
            }
            const DefId def = reg.get<Thing>(stack.item).def;
            const double unit = ingredient.byNutrition ? bills.nutritionOf(def) : 1.0;
            if (ingredient.byNutrition && !whole && unit >= 2.0 * ingredient.amount) {
                continue;
            }
            const int wanted = ingredient.byNutrition ? static_cast<int>(std::ceil(left / unit - 1.0e-6))
                                                      : static_cast<int>(std::lround(left));
            const int take = std::min({wanted, reg.get<StackCount>(stack.item).count, jobs.carryLimit(pawn, def)});
            if (take <= 0) {
                continue;
            }
            if (static_cast<int>(picks.size()) >= bills.numbers().maxIngredientStacks) {
                return false;
            }
            picks.push_back(BillPick{stack.item, take});
            left -= take * unit;
        }
        return left <= 1.0e-6;
    }

    // Picks stacks that cover every ingredient of the recipe, nearest to the building first, never
    // one that is held, avoided or unreachable, that the bill's filter refuses or that lie farther
    // from the building than its radius. A recipe whose product is made of its stuff takes the
    // stuff from one item def only (cloth or leather, not half of each). False if the map doesn't
    // have enough.
    static bool planIngredients(JobSystem& jobs, Entity pawn, Entity building, const Bill& bill, const Recipe& recipe,
                                std::vector<BillPick>& picks) {
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        const Position& stove = reg.get<Position>(building);
        const CellPos from = cellOf(at);
        const float radiusSq = bill.radius * bill.radius;
        std::vector<Stack> stacks;
        for (const RecipeIngredient& ingredient : recipe.ingredients) {
            stacks.clear();
            reg.view<const Thing, const Position, const StackCount>().each(
                [&](Entity item, const Thing& thing, const Position& pos, const StackCount&) {
                    if (jobs.offLevel(pos.level, at.level) ||
                        std::find(ingredient.items.begin(), ingredient.items.end(), thing.def) == ingredient.items.end() ||
                        !BillSystem::allowsIngredient(bill, thing.def)) {
                        return;
                    }
                    const float distSq = workGiverDistSq(stove, pos);
                    if (bill.radius > 0.0f && distSq > radiusSq) {
                        return;
                    }
                    const JobTarget target{item, CellPos{}};
                    if (jobs.reservedByOther(target, pawn) || jobs.avoiding(pawn, target) ||
                        std::any_of(picks.begin(), picks.end(), [item](const BillPick& p) { return p.item == item; }) ||
                        !jobs.canReach(from, cellOf(pos))) {
                        return;
                    }
                    stacks.push_back(Stack{distSq, item});
                });
            std::sort(stacks.begin(), stacks.end(), [](const Stack& a, const Stack& b) {
                return a.distSq != b.distSq ? a.distSq < b.distSq : a.item < b.item;
            });
            const size_t before = picks.size();
            if (!recipe.stuffFromIngredient || ingredient.byNutrition) {
                if (!cover(jobs, pawn, ingredient, stacks, picks, recipe.ingredients.size() == 1)) {
                    return false;
                }
                continue;
            }
            // One item def at a time, the def with the nearest stack first.
            std::vector<DefId> defs;
            for (const Stack& stack : stacks) {
                const DefId def = reg.get<Thing>(stack.item).def;
                if (std::find(defs.begin(), defs.end(), def) == defs.end()) {
                    defs.push_back(def);
                }
            }
            bool covered = false;
            for (const DefId def : defs) {
                std::vector<Stack> ofDef;
                for (const Stack& stack : stacks) {
                    if (reg.get<Thing>(stack.item).def == def) {
                        ofDef.push_back(stack);
                    }
                }
                picks.resize(before);
                if (cover(jobs, pawn, ingredient, ofDef, picks, recipe.ingredients.size() == 1)) {
                    covered = true;
                    break;
                }
            }
            if (!covered) {
                return false;
            }
        }
        return !picks.empty();
    }

    static constexpr uint8_t kUnknown = 0;
    static constexpr uint8_t kYes = 1;
    static constexpr uint8_t kNo = 2;
    const char* task_;
    std::vector<uint8_t> known_;  // by building def id
};

// Research (RimWorld's WorkGiver_Researcher): a research bench that can work on the colony's current
// project, with nobody else at it (docs/design/research.md). The pawn sits at a cell beside the bench.
class ResearchGiver final : public WorkGiver {
public:
    const char* task() const override { return "Research"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const ResearchSystem* research = jobs.research();
        if (research == nullptr || research->current().empty()) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        reg.view<const Thing, const Footprint, const Position>().each(
            [&](Entity bench, const Thing& thing, const Footprint&, const Position& pos) {
                const ResearchBenchInfo* info = research->benchInfo(thing.def);
                if (info == nullptr || jobs.offLevel(pos.level, at.level) || reg.any_of<ConstructionSite, Unowned>(bench) ||
                    reg.all_of<MarkedForDeconstruct>(bench) || !research->benchCanWork(*info) ||
                    !jobs.buildingRuns(bench)) {
                    return;
                }
                // A project that needs a facility (the multi-analyzer) can only be worked at a bench linked to one.
                const ResearchProject* project = research->find(research->current());
                if (project != nullptr && !project->requiredFacility.empty() && !jobs.benchLinkedTo(bench, project->requiredFacility)) {
                    return;
                }
                CellPos stand;
                if (!jobs.construction().useCell(bench, cellOf(at), stand)) {
                    return;
                }
                out.push_back(WorkCandidate{JobTarget{bench, CellPos{}}, workGiverDistSq(at, pos), 0, 0, true, stand});
            });
    }

    bool makeJob(JobSystem&, Entity, const WorkCandidate& candidate, Job& out) override {
        out = Job{};
        out.type = JobType::Research;
        out.site = candidate.target.thing;
        out.cell = candidate.reach;
        return true;
    }
};

// Scanners and drills (docs/design/deep-mining.md): a ground-penetrating scanner is worked in the Research work type
// (RimWorld: Intellectual), a deep drill in Mining. The pawn sits at a cell beside the machine, with nobody else at it.
class DeepWorkGiver final : public WorkGiver {
public:
    DeepWorkGiver(const char* task, DeepWorkKind kind) : task_(task), kind_(kind) {}
    const char* task() const override { return task_; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        if (jobs.deepResources() == nullptr) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        if (kind_ == DeepWorkKind::Drill && !jobs.canUseHands(pawn)) {
            return;
        }
        reg.view<const Thing, const Footprint, const Position>().each(
            [&](Entity machine, const Thing&, const Footprint&, const Position& pos) {
                std::string why;
                if (jobs.offLevel(pos.level, at.level) || !(jobs.deepKindOf(machine) == kind_ || (kind_ == DeepWorkKind::Scan && jobs.deepKindOf(machine) == DeepWorkKind::LongScan)) || !jobs.deepWorkable(machine, why)) {
                    return;
                }
                CellPos stand;
                if (!jobs.construction().useCell(machine, cellOf(at), stand)) {
                    return;
                }
                out.push_back(WorkCandidate{JobTarget{machine, CellPos{}}, workGiverDistSq(at, pos), 0, 0, true, stand});
            });
    }

    bool makeJob(JobSystem&, Entity, const WorkCandidate& candidate, Job& out) override {
        out = Job{};
        out.type = JobType::DeepWork;
        out.site = candidate.target.thing;
        out.cell = candidate.reach;
        return true;
    }

private:
    const char* task_;
    DeepWorkKind kind_;
};

// Medicine (task H1, docs/design/medicine.md). RimWorld's doctor tasks: tend whoever needs it (the bleeding first),
// carry the downed to a bed; and the patient's own: go to a medical bed, rest in any bed.

// A pawn of the player's side with a body that thinks (a colonist): who doctors work on.
bool medicalColonist(const entt::registry& reg, Entity pawn) {
    if (!reg.all_of<Health, Position, Worker>(pawn) || reg.get<Health>(pawn).dead || reg.all_of<ColonyMech>(pawn)) {
        return false;
    }
    const Faction* faction = reg.try_get<Faction>(pawn);
    return faction == nullptr || faction->id == kPlayerFaction || reg.all_of<Prisoner>(pawn);  // doctors tend prisoners too
}

// TendPatients (WorkGiver_Tend): a patient with an injury or lost part nobody has tended, the pawn itself too, as
// long as it isn't down. If anyone is bleeding, only those are offered.
class TendPatientsGiver final : public WorkGiver {
public:
    const char* task() const override { return "TendPatients"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        if (jobs.medicine() == nullptr || !jobs.canUseHands(pawn) || jobs.things().registry().all_of<Animal>(pawn)) {
            return;  // a rescuing animal carries the downed to bed but cannot tend
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        const size_t first = out.size();
        bool urgent = false;
        for (const auto [patient, health, pos] : reg.view<const Health, const Position>().each()) {
            if (pos.level != at.level || !medicalColonist(reg, patient) || !jobs.health().needsTending(patient) ||
                jobs.medicine()->careOf(patient) == MedicalCare::NoCare) {
                continue;
            }
            // Self-tending switched off: it waits for someone else (docs/design/gear-choice.md). On, it still tends only its
            // own wounds: an illness is left to bed rest and another doctor.
            if (const GearChoice* choice = reg.try_get<GearChoice>(patient);
                patient == pawn && ((choice != nullptr && !choice->selfTend) || !jobs.health().woundsNeedTending(pawn))) {
                continue;
            }
            const bool bleeds = jobs.health().urgentlyNeedsTending(patient);
            // One in a mental break walks about and can't be caught up with (a tend takes minutes in reach), so the doctors
            // would chase it for hours; it is tended when the break is over.
            const MentalBreaker* breaker = reg.try_get<MentalBreaker>(patient);
            if (breaker != nullptr && breaker->active) {
                continue;
            }
            if (urgent && !bleeds) {
                continue;
            }
            if (jobs.tooRiskyToReach(pawn, patient)) {
                continue;
            }
            if (bleeds && !urgent) {
                urgent = true;
                out.resize(first);  // the ones found so far are not urgent
            }
            out.push_back(WorkCandidate{JobTarget{patient, CellPos{}}, workGiverDistSq(at, pos), 0, 0, false, CellPos{}});
        }
    }

    bool makeJob(JobSystem& jobs, Entity /*pawn*/, const WorkCandidate& candidate, Job& out) override {
        const Entity patient = candidate.target.thing;
        if (!jobs.health().needsTending(patient)) {
            return false;
        }
        out = Job{};
        out.type = JobType::TendPatient;
        out.thing = patient;
        out.site = kNoEntity;  // tending never uses medicine (sneed 2026-12-07; medicine comes back with its own rules later)
        return true;
    }
};

// RepairLimbs (sneed 2026-12-04, docs/design/artificial-limbs.md): a colonist or prisoner with a damaged artificial limb,
// mended where it is by anyone in the Crafting work type: one's own limb any time, someone else's while it is down, in bed
// or standing about (a busy one is not chased round the map).
class RepairLimbsGiver final : public WorkGiver {
public:
    const char* task() const override { return "RepairLimbs"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const entt::registry& reg = jobs.things().registry();
        if (!jobs.canUseHands(pawn) || reg.all_of<Animal>(pawn)) {
            return;
        }
        const Position& at = reg.get<Position>(pawn);
        for (const auto [patient, health, pos] : reg.view<const Health, const Position>().each()) {
            if (health.added.empty() || pos.level != at.level || !medicalColonist(reg, patient) || jobs.health().repairable(patient).empty()) {
                continue;
            }
            const MentalBreaker* breaker = reg.try_get<MentalBreaker>(patient);
            if (breaker != nullptr && breaker->active) {
                continue;
            }
            if (patient != pawn && !health.downed && !jobs.lyingInBed(patient)) {
                const Worker* busy = reg.try_get<Worker>(patient);
                if (busy != nullptr && busy->job.type != JobType::None && busy->job.type != JobType::Wait) {
                    continue;
                }
            }
            out.push_back(WorkCandidate{JobTarget{patient, CellPos{}}, workGiverDistSq(at, pos), 0, 0, false, CellPos{}});
        }
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        if (jobs.health().repairable(candidate.target.thing).empty()) {
            return false;
        }
        out = Job{};
        out.type = JobType::RepairLimb;
        out.thing = candidate.target.thing;
        return true;
    }
};

// Rescue (WorkGiver_RescueDowned): a downed colonist that no bed holds goes to the best free bed.
class RescueGiver final : public WorkGiver {
public:
    const char* task() const override { return "Rescue"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        if (jobs.medicine() == nullptr) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        for (const auto [patient, health, pos] : reg.view<const Health, const Position>().each()) {
            if (patient == pawn || pos.level != at.level || !jobs.needsRescue(patient) || jobs.tooRiskyToReach(pawn, patient)) {
                continue;
            }
            out.push_back(WorkCandidate{JobTarget{patient, CellPos{}}, workGiverDistSq(at, pos), 0, 0, false, CellPos{}});
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const Entity patient = candidate.target.thing;
        Entity bed = kNoEntity;
        CellPos cell;
        if (!jobs.needsRescue(patient) || !jobs.findPatientBed(patient, pawn, false, bed, cell)) {
            return false;
        }
        out = Job{};
        out.type = JobType::Rescue;
        out.thing = patient;
        out.chair = bed;
        out.cell = cell;
        return true;
    }
};

// Operate (RimWorld's surgery bills, task H3, docs/design/surgery.md): a patient lying in bed with an operation planned that this
// pawn is skilled enough for and can fetch the part and a medicine for.
class OperateGiver final : public WorkGiver {
public:
    const char* task() const override { return "Operate"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        if (jobs.surgery() == nullptr || jobs.medicine() == nullptr || !jobs.canUseHands(pawn)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        for (const auto [patient, health, pos] : reg.view<const Health, const Position>().each()) {
            if (patient == pawn || pos.level != at.level || !medicalColonist(reg, patient) || !jobs.surgery()->pending(patient) ||
                !jobs.lyingInBed(patient)) {
                continue;
            }
            out.push_back(WorkCandidate{JobTarget{patient, CellPos{}}, workGiverDistSq(at, pos), 0, 0, false, CellPos{}});
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        return jobs.planOperation(pawn, candidate.target.thing, out);
    }
};

// A patient that isn't down goes to bed to heal: GoToMedicalBed only to a medical bed, RestToHeal to any bed.
class BedRestGiver : public WorkGiver {
public:
    explicit BedRestGiver(bool medicalOnly) : medicalOnly_(medicalOnly) {}

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const entt::registry& reg = jobs.things().registry();
        if (!reg.all_of<Health, Worker>(pawn) || reg.get<Health>(pawn).downed || !jobs.needsBedRest(pawn)) {
            return;
        }
        const Entity under = jobs.bedUnder(pawn);
        const CellPos here = cellOf(reg.get<Position>(pawn));
        if (under != kNoEntity && (!medicalOnly_ || jobs.isMedicalBed(under)) && !jobs.bedOccupied(here, pawn) &&
            !jobs.reservedByOther(JobTarget{kNoEntity, here}, pawn)) {
            // Already on a bed that will do: rest there. Not on top of whoever lies in it (it may only be walking over it).
            out.push_back(WorkCandidate{JobTarget{under, CellPos{}}, 0.0f, 0, 0, true, here});
            return;
        }
        Entity bed = kNoEntity;
        CellPos cell;
        if (jobs.findPatientBed(pawn, pawn, medicalOnly_, bed, cell)) {
            out.push_back(WorkCandidate{JobTarget{bed, CellPos{}}, workGiverDistSq(reg.get<Position>(pawn), reg.get<Position>(bed)),
                                        0, 0, true, cell});
        }
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        if (!jobs.needsBedRest(pawn) || jobs.fireNear(candidate.reach, JobSystem::kFireBedRadius, pawn)) {
            return false;  // not beside a fire (as for sleep, NeedJobs.cpp)
        }
        out = Job{};
        out.type = JobType::BedRest;
        out.thing = candidate.target.thing;
        out.cell = candidate.reach;
        return true;
    }

private:
    bool medicalOnly_;
};

class GoToMedicalBedGiver final : public BedRestGiver {
public:
    GoToMedicalBedGiver() : BedRestGiver(true) {}
    const char* task() const override { return "GoToMedicalBed"; }
};

class RestToHealGiver final : public BedRestGiver {
public:
    RestToHealGiver() : BedRestGiver(false) {}
    const char* task() const override { return "RestToHeal"; }
};

// Cleaning filth (RimWorld's WorkGiver_CleanFilth, in the Cleaning work type): any cell indoors with
// filth in it, in the home area (the fire system's, docs/design/fire.md), as in RimWorld. Filth outdoors is left.
class CleanFilthGiver final : public WorkGiver {
public:
    const char* task() const override { return "CleanFilth"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        Filth* filth = jobs.filth();
        Rooms* rooms = jobs.rooms();
        if (filth == nullptr || rooms == nullptr || filth->cellCount() == 0 || !jobs.canUseHands(pawn)) {
            return;
        }
        const Position& at = jobs.things().registry().get<Position>(pawn);
        for (const auto& [index, piles] : filth->all()) {
            (void)piles;
            const CellPos cell = jobs.map().cellAt(index);
            // Not what ended up inside a wall (soot, or a wall built over it): nobody can stand there, and a colonist kept
            // trying it every second, a quarter of a million times in one soak run.
            if (jobs.offLevel(cell.level, at.level) || !rooms->indoors(cell) || !jobs.map().walkable(cell)) {
                continue;
            }
            // A cave or a ruin across the map has a roof too, but it is not home.
            if (jobs.fire() != nullptr && !jobs.fire()->home(CellPos{cell.x, cell.y, 0})) {
                continue;
            }
            const float dx = static_cast<float>(cell.x) + 0.5f - at.x;
            const float dy = static_cast<float>(cell.y) + 0.5f - at.y;
            out.push_back(WorkCandidate{JobTarget{kNoEntity, cell}, dx * dx + dy * dy, 0, 0, false, CellPos{}});
        }
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        if (jobs.filth() == nullptr || !jobs.filth()->has(candidate.target.cell)) {
            return false;
        }
        out = Job{};
        out.type = JobType::CleanFilth;
        out.cell = candidate.target.cell;
        return true;
    }
};

// Firefighting (RimWorld's WorkGiver_FightFires, in the Firefighter work type): a fire inside the home area, or one under
// a burning colonist wherever it is. Colonists don't reserve fires, so several beat one out together.
class ExtinguishFiresGiver final : public WorkGiver {
public:
    const char* task() const override { return "ExtinguishFires"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        Fire* fire = jobs.fire();
        if (fire == nullptr || fire->count() == 0 || !jobs.canUseHands(pawn)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Map& map = jobs.map();
        const Position& at = reg.get<Position>(pawn);
        rescue_.clear();
        for (const auto [burning, burn, pos, colonist] : reg.view<const Burning, const Position, const Colonist>().each()) {
            (void)burn;
            (void)colonist;
            if (burning != pawn) {
                rescue_.push_back(map.index(cellOf(pos)));
            }
        }
        for (const auto& [index, state] : fire->all()) {
            (void)state;
            const CellPos cell = map.cellAt(index);
            if (jobs.offLevel(cell.level, at.level)) {
                continue;
            }
            if (!fire->home(cell) && std::find(rescue_.begin(), rescue_.end(), index) == rescue_.end()) {
                continue;
            }
            WorkCandidate candidate{JobTarget{kNoEntity, cell}, 0.0f, 0, 0, false, CellPos{}};
            const float dx = static_cast<float>(cell.x) + 0.5f - at.x;
            const float dy = static_cast<float>(cell.y) + 0.5f - at.y;
            candidate.distSq = dx * dx + dy * dy;
            if (!map.walkable(cell)) {
                // A burning wall or table: the pawn works from a cell beside it.
                const CellPos around[4] = {{cell.x, cell.y - 1, cell.level}, {cell.x + 1, cell.y, cell.level},
                                           {cell.x, cell.y + 1, cell.level}, {cell.x - 1, cell.y, cell.level}};
                bool found = false;
                for (const CellPos& n : around) {
                    if (map.walkable(n)) {
                        candidate.hasReach = true;
                        candidate.reach = n;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    continue;
                }
            }
            out.push_back(candidate);
        }
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        if (jobs.fire() == nullptr || !jobs.fire()->burning(candidate.target.cell)) {
            return false;
        }
        out = Job{};
        out.type = JobType::ExtinguishFire;
        out.cell = candidate.target.cell;
        return true;
    }

private:
    std::vector<int> rescue_;
};

// Fuel for buildings (RimWorld's WorkGiver_Refuel): a building that burns fuel and is low on it (or the
// player ordered a fill) gets the nearest stack of its fuel item, carried to a cell beside it
// (docs/design/fuel.md). One refueller at a time per building.
class RefuelGiver final : public WorkGiver {
public:
    const char* task() const override { return "Refuel"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        if (!jobs.canUseHands(pawn)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        reg.view<const Fuel, const Footprint, const Position>().each(
            [&](Entity building, const Fuel&, const Footprint& footprint, const Position& pos) {
                if (jobs.offLevel(pos.level, at.level) || reg.any_of<ConstructionSite, Unowned>(building) ||
                    reg.all_of<MarkedForDeconstruct>(building) || !jobs.fuel().wantsFuel(building) ||
                    jobs.deliveryReservedByOther(building, pawn)) {
                    return;
                }
                CellPos stand;
                if (!jobs.construction().workCell(footprint.rect(), cellOf(at), stand)) {
                    return;
                }
                out.push_back(WorkCandidate{JobTarget{building, CellPos{}}, workGiverDistSq(at, pos), 0, 0, true, stand});
            });
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const entt::registry& reg = jobs.things().registry();
        const Entity building = candidate.target.thing;
        const DefId item = jobs.fuel().specOf(building).item;
        const int room = jobs.fuel().roomFor(building);
        if (!item.valid() || room < 1 || jobs.deliveryReservedByOther(building, pawn)) {
            return false;
        }
        const Position& at = reg.get<Position>(pawn);
        const CellPos from = cellOf(at);
        Entity best = kNoEntity;
        float bestDist = 0.0f;
        reg.view<const Thing, const Position, const StackCount>().each(
            [&](Entity stack, const Thing& thing, const Position& pos, const StackCount&) {
                if (thing.def != item || jobs.offLevel(pos.level, at.level)) {
                    return;
                }
                const float dist = workGiverDistSq(at, pos);
                if (best != kNoEntity && (dist > bestDist || (dist == bestDist && stack > best))) {
                    return;
                }
                const JobTarget target{stack, CellPos{}};
                if (jobs.reservedByOther(target, pawn) || jobs.avoiding(pawn, target) || !jobs.canReach(from, cellOf(pos))) {
                    return;
                }
                best = stack;
                bestDist = dist;
            });
        if (best == kNoEntity) {
            return false;
        }
        out = Job{};
        out.type = JobType::Refuel;
        out.thing = best;
        out.site = building;
        out.cell = candidate.reach;
        out.count = std::min({room, jobs.carryLimit(pawn, item), reg.get<StackCount>(best).count});
        return out.count > 0;
    }
};

// Repairs and upgrades (task P4, docs/design/repair.md): a bench that repairs this giver's kind of gear (Weapons under
// Smithing, Apparel under Tailoring) gets the nearest marked piece of gear, or gun with a part ordered, that the
// pawn is skilled enough for and whose material (or part) lies near the bench; the gear is carried to a cell
// beside the bench. One worker at a time per bench.
class RepairGearGiver final : public WorkGiver {
public:
    RepairGearGiver(const char* task, const char* kind) : task_(task), kind_(kind) {}

    const char* task() const override { return task_; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const RepairSystem* repair = jobs.repair();
        const entt::registry& reg = jobs.things().registry();
        if (repair == nullptr || !jobs.canUseHands(pawn)) {
            return;
        }
        const auto marks = reg.view<const RepairMark>();
        const auto orders = reg.view<const FitOrder>();
        if (marks.begin() == marks.end() && orders.begin() == orders.end()) {
            return;
        }
        const Position& at = reg.get<Position>(pawn);
        reg.view<const Thing, const Footprint, const Position>().each(
            [&](Entity bench, const Thing& thing, const Footprint& footprint, const Position& pos) {
                if (jobs.offLevel(pos.level, at.level) || !repair->benchRepairs(thing.def, kind_) || reg.all_of<ConstructionSite>(bench) ||
                    reg.all_of<MarkedForDeconstruct>(bench) || !jobs.buildingRuns(bench) ||
                    jobs.deliveryReservedByOther(bench, pawn)) {
                    return;
                }
                CellPos stand;
                if (!jobs.construction().workCell(footprint.rect(), cellOf(at), stand)) {
                    return;
                }
                out.push_back(WorkCandidate{JobTarget{bench, CellPos{}}, workGiverDistSq(at, pos), 0, 0, true, stand});
            });
    }

    bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) override {
        const RepairSystem* repair = jobs.repair();
        const entt::registry& reg = jobs.things().registry();
        const Entity bench = candidate.target.thing;
        if (repair == nullptr || jobs.deliveryReservedByOther(bench, pawn)) {
            return false;
        }
        const Position& benchPos = reg.get<Position>(bench);
        const CellPos benchCell = cellOf(benchPos);
        const bool fits = repair->benchFits(reg.get<Thing>(bench).def);
        const Position& at = reg.get<Position>(pawn);
        const CellPos from = cellOf(at);
        const int skill = jobs.bills().skillLevel(pawn, repair->numbers().skill);
        const int cutLevel = jobs.bills().skillLevel(pawn, repair->numbers().costCutSkill);
        Entity best = kNoEntity;
        float bestDist = 0.0f;
        uint32_t bestBill = 0;
        const auto consider = [&](Entity item, const Thing& thing, const Position& pos) {
            if (jobs.offLevel(pos.level, at.level) || repair->kindOf(thing.def) != kind_) {
                return;
            }
            uint32_t bill = 0;
            bool ok = false;
            if (reg.all_of<RepairMark>(item) && skill >= repair->repairMinSkill()) {
                const RepairCost cost = repair->costOf(item, cutLevel);
                ok = cost.count > 0 && repair->stockNear(cost.material, benchCell, benchPos.level) >= cost.count;
            }
            if (!ok && fits) {
                if (const FitOrder* order = reg.try_get<FitOrder>(item)) {
                    const UpgradeSpec* spec = repair->upgrade(order->part);
                    if (spec != nullptr && skill >= spec->minSkill && repair->fitBlocker(item, order->part).empty() &&
                        repair->stockNear(order->part, benchCell, benchPos.level) >= 1) {
                        ok = true;
                        bill = order->part.value + 1;
                    }
                }
            }
            if (!ok) {
                return;
            }
            const float dist = workGiverDistSq(at, pos);
            if (best != kNoEntity && (dist > bestDist || (dist == bestDist && item > best))) {
                return;
            }
            const JobTarget target{item, CellPos{}};
            if (jobs.reservedByOther(target, pawn) || jobs.avoiding(pawn, target) || !jobs.canReach(from, cellOf(pos))) {
                return;
            }
            best = item;
            bestDist = dist;
            bestBill = bill;
        };
        reg.view<const Thing, const Position, const RepairMark>().each(
            [&](Entity item, const Thing& thing, const Position& pos) { consider(item, thing, pos); });
        reg.view<const Thing, const Position, const FitOrder>().each(
            [&](Entity item, const Thing& thing, const Position& pos, const FitOrder&) {
                if (!reg.all_of<RepairMark>(item)) {
                    consider(item, thing, pos);
                }
            });
        if (best == kNoEntity) {
            return false;
        }
        out = Job{};
        out.type = JobType::RepairGear;
        out.thing = best;
        out.site = bench;
        out.cell = candidate.reach;
        out.count = 1;
        out.bill = bestBill;
        return true;
    }

private:
    const char* task_;
    const char* kind_;
};

// Repairing (RimWorld's WorkGiver_Repair, in Construction): every damaged built building the player hasn't switched
// repair off for, nearest first, worked from a cell beside it. One colonist per building.
class RepairGiver final : public WorkGiver {
public:
    const char* task() const override { return "Repair"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        if (!jobs.canUseHands(pawn)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        reg.view<const HitPoints, const Footprint, const Position>().each(
            [&](Entity building, const HitPoints& hp, const Footprint& footprint, const Position& pos) {
                if (hp.current >= hp.max || jobs.offLevel(pos.level, at.level) || !jobs.wantsRepair(building) ||
                    jobs.reservedByOther(JobTarget{building, CellPos{}}, pawn)) {
                    return;
                }
                CellPos stand;
                if (!jobs.construction().workCell(footprint.rect(), cellOf(at), stand)) {
                    return;
                }
                out.push_back(WorkCandidate{JobTarget{building, CellPos{}}, workGiverDistSq(at, pos), 0, 0, true, stand});
            });
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        if (!jobs.wantsRepair(candidate.target.thing)) {
            return false;
        }
        out = Job{};
        out.type = JobType::RepairBuilding;
        out.thing = candidate.target.thing;
        out.cell = candidate.reach;
        return true;
    }
};

// Standing up (solids.md "Knocked over", in Construction): every knocked-over building the player marked Upright, nearest
// first, worked from a cell beside it. One colonist per building.
class UprightGiver final : public WorkGiver {
public:
    const char* task() const override { return "UprightBuildings"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        const entt::registry& reg = jobs.things().registry();
        if (jobs.topple() == nullptr || !jobs.canUseHands(pawn)) {
            return;
        }
        const auto marked = reg.view<const UprightMarked>();
        if (marked.begin() == marked.end()) {
            return;
        }
        const Position& at = reg.get<Position>(pawn);
        reg.view<const UprightMarked, const Footprint, const Position>().each(
            [&](Entity building, const UprightMarked&, const Footprint& footprint, const Position& pos) {
                if (jobs.offLevel(pos.level, at.level) || !jobs.wantsUpright(building) || jobs.reservedByOther(JobTarget{building, CellPos{}}, pawn)) {
                    return;
                }
                CellPos stand;
                if (!jobs.construction().workCell(footprint.rect(), cellOf(at), stand)) {
                    return;
                }
                out.push_back(WorkCandidate{JobTarget{building, CellPos{}}, workGiverDistSq(at, pos), 0, 0, true, stand});
            });
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        if (!jobs.wantsUpright(candidate.target.thing)) {
            return false;
        }
        out = Job{};
        out.type = JobType::UprightBuilding;
        out.thing = candidate.target.thing;
        out.cell = candidate.reach;
        return true;
    }
};

// Moving (RimWorld's reinstall, in Construction): every building the player ordered moved, nearest first, uninstalled
// from a cell beside it. One colonist per building.
class MoveBuildingsGiver final : public WorkGiver {
public:
    const char* task() const override { return "MoveBuildings"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        if (!jobs.canUseHands(pawn)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        reg.view<const MovePlan, const Footprint, const Position>().each(
            [&](Entity building, const MovePlan&, const Footprint& footprint, const Position& pos) {
                if (jobs.offLevel(pos.level, at.level) || jobs.reservedByOther(JobTarget{building, CellPos{}}, pawn)) {
                    return;
                }
                CellPos stand;
                if (!jobs.construction().workCell(footprint.rect(), cellOf(at), stand)) {
                    return;
                }
                out.push_back(WorkCandidate{JobTarget{building, CellPos{}}, workGiverDistSq(at, pos), 0, 0, true, stand});
            });
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        const entt::registry& reg = jobs.things().registry();
        const MovePlan* plan = reg.try_get<MovePlan>(candidate.target.thing);
        if (plan == nullptr || !jobs.whyNotMove(candidate.target.thing, plan->to, plan->rot).empty()) {
            return false;
        }
        out = Job{};
        out.type = JobType::MoveBuilding;
        out.thing = candidate.target.thing;
        out.cell = candidate.reach;
        return true;
    }
};

// Rearming (RimWorld's WorkGiver_RearmTraps, in Construction): every sprung trap that can be used again, nearest first.
// One colonist per trap.
class RearmTrapsGiver final : public WorkGiver {
public:
    const char* task() const override { return "RearmTraps"; }

    void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) override {
        DefenseSystem* defense = jobs.defense();
        if (defense == nullptr || !jobs.canUseHands(pawn)) {
            return;
        }
        const entt::registry& reg = jobs.things().registry();
        const Position& at = reg.get<Position>(pawn);
        reg.view<const Trap, const Position>().each([&](Entity trap, const Trap& state, const Position& pos) {
            if (!state.sprung || jobs.offLevel(pos.level, at.level) || !defense->needsRearm(trap) || jobs.reservedByOther(JobTarget{trap, CellPos{}}, pawn)) {
                return;
            }
            out.push_back(WorkCandidate{JobTarget{trap, CellPos{}}, workGiverDistSq(at, pos), 0, 0, false, CellPos{}});
        });
    }

    bool makeJob(JobSystem& jobs, Entity, const WorkCandidate& candidate, Job& out) override {
        const Entity trap = candidate.target.thing;
        if (jobs.defense() == nullptr || !jobs.defense()->needsRearm(trap)) {
            return false;
        }
        out = Job{};
        out.type = JobType::RearmTrap;
        out.thing = trap;
        out.cell = cellOf(jobs.things().registry().get<Position>(trap));
        return true;
    }
};

}  // namespace

bool makeHaulJob(JobSystem& jobs, Entity pawn, Entity item, Job& out) {
    const entt::registry& reg = jobs.things().registry();
    const DefId def = reg.get<Thing>(item).def;
    const CellPos from = cellOf(reg.get<Position>(item));
    CellPos cell;
    // A product made for a stockpile goes there when it can, else to the best one as any item would.
    const StoreIn* store = reg.try_get<StoreIn>(item);
    const bool toZone = store != nullptr && jobs.zones().zoneAt(from) != store->zone &&
                        jobs.findStorageCellIn(store->zone, def, from, pawn, cell);
    if (!toZone && !jobs.findStorageCell(def, from, jobs.storedPriority(item), pawn, cell)) {
        return false;
    }
    if (jobs.areas() != nullptr && !jobs.areas()->allowsWork(pawn, cell)) {
        return false;  // a pawn limited to an area hauls only into it
    }
    out = Job{};
    out.type = JobType::HaulToCell;
    out.thing = item;
    out.cell = cell;
    out.count = std::min({reg.get<StackCount>(item).count, jobs.carryLimit(pawn, def), jobs.roomFor(def, cell)});
    return out.count > 0;
}

std::vector<std::unique_ptr<WorkGiver>> makeWorkGivers() {
    std::vector<std::unique_ptr<WorkGiver>> givers;
    givers.push_back(std::make_unique<HaulToStockpileGiver>());
    givers.push_back(std::make_unique<ConstructDeliverGiver>());
    givers.push_back(std::make_unique<ConstructFinishGiver>());
    givers.push_back(std::make_unique<ConstructArtGiver>());
    givers.push_back(std::make_unique<DeconstructGiver>());
    givers.push_back(std::make_unique<RemoveFloorGiver>());
    givers.push_back(std::make_unique<WindowGiver>());
    givers.push_back(std::make_unique<MineGiver>());
    givers.push_back(std::make_unique<CutOrHarvestPlantsGiver>());
    givers.push_back(std::make_unique<HarvestCropsGiver>());
    givers.push_back(std::make_unique<SowCropsGiver>());
    for (const char* task :
         {"DoBillsCookStove", "DoBillsButcher", "DoBillsSmithy", "DoBillsTailor", "DoBillsCraftingSpot", "DoBillsStonecut", "DoBillsSmelt",
          "DoBillsCremate", "DoBillsDrugLab", "DoBillsBrew", "DoBillsRefine"}) {
        givers.push_back(std::make_unique<DoBillsGiver>(task));
    }
    givers.push_back(std::make_unique<ResearchGiver>());
    givers.push_back(std::make_unique<DeepWorkGiver>("ScanDeep", DeepWorkKind::Scan));
    givers.push_back(std::make_unique<DeepWorkGiver>("DrillDeep", DeepWorkKind::Drill));
    givers.push_back(std::make_unique<CleanFilthGiver>());
    givers.push_back(std::make_unique<TendPatientsGiver>());
    givers.push_back(std::make_unique<RepairLimbsGiver>());
    givers.push_back(std::make_unique<RescueGiver>());
    givers.push_back(std::make_unique<OperateGiver>());
    givers.push_back(std::make_unique<GoToMedicalBedGiver>());
    givers.push_back(std::make_unique<RestToHealGiver>());
    givers.push_back(std::make_unique<ExtinguishFiresGiver>());
    givers.push_back(std::make_unique<RearmTrapsGiver>());
    givers.push_back(std::make_unique<UprightGiver>());
    givers.push_back(std::make_unique<RepairGiver>());
    givers.push_back(std::make_unique<MoveBuildingsGiver>());
    givers.push_back(std::make_unique<StripGiver>());
    addHusbandryWorkGivers(givers);
    addHuntWorkGivers(givers);
    addPrisonerWorkGivers(givers);
    addAttendantWorkGivers(givers);
    givers.push_back(std::make_unique<RefuelGiver>());
    addPodWorkGivers(givers);
    addEarthWorkGivers(givers);
    addRoofWorkGivers(givers);
    addFacilityWorkGivers(givers);
    addBurialWorkGivers(givers);
    addGatherPrepGivers(givers);
    addWireWorkGivers(givers);
    addWaterWorkGivers(givers);
    addPoolWorkGivers(givers);
    givers.push_back(std::make_unique<RepairGearGiver>("RepairWeapons", "Weapons"));
    givers.push_back(std::make_unique<RepairGearGiver>("RepairApparel", "Apparel"));
    return givers;
}

}  // namespace colony
