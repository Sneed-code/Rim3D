#include "PartKit.h"

#include "ColonySim/Random.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <utility>

#ifndef JSON_NOEXCEPTION
#define JSON_NOEXCEPTION
#endif
#include "nlohmann/json.hpp"

namespace colony {
namespace partkits {

namespace {

using PartKitJson = nlohmann::json;

// Stream ids per generation pass so adding a feature in one pass never shifts another pass's draws.
constexpr uint64_t kPartKitStreamParts = 101ULL;
constexpr uint64_t kPartKitStreamFinish = 202ULL;
constexpr uint64_t kPartKitStreamDecals = 303ULL;
constexpr uint64_t kPartKitStreamNaming = 404ULL;
constexpr uint64_t kPartKitStreamLoadout = 505ULL;

float partKitClamp(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

int partKitClampInt(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

uint64_t partKitHashString(const std::string& s) {
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : s) {
        h ^= static_cast<uint64_t>(c);
        h *= 1099511628211ULL;
    }
    return colony::splitMix64(h);
}

bool partKitReadFileText(const std::string& path, std::string& out, std::string& error) {
    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (!ifs.is_open()) {
        error = "Failed to open file: " + path;
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    if (!ifs.good() && !ifs.eof()) {
        error = "Failed to read file: " + path;
        return false;
    }
    out = oss.str();
    return true;
}

float partKitFloat(const PartKitJson& obj, const char* key, float fallback = 0.0f) {
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_number()) return fallback;
    return static_cast<float>(it->get<double>());
}

int partKitInt(const PartKitJson& obj, const char* key, int fallback = 0) {
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_number()) return fallback;
    return static_cast<int>(it->get<int64_t>());
}

bool partKitBool(const PartKitJson& obj, const char* key, bool fallback = false) {
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_boolean()) return fallback;
    return it->get<bool>();
}

std::string partKitString(const PartKitJson& obj, const char* key, const std::string& fallback = std::string()) {
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) return fallback;
    return it->get<std::string>();
}

Vec3 partKitVec3(const PartKitJson& obj, const char* key, Vec3 fallback = {}) {
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_array() || it->size() < 3) return fallback;
    Vec3 v{};
    v.x = static_cast<float>((*it)[0].get<double>());
    v.y = static_cast<float>((*it)[1].get<double>());
    v.z = static_cast<float>((*it)[2].get<double>());
    return v;
}

std::array<float, 3> partKitColor3(const PartKitJson& obj, const char* key, std::array<float, 3> fallback) {
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_array() || it->size() < 3) return fallback;
    return {static_cast<float>((*it)[0].get<double>()),
            static_cast<float>((*it)[1].get<double>()),
            static_cast<float>((*it)[2].get<double>())};
}

std::vector<std::string> partKitStringList(const PartKitJson& obj, const char* key) {
    std::vector<std::string> out;
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_array()) return out;
    for (const auto& elem : *it) {
        if (elem.is_string()) {
            out.push_back(elem.get<std::string>());
        }
    }
    return out;
}

bool partKitHasString(const std::vector<std::string>& list, const std::string& needle) {
    return std::find(list.begin(), list.end(), needle) != list.end();
}

Vec3 partKitAdd(Vec3 a, Vec3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

Aabb partKitTranslateAabb(const Aabb& box, Vec3 offset) {
    return {partKitAdd(box.minV, offset), partKitAdd(box.maxV, offset)};
}

bool partKitAabbOverlap(const Aabb& a, const Aabb& b, float margin) {
    // Strictly overlapping beyond tolerance margin on all 3 axes.
    const bool ox = (a.minV.x + margin) < b.maxV.x && (b.minV.x + margin) < a.maxV.x;
    const bool oy = (a.minV.y + margin) < b.maxV.y && (b.minV.y + margin) < a.maxV.y;
    const bool oz = (a.minV.z + margin) < b.maxV.z && (b.minV.z + margin) < a.maxV.z;
    return ox && oy && oz;
}

bool partKitBoxesCollide(const std::vector<Aabb>& lhs, const std::vector<Aabb>& rhs, float margin) {
    for (const Aabb& a : lhs) {
        for (const Aabb& b : rhs) {
            if (partKitAabbOverlap(a, b, margin)) {
                return true;
            }
        }
    }
    return false;
}

PartDef partKitParsePart(const PartKitJson& jp) {
    PartDef p{};
    p.id = partKitString(jp, "id");
    p.label = partKitString(jp, "label");
    p.slot = partKitString(jp, "slot");
    p.families = partKitStringList(jp, "families");
    parseTechLevel(partKitString(jp, "techLevel", "Industrial"), p.techLevel);
    parseRarity(partKitString(jp, "rarity", "Common"), p.rarity);
    p.attachSocket = partKitString(jp, "attachSocket", "root");
    p.meshAsset = partKitString(jp, "meshAsset");
    p.reusedMesh = partKitBool(jp, "reusedMesh", false);
    p.reusesWeaponPartDef = partKitString(jp, "reusesWeaponPartDef");
    p.reusesMegascansPropId = partKitString(jp, "reusesMegascansPropId");
    p.mountedWeaponDef = partKitString(jp, "mountedWeaponDef");
    p.bounds.minV = partKitVec3(jp, "boundsMin");
    p.bounds.maxV = partKitVec3(jp, "boundsMax");

    auto cbIt = jp.find("clearanceBoxes");
    if (cbIt != jp.end() && cbIt->is_array()) {
        for (const auto& jb : *cbIt) {
            Aabb b{};
            b.minV = partKitVec3(jb, "min");
            b.maxV = partKitVec3(jb, "max");
            p.clearanceBoxes.push_back(b);
        }
    }
    if (p.clearanceBoxes.empty()) {
        const float dx = p.bounds.maxV.x - p.bounds.minV.x;
        const float dy = p.bounds.maxV.y - p.bounds.minV.y;
        const float dz = p.bounds.maxV.z - p.bounds.minV.z;
        if (dx > 0.0f || dy > 0.0f || dz > 0.0f) {
            p.clearanceBoxes.push_back(p.bounds);
        }
    }

    auto sockIt = jp.find("sockets");
    if (sockIt != jp.end() && sockIt->is_array()) {
        for (const auto& js : *sockIt) {
            SocketDef sd{};
            sd.name = partKitString(js, "name");
            sd.pos = partKitVec3(js, "pos");
            sd.rotDeg = partKitVec3(js, "rotDeg");
            p.sockets.push_back(sd);
        }
    }

    auto vsIt = jp.find("visualShapes");
    if (vsIt != jp.end() && vsIt->is_array()) {
        for (const auto& jv : *vsIt) {
            VisualShape vs{};
            vs.shape = partKitString(jv, "shape", "box");
            vs.at = partKitVec3(jv, "at");
            vs.size = partKitVec3(jv, "size");
            vs.radius = partKitFloat(jv, "radius", 0.0f);
            vs.height = partKitFloat(jv, "height", 0.0f);
            vs.role = partKitString(jv, "role", "metal");
            p.visualShapes.push_back(vs);
        }
    }

    auto stIt = jp.find("stats");
    if (stIt != jp.end() && stIt->is_object()) {
        p.stats.accuracyTouchDelta = partKitFloat(*stIt, "accuracyTouchDelta", 0.0f);
        p.stats.accuracyShortDelta = partKitFloat(*stIt, "accuracyShortDelta", 0.0f);
        p.stats.accuracyMediumDelta = partKitFloat(*stIt, "accuracyMediumDelta", 0.0f);
        p.stats.accuracyLongDelta = partKitFloat(*stIt, "accuracyLongDelta", 0.0f);
        p.stats.accuracyFactor = partKitFloat(*stIt, "accuracyFactor", 1.0f);
        p.stats.rangeFactor = partKitFloat(*stIt, "rangeFactor", 1.0f);
        p.stats.cooldownFactor = partKitFloat(*stIt, "cooldownFactor", 1.0f);
        p.stats.warmupFactor = partKitFloat(*stIt, "warmupFactor", 1.0f);
        p.stats.recoilFactor = partKitFloat(*stIt, "recoilFactor", 1.0f);
        p.stats.magazineFactor = partKitFloat(*stIt, "magazineFactor", 1.0f);
        p.stats.reloadFactor = partKitFloat(*stIt, "reloadFactor", 1.0f);
        p.stats.maxHpFactor = partKitFloat(*stIt, "maxHpFactor", 1.0f);
        p.stats.armorDelta = partKitFloat(*stIt, "armorDelta", 0.0f);
        p.stats.maxSpeedFactor = partKitFloat(*stIt, "maxSpeedFactor", 1.0f);
        p.stats.accelFactor = partKitFloat(*stIt, "accelFactor", 1.0f);
        p.stats.rollGDelta = partKitFloat(*stIt, "rollGDelta", 0.0f);
        p.stats.cargoCapacityDeltaKg = partKitFloat(*stIt, "cargoCapacityDeltaKg", 0.0f);
        p.stats.massDeltaKg = partKitFloat(*stIt, "massDeltaKg", 0.0f);
        p.stats.valueFactor = partKitFloat(*stIt, "valueFactor", 1.0f);
    }

    p.tags = partKitStringList(jp, "tags");
    p.requiresTags = partKitStringList(jp, "requiresTags");
    p.excludesTags = partKitStringList(jp, "excludesTags");
    p.factions = partKitStringList(jp, "factions");
    return p;
}

const WealthBandDef& partKitSelectWealthBand(const Catalog& cat, float wealth) {
    for (const auto& wb : cat.wealthBands) {
        if (wealth <= wb.maxWealth) {
            return wb;
        }
    }
    return cat.wealthBands.back();
}

const FactionProfile& partKitSelectFaction(const Catalog& cat, const std::string& factionId) {
    auto it = cat.factions.find(factionId);
    if (it != cat.factions.end()) {
        return it->second;
    }
    auto col = cat.factions.find("Colony");
    if (col != cat.factions.end()) {
        return col->second;
    }
    return cat.factions.begin()->second;
}

struct PartKitPlacedSocket {
    std::string partId;
    std::string socketName;
    Vec3 worldPos{};
    Vec3 worldRotDeg{};
};

size_t partKitWeightedPick(const std::vector<float>& weights, colony::Rng& rng) {
    float total = 0.0f;
    for (float w : weights) {
        if (w > 0.0f) total += w;
    }
    if (total <= 0.0f) {
        return 0;
    }
    float r = rng.unit() * total;
    for (size_t i = 0; i < weights.size(); ++i) {
        if (weights[i] <= 0.0f) continue;
        if (r < weights[i]) {
            return i;
        }
        r -= weights[i];
    }
    return weights.size() - 1;
}

float partKitScorePart(const Catalog& cat,
                       const PartDef& part,
                       const FactionProfile& faction,
                       const WealthBandDef& band,
                       bool strictTech) {
    const uint8_t allowedMaxTech = static_cast<uint8_t>(std::max(faction.maxTech, band.maxTech));
    const uint8_t factionCapTech = static_cast<uint8_t>(faction.maxTech);
    const uint8_t partTech = static_cast<uint8_t>(part.techLevel);

    if (strictTech) {
        if (partTech > factionCapTech) return 0.0f;
        if (partTech > allowedMaxTech) return 0.0f;
        for (const auto& ftag : faction.forbiddenTags) {
            if (partKitHasString(part.tags, ftag)) return 0.0f;
        }
    }

    const size_t rIdx = static_cast<size_t>(part.rarity);
    float w = band.rarityWeights[rIdx > 3 ? 3 : rIdx];
    if (w < 0.1f) w = 0.1f;

    // Faction tech alignment bonus
    if (part.techLevel == faction.techLevel) {
        w *= 1.35f;
    }

    // Faction preferred tags boost
    for (const auto& ptag : faction.preferredTags) {
        if (partKitHasString(part.tags, ptag)) {
            w *= 1.25f;
        }
    }

    if (!part.factions.empty()) {
        if (partKitHasString(part.factions, faction.id)) {
            w *= cat.factionPreferenceBoost;
        } else if (strictTech) {
            w *= 0.25f;
        }
    }

    return w;
}

bool partKitTagsCompatible(const PartDef& cand, const std::set<std::string>& activeTags) {
    for (const auto& req : cand.requiresTags) {
        if (activeTags.find(req) == activeTags.end()) {
            return false;
        }
    }
    for (const auto& exc : cand.excludesTags) {
        if (activeTags.find(exc) != activeTags.end()) {
            return false;
        }
    }
    return true;
}

const PartKitPlacedSocket* partKitFindSocket(const std::vector<PartKitPlacedSocket>& sockets,
                                             const std::string& socketName) {
    for (const auto& s : sockets) {
        if (s.socketName == socketName) {
            return &s;
        }
    }
    return nullptr;
}

bool partKitCanPlacePart(const PartDef& cand,
                         const std::vector<PartKitPlacedSocket>& openSockets,
                         const std::vector<VisualAttachment>& placed,
                         float clearanceMargin,
                         Vec3& outWorldPos,
                         Vec3& outWorldRot,
                         std::string& outParentPartId,
                         std::vector<Aabb>& outWorldBoxes) {
    if (cand.attachSocket == "root") {
        outWorldPos = {0.0f, 0.0f, 0.0f};
        outWorldRot = {0.0f, 0.0f, 0.0f};
        outParentPartId.clear();
    } else {
        const PartKitPlacedSocket* sockPtr = partKitFindSocket(openSockets, cand.attachSocket);
        if (sockPtr == nullptr) {
            return false;
        }
        outWorldPos = sockPtr->worldPos;
        outWorldRot = sockPtr->worldRotDeg;
        outParentPartId = sockPtr->partId;
    }

    outWorldBoxes.clear();
    outWorldBoxes.reserve(cand.clearanceBoxes.size());
    for (const Aabb& localBox : cand.clearanceBoxes) {
        outWorldBoxes.push_back(partKitTranslateAabb(localBox, outWorldPos));
    }

    for (const VisualAttachment& existing : placed) {
        if (partKitBoxesCollide(outWorldBoxes, existing.worldClearanceBoxes, clearanceMargin)) {
            return false;
        }
    }
    return true;
}

std::string partKitRoleColorLayer(const std::string& slot,
                                  const GunFinishDef& fin,
                                  std::array<float, 3>& outTint) {
    if (slot == "Stock" || slot == "Grip" || slot == "Handguard") {
        outTint = fin.furnitureTint;
        return fin.furnitureLayer;
    }
    if (slot == "Sight" || slot == "Muzzle" || slot == "RailAccessory" || slot == "Magazine") {
        outTint = fin.accentTint;
        return fin.accentLayer;
    }
    outTint = fin.metalTint;
    return fin.metalLayer;
}

std::string partKitVehColorLayer(const std::string& slot,
                                 const VehicleLiveryDef& liv,
                                 std::array<float, 3>& outTint) {
    if (slot == "BodyPanels") {
        outTint = liv.primaryTint;
        return liv.primaryLayer;
    }
    if (slot == "ArmourPlates" || slot == "RoofRackCargo" || slot == "BullBars") {
        outTint = liv.secondaryTint;
        return liv.secondaryLayer;
    }
    outTint = liv.accentTint;
    return liv.trimLayer;
}

Rarity partKitComputeOverallRarity(const std::vector<Rarity>& partRarities) {
    int rareCount = 0;
    int uncommonCount = 0;
    for (Rarity r : partRarities) {
        if (r == Rarity::Relic) return Rarity::Relic;
        if (r == Rarity::Rare) ++rareCount;
        if (r == Rarity::Uncommon) ++uncommonCount;
    }
    if (rareCount >= 1) return Rarity::Rare;
    if (uncommonCount >= 2) return Rarity::Uncommon;
    return Rarity::Common;
}

std::string partKitFormatHex8(uint64_t val) {
    char buf[20];
    std::snprintf(buf, sizeof(buf), "%08X", static_cast<unsigned int>(val & 0xFFFFFFFFULL));
    return std::string(buf);
}

std::string partKitBuildGunName(const Catalog& cat,
                                const FactionProfile& faction,
                                const std::string& parentLabel,
                                const std::set<std::string>& activeTags,
                                colony::Rng& rng) {
    auto poolIt = cat.naming.pools.find(faction.namingPool);
    if (poolIt == cat.naming.pools.end()) {
        poolIt = cat.naming.pools.begin();
    }
    const NamingPool& pool = poolIt->second;

    std::string maker = pool.makers.empty() ? "Fray" : pool.makers[rng.below(static_cast<uint32_t>(pool.makers.size()))];
    std::string roleMod;
    for (const auto& kv : cat.naming.gunRoleModifiers) {
        if (activeTags.find(kv.first) != activeTags.end() && !kv.second.empty()) {
            roleMod = kv.second[rng.below(static_cast<uint32_t>(kv.second.size()))];
            break;
        }
    }
    if (roleMod.empty() && !pool.patterns.empty()) {
        roleMod = pool.patterns[rng.below(static_cast<uint32_t>(pool.patterns.size()))];
    }

    std::string code;
    if (!cat.naming.seriesCodes.empty() && rng.unit() < 0.65f) {
        code = " " + cat.naming.seriesCodes[rng.below(static_cast<uint32_t>(cat.naming.seriesCodes.size()))];
    }
    return maker + " " + roleMod + " " + parentLabel + code;
}

std::string partKitBuildVehicleName(const Catalog& cat,
                                    const FactionProfile& faction,
                                    const std::string& parentLabel,
                                    const std::set<std::string>& activeTags,
                                    colony::Rng& rng) {
    auto poolIt = cat.naming.pools.find(faction.namingPool);
    if (poolIt == cat.naming.pools.end()) {
        poolIt = cat.naming.pools.begin();
    }
    const NamingPool& pool = poolIt->second;

    std::string maker = pool.makers.empty() ? "Fray" : pool.makers[rng.below(static_cast<uint32_t>(pool.makers.size()))];
    std::string roleMod;
    for (const auto& kv : cat.naming.vehicleRoleModifiers) {
        if (activeTags.find(kv.first) != activeTags.end() && !kv.second.empty()) {
            roleMod = kv.second[rng.below(static_cast<uint32_t>(kv.second.size()))];
            break;
        }
    }
    if (roleMod.empty() && !pool.patterns.empty()) {
        roleMod = pool.patterns[rng.below(static_cast<uint32_t>(pool.patterns.size()))];
    }

    std::string code;
    if (!cat.naming.seriesCodes.empty() && rng.unit() < 0.65f) {
        code = " " + cat.naming.seriesCodes[rng.below(static_cast<uint32_t>(cat.naming.seriesCodes.size()))];
    }
    return maker + " " + roleMod + " " + parentLabel + code;
}

void partKitScatterDecals(const Catalog& cat,
                          const std::vector<std::string>& poolNames,
                          const std::vector<VisualAttachment>& attachments,
                          int minCount,
                          int maxCount,
                          float scaleFactor,
                          colony::Rng& rng,
                          std::vector<DecalPlacement>& outDecals) {
    if (poolNames.empty() || attachments.empty() || maxCount <= 0) return;
    std::vector<std::string> validPools;
    for (const auto& pn : poolNames) {
        auto it = cat.decalPools.find(pn);
        if (it != cat.decalPools.end() && !it->second.empty()) {
            validPools.push_back(pn);
        }
    }
    if (validPools.empty()) return;

    const int span = std::max(1, maxCount - minCount + 1);
    const int count = minCount + static_cast<int>(rng.below(static_cast<uint32_t>(span)));

    // Prefer large hull/receiver panels for decals so markings never float off tiny headlights or barrels
    std::vector<const VisualAttachment*> surfaceTargets;
    for (const auto& att : attachments) {
        if (att.slot == "BodyPanels" || att.slot == "ArmourPlates" || att.slot == "Receiver" || att.slot == "Handguard") {
            if (!att.worldClearanceBoxes.empty()) {
                surfaceTargets.push_back(&att);
            }
        }
    }
    if (surfaceTargets.empty()) {
        for (const auto& att : attachments) {
            surfaceTargets.push_back(&att);
        }
    }

    for (int i = 0; i < count; ++i) {
        const std::string& chosenPool = validPools[rng.below(static_cast<uint32_t>(validPools.size()))];
        const auto& entries = cat.decalPools.at(chosenPool);
        const DecalEntryDef& entry = entries[rng.below(static_cast<uint32_t>(entries.size()))];
        const VisualAttachment& att = *surfaceTargets[rng.below(static_cast<uint32_t>(surfaceTargets.size()))];

        DecalPlacement dp{};
        dp.decalId = entry.id;
        dp.pool = chosenPool;
        dp.role = entry.role;
        dp.targetPartId = att.partId;
        if (!att.worldClearanceBoxes.empty()) {
            const Aabb& b = att.worldClearanceBoxes[rng.below(static_cast<uint32_t>(att.worldClearanceBoxes.size()))];
            const float dx = b.maxV.x - b.minV.x;
            const float dz = b.maxV.z - b.minV.z;
            dp.localPos.x = rng.range(b.minV.x + dx * 0.25f, b.maxV.x - dx * 0.25f);
            dp.localPos.y = (rng.unit() < 0.5f) ? b.minV.y : b.maxV.y;
            dp.localPos.z = rng.range(b.minV.z + dz * 0.25f, b.maxV.z - dz * 0.25f);
        } else {
            dp.localPos = att.pos;
        }
        dp.yawDeg = rng.range(0.0f, 360.0f);
        dp.scaleM = entry.scaleM * scaleFactor;
        dp.opacity = rng.range(entry.opacityMin, entry.opacityMax);
        outDecals.push_back(dp);
    }
}

PartKitJson partKitVec3Json(Vec3 v) {
    return PartKitJson::array({v.x, v.y, v.z});
}

PartKitJson partKitColor3Json(const std::array<float, 3>& c) {
    return PartKitJson::array({c[0], c[1], c[2]});
}

PartKitJson partKitAttachmentsJson(const std::vector<VisualAttachment>& atts, bool includePreviewGeometry) {
    PartKitJson arr = PartKitJson::array();
    for (const auto& a : atts) {
        PartKitJson jo = {
            {"partId", a.partId},
            {"label", a.label},
            {"slot", a.slot},
            {"parentPartId", a.parentPartId},
            {"parentSocket", a.parentSocket},
            {"meshAsset", a.meshAsset},
            {"reusedMesh", a.reusedMesh},
            {"pos", partKitVec3Json(a.pos)},
            {"rotDeg", partKitVec3Json(a.rotDeg)},
            {"scale", partKitVec3Json(a.scale)},
            {"materialLayer", a.materialLayer},
            {"tint", partKitColor3Json(a.tint)},
            {"wear", a.wear},
            {"rust", a.rust},
            {"mud", a.mud},
            {"scratches", a.scratches}
        };
        if (includePreviewGeometry) {
            PartKitJson shapes = PartKitJson::array();
            for (const auto& s : a.visualShapes) {
                shapes.push_back({
                    {"shape", s.shape},
                    {"at", partKitVec3Json(s.at)},
                    {"size", partKitVec3Json(s.size)},
                    {"radius", s.radius},
                    {"height", s.height},
                    {"role", s.role}
                });
            }
            jo["visualShapes"] = shapes;
            PartKitJson boxes = PartKitJson::array();
            for (const auto& b : a.worldClearanceBoxes) {
                boxes.push_back({{"min", partKitVec3Json(b.minV)}, {"max", partKitVec3Json(b.maxV)}});
            }
            jo["worldClearanceBoxes"] = boxes;
        }
        arr.push_back(std::move(jo));
    }
    return arr;
}

PartKitJson partKitDecalsJson(const std::vector<DecalPlacement>& decals) {
    PartKitJson arr = PartKitJson::array();
    for (const auto& d : decals) {
        arr.push_back({
            {"decalId", d.decalId},
            {"pool", d.pool},
            {"role", d.role},
            {"targetPartId", d.targetPartId},
            {"pos", partKitVec3Json(d.localPos)},
            {"yawDeg", d.yawDeg},
            {"scaleM", d.scaleM},
            {"opacity", d.opacity}
        });
    }
    return arr;
}

PartKitJson partKitGunDefObject(const GunVariant& v, bool includePreviewGeometry) {
    PartKitJson j = {
        {"defName", v.defName},
        {"parent", v.parentDefName},
        {"label", v.displayName},
        {"stats", {
            {"mass", v.stats.mass},
            {"marketValue", v.stats.marketValue},
            {"rangedWeaponCooldown", v.stats.rangedWeaponCooldown},
            {"accuracyTouch", v.stats.accuracyTouch},
            {"accuracyShort", v.stats.accuracyShort},
            {"accuracyMedium", v.stats.accuracyMedium},
            {"accuracyLong", v.stats.accuracyLong}
        }},
        {"verbs", PartKitJson::array({
            {
                {"range", v.stats.range},
                {"warmupTime", v.stats.warmupTime},
                {"burstShotCount", v.stats.burstShotCount}
            }
        })},
        {"magazineSize", v.stats.magazineSize},
        {"reloadTime", v.stats.reloadTime},
        {"recoilPerShot", v.stats.recoilPerShot},
        {"partKit", {
            {"seed", v.seed},
            {"family", v.familyId},
            {"faction", v.factionId},
            {"wealthBand", v.wealthBandId},
            {"rarity", rarityName(v.rarity)},
            {"techLevel", techLevelName(v.techLevel)},
            {"finishId", v.finishId},
            {"metalLayer", v.metalLayer},
            {"furnitureLayer", v.furnitureLayer},
            {"accentLayer", v.accentLayer},
            {"metalTint", partKitColor3Json(v.metalTint)},
            {"furnitureTint", partKitColor3Json(v.furnitureTint)},
            {"accentTint", partKitColor3Json(v.accentTint)},
            {"wear", v.wear},
            {"rust", v.rust},
            {"scratches", v.scratches},
            {"partSignature", v.partSignature}
        }},
        {"visual", {
            {"kitAttachments", partKitAttachmentsJson(v.attachments, includePreviewGeometry)},
            {"decals", partKitDecalsJson(v.decals)}
        }}
    };
    return j;
}

PartKitJson partKitVehicleDefObject(const VehicleVariant& v, bool includePreviewGeometry) {
    PartKitJson ac = {
        {"maxHp", v.stats.maxHp},
        {"armor", v.stats.armor},
        {"maxSpeed", v.stats.maxSpeed},
        {"boostSpeed", v.stats.boostSpeed},
        {"accel", v.stats.accel},
        {"rollG", v.stats.rollG},
        {"wheelBase", v.stats.wheelBase},
        {"cargoCapacityKg", v.stats.cargoCapacityKg}
    };
    if (!v.stats.mountedWeaponDef.empty()) {
        ac["gun"] = v.stats.mountedWeaponDef;
    }
    PartKitJson j = {
        {"defName", v.defName},
        {"parent", v.parentDefName},
        {"label", v.displayName},
        {"stats", {
            {"mass", v.stats.mass},
            {"marketValue", v.stats.marketValue}
        }},
        {"aircraft", ac},
        {"partKit", {
            {"seed", v.seed},
            {"family", v.familyId},
            {"faction", v.factionId},
            {"wealthBand", v.wealthBandId},
            {"rarity", rarityName(v.rarity)},
            {"techLevel", techLevelName(v.techLevel)},
            {"liveryId", v.liveryId},
            {"damageStateId", v.damageStateId},
            {"factionMark", v.factionMark},
            {"primaryLayer", v.primaryLayer},
            {"secondaryLayer", v.secondaryLayer},
            {"trimLayer", v.trimLayer},
            {"primaryTint", partKitColor3Json(v.primaryTint)},
            {"secondaryTint", partKitColor3Json(v.secondaryTint)},
            {"accentTint", partKitColor3Json(v.accentTint)},
            {"wear", v.wear},
            {"rust", v.rust},
            {"mud", v.mud},
            {"scratches", v.scratches},
            {"dentSeverity", v.dentSeverity},
            {"partSignature", v.partSignature}
        }},
        {"visual", {
            {"kitAttachments", partKitAttachmentsJson(v.attachments, includePreviewGeometry)},
            {"decals", partKitDecalsJson(v.decals)}
        }}
    };
    return j;
}

const PartDef* partKitFindPartById(const std::vector<PartDef>& parts, const std::string& id) {
    for (const auto& p : parts) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

bool partKitDecalExists(const Catalog& cat, const std::string& pool, const std::string& decalId) {
    auto it = cat.decalPools.find(pool);
    if (it == cat.decalPools.end()) return false;
    for (const auto& d : it->second) {
        if (d.id == decalId) return true;
    }
    return false;
}

}  // namespace

const char* techLevelName(TechLevel t) {
    switch (t) {
        case TechLevel::Neolithic: return "Neolithic";
        case TechLevel::Industrial: return "Industrial";
        case TechLevel::Spacer: return "Spacer";
    }
    return "Industrial";
}

const char* rarityName(Rarity r) {
    switch (r) {
        case Rarity::Common: return "Common";
        case Rarity::Uncommon: return "Uncommon";
        case Rarity::Rare: return "Rare";
        case Rarity::Relic: return "Relic";
    }
    return "Common";
}

bool parseTechLevel(const std::string& s, TechLevel& out) {
    if (s == "Neolithic") { out = TechLevel::Neolithic; return true; }
    if (s == "Industrial") { out = TechLevel::Industrial; return true; }
    if (s == "Spacer") { out = TechLevel::Spacer; return true; }
    return false;
}

bool parseRarity(const std::string& s, Rarity& out) {
    if (s == "Common") { out = Rarity::Common; return true; }
    if (s == "Uncommon") { out = Rarity::Uncommon; return true; }
    if (s == "Rare") { out = Rarity::Rare; return true; }
    if (s == "Relic") { out = Rarity::Relic; return true; }
    return false;
}

bool loadCatalogFromText(const std::string& rulesJsonText,
                         const std::string& texturesJsonText,
                         Catalog& out,
                         std::string& error) {
    out = Catalog{};
    const PartKitJson jr = PartKitJson::parse(rulesJsonText, nullptr, false);
    if (jr.is_discarded() || !jr.is_object()) {
        error = "Invalid PartKitRules JSON";
        return false;
    }
    const PartKitJson jt = PartKitJson::parse(texturesJsonText, nullptr, false);
    if (jt.is_discarded() || !jt.is_object()) {
        error = "Invalid PartKitTextures JSON";
        return false;
    }

    // Parse textures first
    auto layIt = jt.find("layers");
    if (layIt != jt.end() && layIt->is_object()) {
        for (auto it = layIt->begin(); it != layIt->end(); ++it) {
            SurfaceLayerDef sl{};
            sl.id = it.key();
            sl.source = partKitString(it.value(), "source");
            sl.scanId = partKitString(it.value(), "id");
            sl.tileMetres = partKitFloat(it.value(), "tileMetres", 1.0f);
            sl.roughness = partKitFloat(it.value(), "roughness", 0.6f);
            sl.metallic = partKitFloat(it.value(), "metallic", 0.0f);
            sl.tint = partKitColor3(it.value(), "tint", {1.0f, 1.0f, 1.0f});
            out.surfaceLayers[sl.id] = sl;
        }
    }

    auto dpIt = jt.find("decalPools");
    if (dpIt != jt.end() && dpIt->is_object()) {
        for (auto it = dpIt->begin(); it != dpIt->end(); ++it) {
            if (!it.value().is_array()) continue;
            std::vector<DecalEntryDef> entries;
            for (const auto& jd : it.value()) {
                DecalEntryDef de{};
                de.id = partKitString(jd, "id");
                de.name = partKitString(jd, "name");
                de.role = partKitString(jd, "role");
                de.scaleM = partKitFloat(jd, "scaleM", 0.4f);
                auto opIt = jd.find("opacityRange");
                if (opIt != jd.end() && opIt->is_array() && opIt->size() >= 2) {
                    de.opacityMin = static_cast<float>((*opIt)[0].get<double>());
                    de.opacityMax = static_cast<float>((*opIt)[1].get<double>());
                }
                entries.push_back(de);
            }
            out.decalPools[it.key()] = std::move(entries);
        }
    }

    auto gfIt = jt.find("gunFinishes");
    if (gfIt != jt.end() && gfIt->is_array()) {
        for (const auto& jf : *gfIt) {
            GunFinishDef f{};
            f.id = partKitString(jf, "id");
            f.label = partKitString(jf, "label");
            f.metalLayer = partKitString(jf, "metalLayer");
            f.furnitureLayer = partKitString(jf, "furnitureLayer");
            f.accentLayer = partKitString(jf, "accentLayer");
            f.metalTint = partKitColor3(jf, "metalTint", {0.2f, 0.2f, 0.22f});
            f.furnitureTint = partKitColor3(jf, "furnitureTint", {0.35f, 0.22f, 0.14f});
            f.accentTint = partKitColor3(jf, "accentTint", {0.5f, 0.5f, 0.52f});
            auto wr = jf.find("wearRange");
            if (wr != jf.end() && wr->is_array() && wr->size() >= 2) {
                f.wearMin = static_cast<float>((*wr)[0].get<double>());
                f.wearMax = static_cast<float>((*wr)[1].get<double>());
            }
            auto rr = jf.find("rustRange");
            if (rr != jf.end() && rr->is_array() && rr->size() >= 2) {
                f.rustMin = static_cast<float>((*rr)[0].get<double>());
                f.rustMax = static_cast<float>((*rr)[1].get<double>());
            }
            auto sr = jf.find("scratchRange");
            if (sr != jf.end() && sr->is_array() && sr->size() >= 2) {
                f.scratchMin = static_cast<float>((*sr)[0].get<double>());
                f.scratchMax = static_cast<float>((*sr)[1].get<double>());
            }
            parseTechLevel(partKitString(jf, "techLevel", "Industrial"), f.techLevel);
            parseRarity(partKitString(jf, "rarity", "Common"), f.rarity);
            f.factions = partKitStringList(jf, "factions");
            f.decalPools = partKitStringList(jf, "decalPools");
            f.valueFactor = partKitFloat(jf, "valueFactor", 1.0f);
            out.gunFinishes.push_back(std::move(f));
        }
    }

    auto vlIt = jt.find("vehicleLiveries");
    if (vlIt != jt.end() && vlIt->is_array()) {
        for (const auto& jl : *vlIt) {
            VehicleLiveryDef l{};
            l.id = partKitString(jl, "id");
            l.label = partKitString(jl, "label");
            l.primaryLayer = partKitString(jl, "primaryLayer");
            l.secondaryLayer = partKitString(jl, "secondaryLayer");
            l.trimLayer = partKitString(jl, "trimLayer");
            l.primaryTint = partKitColor3(jl, "primaryTint", {0.4f, 0.45f, 0.5f});
            l.secondaryTint = partKitColor3(jl, "secondaryTint", {0.6f, 0.58f, 0.55f});
            l.accentTint = partKitColor3(jl, "accentTint", {0.7f, 0.4f, 0.15f});
            parseTechLevel(partKitString(jl, "techLevel", "Industrial"), l.techLevel);
            parseRarity(partKitString(jl, "rarity", "Common"), l.rarity);
            l.factions = partKitStringList(jl, "factions");
            l.decalPools = partKitStringList(jl, "decalPools");
            l.factionMark = partKitString(jl, "factionMark");
            l.valueFactor = partKitFloat(jl, "valueFactor", 1.0f);
            out.vehicleLiveries.push_back(std::move(l));
        }
    }

    auto vdIt = jt.find("vehicleDamageStates");
    if (vdIt != jt.end() && vdIt->is_array()) {
        for (const auto& jd : *vdIt) {
            VehicleDamageDef d{};
            d.id = partKitString(jd, "id");
            d.label = partKitString(jd, "label");
            auto wr = jd.find("wearRange");
            if (wr != jd.end() && wr->is_array() && wr->size() >= 2) {
                d.wearMin = static_cast<float>((*wr)[0].get<double>());
                d.wearMax = static_cast<float>((*wr)[1].get<double>());
            }
            auto rr = jd.find("rustRange");
            if (rr != jd.end() && rr->is_array() && rr->size() >= 2) {
                d.rustMin = static_cast<float>((*rr)[0].get<double>());
                d.rustMax = static_cast<float>((*rr)[1].get<double>());
            }
            auto mr = jd.find("mudRange");
            if (mr != jd.end() && mr->is_array() && mr->size() >= 2) {
                d.mudMin = static_cast<float>((*mr)[0].get<double>());
                d.mudMax = static_cast<float>((*mr)[1].get<double>());
            }
            auto sr = jd.find("scratchRange");
            if (sr != jd.end() && sr->is_array() && sr->size() >= 2) {
                d.scratchMin = static_cast<float>((*sr)[0].get<double>());
                d.scratchMax = static_cast<float>((*sr)[1].get<double>());
            }
            d.dentSeverity = partKitFloat(jd, "dentSeverity", 0.0f);
            auto dc = jd.find("decalCountRange");
            if (dc != jd.end() && dc->is_array() && dc->size() >= 2) {
                d.decalCountMin = static_cast<int>((*dc)[0].get<int64_t>());
                d.decalCountMax = static_cast<int>((*dc)[1].get<int64_t>());
            }
            d.decalPools = partKitStringList(jd, "decalPools");
            d.hpFactor = partKitFloat(jd, "hpFactor", 1.0f);
            d.valueFactor = partKitFloat(jd, "valueFactor", 1.0f);
            parseRarity(partKitString(jd, "rarity", "Common"), d.rarity);
            parseTechLevel(partKitString(jd, "techLevel", "Industrial"), d.techLevel);
            d.factions = partKitStringList(jd, "factions");
            out.vehicleDamageStates.push_back(std::move(d));
        }
    }

    // Parse rules
    out.version = partKitInt(jr, "version", 1);
    out.clearanceMarginM = partKitFloat(jr, "clearanceMarginM", 0.001f);
    out.snapToleranceM = partKitFloat(jr, "snapToleranceM", 0.015f);
    out.maxRetriesPerSlot = partKitInt(jr, "maxRetriesPerSlot", 16);
    out.defaultVariantsPerParent = partKitInt(jr, "defaultVariantsPerParent", 12);
    out.factionPreferenceBoost = partKitFloat(jr, "factionPreferenceBoost", 2.4f);

    auto rbIt = jr.find("rarityBaseWeights");
    if (rbIt != jr.end() && rbIt->is_object()) {
        out.rarityBaseWeights[0] = partKitFloat(*rbIt, "Common", 60.0f);
        out.rarityBaseWeights[1] = partKitFloat(*rbIt, "Uncommon", 28.0f);
        out.rarityBaseWeights[2] = partKitFloat(*rbIt, "Rare", 10.0f);
        out.rarityBaseWeights[3] = partKitFloat(*rbIt, "Relic", 2.0f);
    }

    auto osIt = jr.find("optionalSlotAttachChance");
    if (osIt != jr.end() && osIt->is_object()) {
        for (auto it = osIt->begin(); it != osIt->end(); ++it) {
            if (it.value().is_number()) {
                out.optionalSlotAttachChance[it.key()] = static_cast<float>(it.value().get<double>());
            }
        }
    }

    auto wbIt = jr.find("wealthBands");
    if (wbIt != jr.end() && wbIt->is_array()) {
        for (const auto& jw : *wbIt) {
            WealthBandDef wb{};
            wb.id = partKitString(jw, "id");
            wb.maxWealth = partKitFloat(jw, "maxWealth", 30000.0f);
            auto rw = jw.find("rarityWeights");
            if (rw != jw.end() && rw->is_object()) {
                wb.rarityWeights[0] = partKitFloat(*rw, "Common", 70.0f);
                wb.rarityWeights[1] = partKitFloat(*rw, "Uncommon", 22.0f);
                wb.rarityWeights[2] = partKitFloat(*rw, "Rare", 7.0f);
                wb.rarityWeights[3] = partKitFloat(*rw, "Relic", 1.0f);
            }
            wb.wearBias = partKitFloat(jw, "wearBias", 0.0f);
            wb.statBudgetScale = partKitFloat(jw, "statBudgetScale", 1.0f);
            parseTechLevel(partKitString(jw, "maxTech", "Industrial"), wb.maxTech);
            out.wealthBands.push_back(wb);
        }
    }

    auto facIt = jr.find("factions");
    if (facIt != jr.end() && facIt->is_object()) {
        for (auto it = facIt->begin(); it != facIt->end(); ++it) {
            FactionProfile fp{};
            fp.id = it.key();
            fp.label = partKitString(it.value(), "label", fp.id);
            parseTechLevel(partKitString(it.value(), "techLevel", "Industrial"), fp.techLevel);
            parseTechLevel(partKitString(it.value(), "maxTech", "Industrial"), fp.maxTech);
            fp.wearShift = partKitFloat(it.value(), "wearShift", 0.0f);
            fp.rustShift = partKitFloat(it.value(), "rustShift", 0.0f);
            fp.mudShift = partKitFloat(it.value(), "mudShift", 0.0f);
            fp.preferredTags = partKitStringList(it.value(), "preferredTags");
            fp.forbiddenTags = partKitStringList(it.value(), "forbiddenTags");
            fp.preferredFinishes = partKitStringList(it.value(), "preferredFinishes");
            fp.preferredLiveries = partKitStringList(it.value(), "preferredLiveries");
            fp.preferredDamageStates = partKitStringList(it.value(), "preferredDamageStates");
            fp.namingPool = partKitString(it.value(), "namingPool", "Colony");
            out.factions[fp.id] = std::move(fp);
        }
    }

    auto namIt = jr.find("naming");
    if (namIt != jr.end() && namIt->is_object()) {
        auto poolsIt = namIt->find("pools");
        if (poolsIt != namIt->end() && poolsIt->is_object()) {
            for (auto it = poolsIt->begin(); it != poolsIt->end(); ++it) {
                NamingPool np{};
                np.makers = partKitStringList(it.value(), "makers");
                np.patterns = partKitStringList(it.value(), "patterns");
                out.naming.pools[it.key()] = std::move(np);
            }
        }
        auto gmIt = namIt->find("gunRoleModifiers");
        if (gmIt != namIt->end() && gmIt->is_object()) {
            for (auto it = gmIt->begin(); it != gmIt->end(); ++it) {
                out.naming.gunRoleModifiers[it.key()] = partKitStringList(*gmIt, it.key().c_str());
            }
        }
        auto vmIt = namIt->find("vehicleRoleModifiers");
        if (vmIt != namIt->end() && vmIt->is_object()) {
            for (auto it = vmIt->begin(); it != vmIt->end(); ++it) {
                out.naming.vehicleRoleModifiers[it.key()] = partKitStringList(*vmIt, it.key().c_str());
            }
        }
        out.naming.seriesCodes = partKitStringList(*namIt, "seriesCodes");
    }

    // Gun families
    auto gfamIt = jr.find("gunFamilies");
    if (gfamIt != jr.end() && gfamIt->is_object()) {
        for (auto it = gfamIt->begin(); it != gfamIt->end(); ++it) {
            GunFamilyDef gf{};
            gf.id = it.key();
            gf.label = partKitString(it.value(), "label", gf.id);
            gf.slotOrder = partKitStringList(it.value(), "slotOrder");
            gf.optionalSlots = partKitStringList(it.value(), "optionalSlots");
            auto sb = it.value().find("statBounds");
            if (sb != it.value().end() && sb->is_object()) {
                gf.statBounds.accuracyMin = partKitFloat(*sb, "accuracyMin", 0.1f);
                gf.statBounds.accuracyMax = partKitFloat(*sb, "accuracyMax", 0.99f);
                gf.statBounds.rangeMin = partKitFloat(*sb, "rangeMin", 8.0f);
                gf.statBounds.rangeMax = partKitFloat(*sb, "rangeMax", 60.0f);
                gf.statBounds.cooldownMin = partKitFloat(*sb, "cooldownMin", 15.0f);
                gf.statBounds.cooldownMax = partKitFloat(*sb, "cooldownMax", 150.0f);
                gf.statBounds.warmupMin = partKitFloat(*sb, "warmupMin", 5.0f);
                gf.statBounds.warmupMax = partKitFloat(*sb, "warmupMax", 150.0f);
                gf.statBounds.massMin = partKitFloat(*sb, "massMin", 0.5f);
                gf.statBounds.massMax = partKitFloat(*sb, "massMax", 20.0f);
                gf.statBounds.valueFactorMin = partKitFloat(*sb, "valueFactorMin", 0.7f);
                gf.statBounds.valueFactorMax = partKitFloat(*sb, "valueFactorMax", 2.5f);
                gf.statBounds.magazineMin = partKitInt(*sb, "magazineMin", 1);
                gf.statBounds.magazineMax = partKitInt(*sb, "magazineMax", 400);
                gf.statBounds.reloadMin = partKitFloat(*sb, "reloadMin", 30.0f);
                gf.statBounds.reloadMax = partKitFloat(*sb, "reloadMax", 350.0f);
            }
            auto pars = it.value().find("parents");
            if (pars != it.value().end() && pars->is_array()) {
                for (const auto& jp : *pars) {
                    GunBaseline gb{};
                    gb.defName = partKitString(jp, "defName");
                    gb.label = partKitString(jp, "label");
                    gb.weaponSlot = partKitString(jp, "weaponSlot", "Primary");
                    gb.twoHanded = partKitBool(jp, "twoHanded", false);
                    gb.existingModel = partKitString(jp, "existingModel");
                    gb.existingParts = partKitStringList(jp, "existingParts");
                    auto bl = jp.find("baseline");
                    if (bl != jp.end() && bl->is_object()) {
                        gb.mass = partKitFloat(*bl, "mass", 3.0f);
                        gb.marketValue = partKitFloat(*bl, "marketValue", 300.0f);
                        gb.rangedWeaponCooldown = partKitFloat(*bl, "rangedWeaponCooldown", 45.0f);
                        gb.accuracyTouch = partKitFloat(*bl, "accuracyTouch", 0.7f);
                        gb.accuracyShort = partKitFloat(*bl, "accuracyShort", 0.7f);
                        gb.accuracyMedium = partKitFloat(*bl, "accuracyMedium", 0.6f);
                        gb.accuracyLong = partKitFloat(*bl, "accuracyLong", 0.45f);
                        gb.range = partKitFloat(*bl, "range", 25.0f);
                        gb.warmupTime = partKitFloat(*bl, "warmupTime", 30.0f);
                        gb.burstShotCount = partKitInt(*bl, "burstShotCount", 1);
                        gb.magazineSize = partKitInt(*bl, "magazineSize", 15);
                        gb.reloadTime = partKitFloat(*bl, "reloadTime", 90.0f);
                        gb.recoilPerShot = partKitFloat(*bl, "recoilPerShot", 0.015f);
                    }
                    gf.parents.push_back(std::move(gb));
                }
            }
            out.gunFamilies[gf.id] = std::move(gf);
        }
    }

    auto gpIt = jr.find("gunParts");
    if (gpIt != jr.end() && gpIt->is_array()) {
        for (const auto& jp : *gpIt) {
            out.gunParts.push_back(partKitParsePart(jp));
        }
    }

    // Vehicle families
    auto vfamIt = jr.find("vehicleFamilies");
    if (vfamIt != jr.end() && vfamIt->is_object()) {
        for (auto it = vfamIt->begin(); it != vfamIt->end(); ++it) {
            VehicleFamilyDef vf{};
            vf.id = it.key();
            vf.label = partKitString(it.value(), "label", vf.id);
            vf.slotOrder = partKitStringList(it.value(), "slotOrder");
            vf.optionalSlots = partKitStringList(it.value(), "optionalSlots");
            auto sb = it.value().find("statBounds");
            if (sb != it.value().end() && sb->is_object()) {
                vf.statBounds.maxHpMin = partKitFloat(*sb, "maxHpMin", 100.0f);
                vf.statBounds.maxHpMax = partKitFloat(*sb, "maxHpMax", 3000.0f);
                vf.statBounds.armorMin = partKitFloat(*sb, "armorMin", 0.0f);
                vf.statBounds.armorMax = partKitFloat(*sb, "armorMax", 0.75f);
                vf.statBounds.maxSpeedMin = partKitFloat(*sb, "maxSpeedMin", 8.0f);
                vf.statBounds.maxSpeedMax = partKitFloat(*sb, "maxSpeedMax", 60.0f);
                vf.statBounds.accelMin = partKitFloat(*sb, "accelMin", 2.0f);
                vf.statBounds.accelMax = partKitFloat(*sb, "accelMax", 14.0f);
                vf.statBounds.rollGMin = partKitFloat(*sb, "rollGMin", 0.6f);
                vf.statBounds.rollGMax = partKitFloat(*sb, "rollGMax", 1.3f);
                vf.statBounds.massMin = partKitFloat(*sb, "massMin", 80.0f);
                vf.statBounds.massMax = partKitFloat(*sb, "massMax", 18000.0f);
                vf.statBounds.cargoMin = partKitFloat(*sb, "cargoMin", 10.0f);
                vf.statBounds.cargoMax = partKitFloat(*sb, "cargoMax", 2000.0f);
                vf.statBounds.valueFactorMin = partKitFloat(*sb, "valueFactorMin", 0.7f);
                vf.statBounds.valueFactorMax = partKitFloat(*sb, "valueFactorMax", 2.5f);
            }
            auto pars = it.value().find("parents");
            if (pars != it.value().end() && pars->is_array()) {
                for (const auto& jp : *pars) {
                    VehicleBaseline vb{};
                    vb.defName = partKitString(jp, "defName");
                    vb.label = partKitString(jp, "label");
                    vb.ground = partKitBool(jp, "ground", true);
                    vb.rideable = partKitBool(jp, "rideable", true);
                    vb.lean = partKitBool(jp, "lean", false);
                    vb.passengers = partKitInt(jp, "passengers", 0);
                    vb.existingModel = partKitString(jp, "existingModel");
                    vb.existingParts = partKitStringList(jp, "existingParts");
                    vb.boxSizeM = partKitVec3(jp, "boxSizeM", {3.0f, 1.8f, 1.5f});
                    auto bl = jp.find("baseline");
                    if (bl != jp.end() && bl->is_object()) {
                        vb.mass = partKitFloat(*bl, "mass", 500.0f);
                        vb.marketValue = partKitFloat(*bl, "marketValue", 1500.0f);
                        vb.maxHp = partKitFloat(*bl, "maxHp", 300.0f);
                        vb.armor = partKitFloat(*bl, "armor", 0.1f);
                        vb.maxSpeed = partKitFloat(*bl, "maxSpeed", 16.0f);
                        vb.boostSpeed = partKitFloat(*bl, "boostSpeed", 22.0f);
                        vb.accel = partKitFloat(*bl, "accel", 5.5f);
                        vb.rollG = partKitFloat(*bl, "rollG", 0.85f);
                        vb.wheelBase = partKitFloat(*bl, "wheelBase", 2.0f);
                        vb.cargoCapacityKg = partKitFloat(*bl, "cargoCapacityKg", 80.0f);
                    }
                    vf.parents.push_back(std::move(vb));
                }
            }
            out.vehicleFamilies[vf.id] = std::move(vf);
        }
    }

    auto vpIt = jr.find("vehicleParts");
    if (vpIt != jr.end() && vpIt->is_array()) {
        for (const auto& jp : *vpIt) {
            out.vehicleParts.push_back(partKitParsePart(jp));
        }
    }

    if (out.gunFamilies.empty() || out.vehicleFamilies.empty() || out.wealthBands.empty() ||
        out.factions.empty() || out.gunFinishes.empty() || out.vehicleLiveries.empty() ||
        out.vehicleDamageStates.empty()) {
        error = "Catalog missing required sections";
        return false;
    }
    return true;
}

bool loadCatalog(const std::string& rulesJsonPath,
                 const std::string& texturesJsonPath,
                 Catalog& out,
                 std::string& error) {
    std::string rulesText;
    std::string texturesText;
    if (!partKitReadFileText(rulesJsonPath, rulesText, error)) return false;
    if (!partKitReadFileText(texturesJsonPath, texturesText, error)) return false;
    return loadCatalogFromText(rulesText, texturesText, out, error);
}

GunVariant generateGunVariant(const Catalog& catalog, const VariantRequest& req) {
    GunVariant out{};
    out.seed = req.seed;

    const FactionProfile& faction = partKitSelectFaction(catalog, req.factionId);
    const WealthBandDef& band = partKitSelectWealthBand(catalog, req.colonyWealth);
    out.factionId = faction.id;
    out.wealthBandId = band.id;

    // Resolve family and parent baseline
    const GunFamilyDef* famPtr = nullptr;
    const GunBaseline* parentPtr = nullptr;
    if (!req.parentDefName.empty()) {
        for (const auto& kv : catalog.gunFamilies) {
            for (const auto& par : kv.second.parents) {
                if (par.defName == req.parentDefName) {
                    famPtr = &kv.second;
                    parentPtr = &par;
                    break;
                }
            }
            if (parentPtr != nullptr) break;
        }
    }
    if (famPtr == nullptr && !req.familyId.empty()) {
        auto it = catalog.gunFamilies.find(req.familyId);
        if (it != catalog.gunFamilies.end()) {
            famPtr = &it->second;
        }
    }
    if (famPtr == nullptr) {
        famPtr = &catalog.gunFamilies.begin()->second;
    }

    colony::Rng rngParts(colony::splitMix64(req.seed ^ partKitHashString(famPtr->id)), kPartKitStreamParts);
    colony::Rng rngFinish(colony::splitMix64(req.seed ^ partKitHashString(faction.id)), kPartKitStreamFinish);
    colony::Rng rngDecals(colony::splitMix64(req.seed ^ 0xD3CA1001ULL), kPartKitStreamDecals);
    colony::Rng rngNaming(colony::splitMix64(req.seed ^ 0x4A3E0001ULL), kPartKitStreamNaming);

    if (parentPtr == nullptr) {
        const uint32_t idx = rngParts.below(static_cast<uint32_t>(famPtr->parents.size()));
        parentPtr = &famPtr->parents[idx];
    }

    out.familyId = famPtr->id;
    out.parentDefName = parentPtr->defName;

    // Pass 1: Pick finish scheme (respects faction identity strictly when preferred/compatible finishes exist)
    std::vector<float> finWeights;
    finWeights.reserve(catalog.gunFinishes.size());
    for (const auto& f : catalog.gunFinishes) {
        const bool inFac = partKitHasString(f.factions, faction.id) || partKitHasString(faction.preferredFinishes, f.id);
        float w = inFac ? band.rarityWeights[static_cast<size_t>(f.rarity)] : 0.0f;
        if (partKitHasString(faction.preferredFinishes, f.id)) {
            w *= catalog.factionPreferenceBoost;
        }
        if (static_cast<uint8_t>(f.techLevel) > static_cast<uint8_t>(std::max(faction.maxTech, band.maxTech))) {
            w *= 0.15f;
        }
        finWeights.push_back(w);
    }
    const GunFinishDef& finish = catalog.gunFinishes[partKitWeightedPick(finWeights, rngFinish)];
    out.finishId = finish.id;
    out.metalLayer = finish.metalLayer;
    out.furnitureLayer = finish.furnitureLayer;
    out.accentLayer = finish.accentLayer;
    out.metalTint = finish.metalTint;
    out.furnitureTint = finish.furnitureTint;
    out.accentTint = finish.accentTint;
    out.wear = partKitClamp(rngFinish.range(finish.wearMin, finish.wearMax) + faction.wearShift + band.wearBias, 0.0f, 1.0f);
    out.rust = partKitClamp(rngFinish.range(finish.rustMin, finish.rustMax) + faction.rustShift, 0.0f, 1.0f);
    out.scratches = partKitClamp(rngFinish.range(finish.scratchMin, finish.scratchMax) + faction.wearShift * 0.5f, 0.0f, 1.0f);

    // Pass 2: Assemble parts topologically along family slotOrder with strict socket & AABB clearance checks
    std::vector<PartKitPlacedSocket> openSockets;
    std::set<std::string> activeTags;
    std::vector<Rarity> partRarities;
    partRarities.push_back(finish.rarity);
    TechLevel maxPartTech = finish.techLevel;

    // Accumulators for RimWorld quality-style modifiers
    float accTouchDelta = 0.0f, accShortDelta = 0.0f, accMedDelta = 0.0f, accLongDelta = 0.0f;
    float accFactor = 1.0f, rangeFactor = 1.0f, cdFactor = 1.0f, warmFactor = 1.0f;
    float recoilFactor = 1.0f, magFactor = 1.0f, reloadFactor = 1.0f;
    float massDelta = 0.0f, valueFactor = finish.valueFactor;

    std::string sig;
    for (const std::string& slot : famPtr->slotOrder) {
        if (slot == "Finish") continue;

        const bool isOptional = partKitHasString(famPtr->optionalSlots, slot);
        if (isOptional) {
            auto chIt = catalog.optionalSlotAttachChance.find(slot);
            const float attachChance = (chIt != catalog.optionalSlotAttachChance.end()) ? chIt->second : 0.7f;
            if (rngParts.unit() > attachChance) {
                continue;
            }
        }

        // Gather all geometrically valid, tag-compatible candidates (first strict tech/faction, then relaxed fallback)
        auto buildCandidates = [&](bool strict) {
            struct Cand {
                const PartDef* part;
                float weight;
                Vec3 worldPos;
                Vec3 worldRot;
                std::string parentPartId;
                std::vector<Aabb> worldBoxes;
            };
            std::vector<Cand> outCands;
            for (const PartDef& p : catalog.gunParts) {
                if (p.slot != slot) continue;
                if (!partKitHasString(p.families, famPtr->id)) continue;
                if (!partKitTagsCompatible(p, activeTags)) continue;
                const float w = partKitScorePart(catalog, p, faction, band, strict);
                if (w <= 0.0f) continue;

                Vec3 wPos{};
                Vec3 wRot{};
                std::string parentPId;
                std::vector<Aabb> wBoxes;
                if (!partKitCanPlacePart(p, openSockets, out.attachments, catalog.clearanceMarginM,
                                         wPos, wRot, parentPId, wBoxes)) {
                    continue;
                }
                outCands.push_back({&p, w, wPos, wRot, std::move(parentPId), std::move(wBoxes)});
            }
            return outCands;
        };

        auto cands = buildCandidates(true);
        if (cands.empty()) {
            cands = buildCandidates(false);
        }
        if (cands.empty()) {
            continue;
        }

        std::vector<float> weights;
        weights.reserve(cands.size());
        for (const auto& c : cands) weights.push_back(c.weight);
        const auto& chosen = cands[partKitWeightedPick(weights, rngParts)];
        const PartDef& p = *chosen.part;

        VisualAttachment att{};
        att.partId = p.id;
        att.label = p.label;
        att.slot = p.slot;
        att.parentPartId = chosen.parentPartId;
        att.parentSocket = p.attachSocket;
        att.meshAsset = p.meshAsset;
        att.reusedMesh = p.reusedMesh;
        att.pos = chosen.worldPos;
        att.rotDeg = chosen.worldRot;
        att.worldClearanceBoxes = chosen.worldBoxes;
        att.visualShapes = p.visualShapes;
        att.materialLayer = partKitRoleColorLayer(p.slot, finish, att.tint);
        att.wear = out.wear;
        att.rust = out.rust;
        att.scratches = out.scratches;
        out.attachments.push_back(std::move(att));

        for (const SocketDef& sd : p.sockets) {
            openSockets.push_back({p.id, sd.name, partKitAdd(chosen.worldPos, sd.pos), partKitAdd(chosen.worldRot, sd.rotDeg)});
        }
        for (const std::string& tg : p.tags) {
            activeTags.insert(tg);
        }

        partRarities.push_back(p.rarity);
        if (static_cast<uint8_t>(p.techLevel) > static_cast<uint8_t>(maxPartTech)) {
            maxPartTech = p.techLevel;
        }

        accTouchDelta += p.stats.accuracyTouchDelta;
        accShortDelta += p.stats.accuracyShortDelta;
        accMedDelta += p.stats.accuracyMediumDelta;
        accLongDelta += p.stats.accuracyLongDelta;
        accFactor *= p.stats.accuracyFactor;
        rangeFactor *= p.stats.rangeFactor;
        cdFactor *= p.stats.cooldownFactor;
        warmFactor *= p.stats.warmupFactor;
        recoilFactor *= p.stats.recoilFactor;
        magFactor *= p.stats.magazineFactor;
        reloadFactor *= p.stats.reloadFactor;
        massDelta += p.stats.massDeltaKg;
        valueFactor *= p.stats.valueFactor;

        if (!sig.empty()) sig += "|";
        sig += p.id;
    }

    sig += "|" + finish.id;
    out.partSignature = sig;
    out.rarity = partKitComputeOverallRarity(partRarities);
    out.techLevel = maxPartTech;

    // Pass 3: Compute grounded RimWorld-style clamped stats
    const GunStatBounds& bnd = famPtr->statBounds;
    const GunBaseline& base = *parentPtr;
    out.stats.mass = partKitClamp(base.mass + massDelta, bnd.massMin, bnd.massMax);
    out.stats.valueFactor = partKitClamp(valueFactor, bnd.valueFactorMin, bnd.valueFactorMax);
    out.stats.marketValue = std::round(base.marketValue * out.stats.valueFactor);
    out.stats.rangedWeaponCooldown = partKitClamp(base.rangedWeaponCooldown * cdFactor, bnd.cooldownMin, bnd.cooldownMax);
    out.stats.accuracyTouch = partKitClamp((base.accuracyTouch + accTouchDelta) * accFactor, bnd.accuracyMin, bnd.accuracyMax);
    out.stats.accuracyShort = partKitClamp((base.accuracyShort + accShortDelta) * accFactor, bnd.accuracyMin, bnd.accuracyMax);
    out.stats.accuracyMedium = partKitClamp((base.accuracyMedium + accMedDelta) * accFactor, bnd.accuracyMin, bnd.accuracyMax);
    out.stats.accuracyLong = partKitClamp((base.accuracyLong + accLongDelta) * accFactor, bnd.accuracyMin, bnd.accuracyMax);
    out.stats.range = partKitClamp(base.range * rangeFactor, bnd.rangeMin, bnd.rangeMax);
    out.stats.warmupTime = partKitClamp(base.warmupTime * warmFactor, bnd.warmupMin, bnd.warmupMax);
    out.stats.burstShotCount = base.burstShotCount;
    out.stats.magazineSize = partKitClampInt(static_cast<int>(std::lround(static_cast<float>(base.magazineSize) * magFactor)),
                                             bnd.magazineMin, bnd.magazineMax);
    out.stats.reloadTime = partKitClamp(base.reloadTime * reloadFactor, bnd.reloadMin, bnd.reloadMax);
    out.stats.recoilPerShot = std::max(0.0f, base.recoilPerShot * recoilFactor);

    // Pass 4: Scatter decals (scaled for gun size)
    partKitScatterDecals(catalog, finish.decalPools, out.attachments, 1, 3, 0.25f, rngDecals, out.decals);

    // Pass 5: Seeded lore-grounded variant name + unique child defName
    out.displayName = partKitBuildGunName(catalog, faction, base.label, activeTags, rngNaming);
    out.defName = base.defName + "_Var_" + partKitFormatHex8(colony::splitMix64(req.seed ^ partKitHashString(sig)));

    return out;
}

VehicleVariant generateVehicleVariant(const Catalog& catalog, const VariantRequest& req) {
    VehicleVariant out{};
    out.seed = req.seed;

    const FactionProfile& faction = partKitSelectFaction(catalog, req.factionId);
    const WealthBandDef& band = partKitSelectWealthBand(catalog, req.colonyWealth);
    out.factionId = faction.id;
    out.wealthBandId = band.id;

    const VehicleFamilyDef* famPtr = nullptr;
    const VehicleBaseline* parentPtr = nullptr;
    if (!req.parentDefName.empty()) {
        for (const auto& kv : catalog.vehicleFamilies) {
            for (const auto& par : kv.second.parents) {
                if (par.defName == req.parentDefName) {
                    famPtr = &kv.second;
                    parentPtr = &par;
                    break;
                }
            }
            if (parentPtr != nullptr) break;
        }
    }
    if (famPtr == nullptr && !req.familyId.empty()) {
        auto it = catalog.vehicleFamilies.find(req.familyId);
        if (it != catalog.vehicleFamilies.end()) {
            famPtr = &it->second;
        }
    }
    if (famPtr == nullptr) {
        famPtr = &catalog.vehicleFamilies.begin()->second;
    }

    colony::Rng rngParts(colony::splitMix64(req.seed ^ partKitHashString(famPtr->id)), kPartKitStreamParts);
    colony::Rng rngFinish(colony::splitMix64(req.seed ^ partKitHashString(faction.id)), kPartKitStreamFinish);
    colony::Rng rngDecals(colony::splitMix64(req.seed ^ 0xD3CA2002ULL), kPartKitStreamDecals);
    colony::Rng rngNaming(colony::splitMix64(req.seed ^ 0x4A3E0002ULL), kPartKitStreamNaming);

    if (parentPtr == nullptr) {
        const uint32_t idx = rngParts.below(static_cast<uint32_t>(famPtr->parents.size()));
        parentPtr = &famPtr->parents[idx];
    }

    out.familyId = famPtr->id;
    out.parentDefName = parentPtr->defName;

    // Pass 1: Pick livery and damage state (strict faction identity alignment)
    std::vector<float> livWeights;
    livWeights.reserve(catalog.vehicleLiveries.size());
    for (const auto& l : catalog.vehicleLiveries) {
        const bool inFac = partKitHasString(l.factions, faction.id) || partKitHasString(faction.preferredLiveries, l.id);
        float w = inFac ? band.rarityWeights[static_cast<size_t>(l.rarity)] : 0.0f;
        if (partKitHasString(faction.preferredLiveries, l.id)) w *= catalog.factionPreferenceBoost;
        if (static_cast<uint8_t>(l.techLevel) > static_cast<uint8_t>(std::max(faction.maxTech, band.maxTech))) w *= 0.15f;
        livWeights.push_back(w);
    }
    const VehicleLiveryDef& livery = catalog.vehicleLiveries[partKitWeightedPick(livWeights, rngFinish)];

    std::vector<float> dmgWeights;
    dmgWeights.reserve(catalog.vehicleDamageStates.size());
    for (const auto& d : catalog.vehicleDamageStates) {
        const bool inFac = partKitHasString(d.factions, faction.id) || partKitHasString(faction.preferredDamageStates, d.id);
        float w = inFac ? band.rarityWeights[static_cast<size_t>(d.rarity)] : 0.0f;
        if (partKitHasString(faction.preferredDamageStates, d.id)) w *= catalog.factionPreferenceBoost;
        dmgWeights.push_back(w);
    }
    const VehicleDamageDef& dmg = catalog.vehicleDamageStates[partKitWeightedPick(dmgWeights, rngFinish)];

    out.liveryId = livery.id;
    out.damageStateId = dmg.id;
    out.factionMark = livery.factionMark;
    out.primaryLayer = livery.primaryLayer;
    out.secondaryLayer = livery.secondaryLayer;
    out.trimLayer = livery.trimLayer;
    out.primaryTint = livery.primaryTint;
    out.secondaryTint = livery.secondaryTint;
    out.accentTint = livery.accentTint;
    out.wear = partKitClamp(rngFinish.range(dmg.wearMin, dmg.wearMax) + faction.wearShift + band.wearBias, 0.0f, 1.0f);
    out.rust = partKitClamp(rngFinish.range(dmg.rustMin, dmg.rustMax) + faction.rustShift, 0.0f, 1.0f);
    out.mud = partKitClamp(rngFinish.range(dmg.mudMin, dmg.mudMax) + faction.mudShift, 0.0f, 1.0f);
    out.scratches = partKitClamp(rngFinish.range(dmg.scratchMin, dmg.scratchMax) + faction.wearShift * 0.5f, 0.0f, 1.0f);
    out.dentSeverity = dmg.dentSeverity;

    // Pass 2: Assemble vehicle parts topologically with strict socket + clearance checks
    std::vector<PartKitPlacedSocket> openSockets;
    std::set<std::string> activeTags;
    std::vector<Rarity> partRarities;
    partRarities.push_back(livery.rarity);
    TechLevel maxPartTech = livery.techLevel;

    float hpFactor = dmg.hpFactor;
    float armorDelta = 0.0f;
    float speedFactor = 1.0f;
    float accelFactor = 1.0f;
    float rollGDelta = 0.0f;
    float massDelta = 0.0f;
    float cargoDelta = 0.0f;
    float valueFactor = livery.valueFactor * dmg.valueFactor;
    std::string mountedWeapon;

    std::string sig;
    for (const std::string& slot : famPtr->slotOrder) {
        if (slot == "PaintLivery" || slot == "DamageState") continue;

        const bool isOptional = partKitHasString(famPtr->optionalSlots, slot);
        if (isOptional) {
            auto chIt = catalog.optionalSlotAttachChance.find(slot);
            const float attachChance = (chIt != catalog.optionalSlotAttachChance.end()) ? chIt->second : 0.65f;
            if (rngParts.unit() > attachChance) {
                continue;
            }
        }

        auto buildCandidates = [&](bool strict) {
            struct Cand {
                const PartDef* part;
                float weight;
                Vec3 worldPos;
                Vec3 worldRot;
                std::string parentPartId;
                std::vector<Aabb> worldBoxes;
            };
            std::vector<Cand> outCands;
            for (const PartDef& p : catalog.vehicleParts) {
                if (p.slot != slot) continue;
                if (!partKitHasString(p.families, famPtr->id)) continue;
                if (!partKitTagsCompatible(p, activeTags)) continue;
                const float w = partKitScorePart(catalog, p, faction, band, strict);
                if (w <= 0.0f) continue;

                Vec3 wPos{};
                Vec3 wRot{};
                std::string parentPId;
                std::vector<Aabb> wBoxes;
                if (!partKitCanPlacePart(p, openSockets, out.attachments, catalog.clearanceMarginM,
                                         wPos, wRot, parentPId, wBoxes)) {
                    continue;
                }
                outCands.push_back({&p, w, wPos, wRot, std::move(parentPId), std::move(wBoxes)});
            }
            return outCands;
        };

        auto cands = buildCandidates(true);
        if (cands.empty()) {
            cands = buildCandidates(false);
        }
        if (cands.empty()) {
            continue;
        }

        std::vector<float> weights;
        weights.reserve(cands.size());
        for (const auto& c : cands) weights.push_back(c.weight);
        const auto& chosen = cands[partKitWeightedPick(weights, rngParts)];
        const PartDef& p = *chosen.part;

        VisualAttachment att{};
        att.partId = p.id;
        att.label = p.label;
        att.slot = p.slot;
        att.parentPartId = chosen.parentPartId;
        att.parentSocket = p.attachSocket;
        att.meshAsset = p.meshAsset;
        att.reusedMesh = p.reusedMesh;
        att.pos = chosen.worldPos;
        att.rotDeg = chosen.worldRot;
        att.worldClearanceBoxes = chosen.worldBoxes;
        att.visualShapes = p.visualShapes;
        att.materialLayer = partKitVehColorLayer(p.slot, livery, att.tint);
        att.wear = out.wear;
        att.rust = out.rust;
        att.mud = out.mud;
        att.scratches = out.scratches;
        out.attachments.push_back(std::move(att));

        for (const SocketDef& sd : p.sockets) {
            openSockets.push_back({p.id, sd.name, partKitAdd(chosen.worldPos, sd.pos), partKitAdd(chosen.worldRot, sd.rotDeg)});
        }
        for (const std::string& tg : p.tags) {
            activeTags.insert(tg);
        }
        if (!p.mountedWeaponDef.empty()) {
            mountedWeapon = p.mountedWeaponDef;
        }

        partRarities.push_back(p.rarity);
        if (static_cast<uint8_t>(p.techLevel) > static_cast<uint8_t>(maxPartTech)) {
            maxPartTech = p.techLevel;
        }

        hpFactor *= p.stats.maxHpFactor;
        armorDelta += p.stats.armorDelta;
        speedFactor *= p.stats.maxSpeedFactor;
        accelFactor *= p.stats.accelFactor;
        rollGDelta += p.stats.rollGDelta;
        massDelta += p.stats.massDeltaKg;
        cargoDelta += p.stats.cargoCapacityDeltaKg;
        valueFactor *= p.stats.valueFactor;

        if (!sig.empty()) sig += "|";
        sig += p.id;
    }

    sig += "|" + livery.id + "|" + dmg.id;
    out.partSignature = sig;
    out.rarity = partKitComputeOverallRarity(partRarities);
    out.techLevel = maxPartTech;

    // Pass 3: Compute clamped vehicle stats
    const VehicleStatBounds& bnd = famPtr->statBounds;
    const VehicleBaseline& base = *parentPtr;
    out.stats.mass = partKitClamp(base.mass + massDelta, bnd.massMin, bnd.massMax);
    out.stats.valueFactor = partKitClamp(valueFactor, bnd.valueFactorMin, bnd.valueFactorMax);
    out.stats.marketValue = std::round(base.marketValue * out.stats.valueFactor);
    out.stats.maxHp = std::round(partKitClamp(base.maxHp * hpFactor, bnd.maxHpMin, bnd.maxHpMax));
    out.stats.armor = partKitClamp(base.armor + armorDelta, bnd.armorMin, bnd.armorMax);
    out.stats.maxSpeed = partKitClamp(base.maxSpeed * speedFactor, bnd.maxSpeedMin, bnd.maxSpeedMax);
    out.stats.boostSpeed = partKitClamp(base.boostSpeed * speedFactor, bnd.maxSpeedMin, bnd.maxSpeedMax * 1.35f);
    out.stats.accel = partKitClamp(base.accel * accelFactor, bnd.accelMin, bnd.accelMax);
    out.stats.rollG = partKitClamp(base.rollG + rollGDelta, bnd.rollGMin, bnd.rollGMax);
    out.stats.wheelBase = base.wheelBase;
    out.stats.cargoCapacityKg = partKitClamp(base.cargoCapacityKg + cargoDelta, bnd.cargoMin, bnd.cargoMax);
    out.stats.mountedWeaponDef = mountedWeapon;

    // Pass 4: Scatter livery + damage decals
    std::vector<std::string> combinedPools = livery.decalPools;
    for (const auto& dp : dmg.decalPools) {
        if (!partKitHasString(combinedPools, dp)) combinedPools.push_back(dp);
    }
    partKitScatterDecals(catalog, combinedPools, out.attachments, dmg.decalCountMin, dmg.decalCountMax, 1.0f, rngDecals, out.decals);

    // Pass 5: Seeded lore-grounded vehicle variant name
    out.displayName = partKitBuildVehicleName(catalog, faction, base.label, activeTags, rngNaming);
    out.defName = base.defName + "_Var_" + partKitFormatHex8(colony::splitMix64(req.seed ^ partKitHashString(sig)));

    return out;
}

std::vector<GunVariant> generateLoadTimeGunVariants(const Catalog& catalog,
                                                    uint64_t worldSeed,
                                                    int variantsPerParent) {
    const int perParent = (variantsPerParent > 0) ? variantsPerParent : catalog.defaultVariantsPerParent;
    std::vector<std::string> factionIds;
    for (const auto& kv : catalog.factions) factionIds.push_back(kv.first);

    const std::array<float, 4> wealthSamples{15000.0f, 65000.0f, 220000.0f, 550000.0f};
    std::vector<GunVariant> out;
    for (const auto& kv : catalog.gunFamilies) {
        for (const auto& par : kv.second.parents) {
            for (int i = 0; i < perParent; ++i) {
                const uint64_t vSeed = colony::splitMix64(worldSeed ^ partKitHashString(par.defName) ^
                                                          (static_cast<uint64_t>(i + 1) * 0x9E3779B97F4A7C15ULL));
                VariantRequest req{};
                req.seed = vSeed;
                req.parentDefName = par.defName;
                req.familyId = kv.first;
                req.factionId = factionIds[static_cast<size_t>(i) % factionIds.size()];
                req.colonyWealth = wealthSamples[static_cast<size_t>(i) % wealthSamples.size()];
                out.push_back(generateGunVariant(catalog, req));
            }
        }
    }
    return out;
}

std::vector<VehicleVariant> generateLoadTimeVehicleVariants(const Catalog& catalog,
                                                            uint64_t worldSeed,
                                                            int variantsPerParent) {
    const int perParent = (variantsPerParent > 0) ? variantsPerParent : catalog.defaultVariantsPerParent;
    std::vector<std::string> factionIds;
    for (const auto& kv : catalog.factions) factionIds.push_back(kv.first);

    const std::array<float, 4> wealthSamples{15000.0f, 65000.0f, 220000.0f, 550000.0f};
    std::vector<VehicleVariant> out;
    for (const auto& kv : catalog.vehicleFamilies) {
        for (const auto& par : kv.second.parents) {
            for (int i = 0; i < perParent; ++i) {
                const uint64_t vSeed = colony::splitMix64(worldSeed ^ partKitHashString(par.defName) ^
                                                          (static_cast<uint64_t>(i + 1) * 0xBF58476D1CE4E5B9ULL));
                VariantRequest req{};
                req.seed = vSeed;
                req.parentDefName = par.defName;
                req.familyId = kv.first;
                req.factionId = factionIds[static_cast<size_t>(i) % factionIds.size()];
                req.colonyWealth = wealthSamples[static_cast<size_t>(i) % wealthSamples.size()];
                out.push_back(generateVehicleVariant(catalog, req));
            }
        }
    }
    return out;
}

GunVariant pickRaiderGunVariant(const Catalog& catalog,
                                const std::string& factionId,
                                float colonyWealth,
                                const std::string& weaponSlot,
                                uint64_t seed) {
    colony::Rng rng(colony::splitMix64(seed ^ partKitHashString(factionId)), kPartKitStreamLoadout);
    const FactionProfile& faction = partKitSelectFaction(catalog, factionId);
    const WealthBandDef& band = partKitSelectWealthBand(catalog, colonyWealth);

    struct ParentCand {
        std::string familyId;
        std::string defName;
        float weight;
    };
    std::vector<ParentCand> cands;
    for (const auto& kv : catalog.gunFamilies) {
        for (const auto& par : kv.second.parents) {
            if (!weaponSlot.empty() && par.weaponSlot != weaponSlot) continue;
            float w = 1.0f;
            // Scale high-value weapons with colony wealth and faction tech
            if (par.marketValue > 600.0f) {
                if (band.id == "Early") w *= 0.08f;
                else if (band.id == "Mid") w *= 0.35f;
                else if (band.id == "Late") w *= 1.10f;
                else w *= 1.85f;
            } else if (par.marketValue < 250.0f) {
                if (band.id == "Early") w *= 2.0f;
                else if (band.id == "Endgame") w *= 0.35f;
            }
            if (faction.techLevel == TechLevel::Spacer && (kv.first == "Charge" || par.marketValue >= 500.0f)) {
                w *= 2.8f;
            }
            if (faction.techLevel == TechLevel::Neolithic && par.marketValue > 420.0f) {
                w *= 0.12f;
            }
            cands.push_back({kv.first, par.defName, w});
        }
    }

    std::vector<float> weights;
    weights.reserve(cands.size());
    for (const auto& c : cands) weights.push_back(c.weight);
    const auto& pick = cands[partKitWeightedPick(weights, rng)];

    VariantRequest req{};
    req.seed = colony::splitMix64(seed ^ 0xA1D00001ULL);
    req.parentDefName = pick.defName;
    req.familyId = pick.familyId;
    req.factionId = factionId;
    req.colonyWealth = colonyWealth;
    return generateGunVariant(catalog, req);
}

std::vector<GunVariant> pickTraderStockGuns(const Catalog& catalog,
                                            const std::string& factionId,
                                            float colonyWealth,
                                            int count,
                                            uint64_t seed) {
    std::vector<GunVariant> stock;
    if (count <= 0) return stock;
    stock.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const uint64_t itemSeed = colony::splitMix64(seed ^ (static_cast<uint64_t>(i + 1) * 0x94D049BB133111EBULL));
        const std::string slot = ((i % 4) == 0) ? "Sidearm" : "Primary";
        // Traders bring gear slightly above colony's current band to stay tempting
        stock.push_back(pickRaiderGunVariant(catalog, factionId, colonyWealth * 1.15f, slot, itemSeed));
    }
    return stock;
}

VehicleVariant pickFactionVehicleVariant(const Catalog& catalog,
                                         const std::string& factionId,
                                         float colonyWealth,
                                         const std::string& familyIdOrEmpty,
                                         uint64_t seed) {
    colony::Rng rng(colony::splitMix64(seed ^ partKitHashString(factionId)), kPartKitStreamLoadout);
    const FactionProfile& faction = partKitSelectFaction(catalog, factionId);
    const WealthBandDef& band = partKitSelectWealthBand(catalog, colonyWealth);

    std::string chosenFamily = familyIdOrEmpty;
    if (chosenFamily.empty() || catalog.vehicleFamilies.find(chosenFamily) == catalog.vehicleFamilies.end()) {
        std::vector<std::string> fams;
        std::vector<float> weights;
        for (const auto& kv : catalog.vehicleFamilies) {
            const VehicleBaseline& b = kv.second.parents.front();
            float w = 1.0f;
            if (!b.ground) {
                if (faction.maxTech != TechLevel::Spacer || band.id == "Early") w *= 0.15f;
                else if (faction.techLevel == TechLevel::Spacer) w *= 2.8f;
            } else {
                if (b.marketValue > 2500.0f && band.id == "Early") w *= 0.35f;
                if (b.marketValue > 2500.0f && (band.id == "Late" || band.id == "Endgame")) w *= 1.8f;
            }
            fams.push_back(kv.first);
            weights.push_back(w);
        }
        chosenFamily = fams[partKitWeightedPick(weights, rng)];
    }

    VariantRequest req{};
    req.seed = colony::splitMix64(seed ^ 0x7E410001ULL);
    req.familyId = chosenFamily;
    req.factionId = factionId;
    req.colonyWealth = colonyWealth;
    return generateVehicleVariant(catalog, req);
}

ValidationReport validateGunVariant(const Catalog& catalog, const GunVariant& variant) {
    ValidationReport rep{};
    auto famIt = catalog.gunFamilies.find(variant.familyId);
    if (famIt == catalog.gunFamilies.end()) {
        rep.valid = false;
        rep.errors.push_back("Unknown gun family: " + variant.familyId);
        return rep;
    }
    const GunFamilyDef& fam = famIt->second;

    bool foundParent = false;
    for (const auto& par : fam.parents) {
        if (par.defName == variant.parentDefName) foundParent = true;
    }
    if (!foundParent) {
        rep.valid = false;
        rep.errors.push_back("Unknown parent defName: " + variant.parentDefName);
    }

    // Validate finish and surface layer ids
    if (catalog.surfaceLayers.find(variant.metalLayer) == catalog.surfaceLayers.end() ||
        catalog.surfaceLayers.find(variant.furnitureLayer) == catalog.surfaceLayers.end() ||
        catalog.surfaceLayers.find(variant.accentLayer) == catalog.surfaceLayers.end()) {
        rep.valid = false;
        ++rep.missingAssetCount;
        rep.errors.push_back("Gun finish references unknown surface layer");
    }

    // Validate required slots and socket connectivity
    std::set<std::string> filledSlots;
    std::vector<PartKitPlacedSocket> offeredSockets;
    for (size_t i = 0; i < variant.attachments.size(); ++i) {
        const VisualAttachment& att = variant.attachments[i];
        filledSlots.insert(att.slot);

        const PartDef* pdef = partKitFindPartById(catalog.gunParts, att.partId);
        if (pdef == nullptr) {
            rep.valid = false;
            ++rep.missingAssetCount;
            rep.errors.push_back("Unknown gun partId: " + att.partId);
            continue;
        }
        if (catalog.surfaceLayers.find(att.materialLayer) == catalog.surfaceLayers.end()) {
            rep.valid = false;
            ++rep.missingAssetCount;
            rep.errors.push_back("Unknown materialLayer on part: " + att.partId);
        }
        if (att.parentSocket != "root") {
            const PartKitPlacedSocket* sockPtr = partKitFindSocket(offeredSockets, att.parentSocket);
            if (sockPtr == nullptr) {
                rep.valid = false;
                ++rep.missingSocketCount;
                rep.errors.push_back("Missing parent socket '" + att.parentSocket + "' for part " + att.partId);
            } else {
                const float dx = att.pos.x - sockPtr->worldPos.x;
                const float dy = att.pos.y - sockPtr->worldPos.y;
                const float dz = att.pos.z - sockPtr->worldPos.z;
                const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (dist > catalog.snapToleranceM) {
                    rep.valid = false;
                    ++rep.detachedPartCount;
                    rep.errors.push_back("Detached gun part " + att.partId + " (gap > snapToleranceM)");
                }
            }
        }
        for (const SocketDef& sd : pdef->sockets) {
            offeredSockets.push_back({pdef->id, sd.name, partKitAdd(att.pos, sd.pos), partKitAdd(att.rotDeg, sd.rotDeg)});
        }

        // Pairwise AABB clearance check
        for (size_t j = 0; j < i; ++j) {
            if (partKitBoxesCollide(att.worldClearanceBoxes, variant.attachments[j].worldClearanceBoxes, catalog.clearanceMarginM)) {
                rep.valid = false;
                ++rep.overlapCount;
                rep.errors.push_back("Clearance overlap between " + att.partId + " and " + variant.attachments[j].partId);
            }
        }
    }

    for (const std::string& slot : fam.slotOrder) {
        if (slot == "Finish") continue;
        if (partKitHasString(fam.optionalSlots, slot)) continue;
        if (filledSlots.find(slot) == filledSlots.end()) {
            rep.valid = false;
            ++rep.missingSocketCount;
            rep.errors.push_back("Missing required gun slot: " + slot);
        }
    }

    // Validate decals
    for (const auto& d : variant.decals) {
        if (!partKitDecalExists(catalog, d.pool, d.decalId)) {
            rep.valid = false;
            ++rep.missingAssetCount;
            rep.errors.push_back("Unknown decal id " + d.decalId + " in pool " + d.pool);
        }
    }

    // Validate stat bounds
    const GunStatBounds& b = fam.statBounds;
    const GunComputedStats& s = variant.stats;
    auto boundTest = [&](bool ok, const char* name) {
        if (!ok) {
            rep.valid = false;
            ++rep.statOutOfBoundsCount;
            rep.errors.push_back(std::string("Stat out of bounds: ") + name);
        }
    };
    boundTest(s.mass >= b.massMin - 1e-3f && s.mass <= b.massMax + 1e-3f, "mass");
    boundTest(s.rangedWeaponCooldown >= b.cooldownMin - 1e-3f && s.rangedWeaponCooldown <= b.cooldownMax + 1e-3f, "cooldown");
    boundTest(s.range >= b.rangeMin - 1e-3f && s.range <= b.rangeMax + 1e-3f, "range");
    boundTest(s.warmupTime >= b.warmupMin - 1e-3f && s.warmupTime <= b.warmupMax + 1e-3f, "warmupTime");
    boundTest(s.accuracyTouch >= b.accuracyMin - 1e-3f && s.accuracyTouch <= b.accuracyMax + 1e-3f, "accuracyTouch");
    boundTest(s.accuracyShort >= b.accuracyMin - 1e-3f && s.accuracyShort <= b.accuracyMax + 1e-3f, "accuracyShort");
    boundTest(s.accuracyMedium >= b.accuracyMin - 1e-3f && s.accuracyMedium <= b.accuracyMax + 1e-3f, "accuracyMedium");
    boundTest(s.accuracyLong >= b.accuracyMin - 1e-3f && s.accuracyLong <= b.accuracyMax + 1e-3f, "accuracyLong");
    boundTest(s.magazineSize >= b.magazineMin && s.magazineSize <= b.magazineMax, "magazineSize");
    boundTest(s.reloadTime >= b.reloadMin - 1e-3f && s.reloadTime <= b.reloadMax + 1e-3f, "reloadTime");
    boundTest(s.valueFactor >= b.valueFactorMin - 1e-3f && s.valueFactor <= b.valueFactorMax + 1e-3f, "valueFactor");
    return rep;
}

ValidationReport validateVehicleVariant(const Catalog& catalog, const VehicleVariant& variant) {
    ValidationReport rep{};
    auto famIt = catalog.vehicleFamilies.find(variant.familyId);
    if (famIt == catalog.vehicleFamilies.end()) {
        rep.valid = false;
        rep.errors.push_back("Unknown vehicle family: " + variant.familyId);
        return rep;
    }
    const VehicleFamilyDef& fam = famIt->second;

    bool foundParent = false;
    for (const auto& par : fam.parents) {
        if (par.defName == variant.parentDefName) foundParent = true;
    }
    if (!foundParent) {
        rep.valid = false;
        rep.errors.push_back("Unknown parent defName: " + variant.parentDefName);
    }

    if (catalog.surfaceLayers.find(variant.primaryLayer) == catalog.surfaceLayers.end() ||
        catalog.surfaceLayers.find(variant.secondaryLayer) == catalog.surfaceLayers.end() ||
        catalog.surfaceLayers.find(variant.trimLayer) == catalog.surfaceLayers.end()) {
        rep.valid = false;
        ++rep.missingAssetCount;
        rep.errors.push_back("Vehicle livery references unknown surface layer");
    }

    std::set<std::string> filledSlots;
    std::vector<PartKitPlacedSocket> offeredSockets;
    float lowestZ = 1e9f;

    for (size_t i = 0; i < variant.attachments.size(); ++i) {
        const VisualAttachment& att = variant.attachments[i];
        filledSlots.insert(att.slot);

        const PartDef* pdef = partKitFindPartById(catalog.vehicleParts, att.partId);
        if (pdef == nullptr) {
            rep.valid = false;
            ++rep.missingAssetCount;
            rep.errors.push_back("Unknown vehicle partId: " + att.partId);
            continue;
        }
        if (catalog.surfaceLayers.find(att.materialLayer) == catalog.surfaceLayers.end()) {
            rep.valid = false;
            ++rep.missingAssetCount;
            rep.errors.push_back("Unknown materialLayer on vehicle part: " + att.partId);
        }
        if (att.parentSocket != "root") {
            const PartKitPlacedSocket* sockPtr = partKitFindSocket(offeredSockets, att.parentSocket);
            if (sockPtr == nullptr) {
                rep.valid = false;
                ++rep.missingSocketCount;
                rep.errors.push_back("Missing parent socket '" + att.parentSocket + "' for part " + att.partId);
            } else {
                const float dx = att.pos.x - sockPtr->worldPos.x;
                const float dy = att.pos.y - sockPtr->worldPos.y;
                const float dz = att.pos.z - sockPtr->worldPos.z;
                const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (dist > catalog.snapToleranceM) {
                    rep.valid = false;
                    ++rep.detachedPartCount;
                    rep.errors.push_back("Detached vehicle part " + att.partId);
                }
            }
        }
        for (const SocketDef& sd : pdef->sockets) {
            offeredSockets.push_back({pdef->id, sd.name, partKitAdd(att.pos, sd.pos), partKitAdd(att.rotDeg, sd.rotDeg)});
        }
        for (const Aabb& wb : att.worldClearanceBoxes) {
            if (wb.minV.z < lowestZ) lowestZ = wb.minV.z;
        }

        for (size_t j = 0; j < i; ++j) {
            if (partKitBoxesCollide(att.worldClearanceBoxes, variant.attachments[j].worldClearanceBoxes, catalog.clearanceMarginM)) {
                rep.valid = false;
                ++rep.overlapCount;
                rep.errors.push_back("Clearance overlap between " + att.partId + " and " + variant.attachments[j].partId);
            }
        }
    }

    // Grounded support test: lowest wheel/skid/gear rests on z = 0 within 2 cm (no floating, no sinking!)
    if (lowestZ > 0.02f || lowestZ < -0.02f) {
        rep.valid = false;
        ++rep.detachedPartCount;
        rep.errors.push_back("Vehicle not grounded at z = 0 (minZ = " + std::to_string(lowestZ) + ")");
    }

    for (const std::string& slot : fam.slotOrder) {
        if (slot == "PaintLivery" || slot == "DamageState") continue;
        if (partKitHasString(fam.optionalSlots, slot)) continue;
        if (filledSlots.find(slot) == filledSlots.end()) {
            rep.valid = false;
            ++rep.missingSocketCount;
            rep.errors.push_back("Missing required vehicle slot: " + slot);
        }
    }

    for (const auto& d : variant.decals) {
        if (!partKitDecalExists(catalog, d.pool, d.decalId)) {
            rep.valid = false;
            ++rep.missingAssetCount;
            rep.errors.push_back("Unknown vehicle decal id " + d.decalId + " in pool " + d.pool);
        }
    }

    const VehicleStatBounds& b = fam.statBounds;
    const VehicleComputedStats& s = variant.stats;
    auto boundTest = [&](bool ok, const char* name) {
        if (!ok) {
            rep.valid = false;
            ++rep.statOutOfBoundsCount;
            rep.errors.push_back(std::string("Vehicle stat out of bounds: ") + name);
        }
    };
    boundTest(s.maxHp >= b.maxHpMin - 1e-3f && s.maxHp <= b.maxHpMax + 1e-3f, "maxHp");
    boundTest(s.armor >= b.armorMin - 1e-3f && s.armor <= b.armorMax + 1e-3f, "armor");
    boundTest(s.maxSpeed >= b.maxSpeedMin - 1e-3f && s.maxSpeed <= b.maxSpeedMax + 1e-3f, "maxSpeed");
    boundTest(s.accel >= b.accelMin - 1e-3f && s.accel <= b.accelMax + 1e-3f, "accel");
    boundTest(s.rollG >= b.rollGMin - 1e-3f && s.rollG <= b.rollGMax + 1e-3f, "rollG");
    boundTest(s.mass >= b.massMin - 1e-3f && s.mass <= b.massMax + 1e-3f, "mass");
    boundTest(s.cargoCapacityKg >= b.cargoMin - 1e-3f && s.cargoCapacityKg <= b.cargoMax + 1e-3f, "cargoCapacityKg");
    boundTest(s.valueFactor >= b.valueFactorMin - 1e-3f && s.valueFactor <= b.valueFactorMax + 1e-3f, "valueFactor");
    return rep;
}

std::string gunVariantToThingDefJson(const GunVariant& variant) {
    return partKitGunDefObject(variant, false).dump(2);
}

std::string gunCatalogToThingDefsJson(const std::vector<GunVariant>& variants) {
    PartKitJson arr = PartKitJson::array();
    for (const auto& v : variants) {
        arr.push_back(partKitGunDefObject(v, false));
    }
    return arr.dump(2);
}

std::string vehicleVariantToThingDefJson(const VehicleVariant& variant) {
    return partKitVehicleDefObject(variant, false).dump(2);
}

std::string vehicleCatalogToThingDefsJson(const std::vector<VehicleVariant>& variants) {
    PartKitJson arr = PartKitJson::array();
    for (const auto& v : variants) {
        arr.push_back(partKitVehicleDefObject(v, false));
    }
    return arr.dump(2);
}

std::string previewSceneToJson(const std::vector<GunVariant>& guns,
                               const std::vector<VehicleVariant>& vehicles) {
    PartKitJson jGuns = PartKitJson::array();
    for (const auto& g : guns) {
        jGuns.push_back(partKitGunDefObject(g, true));
    }
    PartKitJson jVehs = PartKitJson::array();
    for (const auto& v : vehicles) {
        jVehs.push_back(partKitVehicleDefObject(v, true));
    }
    PartKitJson root = {
        {"version", 1},
        {"guns", std::move(jGuns)},
        {"vehicles", std::move(jVehs)}
    };
    return root.dump(2);
}

}  // namespace partkits
}  // namespace colony
