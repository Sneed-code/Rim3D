#pragma once

#include "ColonySim/Api.h"

#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

namespace colony {

// Feet that stay where they are put (docs/design/insect-motion.md). One solver for a creature with any number of legs: it
// decides when each foot lifts and where it lands, keeps the others planted on the ground while the body moves over them,
// lays the body to the slope its feet stand on, and bends the legs to reach. Cosmetic: the sim never reads it. Unreal
// (ASimAnimalActor) and the preview films (tools/insects) both call this same code.
//
// A model's own clip still plays underneath. The solver takes the joints as the clip has them this frame and only changes
// where the feet are, so in a lunge the body goes forward over feet that hold.
//
// The ground changes the walk (docs/design/insect-motion.md "Rough ground"): how uneven it is under the feet, measured by the
// feet themselves against the creature's own size, makes steps shorter, higher and slower, sends each foot to the best hold
// near where it wanted to go, and now and then a foot slips on a bad one and the body drops over it. A creature whose clip
// already walks well (four-legged animals, machines, people) uses `follow` instead of `step`: its own steps, laid on the ground.
//
// Any length unit, z up, one unit throughout. No randomness, no clock of its own.

struct LegVec {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    friend LegVec operator+(LegVec a, LegVec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend LegVec operator-(LegVec a, LegVec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend LegVec operator*(LegVec a, float s) { return {a.x * s, a.y * s, a.z * s}; }
};

// Where a body is: `at` its origin on the ground, and its own axes in the world (unit length, square to each other).
struct LegFrame {
    LegVec at;
    LegVec forward{1.0f, 0.0f, 0.0f};
    LegVec left{0.0f, 1.0f, 0.0f};
    LegVec up{0.0f, 0.0f, 1.0f};
    LegVec toWorld(LegVec p) const { return at + forward * p.x + left * p.y + up * p.z; }
    COLONY_API LegVec toBody(LegVec w) const;
};

struct LegGaitRules {
    // Shares of the creature's size: the mean way from the middle of its feet to a foot at rest.
    float reachShare = 0.42f;     // a foot this far from its place under the body steps, walking
    float restShare = 0.16f;      // the same, standing about
    float liftShare = 0.20f;      // how high a foot swings
    float swayShare = 0.05f;      // how far the body leans over the feet that carry it
    float dipShare = 0.035f;      // and sinks as feet come down
    float swingMost = 0.26f;      // seconds a step takes, at a slow walk
    float swingLeast = 0.055f;
    float swingOfCycle = 0.42f;   // and no more than this share of the time the body takes over one stride
    float tiltRate = 9.0f;        // how fast the body follows the slope, per second
    float tiltMostDeg = 42.0f;
    // Rough ground. Roughness is 0 on an even floor (level or not) to 1.
    float roughFull = 0.075f;     // feet standing this share of the size off one plane (root mean square) are on the roughest
    float roughSlope = 0.9f;      // and a slope this steep (rise over run) counts the same
    float roughReach = 0.38f;     // steps this much shorter on the roughest
    float roughLift = 1.1f;       // and this much higher
    float roughSlow = 0.45f;      // and each this much slower to come down
    float holdShare = 0.20f;      // how far round its place a foot looks for a better hold
    float slipSlope = 0.42f;      // a hold steeper than this may give way
    float slipShare = 0.10f;      // the way a foot slips
    float footShare = 0.10f;      // how far a foot's toes or claws reach round its tip
    float armShare = 0.10f;       // how thick a striking arm or its claw is, the same way
    float girthShare = 0.06f;     // how thick a leg is by the foot: this much room between its middle and the ground, 1.6 times that higher up
    // A thing that runs faster than anything should (docs/design/party-line.md "How it moves"). All off for everything else.
    float reachFast = 0.0f;       // the reach at `paceFast` and over, growing from `reachShare`: long steps instead of a blur (0: the same at any pace)
    float paceFast = 8.0f;        // sizes a second
    float crouchShare = 0.0f;     // how much lower the body rides at that pace
    float overlapFrom = 2.0f;     // a foot lifts once the one beside it is this far through its step; 1 and over: once it stands
    bool flatFoot = false;        // its feet are hands or paws: they keep their whole lie on the ground while planted (`footFrame`)
    float stretchMost = 0.86f;    // a leg stretched to this share of its length lets go of the ground (`flatFoot` only)
    float roomShare = 0.0f;       // a foot lands at least this far behind the one before it on its side, and before the one behind (0: wherever)
    float footTiltDeg = 0.0f;     // and hang by this much in the middle of a step
    float lookAhead = 0.0f;       // seconds: the body starts to rise for what it is about to run over
    float clearMost = 0.35f;      // how far the belly lifts over what is under it, in sizes
    float surgeRate = 0.0f;       // its weight: a sudden start, stop or turn swings the body, which settles at this rate a second (0: stiff)
    float surgeDamp = 0.55f;      // 1: it comes to rest without swinging past
    float surgePitchDeg = 0.0f;   // nose up for each size a second it speeds up at once, down as it stops
    float leanDeg = 0.0f;         // most it leans into a turn
};

// Sets one rule by the name it has above, as a creature's entry in assets/animal_art.json gives it (`rig.gait`; a yes or no is
// 1 or 0). False: no such rule.
COLONY_API bool setLegRule(LegGaitRules& rules, std::string_view name, float value);

// One leg, front pair first. `rest`: its joints from the hip to the tip of the foot in the body's space, as it stands.
struct LegChain {
    std::vector<LegVec> rest;
    bool leftSide = false;
    int pair = 0;                 // 0 the front pair, counted back
};

struct LegFoot {
    LegVec at;                    // where the foot is now (world)
    LegVec from, to;              // a step under way: from here to there
    float swing = -1.0f;          // 0 to 1 through a step, -1 planted
    float seconds = 0.1f;         // how long this step takes
    bool landed = false;          // came down in this update (for a sound, dust or a footprint)
    LegVec hold;                  // how far from its place it goes for a better hold (world)
    LegVec slide;                 // slipping on a bad hold: this much more to go
    int steps = 0;                // taken so far
    LegVec ahead{1.0f, 0.0f, 0.0f};   // which way the foot points (world, level); kept while it stands
    LegVec aheadFrom, aheadTo;    // over a step
};

class COLONY_API LegGait {
public:
    // The ground under (or over) a place near a foot, along the body's up: the height there. False: none, keep the last.
    using Ground = std::function<bool(LegVec near, LegVec& out)>;

    void init(std::vector<LegChain> legs, const LegGaitRules& rules);
    bool ready() const { return !legs_.empty(); }
    size_t count() const { return legs_.size(); }
    // Puts every foot at its place at once (just spawned, moved by magic).
    void reset(const LegFrame& body, const Ground& ground);

    // `seconds` of game time on. `body`: where the creature is and which way it faces, on the ground, upright.
    // `hold` keeps every foot planted that can reach (a strike). Afterwards `frame()` is where to draw the body.
    void step(float seconds, const LegFrame& body, const Ground& ground, bool hold = false);

    // The same for a creature whose clip does the walking: `clipFeet` are its feet as the clip has them now, in the body's
    // space. Each keeps its own place and height over the ground there, higher where it is rough; the body lies to the ground
    // and rises over what is under it. On an even floor this changes nothing.
    void follow(float seconds, const LegFrame& body, const Ground& ground, const std::vector<LegVec>& clipFeet);

    // Instead of `step`, for one that climbs out of a hole (ClimbOut.h): `share` 0 to 1 of the way there, `stand` where it will stand,
    // `hole` what it comes out of. Holds no memory of its own, but `landed` is told once. At 1 it stands as after `reset`.
    struct Hole {
        LegVec at;                // its middle, on the ground
        float radius = 1.0f;
        float way = 1.0f;         // how far it hangs from where it will stand, level
        float depth = 1.0f;       // and how far below that
        float middle = 0.5f;      // how high over its feet the body turns
    };
    void climb(float share, const LegFrame& stand, const Hole& hole, const Ground& ground);

    // 0 to 1: how rough the ground under it is now, and what is left of its stride (a clip plays that much faster for its pace).
    float roughness() const { return rough_; }
    float stride() const { return 1.0f - rules_.roughReach * rough_; }
    // Feet that gave way so far.
    int slips() const { return slips_; }
    // Whether feet look for a hold and slip: up close only, the rest is cheap.
    void setCareful(bool on) { careful_ = on; }

    // The body's place, laid to the ground and leaning over its feet: draw the model here, then bend the legs.
    const LegFrame& frame() const { return drawn_; }
    const LegFoot& foot(size_t leg) const { return feet_[leg]; }
    // Bends a leg: `joints` (world, hip to foot tip, as the clip has them in the drawn frame) go to reach its foot.
    // The hip stays, lengths stay, and it bends the way the clip had it.
    // With `ground` the leg keeps out of it: the foot lies to the slope it stands on and no part of the leg goes through a hump.
    void bend(size_t leg, std::vector<LegVec>& joints, const Ground* ground = nullptr) const;
    // For `flatFoot`: how the foot lies now, at its place on the ground, laid to the slope while it stands and hanging in a
    // step. The caller puts the foot's own bone there as it lies at rest, then bends the rest of the leg to its ankle.
    LegFrame footFrame(size_t leg, const Ground& ground) const;
    // Bends `joints` (world, hip to ankle) so the last one is at `ankle`: the hip and all lengths stay, it bends the way it did.
    void bendTo(std::vector<LegVec>& joints, LegVec ankle, const Ground* ground = nullptr) const;
    // Keeps a bent leg out of a part of its own body (its neck, from `a` to `b`): turns its joints about the way from hip to
    // ankle, which both stay, as little as leaves `room` between their middles.
    static void turnClear(std::vector<LegVec>& joints, LegVec a, LegVec b, float room);
    // What the fingers or toes of a foot do: 0 as it stands, to 1 gathered in as it leaves the ground, to -1 thrown wide to land.
    float toes(size_t leg) const;
    // How far the body's heading trails behind the way it goes, radians, left positive: its spine bends by it, front first.
    float bow() const { return bow_; }
    // How far its pace makes the body crouch now, in the unit of its joints (`crouchShare`).
    float crouch() const { return crouch_ * size_; }
    // How hard its speed throws the body about now, -1 to 1, ahead positive: a neck or a tail swings the other way.
    float throwAhead() const { return surgeSpeed_.x * -0.25f / (size_ > 0.0f ? size_ : 1.0f); }
    // Keeps any other limb (a striking arm, jaws) over the ground: `joints` from its root to its end, in the world. It swings up
    // about its root first and keeps the shape of its blow, so a claw that would go through the floor skims over it.
    void keepUp(std::vector<LegVec>& joints, const Ground& ground) const;
    float size() const { return size_; }

private:
    Ground overHole(const Ground& ground) const;
    bool mayLift(size_t leg) const;
    void lift(size_t leg, LegVec to, float seconds);
    // How the foot of a bent leg lies on the ground: moves its tip up where its toes would sink, returns the way to the ankle.
    LegVec layFoot(size_t leg, LegVec ankleWay, float ankle, LegVec& tip, const Ground& ground) const;
    LegVec findHold(LegVec at, const LegFrame& now, const Ground& ground) const;
    LegVec findRoom(LegVec at, const LegFrame& now, const Ground& ground) const;
    LegVec keepRoom(size_t leg, LegVec to, const LegFrame& now) const;
    float stepCrest(const LegFoot& f, const LegFrame& now, const Ground& ground) const;
    void swingBody(const LegFrame& now, LegVec moved, float turned, float dt);
    void feelGround(float unevenness, float slope, float dt);
    void layBody(const LegFrame& now, const Ground& ground, const std::vector<LegVec>& stand, const std::vector<bool>& down, float tilt, float dt);

    std::vector<LegChain> legs_;
    std::vector<LegFoot> feet_;
    LegGaitRules rules_;
    LegFrame last_;
    LegFrame drawn_;
    LegVec surge_, surgeSpeed_, wasMoving_;   // the body's swing about its place, in the body's own space
    float bow_ = 0.0f, bowSpeed_ = 0.0f, lean_ = 0.0f, crouch_ = 0.0f, nose_ = 0.0f, noseSpeed_ = 0.0f;
    bool placed_ = false;
    bool climbs_ = false;        // on its way out of `hole_`, over which there is no ground
    Hole hole_;
    float climbed_ = 0.0f;
    float size_ = 1.0f;
    float pitch_ = 0.0f, roll_ = 0.0f, height_ = 0.0f;  // the body's slope (radians) and lift over the origin
    float swayX_ = 0.0f, swayY_ = 0.0f, dip_ = 0.0f, dipSpeed_ = 0.0f;
    LegVec speed_;               // smoothed, per second
    float turn_ = 0.0f;          // radians a second, smoothed
    float rough_ = 0.0f, clear_ = 0.0f;
    int slips_ = 0;
    bool careful_ = true;
};

// Finds the legs of any skeleton by its shape alone (its bones at rest, parents before children, any order of names): a limb
// on one side whose end is by the ground and whose top is well off it. Hip to foot, front pair first, left before right.
struct LegBone {
    int parent = -1;
    LegVec at;                    // at rest in the body's space: x ahead, y left, z up from the ground
};
struct LegFound {
    std::vector<int> bones;
    LegVec tip;                   // where the foot meets the ground
    bool leftSide = false;
    int pair = 0;
};
COLONY_API std::vector<LegFound> findLegs(const std::vector<LegBone>& bones);

}  // namespace colony
