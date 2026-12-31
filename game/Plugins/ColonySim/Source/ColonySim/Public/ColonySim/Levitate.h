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
class Map;
class ParkourSystem;
class StateHasher;
class Things;
struct BlinkWay;

// Flight, the spell (sneed 2026-12-27, docs/design/abilities.md "Flight"): for twenty seconds nothing holds them down. They rise a
// little off the ground and go where they like, up and down too, as if they weighed nothing; the hands stay free, for spells and
// for guns. When it runs out it warns, then lets them down gently from however high they are. Only what knocks them senseless
// drops them. It is neither wings (Flight.h) nor cloth (Glide.h): no air carries it, so it can stand still.

enum class LevitatePhase : uint8_t {
    Rise,  // off the ground, by itself, to about waist height
    Fly,   // as they please
    Sink,  // down, gently; they can still choose where
};

// Somebody held up by it. Every field is saved.
struct Levitating {
    std::string ability;
    LevitatePhase phase = LevitatePhase::Rise;
    int step = 0;   // steps in the phase
    int left = 0;   // steps of the spell that are left...
    int most = 0;   // ...of so many
    float z = 0.0f;     // its feet, metres above sea level
    float lift = 0.0f;  // over the floor of its level there
    float room = 0.0f;  // over whatever is right under it
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;           // metres a second
    float wantX = 0.0f, wantY = 0.0f, wantZ = 0.0f;  // where to, each -1 to 1 of the speed that way
    bool fast = false;
};

// The numbers of an ability of this kind (its def's `spell` block).
struct LevitateNumbers {
    std::string ability;
    int life = 600;        // steps
    int warn = 90;         // steps before the end it is felt to go
    float speed = 8.0f;    // metres a second
    float fast = 14.0f;
    float climb = 5.0f;
    float drop = 6.0f;     // on purpose
    float ceiling = 40.0f;  // metres over what is under them
    float rise = 1.3f;     // how high it takes them by itself
    float hover = 0.35f;   // and no closer to the floor than this while it lasts
    float grip = 16.0f;    // metres a second each second it speeds up and stops with
    float sinkMost = 5.0f;  // letting them down: from high up...
    float sinkLeast = 0.7f;  // ...and onto their feet
};

class COLONY_API LevitateSystem {
public:
    LevitateSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, ParkourSystem& parkour, AbilitySystem& abilities,
                   const DefDatabase& defs);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // A trunk within `reach` of there at that height; a floating rock's inside.
    void setTrunks(std::function<bool(float x, float y, float z, float reach)> hook) { trunks_ = std::move(hook); }
    void setRocks(std::function<bool(float x, float y, float z)> hook) { rocks_ = std::move(hook); }
    // Doors that open ahead of somebody who comes this way.
    void setDoors(std::function<void(Entity, float x, float y, float dx, float dy, int level)> hook) { doors_ = std::move(hook); }
    // Nothing holds it any more: a body in the air from here (Thrown.h), metres a second; `up` its middle over the floor.
    void setTumble(std::function<bool(Entity, float vx, float vy, float vz, float up)> hook) { tumble_ = std::move(hook); }

    const LevitateNumbers* numbers(const std::string& ability) const;
    const Levitating* of(Entity pawn) const;

    bool canRise(Entity pawn, std::string& why) const;
    bool rise(Entity pawn, const std::string& ability);
    // Down now, gently.
    void land(Entity pawn);
    // The way to go, each -1 to 1 of its speed that way (x and y together no more than 1).
    void steer(Entity pawn, float x, float y, float z, bool fast);
    // A blink in the air: straight that way through the open, stopped short of whatever is solid.
    bool blinkWay(Entity pawn, float ax, float ay, float az, bool open, float range, BlinkWay& out, std::string& why) const;
    void put(Entity pawn, float x, float y, float z);

    void step();
    void hashThing(Entity pawn, StateHasher& h) const;

    // Whether a standing body fits with its feet there.
    bool fits(float x, float y, float z) const;

private:
    // What is right under a point and right over it.
    struct Column {
        bool solid = false;     // inside something
        float floor = 0.0f;
        float ceiling = 1.0e6f;
        int level = 0;          // of the floor
        bool walk = false;      // somebody can stand on it as on any floor; else it is the top of something
    };
    Column columnAt(float x, float y, float z) const;
    // Over the whole width of a body: the highest floor it would come down on, the lowest thing over its head.
    bool roomAt(float x, float y, float z, float& floor, float& ceiling) const;
    void fly(Entity pawn, Levitating& l, const LevitateNumbers& n);
    void touchDown(Entity pawn, Levitating& l);
    void lose(Entity pawn, Levitating& l, const char* why);
    void end(Entity pawn);
    void settle(Entity pawn, Levitating& l) const;
    void tell(Entity pawn, const char* what, float amount) const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    ParkourSystem& parkour_;
    AbilitySystem& abilities_;
    std::vector<LevitateNumbers> numbers_;
    std::function<bool(float, float, float, float)> trunks_;
    std::function<bool(float, float, float)> rocks_;
    std::function<void(Entity, float, float, float, float, int)> doors_;
    std::function<bool(Entity, float, float, float, float)> tumble_;
    std::vector<Event>* events_ = nullptr;
};

}  // namespace colony
