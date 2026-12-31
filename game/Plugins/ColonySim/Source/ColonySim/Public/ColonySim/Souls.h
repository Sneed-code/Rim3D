#pragma once

#include "ColonySim/Api.h"

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class DefDatabase;

// Elden Ring style melee (sneed 2026-11-27, docs/design/souls-combat.md): stamina, poise, light and heavy attacks with
// combos, charged heavies, running, jumping, rolling and guard-counter attacks, a guard that eats stamina and breaks.
// All of it is switched by SoulsRules `enabled` (data/defs/Rules/SoulsRules.json): off, melee is what it was before.
// Stamina and poise are on every pawn that fights in melee, people, animals and big creatures alike; movesets (the
// attack clips per kind) are per weapon kind, so a new weapon or a creature gets its own list of clips and nothing else.

// A pawn's stamina (Elden Ring's green bar). Absent: full. Spent by attacks, rolls and blocked hits; comes back over
// SoulsRules `regenSeconds` when the pawn isn't attacking, rolling or holding up its guard.
struct Stamina {
    float value = 100.0f;
    int64_t lastUse = 0;  // step it last spent any
};

// A pawn's poise meter (Elden Ring's hidden stance). Absent: full. Each melee hit takes its attack's poise damage off;
// at zero the pawn's poise breaks: a stagger that stops what it is doing, or a knockdown (a heavy kind's break, or a
// second break soon after the first), never two knockdowns within `knockdownImmuneSteps`. It refills when it breaks,
// and after `regenSteps` without a hit.
struct PoiseMeter {
    float value = -1.0f;            // below 0: full (its max is worked out from the body)
    int64_t lastHit = 0;            // step it last took poise damage
    int64_t lastBreak = -1000000;   // step its poise last broke
    int64_t knockdownImmuneUntil = 0;
    // sneed 2026-11-28: "when it's 0 it resets and can't drop again for 10 sec": no poise damage before this step.
    int64_t immuneUntil = 0;
};

// The kinds of attack (Elden Ring's R1, R2, charged R2, running R1/R2, jumping R1/R2, rolling R1, guard counter), and
// the critical attacks (sneed 2026-11-27): a riposte through the chest of a foe whose guard or poise just broke, a
// backstab from behind, and a stab down into a foe knocked to the ground.
enum class SoulsAttack : uint8_t {
    Light,
    Heavy,
    Charged,
    Running,
    RunningHeavy,
    Jump,
    JumpHeavy,
    Roll,
    GuardCounter,
    Riposte,
    Backstab,
    GroundStab,
    // sneed 2026-11-29: the mouse wheel click with a melee weapon: a quick, fast lunge forward with the point, a strong
    // attack (-6 poise on a person), 50 stamina, a hidden 2 s cooldown; it drives the target back (thrust* rules).
    Thrust,
    // sneed 2026-12-01 ("a Warhammer 40k Space Marine execution: fast, powerful, brutal"): a blow that would kill a
    // standing foe becomes the weapon's execution: both locked in their clips, the victim stunned on its feet, the camera
    // swung round, the blow to the head (the zeushammer knocks it off). Player only for now (SoulsRules execute*).
    Execution,
    Count,
    None = 255,
};
constexpr size_t kSoulsAttackKinds = static_cast<size_t>(SoulsAttack::Count);
COLONY_API const char* soulsAttackName(SoulsAttack kind);
COLONY_API bool soulsAttackFromName(const std::string& name, SoulsAttack& out);
// A critical attack (riposte, backstab, ground stab): it can't be guarded or dodged and always meets its target.
inline bool soulsCriticalKind(SoulsAttack kind) {
    return kind == SoulsAttack::Riposte || kind == SoulsAttack::Backstab || kind == SoulsAttack::GroundStab ||
           kind == SoulsAttack::Execution;
}

// The way a blow's blade travels, seen from the attacker (sneed 2026-12-01: "pawns struck move back and have animations
// being hit, depending on the type of attack as it staggers, sweep up vs sweep down"): a forehand sweep from the
// attacker's right, a backhand from its left, an overhead coming down, a rising cut, a thrust, a cut at the legs. The
// body it meets reacts to it (SoulsRules flinchClip / staggerClip per swing).
enum class SoulsSwing : uint8_t {
    Forehand,
    Backhand,
    Overhead,
    Rising,
    Thrust,
    Low,
    Count,
    None = 255,
};
constexpr size_t kSoulsSwings = static_cast<size_t>(SoulsSwing::Count);
COLONY_API const char* soulsSwingName(SoulsSwing swing);
COLONY_API bool soulsSwingFromName(const std::string& name, SoulsSwing& out);

// One kind's numbers. Stamina is a share of a 100 point bar (sneed: light 10, heavy 20).
struct SoulsKind {
    float stamina = 10.0f;      // points it costs
    float damage = 1.0f;        // times the weapon's blow
    float poise = 1.0f;         // times the weapon's poise damage
    float speed = 1.0f;         // the clip plays this much faster than its own pace
    bool knockdown = false;     // its poise break knocks down instead of staggering
    bool hyperArmor = false;    // while it winds up, poise damage taken is times SoulsRules hyperArmorTaken
    float maxWarp = 0.8f;       // metres the attacker may be carried in to stand right for the blow (back: warpBack)
    // sneed 2026-11-29 ("all melee attacks now advance you forward ... every light attack is a step forward, a strong
    // attack is two; enemies hit are pushed back the same"): steps (SoulsRules advanceStep metres each) the attacker goes
    // forward over the attack, and steps a person-sized body it meets (landed or blocked) is driven back. 0: neither
    // (the critical attacks keep their own line-up; a running lunge has its own carry, `push` still applies).
    float advance = 0.0f;
    float push = 0.0f;
};

// A weapon kind's (or a creature's) clips per attack kind: MotionClips def names. The light and heavy lists are combo
// chains: each press in a chain plays the next. An empty kind falls back to light (Running, Roll) or heavy (the rest).
struct SoulsMoveset {
    std::string key;                  // the name in SoulsRules `movesets`
    std::vector<std::string> weapons;  // weapon defs that use it (or race defs, for a creature's body)
    std::vector<std::string> styles;   // or every weapon of these hold attack styles
    // A lungeOnly set by style only for weapons of this lunge class (sneed 2026-12-08): "Blunt" (its hardest-hitting
    // tool blunt, or a polearm) or "Sharp"; empty for all.
    std::string lungeClass;
    std::array<std::vector<std::string>, kSoulsAttackKinds> clips;
    float speed = 1.0f;               // the whole moveset's pace
    float weaponPoise = 12.0f;        // poise damage of a light hit
    // Only its running attack (sneed 2026-11-28, "lunging attack while running, all weapons"): a weapon kind still on the
    // old swing (clubs, two-handers, the spear, fists) gets its running lunge from here and keeps the old swing for the
    // rest. `unarmed`: it is the bare fists' (a person's body, no weapon in hand).
    bool lungeOnly = false;
    bool unarmed = false;
    // sneed 2026-11-28 ("for this weapon attacks don't move us forward for now, we can move as we want"): the player's
    // grounded attacks (light, heavy, charged, roll, guard counter) carry nobody in and leave the feet to the keys: the
    // clip plays where the body stands and walking goes on under it (drawn on the upper body once it walks).
    bool playerStaysPut = false;
    // sneed 2026-12-01 ("fix the zeushammer's strong attack, it holds it mid air"): a held heavy never stops at its charge
    // point; it plays straight through (no charged heavy for this moveset).
    bool noCharge = false;
    // Light strings (sneed 2026-12-01, the Witcher's fast attacks: "combos work in 3s with delays but attacks vary for
    // subsequent combos"): the light clips are strings of stringLength blows. A press during a blow chains the next of
    // its string; after a string's last blow the chain stops, the recovery plays out and the attacker waits
    // stringPauseSteps (the delay) before the next press, which starts the next string; stringResetSteps after the last
    // light blow ended with no press, the strings start over from the first. 0: the old way (the list goes round).
    int stringLength = 0;
    int stringPauseSteps = 0;
    int stringResetSteps = 90;
    // Its light blows' own footwork and pace (sneed: "note how it thrusts forward and the speed, this is key"): each
    // light blow carries the body lightAdvance steps (SoulsRules advanceStep; below 0 the kind's own), and plays
    // lightSpeed times faster on top of the moveset's speed.
    float lightAdvance = -1.0f;
    float lightSpeed = 1.0f;
    // How far beyond the hands its blows land (a spear's point is well ahead of them); below 0 SoulsRules blowRoom.
    float blowRoom = -1.0f;
    // Its blows' push on the body they meet, times the kind's (a fist drives nobody back as far as a sword).
    float push = 1.0f;
    // Moving while attacking: how much of it this weapon allows (SoulsRules move*; ours).
    float moveShare = 1.0f;
    // The last blow of a string drives back this many times as far, out of the way of a weapon held out in the stance.
    float stringLastPush = 1.0f;
    // sneed 2026-12-02 ("there's a full motion of attack then it seamlessly moves into the next strike, which takes time
    // and adds to delay"): a string's next blow starts this share of the way into the last blow's recovery (1: only once
    // its follow-through has played to the end; below 0: SoulsRules chainShare). Blows cut from one long clip then play
    // as that one clip, unbroken. A next blow whose clip doesn't carry on from where the last one ended (another
    // animation, or not its next stretch) takes stringBlendSteps longer to wind up: the swing flows from one pose into the
    // other instead of snapping.
    float stringChainShare = -1.0f;
    int stringBlendSteps = 0;
    // The last blow of a light string hits this many times as hard (sneed 2026-12-07: the one-handed combo's final blow
    // does 50% more); 1 for none.
    float stringLastDamage = 1.0f;
    // sneed 2026-12-02 ("a strong attack takes x2 as long to do as a quick attack"): above 0, a heavy lasts this many
    // times the moveset's average light blow (its clip played at whatever pace makes it so).
    float heavyVsLight = 0.0f;
    // sneed 2026-12-09 (strong attacks: a 0.3-0.4 s pull back, then a fast swipe): above 0, a heavy's clip plays at this
    // pace whatever the moveset's speed and heavyVsLight (the hand-keyed heavies are timed in real seconds).
    float heavyPace = 0.0f;
};

// The numbers (Rules/SoulsRules). Elden Ring's where it has them (as players measured them), sneed's where he set
// them (the stamina bar), else ours.
struct SoulsRules {
    bool enabled = false;
    // Stamina (sneed 2026-11-27): a 100 bar; light 10, heavy 20, a blocked hit half its attack's cost, a roll 30; it
    // refills over 2 s of no use; holding up a guard stops it refilling (for now). An action needs more than 0 left.
    float staminaMax = 100.0f;
    float regenSeconds = 2.0f;
    int regenDelaySteps = 0;          // steps after a use before it starts refilling
    float rollCost = 30.0f;
    float blockShare = 0.5f;
    float guardHoldDrainPerSecond = 0.0f;  // a raised guard's own drain (0: it only stops the refill)
    float unarmedCost = 5.0f;         // a person's punch
    float animalCost = 10.0f;         // an animal's or a creature's bite or claw, by default
    // Poise. A person's is `personPoise`; an animal's scales with its body size.
    float personPoise = 30.0f;
    float poisePerBodySize = 30.0f;
    float minPoise = 10.0f;
    float noKnockdownBodySize = 2.5f;  // a body this big only staggers
    int poiseRegenSteps = 900;        // Elden Ring: poise refills 30 s after the last hit
    int knockdownImmuneSteps = 300;   // no second knockdown sooner (sneed: knockdowns can't be chained)
    int doubleBreakSteps = 150;       // a second break this soon after the first knocks down
    int staggerSteps = 30;            // a stagger (after a riposte, a guard break's own reel is guardBreakSteps)
    // sneed 2026-11-28: a poise break leaves the victim reeling this long (open to a riposte: the impale), and its poise
    // can't be broken again for poiseImmuneSteps (10 s).
    int postureBreakSteps = 60;
    int poiseImmuneSteps = 300;
    float hyperArmorTaken = 0.5f;     // poise damage taken while a hyper-armoured attack winds up
    float animalPoisePerPower = 0.8f;  // a creature's poise damage per point of its tool's power (no moveset)
    // Combos and canceling, as shares of the attack's recovery (the part of its clip after the blow).
    float chainShare = 0.3f;          // the next attack of the combo can start this far into the recovery
    float cancelShare = 0.55f;        // a roll, a step or a raised guard can cut it short from here on
    // Moving while attacking, "slow" (sneed 2026-12-27; lock-on.md; ours): shares of the pace the player asks for. The wind-up's;
    // the recovery's right after the hit and where it can be left; that point (cancelShare's place for the lightest attack); a
    // strong attack's part of all of them; how fast a swing at nobody turns the way the player walks, degrees a second. And
    // with slow and free, the longer step after a target walking away: metres at most, and how fast (m/s).
    float moveWindup = 0.4f;
    float moveRecoveryFrom = 0.1f;
    float moveRecoveryTo = 0.5f;
    float moveCancelShare = 0.55f;
    float moveHeavy = 0.5f;
    float moveTurnDegrees = 240.0f;
    float leadMost = 0.8f;
    float leadSpeed = 3.0f;
    float leadCloser = 0.4f;  // and how far inside the attack's room it may come to one on his way out of it
    int comboResetSteps = 12;         // the combo starts over this long after an attack ended
    int rollAttackSteps = 15;         // an attack this soon after a roll is a rolling attack
    // The opening (sneed 2026-11-28: "fast attacks and quick follow ups, but a slight delay after you stop attacking that
    // gives an opening"): when an attack's recovery runs out and no next blow was pressed, the attacker is still
    // committed this many steps (no attack, roll or guard).
    int openingSteps = 10;
    // sneed 2026-11-28: "if an enemy hits a block (or I do) it adds .15 sec delay to the next attack", both sides.
    int blockedDelaySteps = 5;
    // sneed 2026-11-28: "combat has to be more tactical where I time attacks right than spam click". A press during an
    // attack's wind-up is too early: it is dropped, and the attack won't chain (its recovery plays out, then the opening).
    // A press from the blow on is kept and chains.
    bool earlyPressBreaksChain = true;
    // The shield's room (sneed 2026-11-28: "the shield can clip the enemy, make sure there's a barrier when you hold it
    // up"): a raised shield keeps any other body in front of it this many metres off, centre to centre (plus a big body's
    // extra girth), pushing the two apart by at most shieldPushPerStep metres a step so nothing jumps.
    float shieldRoom = 0.8f;
    float shieldPushPerStep = 0.03f;
    // Fighting room (PC recording 2026-11-29: the two fighters stood 0.4-0.9 m apart, hips inside each other, and the
    // camera swung round as they crossed): two fighters engaged with each other keep at least fightRoom metres between
    // centres (plus a big body's girth). The one that isn't the player is eased off by at most fightPushPerStep a step;
    // the player's own walk stops at that distance (fightRoomClear). Critical attacks (the impale, a backstab, a stab at
    // one on the ground) and finishers go in closer.
    float fightRoom = 0.9f;
    // A blow is struck with the weapon, not with the fists inside the body (docs/design/melee-feet.md "Room for the blow"):
    // an attacker steps in until the struck body is this far beyond where its clip has the hands at the hit, never nearer
    // than its room and never past its reach (less idealInset).
    float blowRoom = 0.45f;
    // A body staggered by a blow that leaves the weapon lying low before the attacker reels back clear of it: this far
    // beyond its room (its own feet), in strides at most pushClearMost times as long.
    float pushClearRoom = 0.5f;
    float pushClearMost = 1.4f;
    float fightPushPerStep = 0.025f;
    // Charging a heavy (holding the button): it holds at chargeShare of its wind-up, for up to maxChargeSteps; held
    // at least minChargeSteps it is a charged heavy.
    float chargeShare = 0.55f;
    int minChargeSteps = 12;
    int maxChargeSteps = 30;
    // The guard. A raised shield takes a frontal blow for `shieldNegation` of its damage, a weapon for
    // `weaponNegation`; the blocker loses the attack's cost times blockShare in stamina, and with too little its guard
    // breaks (the guard drops, guardBreakSteps of stagger). A blocked hit stuns the blocker for blockStunSteps, and
    // opens a guard counter (a heavy press) for counterSteps.
    float shieldNegation = 1.0f;
    float weaponNegation = 0.6f;
    float guardCos = 0.25f;           // a guard covers blows within about 75 degrees of straight ahead
    int guardBreakSteps = 45;
    int blockStunSteps = 10;
    int counterSteps = 30;
    // Critical attacks (Elden Ring: a light attack at a foe whose stance or guard just broke is a riposte, one from
    // behind a backstab; both lock the two together and throw the victim to the ground, 2.5 to 4 times a normal blow).
    // A riposte needs the victim stunned by a poise or guard break, in front within criticalRange metres; a backstab
    // needs the attacker within backstabRange metres behind (the victim's facing and the way to the attacker at a cosine
    // under backstabCos). The victim is held for the wind-up and criticalHoldSteps after, then knocked down.
    float criticalRange = 1.8f;
    float backstabRange = 1.5f;
    float backstabCos = -0.6f;        // about 53 degrees either side of straight behind
    int criticalHoldSteps = 12;
    // The impale (a riposte, sneed 2026-11-28 "the target stunned as you do it, then staggering"): run through, the victim
    // stands stunned on the blade this long (a recoil), and only then reels back off it.
    int impaleHoldSteps = 12;
    float impaleStandOff = 0.65f;  // the impaler is carried in to this far off the victim at the blow, centre to centre
    float criticalKnockdown = 6.0f;   // the knockdown's force (CombatSystem::knockDown's push)
    float guardBreakPoise = 2.0f;     // a guard break takes this share of the blocker's poise on top
    // Lining up the blow (Elden Ring's tracking): the attacker turns to its target until `trackShare` of the wind-up,
    // and is carried in or back to stand `idealInset` metres inside its reach at the blow.
    float trackShare = 0.85f;
    float idealInset = 0.4f;
    float warpBack = 0.3f;
    // The fighter AI (ours).
    float aiStaminaFloor = 25.0f;     // below this it backs off and lets its bar refill
    int aiComboMax[2] = {1, 3};       // light presses in a row at Melee skill 0 and 20
    float aiHeavyChance = 0.25f;
    float aiHeavyVsGuard = 0.6f;      // heavy against a raised guard (it eats stamina)
    float aiChargeChance = 0.35f;     // a heavy that is charged (when the target is open)
    float aiLeapMin = 2.6f;           // a charging fighter leaps in with a running heavy from this far...
    float aiLeapMax = 4.2f;           // ...to this far
    float aiLeapChance = 0.02f;       // per step it is in that band
    float aiGuardChance = 0.7f;       // a shield-bearer raises its guard against a swing at it
    float aiCounterChance = 0.6f;     // and counters after a block
    // The running lunge (sneed 2026-11-28: "enemies chasing you never melee you, they stop before attacking; make it so
    // they run into you, a lunging attack while running, they don't stop running until you do"). A Running attack keeps
    // the speed the attacker ran at and tracks where its target is now through the wind-up: carried on at up to
    // lungeTopSpeed (m/s) over the clip's own step, easing by at most lungeAccel (m/s each second) so it never stops dead
    // or jerks, until it stands right for the blow; after the blow it slows the same way.
    float lungeTopSpeed = 6.0f;
    float lungeAccel = 14.0f;
    // It brakes this hard into the blow (m/s^2): at lungeAccel the last steps crept up and the blow fell short.
    float lungeBrake = 24.0f;
    float lungeStop = 40.0f;  // and this hard at most, pressed too near to have the room
    // At a target running off (sneed 2026-12-02: "they are to keep running into me as I run backwards"), the lunge goes up
    // to lungeCatchSpeed faster than the target, at most lungeMaxSpeed (a sprint), and keeps pace with it after the line is
    // fixed, so the blow lands on a backpedalling player instead of falling short.
    float lungeCatchSpeed = 2.5f;
    float lungeMaxSpeed = 10.0f;
    // The fighter AI lets go of a standing blow still being wound up (and cuts any blow's follow-through after
    // lungeChaseShare) once its target runs off faster than lungeRunSpeed and is this far past its reach (metres).
    float aiDropWindupBeyond = 1.0f;
    // A target moving away faster than this (m/s) is getting away; an attacker faster than lungeRunSpeed is running.
    float lungeFleeSpeed = 0.8f;
    float lungeRunSpeed = 2.4f;
    // The fighter AI lunges at a target that is getting away (or when it runs in) from no further than its reach, the
    // clip's step, the carry it can make in the wind-up (aiLungeCarryShare of lungeTopSpeed) and the target's lead.
    float aiLungeCarryShare = 0.7f;
    // A lunge whose target is still getting away after the blow: the fighter AI ends its recovery from this share on
    // and runs on after it (no standing about, no opening).
    float lungeChaseShare = 0.35f;
    int aiLungeGapSteps = 20;         // the fighter AI's next lunge no sooner after the last one ended
    // Footwork into a blow and push-back (sneed 2026-11-29, souls-combat.md "Advance and push-back"). One step is
    // advanceStep metres; a kind's `advance` steps are laid over its clip's own step (the clip's feet step, the rest is
    // carried) from the start of the wind-up until advanceShare of the recovery, never closer to a standing body than its
    // fighting room (a bigger body stops it there: no clipping into it), never into a wall or a trunk. Nothing is
    // advanced at a body on the ground, a corpse or a tree; a swing at nothing still steps.
    float advanceStep = 0.6f;
    // Footwork on planted feet (docs/design/melee-feet.md): a step added to a blow, or a body driven back by one, keeps the
    // clip's whole body, and the drawing side holds each planted foot and steps it. False: walking legs under the clip's
    // upper body, as before. A running lunge always keeps its run.
    bool plantedFootwork = true;
    float advanceShare = 0.4f;
    // A body hit (or whose guard was hit) is driven back the kind's `push` steps over shoveSteps, eased, if its body size
    // is at most pushMaxBodySize (a person or something of a person's size); a bigger one doesn't move.
    float pushMaxBodySize = 1.6f;
    int shoveSteps = 9;
    // By weight (docs/design/insect-motion.md "Hits"): the push times the root of the attacker's weight over the struck one's
    // (kg), at most this many times more or less; near equals keep it as it is. One at least pushBigRatio times as heavy
    // moves a body over pushMaxBodySize too.
    float pushWeightMost = 1.8f;
    float pushBigRatio = 2.0f;
    // The thrust: the attacker lunges up to thrustLunge metres (its clip's own step included) toward its target, stopping
    // thrustRoom off it. It drives the target back thrustPushBase metres plus thrustPushPerMetre for each metre the lunge
    // closed (at most thrustPushMax). Closed less than thrustDragFrom (it started close): a quick shove that throws the
    // body back; from further: the body is carried back with the attacker over thrustDragSteps, then staggers.
    float thrustLunge = 2.2f;
    float thrustRoom = 0.7f;
    float thrustPushBase = 0.8f;
    float thrustPushPerMetre = 0.3f;
    float thrustPushMax = 1.6f;
    float thrustDragFrom = 0.6f;
    int thrustDragSteps = 12;
    int thrustCooldownSteps = 60;     // hidden for now (sneed: 2 s)
    // The hit as the body moves (sneed 2026-11-29: "make sure the attack hits as you move, a larger area, more organic"):
    // an attack that carries its body also strikes from where the body was through the wind-up (the swing sweeps along the
    // path), and a sweeping blow's arc is moveArcHalfDegrees wide either side instead of MeleeRules arcHalfDegrees.
    float moveArcHalfDegrees = 70.0f;
    // The execution (sneed 2026-12-01). A press (light, heavy, running, rolling or a guard counter) at a standing foe
    // whose blow would kill it (its head's or torso's hit points left at most the blow: the weapon, quality, skill,
    // traits and the kind's damage, armour not counted) is the moveset's execution when it has one: the foe is within
    // executeRange metres, in front (the attacker's facing and the way to it at a cosine over executeFrontCos), not
    // bigger than executeMaxBodySize, not the protagonist, and (executePlayerOnly) the attacker is the player. Of the
    // moveset's execution clips the one whose blow lands nearest executeStandOff metres from the victim's centre is
    // played; the attacker is carried in (at most executeMaxIn) or back (executeMaxBack) to stand there at the blow and
    // the rest of the gap is closed by the victim stumbling toward it (at most executeVictimPull). The victim is held
    // through the wind-up and executeHoldSteps after, stunned on its feet in executeVictimClip. The blow always lands, on
    // the head, can't be guarded or dodged, and kills; `executeSevers` takes the head off.
    float executeRange = 3.8f;
    float executeFrontCos = 0.5f;
    float executeMaxBodySize = 1.6f;
    bool executePlayerOnly = true;
    float executeStandOff = 1.15f;
    float executeMaxIn = 0.8f;
    float executeMaxBack = 0.6f;
    float executeVictimPull = 0.7f;
    int executeHoldSteps = 20;
    std::string executeVictimClip = "Motion_Executed";
    bool executeSevers = true;
    // Hit reactions by swing (sneed 2026-12-01). A blow that lands on a standing body that keeps its poise plays the
    // swing's flinch (whole reaction, over legs that walk the push-back) and stuns it flinchStunSteps (its attack under
    // way is cut, unless it is in a hyper-armoured wind-up: then only the push); a poise break plays the swing's stagger.
    // Only for a blow from in front (the way to the attacker at a cosine of at least flinchFrontCos with the victim's
    // facing); from the side or behind, or an untagged swing, the reactions by the way the body is thrown, as before. A
    // clip's swing is its `clipSwings` entry, else its attack kind's `kindSwings`.
    bool swingReactions = true;
    int flinchStunSteps = 12;
    float flinchFrontCos = 0.3f;
    std::array<std::string, kSoulsSwings> flinchClip{};
    std::array<std::string, kSoulsSwings> staggerClip{};
    std::vector<std::pair<std::string, SoulsSwing>> clipSwings;
    std::array<SoulsSwing, kSoulsAttackKinds> kindSwing{};
    std::array<SoulsKind, kSoulsAttackKinds> kinds{};
    std::vector<SoulsMoveset> movesets;
};

COLONY_API void soulsReadRules(const DefDatabase& defs, SoulsRules& rules);

}  // namespace colony
