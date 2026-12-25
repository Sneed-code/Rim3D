#pragma once

// Internal: the roads that join every town and the railway of a planet (WorldRoutes.cpp, docs/design/railway.md).

namespace colony {

class Def;
class DefDatabase;
class World;
struct WorldSite;
struct WorldTile;

int worldRoadStepCost(const WorldTile& t);  // World.cpp: what a road costs over a tile, -1: none can go there

// After the settlements and their first roads: joins the towns no road reached yet, then lays the railway from the city.
void layWorldRoutes(World& world, const DefDatabase& defs, const Def& cfg);

// What a tile's map needs to know of them: where each crosses the tile's sides, and which ways the trains go.
void worldRouteSides(const World& world, int tile, WorldSite& site);

}  // namespace colony
