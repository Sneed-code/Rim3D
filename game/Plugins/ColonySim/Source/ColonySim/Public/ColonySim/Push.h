#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace colony {

class CombatSystem;
class FlungSystem;
class HealthSystem;
class Map;
class MeleeSystem;
class Things;
class ThrowSystem;

// The one rule for running into something on purpose (sneed 2026-12-29: "you push through most things - limited with weight / size
// so you can punch through weaker structures or enemies of enemy size but not massive things"; docs/design/pushing.md).
//
// Whatever moves has a weight, a speed and a force of its own on top (a martial art's). Whatever is met has a weight, and either
// feet to stand on (poise) or a hold in the ground (hit points). Momentum is shared as everywhere else (ThrowSystem, FlungSystem):
// what comes out is one of four. The flight of whoever goes down is ThrowSystem's, of loose things FlungSystem's.
enum class PushOutcome : uint8_t {
    Stop,     // it stands; the one who came is stopped and thrown back a little
    Shove,    // it gives ground, on its feet
    Down,     // off its feet
    Through,  // off its feet or broken down, and the one who came goes on through
};

// Rules/PushRules. All ours, but that they are to go by weight, size and poise.
struct PushRules {
    float give = 0.2f;          // how much of the blow springs back
    float stopShare = 0.3f;     // the comer would keep less than this share of its speed: it is stopped
    float throughShare = 0.42f;  // ...and at least this: it goes on through whoever it took off their feet
    float downSpeed = 7.0f;     // metres a second it takes to put somebody of ordinary poise off their feet
    float shoveSpeed = 0.9f;    // and to make them give ground
    float steadyPoise = 10.0f;  // ordinary poise
    float steadyLeast = 0.4f;
    float steadyMost = 3.0f;
    float shovePerSpeed = 0.22f;  // metres given for each metre a second
    float shoveMost = 1.8f;
    float throwMost = 7.5f;     // metres a second somebody is thrown at, at most
    float lift = 0.22f;         // of that also upwards
    float joulesPerHitPoint = 90.0f;  // energy it takes to break a hit point's worth of what is built
    float hurtShare = 0.5f;     // of that energy, what a thing that holds takes as harm
    float wideFactor = 0.6f;    // a building of several squares holds this much more for each square more
    float back = 0.45f;         // metres the one who is stopped bounces off
    static PushRules read(const TunedDefs& defs);
};

struct PushMover {
    float kg = 75.0f;
    float speed = 0.0f;   // metres a second
    float force = 1.0f;   // how much heavier the move makes them
};

struct PushTarget {
    float kg = 75.0f;
    float steady = 1.0f;    // poise as a share of an ordinary man's, 1: he
    bool lies = false;
};

struct PushResult {
    PushOutcome outcome = PushOutcome::Stop;
    float speed = 0.0f;   // metres a second given to what was met
    float keeps = 0.0f;   // share of its speed the comer keeps
};

namespace push {
// Somebody on their feet.
COLONY_API PushResult meet(const PushRules& rules, const PushMover& mover, const PushTarget& target);
// Something fixed with so many hit points: broken through or not, and the hit points it loses.
COLONY_API PushResult meetFixed(const PushRules& rules, const PushMover& mover, float hitPoints, float& harm);
}  // namespace push

class COLONY_API PushSystem {
public:
    PushSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, MeleeSystem& melee, ThrowSystem& thrown, FlungSystem& flung,
               const DefDatabase& defs);
    void readNumbers(const TunedDefs& defs);
    const PushRules& rules() const { return rules_; }
    void setUnseat(std::function<void(Entity)> hook) { unseat_ = std::move(hook); }

    float massOf(Entity pawn) const;    // with what they wear and carry in the hand
    PushTarget targetOf(Entity pawn) const;
    // What would come of it, and doing it. (dx, dy): the way it is pushed, unit length.
    PushResult tryPawn(const PushMover& mover, Entity met) const;
    PushResult pawn(Entity by, const PushMover& mover, Entity met, float dx, float dy);
    PushResult built(Entity by, const PushMover& mover, Entity building, float dx, float dy, float z);
    // Trees: a young one snaps.
    PushResult tree(const PushMover& mover, float x, float y, int level, float dx, float dy);

    uint64_t throughs() const { return throughs_; }
    uint64_t stops() const { return stops_; }

private:
    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    MeleeSystem& melee_;
    ThrowSystem& thrown_;
    FlungSystem& flung_;
    const DefDatabase& defs_;
    PushRules rules_;
    std::function<void(Entity)> unseat_;
    uint64_t throughs_ = 0;
    uint64_t stops_ = 0;
};

}  // namespace colony
