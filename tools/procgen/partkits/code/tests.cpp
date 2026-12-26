#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#define DOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS
#include "doctest.h"

#include "PartKit.h"

#include <chrono>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

colony::partkits::Catalog partKitLoadTestCatalog() {
    colony::partkits::Catalog cat{};
    std::string err;
    const bool ok = colony::partkits::loadCatalog("../data/PartKitRules.json", "../data/PartKitTextures.json", cat, err);
    if (!ok) {
        std::fprintf(stderr, "Catalog load error: %s\n", err.c_str());
    }
    REQUIRE(ok);
    return cat;
}

}  // namespace

TEST_CASE("Catalog loads cleanly and covers all expected families and textures") {
    const auto cat = partKitLoadTestCatalog();
    CHECK(cat.gunFamilies.size() == 9);
    CHECK(cat.vehicleFamilies.size() == 7);
    CHECK(cat.gunParts.size() >= 80);
    CHECK(cat.vehicleParts.size() >= 80);
    CHECK(cat.surfaceLayers.size() >= 60);
    CHECK(cat.gunFinishes.size() >= 10);
    CHECK(cat.vehicleLiveries.size() >= 8);
    CHECK(cat.vehicleDamageStates.size() >= 5);
}

TEST_CASE("Determinism: identical seeds produce byte-identical gun and vehicle JSON") {
    const auto cat = partKitLoadTestCatalog();
    colony::partkits::VariantRequest greq{424242ULL, "Gun_AssaultRifle", "", "FrayCompact", 95000.0f};
    const auto g1 = colony::partkits::generateGunVariant(cat, greq);
    const auto g2 = colony::partkits::generateGunVariant(cat, greq);
    CHECK(colony::partkits::gunVariantToThingDefJson(g1) == colony::partkits::gunVariantToThingDefJson(g2));

    colony::partkits::VariantRequest vreq{777777ULL, "Vehicle_Technical", "", "Pirate", 160000.0f};
    const auto v1 = colony::partkits::generateVehicleVariant(cat, vreq);
    const auto v2 = colony::partkits::generateVehicleVariant(cat, vreq);
    CHECK(colony::partkits::vehicleVariantToThingDefJson(v1) == colony::partkits::vehicleVariantToThingDefJson(v2));
}

TEST_CASE("All generated gun variants pass socket, clearance, asset, and stat-bounds validation") {
    const auto cat = partKitLoadTestCatalog();
    const std::vector<std::string> facs{"Colony", "FrayCompact", "FreeHold", "Pirate", "ClanFierce", "Concord", "OldCrews"};
    const std::vector<float> wealths{12000.0f, 65000.0f, 220000.0f, 520000.0f};

    int totalChecked = 0;
    for (const auto& kv : cat.gunFamilies) {
        for (const auto& par : kv.second.parents) {
            for (int i = 0; i < 30; ++i) {
                colony::partkits::VariantRequest req{};
                req.seed = 10000ULL + static_cast<uint64_t>(totalChecked) * 7919ULL;
                req.parentDefName = par.defName;
                req.factionId = facs[static_cast<size_t>(i) % facs.size()];
                req.colonyWealth = wealths[static_cast<size_t>(i) % wealths.size()];

                const auto gv = colony::partkits::generateGunVariant(cat, req);
                const auto rep = colony::partkits::validateGunVariant(cat, gv);
                if (!rep.valid) {
                    for (const auto& e : rep.errors) {
                        std::fprintf(stderr, "Gun validation fail [%s seed=%llu]: %s\n",
                                     par.defName.c_str(), static_cast<unsigned long long>(req.seed), e.c_str());
                    }
                }
                REQUIRE(rep.valid);
                CHECK(rep.overlapCount == 0);
                CHECK(rep.missingSocketCount == 0);
                CHECK(rep.detachedPartCount == 0);
                CHECK(rep.statOutOfBoundsCount == 0);
                CHECK(rep.missingAssetCount == 0);
                ++totalChecked;
            }
        }
    }
    CHECK(totalChecked == 18 * 30);
}

TEST_CASE("All generated vehicle variants pass socket, clearance, ground-contact, asset, and stat-bounds validation") {
    const auto cat = partKitLoadTestCatalog();
    const std::vector<std::string> facs{"Colony", "FrayCompact", "FreeHold", "Pirate", "Concord", "OldCrews"};
    const std::vector<float> wealths{15000.0f, 75000.0f, 240000.0f, 550000.0f};

    int totalChecked = 0;
    for (const auto& kv : cat.vehicleFamilies) {
        for (const auto& par : kv.second.parents) {
            for (int i = 0; i < 40; ++i) {
                colony::partkits::VariantRequest req{};
                req.seed = 50000ULL + static_cast<uint64_t>(totalChecked) * 6271ULL;
                req.parentDefName = par.defName;
                req.factionId = facs[static_cast<size_t>(i) % facs.size()];
                req.colonyWealth = wealths[static_cast<size_t>(i) % wealths.size()];

                const auto vv = colony::partkits::generateVehicleVariant(cat, req);
                const auto rep = colony::partkits::validateVehicleVariant(cat, vv);
                if (!rep.valid) {
                    for (const auto& e : rep.errors) {
                        std::fprintf(stderr, "Vehicle validation fail [%s seed=%llu]: %s\n",
                                     par.defName.c_str(), static_cast<unsigned long long>(req.seed), e.c_str());
                    }
                }
                REQUIRE(rep.valid);
                CHECK(rep.overlapCount == 0);
                CHECK(rep.missingSocketCount == 0);
                CHECK(rep.detachedPartCount == 0);
                CHECK(rep.statOutOfBoundsCount == 0);
                CHECK(rep.missingAssetCount == 0);
                ++totalChecked;
            }
        }
    }
    CHECK(totalChecked == 7 * 40);
}

TEST_CASE("Variety spread per gun and vehicle family: no single variant dominates") {
    const auto cat = partKitLoadTestCatalog();
    const std::vector<std::string> facs{"Colony", "FrayCompact", "FreeHold", "Pirate", "Concord", "OldCrews"};
    const int kSamples = 160;

    for (const auto& kv : cat.gunFamilies) {
        std::map<std::string, int> sigCounts;
        for (int i = 0; i < kSamples; ++i) {
            colony::partkits::VariantRequest req{};
            req.seed = 900000ULL + static_cast<uint64_t>(i) * 104729ULL;
            req.familyId = kv.first;
            req.parentDefName = kv.second.parents.front().defName;
            req.factionId = facs[static_cast<size_t>(i) % facs.size()];
            req.colonyWealth = 20000.0f + static_cast<float>((i % 4) * 140000);
            const auto gv = colony::partkits::generateGunVariant(cat, req);
            ++sigCounts[gv.partSignature];
        }
        int maxShareCount = 0;
        for (const auto& sc : sigCounts) {
            if (sc.second > maxShareCount) maxShareCount = sc.second;
        }
        const float maxShare = static_cast<float>(maxShareCount) / static_cast<float>(kSamples);
        CHECK(sigCounts.size() >= 30);
        CHECK(maxShare <= 0.25f);
    }

    for (const auto& kv : cat.vehicleFamilies) {
        std::map<std::string, int> sigCounts;
        for (int i = 0; i < kSamples; ++i) {
            colony::partkits::VariantRequest req{};
            req.seed = 1200000ULL + static_cast<uint64_t>(i) * 104729ULL;
            req.familyId = kv.first;
            req.parentDefName = kv.second.parents.front().defName;
            req.factionId = facs[static_cast<size_t>(i) % facs.size()];
            req.colonyWealth = 20000.0f + static_cast<float>((i % 4) * 140000);
            const auto vv = colony::partkits::generateVehicleVariant(cat, req);
            ++sigCounts[vv.partSignature];
        }
        int maxShareCount = 0;
        for (const auto& sc : sigCounts) {
            if (sc.second > maxShareCount) maxShareCount = sc.second;
        }
        const float maxShare = static_cast<float>(maxShareCount) / static_cast<float>(kSamples);
        CHECK(sigCounts.size() >= 25);
        CHECK(maxShare <= 0.25f);
    }
}

TEST_CASE("Raider and trader loadouts scale with colony wealth and respect faction identity") {
    const auto cat = partKitLoadTestCatalog();
    float earlySumVal = 0.0f;
    float endgameSumVal = 0.0f;
    float pirateWearSum = 0.0f;
    float concordWearSum = 0.0f;
    const int kN = 80;

    for (int i = 0; i < kN; ++i) {
        const auto gEarly = colony::partkits::pickRaiderGunVariant(cat, "FrayCompact", 12000.0f, "Primary", 1000ULL + static_cast<uint64_t>(i));
        const auto gLate = colony::partkits::pickRaiderGunVariant(cat, "FrayCompact", 550000.0f, "Primary", 2000ULL + static_cast<uint64_t>(i));
        earlySumVal += gEarly.stats.marketValue;
        endgameSumVal += gLate.stats.marketValue;

        const auto gPir = colony::partkits::pickRaiderGunVariant(cat, "Pirate", 80000.0f, "Primary", 3000ULL + static_cast<uint64_t>(i));
        const auto gCon = colony::partkits::pickRaiderGunVariant(cat, "Concord", 450000.0f, "Primary", 4000ULL + static_cast<uint64_t>(i));
        pirateWearSum += gPir.wear;
        concordWearSum += gCon.wear;

        CHECK(colony::partkits::validateGunVariant(cat, gEarly).valid);
        CHECK(colony::partkits::validateGunVariant(cat, gLate).valid);
        CHECK(colony::partkits::validateGunVariant(cat, gPir).valid);
        CHECK(colony::partkits::validateGunVariant(cat, gCon).valid);
    }
    CHECK(endgameSumVal > earlySumVal * 1.35f);
    CHECK(pirateWearSum > concordWearSum * 1.8f);

    const auto traderStock = colony::partkits::pickTraderStockGuns(cat, "FrayCompact", 150000.0f, 12, 8888ULL);
    REQUIRE(traderStock.size() == 12);
    for (const auto& g : traderStock) {
        CHECK(colony::partkits::validateGunVariant(cat, g).valid);
    }

    const auto pirateVeh = colony::partkits::pickFactionVehicleVariant(cat, "Pirate", 120000.0f, "", 7777ULL);
    CHECK(colony::partkits::validateVehicleVariant(cat, pirateVeh).valid);

    // Verify Technicals and Buggies mount weapon turrets cleanly and Concord never rolls Pirate liveries
    int techArmed = 0;
    int buggyArmed = 0;
    for (int i = 0; i < 40; ++i) {
        const auto tv = colony::partkits::generateVehicleVariant(cat, {9000ULL + static_cast<uint64_t>(i), "Vehicle_Technical", "", "Concord", 450000.0f});
        CHECK(colony::partkits::validateVehicleVariant(cat, tv).valid);
        CHECK(tv.liveryId.find("Pirate") == std::string::npos);
        if (!tv.stats.mountedWeaponDef.empty()) ++techArmed;

        const auto bv = colony::partkits::generateVehicleVariant(cat, {9500ULL + static_cast<uint64_t>(i), "Vehicle_Buggy", "", "Pirate", 120000.0f});
        CHECK(colony::partkits::validateVehicleVariant(cat, bv).valid);
        if (!bv.stats.mountedWeaponDef.empty()) ++buggyArmed;
    }
    CHECK(techArmed >= 12);
    CHECK(buggyArmed >= 12);
}

TEST_CASE("Naming rules never emit RimWorld proper names") {
    const auto cat = partKitLoadTestCatalog();
    const std::vector<std::string> forbidden{
        "RimWorld", "Glitterworld", "Urbworld", "Archotech", "Mechanoid", "Plasteel", "Outlander", "Yttakin", "Impid", "Sanguophage", "Hussar"
    };
    const auto guns = colony::partkits::generateLoadTimeGunVariants(cat, 1337ULL, 8);
    const auto vehs = colony::partkits::generateLoadTimeVehicleVariants(cat, 1337ULL, 8);
    for (const auto& g : guns) {
        for (const auto& bad : forbidden) {
            CHECK(g.displayName.find(bad) == std::string::npos);
        }
    }
    for (const auto& v : vehs) {
        for (const auto& bad : forbidden) {
            CHECK(v.displayName.find(bad) == std::string::npos);
        }
    }
}

TEST_CASE("Load-time catalog budget and timing") {
    const auto cat = partKitLoadTestCatalog();
    const auto t0 = std::chrono::steady_clock::now();
    const auto guns = colony::partkits::generateLoadTimeGunVariants(cat, 2026ULL, 12);
    const auto vehs = colony::partkits::generateLoadTimeVehicleVariants(cat, 2026ULL, 12);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    size_t totalAttachments = 0;
    for (const auto& g : guns) totalAttachments += g.attachments.size();
    for (const auto& v : vehs) totalAttachments += v.attachments.size();

    std::printf("[BUDGET] Load-time generation: %zu gun variants + %zu vehicle variants (%zu attachments) in %.2f ms\n",
                guns.size(), vehs.size(), totalAttachments, ms);

    CHECK(guns.size() == 18 * 12);
    CHECK(vehs.size() == 7 * 12);
    CHECK(ms < 500.0);
}
