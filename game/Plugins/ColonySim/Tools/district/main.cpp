// Runs the city district rules (ColonySim/CityDistrict.h) on one or more layout tiles.
// district --tile C4.json [--tile C3.json ...] [--highway hw.json] --focus X,Y [--radius 170] [--seed N] [--detail low|medium|high|ultra] --out placement.json
//          [--fronts frontages.json]
//          [--break hits.json]   what these hits do to it (CityBreak.h): a list of {"hit":[x,y,z, dx,dy,dz, amount]}, {"blast":[x,y,z, radius, walls, things, edge]},
//                                {"wait": seconds}, {"save": true}; adds "bites" and "ops" to the placement
// district --walls SEED --out walls.json   rows of plain house walls for far_kit.py to photograph
// district --scene data/city/scenes/harbourside.json --detail high --reach 272 --out placement.json   exactly what the game draws, highway and all
// district --scene ... --size 1000 --next 1000,0 --next 500,1000 --cut 1 --out placement.json   and the boulevards to the districts beside it
// Tiles come from tools/citygen, highway pieces from tools/procgen/highways (both unmodified).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "ColonySim/CityBreak.h"
#include "ColonySim/CityDistrict.h"
#include "nlohmann/json.hpp"

using nlohmann::json;
using namespace colony::district;

namespace {

bool load(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    if (out.empty()) {
        std::fprintf(stderr, "cannot read %s\n", path.c_str());
        return false;
    }
    return true;
}

double r3(double v) { return std::round(v * 1000.0) / 1000.0; }

json rowOf(const Instance& p) {
    return {r3(p.x), r3(p.y), r3(p.z), r3(p.yaw), r3(p.pitch), r3(p.roll), r3(p.sx), r3(p.sy), r3(p.sz), r3(p.seed), p.style, r3(p.lit), r3(p.tone), r3(p.wear)};
}

json bitesOf(const std::vector<Bite>& bites) {
    json out = json::array();
    for (const Bite& b : bites) {
        out.push_back({r3(b.x), r3(b.y), r3(b.z), r3(b.rx), r3(b.ry), r3(b.rz), b.round ? 1 : 0});
    }
    return out;
}

// The hits of a file, one after the other, and what they did.
bool breakIt(const std::string& path, const PieceBook& book, const Rules& rules, Output& o, json& out) {
    std::string text;
    BreakRules how;
    std::string error;
    if (!load("data/city/breaking.json", text) || !readBreaking(text, how, error) || !load(path, text)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return false;
    }
    const json hits = json::parse(text, nullptr, false);
    if (!hits.is_array()) {
        std::fprintf(stderr, "cannot read %s\n", path.c_str());
        return false;
    }
    Breaking b;
    b.set(o, book, rules, how);
    const auto from = std::chrono::steady_clock::now();
    double now = 0.0;
    std::size_t told = 0;
    for (const json& h : hits) {
        const double at = now;
        if (h.contains("hit")) {
            const std::vector<double> v = h["hit"].get<std::vector<double>>();
            Vec3 p{v[0], v[1], v[2]};
            const Vec3 d{v[3], v[4], v[5]};
            double t = 0.0;
            if (b.ray(p, {p.x + d.x, p.y + d.y, p.z + d.z}, t)) {  // from where it is shot, along the way
                p = {p.x + d.x * t, p.y + d.y * t, p.z + d.z * t};
            }
            std::printf("hit %.2f %.2f %.2f took %.0f\n", p.x, p.y, p.z, static_cast<double>(b.hit(p, d, static_cast<float>(v[6]))));
        } else if (h.contains("blast")) {
            const std::vector<double> v = h["blast"].get<std::vector<double>>();
            b.blast({v[0], v[1], v[2]}, v[3], static_cast<float>(v[4]), static_cast<float>(v[5]), static_cast<float>(v[6]));
        } else if (h.contains("wait")) {
            now += h["wait"].get<double>();
            b.step(now);
        } else if (h.contains("save")) {
            const std::vector<BreakMark> marks = b.marks();
            b.restore(marks);
            told = 0;
            std::printf("saved %zu marks\n", marks.size());
        }
        for (; told < b.ops().size(); ++told) {
            const BreakOp& op = b.ops()[told];
            const char* const names[] = {"remove", "add", "burst", "fall", "topple", "dark"};
            json j = {{"t", r3(at)}, {"what", names[static_cast<int>(op.what)]}, {"mesh", op.mesh}, {"at", rowOf(op.at)}, {"dir", {r3(op.dir.x), r3(op.dir.y), r3(op.dir.z)}},
                      {"power", r3(op.power)}, {"tilt", r3(op.tilt)}, {"wait", r3(op.wait)}, {"group", op.group}, {"made", op.made}, {"quiet", op.quiet}};
            if (!op.bites.empty()) {
                j["bites"] = bitesOf(op.bites);
            }
            out["ops"].push_back(std::move(j));
        }
    }
    std::map<std::string, std::vector<std::vector<Bite>>> bites;
    b.apply(o, &bites);
    for (const auto& [mesh, list] : bites) {
        json& a = out["bites"][mesh] = json::array();
        for (const std::vector<Bite>& each : list) {
            a.push_back(bitesOf(each));
        }
    }
    for (std::size_t h = 0; h < b.houses().size(); ++h) {
        const double left = b.standing(static_cast<int>(h));
        if (left < 1.0) {
            const Breaking::House& q = b.houses()[h];
            std::printf("house %zu at %.0f,%.0f (%dx%dx%d) stands %.0f%%\n", h, q.x, q.y, q.nx, q.ny, q.ns, left * 100.0);
        }
    }
    std::printf("broke in %.1f ms, %zu ops\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(), b.ops().size());
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    Input in;
    Rules rules;
    std::uint64_t seed = 6650;
    Quality quality = Quality::Ultra;
    std::string outPath;
    std::string frontsPath;
    std::string breakPath;
    std::string text;
    std::string scene;
    double reach = 0.0;
    LinkAsk ask;
    PieceBook book;
    bool walls = false;
    bool cut = false;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        const char* const v = argv[i + 1];
        if (a == "--tile") {
            if (!load(v, text) || !readLayoutTile(text, in)) {
                return 1;
            }
        } else if (a == "--highway") {
            if (!load(v, text) || !readHighway(text, in)) {
                return 1;
            }
        } else if (a == "--scene") {
            if (!load(v, scene) || !readScene(scene, in, rules, seed)) {
                return 1;
            }
        } else if (a == "--districts") {  // after --scene
            if (!load(v, text) || !readDistricts(text, rules)) {
                std::fprintf(stderr, "%s lacks the scene's character, or a building it names\n", v);
                return 1;
            }
            const std::string path = v;  // the pieces' measured sizes lie beside it
            if (!load(path.substr(0, path.find_last_of("/\\") + 1) + "district_pieces.json", text) || !readPieceBook(text, book)) {
                return 1;
            }
        } else if (a == "--walls") {
            walls = true;
            seed = std::strtoull(v, nullptr, 10);
        } else if (a == "--reach") {
            reach = std::atof(v);
        } else if (a == "--road") {  // dir,cross,width: a world road over that side, after --scene
            LinkAsk::Road r;
            if (std::sscanf(v, "%d,%lf,%lf", &r.dir, &r.cross, &r.width) == 3) {
                ask.roads.push_back(r);
            }
        } else if (a == "--rail") {  // from,cross,to,cross: a railway through it
            LinkAsk::Line l;
            if (std::sscanf(v, "%d,%lf,%d,%lf", &l.from, &l.fromCross, &l.to, &l.toCross) == 4) {
                ask.rails.push_back(l);
            }
        } else if (a == "--size") {  // of the map, for the ones above and for --next
            ask.size = std::atof(v);
        } else if (a == "--lean") {  // 1: only the circle, the boulevards and the ways to them in full
            ask.lean = std::atoi(v) != 0;
        } else if (a == "--next") {  // x,y: the middle of a district on a tile beside this one, from the focus
            LinkAsk::Next n;
            if (std::sscanf(v, "%lf,%lf", &n.x, &n.y) == 2) {
                n.tile = static_cast<int>(ask.next.size());
                ask.next.push_back(n);
            }
        } else if (a == "--cut") {  // 1: without what lies on those tiles
            cut = std::atoi(v) != 0;
        } else if (a == "--focus") {
            const char* const comma = std::strchr(v, ',');
            rules.focus = {std::atof(v), comma ? std::atof(comma + 1) : 0.0};
        } else if (a == "--radius") {
            rules.detailRadius = std::atof(v);
        } else if (a == "--pack") {
            rules.packRadius = std::atof(v);
        } else if (a == "--seed") {
            seed = std::strtoull(v, nullptr, 10);
        } else if (a == "--detail") {
            const char* const names[] = {"low", "medium", "high", "ultra"};
            for (int k = 0; k < 4; ++k) {
                if (std::strcmp(v, names[k]) == 0) {
                    quality = static_cast<Quality>(k);
                }
            }
        } else if (a == "--out") {
            outPath = v;
        } else if (a == "--break") {
            breakPath = v;
        } else if (a == "--fronts") {
            frontsPath = v;
        } else {
            std::fprintf(stderr, "unknown option %s\n", a.c_str());
            return 1;
        }
    }
    if (outPath.empty() || (in.streets.empty() && !walls)) {
        std::fprintf(stderr, "need --tile and --out\n");
        return 1;
    }
    Links links = planLinks(in, rules, ask, book);
    for (const Venue& v : in.venues) {
        links.presets.push_back(v.preset);  // here every pre-made building counts as there
    }
    addLinks(in, rules, links);
    Output o = walls ? wallSheet(seed) : build(in, rules, seed);
    if (!scene.empty()) {
        placeHighway(scene, seed, o);
    }
    applyDetail(o, quality, rules.focus, reach);
    for (const LinkAsk::Next& n : links.next) {
        if (cut) {
            takeBeyond(o, links, n, rules.focus);
        }
    }
    json j;
    if (!breakPath.empty() && !breakIt(breakPath, book, rules, o, j)) {
        return 1;
    }
    j["wear"] = true;  // rows end with tone and wear
    j["seed"] = seed;
    j["lamps"] = lightBudget(quality);
    j["focus"] = {rules.focus.x, rules.focus.y};
    std::size_t count = 0;
    for (const auto& [mesh, list] : o.pieces) {
        json& a = j["pieces"][mesh] = json::array();
        j["see"][mesh] = viewDistance(mesh, quality);
        for (const Instance& p : list) {
            a.push_back({r3(p.x), r3(p.y), r3(p.z), r3(p.yaw), r3(p.pitch), r3(p.roll), r3(p.sx), r3(p.sy), r3(p.sz), r3(p.seed), p.style, r3(p.lit), r3(p.tone), r3(p.wear)});
        }
        count += list.size();
    }
    for (const Cable& c : o.cables) {
        j["cables"].push_back({r3(c.ax), r3(c.ay), r3(c.az), r3(c.bx), r3(c.by), r3(c.bz), r3(c.sag), r3(c.radius)});
    }
    for (const Person& p : o.people) {
        j["people"].push_back({r3(p.x), r3(p.y), r3(p.z), r3(p.yaw), p.action, p.seed});
        if (!p.race.empty()) {
            j["people"].back().push_back(p.race);
        }
    }
    for (const Light& l : o.lights) {
        j["lights"].push_back({r3(l.x), r3(l.y), r3(l.z), l.kelvin, l.watts, l.kind});
    }
    j["base"] = o.base;
    for (const Links::Line& l : links.lines) {
        json pts = json::array();
        for (std::size_t i = 0; i < l.points.size(); ++i) {
            pts.push_back({r3(l.points[i].x), r3(l.points[i].y), r3(l.z[i])});
        }
        j["rails"].push_back(std::move(pts));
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
    for (const Lot& l : o.lots) {
        j["lots"].push_back({{"x", r3(l.x)}, {"y", r3(l.y)}, {"yaw", r3(l.yaw)}, {"w", l.w}, {"d", l.d}, {"storeys", l.storeys},
                             {"id", l.id}, {"street", l.street}, {"kind", static_cast<int>(l.kind)}, {"finish", l.finish}, {"building", l.building}, {"walk", l.walk},
                             {"kept", static_cast<int>(l.story.kept)}, {"cause", static_cast<int>(l.story.cause)}, {"wear", r3(l.story.wear)}, {"tone", r3(l.story.tone)}, {"wealth", r3(l.story.wealth)}, {"age", r3(l.story.age)}, {"enclosed", l.story.enclosed}});
    }
    for (const Block& b : o.blocks) {
        j["blocks"].push_back({{"id", b.id}, {"x", r3(b.x)}, {"y", r3(b.y)}, {"yaw", r3(b.yaw)}, {"w", r3(b.w)}, {"d", r3(b.d)}, {"kept", static_cast<int>(b.story.kept)}, {"wear", r3(b.story.wear)}, {"wealth", r3(b.story.wealth)}});
    }
    for (const Room& r : o.rooms) {
        j["rooms"].push_back({{"trade", r.trade}, {"style", r.style}, {"house", r.house}, {"x", r3(r.x)}, {"y", r3(r.y)}, {"yaw", r3(r.yaw)}, {"w", r3(r.w)}, {"d", r3(r.d)}, {"h", r3(r.h)}, {"doorX", r3(r.doorX)}, {"front", r3(r.front)}, {"split", r3(r.split)}});
    }
    j["closedRoutes"] = o.closedRoutes;
    if (o.slaveMarket.built) {
        const Lot& y = o.slaveMarket.lot;
        j["slaveMarket"] = {{"x", y.x}, {"y", y.y}, {"yaw", y.yaw}, {"w", y.w}, {"d", y.d}, {"street", y.street}};
    }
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
