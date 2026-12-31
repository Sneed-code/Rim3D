#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <array>
#include <cstdint>
#include <map>
#include <unordered_map>
#include <vector>

namespace colony {

class Def;
class DefDatabase;
class Map;

// Solid shapes (sneed 2026-12-10, docs/design/solids.md): every building stands in the world as the shape of its own model,
// not as a whole 1 m cell or as nothing. The model is split into a handful of tight convex pieces (the SolidShapes
// commandlet measures each model, data/defs/Solids/Solids.json); a def with no measured model is built from its drawn parts
// (visual.parts), else a box of its footprint as tall as its fillPercent. Walkers can't walk into a piece that stands
// between their knees and their head; physics in Unreal collides with the same pieces.

// Parts lower than this are stepped over (a rug, a low plinth, a lying lamp); ours: about a stair's two steps.
inline constexpr float kSolidStepOverM = 0.3f;
// Parts that start higher than this off the floor are walked under (an arch, a hanging sign); ours: a tall man's head.
inline constexpr float kSolidHeadroomM = 1.9f;
// A walker's body against solids is this share of its radius between walls (kPawnRadius): a person turns the shoulders
// to slip past furniture (ours, the same as kTrunkBodyRadius against trunks: 0.225 m).
// Vault cover (low PassThroughOnly things parkour carries a body over) is left to parkour only while its real shape is no
// taller than this: a body vaults a waist-high barricade, not a standing lamp.
inline constexpr float kSolidVaultMaxTopM = 1.2f;
inline constexpr float kSolidBodyShare = 0.75f;
// Corners of one piece's outline seen from above.
inline constexpr int kSolidMaxCorners = 24;

// One convex piece in the def's frame: corners as x, y, z triples in metres, facing North (x east, y north), the origin at
// the footprint's centre on the ground the building stands on, z up.
struct SolidHull {
    std::vector<float> xyz;
};
enum class SolidSource : uint8_t { None, Mesh, Parts, Box };
struct SolidShape {
    SolidSource source = SolidSource::None;
    std::vector<SolidHull> hulls;
};

// The solid shape of a Things def (None for a def whose things never stand in the way: not a building, a door, a wall or
// anything else that blocks its whole cells already, a bridge, stairs, a fence (stepped over), a trap (walked onto), a
// floor plan, or `building.solid: false`).
COLONY_API SolidShape solidShapeOf(const DefDatabase& defs, const Def& def);

// A piece as it stands on the map: its outline from above (convex, counter-clockwise, metres) and how high it reaches, in
// metres above the floor of its level.
struct SolidPlate {
    Entity building = kNoEntity;
    uint16_t piece = 0;
    int8_t level = 0;
    uint8_t corners = 0;
    float zMin = 0.0f;
    float zMax = 0.0f;
    float minX = 0.0f;
    float minY = 0.0f;
    float maxX = 0.0f;
    float maxY = 0.0f;
    std::array<float, kSolidMaxCorners> x{};
    std::array<float, kSolidMaxCorners> y{};

    bool blocksWalkers() const { return zMax > kSolidStepOverM && zMin < kSolidHeadroomM; }
};

// The plate over 3D points (`count` x, y, z triples): the convex outline of the points seen from above and their z range.
// False when they span no area (fewer than 3 corners).
COLONY_API bool solidPlateFromPoints(const float* xyz, size_t count, SolidPlate& out);
// The circle at (x, y) of `radius` overlaps the plate's outline (touching does not count).
COLONY_API bool solidCircleOverlaps(const SolidPlate& plate, float x, float y, float radius);
// The two outlines overlap.
COLONY_API bool solidPlatesOverlap(const SolidPlate& a, const SolidPlate& b);
// The plate's outline overlaps the cell's square.
COLONY_API bool solidPlateOverlapsCell(const SolidPlate& plate, int cx, int cy);
// Area (square metres) and centre of the plate's outline.
COLONY_API float solidPlateArea(const SolidPlate& plate, float& cx, float& cy);

// A building knocked over (docs/design/solids.md "Knocked over"): it lies turned about the bottom edge it tipped over, as far
// as it goes before another part of it meets the ground (on its side: 90 degrees). It keeps its cells (nothing else is built
// there) and works again once a pawn stands it up (the Upright order) or moves it (reinstall). Saved.
struct Toppled {
    float nx = 0.0f;  // the way it fell, a unit vector on the map
    float ny = 0.0f;
    float edge = 0.0f;  // the edge it turned about: the line of points p with (p - centre) . n == edge, metres
    float c = 0.0f;     // the turn: its cosine and sine (0 and 1: on its side)
    float s = 1.0f;
    uint64_t step = 0;  // when it fell (the snapshot's toppledAt, for the fall Unreal draws)
};
// A point of the standing building (map metres, z above its floor) where it lies once toppled; (cx, cy) is the centre.
inline void solidToppleTurn(const Toppled& t, float cx, float cy, float& x, float& y, float& z) {
    const float along = (x - cx) * t.nx + (y - cy) * t.ny - t.edge;  // ahead of the edge, metres (behind it: negative)
    const float turned = along * t.c + z * t.s;
    z = z * t.c - along * t.s;
    x += t.nx * (turned - along);
    y += t.ny * (turned - along);
}

// What a cell is like for walkers among the solids (SolidLayer::cellState).
enum class SolidCell : uint8_t { Clear, Partial, Full };

// The map's solids: the plates of every building, by cell. Map owns one; Things keeps it up to date (Things::attachSolid)
// as buildings spawn, despawn, topple and are set upright. Not saved: made again from the buildings when a game loads.
class COLONY_API SolidLayer {
public:
    void resize(int width, int height);
    // Replaces the building's plates (an empty list takes them away), and works out the cells around them again for `map`
    // (also the map's too tight steps between trunks, Map::tightSteps).
    void set(Entity building, std::vector<SolidPlate> plates, Map& map);
    // Takes away the plates of `building` that lie just where one of these does, and gives them; or puts some more to it. Only what is round them is
    // worked out again, so a building of tens of thousands of plates (the big city) can lose one.
    std::vector<SolidPlate> take(Entity building, const std::vector<SolidPlate>& like, Map& map);
    void give(Entity building, const std::vector<SolidPlate>& plates, Map& map);
    void clear(Entity building, Map& map) { set(building, {}, map); }
    // The cell can be walked now or can't any more: a spot beside a plate keeps clear of walls, so the spots around it change.
    void walkableChanged(CellPos c, const Map& map);
    // The building's plates, in piece order; empty when it has none.
    std::vector<SolidPlate> platesOf(Entity building) const;
    bool any(int level) const { return level >= 0 && level < kSolidLevels && perLevel_[static_cast<size_t>(level)] > 0; }

    // The circle at (x, y) of `radius` on `level` overlaps a plate that blocks walkers, not of `ignoreA` or `ignoreB`.
    bool hits(float x, float y, float radius, int level, Entity ignoreA = kNoEntity, Entity ignoreB = kNoEntity) const;
    // The same, leaving out every plate the circle at (fromX, fromY) already overlaps (a body inside walks out).
    bool hitsFrom(float fromX, float fromY, float x, float y, float radius, int level, Entity ignoreA = kNoEntity,
                  Entity ignoreB = kNoEntity) const;
    // The building with the lowest id whose blocking plate the circle overlaps but the circle at (fromX, fromY) didn't;
    // kNoEntity if none.
    Entity firstHitFrom(float fromX, float fromY, float x, float y, float radius, int level, Entity ignoreA = kNoEntity,
                        Entity ignoreB = kNoEntity) const;
    // Moves (x, y) out of every blocking plate the circle overlaps that the circle at (fromX, fromY) didn't (the shortest way
    // out of each, twice over for a corner between two). False when it is still inside one after that.
    bool pushOut(float fromX, float fromY, float& x, float& y, float radius, int level, Entity ignoreA = kNoEntity,
                 Entity ignoreB = kNoEntity) const;
    // Plates (any height) whose outline overlaps the cell, in (building, piece) order. Empty for none.
    const std::vector<int>& platesInCell(CellPos c) const;
    const SolidPlate& plate(int index) const { return plates_[static_cast<size_t>(index)]; }

    // For walkers (docs/design/solids.md "Paths"): Clear with no blocking plate in the cell; Partial when a walker can still
    // stand somewhere in it (walkPoint gives the spot nearest its centre); Full when no walker fits anywhere in it.
    SolidCell cellState(CellPos c) const;
    // The spot in a Partial cell a walker aims for; false for a Clear or Full cell (use the centre).
    bool walkPoint(CellPos c, float& x, float& y) const;
    // Raw states of the ground level (SolidCell values) for the pathfinder; null while none was ever set.
    const uint8_t* groundStates() const { return groundState_.empty() ? nullptr : groundState_.data(); }
    // Counts up on every change.
    uint64_t changes() const { return changes_; }
    size_t plateCount() const { return plates_.size() - free_.size(); }

private:
    static constexpr int kSolidLevels = 8;
    int key(int x, int y, int level) const { return (level * height_ + y) * width_ + x; }
    void refreshCells(int minX, int minY, int maxX, int maxY, int level, const Map& map);
    void addToCells(int index);
    void removeFromCells(int index);

    int width_ = 0;
    int height_ = 0;
    std::vector<SolidPlate> plates_;
    std::vector<int> free_;
    std::map<Entity, std::vector<int>> byBuilding_;
    std::unordered_map<int, std::vector<int>> cells_;
    std::vector<uint8_t> groundState_;
    std::unordered_map<int, uint8_t> upperState_;
    std::unordered_map<int, std::array<float, 2>> walkPoints_;
    std::array<int, kSolidLevels> perLevel_{};
    uint64_t changes_ = 0;
};

}  // namespace colony
