// Writes the shape of a bolt (ColonySim/Lightning.h) for preview.js:
//   g++ -std=c++20 -I game/Plugins/ColonySim/Source/ColonySim/Public tools/spellfx/bolt.cpp game/Plugins/ColonySim/Source/ColonySim/Private/Lightning.cpp -o /tmp/bolt
//   /tmp/bolt <seed> <height> <lean> [arcs over the ground, 0 or how many metres they reach] > bolt.json
#include "ColonySim/Lightning.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
    const uint64_t seed = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 1;
    colony::BoltShape bolt = colony::lightningBolt(seed, argc > 2 ? std::strtof(argv[2], nullptr) : 320.0f, argc > 3 ? std::strtof(argv[3], nullptr) : 60.0f);
    if (const float reach = argc > 4 ? std::strtof(argv[4], nullptr) : 0.0f; reach > 0.0f) {
        for (int i = 0; i < 11; ++i) {
            const float a = 6.2831853f * (static_cast<float>(i) + 0.3f * static_cast<float>(i % 3)) / 11.0f;
            const float d = reach * (0.45f + 0.55f * static_cast<float>((i * 7) % 11) / 10.0f);
            colony::BoltStrand arc = colony::lightningArc(seed * 31 + static_cast<uint64_t>(i), 0.0f, 0.0f, 0.05f, std::cos(a) * d, std::sin(a) * d, 0.05f, 0.2f, 0.03f);
            for (colony::BoltStrand::Point& p : arc.points) {
                p.z = 0.04f;
                p.width *= 0.18f;
            }
            arc.depth = 3;
            bolt.strands.push_back(arc);
        }
    }
    std::printf("[");
    for (size_t s = 0; s < bolt.strands.size(); ++s) {
        std::printf("%s{\"d\":%d,\"p\":[", s == 0 ? "" : ",", bolt.strands[s].depth);
        for (size_t i = 0; i < bolt.strands[s].points.size(); ++i) {
            const colony::BoltStrand::Point& p = bolt.strands[s].points[i];
            std::printf("%s[%.3f,%.3f,%.3f,%.3f,%.3f]", i == 0 ? "" : ",", static_cast<double>(p.x), static_cast<double>(p.y), static_cast<double>(p.z), static_cast<double>(p.width), static_cast<double>(p.at));
        }
        std::printf("]}");
    }
    std::printf("]\n");
    return 0;
}
