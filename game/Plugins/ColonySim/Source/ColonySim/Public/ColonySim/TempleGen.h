#pragma once

#include "ColonySim/Api.h"

#include <cstdint>
#include <string>

namespace colony {

// The great temple under the hill (docs/design/great-temple.md): one very big place, laid out anew for every game by rules, on a map of
// its own (ShipDeck.h, which stamps it). A pure function of its seed: the same game always has the same temple, so nothing of the
// walls is saved. NEVER change what a seed gives once somebody has a save with it.
//
// The way through never changes: porch, great hall, round hall under the open eye, two seals in the wings, down the stair, the
// tombs, the hall of the last guardian, the break where the stone ends, the white room, and from there straight back to the hall.
// Everything on the way does: how long the hall is, which side things lie on, what the side rooms are, the maze of tombs, where the seals
// are, what stands where.
//
// The text is a deck plan like data/ships/*.json, with `gates`, `uses`, `traps`, `clues` and `guards` besides, in metres on the map.

// How many metres each way its map is.
inline constexpr int kTempleMapSize = 208;

COLONY_API std::string templePlanText(uint64_t seed);

// Whether such a plan can be finished: with the gates shut, every seal of a gate can be walked to before that gate, and nothing lies out of
// reach once all are open. `why` says what is wrong.
COLONY_API bool templePlanSound(const std::string& plan, std::string& why);

}  // namespace colony
