#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/JobType.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Skills.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/WayOver.h"
#include "ColonySim/WorkTools.h"
#include "ColonySim/Zones.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace colony {

struct Position;

struct Dir8Step;
class GlideSystem;
struct Footprint;
class GlideWay;
// The job system, as RimWorld's: each pawn walks a think list to pick a job, and a job is a short
// list of steps with fail checks. See docs/design/jobs.md.
//
// Unreal does not include this header: it reads jobs through the snapshot and events and changes
// work priorities and zones through commands (docs/design/bridge.md).

// What a job, a scanner or a reservation points at: a thing, or a cell when `thing` is kNoEntity.
struct JobTarget {
    Entity thing = kNoEntity;
    CellPos cell;
};

// DoBill: a stack of an ingredient the cook is to fetch, and how many to take from it.
struct BillPick {
    Entity item = kNoEntity;
    int count = 0;
};

// DoBill: ingredients the cook has brought to the building so far. They are used up when the
// product is made, and put back on the ground if the job ends before that.
struct BillUsed {
    DefId def;
    int count = 0;
};

// One job in progress. Which fields a job type uses is in its comment above.
struct Job {
    JobType type = JobType::None;
    Entity thing = kNoEntity;  // HaulToCell, Ingest, DeliverResources: the item (the part in the pawn's hands
                               // once picked up); LayDown: the bed, or none for the ground; BuildFrame: the
                               // frame; Deconstruct: the building
    CellPos cell;              // HaulToCell: the storage cell; Ingest: where it eats (a chair, else where
                               // the food lay); LayDown: the bed's cell for this pawn, or where it lies;
                               // the construction jobs: where the pawn stands to work; Mine, CutPlant,
                               // HarvestPlant: the rock or plant's cell
    int count = 0;             // HaulToCell, Ingest, DeliverResources: how many to carry; WearApparel: 1 takes off
                               // the worn piece in `thing`, 0 puts on the clothes lying there; BuildFrame: the pawn's
                               // place among the frame's builders (0 the first); Rescue, CapturePrisoner: 1 once it carries them in both arms before the
                               // chest, not on the back
    Entity chair = kNoEntity;  // Ingest: the chair at a table it eats in, or none (it eats where the food lay)
    Entity site = kNoEntity;   // DeliverResources: the blueprint or frame it brings materials to; DoBill: the
                               // building that holds the bill; TameAnimal, TrainAnimal, SlaughterAnimal, FeedAnimal, GatherAnimal:
                               // the animal (`thing` is the food it fetches, none for slaughter)
                               // (Refuel: the building to put fuel in; RepairGear: the bench)
    float progress = 0.0f;     // Deconstruct: work done so far; Mine: work towards the next pick hit; CutPlant,
                               // HarvestPlant: work done on the plant. For the gather jobs both are game seconds
                               // at 100% work speed (the worker's speed adds to it every second); DoBill: work done
    uint32_t bill = 0;         // DoBill: the bill's id on the building in `site`; TrainAnimal: the Trainable being practised;
                               // GatherAnimal: the AnimalProduct (0 milk, 1 wool)
                               // (WearApparel and StripPawn: `progress` counts the steps worked)
    std::vector<BillPick> picks;  // DoBill: the ingredient stacks still to fetch after `thing`
    std::vector<BillUsed> used;   // DoBill: ingredients delivered so far
    DefId workType;            // the work type whose scanner gave it; none for orders and idling
    DefId activity;            // Recreate: the RecreationActivities def; `thing` is the building it is done at (none for
                               // a stroll or cloud watching), `cell` where the pawn stands or sits, `chair` the chair
                               // it sits in (chatting at a table), `count` 1 when it walks about, `until` the game
                               // second it ends (0 until it starts)
    bool forced = false;       // a player order (OrderHaulCommand)
    uint8_t handsOn = 0;       // 1: done by hand by the player's colonist, in place (HandsOnCommand, U10): no walking,
                               // ends if the player steps out of reach; 2: the same, and the job made the Mine, CutPlant
                               // or HarvestPlant mark on its cell, which goes again if the job doesn't finish
    uint8_t step = 0;          // which of the job type's steps is running
    uint8_t walk = 0;          // inside a go-to step: 0 not set off, 1 waiting for a path, 2 walking
    uint8_t repaths = 0;       // new paths asked for after giving up a walk
    int64_t startedAt = 0;     // game second
    int64_t until = 0;         // Wait: the game second it ends; Ingest: the game second it finishes eating
                               // (0 until it starts)
    PathTicket path;           // while `walk` is 1
};

// A target a job failed on lately, which the pawn's scanners skip until `until`.
struct AvoidTarget {
    JobTarget target;
    int64_t until = 0;
};

// Pawns that think and take jobs: colonists (and, later, anyone with a mind).
struct Worker {
    Job job;
    std::vector<AvoidTarget> avoid;  // oldest first, at most JobSystem::kMaxAvoid
};

// A town's pawn that takes real jobs (docs/design/town-ai.md "Real jobs"): it works, eats, sleeps and hauls only
// inside its town's rectangle, and uses only what lies there or what its own town owns. Put back from the town brain
// when a save loads (not saved).
struct TownWorker {
    uint32_t town = 0;
    CellRect rect;
};

// A player's "work here" order (right click on work with a colonist selected; docs/design/jobs.md "Work here"): the
// pawn drops what it was doing and keeps at that one kind of work around `anchor` (12 m, or the whole growing zone
// clicked) whatever its Work tab says, until none is left; only needs (food, sleep) and emergencies come first.
// Hauling takes items of `prefer` first, then the rest nearby.
struct ForcedWork {
    CellPos anchor;
    DefId workType;
    DefId prefer;                 // hauling: this kind of item first (none: nearest first)
    uint32_t growingZone = 0;     // the growing zone clicked (0: none), done whole
};

// A pawn's Work tab row: one entry per work type, in Work tab order. Priority 0 means the pawn
// doesn't do it; 1 comes first and 4 last, as in RimWorld. `disabled` is for work the pawn can
// never do (its backstory, C8), which no command can switch on.
struct WorkPriority {
    DefId workType;
    uint8_t priority = 0;
    bool disabled = false;
};

struct WorkSettings {
    std::vector<WorkPriority> entries;
};

// On a pawn carrying something. The carried thing is off the map (no Position).
struct Carrying {
    Entity thing = kNoEntity;
};

// True for the jobs that work on a designated cell (rock or plant) and hold that cell.
inline bool jobIsGather(JobType type) {
    return type == JobType::Mine || type == JobType::CutPlant || type == JobType::HarvestPlant || type == JobType::RemoveFloor ||
           type == JobType::WindowWork;
}

// True for the jobs done to an animal (docs/design/husbandry.md): `site` is the animal.
inline bool jobIsHandling(JobType type) {
    return type == JobType::TameAnimal || type == JobType::TrainAnimal || type == JobType::SlaughterAnimal ||
           type == JobType::FeedAnimal || type == JobType::GatherAnimal;
}

// How many steps a job type has (for save checks).
COLONY_API int jobStepCount(JobType type);

// LayDown has two steps, walking to the bed and lying in it; rest rises during the second.
inline constexpr uint8_t kLayDownLieStep = 1;
// DoBill: go to an ingredient, pick it up, carry it beside the building, hand it over (and back to
// the first step while more are to fetch), work, make the product. The pawn carries an ingredient
// after the pick-up step until it hands it over.
inline constexpr uint8_t kDoBillPickUpStep = 1;
inline constexpr uint8_t kDoBillDepositStep = 3;
// Refuel has four: go to the fuel, pick it up, carry it beside the building, put it in (the work
// takes FuelSystem::kRefuelWorkSeconds). The pawn carries the fuel from the third on.
inline constexpr uint8_t kRefuelPickUpStep = 1;
// StringWire: the first three as Refuel, then up the first end (the copper goes into the wire there), over to the other, up it.
inline constexpr uint8_t kWireFirstEndStep = 3;
// RepairGear has four as well: go to the gear, pick it up, carry it beside the bench, work. `thing` is the gear, `site` the
// bench, `cell` where the pawn stands, `bill` 0 for a repair or the upgrade part's def id + 1 for a fitting.
inline constexpr uint8_t kGearPickUpStep = 1;
// LoadPod has four: go to the stack, pick it up, carry it beside the pod (`site`), put it in. `thing` is the stack
// (then what the pawn carries), `cell` where it stands (docs/design/transport-pods.md).
inline constexpr uint8_t kLoadPodPickUpStep = 1;
// Fish: `site` the trap or net to empty, none with a line; `cell` where the pawn stands; `bill` the fishing ground; `count` fish
// landed. CrewBoat: `bill` the boat, `cell` where it is boarded from. LoadBoat: `thing` the stack, `bill` the boat, `cell` beside it.
inline constexpr uint8_t kLoadBoatPickUpStep = 1;

// ManArtillery has two: go to the cell beside the gun (`site`), then man it there for as long as the order lasts.
inline constexpr uint8_t kManArtilleryPostStep = 1;

// Operate: the DoBill steps with the patient for the work building. `thing` is the part or medicine being fetched (none when
// there is nothing to fetch), `site` the patient, `bill` the operation's id, `cell` where the doctor stands.
inline constexpr uint8_t kOperatePickUpStep = 1;
inline constexpr uint8_t kOperateDepositStep = 3;
// Ingest has four: go to the food, pick it up, go to the eating spot, eat. The pawn carries the
// food from the third on.
inline constexpr uint8_t kIngestPickUpStep = 1;
// TameAnimal, TrainAnimal and FeedAnimal: go to the food, pick it up, walk up to the animal, work; the pawn carries the
// food from the third step on.
inline constexpr uint8_t kHandlePickUpStep = 1;
inline bool jobIsLyingDown(const Job& job) {
    return job.type == JobType::LayDown && job.step == kLayDownLieStep;
}

// Awake again and getting out of the bed (docs/design/mocap-clips.md "Getting up"): sitting up, a stretch, on its feet.
inline bool jobIsRising(const Job& job) {
    return job.type == JobType::LayDown && job.step > kLayDownLieStep;
}

// What the controlled colonist would do with its hands on a target (JobSystem::planHandsOn).
// Sleep: a bed, slept in by pressing (SleepCommand, not HandsOnCommand): the player's night skip.
// Use: a quest's thing at a place to explore (Sites.h), done the moment it is pressed.
enum class HandsOnKind : uint8_t { None, Mine, Chop, Cut, Harvest, Build, Deliver, PickUp, Sleep, Butcher, Grave, Use };

struct HandsOnPlan {
    HandsOnKind kind = HandsOnKind::None;
    std::string label;  // "mine granite", "chop poplar", "build wall", "pick up steel"; empty for None
    bool inReach = false;
    std::string error;  // why it can't be done now (empty if it can, apart from reach)
    bool ok() const { return kind != HandsOnKind::None && inReach && error.empty(); }
};

// A target for hands-on work (JobSystem::nextHandsOn): a blueprint or frame (`thing`), else the rock or plant in `cell`.
struct HandsOnTarget {
    bool found = false;
    Entity thing = kNoEntity;
    CellPos cell;
};

class ApparelSystem;
class BillSystem;
class Burials;
class GatheringSystem;
class Wires;
class PoolSystem;
struct WirePose;
class AircraftSystem;
class BoatSystem;
class FishingSystem;
class RidingSystem;
class Facilities;
class SpecialWork;
class Breeding;
class CombatSystem;
class TemperatureSystem;
class Construction;
class UpperFloors;
class FuelSystem;
class TransportPodSystem;
class DefDatabase;
class FlightSystem;
class DrugSystem;
class Farming;
class RepairSystem;
class FieldCare;
class PlayerParty;
class BaseWear;
class Filth;
class Fire;
class DefenseSystem;
class ToppleSystem;
class SpoilageSystem;
class CraftingSystem;
struct Bill;
struct Recipe;
class HealthSystem;
class MedicineSystem;
class SurgerySystem;
class RoomStats;
class AttendantSystem;
class TownLife;
class EggLaying;
class PrisonerSystem;
class Areas;
class Husbandry;
class Lights;
class Windows;
class Map;
class Mineables;
class Pathfinder;
class Plants;
class PowerGrid;
enum class DeepWorkKind : uint8_t { None, Scan, Drill, LongScan };
class ResearchSystem;
class InspirationSystem;
class TalentSystem;
class DeepResources;
class TraitBook;
class Rooms;
class TemperatureSystem;
class Things;
class WorkGiver;
struct GameTime;
struct SimStats;

// A thing or cell a scanner offers, with its straight-line distance from the pawn.
struct WorkCandidate {
    JobTarget target;
    float distSq = 0.0f;
    uint16_t workType = 0;  // index in JobSystem::workTypes()
    uint16_t giver = 0;     // index in that work type's givers
    // For a target the pawn works on from a cell beside it (a building, a frame): that cell. The
    // job system checks the pawn can reach it instead of the target's own cell.
    bool hasReach = false;
    CellPos reach;
    bool shared = false;  // several pawns may hold it (a big frame): the giver checked there is a place left
};

// Runs every Worker once per step: thinks for the ones without a job, runs the jobs of the rest.
// Pawns go in entity id order, so a pawn with a lower id gets first pick of a target.
class COLONY_API JobSystem {
public:
    // Numbers from JobRules in data/defs/Rules (with these values when the def is missing).
    static constexpr int kDefaultPriority = 3;  // RimWorld: work a new colonist can do starts at 3
    static constexpr int kMaxPriority = 4;
    static constexpr size_t kMaxAvoid = 8;

    // A work type from the WorkTypes defs, with the scanners its `tasks` name that exist so far.
    struct WorkType {
        DefId def;
        std::string defName;
        int naturalPriority = 0;
        bool needsRole = false;  // only for who holds the role it belongs to (setWorkAllowed)
        std::vector<std::string> workTags;  // a colonist with one of these disabled can't do it
        std::vector<WorkGiver*> givers;  // in `tasks` order; owned by the job system
    };

    JobSystem(Map& map, Things& things, Pathfinder& pathfinder, Zones& zones, Construction& construction,
              Plants& plants, Mineables& mineables, Designations& designations, const DefDatabase& defs,
              HealthSystem& health, const NeedsSystem& needs, const GameTime& time, SimStats& stats,
              std::vector<Event>& events);
    ~JobSystem();
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    // Every work type, in Work tab order (`naturalPriority`, highest first, as RimWorld).
    const std::vector<WorkType>& workTypes() const { return workTypes_; }
    // Index in workTypes(), or -1.
    int workTypeIndex(DefId def) const;
    // The defName of the work type a giver's task ("DoBillsCookStove") belongs to, or empty.
    std::string workTypeOfTask(const std::string& task) const;
    // How many free targets a work type offers `pawn` now, whatever the pawn's priorities (the colony report asks between
    // steps; only runs the scanners). Counts to `most`. `at` gets the place of the first.
    int waitingWork(size_t workType, Entity pawn, int most, CellPos& at);

    // Makes a pawn a worker: no job, and priority 3 on every work type it can do.
    // Work types with a tag in `disabledWorkTags` (a colonist's backstories and traits) are off for
    // good, as RimWorld's "incapable of". With `withNeeds` (and a NeedRules def) it also gets food,
    // rest and the standard schedule (Needs.h).
    void addWorker(Entity pawn, const std::vector<std::string>& disabledWorkTags = {}, bool withNeeds = true);
    // A Work tab row with the default priorities.
    WorkSettings defaultWorkSettings(const std::vector<std::string>& disabledWorkTags = {}) const;

    // One step for every worker.
    void step();

    // Commands. Return false, with a reason in plain words, when they can't be done.
    bool setPriority(Entity pawn, DefId workType, int priority, std::string& error);
    // Whether a pawn does the job it is given now: not in a mental break or a fist fight, not a prisoner, not on its way off
    // the map. False, with why in plain words. (Drafted or called up is for the caller: FighterSystem::beginJob.)
    bool takesOrders(Entity pawn, std::string& why) const;
    // A player order: haul this item to the best stockpile now, ending the pawn's current job.
    // Refused for the pawn the player controls directly (PlayerControl).
    bool orderHaul(Entity pawn, Entity thing, std::string& error);
    // PrioritizeWorkCommand: the work found at `cell` (or a cell beside it) starts now, and the pawn keeps at that work
    // around there (ForcedWork) until none is left. Fails when there is no work there it can do.
    // With `task` (a giver's task name, e.g. "Repair", from workHereOptions) only that task's work counts.
    bool orderWorkHere(Entity pawn, CellPos cell, std::string& error, const std::string& task = std::string());
    // What a right click at `cell` could make the pawn do (sneed 2026-12-06, RimWorld's "Prioritize ..." menu): one entry
    // per task with work there, closest first. Empty for a pawn that is drafted, steered, downed or doesn't work. Only
    // runs the scanners (cheap, read-only checks), so the UI may ask between steps.
    struct WorkHereOption {
        DefId workType;
        std::string task;
        Entity target = kNoEntity;  // the thing worked on, or none for a cell (sowing, mining)
        DefId targetDef;
        CellPos cell;
    };
    std::vector<WorkHereOption> workHereOptions(Entity pawn, CellPos cell);
    // The "Wear" line of that menu (sneed 2026-12-11, RimWorld's forced apparel): workHereOptions offers task
    // "Wear <defName>" for each kind of apparel at the cell the pawn may put on (a shelf holds several), and orderWorkHere
    // with that task (or just "Wear": the first that fits) walks there and puts it on;
    // the piece is then ForcedWear (its outfit never takes it off or swaps it). Fails when there is none or it can't.
    static constexpr const char* kWearTask = "Wear";
    static bool isWearTask(const std::string& task) { return task == kWearTask || task.rfind("Wear ", 0) == 0; }
    bool orderWear(Entity pawn, CellPos cell, const std::string& task, std::string& error);
    // "Load <defName>": ammo or grenades lying there that the pawn has room for (docs/design/launcher-ammo.md).
    static constexpr const char* kLoadTask = "Load";
    static bool isLoadTask(const std::string& task) { return task == kLoadTask || task.rfind("Load ", 0) == 0; }
    // A drafted pawn told to do one job on `target` (DraftOrderCommand, sneed 2026-12-05): the first work any of its
    // enabled work types offers on that target that makes a job of `type` (Rescue, CapturePrisoner, TendPatient) starts at
    // once. Fails when there is none (no bed, no medicine, can't reach it, someone else has it).
    bool orderDraftJob(Entity pawn, Entity target, JobType type, std::string& error);
    static constexpr float kForcedWorkRadius = 12.0f;
    // A built building that is damaged and may be repaired (not marked off with NoRepair, not coming down, not burning).
    bool wantsRepair(Entity building) const;
    // A built building the player may move (M): furniture, benches, machines; not walls, doors, floors or ship parts.
    bool movable(Entity building) const;
    // Why a building can't be moved to `to` facing `rot` (its own cells count as free), or empty when it can.
    std::string whyNotMove(Entity building, CellPos to, Rot4 rot) const;
    // MoveBuildingCommand.
    bool orderMove(Entity building, CellPos to, Rot4 rot, bool cancel, std::string& error);  // metres around the clicked cell (sneed: "12 tile radius")
    // A player order: walk beside this mortar or rocket launcher and man it (ArtilleryJobs.cpp, docs/design/artillery.md)
    // until ordered off. Refused for a pawn the player controls, one that is drafted or fighting, or no way to the gun.
    bool orderMan(Entity pawn, Entity building, std::string& error);
    // A player order: go and take this drug (an Ingest job; docs/design/drugs.md). Refused for a pawn the player controls.
    bool orderTakeDrug(Entity pawn, Entity thing, std::string& error);
    void setDrugs(DrugSystem* drugs) { drugs_ = drugs; }
    // Smoking and drinking together (docs/design/smoking.md). How the drug in this job's hand is taken (Things `drug.use`),
    // while it is taken; empty for food and every other job.
    const std::string& drugUse(const Job& job) const;
    // The wall right behind somebody who stands on this cell, as the step to it; 0, 0 for none.
    Dir8Step wallBehind(CellPos cell) const;
    // The rail or fence right before it to lean on, the same way, and how high it is (the def's `building.leanM`).
    Dir8Step railBefore(CellPos cell, float& height) const;
    // Who smokes on the next cell, on their feet and with this one; none when there is nobody (each has one mate at most).
    Entity smokesWith(Entity pawn) const;
    // Game seconds since it began to take what it took, 0 before it has.
    int64_t takingFor(Entity pawn) const;
    void setRaining(std::function<bool()> raining) { raining_ = std::move(raining); }
    // Called when a pawn has finished a smoke or a drink with others close by who have one too.
    void setShared(std::function<void(Entity, Entity, const std::string&)> shared) { shared_ = std::move(shared); }
    // Hands-on work (HandsOnCommand, docs/design/handson.md). What the controlled pawn would do with
    // its hands on this blueprint, frame or item (`thing`), else on the rock or plant in `cell`.
    HandsOnPlan planHandsOn(Entity pawn, Entity thing, CellPos cell) const;
    // Starts it (picking up is done at once). Refused with the plan's error, or "too far".
    bool handsOn(Entity pawn, Entity thing, CellPos cell, std::string& error);
    // Sets down what the pawn carries on `cell` if that is within reach and has room, else near its feet.
    bool handsOnPutDown(Entity pawn, CellPos cell, std::string& error);
    // Ends the pawn's hands-on job, if it has one.
    void handsOnStop(Entity pawn);
    // The player's own sleep (SleepCommand): the controlled pawn lies down in `bed` (within reach; its own or one
    // with a free slot, which it then owns) or on the ground where it stands (kNoEntity), as a hands-on LayDown job
    // that lasts until morning. Refused, with a reason, otherwise.
    bool handsOnSleep(Entity pawn, Entity bed, std::string& error);
    // Whether the pawn is lying down for the player's own sleep.
    bool sleepingByHand(Entity pawn) const;
    // How far along the pawn's job is, 0 to 1 (a swing of the pick, a plant, a frame); 0 with no job.
    float jobProgress(Entity pawn) const;
    // Holding the interact key on (sneed 2026-11-25, docs/design/handson.md "Holding on"): when a hands-on job is done,
    // the next target of the same kind (Mine, Chop, Cut, Harvest or Build) the controlled pawn can work on from where it
    // stands, within kHandsOnReachCells, the one nearest the way the player looks (viewX, viewY: any length, zero for
    // none) first, then the nearest. Unreal sends it back as the next HandsOnCommand, so it replays like any command.
    HandsOnTarget nextHandsOn(Entity pawn, HandsOnKind kind, float viewX, float viewY) const;
    // The downed pawn or corpse this pawn is carrying on a job now (rescue, capture, a corpse to haul or butcher: after it
    // was lifted and until it is put down); kNoEntity otherwise (docs/design/weapon-hold.md, "Carrying a body").
    Entity carryingPawn(Entity pawn) const;
    // How far a rescue or capture is through lifting or laying its body (for Unreal's carry animation).
    CarryView carryView(Entity pawn) const;
    // Whether this rescue or capture, about to lift them now, is carried in both arms (docs/design/pawn-carry.md).
    bool carriesInFront(Entity pawn, const Job& job) const;
    // Puts down what the pawn carries on the nearest free cell. Used when the player lets a colonist go.
    void putDown(Entity pawn) { dropCarried(pawn); }
    // Ends the job of any pawn mining, cutting or picking at this cell, as interrupted: the mark was
    // taken off (CancelDesignationsCommand).
    void cancelGatherAt(CellPos cell);
    // Ends the pawn's job, if it has one, as interrupted for `why`: reservations let go, what it
    // carried put down. Used when the player takes the pawn over (ControlPawnCommand).
    void interrupt(Entity pawn, const std::string& why);
    // Pawns that can't work for a moment (stunned, or winding up a power, X2): their job waits, they stand
    // still and don't think, and they go on where they were when it says no more.
    void setPauseGate(std::function<bool(Entity)> gate) { pauseGate_ = std::move(gate); }
    // A party (PartyJobs.cpp, docs/design/social.md): the pawn drops what it is doing, walks to `cell` and stays
    // there until game second `until`, gaining `joyPerHour` of its recreation need. Refused for a pawn that is
    // not a free colonist (player-controlled, lying down, no way to the cell).
    // Whether `cell` is a place the pawn could stand at a party.
    bool partyCellOk(Entity pawn, CellPos cell) const;
    // `seat`: what stands on the cell for it to sit or lie on, kept for it alone.
    bool startParty(Entity pawn, CellPos cell, int64_t until, float joyPerHour, std::string& error, Entity seat = kNoEntity);

    // Skill learning (docs/design/skills.md). Every job that uses a skill calls `learnSkill` each
    // second it works; `skillsNewDay` is Sim's midnight (daily XP total starts over, high skills decay).
    void skillsNewDay();
    // The skill the pawn's current job uses (a Skills `defName`), or empty for a job that uses none
    // (hauling, eating, sleeping...). The whole job counts, the walk to the work too.
    std::string activeSkill(Entity pawn) const;
    // Schedule: what a pawn does in an hour of the day (0 to 23).
    bool setSchedule(Entity pawn, int hour, ScheduleKind kind, std::string& error);
    // Bed ownership. `pawn` becomes an owner of `bed` (and stops owning any other bed); kNoEntity
    // takes every owner off the bed. Fails if the bed is full or either is not what it should be.
    bool assignBed(Entity bed, Entity pawn, std::string& error);
    // The bed a pawn owns, or kNoEntity.
    Entity bedOf(Entity pawn) const;
    // Where in it the pawn sleeps; false: not in this bed, or it can't be slept in now.
    bool bedSlotCell(Entity bed, Entity pawn, CellPos& out) const;
    // Overseeing a slave on the player's order (docs/design/overseeing.md).
    bool startOversee(Entity pawn, Entity slave, std::string& error);
    // Every step: takes the dead and the gone off the beds they owned.
    void freeBedsOfTheDead();
    // Who a pawn's partner is (its spouse, else its lover; the social system answers): a pawn joins its partner's bed
    // when there is a free slot in it, and two colonists who are not partners never share a bed (docs/design/lovin.md).
    void setPartnerOf(std::function<Entity(Entity)> partnerOf) { partnerOf_ = std::move(partnerOf); }
    // Whether the colony is in trouble now (the sim answers: a raid alarm, a fire at home): nobody lingers getting out of bed.
    void setEmergency(std::function<bool()> emergency) { emergency_ = std::move(emergency); }
    // Harems (docs/design/lovin.md): called before a pawn finds its bed (the beds swap for tonight's turn), and which free
    // beds a pawn picks first whatever the distance (a harem woman: the beds in her man's room).
    void setBeforeFindBed(std::function<void(Entity)> before) { beforeFindBed_ = std::move(before); }
    void setBedPreferred(std::function<bool(Entity, Entity)> preferred) { bedPreferred_ = std::move(preferred); }
    // Called just before a deconstructed building comes down (sneed 2026-12-11: it falls to pieces as if destroyed; the
    // Sim sends the wreck's look, without rubble or a second refund).
    void setBeforeDeconstruct(std::function<void(Entity)> before) { beforeDeconstruct_ = std::move(before); }
    const NeedRules& needRules() const { return rules_; }
    // Whether a cell is indoors decides where a pawn can stroll or watch the clouds (Recreation); without rooms
    // everywhere is outdoors.
    void setRooms(Rooms* rooms) { rooms_ = rooms; }
    void setTemperature(TemperatureSystem* temperature) { temperature_ = temperature; }
    // Places nobody goes to warm up or cool down: a ruin with its guards still in it (SiteSystem::unsafe).
    void setUnsafe(std::function<bool(CellPos)> unsafe) { unsafe_ = std::move(unsafe); }
    // A cyclone (docs/design/cyclone.md): `gale` says whether a cell is in the open under it or in its way, `shelter` whether one
    // keeps the wind out, the strong kind only with `strong`. Nobody goes out to work in the first; whoever is there seeks the second.
    void setGale(std::function<bool(CellPos)> gale, std::function<bool(CellPos, bool strong)> shelter) {
        gale_ = std::move(gale);
        galeShelter_ = std::move(shelter);
    }
    void setResearch(ResearchSystem* research) { research_ = research; }
    // Scanners and deep drills (DeepJobs.cpp, docs/design/deep-mining.md). Without it they are never worked.
    void setDeepResources(DeepResources* deep) { deep_ = deep; }
    DeepResources* deepResources() const { return deep_; }
    DeepWorkKind deepKindOf(Entity building) const;
    // Whether a research bench is linked to a powered facility of this name (docs/design/multi-analyzer.md): a building with
    // `building.researchFacility` == `facility` whose middle is within its `building.facilityRange` of the bench's middle.
    bool benchLinkedTo(Entity bench, const std::string& facility) const;
    // Whether a scanner or drill can be worked now; `why` says what is wrong if not.
    bool deepWorkable(Entity building, std::string& why) const;
    // Taming, training and feeding animals (HusbandryJobs.cpp, docs/design/husbandry.md). Without it nobody handles animals.
    void setHusbandry(Husbandry* husbandry) { husbandry_ = husbandry; }
    // Allowed areas (docs/design/areas.md): a pawn limited to one takes no work outside it.
    void setAreas(const Areas* areas) { areas_ = areas; }
    const Areas* areas() const { return areas_; }
    Husbandry* husbandry() const { return husbandry_; }
    // Milking and shearing (Breeding.h); without it nobody gathers from animals.
    void setBreeding(Breeding* breeding) { breeding_ = breeding; }
    Breeding* breeding() const { return breeding_; }
    // Hunting (HuntJobs.cpp, docs/design/hunting.md): hunters shoot through the combat system. Without it nobody hunts.
    void setCombat(CombatSystem* combat) { combat_ = combat; }
    CombatSystem* combat() const { return combat_; }
    // An animal that has learned to haul works through the job system with only the Hauling work type on. `on` false
    // takes it off again (ending its job). The gate says whether it may work now (awake, fed, unhurt).
    void setAnimalHauler(Entity animal, bool on);
    // A worker machine of the colony (docs/design/binders.md): a worker with only the work types of its `race.worker.work` on.
    // It only works and idles: no needs, clothes or doctoring. `on` false takes it off again.
    void setMachineWorker(Entity machine, bool on);
    float machineSpeed(Entity pawn) const;  // its `race.worker.speed`; 1 for anyone else
    void setAnimalWorkGate(std::function<bool(Entity)> gate) { animalGate_ = std::move(gate); }
    ResearchSystem* research() const { return research_; }
    // Medicine and medical care (MedicineJobs.cpp, docs/design/medicine.md); without it nobody tends or rescues.
    void setMedicine(MedicineSystem* medicine) { medicine_ = medicine; }
    MedicineSystem* medicine() const { return medicine_; }
    // Operations (SurgeryJobs.cpp, docs/design/surgery.md); without it nobody operates and patients don't wait in bed for surgery.
    // The room stats give the cleanliness of the room the patient lies in.
    void setSurgery(SurgerySystem* surgery) { surgery_ = surgery; }
    SurgerySystem* surgery() const { return surgery_; }
    void setRoomStats(RoomStats* roomStats) { roomStats_ = roomStats; }
    void setTalents(const TalentSystem* talents) { talents_ = talents; }
    float talentFactor(Entity pawn, const char* stat) const;  // 1 for a pawn with no talents
    // Inspired colonists craft better and tend for free (docs/design/inspirations.md).
    void setInspirations(InspirationSystem* inspirations) { inspirations_ = inspirations; }
    // Hard workers work faster, fast learners learn faster, a great memory forgets slower (docs/design/traits.md).
    void setTraits(const TraitBook* traits) { traits_ = traits; }
    // Times every work speed: worn armour's weight (docs/design/armour.md). Unset: 1.
    // Things at a place to explore that are used once (SiteSystem::usable, SiteSystem::use): the prompt, and the doing.
    using UsableThing = std::function<bool(Entity pawn, Entity thing, std::string& label, std::string& error)>;
    void setUsable(UsableThing ask, std::function<bool(Entity, Entity, std::string&)> act) { usable_ = std::move(ask); useThing_ = std::move(act); }
    // Ammo (Sim, docs/design/launcher-ammo.md): the kinds a pawn lacks, how many of one it has room for, and taking them.
    void setAmmo(std::function<std::vector<DefId>(Entity)> wanted, std::function<int(Entity, DefId)> room, std::function<bool(Entity, Entity, std::string&)> take) {
        ammoWanted_ = std::move(wanted);
        ammoRoom_ = std::move(room);
        takeAmmo_ = std::move(take);
    }
    void setGearWorkFactor(std::function<float(Entity)> f) { gearWorkFactor_ = std::move(f); }
    // What a department's head adds to research (which doesn't count gear); every other work has it in the gear factor.
    void setLeadFactor(std::function<float(Entity)> f) { leadFactor_ = std::move(f); }
    // Prisoners (PrisonerJobs.cpp, docs/design/prisoners.md); without it nobody captures, feeds or talks to prisoners, and prison
    // beds are ordinary beds.
    void setPrisoners(PrisonerSystem* prisoners) { prisoners_ = prisoners; }
    // The concubine role and its work (Attendants.h).
    void setTownLife(TownLife* townLife) { townLife_ = townLife; }  // what a town's people do beside their work (TownLife.h)
    TownLife* townLife() const { return townLife_; }
    // The wall shackles or frame a prisoner with nothing to do hangs in for a while (Captives.h): false if its cell has none free.
    void setShackles(std::function<bool(Entity, Job&)> shackles) { shackles_ = std::move(shackles); }
    void setEggLaying(EggLaying* eggs) { eggs_ = eggs; }  // the races whose women lay eggs (EggLaying.h)
    EggLaying* eggLaying() const { return eggs_; }
    bool dangerAt(const Position& at) const { return dangerNear_ && dangerNear_(at); }  // enemies about
    void setAttendants(AttendantSystem* attendants) { attendants_ = attendants; }
    AttendantSystem* attendants() const { return attendants_; }
    // A massage between two who get on (AttendantService::casual): whether it could be now, with a seat or bed for it, and its start.
    bool massageFits(Entity giver, Entity client) const;
    bool startMassage(Entity giver, Entity client);
    // Opens a work type that comes with a role to a pawn (at the default priority), or closes it again.
    void setWorkAllowed(Entity pawn, const std::string& workType, bool on);
    // Steps a rescue or capture takes to lift the downed pawn onto the back and to lay it down (PawnCarrier's, so every
    // carry looks the same, docs/design/pawn-carry.md); 0 (the default) lifts and lays at once.
    void setLiftTimes(int liftSteps, int laySteps) {
        liftSteps_ = frontLiftSteps_ = liftSteps;
        laySteps_ = frontLaySteps_ = laySteps;
    }
    // The same for a carry in both arms before the chest, and who takes one (PawnCarryRules): rescuing with no enemy near,
    // rescuing in a fight, capturing.
    void setFrontCarry(int liftSteps, int laySteps, bool rescue, bool inDanger, bool capture) {
        frontLiftSteps_ = liftSteps;
        frontLaySteps_ = laySteps;
        frontRescue_ = rescue;
        frontInDanger_ = inDanger;
        frontCapture_ = capture;
    }
    PrisonerSystem* prisoners() const { return prisoners_; }
    // Medics and firefighters on duty while the alarm is on (FieldCareJobs.cpp, docs/design/field-care.md). Without it
    // they work as usual.
    void setFieldCare(FieldCare* fieldCare) { fieldCare_ = fieldCare; }
    void setParty(PlayerParty* party) { party_ = party; }

    // Call before a thing is destroyed: ends the jobs that carry it or are done by it.
    void forget(Entity thing);
    // After loading a save: rebuilds the reservations from the jobs. Returns false, with
    // `error`, if two jobs hold the same target or a job waits for a path nobody looks for.
    bool afterLoad(std::string& error);
    // The last thing about the ground when a game is loaded: its trees were marked before it was saved.
    void earthLoaded() { earthMarked_ = map_.earthChanges(); }

    // The filth layer, for the cleaning job (CleanJobs.cpp, docs/design/room-stats.md); it also needs
    // `setRooms`. Without them nobody cleans. Cleaning is limited to indoor cells until the home area exists.
    void setFilth(Filth* filth) { filth_ = filth; }
    // Cleaning and repairing take the marks of age off too (docs/design/base-wear.md).
    void setBaseWear(BaseWear* wear) { baseWear_ = wear; }
    // Meals made by a bill remember their ingredients and may be poisoned; eating a poisoned meal may
    // give food poisoning (Spoilage.h). Without it neither happens.
    void setSpoilage(SpoilageSystem* spoilage) { spoilage_ = spoilage; }
    void setCrafting(CraftingSystem* crafting) { crafting_ = crafting; }
    CraftingSystem* crafting() const { return crafting_; }
    void setFarming(Farming* farming) { farming_ = farming; }
    void setRepair(RepairSystem* repair) { repair_ = repair; }
    RepairSystem* repair() const { return repair_; }
    Farming* farming() const { return farming_; }
    Filth* filth() const { return filth_; }
    // The fire layer, for the Firefighter work type's job (FireJobs.cpp, docs/design/fire.md). Without it nobody fights fires.
    void setFire(Fire* fire) { fire_ = fire; }
    Fire* fire() const { return fire_; }
    // The turrets and traps, for the Rearm job (DefenseJobs.cpp, docs/design/defense.md). Without it nobody rearms traps.
    void setDefense(DefenseSystem* defense) { defense_ = defense; }
    void setTopple(ToppleSystem* topple) { topple_ = topple; }  // knock-overs: the Upright order (solids.md)
    ToppleSystem* topple() const { return topple_; }
    // A knocked-over building marked Upright that a constructor should stand up.
    bool wantsUpright(Entity building) const;
    DefenseSystem* defense() const { return defense_; }
    Rooms* rooms() const { return rooms_; }
    // How fast a pawn cleans (1 is 100%): FilthRules.cleaningSpeed times its Manipulation.
    double cleaningSpeed(Entity pawn) const;

    HealthSystem& health() { return health_; }
    const HealthSystem& health() const { return health_; }

    // ---- Medicine (MedicineJobs.cpp), for the doctor, patient and rescue scanners and tests -----
    // The medicine a patient's care setting allows, for `doctor` to fetch: the strongest, then the nearest, that no
    // other pawn holds and the doctor can reach. kNoEntity if there is none.
    Entity findMedicine(Entity doctor, Entity patient) const;
    // ---- Surgery (SurgeryJobs.cpp) -------------------------------------------------------------
    // Whether a pawn belongs in a bed: it needs to rest (HealthSystem::needsRest) or has an operation planned.
    bool needsBedRest(Entity pawn) const;
    // Whether the patient lies in a bed now (downed on it, or resting or sleeping in it): where operations are done.
    bool lyingInBed(Entity patient) const;
    // The nearest part item of a def that nobody holds and `doctor` can reach, or kNoEntity.
    Entity findPartItem(Entity doctor, DefId def) const;
    // The first operation planned on `patient` that `doctor` can do now (skilled enough, part and medicine to hand), as a job.
    bool planOperation(Entity doctor, Entity patient, Job& out);
    // A bed slot `patient` can lie in, as seen by `helper` (who must be able to reach it): medical beds first, then
    // the patient's own bed, then a free unowned one; the nearest to the patient within each. `medicalOnly` leaves
    // out the rest. Beds nobody owns that aren't medical are not claimed.
    bool findPatientBed(Entity patient, Entity helper, bool medicalOnly, Entity& bed, CellPos& cell) const;
    // Whether a pawn other than `except` lies (downed, or in bed) in the cell.
    bool bedOccupied(CellPos cell, Entity except) const;
    // The bed building under a pawn standing in its cell, or kNoEntity.
    Entity bedUnder(Entity pawn) const;
    bool isMedicalBed(Entity bed) const;
    // Whether a powered vitals monitor (`building.vitalsMonitor`) stands in one of the 8 cells around the bed's footprint
    // (docs/design/vitals-monitor.md). One counts, more do not.
    bool bedMonitored(Entity bed) const;
    // Fire within `radius` cells of `cell` (or, with `pawn`, the pawn itself alight or `cell` hotter than its safe
    // range): nobody lies down there, and a sleeper there wakes up (C25: colonists burned in their beds in a flashstorm).
    bool fireNear(CellPos cell, int radius, Entity pawn = kNoEntity) const;
    static constexpr int kFireBedRadius = 2;  // fire this close to a bed keeps a pawn out of it and wakes one in it (ours)
    // A downed colonist on its own side, or a downed prisoner, that no bed holds and no fighter is fetching to cover (F10).
    bool needsRescue(Entity pawn) const;
    // Whether `pawn` had better not go to this patient by itself: it lies outside a bed with an enemy or a brood mound near
    // (FieldCareRules.rescueEnemyRadius, RimWorld's GenAI.EnemyIsNear). A medic on duty in an alarm has its own rules
    // (FieldCare::dutyAllows), and an order of the player's is carried out all the same.
    bool tooRiskyToReach(Entity pawn, Entity patient) const;
    // Whether a place is away from home with an enemy near it (Sim: RaidSystem::farFromHomeInDanger): nobody takes work there by themselves.
    void setFarDanger(std::function<bool(const Position&)> farDanger) { farDanger_ = std::move(farDanger); }
    // Somebody on an upper floor no stairs lead down from: once fed (or with nothing to eat there) they wait to climb down
    // (ParkourSystem::comeDown) instead of playing or working up there until they starve.
    void setCutOff(std::function<bool(Entity)> cutOff) { cutOff_ = std::move(cutOff); }
    // Ground beside a live torn wire (Wires::dangerAt): nobody works there by themselves, and who stands there steps off it.
    // A live wire shocked it: it gives up what it was at and keeps away from there for a while.
    void shockedByWire(Entity pawn);
    void setLiveWire(std::function<bool(const Position&)> liveWire) { liveWire_ = std::move(liveWire); }
    void setDangerNear(std::function<bool(const Position&)> dangerNear) { dangerNear_ = std::move(dangerNear); }
    // The food a warden should carry to a hungry prisoner: the best the prisoner may eat, the nearest of that kind, with how
    // many to bring. Fills `out` as a FeedPrisoner job; false if there is none.
    // A colonist the FeedPatients work brings food to (PrisonerJobs.cpp).
    bool feedablePatient(Entity patient) const;
    bool findFoodForPrisoner(Entity warden, Entity prisoner, Job& out);

    // ---- For scanners and tests -----------------------------------------------------------
    Things& things() { return things_; }
    Map& map() { return map_; }
    Zones& zones() { return zones_; }
    Construction& construction() { return construction_; }
    // True if pawns may dig or fill this corner now: no building plan and no tree on the cells round it.
    bool earthCornerFree(int corner) const;
    Plants& plants() { return plants_; }
    Mineables& mineables() { return mineables_; }
    Designations& designations() { return designations_; }
    BillSystem& bills() { return *bills_; }
    const BillSystem& bills() const { return *bills_; }
    // Fuel in buildings: burning, counting, refilling (Fuel.h, docs/design/fuel.md).
    FuelSystem& fuel() { return *fuel_; }
    // Transport pods (docs/design/transport-pods.md): the LoadPod job puts stacks in them.
    void setPods(TransportPodSystem* pods) { pods_ = pods; }
    // Graves, pods, instruments and the rest (FacilityJobs.cpp, docs/design/facilities.md); without it nobody buries the dead.
    void setFacilities(Facilities* facilities) { facilities_ = facilities; }
    Facilities* facilities() const { return facilities_; }
    // Filling graves in, funerals (BurialJobs.cpp, docs/design/burials.md).
    // Hanging wires (WireJobs.cpp, docs/design/power-wires.md).
    void setWires(Wires* wires) { wires_ = wires; }
    // Fishing and boats (WaterJobs.cpp, docs/design/fishing.md, boats.md).
    void setWaters(FishingSystem* fishing, BoatSystem* boats, AircraftSystem* aircraft, RidingSystem* riding) {
        fishing_ = fishing;
        boats_ = boats;
        boatHulls_ = aircraft;
        riding_ = riding;
    }
    void setFishBite(std::function<void(Entity, const std::string&, float)> fn) { fishBite_ = std::move(fn); }
    FishingSystem* fishing() const { return fishing_; }
    BoatSystem* boats() const { return boats_; }
    const AircraftSystem* boatHulls() const { return boatHulls_; }
    double fishingSpeed(Entity pawn) const;
    double fishingYield(Entity pawn) const;
    double manipulationOf(Entity pawn) const;  // the capacity, 1 whole (GatherJobs.cpp)
    int64_t calendarNow() const { return now(); }
    Wires* wires() const { return wires_; }
    // Swimming pools and swimming (PoolJobs.cpp, docs/design/pools.md); `swam` is told of everyone who had a good swim.
    void setPools(PoolSystem* pools, std::function<void(Entity)> swam) {
        pools_ = pools;
        swam_ = std::move(swam);
    }
    PoolSystem* pools() const { return pools_; }
    // Told when a pawn stops half-way up a pole.
    void setOffPole(std::function<void(Entity, const WirePose&)> fn) { offPole_ = std::move(fn); }
    // Where a pawn on a pole or a ladder at a wire's end is.
    WirePose wirePose(Entity pawn) const;
    void setBurials(Burials* burials) { burials_ = burials; }
    Burials* burials() const { return burials_; }
    void setGatherings(GatheringSystem* gatherings) { gatherings_ = gatherings; }
    GatheringSystem* gatherings() const { return gatherings_; }
    // Eats one of these off a table that was laid for it: a meal like any other to its stomach and its mood.
    void eatServed(Entity pawn, DefId meal, bool human);
    // Sends a pawn to stand at a graveside in `cell` until the funeral is over. False if it can't go.
    bool startFuneral(Entity pawn, Entity grave, CellPos cell);
    // Resonance and binder work (SpecialWork.h); startSpecial starts a Special job it has already looked over.
    void setSpecial(SpecialWork* special) { special_ = special; }
    bool startSpecial(Entity pawn, Job job, std::string& error);
    // A player order: walk to this building and use it (get in, charge up, speak). Prisoners can be sent too.
    bool orderUse(Entity pawn, Entity building, std::string& error);
    TransportPodSystem* pods() const { return pods_; }
    const FuelSystem& fuel() const { return *fuel_; }
    const DefDatabase& defs() const { return defs_; }
    // Buildings that draw power only work while they have it (docs/design/power.md). Until a grid is
    // set (some tests) nothing needs power.
    void setPower(const PowerGrid* power) { power_ = power; }
    bool buildingRuns(Entity building) const;
    float unpoweredSpeed(Entity building) const;
    int64_t now() const;

    // The pawn holding a target, or kNoEntity.
    Entity reservedBy(const JobTarget& target) const;
    bool reservedByOther(const JobTarget& target, Entity pawn) const;
    // A blueprint or frame that another pawn is bringing materials to: one deliverer at a time.
    bool deliveryReservedByOther(Entity site, Entity pawn) const;
    // The lowest free place for `pawn` among the builders of a frame (Construction::builderSlots), or -1 when it is full;
    // `others` gets the cells the other builders stand at or are walking to.
    int builderPlace(Entity frame, Entity pawn, std::vector<CellPos>* others) const;
    // Clothes (docs/design/apparel.md): outfits, putting on and taking off, stripping. Null: pawns
    // don't change clothes and there is nothing to strip.
    void setApparel(ApparelSystem* apparel) { apparel_ = apparel; }
    ApparelSystem* apparel() const { return apparel_; }
    // Work slows in the dark (docs/design/light.md). Null: it doesn't.
    void setLights(const Lights* lights) { lights_ = lights; }
    // A means of getting between the ground and the floating tops (WayOver.h), tried after the ones added before it.
    void addWay(WayOver* way) { ways_.push_back(way); }
    const std::vector<WayOver*>& ways() const { return ways_; }
    // Whether any of them would take the pawn there now, no path leading there.
    bool wayOver(Entity pawn, CellPos to) const;
    // Off the ground by one of them.
    bool underWay(Entity pawn) const;
    // Where a colonist goes from a floating top when there is nothing left to do (false: it stays).
    // Gliders (gliders.md section 4): colonists put a spare one in the bag, and leave cliffs by it when that is quicker.
    void setGlide(GlideSystem* glide, GlideWay* way) {
        glide_ = glide;
        glideWay_ = way;
    }
    void setHome(std::function<bool(Entity pawn, CellPos& home)> home) { home_ = std::move(home); }
    bool homeOf(Entity pawn, CellPos& home) const { return home_ && home_(pawn, home); }
    // The same for one a call has gone out for: it drops what it does and goes to the cell given (a craft waits for it, or it
    // flies up for somebody who can't get down).
    void setCalls(std::function<bool(Entity pawn, CellPos& to)> calls) { calls_ = std::move(calls); }
    // While deciding for a pawn: work on another level isn't looked at, but between the ground and a top for one with a means.
    bool offLevel(int there, int here) const;
    void setWindows(Windows* windows) { windows_ = windows; }  // docs/design/windows.md
    const Windows* windows() const { return windows_; }
    void setUpperFloors(UpperFloors* floors) { upperFloors_ = floors; }  // the "Remove ceiling" marks (WindowGiver)
    const UpperFloors* upperFloors() const { return upperFloors_; }
    // The factor on a pawn's work speed from the light where it stands (1 in daylight) and from its drugs (wake-up).
    float workFactor(Entity pawn) const;
    // The old name (work started before drugs also used it): the same factor.
    float lightWorkFactor(Entity pawn) const { return workFactor(pawn); }
    // How fast a pawn builds and takes down: its Construction skill's speed times its Manipulation.
    float constructionSpeed(Entity pawn, const char* skillName = "Construction") const;
    // `wires`: so does what lies beside a live torn wire (work is judged by its whole job instead, onLiveWire).
    bool avoiding(Entity pawn, const JobTarget& target, bool wires = true) const;
    // The towns on this map (docs/design/town-ai.md): the colony's pawns leave everything inside them alone (a town
    // at war with the colony is left out, so it can be looted). A town's own workers stay inside their town.
    void setTownAreas(std::vector<CellRect> areas) { townAreas_ = std::move(areas); }
    // True if `cell` is off limits to the pawn because of the towns: inside a town for the colony's pawns, outside its
    // own town for a town's worker.
    bool townBlocks(Entity pawn, CellPos cell) const;
    bool canReach(CellPos from, CellPos to) const;
    // Sets out for `goal` on foot (job.walk 1), or by another means if that is the only way and it has one (3).
    void setOut(Entity pawn, Job& job, CellPos goal);
    // Is the target somewhere a fire has made too hot for this pawn to go for a job of its own?
    bool tooHotToWork(Entity pawn, const JobTarget& target) const;

    // Gathering (GatherJobs.cpp, docs/design/mining.md). Whether a pawn can use its hands for
    // mining and cutting: its Manipulation capacity is above 0.
    bool canUseHands(Entity pawn) const;
    // Hands that work and a clear enough head. In RimWorld somebody this ill lies there; here it stays up, and as a doctor it
    // held its patient for three hours at a tenth of the speed (soak, 384 seed 7 day 4).
    bool fitToWork(Entity pawn) const;
    // Whether a designated plant can be harvested now: its def gives something and it has grown
    // to `plant.harvestMinGrowth`.
    bool harvestableNow(CellPos cell) const;
    // Where `pawn` would stand to work on `target`: a walkable cell next to it that `from` can
    // reach (the nearest, `from` itself if it is one), else the target itself if it is walkable and
    // reachable. False if there is none.
    bool touchCell(CellPos from, CellPos target, CellPos& out) const;
    // How fast `pawn` mines (1 is 100%): 4% plus 12% per Mining level, times its Manipulation.
    double miningSpeed(Entity pawn) const;
    // The tool the pawn fells trees and breaks rock with (docs/design/work-tools.md): a Mineaxe from its bag, its melee
    // weapon, or its hands, and how many times RimWorld's speed it gives. Mining a rock and felling a tree go at that.
    WorkToolChoice workTool(Entity pawn) const;
    // The tool the pawn has out of its toolkit now (docs/design/work-tools.md "The toolkit"): none without a toolkit in
    // its bag, off the job's working step, or on a job no toolkit tool fits. Felling and mining go by workTool instead.
    ToolkitTool toolkitTool(Entity pawn) const;
    // The toolkit's speed-up on the job in hand: WorkTools.toolkitFactor with a toolkit tool out, else 1.
    double toolkitFactor(Entity pawn) const;
    const WorkToolRules& workToolRules() const { return workTools_; }
    // Whether the pawn is on the working step of its job (at the rock, plant, frame or ground, not walking there).
    bool atWork(Entity pawn) const;
    // On the working step of any job that keeps the pawn in its place (at a bench, a patient, a meal, a game), once it is
    // there: what the everyday motions go by (WorkMotions.h).
    bool atItsPlace(Entity pawn) const;
    // How fast it cuts and picks: 1 + 0.05 per Plants level (WorkRules), times Manipulation, at least 10%.
    // Plant work per second before the tuning's speed-ups (plantWorkFactor): Plants skill by the
    // skill curve, Manipulation, light, health, traits, genes.
    double plantWorkSpeed(Entity pawn) const;
    // The share of a mineable's or plant's yield a pawn of this level gets: 1 + yieldPerLevel x level from WorkRules
    // `mining.` / `plants.` (sneed 2026-12-15), else RimWorld's yieldByLevel table.
    double yieldFactor(int level, bool plants = false) const;
    // The tuning's speed-up for work on this plant def: `work.treeFellingSpeed` for a tree, else `work.plantSpeed`.
    double plantWorkFactor(DefId plant) const;
    // A skill level of a pawn: from its Colonist record, `unskilledLevel` for a pawn with none.
    int skillLevel(Entity pawn, const char* skill) const;
    // Experience in a skill, scaled by the pawn's passion for it (the social system's, C20).
    void addSkillXp(Entity pawn, const char* skill, double xp) { learnSkill(pawn, skill, xp); }
    const SkillRules& skillRules() const { return skillRules_; }

    // How well an item is stored where it lies: its stockpile's priority if that stockpile takes
    // it, else Unstored. Unstored for an item off the map.
    StoragePriority storedPriority(Entity item) const;
    // How many more of `def` a cell can take: a full stack on an empty storage cell, the room
    // left on a stack of the same def, 0 for anything else (another def, a building that isn't
    // standable, a cell that can't be walked).
    int roomFor(DefId def, CellPos cell) const;
    // Storage buildings (docs/design/storage-buildings.md): shelves, racks, fridges, pallets. The storage building
    // covering `cell` (spawned, standing), or kNoEntity. Its cells hold up to its stacks of the items it takes.
    Entity storageBuildingAt(CellPos cell) const;
    // Whether a storage building takes items of `item` (its def's `stores` groups, StorageRules).
    bool storageTakes(Entity building, DefId item) const;
    // Whether `cell` is storage for `def`: a stockpile that allows it or a storage building that takes it.
    bool storageCellTakes(CellPos cell, DefId def) const;
    // Whether `cell` is in a stockpile or on a storage building (what colonists take gear from).
    bool inStorage(CellPos cell) const { return zones_.stockpileAt(cell) != nullptr || storageBuildingAt(cell) != kNoEntity; }
    // The stacks a storage building can hold in all (0: not a storage building).
    int storageStacks(Entity building) const;
    // Every storage building on the map (spawned, standing), in entity order; and the priority they store at.
    const std::vector<Entity>& storageBuildings() const;
    StoragePriority storageBuildingPriority() const { return storeBuildingPriority_; }
    // The best cell to store `def` brought from `from` by `pawn`: the highest priority above
    // `better`, then the nearest, that takes the def, has room, isn't held by another pawn and
    // can be reached from `from`. False if there is none.
    bool findStorageCell(DefId def, CellPos from, StoragePriority better, Entity pawn, CellPos& out) const;
    // Like findStorageCell, but only in the stockpile `zone` (any priority). False if it has no room, takes
    // no `def` or is gone.
    bool findStorageCellIn(uint32_t zone, DefId def, CellPos from, Entity pawn, CellPos& out) const;
    // How many of an item def a pawn can carry at once: its `carryingCapacity` (RimWorld's 75 kg when
    // the pawn def has none) over the def's `stats.mass`, at least 1. It may be more than one stack.
    int carryLimit(Entity pawn, DefId def) const;
    // What the pawn can carry in kg (docs/design/inventory.md): its def's `carryingCapacity`, times CarryRules
    // `protagonistFactor` for the protagonist, plus CarryRules `traitKg` for its traits, times the talents' pack mule.
    double carryCapacity(Entity pawn) const;
    double massOf(DefId def) const;
    // What one of `def` weighs for this pawn: `stats.mass` times the CarryRules `lighter` factors of its skills
    // (a miner carries mined stone lighter, a farmer crops, a fighter everything).
    double massFor(Entity pawn, DefId def) const;
    // The player's colonist picks resources up by walking past them (sneed 2026-11-17, docs/design/inventory.md
    // "Picking up resources"): whether `def` is one (CarryRules `autoPickUp`), how near it must lie (metres) and how
    // many game seconds apart it looks. Radius 0 turns it off (no CarryRules, or none set).
    bool autoPicksUp(DefId def) const {
        return def.valid() && def.value < carry_.autoPickUp.size() && carry_.autoPickUp[def.value] != 0;
    }
    float autoPickUpRadius() const { return carry_.autoPickUpRadius; }
    int autoPickUpEvery() const { return carry_.autoPickUpEvery; }
    double lighterFactor(Entity pawn, DefId def) const;
    // What one item entity (a whole stack) weighs for this pawn.
    double itemMassFor(Entity pawn, Entity item) const;
    // Everything the pawn carries but a hauled stack: the weapons on its body (P1), the bag and, with CarryRules,
    // the weapon in its hands and the apparel it wears.
    double gearMass(Entity pawn) const;
    // gearMass plus the hauled stack.
    double loadMass(Entity pawn) const;
    // What the pawn's walking speed is multiplied by for its load: 1 up to CarryRules `freeFraction` of its capacity
    // (0 without CarryRules), down to 1 - `carrySlowdown` at a full load, and further down past it (overloaded).
    float loadSpeedFactor(Entity pawn) const;
    // The mass of the weapons the pawn carries on its body (P1); it counts in the load.
    double bodyWeaponMass(Entity pawn) const;
    int stackLimit(DefId def) const;

private:
    std::vector<CellRect> townAreas_;  // setTownAreas

    // Repeat starts the job's steps again from the first (DoBill: another ingredient to fetch).
    enum class StepResult : uint8_t { Running, Next, Failed, Repeat };
    enum class JobEnd : uint8_t { Done, Failed, Interrupted };

    // `purpose` 1 is a delivery to a site; kBuilderPurpose + n the builder in place n (1, 2, ...) at a big frame; 0 is
    // everything else.
    struct TargetKey {
        uint32_t thing = 0xFFFFFFFFu;
        int x = 0;
        int y = 0;
        int level = 0;
        uint8_t purpose = 0;
        friend bool operator<(const TargetKey& a, const TargetKey& b) {
            if (a.thing != b.thing) return a.thing < b.thing;
            if (a.level != b.level) return a.level < b.level;
            if (a.y != b.y) return a.y < b.y;
            if (a.x != b.x) return a.x < b.x;
            return a.purpose < b.purpose;
        }
    };
    static TargetKey keyOf(const JobTarget& target, uint8_t purpose = 0);
    static constexpr int kBuilderPurpose = 8;
    static TargetKey builderKey(Entity frame, int place);
    // What a job holds while it runs, which no other pawn's scanner takes. Hauling: its item and
    // cell. Eating: the food and the chair's cell. Sleeping: the bed's cell. A delivery: its item
    // and site. Building and taking down: the frame or the building. A bill: the building and every
    // ingredient stack still to be fetched.
    static constexpr int kMaxReservations = 12;
    static int reservationsOf(const Job& job, TargetKey out[kMaxReservations]);

    // The think list: each node may give a job; the first that does wins (docs/design/jobs.md).
    using ThinkNode = bool (JobSystem::*)(Entity pawn, Job& out);
    bool thinkEmergency(Entity pawn, Job& out);
    bool thinkSelfTend(Entity pawn, Job& out);
    bool thinkNeeds(Entity pawn, Job& out);
    // An addict's dose, a scheduled one, or one for joy, as the pawn's drug policy says (DrugJobs.cpp, docs/design/drugs.md).
    bool thinkDrugs(Entity pawn, Job& out);
    // A SeekShelter job for a pawn outside its safe temperature: to the nearest reachable cell inside its comfortable
    // range (else its safe range). False if it is safe, or nowhere is.
    bool makeShelterJob(Entity pawn, Job& out);
    bool thinkSchedule(Entity pawn, Job& out);
    bool thinkApparel(Entity pawn, Job& out);
    // Cold (JobSystem temperature, docs/design/temperature.md): a pawn outside its safe range with hypothermia
    // setting in walks to the nearest room warm enough and stays until it has recovered.
    bool thinkTemperature(Entity pawn, Job& out);
    void interruptForCold(Entity pawn);
    bool seekWarmthJob(Entity pawn, Job& out);
    // A weapon lying about that the pawn has no weapon of the slot for (ApparelJobs.cpp).
    bool findLooseWeapon(Entity pawn, Job& out);
    // A colonist with no Mineaxe in its bag fetches the best one lying about (docs/design/work-tools.md): an EquipWeapon
    // job with `count` kJobsTakeTool, which puts it in the bag instead of the hands.
    bool findLooseTool(Entity pawn, Job& out);
    // Ammo from a stockpile for a launcher that has fired or a belt that has thrown (docs/design/launcher-ammo.md): an
    // EquipWeapon job with `count` kJobsTakeAmmo.
    bool findAmmo(Entity pawn, Job& out);
    bool ammoStocked(DefId ammo) const;
    bool orderLoad(Entity pawn, CellPos cell, const std::string& task, std::string& error);
    bool findLooseGlider(Entity pawn, Job& out);
    StepResult warmWait(Entity pawn, Job& job, std::string& why);
    bool thinkWork(Entity pawn, Job& out);
    // thinkWork's scan; `urgentOnly` asks only the emergency work types (doctor, patient...). With `dutyWork` (an
    // index in workTypes_) it asks only that work type, whatever its priority, and only targets FieldCare allows.
    bool thinkWorkPass(Entity pawn, Job& out, bool urgentOnly, int dutyWork = -1, int onlyWork = -1);
    // The next job of a pawn's ForcedWork, or false when that work is all done.
    void collectWorkHere(Entity pawn, CellPos cell, const std::string& task, std::vector<WorkCandidate>& found);
    bool thinkForcedWork(Entity pawn, const ForcedWork& forced, Job& out);
    // Tries the candidates (nearest first) and makes the first job that works out.
    bool pickCandidate(Entity pawn, Job& out, int dutyWork, bool ordered = false);
    bool workInFarDanger(Entity pawn, const WorkCandidate& c) const;
    // A Medic or Firefighter on duty (FieldCareJobs.cpp) instead of the think list: its duty's work on safe targets,
    // else StandBy at its place behind the line; a job it had that isn't its duty ends.
    void dutyStep(Entity pawn, int dutyWork);
    // One of the party that goes along with the player (FollowJobs.cpp) instead of the think list.
    void partyStep(Entity pawn);
    bool thinkPartyWork(Entity pawn, Job& out);
    bool thinkWorkNear(Entity pawn, Job& out, int workType, bool whatever);
    bool canDoWork(Entity pawn, int workType) const;
    StepResult followWork(Entity pawn, Job& job);
    // Every few seconds a pawn on a job it may drop (idling, hauling, cleaning, mining...) looks for emergency work:
    // a patient to tend, a downed colonist to carry to a bed.
    void interruptForEmergency(Entity pawn);
    bool thinkHome(Entity pawn, Job& out);
    bool thinkIdle(Entity pawn, Job& out);
    bool thinkComeDown(Entity pawn, Job& out);
    bool stepOffWire(Entity pawn);
    bool onLiveWire(const Job& job) const;
    bool liveWireAt(const JobTarget& target) const;
    // A town's people (TownLife.cpp): their own trade before the work there always is, and something to do when there is none.
    bool thinkTownFirst(Entity pawn, Job& out);
    bool thinkTownAfter(Entity pawn, Job& out);
    StepResult townChoreWork(Entity pawn, Job& job);
    // Eggs (EggLaying.cpp): after getting up, and before lying down; then the way to the store with it.
    bool thinkEggs(Entity pawn, Job& out);
    bool goToBed(Entity pawn, Job& out);
    StepResult eggWork(Entity pawn, Job& job);

    // Needs (NeedJobs.cpp). A pawn on a job it may drop (hauling, waiting, mining, cutting) is checked every step:
    // when it is hungry enough to eat or tired enough to sleep, the need job replaces its own.
    void interruptForNeeds(Entity pawn);
    ScheduleKind scheduleNow(Entity pawn) const;
    float sleepBelow(ScheduleKind slot) const;
    // `commit` false only asks whether there is food: a nutrient paste dispenser then makes no meal.
    bool findFood(Entity pawn, Job& out, bool commit = true);
public:
    // sneed (2026-11-16): the protagonist eats the best food in its bag by itself before it gets hungry
    // (needs.md "The protagonist eats from the bag"). Called for every pawn each step; does nothing for others.
    // Returns true if it ate.
    bool autoEatFromBag(Entity pawn);
private:
    // Whether a nutrient paste dispenser makes meals of it.
public:
    bool pasteTakes(DefId item) const { return pasteRaw_[item.value] != 0; }
private:
    // Nutrient paste (NutrientPaste.cpp, docs/design/nutrient-paste.md): the raw food in the hoppers beside a dispenser
    // (nutrition), and whether the dispenser could make a meal now (powered, with enough in its hoppers).
    float pasteStock(Entity dispenser) const;
    std::vector<CellPos> pasteHopperCells(Entity dispenser) const;
    // The free cell beside the dispenser where `pawn` would stand: the nearest it can reach. False if there is none.
    bool pasteSpot(Entity dispenser, Entity pawn, CellPos& cell) const;
    // Takes one meal's raw food out of the hoppers and puts the meal on `cell`.
    Entity dispensePaste(Entity dispenser, CellPos cell);
    // The chair, next to a table, that `pawn` would eat at when the food lies at `from`: the nearest
    // within NeedRules.eatSpotRadius that it can reach and nobody holds. kNoEntity if there is none.
    Entity findChair(Entity pawn, CellPos from, CellPos& cell) const;
    bool makeSleepJob(Entity pawn, Job& out);
    bool findBed(Entity pawn, Entity& bed, CellPos& cell);
    StepResult eat(Entity pawn, Job& job, std::string& why);
    StepResult lie(Entity pawn, Job& job, std::string& why);
    StepResult rise(Entity pawn, Job& job);
    bool failCheckIngest(Entity pawn, Job& job, std::string& why);
    bool failCheckLayDown(Entity pawn, Job& job, std::string& why);
    void wakeUp(Entity pawn, const Job& job);

    // Recreation (RecreationJobs.cpp, docs/design/recreation.md). thinkJoy is for an Anything hour with nothing
    // to do; the schedule's Joy hours call makeRecreationJob too.
    bool thinkJoy(Entity pawn, Job& out);
    bool makeRecreationJob(Entity pawn, Job& out, float playUntil);
    bool recreationSpot(Entity pawn, const RecreationActivity& activity, Job& out);
    bool strollCell(Entity pawn, CellPos& out, bool wander);
    bool fishingCell(Entity pawn, CellPos& out);
    bool isOutdoorsCell(CellPos cell) const;
    int recreationUsers(Entity building, Entity except) const;
    bool failCheckRecreate(Entity pawn, Job& job, std::string& why);
    StepResult play(Entity pawn, Job& job, std::string& why);
    bool failCheckParty(Entity pawn, Job& job, std::string& why);
    StepResult partyWork(Entity pawn, Job& job, std::string& why);

    // Research (ResearchJobs.cpp, docs/design/research.md). `site` is the bench, `cell` where the pawn sits.
    bool failCheckDeepWork(Entity pawn, Job& job, std::string& why);
    StepResult deepWork(Entity pawn, Job& job, std::string& why);
    bool deepOpenSky(Entity building) const;
    double deepDrillRadius(Entity building) const;
    bool failCheckResearch(Entity pawn, Job& job, std::string& why);
    StepResult researchWork(Entity pawn, Job& job, std::string& why);
    StepResult longScanWork(Entity pawn, Job& job, double speed);

    // Medicine jobs (MedicineJobs.cpp, docs/design/medicine.md). TendPatient: `thing` the patient, `site` the medicine
    // (the stack, then the carried part). Rescue: `thing` the downed patient, `chair` the bed and `cell` the bed's
    // cell. BedRest: `thing` the bed, `cell` its cell.
    bool failCheckTend(Entity pawn, Job& job, std::string& why);
    bool failCheckRescue(Entity pawn, Job& job, std::string& why);
    bool failCheckBedRest(Entity pawn, Job& job, std::string& why);
    bool failCheckOperate(Entity pawn, Job& job, std::string& why);
    // RepairLimb (artificial-limbs.md): `thing` the patient (the pawn itself for its own limb), `bill` the body part of the limb.
    bool failCheckRepairLimb(Entity pawn, Job& job, std::string& why);
    StepResult limbRepairWork(Entity pawn, Job& job, std::string& why);
    StepResult operateGoto(Entity pawn, Job& job, std::string& why);
    StepResult operatePickUp(Entity pawn, Job& job, std::string& why);
    StepResult operateDeposit(Entity pawn, Job& job, std::string& why);
    StepResult operateWork(Entity pawn, Job& job, std::string& why);
    StepResult operateFinish(Entity pawn, Job& job, std::string& why);
    StepResult walkToMedicine(Entity pawn, Job& job, std::string& why);
    StepResult pickUpMedicine(Entity pawn, Job& job, std::string& why);
    StepResult walkToPatient(Entity pawn, Job& job, std::string& why);
    StepResult tendWork(Entity pawn, Job& job, std::string& why);
    StepResult liftPawn(Entity pawn, Job& job, std::string& why);
    StepResult carryPawn(Entity pawn, Job& job, std::string& why);
    StepResult layPawn(Entity pawn, Job& job, std::string& why);
    StepResult bedRest(Entity pawn, Job& job, std::string& why);
    // Prisoners (PrisonerJobs.cpp). CapturePrisoner: `thing` the downed enemy, `chair` the prison bed, `cell` its cell (the Rescue
    // steps). FeedPrisoner: `thing` the food, `site` the prisoner. WardenInteract: `site` the prisoner.
    bool failCheckPrisoner(Entity pawn, Job& job, std::string& why);
    StepResult approachPrisoner(Entity pawn, Job& job, std::string& why);
    StepResult feedPrisonerWork(Entity pawn, Job& job, std::string& why);
    StepResult chatWork(Entity pawn, Job& job, std::string& why);
    // Attend (AttendantJobs.cpp): `site` who is looked after, `count` which service; once they are asked along, `thing` the
    // seat they go to for it, `chair` the one she takes herself, `cell` where she stands or sits.
    StepResult attendInvite(Entity pawn, Job& job, std::string& why);
    bool attendSeat(Entity pawn, Entity client, int service, Entity& seat, CellPos& seatCell, CellPos& stand) const;
    bool attendBeside(Entity pawn, const Footprint& footprint, int column, const bool (&sides)[2], bool preferPlus, CellPos& stand) const;
    bool attendChair(Entity pawn, Entity client, Entity& chair, CellPos& cell) const;
    bool failCheckAttend(Entity pawn, Job& job, std::string& why);
    StepResult attendWork(Entity pawn, Job& job, std::string& why);
    // A prisoner's thinking: sleep in its prison bed when tired, rest there when hurt, else stand about. It never works or looks for
    // food. The job is ticked by step().
    void stepPrisoner(Entity pawn);
    void restUnderPawn(Entity pawn);
    // Husbandry jobs (HusbandryJobs.cpp): fetch food (TameAnimal, TrainAnimal, FeedAnimal), walk up to the animal, then
    // work with it until the time is up; the animal is held still while the pawn is near.
    bool failCheckHandle(Entity pawn, Job& job, std::string& why);
    StepResult approachAnimal(Entity pawn, Job& job, std::string& why);
    StepResult handleWork(Entity pawn, Job& job, std::string& why);

    // Hunting (HuntJobs.cpp, docs/design/hunting.md). Hunt: `site` the animal. HaulCorpse: `thing` the corpse, `cell` where to put it
    // down (it follows the pawn's position while carried, as in a rescue). Butcher: `thing` the corpse, `site` the butcher table,
    // `bill` its bill, `cell` the cell beside the table where the pawn works.
    bool failCheckHunt(Entity pawn, Job& job, std::string& why);
    StepResult huntWork(Entity pawn, Job& job, std::string& why);
    bool failCheckHaulCorpse(Entity pawn, Job& job, std::string& why);
    StepResult dropCorpse(Entity pawn, Job& job, std::string& why);
    // Facilities (FacilityJobs.cpp). UseFacility: `site` the building, `cell` where the pawn stands. CarryToFacility: `thing` the
    // body or helpless person, `site` the building, `cell` beside it.
    bool thinkFacility(Entity pawn, Job& out);
    // Special jobs (SpecialWork.cpp): `bill` a SpecialKind, `thing` the item or machine, `site` where it meditates.
    bool thinkSpecial(Entity pawn, Job& out);
    bool failCheckSpecial(Entity pawn, Job& job, std::string& why);
    StepResult specialWork(Entity pawn, Job& job, std::string& why);
    bool failCheckFacility(Entity pawn, Job& job, std::string& why);
    StepResult facilityUse(Entity pawn, Job& job, std::string& why);
    StepResult facilityPut(Entity pawn, Job& job, std::string& why);
    // Wires (WireJobs.cpp): `bill` the wire's id, `site` the building at its first end, `cell` where the pawn stands at the
    // end it is at, `thing` the copper until it is in the wire.
    static int wireEndOf(const Job& job);  // 0 or 1 while it works at an end, else -1
    bool failCheckWire(Entity pawn, Job& job, std::string& why);
    StepResult wireWork(Entity pawn, Job& job, std::string& why);
    // Fishing and boats (WaterJobs.cpp).
    bool failCheckWater(Entity pawn, Job& job, std::string& why);
    StepResult fishWork(Entity pawn, Job& job, std::string& why);
    StepResult boardBoat(Entity pawn, Job& job, std::string& why);
    StepResult stowInBoat(Entity pawn, Job& job, std::string& why);
    StepResult wireGoTo(Entity pawn, Job& job, std::string& why);
    // Pools (PoolJobs.cpp). FillPool: `site` the pool's first cell, `cell` the bank, then the pool's edge.
    bool failCheckFillPool(Entity pawn, Job& job, std::string& why);
    StepResult poolBuckets(Job& job, bool pour);
    StepResult poolCarry(Entity pawn, Job& job, std::string& why);
    // Swimming for fun, inside Recreate: `thing` the pool's first cell (none in natural water), `cell` where it goes in.
    bool swimSpot(Entity pawn, const RecreationActivity& activity, Job& out);
    StepResult playSwim(Entity pawn, Job& job, bool done, std::string& why);
    // Burials (BurialJobs.cpp). GraveWork: `thing` the grave, `cell` beside it. Funeral: `site` the grave, `cell` where it stands.
    bool failCheckGrave(Entity pawn, Job& job, std::string& why);
    StepResult graveWork(Entity pawn, Job& job, std::string& why);
    bool failCheckFuneral(Entity pawn, Job& job, std::string& why);
    bool failCheckGatherPrep(Entity pawn, Job& job, std::string& why);  // GatherPrepJobs.cpp
    StepResult layTableWork(Entity pawn, Job& job, std::string& why);
    StepResult hangBuntingWork(Entity pawn, Job& job, std::string& why);
    StepResult funeralWork(Entity pawn, Job& job, std::string& why);
    bool failCheckButcher(Entity pawn, Job& job, std::string& why);
    StepResult butcherWork(Entity pawn, Job& job, std::string& why);
    StepResult butcherFinish(Entity pawn, Job& job, std::string& why);
    // The share of the meat and leather a butcher gets out of a corpse: RimWorld's butchery efficiency, 75% plus 2.5% per Cooking level,
    // times the Manipulation factor, within the rules' limits.
    double butcherEfficiency(Entity pawn) const;
    // Butchering in the field (sneed 2026-12-10, hunting.md): ButcherField `thing` the corpse, cut up where it lies in
    // HusbandryRules fieldButcherSeconds; the meat and leather go into the butcher's bag (bagNewItems). UnloadBag `thing`
    // the bag stack (meat or leather), `cell` the stockpile cell: out of the bag into the hands, then carried as a haul.
    bool failCheckButcherField(Entity pawn, Job& job, std::string& why);
    StepResult fieldButcherWork(Entity pawn, Job& job, std::string& why);
    StepResult fieldButcherFinish(Entity pawn, Job& job, std::string& why);
    bool failCheckUnloadBag(Entity pawn, Job& job, std::string& why);
    StepResult unloadTake(Entity pawn, Job& job, std::string& why);
public:
    // Puts `count` new items of `def` into the pawn's bag (joining stacks of the same def there), as many as fit under
    // its carry capacity; the rest are dropped beside it. Returns how many went into the bag.
    int bagNewItems(Entity pawn, DefId def, int count);
    // A raw meat or leather def some animal gives when butchered (what a colonist takes out of its bag to a stockpile).
    bool isButcherProduct(DefId def) const;
    // A bag stack of meat or leather the pawn should take to a stockpile (none for the player's own colonist), and the
    // stockpile cell for it. False if there is none or nowhere to put it.
    bool bagStackToUnload(Entity pawn, Entity& stack, CellPos& cell) const;
private:
    mutable std::vector<uint8_t> butcherProducts_;  // per def id: 1 a meat or leather def, built on first use

    // Gathering jobs (GatherJobs.cpp).
    bool failCheckGather(Entity pawn, Job& job, std::string& why);
    StepResult goToTouch(Entity pawn, Job& job, std::string& why);
    StepResult mineRock(Entity pawn, Job& job, std::string& why);
    StepResult removeFloorWork(Entity pawn, Job& job, std::string& why);
    StepResult windowWork(Entity pawn, Job& job, std::string& why);
    StepResult ceilingRemoveWork(Entity pawn, Job& job, std::string& why);
    StepResult plantWork(Entity pawn, Job& job, std::string& why);
    StepResult sowWork(Entity pawn, Job& job, std::string& why);
    void learnSkill(Entity pawn, const char* skill, double xp);
    int plantYield(Entity pawn, CellPos cell) const;
    void dropItems(DefId def, int count, CellPos cell);
    void gatherEvent(Entity pawn, PawnAction action, CellPos cell, DefId plant = DefId{}, const char* message = nullptr);
    void loadGatherRules();

    // Cleaning (CleanJobs.cpp).
    bool failCheckClean(Entity pawn, Job& job, std::string& why);
    StepResult cleanWork(Entity pawn, Job& job, std::string& why);

    // Firefighting (FireJobs.cpp).
    bool failCheckExtinguish(Entity pawn, Job& job, std::string& why);
    // Standing by on duty (FieldCareJobs.cpp): ends when the pawn is off duty.
    bool failCheckStandBy(Entity pawn, Job& job, std::string& why);
    StepResult extinguishWork(Entity pawn, Job& job, std::string& why);
    // Manning artillery (ArtilleryJobs.cpp).
    bool failCheckMan(Entity pawn, Job& job, std::string& why);
    StepResult manWork(Entity pawn, Job& job, std::string& why);
    // Rearming sprung traps (DefenseJobs.cpp).
    bool failCheckRearm(Entity pawn, Job& job, std::string& why);
    bool failCheckUpright(Entity pawn, Job& job, std::string& why);
    StepResult uprightWork(Entity pawn, Job& job, std::string& why);
    StepResult rearmWork(Entity pawn, Job& job, std::string& why);
    bool failCheckRepair(Entity pawn, Job& job, std::string& why);
    StepResult repairWork(Entity pawn, Job& job, std::string& why);
    bool failCheckMove(Entity pawn, Job& job, std::string& why);
    StepResult uninstallWork(Entity pawn, Job& job, std::string& why);
    StepResult installWork(Entity pawn, Job& job, std::string& why);

    void startJob(Entity pawn, Job job);
    void tickJob(Entity pawn);
    void endJob(Entity pawn, JobEnd end, const std::string& why);
    bool failCheck(Entity pawn, Job& job, std::string& why);
    StepResult runStep(Entity pawn, Job& job, std::string& why);
    StepResult flyThere(Entity pawn, Job& job, std::string& why);
    StepResult walkTo(Entity pawn, Job& job, CellPos goal, std::string& why);
    StepResult pickUp(Entity pawn, Job& job, std::string& why);
    StepResult place(Entity pawn, Job& job, std::string& why);
    StepResult deliver(Entity pawn, Job& job, std::string& why);
    StepResult buildWork(Entity pawn, Job& job, std::string& why);
    StepResult deconstructWork(Entity pawn, Job& job, std::string& why);
    // Bills (BillJobs.cpp): bring the ingredients, work, make the product.
    StepResult depositIngredient(Entity pawn, Job& job, std::string& why);
    StepResult billWork(Entity pawn, Job& job, std::string& why);
    StepResult billFinish(Entity pawn, Job& job, std::string& why);
    bool failCheckDoBill(Entity pawn, Job& job, std::string& why);
    // Clothes (ApparelJobs.cpp): walk to the clothes, put them on or take a worn piece off; and strip a
    // downed or dead pawn.
    StepResult apparelGoto(Entity pawn, Job& job, std::string& why);
    StepResult apparelWork(Entity pawn, Job& job, std::string& why);
    StepResult stripWork(Entity pawn, Job& job, std::string& why);
    bool failCheckApparel(Entity pawn, Job& job, std::string& why);
    // Refuel (FuelJobs.cpp, docs/design/fuel.md): fetch fuel, carry it to the building, put it in.
    StepResult refuelWork(Entity pawn, Job& job, std::string& why);
    bool failCheckRefuel(Entity pawn, Job& job, std::string& why);
    StepResult loadPodWork(Entity pawn, Job& job, std::string& why);
    bool failCheckLoadPod(Entity pawn, Job& job, std::string& why);
    // Earthworks (EarthJobs.cpp, docs/design/earthworks.md).
    StepResult earthWork(Entity pawn, Job& job, std::string& why);
    bool failCheckEarth(Entity pawn, Job& job, std::string& why);
    StepResult roofWork(Entity pawn, Job& job, std::string& why);
    bool failCheckRoof(Entity pawn, Job& job, std::string& why);
    void earthMoved(int corner, bool clearAll);
    void markEarthTrees();
    uint64_t earthMarked_ = 0;  // Map::earthChanges at the last marking; a loaded game takes it as done (earthLoaded)
    // RepairGear (GearJobs.cpp, docs/design/repair.md): carry the gear to a bench, mend it or fit a part.
    StepResult gearWork(Entity pawn, Job& job, std::string& why);
    bool failCheckGear(Entity pawn, Job& job, std::string& why);
    // MendWorn (GearJobs.cpp, docs/design/apparel-durability.md): a worn piece that is marked for repair, or tattered, is
    // mended at the nearest tailor bench with the material near it, while the pawn keeps it on. Called by thinkApparel.
    bool thinkMendWorn(Entity pawn, Job& out);
    // Puts the ingredients delivered so far back on the ground near the pawn.
    void returnIngredients(Entity pawn, const Job& job);
    // Makes `count` of an item def and puts it down on the nearest free cell near the pawn.
    // `madeFrom` is set for a bill's products: the spoilage system notes the ingredients on each new stack.
    // Makes `count` of an item def and sets them down by the pawn. A product (`recipe` set) is also made of its
    // stuff, given a quality and marked for its bill's stockpile (CraftingSystem::finishProduct).
    void dropNewItems(Entity pawn, DefId def, int count, const std::vector<BillUsed>* madeFrom = nullptr,
                      const Recipe* recipe = nullptr, uint32_t storeZone = 0);
    bool retargetStorage(Entity pawn, Job& job);
    void dropCarried(Entity pawn);
    // Puts what the pawn carries on `cell` if all of it fits there and no other pawn holds the cell.
    bool placeCarriedAt(Entity pawn, CellPos cell);
    // Whether a standing point is within kHandsOnReachCells of the rect; for a job, of what it works on.
    static bool handsReach(float x, float y, int level, const CellRect& rect);
    bool handsOnInReach(Entity pawn, const Job& job) const;
    bool handsOnPickUp(Entity pawn, Entity item, std::string& error);
    void reserve(Entity pawn, const Job& job);
    void gatherBeside(Entity pawn, Job& job, Entity carried);
    void release(Entity pawn, const Job& job);
    Entity claimantOf(const TargetKey& key, Entity leaving, Entity newcomer, int64_t newcomerStartedAt) const;
    void jobEvent(Entity pawn, const Job& job, bool started, const std::string& message);
    void pawnDid(Entity pawn, PawnAction action, Entity target);

    Map& map_;
    Things& things_;
    Pathfinder& pathfinder_;
    Zones& zones_;
    Construction& construction_;
    Plants& plants_;
    Mineables& mineables_;
    Designations& designations_;
    const DefDatabase& defs_;
    HealthSystem& health_;
    const NeedsSystem& needs_;
    const NeedRules& rules_;
    const GameTime& time_;
    const Lights* lights_ = nullptr;
    std::vector<WayOver*> ways_;
    GlideSystem* glide_ = nullptr;
    GlideWay* glideWay_ = nullptr;
    std::function<bool(Entity, CellPos&)> home_;
    std::function<bool(Entity, CellPos&)> calls_;
    Windows* windows_ = nullptr;
    UpperFloors* upperFloors_ = nullptr;
    int emergencyWork_ = -1;  // the Doctor work type's index, found on first use (thinkEmergency)
    ApparelSystem* apparel_ = nullptr;
    SimStats& stats_;
    std::vector<Event>& events_;

    Rooms* rooms_ = nullptr;
    TemperatureSystem* temperature_ = nullptr;
    std::function<bool(CellPos)> unsafe_;
    std::function<bool(CellPos)> gale_;
    std::function<bool()> raining_;
    std::function<void(Entity, Entity, const std::string&)> shared_;
    std::function<bool(CellPos, bool)> galeShelter_;
    std::function<bool(const Position&)> dangerNear_;
    std::function<bool(Entity)> cutOff_;
    std::function<bool(const Position&)> liveWire_;
    std::function<bool(const Position&)> farDanger_;
    ResearchSystem* research_ = nullptr;
    DeepResources* deep_ = nullptr;
    MedicineSystem* medicine_ = nullptr;
    SurgerySystem* surgery_ = nullptr;
    RoomStats* roomStats_ = nullptr;
    PrisonerSystem* prisoners_ = nullptr;
    AttendantSystem* attendants_ = nullptr;
    TownLife* townLife_ = nullptr;
    std::function<bool(Entity, Job&)> shackles_;
    EggLaying* eggs_ = nullptr;
    int liftSteps_ = 0;
    int laySteps_ = 0;
    int frontLiftSteps_ = 0;
    int frontLaySteps_ = 0;
    bool frontRescue_ = false;
    bool frontInDanger_ = false;
    bool frontCapture_ = false;
    Husbandry* husbandry_ = nullptr;
    const Areas* areas_ = nullptr;
    Breeding* breeding_ = nullptr;
    CombatSystem* combat_ = nullptr;
    std::function<bool(Entity)> animalGate_;
    std::function<bool(Entity)> pauseGate_;
    std::function<Entity(Entity)> partnerOf_;
    std::function<bool()> emergency_;
    std::function<void(Entity)> beforeFindBed_;
    std::function<void(Entity)> beforeDeconstruct_;
    std::function<bool(Entity, Entity)> bedPreferred_;
    InspirationSystem* inspirations_ = nullptr;
    const TraitBook* traits_ = nullptr;
    UsableThing usable_;
    std::function<bool(Entity, Entity, std::string&)> useThing_;
    std::function<float(Entity)> gearWorkFactor_;
    std::function<std::vector<DefId>(Entity)> ammoWanted_;
    std::function<int(Entity, DefId)> ammoRoom_;
    std::function<bool(Entity, Entity, std::string&)> takeAmmo_;
    std::function<float(Entity)> leadFactor_;
    const TalentSystem* talents_ = nullptr;  // build speed and carrying capacity (docs/design/talents.md)
    RecreationRules recreation_;
    std::unique_ptr<BillSystem> bills_;
    const PowerGrid* power_ = nullptr;
    std::unique_ptr<FuelSystem> fuel_;
    std::vector<std::unique_ptr<WorkGiver>> givers_;
    std::vector<WorkType> workTypes_;
    std::vector<uint8_t> standable_;  // per def id: a building pawns can stand on (storage allowed)
    // Storage buildings (docs/design/storage-buildings.md), per def id: stacks it holds in all (`storeShows.slots`),
    // stacks a cell (RimWorld's `storageStacksPerCell`), and which item defs it takes (empty: every item).
    std::vector<int> storeSlots_;
    std::vector<int> storePerCell_;
    std::vector<std::vector<uint8_t>> storeTakes_;
    StoragePriority storeBuildingPriority_ = StoragePriority::Preferred;
    // The storage buildings on the map, gathered once a step when a pawn first looks for storage.
    mutable std::vector<Entity> storeBuildings_;
    mutable bool storeBuildingsFresh_ = false;
    // The stacks on a storage building's cells (all of them, or one cell for a per-cell store).
    int storedStackCount(Entity building, CellPos cell) const;
    // The stack of `def` on `cell` with room left, or kNoEntity.
    Entity stackWithRoom(DefId def, CellPos cell) const;
    void loadStorageBuildings();
    std::vector<int> stackLimits_;    // per def id
    std::vector<double> masses_;      // per def id, `stats.mass` (1 if it has none)
    double carrySlowdown_ = 0.25;
    // CarryRules (docs/design/inventory.md); without the def, RimWorld's hauling load as before.
    struct CarryRules {
        bool present = false;
        double protagonistFactor = 1.0;
        double freeFraction = 0.0;
        double overloadSlowdown = 1.0;
        double overloadMinFactor = 0.2;
        double minFactor = 0.3;
        std::vector<std::pair<std::string, double>> traitKg;
        // Per skill level (sneed 2026-12-15, Mining): kg more capacity, and this share less of the load's slowdown.
        std::vector<std::pair<std::string, double>> skillKg;
        std::vector<std::pair<std::string, double>> skillSlowdownCut;
        struct Lighter {
            std::string skill;
            double perLevel = 0.0;
            int maxLevel = 20;
            std::vector<uint8_t> applies;  // per Things def id; empty: every item
        };
        std::vector<Lighter> lighter;
        std::vector<uint8_t> autoPickUp;  // per Things def id
        float autoPickUpRadius = 0.0f;
        int autoPickUpEvery = 10;
    } carry_;
    PhysiqueRules physique_;
    void loadCarryRules();
    // Per def id, from the Things defs (NeedJobs.cpp): food tiers (-1 not food), nutrition and how
    // long a sitting takes; the kinds of building.
    std::vector<int8_t> foodTier_;
    std::vector<float> nutrition_;
    std::vector<uint16_t> maxIngest_;
    std::vector<float> ingestSeconds_;
    std::vector<std::string> drugUse_;  // per def id: `drug.use`
    struct LeisureRules {  // DrugRules (docs/design/smoking.md)
        int spotRadius = 12;
        float farAway = 1.0f;
        float company = 9.0f;
        float companyM = 2.9f;
        float chair = 6.0f;
        float drinkChair = 9.0f;
        float wall = 3.0f;
        float rail = 4.0f;
        float openAir = 5.0f;
        float rain = 12.0f;
        float coldC = -5.0f;
        float cold = 9.0f;
        float whereOthersSleep = 12.0f;
        float whim = 2.5f;
    } leisure_;
    void loadLeisure();
    void sharedLeisure(Entity pawn, const std::string& use);
    // Where it has its smoke, drink or cup of tea: out.cell, and out.chair if on a seat. False: right where it lies.
    bool leisureSpot(Entity pawn, CellPos item, const std::string& use, Job& out) const;
    std::vector<uint8_t> isBed_;
    std::vector<uint8_t> isMedical_;  // per def id: a bed with `building.medical`
    std::vector<uint8_t> isTable_;
    std::vector<uint8_t> isChair_;
    std::vector<float> leanM_;  // per def id: 0, or how high it is to lean on
    std::vector<uint8_t> isHopper_;   // per def id: `building.hopper`
    std::vector<uint8_t> pasteRaw_;   // per def id: raw food a dispenser takes (not hay, not human flesh)
    std::vector<float> pasteCost_;    // per def id: a dispenser's `building.nutritionPerMeal`, else 0
    std::vector<DefId> pasteMeal_;    // per def id: the meal a dispenser makes (`building.mealDef`)
    // WorkRules and SkillRules (GatherJobs.cpp), with RimWorld's numbers when the defs are missing.
    struct GatherRules {
        double miningSpeedBase = 0.04;
        double miningSpeedPerLevel = 0.12;
        double hitDamage = 80.0;
        double hitSeconds = 144.0;
        double miningXpPerSecond = 0.048611;
        double plantSpeedBase = 0.08;
        double plantSpeedPerLevel = 0.115;
        double plantXpPerSecond = 0.059028;
        // Linear yields (sneed 2026-12-15); a negative per-level means "use yieldByLevel".
        double miningYieldBase = 1.0;
        double miningYieldPerLevel = -1.0;
        double plantYieldBase = 1.0;
        double plantYieldPerLevel = -1.0;
        // Our skill curve for plant work (WorkRules `plants.skillCurve`, sneed 2026-11-14): when set, speed is
        // `lowFraction` of the level-`highLevel` speed at `lowLevel`, rising evenly to all of it at `highLevel`,
        // scaled so a level-`normalLevel` pawn works at RimWorld's speed for that level. Off (RimWorld's straight
        // line) when `plantCurveHigh` is 0.
        int plantCurveLow = 1;
        int plantCurveHigh = 0;
        int plantCurveNormal = 8;
        double plantCurveLowFraction = 1.0 / 3.0;
        double constructionXpPerSecond = 0.173611;
        double growthYieldFloor = 0.5;
        int unskilledLevel = 8;
        std::vector<double> yieldByLevel;
        // Our speed-ups from data/tuning.json `values` (sneed's G2 playtest, docs/design/jobs.md "Work speed-ups"):
        // felling a tree, building and taking down, mining and bench work go this many times faster.
        double treeFellingSpeed = 1.0;
        double plantSpeed = 1.0;  // all other plant work: cutting, harvesting, sowing
        double constructionSpeed = 1.0;
        double miningSpeed = 1.0;
        double craftingSpeed = 1.0;
    } gather_;
    WorkToolRules workTools_;
    SkillRules skillRules_;
    int manipulationIndex_ = -1;  // position of the Manipulation capacity in Health::capacities, or -1
    std::map<TargetKey, Entity> reservations_;  // follows from the jobs; rebuilt on load
    std::set<TargetKey> contested_;             // targets that more than one job was on at once; rebuilt on load
    int64_t idleSeconds_ = 0;
    int64_t avoidSeconds_ = 0;
    int maxRepaths_ = 0;
    uint8_t defaultPriority_ = kDefaultPriority;
    Filth* filth_ = nullptr;
    BaseWear* baseWear_ = nullptr;
    Fire* fire_ = nullptr;
    DefenseSystem* defense_ = nullptr;
    ToppleSystem* topple_ = nullptr;
    TransportPodSystem* pods_ = nullptr;
    Facilities* facilities_ = nullptr;
    Burials* burials_ = nullptr;
    GatheringSystem* gatherings_ = nullptr;
    Wires* wires_ = nullptr;
    FishingSystem* fishing_ = nullptr;
    BoatSystem* boats_ = nullptr;
    AircraftSystem* boatHulls_ = nullptr;
    RidingSystem* riding_ = nullptr;
    std::function<void(Entity, const std::string&, float)> fishBite_;
    PoolSystem* pools_ = nullptr;
    std::function<void(Entity)> swam_;
    std::function<void(Entity, const WirePose&)> offPole_;
    SpecialWork* special_ = nullptr;
    FieldCare* fieldCare_ = nullptr;
    PlayerParty* party_ = nullptr;  // FollowJobs.cpp
    struct NearOnly {  // only work within `r` metres of (x, y); 0: anywhere
        float x = 0.0f;
        float y = 0.0f;
        float r = 0.0f;
    };
    NearOnly nearOnly_;
    SpoilageSystem* spoilage_ = nullptr;
    DrugSystem* drugs_ = nullptr;
    CraftingSystem* crafting_ = nullptr;
    Farming* farming_ = nullptr;
    RepairSystem* repair_ = nullptr;
    std::vector<Entity> order_;              // scratch: workers this step
    std::vector<WorkCandidate> candidates_;  // scratch: one think
};

// A work scanner, as RimWorld's WorkGiver_Scanner: offers targets, then makes a job on one.
// Named by the `tasks` of the WorkTypes defs; a task with no scanner yet gives no work.
class COLONY_API WorkGiver {
public:
    virtual ~WorkGiver() = default;
    // The task name in the WorkTypes defs, e.g. "HaulToStockpile".
    virtual const char* task() const = 0;
    // Appends every target that might have work for `pawn`, with its distance. Cheap checks only;
    // the job system then tries them nearest first and skips reserved, avoided and unreachable ones.
    virtual void scan(JobSystem& jobs, Entity pawn, std::vector<WorkCandidate>& out) = 0;
    // Makes the job on one target, or returns false if there is none after all.
    virtual bool makeJob(JobSystem& jobs, Entity pawn, const WorkCandidate& candidate, Job& out) = 0;
};

// The scanners that exist so far, one per task name. Later tasks add theirs here.
std::vector<std::unique_ptr<WorkGiver>> makeWorkGivers();
// The scanners for taming, training, slaughtering and feeding animals (HusbandryJobs.cpp).
void addHusbandryWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
// The scanners for the Warden work type: capturing, feeding and talking to prisoners (PrisonerJobs.cpp).
void addAttendantWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
void addPrisonerWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
// The scanners for hunting a marked wild animal and carrying its corpse to a stockpile (HuntJobs.cpp).
void addHuntWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
// The scanner that carries stacks into transport pods being loaded (PodJobs.cpp).
void addPodWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
void addEarthWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
// The scanner that carries the dead to graves and helpless people to pods (FacilityJobs.cpp).
void addFacilityWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
// The scanner that fills graves in, digs them up and lights pyres (BurialJobs.cpp).
void addGatherPrepGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
void addBurialWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
// The scanner that strings, mends and takes down hanging wires (WireJobs.cpp).
void addWireWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
// Those that fish, empty traps and nets, take boats out and load them (WaterJobs.cpp).
void addWaterWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
// The scanner that carries water to swimming pools (PoolJobs.cpp).
void addPoolWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
void addRoofWorkGivers(std::vector<std::unique_ptr<WorkGiver>>& givers);
// A butcher bill's job: the nearest corpse the bill may use (within its radius), carried to the table's `stand` cell. False if there is none.
bool makeButcherJob(JobSystem& jobs, Entity pawn, Entity building, const Bill& bill, CellPos stand, Job& out);
// Haul jobs, shared by the hauling scanner and the haul order: the job to store `item`, or false.
bool makeHaulJob(JobSystem& jobs, Entity pawn, Entity item, Job& out);

}  // namespace colony
