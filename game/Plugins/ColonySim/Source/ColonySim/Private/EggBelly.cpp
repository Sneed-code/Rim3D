// The egg seen through her lower belly (EggBelly.h, docs/design/egg-laying.md "The belly").
#include "ColonySim/EggBelly.h"

#include <algorithm>
#include <cmath>

namespace colony {

namespace {

constexpr float kBellyFirst = 0.105f;   // metres down the way: where the egg's middle is when it first shows ...
constexpr float kBellyLast = 0.165f;    // ... and at the end of the last push
constexpr float kBellyFlesh = 1.35f;    // the flesh round the egg is lifted with it
constexpr float kBellyLength = 0.170f;  // the eggs of the three races differ by a centimetre or two, which nobody sees through her skin
constexpr float kBellyWidth = 0.098f;
constexpr float kBellyBack = 0.30f;     // share of a push's way it slides back when she lets go

float bellyEase(float x, float from, float to) {
    const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

EggBulge eggBulge(EggPhase phase, float share) {
    share = std::clamp(share, 0.0f, 1.0f);
    EggBulge bulge;
    switch (phase) {
        case EggPhase::Undress:
            bulge.shows = 0.75f * bellyEase(share, 0.0f, 0.6f);
            break;
        case EggPhase::Squat:
            bulge.shows = 0.75f + 0.17f * bellyEase(share, 0.1f, 1.0f);
            break;
        case EggPhase::Strain: {
            // The pushes as eggPose times them.
            const float pushes = static_cast<float>(kEggPushes);
            const float each = share * pushes;
            const float done = std::min(std::floor(each), pushes - 1.0f);
            const float at = each - done;
            const bool last = done >= pushes - 1.0f;
            const float bears = bellyEase(at, 0.22f, 0.48f);
            const float lets = last ? 0.0f : bellyEase(at, 0.76f, 1.0f);
            const float before = done > 0.0f ? done - kBellyBack : 0.0f;
            bulge.low = (before + (done + 1.0f - before) * bears - kBellyBack * lets) / pushes;
            bulge.tight = bears * (1.0f - lets);
            bulge.shows = 0.92f + 0.08f * bulge.tight;
            if (last) {
                bulge.shows *= 1.0f - bellyEase(at, 0.74f, 1.0f);
            }
            break;
        }
        case EggPhase::Drop:
            bulge.low = 1.0f;
            break;
        default:
            break;
    }
    return bulge;
}

const stretch::Way& eggBellyWay() {
    // From under the ribs to a hand's breadth below the navel; the front only.
    static const stretch::Way way = stretch::Way::through(
        {{"spine_02", {0.0f, -0.098f, 1.050f}}, {"spine_01", {0.0f, -0.100f, 0.965f}}, {"pelvis", {0.0f, -0.099f, 0.885f}}, {"pelvis", {0.0f, -0.088f, 0.800f}}},
        {{0.0f, -0.160f, 0.960f}, {0.075f, 0.075f, 0.060f}, {0.065f, 0.060f, 0.055f}});
    return way;
}

stretch::Load eggBellyLoad(const EggBulge& bulge) {
    stretch::Load load;
    load.at = kBellyFirst + (kBellyLast - kBellyFirst) * bulge.low;
    load.half = 0.5f * kBellyLength * (0.80f + 0.20f * bulge.shows);
    load.radius = 0.5f * kBellyWidth * kBellyFlesh * bulge.shows;
    return load;
}

stretch::Skin eggBellySkin(const EggBulge& bulge) {
    stretch::Skin skin;
    skin.spread = 0.055f - 0.022f * bulge.tight;
    skin.keep = 1.0f;
    skin.push = 0.10f;
    skin.hertz = 1.7f;
    skin.damping = 0.72f;
    skin.ripple = 0.0f;
    skin.squeeze = 0.0f;
    skin.drag = 0.0f;
    return skin;
}

}  // namespace colony
