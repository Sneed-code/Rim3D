#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/WaveWater.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class CombatSystem;
class CycloneSystem;
class Fire;
class FlungSystem;
class HealthSystem;
class Map;
class Plants;
class PushSystem;
class Rng;
class Spares;
class StateHasher;
class Things;
class ThrowSystem;
struct Event;
struct GameTime;
struct GrenadeDanger;

// Crushing wave (sneed 2026-12-31, docs/design/abilities.md "Crushing wave"): a wall of real water rises in front of its caster and is
// driven on. It hurts little and pushes hard. What the water does goes by the rules everything else goes by: people by PushSystem (weight,
// stance), bodies in the air and loose things are dragged along by it, and what is built breaks when the water presses harder on it than
// it bears (CycloneSystem::bears, the same as for wind). It puts fires out, and what it wetted dries like after rain.

struct WaveNumbers {
    wave::Shape shape;
    float force = 1.0f;       // on people and loose things, times what the water weighs
    float press = 0.02f;      // share of the water's true pressure what is built has to bear
    float damage = 6.0f;      // to somebody the full wave hits
    float penetration = 0.0f;
    DefId damageType;
    int dryGround = 14400;    // steps till the ground is dry again: as after rain
    int dryPeople = 2400;
};

// Every field is saved.
struct Wave {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    std::string ability;
    int level = 0;
    float x = 0.0f, y = 0.0f;   // where they stood
    float dx = 1.0f, dy = 0.0f;
    int age = 0;                // steps
    int flung = 0;              // loose things it has taken along
    struct Struck {
        Entity thing = kNoEntity;
        int next = 0;           // the age from which it may strike them again
        bool hurt = false;
    };
    std::vector<Struck> struck;  // by thing
    struct Load {
        Entity thing = kNoEntity;
        float peak = 0.0f;      // pascals, the most so far
        float dealt = 0.0f;     // of its hit points
    };
    std::vector<Load> loads;     // by thing
    wave::Field water;
};

class COLONY_API WaveSystem {
public:
    WaveSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FlungSystem& flung, ThrowSystem& thrown, CycloneSystem& cyclones,
               Fire& fire, Plants& plants, const DefDatabase& defs, const GameTime& time);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setSpares(const Spares* spares) { spares_ = spares; }
    void setPush(PushSystem* push) { push_ = push; }

    static WaveNumbers read(const Def& def, const DefDatabase& defs);
    const WaveNumbers* numbers(const std::string& ability) const;

    // It rises in front of somebody who stands there and looks that way (unit length). Its id, 0 when there is no such.
    uint32_t start(Entity caster, const std::string& ability, float x, float y, float dx, float dy, int level);
    const std::vector<Wave>& all() const { return waves_; }

    void step(Rng& rng);
    void forget(Entity thing);
    void warn(std::vector<GrenadeDanger>& out) const;

    // How wet it left the ground and somebody, 0 to 1.
    float wetAt(CellPos cell) const;
    float wetOf(Entity pawn) const;
    const std::map<std::pair<int, int>, int64_t>& soaked() const { return soaked_; }  // (level, cell index) and the step it is dry again
    uint64_t soakedChanges() const { return soakedChanges_; }

    void hashState(StateHasher& h) const;
    struct Drenched {
        Entity thing = kNoEntity;
        int64_t until = 0;
    };
    struct Soaked {
        int level = 0;
        int cell = 0;
        int64_t until = 0;
    };
    struct Saved {
        std::vector<Wave> waves;
        std::vector<Soaked> soaked;
        std::vector<Drenched> drenched;
        uint32_t next = 1;
    };
    Saved save() const;
    void restore(const Saved& saved);

private:
    void survey(Wave& w) const;  // the ground and what stands on it
    void people(Wave& w, const WaveNumbers& n, Rng& rng);
    void loose(Wave& w, const WaveNumbers& n);
    bool built(Wave& w, const WaveNumbers& n);
    void soak(Wave& w, const WaveNumbers& n);
    void drench(Entity pawn, int64_t until);
    void tell(const char* what, const Wave& w, Entity target, float x, float y, float z, float amount);

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    FlungSystem& flung_;
    ThrowSystem& thrown_;
    CycloneSystem& cyclones_;
    Fire& fire_;
    Plants& plants_;
    const DefDatabase& defs_;
    const GameTime& time_;
    PushSystem* push_ = nullptr;
    std::vector<std::pair<std::string, WaveNumbers>> numbers_;
    std::vector<Wave> waves_;  // by id
    std::map<std::pair<int, int>, int64_t> soaked_;
    std::vector<Drenched> drenched_;  // by thing
    uint64_t soakedChanges_ = 0;
    uint32_t next_ = 1;
    std::vector<Event>* events_ = nullptr;
    const Spares* spares_ = nullptr;
};

}  // namespace colony
