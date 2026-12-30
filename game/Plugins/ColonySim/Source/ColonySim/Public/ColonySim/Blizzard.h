#pragma once

#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class CombatSystem;
class Fire;
class HealthSystem;
class Map;
class Rng;
class Spares;
class StateHasher;
class Things;

// Blizzard (sneed 2026-12-30, docs/design/abilities.md "Blizzard"): a black, freezing cloud over a circle of ground, and out of it for ten
// seconds a howling wind full of snow and ice. It is 50 below in there. Whoever stands in it gets slower by a twentieth of their pace each
// second and whiter with rime; out of it, or when it is over, all of that thaws away again in ten seconds. Friend and foe alike get cold;
// the ice only hurts whom the player's spells don't spare (Spares.h), and never its caster.

struct BlizzardNumbers {
    float radius = 5.0f;         // metres
    int life = 300;              // steps it blows
    int thaw = 300;              // steps all it has done takes to go
    float slowPerSecond = 0.05f;  // of their pace
    float slowMost = 0.75f;      // never more than this, however many storms
    int every = 30;              // steps between two bites of the ice
    float damage = 2.0f;
    float penetration = 0.0f;
    float machineShare = 1.0f;
    float celsius = -50.0f;
    DefId damageType;
};

// One storm. It stays in the list while the ground under it still thaws. Every field is saved.
struct Blizzard {
    uint32_t id = 0;
    Entity caster = kNoEntity;
    std::string ability;
    float x = 0.0f, y = 0.0f, z = 0.0f;  // on the floor
    float radius = 5.0f;
    float high = 7.0f;           // metres from the floor to the underside of its cloud; low under a roof
    int level = 0;
    int age = 0;
    int life = 300, thaw = 300;  // steps
    uint32_t seed = 0;
    std::vector<uint8_t> cells;  // which of the square of cells round it the wind gets to: walls keep it out
    int half() const { return static_cast<int>(std::ceil(radius)) + 1; }
    bool blows() const { return age < life; }
};

// How cold somebody is. Every field is saved.
struct Chilled {
    Entity thing = kNoEntity;
    float slow = 0.0f;  // of their pace that is gone
    float peak = 0.0f;  // what it was when they got out: it all goes in the same time
    bool inside = false;
};

// One formula for the sim, the screen and the films.
namespace blizzard {

inline constexpr float kSteps = 30.0f;
inline constexpr float kWind = 24.0f;    // metres a second at its hardest
inline constexpr float kFrosted = 0.5f;  // slowed by this much somebody is as white as they get

inline float ease(float from, float to, float v) {
    const float t = std::clamp((v - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// How hard it blows, 0 to 1, so many seconds after it broke: at once, and in the last second it dies down.
inline float strength(float seconds, float life) { return ease(0.0f, 0.45f, seconds) * (1.0f - ease(life - 1.1f, life + 0.4f, seconds)); }

// The rime on the ground, 0 to 1: it gathers all the while it blows, and is gone `thaw` seconds later.
inline float rime(float seconds, float life, float thaw) {
    const float gathers = 0.35f * ease(0.0f, 1.2f, seconds) + 0.65f * std::clamp(seconds / std::max(0.1f, life * 0.8f), 0.0f, 1.0f);
    return seconds <= life ? gathers : gathers * (1.0f - ease(0.0f, 1.0f, (seconds - life) / std::max(0.1f, thaw)));
}

// The wind at a place seen from the middle of the storm at the ground, metres a second: round and round, down out of the cloud, out along the
// ground, in gusts. It ends at the storm's edge.
inline void windAt(float px, float py, float pz, float radius, float high, float seconds, float strong, uint32_t seed, float out[3]) {
    const float r = std::sqrt(px * px + py * py);
    const float s = r / std::max(0.1f, radius);
    out[0] = out[1] = out[2] = 0.0f;
    if (s >= 1.25f || pz > high * 1.6f || strong <= 0.0f) {
        return;
    }
    const float phase = static_cast<float>(seed % 628U) * 0.01f;
    const float gust = 0.78f + 0.15f * std::sin(seconds * 2.3f + phase + px * 0.35f) + 0.12f * std::sin(seconds * 5.1f + 1.7f * phase - py * 0.5f);
    const float goes = kWind * strong * gust * (1.0f - ease(0.85f, 1.25f, s));
    const float turn = 0.25f + 0.75f * ease(0.0f, 0.55f, s);
    const float low = 1.0f - ease(0.0f, 0.35f, std::max(0.0f, pz) / std::max(0.5f, high));
    const float ux = r > 0.01f ? px / r : 1.0f, uy = r > 0.01f ? py / r : 0.0f;
    out[0] = goes * (-uy * turn + ux * 0.22f * low);
    out[1] = goes * (ux * turn + uy * 0.22f * low);
    out[2] = -goes * 0.30f * (1.0f - low);
}

}  // namespace blizzard

class COLONY_API BlizzardSystem {
public:
    BlizzardSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, Fire& fire, const DefDatabase& defs);
    void readNumbers(const TunedDefs& defs);  // again, when the master menu changed some (AbilityTuning.h)

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    void setSpares(const Spares* spares) { spares_ = spares; }

    const BlizzardNumbers* numbers(const std::string& ability) const;
    // It breaks loose over that place.
    void open(Entity caster, const std::string& ability, float x, float y, float z, int level, uint32_t seed);

    const std::vector<Blizzard>& storms() const { return storms_; }
    const std::vector<Chilled>& chilled() const { return chilled_; }  // by thing
    const Chilled* find(Entity thing) const;
    // Whether the wind of a storm gets there; `up`: metres over the floor.
    bool inside(const Blizzard& storm, float x, float y, int level, float up = 0.0f) const;
    float moveFactor(Entity pawn) const;
    // The air there with the storms in it.
    float airAt(CellPos cell, float air) const;

    void step(Rng& rng);
    void forget(Entity thing);

    void hashState(StateHasher& h) const;
    struct Saved {
        std::vector<Blizzard> storms;
        std::vector<Chilled> chilled;
        uint32_t next = 1;
    };
    Saved save() const { return Saved{storms_, chilled_, next_}; }
    void restore(const Saved& saved);

private:
    void tell(const char* what, const Blizzard& storm, Entity target, float x, float y, float z, float amount);
    void blow(Blizzard& storm, const BlizzardNumbers& n, Rng& rng);

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    Fire& fire_;
    const DefDatabase& defs_;
    std::vector<std::pair<std::string, BlizzardNumbers>> numbers_;
    std::vector<Blizzard> storms_;   // by id
    std::vector<Chilled> chilled_;
    uint32_t next_ = 1;
    std::vector<Event>* events_ = nullptr;
    const Spares* spares_ = nullptr;
};

}  // namespace colony
