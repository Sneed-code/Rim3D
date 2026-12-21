#pragma once

#include "ColonySim/Api.h"
#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

namespace colony::citygen {

using Json = nlohmann::json;

struct StreetTextureLayer {
    std::string id;
    std::string source;
    std::string assetId;
    double tileMetres = 2.0;
    double roughness = 0.80;
    double wetRoughness = 0.11;
    double wetDarken = 0.32;
};

struct StreetVariantGroup {
    std::string id;
    std::vector<std::string> layers;
    double patchSpanM = 18.0;
    double detailSpanM = 7.0;
    std::string bias;
};

struct StreetKindSection {
    std::string id;
    std::string mapsToRoadKind;
    double totalWidthM = 12.0;
    double carriagewayM = 7.0;
    double gutterM = 0.4;
    double kerbM = 0.2;
    double pavementEachM = 1.9;
    double kerbHeightM = 0.15;
    bool kerbs = true;
    bool elevated = false;
    bool autoCrossings = true;
    std::string centreLine = "dashed";
    std::string laneLine = "none";
    std::string edgeLine = "none";
    std::vector<std::string> carriagewayGroups;
    std::vector<std::string> pavementGroups;
    std::string kerbGroup = "kerb_stone_concrete";
    std::string gutterGroup = "gutter_drain_grate";
    std::string crossingGroup = "tactile_crossing";
    std::string laneMarkingsGroup = "lane_markings";
    double wetnessBase = 0.80;
    double wearBase = 0.55;
};

struct StreetDistrictSurface {
    std::string id;
    std::vector<std::string> carriagewayGroups;
    std::vector<std::string> pavementGroups;
    std::string kerbGroup;
    std::string gutterGroup;
    double wetnessMult = 1.0;
    double wearMult = 1.0;
    double puddleBias = 0.60;
};

struct StreetDecalRule {
    std::string id;
    std::string category;
    std::string placement;
    std::string yawMode;
    std::string textureSource;
    std::string textureId;
    double minW = 0.4;
    double maxW = 1.2;
    double minL = 0.8;
    double maxL = 2.4;
    double densityPer100m = 1.8;
    double roughnessOverride = 0.50;
    double opacityMin = 0.35;
    double opacityMax = 0.75;
    double minSpacingM = 8.0;
    std::uint64_t seedOffset = 1;
    std::map<std::string, double> roadKindMult;
    std::map<std::string, double> districtMult;
};

struct StreetPropLightRule {
    bool emitsLight = false;
    int kelvin = 3200;
    int lumens = 0;
    double mountHeightM = 0.0;
    double radiusM = 0.0;
    std::string channel = "street";
};

struct StreetPropRule {
    std::string id;
    std::string legacyDefName;
    bool isNew = false;
    std::string category;
    std::string meshSource;
    std::string meshPath;
    double footprintW = 1.0;
    double footprintD = 1.0;
    double footprintH = 1.0;
    double clearanceM = 0.4;
    std::string placementZone = "pavement_outer";
    std::string snapMode = "pavement_top";
    double mountOffsetZM = 0.0;
    double spacingM = 20.0;
    int rowMin = 1;
    int rowMax = 1;
    double minDistDoorM = 2.2;
    double minDistCrossingM = 2.5;
    double minDistJunctionM = 3.0;
    double minDistPierM = 2.2;
    double minDistRampM = 3.0;
    bool forbidCarriageway = true;
    double keepPedestrianAisleM = 1.5;
    std::map<std::string, double> roadKindDensity;
    std::map<std::string, double> districtDensity;
    std::string dayNight = "always";
    StreetPropLightRule light;
};

struct StreetClusterMemberRule {
    std::string propId;
    double offsetX = 0.0;
    double offsetY = 0.0;
    double offsetZ = 0.0;
    double yawOffsetDeg = 0.0;
    double chance = 1.0;
};

struct StreetClusterRule {
    std::string id;
    std::string anchorPropId;
    double radiusM = 2.5;
    bool requireUnderBridge = false;
    std::set<std::string> districts;
    std::set<std::string> roadKinds;
    std::vector<StreetClusterMemberRule> members;
};

struct COLONY_API StreetDressRules {
    double patchMetres = 18.0;
    int maxDecalsPerTile = 7000;
    int maxPropsPerTile = 5200;
    int maxLitPropsPerTile = 1200;
    double kerbHeightM = 0.15;

    std::map<std::string, StreetTextureLayer> layers;
    std::map<std::string, StreetVariantGroup> variantGroups;
    std::map<std::string, std::vector<std::string>> variantPools;
    std::map<std::string, StreetKindSection> roadKinds;
    std::map<std::string, StreetDistrictSurface> districts;
    std::vector<StreetDecalRule> decals;
    std::map<std::string, StreetPropRule> props;
    std::map<std::string, StreetClusterRule> clusters;
    std::set<std::string> forbiddenPieces;

    bool loadFromFolder(const std::string &assetsFolder);
    bool loadFromJson(const Json &texturesJson, const Json &decalsJson, const Json &propsJson);
    void loadDefaults();
};

struct StreetSurfaceCell {
    std::string streetId;
    std::string district;
    std::string roadKind;
    std::string zone;  // "carriageway", "junction", "kerb_return", "gutter", "kerb", "pavement", "crossing", "tactile"
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double yawDeg = 0.0;
    double lengthM = 4.0;
    double widthM = 2.0;
    std::string variantGroup;
    std::string primaryLayerId;
    std::string secondaryLayerId;
    double blendWeight = 0.0;  // 0..0.5 soft mask weight of secondaryLayerId
    double wetness = 0.8;
    double wear = 0.5;
};

struct StreetDecalInstance {
    std::string decalId;
    std::string category;
    std::string streetId;
    std::string district;
    std::string zone;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double yawDeg = 0.0;
    double widthM = 1.0;
    double lengthM = 2.0;
    double opacity = 0.6;
    double roughness = 0.5;
    std::uint32_t seed = 0;
};

struct StreetPropInstance {
    std::string propId;
    std::string meshSource;
    std::string category;
    std::string streetId;
    std::string district;
    std::string clusterId;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double groundZ = 0.0;
    double mountOffsetZ = 0.0;
    double yawDeg = 0.0;
    double scale = 1.0;
    double footprintW = 1.0;
    double footprintD = 1.0;
    double footprintH = 1.0;
    bool isFlush = false;
    bool isOverhead = false;
    bool lit = false;
    int lightKelvin = 0;
    int lightLumens = 0;
    std::string lightChannel;
};

struct StreetDressStats {
    int streetCount = 0;
    int surfaceCount = 0;
    int decalCount = 0;
    int propCount = 0;
    int litPropCount = 0;
    int clusterCount = 0;
    int uniqueLayerCount = 0;
    double elapsedMs = 0.0;  // Runtime diagnostic only; excluded from deterministic JSON output.
};

struct StreetDressOutput {
    std::string tile;
    std::uint64_t seed = 0;
    int hour = 20;
    std::vector<StreetSurfaceCell> surfaces;
    std::vector<StreetDecalInstance> decals;
    std::vector<StreetPropInstance> props;
    StreetDressStats stats;
};

COLONY_API double sampleStreetGroundZ(const Json &tile, double x, double y);
COLONY_API StreetDressOutput dressTileStreets(const Json &tile,
                                              const StreetDressRules &rules,
                                              std::uint64_t seed,
                                              int hour = 20);
COLONY_API Json streetDressToJson(const StreetDressOutput &output);

}  // namespace colony::citygen
