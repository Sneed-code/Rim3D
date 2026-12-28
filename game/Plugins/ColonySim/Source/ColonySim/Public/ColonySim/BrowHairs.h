#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {

// Eyebrows drawn hair by hair (docs/design/photoreal-people.md "Brows"): a shape from the list, then how thick, how full and how arched.
// Every person's come from their number, the player's from character creation, all by this one rule: upright and sparse at the nose,
// leaning over and crossing in the middle, thin at the tail, a few strays, no two sides alike. The numbers are in
// data/defs/Rules/BrowShapes.json. Cosmetic and pure.

constexpr size_t kBrowStops = 17;  // along a brow, the end by the nose first
constexpr size_t kBrowSteps = 6;   // of a shape's own numbers, evenly along it

struct BrowLine {  // where one brow lies on the body's brow card, in shares of the card (y down)
    std::array<float, kBrowStops> x = {};
    std::array<float, kBrowStops> y = {};
    std::array<float, kBrowStops> half = {};  // half its thickness
};

struct BrowShape {
    std::string name;
    std::array<float, kBrowSteps> lift = {};   // higher (or lower) than the base's own line, in shares of the brow's length
    std::array<float, kBrowSteps> thick = {};  // times as thick
    float wear[2] = {};                        // how often random women [0] and men [1] have it
};

struct BrowStyle {
    int shape = 0;
    float thickness = 1.0f;  // kLeastBrow to kMostBrow of the shape's own
    float fullness = 1.0f;   // how many hairs
    float arch = 0.0f;       // -1 flat to 1 high
};

constexpr float kLeastBrow = 0.45f;
constexpr float kMostBrow = 1.6f;

struct BrowRules {
    std::array<BrowLine, 2> lines[2];  // of the women's [0] and men's [1] card
    std::vector<BrowShape> shapes;
    float thickness[2] = {1.0f, 1.0f};  // of the base's line: a man's brows are thicker
    float fullness[2] = {1.0f, 1.0f};   // how full a brow of fullness 1 is
    float straight[2] = {0.0f, 0.0f};   // and straighter: how much of the line's own arch is taken out
    float archReach = 0.0f;             // how far the arch goes either way at the most, in shares of the brow's length

    COLONY_API static BrowRules read(const DefDatabase& defs);
};

// The brows a person was born with.
COLONY_API BrowStyle ownBrows(const BrowRules& rules, bool female, uint32_t seed);

// Within the limits, and rounded to steps nobody can tell apart, so that people can share a picture.
COLONY_API BrowStyle tidyBrows(const BrowRules& rules, BrowStyle style);

// The card's picture, size x size, two bytes each, top row first: how light the hair is (the game tints it), and how much of it covers
// the texel. `seed` moves the single hairs only.
COLONY_API std::vector<uint8_t> drawBrows(const BrowRules& rules, bool female, const BrowStyle& style, uint32_t seed, int size);

}  // namespace colony
