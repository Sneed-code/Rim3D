#pragma once

#include "ColonySim/Api.h"

#include <array>
#include <string_view>

namespace colony {

// How a rack holds a stored thing (docs/design/storage-buildings.md, "Poses"): a slot says stand, hang, show or lie and the
// thing's own box decides which way it turns, so any weapon fits any rack without numbers of its own. Only looks.
enum class StorePose { None, Stand, Hang, Show, Lie };

COLONY_API StorePose storePoseOf(std::string_view name);

// Where the model goes in the slot's frame: x along the building, y front to back, z up, from the middle of the slot's floor.
struct StorePlace {
    // Where the model's own x, y and z axes point (one step along a slot axis each, never mirrored).
    std::array<std::array<float, 3>, 3> axes{{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};
    std::array<float, 3> at{};  // the model's own origin
    float scale = 1.0f;         // 1 or less: shrunk only when it would not fit
};

// `low` and `high` are the model's box, `room` the slot's; any unit, all the same.
COLONY_API StorePlace storePlace(StorePose pose, const std::array<float, 3>& low, const std::array<float, 3>& high, const std::array<float, 3>& room);

}  // namespace colony
