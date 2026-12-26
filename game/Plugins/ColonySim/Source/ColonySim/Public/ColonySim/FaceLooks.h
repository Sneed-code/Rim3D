#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {

// What a person's skin is like and what they wear on it (docs/design/photoreal-people.md "Real skins", "Lips and makeup"):
// which scanned skin, which makeup and how shiny the lips are. A random person's own comes from their number; the numbers are
// in data/defs/Rules/FaceLooks.json. Cosmetic and pure.

struct FaceMakeup {
    // Linear colours, each with how much of it (0 none).
    std::array<float, 4> shadow = {};
    std::array<float, 4> lip = {};
    float liner = 0.0f;
    float blush = 0.0f;
    float gloss = 0.0f;
};

struct FaceMakeupLook {
    std::string name;
    FaceMakeup worn;
    float wear[2] = {};  // how often random women [0] and men [1] wear it, against the others
};

struct ScannedSkin {
    std::string name;
    float light = 0.0f;  // how light the scanned person's skin is (0 to 1): worn by people nearer to it more often
};

struct FaceLookRules {
    float gloss[2] = {0.35f, 0.2f};  // bare lips of women [0] and men [1]
    std::vector<FaceMakeupLook> looks;  // the first is none
    std::vector<ScannedSkin> skins[2];  // the first is the skin everybody had before

    COLONY_API static FaceLookRules read(const DefDatabase& defs);
};

// The makeup a random person puts on, an index into rules.looks (0: none).
COLONY_API int ownMakeup(const FaceLookRules& rules, bool female, uint32_t seed);

// Look `index` as worn on this skin (linear colour), `amount` of it: never a colour lighter than the skin under it, which would
// look like chalk on deep skin. The lips keep their own shine without any.
COLONY_API FaceMakeup makeupOn(const FaceLookRules& rules, int index, float amount, bool female, const std::array<float, 3>& skin);

// The scanned skin that belongs to a person, an index into rules.skins: one of the few nearest to their own lightness.
COLONY_API int ownSkin(const FaceLookRules& rules, bool female, float light, uint32_t seed);

}  // namespace colony
