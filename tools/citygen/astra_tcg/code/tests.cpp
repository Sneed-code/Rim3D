#include "CityGen.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
using namespace colony::citygen;
namespace {
struct CgRect {
    double x_, y_, w_, h_, c_, s_;
    explicit CgRect(const Json &p)
        : x_(p["x"]), y_(p["y"]), w_(p["w"].get<double>() / 2), h_(p["d"].get<double>() / 2),
          c_(p["axis"][0].get<double>() / 1e6), s_(p["axis"][1].get<double>() / 1e6) {}
    double extent(double u, double v) const {
        return w_ * std::abs(c_ * u + s_ * v) + h_ * std::abs(c_ * v - s_ * u);
    }
    bool apart(const CgRect &q, double u, double v) const {
        return std::abs((q.x_ - x_) * u + (q.y_ - y_) * v) > extent(u, v) + q.extent(u, v) - .001;
    }
    bool overlaps(const CgRect &q) const {
        return !apart(q, c_, s_) && !apart(q, -s_, c_) && !apart(q, q.c_, q.s_) && !apart(q, -q.s_, q.c_);
    }
    bool blocks(const Json &walk) const {
        double lo = 0, hi = 1;
        auto clip = [&](double a, double b, double half) {
            double u = (walk[0][0].get<double>() - x_) * a + (walk[0][1].get<double>() - y_) * b;
            double v = (walk[1][0].get<double>() - x_) * a + (walk[1][1].get<double>() - y_) * b;
            if (std::abs(v - u) < 1e-6)
                return std::abs(u) < half;
            double left = (-half - u) / (v - u), right = (half - u) / (v - u);
            lo = std::max(lo, std::min(left, right));
            hi = std::min(hi, std::max(left, right));
            return lo < hi;
        };
        return clip(c_, s_, w_ - .01) && clip(-s_, c_, h_ - .01);
    }
};
void cgGeometry(const Json &t) {
    std::vector<CgRect> rects;
    std::vector<Json> paths;
    for (auto &[id, p] : t["plots"].items()) {
        assert(t["streets"].contains(p["access"].get<std::string>()));
        auto &road = t["streets"][p["access"].get<std::string>()]["points"];
        auto &end = p["walk"][1];
        bool reaches = false;
        for (std::size_t i = 1; i < road.size(); i++) {
            auto &u = road[i - 1];
            auto &v = road[i];
            auto length = [](auto &a, auto &b) {
                return std::hypot(a[0].template get<double>() - b[0].template get<double>(),
                                  a[1].template get<double>() - b[1].template get<double>());
            };
            if (length(u, end) + length(v, end) - length(u, v) < .005)
                reaches = true;
        }
        assert(reaches);
        assert(p["walkable"] <= 4);
        if (p["type"] == "Commons")
            assert(p["footprint"] == Json::array({30, 20}));
        else {
            assert(p["footprint"][0] == p["w"]);
            assert(p["footprint"][1] == (p["type"] == "ShopRow" ? std::min(14,p["d"].get<int>()) : p["d"].get<int>()));
        }
        CgRect r(p);
        double x = t["origin"][0], y = t["origin"][1];
        assert(std::abs(r.x_ - x - 500) + r.extent(1, 0) < 500.002 &&
               std::abs(r.y_ - y - 500) + r.extent(0, 1) < 500.002);
        for (std::size_t i = 0; i < rects.size(); i++) {
            if (r.overlaps(rects[i]))
                std::cerr << id << " vs " << rects[i].x_ << "," << rects[i].y_ << "\n";
            assert(!r.overlaps(rects[i]));
            assert(!r.blocks(paths[i]));
            assert(!rects[i].blocks(p["walk"]));
        }
        rects.push_back(r);
        paths.push_back(p["walk"]);
    }
    assert(t["structures"] <= 300);
}
} // namespace
int main() {
    City c;
    assert(c.load());
    Json seams;
    int marks = 0, spires = 0;
    for (char a = 'A'; a <= 'E'; a++)
        for (char b = '1'; b <= '5'; b++) {
            std::string n{a, b};
            auto start = std::chrono::steady_clock::now();
            auto t = c.tile(n, 6650);
            auto ms =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            std::cout << n << " " << t["structures"] << " " << ms << "ms\n" << std::flush;
            assert(t["warnings"].empty());
            assert(c.tile(n, 6650).dump() == t.dump());
            cgGeometry(t);
            for (auto &[id, p] : t["plots"].items()) {
                marks += p.contains("landmark");
                spires += p["type"] == "SuperTower";
            }
            for (auto &[route, run] : t["routes"].items()) {
                auto &stations = c.layout_["routes"][route]["stations"];
                for (auto &item : run["fixtures"]) {
                    int d = item[5];
                    auto &pt = stations[d / 4];
                    assert(item[1] == pt[0] && item[2] == pt[1]);
                    assert(item.size() == 14);
                    const double z = item[3], deck = item[6], ground = pt[3], offset = item[7];
                    auto close = [](double lhs, double rhs) { return std::abs(lhs - rhs) < .00001; };
                    if (item[0] == "CT_X_MagTrack")
                        assert(close(z, deck - .78));
                    if (item[0] == "CT_X_MagCanopy" || item[0] == "CT_X_MagPlatform")
                        assert(close(z, deck) && close(offset, 4.854));
                    if (item[0] == "CT_P_MagTrain")
                        assert(close(z, deck - .75));
                    if (item[0] == "CT_X_MagPier")
                        assert(close(z + 12 * item[12].get<double>() + 1.52, deck - .78));
                    if (item[0] == "CT_X_Gantry")
                        assert(close(z, deck + .96));
                    if (item[0] == "TC_Crosshead")
                        assert(close(z + 3 + 1.85, deck));
                    if (item[0] == "TC_UnderLight")
                        assert(close(z + .6, ground + 11.2792));
                    if (item[0] == "TC_PierWalk")
                        assert(close(z, ground + 8.18) && close(offset, -9.7));
                    if (item[0] == "TC_Gangway")
                        assert(close(std::abs(offset), 1.48) && close(item[10], 10.117256));
                    if (item[0] == "TC_Pontoon")
                        assert(close(std::abs(offset), 9.81) && close(z, ground - 2));
                    if (item[0] == "CT_X_Ramp")
                        assert(item[9] == 180);
                    if (run["kind"] == "Ramp") {
                        if (d == 0)
                            assert(std::abs(item[6].get<double>() - pt[3].get<double>() -
                                            run["z"].get<int>() -
                                            (route.starts_with("North Bridge.") ? 1.85 : 0.)) < .001);
                        if (item[0] == "CT_P_BoomBarrier")
                            assert(item[6] == pt[3]);
                    }
                }
                for (auto &[group, lamp] : run["lights"].items()) {
                    auto distance = std::atoi(group.c_str() + group.find_last_of('@') + 1);
                    assert(distance % run["rule"]["spacing"].get<int>() == 0);
                    assert(lamp[0] == stations[distance / 4][0] && lamp[1] == stations[distance / 4][1]);
                }
            }
            for (auto &[key, s] : t["seams"].items()) {
                if (seams.contains(key))
                    assert(seams[key] == s);
                seams[key] = s;
            }
        }
    assert(marks == 52 && spires == 7);
    auto base = c.tile("C3", 6650);
    std::string target = "C3.CC.L09.p0";
    {
        auto set = pieces(base, base["plots"][target]["block"]);
        double last = 0;
        int pads = 0, tips = 0, ribs = 0;
        double lastYaw = 0;
        for (const auto &v : set[target]) {
            if (v[0] == "TC_Podium") {
                ++pads;
                last = 49;
                lastYaw = v[4];
            }
            if (v[0] == "TC_Rib") {
                ++ribs;
                assert(std::abs(v[4].get<double>() - lastYaw) < 1e-6);
                lastYaw += v[9][2].get<double>();
                assert(std::abs(v[9][0].get<double>() - last) < 1e-7);
                assert(std::abs(std::hypot(v[1].get<double>() - 51, v[2].get<double>() - 51) - last) <
                       1e-6);
                last = v[9][1];
            }
            if (v[0] == "TC_Lantern") {
                ++tips;
                assert(std::abs(v[4].get<double>() - lastYaw) < 1e-6);
                assert(last == 34 && v[3] == 420);
            }
        }
        assert(tips == 12 && pads == 12 && ribs == 12 * (140 - 6));
        auto commons = pieces(c.tile("B3", 6650), "B3.CC.L08");
        auto &square = commons["B3.CC.L08.p0"];
        for (auto &part : c.rules_["commons"]) {
            const auto &xyz = part["xyz"];
            assert(std::any_of(square.begin(), square.end(), [&](const auto &v) {
                return v[0] == part["id"] && v[1] == 35 + xyz[0].get<double>() &&
                       v[2] == 25 + xyz[1].get<double>() && v[3] == xyz[2] && v[4] == part["rotZ"];
            }));
        }
    }
    {
        // Seed stability, density and the four roof edges use the same plot.
        auto plot = base["plots"][target];
        plot["type"] = "Office";
        plot["storeys"] = 6;
        plot["w"] = 46;
        plot["d"] = 46;
        plot["bands"] = Json::array({{0, 0}});
        auto trial = [&](int rate, unsigned variant) {
            plot["planting"] = rate;
            plot["variant"] = variant;
            auto sample = Json{{"plots", {{target, plot}}}};
            auto result = pieces(sample, plot["block"]);
            Json gardens = Json::array();
            for (const auto &row : result[target])
                if (row[0] == "TC_Garden" || row[0] == "TC_Vine" || row[0] == "TC_Tree")
                    gardens.push_back(row);
            return gardens;
        };
        auto lush = trial(c.rules_["planting"]["CC"], 423);
        assert(lush == trial(97, 423) && lush != trial(97, 424));
        assert(lush.size() > trial(c.rules_["planting"]["HA"], 423).size() * 3);
        int faces = 0;
        for (const auto &row : lush)
            if (row[0] == "TC_Garden")
                faces |= 1 << (row[4].get<int>() / 90);
        assert(faces == 15);
        auto arc = pieces(base, "C3.CC.b31-24");
        int vines = 0, tiers = 0;
        for (const auto &row : arc["C3.CC.b31-24.p2"]) {
            if (row[0] == "TC_Garden" && row[3] < 117)
                ++tiers;
            if (row[0] == "TC_Vine") {
                ++vines;
                assert(row[3].get<double>() > row[9]["scaleZ"].get<double>() * 6.95);
            }
        }
        assert(tiers > 50 && vines > tiers);
        for (std::string route : {"Ring Expressway", "North Bridge"}) {
            int count = 0;
            for (char col = 'A'; col <= 'E'; ++col)
                for (char r = '1'; r <= '5'; ++r) {
                    auto sector = c.tile({col, r}, 6650);
                    if (!sector["routes"].contains(route))
                        continue;
                    for (const auto &row : sector["routes"][route]["fixtures"])
                        if (row[0] == "TC_Vine") {
                            ++count;
                            assert(row[3].get<double>() - 6.95 * row[12].get<double>() > 0);
                        }
                }
            assert(count > 60);
        }
    }
    {
        auto plant = pieces(c.tile("D1", 6650), "D1.FU.L36");
        int hot = 0, stacks = 0, domes = 0, racks = 0, cells = 0;
        for (const auto &row : plant["D1.FU.L36.p0"]) {
            assert(row[1] >= 0 && row[1] <= 254 && row[2] >= 0 && row[2] <= 178);
            if (row[0] == "TC_Stack") {
                ++stacks;
                hot += row[9]["steam"].get<bool>();
                assert(row[9]["scaleZ"] > 1.3);
            }
            if (row[0] == "TC_Cooling")
                ++cells;
            if (row[0] == "TC_Reactor") {
                ++domes;
                const auto &sill = plant["D1.FU.L36.p0"][row[6].get<int>()];
                assert(sill[0] == "TC_Skirt" && sill[4] == row[4] && row[3] == 18);
            }
            if (row[0] == "TC_Rack")
                ++racks;
        }
        assert(hot == 2 && stacks == 6 && domes == 72 && racks == 115 && cells == 2);
    }
    assert(windowShare(base["plots"][target], 20, 5) == 0);
    for (std::string type : {"HighRise", "Office"}) {
        auto p = base["plots"][target];
        p["type"] = type;
        p["w"] = 30;
        p["d"] = 30;
        p["storeys"] = 12;
        p["bands"] = Json::array({{0, 0}});
        auto sample = Json{{"plots", {{target, p}}}};
        auto parts = pieces(sample, p["block"]);
        Json scars = Json::object();
        bool found = false;
        for (int j = 0; j < static_cast<int>(parts[target].size()); ++j) {
            auto &piece = parts[target][j];
            if (piece[0] != (type == "Office" ? "UR_Office" : "UR_Spire"))
                continue;
            int hp = type == "Office" ? 300 : 600;
            assert(piece[5] == hp && piece[7] == hp);
            assert(hit(parts, scars, target, j, hp - 1) && piece[5] == 1);
            assert(hit(parts, scars, target, j, 1));
            assert(piece[0] == (type == "Office" ? "UR_Melt" : "UR_Burnt"));
            assert(parts[target][j + 1][6] == j && parts[target][j + 1][5] == 0);
            assert(parts == pieces(sample, p["block"], scars));
            found = true;
            break;
        }
        assert(found);
    }
    auto &ops = c.edits_["operations"];
    ops.push_back({{"op", "set"}, {"id", target}, {"storeys", 105}});
    auto other = c.tile("C3", 6650);
    assert(other["plots"][target]["storeys"] == 105);
    for (auto &[id, v] : base["plots"].items())
        if (id != target)
            assert(other["plots"][id] == v);
    ops.push_back({{"op", "merge"}, {"id", "C3.stale"}});
    assert(!c.tile("C3", 6650)["warnings"].empty());
    ops.erase(ops.size() - 1);
    const std::string original = "B3.CC.b22-27.p1";
    ops.push_back({{"op", "split"}, {"id", original}});
    auto split = c.tile("B3", 6650);
    assert(split["plots"].contains(original + "a") && split["plots"].contains(original + "b"));
    cgGeometry(split);
    ops.push_back({{"op", "merge"}, {"id", original + "a"}, {"other", original + "b"}});
    auto merged = c.tile("B3", 6650);
    cgGeometry(merged);
    assert(!merged["plots"].contains(original + "b") && merged["plots"][original + "a"]["w"] == 30);
    ops.push_back(
        {{"op", "add"}, {"id", "Quayside"}, {"district", "HA"}, {"points", {{2420, 3520}, {2430, 3520}}}});
    ops.push_back({{"op", "close"}, {"id", "Quayside"}});
    assert(c.tile("C4", 6650)["streets"]["Quayside"]["closed"] == true);
    for (int j = 0; j < 4; ++j)
        ops.erase(ops.size() - 1);
    ops.push_back({{"op", "add"},
                   {"district", "HA"},
                   {"id", "ThroughMarket"},
                   {"points", {{2749, 3700}, {2752, 3700}}}});
    assert(!c.tile("C4", 6650)["warnings"].empty());
    ops.erase(ops.size() - 1);
    ops.push_back({{"op", "pin"}, {"id", "C4.CC.L14.p0"}, {"other", "C4.CC.b32-34.p2"}});
    auto moved = c.tile("C4", 6650);
    assert(moved["warnings"].empty() && moved["plots"]["C4.CC.b32-34.p2"]["landmark"] == "L14");
    assert(!moved["plots"]["C4.CC.L14.p0"].contains("landmark"));
    ops.erase(ops.size() - 1);
    auto full = c.tile("D5", 6650);
    assert(full["structures"] == 300);
    for (auto &[uid, plot] : full["plots"].items())
        if (plot["storeys"] > 0 && !plot.contains("landmark")) {
            ops.push_back({{"op", "clear"}, {"id", uid}, {"to", "Park"}});
            auto freed = c.tile("D5", 6650);
            assert(freed["structures"] == 299);
            for (auto &[key, prior] : full["plots"].items())
                if (key != uid)
                    assert(freed["plots"][key] == prior);
            ops.erase(ops.size() - 1);
            break;
        }
    for (int j = 0; j < 4; j++) {
        auto n = c.tile("D5", 111 + j);
        assert(n["structures"] <= 300);
    }
    auto &locks = c.edits_["locks"];
    auto snap = c.snapshot("HA", 6650);
    locks["HA"] = snap;
    auto frozen = c.snapshot("B3", 6650);
    locks["B3"] = frozen;
    c.rules_["version"] = 3;
    c.rules_["districts"]["HA"]["fill"] = 0;
    c.rules_["light"]["Lane"]["kelvin"] = 999;
    assert(c.snapshot("HA", 9123) == snap);
    assert(c.tile("B3", 923) == frozen["B3"]);
    auto t = c.tile("C4", 6650);
    std::string market = "C4.HA.L15.p0";
    Json damage = Json::object();
    auto list = pieces(t, "C4.HA.L15");
    assert(list[market].size() > 3000);
    int tables = 0, fronts = 0, blades = 0;
    for (auto &r : list[market]) {
        if (r[0].get<std::string>().starts_with("SR_Shop_")) {
            ++fronts;
            assert(r[4] == (r[1] < 23 ? 90 : 270));
        }
        if (r[0] == "SR_Scooter")
            assert(std::abs(r[1].get<double>() - 23) >= 6);
        if (r[0] == "TC_Catch" || r[0] == "TC_Produce" || r[0] == "TC_Stockpot") {
            ++tables;
            const auto &table = list[market][r[6].get<int>()];
            assert(table[0] == "UR_Counter" && r[3] == .92 && table[1] == r[1]);
        }
        if (r[0] == "CT_P_LanternString")
            assert(r[4] == 90 && r[9]["scaleY"] == 1.5);
        if (r[0] == "CT_P_BladeSign") {
            ++blades;
            for (auto &cable : list[market])
                if (cable[0] == "CT_P_LanternString")
                    assert(std::abs(r[2].get<double>() - cable[2].get<double>()) > .17 + .22);
        }
    }
    assert(tables == 78 && fronts > 0 && blades == 9);
    assert(hit(list, damage, market, 0, 1000));
    assert(list == pieces(t, "C4.HA.L15", damage));
    for (auto &v : list[market])
        assert(!v[0].get<std::string>().starts_with("SR_Bin"));
    std::cout << "Passed 25 tiles, edits, locks, seams, damage and regeneration\n";
}
