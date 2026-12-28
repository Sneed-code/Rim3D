#include "ColonySim/StorePose.h"

#include <algorithm>
#include <cstddef>

namespace colony {
namespace {

constexpr float kStorePoseSmallest = 0.05f;

// The slot axis that takes the model's longest, middle and thinnest side.
std::array<size_t, 3> storePoseSides(StorePose pose) {
    switch (pose) {
        case StorePose::Stand: return {2, 1, 0};  // upright, side by side in a row
        case StorePose::Hang: return {2, 0, 1};   // upright, flat on the wall
        case StorePose::Show: return {0, 2, 1};   // along the rack, on edge
        case StorePose::Lie: return {0, 1, 2};    // flat on its side
        case StorePose::None: break;
    }
    return {0, 1, 2};
}

}  // namespace

StorePose storePoseOf(std::string_view name) {
    if (name == "stand") return StorePose::Stand;
    if (name == "hang") return StorePose::Hang;
    if (name == "show") return StorePose::Show;
    if (name == "lie") return StorePose::Lie;
    return StorePose::None;
}

StorePlace storePlace(StorePose pose, const std::array<float, 3>& low, const std::array<float, 3>& high, const std::array<float, 3>& room) {
    StorePlace out;
    std::array<float, 3> side{};
    for (size_t a = 0; a < 3; ++a) {
        side[a] = std::max(0.0f, high[a] - low[a]);
    }
    std::array<size_t, 3> goes{0, 1, 2};  // the slot axis each model axis lies along
    if (pose != StorePose::None) {
        std::array<size_t, 3> order{0, 1, 2};  // longest first; on a tie the earlier axis is the longer
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return side[a] > side[b]; });
        const std::array<size_t, 3> to = storePoseSides(pose);
        for (size_t k = 0; k < 3; ++k) {
            goes[order[k]] = to[k];
        }
        // An odd swap of axes would mirror the model: turn its thinnest side round instead.
        const bool even = (goes[1] == (goes[0] + 1) % 3);
        for (size_t a = 0; a < 3; ++a) {
            out.axes[a] = {0.0f, 0.0f, 0.0f};
            out.axes[a][goes[a]] = !even && a == order[2] ? -1.0f : 1.0f;
        }
    }
    for (size_t a = 0; a < 3; ++a) {
        if (side[a] > 0.0f) {
            out.scale = std::min(out.scale, room[goes[a]] / side[a]);
        }
    }
    out.scale = std::max(out.scale, kStorePoseSmallest);
    // The middle of the box over the middle of the slot, its lowest point on the slot's floor.
    for (size_t a = 0; a < 3; ++a) {
        const float middle = (low[a] + high[a]) * 0.5f * out.scale;
        out.at[goes[a]] = -middle * out.axes[a][goes[a]];
        if (goes[a] == 2) {
            out.at[2] += side[a] * 0.5f * out.scale;
        }
    }
    return out;
}

}  // namespace colony
