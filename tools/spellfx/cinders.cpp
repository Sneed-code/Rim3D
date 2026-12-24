// The cinders of a fireball (SpellCinders.h) frame by frame, for preview.js:
//   g++ -O2 -std=c++20 tools/spellfx/cinders.cpp -o cinders && ./cinders <frames a second> <seconds> <radius> <count> > cinders.json
// Out: a list a frame, each cinder [x, y, z, vx, vy, vz, heat, size, how much of it shows].
#include "../../game/Source/Rim3D/SpellCinders.h"

#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
    const float rate = argc > 1 ? std::strtof(argv[1], nullptr) : 24.0f, seconds = argc > 2 ? std::strtof(argv[2], nullptr) : 4.0f;
    const float radius = argc > 3 ? std::strtof(argv[3], nullptr) : 4.5f;
    spellcinders::Dice luck{2463534242u};
    std::vector<spellcinders::Cinder> all;
    spellcinders::Fling(all, 0.0f, 0.0f, 0.0f, radius, argc > 4 ? std::atoi(argv[4]) : 260, luck);
    std::printf("[");
    for (int f = 0; f < static_cast<int>(rate * seconds); ++f) {
        std::printf(f == 0 ? "[" : ",[");
        for (size_t i = 0; i < all.size(); ++i) {
            const spellcinders::Cinder& c = all[i];
            const double v[9] = {c.X, c.Y, c.Z, c.bLies ? 0.0f : c.VX, c.bLies ? 0.0f : c.VY, c.bLies ? 0.0f : c.VZ, c.Heat, c.Size, spellcinders::Shows(c)};
            std::printf(i == 0 ? "[" : ",[");
            for (int k = 0; k < 9; ++k) std::printf(k == 0 ? "%.3f" : ",%.3f", v[k]);
            std::printf("]");
        }
        std::printf("]");
        for (int s = 0; s < 4; ++s) spellcinders::Step(all, 0.25f / rate, [](float, float) { return 0.0f; }, [](float, float, float) { return false; });
    }
    std::printf("]\n");
    return 0;
}
