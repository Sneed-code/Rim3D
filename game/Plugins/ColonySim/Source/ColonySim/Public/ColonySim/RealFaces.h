#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {

// Whose face it is (docs/design/photoreal-people.md "Faces of real people"): how far a person goes along each of the ways
// real people's faces differ, measured from scans (tools/makehuman/people_faces.py; morphs Real00 to Real23). A person's
// own comes from one number, so nothing more is kept; a preset is such a number with a name. Numbers, presets and which
// hairstyles leave the scalp bare: data/defs/Rules/RealFaces.json. Cosmetic and pure.

inline constexpr int kRealFaceWays = 24;
using RealFaceWeights = std::array<float, kRealFaceWays>;

struct RealFacePreset {
    std::string name;
    uint32_t seed = 0;
};

// A natural way for a body to be put together (slender, broad, sturdy): what it does to each of the build sliders at once.
struct BodyFramePreset {
    std::string name;
    std::vector<float> values;  // one per RealFaceRules::frameKeys
};

struct RealFaceRules {
    float spread = 0.75f;      // how far people go along each way: 1 as real people do
    float most = 3.2f;         // and all ways together, at most: past it a face is odd rather than its own
    float lopsided = 0.35f;    // the ways that only make one side unlike the other, against the rest
    std::array<bool, kRealFaceWays> lopsidedWays = {};
    // What makes a man's face of a woman's along the ways, taken out: the bases and "More masculine" do that.
    RealFaceWeights sexWay = {};
    // The face sliders under it: how much of a random person's own roll and of their people's average is left.
    float ownRoll = 0.25f;
    float peoples = 0.8f;
    float peoplesLids = 0.45f;  // hooded lids: the base shape has them already

    // The presets offered to women [0] and men [1].
    std::vector<RealFacePreset> presets[2];

    // Body frames for women [0] and men [1], and the build sliders they move ("bodyHips"; "legLength" is a share of the legs).
    std::vector<std::string> frameKeys;
    std::vector<BodyFramePreset> frames[2];
    float frameOwnRoll = 0.6f;  // how much of a random person's own build roll is left beside their frame

    COLONY_API static RealFaceRules read(const DefDatabase& defs);
};

// The face that belongs to a number: always the same one, inside the limits above.
COLONY_API RealFaceWeights realFace(const RealFaceRules& rules, uint32_t seed);

// Two faces blended (0 the first, 1 the second), then `strength` of it: 0 the base's own face, 1 as it is, up to 1.5.
COLONY_API RealFaceWeights blendFaces(const RealFaceWeights& a, const RealFaceWeights& b, float share, float strength);

// What every random person's face slider gets on top, by the slider's key ("faceJaw"): what keeps the base's own odd
// proportions (a man's long nose, hollow cheeks) out of everybody.
COLONY_API float realFaceSlider(const DefDatabase& defs, bool female, const char* key);

// What a person's own frame does to a build slider: mostly one frame, partly another, always the same for a number. 0 for a
// slider no frame moves.
COLONY_API float bodyFrameSlider(const RealFaceRules& rules, bool female, uint32_t seed, const char* key);

// How much of the painted hair roots a hairstyle shows (its label): 1 unless the scalp is meant to be seen.
COLONY_API float scalpUnderHair(const DefDatabase& defs, const std::string& style);

}  // namespace colony
