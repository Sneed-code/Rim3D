#pragma once

// Item tooltips (sneed 2026-12-04, docs/design/item-tooltips.md): what a hovered weapon, piece of gear, item or
// building says about itself, laid out like an MMO item tooltip. The sim works out every word and number here (from the
// defs, the thing's stuff, quality and wear, and the same factors combat and armour use); Unreal only colours and draws
// the lines.

#include "ColonySim/Api.h"
#include "ColonySim/Entity.h"

#include <string>
#include <vector>

namespace colony {

class Sim;

// How a tooltip line is drawn: plain white, grey (minor facts), green (special and use effects), red (a fault: tattered,
// tainted, broken), the quality's own colour, or the warm flavour colour of a description.
enum class TipTone : uint8_t { White, Grey, Green, Red, Quality, Flavour };

// One line: text at the left and, optionally, text at the right of the same line ("Two-hand ... Melee").
struct TipLine {
    std::string left;
    std::string right;
    TipTone tone = TipTone::White;
};

struct ItemTip {
    bool valid = false;
    std::string title;         // "Steel longsword": stuff, then the thing's label, first letter capital
    int quality = -1;          // QualityRules level, 0 awful to 6 legendary; -1 for a thing without a quality
    std::string qualityLabel;  // "masterwork" (empty without a quality)
    int count = 1;             // a stack's size
    std::vector<TipLine> lines;
    // Its market value in silver, one of it: the def's value (or its materials and work), plus its stuff, times its
    // quality's marketValueFactor. Not a trader's price (no buy/sell markup).
    float marketValue = 0.0f;
};

// The tooltip of any thing in the sim (an item on the map, in a bag, worn or carried; a building). Invalid for a dead id.
COLONY_API ItemTip describeItem(const Sim& sim, Entity thing);

}  // namespace colony
