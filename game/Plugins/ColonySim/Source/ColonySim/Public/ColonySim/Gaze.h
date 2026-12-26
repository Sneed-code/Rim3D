#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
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
class ThrowSystem;
struct Event;
struct GameTime;
struct GrenadeDanger;

// Creatures that hurt with a look (docs/design/onlooker.md; sneed 2026-12-26: "a monster thats basically a dnd beholder"). One rule for
// any creature whose def has a `gaze` block: each of its eyes picks somebody, shows for a moment where it is going to look, and then does,
// along a thin line that everything solid stops. The line follows whoever it is meant for more slowly than they can run across it.
enum class RayKind : uint8_t {
    Burn = 0,   // sets what it touches alight
    Cold = 1,   // ice (Frost.h)
    Shove = 2,  // throws them back (Thrown.h)
    Rot = 3,    // eats through plate and what is under it
};
inline constexpr int kRayKinds = 4;

enum class GazePhase : uint8_t {
    Aim = 0,   // the eye glows, stronger and stronger
    Beam = 1,  // and there it is
};

// One eye at it. Every field is saved.
struct GazeEye {
    int stalk = 0;  // which of the def's `gaze.eyes`
    RayKind kind = RayKind::Burn;
    GazePhase phase = GazePhase::Aim;
    int step = 0;   // steps in this phase
    Entity target = kNoEntity;
    float x = 0.0f;  // where it looks, metres (z above sea level)
    float y = 0.0f;
    float z = 0.0f;
    float endX = 0.0f;  // where the line ends: at the first thing in its way
    float endY = 0.0f;
    float endZ = 0.0f;
    bool struck = false;  // it has done to somebody what it does: once a look
    bool landed = false;  // it has touched something solid
};

// On a pawn from its first look on. Saved (section "gaze").
struct Gazer {
    std::vector<GazeEye> eyes;
    int64_t nextAt = 0;    // no new look before this step
    int64_t closeAt = 0;   // it hangs back and looks until this step, then comes in to bite (0: it hasn't begun)
    int64_t farAt = 0;     // and this is when it has bitten enough
    int lastKind = -1;
    int looks = 0;
};

// A def's `gaze` block.
struct GazeSpec {
    struct Eye {
        float ahead = 0.0f, left = 0.0f, up = 0.0f;  // metres from the middle of its feet's place
    };
    struct Ray {
        RayKind kind = RayKind::Burn;
        float power = 0.0f;        // damage (Burn, Rot), parcels of cold (Cold), metres a second for 75 kg (Shove)
        float penetration = 0.0f;
        DefId damage;
    };
    std::vector<Eye> eyes;
    std::vector<Ray> rays;
    float range = 18.0f;
    float keep = 5.0f;         // nearer than this it doesn't stay to look on
    int atOnce = 2;
    int aimSteps = 24;
    int beamSteps = 14;
    int coolLeast = 40;        // steps between one look and the next
    int coolMost = 90;
    int farSteps = 270;        // it hangs back this long...
    int nearSteps = 240;       // ...and then comes in this long
    float follow = 5.0f;       // metres a second its look goes after somebody while it aims
    float sweep = 2.4f;        // and while it burns
};

class COLONY_API GazeSystem {
public:
    GazeSystem(Things& things, Map& map, CombatSystem& combat, HealthSystem& health, Fire& fire, FrostSystem& frost, ThrowSystem& thrown,
               const DefDatabase& defs, const GameTime& time);

    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Whether an energy dome stops this stretch, taking `damage`, and where on it (Sim::shieldStops).
    using DomeTest = std::function<bool(float x0, float y0, float z0, float x1, float y1, float z1, Entity by, float damage, float& t)>;
    void setDomes(DomeTest hook) { domes_ = std::move(hook); }

    const GazeSpec* specOf(Entity pawn) const;
    const Gazer* of(Entity pawn) const;
    Gazer& on(Entity pawn);
    // Where one of its eyes is now.
    bool eyeAt(Entity pawn, const GazeSpec& spec, int stalk, float& x, float& y, float& z) const;
    // Whether somebody can be looked at: in reach and nothing solid between.
    bool sees(Entity pawn, Entity target) const;
    // Turns an eye that has nothing to do on one of these, when it is time to. The first is whom it is after, the others whoever else is about.
    bool lookAt(Entity pawn, const std::vector<Entity>& who, Rng& rng);
    void step(Rng& rng);
    // What anybody can see coming (FighterSystem::setWarnings).
    void warn(std::vector<GrenadeDanger>& out) const;

    uint64_t looks() const { return looks_; }  // counters for tests and simrun
    uint64_t hits() const { return hits_; }
    void hashThing(Entity e, StateHasher& h) const;

private:
    void burn(Entity pawn, const GazeSpec& spec, GazeEye& eye, Rng& rng);
    void touch(Entity pawn, const GazeSpec::Ray& ray, GazeEye& eye, Entity who, int part, float dx, float dy, Rng& rng);
    void tell(Entity pawn, const GazeEye& eye, const char* what, Entity target = kNoEntity, float amount = 0.0f);
    int64_t now() const;

    Things& things_;
    Map& map_;
    CombatSystem& combat_;
    HealthSystem& health_;
    Fire& fire_;
    FrostSystem& frost_;
    ThrowSystem& thrown_;
    const DefDatabase& defs_;
    const GameTime& time_;
    std::vector<Event>* events_ = nullptr;
    DomeTest domes_;
    std::unordered_map<uint32_t, GazeSpec> specs_;  // by the race's def
    uint64_t looks_ = 0;
    uint64_t hits_ = 0;
};

// "burn", "cold", "shove", "rot".
COLONY_API const char* rayName(RayKind kind);

}  // namespace colony
