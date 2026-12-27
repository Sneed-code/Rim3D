#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace colony {

// The shape of a volcano (docs/design/volcano.md "The mountain"): one formula for its ground at any point, so the map one walks on, the
// land seen from the next tile and the previews are the same mountain. A cone that gets steeper towards the top, cut by gullies the rain
// has washed out, with old lava flows lying on its flanks and a crater whose rim is broken on one side: there the lava gets out.
// Plain numbers; metres in the map's own frame. Its middle may lie off the map: then it is the mountain on the horizon.
struct VolcanoShape {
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

    Here at(float px, float py) const {
        Here h;
        const float dx = px - x, dy = py - y;
        const float r = std::sqrt(dx * dx + dy * dy);
        if (!on || r > reach()) {
            return h;
        }
        const float angle = std::atan2(dy, dx);
        const float foot = base * (0.88f + 0.24f * ring(angle, 1.6f, 0.0f, 1));
        const float u = r / foot;
        // Steeper towards the top, running out flat at the foot.
        constexpr float kSteep = 1.75f;
        const float rimR = crater * (0.86f + 0.28f * ring(angle, 1.3f, 0.0f, 2));
        const auto cone = [&](float v) { return v >= 1.0f ? 0.0f : (std::exp(-kSteep * v) - std::exp(-kSteep)) / (1.0f - std::exp(-kSteep)) * ease((1.0f - v) * 2.5f); };
        const float top = cone(rimR / foot);
        const float scale = height / std::max(0.05f, top);
        float z = cone(u) * scale;
        // Gullies: ribs and grooves straight down the flank, more of them the further down, washed out deepest half way.
        const float down = std::clamp((r - rimR) / std::max(1.0f, foot - rimR), 0.0f, 1.0f);
        const float bend = (noise(px / 46.0f, py / 46.0f, 3) - 0.5f) * 0.16f;
        const auto groove = [&](float turns, uint64_t salt) {
            const float n = ring(angle + bend, turns, down * 0.12f, salt);
            return std::fabs(2.0f * n - 1.0f);  // 0 along the bottom of a groove
        };
        const float cut = 0.62f * (1.0f - groove(5.5f, 4)) + 0.38f * (1.0f - groove(12.0f, 5));
        const float mid = ease(down * 5.0f) * ease((1.0f - down) * 1.6f);
        z -= mid * height * 0.085f * cut * cut;
        // Old flows: tongues of rock that ran down once, thicker at the end, with steep sides.
        for (int k = 0; k < 6; ++k) {
            const float own = hash((seed ^ 0x4C415641ULL) + static_cast<uint64_t>(k) * 7919ULL);
            const float way = breach + (static_cast<float>(k) - 2.5f) * 1.05f + (own - 0.5f) * 0.7f;
            const float length = 0.50f + 0.44f * hash((seed ^ 0x4C454EULL) + static_cast<uint64_t>(k) * 104729ULL);
            const float wander = (noise(down * 4.0f, static_cast<float>(k) * 9.0f, 6) - 0.5f) * 0.34f;
            float off = angle - way - wander;
            off -= 6.2831853f * std::floor(off / 6.2831853f + 0.5f);
            const float side = std::fabs(off) * r + (noise(px / 13.0f, py / 13.0f, 12) - 0.5f) * 11.0f * down;
            const float wide = (3.5f + 30.0f * down) * (0.62f + 0.76f * noise(down * 7.0f, static_cast<float>(k) * 5.0f, 7)) *
                               std::sqrt(std::max(0.0f, 1.0f - std::pow(down / length, 14.0f)));  // a round toe
            const float in = down < length ? ease((wide - side) / 2.6f) * ease(down * 14.0f) : 0.0f;
            if (in > 0.0f) {
                const float lip = ease((side - wide + 7.0f) / 5.0f);  // the levee along each side stands higher than the channel
                z += in * (0.8f + 1.9f * down) * (0.62f + 0.55f * lip);
                h.flow = std::max(h.flow, in);
            }
        }
        // The crater: a steep inner wall down to a level floor, and the gap in the rim with the channel that starts there.
        float gap = angle - breach;
        gap -= 6.2831853f * std::floor(gap / 6.2831853f + 0.5f);
        const float gapSide = std::fabs(gap) * std::max(r, crater * 0.5f);
        const float open = ease((crater * 0.30f - gapSide) / (crater * 0.16f));
        const float jag = (ring(angle, 9.0f, 0.0f, 8) - 0.5f) * 0.16f * depth;
        const float floorZ = height - depth;
        if (r < rimR) {
            const float in = r / rimR;
            const float wall = ease((in - 0.52f) / 0.48f);
            const float stepped = wall + 0.045f * std::sin(wall * 18.0f) * (1.0f - wall);
            const float inner = floorZ + (depth + jag) * std::clamp(stepped, 0.0f, 1.0f);
            z = inner + (floorZ + 0.4f - inner) * open;
            h.crater = ease((1.0f - in) * 8.0f);
        } else {
            z += jag * ease(1.0f - (r - rimR) / (crater * 0.45f));
            // The channel leaves at the crater's floor and comes out on the flank where the flank has come down that far.
            const float run = r - rimR;
            const float bed = floorZ + 0.4f - run * 0.16f;
            if (bed < z) {
                z += (bed - z) * open;
            }
        }
        z += (noise((px * 0.8f - py * 0.6f) / 7.0f, (px * 0.6f + py * 0.8f) / 7.0f, 9) - 0.5f) * 1.1f * ease((1.0f - u) * 4.0f) * (1.0f - 0.6f * h.crater);
        h.rise = std::max(0.0f, z);
        h.own = ease((1.12f - u) / 0.30f);
        // Nothing grows near the top, on the young flows, nor along the gap's channel; lower down the forest has come back in patches.
        const float patch = noise(px / 31.0f, py / 31.0f, 10) * 0.6f + noise(px / 9.0f, py / 9.0f, 11) * 0.4f;
        h.bare = ease((0.62f - u + (patch - 0.5f) * 0.42f) / 0.10f);
        h.bare = std::max({h.bare, h.flow, r > rimR ? open * ease((0.75f - u) * 6.0f) : 0.0f});
        return h;
    }
};

}  // namespace colony
