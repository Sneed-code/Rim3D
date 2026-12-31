#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace colony {

class Map;
class Plants;
class Rng;
class Floors;
class Things;
class UpperFloors;
class OilSystem;
class FishingSystem;
class PitchedRoofs;

// Building: blueprints, frames, materials, finished buildings and taking them down. See
// docs/design/construction.md.
//
// Unreal does not include this header: it reads sites through the snapshot and events and builds
// through commands (docs/design/bridge.md).

// One material of a site: how many its def costs and how many pawns have delivered.
// The cell behind a one-cell in-wall building facing `rot` (its back, the hot side of a cooler: TemperatureSystem::sidesOf),
// where its companion stands (`building.companion`).
inline CellPos companionCellOf(CellPos cell, Rot4 rot) {
    const int dx = rot == Rot4::East ? 1 : rot == Rot4::West ? -1 : 0;
    const int dy = rot == Rot4::North ? 1 : rot == Rot4::South ? -1 : 0;
    return CellPos{cell.x - dx, cell.y - dy, cell.level};
}

struct MaterialCount {
    DefId item;
    int needed = 0;
    int have = 0;
};

// On a blueprint or a frame, which are things of category Building (their `Thing::def` is the
// building they will become) but are not on the map's building layer: they block nothing, hold no
// footprint, and the regions don't see them. `Construction::siteAt` finds the one covering a cell.
struct ConstructionSite {
    ConstructionStage stage = ConstructionStage::Blueprint;
    DefId stuff;  // what it is made of; invalid for a building with no stuff
    CellPos origin;
    Rot4 rotation = Rot4::North;
    int sizeX = 1;  // as placed facing North
    int sizeY = 1;
    std::vector<MaterialCount> materials;
    DefId floor;  // a floor plan: the Terrain floor def it lays (its Thing def is FloorPlan); invalid for a building
    float workTotal = 0.0f;  // game seconds of work at speed 1 (the def's `workToBuild` with the stuff's factor)
    float workDone = 0.0f;

    CellRect rect() const { return footprintRect(origin, sizeX, sizeY, rotation); }
    bool hasAllMaterials() const;
    int materialsNeeded() const;
    int materialsHave() const;
};

// On a finished building: what it was built from, so taking it down gives the right materials back.
struct BuiltOf {
    DefId stuff;
};

// A building the player has marked to be taken down (RimWorld's deconstruct designation).
struct MarkedForDeconstruct {};

// A building the player said not to repair (R on the selected building, docs/design/construction.md "Repair"). Without
// it, a damaged built building gets repaired by a constructor (RimWorld's WorkGiver_Repair).
struct NoRepair {
    uint8_t set = 1;
};

// A building that isn't the colony's (sneed 2026-12-05): wreckage from the crash, ruins' walls, a siege camp's works.
// Like RimWorld's buildings of no faction or another's, nobody repairs it and R isn't offered; it can still be taken down.
struct Unowned {
    uint8_t set = 1;
};

// A building the player ordered moved (M on the selected building, docs/design/construction.md "Moving"): a constructor
// uninstalls it, walks to `to` and installs it there facing `rot` (RimWorld's reinstall).
struct MovePlan {
    CellPos to;
    Rot4 rot = Rot4::North;
};

// The numbers in the ConstructionRules def (with these values when the def is missing).
struct ConstructionNumbers {
    double buildWorkPerSecond = 1.7;  // work a pawn at construction speed 1 does per game second
    double deconstructWorkPerSecond = 1.0;
    double deconstructWorkMin = 28.8;
    double deconstructWorkMax = 4320.0;
    double deconstructRefundFactor = 0.5;
    double killLeaveFactor = 0.25;    // a building wrecked by damage leaves this share of its materials (RimWorld's KillFinalize)
    double skillSpeedBase = 0.3;       // construction speed = base + perLevel x Construction skill
    double skillSpeedPerLevel = 0.0875;
    int defaultSkillLevel = 8;         // for a worker with no skills (a test pawn)
    double removeFloorWork = 288.0;    // game seconds at speed 1 to take a floor up (RimWorld's 200 ticks)
    // Earthworks (docs/design/earthworks.md, ours): work for one unit (one corner kEarthUnitM up or down);
    // 51 is 30 game seconds (one real second at 1x) for a pawn at speed 1. Ground between walls up to
    // `betweenWallsCells` apart is planned flat with them, and no earthworks dig or fill more than
    // `earthMaxM` (twice a wall's height).
    double earthWorkPerUnit = 51.0;
    int betweenWallsCells = 6;
    double earthMaxM = 6.0;
    // Builders round a big part (ours; RimWorld has one builder a frame): a footprint of n x n cells takes n of them, at
    // most this many. One of 4 cells or more has its builder walk round to another side `moveOnTimes` times as the work
    // goes on. A side with fewer than `pocketCells` cells to walk to is one a wall would shut its builder into.
    int maxBuilders = 4;
    int moveOnTimes = 2;
    int pocketCells = 400;
};

class COLONY_API Construction {
public:
    struct Cost {
        DefId item;
        int count = 0;
    };

    Construction(Map& map, Things& things, Plants& plants, const DefDatabase& defs, Rng& rng,
                 std::vector<Event>& events);

    const ConstructionNumbers& numbers() const { return numbers_; }
    // Upper floors (task M2, docs/design/levels.md): a def with `building.upperFloor` is planned,
    // delivered to and built like any building, one cell at a time, and when it is done the floor
    // is laid (UpperFloors::lay) instead of a building spawned. Without this, none can be planned.
    void setUpperFloors(UpperFloors* floors) { upperFloors_ = floors; }
    // Pitched roofs (docs/design/pitched-roofs.md): told when a roof tile is planned, cancelled or taken down.
    void setPitchedRoofs(PitchedRoofs* roofs) { pitchedRoofs_ = roofs; }
    void setFishing(const FishingSystem* fishing) { fishing_ = fishing; }  // traps and set nets go in water (Fishing.h)
    void setOil(const OilSystem* oil) { oil_ = oil; }  // tar patches and water pumps (Oil.h)
    bool isUpperFloor(DefId def) const;
    // The material a ceiling planned under a roof or at the head of stairs is made of: theirs if a ceiling can be, else wood.
    DefId ceilingStuffFor(DefId stuff) const;
    // A roof tile may be planned on `c` without a ceiling there yet: the ceiling is planned already, or could be.
    bool roofCeilingPlannable(CellPos c, DefId roofStuff) const;
    // An upper floor's plan that nothing holds up yet (no wall or column in reach below): builders bring nothing to it
    // and don't build it until one is (sneed 2026-12-05). The same for a wall, column or door upstairs that would hang
    // too far off the ones already standing (docs/design/structure-support.md).
    bool waitingForSupport(Entity site) const;
    // Walls up to three storeys (sneed 2026-12-13; docs/design/construction.md "Tall walls"): a wall planned on open air
    // right over a wall is that wall's next storey. It waits until the storey under it is finished, and is built by a
    // pawn standing on top of a finished storey beside it (or under it), which it climbs up to from the ground.
    static constexpr int kWallStoreys = 3;
    bool isWallDef(DefId def) const;
    bool stackedWall(DefId def, CellPos c) const;
    // Why `d` can't stand on a floating rock's top there (docs/design/sky-rocks.md), empty if it can as far as the rock goes.
    std::string whyNotOnTop(const Def& d, const CellRect& rect) const;
    // Lays stone and earth under what is built or planned round `rect` on a floating top until it stands on one level.
    void evenTop(const CellRect& rect);
    bool finishedWallAt(CellPos c) const;
    // The wall top a pawn standing at `stand` (its work cell) climbs onto to build or mend the stacked wall at
    // `target`: a finished storey beside it, or under it, whose column's foot is next to `stand`. False if none.
    bool wallTopPerch(CellPos target, CellPos stand, CellPos& perch) const;

    // Plans upstairs waiting for their floor (the pre-made blueprints, docs/design/blueprints.md "Pre-made"): a building
    // planned on an upper cell with no floor yet but a ceiling planned there is kept here and planned for real once every
    // cell of it has its floor. Dropped when its ceiling plan goes, or it can't be planned when the floor is there.
    // A lamp or fan that hangs from a ceiling only planned yet waits the same way, on any level.
    struct DeferredPlan {
        DefId def;
        DefId stuff;
        CellPos cell;
        Rot4 rot = Rot4::North;
    };
    const std::vector<DeferredPlan>& deferredPlans() const { return deferred_; }
    // One of them covers the cell.
    bool deferredAt(CellPos c) const;
    // whyNotBlueprint for a part of a pre-made blueprint that is pasted whole: the ceilings and walls it needs may be in the
    // same paste, so what only waits for those is no reason against it. ownGround: the blueprint brings its own earthworks, so
    // nor is the slope there now (the order itself is still checked against the ground as planned).
    std::string whyNotInBlueprint(DefId def, DefId stuff, CellPos cell, Rot4 rot, bool ownGround = false) const;
    // Goes up whenever a plan is placed, moved on or goes.
    uint64_t siteChanges() const { return siteChanges_; }
    void restoreDeferredPlans(std::vector<DeferredPlan> plans) { deferred_ = std::move(plans); deferredStamp_ = ~uint64_t{0}; }
    // Once a step: plans the deferred ones whose floors were laid.
    void stepDeferred();
    // A ceiling goes only on top of walls (sneed 2026-12-10: "ceilings can only be applied from the top of a wall"): the
    // cell under it (`below`) is a wall, column or door, built or planned, or lies inside a ring of them (rock counts).
    // Open ground, even next to a wall, is refused.
    bool ceilingOverWalls(CellPos below) const;
    // The wall tool's "Add ceiling" tick (sneed 2026-12-10): plans ceilings, one level up, over every room closed by
    // walls (built or planned) that touches the wall cell `wall`, and over the walls around it, wherever a ceiling may
    // go (support reach included). Returns how many were planned.
    int planCeilingsAround(CellPos wall, DefId stuff);
    // Ground floors (docs/design/construction.md "Floors"): a floor plan is a site of the FloorPlan
    // def that lays a Terrain floor def when built. Without this, none can be planned.
    void setFloors(Floors* floors) { floors_ = floors; }
    const Floors* floors() const { return floors_; }
    // True for a site that lays a ground floor.
    bool isFloorPlan(Entity site) const;
    // Art (`building.art`, docs/design/art.md): sculptures. An artist builds them (Artistic skill, the Art
    // work type), the work follows the stuff's `workToMake` factor, and the finished piece has a quality.
    bool isArt(DefId def) const;

    // Built in stages (`building.phases`, docs/design/glass-houses.md "Building one"): a glass house wall's steel frame
    // goes up first, then it is glazed. The frame stage is `frameShare` of the work and needs every material but the
    // glazing ones (glass); the glazing needs them all. A def without phases is one stage.
    float frameShare(DefId def) const;
    bool isGlazingMaterial(DefId def, DefId item) const;
    // How far a site's work may go with what has been delivered: all of it with every material in, the frame stage's
    // share with every frame material in, else 0.
    float workCap(const ConstructionSite& site, DefId def) const;
    // A builder can work on the site now: it is a frame and its work is short of workCap.
    bool canWork(const ConstructionSite& site, DefId def) const;
    // The site is (still) in its frame stage: phased and its work short of the frame share.
    bool framing(const ConstructionSite& site, DefId def) const;

    // ---- What a building costs --------------------------------------------------------------
    // True if the def is a Things def of category Building that can be built (it has
    // `stats.workToBuild`).
    bool buildable(DefId def) const;
    // True if `stuff` can make the building (it names a category in `stuffCategories` that the
    // stuff's `stuffProps.categories` has), or if the building takes no stuff and `stuff` is invalid.
    bool stuffFits(DefId def, DefId stuff) const;
    // The building's costs in order: `costs` by def name, then `costStuffCount` of the stuff.
    // Costs of one item are added up.
    std::vector<Cost> costOf(DefId def, DefId stuff) const;
    float workToBuild(DefId def, DefId stuff) const;
    int maxHitPoints(DefId def, DefId stuff) const;  // 0 if the def has none

    // ---- Placing, cancelling, finishing -----------------------------------------------------
    // Why a blueprint of `def` made of `stuff` can't go at `cell` facing `rot`, in plain words; empty if
    // it can. The same rule placeBlueprint keeps (research is the caller's: Sim checks it). The build
    // menu's ghosts ask this too (BuildPlanner, docs/design/build-menu.md).
    std::string whyNotBlueprint(DefId def, DefId stuff, CellPos cell, Rot4 rot) const;
    // A building's companion (`building.companion`, a split cooler's outdoor unit; sneed 2026-12-15): planned with it on
    // the cell behind (companionCellOf), cancelled and taken down with it. Its plan or building there, or none.
    Entity companionOf(Entity thing) const;
    // The work-spot part of whyNotBlueprint: the plan's own spot must be free, and it must not block another's.
    std::string whyNotWorkSpot(DefId def, const CellRect& rect, Rot4 rot) const;
    // Wall-mounted things and ceiling lights (batch 22, docs/design/codex-models.md "Batch 22"): a def with
    // `building.wallMounted` (RimWorld's wall lamp, our paintings, curtains) needs a wall, rock or other blocking building,
    // built or planned, right behind every cell of its back side (the side opposite its front: south of it facing North);
    // one with `building.hangsFromCeiling` (ceiling lamp, chandelier) needs a roof or a ceiling over every cell. Empty if
    // it can go there, else why not in plain words.
    std::string whyNotMounted(const Def& d, const CellRect& rect, Rot4 rot) const;
    // The cells right behind a footprint's back side, the wall a wall-mounted thing hangs on.
    static std::vector<CellPos> mountWallCells(const CellRect& rect, Rot4 rot);
    // The same for a floor plan (placeFloorPlan's rule).
    std::string whyNotFloorPlan(DefId floor, DefId stuff, CellPos cell) const;
    // A blueprint of `def` made of `stuff`, its footprint starting at `cell` facing `rot`. Every
    // cell must be on the map, walkable ground, free of buildings and of other sites. Returns
    // kNoEntity, with `error` in plain words, if it can't be placed.
    Entity placeBlueprint(DefId def, DefId stuff, CellPos cell, Rot4 rot, std::string& error);
    // A plan to lay the Terrain floor `floor` (made of `stuff` if it takes one) on one ground cell:
    // the floor's `costs` and `costStuffCount`, its `workToBuild`. The cell must be on the map,
    // ground a floor can lie on, without that floor already, without a building that blocks
    // movement and without another plan. Pawns may stand on floor plans to work. Returns
    // kNoEntity, with `error` in plain words, if it can't be placed.
    Entity placeFloorPlan(DefId floor, DefId stuff, CellPos cell, std::string& error);
    // A blueprint or a frame is taken away and everything delivered to it is put back on the
    // ground; a building marked for deconstruction is unmarked. False, with `error`, if `thing`
    // is none of these.
    bool cancel(Entity thing, std::string& error);
    // A town's people plan a piece of theirs again (SimTownLife.cpp), also one nobody else can build (a palisade, a
    // totem): that one takes `costs` and `work`, any other what it costs everybody.
    Entity placeTheirs(DefId def, DefId stuff, CellPos cell, Rot4 rot, const std::vector<Cost>& costs, float work, std::string& error);
    void setTownBuilt(std::function<void(Entity building)> built) { townBuilt_ = std::move(built); }  // one of those stands
    // Marks a finished building to be taken down. False if it isn't one, or it is marked already.
    bool markDeconstruct(Entity building, std::string& error);

    // Hands over materials. Returns how many of `count` the site took (none if it needs no more
    // of that item). The first delivery turns a blueprint into a frame.
    int deliver(Entity site, DefId item, int count);
    // Turns a frame with all its materials into the finished building (an upper floor's frame lays
    // its floor and returns kNoEntity; if it can't be laid any more the materials drop below): pawns standing in the way
    // of a building that blocks movement are moved out, items lying on it are moved off, then it
    // is built (full hit points) and the plants under it are gone. Returns the building, or kNoEntity if it can't stand there any
    // more (the materials are given back).
    Entity complete(Entity frame);
    // Takes the floor on a ground cell up (RimWorld's remove-floor order) and puts back
    // `deconstructRefundFactor` of its fixed `costs`, rounded at random, beside the cell. A floor made of a
    // stuff gives none of the stuff back: the floor layer doesn't keep what it was made of. False if the
    // cell has no floor.
    bool removeFloor(CellPos cell);
    // Takes a finished building down and puts back `deconstructRefundFactor` of its materials,
    // rounded at random. False if it isn't a building.
    bool deconstruct(Entity building);
    // What a building wrecked by damage leaves (docs/design/destruction.md): `killLeaveFactor` of a finished building's
    // materials, rounded at random by `seed` (not the sim's stream, so wrecks change no other roll), on and around its
    // footprint (it is gone by now). Only buildings colonists can build leave anything (a def with a
    // `designationCategory`: not a frame, a mound or a ruin's wall). Returns how many items were dropped.
    int leaveWreck(DefId def, DefId stuff, const CellRect& rect, bool finished, uint64_t seed);

    // ---- Looking up -------------------------------------------------------------------------
    // The blueprint or frame covering a cell, or kNoEntity: a building's plan first, else a floor plan. A floor plan
    // and a building's plan may share a cell (sneed 2026-12-07: floors go under walls, doors and furniture).
    Entity siteAt(CellPos cell) const;
    // Only a building's plan (not a floor plan) on the cell, or kNoEntity.
    Entity buildingSiteAt(CellPos cell) const;
    // Only a floor plan on the cell, or kNoEntity.
    Entity floorSiteAt(CellPos cell) const;
    // A floor plan over a laid floor of another kind or material (sneed 2026-12-07): the old floor is taken up first
    // (the RemoveFloor mark Sim puts on the cell), and until then nothing is brought and nothing laid.
    bool waitingForFloorRemoval(Entity site) const;
    // A plan of `def` made of `stuff` replacing the same building made of another stuff (sneed 2026-12-07: sandstone
    // walls over wooden ones): only structure, walls, doors and fences, is replaced this way.
    bool replacesStuff(DefId def, DefId stuff, Entity old) const;
    // Replacing a wall (RimWorld's canPlaceOverWall, docs/design/construction.md "Doors over walls"): true if a plan
    // of `def` may go over a wall def (`building.isPlaceOverableWall`) because it has `building.canPlaceOverWall` (a
    // door). A wall's blueprint or frame there is cancelled when the plan is placed; a finished wall stays standing
    // under the plan until a builder takes it down (the Deconstruct work, with the usual refund), and only then are
    // materials brought and the door built.
    bool canReplace(DefId def, DefId old) const;
    // The finished building a site stands over and will replace (a wall under a door's plan), or kNoEntity.
    Entity replacing(Entity site) const;
    // Doors face the wall they stand in, whatever way the player turned them (sneed 2026-11-30): with walls (built,
    // planned or framed, or rock) on its north and south only, a door (thingClass Building_Door) faces East; on its
    // east and west only, North. Anything else, and every other def, keeps `rot`. placeBlueprint and complete use it.
    Rot4 doorFacing(DefId def, CellPos cell, Rot4 rot) const;
    // A door takes the material of the wall it goes in (sneed 2026-12-03: "door color should match the wall it's in"): the
    // wall (built or planned) at the cell, else beside it, if the door can be made of that. Anything else keeps `stuff`.
    DefId doorWallStuff(DefId def, CellPos cell, DefId stuff) const;
    // The site planned over a finished building to replace it, or kNoEntity.
    Entity replacedBy(Entity building) const;
    // Work the job at a site or building needs: total game seconds at speed 1.
    float deconstructWork(Entity building) const;
    // A walkable cell beside the rect (sharing a side, never a corner) that `from` can reach (for a
    // floor plan also the cell itself; cells under other floor plans may be stood on),
    // nearest to `from`; false if there is none. Where a pawn stands to build or take down. A rect
    // over open air on an upper level (an upper floor) can also be worked from the level below,
    // under it or beside that.
    bool workCell(const CellRect& rect, CellPos from, CellPos& out) const;
    // Where a builder stands at a frame (docs/design/construction.md "Builder spots"): a workCell none of the `others`
    // (cells of the other builders at it) has, away from them where there is room, and outside a space the finished
    // building would close. `moveOn`: the next spot, at least two cells from `from` and the others; false if there is none.
    bool buildCell(Entity site, CellPos from, const std::vector<CellPos>& others, bool moveOn, CellPos& out) const;
    // How many builders may work on a frame of this footprint at once.
    int builderSlots(const CellRect& rect) const;
    // What a building is mostly made of: its stuff, else the item it takes most of.
    DefId mainMaterial(DefId def, DefId stuff) const;
    // A stacked wall's work cell (wallTopPerch): the nearest walkable cell beside the foot of a wall column whose top it
    // can stand on to reach `target`.
    bool wallTopWorkCell(CellPos target, CellPos from, CellPos& out) const;
    // Work spots (RimWorld's interaction cell, sneed 2026-12-07; docs/design/construction.md "Work spots"): a def with
    // `interactionCell` true (research benches, stoves, smithies, every crafting bench) is worked from one cell, centred
    // on its front (the side it faces: north of the footprint facing North, east facing East, ...). Nothing that blocks
    // walking may be built there, and the bench itself can't be planned with its spot blocked.
    bool hasWorkSpot(DefId def) const;
    static CellPos workSpotOf(const CellRect& rect, Rot4 rot);
    // The work spot of a building or plan (false if its def has none).
    bool workSpotOf(Entity building, CellPos& out) const;
    // Where a pawn stands to use a building: its work spot when it has one and `from` can reach it, else (no spot, or an
    // old save's bench with its spot walled in) the nearest free cell beside it, as workCell.
    bool useCell(Entity building, CellPos from, CellPos& out) const;
    // Construction speed from the pawn's Construction skill (`skillSpeedBase` + `skillSpeedPerLevel`
    // x level); `defaultSkillLevel` if it has no skills.
    float skillSpeed(Entity pawn, const char* skillName = "Construction") const;
    // The pawn's level in a skill (genes included); `defaultSkillLevel` if it has no skills.
    int skillLevelOf(Entity pawn, const char* skillName = "Construction") const;
    // The Construction level a building needs to be built (its def's `constructionSkillPrerequisite`, RimWorld's; 0 for
    // the basic ones), and whether the pawn has it (sneed 2026-12-15).
    int skillNeeded(DefId def) const;
    bool skilledEnough(Entity pawn, DefId def) const { return skillLevelOf(pawn) >= skillNeeded(def); }

    // After loading a save: rebuilds the cell index from the sites. False, with `error`, if two
    // sites overlap or one stands where a building is.
    bool afterLoad(std::string& error);

    // ---- Steam geysers (docs/design/power.md) ---------------------------------------------------
    // A geothermal generator (power.needsGeyser) is planned right over a steam geyser (building.geyser): its plan
    // takes the geyser's place (the vent stays, Map::geyser). Puts a geyser back where a vent has no building and no
    // plan any more (the plan was cancelled, the generator came down). Cheap; the sim calls it now and then.
    void respawnGeysers();

    // ---- Earthworks (docs/design/earthworks.md) -------------------------------------------------
    // Plans the ground of `area` (ground cells with no building or plan, not rock or water) dug or
    // filled to `base`. Cells whose corners are more than earthMaxM from `base` are left out. Returns
    // how many cells were planned.
    int planLevelEarth(const CellRect& area, float base);
    // Drops earthworks planned on `area` that no building plan needs. Returns how many cells had some.
    int cancelEarthworks(const CellRect& area);

private:
    // Every cell workCell may choose from, in a fixed order (a cell can come twice).
    template <typename F>
    void eachWorkCell(const CellRect& rect, CellPos from, F&& take) const;
    // Fewer than `pocketCells` cells can be walked to from `start` once `rect` is built over.
    bool pocket(const CellRect& rect, CellPos start) const;

    // Open ground squeezed between walls near a new wall plan (inside an L, a corridor, between two
    // walls up to betweenWallsCells apart) is planned flat with them.
    void planBetweenWalls(const CellRect& rect);
    // A holder (wall, column, door; built or planned) on `c`, or anything else a room's ring can be made of (rock, any
    // impassable building).
    bool ceilingHolderAt(CellPos c) const;
    bool ceilingRingAt(CellPos c) const;
    // The open cells reached from `start` without crossing a ring, or empty if they reach the map's edge or more than
    // kCeilingRoomCells cells (not closed in).
    std::vector<CellPos> ceilingRoomFrom(CellPos start) const;
    bool wallLike(CellPos c) const;
    void indexSite(Entity site, bool add);
    // Puts `count` of an item def on the ground near a rect, in stacks (not inside the rect if `skipRect`).
public:
    void dropNear(DefId item, int count, const CellRect& rect, bool skipRect = false);
private:
    void clearFootprint(Entity building, const CellRect& rect, bool blocksMovement, bool standable);
    int stackLimit(DefId def) const;

    std::vector<float> frameShare_;              // by def: the frame stage's share of the work, 1 for one stage
    std::vector<std::vector<DefId>> glazing_;    // by def: the glazing materials
    Map& map_;
    Things& things_;
    Plants& plants_;
    const DefDatabase& defs_;
    Rng& rng_;
    std::vector<Event>& events_;
    ConstructionNumbers numbers_;
    UpperFloors* upperFloors_ = nullptr;
    std::vector<DeferredPlan> deferred_;
    uint64_t deferredStamp_ = ~uint64_t{0};
    mutable bool assumeFloors_ = false;  // whyNotBlueprint: a cell with a ceiling planned counts as floored (deferring)
    mutable bool assumeAll_ = false;     // whyNotBlueprint: every wall and ceiling it needs is coming (whyNotInBlueprint)
    mutable bool assumeLevel_ = false;   // whyNotBlueprint: the blueprint levels the ground itself (whyNotInBlueprint's ownGround)
    CellRect deferredRect(const DeferredPlan& plan) const;
    bool ceilingComing(CellPos c) const;
    PitchedRoofs* pitchedRoofs_ = nullptr;
    const OilSystem* oil_ = nullptr;
    const FishingSystem* fishing_ = nullptr;
    Floors* floors_ = nullptr;
    std::unordered_map<uint64_t, Entity> siteAt_;  // buildings' plans by packed cell; looked up only, never iterated
    std::unordered_map<uint64_t, Entity> floorSiteAt_;  // floor plans by packed cell
    std::vector<CellPos> geyserVents_;  // the bottom-left cell of each 2x2 vent, in cell order
    bool geyserVentsFound_ = false;
    bool theirs_ = false;           // placeTheirs: every building def can be planned
    std::function<void(Entity)> townBuilt_;
    bool ceilingAnywhere_ = false;  // the landing planned with stairs needn't be over walls
    uint64_t siteChanges_ = 0;
    // ceilingOverWalls answers, by packed cell, while nothing was built, planned or dug since (enclosedStamp_).
    mutable std::unordered_map<uint64_t, bool> enclosedCache_;
    mutable uint64_t enclosedStamp_ = ~uint64_t{0};
};

}  // namespace colony
