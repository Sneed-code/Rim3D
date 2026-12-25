#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Power.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class AircraftSystem;
class Construction;
class Fire;
class HealthSystem;
class Map;
class PitchedRoofs;
class Plants;
class Rng;
class Roads;
class StateHasher;
class Things;

// Hanging power wires (docs/design/power-wires.md, sneed 2026-12-23): a wire runs through the air between two places it
// can be fastened to (a pole, a machine that uses, makes or stores power, or a wall), at any height. It is planned by
// two clicks, strung by a builder, sags by its length, carries power on the same nets as the conduits on the ground
// (PowerGrid asks `links`), and comes down when it is shot, blown up, burnt, struck, or loses an end. A torn end on a
// working net shocks whoever touches it, or stands in the same water.

// Where one end is fastened: a building's cell (any cell of it), and whether it goes up a short mast over a wall's top
// instead of a bracket on its face. By cell, not by entity, so a wire can be planned between plans and is still there when a lost pole
// is built again.
struct WireAnchor {
    CellPos cell;
    bool high = false;
    uint8_t slot = 0;  // a pole's insulator
};

enum class WireState : uint8_t { Planned, Hoisted, Strung, Broken };  // Hoisted: fastened at `a`, not at `b` yet
enum class WireEndKind : uint8_t { None, Pole, Machine, Wall };

struct Wire {
    uint32_t id = 0;
    WireAnchor a;
    WireAnchor b;
    WireState state = WireState::Planned;
    int copper = 0;        // put into it so far
    float hp = 0.0f;
    float breakAt = 0.5f;  // Broken: how far from `a` (0 to 1) it tore
    bool remove = false;   // the player wants it down
    int64_t since = 0;     // the step it tore, or lost an end
};

struct WirePoint {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// One end as the world has it now.
struct WireEnd {
    WireEndKind kind = WireEndKind::None;
    Entity building = kNoEntity;  // the building or its plan
    bool built = false;
    CellRect rect;
    WirePoint at;                 // where the wire is held, metres (z above sea level)
    float foot = 0.0f;            // the ground under it
    float mastFrom = 0.0f;        // Machine, and a Wall's mast: where the short mast starts (its height above sea level); else at.z
    float span = 0.0f;            // the longest wire it holds, metres on the ground
    float pull = 45.0f;           // how tight: sag = span^2 / (8 pull)
    float bodyFoot = 0.4f;        // how far a climber's body stands from the middle at the foot, and at the wire
    float bodyTop = 0.4f;
    bool ownRungs = false;        // step bolts or rungs of its own; else a ladder is leant on it
    float rungX = 0.0f, rungY = 0.0f;  // the side those are climbed on, from the middle (a pole's back)
};

// A wire's hanging curve: a parabola, as every nearly level wire hangs.
struct WireSpan {
    WirePoint a;
    WirePoint b;
    float sag = 0.0f;     // under the straight line, at its middle
    float length = 0.0f;  // of the wire itself
    float ground = 0.0f;  // the distance between the ends on the ground
    COLONY_API WirePoint at(float t) const;
};

// A torn wire's half: it hangs from its end and the rest lies on the ground.
struct WireTail {
    bool there = false;
    bool live = false;
    WirePoint top;
    WirePoint foot;       // straight under, or where it stops in the air when it is too short
    WirePoint tip;        // along the ground
    float length = 0.0f;
    bool onGround = false;
    int level = 0;        // the floor it lies on or hangs over
};

// Height of what a loose wire comes down on at a point: the highest upper floor under `below`, else the ground.
COLONY_API float wireGround(const Map& map, float x, float y, float below, int* level = nullptr);

struct WireRules {
    float minClearM = 2.4f;
    float roadClearM = 4.5f;
    float touchM = 0.2f;
    float copperPerM = 0.25f;
    float hitPoints = 20.0f;
    float hitRadiusM = 0.1f;
    float insulatorRadiusM = 0.18f;
    float machineSpanM = 14.0f;
    float machinePull = 45.0f;
    int machineWires = 4;
    int wallWires = 2;
    float mastTopM = 3.3f;        // a machine's service mast reaches this high over the ground at least
    float wallMastM = 1.8f;       // a wall's mast, over its top
    float climbPerStep = 0.017f;  // metres a step
    float reachM = 1.65f;         // from the feet to the hands at work
    float workSteps = 300.0f;     // fastening one end, at speed 1
    float shockDamage = 9.0f;
    float shockDamageWet = 15.0f;
    float shockReachM = 0.6f;
    int waterReach = 4;           // cells
    int stunSteps = 75;
    float throwSpeed = 3.5f;  // whom a shock knocks out flies clear of the wire: metres a second along the ground
    float throwUp = 2.0f;     // and upwards
    int shockEverySteps = 90;
    float sparkFireChance = 0.02f;  // every second a live end lies on something dry
    float burnPerSecond = 1.0f;     // hit points a second over a fire, by its size
    float fireReachM = 3.0f;
    float refund = 0.5f;
    int coilSteps = 2500;           // a wire whose end is gone for good is coiled up after this
    static WireRules read(const DefDatabase& defs);
};

struct WireHolder;  // what stands in a cell to fasten a wire to (Wires.cpp)

// A pole kind (a Things def's `wires`).
struct WirePoleSpec {
    float span = 14.0f;
    float pull = 45.0f;
    float bodyFoot = 0.4f;
    float bodyTop = 0.35f;
    float core = 0.12f;                 // how far from its middle a wire has to pass the pole itself, at the insulators
    std::vector<WirePoint> insulators;  // from the middle of the footprint, facing North
};

struct WirePlan {
    std::string whyNot;   // empty: it can go there
    std::string warning;  // a tree close by
    WireAnchor a;
    WireAnchor b;
    WireSpan span;
    float maxSpan = 0.0f;
    float clearance = 0.0f;  // the least room under it
    int copper = 0;
};

// What the game draws.
struct WireView {
    uint32_t id = 0;
    WireState state = WireState::Planned;
    WireSpan span;
    std::array<float, 2> mastFrom{};
    std::array<WireEndKind, 2> kinds{};
    float breakAt = 0.5f;
    std::array<WireTail, 2> tails;
    bool live = false;
    bool remove = false;
    Entity carrier = kNoEntity;  // Hoisted: the builder walking with its free end
    std::string blocked;         // why no builder comes
};

// A builder at a wire's end, for the game to draw (JobSystem::wirePose).
struct WirePose {
    uint32_t wire = 0;      // working on this one; 0 for none
    bool carrying = false;  // the wire's free end is in its hands
    bool at = false;        // on the pole or ladder: the rest
    bool climbing = false;
    bool up = true;
    bool working = false;
    bool ladder = false;    // a ladder is leant there, from (footX, footY) on the ground to (topX, topY) `height` up
    float share = 0.0f;
    float lift = 0.0f;      // the feet over the ground
    float height = 0.0f;
    float x = 0.0f, y = 0.0f;
    float faceX = 1.0f, faceY = 0.0f;
    float footX = 0.0f, footY = 0.0f, topX = 0.0f, topY = 0.0f;
};

// On a pawn that left a pole or ladder half-way (an order, an alarm): it slides down before it can walk. `lift` over the
// ground, `from` where it came off. Saved.
struct OffPole {
    float lift = 0.0f;
    float x = 0.0f;
    float y = 0.0f;
};

// A climb at one end of a wire, from the steps worked: how high the feet are (0 to 1 of the climb) and which way.
struct WireClimb {
    float share = 0.0f;
    bool climbing = false;
    bool up = true;
    bool working = false;
    bool done = false;
};

class COLONY_API Wires {
public:
    struct Links {
        Construction* construction = nullptr;
        Plants* plants = nullptr;
        PowerGrid* power = nullptr;
        Roads* roads = nullptr;
        PitchedRoofs* pitchedRoofs = nullptr;
        AircraftSystem* aircraft = nullptr;
        Fire* fire = nullptr;
        HealthSystem* health = nullptr;
        std::function<void(Entity pawn, int steps)> stun;
        std::function<void(Entity pawn)> shocked;  // it gives up what it was at
        std::function<void(Entity pawn, float vx, float vy, float vz)> fling;  // metres a second
    };

    Wires(Map& map, Things& things, const DefDatabase& defs, std::vector<Event>& events);
    void setLinks(Links links) { links_ = std::move(links); }
    // A builder at work on that very wire holds it with insulated gloves: no shock.
    void setExcused(std::function<bool(Entity pawn, uint32_t wire)> excused) { excused_ = std::move(excused); }
    // How tall a tree of this def stands at this growth (millionths), metres.
    void setTreeHeight(std::function<float(DefId, int)> height) { treeHeight_ = std::move(height); }

    const WireRules& rules() const { return rules_; }
    const WirePoleSpec* pole(DefId def) const;  // null when the def is no pole
    DefId material() const { return material_; }

    // ---- Planning ---------------------------------------------------------------------------------
    // The wire from `a` to `b` as it would hang, and why it can't be. For walls it tries the bracket first, then the mast.
    WirePlan plan(CellPos a, CellPos b) const;
    // The same to a pole that is not there yet: `poleDef` planned with its footprint's first cell at `origin`. A pole
    // that is only planned and has no wire yet is turned so its arms stand square to its first wire.
    WirePlan planToNew(CellPos a, DefId poleDef, CellPos origin) const;
    // Plans it; 0 with `error` when it can't be.
    uint32_t place(CellPos a, CellPos b, std::string& error);
    // Drops a plan; marks a strung wire to be taken down (or not any more).
    bool remove(uint32_t id, bool on, std::string& error);
    // Strings it at once (dev, tests).
    bool finish(uint32_t id);
    // What a wire end can be fastened to in this cell, plans too; `None` with the reason.
    WireEnd endAt(const WireAnchor& anchor, WirePoint towards) const;
    std::string whyNoEnd(CellPos cell) const;
    float buildingTop(Entity building, CellPos c) const;  // metres over its floor

    // ---- Asking -----------------------------------------------------------------------------------
    const std::vector<Wire>& all() const { return wires_; }
    const Wire* find(uint32_t id) const;
    WireEnd end(const Wire& wire, int which) const;
    WireSpan span(const Wire& wire) const;
    WireTail tail(const Wire& wire, int which) const;
    bool live(const Wire& wire, int which) const;  // that end is on a net with power
    // The wire wants a builder now: to be strung, mended or taken down. `why` when something is in its way.
    bool wantsWork(const Wire& wire, std::string* why = nullptr) const;
    int copperMissing(const Wire& wire) const;
    // A wire is fastened to this building (so it isn't taken down under it).
    bool holdsUp(Entity building) const;
    bool takingDown(const Wire& wire) const;
    // The nearest wire to a point, within `reach` metres (picking).
    uint32_t nearest(WirePoint p, float reach) const { return nearest(p, p, reach, nullptr); }
    // The nearest to a line of sight from `p` to `q`; `along` gets how far along it (0 to 1).
    uint32_t nearest(WirePoint p, WirePoint q, float reach, float* along) const;
    void views(std::vector<WireView>& out) const;
    // For the grid, in id order.
    void links(std::vector<WireLink>& out) const;
    uint64_t changes() const { return changes_; }
    // A pawn could touch a live end standing here (the path costs of danger).
    bool dangerAt(float x, float y, int level) const;

    // ---- Work (WireJobs.cpp) ----------------------------------------------------------------------
    float climbHeight(const Wire& wire, int which) const;
    WireClimb climb(const Wire& wire, int which, float progress) const;
    // Copper into the wire; how much it took.
    int addCopper(uint32_t id, int count);
    void fastened(uint32_t id, int which);  // that end's work is done

    // ---- The world --------------------------------------------------------------------------------
    // Shots: the first wire crossed by the segment before `maxT` is hurt and may tear. The shot flies on.
    void shot(float x0, float y0, float z0, float x1, float y1, float z1, float maxT, float damage);
    void hurt(uint32_t id, float damage, float at, const char* why);
    void step(int64_t now, size_t eventsFrom, Rng& rng);

    void hashState(StateHasher& h) const;
    struct Shocked {
        Entity pawn = kNoEntity;
        int64_t until = 0;
    };
    struct Saved {
        uint32_t nextId = 1;
        std::vector<Wire> wires;
        std::vector<Shocked> shocked;
        std::vector<std::pair<Entity, OffPole>> sliding;
        bool lookAgain = true;  // something was built since the wires were last looked at
    };
    Saved save() const;
    bool restore(Saved saved, std::string& error);
    void afterLoad();  // once everything else is back, the power too: what is not saved is worked out as it was

    // Extra path cost of the ground beside live torn ends, tenths of a metre a cell; empty without any.
    const std::vector<uint8_t>& dangerLayer() const { return danger_; }

    uint64_t shocks() const { return shocks_; }

private:
    uint64_t buildingsNow() const;
    struct Cached {
        WireEnd ends[2];
        WireSpan span;
        float minX = 0.0f, minY = 0.0f, minZ = 0.0f, maxX = 0.0f, maxY = 0.0f, maxZ = 0.0f;
        WireTail tails[2];
        std::string blocked;
    };

    WireSpan spanOf(const WireEnd& a, const WireEnd& b) const;
    std::string whyBlocked(const WireEnd& a, const WireEnd& b, const WireSpan& s, float& clearance, std::string* warning) const;
    std::string solidAt(float x, float y, float z, const WireEnd& a, const WireEnd& b) const;
    uint8_t freeSlot(const WireHolder& h, const WirePoleSpec& spec, WirePoint towards) const;
    Rot4 facing(const WireHolder& h, WirePoint towards) const;
    WireEnd endOf(const WireHolder& h, const WireAnchor& anchor, WirePoint towards) const;
    int wiresAt(const CellRect& rect) const;
    void refresh();
    void cache(size_t i);
    void tearDown(size_t i);
    void changed();
    void tell(EventType type, const Wire& w, WirePoint at, float amount, const char* message);
    void dangerStep();
    void shockStep(int64_t now, Rng& rng);
    void giveBack(const WireEnd& near, int count);
    WireTail tailOf(const Wire& w, const Cached& c, int which) const;

    Map& map_;
    Things& things_;
    const DefDatabase& defs_;
    std::vector<Event>& events_;
    Links links_;
    std::function<bool(Entity, uint32_t)> excused_;
    std::function<float(DefId, int)> treeHeight_;
    WireRules rules_;
    DefId material_;
    DefId burn_;
    std::vector<WirePoleSpec> poles_;
    std::vector<int> poleOf_;  // by def, -1 for none
    std::vector<Wire> wires_;  // in id order
    std::vector<Cached> cached_;
    std::vector<Shocked> shocked_;
    bool anyBroken_ = false;  // false only when no wire is torn
    std::vector<uint8_t> danger_;
    std::vector<int> dangerCells_;
    uint32_t nextId_ = 1;
    uint64_t changes_ = 0;
    uint64_t seenBuildings_ = ~uint64_t{0};
    bool lookAgain_ = true;  // from the save: something was built since the wires were last looked at
    uint64_t shocks_ = 0;
};

}  // namespace colony
