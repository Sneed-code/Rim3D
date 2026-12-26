// The game's own casting motion (CastMotion.cpp) for the cloud's previews and the clipping check (casting.py):
//   g++ -std=c++20 -O2 -shared -fPIC -I game/Plugins/ColonySim/Source/ColonySim/Public tools/spellfx/cast_api.cpp
//       game/Plugins/ColonySim/Source/ColonySim/Private/{CastMotion,ArmPose}.cpp -o cast.so
#include "ColonySim/CastMotion.h"

#include <sstream>

using namespace colony::cast;
namespace {
struct Caster {
    Motion motion;
    Rig rig;
};
Frame frameOf(const double* m) { return Frame{{m[0], m[1], m[2]}, {m[3], m[4], m[5]}, {m[6], m[7], m[8]}, {m[9], m[10], m[11]}}; }
}  // namespace

extern "C" {
// names: with a space between; rest: 12 numbers a bone (place, x, y and z axis).
Caster* cast_new(const char* names, const int* parent, const double* rest, int bones) {
    Caster* c = new Caster;
    std::istringstream in(names);
    std::vector<std::string> all;
    for (std::string s; in >> s;) {
        all.push_back(s);
    }
    std::vector<Frame> r;
    for (int i = 0; i < bones; ++i) {
        r.push_back(frameOf(rest + 12 * i));
    }
    return c->rig.build(all, std::vector<int>(parent, parent + bones), r) ? c : nullptr;
}
// in: kind, on, power, swing, ball, way x3, go x3, heavy, left, both, speed, more, armed. out: the fire's middle from the right shoulder, any, the arms' weights, the right hand's goal.
void cast_step(Caster* c, const double* in, double seconds, double* out) {
    Input i;
    i.kind = static_cast<Kind>(static_cast<int>(in[0]));
    i.on = in[1] > 0.5;
    i.power = static_cast<float>(in[2]);
    i.swing = static_cast<float>(in[3]);
    i.ball = static_cast<float>(in[4]);
    i.way = {in[5], in[6], in[7]};
    i.go = {in[8], in[9], in[10]};
    i.heavy = static_cast<float>(in[11]);
    i.left = in[12] > 0.5;
    i.both = in[13] > 0.5;
    i.speed = static_cast<float>(in[14]);
    i.more = in[15] > 0.5;
    i.armed = in[16] > 0.5;
    const Pose& p = c->motion.step(i, static_cast<float>(seconds));
    const double o[] = {p.orb.x, p.orb.y, p.orb.z, p.any() ? 1.0 : 0.0, p.arm[0].weight, p.arm[1].weight, p.arm[1].hand.x, p.arm[1].hand.y, p.arm[1].hand.z};
    for (int k = 0; k < 9; ++k) {
        out[k] = o[k];
    }
}
// axes: ahead, right, up; bones changed in place.
void cast_apply(const Caster* c, const double* axes, double* bones, int count) {
    std::vector<Frame> b;
    for (int i = 0; i < count; ++i) {
        b.push_back(frameOf(bones + 12 * i));
    }
    c->rig.apply(c->motion.pose(), {axes[0], axes[1], axes[2]}, {axes[3], axes[4], axes[5]}, {axes[6], axes[7], axes[8]}, b);
    for (int i = 0; i < count; ++i) {
        const Frame& f = b[static_cast<size_t>(i)];
        const double v[12] = {f.at.x, f.at.y, f.at.z, f.x.x, f.x.y, f.x.z, f.y.x, f.y.y, f.y.z, f.z.x, f.z.y, f.z.z};
        std::copy(v, v + 12, bones + 12 * i);
    }
}
}
