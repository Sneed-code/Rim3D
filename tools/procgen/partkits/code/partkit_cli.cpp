#include "PartKit.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <ios>
#include <string>
#include <vector>

namespace {

bool partKitCliParseU64(const char* str, uint64_t& out) {
    if (str == nullptr || str[0] == '\0' || str[0] == '-') return false;
    errno = 0;
    char* end = nullptr;
    const unsigned long long val = std::strtoull(str, &end, 10);
    if (errno != 0 || end == str || *end != '\0') return false;
    out = static_cast<uint64_t>(val);
    return true;
}

bool partKitCliParseFloat(const char* str, float& out) {
    if (str == nullptr || str[0] == '\0') return false;
    errno = 0;
    char* end = nullptr;
    const double val = std::strtod(str, &end);
    if (errno != 0 || end == str || *end != '\0') return false;
    out = static_cast<float>(val);
    return true;
}

bool partKitCliParseInt(const char* str, int& out) {
    if (str == nullptr || str[0] == '\0') return false;
    errno = 0;
    char* end = nullptr;
    const long val = std::strtol(str, &end, 10);
    if (errno != 0 || end == str || *end != '\0') return false;
    out = static_cast<int>(val);
    return true;
}

bool partKitCliWriteFile(const std::string& path, const std::string& content) {
    std::ofstream ofs(path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
    return ofs.good();
}

void partKitCliUsage() {
    std::fprintf(stderr,
        "Usage:\n"
        "  partkit_cli gun <seed> <out.json> [familyOrParent] [faction] [wealth] [count]\n"
        "  partkit_cli vehicle <seed> <out.json> [familyOrParent] [faction] [wealth] [count]\n"
        "  partkit_cli defs <seed> <guns_out.json> <vehicles_out.json> [variantsPerParent]\n"
        "  partkit_cli showcase <seed> <out.json> <gun_rifles|gun_cqb|gun_heavy|veh_technical|veh_buggy|veh_fleet>\n"
        "Environment:\n"
        "  PARTKIT_DATA_DIR (default: ../data)\n");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        partKitCliUsage();
        return 1;
    }

    const char* dataEnv = std::getenv("PARTKIT_DATA_DIR");
    const std::string dataDir = (dataEnv != nullptr && dataEnv[0] != '\0') ? std::string(dataEnv) : std::string("../data");
    const std::string rulesPath = dataDir + "/PartKitRules.json";
    const std::string texPath = dataDir + "/PartKitTextures.json";

    colony::partkits::Catalog catalog{};
    std::string err;
    if (!colony::partkits::loadCatalog(rulesPath, texPath, catalog, err)) {
        std::fprintf(stderr, "Failed to load part kit catalog: %s\n", err.c_str());
        return 1;
    }

    const std::string mode = argv[1];
    uint64_t seed = 1;
    if (!partKitCliParseU64(argv[2], seed)) {
        std::fprintf(stderr, "Invalid seed: %s\n", argv[2]);
        return 1;
    }

    if (mode == "gun" || mode == "vehicle") {
        const std::string outPath = argv[3];
        const std::string target = (argc >= 5) ? std::string(argv[4]) : std::string();
        const std::string faction = (argc >= 6) ? std::string(argv[5]) : std::string("Colony");
        float wealth = 80000.0f;
        if (argc >= 7 && !partKitCliParseFloat(argv[6], wealth)) {
            std::fprintf(stderr, "Invalid wealth: %s\n", argv[6]);
            return 1;
        }
        int count = 1;
        if (argc >= 8 && (!partKitCliParseInt(argv[7], count) || count < 1 || count > 64)) {
            std::fprintf(stderr, "Invalid count: %s\n", argv[7]);
            return 1;
        }

        std::vector<colony::partkits::GunVariant> guns;
        std::vector<colony::partkits::VehicleVariant> vehicles;
        for (int i = 0; i < count; ++i) {
            colony::partkits::VariantRequest req{};
            req.seed = seed + static_cast<uint64_t>(i) * 997ULL;
            req.factionId = faction;
            req.colonyWealth = wealth;
            if (!target.empty()) {
                if (target.rfind("Gun_", 0) == 0 || target.rfind("Vehicle_", 0) == 0 ||
                    target.rfind("Drone_", 0) == 0 || target.rfind("Gunship_", 0) == 0 ||
                    target.rfind("Shuttle_", 0) == 0) {
                    req.parentDefName = target;
                } else {
                    req.familyId = target;
                }
            }
            if (mode == "gun") {
                guns.push_back(colony::partkits::generateGunVariant(catalog, req));
            } else {
                vehicles.push_back(colony::partkits::generateVehicleVariant(catalog, req));
            }
        }

        const std::string json = colony::partkits::previewSceneToJson(guns, vehicles);
        if (!partKitCliWriteFile(outPath, json)) {
            std::fprintf(stderr, "Failed to write %s\n", outPath.c_str());
            return 1;
        }
        std::printf("Wrote %zu guns and %zu vehicles -> %s\n", guns.size(), vehicles.size(), outPath.c_str());
        return 0;
    }

    if (mode == "defs") {
        if (argc < 5) {
            partKitCliUsage();
            return 1;
        }
        const std::string gunsOut = argv[3];
        const std::string vehOut = argv[4];
        int perParent = 12;
        if (argc >= 6 && !partKitCliParseInt(argv[5], perParent)) {
            std::fprintf(stderr, "Invalid variantsPerParent: %s\n", argv[5]);
            return 1;
        }
        const auto guns = colony::partkits::generateLoadTimeGunVariants(catalog, seed, perParent);
        const auto vehs = colony::partkits::generateLoadTimeVehicleVariants(catalog, seed, perParent);
        if (!partKitCliWriteFile(gunsOut, colony::partkits::gunCatalogToThingDefsJson(guns)) ||
            !partKitCliWriteFile(vehOut, colony::partkits::vehicleCatalogToThingDefsJson(vehs))) {
            std::fprintf(stderr, "Failed to write output def files\n");
            return 1;
        }
        std::printf("Generated %zu gun variant defs -> %s\nGenerated %zu vehicle variant defs -> %s\n",
                    guns.size(), gunsOut.c_str(), vehs.size(), vehOut.c_str());
        return 0;
    }

    if (mode == "showcase") {
        if (argc < 5) {
            partKitCliUsage();
            return 1;
        }
        const std::string outPath = argv[3];
        const std::string preset = argv[4];
        std::vector<colony::partkits::GunVariant> guns;
        std::vector<colony::partkits::VehicleVariant> vehicles;

        auto addGun = [&](uint64_t s, const char* par, const char* fac, float w) {
            colony::partkits::VariantRequest req{};
            req.seed = s;
            req.parentDefName = par;
            req.factionId = fac;
            req.colonyWealth = w;
            guns.push_back(colony::partkits::generateGunVariant(catalog, req));
        };
        auto addVeh = [&](uint64_t s, const char* par, const char* fac, float w) {
            colony::partkits::VariantRequest req{};
            req.seed = s;
            req.parentDefName = par;
            req.factionId = fac;
            req.colonyWealth = w;
            vehicles.push_back(colony::partkits::generateVehicleVariant(catalog, req));
        };

        if (preset == "gun_rifles") {
            addGun(seed + 11, "Gun_AssaultRifle",    "FrayCompact", 65000.0f);
            addGun(seed + 23, "Gun_AssaultRifle",    "Pirate",      45000.0f);
            addGun(seed + 37, "Gun_SniperRifle",     "Concord",     450000.0f);
            addGun(seed + 53, "Gun_BoltActionRifle", "FreeHold",    55000.0f);
            addGun(seed + 71, "Gun_ChargeRifle",     "Concord",     500000.0f);
            addGun(seed + 89, "Gun_AssaultRifle",    "OldCrews",    380000.0f);
        } else if (preset == "gun_cqb") {
            addGun(seed + 13, "Gun_PumpShotgun",     "FreeHold",    50000.0f);
            addGun(seed + 29, "Gun_ChainShotgun",    "Pirate",      90000.0f);
            addGun(seed + 41, "Gun_HeavySMG",        "FrayCompact", 85000.0f);
            addGun(seed + 59, "Gun_Revolver",        "FreeHold",    40000.0f);
            addGun(seed + 73, "Gun_Autopistol",      "Concord",     320000.0f);
            addGun(seed + 97, "Gun_TechShotgun",     "OldCrews",    520000.0f);
        } else if (preset == "gun_heavy") {
            addGun(seed + 17, "Gun_LMG",             "FrayCompact", 140000.0f);
            addGun(seed + 31, "Gun_Minigun",         "Pirate",      260000.0f);
            addGun(seed + 47, "Gun_GrenadeLauncher", "FreeHold",    110000.0f);
            addGun(seed + 61, "Gun_EMPLauncher",     "Concord",     420000.0f);
            addGun(seed + 79, "Gun_ChargeRifle",     "OldCrews",    480000.0f);
            addGun(seed + 101,"Gun_HellcatRifle",    "Colony",      180000.0f);
        } else if (preset == "veh_technical") {
            addVeh(seed + 101, "Vehicle_Technical",  "Pirate",      95000.0f);
            addVeh(seed + 202, "Vehicle_Technical",  "FrayCompact", 140000.0f);
            addVeh(seed + 303, "Vehicle_Technical",  "Concord",     500000.0f);
        } else if (preset == "veh_buggy") {
            addVeh(seed + 404, "Vehicle_Buggy",      "FreeHold",    75000.0f);
            addVeh(seed + 505, "Vehicle_Buggy",      "Pirate",      110000.0f);
            addVeh(seed + 606, "Vehicle_Buggy",      "Colony",      220000.0f);
        } else if (preset == "veh_fleet") {
            addVeh(seed + 707, "Vehicle_QuadBike",   "FreeHold",    60000.0f);
            addVeh(seed + 808, "Vehicle_Motorcycle", "Pirate",      80000.0f);
            addVeh(seed + 909, "Drone_Skyrider",     "Concord",     450000.0f);
        } else {
            std::fprintf(stderr, "Unknown showcase preset: %s\n", preset.c_str());
            return 1;
        }

        const std::string json = colony::partkits::previewSceneToJson(guns, vehicles);
        if (!partKitCliWriteFile(outPath, json)) {
            std::fprintf(stderr, "Failed to write %s\n", outPath.c_str());
            return 1;
        }
        std::printf("Wrote showcase '%s' (%zu guns, %zu vehicles) -> %s\n",
                    preset.c_str(), guns.size(), vehicles.size(), outPath.c_str());
        return 0;
    }

    partKitCliUsage();
    return 1;
}
