#pragma once

// Procedural interior generator for CRASHLANDED (colony::interiors, prefix interiorGen).
//
// Fills any building footprint (preset buildings, Thalassa city plots from astra_tcr, shop rows,
// town buildings, or ruins) with believable rooms, doors, windows, floor/wall scan blends,
// real RimWorld furniture things, interaction-spot-verified layouts, tabletop clutter, stored
// item stacks, wear/filth overlays, and RimWorld room statistics.
//
// Plain C++20, no Unreal headers, no exceptions, no RTTI, unity-build safe.
// All randomness runs through colony::Rng with an independent stream per pass.
// All rules, numbers, texture scan pools, and prop tables are loaded from JSON.
//
// Coordinates: building-local metres on Rim3D's 1 m cell / 3 m storey grid.
//   X: east along frontage [0, width)
//   Y: north into building [0, depth), front facade at Y = 0 facing -Y
//   Z: up, storey level * storeyHeightM (0.0 on ground floor)
//   Yaw: CCW degrees around Z; yaw 0 faces -Y (outward toward front street).

#include <cstdint>
#include <string>
#include <vector>

#include "ColonySim/Api.h"
// The sim builds without exceptions, so the JSON library must not throw.
#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include <nlohmann/json.hpp>

namespace colony {
namespace interiors {

using Json = nlohmann::json;

enum class WealthTier : uint8_t {
    Poor = 0,
    Middle = 1,
    Rich = 2
};

enum class EraKind : uint8_t {
    Lattice = 0,
    Fray = 1,
    Reach = 2,
    Concord = 3
};

enum class BuildingState : uint8_t {
    Tidy = 0,
    LivedIn = 1,
    Abandoned = 2,
    Looted = 3
};

enum class FactionStyle : uint8_t {
    FrayCompact = 0,
    Concord = 1,
    FreeHold = 2,
    Clan = 3,
    Pirate = 4
};

enum class FacadeSide : uint8_t {
    South = 0,  // y = 0, faces -Y (standard street frontage)
    East = 1,   // x = width - 1, faces +X
    North = 2,  // y = depth - 1, faces +Y
    West = 3    // x = 0, faces -X
};

enum class CellKind : uint8_t {
    Outside = 0,
    OuterWall = 1,
    InnerWall = 2,
    Door = 3,
    Window = 4,
    Floor = 5,
    Stair = 6,
    Breach = 7   // outer wall gone (ruins hand-off): walkable gap full of rubble
};

enum class MountMode : uint8_t {
    Floor = 0,
    Wall = 1,
    Ceiling = 2,
    Rug = 3,
    Tabletop = 4
};

struct COLONY_API Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// Plain input struct representing any building footprint (preset, ShopRow lot, town plot,
// Thalassa astra_tcr plot record, or ruin shell).
struct COLONY_API FootprintSpec {
    uint64_t seed = 1;
    std::string plotId;                       // optional Thalassa / town plot id
    std::string buildingType = "family_house";
    int width = 14;                           // cells along X (includes outer walls)
    int depth = 12;                           // cells along Y (includes outer walls)
    int storeys = 1;                          // walkable storeys 1..4
    WealthTier wealth = WealthTier::Middle;
    EraKind era = EraKind::Reach;
    BuildingState state = BuildingState::LivedIn;
    FactionStyle faction = FactionStyle::FrayCompact;
    FacadeSide frontSide = FacadeSide::South;
    bool partyLeft = false;                   // true if x=0 is a shared party wall (no windows)
    bool partyRight = false;                  // true if x=width-1 is a shared party wall
    bool partyBack = false;                   // true if y=depth-1 is a shared party wall
    // Optional world placement (for Thalassa plot integration; local grid stays 0..width, 0..depth)
    double worldX = 0.0;
    double worldY = 0.0;
    double worldZ = 0.0;
    double worldYawDeg = 0.0;
    // Optional non-rectangular footprint mask (size width * depth, 1 = inside footprint, 0 = outside).
    // Empty means full width x depth rectangle.
    std::vector<uint8_t> cellMask;
    // Optional per-storey masks (setbacks, towers on podiums). Entry n replaces cellMask on level n; an empty
    // entry means "same as cellMask".
    std::vector<std::vector<uint8_t>> levelMasks;
    // Optional damage from the ruins module, storeys * width * depth, level by level.
    // wallDamage: 0 whole .. 255 gone (>= 160 opens a Breach in an outer wall, removes an inner wall).
    // roofOpen:   1 where the roof or the floor above has fallen in.
    std::vector<uint8_t> wallDamage;
    std::vector<uint8_t> roofOpen;
};

struct COLONY_API SurfaceBlendChoice {
    std::string poolId;
    std::string groupId;
    std::string primaryLayerId;
    std::string secondaryLayerId;
    float secondaryWeight = 0.0f;
    Vec3 tint{1.0f, 1.0f, 1.0f};
    float grime = 0.25f;
};

struct COLONY_API RimWorldRoomStats {
    float beauty = 0.0f;
    float space = 0.0f;
    float wealth = 0.0f;
    float cleanliness = 0.0f;
    float impressiveness = 0.0f;
    std::string impressivenessStage;
};

struct COLONY_API RoomRecord {
    int id = 0;
    int level = 0;
    std::string roomType;      // key in InteriorRules.json roomTypes
    std::string rimworldRole;  // Bedroom, Barracks, Kitchen, DiningRoom, None
    int minX = 0;              // interior floor bounds (inclusive)
    int minY = 0;
    int maxX = 0;
    int maxY = 0;
    int cellCount = 0;
    std::string floorDef;      // existing game floor defName (WoodFloor, StoneTile, etc.)
    SurfaceBlendChoice floorSurface;
    SurfaceBlendChoice wallSurface;
    RimWorldRoomStats stats;
    float openToSky = 0.0f;    // share of the room's cells with no roof left
    std::vector<int> doorIndices;
};

struct COLONY_API OpeningRecord {
    int level = 0;
    int x = 0;
    int y = 0;
    bool isWindow = false;
    bool isExterior = false;
    bool missingLeaf = false;   // true in abandoned/looted states when door leaf was torn off
    bool isArch = false;        // open-plan gap: place no door, one record per cell
    int yawDeg = 0;             // facing direction
    std::string defName;        // Door, Autodoor, GlassDoor, Window
    int roomA = -1;
    int roomB = -1;
};

struct COLONY_API StoredStack {
    std::string itemDefName;    // exact existing item defName (MealSimple, Silver, etc.)
    int count = 1;
    int slotIndex = 0;
    float marketValue = 0.0f;
};

struct COLONY_API PlacedPiece {
    int id = 0;
    int level = 0;
    int roomId = -1;
    std::string propId;         // key in interior_props.json
    std::string defName;        // game ThingDef name (or cosmetic clutter id)
    std::string source;         // reused_game_def, reused_preset_kit, pending_TC_18, megascans_model, new_def, new_clutter
    std::string category;
    std::string tag;
    MountMode mount = MountMode::Floor;
    std::string passability;    // Standable, PassThroughOnly, Impassable
    int cellX = 0;              // anchor cell (bottom-left of rotated footprint on grid)
    int cellY = 0;
    int footprintW = 1;         // rotated cell footprint along X
    int footprintD = 1;         // rotated cell footprint along Y
    Vec3 position;              // world-local metres, bottom-centre of piece bounding box
    Vec3 drawOffset;            // cosmetic shift that sets the back against the drawn wall (walls are drawn 0.25 m
                                // thick on their cell's middle line, so the cell edge is 0.375 m off the plaster)
    Vec3 sizeM;                 // physical dimensions (X, Y, Z) in metres
    float yawDeg = 0.0f;        // CCW degrees around Z (0 faces -Y)
    bool hasInteract = false;
    int interactX = -1;         // verified clear & reachable interaction cell
    int interactY = -1;
    int supportPieceId = -1;    // for tabletop clutter: index of supporting table/counter/desk
    int hp = 100;
    int maxHp = 100;
    float grime = 0.25f;
    Vec3 tint{1.0f, 1.0f, 1.0f};
    std::vector<StoredStack> storedItems;
    bool toppled = false;       // lying on its side (tiltDeg about its own front edge)
    bool ransacked = false;     // drawers or doors pulled open, contents gone
    float tiltDeg = 0.0f;
};

// One light for the Unreal side: a point or small area light at a lamp.
struct COLONY_API LightPoint {
    int level = 0;
    int roomId = -1;
    int pieceId = -1;
    Vec3 position;
    int kelvin = 3000;
    float lumens = 800.0f;
    float radiusM = 6.0f;
    bool lit = true;            // false in dead buildings
    bool flicker = false;
};

struct COLONY_API FilthRecord {
    int level = 0;
    int roomId = -1;
    int x = 0;
    int y = 0;
    std::string defName;        // Dirt, Ash, Blood
    int thickness = 1;          // 1..3
};

struct COLONY_API WearDecalRecord {
    int level = 0;
    int roomId = -1;
    std::string decalId;        // key in interior_textures.json wearDecals
    bool onWall = false;
    Vec3 position;
    float yawDeg = 0.0f;
    float scale = 1.0f;
    float opacity = 0.5f;
};

struct COLONY_API LevelGrid {
    int level = 0;
    int width = 0;
    int depth = 0;
    std::vector<CellKind> cells;   // width * depth
    std::vector<int> roomIds;      // width * depth, -1 if wall/outside/door
    int entryX = -1;               // entry door or stair arrival cell
    int entryY = -1;
};

struct COLONY_API InteriorPlan {
    FootprintSpec spec;
    std::vector<LevelGrid> levels;
    std::vector<RoomRecord> rooms;
    std::vector<OpeningRecord> openings;
    std::vector<PlacedPiece> pieces;
    std::vector<FilthRecord> filth;
    std::vector<WearDecalRecord> wearDecals;
    std::vector<LightPoint> lights;
    bool valid = false;
    std::string error;
};

struct COLONY_API RuleDatabase {
    Json rules;
    Json props;
    Json textures;
    bool loaded = false;
    std::string error;

    // From the text of the rule and prop defs (data/defs/Rules/InteriorRules.json holds both). The textures only name
    // the surfaces of a preview; the sim passes none.
    bool loadFromText(const std::string& rulesText, const std::string& propsText, const std::string& texturesText);
    // The same from files (the command line tool and tests).
    bool loadFromFiles(const std::string& rulesPath, const std::string& texturesPath);
};

// Enum string conversions
COLONY_API const char* wealthName(WealthTier w);
COLONY_API const char* eraName(EraKind e);
COLONY_API const char* stateName(BuildingState s);
COLONY_API const char* factionName(FactionStyle f);
COLONY_API const char* mountName(MountMode m);
COLONY_API bool parseWealth(const std::string& s, WealthTier& out);
COLONY_API bool parseEra(const std::string& s, EraKind& out);
COLONY_API bool parseState(const std::string& s, BuildingState& out);
COLONY_API bool parseFaction(const std::string& s, FactionStyle& out);

// Parse a Thalassa astra_tcr plot JSON object into a FootprintSpec using InteriorRules.json mapping.
COLONY_API bool footprintFromThalassaPlot(const RuleDatabase& db, const std::string& plotId,
                                          const Json& plotJson, uint64_t seed, FootprintSpec& out);

// Core procedural generation entry point (6 independent seeded passes).
COLONY_API InteriorPlan generateInterior(const RuleDatabase& db, const FootprintSpec& spec);

// Cuts a footprint that is too big for one plan into wings of at most maxW x maxD that share walls. Every wing
// gets its own seed from the shared plotId, so a landmark is the same every time and wings never repeat.
struct COLONY_API WingSpec {
    int offsetX = 0;
    int offsetY = 0;
    FootprintSpec spec;
};
COLONY_API std::vector<WingSpec> splitIntoWings(const FootprintSpec& whole, int maxW, int maxD);

// Export full plan (grid, rooms, openings, pieces, stored items, filth, decals, room stats) as JSON.
COLONY_API Json toJson(const InteriorPlan& plan, const RuleDatabase& db);
COLONY_API std::string toJsonString(const InteriorPlan& plan, const RuleDatabase& db, int indent = -1);

}  // namespace interiors
}  // namespace colony
