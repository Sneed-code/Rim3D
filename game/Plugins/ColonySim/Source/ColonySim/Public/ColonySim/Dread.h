#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class AbilitySystem;
class CombatSystem;
class DefDatabase;
class HealthSystem;
class Rng;
class StateHasher;
class Things;

// Psychic scream (sneed 2026-12-27, docs/design/abilities.md "Psychic scream"): a mind lets go of its terror all at once. It runs out
// from the head as a front, a cone ahead of the caster, and takes every living enemy it reaches and can get at in a straight line.
// Whoever it takes flinches, then cowers where they are or runs a short way and cowers there, until it has worn off. It does no harm.
// Machines, turrets, whoever is deaf to minds and one's own people feel nothing.

// The numbers of an ability of this kind (its def's `spell` block).
struct DreadNumbers {
    std::string ability;
    float reach = 12.0f;      // metres
    float angle = 35.0f;      // degrees to each side of the way it goes
    float speed = 40.0f;      // metres a second its front runs
    int life = 135;           // steps the terror lasts
    int flinch = 9;           // steps of it in which nobody does anything yet
    float cowerNear = 0.85f;  // the share that cowers right in front of the caster...
    float cowerFar = 0.35f;   // ...and at the end of its reach; the others run
    float run = 14.0f;        // metres they run at most before they cower too
};

// The front on its way, and a while after it is through for the eye. Every field is saved.
struct DreadWave {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    std::string ability;
    float x = 0.0f, y = 0.0f, z = 0.0f;     // the head it came from
    float dx = 1.0f, dy = 0.0f, dz = 0.0f;  // the way it goes, 1 long
    int level = 0;
    int age = 0;                            // steps
    std::vector<Entity> met;                // whom it has reached already
};

// On whoever is out of their mind with fear. Every field is saved.
struct Terrified {
    int stepsLeft = 0;
    int stepsMost = 0;
    int flinch = 0;        // steps before a runner runs
    bool cowers = false;   // held where they are; else they run
    float fromX = 0.0f, fromY = 0.0f;  // from there
    float runLeft = 0.0f;  // metres they still run
};

class COLONY_API DreadSystem {
public:
    DreadSystem(Things& things, CombatSystem& combat, HealthSystem& health, AbilitySystem& abilities, const DefDatabase& defs);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Whether the second is an enemy of the first (FighterSystem::foes); how open a mind is (0: deaf to it).
    void setFoes(std::function<bool(Entity, Entity)> hook) { foes_ = std::move(hook); }
    void setSensitivity(std::function<float(Entity)> hook) { sensitivity_ = std::move(hook); }
    // Whether nothing solid is between there and somebody.
    void setClear(std::function<bool(float x, float y, float z, int level, Entity from, Entity to, float tx, float ty, float tz)> hook) { clear_ = std::move(hook); }
    // Holds somebody still for so many steps (ResonanceSystem::stun); sends them running, and says how far (0: there is no way);
    // and what to do once it is over.
    void setStun(std::function<void(Entity, int steps)> hook) { stun_ = std::move(hook); }
    void setRun(std::function<float(Entity, float fromX, float fromY, float most, float turn)> hook) { run_ = std::move(hook); }
    void setOver(std::function<void(Entity)> hook) { over_ = std::move(hook); }
    // Told of everybody it takes: who did it.
    void setShaken(std::function<void(Entity pawn, Entity by)> hook) { shaken_ = std::move(hook); }

    const DreadNumbers* numbers(const std::string& ability) const;
    const std::vector<DreadWave>& waves() const { return waves_; }
    const Terrified* of(Entity pawn) const;

    void scream(Entity caster, const std::string& ability, float x, float y, float z, float dx, float dy, float dz, int level);
    // Whether it would get at somebody from there: near enough, within the cone, a living mind, nothing solid between.
    bool reaches(const DreadWave& wave, const DreadNumbers& n, Entity whom, float& metres) const;
    void terrify(Entity pawn, Entity by, const DreadNumbers& n, float fromX, float fromY, bool cowers);

    void step(Rng& rng);
    void forget(Entity pawn);
    void hashState(StateHasher& h) const;
    void hashThing(Entity pawn, StateHasher& h) const;

    struct Saved {
        std::vector<DreadWave> waves;
        uint32_t next = 1;
    };
    Saved save() const { return Saved{waves_, next_}; }
    void restore(const Saved& saved);

private:
    bool canRun(Entity pawn) const;
    void cower(Entity pawn, Terrified& t);
    void end(Entity pawn);
    void tell(const char* what, const DreadWave& wave, float x, float y, float z, int level, float amount, Entity target) const;

    Things& things_;
    CombatSystem& combat_;
    HealthSystem& health_;
    AbilitySystem& abilities_;
    const DefDatabase& defs_;
    std::vector<DreadNumbers> numbers_;
    std::vector<DreadWave> waves_;  // by id
    uint32_t next_ = 1;
    std::function<bool(Entity, Entity)> foes_;
    std::function<float(Entity)> sensitivity_;
    std::function<bool(float, float, float, int, Entity, Entity, float, float, float)> clear_;
    std::function<void(Entity, int)> stun_;
    std::function<float(Entity, float, float, float, float)> run_;
    std::function<void(Entity)> over_;
    std::function<void(Entity, Entity)> shaken_;
    std::vector<Event>* events_ = nullptr;
};

}  // namespace colony
