// The city's big single places, stadium and garrison (CityVenues.h, docs/design/city-venues.md).
#include "ColonySim/CityDistrict.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/CityVenues.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Regions.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony::district;

#define VENUE_NEED(...)                                      \
    {                                                        \
        const bool venueHolds = static_cast<bool>(__VA_ARGS__); \
        CHECK(venueHolds);                                   \
        if (!venueHolds) {                                   \
            return;                                          \
        }                                                    \
    }

namespace {

struct VenueScene {
    Input in;
    Rules rules;
    std::uint64_t seed = 0;
    Output out;
    bool ok = false;
};

const VenueScene& harbourside() {
    static const VenueScene s = [] {
        VenueScene v;
        std::ifstream file(COLONY_DATA_DIR "/city/scenes/harbourside.json");
        const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        v.ok = readScene(text, v.in, v.rules, v.seed);
        v.out = build(v.in, v.rules, v.seed);
        return v;
    }();
    return s;
}

Vec2 venuePoint(const Venue& v, double x, double y) {
    const double a = v.yaw * 3.14159265358979 / 180.0;
    return {v.x + x * std::cos(a) - y * std::sin(a), v.y + x * std::sin(a) + y * std::cos(a)};
}

const Venue* venueOf(const Input& in, const std::string& type) {
    for (const Venue& v : in.venues) {
        if (v.type == type) {
            return &v;
        }
    }
    return nullptr;
}

std::size_t venuePieces(const Output& out, const std::string& start) {
    std::size_t n = 0;
    for (const auto& [name, list] : out.pieces) {
        n += name.rfind(start, 0) == 0 ? list.size() : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("every type of venue has its own name and ground, and a type nobody knows builds nothing") {
    std::set<std::string> names;
    for (const VenueInfo& i : venueTypes()) {
        CHECK(names.insert(i.type).second);
        CHECK(i.halfWidth > 5.0);
        CHECK(i.halfDepth > 5.0);
        CHECK(i.halfGate < i.halfWidth);
        CHECK(findVenue(i.type) == &i);
    }
    CHECK(findVenue("Moon base") == nullptr);
    Input in;
    in.venues.push_back({"x", "Moon base", 0, 0, 0, "", 0, 0, 0, "", 0, 0, 0, 0, 0});
    CHECK(build(in, Rules{}, 1).pieces.empty());
}

TEST_CASE("a stadium and a garrison can stand anywhere, turned any way, the same each time") {
    for (const VenueInfo& i : venueTypes()) {
        if (i.type == "Preset") {
            continue;  // a building of the game, not of pieces (CityRoomsTests.cpp)
        }
        Input in;
        in.venues.push_back({"far", i.type, 500.0, -300.0, 73.0, "", 0.0, 0.0, 0.0, "", 0, 0.0, 0.0, 0.0, 0.0});
        const Output a = build(in, Rules{}, 9);
        const Output b = build(in, Rules{}, 9);
        const Output c = build(in, Rules{}, 10);
        VENUE_NEED(a.pieces.size() > 10)
        CHECK(a.pieces.size() == b.pieces.size());
        bool other = a.people.size() != c.people.size();
        for (const auto& [name, list] : a.pieces) {
            const auto twin = b.pieces.find(name);
            VENUE_NEED(twin != b.pieces.end() && twin->second.size() == list.size())
            const auto differs = c.pieces.find(name);
            other = other || differs == c.pieces.end() || differs->second.size() != list.size();
            for (std::size_t k = 0; k < list.size(); ++k) {
                CHECK((list[k].x == twin->second[k].x && list[k].yaw == twin->second[k].yaw && list[k].seed == twin->second[k].seed));
                other = other || list[k].seed != differs->second[k].seed;  // at least the wear is another
                CHECK((name == "VN_SN_StreetRails" || onVenue(in.venues[0], list[k].x, list[k].y, 1.0)));  // stays on its own ground; rails go on
            }
        }
        CHECK(other);
        CHECK(a.people.size() > 15);
        CHECK(a.lights.size() > 20);
    }
}

TEST_CASE("the harbour's stadium and garrison keep off the square, the raised road, the streets and the houses") {
    const VenueScene& s = harbourside();
    VENUE_NEED(s.ok && s.in.venues.size() == 3)
    CHECK(venuePieces(s.out, "VN_Fan") > 2500);
    CHECK(venuePieces(s.out, "VN_ST_Stand") == 40);
    CHECK(venuePieces(s.out, "VN_GA_") > 100);
    int bumped = 0;
    for (const Person& g : s.out.people) {
        for (const Person& p : s.out.people) {
            bumped += g.action == "guard" && p.action != "guard" && std::hypot(g.x - p.x, g.y - p.y) < 1.8 ? 1 : 0;
        }
    }
    CHECK(bumped == 0);  // nobody walks into a guard
    for (const Venue& v : s.in.venues) {
        VENUE_NEED(findVenue(v.type) != nullptr)
        for (const Commons& c : s.out.commons) {
            for (const Ground& g : c.ground) {
                const double a = g.yaw * 3.14159265358979 / 180.0;
                for (double u = -g.halfLength; u <= g.halfLength; u += 1.0) {
                    for (double w = -g.halfWidth; w <= g.halfWidth; w += 1.0) {
                        const bool inside = onVenue(v, g.x + u * std::cos(a) - w * std::sin(a), g.y + u * std::sin(a) + w * std::cos(a), -3.0);
                        if (inside) {
                            FAIL_CHECK("the square reaches onto the " << v.type);
                            u = 1.0e9;
                            break;
                        }
                    }
                }
            }
        }
        for (const DeckSpan& d : s.in.decks) {
            CHECK_FALSE(onVenue(v, d.x, d.y, 0.0));
        }
        for (const Lot& l : s.out.lots) {
            const double a = l.yaw * 3.14159265358979 / 180.0;
            const double w = l.w;
            const double d = l.d;
            for (const Vec2 q : {Vec2{0, 0}, Vec2{w, 0}, Vec2{w, d}, Vec2{0, d}, Vec2{w * 0.5, d * 0.5}}) {
                CHECK_FALSE(onVenue(v, l.x + q.x * std::cos(a) - q.y * std::sin(a), l.y + q.x * std::sin(a) + q.y * std::cos(a), -0.05));
            }
        }
        for (const Ribbon& r : s.out.ribbons) {
            if (r.material != "asphalt" || v.type == "Station") {  // the station is built over its boulevard
                continue;
            }
            for (std::size_t k = 0; k + 1 < r.points.size(); ++k) {
                for (int t = 0; t <= 40; ++t) {
                    const double f = t / 40.0;
                    CHECK_FALSE(onVenue(v, r.points[k].x + (r.points[k + 1].x - r.points[k].x) * f, r.points[k].y + (r.points[k + 1].y - r.points[k].y) * f));
                }
            }
        }
        for (const auto& [name, list] : s.out.pieces) {
            if (name.rfind("DX_Slab", 0) == 0 || name.rfind("DX_House", 0) == 0 || name.rfind("DX_Tower", 0) == 0) {
                for (const Instance& i : list) {
                    CHECK_FALSE(onVenue(v, i.x, i.y));
                }
            }
        }
    }
}

TEST_CASE("the slave market and the venues keep off each other's ground") {
    const VenueScene& s = harbourside();
    VENUE_NEED(s.ok && s.out.slaveMarket.built)
    const Lot& l = s.out.slaveMarket.lot;
    const double a = l.yaw * 3.14159265358979 / 180.0;
    int shared = 0;
    for (const Venue& v : s.in.venues) {
        for (double x = 0.0; x <= l.w; x += 1.0) {
            for (double y = 0.0; y <= l.d; y += 1.0) {
                shared += onVenue(v, l.x + x * std::cos(a) - y * std::sin(a), l.y + x * std::sin(a) + y * std::cos(a), -0.05) ? 1 : 0;
            }
        }
    }
    CHECK(shared == 0);
}

TEST_CASE("the stadium's outer wall stands three storeys high but for one fallen side, and steel holds up what is left") {
    const VenueScene& s = harbourside();
    VENUE_NEED(s.ok)
    const std::size_t upper = venuePieces(s.out, "VN_ST_Upper");
    CHECK(upper > 20);
    CHECK(venuePieces(s.out, "VN_ST_Low") > 4);
    CHECK(venuePieces(s.out, "VN_ST_Fall") == 2);  // one broken end each way
    CHECK(venuePieces(s.out, "VN_ST_Attic") <= upper);
    CHECK(venuePieces(s.out, "VN_ST_Pylon") >= 4);
    CHECK(venuePieces(s.out, "VN_ST_Hoarding") == 1);
}

TEST_CASE("one can walk from the square into the stadium's pit, and through the garrison's gate into its yard") {
    auto defs = std::make_shared<colony::DefDatabase>();
    std::vector<std::string> errors;
    colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, *defs, errors);
    colony::MapSettings settings;
    settings.width = colony::CityRules::read(*defs).mapSize;
    settings.height = settings.width;
    settings.flat = true;
    colony::Map map(settings);
    colony::CityGround city;
    std::string error;
    VENUE_NEED(colony::stampCity(*defs, map, city, error))
    const VenueScene& s = harbourside();
    const Venue* bowl = venueOf(s.in, "Stadium");
    const Venue* fort = venueOf(s.in, "Garrison");
    VENUE_NEED(bowl != nullptr && fort != nullptr)
    const auto cell = [&](const Venue& v, double x, double y) {
        const Vec2 p = venuePoint(v, x, y);
        return colony::CellPos{static_cast<int>(std::floor(p.x + city.originX)), static_cast<int>(std::floor(p.y + city.originY)), 0};
    };
    const auto open = [&](const Venue& v, double x, double y) { return map.walkable(cell(v, x, y)) && map.regions().canReach(city.arrival, cell(v, x, y)); };
    CHECK(open(*bowl, 0.0, -50.0));   // the forecourt
    CHECK(open(*bowl, 0.0, -10.0));   // in the tunnel under the stand
    CHECK(open(*bowl, 12.0, 19.0));   // on the sand
    CHECK(open(*bowl, -60.0, 19.0));  // round the outside
    CHECK(open(*fort, 0.0, -26.0));   // under the gatehouse
    CHECK(open(*fort, 3.0, -14.0));   // the drill square
    CHECK(open(*fort, 13.0, -9.5));   // past the parked carrier to the vehicle bays
    CHECK(open(*fort, 14.0, 10.0));   // the barracks' side door, behind the lighting mast
    CHECK(open(*fort, -18.0, -6.0));  // in the armoury, before the racks
    // Up into the stands: the stair in the gate's mouth, the landing, the steps through the rows, the terrace at the top.
    const auto high = [&](double x, double r) {
        const Vec2 p = venuePoint(*bowl, x, 19.0 - r);
        return map.heightAt(static_cast<float>(p.x + city.originX), static_cast<float>(p.y + city.originY), 0) - map.groundHeight(0, 0);
    };
    CHECK(open(*bowl, 5.4, 19.0 - 20.6));
    CHECK(open(*bowl, 5.4, 19.0 - 28.0));
    CHECK(open(*bowl, 9.0, 19.0 - 34.7));
    CHECK(high(-1.0, 20.6) < 0.4);
    CHECK(std::fabs(high(5.4, 20.6) - 2.5) < 0.35);
    CHECK(std::fabs(high(5.4, 27.7) - 6.4) < 0.4);
    CHECK(std::fabs(high(9.0, 34.7) - 10.3) < 0.2);
    CHECK(high(0.0, 30.0) < 0.05);                         // the tunnel under the stand stays level
    CHECK_FALSE(map.walkable(cell(*bowl, 9.5, 19.0 - 27.0)));  // the seats beside the steps are no way
    CHECK(open(*bowl, 0.0, 50.0));                       // out through the back gate
    CHECK_FALSE(map.walkable(cell(*bowl, 10.0, 47.0)));  // the back stand is solid
    CHECK(open(*fort, 0.0, 18.0));                       // the barracks can be gone into
    CHECK_FALSE(map.walkable(cell(*fort, 28.0, 2.0)));   // the wall is solid
    int crowd = 0;
    for (const colony::CrowdPlace& p : city.places) {
        crowd += onVenue(*bowl, p.x - city.originX, p.y - city.originY) ? 1 : 0;
    }
    CHECK(crowd > 80);
}
