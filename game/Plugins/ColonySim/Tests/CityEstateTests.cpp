// Districts made from data/city/districts.json: buildings as stacks of rings, rows between them, avenues and squares.

#include <doctest.h>

#include <algorithm>
#include <array>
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
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/RailDress.h"
#include "ColonySim/Railway.h"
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
        const std::size_t estates = static_cast<std::size_t>(std::count_if(lots.begin(), lots.end(), [&](const Lot& l) {
            return l.kind == LotKind::Estate || (name == "lanterns" && l.kind == LotKind::Far);  // its middle is all towers and yards, houses stand round it
        }));
        if (s.rules.character.rowShare > 0.0) {
            CHECK(estates > 10);  // houses that close the rows between its buildings
        }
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
            CAPTURE(key);
            ESTATE_NEED(!list.empty())  // a kind nothing is left of has no entry
            ESTATE_NEED(it != again.out.pieces.end() && it->second.size() == list.size())
            CHECK(it->second.back().x == list.back().x);
            CHECK(it->second.back().seed == list.back().seed);
        }
    }
}

TEST_CASE("every piece a district uses has its model, plants aside") {
    PieceBook book;
    ESTATE_NEED(readPieceBook(estateText("/city/district_pieces.json"), book))
    const std::string readyMade = estateText("/city/district_files.json");
    std::set<std::string> missing;
    for (const auto& [name, s] : estateScenes()) {
        for (const auto& [key, list] : s.out.pieces) {
            const std::string mesh = estateMesh(key);
            if (mesh.rfind("CC_", 0) == 0 || mesh.rfind("CT_X_Mag", 0) == 0 || mesh.rfind("DX_", 0) == 0 || mesh.rfind("NC_", 0) == 0) {
                if (book.count(mesh) == 0 && !(mesh.rfind("DX_Heap_", 0) == 0 && readyMade.find("borrowed/" + mesh + "_LOD0.glb") != std::string::npos)) {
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
        std::size_t narrow = 0;
        for (const auto& [key, list] : s.out.pieces) {
            const std::string mesh = estateMesh(key);
            const bool tower = mesh.rfind("NC_Glass", 0) == 0 || mesh.rfind("NC_WallBlock", 0) == 0 || (mesh.rfind("NC_Corp", 0) == 0 && mesh.rfind("NC_CorpBase", 0) != 0) || mesh.rfind("NC_Mega", 0) == 0;  // the bays of the tower centre
            if (mesh.find("_Face") == std::string::npos && !tower) {
                continue;
            }
            faces += list.size();
            for (const Instance& i : list) {  // stretched a little to fit, never so far that its windows look wrong
                narrow += i.sx < 0.54f ? 1 : 0;  // a facet of a round tower may be
                CHECK(i.sx < 1.5f);
                const float most = mesh.rfind("FU_", 0) == 0 ? 1.21f : 1.1f;  // factory sheds differ in height: BuildingRule::vary
                CHECK(i.sz > 1.99f - most);
                CHECK(i.sz < most);
            }
        }
        CHECK(narrow * 20 < faces + 20);
        if (name == "greenbelt") {
            continue;  // farms: only whole models
        }
        CHECK(faces > 400);
    }
}

TEST_CASE("an office tower keeps one front from its foot to its top") {
    int towers = 0;
    std::set<std::string> kinds;
    for (const auto& [name, s] : estateScenes()) {
        for (const Block& b : s.out.blocks) {
            const auto plot = std::find_if(s.in.plots.begin(), s.in.plots.end(), [&](const Plot& p) { return p.id == b.id; });
            const auto named = plot == s.in.plots.end() ? s.rules.character.plots.end() : s.rules.character.plots.find(plot->type);
            const auto rule = named == s.rules.character.plots.end() ? s.rules.buildings.end() : s.rules.buildings.find(named->second);
            if (rule == s.rules.buildings.end() || !rule->second.oneFront) {
                continue;
            }
            ++towers;
            kinds.insert(rule->first);
            const std::vector<BuildingRing>& rings = rule->second.rings;
            ESTATE_NEED(b.story.mains.size() == rings.size())
            for (std::size_t i = 0; i < rings.size(); ++i) {
                for (std::size_t k = i + 1; k < rings.size(); ++k) {
                    if (std::equal(rings[i].faces.begin(), rings[i].faces.end(), rings[k].faces.begin(), rings[k].faces.end(), [](const Choice& p, const Choice& q) { return p.name == q.name; })) {
                        CHECK(b.story.mains[i] == b.story.mains[k]);
                        CHECK(b.story.accents[i] == b.story.accents[k]);
                    }
                }
            }
        }
    }
    CHECK(towers > 12);
    CHECK(kinds.size() > 6);  // offices of many outlines, not one again and again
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
        CHECK(city.blockedCells > cells / (name == "highgarden" ? 50 : 8));  // villas in wide gardens
        CHECK(city.blockedCells < (name == "drowned_coast" ? cells * 97 / 100 : cells * 4 / 5));  // boardwalks over the sea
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

namespace {

struct EstateStamp {
    colony::Map map;
    colony::CityGround city;
    std::string error;
    bool good = false;
    EstateStamp(const std::string& name, const colony::WorldSite& site) : map(settings()) { good = colony::stampCity(estateDefs(), map, city, error, name, &site); }
    static colony::MapSettings settings() {
        colony::MapSettings s;
        s.width = s.height = colony::CityRules::read(estateDefs()).mapSize;
        s.flat = true;
        return s;
    }
};

}  // namespace

TEST_CASE("the city list holds nine more districts, each with a scene and a tile of its own") {
    const colony::CityRules rules = colony::CityRules::read(estateDefs());
    CHECK(rules.districts.size() == 9);
    std::set<std::pair<int, int>> tiles{{0, 0}};
    for (const colony::CityRules::District& d : rules.districts) {
        CAPTURE(d.scene);
        CHECK(tiles.insert({d.east, d.south}).second);
        CHECK(std::any_of(estateScenes().begin(), estateScenes().end(), [&](const auto& s) { return s.first == d.scene && s.second.good; }));
    }
}

TEST_CASE("a world highway and railway go through a district: a road in from the edge, a viaduct clear of the houses and the raised roads") {
    colony::WorldSite site;
    const auto road = [&](int dir, float cross) {
        site.roadEdges[static_cast<size_t>(dir)] = colony::RoadKind::Asphalt;
        site.roadCross[static_cast<size_t>(dir)] = cross;
    };
    const auto rail = [&](int from, float a, int to, float b) {
        site.railEdges[static_cast<size_t>(from)] = site.railEdges[static_cast<size_t>(to)] = true;
        site.railCross[static_cast<size_t>(from)] = a;
        site.railCross[static_cast<size_t>(to)] = b;
        site.railWays.push_back({static_cast<int8_t>(from), static_cast<int8_t>(to)});
    };
    road(0, 0.35f);
    road(2, 0.47f);
    rail(0, 0.6f, 6, 0.5f);
    rail(0, 0.6f, 2, 0.8f);
    for (const std::string& name : std::vector<std::string>{"crown_centre", "highgarden", "drowned_coast"}) {
        CAPTURE(name);
        const EstateStamp s(name, site);
        ESTATE_NEED(s.good)
        const colony::RailLayout& line = s.city.rail;
        const float size = static_cast<float>(s.map.width());
        CHECK(line.viaduct);
        CHECK_FALSE(line.station);
        ESTATE_NEED(line.routes.size() == 2)
        for (const colony::RailRoute& r : line.routes) {
            CHECK(r.x.front() == doctest::Approx(0.6f * size).epsilon(0.02));
            CHECK(r.y.front() == doctest::Approx(0.0f).epsilon(0.02));
            CHECK(r.x.back() == doctest::Approx(r.to == 6 ? 0.0f : size).epsilon(0.02));
            CHECK(r.y.back() == doctest::Approx((r.to == 6 ? 0.5f : 0.8f) * size).epsilon(0.02));
            const float floor = s.map.groundHeight(0, 0);
            float steepest = 0.0f;
            float turn = 0.0f;
            float gap = 0.0f;
            for (std::size_t i = 1; i < r.x.size(); ++i) {
                CAPTURE(i);
                const float dx = r.x[i] - r.x[i - 1];
                const float dy = r.y[i] - r.y[i - 1];
                gap = std::max(gap, std::fabs(std::hypot(dx, dy) - colony::kRailStepM));
                steepest = std::max(steepest, std::fabs(r.z[i] - r.z[i - 1]) / colony::kRailStepM);
                CHECK(r.z[i] - floor > 8.0f);
                if (i > 1) {
                    const float px = r.x[i - 1] - r.x[i - 2];
                    const float py = r.y[i - 1] - r.y[i - 2];
                    turn = std::max(turn, std::fabs(std::atan2(px * dy - py * dx, px * dx + py * dy)));
                }
            }
            CHECK(gap < 0.1f);         // even steps, also past the switch
            CHECK(steepest < 0.06f);
            CHECK(turn < 2.0f / 45.0f);  // no bend tighter than 45 m
        }
        // Over every raised road it crosses, with room for a lorry.
        Input in;
        Rules rules;
        std::uint64_t seed = 0;
        ESTATE_NEED(readScene(estateText("/city/scenes/" + name + ".json"), in, rules, seed) && readDistricts(estateText("/city/districts.json"), rules))
        for (const DeckSpan& d : in.decks) {
            for (const Links::Line& l : s.city.links.lines) {
                for (std::size_t i = 0; i < l.points.size(); ++i) {
                    if (std::hypot(l.points[i].x - d.x, l.points[i].y - d.y) < 5.0) {
                        CHECK(l.z[i] > d.z + 6.0);
                    }
                }
            }
        }
        // Nothing but a pier on the ground under it, and one can still walk the district.
        CHECK(s.city.places.size() > 60);
        ESTATE_NEED(!s.city.links.roads.empty())
        for (const Street& r : s.city.links.roads) {
            CHECK(r.points.size() > 1);
            CHECK(r.width == doctest::Approx(9.0));
        }
        addLinks(in, rules, s.city.links);
        const Output out = build(in, rules, seed);
        for (const DeckSpan& b : s.city.links.beams) {
            for (const Lot& l : out.lots) {
                CHECK(std::hypot(l.x - b.x, l.y - b.y) > 1.0);
            }
        }
        for (const auto& [mesh, list] : out.pieces) {
            if (mesh.find("Palm_grown") == std::string::npos && mesh.find("Tree_grown") == std::string::npos) {
                continue;
            }
            for (const Instance& t : list) {
                for (const DeckSpan& b : s.city.links.beams) {
                    CHECK(std::hypot(static_cast<double>(t.x) - b.x, static_cast<double>(t.y) - b.y) > 5.0);
                }
            }
        }
        // The same tile again gives the same city.
        const EstateStamp again(name, site);
        ESTATE_NEED(again.good)
        CHECK(again.city.shapes == s.city.shapes);
        CHECK(again.city.rail.routes.back().x == line.routes.back().x);
        CHECK(again.city.blockedCells == s.city.blockedCells);
    }
}

TEST_CASE("the rail pieces of a viaduct stand on the piers the city left room for") {
    colony::WorldSite site;
    site.railCross[2] = 0.4f;
    site.railCross[0] = 0.15f;
    site.railWays.push_back({2, 0});
    EstateStamp s("drowned_coast", site);
    ESTATE_NEED(s.good && s.city.rail.viaduct)
    const colony::Floors floors(s.map, estateDefs());
    const Output laid = colony::railTrack(s.map, estateDefs(), floors, s.city.rail, 7, 60.0f);
    CHECK(laid.pieces.count("VN_RW_TrackA") == 0);  // no ballast in the air
    ESTATE_NEED(laid.pieces.count("VN_RW_Bridge") == 1 && laid.pieces.count("VN_RW_Pier") == 1)
    int on = 0;
    for (const Instance& p : laid.pieces.at("VN_RW_Pier")) {
        float least = 1.0e9f;
        for (const std::array<float, 2>& q : s.city.rail.piers) {
            least = std::min(least, std::hypot(p.x - q[0], p.y - q[1]));
        }
        const float size = static_cast<float>(s.map.width());
        if (p.x > 2.0f && p.y > 2.0f && p.x < size - 2.0f && p.y < size - 2.0f) {
            CHECK(least < 0.6f);
            ++on;
        }
    }
    CHECK(on > 20);
}

TEST_CASE("the districts by the sea have water") {
    for (const auto& [name, s] : estateScenes()) {
        CAPTURE(name);
        const bool wet = std::any_of(s.out.ribbons.begin(), s.out.ribbons.end(), [](const Ribbon& r) { return r.material == "WATER"; });
        if (name == "drowned_coast" || name == "docks") {
            CHECK(wet);
        }
    }
}

TEST_CASE("nothing a district builds stands in the way of a railway's trains, wherever it comes in and goes out") {
    PieceBook book;
    ESTATE_NEED(readPieceBook(estateText("/city/district_pieces.json"), book))
    const colony::CityRules city = colony::CityRules::read(estateDefs());
    // From, to, and where on those sides. Before the rule the first went through the market hall, the second through a tower.
    const std::vector<LinkAsk::Line> ways{{0, 4, 0.3, 0.3}, {2, 6, 0.7, 0.6}, {4, 6, 0.5, 0.5}, {2, 6, 0.41, 0.47}, {0, 2, 0.6, 0.8}};
    for (const colony::CityRules::District& d : city.districts) {
        CAPTURE(d.scene);
        for (std::size_t n = 0; n < ways.size(); ++n) {
            CAPTURE(n);
            Input in;
            Rules rules;
            std::uint64_t seed = 0;
            ESTATE_NEED(readScene(estateText("/city/scenes/" + d.scene + ".json"), in, rules, seed) && readDistricts(estateText("/city/districts.json"), rules))
            LinkAsk ask;
            ask.size = city.mapSize;
            ask.rails.push_back(ways[n]);
            const Links links = planLinks(in, rules, ask, book);
            ESTATE_NEED(links.lines.size() == 1)
            addLinks(in, rules, links);
            const Output out = build(in, rules, seed);
            std::set<std::string> hit;
            for (const auto& [mesh, list] : out.pieces) {
                const auto found = book.find(mesh.substr(0, mesh.find('@')));
                if (found == book.end()) {
                    continue;
                }
                const float(&box)[6] = found->second.box;
                for (const Instance& i : list) {
                    const double low = static_cast<double>(i.z + box[2] * i.sz);
                    const double high = static_cast<double>(i.z + box[5] * i.sz);
                    const double c = std::cos(static_cast<double>(i.yaw) / 57.29577951308232);
                    const double s = std::sin(static_cast<double>(i.yaw) / 57.29577951308232);
                    const Links::Line& line = links.lines.front();
                    for (std::size_t k = 0; k < line.points.size(); ++k) {
                        const double dx = line.points[k].x - static_cast<double>(i.x);
                        const double dy = line.points[k].y - static_cast<double>(i.y);
                        const double x = dx * c + dy * s;
                        const double y = dy * c - dx * s;
                        const double room = 2.2;  // half a carriage and a hand's breadth
                        if (high > line.z[k] - 1.0 && low < line.z[k] + 5.0 && x > static_cast<double>(box[0] * i.sx) - room && x < static_cast<double>(box[3] * i.sx) + room &&
                            y > static_cast<double>(box[1] * i.sy) - room && y < static_cast<double>(box[4] * i.sy) + room) {
                            hit.insert(mesh);
                        }
                    }
                }
            }
            for (const std::string& mesh : hit) {
                CAPTURE(mesh);
                CHECK(hit.empty());
            }
        }
    }
}
