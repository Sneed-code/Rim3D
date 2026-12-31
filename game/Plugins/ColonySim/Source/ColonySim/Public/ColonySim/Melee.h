#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/FightResponse.h"
#include "ColonySim/HitStop.h"
#include "ColonySim/Parry.h"
#include "ColonySim/Souls.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <utility>

namespace colony {

class CombatSystem;
struct Position;
struct HitFrom;
struct MotionClip;
class HealthSystem;
class Map;
class StateHasher;
class Things;
struct GameTime;

// Melee: fists, teeth and melee weapons. See docs/design/melee.md.
//
// A swing has a wind-up, a hit moment and a recovery, timed in the sim. At the hit moment a strike
// line from the attacker's shoulder is traced against hitboxes (CombatSystem::trace), so reach is
// physical: a target that stepped back or aside is missed. Where the strike goes is fixed a little
// before the hit (`commitSteps`), with only a small wobble of the hand by skill: no hit-chance dice
// (docs/design/real-time-combat.md). Melee skill makes swings faster and harder. A defender that reads
// the swing in time always does the sensible thing: a shield goes up (Fighters), a melee weapon parries
// (until its guard breaks), empty hands sidestep. Damage goes through armor like a bullet's
// (CombatSystem::hitPawn).
//
// Unreal reads `meleePhase`, `meleeTarget`, `meleeStepsLeft` and `blocking` from the snapshot (which
// is why the snapshot includes this header), MeleeSwing and MeleeHit events, and sends MeleeCommand.

enum class MeleePhase : uint8_t {
    Ready,     // nothing to do
    Windup,    // drawing back: the hit comes when stepsLeft reaches 0
    Recovery,  // after the hit (or a blocked strike's stagger): no new swing until it is over
};

enum class MeleeDefense : uint8_t { None, Dodge, Block, Backstep };

// On a pawn once it has swung or been swung at. Every field is saved.
struct Melee {
    MeleePhase phase = MeleePhase::Ready;
    int stepsLeft = 0;           // of the phase
    Entity target = kNoEntity;   // whom the swing is at; none: straight ahead (the player's own swing)
    uint8_t tool = 0;            // index into the tools it swings with (the weapon's or the body's)
    bool weaponTool = false;     // the weapon's tool, not the body's
    bool player = false;         // the player's own swing: straight at the target or ahead, no spread
    bool committed = false;      // where the strike goes is fixed (aim below)
    float aimX = 0.0f;           // world metres, z above sea level
    float aimY = 0.0f;
    float aimZ = 0.0f;
    uint64_t seed = 0;           // the swing's random choices (tool, spread, the defender's reading of it)
    // Defending against one swing.
    Entity threat = kNoEntity;   // the attacker it reacts to
    MeleeDefense defense = MeleeDefense::None;
    int64_t reactAt = 0;         // game second it acts on the swing (sidesteps, or raises its weapon)
    int64_t blockFrom = 0;       // blocking from this game second up to (not including) blockUntil
    int64_t blockUntil = 0;
    bool dodged = false;         // it sidestepped this swing
    // Guard and breath (melee section 2): parries in a row break the guard; a sidestep or its own swing leaves a gap.
    uint8_t guardCount = 0;      // parries in a row, each within guardWindowSteps of the last
    int64_t guardFrom = 0;       // step of its last parry
    int64_t guardBrokenUntil = 0;  // no parrying before this step
    int64_t noDefendUntil = 0;   // no defending at all before this step (after a sidestep, or its own swing)
    // Phase 2 (melee section 3): when it began holding its swing at a raised guard; 0 when not waiting.
    int64_t guardWaitFrom = 0;
    int64_t nextRollAt = 0;      // an AI fighter rolls at most once every aiRollEverySteps
    // Focus and footwork (melee section 4, docs/design/focus.md).
    Entity focus = kNoEntity;    // the pawn it is locked on to: it faces it, and its swings go at its centre
    bool focusPlayer = false;    // the player set it (FocusCommand); else the fighter AI did and keeps it up to date
    bool low = false;            // the swing under way goes down at a body on the ground (Unreal plays a downward blow)
    int8_t circleDir = 1;        // footwork: 1 circles to its left round the target, -1 to its right
    int64_t nextFootworkAt = 0;  // the next footwork choice comes no sooner than this step
    int64_t footworkUntil = 0;   // stepping round or back until this step (the snapshot's `footwork`)
    int64_t engagedAt = 0;       // the step it last swung at an enemy (a fighter fresh from a swing follows one that runs)
    FightResponse response = FightResponse::Attack;  // what it does about enemies (SetFightResponseCommand)
    // Lock-on (melee section 5, docs/design/lock-on.md): the last step the player's pawn saw its focus.
    int64_t focusSeenAt = 0;
    // Tab's round (melee section 6, sneed 2026-11-19): the targets Tab has already given this round, and the step of the
    // last Tab. Tab gives the nearest one not yet given, so it walks out through every enemy instead of swapping two.
    std::vector<Entity> focusTried;
    int64_t focusTriedAt = 0;
    // A finisher (melee section 7, sneed 2026-11-20): a blow at a body on the ground with its own slow move (the spear
    // rammed down, the club smashed, the sword driven into the chest, the knife slammed down), 1 + its index in
    // MeleeRules finishers (0: none); the step it began and its whole length in steps (wind-up and recovery).
    uint8_t finisher = 0;
    int64_t finisherFrom = 0;
    int finisherSteps = 0;
    // Elden Ring style attacks (SoulsRules, docs/design/souls-combat.md; melee section 8).
    SoulsAttack kind = SoulsAttack::None;  // the attack under way, or the last one (None: an old-style swing)
    uint8_t combo = 0;              // its place in its light or heavy chain
    int windupSteps = 0;            // its whole wind-up and recovery, in steps
    int recoverySteps = 0;
    int64_t endedAt = 0;            // the step its last attack's recovery ended (the combo starts over after a while)
    SoulsAttack buffered = SoulsAttack::None;  // a press during an attack: it plays as soon as the combo allows
    Entity bufferedTarget = kNoEntity;
    bool bufferedHold = false;
    bool holding = false;           // a heavy's button is held: it stops at its charge point
    int chargeSteps = -1;           // steps held at the charge point; -1 not yet there, -2 charged and let go
    float chargeRate = 1.0f;        // its clip's rate before it stopped
    int aiChargeFor = 0;            // the fighter AI lets go of a charge after this many steps
    uint8_t aiChain = 0;            // light presses the fighter AI still means to chain
    int64_t stunUntil = 0;          // staggered, guard broken or block-stunned: no attacking, guarding or rolling
    int64_t counterUntil = 0;       // a heavy press before this step is a guard counter
    bool guardStun = false;         // stunUntil is a block's stun: the guard may stay up
    int64_t rollEndsAt = 0;         // the step its last roll ends (an attack right after is a rolling attack)
    // The opening after a chain (sneed 2026-11-28, melee section 9): once an attack's recovery runs out with no next blow
    // pressed, the attacker stays committed until this step: no attack, roll or guard (a press is kept for after).
    int64_t openUntil = 0;
    // sneed 2026-11-28 (melee section 10): no attack starts before this step (a blow that met a guard, or one taken on the
    // guard, adds blockedDelaySteps); a press during the wind-up was too early (`mistimed`: the attack won't chain); no
    // riposte at it before `critImmuneUntil` (it is reeling from one already).
    int64_t attackAfter = 0;
    bool mistimed = false;
    int64_t critImmuneUntil = 0;
    // The running lunge's carry (melee section 11): metres a step the attacker is carried on over its clip, from the speed
    // it ran at, eased toward what it needs to stand right for the blow (souls-combat.md "Running lunges").
    float lungeSpeed = 0.0f;
    // Run through by an impale (a riposte): at this step it comes off the blade and staggers back from where the blow came.
    int64_t impaleStaggerAt = 0;
    float impaleFromX = 0.0f;
    float impaleFromY = 0.0f;
    // The impaler: its thrust held in the body until this step (its clip stopped at the blow), then drawn back at impaleRate.
    int64_t impaleResumeAt = 0;
    float impaleRate = 1.0f;
    // Footwork into a blow and push-back (melee section 12, sneed 2026-11-29): the metres still to carry the attacker
    // forward over its clip and the steps left to do it in; where its attack began (the hit sweeps along the path); the
    // thrust's hidden cooldown. On a body driven back by a blow: the way (unit), the metres left and the steps left.
    float advanceLeft = 0.0f;
    int advanceSteps = 0;
    float startX = 0.0f;
    float startY = 0.0f;
    int64_t thrustReadyAt = 0;
    float shoveX = 0.0f;
    float shoveY = 0.0f;
    float shoveLeft = 0.0f;
    int shoveSteps = 0;
    // Light strings (melee section 13, sneed 2026-12-01): the place of the last light blow in its moveset's light list
    // (string * stringLength + blow) and the step it ended (or began, while under way); -1: none yet.
    int lightCombo = -1;
    int64_t lightAt = 0;
    // Dual wielding (melee section 15, sneed 2026-12-08): this blow is struck with the off-hand weapon (Gear::offhand).
    bool offhandBlow = false;
    // Skill tiers (sneed 2026-12-04, MeleeRules aiTiers): the AI's dodges in its current 30 s window, and when it began.
    int64_t dodgeWindowFrom = 0;
    uint8_t dodgesInWindow = 0;
    // A swing where the player clicked (melee section 16, sneed 2026-12-27; lock-on.md "Swinging where you click"): the
    // way it goes (unit; 0, 0: the way it faces), turned to through the wind-up and fixed with the line; and the same of
    // the press waiting in `buffered`.
    float turnX = 0.0f;
    float turnY = 0.0f;
    float bufferedTurnX = 0.0f;
    float bufferedTurnY = 0.0f;
    float leadUsed = 0.0f;  // metres of extra step already taken to reach where its target will be (soulsLead)
    // The timed parry (melee section 17, sneed 2026-12-29; docs/design/parry.md).
    ParryState parry;
    // Set while a strike of this one's lands that a parry stops but can't answer (steel wind, sneed 2026-12-30): never true
    // from one step to the next, so not saved.
    bool noAnswer = false;
    bool aimed() const { return turnX != 0.0f || turnY != 0.0f; }
};

// A press of the attack buttons (MeleeCommand), Elden Ring style.
struct SoulsPress {
    bool heavy = false;    // the strong attack (Shift + left mouse)
    bool running = false;  // sprinting when pressed
    bool jumping = false;  // in the air when pressed
    bool hold = false;     // the button is held: a heavy charges until MeleeMode::Release
    bool thrust = false;   // the thrust (sneed 2026-11-29: the mouse wheel click)
    float aimX = 0.0f;     // the way the player clicked (unit; 0, 0: none, the way it faces)
    float aimY = 0.0f;
};

// One finisher (MeleeRules `finishers`, ours: RimWorld has none). Keyed by weapon def name or attack style; `move` names
// the drawn motion (Spear, Club, Sword, Knife), `seconds` its whole length and `hitSeconds` when the blow lands, `standOff`
// the metres from the body's centre the attacker steps to, `kneel` whether it goes down on its knees, `bend` the degrees
// it bends over at the waist. `clip` (sneed 2026-11-22: "the whole body as an animation", not arms posed by hand): a
// MotionClips def the whole body plays, its blow landing at `hitSeconds`; with it Unreal draws no hand-made pose, kneel
// or bend, and the weapon simply stays in the hand. A clip finisher starts only within `standOff` + `clipSlack` metres of
// the body (it does not glide the attacker in); further off the weapon's plain low blow plays instead.
struct MeleeFinisher {
    std::string key;
    std::string move;
    std::string clip;
    float clipSlack = 0.45f;
    // When in the clip (its seconds from its start) the blade comes down on the body, if not the clip's own measured
    // hitSeconds: those are mid-swing, the weapon still a metre up (PC round 3, 2026-11-22). 0: the clip's own.
    float clipHitSeconds = 0.0f;
    float seconds = 1.6f;
    float hitSeconds = 1.0f;
    float standOff = 0.6f;
    bool kneel = false;
    float bend = 25.0f;
    // Two blows at the downed (sneed 2026-11-28): a hack that injures, and an impale for the blow that will kill. A hack
    // finisher names its impale in `lethal` (a MeleeRules finishers key): when that impale's blow would take the downed
    // body's torso to 0 it plays instead. An impale (`impale`) goes into the torso, through the chest, and kills; its blow
    // is `damage` times the weapon's. `drawWeapon`: the whole body plays the clip, but Unreal drives the weapon along its
    // `move`'s drawn path (point first into the chest) with the hand kept on it.
    std::string lethal;
    bool impale = false;
    bool drawWeapon = false;
    float damage = 1.0f;
    // Where on a downed body the finisher's place is measured from: this many metres along the body's facing from its
    // spot. A downed person is drawn lying with its pelvis on its spot and its head toward its facing, so an impale
    // stands over the chest (its shoulder above it: a standing stab reaches the ground only from there, PC smoke
    // 2026-11-29), not by the hips. 0: the spot itself.
    float chestAhead = 0.0f;
    // sneed 2026-12-01 ("the zeushammer at the downed: position yourself and aim at a specific body part, accurate, fast and
    // brutal"): the hitbox the blow is aimed at and lands on ("head"; empty: an impale's torso, a hack where the strike
    // meets). Unreal turns the weapon so its head comes down on that part. `sever`: an impale that kills also takes the
    // part off (the zeushammer's head smash knocks the head off).
    std::string aim;
    bool sever = false;
    // How far to the attacker's left its clip's blow lands (metres at its size): it stands that far right of the aim.
    float blowLeft = 0.0f;
};

// A blow that is part of a move of its own (a dash, a whirlwind; Martial.h): it lands by the same rules as any swing (guards,
// parries, dodges, armour, poise), at one body, with its own strength.
struct MoveBlow {
    Entity target = kNoEntity;
    SoulsAttack kind = SoulsAttack::Heavy;  // whose point or edge it is struck with
    float damage = 1.0f;  // times the weapon's
    float poise = 1.0f;   // times the weapon's poise damage
    float guard = 1.0f;   // times the stamina a guard pays for it
    float push = 0.0f;    // times the push of an ordinary blow; 0 when the move pushes by itself (Push.h)
    bool knocks = false;  // a broken stance goes down
    bool noAnswer = false;  // a parry stops it and wins nothing by it
    bool fists = false;     // struck with the body itself, whatever is in the hands
    SoulsSwing swing = SoulsSwing::None;  // how whoever it meets reels, where the move's clip doesn't say
    bool reels = false;     // with a stumble, not only a flinch
    const char* part = nullptr;  // the part it is aimed at (a hitbox's name), if they stand; none: where it meets them
    float stop = 0.0f;      // seconds of hitstop when it lands (HitStop.h); 0 none, whatever the weapon
};

// The numbers (MeleeRules in data/defs/Rules/MeleeRules.json). Ours and sneed's: RimWorld's hit and dodge
// chances are gone (docs/decisions/0010-real-time-combat.md).
// One step of the melee AI by skill (sneed 2026-12-04): amateurs charge and never dodge; trained fighters roll back;
// skilled ones roll aside and fight smarter; experts and masters move well and are hard to hit.
enum class MeleeAiRoll : uint8_t { None, Back, Side, Any };
struct MeleeAiTier {
    int from = 0;                    // Melee skill this tier starts at
    std::string label;
    float defend = 1.0f;             // times defendChanceBySkill, the chance it defends a swing it reads (past its quota)
    bool parry = true;               // parries with a weapon
    MeleeAiRoll roll = MeleeAiRoll::Any;  // which way it rolls out of a blow (None: never)
    bool steps = true;               // also steps back or aside (not only rolls)
    int dodgesPer30s = 0;            // dodges it makes for sure in each window (the swing read in time is dodged)
    int rollEverySteps = 180;        // a roll at most this often
    float footwork = 1.0f;           // times its footwork chance (0: stands and trades blows)
    bool dodgeShots = true;          // steps out of the way of a slow shot (an arrow, a grenade)
    float jukeAim = 0.0f;            // the chance it side-steps a gun aimed at it while it closes in
    bool selfPreservation = true;    // backs off when hurt or outnumbered (false: charges till it drops)
    float reactionFactor = 1.0f;     // times its reaction steps
};

struct MeleeRules {
    int defaultSkill = 4;             // pawns without skills
    float skillSpeed[2] = {0.8f, 1.2f};   // at Melee skill 0 and 20: a swing takes its time divided by this (sneed)
    float skillDamage[2] = {0.8f, 1.2f};  // at Melee skill 0 and 20: damage and armour penetration times this (sneed)
    float aimWobble[2] = {0.12f, 0.03f};  // at Melee skill 0 and 20: metres the hand wobbles off the aimed point
    std::vector<std::pair<std::string, float>> reactionTraitSteps = {{"Nimble", -3.0f}};  // traits that read swings quicker
    int guardBlocks = 3;              // this many parries, each within guardWindowSteps of the last, break the guard
    int guardWindowSteps = 150;
    int guardBreakSteps = 75;         // a broken guard: stagger, and no parrying for this long
    int dodgeRecoverySteps = 30;      // after a sidestep, no defending for this long
    int recoveryNoDefendSteps = 12;   // after its own strike, no defending for this long
    int guardWaitSteps = 60;          // an AI fighter holds its swing at a raised guard facing it for up to this long
    float guardFacingCos = 0.5f;      // a guard faces the attacker when the defender looks within 60 degrees of it
    float rollClearance = 2.0f;       // an AI roll needs this many metres of open ground in its direction
    int aiRollEverySteps = 180;       // and comes at most this often: between rolls it sidesteps (fights don't turn into chases)
    float penetrationPerDamage = 0.015f;  // a tool's armor penetration when it gives none
    std::vector<std::string> chargeTraits = {"Brawler"};
    float bodyReach = 0.85f;          // metres from the pawn's centre that fists, teeth and claws reach
    float animalReachBase = 0.65f;    // an animal's teeth and claws reach this plus animalReachPerRoot times the root of its body size (N5)
    float animalReachPerRoot = 0.4f;
    float defaultWeaponReach = 1.2f;  // a melee weapon not in weaponReach
    float shoulderBelowEye = 0.25f;   // the strike starts this far below the eyes
    float strikeDepth = 0.35f;        // and goes this far past the point it aims at
    float reachUp = 1.7f;             // on the wing, over or under someone by more than this: out of reach (flight.md)
    float reachSlack = 0.1f;          // a swing starts at a target whose centre is this far beyond the reach (its front is in reach)
    float standGround = 1.5f;         // a fighter falling back stands and fights instead when an enemy is this far beyond its reach
    float closeIn = 0.2f;             // a charging fighter walks on until the target is this far inside its reach (0.7 m at least)
    float windupShare = 0.3f;         // of a tool's cooldown spent winding up; the rest is recovery
    int minWindup = 9;
    // sneed 2026-11-23: every melee attack 33% faster (windup, recovery and the clip with them), and a person's bare
    // fists four times faster and weak (quick jabs). Times are multiplied, power too.
    float attackTimeFactor = 1.0f;
    float unarmedTimeFactor = 1.0f;   // a person's (humanlike) own tools: fists and head
    float unarmedPowerFactor = 1.0f;
    int unarmedMinWindup = 9;
    // sneed 2026-11-23 (second batch): fists keep their own pace (unarmedTimeFactor alone, not times attackTimeFactor,
    // so slowing weapons leaves them be), a quick jab (unarmedWindupShare of the swing winds up) and a short pause
    // after each (unarmedGapSteps added to the recovery).
    float unarmedWindupShare = -1.0f;  // below 0: windupShare
    int unarmedGapSteps = 0;
    // sneed 2026-11-25 ("a tiny delay before I can swing after finishing"): the player's next punch may start this many
    // steps before the last one's recovery ends (the fist is already back by then), cutting the rest of it.
    int playerFistChainSteps = 0;
    // sneed 2026-11-24: a blow at a body on the ground (downed or dead: the low blows and the finishers) is quicker,
    // three where two were: its wind-up, recovery and finisher times are multiplied by this.
    float lowTimeFactor = 1.0f;
    // sneed 2026-11-23: the player's swing from standing plays on the whole body, so the feet step into a thrust instead
    // of the chest leaning over planted legs; walking (faster than stepInMaxSpeed, m/s) it stays the arms' over walking
    // legs. With stepInFreesFeet, starting to walk during a standing swing hands it to the upper body there and then.
    // Both off: every player swing is the upper body's, as before (the revert).
    bool playerStepIn = false;
    bool stepInFreesFeet = false;
    float stepInMaxSpeed = 0.6f;
    int commitSteps = 6;              // steps before the hit at which the strike's line is fixed
    float reactionSteps[2] = {9.0f, 3.0f};  // at Melee skill 0 and 20: steps to read a swing
    float reactionJitter = 4.0f;      // plus or minus this, picked per swing
    int blockSteps = 4;               // to raise the weapon
    int blockRecoverySteps = 12;      // the blocker's stagger: no swing of its own meanwhile
    int playerBlockSteps = 20;        // how long the player's block holds
    int playerBlockHoldSteps = 6;     // held: each press while it is up keeps it up this much longer
    // sneed 2026-12-02 ("two hand weapons and all non block weapons: remove the right click block where it holds up the
    // weapon"): false, a melee weapon is never held up to block, by the player or the AI (a raised shield and a person's
    // bare-fist guard still are); only the weapons in guardWeapons still parry.
    bool weaponGuard = true;
    std::vector<std::string> guardWeapons;
    int dodgeHoldSteps = 3;           // a fighter that sidestepped stays put this long after the hit
    float strongPowerShare = 1.15f;   // a swing is strong when its tool's power is this share of the set's mean or more (AN1, ours)
    float arcHalfDegrees = 30.0f;     // a sweeping blow (part C) can meet a pawn this far either side of its aimed line
    int arcRaysPerSide = 2;           // lines traced on each side of the aimed one
    std::vector<std::string> arcDamageTypes = {"Cut", "Slash", "Blunt", "Crush", "Scratch"};  // the sweeping blows
    // Body motion (docs/design/body-motion.md). A person's reach follows this share of their height (arm and weapon:
    // the weapon is the same in anyone's hands, the arm isn't).
    float reachHeightFollow = 0.5f;
    // Attack clips by fighting style, and each melee weapon's style (fists: unarmedStyle). A swing plays one of its
    // style's clips, timed so the clip's blow lands on the sim's hit step; the clip's step forward really moves the body.
    // Clips longer than maxAttackClipSeconds, or whose blow comes later than maxAttackHitSeconds, are left out: fights
    // are fast (sneed).
    std::vector<std::pair<std::string, std::vector<std::string>>> styleAttacks;
    std::vector<std::pair<std::string, std::string>> weaponStyle;
    // Blows at a body on the ground (Melee::low; docs/design/focus.md "Blows at the downed"): clips by style or by weapon
    // def name (a weapon's own list wins): a stab down for knives and spears, an overhead smash for clubs and hammers,
    // a hack for blades and axes. A style with none of them measured swings its usual clips.
    std::vector<std::pair<std::string, std::vector<std::string>>> lowAttacks;
    // Finishers (sneed 2026-11-20): a person's blow at a body on the ground with a weapon listed here (by def name, else
    // its attack style) is a finisher instead of a low clip.
    std::vector<MeleeFinisher> finishers;
    float finisherStepMetres = 0.06f;  // the attacker closes to its finisher's standOff at most this far a step
    // Stepping into place for a blow at a body on the ground (sneed 2026-11-30: "move my pawn into position to hit downed
    // pawns and corpses, the feet move quickly as the strike is made ... it needs to be a set thing that works"). Ours.
    // The attacker's place is beside the body at its strike point (the chest for an impale), on the side it is on,
    // `standOff` (the finisher's, else `lowStandOff`) from it, facing it; it steps there over the start of the wind-up,
    // its legs walking (`downStepLegs`), then the clip plays whole from there, so its blow lands where it always does.
    bool downBeside = true;            // false: on the line it came from (the old place)
    float downStepMax = 1.8f;          // metres: further off, the blow plays where it stands (a finisher: the plain low blow)
    float downStepMetresPerStep = 0.12f;  // the step's pace (3.6 m/s), never under downStepMinSteps
    int downStepMinSteps = 6;
    float downStepShare = 0.7f;        // ...and done by this share of the wind-up
    bool downStepLegs = true;
    float lowStandOff = 0.6f;          // a plain low blow's place (no finisher), metres from the body's spot
    std::string unarmedStyle = "Unarmed";
    float maxAttackClipSeconds = 1.6f;
    float maxAttackHitSeconds = 0.8f;
    float maxAttackTravel = 0.8f;  // metres (for a 1.80 m man): a clip that carries the body further is left out too
    // Focus (sneed, 2026-11-17; docs/design/focus.md). Ours: Dark Souls' lock-on has no numbers to copy.
    float focusRange = 40.0f;         // Tab picks targets this close
    float focusBreakRange = 60.0f;    // a focus further off than this lets go by itself
    float focusFrontCos = 0.5f;       // targets within 60 degrees of where it faces come first...
    float focusBehindFactor = 2.0f;   // ...ones behind count this many times further off
    float aiFocusRange = 8.0f;        // a melee fighter locks on to its target this close (and faces it)
    // Lock-on, Elden Ring style (docs/design/lock-on.md, ours).
    float lockBigBodySize = 2.0f;     // a target this big (a bear and up) is struck at its body part nearest the attacker
    int lockSightLostSteps = 240;     // the player's lock lets go after this long without seeing the target
    float orbitRadialShare = 0.35f;   // a locked-on step with melee mostly sideways (radial part under this share) circles the target
    // Tab and flicks (sneed 2026-11-19, ours): Tab's round starts again after this long without a Tab; a flick takes
    // the nearest enemy on that side within this many degrees of the current one.
    int focusRoundSteps = 150;
    float flickMaxDegrees = 150.0f;
    // Landing blows (sneed 2026-11-19, ours). The player's swing with no lock takes the nearest enemy within this cosine
    // of straight ahead and in reach; a locked target this far past its reach still gets the swing (the player walks on
    // under it). A blow at someone who didn't dodge it follows them to the blow if they moved no more than
    // strikeTrackDegrees off its line (a step aside that wasn't a dodge doesn't make it whiff).
    float assistCos = 0.6f;
    // A swing where the player clicked (sneed 2026-12-27, ours): how fast the body turns to it, and how near that way an
    // enemy must stand (cosine) to be the one struck at: narrower than assistCos, the click has already chosen.
    float aimTurnDegrees = 900.0f;  // a second
    float aimAssistCos = 0.9f;
    float playerReachSlack = 0.6f;
    float corpseReachExtra = 0.6f;  // a lying corpse is long: the player's swing reaches its centre this much further
    float strikeTrackDegrees = 35.0f;
    // Defending (sneed 2026-11-19, ours): a defender that reads a swing in time defends with this chance by Melee skill
    // (0 and 20); with a weapon it parries parryShare of those times, else (and the rest) it gets out of the way: a roll
    // from a heavy blow, else a step back (backstepShare) or aside. The step back goes backstepMetres in backstepSteps.
    float defendChance[2] = {0.35f, 0.85f};
    float parryShare = 0.6f;
    float backstepShare = 0.4f;
    float backstepMetres = 1.3f;
    int backstepSteps = 8;
    // Footwork (sneed: "move around a bit without compromising their ability to attack"; ours). Between its own swings,
    // in reach of its target, a melee fighter steps round it or back out of a blow it can't stop.
    int footworkEverySteps = 24;      // a choice at most this often
    float footworkChance[2] = {0.35f, 0.8f};  // at Melee skill 0 and 20: the chance it moves at a choice
    float footworkTraitBonus = 0.2f;  // and this much more with a footwork trait (Nimble)
    std::vector<std::string> footworkTraits = {"Nimble"};
    float recklessFootwork = 0.5f;    // a reckless side (raiders) moves this share as often: it presses
    float circleMetres = 0.6f;        // a step round the target...
    int circleSteps = 18;             // ...over this many steps (2 m/s)
    float circleFlip = 0.3f;          // the chance it changes the way it circles at a choice
    float backShare = 0.5f;           // of the footwork chance: a step back from a blow it can't stop
    float circleShare = 0.6f;         // of the footwork chance: a step round the enemy
    float backMetres = 0.6f;          // a step back out of reach of a blow it can't stop
    int backSteps = 12;
    float crowdedShare = 0.6f;        // closer than this share of its engage distance it steps back to it
    float lineOfFireRange = 30.0f;    // footwork keeps out of the line of a friend's gun at the target within this range...
    float lineOfFireClearance = 0.8f; // ...by this many metres
    float chaseSeconds = 6.0f;        // a fighter that swung within this long follows a target that runs (whatever its side)
    // Skill tiers for the melee AI (sneed 2026-12-04, docs/design/real-time-combat.md "Skill tiers"): a computer-run
    // person's Melee skill puts it in the last tier whose `from` it reaches; empty: no tiers (the old behaviour).
    std::vector<MeleeAiTier> aiTiers;
    int dodgeWindowSteps = 900;       // the window the dodge quota counts over (30 s)
};

class COLONY_API MeleeSystem {
public:
    // How far a blow of `attacker` drives `victim` back, against the same blow between equals: by their weights
    // (SoulsRules pushWeightMost); 0 when the victim is too big for it to move.
    float pushWeight(Entity attacker, Entity victim) const;
    MeleeSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, const DefDatabase& defs,
                const GameTime& time, uint64_t seed);
    ~MeleeSystem();
    MeleeSystem(const MeleeSystem&) = delete;
    MeleeSystem& operator=(const MeleeSystem&) = delete;

    const MeleeRules& rules() const { return rules_; }
    void setEventLog(std::vector<Event>* events) { events_ = events; }

    // Starts a swing at `target` (a living pawn in reach), or straight ahead if it is kNoEntity and
    // `player` is set. False, with a reason in plain words, if the pawn can't swing now: downed, mid-shot,
    // still swinging or recovering, nothing to hit with, or the target out of reach.
    // `fists` swings the body's own tools even with a weapon in the hands (a social fight, C20).
    bool attack(Entity pawn, Entity target, bool player, std::string* why = nullptr, bool fists = false,
                float aimX = 0.0f, float aimY = 0.0f);
    // Elden Ring style melee (SoulsRules; docs/design/souls-combat.md). On when SoulsRules `enabled`.
    const SoulsRules& souls() const { return souls_; }
    bool soulsOn() const { return souls_.enabled; }
    // Moving while attacking (sneed 2026-12-27, SetCombatOptionsCommand swingMove; lock-on.md). swingWalks: the player is in
    // one of its own grounded weapon attacks and the setting lets it walk there. swingWalk: it wants to walk (dx, dy) this
    // step; as much of it as the attack's phase and weight allow is laid under the clip, and in the wind-up of a swing at
    // nobody the body turns toward the way it walks.
    bool swingWalks(Entity pawn) const;
    void swingWalk(Entity pawn, float dx, float dy);
    // Tests of the melee from before (parries wearing a guard down and the like) switch it off; the game reads it from
    // the data only.
    void setSoulsEnabled(bool on) { souls_.enabled = on; }
    // Tests: a moveset's heavy held at its charge point again (every full moveset swings through since sneed 2026-12-09).
    void setMovesetNoCharge(const std::string& key, bool noCharge) {
        for (SoulsMoveset& m : souls_.movesets) {
            if (m.key == key) m.noCharge = noCharge;
        }
    }
    void setWeaponGuard(bool on) { rules_.weaponGuard = on; }  // tests: the weapon parry (MeleeRules weaponGuard)
    // The pawn swings with a moveset (its weapon or its body has one), so its attacks are light/heavy combos.
    bool hasMoveset(Entity pawn) const;
    // A press: starts the attack its kind and the moment call for (a combo's next blow, a running, jumping, rolling
    // attack or a guard counter), or keeps it for when the attack under way lets it chain. False, with a reason, if
    // it can't: out of stamina, staggered, nothing to swing.
    bool soulsAttack(Entity pawn, Entity target, bool player, const SoulsPress& press, std::string* why = nullptr);
    // Moves of their own (Martial.h). moveBlow: one blow of the weapon in hand at that body, now; false with nothing to strike
    // with. moveClip: the clip the weapon swings with for `kind` (the n-th of its chain), null: none. holdAttacks: no attack
    // of its own for so long, a press meanwhile is kept. moveWarn: whoever can read a blow coming in `steps` does something
    // about it, as with any swing.
    bool moveBlow(Entity pawn, const MoveBlow& blow);
    const MotionClip* moveClip(Entity pawn, SoulsAttack kind, int n = 0) const;
    void holdAttacks(Entity pawn, int steps);
    void moveWarn(Entity attacker, Entity target, int steps);
    void freeAttacks(Entity pawn);  // what holdAttacks put off may come at once: the move was broken off
    // What a blow of the body's own does, before armour; and whether what is in the hands stays there for blows of the fist (`fistWeapon`).
    bool fistBlow(Entity pawn, DefId& type, float& power, float& penetration) const;
    bool fistWeapon(Entity pawn) const;
    void setOwnFacing(std::function<bool(Entity)> hook) { ownFacing_ = std::move(hook); }  // whom a move turns, not their lock
    void setMoveArmour(std::function<bool(Entity)> hook) { moveArmour_ = std::move(hook); }  // whom a move of their own makes hard to stagger
    bool armed(Entity pawn) const;     // a melee weapon in the hands
    bool twoHander(Entity pawn) const;  // that takes both of them
    // The heavy's button let go: a held charge goes on (charged if held long enough).
    bool soulsRelease(Entity pawn);
    // Stamina (absent: full) and its share of the bar; poise's share of its meter.
    float stamina(Entity pawn) const;
    float staminaShare(Entity pawn) const;
    float poiseShare(Entity pawn) const;
    float poiseMax(Entity pawn) const;
    // Takes `points` of stamina (to no less than 0). False, taking none, if it has none left.
    // What spends the stamina, for artificial limbs (addedPart.staminaFactor, artificial-limbs.md): swings by the arms,
    // sprints by the legs, rolls, jumps and climbs by both.
    enum class StaminaUse : uint8_t { Arms, Legs, Body };
    bool spendStamina(Entity pawn, float points, StaminaUse use = StaminaUse::Body);
    // CombatSystem asks before a roll starts (it takes the roll's stamina) and before a guard goes up. With an attack
    // past its cancel point, the attack ends for it.
    bool soulsRollGate(Entity pawn, std::string* why);
    // Where a rolling pawn faces (CombatSystem::setRollFacing): toward its lock-on target (an AI's threat if it has no lock).
    bool rollFacing(Entity pawn, float& x, float& y) const;
    bool soulsGuardGate(Entity pawn, std::string* why);
    // The player walks: an attack past its cancel point ends (true: the feet are free now).
    bool soulsCancel(Entity pawn);
    bool soulsStunned(Entity pawn) const;
    bool counterOpen(Entity pawn) const;
    bool charging(Entity pawn) const;
    SoulsAttack attackKind(Entity pawn) const;
    // Open to a riposte (souls-combat.md "Critical attacks"): reeling from a poise or guard break, still on its feet.
    bool exposed(Entity pawn) const;
    // The critical attack a light press by `pawn` at `target` would be now (Riposte, Backstab, GroundStab), or None.
    SoulsAttack criticalFor(Entity pawn, Entity target) const;
    // Whether a press of `kind` by `pawn` at `target` is an execution (sneed 2026-12-01, SoulsRules execute*): a standing
    // foe in front, in range, whose head or torso has no more left than the blow; the moveset has execution clips.
    bool executionFor(Entity pawn, Entity target, bool player, SoulsAttack kind) const;
    // The pawn is executing someone (its attack under way is an execution): Unreal swings the camera round for it.
    bool executing(Entity pawn) const;
    uint64_t executions() const { return executions_; }
    // The fighter AI's Elden Ring style turn with an enemy in reach (or leap range): true if it did something (an
    // attack, backing off to get its breath). Called by FighterSystem::meleeAct when souls are on.
    bool aiSoulsTurn(Entity pawn, Entity victim);
    // A charging fighter's leap from a few metres off (a running heavy). True if it leapt.
    bool aiLeap(Entity pawn, Entity victim);
    // The running lunge (sneed 2026-11-28; souls-combat.md "Running lunges"): every weapon kind and the bare fists have
    // one. `hasLunge`: the pawn has a running attack's clips (its moveset's, else its weapon kind's lunge). `getsAway`:
    // the target moves away from the pawn faster than lungeFleeSpeed (m/s along the line between them).
    bool hasLunge(Entity pawn) const;
    // The thrust (sneed 2026-11-29): the pawn's weapon (its moveset, else its kind's lungeOnly set) has a Thrust clip.
    bool hasThrust(Entity pawn) const;
    float awaySpeed(Entity pawn, Entity target) const;
    bool runningPace(Entity pawn) const;
    // The fighter AI's lunge at a target getting away (or as it runs in): it goes straight from its run into the blow,
    // never stopping first. True if it lunged.
    bool aiLunge(Entity pawn, Entity victim);

    // Whether the pawn's melee weapon may be held up to block (MeleeRules weaponGuard, guardWeapons), so Unreal asks for
    // a block only when it can happen (sneed 2026-12-06: no "isn't held up to block" warnings).
    bool weaponGuards(Entity pawn) const;
    // The player's block: raises the weapon (or a person's fists) for playerBlockSteps (after blockSteps); sent again
    // while it is up (the button held) it stays up playerBlockHoldSteps longer. Not with a gun in hand.
    bool block(Entity pawn, std::string* why = nullptr);

    // The timed parry (Parry.h, docs/design/parry.md): a press that meets a blow landing in the next `windowSteps`. False,
    // with a reason, if it can't be pressed now. Its numbers can be changed while the game runs.
    bool parry(Entity pawn, std::string* why = nullptr);
    ParryView parryView(Entity pawn) const;
    const ParryRules& parryRules() const { return parry_; }
    bool setParryRule(const std::string& name, double value) { return colony::setParryRule(parry_, name, value); }
    void reloadParryRules(const DefDatabase& defs) { readParryRules(defs, parry_); }
    // Hitstop (HitStop.h, docs/design/hitstop.md): its numbers, and the bodies this step's blows stop (taken once a step).
    const HitStopRules& hitStopRules() const { return hitStop_; }
    bool setHitStopRule(const std::string& name, double value) { return colony::setHitStopRule(hitStop_, name, value); }
    void reloadHitStopRules(const DefDatabase& defs) { readHitStopRules(defs, hitStop_); }
    void takeHolds(std::vector<HitHold>& out) {
        out.clear();
        out.swap(holds_);
    }
    uint64_t parries() const { return parries_; }          // blows stopped
    uint64_t parriesPart() const { return parriesPart_; }  // blows only softened
    uint64_t parryTries() const { return parryTries_; }    // presses

    // Whether the pawn could start a swing now (not winding up or recovering, able).
    bool ready(Entity pawn) const;
    bool winding(Entity pawn) const;
    // The player's standing swing (MeleeRules playerStepIn) carries the whole body; when the player walks during it
    // (`move` metres asked this step) and stepInFreesFeet is on, the swing goes on in the upper body and the feet are the
    // player's again. True if the feet are free (now or already).
    bool freeFeetToWalk(Entity pawn, float move);
    bool blocking(Entity pawn) const;
    // A finisher under way (sneed 2026-11-20): its MeleeRules entry, else null; how far through it is (0 to 1).
    const MeleeFinisher* finisherOf(Entity pawn) const;
    // Where a blow at `body` (struck at `aim`) is struck from (MeleeRules down*): fills the facing for the clip and the
    // shift (forward, right of that facing, metres) that takes the attacker from where it stands to its place by the
    // blow, given the clip's own travel to it. False if that is further than downStepMax.
    bool downPlace(Entity pawn, Entity body, const Position& aim, float standOff, DefId clip, float blowAt, float& faceX, float& faceY,
                   float& shiftF, float& shiftR, float blowLeft = 0.0f) const;
    // Steps over which that shift is made, for a wind-up of `windup` steps.
    int downStepSteps(float shiftF, float shiftR, int windup) const;
    float finisherProgress(Entity pawn) const;
    // The finisher a melee weapon def would use at a body on the ground (1 + its index; 0 none).
    int finisherFor(DefId weapon) const;
    // Whether finisher `finisher` (1 + its MeleeRules index) plays its whole-body clip (sneed 2026-11-22): the clip is
    // named and measured. Unreal then draws no hand-made pose, kneel or bend for it.
    bool finisherPlaysClip(int finisher) const;
    // When in its clip finisher `finisher`'s blow lands (clip seconds from the clip's start): its clipHitSeconds, else the
    // clip's own hitSeconds. 0 if it plays no clip.
    float finisherClipHit(int finisher) const;
    // Whether Unreal drives the weapon along finisher `finisher`'s drawn path: a finisher with no clip, or one marked
    // `drawWeapon` (the impale: the body plays its clip, the blade goes into the chest along the path).
    bool finisherDrawsWeapon(int finisher) const;
    // Whether `pawn`'s impale (its weapon's lethal finisher) would kill the downed `target`: the blow, as the impale
    // strikes it, takes the target's torso to 0 (sneed 2026-11-28: "the impale is when it's calculated the final attack
    // kills them").
    bool impaleKills(Entity pawn, Entity target) const;
    // Still committed after an attack chain ended (the opening, SoulsRules openingSteps).
    bool inOpening(Entity pawn) const;
    // The swing under way (or the last one) uses a strong tool: one whose power is MeleeRules `strongPowerShare`
    // of its set's mean or more (a longsword's cut against its point). Unreal plays a heavy blow for it (AN1).
    bool strongSwing(Entity pawn) const;
    // Metres from the pawn's centre its strike reaches on the ground: its melee weapon's, else its body's.
    float reach(Entity pawn, bool fists = false) const;
    // How far from the target's centre the pawn can start a swing that lands: its reach (which follows its height),
    // plus the part of a big target's body that sticks out towards it (a man's body is already counted), plus the step
    // forward its attack clips take before the blow.
    float engageDistance(Entity pawn, Entity target, bool fists = false) const;
    // How far from its target its first light blow wants to land (docs/design/melee-feet.md "Room for the blow"): the
    // fighter AI starts its blows from no nearer than that. 0 without a moveset.
    float firstBlowRoom(Entity pawn) const;
    // The target's centre is within the pawn's engage distance (plus reachSlack).
    bool inReach(Entity pawn, Entity target, bool fists = false) const;
    // The farthest any target's centre can be and still be inReach (the biggest body any target may have): a crowd
    // fight works it out once and skips everyone farther off without the per-pair lookups.
    float reachBound(Entity pawn, bool fists = false) const;
    // The attack clips a melee weapon def (or a body def's own tools) swings with: its hold style's, the short ones
    // (docs/design/weapon-hold.md, body-motion.md). Empty for a def with no melee tools.
    std::vector<DefId> attackClipsOf(DefId def) const;
    // The clips it swings with at a body on the ground (focus.md); empty: it uses attackClipsOf.
    std::vector<DefId> lowAttackClipsOf(DefId def) const;
    // The fighter AI charges with this pawn: no gun, and a melee weapon in hand or a trait that says
    // so (Brawler). Others only strike back at enemies in reach.
    bool charges(Entity pawn) const;
    int meleeSkill(Entity pawn) const;
    // One full blow of what is in its hands (its hardest-hitting tool, its skill and strength in it), struck in passing rather
    // than as a swing: a flyer's sweep (flight.md). False with nothing in its hands that strikes.
    bool passingBlow(Entity pawn, DefId& type, float& power, float& penetration) const;
    // The melee AI tier of a computer-run person (aiTiers), or nullptr: none (tiers off, an animal, a machine, the player's).
    const MeleeAiTier* aiTier(Entity pawn) const;
    // Melee skill's factors (MeleeRules skillSpeedBySkill, skillDamageBySkill): >1 is faster or harder.
    float swingSpeed(Entity pawn) const;
    float swingDamage(Entity pawn) const;
    // Steps the pawn takes to read a swing at it, before the per-swing jitter: skill and traits (Nimble).
    float reactionSteps(Entity pawn) const;
    // Metres its hand wobbles off the point it aims a swing at.
    float aimWobble(Entity pawn) const;
    // The pawn's guard is broken: it can't parry until it recovers.
    bool guardBroken(Entity pawn) const;
    // `target` holds a raised guard (a shield up, or a parry) facing `pawn`, and its guard isn't broken.
    bool guardedAgainst(Entity target, Entity pawn) const;
    // The fighter AI asks before a swing at `target`: true to hold it, because the target's guard is up and facing it
    // and it has waited less than guardWaitSteps (real-time-combat.md phase 2). Keeps the wait in the pawn's Melee.
    bool holdSwing(Entity pawn, Entity target);

    // Focus (docs/design/focus.md). The player's FocusCommand: lock on to `target`, cycle to the next nearest target
    // (Tab), or let go (F1). False, with a reason, if it can't (no pawn, nothing to lock on to).
    // Next and the flicks (Left, Right) take where the camera looks (viewX, viewY; zero: where the body faces) and
    // `anySide` (also the pawn's own side: the practice range's targets).
    bool focusCommand(Entity pawn, Entity target, FocusMode mode, std::string* why = nullptr, float viewX = 0.0f, float viewY = 0.0f,
                      bool anySide = false);
    // The fighter AI: lock on to `target` (kNoEntity lets go). Never overrides a focus the player set.
    void setAiFocus(Entity pawn, Entity target);
    // The pawn it is locked on to, or kNoEntity.
    Entity focusOf(Entity pawn) const;
    // Which pawns count as enemies of a pawn, for Tab (Sim sets it: factions, mad animals). Unset: any other pawn.
    void setHostile(std::function<bool(Entity, Entity)> hostile) { hostile_ = std::move(hostile); }
    // Turns every pawn locked on to a target within reach of sight to face it (after movement turned it to its walk), so
    // it steps sideways and back facing its enemy. Runs from the combat step.
    void faceFocus();
    // Where a swing at `target` goes (lock-on.md): a big body's part nearest the attacker, a person's head for fists,
    // else its chest (CombatSystem::aimPoint). False when the target can't be aimed at.
    bool focusPoint(Entity attacker, Entity target, bool fists, float& x, float& y, float& z) const;
    // The player's step (dx, dy) while locked on with no gun in hand: a mostly sideways step walks round the focus at
    // the same distance (Elden Ring circling). Leaves it alone otherwise.
    void orbitMove(Entity pawn, float& dx, float& dy) const;
    // The player's swing with no target: its focus if in reach, else a body on the ground before it in reach (the blow
    // goes down at it), else kNoEntity (straight ahead).
    // `aimX`, `aimY` (unit): looked for that way, within aimAssistCos, instead of ahead (a swing where the player clicked).
    Entity playerTarget(Entity pawn, float aimX = 0.0f, float aimY = 0.0f) const;
    // The target is in reach of the player's swing: its reach plus playerReachSlack (the player walks on under it).
    bool inPlayerReach(Entity pawn, Entity target) const;
    // A corpse that can still be cut up lying before the player within reach of its swing (within 60 degrees; a lying
    // body reaches half its length further), nearest first; kNoEntity for none. A swing at nobody with no living one
    // to take it goes down at this one (sneed, 2026-11-22: "melee weapons need to hit corpses if I swing at them").
    Entity corpseAhead(Entity pawn, float aimX = 0.0f, float aimY = 0.0f) const;
    // Who the player's swing may be steered at without a lock (sneed 2026-11-20: "a non-friendly, even neutral"): Sim sets
    // it (another side, a visitor, a wild animal; not its own side, tame animals or prisoners). Unset: hostile ones.
    void setNotFriendly(std::function<bool(Entity, Entity)> notFriendly) { notFriendly_ = std::move(notFriendly); }
    // Blows between these two are pulled before they kill (a bout in the arena, docs/design/arena.md).
    void setPulled(std::function<bool(Entity attacker, Entity victim)> pulled) { pulled_ = std::move(pulled); }
    // Footwork (the fighter AI between swings, in reach of `target`): maybe a step round it, or back out of a blow it
    // can't stop. True if it moved. `reckless`: its side presses (moves less).
    bool footwork(Entity pawn, Entity target, bool reckless);
    // A fighter swung at an enemy within MeleeRules chaseSeconds: it follows one that runs.
    bool engagedRecently(Entity pawn) const;
    // The fight response (SetFightResponseCommand).
    bool setResponse(Entity pawn, FightResponse response, std::string* why = nullptr);
    FightResponse responseOf(Entity pawn) const;

    // One step: defenders act on swings they read, swings wind up, strike and recover. Runs after
    // movement (so strikes see where pawns are now) and before combat.
    void step();

    void hashThing(Entity e, StateHasher& h) const;

    // Counters for tests and simrun.
    uint64_t swings() const { return swings_; }
    uint64_t hits() const { return hits_; }
    // Blows that hurt a building or a tree (docs/design/structure-damage.md).
    uint64_t structureHits() const { return structureHits_; }
    uint64_t corpseSureHits() const { return corpseSureHits_; }  // blows that met a corpse the swing's lines passed over
    uint64_t dodges() const { return dodges_; }
    uint64_t blocks() const { return blocks_; }
    uint64_t armBlocks() const { return armBlocks_; }  // weapon blows taken on a bare forearm held up
    uint64_t guardBreaks() const { return guardBreaks_; }
    // Steps a raised shield held another body off (souls-combat.md "The shield's room"), and ripostes thrown.
    uint64_t shieldPushes() const { return shieldPushes_; }
    uint64_t fightPushes() const { return fightPushes_; }
    // The player's walk: false if going from (fromX, fromY) to (x, y) would come inside the fighting room of someone
    // it is fighting (SoulsRules fightRoom), nearer than it was.
    bool fightRoomClear(Entity pawn, float fromX, float fromY, float x, float y, int level) const;
    uint64_t ripostes() const { return ripostes_; }
    uint64_t impales() const { return impales_; }  // impales struck at the downed (sneed 2026-11-28)
    // Running lunges started, and lunges the fighter AI cut short to run on after a target still getting away.
    uint64_t lunges() const { return lunges_; }
    // Thrusts started, and bodies driven back by a blow (sneed 2026-11-29).
    uint64_t thrusts() const { return thrusts_; }
    uint64_t pushes() const { return pushes_; }
    uint64_t flinches() const { return flinches_; }
    uint64_t strings() const { return strings_; }
    uint64_t stringBlends() const { return stringBlends_; }
    // A moveset's average light blow, seconds at its light pace (sneed 2026-12-02: a heavy lasts twice that).
    float soulsLightSeconds(const SoulsMoveset& ms) const;  // string blows that flowed in from another clip's pose
    uint64_t lungeChases() const { return lungeChases_; }
    uint64_t rolls() const { return rolls_; }
    uint64_t footworks() const { return footworks_; }

private:
    struct Tool {
        std::string label;
        DefId damageType;
        float power = 0.0f;
        int cooldown = 60;  // steps for the whole swing
        int minWindup = 9;  // MeleeRules minWindup (or unarmedMinWindup), times attackTimeFactor
        float windupShare = 0.3f;  // MeleeRules windupShare (or unarmedWindupShare)
        int gapSteps = 0;          // added to the recovery (MeleeRules unarmedGapSteps for fists)
        float penetration = 0.0f;
        float weight = 1.0f;
    };
    struct ToolSet {
        std::vector<Tool> tools;
        float reach = 0.0f;
        float grownReach = 0.0f;         // metres more a grown animal's mouth reaches (`race.reach`), less while it is young
        std::vector<DefId> attackClips;  // MotionClips of its style that are short enough
        std::vector<DefId> lowAttackClips;  // the same for blows at a body on the ground (MeleeRules lowAttacks)
        int finisher = 0;                // 1 + its MeleeRules finishers index (0: none): its blow at a body on the ground
        int finisherLethal = 0;          // 1 + the index of that finisher's impale (its `lethal`), 0 none
        float lunge = 0.0f;              // the least any of them steps forward by its blow (a man's metres)
        int moveset = -1;                // its SoulsRules moveset (index), or -1
        int lungeSet = -1;               // its running lunge's moveset (a lungeOnly one, or its own), or -1
    };

    const ToolSet* toolsOf(Entity pawn, bool& weapon, bool fists = false) const;
    uint8_t impaleTool(const ToolSet& set) const;  // the tool an impale strikes with (its stab, else the hardest-hitting)
    // Souls (Souls.cpp).
    const SoulsMoveset* movesetOf(Entity pawn) const;
    // The moveset an attack of `kind` takes its clips, pace and poise from: the pawn's own moveset, or for a running
    // attack its weapon kind's lunge (lungeOnly). Null: none (the old swing).
    const SoulsMoveset* soulsSetFor(Entity pawn, SoulsAttack kind) const;
    const MotionClip* soulsFirstClip(Entity pawn, SoulsAttack kind) const;
    void soulsLungeCarry(Entity pawn, Melee& m);
    // A running lunge's top speed at `target` (m/s): lungeTopSpeed, or faster than a target running off by lungeCatchSpeed,
    // never over lungeMaxSpeed (sneed 2026-12-02: a player backpedalling at a full run must still be run down).
    float soulsLungeTop(Entity pawn, Entity target) const;
    // Footwork into a blow and push-back (sneed 2026-11-29; souls-combat.md "Advance and push-back").
    void soulsAdvanceCarry(Entity pawn, Melee& m);
    // Moving while attacking: how light an attack is on the feet (1 a light one-hander's, near 0 a sledgehammer's heavy), the
    // share of the wanted pace it lets through now, the share of its recovery after which it can be left (a walk, a roll, a
    // guard), and the longer step to where its target will be at the blow, until the line is fixed.
    float swingLightness(Entity pawn, const Melee& m) const;
    float swingPace(Entity pawn, const Melee& m) const;
    float soulsCancelShare(Entity pawn, const Melee& m) const;
    // How far it may still go at its target: its own step's room, closer to one walking off (he is gone from there by the blow).
    float swingRoom(Entity pawn, const Melee& m) const;
    void soulsLead(Entity pawn, Melee& m);
    void soulsPushBack(Entity attacker, Melee& m, Entity victim);
    void soulsShoves();
    float soulsAdvanceRoom(Entity pawn, const Melee& m) const;
    // How far apart two people's middles are when this pawn's blow under way lands well; 0 with no measured clip.
    float soulsBlowRoom(Entity pawn, const Melee& m) const;
    float soulsWindupSeconds(Entity pawn, SoulsAttack kind, const MotionClip& clip) const;
    bool soulsLowTarget(Entity pawn, Entity target, bool player, float aimX = 0.0f, float aimY = 0.0f) const;
    bool soulsStart(Entity pawn, Entity target, bool player, SoulsAttack kind, bool hold, std::string* why, float aimX = 0.0f,
                    float aimY = 0.0f);
    // A swing where the player clicked: degrees still to turn (to its target, else the way clicked), the wind-up long
    // enough to turn that far before the line is fixed, and one step of the turn.
    float aimedTurnLeft(Entity pawn, Entity target, float aimX, float aimY) const;
    int aimedWindup(Entity pawn, Entity target, float aimX, float aimY) const;
    void turnToAim(Entity pawn, const Melee& m);
    SoulsAttack soulsKindFor(Entity pawn, const Melee* m, const SoulsPress& press) const;
    bool soulsGuard(Entity attacker, const Melee& m, Entity victim, float power, DefId damageType, Event& e);
    void soulsPoise(Entity attacker, const Melee& m, Entity victim, float toolPower, const HitFrom& from, float share = 1.0f);
    SoulsSwing soulsSwingOf(Entity attacker, const Melee& m, Entity victim) const;
    bool soulsReact(Entity attacker, const Melee& m, Entity victim, bool stagger);
    bool soulsStringEnds(Entity pawn, const Melee& m) const;
    int soulsChainAt(Entity pawn, const Melee& m) const;
    void soulsInterrupt(Entity pawn, int steps, bool dropGuard);
    void soulsEnd(Entity pawn, Melee& m);
    float soulsCost(Entity attacker, const Melee& m) const;
    bool soulsStepWindup(Entity pawn, Melee& m);
    void soulsStepRecovery(Entity pawn, Melee& m);
    void soulsStep();
    void soulsShieldRoom();
    void soulsFightRoom();
    bool soulsFightPair(Entity a, Entity b) const;
    float soulsFightRoomFor(Entity a, Entity b) const;
    float bodySizeOf(Entity pawn) const;
    // The parry (Parry.cpp).
    enum class ParryOutcome : uint8_t { None, Clean, Part };
    bool parryOn() const;
    float parryBase(Entity pawn) const;  // the hardest its weapon in hand hits, by its def; 0 without a melee weapon
    bool parryMeets(Entity attacker, const Melee& m, Entity victim, int64_t at) const;
    ParryOutcome parryBlow(Entity attacker, Melee& m, Entity victim, float toolPower, float power, Event& e);
    bool parryPlan(Entity defender, Entity attacker, int stepsToHit, uint64_t seed);
    void parryPress(Entity defender, Melee& d);
    float bodyKg(Entity pawn) const;  // BodyMass.h
    bool humanlike(Entity pawn) const;
    const Tool* toolOf(Entity pawn, const Melee& m) const;
    // The weapon item a blow strikes with: the off-hand one for a dual wielder's off-hand blow, else the one in the hands.
    Entity strikingWeapon(Entity pawn, const Melee& m) const;
    void prepareDefense(Entity defender, Entity attacker, int stepsToHit, uint64_t seed);
    void defend(Entity defender, Melee& d);
    void sidestep(Entity defender, Melee& d);
    bool backstep(Entity defender, Melee& d);
    bool focusNext(Entity pawn, FocusMode mode, float viewX, float viewY, bool anySide, std::string* why);
    bool roll(Entity defender, Melee& d);
    void commit(Entity pawn, Melee& m);
    void followToBlow(Entity pawn, Melee& m);
    void strike(Entity pawn, Melee& m);
    bool arcSwing(DefId damageType) const;
    // A finisher's aim on the low body: its spot, or its chest (chestAhead along its facing).
    Position finisherAim(Entity body, const MeleeFinisher& f) const;
    void face(Entity pawn, float x, float y);
    // A rolling pawn with a target faces it every step of the roll (sneed 2026-12-04, Elden Ring): no turn during the roll
    // and none after it; its path stays the roll's. Every pawn's roll goes through here.
    void steerRoll(Entity pawn, Entity target);
    bool shoulder(Entity pawn, float& x, float& y, float& z) const;
    float swingTimeFactor(Entity pawn) const;
    int64_t now() const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    const DefDatabase& defs_;
    const GameTime& time_;
    uint64_t seed_;
    MeleeRules rules_;
    SoulsRules souls_;
    ParryRules parry_;
    HitStopRules hitStop_;
    std::vector<HitHold> holds_;  // asked for in this step; empty between steps
    float hitStopWeapon(Entity pawn, const Melee& m) const;
    bool hitStopNear(Entity a, Entity b) const;
    void hitStopAfter(Entity pawn, const Melee& m, size_t from);
    std::vector<uint8_t> arcTypes_;  // by DamageTypes DefId value: 1 for a sweeping blow
    int dualSet_ = -1;   // the SoulsRules moveset of the style DualWield (a dual wielder's), or -1
    int dualLunge_ = -1; // and its lungeOnly set (its thrust), or -1
    std::function<bool(Entity)> moveArmour_;
    std::function<bool(Entity)> ownFacing_;
    const MoveBlow* moveBlow_ = nullptr;  // the one being struck, within moveBlow alone
    std::vector<ToolSet> tools_;  // by Things DefId value: a melee weapon's tools, or a pawn def's body tools
    std::vector<Entity> order_;
    std::vector<Event>* events_ = nullptr;
    std::function<bool(Entity, Entity)> hostile_;
    std::function<bool(Entity, Entity)> notFriendly_;
    std::function<bool(Entity, Entity)> pulled_;
    uint64_t swings_ = 0;
    uint64_t hits_ = 0;
    uint64_t structureHits_ = 0;  // blows that hurt a building or a tree
    uint64_t corpseSureHits_ = 0;
    uint64_t dodges_ = 0;
    uint64_t parries_ = 0;
    uint64_t parriesPart_ = 0;
    uint64_t parryTries_ = 0;
    uint64_t blocks_ = 0;
    uint64_t armBlocks_ = 0;
    uint64_t guardBreaks_ = 0;
    // When each shield last pushed somebody (only for telling a new shove from the same one going on: not saved).
    static constexpr int64_t kShoveApartSteps = 30;
    std::unordered_map<Entity, int64_t> shoving_;
    uint64_t shieldPushes_ = 0;
    uint64_t fightPushes_ = 0;
    uint64_t ripostes_ = 0;
    uint64_t executions_ = 0;
    uint64_t impales_ = 0;
    uint64_t lunges_ = 0;
    uint64_t thrusts_ = 0;
    uint64_t pushes_ = 0;
    uint64_t flinches_ = 0;
    uint64_t strings_ = 0;
    uint64_t stringBlends_ = 0;
    uint64_t lungeChases_ = 0;
    uint64_t rolls_ = 0;
    uint64_t footworks_ = 0;
};

}  // namespace colony
