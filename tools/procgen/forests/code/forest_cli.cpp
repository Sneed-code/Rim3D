#include "ColonySim/ForestGen.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <ios>
#include <string>

namespace {

bool forestCliParseU64(const char* str, uint64_t& out) {
    if (str == nullptr || str[0] == '\0' || str[0] == '-') {
        return false;
    }
    errno = 0;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(str, &end, 10);
    if (errno != 0 || end == str || *end != '\0') {
        return false;
    }
    out = static_cast<uint64_t>(v);
    return true;
}

bool forestCliParseInt(const char* str, int& out) {
    if (str == nullptr || str[0] == '\0') {
        return false;
    }
    errno = 0;
    char* end = nullptr;
    const long v = std::strtol(str, &end, 10);
    if (errno != 0 || end == str || *end != '\0') {
        return false;
    }
    out = static_cast<int>(v);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr,
                     "Usage: forest_cli <rules.json> <props.json> <out.json> [scenario] [seed] [size] [rx,ry,rw,rh]\n"
                     "  scenarios: rainforest_gap | mangrove_coast | cloud_forest_range | bamboo_river | full_1km\n");
        return 1;
    }

    const std::string rulesPath = argv[1];
    const std::string propsPath = argv[2];
    const std::string outPath = argv[3];
    const std::string scenario = (argc >= 5) ? argv[4] : "rainforest_gap";
    uint64_t seed = 42;
    if (argc >= 6 && !forestCliParseU64(argv[5], seed)) {
        std::fprintf(stderr, "Invalid seed: %s\n", argv[5]);
        return 1;
    }
    int size = (scenario == "full_1km") ? 1024 : 96;
    if (argc >= 7 && (!forestCliParseInt(argv[6], size) || size < 32 || size > 2048)) {
        std::fprintf(stderr, "Invalid size (32..2048): %s\n", argv[6]);
        return 1;
    }

    int rx = 0, ry = 0, rw = 0, rh = 0;
    if (argc >= 8) {
        if (std::sscanf(argv[7], "%d,%d,%d,%d", &rx, &ry, &rw, &rh) != 4) {
            std::fprintf(stderr, "Invalid region rx,ry,rw,rh: %s\n", argv[7]);
            return 1;
        }
    }

    colony::forest::ForestRules rules{};
    std::string err;
    if (!colony::forest::loadForestRules(rulesPath, propsPath, rules, err)) {
        std::fprintf(stderr, "Failed to load rules: %s\n", err.c_str());
        return 1;
    }

    const colony::forest::ForestMapInput mapInput = colony::forest::makeScenarioMap(scenario, size, size, seed);
    const colony::forest::ForestResult result = colony::forest::generateForest(mapInput, rules);

    std::printf("Forest '%s' (%dx%d, seed=%llu): %.1f ms (P1=%.1f P2=%.1f P3=%.1f P4=%.1f P5=%.1f P6=%.1f)\n",
                scenario.c_str(), size, size, static_cast<unsigned long long>(seed), result.stats.totalMs,
                result.stats.passMs[0], result.stats.passMs[1], result.stats.passMs[2], result.stats.passMs[3],
                result.stats.passMs[4], result.stats.passMs[5]);
    std::printf("  Sim plants: %zu (trees=%zu, treeShare=%.3f) | Props: %zu | Treefall gaps: %zu\n",
                result.stats.totalPlants, result.stats.totalTrees, result.stats.treeShare, result.stats.totalProps,
                result.stats.totalGaps);
    std::printf("  Layers: Emergent=%zu Canopy=%zu SubCanopy=%zu Understory=%zu Ground=%zu\n",
                result.stats.plantsByLayer[0], result.stats.plantsByLayer[1], result.stats.plantsByLayer[2],
                result.stats.plantsByLayer[3], result.stats.plantsByLayer[4]);

    if (outPath != "-") {
        const std::string json = colony::forest::exportForestJson(mapInput, result, rules, rx, ry, rw, rh);
        std::ofstream ofs(outPath, std::ios::out | std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            std::fprintf(stderr, "Failed to open output: %s\n", outPath.c_str());
            return 1;
        }
        ofs.write(json.data(), static_cast<std::streamsize>(json.size()));
        if (!ofs.good()) {
            std::fprintf(stderr, "Failed to write output: %s\n", outPath.c_str());
            return 1;
        }
        std::printf("  Wrote %s (%zu bytes)\n", outPath.c_str(), json.size());
    }
    return 0;
}
