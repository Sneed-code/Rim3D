#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/BrowHairs.h"
#include "ColonySim/Defs.h"
#include "ColonySim/FaceLooks.h"
#include "ColonySim/RealFaces.h"

#include <cstdint>
#include <string>
#include <vector>

namespace colony {

// Lifelike people of the other races (docs/design/photoreal-people.md "The other races"): the same rules as for people, and how far
// each race goes along with them, so that its own features and colours stay on top. The numbers are in
// data/defs/Rules/RaceFaces.json, by the race's name in the game's own list ("Drow"). Cosmetic and pure.

struct RaceFace {
    float real = 1.0f;      // how much of the ways real faces differ: over 1 where the race's own head would else make them all alike
    float features[2] = {1.0f, 1.0f};  // how strongly the race's own head shows, from the least to the most of its people
    float lips = 1.0f;      // how much of the bare lips' colour, over what the race's own skin does to its lips
    float flush = 1.0f;     // times as rosy
    float freckles = 1.0f;  // times as freckled
    float browThickness = 1.0f;
    float browFullness = 1.0f;
    float browArch = 0.0f;
    // How often random women [0] and men [1] have each brow shape and put on each makeup; empty: as people do.
    std::vector<float> browWear[2];
    std::vector<float> makeupWear[2];
};

// The race's own; everything as on people for "" and for a race without numbers.
COLONY_API RaceFace raceFace(const DefDatabase& defs, const std::string& race);

// What every random one of them gets on top of a face slider, by its key ("faceNoseLength"): keeps two long noses, the race's and the
// person's own, from adding up.
COLONY_API float raceFaceSlider(const DefDatabase& defs, const std::string& race, bool female, const char* key);

// How strongly the race's own head shows on the person of this number: people of one race are not all as far from ours.
COLONY_API float raceFeatures(const RaceFace& race, uint32_t seed);

// The same as realFace, ownBrows and ownMakeup, for one of this race.
COLONY_API RealFaceWeights raceRealFace(const RaceFace& race, const RealFaceWeights& own);
COLONY_API BrowStyle raceBrows(const RaceFace& race, const BrowRules& rules, bool female, uint32_t seed);
COLONY_API int raceMakeup(const RaceFace& race, const FaceLookRules& rules, bool female, uint32_t seed);

}  // namespace colony
