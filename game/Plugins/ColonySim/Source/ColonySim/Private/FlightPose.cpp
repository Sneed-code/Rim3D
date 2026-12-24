// The body and the wings of a flyer, posed by rule (docs/design/flight.md "The pose").
#include "ColonySim/FlightPose.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Snapshot.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace colony {

namespace {

constexpr float kPosePi = 3.14159265f;
constexpr float kPoseDeg = kPosePi / 180.0f;
constexpr float kPoseWrist = 0.7f;  // how far a wrist bends sideways

struct PoseJoint {
    const char* name;
    int parent;
    PoseVec at;
};
// The creator's rig at rest (tools/makehuman), metres.
constexpr PoseJoint kPoseRig[kPoseBones] = {
    {"pelvis", -1, {0.0f, -0.0217f, 0.8081f}},         {"spine_01", 0, {0.0f, 0.0229f, 0.8780f}},
    {"spine_02", 1, {0.0f, 0.0016f, 0.9389f}},         {"spine_03", 2, {0.0f, -0.0109f, 1.0256f}},
    {"neck_01", 3, {0.0f, 0.0010f, 1.3146f}},          {"head", 4, {0.0f, -0.0403f, 1.4257f}},
    {"clavicle_l", 3, {0.0229f, -0.0203f, 1.2463f}},   {"upperarm_l", 6, {0.1537f, -0.0205f, 1.2313f}},
    {"lowerarm_l", 7, {0.3080f, -0.0242f, 1.0630f}},   {"hand_l", 8, {0.4154f, -0.1551f, 0.9453f}},
    {"thigh_l", 0, {0.0940f, -0.0164f, 0.7963f}},      {"calf_l", 10, {0.1327f, -0.0469f, 0.4515f}},
    {"foot_l", 11, {0.1616f, -0.0271f, 0.0668f}},      {"ball_l", 12, {0.1682f, -0.1333f, 0.0106f}},
    {"clavicle_r", 3, {-0.0229f, -0.0203f, 1.2463f}},  {"upperarm_r", 14, {-0.1537f, -0.0205f, 1.2313f}},
    {"lowerarm_r", 15, {-0.3080f, -0.0242f, 1.0630f}}, {"hand_r", 16, {-0.4154f, -0.1551f, 0.9453f}},
    {"thigh_r", 0, {-0.0940f, -0.0164f, 0.7963f}},     {"calf_r", 18, {-0.1327f, -0.0469f, 0.4515f}},
    {"foot_r", 19, {-0.1616f, -0.0271f, 0.0668f}},     {"ball_r", 20, {-0.1682f, -0.1333f, 0.0106f}},
};

// The way a shaft lies in the closed right hand, towards the thumb, with the body at rest.
constexpr PoseVec kPoseFist{0.39f, -0.84f, 0.38f};

int poseAt(PoseBone b) { return static_cast<int>(b); }

float poseClamp(float v, float low, float high) { return std::min(std::max(v, low), high); }
// 0 below a, 1 above b, smooth between.
float poseEase(float v, float a, float b) {
    const float t = poseClamp((v - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
float poseMix(float a, float b, float t) { return a + (b - a) * t; }

PoseVec operator+(const PoseVec& a, const PoseVec& b) { return PoseVec{a.x + b.x, a.y + b.y, a.z + b.z}; }
PoseVec operator-(const PoseVec& a, const PoseVec& b) { return PoseVec{a.x - b.x, a.y - b.y, a.z - b.z}; }
PoseVec operator*(const PoseVec& a, float s) { return PoseVec{a.x * s, a.y * s, a.z * s}; }
float poseLen(const PoseVec& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
PoseVec poseUnit(const PoseVec& a) { return a * (1.0f / std::max(1.0e-6f, poseLen(a))); }
PoseVec poseCross(const PoseVec& a, const PoseVec& b) { return PoseVec{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float poseDot(const PoseVec& a, const PoseVec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

PoseTurn poseUnit(const PoseTurn& q) {
    const float n = 1.0f / std::max(1.0e-6f, std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w));
    return PoseTurn{q.x * n, q.y * n, q.z * n, q.w * n};
}
PoseTurn poseAbout(const PoseVec& axis, float angle) {
    const PoseVec a = poseUnit(axis);
    const float s = std::sin(angle * 0.5f);
    return PoseTurn{a.x * s, a.y * s, a.z * s, std::cos(angle * 0.5f)};
}
PoseTurn poseX(float angle) { return poseAbout(PoseVec{1.0f, 0.0f, 0.0f}, angle); }
PoseTurn poseY(float angle) { return poseAbout(PoseVec{0.0f, 1.0f, 0.0f}, angle); }
PoseTurn poseBlend(const PoseTurn& a, const PoseTurn& b, float t) {
    if (t <= 0.0f) {
        return a;
    }
    const float side = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f ? -t : t;
    const float keep = 1.0f - t;
    return poseUnit(PoseTurn{a.x * keep + b.x * side, a.y * keep + b.y * side, a.z * keep + b.z * side, a.w * keep + b.w * side});
}
// The least turn that brings `from` onto `to`.
PoseTurn poseSwing(const PoseVec& from, const PoseVec& to) {
    const PoseVec a = poseUnit(from);
    const PoseVec b = poseUnit(to);
    const PoseVec c = poseCross(a, b);
    return poseUnit(PoseTurn{c.x, c.y, c.z, 1.0f + poseDot(a, b) + 1.0e-6f});
}
// The turn whose own axes are x, y, z (unit, square to each other).
PoseTurn poseAxes(const PoseVec& x, const PoseVec& y, const PoseVec& z) {
    const float trace = x.x + y.y + z.z;
    PoseTurn q;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q = PoseTurn{(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s};
    } else if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1.0f + x.x - y.y - z.z) * 2.0f;
        q = PoseTurn{0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    } else if (y.y > z.z) {
        const float s = std::sqrt(1.0f + y.y - x.x - z.z) * 2.0f;
        q = PoseTurn{(y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s};
    } else {
        const float s = std::sqrt(1.0f + z.z - x.x - y.y) * 2.0f;
        q = PoseTurn{(z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s};
    }
    return poseUnit(q);
}

// ---- The wings (the numbers are tools/harpy/wings.py's) ----

constexpr int kWingGuides = 8;
struct WingSeat {
    int arm;
    float along;
};
constexpr WingSeat kWingSeats[kWingGuides] = {{0, 0.45f}, {1, 0.02f}, {1, 0.48f}, {1, 0.92f}, {2, 0.06f}, {2, 0.36f}, {2, 0.68f}, {2, 1.0f}};
constexpr float kWingFeather[kWingGuides] = {0.56f, 0.80f, 0.97f, 1.12f, 1.26f, 1.36f, 1.36f, 1.20f};

// A wing's shape before it is a pose: the arm's joints, the plane each part of it lies in, and each guide's angles (degrees).
struct WingShape {
    std::array<PoseVec, 4> joint{};
    std::array<PoseTurn, 3> armPlane{};
    std::array<PoseTurn, kWingGuides> plane{};
    std::array<float, kWingGuides> turn{};  // in the plane, from straight back outward
    std::array<float, kWingGuides> roll{};
    std::array<float, kWingGuides> bend{};  // of the outer half, up
    std::array<float, kWingGuides> hook{};  // of the outer half, sideways
};

WingShape wingFlat(const std::array<PoseVec, 4>& joints, const std::array<float, kWingGuides>& turns) {
    WingShape s;
    s.joint = joints;
    s.turn = turns;
    return s;
}

// Spread: gliding. Half: the hand swept back, a fast glide or the middle of the upstroke. Stoop: drawn in for a dive.
const WingShape kWingSpread = wingFlat({{{0.0f, 0.0f, 0.0f}, {0.20f, 0.05f, 0.09f}, {0.68f, 0.0f, 0.22f}, {1.02f, 0.06f, 0.17f}}},
                                       {{-6.0f, 0.0f, 4.0f, 10.0f, 20.0f, 38.0f, 57.0f, 76.0f}});
const WingShape kWingHalf = wingFlat({{{0.0f, 0.0f, 0.0f}, {0.155f, 0.14f, 0.075f}, {0.615f, -0.045f, 0.155f}, {0.865f, 0.195f, 0.115f}}},
                                     {{-6.0f, -1.0f, 3.0f, 8.0f, 14.0f, 23.0f, 33.0f, 43.0f}});
const WingShape kWingStoop = wingFlat({{{0.0f, 0.0f, 0.0f}, {0.10f, 0.19f, 0.055f}, {0.40f, -0.20f, 0.105f}, {0.50f, 0.135f, 0.075f}}},
                                      {{-5.0f, -2.0f, 1.0f, 3.0f, 5.0f, 7.0f, 9.0f, 11.0f}});

WingShape wingOnGround(const std::array<PoseVec, 4>& joints, const std::array<float, kWingGuides>& turns, float tilt,
                       const std::array<float, kWingGuides>& roll, const std::array<float, kWingGuides>& bend, const std::array<float, kWingGuides>& hook) {
    WingShape s = wingFlat(joints, turns);
    s.armPlane.fill(poseX(tilt * kPoseDeg));
    s.plane.fill(poseX(tilt * kPoseDeg));
    s.roll = roll;
    s.bend = bend;
    s.hook = hook;
    return s;
}
const WingShape kWingFolded = wingOnGround({{{0.0f, 0.0f, 0.0f}, {0.075f, 0.100f, -0.090f}, {0.245f, 0.080f, 0.455f}, {0.395f, 0.0f, 0.195f}}},
                                           {{-5.0f, -3.0f, -1.0f, 1.0f, 2.0f, 2.0f, 1.0f, -1.0f}}, -88.0f,
                                           {{-16.0f, -10.0f, -2.0f, 8.0f, 18.0f, 27.0f, 36.0f, 46.0f}}, {{4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 8.0f, 7.0f, 6.0f}},
                                           {{2.0f, 2.0f, 0.0f, -4.0f, -8.0f, -11.0f, -14.0f, -16.0f}});
const WingShape kWingTight = wingOnGround({{{0.0f, 0.0f, 0.0f}, {0.045f, 0.085f, -0.100f}, {0.120f, 0.105f, 0.330f}, {0.235f, 0.060f, 0.080f}}},
                                          {{-9.0f, -7.0f, -5.0f, -4.0f, -3.0f, -2.0f, -1.0f, 0.0f}}, -90.0f,
                                          {{-8.0f, -4.0f, 0.0f, 4.0f, 9.0f, 13.0f, 17.0f, 21.0f}}, {{2.0f, 2.0f, 3.0f, 3.0f, 3.0f, 3.0f, 3.0f, 3.0f}},
                                          {{4.0f, 4.0f, 3.0f, 1.0f, -1.0f, -3.0f, -4.0f, -5.0f}});

// Between two shapes: the arm's parts keep their length on the way.
WingShape wingMix(const WingShape& a, const WingShape& b, float t) {
    WingShape s;
    for (size_t i = 0; i < 3; ++i) {
        const PoseVec da = a.joint[i + 1] - a.joint[i];
        const PoseVec db = b.joint[i + 1] - b.joint[i];
        const float la = poseLen(da);
        const float lb = poseLen(db);
        const PoseTurn way = poseBlend(PoseTurn{}, poseSwing(da, db), t);
        s.joint[i + 1] = s.joint[i] + poseUnit(way.turn(da)) * poseMix(la, lb, t);
        s.armPlane[i] = poseBlend(a.armPlane[i], b.armPlane[i], t);
    }
    for (size_t g = 0; g < kWingGuides; ++g) {
        s.plane[g] = poseBlend(a.plane[g], b.plane[g], t);
        s.turn[g] = poseMix(a.turn[g], b.turn[g], t);
        s.roll[g] = poseMix(a.roll[g], b.roll[g], t);
        s.bend[g] = poseMix(a.bend[g], b.bend[g], t);
        s.hook[g] = poseMix(a.hook[g], b.hook[g], t);
    }
    return s;
}

PoseTurn wingFrame(const PoseVec& along, const PoseVec& up) {
    const PoseVec y = poseUnit(along);
    const PoseVec z = poseUnit(up - y * poseDot(up, y));
    return poseAxes(poseCross(y, z), y, z);
}

void wingBones(const WingShape& s, WingPose& out) {
    const PoseVec up{0.0f, 0.0f, 1.0f};
    for (size_t i = 0; i < 3; ++i) {
        out.at[i] = s.joint[i];
        out.turn[i] = wingFrame(s.joint[i + 1] - s.joint[i], s.armPlane[i].turn(up));
    }
    for (size_t g = 0; g < kWingGuides; ++g) {
        const auto arm = static_cast<size_t>(kWingSeats[g].arm);
        const PoseVec root = s.joint[arm] + (s.joint[arm + 1] - s.joint[arm]) * kWingSeats[g].along;
        const float a = s.turn[g] * kPoseDeg;
        const PoseVec ahead = s.plane[g].turn(PoseVec{std::sin(a), std::cos(a), 0.0f});
        const PoseTurn r = poseAbout(ahead, s.roll[g] * kPoseDeg) * wingFrame(ahead, s.plane[g].turn(up));
        out.at[3 + g] = root;
        out.turn[3 + g] = r;
        out.at[3 + kWingGuides + g] = root + ahead * (kWingFeather[g] * 0.5f);
        out.turn[3 + kWingGuides + g] =
            poseAbout(r.turn(up), -s.hook[g] * kPoseDeg) * poseAbout(r.turn(PoseVec{1.0f, 0.0f, 0.0f}), s.bend[g] * kPoseDeg) * r;
    }
}

// The arm and each guide turned about the shoulder: `up[i]` radians the parts are raised, `nose` how far the plane is tipped
// (positive: the trailing edge up), more so toward the tip by `twist`.
void wingRaise(WingShape& s, const std::array<float, 3>& up, float nose, float twist) {
    std::array<PoseVec, 4> joint{};
    for (size_t i = 0; i < 3; ++i) {
        const PoseTurn part = poseX(nose) * poseY(-up[i]);
        joint[i + 1] = joint[i] + part.turn(s.joint[i + 1] - s.joint[i]);
        s.armPlane[i] = part;
    }
    for (size_t g = 0; g < kWingGuides; ++g) {
        const float out = static_cast<float>(g) / static_cast<float>(kWingGuides - 1);
        // Between the arm's parts the plane goes over smoothly.
        const float raised = out < 0.4f ? poseMix(up[0], up[1], out / 0.4f) : poseMix(up[1], up[2], (out - 0.4f) / 0.6f);
        s.plane[g] = poseX(nose + twist * out) * poseY(-raised);
    }
    s.joint = joint;
}

// ---- The soft beat: a wave that starts at the shoulder and runs out to the tips ----

// Beats a second drawn softly: gliding, and what full strength adds.
constexpr float kSoftBeat = 1.05f;
constexpr float kSoftBeatFlap = 0.80f;
// The down stroke takes 55% of the beat: how far the even turn is held back for it, radians.
constexpr float kSoftLean = 0.157f;
// How far behind the shoulder the tip is, radians; and how far each moves, times the stroke.
constexpr float kSoftBehind = 1.45f;
constexpr float kSoftRoot = 0.48f;
constexpr float kSoftTip = 1.12f;
// The stroke goes further up than down, so that the feathers clear her arms, her legs and what she holds.
constexpr float kSoftHigh = 0.24f;
// Where each of the arm's three parts is on the way out to the tip.
constexpr std::array<float, 3> kSoftParts{0.12f, 0.42f, 0.74f};

// Where a place `out` of the way along the wing (0 the shoulder, 1 the tip) is in its beat.
struct SoftBeat {
    float turn = 0.0f;    // radians, 0 at the top of the stroke
    float effort = 0.0f;

    SoftBeat behind(float radians) const { return SoftBeat{turn - radians, effort}; }
    float high() const { return std::cos(turn) * effort; }  // 1 at the top, -1 at the bottom
    float push() const { return std::sin(turn) * effort; }  // 1 going down, -1 going up
    // Going down and going up, each swelling and fading without a corner.
    float down() const { return half(std::sin(turn)); }
    float rise() const { return half(-std::sin(turn)); }

private:
    float half(float s) const { return 0.25f * (1.0f + s) * (1.0f + s) * effort; }
};

SoftBeat softBeatAt(float beat, float effort) {
    const float even = 2.0f * kPosePi * beat;
    return SoftBeat{even - kSoftLean * (1.0f - std::cos(even)), effort};
}

float softBehind(float out) { return kSoftBehind * out * (0.6f + 0.4f * out); }

// wingRaise for the soft beat: every part and every guide at its own moment of the wave. `rest` is how the parts are raised
// without a beat, as wingRaise has them; `nose` the plane's tip without one.
void wingWave(WingShape& s, const std::array<float, 3>& rest, const SoftBeat& beat, float stroke, float nose) {
    const auto raised = [&](float out) {
        return stroke * poseMix(kSoftRoot, kSoftTip, out) * beat.behind(softBehind(out)).high();
    };
    // Down: the leading edge dips. Up: the other way, and more of both toward the tip.
    const auto tipped = [&](float out) {
        const SoftBeat here = beat.behind(softBehind(out));
        return nose + here.down() * (0.17f + 0.13f * out) - here.rise() * (0.21f + 0.15f * out);
    };
    std::array<PoseVec, 4> joint{};
    for (size_t i = 0; i < 3; ++i) {
        const PoseTurn part = poseX(tipped(kSoftParts[i])) * poseY(-(rest[i] + raised(kSoftParts[i])));
        joint[i + 1] = joint[i] + part.turn(s.joint[i + 1] - s.joint[i]);
        s.armPlane[i] = part;
    }
    for (size_t g = 0; g < kWingGuides; ++g) {
        const float out = static_cast<float>(g) / static_cast<float>(kWingGuides - 1);
        const float held = out < 0.4f ? poseMix(rest[0], rest[1], out / 0.4f) : poseMix(rest[1], rest[2], (out - 0.4f) / 0.6f);
        s.plane[g] = poseX(tipped(out)) * poseY(-(held + raised(out)));
    }
    s.joint = joint;
}

}  // namespace

float softBeat(float beat, float flap, float seconds) {
    const float next = beat + (kSoftBeat + kSoftBeatFlap * poseClamp(flap, 0.0f, 1.0f)) * std::max(0.0f, seconds);
    return next - std::floor(next);
}

const char* poseBoneName(int bone) { return bone >= 0 && bone < kPoseBones ? kPoseRig[bone].name : ""; }
int poseBoneParent(int bone) { return bone >= 0 && bone < kPoseBones ? kPoseRig[bone].parent : -1; }
PoseVec FlightPoser::jointAtRest(int bone) { return bone >= 0 && bone < kPoseBones ? kPoseRig[bone].at : PoseVec{}; }

PoseTurn PoseTurn::operator*(const PoseTurn& o) const {
    return PoseTurn{w * o.x + x * o.w + y * o.z - z * o.y, w * o.y - x * o.z + y * o.w + z * o.x, w * o.z + x * o.y - y * o.x + z * o.w,
                    w * o.w - x * o.x - y * o.y - z * o.z};
}

PoseVec PoseTurn::turn(const PoseVec& v) const {
    const PoseVec u{x, y, z};
    const PoseVec t = poseCross(u, v) * 2.0f;
    return v + t * w + poseCross(u, t);
}

// A piece of motion capture (tools/harpy/flight_clips.py): each bone's turn against its parent.
struct FlightPoser::Take {
    float rate = 30.0f;
    float from = 0.0f;
    size_t frames = 0;
    std::array<std::vector<PoseVec>, kPoseBones> bones;  // rotation vectors, radians

    PoseTurn at(int bone, float seconds) const {
        const std::vector<PoseVec>& keys = bones[static_cast<size_t>(bone)];
        if (keys.empty()) {
            return PoseTurn{};
        }
        const float f = poseClamp((seconds - from) * rate, 0.0f, static_cast<float>(keys.size() - 1));
        const size_t i = std::min(static_cast<size_t>(f), keys.size() - 1);
        const size_t j = std::min(i + 1, keys.size() - 1);
        const PoseVec v = keys[i] + (keys[j] - keys[i]) * (f - static_cast<float>(i));
        return poseAbout(v, poseLen(v));
    }
};

FlightPoser::FlightPoser(const DefDatabase& defs) {
    const auto load = [&defs](const char* name) {
        auto take = std::make_unique<Take>();
        const Def* def = defs.find("FlightClips", name);
        if (def == nullptr) {
            return take;
        }
        take->rate = std::max(1.0f, static_cast<float>(def->number("rate", 30.0)));
        take->from = static_cast<float>(def->number("from", 0.0));
        for (int b = 0; b < kPoseBones; ++b) {
            const std::string path = std::string("bones.") + kPoseRig[b].name;
            std::vector<PoseVec>& keys = take->bones[static_cast<size_t>(b)];
            for (size_t i = 0; i + 2 < def->count(path.c_str()); i += 3) {
                const auto axis = [&](size_t k) { return static_cast<float>(def->numberAt(path.c_str(), i + k)) * kPoseDeg; };
                keys.push_back(PoseVec{axis(0), axis(1), axis(2)});
            }
            take->frames = std::max(take->frames, keys.size());
        }
        return take;
    };
    kick_ = load("Flight_Kick");
    swing_ = load("Flight_Blow");
}

FlightPoser::~FlightPoser() = default;

const WingPose& FlightPoser::wingAtRest() {
    static const WingPose rest = [] {
        WingPose p;
        wingBones(kWingSpread, p);
        return p;
    }();
    return rest;
}

const char* wingBoneName(int bone) {
    static constexpr const char* kNames[kWingBones] = {"wing_01", "wing_02", "wing_03", "quill_0", "quill_1", "quill_2", "quill_3", "quill_4", "quill_5", "quill_6", "quill_7",
                                                      "quilltip_0", "quilltip_1", "quilltip_2", "quilltip_3", "quilltip_4", "quilltip_5", "quilltip_6", "quilltip_7"};
    return bone >= 0 && bone < kWingBones ? kNames[bone] : "";
}

void FlightPoser::foldedWing(float tight, WingPose& out) { wingBones(wingMix(kWingFolded, kWingTight, poseClamp(tight, 0.0f, 1.0f)), out); }

void FlightPoser::pose(const FlightPoseIn& in, FlightPose& out) const {
    // How much of a strike it is now: the body comes round for it, the blow falls, the body goes back to flying.
    const bool feet = in.attack == FlightAttack::Talons || in.attack == FlightAttack::Grab;
    const bool blade = in.attack == FlightAttack::Weapon;
    const float strike = feet || blade ? poseEase(in.blow, -0.80f, -0.38f) * (1.0f - poseEase(in.blow, 0.14f, 0.75f)) : 0.0f;
    const float prone = poseEase(in.pitch, 0.3f, 1.25f);
    const float landing = in.phase == FlightPhase::Land ? poseEase(4.0f - in.lift, 0.0f, 3.0f) * (1.0f - prone * 0.6f) : 0.0f;
    const float grounded = 1.0f - poseEase(in.lift, 0.0f, 0.9f);  // the feet are where the ground is
    const bool leaping = in.phase == FlightPhase::TakeOff;
    const float crouch = leaping ? poseEase(in.seconds, 0.0f, 0.22f) * (1.0f - poseEase(in.seconds, 0.24f, 0.38f)) : 0.0f;
    const float thrust = leaping ? poseEase(in.seconds, 0.24f, 0.36f) * (1.0f - poseEase(in.seconds, 0.50f, 0.95f)) : 0.0f;
    const float carries = poseClamp(in.carries, 0.0f, 1.0f);

    // The beat: down in a little over half of it, up in the rest with the hand drawn in.
    const float b = in.beat - std::floor(in.beat);
    const float round = b < 0.55f ? 0.5f * b / 0.55f : 0.5f + 0.5f * (b - 0.55f) / 0.45f;
    const float effort = std::pow(poseClamp(in.flap, 0.0f, 1.0f), 0.7f);
    const float wave = std::cos(2.0f * kPosePi * round);
    const float down = std::max(0.0f, std::sin(2.0f * kPosePi * round)) * effort;
    const float rise = std::max(0.0f, -std::sin(2.0f * kPosePi * round)) * effort;
    // The soft flight, and how loose the body hangs in it: not in a blow, a leap or a landing.
    const SoftBeat soft = softBeatAt(b, effort);
    const float busy = std::max(std::max(strike, landing), std::max(std::max(crouch, thrust), grounded));
    const float loose = in.soft ? 1.0f - busy : 0.0f;
    const float push = in.soft ? soft.push() : down - rise;  // the body sinks into the up stroke and is carried by the down stroke
    const auto drift = [&](float rate, float from) { return std::sin(in.time * rate + from); };

    // ---- The trunk ----
    float lean = in.pitch - in.slope * prone * 0.9f;
    lean = poseMix(lean, 0.10f, landing);
    lean = poseMix(lean, blade ? 0.95f : (in.attack == FlightAttack::Grab ? 0.36f : 0.40f), strike);
    lean = poseMix(lean, std::min(lean, 1.05f), carries);
    lean = lean + 0.62f * crouch - 0.10f * thrust;
    const auto take = [&](const Take& t, PoseBone bone, float share) { return poseBlend(PoseTurn{}, t.at(poseAt(bone), in.blow), share * strike); };
    const Take& clip = blade ? *swing_ : *kick_;
    std::array<PoseTurn, kPoseBones> local{};
    local[0] = poseY(-in.bank) * poseX(lean) * take(clip, PoseBone::Pelvis, blade ? 0.35f : 0.8f);
    const float arch = -0.10f * prone + 0.045f * (down - rise) + 0.12f * crouch + 0.05f * landing;
    // Loose, each beat runs down the back from the wings, and the hips swing out of a turn under the chest.
    const float outside = 0.30f * poseClamp(in.bank, -0.9f, 0.9f) * loose;
    if (in.soft) {
        local[0] = local[0] * poseY(-outside) * poseX(-0.05f * soft.behind(1.5f).push() * loose);
    }
    float behind = 1.1f;
    for (const PoseBone bone : {PoseBone::Spine1, PoseBone::Spine2, PoseBone::Spine3}) {
        const float held = -0.10f * prone * (1.0f - 0.55f * loose) + 0.12f * crouch + 0.05f * landing;
        const float bent = in.soft ? held + poseMix(0.045f, 0.065f, loose) * soft.behind(behind * loose).push() : arch;
        behind -= 0.45f;
        local[static_cast<size_t>(bone)] = poseX(bent * (1.0f - strike)) * take(clip, bone, blade ? 1.0f : 0.7f);
        if (in.soft) {
            local[static_cast<size_t>(bone)] = poseY(outside / 3.0f) * local[static_cast<size_t>(bone)];
        }
    }
    // It looks where it goes; before a blow, at whom it is for.
    const PoseTurn chest = local[0] * local[1] * local[2] * local[3];
    const PoseVec faced = poseY(-in.bank).back().turn(chest.turn(PoseVec{0.0f, -1.0f, 0.0f}));
    const float chestLean = std::atan2(-faced.z, -faced.y);
    const float look = poseMix(0.12f - in.slope * 0.75f, 0.55f, strike);
    const float nod = poseClamp(look - chestLean, -1.25f, 0.45f);
    local[4] = poseX(nod * 0.45f);
    local[5] = poseX(nod * 0.55f);

    // ---- The legs: trailing, hanging, reaching for the ground, or kicking as somebody really did ----
    for (int side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;
        const size_t thigh = side == 0 ? 10 : 18;
        const float sway = 0.07f * std::sin(2.0f * kPosePi * b - 1.1f + 0.35f * way) * effort;
        float hip = poseMix(-0.42f + 0.10f * way, 0.10f + 0.05f * way, prone) + sway;
        float knee = poseMix(0.85f - 0.12f * way, 0.30f + 0.09f * way, prone) - 0.5f * sway;
        float ankle = poseMix(0.60f, 1.00f, prone);
        float wide = 0.02f + 0.05f * (1.0f - prone);
        if (loose > 0.0f) {
            // They hang from the hips, one lower than the other, and each joint follows the one above it a little later.
            const float later = 0.30f * way;
            const float hipLoose = poseMix(-0.34f + 0.13f * way, -0.27f + 0.05f * way, prone) + 0.09f * soft.behind(1.9f + later).push() + 0.035f * drift(0.9f, 1.3f * way);
            const float kneeLoose = poseMix(0.92f - 0.16f * way, 0.32f + 0.06f * way, prone) + 0.10f * soft.behind(2.8f + later).push() + 0.05f * drift(0.7f, 2.0f + way);
            const float ankleLoose = poseMix(0.55f, 0.82f, prone) + 0.12f * soft.behind(3.6f + later).push() + 0.05f * drift(1.1f, 0.6f * way);
            hip = poseMix(hip, hipLoose, loose);
            knee = poseMix(knee, kneeLoose, loose);
            ankle = poseMix(ankle, ankleLoose, loose);
            wide = poseMix(wide, 0.045f + 0.03f * (1.0f - prone) + 0.012f * drift(0.6f, way), loose);
        }
        const auto toward = [&](float h, float k, float a, float w, float t) {
            hip = poseMix(hip, h, t);
            knee = poseMix(knee, k, t);
            ankle = poseMix(ankle, a, t);
            wide = poseMix(wide, w, t);
        };
        toward(-0.62f - 0.4f * poseClamp(lean, 0.0f, 1.0f), 0.62f, 0.45f, 0.09f, carries);
        toward(-0.85f + 0.06f * way, 0.62f, 0.05f, 0.07f, landing);
        toward(-1.25f, 1.85f, 0.0f, 0.10f, crouch);
        if (crouch > 0.0f) {
            ankle = poseMix(ankle, 1.25f - 1.85f - lean, crouch);  // the soles flat on the ground
        }
        toward(0.12f, 0.10f, 1.05f, 0.03f, thrust);
        const PoseTurn rule[4] = {poseY(-way * wide) * poseX(hip), poseX(knee), poseX(ankle), poseX(0.25f * prone)};
        for (size_t i = 0; i < 4; ++i) {
            const float share = feet ? strike : 0.0f;
            local[thigh + i] = poseBlend(rule[i], kick_->at(static_cast<int>(thigh + i), in.blow), share);
        }
    }

    // ---- The arms: back along the body, or the weapon's ready beside it ----
    for (int side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;
        const size_t clavicle = side == 0 ? 6 : 14;
        const float armed = side == 1 ? poseClamp(in.armed, 0.0f, 1.0f) : 0.0f;
        const float lifted = 0.06f * push;
        const auto between = [&](const PoseVec& p, const PoseVec& q, float t) { return poseUnit(p + (q - p) * t); };
        PoseVec upper = between(PoseVec{0.55f, 0.10f, -0.83f}, PoseVec{0.40f, 0.34f, -0.85f}, prone);
        PoseVec lower = between(PoseVec{0.40f, -0.38f, -0.83f}, PoseVec{0.22f, 0.02f, -0.97f}, prone);
        if (loose > 0.0f) {
            // Loose at the shoulder and the elbow: they hang a little under her, the forearms trailing after the beat.
            const float later = 0.35f * way;
            const float swing = 0.10f * soft.behind(1.2f + later).push() + 0.03f * drift(0.8f, 0.9f * way);
            const float trail = 0.16f * soft.behind(2.1f + later).push() + 0.05f * drift(0.65f, 1.7f * way);
            upper = between(upper, PoseVec{0.36f, -0.06f + 0.05f * way + swing, -0.90f}, loose);
            lower = between(lower, PoseVec{0.10f + 0.03f * way, -0.36f + 0.08f * way + trail, -0.90f}, loose);
        }
        upper = between(upper, between(PoseVec{0.42f, 0.30f, -0.86f}, PoseVec{0.34f, 0.0f, -0.92f}, loose), armed);
        // The hand with the weapon hangs below the chest whichever way she lies, so that a shaft points where she goes.
        const PoseVec hangs = chest.back().turn(PoseVec{-0.16f, -0.22f - 0.20f * loose, -0.95f});
        lower = between(lower, PoseVec{-hangs.x, hangs.y, hangs.z}, armed);
        upper = between(upper, PoseVec{0.60f, 0.55f, -0.58f}, crouch);
        const float aside = feet ? armed * strike : 0.0f;  // the shaft passes beside whoever the feet are for
        upper = between(upper, PoseVec{0.92f, 0.12f, -0.36f}, aside);
        upper.z += lifted;
        upper.x *= way;
        lower.x *= way;
        const PoseVec restUpper = kPoseRig[clavicle + 2].at - kPoseRig[clavicle + 1].at;
        const PoseVec restLower = kPoseRig[clavicle + 3].at - kPoseRig[clavicle + 2].at;
        const PoseTurn up = poseSwing(restUpper, upper);
        const PoseTurn fore = poseSwing(restLower, lower);
        PoseTurn hand;
        if (armed > 0.0f) {
            // The wrist brings the shaft in line with the way she goes, as far as a wrist can.
            const PoseTurn arm = chest * fore;
            const PoseVec shaft = arm.turn(kPoseFist);
            const PoseVec go{0.0f, -std::cos(in.slope), std::sin(in.slope)};
            const float apart = std::acos(poseClamp(shaft.x * go.x + shaft.y * go.y + shaft.z * go.z, -1.0f, 1.0f));
            const float share = armed * std::min(1.0f, kPoseWrist / std::max(apart, 0.01f));
            hand = arm.back() * poseSwing(shaft, between(shaft, go, share)) * arm;
        }
        const PoseTurn rule[4] = {PoseTurn{}, up, up.back() * fore, hand};
        for (size_t i = 0; i < 4; ++i) {
            local[clavicle + i] = poseBlend(rule[i], clip.at(static_cast<int>(clavicle + i), in.blow), strike * (blade ? 1.0f : 0.55f * (1.0f - armed)));
        }
    }

    for (int i = 0; i < kPoseBones; ++i) {
        const auto bone = static_cast<size_t>(i);
        const int parent = kPoseRig[i].parent;
        out.bone[bone] = parent < 0 ? local[bone] : out.bone[static_cast<size_t>(parent)] * local[bone];
    }

    // ---- Where the hips are: over the ground while it stands on it, in reach of whom it strikes, else at their own height ----
    std::array<PoseVec, 2> ankleAt{};
    float lowest = 1.0f;
    for (int side = 0; side < 2; ++side) {
        const int thigh = side == 0 ? 10 : 18;
        PoseVec at = out.bone[0].turn(kPoseRig[thigh].at - kPoseRig[0].at);
        for (int i = thigh; i < thigh + 2; ++i) {
            at = at + out.bone[static_cast<size_t>(i)].turn(kPoseRig[i + 1].at - kPoseRig[i].at) * in.legs;
        }
        ankleAt[static_cast<size_t>(side)] = at;
        const PoseTurn& sole = out.bone[static_cast<size_t>(thigh) + 2];
        lowest = std::min(lowest, at.z + std::min(sole.turn(PoseVec{0.0f, 0.03f, -0.067f - in.heel}).z, sole.turn(PoseVec{0.0f, -0.15f, -0.067f - in.heel}).z));
    }
    const PoseVec middle = (ankleAt[0] + ankleAt[1]) * 0.5f;
    PoseVec hips{0.0f, 0.0f, 0.02f + 0.76f * in.legs + in.heel - 0.045f * push};
    hips = hips + (PoseVec{0.0f, 0.02f, -0.12f} - middle - hips) * carries;
    if (feet) {
        hips = hips + (PoseVec{0.0f, -0.62f, 0.0f} - middle - hips) * strike;
    }
    hips.z = poseMix(hips.z, -lowest, grounded);
    out.hips = hips;
    out.foot[0] = hips + ankleAt[0];
    out.foot[1] = hips + ankleAt[1];

    // ---- The wings: level with the air it moves through, however the body hangs under them ----
    const PoseTurn& back = out.bone[static_cast<size_t>(PoseBone::Spine3)];
    const PoseVec backFaced = poseY(-in.bank).back().turn(back.turn(PoseVec{0.0f, -1.0f, 0.0f}));
    const float backLean = std::atan2(-backFaced.z, -backFaced.y);
    const float open = poseMix(poseClamp((in.spread - 0.3f) / 0.7f, 0.0f, 1.0f), 1.0f, strike);
    const float slow = 1.0f - prone;
    const float brake = std::max(landing * 0.8f, strike * (blade ? 0.45f : 0.9f));
    // The plane against the way it goes: a few degrees nose-up, more when slow, far more to brake.
    const float attackAngle = 0.07f + 0.22f * slow + 0.50f * brake;
    const float level = -(in.slope * (1.0f - 0.7f * brake)) - attackAngle;
    for (int side = 0; side < 2; ++side) {
        const float way = side == 0 ? 1.0f : -1.0f;  // the right wing is down with a positive bank: it draws in a little
        const float up = in.soft ? soft.behind(0.45f).rise() : rise;
        const float drawn = poseClamp(1.0f - open + 0.62f * up + 0.10f * way * -in.bank * open, 0.0f, 1.0f);
        WingShape s = drawn < 0.5f ? wingMix(kWingSpread, kWingHalf, drawn * 2.0f) : wingMix(kWingHalf, kWingStoop, drawn * 2.0f - 1.0f);
        const float stroke = (0.95f + 0.15f * slow) * effort;
        const float lag = std::cos(2.0f * kPosePi * round - 0.55f) - wave;  // the hand comes after the arm
        // The wing over whom she strikes in passing is held up clear of their head (the weapon is in the right hand).
        const float clear = blade && side == 1 ? 0.95f * strike : 0.0f;
        const float high = 0.10f + 0.22f * brake + 0.10f * crouch + clear;
        const float still = high + 0.45f * crouch + stroke * kSoftHigh;
        const float arm = high + stroke * (wave * 0.86f + 0.02f) + 0.45f * crouch;
        const std::array<float, 3> raised{arm * 0.72f, arm, arm + stroke * lag * 0.75f + 0.06f * open};
        // Down: the leading edge dips and the tips bend up under the load. Up: the other way.
        if (in.soft) {
            wingWave(s, {still * 0.72f, still, still + 0.06f * open}, soft, 0.95f + 0.15f * slow, level - backLean);
        } else {
            wingRaise(s, raised, 0.20f * down - 0.26f * rise + level - backLean, 0.10f * down - 0.12f * rise);
        }
        const float load = 5.0f + 17.0f * down - 9.0f * rise + 5.0f * brake;
        for (size_t g = 0; g < kWingGuides; ++g) {
            const float outward = static_cast<float>(g) / static_cast<float>(kWingGuides - 1);
            s.bend[g] = load * (0.35f + 0.95f * outward);
            s.roll[g] = (down * 6.0f - rise * 24.0f) * outward * outward;  // up through the air edge on
            if (in.soft) {
                // A feather gives last of all: its end is still going the way the wing went.
                const SoftBeat here = soft.behind(softBehind(outward));
                const SoftBeat end = here.behind(0.35f);
                s.bend[g] = (5.0f + 19.0f * end.down() - 12.0f * end.rise() + 5.0f * brake) * (0.35f + 0.95f * outward);
                s.roll[g] = (here.down() * 6.0f - here.rise() * 22.0f) * outward * outward;
            }
        }
        // From folded on its back to open, and home again.
        const float folded = (1.0f - poseEase(in.spread, 0.02f, 0.34f)) * (1.0f - strike);
        wingBones(folded > 0.0f ? wingMix(s, kWingFolded, folded) : s, out.wing[static_cast<size_t>(side)]);
    }

    // ---- The toes: closed in flight, wide open before a blow or the ground, shut on whom it holds ----
    float toes = poseMix(0.35f, 0.6f, prone);
    toes = poseMix(toes, 0.0f, std::max(crouch, grounded));
    toes = poseMix(toes, -0.7f, landing);
    if (feet) {
        const float shut = in.attack == FlightAttack::Grab ? 0.95f : 0.55f;
        toes = poseMix(toes, poseMix(-1.0f, shut, poseEase(in.blow, -0.02f, 0.10f)), strike);
    }
    out.toes = poseMix(toes, 0.95f, carries);
}

FlightPoseIn flightPoseIn(const ThingView& view) {
    const ThingView::Flying& fly = view.flying;
    FlightPoseIn in;
    const float level = std::sqrt(fly.vx * fly.vx + fly.vy * fly.vy);
    in.phase = static_cast<FlightPhase>(fly.phase);
    in.seconds = static_cast<float>(fly.step) / 30.0f;
    in.lift = fly.lift;
    in.slope = level + std::fabs(fly.vz) > 0.8f ? std::atan2(fly.vz, std::max(level, 2.5f)) : 0.0f;
    in.bank = fly.bank;
    in.pitch = fly.pitch;
    in.flap = fly.flap;
    in.beat = fly.beat;
    in.spread = fly.spread;
    if (fly.strikeIn > 0) {
        in.attack = static_cast<FlightAttack>(fly.attack);
        in.blow = -static_cast<float>(fly.strikeIn) / 30.0f;
    } else if (fly.sinceBlow >= 0) {
        in.attack = static_cast<FlightAttack>(fly.blow);
        in.blow = static_cast<float>(fly.sinceBlow) / 30.0f;
    }
    in.carries = fly.prey != kNoEntity ? 1.0f : 0.0f;
    return in;
}

FlightPoseIn flightPoseBetween(const ThingView& before, const ThingView& now, float t) {
    const FlightPoseIn b = flightPoseIn(now);
    if (!before.flying.on || !now.flying.on) {
        return b;
    }
    const FlightPoseIn a = flightPoseIn(before);
    FlightPoseIn out = t < 0.5f ? a : b;
    out.lift = poseMix(a.lift, b.lift, t);
    out.slope = poseMix(a.slope, b.slope, t);
    out.bank = poseMix(a.bank, b.bank, t);
    out.pitch = poseMix(a.pitch, b.pitch, t);
    out.flap = poseMix(a.flap, b.flap, t);
    out.spread = poseMix(a.spread, b.spread, t);
    const float beat = poseMix(a.beat, b.beat < a.beat - 0.4f ? b.beat + 1.0f : b.beat, t);  // round to the next stroke
    out.beat = beat >= 1.0f ? beat - 1.0f : beat;
    if (a.phase == b.phase) {
        out.seconds = poseMix(a.seconds, b.seconds, t);
    }
    if (a.attack == b.attack && b.attack != FlightAttack::None) {
        out.blow = std::fabs(b.blow - a.blow) < 0.3f ? poseMix(a.blow, b.blow, t) : b.blow;
    }
    return out;
}

}  // namespace colony
