// Clothes and torn cloth without Unreal, for tools/cloth/people.py:
//   cloth --people <scene.json> <out.bin>   dressed people as they move, are shot at and blown on: every garment's points, frame by frame
//   cloth --torn <scene.json> <out.bin>     what is left on a torn piece as it falls and settles
//   cloth --damage <scene.json> <out.bin>   a garment's picture with its holes, cuts, burns and wear, by ClothDamage.hlsl itself

#include "ColonySim/ClothDamageSum.h"
#include "ColonySim/ClothTorn.h"
#include "ColonySim/ClothVec.h"
#include "ColonySim/ClothWorn.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include "../../Source/ColonySim/Private/ProcgenJson.h"

using namespace colony::cloth;

int runWornTool(const std::string& what, const Rules& rules, const char* sceneFile, const char* outFile);

namespace {

using PeopleJson = nlohmann::json;

Vec peopleVec(const PeopleJson& a) { return {a[0].get<float>(), a[1].get<float>(), a[2].get<float>()}; }
template <typename T>
std::vector<T> peopleFile(const std::string& file) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    std::vector<T> out(in ? static_cast<size_t>(in.tellg()) / sizeof(T) : 0U);
    in.seekg(0);
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size() * sizeof(T)));
    return out;
}

WornBody peopleBody(const PeopleJson& one) {
    WornBody body;
    body.hips = one["hips"].get<float>();
    body.front = peopleVec(one["front"]);
    for (size_t k = 0; k < 4; ++k) {
        body.limbs[k] = {peopleVec(one["limbs"][k][0]), peopleVec(one["limbs"][k][1])};
    }
    for (const PeopleJson& part : one["part"]) {
        body.part.push_back(static_cast<int8_t>(part.get<int>()));
    }
    return body;
}

// A garment's points: place, four bones, four weights.
std::vector<WornPoint> peoplePoints(const std::string& file) {
    const std::vector<float> all = peopleFile<float>(file);
    std::vector<WornPoint> out(all.size() / 11U);
    for (size_t n = 0; n < out.size(); ++n) {
        const float* from = &all[n * 11U];
        out[n].at = {from[0], from[1], from[2]};
        for (int k = 0; k < 4; ++k) {
            out[n].bones[k] = static_cast<int>(from[3 + k]);
            out[n].weights[k] = from[7 + k];
        }
    }
    return out;
}

WornRule peopleRule(const std::string& name) {
    std::ifstream in(COLONY_DATA_DIR "/../assets/cloth_pieces.json", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    std::vector<WornRule> list;
    std::string error;
    readWornRules(text.str(), list, error);
    const WornRule* rule = wornRuleFor(list, name);
    WornRule fitted;
    fitted.fitted = true;
    return rule ? *rule : fitted;
}

int runPeople(const Rules& rules, const PeopleJson& scene, std::ofstream& out) {
    struct Garment {
        std::vector<WornPoint> points;
        std::vector<Vec> watch;  // the places asked for
        std::vector<WornShell> shells;
        int covers = 0;
        WornCloth cloth;
        size_t person = 0;
    };
    struct Person {
        std::vector<float> bones, tubes;
        size_t many = 0, limbs = 0;
        std::vector<WornBone> now;
    };
    const int frames = scene["frames"].get<int>();
    const float fps = scene["fps"].get<float>();
    std::vector<Person> people;
    std::vector<Garment> garments;
    for (const PeopleJson& one : scene["people"]) {
        Person person;
        person.bones = peopleFile<float>(one["bones"].get<std::string>());
        person.tubes = peopleFile<float>(one["tubes"].get<std::string>());
        person.many = person.bones.size() / 12U / static_cast<size_t>(frames);
        person.limbs = person.tubes.size() / 8U / static_cast<size_t>(frames);
        const WornBody body = peopleBody(one["body"]);
        for (const PeopleJson& worn : one["garments"]) {
            Garment garment;
            garment.points = peoplePoints(worn["points"].get<std::string>());
            const WornRule rule = peopleRule(worn["name"].get<std::string>());
            const char* made = fabricOfTear(worn.value("tear", 1));
            const std::vector<float> watch = peopleFile<float>(worn["watch"].get<std::string>());
            for (size_t n = 0; n + 2 < watch.size(); n += 3) {
                garment.watch.push_back({watch[n], watch[n + 1], watch[n + 2]});
            }
            garment.covers = wornCovers(garment.points, body);
            garment.shells = WornShell::dress(garment.points, rule, body, 24, 32);
            garment.person = people.size();
            size_t points = 0;
            for (const WornShell& shell : garment.shells) {
                points += shell.points.size();
            }
            std::printf("%s: %zu shells, %zu points of cloth, of %s\n", worn["name"].get<std::string>().c_str(), garment.shells.size(), points, rule.fabric.empty() ? made : rule.fabric.c_str());
            garments.push_back(std::move(garment));
        }
        people.push_back(std::move(person));
    }
    // (Started once they no longer move in the list.)
    size_t next = 0;
    for (const PeopleJson& one : scene["people"]) {
        for (const PeopleJson& worn : one["garments"]) {
            const WornRule rule = peopleRule(worn["name"].get<std::string>());
            const char* made = fabricOfTear(worn.value("tear", 1));
            const Fabric* fabric = rules.fabric(worn.contains("fabric") ? worn["fabric"].get<std::string>() : rule.fabric.empty() ? made : rule.fabric);
            // (Listed from the skin outward.)
            int under = 0;
            for (size_t n = next + 1; n < garments.size(); ++n) {
                under |= garments[n].person == garments[next].person ? garments[n].covers : 0;
            }
            garments[next].cloth.start(&garments[next].shells, fabric ? *fabric : Fabric{}, under);
            ++next;
        }
    }
    const auto place = [&](Person& person, int frame) {
        person.now.resize(person.many);
        for (size_t b = 0; b < person.many; ++b) {
            const float* m = &person.bones[(static_cast<size_t>(frame) * person.many + b) * 12U];
            person.now[b] = {{m[0], m[1], m[2]}, {m[3], m[4], m[5]}, {m[6], m[7], m[8]}, {m[9], m[10], m[11]}};
        }
    };
    const auto tubesOf = [&](const Person& person, int frame, float less) {
        std::vector<Capsule> all;
        for (size_t n = 0; n < person.limbs; ++n) {
            const float* t = &person.tubes[(static_cast<size_t>(frame) * person.limbs + n) * 8U];
            all.push_back({{t[0], t[1], t[2]}, {t[3], t[4], t[5]}, t[6] * less, t[7] * less});
        }
        return all;
    };
    const Vec blows = scene.contains("wind") ? peopleVec(scene["wind"]) : Vec{};
    const int before = scene.value("before", 60);
    const Plane ground{{0.0f, 0.0f, 1.0f}, scene.value("ground", 0.0f)};
    double spent = 0.0, dearest = 0.0;
    int asleep = 0;
    for (int f = -before; f < frames; ++f) {
        const int at = std::max(f, 0);
        for (Person& person : people) {
            place(person, at);
        }
        Wind wind;
        wind.velocity = blows;
        for (const PeopleJson& gust : scene.value("gusts", PeopleJson::array())) {
            const float t = static_cast<float>(f - gust["frame"].get<int>()) / fps, lasts = gust["lasts"].get<float>();
            if (t >= 0.0f && t < lasts) {
                const float share = (1.0f - t / lasts) * (1.0f - t / lasts);
                wind.gusts.push_back({peopleVec(gust["at"]), peopleVec(gust["along"]) * share, gust["out"].get<float>() * share, gust["radius"].get<float>()});
            }
        }
        for (const PeopleJson& knock : scene.value("knocks", PeopleJson::array())) {
            if (knock["frame"].get<int>() == f) {
                for (Garment& garment : garments) {
                    garment.cloth.knock(peopleVec(knock["at"]), peopleVec(knock["speed"]), knock["radius"].get<float>());
                }
            }
        }
        const auto start = std::chrono::steady_clock::now();
        for (Garment& garment : garments) {
            std::vector<Capsule> others;
            for (size_t p = 0; p < people.size(); ++p) {
                if (p != garment.person) {
                    const std::vector<Capsule> more = tubesOf(people[p], at, 1.0f);
                    others.insert(others.end(), more.begin(), more.end());
                }
            }
            garment.cloth.step(people[garment.person].now, wind, tubesOf(people[garment.person], at, 0.92f), others, 0.0f, 1.0f / fps, 10.0f + static_cast<float>(f) / fps, scene.value("coarse", false),
                               scene.contains("ground") ? &ground : nullptr);
            asleep += garment.cloth.asleep() ? 1 : 0;
        }
        const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        spent += took;
        dearest = std::max(dearest, took);
        if (f < 0) {
            continue;
        }
        for (const Garment& garment : garments) {
            std::vector<Vec> moves(garment.watch.size());
            for (size_t n = 0; n < moves.size(); ++n) {
                moves[n] = garment.cloth.moveOf(garment.watch[n]);
            }
            out.write(reinterpret_cast<const char*>(moves.data()), static_cast<std::streamsize>(moves.size() * sizeof(Vec)));
            // And how high its wrinkles stand on the same points: the material's own sum.
            std::vector<float> high(moves.size(), 0.0f);
            for (size_t n = 0; n < high.size(); ++n) {
                float u = 0.0f, v = 0.0f;
                const int k = wornShellAt(garment.shells, garment.watch[n], u, v);
                if (k >= 0) {
                    const WornShell& shell = garment.shells[static_cast<size_t>(k)];
                    const Vec pushed = wornAt(shell, garment.cloth.pushed(k), u, v);
                    const float round = 5.0f * shell.widest, down = v * (shell.top - shell.bottom);
                    const auto fold = [&](float x) { return damagesum::ClothFoldHeight(x, down, pushed.x, pushed.y, pushed.z, garment.cloth.wave()); };
                    const float seam = std::clamp(u / 0.12f, 0.0f, 1.0f);
                    high[n] = seam < 1.0f ? damagesum::lerp(fold((u + 1.0f) * round), fold(u * round), seam) : fold(u * round);
                }
            }
            out.write(reinterpret_cast<const char*>(high.data()), static_cast<std::streamsize>(high.size() * sizeof(float)));
        }
    }
    std::printf("%d frames of 1/%.0f s: %.2f ms each on one core for %zu garments, at most %.2f; asleep %d times\n", frames + before, static_cast<double>(fps), spent / (frames + before),
                garments.size(), dearest, asleep);
    return 0;
}

int runTorn(const Rules& rules, const PeopleJson& scene, std::ofstream& out) {
    // Each piece: its points, its way to the world frame by frame (three axes, a place), all in metres.
    const int frames = scene["frames"].get<int>();
    const float fps = scene["fps"].get<float>();
    double spent = 0.0;
    for (const PeopleJson& one : scene["pieces"]) {
        const auto points = [&one](const char* name) {
            const std::vector<float> all = peopleFile<float>(one[name].get<std::string>());
            std::vector<Vec> made(all.size() / 3U);
            for (size_t n = 0; n < made.size(); ++n) {
                made[n] = {all[n * 3U], all[n * 3U + 1U], all[n * 3U + 2U]};
            }
            return made;
        };
        TornCloth::Start start;
        start.cloth = points("cloth");
        start.body = points("body");
        start.edge = points("edge");
        start.up = peopleVec(one["up"]);
        start.front = peopleVec(one["front"]);
        start.fabric = *rules.fabric(one["fabric"].get<std::string>());
        start.scale = one.value("scale", 1.0f);
        start.seed = one.value("seed", 1U);
        const std::vector<Vec> moved = points("follow");
        const std::vector<float> way = peopleFile<float>(one["way"].get<std::string>());
        TornCloth cloth;
        if (!cloth.start(start)) {
            std::printf("too little cloth\n");
        }
        Vec was, speed;
        int still = -1;
        for (int f = 0; f < frames; ++f) {
            const float* m = &way[static_cast<size_t>(f) * 12U];
            const Vec x{m[0], m[1], m[2]}, y{m[3], m[4], m[5]}, z{m[6], m[7], m[8]}, at{m[9], m[10], m[11]};
            const auto into = [&](const Vec& v) { return Vec{dot(v, x), dot(v, y), dot(v, z)}; };
            const Vec now = f > 0 ? (at - was) * fps : Vec{};
            const Vec quicker = f > 1 ? (now - speed) * fps : Vec{};
            const float hard = length(quicker);
            const Vec felt = quicker * (hard > 40.0f ? 40.0f / hard : 1.0f);
            speed = now;
            was = at;
            const Plane ground{into({0.0f, 0.0f, 1.0f}), scene.value("ground", 0.0f) - at.z};
            const auto begun = std::chrono::steady_clock::now();
            if (!cloth.still()) {
                cloth.step(1.0f / fps, static_cast<float>(f) / fps, into(Vec{0.0f, 0.0f, -9.81f} - felt), into(now * -1.0f), &ground, 0.3f);
            } else if (still < 0) {
                still = f;
            }
            spent += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count();
            cloth.finish();
            for (const Vec& p : moved) {
                const Vec to = p + cloth.moveOf(p);
                out.write(reinterpret_cast<const char*>(&to), sizeof(Vec));
            }
        }
        std::printf("a piece of %zu points: still after %d of %d frames\n", start.cloth.size(), still, frames);
    }
    std::printf("%.2f ms a frame for all\n", spent / frames);
    return 0;
}

int runDamage(const PeopleJson& scene, std::ofstream& out) {
    // `rest` three floats a pixel (the unworn place, metres; x above 900: nothing), `base` three floats, linear.
    const std::vector<float> rest = peopleFile<float>(scene["rest"].get<std::string>()), base = peopleFile<float>(scene["base"].get<std::string>());
    const std::vector<WornPoint> points = peoplePoints(scene["points"].get<std::string>());
    WornDamage damage;
    damage.wear = scene.value("wear", 0.0f);
    damage.seed = scene.value("seed", 1U);
    for (const PeopleJson& one : scene["marks"]) {  // kind, place, size, seed, then perhaps where
        damage.marks.push_back({static_cast<colony::ClothMarkKind>(one[0].get<int>()), static_cast<colony::ClothPlace>(one[1].get<int>()), static_cast<uint8_t>(one[2].get<int>()),
                                static_cast<uint16_t>(one[3].get<int>())});
        damage.spots.push_back(one.size() > 6 ? Vec{one[4].get<float>(), one[5].get<float>(), one[6].get<float>()} : Vec{});
    }
    const std::vector<float> texels = damageTexels(points, peopleBody(scene["body"]), damage);
    const float kind = static_cast<float>(scene.value("tear", 1) - 1), pixel = scene.value("pixel", 0.0005f);
    std::vector<float> made(base.size());
    std::vector<std::thread> threads;
    for (size_t t = 0; t < 4; ++t) {
        threads.emplace_back([&, t] {
            damagesum::tearsRow() = &texels;
            for (size_t n = t; n * 3U + 2U < base.size(); n += 4) {
                const float *p = &rest[n * 3U], *c = &base[n * 3U];
                damagesum::float3 colour{c[0], c[1], c[2]};
                if (p[0] < 900.0f) {
                    colour = damagesum::ClothDamageAt(0, {p[0], p[1], p[2]}, colour, kind, pixel).Colour;
                }
                made[n * 3U] = colour.x;
                made[n * 3U + 1U] = colour.y;
                made[n * 3U + 2U] = colour.z;
            }
        });
    }
    for (std::thread& t : threads) {
        t.join();
    }
    out.write(reinterpret_cast<const char*>(made.data()), static_cast<std::streamsize>(made.size() * sizeof(float)));
    for (size_t m = 0; m < static_cast<size_t>(kDamageMarks); ++m) {
        if (texels[m * 8U + 3U] > 0.0f) {
            std::printf("mark %zu: at (%.2f %.2f %.2f), %.3f m, kind %.0f\n", m, static_cast<double>(texels[m * 8U]), static_cast<double>(texels[m * 8U + 1U]), static_cast<double>(texels[m * 8U + 2U]),
                        static_cast<double>(texels[m * 8U + 3U]), std::floor(static_cast<double>(texels[m * 8U + 7U]) / 16.0));
        }
    }
    return 0;
}

}  // namespace

int runWornTool(const std::string& what, const Rules& rules, const char* sceneFile, const char* outFile) {
    std::ifstream in(sceneFile, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    const PeopleJson scene = PeopleJson::parse(text.str(), nullptr, false);
    if (!scene.is_object()) {
        std::printf("%s: not a scene\n", sceneFile);
        return 1;
    }
    std::ofstream out(outFile, std::ios::binary);
    return what == "--people" ? runPeople(rules, scene, out) : what == "--torn" ? runTorn(rules, scene, out) : runDamage(scene, out);
}
