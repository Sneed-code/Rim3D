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

// Putting someone on the ground to death (sneed 2026-12-24, 12-25: "do long only as X"; docs/design/executions.md): the player's
// colonist presses X beside a downed enemy; AI fighters do it by themselves. The killer walks up as anybody walks. Whoever lies on
// the back and has to lie on the front is pushed over with the foot first. Then the two of them play one scene of two clips that
// were made for each other: whoever was out cold comes to for it. The clip of the killer begins at one place beside the body, worked
// out from both their sizes so that the weapon lands where it should. When the victim dies, it dies as of any wound, and Unreal's
// physics has the body from then on.
// The rules are data (Rules/ExecutionRules; Rules/ExecutionMoves, written from the clips by tools/executions/togame.py: a clip is
// swapped for another by that one command, nothing here knows any of them).
//
// Adults only: nobody younger than kAdultAge can be executed or execute, by the player or by the AI (`adults`).

// Something that happens so many seconds into the killer's clip. `cue` is its name for the sounds and the gore.
struct ExecutionBeat {
    float at = 0.0f;
    std::string cue;     // "beg": the victim pleads, defies or keeps silent, as it is made
    bool kill = false;   // it dies now
    bool sever = false;  // and the head comes off
    bool pierce = false; // too badly hurt to live: from now on it dies even if the killer is stopped
};

// Metres on the ground, seen from the victim's hips toward its head.
struct ExecutionPoint {
    float ahead = 0.0f;
    float right = 0.0f;
};

// Where the killer's clip begins, for two people 1.80 m tall. `spot` is what the weapon (or fist, or foot) meets on the body and
// `weapon` how far that is from the killer's hands: the first grows with the victim, the second not at all, the rest with the killer.
struct ExecutionStand {
    ExecutionPoint at;
    ExecutionPoint spot;
    ExecutionPoint weapon;
    float turn = 0.0f;  // the way the killer faces, degrees to the right of the way the victim's head points
};

struct ExecutionMove {
    std::string name;    // "Slash2"
    DefId clip;          // MotionClips def
    DefId victim;        // the victim's own part, begun this far into the killer's: awake or out cold, it plays the same
    float victimFrom = 0.0f;
    float end = 1.0f;    // seconds: the killer is done and has its body back
    ExecutionStand stand;
    // It begins with the victim on its front. Someone on the back is pushed over first (`push`, the killer's clip for that, as its hands
    // hold this weapon); or, where the move turns the victim over anyway, comes in at that moment of the victim's part (`joinBack`, seconds).
    DefId push;
    float joinBack = -1.0f;
    std::vector<ExecutionBeat> beats;   // by time
    std::vector<ExecutionPoint> room;   // where the weapon passes: no wall may be there
};

// The killer pushes someone over with the foot, from the back onto the front.
struct ExecutionTurn {
    DefId victim;
    float victimFrom = 0.0f;
    float end = 2.0f;
    ExecutionStand stand;
    std::vector<ExecutionBeat> beats;
};

struct ExecutionKind {
    std::string name;       // "Sword2"
    int move = -1;          // index into `moves`
    // Which weapons it is for, so a new one has its move without anyone naming it: by its HoldStyles, and by whether its label ends in
    // one of `named` (empty: any). `hands` 1 or 2 and `edge` 0 (blunt) or 1 narrow both down, -1 no matter. The first that fits is it.
    std::vector<std::string> styles;
    std::vector<std::string> named;
    int hands = -1;
    int edge = -1;
    bool bare = false;      // for bare hands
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
    bool aiExecutesPlayer = false;     // the colonist the player drives is never executed
    // How the victim takes it, awake: begs, defies, or says nothing (the rest).
    std::array<float, 2> begs = {0.75f, 0.5f};   // women, men
    std::array<float, 2> defies = {0.13f, 0.27f};
    std::vector<ExecutionMove> moves;
    ExecutionTurn turn;
    std::vector<ExecutionKind> kinds;

    // A weapon's own `execution` (a kind's name) wins over all of that; none: bare hands. -1: it has none, like guns.
    int kindOf(const Def* weapon) const;
    // Whether the victim is playing its part (it is awake then, whatever it was before).
    bool performs(const struct Executioner& e) const;
    bool pierced(const struct Executioner& e) const;
};
COLONY_API ExecutionRules executionRulesFrom(const DefDatabase& defs);

// Walk: to where it pushes the victim over, or to where the scene begins. Turn: it pushes. Strike: the scene.
enum class ExecutionPhase : uint8_t { Walk, Strike, Turn };
enum class ExecutionTemper : uint8_t { Begs, Defies, Silent };

// On the killer.
struct Executioner {
    Entity victim = kNoEntity;
    int move = -1;               // ExecutionRules::moves
    bool revenge = false;
    ExecutionPhase phase = ExecutionPhase::Walk;
    bool turned = false;         // the victim has been pushed over, and holds still there until the scene begins
    bool joined = false;         // on its back already: it came into its part later (joinBack)
    int steps = 0;               // into the phase
    int beat = 0;                // the next one of the move (or of the turn)
    bool killed = false;
    float standX = 0.0f, standY = 0.0f;  // where its clip begins, and the way it faces then
    float faceX = 1.0f, faceY = 0.0f;
    float slideX = 0.0f, slideY = 0.0f;  // the victim's hips ease this far (metres) to where its clip has them; on the walk: how far clear of a wall
    int slide = 0;                       // so many steps more...
    int slideOver = 1;                   // ...of so many
    float speed = 0.0f;          // a crawler goes straight on until its part begins (metres a step)
    float hurt = 0.0f;           // its hit points when it began: any less and it is broken off
};

// On the one it is done to.
struct ExecutionVictim {
    Entity by = kNoEntity;
    ExecutionTemper temper = ExecutionTemper::Silent;
    bool struck = false;         // from the push or the scene on: Executions alone moves it
};

// The blow is falling on it: Executions alone moves it.
bool executionHolds(const entt::registry& reg, Entity e);
// One of them is putting the other to death.
bool executionPair(const entt::registry& reg, Entity a, Entity b);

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
    bool begin(Entity killer, Entity victim, std::string& error);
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
    struct Lying {
        float hipX = 0.0f, hipY = 0.0f;    // where its hips really are
        float neckX = 0.0f, neckY = 0.0f;
        float headX = 1.0f, headY = 0.0f;  // the way its head points
        bool onBack = false;
    };
    struct Plan {
        float x = 0.0f, y = 0.0f, faceX = 1.0f, faceY = 0.0f;
        float pullX = 0.0f, pullY = 0.0f;  // the victim comes this far that way
    };
    Lying lyingOf(Entity victim) const;
    float crawlSpeed(Entity victim) const;  // metres a step, along the way it faces
    int moveOf(Entity killer) const;
    bool pushesFirst(const Executioner& e, const ExecutionMove& move) const;
    Plan standOf(Entity killer, Entity victim, const ExecutionStand& stand, float hipX, float hipY, float headX, float headY) const;
    // Where it goes next; false: there is no room for it.
    bool planFor(Entity killer, const Executioner& e, Plan& out) const;
    bool fits(Entity body, const Plan& plan, DefId clip, float seconds) const;
    bool reaches(Entity killer, Entity victim, const Plan& plan) const;
    float hitPoints(Entity pawn) const;
    void hold(Entity killer, Entity victim);
    bool walkTo(Entity killer, const Executioner& e);
    // The victim comes to, if it was out cold, and plays its part from where it lies.
    void rouse(Entity killer, Executioner& e, DefId clip, float from);
    void begins(Entity killer, Executioner& e, DefId clip, const ExecutionMove& move);
    void pace(Executioner& e, float t, const ExecutionMove& move);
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
