// The volcano's ground at a point (docs/design/volcano.md "The mountain"). Every noise is asked from the crater's middle, so the mountain
// is the same whichever map's metres it is asked in.
#include "ColonySim/VolcanoShape.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace colony {

namespace {

constexpr float kVolcanoTurn = 6.2831853f;

// An angle as -half a turn to half a turn.
float volcanoAngle(float a) { return a - kVolcanoTurn * std::floor(a / kVolcanoTurn + 0.5f); }

// Broken blocks: each its own height (0..1), with a crack round it (0 in the crack, 1 past it).
struct VolcanoBlock {
    float high = 0.0f;
    float whole = 0.0f;
};

VolcanoBlock volcanoBlocks(const VolcanoShape& v, float px, float py, uint64_t salt) {
    const float fx = std::floor(px), fy = std::floor(py);
    float near1 = 9.0f, near2 = 9.0f, high = 0.0f;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            const float cx = fx + static_cast<float>(i), cy = fy + static_cast<float>(j);
            const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(static_cast<int>(cx))) << 32 | static_cast<uint32_t>(static_cast<int>(cy))) * 0x9E3779B97F4A7C15ULL ^ (v.seed + salt * 0x632BE59BD9B4E019ULL);
            const float ox = cx + 0.12f + 0.76f * VolcanoShape::hash(key) - px, oy = cy + 0.12f + 0.76f * VolcanoShape::hash(key ^ 0x51ULL) - py;
            const float d = std::sqrt(ox * ox + oy * oy);
            if (d < near1) {
                near2 = near1;
                near1 = d;
                // It lies tilted.
                const float lean = kVolcanoTurn * VolcanoShape::hash(key ^ 0xA3ULL);
                high = VolcanoShape::hash(key ^ 0x77ULL) - (ox * std::cos(lean) + oy * std::sin(lean)) * 0.45f;
            } else {
                near2 = std::min(near2, d);
            }
        }
    }
    return VolcanoBlock{std::clamp(high, 0.0f, 1.0f), VolcanoShape::ease((near2 - near1) / 0.22f)};
}

}  // namespace

VolcanoShape::Steam VolcanoShape::steam(int i) const {
    const auto unit = [&](uint64_t salt) { return hash((seed ^ 0x535445414DULL) + static_cast<uint64_t>(i) * 6151ULL + salt * 0x9E3779B97F4A7C15ULL); };
    // Round the rim, inside and out, some further down.
    const float way = breach + 0.7f + (static_cast<float>(i) + 0.8f * unit(1)) * (kVolcanoTurn - 1.4f) / static_cast<float>(kSteams);
    const float out = i % 4 == 3 ? crater + (base * 0.45f - crater) * (0.25f + 0.75f * unit(2)) : crater * (0.80f + 0.62f * unit(2));
    Steam s;
    s.x = x + std::cos(way) * out;
    s.y = y + std::sin(way) * out;
    s.size = 4.0f + 6.0f * unit(3);
    return s;
}

int VolcanoShape::stands(int px, int py) const {
    const float cx = static_cast<float>(px) + 0.5f, cy = static_cast<float>(py) + 0.5f, dx = cx - x, dy = cy - y;
    const float r = std::sqrt(dx * dx + dy * dy);
    if (!on || r > base * 1.05f || r < crater * 1.2f) {
        return 0;  // the crater and its rim stay clear
    }
    const float gap = std::fabs(volcanoAngle(std::atan2(dy, dx) - breach)) * r;
    if (gap < crater * 0.55f + 0.05f * r) {
        return 0;  // where the lava comes down
    }
    const float chance = noise(dx * 7.13f + 0.37f, dy * 7.13f + 0.71f, 31);
    const float vein = noise(dx / 9.0f, dy / 9.0f, 32);
    const float bar = 0.92f - 0.14f * std::clamp((400.0f - base) / 330.0f, 0.0f, 1.0f);  // a small mountain has its share as well
    if (chance > 0.10f && vein < bar) {
        return 0;
    }
    const Here h = at(cx, cy);
    if (h.bare < 0.6f || h.stain > 0.4f) {
        return 0;
    }
    if (h.glass > 0.6f) {
        return vein > bar && chance < 0.62f ? 2 : chance < 0.07f ? 1 : 0;
    }
    return chance < (h.flow > 0.1f && h.flow < 0.9f ? 0.10f : h.cinder > 0.5f ? 0.02f : 0.055f) ? 1 : 0;
}

VolcanoShape::Here VolcanoShape::at(float px, float py) const {
    Here h;
    const float dx = px - x, dy = py - y;
    const float r = std::sqrt(dx * dx + dy * dy);
    if (!on || r > reach()) {
        return h;
    }
    const float angle = std::atan2(dy, dx);
    const float foot = base * (0.88f + 0.24f * ring(angle, 1.6f, 0.0f, 1));
    const float u = r / foot;
    // Smaller on a small map.
    const float size = std::clamp(base / 400.0f, 0.2f, 1.5f);
    // Steeper towards the top, running out flat at the foot.
    constexpr float kSteep = 1.75f;
    const float rimR = crater * (0.86f + 0.28f * ring(angle, 1.3f, 0.0f, 2));
    const auto cone = [&](float v) { return v >= 1.0f ? 0.0f : (std::exp(-kSteep * v) - std::exp(-kSteep)) / (1.0f - std::exp(-kSteep)) * ease((1.0f - v) * 2.5f); };
    const float top = cone(rimR / foot);
    const float scale = height / std::max(0.05f, top);
    float z = cone(u) * scale;
    const float down = std::clamp((r - rimR) / std::max(1.0f, foot - rimR), 0.0f, 1.0f);
    // Where the gap's channel runs nothing else may stand.
    const float gap = volcanoAngle(angle - breach);
    const float gapSide = std::fabs(gap) * std::max(r, crater * 0.5f);
    const float open = ease((crater * 0.30f - gapSide) / (crater * 0.16f));
    const float clear = ease((gapSide - crater * 0.34f) / (crater * 0.30f));
    const float outside = ease((r - rimR) / (crater * 0.22f));

    // Gullies: ribs and grooves straight down the flank, more of them the further down, washed out deepest half way; rills between them.
    const float bend = (noise(dx / 46.0f, dy / 46.0f, 3) - 0.5f) * 0.16f;
    const auto groove = [&](float turns, uint64_t salt) {
        const float n = ring(angle + bend, turns, down * 0.12f, salt);
        return std::fabs(2.0f * n - 1.0f);  // 0 along the bottom of a groove
    };
    const float first = groove(5.5f, 4);
    const float cut = 0.62f * (1.0f - first) + 0.38f * (1.0f - groove(12.0f, 5));
    const float mid = ease(down * 5.0f) * ease((1.0f - down) * 1.6f);
    z -= mid * height * 0.085f * cut * cut;
    const float rill = 1.0f - groove(30.0f, 13);
    z -= ease(down * 9.0f) * ease((0.85f - down) * 3.0f) * 1.7f * size * rill * rill * (0.4f + 0.6f * first);
    // The ribs' crests break out of the ash high up: knuckles of obsidian.
    const VolcanoBlock knuckle = volcanoBlocks(*this, dx / 5.2f, dy / 5.2f, 14);
    const float crest = ease((first - 0.42f) / 0.35f) * ease((0.52f - down) * 4.0f) * outside * clear;
    z += crest * size * (0.4f + 3.0f * knuckle.high * knuckle.high) * knuckle.whole;
    h.glass = crest * (0.45f + 0.55f * knuckle.whole);

    // Old flows: tongues of rock that ran down once, thicker at the end, with steep sides. More than half are obsidian: stiff, so thick, and
    // broken into blocks; the others are rough lava with banks along a channel.
    constexpr int kFlows = 9;
    for (int k = 0; k < kFlows; ++k) {
        const bool glassy = k * 5 % kFlows < 5;
        const uint64_t mix = static_cast<uint64_t>(k);
        const float own = hash((seed ^ 0x4C415641ULL) + mix * 7919ULL);
        const float way = breach + 0.35f + (static_cast<float>(k) + 0.25f + 0.5f * own) * (kVolcanoTurn - 0.35f) / static_cast<float>(kFlows);
        const float rough = volcanoAngle(angle - way);
        if (std::fabs(rough) * r > 75.0f * size + 0.3f * r) {
            continue;
        }
        const float length = glassy ? 0.42f + 0.40f * hash((seed ^ 0x4C454EULL) + mix * 104729ULL) : 0.52f + 0.44f * hash((seed ^ 0x4C454EULL) + mix * 104729ULL);
        const float wander = (noise(down * 4.0f, static_cast<float>(k) * 9.0f, 6) - 0.5f) * 0.34f;
        const float off = volcanoAngle(rough - wander) * r;
        const float side = std::fabs(off) + (noise(dx / 13.0f, dy / 13.0f, 12) - 0.5f) * 11.0f * down;
        const float wide = (glassy ? 5.0f + 40.0f * down * size : 3.5f + 30.0f * down * size) * (0.62f + 0.76f * noise(down * 7.0f, static_cast<float>(k) * 5.0f, 7)) *
                           std::sqrt(std::max(0.0f, 1.0f - std::pow(down / length, 14.0f)));  // a round toe
        const float in = down < length ? ease((wide - side) / (glassy ? 2.0f : 2.6f)) * ease(down * 14.0f) * clear : 0.0f;
        if (in <= 0.0f) {
            continue;
        }
        // Ridges across it, bowed the way it ran: the skin wrinkled as what was behind pushed.
        const float bow = (r + off * off * 0.010f / std::max(0.35f, size) + (noise(dx / 8.0f, dy / 8.0f, 15) - 0.5f) * 5.0f) / (glassy ? 9.5f : 6.5f);
        const float fold = 1.0f - std::fabs(2.0f * (bow - std::floor(bow)) - 1.0f);
        const float inner = ease((wide - side - 2.0f) / 4.0f);
        if (glassy) {
            const VolcanoBlock b = volcanoBlocks(*this, dx / 3.4f, dy / 3.4f, 16);
            z += in * ((1.6f + 4.6f * down) * std::sqrt(size) + inner * 1.5f * fold * fold + (1.5f * b.high - 0.35f) * (0.35f + 0.65f * b.whole) - 0.8f * (1.0f - b.whole));
            h.glass = std::max(h.glass, in * (0.72f + 0.28f * b.whole));
        } else {
            const float lip = ease((side - wide + 7.0f) / 5.0f);  // the levee along each side stands higher than the channel
            const float clinker = noise(dx / 2.3f, dy / 2.3f, 17);
            z += in * ((0.8f + 1.9f * down) * (0.62f + 0.62f * lip) + inner * (0.55f * fold + 0.7f * clinker * clinker));
        }
        h.flow = std::max(h.flow, in);
    }

    // Walls of obsidian: it came up in cracks that ran out from the middle, and the ash round them has washed away.
    constexpr int kWalls = 5;
    for (int k = 0; k < kWalls; ++k) {
        const uint64_t mix = static_cast<uint64_t>(k);
        const float way = breach + 0.75f + (static_cast<float>(k) + 0.8f * hash((seed ^ 0x57414C4CULL) + mix * 7793ULL)) * (kVolcanoTurn - 1.5f) / static_cast<float>(kWalls);
        const float off = volcanoAngle(angle - way);
        if (std::fabs(off) * r > 14.0f || r < rimR) {
            continue;
        }
        const float from = 0.10f + 0.22f * hash((seed ^ 0x46524F4DULL) + mix * 7793ULL), to = from + 0.20f + 0.30f * hash((seed ^ 0x544FULL) + mix * 7793ULL);
        const float side = std::fabs(off * r + (noise(r / 19.0f, static_cast<float>(k) * 3.0f, 18) - 0.5f) * 12.0f);
        const float half = 0.9f + 0.8f * noise(r / 6.0f, static_cast<float>(k) * 4.0f, 19);
        const float tooth = noise(r / 4.6f, static_cast<float>(k) * 6.0f, 20);
        const float in = ease((half + 0.8f - side) / 0.9f) * ease((down - from) * 30.0f) * ease((to - down) * 24.0f) * ease((tooth - 0.24f) / 0.14f);
        if (in > 0.0f) {
            z += in * size * (1.1f + 4.6f * tooth);
            h.glass = std::max(h.glass, in);
            h.bare = std::max(h.bare, in);
        }
        // What has fallen off it lies along its foot.
        const float litter = ease((6.0f - side) / 5.0f) * ease((down - from) * 24.0f) * ease((to - down) * 20.0f);
        h.glass = std::max(h.glass, 0.55f * litter * noise(dx / 2.1f, dy / 2.1f, 21));
        h.bare = std::max(h.bare, ease((litter - 0.4f) * 4.0f));
    }

    // Cinder cones: small vents on the flank threw loose slag up round themselves.
    constexpr int kCones = 5;
    for (int k = 0; k < kCones; ++k) {
        const uint64_t mix = static_cast<uint64_t>(k);
        const float way = breach + 0.95f + (static_cast<float>(k) + 0.7f * hash((seed ^ 0x434F4E45ULL) + mix * 5281ULL)) * (kVolcanoTurn - 1.9f) / static_cast<float>(kCones);
        const float out = foot * (0.42f + 0.36f * hash((seed ^ 0x4F5554ULL) + mix * 5281ULL)), wide = (19.0f + 17.0f * hash((seed ^ 0x57494445ULL) + mix * 5281ULL)) * size;
        const float ex = dx - std::cos(way) * out, ey = dy - std::sin(way) * out, d2 = ex * ex + ey * ey;
        if (d2 > 2.1f * wide * wide || wide < 6.0f) {
            continue;
        }
        const float d = std::sqrt(d2) * (0.90f + 0.20f * noise(ex / 11.0f, ey / 11.0f, 22)) / wide;
        const float hill = ease((1.05f - d) / 0.78f), dip = ease((0.34f - d) / 0.30f);
        z += wide * (0.46f * hill - 0.30f * dip) - hill * 0.5f * noise(ex / 3.1f, ey / 3.1f, 23);
        const float slag = ease((1.35f - d + (noise(ex / 5.0f, ey / 5.0f, 24) - 0.5f) * 0.6f) / 0.35f);
        h.cinder = std::max(h.cinder, slag);
        h.bare = std::max(h.bare, slag);
        h.glass *= 1.0f - slag;
    }

    // The crater: a steep inner wall down to a level floor, and the gap in the rim with the channel that starts there.
    const float jag = (ring(angle, 9.0f, 0.0f, 8) - 0.5f) * 0.16f * depth + (ring(angle, 26.0f, 0.0f, 25) - 0.5f) * 0.10f * depth;
    const float floorZ = height - depth;
    if (r < rimR) {
        const float in = r / rimR;
        // Its wall falls in ledges, one bed of rock over the other, with flutes between.
        const float wall = ease((in - 0.52f - 0.05f * (ring(angle, 14.0f, 0.0f, 26) - 0.5f)) / 0.48f);
        const float beds = wall * 5.0f, bed = std::floor(beds);
        const float stepped = (bed + ease((beds - bed - 0.35f) / 0.40f)) / 5.0f;
        const float inner = floorZ + (depth + jag) * std::clamp(0.35f * wall + 0.65f * stepped, 0.0f, 1.0f);
        z = inner + (floorZ + 0.4f - inner) * open;
        h.crater = ease((1.0f - in) * 8.0f);
        h.glass = std::max(h.glass * (1.0f - h.crater), (static_cast<int>(bed) % 2 == 1 ? 0.9f : 0.0f) * ease(wall * 6.0f) * (1.0f - open));
        h.cinder *= 1.0f - h.crater;
    } else {
        z += jag * ease(1.0f - (r - rimR) / (crater * 0.45f));
        // The channel leaves at the crater's floor and comes out on the flank where the flank has come down that far.
        const float run = r - rimR;
        const float channel = floorZ + 0.4f - run * 0.16f;
        if (channel < z) {
            z += (channel - z) * open;
        }
    }
    const float cone01 = ease((1.0f - u) * 4.0f) * (1.0f - 0.6f * h.crater);
    z += (noise((dx * 0.8f - dy * 0.6f) / 7.0f, (dx * 0.6f + dy * 0.8f) / 7.0f, 9) - 0.5f) * 1.1f * cone01;
    h.rise = std::max(0.0f, z);
    h.own = ease((1.12f - u) / 0.30f);
    // Nothing grows near the top, on the young flows, nor along the gap's channel; lower down the forest has come back in patches.
    const float patch = noise(dx / 31.0f, dy / 31.0f, 10) * 0.6f + noise(dx / 9.0f, dy / 9.0f, 11) * 0.4f;
    h.bare = std::max({h.bare, ease((0.62f - u + (patch - 0.5f) * 0.42f) / 0.10f), h.flow, r > rimR ? open * ease((0.75f - u) * 6.0f) : 0.0f});
    // Splinters of glass lie about in patches, and fine cinder in the lee of things.
    h.glass = std::max(h.glass, 0.75f * ease((noise(dx / 17.0f, dy / 17.0f, 27) * 0.7f + noise(dx / 5.0f, dy / 5.0f, 30) * 0.3f - 0.54f) / 0.08f) * (1.0f - h.cinder) * (1.0f - h.crater));
    h.cinder = std::max(h.cinder, 0.8f * ease((noise(dx / 24.0f, dy / 24.0f, 28) * 0.75f + noise(dx / 6.0f, dy / 6.0f, 33) * 0.25f - 0.62f) / 0.12f) * (1.0f - h.flow) * (1.0f - h.glass) * (1.0f - h.crater));
    if (r < base * 0.55f) {
        for (int i = 0; i < kSteams; ++i) {
            const Steam s = steam(i);
            const float sx = px - s.x, sy = py - s.y, d2 = sx * sx + sy * sy;
            if (d2 < s.size * s.size) {
                h.stain = std::max(h.stain, ease((1.0f - std::sqrt(d2) / s.size) * 1.6f) * (0.35f + 0.65f * noise(px - x, py - y, 29)));
            }
        }
    }
    h.stain *= h.bare * (1.0f - open);
    return h;
}

}  // namespace colony
