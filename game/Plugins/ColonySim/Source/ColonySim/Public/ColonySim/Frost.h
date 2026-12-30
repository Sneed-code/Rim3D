#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Spares.h"
#include "ColonySim/ColdFlow.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class CombatSystem;
class Fire;
class FlungSystem;
class HealthSystem;
class Map;
class StateHasher;
class Things;

// Freezing (sneed 2026-12-25, docs/design/abilities.md "Cone of cold"): one rule for whatever is cold enough, whoever makes it.
// Icy wind (ColdFlow.h) that really goes round corners and splashes back: what enough of it touches is shut in ice for up to 8
// seconds, the longer the more of it. A person or a machine in ice can do nothing (Stunned). The first harm that comes through
// breaks the ice: that blow does its own damage, no more, and they are free. Fires it reaches go out.

struct FrostNumbers {
    cold::Numbers flow;
    float freezeLeast = 3.0f;    // seconds a touch that just freezes lasts
    float freezeMost = 8.0f;     // and the full blast
    float touch = 2.0f;          // parcels' worth of cold that freezes a person of 75 kg...
    float full = 12.0f;          // ...and that freezes them for the longest
    float push = 1.7f;           // metres a person of 75 kg in the full blast is driven back
    float fling = 9.0f;          // metres a second a loose thing of a kilogram is swept along at; heavier ones by their weight
    float douse = 0.35f;         // of a fire's size each parcel that passes takes
};

// Something in ice. Every field is saved.
struct Frozen {
    Entity thing = kNoEntity;
    float dose = 0.0f;       // cold taken, in parcels
    int stepsLeft = 0;       // 0: only chilled so far, not in ice
    int stepsMost = 0;
    float wayX = 1.0f, wayY = 0.0f, wayZ = 0.0f;  // the wind that did it: the ice trails away along it
    float x = 0.0f, y = 0.0f, z = 0.0f;           // where it was last
    float health = 0.0f;     // its hit points a step ago
    uint32_t seed = 0;
    bool pushed = false;
};

// A blast on its way. Every field is saved but `strikes`, which are for the eye.
struct ColdBlast {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    std::string ability;
    cold::Stream stream;
    int level = 0;
    int age = 0;
    int flung = 0;           // loose things swept up so far
    bool blowing = true;
    std::vector<cold::Strike> strikes;  // all it has struck so far
};

class COLONY_API FrostSystem {
public:
    FrostSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, FlungSystem& flung, Fire& fire, const DefDatabase& defs);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setSpares(const Spares* spares) { spares_ = spares; }  // whom and what it leaves alone (Spares.h)
    void setStun(std::function<void(Entity pawn, int steps)> hook) { stun_ = std::move(hook); }
    // Whether an energy dome stops this stretch.
    using DomeTest = std::function<bool(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float& t)>;
    void setDomes(DomeTest hook) { domes_ = std::move(hook); }

    // The `spell.cold` block of an Abilities def.
    static FrostNumbers read(const Def& def);

    // A blast begins; returns its number. It blows from `mouth` until its time is up or stop().
    uint32_t blast(Entity caster, const std::string& ability, const cold::Vec& mouth, const cold::Vec& way, int level, uint64_t seed);
    void moveMouth(uint32_t id, const cold::Vec& mouth);
    void stop(uint32_t id);
    // Cold from something that is no wind (a look: Gaze.h): so many parcels at once, by the rules of the first cone there is.
    void touch(Entity thing, float parcels, const cold::Vec& way);

    const std::vector<ColdBlast>& blasts() const { return blasts_; }
    const std::vector<Frozen>& frozen() const { return frozen_; }
    // Null when it isn't in ice.
    const Frozen* find(Entity thing) const;

    void step(size_t eventsBefore);  // after everything that hurts
    void forget(Entity thing);

    void hashState(StateHasher& h) const;
    struct SavedBlast {
        uint32_t id = 0;
        Entity caster = kNoEntity;
        std::string ability;
        cold::Stream::Saved stream;
        cold::Vec mouth;
        int level = 0, age = 0, flung = 0;
        bool blowing = true;
    };
    struct Saved {
        std::vector<Frozen> frozen;
        std::vector<SavedBlast> blasts;
        uint32_t nextBlast = 1;
    };
    Saved save() const;
    void restore(const Saved& saved);

private:
    void blow(ColdBlast& b, cold::Vec& mouth);
    void chill(Entity thing, float dose, const cold::Vec& way, const FrostNumbers& n);
    void freeze(Frozen& f, const FrostNumbers& n);
    void crack(Frozen f, const char* what, float harm, size_t eventsBefore);
    void sweep(ColdBlast& b, Entity item, const cold::Vec& speed, const FrostNumbers& n);
    float hitPoints(Entity thing) const;
    bool place(Frozen& f) const;
    const FrostNumbers* numbers(const std::string& ability) const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    FlungSystem& flung_;
    Fire& fire_;
    const DefDatabase& defs_;
    std::vector<std::pair<std::string, FrostNumbers>> numbers_;
    std::vector<Frozen> frozen_;  // by thing
    std::vector<ColdBlast> blasts_;
    std::vector<cold::Vec> mouths_;  // of each blast, where the hands are now
    uint32_t nextBlast_ = 1;
    std::function<void(Entity, int)> stun_;
    DomeTest domes_;
    std::vector<Event>* events_ = nullptr;
    const Spares* spares_ = nullptr;
};

}  // namespace colony
