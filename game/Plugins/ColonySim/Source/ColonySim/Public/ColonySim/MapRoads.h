#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Grid.h"
#include "ColonySim/World.h"

#include <array>
#include <cstdint>
#include <vector>

namespace colony {

class Floors;
class Map;
class Mineables;
class Plants;
class Things;

struct MapRoadCounts {
    int roads = 0;        // routes laid (one per road edge of the tile)
    int roadCells = 0;    // cells given a road surface (a floor)
    int bridgeCells = 0;  // AncientBridge buildings over water
};

// How a planet's roads differ from the older worlds': they cross the tile's sides where the neighbour's map has them, so a road
// runs on from map to map, and they are cut through rock rather than led to another place on the edge.
struct MapRoadWays {
    std::array<float, 8> cross{};   // WorldSite::roadCross
    Mineables* rock = nullptr;      // what is cut away; null: not a planet's roads
    CellPos town{-1, -1, 0};        // the town they lead to, its corner and size; x -1: they meet near the middle
    int townSize = 0;
    std::vector<std::array<float, 2>> places;  // more places a road leads to from there: a station, a quay, the highway
    RoadKind placeRoad = RoadKind::Stone;      // the least such a road is
};

// Lays the roads of a new map (docs/design/roads-bridges.md): one in from each side of the tile that has a road on
// the world map, all meeting near the middle, routed round rock and steep ground and across water by the shortest
// crossing. A dirt road is packed dirt 3 m wide, a stone road flagstone 4 m, an asphalt road broken asphalt 6 m.
// Where a road crosses water (deep or shallow) an old stone bridge (AncientBridge) spans it at the road's width.
// Plants on the road go. Cells with a building (a ruin's wall) are left alone. Uses its own random stream from
// `seed`. Needs the floor and bridge defs; maps under 256 m get none.
COLONY_API MapRoadCounts placeMapRoads(Map& map, Things& things, Plants& plants, Floors& floors,
                                       const std::array<RoadKind, 8>& roadEdges, uint64_t seed, const MapRoadWays& ways = {});

}  // namespace colony
