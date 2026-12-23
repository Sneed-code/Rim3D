// The cloth rule without Unreal (docs/design/cloth.md):
//   cloth --stats [hang] [substeps]    simulates every hang, prints stretch, lean and cost, and fails when something is off
//   cloth --film <out.bin> [hang]      the far films as the game keeps them (three floats a point)
//   cloth --scene <scene.json> <film.bin> <out.bin>
//                                      poses of pieces and worn cloth over time, for tools/cloth/film.py

#include "ColonySim/ClothMotion.h"
#include "ColonySim/ClothVec.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include "../../Source/ColonySim/Private/ProcgenJson.h"

using namespace colony::cloth;

namespace {

using ToolJson = nlohmann::json;

Vec toolVec(const ToolJson& a) { return {a[0].get<float>(), a[1].get<float>(), a[2].get<float>()}; }

void toolSpread(int count, const std::function<void(int)>& work) {
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([t, count, &work] {
            for (int n = t; n < count; n += 4) {
                work(n);
            }
        });
    }
    for (std::thread& t : threads) {
        t.join();
    }
}

// The weather and the pieces of a scene file, run as the game does: the film for all, the nearest `live` pieces simulated.
// Writes for every frame every piece's points in its own frame, then every worn piece's in the world.
int runScene(const Rules& rules, const MotionShape& shape, const char* sceneFile, const char* filmFile, const char* outFile) {
    std::ifstream sceneIn(sceneFile, std::ios::binary), filmIn(filmFile, std::ios::binary);
    std::ostringstream text;
    text << sceneIn.rdbuf();
    const ToolJson scene = ToolJson::parse(text.str(), nullptr, false);
    if (!scene.is_object()) {
        std::printf("%s: not a scene\n", sceneFile);
        return 1;
    }
    Motion motion;
    motion.shape = shape;
    motion.hangs = static_cast<int>(rules.hangs.size());
    motion.film.resize(static_cast<size_t>(motion.width()) * static_cast<size_t>(motion.height()));
    filmIn.read(reinterpret_cast<char*>(motion.film.data()), static_cast<std::streamsize>(motion.film.size() * sizeof(Vec)));
    if (!filmIn) {
        std::printf("%s: too short, make it anew with --film\n", filmFile);
        return 1;
    }
    const float fps = scene.value("fps", 24.0f);
    const int frames = scene.value("frames", 24), before = scene.value("before", 0), substeps = scene.value("substeps", 10);
    std::vector<Live::Want> wants;
    for (const ToolJson& one : scene["pieces"]) {
        Live::Want want;
        want.key = wants.size() + 1;
        want.piece.hang = rules.hang(one["hang"].get<std::string>());
        if (want.piece.hang < 0) {
            std::printf("no hang %s\n", one["hang"].get<std::string>().c_str());
            return 1;
        }
        const Hang& hang = rules.hangs[static_cast<size_t>(want.piece.hang)];
        want.piece.width = one.value("width", hang.width);
        want.piece.height = one.value("height", hang.height);
        want.piece.scale = one.value("scale", 1.0f);
        want.piece.yaw = one.value("yaw", 0.0f);
        want.piece.seed = one.value("seed", 0.0f);
        want.piece.outdoors = one.value("outdoors", true);
        want.piece.pivot = toolVec(one["pivot"]);
        wants.push_back(want);
    }
    std::vector<Capsule> bodies;
    for (const ToolJson& one : scene["bodies"]) {
        bodies.push_back({toolVec(one["a"]), toolVec(one["b"]), one["ra"].get<float>(), one["rb"].get<float>()});
    }
    std::vector<Sheet> worn;
    for (const ToolJson& one : scene["worn"]) {
        std::vector<Vec> points;
        std::vector<float> reach;
        for (const ToolJson& p : one["points"]) {
            points.push_back(toolVec(p));
        }
        for (const ToolJson& r : one["reach"]) {
            reach.push_back(r.get<float>());
        }
        const Fabric* fabric = rules.fabric(one["fabric"].get<std::string>());
        worn.emplace_back();
        worn.back().wear(points, reach, fabric ? *fabric : Fabric{}, one["cols"].get<int>(), one["rows"].get<int>(), one.value("round", false));
    }
    Live live;
    live.start(rules, motion, std::min(scene.value("live", 0), static_cast<int>(wants.size())));
    std::ofstream out(outFile, std::ios::binary);
    Weather weather;
    const ToolJson& wind = scene["wind"];  // [seconds, strength, wet] in order
    const float turn = scene.value("windYaw", 0.0f);
    weather.dirX = std::cos(turn);
    weather.dirY = std::sin(turn);
    double spent = 0.0;
    for (int f = -before; f < frames; ++f) {
        const float t = static_cast<float>(f) / fps;
        for (size_t k = 0; k + 1 < wind.size() || k == 0; ++k) {
            const ToolJson& a = wind[k];
            const ToolJson& b = wind[std::min(k + 1, wind.size() - 1)];
            const float t0 = a[0].get<float>(), t1 = b[0].get<float>();
            if (k == 0 || t >= t0) {
                const float s = t1 > t0 ? std::clamp((t - t0) / (t1 - t0), 0.0f, 1.0f) : 1.0f;
                weather.strength = a[1].get<float>() + (b[1].get<float>() - a[1].get<float>()) * s;
                weather.wet = a[2].get<float>() + (b[2].get<float>() - a[2].get<float>()) * s;
            }
        }
        weather.clock = t + 100.0f;
        // As UWindSubsystem: the gusts roll on faster in a stronger wind.
        weather.gustPhase += weather.strength * kWindMetres * weather.gustWave / fps;
        const auto start = std::chrono::steady_clock::now();
        live.update(wants, bodies, weather, 1.0f / fps, substeps, toolSpread);
        Shapes shapes;
        shapes.capsules = bodies;
        toolSpread(static_cast<int>(worn.size()), [&](int n) {
            Sheet& sheet = worn[static_cast<size_t>(n)];
            const Vec at = sheet.points()[0];
            Wind air;
            const float speed = weather.strength * (1.0f + weather.gustShare * gustAt(weather, at.x, at.y)) * kWindMetres;
            air.velocity = {speed * weather.dirX, speed * weather.dirY, 0.0f};
            for (int k = 0; k < 3; ++k) {
                sheet.step(1.0f / (3.0f * fps), t + static_cast<float>(k) / (3.0f * fps), air, shapes, weather.wet, substeps);
            }
        });
        spent += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (f < 0) {
            continue;
        }
        std::vector<Vec> all;
        for (const Live::Want& want : wants) {
            const Piece& piece = want.piece;
            Sheet flat;
            Hang hang = rules.hangs[static_cast<size_t>(piece.hang)];
            hang.drop *= piece.height / hang.height;
            hang.width = piece.width;
            hang.height = piece.height;
            flat.hang(hang, *rules.fabric(hang.fabric), shape.cols, shape.rows, 1U);
            const Live::Slot* near = nullptr;
            for (const Live::Slot& slot : live.slots()) {
                near = slot.key == want.key ? &slot : near;
            }
            for (int j = 0; j < shape.rows; ++j) {
                for (int i = 0; i < shape.cols; ++i) {
                    const size_t n = static_cast<size_t>(j * shape.cols + i);
                    Vec off = pose(rules, motion, piece, weather, static_cast<float>(i) / static_cast<float>(shape.cols - 1),
                                   static_cast<float>(j) / static_cast<float>(shape.rows - 1));
                    if (near) {
                        off = mix(off, near->off[n], near->share);
                    }
                    all.push_back(flat.flat()[n] + off);
                }
            }
        }
        for (const Sheet& sheet : worn) {
            all.insert(all.end(), sheet.points().begin(), sheet.points().end());
        }
        out.write(reinterpret_cast<const char*>(all.data()), static_cast<std::streamsize>(all.size() * sizeof(Vec)));
    }
    std::printf("%d frames, %zu pieces, %zu worn, %.2f ms a frame on 4 threads\n", frames, wants.size(), worn.size(), spent / static_cast<double>(frames + before));
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::ifstream in(COLONY_DATA_DIR "/defs/Rules/ClothRules.json", std::ios::binary);
    std::ostringstream all;
    all << in.rdbuf();
    Rules rules;
    MotionShape shape;
    std::string error;
    if (!readRules(all.str(), rules, error) || !readMotionShape(all.str(), shape)) {
        std::printf("ClothRules.json: %s\n", error.c_str());
        return 1;
    }
    const std::string what = argc > 1 ? argv[1] : "--stats";
    if (what == "--scene" && argc > 4) {
        return runScene(rules, shape, argv[2], argv[3], argv[4]);
    }
    if (what == "--film" && argc > 2) {
        const Motion motion = makeMotion(rules, shape, argc > 3 ? rules.hang(argv[3]) : -1);
        std::ofstream out(argv[2], std::ios::binary);
        out.write(reinterpret_cast<const char*>(motion.film.data()), static_cast<std::streamsize>(motion.film.size() * sizeof(Vec)));
        std::printf("%d x %d, %d hangs, %d strengths, %d frames of %d x %d\n", motion.width(), motion.height(), motion.hangs,
                    static_cast<int>(shape.strengths.size()), shape.frames, shape.cols, shape.rows);
        return 0;
    }
    const int substeps = argc > 3 ? std::atoi(argv[3]) : 20;
    int wrong = 0;
    for (const Hang& hang : rules.hangs) {
        if (argc > 2 && hang.name != argv[2]) {
            continue;
        }
        const Fabric& fabric = *rules.fabric(hang.fabric);
        for (const float strength : shape.strengths) {
            Sheet sheet;
            sheet.hang(hang, fabric, shape.cols, shape.rows, 7U);
            Wind wind;
            wind.velocity = filmWind(hang, strength);
            const auto start = std::chrono::steady_clock::now();
            float worst = 1.0f, peak = 1.0f, moved = 0.0f;
            std::vector<Vec> before;
            const int frames = 360;
            for (int k = 0; k < frames; ++k) {
                if (k == 120 && hang.tie != 0.0f) {
                    sheet.tie(hang.tie);
                }
                before = sheet.points();
                Wind now = wind;
                now.velocity = wind.velocity * (k < 120 ? 0.05f : 1.0f);
                sheet.step(1.0f / 60.0f, static_cast<float>(k) / 60.0f, now, {}, 0.0f, substeps);
                if (k > 180) {
                    worst = std::max(worst, sheet.worstStretch(0.98f));
                    peak = std::max(peak, sheet.worstStretch());
                    for (size_t n = 0; n < before.size(); ++n) {
                        moved += distance(before[n], sheet.points()[n]) * 60.0f / static_cast<float>(before.size() * 179U);
                    }
                }
            }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / frames;
            const Vec low = sheet.points()[static_cast<size_t>((shape.rows - 1) * shape.cols + shape.cols / 2)];
            const std::vector<float> pulls = sheet.strain();
            const float pull = *std::max_element(pulls.begin(), pulls.end());
            const bool bad = worst > 1.1f || peak > 1.5f || !(length(low) < 10.0f);
            wrong += bad ? 1 : 0;
            std::printf("%-11s %.2f  stretch %.3f (one thread %.2f)  moves %.2f m/s  low middle (%.2f %.2f %.2f)  pull %.0f N/m  %.2f ms a frame%s\n", hang.name.c_str(), static_cast<double>(strength),
                        static_cast<double>(worst), static_cast<double>(peak), static_cast<double>(moved), static_cast<double>(low.x), static_cast<double>(low.y), static_cast<double>(low.z), static_cast<double>(pull), ms,
                        bad ? "  WRONG" : "");
        }
    }
    return wrong ? 1 : 0;
}
