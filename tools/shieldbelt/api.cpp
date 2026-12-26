// The game's own belt (ColonySim/BeltWear.h) for the test bodies in fit.py: g++ -O2 -shared -fPIC -std=c++20
#include "ColonySim/BeltWear.h"

#include <cstring>

using namespace colony::beltfit;

extern "C" {
// at: n * 3, bone: n * 4, share: n * 4, thigh: n.
void* belt_wear(const double* at, const int* bone, const float* share, const float* thigh, int n, int size, double scale) {
    std::vector<BodyPoint> p(static_cast<size_t>(n));
    for (size_t i = 0; i < p.size(); ++i) {
        p[i].at = P3{at[i * 3], at[i * 3 + 1], at[i * 3 + 2]};
        std::memcpy(p[i].bone.data(), bone + i * 4, 4 * sizeof(int));
        std::memcpy(p[i].share.data(), share + i * 4, 4 * sizeof(float));
        p[i].thigh = thigh[i];
    }
    return new Worn(wear(p, size, scale));
}
// counts: bones, live points, legs' points, units.
double belt_facts(const void* worn, int* counts, int* bones) {
    const Worn& w = *static_cast<const Worn*>(worn);
    counts[0] = static_cast<int>(w.bones.size());
    counts[1] = static_cast<int>(w.live.size());
    counts[2] = static_cast<int>(w.legs.size());
    counts[3] = static_cast<int>(w.units.size());
    std::copy(w.bones.begin(), w.bones.end(), bones);
    return w.valid() ? w.length : 0.0;
}
// moves: one 3 x 4 a bone. spots: 72 * (at, out, up). units: each at, out, left, up. cables: 3 * 13 points.
void belt_pose(const void* worn, const double* moves, int giving, double* spots, double* units, double* cables) {
    const Worn& w = *static_cast<const Worn*>(worn);
    std::vector<Move3> m(w.bones.size());
    for (size_t i = 0; i < m.size(); ++i) {
        std::copy_n(moves + i * 12, 12, m[i].m);
    }
    Posed out;
    pose(w, m, giving != 0, out);
    std::memcpy(spots, out.spots.data(), out.spots.size() * sizeof(Frame3));
    std::memcpy(units, out.units.data(), out.units.size() * sizeof(Seat));
    for (const std::vector<P3>& line : cableLines(w, out)) {
        std::memcpy(cables, line.data(), line.size() * sizeof(P3));
        cables += line.size() * 3;
    }
}
void belt_free(void* worn) { delete static_cast<Worn*>(worn); }
}
