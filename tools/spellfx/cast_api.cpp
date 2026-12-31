// The game's own casting motion (CastMotion.cpp) for the cloud's previews and the clipping check (casting.py):
//   g++ -std=c++20 -O2 -shared -fPIC -I game/Plugins/ColonySim/Source/ColonySim/Public tools/spellfx/cast_api.cpp
//       game/Plugins/ColonySim/Source/ColonySim/Private/{CastMotion,FloatMotion,ArmPose}.cpp -o cast.so
#include "ColonySim/CastMotion.h"
#include "ColonySim/FloatMotion.h"

#include <sstream>

using namespace colony::cast;
namespace {
struct Caster {
    Motion motion;
    FloatMotion air;
    LiftedGrit grit;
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
// A flurry's last kick: the left ankle to that height, as far as `share`.
void cast_kick(const Caster* c, const double* axes, double* bones, int count, int side, double high, double share) {
    std::vector<Frame> b;
    for (int i = 0; i < count; ++i) {
        b.push_back(frameOf(bones + 12 * i));
    }
    c->rig.kick(side, high, share, {axes[0], axes[1], axes[2]}, {axes[3], axes[4], axes[5]}, {axes[6], axes[7], axes[8]}, b);
    for (int i = 0; i < count; ++i) {
        const colony::arm::V3 all[] = {b[static_cast<size_t>(i)].at, b[static_cast<size_t>(i)].x, b[static_cast<size_t>(i)].y, b[static_cast<size_t>(i)].z};
        for (int k = 0; k < 4; ++k) {
            bones[12 * i + 3 * k] = all[k].x;
            bones[12 * i + 3 * k + 1] = all[k].y;
            bones[12 * i + 3 * k + 2] = all[k].z;
        }
    }
}
// axes: ahead, right, up; bones changed in place.
void cast_apply(const Caster* c, const double* axes, double* bones, int count) {
    std::vector<Frame> b;
    for (int i = 0; i < count; ++i) {
        b.push_back(frameOf(bones + 12 * i));
    }
    c->rig.hang(c->air.pose(), {axes[0], axes[1], axes[2]}, {axes[3], axes[4], axes[5]}, {axes[6], axes[7], axes[8]}, b);
    c->rig.apply(c->motion.pose(), {axes[0], axes[1], axes[2]}, {axes[3], axes[4], axes[5]}, {axes[6], axes[7], axes[8]}, b);
    for (int i = 0; i < count; ++i) {
        const Frame& f = b[static_cast<size_t>(i)];
        const double v[12] = {f.at.x, f.at.y, f.at.z, f.x.x, f.x.y, f.x.z, f.y.x, f.y.y, f.y.z, f.z.x, f.z.y, f.z.z};
        std::copy(v, v + 12, bones + 12 * i);
    }
}
// in: on, sinking, armed, room, ahead, right, up, left (s). Lying under whatever cast_step does.
void cast_float(Caster* c, const double* in, double seconds) {
    FloatInput i;
    i.on = in[0] > 0.5;
    i.sinking = in[1] > 0.5;
    i.armed = in[2] > 0.5;
    i.room = static_cast<float>(in[3]);
    i.ahead = static_cast<float>(in[4]);
    i.right = static_cast<float>(in[5]);
    i.up = static_cast<float>(in[6]);
    i.left = static_cast<float>(in[7]);
    c->air.step(i, static_cast<float>(seconds));
}
// in: on, x, y, floor, room, vx, vy. strong: a push of the air as they leave the ground or touch it (0: none). out: up to 54 rows of place x3, axis x3, turn, size (as it shows), kind; how many.
int cast_grit(Caster* c, const double* in, double seconds, double strong, double* out) {
    const auto f = [in](int k) { return static_cast<float>(in[k]); };
    if (strong > 0.0) {
        c->grit.gust(f(1), f(2), f(3), static_cast<float>(strong));
    }
    c->grit.step(in[0] > 0.5, f(1), f(2), f(3), f(4), f(5), f(6), static_cast<float>(seconds));
    int n = 0;
    for (const LiftedBit& b : c->grit.bits()) {
        const double row[9] = {b.x, b.y, b.z, b.ax, b.ay, b.az, b.turn, b.size * b.shown, static_cast<double>(b.kind)};
        std::copy(row, row + 9, out + 9 * n++);
    }
    return n;
}
}
