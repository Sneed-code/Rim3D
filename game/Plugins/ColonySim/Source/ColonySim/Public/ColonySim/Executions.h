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
// a downed enemy, a tap for a quick kill and a hold for a long one; AI fighters do it by themselves. The killer walks round the
// body to its place, drags the body clear first if a wall is in the way, and then the two play one captured motion together.
// The rules are data (Rules/ExecutionRules, and ExecutionMoves written by tools/executions/export.py): a kind of weapon has a
// quick and a long move, so a new weapon gets both from the way it is held.
//
// Adults only: nobody younger than kAdultAge can be executed or execute, by the player or by the AI (`adults`).

// Where a body is during a move, `t` seconds into it: metres ahead of and to the right of the victim's hips as it first lies,
// seen towards its head, for people 1.80 m tall, and which way it faces from there (degrees to the right).
struct ExecutionKey {
    float t = 0.0f;
    float ahead = 0.0f;
    float right = 0.0f;
    float turn = 0.0f;
};

// Something that happens in a move. `cue` is its name for the sounds and the gore ("throat", "sever", "stab"...).
struct ExecutionBeat {
    float at = 0.0f;
    std::string cue;
    bool kill = false;   // it dies now
    bool sever = false;  // and the head comes off
};

struct ExecutionPoint {
    float ahead = 0.0f;
    float right = 0.0f;
};

struct ExecutionMove {
    std::string name;       // "SlashQuick"
    DefId motion;           // Motions def: the two clips
    float seconds = 1.0f;
    std::vector<ExecutionKey> killer;
    std::vector<ExecutionKey> victim;
    std::vector<ExecutionBeat> beats;  // by time
    std::vector<ExecutionPoint> room;  // where the weapon swings low enough to strike a wall
};

struct ExecutionKind {
    std::string name;       // "Slash"
    int quick = -1;         // indices into `moves`
    int slow = -1;
    // Which weapons it is for, so a new one has its moves without anyone naming it: by a word its label ends in ("breach axe",
    // "zeushammer"), else by its HoldStyles. `hands` 1 or 2 and `edge` 0 (blunt) or 1 narrow both down, -1 no matter.
    std::vector<std::string> words;
    std::vector<std::string> styles;
    int hands = -1;
    int edge = -1;
};

struct ExecutionRules {
    bool enabled = true;
    float reachM = 2.1f;          // the player's colonist this near to the body's middle, or its head or feet
    float walkSpeed = 1.5f;       // metres per real second, round the body to the place
    float turnSpeed = 300.0f;     // degrees per real second
    float dragSpeed = 0.85f;
    float grabSeconds = 0.8f;     // bending down and taking hold (one that lies on its back is rolled over by the arm)
    float releaseSeconds = 0.35f;
    float dragMaxM = 3.0f;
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
    int fists = -1;
    int guns = -1;
    // Taking hold of a body and going backwards with it (Motions defs): by the wrists, by the ankles; and how far its middle is
    // from the killer's meanwhile, for people 1.80 m tall.
    std::array<DefId, 2> grab;
    std::array<DefId, 2> drag;
    std::array<float, 2> dragArm = {1.63f, 1.46f};

    // A weapon's own `execution` (a kind's name) wins over all of that. Null: bare hands. -1 none.
    int kindOf(const Def* weapon, bool gun) const;
};
COLONY_API ExecutionRules executionRulesFrom(const DefDatabase& defs);

enum class ExecutionPhase : uint8_t { Walk, Grab, Drag, Release, Strike };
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
    bool dragged = false;        // the body has been brought to its place
    bool feet = false;           // held by the ankles, not the wrists
    float bodyX = 0.0f, bodyY = 0.0f;  // where its hips will be and which way its head
    float headX = 1.0f, headY = 0.0f;
    float dragX = 0.0f, dragY = 0.0f;  // where the killer lets go of it
    float grabX = 0.0f, grabY = 0.0f;  // where it takes hold
    float hurt = 0.0f;           // its hit points when it began: any less and it is broken off
};

// On the one it is done to.
struct ExecutionVictim {
    Entity by = kNoEntity;
    ExecutionTemper temper = ExecutionTemper::Silent;
};

// Who hurt it lately (the last four), for revenge.
struct Grudges {
    std::array<Entity, 4> by = {kNoEntity, kNoEntity, kNoEntity, kNoEntity};
};

// How a body on the ground really lies: the drawn one falls by Unreal's physics, and Unreal tells the sim once it is still
// (BodyLiesCommand). Without it: the way it faces, on its front.
struct BodyLies {
    float headX = 1.0f, headY = 0.0f;
    bool onBack = false;
};

// Where the two stand now, for drawing.
struct ExecutionView {
    DefId motion;
    float seconds = 0.0f;
    float killerX = 0.0f, killerY = 0.0f, killerFaceX = 1.0f, killerFaceY = 0.0f;
    float victimX = 0.0f, victimY = 0.0f, victimFaceX = 1.0f, victimFaceY = 0.0f;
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
    bool view(Entity killer, ExecutionView& out) const;
    void noteHurt(Entity victim, Entity attacker);
    bool hasGrudge(Entity pawn, Entity against) const;
    ExecutionTemper temperOf(Entity victim) const;

    // Carries every one of them on, after the step's fights; the two are kept from doing anything else until the next.
    void step(int64_t steps);
    void hash(StateHasher& h) const;

private:
    struct Plan {
        bool drag = false;
        bool feet = false;
        float bodyX = 0.0f, bodyY = 0.0f, headX = 1.0f, headY = 0.0f;
        float grabX = 0.0f, grabY = 0.0f, letX = 0.0f, letY = 0.0f;
    };
    bool planFor(Entity killer, Entity victim, const ExecutionMove& move, Plan& out) const;
    bool roomFor(const ExecutionMove& move, float scale, float bodyX, float bodyY, float headX, float headY, int level) const;
    float scaleOf(Entity killer, Entity victim) const;
    float hitPoints(Entity pawn) const;
    void hold(Entity killer, Entity victim);
    bool walkTo(Entity killer, Executioner& e, float x, float y, float faceX, float faceY);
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
