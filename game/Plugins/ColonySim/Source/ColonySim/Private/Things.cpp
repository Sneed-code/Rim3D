#include "ColonySim/Things.h"

#include "ColonySim/Fishing.h"
#include "ColonySim/Landings.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Artillery.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Doors.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Pools.h"
#include "ColonySim/Power.h"
#include "ColonySim/Towns.h"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace colony {

bool thingNeedsHaulMark(const Def& def) {
    return def.flag("designateHaulable", false);
}

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr const char* kThingDefKind = "Things";

// Colonists jog at about 4 m/s (game design doc), in real seconds at 1x. Used only when a pawn
// def has no stats.moveSpeed.
constexpr float kThingFallbackJogSpeed = 4.0f;

bool thingCategoryFromDef(const Def& def, ThingCategory& out) {
    const std::string category = def.text("category");
    if (category == "Item") {
        out = ThingCategory::Item;
    } else if (category == "Building") {
        out = ThingCategory::Building;
    } else if (category == "Pawn") {
        out = ThingCategory::Pawn;
    } else {
        return false;
    }
    return true;
}

Position thingCellCentre(CellPos c) {
    return Position{static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, c.level};
}

uint64_t thingCellKey(CellPos c) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(c.level)) << 48) |
           (static_cast<uint64_t>(static_cast<uint32_t>(c.y) & 0xFFFFFFu) << 24) |
           static_cast<uint64_t>(static_cast<uint32_t>(c.x) & 0xFFFFFFu);
}

const std::vector<Entity>& thingNoItems() {
    static const std::vector<Entity> none;
    return none;
}

}  // namespace

std::vector<LevelLink> levelLinksOf(const CellRect& rect, Rot4 rot, Entity building, float speedFactor) {
    std::vector<LevelLink> out;
    if (rect.level + 1 >= Map::kLevels) {
        return out;
    }
    const bool alongY = rot == Rot4::North || rot == Rot4::South;
    const int width = alongY ? rect.sizeX : rect.sizeY;
    const int run = alongY ? rect.sizeY : rect.sizeX;
    const float flat = static_cast<float>(run + 1);
    const float length = std::sqrt(flat * flat + Map::kLevelHeightM * Map::kLevelHeightM);
    for (int k = 0; k < width; ++k) {
        LevelLink link;
        link.building = building;
        link.length = length;
        link.speedFactor = speedFactor;
        const int maxX = rect.minX + rect.sizeX - 1;
        const int maxY = rect.minY + rect.sizeY - 1;
        switch (rot) {
            case Rot4::North:
                link.low = CellPos{rect.minX + k, rect.minY - 1, rect.level};
                link.high = CellPos{rect.minX + k, maxY + 1, rect.level + 1};
                break;
            case Rot4::South:
                link.low = CellPos{rect.minX + k, maxY + 1, rect.level};
                link.high = CellPos{rect.minX + k, rect.minY - 1, rect.level + 1};
                break;
            case Rot4::East:
                link.low = CellPos{rect.minX - 1, rect.minY + k, rect.level};
                link.high = CellPos{maxX + 1, rect.minY + k, rect.level + 1};
                break;
            case Rot4::West:
                link.low = CellPos{maxX + 1, rect.minY + k, rect.level};
                link.high = CellPos{rect.minX - 1, rect.minY + k, rect.level + 1};
                break;
        }
        out.push_back(link);
    }
    return out;
}

void Things::linkLevels(Entity thing) {
    const Footprint* footprint = registry_.try_get<Footprint>(thing);
    const Def& def = defs_->get(registry_.get<Thing>(thing).def);
    if (footprint == nullptr || !def.has("building.climb")) {
        return;
    }
    const float speed = static_cast<float>(def.number("building.climb.speedFactor", 1.0));
    for (const LevelLink& link : levelLinksOf(footprint->rect(), footprint->rotation, thing, speed)) {
        map_.addLevelLink(link);
    }
}

Things::Things(Map& map, std::shared_ptr<const DefDatabase> defs) : map_(map), defs_(std::move(defs)) {}

Entity Things::spawn(DefId def, CellPos cell, int stackCount, Rot4 rot) {
    const Entity thing = make(def, stackCount);
    if (thing == kNoEntity) {
        return kNoEntity;
    }
    if (!spawnAt(thing, cell, rot)) {
        registry_.destroy(thing);
        return kNoEntity;
    }
    return thing;
}

Entity Things::spawn(const std::string& defName, CellPos cell, int stackCount, Rot4 rot) {
    return spawn(defs_->idOf(kThingDefKind, defName), cell, stackCount, rot);
}

Entity Things::make(DefId defId, int stackCount) {
    if (!defId.valid() || defId.value >= defs_->size()) {
        return kNoEntity;
    }
    const Def& def = defs_->get(defId);
    ThingCategory category = ThingCategory::Item;
    if (def.kind() != kThingDefKind || !thingCategoryFromDef(def, category)) {
        return kNoEntity;
    }

    const Entity thing = registry_.create();
    registry_.emplace<Thing>(thing, Thing{defId, category});
    if (category != ThingCategory::Pawn && def.has("stats.maxHitPoints")) {
        const int hp = static_cast<int>(def.integer("stats.maxHitPoints"));
        registry_.emplace<HitPoints>(thing, HitPoints{hp, hp});
    }
    switch (category) {
        case ThingCategory::Item: {
            if (thingHasSpoilage(def)) {
                registry_.emplace<Spoilage>(thing);
            }
            const int limit = std::max(1, static_cast<int>(def.integer("stackLimit", 1)));
            registry_.emplace<StackCount>(thing, StackCount{std::clamp(stackCount, 1, limit)});
            break;
        }
        case ThingCategory::Building: {
            Footprint footprint;
            footprint.sizeX = std::max(1, static_cast<int>(def.numberAt("size", 0, 1.0)));
            footprint.sizeY = std::max(1, static_cast<int>(def.numberAt("size", 1, 1.0)));
            footprint.isDoor = def.text("thingClass") == "Building_Door" || def.flag("building.barrier");
            footprint.blocksMovement = !footprint.isDoor && def.text("passability") == "Impassable";
            footprint.obstacleDm = obstacleFromFill(def.number("fillPercent"));
            registry_.emplace<Footprint>(thing, footprint);
            if (footprint.isDoor) {
                registry_.emplace<Door>(thing);  // closed (Doors.h)
            }
            if (def.flag("building.bed")) {
                registry_.emplace<Bed>(thing);  // who sleeps in it (Needs.h)
            }
            if (def.has("power")) {
                registry_.emplace<PowerPart>(thing);  // switch, output, charge (Power.h)
            }
            if (def.has("turret")) {
                registry_.emplace<Turret>(thing);  // Defense.h
            }
            if (def.has("artillery")) {
                registry_.emplace<Artillery>(thing);  // Artillery.h
            }
            if (def.has("facility")) {
                registry_.emplace<Facility>(thing);  // graves, pods, the workshop (Facilities.h)
            }
            if (def.has("oil.role")) {
                registry_.emplace<OilPart>(thing);  // pipes, pump jacks, tanks (Oil.h)
            }
            if (def.has("fishTrap")) {
                registry_.emplace<TrapCatch>(thing);  // Fishing.h
            }

            if (def.flag("building.dugPool")) {
                registry_.emplace<PoolPart>(thing);  // Pools.h
            }
            if (def.has("trap")) {
                registry_.emplace<Trap>(thing);
            }
            if (const FuelSpec fuelSpec = readFuelSpec(*defs_, def); fuelSpec.present) {
                registry_.emplace<Fuel>(thing, Fuel{fuelSpec.capacity * fuelSpec.initial, def.flag("fuel.autoRefuel", true)});  // Fuel.h
            }
            break;
        }
        case ThingCategory::Pawn: {
            const double fallback = kThingFallbackJogSpeed / static_cast<double>(kStepsPerRealSecondAt1x);
            Mover mover;
            mover.metresPerStep = static_cast<float>(def.number("stats.moveSpeed", fallback));
            registry_.emplace<Mover>(thing, std::move(mover));
            registry_.emplace<Posture>(thing);
            if (def.has("race.body")) {
                registry_.emplace<Health>(thing);
            }
            if (def.text("race.intelligence") == "Animal") {
                registry_.emplace<Animal>(thing, makeAnimalFor(def));  // Animals.h
            }
            break;
        }
    }
    return thing;
}

void Things::placeFootprint(Entity thing, const CellRect& rect, const Footprint& footprint) {
    const Def* def = buildingDef(thing);
    if (def != nullptr && bridgeKindOf(*def) != BridgeKind::None && rect.level == 0) {
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                map_.setDeck(CellPos{x, y, 0});
            }
        }
    }
    const Passage passage = footprint.blocksMovement ? Passage::Blocked
                            : footprint.isDoor       ? Passage::Door
                                                     : Passage::Open;
    // A fence or fence gate: animals can't cross it (docs/design/husbandry.md, Fences). From the def, so a loaded game has it too.
    const Thing* t = registry_.try_get<Thing>(thing);
    const Def* fenceDef = t != nullptr && t->def.valid() ? &defs_->get(t->def) : nullptr;
    const int fence = fenceDef == nullptr || !fenceDef->flag("building.fence") ? 0 : fenceDef->flag("building.gate") ? 2 : 1;
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            map_.setBuilding(CellPos{x, y, rect.level}, thing, passage, footprint.obstacleDm);
            map_.setFence(CellPos{x, y, rect.level}, fence);
        }
    }
    // A solid building's floor and ramp people walk on (`walkOn.cells`, Landings.h: a landing pod's ramp and inside).
    if (fenceDef != nullptr && passage == Passage::Blocked && fenceDef->count("walkOn.cells") > 0) {
        for (int ly = 0; ly < footprint.sizeY; ++ly) {
            for (int lx = 0; lx < footprint.sizeX; ++lx) {
                if (walkOnCell(*fenceDef, lx, ly)) {
                    const CellPos c = footprintCell(rect, footprint.sizeX, footprint.sizeY, footprint.rotation, lx, ly);
                    if (rect.contains(c)) {
                        map_.setBuilding(c, thing, Passage::Open, 0);
                    }
                }
            }
        }
    }
}

GroundFit groundFitOf(const Def& d) {
    const std::string fit = d.text("building.groundFit");
    if (fit == "Conform") {
        return GroundFit::Conform;
    }
    if (fit == "Flat") {
        return GroundFit::Flat;
    }
    if (fit == "Level") {
        return GroundFit::Level;
    }
    const std::string category = d.text("designationCategory");
    return category.empty() || category == "Structure" ? GroundFit::Level : GroundFit::Flat;
}

constexpr float kJettyDeepestM = 5.0f;

BridgeKind bridgeKindOf(const Def& d) {
    const std::string kind = d.text("building.bridge");
    if (kind == "Light") {
        return BridgeKind::Light;
    }
    if (kind == "Heavy") {
        return BridgeKind::Heavy;
    }
    if (kind == "Ancient") {
        return BridgeKind::Ancient;
    }
    if (kind == "Jetty") {
        return BridgeKind::Jetty;
    }
    return BridgeKind::None;
}

bool standsOnWater(const Def& d) {
    return d.flag("building.onFlowingWater") || bridgeKindOf(d) != BridgeKind::None;
}

bool buildingFitsCell(const Map& map, const Def& d, CellPos c) {
    if (!map.inBounds(c)) {
        return false;
    }
    const BridgeKind bridge = bridgeKindOf(d);
    if (bridge == BridgeKind::Jetty) {  // on piles: any water they reach the bottom of
        return map.bridgeable(c, true, true) &&
               map.fixedWaterDepthAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f) <= kJettyDeepestM;
    }
    if (bridge != BridgeKind::None) {
        return map.bridgeable(c, bridge != BridgeKind::Light, bridge == BridgeKind::Ancient);
    }
    if (c.level > 0 && map.terrain(c) == Terrain::Air && d.flag("building.holdsRoof") && d.has("visual.link")) {
        // A wall's upper storey stands on the wall under it (Construction::stackedWall), or on the door put in that wall.
        const CellPos under{c.x, c.y, c.level - 1};
        return map.buildingAt(under) != kNoEntity && map.passage(under) != Passage::Open;
    }
    return map.groundBuildable(c, d.flag("building.onFlowingWater"));
}

const Def* Things::buildingDef(Entity thing) const {
    const Thing* t = registry_.try_get<Thing>(thing);
    return t != nullptr && t->def.valid() ? &defs_->get(t->def) : nullptr;
}

bool Things::standsOnFlowingWater(Entity thing) const {
    const Thing* t = registry_.try_get<Thing>(thing);
    return t != nullptr && t->def.valid() && defs_->get(t->def).flag("building.onFlowingWater");
}

bool Things::spawnAt(Entity thing, CellPos cell, Rot4 rot) {
    if (!registry_.valid(thing) || registry_.all_of<Position>(thing)) {
        return false;
    }
    Footprint* footprint = registry_.try_get<Footprint>(thing);
    if (footprint == nullptr) {
        if (!map_.inBounds(cell) || !map_.groundWalkable(cell)) {
            return false;
        }
        registry_.emplace<Position>(thing, thingCellCentre(cell));
        if (registry_.all_of<StackCount>(thing)) {
            indexItem(thing, cell, true);
        }
        report(EventType::ThingSpawned, thing, cell);
        return true;
    }

    const CellRect rect = footprintRect(cell, footprint->sizeX, footprint->sizeY, rot);
    const Def* placedDef = buildingDef(thing);
    const bool onWater = placedDef != nullptr && standsOnWater(*placedDef);
    const auto thingCellFits = [&](CellPos c) {
        return placedDef != nullptr ? buildingFitsCell(map_, *placedDef, c) : map_.inBounds(c) && map_.groundWalkable(c);
    };
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, rect.level};
            if (!thingCellFits(c) || map_.buildingAt(c) != kNoEntity) {
                return false;
            }
        }
    }
    footprint->origin = cell;
    footprint->rotation = rot;
    placeFootprint(thing, rect, *footprint);
    linkLevels(thing);
    attachSolid(thing);
    const Thing* built = registry_.try_get<Thing>(thing);
    const bool conform = built != nullptr && built->def.valid() && groundFitOf(defs_->get(built->def)) == GroundFit::Conform;
    if (!onWater && !conform) {
        map_.levelGround(rect);  // a building stands on level ground (docs/design/levelling.md); nothing upstairs
    }
    registry_.emplace<Position>(thing, Position{static_cast<float>(rect.minX) + 0.5f * static_cast<float>(rect.sizeX),
                                                static_cast<float>(rect.minY) + 0.5f * static_cast<float>(rect.sizeY),
                                                rect.level});
    report(EventType::ThingSpawned, thing, cell);
    return true;
}

bool Things::relink(Entity thing) {
    if (!registry_.valid(thing) || !registry_.all_of<Position>(thing)) {
        return false;
    }
    const Footprint* footprint = registry_.try_get<Footprint>(thing);
    if (footprint == nullptr) {
        if (registry_.all_of<StackCount>(thing)) {
            indexItem(thing, cellOf(registry_.get<Position>(thing)), true);
        }
        return true;
    }
    const CellRect rect = footprint->rect();
    const Def* placedDef = buildingDef(thing);
    const auto thingCellFits = [&](CellPos c) {
        return placedDef != nullptr ? buildingFitsCell(map_, *placedDef, c) : map_.inBounds(c) && map_.groundWalkable(c);
    };
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            const CellPos c{x, y, rect.level};
            if (!thingCellFits(c) || map_.buildingAt(c) != kNoEntity) {
                return false;
            }
        }
    }
    placeFootprint(thing, rect, *footprint);
    linkLevels(thing);
    attachSolid(thing);
    return true;
}

void Things::despawn(Entity thing) {
    if (!spawned(thing)) {
        return;
    }
    if (const Footprint* footprint = registry_.try_get<Footprint>(thing)) {
        const CellRect rect = footprint->rect();
        for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
            for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
                map_.clearBuilding(CellPos{x, y, rect.level});
                map_.clearDeck(CellPos{x, y, rect.level});  // a bridge's deck goes with it (nothing else has one)
            }
        }
        map_.removeLevelLinks(thing);
        map_.solids().clear(thing, map_);
    }
    if (registry_.all_of<StackCount>(thing)) {
        indexItem(thing, cellOf(registry_.get<Position>(thing)), false);
    }
    const CellPos was = cellOf(registry_.get<Position>(thing));
    registry_.remove<Position>(thing);
    report(EventType::ThingDespawned, thing, was);  // the cell it left (a building's origin cell, an item's own)
}

const SolidShape& Things::solidShape(DefId def) const {
    static const SolidShape none;
    if (!def.valid() || def.value >= defs_->size()) {
        return none;
    }
    if (solidShapes_.size() < defs_->size()) {
        solidShapes_.resize(defs_->size());
        solidShapeMade_.resize(defs_->size(), 0);
    }
    if (solidShapeMade_[def.value] == 0) {
        solidShapes_[def.value] = solidShapeOf(*defs_, defs_->get(def));
        solidShapeMade_[def.value] = 1;
    }
    return solidShapes_[def.value];
}

bool Things::solidHullsOnMap(Entity thing, const Toppled* lying, std::vector<std::vector<float>>& hulls, float& cx, float& cy) const {
    hulls.clear();
    const Footprint* footprint = registry_.try_get<Footprint>(thing);
    const Thing* t = registry_.try_get<Thing>(thing);
    if (footprint == nullptr || t == nullptr) {
        return false;
    }
    const SolidShape& shape = solidShape(t->def);
    if (shape.hulls.empty()) {
        return false;
    }
    const CellRect rect = footprint->rect();
    cx = static_cast<float>(rect.minX) + 0.5f * static_cast<float>(rect.sizeX);
    cy = static_cast<float>(rect.minY) + 0.5f * static_cast<float>(rect.sizeY);
    hulls.reserve(shape.hulls.size());
    for (const SolidHull& hull : shape.hulls) {
        std::vector<float> placed(hull.xyz.begin(), hull.xyz.end());
        for (size_t i = 0; i + 2 < placed.size(); i += 3) {
            // Turned as Unreal turns the model (BuildingSubsystem: yaw 90 per quarter, +x towards +y), then put at the centre.
            const float lx = placed[i];
            const float ly = placed[i + 1];
            float x = lx;
            float y = ly;
            switch (footprint->rotation) {
                case Rot4::East: x = -ly; y = lx; break;
                case Rot4::South: x = -lx; y = -ly; break;
                case Rot4::West: x = ly; y = -lx; break;
                case Rot4::North: break;
            }
            x += cx;
            y += cy;
            float z = placed[i + 2];
            if (lying != nullptr) {
                solidToppleTurn(*lying, cx, cy, x, y, z);
            }
            placed[i] = x;
            placed[i + 1] = y;
            placed[i + 2] = z;
        }
        hulls.push_back(std::move(placed));
    }
    return true;
}

std::vector<SolidPlate> Things::solidPlatesOnMap(Entity thing, const Toppled* lying) const {
    std::vector<SolidPlate> plates;
    std::vector<std::vector<float>> hulls;
    float cx = 0.0f;
    float cy = 0.0f;
    if (!solidHullsOnMap(thing, lying, hulls, cx, cy)) {
        return plates;
    }
    const int level = registry_.get<Footprint>(thing).rect().level;
    for (const std::vector<float>& hull : hulls) {
        SolidPlate plate;
        if (solidPlateFromPoints(hull.data(), hull.size() / 3, plate)) {
            plate.level = static_cast<int8_t>(level);
            plates.push_back(plate);
        }
    }
    return plates;
}

void Things::attachSolid(Entity thing) {
    std::vector<SolidPlate> plates = solidPlatesOnMap(thing, registry_.try_get<Toppled>(thing));
    if (plates.empty() && map_.solids().platesOf(thing).empty()) {
        return;
    }
    map_.solids().set(thing, std::move(plates), map_);
}

void Things::indexItem(Entity thing, CellPos cell, bool add) {
    ++itemChanges_;
    const uint64_t key = thingCellKey(cell);
    if (add) {
        std::vector<Entity>& list = itemsAt_[key];
        list.insert(std::lower_bound(list.begin(), list.end(), thing), thing);
        return;
    }
    const auto it = itemsAt_.find(key);
    if (it == itemsAt_.end()) {
        return;
    }
    std::vector<Entity>& list = it->second;
    list.erase(std::remove(list.begin(), list.end(), thing), list.end());
    if (list.empty()) {
        itemsAt_.erase(it);
    }
}

const std::vector<Entity>& Things::itemsAt(CellPos cell) const {
    const auto it = itemsAt_.find(thingCellKey(cell));
    return it == itemsAt_.end() ? thingNoItems() : it->second;
}

Entity Things::splitOff(Entity item, int count) {
    StackCount* stack = registry_.valid(item) ? registry_.try_get<StackCount>(item) : nullptr;
    if (stack == nullptr || count <= 0 || count >= stack->count) {
        return kNoEntity;
    }
    const Entity part = make(registry_.get<Thing>(item).def, count);
    if (part == kNoEntity) {
        return kNoEntity;
    }
    registry_.get<StackCount>(item).count -= count;  // `stack` may have moved: make() added a StackCount
    if (const HitPoints* hp = registry_.try_get<HitPoints>(item)) {
        registry_.emplace_or_replace<HitPoints>(part, *hp);
    }
    if (const Spoilage* spoilage = registry_.try_get<Spoilage>(item)) {
        registry_.emplace_or_replace<Spoilage>(part, *spoilage);
    }
    return part;
}

void Things::addToStack(Entity into, Entity from, int count) {
    StackCount& stack = registry_.get<StackCount>(into);
    Spoilage* a = registry_.try_get<Spoilage>(into);
    const Spoilage* b = registry_.try_get<Spoilage>(from);
    if (a != nullptr && b != nullptr && count > 0) {
        const float have = static_cast<float>(stack.count);
        const float put = static_cast<float>(count);
        a->rot = (a->rot * have + b->rot * put) / (have + put);
        a->decay = std::max(a->decay, b->decay);
        a->poisoned = a->poisoned || b->poisoned;
        std::vector<DefId> joined;
        std::set_union(a->ingredients.begin(), a->ingredients.end(), b->ingredients.begin(), b->ingredients.end(),
                       std::back_inserter(joined), [](DefId x, DefId y) { return x.value < y.value; });
        a->ingredients = std::move(joined);
    }
    stack.count += count;
}

bool thingHasSpoilage(const Def& def) {
    return def.text("category") == "Item" &&
           (thingRotDays(def) > 0.0 || def.number("stats.deteriorationRate") > 0.0 || def.text("ingestible.foodType") == "Meal");
}

double thingRotDays(const Def& def) {
    for (size_t i = 0, n = def.count("comps"); i < n; ++i) {
        const std::string path = "comps." + std::to_string(i);
        if (def.text((path + ".type").c_str()) == "Rottable") {
            return def.number((path + ".daysToRotStart").c_str());
        }
    }
    return 0.0;
}

void Things::destroy(Entity thing) {
    if (!registry_.valid(thing)) {
        return;
    }
    // What a pawn still wears, holds or has in its bag goes with it: nothing may be left owned by a pawn that is
    // gone (such a game could not be loaded again). Whoever wants it to stay drops it first (CombatSystem::dropGear).
    if (const Gear* gear = registry_.try_get<Gear>(thing)) {
        std::vector<Entity> items = gear->apparel;
        items.insert(items.end(), gear->stowed.begin(), gear->stowed.end());
        items.insert(items.end(), gear->inventory.begin(), gear->inventory.end());
        items.push_back(gear->weapon);
        registry_.remove<Gear>(thing);
        for (const Entity item : items) {
            const EquippedBy* by = registry_.valid(item) ? registry_.try_get<EquippedBy>(item) : nullptr;
            if (by != nullptr && by->pawn == thing) {
                destroy(item);
            }
        }
    }
    if (townsLoss_ && registry_.all_of<TownOwned>(thing)) {
        townsLoss_(thing);
    }
    despawn(thing);
    report(EventType::ThingDestroyed, thing);
    registry_.destroy(thing);
}

bool Things::holeInstead(Entity building) {
    if (!registry_.valid(building) || !registry_.all_of<Thing, Footprint>(building) || registry_.all_of<ConstructionSite>(building) ||
        !defs_->get(registry_.get<Thing>(building).def).flag("building.holeWhenBroken")) {
        return false;
    }
    if (HitPoints* hp = registry_.try_get<HitPoints>(building)) {
        hp->current = std::max(hp->current, 0);
    }
    return true;
}

bool Things::holed(Entity building) const {
    if (!registry_.valid(building) || !registry_.all_of<Thing>(building) || registry_.all_of<ConstructionSite>(building)) {
        return false;
    }
    const HitPoints* hp = registry_.try_get<HitPoints>(building);
    return hp != nullptr && hp->current <= 0 && defs_->get(registry_.get<Thing>(building).def).flag("building.holeWhenBroken");
}

void Things::report(EventType type, Entity thing, CellPos cell) {
    if (events_ == nullptr) {
        return;
    }
    Event event;
    event.type = type;
    event.thing = thing;
    event.def = registry_.get<Thing>(thing).def;
    event.cell = cell;
    events_->push_back(std::move(event));
}

size_t Things::count() const {
    return registry_.view<const Thing>().size();
}

}  // namespace colony
