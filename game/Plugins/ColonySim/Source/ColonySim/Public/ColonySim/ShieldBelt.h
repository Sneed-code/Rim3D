#pragma once
// Shield belts (sneed 2026-12-26, docs/design/shield-belts.md): RimWorld's personal shield. Components and the plain
// numbers; Sim's SimShieldBelts.cpp runs them and CombatSystem asks it (setBeltTest) for every shot and blast that
// reaches a pawn.
//
// The field is up while the wearer's hands hold no ranged weapon: with a melee weapon or bare hands, not while throwing
// or casting. It is a ball round the whole wearer (Sim::beltBubble) and stops whole, on its surface, whatever flies
// into it (bullets, arrows, thrown weapons and things), and a blast's shock, and loses that much charge. A hit bigger than the charge is still stopped, but the belt breaks: no field until
// it has charged up again from nothing, 5 real minutes at normal speed. Blows, flames, gas and cold go through; an EMP or
// lightning breaks it at once. Each belt def has a `shield` block; quality scales what it holds (`QualityRules` levels'
// `shieldEnergy`).

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <vector>

namespace colony {

// On a shield belt somebody has worn (none: full and off). It charges only while worn.
struct BeltCharge {
    float fill = 1.0f;     // share of what it holds, 0 to 1
    bool broken = false;   // run out: no field until it is full again
    int raise = 0;         // steps the wearer's hands have been free of anything that shoots; the field is up at raiseSteps
};

// What reaches a pawn that a belt may stop.
struct BeltHit {
    Entity pawn = kNoEntity;
    float damage = 0.0f;  // before armour
    float x = 0.0f;       // where on the body, or a blast's centre
    float y = 0.0f;
    float z = 0.0f;
    bool shock = false;   // electric: stopped, but it always breaks the belt
};
// A thrown or falling thing slower than this (metres a second) goes through the field.
inline constexpr float kBeltStopsSpeed = 8.0f;
// The field: a ball round the wearer.
struct BeltBubble {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float radius = 0.0f;  // 0: none
};
// What comes at a field. A Shell comes down from the sky, past belts and most domes. A Burst (a rocket, a fireball) goes off on
// the field, and its blast, not its blow, costs a belt charge. A Parcel (cold air) goes through belts.
enum class FieldFlyer : uint8_t { Shot, Shell, Burst, Parcel };
enum class BeltResult : uint8_t { None, Stopped, Broke };  // Broke: stopped too, and the field is gone

// A belt def's numbers.
struct BeltStats {
    bool valid = false;
    float holds = 0.0f;       // damage a normal one stops: `energyMax` / `energyPerDamage` (RimWorld: 110 / 3.3 = 33)
    int rechargeSteps = 1;    // from nothing to full
    int raiseSteps = 0;
    float size = 1.0f;        // the field's radius, times the ordinary one
};

class COLONY_API BeltModel {
public:
    explicit BeltModel(const DefDatabase& defs);
    bool isBelt(DefId def) const { return def.valid() && def.value < belts_.size() && belts_[def.value].valid; }
    const BeltStats& stats(DefId def) const;
    // What a belt of this quality level (Quality) holds, in damage.
    float holds(DefId def, int quality) const;

private:
    std::vector<BeltStats> belts_;  // by Things DefId value
    std::vector<float> quality_;
    BeltStats none_;
};

}  // namespace colony
