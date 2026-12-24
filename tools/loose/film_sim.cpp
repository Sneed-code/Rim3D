// Runs the game's own rule for loose things (ColonySim/Loose.h) over a little script and writes where everything is in each
// frame, for film.py to draw. film.py writes the script; see docs/design/loose-things.md "The film".
//   film_sim <data dir> <script> <out>
// Script, one a line:
//   shape <name> <points> <triangles>   then that many "x y z" and "a b c" lines (metres, the model's own space)
//   take <name> <seconds> <fps>         a new, empty world
//   put <name> <shape> <kind> <kg or 0> x y z  qx qy qz qw
//   fling <name> <t> vx vy vz  sx sy sz
//   shot <t> ax ay az  bx by bz <damage>
//   blast <t> x y z <metres>
//   push <t0> <t1> x y z  vx vy vz <facing> <half> <wide> <high> <kg> <newtons>     a moving foot, wheel or bumper
#include "ColonySim/Defs.h"
#include "ColonySim/Loose.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony::loose;

namespace {

struct Happening {
    float at = 0.0f;
    std::function<void(LooseWorld&)> what;
};
struct Mover {
    float from = 0.0f, to = 0.0f;
    Pusher pusher;
};

struct Take {
    std::string name;
    float seconds = 0.0f, fps = 24.0f;
    std::vector<std::string> names;
    std::vector<Id> ids;
    std::vector<Happening> happenings;
    std::vector<Mover> movers;
};

void run(LooseWorld& world, Take& take, std::ostream& out) {
    constexpr int kSub = 4;  // the feet and the bumper move smoothly between frames
    const int frames = static_cast<int>(take.seconds * take.fps);
    std::stable_sort(take.happenings.begin(), take.happenings.end(), [](const Happening& a, const Happening& b) { return a.at < b.at; });
    size_t next = 0;
    out << "take " << take.name << " " << frames << "\n";
    for (int frame = 0; frame < frames; ++frame) {
        for (int sub = 0; sub < kSub; ++sub) {
            const float t = (static_cast<float>(frame) + static_cast<float>(sub) / kSub) / take.fps;
            while (next < take.happenings.size() && take.happenings[next].at <= t) take.happenings[next++].what(world);
            std::vector<Pusher> pushers;
            for (const Mover& m : take.movers) {
                if (t < m.from || t >= m.to) continue;
                Pusher p = m.pusher;
                p.at.x += p.speed.x * (t - m.from);
                p.at.y += p.speed.y * (t - m.from);
                p.at.z += p.speed.z * (t - m.from);
                pushers.push_back(p);
            }
            world.step(1.0f / (take.fps * kSub), pushers);
        }
        for (size_t i = 0; i < take.ids.size(); ++i) {
            Pose p;
            world.pose(take.ids[i], p);
            out << take.names[i] << " " << frame << " " << p.at.x << " " << p.at.y << " " << p.at.z << " " << p.turned.x << " " << p.turned.y << " " << p.turned.z << " "
                << p.turned.w << " " << p.swell.x << " " << p.swell.y << " " << p.swell.z << " " << p.flop.x << " " << p.flop.y << " " << p.flop.z << " "
                << (world.still(take.ids[i]) ? 1 : 0) << "\n";
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) return 1;
    colony::DefDatabase defs;
    std::vector<std::string> errors;
    colony::DefDatabase::loadDirectory(argv[1], defs, errors);
    const Rules rules = readRules(defs);
    std::ifstream in(argv[2]);
    std::ofstream out(argv[3]);
    std::map<std::string, std::shared_ptr<const Shape>> shapes;
    std::unique_ptr<LooseWorld> world;
    Take take;
    std::string line;
    const auto finish = [&] {
        if (world) run(*world, take, out);
    };
    while (std::getline(in, line)) {
        std::istringstream s(line);
        std::string word;
        s >> word;
        if (word == "shape") {
            std::string name;
            size_t points = 0, triangles = 0;
            s >> name >> points >> triangles;
            std::vector<V3> p(points);
            std::vector<uint32_t> t(triangles * 3);
            for (V3& v : p) in >> v.x >> v.y >> v.z;
            for (uint32_t& i : t) in >> i;
            std::getline(in, line);
            auto shape = std::make_shared<const Shape>(makeShape(p.data(), p.size(), t.empty() ? nullptr : t.data(), t.size()));
            std::printf("%s: %zu corners, %.4f m3, centre %.3f %.3f %.3f, reach %.2f\n", name.c_str(), shape->corners.size(), static_cast<double>(shape->volume),
                        static_cast<double>(shape->centre.x), static_cast<double>(shape->centre.y), static_cast<double>(shape->centre.z), static_cast<double>(shape->reach));
            shapes[name] = shape;
        } else if (word == "take") {
            finish();
            take = Take{};
            s >> take.name >> take.seconds >> take.fps;
            world = std::make_unique<LooseWorld>(rules);
        } else if (word == "put" && world) {
            std::string name, shape, kind;
            Lump lump;
            s >> name >> shape >> kind >> lump.kg >> lump.at.x >> lump.at.y >> lump.at.z >> lump.turned.x >> lump.turned.y >> lump.turned.z >> lump.turned.w;
            lump.shape = shapes[shape];
            lump.kind = kindFromName(kind);
            if (lump.kg <= 0.0f) lump.kg = lump.shape->volume * rules.stuff[static_cast<size_t>(lump.kind)].density;
            std::printf("%s %s: %.1f kg\n", take.name.c_str(), name.c_str(), static_cast<double>(lump.kg));
            take.names.push_back(name);
            take.ids.push_back(world->add(lump));
        } else if (word == "fling") {
            std::string name;
            float t = 0.0f;
            V3 v, spin;
            s >> name >> t >> v.x >> v.y >> v.z >> spin.x >> spin.y >> spin.z;
            Id id = 0;
            for (size_t i = 0; i < take.names.size(); ++i) id = take.names[i] == name ? take.ids[i] : id;
            take.happenings.push_back({t, [id, v, spin](LooseWorld& w) { w.fling(id, v, spin); }});
        } else if (word == "shot") {
            float t = 0.0f, damage = 0.0f;
            V3 a, b;
            s >> t >> a.x >> a.y >> a.z >> b.x >> b.y >> b.z >> damage;
            const float ns = std::min(damage * rules.shotNs, rules.shotMaxNs);
            take.happenings.push_back({t, [a, b, ns](LooseWorld& w) { std::printf("shot hit %u\n", w.shot(a, b, ns)); }});
        } else if (word == "blast") {
            float t = 0.0f, metres = 0.0f;
            V3 a;
            s >> t >> a.x >> a.y >> a.z >> metres;
            take.happenings.push_back({t, [a, metres](LooseWorld& w) { std::printf("blast moved %d\n", w.blast(a, metres)); }});
        } else if (word == "push") {
            Mover m;
            Pusher& p = m.pusher;
            s >> m.from >> m.to >> p.at.x >> p.at.y >> p.at.z >> p.speed.x >> p.speed.y >> p.speed.z >> p.facing >> p.half >> p.wide >> p.high >> p.kg >> p.force;
            take.movers.push_back(m);
        }
    }
    finish();
    return 0;
}
