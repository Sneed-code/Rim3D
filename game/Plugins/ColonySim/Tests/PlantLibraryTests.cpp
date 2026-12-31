// The plant library (docs/design/plant-library.md): which model stands for a plant, by climate, soil and wetness.

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/PlantLibrary.h"
#include "ColonySim/Plants.h"
#include "ColonySim/ProcDress.h"

#include <doctest.h>

#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace colony;

namespace {

const DefDatabase& plantLibDefs() {
    static const DefDatabase defs = [] {
        DefDatabase db;
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, db, errors);
        return db;
    }();
    return defs;
}

const PlantLibrary& plantLibGame() {
    static const PlantLibrary lib = PlantLibrary::from(plantLibDefs());
    return lib;
}

// Share of each species over a square of ground.
std::map<std::string, int> plantLibCensus(const char* draw, const PlantSite& site, float side, float x0 = 0.0f, uint64_t seed = 7, PlantAge age = PlantAge::Grown) {
    std::map<std::string, int> seen;
    for (float x = 0.5f; x < side; x += 2.0f) {
        for (float y = 0.5f; y < side; y += 2.0f) {
            const PlantPick p = plantLibGame().pick(draw, site, x0 + x, y, age, seed);
            if (p.valid()) ++seen[plantLibGame().species()[static_cast<size_t>(p.species)].id];
        }
    }
    return seen;
}

const PlantSite kPlantLibForest{26.0f, 2200.0f, 0.5f, 1.0f, 0.8f, 0.0f, 4.0f};
const PlantSite kPlantLibGap{26.0f, 2200.0f, 0.45f, 1.0f, 0.1f, 0.0f, 4.0f};
const PlantSite kPlantLibBeach{27.0f, 2200.0f, 0.2f, 0.3f, 0.1f, 0.9f, 1.0f};
const PlantSite kPlantLibMudflat{27.0f, 2200.0f, 0.95f, 0.7f, 0.3f, 0.8f, 0.3f};
const PlantSite kPlantLibCloud{19.0f, 3000.0f, 0.65f, 0.9f, 0.6f, 0.0f, 24.0f};
const PlantSite kPlantLibRidge{26.0f, 1300.0f, 0.1f, 0.5f, 0.1f, 0.0f, 14.0f};

}  // namespace

TEST_CASE("plant library: every species has models, sound ranges and something that asks for it") {
    const PlantLibrary& lib = plantLibGame();
    CHECK(lib.species().size() >= 95);
    CHECK(lib.models().size() >= 700);
    std::set<std::string> meshes;
    for (const PlantModel& m : lib.models()) {
        CHECK_MESSAGE(meshes.insert(m.mesh).second, m.mesh);
        CHECK_MESSAGE(m.heightM > 0.0f, m.mesh);
        CHECK_MESSAGE(m.radiusM > 0.0f, m.mesh);
    }
    for (const PlantSpecies& s : lib.species()) {
        for (const PlantRange& r : s.niche) {
            CHECK_MESSAGE(r.low <= r.bestLow, s.id);
            CHECK_MESSAGE(r.bestLow <= r.bestHigh, s.id);
            CHECK_MESSAGE(r.bestHigh <= r.high, s.id);
        }
    }
    // Every species in the rules came through, and every plant def named in a draw exists here or in the forest's own list.
    const Def* rules = plantLibDefs().find("Rules", "PlantLibrary");
    if (rules != nullptr) CHECK(rules->count("species") == lib.species().size());
    CHECK(lib.drawIndex("Plant_Bush") >= 0);
    CHECK(lib.drawIndex("Epiphyte") >= 0);
    CHECK(lib.drawIndex("NoSuchPlant") == -1);
}

TEST_CASE("plant library: the same spot always looks the same") {
    const PlantPick a = plantLibGame().pick("Plant_Bush", kPlantLibForest, 31.0f, 77.0f, PlantAge::Grown, 42, 1.1f);
    const PlantPick b = plantLibGame().pick("Plant_Bush", kPlantLibForest, 31.0f, 77.0f, PlantAge::Grown, 42, 1.1f);
    CHECK(a.valid());
    CHECK(a.model == b.model);
    CHECK(a.scale == b.scale);
}

TEST_CASE("plant library: places differ") {
    // Mangroves and nipa palms on the mudflat, never in the forest or on the ridge.
    CHECK(plantLibCensus("Plant_TreeMangrove", kPlantLibMudflat, 100.0f)["Mangrove"] > 0);
    CHECK(plantLibCensus("Plant_TreeMangrove", kPlantLibForest, 100.0f)["Mangrove"] == 0);
    // Coconuts on the beach, canopy palms inland.
    auto beach = plantLibCensus("Plant_TreePalm", kPlantLibBeach, 100.0f);
    auto inland = plantLibCensus("Plant_TreePalm", kPlantLibGap, 100.0f);
    CHECK(beach["CoconutPalm"] > 0);
    CHECK(inland["CoconutPalm"] == 0);
    CHECK(inland["FeatherPalm"] > 0);
    CHECK(beach["FeatherPalm"] == 0);
    // Beard lichen only up in the cloud forest.
    CHECK(plantLibCensus("TrunkMoss", kPlantLibCloud, 60.0f)["BeardLichen"] > 0);
    CHECK(plantLibCensus("TrunkMoss", kPlantLibForest, 60.0f)["BeardLichen"] == 0);
    // The dry ridge's bushes and the forest floor's are mostly different plants.
    const auto ridge = plantLibCensus("Plant_Bush", kPlantLibRidge, 200.0f);
    const auto forest = plantLibCensus("Plant_Bush", kPlantLibForest, 200.0f);
    CHECK(ridge.size() >= 4);
    CHECK(forest.size() >= 8);
    int shared = 0;
    int all = 0;
    for (const auto& [id, n] : forest) {
        all += n;
        if (ridge.count(id) != 0) shared += n;
    }
    CHECK(shared * 2 < all);
}

TEST_CASE("plant library: plants come in patches") {
    // Neighbours two metres apart share a kind far more often than plants 150 m apart do.
    int near = 0;
    int far = 0;
    int total = 0;
    for (float x = 0.5f; x < 300.0f; x += 3.0f) {
        for (float y = 0.5f; y < 90.0f; y += 9.0f) {
            const auto kind = [&](float px) { return plantLibGame().pick("Plant_Bush", kPlantLibForest, px, y, PlantAge::Grown, 5).species; };
            const int here = kind(x);
            near += here == kind(x + 2.0f) ? 1 : 0;
            far += here == kind(x + 150.0f) ? 1 : 0;
            ++total;
        }
    }
    CHECK(near > far * 5 / 4);
    CHECK(near < total * 3 / 4);  // still mixed, not a hedge
}

TEST_CASE("plant library: a target height sets the scale and picks plants about that tall") {
    const PlantLibrary& lib = plantLibGame();
    for (int i = 0; i < 200; ++i) {
        const PlantPick p = lib.pick("Plant_TreeTeak", kPlantLibForest, static_cast<float>(i) * 3.0f, 9.0f, PlantAge::Grown, 11, 22.0f);
        if (!p.valid()) continue;
        CHECK(std::abs(lib.models()[static_cast<size_t>(p.model)].heightM * p.scale - 22.0f) < 0.01f);
        CHECK(p.scale > 0.4f);
        CHECK(p.scale < 2.6f);
    }
}

TEST_CASE("plant library: nothing grows where nothing can") {
    const PlantSite ice{-20.0f, 50.0f, 0.2f, 0.5f, 0.0f, 0.0f, 0.0f};
    CHECK_FALSE(plantLibGame().pick("Plant_Bush", ice, 3.0f, 4.0f, PlantAge::Grown, 1).valid());
    CHECK_FALSE(PlantLibrary().pick("Plant_Bush", kPlantLibForest, 3.0f, 4.0f, PlantAge::Grown, 1).valid());
}

TEST_CASE("plant library: every tropical plant def finds a look on its own ground, at every age") {
    for (const char* draw : {"Plant_Bush", "Plant_Grass", "Plant_TallGrass", "Plant_Bamboo", "Plant_TreeCecropia", "Plant_TreePalm", "Plant_TreeTeak"}) {
        for (const PlantAge age : {PlantAge::Young, PlantAge::Grown, PlantAge::Old, PlantAge::Dying, PlantAge::Dead}) {
            int found = 0;
            for (const auto& [id, n] : plantLibCensus(draw, kPlantLibGap, 40.0f, 0.0f, 3, age)) found += n;
            CHECK_MESSAGE(found == 400, draw);
        }
    }
}

TEST_CASE("plant library: ages") {
    CHECK(plantAgeOf(0.2f, 0.1f, 1.0f, false) == PlantAge::Young);
    CHECK(plantAgeOf(1.0f, 0.3f, 1.0f, false) == PlantAge::Grown);
    CHECK(plantAgeOf(1.0f, 0.8f, 1.0f, false) == PlantAge::Old);
    CHECK(plantAgeOf(1.0f, 0.3f, 0.2f, false) == PlantAge::Dying);
    CHECK(plantAgeOf(1.0f, 0.3f, 1.0f, true) == PlantAge::Dead);
}

TEST_CASE("plant sites: a creek bank is wetter, a grove shadier, a beach saltier and a hill cooler") {
    MapSettings flat;
    flat.width = 96;
    flat.height = 96;
    flat.flat = true;
    Map map(flat);
    for (int y = 0; y < 96; ++y) {
        for (int x = 0; x < 96; ++x) map.setTerrain(CellPos{x, y, 0}, x < 40 ? Terrain::Water : Terrain::Soil);
    }
    Plants plants(map, plantLibDefs(), 5, "TropicalRainforest");
    const DefId tree = plantLibDefs().idOf("Things", "Plant_TreeTeak");
    CHECK(tree.valid());
    if (!tree.valid()) return;
    for (int y = 0; y < 96; ++y) {
        for (int x = 0; x < 96; ++x) {
            const CellPos c{x, y, 0};
            if (plants.has(c)) plants.remove(c);
            if (x >= 72 && y >= 48 && x % 3 == 0 && y % 3 == 0) plants.place(c, tree, 1.0f);
        }
    }
    const PlantSites coast = PlantSites::from(map, plants, 26.0f, 2200.0f, true);
    const PlantSites inland = PlantSites::from(map, plants, 26.0f, 2200.0f, false);
    const PlantSite bank = coast.at(43.0f, 20.0f, 1.0f);
    const PlantSite far = coast.at(90.0f, 20.0f, 1.0f);
    const PlantSite grove = coast.at(86.0f, 80.0f, 1.0f);
    CHECK(bank.wet > far.wet + 0.15f);
    CHECK(bank.salt > 0.7f);
    CHECK(far.salt < 0.1f);
    CHECK(inland.at(43.0f, 20.0f, 1.0f).salt == 0.0f);
    CHECK(grove.shade > 0.8f);
    CHECK(far.shade < 0.1f);
    CHECK(PlantSites().empty());
    CHECK(PlantSites().at(1.0f, 1.0f, 0.7f).fertility == 0.7f);
}

TEST_CASE("plant library: ground cover knows open ground, shade and a forest's edge") {
    const auto share = [](const std::map<std::string, int>& seen, const std::set<std::string>& kinds) {
        int hit = 0;
        int all = 0;
        for (const auto& [id, n] : seen) {
            all += n;
            if (kinds.count(id) != 0) hit += n;
        }
        return all > 0 ? static_cast<float>(hit) / static_cast<float>(all) : 0.0f;
    };
    const auto open = plantLibCensus("GroundCoverOpen", kPlantLibGap, 80.0f);
    const auto shade = plantLibCensus("GroundCoverShade", kPlantLibForest, 80.0f);
    PlantSite border = kPlantLibGap;
    border.shade = 0.35f;  // half under the trees
    const auto edge = plantLibCensus("GroundCoverEdge", border, 80.0f, 0.0f, 7, PlantAge::Young);
    CHECK(open.size() >= 3);
    CHECK(shade.size() >= 5);
    CHECK(edge.size() >= 5);
    CHECK(share(open, {"MeadowHerbs"}) > 0.2f);
    CHECK(share(shade, {"SeedlingCarpet"}) > 0.15f);
    CHECK(share(shade, {"MeadowHerbs", "MatGrass", "TuftGrass"}) == 0.0f);
    // The edge of a forest has trees in leaf to the ground; its deep inside does not.
    CHECK(share(plantLibCensus("Plant_TreeTeak", kPlantLibGap, 200.0f), {"EdgeTree"}) > 0.2f);
    CHECK(share(plantLibCensus("Plant_TreeTeak", kPlantLibForest, 200.0f), {"EdgeTree"}) == 0.0f);
}

TEST_CASE("plant library: what the forest hangs on its trees finds a model held the same way") {
    MapSettings flat;
    flat.width = 64;
    flat.height = 64;
    flat.seed = 5;
    flat.flat = true;
    const Map map(flat);
    const Plants plants(map, plantLibDefs(), 5, "TropicalRainforest");
    const PlantSites sites = PlantSites::from(map, plants, 26.0f, 2600.0f, false);
    CHECK(std::string(dressDrawName(0)).empty());
    CHECK(std::string(dressDrawName(200)).empty());
    struct Want {
        const char* name;
        PlantAttach attach;
    };
    for (const Want& w : {Want{"LianaVine", PlantAttach::CanopyHang}, Want{"LianaVine", PlantAttach::TrunkSide}, Want{"Epiphyte", PlantAttach::TrunkSide}, Want{"FallenLog", PlantAttach::Ground},
                          Want{"LeafLitterDecal", PlantAttach::Ground}}) {
        ProcPiece piece;
        for (uint8_t d = 1; d < 20; ++d) {
            if (std::string(dressDrawName(d)) == w.name) piece.draw = d;
        }
        CHECK(piece.draw > 0);
        piece.attach = w.attach;
        int found = 0;
        for (int i = 0; i < 200; ++i) {
            piece.x = 4.0f + static_cast<float>(i % 20) * 2.7f;
            piece.y = 4.0f + static_cast<float>(i / 20) * 5.1f;
            piece.z = 1.0f + static_cast<float>(i % 7);
            const PlantPick pick = dressPick(plantLibGame(), sites, piece, 7);
            if (!pick.valid()) continue;
            ++found;
            CHECK(plantLibGame().species()[static_cast<size_t>(pick.species)].attach == w.attach);
            CHECK(dressPick(plantLibGame(), sites, piece, 7).model == pick.model);
        }
        INFO(w.name);
        CHECK(found > 150);
    }
    ProcPiece rock;
    CHECK(!dressPick(plantLibGame(), sites, rock, 7).valid());
}
