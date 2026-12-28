#pragma once

#include "ColonySim/LegGait.h"

#include <algorithm>
#include <cmath>

namespace colony {

// How far a DRAWN foot slides over the ground, for the tests (smoke `idle`): judged from where the foot is seen, so a rule
// that holds the feet can't vouch for itself. A foot is on the ground while its heel or its ball is within `groundNear` of its
// height on a standing foot, whatever anybody reports about it; `reportedDown` can only add to that, never take away.
//
// What counts is the end that stands stillest among those on the ground: a foot rolls over its ball and turns on its heel.
// A frame longer than `longest` may hold a whole step, up and down again unseen: there only a foot reported down counts,
// and `unseen` says how many such frames there were. Any length unit, z up.
struct FootSlide {
    float groundNear = 1.5f;       // cm: a step's first and last moments pass under it with the foot hardly moving
    float longest = 0.05f;   // seconds
    float ankleStands = 0.0f, ballStands = 0.0f;  // their heights on the standing foot

    float slid = 0.0f;       // since it came down
    int unseen = 0;

    void lift() { has_ = false; slid = 0.0f; }

    // One drawn frame. Returns how far it has slid since it came down.
    float step(const LegVec& ankle, const LegVec& ball, bool reportedDown, float dt) {
        const bool heelLow = ankle.z <= ankleStands + groundNear;
        const bool ballLow = ball.z <= ballStands + groundNear;
        if (has_) {
            const float heelWent = std::hypot(ankle.x - ankle_.x, ankle.y - ankle_.y);
            const float ballWent = std::hypot(ball.x - ball_.x, ball.y - ball_.y);
            const bool held = reportedDown && reported_;
            const bool heelOn = heelLow && heelLow_;
            const bool ballOn = ballLow && ballLow_;
            if (dt > longest && !held) {
                ++unseen;
                slid = 0.0f;
            } else if (heelOn != ballOn) {
                slid += heelOn ? heelWent : ballWent;
            } else if (heelOn || held) {
                slid += std::min(heelWent, ballWent);
            } else {
                slid = 0.0f;
            }
        }
        ankle_ = ankle;
        ball_ = ball;
        heelLow_ = heelLow;
        ballLow_ = ballLow;
        reported_ = reportedDown;
        has_ = true;
        return slid;
    }

private:
    LegVec ankle_, ball_;
    bool heelLow_ = false, ballLow_ = false, reported_ = false, has_ = false;
};

}  // namespace colony
