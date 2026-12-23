#pragma once
// War machines' energy shields, EMP and hacking (sneed 2026-12-15, docs/design/mech-warfare.md). Components and the
// plain numbers; Sim's SimMechWarfare.cpp runs them.
//
// A machine whose Things def has an `energyShield` block carries a dome of `radius` metres round itself (the remnant
// bastion's projector stacks, the remnant sentinel's small low shield). A projectile flying in from outside the dome
// stops on it: the dome soaks the shot's damage from its hit points, and at 0 it collapses and comes back full
// `rechargeSeconds` later. Shots fired from inside go out. An EMP blast takes it down at once.
//
// An `empPulse` block (the remnant disruptor) makes the machine pulse when an enemy is within `triggerRange`: every
// enemy machine and turret within `radius` is stunned for `stunSeconds` and every enemy dome there collapses.
// A `hack` block lets it lock onto the nearest enemy machine or turret within `range` and shut it down for
// `stunSeconds`, every `cooldownSeconds`. EMP shells and grenades (an explosion def with `explosion.emp`) stun
// machines and turrets in their radius the same way (RimWorld's EMP stuns mechanoids and turrets).

#include "ColonySim/Entity.h"

namespace colony {

// On a machine with a dome (`energyShield`): its hit points now and the steps until a collapsed dome is back (0 up).
struct EnergyShield {
    float hp = 0.0f;
    int downLeft = 0;
};

// On a machine with `empPulse` or `hack`: steps until each may be used again.
struct MechAbilityWait {
    int pulseLeft = 0;
    int hackLeft = 0;
    Entity hackTarget = kNoEntity;  // the thing it holds shut down with its beam now (kNoEntity: none)
    int hackBeamLeft = 0;           // steps the beam is drawn for
};

// The stun an EMP blast with no `explosion.empStunSeconds` gives (ours: RimWorld's stun depends on the EMP damage).
inline constexpr float kEmpDefaultStunSeconds = 8.0f;
// The hack beam is drawn this long after it locks on (the target stays shut down for the hack's own stun).
inline constexpr int kHackBeamSteps = 60;

}  // namespace colony
