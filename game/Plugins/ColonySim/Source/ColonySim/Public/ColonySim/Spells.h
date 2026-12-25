#pragma once

#include "ColonySim/Abilities.h"
#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class CombatSystem;
class DefDatabase;
class Fire;
class FrostSystem;
class HealthSystem;
class Map;
class Rng;
class StateHasher;
class Things;
struct GrenadeDanger;

// Spells: abilities that are cast with one hand (sneed 2026-12-24, docs/design/abilities.md "Spells").
//
// Fireball swells in the open hand from the first moment. It can be lobbed early and small, or held at full size for a moment;
// then it goes whether they like it or not. Thunderbolt fixes a spot under the sky and strikes it two seconds later while the
// caster moves about. Cone of cold (sneed 2026-12-25) goes the moment the breath is drawn: a blast of icy wind out of both hands the
// way they look, which FrostSystem carries on (Frost.h). All are abilities like telekinesis: psy, a wait, and a mind that can be knocked off them (AbilitySystem).
// The weapon is put away for a cast by the rule in CombatSystem (needHands), and whoever can see it coming gets clear by the
// rule in FighterSystem (setWarnings).

// The `spell` block of an Abilities def. Pairs go from the smallest fireball to the full one.
struct SpellNumbers {
    int charge = 45;           // steps to full size, or until the lightning
    int hold = 60;             // steps it can be held at full size
    float least = 0.15f;       // the smallest that leaves the hand, 0 to 1
    int throwSteps = 6;        // the swing of the arm
    float speed = 24.0f;       // metres a second at most
    float lob = 28.0f;         // degrees it is thrown up at; flatter where a roof or a branch is in the way
    float radius[2] = {1.0f, 1.0f};  // metres it bursts over
    float damage[2] = {10.0f, 10.0f};
    float ball[2] = {0.1f, 0.3f};    // metres, half as wide as it is in the hand
    DefId damageType;
    float penetration = 0.0f;
    int stun = 0;              // steps, people in the middle of it
    int machineStun = 0;
    float domeFactor = 1.0f;   // what it does to an energy dome over its damage
    float wetReach = 1.0f;     // standing in the same water: this many times the reach...
    float wetShare = 0.0f;     // ...with this share of the damage
    float showsAt = 0.35f;     // a fireball this big is an attack anybody understands
    float reach = 0.0f;        // how far icy wind goes
    float wide = 0.0f;         // half as wide as it is there
    int showsBefore = 27;      // steps before the lightning in which the air at the spot gives it away
};

enum class SpellPhase : uint8_t {
    Hands,   // the weapon goes away; nothing in the hand yet
    Charge,  // the fire swells, or the arm calls the lightning
    Hold,    // full: held for as long as it can be
    Throw,   // the arm swings, or the wind blows out of the hands
};

// Somebody casting. Every field is saved.
struct SpellCast {
    Entity caster = kNoEntity;
    std::string ability;
    SpellPhase phase = SpellPhase::Hands;
    int step = 0;       // steps in the phase
    int since = 0;      // steps since the cast began
    float power = 0.0f;  // 0 to 1
    bool go = false;    // let go as soon as there is something to throw
    float aimX = 0.0f, aimY = 0.0f, aimZ = 0.0f;  // the spot, or with `open` the way it is thrown (a direction)
    bool open = false;
    Entity lock = kNoEntity;  // or whom
    int level = 0;            // of the spot
    int steady = 0;           // steps it has been aimed about there: that long people have seen where it is going
    float heldX = 0.0f, heldY = 0.0f;
    float health = 0.0f;
    uint32_t blast = 0;       // the icy wind coming out of the hands (FrostSystem)
};

// A fireball in the air. Every field is saved.
struct SpellBall {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    std::string ability;
    float power = 0.0f;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;  // metres a second
    int level = 0;
    int age = 0;
};

class COLONY_API SpellSystem {
public:
    SpellSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, AbilitySystem& abilities, Fire& fire, const DefDatabase& defs);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Domes: whether one stops this stretch, taking `damage`, and where on it (Sim::shieldStops).
    using DomeTest = std::function<bool(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float damage, float& t)>;
    void setFrost(FrostSystem* frost) { frost_ = frost; }
    void setDomes(DomeTest hook) { domes_ = std::move(hook); }
    void setStun(std::function<void(Entity pawn, int steps)> hook) { stun_ = std::move(hook); }
    // Machines and turrets in reach shut down (Sim::empBurst).
    void setMachineStun(std::function<void(float x, float y, float z, int level, float radius, int steps)> hook) { machines_ = std::move(hook); }

    const SpellNumbers* numbers(const std::string& ability) const;
    const std::vector<SpellCast>& casts() const { return casts_; }
    const std::vector<SpellBall>& balls() const { return balls_; }
    const SpellCast* castOf(Entity caster) const;

    // Starts it, aimed there (a point, or with `open` a direction; or whom). The thunderbolt's spot is fixed by this.
    bool cast(Entity caster, const std::string& ability, float ax, float ay, float az, bool open, Entity lock, std::string& why);
    // Whether lightning can be called down there, else why not.
    bool canStrike(Entity caster, const AbilityDef& ability, float x, float y, float z, int& level, std::string& why) const;
    void aim(Entity caster, float ax, float ay, float az, bool open, Entity lock);
    bool release(Entity caster, std::string& why);  // the fireball goes
    void putOut(Entity caster);                     // thought better of it: nothing is lost
    void breakOff(Entity caster);                   // knocked off it: the psy and the wait are

    float radiusOf(const SpellNumbers& n, float power) const { return n.radius[0] + (n.radius[1] - n.radius[0]) * power; }
    float damageOf(const SpellNumbers& n, float power) const { return n.damage[0] + (n.damage[1] - n.damage[0]) * power; }
    float ballOf(const SpellNumbers& n, float power) const { return n.ball[0] + (n.ball[1] - n.ball[0]) * power; }
    // The palm the fire sits in, and where it leaves the hand.
    bool hand(Entity caster, float towardX, float towardY, bool letGo, float& x, float& y, float& z) const;
    // Where the wind comes out of both hands, and the way it goes: at what is aimed at, no steeper than arms can hold it.
    bool bothHands(const SpellCast& cast, float& x, float& y, float& z, float& dx, float& dy, float& dz) const;
    // The way a fireball thrown now would fly, for the aim display and for the throw itself.
    ThrowPath path(Entity caster, const SpellNumbers& n, float power, float ax, float ay, float az, bool open, Entity lock) const;

    void step(Rng& rng);  // after AbilitySystem's
    void forget(Entity pawn);
    // Every cast and ball people can see coming, for FighterSystem.
    void warn(std::vector<GrenadeDanger>& out) const;

    void hashState(StateHasher& h) const;
    struct Saved {
        std::vector<SpellCast> casts;
        std::vector<SpellBall> balls;
        uint32_t nextBall = 1;
    };
    Saved save() const { return Saved{casts_, balls_, nextBall_}; }
    void restore(const Saved& saved);

private:
    // One step on. True: something stopped it, at (x, y, z).
    bool fly(SpellBall& ball, Entity& struck, bool& pawn, float normal[3]) const;
    void burst(const SpellBall& ball, Rng& rng);
    void strike(const SpellCast& cast, const AbilityDef& ability, const SpellNumbers& n, Rng& rng);
    void drop(Entity caster);
    void tell(const char* what, Entity caster, const std::string& ability, float x, float y, float z, int level, float amount) const;
    bool wet(float x, float y, int level) const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    AbilitySystem& abilities_;
    Fire& fire_;
    const DefDatabase& defs_;
    std::vector<std::pair<std::string, SpellNumbers>> numbers_;
    std::vector<SpellCast> casts_;  // by caster
    std::vector<SpellBall> balls_;  // by id
    uint32_t nextBall_ = 1;
    DomeTest domes_;
    FrostSystem* frost_ = nullptr;
    std::function<void(Entity, int)> stun_;
    std::function<void(float, float, float, int, float, int)> machines_;
    std::vector<Event>* events_ = nullptr;
};

}  // namespace colony
