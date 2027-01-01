#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

using FactionId = uint32_t;

class CombatSystem;
class FighterSystem;
class HauntSystem;
class HealthSystem;
class Map;
class RaidSystem;
class StateHasher;
class Things;
struct GameTime;
struct IncidentFiring;

// The void rift (docs/design/void-rift.md): the ground opens, a heavy vapour wells up out of it and lies low over the ground, and
// things climb out. What comes, how much of it, how wide and for how long is data (defs of the kind Rifts) that whoever opens one
// may change: an incident today, somebody's spell tomorrow. What comes out fights for whoever opened it.

// Times here are sim steps: 30 a real second at 1x.
struct RiftSpec {
    struct Comer {
        DefId thing;
        float weight = 1.0f;
        float points = 100.0f;   // what it costs of the rift's points (the def's `race.combatPower` unless given)
        float back = 1.0f;       // metres behind its middle its hindmost foot stands: that far clear of the hole it has to get
        bool floats = false;     // it has no legs to climb with
    };
    std::string name;
    float hole = 2.0f;           // metres from its middle to its edge
    float reach = 7.5f;          // and to where its miasma ends
    int opens = 66;              // until it is open
    int lasts = 1800;            // and shuts by itself after this, whatever is still to come
    int shuts = 60;              // until it has shut
    int every = 120;             // between two that start to climb
    int climb = 66;              // a climb takes this long,
    int rise = 96;               // or this, for one that floats
    int atOnce = 2;              // climbing at the same time
    float slow = 0.75f;          // how fast others wade through the miasma
    float light[3] = {0.42f, 0.22f, 1.0f};  // the colour that comes up out of it
    std::vector<Comer> comers;
};

struct Rift {
    uint32_t id = 0;
    std::string def;             // Rifts defName
    Entity caster = kNoEntity;
    FactionId side = 0;          // whose what comes out is
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int level = 0;
    float hole = 2.0f, reach = 7.5f;
    int lasts = 0;
    float points = 0.0f;         // left to spend
    std::vector<std::string> only;  // Things defNames: these alone may come; empty: all its def has
    int age = 0;
    int next = 0;                // the age at which another may start
    int came = 0;
    int shutAt = -1;             // the age it began to shut at; -1: it is open
    std::vector<uint8_t> cells;  // where its miasma got to, row by row, `half` cells each way from its middle
    int half() const;
    bool holds(int cx, int cy) const;
};

// One on its way out of a rift. Where it is follows from `step` alone (ClimbOut.h). Until it is out it does nothing but climb; it can be
// shot, and one that is killed or brought down before it has got hold of the ground falls back in.
struct RiftClimber {
    uint32_t rift = 0;
    FactionId side = 0;
    int step = 0;
    int steps = 66;
    bool floats = false;
    bool falls = false;
    float x = 0.0f, y = 0.0f;    // where it will stand
    float dx = 1.0f, dy = 0.0f;  // the way it goes
    float away = 3.0f;           // from the middle of the hole to there
    float way = 2.0f;            // how much of that it has to climb
    float depth = 2.0f;          // how deep it hangs at first
};

class COLONY_API RiftSystem {
public:
    RiftSystem(Things& things, Map& map, HealthSystem& health, FighterSystem& fighters, RaidSystem& raids, CombatSystem& combat, HauntSystem& haunts,
               const DefDatabase& defs, const GameTime& time, uint64_t seed);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    // What the one who opens it wants otherwise than the def has it. Zero or empty: as the def has it.
    struct Wish {
        std::vector<DefId> monsters;
        float hole = 0.0f;
        float seconds = 0.0f;    // real seconds at 1x it stays open
        float points = 0.0f;     // what may come out in all, in `race.combatPower`
    };
    // Opens one. `caster` may be nobody. 0, with `why`, when there is no such def or no room for it there.
    uint32_t open(const std::string& def, float x, float y, int level, Entity caster, FactionId side, const Wish& wish, std::string& why);
    // A place with room for one, between `least` and `most` metres from `near` and never nearer than `least` to anybody; none: false.
    bool place(CellPos near, float hole, float least, float most, uint64_t pick, CellPos& out) const;
    // Begins to shut it now; whatever is climbing still gets out.
    void shut(uint32_t id);
    // The incident's worker (its def has a `rift` block).
    bool come(const Def& incident, IncidentFiring& f);
    void step();

    const std::vector<Rift>& all() const { return rifts_; }
    const RiftSpec* spec(const std::string& def) const;
    // 0 shut to 1 open.
    float openness(const Rift& rift) const;
    // Metres its body is over the ground (under it: negative) while it climbs, else 0.
    float liftOf(Entity e) const;
    // 0 to 1 while it climbs, -1 otherwise.
    float shareOf(Entity e) const;
    // How the miasma slows somebody who isn't of its side.
    float moveFactor(Entity pawn) const;

    struct Saved {
        std::vector<Rift> rifts;
        uint32_t next = 1;
    };
    Saved save() const { return Saved{rifts_, next_}; }
    void restore(const Saved& saved);
    void hashThing(Entity e, StateHasher& h) const;
    void hashState(StateHasher& h) const;

private:
    bool room(float x, float y, int level, float hole) const;
    bool sendOne(Rift& rift, const RiftSpec& spec);
    void climb();
    void spread(Rift& rift) const;

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    FighterSystem& fighters_;
    RaidSystem& raids_;
    CombatSystem& combat_;
    HauntSystem& haunts_;
    const DefDatabase& defs_;
    const GameTime& time_;
    uint64_t seed_;
    std::vector<RiftSpec> specs_;
    std::vector<Rift> rifts_;  // by id
    uint32_t next_ = 1;
};

// The cells within `radius` of a place that air gets to from there: through open doors and round corners, never through a wall. A square
// of 2 * half + 1 cells each way, row by row.
COLONY_API void spreadOpen(const Map& map, float x, float y, int level, float radius, int half, std::vector<uint8_t>& cells);

}  // namespace colony
