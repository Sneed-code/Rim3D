#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"
#include "ColonySim/Unclip.h"

namespace colony::pairfit {

// Two people moving together, whatever their sizes (docs/design/pair-motions.md; sneed 2026-12-23: "pawns all vary in shape
// and size ... we need universal rules").
//
// A captured pair fits only two bodies of the size it was captured on. These rules carry it over to any two: a hand that
// touches the other's body does so at a named spot of it ("the right shoulder"), and that spot is looked up on the body as
// it is drawn. The taller one bends to the shorter one, both look each other in the face, and heads don't share one place.
// No rule knows about a clip or a pair of people. When a hand touches what is found from the captured motion by
// tools/mocap/pair_touch.py and stands in the Motions defs.
//
// Plain geometry, no Unreal: any space and unit, `up` given. Only `Follow` remembers the frame before.

using arm::V3;

// Where a hand may rest on another person.
enum class Spot : uint8_t { None, Hand, Forearm, UpperArm, Shoulder, UpperBack, LowerBack, Chest, Belly, Thigh };
inline constexpr int kSpots = 10;
COLONY_API const char* spotName(Spot spot);
COLONY_API Spot spotFrom(const std::string& name);  // None for an unknown one

// A body as it is drawn this moment. Sides: 0 left, 1 right.
struct Body {
    V3 pelvis;
    V3 chest;  // spine_03
    V3 neck;
    V3 head;   // the head joint
    V3 shoulder[2];
    V3 elbow[2];
    V3 wrist[2];
    V3 knuckle[2];  // the middle finger's first joint
    V3 hip[2];
    V3 knee[2];
    V3 front;             // roughly the way it looks (says which side is the front; the joints say exactly where)
    double size = 100.0;  // its height over 1.80 m, times a metre in these units (Unreal: 100 for the 1.80 m man)
    double girth = 0.0;   // -1 thin .. 1 heavy .. 3 giant and obese (bodyGirth)
};

// The surface at a spot of a body, and the way out of the skin there. False for None.
COLONY_API bool spotOn(const Body& body, Spot spot, int side, V3& at, V3& out);

// How far apart two people stand for a motion whose two stand `apart` metres apart at 1.80 m: their mean height's share of
// it, and as much more (or less) as they are heavier (or thinner). Sizes as shares of 1.80 m.
COLONY_API double pairApart(double apart, double leadSize, double partnerSize, double leadGirth, double partnerGirth);

// One hand resting on the other person for a while, seconds into the clip.
struct Touch {
    int by = 0;    // 0 the one who leads, 1 the partner
    int hand = 0;  // 0 left, 1 right
    Spot on = Spot::None;
    int side = 0;  // which of the other's two (a back's or a chest's half too)
    float from = 0.0f;
    float to = 0.0f;
    bool slides = false;  // strokes the back of one who lies: the hand goes where the clip has it, but on the skin
};

// 0 .. 1: how much a touch holds at `time` of a clip `seconds` long (0: it never starts over).
COLONY_API float touchWeight(const Touch& touch, float time, float seconds, bool loop);

// What a hand should do: the wrist's place, and which way the palm and fingers look.
struct HandGoal {
    double weight = 0.0;
    V3 wrist;
    arm::HandFrame frame;
};

struct Fit {
    HandGoal hand[2];
    double lean = 0.0;   // degrees the back bends forward from the waist
    double nod = 0.0;    // degrees the head tips down (up below 0) to meet the other's eyes
    double aside = 0.0;  // degrees the head tips to its own right (left below 0), clear of the other's
};

// The top of an animal under a hand at `over`: the highest of its tubes there, or the nearest side of it when the hand is
// beside it by no more than `beside`. False when it isn't there.
COLONY_API bool topOf(const std::vector<unclip::Tube>& animal, const V3& over, double beside, const V3& up, V3& at, V3& out);

// Hands stroking an animal: they move as captured, but on its back as high as that is (its measured tubes, no-clipping.md).
// For a low one the back bends as far as the arm falls short.
COLONY_API Fit strokeFit(const Body& mine, const std::vector<unclip::Tube>& animal, const std::vector<Touch>& strokes, float time, float seconds, bool loop,
                         const V3& up);

// The trunk and head as tubes an arm goes round instead of through.
inline constexpr int kBodyTubes = 3;
COLONY_API void bodyTubes(const Body& body, arm::Capsule (&tubes)[kBodyTubes]);

// How the body `me` (0 leads, 1 is the partner) bends the clip to the other's. Both bodies as the clip alone puts them,
// drawn at their own sizes. `share` 0 .. 1 fades the whole of it in and out with the motion.
COLONY_API Fit fitPair(const Body& mine, const Body& other, int me, const std::vector<Touch>& touches, float time, float seconds, bool loop,
                       const V3& up, double share = 1.0);

// One person's fit from frame to frame: hands glide to their spots, backs and heads ease over, and an elbow that has found
// its way round the other's body keeps it.
class COLONY_API Follow {
public:
    // Both bodies as drawn the frame before, but `mine` with the arms as the clip has them. `share` 0 lets everything go.
    const Fit& step(const Body& mine, const Body& other, int me, const std::vector<Touch>& touches, float time, float seconds, bool loop, const V3& up,
                    double share, double deltaSeconds);
    // The same for hands on an animal (`strokeFit`).
    const Fit& stroke(const Body& mine, const std::vector<unclip::Tube>& animal, const std::vector<Touch>& strokes, float time, float seconds, bool loop,
                      const V3& up, double deltaSeconds);
    // Nobody to follow any more: lets go of everything as gently.
    const Fit& release(double deltaSeconds);
    const Fit& now() const { return now_; }
    // The way the elbow points for that hand (zero while the hand is free).
    const V3& pole(int hand) const { return pole_[hand]; }
    bool idle() const;
    void reset() { *this = Follow(); }

private:
    void ease(const Fit& want, double deltaSeconds);
    Fit now_;
    V3 offset_[2];  // each wrist's goal, from the other's chest
    V3 pole_[2];
    double swivel_[2] = {0.0, 0.0};
};

// Finds the touches of a captured pair: both bodies, of one size, frame by frame. A hand that stays within a hand's length
// of a spot for half a second rests there. Two who hold each other keep their hands on backs, each hand its own; nobody
// lays a hand on the front of someone standing (only on one who lies down). Used by tools/mocap/pair_touch.py.
COLONY_API std::vector<Touch> findTouches(const std::vector<Body>& lead, const std::vector<Body>& partner, float fps, bool loop, const V3& up);

// How much nearer (metres at 1.80 m) a captured pair should stand so that those who hold each other touch: what the camera
// saw of two bodies one behind the other is never exact. 0 for a pair that doesn't hold.
COLONY_API double closerBy(const std::vector<Body>& lead, const std::vector<Body>& partner, const std::vector<Touch>& touches, float fps,
                           const V3& up);

}  // namespace colony::pairfit
