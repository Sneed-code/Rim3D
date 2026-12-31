#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"
#include "ColonySim/Unclip.h"

#include <string>
#include <vector>

namespace colony::cast {

// How a body casts (docs/design/abilities.md "The body in it"; sneed 2026-12-24): one rule for every spell there is or will be,
// laid over whatever the body is doing, so that it can stand, walk or run through it.
//
//  1. Motion: from the spell's own numbers (how far it is, whether it is going off) to where the hands and the trunk want to be.
//     Everything follows on springs, so nothing jumps, whenever it is begun, turned, broken off or begun again.
//  2. Rig: lays that on the bones of any body that has a trunk, arms and legs. The feet stay where the animation has them; the
//     hips, back, neck and head share the effort; the arms are solved last, from where the shoulders then are.
//
// Cosmetic: no part of the sim's state. Plain geometry, no Unreal; the cloud's previews and tests run this very code.

using arm::V3;
using unclip::Frame;

enum class Kind { Fire, Storm, Mind, Frost, Knell, Bolt, Maw, Blink, Chain, Rise, Crush, Halt, Shock, Ring, Breath, Roots, Bound, Haul, Scream, Blizzard, Braced, Nova, Shadow, Ward, Cover, Tide };  // Cover: arms up under a hail of blows. Ward: a wall of light held up before them (martial-arts.md "Guard"). Bound and Braced: not cast but suffered, roots round the body and a freezing wind

// Directions here are the body's own: x ahead, y to its right, z up. Lengths are in arm's lengths.
struct Input {
    Kind kind = Kind::Fire;
    bool on = false;          // it is being cast now
    float power = 0.0f;       // how far it is, 0 to 1: the fire's size, how near the lightning is, how firmly the mind holds
    float swing = -1.0f;      // 0 to 1 while it is thrown (the fire's own throw) or blows out of the hands (frost), under 0 otherwise
    float ball = 0.0f;        // the fire's radius
    V3 way{1.0, 0.0, 0.0};    // toward what it is aimed at or holds
    V3 go;                    // how fast what the mind holds moves, m/s
    float heavy = 0.0f;       // its weight, 0 to 1
    bool left = false;        // the mind holds with the left hand,
    bool both = false;        // or both
                              // (knell: `swing` is how far it is from one pulse to the next, `left` the hand the last came out of)
    bool more = false;        // another pulse is still to come
    bool armed = false;       // something in their hands: blinking and being bound leave the arms alone, stopping time gathers with the left one only
    float speed = 0.0f;       // how fast the body itself moves, m/s
};

struct ArmPose {
    float weight = 0.0f;  // 0: the animation's own arm
    V3 hand;              // the wrist from the shoulder
    V3 palm;              // the way the palm faces
    V3 fingers;           // the way the fingers point
    V3 pole;              // the way the elbow goes
    float curl = 0.0f;    // degrees each finger joint closes
};

struct Pose {
    ArmPose arm[2];         // left, right
    float bend = 0.0f;      // degrees the trunk goes forward,
    float twist = 0.0f;     // turns to its right,
    float lean = 0.0f;      // leans to its right
    float nod = 0.0f;       // the face looks this far down from level
    float look = 0.0f;      // and to the right of straight ahead,
    float heed = 0.0f;      // as far as it minds this and not what the animation looks at, 0 to 1
    float raise[2] = {};    // each shoulder up
    float sink = 0.0f;      // how far the knees give, of the leg
    float push = 0.0f;      // how far the hips drive ahead of the feet, of the leg
    float step = 0.0f;      // how far the left foot has stepped ahead, of the leg,
    float lift = 0.0f;      // and how high it is off the ground on its way
    float stepRight = 0.0f;  // the right foot's own step ahead,
    float liftRight = 0.0f;  // and how high it is off the ground: a knee drawn up to stamp
    float heel = 0.0f;      // degrees the right heel comes up as that leg drives
    float reach = 0.0f;     // degrees both shoulders come forward
    float air = 0.0f;       // 0 to 1: the feet have left the ground and the legs hang loose,
    float rise = 0.0f;      // with the body that much higher, of the leg
    V3 orb;                 // the middle of the fire from the right shoulder
    COLONY_API bool any() const;
};

// One body's casting, step by step. Seconds are the sim's own: none pass while it is paused.
class COLONY_API Motion {
public:
    const Pose& step(const Input& in, float seconds);
    const Pose& pose() const { return pose_; }
    bool over() const { return !pose_.any(); }

private:
    struct Spring {
        double at = 0.0, speed = 0.0, to = 0.0;
        double led = 0.0;  // what it follows: `to`, but never there at once, so that no muscle starts with a jerk
        double rate = 9.0;
    };
    enum Channel { Hand = 0, Palm = 3, Fingers = 6, Pole = 9, Weight = 12, Curl, PerArm };
    enum Trunk { Bend = 2 * PerArm, Twist, Lean, Nod, Look, Heed, RaiseL, RaiseR, Sink, Push, Heel, Reach, Air, Rise, Count };
    void aimArm(int side, const V3& hand, const V3& palm, const V3& fingers, const V3& pole, double weight, double curl, double rate);
    void trunk(double bend, double twist, double lean, double nod, double look, double raiseL, double raiseR, double sink, double rate);
    void drive(double push, double heel, double reach, double rate);
    void float_(double air, double rise, double rate);
    void stepOut(double to, double seconds);
    void walkStep(double dt);
    void stampStep(double dt);
    void rest(double rate);
    void fire(const Input& in);
    void storm(const Input& in);
    void mind(const Input& in);
    void frost(const Input& in);
    void knell(const Input& in);
    void bolt(const Input& in);
    void maw(const Input& in);
    void blink(const Input& in);
    void chain(const Input& in);
    void rise(const Input& in);
    void crush(const Input& in);
    void halt(const Input& in);
    void shock(const Input& in);
    void ring(const Input& in);
    void breath(const Input& in);
    void roots(const Input& in);
    void bound(const Input& in);
    void haul(const Input& in);
    void scream(const Input& in);
    void blizzard(const Input& in);
    void tide(const Input& in);
    void braced(const Input& in);
    void nova(const Input& in);
    void shadow(const Input& in);
    void ward(const Input& in);
    void cover(const Input& in);
    V3 noise(double pace, int which) const;

    // A step of the left foot: it leaves, travels and is set down at a set time, so that it never glides over the ground.
    struct Glide {
        double at = 0.0, speed = 0.0, force = 0.0;
        void toward(double to, double left, double dt);  // the smoothest way to be at rest there in that time
    };

    Spring s_[Count];
    Glide ahead_, lift_;
    double stepTo_ = 0.0, stepLong_ = 0.3, stepLeft_ = 0.0;
    // The right foot: drawn up, held, stamped down; or set back where it was.
    enum class Stamp { Down, Up, Fall, Back };
    void stamp(Stamp to, double seconds);
    Glide aheadRight_, liftRight_;
    Stamp stamp_ = Stamp::Down;
    double stampLong_ = 0.3, stampLeft_ = 0.0, stampFrom_ = 0.0;
    Pose pose_;
    Input last_;
    double clock_ = 0.0;
    double since_ = 100.0;  // since it ended
    double for_ = 0.0;      // how long it has been going
    double least_ = 0.0;    // what is left of the last of it: it went off (1), or was broken off (0)
    bool wasOn_ = false;
};

struct FloatPose;  // FloatMotion.h

// The bones, by the names every body of ours has (pelvis, spine_01 .., clavicle_l, upperarm_l, hand_l, thigh_l ..).
class COLONY_API Rig {
public:
    // rest: the reference pose. False when the body has no such bones: it casts without this.
    bool build(const std::vector<std::string>& names, const std::vector<int>& parent, const std::vector<Frame>& rest);
    bool ready() const { return ready_; }
    // ahead, right and up: the body's own, in the bones' space.
    void apply(const Pose& pose, const V3& ahead, const V3& right, const V3& up, std::vector<Frame>& bones) const;
    // Hung in the air by the flight spell (FloatMotion.cpp): before `apply`, so that they can cast up there.
    void hang(const FloatPose& pose, const V3& ahead, const V3& right, const V3& up, std::vector<Frame>& bones) const;
    double armLength(const std::vector<Frame>& bones, int side) const;
    // A kick that finds its height: the leg of that side goes up or down from the hip till its ankle is `high` along `up` from the bones'
    // zero, as far as `share`; the hips and the back tip after it, and the other foot stays where it stands. Before `apply`.
    void kick(int side, double high, double share, const V3& ahead, const V3& right, const V3& up, std::vector<Frame>& bones) const;

private:
    void turn(std::vector<Frame>& bones, int bone, const V3& axis, double degrees) const;
    void between(std::vector<Frame>& bones, int bone, const V3& from, const V3& to) const;
    void move(std::vector<Frame>& bones, int bone, const V3& by) const;
    bool under(int bone, int top) const;
    // The foot at `foot` with its sole as it was, the knee on the side it is.
    void stands(std::vector<Frame>& bones, int side, const V3& foot, const Frame& sole, const V3& ahead) const;
    // The face looks that way (degrees right of `ahead` and down from level) as far as it heeds it, and the head is held level.
    void look(std::vector<Frame>& bones, double yaw, double pitch, double heed, const V3& ahead, const V3& right, const V3& up) const;
    void arms(std::vector<Frame>& bones, const ArmPose (&arm)[2], const V3& ahead, const V3& right, const V3& up) const;

    std::vector<int> parent_;
    std::vector<std::vector<int>> below_;  // a bone and all that hangs on it
    int pelvis_ = -1, neck_ = -1, head_ = -1;
    std::vector<int> spine_;
    int clavicle_[2] = {-1, -1}, upper_[2] = {-1, -1}, lower_[2] = {-1, -1}, hand_[2] = {-1, -1};
    int thigh_[2] = {-1, -1}, calf_[2] = {-1, -1}, foot_[2] = {-1, -1}, ball_[2] = {-1, -1};
    std::vector<int> finger_[2];
    int thumb_[2][3] = {{-1, -1, -1}, {-1, -1, -1}};
    V3 fingers_[2], palm_[2], over_[2];  // in the hand's own space; over: to the thumb's side, across the knuckles
    V3 face_, crown_;          // the way the face looks and the top of the head, in the head's
    bool ready_ = false;
};

}  // namespace colony::cast
