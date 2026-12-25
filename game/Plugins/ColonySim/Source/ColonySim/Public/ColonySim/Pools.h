#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace colony {

class Flood;
class Map;
class StateHasher;
class Things;
struct FacilityAction;
struct PoolMoveBook;

// Swimming pools and swimming for fun (docs/design/pools.md).
//
// - A pool is dug cell by cell (a building with `building.dugPool`, dragged like a floor), at any size and shape, under the
//   open sky, under a roof or in a glass house. Cells that touch are one pool: it slopes along its longer way from a shallow
//   to a deep end, has steps at one and a ladder at the other, and one water level (Map::setPool, Flood).
// - Its water is the game's own: a pipe with an open valve aimed at it fills it and stops when it is full, or colonists carry
//   water from a river or lake nearby. An above-ground pool (`building.swimPool`) brings its own.
// - Colonists swim for recreation, in pools and in calm natural water. JobSystem::play asks PoolSystem what a swimmer does
//   next (`Swim`), MovementSystem takes it there.

struct COLONY_API PoolRules {
    float shallowM = 1.1f;         // depth of the shallow end, the ground's edge down to the tiles
    float deepM = 2.3f;
    float evenM = 1.2f;            // the whole of a pool shorter than `slopeFromM`
    float slopeFromM = 6.0f;       // pools at least this long slope
    float slopeStart = 0.35f;      // share of the length where the slope begins and ends
    float slopeEnd = 0.7f;
    float gapM = 0.12f;            // the water stands this far below the edge when full
    float drainLitresPerStep = 40.0f;
    float carryLitres = 400.0f;    // what one trip by hand brings (many buckets, in truth)
    float carryRadius = 60.0f;     // how far away the river or lake may be
    float refillBelowM = 0.15f;    // topped up by hand when it is this far under full
    float swimLeastM = 0.9f;       // water one can lie in and swim
    float treadLeastM = 1.55f;     // water one can tread without touching the bottom
    float shoreLeastM = 1.2f;      // natural water worth going in
    float shoreFlowMost = 0.5f;    // m/s: no swimming for fun in a stronger current
    float leastAirC = 16.0f;       // colder air than this, nobody goes in
    float hotAirC = 30.0f;         // hotter than this, a swim is worth `hotJoy` as much
    float hotJoy = 1.3f;
    float waterMostC = 26.0f;      // a body waist deep or more in water feels at most this
    float cellsPerSwimmer = 4.0f;
    float pathCost = 12.0f;        // metres a walker would rather go round than cross one cell of a pool
    float freshSeconds = 86400.0f; // the good of a swim: this long
    float freshMove = 1.03f;       // and this much quicker on one's feet
    int leastSwimSteps = 600;      // a swim shorter than this does no good

    static PoolRules read(const DefDatabase& defs);
};

// On every dug pool cell. The three choices are the whole pool's: all its cells say the same.
struct PoolPart {
    float ground = std::nanf("");  // the ground's height round the cell when it was dug: the edge is never above it
    bool byHand = true;            // colonists carry water to it
    bool flip = false;             // deep end at the other end
    bool emptying = false;
};

enum class SwimStroke : uint8_t { None, Crawl, Breast, Back, Butterfly, Tread, Float, Stand, GetIn, GetOut, SitIn, PullOut, LadderIn, LadderOut };
inline constexpr int kSwimStrokes = 14;
// The recorded ways in and out of a dug pool (PoolMoves.h).
inline constexpr bool swimIsMove(SwimStroke stroke) { return stroke >= SwimStroke::SitIn; }
COLONY_API const char* swimStrokeName(SwimStroke stroke);
// Share of its walking speed a body makes with a stroke, 0 for one that stays in place.
COLONY_API float swimStrokePace(SwimStroke stroke);

enum class SwimPhase : uint8_t { Change, GetIn, Water, GetOut };

// On a pawn swimming for fun, while its Recreate job plays.
struct Swim {
    SwimPhase phase = SwimPhase::Change;
    SwimStroke stroke = SwimStroke::None;
    float toX = 0.0f;      // where it swims to
    float toY = 0.0f;
    float homeX = 0.0f;    // where it went in: natural water is swum round here
    float homeY = 0.0f;
    int64_t until = 0;     // sim step this phase or leg ends at the latest
    int64_t swum = 0;      // steps in the water
    // Over a dug pool's edge by one of the recorded moves, `move` None without one.
    SwimStroke move = SwimStroke::None;
    float edgeX = 0.0f;    // on the edge line, where the clip has its origin
    float edgeY = 0.0f;
    int outX = 0;          // from the pool to the stones
    int outY = 0;
    int64_t began = -1;    // sim step the move began, -1 while it is still on its way there
    float pace = 0.0f;     // metres a step while the move goes on
};

// After a good swim (saved): a little fitter for a day.
struct SwimFresh {
    int64_t until = 0;  // game second
};

enum class PoolFitKind : uint8_t { Steps, Ladder };

// Steps or a ladder at a pool's edge: the middle of the cell side it is at, and the way into the water.
struct PoolFit {
    PoolFitKind kind = PoolFitKind::Steps;
    CellPos cell;     // the pool cell it stands in
    int intoX = 0;    // from the edge into the pool
    int intoY = 0;
};

struct Pool {
    Entity anchor = kNoEntity;       // its first cell's building: what jobs at this pool name
    bool above = false;              // an above-ground pool, one building with its own water
    std::vector<CellPos> cells;      // row by row
    CellRect box;
    bool alongX = true;              // which way it slopes
    float rim = 0.0f;                // the edge's height; full, the water stands gapM below
    float deepest = 0.0f;
    float full = 0.0f;               // the water's height when full
    double fullM3 = 0.0;
    bool byHand = true;
    bool flip = false;
    bool emptying = false;
    std::vector<CellPos> edge;       // walkable cells round it, where one gets in and out
    std::vector<PoolFit> fits;
    bool hasSource = false;          // natural water within carrying distance ...
    CellPos source;                  // ... and where to stand to scoop it up
};

class COLONY_API PoolSystem {
public:
    PoolSystem(Map& map, Things& things, const DefDatabase& defs);
    ~PoolSystem();

    void setFlood(Flood* flood) { flood_ = flood; }
    // How broad a pawn is (bodyGirth): the ladder is too narrow for some.
    void setGirth(std::function<float(Entity)> girth) { girth_ = std::move(girth); }
    const PoolMoveBook& moves() const { return *moves_; }
    const PoolRules& rules() const { return rules_; }

    // Works the pools out again if buildings changed: called before anything asks, and after a load before the water is put back.
    void refresh();
    // Once a step, before the water flows.
    void step();

    const std::vector<Pool>& all() const { return pools_; }
    uint64_t changes() const { return changes_; }  // goes up when any pool changed shape
    const Pool* poolAt(CellPos c) const;
    const Pool* poolOf(Entity building) const;
    double waterM3(const Pool& pool) const;
    // The water's height, NaN when dry.
    float level(const Pool& pool) const;
    bool isFull(const Pool& pool) const;
    // Whether a pipe may go on pouring into this cell: false in a pool that is full or being emptied.
    bool takesWater(CellPos c) const;
    // One trip by hand poured in.
    void pourIn(const Pool& pool);
    // Whether colonists should carry water to it now.
    bool wantsWater(const Pool& pool) const;
    int places(const Pool& pool) const;  // how many can swim at once
    const std::vector<uint8_t>& walkCostLayer() const { return costs_; }

    // ---- Swimming ----
    bool swimmable(const Pool& pool) const;  // enough water to swim in
    // Calm natural water off a dry bank cell, and which way to go in.
    bool shoreWay(CellPos bank, int& dx, int& dy) const;
    // Sets a swimmer going from where it stands, `pool` null in natural water. False if there is no water to go into.
    bool begin(Entity pawn, const Pool* pool, int64_t step);
    // One step of a swim: what it does next. `done`: the swim's time is up, it gets out. False once it is out.
    bool swim(Entity pawn, const Pool* pool, int64_t step, bool done);

    // The panel of a dug pool (Facilities).
    std::vector<std::string> lines(Entity building) const;
    std::vector<FacilityAction> actions(Entity building) const;
    bool command(Entity building, const std::string& action, std::string& error);

    void hashThing(Entity e, StateHasher& h) const;

private:
    void rebuild();
    void shape(Pool& pool);
    void lay(const Pool& pool, double metres);  // cubic metres of water, to one height over the lowest cells
    void fit(Pool& pool) const;
    void findSource(Pool& pool) const;
    float depthAlong(const Pool& pool, float metres) const;  // from the shallow end's edge
    bool openAt(const Pool* pool, float x, float y, float least) const;
    bool lineOpen(const Pool* pool, float x0, float y0, float x1, float y1, float least) const;
    void nextLeg(Entity pawn, Swim& swim, const Pool* pool, int64_t step);
    bool planMove(Entity pawn, const Pool& pool, CellPos stand, bool in, Swim& swim) const;
    bool edgeTaken(Entity pawn, const Swim& swim) const;  // somebody else is on the move there
    bool playMove(Entity pawn, Swim& swim, int64_t step);  // one step of it; false once it is over
    float roomBeside(Entity pawn, float x0, float y0, float x1, float y1) const;  // metres to the nearest other swimmer's way

    Map& map_;
    Things& things_;
    const DefDatabase& defs_;
    PoolRules rules_;
    std::unique_ptr<PoolMoveBook> moves_;
    std::function<float(Entity)> girth_;
    Flood* flood_ = nullptr;
    std::vector<uint8_t> dug_;    // by Things DefId: building.dugPool
    std::vector<uint8_t> above_;  // building.swimPool
    std::vector<Pool> pools_;
    std::vector<uint32_t> at_;    // per ground cell: its pool plus one; empty until the first pool
    std::vector<CellPos> cells_;  // the dug cells the map has now
    std::vector<uint8_t> costs_;  // per ground cell: extra path cost, tenths of a metre
    uint64_t stamp_ = ~0ULL;
    uint64_t changes_ = 0;
};

}  // namespace colony
