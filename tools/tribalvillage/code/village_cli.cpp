#include "TribalVillage.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <ios>
#include <string>

namespace {

bool tvParseU64(const char* str, uint64_t& out) {
    if (str == nullptr || str[0] == '\0' || str[0] == '-') {
        return false;
    }
    errno = 0;
    char* end = nullptr;
    const unsigned long long val = std::strtoull(str, &end, 10);
    if (errno != 0 || end == str || *end != '\0') {
        return false;
    }
    out = static_cast<uint64_t>(val);
    return true;
}

bool tvParseInt(const char* str, int& out) {
    if (str == nullptr || str[0] == '\0') {
        return false;
    }
    errno = 0;
    char* end = nullptr;
    const long val = std::strtol(str, &end, 10);
    if (errno != 0 || end == str || *end != '\0') {
        return false;
    }
    if (val < -1000000L || val > 1000000L) {
        return false;
    }
    out = static_cast<int>(val);
    return true;
}

bool tvParseClan(const char* str, colony::tribalvillage::ClanKind& out) {
    if (std::strcmp(str, "gentle") == 0 || std::strcmp(str, "ClanGentle") == 0) {
        out = colony::tribalvillage::ClanKind::Gentle;
        return true;
    }
    if (std::strcmp(str, "fierce") == 0 || std::strcmp(str, "ClanFierce") == 0) {
        out = colony::tribalvillage::ClanKind::Fierce;
        return true;
    }
    if (std::strcmp(str, "savage") == 0 || std::strcmp(str, "ClanSavage") == 0) {
        out = colony::tribalvillage::ClanKind::Savage;
        return true;
    }
    return false;
}

bool tvParseWater(const char* str, colony::tribalvillage::WaterEdge& out) {
    if (std::strcmp(str, "none") == 0) {
        out = colony::tribalvillage::WaterEdge::None;
        return true;
    }
    if (std::strcmp(str, "north") == 0) {
        out = colony::tribalvillage::WaterEdge::North;
        return true;
    }
    if (std::strcmp(str, "south") == 0) {
        out = colony::tribalvillage::WaterEdge::South;
        return true;
    }
    if (std::strcmp(str, "east") == 0) {
        out = colony::tribalvillage::WaterEdge::East;
        return true;
    }
    if (std::strcmp(str, "west") == 0) {
        out = colony::tribalvillage::WaterEdge::West;
        return true;
    }
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3 || argc > 7) {
        std::fprintf(stderr,
                     "Usage: village_cli <seed> <out.json> [gentle|fierce|savage] [population] "
                     "[none|north|south|east|west] [siteSize]\n");
        return 1;
    }

    colony::tribalvillage::VillageSpec spec{};
    if (!tvParseU64(argv[1], spec.seed_)) {
        std::fprintf(stderr, "Invalid seed: %s\n", argv[1]);
        return 1;
    }
    const char* outPath = argv[2];

    if (argc >= 4 && !tvParseClan(argv[3], spec.clan_)) {
        std::fprintf(stderr, "Invalid clan kind (expected gentle|fierce|savage): %s\n", argv[3]);
        return 1;
    }
    if (argc >= 5 && !tvParseInt(argv[4], spec.population_)) {
        std::fprintf(stderr, "Invalid population: %s\n", argv[4]);
        return 1;
    }
    if (argc >= 6 && !tvParseWater(argv[5], spec.waterEdge_)) {
        std::fprintf(stderr, "Invalid water edge (expected none|north|south|east|west): %s\n", argv[5]);
        return 1;
    }
    if (argc >= 7) {
        int siteSize = 44;
        if (!tvParseInt(argv[6], siteSize) || siteSize < 28 || siteSize > 128) {
            std::fprintf(stderr, "Invalid siteSize (expected 28..128): %s\n", argv[6]);
            return 1;
        }
        spec.siteWidth_ = siteSize;
        spec.siteDepth_ = siteSize;
    }

    const colony::tribalvillage::Village village = colony::tribalvillage::generate(spec);
    const std::string json = colony::tribalvillage::toJson(village);

    std::ofstream ofs(outPath, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        std::fprintf(stderr, "Failed to open output file: %s\n", outPath);
        return 1;
    }
    ofs.write(json.data(), static_cast<std::streamsize>(json.size()));
    if (!ofs.good()) {
        std::fprintf(stderr, "Failed to write output file: %s\n", outPath);
        return 1;
    }

    std::printf("Generated %s village (seed=%llu, pop=%d, water=%s): %d buildings, %d pieces, %d beds -> %s\n",
                colony::tribalvillage::clanName(village.spec_.clan_),
                static_cast<unsigned long long>(village.spec_.seed_),
                village.spec_.population_,
                colony::tribalvillage::waterEdgeName(village.spec_.waterEdge_),
                static_cast<int>(village.buildings_.size()),
                colony::tribalvillage::totalPieceCount(village),
                colony::tribalvillage::countBeds(village),
                outPath);
    return 0;
}
