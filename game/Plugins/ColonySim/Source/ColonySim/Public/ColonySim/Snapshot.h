#pragma once

#include "ColonySim/Boats.h"
#include "ColonySim/Fishing.h"
#include "ColonySim/AnimalLook.h"
#include "ColonySim/Arena.h"
#include "ColonySim/TownChildren.h"
#include "ColonySim/Api.h"
#include "ColonySim/Gait.h"
#include "ColonySim/Cover.h"
#include "ColonySim/CycloneWind.h"
#include "ColonySim/Volcano.h"
#include "ColonySim/TakeCover.h"
#include "ColonySim/BillMode.h"
#include "ColonySim/ClothMarks.h"
#include "ColonySim/CorpseStage.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Doors.h"
#include "ColonySim/Entity.h"
#include "ColonySim/OutfitLook.h"
#include "ColonySim/Wires.h"
#include "ColonySim/GravityWell.h"
#include "ColonySim/PortalWay.h"
#include "ColonySim/Grid.h"
#include "ColonySim/MeteorFall.h"
#include "ColonySim/JobType.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Oil.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Power.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/SurgeFront.h"
#include "ColonySim/Blizzard.h"
#include "ColonySim/FrostNova.h"
#include "ColonySim/Waves.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Wounds.h"
#include "ColonySim/Zones.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

// Unreal reads sim state through this copy, never through the sim's own containers, so the sim
// can later step on its own thread without changing the bridge. Sim::writeSnapshot fills it.
// Later tasks add what they draw or show (pawn info, work tab, room stats). See docs/design/bridge.md.

// A point on a pawn's route, in metres on its level (the middle of the cell the route goes through).
struct PathPointView {
    float x = 0.0f;
    float y = 0.0f;
};

// One hit on a building that still shows (Holes.h, docs/design/wall-holes.md): where it landed (metres, z absolute), the
// damage it still shows after repair, and what struck it (a HoleKind). Unreal knocks pieces out of the building by them.
struct HoleView {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    int damage = 0;
    uint8_t kind = 0;
};

// One thing on the map. Things off the map (e.g. a carried item) are not in the snapshot.
// How a pawn's body rests (AN1, docs/plans/animation.md "Sim hooks"): on its feet, sitting in a chair, or lying (in a
// bed, on the ground to sleep, downed or knocked down).
enum class PawnPosture : uint8_t { Stand, Sit, Lie };

// Share of a wall climb spent on the face; the rest is the mantle over the top (docs/design/climbing.md).
inline constexpr float kWallMantleFrom = 0.8f;

// A parkour move under way (docs/design/parkour.md, Parkour.h Traverse), as Unreal draws it. Times are real seconds at 1x
// (steps / 30). `kind` None: no move. The pawn's x, y and z are already where the sim has the body now.
struct TraverseView {
    TraverseKind kind = TraverseKind::None;
    LandingKind landing = LandingKind::Light;
    float time = 0.0f;      // into the move
    float seconds = 0.0f;   // its whole length
    float catchSeconds = 0.0f;  // Mantle and Climb: the run-up and catch
    float loopSeconds = 0.0f;   // Climb: hand over hand after the catch
    float x0 = 0.0f;
    float y0 = 0.0f;
    float z0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
    float z1 = 0.0f;
    float edge = 0.0f;      // metres along from (x0, y0) to the obstacle (Vault) or the face (Mantle, Climb)
    float edgeFar = 0.0f;   // Vault: to the obstacle's far side
    float topZ = 0.0f;      // Vault: the obstacle's top; Mantle and Climb: the edge pulled over
    float speed = 0.0f;     // metres per real second it came in at
    int64_t started = 0;    // the step it began: a new value is a new move
    // Mantle and Climb: where the body is when the catch ends (the hands on the face) and when the pull over the top
    // begins (traversePoint at those steps), so Unreal can fit each part of the climb's clips between them.
    float catchX = 0.0f;
    float catchY = 0.0f;
    float catchZ = 0.0f;
    float pullX = 0.0f;
    float pullY = 0.0f;
    float pullZ = 0.0f;
    // More moves (parkour.md "More moves"). WallRun: the face on the runner's right (1) or left (-1), (fx, fy) the way
    // along it, `edge` how far along before the kick, `topZ` the highest the feet get. Climb: `runUp` ran straight up
    // the face. Slide and Skid: `bumped` stopped short at something solid (it stumbles there, as part of the slide). HangDown, HangUp,
    // DownFace: (fx, fy) the way to the face, `freeHang` with nothing under the edge for the feet.
    int side = 0;
    bool runUp = false;
    bool bumped = false;
    float fx = 0.0f;
    float fy = 0.0f;
    bool freeHang = false;
    bool lateJump = false;  // Drop: the jump key would still jump (ParkourSystem::canLateJump)
};

// Hanging from an edge by the hands (parkour.md "More moves", Parkour.h Hang). The feet hang ParkourRules hangM under
// `edgeZ`; (fx, fy) is the way to the face; `shimmy` metres per real second along the edge this step (positive to the
// hanger's right, (-fy, fx)).
struct HangView {
    bool on = false;
    bool freeHang = false;
    float edgeZ = 0.0f;
    float fx = 0.0f;
    float fy = 0.0f;
    float shimmy = 0.0f;
};

// A wall's window (docs/design/windows.md).
enum class WindowState : uint8_t { None, Glass, Broken };

struct ThingView {
    Entity id = kNoEntity;
    DefId def;
    ThingCategory category = ThingCategory::Item;
    float x = 0.0f;  // metres on the level: cell centre, footprint centre, or a pawn's position
    float y = 0.0f;
    float z = 0.0f;  // ground height under it, metres (Map::heightAt)
    // Out past the map's edge (docs/design/outland.md): standing off the map, and 1 to 5 for the leg of a walk out and
    // back it is on (OutingLeg + 1), 0 when nobody walks it there.
    bool outside = false;
    uint8_t outing = 0;
    int level = 0;
    // Pawns: how fast they are moving, metres per game second (a step), and the route still ahead:
    // `waypointCount` points from Snapshot::waypoints[firstWaypoint], nearest first. The route is
    // already straightened, so the points are where the pawn turns (docs/design/movement.md).
    float vx = 0.0f;
    float vy = 0.0f;
    // The pace it walks at when under way (Mover::pace), metres per step: the gait its animation aims for.
    float pace = 0.0f;
    // Pawns on stairs or a ladder: how far along the climb, 0 to 1; x, y and z are already that
    // share of the way to the end, `level` is the one it started on (docs/design/levels.md).
    float climb = 0.0f;
    // The climb is up (or down) the face of a wall (docs/design/climbing.md): until kWallMantleFrom
    // of the way the pawn hangs on the face, rising; after it, it mantles over the top onto the floor.
    bool wallClimb = false;
    bool wallClimbUp = false;  // going up (else down); facingX/Y point at the wall either way
    // Times the height of its jump (its lineage: cat-strain 2), for Unreal's jump.
    float jumpHeight = 1.0f;
    // Parkour (docs/design/parkour.md): the vault, climb, drop or landing under way, and standing on a top surface (a
    // wall's top, a roof, a rock top: `z` is its height).
    TraverseView traverse;
    bool perched = false;
    HangView hang;
    // Riding a flying machine (docs/design/aircraft.md): its id (0 none); x, y and z are its seat, posture Sit.
    uint32_t riding = 0;
    // Riding (docs/design/riding.md). A rider: the animal under it (`mount`) or the ground vehicle (`riding`) and its
    // `rideSeat` there (0 the wheel); z is the seat, posture Sit, facingX/Y the way the mount points, `twist` how far its body is turned
    // from that to shoot (radians, left positive), `rideWind` the animal's gallop left (0 to 1). An animal under a rider:
    // who that is (`mountedBy`).
    Entity mount = kNoEntity;
    Entity mountedBy = kNoEntity;
    bool stranded = false;  // on a floating rock with no way down, and the player was told (sky-rocks.md)
    uint8_t rideSeat = 0;
    float twist = 0.0f;
    float rideWind = 1.0f;
    // Getting on (`climbing` 1: the mount as above, the pawn's own place already the seat) or off (-1: it stands beside
    // `climbMount` or `climbCraft`, whose seat `rideSeat` it left): `climbShare` 0 to 1 of the way through, `climbSide`
    // which side of the mount (1 its left, -1 its right), getting on also where it stood. An animal with a saddle on: `tacked`.
    int8_t climbing = 0;
    int8_t climbSide = 1;
    float climbShare = 0.0f;
    float climbFromX = 0.0f;
    float climbFromY = 0.0f;
    Entity climbMount = kNoEntity;
    uint32_t climbCraft = 0;
    bool tacked = false;
    // A worn jump pack's fuel (aircraft.md "Jump pack"): 0 to 1 of a full tank, -1 without one; `jumpPackJumps` the
    // leaps left in it.
    float jumpPackFuel = -1.0f;
    int jumpPackJumps = 0;
    // Taking cover (docs/design/take-cover.md): back to it, sliding along it, leaning out at its ends.
    CoverView cover;
    // On stairs or a ladder (`climb` above 0, not a wall): a ladder, and going up (else down).
    bool ladder = false;
    bool climbUp = false;
    uint32_t firstWaypoint = 0;
    uint32_t waypointCount = 0;
    // Buildings: the hits that still show in it, `holeCount` from Snapshot::holes[firstHole], oldest first.
    uint32_t firstHole = 0;
    uint32_t holeCount = 0;
    Rot4 rotation = Rot4::North;  // buildings
    int sizeX = 1;                // buildings: footprint as placed (rotation already applied)
    int sizeY = 1;
    int stackCount = 0;  // items
    // Items on a storage building with Slot sockets (docs/design/storage-buildings.md): the building, and which of its
    // `visual.storeSlots` the stack is shown at (Unreal places and scales it there). kNoEntity: lying loose.
    Entity storeOn = kNoEntity;
    uint8_t storeSlot = 0;
    float rot = 0.0f;       // items that rot: 0 fresh to 1 rotted away (docs/design/spoilage.md)
    int hitPoints = 0;   // 0 and 0 when the thing has no hit points
    int maxHitPoints = 0;
    float durability = 1.0f;  // apparel: 0 to 1, capped by the hit-point share (docs/design/apparel-durability.md)
    // Pawns with a body: can't act (pain shock, unconscious, can't move), and dead. A dead pawn
    // stays where it fell. A full health report is `Sim::healthReport`.
    bool downed = false;
    bool dead = false;
    bool storyWaits = false;   // somebody of the story the main character is to speak to, or answer, now: F at them does it
    bool questBody = false;    // a dead body the story wants something of: F at it takes that (docs/design/story.md)
    bool downedAwake = false;  // downed but conscious (not knocked out): Unreal lets it moan and beg
    // Dead bodies (docs/design/spoilage.md "Corpses"): rot-days so far, the rot stage, and the flies and
    // maggots to draw on it, 0 none to 1 a full swarm; `fliesFlying` is the share of the flies on the
    // wing (the rest sit on the body). All 0 and None for the living, machines and a body not yet looked at.
    float corpseDays = 0.0f;
    CorpseStage corpseStage = CorpseStage::None;
    float flies = 0.0f;
    float fliesFlying = 0.0f;
    float maggots = 0.0f;
    // Pawns: health of its worst body part, 0 to 1 (a body zone's for people, else its most hurt part's): the focus HP bar
    // (sneed, docs/design/focus.md). Pawns the player is focused on and the player's own pawn only; 1 for the rest.
    float lowestPart = 1.0f;
    // Pawns: the share of all its hit points it still has (Sim::wholeHealth), 0 to 1; a machine sheds parts by it.
    float wholeHealth = 1.0f;
    // Pawns: the job they are on (docs/design/jobs.md) and what it is about, and what they carry.
    JobType job = JobType::None;
    uint32_t area = 0;  // the allowed area a pawn is limited to (AreaView::id), 0 for none
    Entity jobTarget = kNoEntity;
    float jobProgress = 0.0f;  // 0 to 1: a swing of the pick, a plant being cut, a frame being built (hands-on work, U10)
    bool felling = false;      // at a tree, cutting it down (Unreal: a hand axe and the chop, docs/design/structure-damage.md)
    // Work animations (docs/design/work-tools.md, sneed 2026-11-30): on the working step of its job (at the rock, plant,
    // frame or ground, not walking there); the tool it fells and mines with (a WorkToolKind: 0 hands, 1 its melee weapon,
    // 2 a Mineaxe) and that tool's def (none for hands); and, building, whether it works high: a tall building (a wall, a
    // door) past half done. Low work (a floor, furniture, the first half of a wall) is done crouched.
    bool atWork = false;
    uint8_t workTool = 0;
    DefId workToolDef;
    // The tool it has out of its toolkit for the job in hand (ToolkitTool, 0 none; docs/design/work-tools.md "The
    // toolkit"): Unreal draws it in the right fist (UWorkToolSubsystem).
    uint8_t toolkitTool = 0;
    bool workHigh = false;
    // Welding (sneed 2026-12-07 "base work 2"): building or repairing something of metal (Metallic stuff), from
    // WorkTools `weldFrom` of a frame's work on, or at a bench with the toolkit's blowtorch. Cosmetic: Unreal puts the
    // blowtorch in the fist, a welding mask over the head (the worn headgear is untouched), sparks and its hiss.
    bool welding = false;
    DefId carriedDef;
    int carriedCount = 0;
    // Buildings: Built, or a Blueprint or Frame still to be built (docs/design/construction.md). A
    // site's `def` is the building it will become, `stuff` what it is made of (invalid for none),
    // `buildProgress` its work done, 0 to 1, and `materialsHave` of `materialsNeeded` delivered.
    // `markedForDeconstruct` is a built building with the deconstruct designation. Finished
    // buildings made of something also have `stuff`.
    ConstructionStage stage = ConstructionStage::Built;
    DefId stuff;
    DefId floor;  // a floor plan (Thing def FloorPlan): the Terrain floor def it lays
    float buildProgress = 0.0f;
    float takenDown = 0.0f;  // a built building being taken down: the share of that work done, 0 to 1 (0 again if it is dropped)
    int materialsHave = 0;
    int materialsNeeded = 0;
    bool markedForDeconstruct = false;
    bool unowned = false;   // not the colony's (Unowned: wreckage, ruins, a siege's works): never repaired
    bool noRepair = false;  // R switched repair off (NoRepair); otherwise constructors repair it when damaged
    // Knocked over (docs/design/solids.md): it lies turned about the ground line (p - (x, y)) . n == toppleEdge by the turn
    // (toppleC, toppleS) = (cos, sin), its top going towards n; colony::solidToppleTurn maps any point of the standing model.
    // toppledAt is the step it fell (Unreal draws the fall from then). uprightMarked: the player ordered it stood up.
    bool toppled = false;
    bool uprightMarked = false;
    // A brood mound (monsters.md "Insects think"): the player ordered it destroyed; how stirred up its nest is
    // (0 quiet, 1 some have gone to look at a noise, 2 all of them are out to kill).
    bool nestMarked = false;
    uint8_t nestMood = 0;
    float toppleNx = 0.0f;
    float toppleNy = 0.0f;
    float toppleEdge = 0.0f;
    float toppleC = 1.0f;
    float toppleS = 0.0f;
    uint64_t toppledAt = 0;
    // The Allow and Haul buttons (ThingMarkCommand): forbidden (a small X over it in the overseer view), and for a thing that
    // waits for the haul mark (needsHaulMark: chunks), whether it has it (a blue circle).
    bool forbidden = false;
    bool needsHaulMark = false;
    bool haulMarked = false;
    // M ordered it moved (MovePlan): where its footprint will start and which way it will face.
    bool moving = false;
    CellPos moveTo;
    Rot4 moveRot = Rot4::North;
    // Doors: 0 closed to 1 open (it opens over about 0.75 real seconds while a pawn waits).
    float doorOpen = 0.0f;
    // A wide door made of several doors side by side (Doors.h): its first door and how many there are; they all move as one.
    Entity doorFirst = kNoEntity;
    uint16_t doorCount = 1;
    DoorOrder doorOrder = DoorOrder::Auto;  // what the player told it (ThingMark::DoorStayOpen...)
    WindowState window = WindowState::None;  // walls: a window with glass, or with the glass broken
    // Work buildings with bills (docs/design/bills.md): `billCount` bills from Snapshot::bills[firstBill].
    uint32_t firstBill = 0;
    uint32_t billCount = 0;
    // Buildings that burn fuel (docs/design/fuel.md): items of fuel in it of `fuelCapacity` (0 for a
    // building with none), whether colonists refuel it by themselves, and a fill order from the player.
    float fuel = 0.0f;
    // Oil works (docs/design/oil.md): 0 to 1, how hard a pump jack, pump, refinery or gas plant works now, and how much of a
    // refinery's gas goes up its flare.
    float oilFlow = 0.0f;
    float oilFlare = 0.0f;
    uint8_t pipeArms = 0;   // OilPart::arms: bit per side something joins (1 north, 2 east, 4 south, 8 west), 16 a buried or raised link
    uint8_t pipeSpan = 0;   // a raised pipe: metres to the next support north or east of it
    bool valveShut = false;
    float fuelCapacity = 0.0f;
    bool autoRefuel = false;
    bool fillOrdered = false;
    // Pawns with needs (docs/design/needs.md): food and rest, 1 full to 0 empty, else -1; asleep
    // while lying down in a bed or on the ground.
    float food = -1.0f;
    float rest = -1.0f;
    bool asleep = false;
    // Mood (docs/design/mood.md): 0 to 100, else -1; the break band as a MoodBand (0 stable to 3 extreme).
    float mood = -1.0f;
    int moodBand = 0;
    // Social life (docs/design/social.md): a pawn's spouse, else its lover (none if it has neither), and
    // whether it is in a fight with fists.
    Entity partner = kNoEntity;
    bool socialFight = false;
    // Having lovin (docs/design/lovin.md): the couple lies in its bed under the covers; Unreal shows a small hearts icon
    // over them, nothing more.
    // `lovinPose` is a LovinPose (0 side by side, 1 spooning, 2 embracing, cuddling under the covers; a kiss now and
    // then is Unreal's to add). No nudity and no sex animation.
    bool lovin = false;
    int lovinPose = 0;          // 3: self-lovin, alone under the covers
    // Laying an egg (docs/design/egg-laying.md): an EggPhase (0: not at it), how far through it (0 to 1), and the egg once it is
    // out. `eggBare`: what she wears on her legs alone isn't drawn just then, as if she had it off; it stays hers and worn.
    uint8_t eggPhase = 0;
    bool eggBare = false;
    float eggShare = 0.0f;
    Entity egg = kNoEntity;
    Entity eggBed = kNoEntity;  // the bed she lays it on, from the walk there on; kNoEntity: on the ground
    // Libido, 0 to 1 (sneed 2026-12-04, docs/design/lovin.md "Libido"); below 0: this pawn has none.
    float libido = -1.0f;
    // Recreation, comfort and outdoors needs (docs/design/recreation.md): 0 empty to 1 full, else -1.
    float joy = -1.0f;
    float comfort = -1.0f;
    float outdoors = -1.0f;
    // Pawns: how they hold their body and which way they face (a unit vector; +x east), the gun
    // in their hands (invalid if none) and steps until it can start a new shot (0: ready).
    // Downed pawns lie prone (docs/design/combat.md).
    Stance stance = Stance::Standing;
    bool atGraveside = false;  // at a funeral, in its place: facingX/Y point at the grave (docs/design/burials.md)
    float facingX = 1.0f;
    float facingY = 0.0f;
    DefId weapon;
    // Dual wielding (sneed 2026-12-08): the one-handed melee weapon in the left hand (invalid: none) and the item.
    DefId offhand;
    Entity offhandItem = kNoEntity;
    int shotReadyIn = 0;
    // Pawns with a gun that takes a magazine (docs/design/aiming.md): rounds left of magazineSize
    // (both 0 without one), and whether it is reloading (shotReadyIn then counts the reload down).
    int rounds = 0;
    int magazineSize = 0;
    bool reloading = false;
    // A launcher's ammo (docs/design/launcher-ammo.md): the rounds left, the loaded ones included, and the most it holds,
    // for the weapon in a pawn's hands or a weapon lying about (-1 and 0: it never runs out). And the rounds a reload
    // would end with.
    int ammoLeft = -1;
    int ammoHolds = 0;
    int reloadTarget = 0;
    // The reload under way (docs/design/reloading.md): its steps left and in all, and whether the gun had run dry.
    int reloadLeft = 0;
    int reloadTotal = 0;
    bool reloadEmpty = false;
    // sneed's cooldown bursts (docs/design/aiming.md): shots left in the gun's store of `shotStoreSize`, and the steps
    // until it is full again of the `refillSteps` it started at (both 0 when full). For the player's yellow bar.
    int shotStore = 0;
    int shotStoreSize = 0;
    int refillLeft = 0;
    int refillSteps = 0;
    // The player's gun kick (P2, docs/design/shooter-feel.md): where the shots are going above and to
    // the right of where the player aims, in degrees, from the last shots; it wears off by itself. The
    // camera shows the same offset. Zero for everyone else.
    float kickUp = 0.0f;
    float kickSide = 0.0f;
    // A dodge roll in progress (P2): 0 none, 1 start-up, 2 rolling (hitProof says whether bullets pass
    // through it), 3 recovery; the steps left in that phase and its direction (unit vector).
    uint8_t rollPhase = 0;
    int rollStepsLeft = 0;
    float rollDirX = 0.0f;
    float rollDirY = 0.0f;
    bool hitProof = false;
    // A clip that is moving the body (docs/design/body-motion.md): the MotionClips def (invalid: none, or a plain
    // push), the clip seconds played so far, and its play rate (clip seconds per real second). Unreal plays
    // that clip at that time with its root motion dropped (a time that went back means the clip began again): the
    // position above already follows the clip's path.
    DefId motionClip;
    float motionTime = 0.0f;
    float motionRate = 0.0f;
    bool motionPush = false;  // a plain push is moving it (no clip)
    bool motionUpper = false;  // the clip is drawn on the upper body over walking legs (staggers, the player's swings)
    bool motionFreeFeet = false;  // the clip leaves the feet to the player: it doesn't move the body
    // Several weapons (P1, docs/design/weapons.md): the weapon def carried in each slot (Primary, Sidearm, Melee;
    // invalid for none), in the hands or on the body, and while the pawn switches the slot it switches to and
    // the steps left (255 and 0 when it does not).
    DefId carried[3];
    // The weapon items themselves (for their tooltips, colony::describeItem) and their quality (-1 none).
    Entity carriedItem[3] = {kNoEntity, kNoEntity, kNoEntity};
    int carriedQuality[3] = {-1, -1, -1};
    int carriedAmmo[3] = {-1, -1, -1};  // the rounds left with a launcher; -1: it never runs out
    uint8_t switchSlot = 255;
    int switchStepsLeft = 0;
    uint8_t hands = 0;            // for casting (abilities.md "Free hands"): 1 the weapon is being put away, 2 the hands are free
    int handsStepsLeft = 0;       // of putting it away
    // Pawns (docs/design/explosives.md): grenades on the belt, steps until the next throw can start
    // (0: ready), and whether a blast has thrown the pawn to the ground (it lies prone meanwhile).
    int grenades = 0;
    int throwReadyIn = 0;
    bool knockedDown = false;
    // Pawns: their side (1 is the player's), and for fighters (docs/design/fighters.md) whether the
    // player drafted them, whom they shoot at, the cell they hold and whether they are falling back.
    uint32_t faction = 1;
    bool ally = false;    // of another faction, but on the player's side (docs/design/allies.md)
    bool onFire = false;  // burning (docs/design/fire.md)
    bool drafted = false;
    bool fighting = false;
    Entity fightTarget = kNoEntity;
    CellPos fightSpot;
    bool fallingBack = false;
    // Stealth (docs/design/stealth.md), for fighters: 0 unaware, 1 suspicious, 2 alerted, and where it last noticed
    // something (for a "?" or "!" over its head and the way it looks).
    uint8_t alert = 2;
    bool hasSuspect = false;
    float suspectX = 0.0f;
    float suspectY = 0.0f;
    // F6 (docs/design/raids.md): the colony's colonists' defense role (0 Defender, 1 Shelter, 2 Keep
    // working); whether the alarm called it up; a fighter heading for a shelter or fleeing the map;
    // and for raiders their squad (0 for none).
    uint8_t defenseRole = 0;
    bool defending = false;
    bool sheltering = false;
    bool fleeing = false;
    uint32_t squad = 0;
    uint8_t party = 0;         // the player's party (docs/design/party.md): 0 not in it, 1 in it but about its own business, 2 with the player, 3 told to wait
    uint16_t partyGroups = 0;  // its quick groups, bit 0 for group 1
    uint32_t commandSquad = 0;  // the player's (or a scene's) command squad it is in, 0 for none (docs/design/squads.md)
    // Prisoners (docs/design/prisoners.md): held in a prison bed, what wardens do with it (a PrisonerMode number) and its
    // resistance; a bed marked for prisoners.
    bool prisoner = false;
    uint8_t prisonerMode = 0;
    float resistance = 0.0f;
    float will = 0.0f;           // a prisoner's will (Enslave and ReduceWill wear it down)
    // Slaves (docs/design/prisoners.md, Slaves): the colony's slave, and its suppression (0 to 1; low means it may rebel).
    // The player frees one with SetPrisonerModeCommand "Emancipate" or "Release".
    bool slave = false;
    bool houseGuest = false;  // stays with the colony and helps, but takes no orders (Travellers.h)
    bool questPrey = false;   // the animal a quest is about
    float suppression = 0.0f;
    // Cuffs, irons, ropes and chains on it (docs/design/captives.md), all false when nothing holds it: a bound::Wrists number, the rest of
    // bound::Holds, who it is chained to by the neck and the wall shackles or frame it hangs in.
    struct Bound {
        uint8_t wrists = 0;
        bool ankles = false;
        bool hogtied = false;
        bool collar = false;
        bool rope = false;
        Entity ahead = kNoEntity;
        Entity shackles = kNoEntity;
        bool any() const { return wrists != 0 || ankles || hogtied || collar; }
    };
    Bound bound;
    bool cowering = false;          // after a session with an overseer (docs/design/overseeing.md), or out of terror (Terror)
    // Visitors (docs/design/trade.md): a pawn of a visit (a VisitorRole number: 0 visitor, 1 trader, 2 guard) and the visit's id.
    bool visitor = false;
    uint8_t visitRole = 0;
    uint32_t visit = 0;
    bool prisonBed = false;
    // F10 (docs/design/field-care.md): defenseRole 3 is Medic and 4 Firefighter; a fighter carrying a downed friend
    // to cover has it in `rescuing` (the friend's position follows the fighter's after the LiftPawn action).
    Entity rescuing = kNoEntity;
    // Carrying a body on the back (docs/design/weapon-hold.md): the downed pawn or corpse this pawn carries now (a
    // fighter's rescue once lifted, or a rescue, capture or corpse-hauling job), and on the carried one, who carries it.
    Entity carryingPawn = kNoEntity;
    Entity carriedBy = kNoEntity;
    // The carry's animation (docs/design/pawn-carry.md), on the carrier: a CarryPhase (0 none, 1 lifting the body onto the back,
    // 2 carrying, 3 setting it down), how far through a lift or lay (0 to 1), and while laying where it goes (metres) and whether
    // into a bed. The player's colonist also has the downed body X would pick up, and whether X would put the carried one in a bed.
    uint8_t carryPhase = 0;
    float carryShare = 0.0f;
    float carryToX = 0.0f;
    float carryToY = 0.0f;
    bool carryToBed = false;
    bool carryFront = false;  // in both arms before the chest, not on the back
    Entity carryPickable = kNoEntity;
    // The player's colonist: the dead machine whose core F would take now (sneed 2026-12-10), or kNoEntity.
    Entity coreLootable = kNoEntity;
    // Executions (docs/design/executions.md): whom the player's colonist could execute now (X); and on both of a pair under way,
    // the other one, whether it is a long one, whether the victim is dead yet, and on the victim how it takes it.
    Entity executable = kNoEntity;
    Entity executing = kNoEntity;    // on the killer: its victim
    Entity executedBy = kNoEntity;   // on the victim: its killer
    uint8_t executionTemper = 0;     // ExecutionTemper: 0 begs, 1 defies, 2 says nothing
    int16_t executionMove = -1;     // ExecutionRules::moves, once the scene itself plays
    float executionSeconds = 0.0f;  // ...and how far it has got
    bool executionDone = false;
    bool carryBedNear = false;
    bool carrySeatNear = false;  // a prisoner of the story on the back, and a car beside that takes them
    // Humanlike pawns: their looks, Snapshot::looks[looks]; -1 for other things.
    int32_t looks = -1;
    // Pawns with a body (docs/design/wounds.md): their wounds and lost parts that show on the skin, `woundCount` from
    // Snapshot::wounds[firstWound]; blood lost (0 to 1, 1 is death) and how fast it is going (blood loss a day).
    uint32_t firstWound = 0;
    uint32_t woundCount = 0;
    float bloodLoss = 0.0f;
    float bleedPerDay = 0.0f;
    // Buildings with a power part (docs/design/power.md): whether they have power, the net they are
    // in (Snapshot::powerNets[powerNet - 1]; 0 for none), watts now (+ generating, - drawing) and,
    // for batteries, how full (0 to 1; -1 for other buildings).
    PowerState power = PowerState::None;
    uint32_t powerNet = 0;
    float powerWatts = 0.0f;
    float batteryFill = -1.0f;
    // Pawns with needs: the beauty need (docs/design/room-stats.md), 0 to 1 with 35% to 65% neutral; else -1.
    float beautyNeed = -1.0f;
    // Animals (docs/design/animal-life.md): life stage (0 baby, 1 juvenile, 2 adult) and body size in
    // RimWorld's units (a human is 1); -1 and 0 for other things. `food` (a share of their capacity),
    // `asleep` and `faction` (100 for wild) are filled for them too.
    int lifeStage = -1;
    float bodySize = 0.0f;
    // Animals in fights (docs/design/animal-fights.md): 0 calm, 1 hunting a pawn, 2 avenging a hurt, 3 manhunter;
    // `animalMode` is the AnimalMode number (Flee to Seized are fights; GoToWater, Drink, Rest, Alert, Stalk after them).
    int animalTemper = 0;
    int animalMode = 0;
    float turnPerStep = 0.0f;  // radians: a heavy animal turns no faster, and `facing` is the way its body points (docs/design/big-animals.md); 0 for the rest
    AnimalLook animalLook;  // its own size, build and colours (docs/design/animal-ways.md "Looks"); plain for other things
    // Animals and husbandry (docs/design/husbandry.md): marked to be tamed (wild) or slaughtered (tame), the animal zone it
    // stays in (0 none), and the tricks it has learned and that are wanted, a bit per Trainable (Obedience 1, Release 2,
    // Rescue 4, Haul 8). A tame animal's `faction` is the player's.
    bool markTame = false;
    bool markSlaughter = false;
    bool markHunt = false;  // a wild animal marked to be hunted (N2, docs/design/hunting.md)
    uint32_t animalZone = 0;
    std::string animalName;  // the player's name for a tame animal, or empty
    uint32_t learnedTricks = 0;
    uint32_t wantedTricks = 0;
    // Breeding and products (docs/design/breeding.md): sex (0 male, 1 female; -1 for other things), carrying young, and how
    // full its milk and wool are, 0 to 1 (-1: it gives none now).
    int sex = -1;
    bool pregnant = false;
    float milkFullness = -1.0f;
    float woolFullness = -1.0f;
    bool breedingOff = false;     // the player switched breeding off for this animal itself (its zone may switch it off too)
    Entity animalBed = kNoEntity; // the animal bed it sleeps in (docs/design/husbandry.md, Animal beds); none: the ground
    // Pawns in melee (docs/design/melee.md): winding up a swing at meleeTarget (the hit comes in
    // meleeStepsLeft steps) or recovering from one, and whether their weapon is raised to block.
    MeleePhase meleePhase = MeleePhase::Ready;
    int meleeStepsLeft = 0;
    Entity meleeTarget = kNoEntity;
    bool meleeAimed = false;  // a swing where the player clicked, from its start to the end of its recovery: the body faces it, not its walk
    bool meleeWalks = false;  // the player may walk under this attack (SwingMove): the sim moves the body, the keys only steer
    bool blocking = false;
    // The timed parry (docs/design/parry.md): steps until its weapon meets parryFoe's (-1: none that will work), and steps
    // since it last did (-1: not lately); parryPart: that one only softened the blow.
    int parryIn = -1;
    int parrySince = -1;
    Entity parryFoe = kNoEntity;
    bool parryPart = false;
    bool struckStill = false;  // held by the hitstop of a melee blow (hitstop.md): the body and its clip stand still in the step after this one
    bool pouncing = false;  // a pouncing machine in the air of its spring (Fighters.h Pounce)
    // Thrown bodies (thrown-bodies.md). Flung: in the air or tumbling, going thrownV metres a step, for `thrownSteps` steps
    // now. In a beast's jaws: whose. `thrownLift`: the middle of the body over the ground, metres, for both. A beast at its grab: steps
    // into it (0 not), and whom it is after or has.
    bool thrown = false;
    float thrownLift = 0.0f;
    float thrownVx = 0.0f;
    float thrownVy = 0.0f;
    float thrownVz = 0.0f;
    int thrownSteps = 0;
    Entity heldBy = kNoEntity;
    bool mindHeld = false;  // `heldBy` holds it with the mind (abilities.md): it hangs free in the air, going thrownV
    int grabStep = 0;
    Entity grabPrey = kNoEntity;
    // On its own wings (docs/design/flight.md), from the crouch before the leap to the touch-down; z is where its feet are.
    struct Flying {
        bool on = false;
        uint8_t phase = 0;      // FlightPhase
        int step = 0;           // steps in it
        float lift = 0.0f;      // metres over the ground under it
        float vx = 0.0f;        // metres a second
        float vy = 0.0f;
        float vz = 0.0f;
        float yaw = 0.0f;       // radians, from x toward y
        float bank = 0.0f;      // radians, right wing down
        float pitch = 0.0f;     // radians: 0 upright, 1.4 lying on the air
        float flap = 0.0f;      // 0 gliding to 1 all it has
        float beat = 0.0f;      // where in a stroke, 0 to 1
        float spread = 0.0f;    // 0 folded to 1 full
        float stamina = 1.0f;
        uint8_t attack = 0;     // FlightAttack
        int strikeIn = 0;       // steps to a dive's blow
        uint8_t blow = 0;       // FlightAttack: its last blow...
        int sinceBlow = -1;     // ...and the steps since; -1 when that is long ago
        Entity prey = kNoEntity;
        bool arms = false;      // whom it carries is in its arms, not its feet...
        float held = 0.0f;      // ...and this far up from the ground into them, 0 to 1
        // It has a gun or a bow up for somebody within the reach of its arms: where the middle of them is from its own chest, metres.
        bool aims = false;
        uint8_t aimKind = 0;    // FlightAimKind
        float aimX = 0.0f;
        float aimY = 0.0f;
        float aimZ = 0.0f;
    };
    Flying flying;
    // Running on walls and roofs (docs/design/wall-running.md); z is where its feet are.
    struct OnWall {
        uint8_t move = 0;       // WallMove: 0 on the ground like anybody else, 1 running, 2 leaping
        int step = 0;           // steps in it, of...
        int steps = 0;          // ...a leap's length
        bool strikes = false;   // the leap is at somebody
        float upX = 0.0f;       // away from what it runs on
        float upY = 0.0f;
        float upZ = 1.0f;
        float aheadX = 1.0f;    // where its nose points
        float aheadY = 0.0f;
        float aheadZ = 0.0f;
        float vx = 0.0f;        // metres a second
        float vy = 0.0f;
        float vz = 0.0f;
        int sinceStrike = -1;   // steps since it came down on somebody; -1 when that is long ago
    };
    OnWall wall;
    bool lurks = false;  // a monster that stands in wait, dead still (docs/design/haunts.md)
    // On its way up out of a void rift (docs/design/void-rift.md "Climbing out"): x and y above are where its body is by then.
    struct Rising {
        float share = -1.0f;            // 0 to 1; under 0: it isn't
        uint32_t rift = 0;
        float x = 0.0f, y = 0.0f;       // where it will stand...
        float dx = 1.0f, dy = 0.0f;     // ...and which way that is out of the hole
        float away = 0.0f, way = 0.0f;  // metres from the middle of the hole to there, and from where it hung
        float hole = 0.0f;              // from the middle of the hole to its edge
        bool floats = false;
        bool falls = false;             // it was killed on the way and falls back in
    };
    Rising rising;
    bool raises = false;  // it is calling the dead up (docs/design/undead.md)
    // Under a glider or a parachute, or falling before it opens (docs/design/gliders.md); z is where its feet are.
    struct Gliding {
        bool on = false;
        bool canopy = false;
        uint8_t phase = 0;    // GlidePhase
        int step = 0;
        DefId def;            // the glider's Things def
        float lift = 0.0f;    // metres over the ground under it
        float vx = 0.0f;      // over the ground, metres a second
        float vy = 0.0f;
        float vz = 0.0f;
        float air = 0.0f;     // through the air
        float yaw = 0.0f;     // where its nose points
        float bank = 0.0f;    // radians, right side down
        float lean = 0.0f;    // 1 forward to -1 back
        float open = 0.0f;    // the cloth, 0 folded to 1 full
        float torn = 0.0f;    // 0 whole to 1 in shreds
    };
    Gliding gliding;
    // Held up by the flight spell (Levitate.h); z is where its feet are.
    struct Levitation {
        bool on = false;
        uint8_t phase = 0;    // LevitatePhase
        bool fast = false;
        float seconds = 0.0f;  // since the phase began
        float left = 0.0f;    // seconds of it that are left
        float most = 0.0f;
        float room = 0.0f;    // metres over what is under it
        float vx = 0.0f, vy = 0.0f, vz = 0.0f;  // metres a second
    };
    Levitation levitation;
    // Out of their mind with fear (Dread.h): cowering where they are (`cowering` is set too), else running.
    struct Terror {
        bool on = false;
        bool cowers = false;
        float seconds = 0.0f;  // since it took them
        float left = 0.0f;     // seconds of it that are left
    };
    Terror terror;
    uint8_t burrowPhase = 0;  // a burrower's BurrowPhase (Animals.h): 1 digging in, 3 bursting up (2, under the ground, is off the map)
    bool magField = false;      // a magnetic field is up round it (the remnant seraph; Sim::magFieldUp)
    // War machines (docs/design/mech-warfare.md): shut down by an EMP or a hack (Stunned) now; its energy dome's radius
    // (metres, 0 for none), how full it is (0 to 1; 0 while collapsed) and whether it is up; the thing its hack beam
    // holds now (kNoEntity none).
    // A Remnant cluster's building or machine (docs/design/mech-clusters.md): asleep, its machine at work, and a line for its panel.
    bool clusterPart = false;
    bool clusterAsleep = false;
    bool clusterWorking = false;
    std::string clusterNote;
    bool stunned = false;
    float domeRadius = 0.0f;
    float domeFill = 0.0f;
    bool domeUp = false;
    // A worn shield belt (docs/design/shield-belts.md): its def (invalid: none), whether its field is up, how full it is (0 to
    // 1), whether it is broken and charging, the damage it stops full, the real seconds until it is full, the belt's size and
    // the field: a ball this big (metres), its middle this high over the feet.
    DefId belt;
    bool beltUp = false;
    bool beltBroken = false;
    float beltFill = 0.0f;
    float beltHolds = 0.0f;
    float beltSeconds = 0.0f;
    float beltSize = 1.0f;
    float beltRadius = 0.0f;
    float beltMiddle = 0.0f;
    Entity hackTarget = kNoEntity;
    int pulseWait = 0;  // a disruptor's steps until it may pulse again: it jumps up the step it pulses (0 for none)
    // A war machine's own move under way (docs/design/mech-moves.md): the clip it plays (empty: none), the steps into it, a
    // number that goes up with each one, and the spot it aims at (a shell's, a raising's).
    std::string mechMove;
    int mechMoveSteps = 0;
    int mechMoveSerial = 0;
    float mechMoveX = 0.0f;
    float mechMoveY = 0.0f;
    // Eyes of its that hurt with a look, at it now (docs/design/onlooker.md): which of them, the RayKind (Gaze.h), whether it burns or
    // still aims, how far through that it is (0 to 1), and where the line ends.
    struct Look {
        uint8_t eye = 0;
        uint8_t kind = 0;
        bool burns = false;
        float share = 0.0f;
        float x = 0.0f, y = 0.0f, z = 0.0f;
    };
    std::vector<Look> gazes;
    bool suicideArmed = false;  // a suicide drone armed and diving in, its fuse running (Fighters.h Suicide)
    uint8_t wingHurt[2] = {0, 0};  // how hurt its left and right wing are, 0 whole to 100 broken or gone (Health.h Wings)
    uint16_t severed = 0;    // the limbs it has lost, SeveredBits (Health.h; body-health.md part F): Unreal hides them and caps the stump
    // Artificial limbs (docs/design/artificial-limbs.md): the LimbTier fitted in each LimbSlot (Health.h; 0 for flesh or none),
    // and a bit per slot (1 << slot) for one broken at 0 hit points: Unreal draws the fitted limb, and a broken one hangs limp.
    uint8_t limbTiers[4] = {0, 0, 0, 0};
    uint8_t limbsBroken = 0;
    // Focus and footwork (docs/design/focus.md): the swing under way goes down at a body on the ground (a downward poke,
    // smash or hack); the pawn it is locked on to (it faces it; the player's lock-on camera follows it when focusPlayer);
    // stepping round or back from its enemy (a strafe or back step, facing the focus); what it does about enemies.
    bool meleeLow = false;
    // Elden Ring style melee (souls-combat.md): stamina and poise as shares of their bars (1 full), the attack under way
    // (SoulsAttack; 255 none) and its place in its combo, a heavy held at its charge point, and reeling (a poise break,
    // a broken guard or a blocked hit's stun: no attacking).
    float stamina = 1.0f;
    float poise = 1.0f;
    uint8_t meleeKind = 255;
    uint8_t meleeCombo = 0;
    bool meleeCharging = false;
    bool meleeStunned = false;
    // A finisher under way (sneed 2026-11-20): 1 + its MeleeRules finishers index (0: none), how far through it is (0 to
    // 1, the blow at its hitSeconds share) and the body on the ground it is at. Unreal kneels or bends the body over it
    // and drives the weapon in along the finisher's own path.
    uint8_t meleeFinisher = 0;
    float meleeFinisherT = 0.0f;
    Entity meleeFinisherTarget = kNoEntity;
    Entity focusTarget = kNoEntity;
    bool focusPlayer = false;
    bool footwork = false;
    FightResponse fightResponse = FightResponse::Attack;
    bool sprinting = false;  // sprinting now: an AI fighter fleeing or charging in (focus.md), or the player (gait.md)
    // Walk, run or sprint (docs/design/gait.md): the leg animations Unreal plays. The player's is its pick; an AI pawn's
    // comes from what it is doing and how fast it goes.
    Gait gait = Gait::Run;
    bool breathing = false;  // catching its breath after a sprint: no stamina comes back yet
    bool crawling = false;   // downed by the torso and awake: Unreal plays a crawl when it moves (body-health.md part D)
    // Pawns in water (docs/design/water.md): metres of water over the ground at their feet (the surface is z + waterDepth),
    // and whether it is past their shoulders, so they swim (a swim animation, the body floating at the surface).
    float waterDepth = 0.0f;
    bool swimming = false;
    // Swimming for fun (docs/design/pools.md): what it does in the water (SwimStroke in Pools.h, 0 none), and whether it has
    // its swimwear on instead of its clothes (from the edge until it is out again).
    uint8_t swimStroke = 0;
    bool swimwear = false;
    // Pawns: dirt and blood on the body, its clothes and its melee weapon (docs/design/grime.md), each 0 clean to 1.
    // The blood is the Filth def `bloodFilth` (its `look` has the wet and dry colours) and `bloodAge` game seconds old
    // (it dries from wet to dry over Blood.DryMinutes); the weapon's likewise. A def that is not valid: no blood.
    float dirtLegs = 0.0f;
    float dirtBody = 0.0f;
    float blood = 0.0f;
    DefId bloodFilth;
    float bloodAge = 0.0f;
    float weaponBlood = 0.0f;
    DefId weaponBloodFilth;
    float weaponBloodAge = 0.0f;
    int patchZone = -1;      // patching this body zone itself (body-health.md part B), -1 when not patching
    int patchStepsLeft = 0;
    // Turrets and traps (docs/design/defense.md). A turret: what it is doing (a TurretPhase number) and the pawn it
    // is aiming at. A trap: 0 not a trap, 1 armed, 2 sprung (waiting to be rearmed).
    uint8_t turretPhase = 0;
    Entity turretTarget = kNoEntity;
    uint8_t trapState = 0;
    // Manned artillery (docs/design/artillery.md), which also sets turretPhase and turretTarget: the colonist ordered to
    // man it, whether it is at its post now, the player's aim (a point, or a pawn it follows) and hold fire.
    Entity artilleryCrew = kNoEntity;
    bool artilleryManned = false;
    bool artilleryAim = false;
    float artilleryAimX = 0.0f;
    float artilleryAimY = 0.0f;
    Entity artilleryAimPawn = kNoEntity;
    bool holdFire = false;
    // Clothes (docs/design/apparel.md). Pawns: the outfit they follow (0 for other things), whether a strip
    // order is on them, and what they wear: `apparelCount` pieces from Snapshot::apparel[firstApparel], in the
    // order put on. Apparel items on the map: their `stuff` (as for buildings), `quality` (a place in
    // QualityRules.levels, -1 for things without one) and whether they are tainted. Crafted weapons have a
    // `stuff` and a `quality` too (C14).
    uint32_t outfit = 0;
    bool markedForStrip = false;
    OutfitLookView look;       // how its outfit has its clothes drawn (OutfitLook.h)
    bool hideGear = false;     // the look-only switch: don't draw its clothes and armour (docs/design/armour.md)
    int dressingSteps = 0;     // steps left putting a piece of armour on from its bag in a fight, 0 for none
    bool shieldUp = false;     // holding its shield up (docs/design/shields.md); `facingX/Y` is where it points
    bool shieldSlung = false;  // its shield hangs on its back behind a two-handed weapon (or while dual wielding)
    DefId shield;              // the shield it wears (invalid: none) and what it is made of, for drawing it
    DefId shieldStuff;
    uint32_t firstApparel = 0;
    uint32_t apparelCount = 0;
    // Inventory and carry weight (docs/design/inventory.md). Pawns: what they carry in kg (worn, weapons, bag,
    // hauled stack) and what they can carry, and their bag: `inventoryCount` items from Snapshot::inventory[firstInventory].
    float loadKg = 0.0f;
    float capacityKg = 0.0f;
    // Pawns: how fast they walk as a share of their def's speed (load, talents, a stagger, worn weight, hunger), which
    // the player's own walk in direct mode follows; and whether they are starving (food 0: 75% speed, needs.md).
    float moveFactor = 1.0f;
    bool starving = false;
    uint32_t firstInventory = 0;
    uint32_t inventoryCount = 0;
    int quality = -1;
    bool tainted = false;
    // Repair and upgrades (docs/design/repair.md). Apparel and weapons on the map: whether a colonist is to repair them.
    // Guns: the part ordered fitted (invalid for none) and the parts already fitted, `fittedCount` of them from
    // Snapshot::fittedParts[firstFitted], in the order fitted.
    bool repairMarked = false;
    DefId fitOrder;
    uint32_t firstFitted = 0;
    uint32_t fittedCount = 0;
    // Resonance (docs/design/resonance.md). Pawns: steps left of a stun (0: not stunned), whether a numb or burden
    // is on them, and for a pawn winding up a power, the Powers def and the steps until it goes off.
    int stunnedFor = 0;
    bool numbed = false;
    bool burdened = false;
    DefId castPower;
    int castStepsLeft = 0;
    // Pawns in a mental break (docs/design/mental-breaks.md): its MentalBreaks def, invalid when not in one.
    DefId mentalBreak;
    // What the animation needs (AN1, docs/plans/animation.md "Sim hooks"). Pawns: posture and the chair or bed it uses
    // (none on the ground); pain, 0 to 1 (health's total); the interaction showing on it now (Interactions def, invalid
    // for none; the other pawn; whether this one spoke; whether it worked; game seconds it still shows); steps left of a
    // bullet stagger (0: not staggered); the tool of the current or last melee swing (an index into its weapon's or
    // body's tools, as the MeleeSwing event's `message` names it) and whether it is a strong one; for a pawn with a fight
    // target, the height in metres of what stands in the next cell toward it (0 open, 25.5 a wall) and that direction
    // (a Dir8 number); and while walking over a low obstacle in its cell (sandbags, a fence), how tall it is (metres).
    PawnPosture posture = PawnPosture::Stand;
    Entity seat = kNoEntity;
    // In a bunk bed (`building.bunk`): which bunk, 0 the bottom; the sleeper is drawn over the bunk's middle at the
    // def's `visual.sleepHeights[bunkTier]` (docs/design/storage-buildings.md, Bunks).
    uint8_t bunkTier = 0;
    int32_t motion = -1;  // the everyday motion it plays: an index into Snapshot::motions, -1 for none (mocap-clips.md)
    bool motionTool = false;  // that motion holds a thing of its own, no work tool (a fishing rod, a ukulele)
    float pain = 0.0f;
    DefId talkDef;
    Entity talkWith = kNoEntity;
    bool talkStarted = false;
    bool talkOk = true;
    int talkSecondsLeft = 0;
    int staggeredFor = 0;
    uint8_t meleeTool = 0;
    bool meleeStrong = false;
    float coverHeight = 0.0f;
    uint8_t coverDir = 0;
    float vaultHeight = 0.0f;
    // Crash landing (docs/design/crash-landing.md). Pawns still in their landing pod: `inPod`, the pod, and `podStepOut`
    // -1 while waiting inside, 0 to 1 through stepping down the ramp to (x, y). Not in the colonist bar, not orderable.
    // A landing pod: `opened` once its hatch has blown.
    bool inPod = false;
    float podStepOut = 1.0f;
    // How high over the ground it is drawn (metres): on the pod's floor inside, coming down the ramp, 0 off its foot.
    float podLift = 0.0f;
    // On a pole or a ladder at a hanging wire's end (docs/design/power-wires.md): the feet that high over the ground (x, y are
    // already against it, facingX/Y towards it), `poleMove` 1 climbing, -1 coming down, 0 at work, 2 sliding down in a hurry.
    float poleLift = 0.0f;
    bool onPole = false;
    int8_t poleMove = 0;
    Entity pod = kNoEntity;
    bool opened = false;
    // The magnet gauntlets (docs/design/magnet-gauntlets.md): the thing held in their field (invalid: none), how many and
    // what it weighs.
    DefId magnetHeld;
    int magnetHeldCount = 0;
    float magnetHeldKg = 0.0f;
};

// An everyday motion (docs/design/mocap-clips.md "In the game"): which one, and where the body goes while it plays. Only
// for drawing: the pawn's own position (ThingView::x, y) is where the sim has it.
struct MotionView {
    DefId def;                // Motions def
    Entity with = kNoEntity;  // the other one of a pair
    uint8_t side = 0;         // MotionSide: 0 alone, 1 the one who leads, 2 the other
    bool placed = false;      // x, y and the facing hold (never for the pawn the player drives)
    float x = 0.0f;           // map metres
    float y = 0.0f;
    float faceX = 0.0f;       // unit; 0, 0 keeps the way it stands
    float faceY = 0.0f;
    float seatM = 0.0f;       // the seat's or mattress's height over the floor; fishing: the water's over the feet (below 0); leaning: the rail's
    float sync = -1.0f;       // the sim's own clock for it, real seconds at 1x since it began (a pair's, a body being lifted); -1 none
};

// One piece of worn apparel (Unreal draws each layer on the pawn, torn by `hitPointShare`).
struct ApparelView {
    Entity item = kNoEntity;
    DefId def;
    DefId stuff;      // invalid for none
    int quality = 2;
    float hitPointShare = 1.0f;  // 0 to 1
    float durability = 1.0f;     // 0 to 1, capped by hitPointShare; 0 is tattered (docs/design/apparel-durability.md)
    bool tainted = false;
    uint32_t firstMark = 0;  // its holes, slashes and burns in Snapshot::clothMarks
    uint32_t markCount = 0;
};

// One item in a pawn's bag (docs/design/inventory.md).
struct InventoryItemView {
    Entity item = kNoEntity;
    DefId def;
    int count = 1;
    float massKg = 0.0f;  // the whole stack, as heavy as it is for this pawn (its skills make some things lighter)
    int quality = -1;     // QualityRules level, -1 for a thing without one (its tooltip's colour)
};

// An outfit policy by the id the commands use.
struct OutfitView {
    uint32_t id = 0;
    std::string name;
    bool armourInBag = false;   // its armour is kept in the bag and put on for fights (docs/design/armour.md)
    bool clothesInBag = false;  // ...and its clothes (not hats), for nudists
};

// A raid squad on the map (docs/design/raids.md). `state` is a SquadState: 0 Advance, 1 Hold,
// 2 FallBack, 3 Rout.
struct SquadView {
    uint32_t id = 0;
    uint32_t faction = 0;  // its pawns' faction
    uint8_t state = 0;
    int members = 0;       // still with it: on the map, downed ones included
    int started = 0;
    CellPos target;        // the cell it goes for
    uint8_t strategy = 0;  // RaidStrategy (F12): 0 Assault, 1 Sappers, 2 DropPods, 3 Thieves, 4 Kidnappers, 5 Siege, 6 Saboteurs, 7 Abductors, 8 Frenzy, 9 Scouts
    bool breaching = false;  // sappers are digging through a wall...
    CellPos breach;          // ...this one
    uint8_t siegeStage = 0;  // a siege's SiegeStage (docs/design/sieges.md): 0 March, 1 Build, 2 Shell, 3 Assault
    CellPos camp;            // and its camp's middle
    std::string factionDef;  // Factions defName
    std::string after;       // what it came for, in plain words ("your battery"), empty when that is just the fight
    uint8_t mission = 0;     // MissionStage: 0 on the way, 1 at it, 2 done and leaving
    bool unseen = false;     // nobody in the colony has noticed it: don't show it
};

// A command squad (the RTS layer, docs/design/squads.md). `goal` is a SquadGoal (0 None, 1 Move, 2 AttackMove, 3 Hold,
// 4 Guard, 5 FallBack), `formation` a Formation (0 Loose, 1 Line, 2 Column, 3 Wedge, 4 Box), `mood` a SquadMood
// (0 Steady, 1 Pinned, 2 FallingBack).
struct CommandSquadView {
    uint32_t id = 0;
    uint32_t side = 0;
    uint8_t goal = 0;
    uint8_t formation = 0;
    uint8_t mood = 0;
    int members = 0;
    int able = 0;
    int enemies = 0;      // able enemies its members know of
    CellPos target;
    float radius = 0.0f;  // Hold's area
    Entity guard = kNoEntity;
    float centreX = 0.0f;  // the formation's middle now
    float centreY = 0.0f;
    float faceX = 0.0f;
    float faceY = 1.0f;
};

// An army under a commander (docs/design/commander.md): the player's own, never another side's (their plans are for the
// player to find out). `stance` 0 attacking, 1 defending; `phase` 0 forming up, 1 fighting, 2 pulling out.
struct ArmyView {
    uint32_t id = 0;
    uint8_t stance = 0;
    uint8_t phase = 0;
    std::string style;
    CellPos objective;
    int started = 0;
    int able = 0;
    int groups = 0;
    int reserves = 0;             // groups held back
    std::vector<uint32_t> squads;  // its groups' CommandSquadViews
};

// A thing in a trader's stock.
struct StockView {
    std::string thing;  // Things defName
    int count = 0;
};

// Visitors, a trade caravan or an orbital trader on the map (docs/design/trade.md). `kind` is a VisitKind (0 visitors, 1 caravan,
// 2 orbital), `phase` a VisitPhase (0 staying, 1 leaving). The trader's `stock` is what the colony may buy; send a TradeCommand to trade.
// A person who can change hands with a trader (docs/design/slave-market.md): its market value (the price is this times the same
// factors as goods), and whether it is the colony's to sell or the trader's.
struct PersonForSaleView {
    Entity pawn = kNoEntity;
    float value = 0.0f;
    bool ours = false;
};

struct VisitView {
    uint32_t id = 0;
    uint8_t kind = 0;
    uint8_t phase = 0;
    std::string faction;
    std::string traderKind;
    Entity trader = kNoEntity;  // the pawn to trade with, none for a ship
    int64_t leaveAt = 0;        // game second
    int silver = 0;             // what the trader can pay with
    int members = 0;
    CellPos spot;               // where they gather and where goods are put down
    std::vector<StockView> stock;
    bool buysPeople = false;    // the trader takes prisoners and slaves
    std::vector<PersonForSaleView> people;
};

// Goods of the towns on their way over this map (docs/design/convoys.md, Convoys.h). Its people and goods are the visit `visit`.
// Unreal draws the wagons (a pack animal and a truck are drawn as what they are) and the packs from `load`.
struct ConvoyCarrierView {
    uint8_t kind = 0;           // 0 a pack animal, 1 a drawn wagon, 2 a truck, 3 a car of a goods train, 255 not on the map
    Entity beast = kNoEntity;
    uint32_t craft = 0;
    int car = -1;
    float x = 0.0f;             // metres; of a wagon, its middle
    float y = 0.0f;
    float dirX = 1.0f;
    float dirY = 0.0f;
    float rolled = 0.0f;        // metres its wheels have turned
    bool loaded = false;
};
struct ConvoyView {
    uint32_t visit = 0;
    uint8_t way = 0;            // ConvoyWay
    uint8_t phase = 0;          // ConvoyPhase
    std::string faction;
    std::string from;           // the towns' names
    std::string to;
    float x = 0.0f;             // who walks in front, or where that one was last
    float y = 0.0f;
    Entity trader = kNoEntity;  // whom to talk to
    int guards = 0;             // able people with it
    float worth = 0.0f;
    int pay = 0;                // for guarding it
    bool hired = false;
    bool hostile = false;
    bool gives = false;         // they would hand the goods over now
    bool robbers = false;       // some are on the map
    std::string held;           // why it can't be unloaded, empty when it can
    int64_t goesAt = 0;         // game second it goes on; 0: it isn't standing
    std::vector<std::string> load;  // Things, the most worth first
    std::vector<ConvoyCarrierView> carriers;
};

// A shuttle (docs/design/landing.md). `phase` is a ShuttlePhase (0 descending, 1 landed, 2 ascending, 3 crashing, 4 wreck) and `progress` runs 0 to
// 1 through it (1 while landed). (x, y) is the footprint's middle in metres and `ground` the ground height there; `rot` is the
// Rot4 (0 North: the nose points to +y, the door is on the -x side). `building` is the impassable Things building it stands
// as. Unreal draws the flight path, the thrusters, the flames and the dust from these.
// A severed limb or head on the ground (body-health.md part F): which piece (a SeveredBit, Health.h), the body it came off
// (for its looks; the body may be gone), where it fell and how far it has rotted (0 fresh to 1 gone). Unreal drops a
// physics prop there; where the prop comes to rest is its own business.
struct SeveredPieceView {
    uint32_t id = 0;
    Entity from = kNoEntity;
    uint16_t bit = 0;
    float x = 0.0f;
    float y = 0.0f;
    int level = 0;
    float decay = 0.0f;
};

// A flying machine (docs/design/aircraft.md, Aircraft.h): where it is (metres; z above sea level), which way the nose
// points (`yaw` radians, along (cos, sin) on the map), its pitch and roll (degrees), the fan rings' tilt (0 level to 1
// cruise), the gear (1 down), the fans' spin (0 to 1), the turret's yaw off the nose and the gun's pitch (radians),
// whether its gun fired this step, its phase (an AircraftPhase), hit points left (0 to 1), its rider and side.
// Fishing and boats (docs/design/fishing.md, boats.md).
struct FishingGroundView {
    uint32_t id = 0;
    CellRect rect;
    bool on = true;
    float keep = 0.5f;           // stops at this share of the most
    float full = 0.0f;           // the water's fish now, of the most
    WaterKind water = WaterKind::Pond;
    std::vector<DefId> kinds;    // the commonest first, up to five
};
struct FishingLineView {
    Entity pawn = kNoEntity;
    float x = 0.0f;              // the float
    float y = 0.0f;
    bool bite = false;           // strike now
    int steps = 0;               // since it was cast
};
struct ShoalView {
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.0f;
};
struct FishTrapView {
    Entity trap = kNoEntity;
    int held = 0;
    int holds = 0;
};
struct BoatView {                // with its AircraftView of the same id
    uint32_t craft = 0;
    BoatTask task = BoatTask::None;
    bool work = true;
    float water = 0.0f;          // aboard: 1 sinks it
    float surface = 0.0f;        // still water's height here
    float waves = 0.0f;          // their height (boatWave)
    float holdKg = 0.0f;
    float holdMost = 0.0f;
    BoatGoods hold;
    BoatGoods wanted;
    float goalX = 0.0f;
    float goalY = 0.0f;
};
struct WatersView {
    std::vector<FishingGroundView> grounds;
    std::vector<FishingLineView> lines;
    std::vector<ShoalView> shoals;
    std::vector<FishTrapView> traps;
    std::vector<BoatView> boats;
    float windX = 0.0f;
    float windY = 0.0f;
};

struct AircraftView {
    float fuel = -1.0f;   // 0 to 1 of its chemfuel tank, -1 for a machine that needs none
    uint32_t id = 0;
    DefId def;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float vz = 0.0f;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float roll = 0.0f;
    float tilt = 0.0f;
    float gear = 1.0f;
    float spin = 0.0f;
    float turretYaw = 0.0f;
    float gunPitch = 0.0f;
    float steer = 0.0f;   // ground vehicles: front wheels' turn (radians, left positive)
    float wheel = 0.0f;   // ground vehicles: wheel turn (radians, wrapped)
    bool firing = false;
    float aimPitch = 0.0f;  // a rider's gun pitch (degrees); its line is along yaw at this pitch (the crosshair)
    float spread = 0.0f;    // a rider's gun's spread now (fireFrom's share; grows as it heats)
    float spinUp = 0.0f;    // a rider's gun wound up, 0 to 1
    uint8_t phase = 0;
    float health = 1.0f;
    float ground = 0.0f;  // the ground (or roof) under it
    Entity rider = kNoEntity;
    uint32_t faction = 1;
    Entity target = kNoEntity;
    bool waiting = false;  // in the air with nowhere to land yet: it circles until a place is free (air-traffic.md)
    bool workUse = true;   // colonists may take it to get to work...
    bool forWork = false;  // ...if it is a machine for that at all (WorkFlights.h)
};

struct ShuttleView {
    uint32_t id = 0;
    Entity building = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
    float ground = 0.0f;
    uint8_t rot = 0;
    uint8_t phase = 0;
    float progress = 0.0f;
    uint32_t visit = 0;
    CellPos door;  // where people step out and board
    std::string craft;    // its Things def: which shuttle to draw
    std::string faction;  // whose it is, or empty
    uint8_t purpose = 0;  // 0 a visit, 1 a raid or allies, 2 a quest
    int aboard = 0;       // people still inside
    float gunYaw = 0.0f;  // its nose gun, degrees from straight ahead, to port and up positive
    float gunPitch = 0.0f;
    bool gunBusy = false;  // it has a target
};

// A craft flying over with paratroopers (docs/design/gliders.md section 5): off the map at both ends of its line.
struct AirdropView {
    uint32_t id = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;      // above sea level
    float yaw = 0.0f;    // the way it flies, radians from x toward y
    float speed = 0.0f;  // metres a second
    std::string craft;   // its Things def
    std::string faction;
    int aboard = 0;      // yet to jump
};

// What a faction thinks of the colony: goodwill from -100 to 100 and its relation (0 hostile, 1 neutral, 2 ally).
struct GoodwillView {
    std::string faction;
    float goodwill = 0.0f;
    uint8_t relation = 1;
    // docs/design/factions.md
    bool emerged = true;       // false: nobody has met it yet
    bool noReputation = false; // it keeps no score of the colony (survivors)
    bool provoked = false;     // its people on this map fight back; `calmAt` the game second they let it rest
    int64_t calmAt = 0;
};
// A quest, offered or finished (docs/design/quests.md): `state` is a QuestState (0 Offered, 1 Active, 2 Completed, 3 Failed, 4 Declined,
// 5 Expired), `expiresAt` the game second an unanswered offer lapses, `deadline` the game second an active raid quest fails
// (0 for none), `people` how many come, `points` the raid's points (0 for none), `rewards` the defName and count of each reward item.
struct QuestView {
    uint32_t id = 0;
    std::string kind;
    std::string label;
    uint8_t state = 0;
    int64_t expiresAt = 0;
    int64_t deadline = 0;
    int people = 0;
    float points = 0.0f;
    int effort = 0;           // 1 to 5, or 0 for one that asks nothing (docs/design/difficulty.md)
    std::string effortName;   // "hard"
    std::string effortWho;    // who to bring
    int partyLeast = 0;       // and how many that is, you counted (0: it doesn't say)
    int partyMost = 0;
    std::string advice;       // a sentence more about it, or empty
    int xp = 0;               // what the main character gets for it
    std::vector<std::pair<std::string, int>> rewards;
    // The main story (docs/design/story.md): its chapters are never offered; `steps` are the ones the player can see.
    bool story = false;
    bool main = false;  // of the main line; everything else is a side quest
    int chapter = 0;  // 0: a story event that is no chapter (the Vigil's scouts)
    struct Step {
        std::string label;
        bool done = false;
        int have = 0;
        int need = 1;
    };
    std::vector<Step> steps;
    // The place the current step is about: its world tile (-1 none, or a game with no world), its name, and, when it is on the
    // colony's own map (`siteHome`), its middle and radius in metres.
    // Under way now, so no event comes on top of it; or it can be made so with QuestCommand "start" ("Start now").
    bool started = false;
    bool canStart = false;
    std::string startWhy;  // why not, when it is one that has a "Start now"
    int siteTile = -1;
    std::string siteName;
    bool siteHome = false;
    bool asksHere = false;    // the main character stands before whoever asks: the answers in `options` can be given now
    bool sitePlaced = false;  // a story's place: siteX and siteY are known, on the map of siteTile
    float siteX = 0.0f;
    float siteY = 0.0f;
    float siteRadius = 0.0f;
    // A scene that waits for the player to begin it (QuestCommand "scene"): its Scenes def and what the button says.
    std::string scene;
    std::string sceneButton;
    // A quest that uses the world (docs/design/world-quests.md): `label` is its own title and `rewards` what it pays by now.
    // Somebody who asks to live with the colony (docs/design/newcomers.md): what race they are, and the sound of them saying
    // `text`, empty while there are no voices.
    bool newcomer = false;
    std::string race;
    std::string voice;
    bool errand = false;
    std::string text;    // the offer
    std::string giver;   // who asks
    int goodwill = 0;    // what doing it as asked is worth to the giver's side
    std::string now;     // the question waiting for an answer, or how it ended
    int64_t decideBy = 0;  // game second its first possible answer is taken; 0 when nothing waits
    struct Option {
        std::string id;      // QuestCommand "choose": `kind`
        std::string label;
        std::string does;    // what comes of it
        std::string whyNot;  // empty when it can be chosen now
    };
    std::vector<Option> options;
};

// A place of the main story that exists (docs/design/story.md): on the colony's own map (`home`: its middle and radius in
// metres) or on the world tile `tile`.
struct StoryPlaceView {
    std::string key;
    std::string label;
    int tile = -1;
    bool home = false;
    bool entered = false;
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.0f;
};

// A place away from the base the player knows of: one a quest or the story named, one somebody walked past, or the town a quest
// is about. For the markers on the world map and the overseer map. On the colony's snapshot it lists every map's.
enum class KnownPlaceState : uint8_t { Heard, Found, Entered, Cleared, Claimed };
struct KnownPlaceView {
    std::string key;      // empty for one nobody asked for
    std::string name;
    std::string kind;     // SiteKinds, or "Town"
    int tile = -1;        // its world tile; -1 for a game with no world
    bool home = false;    // on the colony's own map
    bool placed = false;  // its map exists: `x`, `y` and `radius` (metres on that map) are known
    float x = 0.0f;
    float y = 0.0f;
    float radius = 0.0f;
    KnownPlaceState state = KnownPlaceState::Heard;
    uint32_t quest = 0;   // the open quest it belongs to
    bool story = false;
    bool canClaim = false;  // ClaimPlaceCommand at (x, y) on `tile` would work
};

// Something written the player has found: `name` is a StoryLogs defName (its label, sender, date and text are in the def).
// Something of the story the player has for good (`name`: a QuestItems def): no thing, so nothing can happen to it.
struct QuestItemView {
    std::string name;
    int64_t at = 0;
};

struct StoryLogView {
    std::string name;
    int64_t at = 0;
    bool read = false;
};

// The ship's persona once the player has it (docs/design/persona.md, Persona.h). Its words are in its def: personaWords(def, id).
struct PersonaView {
    DefId def;  // a Personas def; invalid before it is found
    int64_t since = 0;
    int unheard = 0;  // said by itself and not looked at yet
    struct Said {
        std::string id;
        int64_t at = 0;
        bool heard = false;
    };
    std::vector<Said> said;           // oldest first
    std::vector<std::string> topics;  // what it can be asked now
    std::string next;                 // its words on what to do next
    uint32_t nextQuest = 0;           // the quest they are about (QuestView::id); 0 for none
};

// One burrower under the ground now, for the snapshot (Unreal draws the ridge of churned earth over it).
struct BurrowView {
    Entity id = kNoEntity;
    DefId def;
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;  // metres a step it moved last
    float vy = 0.0f;
};

// A bullet in flight (docs/design/combat.md). Unreal draws a tracer along its velocity; it
// appears with a ShotFired event and disappears with a ProjectileHit event. A thrown grenade is here
// too (docs/design/explosives.md): its def is the grenade's Projectiles def, it appears with a
// GrenadeThrown event and goes with an Explosion; `fuse` is -1 while it flies and the steps left
// once it lies on the ground (its velocity is 0 then). A mortar shell is here too (docs/design/artillery.md): on its
// arc, from a ShotFired to a ProjectileHit.
struct ProjectileView {
    Entity id = kNoEntity;
    DefId def;  // Projectiles def
    float x = 0.0f;  // metres; z above sea level
    float y = 0.0f;
    float z = 0.0f;
    float vx = 0.0f;  // metres per step
    float vy = 0.0f;
    float vz = 0.0f;
    int level = 0;
    int fuse = -1;
    // A thing flung by the magnet gauntlets rides this projectile (docs/design/magnet-gauntlets.md): Unreal draws it
    // instead of the projectile's own mesh. Invalid for none.
    DefId payload;
    int payloadCount = 0;
    float payloadKg = 0.0f;
};

// How a pawn looks (docs/design/looks.md). The lineage is invalid if the defs have no such
// Lineages def (the test defs).
struct PawnLooksView {
    DefId lineage;
    bool female = false;
    BodyType body = BodyType::Average;
    float weight = 0.0f;  // -1 thin to 1 heavy
    float height = 1.0f;  // times 1.80 m
    LooksColor skin;
    LooksColor hair;
    // V1 (docs/design/looks.md): the face, hair style, beard, body hair and skin marks.
    float faceShape = 0.5f;
    float brow = 0.5f;
    float nose = 0.5f;
    float jaw = 0.5f;
    LooksColor eyes;
    std::string hairStyle;  // empty for a pawn from an older save
    std::string beard;
    float bodyHair = 0.0f;
    std::vector<LooksMark> tattoos;
    std::vector<LooksMark> scars;
    std::string creator;  // the character creator's look text (PawnLooks::creator), or empty
    uint8_t builds = 0;    // PawnLooks::builds
    // What food and work have made of a colonist (Needs::fat, muscle), in steps of a twentieth: no redress every second.
    float fatNow = 0.0f;
    float muscleNow = 0.0f;
    // Every field, so the drawing can keep what it worked out from a look until any of it changes.
    bool operator==(const PawnLooksView&) const = default;
};

// One bill on a work building, in the building's order (first is tried first).
struct BillView {
    uint32_t id = 0;  // the id the bill commands use, per building
    DefId recipe;     // a Recipes def
    BillMode mode = BillMode::Count;
    int count = 0;    // Count: times left; UntilHave: the stock to reach; Forever: 0
    bool suspended = false;
    // The bill's details (C14, docs/design/crafting.md); the commands SetBillOptions and MoveBill change them.
    int skillMin = 0;
    int skillMax = 20;
    float radius = 0.0f;     // metres from the building ingredients are taken from; 0 anywhere
    uint32_t storeZone = 0;  // the stockpile the products go to; 0 none
    uint32_t countZone = 0;  // the stockpile an "until you have" bill counts in; 0 the whole map
    int unpauseAt = 0;
    bool satisfied = false;  // an "until you have" bill waiting for the stock to fall to `unpauseAt`
    std::vector<DefId> disallowed;  // ingredient item defs it may not use
    int ordered = 0;  // Count: the times last ordered; a Count bill at 0 is done (red) and can be ordered again
};

// One stockpile zone: `cellCount` cells from Snapshot::zoneCells[firstCell].
struct ZoneView {
    ZoneId id = kNoZone;
    StoragePriority priority = StoragePriority::Normal;
    uint32_t firstCell = 0;
    uint32_t cellCount = 0;
};

// One animal zone: `cellCount` cells from Snapshot::animalZoneCells[firstCell]. A pen is walled in all round.
struct AnimalZoneView {
    uint32_t id = 0;
    uint32_t firstCell = 0;
    uint32_t cellCount = 0;
    bool pen = false;
    bool breedingOff = false;  // the animals in it do not mate
};

// One allowed area (docs/design/areas.md): `cellCount` cells from Snapshot::areaCells[firstCell].
struct AreaView {
    uint32_t id = 0;
    std::string name;
    uint32_t firstCell = 0;
    uint32_t cellCount = 0;
};

// One growing zone (C13): `cellCount` cells from Snapshot::growingZoneCells[firstCell], growing `crop`.
struct GrowingZoneView {
    uint32_t id = 0;
    DefId crop;
    uint32_t firstCell = 0;
    uint32_t cellCount = 0;
};

// An enclosed room (docs/design/rooms.md); the outdoors is not listed. Ids are good until the next
// change to the walls.
struct RoomView {
    RoomId id = kNoRoom;
    RoomRole role = RoomRole::None;
    int cellCount = 0;
    CellRect bounds;
    bool outdoors = false;  // enclosed but with cells the roof does not reach
    int openRoofCount = 0;
    int beds = 0;
    int tables = 0;
    int chairs = 0;
    int stoves = 0;
    // Room stats (docs/design/room-stats.md); all 0 for a room without stats (open to the sky).
    // The names of their stages come from beautyLabel(), spaceLabel() and the like (RoomStats.h).
    bool hasStats = false;
    float beauty = 0.0f;
    float space = 0.0f;
    float wealth = 0.0f;
    float cleanliness = 0.0f;
    float impressiveness = 0.0f;
    float temperature = 0.0f;  // degrees Celsius (docs/design/temperature.md)
};

// A floor laid on a cell, and a pile of filth on one (docs/design/room-stats.md).
struct FloorView {
    CellPos cell;
    DefId def;  // a Terrain def
    DefId stuff;  // what it is made of (a Things def), invalid for none
};

struct FilthView {
    CellPos cell;
    DefId def;  // a Filth def
    int thickness = 1;
    float age = 0.0f;  // game seconds since it was last added to (blood dries and fades by it)
};

// A fire in a cell, its size 0 to 1.75 (docs/design/fire.md).
struct FireView {
    CellPos cell;
    float size = 0.0f;
};

// Smoke and tox gas in a ground cell, each 0 to 255 (docs/design/gas.md).
struct GasView {
    CellPos cell;
    uint8_t smoke = 0;
    uint8_t tox = 0;
};

// One mark on a cell: mine here, cut this plant, harvest it (docs/design/mining.md).
struct DesignationView {
    CellPos cell;
    DesignationKind kind = DesignationKind::None;
};

// One cell of deep resources a scanner found (docs/design/deep-mining.md).
struct DeepCellView {
    CellPos cell;
    DefId def;       // the item under it
    int units = 0;
};

// One research project and where it stands (docs/design/research.md).
struct ResearchView {
    DefId project;          // a Research def
    double progress = 0.0;  // points so far (the cost when done)
    double cost = 0.0;
    bool done = false;
    bool available = false;  // not done, every prerequisite done: can be picked
    bool current = false;
};

// The spaceship ending (docs/design/ship.md). `phase` is a ShipPhase number.
struct ShipView {
    uint8_t phase = 0;
    int64_t activationLeft = 0;  // game seconds until the reactor is active (0 unless activating)
    int waves = 0;               // siege waves sent
    int beams = 0, caskets = 0, reactors = 0, engines = 0, cores = 0, sensors = 0;
    int riders = 0;              // living riders in caskets that touch a beam
    bool canLaunch = false;
    std::string problem;         // why not, in plain words
    bool won = false;
    int escaped = 0;
    Entity reactor = kNoEntity;  // the reactor warming up or active (none when idle)
    std::vector<std::pair<Entity, Entity>> aboard;  // casket and its rider, in boarding order (riders not yet checked for a beam)
};

// The colony's starship (docs/design/starship.md). `stage` is a StarshipStage number. While it is being built Unreal draws the
// sections that stand at the dock; from stage 2 on it is machine `craft` in the aircraft of the map of tile `craftMap`.
struct StarshipView {
    struct Section {
        std::string name;
        std::string label;
        int done = 0;
        int units = 1;
    };
    struct Gun {
        float yaw = 0.0f;    // degrees, as in ShipGunState
        float pitch = 0.0f;
        std::vector<float> recoil;  // metres back, for each barrel
    };
    uint8_t stage = 0;
    float dockX = 0.0f, dockY = 0.0f, dockYaw = 0.0f;
    std::vector<Section> sections;
    int64_t warmUpLeft = 0;  // game seconds
    int waves = 0;
    float fuel = 0.0f, fuelMax = 0.0f;
    bool orbit = false;
    bool holdFire = false;
    int escaped = 0;
    uint32_t craft = 0;
    int craftMap = -1;
    std::string problem;     // why it can't take off, in plain words
    std::vector<Gun> guns;   // in the order of the Ships def
    std::vector<float> parts;  // health of each part that can be shot off, 0 (gone) to 1: the guns first, then the loose pieces
};

// A caravan (docs/design/caravans.md). `state` is a CaravanState number: 0 forming on the map, 1 travelling,
// 2 resting for the night, 3 waiting on a tile. Tiles are World tile indices (-1 none).
struct CaravanView {
    int id = 0;
    uint8_t state = 0;
    int tile = -1;
    int nextTile = -1;
    int destination = -1;
    float progress = 0.0f;     // 0 to 1 of the way to nextTile
    int pawns = 0;             // members (downed ones too)
    int items = 0;             // stacks it carries
    float massKg = 0.0f;
    float capacityKg = 0.0f;
    float tilesPerDay = 0.0f;  // at the next tile's cost and its load, counting the night's rest; 0 when it can't move
};

// Transport pods loading (docs/design/transport-pods.md).
struct PodGroupView {
    int id = 0;
    uint8_t state = 0;                // PodGroupState: 0 loading, 1 boarding, 2 ready
    std::vector<Entity> pods;
    std::vector<Entity> passengers;   // still to get in
    std::vector<Entity> aboard;       // in a pod (off the map)
    std::vector<Entity> toLoad;       // stacks on the map still to carry in
    std::vector<Entity> loaded;       // stacks inside (off the map)
    float massKg = 0.0f;              // all of it, loaded or not
    float capacityKg = 0.0f;
    int rangeTiles = -1;              // how far the launchers' fuel reaches; -1 when a pod has no launcher or too little
};

// Transport pods in the air.
struct PodFlightView {
    int id = 0;
    int from = -1;
    int to = -1;
    uint8_t arrival = 0;   // PodArrival: 0 land, 1 caravan, 2 gift
    int pods = 0;
    int pawns = 0;
    int items = 0;
    float progress = 0.0f; // 0 to 1
};

// Another map (W5, docs/design/other-maps.md): a tile caravans have visited, kept as a sim of its own
// (Sim::otherMap(tile) for its things and its own snapshot).
struct OtherMapView {
    int tile = -1;
    std::string name;   // the settlement's name, else the biome's label
    int size = 0;       // cells per side
    int colonists = 0;  // of the colony, there now
    int caravans = 0;   // forming there to leave
    // A settlement's people there (W6, docs/design/settlements.md): their faction, their visit on that map (for
    // TradeCommand and GiftCommand with `map` = the tile), how many are left, and whether they fight the colony.
    std::string faction;
    uint32_t visit = 0;
    int residents = 0;
    bool hostile = false;
    // The colony's attack on it (docs/design/assault.md): the phase (AssaultPhase: 0 none, 1 under attack, 2 taken,
    // 3 repelled, 4 withdrawn), the line its defenders hold (0 wall, 1 inner ring, 2 keep), its able defenders, groups on
    // the way (the faction's reinforcements, the colony's allies) and whether the colony razed it.
    uint8_t assault = 0;
    int assaultLine = 0;
    int defenders = 0;
    int reinforcementsComing = 0;
    int alliesComing = 0;
    bool razed = false;
};

// The date, the weather and the sky's mood (docs/design/weather.md). Snow per cell is not here:
// read `Sim::weather().snowDepth(cell)` when `snowChanges` goes up.
struct WeatherView {
    int year = 0;       // 0 for the first
    int dayOfYear = 0;  // 0 to 59
    int season = 0;     // 0 spring to 3 winter
    float temperature = 15.0f;  // outdoors, degrees Celsius
    DefId weather;      // the Weathers def now, and the one it is changing from
    DefId previous;
    float transition = 1.0f;  // 0 just changed to 1 fully changed: blend the looks by it
    float skyGlow = 1.0f;     // the effects now, blended by the transition
    float rainRate = 0.0f;
    float snowRate = 0.0f;
    float wetness = 0.0f;
    uint64_t snowChanges = 0;
    float snowCover = 0.0f;   // share of the map's cells with snow
};

// The narrator (docs/design/narrator.md): which one and the difficulty (invalid DefIds while it is
// off), the colony's wealth and threat points at its last check, and incidents so far. Letters come
// as Letter events.
// A spell in force because of an incident (cold snap, heat wave, eclipse, aurora): its Incidents def and the game
// seconds it started and ends.
struct NarratorConditionView {
    DefId incident;
    int64_t startsAt = 0;
    int64_t endsAt = 0;
};

struct NarratorView {
    DefId narrator;
    DefId difficulty;
    float wealth = 0.0f;
    float threatPoints = 0.0f;
    float questPoints = 0.0f;      // the same for a quest of fair effort
    uint32_t incidents = 0;
    // When things happen (docs/design/narrator.md): game second the next event of each side is due if nothing holds it (-1
    // none), what holds them now in plain words (empty: nothing), and how much faster they tick after having been held.
    int64_t nextHostileAt = -1;
    int64_t nextFriendlyAt = -1;
    std::string heldBy;
    float buildUp = 0.0f;
    std::vector<NarratorConditionView> conditions;  // T2: the spells in force now
};

// Night skip and fast travel (docs/design/skip-travel.md). `skipKind` is a SkipKind number (0 none, 1 night, 2 travel).
struct TravelView {
    uint8_t skipKind = 0;
    int64_t skipEndsAt = 0;       // game second the running skip ends
    bool canSkipNight = false;    // a night skip could start now
    std::string skipWhy;          // when it could not: why, in plain words
    uint32_t nights = 0;          // night skips that ran to the end
    uint32_t travels = 0;         // fast travels that arrived
    uint32_t visitedBlocks = 0;   // places visited
    int visitedBlockSize = 8;     // metres per visited block
};

// A talent rank the protagonist has bought (docs/design/talents.md).
struct TalentRankView {
    DefId talent;  // a Talents def
    int rank = 0;
};

// A talent move the protagonist has learned, for the bar and its keys. Real seconds at 1x.
struct TalentMoveView {
    DefId talent;  // a Talents def with a `move`
    int rank = 0;
    float activeLeft = 0.0f;    // 0 when it isn't working now
    float activeFor = 0.0f;
    float cooldownLeft = 0.0f;  // 0 when it is ready
    float cooldownFor = 0.0f;   // what cooldownLeft started at
    bool toggle = false;        // switched on and off (focus): `activeLeft` is what is left of `activeFor` in the player's own seconds, on or off
    bool on = false;
    float charge = 1.0f;        // 0 empty, 1 full
    float worldSpeed = 1.0f;    // how fast the world goes while it is on
};

// The protagonist's talent progress. One entry per pawn that has talents, in id order.
// A loose thing in the air or held up by a mind (docs/design/abilities.md). It has no ThingView meanwhile.
struct FlungView {
    Entity thing = kNoEntity;
    DefId def;
    DefId stuff;             // what it is made of, invalid for none
    int count = 1;
    float x = 0.0f, y = 0.0f, z = 0.0f;     // its middle, metres, z above sea level
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;  // metres a second
    float qw = 1.0f, qx = 0.0f, qy = 0.0f, qz = 0.0f;  // from how it stands facing North
    float wx = 0.0f, wy = 0.0f, wz = 0.0f;  // radians a second
    float hx = 0.0f, hy = 0.0f, hz = 0.0f;  // half its size
    float kg = 0.0f;
    bool held = false;
};

// Somebody holding something with the mind now.
struct MindGripView {
    Entity caster = kNoEntity;
    Entity what = kNoEntity;
    DefId ability;
    bool person = false;
    uint8_t phase = 0;       // GripPhase: 0 straining to come loose, 1 held, 2 drawn back, 3 being set down
    float phaseT = 0.0f;     // 0 to 1 through the strain or the draw
    float holdLeft = 0.0f;   // real seconds at 1x
    float holdMost = 0.0f;
    float kg = 0.0f;
    float half = 0.35f;      // about half its size, metres
    float x = 0.0f, y = 0.0f, z = 0.0f;     // its middle
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;  // metres a second
    float throwSpeed = 0.0f;
    bool drag = false;       // dragged slowly through the air, not following the aim
    bool placed = false;     // dragged there, and staying there
    float dragSpeed = 0.0f;  // how fast it can be dragged, metres a second
};

// Somebody casting a spell now (docs/design/abilities.md "Spells").
struct SpellCastView {
    Entity caster = kNoEntity;
    DefId ability;
    uint8_t kind = 0;        // AbilityKind: 1 fireball, 2 thunderbolt, 3 cone of cold, 4 knell, 5 frostbolt, 6 starless maw
    uint8_t phase = 0;       // SpellPhase: 0 hands not free yet, 1 swelling (or calling), 2 full, 3 the arm swings
    float phaseT = 0.0f;     // 0 to 1 through the phase
    float power = 0.0f;      // 0 to 1: a fireball's size, how near the lightning is
    float secondsLeft = 0.0f;  // until it is full, goes by itself, or strikes
    float ball = 0.0f;       // metres, half as wide as the fire in the hand
    float radius = 0.0f;     // metres it would burst or strike over
    float x = 0.0f, y = 0.0f, z = 0.0f;     // the hand
    float spotX = 0.0f, spotY = 0.0f, spotZ = 0.0f;  // where the lightning comes down
    int shot = 0;            // pulses of a knell gone
    float sinceShot = 0.0f;  // real seconds at 1x since the last of them
    std::vector<Entity> marks;  // whom they are for
};

// A fireball in the air.
struct SpellBallView {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    DefId ability;
    float power = 0.0f;
    float ball = 0.0f;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;  // metres a second
    float age = 0.0f;                       // real seconds at 1x
};

// A blast of icy wind (docs/design/abilities.md "Cone of cold"), from when it goes until a while after it is spent. Where its parcels
// struck is where ice grows; the list only gets longer.
struct ColdBlastView {
    struct Strike {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float nx = 0.0f, ny = 0.0f, nz = 1.0f;  // the way the surface faces
        float wx = 1.0f, wy = 0.0f, wz = 0.0f;  // the way the wind came
        float cold = 0.0f;                      // 0 to 1
        float hard = 0.0f;                      // m/s into it
        Entity thing = kNoEntity;
        bool pawn = false;
    };
    uint32_t id = 0;
    Entity caster = kNoEntity;
    DefId ability;
    float age = 0.0f;  // real seconds at 1x
    float x = 0.0f, y = 0.0f, z = 0.0f;     // the hands now...
    float dx = 1.0f, dy = 0.0f, dz = 0.0f;  // ...and the way it goes
    float reach = 0.0f, mouth = 0.0f, wide = 0.0f, speed = 0.0f, seconds = 0.0f;
    bool blowing = false;
    std::vector<Strike> strikes;
};

// Freezing dark on the ground (docs/design/abilities.md "Starless maw").
struct DarkZoneView {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    DefId ability;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float radius = 0.0f;
    int level = 0;
    float age = 0.0f, life = 0.0f;  // real seconds at 1x
    int half = 0;                   // cells from the middle to the edge of the square round it
    std::vector<uint8_t> cells;     // which of them it got to, row by row
};

// A hole in the ground that things climb out of, and the heavy vapour that lies round it (docs/design/void-rift.md).
struct RiftView {
    uint32_t id = 0;
    DefId def;
    Entity caster = kNoEntity;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int level = 0;
    float hole = 0.0f, reach = 0.0f;  // metres from its middle to its edge, and to where the vapour ends
    float open = 0.0f;                // 0 shut to 1 as wide as it gets
    float age = 0.0f;                 // real seconds at 1x
    float shutting = -1.0f;           // since it began to shut; under 0: it hasn't
    float light[3] = {0.42f, 0.22f, 1.0f};  // the colour that comes up out of it
};

// Somebody who just blinked: the way feet would have taken, first point where they left.
struct BlinkView {
    struct Point {
        float x = 0.0f, y = 0.0f, z = 0.0f;
    };
    uint32_t id = 0;
    Entity caster = kNoEntity;
    float age = 0.0f;
    std::vector<Point> way;
};

// Chain lightning of the last two seconds (Spells.h ChainSeen): the hand, then whomever it ran through, in turn.
struct ChainView {
    struct Point {
        Entity thing = kNoEntity;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float damage = 0.0f;
    };
    uint32_t id = 0;
    Entity caster = kNoEntity;
    float age = 0.0f;
    std::vector<Point> points;
};

// A psychic scream on its way, and for a second and a half after it is through (Dread.h).
struct ScreamView {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    DefId ability;
    float x = 0.0f, y = 0.0f, z = 0.0f;     // the head it came from
    float dx = 1.0f, dy = 0.0f, dz = 0.0f;  // the way it goes, 1 long
    float reach = 0.0f;  // metres
    float angle = 0.0f;  // degrees to each side
    float speed = 0.0f;  // metres a second its front runs
    float age = 0.0f;    // real seconds at 1x
};

// Something shut in ice (Frost.h).
struct FrozenView {
    Entity thing = kNoEntity;
    float left = 0.0f, most = 0.0f;  // real seconds at 1x
    float wx = 1.0f, wy = 0.0f, wz = 0.0f;  // the wind that did it
    uint32_t seed = 0;
};

// What a person can do with a key (docs/design/abilities.md), for the bar.
struct AbilityView {
    struct One {
        DefId def;
        std::string name;
        std::string label;
        std::string description;
        int slot = 0;
        float mana = 0.0f;
        float range = 0.0f;
        float cooldownLeft = 0.0f;  // real seconds at 1x
        float cooldownFrom = 0.0f;
        bool ready = false;         // no wait and enough mana
        float focus = 0.0f;
        bool martial = false;       // a martial art: it costs focus
        int charges = 1;            // uses left before it has to wait
        int chargesMost = 1;
    };
    Entity pawn = kNoEntity;
    float mana = 0.0f;
    float manaMost = 100.0f;
    float focus = 0.0f;
    float focusMost = 100.0f;
    std::vector<One> known;
    std::vector<std::string> granted;  // the developer's ticks: "ability:X", "talent:X", "power:X"
};

// Somebody at a martial art (Martial.h).
struct MartialView {
    Entity pawn = kNoEntity;
    DefId ability;
    uint8_t kind = 0;     // AbilityKind
    uint8_t phase = 0;    // MartialPhase
    float phaseT = 0.0f;  // 0 to 1 through it
    float dx = 1.0f, dy = 0.0f;
    float angle = 0.0f;   // radians a whirl has turned so far
    float turnsPerSecond = 0.0f;
    float pace = 0.0f;    // of their walk, while they whirl; 0: the move carries them
    float fast = 0.0f;    // 0 to 1: how much of it is a blur
    bool stopped = false;
    int at = 0;           // which of `targets`; Flurry: the next blow
    std::vector<Entity> targets;
    float kick = 0.0f;    // Flurry: how high over their ground the last kick goes, metres,
    float kicks = 0.0f;   // and how far the leg is on its way there, 0 to 1 (cast::Rig::kick)
    // Guard: the wall, a part of a ball. `left` of what it takes, 0 to 1.
    float radius = 0.0f, middle = 0.0f;  // `middle`: over the ground they stand on
    float arc = 0.0f;     // degrees to each side
    float left = 0.0f;
};

struct TalentView {
    Entity pawn = kNoEntity;
    int64_t xp = 0;
    int64_t xpForNextPoint = 0;  // total XP at which the next point comes (0 at the top)
    int pointsFree = 0;
    int level = 1;               // the character's level: 1 at the start, one more for every point earned
    int maxLevel = 1;
    int64_t xpForThisLevel = 0;  // total XP at which this level began
    std::vector<TalentRankView> ranks;  // in Talents def order
    std::vector<DefId> storyLocked;     // talents that wait for a chapter of the story
    std::vector<TalentMoveView> moves;  // the moves she has learned, in Talents def order
    float barrier = 0.0f;               // damage the barrier still swallows, and what it held at first
    float barrierFull = 0.0f;
    bool killStreak = false;            // the moment after a kill in which some talents count
    bool shut = false;                  // no point can be spent before the story opens the talents (TalentRules unlockedBy)
    int traitPoints = 0;                // one a level, only counted so far
    float hpFactor = 1.0f;              // times her base hit points at this level
    float chargedJump = 1.0f;           // how many times its usual height a fully charged jump goes (1: no charging)
    bool darkVision = false;            // sees better in the dark, and the night vision key works
};

// An attuned pawn (docs/design/resonance.md). One entry per attuned pawn, in id order.
struct AttunedView {
    Entity pawn = kNoEntity;
    int level = 0;
    float strain = 0.0f;       // RimWorld's neural heat
    float strainLimit = 0.0f;
    float focus = 0.0f;        // RimWorld's psyfocus, 0 to 1
    std::vector<DefId> powers;  // the Powers defs it knows
};

// The colony's machines and who commands them (docs/design/binders.md).
struct MachineView {
    Entity machine = kNoEntity;
    float energy = 0.0f;      // 0 to 1
    uint8_t order = 0;        // MechOrder: 0 guard, 1 follow, 2 recharge
    bool own = false;         // its own order, not the one given to all of them
    bool charging = false;
    bool dormant = false;     // out of energy, shut down
    bool controlled = true;   // false: past the bandwidth limit, takes no orders
    bool damaged = false;
    int bandwidth = 1;
};
struct BinderView {
    int bandwidth = 0;
    int used = 0;
    std::vector<Entity> binders;        // people with a binder link, by id
    std::vector<MachineView> machines;  // by id
};
// Something of the Remnant's on its way down out of the sky (docs/design/mech-clusters.md). It strikes the ground at (x, y, z), the
// middle of where it will stand, on step `landsAt`; Unreal draws the fall from `startsAt` on.
struct SkyFallView {
    uint32_t id = 0;
    uint32_t cluster = 0;  // 0: a raid's
    DefId def;
    DefId stuff;
    bool machine = false;
    bool rides = false;    // comes down on the piece before it, with no fire or crater of its own
    Rot4 rot = Rot4::North;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    int64_t startsAt = 0;
    int64_t landsAt = 0;
};

struct ClusterView {
    uint32_t id = 0;
    uint8_t phase = 0;  // ClusterPhase
    float x = 0.0f;
    float y = 0.0f;
    int radius = 0;
};

// A place to explore the player knows of (docs/design/explore-sites.md): one of theirs has been near it.
struct SiteView {
    std::string key;    // the quest's that asked for it, or empty
    std::string kind;   // SiteKinds
    std::string label;
    CellRect rect;
    CellPos entrance;   // the cell outside the way in
    bool entered = false;
    bool cleared = false;
    bool claimed = false;           // the colony's own
    bool canClaim = false;
    int clues = 0;                  // how many records lie there
    std::vector<std::string> read;  // what those read so far say, in the order of the way in
};

// A nest of a people that lives on the map (docs/design/harpies.md "Nests").
struct NestView {
    uint32_t id = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;       // metres above sea
    float radius = 3.0f;
    int home = 0;         // how many are in it, out of sight
    std::vector<Entity> captives;
};

// A builder at a hanging wire: carrying its free end, or on the pole or ladder at an end of it.
struct WireHandView {
    Entity pawn = kNoEntity;
    WirePose pose;
};

// A feast, wedding or holiday being made ready, held or cleared away (docs/design/gatherings.md): what Unreal puts round it.
struct GatherPoleView {
    CellPos cell;
    bool up = false;
    int32_t next = -1;  // the pole its bunting runs to, an index here; -1 none
};
struct GatherPlateView {
    CellPos cell;  // of a table
    DefId def;
    int32_t nth = 0;  // the how manieth on this cell
};
struct GatheringView {
    uint32_t id = 0;  // 0: none
    DefId def;        // Gatherings def
    uint8_t state = 0;  // GatherState
    uint8_t act = 0;    // GatherAct, while `underway`
    bool underway = false;
    bool evening = false;  // the lanterns are lit
    CellPos floor;
    std::vector<GatherPoleView> poles;
    std::vector<GatherPlateView> plates;
};

struct Snapshot {
    BinderView binders;
    GatheringView gathering;
    std::vector<NestView> nests;
    int64_t gameSeconds = 0;  // Sim::time().seconds when it was written: the calendar (the clock, the sun)
    // Sim::time().ran(): one per step, real time. Use it, not gameSeconds, to tell whether a step has
    // run (with a day longer than 48 minutes the calendar stands still on some steps).
    int64_t steps = 0;
    // Time stands still for everybody but the caster (abilities.md "Time stop"). `held`: the steps it has stood still in all, so
    // steps - held is the world's own clock (what a frozen thing's started, until and so on are told in).
    int64_t held = 0;
    struct TimeStop {
        bool on = false;
        Entity caster = kNoEntity;  // none: on another map
        int age = 0;                // steps
        int life = 0;
        float x = 0.0f, y = 0.0f, z = 0.0f;  // where it went out from
        int level = 0;
        std::vector<Entity> loosed;  // what the caster holds up or has thrown, and hasn't struck anything yet
    } timeStop;
    int dayMinutes = 48;  // real minutes a game day lasts at 1x (docs/design/day-length.md)
    bool souls = false;   // Elden Ring style melee is on (SoulsRules enabled): Unreal shows the stamina bar
    int mapWidth = 0;
    int mapHeight = 0;
    std::vector<ThingView> things;  // sorted by id
    std::vector<WireView> wires;        // hanging power wires, by id (docs/design/power-wires.md)
    std::vector<WireHandView> wireHands;  // the builders at them
    std::vector<SkyFallView> skyFalls;  // coming down now, by landing
    std::vector<ClusterView> clusters;
    std::vector<SiteView> sites;    // places to explore found on this map
    std::vector<PathPointView> waypoints;  // the pawns' routes, see ThingView
    std::vector<HoleView> holes;           // the hits showing in buildings, see ThingView
    std::vector<BillView> bills;           // the work buildings' bills, see ThingView
    std::vector<ZoneView> zones;           // by id
    std::vector<CellPos> zoneCells;        // the zones' cells, see ZoneView
    std::vector<AnimalZoneView> animalZones;  // animal zones and pens (N3)
    std::vector<CellPos> animalZoneCells;     // their cells, see AnimalZoneView
    std::vector<AreaView> areas;                // allowed areas, by id
    std::vector<CellPos> areaCells;             // their cells, see AreaView
    std::vector<GrowingZoneView> growingZones;  // growing zones (C13)
    std::vector<CellPos> growingZoneCells;      // their cells, see GrowingZoneView
    std::vector<DesignationView> designations;  // every mark, in cell order
    std::vector<RoomView> rooms;           // enclosed rooms, by id
    float outdoorTemperature = 0.0f;       // degrees Celsius
    // The cells with a thin (built) roof, in cell order; `roofChanges` goes up when the set
    // changes, so Unreal rebuilds the roof only then. The mountain's thick roof is the rock itself
    // (`Map::roof` says which).
    std::vector<CellPos> roofCells;
    uint64_t roofChanges = 0;
    // The roof areas (docs/design/roofs.md "Roof areas"): cells marked for a roof and cells marked to stay open, by
    // level then cell; rewritten when `roofAreaChanges` moves.
    std::vector<CellPos> roofAreaBuild;
    std::vector<CellPos> roofAreaRemove;
    uint64_t roofAreaChanges = ~0ULL;
    // How many roofs and floors have fallen (M3): when it goes up, redraw the mountain's roof and the upper floors
    // (`Map::roof`, `Map::upperFloorCells`).
    uint64_t roofCollapses = 0;
    std::vector<ProjectileView> projectiles;  // sorted by id
    std::vector<BurrowView> burrows;          // burrowers under the ground (off the map), sorted by id
    std::vector<PawnLooksView> looks;      // see ThingView::looks
    std::vector<MotionView> motions;       // see ThingView::motion
    std::vector<WoundView> wounds;         // see ThingView::firstWound
    std::vector<PowerNetView> powerNets;   // by id - 1, see ThingView::powerNet
    std::vector<ResearchView> research;    // every project, in def order
    std::vector<TalentView> talents;       // see TalentView
    std::vector<AbilityView> abilities;    // everyone with an ability or a developer's tick
    std::vector<SpellCastView> spellCasts;
    std::vector<SpellBallView> spellBalls;
    std::vector<DarkZoneView> darkZones;
    std::vector<RiftView> rifts;
    std::vector<ChainView> chains;
    std::vector<ScreamView> screams;
    std::vector<BlinkView> blinks;  // of the last second and a half
    std::vector<ColdBlastView> coldBlasts;
    std::vector<CycloneStorm> cyclones;    // twisters and cyclones (cyclone.md): all of each, for cyclone::windAt
    // The volcano (volcano.md): how it stands, where in this map's metres (it may lie off the map), cracks and bombs in the air. The
    // lava itself is read off Sim::volcano().field().
    VolcanoShape volcanoShape;
    VolcanoState volcano;
    std::vector<LavaVent> lavaVents;
    std::vector<LavaBomb> lavaBombs;
    std::vector<PortalPair> portals;       // dimensional doors (PortalWay.h)...
    std::vector<PortalPass> portalPasses;  // ...and who went through in the last two seconds
    std::vector<GravityWell> wells;        // singularities (abilities.md): all of each, for gravity::pullAt
    std::vector<MartialView> martial;      // dashes, leaps, whirls, steel wind strikes (martial-arts.md)
    std::vector<SurgeView> surges;         // shockwaves, blast waves, dragon's breath (abilities.md, SurgeFront.h)
    std::vector<MeteorFall> meteors;       // rocks on their way down, and just burst (abilities.md): all of each, for meteor::at
    bool spareFriends = true;              // the player's spells and moves leave alone (Spares.h): whoever is no enemy,
    bool spareBuilt = false;               // and buildings and what lies about
    std::vector<FrozenView> frozen;        // by thing
    std::vector<NovaRing> novas;           // frost novas running out (FrostNova.h): all of each
    std::vector<FrozenFeet> frozenFeet;    // and whose feet are in the ice, by thing
    std::vector<Blizzard> blizzards;       // storms that blow and ground that still thaws (Blizzard.h): all of each
    std::vector<Wave> waves;               // crushing waves (Waves.h): all of each, their water too
    std::vector<Chilled> chilled;          // who is slowed by them and white with rime, by thing
    std::vector<Rooted> rooted;            // bound by roots (Roots.h): all of each, by thing
    std::vector<FlungView> flung;          // loose things in the air
    std::vector<MindGripView> grips;       // held by a mind
    bool freeMana = false;                  // developer: abilities cost nothing...
    bool noAbilityWait = false;            // ...and need no waiting
    bool foesCast = false;                 // enemies with hands cast spells too
    bool everyoneGuards = false;
    // Floors and filth, in cell order. Rewritten only when `floorChanges` / `filthChanges` goes up.
    std::vector<FloorView> floors;
    uint64_t floorChanges = ~0ULL;
    std::vector<FilthView> filth;
    uint64_t filthChanges = ~0ULL;
    // Fire (docs/design/fire.md): the burning cells, the burnt ground and the home area, in cell order. Each is rewritten only
    // when its counter goes up (the fires' counter goes up every pass while any burn, as their sizes change).
    std::vector<FireView> fires;
    uint64_t fireChanges = ~0ULL;
    std::vector<CellPos> burnt;
    uint64_t burntChanges = ~0ULL;
    // Gas (docs/design/gas.md): every ground cell with smoke or tox gas, in cell order, rewritten when `gasChanges` moves.
    std::vector<GasView> gas;
    uint64_t gasChanges = ~0ULL;
    // Deep resources found by scanners, in cell order; rewritten when `deepChanges` moves (drills take units out).
    std::vector<DeepCellView> deepResources;
    uint64_t deepChanges = ~0ULL;
    std::vector<CellPos> homeArea;
    uint64_t homeChanges = ~0ULL;
    // The landing zone (docs/design/landing.md), in row order; rewritten when `landingZoneChanges` moves.
    std::vector<CellPos> landingZone;
    uint64_t landingZoneChanges = ~0ULL;
    std::vector<ShuttleView> shuttles;
    std::vector<AirdropView> airdrops;
    std::vector<OilLeak> oilLeaks;        // broken pipes and open ends that pour now
    std::vector<TarPatch> tar;            // the oil field's pools (docs/design/oil.md)
    WatersView waters;
    std::vector<AircraftView> aircraft;  // flying machines, by id (docs/design/aircraft.md)
    std::vector<SeveredPieceView> severedPieces;  // by id
    // The colony alarm (docs/design/raids.md): on, and whether the player sounded it (only the
    // player stops that one); the raid squads on the map.
    bool alarm = false;
    bool alarmManual = false;
    std::vector<SquadView> squads;
    // The RTS command layer (docs/design/squads.md): on or off, its squads by id, and control groups 1 to 9 (index 0
    // unused), each the pawns bound to that number key.
    bool partyCalled = false;  // the party comes to the player at home too
    bool rtsOn = false;
    std::vector<CommandSquadView> commandSquads;  // not those of another side's commander
    std::vector<ArmyView> armies;
    std::vector<std::vector<Entity>> controlGroups;
    std::vector<TownChildView> children;   // the city's children out of doors: no pawns, only drawn (docs/design/town-children.md)
    ArenaView arena;                       // the city's bout on now (docs/design/arena.md); `open` false without one
    std::vector<VisitView> visits;         // visitors and traders here now (docs/design/trade.md)
    std::vector<ConvoyView> convoys;       // goods wagons and goods trains here now (docs/design/convoys.md)
    std::vector<GoodwillView> goodwill;    // every faction's goodwill with the colony
    std::vector<QuestView> quests;         // offered, active and recently finished quests, by id
    std::vector<StoryPlaceView> storyPlaces;
    std::vector<KnownPlaceView> knownPlaces;  // every map's, on the colony's snapshot
    std::vector<StoryLogView> storyLogs;   // in the order they were found
    std::vector<QuestItemView> questItems; // in the order they were got
    PersonaView persona;
    std::vector<ApparelView> apparel;      // worn apparel, see ThingView
    std::vector<ClothMark> clothMarks;     // see ApparelView
    std::vector<InventoryItemView> inventory;  // pawns' bags, see ThingView
    std::vector<DefId> fittedParts;        // upgrade parts fitted to guns, see ThingView
    std::vector<OutfitView> outfits;       // the outfit policies, by id
    WeatherView weather;
    std::vector<AttunedView> attuned;      // see AttunedView
    ShipView ship;
    StarshipView starship;
    NarratorView narrator;
    std::vector<CaravanView> caravans;  // by id
    std::vector<OtherMapView> otherMaps;  // in the order they were made
    std::vector<PodGroupView> podGroups;    // by id
    std::vector<PodFlightView> podFlights;  // by id
    TravelView travel;

    // The thing with this id, or null if it is not on the map. Binary search.
    COLONY_API const ThingView* find(Entity id) const;
};

}  // namespace colony
