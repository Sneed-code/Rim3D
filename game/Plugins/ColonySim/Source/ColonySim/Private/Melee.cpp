#include "ColonySim/Melee.h"
#include "ColonySim/Plants.h"

#include "ColonySim/Animals.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Hash.h"
#include "ColonySim/Health.h"
#include "ColonySim/Hold.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Patch.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>

namespace colony {

namespace {

// A dead body (a corpse the player's swing went down at).
bool meleeDeadBody(const entt::registry& reg, Entity e) {
    const Health* h = e != kNoEntity && reg.valid(e) ? reg.try_get<Health>(e) : nullptr;
    return h != nullptr && h->dead;
}

// The player's own swing at someone standing: the clip is drawn on the upper body and the feet stay the player's
// (BodyMotion::freeFeet). A blow at someone on the ground keeps the whole body's clip.
bool meleeFreeFeet(const Melee& m) {
    return m.player && !m.low && m.kind == SoulsAttack::None;  // an Elden Ring style attack is the whole body's
}

// Names are prefixed because Unreal's unity builds merge .cpp files together.

float meleeLerp(float a, float b, float t) { return a + (b - a) * t; }

// A MeleeRules value given at Melee skill 0 and 20, at this skill.
float meleeBySkill(const float (&v)[2], int skill) {
    return meleeLerp(v[0], v[1], static_cast<float>(std::clamp(skill, 0, kSkillLevelLimit)) / 20.0f);  // goes on past 20
}

void meleeReadRules(const DefDatabase& defs, MeleeRules& r) {
    const Def* def = defs.find("Rules", "MeleeRules");
    if (def == nullptr) {
        return;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, out)); };
    const auto whole = [&](const char* key, int& out) { out = static_cast<int>(def->integer(key, out)); };
    const auto bySkill = [&](const char* key, float (&out)[2]) {
        for (size_t i = 0; i < 2; ++i) {
            out[i] = static_cast<float>(def->numberAt(key, i, out[i]));
        }
    };
    whole("defaultMeleeSkill", r.defaultSkill);
    bySkill("skillSpeedBySkill", r.skillSpeed);
    bySkill("skillDamageBySkill", r.skillDamage);
    bySkill("aimWobbleBySkill", r.aimWobble);
    if (def->has("reactionTraitSteps")) {
        r.reactionTraitSteps.clear();
        for (size_t i = 0; i < def->count("reactionTraitSteps"); ++i) {
            const std::string point = "reactionTraitSteps." + std::to_string(i);
            r.reactionTraitSteps.emplace_back(def->textAt(point.c_str(), 0), static_cast<float>(def->numberAt(point.c_str(), 1)));
        }
    }
    whole("guardBlocks", r.guardBlocks);
    whole("guardWindowSteps", r.guardWindowSteps);
    whole("guardBreakSteps", r.guardBreakSteps);
    whole("dodgeRecoverySteps", r.dodgeRecoverySteps);
    whole("recoveryNoDefendSteps", r.recoveryNoDefendSteps);
    whole("guardWaitSteps", r.guardWaitSteps);
    num("guardFacingCos", r.guardFacingCos);
    num("rollClearance", r.rollClearance);
    whole("aiRollEverySteps", r.aiRollEverySteps);
    num("armorPenetrationPerDamage", r.penetrationPerDamage);
    if (def->has("chargeTraits")) {
        r.chargeTraits.clear();
        for (size_t i = 0; i < def->count("chargeTraits"); ++i) {
            r.chargeTraits.push_back(def->textAt("chargeTraits", i));
        }
    }
    num("bodyReach", r.bodyReach);
    num("animalReachBase", r.animalReachBase);
    num("animalReachPerRoot", r.animalReachPerRoot);
    num("defaultWeaponReach", r.defaultWeaponReach);
    num("shoulderBelowEye", r.shoulderBelowEye);
    num("strikeDepth", r.strikeDepth);
    num("reachSlack", r.reachSlack);
    num("reachUp", r.reachUp);
    num("closeIn", r.closeIn);
    num("standGround", r.standGround);
    num("windupShare", r.windupShare);
    whole("minWindup", r.minWindup);
    num("attackTimeFactor", r.attackTimeFactor);
    num("unarmedTimeFactor", r.unarmedTimeFactor);
    num("unarmedPowerFactor", r.unarmedPowerFactor);
    whole("unarmedMinWindup", r.unarmedMinWindup);
    num("unarmedWindupShare", r.unarmedWindupShare);
    whole("unarmedGapSteps", r.unarmedGapSteps);
    whole("playerFistChainSteps", r.playerFistChainSteps);
    num("lowTimeFactor", r.lowTimeFactor);
    r.playerStepIn = def->flag("playerStepIn", r.playerStepIn);
    r.stepInFreesFeet = def->flag("stepInFreesFeet", r.stepInFreesFeet);
    num("stepInMaxSpeed", r.stepInMaxSpeed);
    whole("commitSteps", r.commitSteps);
    bySkill("reactionStepsBySkill", r.reactionSteps);
    num("reactionJitter", r.reactionJitter);
    whole("blockSteps", r.blockSteps);
    whole("blockRecoverySteps", r.blockRecoverySteps);
    whole("playerBlockSteps", r.playerBlockSteps);
    whole("playerBlockHoldSteps", r.playerBlockHoldSteps);
    r.weaponGuard = def->flag("weaponGuard", r.weaponGuard);
    for (size_t i = 0; i < def->count("guardWeapons"); ++i) {
        r.guardWeapons.push_back(def->textAt("guardWeapons", i));
    }
    whole("dodgeHoldSteps", r.dodgeHoldSteps);
    num("strongPowerShare", r.strongPowerShare);
    num("arcHalfDegrees", r.arcHalfDegrees);
    whole("arcRaysPerSide", r.arcRaysPerSide);
    if (def->has("arcDamageTypes")) {
        r.arcDamageTypes.clear();
        for (size_t i = 0; i < def->count("arcDamageTypes"); ++i) {
            r.arcDamageTypes.push_back(def->textAt("arcDamageTypes", i));
        }
    }
    num("reachHeightFollow", r.reachHeightFollow);
    num("maxAttackClipSeconds", r.maxAttackClipSeconds);
    num("maxAttackHitSeconds", r.maxAttackHitSeconds);
    num("maxAttackTravel", r.maxAttackTravel);
    num("focusRange", r.focusRange);
    num("focusBreakRange", r.focusBreakRange);
    num("focusFrontCos", r.focusFrontCos);
    num("focusBehindFactor", r.focusBehindFactor);
    num("aiFocusRange", r.aiFocusRange);
    num("lockBigBodySize", r.lockBigBodySize);
    whole("lockSightLostSteps", r.lockSightLostSteps);
    num("orbitRadialShare", r.orbitRadialShare);
    whole("focusRoundSteps", r.focusRoundSteps);
    num("flickMaxDegrees", r.flickMaxDegrees);
    num("assistCos", r.assistCos);
    num("aimTurnDegrees", r.aimTurnDegrees);
    num("aimAssistCos", r.aimAssistCos);
    num("playerReachSlack", r.playerReachSlack);
    num("corpseReachExtra", r.corpseReachExtra);
    num("strikeTrackDegrees", r.strikeTrackDegrees);
    bySkill("defendChanceBySkill", r.defendChance);
    num("parryShare", r.parryShare);
    num("backstepShare", r.backstepShare);
    num("backstepMetres", r.backstepMetres);
    whole("backstepSteps", r.backstepSteps);
    r.backstepSteps = std::max(1, r.backstepSteps);
    whole("footworkEverySteps", r.footworkEverySteps);
    bySkill("footworkChanceBySkill", r.footworkChance);
    num("footworkTraitBonus", r.footworkTraitBonus);
    if (def->has("footworkTraits")) {
        r.footworkTraits.clear();
        for (size_t i = 0; i < def->count("footworkTraits"); ++i) {
            r.footworkTraits.push_back(def->textAt("footworkTraits", i));
        }
    }
    num("recklessFootwork", r.recklessFootwork);
    num("circleMetres", r.circleMetres);
    whole("circleSteps", r.circleSteps);
    num("circleFlip", r.circleFlip);
    num("backShare", r.backShare);
    num("circleShare", r.circleShare);
    num("backMetres", r.backMetres);
    whole("backSteps", r.backSteps);
    num("crowdedShare", r.crowdedShare);
    num("chaseSeconds", r.chaseSeconds);
    num("lineOfFireRange", r.lineOfFireRange);
    num("lineOfFireClearance", r.lineOfFireClearance);
    whole("dodgeWindowSteps", r.dodgeWindowSteps);
    r.dodgeWindowSteps = std::max(1, r.dodgeWindowSteps);
    if (def->has("aiTiers")) {
        r.aiTiers.clear();
        for (size_t i = 0; i < def->count("aiTiers"); ++i) {
            const std::string b = "aiTiers." + std::to_string(i) + ".";
            const auto key = [&b](const char* k) { return b + k; };
            MeleeAiTier t;
            t.from = static_cast<int>(def->integer(key("from").c_str(), t.from));
            t.label = def->text(key("label").c_str(), t.label);
            t.defend = static_cast<float>(def->number(key("defend").c_str(), t.defend));
            t.parry = def->flag(key("parry").c_str(), t.parry);
            const std::string roll = def->text(key("roll").c_str(), "any");
            t.roll = roll == "none" ? MeleeAiRoll::None : roll == "back" ? MeleeAiRoll::Back : roll == "side" ? MeleeAiRoll::Side : MeleeAiRoll::Any;
            t.steps = def->flag(key("steps").c_str(), t.steps);
            t.dodgesPer30s = std::max(0, static_cast<int>(def->integer(key("dodgesPer30s").c_str(), t.dodgesPer30s)));
            t.rollEverySteps = std::max(1, static_cast<int>(def->integer(key("rollEverySteps").c_str(), r.aiRollEverySteps)));
            t.footwork = std::max(0.0f, static_cast<float>(def->number(key("footwork").c_str(), t.footwork)));
            t.dodgeShots = def->flag(key("dodgeShots").c_str(), t.dodgeShots);
            t.jukeAim = std::clamp(static_cast<float>(def->number(key("jukeAim").c_str(), t.jukeAim)), 0.0f, 1.0f);
            t.selfPreservation = def->flag(key("selfPreservation").c_str(), t.selfPreservation);
            t.reactionFactor = std::max(0.1f, static_cast<float>(def->number(key("reactionFactor").c_str(), t.reactionFactor)));
            r.aiTiers.push_back(std::move(t));
        }
        std::sort(r.aiTiers.begin(), r.aiTiers.end(), [](const MeleeAiTier& a, const MeleeAiTier& b) { return a.from < b.from; });
    }
    r.footworkEverySteps = std::max(1, r.footworkEverySteps);
    r.circleSteps = std::max(1, r.circleSteps);
    r.backSteps = std::max(1, r.backSteps);
    r.unarmedStyle = def->text("unarmedStyle", r.unarmedStyle);
    for (const std::string& style : def->keys("styleAttacks")) {
        std::vector<std::string> clips;
        const std::string path = "styleAttacks." + style;
        for (size_t i = 0; i < def->count(path.c_str()); ++i) {
            clips.push_back(def->textAt(path.c_str(), i));
        }
        r.styleAttacks.emplace_back(style, std::move(clips));
    }
    for (const std::string& key : def->keys("lowAttacks")) {
        std::vector<std::string> clips;
        const std::string path = "lowAttacks." + key;
        for (size_t i = 0; i < def->count(path.c_str()); ++i) {
            clips.push_back(def->textAt(path.c_str(), i));
        }
        r.lowAttacks.emplace_back(key, std::move(clips));
    }
    for (const std::string& weapon : def->keys("weaponStyle")) {
        r.weaponStyle.emplace_back(weapon, def->text(("weaponStyle." + weapon).c_str()));
    }
    for (const std::string& key : def->keys("finishers")) {
        const std::string base = "finishers." + key + ".";
        MeleeFinisher f;
        f.key = key;
        f.move = def->text((base + "move").c_str(), f.move);
        f.clip = def->text((base + "clip").c_str(), f.clip);
        f.clipSlack = std::max(0.0f, static_cast<float>(def->number((base + "clipSlack").c_str(), f.clipSlack)));
        f.clipHitSeconds = std::max(0.0f, static_cast<float>(def->number((base + "clipHitSeconds").c_str(), f.clipHitSeconds)));
        f.seconds = std::max(0.2f, static_cast<float>(def->number((base + "seconds").c_str(), f.seconds)));
        f.hitSeconds = std::clamp(static_cast<float>(def->number((base + "hitSeconds").c_str(), f.hitSeconds)), 0.1f, f.seconds - 0.05f);
        f.standOff = std::max(0.2f, static_cast<float>(def->number((base + "standOff").c_str(), f.standOff)));
        f.kneel = def->flag((base + "kneel").c_str(), f.kneel);
        f.bend = static_cast<float>(def->number((base + "bend").c_str(), f.bend));
        f.lethal = def->text((base + "lethal").c_str(), f.lethal);
        f.impale = def->flag((base + "impale").c_str(), f.impale);
        f.drawWeapon = def->flag((base + "drawWeapon").c_str(), f.drawWeapon);
        f.damage = std::max(0.0f, static_cast<float>(def->number((base + "damage").c_str(), f.damage)));
        f.blowLeft = static_cast<float>(def->number((base + "blowLeft").c_str(), f.blowLeft));
        f.chestAhead = std::max(0.0f, static_cast<float>(def->number((base + "chestAhead").c_str(), f.chestAhead)));
        f.aim = def->text((base + "aim").c_str(), f.aim);
        f.sever = def->flag((base + "sever").c_str(), f.sever);
        r.finishers.push_back(std::move(f));
    }
    num("finisherStepMetres", r.finisherStepMetres);
    r.downBeside = def->flag("downBeside", r.downBeside);
    num("downStepMax", r.downStepMax);
    num("downStepMetresPerStep", r.downStepMetresPerStep);
    r.downStepMinSteps = std::max(1, static_cast<int>(def->integer("downStepMinSteps", r.downStepMinSteps)));
    num("downStepShare", r.downStepShare);
    r.downStepLegs = def->flag("downStepLegs", r.downStepLegs);
    num("lowStandOff", r.lowStandOff);
    r.arcRaysPerSide = std::clamp(r.arcRaysPerSide, 0, 8);
    r.minWindup = std::max(1, r.minWindup);
    r.unarmedMinWindup = std::max(1, r.unarmedMinWindup);
    r.attackTimeFactor = std::max(0.05f, r.attackTimeFactor);
    r.unarmedTimeFactor = std::max(0.05f, r.unarmedTimeFactor);
    r.unarmedPowerFactor = std::max(0.0f, r.unarmedPowerFactor);
    if (r.unarmedWindupShare < 0.0f) {
        r.unarmedWindupShare = r.windupShare;
    }
    r.unarmedWindupShare = std::clamp(r.unarmedWindupShare, 0.0f, 1.0f);
    r.unarmedGapSteps = std::max(0, r.unarmedGapSteps);
    r.playerFistChainSteps = std::max(0, r.playerFistChainSteps);
    r.lowTimeFactor = std::max(0.05f, r.lowTimeFactor);
    r.commitSteps = std::max(0, r.commitSteps);
    r.aimTurnDegrees = std::max(30.0f, r.aimTurnDegrees);
    r.guardBlocks = std::max(1, r.guardBlocks);
    for (float& f : r.skillSpeed) {
        f = std::max(0.05f, f);
    }
}

// Steps of a tool's swing spent winding up; the rest of its cooldown is recovery.
int meleeWindup(int cooldown, int minWindup, float windupShare) {
    return std::clamp(static_cast<int>(std::lround(static_cast<float>(cooldown) * windupShare)), minWindup,
                      std::max(minWindup, cooldown - 1));
}

constexpr float kMotionStepSecondsMelee = 1.0f / 30.0f;  // a step's real seconds: Mover speeds are metres per step

// Tells the health system for the length of one blow that it must not kill (a bout in the arena).
class MeleePulledBlow {
public:
    MeleePulledBlow(HealthSystem& health, bool on) : health_(health), on_(on) {
        if (on_) {
            health_.pullBlows(true);
        }
    }
    ~MeleePulledBlow() {
        if (on_) {
            health_.pullBlows(false);
        }
    }
    MeleePulledBlow(const MeleePulledBlow&) = delete;
    MeleePulledBlow& operator=(const MeleePulledBlow&) = delete;

private:
    HealthSystem& health_;
    bool on_;
};

bool meleeAble(const entt::registry& reg, Entity pawn) {
    const Health* h = reg.try_get<Health>(pawn);
    // A stunned (X2) or knocked-down (poise, part C) pawn can't swing, block or dodge.
    return (h == nullptr || !h->incapacitated()) && !reg.any_of<Stunned, Patching, KnockedDown>(pawn);
}

}  // namespace

MeleeSystem::MeleeSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, const DefDatabase& defs,
                         const GameTime& time, uint64_t seed)
    : things_(things), map_(map), combat_(combat), health_(health), defs_(defs), time_(time), seed_(seed) {
    meleeReadRules(defs_, rules_);
    soulsReadRules(defs_, souls_);
    readParryRules(defs_, parry_);
    readHitStopRules(defs_, hitStop_);
    arcTypes_.assign(defs_.size(), 0);
    for (const std::string& name : rules_.arcDamageTypes) {
        const DefId id = defs_.idOf("DamageTypes", name);
        if (id.valid() && id.value < arcTypes_.size()) {
            arcTypes_[id.value] = 1;
        }
    }
    const Def* rulesDef = defs_.find("Rules", "MeleeRules");
    dualSet_ = -1;
    dualLunge_ = -1;
    for (size_t i = 0; i < souls_.movesets.size(); ++i) {
        const SoulsMoveset& ms = souls_.movesets[i];
        if (std::find(ms.styles.begin(), ms.styles.end(), "DualWield") != ms.styles.end()) {
            (ms.lungeOnly ? dualLunge_ : dualSet_) = static_cast<int>(i);
        }
    }
    tools_.resize(defs_.size());
    for (const DefId id : defs_.idsOfKind("Things")) {
        const Def& def = defs_.get(id);
        const size_t n = def.count("tools");
        const bool weapon = combat_.isMeleeWeapon(id);
        if (n == 0 || (!weapon && !def.has("race"))) {
            continue;
        }
        ToolSet& set = tools_[id.value];
        const float cooldownFactor = static_cast<float>(def.number("stats.meleeCooldownMultiplier", 1.0));
        for (size_t i = 0; i < n; ++i) {
            const std::string base = "tools." + std::to_string(i);
            Tool t;
            t.label = def.text((base + ".label").c_str());
            t.damageType = defs_.idOf("DamageTypes", def.textAt((base + ".capacities").c_str(), 0));
            t.power = static_cast<float>(def.number((base + ".power").c_str(), 0.0));
            // sneed 2026-11-23: swings paced by attackTimeFactor; a person's own fists and head by unarmedTimeFactor
            // alone (quick, weak jabs with a short pause after each).
            const bool unarmedPerson = !weapon && def.text("race.intelligence") == "Humanlike";
            const float timeFactor = unarmedPerson ? rules_.unarmedTimeFactor : rules_.attackTimeFactor;
            t.cooldown = std::max(2, static_cast<int>(std::lround(def.number((base + ".cooldownTime").c_str(), 60.0) * cooldownFactor *
                                                                  static_cast<double>(timeFactor))));
            t.minWindup = unarmedPerson ? rules_.unarmedMinWindup
                                        : std::max(1, static_cast<int>(std::lround(static_cast<float>(rules_.minWindup) * rules_.attackTimeFactor)));
            t.windupShare = unarmedPerson ? rules_.unarmedWindupShare : rules_.windupShare;
            if (const int own = static_cast<int>(def.integer((base + ".windup").c_str(), 0)); own > 0) {
                t.minWindup = own;  // its own steps to the hit, whatever the pause after it (the Guess, party-line.md)
                t.windupShare = 0.0f;
            }
            if (unarmedPerson) {
                t.power *= rules_.unarmedPowerFactor;
                t.gapSteps = rules_.unarmedGapSteps;
            }
            t.penetration = static_cast<float>(
                def.number((base + ".armorPenetration").c_str(), static_cast<double>(t.power * rules_.penetrationPerDamage)));
            // Ours: a tool is picked by chanceFactor times power, so the strongest is used most (RimWorld
            // weighs by damage too, by a rule the wiki doesn't give).
            t.weight = static_cast<float>(def.number((base + ".chanceFactor").c_str(), 1.0)) * std::max(0.1f, t.power);
            if (t.damageType.valid() && t.power > 0.0f) {
                set.tools.push_back(std::move(t));
            }
        }
        set.reach = rules_.bodyReach;
        if (!weapon && (def.text("race.intelligence") == "Animal" || def.text("race.intelligence") == "Mechanoid" || def.text("race.intelligence") == "Horror")) {
            set.reach = rules_.animalReachBase +
                        rules_.animalReachPerRoot * std::sqrt(static_cast<float>(std::max(0.1, def.number("race.baseBodySize", 1.0))));
            // `race.reach` (ours): a long-necked biter's mouth is far ahead of its middle, further than its size alone says.
            set.grownReach = std::max(0.0f, static_cast<float>(def.number("race.reach", 0.0)) - set.reach);
        }
        if (weapon) {
            set.reach = rules_.defaultWeaponReach;
            if (rulesDef != nullptr) {
                set.reach = static_cast<float>(rulesDef->number(("weaponReach." + def.defName()).c_str(), set.reach));
            }
        }
        // The style's attack clips (body-motion.md): only the short, quick ones.
        // The weapon's hold style says which attack clips it swings with (docs/design/weapon-hold.md); MeleeRules'
        // weaponStyle can still override one weapon.
        std::string style = weapon ? std::string() : rules_.unarmedStyle;
        if (weapon) {
            WeaponHold hold;
            if (holdFor(defs_, id, hold)) {
                style = hold.attackStyle;
            }
        }
        for (const auto& [name, st] : rules_.weaponStyle) {
            if (weapon && name == def.defName()) {
                style = st;
            }
        }
        const BodyMotionSystem& motion = combat_.motion();
        // Only short, quick clips that stay near the target.
        const auto usable = [&](const std::string& clipName) -> const MotionClip* {
            const MotionClip* c = motion.clip(clipName);
            if (c == nullptr || c->hitSeconds <= 0.0f || c->hitSeconds > rules_.maxAttackHitSeconds ||
                c->seconds > rules_.maxAttackClipSeconds) {
                return nullptr;
            }
            // A clip that carries the body further than this is a charge, not a swing: it would run past the target.
            float travel = 0.0f;
            for (size_t i = 0; i < c->forward.size() && i < c->right.size(); ++i) {
                travel = std::max(travel, std::sqrt(c->forward[i] * c->forward[i] + c->right[i] * c->right[i]));
            }
            return travel > rules_.maxAttackTravel ? nullptr : c;
        };
        // The weapon's own list (a spear thrusts, sneed 2026-11-18) wins when any of its clips is measured; else its style's.
        const auto takeClips = [&](const std::string& key) {
            for (const auto& [name, clips] : rules_.styleAttacks) {
                if (name != key) {
                    continue;
                }
                for (const std::string& clipName : clips) {
                    const MotionClip* c = usable(clipName);
                    if (c == nullptr) {
                        continue;
                    }
                    const float lunge = std::max(0.0f, motion.forwardAt(c->def, c->hitSeconds));
                    set.lunge = set.attackClips.empty() ? lunge : std::min(set.lunge, lunge);
                    set.attackClips.push_back(c->def);
                }
            }
        };
        if (weapon) {
            takeClips(def.defName());
        }
        if (set.attackClips.empty()) {
            takeClips(style);
        }
        // Blows at the downed: the weapon's own list if it has one, else its style's (a body's tools: the unarmed style).
        const std::vector<std::string>* low = nullptr;
        for (const auto& [key, clips] : rules_.lowAttacks) {
            if (weapon && key == def.defName()) {
                low = &clips;
            } else if (low == nullptr && key == style) {
                low = &clips;
            }
        }
        if (low != nullptr && !set.attackClips.empty()) {
            for (const std::string& clipName : *low) {
                if (const MotionClip* c = usable(clipName)) {
                    set.lowAttackClips.push_back(c->def);
                }
            }
        }
        // Its Elden Ring style moveset (souls-combat.md): listed by weapon (or a creature's race def), else by style.
        // A lungeOnly moveset gives only the running lunge (sneed 2026-11-28): the weapon keeps its old swing otherwise.
        const bool person = !weapon && def.text("race.intelligence") == "Humanlike";
        // Its lunge class (sneed 2026-12-08: the hammer's lunge for every blunt weapon and polearm, the sword's for every
        // sharp one): Blunt when its hardest-hitting tool is blunt, or it is held like a polearm; else Sharp.
        std::string lungeClass = "Sharp";
        {
            const Tool* top = nullptr;
            for (const Tool& t : set.tools) {
                top = top == nullptr || t.weight > top->weight ? &t : top;
            }
            WeaponHold hold;
            const bool polearm = weapon && holdFor(defs_, id, hold) && hold.styleName == "Hold_Spear";
            if (polearm || (top != nullptr && top->damageType.valid() && defs_.get(top->damageType).defName() == "Blunt")) {
                lungeClass = "Blunt";
            }
        }
        bool lungeNamed = false;
        for (size_t i = 0; i < souls_.movesets.size(); ++i) {
            const SoulsMoveset& ms = souls_.movesets[i];
            const bool named = std::find(ms.weapons.begin(), ms.weapons.end(), def.defName()) != ms.weapons.end();
            const bool styled = weapon && std::find(ms.styles.begin(), ms.styles.end(), style) != ms.styles.end() &&
                                (ms.lungeClass.empty() || ms.lungeClass == lungeClass);
            if (ms.lungeOnly) {
                if ((weapon && named) || (!lungeNamed && (styled || (person && ms.unarmed)))) {
                    set.lungeSet = static_cast<int>(i);
                    lungeNamed = lungeNamed || named;
                }
                continue;
            }
            if (named || ((styled || (person && ms.unarmed)) && set.moveset < 0)) {
                set.moveset = static_cast<int>(i);
            }
        }
        // (A full moveset's own running or thrust clips win over the lunge set's: soulsSetFor.)
        // A finisher at the downed (sneed 2026-11-20): the weapon's own entry if it has one, else its style's.
        if (weapon) {
            for (size_t i = 0; i < rules_.finishers.size(); ++i) {
                if (rules_.finishers[i].key == def.defName()) {
                    set.finisher = static_cast<int>(i) + 1;
                } else if (set.finisher == 0 && rules_.finishers[i].key == style) {
                    set.finisher = static_cast<int>(i) + 1;
                }
            }
            // Its impale, for the blow that kills (sneed 2026-11-28).
            if (set.finisher > 0 && !rules_.finishers[static_cast<size_t>(set.finisher - 1)].lethal.empty()) {
                const std::string& lethal = rules_.finishers[static_cast<size_t>(set.finisher - 1)].lethal;
                for (size_t i = 0; i < rules_.finishers.size(); ++i) {
                    if (rules_.finishers[i].key == lethal) {
                        set.finisherLethal = static_cast<int>(i) + 1;
                    }
                }
            }
        }
    }
}

MeleeSystem::~MeleeSystem() = default;

int64_t MeleeSystem::now() const {
    return time_.steps;  // real time: swings and blocks keep their pace whatever the day length
}

// ---- What a pawn fights with -----------------------------------------------------------------

const MeleeSystem::ToolSet* MeleeSystem::toolsOf(Entity pawn, bool& weapon, bool fists) const {
    const entt::registry& reg = things_.registry();
    weapon = false;
    if (const Gear* gear = reg.try_get<Gear>(pawn); !fists && gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon) && reg.all_of<Thing>(gear->weapon)) {
        const DefId def = reg.get<Thing>(gear->weapon).def;
        if (def.value < tools_.size() && !tools_[def.value].tools.empty()) {
            weapon = true;
            return &tools_[def.value];
        }
    }
    // A gun or nothing in hand: fists (or teeth and claws).
    if (!reg.all_of<Thing>(pawn)) {
        return nullptr;  // it left the map a moment ago (its id lives on, empty)
    }
    const DefId def = reg.get<Thing>(pawn).def;
    if (def.value < tools_.size() && !tools_[def.value].tools.empty()) {
        return &tools_[def.value];
    }
    return nullptr;
}

bool MeleeSystem::strongSwing(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    if (m == nullptr) {
        return false;
    }
    if (m->kind != SoulsAttack::None) {
        return m->kind == SoulsAttack::Heavy || m->kind == SoulsAttack::Charged || m->kind == SoulsAttack::RunningHeavy ||
               m->kind == SoulsAttack::JumpHeavy || m->kind == SoulsAttack::GuardCounter;
    }
    const Tool* tool = toolOf(pawn, *m);
    if (tool == nullptr) {
        return false;
    }
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon, !m->weaponTool);
    if (set == nullptr || set->tools.size() < 2) {
        return false;
    }
    float sum = 0.0f;
    for (const Tool& t : set->tools) {
        sum += t.power;
    }
    const float mean = sum / static_cast<float>(set->tools.size());
    return mean > 0.0f && tool->power >= rules_.strongPowerShare * mean;
}

Entity MeleeSystem::strikingWeapon(Entity pawn, const Melee& m) const {
    const entt::registry& reg = things_.registry();
    if (m.offhandBlow) {
        if (const Entity off = combat_.offhand(pawn); off != kNoEntity) {
            return off;
        }
    }
    const Gear* gear = reg.try_get<Gear>(pawn);
    return gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon) ? gear->weapon : kNoEntity;
}

const MeleeSystem::Tool* MeleeSystem::toolOf(Entity pawn, const Melee& m) const {
    const entt::registry& reg = things_.registry();
    const ToolSet* set = nullptr;
    if (m.weaponTool) {
        if (const Entity item = strikingWeapon(pawn, m); item != kNoEntity) {
            const DefId def = reg.get<Thing>(item).def;
            set = def.value < tools_.size() ? &tools_[def.value] : nullptr;
        }
    } else {
        const DefId def = reg.get<Thing>(pawn).def;
        set = def.value < tools_.size() ? &tools_[def.value] : nullptr;
    }
    return set != nullptr && m.tool < set->tools.size() ? &set->tools[m.tool] : nullptr;
}

bool MeleeSystem::passingBlow(Entity pawn, DefId& type, float& power, float& penetration) const {
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon);
    if (set == nullptr || !weapon) {
        return false;
    }
    const Tool* best = nullptr;
    for (const Tool& tool : set->tools) {
        if (best == nullptr || tool.power > best->power) {
            best = &tool;
        }
    }
    const Entity item = things_.registry().get<Gear>(pawn).weapon;
    const float blow = swingDamage(pawn) * combat_.meleeDamageFactor(item, best->damageType) * combat_.traitMeleeDamage(pawn);
    type = best->damageType;
    power = best->power * blow;
    penetration = best->penetration * blow;
    return true;
}

bool MeleeSystem::fistBlow(Entity pawn, DefId& type, float& power, float& penetration) const {
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon, true);
    if (set == nullptr || set->tools.empty()) {
        return false;
    }
    const Tool* best = &set->tools.front();
    for (const Tool& tool : set->tools) {
        best = tool.power > best->power ? &tool : best;
    }
    const float blow = swingDamage(pawn) * combat_.traitMeleeDamage(pawn);
    type = best->damageType;
    power = best->power * blow;
    penetration = best->penetration * blow;
    return true;
}

bool MeleeSystem::fistWeapon(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    return gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon) && things_.defs().get(reg.get<Thing>(gear->weapon).def).flag("fistWeapon");
}

float MeleeSystem::reach(Entity pawn, bool fists) const {
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon, fists);
    if (set == nullptr) {
        return 0.0f;
    }
    // A taller person reaches further (their arm, not their weapon: reachHeightFollow).
    const PawnLooks* looks = things_.registry().try_get<PawnLooks>(pawn);
    const float height = looks != nullptr ? std::clamp(looks->height, 0.5f, 1.5f) : 1.0f;
    float metres = set->reach;
    if (set->grownReach > 0.0f) {
        const Health* health = things_.registry().try_get<Health>(pawn);
        metres += set->grownReach * std::clamp(health != nullptr ? health->stageHp : 1.0f, 0.0f, 1.0f);  // the young have shorter necks
    }
    return metres * (1.0f + (height - 1.0f) * rules_.reachHeightFollow);
}

float MeleeSystem::engageDistance(Entity pawn, Entity target, bool fists) const {
    const entt::registry& reg = things_.registry();
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon, fists);
    if (set == nullptr) {
        return 0.0f;
    }
    const BodyMotionSystem& motion = combat_.motion();
    float d = reach(pawn, fists);
    if (reg.valid(target)) {
        d += std::max(0.0f, motion.bodyRadius(target) - motion.rules().bodyRadius);  // a big body's flank is nearer than its centre
    }
    // Its own big body the same (sneed 2026-12-04: the remnant breacher, 0.8 m wide, chased its prey and never swung: it
    // stopped against it, its middle further off than its claws reach).
    d += std::max(0.0f, motion.bodyRadius(pawn) - motion.rules().bodyRadius);
    if (motion.hasClips(pawn)) {
        d += set->lunge * motion.sizeScale(pawn);  // its clips step in before the blow
    }
    return d;
}

bool MeleeSystem::inReach(Entity pawn, Entity target, bool fists) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.valid(target) || !reg.all_of<Position>(pawn) || !reg.all_of<Position>(target)) {
        return false;
    }
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(target);
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float r = engageDistance(pawn, target, fists) + rules_.reachSlack;
    if (std::fabs(rideLift(reg, pawn) - rideLift(reg, target)) > rules_.reachUp && (aloftNow(reg, pawn) || aloftNow(reg, target))) {
        return false;  // over its head on the wing (flight.md)
    }
    return a.level == b.level && dx * dx + dy * dy <= r * r;
}

float MeleeSystem::reachBound(Entity pawn, bool fists) const {
    const BodyMotionSystem& motion = combat_.motion();
    return engageDistance(pawn, kNoEntity, fists) + std::max(0.0f, motion.rules().maxBodyRadius - motion.rules().bodyRadius) +
           rules_.reachSlack;
}

bool MeleeSystem::charges(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.try_get<Gear>(pawn);
    bool hasWeapon = gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon);
    if (hasWeapon && combat_.outOfAmmo(pawn, gear->weapon)) {
        if (!reg.all_of<Colonist>(pawn)) {
            return true;  // a launcher with nothing left (docs/design/launcher-ammo.md): an enemy comes on with its fists
        }
        hasWeapon = false;
    }
    if (hasWeapon && combat_.isGun(reg.get<Thing>(gear->weapon).def)) {
        return false;  // armed for shooting
    }
    if (hasWeapon && combat_.isMeleeWeapon(reg.get<Thing>(gear->weapon).def)) {
        return true;
    }
    if (const Melee* m = reg.try_get<Melee>(pawn); m != nullptr && m->response == FightResponse::Fists) {
        return true;  // it fights with what it has, its fists if nothing (docs/design/focus.md)
    }
    if (!hasWeapon) {
        // A machine built to fight hand to hand (the remnant reaper's blades, sneed 2026-12-01): it runs in. It used to
        // stand where it was planned, as nothing armed it for melee.
        const Def& def = things_.defs().get(reg.get<Thing>(pawn).def);
        if ((def.flag("race.mechanical") || def.text("race.intelligence") == "Horror") && def.count("tools") > 0 && def.text("race.weapon").empty()) {
            return true;
        }
    }
    if (const Colonist* colonist = reg.try_get<Colonist>(pawn)) {
        for (const TraitRecord& trait : colonist->traits) {
            if (std::find(rules_.chargeTraits.begin(), rules_.chargeTraits.end(), trait.def) != rules_.chargeTraits.end()) {
                return true;
            }
        }
    }
    return false;
}

int MeleeSystem::meleeSkill(Entity pawn) const {
    if (const Colonist* colonist = things_.registry().try_get<Colonist>(pawn)) {
        if (const SkillRecord* skill = colonist->skill("Melee")) {
            return std::clamp(skill->level, 0, kSkillLevelLimit);
        }
    }
    return std::clamp(rules_.defaultSkill, 0, 20);
}

const MeleeAiTier* MeleeSystem::aiTier(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (rules_.aiTiers.empty() || !reg.valid(pawn) || !reg.all_of<Colonist>(pawn) || reg.all_of<PlayerControl>(pawn)) {
        return nullptr;
    }
    const int skill = meleeSkill(pawn);
    const MeleeAiTier* tier = &rules_.aiTiers.front();
    for (const MeleeAiTier& t : rules_.aiTiers) {
        if (skill >= t.from) {
            tier = &t;
        }
    }
    return tier;
}

float MeleeSystem::swingSpeed(Entity pawn) const { return meleeBySkill(rules_.skillSpeed, meleeSkill(pawn)); }

float MeleeSystem::swingDamage(Entity pawn) const { return meleeBySkill(rules_.skillDamage, meleeSkill(pawn)); }

float MeleeSystem::aimWobble(Entity pawn) const { return std::max(0.0f, meleeBySkill(rules_.aimWobble, meleeSkill(pawn))); }

// Armour weight slows a swing (docs/design/armour.md); melee skill speeds it up or slows it down (real-time-combat.md).
float MeleeSystem::swingTimeFactor(Entity pawn) const {
    return combat_.attackTimeFactor(pawn) / swingSpeed(pawn);  // armour weight and exhaustion (CombatSystem)
}

float MeleeSystem::reactionSteps(Entity pawn) const {
    float steps = meleeBySkill(rules_.reactionSteps, meleeSkill(pawn));
    if (const Colonist* colonist = things_.registry().try_get<Colonist>(pawn)) {
        for (const TraitRecord& trait : colonist->traits) {
            for (const auto& [name, offset] : rules_.reactionTraitSteps) {
                if (trait.def == name) {
                    steps += offset;
                }
            }
        }
    }
    return std::max(1.0f, steps);
}

bool MeleeSystem::guardBroken(Entity pawn) const {
    const Melee* m = things_.registry().try_get<Melee>(pawn);
    return m != nullptr && now() < m->guardBrokenUntil;
}

bool MeleeSystem::guardedAgainst(Entity target, Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(target) || !reg.valid(pawn) || !meleeAble(reg, target) || guardBroken(target)) {
        return false;
    }
    const bool shieldUp = reg.all_of<Blocking>(target) && combat_.apparelStats().activeShield(reg, target) != kNoEntity;
    if (!shieldUp && !blocking(target)) {
        return false;
    }
    const Position* tp = reg.try_get<Position>(target);
    const Position* pp = reg.try_get<Position>(pawn);
    const Posture* posture = reg.try_get<Posture>(target);
    if (tp == nullptr || pp == nullptr || posture == nullptr) {
        return false;
    }
    const float dx = pp->x - tp->x;
    const float dy = pp->y - tp->y;
    const float len = std::sqrt(dx * dx + dy * dy);
    return len < 0.01f || (posture->facingX * dx + posture->facingY * dy) / len >= rules_.guardFacingCos;
}

// Real-time-combat.md phase 2: don't swing into a raised guard. Hold, facing it, until it drops (a shield-bearer lowers
// its shield to strike, a parry ends with the blow) or guardWaitSteps have passed; then press anyway, since every parry
// wears the guard down.
bool MeleeSystem::holdSwing(Entity pawn, Entity target) {
    entt::registry& reg = things_.registry();
    if (!guardedAgainst(target, pawn)) {
        if (Melee* m = reg.try_get<Melee>(pawn)) {
            m->guardWaitFrom = 0;
        }
        return false;
    }
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    if (m.guardWaitFrom == 0) {
        m.guardWaitFrom = now();
    }
    if (now() - m.guardWaitFrom >= rules_.guardWaitSteps) {
        m.guardWaitFrom = 0;  // pressing now; the next wait starts afresh
        return false;
    }
    const Position& to = reg.get<Position>(target);
    face(pawn, to.x, to.y);
    return true;
}

std::vector<DefId> MeleeSystem::attackClipsOf(DefId def) const {
    if (!def.valid() || def.value >= tools_.size()) {
        return {};
    }
    return tools_[def.value].attackClips;
}

std::vector<DefId> MeleeSystem::lowAttackClipsOf(DefId def) const {
    if (!def.valid() || def.value >= tools_.size()) {
        return {};
    }
    return tools_[def.value].lowAttackClips;
}

int MeleeSystem::finisherFor(DefId weapon) const {
    return weapon.valid() && weapon.value < tools_.size() ? tools_[weapon.value].finisher : 0;
}

bool MeleeSystem::finisherPlaysClip(int finisher) const {
    if (finisher <= 0 || static_cast<size_t>(finisher) > rules_.finishers.size()) {
        return false;
    }
    const MeleeFinisher& f = rules_.finishers[static_cast<size_t>(finisher - 1)];
    const MotionClip* c = f.clip.empty() ? nullptr : combat_.motion().clip(f.clip);
    return c != nullptr && c->hitSeconds > 0.0f;
}

float MeleeSystem::finisherClipHit(int finisher) const {
    if (!finisherPlaysClip(finisher)) {
        return 0.0f;
    }
    const MeleeFinisher& f = rules_.finishers[static_cast<size_t>(finisher - 1)];
    const MotionClip* c = combat_.motion().clip(f.clip);
    return f.clipHitSeconds > 0.0f ? std::clamp(f.clipHitSeconds, 0.05f, c->seconds - 0.05f) : c->hitSeconds;
}

bool MeleeSystem::finisherDrawsWeapon(int finisher) const {
    if (finisher <= 0 || static_cast<size_t>(finisher) > rules_.finishers.size()) {
        return false;
    }
    return rules_.finishers[static_cast<size_t>(finisher - 1)].drawWeapon || !finisherPlaysClip(finisher);
}

bool MeleeSystem::inOpening(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    return souls_.enabled && m != nullptr && now() < m->openUntil;
}

// The impale's blow (sneed 2026-11-28): its stab (else its hardest-hitting tool), with the weapon's quality, the
// attacker's skill and traits and the impale's own `damage`, against what is left of the downed body's torso.
bool MeleeSystem::impaleKills(Entity pawn, Entity target) const {
    const entt::registry& reg = things_.registry();
    bool weapon = false;
    const ToolSet* set = reg.valid(pawn) ? toolsOf(pawn, weapon) : nullptr;
    if (set == nullptr || !weapon || set->finisherLethal <= 0 || set->tools.empty() || !reg.valid(target) || !health_.tracks(target) ||
        reg.get<Health>(target).dead || !health_.incapacitated(target)) {
        return false;
    }
    const MeleeFinisher& lethal = rules_.finishers[static_cast<size_t>(set->finisherLethal - 1)];
    int part = lethal.aim.empty() ? -1 : combat_.hitboxPart(target, lethal.aim.c_str());
    if (part < 0) {
        part = combat_.hitboxPart(target, "torso");
    }
    const int zone = part >= 0 ? health_.partZone(target, part) : -1;
    if (zone < 0) {
        return false;
    }
    const Tool& tool = set->tools[impaleTool(*set)];
    const Gear* held = reg.try_get<Gear>(pawn);
    const float blow = (held != nullptr ? combat_.meleeDamageFactor(held->weapon, tool.damageType) : 1.0f) * swingDamage(pawn) *
                       combat_.traitMeleeDamage(pawn) * rules_.finishers[static_cast<size_t>(set->finisherLethal - 1)].damage;
    const float left = health_.zoneHealth(target, zone) * health_.partZoneHp(target, part);
    return tool.power * blow >= left;
}

uint8_t MeleeSystem::impaleTool(const ToolSet& set) const {
    uint8_t best = 0;
    float score = -1.0f;
    for (size_t i = 0; i < set.tools.size(); ++i) {
        const bool stab = set.tools[i].damageType.valid() && set.tools[i].damageType == defs_.idOf("DamageTypes", "Stab");
        const float s = set.tools[i].power + (stab ? 1000.0f : 0.0f);
        if (s > score) {
            score = s;
            best = static_cast<uint8_t>(i);
        }
    }
    return best;
}

const MeleeFinisher* MeleeSystem::finisherOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    if (m == nullptr || m->finisher == 0 || m->phase == MeleePhase::Ready || m->finisher > rules_.finishers.size()) {
        return nullptr;
    }
    return &rules_.finishers[m->finisher - 1];
}

float MeleeSystem::finisherProgress(Entity pawn) const {
    const Melee* m = finisherOf(pawn) != nullptr ? things_.registry().try_get<Melee>(pawn) : nullptr;
    if (m == nullptr || m->finisherSteps <= 0) {
        return 0.0f;
    }
    return std::clamp(static_cast<float>(now() - m->finisherFrom) / static_cast<float>(m->finisherSteps), 0.0f, 1.0f);
}

bool MeleeSystem::ready(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !meleeAble(reg, pawn)) {
        return false;
    }
    const Melee* m = reg.try_get<Melee>(pawn);
    return (m == nullptr || (m->phase == MeleePhase::Ready && now() >= m->stunUntil)) && !combat_.switching(pawn) &&
           !isDressing(reg, pawn) && !reg.all_of<Blocking>(pawn);
}

bool MeleeSystem::winding(Entity pawn) const {
    const Melee* m = things_.registry().try_get<Melee>(pawn);
    return m != nullptr && m->phase == MeleePhase::Windup;
}

bool MeleeSystem::freeFeetToWalk(Entity pawn, float move) {
    if (!combat_.motion().holdsBody(pawn)) {
        return true;
    }
    // An Elden Ring style attack past its cancel point ends when the player walks (souls-combat.md).
    if (souls_.enabled && move >= 0.005f && soulsCancel(pawn)) {
        return true;
    }
    const Melee* m = things_.registry().try_get<Melee>(pawn);
    if (!rules_.stepInFreesFeet || move < 0.005f || m == nullptr || !meleeFreeFeet(*m) || m->finisher != 0 ||
        (m->phase != MeleePhase::Windup && m->phase != MeleePhase::Recovery)) {
        return false;
    }
    combat_.motion().setLayers(pawn, true, true);
    return true;
}

bool MeleeSystem::blocking(Entity pawn) const {
    const Melee* m = things_.registry().try_get<Melee>(pawn);
    return m != nullptr && now() >= m->blockFrom && now() < m->blockUntil;
}

// ---- Orders ----------------------------------------------------------------------------------

bool MeleeSystem::attack(Entity pawn, Entity target, bool player, std::string* why, bool fists, float aimX,
                         float aimY) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    // Elden Ring style (souls-combat.md): a pawn with a moveset swings a light attack of its combo; a blow at a body on
    // the ground keeps its low blow or finisher below.
    if (souls_.enabled && !fists && hasMoveset(pawn) && !soulsLowTarget(pawn, target, player, aimX, aimY)) {
        SoulsPress press;
        press.aimX = aimX;
        press.aimY = aimY;
        return soulsAttack(pawn, target, player, press, why);
    }
    if (!things_.spawned(pawn) || !reg.all_of<Posture, Mover>(pawn)) {
        return fail("that is not a pawn on the map");
    }
    if (!meleeAble(reg, pawn)) {
        return fail("that pawn can't fight (downed or dead)");
    }
    if (combat_.rollLocked(pawn)) {
        return fail("rolling");
    }
    if (const Melee* stunned = reg.try_get<Melee>(pawn); stunned != nullptr && now() < stunned->stunUntil) {
        return fail("staggered");
    }
    if (combat_.switching(pawn)) {
        return fail("switching weapons");
    }
    if (isDressing(reg, pawn)) {
        return fail("putting on armour");
    }
    if (reg.all_of<Blocking>(pawn)) {
        return fail("holding up a shield");
    }
    if (const Shooter* s = reg.try_get<Shooter>(pawn); s != nullptr && (s->phase == ShotPhase::Aiming || s->phase == ShotPhase::Firing)) {
        return fail("busy shooting");
    }
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon, fists);
    if (const Melee* m = reg.try_get<Melee>(pawn); m != nullptr && m->phase != MeleePhase::Ready) {
        // The player's bare fists chain: the next punch may start in the last playerFistChainSteps of the recovery.
        const bool chain = player && !weapon && set != nullptr && m->phase == MeleePhase::Recovery && m->finisher == 0 &&
                           m->stepsLeft <= rules_.playerFistChainSteps;
        if (!chain) {
            return fail("not ready to swing yet");
        }
    }
    if (set == nullptr) {
        return fail("that pawn has nothing to fight with");
    }
    if (target == kNoEntity && !player) {
        return fail("a swing needs a target");
    }
    if (target != kNoEntity) {
        const Health* h = reg.valid(target) ? reg.try_get<Health>(target) : nullptr;
        if (target == pawn || !things_.spawned(target) || !reg.all_of<Posture>(target) || (h != nullptr && h->dead)) {
            return fail("the target isn't a living pawn on the map");
        }
        // The player walks on under its swing (#361), so a target a little past its reach still gets it: it lands only if
        // the player really closes in (the blow itself is as long as the reach).
        if (!inReach(pawn, target, fists) && !(player && inPlayerReach(pawn, target))) {
            return fail("the target is out of reach");
        }
    }
    // Stamina (souls-combat.md): every swing costs some, and none is left for one at 0.
    if (souls_.enabled) {
        if (stamina(pawn) <= 0.0f) {
            return fail("out of stamina");
        }
        Melee probe;
        probe.weaponTool = weapon;
        spendStamina(pawn, soulsCost(pawn, probe), StaminaUse::Arms);
    }
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    m.kind = SoulsAttack::None;
    m.seed = splitMix64(seed_ ^ (static_cast<uint64_t>(time_.ran()) << 20) ^ (uint64_t{entt::to_integral(pawn)} * 0x9E3779B97F4A7C15ULL));
    Rng rng(m.seed);
    float total = 0.0f;
    for (const Tool& t : set->tools) {
        total += t.weight;
    }
    const float roll = rng.unit() * total;
    float acc = 0.0f;
    m.tool = 0;
    for (size_t i = 0; i < set->tools.size(); ++i) {
        acc += set->tools[i].weight;
        m.tool = static_cast<uint8_t>(i);
        if (roll < acc) {
            break;
        }
    }
    const Tool& tool = set->tools[m.tool];
    // Worn armour's weight slows a swing (docs/design/armour.md), melee skill changes its pace (real-time-combat.md).
    int windup =
        std::max(1, static_cast<int>(std::lround(static_cast<float>(meleeWindup(tool.cooldown, tool.minWindup, tool.windupShare)) * swingTimeFactor(pawn))));
    m.phase = MeleePhase::Windup;
    m.target = target;
    // A blow at a body on the ground goes down at it (the strike already aims at its aim point there): Unreal plays a
    // downward poke, smash or hack (docs/design/focus.md).
    // The player's swing at nobody, with nobody living to take it, goes down at a corpse lying before it (sneed,
    // 2026-11-22): the downward clip now, the corpse its target when the line is fixed (commit).
    const Entity corpse = player && target == kNoEntity && playerTarget(pawn, aimX, aimY) == kNoEntity ? corpseAhead(pawn, aimX, aimY) : kNoEntity;
    m.low = (target != kNoEntity && (health_.incapacitated(target) || reg.get<Posture>(target).stance == Stance::Prone)) ||
            corpse != kNoEntity;
    if (corpse != kNoEntity) {
        const Position& to = reg.get<Position>(corpse);
        face(pawn, to.x, to.y);
    }
    // sneed 2026-11-24: blows at a body on the ground come quicker (MeleeRules lowTimeFactor).
    if (m.low) {
        windup = std::max(1, static_cast<int>(std::lround(static_cast<float>(windup) * rules_.lowTimeFactor)));
    }
    // The body on the ground the blow is for: the target, or the corpse before a player swinging at nobody (sneed
    // 2026-11-24: a corpse gets the very same move, finisher and all, as a downed enemy would).
    const Entity lowBody = target != kNoEntity ? target : corpse;
    // At a body on the ground with a weapon that has one, a finisher (sneed 2026-11-20): its own slow move, timed by
    // MeleeRules finishers, the attacker stepping to its place beside the body and holding still till it is over.
    m.finisher = 0;
    m.finisherSteps = 0;
    // A finisher with a whole-body clip (sneed 2026-11-22) plays it where the attacker stands, so only close enough to
    // the body; further off (or with no clips for this body) the weapon's low blow below.
    // The blow that will kill a downed body is the weapon's impale, when it has one (sneed 2026-11-28): through the chest.
    int finisherIndex = set->finisher;
    if (m.low && target != kNoEntity && weapon && set->finisherLethal > 0 && impaleKills(pawn, target)) {
        finisherIndex = set->finisherLethal;
        m.tool = impaleTool(*set);
    }
    const MeleeFinisher* finisherRule = m.low && lowBody != kNoEntity && weapon && finisherIndex > 0 && static_cast<size_t>(finisherIndex) <= rules_.finishers.size()
                                            ? &rules_.finishers[static_cast<size_t>(finisherIndex - 1)]
                                            : nullptr;
    const MotionClip* finisherClip = nullptr;
    // The attacker's place by the body (downPlace): the clip's facing and the shift to it, forward and right.
    bool placed = false;
    float placeX = 0.0f;
    float placeY = 0.0f;
    float placeF = 0.0f;
    float placeR = 0.0f;
    float clipBlowAt = 0.0f;  // when in the clip its blow lands
    float finisherShift = 0.0f;  // metres it moves in (out, if negative) over the clip to be at standOff at the blow
    if (finisherRule != nullptr && finisherPlaysClip(finisherIndex) && combat_.motion().hasClips(pawn)) {
        // (A clip not measured yet leaves the old drawn finisher.)
        finisherClip = combat_.motion().clip(finisherRule->clip);
        clipBlowAt = finisherClipHit(finisherIndex);
        const Position& a = reg.get<Position>(pawn);
        const Position b = finisherAim(lowBody, *finisherRule);
        const float d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
        // Where the clip alone would leave it at the blow: its own step forward (scaled to the body) taken off.
        finisherShift = d - combat_.motion().forwardAt(finisherClip->def, clipBlowAt) * combat_.motion().sizeScale(pawn) -
                        finisherRule->standOff;
        // Its place beside the body (sneed 2026-11-30), stepped to quickly however it came at it.
        placed = finisherClip != nullptr && downPlace(pawn, lowBody, b, finisherRule->standOff, finisherClip->def, clipBlowAt, placeX, placeY,
                                                      placeF, placeR, finisherRule->blowLeft);
        if (placed) {
            // (in reach of its place: the finisher plays)
        } else if (finisherShift > finisherRule->clipSlack) {
            finisherRule = nullptr;  // too far off: the plain low blow
            finisherClip = nullptr;
        } else {
            // Right on top of the body it steps back only so far (the blow lands a little short of its place rather than
            // the finisher giving way to the arms-only low blow: PC pictures 2026-11-22, the gladius's never played).
            finisherShift = std::max(finisherShift, -finisherRule->clipSlack);
        }
    }
    if (finisherRule != nullptr) {
        const MeleeFinisher& f = *finisherRule;
        m.finisher = static_cast<uint8_t>(finisherIndex);
        m.finisherFrom = now();
        m.finisherSteps = std::max(2, static_cast<int>(std::lround(f.seconds * 30.0f * rules_.attackTimeFactor * rules_.lowTimeFactor)));
        windup = std::clamp(static_cast<int>(std::lround(f.hitSeconds * 30.0f * rules_.attackTimeFactor * rules_.lowTimeFactor)), 1, m.finisherSteps - 1);
        if (target == kNoEntity) {
            m.target = lowBody;  // the corpse: the finisher holds over it (it is the target when the line is fixed anyway)
        }
        if (Mover* mover = reg.try_get<Mover>(pawn)) {
            mover->vx = 0.0f;  // the player's last walk no longer turns it
            mover->vy = 0.0f;
        }
    }
    if (finisherClip != nullptr) {
        // The whole body plays the clip, timed so its blow lands on the hit step; the finisher lasts as long as the clip.
        const Position& a = reg.get<Position>(pawn);
        const Position b = finisherAim(lowBody, *finisherRule);
        if (placed) {
            // Facing the strike point from its place; the legs step it there over the wind-up's start, then the clip
            // plays whole, the same every time (sneed 2026-11-30).
            combat_.motion().playTimed(pawn, finisherClip->def, clipBlowAt, windup, placeX, placeY, false);
            const float far = std::sqrt(placeF * placeF + placeR * placeR);
            if (far > 0.02f) {
                combat_.motion().shiftClip(pawn, placeF, placeR, downStepSteps(placeF, placeR, windup), rules_.downStepLegs && far > 0.15f);
            }
        } else {
            combat_.motion().playTimed(pawn, finisherClip->def, clipBlowAt, windup, b.x - a.x, b.y - a.y, false);
        }
        // To its place by the body during the clip's start (no glide before it): done by two thirds of the wind-up.
        if (!placed && std::fabs(finisherShift) > 0.02f) {
            combat_.motion().shiftClip(pawn, finisherShift, std::max(4, windup * 2 / 3));
        }
        const float stepsPerClipSecond = static_cast<float>(windup) / clipBlowAt;
        m.finisherSteps = windup + std::max(1, static_cast<int>(std::lround((finisherClip->seconds - clipBlowAt) * stepsPerClipSecond)));
    } else if (finisherRule != nullptr) {
        const MeleeFinisher& f = *finisherRule;
        // To its place: standOff from the body's centre (its chest, for an impale), on the side it came from.
        const Position& a = reg.get<Position>(pawn);
        const Position b = finisherAim(lowBody, f);
        float dx = a.x - b.x;
        float dy = a.y - b.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d > 0.01f && std::fabs(d - f.standOff) > 0.05f && !combat_.motion().moving(pawn)) {
            dx /= d;
            dy /= d;
            const float metres = d - f.standOff;  // positive: in towards the body
            const int steps = std::max(3, static_cast<int>(std::ceil(std::fabs(metres) / std::max(0.01f, rules_.finisherStepMetres))));
            combat_.motion().push(pawn, metres > 0.0f ? -dx : dx, metres > 0.0f ? -dy : dy, std::fabs(metres), std::min(steps, windup));
        }
    }
    // Where the player clicked (sneed 2026-12-27): turned to through the wind-up. A blow at a body on the ground keeps its
    // own place and way.
    const bool aimed = player && (aimX != 0.0f || aimY != 0.0f) && m.focus == kNoEntity && !m.low;
    if (aimed) {
        windup = std::max(windup, aimedWindup(pawn, target, aimX, aimY));
    }
    m.turnX = aimed ? aimX : 0.0f;
    m.turnY = aimed ? aimY : 0.0f;
    m.stepsLeft = windup;
    if (target != kNoEntity) {
        m.engagedAt = now();
    }
    m.footworkUntil = 0;
    m.weaponTool = weapon;
    m.offhandBlow = false;
    m.player = player;
    m.committed = false;
    ++swings_;
    if (target != kNoEntity) {
        const Position to = finisherRule != nullptr ? finisherAim(target, *finisherRule) : reg.get<Position>(target);
        if (!aimed) {
            face(pawn, to.x, to.y);
        }
        prepareDefense(target, pawn, windup, m.seed);
    }
    if (placed) {
        // The way its clip goes (from its place to the strike point), not from where it stood.
        const Position& a = reg.get<Position>(pawn);
        face(pawn, a.x + placeX, a.y + placeY);
    }
    // A person's swing is one of its style's attack clips, timed so the clip's blow lands on the hit step; the clip's
    // step forward moves the body through the world (docs/design/body-motion.md). Faster swings play the clip faster.
    // A blow at a body on the ground plays one of the downward clips when the weapon has any (focus.md).
    if (m.finisher == 0 && !set->attackClips.empty() && combat_.motion().hasClips(pawn) && !reg.all_of<BodyMotion>(pawn)) {
        const std::vector<DefId>& clips = m.low && !set->lowAttackClips.empty() ? set->lowAttackClips : set->attackClips;
        Rng pick(splitMix64(m.seed ^ 0xC11FULL));
        const DefId clipDef = clips[static_cast<size_t>(pick.unit() * static_cast<float>(clips.size())) % clips.size()];
        const Posture& posture = reg.get<Posture>(pawn);
        // A blow at a body on the ground: from its place beside the body too (sneed 2026-11-30).
        const float clipHit = combat_.motion().clip(clipDef)->hitSeconds;
        if (m.low && lowBody != kNoEntity &&
            downPlace(pawn, lowBody, reg.get<Position>(lowBody), rules_.lowStandOff, clipDef, clipHit, placeX, placeY, placeF, placeR)) {
            placed = true;
            combat_.motion().playTimed(pawn, clipDef, clipHit, windup, placeX, placeY, false);
            const float far = std::sqrt(placeF * placeF + placeR * placeR);
            if (far > 0.02f) {
                combat_.motion().shiftClip(pawn, placeF, placeR, downStepSteps(placeF, placeR, windup), rules_.downStepLegs && far > 0.15f);
            }
            const Position& a = reg.get<Position>(pawn);
            face(pawn, a.x + placeX, a.y + placeY);
        } else {
            combat_.motion().playTimed(pawn, clipDef, clipHit, windup, posture.facingX, posture.facingY, false);
        }
        // The player's swing is the arms' and the chest's: the player keeps walking under it (sneed 2026-11-18). A
        // blow at someone on the ground (a stomp, an overhead smash) stays the whole body's.
        // From standing (sneed 2026-11-23) the whole body plays it: the clip's step forward carries the feet into the
        // blow (freeFeetToWalk hands it to the upper body if the player sets off during it).
        if (meleeFreeFeet(m)) {
            bool standing = false;
            if (rules_.playerStepIn) {
                const Mover* mover = reg.try_get<Mover>(pawn);
                const float perStep = mover != nullptr ? std::sqrt(mover->vx * mover->vx + mover->vy * mover->vy) : 0.0f;
                standing = perStep < rules_.stepInMaxSpeed * kMotionStepSecondsMelee;
            }
            if (!standing) {
                combat_.motion().setLayers(pawn, true, true);
            }
        }
    }
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::MeleeSwing;
        e.thing = pawn;
        e.target = target;
        e.def = weapon ? reg.get<Thing>(reg.get<Gear>(pawn).weapon).def : reg.get<Thing>(pawn).def;
        e.amount = static_cast<float>(windup);
        e.message = tool.label;
        e.count = strongSwing(pawn) ? 1 : 0;
        e.cell = cellOf(reg.get<Position>(pawn));
        events_->push_back(std::move(e));
    }
    return true;
}

// The pawn's melee weapon may be held up to block (MeleeRules weaponGuard, guardWeapons).
bool MeleeSystem::weaponGuards(Entity pawn) const {
    if (rules_.weaponGuard) {
        return true;
    }
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.try_get<Gear>(pawn);
    if (gear == nullptr || gear->weapon == kNoEntity || !reg.valid(gear->weapon) || rules_.guardWeapons.empty()) {
        return false;
    }
    const Thing* thing = reg.try_get<Thing>(gear->weapon);
    if (thing == nullptr || !thing->def.valid()) {
        return false;
    }
    const std::string& name = defs_.get(thing->def).defName();
    return std::find(rules_.guardWeapons.begin(), rules_.guardWeapons.end(), name) != rules_.guardWeapons.end();
}

bool MeleeSystem::block(Entity pawn, std::string* why) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!things_.spawned(pawn) || !reg.all_of<Posture, Mover>(pawn)) {
        return fail("that is not a pawn on the map");
    }
    if (!meleeAble(reg, pawn)) {
        return fail("that pawn can't fight (downed or dead)");
    }
    if (combat_.rollLocked(pawn)) {
        return fail("rolling");
    }
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon);
    // A melee weapon blocks; so do bare fists (sneed 2026-11-22: "right click with a melee weapon or fists doesn't
    // block"), a person's guard: they stop a punch, and take a weapon's blow on the arm (strike). A gun aims instead.
    if (const Gear* gear = reg.try_get<Gear>(pawn); !weapon && gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon)) {
        return fail("a gun aims, it doesn't block");
    }
    if (set == nullptr || (!weapon && !combat_.motion().hasClips(pawn))) {
        return fail("only a melee weapon or a person's fists can block");
    }
    if (weapon && !weaponGuards(pawn)) {
        return fail("this weapon isn't held up to block");
    }
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    // Held (the player keeps the button down): a block already up, or about to be, is kept up a moment longer each
    // time, so it lasts as long as the button is held and drops soon after it is let go.
    if (now() < m.blockUntil && m.phase == MeleePhase::Ready) {
        m.blockUntil = std::max(m.blockUntil, now() + rules_.playerBlockHoldSteps);
        return true;
    }
    if (m.phase != MeleePhase::Ready) {
        return fail("not ready to block yet");
    }
    m.blockFrom = now() + rules_.blockSteps;
    m.blockUntil = m.blockFrom + rules_.playerBlockSteps;
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PawnAction;
        e.action = PawnAction::Block;
        e.thing = pawn;
        e.def = reg.get<Thing>(pawn).def;
        e.cell = cellOf(reg.get<Position>(pawn));
        events_->push_back(std::move(e));
    }
    return true;
}

// ---- Defending -------------------------------------------------------------------------------

// A swing at `defender` has begun. It reads it after its reaction time (Melee skill, Nimble), then does the sensible
// thing if it read it in time (docs/design/real-time-combat.md): a shield on its arm goes up (the fighter AI's
// shieldAct), a melee weapon parries unless its guard is broken, otherwise a fighter sidesteps. No dice: a late
// read, a fast swing or a wall at its side and the blow lands. The player defends by hand (MeleeCommand Block, the
// roll), so a controlled pawn does nothing by itself.
void MeleeSystem::prepareDefense(Entity defender, Entity attacker, int stepsToHit, uint64_t seed) {
    entt::registry& reg = things_.registry();
    if (things_.outOfTime(defender) || reg.all_of<PlayerControl>(defender) || !meleeAble(reg, defender) || !reg.all_of<Mover, Posture>(defender)) {
        return;
    }
    Melee& d = reg.get_or_emplace<Melee>(defender);
    d.threat = attacker;
    d.defense = MeleeDefense::None;
    d.dodged = false;
    if (parryPlan(defender, attacker, stepsToHit, seed)) {
        return;  // it means to parry this one (docs/design/parry.md), reeling or not
    }
    // Busy with its own swing or a shot, or just after a sidestep or its own strike: no defense.
    const Shooter* s = reg.try_get<Shooter>(defender);
    if (d.phase == MeleePhase::Windup || (s != nullptr && (s->phase == ShotPhase::Aiming || s->phase == ShotPhase::Firing)) ||
        now() < d.noDefendUntil) {
        return;
    }
    if (combat_.apparelStats().activeShield(reg, defender) != kNoEntity && (reg.all_of<Fighter>(defender) || reg.all_of<Blocking>(defender))) {
        return;  // the fighter AI raises the shield, or it is up already: the shield takes the blow, not a weapon parry (shields.md)
    }
    Rng rng(splitMix64(seed ^ 0xD0D6EULL ^ (uint64_t{entt::to_integral(defender)} << 32)));
    const MeleeAiTier* tier = aiTier(defender);
    const float reaction = reactionSteps(defender) * (tier != nullptr ? tier->reactionFactor : 1.0f) +
                           (2.0f * rng.unit() - 1.0f) * rules_.reactionJitter;
    const int64_t noticed = now() + std::max(1, static_cast<int>(std::lround(reaction)));
    const int64_t hitAt = now() + stepsToHit;
    if (noticed >= hitAt) {
        return;  // too quick for it
    }
    const bool fighter = reg.all_of<Fighter>(defender);
    // Skill tiers (sneed 2026-12-04): each tier dodges at least its quota of blows in every 30 s window it is fought in
    // (a trained fighter once, a skilled one three times...); past that, it defends as often as its skill and tier say.
    bool quota = false;
    if (tier != nullptr) {
        if (now() - d.dodgeWindowFrom >= rules_.dodgeWindowSteps) {
            d.dodgeWindowFrom = now();
            d.dodgesInWindow = 0;
        }
        quota = fighter && static_cast<int>(d.dodgesInWindow) < tier->dodgesPer30s;
        if (!quota && rng.unit() >= meleeBySkill(rules_.defendChance, meleeSkill(defender)) * tier->defend) {
            return;
        }
    } else if (rng.unit() >= meleeBySkill(rules_.defendChance, meleeSkill(defender))) {
        // Read in time, it defends as often as its skill says (sneed 2026-11-19: enemies that dodge, by skill): a parry
        // with a weapon in hand (parryShare of the time for a fighter, which can also get out of the way), else a step back
        // or aside (a roll from a heavy blow).
        return;
    }
    bool weapon = false;
    toolsOf(defender, weapon);
    if (tier != nullptr && fighter && (quota || !tier->parry)) {
        // A dodge it owes its quota, or a tier that never parries: out of the way, the tier's way.
        if (tier->roll == MeleeAiRoll::None && !tier->steps) {
            return;
        }
        d.defense = tier->steps && tier->roll != MeleeAiRoll::Back && rng.unit() < rules_.backstepShare ? MeleeDefense::Backstep : MeleeDefense::Dodge;
        d.reactAt = std::max(noticed, hitAt - rules_.commitSteps);
        return;
    }
    if (weapon && weaponGuards(defender) && !guardBroken(defender) && (!fighter || rng.unit() < rules_.parryShare)) {
        d.defense = MeleeDefense::Block;
        d.reactAt = noticed;
        d.blockFrom = noticed + rules_.blockSteps;
        d.blockUntil = hitAt + 1;
    } else if (fighter) {
        // It moves once the attacker is committed to the line (moving sooner, the swing would follow it).
        d.defense = rng.unit() < rules_.backstepShare ? MeleeDefense::Backstep : MeleeDefense::Dodge;
        d.reactAt = std::max(noticed, hitAt - rules_.commitSteps);
    }
}

void MeleeSystem::defend(Entity defender, Melee& d) {
    entt::registry& reg = things_.registry();
    const MeleeDefense defense = d.defense;
    d.defense = MeleeDefense::None;
    const Melee* swing = reg.valid(d.threat) ? reg.try_get<Melee>(d.threat) : nullptr;
    if (swing == nullptr || swing->phase != MeleePhase::Windup || swing->target != defender || !meleeAble(reg, defender) ||
        !things_.spawned(defender)) {
        return;  // the swing is off
    }
    if (defense == MeleeDefense::Block) {
        if (d.blockFrom > now() + swing->stepsLeft) {
            d.blockFrom = d.blockUntil = 0;  // read too late to raise the weapon in time
            return;
        }
        const Position& from = reg.get<Position>(d.threat);
        face(defender, from.x, from.y);
        if (events_ != nullptr) {
            Event e;
            e.type = EventType::PawnAction;
            e.action = PawnAction::Block;
            e.thing = defender;
            e.def = reg.get<Thing>(defender).def;
            e.target = d.threat;
            e.cell = cellOf(reg.get<Position>(defender));
            events_->push_back(std::move(e));
        }
        return;
    }
    if ((defense == MeleeDefense::Dodge || defense == MeleeDefense::Backstep) && swing->stepsLeft > 0) {
        const MeleeAiTier* tier = aiTier(defender);
        if (tier != nullptr) {
            // Skill tiers: trained fighters only ever roll (straight back); skilled ones roll aside; experts and masters
            // roll from a heavy blow and step back or aside from the rest, and roll anyway for a dodge they owe.
            const bool owed = static_cast<int>(d.dodgesInWindow) < tier->dodgesPer30s;
            const bool rolls = tier->roll != MeleeAiRoll::None && (!tier->steps || strongSwing(d.threat) || owed);
            if (!(rolls && roll(defender, d)) && tier->steps && !(defense == MeleeDefense::Backstep && backstep(defender, d))) {
                sidestep(defender, d);
            }
            if (d.dodged && d.dodgesInWindow < 255) {
                ++d.dodgesInWindow;
            }
            return;
        }
        // A heavy blow is worth a roll clear of it (phase 2); a light one a step back out of reach or aside.
        if (!(strongSwing(d.threat) && roll(defender, d)) && !(defense == MeleeDefense::Backstep && backstep(defender, d))) {
            sidestep(defender, d);
        }
    }
}

// The AI's dodge roll (real-time-combat.md phase 2): the player's roll (hit-proof frames, CombatSystem::dodgeRoll),
// across and away from the attacker, to whichever side has rollClearance of open ground. False if neither has.
bool MeleeSystem::roll(Entity defender, Melee& d) {
    entt::registry& reg = things_.registry();
    if (!reg.all_of<Fighter>(defender) || combat_.rollLocked(defender) || now() < d.nextRollAt) {
        return false;
    }
    const Position pos = reg.get<Position>(defender);
    const Position& from = reg.get<Position>(d.threat);
    float ax = pos.x - from.x;
    float ay = pos.y - from.y;
    const float len = std::sqrt(ax * ax + ay * ay);
    if (len < 0.01f) {
        return false;
    }
    ax /= len;
    ay /= len;
    const MeleeAiTier* tier = aiTier(defender);
    if (tier != nullptr && tier->roll == MeleeAiRoll::None) {
        return false;
    }
    // Half across, half away: out of reach and off the line. Skill tiers: straight back (trained), or mostly across
    // (skilled: aside, to stay in the fight).
    const float across = tier == nullptr || tier->roll == MeleeAiRoll::Any ? 1.0f : tier->roll == MeleeAiRoll::Back ? 0.0f : 1.0f;
    const float away = tier == nullptr || tier->roll == MeleeAiRoll::Any ? 1.0f : tier->roll == MeleeAiRoll::Back ? 1.0f : 0.35f;
    const float first = (Rng(d.reactAt ^ seed_ ^ 0x5011ULL).unit() < 0.5f) ? 1.0f : -1.0f;
    for (const float sign : {first, -first}) {
        float rx = -ay * sign * across + ax * away;
        float ry = ax * sign * across + ay * away;
        const float rl = std::sqrt(rx * rx + ry * ry);
        rx /= rl;
        ry /= rl;
        if (!straightWalkIsClear(map_, pos.x, pos.y, pos.x + rx * rules_.rollClearance, pos.y + ry * rules_.rollClearance, kPawnRadius,
                                 pos.level)) {
            continue;
        }
        Mover& mover = reg.get<Mover>(defender);
        mover.path.clear();
        mover.next = 0;
        if (!combat_.dodgeRoll(defender, rx, ry, nullptr, true)) {
            return false;
        }
        d.dodged = true;
        d.nextRollAt = now() + (tier != nullptr ? tier->rollEverySteps : rules_.aiRollEverySteps);
        ++rolls_;
        ++dodges_;
        const int total = combat_.rollTotalSteps();
        d.noDefendUntil = std::max(d.noDefendUntil, now() + total + rules_.dodgeRecoverySteps);
        if (Fighter* f = reg.try_get<Fighter>(defender)) {
            f->dodgeUntil = std::max(f->dodgeUntil, now() + total);
            f->nextPlan = std::min(f->nextPlan, f->dodgeUntil);
        }
        return true;
    }
    return false;
}

// A quick step straight back from the attacker, out of its reach (sneed 2026-11-19), through the body motion system
// (against walls and bodies). False if the way back is blocked.
bool MeleeSystem::backstep(Entity defender, Melee& d) {
    entt::registry& reg = things_.registry();
    const Position& pos = reg.get<Position>(defender);
    const Position& from = reg.get<Position>(d.threat);
    float ax = pos.x - from.x;
    float ay = pos.y - from.y;
    const float len = std::sqrt(ax * ax + ay * ay);
    if (len < 0.01f) {
        return false;
    }
    ax /= len;
    ay /= len;
    if (!straightWalkIsClear(map_, pos.x, pos.y, pos.x + ax * rules_.backstepMetres, pos.y + ay * rules_.backstepMetres, kPawnRadius,
                             pos.level)) {
        return false;
    }
    Mover& mover = reg.get<Mover>(defender);
    mover.path.clear();
    mover.next = 0;
    if (!combat_.motion().push(defender, ax, ay, rules_.backstepMetres, rules_.backstepSteps)) {
        return false;
    }
    d.dodged = true;
    ++dodges_;
    const Melee& swing = reg.get<Melee>(d.threat);
    d.noDefendUntil = std::max(d.noDefendUntil, now() + swing.stepsLeft + rules_.dodgeRecoverySteps);
    if (Fighter* f = reg.try_get<Fighter>(defender)) {
        f->dodgeUntil = std::max(f->dodgeUntil, now() + std::max(swing.stepsLeft, rules_.backstepSteps) + rules_.dodgeHoldSteps);
        f->nextPlan = std::min(f->nextPlan, f->dodgeUntil);
    }
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::PawnAction;
        e.action = PawnAction::Dodge;
        e.thing = defender;
        e.def = reg.get<Thing>(defender).def;
        e.target = d.threat;
        e.cell = cellOf(reg.get<Position>(defender));
        events_->push_back(std::move(e));
    }
    return true;
}

// A one-cell step to the side of the line from the attacker, whichever side is free. Nothing if
// walls and other pawns' cells leave no room.
void MeleeSystem::sidestep(Entity defender, Melee& d) {
    entt::registry& reg = things_.registry();
    const Position pos = reg.get<Position>(defender);
    const Position& from = reg.get<Position>(d.threat);
    const float dx = pos.x - from.x;
    const float dy = pos.y - from.y;
    const CellPos here = cellOf(pos);
    const float first = (Rng(d.reactAt ^ seed_).unit() < 0.5f) ? 1.0f : -1.0f;
    for (const float sign : {first, -first}) {
        const Dir8Step step = dir8Step(dir8Toward(-dy * sign, dx * sign));
        const CellPos n{here.x + step.dx, here.y + step.dy, here.level};
        if (!map_.walkable(n) || map_.obstacleDm(n) > 0 || map_.isDoor(n) ||
            !straightWalkIsClear(map_, pos.x, pos.y, static_cast<float>(n.x) + 0.5f, static_cast<float>(n.y) + 0.5f,
                                 kPawnRadius, here.level)) {
            continue;
        }
        // A quick step that way: the body really moves there, against walls and bodies (docs/design/body-motion.md).
        Mover& mover = reg.get<Mover>(defender);
        mover.path.clear();
        mover.next = 0;
        combat_.motion().sidestep(defender, -dy * sign, dx * sign);
        d.dodged = true;
        ++dodges_;
        d.noDefendUntil = std::max(d.noDefendUntil, now() + reg.get<Melee>(d.threat).stepsLeft + rules_.dodgeRecoverySteps);
        if (Fighter* f = reg.try_get<Fighter>(defender)) {
            const Melee& swing = reg.get<Melee>(d.threat);
            f->dodgeUntil = std::max(f->dodgeUntil, now() + swing.stepsLeft + rules_.dodgeHoldSteps);
            f->nextPlan = std::min(f->nextPlan, f->dodgeUntil);
        }
        if (events_ != nullptr) {
            Event e;
            e.type = EventType::PawnAction;
            e.action = PawnAction::Dodge;
            e.thing = defender;
            e.def = reg.get<Thing>(defender).def;
            e.target = d.threat;
            e.cell = n;
            events_->push_back(std::move(e));
        }
        return;
    }
}

// ---- Swinging --------------------------------------------------------------------------------

void MeleeSystem::steerRoll(Entity pawn, Entity target) {
    entt::registry& reg = things_.registry();
    Posture* posture = reg.try_get<Posture>(pawn);
    const Position* pos = reg.try_get<Position>(pawn);
    if (posture == nullptr || pos == nullptr || target == kNoEntity || !reg.valid(target) || !things_.spawned(target)) {
        return;
    }
    const Position* at = reg.try_get<Position>(target);
    if (at == nullptr || at->level != pos->level) {
        return;
    }
    const float dx = at->x - pos->x;
    const float dy = at->y - pos->y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.05f) {
        return;
    }
    // Locked on, the body faces the target through the whole roll, start-up to recovery, whatever is in its hands (sneed
    // 2026-12-04, Elden Ring: "I am just always facing even when rolling"): the roll's clip goes the roll's way under it
    // (CombatSystem::dodgeRoll, MotionRules lockedRollClip), so there is nothing to turn round to, during it or after.
    posture->facingX = dx / len;
    posture->facingY = dy / len;
}

bool MeleeSystem::rollFacing(Entity pawn, float& x, float& y) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    const Position* pos = m != nullptr ? reg.try_get<Position>(pawn) : nullptr;
    if (pos == nullptr) {
        return false;
    }
    // Its lock; an AI with none keeps its eyes on whoever it dodged (faceFocus steers it the same way).
    Entity target = m->focus;
    if (target == kNoEntity && !reg.all_of<PlayerControl>(pawn)) {
        target = m->threat;
    }
    if (target == kNoEntity || !reg.valid(target) || !things_.spawned(target)) {
        return false;
    }
    const Position* at = reg.try_get<Position>(target);
    if (at == nullptr || at->level != pos->level) {
        return false;
    }
    x = at->x - pos->x;
    y = at->y - pos->y;
    return x * x + y * y > 0.0025f;
}

Position MeleeSystem::finisherAim(Entity body, const MeleeFinisher& f) const {
    const entt::registry& reg = things_.registry();
    Position at = reg.get<Position>(body);
    if (f.chestAhead > 0.0f) {
        if (const Posture* posture = reg.try_get<Posture>(body)) {
            const float len = std::sqrt(posture->facingX * posture->facingX + posture->facingY * posture->facingY);
            if (len > 0.01f) {
                at.x += posture->facingX / len * f.chestAhead;
                at.y += posture->facingY / len * f.chestAhead;
            }
        }
    }
    return at;
}

bool MeleeSystem::downPlace(Entity pawn, Entity body, const Position& aim, float standOff, DefId clip, float blowAt, float& faceX,
                            float& faceY, float& shiftF, float& shiftR, float blowLeft) const {
    const entt::registry& reg = things_.registry();
    const MotionClip* c = combat_.motion().clip(clip);
    if (c == nullptr || !reg.valid(body) || !reg.all_of<Position>(pawn)) {
        return false;
    }
    const Position& a = reg.get<Position>(pawn);
    float awayX = a.x - aim.x;  // from the strike point to the attacker
    float awayY = a.y - aim.y;
    float awayLen = std::sqrt(awayX * awayX + awayY * awayY);
    if (awayLen < 1e-3f) {
        const Posture& own = reg.get<Posture>(pawn);
        awayX = -own.facingX;
        awayY = -own.facingY;
        awayLen = std::sqrt(awayX * awayX + awayY * awayY);
        if (awayLen < 1e-3f) {
            return false;
        }
    }
    float outX = awayX / awayLen;
    float outY = awayY / awayLen;
    // Beside the body: square to the line it lies along (a downed body is drawn with its head toward its facing), on the
    // side the attacker is on, so a downward blow comes down across the chest instead of along the legs.
    if (rules_.downBeside) {
        if (const Posture* lying = reg.try_get<Posture>(body)) {
            const float len = std::sqrt(lying->facingX * lying->facingX + lying->facingY * lying->facingY);
            if (len > 0.01f) {
                const float sideX = -lying->facingY / len;
                const float sideY = lying->facingX / len;
                const float side = sideX * awayX + sideY * awayY >= 0.0f ? 1.0f : -1.0f;
                outX = sideX * side;
                outY = sideY * side;
            }
        }
    }
    // Where it stands at the blow, and so where the clip must start: the clip's own travel to its blow taken off.
    faceX = -outX;
    faceY = -outY;
    const float rightX = -faceY;  // right of (x, y) is (-y, x), as the body motion has it
    const float rightY = faceX;
    float clipF = 0.0f;
    float clipR = 0.0f;
    float clipTurn = 0.0f;
    c->sample(std::clamp(blowAt, 0.0f, c->seconds), clipF, clipR, clipTurn);
    const float scale = combat_.motion().sizeScale(pawn);
    // A blow that lands to the attacker's left (the great sword slash's hammer head, 0.77 m left of the hips) has it stand
    // that far to the right of the strike point.
    const float startX = aim.x + outX * standOff + rightX * blowLeft * scale - (faceX * clipF + rightX * clipR) * scale;
    const float startY = aim.y + outY * standOff + rightY * blowLeft * scale - (faceY * clipF + rightY * clipR) * scale;
    const float dx = startX - a.x;
    const float dy = startY - a.y;
    if (dx * dx + dy * dy > rules_.downStepMax * rules_.downStepMax) {
        return false;
    }
    shiftF = dx * faceX + dy * faceY;
    shiftR = dx * rightX + dy * rightY;
    return true;
}

int MeleeSystem::downStepSteps(float shiftF, float shiftR, int windup) const {
    const float metres = std::sqrt(shiftF * shiftF + shiftR * shiftR);
    const int quick = static_cast<int>(std::ceil(metres / std::max(0.01f, rules_.downStepMetresPerStep)));
    const int most = std::max(1, static_cast<int>(std::lround(static_cast<float>(windup) * std::clamp(rules_.downStepShare, 0.1f, 1.0f))));
    return std::clamp(std::max(quick, rules_.downStepMinSteps), 1, most);
}

void MeleeSystem::face(Entity pawn, float x, float y) {
    entt::registry& reg = things_.registry();
    Posture* posture = reg.try_get<Posture>(pawn);
    const Position* pos = reg.try_get<Position>(pawn);
    if (posture == nullptr || pos == nullptr) {
        return;
    }
    const float dx = x - pos->x;
    const float dy = y - pos->y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len > 0.01f) {
        posture->facingX = dx / len;
        posture->facingY = dy / len;
    }
}

float MeleeSystem::aimedTurnLeft(Entity pawn, Entity target, float aimX, float aimY) const {
    const entt::registry& reg = things_.registry();
    const Posture* posture = reg.try_get<Posture>(pawn);
    const Position* pos = reg.try_get<Position>(pawn);
    if (posture == nullptr || pos == nullptr) {
        return 0.0f;
    }
    if (target != kNoEntity && reg.valid(target) && things_.spawned(target) && reg.all_of<Position>(target)) {
        const Position& to = reg.get<Position>(target);
        if (std::hypot(to.x - pos->x, to.y - pos->y) > 0.01f) {
            aimX = to.x - pos->x;
            aimY = to.y - pos->y;
        }
    }
    const float across = posture->facingX * aimY - posture->facingY * aimX;
    const float along = posture->facingX * aimX + posture->facingY * aimY;
    return std::atan2(across, along) * 180.0f / 3.14159265f;
}

int MeleeSystem::aimedWindup(Entity pawn, Entity target, float aimX, float aimY) const {
    const float perStep = rules_.aimTurnDegrees / 30.0f;
    return rules_.commitSteps + static_cast<int>(std::ceil(std::fabs(aimedTurnLeft(pawn, target, aimX, aimY)) / perStep));
}

void MeleeSystem::turnToAim(Entity pawn, const Melee& m) {
    Posture* posture = things_.registry().try_get<Posture>(pawn);
    if (posture == nullptr) {
        return;
    }
    const float left = aimedTurnLeft(pawn, m.target, m.turnX, m.turnY);
    // At its pace, or faster if it must be round by the step the line is fixed (its target has moved).
    const int steps = std::max(1, m.stepsLeft - rules_.commitSteps);
    const float most = std::max(rules_.aimTurnDegrees / 30.0f, std::fabs(left) / static_cast<float>(steps));
    const float turn = std::clamp(left, -most, most) * 3.14159265f / 180.0f;
    const float c = std::cos(turn);
    const float s = std::sin(turn);
    const float x = posture->facingX * c - posture->facingY * s;
    const float y = posture->facingX * s + posture->facingY * c;
    const float len = std::sqrt(x * x + y * y);
    if (len > 1e-4f) {
        posture->facingX = x / len;
        posture->facingY = y / len;
    }
}

bool MeleeSystem::shoulder(Entity pawn, float& x, float& y, float& z) const {
    const entt::registry& reg = things_.registry();
    const Position* pos = reg.try_get<Position>(pawn);
    const Posture* posture = reg.try_get<Posture>(pawn);
    if (pos == nullptr || posture == nullptr) {
        return false;
    }
    x = pos->x;
    y = pos->y;
    z = map_.heightAt(pos->x, pos->y, Map::footLevel(pos->level)) + eyeHeight(posture->stance) - rules_.shoulderBelowEye;
    return true;
}

// Fixes where the strike goes: the target's chest as it is now, moved by a small wobble of the hand
// (MeleeRules aimWobbleBySkill): no hit-chance dice.
// The player's swing goes straight at the target, or straight ahead at chest height.
void MeleeSystem::commit(Entity pawn, Melee& m) {
    entt::registry& reg = things_.registry();
    m.committed = true;
    if (m.player && m.target == kNoEntity) {
        // Swung at nobody (no lock in reach when the key went down): whoever walked into it since.
        const Entity late = playerTarget(pawn, m.turnX, m.turnY);
        if (late != kNoEntity && inPlayerReach(pawn, late)) {
            m.target = late;
        } else if (const Entity corpse = corpseAhead(pawn, m.turnX, m.turnY); corpse != kNoEntity) {
            m.target = corpse;  // a body lying before it takes the blow (sneed, 2026-11-22)
        }
    }
    float ox = 0.0f;
    float oy = 0.0f;
    float oz = 0.0f;
    shoulder(pawn, ox, oy, oz);
    // Locked on or not, a swing at someone goes at its focus point (lock-on.md); one at a body on the ground at its aim
    // point there.
    const bool hasTarget = m.target != kNoEntity && reg.valid(m.target) && things_.spawned(m.target) &&
                           (m.low || meleeDeadBody(reg, m.target) ? combat_.aimPoint(m.target, m.aimX, m.aimY, m.aimZ)
                                  : focusPoint(pawn, m.target, !m.weaponTool, m.aimX, m.aimY, m.aimZ));
    if (!hasTarget) {
        const Posture& posture = reg.get<Posture>(pawn);
        const float r = reach(pawn);
        m.aimX = ox + posture.facingX * r;
        m.aimY = oy + posture.facingY * r;
        m.aimZ = oz - 0.2f;
        return;
    }
    face(pawn, m.aimX, m.aimY);
    if (m.player) {
        return;
    }
    float dx = m.aimX - ox;
    float dy = m.aimY - oy;
    float dz = 0.0f;  // the strike is level (see strike)
    const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len < 0.01f) {
        return;
    }
    dx /= len;
    dy /= len;
    dz /= len;
    // Two directions across the strike: sideways (level) and up.
    float rx = dy;
    float ry = -dx;
    const float rn = std::sqrt(rx * rx + ry * ry);
    rx = rn > 1e-6f ? rx / rn : 0.0f;
    ry = rn > 1e-6f ? ry / rn : -1.0f;
    const float ux = -dz * ry;
    const float uy = dz * rx;
    const float uz = rx * dy - ry * dx;
    Rng rng(splitMix64(m.seed ^ 0x5701CEULL));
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
    const float radius = aimWobble(pawn);
    m.aimX += (rx * u + ux * w) * radius;
    m.aimY += (ry * u + uy * w) * radius;
    m.aimZ += uz * w * radius;
}

// sneed 2026-11-19 ("when I'm swinging at someone it doesn't always hit, and they don't dodge"): the line fixed at
// commit lets a dodge read in time get away, but a target that only shuffled (footwork, a walk) was missed too. A target
// that didn't dodge this blow is followed to it, if it moved no more than strikeTrackDegrees off the line; the blow is
// still only as long as the reach, so one that stepped out of reach is missed.
void MeleeSystem::followToBlow(Entity pawn, Melee& m) {
    entt::registry& reg = things_.registry();
    if (m.target == kNoEntity || !reg.valid(m.target) || !things_.spawned(m.target) || !reg.all_of<Position>(pawn)) {
        return;
    }
    const Melee* tm = reg.try_get<Melee>(m.target);
    if (tm != nullptr && tm->dodged && tm->threat == pawn) {
        return;
    }
    const Position& pos = reg.get<Position>(pawn);
    const float oldX = m.aimX;
    const float oldY = m.aimY;
    const float oldZ = m.aimZ;
    Posture& posture = reg.get<Posture>(pawn);
    const float faceX = posture.facingX;
    const float faceY = posture.facingY;
    commit(pawn, m);  // the same choice (seeded), at where the target is now
    const float ax = oldX - pos.x;
    const float ay = oldY - pos.y;
    const float bx = m.aimX - pos.x;
    const float by = m.aimY - pos.y;
    const float la = std::sqrt(ax * ax + ay * ay);
    const float lb = std::sqrt(bx * bx + by * by);
    const float most = std::cos(rules_.strikeTrackDegrees * 3.14159265f / 180.0f);
    if (la > 0.01f && lb > 0.01f && (ax * bx + ay * by) / (la * lb) < most) {
        m.aimX = oldX;  // it got off the line: the blow goes where it was going
        m.aimY = oldY;
        m.aimZ = oldZ;
        posture.facingX = faceX;
        posture.facingY = faceY;
    }
}

bool MeleeSystem::inPlayerReach(Entity pawn, Entity target) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.valid(target) || !reg.all_of<Position>(pawn) || !reg.all_of<Position>(target)) {
        return false;
    }
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(target);
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float r = engageDistance(pawn, target) + rules_.reachSlack + rules_.playerReachSlack;
    return a.level == b.level && dx * dx + dy * dy <= r * r;
}

// The hit moment: a level strike from the attacker's centre through the aimed point (as a bullet
// would cross a man, so the hit chance table holds), as far as the reach allows, against hitboxes
// and walls. What it meets first is hit.
namespace {

// What a weapon, shield, armour piece or building is made of, for the sound of a blow on it.
DefId meleeSoundStuffOf(const entt::registry& reg, Entity thing) {
    if (thing == kNoEntity || !reg.valid(thing)) return DefId{};
    if (const MadeOf* made = reg.try_get<MadeOf>(thing)) return made->stuff;
    if (const BuiltOf* built = reg.try_get<BuiltOf>(thing)) return built->stuff;
    return DefId{};
}

void meleeSoundStruck(const entt::registry& reg, Entity thing, Event& e) {
    if (const Thing* t = reg.try_get<Thing>(thing)) e.struckDef = t->def;
    e.struckStuff = meleeSoundStuffOf(reg, thing);
}

}  // namespace

void MeleeSystem::strike(Entity pawn, Melee& m) {
    entt::registry& reg = things_.registry();
    if (!m.committed) {
        commit(pawn, m);
    } else {
        followToBlow(pawn, m);
    }
    const Tool* tool = toolOf(pawn, m);
    if (tool == nullptr || !reg.all_of<Position>(pawn)) {
        return;  // the weapon is gone
    }
    // A weapon's quality and stuff scale the blow (damage and armor penetration); fists and claws never.
    float blow = 1.0f;
    if (m.weaponTool) {
        const Entity item = strikingWeapon(pawn, m);
        blow = item != kNoEntity ? combat_.meleeDamageFactor(item, tool->damageType) : 1.0f;
    }
    blow *= swingDamage(pawn) * combat_.traitMeleeDamage(pawn);  // melee skill (real-time-combat.md) and traits (Wimp)
    if (moveBlow_ != nullptr) {
        blow *= moveBlow_->damage;
    } else if (m.kind != SoulsAttack::None) {
        blow *= souls_.kinds[static_cast<size_t>(m.kind)].damage;  // a heavy, charged or jumping blow (souls-combat.md)
        if (soulsStringEnds(pawn, m)) {
            if (const SoulsMoveset* lastSet = soulsSetFor(pawn, SoulsAttack::Light); lastSet != nullptr) {
                blow *= lastSet->stringLastDamage;  // a string's finishing blow (sneed 2026-12-07: one-handed +50%)
            }
        }
    }
    // An impale (sneed 2026-11-28) is the blow that kills: through the chest, its own share of the weapon's blow.
    const MeleeFinisher* impale = m.finisher != 0 && m.finisher <= rules_.finishers.size() && rules_.finishers[m.finisher - 1].impale &&
                                              !(pulled_ && pulled_(pawn, m.target))
                                      ? &rules_.finishers[m.finisher - 1]
                                      : nullptr;
    if (impale != nullptr) {
        blow *= impale->damage;
    }
    float power = tool->power * blow;
    const float penetration = combat_.pierce(pawn, tool->penetration * blow);
    const Position& pos = reg.get<Position>(pawn);
    const float ox = pos.x;
    const float oy = pos.y;
    const float oz = std::max(m.aimZ, map_.heightAt(pos.x, pos.y, Map::footLevel(pos.level)) + 0.1f);
    float dx = m.aimX - ox;
    float dy = m.aimY - oy;
    const float flat = std::sqrt(dx * dx + dy * dy);
    if (flat < 0.01f) {
        dx = reg.get<Posture>(pawn).facingX;
        dy = reg.get<Posture>(pawn).facingY;
    } else {
        dx /= flat;
        dy /= flat;
    }
    // As far as the aimed point and a little past it, but never further than the reach. The player's swing doesn't
    // step the body in (its feet are the player's), so its blow reaches as far as the clip's step would have taken it.
    // A blow struck with the arms well out lands further off than the weapon's plain reach (its room: melee-feet.md).
    float strikeReach = std::max(reach(pawn), soulsBlowRoom(pawn, m) + souls_.idealInset);
    // A big body's arms start at its flank, not its middle (the breacher: engageDistance).
    strikeReach += std::max(0.0f, combat_.motion().bodyRadius(pawn) - combat_.motion().rules().bodyRadius);
    if (meleeFreeFeet(m)) {
        bool weaponHeld = false;
        if (const ToolSet* set = toolsOf(pawn, weaponHeld, !m.weaponTool)) {
            strikeReach += set->lunge * combat_.motion().sizeScale(pawn);
        }
    }
    const float length = std::min(flat + rules_.strikeDepth, strikeReach);
    const float ez = oz;
    // One line of the blow at `angle` radians off the aimed line: walls and hitboxes first, then a target without
    // hitboxes (animals until they get theirs), hit if the line passes within its body, which is then hurt where
    // health picks.
    float ex = ox + dx * length;
    float ey = oy + dy * length;
    // The blow is struck from (fromX, fromY): the body's centre now, or (an attack that carries its body) a point it
    // passed through in the wind-up, so the swing sweeps along the way the body went (sneed 2026-11-29).
    float fromX = ox;
    float fromY = oy;
    const auto line = [&](float angle) {
        const float c = std::cos(angle);
        const float sn = std::sin(angle);
        const float lx = dx * c - dy * sn;
        const float ly = dx * sn + dy * c;
        const float lex = fromX + lx * length;
        const float ley = fromY + ly * length;
        const CellPos fromCell{static_cast<int>(std::floor(fromX)), static_cast<int>(std::floor(fromY)), pos.level};
        TraceHit found = combat_.trace(fromX, fromY, oz, lex, ley, ez, pos.level, pawn, fromCell, true, nullptr, true);
        if (found.kind != ProjectileHitKind::Pawn && found.kind != ProjectileHitKind::Building && found.kind != ProjectileHitKind::Plant &&
            m.target != kNoEntity &&
            reg.valid(m.target) && things_.spawned(m.target)) {
            std::vector<HitboxView> boxes;
            if (!combat_.hitboxesOf(m.target, boxes)) {
                const Position& t = reg.get<Position>(m.target);
                const float along = std::clamp((t.x - fromX) * lx + (t.y - fromY) * ly, 0.0f, length);
                const float cx = fromX + lx * along - t.x;
                const float cy = fromY + ly * along - t.y;
                const float body = std::max(kPawnRadius, combat_.motion().bodyRadius(m.target));
                if (cx * cx + cy * cy <= body * body && t.level == pos.level) {
                    found.kind = ProjectileHitKind::Pawn;
                    found.thing = m.target;
                    found.part = -1;
                    found.x = t.x;
                    found.y = t.y;
                    found.z = oz;
                }
            }
        }
        return found;
    };
    // An attack that carried its body (its step forward, a lunge, the thrust) sweeps along the way it went: from where it
    // is, then from half way back and from where the attack began (sneed 2026-11-29: "make sure the attack hits as you
    // move, it should cover a larger area for a more organic attack"), and a sweeping blow's arc is wider.
    const bool carried = souls_.enabled && m.kind != SoulsAttack::None && !soulsCriticalKind(m.kind) &&
                         (souls_.kinds[static_cast<size_t>(m.kind)].advance > 0.0f || m.kind == SoulsAttack::Running ||
                          m.kind == SoulsAttack::RunningHeavy || m.kind == SoulsAttack::Thrust);
    const float travelled = std::sqrt((ox - m.startX) * (ox - m.startX) + (oy - m.startY) * (oy - m.startY));
    const int origins = carried && travelled > 0.15f ? 3 : 1;
    TraceHit hit;
    for (int o = 0; o < origins && hit.kind == ProjectileHitKind::None; ++o) {
        const float back = static_cast<float>(o) * 0.5f;  // 0 now, 0.5 half way back, 1 where it began
        fromX = ox + (m.startX - ox) * back;
        fromY = oy + (m.startY - oy) * back;
        hit = line(0.0f);
        // sneed's arc (part C): a cut or a blunt blow sweeps through its arc, so one that misses on the aimed line still
        // meets whatever stands in the swing, from the weapon side across (but not a pawn that sidestepped this blow in
        // time). A stab or a bite only goes straight.
        if (hit.kind == ProjectileHitKind::None && rules_.arcRaysPerSide > 0 && arcSwing(tool->damageType)) {
            const float half = (carried ? std::max(rules_.arcHalfDegrees, souls_.moveArcHalfDegrees) : rules_.arcHalfDegrees) * 3.14159265f / 180.0f;
            for (int side : {1, -1}) {
                for (int i = 1; i <= rules_.arcRaysPerSide && hit.kind == ProjectileHitKind::None; ++i) {
                    const float angle = static_cast<float>(side) * half * static_cast<float>(i) / static_cast<float>(rules_.arcRaysPerSide);
                    TraceHit swept = line(angle);
                    // A sidestep read in time is timed to the blade: the sweep doesn't catch the one who dodged it.
                    const Melee* dodger = swept.kind == ProjectileHitKind::Pawn ? reg.try_get<Melee>(swept.thing) : nullptr;
                    if (swept.kind == ProjectileHitKind::Pawn && !(dodger != nullptr && dodger->dodged && dodger->threat == pawn)) {
                        hit = swept;
                    } else if (m.target == kNoEntity && (swept.kind == ProjectileHitKind::Building || swept.kind == ProjectileHitKind::Plant)) {
                        hit = swept;  // a swing at nobody (the player's at a wall or a tree) meets what stands in its arc
                    }
                }
            }
        }
        const Melee* passed = o > 0 && hit.kind == ProjectileHitKind::Pawn ? reg.try_get<Melee>(hit.thing) : nullptr;
        if (o > 0 && (hit.kind != ProjectileHitKind::Pawn || (passed != nullptr && passed->dodged && passed->threat == pawn))) {
            hit = TraceHit{};  // from back along the path only a body counts (the wall it passed was struck by nobody)
        }
    }

    // An execution (sneed 2026-12-01) always meets its held victim, on the head, whatever stood in the swing.
    const bool execution = m.kind == SoulsAttack::Execution;
    if (execution && m.target != kNoEntity && reg.valid(m.target) && things_.spawned(m.target) && reg.all_of<Position>(m.target)) {
        const Position& t = reg.get<Position>(m.target);
        if (t.level == pos.level) {
            hit.kind = ProjectileHitKind::Pawn;
            hit.thing = m.target;
            hit.part = combat_.hitboxPart(m.target, "head");
            if (hit.part < 0) {
                hit.part = combat_.hitboxPart(m.target, "torso");
            }
            hit.x = t.x;
            hit.y = t.y;
            hit.z = oz;
        }
    }
    // A critical attack always meets its held victim, through the middle of the body (souls-combat.md).
    if (soulsCriticalKind(m.kind) && hit.kind != ProjectileHitKind::Pawn && m.target != kNoEntity && reg.valid(m.target) &&
        things_.spawned(m.target) && reg.all_of<Position>(m.target)) {
        const Position& t = reg.get<Position>(m.target);
        const float gap = std::sqrt((t.x - ox) * (t.x - ox) + (t.y - oy) * (t.y - oy));
        if (t.level == pos.level && gap <= strikeReach + souls_.criticalRange) {
            hit.kind = ProjectileHitKind::Pawn;
            hit.thing = m.target;
            hit.part = combat_.hitboxPart(m.target, "torso");
            hit.x = t.x;
            hit.y = t.y;
            hit.z = oz;
        }
    }

    // An impale always meets the body it was struck at, in the torso (the blade through the chest centre), or the part it
    // aims at (the zeushammer's head smash).
    // A finisher that aims at a part (the zeushammer's head smash, its hack too) lands on it the same way.
    const MeleeFinisher* sureBlow = impale;
    if (sureBlow == nullptr && m.finisher != 0 && m.finisher <= rules_.finishers.size() && !rules_.finishers[m.finisher - 1].aim.empty()) {
        sureBlow = &rules_.finishers[m.finisher - 1];
    }
    if (sureBlow != nullptr && m.target != kNoEntity && reg.valid(m.target) && things_.spawned(m.target) && reg.all_of<Position>(m.target)) {
        const Position& t = reg.get<Position>(m.target);
        if (t.level == pos.level) {
            hit.kind = ProjectileHitKind::Pawn;
            hit.thing = m.target;
            hit.part = sureBlow->aim.empty() ? -1 : combat_.hitboxPart(m.target, sureBlow->aim);
            if (hit.part < 0) {
                hit.part = combat_.hitboxPart(m.target, "torso");
            }
            hit.x = t.x;
            hit.y = t.y;
            hit.z = map_.heightAt(t.x, t.y, Map::footLevel(t.level)) + 0.15f;
        }
    }

    // A move's blow that is aimed at a part of them (a kick at the head). The move has seen that they are in reach before it,
    // so it lands though a thin line past a bent or reeling body finds nothing; one who dodged it in time is not met.
    if (moveBlow_ != nullptr && moveBlow_->part != nullptr && hit.kind == ProjectileHitKind::None && m.target == moveBlow_->target && reg.valid(m.target) &&
        things_.spawned(m.target) && reg.all_of<Position>(m.target) && reg.get<Position>(m.target).level == pos.level) {
        const Melee* dodger = reg.try_get<Melee>(m.target);
        if (dodger == nullptr || !dodger->dodged || dodger->threat != pawn) {
            const Position& t = reg.get<Position>(m.target);
            hit.kind = ProjectileHitKind::Pawn;
            hit.thing = m.target;
            hit.part = combat_.hitboxPart(m.target, moveBlow_->part);
            hit.x = t.x;
            hit.y = t.y;
            hit.z = oz;
        }
    }
    if (moveBlow_ != nullptr && moveBlow_->part != nullptr && hit.kind == ProjectileHitKind::Pawn && hit.thing == moveBlow_->target &&
        reg.get<Posture>(hit.thing).stance == Stance::Standing) {
        if (const int aimed = combat_.hitboxPart(hit.thing, moveBlow_->part); aimed >= 0) {
            hit.part = aimed;
        }
    }

    // A blow at a corpse always lands on it when it lies within the swing's reach (sneed 2026-12-03: "when I use zeus
    // hammer on a corpse often it doesn't seem to break it up, the corpse just seems immune"). The lines above are struck
    // at the aim height over a body lying flat and passed over it, or a heavy's leap carried the swing past it. Each blow
    // goes on a part still there (the trunk half the time, else a limb or the head), so the pile takes the body apart.
    // A part of the body still there: the trunk half the time, else a limb or the head.
    const auto pickCorpsePart = [&](Entity body) {
        static const char* const kMeleeCorpseParts[] = {"torso", "head", "left arm", "right arm", "left leg", "right leg", "torso", "torso"};
        Rng pick(splitMix64(m.seed ^ 0xC0B5EULL ^ static_cast<uint64_t>(time_.ran())));
        const int first = static_cast<int>(pick.below(8u));
        for (int i = 0; i < 8; ++i) {
            const int candidate = combat_.hitboxPart(body, kMeleeCorpseParts[(first + i) % 8]);
            if (candidate >= 0 && health_.hasPart(body, candidate)) {
                return candidate;
            }
        }
        return -1;
    };
    bool corpseSure = false;
    if (!execution && hit.kind != ProjectileHitKind::Pawn && m.target != kNoEntity && meleeDeadBody(reg, m.target) &&
        things_.spawned(m.target) && reg.all_of<Position>(m.target) && health_.takesCorpseHits(m.target)) {
        const Position& t = reg.get<Position>(m.target);
        const float corpseReach = strikeReach + rules_.reachSlack + rules_.corpseReachExtra;
        const auto within = [&](float px, float py) { return (t.x - px) * (t.x - px) + (t.y - py) * (t.y - py) <= corpseReach * corpseReach; };
        if (t.level == pos.level && (within(ox, oy) || within(m.startX, m.startY) || within(ex, ey))) {
            corpseSure = true;
            const int part = pickCorpsePart(m.target);
            hit.kind = ProjectileHitKind::Pawn;
            hit.thing = m.target;
            hit.part = part;
            hit.x = t.x;
            hit.y = t.y;
            hit.z = map_.heightAt(t.x, t.y, Map::footLevel(t.level)) + 0.15f;
            ++corpseSureHits_;
        }
    }
    // The line met the corpse on a part already gone (the head or a limb cut off): the blow goes on what is left, or every
    // blow after the first fell on nothing and the trunk never burst (the "immune corpse", sneed 2026-12-03).
    if (!corpseSure && !execution && hit.kind == ProjectileHitKind::Pawn && hit.thing != kNoEntity && hit.part >= 0 &&
        meleeDeadBody(reg, hit.thing) && health_.takesCorpseHits(hit.thing) && !health_.hasPart(hit.thing, hit.part)) {
        const int part = pickCorpsePart(hit.thing);
        if (part >= 0) {
            hit.part = part;
            corpseSure = true;
            ++corpseSureHits_;
        }
    }

    Event e;
    e.type = EventType::MeleeHit;
    e.thing = pawn;
    const Entity struckWith = m.weaponTool ? strikingWeapon(pawn, m) : kNoEntity;
    e.def = struckWith != kNoEntity ? reg.get<Thing>(struckWith).def : reg.get<Thing>(pawn).def;
    e.target = hit.kind == ProjectileHitKind::Pawn ? hit.thing : m.target;
    e.hit = hit.kind;
    e.x = hit.kind == ProjectileHitKind::None ? ex : hit.x;
    e.y = hit.kind == ProjectileHitKind::None ? ey : hit.y;
    e.z = hit.kind == ProjectileHitKind::None ? ez : hit.z;
    e.cell = CellPos{static_cast<int>(std::floor(e.x)), static_cast<int>(std::floor(e.y)), pos.level};
    e.message = "missed";
    if (struckWith != kNoEntity) {
        e.stuff = meleeSoundStuffOf(reg, struckWith);
    }
    if (hit.kind == ProjectileHitKind::Building && reg.valid(hit.thing)) {
        meleeSoundStruck(reg, hit.thing, e);
    }
    if (hit.kind == ProjectileHitKind::Plant) {
        e.cell = hit.cell;
        e.struckDef = combat_.plants() != nullptr ? combat_.plants()->defAt(hit.cell) : DefId{};
    }
    // Anything that can be hurt takes the blow: buildings, walls, doors and trees (sneed 2026-11-20,
    // docs/design/structure-damage.md). The event is built first: the thing may be gone after it.
    if (hit.kind == ProjectileHitKind::Building || hit.kind == ProjectileHitKind::Plant) {
        const int taken = combat_.damageStruck(hit, power, true);
        if (taken > 0) {
            e.message = "hit";
            e.amount = static_cast<float>(taken);
            ++structureHits_;
        }
    }
    if (hit.kind == ProjectileHitKind::Pawn) {
        const Entity victim = hit.thing;
        const MeleePulledBlow pulled(health_, pulled_ && pulled_(pawn, victim));
        Melee* vm = reg.try_get<Melee>(victim);
        const auto struckDown = [&](Entity who) {
            return health_.tracks(who) && (reg.get<Health>(who).dead || reg.get<Health>(who).downed);
        };
        const auto struckDead = [&](Entity who) { return health_.tracks(who) && reg.get<Health>(who).dead; };
        const bool wasDown = struckDown(victim);
        const bool wasDead = struckDead(victim);
        const auto felled = [&]() { return (!wasDown && struckDown(victim)) || (!wasDead && struckDead(victim)); };
        const Position& vp = reg.get<Position>(victim);
        const Posture& vpost = reg.get<Posture>(victim);
        const bool facing = vpost.facingX * (pos.x - vp.x) + vpost.facingY * (pos.y - vp.y) > 0.0f;
        // Held off by a guard of light (Martial.h) before it gets to anything they could do about it themselves.
        if (!execution && sureBlow == nullptr) {
            power = combat_.pastGuard(victim, power, HitFrom{true, pos.x, pos.y, true});
            if (power <= 0.0f) {
                e.message = "guarded";
                e.hit = ProjectileHitKind::Field;
                if (events_ != nullptr) {
                    events_->push_back(std::move(e));
                }
                return;
            }
        }
        // The timed parry (sneed 2026-12-29, docs/design/parry.md): every blow that lands on somebody comes through here.
        float poiseShare = 1.0f;
        if (!execution && sureBlow == nullptr) {
            const float toolPower = tool->power;
            switch (parryBlow(pawn, m, victim, toolPower, power, e)) {
                case ParryOutcome::None: break;
                case ParryOutcome::Clean:
                    if (events_ != nullptr) {
                        events_->push_back(std::move(e));
                    }
                    if (parry_.fullPoise > 0.0f) {
                        soulsPoise(pawn, m, victim, toolPower, HitFrom{true, pos.x, pos.y, true}, parry_.fullPoise);
                    }
                    return;
                case ParryOutcome::Part:
                    power *= std::clamp(parry_.gapTaken, 0.0f, 1.0f);
                    poiseShare = std::clamp(parry_.gapPoise, 0.0f, 1.0f);
                    break;
            }
        }
        // Bare fists up against a weapon (sneed 2026-11-22): the blow is stopped on the forearm, which takes it.
        const Gear* victimGear = reg.try_get<Gear>(victim);
        const bool victimArmed = victimGear != nullptr && victimGear->weapon != kNoEntity && reg.valid(victimGear->weapon);
        if (vm != nullptr && blocking(victim) && facing && meleeAble(reg, victim) && !victimArmed && m.weaponTool) {
            const int arm = combat_.hitboxPart(victim, "left arm");
            if (arm >= 0) {
                hit.part = arm;
                ++armBlocks_;
            }
        }
        // Elden Ring style guard (souls-combat.md): a raised shield or weapon facing the blow takes it for stamina.
        if (souls_.enabled && !execution && soulsGuard(pawn, m, victim, power, tool->damageType, e)) {
            if (events_ != nullptr) {
                events_->push_back(std::move(e));
            }
            soulsPushBack(pawn, m, victim);  // blocked, it is still driven back (sneed 2026-11-29)
            return;
        }
        if (!souls_.enabled && vm != nullptr && blocking(victim) && facing && meleeAble(reg, victim) && !(!victimArmed && m.weaponTool)) {
            // The weapon takes it, and the blocker staggers: no swing of its own for a moment.
            e.message = "blocked";
            e.stopped = power;
            ++blocks_;
            if (const Gear* parry = reg.try_get<Gear>(victim); parry != nullptr && parry->weapon != kNoEntity && reg.valid(parry->weapon)) {
                meleeSoundStruck(reg, parry->weapon, e);
            }
            // Guard: parries each within guardWindowSteps of the last wear it down; the last one breaks it (a long stagger, no
            // parrying), so the next blow gets through unless it sidesteps.
            if (now() - vm->guardFrom > rules_.guardWindowSteps) {
                vm->guardCount = 0;  // it got its breath back since the last parry
            }
            vm->guardFrom = now();
            ++vm->guardCount;
            int stagger = rules_.blockRecoverySteps;
            if (vm->guardCount >= rules_.guardBlocks) {
                vm->guardCount = 0;
                vm->guardBrokenUntil = now() + rules_.guardBreakSteps;
                stagger = rules_.guardBreakSteps;
                ++guardBreaks_;
                e.count = 1;  // the guard broke
            }
            if (vm->phase == MeleePhase::Ready) {
                vm->phase = MeleePhase::Recovery;
                vm->stepsLeft = stagger;
            }
        } else if (hit.part < 0) {
            Rng rng(splitMix64(m.seed ^ 0xB0D7ULL));
            health_.applyDamage(victim, tool->damageType, power, -1, rng);
            e.message = "hit";
            e.amount = power;
            if (soulsCriticalKind(m.kind) || felled()) {
                e.count = 4;
            }
            ++hits_;
            combat_.noteHurt(victim, pawn);
            if (souls_.enabled) {
                soulsPoise(pawn, m, victim, tool->power, HitFrom{true, pos.x, pos.y, true}, poiseShare);
                soulsPushBack(pawn, m, victim);
            }
        } else {
            const PawnHitResult result =
                combat_.hitPawn(victim, hit.part, tool->damageType, power, penetration, splitMix64(m.seed ^ 0x417ULL),
                                HitFrom{true, pos.x, pos.y});
            e.part = result.part;
            if (execution) {
                // The execution lands whatever the helmet: Unreal and the sounds know it by `count` 3.
                e.message = "hit";
                e.amount = std::max(result.amount, power);
                e.count = 3;
                e.part = hit.part;
                ++hits_;
            } else if (result.deflected) {
                e.hit = ProjectileHitKind::Armor;
                e.message = result.shieldBlocked ? "blocked" : "deflected";  // a raised shield stopped all of it
                e.stopped = power;
                const Entity struck = result.shieldBlocked ? result.shield : (result.wear.empty() ? kNoEntity : result.wear.front().first);
                if (struck != kNoEntity && reg.valid(struck)) {
                    meleeSoundStruck(reg, struck, e);
                }
            } else {
                e.message = "hit";
                e.amount = result.amount;
                ++hits_;
            }
            const size_t told = events_ != nullptr ? events_->size() : 0;
            if (events_ != nullptr) {
                events_->push_back(e);
            }
            // A corpse takes the blow (it piles up until the piece comes off) but staggers no one and angers no one.
            const bool corpse = health_.tracks(victim) && reg.get<Health>(victim).dead;
            if (corpseSure && hit.part >= 0) {
                // A sure blow on a body lying ahead lands on the outer part it struck, full weight: the sub-part pick could
                // send a torso blow to an organ that can't pile, and the trunk never burst (sneed 2026-12-03).
                health_.applyHit(victim, tool->damageType, std::max(power, result.amount), hit.part);
            } else if (!result.deflected) {
                health_.applyHit(victim, result.damageType, result.amount, result.part);
            }
            // The impale was chosen because it kills: armour or a lucky organ doesn't leave the body breathing.
            if (impale != nullptr && !corpse && health_.tracks(victim) && !reg.get<Health>(victim).dead) {
                if (result.deflected) {
                    health_.applyHit(victim, tool->damageType, power, hit.part);
                }
                if (!reg.get<Health>(victim).dead) {
                    health_.kill(victim, DeathCause::VitalPartLost);
                }
                if (impale->sever && hit.part >= 0) {
                    health_.severAt(victim, hit.part);  // the zeushammer's head smash knocks the head clean off
                }
                ++impales_;
            } else if (impale != nullptr) {
                ++impales_;
            }
            // So is the execution: the blow to the head kills, and (executeSevers) takes the head off. A killing blow on a
            // body that was standing already takes the part it struck (Health's outright dismemberment); this makes sure.
            if (execution && !corpse && health_.tracks(victim)) {
                if (!reg.get<Health>(victim).dead && hit.part >= 0) {
                    const int zone = health_.partZone(victim, hit.part);
                    const float left = zone >= 0 ? health_.zoneHealth(victim, zone) * health_.partZoneHp(victim, hit.part) : power;
                    health_.applyHit(victim, tool->damageType, left + 1.0f, hit.part);
                }
                if (!reg.get<Health>(victim).dead) {
                    health_.kill(victim, DeathCause::VitalPartLost);
                }
                if (souls_.executeSevers && hit.part >= 0) {
                    health_.severAt(victim, hit.part);
                }
            }
            // The event went out before the harm it did: now it is known whether the blow felled whom it struck.
            if (events_ != nullptr && e.count == 0 && e.message == "hit" &&
                (soulsCriticalKind(m.kind) || felled())) {
                (*events_)[told].count = 4;
            }
            combat_.wearApparel(victim, result);
            if (!result.deflected && !corpse) {
                if (souls_.enabled) {
                    soulsPoise(pawn, m, victim, tool->power, HitFrom{true, pos.x, pos.y, true}, poiseShare);  // Elden Ring poise (souls-combat.md)
                } else {
                    combat_.jolt(victim, result.part, tool->damageType, power, result.amount, HitFrom{true, pos.x, pos.y, true});  // poise and stagger (part C)
                }
                combat_.noteHurt(victim, pawn);
            }
            if (!corpse) {
                soulsPushBack(pawn, m, victim);  // landed or turned by armour, the blow drives it back (sneed 2026-11-29)
            }
            return;
        }
    } else if (m.target != kNoEntity && reg.valid(m.target)) {
        const Melee* tm = reg.try_get<Melee>(m.target);
        if (tm != nullptr && tm->dodged && tm->threat == pawn) {
            e.message = "dodged";
        }
    }
    if (events_ != nullptr) {
        events_->push_back(std::move(e));
    }
}

bool MeleeSystem::armed(Entity pawn) const {
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon);
    return set != nullptr && weapon && !set->tools.empty();
}

bool MeleeSystem::twoHander(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Gear* gear = reg.valid(pawn) ? reg.try_get<Gear>(pawn) : nullptr;
    return gear != nullptr && armed(pawn) && reg.valid(gear->weapon) && combat_.apparelStats().twoHanded(reg.get<Thing>(gear->weapon).def);
}

void MeleeSystem::freeAttacks(Entity pawn) {
    if (Melee* m = things_.registry().valid(pawn) ? things_.registry().try_get<Melee>(pawn) : nullptr; m != nullptr) {
        m->attackAfter = std::min(m->attackAfter, now() + 1);
    }
}

void MeleeSystem::holdAttacks(Entity pawn, int steps) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !things_.spawned(pawn)) {
        return;
    }
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    if (m.phase != MeleePhase::Ready) {  // whatever it was swinging is over
        combat_.motion().stop(pawn);
        m.phase = MeleePhase::Ready;
        m.stepsLeft = 0;
        m.finisher = 0;
        m.holding = false;
        m.advanceLeft = 0.0f;
        m.advanceSteps = 0;
        m.lungeSpeed = 0.0f;
        m.endedAt = now();
    }
    m.attackAfter = std::max(m.attackAfter, now() + steps);
    m.blockUntil = std::min(m.blockUntil, now());
    reg.remove<Blocking>(pawn);
}

void MeleeSystem::moveWarn(Entity attacker, Entity target, int steps) {
    if (things_.spawned(attacker) && things_.spawned(target)) {
        prepareDefense(target, attacker, std::max(1, steps),
                       splitMix64(seed_ ^ (static_cast<uint64_t>(now()) << 20) ^ (uint64_t{entt::to_integral(target)} * 0x9E3779B97F4A7C15ULL)));
    }
}

const MotionClip* MeleeSystem::moveClip(Entity pawn, SoulsAttack kind, int n) const {
    const SoulsMoveset* ms = soulsSetFor(pawn, kind);
    if (ms != nullptr && n > 0) {
        const std::vector<std::string>& list = ms->clips[static_cast<size_t>(kind)];
        if (!list.empty()) {
            const MotionClip* c = combat_.motion().clip(list[static_cast<size_t>(n) % list.size()]);
            if (c != nullptr && c->hitSeconds > 0.0f) {
                return c;
            }
        }
    }
    return soulsFirstClip(pawn, kind);
}

bool MeleeSystem::moveBlow(Entity pawn, const MoveBlow& blow) {
    entt::registry& reg = things_.registry();
    bool weapon = false;
    const ToolSet* set = things_.spawned(pawn) ? toolsOf(pawn, weapon, blow.fists) : nullptr;
    if (set == nullptr || set->tools.empty() || !things_.spawned(blow.target) || !reg.all_of<Position, Posture>(pawn)) {
        return false;
    }
    uint8_t tool = 0;
    if (blow.kind == SoulsAttack::Thrust) {
        tool = impaleTool(*set);
    } else {
        float best = -1.0f;
        for (size_t i = 0; i < set->tools.size(); ++i) {
            const float score = set->tools[i].power + (arcSwing(set->tools[i].damageType) ? 1000.0f : 0.0f);
            if (score > best) {
                best = score;
                tool = static_cast<uint8_t>(i);
            }
        }
    }
    const Position at = reg.get<Position>(pawn);
    const Posture posture = reg.get<Posture>(pawn);
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    // Struck through the pawn's own swing state, so whatever the blow does to the one who strikes it (a guard that puts the
    // next attack back, a parry) stays; what describes the swing is put back afterwards.
    const Melee before = m;
    m.kind = blow.kind;
    m.target = blow.target;
    m.tool = tool;
    m.weaponTool = weapon;
    m.offhandBlow = false;
    m.finisher = 0;
    m.committed = false;
    m.low = false;
    m.turnX = 0.0f;
    m.turnY = 0.0f;
    m.startX = at.x;
    m.startY = at.y;
    m.seed = splitMix64(seed_ ^ (static_cast<uint64_t>(now()) << 20) ^ (uint64_t{entt::to_integral(pawn)} * 0x9E3779B97F4A7C15ULL) ^
                        (uint64_t{entt::to_integral(blow.target)} << 7));
    m.noAnswer = blow.noAnswer;
    moveBlow_ = &blow;
    ++swings_;
    const size_t told = events_ != nullptr ? events_->size() : 0;
    strike(pawn, m);
    hitStopAfter(pawn, reg.get<Melee>(pawn), told);
    moveBlow_ = nullptr;
    if (!reg.valid(pawn) || !reg.all_of<Melee, Posture>(pawn)) {
        return true;
    }
    Melee& after = reg.get<Melee>(pawn);
    after.kind = before.kind;
    after.target = before.target;
    after.tool = before.tool;
    after.weaponTool = before.weaponTool;
    after.offhandBlow = before.offhandBlow;
    after.finisher = before.finisher;
    after.noAnswer = before.noAnswer;
    after.committed = before.committed;
    after.low = before.low;
    after.turnX = before.turnX;
    after.turnY = before.turnY;
    after.startX = before.startX;
    after.startY = before.startY;
    after.aimX = before.aimX;
    after.aimY = before.aimY;
    after.aimZ = before.aimZ;
    after.seed = before.seed;
    reg.get<Posture>(pawn).facingX = posture.facingX;
    reg.get<Posture>(pawn).facingY = posture.facingY;
    return true;
}

bool MeleeSystem::arcSwing(DefId damageType) const {
    return damageType.valid() && damageType.value < arcTypes_.size() && arcTypes_[damageType.value] != 0;
}

void MeleeSystem::step() {
    entt::registry& reg = things_.registry();
    soulsStep();
    if (reg.view<Melee>().empty()) {
        return;
    }
    order_.clear();
    for (const Entity pawn : reg.view<Melee>()) {
        order_.push_back(pawn);
    }
    std::sort(order_.begin(), order_.end());
    things_.dropStill(order_);
    // Defenders first: a sidestep or a raised weapon that is due happens before this step's strikes.
    for (const Entity pawn : order_) {
        Melee& d = reg.get<Melee>(pawn);
        if (d.parry.planAt != 0 && now() >= d.parry.planAt) {
            parryPress(pawn, d);
        }
        if (d.defense != MeleeDefense::None && now() < d.stunUntil) {
            d.defense = MeleeDefense::None;  // reeling: it can't defend (souls-combat.md)
        } else if (d.defense != MeleeDefense::None && now() >= d.reactAt) {
            defend(pawn, d);
        }
    }
    for (const Entity pawn : order_) {
        Melee& m = reg.get<Melee>(pawn);
        // A finisher whose body is gone (taken off the map) ends there: nothing is left to strike or kneel over.
        if (m.finisher != 0 && m.phase != MeleePhase::Ready &&
            (m.target == kNoEntity || !reg.valid(m.target) || !things_.spawned(m.target))) {
            m.phase = MeleePhase::Ready;
            m.stepsLeft = 0;
            m.finisher = 0;
            continue;
        }
        switch (m.phase) {
            case MeleePhase::Ready:
                break;
            case MeleePhase::Recovery:
                if (m.kind != SoulsAttack::None) {
                    soulsStepRecovery(pawn, m);  // the combo's next blow (it may start a new wind-up)
                    if (m.phase != MeleePhase::Recovery) {
                        break;
                    }
                }
                if (--m.stepsLeft <= 0) {
                    m.phase = MeleePhase::Ready;
                    m.stepsLeft = 0;
                    m.endedAt = now();
                    // The chain ended with no next blow: the opening (sneed 2026-11-28).
                    if (souls_.enabled && m.kind != SoulsAttack::None && m.finisher == 0 && now() >= m.stunUntil) {
                        int opening = souls_.openingSteps;
                        if (soulsStringEnds(pawn, m)) {
                            // A light string's last blow: the delay before the next string (sneed 2026-12-01).
                            const SoulsMoveset* ms = soulsSetFor(pawn, SoulsAttack::Light);
                            opening = std::max(opening, ms != nullptr ? ms->stringPauseSteps : 0);
                        }
                        m.openUntil = now() + opening;
                    }
                }
                break;
            case MeleePhase::Windup:
                if (!things_.spawned(pawn) || !meleeAble(reg, pawn)) {
                    m.phase = MeleePhase::Ready;  // the swing is off
                    m.stepsLeft = 0;
                    break;
                }
                if (!m.committed && m.aimed() && m.focus == kNoEntity) {
                    turnToAim(pawn, m);  // round to where the player clicked, quickly, not at a snap
                } else if (!m.committed && m.target != kNoEntity && reg.valid(m.target) && things_.spawned(m.target)) {
                    const Position& to = reg.get<Position>(m.target);
                    face(pawn, to.x, to.y);  // follows the target until the line is fixed
                }
                if (m.kind != SoulsAttack::None && soulsStepWindup(pawn, m)) {
                    break;  // a heavy held drawn back (charging)
                }
                --m.stepsLeft;
                if (!m.committed && m.stepsLeft <= rules_.commitSteps) {
                    commit(pawn, m);
                    // Walked under so far (swingWalk): from here the feet plant and the whole body strikes.
                    if (combat_.swingMove() == SwingMove::Slow && swingWalks(pawn)) {
                        combat_.motion().setLayers(pawn, false, false);
                    }
                }
                if (m.stepsLeft <= 0) {
                    const size_t told = events_ != nullptr ? events_->size() : 0;
                    strike(pawn, m);
                    hitStopAfter(pawn, m, told);
                    m.noDefendUntil = std::max(m.noDefendUntil, now() + rules_.recoveryNoDefendSteps);
                    const Tool* tool = toolOf(pawn, m);
                    if (m.phase != MeleePhase::Windup) {
                        break;  // the strike ended it (it struck a guard that broke it, or the like)
                    }
                    m.phase = MeleePhase::Recovery;
                    if (m.kind != SoulsAttack::None) {
                        m.stepsLeft = std::max(1, m.recoverySteps);
                        break;
                    }
                    m.stepsLeft = m.finisher != 0 ? std::max(1, m.finisherSteps - static_cast<int>(now() - m.finisherFrom))
                                  : tool != nullptr
                                      ? std::max(1, static_cast<int>(std::lround(
                                                        static_cast<float>(tool->cooldown - meleeWindup(tool->cooldown, tool->minWindup, tool->windupShare)) *
                                                        swingTimeFactor(pawn) * (m.low ? rules_.lowTimeFactor : 1.0f)))) + tool->gapSteps
                                      : 1;
                }
                break;
        }
    }
}

void MeleeSystem::hashThing(Entity e, StateHasher& h) const {
    if (const Stamina* st = things_.registry().try_get<Stamina>(e)) {
        h.add(uint64_t{0x57A41});
        h.add(st->value);
        h.add(st->lastUse);
    }
    if (const PoiseMeter* p = things_.registry().try_get<PoiseMeter>(e)) {
        h.add(uint64_t{0x9015E});
        h.add(p->value);
        h.add(p->lastHit);
        h.add(p->lastBreak);
        h.add(p->knockdownImmuneUntil);
        h.add(p->immuneUntil);
    }
    const Melee* m = things_.registry().try_get<Melee>(e);
    if (m == nullptr) {
        return;
    }
    h.add(uint64_t{0x3E1EE});
    h.add(static_cast<int>(m->phase));
    h.add(m->stepsLeft);
    h.add(entt::to_integral(m->target));
    h.add(static_cast<int>(m->tool));
    h.add(m->weaponTool);
    h.add(m->player);
    h.add(m->committed);
    h.add(m->aimX);
    h.add(m->aimY);
    h.add(m->aimZ);
    h.add(m->seed);
    h.add(entt::to_integral(m->threat));
    h.add(static_cast<int>(m->defense));
    h.add(m->reactAt);
    h.add(m->blockFrom);
    h.add(m->blockUntil);
    h.add(m->dodged);
    h.add(static_cast<int>(m->guardCount));
    h.add(m->guardFrom);
    h.add(m->guardBrokenUntil);
    h.add(m->noDefendUntil);
    h.add(m->guardWaitFrom);
    h.add(m->nextRollAt);
    h.add(m->dodgeWindowFrom);
    h.add(m->dodgesInWindow);
    h.add(entt::to_integral(m->focus));
    h.add(m->focusPlayer);
    h.add(m->focusSeenAt);
    h.add(static_cast<uint64_t>(m->focusTried.size()));
    for (const Entity tried : m->focusTried) {
        h.add(entt::to_integral(tried));
    }
    h.add(m->focusTriedAt);
    h.add(m->low);
    h.add(static_cast<int>(m->circleDir));
    h.add(m->nextFootworkAt);
    h.add(m->footworkUntil);
    h.add(m->engagedAt);
    h.add(static_cast<int>(m->response));
    h.add(static_cast<int>(m->finisher));
    h.add(m->finisherFrom);
    h.add(m->finisherSteps);
    h.add(static_cast<int>(m->kind));
    h.add(static_cast<int>(m->combo));
    h.add(m->windupSteps);
    h.add(m->recoverySteps);
    h.add(m->endedAt);
    h.add(static_cast<int>(m->buffered));
    h.add(entt::to_integral(m->bufferedTarget));
    h.add(m->bufferedHold);
    h.add(m->holding);
    h.add(m->chargeSteps);
    h.add(m->chargeRate);
    h.add(m->aiChargeFor);
    h.add(static_cast<int>(m->aiChain));
    h.add(m->stunUntil);
    h.add(m->counterUntil);
    h.add(m->guardStun);
    h.add(m->rollEndsAt);
    h.add(m->openUntil);
    h.add(m->attackAfter);
    h.add(m->mistimed);
    h.add(m->critImmuneUntil);
    h.add(m->lungeSpeed);
    h.add(m->advanceLeft);
    h.add(m->advanceSteps);
    h.add(m->startX);
    h.add(m->startY);
    h.add(m->thrustReadyAt);
    h.add(m->shoveX);
    h.add(m->shoveY);
    h.add(m->shoveLeft);
    h.add(m->shoveSteps);
    h.add(m->lightCombo);
    h.add(m->offhandBlow);
    h.add(m->lightAt);
    if (m->aimed() || m->bufferedTurnX != 0.0f || m->bufferedTurnY != 0.0f) {
        h.add(m->turnX);
        h.add(m->turnY);
        h.add(m->bufferedTurnX);
        h.add(m->bufferedTurnY);
    }
    if (m->leadUsed != 0.0f) {
        h.add(m->leadUsed);
    }
    if (m->parry.touched()) {
        h.add(uint64_t{0x9A44E});
        h.add(m->parry.from);
        h.add(m->parry.until);
        h.add(m->parry.again);
        h.add(m->parry.planAt);
        h.add(entt::to_integral(m->parry.planFor));
        h.add(m->parry.metAt);
        h.add(entt::to_integral(m->parry.metWho));
        h.add(m->parry.metPart);
    }
}

// ---- Fight response, focus and footwork (docs/design/focus.md) ----------------------------------

const char* fightResponseName(FightResponse response) {
    switch (response) {
        case FightResponse::Attack: return "Attack";
        case FightResponse::Fists: return "Fists";
        case FightResponse::Flee: return "Flee";
        case FightResponse::FleeOnSight: return "FleeOnSight";
        case FightResponse::Ignore: return "Ignore";
    }
    return "Attack";
}

bool fightResponseFromName(const std::string& name, FightResponse& out) {
    for (FightResponse r : {FightResponse::Attack, FightResponse::Fists, FightResponse::Flee, FightResponse::FleeOnSight, FightResponse::Ignore}) {
        if (name == fightResponseName(r)) {
            out = r;
            return true;
        }
    }
    return false;
}

bool MeleeSystem::setResponse(Entity pawn, FightResponse response, std::string* why) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Posture, Mover>(pawn)) {
        if (why != nullptr) {
            *why = "that is not a pawn";
        }
        return false;
    }
    if (response > FightResponse::Ignore) {
        if (why != nullptr) {
            *why = "no such fight response";
        }
        return false;
    }
    reg.get_or_emplace<Melee>(pawn).response = response;
    return true;
}

FightResponse MeleeSystem::responseOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    return m != nullptr ? m->response : FightResponse::Attack;
}

Entity MeleeSystem::focusOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    return m != nullptr ? m->focus : kNoEntity;
}

namespace {

// A pawn one can lock on to: spawned, alive, on the pawn's level, within `range`.
bool meleeFocusable(const Things& things, Entity pawn, Entity target, float range) {
    const entt::registry& reg = things.registry();
    if (target == pawn || !reg.valid(target) || !things.spawned(target) || !reg.all_of<Thing, Position, Posture>(target) ||
        reg.get<Thing>(target).category != ThingCategory::Pawn) {
        return false;
    }
    const Health* h = reg.try_get<Health>(target);
    if (h != nullptr && h->dead) {
        return false;
    }
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(target);
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    return a.level == b.level && dx * dx + dy * dy <= range * range;
}

}  // namespace

bool MeleeSystem::focusCommand(Entity pawn, Entity target, FocusMode mode, std::string* why, float viewX, float viewY,
                               bool anySide) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!reg.valid(pawn) || !things_.spawned(pawn) || !reg.all_of<Posture, Mover, Position>(pawn)) {
        return fail("that is not a pawn on the map");
    }
    if (mode == FocusMode::Clear) {
        Melee* m = reg.try_get<Melee>(pawn);
        if (m == nullptr || m->focus == kNoEntity) {
            return fail("not focused on anyone");
        }
        m->focus = kNoEntity;
        m->focusPlayer = false;
        return true;
    }
    if (mode == FocusMode::Set) {
        if (!meleeFocusable(things_, pawn, target, rules_.focusBreakRange)) {
            return fail("that can't be focused on (not a living pawn near enough)");
        }
        Melee& m = reg.get_or_emplace<Melee>(pawn);
        m.focus = target;
        m.focusPlayer = true;
        m.focusSeenAt = now();
        return true;
    }
    if (mode != FocusMode::Next && mode != FocusMode::Left && mode != FocusMode::Right) {
        return fail("no such focus mode");
    }
    return focusNext(pawn, mode, viewX, viewY, anySide, why);
}

// Tab and flicks (sneed 2026-11-19: "tab doesn't shuffle or work intuitively to target closest"). The old Tab took the
// next one after the held target in a list sorted by distance each press; walking to the second nearest made it the
// nearest, so Tab swapped between the two nearest for ever. Now a round: each Tab gives the nearest not yet given.
bool MeleeSystem::focusNext(Entity pawn, FocusMode mode, float viewX, float viewY, bool anySide, std::string* why) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    const Position& pos = reg.get<Position>(pawn);
    const Posture& posture = reg.get<Posture>(pawn);
    float lookX = viewX;
    float lookY = viewY;
    if (const float l = std::sqrt(lookX * lookX + lookY * lookY); l > 1e-4f) {
        lookX /= l;
        lookY /= l;
    } else {
        lookX = posture.facingX;
        lookY = posture.facingY;
    }
    const FactionId own = reg.all_of<Faction>(pawn) ? reg.get<Faction>(pawn).id : kPlayerFaction;
    struct Pick {
        int group = 0;  // 0 standing enemies, 1 downed enemies, 2 standing others, 3 downed others
        float score = 0.0f;
        float angle = 0.0f;  // radians anticlockwise from the reference direction (flicks)
        Entity pawn = kNoEntity;
    };
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    const bool holding = m.focus != kNoEntity && reg.valid(m.focus) && reg.all_of<Position>(m.focus);
    // A flick turns from the target held (else from the view).
    float refX = lookX;
    float refY = lookY;
    if (holding) {
        const Position& t = reg.get<Position>(m.focus);
        const float l = std::sqrt((t.x - pos.x) * (t.x - pos.x) + (t.y - pos.y) * (t.y - pos.y));
        if (l > 0.01f) {
            refX = (t.x - pos.x) / l;
            refY = (t.y - pos.y) / l;
        }
    }
    std::vector<Pick> picks;
    for (const auto [e, thing, p] : reg.view<const Thing, const Position>().each()) {
        if (!meleeFocusable(things_, pawn, e, rules_.focusRange)) {
            continue;
        }
        const bool enemy = hostile_ ? hostile_(pawn, e) : true;
        const FactionId side = reg.all_of<Faction>(e) ? reg.get<Faction>(e).id : kPlayerFaction;
        if (!anySide && !enemy && side == own && !reg.all_of<Animal>(e)) {
            continue;  // its own side
        }
        const bool down = health_.incapacitated(e);
        const float dx = p.x - pos.x;
        const float dy = p.y - pos.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        const bool front = d < 0.01f || (dx * lookX + dy * lookY) / d >= rules_.focusFrontCos;
        const float angle = d < 0.01f ? 0.0f : std::atan2(refX * dy - refY * dx, refX * dx + refY * dy);
        picks.push_back(Pick{(enemy ? 0 : 2) + (down ? 1 : 0), front ? d : d * rules_.focusBehindFactor, angle, e});
    }
    if (picks.empty()) {
        return fail("nobody near enough to focus on");
    }
    std::sort(picks.begin(), picks.end(), [](const Pick& a, const Pick& b) {
        if (a.group != b.group) {
            return a.group < b.group;
        }
        if (a.score != b.score) {
            return a.score < b.score;
        }
        return a.pawn < b.pawn;
    });
    if (picks.front().group <= 1 && !anySide) {
        // Enemies about: nobody else (the practice range keeps everyone: its targets turn on you one by one).
        picks.erase(std::remove_if(picks.begin(), picks.end(), [](const Pick& p) { return p.group > 1; }), picks.end());
    }
    Entity chosen = kNoEntity;
    if (mode == FocusMode::Left || mode == FocusMode::Right) {
        // The nearest turn that way from the held target (standing ones first), within flickMaxDegrees. Right turns from
        // +x towards +y: on screen (Unreal's +Y is to the right of +X) the player's right.
        const float sign = mode == FocusMode::Right ? 1.0f : -1.0f;
        const float most = rules_.flickMaxDegrees * 3.14159265f / 180.0f;
        int bestGroup = 99;
        float best = 0.0f;
        for (const Pick& p : picks) {
            const float turn = p.angle * sign;
            if (p.pawn == m.focus || turn <= 0.01f || turn > most) {
                continue;
            }
            const int g = p.group % 2;
            if (chosen == kNoEntity || g < bestGroup || (g == bestGroup && turn < best)) {
                chosen = p.pawn;
                best = turn;
                bestGroup = g;
            }
        }
        if (chosen == kNoEntity) {
            // Nobody that way (PC gun range 2026-11-20: one other target left, on the other side, and the flick did nothing):
            // the flick still switches, to the other target nearest in turn, standing ones first.
            for (const Pick& p : picks) {
                const float turn = std::fabs(p.angle);
                const int g = p.group % 2;
                if (p.pawn != m.focus && (chosen == kNoEntity || g < bestGroup || (g == bestGroup && turn < best))) {
                    chosen = p.pawn;
                    best = turn;
                    bestGroup = g;
                }
            }
        }
        if (chosen == kNoEntity) {
            return fail("nobody else to focus on");
        }
    } else {
        // Tab: a round starts again after focusRoundSteps without a Tab; the target held counts as given.
        if (now() - m.focusTriedAt > rules_.focusRoundSteps) {
            m.focusTried.clear();
        }
        const auto tried = [&m](Entity e) { return std::find(m.focusTried.begin(), m.focusTried.end(), e) != m.focusTried.end(); };
        if (holding && !tried(m.focus)) {
            m.focusTried.push_back(m.focus);
        }
        for (const Pick& p : picks) {
            if (!tried(p.pawn)) {
                chosen = p.pawn;
                break;
            }
        }
        if (chosen == kNoEntity) {
            // Everyone given: round again from the nearest, not the one held.
            m.focusTried.clear();
            for (const Pick& p : picks) {
                if (p.pawn != m.focus) {
                    chosen = p.pawn;
                    break;
                }
            }
            if (chosen == kNoEntity) {
                chosen = picks.front().pawn;
            }
            if (holding) {
                m.focusTried.push_back(m.focus);
            }
        }
        m.focusTried.push_back(chosen);
        m.focusTriedAt = now();
    }
    m.focus = chosen;
    m.focusPlayer = true;
    m.focusSeenAt = now();
    return true;
}

void MeleeSystem::setAiFocus(Entity pawn, Entity target) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn)) {
        return;
    }
    Melee* m = reg.try_get<Melee>(pawn);
    if (m != nullptr && m->focusPlayer) {
        return;
    }
    if (target == kNoEntity) {
        if (m != nullptr) {
            m->focus = kNoEntity;
        }
        return;
    }
    if (m == nullptr) {
        m = &reg.emplace<Melee>(pawn);
    }
    m->focus = target;
}

void MeleeSystem::faceFocus() {
    entt::registry& reg = things_.registry();
    for (const auto [pawn, m] : reg.view<Melee>().each()) {
        if (things_.still(pawn)) {
            continue;
        }
        if (ownFacing_ && ownFacing_(pawn)) {
            continue;
        }
        if (m.focus == kNoEntity) {
            if (m.threat != kNoEntity && combat_.rollLocked(pawn)) {
                steerRoll(pawn, m.threat);  // an AI's dodge keeps its eyes on whoever it dodged
            }
            continue;
        }
        const bool keep = things_.spawned(pawn) && reg.all_of<Position, Posture>(pawn) && !health_.incapacitated(pawn) &&
                          meleeFocusable(things_, pawn, m.focus, m.focusPlayer ? rules_.focusBreakRange : rules_.aiFocusRange + 2.0f);
        if (!keep) {
            m.focus = kNoEntity;
            m.focusPlayer = false;
            continue;
        }
        const Position& t = reg.get<Position>(m.focus);
        // The player's lock lets go when it hasn't seen the target for lockSightLostSteps (lock-on.md). Looked at
        // every tenth step, from its eyes to the target's.
        if (m.focusPlayer && (now() + entt::to_integral(pawn)) % 10 == 0) {
            const Position& p = reg.get<Position>(pawn);
            const Viewpoint from{p.x, p.y, p.level, reg.get<Posture>(pawn).stance, 0.0f, kPlayerFaction};
            const Viewpoint to{t.x, t.y, t.level, reg.get<Posture>(m.focus).stance};
            if (map_.cover().lineOfSight(from, to)) {
                m.focusSeenAt = now();
            } else if (now() - m.focusSeenAt >= rules_.lockSightLostSteps) {
                m.focus = kNoEntity;
                m.focusPlayer = false;
                continue;
            }
        }
        if (combat_.rollLocked(pawn)) {
            steerRoll(pawn, m.focus);  // a roll goes its own way, the body turning round to the focus as it goes
            continue;
        }
        // The player locked on with a gun faces the focus too, backing off with it ahead and turning round to shoot it
        // (sneed 2026-12-03: "if I focus a target and run away I shoot them facing away"; lock-on.md).
        const Shooter* s = reg.try_get<Shooter>(pawn);
        if (!m.focusPlayer && s != nullptr && (s->phase == ShotPhase::Aiming || s->phase == ShotPhase::Firing)) {
            continue;  // it faces where it aims
        }
        // An AI's gun keeps the lock but not the facing: the aim is free (sneed 2026-11-18, lock-on.md).
        if (const Gear* gear = reg.try_get<Gear>(pawn); !m.focusPlayer &&
            gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon) && combat_.isGun(reg.get<Thing>(gear->weapon).def) &&
            !combat_.outOfAmmo(pawn, gear->weapon)) {
            continue;
        }
        // Elden Ring's commitment (sneed 2026-12-18, player and AI): from the hit to the end of the recovery the body
        // doesn't turn, so a sidestep or roll round the attacker leaves it open. The next blow's wind-up tracks again.
        // The Controls page turns it off (CombatSystem::recoveryTurnLock).
        if (combat_.recoveryTurnLock() && m.phase == MeleePhase::Recovery) {
            continue;
        }
        face(pawn, t.x, t.y);
    }
}

// Where a swing goes (docs/design/lock-on.md): sneed's focus point. A big body (lockBigBodySize and up) is struck at the
// centre of its body part nearest the attacker's shoulder, picked fresh at each swing; fists go at a person's head; anything
// else at the chest (aimPoint). Only where it is aimed: the strike's swept line decides what it meets.
bool MeleeSystem::focusPoint(Entity attacker, Entity target, bool fists, float& x, float& y, float& z) const {
    if (!combat_.aimPoint(target, x, y, z)) {
        return false;
    }
    const bool big = combat_.bodySizeOf(target) >= rules_.lockBigBodySize;
    if (!big && !fists) {
        return true;
    }
    std::vector<HitboxView> boxes;
    if (!combat_.hitboxesOf(target, boxes) || boxes.empty()) {
        return true;
    }
    float ox = 0.0f;
    float oy = 0.0f;
    float oz = 0.0f;
    if (!shoulder(attacker, ox, oy, oz)) {
        return true;
    }
    int head = -1;
    if (!big) {
        const std::vector<std::string> zones = health_.zoneNames(target);
        for (size_t i = 0; i < zones.size(); ++i) {
            if (zones[i] == "Head") {
                head = static_cast<int>(i);
                break;
            }
        }
        if (head < 0) {
            return true;  // no head to punch at: the chest
        }
    }
    bool found = false;
    float best = 0.0f;
    for (const HitboxView& b : boxes) {
        const float cx = b.box ? b.ax : 0.5f * (b.ax + b.bx);
        const float cy = b.box ? b.ay : 0.5f * (b.ay + b.by);
        const float cz = b.box ? b.az : 0.5f * (b.az + b.bz);
        float score = 0.0f;
        if (big) {
            score = (cx - ox) * (cx - ox) + (cy - oy) * (cy - oy) + (cz - oz) * (cz - oz);  // nearest
        } else if (health_.partZone(target, b.part) == head) {
            score = -cz;  // the head's highest shape (the skull over the neck)
        } else {
            continue;
        }
        if (!found || score < best) {
            found = true;
            best = score;
            x = cx;
            y = cy;
            z = cz;
        }
    }
    return true;
}

// Elden Ring circling (lock-on.md): locked on with no gun, A and D walk round the target. The camera faces it, so a
// sideways key press is a step along the tangent, which would drift outwards; the step is put back on the circle.
void MeleeSystem::orbitMove(Entity pawn, float& dx, float& dy) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    if (m == nullptr || m->focus == kNoEntity || !reg.valid(m->focus) || !reg.all_of<Position>(m->focus) || !reg.all_of<Position>(pawn)) {
        return;
    }
    if (const Gear* gear = reg.try_get<Gear>(pawn);
        gear != nullptr && gear->weapon != kNoEntity && reg.valid(gear->weapon) && combat_.isGun(reg.get<Thing>(gear->weapon).def) &&
            !combat_.outOfAmmo(pawn, gear->weapon)) {
        return;
    }
    const Position& p = reg.get<Position>(pawn);
    const Position& t = reg.get<Position>(m->focus);
    const float rx = p.x - t.x;
    const float ry = p.y - t.y;
    const float r = std::sqrt(rx * rx + ry * ry);
    const float len = std::sqrt(dx * dx + dy * dy);
    if (p.level != t.level || r < 0.5f || len < 1e-5f) {
        return;
    }
    const float radial = (dx * rx + dy * ry) / r;
    if (std::fabs(radial) > rules_.orbitRadialShare * len) {
        return;  // walking in or backing off
    }
    const float nx = rx + dx;
    const float ny = ry + dy;
    const float n = std::sqrt(nx * nx + ny * ny);
    if (n < 1e-5f) {
        return;
    }
    dx = t.x + nx * (r / n) - p.x;
    dy = t.y + ny * (r / n) - p.y;
}

Entity MeleeSystem::playerTarget(Entity pawn, float aimX, float aimY) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position, Posture>(pawn)) {
        return kNoEntity;
    }
    const Melee* m = reg.try_get<Melee>(pawn);
    if (m != nullptr && m->focus != kNoEntity && meleeFocusable(things_, pawn, m->focus, rules_.focusBreakRange) &&
        inPlayerReach(pawn, m->focus)) {
        return m->focus;
    }
    // No focus in reach: a body on the ground before it (within 60 degrees), nearest first (swung straight ahead, a level
    // blow passes over a man lying at its feet); else anyone not on its side on their feet ahead (within assistCos),
    // nearest first (sneed 2026-11-19: swings that land; 2026-11-20: neutrals too).
    const Position& pos = reg.get<Position>(pawn);
    const Posture& posture = reg.get<Posture>(pawn);
    const bool aimed = aimX != 0.0f || aimY != 0.0f;
    const float wayX = aimed ? aimX : posture.facingX;
    const float wayY = aimed ? aimY : posture.facingY;
    Entity best = kNoEntity;
    float bestD = 0.0f;
    bool bestDown = false;
    for (const auto [e, thing, p] : reg.view<const Thing, const Position>().each()) {
        if (thing.category != ThingCategory::Pawn || !meleeFocusable(things_, pawn, e, reach(pawn) + 3.0f) || !inPlayerReach(pawn, e)) {
            continue;
        }
        const bool down = health_.incapacitated(e);
        if (!down && !(notFriendly_ ? notFriendly_(pawn, e) : (hostile_ && hostile_(pawn, e)))) {
            continue;  // its own side (sneed 2026-11-20: anyone else, even a neutral, draws the swing)
        }
        const float dx = p.x - pos.x;
        const float dy = p.y - pos.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d > 0.01f && (dx * wayX + dy * wayY) / d < (aimed ? rules_.aimAssistCos : down ? 0.5f : rules_.assistCos)) {
            continue;
        }
        if (down && !inReach(pawn, e)) {
            continue;
        }
        if (best == kNoEntity || (down && !bestDown) || (down == bestDown && d < bestD)) {
            best = e;
            bestD = d;
            bestDown = down;
        }
    }
    return best;
}

Entity MeleeSystem::corpseAhead(Entity pawn, float aimX, float aimY) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.all_of<Position, Posture>(pawn)) {
        return kNoEntity;
    }
    const Position& pos = reg.get<Position>(pawn);
    const Posture& posture = reg.get<Posture>(pawn);
    const bool aimed = aimX != 0.0f || aimY != 0.0f;
    const float wayX = aimed ? aimX : posture.facingX;
    const float wayY = aimed ? aimY : posture.facingY;
    Entity best = kNoEntity;
    float bestD = 0.0f;
    for (const auto [e, thing, p, h] : reg.view<const Thing, const Position, const Health>().each()) {
        if (e == pawn || !h.dead || thing.category != ThingCategory::Pawn || p.level != pos.level || !things_.spawned(e) ||
            !health_.takesCorpseHits(e)) {
            continue;
        }
        const float dx = p.x - pos.x;
        const float dy = p.y - pos.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        const float r = engageDistance(pawn, e) + rules_.reachSlack + rules_.playerReachSlack + rules_.corpseReachExtra;
        if (d > r || (d > 0.01f && (dx * wayX + dy * wayY) / d < 0.5f)) {
            continue;
        }
        if (best == kNoEntity || d < bestD) {
            best = e;
            bestD = d;
        }
    }
    return best;
}

bool MeleeSystem::engagedRecently(Entity pawn) const {
    const Melee* m = things_.registry().try_get<Melee>(pawn);
    return m != nullptr && m->engagedAt > 0 && static_cast<float>(now() - m->engagedAt) <= rules_.chaseSeconds * 30.0f;
}

bool MeleeSystem::footwork(Entity pawn, Entity target, bool reckless) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.valid(target) || !reg.all_of<Position, Posture>(pawn) || !reg.all_of<Position>(target)) {
        return false;
    }
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    if (m.phase == MeleePhase::Windup || now() < m.footworkUntil || now() < m.nextFootworkAt || combat_.rollLocked(pawn) ||
        combat_.motion().moving(pawn) || !meleeAble(reg, pawn)) {
        return now() < m.footworkUntil;
    }
    m.nextFootworkAt = now() + rules_.footworkEverySteps;
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(target);
    float dx = a.x - b.x;  // from the target to the pawn
    float dy = a.y - b.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d < 0.01f) {
        dx = -reg.get<Posture>(pawn).facingX;
        dy = -reg.get<Posture>(pawn).facingY;
    } else {
        dx /= d;
        dy /= d;
    }
    Rng rng(splitMix64(seed_ ^ (static_cast<uint64_t>(now()) << 24) ^ (uint64_t{entt::to_integral(pawn)} * 0xF00DF00DULL)));
    const float engage = engageDistance(pawn, target);
    // How often it moves: more for a skilled or nimble fighter, less for one that presses or is hurt in the legs.
    float chance = meleeBySkill(rules_.footworkChance, meleeSkill(pawn));
    if (const Colonist* colonist = reg.try_get<Colonist>(pawn)) {
        for (const TraitRecord& trait : colonist->traits) {
            if (std::find(rules_.footworkTraits.begin(), rules_.footworkTraits.end(), trait.def) != rules_.footworkTraits.end()) {
                chance += rules_.footworkTraitBonus;
            }
        }
    }
    if (reckless) {
        chance *= rules_.recklessFootwork;
    }
    if (const MeleeAiTier* tier = aiTier(pawn)) {
        chance *= tier->footwork;  // skill tiers: amateurs and trained fighters stand and trade blows
    }
    if (const Health* h = reg.try_get<Health>(pawn)) {
        chance *= std::clamp(h->movingFactor, 0.0f, 1.0f);
    }
    // A blow coming at it while it recovers from its own (past the punish window right after its swing, which stays open)
    // or with its guard broken: sometimes a step back out of reach. Not always: a fight that is all stepping back never ends.
    const Melee* tm = reg.try_get<Melee>(target);
    const bool open = (m.phase == MeleePhase::Recovery && now() >= m.noDefendUntil) || guardBroken(pawn);
    const bool incoming = tm != nullptr && tm->phase == MeleePhase::Windup && tm->target == pawn;
    const auto move = [&](float mx, float my, float metres, int steps) {
        if (!combat_.motion().push(pawn, mx, my, metres, steps)) {
            return false;
        }
        m.footworkUntil = now() + steps;
        ++footworks_;
        return true;
    };
    if (incoming && open) {
        if (rng.unit() < chance * rules_.backShare) {
            return move(dx, dy, rules_.backMetres, rules_.backSteps);
        }
        return false;
    }
    // A friend aiming or firing at the same enemy: hold still, so the shot it lined up stays clear of it.
    const FactionId own = reg.all_of<Faction>(pawn) ? reg.get<Faction>(pawn).id : kPlayerFaction;
    for (const auto [e, shooter] : reg.view<const Shooter>().each()) {
        if (e != pawn && shooter.target == target &&
            (shooter.phase == ShotPhase::Aiming || shooter.phase == ShotPhase::Firing) &&
            (reg.all_of<Faction>(e) ? reg.get<Faction>(e).id : kPlayerFaction) == own) {
            return false;
        }
    }
    if (d < engage * rules_.crowdedShare) {
        return move(dx, dy, std::min(rules_.backMetres, engage * rules_.crowdedShare - d + 0.1f), rules_.backSteps);
    }
    if (rng.unit() >= chance * rules_.circleShare) {
        return false;
    }
    if (rng.unit() < rules_.circleFlip) {
        m.circleDir = static_cast<int8_t>(-m.circleDir);
    }
    // Round the target at the same distance: along the circle, pulled back to the distance it fights at. Never into a
    // friend's line of fire at the target (a gunman behind it shooting past): the other way, or not at all.
    const float want = std::max(0.7f, engage - rules_.closeIn);
    const float pull = std::clamp((want - d) / std::max(0.1f, rules_.circleMetres), -0.5f, 0.5f);
    const auto inLine = [&](float px, float py) {
        for (const auto [e, gear, sp] : reg.view<const Gear, const Position>().each()) {
            if (e == pawn || e == target || gear.weapon == kNoEntity || !reg.valid(gear.weapon) || sp.level != a.level ||
                !combat_.isGun(reg.get<Thing>(gear.weapon).def) || !things_.spawned(e) ||
                (reg.all_of<Faction>(e) ? reg.get<Faction>(e).id : kPlayerFaction) != own) {
                continue;
            }
            const float sx = b.x - sp.x;
            const float sy = b.y - sp.y;
            const float len2 = sx * sx + sy * sy;
            if (len2 < 0.01f || len2 > rules_.lineOfFireRange * rules_.lineOfFireRange) {
                continue;
            }
            const float t = std::clamp(((px - sp.x) * sx + (py - sp.y) * sy) / len2, 0.0f, 1.0f);
            const float cx = sp.x + sx * t - px;
            const float cy = sp.y + sy * t - py;
            if (cx * cx + cy * cy < rules_.lineOfFireClearance * rules_.lineOfFireClearance) {
                return true;
            }
        }
        return false;
    };
    for (int tries = 0; tries < 2; ++tries) {
        const float side = static_cast<float>(m.circleDir);
        float tx = -dy * side + dx * pull;
        float ty = dx * side + dy * pull;
        const float tl = std::sqrt(tx * tx + ty * ty);
        if (tl > 1e-4f && !inLine(a.x + tx / tl * rules_.circleMetres, a.y + ty / tl * rules_.circleMetres)) {
            return move(tx, ty, rules_.circleMetres, rules_.circleSteps);
        }
        m.circleDir = static_cast<int8_t>(-m.circleDir);
    }
    return false;
}

}  // namespace colony
