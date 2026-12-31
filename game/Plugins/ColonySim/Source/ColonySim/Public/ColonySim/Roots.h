#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/HoldByWeight.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class CombatSystem;
class Fire;
class HealthSystem;
class Map;
class StateHasher;
class Things;
struct Explosion;

// Entangling roots (sneed 2026-12-28, docs/design/abilities.md "Entangling roots"): they burst out of the ground round somebody and
// bind them, whatever their size, like a stun: a person for five seconds, heavier bodies for less (HoldByWeight.h). They are no thing on the map: nobody stands behind them, no shot
// stops at them, no path goes round them. But they can be destroyed: whatever hurts the one they hold, or goes through or off beside
// them, tears at them too, and when nothing holds any more they are free at once.

struct RootNumbers {
    HoldByWeight by{5.0f};  // how long they hold: a person for the whole time, an elephant for the short one
    float hold = 90.0f;     // hit points of those round a person of 75 kg; bigger bodies have thicker ones
    float shot = 0.35f;     // of its damage a shot takes from them on its way through
    float blast = 0.6f;     // and a blast, at its middle
    float burn = 12.0f;     // hit points a second fire on the spot takes
    float high = 4.0f;      // metres over the ground they reach up to somebody's feet
};

// Somebody bound. Every field is saved.
struct Rooted {
    uint32_t id = 0;
    Entity thing = kNoEntity;
    Entity caster = kNoEntity;
    std::string ability;
    float hold = 0.0f, holdMost = 0.0f;
    int stepsLeft = 0;
    int age = 0;                          // steps since they burst out
    float x = 0.0f, y = 0.0f, z = 0.0f;   // where they came up: on the ground
    int level = 0;
    float health = 0.0f;                  // of the one they hold, a step ago
    float wide = 0.4f, tall = 1.8f;       // the room they take up, metres: a round pillar on that spot
    uint32_t seed = 0;                    // no two alike
};

class COLONY_API RootSystem {
public:
    RootSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, Fire& fire, const DefDatabase& defs);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setStun(std::function<void(Entity pawn, int steps)> hook) { stun_ = std::move(hook); }

    // The `spell.roots` block of an Abilities def.
    static RootNumbers read(const Def& def);
    const RootNumbers* numbers(const std::string& ability) const;

    // Whether roots can get at them, else why not.
    bool canBind(Entity thing, const std::string& ability, std::string& why) const;
    // They burst out round them. Whoever is bound already is held for the whole time again.
    bool bind(Entity thing, Entity caster, const std::string& ability, uint32_t seed);

    const std::vector<Rooted>& rooted() const { return rooted_; }
    const Rooted* find(Entity thing) const;

    // Something flies from here to there: it goes on as it was, and what it meets of them it tears.
    void graze(float x0, float y0, float z0, float x1, float y1, float z1, float damage);
    void blast(const Explosion& explosion);

    void step();  // after everything that hurts
    void forget(Entity thing);

    void hashState(StateHasher& h) const;
    struct Saved {
        std::vector<Rooted> rooted;
        uint32_t next = 1;
    };
    Saved save() const { return Saved{rooted_, next_}; }
    void restore(const Saved& saved);

private:
    void letGo(const Rooted& r, const char* what);
    void tell(const Rooted& r, const char* what, float amount);

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    Fire& fire_;
    const DefDatabase& defs_;
    std::vector<std::pair<std::string, RootNumbers>> numbers_;
    std::vector<Rooted> rooted_;  // by thing
    uint32_t next_ = 1;
    std::function<void(Entity, int)> stun_;
    std::vector<Event>* events_ = nullptr;
};

}  // namespace colony
