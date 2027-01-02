#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <string>
#include <string_view>
#include <vector>

namespace colony {

class DefDatabase;

// Hitstop (sneed 2026-12-31; docs/design/hitstop.md): on a solid melee hit the two fighters, and only they, stand still for a
// few hundredths of a second. It is no trick of the picture: their bodies, swings, parry windows and every other clock of
// theirs wait (Things::holdStill), the world goes on. How long follows the weapon and how hard it was swung.
//
// Every number is an entry { value, min, max, name, note } of data/defs/Rules/HitStopRules.json and can be changed while the
// game runs (MeleeSystem::setHitStopRule).
struct HitStopRules {
    bool enabled = false;  // a game with no HitStopRules def has none
    // Seconds for a heavy blow that lands, by what it is struck with.
    float fists = 0.015f;
    float light = 0.015f;    // a knife: any weapon up to `lightMass`
    float blade = 0.04f;     // one hand, sharp
    float club = 0.05f;      // one hand, blunt
    float spear = 0.04f;
    float twoHand = 0.06f;
    float hammer = 0.09f;    // two hands, blunt
    float bigBody = 0.08f;   // the claws, teeth and arms of a body of `bigFrom` or more
    float lightMass = 0.7f;  // kilograms
    float bigFrom = 2.0f;    // body size
    // Times that, by the attack.
    float lightAttack = 0.35f;
    float heavyAttack = 1.0f;
    float chargedAttack = 1.3f;
    float runningAttack = 1.0f;
    float jumpAttack = 1.15f;
    float rollAttack = 0.6f;
    float counterAttack = 1.15f;
    float criticalAttack = 1.3f;
    float stringLast = 1.0f;  // the finishing blow of a string of light ones
    // Times that, by what became of the blow.
    float blocked = 0.6f;
    float armour = 0.4f;
    float most = 0.15f;       // never longer, seconds
    int restSteps = 8;        // the same body doesn't stop again for so long after one
    float range = 25.0f;      // metres from somebody the player controls; further off nobody stops
    bool others = true;       // fights the player has no part in
};

COLONY_API void readHitStopRules(const DefDatabase& defs, HitStopRules& rules);
// Sets one by its name in the def (on/off ones: 0 is off). False if there is no such number.
COLONY_API bool setHitStopRule(HitStopRules& rules, const std::string& name, double value);
COLONY_API bool getHitStopRule(const HitStopRules& rules, const std::string& name, double& value);

// Whole steps (1/30 s) for so many seconds at the player's strength (1 as it is, 0 off); under half a step is none.
COLONY_API int hitStopSteps(const HitStopRules& rules, float seconds, float strength);

// One body to be held, asked for by a blow; Sim puts them on Things at the end of the step.
struct HitHold {
    Entity who = kNoEntity;
    int steps = 0;
};

}  // namespace colony
