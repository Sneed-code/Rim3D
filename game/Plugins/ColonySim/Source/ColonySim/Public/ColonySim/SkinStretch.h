#pragma once

#include "ColonySim/Api.h"

#include <vector>

namespace colony::stretch {

// Skin that stretches over something moving under it (docs/design/skin-stretch.md): an egg going down a throat, a whole person
// inside a monster, a grub under a hide. One rule for any skinned body: a path through it, what moves along the path, and how
// that kind of skin gives. Cosmetic: the sim never reads it. Plain C++, so the game, the preview films and any other engine use
// the same. Metres and seconds, in whatever space the path's points are given (the game: the drawn, posed body).

struct V3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// How one kind of skin gives.
struct Skin {
    float spread = 0.045f;   // how far ahead of and behind the thing the skin is lifted (thick or tight skin: far)
    float keep = 0.9f;       // share of the flesh's volume that is kept: 1 all of it moves aside, 0 it is squashed
    float push = 0.03f;      // seconds the skin takes to be lifted ahead of the thing
    float hertz = 2.4f;      // how quickly it springs back once the thing is past ...
    float damping = 0.30f;   // ... and how soon that dies down (1: no swing at all)
    float ripple = 0.10f;    // metres a second at which a wobble runs along the skin
    float squeeze = 0.30f;   // the ring of muscle closing behind it, as a share of the thing's radius
    float drag = 0.45f;      // share of `spread` by which the skin is dragged along
};

// What moves: an egg shape (tip > 0: the leading end is the slimmer one), lying along the path.
struct COLONY_API Load {
    float at = 0.0f;         // its middle, metres along the path
    float half = 0.0f;       // half its length
    float radius = 0.0f;     // half its width at the widest
    float tip = 0.0f;
    float speed = 0.0f;      // metres a second along the path

    // Its radius `along` metres from the start of the path.
    float radiusAt(float along) const;
};

// The path through the body: its points as posed now, evenly spread.
struct COLONY_API Path {
    std::vector<V3> points;
    std::vector<float> along;

    // A smooth line through a few points that ride on bones.
    static Path through(const std::vector<V3>& knots, int pieces);
    float length() const { return along.empty() ? 0.0f : along.back(); }
    V3 at(float s) const;
    V3 way(float s) const;
};

// Where a point of skin goes, and how much the skin is stretched there.
struct Moved {
    V3 p;
    float round = 1.0f;      // stretch round the body
    float along = 1.0f;      // stretch along the path
    V3 wayAlong;             // that direction, on the skin
};

// The state of the skin along one path: a few dozen numbers, stepped once a frame, only while something moves.
class COLONY_API Tube {
public:
    explicit Tube(float length, int nodes = 48);

    void step(float seconds, const std::vector<Load>& loads, const Skin& skin);
    // Nothing in it and nothing swinging: draw the body as always.
    bool still() const { return still_; }

    // How far the flesh is opened at a place on the path (below 0: squeezed shut).
    float swell(float s) const { return read(swell_, s); }
    float slip(float s) const { return read(slip_, s); }
    const std::vector<float>& swells() const { return swell_; }

    // `soft` 0 to 1: how much this point of the body gives (a skull hardly, a throat fully).
    Moved move(const V3& p, float soft, const Path& path, const Skin& skin) const;

private:
    float read(const std::vector<float>& row, float s) const;
    void tick(float dt, const std::vector<Load>& loads, const Skin& skin);

    float length_;
    std::vector<float> swell_, speed_, slip_, slipSpeed_;
    bool still_ = true;
};

// Skin resting on the thing itself (lips on an egg): a point nearer than `skin` metres to it is moved out on to it.
COLONY_API V3 outOf(const V3& p, const Load& thing, const Path& path, float skin);

// How wide a jaw must open for the thing at `load`: the least `open` (0 to 1) at which `clears(open)` is true.
template <class Clears>
float openFor(Clears&& clears) {
    float low = 0.0f, high = 1.0f;
    if (clears(low)) {
        return low;
    }
    for (int i = 0; i < 9; ++i) {
        const float middle = 0.5f * (low + high);
        (clears(middle) ? high : low) = middle;
    }
    return high;
}

}  // namespace colony::stretch
