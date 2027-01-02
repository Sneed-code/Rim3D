#pragma once

#include "ColonySim/Abilities.h"
#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/GuardSense.h"
#include "ColonySim/Souls.h"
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
//
// Two are done with empty hands (sneed 2026-12-31). Flurry: punch, punch, kick, punch and a kick at the head in 1.1 seconds, set on one
// enemy: it follows them, drives them before it, and nothing but what throws the body itself gets them out of it. Guard: a wall of light
// before them for two seconds that takes 100 damage from the side they face; they stand, and may turn.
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
    float kick = 1.5f;      // Flurry: a kick, times a punch
    float turn = 420.0f;    // Flurry, Guard: degrees a second they turn after whom it is for
    float holds = 100.0f;   // Guard: damage it takes
    float arc = 75.0f;      // Guard: degrees to each side of the way they face
    GuardMind mind;         // Guard: when an AI does it (the `ai` block)
};

// The blows of a flurry (Rules/FlurryRules.json, measured on the clip by tools/melee/flurry.py).
struct FlurryBlow {
    float at = 0.1f;     // seconds into the clip that it lands
    float ahead = 0.5f;  // metres the fist or the sole is ahead of the hips of somebody 1.80 m tall
    float into = 0.8f;   // how much of the width of whoever it meets is before the point it stops at
    float high = 1.2f;   // metres over the ground, for that body
    bool kick = false;
    bool head = false;   // it goes for the head, wherever that is
    SoulsSwing swing = SoulsSwing::Thrust;  // how whoever it meets reels: thrown back, round, or with a stumble
    bool reels = false;
};
struct FlurryRules {
    std::string clip = "Motion_Flurry";
    float seconds = 1.1f;   // of the clip, up to the last blow
    float nearest = 0.04f;  // metres of air between the bodies at the least
    float back = 1.2f;      // metres a second they give way when they are too near
    float gains = 0.055f;   // metres a step it gets faster or slower by in one step
    float late = 0.4f;      // metres further off than it should be and the blow meets air
    std::vector<FlurryBlow> blows;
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
    float goes = 0.0f;       // Flurry: metres a step it takes them forward now
    float kick = 0.0f;       // Flurry: how high over their own ground the last kick goes, metres
    float walkX = 0.0f, walkY = 0.0f;  // Flurry: the player's own steps in this step; used up in it, not saved
};

// The wall of a guard that is up: part of a ball round their middle.
struct GuardBall {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float radius = 0.0f;  // 0: none
    float dx = 1.0f, dy = 0.0f;
    float arc = 0.0f;     // radians to each side
    float left = 0.0f;    // damage it still takes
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
    // Whether roots hold their legs and nothing else: they may still guard (the Sim knows).
    void setLegsHeld(std::function<bool(Entity)> hook) { legsHeld_ = std::move(hook); }
    // The player's own feet under a flurry, metres they would go: it lets them go `pace` of it. Used in the next step.
    void walk(Entity pawn, float dx, float dy);
    // Where a guard is to face: a place, or with `open` a way.
    void aim(Entity pawn, float ax, float ay, bool open);
    // Over at once, for a roll out of it: a flurry or a guard. True if there was one.
    bool leave(Entity pawn);
    bool flurries(Entity pawn) const { return mine(pawn, AbilityKind::Flurry) != nullptr; }
    bool steady(Entity pawn) const;    // in a flurry: only what throws the body gets them out of it
    bool guarding(Entity pawn) const;  // the wall is up
    bool standsGuard(Entity pawn) const { return mine(pawn, AbilityKind::Guard) != nullptr; }  // also raising it and letting it go
    bool turnsItself(Entity pawn) const;
    GuardBall guardBall(Entity pawn) const;
    // What of a blow from there gets past their guard; with no amount only the question: -1 if one is up toward it, else 0.
    float pastGuard(Entity pawn, float amount, float fromX, float fromY);
    // The first guard across that way: whose, and at what share of it.
    Entity guardAcross(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float maxT, float& t) const;
    bool anyGuard() const;
    // A shot stops on it there and takes that much of it. False, nothing taken: it is more than the guard can take.
    bool guardTakes(Entity pawn, float amount, float x, float y, float z);

    // Thinks better of it: a whirl, a flurry or a guard ends, the others are too fast.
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
    void flurry(MartialMove& m, const MartialNumbers& n, Rng& rng);
    void flurryBlow(MartialMove& m, const MartialNumbers& n, const FlurryBlow& b, Rng& rng);
    Entity flurryTarget(Entity pawn, float dx, float dy, float range, float half, bool anybody) const;
    float flurryRoom(const MartialMove& m, const FlurryBlow& b, Entity target) const;  // how far off the two middles are to be
    void turnTo(MartialMove& m, float dx, float dy, float perStep) const;
    void handsAway(const MartialMove& m, const AbilityDef& a, const MartialNumbers& n);
    bool handsReady(Entity pawn, const AbilityDef& a) const;
    const MartialMove* mine(Entity pawn, AbilityKind kind) const;
    MartialMove* mine(Entity pawn, AbilityKind kind) { return const_cast<MartialMove*>(static_cast<const MartialSystem*>(this)->mine(pawn, kind)); }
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
    FlurryRules flurry_;
    float flurryKicks(const MartialMove& m, const MartialNumbers& n) const;  // how much of the last kick's height the leg has, 0 to 1
    std::vector<MartialMove> moves_;  // by pawn
    std::vector<Event>* events_ = nullptr;
    std::function<bool(Entity, Entity)> foes_;
    std::function<bool(Entity)> held_;
    std::function<bool(Entity)> legsHeld_;
    const Spares* spares_ = nullptr;
    SurgeSystem* surge_ = nullptr;
};

}  // namespace colony
