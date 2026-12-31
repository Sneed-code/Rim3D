#pragma once

#include "ColonySim/Abilities.h"
#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Spares.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class CombatSystem;
class FlungSystem;
class HealthSystem;
class Map;
class MeleeSystem;
class ParkourSystem;
class PushSystem;
class Rng;
class SurgeSystem;
class StateHasher;
class Things;
struct GameTime;
struct MartialView;
struct MotionClip;
struct PushMover;

// Martial arts (sneed 2026-12-29, docs/design/martial-arts.md): moves done with a melee weapon in the hands that cost focus, a pool
// of its own beside mana and stamina (AbilitySystem keeps it, with the waits and the charges).
//
// Dash: the thrust, three times as far and very fast, through whoever and whatever gives way (Push.h). Leap: up and down on them, with
// a blow all round where it lands. Whirlwind: round and round for three seconds while walking, two-handed weapons only. SteelWind: from
// one enemy to the next too fast to follow, five at most. Every blow is an ordinary one of the weapon (MeleeSystem::moveBlow): it can
// be blocked, parried and dodged.
enum class MartialPhase : uint8_t {
    Wind,    // gathering
    Go,      // dashing, in the air, whirling, on the way to the next
    Strike,  // SteelWind: at one of them
    End,     // coming to a stand
};

// The `move` block of an Abilities def. Ours where sneed gave no number.
struct MartialNumbers {
    float range = 6.6f;     // metres
    float seconds = 0.4f;   // of the move itself
    float windUp = 0.13f;
    float recover = 0.4f;
    float speed = 45.0f;    // metres a second between two of them (SteelWind), through the air (Leap)
    float force = 1.0f;     // how much heavier it makes them (Push.h)
    float damage = 1.0f;    // times the weapon's
    float poise = 1.0f;     // times the weapon's poise damage
    float guard = 1.0f;     // times what a guard pays for it
    float push = 0.0f;      // times an ordinary blow's push
    float stop = 0.0f;      // seconds of hitstop when it lands (HitStop.h)
    float radius = 3.5f;    // Leap: metres round where it lands
    float landing = 11.0f;  // Leap: metres a second it comes down with, for the push
    float far = 0.35f;      // Leap: how much of it is left at the rim
    float around = 8.0f;    // Leap: damage to those the weapon doesn't reach, where it is strongest
    float wind = 7.0f;      // Dash: metres a second the air it drags along gives a loose thing of a kilogram
    float wake = 1.6f;      // Dash: how far to each side
    float rise = 3.5f;      // Leap: metres it can go up
    float turns = 6.0f;     // Whirlwind: times round
    float pace = 0.8f;      // Whirlwind: share of their walk
    float strike = 0.2f;    // SteelWind: seconds at each
    int strikes = 5;        // SteelWind: enemies at most
};

// One under way. Every field is saved.
struct MartialMove {
    Entity pawn = kNoEntity;
    std::string ability;
    MartialPhase phase = MartialPhase::Wind;
    int step = 0;            // steps in the phase
    int steps = 1;           // its length
    float dx = 1.0f, dy = 0.0f;  // the way it goes
    float left = 0.0f;       // metres still to go
    float pace = 1.0f;       // share of its speed it still has
    float angle = 0.0f;      // Whirlwind: radians turned so far
    float x = 0.0f, y = 0.0f;    // SteelWind: where it goes to; else where it began
    float health = 0.0f;
    bool stopped = false;    // it ran into something that stands
    bool landed = false;     // Leap: the blow is done
    int at = 0;              // SteelWind: which of them
    std::vector<Entity> targets;
    std::vector<Entity> met;  // whom it has met (this time round), sorted
};

class COLONY_API MartialSystem {
public:
    MartialSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, MeleeSystem& melee, ParkourSystem& parkour, FlungSystem& flung,
                  AbilitySystem& abilities, PushSystem& push, const DefDatabase& defs, const GameTime& time);
    void readNumbers(const TunedDefs& defs);
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setFoes(std::function<bool(Entity, Entity)> hook) { foes_ = std::move(hook); }
    // Whether something else holds their body (climbing, carrying somebody, a finisher).
    void setSpares(const Spares* spares) { spares_ = spares; }  // whom and what the moves leave alone; all else they hit (Spares.h)
    void setSurge(SurgeSystem* surge) { surge_ = surge; }  // the air a landing drives out (Surge.h, the ability's `air` block)
    void setHeld(std::function<bool(Entity)> hook) { held_ = std::move(hook); }

    const MartialNumbers* numbers(const std::string& ability) const;
    const std::vector<MartialMove>& moves() const { return moves_; }
    const MartialMove* moveOf(Entity pawn) const;

    bool carries(Entity pawn) const;  // the move moves them, not their own feet

    // Begins it, aimed at that point (with `open` that way), at `lock` if there is one.
    bool start(Entity pawn, const std::string& ability, float ax, float ay, float az, bool open, Entity lock, std::string& why);
    // Thinks better of it: a whirl ends, the others are too fast.
    void stop(Entity pawn);
    // Whom a steel wind strike would go to from here, in order (the aim display).
    std::vector<Entity> marks(Entity pawn, const AbilityDef& ability, Entity lock) const;

    // Before MeleeSystem's step.
    void step(Rng& rng);
    // Focus for every blow of theirs that landed in this step.
    void gain(const std::vector<Event>& events, size_t from);
    void write(std::vector<MartialView>& out) const;

    void hashState(StateHasher& h) const;
    std::vector<MartialMove> save() const { return moves_; }
    void restore(std::vector<MartialMove> saved);

private:
    bool foe(Entity pawn, Entity other) const;
    bool hits(Entity pawn, Entity other) const;  // everybody but whom they spare
    void begin(MartialMove& m, MartialPhase phase, float seconds);
    void finish(MartialMove& m, const MartialNumbers& n);
    bool stepOne(MartialMove& m, const AbilityDef& a, const MartialNumbers& n, Rng& rng);  // false: over
    void dash(MartialMove& m, const MartialNumbers& n, Rng& rng);
    void gust(MartialMove& m, const MartialNumbers& n, float went);  // what lies beside a dash is blown away
    void slam(MartialMove& m, const MartialNumbers& n, Rng& rng);
    void whirl(MartialMove& m, const MartialNumbers& n, Rng& rng);
    bool nextMark(MartialMove& m, const MartialNumbers& n);  // on to the next of them; false: there is none
    bool clearWay(Entity pawn, float x0, float y0, float x1, float y1, int level) const;
    bool placeBy(Entity pawn, Entity target, float fromX, float fromY, float& x, float& y) const;
    // Plays a clip of the weapon's so that its blow comes after `steps`; the body stays where the move takes it.
    void play(MartialMove& m, const MotionClip* clip, int steps, bool feetFree);
    void hold(Entity pawn, bool on, float seconds);  // the clip stands still at its blow, or goes on to its end in so long
    void face(Entity pawn, float dx, float dy) const;
    void tell(const MartialMove& m, const char* what, float x, float y, float z, float amount, Entity target = kNoEntity) const;
    void strikeFar(Entity pawn, Entity met, float damage, Rng& rng) const;
    bool first(MartialMove& m, Entity thing) const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    MeleeSystem& melee_;
    ParkourSystem& parkour_;
    FlungSystem& flung_;
    AbilitySystem& abilities_;
    PushSystem& push_;
    const DefDatabase& defs_;
    const GameTime& time_;
    std::vector<std::pair<std::string, MartialNumbers>> numbers_;
    std::vector<MartialMove> moves_;  // by pawn
    std::vector<Event>* events_ = nullptr;
    std::function<bool(Entity, Entity)> foes_;
    std::function<bool(Entity)> held_;
    const Spares* spares_ = nullptr;
    SurgeSystem* surge_ = nullptr;
};

}  // namespace colony
