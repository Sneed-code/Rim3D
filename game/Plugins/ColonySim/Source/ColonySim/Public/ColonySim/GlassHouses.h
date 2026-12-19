#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Events.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class Map;
class Rooms;
class StateHasher;
class Things;
class Windows;

// Glass houses (sneed 2026-12-14, docs/design/glass-houses.md). A glass house is not a building of its own: it is an
// enclosed room on the ground whose walls are mostly glass house walls (`building.glazed`, glass doors count too). The
// room is roofed as any room is, but its roof is glass: the sun reaches the floor (Lights asks skyShare), so plants grow
// in it, while rain, frost, fire from outside and crop blight stay out. A glass house whose panes are all whole and whose
// roof is complete is sealed; a broken pane breaches it until a builder glazes it again.
//
// Glass house walls are windows from the kick panel up (`glazed.sillDm`, Windows), so sight, light and bullets pass the
// glass and the first bullet or blast through a pane breaks it (CombatSystem::breakWindow). The roof's shape is the
// player's choice per house (ThingMark GlassRoof*): a gable, an arch (barrel vault) or a dome. An irrigation unit
// (`building.irrigator`, powered) within reach of a house's wall waters it; irrigated houses grow faster still.

enum class GlassRoofStyle : uint8_t { Gable, Arch, Dome };
COLONY_API const char* glassRoofStyleName(GlassRoofStyle style);

struct COLONY_API GlassHouseNumbers {
    double glazedShare = 0.5;          // share of a room's wall cells that must be glass house walls
    double growthFactor = 1.2;         // plants in a sealed glass house grow this many times as fast
    double irrigatedFactor = 1.25;     // and this much again when an irrigation unit waters the house
    double breachedGrowthFactor = 1.05;  // with broken panes or an unfinished roof
    float skyShare = 0.9f;             // the share of the daylight that reaches the floor through the glass
    float gablePitchDeg = 30.0f;
    float archRiseShare = 0.4f;        // an arch's rise over its span
    float domeRiseShare = 0.5f;        // a dome's rise over its shorter side
    float maxRiseM = 6.0f;
    int checkEverySteps = 30;
    double brokenPaneDamage = 0.2;     // share of a glass wall's hit points a broken pane takes off

    static GlassHouseNumbers read(const DefDatabase& defs);
};

struct GlassHouse {
    int id = 0;               // stable while the house keeps its anchor
    CellRect bounds;          // the room's cells
    CellPos anchor;           // the room's first cell in row order
    int cells = 0;            // floor cells
    int walls = 0;            // wall and door cells round it
    int glazedWalls = 0;      // of which glass house walls and doors
    int brokenPanes = 0;      // glass house walls whose glass is broken
    int openRoof = 0;         // floor cells with no roof yet
    int storeys = 1;          // the glass walls' height in storeys (3 m each), the tallest round it
    bool sealed = false;      // every pane whole and the roof complete
    GlassRoofStyle style = GlassRoofStyle::Gable;
    bool ridgeAlongX = true;  // a gable's ridge or an arch's axis runs along x (the longer side)
    float riseM = 0.0f;       // the roof's height over the wall tops
    Entity irrigator = kNoEntity;  // the running irrigation unit that waters it (the first, if several)
    CellPos hoseWall;         // the wall cell its hose runs to
    int irrigatedCells = 0;   // floor cells the running units can water
    bool irrigated() const { return cells > 0 && irrigatedCells >= cells; }
};

// What a building that is built in stages needs for each (`building.phases`): the frame stage takes `frameShare` of the
// work and needs every material but the glazing ones; the glazing stage needs them all.
struct BuildPhases {
    bool phased = false;
    float frameShare = 1.0f;
    std::vector<DefId> glazing;
};

class COLONY_API GlassHouses {
public:
    GlassHouses(Map& map, Things& things, Rooms& rooms, Windows& windows, const DefDatabase& defs);

    const GlassHouseNumbers& numbers() const { return numbers_; }

    // ---- Defs -----------------------------------------------------------------------------------------------------
    bool isGlazed(DefId def) const;          // a glass house wall (`building.glazed`)
    bool isGlassDoor(DefId def) const;       // a door with glazing phases (counts as glass round a house)
    bool isIrrigator(DefId def) const;
    // The glass wall's kick panel height for sight and cover, decimetres: `glazed.sillDm` on the ground and
    // `glazed.upperSillDm` on upper storeys. 0 for a def that isn't glazed.
    int sillDm(DefId def, int level) const;
    // Above this (decimetres over the wall's foot) bullets hit the frame's top rail; 0 for a def that isn't glazed.
    int lintelDm(DefId def) const;
    const BuildPhases& phases(DefId def) const;

    // The power check for irrigation units (Sim: PowerGrid::running). Without it every unit runs.
    void setRunning(std::function<bool(Entity)> running) { running_ = std::move(running); }
    // Where "glazed" WindowChanged events go when a mended glass wall gets its glass back.
    void setEventLog(std::vector<Event>* events) { events_ = events; }
    // Repair (docs/design/glass-houses.md "Breaking and repair"): a pane that breaks knocks `brokenPaneDamage` of the
    // wall's hit points off, so builders come to repair it as any damaged building (R switches it off); once the wall is
    // whole again it is glazed again. The Sim hands over each step's events from `first` on.
    void noteEvents(const std::vector<Event>& events, size_t first);

    // ---- Each step --------------------------------------------------------------------------------------------------
    // Every `checkEverySteps` steps, and at once when buildings or roofs changed: new glass walls get their window
    // (glass that can break), and the houses, their seals and their irrigation are found again. Returns true if
    // anything a player sees changed.
    bool step(int64_t steps);
    // Finds everything again now.
    void refresh();

    const std::vector<GlassHouse>& houses() const { return houses_; }
    // The house whose floor holds the cell (level 0 only), or null.
    const GlassHouse* houseAt(CellPos c) const;
    // The house a glass wall or door (or a floor cell) belongs to, or null.
    const GlassHouse* houseOfWallOrFloor(CellPos c) const;
    // In a sealed glass house: no fire from outside, no blight, no rain.
    bool sheltered(CellPos c) const;
    bool shelteredAtIndex(size_t cellIndex) const;
    // How much faster plants grow in the cell (1 outside any glass house).
    double growthFactorAtIndex(size_t cellIndex) const;
    // The share of the sky's light on the cell through a glass roof (0 outside any glass house).
    float skyShareAtIndex(size_t cellIndex) const;
    // The roof's height over the wall tops at a map point (metres) for the house; 0 outside its bounds.
    float roofRiseAt(const GlassHouse& house, float x, float y) const;

    // The player's roof shape for the house at (or walled by) `c`. False if there is no house there.
    bool setStyle(CellPos c, GlassRoofStyle style);

    uint64_t changes() const { return changes_; }

    // Saves: the chosen roof shapes by floor cell index (cells of houses that aren't gables).
    std::vector<std::pair<int, uint8_t>> styles() const;
    bool restoreStyles(const std::vector<std::pair<int, uint8_t>>& styles);
    void hashState(StateHasher& h) const;

private:
    struct DefInfo {
        uint8_t glazed = 0;
        uint8_t glassDoor = 0;
        uint8_t sillDm = 0;
        uint8_t upperSillDm = 0;
        uint8_t lintelDm = 0;
        int irrigatorReach = 0;
        int irrigatorCells = 0;
        BuildPhases phases;
    };

    void glazeNewWalls();
    void reglazeMended();
    void findHouses();
    void irrigate();
    bool glassAt(CellPos c) const;  // a glass wall or glass door stands there (finished)
    int storeysAt(CellPos c) const;
    GlassRoofStyle styleOfCell(size_t index) const;

    Map& map_;
    Things& things_;
    Rooms& rooms_;
    Windows& windows_;
    const DefDatabase& defs_;
    GlassHouseNumbers numbers_;
    std::vector<DefInfo> info_;  // by DefId.value
    BuildPhases none_;
    std::function<bool(Entity)> running_;
    std::vector<Event>* events_ = nullptr;
    std::vector<GlassHouse> houses_;
    std::vector<int32_t> houseOfCell_;  // ground cell index -> index into houses_, or -1
    std::vector<uint8_t> style_;        // ground cell index -> GlassRoofStyle the player chose (0 = gable)
    uint64_t seenBuildings_ = ~0ull;
    uint64_t seenRoofs_ = ~0ull;
    int64_t lastCheck_ = -1;
    uint64_t changes_ = 0;
    uint64_t lastHash_ = 0;
    int nextId_ = 1;
};

}  // namespace colony
