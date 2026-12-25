#include "MovementSystem.h"

#include "ColonySim/Parkour.h"
#include "ColonySim/Clock.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Random.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Traits.h"
#include "ColonySim/Water.h"
#include "ColonySim/Weather.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace colony {

namespace {
// Whose solid shape stands in a cell: the building on it, else the first whose plates reach into it (one fallen over it).
Entity moveSolidOwner(const Map& map, CellPos c) {
    const std::vector<int>& plates = map.solids().platesInCell(c);
    if (plates.empty()) {
        return kNoEntity;
    }
    const Entity on = map.buildingAt(c);
    for (const int index : plates) {
        if (map.solids().plate(index).building == on) {
            return on;
        }
    }
    // A city's shapes are all one owner's: going to a stall must not open every wall of the town.
    const Entity owner = map.solids().plate(plates.front()).building;
    return owner == kCitySolids ? kNoEntity : owner;
}
}  // namespace

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.

constexpr float kMoveBucketSize = 4.0f;           // metres; also how far a pawn looks for neighbours
constexpr int kMoveMaxNeighbours = 8;             // the nearest this many are steered around
constexpr float kMoveAccelFraction = 0.2f;        // of the pawn's speed, per step
constexpr float kMoveReachWaypoint = 0.2f;        // metres from a waypoint that counts as there (a cell
                                                  // centre is 0.5 m from the walls, a pawn needs 0.3)
constexpr float kMoveLookAhead = 1.5f;            // metres ahead on its line a pawn aims for
constexpr float kMoveCornerSpeed = 0.35f;         // share of its speed kept through a right-angle turn
constexpr int kMoveGiveUpAfter = 300;             // steps held up before the pawn drops its path
constexpr float kMoveReachRiding = 0.8f;          // the same on a mount
constexpr float kMoveReachGoal = 0.25f;           // the same for the last one
constexpr int kMoveArrivedBlockedSteps = 10;      // held up this long inside the goal cell: arrived
constexpr float kMoveHorizon = 30.0f;             // steps ahead a meeting is looked for
constexpr float kMoveMargin = 0.1f;               // metres of room kept between pawns
constexpr float kMoveCollisionWeight = 3.0f;
constexpr float kMoveSpace = 0.35f;               // metres beyond touching that pawns like to keep
constexpr float kMoveSpaceWeight = 2.0f;
constexpr float kMoveRoomyReach = 0.8f;           // metres round a pawn that must be clear of walls to skip the wall tests
constexpr float kMoveWallPenalty = 100.0f;
constexpr float kMoveTurnPenalty = 0.02f;         // per 22.5 degrees turned, to settle on one side
constexpr float kMoveLeftExtra = 0.03f;           // and a little more for turning left
constexpr float kMoveSeparationSpeed = 0.5f;      // of the pawn's speed, pushing out of a pile
constexpr float kMoveHeldBackShare = 0.3f;        // under this share of the wanted speed counts as held back
constexpr int kMoveGhostAfter = 45;               // steps held back before walking through the others
constexpr int kMoveGhostSteps = 30;               // and for how many steps, at least
// At a crawl (up a stream's bank) as many as it takes to get this far, up to the most: 30 steps were 3 cm there, and somebody
// stood behind a resting horse for hours on the way to dinner (soak, 256 seed 21 day 7).
constexpr float kMoveGhostMetres = 1.0f;
constexpr int kMoveGhostMost = 600;
constexpr int kMoveStuckAfter = 300;              // steps (10 s at 1x) wanting to walk without getting a metre: stuck
constexpr int kMovePinchedAfter = 60;             // the same with no step left to take between a tree's trunk and a wall: 2 s
constexpr int kMovePhaseSteps = 90;               // then this many (3 s) walking straight through walls and pawns
constexpr float kMoveStuckMetres = 1.0f;
constexpr int kMoveWallCheckAfter = 10;           // steps held back before looking for a wall across the way
constexpr float kMoveWallCheckRadius = 0.05f;     // metres: only a cell that can't be walked on counts, not a corner
constexpr int kMoveCandidates = 17 + 9 + 2 + 1;   // turns at full speed, turns at half, two axis parts, standing still
constexpr int kMoveShoreRadius = 24;             // metres a swimmer looks for the nearest shore (ours)
// Flow is in metres per real second at 1x; a pawn moves in metres per step, 30 steps to that second.
constexpr float kMoveFlowPerStep = 1.0f / static_cast<float>(kStepsPerRealSecondAt1x);
constexpr float kMoveCurrentFloor = 0.25f;        // against the current a wader keeps at least this share of its pace (ours)
constexpr float kMoveCurrentLeast = 0.06f;        // nor does the current alone take it below this share of its pace on dry level ground (ours)
constexpr float kMoveDoorHalfCell = 0.5f;         // a door's leaf stands this far inside its cells
constexpr float kMoveDoorBodyMax = 6.0f;          // no body reaches further round its middle
constexpr float kMoveDoorSlowReach = 1.5f;       // a slow motor's door is asked from this much further away at most
constexpr float kMoveDoorCraftAheadS = 1.5f;      // seconds of driving a vehicle opens a motor door ahead
constexpr uint16_t kMoveDoorLookAgain = 15;       // steps until a door with something in it looks again
constexpr float kMoveDoorLookAhead = 8.0f;        // steps ahead the pawn the player walks asks a door to open
constexpr float kMoveTrunkHorizon = 10.0f;        // steps ahead a meeting with a tree trunk is looked for
constexpr float kMoveTrunkWeight = 0.6f;
constexpr int kMoveTrunkCells = 2;                // cells each way round a pawn whose tree trunks it steers round
constexpr int kMoveMaxTrunks = (2 * kMoveTrunkCells + 1) * (2 * kMoveTrunkCells + 1);
// A crawler's turn (sneed 2026-11-30: "crawl turn is like 4 seconds to do 180"): its body turns at most 1.5 degrees a
// step (180 in 120 steps, 4 real seconds at 1x), cos and sin written out as kMoveDirs are. It drags itself on at full
// speed only within kMoveCrawlAligned (cos 20 degrees) of the way it wants, less the further off, down to
// kMoveCrawlTurnFloor from 90 degrees on: a slow arc along its own facing, never a slide sideways (ours).
constexpr float kMoveCrawlTurnCos = 0.9996573f;
constexpr float kMoveCrawlTurnSin = 0.0261769f;
constexpr float kMoveCrawlAligned = 0.9396926f;
constexpr float kMoveCrawlTurnFloor = 0.3f;

// Unit vectors every 22.5 degrees (cos, sin), counter-clockwise on a map with y up. Written out
// so no platform's cos() and sin() can make two machines disagree.
constexpr float kMoveDirs[16][2] = {
    {1.0f, 0.0f},         {0.9238795f, 0.3826834f},   {0.7071068f, 0.7071068f},   {0.3826834f, 0.9238795f},
    {0.0f, 1.0f},         {-0.3826834f, 0.9238795f},  {-0.7071068f, 0.7071068f},  {-0.9238795f, 0.3826834f},
    {-1.0f, 0.0f},        {-0.9238795f, -0.3826834f}, {-0.7071068f, -0.7071068f}, {-0.3826834f, -0.9238795f},
    {0.0f, -1.0f},        {0.3826834f, -0.9238795f},  {0.7071068f, -0.7071068f},  {0.9238795f, -0.3826834f}};

// How far candidate `c` of the steering turns the wanted velocity, in 22.5 degree steps: candidates 0 to 16 are
// full speed from a half circle right to a half circle left, 17 to 25 half speed from a quarter circle right
// to a quarter circle left, 26 and 27 the two axis parts and 28 standing still.
int moveCandidateTurn(int c) {
    if (c < 17) {
        return c - 8;
    }
    return c < 26 ? c - 17 - 4 : 0;
}

// The candidates in the order they are tried, with the least their cost can be (their turn penalty).
struct MoveCandidateSlot {
    int number = 0;
    float leastCost = 0.0f;
};

const std::array<MoveCandidateSlot, kMoveCandidates>& moveCandidateOrder() {
    static const std::array<MoveCandidateSlot, kMoveCandidates> order = [] {
        std::array<MoveCandidateSlot, kMoveCandidates> slots;
        for (int c = 0; c < kMoveCandidates; ++c) {
            const int turn = moveCandidateTurn(c);
            const int steps = turn < 0 ? -turn : turn;
            slots[static_cast<size_t>(c)] = MoveCandidateSlot{c, kMoveTurnPenalty * static_cast<float>(steps) + (turn > 0 ? kMoveLeftExtra : 0.0f)};
        }
        std::stable_sort(slots.begin(), slots.end(),
                         [](const MoveCandidateSlot& x, const MoveCandidateSlot& y) { return x.leastCost < y.leastCost; });
        return slots;
    }();
    return order;
}

// A tree trunk near a walker, relative to it (docs/design/structure-damage.md "Trees in the way").
struct MoveTrunk {
    float px = 0.0f;
    float py = 0.0f;
    float radius = 0.0f;
};

struct MoveNeighbour {
    float dist2 = 0.0f;
    Entity entity = kNoEntity;
    float px = 0.0f;  // where it is, relative to this pawn
    float py = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
};

bool moveCloser(const MoveNeighbour& a, const MoveNeighbour& b) {
    return a.dist2 < b.dist2 || (a.dist2 == b.dist2 && a.entity < b.entity);
}

// Steps until two pawns of combined radius `reach` meet, one at `p` from the other and moving at
// `v` relative to it; a large number if they don't. Already touching and closing counts as now.
float moveTimeToMeet(float px, float py, float vx, float vy, float reach) {
    const float dist2 = px * px + py * py;
    const float closing = px * vx + py * vy;
    if (closing <= 0.0f) {
        return 1.0e9f;  // moving apart or alongside
    }
    if (dist2 <= reach * reach) {
        return 0.0f;
    }
    const float a = vx * vx + vy * vy;
    const float disc = closing * closing - a * (dist2 - reach * reach);
    if (disc <= 0.0f) {
        return 1.0e9f;  // passes by
    }
    return (closing - std::sqrt(disc)) / a;
}

// Turns a crawler's facing (fx, fy) one step toward the way it wants to go (ux, uy, both unit vectors) and returns the
// share of its speed it drags itself at along its facing.
float moveCrawlTurn(float& fx, float& fy, float ux, float uy) {
    const float dot = fx * ux + fy * uy;
    if (dot >= kMoveCrawlTurnCos) {
        fx = ux;
        fy = uy;
    } else {
        const float side = fx * uy - fy * ux >= 0.0f ? 1.0f : -1.0f;  // left (counter-clockwise) or right
        const float nx = fx * kMoveCrawlTurnCos - fy * kMoveCrawlTurnSin * side;
        const float ny = fy * kMoveCrawlTurnCos + fx * kMoveCrawlTurnSin * side;
        const float len = std::sqrt(nx * nx + ny * ny);
        fx = len > 1.0e-6f ? nx / len : ux;
        fy = len > 1.0e-6f ? ny / len : uy;
    }
    const float now = fx * ux + fy * uy;
    if (now >= kMoveCrawlAligned) {
        return 1.0f;
    }
    return kMoveCrawlTurnFloor + (1.0f - kMoveCrawlTurnFloor) * std::max(0.0f, now) / kMoveCrawlAligned;
}

}  // namespace

void MovementSystem::step(entt::registry& reg, Map& map) {
    doorRequests_.clear();
    movePawns(reg, map);
    updateDoors(reg, map);
}

// The rows of doors that are one door (Doors.h): doors of one def whose cells follow each other along x or along y,
// whichever run is longer at each of them. Found again whenever a building came or went.
std::vector<Entity> MovementSystem::doorRow(const entt::registry& reg, const Map& map, Entity door) const {
    const auto next = [&](Entity from, int dx, int dy) {
        const Footprint* f = reg.try_get<Footprint>(from);
        if (f == nullptr) {
            return kNoEntity;
        }
        const CellRect r = f->rect();
        const CellPos c{dx > 0 ? r.minX + r.sizeX : r.minX + std::min(dx, 0), dy > 0 ? r.minY + r.sizeY : r.minY + std::min(dy, 0), r.level};
        const Entity to = map.inBounds(c) ? map.buildingAt(c) : kNoEntity;
        if (to == kNoEntity || to == from || !reg.valid(to) || !reg.all_of<Door, Thing, Footprint>(to) || reg.all_of<ConstructionSite>(to) ||
             reg.get<Thing>(to).def != reg.get<Thing>(from).def) {
            return kNoEntity;
        }
        // Squarely beside it, not a step to the side.
        const CellRect o = reg.get<Footprint>(to).rect();
        const bool square = dx != 0 ? o.minY == r.minY && o.sizeY == r.sizeY : o.minX == r.minX && o.sizeX == r.sizeX;
        return square ? to : kNoEntity;
    };
    const auto run = [&](Entity at, bool alongX) {
        std::vector<Entity> out;
        for (Entity e = at; e != kNoEntity; e = next(e, alongX ? -1 : 0, alongX ? 0 : -1)) {
            out.push_back(e);
        }
        std::reverse(out.begin(), out.end());
        for (Entity e = next(at, alongX ? 1 : 0, alongX ? 0 : 1); e != kNoEntity; e = next(e, alongX ? 1 : 0, alongX ? 0 : 1)) {
            out.push_back(e);
        }
        return out;
    };
    if (!reg.valid(door) || !reg.all_of<Door, Thing, Footprint>(door)) {
        return {door};
    }
    std::vector<Entity> x = run(door, true);
    const std::vector<Entity> y = run(door, false);
    if (x.size() < y.size()) {
        x = y;
    }
    return x;
}

void MovementSystem::findDoorRows(const entt::registry& reg, const Map& map) {
    const size_t doors = reg.view<const Door>().size();
    if (doorRowsFound_ && doorRowsAt_ == map.buildingChanges() && doorCount_ == doors) {
        return;
    }
    doorRowsFound_ = true;
    doorRowsAt_ = map.buildingChanges();
    doorCount_ = doors;
    doorRows_.clear();
    doorRowAt_.clear();
    std::vector<Entity> all;
    all.reserve(doors);
    for (const auto [e, door, f] : reg.view<const Door, const Footprint>().each()) {
        // Standing in the map as a finished door, not a plan or one taken up.
        const CellRect r = f.rect();
        const CellPos c{r.minX, r.minY, r.level};
        if (map.inBounds(c) && map.buildingAt(c) == e && !reg.all_of<ConstructionSite>(e)) {
            all.push_back(e);
        }
    }
    std::sort(all.begin(), all.end());
    std::vector<Entity> taken;  // sorted: doors already in a row
    for (const Entity e : all) {
        if (std::binary_search(taken.begin(), taken.end(), e)) {
            continue;
        }
        std::vector<Entity> row = doorRow(reg, map, e);
        // Where rows cross (a corner of doors) the first one found keeps the door.
        row.erase(std::remove_if(row.begin(), row.end(), [&](Entity d) { return std::binary_search(taken.begin(), taken.end(), d); }), row.end());
        const uint32_t index = static_cast<uint32_t>(doorRows_.size());
        for (const Entity d : row) {
            taken.insert(std::lower_bound(taken.begin(), taken.end(), d), d);
            doorRowAt_.emplace_back(d, index);
        }
        doorRows_.push_back(std::move(row));
    }
    std::sort(doorRowAt_.begin(), doorRowAt_.end());
}

void MovementSystem::doorRowOf(Entity door, Entity& first, int& count) const {
    first = door;
    count = 1;
    const auto at = std::lower_bound(doorRowAt_.begin(), doorRowAt_.end(), std::pair<Entity, uint32_t>{door, 0});
    if (at != doorRowAt_.end() && at->first == door) {
        const std::vector<Entity>& row = doorRows_[at->second];
        first = row.front();
        count = static_cast<int>(row.size());
    }
}

void MovementSystem::orderDoor(entt::registry& reg, const Map& map, Entity door, DoorOrder order) {
    for (const Entity e : doorRow(reg, map, door)) {
        if (Door* d = reg.try_get<Door>(e)) {
            d->order = order;
        }
    }
}

// Nobody and nothing in the doorway: no body reaching into it (a rider's animal, a machine, a vehicle; the leaf comes down
// in the middle of the cells, so a person beside it is clear), no one lying in it, no item.
bool MovementSystem::doorClear(const entt::registry& reg, const std::vector<Entity>& row) const {
    CellRect all = reg.get<Footprint>(row.front()).rect();
    for (const Entity e : row) {
        const CellRect r = reg.get<Footprint>(e).rect();
        const int maxX = std::max(all.minX + all.sizeX, r.minX + r.sizeX);
        const int maxY = std::max(all.minY + all.sizeY, r.minY + r.sizeY);
        all.minX = std::min(all.minX, r.minX);
        all.minY = std::min(all.minY, r.minY);
        all.sizeX = maxX - all.minX;
        all.sizeY = maxY - all.minY;
    }
    if (doorLitter_) {
        for (int y = all.minY; y < all.minY + all.sizeY; ++y) {
            for (int x = all.minX; x < all.minX + all.sizeX; ++x) {
                if (doorLitter_(CellPos{x, y, all.level})) {
                    return false;
                }
            }
        }
    }
    const float x0 = static_cast<float>(all.minX);
    const float y0 = static_cast<float>(all.minY);
    const float x1 = static_cast<float>(all.minX + all.sizeX);
    const float y1 = static_cast<float>(all.minY + all.sizeY);
    const auto reaches = [&](float x, float y, float radius) {
        const float dx = std::max({x0 - x, 0.0f, x - x1});
        const float dy = std::max({y0 - y, 0.0f, y - y1});
        const float r = std::max(0.0f, radius - kMoveDoorHalfCell);
        return dx * dx + dy * dy <= r * r;
    };
    for (const DoorCraft& c : craftNow_) {
        if (all.level == 0 && reaches(c.x, c.y, c.radius)) {
            return false;
        }
    }
    for (const auto [entity, pos, thing] : reg.view<const Position, const Thing>().each()) {
        if (thing.category != ThingCategory::Pawn || pos.level != all.level || pos.x < x0 - kMoveDoorBodyMax || pos.x > x1 + kMoveDoorBodyMax ||
            pos.y < y0 - kMoveDoorBodyMax || pos.y > y1 + kMoveDoorBodyMax) {
            continue;
        }
        if (reaches(pos.x, pos.y, doorBody_ ? doorBody_(entity) : kPawnRadius)) {
            return false;
        }
    }
    return true;
}

// Each door (a row of them is one door) opens while someone needs it, starts to shut a while after the last one did and
// swings, rolls or slides shut; needed again, or with someone still under it, it opens again from where it is.
void MovementSystem::updateDoors(entt::registry& reg, Map& map) {
    findDoorRows(reg, map);
    if (doorRows_.empty()) {
        return;
    }
    craftNow_.clear();
    if (doorCraft_) {
        doorCraft_(craftNow_);
        for (const DoorCraft& c : craftNow_) {
            const float v = std::sqrt(c.vx * c.vx + c.vy * c.vy);
            if (v < 0.05f) {
                continue;
            }
            // Its nose at any door, further ahead at one that opens by itself (as far as it goes while that opens).
            const float dx = c.vx / v;
            const float dy = c.vy / v;
            requestDoorsAlong(c.x, c.y, dx, dy, c.radius + 1.0f, 0, kNoEntity, map);
            if (c.friendly) {
                const float far = c.radius + std::max(doors_.autoOpenReach, v * kMoveDoorCraftAheadS);
                for (float at = 0.0f; at <= far; at += 0.5f) {
                    const CellPos cell{static_cast<int>(std::floor(c.x + dx * at)), static_cast<int>(std::floor(c.y + dy * at)), 0};
                    if (map.inBounds(cell) && map.passage(cell) == Passage::Door && doorDrive_ && doorDrive_(map.buildingAt(cell)).motor) {
                        requestDoor(map.buildingAt(cell));
                    }
                }
            }
        }
    }
    std::sort(doorRequests_.begin(), doorRequests_.end());
    const int full = doors_.openSteps * Door::kUnits;
    for (const std::vector<Entity>& row : doorRows_) {
        // A row that was just joined together takes the most open of its doors, and an order any of them has.
        Door door;
        bool wanted = false;
        for (const Entity e : row) {
            const Door& d = reg.get<Door>(e);
            door.progress = std::max(door.progress, d.open ? static_cast<uint16_t>(full) : d.progress);
            door.hold = std::max(door.hold, d.hold);
            door.open = door.open || d.open;
            door.order = door.order == DoorOrder::Auto ? d.order : door.order;
            wanted = wanted || std::binary_search(doorRequests_.begin(), doorRequests_.end(), e);
        }
        if (door.order == DoorOrder::StayShut) {
            wanted = false;  // who stands in it holds it open below
        } else if (door.order == DoorOrder::StayOpen) {
            wanted = true;
        }
        const bool moving = wanted || door.open || door.progress > 0;
        if (moving) {
            const DoorDrive drive = doorDrive_ ? doorDrive_(row.front()) : DoorDrive{};
            const uint16_t hold = static_cast<uint16_t>(std::clamp(drive.holdSteps > 0 ? drive.holdSteps : doors_.closeDelaySteps, 1, 60000));
            const int units = std::max(1, static_cast<int>(std::lround(static_cast<float>(Door::kUnits) * drive.speed)));
            const auto openOn = [&] {
                const int now = std::min(full, static_cast<int>(door.progress) + units);
                door.progress = static_cast<uint16_t>(now);
                if (now >= full) {
                    door.open = true;
                    door.hold = hold;
                }
            };
            if (wanted) {
                if (door.open) {
                    door.hold = hold;
                } else {
                    openOn();
                }
            } else if (door.open) {
                if (door.hold > 0) {
                    --door.hold;
                }
                if (door.hold == 0) {
                    if (doorClear(reg, row)) {
                        door.open = false;  // shut to pawns at once; the leaf closes over the next steps
                        door.progress = static_cast<uint16_t>(full);
                    } else {
                        door.hold = kMoveDoorLookAgain;
                    }
                }
            } else if (doorClear(reg, row)) {
                const int steps = drive.motor ? doors_.autoCloseSteps : doors_.closeSteps;
                const int fall = std::max(1, (full + steps - 1) / std::max(1, steps));
                door.progress = static_cast<uint16_t>(std::max(0, static_cast<int>(door.progress) - fall));
            } else {
                openOn();
            }
        }
        const Passage passage = door.order == DoorOrder::StayShut && !door.open && door.progress == 0 ? Passage::Blocked : Passage::Door;
        for (const Entity e : row) {
            Door& d = reg.get<Door>(e);
            const bool wasOpen = d.open;
            d = door;
            if (!door.open && door.progress == 0) {
                d.hold = 0;
            }
            const Footprint& f = reg.get<Footprint>(e);
            if (d.open != wasOpen) {
                setDoorSight(map, f, d.open);
            }
            setDoorPassage(map, e, f, passage);
        }
    }
}

// From how far a friend's coming opens a motor door by itself: a slow motor starts earlier.
float MovementSystem::doorReach(Entity door) const {
    const float speed = doorDrive_ ? doorDrive_(door).speed : 1.0f;
    return doors_.autoOpenReach * std::clamp(1.0f / std::max(speed, 0.01f), 1.0f, kMoveDoorSlowReach);
}

// Doors on the straight way from (x, y), `far` metres; those that open ahead for `pawn` only, or any (no pawn).
void MovementSystem::requestDoorsAlong(float x, float y, float dx, float dy, float far, int level, Entity pawn, const Map& map) {
    Entity last = kNoEntity;
    for (float at = 0.0f; at <= far; at += 0.5f) {
        const CellPos c{static_cast<int>(std::floor(x + dx * at)), static_cast<int>(std::floor(y + dy * at)), level};
        if (!map.inBounds(c) || map.passage(c) != Passage::Door) {
            continue;
        }
        const Entity door = map.buildingAt(c);
        if (door != kNoEntity && door != last && (pawn == kNoEntity || (at <= doorReach(door) && doorOpensAhead_ && doorOpensAhead_(door, pawn)))) {
            requestDoor(door);
            last = door;
        }
    }
}

// A powered autodoor on the pawn's way within `autoOpenReach` metres starts to open for a friend before it gets there
// (sneed 2026-12-06), a slow one (a shutter) from as much further as it takes longer: the route ahead is walked in half-metre
// samples, waypoint to waypoint.
void MovementSystem::requestDoorsAhead(Entity pawn, const Mover& mover, float x, float y, int level, const Map& map) {
    float left = doors_.autoOpenReach * kMoveDoorSlowReach;
    float gone = 0.0f;
    float fromX = x;
    float fromY = y;
    Entity last = kNoEntity;
    for (size_t i = mover.next; i < mover.path.size() && left > 0.0f; ++i) {
        const CellPos to = mover.path[i];
        if (to.level != level) {
            break;
        }
        const float toX = static_cast<float>(to.x) + 0.5f;
        const float toY = static_cast<float>(to.y) + 0.5f;
        const float len = std::sqrt((toX - fromX) * (toX - fromX) + (toY - fromY) * (toY - fromY));
        const float walk = std::min(len, left);
        const int samples = std::max(1, static_cast<int>(std::ceil(walk / 0.5f)));
        for (int s = 1; s <= samples; ++s) {
            const float t = len > 1.0e-4f ? walk * static_cast<float>(s) / static_cast<float>(samples) / len : 1.0f;
            const CellPos c{static_cast<int>(std::floor(fromX + (toX - fromX) * t)), static_cast<int>(std::floor(fromY + (toY - fromY) * t)), level};
            if (!map.inBounds(c) || map.passage(c) != Passage::Door) {
                continue;
            }
            const Entity door = map.buildingAt(c);
            if (door != kNoEntity && door != last && gone + len * std::min(t, 1.0f) <= doorReach(door) && doorOpensAhead_(door, pawn)) {
                requestDoor(door);
                last = door;
            }
        }
        left -= len;
        gone += len;
        fromX = toX;
        fromY = toY;
    }
}

void MovementSystem::movePawns(entt::registry& reg, const Map& map) {
    heldUp_ = 0;
    agents_.clear();
    for (const auto [entity, pos, mover] : reg.view<const Position, const Mover>().each()) {
        if (reg.all_of<Mount>(entity)) {
            continue;  // under a rider, who is the one that moves (riding.md)
        }
        Agent agent;
        agent.entity = entity;
        agent.x = pos.x;
        agent.y = pos.y;
        agent.level = pos.level;
        agent.vx = mover.vx;
        agent.vy = mover.vy;
        agents_.push_back(agent);
    }
    if (agents_.empty()) {
        return;
    }
    std::sort(agents_.begin(), agents_.end(), [](const Agent& a, const Agent& b) { return a.entity < b.entity; });

    // Buckets of kMoveBucketSize metres, each a list of agents in id order.
    const int bucketsX = static_cast<int>(static_cast<float>(map.width()) / kMoveBucketSize) + 1;
    const int bucketsY = static_cast<int>(static_cast<float>(map.height()) / kMoveBucketSize) + 1;
    const auto bucketCoord = [&](float v, int count) {
        return std::clamp(static_cast<int>(v / kMoveBucketSize), 0, count - 1);
    };
    if (bucketHead_.size() != static_cast<size_t>(bucketsX) * static_cast<size_t>(bucketsY)) {
        bucketHead_.assign(static_cast<size_t>(bucketsX) * static_cast<size_t>(bucketsY), -1);
    }
    nextInBucket_.assign(agents_.size(), -1);
    for (int i = static_cast<int>(agents_.size()) - 1; i >= 0; --i) {
        Agent& a = agents_[static_cast<size_t>(i)];
        a.bucket = bucketCoord(a.y, bucketsY) * bucketsX + bucketCoord(a.x, bucketsX);
        nextInBucket_[static_cast<size_t>(i)] = bucketHead_[static_cast<size_t>(a.bucket)];
        bucketHead_[static_cast<size_t>(a.bucket)] = i;
    }

    const float reach = 2.0f * kPawnRadius + kMoveMargin;
    MoveNeighbour closest[kMoveMaxNeighbours];

    for (size_t index = 0; index < agents_.size(); ++index) {
        Agent& a = agents_[index];
        Mover& mover = reg.get<Mover>(a.entity);
        // A pawn standing in a door keeps it open, even a downed one.
        const CellPos here{static_cast<int>(std::floor(a.x)), static_cast<int>(std::floor(a.y)), a.level};
        if (map.inBounds(here) && map.passage(here) == Passage::Door) {
            requestDoor(map.buildingAt(here));
        }
        if (doorOpensAhead_ && !mover.arrived() && !mover.hold) {
            requestDoorsAhead(a.entity, mover, a.x, a.y, a.level, map);
        }
        if (reg.all_of<PlayerControl>(a.entity) && !mover.climbing(a.level)) {
            // The player's pawn: DirectMoveCommand moved it already (but ClimbCommand's climb is done below). The others steer around it. It
            // is never held up by a door, but it opens the one it is walking up to.
            const CellPos ahead{static_cast<int>(std::floor(a.x + a.vx * kMoveDoorLookAhead)),
                                static_cast<int>(std::floor(a.y + a.vy * kMoveDoorLookAhead)), a.level};
            if (map.inBounds(ahead) && map.passage(ahead) == Passage::Door) {
                requestDoor(map.buildingAt(ahead));
            }
            const float pace = std::sqrt(a.vx * a.vx + a.vy * a.vy);
            if (doorOpensAhead_ && pace > 1.0e-4f) {
                requestDoorsAlong(a.x, a.y, a.vx / pace, a.vy / pace, doors_.autoOpenReach * kMoveDoorSlowReach, a.level, a.entity, map);
            }
            a.newVx = a.vx;
            a.newVy = a.vy;
            continue;
        }
        // Working standing still, knocked down by a blast or stunned: it stays where it is. Others still steer around it.
        const float ride = ridePace_ ? ridePace_(a.entity) : -1.0f;  // on a mount: its pace
        const bool rides = ride >= 0.0f;
        bool stays = rides ? mover.hold : mover.hold || reg.any_of<KnockedDown, Stunned, BodyMotion, Traverse>(a.entity);  // a clip (or a vault, climb or fall: parkour.md) moves its own body
        float base = 0.0f;
        if (rides) {
            base = ride;
            stays = stays || base <= 0.0f;
            mover.pace = base;
        } else if (!stays) {
            // Injuries slow a pawn down (its Moving capacity); a downed or dead one doesn't walk.
            const Health* health = reg.try_get<Health>(a.entity);
            const PawnGenes* genes = reg.try_get<PawnGenes>(a.entity);
            const GeneEffects* fx = genes != nullptr ? &genes->effects : nullptr;
            const float lightFactor = lights_ != nullptr ? geneLightFactor(fx, lights_->moveSpeedAt(here)) : 1.0f;  // dark vision
            const float weatherFactor = weather_ != nullptr ? weather_->moveFactorAt(here) : 1.0f;
            const float geneSpeed = fx != nullptr ? fx->moveSpeed / static_cast<float>(kStepsPerRealSecondAt1x) : 0.0f;
            const float traitSpeed = traits_ != nullptr ? traits_->of(a.entity).moveSpeedStep : 0.0f;
            const Checked* checked = reg.try_get<Checked>(a.entity);  // it ran into someone (thrown-bodies.md)
            base = std::max(0.0f, mover.metresPerStep + geneSpeed + traitSpeed) * (health != nullptr ? health->movingFactor : 1.0f) *
                   (checked != nullptr ? checked->keep : 1.0f) * lightFactor * weatherFactor * (speedFactor_ ? speedFactor_(a.entity) : 1.0f) * (fx != nullptr ? fx->moveSpeedFactor : 1.0f);
            mover.climbFactor = fx != nullptr ? fx->climbSpeed : 1.0f;
            stays = base <= 0.0f;
            mover.pace = base;
        }
        if (stays) {
            a.newVx = 0.0f;
            a.newVy = 0.0f;
            mover.blockedSteps = 0;
            mover.heldSteps = 0;
            mover.climbed = 0.0f;  // still in the cell in front of the climb: it starts again
            continue;
        }
        const float accel = rides ? std::max(rideAccel_, base * 0.04f) : base * kMoveAccelFraction;
        const float bodyHeight = bodyHeight_ ? bodyHeight_(a.entity) : kPersonHeightM;

        // In deep water off any path (let go by the player mid-swim): it swims for the nearest shore, carried by the
        // current, and walks on from there (docs/design/water.md).
        if (a.level == 0 && map.inBounds(here) && map.terrain(here) == Terrain::Water && !map.walkable(here)) {
            const WaterContact water = waterContactAt(map, a.x, a.y, 0, bodyHeight);
            float vx = water.flowX * water.carry * kMoveFlowPerStep;
            float vy = water.flowY * water.carry * kMoveFlowPerStep;
            CellPos shore;
            if (nearestShore(map, a.x, a.y, 0, kMoveShoreRadius, shore)) {
                const float sx = static_cast<float>(shore.x) + 0.5f - a.x;
                const float sy = static_cast<float>(shore.y) + 0.5f - a.y;
                const float dist = std::sqrt(sx * sx + sy * sy);
                if (dist > 1.0e-4f) {
                    const float swim = std::min(base * kSwimSpeedFactor, dist);
                    vx += sx / dist * swim;
                    vy += sy / dist * swim;
                }
            }
            if (!swimmerFitsAt(map, a.x + vx, a.y + vy, kPawnRadius, 0)) {
                vx = 0.0f;
                vy = 0.0f;
            }
            a.newVx = vx;
            a.newVy = vy;
            mover.blockedSteps = 0;
            mover.heldSteps = 0;
            continue;
        }

        // Where to: skip the waypoints already reached (a waypoint on another level is reached by
        // climbing, below).
        while (!mover.arrived() && !mover.climbing(a.level)) {
            const CellPos wp = mover.path[mover.next];
            float wpX = 0.0f;
            float wpY = 0.0f;
            cellWalkPoint(map, wp, wpX, wpY);  // the centre, or beside the trunk standing there
            const float dx = wpX - a.x;
            const float dy = wpY - a.y;
            const float d2 = dx * dx + dy * dy;
            const bool last = mover.next + 1 == mover.path.size();
            const float reachDist = rides ? kMoveReachRiding : last ? kMoveReachGoal : kMoveReachWaypoint;
            // The goal is reached in its own cell (a walk point beside a trunk can lie near the cell's edge).
            bool reached = d2 <= reachDist * reachDist &&
                           (!last || rides || (static_cast<int>(std::floor(a.x)) == wp.x && static_cast<int>(std::floor(a.y)) == wp.y));
            if (last && !reached && mover.blockedSteps >= kMoveArrivedBlockedSteps) {
                reached = static_cast<int>(std::floor(a.x)) == wp.x && static_cast<int>(std::floor(a.y)) == wp.y;
            }
            if (!reached) {
                break;
            }
            mover.fromX = wpX;
            mover.fromY = wpY;
            ++mover.next;
            mover.blockedSteps = 0;
        }

        // Up or down stairs or a ladder: the pawn stays in the cell in front of it, out of everyone's
        // way, while `climbed` counts up the climb's length; then it stands at the other end.
        if (mover.climbing(a.level)) {
            a.newVx = 0.0f;
            a.newVy = 0.0f;
            const CellPos to = mover.path[mover.next];
            const LevelLink* link = map.levelLinkBetween(here, to);
            if (link == nullptr) {
                // The stairs are gone: the walk is given up and the job thinks again.
                mover.path.clear();
                mover.next = 0;
                mover.gaveUp = true;
                mover.climbed = 0.0f;
                continue;
            }
            // A wall is climbed at the pawn's own climbing speed too (cat-strain twice as fast, docs/design/climbing.md).
            mover.climbed += base * link->speedFactor * (link->wall ? mover.climbFactor : 1.0f);
            if (mover.climbed >= link->length) {
                a.climbed = true;
                a.toX = static_cast<float>(to.x) + 0.5f;
                a.toY = static_cast<float>(to.y) + 0.5f;
                a.toLevel = to.level;
                mover.fromX = a.toX;
                mover.fromY = a.toY;
                ++mover.next;
                mover.climbed = 0.0f;
                mover.blockedSteps = 0;
                mover.heldSteps = 0;
            }
            continue;
        }
        mover.climbed = 0.0f;
        // Standing still with nowhere to go, and no pawn in its space to push it: it stays put. This is
        // what the full steering below comes to for it, without the neighbour list and the candidates.
        if (mover.arrived() && a.vx == 0.0f && a.vy == 0.0f) {
            bool crowded = false;
            if (mover.ghostSteps == 0) {
                const int cbx = a.bucket % bucketsX;
                const int cby = a.bucket / bucketsX;
                for (int cy = std::max(cby - 1, 0); cy <= std::min(cby + 1, bucketsY - 1) && !crowded; ++cy) {
                    for (int cx = std::max(cbx - 1, 0); cx <= std::min(cbx + 1, bucketsX - 1) && !crowded; ++cx) {
                        for (int j = bucketHead_[static_cast<size_t>(cy * bucketsX + cx)]; j >= 0; j = nextInBucket_[static_cast<size_t>(j)]) {
                            const Agent& o = agents_[static_cast<size_t>(j)];
                            const float ox = o.x - a.x;
                            const float oy = o.y - a.y;
                            if (static_cast<size_t>(j) != index && o.level == a.level && ox * ox + oy * oy < reach * reach) {
                                crowded = true;
                                break;
                            }
                        }
                    }
                }
            }
            if (!crowded) {
                a.newVx = 0.0f;
                a.newVy = 0.0f;
                if (mover.ghostSteps > 0) {
                    --mover.ghostSteps;
                } else {
                    mover.blockedSteps = 0;
                    mover.heldSteps = 0;
                }
                continue;
            }
        }

        // The velocity it wants and the fastest it may go.
        float wantX = 0.0f;
        float wantY = 0.0f;
        float topSpeed = base * groundSpeedFactor(map, a.x, a.y, bodyHeight, a.level);
        const bool walking = !mover.arrived();
        if (walking) {
            // Walk the line from where it started to the waypoint, aiming a little ahead of the
            // closest point on it: a pawn pushed off the line comes back to it, and the line was
            // checked for room, so it never cuts a corner.
            const CellPos wp = mover.path[mover.next];
            float wx = 0.0f;
            float wy = 0.0f;
            cellWalkPoint(map, wp, wx, wy);
            const float sx = wx - mover.fromX;
            const float sy = wy - mover.fromY;
            const float segLen2 = sx * sx + sy * sy;
            float aimX = wx;
            float aimY = wy;
            float inX = 0.0f;
            float inY = 0.0f;
            if (segLen2 > 1.0e-6f) {
                const float segLen = std::sqrt(segLen2);
                inX = sx / segLen;
                inY = sy / segLen;
                const float along = ((a.x - mover.fromX) * sx + (a.y - mover.fromY) * sy) / segLen2;
                const float aimAt = std::min(1.0f, std::clamp(along, 0.0f, 1.0f) + kMoveLookAhead / segLen);
                aimX = mover.fromX + sx * aimAt;
                aimY = mover.fromY + sy * aimAt;
            }
            float dx = aimX - a.x;
            float dy = aimY - a.y;
            float aimDist = std::sqrt(dx * dx + dy * dy);
            if (aimDist < 1.0e-4f) {
                dx = wx - a.x;
                dy = wy - a.y;
                aimDist = std::sqrt(dx * dx + dy * dy);
            }
            const float ux = aimDist > 1.0e-6f ? dx / aimDist : 0.0f;
            const float uy = aimDist > 1.0e-6f ? dy / aimDist : 0.0f;
            const float wdx = wx - a.x;
            const float wdy = wy - a.y;
            const float wpDist = std::sqrt(wdx * wdx + wdy * wdy);
            float speed = base * walkSpeedFactor(map, a.x, a.y, ux, uy, bodyHeight, a.level);
            {
                // The current helps a wader or swimmer downstream and holds it back upstream (docs/design/water.md), on
                // any storey a flood runs over (flood.md).
                const WaterContact water = waterContactAt(map, a.x, a.y, a.level, bodyHeight);
                if (water.carry > 0.0f) {
                    const float least = std::max(speed * kMoveCurrentFloor, std::min(speed, base * kMoveCurrentLeast));
                    speed = std::max(least, speed + (water.flowX * ux + water.flowY * uy) * water.carry * kMoveFlowPerStep);
                }
            }
            if (mover.next + 1 == mover.path.size()) {
                speed = std::min(speed, 0.9f * std::sqrt(2.0f * accel * wpDist));  // brake into the goal
            } else {
                // Slow down for a turn at the waypoint: the sharper, the slower.
                const CellPos after = mover.path[mover.next + 1];
                float afterX = 0.0f;
                float afterY = 0.0f;
                cellWalkPoint(map, after, afterX, afterY);
                const float ox = afterX - wx;
                const float oy = afterY - wy;
                const float outLen = std::sqrt(ox * ox + oy * oy);
                const float straight = (outLen > 1.0e-6f && segLen2 > 1.0e-6f) ? (inX * ox + inY * oy) / outLen : 1.0f;
                const float keep = kMoveCornerSpeed + (1.0f - kMoveCornerSpeed) * std::max(0.0f, straight);
                speed = std::min(speed, std::sqrt(speed * speed * keep * keep + 2.0f * accel * wpDist));
            }
            topSpeed = speed;
            wantX = ux * speed;
            wantY = uy * speed;
            // A crawler turns its body slowly and drags itself along the way it faces (docs/design/body-health.md part D).
            if (const Health* crawler = reg.try_get<Health>(a.entity); crawler != nullptr && crawler->downed && crawler->crawls && !crawler->dead) {
                if (Posture* posture = reg.try_get<Posture>(a.entity)) {
                    float fx = posture->facingX;
                    float fy = posture->facingY;
                    const float flen = std::sqrt(fx * fx + fy * fy);
                    fx = flen > 1.0e-4f ? fx / flen : ux;
                    fy = flen > 1.0e-4f ? fy / flen : uy;
                    const float share = (ux != 0.0f || uy != 0.0f) ? moveCrawlTurn(fx, fy, ux, uy) : 1.0f;
                    posture->facingX = fx;
                    posture->facingY = fy;
                    topSpeed = speed * share;
                    wantX = fx * topSpeed;
                    wantY = fy * topSpeed;
                }
            }
        }
        // Stuck for a while (docs/design/earthworks.md "Stuck"): it walks straight at its waypoint through walls,
        // trunks and pawns until the phase runs out, then steers as usual again.
        if (mover.phaseSteps > 0) {
            --mover.phaseSteps;
            a.newVx = walking ? wantX : 0.0f;
            a.newVy = walking ? wantY : 0.0f;
            continue;
        }

        // The nearest pawns on the same level.
        int count = 0;
        // Wrecks near it it can't walk into (solidBody_), as posts like trunks; ones it is already inside (its own carried
        // load, a wreck that fell on it) are left alone so it walks out.
        constexpr int kMoveMaxWrecks = 8;
        MoveTrunk wrecks[kMoveMaxWrecks];
        int wreckCount = 0;
        const int bx = a.bucket % bucketsX;
        const int by = a.bucket / bucketsX;
        for (int cy = std::max(by - 1, 0); cy <= std::min(by + 1, bucketsY - 1); ++cy) {
            for (int cx = std::max(bx - 1, 0); cx <= std::min(bx + 1, bucketsX - 1); ++cx) {
                for (int j = bucketHead_[static_cast<size_t>(cy * bucketsX + cx)]; j >= 0; j = nextInBucket_[static_cast<size_t>(j)]) {
                    if (static_cast<size_t>(j) == index) {
                        continue;
                    }
                    const Agent& o = agents_[static_cast<size_t>(j)];
                    if (o.level != a.level) {
                        continue;
                    }
                    MoveNeighbour n;
                    n.px = o.x - a.x;
                    n.py = o.y - a.y;
                    n.dist2 = n.px * n.px + n.py * n.py;
                    if (n.dist2 > kMoveBucketSize * kMoveBucketSize) {
                        continue;
                    }
                    if (o.vx == 0.0f && o.vy == 0.0f && reg.all_of<Health>(o.entity) && reg.get<Health>(o.entity).movingFactor <= 0.0f) {
                        if (const float solid = solidBody_ ? solidBody_(o.entity) : 0.0f; solid > 0.0f && wreckCount < kMoveMaxWrecks) {
                            const float wreckReach = kTrunkBodyRadius + solid;
                            if (n.dist2 >= wreckReach * wreckReach) {
                                wrecks[wreckCount++] = MoveTrunk{n.px, n.py, solid};
                            }
                        }
                        // A downed pawn or a corpse lies on the ground and is stepped over, as in RimWorld (and so is the one a
                        // pawn carries, lying exactly where it stands). Three downed in a doorway held a doctor for 637 minutes.
                        continue;
                    }
                    if (const Worker* lying = reg.try_get<Worker>(o.entity); o.vx == 0.0f && o.vy == 0.0f && lying != nullptr && jobIsLyingDown(lying->job) &&
                        lying->job.thing == kNoEntity) {
                        // So is one asleep on the ground (not in a bed: stepping over pawns in beds too stopped a warden recruiting
                        // a prisoner in its bed in PrisonerTests, not looked into): one lying down in a doorway held a colonist on its way to eat for 90 minutes in the
                        // year run (docs/design/colony-scenario.md).
                        continue;
                    }
                    n.entity = o.entity;
                    n.vx = o.vx;
                    n.vy = o.vy;
                    // Insert in order, dropping the farthest when full.
                    if (count == kMoveMaxNeighbours && !moveCloser(n, closest[count - 1])) {
                        continue;
                    }
                    int at = count < kMoveMaxNeighbours ? count++ : count - 1;
                    while (at > 0 && moveCloser(n, closest[at - 1])) {
                        closest[at] = closest[at - 1];
                        --at;
                    }
                    closest[at] = n;
                }
            }
        }

        const bool ghost = mover.ghostSteps > 0;

        // Solid shapes (docs/design/solids.md): kept off like walls, except the building its walk ends in (the bed it lies
        // down in, the hopper it fills) and furniture its route has to cross (a cell nobody can stand in on the only way,
        // climbed over as RimWorld's pawns walk over tables). A body already inside one (got up from a bed, a table fell on
        // it) walks out. While the body is in a cell nobody can stand in, or its next waypoint is one, it is climbing over
        // furniture (a row of beds wall to wall, the only way through) and shapes don't hold it at all: with only the
        // next cell's owner let through it stuck between two beds, phased through the wall beside them and was shut in
        // there for good (house scenario seed 42).
        bool solidsHere = map.solids().any(a.level);
        if (solidsHere && (map.solids().cellState(here) == SolidCell::Full ||
                           (walking && map.solids().cellState(mover.path[mover.next]) == SolidCell::Full))) {
            solidsHere = false;
        }
        Entity passA = kNoEntity;
        if (solidsHere && walking) {
            passA = moveSolidOwner(map, mover.path.back());
        }
        const Entity passB = kNoEntity;

        // Tree trunks near it: solid posts it steers round like a pawn standing still, and never walks into.
        MoveTrunk trunks[kMoveMaxTrunks];
        int trunkCount = 0;
        if (a.level == 0 && map.trunkCount() > 0) {
            for (int ty = here.y - kMoveTrunkCells; ty <= here.y + kMoveTrunkCells; ++ty) {
                for (int tx = here.x - kMoveTrunkCells; tx <= here.x + kMoveTrunkCells; ++tx) {
                    float sx = 0.0f;
                    float sy = 0.0f;
                    float radius = 0.0f;
                    if (map.trunkAt(CellPos{tx, ty, 0}, sx, sy, radius)) {
                        trunks[trunkCount++] = MoveTrunk{sx - a.x, sy - a.y, radius};
                    }
                }
            }
        }
        // The part of a step going into a trunk is taken off, so the body slides round its edge. Already inside one (a tree
        // grew round it, or it was pushed in): only the part going deeper is taken off, so it walks out without a jump.
        const auto slideOffTrunks = [&](float& vx, float& vy) {
            for (int k = 0; k < trunkCount; ++k) {
                const MoveTrunk& post = trunks[k];
                const float trunkReach = kTrunkBodyRadius + post.radius;
                const float nx = vx - post.px;
                const float ny = vy - post.py;
                const float d2 = nx * nx + ny * ny;
                if (d2 >= trunkReach * trunkReach) {
                    continue;
                }
                const float o2 = post.px * post.px + post.py * post.py;
                if (o2 < trunkReach * trunkReach) {
                    const float o = std::sqrt(o2);
                    if (o > 1.0e-4f) {
                        const float ux = -post.px / o;  // out of the trunk
                        const float uy = -post.py / o;
                        const float out = vx * ux + vy * uy;
                        if (out < 0.0f) {
                            vx -= out * ux;
                            vy -= out * uy;
                        }
                    }
                    continue;
                }
                const float d = std::sqrt(d2);
                if (d < 1.0e-6f) {
                    vx = 0.0f;
                    vy = 0.0f;
                    continue;
                }
                vx = post.px + nx / d * trunkReach;
                vy = post.py + ny / d * trunkReach;
            }
        };

        // A wreck: the part of a step going into it is taken off, so the body slides round its edge.
        const auto slideOffWrecks = [&](float& vx, float& vy) {
            for (int k = 0; k < wreckCount; ++k) {
                const MoveTrunk& post = wrecks[k];
                const float wreckReach = kTrunkBodyRadius + post.radius;
                const float nx = vx - post.px;
                const float ny = vy - post.py;
                const float d2 = nx * nx + ny * ny;
                if (d2 >= wreckReach * wreckReach) {
                    continue;
                }
                const float d = std::sqrt(d2);
                if (d < 1.0e-6f) {
                    vx = 0.0f;
                    vy = 0.0f;
                    continue;
                }
                vx = post.px + nx / d * wreckReach;
                vy = post.py + ny / d * wreckReach;
            }
        };

        // Pawns standing in each other push apart, so a pile (everyone spawned on one cell) spreads.
        if (!ghost) {
            float pushX = 0.0f;
            float pushY = 0.0f;
            for (int k = 0; k < count; ++k) {
                const MoveNeighbour& n = closest[k];
                if (n.dist2 >= reach * reach) {
                    continue;
                }
                const float dist = std::sqrt(n.dist2);
                float awayX = 0.0f;
                float awayY = 0.0f;
                if (dist > 1.0e-4f) {
                    awayX = -n.px / dist;
                    awayY = -n.py / dist;
                } else {
                    // On top of each other: the two go opposite ways, the same way every time. (Each used to pick its own
                    // way; when the two ways were alike the pair drifted off together, still on top of each other, for hours:
                    // two colonists that came down the same stairs at once, house scenario seed 7.)
                    const uint64_t low = std::min(entt::to_integral(a.entity), entt::to_integral(n.entity));
                    const uint64_t high = std::max(entt::to_integral(a.entity), entt::to_integral(n.entity));
                    const uint64_t h = splitMix64(low * 0x9E3779B1ULL ^ high);
                    const float sign = entt::to_integral(a.entity) == low ? 1.0f : -1.0f;
                    awayX = sign * kMoveDirs[h & 15u][0];
                    awayY = sign * kMoveDirs[h & 15u][1];
                }
                const float overlap = (reach - dist) / reach;
                pushX += awayX * overlap;
                pushY += awayY * overlap;
            }
            wantX += pushX * base * kMoveSeparationSpeed;
            wantY += pushY * base * kMoveSeparationSpeed;
            const float want2 = wantX * wantX + wantY * wantY;
            const float limit = std::max(topSpeed, base * kMoveSeparationSpeed);
            if (want2 > limit * limit) {
                const float scale = limit / std::sqrt(want2);
                wantX *= scale;
                wantY *= scale;
            }
        }
        const float wantLen = std::sqrt(wantX * wantX + wantY * wantY);

        // Candidate velocities: the wanted one turned by up to a half circle, at full and half
        // speed, its two axis parts (to slide along a wall), and standing still. The cheapest one the pawn can reach this step wins.
        // Far from every wall (the farthest a candidate can put it is under 0.8 m away, counting
        // where it would stop), there is nothing to test the candidates against.
        bool roomy = true;
        for (int cy = static_cast<int>(std::floor(a.y - kMoveRoomyReach)); cy <= static_cast<int>(std::floor(a.y + kMoveRoomyReach)) && roomy; ++cy) {
            for (int cx = static_cast<int>(std::floor(a.x - kMoveRoomyReach)); cx <= static_cast<int>(std::floor(a.x + kMoveRoomyReach)); ++cx) {
                if (!map.walkable(CellPos{cx, cy, a.level})) {
                    roomy = false;
                    break;
                }
            }
        }
        if (roomy && solidsHere && map.solids().hits(a.x, a.y, kMoveRoomyReach + kPawnRadius * kSolidBodyShare, a.level)) {
            roomy = false;
        }
        const auto fitsAhead = [&](float tx, float ty) {
            return pawnFitsCells(map, tx, ty, kPawnRadius, a.level) &&
                   (!solidsHere || solidsClearFrom(map, a.x, a.y, tx, ty, kPawnRadius, a.level, passA, passB));
        };

        // The cost of a candidate is its distance from the wanted velocity plus penalties that are never
        // negative, so they are tried in the order of their turn penalty (the least their cost can be)
        // and the rest left alone once that is over the best total found. The winner is the lowest
        // total, the lowest candidate number among equals.
        float bestCost = 1.0e30f;
        int bestNumber = kMoveCandidates;
        float bestVx = 0.0f;
        float bestVy = 0.0f;
        // The best by everything but the trunks' costs (they only steer: the bark itself is kept off by the slide).
        float plainBestCost = 1.0e30f;
        int plainBestNumber = kMoveCandidates;
        float plainBestVx = 0.0f;
        float plainBestVy = 0.0f;
        const int candidates = wantLen > 1.0e-6f ? kMoveCandidates : 1;
        const MoveCandidateSlot* order = moveCandidateOrder().data();
        for (int t = 0; t < candidates; ++t) {
            const int c = candidates == 1 ? 0 : order[t].number;
            if (candidates > 1 && order[t].leastCost > bestCost) {
                break;
            }
            float ux = 0.0f;
            float uy = 0.0f;
            const int turn = moveCandidateTurn(c);
            if (c == 26 || c == 27) {
                // Slide along a wall: only the part of the wanted velocity along one axis.
                ux = c == 26 ? wantX : 0.0f;
                uy = c == 27 ? wantY : 0.0f;
            } else if (wantLen > 1.0e-6f && c < 26) {
                const float* dir = kMoveDirs[static_cast<unsigned>(turn) & 15u];
                const float scale = c < 17 ? 1.0f : 0.5f;
                ux = (wantX * dir[0] - wantY * dir[1]) * scale;
                uy = (wantX * dir[1] + wantY * dir[0]) * scale;
            }
            // What it can actually do: change its velocity by no more than `accel`.
            float dvx = ux - a.vx;
            float dvy = uy - a.vy;
            const float dv2 = dvx * dvx + dvy * dvy;
            if (dv2 > accel * accel) {
                const float scale = accel / std::sqrt(dv2);
                dvx *= scale;
                dvy *= scale;
            }
            float nvx = a.vx + dvx;
            float nvy = a.vy + dvy;
            // Against a trunk, judged by the slide it comes to, so a walker pressed against the bark slides on round it.
            slideOffTrunks(nvx, nvy);
            slideOffWrecks(nvx, nvy);

            float cost = ((nvx - wantX) * (nvx - wantX) + (nvy - wantY) * (nvy - wantY)) / (base * base);
            const int steps = turn < 0 ? -turn : turn;
            cost += kMoveTurnPenalty * static_cast<float>(steps) + (turn > 0 ? kMoveLeftExtra : 0.0f);
            // Walls: it must fit where it will be next step and where it would come to rest if
            // it braked from there, so it never builds up speed it can't lose before a wall.
            const float speed = std::sqrt(nvx * nvx + nvy * nvy);
            const float rest = 1.0f + 0.5f * speed / accel;
            if (!roomy && (!fitsAhead(a.x + nvx, a.y + nvy) || !fitsAhead(a.x + nvx * rest, a.y + nvy * rest))) {
                cost += kMoveWallPenalty;
            }
            if (!ghost) {
                for (int k = 0; k < count; ++k) {
                    const MoveNeighbour& n = closest[k];
                    const float meet = moveTimeToMeet(n.px, n.py, nvx - n.vx, nvy - n.vy, reach);
                    if (meet < kMoveHorizon) {
                        cost += kMoveCollisionWeight * (kMoveHorizon - meet) / kMoveHorizon;
                    }
                    // And room to spare: the closer to it after this step, the dearer.
                    const float rx = n.px + n.vx - nvx;
                    const float ry = n.py + n.vy - nvy;
                    const float after = std::sqrt(rx * rx + ry * ry);
                    if (after < reach + kMoveSpace) {
                        cost += kMoveSpaceWeight * (reach + kMoveSpace - after) / kMoveSpace;
                    }
                }
            }
            if (cost < plainBestCost || (cost == plainBestCost && c < plainBestNumber)) {
                plainBestCost = cost;
                plainBestNumber = c;
                plainBestVx = nvx;
                plainBestVy = nvy;
            }
            // Trunks are posts that stay put: a trunk it would meet soon costs a little (so it curves round in good time,
            // not at the bark), and so does coming closer to one than it is now. Only closer: in a forest every way leads
            // past some trunk, and a walker that paid for being near one would rather stand still.
            for (int k = 0; k < trunkCount; ++k) {
                const MoveTrunk& post = trunks[k];
                const float trunkReach = kTrunkBodyRadius + post.radius + kTrunkMargin;
                const float now = std::sqrt(post.px * post.px + post.py * post.py);
                // Already that close (spawned or pushed against it, or a tree grew there): every step but standing still
                // would "meet" it at once, and the pawn froze there for good. It walks off along the bark instead.
                const float meet = now > trunkReach ? moveTimeToMeet(post.px, post.py, nvx, nvy, trunkReach) : 1.0e9f;
                if (meet < kMoveTrunkHorizon) {
                    cost += kMoveTrunkWeight * (kMoveTrunkHorizon - meet) / kMoveTrunkHorizon;
                }
                const float rx = post.px - nvx;
                const float ry = post.py - nvy;
                const float after = std::sqrt(rx * rx + ry * ry);
                const float near = std::min(now, trunkReach + kMoveSpace);
                if (after < near) {
                    cost += kMoveSpaceWeight * (near - after) / kMoveSpace;
                }
            }
            if (cost < bestCost || (cost == bestCost && c < bestNumber)) {
                bestCost = cost;
                bestNumber = c;
                bestVx = nvx;
                bestVy = nvy;
            }
        }
        // The trunks' costs never hold a walker back: when they would (it brakes into a goal beside a trunk, or a gap
        // between two trunks costs more than standing), it takes the best way by the rest. Its slide keeps it off the bark.
        // (Found by the raid soak: fighters stood for good a step from a goal cell beside a tree.)
        if (wantLen > 1.0e-6f && plainBestNumber != bestNumber) {
            const float trunkGot = (bestVx * wantX + bestVy * wantY) / wantLen;
            const float plainGot = (plainBestVx * wantX + plainBestVy * wantY) / wantLen;
            if (trunkGot < kMoveHeldBackShare * wantLen && plainGot > trunkGot) {
                bestVx = plainBestVx;
                bestVy = plainBestVy;
            }
        }
        if (bestVx * bestVx + bestVy * bestVy < 1.0e-10f) {
            bestVx = 0.0f;
            bestVy = 0.0f;
        }
        // A closed door's cell can't be entered: the pawn waits at its edge while the door opens.
        const CellPos into{static_cast<int>(std::floor(a.x + bestVx)), static_cast<int>(std::floor(a.y + bestVy)), a.level};
        if (!(into == here) && map.inBounds(into) && map.passage(into) == Passage::Door) {
            const Entity door = map.buildingAt(into);
            requestDoor(door);
            const Door* state = reg.try_get<Door>(door);
            if (state != nullptr && !state->open) {
                bestVx = 0.0f;
                bestVy = 0.0f;
            }
        }
        // Trunks are solid (docs/design/structure-damage.md): never into the bark.
        slideOffTrunks(bestVx, bestVy);
        slideOffWrecks(bestVx, bestVy);
        // Nor into a building's solid shape: the part of the step going in is taken off along its outline.
        if (solidsHere && (bestVx != 0.0f || bestVy != 0.0f)) {
            float toX = a.x + bestVx;
            float toY = a.y + bestVy;
            if (map.solids().pushOut(a.x, a.y, toX, toY, kPawnRadius * kSolidBodyShare, a.level, passA, passB)) {
                bestVx = toX - a.x;
                bestVy = toY - a.y;
            } else {
                bestVx = 0.0f;
                bestVy = 0.0f;
            }
        }
        // The wall costs only steer, so a pawn squeezed by others (or walking through them) could still be pushed into a
        // wall's cell and be shut in there for good, starving (found by the year run). Never into a cell it cannot stand in:
        // keep the part along one axis that stays out, else stand still.
        if (map.walkable(here)) {
            const auto standsIn = [&](float vx, float vy) {
                const CellPos c{static_cast<int>(std::floor(a.x + vx)), static_cast<int>(std::floor(a.y + vy)), a.level};
                return c == here || (map.inBounds(c) && map.walkable(c));
            };
            if (!standsIn(bestVx, bestVy)) {
                if (standsIn(bestVx, 0.0f)) {
                    bestVy = 0.0f;
                } else if (standsIn(0.0f, bestVy)) {
                    bestVx = 0.0f;
                } else {
                    bestVx = 0.0f;
                    bestVy = 0.0f;
                }
            }
        }
        a.newVx = bestVx;
        a.newVy = bestVy;

        // Held back for too long: first walk through the other pawns for a while, and if that
        // doesn't help (a wall in the way), give up the walk.
        const bool wantsToWalk = walking && wantLen > 1.0e-6f;
        // How much of the wanted velocity it gets: along the wanted direction, so sliding sideways along a
        // wall it can't go through is not progress (it used to count, and the pawn never gave up).
        const float got = wantLen > 1.0e-6f ? (bestVx * wantX + bestVy * wantY) / wantLen : 0.0f;
        if (mover.ghostSteps > 0) {
            --mover.ghostSteps;
        } else if (wantsToWalk && got < kMoveHeldBackShare * wantLen) {
            ++heldUp_;
            if (mover.blockedSteps < 0xFFFFu) {
                ++mover.blockedSteps;
            }
            if (mover.heldSteps < 0xFFFFu) {
                ++mover.heldSteps;
            }
            if (mover.blockedSteps >= kMoveGhostAfter) {
                mover.ghostSteps = static_cast<uint16_t>(
                    std::clamp(static_cast<int>(std::min(kMoveGhostMetres / wantLen, static_cast<float>(kMoveGhostMost))), kMoveGhostSteps, kMoveGhostMost));
                mover.blockedSteps = 0;
            }
            // A wall built across the way since the path was made (a storeroom going up round a hauler): give up now. Two pawns
            // pushing at it from one side gave each other enough way now and then that neither ever reached kMoveGiveUpAfter
            // (seed 7 of the year run, 388 game minutes).
            bool walledOff = false;
            if (mover.blockedSteps == kMoveWallCheckAfter && !mover.arrived() && mover.path[mover.next].level == a.level) {
                const CellPos wp = mover.path[mover.next];
                walledOff = !map.walkable(wp) || !straightWalkIsClear(map, a.x, a.y, static_cast<float>(wp.x) + 0.5f,
                                                                      static_cast<float>(wp.y) + 0.5f, kMoveWallCheckRadius, a.level,
                                                                      /*solids=*/false);
            }
            if (mover.heldSteps >= kMoveGiveUpAfter || walledOff) {
                mover.path.clear();
                mover.next = 0;
                mover.gaveUp = true;
                mover.heldSteps = 0;
            }
        } else {
            mover.blockedSteps = 0;
            mover.heldSteps = 0;
        }
        // The stuck watchdog: wanting to walk for kMoveStuckAfter steps and still within a metre of where that began. Not
        // a crawler: a cell can take it longer than that, turning slowly on the way.
        const Health* slowCrawler = reg.try_get<Health>(a.entity);
        if (wantsToWalk && !(slowCrawler != nullptr && slowCrawler->downed && slowCrawler->crawls)) {
            const float sx = a.x - mover.stuckX;
            const float sy = a.y - mover.stuckY;
            // Wedged between a trunk and a wall or rock: no way of its own out of there, so it isn't left standing the whole
            // ten seconds (found by the raid soak: a colonist beside a rock face, in the middle of a raid).
            bool pinched = false;
            if (!roomy && bestVx == 0.0f && bestVy == 0.0f) {
                for (int k = 0; k < trunkCount; ++k) {
                    const float touch = kTrunkBodyRadius + trunks[k].radius + kTrunkMargin + kMoveSpace;
                    pinched = pinched || trunks[k].px * trunks[k].px + trunks[k].py * trunks[k].py < touch * touch;
                }
            }
            if (mover.stuckSteps == 0 || sx * sx + sy * sy > kMoveStuckMetres * kMoveStuckMetres) {
                mover.stuckX = a.x;
                mover.stuckY = a.y;
                mover.stuckSteps = 1;
            } else if (++mover.stuckSteps >= (pinched ? kMovePinchedAfter : kMoveStuckAfter)) {
                mover.stuckSteps = 0;
                mover.phaseSteps = kMovePhaseSteps;
                ++phased_;
            }
        } else {
            mover.stuckSteps = 0;
        }
    }

    // Everyone moves together, from the state they all saw.
    for (const Agent& a : agents_) {
        if (reg.all_of<PlayerControl>(a.entity) && !a.climbed) {
            continue;
        }
        Position& pos = reg.get<Position>(a.entity);
        Mover& mover = reg.get<Mover>(a.entity);
        if (a.climbed) {
            pos.x = a.toX;
            pos.y = a.toY;
            pos.level = a.toLevel;
        } else {
            pos.x = a.x + a.newVx;
            pos.y = a.y + a.newVy;
        }
        mover.vx = a.newVx;
        mover.vy = a.newVy;
    }
    for (const Agent& a : agents_) {
        bucketHead_[static_cast<size_t>(a.bucket)] = -1;
    }
}

}  // namespace colony
