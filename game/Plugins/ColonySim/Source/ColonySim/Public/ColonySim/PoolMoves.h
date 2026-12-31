#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Pools.h"

#include <string>
#include <vector>

namespace colony {

// In and out of a pool (docs/design/pools.md "In and out"): sitting down on the edge and slipping in, pulling oneself up over it,
// down and up the ladder. Each is one clip, recorded and laid against the pool the game builds (tools/pools/pool_clips.py, which
// also writes data/defs/PoolMoves). The sim plays them and moves the pawn along; Unreal puts the hands and feet of whatever body it
// draws where this says they belong. tools/pools/check_moves.py is the same rule in Python and tries it on small to huge bodies.

inline constexpr float kPoolMoveLead = 0.5f;     // real seconds a body has to turn round and take hold before the clip runs
inline constexpr float kPoolGrown = 1.17f;       // the recordings' small skeleton times this is an ordinary person
inline constexpr float kPoolClipDeckM = 1.2f;    // where the clips have the edge stones' top, over their own origin
inline constexpr float kPoolStoneM = 0.018f;     // the edge stones' top over the ground (tools/pools/pieces.py TOP)
inline constexpr float kPoolNoseM = 0.035f;      // and how far they stand out over the water (IN)

struct PoolMove {
    SwimStroke stroke = SwimStroke::None;
    std::string clip;
    float seconds = 0.0f;
    bool into = false;       // goes in, else comes out
    bool ladder = false;
    float startOutM = 0.0f;  // where the hips are at its ends, metres out from the edge, below 0 over the water
    float endOutM = 0.0f;
    float from = 0.0f;       // the body goes from the one to the other between these seconds of the clip
    float to = 0.0f;
    float hipsM = 0.0f;      // the hips' height over the clip's origin at its start, in the clip's own small metres
    float every = 0.1f;      // seconds between rows
    std::vector<float> contacts;  // rows of 28: a hand (firmness, wrist, fingers' way, palm's way) twice, a foot (firmness, ankle) twice

    float lasts() const { return kPoolMoveLead + seconds; }
    // Which way the body faces: 1 out over the stones, -1 to the water.
    int faces() const { return stroke == SwimStroke::SitIn ? -1 : 1; }
};

namespace poolmove {

// All in metres, x to the body's left, y behind it, z up, from the edge stones' top: over their nose for the edge, over the wall for
// the ladder.
struct Hand {
    double weight = 0.0;
    arm::V3 wrist;
    arm::V3 fingers;
    arm::V3 palm;
    arm::V3 elbow;  // the side the elbow goes to
};

struct Foot {
    double weight = 0.0;
    arm::V3 ankle;     // for an ankle as high over the sole as an ordinary person's
    double soleM = 0.0;  // that height
};

struct Contacts {
    Hand hand[2];  // 0 left
    Foot foot[2];
    arm::V3 knee;  // the side the knees go to, zero to leave them as the clip has them
};

// Where hands and feet belong `seconds` into the clip. `size`: this body to an ordinary one (1).
COLONY_API Contacts contacts(const PoolMove& move, double seconds, double size);
// Fits one hand to the arm that has to bring it there: it holds only what it can reach, a wrist bends only so far, and where the
// fingers have to dip the heel of the hand comes up instead of the fingers going into the stone.
COLONY_API void settle(const PoolMove& move, Hand& hand, const arm::V3& shoulder, double upperM, double foreM, double size);
// How much higher a body sits for its own seat's thickness (girth: bodyGirth).
COLONY_API double seatRiseM(const PoolMove& move, double girth);
// Half a metre between the rails is not for everybody; the others use the edge.
COLONY_API bool ladderFits(double girth);

}  // namespace poolmove

struct COLONY_API PoolMoveBook {
    std::vector<PoolMove> moves;

    const PoolMove* of(SwimStroke stroke) const;
    static PoolMoveBook read(const DefDatabase& defs);
};

}  // namespace colony
