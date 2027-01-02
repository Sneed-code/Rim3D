// Elden Ring style melee (sneed 2026-11-27, docs/design/souls-combat.md): stamina, poise, light and heavy attacks with
// combos, charged heavies, running, jumping, rolling and guard-counter attacks, a guard that eats stamina and breaks.
// MeleeSystem's own swings, strikes and defences stay in Melee.cpp; this file holds what SoulsRules adds on top of them.

#include "ColonySim/BodyMass.h"
#include "ColonySim/StrikeDrive.h"
#include "ColonySim/Melee.h"

#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Gait.h"
#include "ColonySim/Health.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Patch.h"
#include "ColonySim/Random.h"
#include "ColonySim/Things.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr const char* kSoulsKindNames[kSoulsAttackKinds] = {"Light",     "Heavy", "Charged",      "Running", "RunningHeavy",
                                                            "Jump",      "JumpHeavy", "Roll", "GuardCounter", "Riposte",
                                                            "Backstab",  "GroundStab", "Thrust", "Execution"};

// The pawn can act at all (Melee.cpp's meleeAble): not downed, stunned, patching or knocked down.
bool soulsAble(const entt::registry& reg, Entity pawn) {
    const Health* h = reg.try_get<Health>(pawn);
    return (h == nullptr || !h->incapacitated()) && !reg.any_of<Stunned, Patching, KnockedDown>(pawn);
}

// The heavy chain's kinds (a heavy press after one of these goes on with the heavy combo; a light press starts the
// light one over).
bool soulsHeavyChain(SoulsAttack kind) {
    return kind == SoulsAttack::Heavy || kind == SoulsAttack::Charged || kind == SoulsAttack::RunningHeavy ||
           kind == SoulsAttack::JumpHeavy || kind == SoulsAttack::GuardCounter || kind == SoulsAttack::Thrust;
}

// The attacks made standing where you are (a moveset's playerStaysPut leaves these where the body is and the feet free).
bool soulsGroundedKind(SoulsAttack kind) {
    return kind == SoulsAttack::Light || kind == SoulsAttack::Heavy || kind == SoulsAttack::Charged || kind == SoulsAttack::Roll ||
           kind == SoulsAttack::GuardCounter;
}

// A dead body (Melee.cpp's own helper is private to it; unity builds need a name of our own).
bool soulsDeadBody(const entt::registry& reg, Entity e) {
    const Health* h = e != kNoEntity && reg.valid(e) ? reg.try_get<Health>(e) : nullptr;
    return h != nullptr && h->dead;
}

size_t soulsIndex(SoulsAttack kind) { return std::min(static_cast<size_t>(kind), kSoulsAttackKinds - 1); }

// What a shield or a weapon is made of, for the sound of a blow on it (Melee.cpp's meleeSoundStruck).
void soulsSoundStruck(const entt::registry& reg, Entity thing, Event& e) {
    if (thing == kNoEntity || !reg.valid(thing)) {
        return;
    }
    if (const Thing* t = reg.try_get<Thing>(thing)) {
        e.struckDef = t->def;
    }
    if (const MadeOf* made = reg.try_get<MadeOf>(thing)) {
        e.struckStuff = made->stuff;
    } else if (const BuiltOf* built = reg.try_get<BuiltOf>(thing)) {
        e.struckStuff = built->stuff;
    }
}

}  // namespace

const char* soulsAttackName(SoulsAttack kind) {
    return kind == SoulsAttack::None || kind == SoulsAttack::Count ? "None" : kSoulsKindNames[static_cast<size_t>(kind)];
}

bool soulsAttackFromName(const std::string& name, SoulsAttack& out) {
    for (size_t i = 0; i < kSoulsAttackKinds; ++i) {
        if (name == kSoulsKindNames[i]) {
            out = static_cast<SoulsAttack>(i);
            return true;
        }
    }
    return false;
}

constexpr const char* kSoulsSwingNames[kSoulsSwings] = {"Forehand", "Backhand", "Overhead", "Rising", "Thrust", "Low"};

const char* soulsSwingName(SoulsSwing swing) {
    return static_cast<size_t>(swing) < kSoulsSwings ? kSoulsSwingNames[static_cast<size_t>(swing)] : "None";
}

bool soulsSwingFromName(const std::string& name, SoulsSwing& out) {
    for (size_t i = 0; i < kSoulsSwings; ++i) {
        if (name == kSoulsSwingNames[i]) {
            out = static_cast<SoulsSwing>(i);
            return true;
        }
    }
    return false;
}

void soulsReadRules(const DefDatabase& defs, SoulsRules& r) {
    // Elden Ring's shape by default (stamina 10/20/30), overridden by the def.
    const float defaults[kSoulsAttackKinds][4] = {
        // stamina, damage, poise, speed
        {10.0f, 1.0f, 1.0f, 1.6f},   // Light
        {20.0f, 1.5f, 1.6f, 1.0f},   // Heavy
        {28.0f, 2.0f, 2.4f, 1.0f},   // Charged
        {12.0f, 1.1f, 1.0f, 1.3f},   // Running
        {22.0f, 1.6f, 1.8f, 1.1f},   // RunningHeavy
        {14.0f, 1.3f, 1.5f, 1.0f},   // Jump
        {24.0f, 1.9f, 2.2f, 0.9f},   // JumpHeavy
        {10.0f, 1.0f, 1.0f, 1.5f},   // Roll
        {20.0f, 1.8f, 2.4f, 1.1f},   // GuardCounter
        {10.0f, 3.2f, 0.0f, 1.0f},   // Riposte (Elden Ring: about 3x for a straight sword)
        {10.0f, 2.6f, 0.0f, 1.0f},   // Backstab (ripostes about 25% above backstabs)
        {10.0f, 1.8f, 0.0f, 1.0f},   // GroundStab
        {50.0f, 1.5f, 3.0f, 1.4f},   // Thrust (sneed 2026-11-29: 50 stamina, a strong attack)
        {0.0f, 1.0f, 0.0f, 1.3f},    // Execution (sneed 2026-12-01: fast and brutal; it kills whatever the damage)
    };
    for (size_t i = 0; i < kSoulsAttackKinds; ++i) {
        r.kinds[i].stamina = defaults[i][0];
        r.kinds[i].damage = defaults[i][1];
        r.kinds[i].poise = defaults[i][2];
        r.kinds[i].speed = defaults[i][3];
    }
    const Def* def = defs.find("Rules", "SoulsRules");
    if (def == nullptr) {
        return;
    }
    const auto num = [&](const char* key, float& out) { out = static_cast<float>(def->number(key, out)); };
    const auto whole = [&](const char* key, int& out) { out = static_cast<int>(def->integer(key, out)); };
    r.enabled = def->flag("enabled", r.enabled);
    num("staminaMax", r.staminaMax);
    num("regenSeconds", r.regenSeconds);
    whole("regenDelaySteps", r.regenDelaySteps);
    num("rollCost", r.rollCost);
    num("blockShare", r.blockShare);
    num("guardHoldDrainPerSecond", r.guardHoldDrainPerSecond);
    num("unarmedCost", r.unarmedCost);
    num("animalCost", r.animalCost);
    num("personPoise", r.personPoise);
    num("poisePerBodySize", r.poisePerBodySize);
    num("minPoise", r.minPoise);
    num("noKnockdownBodySize", r.noKnockdownBodySize);
    whole("poiseRegenSteps", r.poiseRegenSteps);
    whole("knockdownImmuneSteps", r.knockdownImmuneSteps);
    whole("doubleBreakSteps", r.doubleBreakSteps);
    whole("staggerSteps", r.staggerSteps);
    whole("postureBreakSteps", r.postureBreakSteps);
    whole("poiseImmuneSteps", r.poiseImmuneSteps);
    num("hyperArmorTaken", r.hyperArmorTaken);
    num("animalPoisePerPower", r.animalPoisePerPower);
    num("chainShare", r.chainShare);
    num("cancelShare", r.cancelShare);
    num("moveWindup", r.moveWindup);
    num("moveRecoveryFrom", r.moveRecoveryFrom);
    num("moveRecoveryTo", r.moveRecoveryTo);
    num("moveCancelShare", r.moveCancelShare);
    num("moveHeavy", r.moveHeavy);
    num("moveTurnDegrees", r.moveTurnDegrees);
    num("leadMost", r.leadMost);
    num("leadSpeed", r.leadSpeed);
    num("leadCloser", r.leadCloser);
    whole("comboResetSteps", r.comboResetSteps);
    whole("rollAttackSteps", r.rollAttackSteps);
    whole("openingSteps", r.openingSteps);
    whole("blockedDelaySteps", r.blockedDelaySteps);
    r.earlyPressBreaksChain = def->flag("earlyPressBreaksChain", r.earlyPressBreaksChain);
    num("shieldRoom", r.shieldRoom);
    num("shieldPushPerStep", r.shieldPushPerStep);
    num("fightRoom", r.fightRoom);
    num("blowRoom", r.blowRoom);
    num("pushClearRoom", r.pushClearRoom);
    num("pushClearMost", r.pushClearMost);
    num("fightPushPerStep", r.fightPushPerStep);
    num("chargeShare", r.chargeShare);
    whole("minChargeSteps", r.minChargeSteps);
    whole("maxChargeSteps", r.maxChargeSteps);
    num("shieldNegation", r.shieldNegation);
    num("weaponNegation", r.weaponNegation);
    num("guardCos", r.guardCos);
    whole("guardBreakSteps", r.guardBreakSteps);
    whole("blockStunSteps", r.blockStunSteps);
    whole("counterSteps", r.counterSteps);
    num("criticalRange", r.criticalRange);
    num("backstabRange", r.backstabRange);
    num("backstabCos", r.backstabCos);
    whole("criticalHoldSteps", r.criticalHoldSteps);
    whole("impaleHoldSteps", r.impaleHoldSteps);
    num("impaleStandOff", r.impaleStandOff);
    num("criticalKnockdown", r.criticalKnockdown);
    num("idealInset", r.idealInset);
    num("warpBack", r.warpBack);
    num("aiStaminaFloor", r.aiStaminaFloor);
    for (size_t i = 0; i < 2; ++i) {
        r.aiComboMax[i] = static_cast<int>(def->numberAt("aiComboMaxBySkill", i, r.aiComboMax[i]));
    }
    num("aiHeavyChance", r.aiHeavyChance);
    num("aiHeavyVsGuard", r.aiHeavyVsGuard);
    num("aiChargeChance", r.aiChargeChance);
    num("aiLeapMin", r.aiLeapMin);
    num("aiLeapMax", r.aiLeapMax);
    num("aiLeapChance", r.aiLeapChance);
    num("aiGuardChance", r.aiGuardChance);
    num("aiCounterChance", r.aiCounterChance);
    num("lungeTopSpeed", r.lungeTopSpeed);
    num("lungeAccel", r.lungeAccel);
    num("lungeBrake", r.lungeBrake);
    num("lungeStop", r.lungeStop);
    num("lungeCatchSpeed", r.lungeCatchSpeed);
    num("lungeMaxSpeed", r.lungeMaxSpeed);
    num("aiDropWindupBeyond", r.aiDropWindupBeyond);
    num("lungeFleeSpeed", r.lungeFleeSpeed);
    num("lungeRunSpeed", r.lungeRunSpeed);
    num("aiLungeCarryShare", r.aiLungeCarryShare);
    num("lungeChaseShare", r.lungeChaseShare);
    whole("aiLungeGapSteps", r.aiLungeGapSteps);
    num("advanceStep", r.advanceStep);
    r.plantedFootwork = def->flag("plantedFootwork", r.plantedFootwork);
    num("advanceShare", r.advanceShare);
    num("pushMaxBodySize", r.pushMaxBodySize);
    num("pushWeightMost", r.pushWeightMost);
    num("pushBigRatio", r.pushBigRatio);
    whole("shoveSteps", r.shoveSteps);
    num("thrustLunge", r.thrustLunge);
    num("thrustRoom", r.thrustRoom);
    num("thrustPushBase", r.thrustPushBase);
    num("thrustPushPerMetre", r.thrustPushPerMetre);
    num("thrustPushMax", r.thrustPushMax);
    num("thrustDragFrom", r.thrustDragFrom);
    whole("thrustDragSteps", r.thrustDragSteps);
    whole("thrustCooldownSteps", r.thrustCooldownSteps);
    num("moveArcHalfDegrees", r.moveArcHalfDegrees);
    num("executeRange", r.executeRange);
    num("executeFrontCos", r.executeFrontCos);
    num("executeMaxBodySize", r.executeMaxBodySize);
    r.executePlayerOnly = def->flag("executePlayerOnly", r.executePlayerOnly);
    num("executeStandOff", r.executeStandOff);
    num("executeMaxIn", r.executeMaxIn);
    num("executeMaxBack", r.executeMaxBack);
    num("executeVictimPull", r.executeVictimPull);
    whole("executeHoldSteps", r.executeHoldSteps);
    r.executeVictimClip = def->text("executeVictimClip", r.executeVictimClip);
    r.executeSevers = def->flag("executeSevers", r.executeSevers);
    r.executeRange = std::max(0.0f, r.executeRange);
    r.executeMaxIn = std::max(0.0f, r.executeMaxIn);
    r.executeMaxBack = std::max(0.0f, r.executeMaxBack);
    r.executeVictimPull = std::max(0.0f, r.executeVictimPull);
    r.executeHoldSteps = std::max(0, r.executeHoldSteps);
    r.advanceShare = std::clamp(r.advanceShare, 0.0f, 1.0f);
    r.shoveSteps = std::max(1, r.shoveSteps);
    r.thrustDragSteps = std::max(1, r.thrustDragSteps);
    r.lungeChaseShare = std::clamp(r.lungeChaseShare, 0.0f, 1.0f);
    r.staminaMax = std::max(1.0f, r.staminaMax);
    r.regenSeconds = std::max(0.05f, r.regenSeconds);
    r.chainShare = std::clamp(r.chainShare, 0.0f, 1.0f);
    r.cancelShare = std::clamp(r.cancelShare, 0.0f, 1.0f);
    for (float* share : {&r.moveWindup, &r.moveRecoveryFrom, &r.moveRecoveryTo, &r.moveCancelShare, &r.moveHeavy}) {
        *share = std::clamp(*share, 0.0f, 1.0f);
    }
    r.moveTurnDegrees = std::max(0.0f, r.moveTurnDegrees);
    r.leadMost = std::max(0.0f, r.leadMost);
    r.leadSpeed = std::max(0.0f, r.leadSpeed);
    r.leadCloser = std::clamp(r.leadCloser, 0.0f, 0.5f);
    r.chargeShare = std::clamp(r.chargeShare, 0.05f, 0.95f);
    for (size_t i = 0; i < kSoulsAttackKinds; ++i) {
        const std::string base = std::string("kinds.") + kSoulsKindNames[i] + ".";
        SoulsKind& k = r.kinds[i];
        k.stamina = static_cast<float>(def->number((base + "stamina").c_str(), k.stamina));
        k.damage = static_cast<float>(def->number((base + "damage").c_str(), k.damage));
        k.poise = static_cast<float>(def->number((base + "poise").c_str(), k.poise));
        k.speed = std::max(0.1f, static_cast<float>(def->number((base + "speed").c_str(), k.speed)));
        k.knockdown = def->flag((base + "knockdown").c_str(), k.knockdown);
        k.hyperArmor = def->flag((base + "hyperArmor").c_str(), k.hyperArmor);
        k.maxWarp = static_cast<float>(def->number((base + "maxWarp").c_str(), k.maxWarp));
        k.advance = std::max(0.0f, static_cast<float>(def->number((base + "advance").c_str(), k.advance)));
        k.push = std::max(0.0f, static_cast<float>(def->number((base + "push").c_str(), k.push)));
    }
    // Hit reactions by swing (sneed 2026-12-01).
    r.swingReactions = def->flag("swingReactions", r.swingReactions);
    whole("flinchStunSteps", r.flinchStunSteps);
    num("flinchFrontCos", r.flinchFrontCos);
    r.flinchStunSteps = std::max(0, r.flinchStunSteps);
    for (size_t i = 0; i < kSoulsSwings; ++i) {
        r.flinchClip[i] = def->text((std::string("flinchClip.") + kSoulsSwingNames[i]).c_str(), r.flinchClip[i]);
        r.staggerClip[i] = def->text((std::string("staggerClip.") + kSoulsSwingNames[i]).c_str(), r.staggerClip[i]);
    }
    for (size_t i = 0; i < kSoulsAttackKinds; ++i) {
        const SoulsAttack kind = static_cast<SoulsAttack>(i);
        SoulsSwing swing = SoulsSwing::Forehand;
        if (soulsHeavyChain(kind) || kind == SoulsAttack::GroundStab) {
            swing = SoulsSwing::Overhead;
        }
        if (kind == SoulsAttack::Thrust || kind == SoulsAttack::Riposte || kind == SoulsAttack::Backstab) {
            swing = SoulsSwing::Thrust;
        }
        soulsSwingFromName(def->text((std::string("kindSwings.") + kSoulsKindNames[i]).c_str(), ""), swing);
        r.kindSwing[i] = swing;
    }
    r.clipSwings.clear();
    for (const std::string& clip : def->keys("clipSwings")) {
        SoulsSwing swing = SoulsSwing::None;
        if (soulsSwingFromName(def->text(("clipSwings." + clip).c_str(), ""), swing)) {
            r.clipSwings.emplace_back(clip, swing);
        }
    }
    r.movesets.clear();
    for (const std::string& key : def->keys("movesets")) {
        const std::string base = "movesets." + key + ".";
        SoulsMoveset ms;
        ms.key = key;
        const std::string weapons = base + "weapons";
        for (size_t i = 0; i < def->count(weapons.c_str()); ++i) {
            ms.weapons.push_back(def->textAt(weapons.c_str(), i));
        }
        const std::string styles = base + "styles";
        for (size_t i = 0; i < def->count(styles.c_str()); ++i) {
            ms.styles.push_back(def->textAt(styles.c_str(), i));
        }
        ms.lungeClass = def->text((base + "lungeClass").c_str(), "");
        ms.speed = std::max(0.1f, static_cast<float>(def->number((base + "speed").c_str(), ms.speed)));
        ms.weaponPoise = static_cast<float>(def->number((base + "weaponPoise").c_str(), ms.weaponPoise));
        ms.lungeOnly = def->flag((base + "lungeOnly").c_str(), ms.lungeOnly);
        ms.unarmed = def->flag((base + "unarmed").c_str(), ms.unarmed);
        ms.playerStaysPut = def->flag((base + "playerStaysPut").c_str(), ms.playerStaysPut);
        ms.noCharge = def->flag((base + "noCharge").c_str(), ms.noCharge);
        ms.stringLength = std::max(0, static_cast<int>(def->number((base + "stringLength").c_str(), ms.stringLength)));
        ms.stringPauseSteps = std::max(0, static_cast<int>(def->number((base + "stringPauseSteps").c_str(), ms.stringPauseSteps)));
        ms.stringResetSteps = std::max(0, static_cast<int>(def->number((base + "stringResetSteps").c_str(), ms.stringResetSteps)));
        ms.lightAdvance = static_cast<float>(def->number((base + "lightAdvance").c_str(), ms.lightAdvance));
        ms.blowRoom = static_cast<float>(def->number((base + "blowRoom").c_str(), ms.blowRoom));
        ms.push = std::max(0.0f, static_cast<float>(def->number((base + "push").c_str(), ms.push)));
        ms.moveShare = std::clamp(static_cast<float>(def->number((base + "moveShare").c_str(), ms.moveShare)), 0.0f, 1.0f);
        ms.stringLastPush = std::max(0.0f, static_cast<float>(def->number((base + "stringLastPush").c_str(), ms.stringLastPush)));
        ms.lightSpeed = std::max(0.1f, static_cast<float>(def->number((base + "lightSpeed").c_str(), ms.lightSpeed)));
        ms.stringChainShare = std::min(1.0f, static_cast<float>(def->number((base + "stringChainShare").c_str(), ms.stringChainShare)));
        ms.stringBlendSteps = std::max(0, static_cast<int>(def->number((base + "stringBlendSteps").c_str(), ms.stringBlendSteps)));
        ms.heavyVsLight = std::max(0.0f, static_cast<float>(def->number((base + "heavyVsLight").c_str(), ms.heavyVsLight)));
        ms.stringLastDamage = std::max(0.0f, static_cast<float>(def->number((base + "stringLastDamage").c_str(), ms.stringLastDamage)));
        ms.heavyPace = std::max(0.0f, static_cast<float>(def->number((base + "heavyPace").c_str(), ms.heavyPace)));
        for (size_t i = 0; i < kSoulsAttackKinds; ++i) {
            const std::string clips = base + "clips." + kSoulsKindNames[i];
            for (size_t j = 0; j < def->count(clips.c_str()); ++j) {
                ms.clips[i].push_back(def->textAt(clips.c_str(), j));
            }
        }
        r.movesets.push_back(std::move(ms));
    }
}

// ---- Stamina and poise -----------------------------------------------------------------------

float MeleeSystem::stamina(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Stamina* s = reg.valid(pawn) ? reg.try_get<Stamina>(pawn) : nullptr;
    return s != nullptr ? s->value : souls_.staminaMax;
}

float MeleeSystem::staminaShare(Entity pawn) const {
    return std::clamp(stamina(pawn) / souls_.staminaMax, 0.0f, 1.0f);
}

bool MeleeSystem::spendStamina(Entity pawn, float points, StaminaUse use) {
    entt::registry& reg = things_.registry();
    if (!souls_.enabled || !reg.valid(pawn)) {
        return true;
    }
    Stamina* s = reg.try_get<Stamina>(pawn);
    if (s == nullptr) {
        s = &reg.emplace<Stamina>(pawn, Stamina{souls_.staminaMax, now()});
    }
    if (s->value <= 0.0f) {
        return false;
    }
    // Wooden and prosthetic limbs are hard work, mechanical and better ones save effort (artificial-limbs.md).
    points *= health_.limbStaminaFactor(pawn, use != StaminaUse::Legs, use != StaminaUse::Arms);
    s->value = std::max(0.0f, s->value - std::max(0.0f, points));
    s->lastUse = now();
    return true;
}

float MeleeSystem::bodySizeOf(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Thing* t = reg.valid(pawn) ? reg.try_get<Thing>(pawn) : nullptr;
    return t != nullptr && t->def.valid() ? static_cast<float>(defs_.get(t->def).number("race.baseBodySize", 1.0)) : 1.0f;
}

float MeleeSystem::bodyKg(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Thing* t = reg.valid(pawn) ? reg.try_get<Thing>(pawn) : nullptr;
    return t != nullptr && t->def.valid() ? bodyMassKg(defs_.get(t->def)) : 70.0f;
}

bool MeleeSystem::humanlike(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Thing* t = reg.valid(pawn) ? reg.try_get<Thing>(pawn) : nullptr;
    return t != nullptr && t->def.valid() && defs_.get(t->def).text("race.intelligence") == "Humanlike";
}

float MeleeSystem::poiseMax(Entity pawn) const {
    const float own = humanlike(pawn) ? souls_.personPoise : std::max(souls_.minPoise, souls_.poisePerBodySize * bodySizeOf(pawn));
    return own * combat_.talentFactor(pawn, "poise");
}

float MeleeSystem::poiseShare(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const PoiseMeter* p = reg.valid(pawn) ? reg.try_get<PoiseMeter>(pawn) : nullptr;
    if (p == nullptr || p->value < 0.0f || now() - p->lastHit > souls_.poiseRegenSteps) {
        return 1.0f;
    }
    return std::clamp(p->value / std::max(1.0f, poiseMax(pawn)), 0.0f, 1.0f);
}

// ---- Movesets and presses --------------------------------------------------------------------

const SoulsMoveset* MeleeSystem::movesetOf(Entity pawn) const {
    if (!souls_.enabled || !things_.registry().valid(pawn)) {
        return nullptr;
    }
    // Dual wielding (sneed 2026-12-08): its own moveset, whatever the two weapons.
    if (dualSet_ >= 0 && combat_.offhand(pawn) != kNoEntity) {
        return &souls_.movesets[static_cast<size_t>(dualSet_)];
    }
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon);
    if (set == nullptr || set->moveset < 0 || static_cast<size_t>(set->moveset) >= souls_.movesets.size()) {
        return nullptr;
    }
    return &souls_.movesets[static_cast<size_t>(set->moveset)];
}

bool MeleeSystem::hasMoveset(Entity pawn) const { return movesetOf(pawn) != nullptr; }

const SoulsMoveset* MeleeSystem::soulsSetFor(Entity pawn, SoulsAttack kind) const {
    // A running lunge and the thrust come from the weapon kind's lungeOnly set when the moveset has none of its own.
    const bool ownKind = kind == SoulsAttack::Running || kind == SoulsAttack::Thrust;
    if (const SoulsMoveset* ms = movesetOf(pawn); ms != nullptr && (!ownKind || ms->clips[soulsIndex(kind)].size() > 0)) {
        return ms;
    }
    if (!ownKind || !souls_.enabled || !things_.registry().valid(pawn)) {
        return nullptr;
    }
    if (dualLunge_ >= 0 && combat_.offhand(pawn) != kNoEntity) {
        return &souls_.movesets[static_cast<size_t>(dualLunge_)];  // the dual-wield lunge, whatever the two weapons
    }
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon);
    if (set == nullptr || set->lungeSet < 0 || static_cast<size_t>(set->lungeSet) >= souls_.movesets.size()) {
        return nullptr;
    }
    return &souls_.movesets[static_cast<size_t>(set->lungeSet)];
}

// The first measured clip an attack of `kind` would play (its combo's first; a lunge's only one).
const MotionClip* MeleeSystem::soulsFirstClip(Entity pawn, SoulsAttack kind) const {
    const SoulsMoveset* ms = soulsSetFor(pawn, kind);
    if (ms == nullptr) {
        return nullptr;
    }
    const std::vector<std::string>* list = &ms->clips[soulsIndex(kind)];
    if (list->empty()) {
        list = soulsHeavyChain(kind) ? &ms->clips[static_cast<size_t>(SoulsAttack::Heavy)] : &ms->clips[0];
    }
    if (list->empty()) {
        list = &ms->clips[0];
    }
    for (const std::string& name : *list) {
        const MotionClip* c = combat_.motion().clip(name);
        if (c != nullptr && c->hitSeconds > 0.0f) {
            return c;
        }
    }
    return nullptr;
}

bool MeleeSystem::hasLunge(Entity pawn) const {
    if (!souls_.enabled) {
        return false;
    }
    const SoulsMoveset* ms = soulsSetFor(pawn, SoulsAttack::Running);
    return ms != nullptr && (!ms->lungeOnly || !ms->clips[soulsIndex(SoulsAttack::Running)].empty());
}

bool MeleeSystem::hasThrust(Entity pawn) const {
    if (!souls_.enabled) {
        return false;
    }
    const SoulsMoveset* ms = soulsSetFor(pawn, SoulsAttack::Thrust);
    return ms != nullptr && !ms->clips[soulsIndex(SoulsAttack::Thrust)].empty();
}

float MeleeSystem::awaySpeed(Entity pawn, Entity target) const {
    const entt::registry& reg = things_.registry();
    if (!reg.valid(pawn) || !reg.valid(target) || things_.still(target) || !reg.all_of<Position>(pawn) || !reg.all_of<Position>(target)) {
        return 0.0f;
    }
    // A body driven away by the blow isn't fleeing. In particular the chase must not cut the very swing
    // that caused the recoil. A voluntary roll or backstep still counts.
    const BodyMotion* path = reg.try_get<BodyMotion>(target);
    if (path != nullptr) {
        const Melee* struck = reg.try_get<Melee>(target);
        const MotionClip* clip = combat_.motion().clip(path->clip);
        if ((clip != nullptr && (clip->name.starts_with("Motion_Stagger") || clip->name.starts_with("Motion_Flinch") ||
                                 clip->keepWhenDown)) ||
            (clip == nullptr && !combat_.rollLocked(target) && struck != nullptr && now() < struck->stunUntil)) {
            return 0.0f;
        }
    }
    const Mover* mv = reg.try_get<Mover>(target);
    if (mv == nullptr) {
        return 0.0f;
    }
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(target);
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    if (!(d > 1e-3f)) {
        return 0.0f;
    }
    return (mv->vx * dx + mv->vy * dy) / d * static_cast<float>(kStepsPerRealSecondAt1x);
}

bool MeleeSystem::runningPace(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Mover* mv = reg.valid(pawn) ? reg.try_get<Mover>(pawn) : nullptr;
    return mv != nullptr && std::sqrt(mv->vx * mv->vx + mv->vy * mv->vy) * static_cast<float>(kStepsPerRealSecondAt1x) >= souls_.lungeRunSpeed;
}

bool MeleeSystem::soulsStunned(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    return m != nullptr && now() < m->stunUntil;
}

bool MeleeSystem::counterOpen(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    return m != nullptr && now() < m->counterUntil;
}

bool MeleeSystem::charging(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    return m != nullptr && m->phase == MeleePhase::Windup && m->chargeSteps >= 0;
}

SoulsAttack MeleeSystem::attackKind(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    return m != nullptr && m->phase != MeleePhase::Ready ? m->kind : SoulsAttack::None;
}

bool MeleeSystem::exposed(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    return souls_.enabled && m != nullptr && now() < m->stunUntil && !m->guardStun && now() >= m->critImmuneUntil &&
           !reg.any_of<KnockedDown>(pawn) && !health_.incapacitated(pawn);
}

SoulsAttack MeleeSystem::criticalFor(Entity pawn, Entity target) const {
    const entt::registry& reg = things_.registry();
    const SoulsMoveset* ms = movesetOf(pawn);
    if (ms == nullptr || target == kNoEntity || target == pawn || !reg.valid(target) || !things_.spawned(target) ||
        !reg.all_of<Position, Posture>(target) || !reg.all_of<Position, Posture>(pawn)) {
        return SoulsAttack::None;
    }
    const Health* h = reg.try_get<Health>(target);
    if ((h != nullptr && h->dead) || health_.incapacitated(target)) {
        return SoulsAttack::None;  // downed or dead: the old finishers
    }
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(target);
    if (a.level != b.level) {
        return SoulsAttack::None;
    }
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    const float extra = std::max(0.0f, combat_.motion().bodyRadius(target) - kPawnRadius);
    const auto hasClip = [ms](SoulsAttack kind) { return !ms->clips[soulsIndex(kind)].empty(); };
    if (reg.all_of<KnockedDown>(target)) {
        return hasClip(SoulsAttack::GroundStab) && d <= souls_.criticalRange + extra ? SoulsAttack::GroundStab : SoulsAttack::None;
    }
    if (exposed(target) && hasClip(SoulsAttack::Riposte) && d <= souls_.criticalRange + extra) {
        return SoulsAttack::Riposte;
    }
    const Posture& vp = reg.get<Posture>(target);
    const float fl = std::sqrt(vp.facingX * vp.facingX + vp.facingY * vp.facingY);
    if (hasClip(SoulsAttack::Backstab) && d > 1e-3f && fl > 1e-3f && d <= souls_.backstabRange + extra &&
        bodySizeOf(target) < souls_.noKnockdownBodySize && (vp.facingX * dx + vp.facingY * dy) / (d * fl) < souls_.backstabCos) {
        return SoulsAttack::Backstab;
    }
    return SoulsAttack::None;
}

// The execution (sneed 2026-12-01, SoulsRules execute*): a press of `kind` at a standing foe in front whose blow would kill
// it (what its head or its torso has left is no more than the blow, armour not counted).
bool MeleeSystem::executionFor(Entity pawn, Entity target, bool player, SoulsAttack kind) const {
    const entt::registry& reg = things_.registry();
    if (!souls_.enabled || (souls_.executePlayerOnly && !player)) {
        return false;
    }
    if (kind != SoulsAttack::Light && kind != SoulsAttack::Heavy && kind != SoulsAttack::Running && kind != SoulsAttack::RunningHeavy &&
        kind != SoulsAttack::Roll && kind != SoulsAttack::GuardCounter) {
        return false;
    }
    const SoulsMoveset* ms = movesetOf(pawn);
    if (ms == nullptr || ms->clips[soulsIndex(SoulsAttack::Execution)].empty() || target == kNoEntity || target == pawn ||
        !reg.valid(target) || !things_.spawned(target) || !reg.all_of<Position, Posture>(target) || !reg.all_of<Position, Posture>(pawn) ||
        !health_.tracks(target)) {
        return false;
    }
    const Health& h = reg.get<Health>(target);
    if (h.dead || h.protagonist || health_.incapacitated(target) || reg.all_of<KnockedDown>(target) ||
        bodySizeOf(target) > souls_.executeMaxBodySize) {
        return false;
    }
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(target);
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    const float extra = std::max(0.0f, combat_.motion().bodyRadius(target) - kPawnRadius);
    if (a.level != b.level || d > souls_.executeRange + extra) {
        return false;
    }
    const Posture& facing = reg.get<Posture>(pawn);
    const float fl = std::sqrt(facing.facingX * facing.facingX + facing.facingY * facing.facingY);
    if (d > 1e-3f && fl > 1e-3f && (facing.facingX * dx + facing.facingY * dy) / (d * fl) < souls_.executeFrontCos) {
        return false;
    }
    // The blow it would strike: the blade soulsStart picks (the hardest-hitting sweeping tool), its weapon's quality and
    // stuff, the attacker's skill and traits and the kind's damage.
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon);
    if (set == nullptr || set->tools.empty()) {
        return false;
    }
    const Tool* tool = &set->tools.front();
    float best = -1.0f;
    for (const Tool& t : set->tools) {
        const float score = t.power + (arcSwing(t.damageType) ? 1000.0f : 0.0f);
        if (score > best) {
            best = score;
            tool = &t;
        }
    }
    const Gear* held = reg.try_get<Gear>(pawn);
    const float blow = tool->power * (weapon && held != nullptr ? combat_.meleeDamageFactor(held->weapon, tool->damageType) : 1.0f) *
                       swingDamage(pawn) * combat_.traitMeleeDamage(pawn) * souls_.kinds[soulsIndex(kind)].damage;
    float left = -1.0f;
    for (const char* box : {"head", "torso"}) {
        const int part = combat_.hitboxPart(target, box);
        const int zone = part >= 0 ? health_.partZone(target, part) : -1;
        if (zone < 0) {
            continue;
        }
        const float there = health_.zoneHealth(target, zone) * health_.partZoneHp(target, part);
        left = left < 0.0f ? there : std::min(left, there);
    }
    return left >= 0.0f && blow >= left;
}

bool MeleeSystem::executing(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    return m != nullptr && m->kind == SoulsAttack::Execution && m->phase != MeleePhase::Ready;
}

// A blow at a body on the ground (a downed enemy, a corpse before the player) keeps its low blows and finishers; one
// knocked down but still in the fight takes a ground stab when the moveset has one.
bool MeleeSystem::soulsLowTarget(Entity pawn, Entity target, bool player, float aimX, float aimY) const {
    const entt::registry& reg = things_.registry();
    if (target != kNoEntity) {
        if (!reg.valid(target)) {
            return false;
        }
        if (reg.all_of<KnockedDown>(target) && criticalFor(pawn, target) == SoulsAttack::GroundStab) {
            return false;
        }
        const Health* h = reg.try_get<Health>(target);
        const Posture* p = reg.try_get<Posture>(target);
        return (h != nullptr && h->dead) || health_.incapacitated(target) || (p != nullptr && p->stance == Stance::Prone);
    }
    return player && playerTarget(pawn, aimX, aimY) == kNoEntity && corpseAhead(pawn, aimX, aimY) != kNoEntity;
}

SoulsAttack MeleeSystem::soulsKindFor(Entity pawn, const Melee* m, const SoulsPress& press) const {
    const bool rolled = combat_.rollLocked(pawn) || (m != nullptr && m->rollEndsAt > 0 && now() <= m->rollEndsAt + souls_.rollAttackSteps);
    if (press.thrust) {
        return SoulsAttack::Thrust;
    }
    if (press.heavy) {
        if (m != nullptr && now() < m->counterUntil) {
            return SoulsAttack::GuardCounter;
        }
        if (press.jumping) {
            return SoulsAttack::JumpHeavy;
        }
        return press.running ? SoulsAttack::RunningHeavy : SoulsAttack::Heavy;
    }
    if (press.jumping) {
        return SoulsAttack::Jump;
    }
    if (rolled) {
        return SoulsAttack::Roll;
    }
    return press.running ? SoulsAttack::Running : SoulsAttack::Light;
}

float MeleeSystem::soulsCost(Entity attacker, const Melee& m) const {
    if (m.kind != SoulsAttack::None) {
        return souls_.kinds[soulsIndex(m.kind)].stamina;
    }
    if (humanlike(attacker)) {
        return m.weaponTool ? souls_.kinds[0].stamina : souls_.unarmedCost;
    }
    return souls_.animalCost;
}

bool MeleeSystem::soulsAttack(Entity pawn, Entity target, bool player, const SoulsPress& press, std::string* why) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    if (!things_.spawned(pawn)) {
        return fail("that is not a pawn on the map");
    }
    // A weapon kind still on the old swing has only its running lunge here (sneed 2026-11-28).
    const bool lungeOnly = movesetOf(pawn) == nullptr;
    // The thrust (sneed 2026-11-29): a weapon with none can't thrust (the press does nothing); a body on the ground gets
    // no thrust (the old low blows and finishers); a melee weapon is needed.
    if (press.thrust) {
        if (!souls_.enabled || !hasThrust(pawn)) {
            return fail("no thrust with this weapon");
        }
        if (soulsLowTarget(pawn, target, player, press.aimX, press.aimY)) {
            return attack(pawn, target, player, why, false, press.aimX, press.aimY);
        }
        if (const Melee* cool = reg.try_get<Melee>(pawn); cool != nullptr && now() < cool->thrustReadyAt) {
            return fail("the thrust isn't ready yet");
        }
    } else if (!souls_.enabled || (lungeOnly && !(press.running && !press.jumping && hasLunge(pawn))) ||
               soulsLowTarget(pawn, target, player, press.aimX, press.aimY)) {
        return attack(pawn, target, player, why, false, press.aimX, press.aimY);  // the old swing (it checks the rest)
    }
    if (!things_.spawned(pawn) || !reg.all_of<Posture, Mover>(pawn)) {
        return fail("that is not a pawn on the map");
    }
    if (!soulsAble(reg, pawn)) {
        return fail("that pawn can't fight (downed or dead)");
    }
    if (combat_.switching(pawn)) {
        return fail("switching weapons");
    }
    if (isDressing(reg, pawn)) {
        return fail("putting on armour");
    }
    if (const Shooter* s = reg.try_get<Shooter>(pawn); s != nullptr && (s->phase == ShotPhase::Aiming || s->phase == ShotPhase::Firing)) {
        return fail("busy shooting");
    }
    if (target != kNoEntity) {
        const Health* h = reg.valid(target) ? reg.try_get<Health>(target) : nullptr;
        if (target == pawn || !things_.spawned(target) || !reg.all_of<Posture>(target) || (h != nullptr && h->dead)) {
            return fail("the target isn't a living pawn on the map");
        }
    }
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    if (now() < m.stunUntil) {
        return fail("staggered");
    }
    SoulsAttack kind = soulsKindFor(pawn, &m, press);
    // A press at a foe that is open to it is a critical attack (Elden Ring: R1 near a stance-broken foe, or behind one).
    // sneed 2026-11-28: any open hit on a foe whose poise broke is the riposte (the impale); a backstab is a light press;
    // one knocked to the ground takes a stab whatever the press.
    if (target != kNoEntity && !press.jumping && !press.thrust) {
        const SoulsAttack crit = criticalFor(pawn, target);
        if (crit == SoulsAttack::GroundStab || crit == SoulsAttack::Riposte || (crit != SoulsAttack::None && !press.heavy)) {
            kind = crit;
        }
        // A blow that would kill a standing foe is the weapon's execution (sneed 2026-12-01).
        if (!lungeOnly && !soulsCriticalKind(kind) && executionFor(pawn, target, player, kind)) {
            kind = SoulsAttack::Execution;
        }
    }
    if (lungeOnly) {
        if (kind == SoulsAttack::RunningHeavy) {
            kind = SoulsAttack::Running;  // its lunge is its only running attack
        }
        if (kind != SoulsAttack::Running && kind != SoulsAttack::Thrust) {
            return attack(pawn, target, player, why, false, press.aimX, press.aimY);
        }
    }
    // In reach: a lunging kind reaches as far as it may be carried in. The player swings anyway (Elden Ring): at nobody,
    // straight ahead, when the target is too far.
    if (target != kNoEntity) {
        const Position& a = reg.get<Position>(pawn);
        const Position& b = reg.get<Position>(target);
        const float d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
        // A lunging kind's clip (a running heavy's leap) carries the body on by its own step.
        float clipStep = 0.0f;
        float lungeCarry = 0.0f;
        if (const MotionClip* c = soulsFirstClip(pawn, kind); c != nullptr) {
            clipStep = std::max(0.0f, combat_.motion().forwardAt(c->def, c->hitSeconds)) * combat_.motion().sizeScale(pawn);
            if (kind == SoulsAttack::Running) {
                // A running lunge is carried on through its wind-up (soulsLungeCarry): it reaches as far as that takes it.
                lungeCarry = souls_.lungeTopSpeed * souls_.aiLungeCarryShare * soulsWindupSeconds(pawn, kind, *c);
            }
        }
        if (kind == SoulsAttack::Thrust) {
            lungeCarry = std::max(0.0f, souls_.thrustLunge - clipStep);  // the thrust's lunge reaches this far
        } else {
            float steps = souls_.kinds[soulsIndex(kind)].advance;
            if (const SoulsMoveset* lm = kind == SoulsAttack::Light ? soulsSetFor(pawn, kind) : nullptr; lm != nullptr && lm->lightAdvance >= 0.0f) {
                steps = lm->lightAdvance;  // a moveset's own light footwork (the two-handers' long lunging steps)
            }
            lungeCarry += steps * souls_.advanceStep;  // and every attack's own step
        }
        float reachTo = std::max(engageDistance(pawn, target), reach(pawn) + clipStep) + rules_.reachSlack + lungeCarry +
                        souls_.kinds[soulsIndex(kind)].maxWarp + (player ? rules_.playerReachSlack : 0.0f);
        if (kind == SoulsAttack::Execution) {
            reachTo = std::max(reachTo, souls_.executeRange + std::max(0.0f, combat_.motion().bodyRadius(target) - kPawnRadius));
        }
        if (a.level != b.level || d > reachTo) {
            if (!player) {
                return fail("the target is out of reach");
            }
            target = kNoEntity;
        }
    }
    // Too early (sneed 2026-11-28: time the attacks, don't spam): a press during the wind-up is dropped and the attack
    // under way won't chain.
    if (souls_.earlyPressBreaksChain && player && m.kind != SoulsAttack::None && m.phase == MeleePhase::Windup && m.finisher == 0) {
        m.mistimed = true;
        m.buffered = SoulsAttack::None;
        m.bufferedTarget = kNoEntity;
        m.bufferedHold = false;
        return true;
    }
    // Mid-roll, or mid-attack before its combo opens: kept, it plays as soon as it can (Elden Ring's input buffer).
    const bool chainOpen = m.kind != SoulsAttack::None && m.phase == MeleePhase::Recovery && !m.mistimed && now() >= m.attackAfter &&
                           !soulsStringEnds(pawn, m) &&
                           m.recoverySteps - m.stepsLeft >= soulsChainAt(pawn, m);
    if (m.mistimed && m.kind != SoulsAttack::None && m.phase == MeleePhase::Recovery && m.finisher == 0) {
        return true;  // the chain was broken by a press too early: this one is dropped too, the recovery plays out
    }
    if (combat_.rollLocked(pawn) || now() < m.openUntil || now() < m.attackAfter ||
        (m.kind != SoulsAttack::None && m.phase != MeleePhase::Ready && m.finisher == 0 && !chainOpen)) {
        m.buffered = kind;
        m.bufferedTarget = target;
        m.bufferedHold = press.hold;
        m.bufferedTurnX = press.aimX;
        m.bufferedTurnY = press.aimY;
        m.player = player;  // whose press it is: the player's swings at nobody too, also as the first blow after a roll
        return true;
    }
    if (m.phase != MeleePhase::Ready && !chainOpen) {
        return fail("not ready to swing yet");
    }
    if (stamina(pawn) <= 0.0f) {
        return fail("out of stamina");
    }
    return soulsStart(pawn, target, player, kind, press.hold, why, press.aimX, press.aimY);
}

bool MeleeSystem::soulsRelease(Entity pawn) {
    entt::registry& reg = things_.registry();
    Melee* m = reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    if (m == nullptr) {
        return false;
    }
    m->holding = false;
    m->bufferedHold = false;
    return true;
}

// Starts an attack of `kind`: its clip (the next of its combo), timed so the blow lands when the clip's does, played
// on the whole body (the feet go where the clip takes them, not where the keys say), the attacker turned to its target
// and carried in or back to stand right for the blow.
bool MeleeSystem::soulsStart(Entity pawn, Entity target, bool player, SoulsAttack kind, bool hold, std::string* why,
                             float aimX, float aimY) {
    entt::registry& reg = things_.registry();
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    // A press kept for later (the input buffer) may have been an execution whose victim is no longer right for one.
    if (kind == SoulsAttack::Execution && !executionFor(pawn, target, player, SoulsAttack::Heavy)) {
        kind = SoulsAttack::Light;
    }
    bool weapon = false;
    const ToolSet* set = toolsOf(pawn, weapon);
    const SoulsMoveset* ms = soulsSetFor(pawn, kind);
    if (set == nullptr || ms == nullptr || set->tools.empty()) {
        return fail("that pawn has nothing to fight with");
    }
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    const size_t k = soulsIndex(kind);
    // The combo: the next blow of the chain if the last attack was of it and isn't long over.
    const bool heavyChain = soulsHeavyChain(kind);
    const bool continuing = m.kind != SoulsAttack::None && soulsHeavyChain(m.kind) == heavyChain &&
                            (m.phase != MeleePhase::Ready || now() - m.endedAt <= souls_.comboResetSteps);
    const std::vector<std::string>* list = &ms->clips[k];
    if (list->empty()) {
        list = heavyChain ? &ms->clips[static_cast<size_t>(SoulsAttack::Heavy)] : &ms->clips[0];
    }
    if (list->empty()) {
        list = &ms->clips[0];
    }
    unsigned combo = 0;
    // Light strings (sneed 2026-12-01): blows of stringLength, the next string after a pause, back to the first after a
    // while with no light blow.
    const bool strings = kind == SoulsAttack::Light && ms->stringLength > 0 && list == &ms->clips[0] && !list->empty();
    if (strings) {
        const int len = ms->stringLength;
        const int n = static_cast<int>(list->size());
        const int count = std::max(1, n / len);
        const int last = m.lightCombo;
        if (continuing && m.kind == SoulsAttack::Light && last >= 0 && (last + 1) % len != 0 && last + 1 < n) {
            combo = static_cast<unsigned>(last + 1);
        } else {
            const bool recent = last >= 0 && now() - m.lightAt <= static_cast<int64_t>(ms->stringResetSteps);
            combo = static_cast<unsigned>(recent ? ((last / len + 1) % count) * len : 0);
            ++strings_;
        }
    } else if ((kind == SoulsAttack::Light || kind == SoulsAttack::Heavy) && continuing && !list->empty()) {
        combo = (static_cast<unsigned>(m.combo) + 1u) % static_cast<unsigned>(list->size());
    }
    const BodyMotionSystem& motion = combat_.motion();
    const MotionClip* clip = nullptr;
    if (kind == SoulsAttack::Execution && target != kNoEntity) {
        // Of the execution clips, the one whose blow lands nearest the stand-off from where the victim is (a spinning
        // blow from further off, an overhead one close in).
        const Position& a = reg.get<Position>(pawn);
        const Position& b = reg.get<Position>(target);
        const float d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
        const float want = souls_.executeStandOff + std::max(0.0f, motion.bodyRadius(target) - kPawnRadius);
        float bestMiss = 1e9f;
        for (const std::string& name : *list) {
            const MotionClip* c = motion.clip(name);
            if (c == nullptr || !(c->hitSeconds > 0.0f)) {
                continue;
            }
            const float miss = std::fabs(d - std::max(0.0f, motion.forwardAt(c->def, c->hitSeconds)) * motion.sizeScale(pawn) - want);
            if (miss < bestMiss) {
                bestMiss = miss;
                clip = c;
            }
        }
    }
    for (size_t i = 0; i < list->size() && clip == nullptr; ++i) {
        const MotionClip* c = motion.clip((*list)[(combo + i) % list->size()]);
        if (c != nullptr && c->hitSeconds > 0.0f) {
            clip = c;
        }
    }
    if (clip == nullptr && !set->attackClips.empty()) {
        clip = motion.clip(set->attackClips.front());  // the moveset's clips aren't measured yet: the style's own
    }
    const SoulsKind& rule = souls_.kinds[k];
    if (!spendStamina(pawn, rule.stamina, StaminaUse::Arms)) {
        return fail("out of stamina");
    }
    // Dual wielding (sneed 2026-12-08): a string's middle blow is the left hand's, struck with the off-hand weapon (the
    // first is the right's, the last both at once).
    const ToolSet* blowSet = set;
    bool offhandBlow = false;
    if (strings && weapon && ms->stringLength >= 3 && combo % static_cast<unsigned>(ms->stringLength) == 1u) {
        if (const Entity off = combat_.offhand(pawn); off != kNoEntity) {
            const DefId offDef = reg.get<Thing>(off).def;
            if (offDef.value < tools_.size() && !tools_[offDef.value].tools.empty()) {
                blowSet = &tools_[offDef.value];
                offhandBlow = true;
            }
        }
    }
    // The blade: the hardest-hitting sweeping tool (a sword's edge), else the hardest-hitting.
    uint8_t toolIndex = 0;
    float best = -1.0f;
    for (size_t i = 0; i < blowSet->tools.size(); ++i) {
        const float score = blowSet->tools[i].power + (arcSwing(blowSet->tools[i].damageType) ? 1000.0f : 0.0f);
        if (score > best) {
            best = score;
            toolIndex = static_cast<uint8_t>(i);
        }
    }
    if (kind == SoulsAttack::Thrust) {
        toolIndex = impaleTool(*blowSet);  // the thrust goes in with the point (its stab, else the hardest-hitting)
    }
    // Pace: the clip's own, times the kind's and the moveset's speed, slowed by armour and quickened by skill.
    const float lightPace = kind == SoulsAttack::Light ? ms->lightSpeed : 1.0f;
    float pace = rule.speed * ms->speed * lightPace;
    const float hitSeconds = clip != nullptr && clip->hitSeconds > 0.0f ? clip->hitSeconds : 0.5f;
    const float clipSeconds = clip != nullptr ? std::max(clip->seconds, hitSeconds + 0.1f) : 1.0f;
    if (kind == SoulsAttack::Heavy && ms->heavyVsLight > 0.0f && clip != nullptr) {
        // sneed 2026-12-02: a strong attack takes twice as long as a quick one: the clip at the pace that makes it last
        // heavyVsLight times the moveset's average light blow.
        if (const float light = soulsLightSeconds(*ms); light > 0.0f) {
            pace = clipSeconds / (ms->heavyVsLight * light);
        }
    }
    if (kind == SoulsAttack::Heavy && ms->heavyPace > 0.0f) {
        pace = ms->heavyPace;  // a heavy timed in real seconds (sneed 2026-12-09)
    }
    const float factor = combat_.attackTimeFactor(pawn) / swingSpeed(pawn) / std::max(0.1f, pace);
    int windup = std::max(3, static_cast<int>(std::lround(hitSeconds * 30.0f * factor)));
    // A string's next blow whose clip doesn't carry on from the last one's end flows into it over stringBlendSteps more
    // of wind-up (sneed 2026-12-02: the move into the next strike takes time).
    if (strings && clip != nullptr && ms->stringBlendSteps > 0 && combo % static_cast<unsigned>(std::max(1, ms->stringLength)) != 0 &&
        combo > 0 && combo - 1 < list->size()) {
        const MotionClip* before = motion.clip((*list)[combo - 1]);
        const bool carriesOn = before != nullptr && !before->anim.empty() && before->anim == clip->anim &&
                               std::fabs(before->from + before->seconds - clip->from) < 0.05f;
        if (!carriesOn) {
            windup += ms->stringBlendSteps;
            ++stringBlends_;
        }
    }
    // Where the player clicked (sneed 2026-12-27): a turn right round gets the steps it needs before the line is fixed. The
    // critical blows keep their own places.
    const bool aimed = player && (aimX != 0.0f || aimY != 0.0f) && m.focus == kNoEntity && !soulsCriticalKind(kind);
    if (aimed) {
        windup = std::max(windup, aimedWindup(pawn, target, aimX, aimY));
    }
    m.turnX = aimed ? aimX : 0.0f;
    m.turnY = aimed ? aimY : 0.0f;
    const int recovery = std::max(4, static_cast<int>(std::lround((clipSeconds - hitSeconds) * 30.0f * factor)));
    // A running lunge keeps the pace it ran at (sneed 2026-11-28: "they don't stop running"): soulsLungeCarry eases it.
    m.lungeSpeed = 0.0f;
    if (kind == SoulsAttack::Running) {
        ++lunges_;
        if (const Mover* mv = reg.try_get<Mover>(pawn)) {
            m.lungeSpeed = std::min(std::sqrt(mv->vx * mv->vx + mv->vy * mv->vy), soulsLungeTop(pawn, target) / static_cast<float>(kStepsPerRealSecondAt1x));
        }
    }
    if (kind == SoulsAttack::Thrust) {
        ++thrusts_;
        m.thrustReadyAt = now() + souls_.thrustCooldownSteps;  // hidden for now (sneed 2026-11-29: 2 s)
    }
    combat_.motion().stop(pawn);  // the last blow's clip (a combo goes straight on)
    m.phase = MeleePhase::Windup;
    m.stepsLeft = windup;
    m.windupSteps = windup;
    m.recoverySteps = recovery;
    m.target = target;
    m.tool = toolIndex;
    m.weaponTool = weapon;
    m.offhandBlow = offhandBlow;
    m.player = player;
    m.committed = false;
    m.low = false;
    m.finisher = 0;
    m.finisherSteps = 0;
    m.kind = kind;
    m.combo = static_cast<uint8_t>(combo);
    if (strings) {
        m.lightCombo = static_cast<int>(combo);
        m.lightAt = now();
    }
    m.buffered = SoulsAttack::None;
    m.bufferedTarget = kNoEntity;
    m.bufferedHold = false;
    m.mistimed = false;
    m.holding = hold && kind == SoulsAttack::Heavy && !ms->noCharge;  // the zeushammer's heavy never hangs in the air
    m.chargeSteps = -1;
    m.aiChargeFor = 0;
    m.counterUntil = 0;
    m.guardStun = false;
    m.footworkUntil = 0;
    m.advanceLeft = 0.0f;
    m.advanceSteps = 0;
    m.leadUsed = 0.0f;
    if (const Position* at = reg.try_get<Position>(pawn)) {
        m.startX = at->x;
        m.startY = at->y;
    }
    m.blockUntil = std::min(m.blockUntil, now());  // a weapon's guard drops to swing
    m.seed = splitMix64(seed_ ^ (static_cast<uint64_t>(now()) << 20) ^ (uint64_t{entt::to_integral(pawn)} * 0x9E3779B97F4A7C15ULL) ^
                        (static_cast<uint64_t>(k) << 8));
    reg.remove<Blocking>(pawn);  // a shield comes down to attack
    if (Mover* mover = reg.try_get<Mover>(pawn)) {
        mover->vx = 0.0f;
        mover->vy = 0.0f;
    }
    ++swings_;
    if (target != kNoEntity) {
        m.engagedAt = now();
        const Position& to = reg.get<Position>(target);
        if (!aimed) {
            face(pawn, to.x, to.y);
        }
        if (kind == SoulsAttack::Riposte) {
            ++ripostes_;
            // The impale goes in from the front: the reeling victim turns to meet it (PC 2026-11-28: it stood side on and
            // the blade went past it).
            const Position& from = reg.get<Position>(pawn);
            face(target, from.x, from.y);
        }
        if (kind == SoulsAttack::Riposte || kind == SoulsAttack::Backstab) {
            // Caught (Elden Ring's critical lock): the victim can't guard, roll or strike back until it is thrown down.
            soulsInterrupt(target, windup + souls_.criticalHoldSteps, true);
            combat_.motion().stop(target);  // stay where caught, even halfway through a moving stagger
        } else if (kind == SoulsAttack::Execution) {
            // sneed 2026-12-01: "both pawns get locked in an animation". The victim turns to meet it, stunned where it
            // stands (dazed, swaying) through the wind-up and a little after, nothing else walking or turning it.
            ++executions_;
            const Position& from = reg.get<Position>(pawn);
            face(target, from.x, from.y);
            soulsInterrupt(target, windup + souls_.executeHoldSteps, true);
            if (Mover* held = reg.try_get<Mover>(target)) {
                held->path.clear();
                held->vx = 0.0f;
                held->vy = 0.0f;
            }
            const DefId dazed = combat_.motion().clipId(souls_.executeVictimClip);
            if (dazed.valid() && combat_.motion().hasClips(target)) {
                const Posture& vp = reg.get<Posture>(target);
                combat_.motion().play(target, dazed, vp.facingX, vp.facingY, 0, true);
                combat_.motion().setLayers(target, false, false);
            }
        } else if (!soulsCriticalKind(kind)) {
            prepareDefense(target, pawn, windup, m.seed);
        }
    }
    if (clip != nullptr && combat_.motion().hasClips(pawn)) {
        const Posture& posture = reg.get<Posture>(pawn);
        combat_.motion().playTimed(pawn, clip->def, hitSeconds, windup, posture.facingX, posture.facingY, false);
        // The whole body: no walking under a sword blow; or, the player's grounded attack with a moveset that stays put,
        // the clip where the body stands and the feet the player's (walking hands it to the upper body).
        const bool staysPut = player && ms->playerStaysPut && soulsGroundedKind(kind);
        combat_.motion().setLayers(pawn, false, staysPut);
        // Footwork into the blow (sneed 2026-11-29: "all melee attacks now advance you forward; every light attack is a
        // step forward, a strong attack is two"; the thrust a quick lunge): the clip's own feet step and the rest of the
        // distance is carried over it, step by step (soulsAdvanceCarry), never into a standing body's room or a wall.
        const bool thrust = kind == SoulsAttack::Thrust;
        const float advanceSteps = kind == SoulsAttack::Light && ms->lightAdvance >= 0.0f ? ms->lightAdvance : rule.advance;
        const float advance = thrust ? souls_.thrustLunge : advanceSteps * souls_.advanceStep;
        // (Bare fists step in at a foe only: punching the air they stay where they are, sneed 2026-12-14 on the jab.)
        const bool advances = !staysPut && advance > 0.0f && !(ms->unarmed && target == kNoEntity);
        if (advances) {
            // A swing at nothing right before a wall or a trunk (chopping at a tree) doesn't step into it.
            const Position& a = reg.get<Position>(pawn);
            const Posture& facing = reg.get<Posture>(pawn);
            const float ahead = std::max(0.6f, reach(pawn) * 0.8f);
            const bool blockedAhead = target == kNoEntity && !motion.fits(pawn, a.x + (aimed ? aimX : facing.facingX) * ahead,
                                                                                a.y + (aimed ? aimY : facing.facingY) * ahead, a.level);
            if (!blockedAhead) {
                // A two-handed string's light blow lunges into the blow like the thrust (sneed 2026-12-01, Witcher 3's fast
                // attack): the whole step is in by the hit, so the next blow of a string reaches a body the last one drove back.
                const bool intoBlow = thrust || (kind == SoulsAttack::Light && ms->lightAdvance >= 0.0f);
                const int carrySteps = intoBlow ? windup : windup + static_cast<int>(std::lround(static_cast<float>(recovery) * souls_.advanceShare));
                // What the clip's own feet cover by its end (some clips step in and back out again): the rest is carried.
                const float own = std::max(0.0f, motion.forwardAt(clip->def, intoBlow ? hitSeconds : clipSeconds)) * motion.sizeScale(pawn);
                m.advanceLeft = std::max(0.0f, advance - own);
                m.advanceSteps = std::max(1, carrySteps);
                combat_.motion().shiftClip(pawn, 0.0f, 1);  // the carry is laid on step by step, from this step
                // The short jab and spear thrust have no leap to carry the lunge. The travelling leap clips
                // keep their airborne legs, then hand over on the ground if there is a drag.
                if (!souls_.plantedFootwork && thrust && own < souls_.advanceStep && m.advanceLeft > 0.0f) {
                    combat_.motion().setLayers(pawn, true, false);
                }
            }
        }
        if (target != kNoEntity && !staysPut && !advances) {
            // Line up the blow (Elden Ring's tracking): stand idealInset inside the reach when it lands.
            const Position& a = reg.get<Position>(pawn);
            const Position& b = reg.get<Position>(target);
            const float d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
            const float clipStep = std::max(0.0f, motion.forwardAt(clip->def, hitSeconds)) * motion.sizeScale(pawn);
            const float bodyExtra = std::max(0.0f, motion.bodyRadius(target) - kPawnRadius);
            float ideal = std::max(0.55f, reach(pawn) - souls_.idealInset) + bodyExtra;
            if (reg.all_of<Blocking>(target)) {
                ideal = std::max(ideal, souls_.shieldRoom + bodyExtra);  // not into a raised shield (the shield's room)
            }
            if (kind == SoulsAttack::Riposte) {
                ideal = souls_.impaleStandOff + bodyExtra;  // in close: the blade goes all the way through
            }
            if (kind != SoulsAttack::GroundStab && kind != SoulsAttack::Execution && clip->handsAhead > 0.0f) {
                // Never nearer than its blow's room (melee-feet.md): a run-through goes in up to the hilt, not the fists.
                const bool runThrough = soulsCriticalKind(kind) &&
                    std::any_of(souls_.clipSwings.begin(), souls_.clipSwings.end(), [&](const auto& named) {
                        return named.first == clip->name && named.second == SoulsSwing::Thrust;
                    });
                const float beyond = runThrough ? 0.1f : ms->blowRoom >= 0.0f ? ms->blowRoom : souls_.blowRoom;
                ideal = std::max(ideal, clip->handsAhead * motion.sizeScale(pawn) + beyond + bodyExtra);
            }
            float shift = std::clamp(d - clipStep - ideal, -souls_.warpBack, rule.maxWarp);
            if (kind == SoulsAttack::Execution) {
                // The executioner is carried in or back to stand at the stand-off at the blow; what is left over the
                // victim makes up by stumbling toward it (or back), so the blow meets the head.
                const float want = d - clipStep - (souls_.executeStandOff + bodyExtra);
                shift = std::clamp(want, -souls_.executeMaxBack, souls_.executeMaxIn);
                const float rest = std::clamp(want - shift, -souls_.executeVictimPull, souls_.executeVictimPull);
                if (std::fabs(rest) > 0.02f && combat_.motion().moving(target)) {
                    combat_.motion().shiftClip(target, rest, 0.0f, std::max(3, windup * 2 / 3), !souls_.plantedFootwork);
                }
            }
            // Over most of the wind-up, so the carry is a lean into the blow, not a glide (sneed 2026-11-28: "moves weird").
            int steps = std::max(3, windup * 5 / 6);
            if (m.holding) {
                steps = std::min(steps, std::max(2, static_cast<int>(std::lround(static_cast<float>(windup) * souls_.chargeShare)) - 1));
            }
            if (kind != SoulsAttack::Running && std::fabs(shift) > 0.02f) {
                // A correction on the ground big enough to read as a glide (over 15 cm) is walked: the legs take the
                // alignment steps under the wind-up. Jumping blows keep their own airborne arc.
                const bool grounded = kind != SoulsAttack::Jump && kind != SoulsAttack::JumpHeavy && kind != SoulsAttack::RunningHeavy;
                combat_.motion().shiftClip(pawn, shift, 0.0f, steps, !souls_.plantedFootwork && grounded && std::fabs(shift) > 0.15f);
            }
        }
        if (kind == SoulsAttack::Running) {
            combat_.motion().shiftClip(pawn, 0.0f, 1);  // the carry is laid on step by step (soulsLungeCarry, from this step)
        }
    }
    if (events_ != nullptr) {
        Event e;
        e.type = EventType::MeleeSwing;
        e.thing = pawn;
        e.target = target;
        e.def = weapon ? reg.get<Thing>(reg.get<Gear>(pawn).weapon).def : reg.get<Thing>(pawn).def;
        e.amount = static_cast<float>(windup);
        e.message = set->tools[toolIndex].label;
        e.count = kind == SoulsAttack::Execution ? 2 : heavyChain ? 1 : 0;
        e.cell = cellOf(reg.get<Position>(pawn));
        events_->push_back(std::move(e));
    }
    return true;
}

// ---- Rolls, guards, canceling -----------------------------------------------------------------

// The attack under way is the last blow of its light string (sneed 2026-12-01: strings of three with a delay between):
// it doesn't chain, and the pause follows it.
bool MeleeSystem::soulsStringEnds(Entity pawn, const Melee& m) const {
    if (m.kind != SoulsAttack::Light || m.lightCombo < 0) {
        return false;
    }
    const SoulsMoveset* ms = soulsSetFor(pawn, SoulsAttack::Light);
    if (ms == nullptr || ms->stringLength <= 0 || ms->clips[0].empty()) {
        return false;
    }
    return (m.lightCombo + 1) % ms->stringLength == 0 || m.lightCombo + 1 >= static_cast<int>(ms->clips[0].size());
}

// A moveset's average light blow, seconds at its light pace (the clips as measured, before armour or skill).
float MeleeSystem::soulsLightSeconds(const SoulsMoveset& ms) const {
    const BodyMotionSystem& motion = combat_.motion();
    float sum = 0.0f;
    int n = 0;
    for (const std::string& name : ms.clips[0]) {
        if (const MotionClip* c = motion.clip(name); c != nullptr && c->seconds > 0.0f) {
            sum += c->seconds;
            ++n;
        }
    }
    const float pace = souls_.kinds[0].speed * ms.speed * ms.lightSpeed;
    return n > 0 && pace > 0.0f ? sum / static_cast<float>(n) / pace : 0.0f;
}

// Steps into the attack's recovery from which the next blow of its combo may start: SoulsRules chainShare of it, or a
// light string's own stringChainShare (1: the last step, once the follow-through has played out).
int MeleeSystem::soulsChainAt(Entity pawn, const Melee& m) const {
    float share = souls_.chainShare;
    if (m.kind == SoulsAttack::Light && m.lightCombo >= 0) {
        if (const SoulsMoveset* ms = soulsSetFor(pawn, SoulsAttack::Light); ms != nullptr && ms->stringLength > 0 && ms->stringChainShare >= 0.0f) {
            share = ms->stringChainShare;
        }
    }
    const int at = static_cast<int>(std::lround(static_cast<float>(m.recoverySteps) * share));
    return std::min(at, std::max(0, m.recoverySteps - 1));
}

void MeleeSystem::soulsEnd(Entity pawn, Melee& m) {
    m.phase = MeleePhase::Ready;
    m.stepsLeft = 0;
    m.endedAt = now();
    m.holding = false;
    m.chargeSteps = -1;
    m.buffered = SoulsAttack::None;
    combat_.motion().stop(pawn);
    // Out of a running lunge the run goes on at the pace the lunge kept (sneed 2026-12-02: no stop before the chase picks
    // up again): the walk starts from it instead of from a stand.
    entt::registry& reg = things_.registry();
    if (m.kind == SoulsAttack::Running && !m.player && m.lungeSpeed > 1e-4f && !reg.all_of<PlayerControl>(pawn)) {
        Mover* mv = reg.try_get<Mover>(pawn);
        const Posture* posture = reg.try_get<Posture>(pawn);
        if (mv != nullptr && posture != nullptr) {
            mv->vx = posture->facingX * m.lungeSpeed;
            mv->vy = posture->facingY * m.lungeSpeed;
        }
    }
}

bool MeleeSystem::soulsRollGate(Entity pawn, std::string* why) {
    entt::registry& reg = things_.registry();
    if (!souls_.enabled) {
        return true;
    }
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    Melee* m = reg.try_get<Melee>(pawn);
    if (m != nullptr) {
        if (now() < m->stunUntil) {
            return fail("staggered");
        }
        if (now() < m->openUntil) {
            return fail("recovering from the attack");
        }
        if (m->kind != SoulsAttack::None && m->phase == MeleePhase::Windup) {
            return fail("mid-attack");
        }
        if (m->kind != SoulsAttack::None && m->phase == MeleePhase::Recovery) {
            if (m->recoverySteps - m->stepsLeft < static_cast<int>(std::lround(static_cast<float>(m->recoverySteps) * soulsCancelShare(pawn, *m)))) {
                return fail("mid-attack");
            }
        }
    }
    if (stamina(pawn) <= 0.0f) {
        return fail("out of stamina");
    }
    if (m != nullptr && m->kind != SoulsAttack::None && m->phase == MeleePhase::Recovery) {
        soulsEnd(pawn, *m);
    }
    spendStamina(pawn, souls_.rollCost);
    reg.get_or_emplace<Melee>(pawn).rollEndsAt = now() + combat_.rollTotalSteps();
    return true;
}

bool MeleeSystem::soulsGuardGate(Entity pawn, std::string* why) {
    entt::registry& reg = things_.registry();
    if (!souls_.enabled) {
        return true;
    }
    const auto fail = [why](const char* message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    Melee* m = reg.try_get<Melee>(pawn);
    if (m == nullptr) {
        return true;
    }
    if (now() < m->stunUntil && !m->guardStun) {
        return fail("staggered");
    }
    if (now() < m->openUntil) {
        return fail("recovering from the attack");
    }
    if (m->kind != SoulsAttack::None && m->phase == MeleePhase::Windup) {
        return fail("mid-attack");
    }
    if (m->kind != SoulsAttack::None && m->phase == MeleePhase::Recovery) {
        if (m->recoverySteps - m->stepsLeft < static_cast<int>(std::lround(static_cast<float>(m->recoverySteps) * soulsCancelShare(pawn, *m)))) {
            return fail("mid-attack");
        }
        soulsEnd(pawn, *m);
    }
    return true;
}

bool MeleeSystem::soulsCancel(Entity pawn) {
    entt::registry& reg = things_.registry();
    Melee* m = souls_.enabled && reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    if (m == nullptr || m->kind == SoulsAttack::None || m->phase != MeleePhase::Recovery) {
        return false;
    }
    if (m->recoverySteps - m->stepsLeft < static_cast<int>(std::lround(static_cast<float>(m->recoverySteps) * soulsCancelShare(pawn, *m)))) {
        return false;
    }
    if (m->buffered != SoulsAttack::None) {
        return false;  // a press is waiting: the combo goes on
    }
    soulsEnd(pawn, *m);
    m->openUntil = now() + souls_.openingSteps;  // walking out of it still leaves the opening (sneed 2026-11-28)
    return true;
}

// Stops what the pawn is doing for `steps`: its attack (wind-up or recovery), a held charge, a waiting press, and (with
// `dropGuard`) its raised shield or weapon.
void MeleeSystem::soulsInterrupt(Entity pawn, int steps, bool dropGuard) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(pawn)) {
        return;
    }
    Melee& m = reg.get_or_emplace<Melee>(pawn);
    if (m.kind == SoulsAttack::Execution && m.phase != MeleePhase::Ready) {
        return;  // an execution plays out whatever else lands meanwhile (Space Marine style)
    }
    if (m.finisher == 0 && (m.phase == MeleePhase::Windup || (m.phase == MeleePhase::Recovery && m.kind != SoulsAttack::None))) {
        m.phase = steps > 0 ? MeleePhase::Recovery : MeleePhase::Ready;
        m.stepsLeft = std::max(0, steps);
        m.recoverySteps = std::max(0, steps);
        m.kind = SoulsAttack::None;
        m.endedAt = now();
    }
    m.buffered = SoulsAttack::None;
    m.holding = false;
    m.chargeSteps = -1;
    m.aiChain = 0;
    m.defense = MeleeDefense::None;
    // A cancelled blow must not keep carrying the new stagger forward. Nor may a previous shove add to its root.
    m.advanceSteps = 0;
    m.advanceLeft = 0.0f;
    m.shoveSteps = 0;
    m.shoveLeft = 0.0f;
    m.impaleStaggerAt = 0;
    m.stunUntil = std::max(m.stunUntil, now() + steps);
    m.guardStun = false;
    if (dropGuard) {
        reg.remove<Blocking>(pawn);
        m.blockUntil = std::min(m.blockUntil, now());
    }
}

// A blow on a raised guard (a shield, or a weapon held up) facing the attacker: the guard takes it for stamina. True if
// it did (the event says how); false if the blow goes on to the body.
bool MeleeSystem::soulsGuard(Entity attacker, const Melee& m, Entity victim, float power, DefId damageType, Event& e) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(victim) || !soulsAble(reg, victim) || !reg.all_of<Position, Posture>(victim)) {
        return false;
    }
    const Blocking* shield = reg.try_get<Blocking>(victim);
    const bool weaponGuard = shield == nullptr && blocking(victim);
    if (shield == nullptr && !weaponGuard) {
        return false;
    }
    const Gear* victimGear = reg.try_get<Gear>(victim);
    const bool victimArmed = victimGear != nullptr && victimGear->weapon != kNoEntity && reg.valid(victimGear->weapon);
    if (weaponGuard && !victimArmed && m.weaponTool) {
        return false;  // bare fists up against a blade: the forearm takes it (Melee.cpp's arm block)
    }
    const Position& vp = reg.get<Position>(victim);
    const Position& ap = reg.get<Position>(attacker);
    const Posture& posture = reg.get<Posture>(victim);
    float gx = shield != nullptr && shield->hasDir ? shield->dirX : posture.facingX;
    float gy = shield != nullptr && shield->hasDir ? shield->dirY : posture.facingY;
    float tx = ap.x - vp.x;
    float ty = ap.y - vp.y;
    const float tl = std::sqrt(tx * tx + ty * ty);
    const float gl = std::sqrt(gx * gx + gy * gy);
    if (tl < 1e-4f || gl < 1e-4f || (gx * tx + gy * ty) / (tl * gl) < souls_.guardCos) {
        return false;  // from the side or behind: the guard doesn't cover it
    }
    Melee& vm = reg.get_or_emplace<Melee>(victim);
    Stamina* st = reg.try_get<Stamina>(victim);
    if (st == nullptr) {
        st = &reg.emplace<Stamina>(victim, Stamina{souls_.staminaMax, now()});
    }
    st->value -= soulsCost(attacker, m) * souls_.blockShare * (moveBlow_ != nullptr ? moveBlow_->guard : 1.0f);
    st->lastUse = now();
    e.message = "blocked";
    e.stopped = power;
    ++blocks_;
    const float negation = std::clamp(shield != nullptr ? souls_.shieldNegation : souls_.weaponNegation, 0.0f, 1.0f);
    if (shield != nullptr) {
        const Entity held = combat_.apparelStats().activeShield(reg, victim);
        soulsSoundStruck(reg, held, e);
        e.hit = ProjectileHitKind::Armor;  // on the shield, as a shield's catch is
        combat_.shieldTakes(victim, held, power * negation, negation >= 1.0f, splitMix64(m.seed ^ 0x5D1EULL));
    } else if (const Gear* gear = reg.try_get<Gear>(victim); gear != nullptr) {
        soulsSoundStruck(reg, gear->weapon, e);
    }
    const HitFrom from{true, ap.x, ap.y, true};
    if (st->value < 0.0f) {
        // Out of stamina: the guard breaks (it drops, and the blocker reels for guardBreakSteps).
        st->value = 0.0f;
        e.count = 1;
        ++guardBreaks_;
        soulsInterrupt(victim, souls_.guardBreakSteps, true);
        combat_.stagger(victim, from);
        if (combat_.motion().hasClips(victim)) {
            combat_.motion().setLayers(victim, false, false);
        }
    } else {
        vm.stunUntil = std::max(vm.stunUntil, now() + souls_.blockStunSteps);
        vm.guardStun = true;
        vm.counterUntil = now() + souls_.blockStunSteps + souls_.counterSteps;
        vm.attackAfter = std::max(vm.attackAfter, now() + souls_.blockStunSteps + souls_.blockedDelaySteps);
    }
    // sneed 2026-11-28: a blow that meets a guard puts the attacker's next attack back by blockedDelaySteps (0.15 s), from
    // when its combo would have opened.
    if (Melee* am = reg.try_get<Melee>(attacker); am != nullptr && am->kind != SoulsAttack::None) {
        const int chainAt = soulsChainAt(attacker, *am);
        am->attackAfter = std::max(am->attackAfter, now() + chainAt + souls_.blockedDelaySteps);
    }
    // What the guard lets through (a weapon's guard: a share of the blow).
    const float chip = power * (1.0f - negation);
    if (chip > 0.05f && damageType.valid()) {
        Rng rng(splitMix64(m.seed ^ 0xC41BULL));
        health_.applyDamage(victim, damageType, chip, -1, rng);
        e.amount = chip;
    }
    return true;
}

// The way the attacker's blade travels as it meets `victim` (sneed 2026-12-01): its clip's `clipSwings` entry, else its
// kind's. None for a blow from the side or behind (the reactions by the way the body is thrown then), or no souls attack.
SoulsSwing MeleeSystem::soulsSwingOf(Entity attacker, const Melee& m, Entity victim) const {
    const entt::registry& reg = things_.registry();
    if (m.kind == SoulsAttack::None || !reg.valid(attacker) || !reg.valid(victim) || !reg.all_of<Position>(attacker) ||
        !reg.all_of<Position, Posture>(victim)) {
        return SoulsSwing::None;
    }
    const Position& a = reg.get<Position>(attacker);
    const Position& v = reg.get<Position>(victim);
    const Posture& facing = reg.get<Posture>(victim);
    const float tx = a.x - v.x;
    const float ty = a.y - v.y;
    const float tl = std::sqrt(tx * tx + ty * ty);
    const float fl = std::sqrt(facing.facingX * facing.facingX + facing.facingY * facing.facingY);
    if (tl > 1e-4f && fl > 1e-4f && (tx * facing.facingX + ty * facing.facingY) / (tl * fl) < souls_.flinchFrontCos) {
        return SoulsSwing::None;
    }
    if (moveBlow_ != nullptr && moveBlow_->swing != SoulsSwing::None) {
        return moveBlow_->swing;
    }
    if (const BodyMotion* bm = reg.try_get<BodyMotion>(attacker); bm != nullptr && bm->clip.valid()) {
        if (const MotionClip* c = combat_.motion().clip(bm->clip)) {
            for (const auto& [name, swing] : souls_.clipSwings) {
                if (name == c->name) {
                    return swing;
                }
            }
        }
    }
    return souls_.kindSwing[soulsIndex(m.kind)];
}

// The struck body's reaction to the swing (sneed 2026-12-01: "pawns struck move back and have animations being hit,
// depending on the type of attack as it staggers, sweep up vs sweep down"): the swing's flinch, drawn over legs that
// walk the push-back laid on it, or (stagger) the swing's stagger on the whole body. False if there is none to play.
bool MeleeSystem::soulsReact(Entity attacker, const Melee& m, Entity victim, bool stagger) {
    entt::registry& reg = things_.registry();
    if (!souls_.swingReactions || !reg.valid(victim) || !combat_.motion().hasClips(victim) || !reg.all_of<Posture>(victim)) {
        return false;
    }
    const SoulsSwing swing = soulsSwingOf(attacker, m, victim);
    if (swing == SoulsSwing::None) {
        return false;
    }
    const size_t i = static_cast<size_t>(swing);
    // A two-step hit that leaves poise intact gets the stumble above walking legs. Only a break owns
    // the whole body and takes its distance from the stumble instead of the attack's push.
    const bool strong = (m.kind != SoulsAttack::None && souls_.kinds[soulsIndex(m.kind)].push > 1.0f) || (moveBlow_ != nullptr && moveBlow_->reels);
    const DefId id = combat_.motion().clipId(stagger || strong ? souls_.staggerClip[i] : souls_.flinchClip[i]);
    if (!id.valid()) {
        return false;
    }
    const Posture& vp = reg.get<Posture>(victim);
    const int steps = stagger ? 0 : souls_.flinchStunSteps;
    if (!combat_.motion().play(victim, id, vp.facingX, vp.facingY, steps, false)) {
        return false;
    }
    combat_.motion().setLayers(victim, !stagger && !souls_.plantedFootwork, false);
    if (!stagger) {
        // The shove alone moves the body, without the clip's own step and return: the feet give ground under it.
        reg.get<BodyMotion>(victim).scale = 0.0f;
    }
    return true;
}

// A melee hit's poise damage. At zero the victim's poise breaks: a stagger, or a knockdown (a knocking-down kind, or a
// second break soon after the first), never a knockdown within knockdownImmuneSteps of the last.
void MeleeSystem::soulsPoise(Entity attacker, const Melee& m, Entity victim, float toolPower, const HitFrom& from, float share) {
    entt::registry& reg = things_.registry();
    if (!reg.valid(victim) || !things_.spawned(victim) || !soulsAble(reg, victim) || !reg.all_of<Posture, Position>(victim)) {
        return;
    }
    if (executing(victim) || m.kind == SoulsAttack::Execution) {
        return;  // the executioner keeps its feet; the executed is dead
    }
    if (soulsCriticalKind(m.kind)) {
        // A riposte or a backstab throws the victim to the ground (no poise needed, no immunity); a ground stab keeps it
        // down where it lies.
        if (m.kind == SoulsAttack::Riposte) {
            // sneed 2026-11-28: the impale "is fast but the target is stunned as you do it, then staggers": held through
            // the blow, it reels back on its feet afterwards (no second riposte while it does).
            // Stunned on the blade for impaleHoldSteps (a recoil where it stands), then it reels back off it.
            const int hold = std::max(0, souls_.impaleHoldSteps);
            soulsInterrupt(victim, hold + souls_.staggerSteps, true);
            Melee& vm = reg.get_or_emplace<Melee>(victim);
            vm.critImmuneUntil = now() + hold + souls_.staggerSteps + 1;
            if (hold > 0 && from.known) {
                vm.impaleStaggerAt = now() + hold;
                vm.impaleFromX = from.x;
                vm.impaleFromY = from.y;
                const Position& at = reg.get<Position>(victim);
                // Doubled over the blade (the flinch toward the blow, not one that throws the arms and shield up in front).
                if (combat_.motion().throwBody(victim, from.x - at.x, from.y - at.y, false, 0.25f, false)) {
                    BodyMotion& recoil = reg.get<BodyMotion>(victim);
                    recoil.scale = 0.0f;
                    if (const MotionClip* bend = combat_.motion().clip(recoil.clip)) {
                        recoil.rate = bend->seconds * static_cast<float>(kStepsPerRealSecondAt1x) / static_cast<float>(hold);
                    }
                }
                // The blade stays in: the impaler's thrust holds at the blow as long, then draws back.
                BodyMotion* thrust = reg.try_get<BodyMotion>(attacker);
                if (thrust != nullptr && thrust->clip.valid() && thrust->rate > 0.0f) {
                    Melee& am = reg.get_or_emplace<Melee>(attacker);
                    am.impaleResumeAt = now() + hold;
                    am.impaleRate = thrust->rate;
                    thrust->rate = 0.0f;
                }
            } else {
                combat_.stagger(victim, from);
                combat_.motion().setLayers(victim, false, false);
            }
        } else if (m.kind != SoulsAttack::GroundStab && bodySizeOf(victim) < souls_.noKnockdownBodySize) {
            soulsInterrupt(victim, 0, true);
            combat_.knockDown(victim, from, souls_.criticalKnockdown);
        }
        return;
    }
    const SoulsMoveset* ms = m.kind != SoulsAttack::None ? soulsSetFor(attacker, m.kind) : nullptr;
    float damage = ms != nullptr ? ms->weaponPoise * (moveBlow_ != nullptr ? moveBlow_->poise : souls_.kinds[soulsIndex(m.kind)].poise) : toolPower * souls_.animalPoisePerPower;
    damage *= share;  // what a parry let through
    const Melee* vm = reg.try_get<Melee>(victim);
    const bool armoured = (vm != nullptr && vm->phase == MeleePhase::Windup && vm->kind != SoulsAttack::None &&
                           souls_.kinds[soulsIndex(vm->kind)].hyperArmor) ||
                          (moveArmour_ && moveArmour_(victim));
    if (armoured) {
        damage *= souls_.hyperArmorTaken;
    }
    PoiseMeter& p = reg.get_or_emplace<PoiseMeter>(victim);
    const float most = poiseMax(victim);
    // A light hit during a swing or recovery uses only the drawn zone kick and spine lean. Do not replace the
    // attack's BodyMotion, clear its next press or restart a stagger. An idle fighter still takes the short stun.
    // One still reeling with its stumble played out takes the next blow with a flinch too, not as a stiff body pushed.
    const auto flinch = [&] {
        if (!souls_.swingReactions || !combat_.motion().hasClips(victim) || combat_.rollLocked(victim) ||
            (combat_.staggeredFor(victim) > 0 && combat_.motion().moving(victim)) || (vm != nullptr && vm->phase != MeleePhase::Ready) ||
            reg.all_of<KnockedDown>(victim) || soulsSwingOf(attacker, m, victim) == SoulsSwing::None) {
            return;
        }
        const bool wasExposed = exposed(victim);
        soulsInterrupt(victim, souls_.flinchStunSteps, false);
        if (!wasExposed) {
            reg.get<Melee>(victim).guardStun = true;
        }
        if (soulsReact(attacker, m, victim, false)) {
            ++flinches_;
        }
    };
    if (now() < p.immuneUntil) {
        flinch();
        return;  // it broke a moment ago: 10 s before it can break again (sneed 2026-11-28)
    }
    if (p.value < 0.0f || now() - p.lastHit > souls_.poiseRegenSteps) {
        p.value = most;
    }
    p.value -= damage;
    p.lastHit = now();
    if (armoured) {
        // Zero remains zero until the next unprotected hit. Negative is the uninitialised meter sentinel.
        p.value = std::max(0.0f, p.value);
        return;
    }
    if (p.value > 0.0f) {
        flinch();
        return;
    }
    p.value = most;
    const bool second = now() - p.lastBreak <= souls_.doubleBreakSteps;
    p.lastBreak = now();
    p.immuneUntil = now() + souls_.poiseImmuneSteps;
    const bool knocks = moveBlow_ != nullptr ? moveBlow_->knocks : m.kind != SoulsAttack::None && souls_.kinds[soulsIndex(m.kind)].knockdown;
    if ((knocks || second) && now() >= p.knockdownImmuneUntil && bodySizeOf(victim) < souls_.noKnockdownBodySize &&
        combat_.knockDown(victim, from, damage)) {
        p.knockdownImmuneUntil = now() + souls_.knockdownImmuneSteps;
        soulsInterrupt(victim, 0, true);
        return;
    }
    // Its stance broken: it reels for postureBreakSteps, open to a riposte; thrown the way the swing drove it.
    soulsInterrupt(victim, souls_.postureBreakSteps, true);
    combat_.stagger(victim, from);
    soulsReact(attacker, m, victim, true);
    if (combat_.motion().hasClips(victim)) {
        combat_.motion().setLayers(victim, false, false);  // a stumble on the whole body, not a flinch over walking legs
    }
}

// ---- The step --------------------------------------------------------------------------------

// The wind-up's extra for an Elden Ring style attack: turning the clip with the attacker as it tracks its target, and
// a heavy held at its charge point. True when the wind-up stands still this step (held).
bool MeleeSystem::soulsStepWindup(Entity pawn, Melee& m) {
    entt::registry& reg = things_.registry();
    // A standing blow the fighter AI began at a target that has since run off well out of reach is let go before its line
    // is fixed, and it runs after it (sneed 2026-12-02: no standing about winding up while a backpedalling player gets away).
    if (!m.player && !m.committed && m.finisher == 0 && m.kind != SoulsAttack::Running && !soulsCriticalKind(m.kind) &&
        m.target != kNoEntity && reg.valid(m.target) && things_.spawned(m.target) && reg.all_of<Position>(m.target) &&
        awaySpeed(pawn, m.target) > souls_.lungeRunSpeed) {
        const Position& a = reg.get<Position>(pawn);
        const Position& b = reg.get<Position>(m.target);
        if (a.level != b.level || std::hypot(a.x - b.x, a.y - b.y) > reach(pawn) + souls_.aiDropWindupBeyond) {
            soulsEnd(pawn, m);
            return true;
        }
    }
    BodyMotion* bm = reg.try_get<BodyMotion>(pawn);
    if (!m.committed && bm != nullptr && bm->clip.valid()) {
        // The clip's path turns with the body as it follows its target (the step forward goes at it).
        const Posture& posture = reg.get<Posture>(pawn);
        bm->faceX = posture.facingX;
        bm->faceY = posture.facingY;
        soulsLead(pawn, m);
    }
    if (m.kind == SoulsAttack::Running) {
        soulsLungeCarry(pawn, m);  // the run carries on into the blow
    }
    if (m.chargeSteps < 0) {
        soulsAdvanceCarry(pawn, m);  // the step (or two, or the thrust's lunge) into the blow; held still while charging
    }
    // The impale's victim, caught, stands where it is turned to the blade through the thrust (nothing else may walk or
    // turn it meanwhile: it stepped aside and the thrust went past, PC 2026-11-28).
    if (m.kind == SoulsAttack::Riposte && m.target != kNoEntity && reg.valid(m.target) && reg.all_of<Posture>(m.target)) {
        const Position& from = reg.get<Position>(pawn);
        face(m.target, from.x, from.y);
        if (Mover* held = reg.try_get<Mover>(m.target)) {
            held->path.clear();
            held->vx = 0.0f;
            held->vy = 0.0f;
        }
    }
    if (m.kind == SoulsAttack::Heavy && m.chargeSteps == -1 && m.holding &&
        m.windupSteps - m.stepsLeft >= static_cast<int>(std::lround(static_cast<float>(m.windupSteps) * souls_.chargeShare))) {
        m.chargeSteps = 0;
        m.chargeRate = bm != nullptr ? bm->rate : 1.0f;
        if (bm != nullptr) {
            bm->rate = 0.0f;  // the body holds the blow drawn back
        }
    }
    if (m.chargeSteps < 0) {
        return false;
    }
    ++m.chargeSteps;
    if (!m.player && m.chargeSteps >= m.aiChargeFor) {
        m.holding = false;
    }
    if (!m.holding || m.chargeSteps >= souls_.maxChargeSteps) {
        if (m.chargeSteps >= souls_.minChargeSteps) {
            m.kind = SoulsAttack::Charged;
            spendStamina(pawn, std::max(0.0f, souls_.kinds[static_cast<size_t>(SoulsAttack::Charged)].stamina -
                                                  souls_.kinds[static_cast<size_t>(SoulsAttack::Heavy)].stamina),
                         StaminaUse::Arms);
            const int rest = std::max(1, m.stepsLeft);
            prepareDefense(m.target, pawn, rest, m.seed ^ 0xC4A8ULL);
        }
        if (bm != nullptr) {
            bm->rate = m.chargeRate;
        }
        m.chargeSteps = -2;
        m.holding = false;
    }
    return true;
}

// The recovery's extra: the next blow of the combo (a waiting press, or the fighter AI's planned chain) once the
// recovery has run chainShare of its length.
void MeleeSystem::soulsStepRecovery(Entity pawn, Melee& m) {
    entt::registry& reg = things_.registry();
    // playTimed fits the hit to the wind-up, including any extra crossfade steps. Keeping that
    // slower rate through recovery cut the next take into an unfinished swing. Fit the remaining
    // frames to their own budget once, after the hit. Leave a held impale and reactions alone.
    if (m.kind == SoulsAttack::Light && m.stepsLeft == m.recoverySteps && m.stepsLeft > 0) {
        BodyMotion* body = reg.try_get<BodyMotion>(pawn);
        if (body != nullptr && body->rate > 0.0f && body->clip.valid()) {
            const MotionClip* attack = combat_.motion().clip(body->clip);
            if (attack != nullptr && attack->kind == "Attack" && body->time < attack->seconds) {
                body->rate = std::clamp((attack->seconds - body->time) * static_cast<float>(kStepsPerRealSecondAt1x) /
                                            static_cast<float>(m.stepsLeft), 0.05f, 20.0f);
            }
        }
    }
    soulsAdvanceCarry(pawn, m);  // the rest of the step through the blow (and a thrust's drag)
    // Any other blow's follow-through (a two-hander's long flowing swing) is cut short by the fighter AI once its target is
    // running off out of reach (sneed 2026-12-02: they are to keep running into a backpedalling player): it runs after it.
    if (m.kind != SoulsAttack::Running && !m.player && m.finisher == 0 && !soulsCriticalKind(m.kind) && now() >= m.stunUntil &&
        m.target != kNoEntity && reg.valid(m.target) && things_.spawned(m.target) && soulsAble(reg, pawn) &&
        m.recoverySteps - m.stepsLeft >= static_cast<int>(std::lround(static_cast<float>(m.recoverySteps) * souls_.lungeChaseShare)) &&
        !inReach(pawn, m.target) && awaySpeed(pawn, m.target) > souls_.lungeRunSpeed) {
        soulsEnd(pawn, m);
        ++lungeChases_;
        return;
    }
    if (m.kind == SoulsAttack::Running) {
        soulsLungeCarry(pawn, m);  // slowing out of the lunge, not stopping dead
        // The fighter AI runs on after a target still getting away (sneed 2026-11-28: "they don't stop running until you
        // do"): the rest of the recovery and the opening are cut, and the chase goes on.
        if (!m.player && m.finisher == 0 && now() >= m.stunUntil && m.target != kNoEntity && reg.valid(m.target) &&
            things_.spawned(m.target) && soulsAble(reg, pawn) &&
            m.recoverySteps - m.stepsLeft >= static_cast<int>(std::lround(static_cast<float>(m.recoverySteps) * souls_.lungeChaseShare)) &&
            !inReach(pawn, m.target) && awaySpeed(pawn, m.target) > souls_.lungeFleeSpeed) {
            soulsEnd(pawn, m);
            ++lungeChases_;
            return;
        }
    }
    if (m.recoverySteps - m.stepsLeft < soulsChainAt(pawn, m) ||
        now() < m.stunUntil || now() < m.attackAfter || !soulsAble(reg, pawn)) {
        return;
    }
    if (m.mistimed) {
        m.buffered = SoulsAttack::None;  // a press came too early: no chain from this attack
        m.aiChain = 0;
        return;
    }
    if (soulsStringEnds(pawn, m)) {
        m.aiChain = 0;  // a string's last blow: no chain, the recovery plays out and the pause follows (a press waits)
        return;
    }
    SoulsAttack next = m.buffered;
    Entity target = m.bufferedTarget;
    bool hold = m.bufferedHold;
    if (next == SoulsAttack::None && !m.player && m.aiChain > 0) {
        next = soulsHeavyChain(m.kind) ? SoulsAttack::Heavy : SoulsAttack::Light;
        target = m.target;
        hold = false;
        --m.aiChain;
    }
    if (next == SoulsAttack::None || stamina(pawn) <= 0.0f) {
        m.buffered = SoulsAttack::None;
        return;
    }
    if (target != kNoEntity && (!reg.valid(target) || !things_.spawned(target) || health_.incapacitated(target))) {
        target = kNoEntity;
    }
    if (m.player && target == kNoEntity) {
        target = playerTarget(pawn, m.bufferedTurnX, m.bufferedTurnY);
        if (target != kNoEntity && (soulsLowTarget(pawn, target, true) || !inPlayerReach(pawn, target))) {
            target = kNoEntity;
        }
    }
    if (!m.player && (target == kNoEntity || !inReach(pawn, target))) {
        m.buffered = SoulsAttack::None;
        m.aiChain = 0;
        return;
    }
    const uint8_t chain = m.aiChain;
    if (soulsStart(pawn, target, m.player, next, hold, nullptr, m.bufferedTurnX, m.bufferedTurnY)) {
        m.aiChain = chain;
        // BodyMotion advances later in this step. The new wind-up's first countdown
        // is next step, so include this frame when fitting the next contact.
        if (m.kind == SoulsAttack::Light && m.windupSteps > 0) {
            if (BodyMotion* body = reg.try_get<BodyMotion>(pawn); body != nullptr && body->clip.valid()) {
                body->rate *= static_cast<float>(m.windupSteps) / static_cast<float>(m.windupSteps + 1);
            }
        }
    }
}

void MeleeSystem::soulsStep() {
    if (!souls_.enabled) {
        return;
    }
    entt::registry& reg = things_.registry();
    // A shield the fighter AI raised stays up only while the AI runs that body: one the player has taken over lowers it
    // (PC recording 2026-11-29: the duel's player blocked blows with no button held, its guard left up from before it
    // was taken over, and every blocked blow put its own next attack back).
    order_.clear();
    for (const auto [pawn, up] : reg.view<const PlayerControl, const Blocking>().each()) {
        if (up.ai) {
            order_.push_back(pawn);
        }
    }
    for (const Entity pawn : order_) {
        reg.remove<Blocking>(pawn);
    }
    // Stamina comes back over regenSeconds when the pawn isn't attacking, rolling or guarding.
    order_.clear();
    for (const Entity pawn : reg.view<Stamina>()) {
        order_.push_back(pawn);
    }
    std::sort(order_.begin(), order_.end());
    things_.dropStill(order_);
    const float perStep = souls_.staminaMax / (souls_.regenSeconds * 30.0f);
    for (const Entity pawn : order_) {
        Stamina& s = reg.get<Stamina>(pawn);
        const Melee* m = reg.try_get<Melee>(pawn);
        const bool busy = m != nullptr && m->phase != MeleePhase::Ready;
        const bool guarding = reg.all_of<Blocking>(pawn) || blocking(pawn);
        if (guarding && souls_.guardHoldDrainPerSecond > 0.0f) {
            s.value = std::max(0.0f, s.value - souls_.guardHoldDrainPerSecond / 30.0f);
            s.lastUse = now();
        }
        if (busy || guarding || combat_.rollLocked(pawn) || now() - s.lastUse < souls_.regenDelaySteps) {
            continue;
        }
        // Nor while sprinting, nor for the breather after a sprint (sneed 2026-11-29, gait.md: a third of the sprint's time).
        if (const GaitState* gait = reg.try_get<GaitState>(pawn); gait != nullptr && (gait->sprintSteps > 0 || now() < gait->breathUntil)) {
            continue;
        }
        // No breath back while climbing (sneed 2026-11-29, parkour.md): on a face, or up a wall on a link.
        if (const Traverse* tr = reg.try_get<Traverse>(pawn); tr != nullptr && (tr->kind == TraverseKind::Climb || tr->kind == TraverseKind::Mantle)) {
            continue;
        }
        if (const Mover* mv = reg.try_get<Mover>(pawn); mv != nullptr && reg.all_of<Position>(pawn) && mv->climbing(reg.get<Position>(pawn).level)) {
            continue;
        }
        s.value = std::min(souls_.staminaMax, s.value + perStep * combat_.talentFactor(pawn, "staminaRegen"));
        if (s.value >= souls_.staminaMax) {
            reg.remove<Stamina>(pawn);  // full: nothing to keep
        }
    }
    // A press kept through a roll (a rolling attack) plays once the roll is over.
    order_.clear();
    for (const Entity pawn : reg.view<Melee>()) {
        order_.push_back(pawn);
    }
    std::sort(order_.begin(), order_.end());
    things_.dropStill(order_);
    for (const Entity pawn : order_) {
        Melee& m = reg.get<Melee>(pawn);
        // The impaler draws its blade back out.
        if (m.impaleResumeAt != 0 && now() >= m.impaleResumeAt) {
            m.impaleResumeAt = 0;
            if (BodyMotion* thrust = reg.try_get<BodyMotion>(pawn); thrust != nullptr && thrust->rate == 0.0f) {
                thrust->rate = m.impaleRate;
            }
        }
        // On the blade it stands still; off it now, it staggers back (sneed 2026-11-28).
        if (m.impaleStaggerAt != 0 && now() < m.impaleStaggerAt) {
            if (Mover* held = reg.try_get<Mover>(pawn)) {
                held->path.clear();
                held->vx = 0.0f;
                held->vy = 0.0f;
            }
        }
        if (m.impaleStaggerAt != 0 && now() >= m.impaleStaggerAt) {
            m.impaleStaggerAt = 0;
            const Health* hurt = reg.try_get<Health>(pawn);
            if ((m.phase == MeleePhase::Ready || (m.phase == MeleePhase::Recovery && m.kind == SoulsAttack::None)) &&
                (hurt == nullptr || !hurt->incapacitated()) && !reg.all_of<KnockedDown>(pawn) && things_.spawned(pawn)) {
                HitFrom from;
                from.known = true;
                from.blow = true;
                from.x = m.impaleFromX;
                from.y = m.impaleFromY;
                combat_.stagger(pawn, from);
                if (combat_.motion().hasClips(pawn)) {
                    combat_.motion().setLayers(pawn, false, false);
                }
            }
        }
        if (m.buffered == SoulsAttack::None || m.phase != MeleePhase::Ready || combat_.rollLocked(pawn) || now() < m.openUntil ||
            now() < m.attackAfter) {
            continue;
        }
        const SoulsAttack next = m.buffered;
        Entity target = m.bufferedTarget;
        const bool hold = m.bufferedHold;
        m.buffered = SoulsAttack::None;
        if (now() < m.stunUntil || !soulsAble(reg, pawn) || stamina(pawn) <= 0.0f || movesetOf(pawn) == nullptr) {
            continue;
        }
        if (target != kNoEntity && (!reg.valid(target) || !things_.spawned(target) || soulsLowTarget(pawn, target, m.player))) {
            target = kNoEntity;
        }
        if (m.player && target == kNoEntity) {
            const Entity t = playerTarget(pawn, m.bufferedTurnX, m.bufferedTurnY);
            target = t != kNoEntity && !soulsLowTarget(pawn, t, true) && inPlayerReach(pawn, t) ? t : kNoEntity;
        }
        if (!m.player && target == kNoEntity) {
            continue;
        }
        soulsStart(pawn, target, m.player, next, hold, nullptr, m.bufferedTurnX, m.bufferedTurnY);
    }
    soulsShoves();
    soulsShieldRoom();
    soulsFightRoom();
}

// The shield's room (sneed 2026-11-28: "the shield can clip the enemy, make sure there's a barrier when you hold it up"):
// a raised shield keeps any body in front of it shieldRoom metres off, centre to centre. The two are eased apart, half
// each (a shove both ways), by at most shieldPushPerStep a step, never into a wall.
void MeleeSystem::soulsShieldRoom() {
    entt::registry& reg = things_.registry();
    order_.clear();
    for (const Entity pawn : reg.view<Blocking>()) {
        order_.push_back(pawn);
    }
    if (order_.empty() || things_.stopped()) {
        return;
    }
    std::sort(order_.begin(), order_.end());
    // In id order, not the view's (another one after loading a save): each push moves the bearer too, so the order in which
    // three bodies in a crowd are eased off decides where they end up (soak, swamp seed 939 day 2).
    std::vector<Entity> others;
    for (const auto [other, thing, op] : reg.view<const Thing, const Position>().each()) {
        if (thing.category == ThingCategory::Pawn) {
            others.push_back(other);
        }
    }
    std::sort(others.begin(), others.end());
    const auto pushable = [&](Entity e) {
        return reg.valid(e) && things_.spawned(e) && reg.all_of<Position, Posture>(e) && soulsAble(reg, e) &&
               !combat_.rollLocked(e);
    };
    for (const Entity pawn : order_) {
        if (!pushable(pawn) || combat_.apparelStats().activeShield(reg, pawn) == kNoEntity) {
            continue;
        }
        const Blocking& b = reg.get<Blocking>(pawn);
        const Posture& posture = reg.get<Posture>(pawn);
        float gx = b.hasDir ? b.dirX : posture.facingX;
        float gy = b.hasDir ? b.dirY : posture.facingY;
        const float gl = std::sqrt(gx * gx + gy * gy);
        if (gl < 1e-4f) {
            continue;
        }
        gx /= gl;
        gy /= gl;
        for (const Entity other : others) {
            if (other == pawn || !pushable(other)) {
                continue;
            }
            Position& op = reg.get<Position>(other);
            Position& a = reg.get<Position>(pawn);
            if (op.level != a.level) {
                continue;
            }
            float dx = op.x - a.x;
            float dy = op.y - a.y;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float room = souls_.shieldRoom + std::max(0.0f, combat_.motion().bodyRadius(other) - kPawnRadius);
            if (d >= room || d < 1e-3f) {
                continue;
            }
            dx /= d;
            dy /= d;
            if (dx * gx + dy * gy < souls_.guardCos) {
                continue;  // beside or behind the shield: not in its way
            }
            // Half each; the player's place is the player's own (Unreal walks it: a push here left the drawn body up to
            // 0.6 m off the sim's, and it slid back when the next clip began), so the other takes all of it.
            const bool bearerPlayer = reg.all_of<PlayerControl>(pawn);
            const bool otherPlayer = reg.all_of<PlayerControl>(other);
            if (bearerPlayer && otherPlayer) {
                continue;
            }
            const float push = std::min(room - d, 2.0f * souls_.shieldPushPerStep);
            const float otherShare = bearerPlayer ? 1.0f : (otherPlayer ? 0.0f : 0.5f);
            bool moved = false;
            if (otherShare > 0.0f && pawnFitsAt(map_, op.x + dx * push * otherShare, op.y + dy * push * otherShare, kPawnRadius, op.level)) {
                op.x += dx * push * otherShare;
                op.y += dy * push * otherShare;
                moved = true;
            }
            if (otherShare < 1.0f && pawnFitsAt(map_, a.x - dx * push * (1.0f - otherShare), a.y - dy * push * (1.0f - otherShare), kPawnRadius, a.level)) {
                a.x -= dx * push * (1.0f - otherShare);
                a.y -= dy * push * (1.0f - otherShare);
                moved = true;
            }
            if (moved) {
                ++shieldPushes_;
                // Told once when they meet, for its sound.
                const int64_t met = now();
                const auto [last, first] = shoving_.try_emplace(pawn, met);
                if ((first || met - last->second > kShoveApartSteps) && events_ != nullptr) {
                    Event e;
                    e.type = EventType::ShieldShoved;
                    e.thing = pawn;
                    e.target = other;
                    e.cell = cellOf(a);
                    events_->push_back(std::move(e));
                }
                last->second = met;
            }
        }
    }
}

// Fighting room: two fighters engaged with each other (one swung at the other in the last soulsFightRoomSteps) are kept
// fightRoom apart. A critical attack or a finisher between them, a roll, or either one down: no room kept.
namespace {
constexpr int64_t kSoulsFightRoomSteps = 300;
}

bool MeleeSystem::soulsFightPair(Entity a, Entity b) const {
    const entt::registry& reg = things_.registry();
    const auto engaged = [&](Entity x, Entity y) {
        const Melee* m = reg.try_get<Melee>(x);
        return m != nullptr && m->target == y && now() - m->engagedAt <= kSoulsFightRoomSteps;
    };
    if (!engaged(a, b) && !engaged(b, a)) {
        return false;
    }
    const auto close = [&](Entity x) {
        const Melee* m = reg.try_get<Melee>(x);
        // The thrust keeps its own, closer room (thrustRoom) and drives the body back itself (sneed 2026-11-29).
        return m != nullptr && ((m->phase != MeleePhase::Ready && (soulsCriticalKind(m->kind) || m->kind == SoulsAttack::Thrust || m->finisher != 0)) ||
                                m->impaleStaggerAt != 0 ||
                                m->impaleResumeAt != 0);
    };
    return !close(a) && !close(b) && soulsAble(reg, a) && soulsAble(reg, b) && !combat_.rollLocked(a) && !combat_.rollLocked(b) &&
           !reg.all_of<KnockedDown>(a) && !reg.all_of<KnockedDown>(b);
}

float MeleeSystem::soulsFightRoomFor(Entity a, Entity b) const {
    (void)a;
    return souls_.fightRoom + std::max(0.0f, combat_.motion().bodyRadius(b) - kPawnRadius);
}

bool MeleeSystem::fightRoomClear(Entity pawn, float fromX, float fromY, float x, float y, int level) const {
    const entt::registry& reg = things_.registry();
    if (!souls_.enabled || !reg.valid(pawn)) {
        return true;
    }
    for (const auto [other, op, posture] : reg.view<const Position, const Posture>().each()) {
        (void)posture;
        if (other == pawn || op.level != level || !things_.spawned(other) || !soulsFightPair(pawn, other)) {
            continue;
        }
        const float room = soulsFightRoomFor(pawn, other);
        const float d2 = (x - op.x) * (x - op.x) + (y - op.y) * (y - op.y);
        const float f2 = (fromX - op.x) * (fromX - op.x) + (fromY - op.y) * (fromY - op.y);
        if (d2 < room * room && d2 < f2) {
            return false;  // into the room, and nearer than it was (moving out of it, or round it, is fine)
        }
    }
    return true;
}

void MeleeSystem::soulsFightRoom() {
    entt::registry& reg = things_.registry();
    if (souls_.fightRoom <= 0.0f || things_.stopped()) {
        return;
    }
    order_.clear();
    for (const auto [pawn, m] : reg.view<const Melee>().each()) {
        if (m.target != kNoEntity && now() - m.engagedAt <= kSoulsFightRoomSteps) {
            order_.push_back(pawn);
        }
    }
    std::sort(order_.begin(), order_.end());
    for (const Entity pawn : order_) {
        const Entity other = reg.get<Melee>(pawn).target;
        if (!reg.valid(other) || !things_.spawned(pawn) || !things_.spawned(other) || !reg.all_of<Position>(pawn) ||
            !reg.all_of<Position>(other) || !soulsFightPair(pawn, other)) {
            continue;
        }
        Position& a = reg.get<Position>(pawn);
        Position& b = reg.get<Position>(other);
        if (a.level != b.level) {
            continue;
        }
        float dx = b.x - a.x;
        float dy = b.y - a.y;
        float d = std::sqrt(dx * dx + dy * dy);
        const float room = soulsFightRoomFor(pawn, other);
        if (d >= room) {
            continue;
        }
        if (d < 1e-3f) {
            const Posture& posture = reg.get<Posture>(pawn);
            dx = posture.facingX;
            dy = posture.facingY;
            d = 0.0f;  // use the facing as the unit direction, but the full room is missing
        } else {
            dx /= d;
            dy /= d;
        }
        // The player's place is the player's own (Unreal walks it and stops at the room): only the other one gives way.
        const bool pawnPlayer = reg.all_of<PlayerControl>(pawn);
        const bool otherPlayer = reg.all_of<PlayerControl>(other);
        if (pawnPlayer && otherPlayer) {
            continue;
        }
        const float gap = std::min(room - d, 2.0f * souls_.fightPushPerStep);
        const float pawnShare = pawnPlayer ? 0.0f : (otherPlayer ? 1.0f : 0.5f);
        bool moved = false;
        if (pawnShare < 1.0f && pawnFitsAt(map_, b.x + dx * gap * (1.0f - pawnShare), b.y + dy * gap * (1.0f - pawnShare), kPawnRadius, b.level)) {
            b.x += dx * gap * (1.0f - pawnShare);
            b.y += dy * gap * (1.0f - pawnShare);
            moved = true;
        }
        if (pawnShare > 0.0f && pawnFitsAt(map_, a.x - dx * gap * pawnShare, a.y - dy * gap * pawnShare, kPawnRadius, a.level)) {
            a.x -= dx * gap * pawnShare;
            a.y -= dy * gap * pawnShare;
            moved = true;
        }
        if (moved) {
            ++fightPushes_;
        }
    }
}

// ---- The fighter AI --------------------------------------------------------------------------

bool MeleeSystem::aiSoulsTurn(Entity pawn, Entity victim) {
    entt::registry& reg = things_.registry();
    if (!souls_.enabled || movesetOf(pawn) == nullptr) {
        return false;
    }
    const Melee* m = reg.try_get<Melee>(pawn);
    if (m != nullptr && (now() < m->stunUntil || now() < m->openUntil)) {
        return true;  // reeling, stunned by a block, or still committed after its chain: nothing to do
    }
    if (m != nullptr && m->phase == MeleePhase::Ready && now() < m->attackAfter) {
        footwork(pawn, victim, false);  // its blow met a guard (or it took one): a moment before the next
        return true;
    }
    const bool idle = m == nullptr || m->phase == MeleePhase::Ready;
    if (idle && stamina(pawn) < souls_.aiStaminaFloor) {
        reg.remove<Blocking>(pawn);  // a raised guard stops the bar refilling
        footwork(pawn, victim, false);
        return true;
    }
    if (!idle || !ready(pawn)) {
        footwork(pawn, victim, false);
        return true;
    }
    Rng rng(splitMix64(seed_ ^ (static_cast<uint64_t>(now()) << 18) ^ (uint64_t{entt::to_integral(pawn)} * 0xA24BAED4963EE407ULL)));
    SoulsPress press;
    const float roll = rng.unit();
    const bool counter = counterOpen(pawn) && roll < souls_.aiCounterChance;
    const bool guarded = reg.all_of<Blocking>(victim) || guardedAgainst(victim, pawn);
    press.heavy = counter || (guarded ? roll < souls_.aiHeavyVsGuard : roll < souls_.aiHeavyChance);
    const Melee* vm = reg.try_get<Melee>(victim);
    const bool open = vm != nullptr && (vm->phase == MeleePhase::Recovery || now() < vm->stunUntil || now() < vm->openUntil);
    press.hold = press.heavy && !counter && open && rng.unit() < souls_.aiChargeChance;
    if (!soulsAttack(pawn, victim, false, press, nullptr)) {
        footwork(pawn, victim, false);
        return true;
    }
    Melee& mine = reg.get<Melee>(pawn);
    if (press.hold) {
        mine.aiChargeFor = souls_.minChargeSteps + static_cast<int>(rng.unit() * static_cast<float>(std::max(1, souls_.maxChargeSteps - souls_.minChargeSteps)));
    }
    const int skill = meleeSkill(pawn);
    const float t = static_cast<float>(std::clamp(skill, 0, 20)) / 20.0f;
    const int most = static_cast<int>(std::lround(static_cast<float>(souls_.aiComboMax[0]) +
                                                  (static_cast<float>(souls_.aiComboMax[1] - souls_.aiComboMax[0])) * t));
    const int presses = 1 + static_cast<int>(rng.unit() * static_cast<float>(std::max(1, most)));
    mine.aiChain = press.heavy ? 0 : static_cast<uint8_t>(std::clamp(std::min(presses, most) - 1, 0, 8));
    return true;
}

bool MeleeSystem::aiLeap(Entity pawn, Entity victim) {
    entt::registry& reg = things_.registry();
    if (!souls_.enabled || movesetOf(pawn) == nullptr || !ready(pawn) || stamina(pawn) < souls_.aiStaminaFloor ||
        !reg.valid(victim) || !things_.spawned(victim) || soulsLowTarget(pawn, victim, false)) {
        return false;
    }
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(victim);
    const float d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
    if (a.level != b.level || d < souls_.aiLeapMin || d > souls_.aiLeapMax) {
        return false;
    }
    if (awaySpeed(pawn, victim) > souls_.lungeFleeSpeed) {
        return false;  // the leap's step is fixed and it would land short of one getting away: the lunge runs it down
    }
    Rng rng(splitMix64(seed_ ^ (static_cast<uint64_t>(now()) << 22) ^ (uint64_t{entt::to_integral(pawn)} * 0x51ED27ULL)));
    if (rng.unit() >= souls_.aiLeapChance) {
        return false;
    }
    SoulsPress press;
    press.heavy = true;
    press.running = true;
    return soulsAttack(pawn, victim, false, press, nullptr);
}

// A lunge's (or any attack's) wind-up in seconds: its clip's blow at the pace soulsStart plays it.
float MeleeSystem::soulsWindupSeconds(Entity pawn, SoulsAttack kind, const MotionClip& clip) const {
    const SoulsMoveset* ms = soulsSetFor(pawn, kind);
    const float speed = std::max(0.1f, souls_.kinds[soulsIndex(kind)].speed * (ms != nullptr ? ms->speed : 1.0f));
    const float factor = combat_.attackTimeFactor(pawn) / swingSpeed(pawn) / speed;
    return std::max(0.1f, clip.hitSeconds * factor);
}

// The running lunge's carry, each step of its wind-up and recovery (sneed 2026-11-28: "make it so they run into you, a
// lunging attack while running; they don't stop running until you do"). The attacker goes on at the pace it ran at, laid
// over its clip's own step, and eases (by lungeAccel) to the speed that brings it to stand right for the blow by the time
// it lands, on where its target will be by then: never faster than it could still slow from in time, so it arrives
// rather than stopping short or running through. Once the line is fixed (and after the blow) it only slows.
void MeleeSystem::soulsLungeCarry(Entity pawn, Melee& m) {
    entt::registry& reg = things_.registry();
    BodyMotion* bm = reg.try_get<BodyMotion>(pawn);
    if (bm == nullptr || !bm->clip.valid() || bm->freeFeet) {
        m.lungeSpeed = 0.0f;
        return;
    }
    const float perStep = 1.0f / static_cast<float>(kStepsPerRealSecondAt1x);
    const float top = soulsLungeTop(pawn, m.target) * perStep;
    const float accel = std::max(1e-4f, souls_.lungeAccel * perStep * perStep);
    const float brake = std::max(accel, souls_.lungeBrake * perStep * perStep);
    const float stop = std::max(brake, souls_.lungeStop * perStep * perStep);
    float want = 0.0f;
    float most = 1e6f;  // it brakes to its blow's room, however late it was pressed
    const bool targetHere = m.target != kNoEntity && reg.valid(m.target) && things_.spawned(m.target) && reg.all_of<Position>(m.target);
    if (((m.phase == MeleePhase::Windup && m.committed) || (m.phase == MeleePhase::Recovery && !m.player)) && targetHere) {
        // The line is fixed: it keeps pace with a target running off, so the blow still meets it (sneed 2026-12-02: they
        // ran up, slowed and the backpedalling player was out of reach before the blow). The fighter AI runs on through
        // its recovery after one still running off, into the chase.
        want = std::min(top, std::max(0.0f, awaySpeed(pawn, m.target)) * perStep);
    }
    if (m.phase == MeleePhase::Windup && targetHere) {
        const Position& a = reg.get<Position>(pawn);
        const Position& b = reg.get<Position>(m.target);
        if (a.level == b.level) {
            const BodyMotionSystem& motion = combat_.motion();
            const float d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
            float clipLeft = 0.0f;
            if (const MotionClip* c = motion.clip(bm->clip); c != nullptr && c->hitSeconds > 0.0f) {
                clipLeft = std::max(0.0f, motion.forwardAt(c->def, c->hitSeconds) - motion.forwardAt(c->def, bm->time)) * bm->scale;
            }
            const float bodyExtra = std::max(0.0f, motion.bodyRadius(m.target) - kPawnRadius);
            float ideal = std::max({0.55f, reach(pawn) - souls_.idealInset, soulsBlowRoom(pawn, m)}) + bodyExtra;
            if (reg.all_of<Blocking>(m.target)) {
                ideal = std::max(ideal, souls_.shieldRoom + bodyExtra);
            }
            const int left = std::max(1, m.stepsLeft);
            const float away = std::max(0.0f, awaySpeed(pawn, m.target)) * perStep;
            most = away + std::sqrt(2.0f * stop * std::max(0.0f, d - soulsBlowRoom(pawn, m) - bodyExtra));
            const float lead = away * static_cast<float>(left);
            const float need = d + lead - clipLeft - ideal;
            if (away > souls_.lungeFleeSpeed * perStep) {
                want = std::min(top, away);  // already near enough: it runs along with one running off
            }
            if (need > 0.0f) {
                // Just in time for the blow (need over the steps left), never faster than it could still come down to the
                // target's own pace in what is left of the gap (v^2 = 2 a s, relative to a target running off).
                const float gap = std::max(0.0f, d - clipLeft - ideal);
                const float close = std::min({top, need / static_cast<float>(left), away + std::sqrt(2.0f * brake * gap) + brake});
                // Its line fixed, it finishes the stride it is in and never speeds up again: slowing to a stop there left the
                // blow a hand's width short of a foe that hadn't moved.
                want = std::max(want, m.committed ? std::min(close, m.lungeSpeed) : close);
            }
        }
    }
    if (m.lungeSpeed < want) {
        m.lungeSpeed = std::min(want, m.lungeSpeed + accel);
    } else {
        m.lungeSpeed = std::max(want, m.lungeSpeed - brake);
    }
    if (m.lungeSpeed > most) {
        m.lungeSpeed = std::max(most, m.lungeSpeed - (stop - brake));
    }
    // Not into a wall or a trunk: a lunge that meets one stops there instead of running on the spot.
    if (m.lungeSpeed > 1e-5f) {
        const Position& at = reg.get<Position>(pawn);
        const float ahead = m.lungeSpeed + 0.2f;
        if (!combat_.motion().fits(pawn, at.x + bm->faceX * ahead, at.y + bm->faceY * ahead, at.level)) {
            m.lungeSpeed = 0.0f;
        }
    }
    if (m.lungeSpeed > 1e-5f && bm->rate > 0.0f) {
        // A running approach can carry even a stationary punch several metres. Let the normal
        // run cycle follow the sim velocity. Never hand control of movement back to the keys.
        if (m.lungeSpeed > souls_.lungeFleeSpeed * perStep) {
            bm->upper = true;
        }
        bm->pushTo = std::max(1, bm->pushTo);
        bm->pushMetres += m.lungeSpeed / std::max(1e-3f, bm->scale);
        bm->upper = true;  // keep running under the blow, with the same clip time
    }
}

float MeleeSystem::soulsLungeTop(Entity pawn, Entity target) const {
    const float away = target != kNoEntity ? std::max(0.0f, awaySpeed(pawn, target)) : 0.0f;
    return std::min(std::max(souls_.lungeTopSpeed, away + souls_.lungeCatchSpeed), std::max(souls_.lungeTopSpeed, souls_.lungeMaxSpeed));
}

bool MeleeSystem::aiLunge(Entity pawn, Entity victim) {
    entt::registry& reg = things_.registry();
    if (!souls_.enabled || !hasLunge(pawn) || !ready(pawn) || !reg.valid(victim) || !things_.spawned(victim) ||
        soulsLowTarget(pawn, victim, false) || !reg.all_of<Position>(victim)) {
        return false;
    }
    if (const Melee* m = reg.try_get<Melee>(pawn);
        m != nullptr && (now() < m->openUntil || now() < m->attackAfter || (m->kind == SoulsAttack::Running && now() < m->endedAt + souls_.aiLungeGapSteps))) {
        return false;
    }
    const float away = awaySpeed(pawn, victim);
    const bool gettingAway = away > souls_.lungeFleeSpeed;
    // Not enough breath for it: it closes in on foot. At a target running off any breath left will do (sneed 2026-12-02:
    // the chase's sprint had spent it, and the chaser only ever followed).
    if (gettingAway ? stamina(pawn) <= 0.0f : stamina(pawn) < souls_.kinds[soulsIndex(SoulsAttack::Running)].stamina) {
        return false;
    }
    if (!gettingAway && !runningPace(pawn)) {
        return false;  // a target standing its ground and an attacker not running at it: the standing attacks
    }
    const MotionClip* c = soulsFirstClip(pawn, SoulsAttack::Running);
    if (c == nullptr) {
        return false;
    }
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(victim);
    if (a.level != b.level) {
        return false;
    }
    const BodyMotionSystem& motion = combat_.motion();
    const float d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
    const float seconds = soulsWindupSeconds(pawn, SoulsAttack::Running, *c);
    const float clipStep = std::max(0.0f, motion.forwardAt(c->def, c->hitSeconds)) * motion.sizeScale(pawn);
    const float bodyExtra = std::max(0.0f, motion.bodyRadius(victim) - kPawnRadius);
    const SoulsMoveset* ms = soulsSetFor(pawn, SoulsAttack::Running);
    const float blowRoom = c->handsAhead * motion.sizeScale(pawn) + (ms != nullptr && ms->blowRoom >= 0.0f ? ms->blowRoom : souls_.blowRoom);
    const float ideal = std::max({0.55f, reach(pawn) - souls_.idealInset, blowRoom}) + bodyExtra;
    // From no further than the clip's step and the carry bring it in time (less the target's lead): what it gains on the
    // target over the wind-up at aiLungeCarryShare of the lunge's top speed, never less than keeping pace with one running
    // off (sneed 2026-12-02: the old sum went below the reach at a full-run backpedal, so it stopped and wound up a standing
    // blow instead). Running in at one standing still, not from right on top of it (the standing attacks are for that).
    const float top = soulsLungeTop(pawn, victim);
    const float lead = std::max(0.0f, away);
    const float carry = std::max(0.0f, top * souls_.aiLungeCarryShare - (gettingAway ? lead : 0.0f)) * seconds;
    const float farthest = ideal + clipStep + (gettingAway ? std::max(carry, (top - lead) * 0.5f * seconds) : carry - lead * seconds);
    const float nearest = gettingAway ? 0.0f : ideal + 0.5f * clipStep;
    if (d > farthest || d < nearest) {
        return false;
    }
    // A clear run at it: no wall or tree trunk on the straight line (the path may go round one; the lunge can't).
    for (float t = 0.25f; t < d; t += 0.25f) {
        if (!motion.fits(pawn, a.x + (b.x - a.x) * t / d, a.y + (b.y - a.y) * t / d, a.level)) {
            return false;
        }
    }
    SoulsPress press;
    press.running = true;
    return soulsAttack(pawn, victim, false, press, nullptr);
}

// ---- Advance and push-back (sneed 2026-11-29) --------------------------------------------------

float MeleeSystem::firstBlowRoom(Entity pawn) const {
    const SoulsMoveset* ms = souls_.enabled && hasMoveset(pawn) ? soulsSetFor(pawn, SoulsAttack::Light) : nullptr;
    const MotionClip* c = ms != nullptr ? soulsFirstClip(pawn, SoulsAttack::Light) : nullptr;
    if (c == nullptr || c->handsAhead <= 0.0f) {
        return 0.0f;
    }
    return c->handsAhead * combat_.motion().sizeScale(pawn) + (ms->blowRoom >= 0.0f ? ms->blowRoom : souls_.blowRoom);
}

float MeleeSystem::soulsBlowRoom(Entity pawn, const Melee& m) const {
    const BodyMotion* bm = things_.registry().try_get<BodyMotion>(pawn);
    const MotionClip* c = bm != nullptr && m.kind != SoulsAttack::None ? combat_.motion().clip(bm->clip) : nullptr;
    if (c == nullptr || c->handsAhead <= 0.0f) {
        return 0.0f;
    }
    const SoulsMoveset* ms = soulsSetFor(pawn, m.kind);
    float room = c->handsAhead * bm->scale + (ms != nullptr && ms->blowRoom >= 0.0f ? ms->blowRoom : souls_.blowRoom);
    // Getting up out of the blow, it doesn't walk its weapon, still low before it, into the one it struck. (The thrust
    // follows the body it drives back.)
    if (m.phase == MeleePhase::Recovery && m.kind != SoulsAttack::Thrust && c->weaponAfter > 0.0f) {
        room = std::max(room, c->weaponAfter * bm->scale + souls_.blowRoom + 0.5f * souls_.pushClearRoom);  // (its front foot)
    }
    return room;
}

// How far the attacker may still go forward this step: up to its target's room (a standing, living body: the fighting
// room, the thrust's closer), plus a bigger body's girth. No target, or one down or dead: no limit here (walls and
// trunks still stop the body, and BodyMotion's sweep keeps it out of every other standing body).
float MeleeSystem::soulsAdvanceRoom(Entity pawn, const Melee& m) const {
    const entt::registry& reg = things_.registry();
    if (m.target == kNoEntity || !reg.valid(m.target) || !things_.spawned(m.target) || !reg.all_of<Position>(m.target) ||
        soulsDeadBody(reg, m.target) || health_.incapacitated(m.target) || reg.all_of<KnockedDown>(m.target)) {
        return 1e9f;
    }
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(m.target);
    if (a.level != b.level) {
        return 1e9f;
    }
    const BodyMotionSystem& motion = combat_.motion();
    const float bodyExtra = std::max(0.0f, motion.bodyRadius(m.target) - kPawnRadius);
    float room = m.kind == SoulsAttack::Thrust ? souls_.thrustRoom : souls_.fightRoom;
    room = std::max(room, soulsBlowRoom(pawn, m)) + bodyExtra;
    const float d = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
    return std::max(0.0f, d - room);
}

// The step into a blow, each step of the attack's carry: what is left spread over the steps left, never past the target's
// room (what it can't go now is kept for later, when the blow has driven the target back: the attacker follows it in),
// never into a wall or a trunk (that is lost), at most lungeTopSpeed.
void MeleeSystem::soulsAdvanceCarry(Entity pawn, Melee& m) {
    // After the carry the clip's own step is still kept out of the target's room for the rest of the attack.
    const bool stepping = m.kind != SoulsAttack::None && m.phase != MeleePhase::Ready &&
                          !soulsCriticalKind(m.kind);  // (a riposte, an execution keep their own places)
    if (m.advanceSteps <= 0 && !stepping) {
        return;
    }
    entt::registry& reg = things_.registry();
    BodyMotion* bm = reg.try_get<BodyMotion>(pawn);
    if (bm == nullptr || !bm->clip.valid() || bm->freeFeet || bm->rate <= 0.0f || !reg.all_of<Position>(pawn)) {
        if (bm == nullptr || !bm->clip.valid() || bm->freeFeet) {
            m.advanceSteps = 0;  // the clip is over (or the feet are the player's): no carry without it
            m.advanceLeft = 0.0f;
        }
        return;
    }
    const float top = souls_.lungeTopSpeed / static_cast<float>(kStepsPerRealSecondAt1x);
    // The clip's own step this step counts against the room too: the carry takes back what would go past it (a lunging
    // clip's feet would walk into the body and shove it).
    float own = 0.0f;
    if (const MotionClip* c = combat_.motion().clip(bm->clip)) {
        const float next = std::min(c->seconds, bm->time + bm->rate / static_cast<float>(kStepsPerRealSecondAt1x));
        own = (combat_.motion().forwardAt(c->def, next) - combat_.motion().forwardAt(c->def, bm->time)) * bm->scale;
    }
    const float room = soulsAdvanceRoom(pawn, m);
    const float want = m.advanceSteps > 0 ? std::min(m.advanceLeft / static_cast<float>(m.advanceSteps), top) : 0.0f;
    float move = std::min(want, room - own);
    if (own > 0.0f) {
        move = std::max(move, -own);  // at most stands still: the room never pulls it back
    } else {
        move = std::max(move, 0.0f);
    }
    m.advanceSteps = std::max(0, m.advanceSteps - 1);
    // An extra step or a clip checked by the target needs the real gait underneath. Hand the legs over once
    // and keep them through recovery. The sim still owns travel and collision (freeFeet stays false).
    const bool dragging = m.kind == SoulsAttack::Thrust && m.phase == MeleePhase::Recovery;
    if (!souls_.plantedFootwork && (soulsGroundedKind(m.kind) || dragging) && std::fabs(move) > 1e-5f) {
        bm->upper = true;
    }
    if (move < -1e-5f) {
        bm->pushTo = std::max(1, bm->pushTo);
        bm->pushMetres += move / std::max(1e-3f, bm->scale);  // holds the clip's own step back at the room
    } else if (move > 1e-5f) {
        const Position& at = reg.get<Position>(pawn);
        const float ahead = move + 0.2f;
        if (!combat_.motion().fits(pawn, at.x + bm->faceX * ahead, at.y + bm->faceY * ahead, at.level)) {
            m.advanceLeft = 0.0f;  // a wall or a trunk: the rest is lost
            m.advanceSteps = 0;
            return;
        }
        bm->pushTo = std::max(1, bm->pushTo);
        bm->pushMetres += move / std::max(1e-3f, bm->scale);
        // The added step isn't in the capture. Walk it with the sim's own velocity, only
        // when it actually moves (a wall or a close target may have swallowed the step).
        // Keep leaping thrusts whole. The jab and spear thrust are grounded.
        const bool shortThrust = m.kind == SoulsAttack::Thrust && m.advanceLeft > souls_.thrustLunge * 0.5f;
        if (!souls_.plantedFootwork && m.advanceLeft > 0.15f && (soulsGroundedKind(m.kind) || shortThrust)) {
            bm->upper = true;
        }
        m.advanceLeft = std::max(0.0f, m.advanceLeft - move);
    }
    if (m.advanceSteps <= 0) {
        m.advanceLeft = 0.0f;
        // Once the added advance is over, the captured follow-through and footwork
        // can play together again. Timed shifts manage their own handover.
        const bool running = m.kind == SoulsAttack::Running && m.lungeSpeed > 1e-5f;  // its legs run on under the blow
        const bool walked = bm->walkX != 0.0f || bm->walkY != 0.0f;  // the player's legs walk under it (swingWalk)
        if (stepping && !running && !walked && !bm->upperWhileShift && bm->upper) {
            const MotionClip* attack = combat_.motion().clip(bm->clip);
            if (attack != nullptr && attack->kind == "Attack") {
                bm->upper = false;
            }
        }
    }
}

// ---- Moving while attacking (sneed 2026-12-27; docs/design/lock-on.md) ---------------------------

bool MeleeSystem::swingWalks(Entity pawn) const {
    const entt::registry& reg = things_.registry();
    const Melee* m = souls_.enabled && combat_.swingMove() != SwingMove::Off && reg.valid(pawn) ? reg.try_get<Melee>(pawn) : nullptr;
    if (m == nullptr || !m->player || m->phase == MeleePhase::Ready || m->finisher != 0 || !soulsGroundedKind(m->kind) || now() < m->stunUntil) {
        return false;
    }
    const BodyMotion* bm = reg.try_get<BodyMotion>(pawn);
    const MotionClip* c = bm != nullptr && !bm->freeFeet ? combat_.motion().clip(bm->clip) : nullptr;
    return c != nullptr && c->kind == "Attack";  // (not a stagger or a knockdown that cut the attack short)
}

float MeleeSystem::swingLightness(Entity pawn, const Melee& m) const {
    const SoulsMoveset* ms = soulsSetFor(pawn, m.kind);
    const bool strong = m.kind == SoulsAttack::Heavy || m.kind == SoulsAttack::Charged || m.kind == SoulsAttack::GuardCounter;
    return (ms != nullptr ? ms->moveShare : 1.0f) * (strong ? souls_.moveHeavy : 1.0f);
}

float MeleeSystem::soulsCancelShare(Entity pawn, const Melee& m) const {
    if (!m.player || combat_.swingMove() == SwingMove::Off || !soulsGroundedKind(m.kind)) {
        return souls_.cancelShare;
    }
    const float light = combat_.swingMove() == SwingMove::Free ? 1.0f : swingLightness(pawn, m);
    return souls_.cancelShare + (std::min(souls_.cancelShare, souls_.moveCancelShare) - souls_.cancelShare) * light;
}

float MeleeSystem::swingRoom(Entity pawn, const Melee& m) const {
    const float room = soulsAdvanceRoom(pawn, m);
    if (m.phase != MeleePhase::Windup || m.target == kNoEntity) {
        return room;
    }
    const float away = awaySpeed(pawn, m.target) / static_cast<float>(kStepsPerRealSecondAt1x);
    return room + std::clamp(away * static_cast<float>(m.stepsLeft), 0.0f, souls_.leadCloser);
}

float MeleeSystem::swingPace(Entity pawn, const Melee& m) const {
    if (combat_.swingMove() == SwingMove::Free) {
        return 1.0f;
    }
    if (m.phase == MeleePhase::Windup) {
        return m.committed ? 0.0f : souls_.moveWindup * swingLightness(pawn, m);
    }
    const float leave = std::max(1.0f, static_cast<float>(m.recoverySteps) * soulsCancelShare(pawn, m));
    const float gone = std::clamp(static_cast<float>(m.recoverySteps - m.stepsLeft) / leave, 0.0f, 1.0f);
    return (souls_.moveRecoveryFrom + (souls_.moveRecoveryTo - souls_.moveRecoveryFrom) * gone) * swingLightness(pawn, m);
}

void MeleeSystem::swingWalk(Entity pawn, float dx, float dy) {
    entt::registry& reg = things_.registry();
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.005f || !swingWalks(pawn) || !reg.all_of<Position, Posture>(pawn)) {
        return;
    }
    Melee& m = reg.get<Melee>(pawn);
    BodyMotion& bm = reg.get<BodyMotion>(pawn);
    // At nobody, not locked on and no click to go by, the wind-up can still be steered: the body comes round to the way it
    // walks, and its step into the blow with it.
    if (m.phase == MeleePhase::Windup && !m.committed && m.target == kNoEntity && m.focus == kNoEntity && !m.aimed()) {
        Posture& posture = reg.get<Posture>(pawn);
        const float most = souls_.moveTurnDegrees / static_cast<float>(kStepsPerRealSecondAt1x) * 3.14159265f / 180.0f;
        const float left = std::atan2(posture.facingX * dy - posture.facingY * dx, posture.facingX * dx + posture.facingY * dy);
        const float way = std::atan2(posture.facingY, posture.facingX) + std::clamp(left, -most, most);
        posture.facingX = std::cos(way);
        posture.facingY = std::sin(way);
    }
    const float pace = swingPace(pawn, m);
    if (pace <= 0.0f) {
        return;
    }
    dx *= pace;
    dy *= pace;
    orbitMove(pawn, dx, dy);  // locked on: sideways walks round the target, as without a swing
    const Position& at = reg.get<Position>(pawn);
    // Never nearer its target than the attack's own step may go.
    if (m.target != kNoEntity && reg.valid(m.target) && reg.all_of<Position>(m.target)) {
        const Position& to = reg.get<Position>(m.target);
        const float tx = to.x - at.x;
        const float ty = to.y - at.y;
        const float d = std::sqrt(tx * tx + ty * ty);
        const float in = d > 0.01f ? (dx * tx + dy * ty) / d : 0.0f;
        if (const float room = swingRoom(pawn, m); in > room) {
            dx -= tx / d * (in - room);
            dy -= ty / d * (in - room);
        }
    }
    // Round the others, not into them: the sweep would shove them along.
    if (!combat_.motion().bodiesClear(pawn, at.x, at.y, at.x + dx, at.y + dy, at.level)) {
        return;
    }
    bm.walkX = dx;
    bm.walkY = dy;
    bm.walkMost = len;
    // Quick enough to need them, the legs walk under the swing; slower, the planted feet step after the body (melee-feet.md).
    if (std::sqrt(dx * dx + dy * dy) * static_cast<float>(kStepsPerRealSecondAt1x) > 0.9f) {
        bm.upper = true;
    }
}

// Aiming ahead (sneed 2026-12-27: "if both ran around it was actually really hard to hit someone"): with the setting on slow
// or free, the player's step into the blow goes at where its target will be when the blow lands, and is as much longer as it
// needs to reach it there, up to leadMost. Only until the line is fixed: a dodge after that gets away.
void MeleeSystem::soulsLead(Entity pawn, Melee& m) {
    entt::registry& reg = things_.registry();
    if (things_.still(m.target) || m.chargeSteps >= 0 || !swingWalks(pawn) || m.target == kNoEntity || !reg.valid(m.target) || !things_.spawned(m.target) ||
        !reg.all_of<Position>(m.target) || soulsDeadBody(reg, m.target) || health_.incapacitated(m.target)) {
        return;
    }
    BodyMotion& bm = reg.get<BodyMotion>(pawn);
    const Position& a = reg.get<Position>(pawn);
    const Position& b = reg.get<Position>(m.target);
    const Mover* mover = reg.try_get<Mover>(m.target);
    if (a.level != b.level || mover == nullptr || combat_.rollLocked(m.target) || reg.all_of<BodyMotion>(m.target)) {
        return;  // only a walk can be judged ahead, not a roll, a stagger or a leap
    }
    const float ahead = static_cast<float>(m.stepsLeft);
    const float px = b.x + mover->vx * ahead - a.x;
    const float py = b.y + mover->vy * ahead - a.y;
    const float d = std::sqrt(px * px + py * py);
    if (d < 0.05f || (bm.walkX * px + bm.walkY * py) < 0.0f) {
        return;  // the player backs off: its keys have the say
    }
    const float most = rules_.strikeTrackDegrees * 3.14159265f / 180.0f;  // (what the blow itself still follows)
    const float left = std::atan2(bm.faceX * py - bm.faceY * px, bm.faceX * px + bm.faceY * py);
    const float way = std::atan2(bm.faceY, bm.faceX) + std::clamp(left, -most, most);
    bm.faceX = std::cos(way);
    bm.faceY = std::sin(way);
    // What its own step still covers by the blow, and what is missing to stand right for it there.
    const BodyMotionSystem& motion = combat_.motion();
    const float atBlow = bm.time + bm.rate * ahead / static_cast<float>(kStepsPerRealSecondAt1x);
    float own = (motion.forwardAt(bm.clip, atBlow) - motion.forwardAt(bm.clip, bm.time)) * bm.scale;
    if (m.advanceSteps > 0) {
        own += m.advanceLeft * std::min(1.0f, ahead / static_cast<float>(m.advanceSteps));
    }
    const float bodyExtra = std::max(0.0f, motion.bodyRadius(m.target) - kPawnRadius);
    const float ideal = std::max(std::max(0.55f, reach(pawn) - souls_.idealInset), soulsBlowRoom(pawn, m)) + bodyExtra;
    const float light = combat_.swingMove() == SwingMove::Free ? 1.0f : swingLightness(pawn, m);
    const float need = std::min(d - own - ideal, souls_.leadMost * light - m.leadUsed);
    const int steps = std::max(1, m.stepsLeft - rules_.commitSteps);
    const float move = std::min({need / static_cast<float>(steps), souls_.leadSpeed / static_cast<float>(kStepsPerRealSecondAt1x), swingRoom(pawn, m)});
    if (move <= 1e-4f || !motion.fits(pawn, a.x + bm.faceX * (move + 0.2f), a.y + bm.faceY * (move + 0.2f), a.level)) {
        return;
    }
    bm.pushTo = std::max(1, bm.pushTo);
    bm.pushMetres += move / std::max(1e-3f, bm.scale);
    m.leadUsed += move;
}

// A blow that met a body (landed, deflected or taken on its guard) drives it back (sneed 2026-11-29: "all melee attacks
// whether they land or not (blocked) but hit a target push them back"): a person-sized body (body size up to
// pushMaxBodySize) the kind's `push` steps, eased over shoveSteps; a bigger one doesn't move. The thrust drives it
// thrustPushBase plus thrustPushPerMetre for each metre it lunged: from close a quick shove, from further the body is
// carried back with the attacker (who follows it) and staggers at the end. Not a body that is down, dead or knocked down.
float MeleeSystem::pushWeight(Entity attacker, Entity victim) const {
    const float attackerKg = bodyKg(attacker);
    const float victimKg = bodyKg(victim);
    if (bodySizeOf(victim) > souls_.pushMaxBodySize && attackerKg < souls_.pushBigRatio * victimKg) {
        return 0.0f;
    }
    return strikeWeight(attackerKg, victimKg, souls_.pushWeightMost);
}

void MeleeSystem::soulsPushBack(Entity attacker, Melee& m, Entity victim) {
    entt::registry& reg = things_.registry();
    if (!souls_.enabled || !reg.valid(victim) || victim == attacker || !things_.spawned(victim) || !reg.all_of<Position>(victim) ||
        !reg.all_of<Position>(attacker) || soulsDeadBody(reg, victim) || health_.incapacitated(victim) || reg.all_of<KnockedDown>(victim)) {
        return;
    }
    const float weight = pushWeight(attacker, victim);
    if (weight <= 0.0f) {
        return;
    }
    const Position& a = reg.get<Position>(attacker);
    const Position& v = reg.get<Position>(victim);
    if (a.level != v.level) {
        return;
    }
    const bool thrust = m.kind == SoulsAttack::Thrust;
    float metres = m.kind == SoulsAttack::None ? souls_.advanceStep : souls_.kinds[soulsIndex(m.kind)].push * souls_.advanceStep;
    bool drag = false;
    if (thrust) {
        const float closed = std::sqrt((a.x - m.startX) * (a.x - m.startX) + (a.y - m.startY) * (a.y - m.startY));
        metres = std::min(souls_.thrustPushMax, souls_.thrustPushBase + souls_.thrustPushPerMetre * closed);
        drag = closed >= souls_.thrustDragFrom;
    }
    if (const SoulsMoveset* ms = m.kind != SoulsAttack::None ? soulsSetFor(attacker, m.kind) : nullptr) {
        metres *= ms->push;
        if (m.kind == SoulsAttack::Light && ms->stringLength > 0 && (m.combo + 1) % ms->stringLength == 0) {
            metres *= ms->stringLastPush;
        }
    }
    metres *= weight * (moveBlow_ != nullptr ? moveBlow_->push : 1.0f);
    if (metres <= 1e-3f) {
        return;
    }
    float dx = v.x - a.x;
    float dy = v.y - a.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len > 1e-3f) {
        dx /= len;
        dy /= len;
    } else {
        const Posture& facing = reg.get<Posture>(attacker);
        dx = facing.facingX;
        dy = facing.facingY;
    }
    // How far a body thrown off its feet's balance has to reel to stand clear of the weapon where the blow leaves it (a
    // hammer's head on the ground). A plain shove stays as it is: the next blow of the string has to reach.
    float clear = 0.0f;
    if (const BodyMotion* blow = reg.try_get<BodyMotion>(attacker); blow != nullptr && m.kind != SoulsAttack::None && !thrust) {
        if (const MotionClip* c = combat_.motion().clip(blow->clip); c != nullptr && c->weaponAfter > 0.0f) {
            const float girth = std::max(0.0f, combat_.motion().bodyRadius(victim) - kPawnRadius);
            clear = c->weaponAfter * blow->scale + souls_.blowRoom + souls_.pushClearRoom + girth - len;
        }
    }
    const int steps = drag ? souls_.thrustDragSteps : souls_.shoveSteps;
    ++pushes_;
    Melee& vm = reg.get_or_emplace<Melee>(victim);
    BodyMotion* busy = reg.try_get<BodyMotion>(victim);
    if (busy != nullptr) {
        // A guard or poise break already travels a full step in the direction of its stagger. Adding a second
        // shove translated both planted feet, and a thrust scheduled a second stumble after the first.
        const MotionClip* playing = combat_.motion().clip(busy->clip);
        if (playing != nullptr && playing->name.starts_with("Motion_Stagger") && !busy->upper && busy->scale > 0.0f) {
            const float travel = std::fabs(combat_.motion().forwardAt(playing->def, playing->seconds) * busy->scale);
            if (travel > 0.1f && clear > travel) {
                busy->scale *= std::min(souls_.pushClearMost, clear / travel);  // longer strides of the same stagger
            }
            return;
        }
    }
    if (busy == nullptr) {
        // Standing (or guarding) with nothing playing: a plain push, so the body is drawn where the sim has it.
        combat_.motion().push(victim, dx, dy, metres, steps);
        vm.shoveLeft = 0.0f;
        vm.shoveSteps = 0;
    } else {
        // In a clip of its own (its swing, a stagger, a flinch): laid over it, step by step (soulsShoves).
        if (!souls_.plantedFootwork && vm.phase != MeleePhase::Ready && (soulsGroundedKind(vm.kind) || vm.kind == SoulsAttack::None) &&
            vm.finisher == 0 && !vm.low && busy->clip.valid()) {
            busy->upper = true;
        }
        vm.shoveX = dx;
        vm.shoveY = dy;
        vm.shoveLeft = metres;
        vm.shoveSteps = steps;
    }
    if (drag) {
        m.advanceLeft += metres;
        m.advanceSteps = std::max(m.advanceSteps, steps);
        // Drag still carries the attacker, but a delayed stumble must not replace a surviving swing.
        if (vm.phase == MeleePhase::Ready) {
            vm.impaleStaggerAt = now() + steps;
            vm.impaleFromX = a.x;
            vm.impaleFromY = a.y;
        }
    }
}

// Bodies being driven back over a clip of their own: what is left over the steps left, eased toward the end.
void MeleeSystem::soulsShoves() {
    entt::registry& reg = things_.registry();
    order_.clear();
    for (const auto [pawn, m] : reg.view<Melee>().each()) {
        if (m.shoveSteps > 0) {
            order_.push_back(pawn);
        }
    }
    std::sort(order_.begin(), order_.end());
    things_.dropStill(order_);
    for (const Entity pawn : order_) {
        Melee& m = reg.get<Melee>(pawn);
        if (!things_.spawned(pawn) || !reg.all_of<Position>(pawn) || soulsDeadBody(reg, pawn) ||
            health_.incapacitated(pawn) || reg.all_of<KnockedDown>(pawn)) {
            m.shoveSteps = 0;
            m.shoveLeft = 0.0f;
            continue;
        }
        // Front-loaded: a blow's shove is fastest at once and dies away (twice the even share, less as it goes).
        const float share = std::min(1.0f, 2.0f / static_cast<float>(m.shoveSteps + 1));
        const float move = m.shoveLeft * share;
        --m.shoveSteps;
        if (move > 1e-5f) {
            combat_.motion().sweep(pawn, m.shoveX * move, m.shoveY * move);
        }
        m.shoveLeft = m.shoveSteps > 0 ? std::max(0.0f, m.shoveLeft - move) : 0.0f;
    }
}

}  // namespace colony
