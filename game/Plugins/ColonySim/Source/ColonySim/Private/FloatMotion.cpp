#include "ColonySim/FloatMotion.h"

#include <algorithm>
#include <cmath>

namespace colony::cast {

namespace {

double floatPart(double u, double from, double to) {
    u = std::clamp((u - from) / (to - from), 0.0, 1.0);
    return u * u * (3.0 - 2.0 * u);
}
double floatMix(double a, double b, double u) { return a + (b - a) * u; }

// Slow and never the same twice, -1 to 1.
double floatSway(double t, int which) {
    const double k = which * 2.399;
    return 0.55 * std::sin(t + k) + 0.30 * std::sin(t * 1.83 + 1.7 * k) + 0.15 * std::sin(t * 3.11 + 0.6 * k);
}

}  // namespace

void FloatMotion::Spring::toward(double to, double rate, double dt) {
    // Without overshoot, and exact for any step.
    const double x = at - to;
    const double e = std::exp(-rate * dt);
    const double k = (speed + rate * x) * dt;
    at = to + (x + k) * e;
    speed = (speed - rate * k) * e;
}

const FloatPose& FloatMotion::step(const FloatInput& in, float seconds) {
    const double all = std::clamp(static_cast<double>(seconds), 0.0, 0.25);
    if (all <= 0.0 || (!in.on && over())) {
        if (all > 0.0) {
            *this = FloatMotion{};
        }
        return pose_;
    }
    const int bits = std::max(1, static_cast<int>(std::ceil(all * 120.0)));
    const double dt = all / bits;
    for (int b = 0; b < bits; ++b) {
        clock_ += dt;
        // How it goes, and how hard it speeds up or stops: a body weighs nothing here, but it still lags behind itself.
        s_[SpeedX].toward(in.ahead, 9.0, dt);
        s_[SpeedY].toward(in.right, 9.0, dt);
        s_[SpeedZ].toward(in.up, 9.0, dt);
        const double vx = s_[SpeedX].at, vy = s_[SpeedY].at, vz = s_[SpeedZ].at;
        const double ax = std::clamp(s_[SpeedX].speed, -22.0, 22.0), ay = std::clamp(s_[SpeedY].speed, -22.0, 22.0);
        const double go = floatPart(vx, 0.5, 8.0), race = floatPart(vx, 8.0, 14.0), back = floatPart(-vx, 0.5, 8.0);
        const double fall = floatPart(-vz, 0.4, 4.0), climb = floatPart(vz, 0.4, 4.0);
        // Close over the ground and coming down: upright, the legs under it. Going on over it, it stays as it flies.
        const double ground = (1.0 - floatPart(in.room, 0.15, 1.1)) * (in.sinking ? 1.0 : 0.35) * (1.0 - go);
        const double loose = 1.0 - ground;
        const double falter = in.on && !in.sinking && in.left < in.warn ? 1.0 - in.left / std::max(0.1f, in.warn) : 0.0;
        const double hover = 1.0 - std::max(go, back);
        s_[Weight].toward(in.on ? 1.0 : 0.0, in.on ? 7.0 : 10.0, dt);
        const double tilt = (-4.0 * hover + 21.0 * go + 27.0 * race - 13.0 * back + 0.75 * ax) * loose + 5.0 * climb * go - 3.0 * fall;
        s_[Tilt].toward(tilt + 3.4 * floatSway(clock_ * 0.9, 1) * loose, 5.5, dt);
        s_[Roll].toward((14.0 * std::clamp(vy / 8.0, -1.0, 1.0) + 0.55 * ay) * loose + 3.0 * floatSway(clock_ * 0.7, 4) * loose, 5.5, dt);
        s_[Bend].toward((4.0 * hover - 9.0 * go - 11.0 * race + 6.0 * back + 5.0 * fall + 2.6 * hover * floatSway(clock_ * 0.75, 11)) * loose, 5.0, dt);
        for (int side = 0; side < 2; ++side) {
            // The right knee hangs a little higher; both trail when it goes, and swing after it.
            const bool right = side == 1;
            const double drift = floatSway(clock_ * 1.05, 7 + 5 * side);
            const double hip = floatMix(floatMix(right ? 17.0 : 3.0, right ? 4.0 : -8.0, go), right ? -2.0 : -6.0, race) + (right ? 10.0 : 7.0) * back + 9.0 * fall - 6.0 * climb - 0.95 * ax + 4.6 * drift;
            const double knee = floatMix(floatMix(right ? 38.0 : 21.0, right ? 34.0 : 17.0, go), right ? 20.0 : 9.0, race) + 9.0 * fall - (right ? 16.0 : 9.0) * climb + 0.50 * ax + 6.5 * floatSway(clock_ * 0.95, 21 + 5 * side);
            s_[HipL + side].toward(floatMix(right ? 9.0 : 5.0, hip, loose), 5.0, dt);
            s_[KneeL + side].toward(std::clamp(floatMix(right ? 15.0 : 11.0, knee, loose), 2.0, 80.0), 4.6, dt);
            s_[OutL + side].toward((3.5 + 1.6 * floatSway(clock_ * 0.8, 31 + side) + 2.0 * fall) + 0.45 * (right ? -ay : ay) * loose, 5.0, dt);
            s_[ToeL + side].toward(floatMix(6.0, (right ? 34.0 : 27.0) + 12.0 * go + 6.0 * climb, loose), 6.0, dt);
        }
        s_[Nod].toward(7.0 * hover * loose + 3.0 * hover * floatSway(clock_ * 0.6, 17) + 16.0 * fall - 14.0 * climb, 5.0, dt);
        // The arms hang off the shoulders, open, the palms to the ground; they trail as it goes and spread as it comes down.
        const double spread = std::max(fall, 0.85 * ground);
        s_[Arms].toward(in.on && !in.armed ? 0.92 : 0.0, 7.0, dt);
        const double handX = floatMix(floatMix(0.13, -0.20, go), -0.36, race) + 0.16 * back + 0.05 * spread - 0.010 * ax;
        const double handY = floatMix(floatMix(0.31, 0.27, go), 0.17, race) + 0.24 * spread + 0.10 * falter;
        s_[HandX].toward(handX, 5.0, dt);
        s_[HandY].toward(handY, 4.6, dt);
        s_[HandZ].toward(-std::sqrt(std::max(0.2, 0.86 - handX * handX - handY * handY)), 5.0, dt);
        s_[PalmX].toward(floatMix(0.15, -0.35, go), 5.0, dt);
        s_[PalmY].toward(floatMix(-0.45, -0.75, go) + 0.35 * spread, 5.0, dt);
        s_[PalmZ].toward(floatMix(-0.75, -0.35, go) - 0.3 * spread, 5.0, dt);
        s_[Curl].toward(17.0 - 9.0 * spread + 5.0 * race, 5.0, dt);
        // As it goes, the hold slips and catches again.
        const double slip = falter * std::max(0.0, std::sin(clock_ * (5.0 + 5.0 * falter)));
        s_[Dip].toward(-0.075 * slip, 13.0, dt);
    }
    const auto f = [this](int i) { return static_cast<float>(s_[i].at); };
    pose_.weight = std::clamp(f(Weight), 0.0f, 1.0f);
    pose_.tilt = f(Tilt);
    pose_.roll = f(Roll);
    pose_.bend = f(Bend);
    const double still = 1.0 - 0.7 * floatPart(std::abs(s_[SpeedX].at) + std::abs(s_[SpeedY].at), 0.5, 7.0);
    pose_.bob = static_cast<float>((0.050 * std::sin(clock_ * 1.75) + 0.024 * floatSway(clock_ * 1.2, 3)) * still * floatPart(in.room, 0.1, 0.6)) + f(Dip);
    pose_.nod = f(Nod);
    pose_.heed = 0.8f;
    for (int side = 0; side < 2; ++side) {
        const double own = side == 1 ? 1.0 : -1.0;
        pose_.hip[side] = f(HipL + side);
        pose_.out[side] = f(OutL + side);
        pose_.knee[side] = f(KneeL + side);
        pose_.toe[side] = f(ToeL + side);
        const double x = 0.055 * floatSway(clock_ * 1.0, 41 + side), z = 0.050 * floatSway(clock_ * 0.9, 47 + side);
        ArmPose& a = pose_.arm[side];
        a.weight = std::clamp(f(Arms) * pose_.weight, 0.0f, 1.0f);
        a.hand = {s_[HandX].at + x + 0.02 * own, own * (s_[HandY].at + 0.6 * z), s_[HandZ].at + 0.5 * z};
        a.palm = {s_[PalmX].at, own * s_[PalmY].at, s_[PalmZ].at};
        a.fingers = arm::normal({a.hand.x + 0.30, own * (std::abs(a.hand.y) * 0.9 + 0.05), a.hand.z});
        a.pole = {-0.75, own * 0.60, 0.05};
        a.curl = f(Curl) + static_cast<float>(3.0 * floatSway(clock_ * 1.3, 53 + side));
    }
    return pose_;
}

float LiftedGrit::next(float low, float high) {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return low + (high - low) * static_cast<float>(seed_ % 65536u) / 65535.0f;
}

void LiftedGrit::gust(float x, float y, float floor, float strong) {
    // What already hangs there is swept outward, and more is pushed off the ground all round, low and fast.
    const float full = std::clamp(strong, 0.0f, 1.0f);
    for (LiftedBit& b : bits_) {
        const float dx = b.x - x, dy = b.y - y, far = std::max(0.2f, std::sqrt(dx * dx + dy * dy));
        const float push = 2.6f * full / (0.5f + far);
        b.vx += dx / far * push;
        b.vy += dy / far * push;
        b.held = false;
    }
    const int more = std::min(static_cast<int>(18.0f * full), kMost + kGust - static_cast<int>(bits_.size()));
    for (int i = 0; i < more; ++i) {
        LiftedBit b;
        const float turn = next(0.0f, 6.2831853f), out = next(0.15f, 0.60f), pace = next(1.1f, 3.6f) * full;
        b.x = x + std::cos(turn) * out;
        b.y = y + std::sin(turn) * out;
        b.floor = floor;
        b.z = floor + 0.02f;
        b.vx = std::cos(turn) * pace;
        b.vy = std::sin(turn) * pace;
        b.vz = next(0.5f, 2.1f) * full;
        b.kind = static_cast<uint32_t>(next(0.0f, 9.99f));
        const float small = next(0.0f, 1.0f);
        b.size = b.kind % 3u == 0u ? next(0.040f, 0.085f) : 0.010f + 0.030f * small * small;
        b.ax = next(-1.0f, 1.0f);
        b.ay = next(-1.0f, 1.0f);
        b.az = 0.3f;
        const float l = std::sqrt(b.ax * b.ax + b.ay * b.ay + b.az * b.az);
        b.ax /= l;
        b.ay /= l;
        b.az /= l;
        b.spin = next(4.0f, 13.0f);
        b.held = false;
        bits_.push_back(b);
    }
}

void LiftedGrit::step(bool on, float x, float y, float floor, float room, float vx, float vy, float seconds) {
    const float dt = std::clamp(seconds, 0.0f, 0.1f);
    if (dt <= 0.0f) {
        return;
    }
    // Strongest close over the ground; five metres up it lifts nothing any more. Racing along it picks up less.
    const float pull = on ? std::clamp(1.0f - room / 5.0f, 0.0f, 1.0f) : 0.0f;
    const float pace = std::sqrt(vx * vx + vy * vy);
    due_ += dt * 24.0f * pull;
    while (due_ >= 1.0f) {
        due_ -= 1.0f;
        if (static_cast<int>(bits_.size()) >= kMost) {
            continue;
        }
        LiftedBit b;
        const float turn = next(0.0f, 6.2831853f), out = 0.18f + 1.05f * std::sqrt(next(0.0f, 1.0f));
        const float ahead = std::min(0.5f, 0.10f * pace);
        b.x = x + std::cos(turn) * out + vx * ahead / std::max(1.0f, pace);
        b.y = y + std::sin(turn) * out + vy * ahead / std::max(1.0f, pace);
        b.floor = floor;
        b.z = floor + 0.01f;
        b.kind = static_cast<uint32_t>(next(0.0f, 9.99f));
        const float small = next(0.0f, 1.0f);
        b.size = b.kind % 3u == 0u ? next(0.040f, 0.085f) : 0.011f + 0.040f * small * small * small;
        b.high = std::min(next(0.12f, 1.0f) * (0.55f + 0.5f * room), 2.2f);
        b.ax = next(-1.0f, 1.0f);
        b.ay = next(-1.0f, 1.0f);
        b.az = next(-1.0f, 1.0f);
        const float l = std::max(0.05f, std::sqrt(b.ax * b.ax + b.ay * b.ay + b.az * b.az));
        b.ax /= l;
        b.ay /= l;
        b.az /= l;
        b.spin = next(0.5f, 2.6f);
        bits_.push_back(b);
    }
    for (size_t i = 0; i < bits_.size();) {
        LiftedBit& b = bits_[i];
        b.age += dt;
        const float dx = x - b.x, dy = y - b.y;
        const float far = std::sqrt(dx * dx + dy * dy);
        b.held = b.held && pull > 0.02f && far < 1.9f && b.age < 7.0f;
        if (b.held) {
            // Drawn up to its place, slowly round them, and a little along with them.
            const float ease = std::min(1.0f, b.age / 0.9f);
            const float wantZ = std::clamp((b.floor + b.high - b.z) * 1.3f, -0.4f, 0.75f) * ease + 0.05f * std::sin(b.age * 2.1f + b.high * 9.0f);
            const float round = 0.22f * ease / std::max(0.35f, far);
            const float wantX = -dy * round + vx * 0.45f * ease;
            const float wantY = dx * round + vy * 0.45f * ease;
            const float k = 1.0f - std::exp(-3.2f * dt);
            b.vx += (wantX - b.vx) * k;
            b.vy += (wantY - b.vy) * k;
            b.vz += (wantZ - b.vz) * k;
        } else {
            const bool leaf = b.kind % 3u == 0u;
            b.vz = std::max(b.vz - 9.81f * dt, leaf ? -1.1f : -9.0f);
            const float drag = std::exp(-(leaf ? 2.5f : 0.4f) * dt);
            b.vx *= drag;
            b.vy *= drag;
        }
        b.x += b.vx * dt;
        b.y += b.vy * dt;
        b.z += b.vz * dt;
        if (!b.held && b.z <= b.floor + 0.006f) {
            b.z = b.floor + 0.006f;
            const bool hops = b.vz < -1.4f;
            b.vz = hops ? -0.28f * b.vz : 0.0f;
            const float drag = std::exp(-14.0f * dt);
            b.vx *= drag;
            b.vy *= drag;
            b.spin *= std::exp(-16.0f * dt);
            b.shown -= hops ? 0.0f : dt * 1.4f;
        }
        b.turn += b.spin * dt;
        if (b.shown <= 0.0f) {
            bits_[i] = bits_.back();
            bits_.pop_back();
            continue;
        }
        ++i;
    }
}

}  // namespace colony::cast
