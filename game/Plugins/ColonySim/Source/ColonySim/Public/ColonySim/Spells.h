#pragma once

#include "ColonySim/Abilities.h"
#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Spares.h"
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
class DreadSystem;
class Fire;
class FrostSystem;
class SurgeSystem;
class HealthSystem;
class Map;
class FlungSystem;
class FrostNovaSystem;
class LevitateSystem;
class PortalSystem;
class Rng;
class RootSystem;
class StateHasher;
class Things;
struct DarkBall;
struct GrenadeDanger;
struct TraceHit;

// Spells: abilities that are cast with one hand (sneed 2026-12-24, docs/design/abilities.md "Spells").
//
// Fireball swells in the open hand from the first moment. It can be lobbed early and small, or held at full size for a moment;
// then it goes whether they like it or not. Thunderbolt fixes a spot under the sky and strikes it two seconds later while the
// caster moves about. Cone of cold (sneed 2026-12-25) goes the moment the breath is drawn: a blast of icy wind out of both hands the
// way they look, which FrostSystem carries on (Frost.h). All are abilities like telekinesis: mana, a wait, and a mind that can be knocked off them (AbilitySystem).
// Four more (sneed 2026-12-26). Knell: three pulses of force out of the open hands, a sixth of a second apart, each at whoever is
// marked for it, that hit like a ram and throw by weight (FlungSystem). Frostbolt: a splinter of cold, straight and fast, that
// shuts what it hits in ice (Frost.h). Starless maw (DarkZone): a ball of freezing dark on the ground that nobody but the caster's
// side sees into, through or out of. Blink: at once somewhere else, as far as feet could have gone.
// The weapon is put away for a cast by the rule in CombatSystem (needHands), and whoever can see it coming gets clear by the
// rule in FighterSystem (setWarnings).
// Blizzard (sneed 2026-12-30) is opened on a spot like the maw; what it does is BlizzardSystem's (Blizzard.h).
// Shadowbolt (sneed 2026-12-31): a bolt of black energy, thrown while they walk on slower. It flies in a slight curve that ends where they
// aimed and follows nobody; whom it hits takes all of it, whoever is in the mist it bursts into a small share. Frost nova (the same day)
// bursts out of the ground all round them; what it does is FrostNovaSystem's (FrostNova.h).
// Psychic scream (sneed 2026-12-27) goes like the cone of cold, out of the head; what it does is DreadSystem's (Dread.h).

// The ones that open on a spot of ground, which is fixed when the cast begins.
inline bool spellOpens(AbilityKind kind) {
    return kind == AbilityKind::DarkZone || kind == AbilityKind::Twister || kind == AbilityKind::Singularity || kind == AbilityKind::Meteor || kind == AbilityKind::Blizzard;
}
// The ones that rush away from their caster (Surge.h; the wave: Waves.h): cast in one go, the way being what matters.
inline bool spellSurges(AbilityKind kind) {
    return kind == AbilityKind::Shockwave || kind == AbilityKind::BlastWave || kind == AbilityKind::DragonBreath || kind == AbilityKind::Wave;
}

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
    bool straight = false;     // flies straight, as far as the ability's range
    float range = 0.0f;        // that range
    float kg = 0.0f;           // what a pulse weighs: at its speed that is the momentum it gives
    int shots = 1;             // pulses...
    int gap = 5;               // ...and the steps between them
    int life = 0;              // steps the dark stays
    int every = 45;            // steps between its bites
    float slow = 1.0f;         // of their pace is left to whoever is in it and not of the caster's side
    float machineShare = 1.0f;  // of the damage a machine takes
    float stormCore = 0.0f;    // a twister (cyclone.md): metres to its hardest wind,
    float stormOuter = 0.0f;   // to where it ends, how hard it blows
    float stormPeak = 0.0f;
    float stormTravel = 0.0f;  // and how fast it goes, metres a second
    int jumps = 0;             // chain lightning: how often it leaps on...
    float jumpRange = 10.0f;   // ...how far at most, metres...
    float fade = 1.0f;         // ...and what each leap leaves of the harm
    float windUp = 1.0f;       // of their pace is left to the caster until it goes
    float curve = 0.0f;        // degrees a straight one leaves the hand beside its way; it swings back on to it
    float mist = 0.0f;         // of the damage for whoever is only in the burst
    float shoveKg = 0.0f;      // a shadowbolt pushes whom it strikes as so much weight...
    float shoveSpeed = 0.0f;   // ...at so many metres a second would (Push.h)
    float detour = 1.35f;      // a blink's way over the straight line, at most (and a little)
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
    uint32_t blast = 0;       // the icy wind coming out of the hands (FrostSystem), or the flame out of the mouth (SurgeSystem)
    int shot = 0;             // pulses gone
    std::vector<Entity> marks;  // whom they are for, in order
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
    float turn = 0.0f;  // radians it swings round each step (a shadowbolt)...
    int turns = 0;      // ...for so many steps yet
    Entity lock = kNoEntity;  // a knell's pulse bends after whom it is for, also when the one before has thrown them
};

// Freezing dark (docs/design/abilities.md "Starless maw"). Every field is saved.
struct DarkZone {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    uint32_t side = 0;         // whose eyes it lets through
    std::string ability;
    float x = 0.0f, y = 0.0f, z = 0.0f;  // on the floor
    float radius = 0.0f;       // metres, full grown
    int level = 0;
    int age = 0;
    std::vector<uint8_t> cells;  // which of the square of cells round it the dark has got to: walls keep it out
    int half() const;          // cells from the middle to the edge of that square
    bool holds(int cx, int cy) const;  // a cell of its level
    float radiusNow() const;   // it opens in a third of a second
};

// Where a blink goes, and the way feet would have taken there.
struct BlinkWay {
    struct Point {
        float x = 0.0f, y = 0.0f, z = 0.0f;
    };
    float x = 0.0f, y = 0.0f, z = 0.0f;
    int level = 0;
    float metres = 0.0f;
    std::vector<Point> points;  // from where they stand, on the floor
};

// One that happened, for the eye alone: not saved.
struct BlinkSeen {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    int age = 0;
    BlinkWay way;
};

// Chain lightning that has struck: all of it is over in the step it happens, this is for the eye alone and not saved.
struct ChainSeen {
    struct Point {
        Entity thing = kNoEntity;  // whom it ran through (first the caster); nobody: a field, the ground, the air
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float damage = 0.0f;
    };
    uint32_t id = 0;
    Entity caster = kNoEntity;
    int age = 0;
    std::vector<Point> points;  // the hand, then each one in turn
};

class COLONY_API SpellSystem {
public:
    SpellSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, AbilitySystem& abilities, Fire& fire, const DefDatabase& defs);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setSpares(const Spares* spares) { spares_ = spares; }  // whom and what it leaves alone (Spares.h)
    // Domes: whether one stops this stretch, taking `damage`, and where on it (Sim::shieldStops). `bolt`: a pulse or a splinter, that a
    // field takes whole like a shot; else it goes off there.
    using DomeTest = std::function<bool(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float damage, bool bolt, float& t)>;
    void setFrost(FrostSystem* frost) { frost_ = frost; }
    // Shockwave, blast wave and dragon's breath go on there once they are loose (Surge.h).
    void setSurge(SurgeSystem* surge) { surge_ = surge; }
    // Lets a twister loose at the spot of the cast; it goes on the way the caster looks at it (cyclone.md).
    void setTwister(std::function<void(const SpellCast&, const SpellNumbers&)> twister) { twister_ = std::move(twister); }
    // Time stops for everybody but the caster, once this step is over (SimTimeStop.cpp).
    void setTimeStop(std::function<void(const SpellCast&, const SpellNumbers&)> stop) { timeStop_ = std::move(stop); }
    // Opens a singularity over the spot of the cast (Gravity.h).
    void setGravity(std::function<void(const SpellCast&, const SpellNumbers&)> gravity) { gravity_ = std::move(gravity); }
    void setRoots(RootSystem* roots) { roots_ = roots; }  // Roots.h
    void setNova(FrostNovaSystem* nova) { nova_ = nova; }  // FrostNova.h
    // Calls a meteor down on the spot of the cast (Meteors.h), and whether one can be.
    void setMeteor(std::function<void(const SpellCast&, const SpellNumbers&)> meteor, std::function<bool(float x, float y, int& level, float& z, std::string& why)> can) {
        meteor_ = std::move(meteor);
        canMeteor_ = std::move(can);
    }
    void setPortals(PortalSystem* portals) { portals_ = portals; }  // Portals.h
    // More that eyes don't get past, beside the dark of its own.
    void setDarks(std::function<void(std::vector<DarkBall>&)> more) { moreDarks_ = std::move(more); }
    void showDark() const;  // to Cover: what nobody sees through
    // Every ball and pulse in the air, to be put elsewhere (a dimensional door).
    template <typename Fn>
    void eachBall(Fn&& fn) {
        for (SpellBall& b : balls_) {
            fn(b);
        }
    }
    // A blizzard breaks loose over the spot of the cast (Blizzard.h).
    void setBlizzard(std::function<void(const SpellCast&, uint32_t seed)> blizzard) { blizzard_ = std::move(blizzard); }
    // A crushing wave rises before somebody who stands at (x, y) and looks that way (Waves.h).
    void setWave(std::function<void(const SpellCast&, float x, float y, float dx, float dy, int level)> wave) { wave_ = std::move(wave); }
    void setDomes(DomeTest hook) { domes_ = std::move(hook); }
    void setStun(std::function<void(Entity pawn, int steps)> hook) { stun_ = std::move(hook); }
    // Pushes somebody by the one rule for it: so heavy, so fast, that way (unit length).
    void setShove(std::function<void(Entity by, Entity met, float kg, float speed, float dx, float dy)> hook) { shove_ = std::move(hook); }
    // Machines and turrets in reach shut down (Sim::empBurst).
    void setMachineStun(std::function<void(float x, float y, float z, int level, float radius, int steps)> hook) { machines_ = std::move(hook); }

    void setFlung(FlungSystem* flung) { flung_ = flung; }
    void setSides(std::function<uint32_t(Entity)> hook) { sides_ = std::move(hook); }
    // Whether the second is an enemy of the first as fighters see it (FighterSystem::foes).
    void setFoes(std::function<bool(Entity, Entity)> hook) { foes_ = std::move(hook); }
    void setLevitate(LevitateSystem* levitate) { levitate_ = levitate; }
    void setDread(DreadSystem* dread) { dread_ = dread; }
    // Nothing solid between a point and somebody's middle (SpellsChain.cpp): walls, rock and the ground stop it, people don't.
    bool chainClear(float x0, float y0, float z0, int level0, Entity from, Entity to, float x1, float y1, float z1) const;
    // Whether something else has their body (a climb, a vault, a body on the back), and what to tell once they are elsewhere.
    void setHeld(std::function<bool(Entity)> hook) { heldBody_ = std::move(hook); }
    void setMoved(std::function<void(Entity)> hook) { moved_ = std::move(hook); }

    const SpellNumbers* numbers(const std::string& ability) const;
    const std::vector<SpellCast>& casts() const { return casts_; }
    const std::vector<SpellBall>& balls() const { return balls_; }
    const SpellCast* castOf(Entity caster) const;
    const std::vector<DarkZone>& zones() const { return zones_; }
    const std::vector<BlinkSeen>& blinks() const { return blinks_; }
    const std::vector<ChainSeen>& chains() const { return chains_; }
    // Whom chain lightning cast that way now would strike first, and whom entangling roots would bind; nobody: kNoEntity. The same for the
    // aim display and the cast.
    Entity chainTarget(Entity caster, const AbilityDef& ability, float ax, float ay, float az, bool open, Entity lock) const;
    // The share of their pace the dark leaves somebody; the caster's side walks on as ever.
    float moveFactor(Entity pawn) const;
    bool inDark(const DarkZone& zone, float x, float y, float z, int level) const;

    // Starts it, aimed there (a point, or with `open` a direction; or whom). The thunderbolt's spot is fixed by this.
    bool cast(Entity caster, const std::string& ability, float ax, float ay, float az, bool open, Entity lock, std::string& why);
    // Whether lightning can be called down there, else why not.
    bool canStrike(Entity caster, const AbilityDef& ability, float x, float y, float z, int& level, std::string& why) const;
    // Whether the dark can be opened there, else why not; and the floor it opens on.
    bool canOpen(Entity caster, const AbilityDef& ability, float x, float y, float& z, int& level, std::string& why) const;
    // Where a blink aimed there (a point, or with `open` that way as far as it goes) ends. Never into, onto or through anything: the
    // place must be one they could have walked to. The same for the aim display and the blink itself.
    bool blinkWay(Entity caster, const AbilityDef& ability, float ax, float ay, float az, bool open, BlinkWay& out, std::string& why) const;
    // The next pulse is for that one.
    bool mark(Entity caster, Entity target, std::string& why);
    void aim(Entity caster, float ax, float ay, float az, bool open, Entity lock);
    bool release(Entity caster, std::string& why);  // the fireball goes
    void putOut(Entity caster);                     // thought better of it: nothing is lost
    void breakOff(Entity caster);                   // knocked off it: the mana and the wait are

    float radiusOf(const SpellNumbers& n, float power) const { return n.radius[0] + (n.radius[1] - n.radius[0]) * power; }
    float damageOf(const SpellNumbers& n, float power) const { return n.damage[0] + (n.damage[1] - n.damage[0]) * power; }
    float ballOf(const SpellNumbers& n, float power) const { return n.ball[0] + (n.ball[1] - n.ball[0]) * power; }
    // Where a spell aims at somebody it is locked on: their middle, no higher than they can be hit.
    bool lockAt(Entity whom, float& x, float& y, float& z) const;
    // The palm the fire sits in, and where it leaves the hand.
    bool hand(Entity caster, float towardX, float towardY, bool letGo, float& x, float& y, float& z, int thrust = 0) const;  // thrust: a palm pushed out, 1 right, 2 left
    // Where the wind comes out of both hands, and the way it goes: at what is aimed at, no steeper than arms can hold it.
    bool bothHands(const SpellCast& cast, float& x, float& y, float& z, float& dx, float& dy, float& dz) const;
    // Where a shockwave, a blast wave or a breath of flame starts, and the way it goes.
    bool surgeFrom(const SpellCast& cast, const AbilityDef& ability, float& x, float& y, float& z, float& dx, float& dy, float& dz) const;
    // Between the eyes, and the way a scream goes from there: at what is aimed at, up and down as far as a neck bends.
    bool brow(const SpellCast& cast, float& x, float& y, float& z, float& dx, float& dy, float& dz) const;
    // The way a fireball thrown now would fly, for the aim display and for the throw itself.
    ThrowPath path(Entity caster, const SpellNumbers& n, float power, float ax, float ay, float az, bool open, Entity lock, int thrust = 0) const;

    void step(Rng& rng);  // after AbilitySystem's
    void forget(Entity pawn);
    // Every cast and ball people can see coming, for FighterSystem.
    void warn(std::vector<GrenadeDanger>& out) const;

    void hashState(StateHasher& h) const;
    struct Saved {
        std::vector<SpellCast> casts;
        std::vector<SpellBall> balls;
        uint32_t nextBall = 1;
        std::vector<DarkZone> zones;
    };
    Saved save() const { return Saved{casts_, balls_, nextBall_, zones_}; }
    void restore(const Saved& saved);

private:
    // One step on. True: something stopped it, at (x, y, z).
    bool fly(SpellBall& ball, const SpellNumbers& n, Entity& struck, bool& pawn, float normal[3], TraceHit* met = nullptr) const;
    void loose(const SpellCast& cast, const SpellNumbers& n, float power, const ThrowPath& path, int level, Entity lock = kNoEntity);
    void bend(SpellBall& ball) const;  // a pulse after whom it is for
    bool driftOf(Entity whom, float& vx, float& vy, float& vz) const;  // metres a second, on foot or thrown
    void knock(const SpellBall& ball, const SpellNumbers& n, const TraceHit& met, Rng& rng);     // a pulse lands
    void shatter(const SpellBall& ball, const AbilityDef& a, const SpellNumbers& n, const TraceHit& met, Rng& rng);  // a frostbolt
    void gloom(const SpellBall& ball, const SpellNumbers& n, const TraceHit& met, Rng& rng);  // a shadowbolt bursts
    void blink(Entity caster, const AbilityDef& ability, const BlinkWay& way);
    void chain(const SpellCast& cast, const AbilityDef& ability, const SpellNumbers& n, Rng& rng);  // SpellsChain.cpp
    Entity chainFirst(const SpellCast& cast, const AbilityDef& ability, float x, float y, float z) const;
    bool chainPoint(Entity whom, float& x, float& y, float& z) const;
    template <typename Fn>
    void chainNear(float x, float y, float reach, Fn&& each) const;
    void openDark(const SpellCast& cast, const AbilityDef& ability, const SpellNumbers& n);
    void stepDark(Rng& rng);
    void spreadDark(DarkZone& zone) const;
    bool machine(Entity pawn) const;
    int floorNear(float x, float y, float z, int level) const;
    void burst(const SpellBall& ball, Rng& rng);
    void strike(const SpellCast& cast, const AbilityDef& ability, const SpellNumbers& n, Rng& rng);
    void drop(Entity caster);
    static bool armed(AbilityKind kind);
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
    uint32_t nextBall_ = 1;     // of balls, zones and blinks
    std::vector<DarkZone> zones_;  // by id
    std::vector<BlinkSeen> blinks_;
    std::vector<ChainSeen> chains_;
    LevitateSystem* levitate_ = nullptr;
    DreadSystem* dread_ = nullptr;
    std::function<bool(Entity, Entity)> foes_;
    FlungSystem* flung_ = nullptr;
    std::function<uint32_t(Entity)> sides_;
    std::function<bool(Entity)> heldBody_;
    std::function<void(Entity)> moved_;
    DomeTest domes_;
    std::function<void(const SpellCast&, const SpellNumbers&)> twister_;
    std::function<void(const SpellCast&, const SpellNumbers&)> gravity_;
    std::function<void(const SpellCast&, const SpellNumbers&)> timeStop_;
    PortalSystem* portals_ = nullptr;
    std::function<void(std::vector<DarkBall>&)> moreDarks_;
    RootSystem* roots_ = nullptr;
    FrostNovaSystem* nova_ = nullptr;
    std::function<void(const SpellCast&, const SpellNumbers&)> meteor_;
    std::function<bool(float, float, int&, float&, std::string&)> canMeteor_;
    std::function<void(const SpellCast&, uint32_t)> blizzard_;
    std::function<void(const SpellCast&, float, float, float, float, int)> wave_;
    FrostSystem* frost_ = nullptr;
    SurgeSystem* surge_ = nullptr;
    std::function<void(Entity, int)> stun_;
    std::function<void(Entity, Entity, float, float, float, float)> shove_;
    std::function<void(float, float, float, int, float, int)> machines_;
    std::vector<Event>* events_ = nullptr;
    const Spares* spares_ = nullptr;
};

}  // namespace colony
