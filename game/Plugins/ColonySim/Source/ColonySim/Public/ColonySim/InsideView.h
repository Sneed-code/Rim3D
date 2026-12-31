#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <string>
#include <vector>

namespace colony {

class Sim;

// What can be seen inside some buildings (docs/design/lab-grave-art.md): the machine body growing in a growth vat, the
// wrapped dead in a mass grave and on a pyre, the earth over a filled one, the embers of a lit one. Only looks: worked out
// from the state the sim has anyway, never saved. Unreal draws the list as it is (UInsideViewSubsystem).
struct InsidePiece {
    Entity building = kNoEntity;
    std::string mesh;  // a model of assets/codex_art.json, "VatBody_Light_2"
    float x = 0.0f;    // metres on the map
    float y = 0.0f;
    float z = 0.0f;    // metres over the building's own floor
    float yaw = 0.0f;  // degrees, as buildings turn: 90 is east
    float scale = 1.0f;  // a big vat grows a big body
};

// The four stages a body is drawn in, 1 to 4, for the share of its growing that is done.
COLONY_API int vatStage(double share);

// Every piece of every finished building, by building and then in the order it was put in.
COLONY_API std::vector<InsidePiece> insidePieces(const Sim& sim);

}  // namespace colony
