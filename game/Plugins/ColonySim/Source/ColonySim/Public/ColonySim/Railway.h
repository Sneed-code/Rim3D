// The railway on a tile's map (docs/design/railway.md): where the track runs, the ground it is laid on, stations. The world
// map says over which sides it comes and goes (WorldSite::railWays); this lays it from side to side in wide curves and gentle
// slopes, so that a train, and later a rider, can follow it from tile to tile. A pure function of the map and the site: made
// again when a game loads, so only what is laid on the ground (floors, bridges) is in the save. Every number is ours
// (Rules/RailRules): RimWorld has no railways.
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Grid.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace colony {

class DefDatabase;
class Floors;
class Map;
class Plants;
class Things;
struct WorldSite;

inline constexpr float kRailStepM = 2.0f;     // a point of a route every so many metres
inline constexpr float kRailTrackM = 2.1f;    // each of the two tracks runs this far from the middle of the line
inline constexpr float kRailOverBedM = 0.2f;  // the top of the rails over the ballast's
inline constexpr float kRailPlatformM = 3.8f; // where a platform's edge begins, from the middle of the line

struct RailRules {
    float curveM = 120.0f;       // the tightest curve on a big map, metres of radius
    float grade = 0.02f;         // the steepest slope where the land lets it
    float steepGrade = 0.04f;    // and in hills, anywhere: the rest is dug, banked, bridged or bored
    float viaductM = 6.0f;       // this far over the land it stands on piers, not on a bank
    float tunnelM = 11.0f;       // this far under it, it goes through a tunnel, not a cutting
    float cutRun = 0.55f;        // metres out a metre up: the sides of a deep cutting, near a tunnel's mouth
    float bedHalfM = 4.8f;       // half the width of the ballast
    float clearHalfM = 8.0f;     // no rock, tree or wall nearer to the middle than this
    float bridgeLiftM = 1.3f;    // the rails over the water's surface
    float platformM = 5.0f;      // how wide each of the two platforms is
    float platformUpM = 0.38f;   // over the ballast
    float fieldM = 30.0f;        // a town keeps this far from the line
    float quayM = 96.0f;         // the port's quay, and how far inland it is paved
    float quayDeepM = 24.0f;
    float quayUpM = 1.6f;        // over the sea
    int mapSize = 512;           // of a visited town with a station, cells a side: room for town and line
    // Trains (Trains.h).
    float speed = 22.0f;         // metres a real second at 1x
    float accel = 0.55f;
    float tileM = 1000.0f;       // how long the line over a tile is taken to be, for the timetable
    float carM = 24.0f;          // buffer to buffer
    int cars = 5;                // with a driving car at both ends
    float carTonnes = 40.0f;
    int passengers = 18;         // of the towns' people on a train that comes to where the player is
    float passengersNearM = 420.0f;  // the player is this near to its stop
    double headwayHours = 3.0;   // a train leaves for each last town this often
    double dwellMinutes = 15.0;  // of the calendar: how long it stands at a stop
    COLONY_API static RailRules read(const DefDatabase& defs);
    float trainM() const { return carM * static_cast<float>(cars); }
    float platformLengthM() const { return trainM() + 16.0f; }
};

struct RailPose {
    float x = 0.0f, y = 0.0f, z = 0.0f;  // on the top of the rails
    float dirX = 1.0f, dirY = 0.0f;      // level, towards the route's end
    float slope = 0.0f;                  // metres up a metre along
};

// How the line lies at a point of a route.
enum RailWay : uint8_t {
    kRailOnGround = 0,
    kRailBridged = 1,  // over water, just clear of it: a cell of it broken and no train runs
    kRailTunnel = 2,   // under the hill: nothing of it is on this map's ground
    kRailHigh = 3,     // on piers high over land or water: one goes about under it
};
// The wall round a tunnel's mouth (VN_RW_Portal): half its width, its height over the rails, and how far past the line's last open
// point the hill begins.
inline constexpr float kRailMouthHalfM = 13.0f;
inline constexpr float kRailMouthHighM = 11.0f;
inline constexpr float kRailMouthM = 1.0f;
inline bool railCarried(uint8_t way) { return way == kRailBridged || way == kRailHigh; }
inline bool railOffGround(uint8_t way) { return way == kRailTunnel || way == kRailHigh; }

// One way trains go through the map. `from` is the side towards the city, `to` the one away from it; -1: the line ends here.
struct RailRoute {
    int from = -1;
    int to = -1;
    std::vector<float> x, y, z;   // the middle of the line, a point every kRailStepM; z the top of the rails
    std::vector<uint8_t> deck;    // RailWay a point: 0 on the ground
    int ownFrom = 0;              // the points no route before this one has: what is laid and drawn for it
    int ownTo = 0;
    float stopAt = -1.0f;         // metres along: where the middle of a standing train is; below 0 it doesn't stop

    float length() const { return x.empty() ? 0.0f : static_cast<float>(x.size() - 1) * kRailStepM; }
    // At `s` metres along, `side` metres to the right of the way to the end (map y grows to the right of x). Past the ends
    // the line goes straight on.
    COLONY_API RailPose at(float s, float side = 0.0f) const;
    // How the line lies there (RailWay); past the ends as at them.
    COLONY_API uint8_t wayAt(float s) const;
    // The place nearest to `s` with open ground under the line for `half` metres either way, `s` itself if there is none.
    COLONY_API float openNear(float s, float half) const;
};

enum class RailGround : uint8_t { None, Bed, Platform, Slope };

// The port's quay: a straight stretch of paved shore the ships lie at. `along` runs with the sea on its left hand (map y down).
struct RailHarbour {
    float x = 0.0f, y = 0.0f;        // the middle of the quay's edge
    float dirX = 1.0f, dirY = 0.0f;  // along the edge; the land lies to the right of it, at (-dirY, dirX)
    float lengthM = 0.0f;            // 0: there is none
    float deepM = 24.0f;             // how far back the paving goes
    float z = 0.0f;                  // the quay's top
    float water = 0.0f;              // the sea's surface

    bool any() const { return lengthM > 0.0f; }
    // Metres along from the middle, and metres inland from the edge.
    void at(float px, float py, float& u, float& v) const {
        u = (px - x) * dirX + (py - y) * dirY;
        v = -(px - x) * dirY + (py - y) * dirX;
    }
};

struct RailLayout {
    std::vector<RailRoute> routes;
    bool station = false;
    bool city = false;
    bool port = false;
    bool viaduct = false;            // carried above the streets: nothing of it is on the ground
    std::vector<std::array<float, 2>> piers;  // on a viaduct: where they stand, x and y (the city keeps those places free)
    std::vector<uint8_t> ground;     // RailGround a ground cell; empty on a viaduct
    int width = 0;
    std::vector<CellPos> bridges;    // cells of water it crosses: each needs its deck, or no train runs
    CellPos town{-1, -1, 0};         // room kept for the town beside the line, its corner; x -1 for none
    int townSize = 0;
    RailHarbour harbour;             // a port has one, where its shore has room

    bool onward = false;             // the next tiles lay their own line where this one ends (one connected world)

    bool any() const { return !routes.empty(); }
    RailGround groundAt(CellPos c) const {
        const size_t i = static_cast<size_t>(c.y) * static_cast<size_t>(width) + static_cast<size_t>(c.x);
        return c.level != 0 || c.x < 0 || c.x >= width || c.y < 0 || i >= ground.size() ? RailGround::None : static_cast<RailGround>(ground[i]);
    }
};

// Plans the line over a map: nothing is changed. `townSize` metres a side are kept free beside it for the town (0: no town).
// `edgeZ` gives the height of the rails where the line leaves the map (one connected world: the next tile asks for the same).
COLONY_API RailLayout planRailway(const Map& map, const WorldSite& site, const RailRules& rules, int townSize,
                                  const std::function<float(float, float)>& edgeZ = {});
// One connected world, where a map is smaller than its tile (the city): the line runs on past the edge to where the next tile's
// begins. `dir` is the side it leaves by, (x, y, z) the place there and (dirX, dirY) the way out of the tile; `ground` the
// height of the land outside. The nearer end of a line that ends here is taken for it. Nothing of the map is changed.
COLONY_API void joinRailway(RailLayout& layout, int dir, float x, float y, float z, float dirX, float dirY,
                            const std::function<float(float, float)>& ground, const RailRules& rules);
// Shapes the ground: embankments, cuttings through rock, the level bed. Before plants and ore are put on the map.
COLONY_API void shapeRailway(Map& map, RailLayout& layout, const RailRules& rules);
// Lays ballast, platforms and bridges on a new map, and clears what grows there. Returns the cells laid.
COLONY_API int layRailway(Map& map, Things& things, Plants& plants, Floors& floors, const RailLayout& layout);

// For other ways planned as the railway is, in the same wide curves and with their own rules (Highway.h). From one side of the map to
// another, clear of a `keepSize` square at `keep` (0: none); `cost` is what it went through. False: no way.
COLONY_API bool railLineAcross(const Map& map, const RailRules& rules, int fromSide, float fromCross, int toSide, float toCross, CellPos keep, int keepSize,
                               bool keepMiddle, RailRoute& out, int64_t& cost, const std::function<float(float, float)>& edgeZ = {});
// From one side to the nearest point of `onto`; without it to the edge of the square, or to the map's middle.
COLONY_API bool railLineTo(const Map& map, const RailRules& rules, int fromSide, float fromCross, CellPos keep, int keepSize, const RailRoute* onto, RailRoute& out, const std::function<float(float, float)>& edgeZ = {});

// Where the roads of a map with a station come to it: behind the platform on the town's side, and at the back of the quay.
COLONY_API std::vector<std::array<float, 2>> railRoadEnds(const RailLayout& layout, const RailRules& rules);

}  // namespace colony
