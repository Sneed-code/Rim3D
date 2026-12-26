// The game's own belt rule (ColonySim/BeltFit.h) for the test bodies in fit.py: g++ -O2 -shared -fPIC -std=c++20
#include "ColonySim/BeltFit.h"

using namespace colony::beltfit;

extern "C" {
// points: n * 3. spots: count * 4 out. Returns the strap's length, 0 if there is none.
double belt_strap(const double* points, int n, double halfHeight, double gap, int count, double* spots) {
    const std::vector<P3> p(reinterpret_cast<const P3*>(points), reinterpret_cast<const P3*>(points) + n);
    const Loop loop = fitStrap(p, halfHeight, gap, count);
    for (size_t i = 0; i < loop.spots.size(); ++i) {
        reinterpret_cast<Spot*>(spots)[i] = loop.spots[i];
    }
    return loop.valid() ? loop.length : 0.0;
}
// seat: at, out, left, up.
void belt_box(const double* points, int n, const double* spots, int count, double length, double s, double width, double height, double gap, double strapHalf, double* seat) {
    const std::vector<P3> p(reinterpret_cast<const P3*>(points), reinterpret_cast<const P3*>(points) + n);
    Loop loop;
    loop.length = length;
    loop.spots.assign(reinterpret_cast<const Spot*>(spots), reinterpret_cast<const Spot*>(spots) + count);
    *reinterpret_cast<Seat*>(seat) = fitBox(p, loop, s, width, height, gap, strapHalf);
}
double belt_lift(const double* tail, int n, double halfHeight, double most) {
    const std::vector<P3> p(reinterpret_cast<const P3*>(tail), reinterpret_cast<const P3*>(tail) + n);
    return liftOver(p, halfHeight, most);
}
double belt_give_box(const double* points, int n, const double* seat, double width, double height, double depth, double gap, double most) {
    const std::vector<P3> p(reinterpret_cast<const P3*>(points), reinterpret_cast<const P3*>(points) + n);
    return giveBox(p, *reinterpret_cast<const Seat*>(seat), width, height, depth, gap, most);
}
double belt_lift_box(const double* thighs, int n, const double* seat, double width, double height, double depth, double gap, double most) {
    const std::vector<P3> p(reinterpret_cast<const P3*>(thighs), reinterpret_cast<const P3*>(thighs) + n);
    return liftBox(p, *reinterpret_cast<const Seat*>(seat), width, height, depth, gap, most);
}
void belt_give_strap(const double* points, const int* spotOf, int n, const double* spots, int count, double high, double gap, double most, double* out) {
    const std::vector<P3> p(reinterpret_cast<const P3*>(points), reinterpret_cast<const P3*>(points) + n);
    const std::vector<int> of(spotOf, spotOf + n);
    const std::vector<Frame3> f(reinterpret_cast<const Frame3*>(spots), reinterpret_cast<const Frame3*>(spots) + count);
    std::vector<double> give;
    giveStrap(p, of, f, high, gap, most, give);
    std::copy(give.begin(), give.end(), out);
}
int belt_sample(const double* points, int n, double halfHeight, double cell, int* out) {
    const std::vector<int> keep = looseSample(std::vector<P3>(reinterpret_cast<const P3*>(points), reinterpret_cast<const P3*>(points) + n), halfHeight, cell);
    std::copy(keep.begin(), keep.end(), out);
    return static_cast<int>(keep.size());
}
}
