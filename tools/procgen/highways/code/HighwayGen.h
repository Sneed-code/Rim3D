#pragma once

#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace colony::highways {

using Json = nlohmann::json;

enum class RouteKind : std::uint8_t {
    Ringway = 0,
    Expressway,
    NorthBridge,
    Flyover,
    Ramp,
    LoopRamp,
    Maglev
};

enum class InterchangeKind : std::uint8_t {
    None = 0,
    Diamond,
    PartialCloverleaf,
    Trumpet,
    Stacked,
    Ringway
};

enum class PierKind : std::uint8_t {
    SingleColumn = 0,
    Hammerhead,
    PortalFrame,
    DoubleColumnBent,
    MaglevColumn,
    Abutment
};

enum class PieceKind : std::uint8_t {
    Deck = 0,
    Ramp,
    Pier,
    PortalBeam,
    HammerheadCap,
    Abutment,
    ExpansionJoint,
    Gantry,
    Barrier,
    NoiseWall,
    TaperGore,
    MagTrack,
    MagPier,
    MagPlatform,
    MagCanopy
};

enum class UnderDeckBayKind : std::uint8_t {
    Open = 0,
    NightMarket,
    NoodleBay,
    TransitShelter,
    InformalShelter,
    MaintenanceYard,
    StreetCrossing
};

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct HillControl {
    double cx = 0.0;
    double cy = 0.0;
    double rx = 100.0;
    double ry = 100.0;
    double liftM = 0.0;
};

struct HeightGrid {
    double originX = 0.0;
    double originY = 0.0;
    double cellSizeM = 10.0;
    int width = 0;
    int height = 0;
    std::vector<double> heights;
    std::vector<HillControl> hills;
    double baseElevationM = 0.0;
    double waterLevelM = -2.0;

    double sample(double x, double y) const;
};

struct StreetSegmentInput {
    std::string id;
    std::string district = "HA";
    std::string kind = "Street";
    double widthM = 12.0;
    std::vector<Vec2> points;
};

struct BuildingFootprintInput {
    std::string id;
    std::string district = "HA";
    double x = 0.0;
    double y = 0.0;
    double widthM = 12.0;
    double depthM = 12.0;
    double yawDeg = 0.0;
    Vec2 doorPos{0.0, 0.0};
    bool hasDoor = false;
};

struct RouteStation {
    double x = 0.0;
    double y = 0.0;
    double groundZ = 0.0;
    double deckZ = 12.0;
    double yawDeg = 0.0;
    double pitchDeg = 0.0;
    double rollDeg = 0.0;  // positive lifts the left edge
    double chainageM = 0.0;
    double curvatureInvR = 0.0;
    double widthM = 18.0;
    double grade = 0.0;
    bool isClosedLoop = false;
};

struct HighwayRouteInput {
    std::string id;
    std::string district = "CC";
    RouteKind kind = RouteKind::Expressway;
    double widthM = 18.0;
    double nominalHeightM = 12.0;
    double designSpeedKmh = 80.0;
    int maglevStopChainageM = -1;
    bool closedLoop = false;
    bool hasCheckpointAtFoot = false;
    std::vector<RouteStation> stations;
};

struct InterchangeSpec {
    std::string id;
    InterchangeKind kind = InterchangeKind::Diamond;
    std::string district = "HA";
    double centerX = 0.0;
    double centerY = 0.0;
    double yawDeg = 0.0;
    double mainlineLengthM = 440.0;
    double crossLengthM = 400.0;
    double deckHeightM = 12.0;
    bool includeRingRamps = true;
};

struct HighwaySceneInput {
    std::string sceneId = "standalone";
    std::string defaultDistrict = "HA";
    double originX = 0.0;
    double originY = 0.0;
    double sizeXM = 600.0;
    double sizeYM = 600.0;
    bool clipToBounds = false;
    double walkableCellSizeM = 2.0;
    HeightGrid terrain;
    std::vector<StreetSegmentInput> streets;
    std::vector<BuildingFootprintInput> buildings;
    std::vector<HighwayRouteInput> routes;
    std::vector<InterchangeSpec> interchanges;
};

// -------------------- Rule Tables Loaded From JSON --------------------

struct DesignSpeedRule {
    double speedKmh = 80.0;
    double minCurveRadiusM = 250.0;
    double maxGrade = 0.04;
    double maxSuperelevation = 0.06;
    double divergeTaperRatio = 16.0;
    double mergeTaperRatio = 20.0;
    double decelLengthM = 56.0;
    double accelLengthM = 72.0;
    double goreNoseWidthM = 2.2;
};

struct CrossSectionRule {
    int lanesPerDirection = 2;
    bool bidirectional = true;
    double laneWidthM = 3.5;
    double outerShoulderM = 1.0;
    double innerShoulderM = 0.4;
    double medianWidthM = 0.6;
    double totalWidthM = 18.0;
    double deckThicknessM = 1.85;
    std::string deckMesh = "CT_X_Deck";
    std::string jointMesh = "CT_X_Joint";
    std::string gantryMesh = "CT_X_Gantry";
    PierKind defaultPierKind = PierKind::Hammerhead;
    double pierSpacingM = 40.0;
    double lightSpacingM = 32.0;
    double lightHeightM = 6.0;
    int lightKelvin = 3900;
    int lightLumens = 12000;
    bool hasMedianBarrier = true;
    bool hasOuterBarrier = true;
    int deckMaxHp = 600;
    int pierMaxHp = 600;
    int barrierMaxHp = 300;
};

struct DistrictUnderDeckProfile {
    std::string era = "Fray";
    double grime = 0.6;
    double rust = 0.5;
    double overgrowth = 0.4;
    double wetness = 0.85;
    double marketWeight = 0.4;
    double shelterWeight = 0.25;
    double maintenanceWeight = 0.2;
    double openWeight = 0.15;
    double noiseWallChance = 0.3;
};

struct TextureLayerDef {
    std::string id;
    std::string source;
    std::string assetId;
    double tileMetres = 2.0;
    double roughness = 0.8;
    double wetRoughness = 0.12;
    double wetDarken = 0.32;
    bool isDecal = false;
};

struct VariantGroupDef {
    std::string id;
    std::vector<std::string> layers;
    double patchSpanM = 18.0;
    double detailSpanM = 7.0;
};

struct PropDef {
    std::string id;
    bool reused = true;
    bool isNew = false;
    bool structural = false;
    std::string category;
    std::string meshSource;
    std::string meshPath;
    double sizeX = 1.0;
    double sizeY = 1.0;
    double sizeZ = 1.0;
    int maxHp = 150;
    bool emitsLight = false;
    int lightKelvin = 0;
    int lightLumens = 0;
};

struct ClusterMemberDef {
    std::string propId;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double offsetZ = 0.0;
    double yawDeg = 0.0;
    double chance = 1.0;
};

struct ClusterDef {
    std::string id;
    std::string anchorPropId;
    double minHeadroomM = 3.5;
    double keepSpineWidthM = 3.4;
    std::vector<std::string> districts;
    std::vector<ClusterMemberDef> members;
};

struct HighwayRules {
    // Install parameters matching astra_tcr
    double roadBearingM = 1.85;
    double deckSoffitDepthM = 2.09;
    double rampSoffitDepthM = 1.29;
    double canopySeatM = 0.96;
    double trackDropM = 0.78;
    double platformOffsetM = 4.854;
    double trainGapM = 0.03;
    double pierNominalHeightM = 10.0;
    double magPierNominalHeightM = 12.0;
    double northBridgeBentHeightM = 11.0;
    double northBridgeCrossheadHeightM = 3.0;
    double northBridgeUnderLightOffsetYM = 6.68;
    double northBridgeUnderLightOffsetXM = 1.035;
    double northBridgeUnderLightDropM = 0.3208;
    double stationStepM = 4.0;
    double bayLengthM = 8.0;
    double footingEmbedM = 0.50;

    // Geometry rules
    double minVerticalClearanceM = 5.0;
    double targetArterialClearanceM = 5.5;
    double multiLevelStackStepM = 6.5;
    double level1DeckHeightM = 12.0;
    double northBridgeDeckHeightM = 14.0;
    double level2FlyoverHeightM = 18.5;
    double level3FlyoverHeightM = 25.0;
    double maxMainlineGrade = 0.04;
    double nominalRampGrade = 0.055;
    double maxRampGrade = 0.07;
    double minRampGrade = 0.035;
    double verticalCurveLengthM = 24.0;
    double maxSuperelevation = 0.06;
    double rampSplitLengthM = 44.0;    // a ramp stays level this long while it slides clear of the main road
    double rampSplitLateralM = 4.6;
    double loopSplitLengthM = 16.0;
    double superelevationRatePerM = 0.0015;  // 6% of bank takes 40 m to build up
    double normalCrownCrossfall = 0.02;
    double sideFrictionFactor = 0.14;
    double comfortLateralAccel = 0.08;
    double abutmentThresholdHeightM = 3.2;
    double abutmentLengthM = 12.0;
    double approachSlabLengthM = 6.0;
    double expansionJointSpacingM = 96.0;
    double pierMinSpacingM = 25.0;
    double pierMaxSpacingM = 40.0;
    double pierDefaultSpacingM = 32.0;
    double pierMainlineSpacingM = 40.0;
    double pierCurveSpacingM = 28.0;
    double pierRampSpacingM = 32.0;
    double pierShiftSearchM = 6.0;
    double pierShiftStepM = 2.0;
    double pierStreetLaneMarginM = 1.8;
    double pierDoorClearanceM = 3.5;
    double pierFootprintHalfXM = 1.5;
    double pierFootprintHalfYM = 3.0;
    double portalColumnMarginM = 2.2;
    double portalMaxSpanM = 28.0;
    double portalColumnWidthM = 1.6;
    double portalBeamDepthM = 1.6;
    double jerseyBarrierWidthM = 0.60;
    double jerseyBarrierHeightM = 0.95;
    double noiseWallThicknessM = 0.30;
    double noiseWallHeightM = 3.20;
    double gantrySpacingM = 320.0;
    double rampTouchdownSnapRadiusM = 48.0;
    double rampGuardBoothOffsetYM = 7.5;

    // Interchange geometry defaults (loaded from rules JSON)
    double diamondRampLengthM = 216.0;
    double diamondLateralOffsetM = 24.0;
    double parcloLoopRadiusM = 44.0;
    double parcloLoopArcDeg = 270.0;
    double parcloOuterRampLengthM = 224.0;
    double trumpetLoopRadiusM = 46.0;
    double trumpetLoopArcDeg = 245.0;
    double trumpetDirectionalRadiusM = 145.0;
    double stackedConnectorRadiusM = 150.0;
    double ringwayRadiusXM = 260.0;
    double ringwayRadiusYM = 220.0;
    double ringwayRampIntervalDeg = 90.0;
    double ringwayRampLateralOffsetM = 22.0;

    // Under-deck rules
    double marketStallPitchM = 5.2;
    double minHeadroomForMarketM = 5.2;
    double minHeadroomForShelterM = 3.4;
    double pedestrianSpineWidthM = 3.4;
    double pierKeepoutRadiusM = 2.4;
    double streetKeepoutMarginM = 1.2;
    double doorKeepoutRadiusM = 3.0;
    double underLightSpacingM = 16.0;
    int underLightKelvin = 2950;
    int underLightLumens = 3800;
    double signSpacingM = 80.0;

    // Walkable grid rules
    double defaultWalkableCellSizeM = 2.0;
    double levelStepM = 3.0;
    double rampPortalHeightThresholdM = 1.2;
    double maxWalkableSlope = 0.12;
    double vehicleMoveSpeedMult = 1.35;
    double pawnDeckMoveSpeedMult = 1.0;

    // Budgets
    int maxPiecesPerTile = 4500;
    int maxPropsPerTile = 3800;
    int maxDecalsPerTile = 4200;
    int maxLightsPerTile = 900;
    int maxWalkableCellsPerTile = 90000;
    double maxBuildTimeMs = 120.0;

    // Surface material groups
    double patchSpanM = 18.0;
    double detailSpanM = 7.0;
    std::string deckAsphaltGroup = "hw_asphalt_deck";
    std::string rampAsphaltGroup = "hw_asphalt_ramp";
    std::string concretePierGroup = "hw_concrete_pier";
    std::string concreteDeckGroup = "hw_concrete_structure";
    std::string steelGirderGroup = "hw_steel_girder";
    std::string noiseWallGroup = "hw_noise_wall";
    std::string underDeckPavingGroup = "hw_underdeck_paving";

    std::map<std::string, DesignSpeedRule> designSpeeds;
    std::map<std::string, CrossSectionRule> crossSections;
    std::map<std::string, DistrictUnderDeckProfile> districtProfiles;
    std::map<std::string, TextureLayerDef> textureLayers;
    std::map<std::string, VariantGroupDef> variantGroups;
    std::map<std::string, std::vector<std::string>> variantPools;
    std::map<std::string, PropDef> props;
    std::map<std::string, ClusterDef> clusters;

    bool loadFromFolder(const std::string &assetsFolder);
    bool loadFromJson(const Json &rulesJson, const Json &texturesJson, const Json &propsJson);
};

// -------------------- Sim Output Records --------------------

struct HighwayPieceInstance {
    int index = 0;
    int supportIndex = -1;  // -1 = grounded directly on terrain; >=0 = parent pier/abutment index
    PieceKind kind = PieceKind::Deck;
    PierKind pierKind = PierKind::SingleColumn;
    std::string meshId;
    std::string routeId;
    std::string district;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double groundZ = 0.0;
    double yawDeg = 0.0;
    double pitchDeg = 0.0;
    double rollDeg = 0.0;
    double lengthM = 8.0;
    double widthM = 18.0;
    double heightM = 2.0;
    double curvatureInvR = 0.0;
    double slope = 0.0;
    double scaleY = 1.0;
    double scaleZ = 1.0;
    double chainageM = 0.0;
    int maxHp = 600;
    std::string materialGroup;
    std::string primaryLayerId;
};

struct HighwaySurfacePatch {
    std::string routeId;
    std::string district;
    std::string surfaceRole;  // "deck_asphalt", "ramp_asphalt", "pier_concrete", "steel_joint", "underdeck_paving", "noise_wall"
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double yawDeg = 0.0;
    double lengthM = 8.0;
    double widthM = 18.0;
    std::string variantGroup;
    std::string primaryLayerId;
    std::string secondaryLayerId;
    double blendWeight = 0.0;
    double wetness = 0.8;
    double grime = 0.5;
    double rust = 0.3;
    double overgrowth = 0.2;
};

struct HighwayPropInstance {
    std::string propId;
    std::string meshSource;
    std::string category;
    std::string routeId;
    std::string district;
    std::string bayKind;
    int parentPieceIndex = -1;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double groundZ = 0.0;
    double yawDeg = 0.0;
    double sizeX = 1.0;
    double sizeY = 1.0;
    double sizeZ = 1.0;
    bool lit = false;
    int lightKelvin = 0;
    int lightLumens = 0;
};

struct HighwayDecalInstance {
    std::string layerId;
    std::string category;  // "leak", "rust", "crack", "oil", "graffiti", "markings"
    std::string routeId;
    std::string district;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double yawDeg = 0.0;
    double pitchDeg = 0.0;
    double widthM = 1.5;
    double lengthM = 2.5;
    double opacity = 0.65;
};

struct HighwayLightInstance {
    std::string id;
    std::string channel;  // "highway", "ramp", "underdeck", "market", "maglev"
    std::string routeId;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double yawDeg = 0.0;
    int kelvin = 3600;
    int lumens = 6400;
    bool active = true;
};

struct WalkableDeckCell {
    int cellX = 0;
    int cellY = 0;
    int level = 0;
    double worldX = 0.0;
    double worldY = 0.0;
    double deckZ = 0.0;
    double groundZ = 0.0;
    double slopeX = 0.0;
    double slopeY = 0.0;
    std::string surfaceKind;  // "deck_asphalt", "ramp_asphalt", "underdeck_paving", "maglev_platform"
    std::string routeId;
    bool vehiclePassable = true;
    bool pawnPassable = true;
    bool isRampPortal = false;
    bool isUnderDeckCover = false;
};

struct HighwayStats {
    int routeCount = 0;
    int pieceCount = 0;
    int deckCount = 0;
    int rampCount = 0;
    int pierSingleCount = 0;
    int pierHammerheadCount = 0;
    int pierPortalCount = 0;
    int pierBentCount = 0;
    int pierMaglevCount = 0;
    int abutmentCount = 0;
    int jointCount = 0;
    int noiseWallCount = 0;
    int surfacePatchCount = 0;
    int propCount = 0;
    int underDeckMarketBays = 0;
    int underDeckShelterBays = 0;
    int underDeckMaintenanceBays = 0;
    int decalCount = 0;
    int lightCount = 0;
    int walkableCellCount = 0;
    int rampPortalCellCount = 0;
    int uniqueLayerCount = 0;
    double minStreetClearanceM = 999.0;
    double maxRampGrade = 0.0;
    double maxSuperelevation = 0.0;
    double maxSingleVariantShare = 0.0;
    double elapsedMs = 0.0;  // Runtime diagnostic only; omitted from deterministic JSON output.
};

struct HighwayOutput {
    std::string sceneId;
    std::uint64_t seed = 0;
    int hour = 20;
    double walkableCellSizeM = 2.0;
    std::vector<HighwayRouteInput> resolvedRoutes;
    std::vector<StreetSegmentInput> streets;
    std::vector<BuildingFootprintInput> buildings;
    std::vector<HighwayPieceInstance> pieces;
    std::vector<HighwaySurfacePatch> surfaces;
    std::vector<HighwayPropInstance> props;
    std::vector<HighwayDecalInstance> decals;
    std::vector<HighwayLightInstance> lights;
    std::vector<WalkableDeckCell> walkableCells;
    HighwayStats stats;
};

// -------------------- Public API --------------------

const char *routeKindName(RouteKind kind);
const char *interchangeKindName(InterchangeKind kind);
const char *pierKindName(PierKind kind);
const char *pieceKindName(PieceKind kind);

// Pure civil-engineering helpers (all driven by HighwayRules).
double computeMinCurveRadiusM(double speedKmh, double maxSuperelevation, double sideFriction);
double computeSuperelevation(double speedKmh,
                             double curvatureInvR,
                             double maxSuperelevation,
                             double comfortLateralAccel);

// True if the point lies on that route's road surface, at least `inset` metres inside its edges. Where this holds for
// another route's parapet, the parapet must open: the two roads run into each other there.
bool pointOnDeck(const HighwayRouteInput &route, double x, double y, double z, double inset);

// True if the route's road passes under the point (margin widens it), so nothing standing there may reach the ground.
bool deckBelow(const HighwayRouteInput &route, double x, double y, double z, double margin);

// Standalone generation from plain structs.
HighwayOutput generateHighways(const HighwaySceneInput &input,
                               const HighwayRules &rules,
                               std::uint64_t seed,
                               int hour = 20);

// Direct astra_tcr tile adapter: extends Thalassa's Ring, Expressways, North Bridge, Ramps, and Maglev.
HighwaySceneInput sceneFromAstraTile(const Json &tile, const HighwayRules &rules);
HighwayOutput generateHighwaysForAstraTile(const Json &tile,
                                           const HighwayRules &rules,
                                           std::uint64_t seed,
                                           int hour = 20);

// Convenience builder for standalone interchange / ringway showcase scenes with ground street grid + buildings.
HighwaySceneInput buildInterchangeShowcaseScene(InterchangeKind kind,
                                                const HighwayRules &rules,
                                                const std::string &district = "HA");

// Deterministic JSON serialization (omits wall-clock elapsedMs for byte-identical determinism).
Json highwayOutputToJson(const HighwayOutput &output);

// Compact astra_tcr fixture array export for direct drop-in into City::tile() routes.
Json highwayPiecesToAstraFixtures(const HighwayOutput &output);

}  // namespace colony::highways
