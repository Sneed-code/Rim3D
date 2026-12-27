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

// What bare lips are against the person's own skin, by how light it is: the skin's colour (linear) times a tint. Light skin's lips run
// from pale rose to pink, tan skin's are a dusty rose brown, deep skin's a deep brown to plum.
struct LipTint {
    float light = 0.0f;  // the skin's lightness (linear) this is for; between two of them the tints blend
    std::array<float, 3> tint = {1.0f, 1.0f, 1.0f};
};

struct FaceLookRules {
    std::vector<LipTint> lips;               // from dark skin to light
    float lipShows[2] = {0.0f, 0.0f};        // how much of it covers the skin picture's own lips
    float lipSpread[2] = {0.0f, 0.0f};       // how much people differ: deeper or paler, pinker or browner
    float gloss[2] = {0.35f, 0.2f};  // bare lips of women [0] and men [1]
    std::vector<FaceMakeupLook> looks;  // the first is none
    std::vector<ScannedSkin> skins[2];  // the first is the skin everybody had before

    COLONY_API static FaceLookRules read(const DefDatabase& defs);
};

// The makeup a random person puts on, an index into rules.looks (0: none).
COLONY_API int ownMakeup(const FaceLookRules& rules, bool female, uint32_t seed);

// The colour of a person's bare lips (linear) on their skin, and how much of it shows: always near the skin around them, a bit deeper
// and redder, never one pink for everybody.
COLONY_API std::array<float, 4> ownLips(const FaceLookRules& rules, bool female, const std::array<float, 3>& skin, uint32_t seed);

// Look `index` as worn on this skin (linear colour), `amount` of it: never a colour lighter than the skin under it, which would
// look like chalk on deep skin. Lipstick lies on the bare lips of person `seed`, which are all there is without any; `bareLips` is how
// much of those shows (a race whose own skin colours its lips needs less, RaceFaces.h).
COLONY_API FaceMakeup makeupOn(const FaceLookRules& rules, int index, float amount, bool female, const std::array<float, 3>& skin,
                                uint32_t seed, float bareLips = 1.0f);

// The scanned skin that belongs to a person, an index into rules.skins: one of the few nearest to their own lightness.
COLONY_API int ownSkin(const FaceLookRules& rules, bool female, float light, uint32_t seed);

}  // namespace colony
