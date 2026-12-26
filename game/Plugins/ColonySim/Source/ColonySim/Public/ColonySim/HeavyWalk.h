#pragma once

#include "ColonySim/Api.h"

#include <array>
#include <string>
#include <vector>

// The walk of a very heavy four-legged animal, made by rule for any skeleton (docs/design/big-animals.md "The heavy walk"):
// an elephant, a rhinoceros. Its own numbers are those measured on walking elephants: the four feet go one after the other
// (left hind, left fore, right hind, right fore), each is on the ground for 72% of the cycle so two or three always carry it,
// there is no moment in the air, the hind foot comes down in the print the forefoot of its side has just left, the legs swing
// nearly straight, the back hardly rises, and the head and the trunk sway after the feet. Not part of the sim: an editor step
// writes the result as an animation (Rim3DEditor, HeavyWalkCommandlet); it lives here so the cloud can build and test it.

namespace colony {

using WalkVec = std::array<double, 3>;
using WalkTurn = std::array<double, 4>;  // a unit quaternion, x y z w

struct WalkBone {
    std::string name;
    int parent = -1;  // before the bone itself in the list
    WalkVec at{0.0, 0.0, 0.0};        // where it rests, in the model's space
    WalkTurn turn{0.0, 0.0, 0.0, 1.0};  // and how it is turned there
};

struct HeavyWalkRules {
    double froude = 0.09;     // speed squared over gravity times the height of the hip
    double metresPerSecond = 0.0;  // above 0: this speed instead of the one that `froude` gives
    double onGround = 0.72;   // the share of a cycle each foot stands
    double foreAfterHind = 0.25;  // of a cycle: the forefoot of a side after its hind foot
    double lift = 0.075;      // how high a foot is carried, of the hip's height
    double fold = 24.0;       // degrees the middle joints fold at the most while a foot swings
    double bob = 0.006;       // the back's rise and fall, of the hip's height
    double sway = 0.014;      // and its shift to the side that carries it
    double headNod = 1.8;     // degrees
    double headSway = 2.2;
    double trunkSwing = 17.0;  // degrees at the tip, all its bones together
    double tailSwing = 14.0;
    double earFlap = 5.0;
    int frames = 60;          // of one cycle; the first is repeated at the end
};

struct HeavyWalk {
    bool ok = false;
    std::string why;           // when it isn't
    double seconds = 0.0;      // one cycle
    double metresPerSecond = 0.0;
    double strideM = 0.0;
    int body = -1;             // the bone that carries all four legs: the only one that is moved, not just turned
    std::array<int, 4> feet{-1, -1, -1, -1};  // left hind, left fore, right hind, right fore
    std::vector<int> trunk;    // from its root to its tip; empty for one without
    // Per bone, `frames` + 1 keys of its turn and place in its parent, as animations keep them.
    std::vector<std::vector<WalkTurn>> turns;
    std::vector<std::vector<WalkVec>> places;
    // In the model's space, for checks and pictures.
    std::vector<std::vector<WalkVec>> points;
    double worstSlideM = 0.0;  // the most a standing foot leaves its print
    double worstReachM = 0.0;  // the most a foot misses where it should be
};

// `up` and `ahead` are unit vectors in the model's space, `perMetre` its units in a metre.
COLONY_API HeavyWalk makeHeavyWalk(const std::vector<WalkBone>& bones, WalkVec up, WalkVec ahead, double perMetre, const HeavyWalkRules& rules = {});

}  // namespace colony
