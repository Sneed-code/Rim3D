#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;

// The timed parry (sneed 2026-12-29; docs/design/parry.md). Everybody with a melee weapon in hand has it. No pose is held:
// a press counts for `windowSteps`, and a blow that lands in that time from in front is met by the weapon. The press takes
// stamina; one that met nothing has to wait `missSteps`. A clean parry stops the blow and makes the attacker reel; a blow
// far too strong for the weapon (`gapFrom` times its base damage) is only softened.
//
// Every number is an entry { value, min, max, name, note } of data/defs/Rules/ParryRules.json, and can be changed while the
// game runs (MeleeSystem::setParryRule).
struct ParryRules {
    bool enabled = false;  // a game with no ParryRules def has no parry
    int windowSteps = 9;
    float staminaCost = 15.0f;
    int missSteps = 24;
    float facingDegrees = 80.0f;
    int staggerSteps = 20;
    float staggerMaxSize = 2.5f;
    bool opensRiposte = false;
    int counterSteps = 24;
    bool noAnswerMoves = true;
    bool whileStaggered = true;
    bool duringRecovery = true;
    bool duringWindup = false;
    float gapFrom = 3.0f;
    bool gapCountsAttack = false;
    float gapTaken = 0.5f;
    float gapPoise = 0.5f;
    bool gapStaggers = false;
    float fullPoise = 0.0f;
    bool ai = true;
    float aiChanceLow = 0.0f;
    float aiChanceHigh = 0.5f;
    int aiMissLow = 9;
    int aiMissHigh = 5;
    int raiseSteps = 5;
    int returnSteps = 7;
};

// Reads the whole def; what it doesn't have stays as it is.
COLONY_API void readParryRules(const DefDatabase& defs, ParryRules& rules);
// Sets one by its name in the def (on/off ones: 0 is off). False if there is no such number.
COLONY_API bool setParryRule(ParryRules& rules, const std::string& name, double value);
// One's value now (on/off ones 0 or 1). False if there is no such number.
COLONY_API bool getParryRule(const ParryRules& rules, const std::string& name, double& value);

// The ONE rule for a blow too strong to stop: how many times the defender's weapon the attacker's blow is, by base damage
// (the def's power, before skill, quality and material). Change it here to define the gap another way.
COLONY_API float parryGap(float attackerBase, float defenderBase);

// On a pawn that has parried or tried to. Saved with Melee.
struct ParryState {
    int64_t from = -1;       // the step of its last press; -1 never
    int64_t until = -1;      // a blow landing up to and including this step is met
    int64_t again = 0;       // no press before this step
    int64_t planAt = 0;      // a computer fighter means to press at this step; 0 it doesn't
    Entity planFor = kNoEntity;
    // Its last parry, for the picture.
    int64_t metAt = -1;
    Entity metWho = kNoEntity;
    bool metPart = false;    // it only softened the blow
    bool touched() const { return from >= 0 || planAt != 0 || metAt >= 0; }
};

// What the picture needs of a parry (the snapshot): steps until the weapons meet (0 to raiseSteps, -1 none coming), and
// steps since they last met (-1: not lately).
struct ParryView {
    int in = -1;
    int since = -1;
    Entity foe = kNoEntity;
    bool part = false;
};

}  // namespace colony
