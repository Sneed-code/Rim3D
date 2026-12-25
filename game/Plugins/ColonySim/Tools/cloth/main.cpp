// The cloth rule without Unreal (docs/design/cloth.md):
//   cloth --sail <name> <out.bin>      a glider opens, flies, is torn, lands and is put away, 30 frames a second, for tools/gliders/film.py:
//                                      frames, points, then for each frame span, chord, high, down, tip, phase, triangle count, its corners, points
//   cloth --stats [hang] [substeps]    simulates every hang, prints stretch, lean and cost, and fails when something is off
//   cloth --film <out.bin> [hang]      the far films as the game keeps them (three floats a point)
//   cloth --dress <model> <in> <out> [detail]
//                                      a model's cloth as the game dresses it (assets/cloth_pieces.json); files as readModel has them
//   cloth --crease <size> <out.bin>    the tile of small creases, floats
//   cloth --shader <out.hlsl>          the text of the cloth materials' nodes, for tools/cloth/check_shader.py
//   cloth --people, --torn, --damage <scene.json> <out.bin>
//                                      clothes on people, cloth on torn pieces, holes and wear (worn.cpp), for tools/cloth/people.py
//   cloth --scene <scene.json> <film.bin> <out>
//                                      dressed models and worn cloth moving in the wind, for tools/cloth/film.py: the models as
//                                      <out>.<n>, the points of their cloth and of what is worn, frame by frame, as <out>

#include "ColonySim/ClothMotion.h"
#include "ColonySim/GlideCloth.h"
#include "ColonySim/ClothPiece.h"
#include "ColonySim/ClothText.h"
#include "ColonySim/ClothVec.h"
#include "ColonySim/ClothWorn.h"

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

int runWornTool(const std::string& what, const Rules& rules, const char* sceneFile, const char* outFile);  // worn.cpp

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

// A model as tools/cloth/model.py writes it: parts, each a name, points of 18 floats (ModelPoint) and corners.
bool readModel(const char* file, std::vector<ModelPart>& out) {
    std::ifstream in(file, std::ios::binary);
    const auto number = [&in] {
        int32_t n = 0;
        in.read(reinterpret_cast<char*>(&n), 4);
        return static_cast<size_t>(std::max(n, 0));
    };
    out.resize(number());
    for (ModelPart& part : out) {
        part.slot.resize(number());
        in.read(part.slot.data(), static_cast<std::streamsize>(part.slot.size()));
        part.points.resize(number());
        in.read(reinterpret_cast<char*>(part.points.data()), static_cast<std::streamsize>(part.points.size() * sizeof(ModelPoint)));
        part.corners.resize(number());
        in.read(reinterpret_cast<char*>(part.corners.data()), static_cast<std::streamsize>(part.corners.size() * sizeof(int)));
    }
    return static_cast<bool>(in) && !out.empty();
}
void writeModel(const std::string& file, const std::vector<ModelPart>& parts) {
    std::ofstream out(file, std::ios::binary);
    const auto number = [&out](size_t n) {
        const int32_t value = static_cast<int32_t>(n);
        out.write(reinterpret_cast<const char*>(&value), 4);
    };
    number(parts.size());
    for (const ModelPart& part : parts) {
        number(part.slot.size());
        out.write(part.slot.data(), static_cast<std::streamsize>(part.slot.size()));
        number(part.points.size());
        out.write(reinterpret_cast<const char*>(part.points.data()), static_cast<std::streamsize>(part.points.size() * sizeof(ModelPoint)));
        number(part.corners.size());
        out.write(reinterpret_cast<const char*>(part.corners.data()), static_cast<std::streamsize>(part.corners.size() * sizeof(int)));
    }
}

std::vector<PieceFound> dressAll(const Rules& rules, const std::string& name, std::vector<ModelPart>& parts, int detail) {
    std::ifstream in(COLONY_DATA_DIR "/../assets/cloth_pieces.json", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    std::vector<PieceRule> pieces;
    std::string error;
    if (!readPieceRules(text.str(), pieces, error)) {
        std::printf("cloth_pieces.json: %s\n", error.c_str());
        return {};
    }
    std::vector<PieceFound> found;
    size_t from = 0;
    while (const PieceRule* rule = pieceRuleFor(pieces, name, from)) {
        const std::vector<PieceFound> more = dressModel(*rule, rules, parts, detail);
        found.insert(found.end(), more.begin(), more.end());
    }
    return found;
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
    // Every model once, then every place it stands.
    struct Stood {
        size_t model = 0;
        Standing at;
        std::vector<uint64_t> keys;
    };
    std::vector<std::vector<ModelPart>> models;
    std::vector<std::vector<PieceFound>> found;
    std::vector<Stood> stood;
    std::vector<Live::Want> wants;
    for (const ToolJson& one : scene["models"]) {
        std::vector<ModelPart> parts;
        const std::string name = one["mesh"].get<std::string>();
        if (!readModel(one["file"].get<std::string>().c_str(), parts)) {
            std::printf("cannot read %s\n", name.c_str());
            return 1;
        }
        found.push_back(dressAll(rules, name, parts, 0));
        std::printf("%s: %zu pieces\n", name.c_str(), found.back().size());
        writeModel(std::string(outFile) + "." + std::to_string(models.size()), parts);
        for (const ToolJson& place : one["at"]) {
            Stood now;
            now.model = models.size();
            now.at.at = toolVec(place["pivot"]);
            now.at.yaw = place.value("yaw", 0.0f);
            now.at.scale = place.value("scale", 1.0f);
            now.at.open = place.value("open", 1.0f);
            for (const PieceFound& piece : found.back()) {
                Live::Want want;
                want.key = wants.size() + 1;
                want.piece.hang = piece.hang;
                want.piece.width = piece.width;
                want.piece.height = piece.height;
                want.piece.scale = now.at.scale;
                want.piece.yaw = now.at.yaw + piece.yaw;
                want.piece.seed = pieceSeed(piece.width, piece.height);
                want.piece.open = now.at.open;
                want.piece.pivot = now.at.at;
                const float c = std::cos(now.at.yaw), si = std::sin(now.at.yaw);
                want.piece.origin = {now.at.at.x + (piece.top.x * c - piece.top.y * si) * now.at.scale,
                                     now.at.at.y + (piece.top.x * si + piece.top.y * c) * now.at.scale, now.at.at.z + piece.top.z * now.at.scale};
                now.keys.push_back(want.key);
                if (place.value("near", false)) {
                    wants.push_back(want);
                }
            }
            stood.push_back(now);
        }
        models.push_back(std::move(parts));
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
    // Whole garments, each moved by its shell.
    struct Dressed {
        std::vector<Vec> points;
        WornShell shell;
        std::vector<Vec> carried, off;
        Sheet sheet;
    };
    std::vector<Dressed> shells;
    for (const ToolJson& one : scene.value("shells", ToolJson::array())) {
        std::ifstream from(one["points"].get<std::string>(), std::ios::binary | std::ios::ate);
        Dressed now;
        now.points.resize(static_cast<size_t>(std::max<std::streamoff>(from.tellg(), 0)) / sizeof(Vec));
        from.seekg(0);
        from.read(reinterpret_cast<char*>(now.points.data()), static_cast<std::streamsize>(now.points.size() * sizeof(Vec)));
        std::vector<WornPoint> garment(now.points.size());
        for (size_t n = 0; n < garment.size(); ++n) {
            garment[n].at = now.points[n];
            garment[n].bones[0] = 0;
            garment[n].weights[0] = 1.0f;
        }
        WornRule rule;
        rule.fabric = one["fabric"].get<std::string>();
        rule.all = !one.contains("below");
        rule.below = one.value("below", 0.0f);
        now.shell = WornShell::make(garment, rule, one.value("hips", 0.94f), 24, 32);
        // It stands still: one bone, the way the wearer stands.
        const float c = std::cos(one.value("yaw", 0.0f)), si = std::sin(one.value("yaw", 0.0f));
        now.shell.carry({{{c, si, 0.0f}, {-si, c, 0.0f}, {0.0f, 0.0f, 1.0f}, toolVec(one["pivot"])}}, now.carried);
        const Fabric* fabric = rules.fabric(rule.fabric);
        now.sheet.wear(now.carried, now.shell.reach, fabric ? *fabric : Fabric{}, now.shell.cols, now.shell.rows, true);
        std::printf("shell of %zu points: %.2f to %.2f m\n", now.points.size(), static_cast<double>(now.shell.bottom), static_cast<double>(now.shell.top));
        shells.push_back(std::move(now));
    }
    Live live;
    live.start(rules, motion, std::min(scene.value("live", 0), static_cast<int>(wants.size())));
    std::ofstream out(outFile, std::ios::binary);
    WeatherNow weather;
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
        Stir stir;
        for (const ToolJson& one : scene.value("gusts", ToolJson::array())) {  // a blast: its air fades out over "lasts" seconds
            const float since = t - one["at_time"].get<float>(), lasts = one["lasts"].get<float>();
            if (since >= 0.0f && since < lasts) {
                const float share = (1.0f - since / lasts) * (1.0f - since / lasts);
                stir.gusts.push_back({toolVec(one["at"]), {}, one["out"].get<float>() * share, one["radius"].get<float>()});
            }
        }
        live.update(wants, bodies, weather, 1.0f / fps, substeps, toolSpread, stir);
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
        toolSpread(static_cast<int>(shells.size()), [&](int n) {
            Dressed& one = shells[static_cast<size_t>(n)];
            const Vec at = one.carried[0];
            Wind air;
            const float speed = weather.strength * (1.0f + weather.gustShare * gustAt(weather, at.x, at.y)) * kWindMetres;
            air.velocity = {speed * weather.dirX, speed * weather.dirY, 0.0f};
            for (int k = 0; k < 3; ++k) {
                one.sheet.step(1.0f / (3.0f * fps), t + static_cast<float>(k) / (3.0f * fps), air, shapes, weather.wet, substeps);
            }
            one.off.resize(one.carried.size());
            for (size_t k = 0; k < one.off.size(); ++k) {
                one.off[k] = one.sheet.points()[k] - one.carried[k];
            }
        });
        spent += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (f < 0) {
            continue;
        }
        std::vector<Vec> all;
        for (const Stood& one : stood) {
            std::vector<const ModelPoint*> points;
            for (const ModelPart& part : models[one.model]) {
                for (const ModelPoint& point : part.points) {
                    if (point.cloth[2] >= kPieceMark - 0.5f) {
                        points.push_back(&point);
                    }
                }
            }
            const size_t base = all.size();
            all.resize(base + points.size());
            toolSpread(4, [&](int first) {
                for (size_t n = static_cast<size_t>(first); n < points.size(); n += 4) {
                    const Live::Slot* near = nullptr;
                    for (const Live::Slot& slot : live.slots()) {
                        if (slot.key != 0 && distance(slot.piece.pivot, one.at.at) < 0.01f && slot.piece.width == points[n]->cloth[4] && slot.piece.height == points[n]->cloth[5]) {
                            near = &slot;
                        }
                    }
                    Vec normal;
                    all[base + n] = drape(rules, motion, weather, near, one.at, *points[n], normal);
                }
            });
        }
        for (const Sheet& sheet : worn) {
            all.insert(all.end(), sheet.points().begin(), sheet.points().end());
        }
        for (size_t n = 0; n < shells.size(); ++n) {
            const Dressed& one = shells[n];
            const ToolJson& said = scene["shells"][n];
            const float c = std::cos(said.value("yaw", 0.0f)), si = std::sin(said.value("yaw", 0.0f));
            const Vec pivot = toolVec(said["pivot"]);
            for (const Vec& p : one.points) {
                float u = 0.0f, v = 0.0f;
                Vec now = Vec{p.x * c - p.y * si, p.x * si + p.y * c, p.z} + pivot;
                if (one.shell.where(p, u, v)) {
                    now = now + wornAt(one.shell, one.off, u, v);
                }
                all.push_back(now);
            }
        }
        out.write(reinterpret_cast<const char*>(all.data()), static_cast<std::streamsize>(all.size() * sizeof(Vec)));
    }
    std::printf("%d frames, %zu near pieces, %zu worn, %.2f ms a frame on 4 threads\n", frames, wants.size(), worn.size(), spent / static_cast<double>(frames + before));
    return 0;
}

// data/gliders/<name>.json through its whole life, as PawnGlider.cpp leads it; prints what it costs.
int runSail(const Rules& rules, const char* name, const char* outFile) {
    std::ifstream in(std::string(COLONY_DATA_DIR "/gliders/") + name + ".json", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    const ToolJson json = ToolJson::parse(text.str(), nullptr, false);
    if (!json.is_object()) {
        std::printf("no such glider: %s\n", name);
        return 1;
    }
    SailRest rest;
    rest.rows = json["rows"].get<int>();
    rest.columns = json["columns"].get<int>();
    const std::string kind = json["kind"].get<std::string>();
    rest.kind = kind == "Poled" ? SailKind::Poled : kind == "Wing" ? SailKind::Wing : SailKind::Round;
    rest.battens = json["battens"].get<std::vector<float>>();
    const std::vector<float> flat = json["points"].get<std::vector<float>>();
    for (size_t n = 0; n + 2 < flat.size(); n += 3) {
        rest.points.push_back({flat[n], flat[n + 1], flat[n + 2]});
    }
    const Fabric* fabric = rules.fabric(json["fabric"].get<std::string>());
    if (!fabric) {
        return 1;
    }
    Sail sail;
    sail.start(rest, *fabric, 7);
    std::ofstream out(outFile, std::ios::binary);
    const auto put = [&out](const void* data, size_t size) { out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size)); };
    const float opening = 0.6f, whole = 2.4f, torn = 2.4f, folding = foldSeconds(rest.kind);
    const int frames = static_cast<int>((whole + torn + folding) * 30.0f);
    const int32_t head[4] = {frames, static_cast<int32_t>(sail.points().size()), rest.rows, rest.columns};
    put(head, sizeof(head));
    put(sail.source().data(), sail.source().size() * 4);
    put(sail.aside().data(), sail.aside().size() * 4);
    double cost = 0.0, dearest = 0.0;
    float sunk = 0.0f;
    for (int f = 0; f < frames; ++f) {
        const float t = static_cast<float>(f) / 30.0f;
        SailPose pose;
        pose.seconds = 1.0f / 30.0f;
        pose.air = {0.6f, 8.0f, 2.8f};
        FoldPose fold;
        float phase = 0.0f;
        const auto begun = std::chrono::steady_clock::now();
        if (t < whole + torn) {
            const float open = std::min(1.0f, t / opening);
            pose.span = 0.1f + 0.9f * (1.0f - (1.0f - open) * (1.0f - open));
            pose.torn = t < whole ? 0.0f : t < whole + 0.8f ? 0.12f : 0.55f;
            phase = t < whole ? 0.0f : 1.0f;
            sail.fly(pose, open);
        } else {
            const float part = (t - whole - torn) / folding;
            fold = foldPose(rest.kind, part);
            const float a = fold.tip * 3.14159265f / 180.0f;
            pose.ahead = {0.0f, std::cos(a), std::sin(a)};
            pose.up = {0.0f, -std::sin(a), std::cos(a)};
            pose.span = fold.span;
            pose.chord = fold.chord;
            pose.high = fold.high;
            pose.air = {0.8f, 2.0f, 0.0f};
            pose.ground = -1.9f + fold.down;
            pose.moved = {0.0f, 0.0f, sunk - fold.down};
            sunk = fold.down;
            phase = 2.0f + part;
            sail.fold(pose, part);
        }
        const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count();
        cost += took;
        dearest = std::max(dearest, took);
        const float about[6] = {pose.span, pose.chord, pose.high, fold.down, fold.tip, phase};
        put(about, sizeof(about));
        const int32_t corners = static_cast<int32_t>(sail.triangles().size());
        put(&corners, 4);
        put(sail.triangles().data(), sail.triangles().size() * 4);
        put(sail.points().data(), sail.points().size() * sizeof(Vec));
    }
    std::printf("%s: %d frames, %.2f ms a frame of 1/30 s, at most %.2f\n", name, frames, cost / frames, dearest);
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
    if (what == "--dress" && argc > 4) {
        std::vector<ModelPart> parts;
        if (!readModel(argv[3], parts)) {
            std::printf("cannot read %s\n", argv[3]);
            return 1;
        }
        for (const PieceFound& piece : dressAll(rules, argv[2], parts, argc > 5 ? std::atoi(argv[5]) : 0)) {
            std::printf("%s: %s %.2f x %.2f m, turned %.0f, top (%.2f %.2f %.2f)%s\n", argv[2], rules.hangs[static_cast<size_t>(piece.hang)].name.c_str(), static_cast<double>(piece.width),
                        static_cast<double>(piece.height), static_cast<double>(piece.yaw * 57.2958f), static_cast<double>(piece.top.x), static_cast<double>(piece.top.y),
                        static_cast<double>(piece.top.z), piece.fresh ? ", new sheet" : "");
        }
        writeModel(argv[4], parts);
        return 0;
    }
    if (what == "--crease" && argc > 3) {
        const std::vector<float> tile = creaseTile(std::atoi(argv[2]), 5U);
        std::ofstream out(argv[3], std::ios::binary);
        out.write(reinterpret_cast<const char*>(tile.data()), static_cast<std::streamsize>(tile.size() * sizeof(float)));
        return 0;
    }
    if (what == "--shader" && argc > 2) {
        const auto file = [](const char* name) {
            std::ifstream from(std::string(COLONY_DATA_DIR "/../game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/") + name, std::ios::binary);
            std::ostringstream text;
            text << from.rdbuf();
            return text.str();
        };
        std::ofstream out(argv[2], std::ios::binary);
        out << vertexCode(rules, shape, file("ClothShader.hlsl"), file("ClothVertex.hlsl"));
        std::ofstream(std::string(argv[2]) + ".worn", std::ios::binary) << wornCode(shape, file("ClothWorn.hlsl"));
        std::ofstream(std::string(argv[2]) + ".damage", std::ios::binary) << damageCode(file("ClothDamage.hlsl"));
        std::ofstream(std::string(argv[2]) + ".wrinkle", std::ios::binary) << wrinkleCode(shape, file("ClothDamage.hlsl"), file("ClothFolds.hlsl"), file("ClothWrinkle.hlsl"));
        return 0;
    }
    if ((what == "--people" || what == "--torn" || what == "--damage") && argc > 3) {
        return runWornTool(what, rules, argv[2], argv[3]);
    }
    if (what == "--sail" && argc > 3) {
        return runSail(rules, argv[2], argv[3]);
    }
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
            const bool bad = worst > 1.1f || peak > 1.5f || !(length(low) < 6.0f + hang.height);
            wrong += bad ? 1 : 0;
            std::printf("%-11s %.2f  stretch %.3f (one thread %.2f)  moves %.2f m/s  low middle (%.2f %.2f %.2f)  pull %.0f N/m  %.2f ms a frame%s\n", hang.name.c_str(), static_cast<double>(strength),
                        static_cast<double>(worst), static_cast<double>(peak), static_cast<double>(moved), static_cast<double>(low.x), static_cast<double>(low.y), static_cast<double>(low.z), static_cast<double>(pull), ms,
                        bad ? "  WRONG" : "");
        }
    }
    return wrong ? 1 : 0;
}
