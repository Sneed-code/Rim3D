#pragma once

// Two small choices the drawing of big bases makes (docs/design/big-bases.md). Cosmetic only, never sim state: they live in
// the sim plugin so they build and are tested without Unreal.
//   - mergeTiles: a floor of many equal cells as a few big rectangles.
//   - LightBudget: which of a base's many lamps get one of the few real lights, without lights hopping or popping.

#include <cstdint>
#include <vector>

#include "ColonySim/Api.h"

namespace colony {
namespace draw {

struct Tile {
    int x = 0;
    int y = 0;
    uint64_t look = 0;  // only tiles with the same look join (its material and its height)
};

struct TileRect {
    int x = 0;
    int y = 0;
    int w = 1;
    int h = 1;
    uint64_t look = 0;
};

// Covers every tile exactly once with rectangles of one look. Rectangles stay within blocks of `block` x `block` cells, so
// a change to one cell only changes the rectangles of its own block. The order of the tiles does not matter; a cell given
// twice keeps its first look.
COLONY_API std::vector<TileRect> mergeTiles(std::vector<Tile> tiles, int block = 16);

struct LightWant {
    uint64_t key = 0;       // the lamp, the same every frame
    float distance = 0.0f;  // from the camera, metres
    bool inView = true;     // whether what it lights can be on screen
    bool mayShadow = true;
};

struct LightSlot {
    uint64_t key = 0;
    int want = -1;       // its place in the wants of this update; -1: free, or its lamp is gone
    float shown = 0.0f;  // 0 to 1: multiply the lamp's brightness by it
    bool shadows = false;
    bool leaving = false;  // over the limit now: only fading out
};

// Gives the nearest lamps the lights there are, and lets them keep them:
//   - a lamp keeps its slot (its light component) as long as it holds a light, so nothing jumps from lamp to lamp;
//   - a lamp that has a light only loses it to one clearly nearer, so two at the same distance don't swap every frame;
//   - lights come and go over `fadeSeconds`, never at once (a lamp that goes out or is destroyed frees its slot at once);
//   - lamps whose light can't be on screen count as farther away.
class COLONY_API LightBudget {
public:
    // `slots` is the pool of light components; a few more than `maxLights` leaves room for the ones fading out.
    void reset(int slots);
    void update(const std::vector<LightWant>& wants, int maxLights, int maxShadows, float seconds, float fadeSeconds = 0.35f);

    const std::vector<LightSlot>& slots() const { return slots_; }

private:
    std::vector<LightSlot> slots_;
    bool started_ = false;
};

}  // namespace draw
}  // namespace colony
