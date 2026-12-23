#include "ColonySim/Pathfinder.h"
#include "ColonySim/Movement.h"

#include "ColonySim/Hash.h"
#include "ColonySim/Map.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Regions.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
constexpr float kPathDiagonalCost = 1.41421356f;
// Building shapes in the way (docs/design/solids.md), in metres of flat walking (ours): a cell no walker can stand in
// (furniture climbed over, as RimWorld's pawns walk over tables) and one with a shape beside its middle.
// A cell full of low furniture: vaulted on the way, so any way round up to this much longer is better (a route into a
// stove's cell and out of its side to the cook's spot can't be vaulted at all: colony scenario seed 7).
constexpr float kPathSolidFullCost = 12.0f;
// A cell nobody fits in with something too tall to vault (or full of furniture, for a walker that doesn't vault): walked
// through only when there is no way round within this many metres; the walker then waits at it, never walks through it.
constexpr float kPathSolidHighCost = 300.0f;

// A walker's body can walk straight from cell a's free spot to cell b's without touching a shape.
bool pathSolidStepClear(const Map& map, CellPos a, CellPos b) {
    float ax = 0.0f;
    float ay = 0.0f;
    float bx = 0.0f;
    float by = 0.0f;
    cellWalkPoint(map, a, ax, ay);
    cellWalkPoint(map, b, bx, by);
    const float body = kPawnRadius * kSolidBodyShare;
    for (int k = 0; k <= 8; ++k) {
        const float t = static_cast<float>(k) / 8.0f;
        if (map.solids().hits(ax + (bx - ax) * t, ay + (by - ay) * t, body, a.level)) {
            return false;
        }
    }
    return true;
}
constexpr float kPathSolidPartialCost = 0.4f;
constexpr uint32_t kPathNone = 0xFFFFFFFFu;

// Octile distance: the cost of the shortest 8-connected walk over open ground.
float pathOctile(float dx, float dy) {
    dx = std::fabs(dx);
    dy = std::fabs(dy);
    return dx + dy + (kPathDiagonalCost - 2.0f) * std::min(dx, dy);
}

float pathOctileCells(int ax, int ay, int bx, int by) {
    return pathOctile(static_cast<float>(ax - bx), static_cast<float>(ay - by));
}

// Min-heap order. Equal f goes to the smaller h, then the lower tie so searches are deterministic.
// Region ids aren't used to break ties: a loaded save builds its regions afresh, and their ids may
// differ from the saved game's, but their anchor cells don't.
struct PathHeapAfter {
    bool operator()(const Pathfinder::OpenNode& a, const Pathfinder::OpenNode& b) const {
        if (a.f != b.f) {
            return a.f > b.f;
        }
        if (a.h != b.h) {
            return a.h > b.h;
        }
        return a.tie > b.tie;
    }
};

}  // namespace

Pathfinder::Pathfinder(Map& map) : map_(map) {
    cellsPerLevel_ = map.width() * map.height();
    sizeCellArrays(1);
}

int Pathfinder::cellKey(CellPos c) const {
    return c.level * cellsPerLevel_ + map_.index(c);
}

// The cell pass's arrays hold every level a path may use; upper levels are added the first time a
// search starts with regions on them.
void Pathfinder::sizeCellArrays(int levels) {
    const size_t cells = static_cast<size_t>(cellsPerLevel_) * static_cast<size_t>(levels);
    if (g_.size() >= cells) {
        return;
    }
    g_.resize(cells, 0.0f);
    parent_.resize(cells, -1);
    seen_.resize(cells, 0);
    closed_.resize(cells, 0);
}

// ---------------------------------------------------------------------------------------------
// Queue

PathTicket Pathfinder::request(CellPos start, CellPos goal, bool vaults) {
    ++stats_.requests;
    uint32_t slot;
    if (freeSlots_.empty()) {
        slot = static_cast<uint32_t>(requests_.size());
        requests_.emplace_back();
    } else {
        slot = freeSlots_.back();
        freeSlots_.pop_back();
    }
    Request& r = requests_[slot];
    r.serial = nextSerial_++;
    if (nextSerial_ == 0) {
        nextSerial_ = 1;
    }
    r.start = start;
    r.goal = goal;
    r.vaults = vaults;
    r.askedAt = updates_;
    r.path.clear();
    if (start == goal) {
        r.status = PathStatus::Found;
    } else if (!map_.regions().canReach(start, goal)) {
        r.status = PathStatus::Failed;
        ++stats_.refused;
    } else {
        r.status = PathStatus::Queued;
        queue_.push_back(slot);
        stats_.maxQueue = std::max(stats_.maxQueue, static_cast<uint32_t>(queue_.size()));
    }
    return PathTicket{slot, r.serial};
}

Pathfinder::Request* Pathfinder::find(PathTicket ticket) {
    if (ticket.slot >= requests_.size()) {
        return nullptr;
    }
    Request& r = requests_[ticket.slot];
    return r.serial == ticket.serial && r.status != PathStatus::Unknown ? &r : nullptr;
}

const Pathfinder::Request* Pathfinder::find(PathTicket ticket) const {
    return const_cast<Pathfinder*>(this)->find(ticket);
}

PathStatus Pathfinder::status(PathTicket ticket) const {
    const Request* r = find(ticket);
    return r ? r->status : PathStatus::Unknown;
}

bool Pathfinder::takePath(PathTicket ticket, std::vector<CellPos>& out) {
    out.clear();
    Request* r = find(ticket);
    if (!r || r->status == PathStatus::Queued) {
        return false;
    }
    const bool found = r->status == PathStatus::Found;
    if (found) {
        out.swap(r->path);
    }
    freeSlot(ticket.slot);
    return found;
}

void Pathfinder::cancel(PathTicket ticket) {
    Request* r = find(ticket);
    if (!r) {
        return;
    }
    if (r->status == PathStatus::Queued) {
        if (queue_.front() == ticket.slot) {
            phase_ = Phase::Idle;  // it was being searched
            activeWork_ = 0;
        }
        queue_.erase(std::find(queue_.begin(), queue_.end(), ticket.slot));
    }
    freeSlot(ticket.slot);
}

void Pathfinder::freeSlot(uint32_t slot) {
    Request& r = requests_[slot];
    r.status = PathStatus::Unknown;
    r.path.clear();
    freeSlots_.push_back(slot);
}

void Pathfinder::finish(uint32_t slot, bool found) {
    Request& r = requests_[slot];
    r.status = found ? PathStatus::Found : PathStatus::Failed;
    if (found) {
        buildPath(r.path);
    }
    stats_.maxWaitSteps = std::max(stats_.maxWaitSteps, static_cast<uint32_t>(updates_ - r.askedAt));
}

void Pathfinder::update(int budget) {
    ++updates_;
    Regions& regions = map_.regions();
    regions.update();
    if (phase_ != Phase::Idle && regions.changeCount() != regionsChangeCount_) {
        phase_ = Phase::Idle;  // its region ids are stale; start it again below
        activeWork_ = 0;
        ++stats_.restarts;
    }
    int64_t work = 0;
    while (!queue_.empty() && work < budget) {
        const uint32_t slot = queue_.front();
        if (phase_ == Phase::Idle) {
            const Request& r = requests_[slot];
            vaults_ = r.vaults;
            if (!beginSearch(r.start, r.goal)) {
                // The map changed since the request and the goal can't be reached any more.
                queue_.pop_front();
                ++stats_.refused;
                finish(slot, false);
                continue;
            }
            activeWork_ = 0;
        }
        const int64_t before = work;
        const Outcome outcome = runSearch(work, budget);
        activeWork_ += work - before;
        if (outcome == Outcome::Running) {
            break;  // goes on next step
        }
        queue_.pop_front();
        phase_ = Phase::Idle;
        activeWork_ = 0;
        ++stats_.searches;
        stats_.failedSearches += outcome == Outcome::Failed ? 1 : 0;
        finish(slot, outcome == Outcome::Found);
    }
    stats_.maxWorkInStep = std::max(stats_.maxWorkInStep, static_cast<uint64_t>(work));
}

void Pathfinder::hashState(StateHasher& h) const {
    h.add(nextSerial_);
    h.add(updates_);
    h.add(static_cast<uint64_t>(requests_.size()));
    for (const Request& r : requests_) {
        h.add(r.serial);
        h.add(static_cast<int>(r.status));
        if (r.status == PathStatus::Unknown) {
            continue;
        }
        for (const CellPos& c : {r.start, r.goal}) {
            h.add(c.x);
            h.add(c.y);
            h.add(c.level);
        }
        h.add(r.askedAt);
        h.add(r.vaults ? 1 : 0);
        h.add(static_cast<uint64_t>(r.path.size()));
    }
    h.add(static_cast<uint64_t>(freeSlots_.size()));
    for (const uint32_t slot : freeSlots_) {
        h.add(slot);
    }
    h.add(static_cast<uint64_t>(queue_.size()));
    for (const uint32_t slot : queue_) {
        h.add(slot);
    }
    // A half-done search is fully decided by its request, the map and the work done so far.
    h.add(static_cast<int>(phase_));
    h.add(activeWork_);
}

PathSavedState Pathfinder::saveState() const {
    PathSavedState out;
    out.nextSerial = nextSerial_;
    out.updates = updates_;
    for (const Request& r : requests_) {
        out.requests.push_back(PathSavedRequest{r.serial, r.status, r.start, r.goal, r.askedAt, r.vaults, r.path});
    }
    out.freeSlots = freeSlots_;
    out.queue.assign(queue_.begin(), queue_.end());
    out.activeWork = phase_ == Phase::Idle ? 0 : activeWork_;
    return out;
}

bool Pathfinder::loadState(PathSavedState state, std::string& error) {
    // Every slot is either free (Unknown, in freeSlots once) or live; the Queued ones are exactly
    // the queue, each once.
    const size_t slots = state.requests.size();
    std::vector<uint8_t> listed(slots, 0);
    for (const uint32_t slot : state.freeSlots) {
        if (slot >= slots || listed[slot] != 0 || state.requests[slot].status != PathStatus::Unknown) {
            error = "the save's path queue is damaged";
            return false;
        }
        listed[slot] = 1;
    }
    for (const uint32_t slot : state.queue) {
        if (slot >= slots || listed[slot] != 0 || state.requests[slot].status != PathStatus::Queued) {
            error = "the save's path queue is damaged";
            return false;
        }
        listed[slot] = 1;
    }
    for (size_t slot = 0; slot < slots; ++slot) {
        const PathSavedRequest& r = state.requests[slot];
        const bool bad = static_cast<int>(r.status) > static_cast<int>(PathStatus::Failed) ||
                         (r.status == PathStatus::Unknown && listed[slot] == 0) ||
                         (r.status == PathStatus::Queued && listed[slot] == 0) ||
                         (r.status != PathStatus::Found && !r.path.empty());
        if (bad) {
            error = "the save's path queue is damaged";
            return false;
        }
    }
    if (state.activeWork < 0 || (state.activeWork > 0 && state.queue.empty()) || state.nextSerial == 0) {
        error = "the save's path queue is damaged";
        return false;
    }

    requests_.clear();
    for (PathSavedRequest& r : state.requests) {
        Request& to = requests_.emplace_back();
        to.serial = r.serial;
        to.status = r.status;
        to.start = r.start;
        to.goal = r.goal;
        to.askedAt = r.askedAt;
        to.vaults = r.vaults;
        to.path = std::move(r.path);
    }
    freeSlots_ = std::move(state.freeSlots);
    queue_.assign(state.queue.begin(), state.queue.end());
    nextSerial_ = state.nextSerial;
    updates_ = state.updates;
    phase_ = Phase::Idle;
    activeWork_ = 0;

    // Redo the half-done search: the same request, map and amount of work give the same state.
    if (state.activeWork > 0) {
        const Request& front = requests_[queue_.front()];
        if (!map_.inBounds(front.start) || !map_.inBounds(front.goal) || !beginSearch(front.start, front.goal)) {
            error = "the save has a path search the map can't have";
            return false;
        }
        int64_t work = 0;
        if (runSearch(work, state.activeWork) != Outcome::Running || work != state.activeWork) {
            error = "the save has a path search the map can't have";
            phase_ = Phase::Idle;
            return false;
        }
        activeWork_ = work;
    }
    stats_ = PathStats{};
    return true;
}

bool Pathfinder::findPath(CellPos start, CellPos goal, std::vector<CellPos>& out) {
    return searchNow(start, goal, out, true);
}

bool Pathfinder::findPathFullGrid(CellPos start, CellPos goal, std::vector<CellPos>& out) {
    return searchNow(start, goal, out, false);
}

bool Pathfinder::searchNow(CellPos start, CellPos goal, std::vector<CellPos>& out, bool hierarchical) {
    out.clear();
    if (phase_ != Phase::Idle) {
        phase_ = Phase::Idle;  // the queued search's state is about to be overwritten
        activeWork_ = 0;
        ++stats_.restarts;
    }
    if (start == goal) {
        return true;
    }
    vaults_ = true;
    if (!beginSearch(start, goal)) {
        ++stats_.refused;
        return false;
    }
    if (!hierarchical) {
        beginCells(false);
    }
    int64_t work = 0;
    const Outcome outcome = runSearch(work, std::numeric_limits<int64_t>::max());
    phase_ = Phase::Idle;
    ++stats_.searches;
    if (outcome != Outcome::Found) {
        ++stats_.failedSearches;
        return false;
    }
    buildPath(out);
    return true;
}

// ---------------------------------------------------------------------------------------------
// Search

bool Pathfinder::beginSearch(CellPos start, CellPos goal) {
    Regions& regions = map_.regions();
    if (!regions.canReach(start, goal)) {  // rebuilds dirty blocks first
        return false;
    }
    regionsChangeCount_ = regions.changeCount();
    start_ = start;
    goal_ = goal;
    int levels = 1;
    for (int level = 1; level < map_.levels(); ++level) {
        if (regions.regionIdsOnLevel(level) != nullptr) {
            levels = level + 1;
        }
    }
    sizeCellArrays(levels);

    // Two generations per search: the route and corridor use the first, the guide and the cell
    // pass the second.
    generation_ += 2;
    if (generation_ == 0) {
        std::fill(seen_.begin(), seen_.end(), 0u);
        std::fill(closed_.begin(), closed_.end(), 0u);
        std::fill(rSeen_.begin(), rSeen_.end(), 0u);
        std::fill(rClosed_.begin(), rClosed_.end(), 0u);
        std::fill(corridor_.begin(), corridor_.end(), 0u);
        generation_ = 2;
    }
    routeGen_ = generation_ - 1;
    goalNode_ = static_cast<uint32_t>(regions.idLimit());
    const size_t nodes = regions.idLimit() + 1;
    if (rG_.size() < nodes) {
        rG_.resize(nodes, 0.0f);
        rParent_.resize(nodes, kPathNone);
        rX_.resize(nodes, 0.0f);
        rY_.resize(nodes, 0.0f);
        rSeen_.resize(nodes, 0u);
        rClosed_.resize(nodes, 0u);
        corridor_.resize(nodes, 0u);
    }

    // Route pass from the start cell's middle.
    const RegionId from = regions.regionAtNow(start);
    goalRegion_ = regions.regionAtNow(goal);
    const float sx = static_cast<float>(start.x) + 0.5f;
    const float sy = static_cast<float>(start.y) + 0.5f;
    rG_[from] = 0.0f;
    rParent_[from] = kPathNone;
    rX_[from] = sx;
    rY_[from] = sy;
    rSeen_[from] = routeGen_;
    const float h = pathOctile(sx - (static_cast<float>(goal.x) + 0.5f), sy - (static_cast<float>(goal.y) + 0.5f));
    open_.clear();
    open_.push_back(OpenNode{h, h, regionTie(from), from});
    phase_ = Phase::Route;
    return true;
}

Pathfinder::Outcome Pathfinder::runSearch(int64_t& work, int64_t budget) {
    if (phase_ == Phase::Route) {
        const Outcome route = runRoute(work, budget);
        if (route != Outcome::Found) {
            return route;
        }
        beginGuide();
    }
    if (phase_ == Phase::Guide) {
        const Outcome guide = runGuide(work, budget);
        if (guide != Outcome::Found) {
            return guide;
        }
        beginCells(true);
    }
    return runCells(work, budget);
}

void Pathfinder::pushRegion(uint32_t node, uint32_t parent, float g, float x, float y, float h, uint32_t gen) {
    if (rSeen_[node] == gen && g >= rG_[node]) {
        return;
    }
    rSeen_[node] = gen;
    rG_[node] = g;
    rParent_[node] = parent;
    rX_[node] = x;
    rY_[node] = y;
    open_.push_back(OpenNode{g + h, h, regionTie(node), node});
    std::push_heap(open_.begin(), open_.end(), PathHeapAfter{});
}

uint32_t Pathfinder::regionTie(uint32_t node) const {
    if (node == goalNode_) {
        return 0xFFFFFFFFu;
    }
    const CellPos anchor = map_.regions().region(node).anchor;
    return static_cast<uint32_t>((anchor.level * map_.height() + anchor.y) * map_.width() + anchor.x);
}

// Route pass: A* over the region graph. A region is entered at the middle of the border it was
// reached through, and each hop costs the octile distance between entry points. The goal is a
// node of its own, reached from the goal region at the cost of the walk from its entry point.
Pathfinder::Outcome Pathfinder::runRoute(int64_t& work, int64_t budget) {
    const Regions& regions = map_.regions();
    const uint32_t gen = routeGen_;
    const float gx = static_cast<float>(goal_.x) + 0.5f;
    const float gy = static_cast<float>(goal_.y) + 0.5f;
    while (!open_.empty()) {
        if (work >= budget) {
            return Outcome::Running;
        }
        std::pop_heap(open_.begin(), open_.end(), PathHeapAfter{});
        const uint32_t node = open_.back().node;
        open_.pop_back();
        if (node == goalNode_) {
            return Outcome::Found;
        }
        if (rClosed_[node] == gen) {
            continue;  // stale duplicate
        }
        rClosed_[node] = gen;
        ++work;
        ++stats_.regionsExpanded;

        const float px = rX_[node];
        const float py = rY_[node];
        const float g = rG_[node];
        if (node == goalRegion_) {
            pushRegion(goalNode_, node, g + pathOctile(gx - px, gy - py), gx, gy, 0.0f, gen);
        }
        for (const RegionLink& link : regions.region(node).links) {
            if (rClosed_[link.other] != gen) {
                const float enter = (regions.region(link.other).kind == RegionKind::Door ? doorCost_ : 0.0f) + link.extra;
                pushRegion(link.other, node, g + pathOctile(link.x - px, link.y - py) + enter, link.x, link.y,
                           pathOctile(gx - link.x, gy - link.y), gen);
            }
        }
    }
    return Outcome::Failed;  // can't happen while reachability groups are right
}

// The corridor is the route's regions and every region linked to one of them; the extra ring
// lets the path cut across a neighbour where the route's border middles zig-zag. The guide pass
// then walks the corridor backwards from the goal (Dijkstra, same costs as the route pass), so
// every corridor region knows the point it leaves through towards the goal and the cost from
// there. The cell pass uses that as its heuristic and so follows the corridor instead of filling
// it.
void Pathfinder::beginGuide() {
    const Regions& regions = map_.regions();
    for (uint32_t r = rParent_[goalNode_]; r != kPathNone; r = rParent_[r]) {
        corridor_[r] = routeGen_;
        for (const RegionLink& link : regions.region(r).links) {
            corridor_[link.other] = routeGen_;
        }
    }
    open_.clear();
    pushRegion(goalRegion_, kPathNone, 0.0f, static_cast<float>(goal_.x) + 0.5f, static_cast<float>(goal_.y) + 0.5f,
               0.0f, generation_);
    phase_ = Phase::Guide;
}

Pathfinder::Outcome Pathfinder::runGuide(int64_t& work, int64_t budget) {
    const Regions& regions = map_.regions();
    const uint32_t gen = generation_;
    while (!open_.empty()) {
        if (work >= budget) {
            return Outcome::Running;
        }
        std::pop_heap(open_.begin(), open_.end(), PathHeapAfter{});
        const uint32_t node = open_.back().node;
        open_.pop_back();
        if (rClosed_[node] == gen) {
            continue;
        }
        rClosed_[node] = gen;
        ++work;
        ++stats_.regionsExpanded;
        const float px = rX_[node];
        const float py = rY_[node];
        const float g = rG_[node];
        for (const RegionLink& link : regions.region(node).links) {
            if (corridor_[link.other] == routeGen_ && rClosed_[link.other] != gen) {
                pushRegion(link.other, node, g + pathOctile(link.x - px, link.y - py) + link.extra, link.x, link.y, 0.0f, gen);
            }
        }
    }
    return Outcome::Found;
}

void Pathfinder::beginCells(bool corridorOnly) {
    corridorOnly_ = corridorOnly;
    const int start = cellKey(start_);
    g_[static_cast<size_t>(start)] = 0.0f;
    parent_[static_cast<size_t>(start)] = -1;
    seen_[static_cast<size_t>(start)] = generation_;
    const float h = cellHeuristic(start_.x, start_.y, map_.regions().regionAtNow(start_));
    open_.clear();
    open_.push_back(OpenNode{h, h, static_cast<uint32_t>(start), static_cast<uint32_t>(start)});
    phase_ = Phase::Cells;
}

float Pathfinder::cellHeuristic(int x, int y, RegionId region) const {
    if (!corridorOnly_) {
        return pathOctileCells(x, y, goal_.x, goal_.y);
    }
    // Walk to where the region is left towards the goal, then the guide's cost from there.
    return rG_[region] + pathOctile(rX_[region] - (static_cast<float>(x) + 0.5f), rY_[region] - (static_cast<float>(y) + 0.5f));
}

// Cell pass: A* over the 8-connected grid of each level, with no corner cutting, and between levels
// over stairs and ladders (Map::levelLinks). With the corridor, only cells in corridor regions are
// used and the heuristic is the guide's.
Pathfinder::Outcome Pathfinder::runCells(int64_t& work, int64_t budget) {
    const uint32_t gen = generation_;
    const int w = map_.width();
    const int h = map_.height();
    const int perLevel = cellsPerLevel_;
    const int goal = cellKey(goal_);
    const Regions& regions = map_.regions();
    // Per level, kNoRegion where a cell can't be walked; null for a level with nothing built on it.
    const RegionId* regionOfLevel[Map::kLevels];
    for (int level = 0; level < Map::kLevels; ++level) {
        regionOfLevel[level] = regions.regionIdsOnLevel(level);
    }
    if (regionOfLevel[goal_.level] == nullptr) {
        return Outcome::Failed;  // an upper level with nothing built on it
    }
    const auto at = [](auto& v, int i) -> auto& { return v[static_cast<size_t>(i)]; };

    // The same order as Map::kStepDx and kStepDy, which the tight-step bits follow.
    static constexpr int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static constexpr int kDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};

    const auto relax = [&](int c, int n, RegionId region, float step, int nx, int ny) {
        const float ng = at(g_, c) + step;
        if (at(seen_, n) != gen || ng < at(g_, n)) {
            at(seen_, n) = gen;
            at(g_, n) = ng;
            at(parent_, n) = c;
            const float nh = cellHeuristic(nx, ny, region);
            open_.push_back(OpenNode{ng + nh, nh, static_cast<uint32_t>(n), static_cast<uint32_t>(n)});
            std::push_heap(open_.begin(), open_.end(), PathHeapAfter{});
        }
    };

    while (!open_.empty()) {
        if (work >= budget) {
            return Outcome::Running;
        }
        std::pop_heap(open_.begin(), open_.end(), PathHeapAfter{});
        const int c = static_cast<int>(open_.back().node);
        open_.pop_back();
        if (at(closed_, c) == gen) {
            continue;  // stale duplicate
        }
        at(closed_, c) = gen;
        ++work;
        ++stats_.cellsExpanded;
        if (c == goal) {
            return Outcome::Found;
        }

        const int level = c / perLevel;
        const int cx = (c % perLevel) % w;
        const int cy = (c % perLevel) / w;
        const RegionId* regionOf = regionOfLevel[level];
        const Passage* passage = level == 0 ? map_.groundPassage() : nullptr;  // null: ask the regions
        const uint8_t* trunks = level == 0 && treeCost_ > 0.0f ? map_.groundTrunks() : nullptr;  // null: no trees to pay for
        const uint8_t* tight = trunks != nullptr ? map_.groundTightSteps() : nullptr;
        const uint8_t tightHere = tight != nullptr ? tight[cy * w + cx] : uint8_t{0};
        const uint8_t* extra = level == 0 && groundCosts_ != nullptr && !groundCosts_->empty() ? groundCosts_->data() : nullptr;
        // Building shapes (docs/design/solids.md): a cell nobody can stand in is climbed through only when there is no
        // reasonable way round; one with a shape beside its middle costs a little.
        const SolidLayer& solids = map_.solids();
        const bool solidLevel = solids.any(level);
        const uint8_t* solidGround = level == 0 && solidLevel ? solids.groundStates() : nullptr;
        const int base = level * perLevel;
        for (int d = 0; d < 8; ++d) {
            const int nx = cx + kDx[d];
            const int ny = cy + kDy[d];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h) {
                continue;
            }
            const int i = ny * w + nx;
            const RegionId region = regionOf[i];
            if (region == kNoRegion || (corridorOnly_ && corridor_[region] != routeGen_)) {
                continue;
            }
            const bool diagonal = d >= 4;
            if (diagonal && (regionOf[cy * w + nx] == kNoRegion || regionOf[ny * w + cx] == kNoRegion)) {
                continue;  // no corner cutting
            }
            const int n = base + i;
            if (at(closed_, n) == gen) {
                continue;
            }
            const bool door = passage != nullptr ? passage[i] == Passage::Door : regions.region(region).kind == RegionKind::Door;
            // A trunk in the cell costs; so does squeezing diagonally between two trunks on either side, and far more a
            // step too tight between trunks to slip through (Map::tightSteps; its bits follow kDx and kDy).
            float tree = 0.0f;
            if (trunks != nullptr) {
                tree = (trunks[i] != 0 ? treeCost_ : 0.0f) +
                       (diagonal && trunks[cy * w + nx] != 0 && trunks[ny * w + cx] != 0 ? treeCost_ : 0.0f) +
                       ((tightHere >> d) & 1u ? treeCost_ * kTightTreeSteps : 0.0f);
            }
            float solid = 0.0f;
            if (solidLevel) {
                const SolidCell state = solidGround != nullptr ? static_cast<SolidCell>(solidGround[i]) : solids.cellState(CellPos{nx, ny, level});
                const SolidCell from = solidGround != nullptr && level == 0 ? static_cast<SolidCell>(solidGround[cy * w + cx]) : solids.cellState(CellPos{cx, cy, level});
                // Between two cells a walker can stand in, beside furniture: the walk from one's free spot to the other's must be
                // clear of every shape, or it is no way at all (a body pressed against a lamp's shade with its next waypoint
                // behind it stood there for good: walk-into test, Skullspike).
                // A diagonal step passes the corner of the two cells beside it, so a shape in either of those counts too (a lamp's
                // leg reaching into the corner of the walkers' line: walk-into test, Lightball).
                const auto sideState = [&](int sx, int sy) {
                    return solidGround != nullptr && level == 0 ? static_cast<SolidCell>(solidGround[sy * w + sx]) : solids.cellState(CellPos{sx, sy, level});
                };
                const bool besideShape = diagonal && (sideState(nx, cy) != SolidCell::Clear || sideState(cx, ny) != SolidCell::Clear);
                if ((state == SolidCell::Partial || from == SolidCell::Partial || besideShape) && state != SolidCell::Full && state != SolidCell::High &&
                    from != SolidCell::Full && from != SolidCell::High && !pathSolidStepClear(map_, CellPos{cx, cy, level}, CellPos{nx, ny, level})) {
                    solid += kPathSolidHighCost;
                }
                // Vaulting goes straight over: into furniture only where the far side (within 4 cells on) is open ground,
                // and never turning inside it (a path into a table's cell and on to the bed beside it can't be vaulted,
                // and the walker stood at it for good: colony scenario seed 3).
                if (vaults_ && state == SolidCell::Full && n != goal) {
                    bool farSide = false;
                    for (int k = 1; k <= 4; ++k) {
                        const int mx = nx + kDx[d] * k;
                        const int my = ny + kDy[d] * k;
                        if (mx < 0 || my < 0 || mx >= w || my >= h || regionOf[my * w + mx] == kNoRegion) {
                            break;
                        }
                        const SolidCell beyond = sideState(mx, my);
                        if (beyond == SolidCell::High) {
                            break;
                        }
                        if (beyond != SolidCell::Full) {
                            farSide = true;
                            break;
                        }
                    }
                    if (!farSide) {
                        solid += kPathSolidHighCost;
                    }
                }
                if (vaults_ && from == SolidCell::Full && c != cellKey(start_)) {
                    const int pc = at(parent_, c);
                    if (pc >= 0 && pc / perLevel == level) {
                        const int px = (pc % perLevel) % w;
                        const int py = (pc % perLevel) / w;
                        if (cx - px != kDx[d] || cy - py != kDy[d]) {
                            solid += kPathSolidHighCost;
                        }
                    }
                }
                solid += state == SolidCell::High || (state == SolidCell::Full && !vaults_) ? (n == goal ? kPathSolidFullCost : kPathSolidHighCost)
                        : state == SolidCell::Full                                     ? kPathSolidFullCost
                        : state == SolidCell::Partial                                  ? kPathSolidPartialCost
                                                                                       : 0.0f;
            }
            const float road = extra != nullptr && extra[i] != 0 ? 0.1f * static_cast<float>(extra[i]) : 0.0f;
            relax(c, n, region, (diagonal ? kPathDiagonalCost : 1.0f) + (door ? doorCost_ : 0.0f) + tree + solid + road, nx, ny);
        }

        // Up or down stairs and ladders that start or end here.
        if (!regions.region(regionOf[cy * w + cx]).climbs) {
            continue;
        }
        const CellPos here{cx, cy, level};
        if (!map_.linkAt(here)) {
            continue;
        }
        for (const LevelLink& link : map_.levelLinks()) {
            const CellPos other = link.low == here ? link.high : link.high == here ? link.low : CellPos{-1, -1, -1};
            if (other.level < 0 || !map_.inBounds(other) || regionOfLevel[other.level] == nullptr) {
                continue;
            }
            const RegionId region = regionOfLevel[other.level][map_.index(other)];
            if (region == kNoRegion || (corridorOnly_ && corridor_[region] != routeGen_)) {
                continue;
            }
            const int n = cellKey(other);
            if (at(closed_, n) != gen) {
                relax(c, n, region, link.cost(), other.x, other.y);
            }
        }
    }
    return Outcome::Failed;  // can't happen: the corridor joins start and goal
}

void Pathfinder::buildPath(std::vector<CellPos>& out) const {
    out.clear();
    const int start = cellKey(start_);
    for (int i = cellKey(goal_); i != start; i = parent_[static_cast<size_t>(i)]) {
        out.push_back(map_.cellAt(i % cellsPerLevel_, i / cellsPerLevel_));
    }
    std::reverse(out.begin(), out.end());
}

}  // namespace colony
