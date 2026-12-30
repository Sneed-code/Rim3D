#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Map.h"

#include <cstdint>
#include <vector>

namespace colony {

// Smooth movement (task S4, docs/design/movement.md): how fast a pawn walks over ground, how a
// cell path is straightened into long lines, and how pawns steer around each other.

// How wide a pawn is when it must fit between walls, in metres.
inline constexpr float kPawnRadius = 0.3f;

// ---- Ground speed ----------------------------------------------------------------------------

// RimWorld's path cost of the ground, in the units of its wiki: every point slows the walk by
// 7.7% (`1 / (1 + cost * 0.077)`). Soil 2 and sand 4 give the wiki's 87% and 76%. These move into
// the Terrain defs (`pathCost`, data/defs/Terrain) when the map reads terrain from data.
COLONY_API float terrainPathCost(Terrain t);
// Share of a pawn's `moveSpeed` it keeps on this ground: 0.87 on soil, 0.76 on sand.
COLONY_API float terrainSpeedFactor(Terrain t);
// Share of its speed a pawn keeps walking along a slope (rise over run, up is positive): Tobler's
// hiking function scaled to 1 on flat ground. A little faster on a gentle downhill, slower on the
// steep and on any uphill. Slopes beyond +-0.5 count as +-0.5.
COLONY_API float slopeSpeedFactor(float slope);
// Share of its speed a pawn of `bodyHeightM` keeps on the ground at (x, y) metres, slope aside: the
// terrain's cost, or in water its depth against the body (docs/design/water.md, Water.h).
COLONY_API float groundSpeedFactor(const Map& map, float x, float y, float bodyHeightM = 1.8f, int level = 0);
// Speed factor (ground, water and slope) for a pawn at (x, y) metres heading along the unit vector
// (dirX, dirY). Slope is measured over the metre around the pawn; a swimmer ignores it. `bodyHeightM`
// decides how deep the water is for it (1.8 m: the average man).
COLONY_API float walkSpeedFactor(const Map& map, float x, float y, float dirX, float dirY, float bodyHeightM = 1.8f,
                                 int level = 0);
// Share of its speed left by uneven ground under a walker's feet, slope ahead aside: bumps, hollows and ground that falls away
// to one side, over a step of its own (0.35 m for a man). 1 on an even slope or floor, never under kFootingLeast. The drawn feet
// take shorter, higher steps by the same measure (LegGait::roughness). Added on top of walkSpeedFactor as a body moves; paths
// are planned without it.
inline constexpr float kFootingLeast = 0.7f;
COLONY_API float footingSpeedFactor(const Map& map, float x, float y, float dirX, float dirY, float bodyHeightM = 1.8f, int level = 0);
// Effort of walking the straight line: its metres divided by the speed factor, summed along it.
// Divide by a pawn's `moveSpeed` for game seconds.
COLONY_API float walkEffort(const Map& map, float x0, float y0, float x1, float y1);

// ---- Straight lines --------------------------------------------------------------------------

// True when a pawn of `radius` can stand with its centre at (x, y): every cell it overlaps is
// walkable, and no building's solid shape is in its way (docs/design/solids.md; against solids the body is
// kSolidBodyShare of `radius`).
COLONY_API bool pawnFitsAt(const Map& map, float x, float y, float radius, int level = 0);
// The cells alone (pawnFitsAt without the solids).
COLONY_API bool pawnFitsCells(const Map& map, float x, float y, float radius, int level = 0);
// The solids alone, for a walker moving from (fromX, fromY) to (x, y): true when the body there overlaps no solid it didn't
// already overlap where it was (a body inside a bed or knocked into a table walks out), leaving out the solids of
// `ignoreA` and `ignoreB` (what its walk is for: the bed it lies down in, the furniture it climbs over on its route).
COLONY_API bool solidsClearFrom(const Map& map, float fromX, float fromY, float x, float y, float radius, int level = 0,
                                Entity ignoreA = kNoEntity, Entity ignoreB = kNoEntity);
// True when a pawn can walk the straight line from (x0, y0) to (x1, y1) without touching a cell
// it can't walk. The start itself isn't tested (a pawn already hugging a wall may leave it).
// `solids` false tests the cells alone.
COLONY_API bool straightWalkIsClear(const Map& map, float x0, float y0, float x1, float y1, float radius, int level = 0,
                                    bool solids = true);

// ---- Tree trunks -----------------------------------------------------------------------------
// Trunks are solid posts (Map::trunkAt, docs/design/structure-damage.md "Trees in the way"): walkers steer round them.

// How wide a walker is against tree trunks, metres (ours): narrower than between walls (kPawnRadius), because a person
// turns the shoulders to slip between two trees; so a forest a person could get through doesn't stop a pawn.
inline constexpr float kTrunkBodyRadius = 0.22f;
// Room a walker keeps between its body and a trunk, metres, on top of touching (kTrunkBodyRadius plus the trunk's radius).
inline constexpr float kTrunkMargin = 0.05f;
// True when a pawn of `radius` walking the straight line from (x0, y0) to (x1, y1) on `level` passes every trunk on the
// way with `radius` plus the trunk's radius to spare. A trunk the start is already inside is left out (walking out).
COLONY_API bool trunksClearOfLine(const Map& map, float x0, float y0, float x1, float y1, float radius, int level = 0);
// True when a body of `radius` with its centre at (x, y) on `level` is clear of every trunk (touching is allowed).
COLONY_API bool clearOfTrunks(const Map& map, float x, float y, float radius, int level = 0);
// The point a walker aims for in a cell: its centre, or where the centre is too close to a trunk for a pawn to stand
// there, the nearest point of the cell that leaves the pawn room beside the trunk.
COLONY_API void cellWalkPoint(const Map& map, CellPos c, float& x, float& y);

// Works out again which steps out of the ground cells from (x0, y0) to (x1, y1) (clamped to the map) are too tight for a
// walker: the line between the two cells' walk points doesn't pass the trunks with kTrunkBodyRadius to spare
// (Map::tightSteps). A trunk that changes alters the steps of the cells up to 2 away; Plants calls this for them.
COLONY_API void refreshTrunkSteps(Map& map, int x0, int y0, int x1, int y1);

// Straightens a cell path: drops every cell the pawn can skip by walking straight to a later one
// where the ground allows (clear of walls and tree trunks for a pawn's width, and not slower than the cells it
// replaces over mud or hills). The walk goes through each kept cell's cellWalkPoint. `path` runs from the cell after the start to the goal, as the
// pathfinder returns it, and so does the result, a subset of its cells. The walk starts at
// (startX, startY) in metres, on `startLevel` (-1: the level of the path's first cell). A path that
// climbs stairs or a ladder keeps the cells at both ends of every climb.
COLONY_API void smoothPath(const Map& map, float startX, float startY, std::vector<CellPos>& path, int startLevel = -1);

}  // namespace colony
