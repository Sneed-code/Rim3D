#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Random.h"
#include "ColonySim/ShieldBelt.h"
#include "ColonySim/WeaponSlot.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace colony {

enum class SwingMove : uint8_t;  // Commands.h

class ApparelStats;
class BodyMotionSystem;
class HealthSystem;
class InspirationSystem;
class TalentSystem;
class TraitBook;
class Map;
class Mineables;
class Plants;
class StateHasher;
class Things;
class Weather;

// Guns, bullets and hitboxes. See docs/design/combat.md.
//
// Every shot is a real projectile: it leaves the muzzle with spread, flies with speed and drop,
// and stops at the first thing it touches: the ground, rock, a building, or a pawn's hitbox. A hit
// on a pawn goes through its armor to the body part that was hit. There is no hit-chance roll.
//
// Unreal does not include this header: it reads projectiles, stances and weapons from the
// snapshot, ShotFired and ProjectileHit events from the event list, and sends ShootCommand,
// EquipCommand and SetStanceCommand.

// How a pawn holds its body and which way it faces (a unit vector on the ground; +x is east).
// Every pawn has one. Downed pawns are treated as prone whatever `stance` says.
struct Posture {
    Stance stance = Stance::Standing;
    float facingX = 1.0f;
    float facingY = 0.0f;
};

// What a pawn carries and wears: things that are off the map (no Position), each with an
// EquippedBy naming the pawn.
struct Gear {
    Entity weapon = kNoEntity;    // in the hands
    std::vector<Entity> apparel;  // in the order put on
    // Weapons carried on the body but not in the hands (P1): at most one per slot, counting the one in
    // the hands, so at most two here. They add to the load the pawn carries.
    std::vector<Entity> stowed;
    // The pawn's bag (docs/design/inventory.md): items off the map it carries, owned by it (EquippedBy).
    std::vector<Entity> inventory;
    // Dual wielding (sneed 2026-12-08, "enable dual wielding - you can use two weapons"): a one-handed melee weapon in the
    // bag or stowed, held in the left hand while one is in the right (CombatSystem::offhand checks it still is). A shield
    // on the arm is slung while it is.
    Entity offhand = kNoEntity;
};

// On a pawn switching weapons (P1): the weapon in `to` (a stowed one) comes to the hands when the steps run out,
// and the one in the hands goes to the belt. Until then it can't shoot, reload or swing. Added by the first
// switch and kept.
struct WeaponSwitch {
    Entity to = kNoEntity;
    int stepsLeft = 0;  // 0: not switching
};

// On a pawn that needs its hands for something no weapon is part of: casting (docs/design/abilities.md "Free hands"). The
// weapon in its hands goes to where it is carried, and once nobody asks for the hands any more the same one is drawn again.
// Whoever needs them asks every step (needHands); until the weapon is back it can't shoot, reload, swing or switch.
struct HandsFree {
    Entity weapon = kNoEntity;  // what comes back into the hands, none if they were empty
    int putLeft = 0;            // steps until it is away
    int putFrom = 0;
    int keep = 0;               // steps this still holds without being asked again
};

struct EquippedBy {
    Entity pawn = kNoEntity;
};

// On an owner-locked weapon (RimWorld's biocoding, docs/design/biocode.md): the only pawn that can hold it. A weapon
// whose def says `biocoded` locks to the first pawn that takes it in hand, for good. When the owner is gone altogether
// (no body left), `owner` is kNoEntity or a stale entity and nobody can use it again.
struct Biocode {
    Entity owner = kNoEntity;
};

// A pawn's trigger: a shot it was ordered to fire, then the gun's cooldown. Added the first time
// a pawn shoots and kept.
enum class ShotPhase : uint8_t {
    Ready,    // nothing to do
    Aiming,   // the gun's warm-up before the first shot of a burst
    Firing,   // between the shots of a burst
    Cooling,  // the gun's cooldown after a burst
    Reloading,  // the cooldown, then a new magazine (F5); the gun is full when it ends
};

// The player's crosshair on a drawn body (docs/design/aiming.md "Shots go where the crosshair is"): Unreal traces the
// camera's ray against the body as it is drawn now (animated, at its own height) and says which pawn and body part it
// is on, and where on that pawn: metres east (dx) and north (dy) of its position and up from the ground under it (map
// axes, not the pawn's facing: the drawn body turns on its own and its yaw need not be the sim's facing). The shot is
// aimed there, and a bullet that passes within `kDrawnAimRadius` of that spot (as the pawn stands when the bullet gets
// there) hits that part, on the spot, whatever the pawn's stock hitboxes say. A bullet that misses the spot still meets
// the hitboxes.
struct DrawnAim {
    Entity pawn = kNoEntity;  // none: an ordinary shot
    int part = -1;            // body part index (outside part, as a hitbox names it)
    float dx = 0.0f;
    float dy = 0.0f;
    float up = 0.0f;
};
inline constexpr float kDrawnAimRadius = 0.07f;  // metres, ours: about a limb's thickness

struct Shooter {
    ShotPhase phase = ShotPhase::Ready;
    int stepsLeft = 0;  // of the phase
    int shotsLeft = 0;  // in the burst, counting the next
    Entity target = kNoEntity;  // aim at this pawn's aim point at each shot, if it still stands
    float aimX = 0.0f;          // otherwise (or if it is gone) at this point, metres
    float aimY = 0.0f;
    float aimZ = 0.0f;
    bool player = false;  // the player's own trigger: no aiming time, the gun's own spread only
    float recoil = 0.0f;  // extra spread from the shots just fired, as a slope; wears off
    // sneed's cooldown bursts (CombatRules cooldownBursts, docs/design/aiming.md): the gun's store of shots. The first
    // shot from a full store starts `refill`; when it runs out the store is full again, however many were fired.
    // A gun with a magazine uses `refill` too: a fighter's volleys start at least the gun's cooldown apart.
    int stored = -1;              // shots left in the store; -1: full
    int refill = 0;               // steps until the store is full again; 0: full, not counting
    int refillFrom = 0;           // the steps `refill` started at
    Entity storeGun = kNoEntity;  // the weapon the store (or the reload) is for; another one in the hands starts full
    // The reload under way (phase Reloading, docs/design/reloading.md): the steps it takes in all, and the rounds the
    // gun had when it began (0: it had run dry). `stepsLeft` counts it down.
    int reloadFrom = 0;
    int reloadHad = 0;
    DrawnAim drawn;               // the player's shot: the part of a drawn body under the crosshair
    // A charged shot (a gun's `charge` block, the charge lance: sneed 2026-11-23): the damage factor of the player's
    // next shot, from the seconds the trigger was held (ShootCommand::charge). Back to 1 once fired. Not saved.
    float chargeFactor = 1.0f;
    // A bow's draw (its `charge.drawFullSeconds`, sneed 2026-12-03): the share of the full launch speed the player's next
    // arrow leaves at (a half drawn bow throws it at half the speed, a quarter of the energy). Back to 1 once fired.
    float speedFactor = 1.0f;
    // A thrown weapon (its def's `throw` block, the pila: sneed 2026-12-04): 0 nothing, 1 winding up (the throw clip
    // plays, the shot goes at its hitSeconds), 2 thrown (the follow-through), 3 drawing the next one off the back. No
    // new throw until it is back at 0.
    uint8_t throwStage = 0;
};

// On a gun item once it has been fired: the rounds left in its magazine (F5). A gun without one
// is full. It stays with the gun when the gun is dropped and picked up again.
struct Magazine {
    int rounds = 0;
};

// On a launcher (a gun with an `ammo` block) once it has been fired: the rounds left with it, the loaded ones
// included. Without one it is full, as it was made. It stays with the weapon whoever holds it (docs/design/launcher-ammo.md).
struct WeaponAmmo {
    int left = 0;
};

// On a gun item with upgrade parts fitted (P4, docs/design/repair.md): the factors the parts together put on the
// def's numbers. The gun's range (for the fighter AI), accuracy at every distance, magazine size (at least one
// round more if it grows), reload time, cooldown after a burst, warm-up (aiming time) and recoil (the spread
// the shots add and the player's gun kick). Not saved: made again from the fitted parts on load.
struct WeaponMods {
    float range = 1.0f;
    float accuracy = 1.0f;
    float magazine = 1.0f;
    float reload = 1.0f;
    float cooldown = 1.0f;
    float warmup = 1.0f;
    float recoil = 1.0f;
};

// The player's gun kick (P2, docs/design/shooter-feel.md): the shots just fired lift the aim by
// the weapon's list of kicks, shot by shot; it wears off by itself. Added to a pawn the first time
// its player trigger fires a gun that has a kick list, and kept. Degrees: `up` raises the aim,
// `side` turns it to the right (left when negative). Only player shots follow it; fighters get
// their spread from skill.
struct RecoilKick {
    float up = 0.0f;
    float side = 0.0f;
    int shots = 0;      // shots in the current spray: the next one reads this place in the kick list
    int sinceShot = 0;  // steps since the last shot; the kick holds, then wears off, and the spray restarts
};

// A dodge roll (P2): start-up, a roll in which bullets pass through the pawn for a short window,
// recovery, then a wait before the next. Added by the first DodgeRollCommand and kept.
enum class RollPhase : uint8_t {
    Idle,
    StartUp,   // crouching into it: not moving yet, can be hit
    Rolling,   // moving; hit-proof for the first part of it
    Recovery,  // getting up: not moving, can be hit
};

struct DodgeRoll {
    RollPhase phase = RollPhase::Idle;
    int stepsLeft = 0;   // of the phase
    int rolled = 0;      // steps rolled so far, while Rolling
    float dirX = 1.0f;   // unit vector on the ground
    float dirY = 0.0f;
    int cooldown = 0;    // Idle: steps before the next roll may start
    bool proof = false;  // bullets passed through the pawn in the step just run
};

// On a pawn thrown to the ground by a blast (F9): prone and unable to act or walk until the steps run
// out, then it gets back to the stance it had.
struct KnockedDown {
    int stepsLeft = 0;
    Stance before = Stance::Standing;
    // Down until stepsLeft and the fall's clip are over, then getting up (MotionRules getUpClip) for stepsLeft more
    // steps, still unable to act: up on its feet, never snapped up (sneed 2026-11-27).
    bool gettingUp = false;
    // Which way the fall threw it (BodyMotionSystem::knockdownSide), -1 unknown: the get-up starts lying that way.
    int side = -1;
};

// On a downed pawn a blast punted along the ground (sneed 2026-12-09: "if an explosive hits someone who's crawling ...
// punt them physics and all, if they can keep crawling etc they recover slowly fluidly ... and then resume crawling"):
// no knock-down clip (it stood the body up), the body slides as a corpse would and lies still this many steps while
// Unreal's ragdoll lands and eases back into the crawl. Ours: 2.5 s.
struct BlastPunted {
    int stepsLeft = 0;
};
inline constexpr int kBlastPuntRestSteps = 75;

// On a pawn staggered by a bullet whose stopping power is at least its body size (RimWorld's rule,
// AN1, docs/design/combat.md "Stagger"): it walks at CombatRules `stagger.moveSpeedFactor` until the
// steps run out. It can still shoot, swing and work.
struct Staggered {
    int stepsLeft = 0;
};

// sneed's poise (part C, docs/design/body-health.md), on a pawn with body zones that was hit lately. A blow whose
// force (damage before armour times its type's force factor) is over the pawn's poise (50) knocks it down, and then
// no blow can for `immuneLeft` steps (30 s). A hit staggers it only if it took over 10% of that zone's hit points, and
// at most once per `staggerWait` steps (5 s). The component goes when both run out.
struct Poise {
    int immuneLeft = 0;
    int staggerWait = 0;
};

// On a stunned pawn (resonance's Stun, X2, docs/design/resonance.md): it can't walk, shoot, throw,
// swing, block, cast or work until the steps run out; its stance stays as it was. ResonanceSystem
// counts it down.
struct Stunned {
    int stepsLeft = 0;
};

// An explosion (CombatSystem::explode): a blast of `damage` that falls off to `edgeFactor` of it at
// `radius`, is stopped by walls and cover, and reaches pawns as 2 to 4 fragments each.
// A shot that met a flying machine (setAirTargets): where, which way it flew, and whether it bursts there.
struct AirHit {
    uint32_t id = 0;
    float amount = 0.0f;
    Entity by = kNoEntity;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;
    bool blast = false;
};

struct Explosion {
    float x = 0.0f;  // metres; z above sea level
    float y = 0.0f;
    float z = 0.0f;
    int level = 0;
    float radius = 0.0f;
    float damage = 0.0f;
    DefId damageType;           // a DamageTypes def, normally Bomb
    float penetration = 0.0f;   // armor penetration of each fragment
    Entity source = kNoEntity;      // the grenade entity, for the event
    Entity instigator = kNoEntity;  // who threw or planted it
    uint64_t seed = 0;          // where its random choices come from
    DefId sourceDef;            // the projectile, grenade or shell def that burst (for its sound), invalid if none
    bool ability = false;       // a spell's or a move's: it leaves alone what its caster's spells do (Spares.h)
};

struct ExplosionResult {
    int pawnsHurt = 0;
    int pawnsKnocked = 0;
    int pawnsPunted = 0;  // downed pawns slid along the ground (BlastPunted)
    int limbsTorn = 0;  // arms and legs a blast tore off the living (Health blastTear)
    int buildingsHit = 0;
    int buildingsDestroyed = 0;
    int plantsDestroyed = 0;
};

// A bullet in flight. Not a Thing: it has no def of kind Things and is not in the snapshot's
// things, but in Snapshot::projectiles. Destroyed when it hits something or flies out.
struct Projectile {
    DefId def;              // Projectiles def
    DefId weapon;           // the gun that fired it (Things def)
    Entity launcher = kNoEntity;  // never hit by its own shots
    float x = 0.0f;         // metres; z is height above sea level, like the ground's
    float y = 0.0f;
    float z = 0.0f;
    float vx = 0.0f;        // metres per step
    float vy = 0.0f;
    float vz = 0.0f;
    int level = 0;
    int age = 0;            // steps in flight
    CellPos startCell;      // the shooter's cell: buildings there never stop the shot (a doorway)
    uint64_t seed = 0;      // where the hit's choices (part, armor) come from
    float damageFactor = 1.0f;  // the gun's quality: times the bullet's damage and armor penetration
    DrawnAim drawn;             // a player's shot at a drawn body part (DrawnAim)
    // One pellet of a buckshot load (Projectiles `projectile.pellets`): its share of the bullet's damage (armour
    // penetration is the bullet's own for each pellet). 1 for an ordinary shot.
    float damageScale = 1.0f;
    // A bouncing shell (Projectiles `bounce`): steps since its first bounce, -1 while it has not touched anything.
    int sinceBounce = -1;
};

// A grenade's or shell's bounce (a Projectiles def's `bounce` block, ours): it bursts at once on a pawn; on the
// ground, a wall or a tree it bounces (`restitution` of the speed into the surface is kept, `friction` of the speed along
// it is lost) and bursts `bounceFuse` steps after the first bounce, or `flightFuse` steps after the throw, whichever
// comes first. Steps: 30 to the real second at 1x.
struct BounceRules {
    float restitution = 0.0f;  // 0: no bounce (a molotov bursts where it lands)
    float friction = 0.0f;
    int flightFuse = 0;
    int bounceFuse = 0;
    bool bounces() const { return restitution > 0.0f; }
};

// What one step of a bouncing flight did (CombatSystem::flyBouncing).
enum class BounceResult : uint8_t {
    Flew,     // moved on, touching nothing
    Bounced,  // touched ground, a wall or a tree and bounced (or rolled); `impactSpeed` says how hard
    Pawn,     // met a pawn: the caller bursts it there (`hit`)
    Gone,     // flew off the map: the caller bursts it where it was
};

// A hitbox in the world, for the debug view (CombatSystem::hitboxesOf).
struct HitboxView {
    int part = -1;     // body part index
    bool box = false;  // a box (axis aligned with the pawn's facing) or a capsule
    // Capsule: the two end points and the radius. Box: the centre in a, the half sizes along the
    // pawn's forward, left and up in b, radius 0. World metres, z above sea level.
    float ax = 0.0f, ay = 0.0f, az = 0.0f;
    float bx = 0.0f, by = 0.0f, bz = 0.0f;
    float radius = 0.0f;
    float forwardX = 1.0f, forwardY = 0.0f;  // the pawn's facing
};

// What a shot found along a stretch of its flight (CombatSystem::trace).
struct TraceHit {
    ProjectileHitKind kind = ProjectileHitKind::None;
    float t = 1.0f;  // 0 to 1 along the stretch
    float x = 0.0f, y = 0.0f, z = 0.0f;
    Entity thing = kNoEntity;  // the pawn or building hit
    int part = -1;             // the body part whose hitbox was hit (outside part)
    CellPos cell{};            // kind Plant: the tree's cell
    // The first window wall with whole glass the stretch went through on its way (docs/design/windows.md), and
    // where it met the glass. The glass doesn't stop anything; a bullet or grenade that gets that far breaks it.
    Entity glass = kNoEntity;
    float glassT = 1.0f;
    float glassX = 0.0f, glassY = 0.0f, glassZ = 0.0f;
};

// What a hit on a pawn came to (CombatSystem::hitPawn): the part it lands on, and the damage left
// after armor (none if the armor deflected it).
struct PawnHitResult {
    bool deflected = false;
    int part = -1;     // -1: the pawn has no hitboxes, so the caller lets health pick a part
    DefId damageType;  // Blunt if armor turned a sharp hit blunt
    float amount = 0.0f;
    // Worn pieces that stopped or softened the hit and the hit points each loses (C15); the caller
    // passes the result to CombatSystem::wearApparel.
    std::vector<std::pair<Entity, int>> wear;
    // The hit landed on a raised shield (docs/design/shields.md): `shield` took `shieldTook` off it before armour.
    bool shieldBlocked = false;
    Entity shield = kNoEntity;
    float shieldTook = 0.0f;
    bool guarded = false;  // all of it was stopped by a guard held up in front (Martial.h)
};

// Where a hit comes from, for a raised shield (docs/design/shields.md): the shooter's side of a bullet, the
// attacker of a blow, a blast's centre. Hits from nowhere (flames, traps) never land on a shield.
struct HitFrom {
    bool known = false;
    float x = 0.0f;
    float y = 0.0f;
    // A blow by hand (a club, a fist, teeth), which shoves a body; a bullet only moves it as far as its flinch clip does.
    bool blow = false;
    // It moves the body, whoever they are: a shove, a car, a blast. Somebody set on their target (setSteady) shrugs off all else.
    bool moves = false;
};

// What a gun's def says, for fixed guns that fire without a pawn's hands (turrets, F11): range in
// metres, steps of warm-up, of cooldown after a burst and between the shots of a burst, shots in a burst.
struct GunStats {
    float range = 0.0f;
    float minRange = 0.0f;  // the verb's `minRange`: a target closer than this can't be shot (turrets)
    int warmup = 0;
    int cooldown = 0;
    int burst = 1;
    int burstGap = 0;
};

struct CombatModel;
struct ThrowPath;  // Abilities.h

// Something that falls as it flies and bursts, about to leave the hand or the barrel (metres, metres a step).
struct LobFlight {
    DefId projectile;
    Entity owner = kNoEntity;  // it never strikes the one it comes from
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;
    int level = 0;
    CellPos startCell;
    float gravityFactor = 1.0f;
    int most = 600;  // steps in the air, for one that doesn't bounce
};

class COLONY_API CombatSystem {
public:
    CombatSystem(Things& things, Map& map, HealthSystem& health);
    ~CombatSystem();
    CombatSystem(const CombatSystem&) = delete;
    CombatSystem& operator=(const CombatSystem&) = delete;

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setSpares(const Spares* spares) { spares_ = spares; }  // for blasts of abilities (Spares.h)
    // Weather and snow cut a shooter's hit chance under the open sky (docs/design/weather.md).
    void setWeather(const Weather* weather) { weather_ = weather; }
    // The plant layer: traces meet tree trunks, and blows, shots and blasts hurt plants (docs/design/structure-damage.md).
    void setPlants(Plants* plants) { plants_ = plants; }
    // Rock, and what stands in caves and in the insect lair: blasts and shots wear it down (docs/design/insect-lair.md).
    void setRock(Mineables* rock, Map* map) {
        rock_ = rock;
        rockMap_ = map;
    }
    const Plants* plants() const { return plants_; }
    // The protagonist's talents make the spread of its shots smaller (docs/design/talents.md).
    void setTalents(const TalentSystem* talents) { talents_ = talents; }
    float talentFactor(Entity pawn, const char* stat) const;  // 1 for a pawn with no talents
    int badSteps(Entity pawn, int steps) const;  // how long a stun, stagger or knockdown holds it (talent stat `badEffects`)
    float pierce(Entity attacker, float penetration) const;  // with its talent stat `armorPiercing`: that share off what armour is left
    // A shooting frenzy narrows the spread and shortens the cooldown (docs/design/inspirations.md).
    void setInspirations(const InspirationSystem* inspirations) { inspirations_ = inspirations; }
    // Careful shooters aim better and slower, trigger-happy ones the opposite (docs/design/traits.md).
    void setTraits(const TraitBook* traits) { traits_ = traits; }
    // Called before combat destroys a thing (a building shot to pieces), so jobs can let go of it.
    void setBeforeDestroy(std::function<void(Entity)> hook) { beforeDestroy_ = std::move(hook); }
    // Called when a bullet or a melee blow hurt a pawn (`victim`, `attacker`): animals react (N5, docs/design/animal-fights.md).
    void setHurtHook(std::function<void(Entity, Entity)> hook) { hurtHook_ = std::move(hook); }
    // Cooldown bursts: asked before each shot of a fighter's burst at a pawn (`shooter`, `target`), the first too (after
    // its aim); true holds the rest of the burst (a friend stepped into the line). Unset: never.
    void setHoldFire(std::function<bool(Entity, Entity)> hook) { holdFire_ = std::move(hook); }
    // Pawns the movement turns by its own rule (a heavy animal, docs/design/big-animals.md): they don't face the way they move.
    void setOwnTurn(std::function<bool(Entity)> turns) { ownTurn_ = std::move(turns); }
    // A pawn's body size in RimWorld's units (a man is 1) for the stagger rule; unset: 1 for everyone.
    void setBodySize(std::function<float(Entity)> size) { bodySize_ = std::move(size); }
    // How well the pawn performs, 1 normally (an Exhausted pawn 0.75, NeedsSystem::performanceFactor): aim, cooldown,
    // reload and swing times are divided by it, shooting accuracy multiplied.
    void setPerformance(std::function<float(Entity)> performance) { performance_ = std::move(performance); }
    // Times a shooter's aim from its lineage (docs/design/races.md); more is steadier. Unset: 1.
    void setAimFactor(std::function<float(Entity)> aim) { aimFactor_ = std::move(aim); }
    // The magnet gauntlets (docs/design/magnet-gauntlets.md): a shot of a gun with a `magnet` block goes to this hook
    // (Sim's magnet code), which grabs, shocks or flings; what it returns is the shot's projectile (none for a grab or shock).
    using MagnetHook = std::function<Entity(Entity pawn, DefId weapon, float ox, float oy, float oz, int level, CellPos startCell,
                                            float x, float y, float z, bool player)>;
    void setMagnetHook(MagnetHook hook) { magnetHook_ = std::move(hook); }
    // The fling itself: the gun's projectile at `speedScale` of its speed and `damageFactor` of its damage, no spread.
    Entity launchMagnet(Entity pawn, DefId weaponDef, float ox, float oy, float oz, int level, CellPos startCell, float x, float y,
                        float z, float speedScale, float damageFactor, bool player, Rng& rng);
    bool isMagnet(DefId def) const;
    // The gun's projectile speed, metres per step (tuning applied); 0 for no gun.
    float bulletSpeed(DefId weaponDef) const;
    float performance(Entity pawn) const { return performance_ ? std::max(0.05f, performance_(pawn)) : 1.0f; }
    // Times for aiming, cooldown, reloading and swings are multiplied by this: worn armour's weight over performance.
    float attackTimeFactor(Entity pawn) const;
    // Its traits' share of its melee damage (Wimp 0.9); 1 without traits.
    float traitMeleeDamage(Entity pawn) const;
    void noteHurt(Entity victim, Entity attacker) const {
        noteHarm(victim, attacker);
        if (hurtHook_) {
            hurtHook_(victim, attacker);
        }
    }
    // Called whenever someone's bullet, blow or blast hurt a pawn, also a blast's (which does not call the hurt hook): the
    // kill feed credits the last one with a death (Sim::creditKills, docs/design/kill-feed.md). Changes nothing else.
    void setHarmHook(std::function<void(Entity, Entity)> hook) { harmHook_ = std::move(hook); }
    // Called at the end of every explosion that does damage (knock-overs, solids.md).
    // The big city, whose pieces are no things of the game (CityDamage.h).
    struct CityHits {
        std::function<bool(CellPos)> breakable;
        std::function<bool(float ax, float ay, float az, float bx, float by, float bz, float& t)> ray;
        std::function<int(float x, float y, float z, float dx, float dy, float dz, float amount)> hit;
        std::function<void(float x, float y, float z, float radius, float walls, float things, float edge)> blast;
        std::function<int(float x, float y, float radius, float pascals, float dirX, float dirY, float low, float high, int most)> press;
    };
    void setCityHits(CityHits hits) { city_ = std::move(hits); }
    const CityHits& cityHits() const { return city_; }
    void setBlastHook(std::function<void(const Explosion&)> hook) { blastHook_ = std::move(hook); }
    void noteHarm(Entity victim, Entity by) const {
        if (harmHook_ && by != kNoEntity && by != victim) {
            harmHook_(victim, by);
        }
    }

    // Puts a weapon (a gun, or a melee weapon since F8) in the pawn's hands (the one held before is dropped where the pawn stands) or
    // apparel on its body (one piece per layer and body part group: what it replaces is dropped).
    // The item may be on the map (it is picked up) or not. False, changing nothing, if the pawn
    // has no body, is dead, or the item is neither a gun nor apparel, or is someone else's.
    bool equip(Entity pawn, Entity item, std::string* why = nullptr);
    // Who has wings (Sim sets it): nothing that sits on the back goes on them, whoever dresses them (flight.md "Nothing on
    // the back"). `shedFromWings` drops what one wears there who has just grown them.
    void setWinged(std::function<bool(Entity)> winged) { winged_ = std::move(winged); }
    bool winged(Entity pawn) const { return winged_ && winged_(pawn); }
    bool onBack(DefId item) const;
    void shedFromWings(Entity pawn);
    // Whether the pawn may hold the weapon: anyone, unless it is locked to someone else (docs/design/biocode.md).
    bool biocodeAllows(Entity pawn, Entity item) const;
    // Takes one worn piece (or a carried weapon) off and puts it on the ground where the pawn stands.
    // False if the pawn doesn't have it.
    bool unequip(Entity pawn, Entity item);

    // Several weapons (P1, docs/design/weapons.md). The slot a weapon def goes in; false if it is no weapon.
    bool weaponSlot(DefId def, WeaponSlot& out) const;
    // Adds a weapon to what the pawn carries: into the hands if they are empty, else on the body. The
    // weapon already carried in its slot (hands or body) is dropped where the pawn stands. The item may lie on the
    // map. False, changing nothing, if the pawn has no body or is dead, or the item is no weapon or is someone else's.
    bool carryWeapon(Entity pawn, Entity item, std::string* why = nullptr);
    // Starts a switch to the weapon in `slot`: a time that depends on the slot (CombatRules `weaponSwitchSteps`)
    // in which the pawn can't shoot, reload or swing. False, changing nothing, if the pawn carries nothing in
    // that slot, has it in the hands already, is downed, rolling or knocked down, is mid-shot or reloading, or is
    // switching already.
    bool switchWeapon(Entity pawn, WeaponSlot slot, std::string* why = nullptr, float share = 1.0f);  // `share` of the usual time
    bool switching(Entity pawn) const;  // also while its hands are wanted free
    // One rule for everything done with bare hands (casting, telekinesis): the weapon is put away for it and drawn again
    // after. Ask every step it is needed; handsFree says when they are.
    void needHands(Entity pawn, int putSteps = -1);  // putSteps: how long the weapon takes to be away, -1 as when casting
    bool handsFree(Entity pawn) const;
    int switchStepsLeft(Entity pawn) const;
    // The weapon in a slot, in the hands or on the body (kNoEntity if none), and which slot the hands hold.
    Entity weaponIn(Entity pawn, WeaponSlot slot) const;
    bool handsSlot(Entity pawn, WeaponSlot& out) const;
    // The slot a switch is going to (false if the pawn is not switching).
    bool switchTarget(Entity pawn, WeaponSlot& out) const;
    // Wears a worn piece of apparel by `hitPoints` worth of durability (Apparel.h `Durability`); its hit points
    // stay. Only a fragile piece already at 0 durability loses the rest as hit points, and at none it is
    // destroyed (an ApparelDestroyed event). Used when armor takes a hit (C15, docs/design/apparel-durability.md).
    void damageApparel(Entity pawn, Entity item, int hitPoints);
    // What the defs and the item's stuff and quality make of a piece of apparel (Apparel.h).
    const ApparelStats& apparelStats() const { return *apparelStats_; }
    // Takes all of a pawn's gear off and puts it on the ground where it stands (or destroys it if
    // the pawn is off the map). For pawns about to be destroyed.
    void dropGear(Entity pawn);

    // Orders a pawn to shoot: at `target`'s aim point if it is a pawn on the map, else at the
    // point (x, y, z). An aimed shot waits the gun's warm-up and its spread follows the shooter's
    // Shooting skill (RimWorld's hit chance); a player shot fires at once with the gun's own spread.
    // During warm-up a new order changes the aim. False if the pawn can't shoot now (no gun,
    // downed, mid-burst or cooling down).
    // `drawn` (player shots only): the drawn body part under the crosshair; the shot aims at it as the pawn stands.
    // The damage factor a gun's charge of `seconds` gives (its `charge` block: 1 at none, maxDamageFactor at
    // maxSeconds); 1 for a gun without one.
    float chargeFactorFor(DefId weaponDef, float seconds) const;
    // A bow (its `charge.drawFullSeconds`, docs/design/bows.md "The draw's power", sneed 2026-12-03): how far drawn a
    // string held `seconds` is, 0 to 1 (`charge.drawMinPower` at the least; the pawn's attack speed draws faster); 1 for
    // a gun that is no bow. The arrow leaves at this share of its speed and with its square of the energy (damage).
    float drawPowerFor(Entity pawn, DefId weaponDef, float seconds) const;
    // A bow's arrow speed for a draw's power (0 to 1): `charge.drawMinSpeed` of the full speed at no draw, rising evenly
    // to all of it at a full draw (bows.md "The draw's power"). 1 for anything else.
    float drawSpeedFor(DefId weaponDef, float power) const;
    // A bow's nock-and-draw time for this pawn (`charge.drawSeconds` over its attack speed), seconds; 0 for no bow.
    float bowDrawSeconds(Entity pawn, DefId weaponDef) const;
    bool shoot(Entity pawn, Entity target, float x, float y, float z, bool player, std::string* why = nullptr,
               const DrawnAim* drawn = nullptr);
    // The body part index of the pawn's hitbox labelled `label` ("head", "left arm"...); -1 if none. For Unreal's
    // crosshair on a drawn body (DrawnAim).
    int hitboxPart(Entity pawn, const std::string& label) const;
    // How big the pawn is drawn, times the stock hitboxes (PawnLooks height, 0.5 to 1.5 as Unreal draws it; 1 without).
    float hitboxScale(Entity pawn) const;

    bool setStance(Entity pawn, Stance stance);
    // Steps until the pawn can start a new shot (0: ready now), a reload included.
    int shotReadyIn(Entity pawn) const;
    // Cooldown bursts (the player's yellow bar): shots left in the gun's store and its size, and the steps until it is
    // full again and how many that started at (both 0 when full). False if the pawn has no gun or the rule is off.
    bool shotStore(Entity pawn, int& stored, int& size, int& refillLeft, int& refillSteps) const;
    // True with sneed's cooldown bursts on (CombatRules cooldownBursts): a gun's cooldown counts from the first shot.
    bool cooldownBursts() const;

    // Magazines (docs/design/reloading.md). A gun's `magazineSize` rounds, then a reload of `reloadTime` steps (faster
    // with Shooting skill) that starts by itself after the shot that empties it. reload() starts one early, which takes
    // `reloadTactical` steps (or `reloadPerRound` for each missing round of a gun loaded one at a time): false, changing
    // nothing, if the pawn has no gun with a magazine, it is full, or the pawn is downed or mid-shot. Size 0: the gun
    // never reloads (and roundsLeft is 0): turrets, bows, and every gun in the hands of a machine, which feeds it from
    // its own body.
    bool reload(Entity pawn, std::string* why = nullptr);
    // Ends a reload with what is in the gun: rounds loaded one at a time stay, a magazine not yet in is not. False if
    // it isn't reloading or the gun would be empty.
    bool stopReload(Entity pawn);
    // The reload under way: the steps left and in all, whether the gun had run dry, and whether it is loaded one round
    // at a time. False when there is none.
    bool reloadInfo(Entity pawn, int& left, int& total, bool& empty, bool& perRound) const;
    int roundsLeft(Entity pawn) const;
    int magazineSize(Entity pawn) const;
    bool reloading(Entity pawn) const;
    // The rounds a reload of the gun in its hands would end with: its magazine, or what is left of a launcher's ammo.
    int reloadTarget(Entity pawn) const;

    // Launchers' ammo (docs/design/launcher-ammo.md). What a weapon def holds in all (0: its spare magazines never run
    // out) and the item that fills it; what is left with a weapon item (-1: never runs out). A machine feeds any gun
    // from its own body, so for one `outOfAmmo` is never true.
    int ammoHolds(DefId weapon) const;
    DefId ammoOf(DefId weapon) const;
    int ammoLeft(Entity weapon) const;
    bool outOfAmmo(Entity pawn, Entity weapon) const;
    bool outOfAmmo(Entity pawn) const;  // the weapon in its hands
    // The weapons on the pawn (hands, body, bag) that lack rounds `ammo` fills, and how many rounds they lack.
    int ammoMissing(Entity pawn, DefId ammo) const;
    // The kinds of ammo the weapons in its hands and on its body lack.
    std::vector<DefId> ammoWanted(Entity pawn) const;
    // Fills the pawn's launchers from a crate (`item`, a stack of rounds), the one in its hands first. What doesn't fit
    // stays in the crate; an empty crate is gone. False, with the reason, if nothing went in.
    bool loadAmmo(Entity pawn, Entity item, std::string* why = nullptr);
    // The same from a crate in its own bag. False if there is none to use.
    bool loadAmmoFromBag(Entity pawn);
    // Every launcher on the pawn full again (the gun range, god mode).
    void fillAmmo(Entity pawn);
    // Ends an aimed shot still in its warm-up (a fighter that has to dodge). Nothing mid-burst.
    void cancelAim(Entity pawn);

    // Aiming like a player (F5), all by Shooting skill (CombatRules). Steps from seeing a new target
    // to starting to aim at it (the fighter AI waits them) and to noticing a projectile coming.
    int reactionSteps(Entity pawn) const;
    // Where an aimed shot at a moving pawn should go so the bullet meets it: its aim point moved on
    // by its velocity times the bullet's flight time times `lead` (1 a perfect lead, 0 none).
    // False if the target isn't a pawn on the map or the shooter has no gun.
    bool leadPoint(Entity shooter, Entity target, float lead, float& x, float& y, float& z) const;
    float gravity() const;
    // A projectile def's bounce rules (all zero if it has none) and its flight limit in steps.
    BounceRules bounceRules(DefId projectile) const;

    // One step of a bouncing flight for a grenade or shell (docs/design/explosives.md "Bounces"): gravity (times
    // `gravityFactor`), then the first thing in the way. A pawn or the map's edge is returned for the caller to burst
    // at; ground, rock, buildings and trees bounce it: the velocity is reflected about the axes that blocked it (the
    // ground's up, a wall's sides), the speed into the surface times `rules.restitution`, the rest cut by
    // `rules.friction`, and a slow touch on the ground rolls on and stops instead of hopping. Windows break as it
    // goes through. The position and velocity are changed in place; `impactSpeed` is the speed into the surface (metres
    // per step) on a bounce, else 0.
    BounceResult flyBouncing(float& x, float& y, float& z, float& vx, float& vy, float& vz, int level, Entity skipPawn,
                             CellPos startCell, float gravityFactor, const BounceRules& rules, TraceHit& hit,
                             float& impactSpeed);

    // The path of a grenade before it goes (docs/design/abilities.md "Grenades"), one rule for all of them: `lobs` says whether a
    // gun shoots something that falls and bursts (read from its def, so a new launcher is in by itself; rockets, bows and
    // pellets are not); `lobPath` where the shell would go now, aimed at a point, by the same launch and the same steps as
    // the shell itself, on past every bounce to where it bursts; `flyLob` the flight alone, for a grenade from the belt too.
    // Nothing changes: windows on the way stay whole. The player's own lobs have no scatter, so this is where they go.
    bool lobs(DefId weaponDef) const;
    float lobRadius(DefId weaponDef) const;
    bool lobPath(Entity pawn, float x, float y, float z, ThrowPath& out) const;
    void flyLob(LobFlight flight, ThrowPath& out) const;
    // One step of flyBouncing without breaking the windows.
    BounceResult bounceStep(float& x, float& y, float& z, float& vx, float& vy, float& vz, int level, Entity skipPawn,
                            CellPos startCell, float gravityFactor, const BounceRules& rules, TraceHit& hit,
                            float& impactSpeed) const;

    // One step: pawns face where they walk or aim, triggers count down and fire, then every
    // projectile flies one step. Runs after movement, so it sees where pawns are now.
    void step(Rng& rng);

    // The spread of a shot as a slope (sideways metres per metre of flight): the radius of the
    // circle its direction is picked in. An aimed shot at `distance` is as likely to land on a
    // standing man in the open as RimWorld's hit chance (shooter accuracy ^ distance x the gun's
    // accuracy at that distance); a player's shot uses the gun's accuracy at the medium distance.
    // Recoil is not included.
    // `accuracyFactor` multiplies the hit chance (the weather's, for a shooter outdoors).
    float spread(DefId weapon, int shootingSkill, float distance, bool player, float accuracyFactor = 1.0f) const;
    // Skill tiers (CombatRules shootingHitTiers, sneed 2026-12-04): the chance a computer-run person's shot at this skill
    // lands on a standing man, or -1 when tiers are off or it isn't one (a turret, an animal, the player's own aim).
    float skillTierHit(Entity pawn, int shootingSkill) const;
    int shootingSkill(Entity pawn) const;

    // Fires one projectile from the pawn's muzzle toward (x, y, z) with this spread. Returns it,
    // or kNoEntity if the pawn has no gun. The ShotFired event comes with it. `kickUp` and `kickSide`
    // (slopes) turn the shot up and to the right of the aim, the player's gun kick.
    // `player`: the player's own shot (bows.md "Aiming"): an arrow at a point past the bow's range, or out of its reach,
    // flies straight along the line to it and falls on its way, instead of being lobbed high at it.
    Entity fire(Entity pawn, float x, float y, float z, float spreadSlope, Rng& rng, float kickUp = 0.0f,
                float kickSide = 0.0f, bool player = false);

    // Flying machines (Aircraft.h) bullets can hit: `test` finds the nearest along a step's stretch (its share 0 to 1
    // and the machine's id), `hit` gives that machine the damage (a rocket's blast damage too). Unset: none.
    // A shot flying off the map's edge, as it is just past it (one connected world). Unset: it is gone there.
    void setOverEdge(std::function<void(const Projectile&)> over) { overEdge_ = std::move(over); }
    // A shot that came in over the edge from another map; its shooter isn't on this one.
    void receive(Projectile shot);
    // A magnetic field round a pawn (the remnant seraph, docs/design/monsters.md "Seraph"): asked for every bullet about
    // to hit `target`, fired from (fromX, fromY); true turns it aside (no damage, a Field hit). Unset: never.
    void setFieldDeflect(std::function<bool(Entity target, float fromX, float fromY, uint64_t seed)> deflect) {
        fieldDeflect_ = std::move(deflect);
    }
    void setAirTargets(std::function<bool(float, float, float, float, float, float, Entity, float&, uint32_t&)> test,
                       std::function<void(const AirHit&)> hit) {
        airTest_ = std::move(test);
        airHit_ = std::move(hit);
    }
    uint64_t airHits() const { return airHits_; }
    // Told of every projectile's step stretch, up to `maxT` of it, and its damage: hanging wires (Wires.h).
    // A dimensional door in a shot's way (Portals.h): its stretch this step up to `most` of it; true: x, y, z and level are where it goes on.
    void setDoorway(std::function<bool(float& x, float& y, float& z, float nx, float ny, float nz, float most, int& level)> hook) { doorway_ = std::move(hook); }
    void setWireHook(std::function<void(float, float, float, float, float, float, float, float)> hook) { wireHook_ = std::move(hook); }
    // Energy shield domes (MechWarfare.h) and belts' bubbles (ShieldBelt.h): asked for every projectile's step stretch from (x0, y0, z0) to (x1, y1, z1)
    // that ends before `maxT` of it; true when a dome stops it there (`t` its share of the stretch). The dome takes the
    // shot's `damage` itself; the bool: it bursts there. Unset: none.
    void setShieldTest(std::function<bool(float, float, float, float, float, float, Entity, float, float, bool, float&)> test) {
        shieldTest_ = std::move(test);
    }
    // A guard held up in front (Martial.h): what of this blow or shot from there gets past it, before armour. armorPass asks for all that
    // comes from somewhere (HitFrom); whoever pushes or freezes people asks `guards` first. Unset: all of it.
    void setGuardTest(std::function<float(Entity, float, const HitFrom&)> test) { guardTest_ = std::move(test); }
    float pastGuard(Entity pawn, float amount, const HitFrom& from) const { return guardTest_ && from.known && amount > 0.0f ? guardTest_(pawn, amount, from) : amount; }
    bool guards(Entity pawn, float x, float y) const { return guardTest_ && guardTest_(pawn, 0.0f, HitFrom{true, x, y}) < 0.0f; }
    // Whom nothing staggers or knocks out of what they do but what moves them (Martial.h, the flurry).
    void setSteady(std::function<bool(Entity)> hook) { steady_ = std::move(hook); }
    // Shield belts (ShieldBelt.h): asked for everything that flies at a pawn and every blast that reaches it; anything but
    // None and it does no harm. Whoever adds a new thing that flies at people calls beltStops first. Unset: never.
    void setBeltTest(std::function<BeltResult(const BeltHit&)> test) { beltTest_ = std::move(test); }
    // Something hurled (Flung.h) that meets a belt's bubble on this stretch: who wears it, and where on the way.
    void setBubbleTest(std::function<Entity(float, float, float, float, float, float, Entity, float, float&)> test) { bubbleTest_ = std::move(test); }
    Entity bubbleAhead(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float maxT, float& t) const {
        return bubbleTest_ ? bubbleTest_(x0, y0, z0, x1, y1, z1, by, maxT, t) : kNoEntity;
    }
    // How high the top of a pawn's head is over the ground under it, standing upright, and how high it is carried (a horse, a leap).
    float standsTall(Entity pawn) const;
    float carriedHigh(Entity pawn) const { return liftOf(pawn); }
    BeltResult beltStops(const BeltHit& hit) const { return beltTest_ ? beltTest_(hit) : BeltResult::None; }
    // Every explosion before it does anything, harmless ones too (MechWarfare.h: an EMP blast stuns machines and turrets).
    // Drums lying about (Oil.h): the first one a shot's way this step meets, and what it does to it.
    void setBarrels(std::function<bool(float, float, float, float, float, float, float&, Entity&)> test, std::function<void(Entity, float)> hit) {
        barrelTest_ = std::move(test);
        barrelHit_ = std::move(hit);
    }
    void setBurstHook(std::function<void(const Explosion&)> hook) { burstHook_ = std::move(hook); }
    // Thrown weapons (the pila): throws wound up and next weapons drawn off the back, since the start.
    uint64_t throws() const { return throws_; }
    uint64_t throwDraws() const { return throwDraws_; }
    // The clip the pawn's body motion plays now (invalid: none).
    DefId playingClip(Entity pawn) const;

    // A shot from a gun that no pawn holds (a turret, F11): from (ox, oy, oz) at `level` toward (x, y, z)
    // with this spread slope, as `fire` does. `launcher` (the turret) is never hit by it, nor is a building
    // in `startCell`. Returns the projectile, or kNoEntity if `weapon` is not a gun. ShotFired comes with it.
    Entity fireFrom(Entity launcher, DefId weapon, float ox, float oy, float oz, int level, CellPos startCell, float x,
                    float y, float z, float spreadSlope, Rng& rng);
    // `leadPoint` for a gun at (fromX, fromY) that no pawn holds.
    bool leadPointFrom(float fromX, float fromY, DefId weapon, Entity target, float lead, float& x, float& y,
                       float& z) const;
    // The numbers of a gun def; false if it is not a gun.
    bool gunStats(DefId weapon, GunStats& out) const;
    // What a shot under way does to whoever it meets, before armour; `blast`: how far round it if it bursts, else 0.
    float shotDamage(const Projectile& shot, float& blast) const;
    float shotSpeed(DefId weapon) const;  // metres a second; 0 for no gun

    // Gun kick (P2): where the player's shots are going above and to the right of the aim now, in
    // degrees. Zero for a pawn that has not fired a gun with a kick list.
    void kickOf(Entity pawn, float& up, float& side) const;

    // Dodge roll (P2, docs/design/shooter-feel.md). Starts a roll of the pawn in the direction
    // (dx, dy): a start-up, then a roll in which bullets pass through it, then a recovery. Not a
    // number or zero means a backstep away from where it faces. Fails, changing nothing, if the pawn
    // isn't a colonist under direct control, is downed, lies prone, or is rolling or waiting out
    // the last roll. A roll ends a shot being aimed or fired (a reload goes on). While it lasts the
    // pawn can't shoot or reload, and the sim moves it: DirectMove is ignored (rollLocked).
    // `ai`: an AI fighter's roll (real-time-combat.md phase 2): no direct control needed.
    bool dodgeRoll(Entity pawn, float dx, float dy, std::string* why = nullptr, bool ai = false);
    // Steps from the start of a roll to the end of its recovery.
    int rollTotalSteps() const;
    RollPhase rollPhase(Entity pawn) const;
    // True from the command to the end of the recovery: the pawn is not its player's to move.
    bool rollLocked(Entity pawn) const { return rollPhase(pawn) != RollPhase::Idle; }
    // Elden Ring's commitment (sneed 2026-12-18, SetCombatOptionsCommand, the Controls page's tick box): a pawn locked on
    // with melee stops turning at its swing's hit and stays as it struck through the recovery. On by default.
    bool recoveryTurnLock() const { return recoveryTurnLock_; }
    void setRecoveryTurnLock(bool on) { recoveryTurnLock_ = on; }
    // Moving while attacking (sneed 2026-12-27, SetCombatOptionsCommand): the player's grounded attacks only. Off by default.
    SwingMove swingMove() const { return swingMove_; }
    void setSwingMove(SwingMove mode) { swingMove_ = mode; }
    // The timed parry (sneed 2026-12-29, SetCombatOptionsCommand; docs/design/parry.md), for everybody. On by default.
    bool parryAllowed() const { return parryAllowed_; }
    void setParryAllowed(bool on) { parryAllowed_ = on; }
    // Hitstop (sneed 2026-12-31, SetCombatOptionsCommand; docs/design/hitstop.md): its strength, 0 off, 1 as the rules have it.
    float hitStop() const { return hitStopStrength_; }
    void setHitStop(float strength) { hitStopStrength_ = strength; }
    int rollStepsLeft(Entity pawn) const;
    // Whether bullets pass through the pawn right now.
    bool hitProof(Entity pawn) const;
    bool rollDirection(Entity pawn, float& x, float& y) const;
    // How far through its roll the pawn is, 0 at the command to 1 at the end of the recovery; 0 when not rolling.
    // `turnFrom` is the share at which a rolling body may start turning: a quarter into the tumble.
    float rollProgress(Entity pawn, float* turnFrom = nullptr) const;

    // What the straight stretch from a to b meets first: ground, rock, a building (not in
    // `skipCell`'s cell) or a pawn's hitbox (not `skipPawn`). Kind None if nothing.
    // With `pawns` false only the ground, rock and buildings count (blast lines of sight).
    // `drawn`: a player's shot at a drawn body part (DrawnAim); passing near that spot hits the part.
    // `only`: just these pawns are looked at. `world` false: just the pawns, as if there were no ground or buildings.
    TraceHit trace(float ax, float ay, float az, float bx, float by, float bz, int level, Entity skipPawn,
                   CellPos skipCell, bool pawns = true, const DrawnAim* drawn = nullptr, bool trees = false,
                   const std::vector<Entity>* only = nullptr, bool world = true) const;
    // `only`: just these pawns are tested (a caller that traces many lines through one crowd culls it once, with
    // traceReach); every pawn when null.
    // The farthest from a line on the ground any pawn's hitbox reaches (every body, every pose, the tallest scale).
    float traceReach() const;
    // `trees`: tree trunks stop the line too (a bullet, a grenade or a blow in flight; docs/design/structure-damage.md).
    // Sight checks leave it off: a shooter fires past a trunk and the bullet may meet it.
    // The point other pawns aim at on this pawn (its chest), world metres. False if not a pawn
    // on the map.
    bool aimPoint(Entity pawn, float& x, float& y, float& z) const;
    // How high a pawn's feet are over the ground it is at: on a mount, in a beast's jaws, or up a pole (setAloft).
    float liftOf(Entity pawn) const;
    void setAloft(std::function<float(Entity)> aloft) { aloft_ = std::move(aloft); }
    // Heights above the ground of the pawn's muzzle and of the point others aim at (its chest) in `stance`, metres.
    void shotHeights(Entity pawn, Stance stance, float& muzzle, float& aim) const;
    // The pawn's hitboxes as they stand now; false if it has none (no Hitboxes def, dead).
    bool hitboxesOf(Entity pawn, std::vector<HitboxView>& out) const;
    // The pawn's body size (a man 1, an animal its race's): what setBodySize was given, 1 without it.
    float bodySizeOf(Entity pawn) const { return bodySize_ ? bodySize_(pawn) : 1.0f; }

    // An explosion (F9, docs/design/explosives.md). Every living pawn in the radius is hurt by the share of
    // its body the blast can see (ground, rock and buildings stop it), less with distance and for a
    // pawn that crouches or lies, in 2 to 4 fragments that go through armor like bullets; a hard
    // enough hit knocks the pawn down and pushes it away; buildings in the radius lose hit points
    // (walls the most). Events: PawnInjured... and one Explosion.
    ExplosionResult explode(const Explosion& explosion);
    // Takes `damage` hit points off a building (a raider digging through a wall, F12); at none it goes through the
    // before-destroy hook and is destroyed. True if it was destroyed; false for a thing without hit points or one
    // that still stands.
    bool damageBuilding(Entity building, int damage);
    // A melee blow (`melee`) or a shot that met a building or a tree (`hit` from trace, kind Building or Plant) takes
    // `amount` times StructureDamageRules' factor off it (sneed 2026-11-20: melee whole, shots half; docs/design/
    // structure-damage.md). Destroys what reaches 0. Returns the hit points taken (0 for something that can't be hurt).
    int damageStruck(const TraceHit& hit, float amount, bool melee);
    // Hurts the plant in a ground cell by `damage`; if that kills it, says so with a PlantRemoved "broken" (a tree with the
    // way it falls, away from (fromX, fromY), and its growth: docs/design/structure-damage.md "Falling trees"). True if it died.
    bool hurtPlant(CellPos c, int damage, float fromX, float fromY);
    // Breaks the glass of a window wall at (x, y, z), `by` who or what did it (docs/design/windows.md). Event
    // WindowBroken. False if it has no window or the glass is already gone.
    bool breakWindow(Entity wall, float x, float y, float z, Entity by = kNoEntity);
    // Steps left of a pawn's knock-down (0: not knocked down).
    int knockedDownFor(Entity pawn) const;
    // Knocked down and on the way up now (the get-up clip has the body; no longer lying).
    bool gettingUp(Entity pawn) const;
    // Steps left of a bullet's stagger (0: not staggered), and the share of its walking speed it keeps now.
    int staggeredFor(Entity pawn) const;
    float staggerSpeedFactor(Entity pawn) const;
    // Staggers the pawn for CombatRules `stagger.steps` (a fresh stagger restarts the time) and sends PawnStaggered.
    // A blow from `from` (when known) also throws the body back along the blow (docs/design/body-motion.md).
    void stagger(Entity pawn, const HitFrom& from = HitFrom{});
    // Part C: a blow on a pawn with body zones, after its damage went in. `force` is the damage before armour, `dealt`
    // what got through, `part` the body part hit. May knock the pawn down (poise) or stagger it (sneed's 5 s / 10%
    // rule). True if the pawn has body zones (the caller then skips RimWorld's stopping-power stagger).
    // A blow from `from` (when known) throws the body back along the blow: a stagger or a knockdown clip moves it
    // through the world (docs/design/body-motion.md).
    bool jolt(Entity pawn, int part, DefId damageType, float force, float dealt, const HitFrom& from = HitFrom{});
    // Knocks the pawn off its feet for `steps` (below 0: the knockdown a blow of `force` would give), as a poise break
    // does: it drops its shot, its path and its stance, and the body falls along the blow. False if it can't go down
    // (downed, off the map, already down).
    bool knockDown(Entity pawn, const HitFrom& from, float force, int steps = -1);
    // Elden Ring style melee (souls-combat.md): MeleeSystem decides whether a roll or a raised guard may start now
    // (stamina, the attack under way) and takes the roll's stamina. Unset: always.
    void setRollGate(std::function<bool(Entity, std::string*)> gate) { rollGate_ = std::move(gate); }
    // Where a rolling pawn keeps facing (MeleeSystem::rollFacing: its lock-on target): the body faces it through the whole
    // roll and the clip goes the roll's way under it (MotionRules lockedRollClip). False: it rolls facing its way.
    void setRollFacing(std::function<bool(Entity, float&, float&)> facing) { rollFacing_ = std::move(facing); }
    void setGuardGate(std::function<bool(Entity, std::string*)> gate) { guardGate_ = std::move(gate); }
    // Clips that move bodies (docs/design/body-motion.md): rolls, sidesteps, staggers, knockdowns, blasts and
    // lunging swings all move pawns through this, and it is stepped with combat.
    BodyMotionSystem& motion() { return *motion_; }
    const BodyMotionSystem& motion() const { return *motion_; }
    // Steps left of a pawn's knock-down immunity and stagger wait (0 when free).
    int poiseImmuneFor(Entity pawn) const;
    int staggerWaitFor(Entity pawn) const;

    // Hashes the combat components of one thing (Sim::stateHash calls it for every thing).
    void hashThing(Entity e, StateHasher& h) const;

    // A hit on the hitbox of `hitboxPart`: picks the part under it (a hand or a finger...), goes in
    // to an organ or bone if the damage type reaches inside, then through the pawn's armor, outside
    // layer first (RimWorld's rule). Every random choice comes from `seed`. Doesn't apply the damage:
    // the caller does (HealthSystem::applyHit), so bullets and melee strikes land the same way (F8).
    PawnHitResult hitPawn(Entity pawn, int hitboxPart, DefId damageType, float amount, float penetration,
                          uint64_t seed, const HitFrom& from = HitFrom{}) const;
    // One blow that comes from no gun or hand (a spike trap's stab): lands on an outside part picked
    // by size, goes through the pawn's armor like a bullet (so armor wears) and hurts what is left.
    // A pawn with no hitboxes takes it on a part health picks.
    void strikePawn(Entity pawn, DefId damageType, float amount, float penetration, Rng& rng,
                    const HitFrom& from = HitFrom{});
    // Shields (docs/design/shields.md): raises or lowers the pawn's shield. Up, it can walk and reload but not shoot
    // or swing. Fails without a shield on its arm (none, or slung behind a two-handed weapon), or downed. `ai`: the
    // fighter AI raised it at `threat`; `hasDir`: the player's block faces (dirX, dirY).
    bool setBlocking(Entity pawn, bool up, std::string* why = nullptr, bool ai = false, Entity threat = kNoEntity,
                     bool hasDir = false, float dirX = 0.0f, float dirY = 0.0f);
    bool shieldUp(Entity pawn) const;
    // Damage of a kind with no aim behind it (flames): a random outside part, through the armor that
    // covers it (heat armor for Burn), worn pieces losing hit points. False if the pawn can't be hurt.
    bool hurtPawn(Entity pawn, DefId damageType, float amount, Rng& rng);
    // Takes the hit points off the pieces `result.wear` names; a piece at none is destroyed.
    void wearApparel(Entity pawn, const PawnHitResult& result);
    // Leaves the hit's hole, slash or burn in every worn piece it went through (ClothMarks.h).
    void tearClothes(Entity pawn, const PawnHitResult& result);
    // A raised shield took `amount` of a blow by its holder's guard (Elden Ring style melee, souls-combat.md): it wears
    // as for a blow it caught (1 hit point per absorbDivisor points) and ShieldBlocked goes out ("stopped" when `all`).
    void shieldTakes(Entity pawn, Entity shield, float amount, bool all, uint64_t seed);
    // The radius around a standing man's chest, seen from the front, in which a point picked evenly
    // lands on him with this chance (the table aimed shots use). Melee strikes use it too (F8).
    float spreadRadiusFor(float chance) const;
    // Things defs that go in a pawn's hands: a melee weapon (an item with `tools`, F8) or a gun.
    bool isMeleeWeapon(DefId def) const;
    // A weapon held in both hands (`twoHanded`, or a two-hand hold): a pawn missing an arm can't use one (sneed 2026-11-24).
    bool needsBothHands(DefId def) const;
    bool oneArmed(Entity pawn) const;
    // What a weapon item's quality and stuff make of it, from QualityRules and the stuff's statFactors:
    // 1 for a normal weapon of no stuff. The melee factor is by the blow's damage type (sharp or blunt
    // stuff factor times the quality's) and applies to damage and armor penetration alike.
    float meleeDamageFactor(Entity weapon, DefId damageType) const;
    // The damage left of `amount` of `damageType` after the pawn's worn pieces and its own hide
    // (docs/design/armour.md), and, when asked, each piece's share of what was taken off. `blast`:
    // set off by an explosion (the type's explosionMix).
    float mitigate(Entity pawn, DefId damageType, float amount, float penetration = 0.0f, bool blast = false,
                   std::vector<std::pair<Entity, float>>* contributions = nullptr) const;
    float rangedAccuracyFactor(Entity weapon) const;
    float rangedDamageFactor(Entity weapon) const;
    // How much harm a weapon item does a second (sneed 2026-12-07, the gear AI's ranking): a gun's shots of a cycle
    // (warm-up, burst, cooldown) times its bullet's damage (all pellets, a blast's damage for a rocket), its medium-range
    // accuracy and its quality; a melee weapon's tools, each power over its cooldown, weighted as they are picked,
    // times the quality. 0 for no weapon. Not the only thing that counts, but the default ranking.
    float weaponDps(Entity weapon) const;
    bool isGun(DefId def) const;
    // A melee weapon held in one hand (not a gun, not a two-hander): what can be dual wielded.
    bool oneHandMelee(DefId def) const;
    // The off-hand weapon a pawn dual wields (Gear::offhand) while it still can: both weapons one-handed melee, the
    // off-hand one in the bag or stowed, both arms there. kNoEntity otherwise.
    Entity offhand(Entity pawn) const;
    // Wields `item` (in the bag or stowed) in the off hand, or with kNoEntity stops dual wielding. False and why if not.
    bool setOffhand(Entity pawn, Entity item, std::string& why);
    // Picks a one-handed melee weapon off the ground into the off hand (sneed 2026-12-10: "i cant even equip dual wield"):
    // with a one-handed melee weapon already in the hands and none in the off hand, it goes in the bag and is wielded
    // there. False and why (nothing changes) if it can't be dual wielded.
    bool equipOffhand(Entity pawn, Entity item, std::string& why);
    // Dual wielding is out of the game for now (sneed 2026-12-10: "forget dual wielding for now ... just shields"): off,
    // offhand() is always kNoEntity and setOffhand/equipOffhand refuse. The code stays for later; tests turn it on.
    void setDualWieldAllowed(bool allowed) { dualWieldAllowed_ = allowed; }
    bool dualWieldAllowed() const { return dualWieldAllowed_; }

private:
    // trace() on one level only, never through the lair's mouth.
    TraceHit traceOn(float ax, float ay, float az, float bx, float by, float bz, int level, Entity skipPawn, CellPos skipCell, bool pawns,
                     const DrawnAim* drawn, bool trees, const std::vector<Entity>* only, bool world) const;
    void biocodeTo(Entity pawn, Entity item);  // locks a `biocoded` weapon without an owner to the pawn
    bool recoveryTurnLock_ = true;  // the player's setting (not saved: Unreal sends it again after a load)
    SwingMove swingMove_{};         // the same (Off)
    bool parryAllowed_ = true;     // the same
    float hitStopStrength_ = 1.0f;  // the same
    bool dualWieldAllowed_ = false;
    Things& things_;
    Map& map_;
    HealthSystem& health_;
    std::unique_ptr<CombatModel> model_;
    float windowLintelDm_ = 21.0f;  // WindowRules: bullets above a window's lintel hit the wall
    std::unique_ptr<ApparelStats> apparelStats_;
    std::unique_ptr<BodyMotionSystem> motion_;
    std::vector<Event>* events_ = nullptr;
    const Spares* spares_ = nullptr;
    std::function<bool(float, float, float, float, float, float, Entity, float&, uint32_t&)> airTest_;
    std::function<void(const Projectile&)> overEdge_;
    std::function<bool(float, float, float, float, float, float, Entity, float, float, bool, float&)> shieldTest_;
    std::function<void(const Explosion&)> burstHook_;
    std::function<bool(float, float, float, float, float, float, float&, Entity&)> barrelTest_;
    std::function<void(Entity, float)> barrelHit_;
    std::function<bool(Entity, float, float, uint64_t)> fieldDeflect_;
    std::function<float(Entity, float, const HitFrom&)> guardTest_;
    std::function<bool(Entity)> steady_;
    std::function<BeltResult(const BeltHit&)> beltTest_;
    std::function<Entity(float, float, float, float, float, float, Entity, float, float&)> bubbleTest_;
    std::function<void(const AirHit&)> airHit_;
    std::function<void(float, float, float, float, float, float, float, float)> wireHook_;
    std::function<bool(float&, float&, float&, float, float, float, float, int&)> doorway_;
    uint64_t airHits_ = 0;
    uint64_t throws_ = 0;
    uint64_t throwDraws_ = 0;
    std::function<bool(Entity)> winged_;
    std::function<bool(Entity, std::string*)> rollGate_;
    std::function<bool(Entity, float&, float&)> rollFacing_;
    std::function<bool(Entity, std::string*)> guardGate_;
    const Weather* weather_ = nullptr;
    Plants* plants_ = nullptr;
    void hurtRock(CellPos c, int damage);
    void shootRock(const TraceHit& hit, const Projectile& p, float amount);
    void blastRock(const Explosion& ex, float rockFactor, const std::function<float(float)>& falloff);
    Mineables* rock_ = nullptr;
    Map* rockMap_ = nullptr;
    const TraitBook* traits_ = nullptr;
    PhysiqueRules physique_;
    const TalentSystem* talents_ = nullptr;
    const InspirationSystem* inspirations_ = nullptr;
    std::function<void(Entity)> beforeDestroy_;
    std::function<bool(Entity, Entity)> holdFire_;
    std::function<void(Entity, Entity)> hurtHook_;
    std::function<void(Entity, Entity)> harmHook_;
    std::function<void(const Explosion&)> blastHook_;
    CityHits city_;
    std::function<float(Entity)> bodySize_;
    std::function<bool(Entity)> ownTurn_;
    // A def's `race.bodyRadiusM` (0: none), by DefId value, read once (bodies meeting ask it often). -1: not read yet.
    mutable std::vector<float> defBodyRadius_;
    std::function<float(Entity)> performance_;
    std::function<float(Entity)> aimFactor_;
    std::function<float(Entity)> aloft_;
    MagnetHook magnetHook_;
    bool magnetLaunching_ = false;
    std::vector<Entity> scratch_;

    void emitHit(Entity projectile, const Projectile& p, const TraceHit& hit, float amount, Entity struckApparel = kNoEntity);
    void impact(Entity projectile, Projectile& p, const TraceHit& hit);
    void updateShooter(Entity pawn, Shooter& s, Rng& rng);
    bool startThrow(Entity pawn, Shooter& s, const std::string& throwClip);
    void updateThrowDraw(Entity pawn, Shooter& s, const std::string& throwClip, const std::string& drawClip, float drawRate);
    void startReload(Entity pawn, Shooter& s, Entity weapon, int extraSteps);
    void stepReload(Shooter& s, Entity weapon, int size, int perRound, int reloadTime, bool clip);
    // Cooldown bursts: the steps a gun's store takes to fill again for this pawn (its cooldown, slowed by armour and
    // tiredness, quicker in a shooting frenzy), and the store made to belong to `weapon` (full if it was another's).
    int refillSteps(Entity pawn, int cooldown) const;
    static void storeFor(Shooter& s, Entity weapon);
    void drop(Entity pawn, Entity item);
    // The mitigation of a hit (shared by bullets, blows, flames and blast fragments): the damage left and
    // the wear on the pieces (docs/design/armour.md). `blast` uses the type's explosionMix. Uses `rng`
    // only to round the wear.
    PawnHitResult armorPass(Entity pawn, int part, DefId damageType, float damage, float penetration, Rng& rng,
                            bool blast = false, const HitFrom& from = HitFrom{}) const;
    void stepBlocking();
    int pickOutsidePart(Entity pawn, Rng& rng) const;
    Entity launch(Entity launcher, DefId weaponDef, float ox, float oy, float oz, int level, CellPos startCell, float x,
                  float y, float z, float spreadSlope, Rng& rng, float kickUp, float kickSide, Posture* posture,
                  float damageFactor = 1.0f, float pelletSlopeScale = 1.0f, float speedScale = 1.0f, bool player = false);
    void stepRolls();
    void dropTwoHandersOfOneArmed();
    void stepKicks();
    void stepSwitches();
    void stepHands();
    void stepOffhands();  // lets go of an off-hand weapon that can no longer be dual wielded
};

}  // namespace colony
