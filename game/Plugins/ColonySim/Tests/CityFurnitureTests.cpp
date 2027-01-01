// Street furniture by rule: better pieces for old ones, lights and signs at crossings, boulevards, roadworks, the kerbs.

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

using namespace colony::district;

#define FURNITURE_NEED(...)              \
    {                                    \
        const bool holds = __VA_ARGS__;  \
        CHECK(holds);                    \
        if (!holds) {                    \
            return;                      \
        }                                \
    }

namespace {

std::string furnitureText(const std::string& path) {
    std::ifstream file(std::string(COLONY_DATA_DIR) + "/city/" + path);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

struct FurnitureScene {
    std::string name;
    Input in;
    Output out;
    bool good = false;
};

const PieceBook& furnitureBook() {
    static const PieceBook* const book = [] {
        auto* b = new PieceBook();
        readPieceBook(furnitureText("district_pieces.json"), *b);
        return b;
    }();
    return *book;
}

// As the sim builds them: whole tiles, with a boulevard on two sides.
const std::vector<FurnitureScene>& furnitureScenes() {
    static const std::vector<FurnitureScene>* const all = [] {
        auto* made = new std::vector<FurnitureScene>();
        for (const char* name : {"crown_centre", "stacks", "furnace", "highgarden", "harbourside", "greenbelt"}) {
            FurnitureScene s;
            s.name = name;
            Rules rules;
            std::uint64_t seed = 0;
            s.good = readScene(furnitureText("scenes/" + s.name + ".json"), s.in, rules, seed) && readDistricts(furnitureText("districts.json"), rules);
            if (s.good) {
                LinkAsk ask;
                ask.size = 1000.0;
                ask.next.push_back({0, 1000.0, 0.0});
                ask.next.push_back({1, -1000.0, 0.0});
                ask.lean = s.name == "harbourside";
                addLinks(s.in, rules, planLinks(s.in, rules, ask, furnitureBook()));
                s.out = build(s.in, rules, seed);
            }
            made->push_back(std::move(s));
        }
        return made;
    }();
    return *all;
}

double furnitureOff(const Street& s, double x, double y) {
    double best = 1.0e9;
    for (std::size_t i = 1; i < s.points.size(); ++i) {
        const double dx = s.points[i].x - s.points[i - 1].x;
        const double dy = s.points[i].y - s.points[i - 1].y;
        const double len = std::max(1.0e-6, dx * dx + dy * dy);
        const double t = std::clamp(((x - s.points[i - 1].x) * dx + (y - s.points[i - 1].y) * dy) / len, 0.0, 1.0);
        best = std::min(best, std::hypot(x - s.points[i - 1].x - dx * t, y - s.points[i - 1].y - dy * t));
    }
    return best;
}

int furnitureCount(const Output& out, const std::string& starts) {
    int n = 0;
    for (const auto& [name, list] : out.pieces) {
        n += name.rfind(starts, 0) == 0 ? static_cast<int>(list.size()) : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("the old lamps, poles, walls and rubbish give way to the better pieces, and none is left beside them") {
    for (const FurnitureScene& s : furnitureScenes()) {
        CAPTURE(s.name);
        FURNITURE_NEED(s.good);
        for (const char* old : {"DX_StreetLamp", "ST_Lamp", "DX_UtilityPole", "DX_Barrier", "CC_Bollard", "CC_Shelter", "SR_AC_A", "trashbag", "UR_Bags", "power_box_01", "SR_Scooter"}) {
            CAPTURE(old);
            CHECK(s.out.pieces.count(old) == 0);
        }
        CHECK(furnitureCount(s.out, "RD_") > 100);
        for (const auto& [name, list] : s.out.pieces) {
            if (name.rfind("RD_", 0) == 0) {
                CAPTURE(name);
                CHECK(furnitureBook().count(name) == 1);
            }
        }
    }
}

TEST_CASE("lights and signs stand on the pavement, never on the road, and every crossing shows one side green and the other red") {
    int lights = 0;
    for (const FurnitureScene& s : furnitureScenes()) {
        CAPTURE(s.name);
        FURNITURE_NEED(s.good);
        int onRoad = 0;
        std::vector<std::pair<Instance, bool>> signals;
        for (const auto& [name, list] : s.out.pieces) {
            const bool signal = name.rfind("RD_Signal", 0) == 0;
            const bool sign = name == "RD_Sign_Stop" || name == "RD_Sign_GiveWay" || name == "RD_Sign_StreetName" || name == "RD_Sign_Crossing" || name == "RD_Sign_Speed";
            const bool kerb = name == "RD_Hydrant" || name == "RD_Bin_Street" || name == "RD_Mailbox" || name == "RD_Dumpster" || name == "RD_BusShelter" || name == "RD_ParkingMeter";
            for (const Instance& i : list) {
                if (!signal && !sign && !kerb) {
                    break;
                }
                for (const Street& r : s.in.streets) {
                    onRoad += r.kind != "Expressway" && r.kind != "Edge" && furnitureOff(r, i.x, i.y) < r.width * 0.5 ? 1 : 0;
                }
                if (signal) {
                    // The way its lamps look: a mast's to its side, a post's to its front.
                    Instance looks = i;
                    looks.yaw += name.rfind("RD_SignalMast", 0) == 0 ? 0.0f : -90.0f;
                    signals.emplace_back(looks, name.back() == 'G');
                }
            }
        }
        CHECK(onRoad == 0);
        lights += static_cast<int>(signals.size());
        int clash = 0;
        for (std::size_t a = 0; a < signals.size(); ++a) {
            for (std::size_t b = a + 1; b < signals.size(); ++b) {
                if (std::hypot(signals[a].first.x - signals[b].first.x, signals[a].first.y - signals[b].first.y) < 14.0f) {
                    const bool along = std::fabs(std::sin((signals[a].first.yaw - signals[b].first.yaw) / 57.29578f)) < 0.5f;
                    clash += along != (signals[a].second == signals[b].second) ? 1 : 0;
                }
            }
        }
        CHECK(clash == 0);
    }
    CHECK(lights > 200);
}

TEST_CASE("a lane that is dug up has no car in it, and its barriers close both ends") {
    int works = 0;
    for (const FurnitureScene& s : furnitureScenes()) {
        CAPTURE(s.name);
        FURNITURE_NEED(s.good);
        const auto walls = s.out.pieces.find("RD_Barrier_Water");
        if (walls == s.out.pieces.end()) {
            continue;
        }
        CHECK(furnitureCount(s.out, "RD_Barrier_Works") * 5 == static_cast<int>(walls->second.size()) * 4);
        ++works;
        for (const auto& [name, list] : s.out.pieces) {
            if (name.rfind("AV_Car", 0) != 0 && name.rfind("AV_Van", 0) != 0 && name.rfind("NC_Car_", 0) != 0) {
                continue;
            }
            for (const Instance& c : list) {
                for (const Instance& w : walls->second) {
                    CHECK(std::hypot(c.x - w.x, c.y - w.y) > 1.2f);
                }
            }
        }
    }
    CHECK(works > 1);
}

TEST_CASE("the boulevards have double lamps down the middle on one beat, whichever map they are asked from") {
    for (const FurnitureScene& s : furnitureScenes()) {
        CAPTURE(s.name);
        FURNITURE_NEED(s.good);
        const auto lamps = s.out.pieces.find("RD_StreetLight_Double");
        if (s.name == "greenbelt") {  // its lines are causeways through the fields: lamps along the walls
            CHECK(lamps == s.out.pieces.end());
            continue;
        }
        FURNITURE_NEED(lamps != s.out.pieces.end());
        const Street* line = nullptr;
        for (const Street& r : s.in.streets) {
            line = r.id == std::string(kLinkRoadId) + "east" ? &r : line;
        }
        FURNITURE_NEED(line != nullptr);
        const double middle = (line->points.front().y + line->points.back().y) * 0.5;
        int east = 0;
        for (const Instance& i : lamps->second) {
            const double off = i.x - line->points.front().x;
            if (std::fabs(off) < 1.0) {
                ++east;
                CHECK(off < 0.0);  // on this map, so the next one leaves it alone
                CHECK(std::fabs(std::remainder(i.y - middle, 30.0)) < 0.02);
            } else {
                CHECK(off < -1000.0);  // the west line's own stand on the next map
            }
        }
        CHECK(east > 8);
    }
}

TEST_CASE("nothing along a kerb stands in something else") {
    for (const FurnitureScene& s : furnitureScenes()) {
        CAPTURE(s.name);
        FURNITURE_NEED(s.good);
        struct Spot {
            double x, y, r;
        };
        std::vector<Spot> spots;
        for (const auto& [name, list] : s.out.pieces) {
            if (name.rfind("RD_", 0) != 0 || name == "RD_Litter_Scatter" || name == "RD_AC_Unit_Wall" || name == "RD_Tree_Guard" || name == "RD_Payphone_Wall" || name == "RD_Trash_Bags" ||
                name.rfind("RD_Barrier", 0) == 0 || name == "RD_Sign_Overhead" || name == "RD_Cabinet_Utility") {
                continue;  // on a wall, on the ground, or in the place an old piece had
            }
            const float(&box)[6] = furnitureBook().at(name).box;
            const double r = std::min({-static_cast<double>(box[0]), static_cast<double>(box[3]), static_cast<double>(box[4]), 0.5});
            for (const Instance& i : list) {
                spots.push_back({i.x, i.y, std::max(0.05, r)});
            }
        }
        std::sort(spots.begin(), spots.end(), [](const Spot& a, const Spot& b) { return a.x < b.x; });
        int inside = 0;
        for (std::size_t a = 0; a < spots.size(); ++a) {
            for (std::size_t b = a + 1; b < spots.size() && spots[b].x - spots[a].x < 1.1; ++b) {
                inside += std::hypot(spots[a].x - spots[b].x, spots[a].y - spots[b].y) < spots[a].r + spots[b].r - 0.02 ? 1 : 0;
            }
        }
        CHECK(inside == 0);
    }
}

TEST_CASE("no vehicle stands in another") {
    for (const FurnitureScene& s : furnitureScenes()) {
        CAPTURE(s.name);
        FURNITURE_NEED(s.good);
        std::vector<Instance> cars;
        for (const auto& [name, list] : s.out.pieces) {
            for (const Instance& i : list) {
                if ((name.rfind("AV_Car", 0) == 0 || name.rfind("AV_Van", 0) == 0 || name.rfind("NC_Car_", 0) == 0 || name.rfind("FU_Lorry", 0) == 0) && i.z < 1.0f) {
                    cars.push_back(i);
                }
            }
        }
        std::sort(cars.begin(), cars.end(), [](const Instance& a, const Instance& b) { return a.x < b.x; });
        int inside = 0;
        for (std::size_t a = 0; a < cars.size(); ++a) {
            for (std::size_t b = a + 1; b < cars.size() && cars[b].x - cars[a].x < 1.7f; ++b) {
                inside += std::hypot(cars[a].x - cars[b].x, cars[a].y - cars[b].y) < 1.7f ? 1 : 0;
            }
        }
        CHECK(inside == 0);
    }
}

TEST_CASE("under traffic lights the road is painted, each bar whole on its road, and nothing stands on it") {
    int painted = 0;
    std::set<int> colours;
    for (const FurnitureScene& s : furnitureScenes()) {
        CAPTURE(s.name);
        FURNITURE_NEED(s.good);
        const auto bars = s.out.pieces.find("AV_Crossing");
        const std::vector<Instance> none;
        const std::vector<Instance>& paint = bars != s.out.pieces.end() ? bars->second : none;
        int bare = 0;
        for (const auto& [name, list] : s.out.pieces) {
            if (name.rfind("RD_Signal", 0) != 0) {
                continue;
            }
            for (const Instance& i : list) {
                const bool near = std::any_of(paint.begin(), paint.end(), [&](const Instance& p) { return std::hypot(p.x - i.x, p.y - i.y) < 14.0f; });
                bare += near ? 0 : 1;
                painted += near ? 1 : 0;
            }
        }
        CHECK(bare <= 2);  // where a road is too crooked for a crossing from kerb to kerb
        int off = 0;
        int twice = 0;
        int driven = 0;
        std::set<std::pair<int, int>> seen;
        for (const Instance& p : paint) {
            off += std::any_of(s.in.streets.begin(), s.in.streets.end(), [&](const Street& r) { return furnitureOff(r, p.x, p.y) < r.width * 0.5; }) ? 0 : 1;
            twice += seen.insert({static_cast<int>(std::lround(p.x * 4.0f)), static_cast<int>(std::lround(p.y * 4.0f))}).second ? 0 : 1;
        }
        for (const char* car : {"AV_CarA", "AV_CarB", "AV_Van", "FU_Lorry", "NC_Car_Cab", "NC_Car_Lorry"}) {
            const auto cars = s.out.pieces.find(car);
            for (const Instance& c : cars != s.out.pieces.end() ? cars->second : none) {
                colours.insert(static_cast<int>(c.style));
                driven += std::any_of(paint.begin(), paint.end(), [&](const Instance& p) { return std::hypot(p.x - c.x, p.y - c.y) < 1.0f; }) ? 1 : 0;
            }
        }
        CHECK(off == 0);
        CHECK(twice == 0);
        CHECK(driven == 0);
        if (s.in.streets.empty() || s.name == "greenbelt") {
            CHECK(paint.empty());  // a way through the fields has none
        }
    }
    CHECK(painted > 100);
    CHECK(colours.size() == 10);  // no two streets full of the same car
}

// docs/design/city-districts.md "Stalls of the other races".
TEST_CASE("a race's stall has its own lamp and a keeper of that race behind it, and nothing that stood there before gives way to it") {
    const std::string text = furnitureText("districts.json");
    std::set<std::string> races;
    for (const char* name : {"docks", "drowned_coast", "lanterns"}) {
        CAPTURE(name);
        Input in;
        Rules rules;
        std::uint64_t seed = 0;
        FURNITURE_NEED(readScene(furnitureText("scenes/" + std::string(name) + ".json"), in, rules, seed) && readDistricts(text, rules));
        addLinks(in, rules, planLinks(in, rules, LinkAsk{}, furnitureBook()));
        const Output with = build(in, rules, seed);
        const auto stall = [](const Dressing& t) { return !t.what.empty() && t.what.front().name.rfind("RS_", 0) == 0; };
        std::erase_if(rules.furniture, stall);
        std::erase_if(rules.character.things, stall);
        const Output without = build(in, rules, seed);
        for (const auto& [mesh, list] : without.pieces) {
            if (mesh != "DX_Steam") {
                CAPTURE(mesh);
                CHECK((with.pieces.count(mesh) == 1 && with.pieces.at(mesh).size() == list.size()));
            }
        }
        int stalls = 0;
        std::size_t keepers = 0;
        for (const Person& p : with.people) {
            keepers += p.race.empty() ? 0 : 1;
        }
        for (const auto& [mesh, list] : with.pieces) {
            if (mesh.rfind("RS_", 0) != 0 || mesh.rfind("RS_Goods_", 0) == 0) {
                continue;
            }
            CAPTURE(mesh);
            FURNITURE_NEED(rules.keepers.count(mesh) == 1);
            const StallKeeper& own = rules.keepers.at(mesh);
            races.insert(own.race);
            for (const Instance& i : list) {
                ++stalls;
                const double c = std::cos(static_cast<double>(i.yaw) / 57.29577951308232);
                const double s = std::sin(static_cast<double>(i.yaw) / 57.29577951308232);
                const double x = static_cast<double>(i.x) + own.at.x * c - own.at.y * s;
                const double y = static_cast<double>(i.y) + own.at.x * s + own.at.y * c;
                CHECK(std::count_if(with.people.begin(), with.people.end(), [&](const Person& p) {
                          return p.race == own.race && p.action == "keeper" && std::hypot(static_cast<double>(p.x) - x, static_cast<double>(p.y) - y) < 0.05;
                      }) == 1);
                CHECK(std::any_of(with.lights.begin(), with.lights.end(), [&](const Light& l) {
                    return std::hypot(static_cast<double>(l.x - i.x), static_cast<double>(l.y - i.y)) < 1.7 && l.z > i.z + 1.5f && l.z < i.z + 2.3f;
                }));
            }
        }
        CHECK(stalls >= 4);
        CHECK(keepers == static_cast<std::size_t>(stalls));
    }
    CHECK(races.count("Orcoid") == 1);
    CHECK(races.count("LizardKin") == 1);
    CHECK(races.count("Drow") == 1);
    CHECK(races.count("CatStrain") == 1);
}

TEST_CASE("some counters of the night market have other races' goods, sold by one of them") {
    const FurnitureScene* market = nullptr;
    for (const FurnitureScene& s : furnitureScenes()) {
        market = s.name == "harbourside" ? &s : market;
    }
    FURNITURE_NEED(market != nullptr && market->good);
    std::set<std::string> races;
    int sellers = 0;
    for (const Person& p : market->out.people) {
        if (!p.race.empty()) {
            ++sellers;
            races.insert(p.race);
            bool goods = false;
            for (const auto& [mesh, list] : market->out.pieces) {
                goods = goods || (mesh.rfind("RS_Goods_", 0) == 0 && std::any_of(list.begin(), list.end(), [&](const Instance& i) { return std::hypot(i.x - p.x, i.y - p.y) < 2.2f; }));
            }
            CHECK(goods);
        }
    }
    MESSAGE(sellers << " sellers of " << races.size() << " other races at the night market");
    CHECK(sellers >= 6);
    CHECK(races.size() >= 2);
    CHECK(furnitureCount(market->out, "DX_ProduceBox") > 10 * sellers);  // and most sell what they always did
}
