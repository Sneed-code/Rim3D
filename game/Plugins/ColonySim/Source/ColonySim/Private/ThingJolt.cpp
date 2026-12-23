#include "ColonySim/ThingJolt.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kJoltG = 9.81f;
constexpr float kJoltPi = 3.14159265f;
constexpr float kJoltStandMost = 0.10f;    // radians: about 6 degrees, short of what would tip anything
constexpr float kJoltHangMost = 0.75f;
constexpr float kJoltBounce = 0.32f;       // speed kept at each bounce
constexpr float kJoltSmall = 0.0008f;      // radians: under this it is still

float joltEaseOut(float t) { return 1.0f - (1.0f - t) * (1.0f - t); }

}  // namespace

void ThingJolt::push(const JoltThing& thing, float dx, float dy, float impulse, uint32_t seed) {
    const float length = std::hypot(dx, dy);
    if (length < 1e-4f || impulse <= 0.0f) return;
    dx /= length;
    dy /= length;
    const float speed = impulse / std::max(thing.massKg, 0.5f);  // m/s
    if (thing.kind == JoltKind::Loose) {
        // A hop: up by what the push gives it, over and down again.
        const float peak = std::min(0.9f, speed * speed * 0.5f / (2.0f * kJoltG));
        if (peak < 0.015f || (!still_ && flight_ > 0.0f && clock_ < flight_ * 0.7f)) return;
        *this = ThingJolt{};
        thing_ = thing;
        rise_ = peak;
        flight_ = 2.0f * std::sqrt(2.0f * peak / kJoltG);
        tumble_ = peak > 0.25f ? 1.0f + static_cast<float>(seed % 2u) : 0.0f;
        spin_ = (static_cast<float>(seed % 97u) / 96.0f - 0.5f) * std::min(3.0f, peak * 8.0f);
        ax_ = dx;
        ay_ = dy;
        still_ = false;
        return;
    }
    const bool was = still_;
    thing_ = thing;
    // What a push gives a pole its length turning about its end.
    const float reach = std::max(0.25f, thing.height);
    const float rate = 1.5f * speed / reach;
    if (rate < 0.02f && was) return;
    vx_ += dx * rate;
    vy_ += dy * rate;
    still_ = false;
}

void ThingJolt::drop(const JoltThing& thing, float height, float dx, float dy, uint32_t seed) {
    *this = ThingJolt{};
    if (height < 0.02f) return;
    thing_ = thing;
    dropped_ = true;
    rise_ = height;
    flight_ = std::sqrt(2.0f * height / kJoltG);
    fromX_ = dx;
    fromY_ = dy;
    tumble_ = height > 0.6f && thing.massKg < 40.0f ? 1.0f : 0.0f;
    spin_ = (static_cast<float>(seed % 97u) / 96.0f - 0.5f) * 2.4f;
    const float length = std::hypot(dx, dy);
    ax_ = length > 1e-3f ? -dx / length : 1.0f;
    ay_ = length > 1e-3f ? -dy / length : 0.0f;
    still_ = false;
}

void ThingJolt::wind(float dx, float dy, float mps) {
    const float length = std::max(1e-4f, std::hypot(dx, dy));
    // The lean where the wind's push on it and its weight balance: a lamp of a few kilos.
    const float lean = std::min(0.35f, mps * mps * 0.0011f * std::min(3.0f, 6.0f / std::max(1.0f, thing_.massKg)));
    windX_ = dx / length * lean;
    windY_ = dy / length * lean;
    if (lean > 0.004f) still_ = false;
}

void ThingJolt::step(float seconds) {
    if (still_ || !(seconds > 0.0f)) return;
    if (thing_.kind == JoltKind::Loose) {
        clock_ += seconds;
        // The first arc and two bounces, each `kJoltBounce` of the time of a full arc from the landing speed.
        const float full = dropped_ ? 2.0f * flight_ : flight_;
        if (clock_ >= flight_ + full * (kJoltBounce + kJoltBounce * kJoltBounce)) still_ = true;
        return;
    }
    const bool hangs = thing_.kind == JoltKind::Hangs;
    // A pendulum its own length; what stands rattles far quicker, slower the taller it is.
    const float omega = hangs ? std::sqrt(kJoltG * 1.5f / std::max(0.25f, thing_.height)) : std::clamp(46.0f / std::sqrt(std::max(0.3f, thing_.height)), 22.0f, 70.0f);
    const float damp = hangs ? 0.055f : 0.16f;
    const float most = hangs ? kJoltHangMost : kJoltStandMost;
    float left = std::min(seconds, 0.25f);
    while (left > 1e-6f) {
        // Small steps: the same swing at 10 and at 200 frames a second.
        const float dt = std::min(left, 0.25f / omega);
        left -= dt;
        clock_ += dt;
        const float gust = hangs ? 0.72f + 0.28f * std::sin(clock_ * 0.9f) + 0.22f * std::sin(clock_ * 2.3f + 1.0f) : 0.0f;
        const auto swing = [&](float& at, float& rate, float rest) {
            rate += (-(at - rest) * omega * omega - 2.0f * damp * omega * rate) * dt;
            at += rate * dt;
        };
        swing(ax_, vx_, windX_ * gust);
        swing(ay_, vy_, windY_ * gust);
        // As far as it goes, whichever way: it knocks back off that.
        const float angle = std::hypot(ax_, ay_);
        if (angle > most) {
            const float nx = ax_ / angle;
            const float ny = ay_ / angle;
            ax_ = nx * most;
            ay_ = ny * most;
            const float out = vx_ * nx + vy_ * ny;
            if (out > 0.0f) {
                vx_ -= 1.3f * out * nx;
                vy_ -= 1.3f * out * ny;
            }
        }
    }
    if (std::hypot(windX_, windY_) < 0.004f && std::hypot(ax_, ay_) < kJoltSmall && std::hypot(vx_, vy_) < kJoltSmall * omega) {
        ax_ = ay_ = vx_ = vy_ = 0.0f;
        still_ = true;
    }
}

JoltPose ThingJolt::pose() const {
    JoltPose p;
    if (still_) return p;
    if (thing_.kind != JoltKind::Loose) {
        const float angle = std::hypot(ax_, ay_);
        if (angle > 1e-6f) {
            p.axisX = ax_ / angle;
            p.axisY = ay_ / angle;
            p.angle = angle;
        }
        return p;
    }
    const float full = dropped_ ? 2.0f * flight_ : flight_;
    const float peak = rise_;
    const float t = std::max(0.0f, clock_);
    if (t < flight_) {
        const float s = t / flight_;
        p.up = dropped_ ? peak * (1.0f - s * s) : peak * 4.0f * s * (1.0f - s);
        p.angle = tumble_ * 2.0f * kJoltPi * (1.0f - s);
    } else {
        float into = t - flight_;
        float share = kJoltBounce;
        if (into > full * share) {
            into -= full * share;
            share *= kJoltBounce;
        }
        const float s = std::min(1.0f, into / (full * share));
        p.up = peak * share * share * 4.0f * s * (1.0f - s);
    }
    p.axisX = ax_;
    p.axisY = ay_;
    const float total = flight_ + full * (kJoltBounce + kJoltBounce * kJoltBounce);
    const float gone = joltEaseOut(std::min(1.0f, t / total));
    p.alongX = fromX_ * (1.0f - gone);
    p.alongY = fromY_ * (1.0f - gone);
    p.turn = spin_ * (1.0f - gone);
    return p;
}

}  // namespace colony
