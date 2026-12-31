#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/FightResponse.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Stealth.h"
#include "ColonySim/DangerMap.h"
#include "ColonySim/ThreatMap.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

enum class ShotPhase : uint8_t;  // Combat.h
class CombatSystem;
class DangerMaps;
class ThrowSystem;
class DefDatabase;
class DefenseSystem;
class ExplosiveSystem;
class Fire;
class HealthSystem;
class JobSystem;
class Lights;
class Map;
class MeleeSystem;
class RidingSystem;
class Rng;
class FlightSystem;
struct Flight;
struct FlightSpec;
enum class FlightAimKind : uint8_t;
enum class FlightAttack : uint8_t;
class StateHasher;
class Things;
class AbilitySystem;
class FrostNovaSystem;
class GazeSystem;
class SpellSystem;
class WallRunSystem;
class Weather;
struct GameTime;

// Fighter AI: where to stand, whom to shoot, when to fall back. See docs/design/fighters.md.
//
// A fighter re-plans about twice a second: it scores the cells around it for cover from the
// enemies it knows about, sight to its target, weapon range, distance and crowding, walks to the
// best one, crouches there, and steps or stands up to fire. It waits its reaction time before
// shooting a new target, reloads in cover and sidesteps slow projectiles (F5, docs/design/aiming.md);
// squads, morale and raids are F6.
//
// Unreal does not include this header: it reads `drafted`, `faction`, `fightTarget` and
// `fallingBack` from the snapshot and sends DraftCommand, MoveOrderCommand, AttackOrderCommand.

// Which side a pawn is on. Pawns without a Faction component are the player's.
inline constexpr FactionId kPlayerFaction = 1;

struct Faction {
    FactionId id = kPlayerFaction;
};

// A pawn no fighter aims at or goes for, of any side (as a prisoner or a visitor): the player in the Debug battle
// (sneed 2026-12-03, docs/design/battlefield.md "You in the battle"). Shots that miss or pass through still hit it, and
// fighters keep it out of their line of fire as they do a friend. Not saved (the battle scene is never saved).
struct NobodysTarget {};

// People from the developer menu's "Fights and targets" (docs/design/dev-events.md). DevStill: a target that stands where it is
// and does nothing, whatever happens to it. DevApart: one of two sides that fight each other and nobody else; whoever isn't in
// such a fight is nothing to them, and they are nothing to him (stray shots still hit). Not saved: Sim::markDevPeople puts them
// back from the menu's own records.
struct DevStill {};
struct DevApart {};

// An enemy a fighter knows about: where it was last seen (metres) and when (game second).
struct KnownEnemy {
    Entity pawn = kNoEntity;
    float x = 0.0f;
    float y = 0.0f;
    int level = 0;
    int64_t seenAt = 0;
    // Seen or heard by the fighter itself; false when a friend called it out. Only firsthand knowledge is passed on
    // (docs/design/stealth.md).
    bool firsthand = true;
};

// What a fighter is doing (F6, docs/design/raids.md): fighting, hiding in a shelter (the alarm's
// Shelter role), running off the map (a routed raider), going for loot or a downed colonist whatever is about
// (F12, docs/design/raid-strategies.md: Seize walks to the goal like the other two and doesn't shoot), or carrying a
// downed friend to a cell out of the enemies' sight (Rescue, F10, docs/design/field-care.md). Only Fight looks for
// enemies and shoots.
enum class FightMode : uint8_t { Fight, Shelter, Flee, Seize, Rescue };

// Team play (sneed, 2026-11-18; docs/design/team-play.md): there are no fixed squads. Every fighter always knows where
// the friends near it are and what they are doing, and picks its own part from that each plan, F.E.A.R. style:
// Suppress (nobody near is shooting its target: it takes a spot with a shot and holds it), Flank (a friend is pinning
// the target: it works round the side the target's cover doesn't face), Push (the target is hurt, its gun is cooling
// down or it is backing off: it closes in; a melee fighter charges instead of waiting), FallBack (outnumbered, badly hurt
// or friends dropping round it). None holds and shoots as before. How bold it is (its aggression) comes from its side,
// traits, skill and a seeded roll of its own.
enum class TeamRole : uint8_t { None, Suppress, Flank, Push, FallBack };
// What a fighter shouts (PawnAction Callout, `amount` this, `message` the words): for barks on the PC side.
enum class Callout : uint8_t { None, Suppressing, Flanking, Pushing, FallingBack, ManDown, EnemyDown };
COLONY_API const char* calloutWords(Callout c);

// A pouncing machine (sneed 2026-12-01, the remnant reaper; def `pounce`, docs/design/monsters.md "Pounce"): from a few
// metres off it springs at its melee target in a straight line, far faster than it runs, and strikes as it lands, then
// waits `pounce.cooldown` seconds before the next. On the pawn from its first pounce on. Saved.
struct Pounce {
    int stepsLeft = 0;    // steps of the spring left; 0 between pounces
    int64_t readyAt = 0;  // the step it may spring again
    float dirX = 0.0f;    // the line it springs along (unit)
    float dirY = 0.0f;
    float perStep = 0.0f;  // metres a step
};

// A suicide machine (sneed 2026-12-01, the hunter-killer drone; def `suicide`, docs/design/monsters.md "Hunter-killer
// drone"): within `suicide.range` metres of its target it arms (a short `suicide.fuse` of beeps while it dives), then
// blows itself up with its `explosion`; killed before that, it goes off where it falls (`suicide.onDeath`). On the pawn
// from the moment it arms. Saved.
struct Suicide {
    int64_t fuseAt = 0;  // the step it goes off
    bool fired = false;  // it has gone off (so its death doesn't set it off again)
};

// How far from the cell it was sent to a fighter may take its place, in cells: friends may hold the nearer ones.
inline constexpr int kGoalSlack = 3;
// Metres up at which a flyer is over the reach of anyone on the ground (flight.md).
inline constexpr float kFlyerOutOfReach = 3.0f;

// True for a cell from which someone running off the map is gone. As deep as kGoalSlack: they run for a cell on the very
// edge, and in a crowd the later ones stop that far short of it.
inline bool atMapEdge(CellPos c, int width, int height) {
    return c.x <= kGoalSlack || c.y <= kGoalSlack || c.x >= width - 1 - kGoalSlack || c.y >= height - 1 - kGoalSlack;
}

// On a pawn that fights instead of working: a drafted colonist, a colonist the colony alarm called
// up, or every pawn of another faction. The job system leaves it alone. Every field is saved.
struct Fighter {
    bool drafted = false;    // a colonist the player drafted; otherwise an AI fighter of its faction
    bool advances = false;   // moves toward its target when it can't shoot from where it is
    CellPos anchor;          // where it was drafted or ordered to
    float leash = 0.0f;      // how far from the anchor it may stand, metres; 0 for no limit
    bool moveOrdered = false;
    Entity forcedTarget = kNoEntity;  // the player's attack order
    // The player's attack order on a building (sneed 2026-12-05: a drafted pawn can attack a wall): it walks up to it and
    // swings, or shoots it from where it sees it, until it is gone or the order changes.
    Entity forcedBuilding = kNoEntity;
    // A drafted pawn doing a job the player gave it (DraftOrderCommand): the job system runs it, the fighter AI waits.
    bool onJob = false;
    Entity target = kNoEntity;        // whom it shoots at
    bool hasSpot = false;
    CellPos spot;            // where it stands between shots
    CellPos fireCell;        // where it shoots from: the spot, or a cell beside it (stepping out)
    Stance fireStance = Stance::Crouching;
    bool canFire = false;    // the plan found a way to shoot the target
    bool fallingBack = false;
    int64_t nextPlan = 0;    // game second of the next re-plan
    uint8_t walk = 0;        // 0 standing, 1 waiting for a path to the spot, 2 walking there
    uint8_t repaths = 0;
    PathTicket path;         // while `walk` is 1
    std::vector<KnownEnemy> known;  // by pawn id
    int64_t reactUntil = 0;  // game second from which it may shoot its target (its reaction time, F5)
    int64_t dodgeUntil = 0;  // sidestepping a projectile until this game second: no plans, no shots (F5)
    // F6 (docs/design/raids.md).
    FightMode mode = FightMode::Fight;
    bool defending = false;  // called up by the colony alarm, not drafted: the alarm sends it back to work
    uint32_t squad = 0;      // the raid squad it belongs to, 0 for none
    bool hasGoal = false;    // where it heads while it knows no enemy: the raid's target, a shelter, the way out
    CellPos goal;
    bool retreat = false;    // its squad falls back: it falls back whatever the odds around it
    // F10 (docs/design/field-care.md), in Rescue mode: the downed friend, whether it has been lifted (its
    // position follows the fighter's until it is laid down), and the cell it is carried to.
    Entity rescuing = kNoEntity;
    bool lifted = false;
    CellPos rescueTo;
    int64_t cowerUntil = 0;  // a Wimp hurt in a fight falls back to cover until this step (sneed, traits.md)
    int64_t panicUntil = 0;  // runs and doesn't fight until this step, whatever its response (a failed taming, sneed 2026-12-15)
    // Stealth (docs/design/stealth.md). A new fighter is alerted (drafted, called up, raiding: it was sent to fight);
    // guards at their posts are set Unaware, and anyone left alone long enough calms down.
    Alert alert = Alert::Alerted;
    bool onGuard = false;    // never calms down again (a mission site that has been raised)
    bool called = false;     // alerted by a friend's call, not its own eyes or ears: it calls nobody in turn
    int64_t alertAt = 0;     // game second of its last reason to be alert (0: not looked yet)
    bool hasSuspect = false; // where it last noticed something without knowing who
    float suspectX = 0.0f;
    float suspectY = 0.0f;
    Entity suspect = kNoEntity;  // whom it half saw, and since when: still in view `noticeSteps` later, it is sure
    int64_t suspectAt = 0;
    // Team play (docs/design/team-play.md). `role` is picked each plan from what the friends near it do; `flankSide`
    // (+1 or -1) is which way round the pinning friend's line it goes; friends going down near it shake it.
    TeamRole role = TeamRole::None;
    int64_t roleSince = 0;
    int8_t flankSide = 0;
    Callout lastCall = Callout::None;
    int64_t calloutAt = 0;        // game second of its last call-out
    uint8_t alliesDown = 0;       // friends near it downed or killed lately...
    int64_t allyDownAt = 0;       // ...the last of them at this game second
    int64_t suppressedUntil = 0;  // enemy shots passing close: it keeps its head down (cover counts more) until then
};

// The fighter going to carry `pawn`, a downed friend, to cover (F10), or kNoEntity.
COLONY_API Entity rescuerOf(const entt::registry& reg, Entity pawn);

// The numbers (FighterRules in data/defs/Rules/FighterRules.json, all ours: RimWorld has no
// cover-seeking AI to copy).
struct FighterRules {
    int planEvery = 15;             // game seconds between re-plans (half a real second at 1x)
    int plansAtOnce = 32;           // in a crowd, at most about this many of them re-plan in one step; the others wait a step or two
    float searchRadius = 10.0f;     // metres around the pawn it looks for a spot
    float draftLeash = 10.0f;       // a drafted colonist with no move order stays this close to where it was drafted
    float holdRadius = 2.0f;        // and this close to a move order's cell
    float machineLeash = 15.0f;     // a machine of the colony goes this far from its post at an enemy (binders.md)
    float sightRange = 60.0f;       // metres it can spot an enemy at
    int memorySeconds = 300;        // how long an enemy stays known after it was last seen
    int threats = 4;                // nearest known enemies a spot is scored against
    int refine = 10;                // best spots by the quick score that get the line of sight checks
    float coverWeight = 8.0f;       // the score's terms, in metres of walking they are worth
    float exposedWeight = 6.0f;
    float noShotWeight = 6.0f;
    float travelWeight = 0.4f;
    float rangeWeight = 1.0f;
    float tooClose = 4.0f;
    float crowdRadius = 1.5f;
    float crowdWeight = 3.0f;
    float stayBonus = 1.5f;
    float advanceWeight = 0.5f;
    float fallBackWeight = 0.8f;
    float standPenalty = 0.5f;      // firing standing (popping up) rather than crouched
    float stepOutPenalty = 1.0f;    // firing from the cell beside the spot
    float outnumberedRatio = 2.0f;  // known able enemies at least this many times the friends near: fall back
    float countRadius = 35.0f;      // metres within which enemies and friends are counted
    float hurtPain = 0.35f;         // badly hurt at this pain, blood loss or less Moving: fall back
    float hurtBloodLoss = 0.3f;
    float hurtMoving = 0.6f;
    int stepBackBelow = 20;         // steps of cooldown left under which it stays out instead of stepping back
    // F5 (docs/design/aiming.md).
    float reloadBelow = 0.5f;       // with enemies about but no shot, reloads in cover below this share of a magazine
    float reloadDry = 0.15f;       // below this share it reloads even with a shot to take, and with a friend reloading beside it
    float reloadCoverRadius = 8.0f;  // metres: friends this close cover each other: one reloads at a time
    float dodgeRadius = 0.6f;       // a projectile passing closer than this to the pawn's centre would hit it
    float dodgeClearance = 0.9f;    // how far from the projectile's line a sidestep has to take it
    int dodgeHoldSteps = 3;         // steps it stays out of the way after the projectile has passed
    // F9 (docs/design/explosives.md): diving away from grenades and throwing them.
    float diveMargin = 0.6f;        // it runs when closer than the blast radius plus this
    float diveSafe = 0.4f;          // and wants to end this far beyond the radius (or behind cover)
    int throwEvery = 15;            // game seconds between looks for a place to throw (staggered by pawn id)
    int throwMinEnemies = 2;        // throws at a group of at least this many known enemies...
    int throwMemory = 150;          // ...seen this recently (steps), or at one it has no shot at
    float throwSelfMargin = 1.5f;   // never throws closer to itself than the radius plus this
    float throwFriendMargin = 0.5f; // nor with a friend within the radius plus this
    // P1 (docs/design/weapons.md): a fighter who carries several weapons takes the one that suits the distance.
    float switchMeleeRange = 2.5f;    // metres: closer than this to its target it takes up a melee weapon...
    float switchSidearmRange = 9.0f;  // ...closer than this a sidearm, and further off the rifle
    float switchMargin = 2.0f;        // the weapon in the hands is kept this much past its band, so a target on the edge does not flip it
    // F7 soak (docs/design/raid-soak.md): the walk to a spot counts what it costs this pawn, up a slope or hurt.
    float walkStayBonus = 3.0f;       // on top of stayBonus while walking to the spot: a pawn on its way doesn't change its mind for a small gain
    float rangeMargin = 1.0f;         // a spot has to be this far inside the gun's range to count as one it can shoot from
    float backpedalRange = 5.0f;      // a gunman backs off from an enemy without a gun this close, between its shots
    float backpedalMetres = 0.8f;     // a step back
    int backpedalSteps = 15;          // over this many steps
    float rescueMetres = 30.0f;       // an enemy carrying somebody off counts this much nearer (sneed 2026-12-23)
    float meleeThreatMetres = 4.0f;   // a fighter without a gun: an enemy swinging at it, or in reach of it, counts this much nearer
    float focusMetres = 8.0f;         // colonists: each friend already shooting an enemy makes it count this much nearer (focus fire)
    float ambushRange = 6.0f;         // a defending melee fighter waits until an enemy is this close, then charges
    float helpRange = 20.0f;          // ... or runs in sooner, from this far, to an enemy at a friend
    float helpReach = 2.5f;           // an enemy this near a friend is at it
    // Combat profiles (docs/design/real-time-combat.md): a disciplined side's melee fighters hold with the others (the
    // ambushRange / helpRange rule) even when drafted, unless ordered to attack; a reckless side charges.
    bool colonistsHoldForFriends = true;
    bool raidersHoldForFriends = false;
    float minWalkShare = 0.25f;
    // Fight responses (docs/design/focus.md, ours): Flee and FleeOnSight run this long after being hurt or the last sighting.
    float fleeResponseSeconds = 20.0f;
    float fleeSightRange = 40.0f;     // FleeOnSight runs from an enemy it sees this close
    // Sprinting (sneed, 2026-11-17): fighters sprint only to run from enemies or to close in for melee; otherwise they move at
    // their usual pace. Unused since 2026-11-29: the sprint's speed is GaitRules sprintFactor for everyone (gait.md).
    float sprintSpeedFactor = 1.3333333f;  // RimWorld LocomotionUrgency.Sprint: a move costs 0.75 of a jog
    float sprintChargeMin = 3.0f;     // a melee charge sprints while the target is further than this...
    float sprintChargeMax = 30.0f;    // ...and nearer than this
    // Team play (docs/design/team-play.md, ours: RimWorld has none). `teamPlay` false turns all of it off: fighters
    // behave exactly as before it (no parts, no suppression, no shaking, no going round, no call-outs).
    bool teamPlay = true;
    float allyRadius = 30.0f;          // friends within this many metres are the ones it plays with
    float aggressionColonists = 0.45f; // how bold a fighter is, 0 cautious to 1 reckless, by side...
    float aggressionRaiders = 0.6f;
    float aggressionVariety = 0.15f;   // ...plus or minus up to this, rolled once per pawn from the world seed
    float aggressionPerSkill = 0.015f; // ...plus this per level of its best fighting skill over 10 (minus under)
    std::vector<std::pair<std::string, float>> aggressionTraits;  // ...plus these for traits (Brawler, Wimp...)
    int roleHoldSteps = 90;            // a part is kept at least this long while it still makes sense
    float suppressStayBonus = 2.0f;    // a suppressor keeps its spot
    float suppressNoShot = 3.0f;       // and wants one with a shot more than anyone
    int maxFlankers = 2;               // fighters going round one target at once
    float flankWeight = 10.0f;         // a cell round the side by flankDegrees or more from the pinning friend is worth this
    float flankTravel = 0.5f;          // and the walk there costs a flanker only this share (it means to move)
    float flankDegrees = 70.0f;
    float flankOtherSide = 0.3f;       // the part of it a cell on the other side gets
    float flankExposeWeight = 3.0f;    // the target's cover against the cell counts against it
    float pushWeight = 0.6f;           // a pusher wants each metre nearer its target this much
    float pushExposed = 0.5f;          // and minds being seen this much less
    float pushTooClose = 2.0f;         // and comes this close
    int pushCooldownSteps = 30;        // the target's gun is empty with this many steps of cooldown left: push
    float suppressRadius = 1.5f;       // an enemy shot passing this close keeps its head down...
    int suppressSteps = 60;            // ...for this long
    float suppressedCover = 1.6f;      // cover counts this many times more then (less for the bold)
    int allyDownSteps = 450;           // friends going down within this long count together
    int calloutEvery = 150;            // steps between one fighter's call-outs
    float calloutHearing = 15.0f;      // the same call by a friend this near, lately, isn't repeated
    float surroundMin = 3.0f;          // a melee fighter further than this from a target a friend is at goes round to its far side
    // Combat AI follow-ups (2026-12-03, docs/design/team-play.md "Holding the line"): a gunman pushes only at a target
    // with at most `pushCrowd` other able enemies within `pushCrowdRadius` of it (it doesn't leave cover to run into a
    // whole enemy line because one of them is reloading or hurt); a cornered raider always pushes (its last stand).
    float pushCrowdRadius = 8.0f;
    int pushCrowd = 1;
    // A grenadier throws at a lone enemy it could shoot when that enemy sits behind this much cover against it, to flush
    // it out, or when it has been flanking the same enemy for `flushAfterSteps` without getting a clear shot.
    float flushCover = 0.5f;
    int flushAfterSteps = 300;
};

// A guard robot or drone to shoot at: where to aim (metres), and how high it is off the ground.
struct FighterMachine {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float height = 0.0f;
};

class COLONY_API FighterSystem {
public:
    // Whom a flyer has its gun or bow up for (docs/design/flight.md "Aiming on the wing"), for whoever draws it: where they are
    // from it, metres. Not on: nobody it can aim at from here.
    struct FlyAim {
        bool on = false;
        FlightAimKind kind{};
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
    };
    FlyAim flyAim(Entity pawn) const;

    FighterSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, JobSystem& jobs,
                  Pathfinder& pathfinder, const DefDatabase& defs, const GameTime& time);
    ~FighterSystem();
    FighterSystem(const FighterSystem&) = delete;
    FighterSystem& operator=(const FighterSystem&) = delete;

    const FighterRules& rules() const { return rules_; }
    // The nearest guard robot or drone hostile to a side within a range (AircraftSystem::nearestHostile, robots.md).
    using MachineFinder = std::function<bool(FactionId side, float x, float y, float range, FighterMachine& out)>;
    void setMachines(MachineFinder machines) { machines_ = std::move(machines); }
    // Bleeding under 1500 blood with body zones (falls back to patch whatever the odds).
    bool bleedingLow(Entity pawn) const;
    // Hurt badly enough to fall back: bleeding low, or pain, blood loss or Moving past the FighterRules limits.
    bool badlyHurt(Entity pawn) const;
    // The combat hurt hook: a fighter with a trait that flees when hurt (Wimp) falls back for a while.
    void hurt(Entity victim, Entity attacker);
    // The pawn runs from danger for `seconds` and doesn't fight (a handler a failed taming turned the animal on, sneed
    // 2026-12-15): called up as a defender if it wasn't fighting, so the alarm's end stands it down again.
    void runAway(Entity pawn, float seconds);
    // Out of their mind with fear (Dread.h). Told who did it, they know where that one is; and a straight run from there, no
    // farther than `most` metres and `turn` radians beside straight away. The metres it is, 0 when every way is shut.
    void shaken(Entity pawn, Entity by);
    float bolt(Entity pawn, float fromX, float fromY, float most, float turn);
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Grenades (F9): fighters throw the ones on their belts and dive away from ones about to go off.
    // Developer option (docs/design/dev-travel.md): nobody is anybody's enemy. standDown makes every fighter drop its target and
    // forget the enemies it knew (the player's own attack orders stay).
    void setPeace(bool on) { peace_ = on; }
    void standDown();
    void setFire(Fire* fire) { fire_ = fire; }  // one that is alight runs about instead of fighting
    void setExplosives(ExplosiveSystem* explosives) { explosives_ = explosives; }
    // Something flying that is no bullet: a crate, a rock, a person.
    struct FlyingThing {
        Entity thing = kNoEntity;
        Entity by = kNoEntity;
        float x = 0.0f, y = 0.0f, z = 0.0f, vx = 0.0f, vy = 0.0f, vz = 0.0f;  // metres a step
        int level = 0;
        int age = 0;
        float half = 0.0f;  // half its size
        bool falls = true;  // false: it flies straight, whatever it weighs
    };
    // One rule for every attack that can be seen coming (docs/design/abilities.md "Getting clear"): whoever makes one adds
    // it here each step, and everybody who can see it, friend or foe, tries to be somewhere else.
    const std::vector<GrenadeDanger>& comingBlasts() const { return blasts_; }  // of this step, once it has thought
    const std::vector<FlyingThing>& comingBodies() const { return flying_; }
    void setWarnings(std::function<void(std::vector<GrenadeDanger>&, std::vector<FlyingThing>&)> hook) { warnings_ = std::move(hook); }
    // Traps (F11, docs/design/defense.md): fighters of a side that knows where armed traps are keep their spots off
    // those cells and walk round them. Without it nobody does.
    void setDefense(const DefenseSystem* defense) { defense_ = defense; }
    // Melee (F8, docs/design/melee.md): fighters armed for it charge, the others strike back at
    // enemies in reach. Without it nobody fights in melee.
    void setMelee(MeleeSystem* melee) { melee_ = melee; }
    // Danger-aware paths (docs/design/danger-paths.md, FighterDanger.cpp): every kDangerRebuildSteps `rebuildDanger`
    // redraws each side's shared danger map from the enemy guns its fighters know of, and a gunman's walks to its spot
    // pay for that danger. Without it paths are the shortest.
    void setDanger(DangerMaps* danger) { danger_ = danger; }
    void setThrown(ThrowSystem* thrown) { thrown_ = thrown; }  // a monster with a `grab` takes hold of its prey (thrown-bodies.md)
    void rebuildDanger();
    // The side whose danger `pawn`'s walk goes round: its own when it carries a gun (a melee charge runs straight in).
    FactionId avoidFor(Entity pawn) const;
    // Fog and the rest shorten how far a fighter under the open sky spots enemies (docs/design/weather.md).
    void setWeather(const Weather* weather) { weather_ = weather; }
    // Riding (docs/design/riding.md, FighterRiding.cpp): fighters on a mount or in a vehicle fight from it.
    void setRiding(RidingSystem* riding) { riding_ = riding; }
    // Flight (docs/design/flight.md, FighterFlight.cpp): fighters with wings of their own fight from the air.
    void setFlight(FlightSystem* flight, Rng* rng) {
        flight_ = flight;
        flyRng_ = rng;
    }
    // Wall running (docs/design/wall-running.md, FighterWalls.cpp): a fighter that runs on walls comes over them.
    void setWallRun(WallRunSystem* walls) { walls_ = walls; }
    void setBusy(std::function<bool(Entity)> hook) { busy_ = std::move(hook); }  // whom a move of their own keeps from everything else
    void setGaze(GazeSystem* gaze) { gaze_ = gaze; }
    // Whoever knows a spell that fighters can use by themselves uses it (FighterSpells.cpp).
    void setSpells(AbilitySystem* abilities, SpellSystem* spells, const FrostNovaSystem* nova) {
        abilities_ = abilities;
        spells_ = spells;
        nova_ = nova;
    }
    uint64_t wallRunCount() const { return wallRuns_; }
    // Whether somebody a pawn comes down on goes down under it (def `pounce`).
    void landedOn(Entity pawn, Entity target) { landPounce(pawn, target); }
    // The world seed, for each fighter's own roll of how bold it is (team play).
    void setSeed(uint64_t seed) { seed_ = seed; }
    // How bold `pawn` is, 0 to 1 (team play): side, traits, skill and its own roll.
    float aggression(Entity pawn) const;
    // Team play: friends downed or killed this step shake those near them; enemies downed are called out.
    void noteLosses(const std::vector<Event>& events, size_t from);
    // Counters for tests and simrun: how often each part was taken up.
    uint64_t roleCount(TeamRole role) const { return roleCounts_[static_cast<int>(role)]; }

    // Sprinting now (sneed): running from enemies (routed, falling back, fleeing by its response, heading for shelter) or
    // charging in to melee. The movement speed is times FighterRules sprintSpeedFactor. Never the player's pawn (its keys sprint).
    bool sprinting(Entity pawn) const;
    float sprintFactor() const { return rules_.sprintSpeedFactor; }

    // The pawn's fight response (MeleeSystem keeps it); Attack without melee.
    FightResponse responseOf(Entity pawn) const;
    static bool fleeResponse(FightResponse response);
    // Stealth (docs/design/stealth.md, Stealth.cpp).
    const StealthRules& stealth() const { return stealth_; }
    // A target in the dark is seen from less far. Without it every cell counts as fully lit.
    void setLights(const Lights* lights) { lights_ = lights; }
    // A mission site: once one fighter of a side other than the player's is alerted there, its whole side is, for good.
    void setStaysAlerted(bool stays) { staysAlerted_ = stays; }
    bool staysAlerted() const { return staysAlerted_; }
    // A sound at (x, y) on `level` heard `radius` metres away: fighters in earshot are alerted. Made by an enemy they
    // also learn where it is (`knowsMaker`: a shot or a blow gives its maker away, a blast or a bullet striking doesn't).
    void noise(float x, float y, int level, float radius, Entity maker, bool knowsMaker, const char* why);
    // The noises of this step's events from `from` on: shots, melee blows, bullets striking pawns, blasts.
    void hear(const std::vector<Event>& events, size_t from);
    // The combat hurt hook: a fighter that is hit knows it is under attack, and by whom.
    void struck(Entity victim, Entity attacker);
    // Dev and scenario command (SetAlertCommand): sets how watchful a fighter is.
    bool setAlert(Entity pawn, Alert alert, std::string& error);

    // A pawn's side (kPlayerFaction without a Faction component). Different factions are enemies, except that the
    // player's allies (setAllies) fight on the player's side.
    FactionId factionOf(Entity pawn) const;
    // Allies (docs/design/assault.md "Allies"): factions whose pawns fight alongside the player's. The sim sets them at the
    // start of every step from the factions' goodwill (Relation::Ally), so they need no saving. Sorted, no player id.
    void setAllies(std::vector<FactionId> allies);
    const std::vector<FactionId>& allies() const { return allies_; }
    // The player itself or one of its allies.
    bool alliedWithPlayer(FactionId faction) const;
    // The side a pawn fights on: kPlayerFaction for the player's pawns and its allies', else its faction.
    FactionId sideOf(Entity pawn) const;
    // The side a pawn is on in a fight right now: a mad animal's, a berserk's and a frenzied one's is the wild. `calm`: nobody
    // means it any harm (a calm animal, a prisoner, a visitor, a sleeping machine).
    FactionId fightingSide(Entity pawn, bool& calm) const;
    // Whether fighters on the first one's side would fight the second, a pawn or a turret.
    bool foes(Entity one, Entity other) const;

    // Commands. False, with a reason in plain words, when they can't be done.
    // Drafts a colonist of the player (its job ends, it fights) or lets it go back to work.
    bool draft(Entity pawn, bool drafted, std::string& error);
    // A fighter goes to `cell` and holds there, taking the best cover within holdRadius.
    bool orderMove(Entity pawn, CellPos cell, std::string& error);
    // A fighter shoots `target` whenever it can; kNoEntity lets it choose again. A drafted pawn may be told to attack anyone,
    // its own side too, or a building (sneed 2026-12-05): it walks up and swings at it, or shoots it from where it sees it.
    bool orderAttack(Entity pawn, Entity target, std::string& error);
    // A drafted pawn starts a job the player gave it (DraftOrderCommand, the job already started by the job system): the
    // fighter AI waits until the job ends, then the pawn holds where it is.
    void beginJob(Entity pawn);
    // Dev command until raids (F6): puts a pawn on a side. A pawn of another faction than the
    // player's fights at once and advances on its enemies; back on the player's side it works again.
    bool setFaction(Entity pawn, FactionId faction, std::string& error);

    // F6: the colony alarm calls a colonist up (its job ends; `defending` is set) or sends it back
    // to work, and squads change what their fighters do. `enlist` returns the new fighter, whose
    // first plan is spread over the next planEvery steps like a drafted one's.
    Fighter& enlist(Entity pawn, const char* why);
    void standDown(Entity pawn);
    // Drops the fighter's spot and walk, so it plans again in this step (a new goal or mode).
    void replan(Entity pawn);
    // F10 (FighterRescue.cpp): a fighter of the alarm walks to `patient`, a downed friend, lifts it and carries it
    // to `to`, then fights on. False if it isn't a fighter that can (fighting, not drafted, not rescuing already).
    bool startRescue(Entity pawn, Entity patient, CellPos to);

    // One step for every fighter, in id order: re-plan when due, walk, crouch, step out and shoot.
    // Runs after the job system and before movement.
    void step();

    // Springs at `target` if the pawn's def has `pounce`, the target is in its range on a clear straight line, and the last
    // pounce was long enough ago. Fighters do it by themselves; an animal's chase asks (docs/design/animal-fights.md).
    bool spring(Entity pawn, Entity target);
    // The pounces under way (struct Pounce): each springer moves along its line. Runs after movement.
    void pounceStep();
    // The suicide machines (struct Suicide): an armed one goes off when its fuse runs out, and one killed (a PawnDied in
    // `events` from `from` on, including deaths its own blast causes) goes off where it fell. Runs after pounceStep.
    void suicideStep(const std::vector<Event>& events, size_t from);
    // True while the pawn is in the air of a pounce.
    // Or in one of its own moves (MechMoves.h): either way its plan and its ordinary blows wait.
    bool pouncing(Entity pawn) const;
    // Drops its walk where it stands (a machine beginning a move).
    void holdStill(Entity pawn);

    // Call before a thing is destroyed: drops its path request.
    void forget(Entity thing);
    // After loading a save: checks the fighters' path tickets.
    bool afterLoad(std::string& error);
    // Hashes the fighter components of one thing (Sim::stateHash calls it for every thing).
    void hashThing(Entity e, StateHasher& h) const;

    // Counters for tests and simrun.
    uint64_t plans() const { return plans_; }
    uint64_t jukes() const { return jukes_; }  // melee fighters that stepped aside from a gun aimed at them
    uint64_t sightChecks() const { return sightChecks_; }
    // Shots fired blind into smoke at where a target was last seen.
    uint64_t blindShots() const { return blindShots_; }

    // Cooldown bursts: a fighter's whole store goes in one burst, so each shot after the first asks again whether a
    // friend (or a tame animal) has come into the line to `target`; true holds the rest (CombatSystem::setHoldFire).
    bool friendInLineNow(Entity shooter, Entity target) const;

    // The reach of the gun in its hands, metres; 0 for a melee weapon or fists.
    float weaponRange(Entity pawn) const;

private:
    struct PawnInfo {
        Entity pawn = kNoEntity;
        FactionId faction = kPlayerFaction;
        float x = 0.0f;
        float y = 0.0f;
        int level = 0;
        bool able = false;    // not downed
        bool fighter = false;
        bool animal = false;  // wild animals are nobody's enemy unless ordered or provoked (animal-life.md, N5)
        bool apart = false;   // DevApart: only the others who are too are its enemies
        bool turret = false;  // the colony's turret: an enemy to shoot at, never charged or carried off (fighters.md)
        float speed = 0.0f;   // metres a step it moves at now: its footsteps are heard (stealth.md)
        Stance stance = Stance::Standing;  // as it stands now (prone when downed)
        float lift = 0.0f;    // metres up on its wings
    };
    struct Candidate {
        CellPos cell;
        float score = 0.0f;
        CellPos fireCell;
        Stance fireStance = Stance::Crouching;
        bool canFire = false;
    };

    struct Incoming {
        Entity shot = kNoEntity;
        Entity launcher = kNoEntity;
        float x, y, z, vx, vy, vz;
        int level;
        int age;
        float half = 0.0f;  // half its size: nothing for a bullet
        bool falls = true;
    };

    void plan(Entity pawn, Fighter& f);
    void planGoal(Entity pawn, Fighter& f, const PawnInfo& self);
    void setCourse(Entity pawn, Fighter& f, CellPos at, CellPos goal);
    bool dodge(Entity pawn, Fighter& f);
    bool spellStep(Entity pawn, Fighter& f);
    // Skill tiers (sneed 2026-12-04): a skilled melee fighter closing on a gunman steps aside as the gun is aimed at it.
    bool jukeAim(Entity pawn, Fighter& f);
    bool dive(Entity pawn, Fighter& f);
    // The nearest danger this one knows of and stands in, null if none.
    const GrenadeDanger* dangerAt(Entity pawn, int reaction, bool blows) const;
    bool seesCharge(Entity pawn, const GrenadeDanger& danger) const;
    // The nearest place clear of every danger that it can run straight to. `inTime` false: not before this one goes off.
    bool wayOut(Entity pawn, const GrenadeDanger& threat, float speed, CellPos& best, float& distance, bool& inTime) const;
    bool behindWall(const GrenadeDanger& danger, float x, float y, int level) const;
    void runTo(Entity pawn, CellPos cell, float distance);
    void clearBystanders();
    bool considerThrow(Entity pawn, const Fighter& f);
    void tacticalReload(Entity pawn, const Fighter& f, bool canShoot);
    bool friendReloading(Entity pawn) const;
    void act(Entity pawn, Fighter& f);
    void chooseWeapon(Entity pawn, const Fighter& f);
    void see(Entity pawn, Fighter& f, const PawnInfo& self);
    Entity chooseTarget(Entity pawn, const Fighter& f, const PawnInfo& self) const;
    bool fireOption(Entity pawn, CellPos cell, const PawnInfo& target, float range, float tx, float ty, Candidate& c);
    bool seesFrom(CellPos cell, Stance stance, const PawnInfo& target, FactionId side);
    bool shotClearsGround(Entity pawn, float x, float y, int level, Stance stance, const PawnInfo& target) const;
    bool fireAt(Entity pawn, const PawnInfo& target);
    bool fireBlind(Entity pawn, const Fighter& f, const PawnInfo& target);
    // Whether the fighter takes on turrets: only one with a gun that isn't set on melee.
    bool shootsTurrets(Entity pawn) const;
    bool shootMachine(Entity pawn, Fighter& f, ShotPhase phase);
    MachineFinder machines_;
    // `live`: read everyone's position now rather than at the last plan (a fighter's burst under way).
    bool friendInLine(Entity pawn, float x, float y, int level, Stance stance, const PawnInfo& target, bool live = false) const;
    void walkToSpot(Entity pawn, Fighter& f);
    void stepTo(Entity pawn, CellPos cell);
    void stop(Entity pawn, Fighter& f);
    const PawnInfo* info(Entity pawn) const;
    void aiFocus(Entity pawn, const Fighter& f);
    bool panicked(Entity pawn, const Fighter& f) const;
    bool threatensInMelee(Entity enemy, Entity pawn) const;
    bool attackedByOther(Entity pawn, const Fighter& f) const;
    bool backpedal(Entity pawn, Fighter& f);
    int64_t now() const;
    void planCharge(Entity pawn, Fighter& f, CellPos goal);
    bool meleeAct(Entity pawn, Fighter& f);
    // A hunting monster (Hunter.h, FighterHunt.cpp): its choice of prey, its plan (false: none, it plans like anyone), and
    // whether it is in no mood for a fight just now (stalking or hiding, with nothing at its throat).
    float huntMetres(Entity pawn, const KnownEnemy& known, const PawnInfo& enemy, const PawnInfo& self) const;
    bool huntPlan(Entity pawn, Fighter& f, const PawnInfo& self);
    bool huntHolds(Entity pawn, Fighter& f);
    float huntWhole(Entity pawn) const;
    bool fireBetween(const PawnInfo& self, float x, float y) const;
    // The player's attack order on a building (Fighter::forcedBuilding): walks up and hits it, or shoots it. False once the
    // building is gone (the order ends and the fighter plans as usual).
    bool attackBuilding(Entity pawn, Fighter& f);
    // A melee fighter after a target running off (sneed 2026-12-02): with a clear straight line it runs straight at where
    // the target is about to be, every step, instead of along a path planned to where it was (that ran out under it and it
    // stood while the next was found). True if it is running it down.
    bool runDown(Entity pawn, Fighter& f);
    bool startPounce(Entity pawn, Fighter& f);
    bool startGrab(Entity pawn, Fighter& f);
    void landPounce(Entity pawn, Entity target);
    bool startSuicide(Entity pawn, const Fighter& f);
    void detonate(Entity pawn);
    // Raises the shield at an attack it sees coming, lowers it to attack (docs/design/shields.md).
    void shieldAct(Entity pawn, Fighter& f);
    // FighterRiding.cpp: a fighter on a mount. False when it is on foot (or has just got off): the plan on foot goes on.
    // On its own wings (FighterFlight.cpp): a step of a flyer's fight; false for one that is on its feet and stays there.
    bool flyStep(Entity pawn, Fighter& f);
    // Off its feet on the walls (FighterWalls.cpp): true while they have it.
    bool wallStep(Entity pawn, Fighter& f);
    // One that hurts with a look hangs back and looks (FighterGaze.cpp).
    bool gazeStep(Entity pawn, Fighter& f, Rng& rng);
    void flyFight(Entity pawn, Fighter& f, const Flight& flight, const FlightSpec& spec);
    void flyAbout(Entity pawn, const Flight& flight, const FlightSpec& spec, float x, float y);
    float flyNeed(Entity pawn, const Flight& flight) const;
    bool flyUnseen(Entity pawn, const Fighter& f, const Flight& flight, FlightAttack attack);
    bool flyRound(Entity pawn, const Fighter& f, const Flight& flight, const PawnInfo& target, float height);
    bool flyRest(Entity pawn);
    bool flyArmed(Entity pawn, const FlightSpec& spec) const;
    void flyShoot(Entity pawn, Fighter& f, const PawnInfo& target);
    bool rideStep(Entity pawn, Fighter& f);
    void ridePlan(Entity pawn, Fighter& f);
    bool rideTo(Entity pawn, Fighter& f, CellPos goal, float near);  // by the pathfinder, straight if it can
    void rideRoute(Entity pawn, Fighter& f);                         // the route asked for, once it is found
    void rideCircle(Entity pawn, Fighter& f, float tx, float ty, float range);
    bool rideAway(Entity pawn, Fighter& f);
    void rideShoot(Entity pawn, Fighter& f);
    // Rescue mode (FighterRescue.cpp): lifts the patient once in reach, keeps it with the fighter, lays it down at
    // the end. `endRescue` lays it where the fighter stands (if lifted) and sends the fighter back to Fight.
    void rescueStep(Entity pawn, Fighter& f);
    void endRescue(Entity pawn, Fighter& f, bool laid);
    // Stealth.cpp. `alertTo` changes the state (an event, the surprise delay, raising a mission site); `learnEnemy`
    // adds or refreshes a known enemy, keeping the list in id order; `noticePoint` is something half seen or heard.
    void alertTo(Entity pawn, Fighter& f, Alert to, const char* why, bool viaCall);
    static bool learnEnemy(Fighter& f, const KnownEnemy& k);
    void noticePoint(Entity pawn, Fighter& f, float x, float y, const char* why);
    void calmDown(Entity pawn, Fighter& f);
    bool staysAlert(const Fighter& f) const;
    float noiseOf(DefId def, float fallback) const;
    // FighterTeam.cpp (team play).
    void suppressionStep();
    void chooseRole(Entity pawn, Fighter& f, const PawnInfo& self, const PawnInfo* target, float tx, float ty, float range);
    bool pushReason(Entity pawn, const Fighter& f, const PawnInfo& target, float range) const;
    bool shaken(const Fighter& f, Entity pawn) const;
    void callOut(Entity pawn, Fighter& f, Callout c);
    // Where a melee fighter runs to: the target's cell, or its far side from a friend already at it.
    CellPos chargeGoal(Entity pawn, const PawnInfo& self, CellPos targetCell, float tx, float ty) const;
    // The part's terms in a spot's score (Suppress, Flank, Push).
    struct TeamTerms {
        TeamRole role = TeamRole::None;
        bool hasPin = false;
        float tx = 0.0f, ty = 0.0f;   // the target, as last seen
        CellPos targetCell;
        float pinX = 0.0f, pinY = 0.0f;  // where the friends pinning it shoot from (their middle)
        float selfX = 0.0f, selfY = 0.0f;
        int8_t side = 0;
    };
    TeamTerms teamTerms(Entity pawn, const Fighter& f, const PawnInfo* target, float tx, float ty) const;
    float teamScore(const TeamTerms& t, const Fighter& f, CellPos c, float cx, float cy);

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    JobSystem& jobs_;
    Pathfinder& pathfinder_;
    const DefDatabase& defs_;
    const GameTime& time_;
    FighterRules rules_;
    std::vector<float> range_;  // per def id: the gun's range in metres, 0 if not a gun
    std::vector<FactionId> allies_;  // setAllies: not saved, set every step
    std::vector<PawnInfo> pawns_;  // scratch: every pawn on the map this step, by id
    // Where each pawn is in pawns_, by its entity index (-1: not in it), so `info` needs no search (big-battles.md).
    std::vector<int32_t> slotOf_;
    void clearPawns();
    void indexPawns();
    // More fighters due to plan this step than `plansAtOnce` (an army given one order, a side that saw a friend fall):
    // the ones due longest go now, the others over the next steps. It also keeps them apart from then on.
    void spreadPlans();
    // It asked for the way to its spot and hasn't had it yet: it waits for it before it thinks again. In a crowd the way
    // takes longer to come than a plan, and a fighter that changed its mind each time went to the back of the queue for
    // ever and never moved (a commanded army stood about, 2026-12-22).
    static bool awaitsPath(const Fighter& f) { return f.mode == FightMode::Fight && f.walk == 1; }
    std::vector<std::pair<int64_t, Entity>> due_;  // its scratch
    std::vector<Candidate> candidates_;
    std::vector<CellPos> friendSpots_;   // scratch for one plan
    mutable std::vector<Entity> lineNear_;  // friendInLine's scratch: the pawns near enough a line for its traces
    std::vector<CellPos> shotless_;      // scratch for one plan: spots looked at that have no shot
    // Scratch for sharing what friends know: by entity index, the look that last put it in the list and where it is there.
    std::vector<std::pair<uint32_t, uint32_t>> knownAt_;
    uint32_t knownLook_ = 0;
    mutable std::vector<int> shootersAt_;  // chooseTarget's scratch: by place in pawns_, the friends shooting at it
    mutable std::vector<std::pair<FactionId, bool>> sidesUp_;  // ...and whether a side has anyone standing
    std::vector<float> crowd_;             // plan's scratch: how crowded each cell round the fighter is
    std::vector<uint8_t> takenSpots_;      // ...and whether a friend has it
    std::vector<Entity> order_;
    std::vector<Incoming> incoming_;     // scratch: projectiles in flight this step, by id
    ExplosiveSystem* explosives_ = nullptr;
    Fire* fire_ = nullptr;
    std::vector<FlyingThing> flying_;    // scratch
    std::function<void(std::vector<GrenadeDanger>&, std::vector<FlyingThing>&)> warnings_;
    std::vector<GrenadeDanger> blasts_;  // scratch: grenades about to go off this step, by id
    std::vector<Event>* events_ = nullptr;
    bool peace_ = false;
    MeleeSystem* melee_ = nullptr;
    RidingSystem* riding_ = nullptr;
    FlightSystem* flight_ = nullptr;
    WallRunSystem* walls_ = nullptr;
    GazeSystem* gaze_ = nullptr;
    AbilitySystem* abilities_ = nullptr;
    SpellSystem* spells_ = nullptr;
    const FrostNovaSystem* nova_ = nullptr;
    std::function<bool(Entity)> busy_;
    uint64_t wallRuns_ = 0;
    Rng* flyRng_ = nullptr;
    const DefenseSystem* defense_ = nullptr;
    DangerMaps* danger_ = nullptr;
    ThrowSystem* thrown_ = nullptr;
    std::vector<DangerSource> dangerSources_;  // scratch for one side's rebuild
    uint64_t plans_ = 0;
    uint64_t jukes_ = 0;
    uint64_t sightChecks_ = 0;
    uint64_t blindShots_ = 0;
    const Weather* weather_ = nullptr;
    StealthRules stealth_;
    const Lights* lights_ = nullptr;
    bool staysAlerted_ = false;
    std::vector<float> noise_;           // per def id: the weapon's own `noiseRadius`, 0 for none
    std::vector<KnownEnemy> learned_;    // scratch for one look
    std::vector<Entity> hearers_;        // scratch for one noise
    uint64_t seed_ = 0;
    uint64_t roleCounts_[5] = {};
};

}  // namespace colony
