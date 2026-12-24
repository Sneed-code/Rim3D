#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Sim;
class StateHasher;

// The Party Line, and the thing that rings (sneed 2026-12-23 and 12-24, docs/design/party-line.md). A colonist alone in the dark
// may be called by a voice they know. Whoever keeps answering gets worse by the day: chatty, forgetful, ringing the others, and
// in the end they walk out to it. A sealed ear ends it. People the Party Line carries off may come home changed. And there is
// the door the Party Line builds for it: the further it is, the more powers their operators have.
//
// Everything is data (Rules/PartyLineRules). Rolls come from the game's seed, the pawn and the time, never from the shared
// random numbers, so a game without the Party Line runs as it did.

// On record for a colonist who has been called.
struct CallerMark {
    Entity pawn = kNoEntity;
    int64_t lastCall = 0;  // game second
    int told = 0;          // stages the player has had a letter about
};

// A colonist carried off who will come home.
struct CallerTaken {
    Entity pawn = kNoEntity;
    int64_t goneAt = 0;
    int64_t backAt = 0;
};

struct CallerState {
    std::vector<CallerMark> marks;   // by pawn
    std::vector<CallerTaken> taken;  // in the order they went
    float door = -1.0f;              // 0 to 1; below 0: not begun to count
    int doorTold = 0;                // stages of the door told of
    int64_t night = -1;              // the night `calls` counts for (the day it began)
    int calls = 0;
    int64_t restDay = -1;            // the last morning that took sleep and names
};

class COLONY_API CallerSystem {
public:
    CallerSystem(Sim& sim, uint64_t seed);

    // A map elsewhere asks the colony's: there is one door.
    void setOwner(CallerSystem* owner) { owner_ = owner; }

    void step();

    // The Party Line got away with `captive`: it is counted for the door, and true when the captive will come home (then it is
    // off the map and kept here); false leaves it to the raid system, for good.
    bool take(const std::string& faction, Entity captive);
    bool holds(Entity pawn) const;
    // An ear of its own is sealed: no call and none of their powers reaches it.
    bool deaf(Entity pawn) const;

    float door() const;       // 0 to 1
    int doorPower() const;    // the level their operators' powers work at, 1 to 3
    void wreckDoor();         // the door itself is gone

    // Dev and tests: a call for `pawn` now. False when it can't hear one.
    bool call(Entity pawn, std::string& error);

    void forget(Entity thing);
    const CallerState& state() const { return state_; }
    void restore(CallerState state) { state_ = std::move(state); }
    void hashState(StateHasher& h) const;

private:
    struct Stage {
        float at = 0.0f;
        std::string text;
    };
    CallerMark& mark(Entity pawn);
    bool ours(Entity pawn) const;
    bool reachable(Entity pawn) const;  // could pick up now: awake, on its feet, not the player's own
    bool alone(Entity pawn) const;
    bool coming() const;                // a raid of theirs is near, or here
    void night(int64_t now);
    void course(int64_t now);
    void morning(int64_t now);
    void homecoming(int64_t now);
    void workDoor(int64_t now);
    void operators();
    std::string voice(Entity pawn, uint64_t roll) const;
    std::string nameOf(Entity pawn) const;
    void letter(const std::string& key, const std::string& text, Entity about, int kind) const;
    uint64_t roll(Entity pawn, uint64_t salt) const;

    Sim& sim_;
    const Def* rules_ = nullptr;
    uint64_t seed_ = 0;
    std::string faction_;
    DefId hediff_;
    DefId sealed_;
    std::string walkOut_;
    std::vector<Stage> stages_;
    std::vector<Stage> doors_;
    CallerState state_;
    CallerSystem* owner_ = nullptr;
    bool doorSeen_ = false;  // on this map; not saved, looked for again
};

}  // namespace colony
