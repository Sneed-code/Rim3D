// Runs the game's own rule for loose things (ColonySim/Loose.h) over a little script and writes where everything is in each
// frame, for film.py to draw. film.py writes the script; see docs/design/loose-things.md "The film".
//   film_sim <data dir> <script> <out>
// Script, one a line:
//   shape <name> <points> <triangles>   then that many "x y z" and "a b c" lines (metres, the model's own space)
//   take <name> <seconds> <fps>         a new, empty world
//   put <name> <shape> <kind> <kg or 0> x y z  qx qy qz qw
//   fling <name> <t> vx vy vz  sx sy sz
//   knock <name> <t> nx ny nz  x y z     newton seconds at a point, from the thing's middle
//   shot <t> ax ay az  bx by bz <damage>
//   blast <t> x y z <metres>
//   push <t0> <t1> x y z  vx vy vz <facing> <half> <wide> <high> <kg> <newtons>     a moving foot, wheel or bumper
//   bones <name> <count> [most]         a skeleton instead of a shape, of no more parts than `most`: for each bone "name parent x y z points" and its skin
//   posed <name>                        how that skeleton stands when it is put: for each bone "x y z  qx qy qz qw", what moves its skin there
//                                       (bones whose names say "drape" are cloth: they hang on it, class Drape)
//   slack <shape> <count>               what hangs limp on it: lines "name bone x y z  mx my mz points" (the shape's name, the bone's number, its tip, where that goes), then its points the same way
//   car <kg> <half> <wide> <under> <high> <wheel radius> <wheel half width> <wheels> then "x y" for each
//   drive <t0> <t1> <x> <y> <speed>     where the take's car is, along +x
// Out: "name frame at turn swell flop still", for a thing with joints one line a part ("name.2"), "car frame x y rise pitch roll lifts",
// "hung name frame" and how far on each of its slack shapes is, in their order,
// "worn frame bone at turn still" for each bone of cloth.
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
    std::vector<Hangs> hangs;
    std::vector<std::shared_ptr<Drape>> drapes;  // what each wears, or null
    std::vector<Happening> happenings;
    std::vector<Mover> movers;
    struct Drive {
        float from = 0.0f, to = 0.0f, x = 0.0f, y = 0.0f, speed = 0.0f;
    };
    std::vector<Drive> drives;
    Ride ride;
    float half = 0.0f, wide = 0.0f, under = 0.0f, high = 0.0f, radius = 0.4f, tyre = 0.1f;
};

void run(LooseWorld& world, Take& take, std::ostream& out) {
    constexpr int kSub = 4;  // the feet and the bumper move smoothly between frames
    float carX = 0.0f, carY = 0.0f;
    std::vector<float> lifts;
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
            for (const Take::Drive& d : take.drives) {
                if (t < d.from || t >= d.to) continue;
                carX = d.x + d.speed * (t - d.from);
                carY = d.y;
                Pusher body;
                body.at = {carX, carY, take.under + take.ride.rise};
                body.speed = {d.speed, 0.0f, 0.0f};
                body.half = take.half;
                body.wide = take.wide;
                body.high = take.high;
                body.kg = take.ride.kg;
                body.force = take.ride.kg * 9.8f;
                pushers.push_back(body);
                const float each = take.ride.kg / static_cast<float>(take.ride.legs.size());
                for (size_t i = 0; i < take.ride.legs.size(); ++i) {
                    Pusher w;
                    w.at = {carX + take.ride.legs[i].x, carY + take.ride.legs[i].y, 0.0f};
                    w.speed = body.speed;
                    w.half = take.radius;
                    w.wide = take.tyre;
                    w.high = take.radius * 2.0f;
                    w.kg = each;
                    w.force = each * 9.8f * 3.0f;
                    w.wheel = true;
                    w.key = i + 1;
                    pushers.push_back(w);
                }
            }
            world.step(1.0f / (take.fps * kSub), pushers);
            for (size_t i = 0; i < take.drapes.size(); ++i) {
                if (!take.drapes[i]) continue;
                std::vector<Pose> parts(static_cast<size_t>(world.parts(take.ids[i])));
                for (size_t part = 0; part < parts.size(); ++part) world.partPose(take.ids[i], static_cast<int>(part), parts[part]);
                take.drapes[i]->step(1.0f / (take.fps * kSub), parts, [&world](float x, float y, float z) { return world.floorAt(x, y, z); });
            }
            lifts.clear();
            for (size_t i = 0; i < take.ride.legs.size(); ++i) lifts.push_back(world.wheelLift(i + 1));
            stepRide(take.ride, lifts, 1.0f / (take.fps * kSub));
        }
        if (!lifts.empty()) {
            out << "car " << frame << " " << carX << " " << carY << " " << take.ride.rise << " " << take.ride.pitch << " " << take.ride.roll;
            for (const float l : lifts) out << " " << l;
            out << "\n";
        }
        for (size_t i = 0; i < take.ids.size(); ++i) {
            if (!take.hangs[i].of.empty()) {
                out << "hung " << take.names[i] << " " << frame;
                for (const auto& of : take.hangs[i].of) {
                    float on = 0.0f;
                    if (of[0] >= 0) world.hung(take.ids[i], static_cast<size_t>(of[0]), static_cast<size_t>(of[1]), on);
                    out << " " << on;
                }
                out << "\n";
            }
            if (i < take.drapes.size() && take.drapes[i]) {
                for (size_t bone = 0; bone < 1000; ++bone) {
                    const Pose* p = take.drapes[i]->bone(bone);
                    if (p == nullptr) continue;
                    out << "worn " << frame << " " << bone << " " << p->at.x << " " << p->at.y << " " << p->at.z << " " << p->turned.x << " " << p->turned.y << " " << p->turned.z
                        << " " << p->turned.w << " " << (take.drapes[i]->still() ? 1 : 0) << "\n";
                }
            }
            Pose p;
            const int parts = world.parts(take.ids[i]);
            for (int part = 0; part < parts; ++part) {
                world.partPose(take.ids[i], part, p);
                out << take.names[i];
                if (parts > 1) out << "." << part;
                out << " " << frame << " " << p.at.x << " " << p.at.y << " " << p.at.z << " " << p.turned.x << " " << p.turned.y << " " << p.turned.z << " "
                << p.turned.w << " " << p.swell.x << " " << p.swell.y << " " << p.swell.z << " " << p.flop.x << " " << p.flop.y << " " << p.flop.z << " "
                << (world.still(take.ids[i]) ? 1 : 0) << "\n";
            }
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
    std::map<std::string, Limbs> skeletons;
    std::map<std::string, std::vector<Pose>> stands;
    std::map<std::string, std::vector<Bone>> made;       // the skeletons as they were made...
    std::map<std::string, std::vector<Pose>> drawn;      // ...and how each bone stands
    std::map<std::string, std::vector<ShapeMove>> slack;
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
        } else if (word == "bones") {
            std::string name;
            size_t count = 0;
            int most = 18;
            s >> name >> count;
            if (!(s >> most)) most = 18;
            std::vector<Bone> bones(count);
            for (Bone& b : bones) {
                size_t points = 0;
                in >> b.name >> b.parent >> b.at.x >> b.at.y >> b.at.z >> points;
                b.skin.resize(points);
                for (V3& v : b.skin) in >> v.x >> v.y >> v.z;
            }
            std::getline(in, line);
            const Limbs limbs = readLimbs(bones, rules, most);
            std::printf("%s partOf", name.c_str());
            for (const int part : limbs.partOf) std::printf(" %d", part);
            std::printf("\n");
            for (size_t i = 0; i < limbs.parts.size(); ++i) {
                const Joint& j = limbs.parts[i].joint;
                std::string of;
                for (size_t b = 0; b < count; ++b) of += limbs.partOf[b] == static_cast<int>(i) ? " " + bones[b].name : "";
                std::printf("  part %zu on %d: axis %.2f %.2f %.2f, %.0f to %.0f degrees, leans %.0f:%s\n", i, j.parent, static_cast<double>(j.axis.x), static_cast<double>(j.axis.y), static_cast<double>(j.axis.z), static_cast<double>(j.low * 57.3f), static_cast<double>(j.high * 57.3f), static_cast<double>(j.swing * 57.3f), of.c_str());
            }
            skeletons[name] = limbs;
            made[name] = bones;
            stands.erase(name);
            drawn.erase(name);
        } else if (word == "posed") {
            std::string name;
            s >> name;
            const Limbs& limbs = skeletons[name];
            std::vector<Pose> bones(limbs.partOf.size());
            for (Pose& p : bones) in >> p.at.x >> p.at.y >> p.at.z >> p.turned.x >> p.turned.y >> p.turned.z >> p.turned.w;
            std::getline(in, line);
            drawn[name] = bones;
            // Each part as its first bone.
            std::vector<Pose>& parts = stands[name];
            parts.resize(limbs.parts.size());
            for (size_t b = bones.size(); b-- > 0;) parts[static_cast<size_t>(limbs.partOf[b])] = bones[b];
        } else if (word == "slack") {
            std::string name;
            size_t count = 0;
            s >> name >> count;
            std::vector<ShapeMove>& shapesOf = slack[name];
            shapesOf.resize(count);
            for (ShapeMove& m : shapesOf) {
                size_t bone = 0, points = 0;
                in >> m.name >> bone >> m.tip.x >> m.tip.y >> m.tip.z >> m.moves.x >> m.moves.y >> m.moves.z >> points;
                m.skin.resize(points);
                for (auto& p : m.skin) in >> p[0].x >> p[0].y >> p[0].z >> p[1].x >> p[1].y >> p[1].z;
                m.part = skeletons.count(name) != 0 ? skeletons[name].partOf[bone] : 0;
            }
            if (count > 0) std::getline(in, line);
        } else if (word == "car") {
            size_t wheels = 0;
            s >> take.ride.kg >> take.half >> take.wide >> take.under >> take.high >> take.radius >> take.tyre >> wheels;
            take.ride.legs.resize(wheels);
            for (Ride::Leg& l : take.ride.legs) s >> l.x >> l.y;
        } else if (word == "drive") {
            Take::Drive d;
            s >> d.from >> d.to >> d.x >> d.y >> d.speed;
            take.drives.push_back(d);
        } else if (word == "take") {
            finish();
            take = Take{};
            s >> take.name >> take.seconds >> take.fps;
            world = std::make_unique<LooseWorld>(rules);
        } else if (word == "put" && world) {
            std::string name, shape, kind;
            Lump lump;
            s >> name >> shape >> kind >> lump.kg >> lump.at.x >> lump.at.y >> lump.at.z >> lump.turned.x >> lump.turned.y >> lump.turned.z >> lump.turned.w;
            lump.kind = kindFromName(kind);
            const auto hang = [&](Id id) {
                take.hangs.push_back(slack.count(shape) != 0 ? readHangs(slack[shape], rules) : Hangs{});
                if (!take.hangs.back().hangs.empty()) world->hang(id, take.hangs.back().hangs);
            };
            if (skeletons.count(shape) != 0) {
                take.names.push_back(name);
                take.ids.push_back(world->addJointed(skeletons[shape].parts, lump, stands.count(shape) != 0 ? &stands[shape] : nullptr));
                hang(take.ids.back());
                take.drapes.resize(take.ids.size());
                if (drawn.count(shape) != 0) {
                    auto drape = std::make_shared<Drape>(made[shape], skeletons[shape], drawn[shape]);
                    if (drape->any()) take.drapes.back() = drape;
                }
                continue;
            }
            lump.shape = shapes[shape];
            if (lump.kg <= 0.0f) lump.kg = lump.shape->solid * rules.stuff[static_cast<size_t>(lump.kind)].density;
            std::printf("%s %s: %.1f kg\n", take.name.c_str(), name.c_str(), static_cast<double>(lump.kg));
            take.names.push_back(name);
            take.ids.push_back(world->add(lump));
            hang(take.ids.back());
        } else if (word == "fling") {
            std::string name;
            float t = 0.0f;
            V3 v, spin;
            s >> name >> t >> v.x >> v.y >> v.z >> spin.x >> spin.y >> spin.z;
            Id id = 0;
            for (size_t i = 0; i < take.names.size(); ++i) id = take.names[i] == name ? take.ids[i] : id;
            take.happenings.push_back({t, [id, v, spin](LooseWorld& w) { w.fling(id, v, spin); }});
        } else if (word == "knock") {
            std::string name;
            float t = 0.0f;
            V3 ns, at;
            s >> name >> t >> ns.x >> ns.y >> ns.z >> at.x >> at.y >> at.z;
            Id id = 0;
            for (size_t i = 0; i < take.names.size(); ++i) id = take.names[i] == name ? take.ids[i] : id;
            take.happenings.push_back({t, [id, ns, at](LooseWorld& w) {
                const V3 m = w.middle(id);
                w.knock(id, ns, {m.x + at.x, m.y + at.y, m.z + at.z});
            }});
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
