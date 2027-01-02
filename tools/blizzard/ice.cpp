// The ice's flight for film.py: g++ -std=c++20 -O2 -shared -fPIC tools/blizzard/ice.cpp -o ice.so
#include "../../game/Plugins/LiveGas/Source/LiveGas/Public/BlizzardIce.h"
extern "C" int many() { return BlizzardIce::Many; }
extern "C" void ice(float clock, float radius, float life, float thaw, unsigned seed, float* o) {
    for (int i = 0; i < BlizzardIce::Many; ++i, o += 10) {
        const BlizzardIce::FBit b = BlizzardIce::At(i, clock, radius, life, thaw, seed);
        const float r[10] = {b.X, b.Y, b.Z, b.AX, b.AY, b.AZ, b.Turn, b.Size, b.Slim, float(b.Shape)};
        for (int k = 0; k < 10; ++k) o[k] = r[k];
    }
}
