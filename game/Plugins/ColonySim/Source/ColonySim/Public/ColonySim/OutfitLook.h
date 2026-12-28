#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Defs.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {

// Looks in outfits (docs/design/casual-clothes.md "Looks", sneed 2026-12-26: "pawns can have an appearance thats different
// from their wear set with rules in outfits"). An outfit can say how the clothes of whoever follows it are DRAWN: any top as a
// chosen top, any legwear as a chosen skirt, both as one dress. Only the drawing changes: what is worn keeps its armour,
// warmth, wear and tears. Women and men have a look each, because garments are cut for one or the other.

enum class LookSlot : uint8_t {
    Upper,  // over the torso, under a coat: a top, or a dress (which takes the legwear's place too)
    Lower,  // over the legs
    Outer,  // coats, jackets
};
constexpr int kLookSlotCount = 3;

struct LookPick {
    std::string look;    // a ClothingLooks def; empty: drawn as what it is
    uint8_t colour = 0;  // 0: the garment's own dye, else a colour of LookRules, from 1
    bool operator==(const LookPick&) const = default;
};

struct OutfitLook {
    std::array<LookPick, kLookSlotCount> picks;  // by LookSlot
    bool any() const {
        for (const LookPick& p : picks) {
            if (!p.look.empty() || p.colour != 0) {
                return true;
            }
        }
        return false;
    }
    bool operator==(const OutfitLook&) const = default;
};

// The same for one pawn in the snapshot, its defs found.
struct OutfitLookView {
    std::array<DefId, kLookSlotCount> looks;
    std::array<uint8_t, kLookSlotCount> colours{};
    bool any() const {
        for (size_t i = 0; i < looks.size(); ++i) {
            if (looks[i].valid() || colours[i] != 0) {
                return true;
            }
        }
        return false;
    }
};

// One garment to draw for a pawn's worn pieces.
struct DrawnGarment {
    uint32_t piece = 0;  // which of the worn pieces it stands for
    DefId look;          // drawn as this ClothingLooks def; invalid: as itself
    uint8_t colour = 0;
    bool second = false;  // the legwear half of a one-piece drawn as two garments
    bool operator==(const DrawnGarment& o) const { return piece == o.piece && look == o.look && colour == o.colour && second == o.second; }
};

// Does a ClothingLooks def fit this slot and sex? `why` says why not. An empty look always does.
COLONY_API bool lookFits(const DefDatabase& defs, const std::string& look, LookSlot slot, bool female, std::string* why = nullptr);

// A whole look is fine: every pick fits and every colour exists.
COLONY_API bool lookValid(const DefDatabase& defs, const OutfitLook& look, bool female, std::string& why);

// The picks of a ready-made set (a LookSets def).
COLONY_API OutfitLook lookOfSet(const Def& set);

COLONY_API OutfitLookView lookView(const DefDatabase& defs, const OutfitLook& look);

// How many colours LookRules has.
COLONY_API int lookColourCount(const DefDatabase& defs);

// What to draw for the pieces a pawn wears, in their order. Armour, hats, belts and packs are always drawn as themselves; a
// look never appears on somebody who wears nothing there.
COLONY_API std::vector<DrawnGarment> drawnGarments(const DefDatabase& defs, const std::vector<DefId>& worn, const OutfitLookView& look);

}  // namespace colony
