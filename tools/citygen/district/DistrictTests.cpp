#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "District.h"

using namespace colony::district;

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
    REQUIRE(lots.size() > 40);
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
    REQUIRE(again.lots.size() == built().lots.size());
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
        if (a.street == b.street && a.yaw == b.yaw && b.order == a.order + 1 && ((a.joinLeft && b.joinRight) || (a.joinRight && b.joinLeft))) {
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
    REQUIRE(c != nullptr);
    CHECK(c->hallAhead > 60.0);
    REQUIRE(bent().closedRoutes.size() == 1);
    CHECK(bent().closedRoutes[0] == "ring.ramp");
    REQUIRE(bent().pieces.at("DX_MarketHall").size() == 1);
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
    REQUIRE(c != nullptr);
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
    REQUIRE(angles.size() == 4);
    std::sort(angles.begin(), angles.end());
    for (std::size_t i = 1; i < angles.size(); ++i) {
        CHECK(angles[i] - angles[i - 1] > 3.5);
    }
}
