#pragma once

// Tropical clan village generator (DESIGN.md, Pass 2).
//
// A seeded six-pass shape grammar that lays out a grounded tropical clan settlement piece by piece on Rim3D's
// 1 m cell / 3 m storey grid. Plain C++20, no Unreal code, no exceptions, no RTTI. Deterministic across platforms
// using colony::Rng and colony::splitMix64.
//
// Passes (each on its own random stream):
//   1. Site analysis:  water strip, flood zone, slope datum, plaza centre & radius, secondary branch path spines
//   2. Plot massing:   canoe landing, over-water stilt huts, longhouse, work yard (cook/granary/workshop),
//                      headman's house & kin-group hut clusters along branch lanes, shaman hut, animal pen,
//                      gardens, watchtowers, and tight village-hugging palisade bounds
//   3. Paths:          continuous swept-earth strip paths with verge margins & guaranteed BFS reachability
//   4. Building build: pilings/stilts, rat guards, beams, decks, steps/ladders, walls/doors/windows,
//                      steep 48-56 deg thatch roofs, upswept saddle prows, ridge caps & carved trim
//   5. Clutter:        fire pit, trader mat, benches, totems, torches, jars, mortars, drying racks, beached canoes,
//                      row crops, multi-frond palms, banana stools, broadleaf jungle ring & shade trees
//   6. Wear & tint:    per-building grime, weathered variants, natural tropical & clan pigment palettes, subtle tilt
//
// Coordinates are site metres: X east, Y north, Z up (ground datum near 0). Models face -Y at yaw 0; yaw is CCW
// degrees about Z (quarter turns 0, 90, 180, 270 for architectural pieces; any whole degree 0..359 for foliage).
// Piece origins (x, y, z) are the bottom-centre of each piece's local bounding box.
// Piece indices are zero-based globally across all buildings concatenated; parent_ is a global index (< self) or -1.

#include <cstdint>
#include <string>
#include <vector>

#include "ColonySim/Api.h"

namespace colony {
namespace tribalvillage {

enum class ClanKind : uint8_t {
    Gentle = 0,  // ClanGentle
    Fierce = 1,  // ClanFierce
    Savage = 2   // ClanSavage
};

enum class WaterEdge : uint8_t {
    None = 0,
    North = 1,  // +Y edge
    South = 2,  // -Y edge
    East = 3,   // +X edge
    West = 4    // -X edge
};

enum class BuildingKind : uint8_t {
    Plaza = 0,
    Paths,
    Water,
    CanoeLanding,
    Longhouse,
    FamilyHut,
    MudHut,
    ShamanHut,
    CookShelter,
    Granary,
    Workshop,
    WorkYard,
    AnimalPen,
    WatchTower,
    Garden,
    Palisade,
    Foliage
};

enum class Layer : uint8_t {
    Site = 0,
    Substructure,
    Floor,
    Cell,
    Roof,
    Dressing
};

enum class Shape : uint8_t {
    Box = 0,
    Cylinder,
    CylinderX,
    Cone,
    Pyramid,
    Gable,
    Disc,
    Plane
};

enum class Material : uint8_t {
    Thatch = 0,
    Bamboo,
    BambooSlat,
    Mud,
    CarvedWood,
    Timber,
    WovenMat,
    WovenMatOpen,
    Ground,
    Plant,
    Water,
    Stone
};

enum class Part : uint8_t {
    // TV_1 Substructure, Stilts & Access
    Post = 0,        // TV_Post_A (TV_Timber) / B (TV_Bamboo)
    PostCarved,      // TV_PostCarved (TV_CarvedWood)
    Beam,            // TV_Beam_A (TV_Timber)
    Deck,            // TV_Deck_A (TV_BambooSlat) / B (TV_Timber)
    RatGuard,        // TV_RatGuard (TV_Timber)
    Steps,           // TV_Steps (TV_Timber)
    NotchedLog,      // TV_NotchedLog (TV_Timber)
    Ladder,          // TV_Ladder (TV_Bamboo)
    Piling,          // TV_Piling (TV_Timber)
    PierRamp,        // TV_PierRamp (TV_Timber)
    // TV_2 Walls, Corners & Openings
    WallBamboo,      // TV_WallBamboo_A / B
    WallMat,         // TV_WallMat_A / B
    WallMud,         // TV_WallMud_A / B
    WallTimber,      // TV_WallTimber (TV_Timber)
    Corner,          // TV_Corner_A (TV_Timber) / B (TV_Bamboo)
    Window,          // TV_Window_A / B
    Door,            // TV_Door_A (TV_BambooSlat) / B (TV_CarvedWood carved frame)
    Railing,         // TV_Railing_A (TV_Bamboo) / B (TV_Timber)
    // TV_3 Roofs, Ridges & Trim
    RoofGable,       // TV_RoofGable_A / B
    RoofHip,         // TV_RoofHip_A
    RoofSaddle,      // TV_RoofSaddle
    RoofCone,        // TV_RoofCone
    RidgeCap,        // TV_RidgeCap
    EaveFascia,      // TV_EaveFascia (TV_CarvedWood)
    GableFinial,     // TV_GableFinial_A / B (TV_CarvedWood)
    ScrapPatch,      // TV_ScrapPatch (Stone/alloy)
    // TV_4 Furniture, Hearths & Workstations
    BedMat,          // TV_BedMat_A / B
    Hearth,          // TV_Hearth
    FirePit,         // TV_FirePit
    Bench,           // TV_Bench (TV_Timber)
    CraftBench,      // TV_CraftBench (TV_Timber)
    TradeMat,        // TV_TradeMat
    DryingRack,      // TV_DryingRack
    ShrineAltar,     // TV_ShrineAltar (TV_CarvedWood)
    Mortar,          // TV_Mortar (TV_Timber grain-pounding mortar)
    // TV_5 Storage, Lighting & Totems
    WaterJar,        // TV_WaterJar_A / B
    BasketPile,      // TV_BasketPile
    WoodStack,       // TV_WoodStack (TV_Timber)
    TorchPost,       // TV_TorchPost
    Totem,           // TV_Totem_A / B (TV_CarvedWood)
    // TV_6 Defences, Fences & Watercraft
    Palisade,        // TV_Palisade_A (TV_Bamboo) / B (TV_Timber)
    Gate,            // TV_Gate (TV_Timber)
    Fence,           // TV_Fence_A (TV_Bamboo) / B (Plant hedge)
    Canoe,           // TV_Canoe (TV_Timber)
    // TV_7 Foliage & Site Overlays
    Crop,            // TV_Crop_A / B / C (taro, banana, cassava)
    PalmTrunk,       // TV_PalmTrunk (TV_Timber)
    PalmCanopy,      // TV_PalmCanopy (Plant fronds / broadleaf crown)
    Shrub,           // TV_Shrub (Plant jungle fern / understory clump)
    GroundPatch,     // TV_GroundPatch (terrain overlay)
    WaterPatch,      // TV_WaterPatch  (water surface overlay)
    GardenBed,       // TV_GardenBed   (raised soil overlay)
    Count
};

inline constexpr int kPartCount = static_cast<int>(Part::Count);
inline constexpr int kWaterStripDepth = 5;

struct COLONY_API Vec3 {
    double x_ = 0.0;
    double y_ = 0.0;
    double z_ = 0.0;
};

struct COLONY_API Piece {
    Part part_ = Part::Post;
    uint8_t variant_ = 0;
    Material material_ = Material::Timber;
    Shape shape_ = Shape::Box;
    Layer layer_ = Layer::Cell;
    int level_ = 0;
    Vec3 position_{0.0, 0.0, 0.0};
    int yaw_ = 0;          // 0, 90, 180, 270 for structures; any whole degree 0..359 for foliage
    double tilt_ = 0.0;    // degrees, organic lean / drooping palm fronds / upswept roof prows
    Vec3 tint_{1.0, 1.0, 1.0};
    int hp_ = 100;
    int maxHp_ = 100;
    int parent_ = -1;          // global piece index (< self) or -1
    int otherSupport_ = -1;    // additional load-bearing support indices (roofs/beams)
    int thirdSupport_ = -1;
    int fourthSupport_ = -1;
    Vec3 size_{1.0, 1.0, 1.0};
    double flammability_ = 0.0;
};

struct COLONY_API Building {
    uint64_t seed_ = 0;
    BuildingKind kind_ = BuildingKind::FamilyHut;
    double originX_ = 0.0;
    double originY_ = 0.0;
    double width_ = 0.0;
    double depth_ = 0.0;
    double deckZ_ = 0.0;
    double grime_ = 0.4;
    int doorApproachX_ = -1;
    int doorApproachY_ = -1;
    std::vector<Piece> pieces_;
};

struct COLONY_API VillageSpec {
    uint64_t seed_ = 1;
    ClanKind clan_ = ClanKind::Gentle;
    int population_ = 16;      // designed for 8..30, safely clamped to 4..40
    int siteWidth_ = 44;       // metres (minimum 28)
    int siteDepth_ = 44;       // metres (minimum 28)
    WaterEdge waterEdge_ = WaterEdge::None;
    double slopeX_ = 0.0;      // m/m grade along X (clamped to [-0.04, 0.04])
    double slopeY_ = 0.0;      // m/m grade along Y (clamped to [-0.04, 0.04])
};

struct COLONY_API Village {
    VillageSpec spec_{};
    int plazaX_ = 0;
    int plazaY_ = 0;
    int plazaRadius_ = 5;
    int traderX_ = 0;
    int traderY_ = 0;
    int firePitX_ = 0;
    int firePitY_ = 0;
    std::vector<Building> buildings_;
};

struct COLONY_API Damage {
    int index_ = 0;
    int hp_ = 0;
    bool operator==(const Damage&) const = default;
};

struct COLONY_API Save {
    VillageSpec spec_{};
    std::vector<Damage> damage_;
};

// Metadata helpers
COLONY_API const char* clanName(ClanKind clan);
COLONY_API const char* waterEdgeName(WaterEdge edge);
COLONY_API const char* buildingKindName(BuildingKind kind);
COLONY_API const char* shapeName(Shape shape);
COLONY_API const char* materialName(Material mat);
COLONY_API const char* partName(Part part);
COLONY_API int partVariants(Part part);
COLONY_API std::string meshName(Part part, uint8_t variant);
COLONY_API int partHitPoints(Part part, uint8_t variant);
COLONY_API double partFlammability(Part part, uint8_t variant);
COLONY_API int totalPieceCount(const Village& village);
COLONY_API int countBeds(const Village& village);

// Core generation API
COLONY_API Village generate(const VillageSpec& spec);
COLONY_API Village generate(uint64_t seed, ClanKind clan = ClanKind::Gentle, int population = 16,
                            WaterEdge waterEdge = WaterEdge::None);

// Damage, collapse propagation, save & restore
// Returns all global piece indices broken by this hit (empty if piece survived or index invalid).
COLONY_API std::vector<int> hit(Village& village, int globalIndex, int amount);
COLONY_API Save save(const Village& village);
COLONY_API bool restore(const Save& data, Village& output);

// Fire queries
COLONY_API double flammability(const Piece& piece);
COLONY_API std::vector<int> fireTargets(const Village& village, int globalIndex);

// JSON export matching the preview renderer schema
COLONY_API std::string toJson(const Village& village);

}  // namespace tribalvillage
}  // namespace colony
