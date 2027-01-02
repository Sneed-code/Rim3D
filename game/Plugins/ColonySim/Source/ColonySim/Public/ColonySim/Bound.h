#pragma once

// How cuffs, irons, ropes and chains hold a body (docs/design/captives.md). One rule for every pose, body size and clip: what is chained
// together is never further apart than its chain is long. The clip says where hands and feet would like to be; this pulls them to where
// they can be. So a captive who is hit, falls, kneels or gets up needs no clip of its own, and taking a restraint off is a weight that
// eases to nothing. Only for drawing, plain geometry, any space and unit (`size` is a metre in it, on a body of 1.80 m).

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"
#include "ColonySim/PairFit.h"
#include "ColonySim/WireRope.h"

#include <cstdint>
#include <vector>

namespace colony::bound {

using arm::V3;

// Where the wrists are held.
enum class Wrists : uint8_t {
    Free,
    Front,   // cuffed before the belly
    Behind,  // cuffed or tied behind the back
    Spread,  // each on its own ring of a wall or frame
};
COLONY_API const char* wristsName(Wrists wrists);

// What holds somebody. Sides: 0 left, 1 right.
struct Holds {
    Wrists wrists = Wrists::Free;
    bool ankles = false;   // irons with a chain between them (Spread: each on its own ring)
    bool hogtied = false;  // wrists behind the back, ankles together, and a rope between the two
    bool collar = false;
    bool rope = false;     // tied with rope instead of iron
    bool any() const { return wrists != Wrists::Free || ankles || hogtied || collar; }
    bool operator==(const Holds&) const = default;
};

// Chain lengths, metres on a body of 1.80 m, from joint to joint. Ours: RimWorld draws none of it.
struct Lengths {
    double wrists = 0.17;      // police cuffs: 5 cm of chain and two wrists
    double wristsTied = 0.085; // rope: one against the other
    double ankles = 0.42;      // leg irons: a third of a step
    double anklesTied = 0.10;
    double hogtie = 0.20;      // from the wrists to the ankles
    double ring = 0.16;        // from a wrist to its ring on the wall
    double ringLow = 0.30;     // from an ankle to its one
};

// A body's feet, which pairfit::Body leaves out.
struct Feet {
    V3 ankle[2];
    V3 toe[2];
};

// One wrist or ankle: where it goes, how much of it (0: as the clip has it).
struct Goal {
    double weight = 0.0;
    V3 at;
};

struct Pose {
    Goal wrist[2];
    arm::HandFrame hand[2];
    V3 elbow[2];   // the way each elbow points
    Goal ankle[2];
    V3 knee[2];    // the way each knee points
};

// The rings of a wall or frame somebody is chained to.
struct Rings {
    V3 wrist[2];
    V3 ankle[2];
};

// `body`, `feet`: as the clip alone has them. `weight` 0 .. 1 eases the whole of it in and out. `rings`: only for Spread, else null.
COLONY_API Pose solve(const pairfit::Body& body, const Feet& feet, const Holds& holds, const Rings* rings, const V3& up, double weight,
                      const Lengths& lengths = Lengths{});

// The longest step (metres, ankle to ankle) and the fastest walk (metres a second) an ankle chain leaves a body of this size (a share of
// 1.80 m): the sim walks a shackled body no faster, so the feet never slide to keep up.
COLONY_API double chainStride(double size, const Lengths& lengths = Lengths{});
COLONY_API double chainWalkSpeed(double size, const Lengths& lengths = Lengths{});

// Where a cuff sits: round the forearm or shin, this far up it from the joint, on a limb of `radius`. Its own size follows the limb, so
// one model fits everybody. `along` points up the limb.
struct Cuff {
    V3 at;
    V3 along;
    V3 out;               // where its chain ring is: towards the other cuff
    double scale = 1.0;   // over the model's inner radius
};
COLONY_API Cuff cuffOn(const V3& joint, const V3& upLimb, const V3& towards, double radius, double thick, double modelRadius);

// One link of a chain (or piece of rope) drawn along a line: its middle, the way it lies, and the flat of it. Each is turned a quarter to
// the one before.
struct Link {
    V3 at;
    V3 along;
    V3 flat;
};
// Links `pitch` apart from end to end of `line` (at least one), pressed together or pulled apart by what the line is off a whole number of them.
// `turned`: quarter turns (a chain); false: rope, all one way up.
COLONY_API void linksAlong(const std::vector<V3>& line, double pitch, bool turned, std::vector<Link>& out);

// A chain as WireRope swings it: heavy, and slack in every joint.
COLONY_API WireRopeRules chainRope();

// How a chain or rope this long hangs between two held ends: a plain sagging line, for short ones that need no swing of their own.
COLONY_API void sagLine(const V3& a, const V3& b, double length, const V3& up, int pieces, std::vector<V3>& out);

}  // namespace colony::bound
