// Follows single puffs of a meteor's smoke (MeteorLook.ush: MtDrift, MtWide) and says how fast they go up, down and along the way it flew:
//   g++ -O2 -fsingle-precision-constant -std=c++20 tools/meteor/puffs.cpp -o puffs && ./puffs
// Every puff is followed at its middle and at nine places round its edge, from its birth to 45 seconds. Fails if any goes down once it is half a second old.
#include "../spellfx/hlsl.h"

#include <cstdio>

#define LG_ARGS
#define LOOK(u) float4()
#define MORE(u) float4()
using std::log;
using std::exp2;
using std::log2;
#include "../../game/Plugins/LiveGas/Shaders/Private/LiveGasLook.ush"
#define MT_OUT(t) t&
#include "../../game/Plugins/LiveGas/Shaders/Private/MeteorLook.ush"

int main() {
    const float3 go = normalize(float3(0.29845f, -0.43788f, -0.84805f)), side = normalize(cross(go, float3(0, 0, 1))), rise = cross(side, go), up(0, 0, 1);
    int bad = 0;
    for (const float3 wind : {float3(0, 0, 0), float3(1.4f, 0.4f, 0), float3(-3.0f, 4.4f, 0)}) for (const float size : {1.2f, 0.8f}) {
        float down = 9, fastest = 0, late = 0, along = 0;
        for (int p = 0; p < 1100; ++p) for (int e = 0; e < 10; ++e) for (int k = 1; k < 450; ++k) {
            const float place = 2.0f * float(p), t = 0.1f * float(k), dt = 0.02f, a = 0.698f * float(e);
            const auto at = [&](float q) { const float w = e == 9 ? 0.0f : MtWide(q, size); return MtDrift(place, q, 0.3f, size, side, rise, up, wind) + side * (w * std::cos(a)) + rise * (w * std::sin(a)); };
            const float3 v = (at(t + dt) - at(t)) / dt;
            if (v.z < 0) late = std::max(late, t);
            if (t >= 0.5f) { down = std::min(down, v.z); fastest = std::max(fastest, v.z); along = std::max(along, dot(v - wind, go)); }
        }
        printf("wind %4.1f %4.1f, stone %.1f m: puffs older than half a second go up at %.2f to %.2f m/s, never along the way down by more than %.2f m/s; last one going down at %.1f s\n", wind.x, wind.y, size, down, fastest, along, late);
        bad += down <= 0 || late >= 0.5f;
    }
    return bad;
}
