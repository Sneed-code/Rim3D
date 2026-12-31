#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Flight.h"

#include <array>
#include <cstdint>
#include <memory>

namespace colony {

class DefDatabase;
class Map;

// How a flyer with a person's body and wings on its back is drawn in the air (docs/design/flight.md "The pose"): every bone
// worked out by rule from how it flies (its speed, slope, bank and beat), with real motion capture laid over it for a kick or
// a blow. Cosmetic: the sim never reads it. Plain C++, so the game, the preview films and any other engine use the same.
//
// All places are in metres and all turns are away from how the body stands at rest (the creator's rig: arms half down), in
// the body's own frame: x to its left, y behind it, z up. The body faces -y.

enum class PoseBone : uint8_t {
    Pelvis, Spine1, Spine2, Spine3, Neck, Head,
    ClavicleL, UpperArmL, LowerArmL, HandL, ThighL, CalfL, FootL, BallL,
    ClavicleR, UpperArmR, LowerArmR, HandR, ThighR, CalfR, FootR, BallR,
};
inline constexpr int kPoseBones = 22;
// The rig's name for a bone ("thigh_l").
COLONY_API const char* poseBoneName(int bone);
// The bone it hangs from, -1 for the pelvis.
COLONY_API int poseBoneParent(int bone);

struct PoseVec {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// A turn (a unit quaternion).
struct COLONY_API PoseTurn {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    PoseTurn operator*(const PoseTurn& o) const;  // o first, then this
    PoseTurn back() const { return PoseTurn{-x, -y, -z, w}; }
    PoseVec turn(const PoseVec& v) const;
};

// What a wing is made of. Feathers: tools/harpy/wings.py. Leather: tools/serpentrix/leather.py, a skin between four long
// fingers, on the same bones: guides 1, 3, 5 and 7 are the fingers, 0, 2, 4 and 6 the skin before and between them.
enum class WingKind : uint8_t { Feather, Leather };

// One wing: three arm bones, eight feather guides, and the outer half of each guide (tools/harpy/wings.py BONES).
inline constexpr int kWingBones = 19;
// The wing mesh's name for one, without its side ("quill_0").
COLONY_API const char* wingBoneName(int bone);
struct WingPose {
    std::array<PoseVec, kWingBones> at{};     // from the wing's root on the back
    std::array<PoseTurn, kWingBones> turn{};  // the bone's own axes: x across it, y along it, z its upper side
    std::array<float, kWingBones> drawn{};    // how much of the bone's length is drawn in (0 none): feathers slid under each other (packWing)
    std::array<float, kWingBones> thin{};     // how much thinner the bone is all round (0 none): the plumage lies down on a drawn-in arm
};

// How a wing on the ground is folded, part by part: 0 folded behind the back, 1 pulled in tight, below 0 a little open (-1 half
// spread). The parts needn't go together (WingRest, RestPose.h).
struct WingFold {
    std::array<float, 3> arm{};
    std::array<float, 8> guide{};
};
// What a folded wing does to fit where its owner sits or lies; as it stands here nothing.
struct WingPack {
    float length = 1.0f;  // of the feathers (or fingers), the rest slid in under the arm
    std::array<float, 8> slid{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};  // how far each guide has got with that
    float squash = 0.80f;  // how much of it the outer half does by sliding up under the inner one, whole; the rest is drawn shorter
    float elbow = 1.0f;   // how far the elbow stands off the back, times itself
    float thin = 0.0f;    // how much thinner the drawn-in arm is
    float flat = 1.0f;    // how far it stands off the back, times itself
    float across = 1.0f;  // how far to the side, the same way
    float rise = 1.0f;    // how far the arm stands up over the shoulder, the same way: its bones slide into each other
};

// A bird's foot: which toe, in the order of tools/harpy/legs.py.
enum class PoseToe : uint8_t { Middle, Inner, Outer, Hind };
inline constexpr int kPoseToes = 4;
// How far each toe is shut: -1 bent back and spread, 0 flat on the ground, 1 closed.
using ToePose = std::array<float, kPoseToes>;

// What the fluid flight (FlightFlow) adds to the soft one for this moment. As it stands here it adds nothing.
struct FlightSwing {
    bool on = false;
    std::array<float, 2> reach{1.0f, 1.0f};  // how big this stroke is, left and right, times the ordinary one
    float behind = 1.0f;                     // how far the tips are behind the shoulder in it, the same way
    std::array<float, 2> tip{};              // radians the tips are still held back (up is positive) by a turn or a climb
    float bank = 0.0f;                       // the turn the hanging hips and legs have got to
    float legs = 0.0f;                       // radians the legs are still held back behind a change of the body's slope
    // 0 to 1, how much of each it is now: bent to leap, the push off the ground, wings and legs reaching for a landing, the
    // knees giving as the feet take the weight, and upright on both feet.
    float crouch = 0.0f;
    float thrust = 0.0f;
    float landing = 0.0f;
    float touch = 0.0f;
    float stand = 0.0f;
    float upright = 0.0f;                    // 0 to 1: a shaft in its hand stood up before the arm, clear of the wings that fold
    float above = 0.0f;                      // metres it is still shown over where the sim has it: it lets itself down the last bit
    float bob = 0.0f;                        // metres the whole body is thrown up by a weight it lets go, or pulled down by one it takes
    float knocked = 0.0f;                    // radians a hit has thrown it over to its left
    // The feet near the ground, left and right: how far each heel hangs or stands over the toes (radians), what its toes do,
    // and 0 to 1 how much both feet keep to their places on the ground.
    std::array<float, 2> heel{};
    std::array<ToePose, 2> toe{};
    bool toes = false;                       // `toe` counts: it leaves the ground, comes down or stands
    float plant = 0.0f;
    // A person's feet (FlightPoseIn::human): 0 to 1 how far the toes have lain down under the raised heel, and metres each foot
    // is still over the ground when the other already stands.
    std::array<float, 2> lain{1.0f, 1.0f};
    std::array<float, 2> late{};
    // The whole body takes part in a leap and a landing (flight.md "The whole body leaps and lands"). For each arm, left and
    // right, about 0 to 1 and a little over as it swings past: thrown back, thrown forward and up, held out aside for balance;
    // and radians its hand drags behind the arm.
    std::array<float, 2> back{};
    std::array<float, 2> fore{};
    std::array<float, 2> aside{};
    std::array<float, 2> drag{};
    float bow = 0.0f;                        // radians the chest is rounded forward over the hips (negative: arched back)
    float twist = 0.0f;                      // radians the chest is turned to the left over the hips
    float tilt = 0.0f;                       // radians the hips are tipped, the left side up, as the first foot takes the weight
    float look = 0.0f;                       // radians the eyes look down (negative: up)...
    float sees = 0.0f;                       // ...and 0 to 1 how much they do, instead of where it flies
};

// The share of taking somebody up at which the hands are under them (FlightPoseIn::holds, armsHold).
inline constexpr float kHoldTouch = 0.18f;
// By the first of these they are eased flat onto their back, by the second they lie in its arms at its chest, and from the third
// one on it stands up with them.
inline constexpr float kHoldFlat = 0.52f;
inline constexpr float kHoldGathered = 0.92f;
inline constexpr float kHoldRises = 0.62f;

// How big a body is: against the rig, and how thick against one of its size.
struct HoldBody {
    float size = 1.0f;
    float girth = 1.0f;
};

struct HoldFrom;  // ArmsHold.h

// What it aims with on the wing (flight.md "Aiming on the wing"): a long gun in both hands, a pistol, or a bow.
enum class FlightAimKind : uint8_t { Long, Pistol, Bow };

struct FlightPoseIn {
    FlightPhase phase = FlightPhase::Fly;
    float seconds = 0.0f;  // in this phase
    float lift = 10.0f;    // metres over what is under it
    float slope = 0.0f;    // radians its path climbs (negative: down)
    float bank = 0.0f;     // radians, right wing down
    float pitch = 0.0f;    // FlightSystem::pitchOf
    float flap = 0.0f;
    float beat = 0.0f;
    float spread = 1.0f;
    // Seconds from the blow of a dive: before it negative, after it positive; -100 when there is none.
    float blow = -100.0f;
    FlightAttack attack = FlightAttack::None;
    float carries = 0.0f;  // 0 to 1: someone hangs from its feet
    // 0 to 1: how far somebody is up from the ground into its arms (ArmsHold.h); 0 for nobody. And how big the two are.
    float holds = 0.0f;
    HoldBody self;
    HoldBody held;
    const HoldFrom* from = nullptr;  // how whom it holds lay before; only read while the pose is made
    float armed = 0.0f;    // 0 to 1: a weapon in its right hand
    // 0 to 1: it aims what it holds, whichever way it flies: at whom, seen from its chest (a unit vector, flightPoseAim).
    float aim = 0.0f;
    PoseVec aimAt{0.0f, -1.0f, 0.0f};
    FlightAimKind aims = FlightAimKind::Long;
    float legs = 1.0f;     // its legs' length, times the rig's
    float shin = 1.0f;     // its shins' length against its thighs', times the rig's
    float heel = 0.0f;     // metres its heels stand off the ground at rest
    float ahead = 0.0f;    // metres its toes then stand further ahead of the ankles
    float toes = 0.0f;     // how far its toes are shut at rest (ToePose)
    // The ground under it, for the fluid flight: which way is up from it, and how far it falls away under the ends of the
    // left and the right foot's toes (metres; negative: rises), which close round an edge or bend up against a step.
    PoseVec ground{0.0f, 0.0f, 1.0f};
    std::array<float, 2> falls{};
    // The soft flight (flight.md "Soft flight"): the beat rolls out along the wing as a wave and the body hangs loose under
    // it. False: the first flight, to the last bit. Whoever draws it soft keeps its own slower beat (softBeat) for `beat`,
    // and `time` for the slow drift of the limbs.
    bool soft = false;
    WingKind wings = WingKind::Feather;
    float tail = 0.0f;   // 0 to 1: it has a heavy tail, and its legs hang lower to leave it room
    bool human = false;  // a person's own feet: one sole that bends at the ball, no bird's toes
    float time = 0.0f;  // seconds, of any clock that runs on
    FlightSwing swing;
};

// The soft flight's beat `seconds` later (0 to 1, like FlightPoseIn::beat): about two thirds of the sim's, whose own is
// what her sounds and her strength go by.
COLONY_API float softBeat(float beat, float flap, float seconds);

struct FlightPose {
    std::array<PoseTurn, kPoseBones> bone{};  // each bone's whole turn (not against its parent)
    PoseVec hips;                             // the pelvis from the point under its feet, metres
    std::array<PoseVec, 2> foot{};            // where the ankles are, the same way (left, right)
    std::array<WingPose, 2> wing{};           // left, right; the right one as if it were a left one, to be mirrored
    std::array<ToePose, 2> toe{};             // left, right
    // While it aims: the way its weapon points (its aim as far as arms and back can bring it), and which way is up for the weapon.
    PoseVec aimWay{0.0f, -1.0f, 0.0f};
    PoseVec aimUp{0.0f, 0.0f, 1.0f};
};

class COLONY_API FlightPoser {
public:
    explicit FlightPoser(const DefDatabase& defs);
    ~FlightPoser();
    FlightPoser(const FlightPoser&) = delete;
    FlightPoser& operator=(const FlightPoser&) = delete;

    void pose(const FlightPoseIn& in, FlightPose& out) const;
    // The wings as they are built: spread flat, for the turn away from it.
    static const WingPose& wingAtRest(WingKind kind = WingKind::Feather);
    // On the ground: folded behind the back (0) to pulled in tight (1).
    static void foldedWing(float tight, WingPose& out, WingKind kind = WingKind::Feather);
    static void foldedWing(const WingFold& fold, WingPose& out, WingKind kind = WingKind::Feather);
    // Fits any folded wing into less room (sneed 2026-12-24: "retract them fully" to sit, sleep and so on).
    static void packWing(const WingPack& pack, WingPose& wing);
    // How far each guide reaches from its root, metres.
    static float guideLength(int guide, WingKind kind = WingKind::Feather);
    // Where a bone's joint is on the rig at rest, metres.
    static PoseVec jointAtRest(int bone);

private:
    struct Take;
    std::unique_ptr<Take> kick_;
    std::unique_ptr<Take> swing_;
};

// The fluid flight (flight.md "Fluid flight"): what one flyer's drawer keeps from moment to moment, so that one kind of flying
// goes over into the next without a corner and what hangs or bends comes after. Each time it is drawn: `follow`, then
// FlightPoser::pose, then `settle`, all with the seconds since the last time. Cosmetic, like the pose.
class COLONY_API FlightFlow {
public:
    // Forgets the last flight; `who` makes its strokes its own.
    void start(uint32_t who);
    bool started() const { return started_; }
    // Turns what the sim shows into the soft flight with this flyer's own beat and swing.
    void follow(FlightPoseIn& in, float seconds);
    // Hit by something, 0 to 1 hard, that pushes it to its left (1) or its right (-1): it reels, misses a stroke and catches itself.
    void hit(float hard, float toLeft);
    // Seconds since its feet took the ground; below 0 in the air.
    float landed() const { return landed_; }
    // Lets the body, the wings and last of all the feathers come after the pose they are bound for.
    void settle(const FlightPoseIn& in, FlightPose& pose, float seconds);

private:
    struct Spring {
        float at = 0.0f;
        float speed = 0.0f;

        void toward(float goal, float quickness, float damping, float seconds);
    };
    float stroke(uint32_t what) const;

    bool started_ = false;
    bool posed_ = false;
    uint32_t who_ = 0;
    uint32_t strokes_ = 0;
    float beat_ = 0.0f;
    float time_ = 0.0f;
    float landed_ = -1.0f;
    float leap_ = 0.0f;      // seconds into a take-off as it is shown
    float height_ = 0.0f;    // metres up as it is shown, near the ground
    float carried_ = 0.0f;
    float winded_ = 0.0f;    // of its strength a hit has cost for the moment
    Spring effort_, bank_, slope_, pitch_, spread_, landing_, bob_, knocked_;
    Spring hangs_, trails_;
    std::array<Spring, 2> tips_;
    std::array<Spring, 2> back_, fore_, aside_;  // the arms in a leap and a landing
    Spring bow_, twist_, tilt_, look_;           // the chest, the hips and the eyes in them
    Spring aim_;            // how far its weapon is up...
    PoseVec aimAt_{0.0f, -1.0f, 0.0f};  // ...and where it has got to on its way to its target
    std::array<Spring, 8> skins_;  // a leather wing's skin: the left's four parts, then the right's
    FlightPose last_;
};

// A tail in the air: which way each part of it points, from the root to the tip, in the pose's own frame (unit vectors). It is
// heavy and loose: it goes over the hips and hangs down behind the legs, under the whole beat of the wings, swims from side to
// side, and balances its owner: thrown against a roll, then lying into the turn, up as the body bends for the leap, down and
// forward to brake. Each part comes after the one before it, the tip last. Whatever it does it keeps under the wings. Any number
// of parts up to kFlightTailLinks. Cosmetic.
inline constexpr int kFlightTailLinks = 12;
class COLONY_API FlightTail {
public:
    void start() { *this = FlightTail{}; }
    // After the pose is settled. `links` parts; `seconds` since the last time.
    void step(const FlightPoseIn& in, const FlightPose& pose, int links, float seconds);
    const PoseVec& way(int link) const { return way_[static_cast<size_t>(link)]; }
    // The same tail as a body: where a place of it is (`along` it, 0 the root to 1 the tip), in the pose's frame, and how thick.
    static float thickness(float along);
    static float linkLength(int link, int links);
    static PoseVec root(const FlightPose& pose);

private:
    bool started_ = false;
    float bank_ = 0.0f;    // the last bank and height, and how fast they change
    float rolls_ = 0.0f;
    float height_ = 0.0f;
    float rises_ = 0.0f;
    float heaved_ = 0.0f;  // the same a moment ago: the difference is the pull the tail feels
    float phase_ = 0.0f;
    std::array<float, kFlightTailLinks> side_{};  // radians each part is out to the left...
    std::array<float, kFlightTailLinks> up_{};    // ...and up, and how fast that changes
    std::array<float, kFlightTailLinks> sideSpeed_{};
    std::array<float, kFlightTailLinks> upSpeed_{};
    std::array<PoseVec, kFlightTailLinks> way_{};
};

// What the sim shows of a flyer, as the pose wants it.
struct ThingView;
COLONY_API FlightPoseIn flightPoseIn(const ThingView& view);
// The same between two steps, `t` of the way from `before` to `now`.
COLONY_API FlightPoseIn flightPoseBetween(const ThingView& before, const ThingView& now, float t);

// It aims at a point that lies (dx, dy, dz) metres from its chest on the map, headed `yaw` (radians, from x toward y).
COLONY_API void flightPoseAim(FlightPoseIn& in, FlightAimKind kind, float dx, float dy, float dz, float yaw);

// How the ground lies under its feet at a place of the map, facing `yaw` (radians, from x toward y): `ground` and `falls`.
COLONY_API void flightPoseGround(const Map& map, float x, float y, int level, float yaw, FlightPoseIn& in);

}  // namespace colony
