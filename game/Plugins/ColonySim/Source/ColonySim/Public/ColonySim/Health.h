#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Random.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class TalentSystem;
class StateHasher;
class HealthModel;
class MoodSystem;
class Things;
class TraitBook;

// Health of pawns: a body of parts from the Bodies defs, injuries on parts, bleeding, pain,
// downed and death, slow natural healing. See docs/design/health.md.
//
// Unreal does not include this header: it reads `downed` and `dead` from the snapshot, health
// events from the event list, and a full report from Sim::healthReport.

// Where a pawn is resting, which speeds up healing (HealthRules.restHealBonusPerDay). Whatever
// puts a pawn in a bed sets it (C4/C7); the default is the ground.
enum class RestKind : uint8_t { Ground, Bed, HospitalBed };

enum class DeathCause : uint8_t {
    None,
    BloodLoss,      // blood loss reached its lethal severity
    VitalPartLost,  // a part with `lethalIfDestroyed` was destroyed (torso, head, brain, heart...)
    VitalCapacity,  // a capacity with `lethalAtZero` fell to zero (breathing, blood pumping...)
    Starvation,     // malnutrition reached its lethal severity (Needs.h)
    Hypothermia,    // an Environment hediff reached its lethal severity (Temperature.h)
    Heatstroke,
    Environment,    // any other Environment hediff
    Slaughtered,    // a colonist killed a tame animal (Husbandry.h)
    Disease,        // a disease reached its lethal severity (H2, docs/design/diseases.md)
    Surgery,        // an operation went wrong (Surgery.h)
    Executed,       // a warden executed a prisoner (Prisoners.h)
    Overdose,       // the Overdose hediff reached its lethal severity (Drugs.h)
    Withdrawal,     // a withdrawal hediff did (luciferium)
    Wounds,         // the protagonist's hit points ran out (body zones, docs/design/body-health.md)
    PutToDeath      // finished where it lay (Executions.h); its cry comes with the Execution event
};

COLONY_API const char* deathCauseName(DeathCause cause);

// One injury: hit points of damage on a body part. Part index is the position in the Bodies def,
// depth-first, torso 0.
struct Injury {
    uint16_t part = 0;
    DefId hediff;             // Hediffs def: Cut, Gunshot, Bruise...
    float severity = 0.0f;    // hit points lost on the part
    float tendQuality = -1.0f;  // below 0: untended. A tended injury stops bleeding and heals faster
    float peak = 0.0f;          // the most severity it has had; set when healing starts (H1: scars)
    int64_t infectAt = -1;      // game second the wound turns infected (H2); below 0: it won't. Tending can take it away
    bool tended() const { return tendQuality >= 0.0f; }
};

// An artificial part fitted to the body (task H3, docs/design/surgery.md): a Hediffs def of class AddedPart (peg leg, bionic
// arm...) on a body part. It stands for the whole part and everything under it, with its own efficiency instead of the
// natural one (damage on the part still lowers it).
struct AddedPart {
    uint16_t part = 0;
    DefId hediff;
};

// The tiers of an artificial whole arm or leg (sneed 2026-12-04, docs/design/artificial-limbs.md): `addedPart.limbTier` of its
// Hediffs def. The number is what the snapshot gives Unreal (which draws each its own way).
enum class LimbTier : uint8_t { None, Wooden, Prosthetic, Mechanical, Bionic, Archotech };

// The four whole limbs, in the order the snapshot lists them.
enum LimbSlot : uint8_t { kLimbLeftArm, kLimbRightArm, kLimbLeftLeg, kLimbRightLeg, kLimbSlots };

// A damaged artificial part a crafter can repair (HealthSystem::repairable).
struct LimbRepair {
    int part = -1;          // the body part the artificial part is fitted on
    float damage = 0.0f;    // hit points it has lost
    float maxHp = 0.0f;
};

// An artificial part taken off a dead body (HealthSystem::takeArtificialParts): the item it goes back to, and the share of
// its hit points it still had.
struct TakenPart {
    DefId item;
    float hpShare = 1.0f;
};

// What a body part is, for surgery (HealthSystem::partCondition).
enum class PartCondition : uint8_t {
    Whole,    // there, with or without wounds
    Missing,  // lost; a prosthetic can be fitted here
    Under,    // under a lost part
    Covered,  // under a fitted artificial part, which stands for it
    Fitted    // an artificial part is on it
};

// A severity-based illness from the surroundings (hypothermia, heatstroke...): a Hediffs def of class
// Environment, which has stages with capacity offsets like blood loss. TemperatureSystem moves the
// severity (docs/design/temperature.md); the stage shows in the capacities.
struct EnvironmentHediff {
    DefId def;
    float severity = 0.0f;
};

// A sickness on a pawn (H2, docs/design/diseases.md): a Hediffs def of class Disease. Severity rises or falls in a race
// against the pawn's immunity; the stage (from the def) says what it does to the capacities.
struct Disease {
    DefId def;
    float severity = 0.0f;
    float tendQuality = -1.0f;  // quality of the last tend, kept while it lasts; below 0 once it has run out
    int64_t tendedUntil = 0;    // game second the last tend runs out
    float tendTotal = 0.0f;     // tend quality added up over every tend; gut worms and muscle parasites go at 3
    int32_t part = -1;          // an infection: the wound's body part; -1 for a sickness of the whole body
};

// How immune a pawn is to one disease def, 0 to 1. It rises while the pawn has the disease and at 1 the severity falls.
struct Immunity {
    DefId def;
    float level = 0.0f;
};

// A destroyed body part. Its children are gone with it (they are not listed).
struct MissingPart {
    uint16_t part = 0;
    float tendQuality = -1.0f;  // below 0: untended, so it bleeds
    bool tended() const { return tendQuality >= 0.0f; }
};

// The limbs a body has lost, for drawing (HealthSystem::severed). A whole arm or leg sets only its own bit.
enum SeveredBit : uint16_t {
    kSeveredLeftForearm = 1u << 0,
    kSeveredLeftArm = 1u << 1,
    kSeveredRightForearm = 1u << 2,
    kSeveredRightArm = 1u << 3,
    kSeveredLeftLowerLeg = 1u << 4,
    kSeveredLeftLeg = 1u << 5,
    kSeveredRightLowerLeg = 1u << 6,
    kSeveredRightLeg = 1u << 7,
    kSeveredHead = 1u << 8,
    // The trunk itself burst into gibs (sneed, 2026-11-22: overkill on a corpse carries until it is fully gibbed): the
    // body is gone; every other bit is set with it. Never on its own piece (the gibs are drawn, not kept).
    kSeveredTrunk = 1u << 9,
    // The wings of a body that has them (Wings). They lie about like a limb.
    kSeveredLeftWing = 1u << 10,
    kSeveredRightWing = 1u << 11,
    // A monster's body (race.monster), only once it is dead: its trunk is torn open where the killing blow went in, and what
    // came off was crushed or blown to bits, so no whole piece of it lies about.
    kSeveredTorn = 1u << 12,
    kSeveredBurst = 1u << 13,
};
inline constexpr uint16_t kSeveredWings = kSeveredLeftWing | kSeveredRightWing;

// On a body with wings of its own (flight.md "Losing a wing") once a wing was hurt. They are no parts of the RimWorld body it
// has, so nothing counts them among its hit points: a blow that meets one hurts the body under it less. Every field is saved.
struct Wings {
    float hurt[2] = {0.0f, 0.0f};  // hit points gone, left then right; as many as it has and it is broken: no flying till it mends
    bool lost[2] = {false, false};
    int64_t hurtAt = -1;           // game second of the last blow to either
    uint32_t hits = 0;             // blows that could have met one so far: their rolls
};

// A piece the killing blow took off a body (body-health.md part F): it lies where it fell until it has rotted away
// (HealthRules zones.dismember.pieceDecayDays). Not a thing yet: nobody can pick it up.
struct SeveredPiece {
    uint32_t id = 0;
    Entity from = kNoEntity;  // the body it came off (it may be gone by now)
    uint16_t bit = 0;         // one SeveredBit
    float x = 0.0f;           // where the body was, metres
    float y = 0.0f;
    int level = 0;
    int64_t at = 0;           // game second it came off
};

// What is saved of them.
struct SeveredSaved {
    uint32_t nextId = 1;
    std::vector<SeveredPiece> pieces;  // by id
};

// Every pawn whose def names a body (`race.body`) has one. What is saved and hashed is the first
// block; the second is worked out from it again after any change (and after loading).
struct Health {
    bool protagonist = false;  // 2x hit points on every part (HealthRules.protagonistPartHitPointsFactor);
                               // set before the pawn is hurt
    RestKind rest = RestKind::Ground;
    std::vector<Injury> injuries;    // in the order they happened
    std::vector<MissingPart> missing;  // in the order they were lost
    std::vector<AddedPart> added;      // artificial parts, in the order they were fitted (H3)
    float bloodLoss = 0.0f;          // severity of the BloodLoss hediff, 0 to 1 (1 is death)
    std::vector<EnvironmentHediff> environment;  // by def id, only those above 0
    std::vector<Disease> diseases;       // by def id, then part (H2)
    std::vector<Immunity> immunities;    // by def id, only those above 0 or with the disease (H2)
    bool dead = false;
    DeathCause cause = DeathCause::None;
    int64_t bleedStoppedAt = -1;  // body zones: game second its bleeding stopped (blood comes back after a while); -1 while it bleeds
    std::vector<int64_t> zoneHurtAt;  // body zones: the game second each zone was last hurt, -1 for never (it heals 10 real seconds on)
    // Body zones: damage past 0 piled up on each zone, hit points (sneed, 2026-11-19). Once the body is dead, a zone whose
    // pile reaches a quarter of its hit points comes off. Empty or 0 for none; a zone that heals above 0 starts again.
    std::vector<float> zoneOverkill;

    // ---- Derived. Never saved or hashed.
    float lineageHp = 1.0f;      // the lineage's hit points and blood (Orcoid 1.1), set with the genes; not saved
    float levelHp = 1.0f;        // the main character's level (+2% a level, talents.md), set by TalentSystem::applyLevel
    float stageHp = 1.0f;        // young animals: the life stage's healthScaleFactor, set by AnimalSystem (N4 leftovers)
    bool downed = false;
    float pain = 0.0f;
    float workSpeedFactor = 1.0f;  // product of the stages' `workSpeed` of its environment hediffs (drug highs)
    float hungerFactor = 1.0f;     // likewise `hunger`: how much faster its food falls
    float meleeFactor = 1.0f;      // `meleeDamage`: times its blows' damage (serums, docs/design/facilities.md)
    float moveBoost = 1.0f;        // `moveSpeed`: times its walking speed
    float damageTaken = 1.0f;      // `incomingDamage`: times the damage it takes
    float fireTaken = 1.0f;        // `fireDamage`: and times that again for fire
    float healBoost = 1.0f;        // `healing`: times how fast its wounds close
    bool calmed = false;           // `calm`: no thoughts, a fixed good mood
    bool chained = false;          // `chained`: held on a holding platform, down whatever its wounds
    float bleedPerDay = 0.0f;    // total bleed rate, blood loss per day
    float movingFactor = 1.0f;   // the Moving capacity, 0 while downed or dead; scales walking speed
    std::vector<float> capacities;  // by position in the Capacities defs (by id)
    bool dirty = true;           // injuries changed: work the derived values out again
    int bloodStage = -1;         // current BloodLoss stage, -1 for none
    // Body zones (docs/design/body-health.md), for a body that has them: each zone's health 0 to 1, in the body's zone
    // order (HealthSystem::zoneNames); empty otherwise.
    std::vector<float> zones;
    bool unconscious = false;    // body zones: head under 25%, or blood at 1000 or less
    bool crawls = false;         // body zones: downed by the torso and awake, so it crawls away from enemies (part D)
    float limbAttack = 1.0f;     // body zones: arms under half slow every attack (HealthSystem::attackSpeedFactor)
    float limbMove = 1.0f;       // ...and legs under half slow the walk (already in movingFactor)
    std::vector<uint8_t> zoneBleeds;  // body zones: each zone's bleeding, 0 none, 1 light, 2 moderate, 3 heavy

    bool incapacitated() const { return downed || dead; }
};

// Changes to pain and capacities from outside the body (resonance's numb and burden, X2): pain is
// multiplied by `painFactor`, the Moving capacity is capped at `movingMax`. Not saved: the system
// that causes them is asked again (HealthSystem::setMods) whenever health is worked out.
struct HealthMods {
    float painFactor = 1.0f;
    float movingMax = 1.0f;
    float debuffFactor = 1.0f;  // the lineage's (cat-strain 1.33): pain, lost capacities and limb slows this much worse
};

// Everything a health panel shows, with names instead of ids. Filled by HealthSystem::report.
struct HealthReport {
    struct InjuryLine {
        std::string part;    // "left arm"
        std::string injury;  // "gunshot"
        float severity = 0.0f;
        bool tended = false;
        float tendQuality = -1.0f;  // below 0 while untended
        bool permanent = false;     // a scar or old wound: it never heals
    };
    struct CapacityLine {
        std::string name;  // def name, "Consciousness"
        float value = 1.0f;
    };
    struct EnvironmentLine {
        std::string name;   // "hypothermia"
        std::string stage;  // "shivering", "extreme"...
        float severity = 0.0f;
        bool lifeThreatening = false;
    };
    struct DiseaseLine {
        std::string name;   // "flu"
        std::string part;   // an infection's wound: "left arm"; empty for the whole body
        std::string stage;  // "minor", "extreme"...
        float severity = 0.0f;
        float immunity = 0.0f;
        bool tended = false;
        bool lifeThreatening = false;
        bool visible = true;  // false while it is too early to notice
    };
    bool dead = false;
    bool downed = false;
    DeathCause cause = DeathCause::None;
    bool protagonist = false;
    float pain = 0.0f;
    float bleedPerDay = 0.0f;
    float bloodLoss = 0.0f;
    std::vector<InjuryLine> injuries;
    std::vector<std::string> missingParts;  // "left hand"; one with an artificial part on it is not listed
    struct AddedLine {
        std::string part;     // "left leg"
        std::string label;    // "peg leg"
        float efficiency = 1.0f;
    };
    std::vector<AddedLine> addedParts;
    std::vector<EnvironmentLine> environment;
    std::vector<DiseaseLine> diseases;
    std::vector<CapacityLine> capacities;
};

// What combat needs to know about one body part (HealthSystem::bodyParts).
struct BodyPartInfo {
    std::string label;  // "left arm"
    int parent = -1;
    bool inside = false;     // an organ or bone under another part
    float ownOutside = 0.0f;  // its share of hits from outside (its area minus its outside children's)
    std::vector<std::string> groups;  // BodyPartGroups defs, which apparel covers
    std::string def;         // its BodyParts def name: "Arm", "Hand"...
};

// The rules. Owned by the sim, which calls `step` once per game second; damage comes in through
// `applyDamage` (from commands now, from projectiles and melee later).
class COLONY_API HealthSystem {
public:
    explicit HealthSystem(Things& things);
    ~HealthSystem();
    HealthSystem(const HealthSystem&) = delete;
    HealthSystem& operator=(const HealthSystem&) = delete;

    // Where events go; null (the default) reports none.
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Where HealthMods come from for a pawn (resonance). Without it there are none. Set `Health::dirty` on a pawn
    // when its mods change, so the next step works it out again (and it may get up or go down).
    void setMods(std::function<void(Entity, HealthMods&)> mods) { mods_ = std::move(mods); }
    // Tough takes less damage and a wimp is downed by less pain (docs/design/traits.md); null: no trait does.
    void setTraits(const TraitBook* traits) { traits_ = traits; }

    // True if the pawn has a Health the system understands (its body def is known).
    bool tracks(Entity pawn) const;
    // Number of parts in the body of a pawn def (0 if it has none). Saves check part numbers
    // against it.
    int partCount(DefId pawnDef) const;
    // Pawn def's body part names, in index order; empty if it has no body.
    std::vector<std::string> partLabels(DefId pawnDef) const;

    // Damage by a Damage types def (Bullet, Cut, Blunt...). `part` is the exact part to hit, or -1
    // to pick one at random as a hit would: by how much of the body each outside part covers, from
    // `rng`; penetrating types can then go in to an organ or bone under it (and the outside part
    // over it is hurt too). Returns false, and changes nothing, if the pawn has no tracked health,
    // is dead, the type is unknown, or the part is missing or doesn't exist.
    bool applyDamage(Entity pawn, DefId damageType, float amount, int part, Rng& rng);
    DefId damageTypeId(const std::string& name) const;

    // Damage to exactly this part, after the hit has been aimed (combat picks the part from a
    // hitbox and goInside): as a random hit there would be, an inside part also hurts the outside
    // part over it. Same failures as applyDamage, except that a body which can be cut up (takesCorpseHits) still takes
    // hits once dead: they pile up past 0 until the piece comes off.
    // `tear` (a blast at a corpse): on a dead body all of it piles past 0, whatever hit points the zone had left.
    bool applyHit(Entity pawn, DefId damageType, float amount, int part, bool tear = false);
    // A dead body with zones (not the protagonist's) still takes bullets, blows and blasts (sneed, 2026-11-19).
    // How much of what strikes its trunk or arms meets a wing, 0 for a body without any (FlightSystem::wingShare).
    void setWings(std::function<float(Entity pawn)> share) { wingShare_ = std::move(share); }
    // Whether both its wings are on and neither is broken. True for a body whose wings were never hurt.
    bool wingsWhole(Entity pawn) const;
    // Hit points of its two wings together.
    float wingHitPoints(Entity pawn) const;
    // How hurt one wing is (0 the left, 1 the right), 0 whole to 1 broken or gone. For drawing.
    float wingHurt(Entity pawn, int side) const;
    void hashWings(Entity pawn, StateHasher& h) const;
    bool takesCorpseHits(Entity pawn) const;
    // Takes off the piece body part `part` is on, as dismemberment would (the head for a part of the head; an arm or a
    // leg whole, or below the elbow or knee for a part there): the zeushammer's execution and head smash (sneed
    // 2026-12-01). Nothing for the protagonist, a body that can't be cut up, or a piece already gone. True if it came off.
    bool severAt(Entity pawn, int part);
    // Whether body part `part` is still on the pawn (at 0 hit points or not).
    bool hasPart(Entity pawn, int part) const;
    // Where a hit on `part` ends up if the damage type reaches inside: an organ or bone under it,
    // by coverage, as applyDamage's random hits do. `part` itself if not.
    int goInside(Entity pawn, DefId damageType, int part, Rng& rng) const;
    // The parts of a pawn def's body, in index order; empty if it has none.
    std::vector<BodyPartInfo> bodyParts(DefId pawnDef) const;

    // Tends every untended injury and lost part with this quality (0 is a rag, 1 is good
    // medicine), so they stop bleeding and heal faster. Returns how many it tended.
    int tendAll(Entity pawn, float quality);
    // The arena's ring doctor (docs/design/arena.md): every fresh wound closed, lost blood back, on its feet; what was already
    // cut off or scarred stays. False for the dead.
    bool patchUp(Entity pawn);
    // What doctors and patients ask (task H1, docs/design/medicine.md). `needsTending`: an injury that
    // can be tended (its Hediffs def's `tendable`, not a scar) and isn't, or a lost part that isn't.
    // `needsRest`: a tended injury still healing, or any bleeding: the pawn belongs in a bed.
    // `urgentlyNeedsTending`: it needs tending and bleeds (so is losing blood).
    bool needsTending(Entity pawn) const;
    // Only the wounds: an untended tendable injury or lost part, not an illness (self-tending skips illnesses).
    bool woundsNeedTending(Entity pawn) const;
    bool needsRest(Entity pawn) const;
    bool urgentlyNeedsTending(Entity pawn) const;

    // One game second: bleeding, blood loss, natural healing, death and downing. `seed` is the
    // game's seed, which healing's choices are made from (not the shared random stream, so the
    // order pawns are visited in can't matter).
    void step(int64_t seconds, uint64_t seed);
    // How much faster the pawn's wounds heal now: 1 plus the best `healFactor` of its memories that still last (a fine
    // meal 1.2, a lavish one 1.35; sneed 2026-12-15).
    float mealHealFactor(Entity pawn, int64_t now) const;

    // Works the derived values out for one pawn or all of them, without events. Called after
    // loading a save.
    void refresh(Entity pawn);
    void refreshAll();
    // The end of a step: works out what a change since the health pass (toxic buildup going up a stage) does to pace and
    // senses, as refreshAll does for a loaded save; going down, dying and their messages still wait for the next step.
    void settlePending();

    bool incapacitated(Entity pawn) const;
    // Body zones (docs/design/body-health.md). The zones of the pawn's body ("Head", "Torso", "Arm", "Leg"... one per
    // zone, so two "Arm"s), empty for a body without zones; a zone's health 0 to 1 (1 for none); blood 0 to 3000.
    std::vector<std::string> zoneNames(Entity pawn) const;
    float zoneHealth(Entity pawn, int zone) const;
    // The full hit points of the zone that body part `part` is in (part C's stagger rule); 0 for a body without zones.
    float partZoneHp(Entity pawn, int part) const;
    // The zone that body part `part` is in, by its place in zoneNames (the left arm and leg come before the right);
    // -1 for a body without zones. Unreal shows a hit on the zone it landed in (part E).
    int partZone(Entity pawn, int part) const;
    float blood(Entity pawn) const;
    bool unconscious(Entity pawn) const;
    // Downed but still awake (down from pain or legs, not knocked out): it can moan and beg (docs/design/sound.md).
    bool downedAwake(Entity pawn) const;
    // Consciousness under the line where RimWorld lays a person down (0.3), whether or not it still stands here: it walks,
    // eats and rests, but does nobody's work (JobSystem::fitToWork).
    bool barelyConscious(Entity pawn) const;
    // sneed's rules of 2026-11-17 (docs/design/body-health.md "Part F as built").
    // Arms under half slow attacks: 1 down to 0.5, half a percent for every percent an arm is under 50%, both arms
    // added. 1 for a body without zones.
    float attackSpeedFactor(Entity pawn) const;
    // Dismemberment (sneed, 2026-11-19, replacing the single killing blow): damage past a zone's 0 piles up (over
    // many hits, before or after death); once the body is dead, a zone whose pile is a quarter of its hit points or
    // more comes off. `zoneOverkill`: that pile, hit points (0 for none). `severed`: the SeveredBits of what the body has lost (PawnDismembered says when).
    uint16_t severed(Entity pawn) const;
    float zoneOverkill(Entity pawn, int zone) const;
    // A blast's piece on a living arm or leg (sneed, 2026-11-22: "dismembering seems hard even with a rocket"): one
    // doing zones.dismember.blastTear of the zone's hit points tears the limb off, whole or below the elbow or knee
    // (as dismemberment picks by the part struck). True if it came off. Never the head or torso, the dead (their
    // blasts pile past 0 in applyHit) or the protagonist.
    bool blastTear(Entity pawn, int part, float amount);
    // Somebody takes the head of a dead body along (docs/design/story.md): it is off, and no piece of it lies about.
    void takeHead(Entity pawn);
    // Whether the body burst into gibs (kSeveredTrunk): nothing is left of it to hit, carry or draw.
    bool gibbed(Entity pawn) const;
    // The pieces lying about, by id; how many game days one lies before it is gone.
    const std::vector<SeveredPiece>& severedPieces() const { return severedPieces_.pieces; }
    float severedDecayDays() const;
    const SeveredSaved& severedSaved() const { return severedPieces_; }
    void restoreSevered(SeveredSaved saved) { severedPieces_ = std::move(saved); }
    // Whether the pawn sleeps (its zones heal twice as fast).
    void setAsleep(std::function<bool(Entity pawn)> asleep) { asleep_ = std::move(asleep); }
    // The protagonist's talents: "damageTaken" on every hit, "healSpeed" on the healing of body zones.
    // and the barrier of a talent move, which swallows hits.
    void setTalents(TalentSystem* talents) { talents_ = talents; }
    // Developer option "Can't be hurt" (docs/design/dev-travel.md): which pawns take no damage, sickness, blood loss or death.
    void setSafe(std::function<bool(Entity pawn)> safe) { safe_ = std::move(safe); }
    // While on, a hit leaves the body zone it lands in a little life, so nobody dies of it (Melee.cpp, setPulled).
    void pullBlows(bool on) { pulledBlow_ = on; }
    // Takes away a living pawn's wounds, blood loss, sicknesses and deadly conditions. Scars and lost or fitted parts stay.
    void makeWell(Entity pawn);
    // Mends a share (0 to 1) of every wound that can heal, and of the blood lost, at once (a talent move). No scars.
    void mend(Entity pawn, float share);
    // Patching (part B): a zone's bleeding (0 none, 1 light, 2 moderate, 3 heavy), the zone that bleeds worst (-1 for
    // none), and patching it: tends its untended bleeding wounds and lost parts at `quality`, returns how many.
    int zoneBleedLevel(Entity pawn, int zone) const;
    int worstBleedingZone(Entity pawn) const;
    int patchZone(Entity pawn, int zone, float quality);
    int patchSteps(int level) const;  // steps it takes to patch a zone bleeding at that level (1, 2 or 3 real seconds)
    float patchQuality() const;
    float coverBlood() const;         // blood under which a bleeding fighter falls back to patch (1500)
    // Kills a pawn for a cause that is not an injury (starvation). False if it has no tracked
    // health or is dead already.
    bool kill(Entity pawn, DeathCause cause);
    bool report(Entity pawn, HealthReport& out) const;
    // A capacity of the pawn (a Capacities defName like "Manipulation") as it is now, 1 for a
    // pawn with no body or a capacity the data doesn't have. Work speed uses it.
    float capacityValue(Entity pawn, const std::string& capacity) const;
    // The pawn's global work speed and hunger multipliers from its environment hediffs (1 for none): a stage's
    // `workSpeed` and `hunger` (wake-up +50% work, smokeleaf +30% food). Pain uses `painFactor` the same way.
    float workSpeedFactor(Entity pawn) const;
    float hungerFactor(Entity pawn) const;

    // Environment hediffs (hypothermia...): the severity of a Hediffs def of class Environment on a
    // pawn (0 if it has none), and setting it (clamped to 0 and up; at 0 the hediff goes). A change
    // of stage works the capacities out again. Returns false, and changes nothing, if the pawn has no
    // tracked health, is dead, or the def is not an Environment hediff.
    float environmentSeverity(Entity pawn, DefId hediff) const;
    bool setEnvironmentSeverity(Entity pawn, DefId hediff, float severity);
    // The severity at which the hediff kills (its `lethalSeverity`, 1 by default), 0 if the def is not one.
    float environmentLethalSeverity(DefId hediff) const;

    // Puts an injury of `hediff` (a Hediffs def of class Injury) on a body part without a damage type,
    // for things like frostbite. Returns false if the pawn has no tracked health, is dead, or the
    // part is missing or doesn't exist.
    bool addInjury(Entity pawn, int part, DefId hediff, float severity);
    // ---- Infections and diseases (task H2, docs/design/diseases.md)
    // The clock (game seconds) and the game's seed, which an infection's rolls are made from. Without them wounds
    // never turn infected.
    void setWorld(const int64_t* clock, uint64_t seed) {
        clock_ = clock;
        seed_ = seed;
    }
    // The cleanliness of the cell a pawn stands in (RoomStats), which scales a fresh wound's chance of infection:
    // dirt raises it, clean floors lower it (MedicineRules.infection.cleanlinessSlope). Without it the factor is 1.
    void setCleanliness(std::function<float(Entity pawn)> cleanliness) { cleanliness_ = std::move(cleanliness); }
    // Added to a pawn's immunity gain speed while it rests in a hospital bed (a vitals monitor beside it: +0.02).
    // People in a pod: nothing bleeds, heals or worsens in them (Facilities.h).
    void setPaused(std::function<bool(Entity)> paused) { paused_ = std::move(paused); }
    void setImmunityBonus(std::function<float(Entity pawn)> bonus) { immunityBonus_ = std::move(bonus); }
    // Gives the pawn the disease (a Hediffs def of class Disease) at `severity` (below 0: the def's
    // `initialSeverity`). An infection needs the wound's `part`. False, and nothing changes, if the pawn has no
    // tracked health or is dead, the def is not a disease, the pawn already has it (an infection: on that part) or
    // is fully immune. Event `PawnSick`.
    bool contract(Entity pawn, DefId disease, float severity = -1.0f, int part = -1);
    // An outbreak (the hook for T3's events): gives the disease to up to `victims` of the candidates that could
    // catch it, picked with `rng`. Returns who caught it, in the order picked.
    std::vector<Entity> outbreak(DefId disease, std::vector<Entity> candidates, int victims, Rng& rng);
    // The pawn is over the disease at once (dev tools). False if it hasn't got it.
    bool cure(Entity pawn, DefId disease);
    DefId diseaseId(const std::string& name) const;   // a Hediffs def of class Disease; invalid otherwise
    bool isDisease(DefId hediff) const;
    // The disease's severity on the pawn (the worst one if it is an infection in several wounds), 0 if it has none.
    float diseaseSeverity(Entity pawn, DefId disease) const;
    // Immunity to the disease, 0 to 1.
    float immunity(Entity pawn, DefId disease) const;
    // Sets the immunity (clamped to 0 and 1); false if the pawn has no tracked health or the def is not a disease.
    bool setImmunity(Entity pawn, DefId disease, float level);
    // The pawn has a disease past its first, unnoticed stage.
    bool sick(Entity pawn) const;
    // Multipliers from the diseases the pawn has: gut worms make it hungrier, sleeping sickness tires it faster.
    float foodRateFactor(Entity pawn) const;
    float restFallFactor(Entity pawn) const;
    // Days between each pawn's chance of the disease (MedicineRules.diseaseOnsetMtbDays), 0 for one with none:
    // what an event system picks outbreaks by.
    float onsetMtbDays(DefId disease) const;
    // The mood situation "illness" (the Sick thought).
    void registerSituations(MoodSystem& mood) const;

    // The parts of a pawn's body in a body part group (e.g. "Fingers", "Toes" when the data has
    // them), by part index, in body order.
    std::vector<int> partsOfDef(DefId pawnDef, const std::string& partDef) const;

    // ---- Surgery (task H3, docs/design/surgery.md) ---------------------------------------------------
    // What a part is now. `ok` (if given) is false for a pawn without a body or a part number the body doesn't have.
    PartCondition partCondition(Entity pawn, int part, bool* ok = nullptr) const;
    // The part's Bodies part def ("Leg"), "" if it has none.
    std::string partDef(Entity pawn, int part) const;
    // True if `part` is inside `under`'s part tree (a finger under the arm), not counting `under` itself.
    bool partIsUnder(Entity pawn, int part, int under) const;
    // True for the parts the limb capacities are built from (arm, hand, fingers, leg, foot, toes).
    bool partIsLimb(Entity pawn, int part) const;
    // Whether an operation may take the natural part off: it is Whole, can be destroyed, and neither it nor anything
    // under it keeps the pawn alive.
    bool canRemovePart(Entity pawn, int part) const;
    // The artificial part on `part` (an invalid id if none), and its Hediffs def's numbers.
    DefId addedAt(Entity pawn, int part) const;
    // The Hediffs def of an AddedPart: the Bodies part def it goes on, the item it comes from and goes back to, and
    // its efficiency. False if the def is not an AddedPart.
    bool addedInfo(DefId hediff, std::string& partDef, DefId& item, float& efficiency) const;
    // Fits an artificial part on a Whole or Missing part with none: wounds on the part go (it is replaced), a lost part
    // is tended with `tendQuality` (so it stops bleeding). False, changing nothing, if that can't be done.
    bool installPart(Entity pawn, int part, DefId hediff, float tendQuality);
    // Takes the artificial part off `part`: returns its Hediffs def (invalid if there was none). The part under it is
    // then lost (if it wasn't already), tended with `tendQuality`.
    DefId uninstallPart(Entity pawn, int part, float tendQuality);
    // Takes a natural part off in an operation (canRemovePart): it becomes a lost part tended with `tendQuality`, and
    // any artificial part on it is gone with it. False, changing nothing, if that can't be done.
    bool removePart(Entity pawn, int part, float tendQuality);
    // Hurts a part by an operation gone wrong, as a cut of `fraction` of its hit points (the nearest part above it that
    // is there, if it is missing). A cut never destroys the part.
    void botch(Entity pawn, int part, float fraction);

    // ---- Artificial limbs (sneed 2026-12-04, docs/design/artificial-limbs.md) -------------------------------------
    // The tier of the artificial whole limb in a slot (None for a natural or lost one), and the share of its hit points it
    // has left (0: broken; it hangs limp, works not at all, and is never lost while the pawn lives).
    LimbTier limbTier(Entity pawn, int slot, float* hpShare = nullptr) const;
    // The tier of the artificial part that is `part` or stands for it (a hand under a mechanical arm), None for flesh: a hit
    // there shows sparks or splinters, not blood.
    LimbTier artificialAt(Entity pawn, int part) const;
    // How much stamina what the limbs do costs (the Hediffs def's `addedPart.staminaFactor`): the average over the arms, the
    // legs or both of each limb's factor, 1 for a natural limb.
    float limbStaminaFactor(Entity pawn, bool arms, bool legs) const;
    // The damaged artificial parts on a living pawn, the worst first.
    std::vector<LimbRepair> repairable(Entity pawn) const;
    // Takes `hp` hit points of damage off the artificial part fitted on `part`. Returns what it took off (0: nothing).
    float repairPart(Entity pawn, int part, float hp);
    // Takes every artificial part off a dead body (stripping it): the parts under them are lost.
    std::vector<TakenPart> takeArtificialParts(Entity pawn);
    // Free-fit limbs (peg leg, wooden arm: `addedPart.freeFit`), for the surgery that plans one by itself.
    const std::vector<DefId>& freeFitParts() const;
    // The artificial parts that came off a dead body since the last call (a robot arm blown off a corpse lands as an
    // item): the body, the item and its share of hit points. The sim drops them where the body lies.
    struct DroppedPart {
        Entity from = kNoEntity;
        DefId item;
        float hpShare = 1.0f;
    };
    std::vector<DroppedPart> takeDroppedParts() { return std::exchange(droppedParts_, {}); }

    // Hit points of a part right now (0 if it is missing), and with no damage.
    float partHitPoints(Entity pawn, int part) const;
    float partMaxHitPoints(Entity pawn, int part) const;

private:
    Things& things_;
    std::unique_ptr<HealthModel> model_;
    std::vector<Event>* events_ = nullptr;
    const int64_t* clock_ = nullptr;
    uint64_t seed_ = 0;
    std::function<float(Entity)> cleanliness_;
    const TraitBook* traits_ = nullptr;
    std::function<float(Entity)> immunityBonus_;
    std::function<bool(Entity)> asleep_;
    std::function<bool(Entity)> paused_;
    TalentSystem* talents_ = nullptr;
    std::function<bool(Entity)> safe_;
    std::function<float(Entity)> wingShare_;
    bool pulledBlow_ = false;
    SeveredSaved severedPieces_;
    std::vector<Entity> active_;  // scratch for step
    bool restoring_ = false;      // inside refreshAll: working out what a loaded save already was, so nobody stops walking for it
    std::vector<size_t> healable_;  // scratch for step: the injuries that can heal
    std::function<void(Entity, HealthMods&)> mods_;
    std::vector<DroppedPart> droppedParts_;

    // A blow of `amount` at `part`: whether a wing took it, and what it leaves for the body under it.
    bool hitWing(Entity pawn, Health& health, int part, DefId damageType, float& amount);
    uint16_t severedLimbs(Entity pawn) const;  // severed() without the wings
    void healWings(Entity pawn, Health& health, int64_t seconds);
    void dropPiece(Entity pawn, uint16_t bit);

    // Works out pain, bleeding, capacities and what they mean (the death cause and whether the
    // pawn should be downed) into `health`'s derived fields. Changes nothing else.
    void derive(int body, float healthScale, bool mechanical, bool monster, const HealthMods& mods, Health& health, DeathCause& cause,
                bool& shouldBeDown, float painShockOffset = 0.0f) const;
    void recompute(Entity pawn, Health& health, bool announce);
    void emit(EventType type, Entity pawn, DefId def = DefId{}, int part = -1, float amount = 0.0f,
              const char* message = nullptr);
    void stopWalking(Entity pawn);
    // `downedAwake`: it was lying downed but still conscious when it died. PawnDied's `amount` says how it lay: 0 up,
    // 1 downed and awake (a sound can give it a last scream), 2 downed and knocked out.
    void die(Entity pawn, Health& health, DeathCause cause, bool announce, bool downedAwake = false);
    bool downedAwake(const Health& health) const;
    bool hitPart(Entity pawn, DefId damageType, float amount, int target, bool hurtOuter, bool tear = false);
    bool damagePart(Entity pawn, Health& health, int part, DefId hediff, float amount);
    void destroyPart(Entity pawn, Health& health, int part, float amount);
    void dismember(Entity pawn, Health& health, int zone, int struck, float overkill);
    // A monster (race.monster) just died of this blow: the part it struck is torn off, crushed or laid open.
    void tearDead(Entity pawn, Health& health, DefId damageType, float amount, int struck);
    // The artificial whole limb fitted in a zone (its body part), -1 for none.
    int zoneArtificialLimb(Entity pawn, const Health& health, int zone) const;
    // A body that piles damage past 0 and comes apart (zones, not the protagonist, dismemberment on).
    bool cutsUp(const Health& health) const;
    void leaveScar(Entity pawn, Health& health, const Injury& healed, Rng& rng);
    // Rolls whether a fresh wound will turn infected, and when.
    void rollInfection(Entity pawn, Health& health, Injury& injury);
    // Every update interval: infected wounds turn into infections, and each disease moves on.
    void updateDiseases(Entity pawn, Health& health, int64_t now);
    // Ends the disease at `index`: it is gone, and so is the immunity if the def doesn't keep it. Event `PawnRecovered`.
    void cureDisease(Entity pawn, Health& health, size_t index);
};

}  // namespace colony
