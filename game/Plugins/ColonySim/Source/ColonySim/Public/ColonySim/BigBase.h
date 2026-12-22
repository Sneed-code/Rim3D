// The big base (docs/design/big-bases.md): a player's base far bigger than most, put up at once, always the same, for the
// game's `bigbase` smoke test to draw and measure, before and after a change.
#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <vector>

namespace colony {

class Sim;

struct BigBaseSpec {
    CellPos corner{};  // its south-west corner
    int roomsX = 10;
    int roomsY = 10;
    int roomWidth = 7;   // inside, cells; the walls between are shared
    int roomHeight = 5;
};

struct BigBaseCounts {
    int rooms = 0;
    int walls = 0;
    int doors = 0;
    int windows = 0;
    int floors = 0;
    int furniture = 0;
    int lamps = 0;
    int stacks = 0;
};

// Cells the base takes up, walls included.
inline int bigBaseSizeX(const BigBaseSpec& s) { return s.roomsX * (s.roomWidth + 1) + 1; }
inline int bigBaseSizeY(const BigBaseSpec& s) { return s.roomsY * (s.roomHeight + 1) + 1; }

// Builds it on a flat map, finished: walls of four stone kinds, planks and steel, doors, windows in the outer walls, laid
// floors, a lit torch, furniture or machines and some goods in every room. Rooms roofs it by itself as the sim steps.
// Changes the sim directly (a dev setup, not commands); plants in the way are taken out.
COLONY_API BigBaseCounts setUpBigBase(Sim& sim, const BigBaseSpec& spec);

// One change to a wall between two rooms, as in a fight or a rebuild: takes out the wall in a chosen place on odd calls and
// puts it back on even ones. `edit` counts from 0. Returns the cell.
COLONY_API CellPos editBigBase(Sim& sim, const BigBaseSpec& spec, int edit);

}  // namespace colony
