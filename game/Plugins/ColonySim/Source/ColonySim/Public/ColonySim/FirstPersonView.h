#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"
#include "ColonySim/GunRecoil.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace colony {
class DefDatabase;
}

namespace colony::fp {

// The first person view's own gun holds (docs/design/first-person.md; sneed 2026-12-27: "astra needs to make a new position
// for first person, that's independent of 3rd"). Cosmetic only, never sim state. It lives in the sim plugin so that it builds
// without Unreal: the game and the cloud preview (tools/first_person) draw exactly the same pose from the same numbers
// (data/defs/FirstPerson).
//
// The gun is placed for the player's eye first; then both hands close on it. Three frames, all x ahead, y right, z up, cm:
//   view   the eye's: origin in the eye, turned with the look
//   gun    the gun's own (assets/guns.json): x out of the muzzle, the origin where the holding palm is
//   rest   the body standing in its rest pose, from the point between its feet

using arm::V3;

// A turn, as where it takes the three axes.
struct Mat {
    V3 x{1.0, 0.0, 0.0};
    V3 y{0.0, 1.0, 0.0};
    V3 z{0.0, 0.0, 1.0};
};

COLONY_API V3 apply(const Mat& m, const V3& v);
COLONY_API V3 unapply(const Mat& m, const V3& v);  // by the turn the other way
COLONY_API Mat mul(const Mat& a, const Mat& b);     // b first, then a
COLONY_API Mat inverse(const Mat& m);
// Degrees: pitch up, yaw to the right, roll to the right (as Unreal's rotators).
COLONY_API Mat turnOf(const V3& pitchYawRoll);
// About a unit axis (as arm::rotate).
COLONY_API Mat axisTurn(const V3& axis, double degrees);
// The turn that takes the frame (along a, towards b) to (along c, towards d).
COLONY_API Mat between(const V3& a, const V3& b, const V3& c, const V3& d);
COLONY_API Mat blend(const Mat& a, const Mat& b, double share);

struct Place {
    V3 at;
    Mat turn;
};
COLONY_API Place operator*(const Place& outer, const Place& inner);  // inner given in outer's frame
COLONY_API Place inverse(const Place& p);
COLONY_API Place blend(const Place& a, const Place& b, double share);

// How the fingers are bent: degrees at each joint of the index, middle, ring and little finger (0 straight, + towards the
// palm), how far each leans aside at its knuckle (+ to the thumb's side), and the thumb's joints (bend, aside).
struct HandShape {
    double bend[4][3] = {};
    double aside[4] = {};
    double thumb[3][2] = {};
    double size = 1.0;  // the hand it was closed with (1: the 1.80 m man's)
    V3 move;            // ...and how far that hand's palm lies from the spot's own place
};

// A hand on something: where the middle of its palm is and which way its fingers and its palm point.
struct HandSpot {
    V3 at;       // cm from the point it belongs to
    V3 fingers{1.0, 0.0, 0.0};
    V3 palm{0.0, -1.0, 0.0};
    std::string shape;
    double swing = 0.0;  // degrees the elbow is swung out from where it hangs by itself
};

// Where the gun has moved to from its hip place, at a moment of a reload: `step` counts the reload's steps (2.5: half way
// through the third).
struct GunKey {
    double step = 0.0;
    V3 at;
    V3 turn;
};

// One step of a reload as the hands see it.
struct ReloadStep {
    std::string hand;  // "grip", "away" or a marked point of the gun
    double seconds = 0.1;
    bool moves = false;  // it follows a clip: the hand is there at once
    int source = 0;      // which step of the written plan this is (a repeated one is written once)
    bool bolt = false;   // the holding hand works the bolt
};

// One gun's first person hold.
struct GunHold {
    std::string name;
    V3 hipAt{30.0, 12.0, -17.0};  // the palm of the holding hand, view frame
    V3 hipTurn;
    bool ownSight = false;  // `sight` is this gun's line of sight, not the one of guns.json
    V3 sight;
    double eyeBack = 0.0;  // aimed: cm the eye is behind the gun's sight point
    V3 dot;                // the lit dot in its glass, red green blue 0 to 1 (none: 0 0 0)
    double scopeFov = 0.0; // a magnified scope: degrees across seen through it in first person (0: none of its own)
    double zoom = 1.0;     // how much of the usual narrowing of the view aiming brings (a bow: little, to see who comes)
    bool aims = true;      // false: no sights to look along (a minigun): it only comes up a little, `aimAt`, `aimTurn`
    V3 aimAt;              // from the hip place, for a gun with no sights
    V3 aimTurn;
    V3 sprintAt;  // from the hip place
    V3 sprintTurn;
    double weight = 1.0;  // how much it lags behind the look and how slowly it settles (1 a rifle)
    double rise = 1.0;    // degrees the muzzle lifts, cm it comes back, degrees it turns aside, for one kick
    double back = 1.0;
    double aside = 0.5;
    double shake = 1.0;     // the small tremble of held fire
    double aimKick = 0.45;  // share of the kick left when aimed
    bool oneHand = false;
    HandSpot main;
    HandSpot off;
    HandSpot pouch;  // `at` in the view frame
    std::map<std::string, HandSpot> points;
    std::map<std::string, std::vector<HandShape>> shapes;  // each closed on the real gun by several sizes of hand, small to huge
    std::vector<GunKey> keys[3];  // tactical, empty, cycle
    // A gun with no moving parts of its own: where the off hand goes in a reload, and the marks it goes to (gun frame).
    std::vector<ReloadStep> steps;
    std::map<std::string, V3> marks;
    // A bow: the left hand holds it, the right one draws the string this many cm (0: no bow).
    double draw = 0.0;
};

// The hold of a gun: the FirstPerson def of its own name, else the one its reload family or hold style names (`for`), else
// FP_Rifle. False only without FirstPerson defs.
COLONY_API bool gunHoldFor(const DefDatabase& defs, const std::string& gun, const std::string& family, bool twoHanded, GunHold& out);

// The arms of one body in its rest pose (rest frame). Sides: 0 left, 1 right.
struct Rest {
    V3 neck;
    V3 clavicle[2], shoulder[2], elbow[2], wrist[2];
    V3 finger[2][4][4];  // index, middle, ring, little: three joints and the tip
    V3 thumb[2][4];
    double size = 1.0;  // times the 1.80 m man
};

// How big a hand is, wrist to the middle finger's tip: 1 the 1.80 m man's.
COLONY_API double handSize(const Rest& rest, int side);
// How a hand of that size is bent on a spot, and where its palm goes: between the two sizes next to it.
COLONY_API HandShape shapeFor(const GunHold& hold, const std::string& name, double size);

// What the off hand is doing in a reload: the steps, and how far it is.
struct ReloadNow {
    int plan = -1;  // -1 none, 0 tactical, 1 empty, 2 cycle
    const std::vector<ReloadStep>* steps = nullptr;
    int step = 0;
    double share = 0.0;
    V3 handAt;  // the off hand's point now (gun frame), and the bolt's
    V3 boltAt;
};

struct Input {
    double seconds = 1.0 / 60.0;
    double aim = 0.0;                    // 0 at the hip .. 1 aimed
    double yawRate = 0.0, pitchRate = 0.0;  // the look, degrees a second (+ right, + up)
    double pitch = 0.0;                  // where it looks, degrees up
    double speed = 0.0;                  // metres a second on the ground
    double strafe = 0.0;                 // -1 .. 1 to the right
    bool sprint = false;
    double fall = 0.0;                   // metres a second downwards (in the air), 0 on the ground
    double landed = 0.0;                 // how hard it landed this frame, metres a second
    double drawn = 1.0;                  // 0 away .. 1 up
    double room = 1000.0;                // cm free ahead of the eye
    double motion = 1.0;                 // the player's own setting: 0 still .. 1 as made
    int shots = 0;                       // fired since the last frame
    double kick = 1.0;                   // this gun's kick (1: the hardest)
    std::uint32_t seed = 1;
    V3 grip;    // gun frame
    V3 offAt;   // the off hand's own grip
    V3 sight;   // where the eye goes when aimed
    V3 muzzle{60.0, 0.0, 5.0};
    V3 stock{-30.0, 0.0, 0.0};
    double pull = 0.0;  // a bow's string, 0 at rest .. 1 full
    ReloadNow reload;
};

// What moves on from frame to frame.
struct State {
    GunRecoilState recoil;
    V3 lag, lagSpeed;    // degrees behind the look: pitch, yaw, roll
    double sink = 0.0, sinkSpeed = 0.0;  // the landing's spring, cm
    double stride = 0.0;                 // the walk's phase
    double going = 0.0;                  // 0 standing .. 1 running, eased
    double strafe = 0.0;
    double sprint = 0.0;
    double wall = 0.0;
    double breath = 0.0;
    double reloading = 0.0;
    V3 keyAt, keyTurn;  // the reload's own movement, smoothed
    V3 keyAtSpeed, keyTurnSpeed;
    double swivel[2] = {0.0, 0.0};
    // Where a reload left the off hand (gun frame) and how it was bent: from there it comes back to its grip (1 .. 0).
    Place offLeft;
    HandShape offLeftShape;
    double offBack = 0.0;
    bool started = false;
};

struct Arm {
    Mat clavicle, upper, lower, hand;  // turns from the rest pose, view frame
    Mat finger[4][3], thumb[3];
    V3 shoulder, elbow, wrist;
    double shortBy = 0.0;  // cm the hand stayed short of its place
    double bent = 0.0;     // degrees the wrist was asked past its range
};

struct Drawn {
    Place gun;        // in the view
    Mat chest;        // turn from the rest pose
    V3 neck;          // in the view
    Arm arm[2];
    double offOn = 1.0;      // the off hand on the gun: 1, at the pouch: 0
    Place offInGun;          // the off hand (palm, fingers x, palm out z) in the gun's frame
    Place offSpotInGun;      // ...and where it takes hold there (what it carries keeps its place in the hand)
    double recoilRise = 0.0;
    double wall = 0.0;
};

// Where the gun is and both arms on it, for this frame.
COLONY_API void step(const GunHold& hold, const Rest& rest, const Input& in, State& state, Drawn& out);

}  // namespace colony::fp
