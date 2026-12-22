#include "ColonySim/InteriorGen.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

namespace {

bool interiorGenCliParseU64(const char* str, uint64_t& out) {
    if (!str || !str[0] || str[0] == '-') return false;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(str, &end, 10);
    if (end == str || *end != '\0') return false;
    out = static_cast<uint64_t>(v);
    return true;
}

bool interiorGenCliParseSize(const char* str, int& w, int& d) {
    if (!str) return false;
    const char* xPos = std::strchr(str, 'x');
    if (!xPos) return false;
    w = std::atoi(str);
    d = std::atoi(xPos + 1);
    return w >= 6 && d >= 6 && w <= 48 && d <= 48;
}

void interiorGenCliUsage() {
    std::fprintf(stderr,
                 "Usage: interior_cli --out <out.json> [options]\n"
                 "  --data <dir>         Folder of interior_textures.json (default: ../data)\n"
                 "  --type <name>        Building type (default: family_house)\n"
                 "  --size <WxD>         Footprint cells, e.g. 14x12 (default: type default)\n"
                 "  --storeys <1..4>     Walkable storeys (default: type default)\n"
                 "  --seed <u64>         Seed (default: 42)\n"
                 "  --wealth <poor|middle|rich>\n"
                 "  --era <Lattice|Fray|Reach|Concord>\n"
                 "  --state <tidy|lived_in|abandoned|looted>\n"
                 "  --faction <FrayCompact|Concord|FreeHold|Clan|Pirate>\n"
                 "  --party-left / --party-right / --party-back\n"
                 "  --thalassa <thalassa.json> --plot <plotId>   Fill a Thalassa plot directly\n");
}

}  // namespace

int main(int argc, char** argv) {
    std::string dataDir = "../data";
    std::string outPath;
    std::string thalassaPath;
    std::string plotId;
    colony::interiors::FootprintSpec spec{};
    spec.seed = 42;
    spec.width = 0;
    spec.depth = 0;
    spec.storeys = 0;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto needNext = [&](std::string& dst) -> bool {
            if (i + 1 >= argc) return false;
            dst = argv[++i];
            return true;
        };
        std::string val;
        if (arg == "--data" && needNext(val)) {
            dataDir = val;
        } else if (arg == "--out" && needNext(val)) {
            outPath = val;
        } else if (arg == "--type" && needNext(val)) {
            spec.buildingType = val;
        } else if (arg == "--size" && needNext(val)) {
            if (!interiorGenCliParseSize(val.c_str(), spec.width, spec.depth)) {
                std::fprintf(stderr, "Invalid --size: %s\n", val.c_str());
                return 1;
            }
        } else if (arg == "--storeys" && needNext(val)) {
            spec.storeys = std::atoi(val.c_str());
        } else if (arg == "--seed" && needNext(val)) {
            if (!interiorGenCliParseU64(val.c_str(), spec.seed)) {
                std::fprintf(stderr, "Invalid --seed: %s\n", val.c_str());
                return 1;
            }
        } else if (arg == "--wealth" && needNext(val)) {
            if (!colony::interiors::parseWealth(val, spec.wealth)) {
                std::fprintf(stderr, "Invalid --wealth: %s\n", val.c_str());
                return 1;
            }
        } else if (arg == "--era" && needNext(val)) {
            if (!colony::interiors::parseEra(val, spec.era)) {
                std::fprintf(stderr, "Invalid --era: %s\n", val.c_str());
                return 1;
            }
        } else if (arg == "--state" && needNext(val)) {
            if (!colony::interiors::parseState(val, spec.state)) {
                std::fprintf(stderr, "Invalid --state: %s\n", val.c_str());
                return 1;
            }
        } else if (arg == "--faction" && needNext(val)) {
            if (!colony::interiors::parseFaction(val, spec.faction)) {
                std::fprintf(stderr, "Invalid --faction: %s\n", val.c_str());
                return 1;
            }
        } else if (arg == "--party-left") {
            spec.partyLeft = true;
        } else if (arg == "--party-right") {
            spec.partyRight = true;
        } else if (arg == "--party-back") {
            spec.partyBack = true;
        } else if (arg == "--thalassa" && needNext(val)) {
            thalassaPath = val;
        } else if (arg == "--plot" && needNext(val)) {
            plotId = val;
        } else {
            interiorGenCliUsage();
            return 1;
        }
    }

    if (outPath.empty()) {
        interiorGenCliUsage();
        return 1;
    }

    colony::interiors::RuleDatabase db;
    if (!db.loadFromFiles("../../../../data/defs/Rules/InteriorRules.json", dataDir + "/interior_textures.json")) {
        std::fprintf(stderr, "Error loading rules: %s\n", db.error.c_str());
        return 1;
    }

    if (!thalassaPath.empty() && !plotId.empty()) {
        std::ifstream tfs(thalassaPath);
        if (!tfs.is_open()) {
            std::fprintf(stderr, "Failed to open Thalassa JSON: %s\n", thalassaPath.c_str());
            return 1;
        }
        const colony::interiors::Json th = colony::interiors::Json::parse(tfs, nullptr, false);
        if (th.is_discarded() || !th.contains("plots") || !th["plots"].contains(plotId)) {
            std::fprintf(stderr, "Plot not found in Thalassa JSON: %s\n", plotId.c_str());
            return 1;
        }
        if (!colony::interiors::footprintFromThalassaPlot(db, plotId, th["plots"][plotId], spec.seed, spec)) {
            std::fprintf(stderr, "Failed to map Thalassa plot: %s\n", plotId.c_str());
            return 1;
        }
    } else {
        if (!db.rules["buildingTypes"].contains(spec.buildingType)) {
            std::fprintf(stderr, "Unknown buildingType: %s\n", spec.buildingType.c_str());
            return 1;
        }
        const auto& bt = db.rules["buildingTypes"][spec.buildingType];
        if (spec.width <= 0) spec.width = bt.value("defaultW", 14);
        if (spec.depth <= 0) spec.depth = bt.value("defaultD", 12);
        if (spec.storeys <= 0) spec.storeys = bt.value("defaultStoreys", 1);
    }

    const auto t0 = std::chrono::steady_clock::now();
    const colony::interiors::InteriorPlan plan = colony::interiors::generateInterior(db, spec);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    if (!plan.valid) {
        std::fprintf(stderr, "Generation failed: %s\n", plan.error.c_str());
        return 1;
    }

    const std::string jsonStr = colony::interiors::toJsonString(plan, db, 2);
    std::ofstream ofs(outPath, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        std::fprintf(stderr, "Failed to open output file: %s\n", outPath.c_str());
        return 1;
    }
    ofs.write(jsonStr.data(), static_cast<std::streamsize>(jsonStr.size()));
    if (!ofs.good()) {
        std::fprintf(stderr, "Failed to write output file: %s\n", outPath.c_str());
        return 1;
    }

    int storedStacks = 0;
    for (const auto& p : plan.pieces) {
        storedStacks += static_cast<int>(p.storedItems.size());
    }
    std::printf("Generated %s (%dx%d, %d storey, %s/%s/%s/%s, seed=%llu) in %.2f ms: "
                "%zu rooms, %zu openings, %zu pieces, %d stored stacks, %zu filth -> %s\n",
                plan.spec.buildingType.c_str(), plan.spec.width, plan.spec.depth, plan.spec.storeys,
                colony::interiors::wealthName(plan.spec.wealth),
                colony::interiors::eraName(plan.spec.era),
                colony::interiors::stateName(plan.spec.state),
                colony::interiors::factionName(plan.spec.faction),
                static_cast<unsigned long long>(plan.spec.seed),
                ms, plan.rooms.size(), plan.openings.size(), plan.pieces.size(),
                storedStacks, plan.filth.size(), outPath.c_str());
    return 0;
}
