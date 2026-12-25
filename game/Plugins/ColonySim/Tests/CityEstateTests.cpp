// Districts made from data/city/districts.json: buildings as stacks of rings, rows between them, avenues and squares.

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "ColonySim/CityDistrict.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Regions.h"
#include "ColonySim/World.h"

using namespace colony::district;

#define ESTATE_NEED(...)                 \
    {                                    \
        const bool holds = __VA_ARGS__;  \
        CHECK(holds);                    \
        if (!holds) {                    \
            return;                      \
        }                                \
    }

namespace {

std::string estateText(const std::string& path) {
    std::ifstream file(std::string(COLONY_DATA_DIR) + path);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

struct EstateScene {
    Input in;
    Rules rules;
    std::uint64_t seed = 0;
    Output out;
    bool good = false;
};

const colony::DefDatabase& estateDefs() {
    static colony::DefDatabase* const defs = [] {
        auto* d = new colony::DefDatabase();
        std::vector<std::string> errors;
        colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, *d, errors);
        return d;
    }();
    return *defs;
}

EstateScene estateRead(const std::string& name) {
    EstateScene s;
    const std::string text = estateText("/city/scenes/" + name + ".json");
    s.good = readScene(text, s.in, s.rules, s.seed) && readDistricts(estateText("/city/districts.json"), s.rules);
    if (s.good) {
        s.out = build(s.in, s.rules, s.seed);
        placeHighway(text, s.seed, s.out);
    }
    return s;
}

// Every district of the city that is made from the list, built once.
const std::vector<std::pair<std::string, EstateScene>>& estateScenes() {
    static const std::vector<std::pair<std::string, EstateScene>> all = [] {
        std::vector<std::pair<std::string, EstateScene>> made;
        for (const colony::CityRules::District& d : colony::CityRules::read(estateDefs()).districts) {
            made.emplace_back(d.scene, estateRead(d.scene));
        }
        return made;
    }();
    return all;
}

std::string estateMesh(const std::string& key) { return key.substr(0, key.find('@')); }

}  // namespace

TEST_CASE("the list of districts is read, and nonsense is refused") {
    Rules none;
    CHECK(readDistricts("{}", none));  // a scene that asks for no character keeps the packed houses
    Rules asks;
    asks.character.id = "somewhere";
    CHECK_FALSE(readDistricts("{", asks));
    CHECK_FALSE(readDistricts(R"({"characters":{},"buildings":{}})", asks));
    CHECK_FALSE(readDistricts(R"({"characters":{"somewhere":{"plots":{"Office":"nothing_like_it"}}},"buildings":{}})", asks));
}

TEST_CASE("every district of the list builds, the same each time, and no two buildings share ground") {
    ESTATE_NEED(!estateScenes().empty())
    for (const auto& [name, s] : estateScenes()) {
        CAPTURE(name);
        ESTATE_NEED(s.good)
        CHECK(s.rules.character.id == name);
        const std::vector<Lot>& lots = s.out.lots;
        const std::size_t estates = static_cast<std::size_t>(std::count_if(lots.begin(), lots.end(), [](const Lot& l) { return l.kind == LotKind::Estate; }));
        CHECK(estates > 10);
        int shared = 0;
        for (std::size_t i = 0; i < lots.size(); ++i) {
            for (std::size_t k = i + 1; k < lots.size(); ++k) {
                if (std::hypot(lots[i].x - lots[k].x, lots[i].y - lots[k].y) < 120.0 && lotsOverlap(lots[i], lots[k], 0.081)) {
                    ++shared;
                    if (shared < 5) {
                        MESSAGE(lots[i].id << " and " << lots[k].id);
                    }
                }
            }
        }
        CHECK(shared == 0);
        const EstateScene again = estateRead(name);
        ESTATE_NEED(again.out.pieces.size() == s.out.pieces.size())
        for (const auto& [key, list] : s.out.pieces) {
            const auto it = again.out.pieces.find(key);
            ESTATE_NEED(it != again.out.pieces.end() && it->second.size() == list.size())
            CHECK(it->second.back().x == list.back().x);
            CHECK(it->second.back().seed == list.back().seed);
        }
    }
}

TEST_CASE("every piece a district uses has its model, plants aside") {
    PieceBook book;
    ESTATE_NEED(readPieceBook(estateText("/city/district_pieces.json"), book))
    std::set<std::string> missing;
    for (const auto& [name, s] : estateScenes()) {
        for (const auto& [key, list] : s.out.pieces) {
            const std::string mesh = estateMesh(key);
            if (mesh.rfind("CC_", 0) == 0 || mesh.rfind("CT_X_Mag", 0) == 0 || mesh.rfind("DX_", 0) == 0) {
                if (book.count(mesh) == 0) {
                    missing.insert(mesh);
                }
            }
        }
    }
    for (const std::string& m : missing) {
        FAIL_CHECK(m << " has no line in data/city/district_pieces.json");
    }
}

TEST_CASE("a tall building has no gaps: its bays fill every side of every course") {
    for (const auto& [name, s] : estateScenes()) {
        CAPTURE(name);
        std::size_t faces = 0;
        for (const auto& [key, list] : s.out.pieces) {
            const std::string mesh = estateMesh(key);
            if (mesh.find("_Face") == std::string::npos) {
                continue;
            }
            faces += list.size();
            for (const Instance& i : list) {  // stretched a little to fit, never so far that its windows look wrong
                CHECK(i.sx > 0.6f);
                CHECK(i.sx < 1.5f);
                CHECK(i.sz > 0.9f);
                CHECK(i.sz < 1.1f);
            }
        }
        CHECK(faces > 1000);
    }
}

TEST_CASE("every district is ground to walk on, with people in it, and its places can be reached") {
    for (const auto& [name, s] : estateScenes()) {
        CAPTURE(name);
        colony::MapSettings settings;
        settings.width = settings.height = colony::CityRules::read(estateDefs()).mapSize;
        settings.flat = true;
        colony::Map map(settings);
        colony::CityGround city;
        std::string error;
        ESTATE_NEED(colony::stampCity(estateDefs(), map, city, error, name))
        CHECK(city.scene == name);
        CHECK(city.places.size() > 60);
        const int cells = settings.width * settings.height;
        MESSAGE(name << ": " << city.shapes << " shapes, " << 100 * city.blockedCells / cells << " % blocked, " << city.places.size() << " places, " << city.doors.size() << " doors");
        CHECK(city.blockedCells > cells / 8);
        CHECK(city.blockedCells < cells * 4 / 5);
        colony::Regions& regions = map.regions();
        for (const colony::CrowdPlace& p : city.places) {
            CHECK(regions.canReach(city.arrival, p.cell));
        }
    }
}

TEST_CASE("the city's other tiles lie where the list says, and only on free land") {
    int found = 0;
    for (const std::uint64_t seed : {1u, 42u, 77u}) {
        const colony::World world = colony::World::generate(estateDefs(), seed);
        const int home = colony::cityTile(world, estateDefs());
        ESTATE_NEED(home >= 0)
        const colony::CityRules rules = colony::CityRules::read(estateDefs());
        CHECK(colony::cityDistrictAt(world, estateDefs(), home).scene == rules.scene);
        CHECK(colony::cityDistrictAt(world, estateDefs(), home).name == rules.name);
        CHECK_FALSE(colony::cityDistrictAt(world, estateDefs(), -1).any());
        CHECK_FALSE(colony::cityDistrictAt(world, estateDefs(), world.tileCount()).any());
        for (int tile = 0; tile < world.tileCount(); ++tile) {
            if (tile == home) {
                continue;
            }
            const colony::CityDistrictSpot spot = colony::cityDistrictAt(world, estateDefs(), tile);
            if (spot.any()) {
                ++found;
                CHECK_FALSE(world.tile(tile).water);
                CHECK(world.tile(tile).settlement == colony::kNoSettlement);
                CHECK(std::abs(world.tileY(tile) - world.tileY(home)) <= 2);
            }
        }
    }
    MESSAGE(found << " district tiles in three worlds");
    CHECK(found > 0);
}
