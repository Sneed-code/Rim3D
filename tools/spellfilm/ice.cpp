// The game's own ice for a film: ice <skin.txt> <out folder>. Writes shard.bin (FrostShard.h) and ice.bin (IceShape.h) round the skin's
// points, struck where the first row of skin.txt says (place, way).
#include "../../game/Source/Rim3D/FrostShard.h"
#include "ColonySim/IceShape.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace ice = colony::ice;

static void write(const std::string& path, const ice::Mesh& m) {
    FILE* f = fopen(path.c_str(), "wb"); if (!f) return;
    const int32_t n[2] = {int32_t(m.vertices.size()), int32_t(m.triangles.size() / 3)};
    fwrite(n, 4, 2, f); fwrite(m.vertices.data(), sizeof(ice::Vertex), m.vertices.size(), f); fwrite(m.triangles.data(), 4, m.triangles.size(), f); fclose(f);
}

int main(int argc, char** argv) {
    if (argc > 3 && std::string(argv[1]) == "ring") {  // ice ring <out.bin> <radius> [x y of whoever stands there..]: the crystals in a frost nova's front
        std::vector<float> who; for (int i = 4; i < argc; ++i) who.push_back(strtof(argv[i], nullptr));
        const auto open = [&](float x, float y) { for (size_t i = 0; i + 1 < who.size(); i += 2) if (std::hypot(x - who[i], y - who[i + 1]) < 0.75f) return false; return true; };
        write(argv[2], ice::onRing(77u, strtof(argv[3], nullptr), 18.0f, open, [](float, float) { return 0.0f; })); return 0;
    }
    if (argc > 4) {  // ice <skin.txt> <out.bin> <x> <y> [size]: feet frozen to the ground by cold that came from there
        FILE* f = fopen(argv[1], "r"); if (!f) return 1;
        std::vector<ice::Point> skin; for (ice::Point p; fscanf(f, "%f %f %f", &p.at.x, &p.at.y, &p.at.z) == 3;) skin.push_back(p);
        fclose(f); ice::Numbers n; n.seed = uint32_t(skin.size()) | 1u; const float size = argc > 5 ? strtof(argv[5], nullptr) : 1.0f; n.cell *= 0.75f;
        write(argv[2], ice::onFeet(n, skin, {strtof(argv[3], nullptr), strtof(argv[4], nullptr), 0}, 0.36f * size, size, [](float, float) { return 0.0f; }).mesh()); return 0;
    }
    if (argc < 3) return 1;
    const std::string out = std::string(argv[2]) + "/";
    const frostshard::FShard s = frostshard::Make(12u);
    ice::Mesh m;
    for (size_t i = 0; i < s.Places.size(); ++i) { ice::Vertex v; v.at = v.root = {s.Places[i].X, s.Places[i].Y, s.Places[i].Z}; v.normal = {s.Normals[i].X, s.Normals[i].Y, s.Normals[i].Z}; v.white = s.White[i]; v.deep = s.Deep[i]; m.vertices.push_back(v); m.triangles.push_back(uint32_t(i)); }
    write(out + "shard.bin", m);
    FILE* f = fopen(argv[1], "r"); if (!f) return 1;
    ice::V3 at, way; if (fscanf(f, "%f %f %f %f %f %f", &at.x, &at.y, &at.z, &way.x, &way.y, &way.z) != 6) return 1;
    std::vector<ice::Point> skin; for (ice::Point p; fscanf(f, "%f %f %f", &p.at.x, &p.at.y, &p.at.z) == 3;) skin.push_back(p);
    fclose(f);
    // The cold goes out from where it struck, over what faces it, in the game as parcels; here one hit in so many points of the skin.
    std::vector<ice::Hit> hits;
    for (size_t i = 0; i < skin.size(); i += 23) {
        const ice::V3 p = skin[i].at; const float x = p.x - at.x, y = p.y - at.y, z = p.z - at.z, r = std::sqrt(x * x + y * y + z * z), on = x * way.x + y * way.y + z * way.z;
        const float cold = std::exp(-r * r / 0.55f) * (on < 0.10f ? 1.0f : 0.25f);
        if (cold > 0.04f) hits.push_back({p, way, cold, 0.03f + r / 6.0f});
    }
    ice::Numbers n; n.seed = 41;
    write(out + "ice.bin", ice::Shape::onBody(n, skin, hits, way).mesh());
    printf("%zu points, %zu hits\n", skin.size(), hits.size());
}
