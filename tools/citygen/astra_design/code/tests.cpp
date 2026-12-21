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
                    if (run["kind"] == "Ramp") {
                        if (d == 0)
                            assert(std::abs(item[6].get<double>() - pt[3].get<double>() -
                                            run["z"].get<int>()) < .001);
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
    c.rules_["version"] = 2;
    c.rules_["districts"]["HA"]["fill"] = 0;
    c.rules_["light"]["Lane"]["kelvin"] = 999;
    assert(c.snapshot("HA", 9123) == snap);
    assert(c.tile("B3", 923) == frozen["B3"]);
    auto t = c.tile("C4", 6650);
    std::string market = "C4.HA.L15.p0";
    Json damage = Json::object();
    auto list = pieces(t, "C4.HA.L15");
    assert(list[market].size() > 3000);
    assert(hit(list, damage, market, 0, 1000));
    assert(list == pieces(t, "C4.HA.L15", damage));
    for (auto &v : list[market])
        assert(!v[0].get<std::string>().starts_with("SR_Bin"));
    std::cout << "Passed 25 tiles, edits, locks, seams, damage and regeneration\n";
}
