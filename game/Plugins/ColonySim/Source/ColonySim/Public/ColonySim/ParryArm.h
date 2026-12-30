#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"

namespace colony {

// The parry as it is drawn (docs/design/parry.md "How it looks"): on top of whatever either fighter's animation does, the
// defender's weapon is brought up across the blow that comes, the two meet, both give a little, and the arms go back into
// the animation. No clip and no weapon is named: only where both weapons are this frame, so it works for every weapon, body,
// blow and half-finished swing. Plain geometry, no Unreal: the game and the films (tools/melee) both draw through it.
//
// Any space and unit: lengths are measured by the defender's arm.

// The hands on a weapon and the arms behind them.
struct ParryHands {
    arm::V3 wrist, fingers, palm;  // the main hand (ArmPose.h HandFrame)
    bool right = true;             // which hand that is
    bool twoHands = false;
    arm::V3 offWrist, offFingers, offPalm;  // the other hand, when it holds too (or is free: `offFree`)
    bool offFree = false;  // the other hand holds nothing: it goes up before the chest as a guard
    arm::V3 shoulder[2];              // left, right
    double upper = 0.0, lower = 0.0;  // the arm
};

// This frame, from the two animations.
struct ParryArmIn : ParryHands {
    // The defender's weapon: the middle of the main hand's grip, the way it runs to its tip, and how far either way.
    arm::V3 grip, way;
    double above = 0.0;
    double below = 0.0;
    double radius = 0.0;
    arm::V3 waist, chest, head;       // up the body's middle
    arm::V3 up, forward, side;        // the body's own; `side` is its right
    // What comes: from the attacker's hand to the tip of its weapon (its forearm and fist, a paw, a jaw: from where it is
    // held to where it strikes), and the shoulder it swings from.
    arm::V3 foeFrom, foeTo, foeShoulder;
    double foeRadius = 0.0;
    ParryHands foeHands;  // how it holds that weapon (`upper` 0: not known, or a paw: only its shoulder gives)
    arm::V3 foeWaist, foeChest, foeHead;  // its body, when its hands are known: no blade goes through it
};

// A stiff turn about a point, then a move: p -> to + turn(p - from).
struct ParryMove {
    arm::V3 from, to;
    arm::V3 axis{0.0, 0.0, 1.0};
    double degrees = 0.0;
    arm::V3 at(const arm::V3& p) const { return arm::add(to, arm::rotate(arm::sub(p, from), axis, degrees)); }
    arm::V3 turn(const arm::V3& v) const { return arm::rotate(v, axis, degrees); }
};

struct ParryArmOut {
    double weight = 0.0;   // 0: the animation alone
    ParryMove weapon;      // the defender's weapon with the hands on it
    ParryMove foe;         // the attacker's weapon with its hands on it
    double foeWeight = 0.0;
    bool guards = false;   // `guard` moves the free hand (from its wrist), all of it: no blending needed
    ParryMove guard;
    arm::V3 touch;         // where they meet
    double twist = 0.0;    // degrees the defender's chest turns to it, from `forward` towards `side`
    double bow = 0.0;      // degrees it leans into it (towards `forward`)
    double sink = 0.0;     // how far the hips go down
};

class COLONY_API ParryArm {
public:
    // `stepsTo` steps until they meet (-1 none coming), `stepsSince` since they did (-1 not lately): ParryView. `back` steps
    // the arms take to return. `dt` seconds of game time.
    const ParryArmOut& step(const ParryArmIn& in, double dt, double stepsTo, double stepsSince, double back);
    bool active() const { return w_ > 0.0; }
    const ParryArmOut& out() const { return out_; }
    void reset() { *this = ParryArm(); }

private:
    struct Pick {
        arm::V3 way;
        double along = 0.0;  // from the grip to where they touch
        double roll = 0.0;   // degrees about it, on top of the shortest turn from the animation's
        arm::V3 knuckles;    // where that leaves the fist: square to `way`; what is kept once they have met
    };
    Pick choose(const ParryArmIn& in, const arm::V3& touch, const arm::V3& foeWay) const;
    Pick giveWay(const ParryArmIn& in, const arm::V3& touch, double along, const arm::V3& wanted) const;

    ParryArmOut out_;
    double w_ = 0.0;      // the arms', before easing
    double foeW_ = 0.0;
    double jolt_ = 0.0;   // seconds since they met, -1 not yet
    bool met_ = false;
    bool picked_ = false;
    Pick pick_;
    bool gave_ = false;  // the same for the attacker's weapon, which turns so far that its own wrists can follow
    Pick give_;
    bool held_ = false;    // where they met, from between the shoulders along forward, side and up, and how far along the attacker's weapon
    arm::V3 heldAt_;
    double heldShare_ = 0.0;
};

}  // namespace colony
