// district --tile C4.json [--tile C3.json ...] [--highway hw.json] --focus X,Y [--radius 170] [--seed N] --out placement.json
//          [--fronts frontages.json]
// Tiles come from tools/citygen, highway pieces from tools/procgen/highways (both unmodified).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "District.h"
#include "nlohmann/json.hpp"

using nlohmann::json;
using namespace colony::district;

namespace {

bool load(const std::string& path, json& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        std::fprintf(stderr, "cannot read %s\n", path.c_str());
        return false;
    }
    out = json::parse(f, nullptr, false);
    if (out.is_discarded()) {
        std::fprintf(stderr, "%s is not valid JSON\n", path.c_str());
        return false;
    }
    return true;
}

std::vector<Vec2> points(const json& j) {
    std::vector<Vec2> out;
    for (const json& p : j) {
        out.push_back({p[0].get<double>(), p[1].get<double>()});
    }
    return out;
}

void readTile(const json& t, Input& in) {
    for (const auto& [id, s] : t.at("streets").items()) {
        in.streets.push_back({id, s.value("kind", "Lane"), s.value("district", "HA"), s.value("width", 8.0), points(s.at("points"))});
    }
    for (const auto& [id, p] : t.at("plots").items()) {
        Plot q;
        q.id = id;
        q.type = p.value("type", "");
        q.x = p.value("x", 0.0);
        q.y = p.value("y", 0.0);
        q.w = p.value("w", 0.0);
        q.d = p.value("d", 0.0);
        q.yaw = p.value("yaw", 0.0);
        q.storeys = p.value("storeys", 0);
        q.access = p.value("access", "");
        if (p.contains("arcade") && p["arcade"].is_object()) {
            q.freeWidth = p["arcade"].value("freeWidth", 0.0);
        }
        in.plots.push_back(q);
    }
    for (const json& w : t.at("terrain").at("water")) {
        in.water.push_back(points(w));
    }
}

double r3(double v) { return std::round(v * 1000.0) / 1000.0; }

}  // namespace

int main(int argc, char** argv) {
    Input in;
    Rules rules;
    std::uint64_t seed = 6650;
    std::string outPath;
    std::string frontsPath;
    json highway;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        const char* const v = argv[i + 1];
        if (a == "--tile") {
            json t;
            if (!load(v, t)) {
                return 1;
            }
            readTile(t, in);
        } else if (a == "--highway") {
            if (!load(v, highway)) {
                return 1;
            }
        } else if (a == "--focus") {
            const char* const comma = std::strchr(v, ',');
            rules.focus = {std::atof(v), comma ? std::atof(comma + 1) : 0.0};
        } else if (a == "--radius") {
            rules.detailRadius = std::atof(v);
        } else if (a == "--pack") {
            rules.packRadius = std::atof(v);
        } else if (a == "--seed") {
            seed = std::strtoull(v, nullptr, 10);
        } else if (a == "--out") {
            outPath = v;
        } else if (a == "--fronts") {
            frontsPath = v;
        } else {
            std::fprintf(stderr, "unknown option %s\n", a.c_str());
            return 1;
        }
    }
    if (outPath.empty() || in.streets.empty()) {
        std::fprintf(stderr, "need --tile and --out\n");
        return 1;
    }
    if (highway.is_object()) {
        for (const json& p : highway.at("pieces")) {
            const std::string mesh = p.value("meshId", "");
            if (mesh == "CT_X_Deck" || mesh == "CT_X_Joint" || mesh == "CT_X_Ramp") {
                in.decks.push_back({p["x"], p["y"], p["yawDeg"], p["lengthM"], p["widthM"], p["z"], p["routeId"], mesh == "CT_X_Ramp"});
            } else if (mesh == "CT_X_Pier" || mesh == "TC_Bent") {
                in.piers.push_back({p["x"], p["y"]});
            }
        }
    }
    const Output o = build(in, rules, seed);
    json j;
    j["seed"] = seed;
    j["focus"] = {rules.focus.x, rules.focus.y};
    std::size_t count = 0;
    for (const auto& [mesh, list] : o.pieces) {
        json& a = j["pieces"][mesh] = json::array();
        for (const Instance& p : list) {
            a.push_back({r3(p.x), r3(p.y), r3(p.z), r3(p.yaw), r3(p.pitch), r3(p.roll), r3(p.sx), r3(p.sy), r3(p.sz), r3(p.seed), p.style, r3(p.lit)});
        }
        count += list.size();
    }
    for (const Cable& c : o.cables) {
        j["cables"].push_back({r3(c.ax), r3(c.ay), r3(c.az), r3(c.bx), r3(c.by), r3(c.bz), r3(c.sag), r3(c.radius)});
    }
    for (const Person& p : o.people) {
        j["people"].push_back({r3(p.x), r3(p.y), r3(p.z), r3(p.yaw), p.action, p.seed});
    }
    for (const Light& l : o.lights) {
        j["lights"].push_back({r3(l.x), r3(l.y), r3(l.z), l.kelvin, l.watts, l.kind});
    }
    for (const Ribbon& r : o.ribbons) {
        json pts = json::array();
        for (const Vec2& p : r.points) {
            pts.push_back({r3(p.x), r3(p.y)});
        }
        j["ribbons"].push_back({{"material", r.material}, {"width", r.width}, {"order", r.order}, {"points", pts}});
    }
    for (const auto& w : in.water) {
        json pts = json::array();
        for (const Vec2& p : w) {
            pts.push_back({p.x, p.y});
        }
        j["water"].push_back(pts);
    }
    j["closedRoutes"] = o.closedRoutes;
    for (const Commons& c : o.commons) {
        j["commons"].push_back({{"id", c.id}, {"x", c.x}, {"y", c.y}, {"yaw", c.yaw}, {"inner", c.inner}, {"ringway", c.ringway},
                                {"hallAhead", c.hallAhead}, {"hallAside", c.hallAside}});
    }
    std::ofstream(outPath, std::ios::binary) << j.dump();
    if (!frontsPath.empty()) {
        json f = json::array();
        for (const Frontage& q : o.frontages) {
            f.push_back({{"id", q.id}, {"street", q.street}, {"district", q.district}, {"x", r3(q.x)}, {"y", r3(q.y)}, {"z", q.z},
                         {"yawDeg", r3(q.yaw)}, {"widthM", q.width}, {"groundStoreyM", 3.6}, {"storeys", q.storeys}, {"order", q.order}});
        }
        std::ofstream(frontsPath, std::ios::binary) << f.dump();
    }
    std::printf("lots=%zu pieces=%zu cables=%zu people=%zu lights=%zu fronts=%zu\n", o.lots.size(), count, o.cables.size(), o.people.size(),
                o.lights.size(), o.frontages.size());
    return 0;
}
