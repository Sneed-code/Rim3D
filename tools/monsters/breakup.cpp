// A body coming apart as in the game: its skin cut by game/Source/Rim3D/BodyShards.h, its lumps moved by the game's own rule for loose things.
//   breakup <data dir> <in> <out> <stuff> <seconds> <hold> <dice>        fps is 60; `hold`: when it strikes the ground, for what breaks there
// In (breakup.py writes it): ints points, triangles, frames, bones; then per bone its parent; per point its bone; uv; corners; a paint for each
// triangle; and for each frame the points and the bones' places, metres. Out: for each lump its mesh, when it goes, and where it is from then on.
#include "../../game/Source/Rim3D/BodyShards.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Loose.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>

using namespace colony::loose;
namespace bs = bodyshards;

namespace {

template <typename T>
std::vector<T> read(std::ifstream& in, size_t count) {
    std::vector<T> out(count);
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(count * sizeof(T)));
    return out;
}
template <typename T>
void write(std::ofstream& out, const std::vector<T>& what) {
    out.write(reinterpret_cast<const char*>(what.data()), static_cast<std::streamsize>(what.size() * sizeof(T)));
}

struct Flying {
    bs::FLump lump;
    int from = 0;
    Id id = 0;
    std::vector<float> track;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 8) return 2;
    colony::DefDatabase defs;
    std::vector<std::string> errors;
    colony::DefDatabase::loadDirectory(argv[1], defs, errors);
    const Rules rules = readRules(defs);
    const bs::FFall* fall = bs::FindFall(argv[4]);
    if (fall == nullptr) return 3;
    const int total = static_cast<int>(std::strtof(argv[5], nullptr) * 60.0f);
    const float hold = std::strtof(argv[6], nullptr);
    uint32_t dice = static_cast<uint32_t>(std::atoi(argv[7]));
    std::ifstream in(argv[2], std::ios::binary);
    const std::vector<int> head = read<int>(in, 4);
    const size_t points = static_cast<size_t>(head[0]), triangles = static_cast<size_t>(head[1]), frames = static_cast<size_t>(head[2]), bones = static_cast<size_t>(head[3]);
    const std::vector<int> parents = read<int>(in, bones), of = read<int>(in, points);
    const std::vector<std::array<float, 2>> uv = read<std::array<float, 2>>(in, points);
    const std::vector<uint32_t> corners = read<uint32_t>(in, triangles * 3);
    const std::vector<int> paint = read<int>(in, triangles);
    std::vector<std::vector<bs::FPoint>> posed, places;
    for (size_t f = 0; f < frames; ++f) {
        posed.push_back(read<bs::FPoint>(in, points));
        places.push_back(read<bs::FPoint>(in, bones));
    }
    std::vector<float> heights;
    for (const bs::FPoint& p : places[0]) heights.push_back(p.Z);
    const std::vector<float> order = bs::Order(heights, parents, fall->bUpward);
    const float start = fall->When == bs::FFall::EWhen::Struck ? hold : fall->Wait;
    std::vector<int> goes(bones);
    for (size_t b = 0; b < bones; ++b) goes[b] = order[b] <= fall->Trunk ? static_cast<int>((start + fall->Over * order[b]) * 60.0f) : -1;
    LooseWorld world(rules);
    Place flat;
    flat.ground = [](float, float, float) { return 0.0f; };
    world.setPlace(flat);
    const auto chance = [&dice]() { dice = dice * 1664525u + 1013904223u; return static_cast<float>(dice >> 8) / 8388608.0f - 1.0f; };
    const Kind kind = fall->Name == "iron" ? Kind::Metal : fall->Name == "ice" || fall->Name == "glass" ? Kind::Glass : fall->Name == "cask" ? Kind::Wood : Kind::Stone;
    std::vector<Flying> all;
    size_t whole = 0;
    for (const int g : goes) whole += g >= 0 ? 1u : 0u;
    for (int frame = 0; frame < total; ++frame) {
        const std::vector<bs::FPoint>& now = posed[std::min(static_cast<size_t>(frame), frames - 1)];
        bs::FSkin skin;
        std::vector<int> moved(points, -1);
        for (size_t t = 0; t < triangles; ++t) {
            if (goes[static_cast<size_t>(of[corners[t * 3]])] != frame) continue;
            for (size_t c = 0; c < 3; ++c) {
                const uint32_t v = corners[t * 3 + c];
                if (moved[v] < 0) {
                    moved[v] = static_cast<int>(skin.Places.size());
                    skin.Places.push_back(now[v]);
                    skin.Normals.push_back({0.0f, 0.0f, 1.0f});
                    skin.Uv.push_back(uv[v]);
                }
                skin.Corners.push_back(static_cast<uint32_t>(moved[v]));
            }
            skin.Paint.push_back(paint[t]);
        }
        if (!skin.Paint.empty()) {
            const int most = std::max(1, static_cast<int>(std::lround(1.3f * static_cast<float>(fall->Most) * static_cast<float>(skin.Paint.size()) / static_cast<float>(triangles))));
            for (bs::FLump& lump : bs::Split(skin, 0.01f * fall->Lump, most, dice + static_cast<uint32_t>(frame))) {
                Flying f;
                std::vector<V3> at;
                for (bs::FPoint& p : lump.Skin.Places) {
                    p = p - lump.Middle;
                    at.push_back({p.X, p.Y, p.Z});
                }
                f.from = frame;
                Lump one;
                one.shape = std::make_shared<const Shape>(makeShape(at.data(), at.size(), lump.Skin.Corners.data(), lump.Skin.Corners.size()));
                one.kind = kind;
                one.kg = std::max(0.2f, one.shape->solid * rules.stuff[static_cast<size_t>(kind)].density);
                one.at = {lump.Middle.X, lump.Middle.Y, lump.Middle.Z};
                f.id = world.add(one);
                const bs::FPoint v = bs::Thrown(*fall, lump.Middle, places[std::min(static_cast<size_t>(frame), frames - 1)][0], {chance(), chance(), chance()}) * 0.01f;
                const float spin = 1.0f + 0.012f * fall->Fast;
                world.fling(f.id, {v.X, v.Y, v.Z}, {spin * chance(), spin * chance(), spin * chance()});
                f.lump = std::move(lump);
                all.push_back(std::move(f));
            }
        }
        for (Flying& f : all) {
            Pose p;
            world.pose(f.id, p);
            for (const float x : {p.at.x, p.at.y, p.at.z, p.turned.x, p.turned.y, p.turned.z, p.turned.w}) f.track.push_back(x);
        }
        world.step(1.0f / 60.0f);
    }
    int still = 0;
    float low = 0.0f;
    std::ofstream out(argv[3], std::ios::binary);
    write(out, std::vector<int>{static_cast<int>(all.size()), total});
    write(out, goes);
    for (const Flying& f : all) {
        const bs::FSkin& s = f.lump.Skin;
        write(out, std::vector<int>{static_cast<int>(s.Places.size()), static_cast<int>(s.Paint.size()), static_cast<int>(f.lump.Raw / 3), f.from});
        write(out, s.Places), write(out, s.Uv), write(out, s.Corners), write(out, s.Paint), write(out, f.track);
        still += world.still(f.id) ? 1 : 0;
        low = std::min(low, world.middle(f.id).z);
    }
    std::printf("%s: %zu lumps of %zu bones, %d still at the end, lowest middle %.2f m\n", argv[4], all.size(), whole, still, static_cast<double>(low));
    return 0;
}
