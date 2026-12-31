#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Grid.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

// The layout of a place to explore (docs/design/explore-sites.md): a crashed ship, a bunker, a temple or a hidden lab,
// drawn on a small grid of its own before anything touches the map. A pure function of the kind's def (SiteKinds) and
// a seed. Sites.h finds the ground for it, builds it and runs it.
//
// What every plan promises (checked before it is returned, and by the tests over many seeds): starting from `entrance`,
// every open cell inside can be walked to through doors and gaps, stepping only up, down, left and right and without ever
// having to cross a trap, so nobody is shut in or out and nothing in it is out of reach.

enum class SiteCell : uint8_t {
    Outside,  // not part of the site: the land as it is
    Wall,
    Floor,    // inside a room
    Door,
    Gap,      // open to the sky inside the site: a hole in a wall, a yard, the ground between two halves of a wreck
};

struct SiteRoom {
    CellRect rect;     // its floor, in the plan's cells
    std::string role;  // a key of the kind's `roles`
    int depth = 0;     // steps from the entrance to its nearest floor cell
    Rot4 inward = Rot4::North;  // the way one looks walking in
    int mirrorOf = -1;          // furnished as the mirror image of this room
};

// A building of the site: furniture, machines, wreckage, traps, turrets.
struct SiteProp {
    std::string def;
    std::string stuff;
    CellPos cell;  // the lowest corner of its footprint
    Rot4 rot = Rot4::North;
    int sizeX = 1;  // turned already
    int sizeY = 1;
    bool trap = false;
    bool turret = false;
    bool source = false;  // powers the site's turrets while it stands
    bool overhead = false;  // hangs from the ceiling: one walks under it
    std::string use;        // the quest's own name for it (SitePlanWants): somebody comes to use it
};

struct SiteLootSpot {
    std::string table;  // a LootTables def
    CellPos cell;
};

struct SitePlan {
    std::string kind;
    int width = 0;
    int height = 0;
    std::vector<SiteCell> cells;  // width * height, row by row
    std::string wall;             // what the walls and doors are
    std::string wallStuff;
    std::string door;
    std::string doorStuff;
    std::vector<SiteRoom> rooms;  // by depth, the shallowest first
    std::vector<SiteProp> props;
    std::vector<SiteLootSpot> loot;
    std::vector<CellPos> posts;   // where guards stand, the innermost last
    std::vector<CellPos> clues;   // where something can be read, from the entrance inwards; the last is in the deepest room
    std::vector<CellPos> extra;   // more places to read something, as many as were wanted and found room (SitePlanWants)
    std::vector<CellPos> deep;    // free cells of the deepest room, for what a quest hides there
    CellPos entrance;             // the cell outside the way in
    Rot4 entranceSide = Rot4::South;  // the side of the plan the way in is on
    bool ringOpen = true;         // the land all round must be open too (false: only the entrance, a place dug into rock)

    SiteCell at(int x, int y) const {
        return x < 0 || y < 0 || x >= width || y >= height ? SiteCell::Outside : cells[static_cast<size_t>(y * width + x)];
    }
};

// What a quest wants of the place it asks for, beside what the kind has anyway. A plan drawn without any is the same as
// before there were such things.
struct SitePlanWants {
    // A building that stands against a wall of a room of this role, with clear floor before it. The site has the room only
    // because it is asked for, so its role needn't be in the kind's `sideRooms`.
    struct Use {
        std::string id;
        std::string thing;
        std::string room;
    };
    std::vector<Use> uses;
    int extraClues = 0;
};

// How much floor is kept clear before a thing that is used, in cells.
inline constexpr int kSiteUseClear = 3;

// Empty `rooms` only if the kind's def has no usable layout.
COLONY_API SitePlan makeSitePlan(const DefDatabase& defs, const Def& kind, uint64_t seed, const SitePlanWants& wants = {});

// For every cell of a plan, 1 where the sky is above: one can walk there from outside without a door, so no roof goes over it
// (docs/design/rooms.md: only enclosed rooms are roofed).
COLONY_API std::vector<uint8_t> siteOpenSky(const SitePlan& plan);

// Whether the plan keeps its promise; `why` says what is wrong.
COLONY_API bool sitePlanSound(const SitePlan& plan, std::string& why);

}  // namespace colony
