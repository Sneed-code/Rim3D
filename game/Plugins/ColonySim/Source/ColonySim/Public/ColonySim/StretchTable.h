#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/SkinStretch.h"

#include <array>
#include <cstddef>
#include <string>

namespace colony::stretch {

// How the skin's few dozen numbers get to the graphics card (docs/design/skin-stretch.md "In the game"): a row of a small picture for
// each body something moves in, and the text of the node that every skin and garment material has. A body without a row (0) costs one
// comparison a point. Plain C++, so the tests and the previews can read both.

inline constexpr int kHeads = 5;                              // texels before the nodes
inline constexpr int kTexels = kHeads + kNodes + kPieces + 1;  // wide
inline constexpr int kRows = 4;                               // bodies at a time

// Where a body is and how it is turned: `middle` in the world (centimetres), `size` how much bigger than its rest (1 as made),
// `back` the turn (x, y, z, w) from the world to the body at rest, near the thing.
struct Frame {
    V3 middle;
    float size = 1.0f;
    std::array<float, 4> back{0.0f, 0.0f, 0.0f, 1.0f};
};

// One body's row. The path's points are metres from the frame's middle, along the world's axes; so is all of Unreal's here, left-handed.
// `patch` is given in Unreal's resting body: y ahead.
COLONY_API std::array<float, static_cast<std::size_t>(kTexels) * 4> texels(const Tube& tube, const Path& path, const Way& way, const Skin& skin, const Frame& frame);

// The points' node: `shader` is SkinStretch.hlsl. Inputs: Row, Rest (centimetres), P the world's place, N its normal, Tab the picture.
// Gives how far the point moves (centimetres, the world's axes); `Turn` how its normal turns.
COLONY_API std::string pointCode(const std::string& shader);

}  // namespace colony::stretch
