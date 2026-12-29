#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/ColdFlow.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/SurgeFront.h"
#include "ColonySim/WindMeets.h"

#include <cstdint>
#include <functional>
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
class Rng;
class StateHasher;
class Things;
class ThrowSystem;
struct Event;
struct GameTime;
struct Position;

// What rushes away from somebody (sneed 2026-12-28, docs/design/abilities.md "Shockwave", "Blast wave", "Dragon's breath").
//
// A shockwave is a front of bent air in a wide cone, a blast wave a ring of fire: both run out over the ground (SurgeFront.h) and each
// thing they reach gets its push at that moment, by the rules everything flies by (ThrowSystem, FlungSystem). What stands in the way
// keeps it off what is behind, until it breaks (CycloneSystem::bears). A dragon's breath is flame out of a mouth: a few hundred parcels
// of it (ColdFlow.h) that splash off walls and go round corners; whom they touch burns.

// The `spell.surge` block of an Abilities def. All ours where sneed gave no number.
struct SurgeNumbers {
    SurgeKind kind = SurgeKind::Shock;
    SurgeShape shape;
    float push = 15.0f;        // metres a second it gives a man where it is strongest
    float lift = 0.26f;        // of that also upwards
    float fling = 11.0f;       // the same for a loose thing of a kilogram
    float damage[2] = {10.0f, 2.0f};  // to people, where it is strongest and at its reach
    DefId damageType;
    float penetration = 0.0f;
    float load = 0.0f;         // pascals on what is built
    float burn = 0.0f;         // hit points off what is built and can burn
    float ignite = 0.0f;       // how big a fire it leaves on what can burn, 0: none
    float alight = 0.0f;       // chance that somebody it reaches burns
    cold::Numbers flow;        // the breath
    float touch = 0.6f;        // the breath's damage for each parcel that struck
    float knock = 12.0f;       // parcels that take a man off his feet
};

struct Surge {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    std::string ability;
    int level = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float dx = 1.0f, dy = 0.0f, dz = 0.0f;
    int age = 0;            // steps
    bool blowing = true;    // the breath
    uint32_t seed = 0;
    int flung = 0;          // loose things it has sent flying
    std::vector<Entity> done;  // whom and what it has reached, sorted
    struct Dose {
        Entity thing = kNoEntity;
        float parcels = 0.0f;   // that struck so far
        float due = 0.0f;       // damage not dealt yet
        float dealt = 0.0f;
        float wayX = 0.0f, wayY = 0.0f;
        bool thrown = false;
    };
    std::vector<Dose> doses;   // by thing
    cold::Stream stream;
};

class COLONY_API SurgeSystem {
public:
    SurgeSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FlungSystem& flung, ThrowSystem& thrown, CycloneSystem& cyclones,
                Fire& fire, Plants& plants, const DefDatabase& defs, const GameTime& time);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setUnseat(std::function<void(Entity)> hook) { unseat_ = std::move(hook); }
    void setDomes(WindDome hook) { domes_ = std::move(hook); }
    // Whether a person or a thing is of the caster's side or belongs to it.
    void setOwn(std::function<bool(Entity caster, Entity thing)> hook) { own_ = std::move(hook); }
    // Whether the ground there is the caster's own to keep from burning.
    void setOwnGround(std::function<bool(Entity caster, CellPos cell)> hook) { ownGround_ = std::move(hook); }

    static SurgeNumbers read(const Def& def, const DefDatabase& defs);
    const SurgeNumbers* numbers(const std::string& ability) const;
    const std::vector<Surge>& all() const { return surges_; }

    // The player's setting for the blast wave (sneed 2026-12-28): it leaves his own people and things alone.
    bool spareOwn = false;

    // Lets one go from there, that way. Its id, 0 when there is no such.
    uint32_t start(Entity caster, const std::string& ability, float x, float y, float z, float dx, float dy, float dz, int level, uint64_t seed);
    void moveMouth(uint32_t id, float x, float y, float z);
    void stop(uint32_t id);  // no more comes out; what is out goes on

    // Before what flies moves.
    void step(Rng& rng);
    void write(std::vector<SurgeView>& out) const;

    void hashState(StateHasher& h) const;
    struct Saved {
        struct One {
            Surge surge;
            cold::Stream::Saved stream;
        };
        std::vector<One> surges;
        uint32_t next = 1;
        bool spareOwn = false;
    };
    Saved save() const;
    void restore(const Saved& saved);

private:
    void front(Surge& s, const SurgeNumbers& n, Rng& rng);
    void breath(Surge& s, const SurgeNumbers& n, Rng& rng);
    void people(Surge& s, const SurgeNumbers& n, float r0, float r1, Rng& rng);
    void ground(Surge& s, const SurgeNumbers& n, float r0, float r1, Rng& rng);
    void built(Surge& s, const SurgeNumbers& n, Entity building, float force, float wx, float wy);
    void shove(const Surge& s, const SurgeNumbers& n, Entity pawn, float force, float wx, float wy);
    bool reaches(const Surge& s, float x, float y, float z, Entity what) const;
    bool spared(const Surge& s, const SurgeNumbers& n, Entity thing) const;
    bool sparedGround(const Surge& s, const SurgeNumbers& n, CellPos cell) const;
    bool first(Surge& s, Entity thing) const;  // it hadn't been reached yet; now it has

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
    std::vector<std::pair<std::string, SurgeNumbers>> numbers_;
    std::vector<Surge> surges_;
    std::function<void(Entity)> unseat_;
    std::function<bool(Entity, Entity)> own_;
    std::function<bool(Entity, CellPos)> ownGround_;
    WindDome domes_;
    std::vector<Event>* events_ = nullptr;
    uint32_t next_ = 1;
};

}  // namespace colony
