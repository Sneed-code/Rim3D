#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Skyhull.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class DefDatabase;
class Sim;

// A skyhull's load (docs/design/skyhull.md "The load"): everything that stands, lies or lives on its deck, taken off a
// map into one block of bytes, written as a save writes it, and put down on another map (or another spot of the same
// one). While it flies nothing of it is on any map, so no other system has to know about buildings in the air, and a
// save made in flight keeps the block as it is.

// Takes the ground cells `cells` (sorted indices), every level over them, and `pawns` off the map. Buildings must stand
// on these cells whole. What is not in `pawns` and lives has to be off the hull already. With `keepPawns` the colony's
// own people stay behind as `AwayPawn` places with the tile `awayTile`.
COLONY_API bool packHull(Sim& from, const std::vector<int>& cells, const std::vector<Entity>& pawns, bool keepPawns, int awayTile,
                         std::vector<uint8_t>& cargo, std::string& error);

// Puts the load down (dx, dy) cells from where it was picked up. The cells must be clear (SkyhullSystem::canLand, and
// plants, items and people out of the way). `into` gives an empty entity to fill for an old id (an `AwayPawn` place), or
// kNoEntity. `ids` gets (old, new) of every thing, sorted.
COLONY_API bool unpackHull(Sim& to, const std::vector<uint8_t>& cargo, int dx, int dy, const std::function<Entity(Entity)>& into,
                           std::vector<std::pair<Entity, Entity>>& ids, std::string& error);

// What a load looks like, for drawing it in the air: metres from the corner (cornerX, cornerY).
COLONY_API std::vector<SkyhullPiece> hullPieces(const std::vector<uint8_t>& cargo, const DefDatabase& defs, int cornerX, int cornerY);

}  // namespace colony
