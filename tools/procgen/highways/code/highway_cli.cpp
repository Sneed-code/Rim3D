#include "HighwayMesh.h"

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

namespace {

colony::highways::InterchangeKind hwGenCliParseMode(const std::string &mode) {
    if (mode == "diamond") {
        return colony::highways::InterchangeKind::Diamond;
    }
    if (mode == "parclo" || mode == "cloverleaf") {
        return colony::highways::InterchangeKind::PartialCloverleaf;
    }
    if (mode == "trumpet") {
        return colony::highways::InterchangeKind::Trumpet;
    }
    if (mode == "stacked" || mode == "stack") {
        return colony::highways::InterchangeKind::Stacked;
    }
    if (mode == "ringway" || mode == "ring") {
        return colony::highways::InterchangeKind::Ringway;
    }
    return colony::highways::InterchangeKind::Diamond;
}

void hwGenCliUsage() {
    std::cerr << "Usage: highway_cli [--mode diamond|parclo|trumpet|stacked|ringway | --tile <astra_tile.json>]\n"
              << "                   [--assets <assets_dir>] [--district HA] [--seed 6650] [--hour 20]\n"
              << "                   [--out <out.json>] [--fixtures-out <fixtures.json>] [--mesh-out <mesh.json>]\n";
}

}  // namespace

int main(int argc, char **argv) {
    std::string mode = "diamond";
    std::string tilePath;
    std::string assetsDir = "../assets";
    std::string district = "HA";
    std::string outPath;
    std::string fixturesOutPath;
    std::string meshOutPath;
    std::uint64_t seed = 6650ULL;
    int hour = 20;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto nextVal = [&]() -> std::string {
            if (i + 1 < argc) {
                return std::string(argv[++i]);
            }
            return "";
        };
        if (arg == "--mode") {
            mode = nextVal();
        } else if (arg == "--tile") {
            tilePath = nextVal();
        } else if (arg == "--assets") {
            assetsDir = nextVal();
        } else if (arg == "--district") {
            district = nextVal();
        } else if (arg == "--seed") {
            seed = std::strtoull(nextVal().c_str(), nullptr, 10);
        } else if (arg == "--hour") {
            hour = std::atoi(nextVal().c_str());
        } else if (arg == "--out") {
            outPath = nextVal();
        } else if (arg == "--fixtures-out") {
            fixturesOutPath = nextVal();
        } else if (arg == "--mesh-out") {
            meshOutPath = nextVal();
        } else if (arg == "--help" || arg == "-h") {
            hwGenCliUsage();
            return 0;
        }
    }

    colony::highways::HighwayRules rules;
    if (!rules.loadFromFolder(assetsDir)) {
        std::cerr << "Failed to load highway rules/textures/props from: " << assetsDir << "\n";
        return 1;
    }

    colony::highways::HighwayOutput output;
    if (!tilePath.empty()) {
        std::ifstream tf(tilePath);
        if (!tf) {
            std::cerr << "Cannot open tile file: " << tilePath << "\n";
            return 1;
        }
        const colony::highways::Json tileJson = colony::highways::Json::parse(tf, nullptr, false);
        if (tileJson.is_discarded() || !tileJson.is_object()) {
            std::cerr << "Invalid tile JSON: " << tilePath << "\n";
            return 1;
        }
        output = colony::highways::generateHighwaysForAstraTile(tileJson, rules, seed, hour);
    } else {
        const colony::highways::InterchangeKind icKind = hwGenCliParseMode(mode);
        const colony::highways::HighwaySceneInput scene =
            colony::highways::buildInterchangeShowcaseScene(icKind, rules, district);
        output = colony::highways::generateHighways(scene, rules, seed, hour);
    }

    const colony::highways::Json serialized = colony::highways::highwayOutputToJson(output);
    if (!outPath.empty()) {
        std::ofstream of(outPath);
        if (!of) {
            std::cerr << "Cannot write output: " << outPath << "\n";
            return 1;
        }
        of << serialized.dump(2) << '\n';
    }
    if (!fixturesOutPath.empty()) {
        std::ofstream ff(fixturesOutPath);
        if (!ff) {
            std::cerr << "Cannot write fixtures output: " << fixturesOutPath << "\n";
            return 1;
        }
        ff << colony::highways::highwayPiecesToAstraFixtures(output).dump(2) << '\n';
    }

    if (!meshOutPath.empty()) {
        std::ofstream mf(meshOutPath);
        if (!mf) {
            std::cerr << "Cannot write mesh output: " << meshOutPath << "\n";
            return 1;
        }
        colony::highways::Json meshJson;
        meshJson["meshes"] = colony::highways::routeMeshesToJson(colony::highways::buildRouteMeshes(output, rules));
        mf << meshJson.dump() << '\n';
    }

    const auto &s = output.stats;
    std::cout << "scene=" << output.sceneId << " seed=" << output.seed << " hour=" << output.hour
              << " routes=" << s.routeCount << " pieces=" << s.pieceCount
              << " (decks=" << s.deckCount << " ramps=" << s.rampCount
              << " piers[S/H/P/B/M]=" << s.pierSingleCount << "/" << s.pierHammerheadCount << "/"
              << s.pierPortalCount << "/" << s.pierBentCount << "/" << s.pierMaglevCount
              << " abut=" << s.abutmentCount << " joints=" << s.jointCount
              << " noiseWalls=" << s.noiseWallCount << ")"
              << " props=" << s.propCount << " bays[mkt/shl/mnt]=" << s.underDeckMarketBays << "/"
              << s.underDeckShelterBays << "/" << s.underDeckMaintenanceBays
              << " decals=" << s.decalCount << " lights=" << s.lightCount
              << " walkCells=" << s.walkableCellCount << " portals=" << s.rampPortalCellCount
              << " layers=" << s.uniqueLayerCount << " maxVarShare=" << s.maxSingleVariantShare
              << " minStreetClr=" << s.minStreetClearanceM << "m"
              << " maxRampGrade=" << s.maxRampGrade << " maxSuperelev=" << s.maxSuperelevation
              << " elapsed=" << s.elapsedMs << "ms\n";
    return 0;
}
