// City districts by rule: packed streets, a market lane, a commons in a bend of the raised road (CityDistrict.h).

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "ColonySim/CityDistrict.h"

using namespace colony::district;

// The tests build without exceptions, so REQUIRE is not there: check, and leave the test when it does not hold.
#define DISTRICT_NEED(...)               \
    {                                    \
        const bool holds = __VA_ARGS__;  \
        CHECK(holds);                    \
        if (!holds) {                    \
            return;                      \
        }                                \
    }

namespace {

// Two crossing streets, a night market off to one side, a raised road past its far end and two spires beyond.
Input sample() {
    Input in;
    in.streets.push_back({"main", "Street", "HA", 12.0, {{-200, 60}, {200, 60}}});
    in.streets.push_back({"side", "Lane", "HA", 8.0, {{-60, -200}, {-60, 200}}});
    in.streets.push_back({"market", "Lane", "HA", 8.0, {{0, 60}, {0, -60}}});
    Plot m;
    m.id = "night";
    m.type = "NightMarket";
    m.w = 46;
    m.d = 104;
    m.storeys = 4;
    m.access = "market";
    m.freeWidth = 6;
    in.plots.push_back(m);
    Plot tall;
    tall.id = "t";
    tall.type = "Tenement";
    tall.x = 40;
    tall.y = -110;
    tall.w = tall.d = 20;
    tall.storeys = 12;
    in.plots.push_back(tall);
    for (int i = 0; i < 2; ++i) {
        Plot s;
        s.id = "spire" + std::to_string(i);
        s.type = "Spire";
        s.x = i == 0 ? 90 : -120;
        s.y = -1000;
        s.w = s.d = 40;
        s.storeys = 110;
        in.plots.push_back(s);
    }
    for (int i = -20; i <= 20; ++i) {
        in.decks.push_back({i * 8.0, -130.0, 0.0, 8.0, 18.0, 15.0, "ring", false});
    }
    return in;
}

Rules rules() {
    Rules r;
    r.focus = {0, 0};
    r.detailRadius = 140;
    r.packRadius = 220;
    return r;
}

const Output& built() {
    static const Output o = build(sample(), rules(), 7);
    return o;
}

}  // namespace

TEST_CASE("lots never overlap") {
    const auto& lots = built().lots;
    DISTRICT_NEED(lots.size() > 40)
    for (std::size_t i = 0; i < lots.size(); ++i) {
        for (std::size_t k = i + 1; k < lots.size(); ++k) {
            CHECK_FALSE_MESSAGE(lotsOverlap(lots[i], lots[k]), lots[i].id << " and " << lots[k].id);
        }
    }
}

TEST_CASE("the market lane is a continuous wall of buildings on both sides") {
    double left = 0.0;
    double right = 0.0;
    for (const Lot& l : built().lots) {
        if (l.kind == LotKind::Market) {
            (l.x > 0 ? left : right) += l.w;
            CHECK(std::fabs(std::fabs(l.x) - (3.0 + 2.5 + rules().marketServiceGap)) < 0.01);  // every front on one line
        }
    }
    // 104 m of plot plus 28 m on: at least three quarters built up each side, the rest is alleys and cross streets.
    CHECK(left > 95.0);
    CHECK(right > 85.0);
}

TEST_CASE("nothing is built on a street, on the commons or under a raised road") {
    for (const Lot& l : built().lots) {
        const double a = l.yaw * 3.14159265358979 / 180.0;
        const double x = l.x + 0.5 * l.w * std::cos(a) - 0.5 * l.d * std::sin(a);
        const double y = l.y + 0.5 * l.w * std::sin(a) + 0.5 * l.d * std::cos(a);
        CHECK(std::fabs(y - 60.0) > 6.0);
        CHECK(std::fabs(x + 60.0) > 4.0);
        CHECK(std::fabs(y + 130.0) > 9.0);
        const bool onCommons = std::fabs(x) < 21.0 && y < -81.0 && y > -199.0;
        CHECK_FALSE(onCommons);
    }
}

TEST_CASE("the view down the market stays open and ends in spires") {
    for (const Lot& l : built().lots) {
        if (l.y < -85.0 && std::fabs(l.x) < 12.0) {
            CHECK(l.storeys <= 4);
        }
    }
    int close = 0;
    for (const auto& [mesh, list] : built().pieces) {
        if (mesh.rfind("DX_Tower", 0) == 0) {
            for (const Instance& t : list) {
                close += std::fabs(t.x / t.y) < 0.075 ? 1 : 0;
            }
        }
    }
    CHECK(close == 2);
}

TEST_CASE("most windows are dark, a few rooms are softly lit, and old walls show their years") {
    int rooms = 0;
    int lit = 0;
    int years = 0;
    for (const auto& [mesh, list] : built().pieces) {
        const bool room = mesh.rfind("DX_Window", 0) == 0 || mesh.rfind("DX_Loggia", 0) == 0 || mesh.rfind("DX_DoorWall", 0) == 0;
        const bool year = mesh.rfind("DX_BrickPatch", 0) == 0 || mesh.rfind("DX_WallVent", 0) == 0;
        years += year ? static_cast<int>(list.size()) : 0;
        for (const Instance& i : list) {
            if (room) {
                ++rooms;
                lit += i.lit > 0.0f ? 1 : 0;
                CHECK(i.lit <= 0.71f);
            }
        }
    }
    CHECK(rooms > 300);
    CHECK(lit > rooms / 10);
    CHECK(lit < rooms * 3 / 10);
    CHECK(years > 40);
}

TEST_CASE("stalls leave the promised walkway clear") {
    int stalls = 0;
    for (const Instance& s : built().pieces.at("DX_StallFrame")) {
        if (s.y > -80.0f) {
            CHECK(std::fabs(s.x) >= 2.99f);
            ++stalls;
        }
    }
    CHECK(stalls > 40);
}

TEST_CASE("same seed, same district; another seed, another district") {
    const Output again = build(sample(), rules(), 7);
    const Output other = build(sample(), rules(), 8);
    DISTRICT_NEED(again.lots.size() == built().lots.size())
    for (std::size_t i = 0; i < again.lots.size(); ++i) {
        CHECK(again.lots[i].x == built().lots[i].x);
        CHECK(again.lots[i].finish == built().lots[i].finish);
        CHECK(again.lots[i].storeys == built().lots[i].storeys);
    }
    CHECK(again.pieces.size() == built().pieces.size());
    CHECK(again.cables.size() == built().cables.size());
    bool differs = other.lots.size() != again.lots.size();
    for (std::size_t i = 0; !differs && i < other.lots.size(); ++i) {
        differs = other.lots[i].w != again.lots[i].w;
    }
    CHECK(differs);
}

TEST_CASE("fronts have unique ids and neighbours never share a wall finish") {
    std::set<std::string> ids;
    for (const Frontage& f : built().frontages) {
        CHECK(ids.insert(f.id).second);
        CHECK(f.width >= 4.5f);
    }
    const auto& lots = built().lots;
    for (std::size_t i = 1; i < lots.size(); ++i) {
        const Lot& a = lots[i - 1];
        const Lot& b = lots[i];
        if (a.street == b.street && a.yaw == b.yaw && b.order == a.order + 1 && ((a.joinLeft && b.joinRight) || (a.joinRight && b.joinLeft)) &&
            std::hypot(b.x - a.x, b.y - a.y) < std::max(a.w, b.w) + 0.1) {  // beyond a gap in the row a colour may come again
            CAPTURE(a.id);
            CHECK(a.finish != b.finish);
        }
    }
}

namespace {

// The same market with a raised road that bends round open ground, and a ramp that would land in the middle of it.
Input bend() {
    Input in = sample();
    in.decks.clear();
    const auto add = [&](double x, double y, double yaw) { in.decks.push_back({x, y, yaw, 8.0, 18.0, 15.0, "ring", false}); };
    for (int i = 0; i < 12; ++i) {
        add(130.0, 60.0 - 8.0 * i, -90.0);
    }
    const double r = 125.0;
    for (int i = 0; i < 36; ++i) {  // turns right, about its centre 125 m to the west
        const double a = i * 8.0 / r;
        add(130.0 - r + r * std::cos(a), -36.0 - r * std::sin(a), -90.0 - a * 180.0 / 3.14159265);
    }
    for (int i = 0; i < 8; ++i) {
        in.decks.push_back({122.0 - 6.0 * i, -60.0, 180.0, 8.0, 12.0, 14.0 - 2.0 * i, "ring.ramp", true});
    }
    for (int i = 0; i < 4; ++i) {
        Plot s;
        s.id = "sky" + std::to_string(i);
        s.type = "Spire";
        s.x = -500.0 - 60.0 * i;
        s.y = -900.0 + 40.0 * i;
        s.w = s.d = 40;
        s.storeys = 90 + 15 * i;
        in.plots.push_back(s);
    }
    return in;
}

const Output& bent() {
    static const Output o = build(bend(), rules(), 7);
    return o;
}

}  // namespace

TEST_CASE("a bend of the raised road becomes a commons with a hall clear of the road") {
    const Commons* c = nullptr;
    for (const Commons& q : bent().commons) {
        c = q.ringway ? &q : c;
    }
    DISTRICT_NEED(c != nullptr)
    CHECK(c->hallAhead > 60.0);
    DISTRICT_NEED(bent().closedRoutes.size() == 1)
    CHECK(bent().closedRoutes[0] == "ring.ramp");
    DISTRICT_NEED(bent().pieces.at("DX_MarketHall").size() == 1)
    const Instance& hall = bent().pieces.at("DX_MarketHall")[0];
    for (const DeckSpan& d : bend().decks) {
        if (!d.ramp) {
            CHECK(std::hypot(d.x - hall.x, d.y - hall.y) > 12.0);
        }
    }
    for (const Lot& l : bent().lots) {
        const double a = l.yaw * 3.14159265358979 / 180.0;
        const double x = l.x + 0.5 * l.w * std::cos(a) - 0.5 * l.d * std::sin(a);
        const double y = l.y + 0.5 * l.w * std::sin(a) + 0.5 * l.d * std::cos(a);
        for (const Ground& g : c->ground) {
            const double u = (x - g.x) * std::cos(g.yaw * 3.14159265 / 180.0) + (y - g.y) * std::sin(g.yaw * 3.14159265 / 180.0);
            const double v = -(x - g.x) * std::sin(g.yaw * 3.14159265 / 180.0) + (y - g.y) * std::cos(g.yaw * 3.14159265 / 180.0);
            const bool on = std::fabs(u) < g.halfLength && std::fabs(v) < g.halfWidth;
            CHECK_FALSE(on);
        }
    }
}

TEST_CASE("spires over the commons stand apart and stay near their plots") {
    const Commons* c = nullptr;
    for (const Commons& q : bent().commons) {
        c = q.ringway ? &q : c;
    }
    DISTRICT_NEED(c != nullptr)
    std::vector<double> angles;
    for (const auto& [mesh, list] : bent().pieces) {
        if (mesh.rfind("DX_Tower", 0) == 0) {
            for (const Instance& t : list) {
                if (t.x < -350.0f) {
                    angles.push_back(std::atan2(t.y - c->y, t.x - c->x) * 180.0 / 3.14159265);
                }
            }
        }
    }
    DISTRICT_NEED(angles.size() == 4)
    std::sort(angles.begin(), angles.end());
    for (std::size_t i = 1; i < angles.size(); ++i) {
        CHECK(angles[i] - angles[i - 1] > 3.5);
    }
}

TEST_CASE("a lower graphics setting only takes filling away") {
    std::size_t before = 0;
    for (const Quality q : {Quality::Low, Quality::Medium, Quality::High, Quality::Ultra}) {
        Output o = built();
        applyDetail(o, q);
        std::size_t n = 0;
        for (const auto& [mesh, list] : o.pieces) {
            n += list.size();
            CHECK(list.size() <= built().pieces.at(mesh).size());
        }
        CHECK(n >= before);
        before = n;
        for (const auto& [mesh, list] : built().pieces) {
            if (mesh.rfind("DX_Tower", 0) == 0 || mesh.rfind("DX_Wall3", 0) == 0 || mesh == "DX_StallFrame") {
                CHECK(o.pieces.at(mesh).size() == list.size());
            }
        }
        CHECK(o.lots.size() == built().lots.size());
    }
    std::size_t all = 0;
    for (const auto& [mesh, list] : built().pieces) {
        all += list.size();
    }
    CHECK(before == all);  // ultra shows everything
    // With a map's reach, only what could never be seen from it goes.
    Output o = built();
    applyDetail(o, Quality::Ultra, {}, 272.0);
    std::size_t left = 0;
    for (const auto& [mesh, list] : o.pieces) {
        left += list.size();
        const double see = viewDistance(mesh, Quality::Ultra);
        for (const Instance& i : list) {
            CHECK((see == 0.0 || std::hypot(i.x, i.y) <= 272.0 + see));
        }
    }
    CHECK(left <= all);
    CHECK(viewDistance("DX_Tower0", Quality::Low) == 0.0f);
    CHECK(viewDistance("wooden_bowl_01", Quality::Low) < viewDistance("wooden_bowl_01", Quality::Ultra));
}

TEST_CASE("the placed pieces stand in the way as their measured shapes, and leave the way in free") {
    std::ifstream file(COLONY_DATA_DIR "/city/district_pieces.json");
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    PieceBook book;
    DISTRICT_NEED(readPieceBook(text, book))
    CHECK_FALSE(readPieceBook("not json", book));
    CHECK(book.at("DX_RingPier").solids.size() >= 1);
    CHECK(book.at("DX_StringBulb").solids.empty());
    const Commons* c = nullptr;
    for (const Commons& q : bent().commons) {
        c = q.ringway ? &q : c;
    }
    DISTRICT_NEED(c != nullptr)
    const std::vector<colony::SolidPlate> plates = placedSolids(bent(), book, {c->x, c->y}, 60.0);
    CHECK(plates.size() > 40);
    const double a = c->yaw * 3.14159265 / 180.0;
    int blocked = 0;
    for (double ahead = 1.0; ahead < 45.0; ahead += 0.5) {  // straight on from the way in, a metre to the outer side
        const double r = -c->inner;
        const float x = static_cast<float>(c->x + ahead * std::cos(a) - r * std::sin(a));
        const float y = static_cast<float>(c->y + ahead * std::sin(a) + r * std::cos(a));
        for (const colony::SolidPlate& p : plates) {
            blocked += colony::solidCircleOverlaps(p, x, y, 0.3f) ? 1 : 0;
        }
    }
    CHECK(blocked == 0);
}

TEST_CASE("layout tiles and highways are read, and nonsense is refused") {
    Input in;
    CHECK_FALSE(readLayoutTile("[]", in));
    CHECK_FALSE(readHighway("{", in));
    DISTRICT_NEED(readLayoutTile(R"({"streets":{"a":{"kind":"Market","width":9,"points":[[0,0],[50,0]]},"b":{"points":[[1,1]]}},
        "plots":{"p":{"type":"Spire","x":5,"y":6,"w":7,"d":8,"storeys":90,"arcade":{"freeWidth":4}}},"terrain":{"water":[[[0,0],[1,0],[1,1]]]}})", in))
    DISTRICT_NEED(in.streets.size() == 1)
    CHECK(in.streets[0].kind == "Market");
    CHECK(in.plots.at(0).storeys == 90);
    CHECK(in.plots.at(0).freeWidth == doctest::Approx(4.0));
    CHECK(in.water.size() == 1);
    DISTRICT_NEED(readHighway(R"({"pieces":[{"meshId":"CT_X_Ramp","x":1,"y":2,"yawDeg":30,"lengthM":8,"widthM":12,"z":9,"routeId":"r"},
        {"meshId":"TC_Bent","x":3,"y":4},{"meshId":"Other","x":0,"y":0}]})", in))
    DISTRICT_NEED(in.decks.size() == 1)
    CHECK(in.decks[0].ramp);
    CHECK(in.decks[0].route == "r");
    CHECK(in.piers.size() == 1);
}

TEST_CASE("the Harbourside scene builds, and its highway stands with traffic but without what the square replaced") {
    std::ifstream file(COLONY_DATA_DIR "/city/scenes/harbourside.json");
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    Input in;
    Rules rules;
    std::uint64_t seed = 0;
    CHECK_FALSE(readScene(R"({"streets":{},"plots":{},"pieces":[]})", in, rules, seed));
    DISTRICT_NEED(readScene(text, in, rules, seed))
    CHECK(seed == 6650);
    Output o = build(in, rules, seed);
    DISTRICT_NEED(std::any_of(o.commons.begin(), o.commons.end(), [](const Commons& c) { return c.ringway; }))
    DISTRICT_NEED(placeHighway(text, seed, o))
    CHECK_FALSE(placeHighway("[]", seed, o));
    CHECK(o.pieces.at("CT_X_Deck").size() > 150);
    CHECK(o.pieces.at("DX_LightTrail").size() >= o.pieces.at("CT_X_Deck").size());
    CHECK(o.pieces.at("TR_Car").size() > 50);
    CHECK(o.pieces.count("MsConcreteBarrier") == 0);
    for (const Instance& p : o.pieces.at("CT_X_RoadPier")) {
        for (const Instance& q : o.pieces.at("DX_RingPier")) {
            CHECK(std::hypot(p.x - q.x, p.y - q.y) >= 5.4f);
        }
    }
}

TEST_CASE("the slave market stands on a street near the square, its gate free, and can be left out") {
    std::ifstream file(COLONY_DATA_DIR "/city/scenes/harbourside.json");
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    Input in;
    Rules rules;
    std::uint64_t seed = 0;
    DISTRICT_NEED(readScene(text, in, rules, seed))
    const Output o = build(in, rules, seed);
    DISTRICT_NEED(o.slaveMarket.built)
    const Lot& yard = o.slaveMarket.lot;
    const double a = yard.yaw * 3.14159265358979 / 180.0;
    const auto local = [&](double x, double y) {
        const double dx = x - yard.x;
        const double dy = y - yard.y;
        return Vec2{dx * std::cos(a) + dy * std::sin(a), dy * std::cos(a) - dx * std::sin(a)};
    };
    // Its own three houses stand on the plot, nobody else's does.
    int own = 0;
    for (const Lot& l : o.lots) {
        if (l.id.rfind("slavemarket", 0) == 0) {
            ++own;
        } else {
            CHECK_FALSE(lotsOverlap(l, yard));
        }
    }
    CHECK(own == 3);
    CHECK(o.pieces.at("DX_HoldingCell").size() == 10);
    CHECK(o.pieces.at("DX_MarketGate").size() == 1);
    std::map<std::string, int> who;
    for (const Person& p : o.people) {
        ++who[p.action];
    }
    CHECK(who["captive"] == 11);  // one of them on the stage
    CHECK(who["dealer"] == 1);
    CHECK(who["warden"] == 4);
    // Nothing on the pavement in front of the gate.
    for (const char* clutter : {"SR_Scooter", "NC_Scooter_A", "NC_Scooter_B", "SR_Crates", "UR_Bags", "DX_StreetLamp", "DX_UtilityPole", "covered_car", "UR_Palm"}) {
        const auto list = o.pieces.find(clutter);
        for (std::size_t i = 0; list != o.pieces.end() && i < list->second.size(); ++i) {
            const Vec2 p = local(list->second[i].x, list->second[i].y);
            CHECK_FALSE((std::fabs(p.x - kSlaveYardWide * 0.5) < 3.0 && p.y < 0.0 && p.y > -5.0));
        }
    }
    rules.slaveMarket = false;
    const Output without = build(in, rules, seed);
    CHECK_FALSE(without.slaveMarket.built);
    CHECK(without.pieces.count("DX_HoldingCell") == 0);
}
