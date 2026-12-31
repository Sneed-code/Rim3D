#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Map.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <array>
#include <vector>

namespace colony {

class DangerMaps;
class Map;
class StateHasher;
using FactionId = uint32_t;

// Hierarchical pathfinding. See docs/design/pathfinding.md.
//
// A path is found in passes: A* over the region graph (docs/design/regions.md) gives a route of
// regions; a short walk back from the goal over those regions and the regions next to them (the
// corridor) gives each one the cost left to the goal; then cell A* over the 8-connected grid,
// with no corner cutting, finds the path inside the corridor, using those costs as its guide.
// Requests whose start and goal are in different reachability groups are refused at once,
// without a search.
//
// The game asks for paths through a queue: `request` returns a ticket, `update` runs once per
// step and does at most a fixed budget of work (regions plus cells expanded, never time), so a
// burst of long searches spreads over a few steps and a pawn waits a step or two for its path.
// A search left half done at the end of a step goes on in the next one; if the map's regions
// change in between, it starts again.
//
// Every walkable cell costs the same, except a door cell: it costs `doorCost` extra metres (a
// pawn waits for the door to open, docs/design/rooms.md), so a path takes a gap in the wall that
// is a few metres longer in preference to a door; and a ground cell with a tree trunk costs `treeCost`
// extra (docs/design/structure-damage.md), so paths go round trees. Cells with a blocking building can't be walked.
// Stairs and ladders join two cells on different levels and cost their climb (Map::LevelLink,
// docs/design/levels.md), so a path can go up and down; a path's cells carry their level.
// A request may name a side whose danger it avoids (docs/design/danger-paths.md): every cell then costs that side's
// danger there (DangerMaps) times `dangerCost` extra metres, so a fighter goes round open ground under fire by a covered
// way when one is near. The region route doesn't see danger; the cell pass finds the covered way inside the corridor.
// A cell that is alight, or beside one, costs a lot (Map::fireLayer, docs/design/fire.md): people go round a fire if they can.
// Terrain and slope costs come later.

// A request in the queue. Copy it freely; a ticket for a freed request is simply unknown.
struct PathTicket {
    uint32_t slot = 0xFFFFFFFFu;
    uint32_t serial = 0;

    bool valid() const { return slot != 0xFFFFFFFFu; }
    friend bool operator==(const PathTicket&, const PathTicket&) = default;
};

enum class PathStatus : uint8_t {
    Unknown,  // not a ticket this pathfinder knows (never issued, taken or cancelled)
    Queued,   // waiting for, or in the middle of, its search
    Found,    // the path is ready for `takePath`
    Failed,   // no path: unreachable, refused at once or found so by the search
};

struct PathStats {
    uint64_t requests = 0;
    uint64_t refused = 0;           // different reachability groups (or off the map), no search
    uint64_t searches = 0;          // searches finished, found or not, queued or direct
    uint64_t failedSearches = 0;    // searches that found no path (a bug if regions say reachable)
    uint64_t restarts = 0;          // half-done searches started again after the regions changed
    uint64_t regionsExpanded = 0;
    uint64_t cellsExpanded = 0;
    uint64_t maxWorkInStep = 0;     // most work `update` did in one step
    uint32_t maxQueue = 0;          // most requests waiting at once
    uint64_t waitedSteps = 0;       // `update` calls all the finished requests waited, together
    uint32_t maxWaitSteps = 0;      // most `update` calls a request waited for its answer
};

// The queue as plain values, for saves (docs/design/saves.md). Counters are not part of it.
struct PathSavedRequest {
    uint32_t serial = 0;
    PathStatus status = PathStatus::Unknown;
    CellPos start;
    CellPos goal;
    uint64_t askedAt = 0;
    std::vector<CellPos> path;
    FactionId avoid = 0;  // the side whose danger the path goes round, 0 for none
};

struct PathSavedState {
    uint32_t nextSerial = 1;
    uint64_t updates = 0;
    std::vector<PathSavedRequest> requests;  // by ticket slot
    std::vector<uint32_t> freeSlots;         // in the order they are used again (the last first)
    std::vector<uint32_t> queue;             // in request order
    int64_t activeWork = 0;                  // work done on the front request's search so far
};

class COLONY_API Pathfinder {
public:
    // Work per step when the sim doesn't say otherwise: regions plus cells expanded. Measured at
    // 1 to 1.5 ms in the cloud (docs/design/pathfinding.md); sneed's PC should be faster.
    static constexpr int kDefaultBudget = 3000;
    // A long queue (a big battle, where hundreds of fighters change places) gets more work a step, up to kCrowdMost times
    // the budget: one more budget for every kCrowdQueue requests waiting (docs/design/big-battles.md).
    // Only while there are kCrowdFighters or more.
    static constexpr size_t kCrowdFighters = 40;
    static constexpr size_t kCrowdQueue = 16;
    static constexpr size_t kCrowdMost = 5;
    int crowdBudget(int budget) const { return budget * static_cast<int>(1 + (queue_.size() / kCrowdQueue < kCrowdMost - 1 ? queue_.size() / kCrowdQueue : kCrowdMost - 1)); }
    // RimWorld's 8 ticks a point of avoid grid over the 13 ticks of a cardinal step.
    static constexpr float kDefaultDangerCost = 8.0f / 13.0f;

    struct OpenNode {
        float f;
        float h;      // ties on f go to the node nearer the goal, which keeps open ground cheap
        uint32_t tie;  // then the lower of these: the cell, or a region's anchor cell (never its id)
        uint32_t node;
    };

    // Not const: region queries rebuild dirty blocks.
    explicit Pathfinder(Map& map);

    // Extra cost of walking through a door, in metres. Set once, before any request.
    void setDoorCost(float metres) { doorCost_ = metres; }
    float doorCost() const { return doorCost_; }
    // Extra cost of walking through a cell with a tree trunk (Map::groundTrunks), in metres: RimWorld's tree path cost
    // (42 ticks over the 13 of a step, about 3.2 m), so a path goes round a tree when that is not much further, and
    // through a forest when there is no way round. 0 (the default): trees cost nothing.
    // A step too tight between trunks for a walker to slip through (Map::tightSteps) costs kTightTreeSteps times as much
    // again (ours): a path squeezes there only when every way round is longer still.
    static constexpr float kTightTreeSteps = 3.0f;
    void setTreeCost(float metres) { treeCost_ = metres; }
    // Extra cost of each ground cell in tenths of a metre (roads: walkers keep to pavements and crossings,
    // docs/design/roads.md); the layer is empty while there is nothing to pay. Set once, before any request.
    void setGroundCosts(const std::vector<uint8_t>* tenths) { groundCosts_ = tenths; }
    // The same for ground that would hurt (live torn wires, Wires::dangerLayer).
    void setHazards(const std::vector<uint8_t>* tenths) { hazards_ = tenths; }
    // And one for swimming pools, so walkers go round the edge (docs/design/pools.md).
    void setPools(const std::vector<uint8_t>* tenths) { pools_ = tenths; }
    float treeCost() const { return treeCost_; }
    // Danger-aware paths: the shared danger maps (none: no request pays for danger) and the extra metres a cell costs for
    // each point of danger. Set once, before any request. RimWorld: 8 ticks a point over the 13 of a step.
    void setDanger(const DangerMaps* danger) { danger_ = danger; }
    void setDangerCost(float metresPerPoint) { dangerCost_ = metresPerPoint; }
    float dangerCost() const { return dangerCost_; }

    // Another way for a request no feet can follow (a dimensional door, Portals.h): the cells after the start, not smoothed.
    void setDoorway(std::function<bool(CellPos start, CellPos goal, std::vector<CellPos>& out)> hook) { doorway_ = std::move(hook); }

    // Queues a path search from `start` to `goal`. A request that can't succeed (different
    // reachability groups, off the map) is Failed at once; start == goal is Found
    // at once with an empty path. Every ticket must be taken or cancelled to free its slot.
    // `avoid`: a side whose danger the path goes round (0 for none).
    PathTicket request(CellPos start, CellPos goal, FactionId avoid = 0);
    PathStatus status(PathTicket ticket) const;
    // Moves a Found path into `out` (the cells after the start up to and including the goal) and
    // frees the ticket. Returns false, leaving `out` empty, for any other status; a Failed ticket
    // is freed too.
    bool takePath(PathTicket ticket, std::vector<CellPos>& out);
    // Drops a request in any state and frees its ticket.
    void cancel(PathTicket ticket);

    // Runs queued searches in request order until `budget` work is done or the queue is empty.
    // The sim calls this once per step.
    void update(int budget = kDefaultBudget);
    size_t queued() const { return queue_.size(); }

    // Finds a path now, with no budget. For tests and tools: it throws away the progress of a
    // half-done queued search, which then starts again on the next update.
    bool findPath(CellPos start, CellPos goal, std::vector<CellPos>& out, FactionId avoid = 0);
    // Plain cell A* over every level, without regions: the best path, for tests to compare.
    bool findPathFullGrid(CellPos start, CellPos goal, std::vector<CellPos>& out);

    const PathStats& stats() const { return stats_; }
    // Adds the queue and the progress of the search in hand to a state hash (not the stats).
    void hashState(StateHasher& h) const;
    PathSavedState saveState() const;
    // Puts a saved queue back; its half-done search waits for redoSearch. Returns false, with `error`, if the state doesn't add up.
    bool loadState(PathSavedState state, std::string& error);
    // After loadState, once everything a path pays for is loaded (rock, buildings, roads, fires): redoes the half-done search.
    void redoSearch();

private:
    enum class Phase : uint8_t { Idle, Route, Guide, Cells };
    enum class Outcome : uint8_t { Running, Found, Failed };

    struct Request {
        uint32_t serial = 0;
        PathStatus status = PathStatus::Unknown;
        CellPos start;
        CellPos goal;
        uint64_t askedAt = 0;  // update() count when requested
        std::vector<CellPos> path;
        FactionId avoid = 0;
    };

    Request* find(PathTicket ticket);
    const Request* find(PathTicket ticket) const;
    void freeSlot(uint32_t slot);
    void finish(uint32_t slot, bool found);
    bool searchNow(CellPos start, CellPos goal, std::vector<CellPos>& out, bool hierarchical, FactionId avoid);

    // One search at a time, kept in the members below so it can stop and go on next step.
    bool beginSearch(CellPos start, CellPos goal, FactionId avoid);  // false if it can't succeed
    void pushRegion(uint32_t node, uint32_t parent, float g, float x, float y, float h, uint32_t gen);
    uint32_t regionTie(uint32_t node) const;
    Outcome runRoute(int64_t& work, int64_t budget);
    void beginGuide();
    Outcome runGuide(int64_t& work, int64_t budget);
    void beginCells(bool corridorOnly);
    float cellHeuristic(int x, int y, uint32_t region) const;
    Outcome runCells(int64_t& work, int64_t budget);
    Outcome runSearch(int64_t& work, int64_t budget);
    void buildPath(std::vector<CellPos>& out) const;
    void sizeCellArrays(int levels);
    // A cell's place in the cell pass's arrays: level after level.
    int cellKey(CellPos c) const;

    Map& map_;
    std::function<bool(CellPos, CellPos, std::vector<CellPos>&)> doorway_;

    // Queue.
    std::vector<Request> requests_;  // indexed by ticket slot
    std::vector<uint32_t> freeSlots_;
    std::deque<uint32_t> queue_;     // slots in request order; the front one is being searched
    uint32_t nextSerial_ = 1;
    uint64_t updates_ = 0;

    // The search in progress; while phase_ isn't Idle it belongs to queue_.front().
    Phase phase_ = Phase::Idle;
    int64_t redoWork_ = 0;  // loadState to redoSearch: how far the half-done search was
    int64_t activeWork_ = 0;  // work done on it since it (re)started; the search is a function of this
    uint64_t regionsChangeCount_ = 0;
    CellPos start_;
    CellPos goal_;
    bool corridorOnly_ = true;
    float doorCost_ = 3.5f;
    const std::vector<uint8_t>* groundCosts_ = nullptr;
    const std::vector<uint8_t>* hazards_ = nullptr;
    const std::vector<uint8_t>* pools_ = nullptr;
    float treeCost_ = 0.0f;
    const DangerMaps* danger_ = nullptr;
    float dangerCost_ = kDefaultDangerCost;
    FactionId avoid_ = 0;                    // the search in hand's side, 0 for none
    const uint8_t* dangerBlocks_ = nullptr;  // its danger map while it pays for danger
    uint64_t dangerChangeCount_ = 0;
    uint64_t fireChangeCount_ = 0;    // Map::fireChanges when the search in hand began
    uint64_t solidsChangeCount_ = 0;  // SolidLayer::changes, the same
    // The regions, the danger, a fire or a building's shape changed since the search in hand began: the next update starts
    // it again. Saves and the hash already count it as not begun, since a loaded game can't redo it on the map of before.
    bool stale() const;

    // Region passes, indexed by region id, plus the goal node at goalNode_. The route pass fills
    // them with the cost from the start and the entry point, the guide pass then with the cost to
    // the goal and the exit point.
    std::vector<float> rG_;
    std::vector<uint32_t> rParent_;
    std::vector<float> rX_;  // metres
    std::vector<float> rY_;
    std::vector<uint32_t> rSeen_;
    std::vector<uint32_t> rClosed_;
    std::vector<uint32_t> corridor_;  // == routeGen_ for regions the cell pass may use
    uint32_t routeGen_ = 0;           // generation_ - 1: the route pass and the corridor
    uint32_t goalRegion_ = 0;
    uint32_t goalNode_ = 0;  // == the region id limit when the search began

    // Cell pass, indexed by cellKey.
    int cellsPerLevel_ = 0;
    std::array<int, Map::kAllLevels> levelSlot_{};  // where a level's cells lie in the arrays, -1 for one this search leaves out
    std::array<int, Map::kAllLevels> slotLevel_{};
    std::vector<float> g_;
    std::vector<int> parent_;
    std::vector<uint32_t> seen_;    // == generation_ when g_ and parent_ are valid
    std::vector<uint32_t> closed_;  // == generation_ when the cell is done

    std::vector<OpenNode> open_;
    uint32_t generation_ = 0;
    PathStats stats_;
};

}  // namespace colony
