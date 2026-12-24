#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/LegGait.h"

namespace colony {

// Two feet that carry the body stay where they are put, under any whole-body clip (docs/design/melee-feet.md). The sim
// moves a fighter further, less far or another way than its clip walks: the step into a blow, the push of one taken, a
// foe or a wall in the way, one clip fading into another. Drawn as they are, the feet then slide. This rule holds each
// foot that is down where it came down, and when the body has gone on from it the foot takes a real step after it: lifted,
// swung and set down, one foot at a time, the leading one first. The hips sink a little over a long stride.
// A foot the clip itself lifts is the clip's; what it was off by fades as it swings.
//
// Cosmetic: the sim never reads it. Unreal (PawnAnimInstance) and the films (tools/melee) both call this same code. Any
// length unit, z up; `size` is the leg's length in it. No randomness, no clock of its own.

struct FootPlantRules {
    // Shares of the leg's length (0.9 m for a 1.80 m man).
    float contactShare = 0.035f;   // an ankle or ball this close above the lowest it has been is down
    float riseShare = 0.022f;      // ... that lowest creeps up this much a second (a clip that stands a little higher)
    float stepShare = 0.15f;       // a held foot this far from where the clip has it steps
    float stepShareFast = 0.05f;   // the same for the first step once the body is carried on at `fastShare` or more
    float fastShare = 0.7f;        // a second
    float leadShare = 0.6f;        // that much of a stride's lag is made up by landing ahead
    float liftShare = 0.075f;      // how high a step lifts, for a step of a third of the leg or longer
    float reachShare = 0.985f;     // the leg never straighter than this
    float dropShare = 0.11f;       // and the hips never sink more than this for it
    float dropRate = 14.0f;        // how fast they do, per second
    float strideSeconds = 0.23f;   // a step's length in time
    float strideLeast = 0.15f;     // and at the fastest
    float releaseSeconds = 0.16f;  // a foot the clip lifts comes back to the clip's place over this
    float dragShare = 0.55f;       // a held foot further off than this is dragged: nothing else is left
};

struct FootPlantIn {
    LegVec ankle[2], ball[2];      // where the clip has them now (world)
    LegVec hip[2];
    float leg[2] = {0.9f, 0.9f};   // thigh and shin together
    float size = 0.9f;
};

class COLONY_API FootPlant {
public:
    // Takes hold: `shown` is where the ankles were drawn last (no jump), or null for where the clip has them.
    void begin(const FootPlantIn& in, const LegVec* shown);
    // One frame. `on` false: lets go; true once nothing is left of it, and then it need not be called again.
    void step(const FootPlantIn& in, float dt, bool on);
    void forget() { active_ = false; }
    bool active() const { return active_; }
    // Where each ankle goes (world), and how far the hips sink.
    const LegVec& ankle(int side) const { return foot_[side].shown; }
    float drop() const { return drop_; }
    // Whether the foot is held to the ground now, and steps taken so far.
    bool held(int side) const { return foot_[side].mode == Mode::Held; }
    bool stepping(int side) const { return foot_[side].mode == Mode::Step; }
    int steps() const { return steps_; }
    FootPlantRules rules;

private:
    enum class Mode { Clip, Held, Step };
    struct Foot {
        Mode mode = Mode::Clip;
        LegVec shown, was, plant, from, gap, gapSpeed, speed;
        LegVec lastBall;
        float low = 0.0f, lowBall = 0.0f;
        float t = 0.0f, seconds = 0.2f, lift = 0.0f;
        float fade = 0.0f;         // of the gap, 1 to 0
    };
    void release(Foot& f, const LegVec& want);
    Foot foot_[2];
    bool active_ = false;
    float drop_ = 0.0f;
    int steps_ = 0;
};

}  // namespace colony
