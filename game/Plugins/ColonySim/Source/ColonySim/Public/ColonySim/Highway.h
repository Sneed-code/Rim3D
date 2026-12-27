// The highways of the home world on a tile's map (docs/design/home-atlas.md "Highways"): one wide paved road from side to side,
// in long curves and gentle slopes, over water on its own bridges, past a town with a road into it. Planned like the railway
// (Railway.h) and drawn as a road of the kind "Highway" (Roads.h). A pure function of the map and the site: made again when a
// game loads, so only what is laid (the road, its floors and bridges) is in the save. Every number is ours (Rules/HighwayRules).
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Railway.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;
class Floors;
class Map;
class Plants;
class Roads;
class Things;
struct WorldSite;

struct HighwayRules {
    float widthM = 14.0f;      // the paving, as the road kind's
    float curveM = 110.0f;     // the tightest curve on a big map, metres of radius
    float steepGrade = 0.06f;     // and in hills
    float grade = 0.05f;       // the steepest slope
    float shoulderM = 2.5f;    // level ground each side of the paving
    float clearM = 4.0f;       // no rock or tree nearer to the paving than this
    float bridgeLiftM = 1.5f;  // the deck over the water's surface
    float bankRun = 2.5f;      // a bank goes out this far for every metre up or down
    float townGapM = 14.0f;    // a town keeps this far from the paving
    int mapSize = 512;         // of a visited town on a highway, cells a side: room for town and road
    static HighwayRules read(const DefDatabase& defs);
    RailRules asLine() const;  // for the planner it shares with the railway
};

enum class HighwayGround : uint8_t { None, Paving, Shoulder };

struct HighwayLayout {
    std::vector<RailRoute> lines;    // the first runs through; the others end on it. z is the paving's top
    std::vector<uint8_t> ground;     // HighwayGround a ground cell
    CellPos town{-1, -1, 0};         // room kept for the town beside it, its corner; x -1 for none
    int townSize = 0;
    float joinX = -1.0f;             // where the other roads of the map come to it
    float joinY = -1.0f;

    bool any() const { return !lines.empty(); }
};

// Plans it over a map: nothing is changed. `rail` is the railway there, shaped already, or null: the highway keeps off it,
// crosses it on the level, and stands by the same town. `edgeZ`, in one connected world: how high it leaves the map at a
// point of the edge, so that the next tile's meets it.
COLONY_API HighwayLayout planHighway(const Map& map, const WorldSite& site, const HighwayRules& rules, int townSize, const RailLayout* rail,
                                     const std::function<float(float, float)>& edgeZ = {});
// Shapes the ground under it. After the railway's, before plants and ore are put on the map.
COLONY_API void shapeHighway(Map& map, HighwayLayout& layout, const HighwayRules& rules);
// Lays paving and bridges on a new map and clears what grows there. After the other roads. Returns the cells laid.
COLONY_API int layHighway(Map& map, Things& things, Plants& plants, Floors& floors, Roads& roads, const HighwayLayout& layout, std::string& error);

}  // namespace colony
