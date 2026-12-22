#include "CityGen.h"
#include "ColonySim/Random.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <utility>
#include <vector>
namespace colony::citygen {
using std::string;
Json readFile(const string &path) {
    std::ifstream f(path);
    if (!f)
        return {};
    return Json::parse(f, nullptr, false);
}
bool writeFile(const string &path, const Json &data) {
    std::ofstream f(path);
    f << data.dump() << '\n';
    return f.flush().good();
}
bool City::load(const string &folder) {
    layout_ = readFile(folder + "/thalassa.json");
    rules_ = readFile(folder + "/rules.json");
    edits_ = readFile(folder + "/thalassa_edits.json");
    return layout_.contains("plots") && rules_.contains("districts") && edits_.contains("locks") &&
           edits_.contains("operations");
}
namespace {
int cgInt(const Json &j) { return j.get<int>(); }
double cgNum(const Json &j) { return j.get<double>(); }
string cgStr(const Json &j) { return j.get<string>(); }
string cgField(const Json &j, const string &k) {
    return j.contains(k) && j[k].is_string() ? cgStr(j[k]) : "";
}
std::uint64_t cgKey(std::uint64_t seed, const string &id) {
    for (unsigned char c : id)
        seed = splitMix64(seed ^ c);
    return seed;
}
int cgRoll(Rng &r, int n) { return static_cast<int>(r.below(static_cast<unsigned>(n))); }
bool cgOpen(const string &type) {
    return type == "Park" || type == "Yard" || type == "Plaza" || type == "Paddy" || type == "Plantation";
}
void cgFill(Json &p, const string &id, const Json &rules, std::uint64_t seed) {
    string k = p["district"];
    auto &d = rules["districts"][k];
    Rng r(cgKey(seed, id));
    p["variant"] = r.next();
    if (!p.contains("type")) {
        int total = 0;
        for (auto &v : d["mix"])
            total += cgInt(v[1]);
        int draw = cgRoll(r, total);
        for (auto &v : d["mix"])
            if ((draw -= cgInt(v[1])) < 0) {
                p["type"] = v[0];
                p["storeys"] = cgInt(v[2]) + cgRoll(r, 1 + cgInt(v[3]) - cgInt(v[2]));
                break;
            }
        if (cgRoll(r, 100) >= cgInt(d["fill"])) {
            p["type"] = k == "HG" ? "Park" : (k == "CC" ? "Plaza" : "Yard");
            p["storeys"] = 0;
        }
        if (k == "HG" && p["type"] == "HighRise" && p["x"] > 2950) {
            p["type"] = "Villa";
            p["storeys"] = 4;
        }
        if (k == "DC" && p["type"] == "Resort" && p["w"] < 30) {
            p["type"] = "Shack";
            p["storeys"] = 1;
        }
    }
}
void cgFinish(Json &p, const string &id, const Json &rules) {
    auto &d = rules["districts"][cgStr(p["district"])];
    Rng r(p["variant"].get<std::uint64_t>());
    string type = p["type"];
    bool sp = type == "SuperTower";
    bool concord = type == "TitheCourt" || type == "Checkpoint" || type == "Garrison" || type == "Chapel" ||
                   type == "Palace";
    string era = p.value(
        "era", concord ? string("Concord")
                       : (sp || type == "Sunhouse" || type == "Relay" ? "Lattice" : cgStr(d["era"])));
    p["era"] = era;
    if (!p.contains("tint"))
        p["tint"] = era == "Lattice"   ? "e5ddc8"
                    : era == "Concord" ? "fff4de"
                                       : cgStr(d["tints"][cgRoll(r, static_cast<int>(d["tints"].size()))]);
    int f = p["storeys"];
    p["walkable"] = std::min(f, 4);
    p["shell"] = std::max(0, f - 4);
    p["building"] = id + ".house";
    p["recipe"] = rules.value("recipe", 1);
    if (p["recipe"] >= 3) {
        p["planting"] = rules["planting"][cgStr(p["district"])];
        if (sp) {
            constexpr int turns[] = {90, -60, 150, -120, 60, -30, 210};
            p["turn"] = turns[p.value("crown", 0) % 7];
        }
    }
    p["footprint"] = {cgInt(p["w"]), cgInt(p["d"])};
    p["solidAbove"] = f > 4 ? 12 : -1;
    if (type == "ShopRow")
        p["footprint"][1] = std::min(14, cgInt(p["d"]));
    if (type == "Commons")
        p["footprint"] = {30, 20};
    if (type == "NightMarket")
        p["arcade"] = {{"rowDepth", 14}, {"freeWidth", 6}, {"yaw", p["yaw"]}};
    p["bands"] = Json::array();
    if (f > 0) {
        int w = p["w"], dep = p["d"];
        int rim = -1;
        for (int j = 0; j < f; j++) {
            int inset = 0;
            if (sp && j >= 6) {
                int q = std::max(0, 46 - j);
                inset = 4 * std::max(0, (std::min(w, dep) - 38) / 8) * (1600 - q * q) / 1600;
                inset = inset / 4 * 4;
            } else if (type == "HighRise" && std::min(w, dep) >= 30 && f >= 12)
                inset = j < 6 ? 0 : (j < 10 ? 4 : 8);
            if (inset != rim) {
                p["bands"].push_back({j, inset});
                rim = inset;
            }
        }
    }
    if (sp) {
        p["flutes"] = 12;
        p["beaconSocket"] = "Tip";
    }
    p["wet"] = {{"exposed", 100}, {"covered", 8}, {"glass", 0}, {"salt", p["salt"]}};
    p["roof"] = sp ? rules["crowns"][p.value("crown", 0)]
                   : Json(type == "Megablock" || type == "Arcology"
                              ? "TC_Garden"
                              : (type == "Tenement" && cgRoll(r, 3) == 0 ? "CT_P_WaterTower" : "UR_Plant"));
    int dirt = std::clamp(cgInt(d["dirt"]) + cgRoll(r, 23) - 11, 2, 100);
    p["wear"] = {{"grime", dirt},
                 {"mould", dirt * 4 / 5},
                 {"runoff", cgRoll(r, 70) + 30},
                 {"fade", cgRoll(r, 41) + 20},
                 {"uv", r.next()}};
    p["dress"] = d["props"];
    p["decal"] = dirt > 55 ? "poster,drip,graffiti,crack" : "drip,puddle";
    Json hours = Json::array();
    for (auto &h : rules["hours"])
        hours.push_back(cgInt(h) * cgInt(d["lit"]) * cgInt(rules["eraGain"][era]) / 10000);
    p["windows"] = {{"curve", hours},
                    {"limit", era == "Lattice" ? std::min(4, f) : f},
                    {"kelvin", 2600 + cgRoll(r, 16) * 100},
                    {"seed", r.next()}};
    if (type == "SuperTower")
        p["assemblies"] = {"TC_Podium", "TC_Spring", "TC_Web", "TC_Rib", "TC_Nursery", "TC_Relay"};
    if (type == "Megablock" || type == "Arcology" || type == "VertFarm")
        p["assemblies"] = {"TC_GrowBay", "TC_Garden", "TC_Tree", "TC_Vine", "TC_Solar", "TC_Cistern"};
    if (type == "Palace" || type == "Chapel") {
        p["assemblies"] = {"TC_Drum", "TC_Dome", "TC_Finial", "TC_Apse", "TC_PalaceRoof"};
        if (type == "Palace")
            p["assemblies"].push_back("TC_Shield");
    }
    if (type == "Sunhouse")
        p["assemblies"] = {"TC_Reactor", "TC_Skirt", "TC_Stack", "TC_Condenser", "TC_Rack"};
    if (type == "Resort")
        p["assemblies"] = {"TC_Hotel", "TC_Reef", "TC_Breach"};
    if (type == "Shack" || type == "Stilt")
        p["assemblies"] = {"TC_Pile", "TC_Plank", "TC_Tin", "TC_Roof", "TC_Skiff"};
    auto &lights = p["lights"] = Json::object();
    auto add = [&](string name, int x, int y, int z, int temp, int flux) {
        lights[id + "." + name] = {x, y, z, temp, flux};
    };
    if (f >= 25)
        add("beacon", 0, 0, f * 3 + 7, 1600, 800);
    if (sp)
        add("rim", 0, 0, f * 3, 3100, 5000);
    if (era == "Concord" || type == "Commons")
        for (int i : {-1, 1})
            add("wash" + std::to_string(i), i * (cgInt(p["w"]) / 2 - 2), -cgInt(p["d"]) / 2, 1, 3050,
                13500);
    if (type == "NightMarket" || type == "FishMarket" || type == "Bazaar") {
        p["dress"] = {"CT_P_LanternString", "CT_P_FoodCart", "CT_P_NoodleBar", "CT_P_BladeSign",
                      "CT_P_FishCrates",    "TC_Catch",      "TC_Stockpot",    "TC_Produce",
                      "TC_Stool",           "TC_Umbilical",  "TC_Awning"};
        for (int j = 4; j < cgInt(p["d"]); j += 8) {
            int y = j - cgInt(p["d"]) / 2;
            auto m = std::to_string(j);
            add("string" + m, 0, y, 5, 2150, 1400);
            add("blade" + m, 4 - 8 * ((j / 8) % 2), y, 4, j % 24 == 4 ? 6500 : 2300, 900);
            for (int i : {-1, 1})
                add("stall" + m + "." + std::to_string(i), i * 4, y, 2, 2500, 850);
        }
    }
    if (type == "Checkpoint")
        p["dress"] = {"CT_P_BoomBarrier", "CT_P_ScannerArch", "CT_P_GuardBooth", "CT_P_BlastBlock",
                      "CT_P_Floodlight"};
    if (type == "Commons") {
        p["preset"] = "19_townhall";
        p["instances"] = rules["commons"];
        p["square"] = {{"w", 70},
                       {"d", 50},
                       {"hallOffset", {0, 15}},
                       {"colonnade", {-19, -25, 42}},
                       {"fountain", {0, -13}}};
    }
    if (type == "Exchange")
        p["station"] = "Maglev";
    if (type == "Hospital" && p["district"] == "CC")
        p["station"] = "Cable";
    if (type == "Sunhouse")
        p["reactors"] = {1, 1, 0, 0, 0, 0};
    if (type == "Sunhouse" && p["recipe"] >= 3) {
        p["assemblies"].push_back("TC_Turboset");
        p["assemblies"].push_back("TC_Cooling");
        p["assemblies"].push_back("SR_WaterTank");
        p["assemblies"].push_back("UR_Rail");
        for (int i : {-112, -56, 0, 56, 112})
            for (int j : {-70, 70})
                add("Service." + std::to_string(i) + "." + std::to_string(j), i, j, 7, 3000, 11000);
    }
    if (concord)
        p["kit"] = {"CT_W_Marble", "CT_W_MarbleArch", "CT_D_Concord",
                    "CT_F_Mosaic", "CT_P_Banner",     "CT_P_Statue"};
}
void cgShift(Json &p, double u) {
    for (int j = 0; j < 2; j++) {
        string a = j == 0 ? "x" : "y";
        double delta = u * cgInt(p["axis"][j]) / 1000000.;
        p[a] = cgNum(p[a]) + delta;
        p["walk"][0][j] = cgNum(p["walk"][0][j]) + delta;
    }
}
// Clip a local lane's centre segment against each pad plus a 4 m verge.
// Use integer millimetres and quantised survey axes for the overlap decision.
bool cgLaneClear(const Json &line, const Json &plots) {
    auto mm = [](const Json &v) { return std::llround(cgNum(v) * 1000.); };
    for (auto &p : plots) {
        auto c = cgInt(p["axis"][0]), sn = cgInt(p["axis"][1]);
        auto local = [&](const Json &v, int u, int w) {
            return ((mm(v[0]) - mm(p["x"])) * u + (mm(v[1]) - mm(p["y"])) * w) / 1000000;
        };
        auto u0 = local(line[0], c, sn), u1 = local(line[1], c, sn);
        auto v0 = local(line[0], -sn, c), v1 = local(line[1], -sn, c);
        auto w = 500LL * cgInt(p["w"]) + 4002, d = 500LL * cgInt(p["d"]) + 4002;
        if (std::min(u0, u1) > w || std::max(u0, u1) < -w || std::min(v0, v1) > d || std::max(v0, v1) < -d)
            continue;
        if (std::abs(u0 * v1 - u1 * v0) <= w * std::abs(v1 - v0) + d * std::abs(u1 - u0))
            return false;
    }
    return true;
}
bool cgChange(Json &ps, const Json &e, const Json &rules) {
    string id = cgField(e, "id"), op = cgField(e, "op"), other = cgField(e, "other");
    if (!ps.contains(id))
        return false;
    Json p = ps[id];
    if (op == "set" || op == "clear") {
        if (op == "clear") {
            string t = cgField(e, "to");
            if (!cgOpen(t))
                return false;
            p["type"] = t;
            p["storeys"] = 0;
        } else {
            for (string k : {"type", "tint", "era", "variant", "storeys"})
                if (e.contains(k)) {
                    if (k == "type" && (!e[k].is_string() || !rules["types"].contains(cgStr(e[k]))))
                        return false;
                    if (k == "variant" || k == "storeys") {
                        if (!e[k].is_number_integer() || e[k] < 0 ||
                            e[k] > (k == "variant" ? 4294967295ULL : 140ULL))
                            return false;
                    } else {
                        auto v = cgField(e, k);
                        if (v.empty() || (k == "era" && !rules["eraGain"].contains(v)) ||
                            (k == "tint" &&
                             (v.size() != 6 ||
                              v.find_first_not_of("abcdefABCDEF0123456789") != string::npos)))
                            return false;
                    }
                    p[k] = e[k];
                }
            if (e.contains("type") && cgInt(p["w"]) < cgInt(rules["types"][cgStr(p["type"])]))
                return false;
            if (cgOpen(p["type"]))
                p["storeys"] = 0;
            else if (p["storeys"] == 0)
                p["storeys"] = 4;
            if (p["type"] == "ShopRow" || p["type"] == "NightMarket")
                p["storeys"] = std::clamp(cgInt(p["storeys"]), 2, 4);
        }
    } else if (op == "split") {
        int w = p["w"];
        if (w < 24)
            return false;
        int half = ((w - 4) / 2 - 2) / 4 * 4 + 2;
        if (half < 10 || half < rules["types"].value(cgStr(p["type"]), 10) || p.contains("landmark") ||
            ps.contains(id + "a") || ps.contains(id + "b"))
            return false;
        p["w"] = half;
        Json q = p;
        cgShift(p, -.5 * (w - half));
        cgShift(q, .5 * (w - half));
        ps.erase(id);
        ps[id + "a"] = p;
        ps[id + "b"] = q;
        return true;
    } else if ((op == "merge" || op == "move" || op == "pin") && other != id && ps.contains(other)) {
        Json q = ps[other];
        if (p["district"] != q["district"] || q.contains("landmark"))
            return false;
        if (op == "merge") {
            if (p.contains("landmark") || p["block"] != q["block"] || p["yaw"] != q["yaw"] ||
                p["d"] != q["d"])
                return false;
            double dx = cgNum(q["x"]) - cgNum(p["x"]), dy = cgNum(q["y"]) - cgNum(p["y"]);
            double u = (dx * cgInt(p["axis"][0]) + dy * cgInt(p["axis"][1])) / 1e6;
            double v = (dy * cgInt(p["axis"][0]) - dx * cgInt(p["axis"][1])) / 1e6;
            int width = cgInt(p["w"]);
            if (std::abs(v) > .01 || q["w"] != width || std::abs(u) > width + 16)
                return false;
            cgShift(p, u / 2);
            p["w"] = 2 + 4 * ((width + static_cast<int>(std::abs(u) + .01) - 2) / 4);
            ps.erase(other);
        } else {
            if (!p.contains("landmark") || p["w"] > q["w"] || p["d"] > q["d"])
                return false;
            for (string key : {"landmark", "label", "atlas", "type", "storeys", "variant"})
                q[key] = p[key];
            for (string key : {"landmark", "label", "atlas"})
                p.erase(key);
            p["type"] = "Plaza";
            p["storeys"] = 0;
            ps[other] = q;
        }
    } else
        return false;
    ps[id] = p;
    return true;
}
bool cgTile(const string &t) {
    return t.size() == 2 && t[0] >= 'A' && t[0] <= 'E' && t[1] >= '1' && t[1] <= '5';
}
} // namespace
int windowShare(const Json &p, int h, int l) {
    return l < 0 || l >= cgInt(p["windows"]["limit"]) ? 0
                                                      : cgInt(p["windows"]["curve"][(h % 24 + 24) % 24]);
}
Json City::tile(const string &name, std::uint64_t seed) const {
    if (!cgTile(name))
        return {};
    auto &locks = edits_["locks"];
    if (locks.contains(name) && locks[name].contains(name))
        return locks[name][name];
    int a = name[0] - 'A', b = name[1] - '1', x = a * 1000, y = b * 1000;
    Json out = {{"tile", name},
                {"origin", {x, y}},
                {"seed", seed},
                {"version", rules_["version"]},
                {"warnings", Json::array()},
                {"seams", Json::object()},
                {"terrain", Json::object()}};
    for (string k : {"land", "water", "hills", "river", "canals", "power"})
        out["terrain"][k] = layout_[k];
    for (int i = 0; i < 2; i++)
        for (string k : {"X" + std::to_string(a + i) + std::to_string(b),
                         "Y" + std::to_string(b + i) + std::to_string(a)})
            out["seams"][k] = layout_["seams"].value(k, Json::object());
    auto &ps = out["plots"] = Json::object();
    auto &roads = out["streets"] = Json::object();
    auto &routes = out["routes"] = Json::object();
    std::set<string> access;
    for (auto &[id, p] : layout_["plots"].items())
        if (p["tile"] == name) {
            access.insert(p["access"]);
            if (locks.contains(cgStr(p["district"])))
                continue;
            ps[id] = p;
            cgFill(ps[id], id, rules_, seed);
        }
    auto warn = [&](string s) { out["warnings"].push_back(s); };
    auto inside = [=](const Json &pt) {
        return pt[0] >= x && pt[1] >= y && pt[0] < x + 1000 && pt[1] < y + 1000;
    };
    for (string group : {"streets", "routes"})
        for (auto &[id, s] : layout_[group].items()) {
            bool elevated = group == "routes";
            auto &bd = s["bounds"];
            int margin = cgInt(s["width"]) / 2;
            if (!access.contains(id) && (bd[0] > x + 1000 + margin || bd[2] < x - margin ||
                                         bd[1] > y + 1000 + margin || bd[3] < y - margin))
                continue;
            if (!elevated && locks.contains(cgStr(s["district"])))
                continue;
            auto &r = (elevated ? routes : roads)[id] = s;
            r.erase("stations");
            string k = r["kind"];
            auto &light = rules_["light"][k];
            r["rule"] = light;
            if (!elevated)
                r["section"] = rules_["sections"][k];
            auto &lamps = r["lights"] = Json::object();
            auto &props = r["fixtures"] = Json::array();
            const auto &mount = rules_["install"];
            const bool bridge = id == "North Bridge";
            const double bearing = mount["roadBearing"];
            const int lastDeck = 8 * std::max(1, (static_cast<int>(s["stations"].size()) - 1) / 2);
            int m = 0;
            for (auto &pt : s["stations"]) {
                int d = m;
                m += 4;
                if (!inside(pt))
                    continue;
                double h = cgNum(pt[3]), z = h + r.value("z", 0);
                if (bridge || k == "Barrier")
                    z = h + 14 + bearing;
                if (k == "Bank")
                    z = h;
                if (k == "Ramp")
                    z = h + (cgInt(s["z"]) + (id.starts_with("North Bridge.") ? bearing : 0.)) *
                                std::max(0, lastDeck - d) / lastDeck;
                if (k == "Maglev") {
                    int station = s["stop"];
                    int delta = std::max(0, std::abs(d - station) - 32);
                    z = h + 9 + std::min(900, delta * 6) * .01;
                }
                if (d % cgInt(light["spacing"]) == 0)
                    lamps[id + "@" + std::to_string(d)] = {pt[0],
                                                           pt[1],
                                                           z + cgInt(light["height"]),
                                                           light["kelvin"],
                                                           light["lumens"],
                                                           pt[2],
                                                           (d / cgInt(light["spacing"]) % 2 == 0 ? 1 : -1) *
                                                               (cgInt(s["width"]) / 2 - 1)};
                // Anchor and transverse distance stay in survey space. Subsequent
                // fields are longitudinal shift, yaw correction, pitch, scale, and local XZ shear.
                auto put = [&](string mesh, double base, double offset = 0, double along = 0,
                               double yaw = 0, double pitch = 0, double sy = 1, double sz = 1,
                               double slope = 0) {
                    props.push_back(
                        {mesh, pt[0], pt[1], base, pt[2], d, z, offset, along, yaw, pitch, sy, sz, slope});
                };
                if (elevated) {
                    const bool bay = d % 8 == 0, span = d % 40 == 0;
                    if (k == "Expressway" || k == "Barrier") {
                        const double width = cgNum(s["width"]) / 24;
                        if (bay)
                            put(id == "Coast Highway" && d == 3200 ? "CT_X_Joint" : "CT_X_Deck", z, 0, 0, 0,
                                0, width);
                        if (bay && (bridge || id == "Ring Expressway") && d % 400 &&
                            rules_["recipe"] >= 3) {
                            auto key = cgKey(seed, id) ^ static_cast<std::uint64_t>(d);
                            for (int side : {-1, 1}) {
                                if (splitMix64(key + side) % 100 >= (bridge ? 58u : 87u))
                                    continue;
                                for (int i : {-2, 0, 2}) {
                                    const auto vine = splitMix64(key + 11 * side + i);
                                    put("TC_Vine", z + .48, side * (12 * width + .35), i,
                                        side > 0 ? 180 : 0, 0, 1, .48 + .007 * (vine % 91));
                                }
                            }
                        }
                        if (k == "Barrier" && bay) {
                            put(d % 48 == 0 ? "TC_Sluice" : "TC_Turbine", h);
                            put("TC_PierWalk", h + 8.18, -9.7);
                        } else if (bridge && span) {
                            put("TC_Bent", h);
                            put("TC_Crosshead", h + 11);
                            for (int side : {-1, 1})
                                put("TC_UnderLight", h + 11 + .2792 - .6, 6.68 * side, 1.035);
                        } else if (k == "Expressway" && span)
                            put("CT_X_Pier", h, 0, 0, 90, 0, 1, (z - h - bearing) / 10);
                        if (k == "Expressway" && d % 400 == 0) {
                            put("CT_X_Gantry", z + cgNum(mount["canopySeat"]), 0, 0, 0, 0, width);
                            put("CT_P_Pylon", h, cgInt(s["width"]) / 2 + 3);
                        }
                    } else if (k == "Ramp") {
                        // X uphill. Remove the nominal 6% before fitting the surveyed slope.
                        if (bay)
                            put("CT_X_Ramp", z, 0, 0, 180, 0, 1, 1,
                                (cgNum(s["z"]) + (id.starts_with("North Bridge.") ? bearing : 0.)) /
                                        lastDeck -
                                    .06);
                        if (span && d > 0 && z > h + 3)
                            put("CT_X_Pier", h, 0, 0, 90, 0, 1, (z - h - 1.04) / 10);
                        if (d == lastDeck) {
                            put("CT_P_BoomBarrier", z, 0, 0, 90);
                            put("CT_P_GuardBooth", h, 7.5, 0, 90);
                        }
                    } else if (k == "Maglev") {
                        const double rail = z - cgNum(mount["trackDrop"]);
                        const int stop = s["stop"];
                        if (bay)
                            put("CT_X_MagTrack", rail);
                        if (span)
                            put("CT_X_MagPier", h, 0, 0, 0, 0, 1, (rail - h - 1.52) / 12);
                        if (bay && std::abs(d - stop) <= 24) {
                            const double off = mount["platformOffset"];
                            put("CT_X_MagPlatform", z, off);
                            put("CT_X_MagCanopy", z, off);
                        }
                        if (d == stop + 4 || (d % 800 == 0 && std::abs(d - stop) > 210))
                            put("CT_P_MagTrain", rail + cgNum(mount["trainGap"]));
                    } else if (k == "Bank") {
                        // Each 100 m run has one 4 m drain between twelve 8 m quays.
                        int u = d % 100, side = id == "Kessa1" ? 1 : -1;
                        int yaw = side > 0 ? 0 : 180;
                        if (u % 8 == 4)
                            put("TC_Quay", z, 0, 2, yaw);
                        if (u == 0)
                            put("TC_Drain", z, 0, 0, yaw);
                        if (u == 80)
                            put("TC_Bollard", z - .003, 0, 0, yaw);
                        if (u == 40)
                            put("TC_Fender", z, -3.25 * side, 0, yaw);
                        if (u == 64) {
                            put("TC_Pontoon", z - 2, -9.81 * side, 0, yaw);
                            put("TC_Gangway", z + .105, -1.48 * side, 0, yaw - 90,
                                cgNum(mount["gangwayPitch"]));
                        }
                    } else {
                        if (bay)
                            put(cgStr(r["mesh"]), z);
                        if (k == "Cable" && d % 360 == 120)
                            put("TC_Cabin", z - 3);
                    }
                } else {
                    int edge = cgInt(s["width"]) / 2;
                    if (d % 80 == 0)
                        put(k == "Boardwalk" ? "CT_P_Standpipe" : "CT_P_Hydrant", h, 1 - edge);
                    if (d % 8 == 0 && k != "Boardwalk")
                        put("UR_Inlet", h - .33, edge - 2);
                    if (d % 400 == 0 && s["width"] >= 10)
                        put("CT_P_Transformer", h, edge);
                    if (rules_["recipe"] >= 3 && edge >= 5 && (k == "Boulevard" || k == "Street") &&
                        d >= 12 && d + 12 < lastDeck && d % 16 == 12 && d % cgInt(light["spacing"]) != 0) {
                        const auto key = splitMix64(cgKey(seed, id) + d);
                        if (int(key % 100) < cgInt(rules_["planting"][cgStr(s["district"])])) {
                            int side = (key & 256) ? 1 : -1;
                            double seat = side * (edge - 1.25);
                            put("UR_Pit", h, seat);
                            if (key & 1024)
                                put("TC_Tree", h + .12, seat, 0, key % 360);
                            else {
                                put("UR_Trunk", h + .12, seat);
                                for (int a1 = 0; a1 < 360; a1 += 72)
                                    put("UR_Palm", h + 3.77, seat, 0, a1 + key % 72);
                            }
                        }
                    } else if (rules_["recipe"] < 3 && d % 24 == 12 && k == "Boulevard") {
                        put("UR_Pit", h, edge - 3);
                        put("UR_Trunk", h + .12, edge - 3);
                        put("UR_Palm", h + 3.77, edge - 3);
                    }
                    if (d % 20 == 8 && s["district"] == "HA")
                        put("UR_CrossWire", h + 6);
                    if (d % 48 == 4 && s["district"] == "PA")
                        put("CT_P_Banner", h, edge - 1);
                }
            }
        }
    // Reserve any overflow before editing. A clearance never promotes a different site.
    int frozenCount = 0;
    for (auto &[scope, lock] : locks.items())
        if (!cgTile(scope) && lock.contains(name)) {
            for (auto &p : lock[name]["plots"])
                if (!cgOpen(p["type"]))
                    ++frozenCount;
        }
    auto countBuilt = [&]() {
        int count = frozenCount;
        for (auto &p : ps)
            if (!cgOpen(p["type"]))
                ++count;
        return count;
    };
    int total = countBuilt();
    if (total > 298) {
        std::vector<std::pair<std::int64_t, string>> rank;
        for (auto &[id, p] : ps.items())
            if (!p.contains("landmark") && !cgOpen(p["type"])) {
                int dx = cgInt(p["x"]) - x - 500, dy = cgInt(p["y"]) - y - 500;
                rank.emplace_back(cgInt(p["w"]) * cgInt(p["d"]) * 100000LL - dx * dx - dy * dy, id);
            }
        std::sort(rank.begin(), rank.end());
        for (auto &item : rank) {
            if (total <= 298)
                break;
            auto &p = ps[item.second];
            p["type"] = "Yard";
            p["storeys"] = 0;
            --total;
        }
    }
    std::set<string> added;
    for (auto &e : edits_["operations"]) {
        string op = cgField(e, "op"), id = cgField(e, "id");
        if (op == "close" || op == "light") {
            if (layout_["streets"].contains(id) &&
                locks.contains(cgStr(layout_["streets"][id]["district"])))
                continue;
            if (roads.contains(id)) {
                if (op == "close")
                    roads[id]["closed"] = true;
                else {
                    if (!e.contains("kelvin"))
                        roads[id]["lights"] = Json::object();
                    else if (e["kelvin"].is_number_integer() && e["kelvin"] >= 1000 &&
                             e["kelvin"] <= 12000) {
                        for (auto &lamp : roads[id]["lights"])
                            lamp[3] = e["kelvin"];
                        roads[id]["rule"]["kelvin"] = e["kelvin"];
                    } else
                        warn("Invalid kelvin " + id);
                }
            } else if (!layout_["streets"].contains(id) && !added.contains(id))
                warn("Unknown street " + id);
        } else if (op == "add") {
            string district = cgField(e, "district");
            if (id.empty() || layout_["streets"].contains(id) || layout_["routes"].contains(id) ||
                added.contains(id) || !rules_["districts"].contains(district) || !e.contains("points") ||
                !e["points"].is_array() || e["points"].size() != 2 || roads.contains(id)) {
                warn("Invalid street " + id);
                continue;
            }
            added.insert(id);
            if (locks.contains(district))
                continue;
            bool ok = true;
            for (auto &pt : e["points"]) {
                if (!pt.is_array() || pt.size() != 2 || !pt[0].is_number() || !pt[1].is_number() ||
                    pt[0] < 0 || pt[1] < 0 || pt[0] >= 5000 || pt[1] >= 5000)
                    ok = false;
            }
            if (!ok) {
                warn("Invalid points " + id);
                continue;
            }
            auto &line = e["points"];
            if (!inside(line[0]))
                continue;
            if (!inside(line[1]) || line[0] == line[1])
                ok = false;
            for (auto &pt : line)
                if (pt[0] < x + 4 || pt[1] < y + 4 || pt[0] > x + 996 || pt[1] > y + 996)
                    ok = false;
            if (ok) {
                ok = cgLaneClear(line, ps);
                for (auto &[key, locked] : locks.items())
                    if (!cgTile(key) && locked.contains(name))
                        ok = ok && cgLaneClear(line, locked[name]["plots"]);
            }
            if (ok) {
                auto &r = roads[id];
                r = {{"district", district},
                     {"points", e["points"]},
                     {"width", 8},
                     {"kind", "Lane"},
                     {"lights", Json::object()},
                     {"fixtures", Json::array()},
                     {"rule", rules_["light"]["Lane"]},
                     {"section", rules_["sections"]["Lane"]}};
                auto delta = [&](int i) { return cgNum(line[1][i]) - cgNum(line[0][i]); };
                double dx = delta(0), dy = delta(1);
                auto xMm = std::llround(dx * 1000.), yMm = std::llround(dy * 1000.);
                auto distanceSquared = xMm * xMm + yMm * yMm;
                double length = std::sqrt(static_cast<double>(distanceSquared));
                if (length < 1000) {
                    roads.erase(id);
                    warn("Lane too short " + id);
                    continue;
                }
                double yaw = std::round(std::atan2(dy, dx) * 57295.77951308232) / 1000;
                int pitch = r["rule"]["spacing"];
                for (long long m = 0; m * m < distanceSquared; m += pitch * 1000LL) {
                    double u = static_cast<double>(m) / length;
                    auto at = [&](int i) {
                        return std::round((cgNum(line[0][i]) + u * delta(i)) * 1000) / 1000;
                    };
                    r["lights"][id + "@" + std::to_string(m / 1000)] = {at(0),
                                                                        at(1),
                                                                        r["rule"]["height"],
                                                                        r["rule"]["kelvin"],
                                                                        r["rule"]["lumens"],
                                                                        yaw,
                                                                        (m / (pitch * 1000LL)) % 2 ? -3
                                                                                                   : 3};
                }
            } else
                warn("Blocked or invalid lane " + id);
        } else if (id.starts_with(name + ".") || !cgTile(id.substr(0, 2)) || id.size() < 4 ||
                   id[2] != '.') {
            if (layout_["plots"].contains(id) && locks.contains(cgStr(layout_["plots"][id]["district"])))
                continue;
            if (op == "clear" && !ps.contains(id) && cgOpen(cgField(e, "to"))) {
                bool found = false;
                for (auto &[uid, p] : ps.items())
                    if (p["block"] == id) {
                        p["type"] = e["to"];
                        p["storeys"] = 0;
                        found = true;
                    }
                if (found) {
                    total = countBuilt();
                    continue;
                }
            }
            if ((op == "set" || op == "split") && ps.contains(id) && total >= 298 &&
                ((op == "set" && cgOpen(ps[id]["type"]) && e.contains("type") &&
                  !cgOpen(cgField(e, "type"))) ||
                 (op == "split" && !cgOpen(ps[id]["type"])))) {
                warn("Structure budget full " + id);
                continue;
            }
            if (!cgChange(ps, e, rules_))
                warn("Stale, invalid or locked " + op + " " + id);
            total = countBuilt();
        }
    }
    for (auto &[id, p] : ps.items())
        cgFinish(p, id, rules_);
    for (auto &[scope, lock] : locks.items())
        if (!cgTile(scope) && lock.contains(name)) {
            for (string group : {"plots", "streets"})
                out[group].update(lock[name][group]);
        }
    out["structures"] = total + 2;
    if (!ps.empty()) {
        auto &p = ps.begin().value();
        auto &q = ps.rbegin().value();
        out["services"] = {{"substation", {p["walk"][1], "CT_P_Transformer"}},
                           {"watch", {q["walk"][1], "CT_P_GuardBooth"}},
                           {"circuit", name + ".grid"}};
    }
    return out;
}
Json City::snapshot(const string &scope, std::uint64_t seed) const {
    Json result = Json::object();
    if (cgTile(scope)) {
        result[scope] = tile(scope, seed);
        return result;
    }
    if (!rules_["districts"].contains(scope))
        return result;
    for (char a = 'A'; a <= 'E'; a++)
        for (char b = '1'; b <= '5'; b++) {
            string n{a, b};
            Json t = tile(n, seed), part = Json::object();
            for (string g : {"plots", "streets"}) {
                part[g] = Json::object();
                for (auto &[id, p] : t[g].items())
                    if (p["district"] == scope)
                        part[g][id] = p;
            }
            if (!part["plots"].empty() || !part["streets"].empty())
                result[n] = part;
        }
    return result;
}
} // namespace colony::citygen
