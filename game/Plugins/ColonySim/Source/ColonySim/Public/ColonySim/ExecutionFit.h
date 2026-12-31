#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ColonySim/Api.h"
#include "ColonySim/ArmPose.h"
#include "ColonySim/PairFit.h"

namespace colony {
class DefDatabase;
}

namespace colony::execfit {

// The clips of an execution on two bodies of any size (docs/design/executions.md). They are played as they are; the sim has put the
// killer where the weapon lands. What is left is a few centimetres: a hand that holds the victim goes to where it holds this very
// body, and a weapon is led to this very neck as it lands, and at no other moment. One rule for every move: which place and when
// stands in Rules/ExecutionMoves (`aim`, `reach`, `held`, `during`), written by tools/executions/togame.py, whose previews
// (play.py) do the same. Plain geometry, no Unreal.

using arm::V3;

// A place on the victim.
enum class Mark : uint8_t { None, Neck, Nape, Throat, Hair, HeadSide, Face, Shoulder, UpperArm, Back, Chest, Ribs };
COLONY_API Mark markFrom(const std::string& name);  // None for an unknown one

// Where that is on the body as it is drawn, for a killer whose middle is at `by`.
COLONY_API bool markOn(const pairfit::Body& body, Mark mark, const V3& by, const V3& up, V3& at);

// A hand of the killer's that rests there from one moment of its clip to another, seconds.
struct Held {
    int hand = 0;  // 0 left, 1 right
    Mark on = Mark::None;
    float from = 0.0f;
    float to = 0.0f;
};

struct Contacts {
    Mark aim = Mark::None;
    float reach = 0.0f;  // metres from the right hand along the weapon to what meets the body
    std::vector<float> lands;
    float duringFrom = 0.0f;  // the weapon stays at the body this long: a blade drawn to and fro, a spear in a back
    float duringTo = 0.0f;
    float headFrom = 0.0f;  // the head it has cut off hangs in the left hand from then until then
    float headTo = 0.0f;
    std::vector<Held> held;
};

// In the order of ExecutionRules::moves.
COLONY_API std::vector<Contacts> contactsFrom(const DefDatabase& defs);

// How far each of the killer's hands has to go from where its clip has it.
struct Shift {
    V3 hand[2];
    double weight[2] = {0.0, 0.0};
};

// `mine`: the killer with the arms as the clip has them; `way`: how the weapon runs out of its right hand (any for bare hands);
// `bothOnIt`: the left hand goes with the weapon. `metre` in the units the bodies are drawn in.
COLONY_API Shift shiftFor(const Contacts& contacts, float time, const pairfit::Body& mine, const pairfit::Body& victim, const V3& way, bool bothOnIt, const V3& up,
                          double metre = 100.0);

}  // namespace colony::execfit
