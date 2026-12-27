#pragma once

#include "ColonySim/Api.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace colony {

// The shape of a volcano (docs/design/volcano.md "The mountain"): one formula for its ground at any point, so the map one walks on, the
// land seen from the next tile and the previews are the same mountain. A cone that gets steeper towards the top, cut by gullies the rain
// has washed out, with old lava flows lying on its flanks and a crater whose rim is broken on one side: there the lava gets out. Some of
// the flows are obsidian, thick and broken into blocks; walls of it stand out of the flank, and small cinder cones sit on it.
// Plain numbers; metres in the map's own frame. Its middle may lie off the map: then it is the mountain on the horizon.
struct COLONY_API VolcanoShape {
    bool on = false;
    float x = 0.0f, y = 0.0f;  // the crater's middle
    float base = 400.0f;       // metres from there to the foot
    float height = 160.0f;     // of the rim over the land round it
    float crater = 48.0f;      // the rim's radius
    float depth = 22.0f;       // from the rim down to the crater's floor
    float breach = 0.6f;       // the way the rim is broken, radians from +x towards +y
    float ground = 16.0f;      // the land it stands on
    uint64_t seed = 1;

    struct Here {
        float rise = 0.0f;    // metres over the land it stands on
        float own = 0.0f;     // 0..1: how much the mountain's own ground has taken the place of the land there
        float bare = 0.0f;    // 0..1: ash and cinder where nothing grows
        float flow = 0.0f;    // 0..1: an old lava flow
        float crater = 0.0f;  // 0..1: in the crater
        float glass = 0.0f;   // 0..1: obsidian, black glass; the rest of what is bare is rough lava rock
        float cinder = 0.0f;  // 0..1: loose red and black cinder
        float stain = 0.0f;   // 0..1: sulphur round a hole that steams
    };

    float reach() const { return base * 1.25f; }

    // The angle of an old flow or a gully, its own noise and so on all come from here: the same on every machine.
    static float hash(uint64_t v) {
        v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ULL;
        v = (v ^ (v >> 27)) * 0x94D049BB133111EBULL;
        return static_cast<float>((v ^ (v >> 31)) >> 40) / 16777216.0f;
    }
    static float ease(float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }
    float noise(float px, float py, uint64_t salt) const {
        const float fx = std::floor(px), fy = std::floor(py);
        const auto at = [&](float ix, float iy) {
            return hash((static_cast<uint64_t>(static_cast<uint32_t>(static_cast<int>(ix))) << 32 | static_cast<uint32_t>(static_cast<int>(iy))) * 0x9E3779B97F4A7C15ULL ^ (seed + salt * 0x632BE59BD9B4E019ULL));
        };
        const float u = ease(px - fx), v = ease(py - fy);
        const float a = at(fx, fy), b = at(fx + 1.0f, fy), c = at(fx, fy + 1.0f), d = at(fx + 1.0f, fy + 1.0f);
        return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
    }
    // Noise round the mountain: no seam where the circle closes.
    float ring(float angle, float turns, float out, uint64_t salt) const {
        return noise(100.0f + std::cos(angle) * turns, 100.0f + std::sin(angle) * turns + out * 7.0f, salt);
    }

    Here at(float px, float py) const;  // VolcanoShape.cpp

    // What stands on the cell (px, py): 0 nothing, 1 a boulder of lava rock, 2 obsidian that can be
    // mined (docs/design/volcano.md "Obsidian").
    int stands(int px, int py) const;
    // Holes the mountain steams from all the time, sulphur round them.
    struct Steam {
        float x = 0.0f, y = 0.0f;
        float size = 1.0f;  // metres across its stain, about
    };
    static constexpr int kSteams = 14;
    Steam steam(int i) const;
};

}  // namespace colony
