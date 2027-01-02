#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class FighterSystem;
class HealthSystem;
class JobSystem;
class Map;
class StateHasher;
class Things;
struct GameTime;
struct HealthMods;

// Resonance: the attuned and their powers (task X2). See docs/design/resonance.md.
//
// Resonance is our name for RimWorld's psycasts (docs/design/naming.md): an attuned pawn has an
// attunement level (RimWorld's psylink level, 1 to 6), strain (neural heat), which every power adds
// to and which falls by itself, and focus (psyfocus), which every power spends and meditating fills. A power
// is cast with CastPowerCommand or by the fighter AI: a short warm-up, then it goes off. There is at least one for every
// level (the Powers defs): Stun, Numb (RimWorld's painblock) and Burden; Douse (waterskip); Scatter (chaos skip); Jump
// (skip); Frenzy (berserk); FrenzyPulse and MassScatter (berserk pulse, mass chaos skip).
//
// Unreal does not include this header: it reads Snapshot::attuned and the ThingView fields
// (stunnedFor, numbed, burdened, castPower, castStepsLeft), the PowerCast event and the `Cast`
// PawnAction, and sends AttuneCommand, LearnPowerCommand and CastPowerCommand.

// On an attuned pawn. Every field is saved.
struct Attunement {
    int level = 1;               // 1 to ResonanceRules.maxLevel
    float strain = 0.0f;         // RimWorld's neural heat
    float focus = 0.0f;          // RimWorld's psyfocus, 0 to 1
    std::vector<DefId> powers;   // the Powers defs it knows, in def id order
};

// On a pawn winding up a power: it stands still (jobs wait, fighters hold) until it goes off.
struct Casting {
    DefId power;
    Entity target = kNoEntity;
    CellPos cell;                // where a jump goes
    int stepsLeft = 0;
    bool player = false;
};

// What powers did to a pawn and how long it lasts (a stun is `Stunned`, in Combat.h). Steps left; 0 is off.
struct ResonanceEffects {
    int numbSteps = 0;
    float painFactor = 1.0f;     // while numbed
    int burdenSteps = 0;
    float movingMax = 1.0f;      // while burdened
    int frenzySteps = 0;         // it fights whoever is nearest, its own side too
};

// One Powers def, read once.
struct PowerDef {
    enum class Kind : uint8_t { Stun, PainFactor, MovingMax, Jump, Frenzy, Scatter, Douse, Cut, Fetch };
    DefId def;
    std::string defName;
    Kind kind = Kind::Stun;
    int level = 1;
    float strain = 0.0f;
    float focusCost = 0.0f;
    int warmup = 8;
    float range = 0.0f;
    bool needsSight = true;
    bool self = false;           // the caster may be its own target
    bool hostile = false;        // used on enemies (stun, burden): the AI aims it at them
    float value = 1.0f;          // painFactor or movingMax
    int duration = 0;            // steps
    bool bySensitivity = false;  // duration times the target's sensitivity
    float maxBodySize = 0.0f;    // jump, scatter: bigger pawns can't be moved
    float radius = 0.0f;         // over 0: everyone but the caster this close to the target; douse: cells round `cell`
    float distance = 0.0f;       // scatter: the furthest it throws someone
    bool granted = false;        // the Party Line's (party-line.md): nobody learns it, and a sealed ear doesn't hear it
    bool onCell() const { return kind == Kind::Douse || kind == Kind::Cut; }  // aimed at a cell, not at a pawn
};

// The numbers from ResonanceRules (data/defs/Rules). The code falls back to the same values.
struct COLONY_API ResonanceRules {
    int maxLevel = 6;
    float strainLimitBase = 2.0f;
    float strainLimitPerLevel = 10.0f;
    float strainRecoveryPerStep = 0.018f;
    float strainRecoveryPerLevel = 0.125f;
    float strainRecoveryPerPain = 3.0f;
    std::vector<float> focusBandBelow{0.25f, 0.5f, 2.0f};
    std::vector<float> focusDecayPerDay{0.035f, 0.055f, 0.075f};
    std::vector<float> minFocusByLevel{0.0f, 0.0f, 0.0f, 0.25f, 0.25f, 0.5f, 0.5f};
    float startFocus = 0.5f;
    float meditationPerDay = 0.5f;  // focus gained in a day of nothing but meditating (RimWorld: 50%)
    float meditateBelow = 0.5f;     // a colonist meditates by itself under this much focus
    float meditateHours = 1.0f;     // for this long at a time
    int aiEvery = 15;
    float aiNumbPain = 0.35f;
    float aiStunReach = 4.0f;
    float aiBurdenRange = 12.0f;
    float aiJumpThreat = 4.0f;
    float aiJumpMin = 5.0f;
    float aiJumpEscape = 12.0f;
    float aiFrenzyCompany = 6.0f;  // an enemy is frenzied when another enemy stands this close to it
    int aiPulseFoes = 3;           // an area power needs this many enemies in it, and no friend

    static ResonanceRules read(const TunedDefs& defs);
};

class COLONY_API ResonanceSystem {
public:
    // Stuns it for at least this many steps (also a live wire's shock, Wires.h).
    void stun(Entity pawn, int steps);
    ResonanceSystem(Things& things, Map& map, HealthSystem& health, JobSystem& jobs, FighterSystem& fighters,
                    const DefDatabase& defs, const GameTime& time, uint64_t seed);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    const ResonanceRules& rules() const { return rules_; }
    const std::vector<PowerDef>& powers() const { return powers_; }
    const PowerDef* power(DefId def) const;
    const PowerDef* power(const std::string& defName) const;

    // A pawn's resonance sensitivity (RimWorld's psychic sensitivity): its def's
    // `stats.resonanceSensitivity` (1 without), through its genes' ResonanceSensitivity stat.
    float sensitivity(Entity pawn) const;
    bool sees(Entity from, Entity to) const;
    // The most strain the pawn may carry: (base + level) x per level x sensitivity; 0 if not attuned.
    float strainLimit(Entity pawn) const;
    const Attunement* attunement(Entity pawn) const;
    bool knows(Entity pawn, DefId power) const;

    // ---- Commands. False, with a reason in plain words, when they can't be done.
    // Sets a pawn's attunement level (0 takes it away). A pawn attuned for the first time starts with
    // ResonanceRules.startFocus. Each new level it reaches teaches it one power of that level it
    // doesn't know, picked at random (RimWorld's rule), if there is one.
    bool attune(Entity pawn, int level, std::string& error);
    // Teaches a power of the pawn's level or lower (RimWorld's psytrainer).
    bool learn(Entity pawn, DefId power, std::string& error);
    // Starts a cast: `target` is the pawn the power is used on (the caster itself for a self power),
    // `cell` where a jump takes it. Checked now: the pawn knows the power and can act, the focus and
    // strain allow it, the target is in range and in sight (and the cell, for a jump).
    bool cast(Entity pawn, DefId power, Entity target, CellPos cell, bool player, std::string& error);
    bool casting(Entity pawn) const;
    // One game second of meditating: focus rises by `perDay` a day and doesn't fade meanwhile. Nothing for the unattuned.
    void meditate(Entity pawn, float perDay);
    // Whether a frenzy holds the pawn: its fighter AI takes everyone for an enemy, and everyone it.
    static bool frenzied(const entt::registry& reg, Entity pawn);
    // Sends it into one for so many steps (the frenzy power, an insanity lance).
    void frenzy(Entity pawn, int steps);
    // Puts out the fires within `radius` metres of a cell (Fire); without it dousing does nothing.
    void setDouse(std::function<void(CellPos, float)> douse) { douse_ = std::move(douse); }
    // Stops guns, domes and machines within a radius for so many steps; the last is who did it.
    void setCut(std::function<void(CellPos, float, int, Entity)> cut) { cut_ = std::move(cut); }
    // Who can't hear a granted power (Caller.h).
    void setDeaf(std::function<bool(Entity)> deaf) { deaf_ = std::move(deaf); }

    // What powers do to health right now: HealthSystem asks for every pawn it works out.
    void healthMods(Entity pawn, HealthMods& mods) const;

    // One step, after the fighters: stuns and effects run out, strain falls and focus fades, casts
    // go off, and attuned fighters choose powers to use.
    void step();

    // Hashes the resonance components of one thing (Sim::stateHash calls it for every thing).
    void hashThing(Entity e, StateHasher& h) const;

private:
    Things& things_;
    Map& map_;
    HealthSystem& health_;
    JobSystem& jobs_;
    FighterSystem& fighters_;
    const DefDatabase& defs_;
    const GameTime& time_;
    uint64_t seed_ = 0;
    ResonanceRules rules_;
    std::vector<PowerDef> powers_;
    std::vector<Event>* events_ = nullptr;
    std::vector<Entity> scratch_;
    std::function<void(CellPos, float)> douse_;
    std::function<void(CellPos, float, int, Entity)> cut_;
    std::function<bool(Entity)> deaf_;

    bool canAct(Entity pawn) const;
    bool checkTarget(Entity pawn, const PowerDef& p, Entity target, CellPos cell, std::string& error) const;
    bool seesCell(Entity from, CellPos cell) const;
    void release(Entity pawn, const Casting& c);
    void jump(Entity pawn, CellPos cell);
    void affect(Entity caster, const PowerDef& p, Entity target);  // the stun, numb, burden, frenzy or scatter itself
    void scatter(Entity caster, const PowerDef& p, Entity target);
    void fetch(Entity caster, const PowerDef& p, Entity target);
    bool canAffect(const PowerDef& p, Entity target, std::string& error) const;
    std::vector<Entity> inArea(Entity caster, const PowerDef& p, float x, float y, int level) const;
    void effectsChanged(Entity pawn);
    void think(Entity pawn);
    bool escapeCell(Entity pawn, const PowerDef& p, float awayX, float awayY, CellPos& cell) const;
    int64_t now() const;
};

}  // namespace colony
