#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"

#include <cstdint>
#include <string>
#include <vector>

// How small things are held that go to the face: smoked, drunk, sniffed, swallowed, or pushed into an arm
// (docs/design/smoking.md). By the kind of thing and the bones of the hand alone, nothing set per clip or per body: between the
// fingers, by the bowl, round the bottle, and the nearer it comes to its goal the more it points there. Centimetres, Unreal's or
// any other axes, as long as `up` is given in them.
namespace colony::holds {

using arm::V3;

enum class Hold : uint8_t { None, Pinch, Pipe, Bottle, Cup, Needle, Straw, Pill, Hose, Upright, Tray, Fist, Hang, Palm, Staff, Between, Sheet, Head, Shoulders, Flute };
COLONY_API Hold holdFrom(const std::string& name);

// Where the thing goes.
enum class Goal : uint8_t { Lips, Nose, Arm };
COLONY_API Goal goalFrom(const std::string& name);

// A hand as it is drawn.
struct Hand {
    V3 wrist;
    V3 index1, index2, index3;   // the index finger's joints, from the knuckle out
    V3 middle1, middle2;
    V3 pinky1;
    V3 thumb3;
    bool right = true;
    double size = 1.0;           // the body against 1.80 m
};

// What it is brought to.
struct Face {
    V3 goal;    // between the lips, under the nose, or on the skin of the arm
    V3 ahead;   // the way the face looks; for an arm: out of its skin
    V3 up{0.0, 0.0, 1.0};  // straight up in the world
};

// Where the thing lies: its origin, and its x and z axes.
struct Placed {
    V3 at;
    V3 x{1.0, 0.0, 0.0};
    V3 z{0.0, 0.0, 1.0};
    V3 point(const V3& local) const;  // a point of the thing, in the world
};

// `thick`: half as wide as the thing is where the hand goes round it, cm. `near`: 0 away from the face, 1 at it.
COLONY_API Placed place(Hold hold, const Hand& hand, const Face& face, double thick, double near);

// The rest of a body that carries something: what is not held by one hand goes by this.
struct Bearer {
    Hand right;
    Hand left;
    V3 head;       // the top of the skull
    V3 shoulderR;  // on top of each shoulder
    V3 shoulderL;
    V3 hipR;       // where the belt is, at each side
    V3 hipL;
    V3 ahead{1.0, 0.0, 0.0};
    V3 up{0.0, 0.0, 1.0};
    double size = 1.0;
    bool mouth = false;  // whether the next two are known
    V3 lips;             // between the lips
    V3 face;             // the way the face looks
};
// A thing held in one hand away from the face (Fist, Hang, Palm, Staff) or by both, on the head or across the shoulders.
COLONY_API Placed bear(Hold hold, const Bearer& body, bool right, double thick);

// The goals, worked out from the lips and the other arm.
COLONY_API Face under(const Face& lips, double size);                                              // the nostril over those lips
COLONY_API Face crook(const V3& elbow, const V3& wrist, const V3& from, double girth, double size);  // the crook of an arm, on the side `from` is on

// A hose from one thing to another as it hangs: `links` points from `from` to `to`, leaving the one along `out`, coming into the other
// along `in`, `length` long where there is slack, straight where there is none, never under `floor` (its height along `up`).
COLONY_API std::vector<V3> hose(const V3& from, const V3& out, const V3& to, const V3& in, double length, double floor, int links);

}  // namespace colony::holds
