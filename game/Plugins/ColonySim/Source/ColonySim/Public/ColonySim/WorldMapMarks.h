#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/World.h"
#include "ColonySim/WorldRailMap.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;

// What the world map draws over the painted planet (docs/design/home-atlas.md "On the map"): whose land is whose, the roads as
// smooth lines, how each place looks, the names. The game (UWorldScreenSubsystem) and simrun --world draw the same from it.
// All points in tiles across, as WorldRailPoint. Looks only: nothing in the sim reads it.
struct WorldMapInk {
    std::uint8_t r = 214;
    std::uint8_t g = 52;
    std::uint8_t b = 44;
};

struct WorldMapRoad {
    RoadKind kind = RoadKind::Dirt;
    std::vector<WorldRailPoint> line;
};

struct WorldMapBorder {  // one side of a tile where a faction's land ends
    int faction = -1;    // index into WorldMapMarks::factions
    WorldRailPoint a;
    WorldRailPoint b;
};

struct WorldMapPlace {
    int settlement = -1;
    WorldRailPoint at;
    PlaceKind kind = PlaceKind::Town;
    int faction = -1;
    float radius = 0.2f;    // of its marker
    float namedFrom = 0.0f; // its name shows once a tile is this many pixels wide (at 1080 lines)
};

struct WorldMapSign {  // a named road's plate
    std::string text;
    RoadKind kind = RoadKind::Highway;
    WorldRailPoint at;
};

struct WorldMapFaction {
    std::string name;   // defName
    std::string label;
    WorldMapInk ink;
    int tiles = 0;      // of land
    WorldRailPoint at;  // the middle of its largest stretch of land
};

struct WorldMapMarks {
    std::vector<WorldMapFaction> factions;
    std::vector<std::int16_t> owner;       // per tile: whose land, an index into factions; -1 nobody's
    std::vector<WorldMapBorder> borders;
    std::vector<WorldMapRoad> roads;       // the small ones first, so the big ones lie on top
    std::vector<WorldMapPlace> places;     // the biggest first: names are laid in this order
    std::vector<WorldMapSign> signs;
};
COLONY_API WorldMapMarks worldMapMarks(const World& world, const DefDatabase& defs);

// How a road is drawn: its line, the edges under it, and a light middle line for a highway. Widths in tiles.
struct WorldMapRoadLook {
    WorldMapInk edge;
    WorldMapInk fill;
    float width = 0.05f;
    float rim = 0.02f;      // each side
    bool middle = false;
};
COLONY_API WorldMapRoadLook worldMapRoadLook(RoadKind kind);

// Room for names: each asks for a box beside a point; the first spot (under, over, right, left) free of the boxes before it
// gets it. Pixels.
class COLONY_API WorldMapRoom {
public:
    // Takes a box that is there anyway (a marker).
    void block(float x0, float y0, float x1, float y1);
    // Finds room for a w x h name round a marker of half-size `gap` at x, y; its top left in outX, outY. False: none, don't draw it.
    bool place(float x, float y, float gap, float w, float h, float& outX, float& outY);
    // The same for a name that must sit exactly there (its middle at x, y).
    bool placeAt(float x, float y, float w, float h, float& outX, float& outY);

private:
    bool isFree(const std::array<float, 4>& box) const;
    std::vector<std::array<float, 4>> taken_;
};

}  // namespace colony
