#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Map.h"
#include "ColonySim/Solids.h"

#include <algorithm>
#include <entt/entity/registry.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace colony {

class Map;

// Things are pawns, items and buildings: entities in an EnTT registry, each made from a def of
// kind "Things" plus components. See docs/design/things.md.
//
// Unreal does not include this header: it reads things through the sim's snapshot and events
// (docs/design/bridge.md).

// Every thing has one.
struct Thing {
    DefId def;
    ThingCategory category = ThingCategory::Item;
};

// Where a spawned thing is, in metres on a level: the centre of its cell (items), of its
// footprint (buildings), or anywhere (pawns, which move continuously). Height comes from the
// map. A thing without a Position is not on the map, e.g. an item being carried.
struct Position {
    float x = 0.0f;
    float y = 0.0f;
    int level = 0;
};

inline CellPos cellOf(const Position& p) {
    return CellPos{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), p.level};
}

// How a building meets sloped ground (docs/design/earthworks.md), the def's `building.groundFit`:
// Level digs or fills its footprint flat (walls, doors; the default for Structure and for buildings
// with no designation category), Flat does the same but can't be planned on ground steeper than
// kFlatMaxRiseM (furniture, benches, turrets: every other category), Conform leaves the ground as it
// is and leans with it (sandbags, barricades, traps).
enum class GroundFit : uint8_t { Level, Flat, Conform };
inline constexpr float kFlatMaxRiseM = 0.25f;
COLONY_API GroundFit groundFitOf(const Def& d);

// Bridges (docs/design/roads-bridges.md), the def's `building.bridge`: Light (a wooden bridge: shallow water,
// marsh, mud), Heavy (a steel heavy bridge: those and a river's deep water) or Ancient (the old bridges map
// generation lays where a road crosses water: any water). A bridge lays a deck its cell can be walked on.
enum class BridgeKind : uint8_t { None, Light, Heavy, Ancient, Jetty };
COLONY_API BridgeKind bridgeKindOf(const Def& d);
// The building stands on water (a watermill or a bridge), so its ground is never levelled.
COLONY_API bool standsOnWater(const Def& d);
// A ground cell a building of this def can stand on (ignoring other buildings): moving water for a watermill,
// bridgeable water for a bridge, else walkable ground.
COLONY_API bool buildingFitsCell(const Map& map, const Def& d, CellPos c);

// Buildings. Size and blocking come from the def (`size`, `passability`). A door is a def with
// `thingClass` Building_Door, as in RimWorld, and never blocks movement. `fillPercent` makes it
// block sight and give cover. Origin and rotation are set while the building is spawned.
struct Footprint {
    int sizeX = 1;  // as placed facing North
    int sizeY = 1;
    bool blocksMovement = false;
    bool isDoor = false;
    uint8_t obstacleDm = 0;  // height for sight and cover, from the def's `fillPercent` (Cover.h)
    CellPos origin;
    Rot4 rotation = Rot4::North;

    CellRect rect() const { return footprintRect(origin, sizeX, sizeY, rotation); }
};

// Items. Never above the def's `stackLimit` (1 if it has none).
struct StackCount {
    int count = 1;
};

// The player's forbid (RimWorld's; sneed 2026-12-06): the colony's pawns leave this item or corpse alone (no hauling,
// eating, using, building with it) until it is allowed again. Things are allowed by default.
struct Forbidden {};
// The player's "haul things" mark on a thing whose def has `designateHaulable` (stone and slag chunks): those lie where
// they are until marked, then go to a stockpile that takes them like any item. The mark goes once it is stored.
struct HaulMarked {};
// A def whose things wait for the haul mark (ThingMarkCommand) instead of being hauled by themselves.
bool thingNeedsHaulMark(const Def& def);

// Items and buildings whose def has `stats.maxHitPoints`. Pawns have per-part health instead
// (Health.h).
struct HitPoints {
    int current = 0;
    int max = 0;
};

// Items that rot, wear out in the open, or remember how they were made (task C16,
// docs/design/spoilage.md). Made with the item when its def has a `Rottable` comp, a
// `stats.deteriorationRate`, or is a meal. `rot` goes from 0 (fresh) to 1 (rotted away); `decay` is
// the part of a hit point worn off but not yet taken off HitPoints (always under 1). A meal lists
// the defs of what it was cooked from (sorted by def id) and may be `poisoned`.
struct Spoilage {
    float rot = 0.0f;
    float decay = 0.0f;
    bool poisoned = false;
    std::vector<DefId> ingredients;
};

// Whether a Things def makes items with a Spoilage component.
bool thingHasSpoilage(const Def& def);
// Days an item takes to rot (its Rottable comp's `daysToRotStart`); 0 if it doesn't rot.
double thingRotDays(const Def& def);

// Pawns. `metresPerStep` is the def's `stats.moveSpeed` (metres per game second, converted by the
// importer): the speed on flat ground with no path cost. `path` is the route being walked, the
// waypoints left after `smoothPath`; `next` the index of the waypoint being walked to, and
// (`fromX`, `fromY`) where the line to it started. The sim's movement system moves the pawn along
// it (docs/design/movement.md); a pawn whose `next` has reached the end of `path` has arrived, or
// has given up (`gaveUp`) after being held up for too long.
struct Mover {
    float metresPerStep = 0.0f;
    std::vector<CellPos> path;
    size_t next = 0;
    float fromX = 0.0f;
    float fromY = 0.0f;
    // Metres per step right now. Unreal reads it to turn and animate the pawn.
    float vx = 0.0f;
    float vy = 0.0f;
    // The pace it walks at when under way, metres per step, with every slowdown in (injury, light, weather, genes,
    // traits); set each step it walks. Only for the animation (which gait to pick); not saved.
    float pace = 0.0f;
    // Steps in a row spent wanting to walk but held back (by pawns or walls), and steps left of
    // walking through other pawns after that went on too long (the fix for two pawns meeting in a
    // one-cell corridor). `heldSteps` keeps counting through that, until the pawn gives up.
    uint16_t blockedSteps = 0;
    uint16_t ghostSteps = 0;
    uint16_t heldSteps = 0;
    bool gaveUp = false;
    // The stuck watchdog (docs/design/earthworks.md "Stuck"): steps spent wanting to walk within a metre of
    // (stuckX, stuckY), and steps left of walking straight through walls and pawns once that reached 10 s.
    uint16_t stuckSteps = 0;
    uint16_t phaseSteps = 0;
    float stuckX = 0.0f;
    float stuckY = 0.0f;
    // Set by the job system every step for a pawn at a job step it does standing still (building,
    // mining, cooking, eating, sleeping): the movement system keeps it where it is, so a pawn
    // walking past can't shove it out of its working cell. Others steer round it. Not saved: the
    // next step sets it again before anyone moves.
    bool hold = false;
    // Metres up (or down) the stairs or ladder the pawn is on (docs/design/levels.md): while the
    // next waypoint is on another level, the pawn stays in the cell in front of the climb and this
    // counts up to the climb's length; then it stands in the cell at the other end. 0 otherwise.
    float climbed = 0.0f;
    // Times the climbing speed on a wall (the pawn's genes; cat-strain 2). Set by the movement
    // system each step before it is used; not saved.
    float climbFactor = 1.0f;

    bool arrived() const { return next >= path.size(); }
    // True while the pawn is going up or down stairs or a ladder.
    bool climbing(int level) const { return !arrived() && path[next].level != level; }
    // Sets off along `route` (cells after the one the pawn is in) from where the pawn stands.
    void walkTo(float x, float y, std::vector<CellPos> route) {
        path = std::move(route);
        next = 0;
        fromX = x;
        fromY = y;
        blockedSteps = 0;
        heldSteps = 0;
        gaveUp = false;
        climbed = 0.0f;
    }
};

// The links between levels of stairs or a ladder (task M2, docs/design/levels.md): a building whose
// def has `building.climb`, covering `rect` and facing `rot`, is climbed towards its facing (North
// is +y), one link per cell of its width. Each runs from the cell in front of its foot, on the
// building's level, to the cell beyond its head one level up. Its length is the flat distance
// between the two cells' middles and the rise of one level. Empty for a link that would leave the map's levels.
COLONY_API std::vector<LevelLink> levelLinksOf(const CellRect& rect, Rot4 rot, Entity building, float speedFactor);

// On the one pawn the player controls directly (task U9, docs/design/protagonist.md). The
// movement system leaves it alone and DirectMoveCommand moves it.
struct PlayerControl {};

// Owns the registry of every thing and keeps the map's building layer in step with it.
// The DefDatabase must outlive this object (the sim holds it by shared pointer).
class Things {
public:
    Things(Map& map, std::shared_ptr<const DefDatabase> defs);

    entt::registry& registry() { return registry_; }
    const entt::registry& registry() const { return registry_; }
    const DefDatabase& defs() const { return *defs_; }

    // Makes a thing from a Things def and puts it on the map (see make and spawnAt). Returns
    // kNoEntity, and changes nothing, if either step fails.
    COLONY_API Entity spawn(DefId def, CellPos cell, int stackCount = 1, Rot4 rot = Rot4::North);
    COLONY_API Entity spawn(const std::string& defName, CellPos cell, int stackCount = 1, Rot4 rot = Rot4::North);

    // Makes a thing that is not on the map yet, with the components its def asks for. Returns
    // kNoEntity if the def is not a Things def or its category is not Item, Building or Pawn.
    COLONY_API Entity make(DefId def, int stackCount = 1);

    // Puts a thing that is not on the map at a cell. Items and pawns go to the cell's centre and
    // need walkable ground. A building's footprint starts at `cell` (lowest x and y corner),
    // faces `rot`, and every cell under it must be on the map, walkable ground and free of other
    // buildings. Returns false, and changes nothing, if the thing can't go there.
    bool spawnAt(Entity thing, CellPos cell, Rot4 rot = Rot4::North);

    // For loading a save: a thing that already has its Position goes back into the map's layers
    // (a building's footprint cells get the building and its passage; an item goes into the
    // items-per-cell index). Returns false, and changes nothing, if a building's cells are off the
    // map, not walkable ground or already taken.
    bool relink(Entity thing);

    // Items lying in a cell, in entity id order. Usually none or one (one stack per cell is the
    // storage rule), but spawning can put more in one cell.
    COLONY_API const std::vector<Entity>& itemsAt(CellPos cell) const;
    // Goes up whenever an item is put on the map or taken off it, so a system that reads what lies
    // in cells can tell its picture is stale (RoomStats).
    uint64_t itemChanges() const { return itemChanges_; }

    // Adds `count` of `from` to the stack `into` (the caller destroys `from` or lowers its count): the
    // rot of the two is averaged by count, ingredients are joined, and one poisoned part poisons the stack.
    void addToStack(Entity into, Entity from, int count);

    // Splits `count` off an item stack: a new item of the same def, off the map, with `count`,
    // and the stack keeps the rest. Returns kNoEntity if `count` isn't less than the stack.
    Entity splitOff(Entity item, int count);

    // Takes a thing off the map (removes its Position, frees its building cells). It still
    // exists, e.g. to be carried. Does nothing if it is not spawned.
    COLONY_API void despawn(Entity thing);

    // Despawns if needed, then destroys the entity.
    COLONY_API void destroy(Entity thing);

    // Wall fittings (a cooler or a vent, `building.holeWhenBroken`; sneed 2026-12-15): beaten down to 0 hit points they are
    // not destroyed but stay as a hole in the wall's top third. The cell still blocks walking and holds the roof, the
    // fitting does nothing and lets air through like an open vent, and repairing it (any hit points back) closes the hole.
    // Damage code calls holeInstead before destroying a building at 0 hit points: true (and the hit points held at 0)
    // for such a fitting, which must then be left alone.
    COLONY_API bool holeInstead(Entity building);
    // A wall fitting that is a hole now (0 hit points).
    COLONY_API bool holed(Entity building) const;

    // Where spawn, despawn and destroy report ThingSpawned, ThingDespawned and ThingDestroyed
    // events; null (the default) reports nothing. The sim points it at its event list.
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Told of a town's own thing just before it is destroyed (SimTownLife.cpp).
    void setTownsLoss(std::function<void(Entity)> loss) { townsLoss_ = std::move(loss); }

    // Puts a spawned building's solid shape on the map's solid layer as it stands now (docs/design/solids.md), or lying
    // where it fell when it is Toppled; takes it off when the def has none. Spawning and relinking do this; the topple
    // and upright code call it after changing Toppled.
    void attachSolid(Entity thing);
    // The def's solid shape (made once per def).
    const SolidShape& solidShape(DefId def) const;
    // A building's solid hulls on the map: corners as x, y, z triples (map metres, z above its floor), standing or lying as
    // `lying` says (null: standing); (cx, cy) its centre. False for a thing with no solid shape.
    bool solidHullsOnMap(Entity thing, const Toppled* lying, std::vector<std::vector<float>>& hulls, float& cx, float& cy) const;
    std::vector<SolidPlate> solidPlatesOnMap(Entity thing, const Toppled* lying) const;

    // Time standing still (abilities.md "Time stop"): for everybody and everything but `free` and what `free` has let loose
    // and which hasn't struck anything yet. Every system asks still() before it moves somebody on.
    void stopFor(Entity free) {
        stopped_ = true;
        struck_.clear();
        free_ = free;
        loosed_.clear();
    }
    void runOn() {
        stopped_ = false;
        free_ = kNoEntity;
        loosed_.clear();
    }
    bool stopped() const { return stopped_; }
    Entity freed() const { return free_; }
    // Out of the running time: stopped for all but one, or a fighter held for the hitstop of a blow.
    bool still(Entity e) const { return outOfTime(e) || struckStill(e); }
    bool outOfTime(Entity e) const { return stopped_ && (e == kNoEntity || e != free_); }

    // Hitstop (docs/design/hitstop.md): one body stands still for `left` steps, then isn't stopped again for `rest` more.
    struct Struck {
        Entity who = kNoEntity;
        int left = 0;
        int rest = 0;
    };
    bool struckStill(Entity e) const {
        return !struck_.empty() && std::any_of(struck_.begin(), struck_.end(), [e](const Struck& s) { return s.who == e && s.left > 0; });
    }
    const std::vector<Struck>& struck() const { return struck_; }
    void setStruck(std::vector<Struck> list) { struck_ = std::move(list); }
    void holdStill(Entity e, int steps, int rest) {
        for (Struck& s : struck_) {
            if (s.who == e) {
                if (s.left > 0) {
                    s.left = std::max(s.left, steps);
                }
                return;
            }
        }
        struck_.push_back(Struck{e, steps, rest});
    }
    // One step of it is over: `held` is called for each who stood still in it.
    template <typename Held>
    void stepStruck(Held held) {
        for (Struck& s : struck_) {
            if (s.left > 0) {
                if (registry_.valid(s.who)) {
                    held(s.who);
                }
                --s.left;
            } else {
                --s.rest;
            }
        }
        struck_.erase(std::remove_if(struck_.begin(), struck_.end(), [this](const Struck& s) { return !registry_.valid(s.who) || (s.left <= 0 && s.rest <= 0); }),
                      struck_.end());
    }
    // The same for what flies or is held up: it goes on when `free` has let it loose.
    bool hangs(Entity e) const { return still(e) && std::find(loosed_.begin(), loosed_.end(), e) == loosed_.end(); }
    // Takes those it stands still for off a list of who moves this step.
    void dropStill(std::vector<Entity>& list) const {
        if (stopped_ || !struck_.empty()) {
            list.erase(std::remove_if(list.begin(), list.end(), [this](Entity e) { return still(e); }), list.end());
        }
    }
    // Something the free one holds up or throws goes on with them, until it hangs again.
    void loosen(Entity e) {
        if (hangs(e)) {
            loosed_.push_back(e);
        }
    }
    void hang(Entity e) { loosed_.erase(std::remove(loosed_.begin(), loosed_.end(), e), loosed_.end()); }
    const std::vector<Entity>& loosed() const { return loosed_; }

    bool exists(Entity thing) const { return registry_.valid(thing); }
    bool spawned(Entity thing) const { return registry_.valid(thing) && registry_.all_of<Position>(thing); }
    // Number of things that exist, spawned or not.
    size_t count() const;

private:
    // Adds the level links of stairs or a ladder that was just put on the map.
    void linkLevels(Entity thing);

    Map& map_;
    std::shared_ptr<const DefDatabase> defs_;
    entt::registry registry_;
    std::vector<Event>* events_ = nullptr;
    std::function<void(Entity)> townsLoss_;
    // Items per cell, by packed cell key. Looked up only, never iterated (its order is not fixed).
    std::unordered_map<uint64_t, std::vector<Entity>> itemsAt_;
    uint64_t itemChanges_ = 0;
    bool stopped_ = false;
    Entity free_ = kNoEntity;
    std::vector<Entity> loosed_;
    std::vector<Struck> struck_;
    mutable std::vector<SolidShape> solidShapes_;   // by def id, made on first use
    mutable std::vector<uint8_t> solidShapeMade_;

    void indexItem(Entity thing, CellPos cell, bool add);
    bool standsOnFlowingWater(Entity thing) const;  // def flag `building.onFlowingWater`: a watermill
    const Def* buildingDef(Entity thing) const;      // the def of a thing, null if it has none
    void placeFootprint(Entity thing, const CellRect& rect, const Footprint& footprint);
    void report(EventType type, Entity thing, CellPos cell = CellPos{});
};

}  // namespace colony
