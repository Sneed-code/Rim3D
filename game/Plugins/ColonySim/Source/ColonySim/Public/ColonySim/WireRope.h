#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Wires.h"

#include <functional>
#include <vector>

namespace colony {

// How hanging wires move on screen (docs/design/power-wires.md). Only looks: the sim keeps the still curve (WireSpan) and
// decides alone who is shocked. Two parts:
//   blowOf      how far steady wind pushes a whole wire out of its plane, from drag against weight (the material does it);
//   WireRope    a wire with a loose end: a torn half whipping down, or the end a builder carries. Points a fixed length
//               apart, pulled by gravity and wind, stopped by the ground (position-based, a fixed small time step).
struct WireRopeRules {
    float radiusM = 0.006f;
    float kgPerM = 0.76f;    // stranded copper of that size
    float dragCd = 1.1f;     // a round wire across the wind
    float airDamp = 0.35f;   // speed lost in a second in still air
    float bendDamp = 0.12f;  // how much a stiff wire straightens itself each step (0 to 1)
    float gripGround = 0.6f; // speed kept along the ground at each touch
};

// The angle a wire hangs out from straight down in this wind across it (radians): tan = drag / weight.
COLONY_API float wireBlowAngle(const WireRopeRules& rules, float acrossMs);
// How long one swing of a wire with this sag takes (seconds): it swings like a pendulum 0.8 of its sag long.
COLONY_API float wireSwingSeconds(float sagM);

class COLONY_API WireRope {
public:
    using Ground = std::function<float(float x, float y)>;  // the ground's height there, metres

    // Laid along `line` (its first point is the held end) with `parts` pieces of the same length; `length` 0 keeps the line's.
    void lay(const std::vector<WirePoint>& line, int parts, float length = 0.0f);
    // Both ends held from now on (a carried end follows the hands), or only the first.
    void holdEnd(bool on) { endHeld_ = on; }
    void setLength(float length);
    // One frame: moves the held ends to `top` (and `end`), then falls, swings and lies down. `wind` metres a second.
    void step(const WireRopeRules& rules, float seconds, WirePoint top, WirePoint end, WirePoint wind, const Ground& ground);

    const std::vector<WirePoint>& points() const { return at_; }
    float length() const { return piece_ * static_cast<float>(at_.size() > 1 ? at_.size() - 1 : 0); }
    // It has lain still for a while: no need to step it until something changes.
    bool still() const { return still_ > 1.0f; }
    void wake() { still_ = 0.0f; }

private:
    void small(const WireRopeRules& rules, float dt, const WirePoint& wind, const Ground& ground);

    std::vector<WirePoint> at_;
    std::vector<WirePoint> was_;
    float piece_ = 0.5f;
    float left_ = 0.0f;   // time not stepped yet
    float still_ = 0.0f;  // seconds without moving
    bool endHeld_ = false;
};

}  // namespace colony
