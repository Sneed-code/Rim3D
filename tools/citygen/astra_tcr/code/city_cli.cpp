#include "CityGen.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <set>
#include <string>
using namespace colony::citygen;
int main(int argc, char **argv) {
    if (argc < 2) {
        std::cerr << "tile ID | dress ID [--seed N] [--hour H] [--assets DIR] [--json out.json] | all | near X Y radius "
                     "| print | apply op.json | lock/unlock scope | diff A B | pieces tile block | hit tile plot index amount\n";
        return 1;
    }
    std::string cmd = argv[1];
    if (cmd == "diff" && argc > 3) {
        auto a = readFile(argv[2]), b = readFile(argv[3]);
        if (!a.is_object() || !b.is_object())
            return 1;
        for (std::string group : {"plots", "streets", "routes", "services", "seams"}) {
            for (auto &[id, v] : a[group].items())
                if (!b[group].contains(id) || b[group][id] != v)
                    std::cout << group << " " << id << "\n";
            for (auto &[id, v] : b[group].items())
                if (!a[group].contains(id))
                    std::cout << "+ " << id << "\n";
        }
        return 0;
    }
    City c;
    if (!c.load())
        return 1;
    const char *arg = std::getenv("CITY_SEED");
    std::uint64_t seed = arg ? std::strtoull(arg, nullptr, 10) : 6650;
    auto &e = c.edits_;
    std::string file = "data/cities/thalassa_edits.json";
    if (cmd == "print") {
        std::cout << e.dump(2) << '\n';
        return 0;
    }
    if (cmd == "dress" && argc >= 3) {
        std::string id = argv[2];
        if (id.size() != 2 || id[0] < 'A' || id[0] > 'E' || id[1] < '1' || id[1] > '5') {
            std::cerr << "Unknown tile " << id << "\n";
            return 2;
        }
        std::string jsonOut;
        std::string assetsDir = "data/streets";
        int hour = 20;
        for (int i = 3; i < argc; ++i) {
            std::string opt = argv[i];
            if (opt == "--json" && i + 1 < argc) {
                jsonOut = argv[++i];
            } else if (opt.starts_with("--json=")) {
                jsonOut = opt.substr(7);
            } else if (opt == "--seed" && i + 1 < argc) {
                seed = std::strtoull(argv[++i], nullptr, 10);
            } else if (opt == "--hour" && i + 1 < argc) {
                hour = std::atoi(argv[++i]);
            } else if (opt == "--assets" && i + 1 < argc) {
                assetsDir = argv[++i];
            } else {
                std::cerr << "Unknown dress option " << opt << "\n";
                return 2;
            }
        }
        auto begin = std::chrono::steady_clock::now();
        Json dressed = c.dress(id, seed, assetsDir, hour);
        if (!dressed.is_object() || !dressed.contains("stats")) {
            std::cerr << "Failed to dress tile " << id << "\n";
            return 2;
        }
        const auto &st = dressed["stats"];
        std::cerr << id << " dress surfaces=" << st.value("surfaces", 0)
                  << " decals=" << st.value("decals", 0)
                  << " props=" << st.value("props", 0)
                  << " lit=" << st.value("litProps", 0)
                  << " layers=" << st.value("uniqueLayers", 0) << " "
                  << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin)
                         .count()
                  << "ms\n";
        if (!jsonOut.empty()) {
            return writeFile(jsonOut, dressed) ? 0 : 3;
        }
        std::cout << dressed.dump() << '\n';
        return 0;
    }
    if (argc >= 3 && (cmd == "lock" || cmd == "unlock" || cmd == "apply")) {
        std::string s = argv[2];
        if (cmd == "lock") {
            auto lock = c.snapshot(s, seed);
            if (lock.empty())
                return 2;
            e["locks"][s] = lock;
        } else if (cmd == "unlock") {
            if (!e["locks"].erase(s))
                return 2;
        } else {
            auto op = readFile(s);
            if (!op.is_object())
                return 2;
            if (!op.contains("id") || !op["id"].is_string() || !op.contains("op") || !op["op"].is_string())
                return 2;
            auto target = op["id"].get<std::string>();
            auto &layout = c.layout_;
            std::string region;
            for (std::string g : {"plots", "streets"})
                if (layout[g].contains(target))
                    region = layout[g][target]["district"];
            if (op["op"] == "add") {
                if (op.contains("district") && op["district"].is_string())
                    region = op["district"];
                if (op.contains("points") && op["points"].is_array() && !op["points"].empty()) {
                    auto &pt = op["points"][0];
                    if (pt.is_array() && pt.size() == 2 && pt[0].is_number() && pt[1].is_number() &&
                        pt[0] >= 0 && pt[0] < 5000 && pt[1] >= 0 && pt[1] < 5000) {
                        std::string tile{static_cast<char>('A' + pt[0].get<int>() / 1000),
                                         static_cast<char>('1' + pt[1].get<int>() / 1000)};
                        if (e["locks"].contains(tile)) {
                            std::cerr << "Unlock " << tile << " first\n";
                            return 2;
                        }
                    }
                }
            } else if (target.size() >= 5 && target[2] == '.' && region.empty())
                region = target.substr(3, 2);
            if (e["locks"].contains(target.substr(0, 2)) || e["locks"].contains(region)) {
                std::cerr << "Unlock the target before editing " << target << '\n';
                return 2;
            }
            e["operations"].push_back(op);
            for (char i = 'A'; i <= 'E'; i++)
                for (char j = '1'; j <= '5'; j++) {
                    auto t = c.tile({i, j}, seed);
                    if (!t["warnings"].empty()) {
                        std::cerr << t["warnings"];
                        return 2;
                    }
                }
        }
        return writeFile(file, e) ? 0 : 3;
    }
    if (cmd == "tile" && argc > 2) {
        std::string id = argv[2];
        if (id.size() != 2 || id[0] < 'A' || id[0] > 'E' || id[1] < '1' || id[1] > '5') {
            std::cerr << "Unknown tile " << id << "\n";
            return 2;
        }
    }
    std::set<std::string> reported;
    if (cmd == "all" || (cmd == "near" && argc > 4) || (cmd == "tile" && argc > 2)) {
        for (char i = 'A'; i <= 'E'; i++)
            for (char j = '1'; j <= '5'; j++) {
                std::string n{i, j};
                if (cmd == "tile" && n != argv[2])
                    continue;
                auto begin = std::chrono::steady_clock::now();
                auto t = c.tile(n, seed);
                if (cmd == "near") {
                    double x = std::atof(argv[2]), y = std::atof(argv[3]), r = std::atof(argv[4]);
                    for (auto &[id, p] : t["plots"].items())
                        if (std::hypot(p["x"].get<double>() - x, p["y"].get<double>() - y) <= r)
                            std::cout << id << " " << p["type"] << " " << p["storeys"] << " " << p["access"]
                                      << " " << p.value("label", "") << " block " << p["block"]
                                      << " building " << p["building"] << '\n';
                    for (std::string group : {"streets", "routes"})
                        for (auto &[id, route] : t[group].items()) {
                            auto &points = route["points"];
                            if (!reported.contains(id))
                                for (std::size_t k = 1; k < points.size(); ++k) {
                                    double x0 = points[k - 1][0], y0 = points[k - 1][1];
                                    double dx = points[k][0].get<double>() - x0,
                                           dy = points[k][1].get<double>() - y0;
                                    double len2 = dx * dx + dy * dy;
                                    double u = len2 == 0 ? 0
                                                         : std::clamp(((x - x0) * dx + (y - y0) * dy) / len2,
                                                                      0., 1.);
                                    if (std::hypot(x - x0 - u * dx, y - y0 - u * dy) <= r) {
                                        reported.insert(id);
                                        std::cout << group << " " << id << " " << route["kind"] << '\n';
                                        break;
                                    }
                                }
                            for (auto &[address, lamp] : route["lights"].items())
                                if (std::hypot(lamp[0].get<double>() - x, lamp[1].get<double>() - y) <= r)
                                    std::cout << "light " << address << " " << lamp[3] << " K\n";
                        }
                } else {
                    std::cerr << n << " " << t["structures"] << " "
                              << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                                           begin)
                                     .count()
                              << "ms " << t["warnings"] << "\n";
                    if (!writeFile("tiles/" + n + ".json", t))
                        return 3;
                }
            }
        return 0;
    }
    if (argc >= 4 && (cmd == "pieces" || cmd == "hit")) {
        auto t = c.tile(argv[2], seed);
        std::string id = argv[3];
        if (cmd == "pieces") {
            if (!t.contains("plots"))
                return 2;
            std::cout << pieces(t, id, e["damage"]).dump() << '\n';
            return 0;
        }
        if (argc < 6 || !t.contains("plots") || !t["plots"].contains(id))
            return 2;
        auto block = pieces(t, t["plots"][id]["block"], e["damage"]);
        return hit(block, e["damage"], id, std::atoi(argv[4]), std::atoi(argv[5])) && writeFile(file, e) ? 0
                                                                                                         : 2;
    }
    return 1;
}
