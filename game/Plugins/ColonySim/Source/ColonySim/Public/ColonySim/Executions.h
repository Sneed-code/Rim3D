#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class BodyMotionSystem;
class CombatSystem;
class DefDatabase;
class HealthSystem;
class Map;
class StateHasher;
class Things;
struct Event;

// Putting someone on the ground to death (sneed 2026-12-24, docs/design/executions.md): the player's colonist presses X beside
// a downed enemy, a tap or a hold; AI fighters do it by themselves. The killer walks round to the one spot from which a whole
// recorded blow of its weapon comes down on the neck by itself, and gives that blow just as it does in a fight (BodyMotion).
// Nothing bends its arms to reach anything. The victim of a short one plays no part: out cold it lies there, awake it goes on
// crawling. In a move with a clip for the victim (`victim`) both play one recorded scene: whoever was out cold comes to for it.
// When it dies, it dies as of any wound, and Unreal's physics has the body from then on.
// The rules are data (Rules/ExecutionRules, and ExecutionMoves measured by tools/executions/blow.py).
//
// Adults only: nobody younger than kAdultAge can be executed or execute, by the player or by the AI (`adults`).

// Where the outer third of the blade comes down on a neck this high (or the point of a spear on a back): metres ahead and to the right of where the clip begins, seen the way it
// faces then, for someone 1.80 m tall.
struct ExecutionLanding {
    float height = 0.0f;
    float at = 0.0f;     // seconds
    float ahead = 0.0f;
    float right = 0.0f;
};

// Something that happens, `after` the blade lands (before it: less than 0). `cue` is its name for the sounds and the gore.
struct ExecutionBeat {
    float after = 0.0f;
    std::string cue;
    bool kill = false;   // it dies now
    bool sever = false;  // and the head comes off
    bool pin = false;    // a foot comes down on it: it crawls no further and lies limp, whether it is awake or not
    bool pierce = false; // run through: from now on it dies even if the killer is stopped
};

struct ExecutionPoint {
    float ahead = 0.0f;
    float right = 0.0f;
};

struct ExecutionMove {
    std::string name;    // "SwordBlow"
    DefId clip;          // MotionClips def
    // The victim's own part, begun this far into the killer's: awake or out cold, it plays the same. None: it just lies there.
    DefId victim;
    float victimFrom = 0.0f;
    float end = 1.0f;     // seconds into the clip: the blade is through and low, and the killer stays bent over the body like that...
    // What it is aimed at: the neck, or the side of the back low under the ribs, on the side the killer stands.
    bool ribs = false;
    float linger = 0.4f;  // ...this long (the clip only creeps on), then straightens into its stance: no turning away from it
    std::vector<ExecutionLanding> landings;  // by height
    // Which way the body may lie from its neck, degrees to the right of the way the killer faces (from, to), for a neck this high
    // (above, up to): the other ways the blade meets a shoulder first, or its feet the body.
    std::vector<std::array<float, 4>> turns;
    std::vector<ExecutionBeat> beats;  // by time
    std::vector<ExecutionPoint> room;  // where the blade comes down: no wall may be there
    std::vector<ExecutionPoint> sweep;  // where it passes at all, drawn back too: kept clear if there is a way
};

struct ExecutionKind {
    std::string name;       // "Sword"
    int quick = -1;         // indices into `moves`
    int slow = -1;
    // Which weapons it is for, so a new one has its moves without anyone naming it: by its HoldStyles, not when its label ends in
    // one of `without`. `hands` 1 or 2 and `edge` 0 (blunt) or 1 narrow both down, -1 no matter.
    std::vector<std::string> styles;
    std::vector<std::string> without;
    int hands = -1;
    int edge = -1;
};

struct ExecutionRules {
    bool enabled = true;
    float reachM = 2.1f;          // the player's colonist this near to the body's middle, or its head or feet
    float walkSpeed = 1.5f;       // metres per real second, round the body to the place
    float turnSpeed = 300.0f;     // degrees per real second
    float weakPart = 0.5f;        // someone only knocked down or stunned: one body part at most this whole
    float giveUpSeconds = 6.0f;   // the walk round the body takes longer: it lets it be
    float maxBodySize = 1.6f;
    float minBodySize = 0.5f;
    // The AI: how often it finishes someone, by whether the victim hurt it and whether it is one of the player's people.
    float aiEverySeconds = 0.5f;
    float aiRangeM = 4.0f;
    float aiSafeM = 9.0f;         // no enemy on its feet this near
    float aiChance = 0.35f;
    float aiRevengeChance = 0.8f;
    float aiOwnChance = 0.0f;     // the player's people leave the downed to the player...
    float aiOwnRevengeChance = 0.25f;  // ...but for revenge
    float aiSlow = 0.12f;         // of those it does: a long one now and then
    float aiRevengeSlow = 0.85f;
    bool aiExecutesPlayer = false;     // the colonist the player drives is never executed
    // How the victim takes it, awake: begs, defies, or says nothing (the rest).
    std::array<float, 2> begs = {0.75f, 0.5f};   // women, men
    std::array<float, 2> defies = {0.13f, 0.27f};
    std::vector<ExecutionMove> moves;
    std::vector<ExecutionKind> kinds;

    // A weapon's own `execution` (a kind's name) wins over all of that. -1: it has none, like bare hands and guns.
    int kindOf(const Def* weapon) const;
    // Whether a move under way has got so far that its victim is held down, or run through.
    bool pinned(const struct Executioner& e) const;
    // Whether the victim is playing its part (it is awake then, whatever it was before).
    bool performs(const struct Executioner& e) const;
    bool pierced(const struct Executioner& e) const;
};
COLONY_API ExecutionRules executionRulesFrom(const DefDatabase& defs);

enum class ExecutionPhase : uint8_t { Walk, Strike };
enum class ExecutionTemper : uint8_t { Begs, Defies, Silent };

// On the killer.
struct Executioner {
    Entity victim = kNoEntity;
    int move = -1;               // ExecutionRules::moves
    bool slow = false;
    bool revenge = false;
    ExecutionPhase phase = ExecutionPhase::Walk;
    int steps = 0;               // into the phase
    int beat = 0;                // the next one of the move
    bool killed = false;
    float standX = 0.0f, standY = 0.0f;  // where it gives the blow from, and the way it faces then
    float faceX = 1.0f, faceY = 0.0f;
    float hit = 1.0f;            // the blade lands this far into the clip (seconds)
    float speed = 0.0f;          // the victim's while the blow falls: a crawler crawls straight on (metres a step)
    float hurt = 0.0f;           // its hit points when it began: any less and it is broken off
};

// On the one it is done to.
struct ExecutionVictim {
    Entity by = kNoEntity;
    ExecutionTemper temper = ExecutionTemper::Silent;
    bool struck = false;         // the blow is on its way: it moves only straight on (Executions moves it)
};

// The blow is falling on it: Executions alone moves it.
bool executionHolds(const entt::registry& reg, Entity e);

// Who hurt it lately (the last four), for revenge.
struct Grudges {
    std::array<Entity, 4> by = {kNoEntity, kNoEntity, kNoEntity, kNoEntity};
};

// How a body on the ground really lies: the drawn one falls by Unreal's physics or crawls its own way, and Unreal tells the sim
// (BodyLiesCommand). `ahead`, `right` (metres, seen towards its head) and `height` above the ground: the middle of its neck
// from where the sim has it. Without it: the way it faces, on its front.
struct BodyLies {
    float headX = 1.0f, headY = 0.0f;
    bool onBack = false;
    float ahead = 0.55f, right = 0.0f, height = 0.15f;
};

class COLONY_API Executions {
public:
    Executions(Map& map, Things& things, HealthSystem& health, CombatSystem& combat);
    void setRules(ExecutionRules rules) { rules_ = std::move(rules); }
    const ExecutionRules& rules() const { return rules_; }
    void setEvents(std::vector<Event>* events) { events_ = events; }
    void setSeed(uint64_t seed) { seed_ = seed; }
    void setHostile(std::function<bool(Entity, Entity)> hostile) { hostile_ = std::move(hostile); }
    // Someone else has hold of this body, or it lies in a bed.
    void setBusy(std::function<bool(Entity)> busy) { busy_ = std::move(busy); }
    // The player's side.
    void setOwn(std::function<bool(Entity)> own) { own_ = std::move(own); }
    // An AI fighter with nothing better to do than this: it fights, isn't running, and sees no enemy on its feet within `safe`.
    void setIdle(std::function<bool(Entity, float safe)> idle) { idle_ = std::move(idle); }

    // Both are people and grown up. Everything here asks this first.
    bool adults(Entity killer, Entity victim) const;
    // Whether `victim` lies there fit to be executed by `killer` (not how far away it is).
    bool can(Entity killer, Entity victim, std::string& error) const;
    // The nearest one the player's colonist could execute now, or none.
    Entity executable(Entity pawn) const;
    bool begin(Entity killer, Entity victim, bool slow, std::string& error);
    // Breaks off, or once the victim is dead cuts the rest short.
    void stop(Entity killer);

    const Executioner* of(Entity killer) const;
    bool busy(Entity pawn) const;    // killer or victim
    void noteHurt(Entity victim, Entity attacker);
    bool hasGrudge(Entity pawn, Entity against) const;
    ExecutionTemper temperOf(Entity victim) const;

    // Carries every one of them on, after the step's fights; the two are kept from doing anything else until the next.
    void step(int64_t steps);
    void hash(StateHasher& h) const;

private:
    struct Neck {
        float x = 0.0f, y = 0.0f, height = 0.0f;
        float headX = 1.0f, headY = 0.0f;
    };
    struct Plan {
        float x = 0.0f, y = 0.0f, faceX = 1.0f, faceY = 0.0f, hit = 1.0f;
    };
    // The middle of its neck (or of its back, low at the ribs) and the way its head points, now.
    Neck neckOf(Entity victim, bool ribs = false) const;
    float crawlSpeed(Entity victim) const;  // metres a step, along the way it faces
    int moveOf(Entity killer, bool slow) const;
    // `held`: the way faced until now, kept while it is about as good as the best.
    bool planFor(Entity killer, Entity victim, const ExecutionMove& move, const Plan* held, Plan& out) const;
    float hitPoints(Entity pawn) const;
    void hold(Entity killer, Entity victim);
    bool walkTo(Entity killer, const Executioner& e);
    // The victim comes to, if it was out cold, and plays its part from where it lies.
    void rouse(Entity killer, Executioner& e, const ExecutionMove& move);
    void strike(Entity killer, Executioner& e, const ExecutionBeat& beat);
    void end(Entity killer);
    void tell(const char* cue, Entity killer, Entity victim, float x, float y, float amount, int more = 0) const;
    void aiStep(int64_t steps);

    Map& map_;
    Things& things_;
    HealthSystem& health_;
    CombatSystem& combat_;
    ExecutionRules rules_;
    std::vector<Event>* events_ = nullptr;
    uint64_t seed_ = 0;
    std::function<bool(Entity, Entity)> hostile_;
    std::function<bool(Entity)> busy_;
    std::function<bool(Entity)> own_;
    std::function<bool(Entity, float)> idle_;
};

}  // namespace colony
