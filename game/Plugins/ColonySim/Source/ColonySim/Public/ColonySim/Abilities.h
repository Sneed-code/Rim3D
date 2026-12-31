#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class CombatSystem;
class FlungSystem;
class HealthSystem;
class Map;
class Rng;
class StateHasher;
class Things;
class ThrowSystem;
struct GameTime;

// Abilities: what a person does with their mind and a key (sneed 2026-12-24, docs/design/abilities.md). The first is
// telekinesis: lift a loose thing or a person of up to 300 kg, hold it for a few seconds, aim, and hurl it any way or set it
// down. They cost mana, a pool of its own that comes back by itself, and then need a while before the next use.
//
// Holding is concentration: a stun, a stagger, a knockdown or one hard blow breaks it and whatever hung there falls.

enum class AbilityKind : uint8_t { Telekinesis, Fireball, Thunderbolt, ColdCone, Knell, Frostbolt, DarkZone, Blink, Twister, ChainLightning, Levitation, Singularity, TimeStop, Shockwave, BlastWave, DragonBreath, Roots, Meteor, PsychicScream, DimensionalDoor, Blizzard, Shadowbolt, FrostNova, Wave,
                                   Dash, Leap, Whirlwind, SteelWind, Flurry, Guard };  // the first here, the last six in Martial.h, the rest in Spells.h
// Martial arts: they cost focus instead of mana. The first four need a melee weapon in the hands, a flurry and a guard empty ones.
inline constexpr bool abilityMartial(AbilityKind kind) { return kind >= AbilityKind::Dash; }
inline constexpr bool abilityBareHands(AbilityKind kind) { return kind == AbilityKind::Flurry || kind == AbilityKind::Guard; }

// One Abilities def.
struct AbilityDef {
    DefId def;
    std::string defName;
    std::string label;
    std::string description;
    AbilityKind kind = AbilityKind::Telekinesis;
    int slot = 0;             // its number key on the bar
    float mana = 20.0f;
    float focus = 0.0f;       // martial arts: focus instead of mana
    int charges = 1;          // how many times before it has to wait; each use comes back after `cooldown`
    float cooldown = 10.0f;   // real seconds at 1x, from letting go; without one in the def it is by its mana (AbilityRules)
    float range = 20.0f;      // metres
    float maxKg = 300.0f;
    float lightKg = 75.0f;    // up to this it is held `holdLight` seconds, at maxKg `holdHeavy`, in between by its weight
    float holdLight = 5.0f;
    float holdHeavy = 3.0f;
    float throwSpeed = 25.0f;  // metres a second at `lightKg`; everything gets the same energy, so light flies faster
    float topSpeed = 39.0f;
    float nearest = 2.0f;     // how close and how far it is held, metres
    float farthest = 20.0f;
    float force = 4500.0f;    // newtons that carry it about over its own weight: a heavy one lags behind the aim
    float carrySpeed = 11.0f;  // metres a second at most while it is carried about
    float dragKgSpeed = 400.0f;  // dragged slowly through the air: this over its weight is its speed (300 kg 1.33, 100 kg 4 metres a second)...
    float dragTop = 8.0f;        // ...and no faster than this
    int strainLight = 8;      // steps it takes to come off the ground
    int strainHeavy = 20;
    int windUp = 4;           // steps it is drawn back before it goes
    float breakBlow = 12.0f;  // damage in one step that breaks the hold
};

enum class GripPhase : uint8_t { Strain, Hold, Wind, Lower };

// What a mind holds. Every field is saved.
struct MindGrip {
    Entity caster = kNoEntity;
    Entity what = kNoEntity;
    bool person = false;
    std::string ability;
    GripPhase phase = GripPhase::Strain;
    int step = 0;       // steps in the phase
    int holdLeft = 0;   // steps
    int holdMost = 0;
    float kg = 0.0f;
    float x = 0.0f, y = 0.0f, z = 0.0f;     // its middle
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;  // metres a second
    float wantX = 0.0f, wantY = 0.0f, wantZ = 0.0f;  // where it is wanted
    float aimX = 0.0f, aimY = 0.0f, aimZ = 0.0f;     // what the throw is aimed at...
    bool open = false;          // ...or, with nothing there, the way it goes from the hand (a direction)
    Entity lock = kNoEntity;    // ...or whom
    float health = 0.0f;        // the caster's hit points a step ago
    Entity last = kNoEntity;    // whom it bumped last
    bool drag = false;          // dragged through the air this way (at most 1 long) instead of following the aim
    float dragX = 0.0f, dragY = 0.0f, dragZ = 0.0f;
    bool placed = false;        // it was dragged there and stays there: the aim only aims
};

// One person's mana and abilities. Every field is saved.
struct AbilityState {
    float mana = 0.0f;
    std::map<std::string, int> known;     // ability -> steps of cooldown left
    std::map<std::string, int> cooldownFrom;
    float focus = 0.0f;                   // saved with the martial arts (Martial.h)
    std::map<std::string, int> used;      // of an ability with several charges: those gone, saved there too
    std::map<std::string, int> granted;   // developer ticks: "talent:X" -> the rank before, "power:X" -> the attunement before
};

struct AbilityRules {
    float manaMost = 100.0f;
    float manaPerSecond = 1.0f;  // real seconds at 1x
    float focusMost = 100.0f;    // Rules/MartialRules
    float focusPerSecond = 1.5f;
    float focusPerBlow = 3.0f;   // for every melee blow of theirs that lands
    // How long an ability waits before its next use when its def names no `cooldown`, real seconds at 1x: by its mana.
    float dearFrom = 25.0f;  // from this much mana on it is a dear one
    float waitCheap = 10.0f;
    float waitDear = 20.0f;
};

// Where a throw would go, for the aim display and for the throw itself.
struct ThrowPath {
    struct Point {
        float x = 0.0f, y = 0.0f, z = 0.0f;
    };
    std::vector<Point> points;     // a point a step, from where it hangs
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;  // the launch, metres a second
    float turn = 0.0f;             // radians it swings round each step...
    int turns = 0;                 // ...for so many steps
    float speed = 0.0f;
    float hitSpeed = 0.0f;
    bool reaches = true;           // false: out of reach, this is as far as it goes that way
    bool lands = false;            // false: it is still in the air at the end of the path
    float x = 0.0f, y = 0.0f, z = 0.0f;       // where it strikes
    float nx = 0.0f, ny = 0.0f, nz = 1.0f;    // and the way that surface faces
    Entity hit = kNoEntity;        // the pawn or building it strikes
    bool pawn = false;
    float damage = 0.0f;           // about what it does to whom it strikes
    float selfDamage = 0.0f;       // and, for a person, to the one thrown
    float metres = 0.0f;           // over the ground
    float seconds = 0.0f;
};

class COLONY_API AbilitySystem {
public:
    AbilitySystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, ThrowSystem& thrown, FlungSystem& flung,
                  const DefDatabase& defs, const GameTime& time);

    // Reads every ability's numbers again: the master menu changed some (AbilityTuning.h).
    void readNumbers(const TunedDefs& defs);
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    const std::vector<AbilityDef>& abilities() const { return abilities_; }
    const AbilityDef* find(const std::string& defName) const;
    const AbilityDef* find(DefId def) const;
    const AbilityRules& rules() const { return rules_; }

    // What a person knows.
    const std::map<Entity, AbilityState>& states() const { return states_; }
    std::map<Entity, AbilityState>& states() { return states_; }
    const AbilityState* state(Entity pawn) const;
    bool knows(Entity pawn, const std::string& ability) const;
    bool grant(Entity pawn, const std::string& ability, std::string& why);
    void teach(Entity pawn, const std::string& ability);  // the same for anybody: an enemy who casts
    void take(Entity pawn, const std::string& ability);

    // What every ability shares: whether they can start it now (else why not), its cost, the wait after it, and keeping their
    // mind on it: not once stunned, thrown, staggered or hurt by `breakBlow` or more in one step (`health`: theirs a step ago).
    bool ready(Entity pawn, const AbilityDef& ability, std::string& why) const;
    void pay(Entity pawn, const AbilityDef& ability);
    void giveBack(Entity pawn, const AbilityDef& ability);
    int chargesLeft(Entity pawn, const AbilityDef& ability) const;
    void addFocus(Entity pawn, float amount);
    void rest(Entity pawn, const AbilityDef& ability);
    // `evenStunned`: roots round their legs don't keep them from it.
    bool composed(Entity pawn, float breakBlow, float& health, bool evenStunned = false) const;
    float hitPoints(Entity pawn) const;
    // One thing at a time: whether they are in the middle of something else of the mind (SpellSystem).
    void setBusy(std::function<bool(Entity)> hook) { busy_ = std::move(hook); }

    // Developer: nothing costs mana, nothing has to wait.
    bool freeMana = false;
    bool noWait = false;
    bool foesCast = false;  // every enemy with hands knows the spells fighters cast by themselves (FighterSpells.cpp)
    bool allGuard = false;  // every person who fights knows how to guard (the developer menu)

    // ---- Telekinesis ----
    const std::vector<MindGrip>& grips() const { return grips_; }
    const MindGrip* gripOf(Entity caster) const;
    const MindGrip* holding(Entity what) const;
    // Whether this can be lifted by them now, its weight and, when not, why in plain words.
    bool canGrab(Entity caster, const AbilityDef& ability, Entity what, float& kg, std::string& why) const;
    bool grab(Entity caster, const std::string& ability, Entity what, std::string& why);
    // Where they want it, and what the throw is aimed at (a point, or with `open` a direction).
    void aim(Entity caster, float wx, float wy, float wz, float ax, float ay, float az, bool open, Entity lock);
    // Drags it slowly that way through the air, faster the lighter it is (the length of the way, 0 to 1, is the share of that
    // speed); with `on` false it stays where it is.
    void drag(Entity caster, bool on, float dx, float dy, float dz);
    bool hurl(Entity caster, std::string& why);
    void setDown(Entity caster);
    void letGo(Entity caster, const char* why);

    float holdSeconds(const AbilityDef& ability, float kg) const;
    float dragSpeedOf(const AbilityDef& ability, float kg) const;
    float throwSpeedOf(const AbilityDef& ability, float kg) const;
    // The throw of this grip as it hangs now, aimed there (the snapshot's aim display; the throw uses the same).
    ThrowPath path(const MindGrip& grip, float ax, float ay, float az, bool open, Entity lock, bool trace = true) const;
    // A person's middle and weight.
    bool middleOf(Entity what, float& x, float& y, float& z) const;
    float massOf(Entity what) const;

    // Before ThrowSystem's and FlungSystem's step.
    void step(Rng& rng);
    void forget(Entity pawn);

    void hashState(StateHasher& h) const;
    struct Saved {
        std::vector<std::pair<Entity, AbilityState>> states;
        std::vector<MindGrip> grips;
        bool freeMana = false;
        bool noWait = false;
        bool foesCast = false;
        bool allGuard = false;
    };
    Saved save() const;
    void restore(const Saved& saved);

private:
    bool concentrates(MindGrip& g, const char*& why) const;
    void carry(MindGrip& g, const AbilityDef& a, Rng& rng);
    void end(MindGrip g, float vx, float vy, float vz, const char* what);
    void tell(const MindGrip& g, const char* what, float amount);

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    ThrowSystem& thrown_;
    FlungSystem& flung_;
    const DefDatabase& defs_;
    const GameTime& time_;
    AbilityRules rules_;
    std::vector<AbilityDef> abilities_;
    std::map<Entity, AbilityState> states_;
    std::vector<MindGrip> grips_;  // by caster
    std::vector<Event>* events_ = nullptr;
    std::function<bool(Entity)> busy_;
};

}  // namespace colony
