#pragma once

// Who is held, by what, and what they do meanwhile (docs/design/captives.md): prisoners, arrested colonists, people carried off or
// carried to a cell, people for sale and captives in an enemy's base. One rule reads it off what the game knows already, so nothing is
// put on or taken off by hand and nothing of it is saved: whoever is a prisoner wears irons, and whoever no longer is has none.
// How restraints hold a body is Bound.h; what somebody wears is never looked at nor changed here.

#include "ColonySim/Api.h"
#include "ColonySim/Bound.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Map.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class HealthSystem;
class Rooms;
class Things;
class TradeSystem;
struct Visit;

enum class HeldAs : uint8_t {
    No,
    Prisoner,  // in the colony's own cells
    ForSale,   // at a market's stall or walking with a slave caravan
    Taken,     // in an enemy's base, until somebody comes for them
    Carried,   // over somebody's shoulder, tied
};
COLONY_API const char* heldAsName(HeldAs as);

// The numbers from Rules/CaptiveRules. All ours: RimWorld draws no restraints.
struct COLONY_API CaptiveRules {
    bool present = false;
    float gapM = 1.12f;          // between two people chained neck to neck
    float joinM = 2.5f;          // further off than this from the one ahead, somebody walks by themselves
    float catchUp = 1.6f;        // how much faster than the line one who has fallen behind may step
    float stumbleEvery = 95.0f;  // real seconds at 1x between two stumbles in a walking line (0: never)
    float stumbleSeconds = 3.7f; // the line waits this long
    float poseSeconds = 45.0f;   // real seconds at 1x before somebody sits down, stands up or kneels instead
    float sitShare = 0.4f;       // of the times somebody standing about sits down instead
    float hogtiedShare = 0.34f;  // of captives in an enemy's base
    float pullEvery = 38.0f;     // real seconds at 1x between two tries at the chains
    float freedSeconds = 4.2f;   // somebody let go rubs their wrists this long
    int shackleHours = 4;        // a prisoner hangs in the shackles this long before they get a rest from them
    int restHours = 1;

    static CaptiveRules read(const DefDatabase& defs);
};

// Somebody held, this step.
struct HeldPawn {
    Entity pawn = kNoEntity;
    HeldAs as = HeldAs::No;
    bound::Holds holds;
    Entity ahead = kNoEntity;  // chained by the neck to this one
    Entity shackles = kNoEntity;  // the building they hang in
    float pace = 0.0f;         // metres a real second they can walk at most
    int stumble = -1;          // steps since they caught a foot, -1 not
    bool led = false;          // pulled along by the one ahead, not walking by themselves
};

// What somebody held does when they have nothing to do: a `when` of the Motions defs, or null for nothing special.
struct HeldActing {
    const char* when = nullptr;
    int64_t since = 0;  // steps since it began, -1: it has no beginning
};

// On somebody held, and for a moment afterwards on somebody let go. Not saved: only for how it looks.
struct HeldMark {
    bool held = true;
    int64_t freedAt = 0;  // step
};

class COLONY_API CaptiveSystem {
public:
    CaptiveSystem(Things& things, Map& map, HealthSystem& health, const DefDatabase& defs);

    const CaptiveRules& rules() const { return rules_; }
    void setTrade(const TradeSystem* trade) { trade_ = trade; }
    void setRooms(Rooms* rooms) { rooms_ = rooms; }
    // How tall somebody is, metres: the chain between short legs is a shorter one.
    void setHeight(std::function<float(Entity)> height) { height_ = std::move(height); }

    // Looks who is held, from what the world is like now and nothing else. First thing in a step, so that a loaded game goes on the same.
    void look(int64_t steps);
    // The same again once all have moved, and the chained lines go on behind their leaders.
    void step(int64_t steps);

    // Null for somebody free.
    const HeldPawn* held(Entity pawn) const;
    const std::vector<HeldPawn>& all() const { return held_; }
    // How many steps ago this one was let go, -1 for not lately.
    int64_t freedFor(Entity pawn) const;
    // What they do now, standing or walking about with nothing to do. `walking`: under way.
    HeldActing acting(const HeldPawn& who, bool walking) const;

    // The fastest this one may walk (metres a real second), for its irons or for those of the line it travels with. 0: it stands still
    // (or is led). Negative: no limit.
    float paceLimit(Entity pawn) const;

    // ---- Wall shackles and frames as furniture (`building.shackles` of a Things def)
    bool isShackles(Entity building) const;
    // Free ones in the same room as the prisoner, the nearest first; `cell` is where they walk to.
    bool findShackles(Entity prisoner, Entity& building, CellPos& cell) const;
    // Where somebody hangs in them, metres, and the way they look.
    struct Place {
        float x = 0.0f;
        float y = 0.0f;
        float faceX = 0.0f;
        float faceY = 1.0f;
    };
    Place hangAt(Entity building) const;

private:
    void find();
    void lines(bool move);
    void lead(const Visit& visit, bool move);
    void mark();
    uint32_t draw(Entity pawn, int64_t round, uint32_t salt) const;
    float paceOf(Entity pawn) const;
    HeldPawn* of(Entity pawn);

    Things& things_;
    Map& map_;
    HealthSystem& health_;
    const DefDatabase& defs_;
    const TradeSystem* trade_ = nullptr;
    Rooms* rooms_ = nullptr;
    std::function<float(Entity)> height_;
    CaptiveRules rules_;
    std::vector<HeldPawn> held_;  // in id order
    struct SlowVisit {
        uint32_t visit = 0;
        float pace = 0.0f;
    };
    std::vector<SlowVisit> slow_;
    int64_t steps_ = 0;
};

}  // namespace colony
