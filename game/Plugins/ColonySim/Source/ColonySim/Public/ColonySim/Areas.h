#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace colony {

class StateHasher;

// Allowed areas, as RimWorld's: named sets of cells, and a pawn can be limited to one. A limited pawn takes no
// work whose target is outside its area and hauls only to cells inside it. See docs/design/areas.md.
using AreaId = uint32_t;
inline constexpr AreaId kNoArea = 0;
// The colony's Home (sneed 2026-12-07): every cell within AreaRules homeRadius cells of a building of the colony's (built or
// planned) or a growing zone, on any level, kept up to date by the sim (setHomeRange). A pawn limited to it stays near
// what the colony has. Not one of `areas()`: it can't be painted or deleted. Until the colony has anything it allows
// everywhere.
inline constexpr AreaId kHomeArea = 0xFFFFFFFFu;

struct Area {
    AreaId id = kNoArea;
    std::string name;
    std::vector<CellPos> cells;  // by level, then y, then x
};

// An area and the pawns limited to it, as saved.
struct AreasSaved {
    AreaId nextId = 1;
    std::vector<Area> areas;
    std::vector<std::pair<Entity, AreaId>> assigned;  // by pawn id
    int workHalf = 0;
};

class COLONY_API Areas {
public:
    // A new empty area. A blank name becomes "Area <id>". Ids count 1, 2, 3 and are never used again.
    AreaId create(const std::string& name);
    // Adds the rectangle's cells to the area or takes them off; returns how many cells changed. 0 for an unknown area.
    int paint(AreaId id, const CellRect& rect, bool add);
    // Deletes the area; pawns limited to it are free again. False if there is no such area.
    bool remove(AreaId id);
    // Limits `pawn` to the area, or frees it with kNoArea. False (with `error`) for an unknown area or pawn.
    bool assign(Entity pawn, AreaId id, std::string& error);

    const Area* find(AreaId id) const;
    const std::vector<Area>& areas() const { return areas_; }  // `cells` is empty here: ask cellsIn
    // The area's cells by level, then y, then x.
    std::vector<CellPos> cellsIn(AreaId id) const;
    AreaId areaOf(Entity pawn) const;
    // True if the pawn may work at the cell: it has no area, or the cell is in it.
    bool allows(Entity pawn, CellPos cell) const;
    bool contains(AreaId id, CellPos cell) const;
    // The work square (sneed 2026-12-23): people on foot take work and stroll only within `workHalf` metres of the map's
    // middle each way, so nobody walks across a 1 km map for a berry. 0: the whole map. A pawn given an area painted by
    // the player goes by that area alone, wherever it lies. Vehicles and rail can later ask with a longer reach.
    void setMapSize(int width, int height);
    void setWorkHalf(int half);
    int workHalf() const { return workHalf_; }
    bool inWorkSquare(CellPos cell) const;
    // allows, and the work square: what a pawn choosing its own work or stroll goes by.
    bool allowsWork(Entity pawn, CellPos cell) const;
    // The Home area's cells: `cells` is width * height, nonzero inside (by y, then x, any level).
    void setHomeRange(std::vector<uint8_t> cells, int width, int height);
    bool inHome(CellPos cell) const;
    size_t homeCount() const { return homeCount_; }
    // True if some pawn is limited to Home (the sim only keeps the range up to date then).
    bool anyHome() const;
    // True when the range should be made again now (a pawn was just limited to Home, or a game was loaded).
    bool homeStale() const { return homeStale_; }
    // True once any pawn is limited, so callers can skip the lookup otherwise.
    bool anyAssigned() const { return !assigned_.empty(); }
    uint64_t changeCount() const { return changeCount_; }

    AreasSaved saved() const;
    bool restore(const AreasSaved& saved, std::string& error);
    void hashState(StateHasher& h) const;

private:
    static uint64_t key(CellPos c);
    Area* findMutable(AreaId id);
    const std::set<uint64_t>* cellsOf(AreaId id) const;

    AreaId nextId_ = 1;
    std::vector<Area> areas_;                    // by id
    std::vector<std::set<uint64_t>> members_;    // parallel to areas_, for fast lookup
    std::vector<std::pair<Entity, AreaId>> assigned_;  // by pawn id
    uint64_t changeCount_ = 0;
    std::vector<uint8_t> home_;
    int homeWidth_ = 0;
    int homeHeight_ = 0;
    size_t homeCount_ = 0;
    bool homeStale_ = true;
    int workHalf_ = 0;
    int mapWidth_ = 0;
    int mapHeight_ = 0;
};

}  // namespace colony
