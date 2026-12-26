#pragma once

// Modular gun and vehicle part-kit variant generator (colony::partkits).
//
// Plain C++20, no Unreal code, no exceptions, no RTTI, unity-build safe.
// All data and numeric rules are loaded from PartKitRules.json and PartKitTextures.json.
// Randomness flows exclusively through colony::Rng with dedicated streams per pass.
//
// Coordinates: metres, +X forward (muzzle / nose), +Y right, +Z up.
// Ground vehicles and landed aircraft rest on z = 0.

#include "ColonySim/Api.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace colony {
namespace partkits {

enum class TechLevel : uint8_t {
    Neolithic = 0,
    Industrial = 1,
    Spacer = 2
};

enum class Rarity : uint8_t {
    Common = 0,
    Uncommon = 1,
    Rare = 2,
    Relic = 3
};

enum class AssetKind : uint8_t {
    Gun = 0,
    Vehicle = 1
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Aabb {
    Vec3 minV{};
    Vec3 maxV{};
};

struct SocketDef {
    std::string name;
    Vec3 pos{};
    Vec3 rotDeg{};
};

struct VisualShape {
    std::string shape;  // "box", "cylinder", "cylinderX", "cylinderY"
    Vec3 at{};
    Vec3 size{};        // for box
    float radius = 0.0f;
    float height = 0.0f;
    std::string role;   // "metal", "furniture", "accent", "optic", "dark", "emissive", "primary", "secondary"
};

struct StatMods {
    float accuracyTouchDelta = 0.0f;
    float accuracyShortDelta = 0.0f;
    float accuracyMediumDelta = 0.0f;
    float accuracyLongDelta = 0.0f;
    float accuracyFactor = 1.0f;
    float rangeFactor = 1.0f;
    float cooldownFactor = 1.0f;
    float warmupFactor = 1.0f;
    float recoilFactor = 1.0f;
    float magazineFactor = 1.0f;
    float reloadFactor = 1.0f;
    float maxHpFactor = 1.0f;
    float armorDelta = 0.0f;
    float maxSpeedFactor = 1.0f;
    float accelFactor = 1.0f;
    float rollGDelta = 0.0f;
    float cargoCapacityDeltaKg = 0.0f;
    float massDeltaKg = 0.0f;
    float valueFactor = 1.0f;
};

struct PartDef {
    std::string id;
    std::string label;
    std::string slot;
    std::vector<std::string> families;
    TechLevel techLevel = TechLevel::Industrial;
    Rarity rarity = Rarity::Common;
    std::string attachSocket;
    std::string meshAsset;
    bool reusedMesh = false;
    std::string reusesWeaponPartDef;
    std::string reusesMegascansPropId;
    std::string mountedWeaponDef;
    Aabb bounds{};
    std::vector<Aabb> clearanceBoxes;
    std::vector<SocketDef> sockets;
    std::vector<VisualShape> visualShapes;
    StatMods stats{};
    std::vector<std::string> tags;
    std::vector<std::string> requiresTags;
    std::vector<std::string> excludesTags;
    std::vector<std::string> factions;
};

struct GunBaseline {
    std::string defName;
    std::string label;
    std::string weaponSlot;  // "Primary" or "Sidearm"
    bool twoHanded = false;
    std::string existingModel;
    std::vector<std::string> existingParts;
    float mass = 3.0f;
    float marketValue = 300.0f;
    float rangedWeaponCooldown = 45.0f;
    float accuracyTouch = 0.7f;
    float accuracyShort = 0.7f;
    float accuracyMedium = 0.6f;
    float accuracyLong = 0.45f;
    float range = 25.0f;
    float warmupTime = 30.0f;
    int burstShotCount = 1;
    int magazineSize = 15;
    float reloadTime = 90.0f;
    float recoilPerShot = 0.015f;
};

struct GunStatBounds {
    float accuracyMin = 0.1f;
    float accuracyMax = 0.99f;
    float rangeMin = 8.0f;
    float rangeMax = 60.0f;
    float cooldownMin = 15.0f;
    float cooldownMax = 150.0f;
    float warmupMin = 5.0f;
    float warmupMax = 150.0f;
    float massMin = 0.5f;
    float massMax = 20.0f;
    float valueFactorMin = 0.7f;
    float valueFactorMax = 2.5f;
    int magazineMin = 1;
    int magazineMax = 400;
    float reloadMin = 30.0f;
    float reloadMax = 350.0f;
};

struct GunFamilyDef {
    std::string id;
    std::string label;
    std::vector<GunBaseline> parents;
    std::vector<std::string> slotOrder;
    std::vector<std::string> optionalSlots;
    GunStatBounds statBounds{};
};

struct VehicleBaseline {
    std::string defName;
    std::string label;
    bool ground = true;
    bool rideable = true;
    bool lean = false;
    int passengers = 0;
    std::string existingModel;
    std::vector<std::string> existingParts;
    Vec3 boxSizeM{};
    float mass = 500.0f;
    float marketValue = 1500.0f;
    float maxHp = 300.0f;
    float armor = 0.1f;
    float maxSpeed = 16.0f;
    float boostSpeed = 22.0f;
    float accel = 5.5f;
    float rollG = 0.85f;
    float wheelBase = 2.0f;
    float cargoCapacityKg = 80.0f;
};

struct VehicleStatBounds {
    float maxHpMin = 100.0f;
    float maxHpMax = 3000.0f;
    float armorMin = 0.0f;
    float armorMax = 0.75f;
    float maxSpeedMin = 8.0f;
    float maxSpeedMax = 60.0f;
    float accelMin = 2.0f;
    float accelMax = 14.0f;
    float rollGMin = 0.6f;
    float rollGMax = 1.3f;
    float massMin = 80.0f;
    float massMax = 18000.0f;
    float cargoMin = 10.0f;
    float cargoMax = 2000.0f;
    float valueFactorMin = 0.7f;
    float valueFactorMax = 2.5f;
};

struct VehicleFamilyDef {
    std::string id;
    std::string label;
    std::vector<VehicleBaseline> parents;
    std::vector<std::string> slotOrder;
    std::vector<std::string> optionalSlots;
    VehicleStatBounds statBounds{};
};

struct SurfaceLayerDef {
    std::string id;
    std::string source;
    std::string scanId;
    float tileMetres = 1.0f;
    float roughness = 0.6f;
    float metallic = 0.0f;
    std::array<float, 3> tint{1.0f, 1.0f, 1.0f};
};

struct DecalEntryDef {
    std::string id;
    std::string name;
    std::string role;
    float scaleM = 0.4f;
    float opacityMin = 0.2f;
    float opacityMax = 0.8f;
};

struct GunFinishDef {
    std::string id;
    std::string label;
    std::string metalLayer;
    std::string furnitureLayer;
    std::string accentLayer;
    std::array<float, 3> metalTint{0.2f, 0.2f, 0.22f};
    std::array<float, 3> furnitureTint{0.35f, 0.22f, 0.14f};
    std::array<float, 3> accentTint{0.5f, 0.5f, 0.52f};
    float wearMin = 0.05f;
    float wearMax = 0.40f;
    float rustMin = 0.0f;
    float rustMax = 0.15f;
    float scratchMin = 0.05f;
    float scratchMax = 0.35f;
    TechLevel techLevel = TechLevel::Industrial;
    Rarity rarity = Rarity::Common;
    std::vector<std::string> factions;
    std::vector<std::string> decalPools;
    float valueFactor = 1.0f;
};

struct VehicleLiveryDef {
    std::string id;
    std::string label;
    std::string primaryLayer;
    std::string secondaryLayer;
    std::string trimLayer;
    std::array<float, 3> primaryTint{0.4f, 0.45f, 0.5f};
    std::array<float, 3> secondaryTint{0.6f, 0.58f, 0.55f};
    std::array<float, 3> accentTint{0.7f, 0.4f, 0.15f};
    TechLevel techLevel = TechLevel::Industrial;
    Rarity rarity = Rarity::Common;
    std::vector<std::string> factions;
    std::vector<std::string> decalPools;
    std::string factionMark;
    float valueFactor = 1.0f;
};

struct VehicleDamageDef {
    std::string id;
    std::string label;
    float wearMin = 0.1f;
    float wearMax = 0.4f;
    float rustMin = 0.0f;
    float rustMax = 0.2f;
    float mudMin = 0.0f;
    float mudMax = 0.3f;
    float scratchMin = 0.1f;
    float scratchMax = 0.4f;
    float dentSeverity = 0.0f;
    int decalCountMin = 1;
    int decalCountMax = 3;
    std::vector<std::string> decalPools;
    float hpFactor = 1.0f;
    float valueFactor = 1.0f;
    Rarity rarity = Rarity::Common;
    TechLevel techLevel = TechLevel::Industrial;
    std::vector<std::string> factions;
};

struct WealthBandDef {
    std::string id;
    float maxWealth = 30000.0f;
    std::array<float, 4> rarityWeights{70.0f, 22.0f, 7.0f, 1.0f};
    float wearBias = 0.0f;
    float statBudgetScale = 1.0f;
    TechLevel maxTech = TechLevel::Industrial;
};

struct FactionProfile {
    std::string id;
    std::string label;
    TechLevel techLevel = TechLevel::Industrial;
    TechLevel maxTech = TechLevel::Industrial;
    float wearShift = 0.0f;
    float rustShift = 0.0f;
    float mudShift = 0.0f;
    std::vector<std::string> preferredTags;
    std::vector<std::string> forbiddenTags;
    std::vector<std::string> preferredFinishes;
    std::vector<std::string> preferredLiveries;
    std::vector<std::string> preferredDamageStates;
    std::string namingPool;
};

struct NamingPool {
    std::vector<std::string> makers;
    std::vector<std::string> patterns;
};

struct NamingRules {
    std::map<std::string, NamingPool> pools;
    std::map<std::string, std::vector<std::string>> gunRoleModifiers;
    std::map<std::string, std::vector<std::string>> vehicleRoleModifiers;
    std::vector<std::string> seriesCodes;
};

struct Catalog {
    int version = 1;
    float clearanceMarginM = 0.001f;
    float snapToleranceM = 0.015f;
    int maxRetriesPerSlot = 16;
    int defaultVariantsPerParent = 12;
    std::array<float, 4> rarityBaseWeights{60.0f, 28.0f, 10.0f, 2.0f};
    float factionPreferenceBoost = 2.4f;
    std::map<std::string, float> optionalSlotAttachChance;
    std::vector<WealthBandDef> wealthBands;
    std::map<std::string, FactionProfile> factions;
    NamingRules naming{};
    std::map<std::string, GunFamilyDef> gunFamilies;
    std::vector<PartDef> gunParts;
    std::map<std::string, VehicleFamilyDef> vehicleFamilies;
    std::vector<PartDef> vehicleParts;

    // From PartKitTextures.json
    std::map<std::string, SurfaceLayerDef> surfaceLayers;
    std::map<std::string, std::vector<DecalEntryDef>> decalPools;
    std::vector<GunFinishDef> gunFinishes;
    std::vector<VehicleLiveryDef> vehicleLiveries;
    std::vector<VehicleDamageDef> vehicleDamageStates;
};

struct DecalPlacement {
    std::string decalId;
    std::string pool;
    std::string role;
    std::string targetPartId;
    Vec3 localPos{};
    float yawDeg = 0.0f;
    float scaleM = 0.35f;
    float opacity = 0.5f;
};

struct VisualAttachment {
    std::string partId;
    std::string label;
    std::string slot;
    std::string parentPartId;
    std::string parentSocket;
    std::string meshAsset;
    bool reusedMesh = false;
    Vec3 pos{};
    Vec3 rotDeg{};
    Vec3 scale{1.0f, 1.0f, 1.0f};
    std::vector<Aabb> worldClearanceBoxes;
    std::vector<VisualShape> visualShapes;
    std::string materialLayer;
    std::array<float, 3> tint{1.0f, 1.0f, 1.0f};
    float wear = 0.0f;
    float rust = 0.0f;
    float mud = 0.0f;
    float scratches = 0.0f;
};

struct GunComputedStats {
    float mass = 0.0f;
    float marketValue = 0.0f;
    float rangedWeaponCooldown = 0.0f;
    float accuracyTouch = 0.0f;
    float accuracyShort = 0.0f;
    float accuracyMedium = 0.0f;
    float accuracyLong = 0.0f;
    float range = 0.0f;
    float warmupTime = 0.0f;
    int burstShotCount = 1;
    int magazineSize = 1;
    float reloadTime = 0.0f;
    float recoilPerShot = 0.0f;
    float valueFactor = 1.0f;
};

struct VehicleComputedStats {
    float mass = 0.0f;
    float marketValue = 0.0f;
    float maxHp = 0.0f;
    float armor = 0.0f;
    float maxSpeed = 0.0f;
    float boostSpeed = 0.0f;
    float accel = 0.0f;
    float rollG = 0.0f;
    float wheelBase = 0.0f;
    float cargoCapacityKg = 0.0f;
    float valueFactor = 1.0f;
    std::string mountedWeaponDef;
};

struct GunVariant {
    uint64_t seed = 0;
    std::string defName;
    std::string parentDefName;
    std::string familyId;
    std::string factionId;
    std::string wealthBandId;
    std::string displayName;
    Rarity rarity = Rarity::Common;
    TechLevel techLevel = TechLevel::Industrial;
    std::string finishId;
    std::string metalLayer;
    std::string furnitureLayer;
    std::string accentLayer;
    std::array<float, 3> metalTint{0.2f, 0.2f, 0.22f};
    std::array<float, 3> furnitureTint{0.35f, 0.22f, 0.14f};
    std::array<float, 3> accentTint{0.5f, 0.5f, 0.52f};
    float wear = 0.0f;
    float rust = 0.0f;
    float scratches = 0.0f;
    GunComputedStats stats{};
    std::vector<VisualAttachment> attachments;
    std::vector<DecalPlacement> decals;
    std::string partSignature;
};

struct VehicleVariant {
    uint64_t seed = 0;
    std::string defName;
    std::string parentDefName;
    std::string familyId;
    std::string factionId;
    std::string wealthBandId;
    std::string displayName;
    Rarity rarity = Rarity::Common;
    TechLevel techLevel = TechLevel::Industrial;
    std::string liveryId;
    std::string damageStateId;
    std::string factionMark;
    std::string primaryLayer;
    std::string secondaryLayer;
    std::string trimLayer;
    std::array<float, 3> primaryTint{0.4f, 0.45f, 0.5f};
    std::array<float, 3> secondaryTint{0.6f, 0.58f, 0.55f};
    std::array<float, 3> accentTint{0.7f, 0.4f, 0.15f};
    float wear = 0.0f;
    float rust = 0.0f;
    float mud = 0.0f;
    float scratches = 0.0f;
    float dentSeverity = 0.0f;
    VehicleComputedStats stats{};
    std::vector<VisualAttachment> attachments;
    std::vector<DecalPlacement> decals;
    std::string partSignature;
};

struct VariantRequest {
    uint64_t seed = 1;
    std::string parentDefName;   // exact existing Things defName, OR empty to select by familyId
    std::string familyId;        // optional if parentDefName is provided
    std::string factionId = "Colony";
    float colonyWealth = 50000.0f;
};

struct ValidationReport {
    bool valid = true;
    int overlapCount = 0;
    int missingSocketCount = 0;
    int detachedPartCount = 0;
    int statOutOfBoundsCount = 0;
    int missingAssetCount = 0;
    std::vector<std::string> errors;
};

COLONY_API const char* techLevelName(TechLevel t);
COLONY_API const char* rarityName(Rarity r);
COLONY_API bool parseTechLevel(const std::string& s, TechLevel& out);
COLONY_API bool parseRarity(const std::string& s, Rarity& out);

COLONY_API bool loadCatalogFromText(const std::string& rulesJsonText,
                                    const std::string& texturesJsonText,
                                    Catalog& out,
                                    std::string& error);
COLONY_API bool loadCatalog(const std::string& rulesJsonPath,
                            const std::string& texturesJsonPath,
                            Catalog& out,
                            std::string& error);

COLONY_API GunVariant generateGunVariant(const Catalog& catalog, const VariantRequest& req);
COLONY_API VehicleVariant generateVehicleVariant(const Catalog& catalog, const VariantRequest& req);

COLONY_API std::vector<GunVariant> generateLoadTimeGunVariants(const Catalog& catalog,
                                                               uint64_t worldSeed,
                                                               int variantsPerParent = 0);
COLONY_API std::vector<VehicleVariant> generateLoadTimeVehicleVariants(const Catalog& catalog,
                                                                       uint64_t worldSeed,
                                                                       int variantsPerParent = 0);

COLONY_API GunVariant pickRaiderGunVariant(const Catalog& catalog,
                                           const std::string& factionId,
                                           float colonyWealth,
                                           const std::string& weaponSlot,
                                           uint64_t seed);

COLONY_API std::vector<GunVariant> pickTraderStockGuns(const Catalog& catalog,
                                                       const std::string& factionId,
                                                       float colonyWealth,
                                                       int count,
                                                       uint64_t seed);

COLONY_API VehicleVariant pickFactionVehicleVariant(const Catalog& catalog,
                                                    const std::string& factionId,
                                                    float colonyWealth,
                                                    const std::string& familyIdOrEmpty,
                                                    uint64_t seed);

COLONY_API ValidationReport validateGunVariant(const Catalog& catalog, const GunVariant& variant);
COLONY_API ValidationReport validateVehicleVariant(const Catalog& catalog, const VehicleVariant& variant);

COLONY_API std::string gunVariantToThingDefJson(const GunVariant& variant);
COLONY_API std::string gunCatalogToThingDefsJson(const std::vector<GunVariant>& variants);
COLONY_API std::string vehicleVariantToThingDefJson(const VehicleVariant& variant);
COLONY_API std::string vehicleCatalogToThingDefsJson(const std::vector<VehicleVariant>& variants);
COLONY_API std::string previewSceneToJson(const std::vector<GunVariant>& guns,
                                          const std::vector<VehicleVariant>& vehicles);

}  // namespace partkits
}  // namespace colony
