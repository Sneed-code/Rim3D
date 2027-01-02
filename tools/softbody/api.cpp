// The game's own soft-part movement (SoftSwing.cpp) for swing.py: a path in, the drawn offsets out.
#include "ColonySim/SoftSwing.h"

using namespace colony;
namespace {
arm::V3 vecOf(const double* v) { return {v[0], v[1], v[2]}; }
}  // namespace
extern "C" {
double ss_mass(double size, double weight) { return soft::breastMass(size, weight); }
void ss_spring(double loose, double mass, double* out) {
    const soft::Spring s = soft::breastSpring(loose, mass);
    out[0] = s.stiffness, out[1] = s.damping, out[2] = s.room;
}
void ss_middle(double shoulders, double mass, double* out) {
    const arm::V3 m = soft::breastMiddle(shoulders, mass);
    out[0] = m.x, out[1] = m.y, out[2] = m.z;
}
// n frames of `dt`: place, ahead and up (3 numbers each, cm).
void ss_run(int n, double dt, const double* spring, const double* place, const double* ahead, const double* up, double* out) {
    soft::Swing s;
    for (int i = 0; i < n; ++i) {
        const arm::V3 d = soft::swing(s, {spring[0], spring[1], spring[2]}, vecOf(place + 3 * i), vecOf(ahead + 3 * i), vecOf(up + 3 * i), dt);
        out[3 * i] = d.x, out[3 * i + 1] = d.y, out[3 * i + 2] = d.z;
    }
}
}
