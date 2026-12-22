#pragma once

// Shop row tenements built from the Shop Row kit (sneed 2026-12-20, docs/design/shop-row.md).
//
// A seeded shape grammar lays a row of run-down sprawl-city shophouses out of small snap-together pieces (1 m wall
// cells, 3 m storeys, attachments on the wall faces, roof clutter, street clutter). The same seed and lot always give
// the same pieces in the same order, so a map stores only the seed, the lots and the damage (piece index and its hit
// points); loading lays the row again and puts the damage back.
//
// Passes, each on its own random stream so a change to one pass never reshuffles the others:
//   1. mass:    width, depth, storeys, top-floor setback, corner or party sides
//   2. facade:  ground floor (stair door, shops of 2-4 cells), upper-floor window rhythm (columns line up storey on
//               storey), back and side facades
//   3. trim:    sills, grilles, string courses, parapets and corners, gutters and downpipes, balconies
//   4. clutter: AC units, signs, cables, pipes, meter banks, roof tanks, huts and aerials, street props
//   5. wear:    grime per building, variant choice (worse looks on dirtier buildings), bricked-up windows, colours
//
// Coordinates are building-local metres: x along the street front (0 at the building's left end), y into the
// building (the street face is y = 0 side; the street is y < 0), z up (0 the ground). Pieces are modelled facing -Y;
// a piece's yaw (quarter turns) turns it to face its side of the building.

#include <cstdint>
#include <string>
#include <vector>

#include "ColonySim/Api.h"

namespace colony {
namespace shoprow {

// Every piece of the kit (docs/design/shop-row.md lists their models and Astra jobs SR_1 to SR_6).
enum class Part : uint8_t {
    Wall = 0,       // SR_Wall_A/B/C          1 m x 3 m rendered block wall cell
    Window,         // SR_Window_A/B/C        wall cell with a 0.75 m window (C bricked up)
    Corner,         // SR_Corner_A/B          corner cell: 0.5 m pier plus wall stubs to +X and +Y
    PartyWall,      // SR_PartyWall           blank block side wall with ghost marks
    Shop,           // SR_Shop_A/B/C          shopfront cell (A shutter up, B shutter down, C open stall)
    DoorStair,      // SR_Door_Stair          tenement stair entry
    DoorBack,       // SR_Door_Back           steel back door
    Plinth,         // SR_Plinth_A/B          ground-floor plain wall
    SignBand,       // SR_SignBand_A/B        fascia over a shop cell
    Slab,           // SR_Slab                1 x 1 m floor slab cell
    SlabEdge,       // SR_SlabEdge_A/B        slab edge on a setback
    Roof,           // SR_Roof_A/B            flat roof cell
    Parapet,        // SR_Parapet_A/B         1 m roof edge
    ParapetCorner,  // SR_ParapetCorner       on a corner pier
    RoofHut,        // SR_RoofHut             2 x 3 m stair-head hut
    WaterTank,      // SR_WaterTank
    Aerial,         // SR_Aerial
    Gutter,         // SR_Gutter              1 m
    GutterOutlet,   // SR_GutterOutlet
    Downpipe,       // SR_Downpipe            3 m
    DownpipeShoe,   // SR_DownpipeShoe        bottom 1 m
    Sill,           // SR_Sill_A/B
    Grille,         // SR_Grille_A/B
    Balcony,        // SR_Balcony_A (open) / SR_Balcony_B (caged)
    AC,             // SR_AC_A/B
    ACWindow,       // SR_AC_Window
    Blade,          // SR_Blade_A/B           projecting sign
    CableRun,       // SR_CableRun            1 m
    CableDrop,      // SR_CableDrop           3 m
    PipeRun,        // SR_PipeRun             1 m
    MeterBank,      // SR_MeterBank
    Bin,            // SR_Bin_A (wheelie) / SR_Bin_B (commercial)
    BagPile,        // SR_BagPile
    Crates,         // SR_Crates
    GasCage,        // SR_GasCage
    Bollard,        // SR_Bollard
    PotGroup,       // SR_PotGroup
    Scooter,        // SR_Scooter
    Count
};

inline constexpr int kParts = static_cast<int>(Part::Count);

// What a piece is made of: its hit points, how it breaks and burns.
enum class Material : uint8_t { Block = 0, Concrete, Steel, Glass, Timber, Plastic, Fabric };

// The building side a piece is on (and faces).
enum class Face : uint8_t { Front = 0, Right = 1, Back = 2, Left = 3, Up = 4 };

// "SR_Wall" and so on.
COLONY_API const char* partName(Part part);
// How many looks the kit has of it (A, B, C...).
COLONY_API int partVariants(Part part);
// The mesh name of one look: "SR_Wall_B", or "SR_Slab" for a part with one look.
COLONY_API std::string meshName(Part part, int variant);
COLONY_API Material partMaterial(Part part);
// The game def a piece stands in for ("Wall", "Door"), or "" for set dressing.
COLONY_API const char* partBaseDef(Part part);

// Hit points (docs/design/shop-row.md "Hit points"): wall-like pieces are the game's Wall (300) and doors its Door
// (160), times the stuff factor of their walls (limestone-like rendered block, 0.8); set dressing uses the preset
// kits' per-material numbers (preset-buildings.md: steel 150, timber 100, glass 60).
struct ShopRowHitPoints {
    float wall = 300.0f;
    float door = 160.0f;
    float stuffFactor = 0.8f;
    float steel = 150.0f;
    float timber = 100.0f;
    float glass = 60.0f;
    float plastic = 60.0f;
    float fabric = 60.0f;
};
COLONY_API float partHitPoints(Part part, const ShopRowHitPoints& hp = ShopRowHitPoints{});

struct Piece {
    Part part = Part::Wall;
    uint8_t variant = 0;
    Face face = Face::Front;
    uint8_t tint = 0;      // palette index (kPalette) the game multiplies into the piece's tint mask
    int16_t level = 0;     // storey (0 ground)
    float x = 0, y = 0, z = 0;  // origin, building-local metres
    int32_t parent = -1;   // the piece it hangs on (breaks with it), -1 for none
    float maxHp = 0;
    float hp = 0;
};

// One lot on the street.
struct Lot {
    int width = 8;            // cells along the street, 6..16
    int depth = 10;           // cells deep, 8..14
    int storeys = 3;          // 2..5 (ground floor shops plus flats)
    bool openLeft = false;    // the left side faces a street or yard (else it is a party wall)
    bool openRight = false;
};

struct Building {
    Lot lot;
    uint64_t seed = 0;
    float originX = 0;        // where the building's left end sits along the row
    int setback = 0;          // cells the top storey steps back from the street (0 none)
    float grime = 0.5f;       // 0 clean .. 1 filthy (the game scales the grime masks by it)
    uint8_t tint = 0;         // main render colour
    uint8_t trimTint = 0;     // shutters, frames, railings
    std::vector<Piece> pieces;
};

// Pastel render and paint colours (linear 0..1 RGB) the tint indices pick from.
inline constexpr int kPaletteSize = 12;
COLONY_API const float* paletteColour(int index);

struct RowSpec {
    int lots = 4;
    int minWidth = 6, maxWidth = 12;
    int minDepth = 8, maxDepth = 12;
    int minStoreys = 2, maxStoreys = 5;
    float grime = 0.55f;      // the district's average; each building varies round it
    bool openLeftEnd = true;  // the row's ends face side streets
    bool openRightEnd = true;
};

// Lays one building. Same lot and seed: same pieces in the same order.
COLONY_API Building generate(const Lot& lot, uint64_t seed, float grimeBias = 0.55f);
// Picks the lots of a row from the seed and lays each (each gets its own seed derived from the row's).
COLONY_API std::vector<Building> generateRow(const RowSpec& spec, uint64_t seed);

// Damage. The save keeps (piece index, hit points) for every damaged piece; nothing else.
struct Damage {
    uint32_t piece = 0;
    float hp = 0;
};
// Hits a piece. When it reaches 0 everything hanging on it breaks too; returns the pieces broken by this hit.
COLONY_API std::vector<uint32_t> hit(Building& b, uint32_t piece, float amount);
COLONY_API std::vector<Damage> damageList(const Building& b);
COLONY_API void restoreDamage(Building& b, const std::vector<Damage>& damage);

// The row as JSON for preview tools (tools/shoprow/preview.py): every piece's mesh, position, yaw, tint and hit points.
COLONY_API std::string toJson(const std::vector<Building>& row);

}  // namespace shoprow
}  // namespace colony
