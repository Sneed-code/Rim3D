#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Grid.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace colony {

class Map;
class StateHasher;

using FactionId = uint32_t;

// Danger-aware paths (docs/design/danger-paths.md): one shared, coarse danger map per side, rebuilt every
// kDangerRebuildSteps from the enemy guns that side knows about, so hundreds of fighters can walk round open ground
// under fire for the price of one map per side, never a check per pawn.
//
// The ground is cut into kDangerBlock-metre blocks (level 0 only). A source (an enemy gun, or a few of them standing in
// one block) marks every block within its range whose middle it can see (Cover::lineOfSight, standing eyes at both
// ends) with kDangerPerSource for each gun. Values add up and stop at 255. RimWorld's avoid grid does the same for a
// smart raid: 45 a turret on every cell it sees, and a path pays 8 ticks for every point (Pathfinder::setDangerCost).
inline constexpr int kDangerBlock = 4;           // metres (ours: 16 cells, cheap enough at hundreds of pawns)
inline constexpr int kDangerPerSource = 45;      // RimWorld AvoidGrid: IncrementAvoidGrid(cell, 45) per turret
inline constexpr int kDangerRebuildSteps = 60;   // game seconds between rebuilds (ours: two real seconds at 1x)
inline constexpr float kDangerTicksPerPoint = 8.0f;  // RimWorld PathFinder: avoidGrid[cell] * 8 ticks
inline constexpr float kDangerTicksPerMetre = 13.0f; // RimWorld: 13 ticks for a cardinal step of a 1 m cell

// An enemy gun (or a group in one block) for a rebuild: where the side last saw it, how far it shoots, how many guns.
struct DangerSource {
    float x = 0.0f;
    float y = 0.0f;
    float range = 0.0f;
    uint32_t guns = 1;
};

// The maps as plain values, for saves: per side, the blocks that aren't 0 as (index, value) pairs.
struct DangerSavedMap {
    FactionId faction = 0;
    std::vector<uint32_t> blocks;
    std::vector<uint8_t> values;
};
struct DangerSavedState {
    uint64_t changes = 0;
    std::vector<DangerSavedMap> maps;  // by faction
};

class COLONY_API DangerMaps {
public:
    explicit DangerMaps(Map& map);

    // Replaces `faction`'s map with the ground `sources` can shoot at. Sources in the same block share one sight check.
    // Bumps changeCount() if the map changed.
    void rebuild(FactionId faction, const std::vector<DangerSource>& sources);
    // Forgets a side's map (no enemies known). Bumps changeCount() if it had one.
    void clear(FactionId faction);

    // Danger to `faction`'s pawns in cell `c`: 0 to 255, 0 off level 0 and off the map.
    uint8_t dangerAt(FactionId faction, CellPos c) const;
    // The side's block values, blocksWide() by blocksHigh(), or nullptr when it has no danger anywhere.
    const uint8_t* blocks(FactionId faction) const;
    // The sides that have a map now, lowest first.
    std::vector<FactionId> factions() const;
    int blocksWide() const { return blocksWide_; }
    int blocksHigh() const { return blocksHigh_; }
    // Goes up whenever any map changes: a half-done path search that pays for danger starts again.
    uint64_t changeCount() const { return changes_; }
    // Sight checks done by rebuilds so far (tests, simrun).
    uint64_t sightChecks() const { return sightChecks_; }

    void hashState(StateHasher& h) const;
    DangerSavedState saveState() const;
    bool loadState(const DangerSavedState& state, std::string& error);

private:
    Map& map_;
    int blocksWide_ = 0;
    int blocksHigh_ = 0;
    std::map<FactionId, std::vector<uint8_t>> maps_;  // only sides with some danger
    std::vector<uint8_t> scratch_;
    uint64_t changes_ = 0;
    uint64_t sightChecks_ = 0;
};

}  // namespace colony
