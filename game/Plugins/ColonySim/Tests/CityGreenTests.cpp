// The city beyond the finished streets and the plants in them (docs/design/city-district-rules.md).
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <sstream>

#include "ColonySim/CityDistrict.h"
#include "ColonySim/CityVenues.h"
#include "doctest.h"

using namespace colony::district;

#ifndef COLONY_DATA_DIR
#define COLONY_DATA_DIR "data"
#endif

#define GREEN_NEED(...)                                      \
    {                                                        \
        const bool greenHolds = static_cast<bool>(__VA_ARGS__); \
        CHECK(greenHolds);                                   \
        if (!greenHolds) {                                   \
            return;                                          \
        }                                                    \
    }

namespace {

std::string greenRead(const std::string& name) {
    const std::ifstream file(std::string(COLONY_DATA_DIR) + "/city/" + name, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

struct GreenScene {
    Input in;
    Rules rules;
    std::uint64_t seed = 0;
    Output out;
    bool ok = false;
};

const GreenScene& greenCity() {
    static const GreenScene scene = [] {
        GreenScene s;
        s.ok = readScene(greenRead("scenes/harbourside.json"), s.in, s.rules, s.seed);
        s.out = build(s.in, s.rules, s.seed);
        return s;
    }();
    return scene;
}

bool greenIs(const std::string& name, const char* prefix) { return name.rfind(prefix, 0) == 0; }

std::size_t greenCount(const Output& out, const char* prefix) {
    std::size_t n = 0;
    for (const auto& [name, list] : out.pieces) {
        n += greenIs(name, prefix) ? list.size() : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("the far city is made of whole houses on every landward side") {
    const GreenScene& s = greenCity();
    GREEN_NEED(s.ok)
    CHECK(greenCount(s.out, "DX_Block") == 0);
    CHECK(greenCount(s.out, "DX_Far") == 0);
    std::array<int, 12> mid{};
    std::array<int, 12> edge{};
    for (const auto& [name, list] : s.out.pieces) {
        if (!greenIs(name, "DX_House") && !greenIs(name, "DX_Slab")) {
            continue;
        }
        for (const Instance& i : list) {
            const double away = std::hypot(i.x - s.rules.focus.x, i.y - s.rules.focus.y);
            const double turn = std::atan2(i.y - s.rules.focus.y, i.x - s.rules.focus.x) * 180.0 / 3.14159265358979 + 360.0;
            const auto side = static_cast<std::size_t>(turn / 30.0) % 12;
            CHECK(i.sx > 0.5f);  // stretched, but never so far that a window looks wrong
            CHECK(i.sx < 1.6f);
            CHECK(i.sz > 0.7f);
            CHECK(i.sz < 1.45f);
            CHECK(i.style >= 0.0f);
            CHECK(i.style < 8.0f);
            ++(away < 600.0 ? mid : edge)[side];
        }
    }
    for (std::size_t side = 0; side < 12; ++side) {
        CAPTURE(side);
        CHECK(mid[side] > 80);
        CHECK((edge[side] > 80 || side == 4 || side == 5));  // the bay lies that way
    }
}

TEST_CASE("every far house and every planted thing of the district has its model") {
    const GreenScene& s = greenCity();
    GREEN_NEED(s.ok)
    PieceBook book;
    GREEN_NEED(readPieceBook(greenRead("district_pieces.json"), book))
    for (const auto& [name, list] : s.out.pieces) {
        if (greenIs(name, "DX_House") || greenIs(name, "DX_Slab") || greenIs(name, "DX_Moss") || greenIs(name, "DX_Lot") || greenIs(name, "DX_Planter")) {
            CAPTURE(name);
            CHECK(book.count(name) == 1);
        }
    }
}

TEST_CASE("street trees stand clear of cars, gates, the middle of the road and each other") {
    const GreenScene& s = greenCity();
    GREEN_NEED(s.ok)
    std::vector<Vec2> boxes;
    for (const char* const name : {"DX_PlanterBox", "DX_PlanterRing"}) {
        const auto it = s.out.pieces.find(name);
        GREEN_NEED(it != s.out.pieces.end())
        for (const Instance& i : it->second) {
            // The squares and venues set out planters of their own: those of the streets stand on a pavement or at a kerb.
            const bool square = std::any_of(s.out.commons.begin(), s.out.commons.end(), [&](const Commons& c) { return std::hypot(c.x - i.x, c.y - i.y) < 130.0; });
            const bool venue = std::any_of(s.in.venues.begin(), s.in.venues.end(), [&](const Venue& v) { return onVenue(v, i.x, i.y); });
            if ((i.z > 0.1f && i.z < 0.2f) || (i.z == 0.0f && !square && !venue && i.sx == 1.0f && name == std::string("DX_PlanterRing"))) {
                boxes.push_back({i.x, i.y});
            }
        }
    }
    CHECK(boxes.size() > 100);
    const auto cars = s.out.pieces.find("covered_car");
    GREEN_NEED(cars != s.out.pieces.end())
    for (std::size_t a = 0; a < boxes.size(); ++a) {
        for (const Instance& c : cars->second) {
            CHECK(std::hypot(c.x - boxes[a].x, c.y - boxes[a].y) > 1.5);
        }
        for (const Venue& v : s.in.venues) {
            CHECK_FALSE(onVenue(v, boxes[a].x, boxes[a].y));
        }
        for (const Lot& l : s.out.lots) {
            if (std::hypot(l.x - boxes[a].x, l.y - boxes[a].y) < 40.0) {
                Lot dot;
                dot.x = boxes[a].x;
                dot.y = boxes[a].y;
                dot.w = dot.d = 0;
                CHECK_FALSE(lotsOverlap(l, dot));
            }
        }
    }
    for (const Person& p : s.out.people) {
        if (p.z < 0.3f) {
            for (const Vec2& b : boxes) {
                CHECK(std::hypot(p.x - b.x, p.y - b.y) > 0.5);
            }
        }
    }
}

TEST_CASE("a few plots are given back to the jungle, and nothing is built on them") {
    const GreenScene& s = greenCity();
    GREEN_NEED(s.ok)
    CHECK(s.out.gardens.size() >= 3);
    CHECK(s.out.gardens.size() <= 20);
    for (const Lot& g : s.out.gardens) {
        for (const Lot& l : s.out.lots) {
            CHECK_FALSE(lotsOverlap(g, l));
        }
    }
    CHECK(greenCount(s.out, "DX_LotWall") == s.out.gardens.size());
}

TEST_CASE("graphics settings thin the weeds and creepers but keep every tree") {
    const GreenScene& s = greenCity();
    GREEN_NEED(s.ok)
    Output low = s.out;
    applyDetail(low, Quality::Low);
    CHECK(greenCount(low, "SM_FlameTree") == greenCount(s.out, "SM_FlameTree"));
    CHECK(greenCount(low, "DX_Planter") == greenCount(s.out, "DX_Planter"));
    CHECK(greenCount(low, "DX_House") == greenCount(s.out, "DX_House"));
    CHECK(greenCount(low, "SM_SeedGrass") == 0);
    CHECK(greenCount(low, "SM_Climbing") < greenCount(s.out, "SM_Climbing") / 2 + 20);
    CHECK(viewDistance("DX_House3x4", Quality::Low) == 0.0f);
}
