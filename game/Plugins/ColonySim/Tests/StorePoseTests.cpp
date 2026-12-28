#include "ColonySim/StorePose.h"

#include "doctest.h"

#include <array>
#include <cstddef>

using namespace colony;

namespace {

using PoseVec = std::array<float, 3>;

struct PoseBox {
    PoseVec low{};
    PoseVec high{};
};

// The model's box once it stands in the slot.
PoseBox poseBoxOf(const StorePlace& p, const PoseVec& low, const PoseVec& high) {
    PoseBox out;
    for (size_t s = 0; s < 3; ++s) {
        out.low[s] = out.high[s] = p.at[s];
        for (size_t a = 0; a < 3; ++a) {
            const float one = low[a] * p.axes[a][s] * p.scale;
            const float two = high[a] * p.axes[a][s] * p.scale;
            out.low[s] += one < two ? one : two;
            out.high[s] += one < two ? two : one;
        }
    }
    return out;
}

float poseTurn(const StorePlace& p) {
    const auto& m = p.axes;
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
           m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

// A rifle as the game models them: +x out of the muzzle, +z up, its origin at the grip.
const PoseVec kRifleLow{-0.35f, -0.04f, -0.15f};
const PoseVec kRifleHigh{0.65f, 0.04f, 0.12f};

}  // namespace

TEST_CASE("store pose: every pose keeps any model in its slot, on the slot's floor and never mirrored") {
    const std::array<PoseBox, 4> models{{{kRifleLow, kRifleHigh},
                                         {{-0.03f, -0.45f, -0.45f}, {0.03f, 0.45f, 0.45f}},      // a round shield
                                         {{-0.1f, -0.02f, -0.2f}, {0.2f, 0.02f, 1.9f}},          // a spear upright
                                         {{-0.6f, -0.2f, -0.2f}, {1.1f, 0.2f, 0.3f}}}};          // a launcher
    const PoseVec room{0.6f, 0.4f, 1.2f};
    for (const StorePose pose : {StorePose::None, StorePose::Stand, StorePose::Hang, StorePose::Show, StorePose::Lie}) {
        for (const PoseBox& m : models) {
            const StorePlace p = storePlace(pose, m.low, m.high, room);
            const PoseBox b = poseBoxOf(p, m.low, m.high);
            CHECK(poseTurn(p) == doctest::Approx(1.0f));
            CHECK(p.scale <= 1.0f);
            CHECK(b.low[2] == doctest::Approx(0.0f));
            CHECK(b.high[2] <= room[2] + 0.001f);
            for (size_t s = 0; s < 2; ++s) {
                CHECK(b.low[s] >= -room[s] * 0.5f - 0.001f);
                CHECK(b.high[s] <= room[s] * 0.5f + 0.001f);
            }
        }
    }
}

TEST_CASE("store pose: a rifle stands muzzle up in a row and lies the right way up in a cradle") {
    const StorePlace stand = storePlace(storePoseOf("stand"), kRifleLow, kRifleHigh, {0.22f, 0.5f, 1.35f});
    CHECK(stand.scale == doctest::Approx(1.0f));
    CHECK(stand.axes[0][2] == doctest::Approx(1.0f));  // the muzzle
    const PoseBox b = poseBoxOf(stand, kRifleLow, kRifleHigh);
    CHECK(b.high[0] - b.low[0] == doctest::Approx(0.08f));  // thin side along the rack

    const StorePlace show = storePlace(storePoseOf("show"), kRifleLow, kRifleHigh, {0.95f, 0.5f, 0.6f});
    CHECK(show.scale == doctest::Approx(0.95f));
    CHECK(show.axes[2][2] == doctest::Approx(1.0f));  // its sights stay on top
    CHECK(storePoseOf("") == StorePose::None);
}
