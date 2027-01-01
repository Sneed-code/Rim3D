#pragma once

#include "ColonySim/GearChoice.h"
#include "ColonySim/OutfitLook.h"
#include "ColonySim/Api.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Cover.h"
#include "ColonySim/BillMode.h"
#include "ColonySim/Entity.h"
#include "ColonySim/FightResponse.h"
#include "ColonySim/Gait.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Needs.h"
#include "ColonySim/AbilityTuning.h"
#include "ColonySim/QuestTuning.h"
#include "ColonySim/Trade.h"
#include "ColonySim/WeaponSlot.h"
#include "ColonySim/Zones.h"
#include "ColonySim/SpawnWish.h"

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace colony {

// Unreal to sim: the only way anything outside the sim changes game state. Sim::submit queues a
// command; it is applied at the start of the next step and logged, so a replay (seed plus the
// command log) gives the same game. See docs/design/bridge.md, which says how to add one.

// Dev command: makes a thing from a Things def and puts it on the map, like RimWorld's dev-mode
// spawn. `cell` is where Things::spawn puts it (a building's footprint origin). Fails if the def
// is unknown or the thing can't go there.
struct SpawnThingCommand {
    std::string def;
    CellPos cell;
    int count = 1;
    Rot4 rot = Rot4::North;
};

// Dev command: destroys a thing. Fails if it no longer exists. Jobs using it end or fail.
struct DestroyThingCommand {
    Entity thing = kNoEntity;
};

// Direct control (task U9, docs/design/protagonist.md): the player takes over one colonist. Its
// job ends and the job system leaves it alone until control is let go. Only one colonist is
// controlled at a time: taking a second lets the first go. `pawn` = kNoEntity lets go of whoever is
// controlled. Fails if the thing is not a living colonist on the map.
struct ControlPawnCommand {
    Entity pawn = kNoEntity;
};

// Where the player's body wants to be (metres, on its level), sent every step while a colonist is
// controlled. The sim moves the pawn there, at most kDirectMaxStep metres a step, and keeps it
// out of walls and off ground it can't walk: a blocked move slides along the wall or stops. The
// pawn's velocity becomes the distance it really moved, which Unreal animates from. Fails if the
// pawn is not the controlled one or the position is not a number.
struct DirectMoveCommand {
    Entity pawn = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
};

// The player's colonist takes the stairs or ladder it stands at (U17, docs/design/levels.md): from
// the cell at either end of a level link, the link whose other end lies most nearly along (dx, dy)
// (any length; zero or not a number takes the first). The sim climbs it the way it climbs any pawn,
// at the link's share of its walking speed, and DirectMove is ignored until it stands at the other
// end. Fails if the pawn isn't the colonist under direct control, is downed, rolling or climbing
// already, or no link starts at its cell within 60 degrees of that direction.
struct ClimbCommand {
    Entity pawn = kNoEntity;
    float dx = 0.0f;
    float dy = 0.0f;
};

// The farthest a controlled pawn moves in one step: 0.5 m, which is 15 m/s at 1x, over three times
// the fastest pawn. Longer requests are cut to this.
inline constexpr float kDirectMaxStep = 0.5f;

// Dev command: hurts a pawn, like RimWorld's dev-mode damage tool. `damageType` is a DamageTypes
// def ("Bullet", "Cut", "Blunt"...), `amount` hit points of damage, `part` an index into the
// pawn's body (Bodies def, depth-first, torso 0) or -1 to pick at random as a hit would. Fails if
// the pawn has no body, is dead, the type is unknown or the part is missing. Real damage comes
// from combat (F2), not from commands.
struct DamagePawnCommand {
    Entity pawn = kNoEntity;
    std::string damageType;
    float amount = 0.0f;
    int part = -1;
};

// Dev command: tends all of a pawn's untended injuries at this quality (0 to 1 and up), as a
// doctor will once medicine is in. Fails if the pawn has no body, is dead, or has nothing to tend.
struct TendPawnCommand {
    Entity pawn = kNoEntity;
    float quality = 1.0f;
};


// Work tab: sets a pawn's priority for a work type (a WorkTypes defName): 0 off, 1 first to 4 last.
// Fails for a pawn that doesn't work, an unknown work type, or work the pawn can never do.
struct SetWorkPriorityCommand {
    Entity pawn = kNoEntity;
    std::string workType;
    int priority = 3;
};

// Makes a stockpile zone of the cells in `area` that can hold one (walkable, in no zone yet).
// Its id is the next zone id: 1, 2, 3... in the order zones are made. Fails if no cell qualifies.
struct CreateStockpileCommand {
    CellRect area;
    StoragePriority priority = StoragePriority::Normal;
};

// Takes the cells in `area` out of every zone; zones left empty are deleted. Fails if no cell was
// in a zone.
struct RemoveZoneCellsCommand {
    CellRect area;
};

// Fails for an unknown zone or the Unstored priority.
struct SetStockpilePriorityCommand {
    ZoneId zone = kNoZone;
    StoragePriority priority = StoragePriority::Normal;
};

// Lets a stockpile take an item def (a Things defName), or not.
struct SetStockpileAllowedCommand {
    ZoneId zone = kNoZone;
    std::string def;
    bool allowed = true;
};

// A player order, RimWorld's "prioritize hauling": the pawn drops what it is doing and hauls this
// item to the best stockpile. Fails if it can't (unreachable, no room, another pawn has it).
struct OrderHaulCommand {
    Entity pawn = kNoEntity;
    Entity thing = kNoEntity;
};

// Schedule tab: what a pawn does in one hour of the day (0 to 23). Fails for a pawn with no
// schedule (it needs food and rest, so the defs must have a NeedRules def) or a bad hour.
struct SetScheduleCommand {
    Entity pawn = kNoEntity;
    int hour = 0;
    ScheduleKind kind = ScheduleKind::Anything;
};

// Bed ownership: `pawn` owns `bed` (and gives up any other bed). `pawn` kNoEntity takes every
// owner off the bed. Fails if the bed is full or either is not what it should be.
struct AssignBedCommand {
    Entity bed = kNoEntity;
    Entity pawn = kNoEntity;
};

// Plans a building (RimWorld's blueprint): `def` is a Things building, `stuff` the Things item it is
// made of ("" for a building that takes no stuff, like the stove), `cell` where its footprint starts
// (lowest x and y), `rot` which way it faces. Pawns with Construction work bring the materials and
// build it (docs/design/construction.md). Fails for an unknown def or stuff, a stuff that doesn't
// fit, or a footprint that is off the map, on water or rock, on a building or on another plan.
struct PlaceBlueprintCommand {
    std::string def;
    std::string stuff;
    CellPos cell;
    Rot4 rot = Rot4::North;
};

// Takes back a plan: a blueprint or a frame goes away and what was delivered to it is put on the
// ground; a building marked for deconstruction is unmarked. Fails if `thing` is none of those.
struct CancelBuildCommand {
    Entity thing = kNoEntity;
};

// Marks a finished building to be taken down; a pawn with Construction work does it and the
// materials come back (half of them). Fails if `thing` isn't a building, or is marked already.
struct DeconstructCommand {
    Entity thing = kNoEntity;
};

// Puts a gun in a pawn's hands or apparel on it (docs/design/combat.md); what it replaces is
// dropped where the pawn stands. The item may lie on the map. Fails if the pawn has no body, is
// dead, or the item is neither a gun nor apparel or is someone else's. Later the job system
// fetches gear itself; this is for the start, tests and dev mode.
struct EquipCommand {
    Entity pawn = kNoEntity;
    Entity item = kNoEntity;
    // A one-handed melee weapon picked up while one is in the hands and the off hand is empty goes in the off hand
    // (dual wielding, sneed 2026-12-10) instead of replacing it. The player's E key sets this.
    bool dualWield = false;
};

// Shoots. With `target` a pawn on the map, at its chest at each shot; otherwise at the point
// (x, y, z) in metres (z above sea level, like Snapshot heights). `player` is the protagonist's
// own trigger: fires at once with the gun's own spread (the player aims). Otherwise the pawn aims
// for the gun's warm-up and its Shooting skill sets the spread. Fails if the pawn has no gun, is
// downed, or is mid-burst or cooling down.
struct ShootCommand {
    Entity pawn = kNoEntity;
    Entity target = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    bool player = false;
    // Player shots: the drawn body part under the crosshair (CombatSystem DrawnAim, docs/design/aiming.md). `aimPawn`
    // none for an ordinary shot at the point. The spot: metres east (dx) and north (dy) of the aimed pawn's position
    // and up from the ground under it.
    Entity aimPawn = kNoEntity;
    int aimPart = -1;
    float aimDx = 0.0f;
    float aimDy = 0.0f;
    float aimUp = 0.0f;
    // A charged gun (its def's `charge` block, the charge lance): the seconds the player held the trigger before this
    // shot; 0 for none. More damage, up to the block's maxDamageFactor at maxSeconds.
    float charge = 0.0f;
};

// Stands, crouches or lies down: changes the pawn's hitboxes, muzzle height and what hides it
// (docs/design/cover.md). Fails if the thing is not a pawn.
struct SetStanceCommand {
    Entity pawn = kNoEntity;
    Stance stance = Stance::Standing;
};

// Marks the cells in `area` for work (task C3, docs/design/mining.md): Mine marks rock and ore,
// CutPlant any plant, HarvestPlant plants that give something. Cells that don't suit the kind are
// left out; a cell already marked changes to this kind. Fails if no cell qualified. The designation
// is the player's order: any colonist with the work type switched on takes it, nearest first.
struct DesignateCommand {
    CellRect area;
    DesignationKind kind = DesignationKind::Mine;
    bool treesOnly = false;  // CutPlant only: mark just the trees (RimWorld's "Chop wood"), not the grass and bushes
};

// Takes the marks off the cells in `area`; with a kind, only marks of that kind. Fails if there
// was none. A colonist working on a cancelled mark stops.
struct CancelDesignationsCommand {
    CellRect area;
    DesignationKind kind = DesignationKind::None;  // None: every kind
};

// Fighter AI (F4, docs/design/fighters.md). Drafts one of the player's pawns (its job ends and it
// fights: takes cover, shoots the nearest threat, falls back when outnumbered), or with `drafted`
// false sends it back to work. Fails if it isn't the player's pawn on the map, is downed, or is
// drafted (undrafted) already.
struct DraftCommand {
    Entity pawn = kNoEntity;
    bool drafted = true;
};

// A drafted pawn goes to `cell` and holds there, taking the best cover within a couple of metres.
// Fails if the pawn isn't drafted or can't get there.
struct MoveOrderCommand {
    Entity pawn = kNoEntity;
    CellPos cell;
};

// A drafted pawn shoots `target` whenever it can; kNoEntity lets it pick its own targets again.
// Fails if the pawn isn't drafted or the target isn't a living pawn on the map.
struct AttackOrderCommand {
    Entity pawn = kNoEntity;
    Entity target = kNoEntity;
};

// Dev command until raids (F6) bring real factions: puts a pawn on a side. Every faction other
// than the player's (1) is hostile to all others; its pawns fight at once and advance on their
// enemies. Back on side 1 the pawn works again. Fails for faction 0 or a thing that isn't a pawn.
struct SetFactionCommand {
    Entity pawn = kNoEntity;
    uint32_t faction = 1;
};

// Dev command: makes a humanlike pawn one of another lineage (a Lineages defName), as a lineage
// graft will once there are grafts. Only its looks change (docs/design/looks.md). Fails for a
// pawn without looks or an unknown lineage.
struct SetLineageCommand {
    Entity pawn = kNoEntity;
    std::string lineage;
};

// Reloads the pawn's gun now rather than when it runs dry (F5, docs/design/aiming.md): the
// protagonist's reload key, or a tactical reload. Fails if the pawn has no gun with a magazine, the
// magazine is full, or the pawn is downed, mid-shot or reloading already.
struct ReloadCommand {
    Entity pawn = kNoEntity;
};

// Puts a bill on a work building (the stove): make `recipe` (a Recipes defName) `count` times
// (`Count`), until `count` of the product lie on the map (`UntilHave`), or forever. `count` is
// ignored for Forever. Pawns with the recipe's work type do bills in the order listed
// (docs/design/bills.md). Fails if the building is not a finished building that can make the
// recipe, the recipe or count is wrong, or the building already has the most bills it can hold.
struct AddBillCommand {
    Entity building = kNoEntity;
    std::string recipe;
    BillMode mode = BillMode::Count;
    int count = 1;
};

// Takes a bill off a building by the id the snapshot shows. Fails if there is no such bill.
struct RemoveBillCommand {
    Entity building = kNoEntity;
    uint32_t bill = 0;
};

// Changes a bill's mode and count and whether it is suspended (paused). Fails like AddBill.
struct SetBillCommand {
    Entity building = kNoEntity;
    uint32_t bill = 0;
    BillMode mode = BillMode::Count;
    int count = 1;
    bool suspended = false;
};

// Hands-on work (task U10, docs/design/handson.md): what the controlled colonist does with its
// hands. Work: start the sim's own job on what the player looks at, in place (no walking): `thing` is
// a blueprint, a frame or an item, else `cell` is a rock to mine or a plant to chop or pick. The job
// runs while the player stays within kHandsOnReachCells and ends when it is done, or on Stop. Picking up
// is instant. PutDown: set down what the colonist carries on `cell` (else near its feet). Fails if
// the pawn is not the controlled one, the target is out of reach or taken, or there is nothing to do.
enum class HandsOnMode : uint8_t { Work, PutDown, Stop };

struct HandsOnCommand {
    Entity pawn = kNoEntity;
    HandsOnMode mode = HandsOnMode::Work;
    Entity thing = kNoEntity;
    CellPos cell;
};

// Lays a floor (a Terrain def whose designationCategory is Floors, by defName) on every cell of `area`
// that can take one (walkable ground), replacing what is there; an empty `floor` takes floors off
// instead. Instant for now: the architect's floor tool and the work to lay one come later
// (docs/design/room-stats.md). Fails if no cell changed or the floor is unknown.
struct PlaceFloorCommand {
    CellRect area;
    std::string floor;
};

// Dev command: adds `layers` of filth (a Filth defName: Dirt, Blood, Ash...) to a cell. Fires, fights
// and spills make filth through the sim; this is for tests and the console. Fails for an unknown kind
// or a cell that can't hold filth (rock, water, a wall) or is already as thick as it gets.
struct AddFilthCommand {
    CellPos cell;
    std::string kind;
    int layers = 1;
};

// How far a controlled colonist can work with its hands: two cells (sneed 2026-11-25; the player only, the sim's own
// colonists walk up beside the target). Counted from the cell the colonist stands in to the nearest cell of the rock,
// plant, frame, bed or item, diagonals too: a 5 by 5 square round the feet.
inline constexpr int kHandsOnReachCells = 2;

// Power (task E5, docs/design/power.md): opens or closes a switch, or flicks a consumer or generator on
// or off. Fails if the building has nothing to switch.
struct FlickCommand {
    Entity thing = kNoEntity;
    bool on = true;
};

// Dev command, and what the events task T3 will send: a short circuit at a building on a net. Empties
// the net's batteries and destroys the building if it is a conduit or a switch.
struct ShortCircuitCommand {
    Entity thing = kNoEntity;
};

// Research (task C21, docs/design/research.md): picks the project the colony works on; an empty name puts
// the current one down (its progress is kept). Fails for a project that doesn't exist, is done or has
// prerequisites missing.
struct SetResearchCommand {
    std::string project;
};

// Dev command: a project is done at once, whatever it needs. Fails for a project that doesn't exist.
struct UnlockResearchCommand {
    std::string project;
};

// Throws a grenade (task F9, docs/design/explosives.md): the pawn winds up, then throws one grenade of
// `item` (a Things defName; empty for the first kind on its belt) at the ground under `target` if that
// is a pawn on the map, else at the point (x, y) in metres. `player` is the protagonist's own throw: no
// wind-up. Fails if the pawn has no such grenade, is downed, knocked down or mid-shot, or is still
// cooling down from its last throw.
struct ThrowCommand {
    Entity pawn = kNoEntity;
    std::string item;
    Entity target = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
    bool player = false;
};

// Dev command: a blast now at (x, y) on the ground, as if a grenade went off there. `damageType` is a
// DamageTypes defName ("Bomb"). Fails for an unknown type, a point off the map or a radius or damage
// of 0 or less. `projectile` (a Projectiles defName, optional) names what burst, for its look, sound and gas
// (docs/design/gas.md); with one, a damage of 0 is allowed (a smoke or tox shell).
struct ExplodeCommand {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 1.9f;
    float damage = 50.0f;
    std::string damageType = "Bomb";
    float penetration = 0.1f;
    std::string projectile;
};

// Raids (F6, docs/design/raids.md). Dev command until the narrator sends raids: a raid of
// `faction` (a Factions defName) worth `points` raid points (0: what the colony is worth now, by
// RimWorld's rule) walks in at `edge` (0 north, 1 east, 2 south, 3 west, -1 any) and attacks.
// Fails for an unknown faction or edge, or when there is no way in from that edge.
struct StartRaidCommand {
    std::string faction = "Pirate";
    float points = 0.0f;
    int edge = -1;
};

// Chitinid and Remnant threats (docs/design/monsters.md). `kind` is "Infestation" (brood mounds grow
// near the colony and their insects hunt), "RemnantCluster" (a fortress falls out of the sky, MechClusters.h),
// "RemnantRaid" (war machines walk in at `edge`, as for StartRaidCommand) or "RemnantSkyRaid" (they drop near the colony), worth `points` (0: what the colony is worth now).
// "CallBoss:<def>" calls one of the Remnant's commanders down with its escort, as a binder does (fails with the reason when
// it may not: ClusterSystem::canCallBoss); "Boss:<def>" does it without asking (dev).
struct StartThreatCommand {
    std::string kind = "Infestation";
    float points = 0.0f;
    int edge = -1;
};

// The colony alarm: on calls every colonist to its defense role, off sends them back to work. It
// also sounds by itself when a colonist spots an enemy, and stops when the enemies are gone or
// fleeing; one the player sounded stays on until the player stops it. Fails if it already is.
struct SoundAlarmCommand {
    bool on = true;
};

// What a colonist does when the alarm sounds: 0 Defender, 1 Shelter, 2 Keep working, 3 Medic, 4 Firefighter
// (DefenseRole in Raids.h; the last two docs/design/field-care.md). A Defender can have a defense spot it holds.
// Fails for a pawn that isn't the colony's, a spot for another role, a spot nobody can stand on, or a Medic or
// Firefighter who can't do that work.
struct SetDefenseRoleCommand {
    Entity pawn = kNoEntity;
    uint8_t role = 0;
    bool hasSpot = false;
    CellPos spot;
};

// Marks the room at `cell` as the shelter for Shelter colonists, or with `clear` takes the mark off.
// Fails if the cell is not in a room under a roof.
struct MarkShelterCommand {
    CellPos cell;
    bool clear = false;
};

// Taming, training and pens (task N3, docs/design/husbandry.md). `mark` is "Tame" (a wild animal, to be tamed by a colonist
// with the Handling work), "Hunt" (a wild one, to be shot by a colonist with the Hunting work and a gun; N2,
// docs/design/hunting.md), "Slaughter" (a tame one, to be killed) or "Release" (a tame one goes wild at once; `on` is
// ignored). `on` false takes a mark off. Fails for a thing that is no animal, a dead one, or one of the wrong kind.
struct MarkAnimalCommand {
    Entity animal = kNoEntity;
    std::string mark;
    bool on = true;
};

// Marks every animal in `area` that can take the mark (a wild one for "Tame" or "Hunt", a tame one for "Slaughter"); the
// others are skipped. Fails if there is none.
struct MarkAnimalsInAreaCommand {
    CellRect area;
    std::string mark;
    bool on = true;
};

// Names a tame animal (up to 24 characters; an empty name takes the name off). Fails for a wild or dead animal.
struct SetAnimalNameCommand {
    Entity animal = kNoEntity;
    std::string name;
};

// A tame animal is (or is no longer) to be taught a trick: `trainable` is "Obedience", "Release", "Rescue" or "Haul".
// Fails if the animal is wild or can't learn it.
struct SetTrainingCommand {
    Entity animal = kNoEntity;
    std::string trainable;
    bool wanted = true;
};

// Paints an animal zone over the walkable cells of `area` that are in no animal zone. Fails if there are none.
struct CreateAnimalZoneCommand {
    CellRect area;
};

// Takes the cells of `area` out of their animal zones; an emptied zone is deleted, and animals that had it roam freely.
struct RemoveAnimalZoneCellsCommand {
    CellRect area;
};

// A tame animal stays in this animal zone; zone 0 lets it roam near home again.
struct AssignAnimalZoneCommand {
    Entity animal = kNoEntity;
    uint32_t zone = 0;
};

// Switches breeding on or off: for one tame animal, or (with no animal) for every animal in a zone.
struct SetBreedingCommand {
    Entity animal = kNoEntity;
    uint32_t zone = 0;
    bool allow = true;
};

// Melee (task F8, docs/design/melee.md). Attack: `pawn` swings at `target`, a pawn within reach;
// for the colonist the player controls, `target` may be none for a swing straight ahead, and its
// swings have no spread (the player aims). Block: `pawn` raises its melee weapon for a moment.
// Fails if the pawn can't swing or block now (downed, mid-shot, still swinging, out of reach, no
// melee weapon to block with).
// Parry (sneed 2026-12-29, docs/design/parry.md): one press; a blow landing in the next moment is met with the weapon. A press
// that can't be made does nothing and says nothing.
enum class MeleeMode : uint8_t { Attack, Block, Release, Parry };

// Elden Ring style melee (SoulsRules, docs/design/souls-combat.md): an Attack press says whether it is the heavy one,
// made sprinting or in the air, and whether the button is held (a heavy charges until a Release).
struct MeleeCommand {
    Entity pawn = kNoEntity;
    Entity target = kNoEntity;
    MeleeMode mode = MeleeMode::Attack;
    bool heavy = false;
    bool running = false;
    bool jumping = false;
    bool hold = false;
    bool thrust = false;  // the thrust (sneed 2026-11-29, the mouse wheel click)
    // The way the player clicked (sneed 2026-12-27, the setting "Swing where you click"), world x and y, any length: the
    // body turns to it as the swing starts, whatever way it runs. Both 0: the way it faces. Not used while locked on.
    float aimX = 0.0f;
    float aimY = 0.0f;
};

// Clothes (task C15, docs/design/apparel.md). A pawn follows an outfit (an id from the snapshot's outfits):
// it takes off what the outfit doesn't allow and puts on the best clothes it may wear. Fails if the thing
// isn't a pawn or there is no such outfit.
struct SetOutfitCommand {
    Entity pawn = kNoEntity;
    uint32_t outfit = 1;
};

// Changes an outfit: the apparel defs it doesn't allow (a Things defName each), the share of its hit
// points apparel must have (0 to 1) and the quality range (0 awful to 6 legendary). Fails if there is no
// such outfit or a value is wrong.
struct EditOutfitCommand {
    uint32_t outfit = 1;
    std::vector<std::string> disallowed;
    float hitPointsMin = 0.0f;
    float hitPointsMax = 1.0f;
    int qualityMin = 0;
    int qualityMax = 6;
};

// A new outfit with the given name that allows everything. Its id is the next one (the snapshot lists it).
struct AddOutfitCommand {
    std::string name;
};

// Removes an outfit; pawns that followed it go back to the default. Fails for the first outfit.
struct RemoveOutfitCommand {
    uint32_t outfit = 0;
};

// Marks a downed or dead pawn to be stripped of its clothes and weapon by a colonist with Hauling work
// (`strip` true), or takes the mark off. Fails if it isn't a pawn on the map, isn't downed or dead, or
// has nothing on it.
struct StripCommand {
    Entity thing = kNoEntity;
    bool strip = true;
};

// Dev command (C20, docs/design/social.md): `initiator` does the Interactions def `interaction` to `recipient`
// now, whatever the dice and the opinion limits would have said. `outcome` is 1 to make a roll that could go
// either way (a romantic gesture, a proposal) work, 0 to make it fail, -1 to leave it to the dice. Fails if
// the interaction is unknown, either pawn can't talk now (dead, downed, asleep, fighting, drafted, under the
// player's hand), they are out of earshot, or the interaction needs what is not there (a lover).
struct InteractCommand {
    Entity initiator = kNoEntity;
    Entity recipient = kNoEntity;
    std::string interaction;
    int outcome = -1;
};

// The player's word on concubines (docs/design/concubines.md): suggests that `asker` asks `other` to be concubine and
// partner, or, with `end`, that the two part. A suggestion only: the asker must want to and the other answers for
// itself. Fails, saying why, if either is not a free adult of a clear mind, or the asker doesn't want to.
struct SuggestConcubineCommand {
    Entity asker = kNoEntity;
    Entity other = kNoEntity;
    bool end = false;
};

// Offers a woman the concubine role (docs/design/concubines.md "The role"), or takes it that she gives it up (`on` false).
// She takes or turns down the offer by her own mind; giving it up always works. Fails, saying why, if she isn't a free
// adult woman in a state to answer, or said no not long ago.
struct ConcubineRoleCommand {
    Entity pawn = kNoEntity;
    bool on = true;
};

// The protagonist's dodge roll (P2, docs/design/shooter-feel.md): a start-up, a roll of a few metres
// in the direction (dx, dy) (any length; not a number, or zero, is a backstep away from where the
// pawn faces) in which bullets pass through the pawn for a short window, then a recovery in which it
// can be hit again but can't move or shoot, then a short wait before the next roll. The sim moves
// the pawn, so Unreal plays the animation on top and never moves the body itself. Fails if the pawn
// isn't a colonist under direct control, is downed, lying prone, already rolling, or waiting out the
// last roll.
struct DodgeRollCommand {
    Entity pawn = kNoEntity;
    float dx = 0.0f;
    float dy = 0.0f;
};

// Medicine (task H1, docs/design/medicine.md): how far a colonist's medicine may go. `care` is a name from
// medicalCareName: NoCare, NoMedicine, Herbal, Normal or Best. Fails for a pawn without a body or a name that
// isn't one.
struct SetMedicalCareCommand {
    Entity pawn = kNoEntity;
    std::string care;
};

// Prisoners (task C22, docs/design/prisoners.md): what wardens do with a prisoner. `mode` is NoInteraction, ReduceResistance,
// AttemptRecruit, Release, Execute, Enslave or ReduceWill (prisonerModeName). Fails for a pawn that is no prisoner, or a name that
// isn't one; Release also fails for a prisoner who can't walk. For a slave `mode` is "Emancipate" (it becomes a free colonist)
// or "Release" (it goes back to its side and walks off the map).
struct SetPrisonerModeCommand {
    Entity pawn = kNoEntity;
    std::string mode;
};

// Marks a bed as a prison bed (only prisoners sleep in it, and downed enemies are carried to it) or takes the mark off. Fails for a
// building that is no bed, or a bed someone not fit for it already owns.
struct SetPrisonBedCommand {
    Entity bed = kNoEntity;
    bool on = true;
};

// Orders a colonist arrested (`on`) or cancels the order: a warden carries it to a free prison bed in a closed room and it becomes a
// prisoner. Fails for the protagonist, a pawn the player is walking, a prisoner, an animal and anyone not of the colony.
struct ArrestCommand {
    Entity pawn = kNoEntity;
    bool on = true;
};

// Trade (task C23, docs/design/trade.md). StartVisitCommand: visitors, a trade caravan or an orbital trader of `faction` (a Factions
// defName) come; `kind` is Visitors, Caravan or Orbital (visitKindName), `traderKind` a TraderKinds defName (empty: one of the
// faction's), `edge` 0 north, 1 east, 2 south, 3 west, -1 any. T1's incidents do the same through TradeSystem::startVisit. Fails for
// a faction that can't do that, is hostile, or has no way in.
struct StartVisitCommand {
    std::string faction;
    std::string kind = "Visitors";
    std::string traderKind;
    int edge = -1;
};

// The colony trades with a visit's trader: it buys the `buy` lines from the trader's stock and sells the `sell` lines from what lies
// on the map, the difference paid in silver items; `negotiator` (a colonist) sets the prices by Social skill and talents. All or
// nothing; fails with the reason in plain words.
struct TradeCommand {
    uint32_t visit = 0;
    Entity negotiator = kNoEntity;
    std::vector<TradeLine> buy;
    std::vector<TradeLine> sell;
    // -1 for a visit on the colony's map; else the tile of the other map it is on (a settlement's trader, W6), and then
    // `visit`, `negotiator` and the goods are that map's (Sim::otherMap(tile)).
    int map = -1;
};

// The colony buys a person from a visit's trader (`buy`; it becomes the colony's slave) or sells it one of its prisoners or slaves
// (docs/design/slave-market.md). Prices, silver, `negotiator` and `map` as TradeCommand's. Fails with the reason in plain words.
struct TradePersonCommand {
    uint32_t visit = 0;
    Entity negotiator = kNoEntity;
    Entity pawn = kNoEntity;
    bool buy = true;
    int map = -1;
};

// The colony gives a visit's faction a gift: the `items` are taken from what lies on the map and the faction's goodwill rises by
// their market value over `giftSilverPerPoint` (FactionRules). A caravan's trader or a ship adds the goods to its stock. Works on any
// visit that is still here, hostile faction or not. Fails with the reason in plain words.
struct GiftCommand {
    uint32_t visit = 0;
    std::vector<TradeLine> items;
    int map = -1;  // as TradeCommand's: the tile of the other map the visit is on, or -1
};

// The colony attacking a settlement (docs/design/assault.md), on the other map of tile `map`: "attack" makes a
// settlement at peace with the colony an enemy (its faction's goodwill falls to the hostile line); "allies" asks the allied
// `faction` for military aid while the assault is on (it costs goodwill; a group walks in an hour later and fights on the
// colony's side). A hostile settlement is attacked as soon as the colony's people stand on its map: no command needed.
struct AssaultCommand {
    int map = -1;
    std::string action;
    std::string faction;
};

// Dev command: changes a faction's goodwill by `delta` (within -100 to 100).
struct AdjustGoodwillCommand {
    std::string faction;
    float delta = 0.0f;
};

// Dev command (task H2, docs/design/diseases.md): the pawn catches a disease (a Hediffs def of class Disease, by
// defName) at `severity` (below 0: the def's initial severity); an infection needs the wound's body part in `part`.
// Fails for a pawn without a body, a name that is not a disease, or when the pawn already has it or is immune.
struct ContractDiseaseCommand {
    Entity pawn = kNoEntity;
    std::string disease;
    float severity = -1.0f;
    int part = -1;
};

// The spaceship ending (docs/design/ship.md). `action` is "StartReactor" (`thing` a finished ship reactor), "Board" (`pawn` rides
// in the ship cryptosleep casket `thing`; no pawn empties the casket), "Launch" or the dev action "FinishWarmUp" (the warming reactor is active at
// the next step). Fails with the reason in plain words.
struct ShipCommand {
    std::string action;
    Entity thing = kNoEntity;
    Entity pawn = kNoEntity;
};

// The colony's starship (docs/design/starship.md). `action` is "StartReactor", "HoldFire" or "FireAtWill" (its own guns),
// "ToOrbit" (with somebody at the controls; the colonists near it get in), "Land" (from orbit, on world tile `tile`, -1 home),
// "Jump" (from orbit to another star: those aboard are gone for good), "Board" (`pawn`, a colonist beside the standing ship, goes up
// the ramp to walk about inside; the pawn is one of the map the ship stands on), "Leave" (`pawn`, one of the inside's map, comes down
// the ramp again; only while it stands), "LoadStores" (what lies round the foot of the ramp goes into the hold, a stack a cell),
// "UnloadStores" (what lies in the hold goes down again) or a dev action: "FinishWarmUp", "BreakPart" (part `tile` of its battery comes off).
struct StarshipCommand {
    std::string action;
    int tile = -1;
    Entity pawn = kNoEntity;
};

// Caravans (W4, docs/design/caravans.md). `action` is "Form" (the colonists `pawns` take the item stacks `items`
// off the map and set out for `tile`; -1 keeps them on the start tile), "Move" (caravan `caravan` sets off for
// `tile`), "Stop", "Enter" (a caravan on the start tile comes back onto the map) or "Visit" (W5: a caravan on
// another tile walks onto that tile's map, made the first time, docs/design/other-maps.md). Needs a world
// (SimSettings::world). Fails with the reason in plain words.
struct CaravanCommand {
    std::string action;
    int caravan = 0;
    int tile = -1;
    std::vector<Entity> pawns;
    std::vector<Entity> items;
    // "Form" only: -1 for colonists on the colony's map, else the tile of the other map they are on (and then
    // `pawns` and `items` are that map's things, Sim::otherMap(tile)).
    int map = -1;
};

// Transport pods (docs/design/transport-pods.md), saved by name as "Pod". Actions:
// - "Load": `pods` (finished transport pods beside launchers) take `items` (stacks on the map) and `pawns` (colonists);
//   haulers carry the stacks in, then the colonists get in. The new group's id is the next one (PodGroupView::id).
// - "Cancel": `group`'s loading is given up; what is in comes out beside the pods.
// - "Launch": `group` flies to `tile` (-1: this map) and does `arrival` there: "Land" at cell (x, y) (x -1: the
//   middle) on the colony's map or another map a caravan has been to, "Caravan" (the passengers form a caravan on
//   the tile), or "Gift" (no passengers: the goods go to the tile's settlement for goodwill).
// Tunes a long-range mineral scanner (docs/design/mineral-scanner.md) to one ore: its later finds are lumps of that ore.
// `ore` is a Mineable defName from the scanner's def (Ore_Steel, Ore_Plasteel, ...). Fails for a building that is
// not a long-range scanner or an ore it cannot be tuned to.
struct ScannerCommand {
    Entity building = kNoEntity;
    std::string ore;
};

struct PodCommand {
    std::string action;
    int group = 0;
    std::vector<Entity> pods;
    std::vector<Entity> pawns;
    std::vector<Entity> items;
    int tile = -1;
    std::string arrival = "Land";
    int x = -1;
    int y = -1;
};

// Dev command: the weather becomes this Weathers def now (by defName, e.g. "Rain") and lasts `hours`
// game hours (0: its usual length), then the next is chosen as usual (docs/design/weather.md).
// Fails if no Weathers def has the name.
struct SetWeatherCommand {
    std::string weather;
    float hours = 0.0f;
};

// Talents (task P3, docs/design/talents.md): the protagonist spends talent points on one more rank of a
// talent. Fails for a pawn that has no talents, a talent that doesn't exist or is at its top rank, a
// requirement missing, or too few points.
struct SpendTalentPointCommand {
    Entity pawn = kNoEntity;
    std::string talent;
};

// Uses a talent move (docs/design/talents.md): `talent` the Talents def of one of her trees' moves. Fails with the reason when
// it isn't learned, isn't back yet, or she can't act.
struct UseTalentMoveCommand {
    Entity pawn = kNoEntity;
    std::string talent;
};
// Dev command: adds talent XP to the protagonist.
struct AddTalentXpCommand {
    Entity pawn = kNoEntity;
    int64_t amount = 0;
};

// Traps (task F11, docs/design/defense.md): sets a sprung spike trap again. Fails for a thing that is not a trap,
// a trap that is armed already, or one that can't be used twice (an IED). No colonist job rearms traps yet.
struct RearmTrapCommand {
    Entity trap = kNoEntity;
};

// Several weapons (task P1, docs/design/weapons.md): adds a weapon to what the pawn carries, in the hands
// if they are empty, else on the body; the weapon carried in its slot is dropped. The item may lie on the
// map. Fails if the pawn has no body or is dead, or the item is no weapon or is someone else's.
struct CarryWeaponCommand {
    Entity pawn = kNoEntity;
    Entity item = kNoEntity;
};

// Switches to the weapon carried in `slot`: it takes a while (CombatRules `weaponSwitchSteps`) in which the
// pawn can't shoot, reload or swing, then the weapon is in the hands and the old one on the body. Fails if
// nothing is carried in that slot, it is in the hands already, or the pawn is downed, rolling, mid-shot,
// mid-swing or switching already.
struct SwitchWeaponCommand {
    Entity pawn = kNoEntity;
    WeaponSlot slot = WeaponSlot::Primary;
};

// Growing zones (task C13, docs/design/farming.md). CreateGrowingZone paints a zone with `crop` (a Things def of a
// sowable plant, like "Plant_Rice") over the cells of `area` that are soil, free and in no zone; fails if there are none.
struct CreateGrowingZoneCommand {
    CellRect area;
    std::string crop;
};

// Takes the cells of `area` out of their growing zones; an emptied zone is deleted. Fails if none was in a zone.
struct RemoveGrowingZoneCellsCommand {
    CellRect area;
};

// Changes the crop of a growing zone; plants of the old crop are cut and replaced as colonists get to them.
struct SetGrowingZoneCropCommand {
    uint32_t zone = 0;
    std::string crop;
};

// Picks the narrator (a Narrators defName: "Orrin", "Maren", "Jinx"; "" turns the narrator off) and
// the difficulty (a Difficulties defName; "" keeps it). The narrator is off until this is sent: the
// game sends it at the start (docs/design/narrator.md). Fails for an unknown name.
struct SetNarratorCommand {
    std::string narrator = "Orrin";
    std::string difficulty;
};

// A dev command: makes an incident (an Incidents defName, like "RaidEnemy") happen now, whatever its
// timing, with `points` threat points (0: the colony's). Fails if it is unknown or can't happen now.
struct FireIncidentCommand {
    std::string incident;
    float points = 0.0f;
};

// Fire (task E4, docs/design/fire.md). Dev command: starts a fire of `size` (the start size if 0) in a cell, or sets `pawn`
// alight if it names one. Fails if nothing could burn: no fuel, wet ground, water or rock, a fire already there, a pawn
// that is dead or fire-resistant. `force` lights even a cell with nothing to burn (it dies away in a moment).
struct IgniteCommand {
    CellPos cell;
    float size = 0.0f;
    Entity pawn = kNoEntity;
    bool force = false;
};

// Paints the home area, where colonists with the Firefighter work type put fires out: adds the rectangle (or takes it
// off). The first use turns the automatic growth round new buildings off. Fails if no cell changed.
struct SetHomeAreaCommand {
    CellRect area;
    bool add = true;
};

// Paints the landing zone where shuttles set down (docs/design/landing.md): adds the rectangle's ground cells (or takes
// them off). Fails if no cell changed.
struct SetLandingZoneCommand {
    CellRect area;
    bool add = true;
};

// Paints the roof areas (sneed 2026-12-06, RimWorld's "Build roof" and "No roof" areas; docs/design/roofs.md "Roof
// areas"): `mark` 1 marks the rectangle for pawns to roof, 2 for pawns to take the built roof off, 0 takes the marks
// off. Fails if no cell changed.
struct SetRoofAreaCommand {
    CellRect area;
    uint8_t mark = 1;
};

// Resonance (task X2, docs/design/resonance.md). Attune sets a pawn's attunement level, 0 to 6 (0 takes it away);
// each new level teaches one power of that level at random. Stands in for RimWorld's neuroformer and titles.
struct AttuneCommand {
    Entity pawn = kNoEntity;
    int level = 1;
};

// Teaches an attuned pawn a power (a Powers defName) of its level or lower, as RimWorld's psytrainer does.
struct LearnPowerCommand {
    Entity pawn = kNoEntity;
    std::string power;
};

// Uses a power: `target` the pawn it is used on (kNoEntity or the pawn itself for itself), `cell` where a jump
// takes the target. Fails if the pawn doesn't know it or can't act, focus or strain don't allow it, or the
// target (or cell) is out of range or sight.
struct CastPowerCommand {
    Entity pawn = kNoEntity;
    std::string power;
    Entity target = kNoEntity;
    CellPos cell;
    bool player = false;
};
// Multi-storey (task M1, docs/design/levels.md): lays an upper floor on every cell of `area` (on
// level 1 or above) that can hold one, or takes them up with `remove`. A floor needs a wall or column
// within the roof support radius on the level below; one is taken up only when nothing stands on it.
// Instant for now: the work to build one comes with stairs (M2). Fails, with the last reason, if no
// cell changed.
struct PlaceUpperFloorCommand {
    CellRect area;
    bool remove = false;
};

// Drugs (docs/design/drugs.md): the pawn goes and takes this drug now (an item on the map). Fails for a pawn that
// can't take drugs, an item that is no drug or can't be reached.
struct TakeDrugCommand {
    Entity pawn = kNoEntity;
    Entity thing = kNoEntity;
};

// Gives a colonist a drug policy, a DrugPolicies defName (NoDrugs, Social, OneDrinkPerDay, Unrestricted...), and
// clears the changes it had made to its old one.
struct SetDrugPolicyCommand {
    Entity pawn = kNoEntity;
    std::string policy;
};

// Changes one drug in a colonist's own policy: `drug` is a Things defName; the three boxes (for addiction, for
// recreation, scheduled) and the schedule's frequency in days and the mood and recreation limits (0 to 1; above 1
// means no limit).
struct SetDrugPolicyEntryCommand {
    Entity pawn = kNoEntity;
    std::string drug;
    bool forAddiction = true;
    bool forJoy = false;
    bool scheduled = false;
    float daysFrequency = 1.0f;
    float moodBelow = 1.01f;
    float joyBelow = 1.01f;
};

// Fuel (task C11, docs/design/fuel.md): whether colonists refuel the building by themselves when it
// is low (`autoRefuel`), and `fillNow`, an order to fill it to the top regardless. Fails if the thing
// is not a finished building that burns fuel.
struct SetRefuelCommand {
    Entity building = kNoEntity;
    bool autoRefuel = true;
    bool fillNow = false;
};

// Thermostat (docs/design/temperature.md): sets the target temperature of a heater or cooler, which then holds its
// room at that instead of the def's limit; `clear` goes back to the def's limit. Fails for a thing with no
// thermostat or a target outside the rules' range.
struct SetThermostatCommand {
    Entity building = kNoEntity;
    float celsius = 21.0f;
    bool clear = false;
};

// Changes the details of a bill (task C14, docs/design/crafting.md): the least and most skill a worker may
// have in the recipe's skill, how far from the building ingredients are taken (metres, 0 anywhere), a stockpile
// the products are taken to (0: none), a stockpile an "until you have" bill counts its stock in (0: the whole map), the stock an "until you have" bill waits to fall under before it starts
// again (0: as soon as it is under its count) and the item defNames the bill may not use. Replaces all of them.
// Fails if there is no such bill, a number is out of range, the stockpile does not exist or a name is not an item.
struct SetBillOptionsCommand {
    Entity building = kNoEntity;
    uint32_t bill = 0;
    int skillMin = 0;
    int skillMax = 20;
    float radius = 0.0f;
    uint32_t storeZone = 0;
    uint32_t countZone = 0;
    int unpauseAt = 0;
    std::vector<std::string> disallowed;
};

// Moves a bill to a place in the building's list (0 first, tried first). Fails if there is no such bill.
struct MoveBillCommand {
    Entity building = kNoEntity;
    uint32_t bill = 0;
    int index = 0;
};

// Repair (task P4, docs/design/repair.md): marks a piece of apparel or a weapon lying on the map for repair at a
// bench by a colonist (`repair` true), or takes the mark off. Fails if it is neither apparel nor a weapon, is
// worn or carried, or is not damaged.
struct RepairGearCommand {
    Entity thing = kNoEntity;
    bool repair = true;
};

// Orders the Things upgrade part `part` fitted to a gun lying on the map by a colonist at a machining table
// (`fit` true), or cancels the gun's order (`part` is then ignored). Fails if the thing is not a gun on the map,
// the part is unknown or does not fit that gun, or the gun already has a part in its slot.
struct FitUpgradeCommand {
    Entity thing = kNoEntity;
    std::string part;
    bool fit = true;
};

// Dev command: the colonist has a mental break now (a MentalBreaks defName, docs/design/mental-breaks.md),
// whatever its mood. Fails for a pawn that isn't a colonist on the map, is controlled by the player,
// downed, dead or in a break already; for a break that needs something the game doesn't have yet
// (fire); or when the break has nothing to do (a binge with no food).
struct StartMentalBreakCommand {
    Entity pawn = kNoEntity;
    std::string breakDef;
};

// Dev command: ends the colonist's mental break at once, with no catharsis. Fails if it isn't in one.
struct EndMentalBreakCommand {
    Entity pawn = kNoEntity;
};

// Allowed areas (docs/design/areas.md). CreateArea makes an empty named area (ids count 1, 2, 3); PaintArea adds the
// rectangle to it or takes it off (fails for an unknown area or if no cell changed); DeleteArea frees the pawns limited to it;
// AssignArea limits a pawn to an area, or frees it with area 0.
struct CreateAreaCommand {
    std::string name;
};

struct PaintAreaCommand {
    uint32_t area = 0;
    CellRect rect;
    bool add = true;
};

struct DeleteAreaCommand {
    uint32_t area = 0;
};

struct AssignAreaCommand {
    Entity pawn = kNoEntity;
    uint32_t area = 0;
};

// Before the game starts (game second 0): throws away the starting colonist in slot `slot` (0 is the
// first one made, the protagonist when the scenario has one) and makes another in the same place,
// with new backstories, traits, skills and gear. The draw comes from the sim's main stream, so
// the same seed and the same rerolls give the same colonists. Fails later in the game.
struct RerollColonistCommand {
    int slot = 0;
};


// Quests (task Q1, docs/design/quests.md). `action` is "offer" (a dev command and the narrator's hook: `kind` is a Quests defName, or
// empty for one chosen by weight), "accept" or "decline" (`quest` is the quest's number). Fails if the action is not one of those, there
// is no such open offer, or it can't be carried out (too many under way, nobody could reach the colony, no room for the goods).
// The main story (docs/design/story.md): "readLog" marks the found log `kind` (a StoryLogs defName) as read; "beginStory" starts the
// chapter `kind`, "advanceStory" does every step of the one under way and "advanceStep" only the current one (dev commands); "scene" takes
// the call the quest `quest` waits with (QuestView::scene); "talk" begins the talk `kind` (a Scenes def) with the person whose entity
// number is `quest` (Sim::startTalk). "start" is the "Start now" of an
// accepted quest: it is under way from now on and no event comes on top of it.
// The ship's persona (docs/design/persona.md): "ask" the topic `kind`, "heard" its page has been looked at, "givePersona" `kind` (dev).
struct QuestCommand {
    std::string action;
    uint32_t quest = 0;
    std::string kind;
};

// A raid with a strategy (F12, docs/design/raid-strategies.md), the narrator's way to send one. `strategy` is
// "Assault", "Sappers", "DropPods", "Thieves", "Kidnappers", or "Auto" to pick by the rules' weights; `hour` 0 to
// 23.99 holds the raid until that hour of the day (a night attack), -1 sends it now. Fails like StartRaid, and for
// a strategy with nothing to go for (thieves with no loose items, kidnappers with no colonist).
struct StartStrategyRaidCommand {
    std::string faction = "Pirate";
    float points = 0.0f;
    int edge = -1;
    std::string strategy = "Auto";
    float hour = -1.0f;
};

// Surgery (task H3, docs/design/surgery.md): plans an operation on a patient. `recipe` is a Recipes defName with a `surgery`
// block (AmputateLimb, RemoveBodyPart, InstallPegLeg...), `part` the body part's index in the patient's Bodies def. Fails if the
// operation can't be done on that part, is planned already, or isn't researched.
struct AddOperationCommand {
    Entity pawn = kNoEntity;
    std::string recipe;
    int part = 0;
};

// Takes a planned operation off the patient.
struct RemoveOperationCommand {
    Entity pawn = kNoEntity;
    uint32_t operation = 0;
};

// P5 (docs/design/skip-travel.md). Skips the night: game time runs on in batches until the sleeping hours end, with the
// narrator held. Fails in daytime, when a colonist who should be asleep isn't in bed yet, when nobody is asleep, and
// while anything threatens the colony (a raid, an enemy, a fire, a mental break). The colonist under control is let go.
struct SkipNightCommand {};

// Moves the colonist under control to a place it has visited after the time the walk there would take (the sim keeps
// running meanwhile, the narrator held). Fails near (under 20 m), at a place not visited, where it can't stand or reach,
// and while anything threatens the colony.
struct FastTravelCommand {
    Entity pawn = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
};

// Puts the player's character at a place it has been to (FastTravel.h, docs/design/fast-travel.md), on whatever map, at once:
// `point` a TravelPoint's id, 0 the colony. The colony sim's, whichever map is viewed. Fails in a fight, downed, on the road.
struct TravelToPointCommand {
    uint32_t point = 0;
};

// Ends a night skip or a fast travel now. A fast travel then leaves the colonist where it is.
struct CancelSkipCommand {};

// Manned artillery (docs/design/artillery.md), one command with an `action`:
// "Man": `pawn` takes the post at the mortar or rocket launcher `building` (a colonist is undrafted and walks there; the
//   player's colonist must stand within reach). Fails for a pawn that isn't the colony's, can't fight or can't get there.
// "StopManning": the crew leaves. "Aim": fire at the pawn `target`, else at the point (x, y); fails out of range, inside
//   the minimum range, off the map or (a mortar) under a mountain's roof. "ClearAim": a mortar goes back to picking
//   enemies itself. "HoldFire" / "FireAtWill": stop or let it fire.
struct ArtilleryCommand {
    std::string action;
    Entity building = kNoEntity;
    Entity pawn = kNoEntity;
    Entity target = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
};

// The comms console (docs/design/comms-console.md). "RequestCaravan": `negotiator` asks the allied `faction` for a trade
// caravan (`traderKind`, or empty for any of its own) over a powered comms console it can walk to; it costs 19 goodwill, waits
// 4 days per faction and walks in 2 days later. Fails with the reason in plain words.
struct CommsCommand {
    std::string action;
    std::string faction;
    std::string traderKind;
    Entity negotiator = kNoEntity;
};

// A pawn's bag (docs/design/inventory.md). "Take": `item`, lying within 2 cells of the pawn, goes into its bag, all
// of the stack or `count` of it (0 for all), as much as fits under its carry capacity. "Drop": `count` (0 for all) of
// `item`, which is in its bag, goes on the ground where it stands. "DropAll": its bag is emptied there. Fails with the
// reason in plain words (no body, dead, downed, too far, too heavy, not in the bag). "Wear": `item` in its bag is put on
// (apparel) or taken in hand (a weapon); what it replaces drops where it stands. "Stow": a worn `item` goes into the bag.
// "TakeOff": a worn `item` goes on the ground. "PutDown": `item`, worn, in hand, on its body or in its bag, goes on the
// ground (the Workshop page hands gear to the bench that way). "OffHand": `item`, a one-handed melee weapon in its bag or on its belt, is
// dual wielded in the left hand (with one in the right); "OffHandClear" stops that.
struct InventoryCommand {
    Entity pawn = kNoEntity;
    std::string action;
    Entity item = kNoEntity;
    int count = 0;
};

// An outfit's fight gear (docs/design/armour.md): its armour and/or clothes (not hats) are kept in the bag and put on
// only for fights. Fails if there is no such outfit.
struct SetOutfitFightGearCommand {
    uint32_t outfit = 0;
    bool armourInBag = false;
    bool clothesInBag = false;
};

// What a colonist picks up and keeps (docs/design/gear-choice.md, sneed 2026-12-07): lock or free a weapon slot, put a
// weapon back (it gets hauled to a stockpile), the weapon kinds it may use, self-tending, and an outfit's upgrades
// (GearChoice.h names what each action does with `slot`, `value` and `flags`). Fails on a pawn that isn't a colonist
// or a slot with nothing to put back.
// Undoes a zone deletion (sneed 2026-12-10: Ctrl+Z after deleting a zone): makes the zone again over those of `cells`
// that can still hold it. `kind` 0 a stockpile (with its priority and the things it did not allow), 1 a growing zone
// (sowing `crop`), 2 an animal zone. Fails if no cell can.
struct RestoreZoneCommand {
    int kind = 0;
    std::vector<CellPos> cells;
    std::string crop;
    StoragePriority priority = StoragePriority::Normal;
    std::vector<std::string> disallowed;
};

struct GearChoiceCommand {
    Entity pawn = kNoEntity;
    GearChoiceAction action = GearChoiceAction::LockWeapon;
    WeaponSlot slot = WeaponSlot::Primary;
    uint32_t value = 0;
    uint32_t flags = 0;
};

// How the clothes of an outfit's women (or men) are drawn (OutfitLook.h, docs/design/casual-clothes.md "Looks"). Fails on an
// unknown outfit, look or colour, and on a look not cut for them.
struct SetOutfitLookCommand {
    uint32_t outfit = 0;
    bool female = true;
    OutfitLook look;
};

// The look-only switch: `hide` true stops a pawn's clothes and armour being drawn; they still count.
struct HideGearCommand {
    Entity pawn = kNoEntity;
    bool hide = true;
};

// The work square (docs/design/areas.md): people on foot take work only within `half` metres of the map's middle each
// way. 0, or half the map or more: the whole map. Fails under AreaRules workHalfLeastM.
struct SetWorkSquareCommand {
    int half = 0;
};

// The day length (docs/design/day-length.md): `minutes` real minutes a game day lasts at 1x, 48 to 120. Walking,
// fighting and work keep their speed; the calendar (needs, growth, rot, the sun, the seasons) follows. Fails outside
// 48 to 120.
struct SetDayLengthCommand {
    int minutes = kBaseDayMinutes;
};

// The player's own sleep (docs/design/needs.md "The protagonist sleeps the night away", Palworld's). The colonist under
// control lies down in `bed` (within reach; its own or a free slot) or, with kNoEntity, on the ground where it stands, and
// the night is skipped to morning (NeedRules `nightToHour`) like SkipNightCommand, but the colonist stays the player's.
// `wake` true gets up now and ends the skip. Fails when it isn't night (`nightFromHour` to `nightToHour`), for a pawn not
// under control or downed, a bed out of reach or full, or while anything threatens the colony.
struct SleepCommand {
    Entity pawn = kNoEntity;
    Entity bed = kNoEntity;
    bool wake = false;
};

// Shields (docs/design/shields.md): `up` raises the pawn's shield, false lowers it. Held up, the pawn can walk and
// reload but not shoot or swing. `hasDir`: the shield faces (dirX, dirY) (the player's camera), else where the pawn
// faces. Fails without a shield on its arm (none, or slung behind a two-handed weapon).
struct ShieldCommand {
    Entity pawn = kNoEntity;
    bool up = true;
    bool hasDir = false;
    float dirX = 0.0f;
    float dirY = 0.0f;
};

// Patching (docs/design/body-health.md, part B): the pawn stops and patches its worst bleeding body zone, 1 to 3 real
// seconds. Fails if nothing bleeds, the pawn is downed or busy (stunned, casting) or patching already.
struct PatchCommand {
    Entity pawn = kNoEntity;
};

// Stealth (docs/design/stealth.md): sets how watchful a fighter is, 0 unaware, 1 suspicious, 2 alerted. A dev and
// scenario command (guards at their posts, the practice range's targets). Unaware and suspicious also make it forget
// the enemies it knew. Fails for a pawn that isn't a fighter or a number above 2.
struct SetAlertCommand {
    Entity pawn = kNoEntity;
    uint8_t alert = 0;
};

// Lock-on focus (sneed, 2026-11-17; docs/design/focus.md, lock-on.md), Elden Ring style. Set: `pawn` locks on to
// `target` (any living pawn within 25 m). Next (Tab): enemies within 20 m, standing before downed, nearest first with
// those in view before those behind; each Tab within 5 s gives the nearest one not yet given (then round again).
// Left / Right (a mouse flick): the nearest enemy on that side of the current one (Right turns from +x towards +y,
// which Unreal draws to the player's right). `viewX`, `viewY`: where the camera looks (zero: the body's facing). `anySide`: own
// side too (the practice range). Clear: let go. A focused pawn faces its target, and the player's swing with no target
// goes at the focus's centre when it is in reach. Fails if the pawn isn't on the map, or there is nothing to lock on to.
struct FocusCommand {
    Entity pawn = kNoEntity;
    Entity target = kNoEntity;
    FocusMode mode = FocusMode::Next;
    float viewX = 0.0f;
    float viewY = 0.0f;
    bool anySide = false;
};

// What a pawn does about enemies (docs/design/focus.md "Fight response"): Attack (as now), Fists (fights back, with its
// fists if unarmed), Flee (runs when attacked), FleeOnSight (runs when it sees an enemy). Fails if it isn't a pawn.
struct SetFightResponseCommand {
    Entity pawn = kNoEntity;
    FightResponse response = FightResponse::Attack;
};

// Earthworks (docs/design/earthworks.md): plans the ground of `area` dug or filled flat to `baseCm`
// (centimetres, snapped to Map::kLevelStepM), for pawns to do. Cells with a building or plan, rock,
// water, or more than ConstructionRules earthMaxM from the height are left out. Fails if no cell was planned.
struct LevelEarthCommand {
    CellRect area;
    int baseCm = 0;
};

// Drops earthworks planned on `area` (not those a building plan needs). Fails if there were none.
struct CancelEarthworksCommand {
    CellRect area;
};

// Unstuck (docs/design/earthworks.md "Stuck"): puts the pawn on the nearest clear spot within 12 m (walkable,
// room to stand, open round it), stopping its walk. Unreal sends it after the player's 5-second F12 wait.
// Fails if the pawn can't be moved or there is no clear spot.
struct UnstuckCommand {
    Entity pawn = kNoEntity;
};

// The player's colonist jumps (Space; the jump itself is drawn by Unreal, docs/design/parkour.md): it costs
// ParkourRules `jumpStamina`. Fails if the pawn isn't under direct control, is downed, is mid-vault or climb, or is out
// of stamina (Unreal then doesn't jump).
// With `charge` over 0 (the jump key held, 0 to 1) and the high jump talent it is a leap the sim moves (ParkourSystem::leap):
// up to the talent's height, on along (dx, dy) at `speed` metres a real second (0: straight up, or onto what is just ahead).
struct JumpCommand {
    Entity pawn = kNoEntity;
    float charge = 0.0f;
    float dx = 0.0f;
    float dy = 0.0f;
    float speed = 0.0f;
};

// The player's colonist fires its jump pack (sneed 2026-12-02, docs/design/aircraft.md "Jump pack"): a 0.5 s spool-up,
// then a rocket-borne leap at (x, y) metres, at most the pack's range away (nearer if something too high is in the way),
// over walls and onto roofs, landing on whatever surface is there. Costs the pack's fuel per jump (RimWorld: 5 jumps a
// full tank, refilled from chemfuel carried). Fails if the pawn isn't under direct control, wears no jump pack, is
// mid-move, downed or out of fuel.
struct JetJumpCommand {
    Entity pawn = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
};

// Gliders and parachutes (sneed 2026-12-23, docs/design/gliders.md). Open: the player's colonist, falling, pulls out the best
// glider in its bag. Fold: puts it away in the air. Steer: until the next one, the way to go (x, y; nought for straight on) and
// the lean (`value`, 1 forward to -1 back). Jump: off (x, y) metres away over an edge, for tests and scenes: `value` metres up;
// with a `key`, a new glider of that def goes into its bag first.
// Tune: a number of the developer settings (`key`, `value`); an empty key puts them all back.
enum class GliderAction : uint8_t { Open, Fold, Steer, Jump, Tune };
struct GliderCommand {
    GliderAction action = GliderAction::Open;
    Entity pawn = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
    float value = 0.0f;
    std::string key;
};

// The order a selected colonist gets on a slave (sneed 2026-12-24, right-click on the slave): go and hold a session with it now
// (docs/design/overseeing.md). Fails with the reason.
struct SlaveCommand {
    Entity pawn = kNoEntity;
    Entity slave = kNoEntity;
};

// Flying machines (docs/design/aircraft.md). Spawn: a new one of `def` (a Things def with an `aircraft` block) parked
// at (x, y), nose along `yaw` radians, on side `faction` (1 the player's); the newest in `Sim::aircraft()`. Patrol: machine `id` takes off and circles (x, y), attacking enemies there. Return:
// flies home and lands. Hold: parks (lands where it is). Mount: `pawn` gets on riding machine `id`. Dismount: `pawn`
// gets off (it sets down first). Guard: robot `id` keeps to the post (x, y), facing `yaw` (robots.md). Remove: takes machine `id` away.
enum class AircraftAction : uint8_t { Spawn, Patrol, Return, Hold, Mount, Dismount, Remove, Travel, Guard, WorkUse };
struct AircraftCommand {
    AircraftAction action = AircraftAction::Spawn;
    std::string def;
    uint32_t id = 0;
    Entity pawn = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
    float yaw = 0.0f;
    uint32_t faction = 1;
    // Travel (outland.md step 3): `id` on the map of tile `map` (-1: the colony's) flies off to world tile `tile` with its
    // rider and the free colonists beside it (up to its `passengers`), lands there and lets them out.
    int tile = -1;
    int map = -1;
};

// The rider's hands on the machine it sits on, every step while it flies (like DirectMoveCommand): the way to fly
// (fx, fy on the map, length 0 to 1 the throttle), up or down (-1 to 1), where the turret aims (metres, `hasAim`),
// the trigger and the boost. Fails if the pawn isn't riding.
struct PilotCommand {
    Entity pawn = kNoEntity;
    float fx = 0.0f;
    float fy = 0.0f;
    float up = 0.0f;
    float aimX = 0.0f;
    float aimY = 0.0f;
    float aimZ = 0.0f;
    bool hasAim = false;
    bool fire = false;
    bool boost = false;
    // Right mouse held: the nose turns to `steerYaw` (radians) and pitches to `steerPitch` (degrees) (AircraftInput).
    bool steer = false;
    float steerYaw = 0.0f;
    float steerPitch = 0.0f;
};

// Riding (docs/design/riding.md). Mount: `pawn` gets on the animal `mount` (a grown tame one with a `riding` block) or into
// the ground vehicle `craft` (seat 0 the wheel, 1 on the passenger seats, 255 the first free); the player's own pawn must
// stand beside it, a drafted one walks there first. Dismount: it gets off. AutoTrips: whether colonists ride and drive to
// far jobs by themselves (`on`). While on an animal the player steers with PilotCommand (fx, fy, boost) and shoots with
// ShootCommand; so does anyone in an open vehicle whose wheel fires no gun of its own.
enum class RideAction : uint8_t { Mount, Dismount, AutoTrips };
struct RideCommand {
    RideAction action = RideAction::Mount;
    Entity pawn = kNoEntity;
    Entity mount = kNoEntity;
    uint32_t craft = 0;
    int seat = 255;
    bool on = true;
};

// The player's own mount (docs/design/mount-calls.md), sent to the colony's sim whichever map the player is on. Call: the one of
// `mount` (CallView::id), or a body that isn't one of theirs yet (`animal` or `craft` on `tile`: it becomes one), or neither: the last
// one. Call: it comes to the pawn the player controls, out of sight of the way they look (viewX, viewY on the map); with neither, one
// that stands right beside them is sent away instead, and one they sit on becomes theirs. Pick: the key calls that one from now on.
// Forget: it is no longer one of theirs. Fails with the reason in words.
enum class MountCallAction : uint8_t { Call, SendAway, Pick, Forget };
struct MountCallCommand {
    MountCallAction action = MountCallAction::Call;
    uint32_t mount = 0;
    int tile = -1;              // of `animal` or `craft` (CallView::tile)
    Entity animal = kNoEntity;
    uint32_t craft = 0;
    float viewX = 0.0f;
    float viewY = 0.0f;
};

// The player's colonist slides (crouch while sprinting; docs/design/parkour.md "More moves"): on along the way it
// runs, slowing down, stopping short at anything solid. Fails if the pawn isn't under direct control, isn't moving at
// ParkourRules slideMinSpeed, is mid-move or out of stamina.
struct SlideCommand {
    Entity pawn = kNoEntity;
};

// The player's colonist takes cover (`take`) at the nearest wall, sandbags or other cover in reach, or leaves it
// (docs/design/take-cover.md). Fails if the pawn isn't under direct control, or (taking) there is no cover in reach.
// X (sneed 2026-12-01, docs/design/pawn-carry.md): the player's colonist lifts a downed person onto its back (`target`, or
// the nearest downed one in reach when none), or with `putDown` sets the carried one down: in a bed beside it that fits, else
// on the ground. Fails when nobody fits, it is too far, the hands are busy, or there is nobody to put down.
struct CarryPawnCommand {
    Entity pawn = kNoEntity;
    Entity target = kNoEntity;
    bool putDown = false;
};

// X beside a downed enemy (sneed 2026-12-24, docs/design/executions.md): the player's colonist executes `target`, or the nearest
// that can be when none. There is one way for each weapon, a long one: Quick (a tap, in old recordings) is the same as Long. Stop breaks it off, or once the victim is dead cuts the
// rest short. Fails when nobody there can be executed, there is no room, or the weapon in hand has no execution.
enum class ExecuteMode : uint8_t { Quick, Long, Stop };
struct ExecuteCommand {
    Entity pawn = kNoEntity;
    Entity target = kNoEntity;
    ExecuteMode mode = ExecuteMode::Long;
};

// Unreal tells how a downed person's body really lies (they fall by its physics, or crawl): which way the head points, whether it
// lies on its back, and the middle of its neck from where the sim has it (metres ahead, right, up). Only executions read it.
struct BodyLiesCommand {
    Entity pawn = kNoEntity;
    float headX = 1.0f;
    float headY = 0.0f;
    bool onBack = false;
    float ahead = 0.55f;
    float right = 0.0f;
    float height = 0.15f;
};

struct CoverCommand {
    Entity pawn = kNoEntity;
    bool take = true;
};

// The aim key held (`aiming`) or let go while the player's colonist is in cover: at an end of the cover it leans out
// round the side to aim, and back in when let go (take-cover.md). Fails if the pawn is not in cover.
struct CoverAimCommand {
    Entity pawn = kNoEntity;
    bool aiming = false;
};

// The player's gait (sneed 2026-11-29, docs/design/gait.md): walk (the ` key), run, or sprint (Left Shift). Unreal moves
// the body at GaitRules' share of its pace; the sim drains stamina while it sprints and holds the stamina back for a
// breather after. Fails if the pawn isn't under direct control or (sprint) is out of stamina; a sprint that runs the bar
// out turns back into a run.
struct SetGaitCommand {
    Entity pawn = kNoEntity;
    Gait gait = Gait::Run;
};

// Work groups (docs/design/ui-layout.md, the Work tab): puts a colonist in a named group the player uses to sort and
// filter the work grid (Fighters, Growers, any name). Up to 24 characters; an empty name takes the colonist out of its
// group. Groups only sort the grid: the work a colonist does still comes from its priorities. Fails for a pawn that is
// no colonist or a name that is too long.
struct SetWorkGroupCommand {
    Entity pawn = kNoEntity;
    std::string group;
};

// Dev command (docs/design/grime.md): sets a pawn's dirt on the legs and the body (0 to 1) outright, for smoke-test
// pictures of how dirt looks. Fails for a thing that is not a pawn.
struct SetGrimeCommand {
    Entity pawn = kNoEntity;
    float dirtLegs = 0.0f;
    float dirtBody = 0.0f;
};

// Before the game starts (game second 0), from the new-game character screen (docs/design/new-game.md): edits the
// starting colonist in slot `slot` (as RerollColonistCommand counts them). Empty names keep theirs; `female` -1 keeps the
// gender, 0 or 1 sets it (and makes the looks again for that gender, the lineage kept); `setCreator` stores `creator`
// (the character creator's look text, empty to clear it). Fails later in the game, for a bad slot, or a name over 24
// letters.
struct EditColonistCommand {
    int slot = 0;
    std::string firstName;
    std::string nickName;
    std::string lastName;
    int female = -1;
    bool setCreator = false;
    std::string creator;
};

// Before the game starts, from the new-game companions screen (docs/design/new-game.md): gives the starting colonist
// in slot `slot` these traits, bought from the scenario's `traitPoints` pool (negative traits give points).
// `traits` is "Def:degree" entries split by ';' (a degree of 0 may be left out). With `randomize` the traits are drawn
// instead (all points spent), from the game seed, the slot and `roll`. Fails later in the game, for a bad slot, the
// protagonist (no traits), a scenario without trait points, or a set that doesn't fit the pool (traitSetFits).
struct SetColonistTraitsCommand {
    int slot = 0;
    std::string traits;
    bool randomize = false;
    uint32_t roll = 0;
};

// Right click on work with an undrafted colonist selected ("work here", docs/design/jobs.md): the pawn drops what it
// is doing, starts the work at `cell` and keeps at that kind of work around there until it is done. Fails if there is
// no work at the cell the pawn can do.
struct PrioritizeWorkCommand {
    Entity pawn = kNoEntity;
    CellPos cell;
    std::string task;  // a task picked from the right-click menu (JobSystem::workHereOptions); empty = the closest work
};

// The Allow (hand) and Haul buttons on a selected thing (sneed 2026-12-06, RimWorld's forbid and "haul things"): Forbid
// sets or clears Forbidden on an item or corpse; Haul sets or clears HaulMarked on a thing whose def needs the mark
// (thingNeedsHaulMark). Fails for anything else (a building, a living pawn, a chunk for Forbid). Upright (docs/design/solids.md)
// sets or clears the order to stand a knocked-over building up again; fails for a building that is standing.
// GlassRoofGable/Arch/Dome on a glass house wall or door (docs/design/glass-houses.md) gives that house's roof the shape;
// fails for anything that isn't part of a glass house. DoorAuto/DoorStayOpen/DoorStayShut tell a door, with every door
// beside it in the same row (docs/design/doors.md), what to do; fails for anything that isn't the colony's own door.
enum class ThingMark : uint8_t { Forbid, Haul, Upright, GlassRoofGable, GlassRoofArch, GlassRoofDome, DoorAuto, DoorStayOpen, DoorStayShut, DestroyNest };
struct ThingMarkCommand {
    Entity thing = kNoEntity;
    ThingMark mark = ThingMark::Forbid;
    bool on = false;
};

// R on a selected building: whether constructors repair it when it is damaged (on unless switched off). Fails for
// something that isn't a built building.
// What a drafted pawn may still be told to do besides fighting (sneed 2026-12-05, RimWorld's drafted orders): carry a downed
// colonist to a bed, carry a downed enemy to a prison bed, tend someone's wounds, or arrest a pawn on its feet (which may
// resist: PrisonerSystem::seize). It stays drafted and holds where the job ends. Fails if the pawn isn't drafted or that job
// can't be done for that target (no bed, can't reach it, not wounded, not arrestable).
enum class DraftOrder : uint8_t { Rescue, Capture, Tend, Arrest };
struct DraftOrderCommand {
    Entity pawn = kNoEntity;
    Entity target = kNoEntity;
    DraftOrder order = DraftOrder::Rescue;
};

struct SetRepairCommand {
    Entity thing = kNoEntity;
    bool repair = true;
};

// M on a selected building: a constructor moves it so its footprint starts at `cell` facing `rot` (RimWorld's
// reinstall). `cancel` takes the order back. Fails for a building that can't be moved or a place it can't go.
struct MoveBuildingCommand {
    Entity thing = kNoEntity;
    CellPos cell;
    Rot4 rot = Rot4::North;
    bool cancel = false;
};

// Sends a colonist out past the map's edge to (x, y) metres, or a colonist out there back to the map cell at (x, y)
// (docs/design/outland.md). Fails for a pawn that isn't a free, living colonist, a point past the reach or one nobody
// can stand on.
struct OutingCommand {
    Entity pawn = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
};

// A command for another map's sim (W5, docs/design/outland.md step 3): `command` is the command written as a replay line
// (commandToText), handed to Sim::otherMap(tile) and applied there on its next step. One command stream on the colony's
// sim keeps replays and saves whole. Fails when that tile has no map or the text isn't a command.
struct MapCommand {
    int tile = -1;
    std::string command;
};

// God mode for testing (sneed 2026-12-14, docs/design/god-mode.md). On: every research project is done (the colony's own
// research is kept to come back), the protagonist (`pawn`, or the colony's protagonist when none) gets one of every weapon
// that fits in its bag, and every plan builds itself in 5 seconds with no materials or builders. Off: the research is as it
// was and the weapons god mode gave are gone, wherever they are. Make (only while on): one run of `recipe` (a Recipes
// defName) at work building `building` comes out beside it at once, nothing used up. Fails for Make while off, or a
// recipe the building can't make.
// Looking round the world (docs/design/dev-travel.md), whether god mode is on or not, sent to the colony's sim: SafeOn / SafeOff
// (the main pawn can't be hurt), PeaceOn / PeaceOff (nobody turns hostile), Travel (the main pawn is on world tile `recipe`,
// the number as text, at once; the colony's own tile is home). The tile goes in `recipe` so that saved commands keep their
// form.
// Arm (god mode on or not): the weapon `recipe` (a Things defName) is in the hands of `pawn` (none: whoever is controlled, else
// the main pawn), loaded, a launcher with a crate of its ammo in the bag; grenades go on the belt. The weapon held before goes
// in the bag, or is gone when a developer gave that one too.
enum class GodModeAction : uint8_t { On, Off, Make, SafeOn, SafeOff, PeaceOn, PeaceOff, Travel, Arm };
struct GodModeCommand {
    GodModeAction action = GodModeAction::On;
    Entity pawn = kNoEntity;
    Entity building = kNoEntity;
    std::string recipe;
};

// The developer menu that makes events happen (DevEvents.h, docs/design/dev-events.md). Fire: the event `key` of
// Sim::devEventList() now, with `points` (0: the usual size) and as `wish` asks; `start`: a side quest begins as if the player
// had said yes. Clear: everything left of the event `record` is gone. ClearEnemies: so is every enemy on the map.
enum class DevEventAction : uint8_t { Fire, Clear, ClearEnemies };
struct DevEventCommand {
    DevEventAction action = DevEventAction::Fire;
    std::string key;
    float points = 0.0f;
    SpawnWish wish;
    bool start = false;
    uint32_t record = 0;
};

// Twisters and cyclones from the developer panel (docs/design/cyclone.md). Make: a storm of `kind` (CycloneKind) with its
// middle at (x, y), or coming in over the map's edge when it `crosses`, travelling along (dirX, dirY); Change: another
// size, wind, pace or course for storm `id` while it is on; End: it dies down (id 0: all of them). A number under 0 is the
// kind's own (Make) or stays as it is (Change); a course of (0, 0) likewise.
enum class CycloneAction : uint8_t { Make, Change, End };
struct CycloneCommand {
    CycloneAction action = CycloneAction::Make;
    uint32_t id = 0;
    int kind = 0;
    float x = 0.0f, y = 0.0f;
    float dirX = 0.0f, dirY = 0.0f;
    float core = -1.0f;     // metres from the middle to the hardest wind
    float peak = -1.0f;     // metres a second
    float travel = -1.0f;   // metres a second
    float seconds = -1.0f;  // real seconds it lasts, when it doesn't cross the map
    bool crosses = false;
};

// The volcano and lava from the developer panel (docs/design/volcano.md). Erupt: after `warn` real seconds of rumbling, for `seconds`;
// Change: its strength, lava, bombs and ash while it is awake; End: it dies down; Fissure: the ground cracks open at (x, y) along
// (dirX, dirY), `length` metres, giving `lava` cubic metres a second for `seconds`; Freeze: every crack shuts and all lava is rock at
// once. A number under 0 is the rules' own, or stays as it is.
enum class VolcanoAction : uint8_t { Erupt, Change, End, Fissure, Freeze };
struct VolcanoCommand {
    VolcanoAction action = VolcanoAction::Erupt;
    float power = -1.0f;    // 0.2 to 3; 1 is a proper eruption
    float lava = -1.0f;     // cubic metres a second
    float bombs = -1.0f;    // thrown a minute
    float ash = -1.0f;      // 0 to 1
    float warn = -1.0f;
    float seconds = -1.0f;
    float x = 0.0f, y = 0.0f;
    float dirX = 1.0f, dirY = 0.0f;
    float length = -1.0f;
};

// The player's combat settings (sneed 2026-12-18, Settings > Controls). `recoveryTurnLock`: a pawn locked on with melee
// stops turning at its swing's hit until the recovery ends (Elden Ring's commitment; CombatSystem::recoveryTurnLock).
// `swingMove`: walking through the player's own weapon attacks (sneed 2026-12-27, docs/design/lock-on.md "Moving while
// attacking"; CombatSystem::swingMove).
enum class SwingMove : uint8_t {
    Off,   // the attack's own steps carry the body, the keys wait
    Slow,  // Elden Ring's shape: slow steps in the wind-up, planted from the commit to the hit, slowly out of the recovery
    Free,  // the full pace all the way through
};
struct SetCombatOptionsCommand {
    bool recoveryTurnLock = true;
    SwingMove swingMove = SwingMove::Off;
    bool parry = true;  // the timed parry, for everybody (sneed 2026-12-29; CombatSystem::parryAllowed)
    float hitStop = 1.0f;  // how long fighters stop on a solid melee hit (sneed 2026-12-31; HitStop.h): 0 off, 1 as the rules have it, at most 2
    bool lateJump = true;  // the player's jump still counts just after running off an edge (sneed 2026-12-31; ParkourSystem::lateJump)
};

// Built roads (docs/design/roads.md, sneed 2026-12-15). Plan: a road of `kind` (a Roads kind defName: Track, Street,
// Road, Avenue, Footpath) with `surface` and `pavement` (Roads surface defNames; empty: the kind's own; pavement "none":
// no pavements) through `points` (map metres, x then y, at least two points; snapped to the grid); colonists lay its
// floors (and bridges over water). Remove: `segment` taken away, its planned floors cancelled and its laid ones marked to
// be taken up. Crossing: a zebra crossing on `segment` at (x, y). Repair: the segment's craters and badly cracked cells
// are taken up and planned again. AutoRepair: `on` says whether craters are planned again by themselves (the default).
enum class RoadAction : uint8_t { Plan, Remove, Crossing, Repair, AutoRepair };
// Hanging wires (docs/design/power-wires.md): Place plans one from the pole, machine or wall in `a` to the one in `b`;
// Remove drops a plan, or has a strung wire taken down; Keep takes that order back.
enum class WireAction : uint8_t { Place, Remove, Keep };
struct WireCommand {
    WireAction action = WireAction::Place;
    CellPos a;
    CellPos b;
    uint32_t wire = 0;
};

// Fishing and boats (docs/design/fishing.md, boats.md), one command for them all. `action`: "ground" marks `rect` for fishing;
// "removeGround" and "setGround" (x: 1 on, 0 off; y: the share of the fish to leave) for the ground with id `boat`; "cast" (to
// x, y), "strike" and "reel" for the player's own line; for the boat `boat`: "sail" to x, y, "stop", "work" (value 1: the
// colony's fishers may take it out), "load" (`value` of `item`, 0 no more), "unload".
struct WaterOrderCommand {
    std::string action;
    Entity pawn = kNoEntity;
    uint32_t boat = 0;
    CellRect rect;
    float x = 0.0f;
    float y = 0.0f;
    int value = 0;
    std::string item;
};

// Abilities of the mind (docs/design/abilities.md). Grant and Take are the developer's: `key` "ability:X", "talent:X" or
// "power:X" given at once and taken back; Options: x 1 for no mana cost, y 1 for no waiting. Telekinesis: Grab lifts `target`
// with the ability `key`; Aim says where it is wanted (x, y, z) and what the throw is aimed at (aimX, aimY, aimZ: a point, or
// a direction when `open`; or the thing `target`); Throw hurls it (with a last aim), SetDown lowers it, Drop lets go;
// Drag (`open`) takes it slowly the way (x, y, z), at most 1 long, and without `open` leaves it hanging where it is.
// Spells (Spells.h): Cast starts the one `key` aimed there (the thunderbolt's spot is fixed by it), Aim moves a fireball's aim,
// Release lets it go now (with a last aim), PutOut thinks better of it and loses nothing. Mark, after Cast, gives the next of its
// pulses to `target` (the knell: one after the other, the last one marked gets what is left). EndMove ends the talent move `key`
// that works until it is switched off (focus); it was started with UseTalentMoveCommand. Flight (Levitate.h): Fly, sent every step, is
// the way to go (x, y, z each -1 to 1 of the speed that way; `open` fast), Land comes down gently now.
// Spare: whether the player's spells and moves leave alone from now on (`open`) what `key` says: "friends", "buildings", "" both (Spares.h).
enum class AbilityAction : uint8_t { Grant, Take, Options, Grab, Aim, Throw, SetDown, Drop, Drag, Cast, Release, PutOut, Mark, EndMove, Fly, Land, Spare };
inline constexpr bool abilityActionOk(int action) { return action >= 0 && action <= static_cast<int>(AbilityAction::Spare); }
struct AbilityCommand {
    AbilityAction action = AbilityAction::Grab;
    Entity pawn = kNoEntity;
    std::string key;
    Entity target = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float aimX = 0.0f;
    float aimY = 0.0f;
    float aimZ = 0.0f;
    bool open = false;
};

struct RoadCommand {
    RoadAction action = RoadAction::Plan;
    std::string kind;
    std::string surface;
    std::string pavement;
    std::vector<float> points;
    int segment = -1;
    float x = 0.0f;
    float y = 0.0f;
    bool on = true;
};

// Departments and stock orders (docs/design/departments.md, sneed 2026-12-22: a colony of hundreds). `id` is the department's
// (or the order's, for Order...). What the rest means by action:
// SetUp: the suggested departments for the colony's size, with everyone placed. Create, Rename: `text` the name. Delete.
// Work: `text` a WorkTypes defName, `value` its priority (0 off). Helps: `value` 0 or 1. Hour: `value` the hour, `value2` a
// ScheduleKind. Shifts: `value`. Area: `value` the area's id (-1 Home, 0 none). Outfit: `value` its id (0: each their own).
// Drugs: `text` a policy (empty: each their own). Rule: `text` a Skills defName (empty: anyone), `value` the lowest level,
// `value2` whether people join by rule. Share: `value`. Head: `pawn` (kNoEntity: picked by itself). Join: `pawn` into `id`
// (0: out). Match: `pawn` follows its department in everything again. Shift: `pawn`, `value`. Placing: `value` whether new
// people are placed. EvenOut: people move from departments over their share to ones under it.
// OrderAdd: `text` a Things defName, `value` how many, `value2` 1 for every 10 people. OrderSet: `value`, `value2` the same.
// OrderRemove. OrderPause: `value` 0 or 1.
// Auto assign: AutoAssign: `pawn` (kNoEntity: everyone; `value` 1: also those whose work the player set). AutoUndo: the last one is
// taken back. AutoNew: `value` whether new people are assigned as they join. Ratio: `text` a role's name, `value` percent.
enum class DepartmentAction : uint8_t {
    SetUp, Create, Rename, Delete, Work, Helps, Hour, Shifts, Area, Outfit, Drugs, Rule, Share, Head, Join, Match, Shift, Placing, EvenOut,
    OrderAdd, OrderSet, OrderRemove, OrderPause,
    AutoAssign, AutoUndo, AutoNew, Ratio
};
struct DepartmentCommand {
    DepartmentAction action = DepartmentAction::SetUp;
    uint32_t id = 0;
    Entity pawn = kNoEntity;
    std::string text;
    int value = 0;
    int value2 = 0;
};
// What the player orders at a grave, pod, workshop or other building with an effect of its own (docs/design/facilities.md).
// `action` is one of Facilities::actions(building); `pawn` who is sent, for the ones that need somebody.
struct FacilityCommand {
    Entity building = kNoEntity;
    std::string action;
    Entity pawn = kNoEntity;
};

// Resonance items and binders (docs/design/resonance.md, binders.md). `action`: "use" the item `target` (in the pawn's bag or
// on the map), "raise" a dead machine, "mend" one of ours, "meditate", "stop"; or "machine:guard", "machine:follow",
// "machine:recharge" and "machine:all" for the machine `target` (no pawn), "machines:..." for all. The colonist the player walks does it on the spot.
struct SpecialOrderCommand {
    Entity pawn = kNoEntity;
    std::string action;
    Entity target = kNoEntity;
};
// Makes a cleared place to explore the colony's own, to live in (docs/design/explore-sites.md "Claiming one").
struct ClaimPlaceCommand {
    int tile = -1;  // the world tile it is on; -1 for the colony's own map
    CellPos cell;   // any cell of it, on that map
};

// Everything the player set in the quest tuning menu, in place of what was set before; empty: all back to normal
// (docs/design/world-quests.md "The tuning menu"). Unknown knobs are dropped and values held to their range.
struct QuestTuningCommand {
    std::vector<QuestTune> set;
};
// The same for the master menu of spells, moves and talents (docs/design/ability-tuning.md).
struct AbilityTuningCommand {
    std::vector<AbilityTune> set;
};
// The RTS command layer (sneed 2026-12-21, docs/design/squads.md, Squads.h). Enable / Disable turn it on or off (off lets
// every squad go). Order: `pawns` become one squad with `goal` (Move, AttackMove and Hold need `cell`; Hold faces toward
// `facing` when `hasFacing`, its area is `radius` metres, 0 for the rules'; Guard needs `guard`); the player's pawns are
// drafted. Formation: their squads take `formation` and `spacing` (0 for the rules'). Disband: they leave their squads.
// SetGroup: control group `group` (1 to 9) is bound to `pawns` (empty clears it).
enum class SquadAction : uint8_t { Enable, Disable, Order, Formation, Disband, SetGroup };
struct SquadCommand {
    SquadAction action = SquadAction::Order;
    std::vector<Entity> pawns;
    uint8_t goal = 2;       // a SquadGoal: 0 None, 1 Move, 2 AttackMove, 3 Hold, 4 Guard, 5 FallBack
    CellPos cell;
    bool hasFacing = false;
    CellPos facing;
    float radius = 0.0f;
    Entity guard = kNoEntity;
    uint8_t formation = 0;  // a Formation: 0 Loose, 1 Line, 2 Column, 3 Wedge, 4 Box
    float spacing = 0.0f;
    int group = 0;
};

// The player's party (sneed 2027-01-01, docs/design/party.md, PlayerParty.h). `map`: the tile of the other map `pawns` are on,
// -1 the colony's own. Join, Leave, Wait, Come, SendHome: `pawns` (none: for all but Join, the whole party, on every map).
// Toggle: all of `pawns` join, or leave when every one of them is in already (the P key). Call: whether the party comes to the
// player at home too (`on`). SetGroup: `pawns` are quick group `group` (1 to 9) from now on, or come to it as well (`on`);
// JoinGroup, LeaveGroup: everybody in it, on every map. SendHome: out of the party, and home from another map, walking.
enum class PartyAction : uint8_t { Join, Leave, Toggle, Call, Wait, Come, SetGroup, JoinGroup, LeaveGroup, SendHome };
struct PartyCommand {
    PartyAction action = PartyAction::Toggle;
    std::vector<Entity> pawns;
    int map = -1;
    int group = 0;
    bool on = false;
};

// Friendly factions that fight beside the colony (docs/design/allies.md, Allies.h). "ask": `faction` sends fighters against
// the enemies on the map, for goodwill (`pay` "goodwill", allies only) or for silver ("silver"), a small, usual or large
// group (`size` 0, 1, 2). "dismiss": those of `faction` here go home. `map` is the tile of the other map (the colony's attack
// on a settlement), -1 the colony's own.
struct AllyCommand {
    int map = -1;
    std::string action;
    std::string faction;
    std::string pay = "goodwill";
    int size = 1;
};

// Goods on the road (docs/design/convoys.md, Convoys.h). `visit` is the convoy, `pawn` one of the colony's near it. "hail": it
// stops to talk, again: it goes on. "guard": the colony takes the job. "demand": hand it over. "attack". "unload": the goods come
// off its `carrier`, once nobody defends it. `map` as in AllyCommand.
struct ConvoyCommand {
    int map = -1;
    std::string action;
    uint32_t visit = 0;
    Entity pawn = kNoEntity;
    int carrier = 0;
};

// People on the roads (docs/design/road-traffic.md, RoadTraffic.h). "cars" and "outings": `on` whether caravans take the colony's cars,
// and whether colonists drive to a town for the day by themselves. "outing": now, whoever would go next. The developer menu's and
// tests': "bring" somebody onto `map` (as in AllyCommand), `key` which traveller, 0 any.
struct TrafficCommand {
    int map = -1;
    std::string action;
    bool on = true;
    uint32_t key = 0;
};

// A commander for an army (docs/design/commander.md, Commander.h). Attack: `pawns` become one army that goes for `cell`: it
// splits up, keeps some back, sends them where they are needed and pulls out when beaten. Defend: it holds `cell` the same
// way. `style` is one of CommanderRules' styles (empty: it picks). Stop: the armies `pawns` are in end. RaidsOn / RaidsOff: big
// raids get a commander or don't, all of them or those of `side`.
enum class CommanderAction : uint8_t { Attack, Defend, Stop, RaidsOn, RaidsOff, PlansOn, PlansOff };
struct CommanderCommand {
    CommanderAction action = CommanderAction::Attack;
    std::vector<Entity> pawns;
    CellPos cell;
    std::string style;
    uint32_t side = 0;
};

// Feasts, weddings and holidays (docs/design/gatherings.md). `id` is the gathering's. Plan: `text` a Gatherings kind, `other` the
// faction to ask along. CallOff, PutOff (a day). Invite: `other` a faction, empty for nobody. Place: `thing` a table or campfire.
// Toast: `thing` the one the player walks raises a cup. Option: `text` holidays, weddings, harvest or guests, `on`. Now: `text`
// is held at once with a full table (the developer menu).
enum class GatheringAction : uint8_t { Plan, CallOff, PutOff, Invite, Place, Toast, Option, Now };
struct GatheringCommand {
    GatheringAction action = GatheringAction::Plan;
    uint32_t id = 0;
    std::string text;
    std::string other;
    Entity thing = kNoEntity;
    bool on = false;
};

// New commands go at the end: a save names a command by its place in this list.
using Command = std::variant<SpawnThingCommand, DestroyThingCommand, DamagePawnCommand, TendPawnCommand,
                             SetWorkPriorityCommand, CreateStockpileCommand, RemoveZoneCellsCommand,
                             SetStockpilePriorityCommand, SetStockpileAllowedCommand, OrderHaulCommand,
                             ControlPawnCommand, DirectMoveCommand, SetScheduleCommand, AssignBedCommand,
                             PlaceBlueprintCommand, CancelBuildCommand, DeconstructCommand, EquipCommand,
                             ShootCommand, SetStanceCommand, DesignateCommand, CancelDesignationsCommand,
                             DraftCommand, MoveOrderCommand, AttackOrderCommand, SetFactionCommand, SetLineageCommand,
                             ReloadCommand, AddBillCommand,
                             RemoveBillCommand, SetBillCommand, HandsOnCommand, FlickCommand, ShortCircuitCommand,
                             PlaceFloorCommand, AddFilthCommand,
                             SetResearchCommand, UnlockResearchCommand, StartRaidCommand, StartThreatCommand, SoundAlarmCommand,
                             SetDefenseRoleCommand, MarkShelterCommand, ThrowCommand, ExplodeCommand,
                             MeleeCommand, DodgeRollCommand,
                             SetOutfitCommand, EditOutfitCommand, AddOutfitCommand, RemoveOutfitCommand,
                             StripCommand, SetWeatherCommand, MarkAnimalCommand, SetTrainingCommand,
                             MarkAnimalsInAreaCommand, SetAnimalNameCommand,
                             CreateAnimalZoneCommand, RemoveAnimalZoneCellsCommand, AssignAnimalZoneCommand, SetBreedingCommand,
                             SpendTalentPointCommand, UseTalentMoveCommand, AddTalentXpCommand, RearmTrapCommand,
                             CarryWeaponCommand, SwitchWeaponCommand, CreateGrowingZoneCommand,
                             RemoveGrowingZoneCellsCommand, SetGrowingZoneCropCommand, IgniteCommand,
                             SetHomeAreaCommand, SetMedicalCareCommand, InteractCommand, SuggestConcubineCommand, ConcubineRoleCommand, SetPrisonerModeCommand,
                             SetPrisonBedCommand, PlaceUpperFloorCommand, SetRefuelCommand, SetBillOptionsCommand,
                             MoveBillCommand, StartMentalBreakCommand, EndMentalBreakCommand,
                             SetNarratorCommand, FireIncidentCommand, ContractDiseaseCommand, StartStrategyRaidCommand,
                             ShipCommand, QuestCommand, AddOperationCommand, RemoveOperationCommand,
                             TakeDrugCommand, SetDrugPolicyCommand, SetDrugPolicyEntryCommand, StartVisitCommand,
                             TradeCommand, AdjustGoodwillCommand, GiftCommand, AssaultCommand, ClimbCommand, AttuneCommand,
                             LearnPowerCommand, CastPowerCommand, SetThermostatCommand, RepairGearCommand,
                             FitUpgradeCommand, CreateAreaCommand, PaintAreaCommand, DeleteAreaCommand,
                             AssignAreaCommand, SkipNightCommand, FastTravelCommand, CancelSkipCommand, CaravanCommand, RerollColonistCommand,
                             ArtilleryCommand, ArrestCommand, PodCommand, CommsCommand, ScannerCommand,
                             InventoryCommand, SetOutfitFightGearCommand, HideGearCommand, ShieldCommand, SetDayLengthCommand,
                             SleepCommand, SetLandingZoneCommand,
                             PatchCommand, SetAlertCommand, FocusCommand, SetFightResponseCommand,
                             LevelEarthCommand, CancelEarthworksCommand, UnstuckCommand, SetWorkGroupCommand,
                             SetGrimeCommand, EditColonistCommand, SetColonistTraitsCommand, JumpCommand,
                             SlideCommand, CoverCommand, CoverAimCommand, SetGaitCommand, CarryPawnCommand, ExecuteCommand, BodyLiesCommand,
                             JetJumpCommand, AircraftCommand, PilotCommand, RideCommand, PrioritizeWorkCommand,
                             SetRepairCommand, MoveBuildingCommand, OutingCommand, DraftOrderCommand, MapCommand,
                             ThingMarkCommand,
                             SetRoofAreaCommand, GearChoiceCommand, RestoreZoneCommand, GodModeCommand,
                             SetCombatOptionsCommand, RoadCommand, DepartmentCommand, FacilityCommand,
                             SpecialOrderCommand,
                             ClaimPlaceCommand, QuestTuningCommand,
                             SquadCommand, CommanderCommand, AllyCommand, TradePersonCommand, StarshipCommand,
                             TravelToPointCommand, DevEventCommand, SetWorkSquareCommand, WireCommand, GliderCommand,
                             SlaveCommand,
                              WaterOrderCommand, GatheringCommand, AbilityCommand, ConvoyCommand, SetOutfitLookCommand, CycloneCommand, MountCallCommand, VolcanoCommand,
                             AbilityTuningCommand, TrafficCommand, PartyCommand>;

// A command as applied: `step` is the step (Sim::time().steps; the game second with the 48-minute
// day) it was applied in. Failed commands are logged too.
struct LoggedCommand {
    int64_t step = 0;
    Command command;
};

// Name used in replay files and logs, e.g. "SpawnThing".
COLONY_API const char* commandName(const Command& command);
// The other way: sets `out` to a command of the type with that name, its fields at their defaults.
// False if no command type has that name. Saves name commands this way (docs/design/saves.md), so
// the order of the types in `Command` doesn't matter to any file.
COLONY_API bool commandFromName(const std::string& name, Command& out);

}  // namespace colony
