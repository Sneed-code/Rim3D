#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/FlightPose.h"
#include "ColonySim/Unclip.h"

#include <array>
#include <cstdint>
#include <vector>

namespace colony {

class DefDatabase;
class Map;
struct CellPos;

// Wings and tails out of the way (docs/design/wings-tails-rest.md; sneed 2026-12-24: wings "retract fully ... for sleeping,
// sitting" and in doorways and open "gracefully, fluidly" for anything else; tails hang down off the side of the
// seat).
//
// One rule each for every winged and every tailed body there is or will be. Neither knows a race, a clip or a chair: a wing is
// told how much room there is, a tail finds the seat, the bed and its owner's own legs by measure. Cosmetic: the sim never
// reads any of it. Plain C++, so the game and the preview films move alike. Metres, seconds, and the body's own frame of
// FlightPose.h: x to its left, y behind it, z up.

struct COLONY_API RestPoseRules {
    // Wings
    float openSeconds = 0.95f;
    float closeSeconds = 1.15f;
    float openFlare = 0.16f;      // how far past folded the feathers swing out before they settle (of half spread)
    float shortest = 0.30f;       // the feathers slide in under each other no further than this share of their length
    float clearM = 0.035f;        // their ends stay this far off the seat and the floor
    float narrowM = 1.30f;        // a way no wider than this has the wings pulled in
    float narrowAgainM = 1.55f;   // and one this wide lets them out again
    float crowdM = 0.75f;         // the same for how near the next person is
    float backFlat = 0.80f;       // how far a packed wing stands off the back, of a tight one
    float backFlattest = 0.55f;   // with a chair's back behind it
    float packedRise = 0.52f;     // how far its wrist stands over the shoulder, of a tight one
    float packedAcross = 0.80f;   // and how wide it is
    float lieAcross = 0.66f;      // how wide it is on somebody lying down
    float lieLength = 0.62f;      // and how much of its feathers shows: down to the hips
    float wingForwardM = 0.085f;   // somebody with wings sits this much further forward before a chair's back
    float squash = 0.80f;         // of a feather's getting shorter, the share done by its outer half sliding under the inner one
    float tightElbow = 0.70f;     // how far the elbow stands off the back, pulled in tight...
    float packedElbow = 0.25f;    // ...and packed
    float packedThin = 0.50f;     // how much thinner the packed arm is at its root
    float squatSwing = 0.40f;     // radians the lower ends are held out behind somebody who squats
    // Tails
    float thinM = 0.034f;         // a tail with a root up to this thick (half across) bows closely round somebody on the ground...
    float thickM = 0.058f;        // ...and one this thick more widely
    float furGives = 0.65f;       // how much of its fur gives way against a surface
    float tailSeconds = 0.75f;    // to lie down, and to come up again
    float rootSpeed = 10.0f;      // how quickly the root follows (radians a second), and the tip after it
    float tipSpeed = 5.0f;
    float tipFlickM = 0.035f;     // the end of it is never quite still while its owner is awake
    float tipFlickHz = 0.28f;
    float seatForwardM = 0.09f;   // the most somebody sits forward to leave a thick tail room before a chair's back

    // Walking and standing
    float hang = 1.0f;            // how much of the tail's own hanging shape there is (0: held out as the model has it)
    float stepSway = 24.0f;       // degrees its end swings out with each step
    float layBend = 0.34f;        // metres: the curve in which a thick one comes down to the ground and lies along it
    float dragSeconds = 1.6f;     // how long what lies there takes to slide back behind its owner
    float weight = 1.0f;          // how much heavier a thick tail (thickM) swings than a thin one
    float runLift = 0.62f;        // how much of the hanging a full run takes away: it streams out behind

    // data/defs/Rules/RestPose.json; what isn't there keeps the numbers above.
    static RestPoseRules read(const DefDatabase& defs);
};

// ---- Wings

// How much room a wing has, this frame.
struct WingRoom {
    bool packs = false;         // its owner sits, lies, rides, carries somebody or is carried: folded away altogether
    bool lies = false;          // lying down: nothing under the wing's lower end, little beside it
    bool squats = false;        // squatting low with nothing behind: the ends go out behind instead of into the ground
    float below = 9.0f;         // from the wing's root down to the seat or the floor, the way the wing hangs
    bool backed = false;        // a chair's back (or a wall) right behind
    float wide = 9.0f;          // how wide the way is that its owner is on or about to go through
    float nearest = 9.0f;       // to the next person beside or behind
};

// A wing on the ground between its three states: folded behind the back, pulled in tight, packed. Closing, the hand folds first,
// the arm comes in after it and the feathers slide together last; opening, the arm lifts first and the feathers fan out after it,
// a little too far, and settle.
class COLONY_API WingRest {
public:
    void setKind(WingKind kind) { kind_ = kind; }  // which shapes it folds into: feathers' or leather's
    void start(const WingRoom& room, const RestPoseRules& rules);  // as it should be, at once
    // True while anything moved: the wing needs drawing again.
    bool step(const WingRoom& room, const RestPoseRules& rules, float dt);
    void pose(WingPose& out) const;
    // Off the ground before the wings are out: as much of the packed wing over `wing` (the air's) as is still packed. False: none.
    bool over(WingPose& wing) const;
    float tight() const { return parts_[0].at; }
    float packed() const { return packed_.at; }

private:
    struct Part {
        float at = 0.0f;
        float speed = 0.0f;
    };
    enum class Aim : uint8_t { Loose, Tight, Packed };
    void aimAt(const WingRoom& room, const RestPoseRules& rules);

    static constexpr size_t kParts = 11;  // three of the arm, eight guides
    WingKind kind_ = WingKind::Feather;
    std::array<Part, kParts> parts_{};
    Part packed_;
    Part length_{1.0f, 0.0f};
    Part flat_{1.0f, 0.0f};
    Part across_{1.0f, 0.0f};
    Part rise_{1.0f, 0.0f};
    Part swing_;
    float lengthAim_ = 1.0f;
    float flatAim_ = 1.0f;
    float acrossAim_ = 1.0f;
    float riseAim_ = 1.0f;
    float swingAim_ = 0.0f;
    Aim aim_ = Aim::Loose;
    float squash_ = 0.8f;
    float tightElbow_ = 1.0f;
    float packedElbow_ = 1.0f;
    float packedThin_ = 0.0f;
    float since_ = 100.0f;  // seconds since it last changed its mind
    bool narrow_ = false;
};

// The two wings of somebody down or dead (flight.md "Limp"): nothing holds them any more. Each hangs from the back by its own weight,
// arm, wrist and the outermost and innermost feather (or finger), trails behind in a fall, is flung about as the body rolls, and
// lies down on the ground there is; what is between them follows. Only elbow, wrist and shoulder stop it. Moved in the map's own
// frame turned as FlightPose.h's is (right-handed, z up).
class COLONY_API WingLimp {
public:
    struct Body {
        PoseTurn back;                   // how the chest is turned from standing upright and facing -y
        std::array<PoseVec, 2> root{};   // where the two wings grow, left and right, metres
        PoseVec ground;                  // a point of the ground under it...
        PoseVec up{0.0f, 0.0f, 1.0f};    // ...and which way that faces
        float size = 1.0f;               // of the wings, times the model's
    };
    bool on() const { return on_; }
    // From the wings as they were shown last (left, right; the right one as if it were a left one).
    void start(const Body& body, const std::array<WingPose, 2>& shown, WingKind kind);
    // It gets up, is picked up or carried off: whatever has the wings now takes them over little by little (`over`).
    void leave() { leaves_ = on_; }
    void stop() { on_ = leaves_ = false; }
    // True while anything moved: the wings need drawing again.
    bool step(const Body& body, float dt);
    void pose(std::array<WingPose, 2>& out) const;
    // The same over what the wings would otherwise be, as much of it as is left.
    void over(std::array<WingPose, 2>& wings) const;

private:
    static constexpr size_t kPoints = 5;  // root, elbow, wrist, the end of the outermost guide and of the innermost
    struct Wing {
        std::array<PoseVec, kPoints> at{};
        std::array<PoseVec, kPoints> was{};
    };
    void hold(Wing& wing, size_t side, const PoseVec& root, const PoseTurn& back, const Body& body, bool ends) const;

    void solve(float dt);

    std::array<Wing, 2> wing_{};
    std::array<WingPose, 2> shown_{};
    bool placed_ = false;
    float lain_ = 0.0f;    // seconds since its owner came to rest
    std::array<WingPose, 2> from_{};  // the wings as they were, eased out of
    Body last_;
    WingKind kind_ = WingKind::Feather;
    WingPose slack_;       // the shape its joints are loose about
    float eased_ = 0.0f;   // 0 to 1, out of that
    float still_ = 0.0f;   // seconds it has lain still
    float left_ = 0.0f;    // 0 to 1, how much of them something else has taken over
    bool first_ = true;
    bool on_ = false;
    bool leaves_ = false;
};

// ---- Tails

inline constexpr int kTailBones = 7;
inline constexpr int kTailPoints = kTailBones + 1;  // and its end

// What a tail is like, measured once from the body that wears it.
struct TailShape {
    std::array<float, kTailPoints> core{};  // half across, flesh and scales, at each joint and the end
    std::array<float, kTailPoints> fur{};   // and the fur over it
};

// What somebody sits or lies on, in the body's frame. It stands square to the body.
struct RestSeat {
    enum class Kind : uint8_t { None, Seat, Bed };  // None: the ground
    Kind kind = Kind::None;
    float top = 0.0f;
    float middleX = 0.0f;
    float halfWide = 0.22f;
    float front = -0.22f;  // y
    float back = 0.22f;
    float backTop = 0.0f;   // how high its back goes, 0 without one
    float armTop = 0.0f;    // and its arms
    float armThick = 0.08f;
};

// A piece of furniture seen from above: how high it is, every few centimetres. Filled once from its model, so that any seat there
// is or will be needs no numbers of its own.
class COLONY_API SeatShape {
public:
    // The rectangle it stands in, in the model's own metres (z 0 the floor).
    void start(float lowX, float lowY, float highX, float highY);
    void triangle(const PoseVec& a, const PoseVec& b, const PoseVec& c);
    bool empty() const { return high_.empty(); }
    float heightAt(float x, float y) const;
    // What one lies or stands on there: the middle height round that point (its bedding and folds, not a post or a rail);
    // 0: nothing. And the lowest thing over it (a canopy); 0: open above.
    float lyingAt(float x, float y, float radius) const;
    float roofAt(float x, float y, float radius) const;
    // The seat for somebody who sits at x, y with their back towards `behind` (unit, level), its top this high. In their own
    // axes, from that point: x to their left, y behind them.
    RestSeat seatAt(float x, float y, const PoseVec& behind, float top) const;

private:
    float lowX_ = 0.0f;
    float lowY_ = 0.0f;
    int wide_ = 0;
    int deep_ = 0;
    std::vector<float> high_;
    std::vector<float> lying_;  // the highest below what stands over a bed, and the lowest of that
    std::vector<float> roof_;
};

// How wide the way is (metres) for somebody at x, y who goes along dirX, dirY (unit; 0, 0 standing still): the narrowest of
// where they are and the next metre and a bit. Open ground: 9.
COLONY_API float restWayWide(const Map& map, float x, float y, int level, float dirX, float dirY);

// How high the ground is behind somebody, from their own floor: a few places on a grid, in the frame of their body.
struct COLONY_API TailGround {
    static constexpr size_t kAcross = 5;
    static constexpr size_t kBack = 6;
    static constexpr float kApart = 0.35f;
    static constexpr float kLeft = -0.70f;  // x of the first column...
    static constexpr float kNear = -0.35f;  // ...and y of the first row
    std::array<float, kAcross * kBack> high{};
    float at(float x, float y) const;
};

// A body's posture this frame, as the animation has it.
struct TailBody {
    PoseVec pelvis, chest;             // the pelvis and spine_03 bones
    std::array<PoseVec, 2> hip, knee, ankle;  // left, right
    std::array<PoseVec, kTailPoints> tail{};  // the tail as it is animated: its joints and its end
    float floor = 0.0f;
    TailGround ground;
    // The body in tubes (Unclip.h), and whether the tail grows out of that one; other people's come after with false.
    struct Part {
        unclip::Tube tube;
        bool root = false;
    };
    std::vector<Part> parts;
};

// How somebody on their feet goes, for the tail behind them.
struct TailGait {
    bool hangs = false;  // on their feet: not flying, swimming, climbing, crawling or thrown about
    float speed = 0.0f;  // metres a second
    float wag = 0.0f;    // BodyLife's mood: held higher the more it wags...
    float low = 0.0f;    // ...and lower when afraid
};
// A tail on somebody who stands or walks: it hangs down behind them, sways with their steps, the swing running down it to the end, and
// streams out when they run. What is long enough to reach the ground curves down on to it, lies
// along it and is dragged after them. Goes over the swish of the animation and under TailRest, which takes it from there to a seat.
class COLONY_API TailSway {
public:
    void start(uint32_t seed);
    // One frame: `body.tail` as animated goes in and comes out hanging.
    void step(const TailGait& gait, const TailShape& shape, const RestPoseRules& rules, float dt, TailBody& body);
    bool hanging() const { return weight_ > 0.0f; }
    // Before each step: the frame has moved with its owner. What was at p is now at turn(p) + shift.
    void carry(const PoseTurn& turn, const PoseVec& shift);

private:
    std::array<float, kTailBones> swing_{};
    std::array<float, kTailBones> speed_{};
    std::array<PoseVec, kTailPoints> last_{};  // where it was, in this frame
    std::array<float, kTailBones> givesUp_{};     // radians each part is out of its owner's legs' way
    std::array<float, kTailBones> givesAside_{};
    bool laid_ = false;
    float habit_ = 1.0f;
    float time_ = 0.0f;
    float weight_ = -1.0f;  // not begun
    float own_ = 1.0f;
};
class COLONY_API TailRest {
public:
    void start(uint32_t seed);
    // How somebody's bones look at rest: both thighs level or folded (sitting, squatting), or the trunk lying.
    static bool resting(const TailBody& body);
    // One frame. `rests`: its owner sits or lies. `asleep`: the end of it lies still. `room`: metres free to the left and right.
    // False when the tail is the animation's own again and nothing needs changing; else `out` is where its joints go.
    bool step(const TailBody& body, const TailShape& shape, const RestSeat& seat, bool rests, bool asleep, const std::array<float, 2>& room,
              const RestPoseRules& rules, float dt, std::array<PoseVec, kTailPoints>& out);
    // The frame its places are given in is another one from now on: what was at p is at turn(p) + shift.
    void carry(const PoseTurn& turn, const PoseVec& shift);
    // How each bone turns for that, over the turn the animation gave it, without twisting the tail.
    static void turns(const std::array<PoseVec, kTailPoints>& from, const std::array<PoseVec, kTailPoints>& to, std::array<PoseTurn, kTailBones>& out);
    // Metres its owner sits further forward so that the root of the tail has room before the chair's back.
    static float seatForward(const TailShape& shape, const RestSeat& seat, const RestPoseRules& rules);
    int side() const { return side_; }  // 1 left, -1 right
    float weight() const { return weight_; }

private:
    using Points = std::array<PoseVec, kTailPoints>;
    void guide(const TailBody& body, const TailShape& shape, const RestSeat& seat, const RestPoseRules& rules, bool asleep, Points& out) const;

    std::array<PoseVec, kTailPoints> at_{};
    std::array<PoseVec, kTailPoints> speed_{};
    std::array<PoseVec, kTailPoints> aim_{};
    float weight_ = 0.0f;   // 1 lying where the rule puts it
    float hold_ = 0.0f;     // 1 the rule has the joints, 0 the animation
    float time_ = 0.0f;
    float habit_ = 1.0f;
    int side_ = 1;
    int laid_ = 0;          // frames since it was laid out afresh
    bool chosen_ = false;
};

}  // namespace colony
