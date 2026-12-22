#pragma once

#include "ColonySim/Api.h"

#include <cstdint>
#include <string>
#include <vector>

// How one animal differs from the next (docs/design/animal-ways.md "Looks"): its size and build by age and sex, and the
// colour of its coat. Cosmetic: nothing in the sim reads it, and it is worked out afresh from the game's seed and the
// animal's id, so it is the same after a load and isn't saved. All ours.

namespace colony {

class Def;

struct AnimalCoat {
    std::string name;
    float weight = 1.0f;
    float r = 1.0f;  // what the model's texture is multiplied by
    float g = 1.0f;
    float b = 1.0f;
};

// `race.look` of an animal's def.
struct AnimalLookRules {
    float size = 0.06f;      // a grown animal is up to this share smaller or bigger than its kind
    float male = 1.0f;       // times that, by sex
    float female = 1.0f;
    float newborn = 0.42f;   // a newborn's share of its grown size
    float light = 0.10f;     // the coat is up to this share lighter or darker
    float warmth = 0.04f;    // and up to this share redder or bluer
    float greying = 0.35f;   // how grey the oldest get (0 none, 1 fully)
    float maleDark = 0.0f;   // a male's coat is this share darker
    std::vector<AnimalCoat> coats;  // empty: one coat, the model's own
};

struct AnimalLook {
    float scale = 1.0f;   // times the model's size for a grown animal of its kind
    float r = 1.0f;       // the tint of its coat
    float g = 1.0f;
    float b = 1.0f;
    float grey = 0.0f;    // 0 to 1: how much of the colour age has taken
    uint8_t coat = 0;     // which of its kind's coats it has
    uint8_t variant = 0;  // 0 to 255, for a kind drawn with several models
};

COLONY_API AnimalLookRules readAnimalLook(const Def& def);

// `salt` is the animal's own number (seed and id mixed). `grown` is its age as a share of the age it is grown at,
// `lived` as a share of its life expectancy.
COLONY_API AnimalLook makeAnimalLook(const AnimalLookRules& rules, uint64_t salt, bool female, float grown, float lived);

}  // namespace colony
