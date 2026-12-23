#pragma once

#include "ColonySim/Api.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace colony {

// Plants give way (docs/design/plant-touch.md), one rule for every plant: grass and bushes part round whatever walks or
// drives through them and spring back behind it, a blast whips everything round it away and back, and a tree shudders
// under the axe. The plants' own materials do the bending from a short list of touches; this keeps that list: the
// nearest ones to the camera, eased in and out so none ever pops. Cosmetic, no sim state, plain C++ so it is tested.

// Something among the plants now. Metres, the sim's frame.
struct PlantToucher {
    uint32_t id = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;  // on the ground
    float radius = 0.5f;                 // how far out it pushes them
    float height = 1.8f;                 // how high up
};

// One touch as the material gets it.
struct PlantTouchOut {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float radius = 0.0f;
    float push = 0.0f;    // 0 to 1: parted, leaning out from the middle
    float height = 0.0f;
    float whip = 0.0f;    // whole plants flung away from the middle (below 0: swinging back)
    float shakeX = 0.0f;  // whole plants within the radius swung this way (a tree under the axe)
    float shakeY = 0.0f;
};

class COLONY_API PlantTouch {
public:
    static constexpr size_t kSlots = 16;

    void clear() { slots_ = {}; }
    // A blast of this radius (metres) went off here.
    void blast(float x, float y, float z, float radius);
    // A blow on a tree's trunk along (dx, dy), 0 to 1 hard.
    void chop(float x, float y, float z, float dx, float dy, float strength);
    // Moves on by `seconds`; the camera decides who gets a slot when there are more bodies than slots.
    void update(const std::vector<PlantToucher>& bodies, float cameraX, float cameraY, float seconds);

    // The touches now; those with a zero radius do nothing.
    const std::array<PlantTouchOut, kSlots>& touches() const { return out_; }
    // How many of the first slots the material must read (0: none, it skips all of it).
    int used() const { return used_; }

private:
    enum class Kind : uint8_t { None, Body, Blast, Chop };
    struct Slot {
        Kind kind = Kind::None;
        uint32_t id = 0;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float radius = 0.0f, height = 0.0f;
        float show = 0.0f;
        bool wanted = false;
        float age = 0.0f;
        float dx = 0.0f, dy = 0.0f;
        float strength = 0.0f;
    };
    Slot* freeSlot(Kind kind, float x, float y);

    std::array<Slot, kSlots> slots_{};
    std::array<PlantTouchOut, kSlots> out_{};
    float cameraX_ = 0.0f, cameraY_ = 0.0f;
    int used_ = 0;
};

}  // namespace colony
