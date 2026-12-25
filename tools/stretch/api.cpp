// The stretching-skin rule (ColonySim/SkinStretch.h) for the preview scripts here: plain arrays in and out.
//   g++ -std=c++20 -O2 -shared -fPIC -I game/Plugins/ColonySim/Source/ColonySim/Public tools/stretch/api.cpp
//       game/Plugins/ColonySim/Source/ColonySim/Private/SkinStretch.cpp -o <work>/stretch.so
#include "ColonySim/SkinStretch.h"

using namespace colony::stretch;

namespace {

Skin skinOf(const float* k) { return {k[0], k[1], k[2], k[3], k[4], k[5], k[6], k[7]}; }
Load loadOf(const float* k) { return {k[0], k[1], k[2], k[3], k[4]}; }

Path pathOf(const float* knots, int n) {
    std::vector<V3> list;
    for (int i = 0; i < n; ++i) {
        list.push_back({knots[3 * i], knots[3 * i + 1], knots[3 * i + 2]});
    }
    return Path::through(list, 32);
}

}  // namespace

extern "C" {

void* tubeNew(float length, int nodes) { return new Tube(length, nodes); }
void tubeFree(void* tube) { delete static_cast<Tube*>(tube); }

int tubeStep(void* tube, float seconds, const float* load, int loads, const float* skin) {
    std::vector<Load> list;
    for (int i = 0; i < loads; ++i) {
        list.push_back(loadOf(load + 5 * i));
    }
    static_cast<Tube*>(tube)->step(seconds, list, skinOf(skin));
    return static_cast<Tube*>(tube)->still() ? 1 : 0;
}

void tubeRead(void* tube, float* out) {
    for (const float r : static_cast<Tube*>(tube)->swells()) {
        *out++ = r;
    }
}

float pathLength(const float* knots, int n) { return pathOf(knots, n).length(); }

// out: place, way
void pathAt(const float* knots, int n, float s, float* out) {
    const Path path = pathOf(knots, n);
    const V3 p = path.at(s), w = path.way(s);
    const float row[6] = {p.x, p.y, p.z, w.x, w.y, w.z};
    for (int i = 0; i < 6; ++i) {
        out[i] = row[i];
    }
}

// p: moved in place; stretch: round, along, way along (5 a point)
void tubeMove(void* tube, float* p, const float* soft, int count, const float* knots, int n, const float* skin, float* stretch) {
    const Path path = pathOf(knots, n);
    const Skin kind = skinOf(skin);
    for (int i = 0; i < count; ++i) {
        const Moved m = static_cast<Tube*>(tube)->move({p[3 * i], p[3 * i + 1], p[3 * i + 2]}, soft[i], path, kind);
        p[3 * i] = m.p.x, p[3 * i + 1] = m.p.y, p[3 * i + 2] = m.p.z;
        const float row[5] = {m.round, m.along, m.wayAlong.x, m.wayAlong.y, m.wayAlong.z};
        for (int k = 0; k < 5; ++k) {
            stretch[5 * i + k] = row[k];
        }
    }
}

// Moves points out of the thing; returns how many it moved.
int pushOut(float* p, int count, const float* load, const float* knots, int n, float skin) {
    const Path path = pathOf(knots, n);
    const Load thing = loadOf(load);
    int moved = 0;
    for (int i = 0; i < count; ++i) {
        const V3 q = outOf({p[3 * i], p[3 * i + 1], p[3 * i + 2]}, thing, path, skin);
        moved += q.x != p[3 * i] || q.y != p[3 * i + 1] || q.z != p[3 * i + 2];
        p[3 * i] = q.x, p[3 * i + 1] = q.y, p[3 * i + 2] = q.z;
    }
    return moved;
}

}
