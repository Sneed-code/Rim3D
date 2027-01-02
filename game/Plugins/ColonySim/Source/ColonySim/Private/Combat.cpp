#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/FrostNova.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Fighters.h"

#include "ColonySim/Abilities.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hold.h"
#include "ColonySim/Inspirations.h"
#include "ColonySim/Looks.h"
#include "ColonySim/InsectLair.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Movement.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Holes.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Traits.h"
#include "ColonySim/Weather.h"
#include "ColonySim/Windows.h"
#include "ColonySim/Riding.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <utility>

namespace colony {

// Everything read from the defs once: guns, apparel, projectiles, hitboxes and the rules.
struct CombatModel {
    enum class ArmorKind : uint8_t { None, Sharp, Blunt, Heat };

    struct Gun {
        bool valid = false;
        DefId projectile;
        float range = 0.0f;
        float minRange = 0.0f;
        int warmup = 0;    // steps
        int cooldown = 0;  // steps
        int burst = 1;
        int burstGap = 0;  // steps
        float accuracy[4] = {1.0f, 1.0f, 1.0f, 1.0f};  // touch, short, medium, long
        float recoil = 0.0f;
        // ours: how fast its kick wears off, times the rules' recoilKickRecoveryPerStep (`recoilRecoveryFactor`; sneed
        // 2026-12-07: the pump shotgun's view "flicks down instantly", 0.35 brings it back over about 2 s).
        float kickRecoveryFactor = 1.0f;
        float spreadFactor = 1.0f;  // ours: times the gun's whole spray (accuracy cone and the recoil it builds up)
        bool store = false;  // sneed's cooldown bursts: the shots are a store refilled by the cooldown (no magazine)
        // ours: a charged shot (`charge` block: maxSeconds held gives maxDamageFactor times the damage).
        float chargeSeconds = 0.0f;
        float chargeDamage = 1.0f;
        // ours: a full charge times the buckshot cone by this (`charge.fullSlopeFactor`; the tech shotgun's charged
        // spray hangs together), eased in with the charge.
        float chargeSlope = 1.0f;
        // ours: a bow's draw (`charge.drawFullSeconds` to full power, `charge.drawMinPower` at the least,
        // `charge.drawSeconds` to nock and draw at attack speed 1; sneed 2026-12-03). 0: no bow.
        float drawFull = 0.0f;
        float drawMin = 0.1f;
        float drawMinSpeed = 0.0f;  // `charge.drawMinSpeed`: the arrow's speed share at no draw (drawSpeedFor)
        float drawSeconds = 0.0f;
        // ours: a thrown weapon (`throw` block, the pila: sneed 2026-12-04): the shot is a throw. `clip` (a MotionClips
        // def) is played first and the weapon leaves the hand at its hitSeconds; then `drawClip` takes the next one off
        // the back at `drawRate` times its own pace, and no throw starts until it has. Empty: an ordinary gun.
        std::string throwClip;
        std::string drawClip;
        float drawRate = 1.0f;
        // ours: the magnet gauntlets (`magnet` block, sneed 2026-12-09, docs/design/magnet-gauntlets.md): a shot grabs, flings
        // or shocks through CombatSystem's magnet hook instead of firing its projectile.
        bool magnet = false;
        // A gun with a magazine (docs/design/reloading.md): `burst` is a fighter's volley and `burstGap` the least time
        // between two shots, the player's included.
        int magazine = 0;        // rounds; 0 for none (never reloads)
        // ours: a launcher's ammo (`ammo` block, docs/design/launcher-ammo.md): all the rounds it holds, the loaded ones
        // included, and the item that fills it. 0: spare magazines never run out.
        int ammoHolds = 0;
        DefId ammo;
        int reloadTime = 0;      // steps from empty, at the skill where reloadTimeFactorBySkill is 1
        int reloadTactical = 0;  // the same with rounds left in it
        int reloadPerRound = 0;  // steps a round, for a gun loaded one at a time (pump shotgun, rockets); 0: a magazine
        bool reloadClip = false;  // loaded one at a time, but from empty all at once (the bolt-action's stripper clip)
        // The player's gun kick per shot of a spray (P2), degrees: up, then to the right. The shot
        // after the last entry repeats it. Empty: no kick.
        std::vector<std::pair<float, float>> kicks;
    };
    struct Apparel {
        bool valid = false;
        std::vector<std::string> groups;
        std::vector<std::string> layers;
        int outerness = 0;  // its outermost layer's position in apparelLayersOuterFirst
        bool onBack = false;  // a pack, a jet, a rack: it sits where wings grow
    };
    struct Bullet {
        bool valid = false;
        DefId damageType;
        float damage = 0.0f;
        float penetration = 0.0f;
        float speed = 0.0f;  // metres per step, tuning applied
        // ours: a buckshot load (`projectile.pellets` of them, each in a random direction within a cone of slope
        // `projectile.pelletSlope` around the aim, each with 1/N of the damage), the share of gravity that acts on it
        // (`projectile.gravityFactor`: 0 for a rocket), a flight limit in steps (`projectile.maxFlight`: 0 for the rules')
        // and its bounces (`bounce`).
        int pellets = 1;
        float pelletSlope = 0.0f;
        float gravityFactor = 1.0f;
        int maxFlight = 0;
        // ours: a rocket motor (`projectile.thrust` m/s per second, up to `projectile.topSpeed` m/s), in metres per
        // step per step and metres per step. 0: none.
        float thrust = 0.0f;
        float topSpeed = 0.0f;
        BounceRules bounce;
        float stoppingPower = 0.5f;  // staggers pawns of this body size or smaller (RimWorld's default 0.5)
        // A rocket or shell: the projectile def's `explosion` block, set off where it lands (R2).
        float blastRadius = 0.0f;
        float blastDamage = 0.0f;
        float blastPenetration = 0.0f;
        DefId blastType;
    };
    struct Shape {
        int part = -1;
        bool box = false;
        float a[3] = {0.0f, 0.0f, 0.0f};  // capsule end, or box minimum
        float b[3] = {0.0f, 0.0f, 0.0f};  // capsule end, or box maximum
        float r = 0.0f;
    };
    struct Pose {
        float aim[3] = {0.0f, 0.0f, 1.0f};
        float muzzle = 1.0f;
        float reach = 0.0f;  // furthest any shape gets from the pawn's centre on the ground
        float top = 0.0f;
        std::vector<Shape> shapes;
    };
    // A pawn def's hitboxes, with part names resolved against its body.
    struct Kind {
        bool valid = false;
        Pose poses[3];  // by Stance
        // For each part a hitbox names: the part and its outside parts no hitbox names, which a
        // hit on that hitbox can land on (by their share of the body), e.g. a hand and its fingers.
        std::vector<std::vector<int>> landsOn;  // by part index
        std::vector<BodyPartInfo> parts;
        Mitigation natural;  // naturalMitigation: a hide or hull under any apparel (docs/design/armour.md)
    };

    std::vector<Gun> guns;          // by Things DefId value
    std::vector<Apparel> apparel;   // by Things DefId value
    std::vector<Bullet> bullets;    // by Projectiles DefId value
    std::vector<uint8_t> clothMark;    // by DamageTypes DefId value: the ClothMarkKind it leaves in clothes and one, 0 none
    std::vector<ArmorKind> armorKind;  // by DamageTypes DefId value: the mix's main physical class (weapon stuff factors)
    std::vector<DamageMix> mix;        // by DamageTypes DefId value: `mix`
    std::vector<DamageMix> blastMix;   // `explosionMix`, else `mix`: the same type set off by an explosion
    std::vector<Kind> kinds;        // by Things DefId value
    float maxReach = 0.0f;          // the largest pose.reach of any kind: trace's cheap first cull
    std::vector<uint8_t> melee;     // by Things DefId value: 1 for a melee weapon (an item with `tools`, F8)
    std::vector<uint8_t> bothHands; // by Things DefId value: 1 for a weapon held in both hands (`twoHanded`, or a two-hand hold)
    // What a weapon's quality and stuff do to it (QualityRules levels, stuffProps.statFactors).
    struct WeaponQuality {
        float melee = 1.0f;     // damage and armor penetration of a blow
        float accuracy = 1.0f;  // shooting accuracy
        float damage = 1.0f;    // damage and armor penetration of a bullet
    };
    std::vector<WeaponQuality> weaponQuality;  // by quality level
    int defaultQuality = 2;
    std::vector<float> stuffSharp;  // by Things DefId value of a stuff: meleeSharpDamage (1 if it says nothing)
    std::vector<float> stuffBlunt;  // meleeBluntDamage
    std::vector<uint8_t> slot;      // by Things DefId value: the WeaponSlot of a weapon, 255 for none (P1)
    int switchSteps[kWeaponSlotCount] = {36, 18, 27};  // CombatRules weaponSwitchSteps, by the slot switched to
    // CombatRules cooldownBursts (sneed): a gun's shots are a store that refills `cooldown` steps after the first of
    // them, fired one at a time by the player, all at once by fighters. Off: RimWorld's burst, then the cooldown.
    bool cooldownBursts = false;
    // The guns as a machine holds them: fed from its own body, so a store of shots and no magazine. By Things def index.
    std::vector<Gun> fedGuns;
    float reloadMagazineIn = 0.65f;  // CombatRules reloading.magazineIn: the share of a reload after which the magazine is in
    int reloadSettle = 6;            // CombatRules reloading.settleSteps: from the last shot to the hands leaving the gun
    const Gun* fedGun(DefId def) const {
        return def.value < fedGuns.size() && fedGuns[def.value].valid ? &fedGuns[def.value] : nullptr;
    }
    std::vector<uint8_t> machine;  // by Things def index: a pawn def without hands (race.intelligence below Humanlike)
    DefId bluntDamage;

    float accuracyBySkill[21] = {};
    float accuracyDistance[4] = {3.0f, 12.0f, 25.0f, 40.0f};
    // Skill tiers for computer-run people's shots (sneed 2026-12-04): from this Shooting skill on, a shot at a standing man
    // hits with this chance, whatever the gun, range or weather; empty: RimWorld's accuracy (above).
    std::vector<std::pair<int, float>> hitTiers;
    float tierMissNear = 0.6f;  // a tiered miss is aimed this far to his side at least (metres)...
    float tierMissFar = 1.4f;   // ...and at most
    float tierMissDown = -0.2f; // and this far below to above the chest
    float tierMissUp = 0.8f;
    float minHitChance = 0.0201f;
    int defaultSkill = 4;
    // How much of a standing man facing the shooter a shot lands on when its direction is picked
    // evenly in a circle of radius spreadRadius[k] (metres, at the target) around his chest.
    std::vector<float> spreadRadius;
    std::vector<float> hitShare;
    float playerSpreadDistance = 25.0f;
    float playerSpreadFactor = 1.0f;  // times the player's cone (sneed 2026-11-18: shots go where the crosshair is)
    float gravity = 0.0109f;
    float recoilRecovery = 0.002f;
    float recoilSkillReduction = 0.025f;
    int maxFlight = 120;
    int staggerSteps = 48;           // CombatRules stagger.steps (RimWorld's 95 ticks)
    float staggerSpeed = 0.17f;      // CombatRules stagger.moveSpeedFactor
    // sneed's poise (part C): CombatRules poise.
    float poiseBase = 50.0f;
    int poiseImmuneSteps = 900;
    int staggerEverySteps = 150;
    float staggerPartShare = 0.1f;
    std::vector<float> poiseForce;   // by DamageTypes DefId value (1 by default)
    std::vector<std::string> layerOrder;
    // F9's blasts: ExplosiveRules, and per damage type the explosion block of its def.
    struct Blast {
        float buildingFactor = 1.0f;
        float impassableFactor = 1.0f;
        float wallFactor = 1.0f;
        int fragmentsMin = 1;
        int fragmentsMax = 1;
        float fragmentMinDamage = 1e30f;
        float shock = 1.0f;    // how much of it throws people off their feet: a fireball mostly burns
        float machine = 1.0f;  // what it does to machines over what it does to flesh
    };
    std::vector<Blast> blast;  // by DamageTypes DefId value
    // StructureDamageRules (sneed 2026-11-20, docs/design/structure-damage.md): what blows, shots and blasts do to
    // buildings and plants.
    float meleeBuildingFactor = 1.0f;
    float meleePlantFactor = 1.0f;
    float rangedBuildingFactor = 1.0f;
    float rangedPlantFactor = 1.0f;
    float blastPlantFactor = 0.0f;
    float blastBuildingBonus = 1.0f;     // sneed 2026-12-07: explosives 300% to structures
    float blastFleshFactor = 1.0f;       // and 80% to flesh pawns,
    float blastMechanicalFactor = 1.0f;  // 100% to mechanoids
    bool tracesMeetTrees = false;
    float edgeFactor = 0.4f;
    float stanceFactor[3] = {1.0f, 0.85f, 0.5f};
    float blastHeight = 0.3f;
    float knockMinDamage = 8.0f;
    float knockBaseSteps = 20.0f;
    float knockStepsPerDamage = 0.6f;
    float knockMaxSteps = 90.0f;
    float knockbackMetres = 1.5f;
    // F5's aiming by Shooting skill: the value at skill 0 and at skill 20, linear in between.
    float reactionSteps[2] = {15.0f, 5.0f};
    float lead[2] = {0.4f, 1.0f};
    float leadError[2] = {0.4f, 0.05f};
    float reloadFactor[2] = {1.3f, 0.7f};
    float absorbDivisor = 4.0f;  // ApparelRules: apparel loses 1 hit point per this much damage it absorbs
    // P2's gun kick: it holds for kickHold steps after a shot, then wears off by kickRecovery degrees
    // a step; a spray restarts after kickReset steps without a shot; the kick never passes kickMax.
    int kickHold = 5;
    int kickReset = 15;
    float kickRecovery = 0.2f;
    float kickMax = 10.0f;
    // P2's dodge roll, all in steps but the distance (metres, along the whole roll).
    int rollStartUp = 3;
    int rollActive = 15;
    int rollHitProof = 12;  // the first this many steps of the roll
    int rollRecovery = 9;
    int rollCooldown = 6;
    float rollDistance = 4.0f;

    explicit CombatModel(const DefDatabase& defs, const HealthSystem& health);

    // The spread radius at the target that lands on a standing man with this chance.
    float radiusFor(float chance) const;
    void buildHitShares(const Kind& target);

    const Gun* gun(DefId def) const {
        return def.valid() && def.value < guns.size() && guns[def.value].valid ? &guns[def.value] : nullptr;
    }
    const Apparel* wear(DefId def) const {
        return def.valid() && def.value < apparel.size() && apparel[def.value].valid ? &apparel[def.value] : nullptr;
    }
    const Bullet* bullet(DefId def) const {
        return def.valid() && def.value < bullets.size() && bullets[def.value].valid ? &bullets[def.value] : nullptr;
    }
    const Kind* kind(DefId def) const {
        return def.valid() && def.value < kinds.size() && kinds[def.value].valid ? &kinds[def.value] : nullptr;
    }
};

namespace {

constexpr float kAmmoCrateReach = 2.5f;  // metres to a crate the reload key loads a launcher from (ours)
constexpr float kCombatAimRaiseStep = 0.1f;  // metres the aim goes up at a time over a crest (ours)
constexpr float kCombatAimTopMargin = 0.15f;  // the highest aim over a crest: this far under the top of the body (ours)
// A bouncing grenade or shell (ours): a bounce into a surface faster than this (metres per step) makes a sound; a touch down
// slower than the second rolls instead of hopping, and a roll slower than the third stops.
constexpr float kCombatBounceAudibleSpeed = 0.05f;
constexpr float kCombatBounceRestSpeed = 0.06f;
constexpr int kHandsKeepSteps = 4;        // how long free hands last after the last time they were asked for
constexpr float kHandsPutShare = 0.4f;    // of a weapon switch: only the putting away...
constexpr float kHandsDrawShare = 0.6f;   // ...and only the drawing
constexpr float kCombatBounceStopSpeed = 0.01f;

constexpr const char* kCombatThingsKind = "Things";
constexpr const char* kCombatStanceNames[3] = {"Standing", "Crouching", "Prone"};

float combatNum(const Def& def, const std::string& path, double fallback) {
    return static_cast<float>(def.number(path.c_str(), fallback));
}

void combatReadPose(const Def& def, const std::string& base, const std::vector<BodyPartInfo>& parts,
                    CombatModel::Pose& pose) {
    for (int k = 0; k < 3; ++k) {
        pose.aim[k] = static_cast<float>(def.numberAt((base + ".aimPoint").c_str(), static_cast<size_t>(k), k == 2 ? 1.0 : 0.0));
    }
    pose.muzzle = combatNum(def, base + ".muzzleHeight", 1.0);
    const std::string shapesPath = base + ".shapes";
    const size_t n = def.count(shapesPath.c_str());
    for (size_t i = 0; i < n; ++i) {
        const std::string sp = shapesPath + "." + std::to_string(i);
        const std::string label = def.text((sp + ".part").c_str());
        CombatModel::Shape shape;
        for (size_t p = 0; p < parts.size(); ++p) {
            if (parts[p].label == label) {
                shape.part = static_cast<int>(p);
                break;
            }
        }
        if (shape.part < 0) {
            continue;  // a part this body doesn't have
        }
        shape.box = def.has((sp + ".box").c_str());
        const std::string arr = sp + (shape.box ? ".box" : ".capsule");
        for (int k = 0; k < 3; ++k) {
            shape.a[k] = static_cast<float>(def.numberAt(arr.c_str(), static_cast<size_t>(k)));
            shape.b[k] = static_cast<float>(def.numberAt(arr.c_str(), static_cast<size_t>(k + 3)));
        }
        shape.r = shape.box ? 0.0f : static_cast<float>(def.numberAt(arr.c_str(), 6));
        for (const float* pt : {shape.a, shape.b}) {
            const float reach = std::sqrt(pt[0] * pt[0] + pt[1] * pt[1]) + shape.r;
            pose.reach = std::max(pose.reach, reach);
            pose.top = std::max(pose.top, pt[2] + shape.r);
        }
        if (shape.box) {
            // The far corners of a box.
            const float fx = std::max(std::fabs(shape.a[0]), std::fabs(shape.b[0]));
            const float fy = std::max(std::fabs(shape.a[1]), std::fabs(shape.b[1]));
            pose.reach = std::max(pose.reach, std::sqrt(fx * fx + fy * fy));
        }
        pose.shapes.push_back(shape);
    }
}

}  // namespace

CombatModel::CombatModel(const DefDatabase& defs, const HealthSystem& health) {
    guns.resize(defs.size());
    fedGuns.resize(defs.size());
    machine.resize(defs.size(), 0);
    apparel.resize(defs.size());
    bullets.resize(defs.size());
    armorKind.resize(defs.size(), ArmorKind::None);
    mix.resize(defs.size());
    clothMark.resize(defs.size(), 0);
    blastMix.resize(defs.size());
    kinds.resize(defs.size());
    blast.resize(defs.size());
    melee.resize(defs.size(), 0);
    bothHands.resize(defs.size(), 0);
    stuffSharp.resize(defs.size(), 1.0f);
    stuffBlunt.resize(defs.size(), 1.0f);
    slot.resize(defs.size(), 255);

    if (const Def* rules = defs.find("Rules", "ExplosiveRules")) {
        edgeFactor = combatNum(*rules, "edgeFactor", edgeFactor);
        for (size_t i = 0; i < 3; ++i) {
            stanceFactor[i] = static_cast<float>(rules->numberAt("stanceFactor", i, stanceFactor[i]));
        }
        blastHeight = combatNum(*rules, "blastHeight", blastHeight);
        knockMinDamage = combatNum(*rules, "knockdownMinDamage", knockMinDamage);
        knockBaseSteps = combatNum(*rules, "knockdownBaseSteps", knockBaseSteps);
        knockStepsPerDamage = combatNum(*rules, "knockdownStepsPerDamage", knockStepsPerDamage);
        knockMaxSteps = combatNum(*rules, "knockdownMaxSteps", knockMaxSteps);
        knockbackMetres = combatNum(*rules, "knockbackMetres", knockbackMetres);
    }

    if (const Def* rules = defs.find("Rules", "CombatRules")) {
        for (size_t i = 0; i < 21; ++i) {
            accuracyBySkill[i] = static_cast<float>(rules->numberAt("shootingAccuracyBySkill", i, 0.95));
        }
        const char* names[4] = {"touch", "short", "medium", "long"};
        for (int i = 0; i < 4; ++i) {
            accuracyDistance[i] = combatNum(*rules, std::string("accuracyDistances.") + names[i], accuracyDistance[i]);
        }
        minHitChance = combatNum(*rules, "minHitChance", minHitChance);
        for (size_t i = 0; i < rules->count("shootingHitTiers"); ++i) {
            const std::string b = "shootingHitTiers." + std::to_string(i);
            hitTiers.emplace_back(static_cast<int>(rules->integer((b + ".from").c_str(), 0)),
                                  std::clamp(static_cast<float>(rules->number((b + ".hit").c_str(), 1.0)), 0.01f, 1.0f));
        }
        std::sort(hitTiers.begin(), hitTiers.end());
        tierMissNear = combatNum(*rules, "shootingTierMiss.near", tierMissNear);
        tierMissFar = std::max(tierMissNear, combatNum(*rules, "shootingTierMiss.far", tierMissFar));
        tierMissDown = combatNum(*rules, "shootingTierMiss.down", tierMissDown);
        tierMissUp = std::max(tierMissDown, combatNum(*rules, "shootingTierMiss.up", tierMissUp));
        defaultSkill = static_cast<int>(rules->integer("defaultShootingSkill", defaultSkill));
        playerSpreadDistance = combatNum(*rules, "playerSpreadDistance", playerSpreadDistance);
        playerSpreadFactor = combatNum(*rules, "playerSpreadFactor", playerSpreadFactor);
        gravity = combatNum(*rules, "gravity", gravity);
        recoilRecovery = combatNum(*rules, "recoilRecoveryPerSecond", recoilRecovery);
        recoilSkillReduction = combatNum(*rules, "recoilSkillReduction", recoilSkillReduction);
        maxFlight = static_cast<int>(rules->integer("maxFlightSeconds", maxFlight));
        staggerSteps = std::max(0, static_cast<int>(rules->integer("stagger.steps", staggerSteps)));
        staggerSpeed = std::clamp(static_cast<float>(rules->number("stagger.moveSpeedFactor", staggerSpeed)), 0.0f, 1.0f);
        for (size_t i = 0; i < rules->count("apparelLayersOuterFirst"); ++i) {
            layerOrder.push_back(rules->textAt("apparelLayersOuterFirst", i));
        }
        const auto bySkill = [&](const char* key, float (&out)[2]) {
            for (size_t i = 0; i < 2; ++i) {
                out[i] = static_cast<float>(rules->numberAt(key, i, out[i]));
            }
        };
        bySkill("reactionStepsBySkill", reactionSteps);
        bySkill("leadBySkill", lead);
        bySkill("leadErrorBySkill", leadError);
        bySkill("reloadTimeFactorBySkill", reloadFactor);
        kickHold = std::max(0, static_cast<int>(rules->integer("recoilKickHoldSteps", kickHold)));
        kickReset = std::max(1, static_cast<int>(rules->integer("recoilKickResetSteps", kickReset)));
        kickRecovery = std::max(0.0f, combatNum(*rules, "recoilKickRecoveryPerStep", kickRecovery));
        kickMax = std::max(0.0f, combatNum(*rules, "recoilKickMaxDegrees", kickMax));
        rollStartUp = std::max(0, static_cast<int>(rules->integer("dodgeRoll.startUpSteps", rollStartUp)));
        rollActive = std::max(1, static_cast<int>(rules->integer("dodgeRoll.rollSteps", rollActive)));
        rollHitProof = std::clamp(static_cast<int>(rules->integer("dodgeRoll.hitProofSteps", rollHitProof)), 0, rollActive);
        rollRecovery = std::max(0, static_cast<int>(rules->integer("dodgeRoll.recoverySteps", rollRecovery)));
        rollCooldown = std::max(0, static_cast<int>(rules->integer("dodgeRoll.cooldownSteps", rollCooldown)));
        rollDistance = std::max(0.0f, combatNum(*rules, "dodgeRoll.distance", rollDistance));
        const char* slotNames[kWeaponSlotCount] = {"Primary", "Sidearm", "Melee"};
        for (int i = 0; i < kWeaponSlotCount; ++i) {
            switchSteps[i] = std::max(
                1, static_cast<int>(rules->integer((std::string("weaponSwitchSteps.") + slotNames[i]).c_str(), switchSteps[i])));
        }
    } else {
        for (size_t i = 0; i < 21; ++i) {
            accuracyBySkill[i] = 0.89f + 0.005f * static_cast<float>(i);
        }
    }

    if (const Def* rules = defs.find("Rules", "StructureDamageRules")) {
        meleeBuildingFactor = std::max(0.0f, combatNum(*rules, "meleeBuildingFactor", meleeBuildingFactor));
        meleePlantFactor = std::max(0.0f, combatNum(*rules, "meleePlantFactor", meleePlantFactor));
        rangedBuildingFactor = std::max(0.0f, combatNum(*rules, "rangedBuildingFactor", rangedBuildingFactor));
        rangedPlantFactor = std::max(0.0f, combatNum(*rules, "rangedPlantFactor", rangedPlantFactor));
        blastPlantFactor = std::max(0.0f, combatNum(*rules, "blastPlantFactor", blastPlantFactor));
        blastBuildingBonus = std::max(0.0f, combatNum(*rules, "blastBuildingBonus", blastBuildingBonus));
        blastFleshFactor = std::max(0.0f, combatNum(*rules, "blastFleshFactor", blastFleshFactor));
        blastMechanicalFactor = std::max(0.0f, combatNum(*rules, "blastMechanicalFactor", blastMechanicalFactor));
        tracesMeetTrees = rules->flag("tracesMeetTrees");
    }

    if (const Def* rules = defs.find("Rules", "ApparelRules")) {
        absorbDivisor = std::max(0.01f, combatNum(*rules, "absorbDamageDivisor", absorbDivisor));
    }

    if (const Def* rules = defs.find("Rules", "QualityRules")) {
        const size_t levels = rules->count("levels");
        for (size_t i = 0; i < levels; ++i) {
            const std::string base = "levels." + std::to_string(i);
            WeaponQuality q;
            q.melee = combatNum(*rules, base + ".meleeDamageFactor", 1.0f);
            q.accuracy = combatNum(*rules, base + ".rangedAccuracyFactor", 1.0f);
            q.damage = combatNum(*rules, base + ".rangedDamageFactor", 1.0f);
            weaponQuality.push_back(q);
            if (rules->text(("levels." + std::to_string(i) + ".def").c_str()) == rules->text("defaultLevel")) {
                defaultQuality = static_cast<int>(i);
            }
        }
    }
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (def.has("stuffProps")) {
            stuffSharp[id.value] = combatNum(def, "stuffProps.statFactors.meleeSharpDamage", 1.0f);
            stuffBlunt[id.value] = combatNum(def, "stuffProps.statFactors.meleeBluntDamage", 1.0f);
        }
    }

    poiseForce.assign(defs.size(), 1.0f);
    if (const Def* rules = defs.find("Rules", "CombatRules")) {
        poiseBase = combatNum(*rules, "poise.base", poiseBase);
        poiseImmuneSteps = std::max(0, static_cast<int>(rules->integer("poise.immuneSteps", poiseImmuneSteps)));
        staggerEverySteps = std::max(0, static_cast<int>(rules->integer("poise.staggerEverySteps", staggerEverySteps)));
        staggerPartShare = combatNum(*rules, "poise.staggerPartShare", staggerPartShare);
        for (const DefId id : defs.idsOfKind("DamageTypes")) {
            poiseForce[id.value] = std::max(0.0f, combatNum(*rules, "poise.forceFactor." + defs.get(id).defName(), 1.0f));
        }
    }
    for (const DefId id : defs.idsOfKind("DamageTypes")) {
        const Def& def = defs.get(id);
        const DamageMix m = DamageMix::read(def, "mix");
        mix[id.value] = m;
        const std::string tears = def.text("cloth", "");
        clothMark[id.value] = tears == "Hole" ? 1 : tears == "Slash" ? 2 : tears == "Burn" ? 3 : tears == "Rip" ? 4 : 0;
        blastMix[id.value] = def.has("explosionMix") ? DamageMix::read(def, "explosionMix") : m;
        armorKind[id.value] = m.share[1] > 0.0f && m.share[1] >= m.share[0] ? ArmorKind::Sharp
                              : m.share[0] > 0.0f                           ? ArmorKind::Blunt
                              : m.share[2] > 0.0f                           ? ArmorKind::Heat
                                                                            : ArmorKind::None;
    }
    bluntDamage = defs.idOf("DamageTypes", "Blunt");
    for (const DefId id : defs.idsOfKind("DamageTypes")) {
        const Def& def = defs.get(id);
        if (!def.has("explosion")) {
            continue;
        }
        Blast& b = blast[id.value];
        b.buildingFactor = combatNum(def, "explosion.buildingFactor", 1.0);
        b.impassableFactor = combatNum(def, "explosion.impassableFactor", 1.0);
        b.wallFactor = combatNum(def, "explosion.wallFactor", 1.0);
        b.fragmentsMin = std::max(1, static_cast<int>(def.integer("explosion.fragmentsMin", 1)));
        b.fragmentsMax = std::max(b.fragmentsMin, static_cast<int>(def.integer("explosion.fragmentsMax", 1)));
        b.fragmentMinDamage = combatNum(def, "explosion.fragmentMinDamage", 1e30);
        b.shock = std::max(0.0f, combatNum(def, "explosion.shock", 1.0));
        b.machine = std::max(0.0f, combatNum(def, "explosion.machineFactor", 1.0));
    }

    for (const DefId id : defs.idsOfKind("Projectiles")) {
        const Def& def = defs.get(id);
        Bullet& b = bullets[id.value];
        b.damageType = defs.idOf("DamageTypes", def.text("projectile.damageDef"));
        b.damage = combatNum(def, "projectile.damageAmountBase", 0.0);
        b.penetration = combatNum(def, "projectile.armorPenetrationBase", 0.0);
        b.speed = combatNum(def, "projectile.speed", 0.0);
        b.stoppingPower = static_cast<float>(def.number("projectile.stoppingPower", 0.5));
        b.pellets = std::max(1, static_cast<int>(def.integer("projectile.pellets", 1)));
        b.pelletSlope = std::max(0.0f, static_cast<float>(def.number("projectile.pelletSlope", 0.0)));
        b.gravityFactor = std::max(0.0f, static_cast<float>(def.number("projectile.gravityFactor", 1.0)));
        b.maxFlight = std::max(0, static_cast<int>(def.integer("projectile.maxFlight", 0)));
        b.thrust = std::max(0.0f, static_cast<float>(def.number("projectile.thrust", 0.0))) / (30.0f * 30.0f);
        b.topSpeed = std::max(0.0f, static_cast<float>(def.number("projectile.topSpeed", 0.0))) / 30.0f;
        if (def.has("bounce")) {
            b.bounce.restitution = std::clamp(static_cast<float>(def.number("bounce.restitution", 0.0)), 0.0f, 0.95f);
            b.bounce.friction = std::clamp(static_cast<float>(def.number("bounce.friction", 0.0)), 0.0f, 1.0f);
            b.bounce.flightFuse = std::max(1, static_cast<int>(def.integer("bounce.flightFuse", 150)));
            b.bounce.bounceFuse = std::max(1, static_cast<int>(def.integer("bounce.bounceFuse", 90)));
        }
        b.valid = b.damageType.valid() && b.speed > 0.0f;
        if (def.has("explosion")) {
            b.blastRadius = combatNum(def, "explosion.radius", 0.0);
            b.blastDamage = combatNum(def, "explosion.damage", 0.0);
            b.blastPenetration = combatNum(def, "explosion.armorPenetration", 0.0);
            b.blastType = defs.idOf("DamageTypes", def.text("explosion.damageDef"));
        }
    }

    struct {
        bool on = false;
        float shotsFactor = 1.0f;
        float gapFactor = 1.0f;
        bool reloads = true;
    } bursts;
    if (const Def* rules = defs.find("Rules", "CombatRules"); rules != nullptr && rules->has("cooldownBursts")) {
        bursts.on = true;
        bursts.shotsFactor = combatNum(*rules, "cooldownBursts.shotsFactor", 1.0);
        bursts.gapFactor = combatNum(*rules, "cooldownBursts.gapFactor", 1.0);
        bursts.reloads = rules->flag("cooldownBursts.reloads", true);
    }
    cooldownBursts = bursts.on;
    if (const Def* rules = defs.find("Rules", "CombatRules"); rules != nullptr && rules->has("reloading")) {
        reloadMagazineIn = std::clamp(static_cast<float>(combatNum(*rules, "reloading.magazineIn", reloadMagazineIn)), 0.0f, 1.0f);
        reloadSettle = std::max(0, static_cast<int>(rules->integer("reloading.settleSteps", reloadSettle)));
    }
    const Def* launcherRules = defs.find("Rules", "CombatRules");
    for (const DefId id : defs.idsOfKind(kCombatThingsKind)) {
        const Def& def = defs.get(id);
        machine[id.value] = def.text("category") == "Pawn" && def.text("race.intelligence", "Humanlike") != "Humanlike" ? 1 : 0;
        if (def.has("verbs.0.defaultProjectile")) {
            Gun& g = guns[id.value];
            g.projectile = defs.idOf("Projectiles", def.text("verbs.0.defaultProjectile"));
            g.range = combatNum(def, "verbs.0.range", 0.0);
            g.minRange = combatNum(def, "verbs.0.minRange", 0.0);
            g.warmup = static_cast<int>(std::lround(def.number("verbs.0.warmupTime")));
            g.cooldown = static_cast<int>(std::lround(def.number("stats.rangedWeaponCooldown")));
            g.burst = std::max(1, static_cast<int>(def.integer("verbs.0.burstShotCount", 1)));
            g.burstGap = static_cast<int>(std::lround(def.number("verbs.0.secondsBetweenBurstShots")));
            g.magnet = def.has("magnet");
            // sneed's cooldown bursts (docs/design/aiming.md "Cooldown bursts"): three times the shots, half the gap
            // between them (half the cooldown for a gun that fired one), the cooldown counted from the first shot and
            // no reloads. Snipers, bows and launchers (`keepBurst`) keep their shots and gaps. A gun with a magazine
            // (docs/design/reloading.md) shoots at the same pace, but its shots come out of the magazine.
            g.magazine = bursts.reloads ? std::max(0, static_cast<int>(def.integer("magazineSize", 0))) : 0;
            g.store = bursts.on && g.magazine == 0;
            if (bursts.on && !def.flag("keepBurst")) {
                const int gap = g.burst > 1 ? g.burstGap : g.cooldown;
                // ours: `storeFactor` times the store (sneed 2026-11-23: the machine pistol holds half).
                const float storeFactor = std::max(0.0f, static_cast<float>(def.number("storeFactor", 1.0)));
                g.burst = std::max(1, static_cast<int>(std::lround(static_cast<float>(g.burst) * bursts.shotsFactor * storeFactor)));
                g.burstGap = std::max(1, static_cast<int>(std::lround(static_cast<float>(gap) * bursts.gapFactor)));
            }
            if (def.has("charge")) {
                g.chargeSeconds = std::max(0.0f, static_cast<float>(def.number("charge.maxSeconds", 0.0)));
                g.chargeDamage = std::max(1.0f, static_cast<float>(def.number("charge.maxDamageFactor", 1.0)));
                g.chargeSlope = std::max(0.0f, static_cast<float>(def.number("charge.fullSlopeFactor", 1.0)));
                g.drawFull = std::max(0.0f, static_cast<float>(def.number("charge.drawFullSeconds", 0.0)));
                g.drawMin = std::clamp(static_cast<float>(def.number("charge.drawMinPower", 0.1)), 0.01f, 1.0f);
                g.drawMinSpeed = std::clamp(static_cast<float>(def.number("charge.drawMinSpeed", 0.0)), 0.0f, 1.0f);
                g.drawSeconds = std::max(0.0f, static_cast<float>(def.number("charge.drawSeconds", 0.0)));
            }
            if (def.has("throw")) {
                g.throwClip = def.text("throw.clip");
                g.drawClip = def.text("throw.drawClip");
                g.drawRate = std::max(0.1f, static_cast<float>(def.number("throw.drawRate", 1.0)));
            }
            if (g.magazine > 0 && g.burst == 1 && g.burstGap <= 0) {
                g.burstGap = std::max(1, g.cooldown);  // a single shot at a time: the bolt is worked in the cooldown
            }
            const char* acc[4] = {"stats.accuracyTouch", "stats.accuracyShort", "stats.accuracyMedium", "stats.accuracyLong"};
            for (int i = 0; i < 4; ++i) {
                g.accuracy[i] = combatNum(def, acc[i], 1.0);
            }
            g.recoil = combatNum(def, "recoilPerShot", 0.0);
            g.kickRecoveryFactor = std::max(0.01f, static_cast<float>(def.number("recoilRecoveryFactor", 1.0)));
            g.spreadFactor = std::max(0.0f, static_cast<float>(def.number("spreadFactor", 1.0)));
            g.reloadTime = std::max(0, static_cast<int>(std::lround(def.number("reloadTime"))));
            g.reloadTactical = std::max(0, static_cast<int>(std::lround(def.number("reloadTactical", g.reloadTime))));
            g.reloadPerRound = std::max(0, static_cast<int>(std::lround(def.number("reloadPerRound"))));
            g.reloadClip = def.flag("reloadClip");
            for (size_t k = 0; k < def.count("recoilKicks"); ++k) {
                const std::string at = "recoilKicks." + std::to_string(k);
                g.kicks.emplace_back(combatNum(def, at + ".up", 0.0), combatNum(def, at + ".side", 0.0));
            }
            if (g.magazine > 0 && def.has("ammo")) {
                // So many shots of its kind (CombatRules launcherAmmo); a triple launcher's shot is three rockets.
                const int shots = launcherRules != nullptr ? static_cast<int>(launcherRules->integer(("launcherAmmo." + def.text("ammo.kind")).c_str(), 0)) : 0;
                g.ammo = defs.idOf("Things", def.text("ammo.item"));
                g.ammoHolds = g.ammo.valid() ? std::max(0, shots) * std::max(1, static_cast<int>(def.integer("verbs.0.burstShotCount", 1))) : 0;
            }
            g.valid = bullet(g.projectile) != nullptr;
            fedGuns[id.value] = g;
            fedGuns[id.value].magazine = 0;
            fedGuns[id.value].ammoHolds = 0;
            fedGuns[id.value].store = bursts.on;
            if (g.valid) {
                slot[id.value] = static_cast<uint8_t>(def.text("weaponSlot", "Primary") == "Sidearm" ? WeaponSlot::Sidearm
                                                                                                      : WeaponSlot::Primary);
            }
        }
        if (def.has("tools") && !def.has("race") && !def.has("verbs.0.defaultProjectile")) {
            melee[id.value] = 1;
            slot[id.value] = static_cast<uint8_t>(WeaponSlot::Melee);
        }
        if (def.has("verbs.0.defaultProjectile") || melee[id.value] != 0) {
            WeaponHold hold;
            bothHands[id.value] = def.flag("twoHanded") || (holdFor(defs, id, hold) && hold.hands >= 2) ? 1 : 0;
        }
        if (def.has("apparel")) {
            Apparel& a = apparel[id.value];
            for (size_t i = 0; i < def.count("apparel.bodyPartGroups"); ++i) {
                a.groups.push_back(def.textAt("apparel.bodyPartGroups", i));
            }
            a.outerness = static_cast<int>(layerOrder.size());
            a.onBack = def.flag("apparel.onBack") || def.has("visual.backProp");
            for (size_t i = 0; i < def.count("apparel.layers"); ++i) {
                a.layers.push_back(def.textAt("apparel.layers", i));
                const auto at = std::find(layerOrder.begin(), layerOrder.end(), a.layers.back());
                a.outerness = std::min(a.outerness, static_cast<int>(at - layerOrder.begin()));
            }
            a.valid = true;
        }
        if (def.has("race.hitboxes")) {
            const Def* boxes = defs.find("Hitboxes", def.text("race.hitboxes"));
            Kind& k = kinds[id.value];
            k.parts = health.bodyParts(id);
            k.natural = Mitigation::read(def, "naturalMitigation");
            if (boxes == nullptr || k.parts.empty()) {
                continue;
            }
            for (int s = 0; s < 3; ++s) {
                combatReadPose(*boxes, std::string("stances.") + kCombatStanceNames[s], k.parts, k.poses[s]);
            }
            std::vector<uint8_t> named(k.parts.size(), 0);
            for (const Pose& pose : k.poses) {
                for (const Shape& shape : pose.shapes) {
                    named[static_cast<size_t>(shape.part)] = 1;
                }
            }
            k.landsOn.resize(k.parts.size());
            for (size_t p = 0; p < k.parts.size(); ++p) {
                if (named[p] == 0) {
                    continue;
                }
                // The part, then every outside part below it, stopping at parts with their own hitbox.
                for (size_t q = 0; q < k.parts.size(); ++q) {
                    if (k.parts[q].inside || (q != p && named[q] != 0)) {
                        continue;
                    }
                    int up = static_cast<int>(q);
                    while (up >= 0 && static_cast<size_t>(up) != p &&
                           (up == static_cast<int>(q) || named[static_cast<size_t>(up)] == 0)) {
                        up = k.parts[static_cast<size_t>(up)].parent;
                    }
                    if (up >= 0 && static_cast<size_t>(up) == p) {
                        k.landsOn[p].push_back(static_cast<int>(q));
                    }
                }
            }
            k.valid = !k.poses[0].shapes.empty();
            for (const Pose& pose : k.poses) {
                maxReach = std::max(maxReach, pose.reach);
            }
        }
    }

    std::string standard = "Human";
    if (const Def* rules = defs.find("Rules", "CombatRules")) {
        standard = rules->text("standardTarget", standard);
    }
    if (const Kind* target = kind(defs.idOf(kCombatThingsKind, standard))) {
        buildHitShares(*target);
    }
}

namespace {

struct CombatVec {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

float combatDot(const CombatVec& a, const CombatVec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
CombatVec combatSub(const CombatVec& a, const CombatVec& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

// Earliest t in [0, 1] where p + t * d is inside the box, or -1.
float combatSegmentBox(const CombatVec& p, const CombatVec& d, const float* lo, const float* hi) {
    float t0 = 0.0f;
    float t1 = 1.0f;
    const float o[3] = {p.x, p.y, p.z};
    const float v[3] = {d.x, d.y, d.z};
    for (int k = 0; k < 3; ++k) {
        if (std::fabs(v[k]) < 1e-9f) {
            if (o[k] < lo[k] || o[k] > hi[k]) {
                return -1.0f;
            }
            continue;
        }
        float a = (lo[k] - o[k]) / v[k];
        float b = (hi[k] - o[k]) / v[k];
        if (a > b) {
            std::swap(a, b);
        }
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        if (t0 > t1) {
            return -1.0f;
        }
    }
    return t0;
}

// Earliest distance along the unit ray (o, u) to the sphere (c, r), within [0, len]; -1 if none.
float combatRaySphere(const CombatVec& o, const CombatVec& u, const CombatVec& c, float r, float len) {
    const CombatVec oc = combatSub(o, c);
    const float c2 = combatDot(oc, oc) - r * r;
    if (c2 <= 0.0f) {
        return 0.0f;  // starts inside
    }
    const float b = combatDot(oc, u);
    const float h = b * b - c2;
    if (h < 0.0f || b > 0.0f) {
        return -1.0f;
    }
    const float t = -b - std::sqrt(h);
    return t <= len ? t : -1.0f;
}

// Earliest t in [0, 1] where p + t * d touches the capsule (a, b, r), or -1.
float combatSegmentCapsule(const CombatVec& p, const CombatVec& d, const CombatVec& a, const CombatVec& b, float r) {
    const float len = std::sqrt(combatDot(d, d));
    if (len < 1e-9f) {
        return -1.0f;
    }
    const CombatVec u{d.x / len, d.y / len, d.z / len};
    float best = -1.0f;
    const auto keep = [&best](float t) {
        if (t >= 0.0f && (best < 0.0f || t < best)) {
            best = t;
        }
    };
    keep(combatRaySphere(p, u, a, r, len));
    keep(combatRaySphere(p, u, b, r, len));
    const CombatVec ba = combatSub(b, a);
    const float baba = combatDot(ba, ba);
    if (baba > 1e-9f) {
        const CombatVec oa = combatSub(p, a);
        const float bard = combatDot(ba, u);
        const float baoa = combatDot(ba, oa);
        const float rdoa = combatDot(u, oa);
        const float oaoa = combatDot(oa, oa);
        const float qa = baba - bard * bard;
        const float qb = baba * rdoa - baoa * bard;
        const float qc = baba * oaoa - baoa * baoa - r * r * baba;
        if (qc <= 0.0f && baoa >= 0.0f && baoa <= baba) {
            keep(0.0f);  // starts inside the body of the capsule
        } else if (qa > 1e-9f) {
            const float h = qb * qb - qa * qc;
            if (h >= 0.0f) {
                const float t = (-qb - std::sqrt(h)) / qa;
                const float y = baoa + t * bard;
                if (t >= 0.0f && t <= len && y > 0.0f && y < baba) {
                    keep(t);
                }
            }
        }
    }
    return best < 0.0f ? -1.0f : best / len;
}

// a^d for a fractional distance, without pow (every platform must agree): the whole metres by
// multiplying, the rest by a straight line.
float combatPowDistance(float a, float d) {
    const int whole = static_cast<int>(d);
    float result = 1.0f;
    for (int i = 0; i < whole; ++i) {
        result *= a;
    }
    const float rest = d - static_cast<float>(whole);
    return result * (1.0f - rest * (1.0f - a));
}

float combatLerp(float a, float b, float t) { return a + (b - a) * t; }

// A CombatRules value given at Shooting skill 0 and 20, at this skill.
// Past 20 (a skill trait's bonus) the line goes on.
float combatBySkill(const float (&v)[2], int skill) {
    return combatLerp(v[0], v[1], static_cast<float>(std::clamp(skill, 0, kSkillLevelLimit)) / 20.0f);
}

Stance combatStanceOf(const entt::registry& reg, Entity pawn) {
    const Health* health = reg.try_get<Health>(pawn);
    if (health != nullptr && health->incapacitated()) {
        return Stance::Prone;
    }
    const Posture* posture = reg.try_get<Posture>(pawn);
    return posture != nullptr ? posture->stance : Stance::Standing;
}

}  // namespace

void CombatModel::buildHitShares(const Kind& target) {
    // Look at the man from the front through a 2 cm grid and note how far from his chest each
    // point of him is; the share inside a circle is then that area over the circle's.
    const Pose& pose = target.poses[static_cast<int>(Stance::Standing)];
    constexpr float kCell = 0.02f;
    std::vector<float> distances;
    for (int iz = 0; iz < 110; ++iz) {
        for (int iy = -40; iy < 40; ++iy) {
            const float y = (static_cast<float>(iy) + 0.5f) * kCell;
            const float z = (static_cast<float>(iz) + 0.5f) * kCell;
            const CombatVec from{-3.0f, y, z};
            const CombatVec along{6.0f, 0.0f, 0.0f};
            bool hit = false;
            for (const Shape& shape : pose.shapes) {
                const float t = shape.box ? combatSegmentBox(from, along, shape.a, shape.b)
                                          : combatSegmentCapsule(from, along, CombatVec{shape.a[0], shape.a[1], shape.a[2]},
                                                                 CombatVec{shape.b[0], shape.b[1], shape.b[2]}, shape.r);
                hit = hit || t >= 0.0f;
            }
            if (hit) {
                const float dy = y - pose.aim[1];
                const float dz = z - pose.aim[2];
                distances.push_back(std::sqrt(dy * dy + dz * dz));
            }
        }
    }
    std::sort(distances.begin(), distances.end());
    size_t inside = 0;
    for (float radius = 0.02f; radius < 40.0f; radius *= 1.06f) {
        while (inside < distances.size() && distances[inside] <= radius) {
            ++inside;
        }
        const float area = static_cast<float>(inside) * kCell * kCell;
        spreadRadius.push_back(radius);
        hitShare.push_back(std::min(1.0f, area / (3.14159265f * radius * radius)));
    }
}

float CombatModel::radiusFor(float chance) const {
    if (spreadRadius.empty()) {
        return 0.42f / std::sqrt(chance);  // no Human hitboxes: a man as a disc of the same area
    }
    for (size_t k = 1; k < spreadRadius.size(); ++k) {
        if (hitShare[k] < chance) {
            const float span = hitShare[k - 1] - hitShare[k];
            const float t = span > 0.0f ? (hitShare[k - 1] - chance) / span : 0.0f;
            return combatLerp(spreadRadius[k - 1], spreadRadius[k], std::clamp(t, 0.0f, 1.0f));
        }
    }
    return spreadRadius.back();
}

CombatSystem::CombatSystem(Things& things, Map& map, HealthSystem& health)
    : things_(things),
      map_(map),
      health_(health),
      model_(std::make_unique<CombatModel>(things.defs(), health)),
      apparelStats_(std::make_unique<ApparelStats>(things.defs())),
      motion_(std::make_unique<BodyMotionSystem>(things, map)) {
    physique_ = PhysiqueRules::read(things.defs());
    windowLintelDm_ = static_cast<float>(WindowNumbers::read(things.defs()).lintelDm);
    motion_->setMass([this](Entity pawn) { return bodySize_ ? bodySize_(pawn) : 1.0f; });
    motion_->setAble([this](Entity pawn) { return !health_.incapacitated(pawn); });
    // Bodies on the ground (downed, knocked down, lying prone) don't stand in the way: they are stepped over. A dead or
    // broken-down machine is a heavy wreck (sneed 2026-12-03: "it should have a corpse like a pawn", solid): it stands in
    // the way until someone carries it off.
    motion_->setSolid([this](Entity pawn) {
        const entt::registry& reg = things_.registry();
        if (health_.incapacitated(pawn)) {
            const Thing* thing = reg.try_get<Thing>(pawn);
            return thing != nullptr && thing->def.valid() && !reg.all_of<HandCarried>(pawn) &&
                   things_.defs().get(thing->def).flag("race.mechanical");
        }
        const Posture& posture = reg.get<Posture>(pawn);
        return posture.stance != Stance::Prone;
    });
    // A wreck's lying footprint: its `race.wreckRadiusM`, else a little more than its standing body (a fallen machine lies
    // stretched out over more ground than it stood on).
    motion_->setWreckRadius([this](Entity pawn) {
        const entt::registry& reg = things_.registry();
        if (!health_.incapacitated(pawn) || reg.all_of<HandCarried>(pawn)) {
            return 0.0f;
        }
        const Thing* thing = reg.try_get<Thing>(pawn);
        if (thing == nullptr || !thing->def.valid() || !things_.defs().get(thing->def).flag("race.mechanical")) {
            return 0.0f;
        }
        const float own = static_cast<float>(things_.defs().get(thing->def).number("race.wreckRadiusM", 0.0));
        return own > 0.0f ? own : motion_->bodyRadius(pawn) * 1.6f;
    });
    motion_->setRadius([this](Entity pawn) {
        const Thing* thing = things_.registry().try_get<Thing>(pawn);
        if (thing == nullptr || !thing->def.valid()) {
            return 0.0f;
        }
        const size_t id = static_cast<size_t>(thing->def.value);
        if (id >= defBodyRadius_.size()) {
            defBodyRadius_.resize(id + 1, -1.0f);
        }
        if (defBodyRadius_[id] < 0.0f) {
            defBodyRadius_[id] = std::max(0.0f, static_cast<float>(things_.defs().get(thing->def).number("race.bodyRadiusM", 0.0)));
        }
        return defBodyRadius_[id];
    });
    // Cached per def (2026-12-21: melee reach asks it per pair every step in a crowd fight).
    motion_->setHasClips([this, humanlike = std::vector<int8_t>()](Entity pawn) mutable {
        const Thing* thing = things_.registry().try_get<Thing>(pawn);
        if (thing == nullptr || thing->category != ThingCategory::Pawn || !thing->def.valid()) {
            return false;
        }
        const size_t id = static_cast<size_t>(thing->def.value);
        if (id >= humanlike.size()) {
            humanlike.resize(id + 1, -1);
        }
        if (humanlike[id] < 0) {
            humanlike[id] = things_.defs().get(thing->def).text("race.intelligence", "Humanlike") == "Humanlike" ? 1 : 0;
        }
        return humanlike[id] == 1;
    });
    motion_->setHeight([this](Entity pawn) {
        const PawnLooks* looks = things_.registry().try_get<PawnLooks>(pawn);
        return looks != nullptr ? looks->height : 0.0f;
    });
}

CombatSystem::~CombatSystem() = default;

namespace {

// The talent for bigger magazines (`magazine`): more rounds in one, rounded; a gun without one gets them in its store.
void combatMoreRounds(CombatModel::Gun& gun, float factor) {
    if (factor == 1.0f) {
        return;
    }
    if (gun.magazine > 0) {
        gun.magazine = std::max(1, static_cast<int>(std::lround(static_cast<float>(gun.magazine) * factor)));
    } else if (gun.store) {
        gun.burst = std::max(1, static_cast<int>(std::lround(static_cast<float>(gun.burst) * factor)));
    }
}

// What is left with a launcher, the loaded rounds included (only for a gun with `ammoHolds`): full until it is fired.
int combatAmmoLeft(const entt::registry& reg, Entity weapon, const CombatModel::Gun& gun) {
    const WeaponAmmo* ammo = reg.try_get<WeaponAmmo>(weapon);
    return ammo != nullptr ? std::clamp(ammo->left, 0, gun.ammoHolds) : gun.ammoHolds;
}

// The rounds a full reload ends with: the magazine, or less when that is all a launcher has left.
int combatCanLoad(const entt::registry& reg, Entity weapon, const CombatModel::Gun& gun) {
    return gun.ammoHolds > 0 ? std::min(gun.magazine, combatAmmoLeft(reg, weapon, gun)) : gun.magazine;
}

// The gun of a weapon item with its fitted parts' factors put on (P4, docs/design/repair.md): the def's own gun when it
// has no parts, else `scratch` changed. Accuracy is not in the copy (the spread asks `WeaponMods` itself).
// `store` is its holder's talent for bigger magazines (1 for none).
const CombatModel::Gun* combatGunOf(const CombatModel& model, const entt::registry& reg, Entity pawn, Entity weapon, CombatModel::Gun& scratch, float store) {
    const Thing* holder = reg.valid(pawn) ? reg.try_get<Thing>(pawn) : nullptr;
    const bool fed = holder != nullptr && holder->def.value < model.machine.size() && model.machine[holder->def.value] != 0;
    const DefId gunDef = reg.get<Thing>(weapon).def;
    const CombatModel::Gun* base = fed ? model.fedGun(gunDef) : model.gun(gunDef);
    const WeaponMods* mods = base != nullptr ? reg.try_get<WeaponMods>(weapon) : nullptr;
    if (base == nullptr || (mods == nullptr && store == 1.0f)) {
        return base;
    }
    scratch = *base;
    if (mods == nullptr) {
        combatMoreRounds(scratch, store);
        return &scratch;
    }
    scratch.range *= mods->range;
    if (base->magazine > 0) {
        const int scaled = static_cast<int>(std::lround(static_cast<float>(base->magazine) * mods->magazine));
        scratch.magazine = mods->magazine > 1.0f ? std::max(base->magazine + 1, scaled) : std::max(1, scaled);
    }
    if (base->store) {  // cooldown bursts: an extended magazine holds more shots in the store
        const int scaled = static_cast<int>(std::lround(static_cast<float>(base->burst) * mods->magazine));
        scratch.burst = mods->magazine > 1.0f ? std::max(base->burst + 1, scaled) : std::max(1, scaled);
    }
    scratch.reloadTime = static_cast<int>(std::lround(static_cast<float>(base->reloadTime) * mods->reload));
    scratch.reloadTactical = static_cast<int>(std::lround(static_cast<float>(base->reloadTactical) * mods->reload));
    scratch.reloadPerRound = static_cast<int>(std::lround(static_cast<float>(base->reloadPerRound) * mods->reload));
    scratch.cooldown = static_cast<int>(std::lround(static_cast<float>(base->cooldown) * mods->cooldown));
    scratch.warmup = static_cast<int>(std::lround(static_cast<float>(base->warmup) * mods->warmup));
    scratch.recoil *= mods->recoil;
    for (auto& kick : scratch.kicks) {
        kick.first *= mods->recoil;
        kick.second *= mods->recoil;
    }
    combatMoreRounds(scratch, store);
    return &scratch;
}

}  // namespace

int CombatSystem::shootingSkill(Entity pawn) const {
    // The careful shooter's +5 and the trigger-happy one's -5 count as skill levels (docs/design/traits.md).
    // A gunlink or a cyberscope adds its own.
    const int bonus = static_cast<int>(std::lround((traits_ != nullptr ? traits_->of(pawn).shootingSkill : 0.0f) +
                                                   apparelStats_->gunAids(things_.registry(), pawn).skill));
    if (const Colonist* colonist = things_.registry().try_get<Colonist>(pawn)) {
        for (const SkillRecord& skill : colonist->skills) {
            if (skill.def == "Shooting") {
                return std::clamp(skill.level + bonus, 0, kSkillLevelLimit);
            }
        }
    }
    return std::clamp(model_->defaultSkill + bonus, 0, 20);
}

float CombatSystem::spread(DefId weapon, int skill, float distance, bool player, float accuracyFactor) const {
    const CombatModel::Gun* gun = model_->gun(weapon);
    if (gun == nullptr) {
        return 0.0f;
    }
    const auto gunAccuracy = [&](float d) {
        const float* at = model_->accuracyDistance;
        const float* acc = gun->accuracy;
        if (d <= at[0]) {
            return acc[0];
        }
        for (int i = 1; i < 4; ++i) {
            if (d <= at[i]) {
                return combatLerp(acc[i - 1], acc[i], (d - at[i - 1]) / (at[i] - at[i - 1]));
            }
        }
        return acc[3];
    };
    if (player) {
        // The gun's best accuracy at any distance (a pistol is as true as a rifle up close; its poor long-range numbers
        // are RimWorld's stand-in for a shooter's wobble, which the player supplies), as if aimed at 25 m.
        const float d = model_->playerSpreadDistance;
        const float best = std::max(std::max(gun->accuracy[0], gun->accuracy[1]), std::max(gun->accuracy[2], gun->accuracy[3]));
        const float hit = std::clamp(best * accuracyFactor, model_->minHitChance, 1.0f);
        return model_->radiusFor(hit) / d * model_->playerSpreadFactor;
    }
    const float d = std::max(distance, 1.0f);
    // Past 20 (a skill trait's bonus) each level adds what the 19-to-20 step added, short of certainty.
    float perShot = model_->accuracyBySkill[std::clamp(skill, 0, 20)];
    if (skill > 20) {
        perShot = std::min(0.995f, perShot + (model_->accuracyBySkill[20] - model_->accuracyBySkill[19]) * static_cast<float>(skill - 20));
    }
    const float shooter = combatPowDistance(perShot, d);
    const float hit = std::clamp(shooter * gunAccuracy(d) * accuracyFactor, model_->minHitChance, 1.0f);
    return model_->radiusFor(hit) / d;
}

float CombatSystem::skillTierHit(Entity pawn, int skill) const {
    const entt::registry& reg = things_.registry();
    if (model_->hitTiers.empty() || !reg.all_of<Colonist>(pawn) || reg.all_of<PlayerControl>(pawn)) {
        return -1.0f;
    }
    float hit = model_->hitTiers.front().second;
    for (const auto& [from, chance] : model_->hitTiers) {
        if (skill >= from) {
            hit = chance;
        }
    }
    return hit;
}

float CombatSystem::liftOf(Entity pawn) const {
    return rideLift(things_.registry(), pawn) + (aloft_ ? aloft_(pawn) : 0.0f);
}

float CombatSystem::standsTall(Entity pawn) const {
    const Thing* thing = things_.registry().try_get<Thing>(pawn);
    const CombatModel::Kind* kind = thing != nullptr ? model_->kind(thing->def) : nullptr;
    return kind != nullptr ? kind->poses[static_cast<int>(Stance::Standing)].top * hitboxScale(pawn) : 1.8f;
}

bool CombatSystem::aimPoint(Entity pawn, float& x, float& y, float& z) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Thing, Position, Posture>(pawn)) {
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    const Posture& posture = reg.get<Posture>(pawn);
    const CombatModel::Kind* kind = model_->kind(reg.get<Thing>(pawn).def);
    const float ground = map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level)) + liftOf(pawn);
    if (kind == nullptr) {
        x = pos.x;
        y = pos.y;
        z = ground + eyeHeight(combatStanceOf(reg, pawn)) * 0.7f;
        return true;
    }
    const float* a = kind->poses[static_cast<int>(combatStanceOf(reg, pawn))].aim;
    const float k = hitboxScale(pawn);
    x = pos.x + k * (a[0] * posture.facingX - a[1] * posture.facingY);
    y = pos.y + k * (a[0] * posture.facingY + a[1] * posture.facingX);
    z = ground + k * a[2];
    return true;
}

float CombatSystem::hitboxScale(Entity pawn) const {
    // The stock hitboxes are a 1.80 m man; bodies are drawn at their own height (PawnLooks), so the boxes grow and
    // shrink with them, the way Unreal scales the mesh.
    const entt::registry& reg = things_.registry();
    const PawnLooks* looks = reg.valid(pawn) ? reg.try_get<PawnLooks>(pawn) : nullptr;
    return looks != nullptr && looks->height > 0.0f ? std::clamp(looks->height, 0.5f, 1.5f) : 1.0f;
}

int CombatSystem::hitboxPart(Entity pawn, const std::string& label) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Thing>(pawn)) {
        return -1;
    }
    const CombatModel::Kind* kind = model_->kind(reg.get<Thing>(pawn).def);
    if (kind == nullptr) {
        return -1;
    }
    for (const CombatModel::Pose& pose : kind->poses) {
        for (const CombatModel::Shape& shape : pose.shapes) {
            if (shape.part >= 0 && static_cast<size_t>(shape.part) < kind->parts.size() &&
                kind->parts[static_cast<size_t>(shape.part)].label == label) {
                return shape.part;
            }
        }
    }
    return -1;
}

void CombatSystem::shotHeights(Entity pawn, Stance stance, float& muzzle, float& aim) const {
    const entt::registry& reg = things_.registry();
    const CombatModel::Kind* kind = reg.valid(pawn) && reg.all_of<Thing>(pawn) ? model_->kind(reg.get<Thing>(pawn).def) : nullptr;
    if (kind == nullptr) {
        muzzle = liftOf(pawn) + eyeHeight(stance) - 0.15f;  // as `fire` and `aimPoint` without hitboxes
        aim = liftOf(pawn) + eyeHeight(stance) * 0.7f;
        return;
    }
    const float k = hitboxScale(pawn);
    muzzle = kind->poses[static_cast<int>(stance)].muzzle * k + liftOf(pawn);
    aim = kind->poses[static_cast<int>(stance)].aim[2] * k + liftOf(pawn);
}

bool CombatSystem::hitboxesOf(Entity pawn, std::vector<HitboxView>& out) const {
    out.clear();
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Thing, Position, Posture>(pawn)) {
        return false;
    }
    const Health* health = reg.try_get<Health>(pawn);
    const CombatModel::Kind* kind = model_->kind(reg.get<Thing>(pawn).def);
    if (kind == nullptr || (health != nullptr && health->dead && !health_.takesCorpseHits(pawn))) {
        return false;  // (a corpse that can still be cut up lies there to be hit, sneed 2026-11-19)
    }
    const Position& pos = reg.get<Position>(pawn);
    const Posture& posture = reg.get<Posture>(pawn);
    const float ground = map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level)) + liftOf(pawn);
    const float fx = posture.facingX;
    const float fy = posture.facingY;
    const float k = hitboxScale(pawn);
    const auto world = [&](const float* l, float& wx, float& wy, float& wz) {
        wx = pos.x + k * (l[0] * fx - l[1] * fy);
        wy = pos.y + k * (l[0] * fy + l[1] * fx);
        wz = ground + k * l[2];
    };
    for (const CombatModel::Shape& shape : kind->poses[static_cast<int>(combatStanceOf(reg, pawn))].shapes) {
        // A part at 0 that is still on the body (an arm or leg at 0 stays on: body zones) is still there to hit, so
        // damage keeps piling up past 0 until it comes off (sneed, 2026-11-22). Only a part that is gone has no box.
        if (!health_.hasPart(pawn, shape.part)) {
            continue;
        }
        HitboxView v;
        v.part = shape.part;
        v.box = shape.box;
        v.forwardX = fx;
        v.forwardY = fy;
        if (shape.box) {
            const float centre[3] = {0.5f * (shape.a[0] + shape.b[0]), 0.5f * (shape.a[1] + shape.b[1]),
                                     0.5f * (shape.a[2] + shape.b[2])};
            world(centre, v.ax, v.ay, v.az);
            v.bx = 0.5f * k * (shape.b[0] - shape.a[0]);
            v.by = 0.5f * k * (shape.b[1] - shape.a[1]);
            v.bz = 0.5f * k * (shape.b[2] - shape.a[2]);
        } else {
            world(shape.a, v.ax, v.ay, v.az);
            world(shape.b, v.bx, v.by, v.bz);
            v.radius = shape.r * k;
        }
        out.push_back(v);
    }
    return true;
}

namespace {

// Where a line from (ax, ay) along (dx, dy), t from 0 to 1, first enters a circle of radius r round the origin: t, or -1
// if it misses or starts inside.
float combatSegmentCircle(float ax, float ay, float dx, float dy, float r) {
    const float a = dx * dx + dy * dy;
    const float b = 2.0f * (ax * dx + ay * dy);
    const float c = ax * ax + ay * ay - r * r;
    if (a <= 1.0e-12f || c <= 0.0f) {
        return -1.0f;
    }
    const float disc = b * b - 4.0f * a * c;
    if (disc < 0.0f) {
        return -1.0f;
    }
    return (-b - std::sqrt(disc)) / (2.0f * a);
}

}  // namespace

float CombatSystem::traceReach() const {
    return model_->maxReach * 1.5f + 0.01f;
}

TraceHit CombatSystem::trace(float ax, float ay, float az, float bx, float by, float bz, int level, Entity skipPawn,
                             CellPos skipCell, bool pawns, const DrawnAim* drawn, bool trees,
                             const std::vector<Entity>* only, bool world) const {
    // In or out of the insect lair: up to the mouth on one level, from there on the other. Each part stays on its own level
    // whatever the rounding says about its ends: a line that starts right at the mouth would else be cut again and again.
    if (map_.hasDeepLevel() && (level == 0 || level == Map::kDeepLevel)) {
        float cross = 0.0f;
        const int beyond = map_.levelAcross(ax, ay, bx, by, level);
        if (beyond != level && map_.throughMouth(ax, ay, bx, by, cross)) {
            const float past = std::min(1.0f, cross + 1.0e-3f);
            const float mx = ax + (bx - ax) * past;
            const float my = ay + (by - ay) * past;
            const float mz = az + (bz - az) * past;
            if (mz < map_.lair().ceilingAt(mx, my)) {
                TraceHit near = traceOn(ax, ay, az, ax + (bx - ax) * cross * 0.999f, ay + (by - ay) * cross * 0.999f, az + (bz - az) * cross * 0.999f, level,
                                        skipPawn, skipCell, pawns, drawn, trees, only, world);
                if (near.kind != ProjectileHitKind::None) {
                    near.t *= cross * 0.999f;
                    return near;
                }
                TraceHit rest = traceOn(mx, my, mz, bx, by, bz, beyond, skipPawn, skipCell, pawns, drawn, trees, only, world);
                rest.t = past + (1.0f - past) * rest.t;
                return rest;
            }
        }
    }
    return traceOn(ax, ay, az, bx, by, bz, level, skipPawn, skipCell, pawns, drawn, trees, only, world);
}

TraceHit CombatSystem::traceOn(float ax, float ay, float az, float bx, float by, float bz, int level, Entity skipPawn,
                               CellPos skipCell, bool pawns, const DrawnAim* drawn, bool trees,
                               const std::vector<Entity>* only, bool world) const {
    TraceHit best;
    const float dx = bx - ax;
    const float dy = by - ay;
    const float dz = bz - az;
    const auto at = [&](float t, TraceHit& h) {
        h.t = t;
        h.x = ax + dx * t;
        h.y = ay + dy * t;
        h.z = az + dz * t;
    };

    // The ground and what stands on it, cell by cell along the line (a grid walk).
    if (world) {
        int cx = static_cast<int>(std::floor(ax));
        int cy = static_cast<int>(std::floor(ay));
        const int stepX = dx > 0.0f ? 1 : -1;
        const int stepY = dy > 0.0f ? 1 : -1;
        constexpr float kFar = std::numeric_limits<float>::max();
        const float deltaX = dx != 0.0f ? 1.0f / std::fabs(dx) : kFar;
        const float deltaY = dy != 0.0f ? 1.0f / std::fabs(dy) : kFar;
        float nextX = dx != 0.0f ? (static_cast<float>(cx + (dx > 0.0f ? 1 : 0)) - ax) / dx : kFar;
        float nextY = dy != 0.0f ? (static_cast<float>(cy + (dy > 0.0f ? 1 : 0)) - ay) / dy : kFar;
        float tIn = 0.0f;
        const int cells = static_cast<int>(std::fabs(dx) + std::fabs(dy)) + 3;
        for (int i = 0; i < cells; ++i) {
            const CellPos c{cx, cy, level};
            if (!map_.inBounds(c)) {
                break;
            }
            const float tOut = std::min(std::min(nextX, nextY), 1.0f);
            const float z0 = az + dz * tIn;
            const float z1 = az + dz * tOut;
            uint8_t obstacle = map_.obstacleDm(c);
            bool rock = map_.terrain(c) == Terrain::Rock;
            if (map_.hasSkyLevel() && std::min(z0, z1) > map_.groundHeight(c) + (level == Map::kSkyLevel ? 2.4f : (rock ? map_.rockHeight(c) : 0.0f) + 14.0f)) {
                obstacle = 0;  // far over it, up among the floating rocks
                rock = false;
            }
            if (obstacle > 0 && trees && city_.ray && map_.buildingAt(c) == kNoEntity && city_.breakable(c)) {
                obstacle = 0;  // the houses' own shapes stop it, below
            }
            if (rock) {
                at(tIn, best);
                best.kind = ProjectileHitKind::Rock;
                break;
            }
            if (obstacle > 0 && !(c == skipCell)) {
                const float top = obstacle == kObstacleTallDm ? kFar : map_.groundHeight(c) + 0.1f * static_cast<float>(obstacle);
                if (std::min(z0, z1) < top) {
                    const float t = z0 < top ? tIn : tIn + (tOut - tIn) * (z0 - top) / (z0 - z1);
                    at(t, best);
                    best.kind = ProjectileHitKind::Building;
                    best.thing = map_.buildingAt(c);
                    break;
                }
                // A window (docs/design/windows.md): the wall counts up to the sill, and again above the lintel.
                const Entity wall = obstacle == kObstacleTallDm ? kNoEntity : map_.buildingAt(c);
                const entt::registry& walls = things_.registry();
                const Window* window = wall != kNoEntity && walls.valid(wall) ? walls.try_get<Window>(wall) : nullptr;
                if (window != nullptr) {
                    // A glass house wall (docs/design/glass-houses.md) is glass up to its own top rail.
                    const Def& wallDef = things_.defs().get(walls.get<Thing>(wall).def);
                    const float lintelDm = wallDef.has("building.glazed") ? static_cast<float>(wallDef.number("building.glazed.lintelDm", 30.0)) : windowLintelDm_;
                    const float lintel = map_.groundHeight(c) + 0.1f * lintelDm;
                    if (std::max(z0, z1) > lintel) {
                        const float t = z0 > lintel ? tIn : tIn + (tOut - tIn) * (lintel - z0) / (z1 - z0);
                        at(t, best);
                        best.kind = ProjectileHitKind::Building;
                        best.thing = wall;
                        break;
                    }
                    if (!window->broken && best.glass == kNoEntity) {
                        best.glass = wall;
                        best.glassT = tIn;
                        best.glassX = ax + dx * tIn;
                        best.glassY = ay + dy * tIn;
                        best.glassZ = z0;
                    }
                }
            }
            // A tree's trunk (docs/design/structure-damage.md): a standing cylinder at the spot Unreal draws the tree.
            if (trees && plants_ != nullptr && model_->tracesMeetTrees && level == 0 && !(c == skipCell) && plants_->has(c)) {
                float tx = 0.0f;
                float ty = 0.0f;
                float radius = 0.0f;
                float height = 0.0f;
                if (plants_->trunkOf(c, tx, ty, radius, height)) {
                    const float t = combatSegmentCircle(ax - tx, ay - ty, dx, dy, radius);
                    if (t >= 0.0f && t <= 1.0f) {
                        const float z = az + dz * t;
                        const float base = map_.heightAt(tx, ty);
                        if (z >= base - 0.05f && z <= base + height) {
                            at(t, best);
                            best.kind = ProjectileHitKind::Plant;
                            best.cell = c;
                            break;
                        }
                    }
                }
            }
            const float g0 = map_.heightAt(ax + dx * tIn, ay + dy * tIn, Map::footLevel(level));
            const float g1 = map_.heightAt(ax + dx * tOut, ay + dy * tOut, Map::footLevel(level));
            if (z1 < g1) {
                const float above0 = z0 - g0;
                const float above1 = z1 - g1;
                const float t = above0 <= 0.0f ? tIn : tIn + (tOut - tIn) * above0 / (above0 - above1);
                at(t, best);
                best.kind = ProjectileHitKind::Ground;
                break;
            }
            // The lair's ceiling.
            if (level == Map::kDeepLevel && z1 > z0 && z1 > map_.lair().ceilingAt(ax + dx * tOut, ay + dy * tOut)) {
                at(tOut, best);
                best.kind = ProjectileHitKind::Rock;
                break;
            }
            if (tOut >= 1.0f) {
                break;
            }
            if (nextX < nextY) {
                cx += stepX;
                tIn = nextX;
                nextX += deltaX;
            } else {
                cy += stepY;
                tIn = nextY;
                nextY += deltaY;
            }
        }
    }

    if (world && trees && city_.ray && level == 0) {
        float t = 1.0f;
        if (city_.ray(ax, ay, az, bx, by, bz, t) && (best.kind == ProjectileHitKind::None || t < best.t)) {
            at(t, best);
            best.kind = ProjectileHitKind::Building;
            best.thing = kNoEntity;
        }
    }

    // The floating rocks (docs/design/sky-rocks.md). It sets off a little clear of the one it is fired from.
    if (world && map_.hasSkyLevel()) {
        const float whole = std::sqrt(dx * dx + dy * dy + dz * dz);
        const float skip = std::min(0.5f, 0.4f / std::max(0.4f, whole));
        float t = 0.0f;
        if (map_.skyRocks().hit(ax + dx * skip, ay + dy * skip, az + dz * skip, bx, by, bz, &t) && skip + t * (1.0f - skip) < best.t) {
            at(skip + t * (1.0f - skip), best);
            best.kind = ProjectileHitKind::Rock;
            best.thing = kNoEntity;
        }
    }

    // Pawns' hitboxes, nearer than whatever the line met above. Ties go to the lower id so the
    // registry's order can't matter.
    const entt::registry& reg = things_.registry();
    const float len2 = dx * dx + dy * dy;
    const Rider* rides = reg.valid(skipPawn) ? reg.try_get<Rider>(skipPawn) : nullptr;
    const Entity skipMount = rides != nullptr && rides->mount != kNoEntity ? rides->mount : skipPawn;  // nor the horse under it
    const float cullReach = traceReach();
    const float cullReach2 = cullReach * cullReach;
    const auto testPawn = [&](Entity pawn, const Thing& thing, const Position& pos, const Posture& posture) {
        if (pawn == skipPawn || pawn == skipMount || (pos.level != level && !(map_.hasSkyLevel() && Map::levelsMeet(pos.level, level)))) {
            return;
        }
        // Crowd cull (2026-12-21): the same closest-approach test as below with the largest hitbox any body has
        // (every pose's reach, at the 1.5x tallest scale), before the lookups; it never drops a pawn the full test keeps.
        if (drawn == nullptr || pawn != drawn->pawn) {
            const float cx = pos.x - ax;
            const float cy = pos.y - ay;
            const float cs = len2 > 0.0f ? std::clamp((cx * dx + cy * dy) / len2, 0.0f, 1.0f) : 0.0f;
            const float qx = ax + dx * cs - pos.x;
            const float qy = ay + dy * cs - pos.y;
            if (qx * qx + qy * qy > cullReach2) {
                return;
            }
        }
        if (const DodgeRoll* roll = reg.try_get<DodgeRoll>(pawn); roll != nullptr && roll->proof) {
            return;  // rolling out of the way (P2): the bullet goes through
        }
        const Health* health = reg.try_get<Health>(pawn);
        const CombatModel::Kind* kind = model_->kind(thing.def);
        if (kind == nullptr || (health != nullptr && health->dead && !health_.takesCorpseHits(pawn))) {
            return;
        }
        const CombatModel::Pose& pose = kind->poses[static_cast<int>(combatStanceOf(reg, pawn))];
        const float k = hitboxScale(pawn);
        const float ground = map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level)) + liftOf(pawn);
        const float fx = posture.facingX;
        const float fy = posture.facingY;
        // A player's shot at a drawn body part (DrawnAim): passing near the spot the crosshair was on hits that part.
        if (drawn != nullptr && pawn == drawn->pawn && drawn->part >= 0 && health_.hasPart(pawn, drawn->part)) {
            const float sx = pos.x + drawn->dx;
            const float sy = pos.y + drawn->dy;
            const float sz = ground + drawn->up;
            const CombatVec spot{0.0f, 0.0f, 0.0f};
            const float t = combatSegmentCapsule(CombatVec{ax - sx, ay - sy, az - sz}, CombatVec{dx, dy, dz}, spot, spot,
                                                 kDrawnAimRadius);
            if (t >= 0.0f) {
                const bool better = best.kind == ProjectileHitKind::None
                                        ? t <= best.t
                                        : (t < best.t || (t == best.t && best.kind == ProjectileHitKind::Pawn && pawn < best.thing));
                if (better) {
                    // It lands on the spot itself: the drawn body's surface where the crosshair was, not the edge of
                    // the 7 cm allowance round it (the wound and blood go where the player aimed).
                    best.t = t;
                    best.x = sx;
                    best.y = sy;
                    best.z = sz;
                    best.kind = ProjectileHitKind::Pawn;
                    best.thing = pawn;
                    best.part = drawn->part;
                }
                return;  // the drawn body decided this pawn
            }
        }
        // Quick test: the line's closest approach to the pawn on the ground.
        const float px = pos.x - ax;
        const float py = pos.y - ay;
        float s = len2 > 0.0f ? (px * dx + py * dy) / len2 : 0.0f;
        s = std::clamp(s, 0.0f, 1.0f);
        const float ex = ax + dx * s - pos.x;
        const float ey = ay + dy * s - pos.y;
        if (ex * ex + ey * ey > pose.reach * pose.reach * k * k) {
            return;
        }
        if (std::min(az, bz) > ground + pose.top * k || std::max(az, bz) < ground) {
            return;
        }
        // Into the pawn's frame: x forward, y left, z up from the ground under it, shrunk to the stock 1.80 m body
        // (the line's own 0-to-1 measure doesn't change when both are scaled alike).
        const float rx = ax - pos.x;
        const float ry = ay - pos.y;
        const float ik = 1.0f / k;
        const CombatVec lp{(rx * fx + ry * fy) * ik, (-rx * fy + ry * fx) * ik, (az - ground) * ik};
        const CombatVec ld{(dx * fx + dy * fy) * ik, (-dx * fy + dy * fx) * ik, dz * ik};
        for (const CombatModel::Shape& shape : pose.shapes) {
            float t = -1.0f;
            if (shape.box) {
                t = combatSegmentBox(lp, ld, shape.a, shape.b);
            } else {
                t = combatSegmentCapsule(lp, ld, CombatVec{shape.a[0], shape.a[1], shape.a[2]},
                                         CombatVec{shape.b[0], shape.b[1], shape.b[2]}, shape.r);
            }
            const bool better = best.kind == ProjectileHitKind::None
                                    ? t <= best.t
                                    : (t < best.t || (t == best.t && best.kind == ProjectileHitKind::Pawn && pawn < best.thing));
            if (t < 0.0f || !better) {
                continue;
            }
            if (!health_.hasPart(pawn, shape.part)) {
                continue;  // that part is gone: nothing there to hit (a limb at 0 is still on, and takes the bullet)
            }
            at(t, best);
            best.kind = ProjectileHitKind::Pawn;
            best.thing = pawn;
            best.part = shape.part;
        }
    };
    if (pawns && only != nullptr) {
        for (const Entity pawn : *only) {
            const Thing* thing = reg.try_get<Thing>(pawn);
            const Position* pos = reg.try_get<Position>(pawn);
            const Posture* posture = reg.try_get<Posture>(pawn);
            if (thing != nullptr && pos != nullptr && posture != nullptr) {
                testPawn(pawn, *thing, *pos, *posture);
            }
        }
    } else if (pawns) {
        for (const auto [pawn, thing, pos, posture] : reg.view<const Thing, const Position, const Posture>().each()) {
            testPawn(pawn, thing, pos, posture);
        }
    }
    return best;
}

Entity CombatSystem::fire(Entity pawn, float x, float y, float z, float spreadSlope, Rng& rng, float kickUp,
                          float kickSide, bool player) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Gear, Position, Posture>(pawn)) {
        return kNoEntity;
    }
    const Entity weapon = reg.get<Gear>(pawn).weapon;
    if (weapon == kNoEntity || !reg.valid(weapon)) {
        return kNoEntity;
    }
    const DefId weaponDef = reg.get<Thing>(weapon).def;
    const Position pos = reg.get<Position>(pawn);
    const CombatModel::Kind* kind = model_->kind(reg.get<Thing>(pawn).def);
    const Stance stance = combatStanceOf(reg, pawn);
    const float muzzle = kind != nullptr ? kind->poses[static_cast<int>(stance)].muzzle * hitboxScale(pawn) : eyeHeight(stance) - 0.15f;
    // The weapon's quality and stuff, and the shooter's lineage (drow +10%, docs/design/races.md).
    const PawnGenes* genes = reg.try_get<PawnGenes>(pawn);
    Shooter* shooter = reg.try_get<Shooter>(pawn);
    const float charge = shooter != nullptr ? shooter->chargeFactor : 1.0f;
    const float speedScale = shooter != nullptr ? shooter->speedFactor : 1.0f;
    if (shooter != nullptr) {
        shooter->chargeFactor = 1.0f;  // one charged shot
        shooter->speedFactor = 1.0f;
    }
    // The first shot from a full gun, for the talent about it (a gun without a store is always full).
    float opening = talentFactor(pawn, "openingShot");
    if (opening != 1.0f && shooter != nullptr && shooter->storeGun == weapon && shooter->stored >= 0) {
        CombatModel::Gun moddedGun;
        const CombatModel::Gun* gun = combatGunOf(*model_, reg, pawn, weapon, moddedGun, talentFactor(pawn, "magazine"));
        if (gun != nullptr && gun->store && shooter->stored < gun->burst) {
            opening = 1.0f;
        }
    }
    const float damageFactor = opening * rangedDamageFactor(weapon) * (genes != nullptr ? genes->effects.rangedDamage : 1.0f) * charge * talentFactor(pawn, "rangedDamage");
    // How far the charge got (0 none, 1 full) narrows a charged buckshot cone (`charge.fullSlopeFactor`).
    float pelletSlopeScale = 1.0f;
    float chargeShare = 0.0f;
    if (const CombatModel::Gun* chargedGun = model_->gun(weaponDef); chargedGun != nullptr && chargedGun->chargeDamage > 1.0f && charge > 1.0f) {
        chargeShare = std::min(1.0f, (charge - 1.0f) / (chargedGun->chargeDamage - 1.0f));
        pelletSlopeScale = 1.0f + (chargedGun->chargeSlope - 1.0f) * chargeShare;
    }
    const Entity fired = launch(pawn, weaponDef, pos.x, pos.y, map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level)) + liftOf(pawn) + muzzle, pos.level, cellOf(pos), x, y, z,
                  spreadSlope, rng, kickUp, kickSide, &reg.get<Posture>(pawn), damageFactor, pelletSlopeScale, speedScale, player);
    if (chargeShare > 0.0f && fired != kNoEntity && events_ != nullptr && !events_->empty() &&
        events_->back().type == EventType::ShotFired && events_->back().target == fired) {
        events_->back().amount = chargeShare;  // heard: a tap and a full charge sound different (Sound.cpp)
    }
    return fired;
}

Entity CombatSystem::fireFrom(Entity launcher, DefId weapon, float ox, float oy, float oz, int level, CellPos startCell,
                              float x, float y, float z, float spreadSlope, Rng& rng) {
    return launch(launcher, weapon, ox, oy, oz, level, startCell, x, y, z, spreadSlope, rng, 0.0f, 0.0f, nullptr);
}

namespace {
// How steeply a shot leaves to come down on the point aimed at, `flat` metres off and `dz` up, at `v` metres a step under
// the gravity `g` that acts on it. One place for the shot itself and for the path shown before it (lobPath).
float combatLaunchSlope(const CombatModel::Gun& gun, float g, float v, float flat, float dz, bool player) {
    const float v2 = v * v;
    float slope = dz / flat;  // no gravity (a rocket): straight at it
    // The player's crosshair on something past the gun's range (the ground far behind, the sky: sneed 2026-12-04, "it
    // fires too high ... I can't even hit something 5 m in front of me"): straight along the line to it, falling on its
    // way, never lobbed; so is a point out of reach. Bows only: a grenade launcher is meant to lob its shell.
    // A thrown pila too (sneed 2026-12-07: "the throw arc is too high ... I can't hit things 10 m away"): it was lobbed at
    // 45 degrees whenever the crosshair was on the ground behind the target.
    const bool playerBow = player && (gun.drawSeconds > 0.0f || !gun.throwClip.empty());
    const bool straight = playerBow && gun.range > 0.0f && flat > gun.range;
    if (g > 0.0f && straight && !gun.throwClip.empty()) {
        // A throw past its reach: the low arc that comes back onto the line to the crosshair 60% of its range out (11 m
        // for the pila), so it flies flat at chest height through 10 m and carries on; straight along the line it fell
        // into the ground about 9 m out, and an arc to its full range went over a man's head at 10 m.
        const float reach = 0.6f * gun.range;
        const float dzR = dz * reach / flat;
        const float disc = v2 * v2 - g * (g * reach * reach + 2.0f * dzR * v2);
        slope = disc >= 0.0f ? (v2 - std::sqrt(disc)) / (g * reach) : 1.0f;
    } else if (g > 0.0f && !straight) {
        const float disc = v2 * v2 - g * (g * flat * flat + 2.0f * dz * v2);
        // The lower of the two arcs; out of reach, the 45 degree shot that goes furthest (the player's: straight at it).
        slope = disc >= 0.0f ? (v2 - std::sqrt(disc)) / (g * flat) : playerBow ? dz / flat : 1.0f;
    }
    return slope;
}
}  // namespace

Entity CombatSystem::launch(Entity pawn, DefId weaponDef, float ox, float oy, float oz, int level, CellPos startCell,
                            float x, float y, float z, float spreadSlope, Rng& rng, float kickUp, float kickSide,
                            Posture* posture, float damageFactor, float pelletSlopeScale, float speedScale, bool player) {
    entt::registry& reg = things_.registry();
    const CombatModel::Gun* gun = model_->gun(weaponDef);
    if (gun == nullptr) {
        return kNoEntity;
    }
    if (gun->magnet && magnetHook_ && !magnetLaunching_) {
        // The magnet gauntlets: a held thing is flung (launchMagnet, back through here), else a machine in reach is shocked
        // or a thing near the aim is grabbed. A grab or a shock fires no projectile.
        return magnetHook_(pawn, weaponDef, ox, oy, oz, level, startCell, x, y, z, player);
    }
    const CombatModel::Bullet& bullet = *model_->bullet(gun->projectile);

    float dx = x - ox;
    float dy = y - oy;
    const float dz = z - oz;
    float flat = std::sqrt(dx * dx + dy * dy);
    if (flat < 0.01f) {
        dx = posture != nullptr ? posture->facingX : 1.0f;
        dy = posture != nullptr ? posture->facingY : 0.0f;
        flat = 1.0f;
    } else if (posture != nullptr) {
        posture->facingX = dx / flat;
        posture->facingY = dy / flat;
    }
    // Aim above the point so the drop brings the shot onto it (the lower of the two arcs), at the speed it leaves at (a
    // bow drawn short leaves slower, and is aimed for that: bows.md "Aiming").
    const float launchSpeed = bullet.speed * std::clamp(speedScale, 0.01f, 1.0f);
    const float slope = combatLaunchSlope(*gun, model_->gravity * bullet.gravityFactor, launchSpeed, flat, dz, player);
    CombatVec dir{dx / flat, dy / flat, slope};
    float n = std::sqrt(combatDot(dir, dir));
    dir = {dir.x / n, dir.y / n, dir.z / n};

    // Spread: a direction picked evenly in a circle around the aim.
    CombatVec right{dir.y, -dir.x, 0.0f};
    n = std::sqrt(combatDot(right, right));
    right = n > 1e-6f ? CombatVec{right.x / n, right.y / n, 0.0f} : CombatVec{0.0f, -1.0f, 0.0f};
    const CombatVec up{right.y * dir.z - right.z * dir.y, right.z * dir.x - right.x * dir.z,
                       right.x * dir.y - right.y * dir.x};
    if (spreadSlope > 0.0f) {
        float u = 0.0f;
        float w = 0.0f;
        for (int tries = 0; tries < 16; ++tries) {
            const float cu = 2.0f * rng.unit() - 1.0f;
            const float cw = 2.0f * rng.unit() - 1.0f;
            if (cu * cu + cw * cw <= 1.0f) {
                u = cu;
                w = cw;
                break;
            }
        }
        dir = {dir.x + (right.x * u + up.x * w) * spreadSlope, dir.y + (right.y * u + up.y * w) * spreadSlope,
               dir.z + (right.z * u + up.z * w) * spreadSlope};
        n = std::sqrt(combatDot(dir, dir));
        dir = {dir.x / n, dir.y / n, dir.z / n};
    }
    // The player's gun kick (P2): the shot goes up and to the right of the aim.
    if (kickUp != 0.0f || kickSide != 0.0f) {
        dir = {dir.x + right.x * kickSide + up.x * kickUp, dir.y + right.y * kickSide + up.y * kickUp,
               dir.z + right.z * kickSide + up.z * kickUp};
        n = std::sqrt(combatDot(dir, dir));
        dir = {dir.x / n, dir.y / n, dir.z / n};
    }

    // One projectile, or a buckshot load of `pellets` of them: each in its own direction in a cone around the aim.
    const auto spawn = [&](const CombatVec& d, float scale) {
        const Entity shot = reg.create();
        Projectile p;
        p.def = gun->projectile;
        p.weapon = weaponDef;
        p.launcher = pawn;
        p.x = ox;
        p.y = oy;
        p.z = oz;
        p.vx = d.x * launchSpeed;
        p.vy = d.y * launchSpeed;
        p.vz = d.z * launchSpeed;
        p.level = level;
        p.startCell = startCell;
        p.seed = (static_cast<uint64_t>(rng.next()) << 32) | rng.next();
        p.damageFactor = damageFactor;
        p.damageScale = scale;
        reg.emplace<Projectile>(shot, p);
        return shot;
    };
    Entity shot = kNoEntity;
    if (bullet.pellets <= 1) {
        shot = spawn(dir, 1.0f);
    } else {
        const float share = 1.0f / static_cast<float>(bullet.pellets);
        for (int i = 0; i < bullet.pellets; ++i) {
            float u = 0.0f;
            float w = 0.0f;
            for (int tries = 0; tries < 16; ++tries) {
                const float cu = 2.0f * rng.unit() - 1.0f;
                const float cw = 2.0f * rng.unit() - 1.0f;
                if (cu * cu + cw * cw <= 1.0f) {
                    u = cu;
                    w = cw;
                    break;
                }
            }
            CombatVec d{dir.x + (right.x * u + up.x * w) * bullet.pelletSlope * pelletSlopeScale,
                        dir.y + (right.y * u + up.y * w) * bullet.pelletSlope * pelletSlopeScale,
                        dir.z + (right.z * u + up.z * w) * bullet.pelletSlope * pelletSlopeScale};
            const float len = std::sqrt(combatDot(d, d));
            d = {d.x / len, d.y / len, d.z / len};
            const Entity pellet = spawn(d, share);
            if (shot == kNoEntity) {
                shot = pellet;  // the one ShotFired (and the one the caller gets) is the first pellet's
            }
        }
    }
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::ShotFired;
        e.thing = pawn;
        e.def = weaponDef;
        e.target = shot;
        e.x = ox;
        e.y = oy;
        e.z = oz;
        events_->push_back(std::move(e));
    }
    return shot;
}

Entity CombatSystem::launchMagnet(Entity pawn, DefId weaponDef, float ox, float oy, float oz, int level, CellPos startCell,
                                  float x, float y, float z, float speedScale, float damageFactor, bool player, Rng& rng) {
    entt::registry& reg = things_.registry();
    magnetLaunching_ = true;
    const Entity shot = launch(pawn, weaponDef, ox, oy, oz, level, startCell, x, y, z, 0.0f, rng, 0.0f, 0.0f,
                               reg.valid(pawn) ? reg.try_get<Posture>(pawn) : nullptr, damageFactor, 1.0f, speedScale, player);
    magnetLaunching_ = false;
    return shot;
}

bool CombatSystem::isMagnet(DefId def) const {
    const CombatModel::Gun* gun = model_->gun(def);
    return gun != nullptr && gun->magnet;
}

bool CombatSystem::lobs(DefId weaponDef) const {
    const CombatModel::Gun* gun = weaponDef.valid() ? model_->gun(weaponDef) : nullptr;
    const CombatModel::Bullet* bullet = gun != nullptr && !gun->magnet ? model_->bullet(gun->projectile) : nullptr;
    return bullet != nullptr && bullet->blastRadius > 0.0f && bullet->gravityFactor > 0.0f && bullet->thrust <= 0.0f && bullet->pellets <= 1;
}

float CombatSystem::lobRadius(DefId weaponDef) const {
    return lobs(weaponDef) ? model_->bullet(model_->gun(weaponDef)->projectile)->blastRadius : 0.0f;
}

bool CombatSystem::lobPath(Entity pawn, float x, float y, float z, ThrowPath& out) const {
    out = ThrowPath{};
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Gear, Position, Posture, Thing>(pawn)) {
        return false;
    }
    const Entity weapon = reg.get<Gear>(pawn).weapon;
    if (weapon == kNoEntity || !reg.valid(weapon) || !lobs(reg.get<Thing>(weapon).def)) {
        return false;
    }
    // From where fire() would let it go, the way launch() would.
    const CombatModel::Gun& gun = *model_->gun(reg.get<Thing>(weapon).def);
    const CombatModel::Bullet& bullet = *model_->bullet(gun.projectile);
    const Position& pos = reg.get<Position>(pawn);
    const Posture& posture = reg.get<Posture>(pawn);
    const CombatModel::Kind* kind = model_->kind(reg.get<Thing>(pawn).def);
    const Stance stance = combatStanceOf(reg, pawn);
    const float muzzle = kind != nullptr ? kind->poses[static_cast<int>(stance)].muzzle * hitboxScale(pawn) : eyeHeight(stance) - 0.15f;
    LobFlight f;
    f.projectile = gun.projectile;
    f.owner = pawn;
    f.x = pos.x;
    f.y = pos.y;
    f.z = map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level)) + liftOf(pawn) + muzzle;
    f.level = pos.level;
    f.startCell = cellOf(pos);
    f.gravityFactor = bullet.gravityFactor;
    f.most = bullet.maxFlight > 0 ? bullet.maxFlight : model_->maxFlight;
    float dx = x - f.x;
    float dy = y - f.y;
    const float dz = z - f.z;
    float flat = std::sqrt(dx * dx + dy * dy);
    if (flat < 0.01f) {
        dx = posture.facingX;
        dy = posture.facingY;
        flat = 1.0f;
    }
    const float g = model_->gravity * bullet.gravityFactor;
    const float slope = combatLaunchSlope(gun, g, bullet.speed, flat, dz, true);
    const float along = bullet.speed / std::sqrt((dx * dx + dy * dy) / (flat * flat) + slope * slope);
    f.vx = dx / flat * along;
    f.vy = dy / flat * along;
    f.vz = slope * along;
    const float v2 = bullet.speed * bullet.speed;
    flyLob(f, out);
    out.reaches = v2 * v2 - g * (g * flat * flat + 2.0f * dz * v2) >= 0.0f;
    return true;
}

void CombatSystem::flyLob(LobFlight f, ThrowPath& out) const {
    constexpr float kPerSecond = static_cast<float>(kStepsPerRealSecondAt1x);
    const BounceRules rules = bounceRules(f.projectile);
    const float g = model_->gravity * f.gravityFactor;
    const float fromX = f.x;
    const float fromY = f.y;
    out.points.clear();
    out.points.push_back(ThrowPath::Point{f.x, f.y, f.z});
    out.vx = f.vx * kPerSecond;
    out.vy = f.vy * kPerSecond;
    out.vz = f.vz * kPerSecond;
    out.speed = std::sqrt(out.vx * out.vx + out.vy * out.vy + out.vz * out.vz);
    int sinceBounce = -1;
    const auto struck = [&](const TraceHit& hit) {
        f.x = hit.x;
        f.y = hit.y;
        f.z = hit.z;
        out.pawn = hit.kind == ProjectileHitKind::Pawn || hit.kind == ProjectileHitKind::Armor;
        out.hit = hit.thing;
        out.lands = true;
    };
    for (int age = 1; !out.lands; ++age) {
        const float wasX = f.x;
        const float wasY = f.y;
        TraceHit hit;
        if (rules.bounces()) {
            // As a shell or a frag grenade flies: on past every bounce, until its fuse runs out or it meets someone.
            if (sinceBounce >= 0) {
                ++sinceBounce;
            }
            float impactSpeed = 0.0f;
            const BounceResult result = bounceStep(f.x, f.y, f.z, f.vx, f.vy, f.vz, f.level, f.owner, f.startCell,
                                                   f.gravityFactor, rules, hit, impactSpeed);
            if (result == BounceResult::Pawn) {
                struck(hit);
            } else if (result == BounceResult::Gone) {
                break;
            } else {
                if (result == BounceResult::Bounced && sinceBounce < 0) {
                    sinceBounce = 0;
                }
                out.lands = age >= rules.flightFuse || (sinceBounce >= 0 && sinceBounce >= rules.bounceFuse);
            }
        } else {
            const float nx = f.x + f.vx;
            const float ny = f.y + f.vy;
            const float nz = f.z + f.vz - 0.5f * g;
            hit = trace(f.x, f.y, f.z, nx, ny, nz, f.level, f.owner, f.startCell, true, nullptr, true);
            if (hit.kind != ProjectileHitKind::None) {
                struck(hit);
            } else if (age > f.most || !map_.inBounds(CellPos{static_cast<int>(std::floor(nx)), static_cast<int>(std::floor(ny)), f.level})) {
                break;
            } else {
                f.x = nx;
                f.y = ny;
                f.z = nz;
                f.vz -= g;
            }
        }
        f.level = map_.levelAcross(wasX, wasY, f.x, f.y, f.level);
        out.points.push_back(ThrowPath::Point{f.x, f.y, f.z});
    }
    out.x = f.x;
    out.y = f.y;
    out.z = f.z;
    out.hitSpeed = std::sqrt(f.vx * f.vx + f.vy * f.vy + f.vz * f.vz) * kPerSecond;
    out.metres = std::sqrt((f.x - fromX) * (f.x - fromX) + (f.y - fromY) * (f.y - fromY));
    out.seconds = static_cast<float>(out.points.size() - 1) / kPerSecond;
}

float CombatSystem::bulletSpeed(DefId weaponDef) const {
    const CombatModel::Gun* gun = model_->gun(weaponDef);
    const CombatModel::Bullet* bullet = gun != nullptr ? model_->bullet(gun->projectile) : nullptr;
    return bullet != nullptr ? bullet->speed : 0.0f;
}

float CombatSystem::chargeFactorFor(DefId weaponDef, float seconds) const {
    const CombatModel::Gun* gun = model_->gun(weaponDef);
    if (gun == nullptr || gun->chargeSeconds <= 0.0f || !(seconds > 0.0f)) {
        return 1.0f;
    }
    return 1.0f + (gun->chargeDamage - 1.0f) * std::min(1.0f, seconds / gun->chargeSeconds);
}

float CombatSystem::drawPowerFor(Entity pawn, DefId weaponDef, float seconds) const {
    const CombatModel::Gun* gun = model_->gun(weaponDef);
    if (gun == nullptr || gun->drawFull <= 0.0f) {
        return 1.0f;
    }
    const float speed = std::max(0.1f, health_.attackSpeedFactor(pawn));
    const float held = std::isfinite(seconds) ? std::max(0.0f, seconds) : 0.0f;
    return std::clamp(held * speed / gun->drawFull, gun->drawMin, 1.0f);
}

float CombatSystem::drawSpeedFor(DefId weaponDef, float power) const {
    const CombatModel::Gun* gun = model_->gun(weaponDef);
    if (gun == nullptr || gun->drawFull <= 0.0f) {
        return 1.0f;
    }
    const float p = std::clamp(std::isfinite(power) ? power : 1.0f, 0.0f, 1.0f);
    return gun->drawMinSpeed + (1.0f - gun->drawMinSpeed) * p;
}

float CombatSystem::bowDrawSeconds(Entity pawn, DefId weaponDef) const {
    const CombatModel::Gun* gun = model_->gun(weaponDef);
    if (gun == nullptr || gun->drawFull <= 0.0f || gun->drawSeconds <= 0.0f) {
        return 0.0f;
    }
    return gun->drawSeconds / std::max(0.1f, health_.attackSpeedFactor(pawn));
}

bool CombatSystem::shoot(Entity pawn, Entity target, float x, float y, float z, bool player, std::string* why,
                         const DrawnAim* drawn) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!things_.spawned(pawn) || !reg.all_of<Posture>(pawn)) {
        return fail("that is not a pawn on the map");
    }
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (gear == nullptr || gear->weapon == kNoEntity || model_->gun(reg.get<Thing>(gear->weapon).def) == nullptr) {
        return fail("that pawn has no gun");
    }
    if (health_.incapacitated(pawn)) {
        return fail("that pawn can't shoot (downed or dead)");
    }
    if (reg.all_of<KnockedDown>(pawn)) {
        return fail("that pawn is knocked down");
    }
    if (reg.all_of<Stunned>(pawn)) {
        return fail("that pawn is stunned");
    }
    if (target != kNoEntity && (target == pawn || !things_.spawned(target) || !reg.all_of<Posture>(target))) {
        return fail("the target is not a pawn on the map");
    }
    if (rollLocked(pawn)) {
        return fail("rolling");
    }
    if (switching(pawn)) {
        return fail("switching weapons");
    }
    if (isDressing(reg, pawn)) {
        return fail("putting on armour");
    }
    if (reg.all_of<Blocking>(pawn)) {
        return fail("holding up a shield");
    }
    Shooter& s = reg.get_or_emplace<Shooter>(pawn);
    if (s.phase == ShotPhase::Reloading && !(player && stopReload(pawn))) {
        return fail("reloading");  // (the player's trigger ends a reload one round at a time)
    }
    if (s.phase == ShotPhase::Firing || s.phase == ShotPhase::Cooling) {
        return fail("not ready to fire yet");
    }
    if (s.throwStage != 0) {
        return fail("drawing the next one");
    }
    CombatModel::Gun moddedGun;
    const CombatModel::Gun& gun = *combatGunOf(*model_, reg, pawn, gear->weapon, moddedGun, talentFactor(pawn, "magazine"));
    if (gun.store) {
        storeFor(s, gear->weapon);
        if (s.stored == 0) {
            return fail("not ready to fire yet");
        }
    }
    if (gun.magazine > 0 && roundsLeft(pawn) <= 0) {
        if (outOfAmmo(pawn, gear->weapon) && !loadAmmoFromBag(pawn)) {
            return fail("no ammo left: load it from a crate");
        }
        startReload(pawn, s, gear->weapon, 0);
        return fail("reloading");
    }
    s.target = target;
    s.aimX = x;
    s.aimY = y;
    s.aimZ = z;
    s.player = player;
    s.drawn = DrawnAim{};
    if (player && drawn != nullptr && drawn->pawn != pawn && drawn->part >= 0 && things_.spawned(drawn->pawn) &&
        reg.all_of<Posture>(drawn->pawn) && std::isfinite(drawn->dx) && std::isfinite(drawn->dy) &&
        std::isfinite(drawn->up)) {
        s.drawn = *drawn;
    }
    if (s.phase == ShotPhase::Ready || player) {
        // Cooldown bursts: the player fires one shot a pull (held, one every gap), a fighter what the store holds.
        s.shotsLeft = player && model_->cooldownBursts ? 1
                      : gun.store                      ? (s.stored < 0 ? gun.burst : s.stored)
                      : gun.magazine > 0               ? std::min(gun.burst, roundsLeft(pawn))
                                                       : gun.burst;
        // Trigger-happy pawns spend half the aiming time, careful shooters a quarter more (TraitStats).
        // Worn armour's weight slows aiming, cooldown and reloading (docs/design/armour.md).
        const float armourTime = attackTimeFactor(pawn);
        const int warmup = static_cast<int>(std::lround(static_cast<float>(gun.warmup) * armourTime * apparelStats_->gunAids(reg, pawn).aiming *
                                                        (traits_ != nullptr ? traits_->of(pawn).aimDelayFactor : 1.0f)));
        s.phase = player || warmup <= 0 ? ShotPhase::Firing : ShotPhase::Aiming;
        s.stepsLeft = player ? 0 : warmup;
    }
    return true;
}

bool CombatSystem::setStance(Entity pawn, Stance stance) {
    Posture* posture = things_.registry().try_get<Posture>(pawn);
    if (posture == nullptr || things_.registry().any_of<KnockedDown, Stunned>(pawn)) {
        return false;
    }
    posture->stance = stance;
    return true;
}

DefId CombatSystem::playingClip(Entity pawn) const {
    const BodyMotion* m = things_.registry().valid(pawn) ? things_.registry().try_get<BodyMotion>(pawn) : nullptr;
    return m != nullptr ? m->clip : DefId{};
}

// A thrown weapon's wind-up (sneed 2026-12-04, the pila: "this is how pila is thrown"): the throw clip plays, timed so
// its hitSeconds (the weapon leaving the hand) comes on the step the shot goes. The player keeps the feet (the throw is
// drawn over the walk); a fighter's whole body throws. False when there is nothing to play (an ordinary gun, an animal,
// a clip not measured): the shot goes at once.
bool CombatSystem::startThrow(Entity pawn, Shooter& s, const std::string& throwClip) {
    if (throwClip.empty() || !motion_->hasClips(pawn)) {
        return false;
    }
    const MotionClip* c = motion_->clip(throwClip);
    entt::registry& reg = things_.registry();
    if (c == nullptr || !(c->hitSeconds > 0.0f) || !reg.all_of<Position, Posture>(pawn)) {
        return false;
    }
    const Position& pos = reg.get<Position>(pawn);
    float fx = s.aimX - pos.x;
    float fy = s.aimY - pos.y;
    const float flat = std::sqrt(fx * fx + fy * fy);
    if (flat > 0.01f) {
        fx /= flat;
        fy /= flat;
    } else {
        fx = reg.get<Posture>(pawn).facingX;
        fy = reg.get<Posture>(pawn).facingY;
    }
    const float factor = attackTimeFactor(pawn) / std::max(0.1f, health_.attackSpeedFactor(pawn));
    const int steps = std::max(2, static_cast<int>(std::lround(c->hitSeconds * static_cast<float>(kStepsPerRealSecondAt1x) * factor)));
    if (!motion_->playTimed(pawn, c->def, c->hitSeconds, steps, fx, fy, true)) {
        return false;
    }
    motion_->setLayers(pawn, false, s.player);
    if (s.player) {
        motion_->walkUnder(pawn);
    }
    s.throwStage = 1;
    s.stepsLeft = steps;
    ++throws_;
    return true;
}

// After a throw: once the throw clip has played out the next weapon comes off the back (the draw clip on the upper
// body, the feet free), and when that is done the hand is ready again (sneed 2026-12-04: "when the pila is thrown
// another is drawn").
void CombatSystem::updateThrowDraw(Entity pawn, Shooter& s, const std::string& throwClip, const std::string& drawClip, float drawRate) {
    if (throwClip.empty()) {
        s.throwStage = 0;  // the weapon changed: nothing to draw
        return;
    }
    const DefId playing = playingClip(pawn);
    if (s.throwStage == 2) {
        if (playing.valid() && playing == motion_->clipId(throwClip)) {
            return;  // the follow-through
        }
        const MotionClip* draw = drawClip.empty() ? nullptr : motion_->clip(drawClip);
        const float factor = attackTimeFactor(pawn) / std::max(0.1f, health_.attackSpeedFactor(pawn)) / std::max(0.1f, drawRate);
        const int steps = draw != nullptr ? std::max(2, static_cast<int>(std::lround(draw->seconds * static_cast<float>(kStepsPerRealSecondAt1x) * factor))) : 0;
        if (draw == nullptr || health_.incapacitated(pawn) || !motion_->play(pawn, draw->def, 0.0f, 0.0f, steps, false)) {
            s.throwStage = 0;
            return;
        }
        motion_->setLayers(pawn, true, true);  // drawn over whatever the legs do
        s.throwStage = 3;
        ++throwDraws_;
        return;
    }
    if (!playing.valid() || playing != motion_->clipId(drawClip)) {
        s.throwStage = 0;  // drawn (or the draw was cut off by a blow: the hand has it anyway)
    }
}

void CombatSystem::updateShooter(Entity pawn, Shooter& s, Rng& rng) {
    entt::registry& reg = things_.registry();
    s.recoil = std::max(0.0f, s.recoil - model_->recoilRecovery);
    const Gear* gear = reg.try_get<Gear>(pawn);
    CombatModel::Gun moddedGun;
    const CombatModel::Gun* gun =
        gear != nullptr && gear->weapon != kNoEntity ? combatGunOf(*model_, reg, pawn, gear->weapon, moddedGun, talentFactor(pawn, "magazine")) : nullptr;
    if (model_->cooldownBursts) {
        if (gun != nullptr && gun->store) {
            storeFor(s, gear->weapon);
        }
        if (s.refill > 0 && --s.refill == 0) {
            s.stored = -1;  // the cooldown since the store's first shot is over: full again
            s.refillFrom = 0;
        }
    }
    if (s.phase == ShotPhase::Aiming || s.phase == ShotPhase::Firing || s.phase == ShotPhase::Reloading) {
        const bool otherGun = s.phase == ShotPhase::Reloading && (gun == nullptr || gun->magazine <= 0 || s.storeGun != gear->weapon);
        if (gun == nullptr || otherGun || (s.phase != ShotPhase::Reloading &&
                                  (health_.incapacitated(pawn) || !things_.spawned(pawn) || reg.any_of<KnockedDown, Stunned>(pawn)))) {
            s.phase = ShotPhase::Ready;  // the shot (or reload) is off
            s.shotsLeft = 0;
            s.stepsLeft = 0;
            if (s.throwStage == 1) {
                // A throw cut off in its wind-up: the arm drops, nothing leaves the hand.
                if (gun != nullptr && playingClip(pawn) == motion_->clipId(gun->throwClip)) {
                    motion_->stop(pawn);
                }
                s.throwStage = 0;
            }
            return;
        }
    }
    if (s.throwStage >= 2) {
        if (gun != nullptr) {
            updateThrowDraw(pawn, s, gun->throwClip, gun->drawClip, gun->drawRate);
        } else {
            s.throwStage = 0;
        }
    }
    switch (s.phase) {
        case ShotPhase::Ready:
            return;
        case ShotPhase::Cooling:
            if (gun != nullptr && gun->store) {
                // The gap before the next shot, and an empty store waits for its refill.
                s.stepsLeft = std::max(0, s.stepsLeft - 1);
                if (s.stepsLeft == 0 && s.stored != 0) {
                    s.phase = ShotPhase::Ready;
                }
                return;
            }
            if (--s.stepsLeft <= 0) {
                s.phase = ShotPhase::Ready;
                s.stepsLeft = 0;
            }
            return;
        case ShotPhase::Reloading:
            if (health_.incapacitated(pawn) || rollLocked(pawn) || reg.any_of<KnockedDown, Stunned>(pawn)) {
                return;  // the hands stop; it goes on when it gets up
            }
            --s.stepsLeft;
            {
                // The last rounds of a launcher loaded one at a time take as long as they are many.
                const int size = combatCanLoad(reg, gear->weapon, *gun);
                const int full = gun->ammoHolds > 0 && gun->reloadPerRound > 0
                                     ? std::max(gun->reloadPerRound, gun->reloadTime + gun->reloadPerRound * (size - gun->magazine))
                                     : gun->reloadTime;
                stepReload(s, gear->weapon, size, gun->reloadPerRound, full, gun->reloadClip);
            }
            if (s.stepsLeft <= 0) {
                s.phase = ShotPhase::Ready;
                s.stepsLeft = 0;
                s.reloadFrom = 0;
            }
            return;
        case ShotPhase::Aiming:
            if (--s.stepsLeft > 0) {
                return;
            }
            s.phase = ShotPhase::Firing;
            s.stepsLeft = 0;
            if (s.throwStage == 0 && gun != nullptr && startThrow(pawn, s, gun->throwClip)) {
                return;  // aimed: now the throw's wind-up
            }
            break;
        case ShotPhase::Firing:
            if (s.stepsLeft > 0 && --s.stepsLeft > 0) {
                return;
            }
            if (s.throwStage == 0 && gun != nullptr && startThrow(pawn, s, gun->throwClip)) {
                return;  // the wind-up first: the weapon leaves the hand at the throw clip's hitSeconds
            }
            break;
    }
    // Fire one shot of the burst, at the target as it stands now if it still can be hit.
    if (s.target != kNoEntity) {
        const Health* health = reg.valid(s.target) ? reg.try_get<Health>(s.target) : nullptr;
        if (health != nullptr && health->dead) {
            s.target = kNoEntity;
        } else if (!aimPoint(s.target, s.aimX, s.aimY, s.aimZ)) {
            s.target = kNoEntity;
        }
    }
    // The player's crosshair on a drawn body part: aim at that spot on the pawn as it stands now. A corpse that can still
    // be cut up keeps the spot too (sneed, 2026-11-23: shooting a dead leg again and again with a pistol must take it
    // off): it lies as a ragdoll far from the sim's lying hitboxes, so without the drawn spot the bullet hit the ground
    // or the chest and the leg's pile never grew.
    if (s.player && s.drawn.pawn != kNoEntity) {
        const Health* health = reg.valid(s.drawn.pawn) ? reg.try_get<Health>(s.drawn.pawn) : nullptr;
        if (!things_.spawned(s.drawn.pawn) || !reg.all_of<Position, Posture>(s.drawn.pawn) ||
            (health != nullptr && health->dead && !health_.takesCorpseHits(s.drawn.pawn))) {
            s.drawn = DrawnAim{};
        } else {
            const Position& tp = reg.get<Position>(s.drawn.pawn);
            s.aimX = tp.x + s.drawn.dx;
            s.aimY = tp.y + s.drawn.dy;
            s.aimZ = map_.heightAt(tp.x, tp.y, Map::footLevel(tp.level)) + liftOf(s.drawn.pawn) + s.drawn.up;
        }
    }
    // Cooldown bursts: a fighter's burst stops when a friend comes into the line, during the aim or between shots (bodies
    // shove each other in a melee next to it); the store keeps the rest. A gun without a store holds its shot the same way
    // (a colonist not drafted shooting a manhunter its friend is clubbing: 2026-11-23).
    if (!s.player && s.target != kNoEntity && holdFire_ && holdFire_(pawn, s.target)) {
        s.shotsLeft = 0;
        s.phase = ShotPhase::Cooling;
        s.stepsLeft = std::max(0, gun->burstGap - 1);
        if (s.stepsLeft == 0) {
            s.phase = ShotPhase::Ready;
        }
        return;
    }
    const Position& pos = reg.get<Position>(pawn);
    const float dx = s.aimX - pos.x;
    const float dy = s.aimY - pos.y;
    const float distance = std::sqrt(dx * dx + dy * dy);
    const int skill = shootingSkill(pawn);
    const DefId weaponDef = reg.get<Thing>(gear->weapon).def;
    // Leading a moving target (F5): by how much follows skill, with an error that shrinks with it.
    float fx = s.aimX;
    float fy = s.aimY;
    float fz = s.aimZ;
    if (s.target != kNoEntity && !s.player) {
        const Mover* mover = reg.try_get<Mover>(s.target);
        if (mover != nullptr && mover->vx * mover->vx + mover->vy * mover->vy > 1e-8f) {
            const float lead = combatBySkill(model_->lead, skill) +
                               (2.0f * rng.unit() - 1.0f) * combatBySkill(model_->leadError, skill);
            leadPoint(pawn, s.target, lead, fx, fy, fz);
        }
    }
    // Aim at what shows (C25): a pawn crouched behind a crest shows only its shoulders and head over it, and a shot at
    // its chest went into the crest. In the year run's fights on hillsides half the colonists' shots and more hit the
    // ground in front of them. If the line to the chest meets ground or rock, the aim goes up a hand at a time, at most to
    // just under the top of the body, until the line clears.
    if (s.target != kNoEntity && !s.player && reg.all_of<Position, Posture>(s.target)) {
        float muzzle = 0.0f;
        float chest = 0.0f;
        shotHeights(pawn, combatStanceOf(reg, pawn), muzzle, chest);
        const float mz = map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level)) + muzzle;
        const CellPos from{static_cast<int>(std::floor(pos.x)), static_cast<int>(std::floor(pos.y)), pos.level};
        const auto blocked = [&](float z) {
            const TraceHit hit = trace(pos.x, pos.y, mz, fx, fy, z, pos.level, pawn, from, false);
            return hit.kind == ProjectileHitKind::Ground || hit.kind == ProjectileHitKind::Rock;
        };
        const Position& tp = reg.get<Position>(s.target);
        const float top = map_.heightAt(tp.x, tp.y, Map::footLevel(tp.level)) + liftOf(s.target) + bodyHeight(combatStanceOf(reg, s.target)) - kCombatAimTopMargin;
        if (blocked(fz)) {
            for (float z = fz + kCombatAimRaiseStep; z <= top; z += kCombatAimRaiseStep) {
                if (!blocked(z)) {
                    fz = z;
                    break;
                }
            }
        }
    }
    // The player's gun kick (P2): this shot goes where the shots before it have lifted the aim, then
    // its own kick is added for the next.
    constexpr float kDegreesToSlope = 0.0174533f;  // small angles: the tangent is the angle
    float kickUp = 0.0f;
    float kickSide = 0.0f;
    const bool kicks = s.player && !gun->kicks.empty();
    if (kicks) {
        if (const RecoilKick* kick = reg.try_get<RecoilKick>(pawn)) {
            kickUp = kick->up * kDegreesToSlope;
            kickSide = kick->side * kDegreesToSlope;
        }
    }
    const float accuracyFactor =
        weather_ != nullptr ? weather_->accuracyAt(CellPos{static_cast<int>(std::floor(pos.x)), static_cast<int>(std::floor(pos.y)), pos.level}) : 1.0f;
    float steady = talentFactor(pawn, "aimSpread");
    if (inspirations_ != nullptr) {
        steady *= inspirations_->statFactor(pawn, "aimSpread");
    }
    const WeaponMods* mods = reg.try_get<WeaponMods>(gear->weapon);
    const float partsAccuracy = mods != nullptr ? mods->accuracy : 1.0f;
    const float quality = rangedAccuracyFactor(gear->weapon);
    const Rider* seat = reg.try_get<Rider>(pawn);  // from the saddle or a seat, on the move (riding.md)
    const float seatAim = seat != nullptr ? std::clamp(seat->aim, 0.05f, 1.0f) : 1.0f;
    const float tierHit = s.player || s.target == kNoEntity ? -1.0f : skillTierHit(pawn, skill) * seatAim;
    if (tierHit > 0.0f && rng.unit() >= tierHit) {
        // Skill tiers (sneed 2026-12-04): a miss is aimed off the man on purpose, past his side or over his shoulder
        // (never at his legs), so it flies by; it may still hit someone behind or the cover.
        const float lx = fx - pos.x;
        const float ly = fy - pos.y;
        const float ll = std::max(0.01f, std::sqrt(lx * lx + ly * ly));
        const float px = -ly / ll;
        const float py = lx / ll;
        const float reach = model_->tierMissNear + rng.unit() * (model_->tierMissFar - model_->tierMissNear);
        float up = model_->tierMissDown + rng.unit() * (model_->tierMissUp - model_->tierMissDown);
        // Never past a friend's side: the miss goes the side with no friend of the shooter near the line there, or over
        // the target's head when both have one (a gunman beside a friend clubbing a bug kept shooting the friend).
        const FactionId own = reg.all_of<Faction>(pawn) ? reg.get<Faction>(pawn).id : kPlayerFaction;
        const auto friendNear = [&](float x, float y) {
            for (const auto [e, fp, fm] : reg.view<const Position, const Mover>().each()) {
                (void)fm;
                if (e == pawn || e == s.target || fp.level != pos.level ||
                    (reg.all_of<Faction>(e) ? reg.get<Faction>(e).id : kPlayerFaction) != own) {
                    continue;
                }
                const float ex = fp.x - x;
                const float ey = fp.y - y;
                if (ex * ex + ey * ey < 1.5f * 1.5f) {
                    return true;
                }
            }
            return false;
        };
        float side = rng.unit() < 0.5f ? -1.0f : 1.0f;
        if (friendNear(fx + px * side * reach, fy + py * side * reach)) {
            side = -side;
            if (friendNear(fx + px * side * reach, fy + py * side * reach)) {
                side = 0.0f;
                up = model_->tierMissUp + 0.4f;
            }
        }
        fx += px * side * reach;
        fy += py * side * reach;
        fz += up;
    }
    // Tiered: dead on at the (possibly moved) aim; a hit is a hit, a miss is a miss, whatever the gun, range or recoil.
    const float slope = tierHit > 0.0f
        ? 0.0f
        : (spread(weaponDef, skill, distance, s.player,
                  accuracyFactor * seatAim * quality * partsAccuracy * performance(pawn) * (aimFactor_ ? std::max(0.05f, aimFactor_(pawn)) : 1.0f)) *
               steady + s.recoil) * gun->spreadFactor;
    // A grenade launcher in the player's hands: the shell goes along the path that was shown for it (lobPath), no scatter.
    const bool shown = s.player && lobs(weaponDef);
    const Entity shot = fire(pawn, fx, fy, fz, shown ? 0.0f : slope, rng, shown ? 0.0f : kickUp, shown ? 0.0f : kickSide, s.player);
    if (s.throwStage == 1) {
        s.throwStage = 2;  // gone: the follow-through, then the draw (updateThrowDraw)
    }
    if (shot != kNoEntity && s.player) {
        reg.get<Projectile>(shot).drawn = s.drawn;
    }
    const float skillFactor = std::max(0.0f, 1.0f - model_->recoilSkillReduction * static_cast<float>(skill)) * talentFactor(pawn, "recoil");
    s.recoil += gun->recoil * skillFactor;
    if (kicks) {
        RecoilKick& kick = reg.get_or_emplace<RecoilKick>(pawn);
        const auto& entry = gun->kicks[static_cast<size_t>(std::min<int>(kick.shots, static_cast<int>(gun->kicks.size()) - 1))];
        kick.up += entry.first * skillFactor;
        kick.side += entry.second * skillFactor;
        const float length = std::sqrt(kick.up * kick.up + kick.side * kick.side);
        if (length > model_->kickMax && length > 0.0f) {
            kick.up *= model_->kickMax / length;
            kick.side *= model_->kickMax / length;
        }
        ++kick.shots;
        kick.sinceShot = 0;
    }
    if (gun->store) {
        if (s.stored < 0) {
            s.stored = gun->burst;
        }
        if (s.refill <= 0) {  // the first shot from a full store: the cooldown starts now, and later shots don't add to it
            // One step less: the next order comes in the step after the store shows full, so shots are the cooldown apart.
            s.refill = std::max(1, refillSteps(pawn, gun->cooldown) - 1);
            s.refillFrom = s.refill;
        }
        --s.stored;
        if (--s.shotsLeft > 0 && s.stored > 0) {
            s.stepsLeft = std::max(1, gun->burstGap);
            return;
        }
        s.shotsLeft = 0;
        s.phase = ShotPhase::Cooling;
        // The gap, less the step the next order takes to come in (as with the refill).
        s.stepsLeft = s.stored > 0 ? std::max(0, gun->burstGap - 1) : 0;
        if (s.stepsLeft == 0 && s.stored > 0) {
            s.phase = ShotPhase::Ready;
        }
        return;
    }
    if (gun->magazine > 0) {
        const int most = combatCanLoad(reg, gear->weapon, *gun);
        Magazine& magazine = reg.get_or_emplace<Magazine>(gear->weapon, Magazine{most});
        magazine.rounds = std::min(magazine.rounds, most);
        if (gun->ammoHolds > 0) {
            const int left = std::max(0, combatAmmoLeft(reg, gear->weapon, *gun) - 1);
            reg.emplace_or_replace<WeaponAmmo>(gear->weapon, WeaponAmmo{left});
        }
        if (--magazine.rounds <= 0) {
            magazine.rounds = 0;
            if (outOfAmmo(pawn, gear->weapon) && !loadAmmoFromBag(pawn)) {
                // The last round of a launcher: nothing to reload with.
                s.shotsLeft = 0;
                s.stepsLeft = std::max(1, refillSteps(pawn, gun->burstGap) - 1);
                s.phase = ShotPhase::Cooling;
                return;
            }
            // The burst ends with the magazine, and the hands go to it once the gun has settled.
            startReload(pawn, s, gear->weapon, std::min(gun->burstGap, model_->reloadSettle));
            return;
        }
        if (!s.player && s.refill <= 0) {
            s.refill = refillSteps(pawn, gun->cooldown);  // a fighter's next volley: the cooldown after this one's first shot
            s.refillFrom = s.refill;
        }
    }
    if (--s.shotsLeft > 0) {
        s.stepsLeft = std::max(1, gun->burstGap);
        return;
    }
    if (gun->magazine > 0 && model_->cooldownBursts) {
        // One step less: the next order comes in the step after (as with the store's gap).
        const int gap = std::max(0, (gun->burst == 1 ? refillSteps(pawn, gun->burstGap) : gun->burstGap) - 1);
        s.stepsLeft = s.player ? gap : std::max(gap, s.refill);
        s.phase = s.stepsLeft > 0 ? ShotPhase::Cooling : ShotPhase::Ready;
        return;
    }
    const int cooldown = static_cast<int>(std::lround(
        static_cast<float>(gun->cooldown) * attackTimeFactor(pawn) * apparelStats_->gunAids(reg, pawn).cooldown * talentFactor(pawn, "fireCooldown") *
        (inspirations_ != nullptr ? static_cast<float>(inspirations_->statFactor(pawn, "fireCooldown")) : 1.0f)));
    s.phase = cooldown > 0 ? ShotPhase::Cooling : ShotPhase::Ready;
    s.stepsLeft = cooldown;
}

bool CombatSystem::cooldownBursts() const {
    return model_->cooldownBursts;
}

int CombatSystem::refillSteps(Entity pawn, int cooldown) const {
    return std::max(1, static_cast<int>(std::lround(
                           static_cast<float>(cooldown) * attackTimeFactor(pawn) * apparelStats_->gunAids(things_.registry(), pawn).cooldown * talentFactor(pawn, "fireCooldown") *
                           (inspirations_ != nullptr ? static_cast<float>(inspirations_->statFactor(pawn, "fireCooldown")) : 1.0f))));
}

void CombatSystem::storeFor(Shooter& s, Entity weapon) {
    if (s.storeGun != weapon) {
        s.storeGun = weapon;
        s.stored = -1;
        s.refill = 0;
        s.refillFrom = 0;
    }
}

bool CombatSystem::shotStore(Entity pawn, int& stored, int& size, int& refillLeft, int& refillFrom) const {
    stored = size = refillLeft = refillFrom = 0;
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (!model_->cooldownBursts || gear == nullptr || gear->weapon == kNoEntity) {
        return false;
    }
    CombatModel::Gun moddedGun;
    const CombatModel::Gun* gun = combatGunOf(*model_, reg, pawn, gear->weapon, moddedGun, talentFactor(pawn, "magazine"));
    if (gun == nullptr || !gun->store) {
        return false;
    }
    size = gun->burst;
    stored = size;
    if (const Shooter* s = reg.try_get<Shooter>(pawn); s != nullptr && s->storeGun == gear->weapon) {
        stored = s->stored < 0 ? size : s->stored;
        refillLeft = s->refill;
        refillFrom = s->refillFrom;
    }
    return true;
}

float CombatSystem::attackTimeFactor(Entity pawn) const {
    // Armour weight, exhaustion, and arms under half their health (sneed, body-health.md part F).
    return apparelStats_->attackTimeFactor(things_.registry(), pawn) / (performance(pawn) * health_.attackSpeedFactor(pawn));
}

void CombatSystem::startReload(Entity pawn, Shooter& s, Entity weapon, int extraSteps) {
    entt::registry& reg = things_.registry();
    CombatModel::Gun moddedGun;
    const CombatModel::Gun& gun = *combatGunOf(*model_, reg, pawn, weapon, moddedGun, talentFactor(pawn, "magazine"));
    const float factor = combatBySkill(model_->reloadFactor, shootingSkill(pawn)) *
                         talentFactor(pawn, "reloadTime") *
                         attackTimeFactor(pawn);
    const Magazine* magazine = reg.try_get<Magazine>(weapon);
    const int most = combatCanLoad(reg, weapon, gun);
    const int rounds = std::clamp(magazine != nullptr ? magazine->rounds : most, 0, most);
    // Loaded one at a time: so long for each round that is missing, and from empty what is left of `reloadTime` after
    // the def's own magazine (the pump worked, the clip thrown away) at the end.
    const CombatModel::Gun* plain = model_->gun(reg.get<Thing>(weapon).def);
    float steps = static_cast<float>(rounds <= 0 ? gun.reloadTime : gun.reloadTactical);
    if (gun.reloadPerRound > 0) {
        const int own = plain != nullptr ? plain->magazine : gun.magazine;
        const int extra = gun.ammoHolds > 0 ? most - own : std::max(0, most - own);  // a launcher's last few: fewer to load
        steps = rounds > 0 ? static_cast<float>(gun.reloadPerRound * (most - rounds))
                           : static_cast<float>(std::max(gun.reloadPerRound, gun.reloadTime + gun.reloadPerRound * extra));
    }
    s.phase = ShotPhase::Reloading;
    s.shotsLeft = 0;
    s.storeGun = weapon;
    s.stored = -1;
    s.refill = 0;
    s.refillFrom = 0;
    s.reloadHad = rounds;
    s.reloadFrom = std::max(1, static_cast<int>(std::lround(steps * factor)));
    s.stepsLeft = extraSteps + s.reloadFrom;
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PawnAction;
        e.action = PawnAction::Reload;
        e.thing = pawn;
        e.def = reg.get<Thing>(pawn).def;
        e.target = weapon;
        if (const Position* pos = reg.try_get<Position>(pawn)) {
            e.cell = cellOf(*pos);
        }
        events_->push_back(std::move(e));
    }
}

// One step of a reload, `s.stepsLeft` already counted down: a magazine is in at `reloadMagazineIn` of the time, single
// rounds one after the other (from empty the rest of the time is the pump, or the clip thrown away).
void CombatSystem::stepReload(Shooter& s, Entity weapon, int size, int perRound, int reloadTime, bool clip) {
    const int done = s.reloadFrom - s.stepsLeft;
    if (done <= 0) {
        return;  // the gun is still settling after its last shot
    }
    entt::registry& reg = things_.registry();
    Magazine& magazine = reg.get_or_emplace<Magazine>(weapon, Magazine{size});
    const float share = static_cast<float>(done) / static_cast<float>(std::max(1, s.reloadFrom));
    if (perRound <= 0 || (clip && s.reloadHad <= 0)) {
        if (share >= model_->reloadMagazineIn) {
            magazine.rounds = size;
        }
        return;
    }
    const int missing = std::max(0, size - s.reloadHad);
    const float loading = s.reloadHad > 0 ? 1.0f
                                          : std::clamp(static_cast<float>(perRound * size) / static_cast<float>(std::max(1, reloadTime)), 0.1f, 1.0f);
    const int in = static_cast<int>(std::floor(share / loading * static_cast<float>(missing) + 1e-3f));
    magazine.rounds = std::min(size, s.reloadHad + std::min(missing, in));
}

bool CombatSystem::stopReload(Entity pawn) {
    entt::registry& reg = things_.registry();
    Shooter* s = reg.try_get<Shooter>(pawn);
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (s == nullptr || s->phase != ShotPhase::Reloading || gear == nullptr || gear->weapon == kNoEntity) {
        return false;
    }
    CombatModel::Gun moddedGun;
    const CombatModel::Gun* gun = combatGunOf(*model_, reg, pawn, gear->weapon, moddedGun, talentFactor(pawn, "magazine"));
    if (gun == nullptr || gun->reloadPerRound <= 0 || roundsLeft(pawn) <= 0) {
        return false;
    }
    s->phase = ShotPhase::Ready;
    s->stepsLeft = 0;
    s->reloadFrom = 0;
    return true;
}

bool CombatSystem::reloadInfo(Entity pawn, int& left, int& total, bool& empty, bool& perRound) const {
    const entt::registry& reg = things_.registry();
    const Shooter* s = reg.valid(pawn) ? reg.try_get<Shooter>(pawn) : nullptr;
    if (s == nullptr || s->phase != ShotPhase::Reloading) {
        return false;
    }
    left = s->stepsLeft;
    total = std::max(1, s->reloadFrom);
    empty = s->reloadHad <= 0;
    const CombatModel::Gun* gun = reg.valid(s->storeGun) ? model_->gun(reg.get<Thing>(s->storeGun).def) : nullptr;
    perRound = gun != nullptr && gun->reloadPerRound > 0 && !(gun->reloadClip && s->reloadHad <= 0);
    return true;
}

bool CombatSystem::reload(Entity pawn, std::string* why) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!things_.spawned(pawn) || !reg.all_of<Posture>(pawn)) {
        return fail("that is not a pawn on the map");
    }
    const Gear* gear = reg.try_get<Gear>(pawn);
    CombatModel::Gun moddedGun;
    const CombatModel::Gun* gun =
        gear != nullptr && gear->weapon != kNoEntity ? combatGunOf(*model_, reg, pawn, gear->weapon, moddedGun, talentFactor(pawn, "magazine")) : nullptr;
    if (gun == nullptr || gun->magazine <= 0) {
        return fail("that pawn has no gun to reload");
    }
    if (health_.incapacitated(pawn)) {
        return fail("that pawn can't reload (downed or dead)");
    }
    if (rollLocked(pawn)) {
        return fail("rolling");
    }
    if (switching(pawn)) {
        return fail("switching weapons");
    }
    if (isDressing(reg, pawn)) {
        return fail("putting on armour");
    }
    Shooter& s = reg.get_or_emplace<Shooter>(pawn);
    if (s.phase == ShotPhase::Aiming || s.phase == ShotPhase::Firing || s.phase == ShotPhase::Reloading) {
        return fail(s.phase == ShotPhase::Reloading ? "reloading already" : "busy shooting");
    }
    if (roundsLeft(pawn) >= combatCanLoad(reg, gear->weapon, *gun)) {
        // Nothing more to put in from the weapon's own ammo: a launcher fills up from a crate in the bag or within reach.
        if (gun->ammoHolds <= 0 || combatAmmoLeft(reg, gear->weapon, *gun) >= gun->ammoHolds) {
            return fail("the magazine is full");
        }
        if (!loadAmmoFromBag(pawn)) {
            const Position at = reg.get<Position>(pawn);
            Entity crate = kNoEntity;
            float nearest = kAmmoCrateReach * kAmmoCrateReach;
            for (const auto [item, thing, position] : reg.view<const Thing, const Position>().each()) {
                const float dx = position.x - at.x;
                const float dy = position.y - at.y;
                const float d = dx * dx + dy * dy;
                if (thing.def == gun->ammo && position.level == at.level && things_.spawned(item) &&
                    (d < nearest || (d == nearest && crate != kNoEntity && item < crate))) {
                    crate = item;
                    nearest = d;
                }
            }
            if (crate == kNoEntity) {
                return fail("no crate of its ammo within reach");
            }
            if (!loadAmmo(pawn, crate, why)) {
                return false;
            }
        }
        if (roundsLeft(pawn) >= combatCanLoad(reg, gear->weapon, *gun)) {
            return true;  // the tube was loaded already
        }
    }
    startReload(pawn, s, gear->weapon, s.phase == ShotPhase::Cooling ? std::min(s.stepsLeft, model_->reloadSettle) : 0);
    return true;
}

int CombatSystem::roundsLeft(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (gear == nullptr || gear->weapon == kNoEntity) {
        return 0;
    }
    CombatModel::Gun moddedGun;
    const CombatModel::Gun* gun = combatGunOf(*model_, reg, pawn, gear->weapon, moddedGun, talentFactor(pawn, "magazine"));
    if (gun == nullptr || gun->magazine <= 0) {
        return 0;
    }
    const Magazine* magazine = reg.try_get<Magazine>(gear->weapon);
    const int most = combatCanLoad(reg, gear->weapon, *gun);
    if (gun->ammoHolds > 0) {
        return magazine != nullptr ? std::min(magazine->rounds, most) : most;
    }
    return magazine != nullptr ? magazine->rounds : gun->magazine;
}

int CombatSystem::reloadTarget(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (gear == nullptr || gear->weapon == kNoEntity) {
        return 0;
    }
    CombatModel::Gun moddedGun;
    const CombatModel::Gun* gun = combatGunOf(*model_, reg, pawn, gear->weapon, moddedGun, talentFactor(pawn, "magazine"));
    return gun != nullptr && gun->magazine > 0 ? combatCanLoad(reg, gear->weapon, *gun) : 0;
}

// ---- Launchers' ammo (docs/design/launcher-ammo.md) --------------------------------------------

int CombatSystem::ammoHolds(DefId weapon) const {
    const CombatModel::Gun* gun = model_->gun(weapon);
    return gun != nullptr ? gun->ammoHolds : 0;
}

DefId CombatSystem::ammoOf(DefId weapon) const {
    const CombatModel::Gun* gun = model_->gun(weapon);
    return gun != nullptr && gun->ammoHolds > 0 ? gun->ammo : DefId{};
}

int CombatSystem::ammoLeft(Entity weapon) const {
    const entt::registry& reg = things_.registry();
    const Thing* thing = reg.valid(weapon) ? reg.try_get<Thing>(weapon) : nullptr;
    const CombatModel::Gun* gun = thing != nullptr ? model_->gun(thing->def) : nullptr;
    return gun != nullptr && gun->ammoHolds > 0 ? combatAmmoLeft(reg, weapon, *gun) : -1;
}

bool CombatSystem::outOfAmmo(Entity pawn, Entity weapon) const {
    if (ammoLeft(weapon) != 0) {
        return false;
    }
    const entt::registry& reg = things_.registry();
    const Thing* holder = reg.valid(pawn) ? reg.try_get<Thing>(pawn) : nullptr;
    return holder == nullptr || holder->def.value >= model_->machine.size() || model_->machine[holder->def.value] == 0;
}

bool CombatSystem::outOfAmmo(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    return gear != nullptr && gear->weapon != kNoEntity && outOfAmmo(pawn, gear->weapon);
}

namespace {

// Every weapon on a pawn, the one in its hands first; with `bag` those in its bag too.
std::vector<Entity> combatWeaponsOn(const entt::registry& reg, Entity pawn, bool bag) {
    std::vector<Entity> out;
    if (const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr) {
        if (gear->weapon != kNoEntity) {
            out.push_back(gear->weapon);
        }
        out.insert(out.end(), gear->stowed.begin(), gear->stowed.end());
        if (bag) {
            out.insert(out.end(), gear->inventory.begin(), gear->inventory.end());
        }
    }
    return out;
}

}  // namespace

int CombatSystem::ammoMissing(Entity pawn, DefId ammo) const {
    const entt::registry& reg = things_.registry();
    int missing = 0;
    for (const Entity weapon : combatWeaponsOn(reg, pawn, true)) {
        const int left = ammoLeft(weapon);
        const DefId def = left >= 0 ? reg.get<Thing>(weapon).def : DefId{};
        if (left >= 0 && ammo.valid() && ammoOf(def) == ammo) {
            missing += std::max(0, ammoHolds(def) - left);
        }
    }
    return missing;
}

std::vector<DefId> CombatSystem::ammoWanted(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    std::vector<DefId> out;
    for (const Entity weapon : combatWeaponsOn(reg, pawn, false)) {
        const int left = ammoLeft(weapon);
        if (left >= 0 && left < ammoHolds(reg.get<Thing>(weapon).def)) {
            out.push_back(ammoOf(reg.get<Thing>(weapon).def));
        }
    }
    return out;
}

bool CombatSystem::loadAmmo(Entity pawn, Entity item, std::string* why) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!reg.valid(pawn) || health_.incapacitated(pawn)) {
        return fail("that pawn is downed or dead");
    }
    if (!reg.valid(item) || !reg.all_of<Thing, StackCount>(item)) {
        return fail("that is not a crate of ammo");
    }
    if (const EquippedBy* by = reg.try_get<EquippedBy>(item); by != nullptr && by->pawn != pawn) {
        return fail("someone else has that");
    }
    const DefId ammo = reg.get<Thing>(item).def;
    int have = reg.get<StackCount>(item).count;
    int loaded = 0;
    bool fits = false;
    Entity first = kNoEntity;
    for (const Entity weapon : combatWeaponsOn(reg, pawn, true)) {
        const int left = ammoLeft(weapon);
        if (left < 0 || ammoOf(reg.get<Thing>(weapon).def) != ammo) {
            continue;
        }
        fits = true;
        const int in = std::min(have, std::max(0, ammoHolds(reg.get<Thing>(weapon).def) - left));
        if (in <= 0) {
            continue;
        }
        // What is in the tube stays what it was: the new rounds have to be loaded (a new gun's tube counts as full).
        const CombatModel::Gun& gun = *model_->gun(reg.get<Thing>(weapon).def);
        const Magazine* tube = reg.try_get<Magazine>(weapon);
        const int inTube = std::min(tube != nullptr ? tube->rounds : gun.magazine, left);
        reg.emplace_or_replace<Magazine>(weapon, Magazine{inTube});
        reg.emplace_or_replace<WeaponAmmo>(weapon, WeaponAmmo{left + in});
        have -= in;
        loaded += in;
        first = first == kNoEntity ? weapon : first;
    }
    if (loaded <= 0) {
        return fail(fits ? "its launcher is full" : "it carries nothing that fires that");
    }
    if (have <= 0) {
        if (reg.all_of<EquippedBy>(item)) {
            std::vector<Entity>& bag = reg.get<Gear>(pawn).inventory;
            bag.erase(std::remove(bag.begin(), bag.end(), item), bag.end());
        }
        things_.destroy(item);
    } else {
        reg.get<StackCount>(item).count = have;
    }
    // The sound of it, unless the reload that follows an empty tube makes its own.
    if (events_ != nullptr && (first != reg.get<Gear>(pawn).weapon || roundsLeft(pawn) > 0)) {
        Event e;
        e.type = EventType::PawnAction;
        e.action = PawnAction::Reload;
        e.thing = pawn;
        e.def = reg.get<Thing>(pawn).def;
        e.target = first;
        e.amount = static_cast<float>(loaded);
        if (const Position* pos = reg.try_get<Position>(pawn)) {
            e.cell = cellOf(*pos);
        }
        events_->push_back(std::move(e));
    }
    return true;
}

bool CombatSystem::loadAmmoFromBag(Entity pawn) {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (gear == nullptr || gear->weapon == kNoEntity || ammoLeft(gear->weapon) < 0) {
        return false;
    }
    const DefId ammo = ammoOf(reg.get<Thing>(gear->weapon).def);
    for (const Entity item : gear->inventory) {
        if (reg.valid(item) && reg.all_of<Thing>(item) && reg.get<Thing>(item).def == ammo) {
            return loadAmmo(pawn, item);
        }
    }
    return false;
}

void CombatSystem::fillAmmo(Entity pawn) {
    entt::registry& reg = things_.registry();
    for (const Entity weapon : combatWeaponsOn(reg, pawn, true)) {
        if (ammoLeft(weapon) == 0) {
            reg.emplace_or_replace<Magazine>(weapon, Magazine{0});
        }
        reg.remove<WeaponAmmo>(weapon);
    }
}

int CombatSystem::magazineSize(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    CombatModel::Gun moddedGun;
    const CombatModel::Gun* gun =
        gear != nullptr && gear->weapon != kNoEntity ? combatGunOf(*model_, reg, pawn, gear->weapon, moddedGun, talentFactor(pawn, "magazine")) : nullptr;
    return gun != nullptr ? gun->magazine : 0;
}

bool CombatSystem::reloading(Entity pawn) const {
    const Shooter* s = things_.registry().try_get<Shooter>(pawn);
    return s != nullptr && s->phase == ShotPhase::Reloading;
}

void CombatSystem::cancelAim(Entity pawn) {
    if (Shooter* s = things_.registry().try_get<Shooter>(pawn); s != nullptr && s->phase == ShotPhase::Aiming) {
        s->phase = ShotPhase::Ready;
        s->shotsLeft = 0;
        s->stepsLeft = 0;
    }
}

int CombatSystem::reactionSteps(Entity pawn) const {
    return std::max(0, static_cast<int>(std::lround(combatBySkill(model_->reactionSteps, shootingSkill(pawn)))));
}

float CombatSystem::gravity() const {
    return model_->gravity;
}

BounceRules CombatSystem::bounceRules(DefId projectile) const {
    // Not `bullet()`: a thrown grenade's def has no gun speed, so it is no bullet, but its bounce is read all the same.
    return projectile.valid() && projectile.value < model_->bullets.size() ? model_->bullets[projectile.value].bounce
                                                                           : BounceRules{};
}

BounceResult CombatSystem::flyBouncing(float& x, float& y, float& z, float& vx, float& vy, float& vz, int level,
                                       Entity skipPawn, CellPos startCell, float gravityFactor, const BounceRules& rules,
                                       TraceHit& hit, float& impactSpeed) {
    const BounceResult result = bounceStep(x, y, z, vx, vy, vz, level, skipPawn, startCell, gravityFactor, rules, hit, impactSpeed);
    if (hit.glass != kNoEntity && (hit.kind == ProjectileHitKind::None || hit.glassT <= hit.t)) {
        breakWindow(hit.glass, hit.glassX, hit.glassY, hit.glassZ, skipPawn);  // it goes on through
    }
    return result;
}

BounceResult CombatSystem::bounceStep(float& x, float& y, float& z, float& vx, float& vy, float& vz, int level,
                                      Entity skipPawn, CellPos startCell, float gravityFactor, const BounceRules& rules,
                                      TraceHit& hit, float& impactSpeed) const {
    impactSpeed = 0.0f;
    const float g = model_->gravity * gravityFactor;
    const float nx = x + vx;
    const float ny = y + vy;
    const float nz = z + vz - 0.5f * g;
    hit = TraceHit{};
    const CellPos next{static_cast<int>(std::floor(nx)), static_cast<int>(std::floor(ny)), level};
    if (!map_.inBounds(next)) {
        hit.kind = ProjectileHitKind::Gone;
        hit.x = x;
        hit.y = y;
        hit.z = z;
        return BounceResult::Gone;
    }
    hit = trace(x, y, z, nx, ny, nz, level, skipPawn, startCell, true, nullptr, true);
    if (hit.kind == ProjectileHitKind::None) {
        x = nx;
        y = ny;
        z = nz;
        vz -= g;
        return BounceResult::Flew;
    }
    if (hit.kind == ProjectileHitKind::Pawn || hit.kind == ProjectileHitKind::Armor) {
        return BounceResult::Pawn;
    }
    // Which sides of the step ran into something: each axis alone, from where it is now. The ground is always up.
    const float dx = nx - x;
    const float dy = ny - y;
    const float dz = nz - z;
    const auto blocked = [&](float ex, float ey, float ez) {
        const TraceHit h = trace(x, y, z, ex, ey, ez, level, skipPawn, startCell, false, nullptr, true);
        return h.kind != ProjectileHitKind::None;
    };
    const bool ground = hit.kind == ProjectileHitKind::Ground;
    bool flipX = !ground && blocked(x + dx, y, z);
    bool flipY = !ground && blocked(x, y + dy, z);
    bool flipZ = ground || blocked(x, y, z + dz);
    if (!flipX && !flipY && !flipZ) {
        flipX = flipY = flipZ = true;  // a corner: straight back
    }
    const float into = std::sqrt((flipX ? vx * vx : 0.0f) + (flipY ? vy * vy : 0.0f) + (flipZ ? vz * vz : 0.0f));
    const float keep = 1.0f - rules.friction;
    if (ground && flipZ && !flipX && !flipY && into < kCombatBounceRestSpeed) {
        // Touching down slowly: no more hops. It rolls, losing speed each step, and stops.
        vz = 0.0f;
        vx *= keep;
        vy *= keep;
        if (vx * vx + vy * vy < kCombatBounceStopSpeed * kCombatBounceStopSpeed) {
            vx = vy = 0.0f;
        }
        const float level0 = map_.heightAt(x, y, Map::footLevel(level)) + 0.1f;
        if ((vx != 0.0f || vy != 0.0f) && !blocked(x + vx, y + vy, level0)) {
            x += vx;
            y += vy;
        } else {
            vx = vy = 0.0f;
        }
        z = map_.heightAt(x, y, Map::footLevel(level)) + 0.02f;
        impactSpeed = into;
        return BounceResult::Bounced;
    }
    vx = flipX ? -vx * rules.restitution : vx * keep;
    vy = flipY ? -vy * rules.restitution : vy * keep;
    vz = flipZ ? -vz * rules.restitution : vz * keep;
    if (flipZ && ground) {
        z = std::max(z, map_.heightAt(x, y, Map::footLevel(level)) + 0.02f);
    }
    impactSpeed = into;
    return BounceResult::Bounced;
}

bool CombatSystem::leadPoint(Entity shooter, Entity target, float lead, float& x, float& y, float& z) const {
    const entt::registry& reg = things_.registry();
    if (!reg.all_of<Position, Gear>(shooter)) {
        return false;
    }
    const Entity weapon = reg.get<Gear>(shooter).weapon;
    if (weapon == kNoEntity) {
        return false;
    }
    const Position& from = reg.get<Position>(shooter);
    return leadPointFrom(from.x, from.y, reg.get<Thing>(weapon).def, target, lead, x, y, z);
}

bool CombatSystem::leadPointFrom(float fromX, float fromY, DefId weapon, Entity target, float lead, float& x, float& y,
                                 float& z) const {
    const entt::registry& reg = things_.registry();
    if (!aimPoint(target, x, y, z)) {
        return false;
    }
    const CombatModel::Gun* gun = model_->gun(weapon);
    if (gun == nullptr) {
        return false;
    }
    const Mover* mover = reg.try_get<Mover>(target);
    if (mover == nullptr || things_.still(target)) {
        return true;
    }
    // The bullet flies its first step in the step it is fired and the target moves at the start of
    // each step after, so it meets the target about half a step short of distance / speed. Twice
    // round, since the lead changes the distance.
    const float speed = model_->bullet(gun->projectile)->speed;
    const float x0 = x;
    const float y0 = y;
    const int foot = Map::footLevel(reg.get<Position>(target).level);
    const float ground0 = map_.heightAt(x0, y0, foot);
    for (int i = 0; i < 2; ++i) {
        const float dx = x - fromX;
        const float dy = y - fromY;
        const float t = std::max(0.0f, std::sqrt(dx * dx + dy * dy) / speed - 0.5f);
        x = x0 + mover->vx * t * lead;
        y = y0 + mover->vy * t * lead;
    }
    z += map_.heightAt(x, y, foot) - ground0;
    return true;
}

bool CombatSystem::gunStats(DefId weapon, GunStats& out) const {
    const CombatModel::Gun* gun = model_->gun(weapon);
    if (gun == nullptr) {
        return false;
    }
    out.range = gun->range;
    out.minRange = gun->minRange;
    out.warmup = gun->warmup;
    out.cooldown = gun->cooldown;
    out.burst = gun->burst;
    out.burstGap = gun->burstGap;
    return true;
}

int CombatSystem::shotReadyIn(Entity pawn) const {
    const Shooter* s = things_.registry().try_get<Shooter>(pawn);
    const Gear* storeGear = s != nullptr && model_->cooldownBursts ? things_.registry().try_get<Gear>(pawn) : nullptr;
    CombatModel::Gun storeModded;
    const CombatModel::Gun* storeGun = storeGear != nullptr && storeGear->weapon != kNoEntity
                                           ? combatGunOf(*model_, things_.registry(), pawn, storeGear->weapon, storeModded, talentFactor(pawn, "magazine"))
                                           : nullptr;
    if (storeGun != nullptr && storeGun->store) {
        const CombatModel::Gun* gun = storeGun;
        const bool sameGun = storeGear->weapon == s->storeGun;
        if (s->phase == ShotPhase::Ready || s->phase == ShotPhase::Cooling) {
            if (!sameGun) {
                return s->phase == ShotPhase::Cooling ? s->stepsLeft : 0;
            }
            return s->stored == 0 ? std::max(1, s->refill) : (s->phase == ShotPhase::Cooling ? s->stepsLeft : 0);
        }
        if (s->phase == ShotPhase::Aiming || s->phase == ShotPhase::Firing) {
            const int gap = std::max(1, gun->burstGap);
            const int volley = s->stepsLeft + std::max(0, s->shotsLeft - 1) * gap;
            const int stored = !sameGun || s->stored < 0 ? gun->burst : s->stored;
            if (stored - s->shotsLeft > 0) {
                return volley + gap;
            }
            const int refill = sameGun && s->refill > 0 ? s->refill : refillSteps(pawn, gun->cooldown);
            return std::max(volley + 1, refill);
        }
    }
    if (s == nullptr || s->phase == ShotPhase::Ready) {
        return 0;
    }
    if (s->phase == ShotPhase::Cooling || s->phase == ShotPhase::Reloading) {
        return s->stepsLeft;
    }
    const Gear* gear = things_.registry().try_get<Gear>(pawn);
    CombatModel::Gun moddedGun;
    const CombatModel::Gun* gun = gear != nullptr && gear->weapon != kNoEntity
                                      ? combatGunOf(*model_, things_.registry(), pawn, gear->weapon, moddedGun, talentFactor(pawn, "magazine"))
                                      : nullptr;
    if (gun == nullptr) {
        return s->stepsLeft;
    }
    const int volley = s->stepsLeft + std::max(0, s->shotsLeft - 1) * std::max(1, gun->burstGap);
    if (gun->magazine > 0) {
        if (gun->ammoHolds > 0 && ammoLeft(gear->weapon) <= s->shotsLeft) {
            return volley + gun->burstGap;  // its last: there is nothing to reload with
        }
        if (roundsLeft(pawn) <= s->shotsLeft) {
            return volley + gun->reloadTime;  // the last of the magazine
        }
        return std::max(volley + gun->burstGap, s->player ? 0 : s->refill > 0 ? s->refill : gun->cooldown);
    }
    return volley + gun->cooldown;
}

void CombatSystem::emitHit(Entity projectile, const Projectile& p, const TraceHit& hit, float amount, Entity struckApparel) {
    if (events_ == nullptr) {
        return;
    }
    Event e;
    e.type = EventType::ProjectileHit;
    e.thing = projectile;
    e.def = p.def;
    e.hit = hit.kind;
    e.target = hit.thing;
    e.part = hit.part;
    e.amount = amount;
    e.x = hit.x;
    e.y = hit.y;
    e.z = hit.z;
    e.cell = hit.kind == ProjectileHitKind::Plant ? hit.cell
                                                 : CellPos{static_cast<int>(std::floor(hit.x)), static_cast<int>(std::floor(hit.y)), p.level};
    // What it struck, for its sound (docs/design/sound.md "Every weapon, surface and job"): the wall and its stuff.
    const entt::registry& reg = things_.registry();
    if (hit.kind == ProjectileHitKind::Building && hit.thing != kNoEntity && reg.valid(hit.thing)) {
        if (const Thing* t = reg.try_get<Thing>(hit.thing)) e.struckDef = t->def;
        if (const MadeOf* made = reg.try_get<MadeOf>(hit.thing)) e.struckStuff = made->stuff;
        else if (const BuiltOf* built = reg.try_get<BuiltOf>(hit.thing)) e.struckStuff = built->stuff;
    }
    // A shot on a pawn that met worn gear first (a helmet, a vest): that piece and its stuff, so it rings like metal
    // rather than sounding like flesh (sneed 2026-12-07).
    if ((hit.kind == ProjectileHitKind::Pawn || hit.kind == ProjectileHitKind::Armor) && struckApparel != kNoEntity && reg.valid(struckApparel)) {
        if (const Thing* t = reg.try_get<Thing>(struckApparel)) e.struckDef = t->def;
        if (const MadeOf* made = reg.try_get<MadeOf>(struckApparel)) e.struckStuff = made->stuff;
    }
    events_->push_back(std::move(e));
}

void CombatSystem::impact(Entity projectile, Projectile& p, const TraceHit& hit) {
    entt::registry& reg = things_.registry();
    const CombatModel::Bullet& bullet = *model_->bullet(p.def);
    TraceHit h = hit;
    const float damage = bullet.damage * p.damageScale;  // a pellet's share (1 for a shot)
    if (bullet.blastRadius > 0.0f) {
        // A rocket does nothing on its own: wherever it ends (pawn, wall, ground, out of range) it bursts.
        emitHit(projectile, p, h, 0.0f);
        Explosion ex;
        ex.sourceDef = p.def;
        ex.x = hit.x;
        ex.y = hit.y;
        ex.z = hit.z;
        ex.level = p.level;
        ex.radius = bullet.blastRadius;
        ex.damage = bullet.blastDamage;
        ex.damageType = bullet.blastType;
        ex.penetration = bullet.blastPenetration;
        ex.source = projectile;
        ex.instigator = p.launcher;
        ex.seed = p.seed;
        explode(ex);
        return;
    }
    shootRock(hit, p, damage * p.damageFactor);
    switch (hit.kind) {
        case ProjectileHitKind::Building:
        case ProjectileHitKind::Plant: {
            // Shots do half to buildings and trees for now (sneed 2026-11-20, StructureDamageRules).
            const Entity struck = hit.thing;
            const bool hurtable = hit.kind == ProjectileHitKind::Plant || (reg.valid(struck) && reg.all_of<HitPoints>(struck));
            if (!hurtable) {
                const float share = damage * p.damageFactor * model_->rangedBuildingFactor;
                const int took = hit.kind == ProjectileHitKind::Building && struck == kNoEntity && city_.hit && share > 0.0f
                                     ? city_.hit(hit.x, hit.y, hit.z, p.vx, p.vy, p.vz, std::max(1.0f, share)) : 0;
                emitHit(projectile, p, h, static_cast<float>(took));
                break;
            }
            // The event goes first: the building may be gone after the damage.
            const float amount = damage * p.damageFactor;
            const float factor = hit.kind == ProjectileHitKind::Plant ? model_->rangedPlantFactor : model_->rangedBuildingFactor;
            emitHit(projectile, p, h, factor > 0.0f && amount > 0.0f ? static_cast<float>(std::max(1, static_cast<int>(std::lround(amount * factor)))) : 0.0f);
            damageStruck(hit, amount, false);
            break;
        }
        case ProjectileHitKind::Pawn: {
            if (damage <= 0.0f) {
                emitHit(projectile, p, h, 0.0f);
                break;
            }
            float fieldFromX = h.x - p.vx * 30.0f;  // where it came from: its shooter, else back along its flight
            float fieldFromY = h.y - p.vy * 30.0f;
            if (p.launcher != kNoEntity && reg.valid(p.launcher)) {
                if (const Position* lp = reg.try_get<Position>(p.launcher)) {
                    fieldFromX = lp->x;
                    fieldFromY = lp->y;
                }
            }
            if (fieldDeflect_ && reg.valid(hit.thing) && fieldDeflect_(hit.thing, fieldFromX, fieldFromY, p.seed)) {
                h.kind = ProjectileHitKind::Field;
                emitHit(projectile, p, h, 0.0f);
                break;
            }
            // A shield belt's field (ShieldBelt.h). A beam that goes through domes goes through it too.
            if (reg.valid(hit.thing) && !things_.defs().get(p.def).flag("projectile.passesDomes") &&
                beltStops(BeltHit{hit.thing, damage * p.damageFactor, h.x, h.y, h.z, false}) != BeltResult::None) {
                h.kind = ProjectileHitKind::Field;
                emitHit(projectile, p, h, 0.0f);
                break;
            }
            // RimWorld's stagger: before the damage, armor or not, a bullet with the stopping power for the body. A body
            // with zones uses sneed's poise and stagger rules instead (jolt, after the damage).
            const bool zoned = reg.valid(hit.thing) && health_.partZoneHp(hit.thing, 0) > 0.0f;
            if (!zoned && reg.valid(hit.thing) && bullet.stoppingPower > 0.0f &&
                (bodySize_ ? bodySize_(hit.thing) : 1.0f) <= bullet.stoppingPower + 0.001f) {
                stagger(hit.thing, HitFrom{true, h.x - p.vx, h.y - p.vy});
            }
            const PawnHitResult result = hitPawn(hit.thing, hit.part, bullet.damageType, damage * p.damageFactor,
                                                 pierce(p.launcher, bullet.penetration * p.damageFactor), p.seed, HitFrom{true, h.x - p.vx, h.y - p.vy});
            h.part = result.part;
            const Entity struckGear = result.wear.empty() || result.shieldBlocked ? kNoEntity : result.wear.front().first;
            if (result.deflected) {
                h.kind = result.guarded ? ProjectileHitKind::Field : ProjectileHitKind::Armor;
                emitHit(projectile, p, h, 0.0f, struckGear);
                wearApparel(hit.thing, result);
                return;
            }
            emitHit(projectile, p, h, result.amount, struckGear);
            // A corpse takes the damage (it piles up until the piece comes off) but nobody is credited or angered.
            const bool corpse = health_.tracks(hit.thing) && reg.get<Health>(hit.thing).dead;
            health_.applyHit(hit.thing, result.damageType, result.amount, result.part);
            wearApparel(hit.thing, result);
            if (zoned && !corpse) {
                jolt(hit.thing, result.part, bullet.damageType, damage * p.damageFactor, result.amount,
                     HitFrom{true, h.x - p.vx, h.y - p.vy});
            }
            if (p.launcher != kNoEntity && !corpse) {
                noteHurt(hit.thing, p.launcher);
            }
            break;
        }
        default:
            emitHit(projectile, p, h, 0.0f);
            break;
    }
}

// sneed's mitigation (docs/design/armour.md): wherever the hit lands, each part of its mix is divided by
// (1 + %) for every counted piece and the body's own hide. Clothing and armour on the chest and legs all
// count (a suit or tribal wear once per slot it fills); on the head only the better of hat and helmet.
// Armour penetration takes its share off each positive %. Nothing deflects and no roll is made; the
// pieces wear by the share of the damage they took off, 1 hit point's worth per 4 damage in all.
float CombatSystem::mitigate(Entity pawn, DefId damageType, float amount, float penetration, bool blast,
                             std::vector<std::pair<Entity, float>>* contributions) const {
    const entt::registry& reg = things_.registry();
    if (!damageType.valid() || damageType.value >= model_->mix.size()) {
        return amount;
    }
    const DamageMix& mix = blast ? model_->blastMix[damageType.value] : model_->mix[damageType.value];
    if (mix.total() <= 0.0f) {
        return amount;
    }
    const CombatModel::Kind* kind = model_->kind(reg.get<Thing>(pawn).def);
    const Gear* gear = reg.try_get<Gear>(pawn);
    struct Piece {
        Entity item;
        Mitigation m;
        int count;        // chest and legs slots it fills
        bool head;
        bool armour;
        float weight;     // its share of what was taken off (log of its divisor, by the mix)
    };
    std::vector<Piece> pieces;
    if (gear != nullptr) {
        // A shield counts once, like a vest, while it is on the arm (docs/design/shields.md); slung, not at all.
        const Entity shield = apparelStats_->activeShield(reg, pawn);
        for (const Entity worn : gear->apparel) {
            const DefId def = reg.get<Thing>(worn).def;
            const GearKind gk = apparelStats_->gearKind(def);
            if (gk != GearKind::Clothing && gk != GearKind::Armour) {
                continue;
            }
            const bool isShield = apparelStats_->isShield(def);
            if (isShield && worn != shield) {
                continue;
            }
            const uint8_t slots = apparelStats_->gearSlots(def);
            const int count = isShield ? 1 : ((slots & kGearChest) != 0 ? 1 : 0) + ((slots & kGearLegs) != 0 ? 1 : 0);
            Piece p{worn, apparelStats_->mitigation(reg, worn), count, (slots & kGearHead) != 0, gk == GearKind::Armour, 0.0f};
            pieces.push_back(p);
        }
    }
    float after = 0.0f;
    for (int c = 0; c < kDamageClasses; ++c) {
        const float share = mix.share[c];
        if (share <= 0.0f) {
            continue;
        }
        const DamageClass cls = static_cast<DamageClass>(c);
        float divisor = 1.0f;
        int bestHead = -1;
        float bestHeadFactor = 0.0f;
        for (size_t i = 0; i < pieces.size(); ++i) {
            Piece& p = pieces[i];
            const float f = mitigationFactor(p.m, cls, mix.sub, penetration);
            if (p.count > 0) {
                divisor *= p.count == 2 ? f * f : f;
                p.weight += share * static_cast<float>(p.count) * std::log(f);
            }
            if (p.head && (bestHead < 0 || f > bestHeadFactor || (f == bestHeadFactor && p.armour))) {
                bestHead = static_cast<int>(i);
                bestHeadFactor = f;
            }
        }
        if (bestHead >= 0) {
            divisor *= bestHeadFactor;
            pieces[static_cast<size_t>(bestHead)].weight += share * std::log(bestHeadFactor);
        }
        if (kind != nullptr) {
            divisor *= mitigationFactor(kind->natural, cls, mix.sub, penetration);
        }
        after += amount * share / divisor;
    }
    after /= mix.total();
    if (contributions != nullptr) {
        float total = 0.0f;
        for (const Piece& p : pieces) {
            total += std::max(0.0f, p.weight);
        }
        for (const Piece& p : pieces) {
            if (p.weight > 0.0f && total > 0.0f) {
                contributions->emplace_back(p.item, p.weight / total);
            }
        }
    }
    return after;
}

PawnHitResult CombatSystem::armorPass(Entity pawn, int part, DefId damageType, float amount, float penetration,
                                      Rng& rng, bool blast, const HitFrom& from) const {
    PawnHitResult result;
    result.part = part;
    result.damageType = damageType;
    result.amount = amount;
    const entt::registry& reg = things_.registry();
    if (guardTest_ && from.known && amount > 0.0f) {
        amount = pastGuard(pawn, amount, from);
        result.amount = amount;
        if (amount <= 0.0f) {
            result.guarded = true;
            result.deflected = true;
            return result;
        }
    }
    if (model_->kind(reg.get<Thing>(pawn).def) == nullptr) {
        return result;
    }
    // A raised shield (docs/design/shields.md): a hit from the front lands on it with its catch chance, whatever the
    // damage, and loses 40% and then the material's flat block, but a hit of 6 or more keeps at least 1. Then armour.
    // The roll is made only for a pawn with its shield up, so fights without shields draw the same numbers.
    const Blocking* blocking = reg.try_get<Blocking>(pawn);
    const Entity shield = blocking != nullptr && from.known ? apparelStats_->activeShield(reg, pawn) : kNoEntity;
    if (shield != kNoEntity && amount > 0.0f) {
        const Position& pos = reg.get<Position>(pawn);
        const Posture* posture = reg.try_get<Posture>(pawn);
        float fx = blocking->hasDir ? blocking->dirX : posture != nullptr ? posture->facingX : 1.0f;
        float fy = blocking->hasDir ? blocking->dirY : posture != nullptr ? posture->facingY : 0.0f;
        const float dx = from.x - pos.x;
        const float dy = from.y - pos.y;
        const float len = std::sqrt(dx * dx + dy * dy);
        const float flen = std::sqrt(fx * fx + fy * fy);
        const ShieldRules& sr = apparelStats_->shieldRules();
        const float cosArc = std::cos(sr.arcDegrees * 3.14159265f / 180.0f);
        const bool front = len < 1e-4f || flen < 1e-4f || (fx * dx + fy * dy) / (len * flen) >= cosArc - 1e-6f;
        if (front && rng.unit() < apparelStats_->catchChance(reg.get<Thing>(shield).def)) {
            float left = amount * (1.0f - sr.blockCut) - apparelStats_->shieldBlock(reg, shield);
            if (amount >= sr.floorBaseDamage) {
                left = std::max(left, sr.floorDamage);
            }
            left = std::max(0.0f, std::min(left, amount));
            result.shieldBlocked = true;
            result.shield = shield;
            result.shieldTook = amount - left;
            // The shield wears for what it stopped, as armour does: 1 hit point's worth per 4 points.
            const float lost = result.shieldTook / model_->absorbDivisor;
            int points = static_cast<int>(lost);
            if (rng.unit() < lost - static_cast<float>(points)) {
                ++points;
            }
            if (points > 0) {
                result.wear.emplace_back(shield, points);
            }
            amount = left;
            result.amount = left;
            if (left <= 0.0f) {
                result.deflected = true;  // all of it stopped
                return result;
            }
        }
    }
    std::vector<std::pair<Entity, float>> shares;
    result.amount = mitigate(pawn, damageType, amount, penetration, blast, &shares);
    // The pieces that took damage off share the wear a single layer took before: 1 hit point's worth for
    // every 4 points of the hit (C15, RimWorld wiki "Apparel"), rounded at random.
    for (const auto& [worn, share] : shares) {
        const float lost = amount * share / model_->absorbDivisor;
        int points = static_cast<int>(lost);
        if (rng.unit() < lost - static_cast<float>(points)) {
            ++points;
        }
        result.wear.emplace_back(worn, points);
    }
    return result;
}

PawnHitResult CombatSystem::hitPawn(Entity pawn, int hitboxPart, DefId damageType, float amount, float penetration,
                                    uint64_t seed, const HitFrom& from) const {
    const entt::registry& reg = things_.registry();
    PawnHitResult result;
    result.damageType = damageType;
    result.amount = amount;
    const CombatModel::Kind* kind = model_->kind(reg.get<Thing>(pawn).def);
    if (kind == nullptr || hitboxPart < 0) {
        return result;  // no hitboxes: the caller picks the part (HealthSystem::applyDamage)
    }
    Rng rng(seed);
    // Which part under the hitbox: the part or its fingers, toes, eyes... by their share.
    int part = hitboxPart;
    const std::vector<int>& choices = kind->landsOn[static_cast<size_t>(hitboxPart)];
    float total = 0.0f;
    for (const int c : choices) {
        total += health_.partHitPoints(pawn, c) > 0.0f ? kind->parts[static_cast<size_t>(c)].ownOutside : 0.0f;
    }
    if (total > 0.0f) {
        const float roll = rng.unit() * total;
        float acc = 0.0f;
        for (const int c : choices) {
            if (health_.partHitPoints(pawn, c) <= 0.0f || kind->parts[static_cast<size_t>(c)].ownOutside <= 0.0f) {
                continue;
            }
            acc += kind->parts[static_cast<size_t>(c)].ownOutside;
            part = c;
            if (roll < acc) {
                break;
            }
        }
    }
    part = health_.goInside(pawn, damageType, part, rng);
    result.part = part;
    return armorPass(pawn, part, damageType, amount, penetration, rng, false, from);
}

bool CombatSystem::hurtPawn(Entity pawn, DefId damageType, float amount, Rng& rng) {
    const int part = pickOutsidePart(pawn, rng);
    if (part < 0) {
        return false;
    }
    const PawnHitResult hit = armorPass(pawn, part, damageType, amount, 0.0f, rng);
    bool alive = true;
    if (!hit.deflected && hit.amount > 0.0f) {
        alive = health_.applyHit(pawn, hit.damageType, hit.amount, part);
    }
    wearApparel(pawn, hit);
    return alive;
}

float CombatSystem::spreadRadiusFor(float chance) const {
    // From the large end: below a few centimetres the 2 cm grid makes the share jump about, which
    // the long-range chances aimed shots ask for never reach but melee's high ones do.
    const std::vector<float>& r = model_->spreadRadius;
    const std::vector<float>& share = model_->hitShare;
    if (r.empty()) {
        return model_->radiusFor(std::clamp(chance, 0.0001f, 1.0f));
    }
    if (share.back() >= chance) {
        return r.back();
    }
    for (size_t k = r.size() - 1; k > 0; --k) {
        if (share[k - 1] >= chance) {
            const float span = share[k - 1] - share[k];
            const float t = span > 0.0f ? (share[k - 1] - chance) / span : 0.0f;
            return r[k - 1] + (r[k] - r[k - 1]) * std::clamp(t, 0.0f, 1.0f);
        }
    }
    return r.front();
}

bool CombatSystem::isMeleeWeapon(DefId def) const {
    return def.valid() && def.value < model_->melee.size() && model_->melee[def.value] != 0;
}

bool CombatSystem::needsBothHands(DefId def) const {
    return def.valid() && def.value < model_->bothHands.size() && model_->bothHands[def.value] != 0;
}

bool CombatSystem::oneHandMelee(DefId def) const { return isMeleeWeapon(def) && !isGun(def) && !needsBothHands(def); }

Entity CombatSystem::offhand(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (!dualWieldAllowed_ || gear == nullptr || gear->offhand == kNoEntity || !reg.valid(gear->offhand) || gear->weapon == kNoEntity ||
        !reg.valid(gear->weapon) || gear->offhand == gear->weapon) {
        return kNoEntity;
    }
    const bool carried = std::find(gear->inventory.begin(), gear->inventory.end(), gear->offhand) != gear->inventory.end() ||
                         std::find(gear->stowed.begin(), gear->stowed.end(), gear->offhand) != gear->stowed.end();
    if (!carried || !oneHandMelee(reg.get<Thing>(gear->weapon).def) || !oneHandMelee(reg.get<Thing>(gear->offhand).def) || oneArmed(pawn)) {
        return kNoEntity;
    }
    return gear->offhand;
}

bool CombatSystem::setOffhand(Entity pawn, Entity item, std::string& why) {
    entt::registry& reg = things_.registry();
    Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (gear == nullptr) {
        why = "that pawn carries nothing";
        return false;
    }
    if (item == kNoEntity) {
        gear->offhand = kNoEntity;
        return true;
    }
    if (!dualWieldAllowed_) {
        why = "dual wielding is out of the game for now";
        return false;
    }
    const Entity before = gear->offhand;
    gear->offhand = item;
    if (offhand(pawn) == item) {
        return true;
    }
    gear->offhand = before;
    const bool carried = reg.valid(item) && (std::find(gear->inventory.begin(), gear->inventory.end(), item) != gear->inventory.end() ||
                                             std::find(gear->stowed.begin(), gear->stowed.end(), item) != gear->stowed.end());
    if (!carried) {
        why = "that weapon isn't in the pawn's bag or on its belt";
    } else if (!oneHandMelee(reg.get<Thing>(item).def)) {
        why = "only a one-handed melee weapon goes in the off hand";
    } else if (gear->weapon == kNoEntity || !reg.valid(gear->weapon) || !oneHandMelee(reg.get<Thing>(gear->weapon).def)) {
        why = "dual wielding needs a one-handed melee weapon in the main hand";
    } else {
        why = "a pawn missing an arm can't dual wield";
    }
    return false;
}

bool CombatSystem::equipOffhand(Entity pawn, Entity item, std::string& why) {
    entt::registry& reg = things_.registry();
    Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (!dualWieldAllowed_) {
        why = "dual wielding is out of the game for now";
        return false;
    }
    if (gear == nullptr || !health_.tracks(pawn) || reg.get<Health>(pawn).dead) {
        why = "that pawn can't hold anything";
        return false;
    }
    if (!reg.valid(item) || !reg.all_of<Thing>(item) || reg.get<Thing>(item).category != ThingCategory::Item || !things_.spawned(item) ||
        reg.all_of<EquippedBy>(item)) {
        why = "that is not a weapon lying on the map";
        return false;
    }
    if (!biocodeAllows(pawn, item)) {
        why = "it is locked to its owner: nobody else can use it";
        return false;
    }
    if (!oneHandMelee(reg.get<Thing>(item).def)) {
        why = "only a one-handed melee weapon goes in the off hand";
        return false;
    }
    if (gear->weapon == kNoEntity || !reg.valid(gear->weapon) || !oneHandMelee(reg.get<Thing>(gear->weapon).def)) {
        why = "dual wielding needs a one-handed melee weapon in the main hand";
        return false;
    }
    if (offhand(pawn) != kNoEntity) {
        why = "the off hand already holds a weapon";
        return false;
    }
    if (oneArmed(pawn)) {
        why = "a pawn missing an arm can't dual wield";
        return false;
    }
    things_.despawn(item);
    Gear& after = reg.get<Gear>(pawn);
    after.inventory.push_back(item);
    reg.emplace_or_replace<EquippedBy>(item, EquippedBy{pawn});
    after.offhand = item;
    biocodeTo(pawn, item);
    return true;
}

void CombatSystem::stepOffhands() {
    entt::registry& reg = things_.registry();
    for (const auto [pawn, gear] : reg.view<Gear>().each()) {
        if (gear.offhand != kNoEntity && offhand(pawn) == kNoEntity) {
            gear.offhand = kNoEntity;
        }
    }
}

bool CombatSystem::oneArmed(Entity pawn) const {
    constexpr uint16_t arms = kSeveredLeftArm | kSeveredLeftForearm | kSeveredRightArm | kSeveredRightForearm;
    // A machine's gun is mounted: losing a blade arm doesn't make it drop it.
    const Thing* thing = things_.registry().try_get<Thing>(pawn);
    if (thing != nullptr && thing->def.valid() && things_.defs().get(thing->def).flag("race.mechanical")) {
        return false;
    }
    return (health_.severed(pawn) & arms) != 0;
}

// sneed 2026-11-24: a pawn that has lost an arm (or a forearm) can't hold a weapon that needs both hands: it drops it
// where it stands (a one-handed weapon it keeps); one stowed for later goes too.
void CombatSystem::dropTwoHandersOfOneArmed() {
    entt::registry& reg = things_.registry();
    scratch_.clear();
    for (const auto [pawn, gear] : reg.view<const Gear>().each()) {
        bool holds = gear.weapon != kNoEntity && reg.valid(gear.weapon) && needsBothHands(reg.get<Thing>(gear.weapon).def);
        for (const Entity e : gear.stowed) {
            holds = holds || (reg.valid(e) && needsBothHands(reg.get<Thing>(e).def));
        }
        if (holds && oneArmed(pawn)) {
            scratch_.push_back(pawn);
        }
    }
    std::sort(scratch_.begin(), scratch_.end());
    for (const Entity pawn : scratch_) {
        std::vector<Entity> gone;
        const Gear& gear = reg.get<Gear>(pawn);
        if (gear.weapon != kNoEntity && reg.valid(gear.weapon) && needsBothHands(reg.get<Thing>(gear.weapon).def)) {
            gone.push_back(gear.weapon);
        }
        for (const Entity e : gear.stowed) {
            if (reg.valid(e) && needsBothHands(reg.get<Thing>(e).def)) {
                gone.push_back(e);
            }
        }
        for (const Entity e : gone) {
            drop(pawn, e);
        }
    }
}

namespace {
int combatQualityOf(const entt::registry& reg, Entity item, int fallback, size_t levels) {
    if (item == kNoEntity || !reg.valid(item)) {
        return fallback;
    }
    const Quality* q = reg.try_get<Quality>(item);
    return q != nullptr ? std::min(static_cast<int>(q->level), static_cast<int>(levels) - 1) : fallback;
}
}  // namespace

float CombatSystem::meleeDamageFactor(Entity weapon, DefId damageType) const {
    const entt::registry& reg = things_.registry();
    if (weapon == kNoEntity || !reg.valid(weapon) || model_->weaponQuality.empty()) {
        return 1.0f;
    }
    float factor = model_->weaponQuality[static_cast<size_t>(
                                             combatQualityOf(reg, weapon, model_->defaultQuality, model_->weaponQuality.size()))]
                       .melee;
    if (const MadeOf* made = reg.try_get<MadeOf>(weapon); made != nullptr && made->stuff.valid() && made->stuff.value < model_->stuffSharp.size()) {
        const CombatModel::ArmorKind kind =
            damageType.valid() && damageType.value < model_->armorKind.size() ? model_->armorKind[damageType.value] : CombatModel::ArmorKind::None;
        if (kind == CombatModel::ArmorKind::Sharp) {
            factor *= model_->stuffSharp[made->stuff.value];
        } else if (kind == CombatModel::ArmorKind::Blunt) {
            factor *= model_->stuffBlunt[made->stuff.value];
        }
    }
    return factor;
}

float CombatSystem::shotDamage(const Projectile& shot, float& blast) const {
    const CombatModel::Bullet* bullet = model_->bullet(shot.def);
    blast = bullet != nullptr ? bullet->blastRadius : 0.0f;
    return bullet == nullptr ? 0.0f : blast > 0.0f ? bullet->blastDamage : bullet->damage * shot.damageScale * shot.damageFactor;
}

float CombatSystem::shotSpeed(DefId weapon) const {
    const CombatModel::Gun* gun = model_->gun(weapon);
    const CombatModel::Bullet* bullet = gun != nullptr ? model_->bullet(gun->projectile) : nullptr;
    return bullet != nullptr ? bullet->speed * static_cast<float>(kStepsPerRealSecondAt1x) : 0.0f;
}

float CombatSystem::weaponDps(Entity weapon) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(weapon) || !reg.all_of<Thing>(weapon)) {
        return 0.0f;
    }
    const DefId def = reg.get<Thing>(weapon).def;
    if (const CombatModel::Gun* gun = model_->gun(def)) {
        const CombatModel::Bullet* bullet = model_->bullet(gun->projectile);
        if (bullet == nullptr) {
            return 0.0f;
        }
        const float perShot = bullet->blastRadius > 0.0f ? std::max(bullet->damage, bullet->blastDamage)
                                                         : bullet->damage * static_cast<float>(std::max(1, bullet->pellets));
        const int burst = std::max(1, gun->burst);
        const float cycleSteps = static_cast<float>(std::max(1, gun->warmup + gun->cooldown + (burst - 1) * std::max(0, gun->burstGap)));
        const float cycleSeconds = cycleSteps / static_cast<float>(kStepsPerRealSecondAt1x);
        return perShot * static_cast<float>(burst) / cycleSeconds * gun->accuracy[2] * rangedAccuracyFactor(weapon) * rangedDamageFactor(weapon);
    }
    const Def& d = things_.defs().get(def);
    const size_t tools = d.count("tools");
    float weighted = 0.0f;
    float weights = 0.0f;
    for (size_t i = 0; i < tools; ++i) {
        const std::string base = "tools." + std::to_string(i);
        const float power = static_cast<float>(d.number((base + ".power").c_str(), 0.0));
        const float cooldown = std::max(0.1f, static_cast<float>(d.number((base + ".cooldownTime").c_str(), 2.0)));
        const float weight = static_cast<float>(d.number((base + ".chanceFactor").c_str(), 1.0)) * std::max(0.1f, power);
        weighted += weight * power / cooldown;
        weights += weight;
    }
    if (weights <= 0.0f) {
        return 0.0f;
    }
    DefId sharp = things_.defs().idOf("DamageTypes", "Cut");
    return weighted / weights * (sharp.valid() ? meleeDamageFactor(weapon, sharp) : 1.0f);
}

float CombatSystem::rangedAccuracyFactor(Entity weapon) const {
    if (model_->weaponQuality.empty()) {
        return 1.0f;
    }
    return model_->weaponQuality[static_cast<size_t>(
                                     combatQualityOf(things_.registry(), weapon, model_->defaultQuality, model_->weaponQuality.size()))]
        .accuracy;
}

float CombatSystem::rangedDamageFactor(Entity weapon) const {
    if (model_->weaponQuality.empty()) {
        return 1.0f;
    }
    return model_->weaponQuality[static_cast<size_t>(
                                     combatQualityOf(things_.registry(), weapon, model_->defaultQuality, model_->weaponQuality.size()))]
        .damage;
}

bool CombatSystem::isGun(DefId def) const {
    return model_->gun(def) != nullptr;
}

void CombatSystem::receive(Projectile shot) {
    shot.launcher = kNoEntity;
    shot.drawn = DrawnAim{};
    entt::registry& reg = things_.registry();
    reg.emplace<Projectile>(reg.create(), shot);
}

void CombatSystem::step(Rng& rng) {
    entt::registry& reg = things_.registry();
    stepRolls();
    dropTwoHandersOfOneArmed();
    motion_->step();  // rolls, sidesteps, staggers, knockdowns and lunging swings move their bodies
    stepKicks();
    stepHands();
    stepSwitches();
    stepOffhands();
    // Pawns face where they aim, else where they walk. The point aimed at turns with its target, so everyone turns together at
    // the end: turning one by one hung on the order the pawns are kept in, which a loaded game doesn't share.
    struct Turn {
        Posture* posture;
        float x, y;
    };
    std::vector<Turn> turns;
    for (const auto [pawn, posture, mover] : reg.view<Posture, const Mover>().each()) {
        if (things_.still(pawn)) {
            continue;
        }
        const Shooter* s = reg.try_get<Shooter>(pawn);
        const Position* pos = reg.try_get<Position>(pawn);
        if (s != nullptr && pos != nullptr && (s->phase == ShotPhase::Aiming || s->phase == ShotPhase::Firing)) {
            float ax = s->aimX;
            float ay = s->aimY;
            float az = 0.0f;
            if (s->target != kNoEntity) {
                aimPoint(s->target, ax, ay, az);
            }
            const float dx = ax - pos->x;
            const float dy = ay - pos->y;
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len > 0.01f) {
                turns.push_back({&posture, dx / len, dy / len});
            }
        } else if (const Melee* swing = reg.try_get<Melee>(pawn);
                   swing != nullptr && swing->phase != MeleePhase::Ready &&
                   (swing->aimed() ||
                    (swing->target != kNoEntity && (swing->phase == MeleePhase::Windup || swing->finisher != 0)) ||
                    (recoveryTurnLock_ && swing->phase == MeleePhase::Recovery && swing->focus != kNoEntity))) {
            // Swinging at someone (or through a finisher): it keeps facing its target while its feet walk (sneed
            // 2026-11-20: a swing while walking turned the body the way it walked, away from whom it struck). So does one
            // where the player clicked, to the end of its recovery (sneed 2026-12-27, MeleeSystem::turnToAim). Locked on,
            // the recovery doesn't turn either (sneed 2026-12-18, MeleeSystem::faceFocus): the body stays as it struck.
        } else if (!health_.incapacitated(pawn) && !reg.all_of<BodyMotion>(pawn)) {
            // A body a clip or a push is moving keeps the way it faced (or the clip's own turn): a stagger back
            // doesn't turn it round to face its push (docs/design/body-motion.md).
            const float speed = std::sqrt(mover.vx * mover.vx + mover.vy * mover.vy);
            if (speed > 1e-4f && !(ownTurn_ && ownTurn_(pawn))) {  // a heavy animal turned itself (big-animals.md)
                turns.push_back({&posture, mover.vx / speed, mover.vy / speed});
            }
        }
    }
    for (const Turn& turn : turns) {
        turn.posture->facingX = turn.x;
        turn.posture->facingY = turn.y;
    }
    stepBlocking();

    // Triggers, in id order: they share the random stream.
    scratch_.clear();
    for (const Entity pawn : reg.view<Shooter>()) {
        scratch_.push_back(pawn);
    }
    std::sort(scratch_.begin(), scratch_.end());
    things_.dropStill(scratch_);
    for (const Entity pawn : scratch_) {
        updateShooter(pawn, reg.get<Shooter>(pawn), rng);
    }

    // Pawns thrown down by a blast (F9) get up when their time is over.
    scratch_.clear();
    for (const Entity pawn : reg.view<KnockedDown>()) {
        scratch_.push_back(pawn);
    }
    std::sort(scratch_.begin(), scratch_.end());
    things_.dropStill(scratch_);
    for (const Entity pawn : scratch_) {
        if (reg.any_of<Held, Thrown>(pawn)) {
            continue;  // in a beast's jaws or the air: ThrowSystem has it, and says when it lies still
        }
        KnockedDown& k = reg.get<KnockedDown>(pawn);
        if (k.side < 0 && !k.gettingUp) {
            k.side = motion_->knockdownSide(pawn);
        }
        const bool out = health_.incapacitated(pawn);
        if (k.stepsLeft > 0) {
            --k.stepsLeft;
        }
        // Still falling (the knockdown clip plays on past the time down): it lies there until the fall is over.
        if (!out && (k.stepsLeft > 0 || (!k.gettingUp && motion_->moving(pawn)))) {
            continue;
        }
        if (!out && !k.gettingUp) {
            // Then up, with the get-up clip, standing at its end (still knocked down until then: it can't act).
            if (const int steps = motion_->getUp(pawn, k.side); steps > 0) {
                k.gettingUp = true;
                k.stepsLeft = steps;
                if (Posture* posture = reg.try_get<Posture>(pawn)) {
                    posture->stance = k.before;
                }
                continue;
            }
        }
        if (Posture* posture = reg.try_get<Posture>(pawn)) {
            posture->stance = k.before;
        }
        reg.remove<KnockedDown>(pawn);
    }

    // Staggered pawns walk at full speed again when their time is over (AN1).
    scratch_.clear();
    for (const Entity pawn : reg.view<Staggered>()) {
        scratch_.push_back(pawn);
    }
    std::sort(scratch_.begin(), scratch_.end());
    things_.dropStill(scratch_);
    for (const Entity pawn : scratch_) {
        if (--reg.get<Staggered>(pawn).stepsLeft <= 0) {
            reg.remove<Staggered>(pawn);
        }
    }
    // Poise (part C): the knock-down immunity and the stagger wait run out.
    scratch_.clear();
    for (const Entity pawn : reg.view<Poise>()) {
        scratch_.push_back(pawn);
    }
    std::sort(scratch_.begin(), scratch_.end());
    things_.dropStill(scratch_);
    for (const Entity pawn : scratch_) {
        Poise& poise = reg.get<Poise>(pawn);
        poise.immuneLeft = std::max(0, poise.immuneLeft - 1);
        poise.staggerWait = std::max(0, poise.staggerWait - 1);
        if (poise.immuneLeft == 0 && poise.staggerWait == 0) {
            reg.remove<Poise>(pawn);
        }
    }

    // Projectiles, in id order: one may knock down a wall another would have hit. Their own list, not scratch_: an
    // impact can kill a pawn whose death fills scratch_ again (a hunter-killer drone shot down mid-flight did).
    std::vector<Entity> shots;
    for (const Entity shot : reg.view<Projectile>()) {
        shots.push_back(shot);
    }
    std::sort(shots.begin(), shots.end());
    for (const Entity shot : shots) {
        if (!reg.valid(shot) || !reg.all_of<Projectile>(shot)) {
            continue;
        }
        Projectile& p = reg.get<Projectile>(shot);
        if (things_.stopped() && (things_.still(p.launcher) || p.sinceBounce >= 0)) {
            continue;  // hangs in the air while time stands still (abilities.md "Time stop")
        }
        ++p.age;
        const CombatModel::Bullet& flying = *model_->bullet(p.def);
        if (flying.bounce.bounces()) {
            // A grenade shell: bursts on a pawn at once, bounces off everything else, bursts at its fuse's end.
            if (p.sinceBounce >= 0) {
                ++p.sinceBounce;
            }
            TraceHit hit;
            float impactSpeed = 0.0f;
            const float wasX = p.x;
            const float wasY = p.y;
            const float wasZ = p.z;
            const BounceResult result = flyBouncing(p.x, p.y, p.z, p.vx, p.vy, p.vz, p.level, p.launcher, p.startCell,
                                                    flying.gravityFactor, flying.bounce, hit, impactSpeed);
            p.level = map_.levelAcross(wasX, wasY, p.x, p.y, p.level);
            if (float dx = wasX, dy = wasY, dz = wasZ; result == BounceResult::Flew && doorway_ && doorway_(dx, dy, dz, p.x, p.y, p.z, 1.0f, p.level)) {
                p.x = dx;
                p.y = dy;
                p.z = dz;
                p.startCell = CellPos{-1, -1, 0};
            }
            bool burst = result == BounceResult::Pawn;
            if (result == BounceResult::Gone && overEdge_ && !map_.inBounds(CellPos{static_cast<int>(std::floor(p.x + p.vx)), static_cast<int>(std::floor(p.y + p.vy)), p.level})) {
                Projectile over = p;
                over.vz -= model_->gravity * flying.gravityFactor;
                over.x += over.vx;
                over.y += over.vy;
                over.z += over.vz;
                reg.destroy(shot);
                overEdge_(over);
                continue;
            }
            if (result == BounceResult::Gone) {
                burst = true;
                hit.kind = ProjectileHitKind::Gone;
            }
            if (result == BounceResult::Bounced && p.sinceBounce < 0) {
                p.sinceBounce = 0;
            }
            const int toFuse = std::min(flying.bounce.flightFuse - p.age,
                                        p.sinceBounce >= 0 ? flying.bounce.bounceFuse - p.sinceBounce : flying.bounce.flightFuse);
            if (!burst && toFuse <= 0) {
                burst = true;
                hit = TraceHit{};
                hit.kind = ProjectileHitKind::Gone;
                hit.x = p.x;
                hit.y = p.y;
                hit.z = p.z;
            }
            if (!burst && result == BounceResult::Bounced && impactSpeed > kCombatBounceAudibleSpeed && events_ != nullptr) {
                Event e;  // the grenade's clunk (Sound.cpp plays the def's `landed` cue)
                e.type = EventType::GrenadeLanded;
                e.thing = shot;
                e.def = p.def;
                e.x = p.x;
                e.y = p.y;
                e.z = p.z;
                e.amount = static_cast<float>(toFuse);
                e.cell = CellPos{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), p.level};
                events_->push_back(std::move(e));
            }
            if (burst) {
                impact(shot, p, hit);
                reg.destroy(shot);
            }
            continue;
        }
        const float g = model_->gravity * flying.gravityFactor;
        const float nx = p.x + p.vx;
        const float ny = p.y + p.vy;
        const float nz = p.z + p.vz - 0.5f * g;
        TraceHit hit = trace(p.x, p.y, p.z, nx, ny, nz, p.level, p.launcher, p.startCell, true,
                             p.drawn.pawn != kNoEntity ? &p.drawn : nullptr, true);
        const CellPos next{static_cast<int>(std::floor(nx)), static_cast<int>(std::floor(ny)), p.level};
        if (hit.kind == ProjectileHitKind::None && (p.age > (flying.maxFlight > 0 ? flying.maxFlight : model_->maxFlight) || !map_.inBounds(next))) {
            hit.kind = ProjectileHitKind::Gone;
            hit.x = nx;
            hit.y = ny;
            hit.z = nz;
        }
        const bool leaves = overEdge_ && hit.kind == ProjectileHitKind::Gone && !map_.inBounds(next) &&
                            p.age <= (flying.maxFlight > 0 ? flying.maxFlight : model_->maxFlight);
        // Into a dimensional door before it meets anything: on from the same place of the other end, the way it was going.
        if (doorway_ && doorway_(p.x, p.y, p.z, nx, ny, nz, hit.kind == ProjectileHitKind::None || hit.kind == ProjectileHitKind::Gone ? 1.0f : hit.t, p.level)) {
            p.startCell = CellPos{-1, -1, 0};
            p.drawn = DrawnAim{};
            continue;
        }
        // A flying machine in the way first (Aircraft.h): the shot ends on it.
        if (airTest_) {
            float airT = 1.0f;
            uint32_t airId = 0;
            if (airTest_(p.x, p.y, p.z, nx, ny, nz, p.launcher, airT, airId) &&
                (hit.kind == ProjectileHitKind::None || hit.kind == ProjectileHitKind::Gone || airT < hit.t)) {
                TraceHit air;
                air.kind = ProjectileHitKind::Gone;
                air.t = airT;
                air.x = p.x + (nx - p.x) * airT;
                air.y = p.y + (ny - p.y) * airT;
                air.z = p.z + (nz - p.z) * airT;
                const float amount = flying.blastRadius > 0.0f ? flying.blastDamage : flying.damage * p.damageScale * p.damageFactor;
                ++airHits_;
                if (airHit_) {
                    airHit_(AirHit{airId, amount, p.launcher, air.x, air.y, air.z, p.vx, p.vy, p.vz, flying.blastRadius > 0.0f});
                }
                impact(shot, p, air);
                reg.destroy(shot);
                continue;
            }
        }
        // A drum of fuel in the way (Oil.h): the shot ends in it.
        if (barrelTest_) {
            float drumT = 1.0f;
            Entity drum = kNoEntity;
            if (barrelTest_(p.x, p.y, p.z, nx, ny, nz, drumT, drum) &&
                (hit.kind == ProjectileHitKind::None || hit.kind == ProjectileHitKind::Gone || drumT < hit.t)) {
                TraceHit at;
                at.kind = ProjectileHitKind::Gone;
                at.t = drumT;
                at.x = p.x + (nx - p.x) * drumT;
                at.y = p.y + (ny - p.y) * drumT;
                at.z = p.z + (nz - p.z) * drumT;
                const float amount = flying.damage * p.damageScale * p.damageFactor;
                impact(shot, p, at);
                reg.destroy(shot);
                barrelHit_(drum, amount);
                continue;
            }
        }
        if (leaves) {
            Projectile over = p;
            over.x = nx;
            over.y = ny;
            over.z = nz;
            over.vz -= g;
            reg.destroy(shot);
            overEdge_(over);
            continue;
        }
        // An energy dome or a shield belt's bubble in the way (MechWarfare.h, ShieldBelt.h): the shot stops on it (a rocket bursts there).
        if (shieldTest_) {
            const float maxT = hit.kind == ProjectileHitKind::None || hit.kind == ProjectileHitKind::Gone ? 1.0f : hit.t;
            const float amount = flying.blastRadius > 0.0f ? flying.blastDamage : flying.damage * p.damageScale * p.damageFactor;
            float shieldT = 1.0f;
            if (shieldTest_(p.x, p.y, p.z, nx, ny, nz, p.launcher, maxT, amount, flying.blastRadius > 0.0f, shieldT)) {
                TraceHit dome;
                dome.kind = ProjectileHitKind::Gone;
                dome.t = shieldT;
                dome.x = p.x + (nx - p.x) * shieldT;
                dome.y = p.y + (ny - p.y) * shieldT;
                dome.z = p.z + (nz - p.z) * shieldT;
                impact(shot, p, dome);
                reg.destroy(shot);
                continue;
            }
        }
        if (wireHook_) {  // a wire it crosses on the way (Wires.h): the shot flies on
            wireHook_(p.x, p.y, p.z, nx, ny, nz, hit.kind == ProjectileHitKind::None || hit.kind == ProjectileHitKind::Gone ? 1.0f : hit.t,
                      flying.damage * p.damageScale * p.damageFactor);
        }
        if (hit.glass != kNoEntity && (hit.kind == ProjectileHitKind::None || hit.glassT <= hit.t)) {
            breakWindow(hit.glass, hit.glassX, hit.glassY, hit.glassZ, p.launcher);
        }
        if (hit.kind != ProjectileHitKind::None) {
            impact(shot, p, hit);
            reg.destroy(shot);
            continue;
        }
        p.level = map_.levelAcross(p.x, p.y, nx, ny, p.level);
        p.x = nx;
        p.y = ny;
        p.z = nz;
        p.vz -= g;
        if (flying.thrust > 0.0f) {
            // A rocket motor: faster along its flight each step, up to its top speed (sneed 2026-11-23).
            const float speed = std::sqrt(p.vx * p.vx + p.vy * p.vy + p.vz * p.vz);
            if (speed > 1e-6f) {
                const float faster = flying.topSpeed > 0.0f ? std::min(flying.topSpeed, speed + flying.thrust) : speed + flying.thrust;
                const float k = std::max(speed, faster) / speed;
                p.vx *= k;
                p.vy *= k;
                p.vz *= k;
            }
        }
    }
}

int CombatSystem::staggeredFor(Entity pawn) const {
    const Staggered* s = things_.registry().valid(pawn) ? things_.registry().try_get<Staggered>(pawn) : nullptr;
    return s != nullptr ? s->stepsLeft : 0;
}

float CombatSystem::staggerSpeedFactor(Entity pawn) const {
    return staggeredFor(pawn) > 0 ? model_->staggerSpeed : 1.0f;
}

void CombatSystem::stagger(Entity pawn, const HitFrom& from) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || model_->staggerSteps <= 0 || health_.incapacitated(pawn) || (!from.moves && steady_ && steady_(pawn))) {
        return;
    }
    reg.get_or_emplace<Staggered>(pawn).stepsLeft = badSteps(pawn, model_->staggerSteps);
    // The blow throws the body back along it, through the world (docs/design/body-motion.md). A roll keeps its own path.
    // A bullet can slow a swinging fighter, but must not replace its attack with the short directional flinch.
    // The hit event still kicks the struck zone. A real knockdown has its own path in knockDown().
    const Melee* swing = reg.try_get<Melee>(pawn);
    const bool striking = swing != nullptr && swing->phase != MeleePhase::Ready;
    const BodyMotion* path = reg.try_get<BodyMotion>(pawn);
    // A retreating gunner may have a plain push for a backstep. It still needs the directional bullet recoil.
    const bool inClip = path != nullptr && path->clip.valid();
    if (const Position* at = reg.try_get<Position>(pawn); from.known && at != nullptr && !rollLocked(pawn) &&
        (from.blow || (!striking && !inClip))) {
        motion_->throwBody(pawn, at->x - from.x, at->y - from.y, false, 1.0f, from.blow);
    }
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PawnStaggered;
        e.thing = pawn;
        e.amount = static_cast<float>(model_->staggerSteps);
        if (const Position* pos = reg.try_get<Position>(pawn)) {
            e.x = pos->x;
            e.y = pos->y;
        }
        events_->push_back(std::move(e));
    }
}

bool CombatSystem::jolt(Entity pawn, int part, DefId damageType, float force, float dealt, const HitFrom& from) {
    entt::registry& reg = things_.registry();
    const float zoneHp = reg.valid(pawn) ? health_.partZoneHp(pawn, part) : 0.0f;
    if (zoneHp <= 0.0f) {
        return false;
    }
    const float factor = damageType.valid() && damageType.value < model_->poiseForce.size() ? model_->poiseForce[damageType.value] : 1.0f;
    const float push = force * factor;
    if (health_.incapacitated(pawn) || !things_.spawned(pawn) || !reg.all_of<Posture, Position>(pawn)) {
        return true;
    }
    if (steady_ && steady_(pawn)) {
        return true;  // set on their target: it hurts and that is all
    }
    Poise* poise = reg.try_get<Poise>(pawn);
    // Knock-down: the blow's force beats the pawn's poise, and it isn't still getting over the last one.
    if (push > model_->poiseBase * talentFactor(pawn, "poise") && (poise == nullptr || poise->immuneLeft <= 0) && !reg.all_of<KnockedDown>(pawn)) {
        knockDown(pawn, from, push);
        poise = &reg.get_or_emplace<Poise>(pawn);
        poise->immuneLeft = model_->poiseImmuneSteps;
        return true;
    }
    // Stagger: only a hit that took over a tenth of the zone's hit points, and once per 5 s.
    if (dealt > model_->staggerPartShare * zoneHp && (poise == nullptr || poise->staggerWait <= 0) && !reg.all_of<KnockedDown>(pawn)) {
        stagger(pawn, from);
        reg.get_or_emplace<Poise>(pawn).staggerWait = model_->staggerEverySteps;
    }
    return true;
}

bool CombatSystem::knockDown(Entity pawn, const HitFrom& from, float push, int steps) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || health_.incapacitated(pawn) || !things_.spawned(pawn) || !reg.all_of<Posture, Position>(pawn) ||
        reg.all_of<KnockedDown>(pawn)) {
        return false;
    }
    Posture& posture = reg.get<Posture>(pawn);
    if (steps < 0) {
        steps = static_cast<int>(std::min(model_->knockMaxSteps, model_->knockBaseSteps + model_->knockStepsPerDamage * push));
    }
    steps = badSteps(pawn, steps);
    reg.emplace<KnockedDown>(pawn, KnockedDown{steps, posture.stance, false, -1});
    posture.stance = Stance::Prone;
    if (Shooter* shooter = reg.try_get<Shooter>(pawn);
        shooter != nullptr && (shooter->phase == ShotPhase::Aiming || shooter->phase == ShotPhase::Firing)) {
        shooter->phase = ShotPhase::Ready;
        shooter->shotsLeft = 0;
        shooter->stepsLeft = 0;
    }
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->path.clear();
        mover->next = 0;
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    // Knocked off its feet: the body goes down along the blow, through the world (docs/design/body-motion.md).
    if (const Position& here = reg.get<Position>(pawn); from.known) {
        motion_->throwBody(pawn, here.x - from.x, here.y - from.y, true);
    }
    if (events_ != nullptr) {
        const Position& at = reg.get<Position>(pawn);
        Event e;
        e.type = EventType::PawnKnockedDown;
        e.thing = pawn;
        e.target = kNoEntity;
        e.def = reg.get<Thing>(pawn).def;
        e.amount = static_cast<float>(steps);
        e.x = at.x;
        e.y = at.y;
        e.z = map_.heightAt(at.x, at.y, Map::footLevel(at.level));
        e.cell = cellOf(at);
        e.message = "poise";
        events_->push_back(std::move(e));
    }
    return true;
}

float CombatSystem::traitMeleeDamage(Entity pawn) const {
    // Wimp's trait factor and the lineage's (Orcoid +10%, docs/design/races.md).
    const PawnGenes* genes = things_.registry().valid(pawn) ? things_.registry().try_get<PawnGenes>(pawn) : nullptr;
    const Health* health = things_.registry().valid(pawn) ? things_.registry().try_get<Health>(pawn) : nullptr;
    return (traits_ != nullptr ? traits_->of(pawn).meleeDamageFactor : 1.0f) * (genes != nullptr ? genes->effects.meleeDamage : 1.0f) *
           (health != nullptr ? health->meleeFactor : 1.0f) *  // juggernaut serum
           (things_.registry().valid(pawn) ? physique_.melee(things_.registry().try_get<Needs>(pawn)) : 1.0f) *
           talentFactor(pawn, "meleeDamage");
}

float CombatSystem::talentFactor(Entity pawn, const char* stat) const {
    return talents_ != nullptr ? static_cast<float>(talents_->statFactor(pawn, stat)) : 1.0f;
}

int CombatSystem::badSteps(Entity pawn, int steps) const {
    const float share = talentFactor(pawn, "badEffects");
    return share == 1.0f || steps <= 0 ? steps : std::max(1, static_cast<int>(std::lround(static_cast<float>(steps) * share)));
}

float CombatSystem::pierce(Entity attacker, float penetration) const {
    const float cut = talentFactor(attacker, "armorPiercing") - 1.0f;
    return cut <= 0.0f || penetration >= 1.0f ? penetration : 1.0f - (1.0f - penetration) * (1.0f - std::min(1.0f, cut));
}

int CombatSystem::poiseImmuneFor(Entity pawn) const {
    const Poise* p = things_.registry().valid(pawn) ? things_.registry().try_get<Poise>(pawn) : nullptr;
    return p != nullptr ? p->immuneLeft : 0;
}

int CombatSystem::staggerWaitFor(Entity pawn) const {
    const Poise* p = things_.registry().valid(pawn) ? things_.registry().try_get<Poise>(pawn) : nullptr;
    return p != nullptr ? p->staggerWait : 0;
}

int CombatSystem::knockedDownFor(Entity pawn) const {
    const KnockedDown* k = things_.registry().valid(pawn) ? things_.registry().try_get<KnockedDown>(pawn) : nullptr;
    // Still down while the fall's clip plays on past stepsLeft: at least 1 until it is up.
    return k != nullptr ? std::max(1, k->stepsLeft) : 0;
}

bool CombatSystem::gettingUp(Entity pawn) const {
    const KnockedDown* k = things_.registry().valid(pawn) ? things_.registry().try_get<KnockedDown>(pawn) : nullptr;
    return k != nullptr && k->gettingUp;
}

// An outside part of the pawn's body, by its share of the body, among those still there.
int CombatSystem::pickOutsidePart(Entity pawn, Rng& rng) const {
    const CombatModel::Kind* kind = model_->kind(things_.registry().get<Thing>(pawn).def);
    if (kind == nullptr) {
        return -1;
    }
    // On a corpse that can be cut up a part at 0 still takes hits (they pile up past 0); otherwise only parts with hit
    // points left.
    const Health* health = things_.registry().try_get<Health>(pawn);
    const bool corpse = health != nullptr && health->dead && health_.takesCorpseHits(pawn);
    const auto open = [&](size_t q) {
        return corpse ? health_.hasPart(pawn, static_cast<int>(q)) : health_.partHitPoints(pawn, static_cast<int>(q)) > 0.0f;
    };
    float total = 0.0f;
    for (size_t q = 0; q < kind->parts.size(); ++q) {
        if (!kind->parts[q].inside && open(q)) {
            total += kind->parts[q].ownOutside;
        }
    }
    if (total <= 0.0f) {
        return -1;
    }
    const float roll = rng.unit() * total;
    float acc = 0.0f;
    int pick = -1;
    for (size_t q = 0; q < kind->parts.size(); ++q) {
        if (kind->parts[q].inside || !open(q) || kind->parts[q].ownOutside <= 0.0f) {
            continue;
        }
        acc += kind->parts[q].ownOutside;
        pick = static_cast<int>(q);
        if (roll < acc) {
            break;
        }
    }
    return pick;
}

ExplosionResult CombatSystem::explode(const Explosion& given) {
    Explosion ex = given;
    ex.level = map_.levelNear(ex.x, ex.y, ex.z, ex.level);  // on a floating rock, or fallen off one
    ex.damage *= talentFactor(given.instigator, "blastDamage");  // the thrower's or shooter's talents
    ex.penetration = pierce(given.instigator, ex.penetration);
    ExplosionResult result;
    entt::registry& reg = things_.registry();
    if (burstHook_ && ex.radius > 0.0f) {
        burstHook_(ex);
    }
    if (ex.radius <= 0.0f || ex.damage < 0.0f || (ex.damage == 0.0f && !ex.sourceDef.valid())) {
        return result;
    }
    // A harmless burst (a smoke or tox shell, damage 0): only the event, for its gas, look and sound (docs/design/gas.md).
    if (ex.damage == 0.0f) {
        if (events_ != nullptr) {
            Event e;
            e.type = EventType::Explosion;
            e.thing = ex.source;
            e.target = ex.instigator;
            e.def = ex.damageType;
            e.struckDef = ex.sourceDef;
            e.amount = ex.radius;
            e.x = ex.x;
            e.y = ex.y;
            e.z = ex.z;
            e.cell = CellPos{static_cast<int>(std::floor(ex.x)), static_cast<int>(std::floor(ex.y)), ex.level};
            events_->push_back(std::move(e));
        }
        return result;
    }
    Rng rng(ex.seed);
    const CombatModel::Blast blast = ex.damageType.valid() && ex.damageType.value < model_->blast.size()
                                         ? model_->blast[ex.damageType.value]
                                         : CombatModel::Blast{};
    const float edge = model_->edgeFactor;
    const auto falloff = [&](float d) { return 1.0f - (1.0f - edge) * std::clamp(d / ex.radius, 0.0f, 1.0f); };
    const float bx = ex.x;
    const float by = ex.y;
    const float bz = ex.z + model_->blastHeight;
    const CellPos nowhere{-100000, -100000, ex.level};

    if (events_ != nullptr) {
        Event e;
        e.type = EventType::Explosion;
        e.thing = ex.source;
        e.target = ex.instigator;
        e.def = ex.damageType;
        e.struckDef = ex.sourceDef;
        e.amount = ex.radius;
        e.x = ex.x;
        e.y = ex.y;
        e.z = ex.z;
        e.cell = CellPos{static_cast<int>(std::floor(ex.x)), static_cast<int>(std::floor(ex.y)), ex.level};
        events_->push_back(std::move(e));
    }

    // ---- Pawns, in id order.
    scratch_.clear();
    for (const auto [pawn, thing, pos, posture] : reg.view<const Thing, const Position, const Posture>().each()) {
        (void)thing;
        (void)posture;
        if (pos.level != ex.level) {
            continue;
        }
        const float dx = pos.x - bx;
        const float dy = pos.y - by;
        if (dx * dx + dy * dy <= (ex.radius + 1.0f) * (ex.radius + 1.0f)) {
            scratch_.push_back(pawn);
        }
    }
    std::sort(scratch_.begin(), scratch_.end());
    const std::vector<Entity> pawns = scratch_;
    for (const Entity pawn : pawns) {
        const Health* health = reg.try_get<Health>(pawn);
        const CombatModel::Kind* kind = model_->kind(reg.get<Thing>(pawn).def);
        if (ex.ability && spares_ != nullptr && (*spares_)(ex.instigator, pawn)) {
            continue;
        }
        if (kind == nullptr || (health != nullptr && health->dead && !health_.takesCorpseHits(pawn))) {
            continue;
        }
        const bool corpse = health != nullptr && health->dead;
        const Position pos = reg.get<Position>(pawn);
        const int stance = static_cast<int>(combatStanceOf(reg, pawn));
        const float ground = map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level)) + liftOf(pawn);
        float chest[3];
        if (!aimPoint(pawn, chest[0], chest[1], chest[2])) {
            continue;
        }
        const float samples[3][3] = {{chest[0], chest[1], chest[2]},
                                     {pos.x, pos.y, ground + 0.25f},
                                     {pos.x, pos.y, ground + std::max(0.3f, kind->poses[stance].top - 0.1f)}};
        float sum = 0.0f;
        float nearest = ex.radius;
        for (const auto& sample : samples) {
            const float sx = sample[0] - bx;
            const float sy = sample[1] - by;
            const float sz = sample[2] - bz;
            const float d = std::sqrt(sx * sx + sy * sy + sz * sz);
            if (d > ex.radius) {
                continue;
            }
            const TraceHit hit = trace(bx, by, bz, sample[0], sample[1], sample[2], ex.level, kNoEntity, nowhere, false);
            if (hit.kind != ProjectileHitKind::None && hit.t < 0.97f) {
                continue;  // a wall, a rock or the ground between
            }
            sum += falloff(d);
            nearest = std::min(nearest, d);
        }
        const bool mechanicalBody = things_.defs().get(reg.get<Thing>(pawn).def).flag("race.mechanical");
        // A corpse still tears whole (sneed 2026-11-20); the living take the explosive's factor for their body.
        const float bodyFactor = corpse ? 1.0f : mechanicalBody ? model_->blastMechanicalFactor * blast.machine : model_->blastFleshFactor;
        float amount = ex.damage * (sum / 3.0f) * model_->stanceFactor[stance] * bodyFactor;
        if (amount < 1.0f) {
            continue;
        }
        if (!corpse) {
            amount = pastGuard(pawn, amount, HitFrom{true, bx, by});
            if (amount < 1.0f) {
                continue;  // behind a guard held up toward it
            }
        }
        // A shield belt (ShieldBelt.h) takes a blast's shock and splinters, all of it at once; what is at least half fire or cold, and gas, go
        // through. One that breaks under it leaves its wearer whole but no longer on its feet.
        BeltResult belt = BeltResult::None;
        if (!corpse && ex.damageType.valid() && ex.damageType.value < model_->blastMix.size()) {
            const DamageMix& mix = model_->blastMix[ex.damageType.value];
            const bool shock = mix.sub == DamageSub::Electric && mix.share[2] > 0.0f;
            if (shock || mix.share[2] < 0.5f * mix.total()) {
                belt = beltStops(BeltHit{pawn, amount, bx, by, bz, shock});
                if (belt == BeltResult::Stopped) {
                    continue;
                }
            }
        }
        // Fragments: a hard enough blast splits into 2 to 4 pieces, each on a part of its own.
        int pieces = 1;
        if (belt == BeltResult::Broke) {
            pieces = 0;
        } else if (corpse) {
            // A blast at a corpse tears it whole (sneed, 2026-11-20: a rocket at a corpse must take it apart): one piece,
            // all of it piling past 0 on the part it meets. What it meets may be an ear or an eye, which shows nothing: then
            // the next part takes it too, until something has come off (the gore smoke, 2027-01-01: one rocket in 30).
            pieces = 4;
        } else if (amount >= blast.fragmentMinDamage && blast.fragmentsMax > blast.fragmentsMin) {
            pieces = blast.fragmentsMin + static_cast<int>(rng.below(static_cast<uint32_t>(blast.fragmentsMax - blast.fragmentsMin + 1)));
        } else if (amount >= blast.fragmentMinDamage) {
            pieces = blast.fragmentsMin;
        }
        float weights[8];
        pieces = std::min(pieces, 8);
        float weightSum = 0.0f;
        for (int i = 0; i < pieces; ++i) {
            weights[i] = 0.5f + rng.unit();
            weightSum += weights[i];
        }
        float dealt = 0.0f;
        const uint16_t tornBefore = corpse ? health_.severed(pawn) : uint16_t{0};
        const std::vector<std::string> zoneNamesOf = corpse ? health_.zoneNames(pawn) : std::vector<std::string>{};
        for (int i = 0; i < pieces; ++i) {
            int part = pickOutsidePart(pawn, rng);
            // On a corpse the blast tears off what sticks out (a limb, the head): the trunk comes apart only from one
            // hit big enough on its own, which a blast's share rarely is, so a pick on the trunk is tried again.
            for (int retry = 0; corpse && part >= 0 && retry < 8; ++retry) {
                const int zone = health_.partZone(pawn, part);
                if (zone < 0 || zone >= static_cast<int>(zoneNamesOf.size()) || zoneNamesOf[static_cast<size_t>(zone)] != "Torso") {
                    break;
                }
                part = pickOutsidePart(pawn, rng);
            }
            if (part < 0) {
                break;
            }
            const float share = corpse ? amount : amount * weights[i] / weightSum;
            PawnHitResult piece = armorPass(pawn, part, ex.damageType, share, ex.penetration, rng, true, HitFrom{true, bx, by});
            if (corpse) {
                // Clothes don't keep a blast from tearing a dead body apart (the gore smoke's rocket at a dressed corpse
                // tore nothing off when the parka took the piece): the whole share lands, the clothes still wear.
                piece.deflected = false;
                piece.shieldBlocked = false;
                piece.amount = std::max(piece.amount, share);
                if (!piece.damageType.valid()) {
                    piece.damageType = ex.damageType;
                }
            }
            if (piece.deflected || piece.amount <= 0.0f) {
                wearApparel(pawn, piece);
                continue;
            }
            // A piece after the one that killed tears like a blast at a corpse: all of it past 0 (sneed, 2026-11-22).
            const bool deadNow = health != nullptr && health->dead;
            const bool alive = health_.applyHit(pawn, piece.damageType, piece.amount, part, corpse || deadNow);
            wearApparel(pawn, piece);
            if (!corpse) {
                noteHarm(pawn, ex.instigator);
                // A hard piece on a living arm or leg tears it off (sneed, 2026-11-22: "dismembering seems hard to do even
                // with a rocket").
                if (health != nullptr && !health->dead && health_.blastTear(pawn, part, piece.amount)) {
                    ++result.limbsTorn;
                }
            }
            if (!alive && !corpse) {
                break;
            }
            dealt += piece.amount;
            if (corpse && health_.severed(pawn) != tornBefore) {
                break;
            }
        }
        if (dealt > 0.0f && !corpse) {
            ++result.pawnsHurt;
        }
        // A corpse is thrown too (sneed, 2026-11-20), as far as a living body would be, without the knock-down; so is
        // one this blast just killed.
        if ((corpse || (health != nullptr && health->dead)) && amount >= model_->knockMinDamage && things_.spawned(pawn)) {
            const Position& at = reg.get<Position>(pawn);
            const float pushX = at.x - bx;
            const float pushY = at.y - by;
            const float share = std::clamp(1.0f - nearest / ex.radius, 0.0f, 1.0f);
            if (const float push = model_->knockbackMetres * share; push > 0.01f && pushX * pushX + pushY * pushY > 1e-4f) {
                motion_->push(pawn, pushX, pushY, push, motion_->rules().blastSteps);
            }
            continue;
        }
        // Already down (crawling or out): no knock-down clip, which stood it up; punted along the ground like a body,
        // then lying still a moment before it crawls on (BlastPunted).
        // Any blast that reaches it does this, even one too weak to knock a standing pawn down (sneed 2026-12-09).
        if (amount > 0.0f && (health == nullptr || !health->dead) && things_.spawned(pawn) && health_.incapacitated(pawn)) {
            const Position& at = reg.get<Position>(pawn);
            const float pushX = at.x - bx;
            const float pushY = at.y - by;
            const float share = std::clamp(1.0f - nearest / ex.radius, 0.0f, 1.0f);
            if (const float push = model_->knockbackMetres * share; push > 0.01f && pushX * pushX + pushY * pushY > 1e-4f) {
                motion_->push(pawn, pushX, pushY, push, motion_->rules().blastSteps);
            }
            reg.emplace_or_replace<BlastPunted>(pawn, BlastPunted{kBlastPuntRestSteps});
            if (Mover* mover = reg.try_get<Mover>(pawn)) {
                mover->path.clear();
                mover->next = 0;
                mover->vx = 0.0f;
                mover->vy = 0.0f;
            }
            ++result.pawnsPunted;
            continue;
        }
        // Knock-down: the blast throws the pawn down and away, armor or not.
        if (amount * blast.shock < model_->knockMinDamage || (health != nullptr && health->dead) || !things_.spawned(pawn)) {
            continue;
        }
        Posture& posture = reg.get<Posture>(pawn);
        const int steps = badSteps(pawn, static_cast<int>(std::min(model_->knockMaxSteps, model_->knockBaseSteps + model_->knockStepsPerDamage * amount * blast.shock)));
        KnockedDown& knocked = reg.get_or_emplace<KnockedDown>(pawn, KnockedDown{0, posture.stance, false, -1});
        if (knocked.gettingUp) {
            // Thrown down again while getting up: down afresh, the new fall's way.
            knocked.gettingUp = false;
            knocked.side = -1;
            knocked.stepsLeft = 0;
        }
        knocked.stepsLeft = std::max(knocked.stepsLeft, steps);
        posture.stance = Stance::Prone;
        if (Shooter* shooter = reg.try_get<Shooter>(pawn);
            shooter != nullptr && (shooter->phase == ShotPhase::Aiming || shooter->phase == ShotPhase::Firing)) {
            shooter->phase = ShotPhase::Ready;
            shooter->shotsLeft = 0;
            shooter->stepsLeft = 0;
        }
        Position& at = reg.get<Position>(pawn);
        float pushX = at.x - bx;
        float pushY = at.y - by;
        float len = std::sqrt(pushX * pushX + pushY * pushY);
        if (len < 0.05f) {
            pushX = posture.facingX;
            pushY = posture.facingY;
            len = 1.0f;
        }
        const float share = std::clamp(1.0f - nearest / ex.radius, 0.0f, 1.0f);
        // Thrown down and away from the blast, against walls and bodies (docs/design/body-motion.md): a person falls
        // with the knockdown clip for the way it goes, carried as far as the blast throws it (sneed, 2026-11-22).
        if (const float push = model_->knockbackMetres * share * blast.shock; push > 0.01f) {
            motion_->blastThrow(pawn, pushX, pushY, push, motion_->rules().blastSteps);
        }
        if (Mover* mover = reg.try_get<Mover>(pawn)) {
            mover->path.clear();
            mover->next = 0;
            mover->vx = 0.0f;
            mover->vy = 0.0f;
        }
        ++result.pawnsKnocked;
        if (events_ != nullptr) {
            Event e;
            e.type = EventType::PawnKnockedDown;
            e.thing = pawn;
            e.def = reg.get<Thing>(pawn).def;
            e.amount = static_cast<float>(knocked.stepsLeft);
            e.x = at.x;
            e.y = at.y;
            e.z = map_.heightAt(at.x, at.y, Map::footLevel(at.level));
            e.cell = cellOf(at);
            events_->push_back(std::move(e));
        }
    }

    // ---- Buildings: each once, at its nearest cell, in cell order. A cell behind a wall is shielded.
    struct BlastTarget {
        Entity building;
        float distance;
    };
    std::vector<BlastTarget> targets;
    const int reach = static_cast<int>(std::ceil(ex.radius)) + 1;
    const int cx = static_cast<int>(std::floor(ex.x));
    const int cy = static_cast<int>(std::floor(ex.y));
    for (int y = cy - reach; y <= cy + reach; ++y) {
        for (int x = cx - reach; x <= cx + reach; ++x) {
            const CellPos c{x, y, ex.level};
            if (!map_.inBounds(c)) {
                continue;
            }
            const Entity building = map_.buildingAt(c);
            if (building == kNoEntity || !reg.valid(building)) {
                continue;
            }
            const float nx = std::clamp(ex.x, static_cast<float>(x), static_cast<float>(x + 1));
            const float ny = std::clamp(ex.y, static_cast<float>(y), static_cast<float>(y + 1));
            const float d = std::sqrt((ex.x - nx) * (ex.x - nx) + (ex.y - ny) * (ex.y - ny));
            if (d > ex.radius) {
                continue;
            }
            // The cells strictly between the blast's cell and this one (a grid walk): a wall among them shields it.
            bool shielded = false;
            const int steps = std::max(std::abs(x - cx), std::abs(y - cy));
            for (int i = 1; i < steps && !shielded; ++i) {
                const CellPos mid{cx + (x - cx) * i / steps, cy + (y - cy) * i / steps, ex.level};
                shielded = map_.inBounds(mid) && map_.obstacleDm(mid) > 0 && map_.buildingAt(mid) != building;
            }
            if (shielded) {
                continue;
            }
            const auto at = std::find_if(targets.begin(), targets.end(), [&](const BlastTarget& t) { return t.building == building; });
            if (at == targets.end()) {
                targets.push_back(BlastTarget{building, d});
            } else {
                at->distance = std::min(at->distance, d);
            }
        }
    }
    const bool sparesBuilt = ex.ability && spares_ != nullptr && spares_->buildings(ex.instigator);
    if (sparesBuilt) {
        targets.clear();
    }
    for (const BlastTarget& target : targets) {
        if (reg.all_of<Window>(target.building)) {
            // The blast blows the glass out (docs/design/windows.md).
            const Position* wallAt = reg.try_get<Position>(target.building);
            breakWindow(target.building, wallAt != nullptr ? wallAt->x : ex.x, wallAt != nullptr ? wallAt->y : ex.y, ex.z, ex.instigator);
        }
        HitPoints* hp = reg.try_get<HitPoints>(target.building);
        if (hp == nullptr) {
            continue;
        }
        const Footprint* footprint = reg.try_get<Footprint>(target.building);
        float factor = blast.buildingFactor * model_->blastBuildingBonus;
        if (footprint != nullptr && footprint->blocksMovement) {
            factor *= blast.impassableFactor;
            if (things_.defs().get(reg.get<Thing>(target.building).def).flag("building.holdsRoof")) {
                factor *= blast.wallFactor;
            }
        }
        const Def& targetDef = things_.defs().get(reg.get<Thing>(target.building).def);
        if (targetDef.flag("building.blastProof")) {
            continue;  // a heavy bridge (RimWorld 1.6: immune to explosions)
        }
        const int damage = std::max(1, static_cast<int>(std::lround(ex.damage * falloff(target.distance) * factor)));
        Holes::note(reg, target.building, ex.x, ex.y, ex.z, hp->current, damage, HoleKind::Blast);
        hp->current -= damage;
        // A wooden bridge goes at once under a big enough blast (RimWorld: destroyOnBombDamageThreshold, 35 for a bridge).
        const double bombThreshold = targetDef.number("building.bombThreshold", 0.0);
        if (bombThreshold > 0.0 && ex.damageType == things_.defs().idOf("DamageTypes", "Bomb") && static_cast<double>(ex.damage * falloff(target.distance)) >= bombThreshold) {
            hp->current = 0;
        }
        ++result.buildingsHit;
        if (hp->current <= 0 && !things_.holeInstead(target.building)) {
            ++result.buildingsDestroyed;
            if (beforeDestroy_) {
                beforeDestroy_(target.building);
            }
            things_.destroy(target.building);
        }
    }
    // ---- Plants: grass, bushes and trees in the radius lose hit points as buildings do (RimWorld: blasts hurt plants;
    // docs/design/structure-damage.md). Cell order, so it is the same on every machine.
    if (plants_ != nullptr && model_->blastPlantFactor > 0.0f && ex.level == 0 && ex.damage > 0.0f) {
        for (int y = cy - reach; y <= cy + reach; ++y) {
            for (int x = cx - reach; x <= cx + reach; ++x) {
                const CellPos c{x, y, 0};
                if (!map_.inBounds(c) || !plants_->has(c)) {
                    continue;
                }
                const float px = static_cast<float>(x) + 0.5f - ex.x;
                const float py = static_cast<float>(y) + 0.5f - ex.y;
                const float d = std::sqrt(px * px + py * py);
                if (d > ex.radius) {
                    continue;
                }
                const int damage = static_cast<int>(std::lround(ex.damage * falloff(d) * model_->blastPlantFactor));
                if (damage > 0 && hurtPlant(c, damage, ex.x, ex.y)) {
                    ++result.plantsDestroyed;
                }
            }
        }
    }
    if (city_.blast && ex.level == 0 && ex.damage > 0.0f && !sparesBuilt) {
        const float things = ex.damage * blast.buildingFactor * model_->blastBuildingBonus;
        city_.blast(ex.x, ex.y, bz, ex.radius, things * blast.impassableFactor * blast.wallFactor, things, edge);
    }
    blastRock(ex, blast.buildingFactor * blast.impassableFactor * blast.wallFactor, falloff);
    // Knock-overs (solids.md): the blast tips over the free-standing things it reaches, once the damage is done.
    if (blastHook_ && !sparesBuilt) {
        blastHook_(ex);
    }
    return result;
}

bool CombatSystem::breakWindow(Entity wall, float x, float y, float z, Entity by) {
    if (!Windows::breakGlass(things_, wall)) {
        return false;
    }
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::WindowBroken;
        e.thing = wall;
        e.target = by;
        e.x = x;
        e.y = y;
        e.z = z;
        if (const Footprint* footprint = things_.registry().try_get<Footprint>(wall)) {
            e.cell = footprint->origin;
        }
        events_->push_back(std::move(e));
    }
    return true;
}

bool CombatSystem::hurtPlant(CellPos c, int damage, float fromX, float fromY) {
    if (plants_ == nullptr || !plants_->has(c)) {
        return false;
    }
    Event fell;
    fell.type = EventType::PlantRemoved;
    fell.cell = c;
    fell.def = plants_->defAt(c);
    fell.message = "broken";
    float tx = 0.0f;
    float ty = 0.0f;
    float radius = 0.0f;
    float height = 0.0f;
    if (plants_->trunkOf(c, tx, ty, radius, height)) {
        fallDirection(tx - fromX, ty - fromY, fell.x, fell.y);
        fell.count = static_cast<int>(plants_->growthPpm(c));
    }
    if (!plants_->damage(c, damage)) {
        return false;
    }
    if (events_ != nullptr) {
        events_->push_back(std::move(fell));
    }
    return true;
}

void CombatSystem::hurtRock(CellPos c, int damage) {
    const DefId was = rock_->defAt(c);
    if (was.valid() && damage > 0 && rock_->hit(c, damage) && events_ != nullptr) {
        rock_->tellMined(*events_, c, was);
    }
}

// A shot chips the rock it meets, bursts what stands in its way, and pods, strings and shells hanging or lying where it lands.
void CombatSystem::shootRock(const TraceHit& hit, const Projectile& p, float amount) {
    const bool met = hit.kind == ProjectileHitKind::Rock || hit.kind == ProjectileHitKind::Ground || (hit.kind == ProjectileHitKind::Building && hit.thing == kNoEntity);
    if (rock_ == nullptr || !met || amount <= 0.0f || model_->rangedBuildingFactor <= 0.0f) {
        return;
    }
    const int damage = std::max(1, static_cast<int>(std::lround(amount * model_->rangedBuildingFactor)));
    // A hair on along its way: the point lies on the cell's edge.
    const float speed = std::max(1.0e-4f, std::sqrt(p.vx * p.vx + p.vy * p.vy));
    const CellPos ahead{static_cast<int>(std::floor(hit.x + p.vx / speed * 0.05f)), static_cast<int>(std::floor(hit.y + p.vy / speed * 0.05f)), p.level};
    const CellPos before{static_cast<int>(std::floor(hit.x - p.vx / speed * 0.3f)), static_cast<int>(std::floor(hit.y - p.vy / speed * 0.3f)), p.level};
    if (hit.kind != ProjectileHitKind::Ground || rock_->isStanding(rock_->defAt(ahead))) {
        hurtRock(ahead, damage);
    }
    if (!(before == ahead) && rock_->isStanding(rock_->defAt(before))) {
        hurtRock(before, damage);
    }
    if (p.level == Map::kDeepLevel) {
        rockMap_->addScar(ahead, 8);
        rockMap_->addScar(before, 8);
    }
}

// A blast takes hit points off the rock faces it reaches and whatever stands in a cave, as RimWorld's bombs do; what hung or lay
// loose near it is gone, and the hive's hide is torn off.
void CombatSystem::blastRock(const Explosion& ex, float rockFactor, const std::function<float(float)>& falloff) {
    if (rock_ == nullptr || ex.damage <= 0.0f || (ex.level != 0 && ex.level != Map::kSkyLevel && ex.level != Map::kDeepLevel)) {
        return;
    }
    constexpr float kScarPerDamage = 5.0f;
    const int reach = static_cast<int>(std::ceil(ex.radius)) + 1;
    const int cx = static_cast<int>(std::floor(ex.x));
    const int cy = static_cast<int>(std::floor(ex.y));
    std::vector<std::pair<CellPos, int>> hits;
    std::vector<std::pair<CellPos, int>> scars;
    for (int y = cy - reach; y <= cy + reach; ++y) {
        for (int x = cx - reach; x <= cx + reach; ++x) {
            const CellPos c{x, y, ex.level};
            if (!map_.inBounds(c)) {
                continue;
            }
            const bool cave = ex.level == Map::kDeepLevel || (ex.level == 0 && map_.roof(c) == Roof::Thick);
            if (!cave && !rock_->has(c)) {
                continue;
            }
            const float nx = std::clamp(ex.x, static_cast<float>(x), static_cast<float>(x + 1)) - ex.x;
            const float ny = std::clamp(ex.y, static_cast<float>(y), static_cast<float>(y + 1)) - ex.y;
            const float d = std::sqrt(nx * nx + ny * ny);
            if (d > ex.radius) {
                continue;
            }
            // Rock behind rock is safe.
            bool shielded = false;
            const int steps = std::max(std::abs(x - cx), std::abs(y - cy));
            for (int i = 1; i < steps && !shielded; ++i) {
                const CellPos mid{cx + (x - cx) * i / steps, cy + (y - cy) * i / steps, ex.level};
                shielded = map_.inBounds(mid) && (map_.terrain(mid) == Terrain::Rock || map_.terrain(mid) == Terrain::Air || map_.obstacleDm(mid) == kObstacleTallDm);
            }
            if (shielded) {
                continue;
            }
            const float amount = ex.damage * falloff(d);
            if (rock_->has(c)) {
                hits.emplace_back(c, std::max(1, static_cast<int>(std::lround(amount * rockFactor))));
            }
            if (cave) {
                scars.emplace_back(c, static_cast<int>(std::lround(amount * kScarPerDamage)));
            }
        }
    }
    for (const auto& [c, damage] : hits) {
        hurtRock(c, damage);
    }
    for (const auto& [c, scar] : scars) {
        rockMap_->addScar(c, scar);
    }
}

int CombatSystem::damageStruck(const TraceHit& hit, float amount, bool melee) {
    if (amount <= 0.0f) {
        return 0;
    }
    if (hit.kind == ProjectileHitKind::Plant) {
        const float factor = melee ? model_->meleePlantFactor : model_->rangedPlantFactor;
        if (plants_ == nullptr || factor <= 0.0f || !plants_->has(hit.cell)) {
            return 0;
        }
        const int damage = std::max(1, static_cast<int>(std::lround(amount * factor)));
        // It falls away from where it was struck (the hit point is on the side facing the blow or the shot).
        hurtPlant(hit.cell, damage, hit.x, hit.y);
        return damage;
    }
    if (hit.kind != ProjectileHitKind::Building) {
        return 0;
    }
    entt::registry& reg = things_.registry();
    const float factor = melee ? model_->meleeBuildingFactor : model_->rangedBuildingFactor;
    if (hit.thing == kNoEntity && city_.hit && factor > 0.0f) {
        return city_.hit(hit.x, hit.y, hit.z, 0.0f, 0.0f, 0.0f, std::max(1.0f, amount * factor));
    }
    if (factor <= 0.0f || !reg.valid(hit.thing) || !reg.all_of<HitPoints>(hit.thing)) {
        return 0;
    }
    const int damage = std::max(1, static_cast<int>(std::lround(amount * factor)));
    // Where it landed, for the chips and holes drawn in it (docs/design/wall-holes.md).
    Holes::note(reg, hit.thing, hit.x, hit.y, hit.z, reg.get<HitPoints>(hit.thing).current, damage, melee ? HoleKind::Blow : HoleKind::Shot);
    damageBuilding(hit.thing, damage);
    return damage;
}

bool CombatSystem::damageBuilding(Entity building, int damage) {
    entt::registry& reg = things_.registry();
    HitPoints* hp = reg.valid(building) ? reg.try_get<HitPoints>(building) : nullptr;
    if (hp == nullptr) {
        return false;
    }
    hp->current -= std::max(0, damage);
    if (hp->current > 0 || things_.holeInstead(building)) {
        return false;
    }
    if (beforeDestroy_) {
        beforeDestroy_(building);
    }
    things_.destroy(building);
    return true;
}

void CombatSystem::drop(Entity pawn, Entity item) {
    entt::registry& reg = things_.registry();
    if (Gear* gear = reg.try_get<Gear>(pawn)) {
        if (gear->weapon == item) {
            gear->weapon = kNoEntity;
        }
        if (gear->offhand == item) {
            gear->offhand = kNoEntity;
        }
        gear->apparel.erase(std::remove(gear->apparel.begin(), gear->apparel.end(), item), gear->apparel.end());
        gear->stowed.erase(std::remove(gear->stowed.begin(), gear->stowed.end(), item), gear->stowed.end());
        gear->inventory.erase(std::remove(gear->inventory.begin(), gear->inventory.end(), item), gear->inventory.end());
    }
    if (WeaponSwitch* change = reg.try_get<WeaponSwitch>(pawn); change != nullptr && change->stepsLeft > 0) {
        // Dropping the weapon switched to, or the one in the hands, ends the switch: nothing is left to swap.
        const Gear* gear = reg.try_get<Gear>(pawn);
        if (change->to == item || gear == nullptr || gear->weapon == kNoEntity) {
            change->to = kNoEntity;
            change->stepsLeft = 0;
        }
    }
    reg.remove<EquippedBy>(item);
    reg.remove<ForcedWear>(item);  // off the body: no longer the player's pick
    const Position* pos = reg.try_get<Position>(pawn);
    if (pos == nullptr || !things_.spawnAt(item, cellOf(*pos))) {
        if (beforeDestroy_) {
            beforeDestroy_(item);
        }
        things_.destroy(item);
    }
}

bool CombatSystem::unequip(Entity pawn, Entity item) {
    entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (gear == nullptr || !reg.valid(item) ||
        (gear->weapon != item && std::find(gear->apparel.begin(), gear->apparel.end(), item) == gear->apparel.end() &&
         std::find(gear->stowed.begin(), gear->stowed.end(), item) == gear->stowed.end() &&
         std::find(gear->inventory.begin(), gear->inventory.end(), item) == gear->inventory.end())) {
        return false;
    }
    drop(pawn, item);
    return true;
}

void CombatSystem::strikePawn(Entity pawn, DefId damageType, float amount, float penetration, Rng& rng, const HitFrom& from) {
    const int part = pickOutsidePart(pawn, rng);
    if (part < 0) {
        health_.applyDamage(pawn, damageType, amount, -1, rng);
        return;
    }
    const PawnHitResult hit = armorPass(pawn, part, damageType, amount, penetration, rng, false, from);
    if (!hit.deflected && hit.amount > 0.0f) {
        health_.applyHit(pawn, hit.damageType, hit.amount, part);
    }
    wearApparel(pawn, hit);
}

void CombatSystem::wearApparel(Entity pawn, const PawnHitResult& result) {
    if (result.shieldBlocked && events_ != nullptr) {
        Event e;
        e.type = EventType::ShieldBlocked;
        e.thing = pawn;
        e.target = result.shield;
        e.amount = result.shieldTook;
        if (const Position* pos = things_.registry().try_get<Position>(pawn)) {
            e.cell = cellOf(*pos);
            e.x = pos->x;
            e.y = pos->y;
        }
        e.message = result.deflected ? "stopped" : "softened";
        events_->push_back(std::move(e));
    }
    tearClothes(pawn, result);
    for (const auto& [item, points] : result.wear) {
        damageApparel(pawn, item, points);
    }
}

void CombatSystem::tearClothes(Entity pawn, const PawnHitResult& result) {
    entt::registry& reg = things_.registry();
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (gear == nullptr || gear->apparel.empty() || result.part < 0 || !result.damageType.valid() ||
        result.damageType.value >= model_->clothMark.size() || model_->clothMark[result.damageType.value] == 0) {
        return;
    }
    const CombatModel::Kind* kind = model_->kind(reg.get<Thing>(pawn).def);
    if (kind == nullptr || result.part >= static_cast<int>(kind->parts.size()) || (result.shieldBlocked && result.deflected)) {
        return;
    }
    // The part itself, or the outside part round it that clothes know (a hand's arm is not under a sleeve: only its own groups).
    int part = result.part;
    while (part >= 0 && kind->parts[static_cast<size_t>(part)].inside) {
        part = kind->parts[static_cast<size_t>(part)].parent;
    }
    if (part < 0) {
        return;
    }
    const BodyPartInfo& info = kind->parts[static_cast<size_t>(part)];
    const auto is = [&info](const char* group) { return std::find(info.groups.begin(), info.groups.end(), group) != info.groups.end(); };
    const bool left = info.label.find("left") != std::string::npos;
    uint32_t mixed = entt::to_integral(pawn) * 0x9e3779b9U ^ static_cast<uint32_t>(std::lround(result.amount * 64.0f)) * 0x85ebca6bU ^ static_cast<uint32_t>(part) * 0xc2b2ae35U;
    ClothMark mark;
    mark.kind = static_cast<ClothMarkKind>(model_->clothMark[result.damageType.value] - 1);
    mark.place = is("Arms") || is("Shoulders") ? (left ? ClothPlace::LeftArm : ClothPlace::RightArm)
                 : is("Legs")                  ? (left ? ClothPlace::LeftLeg : ClothPlace::RightLeg)
                 : is("Neck")                  ? ClothPlace::Neck
                 : is("Torso")                 ? ClothPlace::Torso
                                               : ClothPlace::Head;
    const float hard = std::max(result.amount, 1.0f);
    const float size = mark.kind == ClothMarkKind::Hole ? 5.0f + 0.25f * hard : mark.kind == ClothMarkKind::Slash ? 25.0f + 2.5f * hard : 12.0f + 1.6f * hard;
    // From the outermost piece in: what a layer stops does not reach the ones under it.
    for (size_t n = gear->apparel.size(); n-- > 0;) {
        const Entity item = gear->apparel[n];
        const DefId def = reg.get<Thing>(item).def;
        if (apparelStats_->isShield(def) ||
            std::none_of(info.groups.begin(), info.groups.end(), [&](const std::string& group) { return apparelStats_->covers(def, group); })) {
            continue;
        }
        ClothMarks& on = reg.get_or_emplace<ClothMarks>(item);
        mixed = (mixed ^ (mixed >> 15)) * 0x2c1b3c6dU + static_cast<uint32_t>(on.marks.size()) * 97U;
        mark.seed = static_cast<uint16_t>((mixed ^ (mixed >> 13)) & 0xffffU);
        mark.size = static_cast<uint8_t>(std::clamp(size * (0.8f + 0.4f * static_cast<float>(mark.seed & 255U) / 255.0f), 4.0f, mark.kind == ClothMarkKind::Hole ? 16.0f : 100.0f));
        addClothMark(on, mark);
        if (result.deflected || (result.amount < 2.0f && apparelStats_->gearKind(def) == GearKind::Armour)) {
            return;
        }
    }
}

void CombatSystem::shieldTakes(Entity pawn, Entity shield, float amount, bool all, uint64_t seed) {
    if (shield == kNoEntity || !things_.registry().valid(shield)) {
        return;
    }
    PawnHitResult result;
    result.shieldBlocked = true;
    result.shield = shield;
    result.shieldTook = std::max(0.0f, amount);
    result.deflected = all;
    const float lost = result.shieldTook / model_->absorbDivisor;
    int points = static_cast<int>(lost);
    Rng rng(seed);
    if (rng.unit() < lost - static_cast<float>(points)) {
        ++points;
    }
    if (points > 0) {
        result.wear.emplace_back(shield, points);
    }
    wearApparel(pawn, result);
}

bool CombatSystem::setBlocking(Entity pawn, bool up, std::string* why, bool ai, Entity threat, bool hasDir, float dirX,
                               float dirY) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!reg.valid(pawn) || !reg.all_of<Thing>(pawn) || reg.get<Thing>(pawn).category != ThingCategory::Pawn) {
        return fail("that is not a pawn");
    }
    if (!up) {
        reg.remove<Blocking>(pawn);
        return true;
    }
    if (apparelStats_->shieldWorn(reg, pawn) == kNoEntity) {
        return fail("that pawn has no shield");
    }
    if (apparelStats_->activeShield(reg, pawn) == kNoEntity) {
        return fail("the shield is slung behind a two-handed weapon");
    }
    if (health_.incapacitated(pawn)) {
        return fail("that pawn can't raise a shield (downed or dead)");
    }
    if (reg.any_of<KnockedDown, Stunned>(pawn)) {
        return fail("that pawn is knocked down or stunned");
    }
    if (const Shooter* s = reg.try_get<Shooter>(pawn); s != nullptr && (s->phase == ShotPhase::Aiming || s->phase == ShotPhase::Firing)) {
        return fail("busy shooting");
    }
    // Elden Ring style melee: no guard in the middle of an attack or a stagger (MeleeSystem). A guard already up stays.
    if (!reg.all_of<Blocking>(pawn) && guardGate_ && !guardGate_(pawn, why)) {
        return false;
    }
    Blocking b;
    b.ai = ai;
    b.threat = threat;
    b.holdSteps = ai ? apparelStats_->shieldRules().aiHoldSteps : 0;
    const float len = std::sqrt(dirX * dirX + dirY * dirY);
    b.hasDir = hasDir && len > 1e-4f;
    if (b.hasDir) {
        b.dirX = dirX / len;
        b.dirY = dirY / len;
    }
    reg.emplace_or_replace<Blocking>(pawn, b);
    return true;
}

bool CombatSystem::shieldUp(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    return reg.valid(pawn) && reg.all_of<Blocking>(pawn);
}

// Shields that can't stay up come down: none on the arm any more (dropped, or slung behind a two-handed weapon), the
// pawn downed, knocked down or stunned. A shield up faces its threat (the AI's) or the player's way.
void CombatSystem::stepBlocking() {
    entt::registry& reg = things_.registry();
    scratch_.clear();
    for (const Entity pawn : reg.view<Blocking>()) {
        scratch_.push_back(pawn);
    }
    std::sort(scratch_.begin(), scratch_.end());
    things_.dropStill(scratch_);
    for (const Entity pawn : scratch_) {
        if (apparelStats_->activeShield(reg, pawn) == kNoEntity || !things_.spawned(pawn) || health_.incapacitated(pawn) ||
            reg.any_of<KnockedDown, Stunned>(pawn)) {
            reg.remove<Blocking>(pawn);
            continue;
        }
        const Blocking& b = reg.get<Blocking>(pawn);
        Posture* posture = reg.try_get<Posture>(pawn);
        if (posture == nullptr) {
            continue;
        }
        if (b.hasDir) {
            posture->facingX = b.dirX;
            posture->facingY = b.dirY;
        } else if (b.threat != kNoEntity && reg.valid(b.threat) && things_.spawned(b.threat)) {
            const Position& at = reg.get<Position>(pawn);
            const Position& to = reg.get<Position>(b.threat);
            const float dx = to.x - at.x;
            const float dy = to.y - at.y;
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len > 0.01f) {
                posture->facingX = dx / len;
                posture->facingY = dy / len;
            }
        }
    }
}

void CombatSystem::damageApparel(Entity pawn, Entity item, int hitPoints) {
    entt::registry& reg = things_.registry();
    HitPoints* hp = reg.valid(item) ? reg.try_get<HitPoints>(item) : nullptr;
    if (hp == nullptr || hitPoints <= 0) {
        return;
    }
    // Worn apparel wears its durability, not its hit points (docs/design/apparel-durability.md): `hitPoints` of
    // wear is that share of the maximum. At 0 durability it stays on, tattered; only fragile basic clothes then
    // take the rest off their hit points and can be destroyed.
    const float before = ApparelStats::condition(reg, item);
    const float wear = static_cast<float>(hitPoints) / static_cast<float>(std::max(1, hp->max));
    reg.emplace_or_replace<Durability>(item, Durability{std::max(0.0f, before - wear)});
    if (wear <= before || !apparelStats_->fragile(reg.get<Thing>(item).def)) {
        return;
    }
    const int excess = std::max(1, static_cast<int>(std::lround((wear - before) * static_cast<float>(hp->max))));
    hp->current = std::max(0, hp->current - excess);
    if (hp->current > 0) {
        return;
    }
    // Worn out: gone, and the pawn is no longer wearing it.
    const DefId def = reg.get<Thing>(item).def;
    if (Gear* gear = reg.try_get<Gear>(pawn)) {
        gear->apparel.erase(std::remove(gear->apparel.begin(), gear->apparel.end(), item), gear->apparel.end());
    }
    if (beforeDestroy_) {
        beforeDestroy_(item);
    }
    things_.destroy(item);
    if (events_ != nullptr) {
        Event event;
        event.type = EventType::ApparelDestroyed;
        event.thing = pawn;
        event.def = def;
        events_->push_back(std::move(event));
    }
}

void CombatSystem::dropGear(Entity pawn) {
    entt::registry& reg = things_.registry();
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (gear == nullptr) {
        return;
    }
    std::vector<Entity> items = gear->apparel;
    items.insert(items.begin(), gear->stowed.begin(), gear->stowed.end());
    items.insert(items.end(), gear->inventory.begin(), gear->inventory.end());
    if (gear->weapon != kNoEntity) {
        items.insert(items.begin(), gear->weapon);
    }
    for (const Entity item : items) {
        drop(pawn, item);
    }
    reg.remove<Gear>(pawn);
}

bool CombatSystem::biocodeAllows(Entity pawn, Entity item) const {
    const entt::registry& reg = things_.registry();
    const Biocode* lock = reg.valid(item) ? reg.try_get<Biocode>(item) : nullptr;
    return lock == nullptr || lock->owner == pawn;
}

void CombatSystem::biocodeTo(Entity pawn, Entity item) {
    entt::registry& reg = things_.registry();
    if (!reg.all_of<Biocode>(item) && things_.defs().get(reg.get<Thing>(item).def).flag("biocoded")) {
        reg.emplace<Biocode>(item, Biocode{pawn});
    }
}

bool CombatSystem::onBack(DefId item) const {
    const CombatModel::Apparel* wear = model_->wear(item);
    return wear != nullptr && wear->onBack;
}

void CombatSystem::shedFromWings(Entity pawn) {
    const Gear* gear = things_.registry().try_get<Gear>(pawn);
    if (gear == nullptr || !winged(pawn)) {
        return;
    }
    const std::vector<Entity> wearing = gear->apparel;
    for (const Entity item : wearing) {
        if (things_.registry().valid(item) && onBack(things_.registry().get<Thing>(item).def)) {
            drop(pawn, item);
        }
    }
}

bool CombatSystem::equip(Entity pawn, Entity item, std::string* why) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!health_.tracks(pawn) || reg.get<Health>(pawn).dead) {
        return fail("that pawn can't hold anything (no body, or dead)");
    }
    if (!reg.valid(item) || !reg.all_of<Thing>(item) || reg.get<Thing>(item).category != ThingCategory::Item) {
        return fail("that is not an item");
    }
    if (const EquippedBy* by = reg.try_get<EquippedBy>(item)) {
        if (by->pawn == pawn) {
            return true;
        }
        return fail("someone else has that");
    }
    if (!biocodeAllows(pawn, item)) {
        return fail("it is locked to its owner: nobody else can use it");
    }
    const DefId def = reg.get<Thing>(item).def;
    const CombatModel::Apparel* wear = model_->wear(def);
    const bool weapon = model_->gun(def) != nullptr || isMeleeWeapon(def);
    if (!weapon && wear == nullptr) {
        return fail("that is neither a weapon nor apparel");
    }
    if (weapon && needsBothHands(def) && oneArmed(pawn)) {
        return fail("one arm can't hold a two-handed weapon");
    }
    if (!weapon && wear->onBack && winged(pawn)) {
        return fail("nothing goes on a back with wings");
    }
    Gear& gear = reg.get_or_emplace<Gear>(pawn);
    if (weapon) {
        if (gear.weapon != kNoEntity) {
            drop(pawn, gear.weapon);
        }
        WeaponSlot slot = WeaponSlot::Primary;
        weaponSlot(def, slot);
        const std::vector<Entity> stowed = reg.get<Gear>(pawn).stowed;
        for (const Entity other : stowed) {
            WeaponSlot otherSlot = WeaponSlot::Primary;
            if (weaponSlot(reg.get<Thing>(other).def, otherSlot) && otherSlot == slot) {
                drop(pawn, other);  // one weapon to a slot
            }
        }
    } else {
        std::vector<Entity> replaced;
        for (const Entity worn : gear.apparel) {
            const CombatModel::Apparel* other = model_->wear(reg.get<Thing>(worn).def);
            bool clash = false;
            // Clothing and armour (docs/design/armour.md): one piece of a kind per slot, whatever its layers.
            const GearKind mine = apparelStats_ != nullptr ? apparelStats_->gearKind(def) : GearKind::None;
            const GearKind theirs = apparelStats_ != nullptr ? apparelStats_->gearKind(reg.get<Thing>(worn).def) : GearKind::None;
            const bool layered = mine == GearKind::Clothing || mine == GearKind::Armour;
            if (layered && (theirs == GearKind::Clothing || theirs == GearKind::Armour)) {
                if (mine == theirs && (apparelStats_->gearSlots(def) & apparelStats_->gearSlots(reg.get<Thing>(worn).def)) != 0) {
                    replaced.push_back(worn);
                }
                continue;
            }
            for (const std::string& layer : wear->layers) {
                for (const std::string& group : wear->groups) {
                    clash = clash || (other != nullptr &&
                                      std::find(other->layers.begin(), other->layers.end(), layer) != other->layers.end() &&
                                      std::find(other->groups.begin(), other->groups.end(), group) != other->groups.end());
                }
            }
            if (clash) {
                replaced.push_back(worn);
            }
        }
        for (const Entity worn : replaced) {
            drop(pawn, worn);
        }
    }
    things_.despawn(item);
    Gear& after = reg.get<Gear>(pawn);
    if (weapon) {
        after.weapon = item;
    } else {
        after.apparel.push_back(item);
    }
    reg.emplace<EquippedBy>(item, EquippedBy{pawn});
    biocodeTo(pawn, item);
    return true;
}

// ---- Several weapons (P1) ---------------------------------------------------------------------

bool CombatSystem::weaponSlot(DefId def, WeaponSlot& out) const {
    if (!def.valid() || def.value >= model_->slot.size() || model_->slot[def.value] == 255) {
        return false;
    }
    out = static_cast<WeaponSlot>(model_->slot[def.value]);
    return true;
}

bool CombatSystem::carryWeapon(Entity pawn, Entity item, std::string* why) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!health_.tracks(pawn) || reg.get<Health>(pawn).dead) {
        return fail("that pawn can't hold anything (no body, or dead)");
    }
    if (!reg.valid(item) || !reg.all_of<Thing>(item) || reg.get<Thing>(item).category != ThingCategory::Item) {
        return fail("that is not an item");
    }
    if (const EquippedBy* by = reg.try_get<EquippedBy>(item)) {
        return by->pawn == pawn ? true : fail("someone else has that");
    }
    if (!biocodeAllows(pawn, item)) {
        return fail("it is locked to its owner: nobody else can use it");
    }
    WeaponSlot slot = WeaponSlot::Primary;
    if (!weaponSlot(reg.get<Thing>(item).def, slot)) {
        return fail("that is not a weapon");
    }
    Gear& gear = reg.get_or_emplace<Gear>(pawn);
    // One weapon to a slot: the one carried there goes to the ground.
    const auto sameSlot = [&](Entity other) {
        WeaponSlot otherSlot = WeaponSlot::Primary;
        return weaponSlot(reg.get<Thing>(other).def, otherSlot) && otherSlot == slot;
    };
    if (gear.weapon != kNoEntity && sameSlot(gear.weapon)) {
        drop(pawn, gear.weapon);
    }
    const std::vector<Entity> stowed = reg.get<Gear>(pawn).stowed;
    for (const Entity other : stowed) {
        if (sameSlot(other)) {
            drop(pawn, other);
        }
    }
    things_.despawn(item);
    Gear& after = reg.get<Gear>(pawn);
    if (after.weapon == kNoEntity) {
        after.weapon = item;
    } else {
        after.stowed.push_back(item);
    }
    reg.emplace<EquippedBy>(item, EquippedBy{pawn});
    biocodeTo(pawn, item);
    return true;
}

Entity CombatSystem::weaponIn(Entity pawn, WeaponSlot slot) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    if (gear == nullptr) {
        return kNoEntity;
    }
    const auto in = [&](Entity item) {
        WeaponSlot found = WeaponSlot::Primary;
        return item != kNoEntity && reg.valid(item) && weaponSlot(reg.get<Thing>(item).def, found) && found == slot;
    };
    if (in(gear->weapon)) {
        return gear->weapon;
    }
    for (const Entity item : gear->stowed) {
        if (in(item)) {
            return item;
        }
    }
    return kNoEntity;
}

bool CombatSystem::handsSlot(Entity pawn, WeaponSlot& out) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    return gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon) &&
           weaponSlot(reg.get<Thing>(gear->weapon).def, out);
}

bool CombatSystem::switching(Entity pawn) const {
    return switchStepsLeft(pawn) > 0 || (things_.registry().valid(pawn) && things_.registry().all_of<HandsFree>(pawn));
}

int CombatSystem::switchStepsLeft(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const WeaponSwitch* change = reg.valid(pawn) ? reg.try_get<WeaponSwitch>(pawn) : nullptr;
    return change != nullptr ? change->stepsLeft : 0;
}

bool CombatSystem::switchTarget(Entity pawn, WeaponSlot& out) const {
    const entt::registry& reg = things_.registry();
    const WeaponSwitch* change = reg.valid(pawn) ? reg.try_get<WeaponSwitch>(pawn) : nullptr;
    return change != nullptr && change->stepsLeft > 0 && reg.valid(change->to) && weaponSlot(reg.get<Thing>(change->to).def, out);
}

void CombatSystem::needHands(Entity pawn, int putSteps) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Posture>(pawn)) {
        return;
    }
    if (HandsFree* hands = reg.try_get<HandsFree>(pawn)) {
        hands->keep = kHandsKeepSteps;
        return;
    }
    if (const Melee* m = reg.try_get<Melee>(pawn); m != nullptr && m->phase != MeleePhase::Ready) {
        return;  // the blow it is in the middle of comes first
    }
    HandsFree hands;
    if (WeaponSwitch* change = reg.try_get<WeaponSwitch>(pawn); change != nullptr && change->stepsLeft > 0) {
        hands.weapon = change->to;  // the one on its way to the hands stays where it was, and comes back after
        change->to = kNoEntity;
        change->stepsLeft = 0;
    }
    cancelAim(pawn);
    if (Shooter* s = reg.try_get<Shooter>(pawn); s != nullptr && s->phase != ShotPhase::Ready) {
        s->phase = ShotPhase::Ready;  // a burst stops, a reload is dropped: the gun keeps the rounds it has
        s->shotsLeft = 0;
        s->stepsLeft = 0;
        s->reloadFrom = 0;
    }
    hands.keep = kHandsKeepSteps;
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon)) {
        hands.weapon = gear->weapon;
        WeaponSlot slot = WeaponSlot::Primary;
        const float whole = weaponSlot(reg.get<Thing>(gear->weapon).def, slot) ? static_cast<float>(model_->switchSteps[static_cast<int>(slot)]) : 18.0f;
        hands.putFrom = std::max(1, static_cast<int>(std::lround(whole * kHandsPutShare * talentFactor(pawn, "swapTime"))));
        hands.putFrom = putSteps > 0 ? putSteps : hands.putFrom;
        hands.putLeft = hands.putFrom;
    }
    reg.emplace<HandsFree>(pawn, hands);
}

bool CombatSystem::handsFree(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const HandsFree* hands = reg.valid(pawn) ? reg.try_get<HandsFree>(pawn) : nullptr;
    const Gear* gear = hands != nullptr ? reg.try_get<Gear>(pawn) : nullptr;
    return hands != nullptr && hands->putLeft <= 0 && (gear == nullptr || gear->weapon == kNoEntity);
}

void CombatSystem::stepHands() {
    entt::registry& reg = things_.registry();
    const auto view = reg.view<HandsFree>();
    if (view.begin() == view.end()) {
        return;
    }
    std::vector<Entity> pawns(view.begin(), view.end());
    std::sort(pawns.begin(), pawns.end());
    things_.dropStill(pawns);
    for (const Entity pawn : pawns) {
        HandsFree& hands = reg.get<HandsFree>(pawn);
        Gear* gear = reg.try_get<Gear>(pawn);
        const Health* health = reg.try_get<Health>(pawn);
        if (gear == nullptr || !things_.spawned(pawn) || (health != nullptr && health->dead)) {
            reg.remove<HandsFree>(pawn);
            continue;
        }
        if (hands.keep > 0) {
            --hands.keep;
            if (gear->weapon != kNoEntity && hands.weapon != gear->weapon) {
                hands.weapon = gear->weapon;  // somebody put something else into its hands meanwhile
                hands.putLeft = hands.putFrom = std::max(1, hands.putFrom);
            }
            if (hands.putLeft > 0 && --hands.putLeft == 0 && gear->weapon != kNoEntity) {
                gear->stowed.push_back(gear->weapon);
                gear->weapon = kNoEntity;
            }
            continue;
        }
        const bool away = hands.weapon != kNoEntity && std::find(gear->stowed.begin(), gear->stowed.end(), hands.weapon) != gear->stowed.end();
        if (!away || gear->weapon != kNoEntity) {
            reg.remove<HandsFree>(pawn);  // they were empty, it never left them, or it is gone
            continue;
        }
        const HandsFree was = hands;
        reg.remove<HandsFree>(pawn);
        WeaponSlot slot = WeaponSlot::Primary;
        if (!reg.valid(was.weapon) || !weaponSlot(reg.get<Thing>(was.weapon).def, slot) || weaponIn(pawn, slot) != was.weapon) {
            gear->stowed.erase(std::find(gear->stowed.begin(), gear->stowed.end(), was.weapon));
            gear->weapon = reg.valid(was.weapon) ? was.weapon : kNoEntity;  // something with no place of its own on the belt
        } else if (!switchWeapon(pawn, slot, nullptr, kHandsDrawShare)) {
            reg.emplace<HandsFree>(pawn, was);  // on the ground or stunned: as soon as it can
        }
    }
}

bool CombatSystem::switchWeapon(Entity pawn, WeaponSlot slot, std::string* why, float share) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!things_.spawned(pawn) || !reg.all_of<Posture>(pawn)) {
        return fail("that is not a pawn on the map");
    }
    if (health_.incapacitated(pawn)) {
        return fail("that pawn can't switch weapons (downed or dead)");
    }
    if (reg.all_of<KnockedDown>(pawn)) {
        return fail("that pawn is knocked down");
    }
    if (reg.all_of<Stunned>(pawn)) {
        return fail("that pawn is stunned");
    }
    if (rollLocked(pawn)) {
        return fail("rolling");
    }
    if (reg.all_of<HandsFree>(pawn)) {
        return fail("their hands are busy");
    }
    if (switching(pawn)) {
        return fail("switching already");
    }
    const Entity item = weaponIn(pawn, slot);
    if (item == kNoEntity) {
        return fail("that pawn carries nothing in that slot");
    }
    if (reg.get<Gear>(pawn).weapon == item) {
        return fail("that weapon is in the hands already");
    }
    if (const Shooter* s = reg.try_get<Shooter>(pawn);
        s != nullptr && (s->phase == ShotPhase::Aiming || s->phase == ShotPhase::Firing)) {
        return fail("busy shooting");
    }
    if (const Melee* m = reg.try_get<Melee>(pawn); m != nullptr && m->phase != MeleePhase::Ready) {
        return fail("busy swinging");
    }
    if (Shooter* s = reg.try_get<Shooter>(pawn); s != nullptr && s->phase == ShotPhase::Reloading) {
        s->phase = ShotPhase::Ready;  // drops the reload for it: the gun keeps the rounds it has
        s->stepsLeft = 0;
        s->reloadFrom = 0;
    }
    WeaponSwitch& change = reg.get_or_emplace<WeaponSwitch>(pawn);
    change.to = item;
    change.stepsLeft = std::max(1, static_cast<int>(std::lround(static_cast<float>(model_->switchSteps[static_cast<int>(slot)]) * talentFactor(pawn, "swapTime") * share)));
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PawnAction;
        e.action = PawnAction::Switch;
        e.thing = pawn;
        e.def = reg.get<Thing>(pawn).def;
        e.target = item;
        e.cell = cellOf(reg.get<Position>(pawn));
        e.amount = static_cast<float>(change.stepsLeft);
        events_->push_back(std::move(e));
    }
    return true;
}

void CombatSystem::stepSwitches() {
    entt::registry& reg = things_.registry();
    for (const auto [pawn, change] : reg.view<WeaponSwitch>().each()) {
        if (change.stepsLeft <= 0 || things_.still(pawn)) {
            continue;
        }
        Gear* gear = reg.try_get<Gear>(pawn);
        if (gear == nullptr || std::find(gear->stowed.begin(), gear->stowed.end(), change.to) == gear->stowed.end() ||
            health_.incapacitated(pawn)) {
            change.to = kNoEntity;  // the weapon is gone, or the pawn can't go on
            change.stepsLeft = 0;
            continue;
        }
        if (--change.stepsLeft > 0) {
            continue;
        }
        const Entity to = change.to;
        gear->stowed.erase(std::find(gear->stowed.begin(), gear->stowed.end(), to));
        if (gear->weapon != kNoEntity) {
            gear->stowed.push_back(gear->weapon);
        }
        gear->weapon = to;
        change.to = kNoEntity;
        if (events_ != nullptr) {
            Event e;
            e.type = EventType::WeaponSwitched;
            e.thing = pawn;
            e.def = reg.get<Thing>(to).def;
            e.target = to;
            events_->push_back(std::move(e));
        }
    }
}

void CombatSystem::hashThing(Entity e, StateHasher& h) const {
    const entt::registry& reg = things_.registry();
    motion_->hashThing(e, h);
    const bool has[] = {reg.all_of<Posture>(e), reg.all_of<Gear>(e), reg.all_of<EquippedBy>(e), reg.all_of<Shooter>(e),
                        reg.all_of<Projectile>(e), reg.all_of<Magazine>(e), reg.all_of<RecoilKick>(e),
                        reg.all_of<DodgeRoll>(e), reg.all_of<KnockedDown>(e), reg.all_of<WeaponSwitch>(e),
                        reg.all_of<Staggered>(e)};
    uint64_t mask = 0;
    for (size_t bit = 0; bit < sizeof has / sizeof has[0]; ++bit) {
        mask |= has[bit] ? (uint64_t{1} << bit) : 0;
    }
    h.add(mask);
    if (const Posture* p = reg.try_get<Posture>(e)) {
        h.add(static_cast<int>(p->stance));
        h.add(p->facingX);
        h.add(p->facingY);
    }
    if (const Gear* g = reg.try_get<Gear>(e)) {
        h.add(entt::to_integral(g->weapon));
        h.add(static_cast<uint64_t>(g->apparel.size()));
        for (const Entity a : g->apparel) {
            h.add(entt::to_integral(a));
        }
        h.add(static_cast<uint64_t>(g->stowed.size()));
        for (const Entity a : g->stowed) {
            h.add(entt::to_integral(a));
        }
        h.add(entt::to_integral(g->offhand));
    }
    if (const Staggered* st = reg.try_get<Staggered>(e)) {
        h.add(st->stepsLeft);
    }
    if (const GettingClear* clear = reg.try_get<GettingClear>(e)) {
        h.add(uint64_t{0xC1EA2});
        h.add(clear->stepsLeft);
    }
    if (const HandsFree* hands = reg.try_get<HandsFree>(e)) {
        h.add(uint64_t{0xF4EE});
        h.add(entt::to_integral(hands->weapon));
        h.add(hands->putLeft);
        h.add(hands->keep);
    }
    if (const BlastPunted* punted = reg.try_get<BlastPunted>(e)) {
        h.add(uint64_t{0xB1A57});
        h.add(punted->stepsLeft);
    }
    if (const Poise* poise = reg.try_get<Poise>(e)) {
        h.add(uint64_t{0x9015E});
        h.add(poise->immuneLeft);
        h.add(poise->staggerWait);
    }
    if (const WeaponSwitch* change = reg.try_get<WeaponSwitch>(e)) {
        h.add(entt::to_integral(change->to));
        h.add(change->stepsLeft);
    }
    if (const Biocode* lock = reg.try_get<Biocode>(e)) {  // only when there is one, so older replays keep their hashes
        h.add(reg.valid(lock->owner) ? entt::to_integral(lock->owner) : entt::to_integral(kNoEntity));
    }
    if (const EquippedBy* by = reg.try_get<EquippedBy>(e)) {
        h.add(entt::to_integral(by->pawn));
    }
    if (const Shooter* s = reg.try_get<Shooter>(e)) {
        h.add(static_cast<int>(s->phase));
        h.add(s->stepsLeft);
        h.add(s->shotsLeft);
        h.add(entt::to_integral(s->target));
        h.add(s->aimX);
        h.add(s->aimY);
        h.add(s->aimZ);
        h.add(s->player);
        h.add(s->recoil);
        h.add(s->stored);
        h.add(s->refill);
        h.add(s->refillFrom);
        h.add(entt::to_integral(s->storeGun));
        h.add(entt::to_integral(s->drawn.pawn));
        h.add(s->drawn.part);
        h.add(s->drawn.dx);
        h.add(s->drawn.dy);
        h.add(s->drawn.up);
        h.add(static_cast<int>(s->throwStage));
    }
    if (const Projectile* p = reg.try_get<Projectile>(e)) {
        h.add(p->def.value);
        h.add(p->weapon.value);
        h.add(entt::to_integral(p->launcher));
        for (const float f : {p->x, p->y, p->z, p->vx, p->vy, p->vz}) {
            h.add(f);
        }
        h.add(p->level);
        h.add(p->age);
        h.add(p->startCell.x);
        h.add(p->startCell.y);
        h.add(p->startCell.level);
        h.add(p->seed);
        h.add(entt::to_integral(p->drawn.pawn));
        h.add(p->drawn.part);
        h.add(p->drawn.dx);
        h.add(p->drawn.dy);
        h.add(p->drawn.up);
    }
    if (const Magazine* m = reg.try_get<Magazine>(e)) {
        h.add(m->rounds);
    }
    if (const WeaponAmmo* a = reg.try_get<WeaponAmmo>(e)) {
        h.add(uint64_t{0x616d6d6f});
        h.add(a->left);
    }
    if (const KnockedDown* k = reg.try_get<KnockedDown>(e)) {
        h.add(k->stepsLeft);
        h.add(static_cast<int>(k->before));
        h.add(k->gettingUp ? 1 : 0);
        h.add(k->side);
    }
    if (const RecoilKick* k = reg.try_get<RecoilKick>(e)) {
        h.add(k->up);
        h.add(k->side);
        h.add(k->shots);
        h.add(k->sinceShot);
    }
    if (const DodgeRoll* r = reg.try_get<DodgeRoll>(e)) {
        h.add(static_cast<int>(r->phase));
        h.add(r->stepsLeft);
        h.add(r->rolled);
        h.add(r->dirX);
        h.add(r->dirY);
        h.add(r->cooldown);
        h.add(r->proof);
    }
}

void CombatSystem::kickOf(Entity pawn, float& up, float& side) const {
    const entt::registry& reg = things_.registry();
    const RecoilKick* kick = reg.valid(pawn) ? reg.try_get<RecoilKick>(pawn) : nullptr;
    up = kick != nullptr ? kick->up : 0.0f;
    side = kick != nullptr ? kick->side : 0.0f;
}

void CombatSystem::stepKicks() {
    entt::registry& reg = things_.registry();
    for (const auto [pawn, kick] : reg.view<RecoilKick>().each()) {
        if (things_.still(pawn)) {
            continue;
        }
        ++kick.sinceShot;
        if (kick.sinceShot >= model_->kickReset) {
            kick.shots = 0;
        }
        // Held for a moment after a shot, then it drops straight back toward the aim.
        if (kick.sinceShot > model_->kickHold && (kick.up != 0.0f || kick.side != 0.0f)) {
            const float length = std::sqrt(kick.up * kick.up + kick.side * kick.side);
            float recovery = model_->kickRecovery;
            if (const Gear* kickGear = reg.try_get<Gear>(pawn); kickGear != nullptr && kickGear->weapon != kNoEntity && reg.valid(kickGear->weapon)) {
                if (const CombatModel::Gun* kickGun = model_->gun(reg.get<Thing>(kickGear->weapon).def); kickGun != nullptr) {
                    recovery *= kickGun->kickRecoveryFactor;
                }
            }
            if (length <= recovery) {
                kick.up = 0.0f;
                kick.side = 0.0f;
            } else {
                const float scale = 1.0f - recovery / length;
                kick.up *= scale;
                kick.side *= scale;
            }
        }
    }
}

RollPhase CombatSystem::rollPhase(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const DodgeRoll* roll = reg.valid(pawn) ? reg.try_get<DodgeRoll>(pawn) : nullptr;
    return roll != nullptr ? roll->phase : RollPhase::Idle;
}

int CombatSystem::rollStepsLeft(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const DodgeRoll* roll = reg.valid(pawn) ? reg.try_get<DodgeRoll>(pawn) : nullptr;
    return roll != nullptr && roll->phase != RollPhase::Idle ? roll->stepsLeft : 0;
}

bool CombatSystem::hitProof(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const DodgeRoll* roll = reg.valid(pawn) ? reg.try_get<DodgeRoll>(pawn) : nullptr;
    return roll != nullptr && roll->proof;
}

bool CombatSystem::rollDirection(Entity pawn, float& x, float& y) const {
    const entt::registry& reg = things_.registry();
    const DodgeRoll* roll = reg.valid(pawn) ? reg.try_get<DodgeRoll>(pawn) : nullptr;
    if (roll == nullptr || roll->phase == RollPhase::Idle) {
        return false;
    }
    x = roll->dirX;
    y = roll->dirY;
    return true;
}

float CombatSystem::rollProgress(Entity pawn, float* turnFrom) const {
    const entt::registry& reg = things_.registry();
    const DodgeRoll* roll = reg.valid(pawn) ? reg.try_get<DodgeRoll>(pawn) : nullptr;
    const int total = rollTotalSteps();
    if (turnFrom != nullptr) {
        *turnFrom = total > 0 ? (static_cast<float>(model_->rollStartUp) + 0.25f * static_cast<float>(model_->rollActive)) / static_cast<float>(total) : 0.0f;
    }
    if (roll == nullptr || roll->phase == RollPhase::Idle || total <= 0) {
        return 0.0f;
    }
    int done = 0;
    switch (roll->phase) {
        case RollPhase::StartUp: done = model_->rollStartUp - roll->stepsLeft; break;
        case RollPhase::Rolling: done = model_->rollStartUp + model_->rollActive - roll->stepsLeft; break;
        case RollPhase::Recovery: done = model_->rollStartUp + model_->rollActive + model_->rollRecovery - roll->stepsLeft; break;
        case RollPhase::Idle: break;
    }
    return std::clamp(static_cast<float>(done) / static_cast<float>(total), 0.0f, 1.0f);
}

int CombatSystem::rollTotalSteps() const { return model_->rollStartUp + model_->rollActive + model_->rollRecovery; }

bool CombatSystem::dodgeRoll(Entity pawn, float dx, float dy, std::string* why, bool ai) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!things_.spawned(pawn) || !reg.all_of<Posture, Position, Mover>(pawn) || (!ai && !reg.all_of<PlayerControl>(pawn))) {
        return fail("that pawn isn't under direct control");
    }
    if (health_.incapacitated(pawn)) {
        return fail("that pawn can't roll (downed or dead)");
    }
    if (reg.all_of<FeetHeld>(pawn)) {
        return fail("their feet are frozen to the ground");
    }
    Posture& posture = reg.get<Posture>(pawn);
    if (posture.stance == Stance::Prone) {
        return fail("get up before rolling");
    }
    DodgeRoll& roll = reg.get_or_emplace<DodgeRoll>(pawn);
    if (roll.phase != RollPhase::Idle) {
        return fail("already rolling");
    }
    if (roll.cooldown > 0) {
        return fail("not ready to roll again yet");
    }
    float length = std::isfinite(dx) && std::isfinite(dy) ? std::sqrt(dx * dx + dy * dy) : 0.0f;
    if (length < 1e-4f) {
        dx = -posture.facingX;  // no direction: a backstep
        dy = -posture.facingY;
        length = std::sqrt(dx * dx + dy * dy);
    }
    // Elden Ring style melee: stamina, and not in the middle of an attack (MeleeSystem; it takes the roll's stamina).
    if (rollGate_ && !rollGate_(pawn, why)) {
        return false;
    }
    roll.dirX = length > 1e-6f ? dx / length : 1.0f;
    roll.dirY = length > 1e-6f ? dy / length : 0.0f;
    roll.phase = model_->rollStartUp > 0 ? RollPhase::StartUp : RollPhase::Rolling;
    roll.stepsLeft = model_->rollStartUp > 0 ? model_->rollStartUp : model_->rollActive;
    roll.rolled = 0;
    roll.proof = false;
    // Locked on, the body faces the target the whole way (sneed 2026-12-04, Elden Ring): the clip is the one for the way the
    // roll goes from that facing (a roll forward, a dodge back, left or right), its frame turned so its path runs exactly
    // the roll's way, the body never turned round to it and never swung back after it (MeleeSystem::steerRoll keeps the
    // facing on the target as it goes). Otherwise the body turns and rolls its way.
    float faceX = roll.dirX;
    float faceY = roll.dirY;
    float frameX = roll.dirX;
    float frameY = roll.dirY;
    DefId rollClip = motion_->clipId(motion_->rules().rollClip);
    float lockX = 0.0f;
    float lockY = 0.0f;
    if (rollFacing_ && rollFacing_(pawn, lockX, lockY)) {
        const float lockLen = std::sqrt(lockX * lockX + lockY * lockY);
        if (lockLen > 1e-4f) {
            faceX = lockX / lockLen;
            faceY = lockY / lockLen;
            const float along = roll.dirX * faceX + roll.dirY * faceY;
            const float right = roll.dirY * faceX - roll.dirX * faceY;  // right of (x, y) is (-y, x)
            const int side = std::fabs(along) >= std::fabs(right) ? (along < 0.0f ? 0 : 1) : (right < 0.0f ? 2 : 3);
            const DefId sideClip = motion_->clipId(motion_->rules().lockedRollClip[side]);
            if (sideClip.valid()) {
                rollClip = sideClip;
                // The clip's own way in its frame: back (-1, 0), forward (1, 0), left (0, -1), right (0, 1) as (along, right).
                switch (side) {
                    case 0: frameX = -roll.dirX; frameY = -roll.dirY; break;
                    case 1: break;
                    case 2: frameX = -roll.dirY; frameY = roll.dirX; break;
                    default: frameX = roll.dirY; frameY = -roll.dirX; break;
                }
            }
        }
    }
    posture.facingX = faceX;
    posture.facingY = faceY;
    // The body really goes (docs/design/body-motion.md): the roll clip's own path when there is one, stretched over
    // the roll's start-up, roll and recovery; else a plain push over the rolling steps.
    const int total = model_->rollStartUp + model_->rollActive + model_->rollRecovery;
    if (!rollClip.valid() || !motion_->play(pawn, rollClip, frameX, frameY, total, false)) {
        motion_->push(pawn, roll.dirX, roll.dirY, model_->rollDistance * motion_->sizeScale(pawn), total, model_->rollStartUp,
                      model_->rollStartUp + model_->rollActive);
    }
    // The roll ends a shot being aimed or fired; a reload goes on.
    if (Shooter* s = reg.try_get<Shooter>(pawn); s != nullptr && (s->phase == ShotPhase::Aiming || s->phase == ShotPhase::Firing)) {
        s->phase = ShotPhase::Ready;
        s->shotsLeft = 0;
        s->stepsLeft = 0;
    }
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PawnAction;
        e.action = PawnAction::Roll;
        e.thing = pawn;
        e.def = reg.get<Thing>(pawn).def;
        e.cell = cellOf(reg.get<Position>(pawn));
        e.x = roll.dirX;
        e.y = roll.dirY;
        e.amount = static_cast<float>(model_->rollStartUp + model_->rollActive + model_->rollRecovery);
        events_->push_back(std::move(e));
    }
    return true;
}

// Runs every roll one step: the phase it is in acts, then counts down into the next.
void CombatSystem::stepRolls() {
    entt::registry& reg = things_.registry();
    scratch_.clear();
    for (const Entity pawn : reg.view<DodgeRoll>()) {
        scratch_.push_back(pawn);
    }
    std::sort(scratch_.begin(), scratch_.end());
    things_.dropStill(scratch_);
    for (const Entity pawn : scratch_) {
        DodgeRoll& roll = reg.get<DodgeRoll>(pawn);
        roll.proof = false;
        if (roll.phase == RollPhase::Idle) {
            roll.cooldown = std::max(0, roll.cooldown - 1);
            continue;
        }
        if (health_.incapacitated(pawn) || !things_.spawned(pawn)) {
            roll.phase = RollPhase::Idle;  // knocked down mid-roll: it ends where the pawn lies
            roll.stepsLeft = 0;
            roll.cooldown = model_->rollCooldown;
            continue;
        }
        switch (roll.phase) {
            case RollPhase::StartUp:
                if (--roll.stepsLeft <= 0) {
                    roll.phase = RollPhase::Rolling;
                    roll.stepsLeft = model_->rollActive;
                    roll.rolled = 0;
                }
                break;
            case RollPhase::Rolling: {
                roll.proof = roll.rolled < model_->rollHitProof;
                ++roll.rolled;
                // The body moves by its BodyMotion (started with the roll), against walls and bodies.
                if (--roll.stepsLeft <= 0) {
                    roll.phase = RollPhase::Recovery;
                    roll.stepsLeft = model_->rollRecovery;
                }
                break;
            }
            case RollPhase::Recovery:
                if (--roll.stepsLeft <= 0) {
                    roll.phase = RollPhase::Idle;
                    roll.cooldown = model_->rollCooldown;
                }
                break;
            case RollPhase::Idle:
                break;
        }
        if (roll.phase == RollPhase::Recovery && roll.stepsLeft <= 0) {  // no recovery configured
            roll.phase = RollPhase::Idle;
            roll.cooldown = model_->rollCooldown;
        }
    }
}

}  // namespace colony
