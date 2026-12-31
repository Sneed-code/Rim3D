#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"
#include "ColonySim/MeteorFall.h"
#include "ColonySim/MeteorGround.h"
#include "ColonySim/Things.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class CombatSystem;
class Fire;
class Floors;
class FlungSystem;
class HealthSystem;
class Map;
class Plants;
class Rng;
class RoofCollapse;
class Spares;
class Rooms;
class StateHasher;
class ThrowSystem;
struct Event;
struct GameTime;
struct GrenadeDanger;

// The meteor spell (sneed 2026-12-28; docs/design/abilities.md "Meteor"). A burning rock falls out of the sky for seven seconds. Roofs,
// upper floors and walls don't stop it: it goes through all of them, loses lumps to each and sets the rooms alight. Solid ground does:
// there it bursts, throws people and things about, burns what is near and leaves a hollow in the ground.

// Rules/MeteorRules.
struct COLONY_API MeteorRules {
    float size = 1.2f;         // metres, half its width
    float slope = 58.0f;       // degrees over the flat it comes in at
    float across = 50.0f;      // degrees off the caster's own line of sight, so that they see it come
    float hole = 1.7f;         // metres, half the hole it makes in a roof or a floor
    float loses = 0.12f;       // of what is left, to each roof or floor
    int punchChunks = 4;
    float punchReach = 3.5f;   // people this near to where it comes through are hurt and thrown...
    float punchHurt = 22.0f;   // ...this much, right beside it
    float crush = 400.0f;      // whoever is under it
    float crater = 4.4f;       // metres, half the hollow in soft ground
    float craterDepth = 1.5f;
    float coreHits = 3000.0f;  // hit points it takes off what is built in the hollow
    float push = 15.0f;        // metres a second, somebody right beside it
    float ignite = 7.0f;       // metres round it that catch fire...
    float igniteChance = 0.55f;
    int chunks = 18;           // it bursts into
    float chunkHurt = 14.0f;
    float chunkFire = 1.1f;    // metres each sets alight round it
    float warnFrom = 4.0f;     // seconds before the end that whoever can see the sky knows
    float roarFrom = 1.8f;     // and everybody, by the noise
    int most = 3;              // at once
};

class COLONY_API MeteorSystem {
public:
    MeteorSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FlungSystem& flung, ThrowSystem& thrown, Fire& fire, Floors& floors,
                 Rooms& rooms, RoofCollapse& roofs, Plants& plants, const DefDatabase& defs, const GameTime& time);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Domes (Sim::shieldStops): whether one holds it on this stretch, and where.
    using DomeTest = std::function<bool(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float damage, float& t)>;
    void setDomes(DomeTest hook) { domes_ = std::move(hook); }
    // Whoever rides comes off before they are thrown.
    void setUnseat(std::function<void(Entity)> hook) { unseat_ = std::move(hook); }
    void setSpares(const Spares* spares) { spares_ = spares; }  // whom and what it leaves alone (Spares.h)

    const MeteorRules& rules() const { return rules_; }
    const std::vector<MeteorFall>& all() const { return falls_; }
    // Where they broke up the ground, the oldest first.
    const std::vector<MeteorScar>& scars() const { return scars_; }

    // Whether one can be called down there, else why not. `level` and `z`: the ground it will strike.
    bool canCall(float x, float y, int& level, float& z, std::string& why) const;
    // Calls one down on (x, y): `seconds` until it strikes, seen by somebody looking along (lookX, lookY). 0: it can't.
    uint32_t call(Entity caster, float x, float y, int level, float lookX, float lookY, float seconds, float radius, float damage, const std::string& damageType,
                  uint32_t seed);

    void step(Rng& rng);
    // Out of the way of what comes down, for FighterSystem.
    void warn(std::vector<GrenadeDanger>& out) const;

    void hashState(StateHasher& h) const;
    struct Blow {  // of each, by the same place in the list
        float radius = 0.0f;
        float damage = 0.0f;
        std::string type;  // of DamageTypes
    };
    struct Saved {
        std::vector<MeteorFall> falls;
        std::vector<Blow> blows;
        uint32_t next = 1;
        std::vector<MeteorScar> scars;
    };
    Saved save() const { return Saved{falls_, blows_, next_, scars_}; }
    void restore(Saved saved);

private:
    struct Spot {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        int level = 0;
    };
    void tell(const char* what, const MeteorFall& m, const Spot& at, float amount) const;
    float chance(const MeteorFall& m, uint64_t salt) const;
    // Whether rock or a mountain's roof is there at that height.
    bool rockAt(float x, float y, float z) const;
    int storeyAt(float x, float y, float z) const;
    bool clearWay(float x, float y, float z, float dx, float dy, float dz) const;
    void fly(MeteorFall& m, const Blow& blow, Rng& rng);
    void punch(MeteorFall& m, const Spot& at, bool floor, Rng& rng);
    bool spared(const MeteorFall& m, Entity thing) const;
    bool sparesBuilt(const MeteorFall& m) const;
    void burn(const MeteorFall& m, float x, float y, int level, float radius, float often);
    void smash(MeteorFall& m, const Spot& at, Rng& rng);  // walls and people it goes through
    void strike(MeteorFall& m, const Blow& blow, const Spot& at, bool ground, Rng& rng);
    void dig(const MeteorFall& m, const Spot& at);
    void throwOff(MeteorFall& m, const Spot& at, float speed, float up, float half, uint64_t salt);
    void land(MeteorFall& m, MeteorChunk& c, Rng& rng);
    void hurl(const MeteorFall& m, const Spot& at, float reach, float speed, float hurt, Rng& rng);

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    FlungSystem& flung_;
    ThrowSystem& thrown_;
    Fire& fire_;
    Floors& floors_;
    Rooms& rooms_;
    RoofCollapse& roofs_;
    Plants& plants_;
    const DefDatabase& defs_;
    const GameTime& time_;
    MeteorRules rules_;
    DefId blunt_;
    std::vector<MeteorFall> falls_;
    std::vector<Blow> blows_;
    uint32_t next_ = 1;
    std::vector<MeteorScar> scars_;
    DomeTest domes_;
    std::function<void(Entity)> unseat_;
    const Spares* spares_ = nullptr;
    std::vector<Event>* events_ = nullptr;
};

}  // namespace colony
