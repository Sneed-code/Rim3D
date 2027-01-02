#include "ColonySim/CastMotion.h"

#include "ColonySim/FloatMotion.h"

#include <algorithm>
#include <cmath>

namespace colony::cast {

using arm::add;
using arm::cross;
using arm::dot;
using arm::length;
using arm::mul;
using arm::normal;
using arm::sub;

namespace {

constexpr double kDegrees = 57.29577951308232;

double ease(double u) {
    u = std::clamp(u, 0.0, 1.0);
    return u * u * (3.0 - 2.0 * u);
}
double part(double u, double from, double to) { return ease((u - from) / (to - from)); }
double mix(double a, double b, double u) { return a + (b - a) * u; }
V3 mix(const V3& a, const V3& b, double u) { return add(a, mul(sub(b, a), u)); }

// A smooth way through points, each at its own moment.
struct Stop {
    double at;
    V3 v;
};
template <int N>
V3 along(const Stop (&way)[N], double t) {
    if (t <= way[0].at) {
        return way[0].v;
    }
    for (int i = 0; i + 1 < N; ++i) {
        const Stop& a = way[i];
        const Stop& b = way[i + 1];
        if (t < b.at) {
            const double h = b.at - a.at;
            const double u = (t - a.at) / h;
            const V3 ma = i > 0 ? mul(sub(b.v, way[i - 1].v), h / (b.at - way[i - 1].at)) : V3{};
            const V3 mb = i + 2 < N ? mul(sub(way[i + 2].v, a.v), h / (way[i + 2].at - a.at)) : V3{};
            const double u2 = u * u, u3 = u2 * u;
            return add(add(mul(a.v, 2 * u3 - 3 * u2 + 1), mul(ma, u3 - 2 * u2 + u)), add(mul(b.v, 3 * u2 - 2 * u3), mul(mb, u3 - u2)));
        }
    }
    return way[N - 1].v;
}

// How far to the right that way is, degrees.
double yawOf(const V3& way) { return std::clamp(std::atan2(way.y, std::max(way.x, 0.05)) * kDegrees, -60.0, 60.0); }

double sway(double t, int which) {
    const double k = which * 2.399;
    return 0.55 * std::sin(t * 1.0 + k) + 0.30 * std::sin(t * 1.83 + 1.7 * k) + 0.15 * std::sin(t * 3.11 + 0.6 * k);
}

void set(double* to, const V3& v) {
    to[0] = v.x;
    to[1] = v.y;
    to[2] = v.z;
}

constexpr double kYank = 0.93;       // how near the lightning is when the pull begins: it lands as the hand comes down
constexpr double kFireAfter = 0.30;  // seconds the arm follows what it threw,
constexpr double kStormAfter = 0.34; // stays down after the pull,
constexpr double kMindAfter = 0.28;  // stays out after the throw,
constexpr double kFrostAfter = 0.34; // and the whole body leans on after the blast
constexpr double kKnellAfter = 0.20;
constexpr double kBoltAfter = 0.26;
constexpr double kMawAfter = 0.30;
constexpr double kBlinkAfter = 0.16;
constexpr double kChainAfter = 0.22;
constexpr double kRiseAfter = 0.20;
constexpr double kCrushAfter = 0.32;
constexpr double kHaltAfter = 0.20;
constexpr double kShockAfter = 0.24;
constexpr double kNovaAfter = 0.55;
constexpr double kShadowAfter = 0.42;
constexpr double kRingAfter = 0.22;
constexpr double kBreathAfter = 0.60;
constexpr double kStampHigh = 0.38;   // of the leg: the knee comes up to the hip
constexpr double kStampAhead = 0.20;  // and the foot down this far before where it stood
constexpr double kStampFall = 0.17;   // seconds; it lands as the shockwave goes
constexpr double kRootsAfter = 0.34;
constexpr double kHaulAfter = 0.42;
constexpr double kScreamAfter = 0.24;
constexpr double kBlizzardAfter = 0.40;
constexpr double kTideAfter = 0.35;

// How long the body goes on with what it let off; nothing when it never came to that.
double followed(const Input& last) {
    switch (last.kind) {
        case Kind::Fire: return last.swing > 0.5f ? kFireAfter : 0.0;
        case Kind::Storm: return last.power >= kYank ? kStormAfter : 0.0;
        case Kind::Mind: return last.swing > 0.5f ? kMindAfter : 0.0;
        case Kind::Frost: return last.swing > 0.5f ? kFrostAfter : 0.0;
        case Kind::Knell: return last.swing >= 0.0f ? kKnellAfter : 0.0;
        case Kind::Bolt: return last.swing > 0.5f ? kBoltAfter : 0.0;
        case Kind::Maw: return last.swing > 0.5f ? kMawAfter : 0.0;
        case Kind::Blink: return kBlinkAfter;
        case Kind::Chain: return last.swing > 0.2f ? kChainAfter : 0.0;
        case Kind::Rise: return last.swing > 0.3f ? kRiseAfter : 0.0;
        case Kind::Crush: return last.swing > 0.3f ? kCrushAfter : 0.0;
        case Kind::Halt: return last.swing > 0.3f ? kHaltAfter : 0.0;
        case Kind::Shock: return last.swing > 0.2f ? kShockAfter : 0.0;
        case Kind::Ring: return last.swing > 0.2f ? kRingAfter : 0.0;
        case Kind::Breath: return last.swing > 0.2f ? kBreathAfter : 0.0;
        case Kind::Roots: return last.swing > 0.3f ? kRootsAfter : 0.0;
        case Kind::Bound: return 0.0;
        case Kind::Haul: return last.swing > 0.3f ? kHaulAfter : 0.0;
        case Kind::Scream: return last.swing > 0.3f ? kScreamAfter : 0.0;
        case Kind::Blizzard: return last.swing > 0.3f ? kBlizzardAfter : 0.0;
        case Kind::Tide: return last.swing > 0.3f ? kTideAfter : 0.0;
        case Kind::Braced: return 0.0;
        case Kind::Nova: return last.swing > 0.2f ? kNovaAfter : 0.0;
        case Kind::Shadow: return last.swing > 0.4f ? kShadowAfter : 0.0;
        case Kind::Ward: return 0.0;
        case Kind::Cover: return 0.0;
    }
    return 0.0;
}

}  // namespace

bool Pose::any() const {
    return arm[0].weight > 0.001f || arm[1].weight > 0.001f || std::abs(bend) + std::abs(twist) + std::abs(lean) + std::abs(raise[0]) + std::abs(raise[1]) > 0.02f || heed > 0.001f ||
           sink > 0.0004f || std::abs(push) + std::abs(step) + lift > 0.0004f || std::abs(stepRight) + liftRight > 0.0004f || std::abs(heel) + std::abs(reach) > 0.02f || air + rise > 0.0005f;
}

V3 Motion::noise(double pace, int which) const { return {sway(clock_ * pace, which), sway(clock_ * pace, which + 5), sway(clock_ * pace, which + 11)}; }

void Motion::aimArm(int side, const V3& hand, const V3& palm, const V3& fingers, const V3& pole, double weight, double curl, double rate) {
    Spring* s = s_ + side * PerArm;
    double to[PerArm];
    set(to + Hand, hand);
    set(to + Palm, normal(palm));
    set(to + Fingers, normal(fingers));
    set(to + Pole, normal(pole));
    to[Weight] = weight;
    to[Curl] = curl;
    const bool fresh = s[Weight].at < 0.002 && s[Weight].to <= 0.0;
    for (int i = 0; i < PerArm; ++i) {
        s[i].to = to[i];
        // The arm comes in quickly but softly, whatever it then does.
        s[i].rate = i == Weight ? std::min(rate, 11.0) : i == Hand || i == Hand + 1 || i == Hand + 2 || i == Curl ? rate : std::min(rate, 16.0);
        if (fresh && i != Weight) {
            s[i].at = to[i];  // nothing shows of it yet
            s[i].speed = 0.0;
            s[i].led = to[i];
        }
    }
}

void Motion::trunk(double bend, double twist, double lean, double nod, double look, double raiseL, double raiseR, double sink, double rate) {
    const double to[Push - Bend] = {bend, twist, lean, nod, look, 0.85, raiseL, raiseR, sink};
    const bool fresh = s_[Heed].at < 0.002 && s_[Heed].to <= 0.0;
    drive(0.0, 0.0, 0.0, std::min(rate, 9.0));  // only what asks for it after this
    float_(0.0, 0.0, 12.0);
    for (int i = Bend; i < Push; ++i) {
        s_[i].to = to[i - Bend];
        s_[i].rate = i == Nod || i == Look ? rate * 0.8 : i == Heed ? 5.0 : rate;
        if (fresh && (i == Nod || i == Look)) {
            s_[i].at = to[i - Bend];  // nothing shows of it yet
            s_[i].speed = 0.0;
            s_[i].led = to[i - Bend];
        }
    }
}

// The legs and hips behind it: the hips go ahead of the feet, the left foot steps out under them, the right leg drives from its toes,
// and the shoulders go after the hands.
void Motion::drive(double push, double heel, double reach, double rate) {
    const double to[Air - Push] = {push, heel, reach};
    for (int i = Push; i < Air; ++i) {
        s_[i].to = to[i - Push];
        s_[i].rate = rate;
    }
}

void Motion::float_(double air, double rise, double rate) {
    s_[Air].to = air;
    s_[Rise].to = rise;
    s_[Air].rate = air > s_[Air].at ? 0.75 * rate : rate;  // up before the legs let go
    s_[Rise].rate = air > s_[Air].at ? 1.25 * rate : 0.9 * rate;
}

void Motion::Glide::toward(double to, double left, double dt) {
    if (left <= dt * 1.5) {
        *this = Glide{to, 0.0, 0.0};
        return;
    }
    const double jerk = 60.0 * (to - at) / (left * left * left) - 36.0 * speed / (left * left) - 9.0 * force / left;
    at += speed * dt + 0.5 * force * dt * dt + jerk * dt * dt * dt / 6.0;
    speed += force * dt + 0.5 * jerk * dt * dt;
    force += jerk * dt;
}

void Motion::stepOut(double to, double seconds) {
    if (std::abs(to - stepTo_) > 0.04) {
        stepTo_ = to;
        stepLong_ = stepLeft_ = seconds;
    }
}

void Motion::walkStep(double dt) {
    if (stepLeft_ <= 0.0) {
        return;
    }
    ahead_.toward(stepTo_, stepLeft_, dt);
    const double rises = stepLeft_ - 0.5 * stepLong_;
    if (rises > dt * 2.0) {
        lift_.toward(0.11, rises, dt);
    } else {
        lift_.toward(0.0, stepLeft_, dt);
    }
    stepLeft_ -= dt;
    if (stepLeft_ <= 0.0) {
        ahead_ = Glide{stepTo_, 0.0, 0.0};
        lift_ = Glide{};
    }
}

void Motion::stamp(Stamp to, double seconds) {
    if (to == stamp_ || (to == Stamp::Back && stamp_ == Stamp::Down)) {
        return;
    }
    stamp_ = to;
    stampLong_ = stampLeft_ = seconds;
    stampFrom_ = liftRight_.at;
}

void Motion::stampStep(double dt) {
    if (stamp_ == Stamp::Down || stampLeft_ <= 0.0) {
        return;
    }
    const double left = stampLeft_;
    stampLeft_ -= dt;
    if (stamp_ == Stamp::Up) {
        liftRight_.toward(kStampHigh, left, dt);
        aheadRight_.toward(0.5 * kStampAhead, left, dt);
    } else if (stamp_ == Stamp::Fall) {
        // Faster and faster until the ground stops it, hard but not in no time.
        const double u = std::clamp(1.0 - stampLeft_ / stampLong_, 0.0, 1.0);
        const double gives = 0.74;  // from here on heel, ankle and knee take it up
        const double gone = u < gives ? u * u / gives : 1.0 - (1.0 - u) * (1.0 - u) / (1.0 - gives);
        liftRight_ = Glide{stampFrom_ * (1.0 - gone), 0.0, 0.0};
        aheadRight_.toward(kStampAhead, left, dt);
    } else {
        // Lifted, carried back and set down.
        const double rises = left - 0.5 * stampLong_;
        if (rises > dt * 2.0) {
            liftRight_.toward(std::max(0.09, 0.45 * stampFrom_), rises, dt);
        } else {
            liftRight_.toward(0.0, left, dt);
        }
        aheadRight_.toward(0.0, left, dt);
        if (stampLeft_ <= 0.0) {
            stamp_ = Stamp::Down;
            liftRight_ = aheadRight_ = Glide{};
        }
    }
}

// Back to what the animation does, from wherever it is: the arms let go softly, the back straightens a little after them.
void Motion::rest(double rate) {
    for (int side = 0; side < 2; ++side) {
        s_[side * PerArm + Weight].to = 0.0;
        s_[side * PerArm + Weight].rate = rate;
        s_[side * PerArm + Curl].to = 8.0;
    }
    trunk(0, 0, 0, s_[Nod].at, s_[Look].at, 0, 0, 0, rate * 0.85);
    stepOut(0.0, 0.34);
    stamp(Stamp::Back, 0.34);
    s_[Heed].to = 0.0;
    s_[Heed].rate = rate * 0.7;
}

// The fire: the right hand holds it up on the open palm, the left goes round it and coaxes it like the embers of a hearth.
void Motion::fire(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    if (in.swing >= 0.0f || !in.on) {
        // Drawn back over the shoulder, the whole body winding up behind it, then through and on after it.
        const double wind = in.on ? 1.0 - part(in.swing, 0.38, 0.62) : 0.0;
        if (wind > 0.5) {
            aimArm(1, {-0.20, 0.46, 0.46}, {0.5, 0.1, 0.85}, {-0.55, 0.45, 0.6}, {-0.2, 0.9, -0.5}, 1.0, 14.0, 22.0);
            aimArm(0, {0.66, 0.10, 0.10}, {0.2, 0.3, -1.0}, {1.0, 0.1, 0.1}, {0.0, -0.8, -0.6}, 0.9, 8.0, 12.0);
            trunk(-9.0, 30.0, 5.0, 0.0, 0.8 * yawOf(in.way), 4.0, 12.0, 0.020 * calm, 12.0);
        } else {
            V3 out = normal(add(in.way, {0.0, 0.0, 0.10}));
            out = normal(add(out, {std::max(0.0, 0.25 - out.x), 0.0, 0.0}));
            aimArm(1, mul(out, since_ < 0.12 || in.on ? 0.96 : 0.80), {0.9, 0.0, -0.45}, add(out, {0.0, 0.0, 0.25}), {0.0, 0.8, -0.6}, 1.0, 6.0, 30.0);
            aimArm(0, {-0.10, -0.40, -0.62}, {0.0, 0.6, -0.8}, {0.4, -0.3, -0.8}, {-0.6, -0.7, -0.2}, 0.75, 16.0, 11.0);
            trunk(17.0, -24.0, -5.0, 0.0, 0.8 * yawOf(in.way), 0.0, 4.0, 0.030 * calm, 17.0);
        }
        return;
    }
    const double big = std::clamp(static_cast<double>(in.ball), 0.0, 0.8);
    const double up = part(for_, 0.0, 0.55);
    const V3 shake = mul(noise(8.0, 1), 0.010 * in.power);
    const V3 bob = mul(noise(1.9, 3), 0.018);
    // Higher and farther off the bigger it gets: it must not burn the face.
    const V3 held = add(add(mix({0.42, 0.10, -0.42}, {0.46 + 0.20 * big, 0.16 + 0.22 * big, 0.06 + 0.10 * big}, up), shake), bob);
    aimArm(1, held, {-0.12, 0.0, 1.0}, {0.75, 0.55, 0.05}, {-0.25, 0.75, -0.75}, 1.0, 7.0, 11.0);
    // The left hand's strokes: under it and up its near side, in and out, never twice the same; quicker as it takes.
    const double t = clock_ * (3.4 + 1.6 * in.power);
    const double round = std::sin(t) + 0.35 * sway(clock_ * 2.3, 7);
    const double fan = std::sin(t * 0.5 + 0.8) + 0.4 * sway(clock_ * 1.7, 9);
    const V3 from = normal({0.02 + 0.36 * calm * fan, -0.66, -0.74 + 0.34 * calm * round});
    const double gap = big + 0.20 - 0.055 * calm * std::cos(t);
    const V3 orb = pose_.orb;
    const V3 near1 = add(add(orb, {0.0, 0.62, 0.0}), mul(from, gap));  // from the left shoulder: the two are 0.62 of an arm apart
    const V3 wrist = add(near1, mul(normal({-0.65, -0.65, -0.40}), 0.16));
    aimArm(0, wrist, mul(from, -1.0), normal(add(V3{0.70, 0.55, 0.25}, mul(from, 0.15))), {-0.1, -0.85, -0.65}, 0.95 * part(for_, 0.12, 0.8), 13.0 + 6.0 * round, 9.0);
    // The rest of them goes with each stroke: the shoulder leads it, the hips give, the face keeps on the fire and shies from its heat.
    const double effort = 0.35 + 0.65 * in.power;
    trunk((3.0 - 6.0 * big) * up + 2.4 * calm * std::sin(t - 0.6) * effort, (13.0 + 3.4 * std::sin(t - 0.4)) * calm * up, -4.0 * big + 1.6 * calm * std::sin(t * 0.5 + 0.3),
          4.0 - 8.0 * big + 1.5 * std::sin(t - 0.9), 0.7 * yawOf(in.way) + 12.0 * up, 5.0 + 3.5 * calm * std::sin(t - 0.3), 7.0 * up, (0.028 + 0.012 * std::sin(t - 0.8)) * calm * up, 7.0);
}

// The lightning: from the hip up over the head as if the sky hung on that hand, then it is torn down like a chain.
void Motion::storm(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    if (!in.on || in.power >= kYank) {
        const double down = in.on ? 0.0 : part(since_, 0.10, kStormAfter);
        aimArm(1, mix({0.40, 0.02, -0.34}, {0.24, 0.10, -0.66}, down), {0.1, -1.0, -0.1}, {0.8, -0.1, -0.6}, {-0.75, 0.6, -0.1}, 1.0, 62.0, 30.0);
        aimArm(0, {-0.16, -0.42, -0.52}, {0.2, 0.9, -0.3}, {0.5, -0.4, -0.7}, {-0.8, -0.5, 0.0}, 0.85, 45.0, 15.0);
        trunk(26.0, -20.0, 5.0, 8.0, 0.8 * yawOf(in.way), 5.0, -6.0, 0.075 * calm, 17.0);
        return;
    }
    // Three heaves, each a little higher: what hangs on it doesn't come up evenly.
    const double p = std::clamp(in.power / kYank, 0.0, 1.0);
    const double s = std::clamp(p + 0.042 * std::sin(p * 6.0 * 3.14159265), 0.0, 1.0);
    const double heave = std::cos(p * 6.0 * 3.14159265);  // 1 in the middle of each pull
    static constexpr Stop kWay[] = {{0.0, {0.20, 0.13, -0.76}}, {0.28, {0.50, 0.08, -0.46}}, {0.55, {0.60, 0.08, 0.02}}, {0.80, {0.36, 0.14, 0.62}}, {1.0, {0.10, 0.14, 0.93}}};
    const V3 shake = mul(noise(10.0, 1), 0.006 + 0.016 * s);
    const double high = part(s, 0.55, 0.95);
    aimArm(1, add(along(kWay, s), shake), mix({-0.15, -0.1, 1.0}, {0.75, 0.0, 0.65}, high), mix({0.9, 0.35, 0.0}, {-0.45, 0.25, 0.85}, high), mix({-0.35, 0.65, -0.65}, {0.55, 0.8, -0.2}, high),
           part(for_, 0.0, 0.45), mix(24.0, 62.0, part(s, 0.72, 0.98)), 10.0);
    // The other arm braces, out from the side, its fist closing.
    aimArm(0, add(mix({0.10, -0.36, -0.72}, {0.22, -0.50, -0.44}, s), mul(shake, 0.7)), {0.1, 0.8, -0.5}, {0.6, -0.2, -0.7}, {-0.6, -0.8, 0.0}, 0.8 * part(for_, 0.1, 0.8), 20.0 + 34.0 * s, 8.0);
    const double load = 0.5 + 0.5 * heave;
    trunk(mix(15.0, -13.0, part(s, 0.05, 1.0)) - 2.5 * load, mix(10.0, -5.0, s), mix(3.0, -4.0, s) + 1.0 * heave, mix(16.0, -32.0, part(s, 0.1, 0.9)), mix(14.0, 6.0, s) + 0.5 * yawOf(in.way), 3.0 + 5.0 * s,
          mix(2.0, 20.0, s) + 3.0 * load, (mix(0.075, 0.012, part(s, 0.1, 0.85)) + 0.010 * (1.0 - load)) * calm, 9.0);
}

// What the mind lifts hangs on the hand: the shoulder goes after it, the body leans against its weight and goes with its swing.
void Motion::mind(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const int lead = in.left ? 0 : 1;
    const double side = in.left ? -1.0 : 1.0;  // to the hand's own side
    const double heavy = std::clamp(static_cast<double>(in.heavy), 0.0, 1.0);
    V3 way = normal(in.way);
    const double turned = yawOf(way);
    const double raised = std::asin(std::clamp(way.z, -1.0, 1.0)) * kDegrees;
    const auto reach = [&](double share, double rate, double curl) {
        V3 to = add(way, mul(in.go, 0.035));
        to = add(to, {0.0, 0.0, -0.10 * heavy});
        to = normal(add(to, {std::max(0.0, 0.18 - to.x), 0.0, 0.0}));
        const V3 shake = mul(noise(9.0, 1), (0.004 + 0.020 * heavy) * std::clamp(static_cast<double>(in.power), 0.3, 1.4));
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            const V3 fingers = normal(add(V3{0.0, 0.0, 1.0}, mul(way, -way.z)));
            if (arm == lead || in.both) {
                aimArm(arm, add(mul(to, share), add(shake, {0.0, in.both ? own * 0.05 : 0.0, 0.0})), way, add(fingers, mul(way, 0.35)), {-0.1, own * 0.7, -0.75}, 1.0, curl, rate);
            } else {
                // The free one balances, low and out, against where the weight goes.
                aimArm(arm, {0.05 - 0.02 * in.go.x, own * (0.44 + 0.05 * heavy), -0.62 + 0.10 * heavy}, {0.2, -own * 0.6, -0.8}, {0.6, own * 0.3, -0.6}, {-0.7, own * 0.7, -0.1}, 0.55 + 0.25 * heavy, 22.0, 6.5);
            }
        }
    };
    if (!in.on) {
        reach(since_ < 0.14 ? 0.97 : 0.82, 30.0, 3.0);
        trunk(15.0 + 5.0 * heavy, -20.0 * side + turned * 0.3, -3.0 * side, -0.7 * raised, turned * 0.8, 2.0, 2.0, (0.030 + 0.03 * heavy) * calm, 17.0);
        return;
    }
    if (in.swing >= 0.0f) {
        reach(0.42, 15.0, 16.0);  // drawn back before it goes
        trunk(-9.0 - 4.0 * heavy, 22.0 * side + turned * 0.2, 3.0 * side, -0.7 * raised, turned * 0.8, lead == 0 || in.both ? 9.0 : 2.0, lead == 1 || in.both ? 9.0 : 2.0, 0.035 * calm, 12.0);
        return;
    }
    const double firm = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
    const double took = part(for_, 0.0, 0.35) * (1.0 - part(for_, 0.35, 0.9));  // reaches in for it, then takes the weight
    const double breath = std::sin(clock_ * (1.7 + 1.2 * heavy));
    reach(mix(0.60, 0.82, firm), mix(14.0, 9.0, heavy), 10.0 + 14.0 * heavy);
    const V3 pull{std::clamp(in.go.x, -4.0, 4.0), std::clamp(in.go.y, -4.0, 4.0), std::clamp(in.go.z, -4.0, 4.0)};
    trunk(9.0 * took - (3.0 + 8.0 * heavy) * firm * (1.0 - took) - 1.5 * pull.x + 1.2 * pull.z - 0.10 * raised + (0.8 + 1.4 * heavy) * breath,
          -(8.0 + 6.0 * heavy) * side * firm + 0.45 * turned + 1.2 * breath, -1.7 * pull.y - 2.0 * side * heavy, -0.7 * raised, 0.8 * turned, lead == 0 || in.both ? 5.0 + 6.0 * heavy + 1.5 * breath : 1.0,
          lead == 1 || in.both ? 5.0 + 6.0 * heavy + 1.5 * breath : 1.0, (0.018 + 0.050 * heavy + 0.006 * breath) * calm * firm, mix(8.0, 5.5, heavy));
}

// The cold: both hands draw it in to the chest and the whole body coils back over the right leg; then all of it goes into one push, from
// the back foot through hips, back and shoulders to the palms, and leans on against what comes out (sneed 2026-12-25). Whoever stands
// steps out into it; whoever walks or runs has their stride for that, and the rest is the same.
void Motion::frost(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const double still = 1.0 - part(in.speed, 0.15, 0.7);
    // The foot leaves before the push and lands with it.
    stepOut(still > 0.5 && (in.swing >= 0.0f || !in.on || in.power > 0.55f) ? 0.52 : 0.0, 0.29);
    const V3 way = normal(in.way);
    const double turned = yawOf(way);
    const double raised = std::asin(std::clamp(way.z, -1.0, 1.0)) * kDegrees;
    if (in.on && in.swing < 0.0f) {
        const double back = part(in.power, 0.0, 0.9);
        const V3 shake = mul(noise(13.0, 1), 0.004 + 0.012 * in.power);
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            // Closing on it from both sides, the palms turning to where it will go.
            const V3 hand = mix({0.50, -own * 0.10, -0.30}, {0.27, -own * 0.13, -0.20}, back);
            const V3 palm = mix({0.15, -own * 1.0, 0.0}, {0.80, -own * 0.55, 0.10}, back);
            aimArm(arm, add(hand, shake), palm, {0.35, -own * 0.10, 0.9}, {-0.35, own * 0.85, -0.45}, part(for_, 0.0, 0.22), 26.0 - 14.0 * back, 13.0);
        }
        const double off = part(in.power, 0.55, 0.95);
        trunk(3.0 - 13.0 * back, 0.35 * turned + 12.0 * back, 0.0, -0.7 * raised, 0.7 * turned, 6.0 * back, 9.0 * back, (0.035 + 0.060 * back) * calm, 11.0);
        drive(-0.085 * back * calm + 0.13 * off * still, 0.0, -10.0 * back, 12.0);
        return;
    }
    const double held = in.on ? 1.0 : 1.0 - part(since_, 0.08, kFrostAfter);
    V3 out = normal(add(way, {std::max(0.0, 0.30 - way.x), 0.0, 0.0}));
    // It pushes back as hard as it blows: it drives the arms in and the trunk back, then they lean into it again, and tremble.
    const double gone = in.on ? static_cast<double>(in.swing) : 1.0;
    const double kick = part(gone, 0.22, 0.42) * (1.0 - part(gone, 0.50, 1.0));
    const V3 shake = mul(noise(31.0, 2), 0.020 * held);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        const V3 fingers = normal(add(V3{0.0, own * 0.22, 1.0}, mul(way, 0.30 - way.z)));
        aimArm(arm, add(add(mul(out, mix(0.84, 0.95, held) - 0.17 * kick), {0.0, -own * 0.17, 0.07 * kick}), shake), way, fingers, {-0.05, own * 0.85, -0.55}, 1.0, 5.0, 30.0);
    }
    trunk((mix(29.0, 24.0, still) - 13.0 * kick) * mix(0.55, 1.0, held) + 2.2 * sway(clock_ * 23.0, 4) * held, 0.35 * turned - 4.0 - 4.0 * kick, 0.0, -0.7 * raised, 0.7 * turned, 3.0, 3.0,
          (mix(0.070, 0.030, still) + 0.030 * kick) * calm, 20.0);
    drive((mix(0.17, 0.40, still) - 0.08 * kick) * mix(0.4, 1.0, held), 34.0 * still * held, 20.0 - 14.0 * kick, 18.0);
}

// The knell: palm after palm straight out from the chest, the trunk turning each behind its hand like a boxer's. The hand that is next
// is already on its way when its pulse goes, so each leaves at the end of a push.
void Motion::knell(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    V3 way = normal(in.way);
    const double turned = yawOf(way);
    const double raised = std::asin(std::clamp(way.z, -1.0, 1.0)) * kDegrees;
    way = normal(add(way, {std::max(0.0, 0.30 - way.x), 0.0, 0.0}));
    int out = -1;  // which arm is pushed out now
    if (in.swing < 0.0f) {
        out = in.power > 0.45f ? 1 : -1;
    } else {
        const int last = in.left ? 0 : 1;
        out = in.on && in.more && in.swing > 0.42f ? 1 - last : last;
    }
    const double held = in.on ? 1.0 : 1.0 - 0.35 * part(since_, 0.08, kKnellAfter);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        const V3 fingers = normal(add(V3{0.0, own * 0.18, 1.0}, mul(way, 0.25 - way.z)));
        if (arm == out) {
            aimArm(arm, add(mul(way, 0.95 * held), {0.0, -own * 0.16, 0.05}), way, fingers, {-0.1, own * 0.75, -0.65}, 1.0, 4.0, 25.0);
        } else {
            // Drawn back beside the breastbone, the palm already turned to where it will go.
            aimArm(arm, {0.24, -own * 0.02, -0.20}, normal(add(way, {0.0, -own * 0.25, 0.0})), fingers, {-0.45, own * 0.8, -0.4}, 0.95, 16.0, 22.0);
        }
    }
    const double behind = out < 0 ? 0.0 : out == 1 ? -1.0 : 1.0;
    trunk((out < 0 ? -3.0 : 10.0) * calm * held, 0.35 * turned + 17.0 * behind * calm * held, 0.0, -0.7 * raised, 0.7 * turned, out == 0 ? 7.0 : 2.0, out == 1 ? 7.0 : 2.0, 0.045 * calm, 17.0);
    drive(out < 0 ? 0.0 : 0.045 * calm * held, 0.0, 6.0 * std::abs(behind), 14.0);
}

// The frostbolt: the splinter grows over the right palm beside the ear, point ahead, while the left arm takes aim along it; then the
// whole right side goes through behind it.
void Motion::bolt(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    V3 way = normal(in.way);
    const double turned = yawOf(way);
    const double raised = std::asin(std::clamp(way.z, -1.0, 1.0)) * kDegrees;
    way = normal(add(way, {std::max(0.0, 0.25 - way.x), 0.0, 0.0}));
    if (in.on && in.swing < 0.40f) {
        const double up = part(for_, 0.0, 0.40);
        const double load = in.swing >= 0.0f ? 1.0 : 0.6 * in.power;
        const V3 shake = mul(noise(11.0, 2), 0.004 + 0.010 * in.power);
        aimArm(1, add(mix({0.30, 0.16, -0.40}, {0.10 - 0.16 * load, 0.40, 0.30}, up), shake), mix({0.0, -0.3, 1.0}, {0.75, -0.2, 0.65}, up), normal({-0.35, 0.25, 0.9}), {-0.35, 0.85, -0.35}, 1.0, 12.0, 12.0);
        aimArm(0, add(mul(way, mix(0.55, 0.88, up)), mul(shake, 0.5)), {0.1, 0.35, -0.95}, way, {0.0, -0.75, -0.65}, 0.95 * part(for_, 0.05, 0.4), 10.0, 11.0);
        trunk(-3.0 - 6.0 * load, 14.0 * up + 12.0 * load + 0.25 * turned, 2.0 * up, -0.7 * raised, 0.7 * turned, 3.0, 8.0 * up, (0.020 + 0.020 * load) * calm, 11.0);
        return;
    }
    const double held = in.on ? 1.0 : 1.0 - 0.3 * part(since_, 0.10, kBoltAfter);
    aimArm(1, mul(normal(add(way, {0.0, -0.10, 0.02})), 0.96 * held), normal(add(way, {0.0, 0.0, -0.6})), normal(add(way, {0.0, -0.1, 0.15})), {0.0, 0.75, -0.65}, 1.0, 5.0, 27.0);
    aimArm(0, {-0.06, -0.36, -0.52}, {0.0, 0.7, -0.7}, {0.5, -0.3, -0.75}, {-0.65, -0.7, -0.2}, 0.8, 24.0, 13.0);
    trunk(15.0 * held, -23.0 * held + 0.25 * turned, -3.0, -0.7 * raised, 0.7 * turned, 0.0, 6.0, 0.040 * calm, 18.0);
    drive(0.060 * calm * held, 0.0, 8.0, 14.0);
}

// The maw: both hands sink into the air before them as into something thick, close on its edges and strain; then they tear it open.
void Motion::maw(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const V3 way = normal(in.way);
    const double turned = yawOf(way);
    if (in.on && in.swing < 0.0f) {
        const double p = in.power;
        const double grip = part(p, 0.15, 0.55);
        const double strain = part(p, 0.45, 1.0);
        const V3 shake = mul(noise(12.0, 1), 0.003 + 0.016 * strain);
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            const V3 hand = mix(mix({0.45, own * 0.02, -0.62}, {0.62, -own * 0.22, -0.34}, grip), {0.52, -own * 0.20, -0.18}, strain);
            aimArm(arm, add(hand, mul(shake, arm == 1 ? 1.0 : -1.0)), mix({0.3, -own * 0.2, -0.9}, {0.05, own * 1.0, -0.15}, grip), mix({0.9, 0.0, -0.45}, {0.85, -own * 0.1, -0.50}, grip), {-0.25, own * 0.9, -0.2},
                   part(for_, 0.0, 0.30), 10.0 + 44.0 * grip, 10.0);
        }
        trunk(16.0 - 13.0 * strain, 0.4 * turned + 2.0 * sway(clock_ * 9.0, 3) * strain, 0.0, 16.0 - 8.0 * strain, 0.7 * turned, 4.0 + 8.0 * strain, 4.0 + 8.0 * strain, (0.030 + 0.045 * strain) * calm, 8.0);
        return;
    }
    const double held = in.on ? 1.0 : 1.0 - 0.5 * part(since_, 0.10, kMawAfter);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        aimArm(arm, {0.52 * held + 0.10, own * 0.62 * held, -0.14 - 0.30 * (1.0 - held)}, {0.25, own * 0.9, 0.2}, {0.75, own * 0.55, -0.1}, {-0.55, own * 0.55, -0.6}, 1.0, 30.0 - 14.0 * held, 19.0);
    }
    trunk(-7.0 * held, 0.3 * turned, 0.0, 4.0, 0.7 * turned, 5.0, 5.0, 0.055 * calm, 15.0);
}

// The blink: they come out of it leaning the way they went, arms still trailing, and the knees take it up.
void Motion::blink(const Input& in) {
    const V3 way = normal(in.way);
    const double gone = in.on ? std::clamp(static_cast<double>(in.swing), 0.0, 1.0) : 1.0;
    const double held = 1.0 - part(gone, 0.45, 1.0);
    if (!in.armed) {
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            aimArm(arm, add(mul(way, -0.42 * held), {0.05, own * (0.26 + 0.12 * (1.0 - held)), -0.68}), {-0.2, -own * 0.8, -0.4}, normal(add(mul(way, -0.8 * held), {0.0, own * 0.2, -0.7})), {-0.6, own * 0.75, 0.0},
                   0.85 * (0.4 + 0.6 * held), 14.0, 20.0);
        }
    }
    trunk(24.0 * way.x * held, 6.0 * way.y * held, 14.0 * way.y * held, 0.0, 0.0, 6.0 * held, 6.0 * held, 0.030 + 0.050 * held, 20.0);
}

// Chain lightning: wrung out of the air between two clawed hands low at the right hip, then flung from the right one, which it runs out
// of for as long as it burns: the arm shakes with it and the whole of them is braced behind it.
void Motion::chain(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const double still = 1.0 - part(in.speed, 0.15, 0.7);
    V3 way = normal(in.way);
    const double turned = yawOf(way);
    const double raised = std::asin(std::clamp(way.z, -1.0, 1.0)) * kDegrees;
    way = normal(add(way, {std::max(0.0, 0.25 - way.x), 0.0, 0.0}));
    stepOut(still > 0.5 && (in.swing >= 0.0f || !in.on || in.power > 0.7f) ? 0.40 : 0.0, 0.24);
    if (in.on && in.swing < 0.0f) {
        const double load = part(in.power, 0.0, 0.85);
        const V3 shake = mul(noise(24.0, 1), 0.004 + 0.020 * load);
        // One over the other, the claws a ball apart.
        aimArm(1, add(mix({0.36, 0.04, -0.44}, {0.06, 0.12, -0.52}, load), shake), {0.25, -0.55, 0.80}, {0.80, -0.45, 0.25}, {-0.75, 0.65, -0.1}, part(for_, 0.0, 0.18), 30.0 + 8.0 * load, 15.0);
        aimArm(0, add(mix({0.44, 0.14, -0.24}, {0.34, 0.42, -0.30}, load), mul(shake, -0.8)), {-0.10, 0.45, -0.90}, {0.45, 0.85, 0.05}, {-0.1, -0.85, -0.3}, 0.95 * part(for_, 0.0, 0.18), 30.0 + 8.0 * load, 15.0);
        trunk(4.0 + 6.0 * load, 0.35 * turned + 26.0 * load, 3.0 * load, -0.7 * raised, 0.7 * turned, 3.0, 5.0 * load, (0.030 + 0.050 * load) * calm, 13.0);
        drive(-0.050 * load * calm, 0.0, 6.0 * load, 12.0);
        return;
    }
    const double held = in.on ? 1.0 : 1.0 - 0.4 * part(since_, 0.06, kChainAfter);
    // It kicks when it goes, then drags at the arm.
    const double gone = in.on ? static_cast<double>(in.swing) : 1.0;
    const double kick = part(gone, 0.10, 0.28) * (1.0 - part(gone, 0.35, 0.8));
    const V3 shake = mul(noise(47.0, 2), 0.022 * held * (1.0 - 0.6 * gone));
    aimArm(1, add(add(mul(normal(add(way, {0.0, -0.06, 0.02})), (0.97 - 0.10 * kick) * held), {0.0, 0.0, 0.05 * kick}), shake), normal(add(way, {0.0, -0.15, -0.75})), normal(add(way, {0.0, -0.05, 0.12})),
           {-0.05, 0.70, -0.70}, 1.0, 13.0, 29.0);
    aimArm(0, add({-0.24, -0.46, -0.34}, mul(shake, -0.6)), {0.2, 0.5, -0.85}, {0.35, -0.75, -0.45}, {-0.7, -0.6, 0.1}, 0.9, 34.0, 15.0);
    trunk((14.0 - 7.0 * kick) * held * calm, -24.0 * held * calm + 0.25 * turned, -2.0, -0.7 * raised, 0.7 * turned, 2.0, 7.0, 0.060 * calm, 18.0);
    drive(0.085 * still * held, 10.0 * still * held, 7.0 * held, 14.0);
}

// Flight: a breath, the weight taken up in both low hands, and let go of: the arms open and they are off the ground.
void Motion::rise(const Input& in) {
    const double go = in.swing >= 0.0f || !in.on ? 1.0 : 0.0;
    const double load = part(in.power, 0.0, 0.9);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        const V3 low = mix({0.30, own * 0.10, -0.80}, {0.36, own * 0.12, -0.52}, load);
        const V3 out{0.10, own * 0.62, -0.60};
        aimArm(arm, go > 0.5 ? out : low, go > 0.5 ? V3{0.25, own * 0.10, -0.95} : mix({0.0, -own * 0.4, 0.9}, {0.1, -own * 0.2, 1.0}, load), go > 0.5 ? V3{0.35, own * 0.75, -0.45} : V3{0.85, -own * 0.35, -0.1},
               {-0.5, own * 0.8, -0.2}, 0.9 * part(for_, 0.0, 0.25), go > 0.5 ? 8.0 : 20.0, go > 0.5 ? 9.0 : 11.0);
    }
    const double ground = part(in.power, 0.1, 0.6) * (1.0 - go);
    trunk(go > 0.5 ? -7.0 : 5.0 * ground, 0.0, 0.0, go > 0.5 ? -8.0 : 6.0 * ground, 0.0, 4.0 * load, 4.0 * load, 0.070 * ground, 9.0);
}

// Time stop (sneed 2026-12-28: "arms out, float a bit and shout, then go back on the ground"). It is drawn together first: the knees give,
// the fists close before the chest, the chin goes down. Then all of it opens at once, arms flung wide and the chest to the sky, and that
// takes the feet off the ground; they hang there while the shout goes out and time stops, and are set down with knees that give.
void Motion::halt(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const bool opens = in.swing >= 0.0f || !in.on || in.power > 0.42f;
    const double comes = part(for_, 0.0, 0.20);
    if (!opens) {
        const double tight = part(in.power, 0.0, 0.36);
        const V3 shake = mul(noise(17.0, 1), 0.010 * tight);
        for (int arm = in.armed ? 1 : 0; arm < 2; ++arm) {
            const int side = in.armed ? 0 : arm;
            const double own = side == 1 ? 1.0 : -1.0;
            aimArm(side, add(mix({0.46, own * 0.12, -0.44}, {0.40, own * 0.02, -0.20}, tight), shake), {-0.55, -own * 0.80, 0.0}, {0.55, -own * 0.30, 0.75}, {-0.25, own * 0.75, -0.75}, comes, 20.0 + 52.0 * tight, 12.0);
        }
        trunk(15.0 * tight, 0.0, 0.0, 17.0 * tight, 0.0, 6.0 * tight, 6.0 * tight, 0.105 * tight * calm, 11.0);
        float_(0.0, 0.0, 12.0);
        return;
    }
    // Down again in the second half of what follows; the ground is there before it ends.
    const double down = in.on ? part(in.swing, 0.36, 0.80) : 1.0;
    const double lands = in.on ? part(in.swing, 0.66, 0.92) : 1.0 - part(since_, 0.02, kHaltAfter);
    const V3 shake = mul(noise(26.0, 2), 0.012 * (1.0 - down));
    for (int side = 0; side < 2; ++side) {
        const double own = side == 1 ? 1.0 : -1.0;
        const V3 wide{-0.12, own * 0.97, 0.19};
        const V3 lowered{0.16, own * 0.52, -0.66};
        aimArm(side, add(mix(wide, lowered, down), shake), mix({0.94, -own * 0.10, 0.25}, {0.35, -own * 0.45, -0.80}, down), mix({-0.05, own * 0.95, 0.38}, {0.45, own * 0.45, -0.70}, down),
               mix({-0.45, own * 0.10, -0.90}, {-0.75, own * 0.60, -0.20}, down), 1.0 - 0.25 * down, mix(3.0, 16.0, down), mix(19.0, 9.0, down));
    }
    trunk(mix(-17.0, 7.0, down), 0.0, 0.0, mix(-21.0, 4.0, down), 0.0, mix(9.0, 0.0, down), mix(9.0, 0.0, down), 0.085 * lands * calm, mix(17.0, 9.0, down));
    const double up = 1.0 - down;
    float_(up * (1.0 - 0.75 * run), 0.36 * up * (1.0 - 0.2 * run), in.on && down <= 0.0 ? 9.0 : 13.0);
}

// The singularity: something that won't be pressed together is pressed together. The hands close on it from both sides before the
// breastbone, slower and slower, arms, shoulders and back all behind them and shaking; then it gives, and both go out after it toward
// where it opens, fingers spread, held there a moment as if by a rope.
void Motion::crush(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const double still = 1.0 - part(in.speed, 0.15, 0.7);
    V3 way = normal(in.way);
    const double turned = yawOf(way);
    const double raised = std::asin(std::clamp(way.z, -1.0, 1.0)) * kDegrees;
    way = normal(add(way, {std::max(0.0, 0.25 - way.x), 0.0, 0.0}));
    if (in.on && in.swing < 0.0f) {
        const double p = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
        const double shut = 1.0 - (1.0 - p) * (1.0 - p);
        const double strain = part(p, 0.25, 0.95);
        const V3 shake = mul(noise(21.0, 1), 0.003 + 0.017 * strain);
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            // The shoulders are 0.62 of an arm apart: at the end a fist's width is left between the palms.
            const V3 hand = mix({0.50, own * 0.16, -0.16}, {0.44, -own * 0.19, -0.24}, shut);
            aimArm(arm, add(hand, mul(shake, own)), {0.05, -own * 1.0, 0.0}, mix({0.80, own * 0.05, 0.60}, {0.60, own * 0.10, 0.80}, strain), {-0.15, own * 0.95, 0.05 - 0.25 * strain}, part(for_, 0.0, 0.26), 12.0 + 26.0 * strain, 12.0);
        }
        trunk(4.0 + 12.0 * strain, 0.4 * turned + 1.6 * sway(clock_ * 14.0, 3) * strain, 0.0, 10.0 * strain - 0.4 * raised, 0.7 * turned, 3.0 + 9.0 * strain, 3.0 + 9.0 * strain, (0.030 + 0.055 * strain) * calm, 9.0);
        drive(-0.030 * strain * calm, 0.0, 12.0 * strain, 10.0);
        return;
    }
    stepOut(still > 0.5 ? 0.30 : 0.0, 0.26);
    const double held = in.on ? 1.0 : 1.0 - 0.55 * part(since_, 0.10, kCrushAfter);
    const V3 shake = mul(noise(26.0, 2), 0.014 * held);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        const V3 fingers = normal(add(V3{0.0, own * 0.55, 0.85}, mul(way, 0.45)));
        aimArm(arm, add(add(mul(way, 0.92 * held), {0.0, -own * 0.06, 0.02}), shake), way, fingers, {-0.1, own * 0.8, -0.55}, 1.0, 12.0, 24.0);
    }
    trunk(15.0 * held, 0.35 * turned, 0.0, -0.7 * raised, 0.7 * turned, 5.0, 5.0, 0.045 * calm, 16.0);
    drive(0.090 * held * calm, 14.0 * still * held, 12.0 * held, 14.0);
}

// The shockwave: the right knee comes up with both arms, high over the head, the back arched as far as it goes; then all of it comes
// down at once, the foot flat on the ground, the fists past the hips, and the chest and the roar go out over it (sneed 2026-12-28).
void Motion::shock(const Input& in) {
    const double still = 1.0 - part(in.speed, 0.8, 2.2);
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const double turned = yawOf(normal(in.way));
    if (in.on && in.swing < 0.0f) {
        const double p = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
        const bool falls = p >= 0.773;
        if (still > 0.5) {
            stamp(falls ? Stamp::Fall : Stamp::Up, falls ? kStampFall : 0.34);
        }
        const double up = part(p, 0.0, 0.55);
        const V3 shake = mul(noise(17.0, 1), 0.012 * up);
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            const Stop way[] = {{0.0, {0.22, own * 0.20, -0.78}}, {0.45, {0.62, own * 0.34, -0.12}}, {1.0, {0.0, own * 0.26, 0.90}}};
            if (falls) {
                aimArm(arm, {0.52, own * 0.34, 0.06}, {0.3, -own * 0.6, -0.7}, {0.9, 0.0, 0.1}, {-0.2, own * 0.9, -0.3}, 1.0, 58.0, 19.0);
            } else {
                aimArm(arm, add(along(way, up), mul(shake, own)), mix({0.4, -own * 0.8, 0.3}, {0.75, -own * 0.55, 0.0}, up), mix({0.8, 0.0, -0.4}, {-0.10, -own * 0.10, 0.95}, up), {0.05, own * 0.95, -0.15}, part(for_, 0.0, 0.16),
                       10.0 + 24.0 * up, 20.0);
            }
        }
        const double load = part(p, 0.05, 0.6);
        trunk(falls ? 10.0 : -15.0 * load, 0.35 * turned, falls ? 0.0 : -3.5 * load * still, falls ? 0.0 : -12.0 * load, 0.7 * turned, falls ? 4.0 : 15.0 * load, falls ? 4.0 : 15.0 * load, (falls ? 0.050 : 0.020 * load) * calm, falls ? 19.0 : 12.0);
        drive(falls ? 0.05 * calm : -0.030 * load * calm, 0.0, falls ? 6.0 : -4.0 * load, 13.0);
        return;
    }
    if (stamp_ == Stamp::Up) {
        stamp(Stamp::Fall, kStampFall);
    }
    // It lands: the knees take it, and the roar comes out of the whole of them.
    const double gone = in.on ? static_cast<double>(in.swing) : 1.0;
    const double held = in.on ? 1.0 : 1.0 - part(since_, 0.0, kShockAfter);
    const double hit = 1.0 - part(gone, 0.0, 0.35);
    const V3 shake = mul(noise(38.0, 2), 0.018 * held);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        aimArm(arm, add({-0.16 + 0.10 * hit, own * (0.42 + 0.06 * held), -0.58}, mul(shake, own)), {0.35, -own * 0.75, 0.45}, {0.55, own * 0.10, -0.80}, {-0.65, own * 0.75, 0.0}, 0.55 + 0.45 * held, 60.0 * held + 12.0, 23.0);
    }
    trunk((21.0 + 6.0 * hit) * mix(0.4, 1.0, held) + 1.5 * sway(clock_ * 31.0, 4) * held, 0.35 * turned, 0.0, (4.0 * hit - 9.0) * held, 0.7 * turned, 7.0 * held, 7.0 * held, (0.055 + 0.070 * hit) * calm, 19.0);
    drive((0.060 + 0.030 * still) * held * calm, 0.0, -8.0 * held, 15.0);
}

// The blast wave: everything drawn in and down round the breastbone, as if to smother something there; then it can't be held, and the arms
// and the chest are flung open by it.
void Motion::ring(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    if (in.on && in.swing < 0.0f) {
        const double p = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
        const double shut = part(p, 0.0, 0.7);
        const double strain = part(p, 0.4, 1.0);
        const V3 shake = mul(noise(23.0, 1), 0.004 + 0.016 * strain);
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            // One fist over the other before the breastbone, the elbows shut in on the ribs.
            const V3 hand = mix({0.46, own * 0.26, -0.30}, {0.40, -own * 0.20, arm == 1 ? -0.20 : -0.40}, shut);
            aimArm(arm, add(hand, mul(shake, own)), mix({0.0, -own * 0.8, 0.5}, {-0.95, -own * 0.2, 0.1}, shut), mix({0.8, 0.0, 0.3}, {0.15, -own * 0.95, 0.15}, shut), {0.10, own * 0.65, -0.75}, part(for_, 0.0, 0.18), 14.0 + 46.0 * shut, 14.0);
        }
        trunk(28.0 * shut + 1.4 * sway(clock_ * 17.0, 3) * strain, 0.0, 0.0, 26.0 * shut, 0.0, 9.0 * strain, 9.0 * strain, (0.040 + 0.110 * shut) * calm, 12.0);
        drive(-0.045 * shut * calm, 0.0, 16.0 * shut, 12.0);
        return;
    }
    const double held = in.on ? 1.0 : 1.0 - 0.6 * part(since_, 0.05, kRingAfter);
    const V3 shake = mul(noise(33.0, 2), 0.016 * held);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        aimArm(arm, add({0.02, own * 0.92 * held, 0.10 * held - 0.30 * (1.0 - held)}, mul(shake, own)), {0.75, own * 0.55, 0.15}, {-0.05, own * 0.95, 0.30}, {-0.5, own * 0.2, -0.8}, 1.0, 4.0, 20.0);
    }
    trunk(-15.0 * held, 0.0, 0.0, -17.0 * held, 0.0, 3.0, 3.0, 0.030 * calm, 19.0);
    drive(0.045 * held * calm, 0.0, -14.0 * held, 17.0);
}

// A frost nova: both hands go up over the brow with a breath, close there, and are driven down past the knees, palms to the ground, the
// whole body dropping behind them; the ring leaves as they stop. Then up out of it, the hands last.
void Motion::nova(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    if (in.on && in.swing < 0.0f) {
        const double p = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
        const double up = part(p, 0.0, 0.8);
        const double strain = part(p, 0.4, 1.0);
        const V3 shake = mul(noise(21.0, 1), 0.004 + 0.012 * strain);
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            const V3 hand = mix({0.52, own * 0.18, -0.20}, {0.34, -own * 0.10, 0.72}, up);
            aimArm(arm, add(hand, mul(shake, own)), mix({0.4, -own * 0.7, 0.4}, {0.55, -own * 0.75, -0.2}, up), mix({0.8, 0.0, 0.4}, {0.10, -own * 0.15, 0.98}, up), {0.15, own * 0.95, -0.30}, part(for_, 0.0, 0.16), 16.0 + 18.0 * up, 15.0);
        }
        trunk(4.0 - 14.0 * up + 1.2 * sway(clock_ * 17.0, 3) * strain, 0.0, 0.0, -14.0 * up, 0.0, 12.0 * up, 12.0 * up, 0.020 * calm, 13.0);
        drive(-0.030 * up * calm, 0.0, -8.0 * up, 13.0);
        return;
    }
    const double held = in.on ? 1.0 - 0.25 * part(static_cast<double>(in.swing), 0.55, 1.0) : 0.75 * (1.0 - part(since_, 0.0, kNovaAfter));
    const V3 shake = mul(noise(33.0, 2), 0.012 * held);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        aimArm(arm, add({0.40 - 0.06 * (1.0 - held), own * (0.16 + 0.12 * held), -0.86}, mul(shake, own)), {0.12, own * 0.10, -1.0}, {0.90, own * 0.42, -0.10}, {-0.45, own * 0.85, 0.25}, 1.0, 4.0, 24.0);
    }
    trunk(40.0 * held, 0.0, 0.0, 18.0 * held, 0.0, -2.0, -2.0, (0.170 * held + 0.010) * calm, 19.0);
    drive(-0.060 * held * calm, 0.0, 16.0 * held, 16.0);
}

// A shadowbolt (sneed 2026-12-31: a cast of its own): both hands drag the dark in from the sides and press it together at the right hip, the
// back bowed and turned over it as over something heavy; then the hips throw it, a long sling of the right arm that carries on across the
// body while the left is flung out behind.
void Motion::shadow(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    V3 way = normal(in.way);
    const double turned = yawOf(way);
    const double raised = std::asin(std::clamp(way.z, -1.0, 1.0)) * kDegrees;
    way = normal(add(way, {std::max(0.0, 0.25 - way.x), 0.0, 0.0}));
    const V3 cupped{0.40, 0.02, -0.60};
    const double ball = 0.55 * std::min(static_cast<double>(in.ball), 0.40);
    if (in.on && in.swing < 0.0f) {
        const double p = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
        const double drags = part(p, 0.04, 0.62);
        const double strain = part(p, 0.45, 1.0);
        const V3 shake = mul(noise(17.0, 2), 0.004 + 0.012 * strain);
        // Wide and low, then in: the right under it at the hip, the left over it from across the body.
        aimArm(1, add(mix({0.36, 0.62, -0.42}, cupped, drags), shake), mix({0.2, -0.6, -0.75}, {0.10, -0.55, 0.83}, drags), mix({0.7, 0.55, -0.4}, {0.85, -0.10, -0.45}, drags), {-0.65, 0.70, -0.20}, part(for_, 0.0, 0.14), 22.0 + 12.0 * strain, 19.0);
        aimArm(0, add(mix({0.40, -0.62, -0.40}, {0.60, 0.44, -0.36 + 0.5 * ball}, drags), mul(shake, -1.0)), mix({0.2, 0.6, -0.75}, {-0.35, 0.30, -0.88}, drags), mix({0.7, -0.55, -0.4}, {0.45, 0.85, -0.20}, drags), {0.05, -0.80, -0.55},
               part(for_, 0.0, 0.14), 22.0 + 16.0 * strain, 19.0);
        trunk(-5.0 + 24.0 * drags + 0.8 * sway(clock_ * 14.0, 4) * strain, 30.0 * drags + 0.25 * turned, 7.0 * drags, 6.0 * drags - 0.7 * raised, 0.7 * turned, 5.0 * drags, -3.0 * drags, (0.015 + 0.075 * drags) * calm, 13.0);
        drive(-0.035 * drags * calm, 0.0, 9.0 * drags, 13.0);
        return;
    }
    const double u = in.on ? static_cast<double>(in.swing) : 1.0;
    const double home = in.on ? 0.0 : part(since_, 0.06, kShadowAfter);
    const Stop sling[] = {{0.0, cupped}, {0.09, {0.22, 0.70, -0.38}}, {0.24, mul(normal(add(way, {0.0, 0.06, 0.0})), 0.98)}, {0.46, mul(normal(add(way, {0.0, -0.16, -0.02})), 0.98)}, {0.75, {0.66, -0.40, -0.18}}, {1.0, {0.42, -0.50, -0.42}}};
    const Stop flung[] = {{0.0, {0.60, 0.44, -0.40}}, {0.16, {0.46, -0.30, -0.40}}, {0.42, {-0.30, -0.62, -0.42}}, {1.0, {-0.46, -0.50, -0.50}}};
    const double open = part(u, 0.0, 0.24);
    aimArm(1, mix(along(sling, u), {0.30, -0.10, -0.66}, home), mix({0.55, -0.45, 0.70}, normal(add(way, {0.0, -0.35, -0.45})), open), mix({0.85, -0.10, -0.45}, normal(add(way, {0.0, -0.25 * open, 0.12})), open), {-0.30, 0.80, -0.45}, 1.0, 34.0 - 26.0 * open + 14.0 * home, 38.0);
    aimArm(0, mix(along(flung, u), {-0.05, -0.30, -0.76}, home), {-0.10, 0.45, -0.85}, mix({0.45, 0.85, -0.20}, {-0.35, -0.55, -0.70}, open), {-0.55, -0.75, -0.10}, 1.0, 26.0, 26.0);
    const double thrown = part(u, 0.0, 0.32);
    const double stays = 1.0 - home;
    trunk(mix(19.0, 24.0, thrown) * stays, (mix(30.0, -34.0, thrown) + 0.25 * turned) * stays, mix(7.0, -7.0, thrown) * stays, (4.0 - 0.7 * raised) * stays, 0.7 * turned, 0.0, 7.0 * thrown * stays, mix(0.090, 0.085, thrown) * calm * stays, 24.0);
    drive(0.060 * thrown * calm * stays, 24.0 * thrown * stays * calm, 12.0 * stays, 20.0);
}

// A dragon's breath: the clenched fists come forward as the chest fills and leans back; then a short crouch, the head goes forward and both
// arms are flung out behind while the fire comes; and one long rise out of it, the arms coming home last.
void Motion::breath(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const double still = 1.0 - part(in.speed, 0.15, 0.7);
    const V3 way = normal(in.way);
    const double turned = yawOf(way);
    const double raised = std::asin(std::clamp(way.z, -1.0, 1.0)) * kDegrees;
    const bool out = in.swing >= 0.0f;
    stepOut(still > 0.5 && (in.on ? out || in.power > 0.6f : since_ < 0.45 * kBreathAfter) ? 0.42 : 0.0, 0.26);
    if (in.on && !out) {
        const double full = part(in.power, 0.0, 0.8);
        const double tight = part(in.power, 0.35, 1.0);  // the fists shake with it
        const V3 shake = mul(noise(24.0, 1), 0.010 * tight);
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            const V3 hand = mix({0.40, own * 0.10, -0.46}, {0.70, own * 0.03, -0.03}, full);
            aimArm(arm, add(hand, mul(shake, own)), {0.05, -own * 0.95, -0.15}, {0.90, -own * 0.10, 0.35}, {-0.12, own * 0.72, -0.65}, part(for_, 0.0, 0.16), 34.0 + 40.0 * full, 17.0);
        }
        trunk(-19.0 * full, 0.35 * turned, 0.0, -0.6 * raised - 10.0 * full, 0.7 * turned, 11.0 * full, 11.0 * full, 0.015 * full * calm, 13.0);
        drive(-0.055 * full * calm, 0.0, 9.0 * full, 13.0);
        return;
    }
    const double held = in.on ? 1.0 : 1.0 - part(since_, 0.0, kBreathAfter);
    const double arms = in.on ? 1.0 : 1.0 - part(since_, 0.12, kBreathAfter);  // they come home after the back is up
    const V3 shake = mul(noise(29.0, 2), 0.012 * held);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        // From the chest down past the hips and up behind, the elbows outward all the way.
        const Stop swept[] = {{0.0, {0.40, own * 0.24, -0.52}}, {0.065, {0.0, own * 0.38, -0.78}}, {0.16, {-0.80, own * 0.44, -0.24}}, {1.0, {-0.74, own * 0.46, -0.34}}};
        const V3 hand = mix({-0.10, own * 0.20, -0.90}, along(swept, in.on ? in.swing : 1.0), arms);
        const double back = in.on ? part(in.swing, 0.0, 0.17) : 1.0;
        aimArm(arm, add(hand, mul(shake, own)), {0.10, -own * 0.90, -0.40}, mix({0.05, own * 0.05, -1.0}, mix({0.70, own * 0.10, -0.60}, {-0.88, own * 0.40, -0.25}, back), arms), mix({-0.15, own * 0.85, -0.45}, {-0.25, own * 0.90, 0.25}, back), arms, 74.0 * mix(0.3, 1.0, arms), in.on ? 25.0 : 13.0);
    }
    trunk((29.0 - 0.25 * raised) * held * mix(1.0, 0.8, run) + 1.2 * sway(clock_ * 27.0, 4) * held, 0.35 * turned * held, 0.0, (-0.95 * raised - 2.0) * held, 0.7 * turned * held, 5.0 * held, 5.0 * held, 0.165 * held * calm, in.on ? 21.0 : 12.0);
    drive(mix(0.05, 0.15, still) * held, 18.0 * still * held, -13.0 * held, in.on ? 18.0 : 11.0);
}

// The roots: down on the knees' give, both hands sink into the ground as it were and close on what lies in it; then the back heaves it
// out, hand over hand, and the fists wring it shut before the breastbone.
void Motion::roots(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const double turned = yawOf(normal(in.way));
    if (in.on && in.swing < 0.0f) {
        const double p = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
        const double down = part(p, 0.0, 0.50);
        const double grip = part(p, 0.40, 0.80);
        const double strain = part(p, 0.60, 1.0);
        const V3 shake = mul(noise(19.0, 1), 0.003 + 0.013 * strain);
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            const V3 hand = mix(mix({0.44, own * 0.10, -0.40}, {0.50, own * 0.06, -0.80}, down), {0.40, own * 0.10, -0.70}, strain);
            aimArm(arm, add(hand, mul(shake, own)), mix({0.35, -own * 0.10, -0.92}, {-0.45, -own * 0.55, -0.70}, grip), mix({0.92, own * 0.12, -0.20}, {0.55, -own * 0.15, -0.82}, grip), {-0.45, own * 0.85, -0.10},
                   part(for_, 0.0, 0.22), 6.0 + 50.0 * grip, 13.0);
        }
        trunk((22.0 * down + 5.0 * strain) * calm, 0.35 * turned, 0.0, 12.0 * down * (1.0 - 0.6 * strain), 0.7 * turned, 7.0 * strain, 7.0 * strain, 0.105 * down * calm, 11.0);
        drive(-0.035 * down * calm, 0.0, 8.0 * down, 10.0);
        return;
    }
    const double gone = in.on ? std::clamp(static_cast<double>(in.swing), 0.0, 1.0) : 1.0;
    const double wring = part(gone, 0.35, 0.85);
    const double held = in.on ? 1.0 : 1.0 - 0.6 * part(since_, 0.12, kRootsAfter);
    const V3 shake = mul(noise(23.0, 2), 0.013 * held);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        // Up along the body, then one fist over the other, turned against each other.
        const V3 up{0.46, own * 0.12, 0.02};
        const V3 shut{0.50, -own * 0.19, -0.13 + own * 0.09};
        aimArm(arm, add(mix(up, shut, wring), mul(shake, own)), mix({-0.70, -own * 0.55, 0.30}, {-0.35 * own, -own * 0.45, own * 0.85}, wring), mix({0.20, -own * 0.55, 0.80}, {0.75, -own * 0.65, 0.05}, wring),
               {-0.20, own * 0.90, -0.35}, 1.0, 64.0, 20.0);
    }
    trunk((-7.0 + 11.0 * wring) * held * calm, 0.35 * turned - 7.0 * wring * held, 0.0, 0.0, 0.7 * turned, 9.0 * held, 9.0 * held, (0.018 + 0.020 * wring) * calm, 17.0);
    drive(0.030 * held * calm, 0.0, 6.0 * wring, 14.0);
}

// Bound by roots (`power`: how fast they hold): the arms are drawn in against the body, one across the belly and one half up before
// the chest where it was caught, the knees give, and the whole of them pulls against it in heaves, with a breath between. Whoever has
// something in their hands keeps the arms round that.
void Motion::bound(const Input& in) {
    const double fast = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
    // Heaves: a hard pull that is held and trembles, then slack. Never two alike.
    const double beat = clock_ * 1.15 + 0.35 * sway(clock_ * 0.9, 3);
    const double cycle = beat - std::floor(beat);
    const double heave = part(cycle, 0.10, 0.26) * (1.0 - part(cycle, 0.58, 0.88));
    const double way = sway(std::floor(beat) * 2.7, 1) > 0.0 ? 1.0 : -1.0;
    const V3 shake = mul(noise(27.0, 1), 0.012 * heave);
    if (!in.armed) {
        aimArm(0, add({0.26 + 0.05 * heave, 0.13, -0.60 + 0.02 * heave}, shake), {-0.75, 0.10, -0.55}, {0.35, 0.90, -0.10}, {-0.55, -0.80, -0.35}, fast, 22.0 + 34.0 * heave, 13.0);
        aimArm(1, add({0.33 + 0.07 * heave, -0.05, -0.27 + 0.05 * heave}, mul(shake, -1.0)), {0.10, -0.95, -0.10}, {0.30, -0.35, 0.88}, {-0.40, 0.75, -0.62}, fast, 18.0 + 30.0 * heave, 13.0);
    }
    trunk((7.0 + 9.0 * heave * (way > 0.0 ? 1.0 : -0.9)) * fast, 11.0 * way * heave * fast, (3.0 + 5.0 * heave) * -way * fast, (6.0 - 20.0 * heave) * fast, 16.0 * way * heave, (4.0 + 7.0 * heave) * fast, (5.0 + 7.0 * heave) * fast,
          (0.050 + 0.020 * heave) * fast, 10.0);
}

// The meteor: something huge and far away is torn loose and hauled down. Both arms go up past the face as far as they reach, the eyes with
// them; the hands close on it, it doesn't want to come, the back arches and the knees give; then it comes, and arms, shoulders and
// back all go down after it, one foot out, and the fists open towards the ground it is meant for.
void Motion::haul(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const double still = 1.0 - part(in.speed, 0.15, 0.7);
    const double turned = yawOf(normal(in.way));
    if (in.on && in.swing < 0.0f) {
        const double p = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
        const double up = part(p, 0.0, 0.62);
        const double grip = part(p, 0.42, 0.66);
        const double strain = part(p, 0.60, 1.0);
        const V3 shake = mul(noise(15.0, 1), 0.002 + 0.017 * strain);
        static constexpr Stop kWay[] = {{0.0, {0.26, 0.10, -0.72}}, {0.35, {0.60, 0.05, -0.20}}, {0.70, {0.52, 0.06, 0.62}}, {1.0, {0.24, 0.06, 0.93}}};
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            V3 hand = along(kWay, arm == 1 ? up : 0.94 * up);  // never quite together
            hand.y *= own;
            hand = add(hand, {0.05 * strain, own * 0.02 * strain, -0.15 * strain});
            aimArm(arm, add(hand, mul(shake, own)), mix({0.2, -own * 0.3, -0.9}, {0.95, 0.0, 0.30}, up), mix({0.85, 0.0, -0.4}, mix({0.10, own * 0.12, 1.0}, {-0.40, own * 0.10, 0.90}, grip), up),
                   mix({-0.4, own * 0.85, -0.3}, {0.35, own * 0.90, -0.25}, up), part(for_, 0.0, 0.32), mix(8.0, 66.0, grip), 11.0);
        }
        trunk(mix(5.0, -11.0, up) - 4.0 * strain, 0.45 * turned + 1.4 * sway(clock_ * 11.0, 3) * strain, 0.0, mix(4.0, -34.0, up), 0.7 * turned, 16.0 * up, 16.0 * up, (0.012 + 0.055 * strain) * calm, 9.0);
        drive(-0.020 * strain * calm, 0.0, 10.0 * strain, 10.0);
        return;
    }
    stepOut(still > 0.5 ? 0.32 : 0.0, 0.24);
    const double s = in.on ? std::clamp(static_cast<double>(in.swing), 0.0, 1.0) : 1.0;
    const double back = in.on ? 0.0 : part(since_, 0.12, kHaulAfter);
    static constexpr Stop kDown[] = {{0.0, {0.34, 0.08, 0.74}}, {0.28, {0.72, 0.09, 0.34}}, {0.55, {0.74, 0.12, -0.36}}, {1.0, {0.40, 0.24, -0.74}}};
    const double open = part(s, 0.45, 0.80);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        V3 hand = along(kDown, s);
        hand.y *= own;
        aimArm(arm, mix(hand, {0.28, own * 0.16, -0.82}, back), mix({0.75, 0.0, -0.55}, {0.35, -own * 0.10, -0.90}, open), mix({0.35, 0.0, 0.90}, {0.80, own * 0.35, -0.25}, open), {-0.35, own * 0.90, 0.05}, 1.0,
               mix(66.0, 6.0, open), 20.0);
    }
    const double held = 1.0 - 0.8 * back;
    trunk(mix(-6.0, 34.0, part(s, 0.05, 0.60)) * held, 0.40 * turned, 0.0, mix(-24.0, 2.0, part(s, 0.1, 0.6)) * held, 0.7 * turned, 5.0, 5.0, 0.085 * calm * held, 15.0);
    drive(0.085 * held * calm, 16.0 * still * held, 10.0 * held, 13.0);
}

// The scream: both hands come up to the temples as if to hold the head together, the back curls over it and the face goes down. Then
// it gets out: the head is thrown at them, the chest after it, the hands torn away back and out, and the whole body shakes with it
// until there is no more. The mouth stays shut: it is no voice.
void Motion::scream(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const double still = 1.0 - part(in.speed, 0.15, 0.7);
    const V3 way = normal(in.way);
    const double turned = yawOf(way);
    const double raised = std::asin(std::clamp(way.z, -1.0, 1.0)) * kDegrees;
    stepOut(still > 0.5 && (in.swing >= 0.0f || !in.on || in.power > 0.7f) ? 0.36 : 0.0, 0.24);
    if (in.on && in.swing < 0.0f) {
        const double load = part(in.power, 0.0, 0.85);
        const V3 shake = mul(noise(27.0, 1), 0.003 + 0.013 * load);
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            // Up past the chest and in beside the head, a hand's breadth off it, the fingers over the temples: there early, then they press.
            const double up = part(in.power, 0.0, 0.42);
            const V3 hand = mix({0.44, own * 0.22, 0.02}, {0.30, -own * (0.02 + 0.05 * load), 0.42}, up);
            aimArm(arm, add(hand, shake), {-0.20, -own * 1.0, 0.05}, mix({0.5, 0.0, 0.8}, {-0.15, -own * 0.30, 1.0}, up), {0.30, own * 0.85, -0.55}, part(for_, 0.0, 0.10), 24.0 + 8.0 * load, 16.0);
        }
        trunk(16.0 * load, 0.30 * turned, 0.0, 30.0 * load, 0.45 * turned, 11.0 * load, 11.0 * load, (0.030 + 0.055 * load) * calm, 13.0);
        drive(-0.045 * load * calm, 0.0, 12.0 * load, 12.0);
        return;
    }
    // Hard at first, then it runs out of them.
    const double gone = in.on ? static_cast<double>(in.swing) : 1.0;
    const double held = in.on ? 1.0 - 0.25 * part(gone, 0.55, 1.0) : 0.75 - 0.35 * part(since_, 0.04, kScreamAfter);
    const V3 shake = mul(noise(43.0, 2), 0.026 * held * (1.0 - 0.5 * gone));
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        // Off the head to the front first, then wide and back.
        const double torn = in.on ? part(gone, 0.0, 0.42) : 1.0;
        const V3 out = mix(mix({0.40, own * 0.20, 0.30}, {0.34, own * 0.62, 0.0}, std::min(2.0 * torn, 1.0)), mix({0.05, own * 0.42, -0.70}, {-0.30, own * 0.64, -0.42}, held), torn);
        aimArm(arm, add(out, mul(shake, own)), {0.60, -own * 0.15, -0.60}, {0.10, own * 0.70, -0.60}, {-0.75, own * 0.55, 0.10}, 1.0, 26.0, 17.0);
    }
    trunk((19.0 * calm + 2.6 * sway(clock_ * 31.0, 4)) * held, 0.35 * turned, 1.4 * sway(clock_ * 29.0, 9) * held, -0.8 * raised - 7.0 * held, 0.85 * turned, 3.0, 3.0, 0.050 * calm, 21.0);
    drive(0.10 * still * held, 12.0 * still * held, -16.0 * held, 17.0);
}

// The blizzard: both arms go up from low at the sides and stir the sky round over the head, wider and harder, the whole body turning under
// them, until the cloud over there hangs on their hands; then they tear it open, both arms down and apart as if through a heavy curtain.
void Motion::blizzard(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const double still = 1.0 - part(in.speed, 0.15, 0.7);
    const V3 way = normal(in.way);
    const double turned = yawOf(way);
    stepOut(still > 0.5 && (in.swing >= 0.0f || !in.on || in.power > 0.80f) ? 0.34 : 0.0, 0.26);
    if (in.on && in.swing < 0.0f) {
        const double up = part(in.power, 0.0, 0.45);
        const double hard = part(in.power, 0.25, 1.0);
        const double round = 1.1 + 7.2 * for_;
        const V3 shake = mul(noise(14.0, 1), 0.003 + 0.012 * hard);
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            const double at = round + (arm == 1 ? 0.0 : 2.2);  // one hand after the other, never into each other
            const V3 stir{0.17 * std::cos(at), 0.15 * std::sin(at), 0.05 * std::sin(at + 0.8)};
            const V3 hand = add(mix({0.26, own * 0.40, -0.66}, {0.32, own * 0.20, 0.72}, up), mul(stir, (0.35 + 0.65 * hard) * up));
            aimArm(arm, add(hand, shake), mix({0.35, -own * 0.2, 0.9}, {0.55, -own * 0.25, 0.75}, up), mix({0.7, own * 0.45, 0.1}, {0.10, own * 0.30, 0.95}, up), {0.10, own * 0.9, -0.45}, part(for_, 0.0, 0.25), 14.0 + 12.0 * hard, 12.0);
        }
        trunk(-11.0 * up * calm + 2.5 * std::cos(round - 0.6) * hard, 0.35 * turned + 7.0 * std::sin(round - 0.6) * hard * calm, 3.0 * std::cos(round + 0.7) * hard * calm, mix(4.0, -20.0, up), 0.7 * turned, 13.0 * up, 13.0 * up,
              mix(0.045, 0.012, up) * calm, 9.0);
        drive(-0.030 * hard * calm * still, 0.0, 0.0, 9.0);
        return;
    }
    const double gone = in.on ? static_cast<double>(in.swing) : 1.0;
    const double torn = in.on ? part(gone, 0.05, 0.62) : 1.0;
    const double held = in.on ? 1.0 : 1.0 - 0.6 * part(since_, 0.10, kBlizzardAfter);
    const V3 shake = mul(noise(24.0, 2), 0.010 * held);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        const V3 hand = mix(mix({0.40, own * 0.16, 0.66}, {0.80, own * 0.18, 0.02}, std::min(1.0, 2.0 * torn)), {0.34, own * 0.50, -0.62}, std::max(0.0, 2.0 * torn - 1.0));
        aimArm(arm, add(hand, shake), mix({0.6, -own * 0.1, -0.7}, {0.1, own * 0.35, -0.9}, torn), mix({0.4, 0.0, 0.9}, {0.75, own * 0.35, -0.5}, torn), {-0.15, own * 0.9, -0.2}, 1.0, mix(38.0, 20.0, torn), 22.0);
    }
    trunk(mix(-6.0, 25.0, torn) * calm * mix(0.5, 1.0, held), 0.35 * turned, 0.0, mix(-6.0, -12.0, torn), 0.8 * turned, mix(12.0, 1.0, torn), mix(12.0, 1.0, torn), mix(0.012, 0.070, torn) * calm * mix(0.6, 1.0, held), 16.0);
    drive(0.10 * torn * still * held, 14.0 * torn * still * held, 12.0 * torn * held, 15.0);
}

// The crushing wave: they sink low with both hands by the ground, palms up, as if under something heavy; heave it up over the head with the
// whole back while the water rises; and throw it forward with both palms and all their weight.
void Motion::tide(const Input& in) {
    const double run = std::clamp((in.speed - 1.6) / 3.0, 0.0, 1.0);
    const double calm = 1.0 - 0.45 * run;
    const double still = 1.0 - part(in.speed, 0.15, 0.7);
    const double turned = yawOf(normal(in.way));
    stepOut(still > 0.5 && (in.swing >= 0.0f || !in.on || in.power > 0.25f) ? 0.36 : 0.0, 0.30);
    if (in.on && in.swing < 0.0f) {
        const double low = part(in.power, 0.0, 0.7);
        const double hard = part(in.power, 0.4, 1.0);
        const V3 shake = mul(noise(15.0, 1), 0.010 * hard);
        for (int arm = 0; arm < 2; ++arm) {
            const double own = arm == 1 ? 1.0 : -1.0;
            const V3 hand = mix({0.36, own * 0.34, -0.60}, {0.34, own * 0.30, -0.80}, low);
            aimArm(arm, add(hand, mul(shake, own)), mix({0.4, -own * 0.6, 0.4}, {0.35, -own * 0.25, 0.90}, low), mix({0.8, 0.0, -0.4}, {0.80, -own * 0.30, -0.35}, low), {-0.45, own * 0.85, -0.1}, part(for_, 0.0, 0.22),
                   12.0 + 26.0 * hard, 12.0);
        }
        trunk(25.0 * low * calm, 0.35 * turned, 0.0, 4.0 * low, 0.7 * turned, 9.0 * low, 9.0 * low, 0.105 * low * calm, 9.0);
        drive(-0.045 * low * calm * still, 0.0, 6.0 * low, 9.0);
        return;
    }
    const double gone = in.on ? static_cast<double>(in.swing) : 1.0;
    const double held = in.on ? 1.0 : 1.0 - part(since_, 0.05, kTideAfter);
    const double heave = part(gone, 0.0, 0.46);
    const double shove = part(gone, 0.50, 0.70);
    const double rests = part(gone, 0.84, 1.0);
    const V3 shake = mul(noise(23.0, 2), 0.011 * (heave * (1.0 - shove) + 0.6 * shove) * held);
    for (int arm = 0; arm < 2; ++arm) {
        const double own = arm == 1 ? 1.0 : -1.0;
        const Stop way[] = {{0.0, {0.34, own * 0.30, -0.80}}, {0.5, {0.70, own * 0.34, 0.02}}, {1.0, {0.08, own * 0.26, 0.92}}};
        const V3 up = along(way, heave);
        const V3 hand = mix(mix(up, {0.90, own * 0.17, 0.08}, shove), {0.55, own * 0.28, -0.42}, 0.6 * rests);
        const V3 palm = mix(mix({0.35, -own * 0.25, 0.90}, {0.45, -own * 0.10, 0.85}, heave), {0.97, 0.0, -0.05}, shove);
        const V3 fingers = mix(mix({0.80, -own * 0.30, -0.35}, {-0.45, own * 0.25, 0.80}, heave), {0.10, own * 0.20, 0.95}, shove);
        aimArm(arm, add(hand, mul(shake, own)), palm, fingers, {-0.10, own * 0.92, -0.30}, 1.0, mix(36.0, 14.0, shove), mix(15.0, 23.0, shove));
    }
    const double back = heave * (1.0 - shove);
    trunk((mix(25.0, 0.0, heave) - 14.0 * back + 23.0 * shove) * calm * mix(0.45, 1.0, held), 0.35 * turned, 0.0, -13.0 * back - 7.0 * shove, 0.75 * turned, 13.0 * back + 3.0 * shove, 13.0 * back + 3.0 * shove,
          mix(mix(0.105, 0.012, heave), 0.070, shove) * calm * mix(0.6, 1.0, held), mix(13.0, 18.0, shove));
    drive(mix(-0.045, 0.115, shove) * still * calm * held, 0.0, (mix(6.0, -5.0, heave) + 13.0 * shove) * held, 15.0);
}

// In a blizzard: bent into the wind, the shoulders up round the ears, a forearm before the brow and the other arm pressed to the ribs. The
// colder they are (power) the smaller they make themselves, and the more they shake. With something in their hands only the trunk does it.
void Motion::braced(const Input& in) {
    const double cold = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
    const double firm = part(for_, 0.0, 0.5);
    const V3 way = normal(in.way);
    const double gust = 0.5 + 0.5 * sway(clock_ * 2.1, 2);
    const V3 shiver = mul(noise(34.0, 1), 0.004 + 0.012 * cold);
    if (!in.armed) {
        const V3 before = add(V3{0.44, -0.20, 0.30}, V3{-0.03 * gust, 0.10 * std::clamp(way.y, -1.0, 1.0), 0.03 * gust});
        aimArm(1, add(before, shiver), {0.75, 0.10, -0.60}, {0.05, -0.90, 0.35}, {0.45, 0.75, -0.45}, 0.95 * firm, 26.0, 7.5);
        aimArm(0, add(V3{0.30, 0.16, -0.40 + 0.06 * cold}, mul(shiver, -1.0)), {-0.90, 0.05, -0.20}, {0.25, 0.95, 0.10}, {-0.35, -0.85, -0.50}, 0.95 * firm, 34.0, 6.5);
    }
    trunk((9.0 + 9.0 * cold + 5.0 * gust) * std::clamp(0.55 + 0.45 * way.x, 0.0, 1.0) * firm, 6.0 * way.y * firm + 0.8 * sway(clock_ * 30.0, 6) * cold, (5.0 + 4.0 * gust) * way.y * firm, (12.0 + 8.0 * cold) * firm, -12.0 * way.y,
          (8.0 + 7.0 * cold) * firm, (8.0 + 7.0 * cold) * firm, (0.025 + 0.035 * cold) * firm, 7.0);
}

// The guard: both hands gather it at the belly for a moment and drive it out before the breastbone, palms to it, one a little over the
// other; then they stand behind it with their weight low. What strikes it (`swing`, 1 as it does and down from there) comes through the
// arms into the shoulders and the back; the more it has taken (`power`), the more it costs to hold.
void Motion::ward(const Input& in) {
    const double out = part(for_, 0.09, 0.17);
    const double tired = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
    const double blow = std::clamp(static_cast<double>(in.swing), 0.0, 1.0);
    const V3 shake = mul(noise(24.0, 1), 0.003 + 0.011 * tired * tired + 0.016 * blow);
    const double breath = sway(clock_ * 1.6, 3);
    for (int side = 0; side < 2; ++side) {
        const double own = side == 1 ? 1.0 : -1.0;
        const V3 belly{0.36, -own * 0.16, -0.50 + 0.04 * own};
        const V3 held{0.80 - 0.13 * blow - 0.05 * tired + 0.008 * breath, -own * 0.20, -0.06 + 0.075 * own};
        aimArm(side, add(mix(belly, held, out), shake), mix({0.10, -own * 0.95, 0.10}, {0.99, -own * 0.05, 0.06}, out), mix({0.90, -own * 0.10, 0.25 * own}, {0.12, own * 0.42, 0.90}, out),
               mix({-0.60, own * 0.75, -0.30}, {-0.15, own * 0.70, -0.72}, out), 1.0, mix(30.0, 9.0, out), mix(24.0, 21.0, out));
    }
    trunk(mix(16.0, 9.0, out) - 7.0 * blow + 4.0 * tired, 0.0, 0.0, mix(14.0, 2.0, out) + 9.0 * blow, 0.0, 4.0 + 9.0 * blow + 5.0 * tired, 4.0 + 9.0 * blow + 5.0 * tired, 0.070 + 0.012 * blow + 0.015 * tired, 14.0);
}

// Under a hail of blows: both arms up and in, forearms before the face and the ribs, elbows down, chin behind the fists. Each blow
// (`swing`) knocks them back on the chest; at `power` 0 they have been beaten down before the belly, and the head is open. Only the arms: how the body reels is the reaction's own. So whoever stands close before
// them doesn't get their flung-out arms in the face. With something in the hands they stay as they are.
void Motion::cover(const Input& in) {
    if (in.armed) {
        return;
    }
    const double up = part(for_, 0.0, 0.12);
    const double blow = std::clamp(static_cast<double>(in.swing), 0.0, 1.0);
    const double high = std::clamp(static_cast<double>(in.power), 0.0, 1.0);
    const V3 shake = mul(noise(15.0, 1), 0.012 + 0.030 * blow);
    for (int side = 0; side < 2; ++side) {
        const double own = side == 1 ? 1.0 : -1.0;
        const V3 hand = mix({0.42, own * 0.02, -0.46 + 0.07 * own}, {0.44 - 0.09 * blow + 0.03 * own, -own * (0.07 - 0.10 * blow), 0.22 + 0.06 * own - 0.12 * blow}, high);
        aimArm(side, add(hand, shake), mix({-0.75, -own * 0.55, 0.35}, {-0.80, -own * 0.60, 0.05}, high), mix({0.55, -own * 0.70, 0.30}, {-0.12, -own * 0.22, 0.95}, high),
               mix({-0.30, own * 0.95, -0.50}, {-0.05, own * 0.70, -0.80}, high), 0.95 * up, 52.0, 17.0);
    }
}

const Pose& Motion::step(const Input& in, float seconds) {
    const double all = std::clamp(static_cast<double>(seconds), 0.0, 0.25);
    if (all <= 0.0) {
        return pose_;
    }
    const int bits = std::max(1, static_cast<int>(std::ceil(all * 120.0)));
    const double dt = all / bits;
    if (in.on && !wasOn_) {
        for_ = 0.0;
    }
    if (!in.on && wasOn_) {
        since_ = 0.0;
        // Did it go off, or was it knocked out of them? Only what went off is followed through.
        least_ = followed(last_);
    }
    if (in.on) {
        last_ = in;
    }
    wasOn_ = in.on;
    for (int b = 0; b < bits; ++b) {
        clock_ += dt;
        for_ += dt;
        since_ += in.on ? 0.0 : dt;
        if (in.on || since_ < least_) {
            Input now = last_;
            now.on = in.on;
            now.speed = in.speed;
            switch (now.kind) {
                case Kind::Fire: fire(now); break;
                case Kind::Storm: storm(now); break;
                case Kind::Mind: mind(now); break;
                case Kind::Frost: frost(now); break;
                case Kind::Knell: knell(now); break;
                case Kind::Bolt: bolt(now); break;
                case Kind::Maw: maw(now); break;
                case Kind::Blink: blink(now); break;
                case Kind::Chain: chain(now); break;
                case Kind::Rise: rise(now); break;
                case Kind::Crush: crush(now); break;
                case Kind::Halt: halt(now); break;
                case Kind::Shock: shock(now); break;
                case Kind::Ring: ring(now); break;
                case Kind::Breath: breath(now); break;
                case Kind::Roots: roots(now); break;
                case Kind::Bound: bound(now); break;
                case Kind::Haul: haul(now); break;
                case Kind::Scream: scream(now); break;
                case Kind::Blizzard: blizzard(now); break;
                case Kind::Tide: tide(now); break;
                case Kind::Braced: braced(now); break;
                case Kind::Nova: nova(now); break;
                case Kind::Shadow: shadow(now); break;
                case Kind::Ward: ward(now); break;
                case Kind::Cover: cover(now); break;
            }
        } else {
            rest(5.2);
        }
        walkStep(dt);
        stampStep(dt);
        for (Spring& s : s_) {
            // Without overshoot, and exact for any step, so it can't ring or blow up.
            s.led += (s.to - s.led) * (1.0 - std::exp(-s.rate * 1.3 * dt));
            const double x = s.at - s.led;
            const double e = std::exp(-s.rate * dt);
            const double k = (s.speed + s.rate * x) * dt;
            s.at = s.led + (x + k) * e;
            s.speed = (s.speed - s.rate * k) * e;
        }
        const auto read = [this](int i) { return V3{s_[i].at, s_[i + 1].at, s_[i + 2].at}; };
        for (int side = 0; side < 2; ++side) {
            ArmPose& a = pose_.arm[side];
            const int o = side * PerArm;
            a.hand = read(o + Hand);
            a.palm = read(o + Palm);
            a.fingers = read(o + Fingers);
            a.pole = read(o + Pole);
            a.weight = static_cast<float>(std::clamp(s_[o + Weight].at, 0.0, 1.0));
            a.curl = static_cast<float>(s_[o + Curl].at);
            pose_.raise[side] = static_cast<float>(s_[RaiseL + side].at);
        }
        pose_.bend = static_cast<float>(s_[Bend].at);
        pose_.twist = static_cast<float>(s_[Twist].at);
        pose_.lean = static_cast<float>(s_[Lean].at);
        pose_.nod = static_cast<float>(s_[Nod].at);
        pose_.look = static_cast<float>(s_[Look].at);
        pose_.heed = static_cast<float>(std::clamp(s_[Heed].at, 0.0, 1.0));
        pose_.sink = static_cast<float>(std::max(0.0, s_[Sink].at));
        pose_.push = static_cast<float>(s_[Push].at);
        pose_.step = static_cast<float>(ahead_.at);
        pose_.lift = static_cast<float>(std::max(0.0, lift_.at));
        pose_.stepRight = static_cast<float>(aheadRight_.at);
        pose_.liftRight = static_cast<float>(std::max(0.0, liftRight_.at));
        pose_.heel = static_cast<float>(std::max(0.0, s_[Heel].at));
        pose_.reach = static_cast<float>(s_[Reach].at);
        pose_.air = static_cast<float>(std::clamp(s_[Air].at, 0.0, 1.0));
        pose_.rise = static_cast<float>(std::max(0.0, s_[Rise].at));
        const V3 palm = normal(pose_.arm[1].palm);
        pose_.orb = add(pose_.arm[1].hand, add(mul(normal(pose_.arm[1].fingers), 0.13), mul(palm, 0.08 + 0.95 * static_cast<double>(last_.ball))));
    }
    return pose_;
}

// ---- The bones

namespace {

V3 turned(const Frame& f, const V3& local) { return add(add(mul(f.x, local.x), mul(f.y, local.y)), mul(f.z, local.z)); }
V3 inside(const Frame& f, const V3& way) { return {dot(way, f.x), dot(way, f.y), dot(way, f.z)}; }

}  // namespace

bool Rig::under(int bone, int top) const {
    for (; bone >= 0; bone = parent_[static_cast<size_t>(bone)]) {
        if (bone == top) {
            return true;
        }
    }
    return false;
}

bool Rig::build(const std::vector<std::string>& names, const std::vector<int>& parent, const std::vector<Frame>& rest) {
    ready_ = false;
    parent_ = parent;
    spine_.clear();
    const int count = static_cast<int>(names.size());
    if (parent.size() != names.size() || rest.size() != names.size()) {
        return false;
    }
    const auto find = [&](const std::string& name) {
        const auto at = std::find(names.begin(), names.end(), name);
        return at == names.end() ? -1 : static_cast<int>(at - names.begin());
    };
    pelvis_ = find("pelvis");
    neck_ = find("neck_01");
    head_ = find("head");
    for (int i = 1; i <= 5; ++i) {
        if (const int bone = find("spine_0" + std::to_string(i)); bone >= 0) {
            spine_.push_back(bone);
        }
    }
    bool all = pelvis_ >= 0 && head_ >= 0 && !spine_.empty();
    for (int side = 0; side < 2; ++side) {
        const std::string end = side == 0 ? "_l" : "_r";
        clavicle_[side] = find("clavicle" + end);
        upper_[side] = find("upperarm" + end);
        lower_[side] = find("lowerarm" + end);
        hand_[side] = find("hand" + end);
        thigh_[side] = find("thigh" + end);
        calf_[side] = find("calf" + end);
        foot_[side] = find("foot" + end);
        ball_[side] = find("ball" + end);
        all = all && upper_[side] >= 0 && lower_[side] >= 0 && hand_[side] >= 0 && thigh_[side] >= 0 && calf_[side] >= 0 && foot_[side] >= 0;
        finger_[side].clear();
        for (const char* finger : {"index_0", "middle_0", "ring_0", "pinky_0"}) {
            for (int i = 1; i <= 3; ++i) {
                if (const int bone = find(finger + std::to_string(i) + end); bone >= 0) {
                    finger_[side].push_back(bone);
                }
            }
        }
        for (int i = 0; i < 3; ++i) {
            thumb_[side][i] = find("thumb_0" + std::to_string(i + 1) + end);
        }
        const int index = find("index_01" + end), pinky = find("pinky_01" + end), middle = find("middle_01" + end);
        fingers_[side] = palm_[side] = V3{};
        if (all && index >= 0 && pinky >= 0 && middle >= 0) {
            const auto at = [&rest](int bone) { return rest[static_cast<size_t>(bone)].at; };
            const Frame& hand = rest[static_cast<size_t>(hand_[side])];
            const V3 along1 = normal(sub(at(middle), hand.at));
            V3 palm = normal(cross(along1, sub(at(index), at(pinky))));
            // The palm is the side the fingers close to: at rest they are never bent back.
            const int tip = find("middle_03" + end);
            const V3 closes = tip >= 0 ? sub(sub(at(tip), at(middle)), mul(along1, dot(sub(at(tip), at(middle)), along1))) : V3{};
            if (dot(palm, closes) < 0.0) {
                palm = mul(palm, -1.0);
            }
            fingers_[side] = inside(hand, along1);
            palm_[side] = inside(hand, palm);
            const V3 over = sub(at(index), at(pinky));
            over_[side] = inside(hand, normal(sub(over, mul(along1, dot(over, along1)))));
        }
    }
    below_.assign(names.size(), {});
    for (int top = 0; top < count; ++top) {
        for (int bone = 0; bone < count; ++bone) {
            if (under(bone, top)) {
                below_[static_cast<size_t>(top)].push_back(bone);
            }
        }
    }
    face_ = crown_ = V3{};
    const int toe[2] = {find("ball_l"), find("ball_r")};
    if (all && toe[0] >= 0 && toe[1] >= 0) {
        // At rest it looks where its toes point.
        const auto at = [&rest](int bone) { return rest[static_cast<size_t>(bone)].at; };
        const Frame& head = rest[static_cast<size_t>(head_)];
        const V3 up = normal(sub(mul(add(at(upper_[0]), at(upper_[1])), 0.5), mul(add(at(thigh_[0]), at(thigh_[1])), 0.5)));
        V3 ahead = add(sub(at(toe[0]), at(foot_[0])), sub(at(toe[1]), at(foot_[1])));
        ahead = normal(sub(ahead, mul(up, dot(ahead, up))));
        face_ = inside(head, ahead);
        crown_ = inside(head, normal(sub(up, mul(ahead, dot(up, ahead)))));
    }
    ready_ = all;
    return ready_;
}

double Rig::armLength(const std::vector<Frame>& bones, int side) const {
    if (!ready_ || bones.size() != parent_.size()) {
        return 0.0;
    }
    const V3 elbow = bones[static_cast<size_t>(lower_[side])].at;
    return length(sub(elbow, bones[static_cast<size_t>(upper_[side])].at)) + length(sub(bones[static_cast<size_t>(hand_[side])].at, elbow));
}

void Rig::move(std::vector<Frame>& bones, int bone, const V3& by) const {
    for (const int i : below_[static_cast<size_t>(bone)]) {
        bones[static_cast<size_t>(i)].at = add(bones[static_cast<size_t>(i)].at, by);
    }
}

void Rig::turn(std::vector<Frame>& bones, int bone, const V3& axis, double degrees) const {
    if (bone < 0 || std::abs(degrees) < 1e-6) {
        return;
    }
    const V3 joint = bones[static_cast<size_t>(bone)].at;
    for (const int i : below_[static_cast<size_t>(bone)]) {
        Frame& f = bones[static_cast<size_t>(i)];
        f.at = add(joint, arm::rotate(sub(f.at, joint), axis, degrees));
        f.x = arm::rotate(f.x, axis, degrees);
        f.y = arm::rotate(f.y, axis, degrees);
        f.z = arm::rotate(f.z, axis, degrees);
    }
}

void Rig::between(std::vector<Frame>& bones, int bone, const V3& from, const V3& to) const {
    const V3 axis = cross(normal(from), normal(to));
    const double much = std::atan2(length(axis), dot(normal(from), normal(to))) * kDegrees;
    if (length(axis) > 1e-9) {
        turn(bones, bone, normal(axis), much);
    }
}

void Rig::look(std::vector<Frame>& bones, double yaw, double pitch, double heed, const V3& ahead, const V3& right, const V3& up) const {
    if (length(face_) <= 0.5) {
        return;
    }
    const auto at = [&bones](int bone) -> const Frame& { return bones[static_cast<size_t>(bone)]; };
    yaw /= kDegrees;
    pitch /= kDegrees;
    const V3 to = add(add(mul(ahead, std::cos(yaw) * std::cos(pitch)), mul(right, std::sin(yaw) * std::cos(pitch))), mul(up, -std::sin(pitch)));
    for (const int bone : {neck_, head_}) {
        if (bone < 0) {
            continue;
        }
        const double share = heed * (bone == neck_ ? 0.45 : 1.0);
        const V3 face = turned(at(head_), face_);
        const V3 axis = cross(face, to);
        if (length(axis) > 1e-6) {
            turn(bones, bone, normal(axis), std::min(70.0, std::atan2(length(axis), dot(face, to)) * kDegrees) * share);
        }
        // And the head level again.
        const V3 now = turned(at(head_), face_);
        const V3 crown = turned(at(head_), crown_);
        const V3 level = normal(sub(up, mul(now, dot(up, now))));
        turn(bones, bone, now, std::clamp(std::atan2(dot(cross(crown, level), now), dot(crown, level)) * kDegrees, -40.0, 40.0) * share * 0.8);
    }
}

// The arms, from where the shoulders are now.
void Rig::arms(std::vector<Frame>& bones, const ArmPose (&arm)[2], const V3& ahead, const V3& right, const V3& up) const {
    const auto at = [&bones](int bone) -> V3 { return bones[static_cast<size_t>(bone)].at; };
    const auto way = [&](const V3& v) { return add(add(mul(ahead, v.x), mul(right, v.y)), mul(up, v.z)); };
    for (int side = 0; side < 2; ++side) {
        const ArmPose& goal = arm[side];
        const double w = goal.weight;
        if (w <= 0.0005) {
            continue;
        }
        const V3 shoulder = at(upper_[side]), elbow = at(lower_[side]), wrist = at(hand_[side]);
        const double a = length(sub(elbow, shoulder)), b = length(sub(wrist, elbow));
        const Frame hand = bones[static_cast<size_t>(hand_[side])];
        const V3 to = add(shoulder, mix(sub(wrist, shoulder), mul(way(goal.hand), a + b), w));
        // Which side the elbow was on, or, if the arm hung straight, back and out as elbows go.
        const V3 line = normal(sub(wrist, shoulder));
        V3 own = sub(sub(elbow, shoulder), mul(line, dot(sub(elbow, shoulder), line)));
        const V3 usual = normal(way({-0.6, side == 0 ? -0.6 : 0.6, -0.3}));
        own = add(mul(own, 6.0 / (a + b)), mul(usual, 0.15));
        const arm::ArmSolve solved = arm::solveArm(shoulder, a, b, to, mix(own, way(goal.pole), w), arm::Limits{148.0, 70.0, 28.0, 85.0, 0.985});
        between(bones, upper_[side], sub(elbow, shoulder), sub(solved.elbow, shoulder));
        between(bones, lower_[side], sub(at(hand_[side]), at(lower_[side])), sub(solved.wrist, at(lower_[side])));
        if (length(palm_[side]) > 0.5) {
            // The hand between what the animation gave it, carried along by the arm, and what is asked.
            const Frame now = bones[static_cast<size_t>(hand_[side])];
            const V3 point = normal(mix(turned(now, fingers_[side]), normal(way(goal.fingers)), w));
            between(bones, hand_[side], turned(now, fingers_[side]), point);
            const V3 has = turned(bones[static_cast<size_t>(hand_[side])], palm_[side]);
            V3 want = mix(has, normal(way(goal.palm)), w);
            want = sub(want, mul(point, dot(want, point)));
            if (length(want) > 0.05) {
                const double much = std::atan2(dot(cross(has, normal(want)), point), dot(has, normal(want))) * kDegrees;
                turn(bones, hand_[side], point, much);
            }
            const V3 knuckles = normal(cross(turned(bones[static_cast<size_t>(hand_[side])], fingers_[side]), turned(bones[static_cast<size_t>(hand_[side])], palm_[side])));
            for (const int bone : finger_[side]) {
                turn(bones, bone, knuckles, goal.curl * w);
            }
            // A clenched fist takes the thumb in: along the hand first, then over the bent fingers.
            const double fist = part(goal.curl * w, 42.0, 70.0);
            if (fist > 0.0 && thumb_[side][0] >= 0 && thumb_[side][1] >= 0 && thumb_[side][2] >= 0) {
                const Frame& hand1 = bones[static_cast<size_t>(hand_[side])];
                const V3 on = turned(hand1, fingers_[side]), in = turned(hand1, palm_[side]), over = turned(hand1, over_[side]);
                const V3 lies[2] = {normal(add(add(mul(on, 0.72), mul(in, 0.62)), mul(over, 0.10))), normal(add(add(mul(on, 0.50), mul(in, 0.40)), mul(over, -0.62)))};
                // Spread fingers close up side by side.
                for (size_t i = 0; finger_[side].size() == 12 && i < 12; ++i) {
                    if (i % 3 < 2) {
                        const V3 now1 = normal(sub(at(finger_[side][i + 1]), at(finger_[side][i])));
                        between(bones, finger_[side][i], now1, normal(sub(now1, mul(over, 0.85 * fist * dot(now1, over)))));
                    }
                }
                for (int i = 0; i < 2; ++i) {
                    const V3 now1 = normal(sub(at(thumb_[side][i + 1]), at(thumb_[side][i])));
                    between(bones, thumb_[side][i], now1, normal(mix(now1, lies[i], fist)));
                }
            }
        }
        static_cast<void>(hand);
    }
}

void Rig::stands(std::vector<Frame>& bones, int side, const V3& foot, const Frame& sole, const V3& ahead) const {
    const auto at = [&bones](int bone) -> V3 { return bones[static_cast<size_t>(bone)].at; };
    const V3 hip = at(thigh_[side]), knee = at(calf_[side]), was = at(foot_[side]);
    const double a = length(sub(knee, hip)), b = length(sub(was, knee));
    V3 pole = sub(knee, mul(add(hip, was), 0.5));
    pole = add(normal(pole), mul(ahead, 0.35));
    const arm::ArmSolve solved = arm::solveArm(hip, a, b, foot, pole, arm::Limits{160.0, 70.0, 28.0, 85.0, 0.9995});
    between(bones, thigh_[side], sub(knee, hip), sub(solved.elbow, hip));
    between(bones, calf_[side], sub(at(foot_[side]), at(calf_[side])), sub(solved.wrist, at(calf_[side])));
    // The sole as it was, toes and all.
    const Frame now = bones[static_cast<size_t>(foot_[side])];
    for (const int i : below_[static_cast<size_t>(foot_[side])]) {
        Frame& f = bones[static_cast<size_t>(i)];
        const Frame own{inside(now, sub(f.at, now.at)), inside(now, f.x), inside(now, f.y), inside(now, f.z)};
        f = Frame{add(now.at, turned(sole, own.at)), turned(sole, own.x), turned(sole, own.y), turned(sole, own.z)};
    }
}

void Rig::kick(int side, double high, double share, const V3& ahead, const V3& right, const V3& up, std::vector<Frame>& bones) const {
    if (!ready_ || share <= 0.001 || bones.size() != parent_.size()) {
        return;
    }
    const auto at = [&bones](int bone) -> V3 { return bones[static_cast<size_t>(bone)].at; };
    const int other = 1 - side;
    const V3 stood = at(foot_[other]);
    const Frame sole = bones[static_cast<size_t>(foot_[other])];
    V3 out = sub(at(foot_[side]), at(thigh_[side]));
    const double has = dot(at(foot_[side]), up);
    const double goal = has + (high - has) * std::min(1.0, share);
    V3 flat = sub(out, mul(up, dot(out, up)));
    flat = length(flat) > 1.0e-6 ? normal(flat) : normal(ahead);
    const V3 lifts = normal(cross(flat, up));  // turning about it takes the leg up
    const auto wants = [&]() {
        const V3 leg = sub(at(foot_[side]), at(thigh_[side]));
        const double tall = std::max(1.0e-6, length(leg));
        const double now = std::asin(std::clamp(dot(leg, up) / tall, -1.0, 1.0));
        const double then = std::asin(std::clamp((goal - dot(at(thigh_[side]), up)) / tall, -0.98, 0.98));
        return std::clamp((then - now) * kDegrees, -55.0, 32.0);
    };
    // The hips go with it, and the back lies down away from a leg that goes higher.
    const double first = wants();
    turn(bones, pelvis_, lifts, 0.30 * first);
    for (const int bone : spine_) {
        turn(bones, bone, lifts, -0.12 * first / static_cast<double>(spine_.size()));
    }
    look(bones, 0.0, 0.0, 0.5 * std::min(1.0, std::abs(first) / 20.0), ahead, right, up);
    // The standing leg may ask the hips down a little: it is no longer than it is.
    const double most = 0.995 * (length(sub(at(calf_[other]), at(thigh_[other]))) + length(sub(at(foot_[other]), at(calf_[other]))));
    const V3 off = sub(stood, at(thigh_[other]));
    if (length(off) > most) {
        move(bones, pelvis_, mul(off, (length(off) - most) / length(off)));
    }
    turn(bones, thigh_[side], lifts, wants());
    stands(bones, other, stood, sole, ahead);
}

void Rig::apply(const Pose& pose, const V3& ahead, const V3& right, const V3& up, std::vector<Frame>& bones) const {
    if (!ready_ || !pose.any() || bones.size() != parent_.size()) {
        return;
    }
    if (pose.air + pose.rise > 0.0005f) {
        // Off the ground: the legs hang, one a little behind the other, the toes point down. What follows then has the feet where they hang.
        const double leg0 = length(sub(bones[static_cast<size_t>(calf_[0])].at, bones[static_cast<size_t>(thigh_[0])].at)) + length(sub(bones[static_cast<size_t>(foot_[0])].at, bones[static_cast<size_t>(calf_[0])].at));
        move(bones, pelvis_, mul(up, pose.rise * leg0));
        FloatPose hung;
        hung.weight = pose.air;
        hung.hip[0] = 7.0f;
        hung.hip[1] = -4.0f;
        hung.out[0] = hung.out[1] = 5.0f;
        hung.knee[0] = 17.0f;
        hung.knee[1] = 30.0f;
        hung.toe[0] = 30.0f * pose.air;  // last of all, clear of the ground
        hung.toe[1] = 36.0f * pose.air;
        hang(hung, ahead, right, up, bones);
    }
    const auto at = [&bones](int bone) -> V3 { return bones[static_cast<size_t>(bone)].at; };
    // Turning about these takes the top forward, the chest to its right, the top to its right.
    const V3 forward = normal(cross(up, ahead));
    const V3 round = normal(cross(ahead, right));
    const V3 aside = normal(cross(up, right));
    V3 foot[2] = {at(foot_[0]), at(foot_[1])};
    Frame sole[2] = {bones[static_cast<size_t>(foot_[0])], bones[static_cast<size_t>(foot_[1])]};
    const V3 stood[2] = {sub(foot[0], at(thigh_[0])), sub(foot[1], at(thigh_[1]))};
    double leg = 0.0;
    for (int side = 0; side < 2; ++side) {
        leg += 0.5 * (length(sub(at(calf_[side]), at(thigh_[side]))) + length(sub(foot[side], at(calf_[side]))));
    }
    foot[0] = add(foot[0], add(mul(ahead, pose.step * leg), mul(up, pose.lift * leg)));
    foot[1] = add(foot[1], add(mul(ahead, pose.stepRight * leg), mul(up, pose.liftRight * leg)));
    if (pose.liftRight > 0.01f) {  // a foot drawn up hangs from its ankle
        const double hangs = 55.0 * std::min(1.0, static_cast<double>(pose.liftRight) / kStampHigh);
        sole[1].x = arm::rotate(sole[1].x, forward, hangs);
        sole[1].y = arm::rotate(sole[1].y, forward, hangs);
        sole[1].z = arm::rotate(sole[1].z, forward, hangs);
    }
    // The right heel comes up over its toes, which stay down.
    const bool heeled = pose.heel > 0.01f && ball_[1] >= 0;
    const std::vector<int>& toes = below_[static_cast<size_t>(heeled ? ball_[1] : foot_[1])];
    std::vector<Frame> down;
    if (heeled) {
        for (const int i : toes) {
            down.push_back(bones[static_cast<size_t>(i)]);
        }
        const V3 ball = at(ball_[1]);
        foot[1] = add(ball, arm::rotate(sub(foot[1], ball), forward, pose.heel));
        sole[1].x = arm::rotate(sole[1].x, forward, pose.heel);
        sole[1].y = arm::rotate(sole[1].y, forward, pose.heel);
        sole[1].z = arm::rotate(sole[1].z, forward, pose.heel);
    }
    // The hips give, and go back as the chest goes forward, so that the weight stays over the feet.
    move(bones, pelvis_, add(mul(up, -pose.sink * leg), add(mul(ahead, (pose.push - 0.0032 * pose.bend) * leg), mul(right, -0.0026 * pose.lean * leg))));
    const auto trunk = [&](int bone, double share, double turns) {
        turn(bones, bone, round, turns * pose.twist);
        turn(bones, bone, forward, share * pose.bend);
        turn(bones, bone, aside, share * pose.lean);
    };
    trunk(pelvis_, 0.22, 0.18);
    const double each = 1.0 / static_cast<double>(spine_.size());
    for (size_t i = 0; i < spine_.size(); ++i) {
        // The low back bends most, the chest turns most.
        const double high = spine_.size() > 1 ? static_cast<double>(i) / static_cast<double>(spine_.size() - 1) - 0.5 : 0.0;
        trunk(spine_[i], 0.78 * each * (1.0 - 0.5 * high), 0.82 * each * (1.0 + 0.6 * high));
    }
    for (int side = 0; side < 2; ++side) {
        if (clavicle_[side] >= 0) {
            turn(bones, clavicle_[side], aside, side == 0 ? pose.raise[side] : -pose.raise[side]);
            turn(bones, clavicle_[side], round, side == 0 ? pose.reach : -pose.reach);
        }
    }
    // The face stays on what matters: the neck and head take most of the trunk's lean back, and look where they are told.
    look(bones, pose.look, pose.nod, pose.heed, ahead, right, up);
    // No leg is longer than it is: the hips come down as far as the wider stance asks, never lower for a leg that was stretched anyway.
    if (std::abs(pose.push) + std::abs(pose.step) + std::abs(pose.stepRight) + pose.lift + pose.liftRight > 0.0004f) {
        double drop = 0.0;
        for (int side = 0; side < 2; ++side) {
            const double most = std::max(length(stood[side]), 0.985 * (length(sub(at(calf_[side]), at(thigh_[side]))) + length(sub(at(foot_[side]), at(calf_[side])))));
            const V3 off = sub(foot[side], at(thigh_[side]));
            const double tall = -dot(off, up), flat = std::sqrt(std::max(0.0, dot(off, off) - tall * tall));
            drop = std::max(drop, tall - std::sqrt(std::max(0.0, most * most - flat * flat)));
        }
        move(bones, pelvis_, mul(up, -std::min(drop, 0.25 * leg)));
    }
    // The feet stay where the animation has them (or step); the knees make up for it, on the side they were.
    for (int side = 0; side < 2; ++side) {
        stands(bones, side, foot[side], sole[side], ahead);
        for (size_t i = 0; side == 1 && i < down.size(); ++i) {
            bones[static_cast<size_t>(toes[i])] = down[i];
        }
    }
    arms(bones, pose.arm, ahead, right, up);
}

// The whole body tips about its hips, the legs hang from it as the pose has them, the back and head make up for it.
void Rig::hang(const FloatPose& pose, const V3& ahead0, const V3& right0, const V3& up0, std::vector<Frame>& bones) const {
    const double w = pose.weight;
    if (!ready_ || w <= 0.0005 || bones.size() != parent_.size()) {
        return;
    }
    const auto at = [&bones](int bone) -> V3 { return bones[static_cast<size_t>(bone)].at; };
    const V3 forward0 = normal(cross(up0, ahead0));
    double leg = 0.0;
    for (int side = 0; side < 2; ++side) {
        leg += 0.5 * (length(sub(at(calf_[side]), at(thigh_[side]))) + length(sub(at(foot_[side]), at(calf_[side]))));
    }
    move(bones, pelvis_, mul(up0, pose.bob * leg * w));
    turn(bones, pelvis_, forward0, pose.tilt * w);
    const auto tipped = [&](const V3& v) { return arm::rotate(v, forward0, pose.tilt * w); };
    V3 ahead = tipped(ahead0), up = tipped(up0);
    const V3 aside = normal(cross(up, right0));
    turn(bones, pelvis_, aside, pose.roll * w);
    const auto rolled = [&](const V3& v) { return arm::rotate(v, aside, pose.roll * w); };
    up = rolled(up);
    const V3 right = rolled(right0);
    const V3 forward = normal(cross(up, ahead));
    for (const int bone : spine_) {
        turn(bones, bone, forward, pose.bend * w / static_cast<double>(spine_.size()));
    }
    for (int side = 0; side < 2; ++side) {
        const double own = side == 0 ? -1.0 : 1.0;
        // Legs: each bone's own way, between the animation's and the pose's. A knee only bends back.
        const V3 out = normal(add(mul(up, -1.0), mul(right, own * std::tan(pose.out[side] / kDegrees))));
        const V3 thigh = arm::rotate(out, forward, -pose.hip[side]);
        const V3 calf = arm::rotate(thigh, forward, pose.knee[side]);
        between(bones, thigh_[side], sub(at(calf_[side]), at(thigh_[side])), mix(normal(sub(at(calf_[side]), at(thigh_[side]))), thigh, w));
        between(bones, calf_[side], sub(at(foot_[side]), at(calf_[side])), mix(normal(sub(at(foot_[side]), at(calf_[side]))), calf, w));
        turn(bones, foot_[side], forward, pose.toe[side] * w);
    }
    const V3 low = arm::rotate(up, forward, pose.bend * w);
    arms(bones, pose.arm, arm::rotate(ahead, forward, pose.bend * w), right, low);
    look(bones, 0.0, pose.nod, pose.heed * w, ahead0, right0, up0);
}

}  // namespace colony::cast
