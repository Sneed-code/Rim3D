#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"
#include "ColonySim/Grid.h"
#include "ColonySim/Map.h"
#include "ColonySim/Regions.h"

#include <cstdint>
#include <functional>
#include <span>
#include <utility>
#include <vector>

namespace colony {

class DefDatabase;
class Things;

// Rooms and roofs, as RimWorld's. See docs/design/rooms.md.
//
// A room is the regions (docs/design/regions.md) joined across every border except doors: a
// door is not in any room, it is where two rooms (or a room and the outdoors) meet. A room that
// reaches the map edge, or is huge, is the outdoors. A room that does not is enclosed and gets a
// build-roof area over its cells (sneed 2026-12-06, RimWorld's auto roof area); pawns then build a
// thin roof over every marked cell that has a roof holder (a wall, a door, rock) within the roof support
// radius (docs/design/roofs.md "Roof areas"); a room with a cell left unroofed counts as outdoors. A
// room's role comes from what is in it.
//
// Every level has its own rooms (docs/design/levels.md). On an upper level a room that reaches the
// edge of its floor (a cell beside open air) is outdoors too, like one that reaches the map edge.
// A cell under an upper floor has that floor for a roof, so Rooms never puts a thin roof there.

using RoomId = uint32_t;
inline constexpr RoomId kNoRoom = 0xFFFFFFFFu;

enum class RoomRole : uint8_t { None, Bedroom, Barracks, Kitchen, DiningRoom };

COLONY_API const char* roomRoleName(RoomRole role);

// The numbers in the RoomRules def (with these values when the def is missing).
// A cell's mark in the roof areas (RimWorld's "Build roof" and "No roof" areas): pawns build a roof over
// a Build cell where one can stand, and take the built roof off a Remove cell. Never both.
enum class RoofMark : uint8_t { None, Build, Remove };

struct COLONY_API RoomNumbers {
    struct RoleRule {
        RoomRole role = RoomRole::None;
        int minBeds = 0;
        int minTables = 0;
        int minChairs = 0;
        int minStoves = 0;
    };

    float roofSupportRadius = 6.9f;  // metres from a roof holder that a roof can span
    // Cells a ceiling (upper floor) reaches out from a holder on the level below, in a square (sneed 2026-12-07: a column
    // holds 6 cells up, down and to the sides). Ours: RimWorld has no ceilings.
    int ceilingSupportCells = 6;
    // Structural support, game-wide (sneed 2026-12-13: "no floating structures ... generous but with limits"): a wall,
    // column or door upstairs must stand on another one, or hang off its own level's ones no further than this many
    // cells along a chain of them (a lintel over a hole, a short cantilever). Each cell it hangs out also takes one off
    // how far the ceiling it holds reaches. Ours.
    int structureSpanCells = 5;
    int hugeRoomCells = 2000;        // a bigger room is the outdoors and is never roofed
    // Work to build or take off one roof cell, in ConstructionRules buildWorkPerSecond units (RimWorld's 1.7 x
    // construction speed a tick): RimWorld's 65 ticks (JobDriver_AffectRoof) x 1.44 game seconds a tick.
    double roofWork = 93.6;
    int roofCellsPerBuild = 9;       // a build also roofs the marked cells round it, 9 in all (RimWorld's)
    std::vector<RoleRule> roles;     // in priority order: the first whose minimums are met

    static RoomNumbers read(const DefDatabase& defs);
};

struct Room {
    RoomId id = kNoRoom;
    int cellCount = 0;
    int regionCount = 0;
    CellRect bounds;     // smallest rectangle round the room's cells
    CellPos anchor;      // the room's first cell in row order, one of the room's cells
    bool touchesEdge = false;
    bool huge = false;
    bool openToAir = false;  // on an upper level: a cell beside one with no floor

    // Cells with no roof. An outdoor room that was not looked at has them all.
    int openRoofCount = 0;
    RoomRole role = RoomRole::None;
    // Buildings in the room, each counted once however many cells it covers.
    int beds = 0;
    int tables = 0;
    int chairs = 0;
    int stoves = 0;
    uint32_t firstCell = 0;  // into Rooms::cellsOf; only enclosed rooms list their cells
    uint32_t listedCells = 0;

    bool enclosed() const { return !touchesEdge && !huge && !openToAir; }
    // Under the open sky: reaches the map edge or open air, is huge, or has a cell with no roof.
    bool outdoors() const { return !enclosed() || openRoofCount > 0; }
};

class COLONY_API Rooms {
public:
    Rooms(Map& map, Things& things, const DefDatabase& defs);

    const RoomNumbers& numbers() const { return numbers_; }

    // Rebuilds rooms, roofs and roles if a cell's passage or any building changed since the last
    // call. Cheap when nothing changed. The sim calls it at the end of every step; the queries
    // below that are not const do it first.
    void update();

    // The room a walkable cell is in; kNoRoom for a door, a wall or a cell with no region.
    RoomId roomAt(CellPos c);
    const Room* roomOf(CellPos c);
    // Every room, the outdoors (edge and huge ones) included, in id order. Ids are good
    // until the next change, like region ids.
    const std::vector<Room>& rooms() const { return rooms_; }
    const Room& room(RoomId id) const { return rooms_[id]; }
    // The cells of a room that lists them, in region and row order.
    std::span<const CellPos> cellsOf(const Room& room) const;
    // The distinct rooms on the sides of a door cell, in id order (a closed door between a room
    // and the outdoors gives both).
    std::vector<RoomId> roomsBesideDoor(CellPos door);

    // The room a cell was in at the last update, without updating (for drawing); kNoRoom if none.
    RoomId roomAtLast(CellPos c) const;

    // Role of the room a cell is in; None for a cell with no room.
    RoomRole roleAt(CellPos c);
    // Under a roof and not in an outdoor room. A cell with no room (a door, a wall) is indoors if it
    // has a roof.
    bool indoors(CellPos c);

    // True if a roof over the cell could be held up: rock (on the ground) or a building that holds
    // roofs (a wall, a column) within the roof support radius, on the cell's own level. An upper
    // floor needs this of the cell under it (docs/design/levels.md).
    bool roofSupported(CellPos c) const;
    // A ceiling (upper floor) over the cell `below` is held up: a holder on that level within `ceilingSupportCells` in a
    // square round it (sneed 2026-12-07); one whose def has `building.ceilingReach` (a hangar's posts and trusses) carries
    // that far instead. With `planned`, a wall, column or door still only planned or framed counts too (so a ceiling can be
    // planned with its walls); `plannedHolderAt` gives the def of the one at a cell, none where there is none.
    bool ceilingSupported(CellPos below, const std::function<DefId(CellPos)>* plannedHolderAt = nullptr) const;
    // Rock, or a finished building that holds roofs (a wall, a column, a door).
    bool roofHolderAt(CellPos c) const;
    // How far a holder hangs (docs/design/structure-support.md): 0 on the ground or over a holder that is itself held,
    // else one more than its nearest held neighbour on its own level (4-way); kNoSpan for no holder or none reached.
    static constexpr int kNoSpan = 1 << 20;
    int holderSpan(CellPos c) const;
    // Holders upstairs that hang further than structureSpanCells: they fall (RoofCollapse). By level, then row.
    std::vector<CellPos> unsupportedStructures() const;
    // The span a holder planned (or framed) at `c` would have once built, with the holders standing now.
    int plannedSpan(CellPos c) const;

    // The cells with a thin roof, by level then cell index, and how many times that set has changed.
    const std::vector<CellPos>& thinRoofCells() const { return thinCells_; }
    uint64_t roofChanges() const { return roofChanges_; }

    // Cells whose thin roof went when its last holder (a wall, a column) in reach was lost, since the
    // last call (M3: RoofCollapse drops them and hurts what is under them). A roof that only came off
    // because its room was opened, with a holder still in reach, does not count. In cell order.
    std::vector<CellPos> takeUnsupportedRoofs();
    // Puts back what takeUnsupportedRoofs would have said, for a loaded save.
    void restoreUnsupportedRoofs(std::vector<CellPos> cells) { unsupported_ = std::move(cells); }
    const std::vector<CellPos>& unsupportedRoofs() const { return unsupported_; }
    // Puts back the thin roofs of a loaded save (cells in `thinRoofCells` order), before the first
    // update: since M3 a roof stays while a holder is in reach, so it is no longer worked out from the
    // walls alone. False, and nothing changed, if a cell is off the map.
    bool restoreThinRoofs(const std::vector<CellPos>& cells);

    // What is left of a ruin's roof (map generation): a thin roof over each cell that has none and can hold one up.
    // Returns the cells roofed.
    int addThinRoofs(const std::vector<CellPos>& cells);

    // The wind took these thin roofs off (docs/design/cyclone.md). Their roof area stays, so builders put them back.
    void blowOff(const std::vector<CellPos>& cells);

    // ---- Roof areas (docs/design/roofs.md "Roof areas") --------------------------------------
    // Marks the rectangle's cells (None takes the marks off). Returns the cells that changed.
    int paintRoofArea(CellRect rect, RoofMark mark);
    RoofMark roofMark(CellPos c) const;
    // Every marked cell by key (level, then cell index), and how many times the marks have changed.
    const std::vector<std::pair<uint64_t, RoofMark>>& roofMarks() const { return marks_; }
    uint64_t roofAreaChanges() const { return roofAreaChanges_; }
    CellPos cellOfRoofKey(uint64_t key) const;
    // Cells a pawn could build a roof over or take one off now, in key order: a Build cell with no roof that
    // a holder reaches, next to a holder or a roof; a Remove cell with a built roof.
    const std::vector<CellPos>& roofWork() const { return roofWork_; }
    // Whether a roof job on the cell is still wanted, and which: true to build, false to take off.
    bool roofWorkWanted(CellPos c, bool& build) const;
    // Does the work: builds the roof over the cell (and up to roofCellsPerBuild - 1 marked cells round it that
    // could be roofed) or takes the built roof off it. Returns the cells changed.
    int affectRoof(CellPos c);
    // Puts back a loaded save's marks (key order). False if a key is off the map.
    bool restoreRoofMarks(const std::vector<std::pair<uint64_t, RoofMark>>& marks);
    // Enclosed rooms are roofed at once on the first update (a new game's map, its scenario's buildings and other
    // maps come roofed; a loaded save keeps what it had), after that by pawns. True roofs every new room at once
    // (tests about other things).
    void setInstantRoofs(bool instant) { instantRoofs_ = instant; }
    // The map is the inside of a ship (ShipDeck.h): its ceilings are the hull's, up at once and held by nothing one could knock down.
    void setHull(bool hull) {
        hull_ = hull;
        instantRoofs_ = hull || instantRoofs_;
    }
    // Roofs every enclosed room at once now (a town stamped on the map comes built and roofed), then goes back
    // to pawn-built roofs. Only for a moment like that: it rebuilds the rooms twice.
    void roofAllNow() {
        const bool was = instantRoofs_;
        instantRoofs_ = true;
        update();
        // And once more the usual way, so its roof areas are what a loaded save rebuilds.
        const bool once = roofedOnce_;
        instantRoofs_ = false;
        roofedOnce_ = true;
        built_ = false;
        update();
        instantRoofs_ = was;
        roofedOnce_ = once;
    }
    // The sim's first step is over: from now on pawns build the roofs.
    void settleRoofs() { roofedOnce_ = true; }

    uint64_t rebuilds() const { return rebuilds_; }

    // Who a pawn's partner (spouse or lover) is, for the couple's-bedroom rule: a room whose beds all
    // belong to one couple is their bedroom, not a barracks (RimWorld). Unset, every room with two beds
    // or more is a barracks.
    void setPartnerOf(std::function<Entity(Entity)> partnerOf) { partnerOf_ = std::move(partnerOf); }
    // Lovers or spouses of each other: a harem's beds in one room (one man and his women) make a bedroom too.
    void setMatesOf(std::function<bool(Entity, Entity)> matesOf) { matesOf_ = std::move(matesOf); }
    // Looks for a change in who owns the beds or who is whose partner, and marks the roles for a fresh
    // look at the next update if there was one. The sim calls it once a step, before update.
    void noteBedOwners();

private:
    void rebuild();
    void roof();
    void scanContents();
    void levelRooms();
    uint64_t roofKey(CellPos c) const;
    bool roofBuildable(CellPos c) const;
    void setRoofMark(CellPos c, RoofMark mark, bool& changed);
    void refreshRoofWork();
    void putThinRoof(CellPos c);
    bool roomsCoupleOwnsBeds(const std::vector<Entity>& beds) const;

    Map& map_;
    Things& things_;
    RoomNumbers numbers_;
    std::vector<uint8_t> isBed_, isTable_, isChair_, isStove_, holdsRoof_;  // per def id
    std::vector<uint8_t> ceilingReach_;  // per def id: cells a ceiling reaches from it, 0 for what holds none
    int farthestReach_ = 0;              // the largest of them
    std::vector<std::pair<int, int>> supportOffsets_;  // within the support radius, nearest first
    void refreshSpans() const;
    mutable std::vector<std::pair<uint64_t, int>> spans_;  // (cell key, span) of holders upstairs, sorted by key
    mutable uint64_t spanStamp_ = ~uint64_t{0};

    bool built_ = false;
    uint64_t regionChanges_ = 0;
    uint64_t buildingChanges_ = 0;
    uint64_t rebuilds_ = 0;
    std::function<Entity(Entity)> partnerOf_;
    std::function<bool(Entity, Entity)> matesOf_;
    uint64_t ownerSignature_ = 0;
    bool ownersChanged_ = false;
    uint64_t roofChanges_ = 0;
    std::vector<Room> rooms_;
    std::vector<RoomId> roomOfRegion_;  // by region id
    std::vector<RegionId> roomRegions_;  // every room's regions, room after room
    std::vector<uint32_t> firstRegion_;  // per room, into roomRegions_ (rooms_.size() + 1 entries)
    std::vector<CellPos> cells_;
    std::vector<CellPos> thinCells_;
    std::vector<std::pair<uint64_t, RoofMark>> marks_;  // the roof areas, by key
    uint64_t roofAreaChanges_ = 0;
    std::vector<CellPos> roofWork_;
    bool instantRoofs_ = false;
    bool hull_ = false;
    bool roofedOnce_ = false;
    std::vector<CellPos> unsupported_;  // thin roofs that lost their support, until RoofCollapse takes them
};

}  // namespace colony
