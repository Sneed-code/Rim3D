#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"

#include <set>
#include <string>
#include <vector>

namespace colony {

class Map;
class Rng;
class Things;

// Landings from the sky (docs/design/landing-system.md, sneed 2026-12-10: "set up a system for similar landings in the
// future (jump pods etc) so we can re-use the assets"). A `Landings` def says what comes down (`vehicle`, a Things
// building), how the vehicles scatter over the ground (`scatter`) and, for Unreal only, how the descent is filmed and
// drawn (`film`, `entry`, `burn`, `impact`: heights, timings, Niagara systems, sounds). The crash landing's pods are the
// first (`CrashPods`); jump pods, drop pods and cargo pods are more defs of the same kind.
struct COLONY_API SkyLanding {
    std::string name;
    std::string vehicle;     // Things def
    std::string debris;      // Things def that streaks in with them (the ship chunks), may be empty
    float scatterM = 12.0f;  // vehicles land within this many metres of the landing spot
    int gapCells = 2;        // at least this many open cells between two of them
    bool anyTurn = true;     // each faces a random way (else all North)

    // Reads the def; false (with `error`) if it or its vehicle is missing.
    static bool read(const DefDatabase& defs, const std::string& name, SkyLanding& out, std::string& error);
};

struct LandingSpot {
    CellPos origin;  // the footprint's lowest corner
    Rot4 rot = Rot4::North;
};

// Where `count` vehicles of `sizeX` by `sizeY` (as placed facing North) set down round `centre`: scattered at random
// within the kind's radius (the first nearest the middle), each facing its own way, never in a tidy row; every footprint
// and the ring of cells round it open ground with nothing on it, `gapCells` apart, none on a cell in `used` (which gets
// each spot's footprint and gap). Spots that find no room at random take the nearest place in `nearCells` that fits.
// Fewer than `count` spots means there was no room.
COLONY_API std::vector<LandingSpot> scatterLanding(const Map& map, const Things& things, const SkyLanding& kind, int sizeX, int sizeY,
                                                   CellPos centre, int count, Rng& rng, std::set<int>& used,
                                                   const std::vector<CellPos>& nearCells);

// Buildings people walk on and into (sneed 2026-12-10: "i asked the ramp to be walkable"): a def's `walkOn.cells` lists
// its own cells (as placed facing North) that stay open to walk though the building is otherwise solid, and
// `walkOn.floor` [height m, ramp top, ramp foot] how high a pawn stands there: the floor's height up to `ramp top` (metres
// along the footprint from its back), down a straight ramp to the ground at `ramp foot`.
COLONY_API bool walkOnCell(const Def& def, int lx, int ly);
// How far over the ground a pawn at (x, y) stands on such a building's floor or ramp; 0 off them.
COLONY_API float walkLiftAt(const Map& map, const Things& things, const DefDatabase& defs, float x, float y, int level);

}  // namespace colony
