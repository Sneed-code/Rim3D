#pragma once

#include "ColonySim/Api.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace colony {

// What tore a worn piece and where (docs/design/cloth.md "Damage"): each hit that reaches it leaves a mark, which the drawn cloth
// shows as a frayed hole, a slash or a burn of its own stuff. They stay with the piece whoever wears it, and go when it is
// repaired. They change nothing but its looks: how worn it is stays Durability's.
enum class ClothMarkKind : uint8_t { Hole, Slash, Burn, Rip, Last = Rip };
enum class ClothPlace : uint8_t { Torso, Head, Neck, LeftArm, RightArm, LeftLeg, RightLeg, Hips, Last = Hips };
struct ClothMark {
    ClothMarkKind kind = ClothMarkKind::Hole;
    ClothPlace place = ClothPlace::Torso;
    uint8_t size = 6;    // mm across a hole, half a burn or a slash's length in units of 2 mm
    uint16_t seed = 0;   // where on the place, which way, and its own shape
    bool operator==(const ClothMark&) const = default;
};
constexpr size_t kClothMarksMost = 8;
struct ClothMarks {
    std::vector<ClothMark> marks;  // oldest first, at most kClothMarksMost
};
// Adds one; a burn beside a burn makes that one wider, and past the most the oldest of its place (else the oldest) makes room.
COLONY_API void addClothMark(ClothMarks& on, const ClothMark& mark);

}  // namespace colony
