#pragma once

#include "ColonySim/Api.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace colony {

// The water of a crushing wave (sneed 2026-12-31, docs/design/abilities.md "Crushing wave"): real shallow water on a small square of the
// map, half a metre to a cell. Every cell has a depth and a momentum; both flow between neighbours by the shallow water equations (HLL
// fluxes; the ground's own shape by hydrostatic reconstruction, so water at rest on a slope runs down it and a pool lies still). Walls
// turn it back, it piles up against them, runs round their ends and pours through where one breaks. Magic only does two things: it lifts
// the water at the start, and for a while it holds the hump together and drives it on (Drive). After that it is water.
//
// The sim, the screen and the films all use this file. Only + - * / and sqrt, so every machine gets the same.
namespace wave {

inline constexpr int kSide = 72;       // cells a side
inline constexpr float kCell = 0.5f;   // metres
inline constexpr int kCells = kSide * kSide;
inline constexpr float kG = 9.81f;
inline constexpr float kDry = 0.004f;  // metres: less than this doesn't flow

enum Ground : uint8_t {
    Open = 0,
    Wall = 1,   // nothing gets in
    Away = 2,   // what gets there is gone: off a floor's edge, off the map
    Water = 3,  // a river or lake already: it is soon one with it
};

inline float smooth(float v) {
    const float t = std::clamp(v, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// What magic makes of it.
struct Shape {
    float high = 3.0f;    // metres at the crest
    float wide = 9.0f;    // from end to end
    float front = 1.6f;   // metres from the crest down to the ground ahead of it
    float back = 4.5f;    // and behind
    float speed = 11.0f;  // metres a second
    float ahead = 3.5f;   // of the caster it rises
    float reach = 24.0f;  // metres it is driven; then it runs out by itself
    float rise = 0.55f;   // seconds
    float life = 15.0f;   // seconds till the last of it is gone
};

// How high the hump stands at a place `along` metres before its crest (negative: behind) and `across` metres to a side, 0 to 1.
inline float hump(const Shape& s, float along, float across) {
    const float side = 1.0f - smooth((std::fabs(across) - 0.26f * s.wide) / (0.24f * s.wide));
    const float l = along >= 0.0f ? 1.0f - smooth(along / s.front) : 1.0f - smooth(-along / s.back);
    return side * l;
}

// Where the crest is after so many seconds, metres from where it rose; how fast; how firmly magic holds it (1 to 0); how much of it has
// risen (0 to 1).
struct Pace {
    float at = 0.0f, speed = 0.0f, hold = 0.0f, risen = 0.0f;
};
COLONY_API Pace paceAt(const Shape& s, float seconds);

struct Drive {
    float x = 0.0f, y = 0.0f;    // the crest, metres of the map
    float dx = 1.0f, dy = 0.0f;  // its way
    Pace pace;
    float drain = 0.0f;          // metres of water a second the ground takes
    float share = 0.0f;          // and of what stands there, a second
};

// The wave so many seconds after it began to rise, for a caster who stood there looking that way.
COLONY_API Drive driveAt(const Shape& s, float fromX, float fromY, float dx, float dy, float seconds);

// All of it is saved.
struct COLONY_API Field {
    float x0 = 0.0f, y0 = 0.0f;  // the square's corner, metres of the map
    std::vector<float> h;        // depth, metres
    std::vector<float> mx, my;   // depth times speed
    std::vector<float> bed;      // the ground, metres
    std::vector<float> foam;     // 0 to 1
    std::vector<uint8_t> ground;
    std::vector<uint8_t> source;  // where the water may rise: not behind a wall

    void clear(float cornerX, float cornerY);
    bool ready() const { return h.size() == static_cast<size_t>(kCells); }
    static size_t at(int ix, int iy) { return static_cast<size_t>(iy * kSide + ix); }
    float middleX(int ix) const { return x0 + (static_cast<float>(ix) + 0.5f) * kCell; }
    float middleY(int iy) const { return y0 + (static_cast<float>(iy) + 0.5f) * kCell; }
    bool cellAt(float x, float y, int& ix, int& iy) const;
    // The water at a place: depth and speed; false where it is dry.
    bool sample(float x, float y, float& depth, float& vx, float& vy) const;
    double volume() const;
    // The rows and columns with water in them and one more each way.
    bool wetBox(int& ix0, int& iy0, int& ix1, int& iy1) const;

    void step(const Shape& s, const Drive& drive, float dt);

private:
    void flow(const Shape& s, const Drive& drive, float dt, int ix0, int iy0, int ix1, int iy1);
};

}  // namespace wave

}  // namespace colony
