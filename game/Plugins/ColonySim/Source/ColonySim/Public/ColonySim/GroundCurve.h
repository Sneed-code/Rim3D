#pragma once

// The one rule for the shape of the ground between the grid corners (docs/design/smooth-ground.md). The heights are kept a
// metre apart; joined with straight lines they make points and folds. Here open ground is a smooth curve instead: each
// spot is a weighted mean of the sixteen corners round it (a uniform cubic B-spline), so its slope changes gradually
// everywhere, it never swings past the heights it is made from, and flat ground stays exactly flat.
// Map::heightAt is the ground everywhere (sim, mesh, feet, plants); the rock's tops use the same curve when drawn.

#include <array>
#include <cstddef>

namespace colony {

// The four corners' weights at a share `t` (0 to 1) of the way from the second to the third.
inline std::array<float, 4> groundWeights(float t) {
    const float u = 1.0f - t;
    const float t2 = t * t;
    const float t3 = t2 * t;
    return {u * u * u / 6.0f, (3.0f * t3 - 6.0f * t2 + 4.0f) / 6.0f, (3.0f * (t + t2 - t3) + 1.0f) / 6.0f, t3 / 6.0f};
}

// The curve in the cell (x0, y0) at (fx, fy) in it. `corner(x, y)` gives a corner's height, and is asked for x0 - 1 to
// x0 + 2 and the same in y.
template <class Corner>
float groundCurve(const Corner& corner, int x0, int y0, float fx, float fy) {
    const std::array<float, 4> wx = groundWeights(fx);
    const std::array<float, 4> wy = groundWeights(fy);
    const float base = corner(x0, y0);  // added up as differences, so that flat ground is exact
    float sum = 0.0f;
    for (int j = 0; j < 4; ++j) {
        float row = 0.0f;
        for (int i = 0; i < 4; ++i) {
            row += wx[static_cast<size_t>(i)] * (corner(x0 - 1 + i, y0 - 1 + j) - base);
        }
        sum += wy[static_cast<size_t>(j)] * row;
    }
    return base + sum;
}

// How much of the curve shows at (fx, fy) in the cell, 1 all of it and 0 the flat faces: `open(x, y)` says how open a
// corner's ground is, 0 to 1. Along an edge between two corners at 0 it is 0, so firm ground keeps its sharp border.
template <class Open>
float groundOpenness(const Open& open, int x0, int y0, float fx, float fy) {
    const float a = static_cast<float>(open(x0, y0));
    const float b = static_cast<float>(open(x0 + 1, y0));
    const float c = static_cast<float>(open(x0, y0 + 1));
    const float d = static_cast<float>(open(x0 + 1, y0 + 1));
    const float sx = fx * fx * (3.0f - 2.0f * fx);
    const float sy = fy * fy * (3.0f - 2.0f * fy);
    const float top = a + (b - a) * sx;
    const float bottom = c + (d - c) * sx;
    return top + (bottom - top) * sy;
}

// How far a corner is part of a slope, not of a cliff: 1 up to kGroundSlopeM of fall to any of its eight neighbours, 0 from
// kGroundCliffM on. A curve through a cliff would creep up its foot and round off its lip by metres.
inline constexpr float kGroundSlopeM = 3.0f;
inline constexpr float kGroundCliffM = 5.0f;
template <class Corner>
float groundSlopeShare(const Corner& corner, int x, int y) {
    const float here = corner(x, y);
    float fall = 0.0f;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const float d = corner(x + dx, y + dy) - here;
            fall = d > fall ? d : -d > fall ? -d : fall;
        }
    }
    const float share = (kGroundCliffM - fall) / (kGroundCliffM - kGroundSlopeM);
    return share >= 1.0f ? 1.0f : share <= 0.0f ? 0.0f : share;
}

// The ground at (fx, fy) in the cell: the curve where it is open, `flat` (what firm ground is there) where it is not.
template <class Corner, class Open>
float groundBlend(float flat, const Corner& corner, const Open& open, int x0, int y0, float fx, float fy) {
    const float share = groundOpenness(open, x0, y0, fx, fy);
    return share <= 0.0f ? flat : flat + (groundCurve(corner, x0, y0, fx, fy) - flat) * share;
}

inline float groundFlat(float h00, float h10, float h01, float h11, float fx, float fy) {
    const float top = h00 + (h10 - h00) * fx;
    const float bottom = h01 + (h11 - h01) * fx;
    return top + (bottom - top) * fy;
}

}  // namespace colony
