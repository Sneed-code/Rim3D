#include "doctest.h"

#include "ColonySim/GunRecoil.h"

#include <algorithm>
#include <cmath>

using colony::GunRecoilPose;
using colony::GunRecoilState;
using colony::gunRecoilPose;
using colony::stepGunRecoil;

namespace {

constexpr float kRecoilFrame = 1.0f / 60.0f;

// Fires every `interval` seconds for `fireSeconds`, then waits `waitSeconds`, at 60 frames a second; calls `look` each
// frame with the time and the state.
template <typename Look>
void gunRecoilRun(GunRecoilState& s, float interval, float fireSeconds, float waitSeconds, Look look) {
    float nextShot = 0.0f;
    for (float t = 0.0f; t < fireSeconds + waitSeconds; t += kRecoilFrame) {
        int shots = 0;
        while (t < fireSeconds && nextShot <= t) {
            ++shots;
            nextShot += interval;
        }
        stepGunRecoil(s, kRecoilFrame, shots, 77u);
        look(t, s);
    }
}

}  // namespace

TEST_CASE("one shot kicks the gun up about one kick and it settles back smoothly") {
    GunRecoilState s;
    float most = 0.0f;
    float least = 0.0f;
    float mostAt = 0.0f;
    gunRecoilRun(s, 10.0f, 0.01f, 1.0f, [&](float t, const GunRecoilState& now) {
        if (now.rise > most) {
            most = now.rise;
            mostAt = t;
        }
        least = std::min(least, now.rise);
    });
    CHECK(most > 0.85f);
    CHECK(most < 1.3f);
    CHECK(mostAt < 0.12f);
    CHECK(least > -0.1f);  // no swing down past the aim
    CHECK(std::fabs(s.rise) < 0.02f);
    CHECK(s.brace == doctest::Approx(0.0f));
}

TEST_CASE("sustained fire climbs and is held with a small shudder, not a flick up and down each shot") {
    GunRecoilState s;
    float lowLate = 99.0f;
    float highLate = -99.0f;
    float braceLate = 0.0f;
    // A minigun: a shot every 0.05 s for 3 s, then let go.
    gunRecoilRun(s, 0.05f, 3.0f, 2.0f, [&](float t, const GunRecoilState& now) {
        if (t > 2.4f && t < 3.0f) {
            lowLate = std::min(lowLate, now.rise);
            highLate = std::max(highLate, now.rise);
            braceLate = now.brace;
        }
    });
    CHECK(braceLate > 0.95f);
    CHECK(lowLate > 0.0f);                // held up, never back down to the aim between shots
    CHECK(highLate - lowLate < 0.25f);    // the old drawing went the whole kick up and down every shot
    // Let go: back to the aim, the brace and the wander gone.
    const GunRecoilPose pose = gunRecoilPose(s, 3.0f, 1.3f, 0.4f, 77u);
    CHECK(s.brace == doctest::Approx(0.0f));
    CHECK(std::fabs(pose.riseDeg) < 0.05f);
    CHECK(std::fabs(pose.yawDeg) < 0.05f);
    CHECK(pose.backCm < 0.05f);
}

TEST_CASE("braced fire wanders slowly and smoothly, and the return is smooth") {
    GunRecoilState s;
    float mostStep = 0.0f;
    float mostYaw = 0.0f;
    float last = 0.0f;
    bool first = true;
    gunRecoilRun(s, 0.05f, 4.0f, 1.5f, [&](float, const GunRecoilState& now) {
        const GunRecoilPose pose = gunRecoilPose(now, 2.9f, 1.3f, 0.36f, 77u);
        if (!first) {
            mostStep = std::max(mostStep, std::fabs(pose.yawDeg - last));
        }
        first = false;
        last = pose.yawDeg;
        mostYaw = std::max(mostYaw, std::fabs(pose.yawDeg));
    });
    CHECK(mostYaw > 0.8f);    // it does wander
    CHECK(mostYaw < 3.5f);
    CHECK(mostStep < 0.35f);  // degrees a frame at 60 frames a second: no jumps
}

TEST_CASE("zero lift stays level even at full brace, with visible movement back") {
    GunRecoilState s;
    for (int frame = 0; frame < 120; ++frame) {
        stepGunRecoil(s, kRecoilFrame, frame % 4 == 0 ? 1 : 0, 19);
        const auto pose = gunRecoilPose(s, 0.0f, 1.5f, 0.4f, 19);
        CHECK(pose.riseDeg == 0.0f);
    }
    CHECK(s.brace > 0.95f);
    CHECK(gunRecoilPose(s, 0.0f, 1.5f, 0.4f, 19).backCm > 0.5f);
}

TEST_CASE("gun recoil is the same for the same shots and steady at any frame rate") {
    GunRecoilState a;
    GunRecoilState b;
    for (int i = 0; i < 200; ++i) {
        stepGunRecoil(a, 0.016f, i % 4 == 0 ? 1 : 0, 5u);
        stepGunRecoil(b, 0.016f, i % 4 == 0 ? 1 : 0, 5u);
    }
    CHECK(a.rise == b.rise);
    CHECK(a.yaw == b.yaw);
    GunRecoilState slow;
    stepGunRecoil(slow, 0.016f, 1, 5u);
    for (int i = 0; i < 20; ++i) {
        stepGunRecoil(slow, 0.25f, 0, 5u);  // a stalled frame
        CHECK(std::isfinite(slow.rise));
        CHECK(std::fabs(slow.rise) <= colony::recoil::kMostKicks);
    }
    CHECK(std::fabs(slow.rise) < 0.01f);
}
