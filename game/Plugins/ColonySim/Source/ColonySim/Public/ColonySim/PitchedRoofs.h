#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"
#include "ColonySim/RoofShell.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class Construction;
class Map;
class StateHasher;
class Things;

// Pitched roofs (sneed 2026-12-07, docs/design/pitched-roofs.md): a slanted roof of wood shingles or terracotta tiles
// built on a ceiling (an upper floor, so never on the ground level). Dragged out like a floor; every cell is its own
// roof tile (a building: built, damaged and repaired on its own, and clicked on its own), and touching tiles of one
// kind on one level make one roof whose slope follows the whole roof's shape (RoofPlan, RoofShell.h): a gable's ridge
// runs along its longer side, an L or T gets a gable for each wing, a very irregular shape a hipped roof, and a lean-to
// slopes the way it was turned. Cosmetic, but sacrificial: shells that land on it burst on the roof.
//
// - **Collapse**: when 51% of the ceiling cells under a roof are gone, the whole roof falls.
// - **Gaps** are planned again (blown-out tiles, and the ceiling under them first) while repair is on for the roof:
//   R on any of its tiles switches it off for the whole roof (the building's NoRepair). Taking a tile down or
//   cancelling its plan takes the cell out of the roof.

enum class RoofStyle : uint8_t { Gable, Shed };

struct COLONY_API PitchedRoof {
    int id = 0;
    CellRect rect;               // the roof's bounding box; rect.level is the ceiling's level the tiles stand on
    std::vector<uint8_t> want;   // per cell of rect (row by row): 1 if a tile belongs there
    DefId def;                   // the roof tile def (its building.pitchedRoof gives the style)
    DefId stuff;                 // what gaps are rebuilt of
    Rot4 rot = Rot4::North;      // a lean-to's high side
    bool repair = true;          // gaps are planned again (no tile has NoRepair)

    bool wants(CellPos c) const;
    int wanted() const;
};

// The slope over one cell: heights in metres above the ceiling's top at the cell's two edges along the slope.
struct PitchedRoofShape {
    bool valid = false;
    bool slopeAlongX = false;  // the height changes with x (the ridge runs along y), else with y
    float rise = 0.0f;         // the roof's highest point over the ceiling
    float h0 = 0.0f;           // at the cell's low-coordinate edge along the slope
    float h1 = 0.0f;           // at its high-coordinate edge
    bool peak = false;         // the ridge runs through the middle of the cell (an odd width): it rises to `rise` there
    bool gableLow = false;     // the roof's end walls (gables) are at the cell's low/high edge across the slope
    bool gableHigh = false;
    RoofStyle style = RoofStyle::Gable;
};

struct PitchedRoofNumbers {
    float gablePitchDeg = 35.0f;
    float shedPitchDeg = 18.0f;
    float maxRiseM = 3.0f;
    float collapseShare = 0.51f;
    int checkEverySteps = 15;
};

struct PitchedRoofSaved {
    int id = 0;
    CellRect rect;
    std::string want;  // '0'/'1' per cell
    std::string def;
    std::string stuff;
    uint8_t rot = 0;
    bool repair = true;
};

class COLONY_API PitchedRoofs {
public:
    PitchedRoofs(Map& map, Things& things, Construction& construction, const DefDatabase& defs, std::vector<Event>& events);

    const PitchedRoofNumbers& numbers() const { return numbers_; }
    // The def is a roof tile, and its style.
    bool isRoofTile(DefId def) const;
    RoofStyle styleOf(DefId def) const;
    // What stands on the slope in a tile's place (`building.pitchedRoofOf`: a roof solar panel, a roof vent of the pre-made
    // buildings): it covers its cells like the roof tile it names, which comes back there if it is lost.
    bool isRoofFitting(DefId def) const;
    // How high the roof over (x, y) stands above its ceiling, m; 0 where there is none on `level`.
    float surfaceAt(float x, float y, int level) const;

    // Why a roof tile can't go on the cell (no ceiling there), or empty.
    std::string whyNotPlace(CellPos c) const;
    // Construction calls these: a tile planned (joins or makes a roof), cancelled or taken down (leaves it).
    void noteTile(CellPos c, DefId def, DefId stuff, Rot4 rot);
    void forget(CellPos c);

    // Collapse and gap repair, every `checkEverySteps`.
    void step(int64_t now);

    const std::vector<PitchedRoof>& roofs() const { return roofs_; }
    const PitchedRoof* roofAt(CellPos c) const;
    PitchedRoofShape shapeAt(CellPos c) const;
    // What the roof is drawn from (buildPitchedRoof): its cells, the walls below and beside it, the tiles that are missing.
    RoofPitchedInput shellOf(const PitchedRoof& roof) const;
    // A wall, door or column that carries a ceiling stands on the cell.
    bool wallAt(CellPos c) const;
    // A built roof tile over (x, y) on `fromLevel` or above: its level and the roof's surface height there (metres
    // above sea level). Shells burst on it.
    bool coverAt(float x, float y, int fromLevel, int& level, float& z) const;
    // Goes up whenever a roof is made, changed or falls (Unreal redraws).
    uint64_t changes() const { return changes_; }
    uint64_t collapses() const { return collapses_; }

    std::vector<PitchedRoofSaved> state() const;
    bool restore(const std::vector<PitchedRoofSaved>& saved);
    void hashState(StateHasher& h) const;

private:
    void collapse(size_t index);
    void mergeInto(PitchedRoof& into, const PitchedRoof& from);
    RoofPitch pitchOf(const PitchedRoof& roof) const;
    const RoofPlan& planOf(size_t index) const;

    Map& map_;
    Things& things_;
    Construction& construction_;
    const DefDatabase& defs_;
    std::vector<Event>& events_;
    PitchedRoofNumbers numbers_;
    DefId tileOf(DefId def) const;    // the roof tile a fitting stands for; any other def itself
    std::vector<uint8_t> tileStyle_;  // per def id: 0 none, 1 gable, 2 shed
    std::vector<DefId> fittingOf_;    // per def id: the roof tile a fitting covers for, else none
    DefId upperFloorDef_;
    DefId woodDef_;
    std::vector<PitchedRoof> roofs_;
    int nextId_ = 1;
    uint64_t changes_ = 0;
    uint64_t collapses_ = 0;
    // How each roof rises, worked out when first asked for after a change (by index into roofs_).
    mutable std::vector<RoofPlan> plans_;
    mutable std::vector<uint8_t> planned_;
    mutable uint64_t plansAt_ = 0;
};

}  // namespace colony
