#include "ColonySim/OutfitLook.h"

namespace colony {

namespace {

// Names are prefixed because Unreal's unity builds merge .cpp files together.
const char* const kLookSlotKeys[kLookSlotCount] = {"upper", "lower", "outer"};
const char* const kLookSlotNames[kLookSlotCount] = {"Upper", "Lower", "Outer"};

struct LookPieceKind {
    bool torso = false;
    bool legs = false;
    bool coat = false;
};

// Which clothes a look may stand in for: cloth over the torso or the legs. Everything else is drawn as itself.
LookPieceKind lookPieceKind(const DefDatabase& defs, DefId id) {
    LookPieceKind out;
    if (!id.valid() || id.value >= defs.size()) {
        return out;
    }
    const Def& def = defs.get(id);
    if (def.text("gear.kind") != "Clothing") {
        return out;
    }
    bool under = false;
    for (size_t i = 0; i < def.count("apparel.layers"); ++i) {
        const std::string layer = def.textAt("apparel.layers", i);
        if (layer != "OnSkin" && layer != "Middle" && layer != "Shell") {
            return out;  // hats, belts
        }
        under = under || layer != "Shell";
    }
    for (size_t i = 0; i < def.count("apparel.bodyPartGroups"); ++i) {
        const std::string group = def.textAt("apparel.bodyPartGroups", i);
        out.torso = out.torso || group == "Torso";
        out.legs = out.legs || group == "Legs";
    }
    out.coat = (out.torso || out.legs) && !under;
    return out;
}

bool lookIsDress(const DefDatabase& defs, DefId look) {
    return look.valid() && defs.get(look).text("covers") == "Both";
}

}  // namespace

bool lookFits(const DefDatabase& defs, const std::string& look, LookSlot slot, bool female, std::string* why) {
    if (look.empty()) {
        return true;
    }
    const auto fail = [why](const std::string& message) {
        if (why != nullptr) {
            *why = message;
        }
        return false;
    };
    const Def* def = defs.find("ClothingLooks", look);
    if (def == nullptr) {
        return fail("there is no clothing look '" + look + "'");
    }
    const std::string covers = def->text("covers");
    if (covers != kLookSlotNames[static_cast<size_t>(slot)] && !(covers == "Both" && slot == LookSlot::Upper)) {
        return fail("'" + def->label() + "' isn't worn there");
    }
    const std::string sex = def->text("sex", "Any");
    if (sex != "Any" && (sex == "Female") != female) {
        return fail("'" + def->label() + "' isn't cut for them");
    }
    return true;
}

bool lookValid(const DefDatabase& defs, const OutfitLook& look, bool female, std::string& why) {
    const int colours = lookColourCount(defs);
    for (size_t i = 0; i < look.picks.size(); ++i) {
        if (!lookFits(defs, look.picks[i].look, static_cast<LookSlot>(i), female, &why)) {
            return false;
        }
        if (look.picks[i].colour > colours) {
            why = "there is no such clothing colour";
            return false;
        }
    }
    return true;
}

OutfitLook lookOfSet(const Def& set) {
    OutfitLook out;
    for (size_t i = 0; i < out.picks.size(); ++i) {
        const std::string key = kLookSlotKeys[i];
        out.picks[i].look = set.text((key + ".look").c_str());
        out.picks[i].colour = static_cast<uint8_t>(set.number((key + ".colour").c_str(), 0.0));
    }
    return out;
}

OutfitLookView lookView(const DefDatabase& defs, const OutfitLook& look) {
    OutfitLookView out;
    for (size_t i = 0; i < look.picks.size(); ++i) {
        if (!look.picks[i].look.empty()) {
            out.looks[i] = defs.idOf("ClothingLooks", look.picks[i].look);
        }
        out.colours[i] = look.picks[i].colour;
    }
    return out;
}

int lookColourCount(const DefDatabase& defs) {
    const Def* rules = defs.find("Rules", "LookRules");
    return rules != nullptr ? static_cast<int>(rules->count("colours")) : 0;
}

std::vector<DrawnGarment> drawnGarments(const DefDatabase& defs, const std::vector<DefId>& worn, const OutfitLookView& look) {
    std::vector<DrawnGarment> out;
    out.reserve(worn.size() + 1);
    constexpr size_t kUpper = static_cast<size_t>(LookSlot::Upper);
    constexpr size_t kLower = static_cast<size_t>(LookSlot::Lower);
    constexpr size_t kOuter = static_cast<size_t>(LookSlot::Outer);
    const bool changes = look.any();
    std::vector<LookPieceKind> kinds;
    constexpr size_t kNobody = static_cast<size_t>(-1);
    size_t top = kNobody;  // the first piece over the torso and over the legs carry the look; more of the same are under it
    size_t legs = kNobody;
    size_t coat = kNobody;
    if (changes) {
        kinds.reserve(worn.size());
        for (size_t i = 0; i < worn.size(); ++i) {
            const LookPieceKind kind = lookPieceKind(defs, worn[i]);
            kinds.push_back(kind);
            if (kind.coat) {
                coat = coat == kNobody ? i : coat;
                continue;
            }
            top = kind.torso && top == kNobody ? i : top;
            legs = kind.legs && legs == kNobody ? i : legs;
        }
    }
    const DefId upper = look.looks[kUpper];
    const DefId lower = look.looks[kLower];
    const bool dress = changes && lookIsDress(defs, upper);
    const size_t dressOn = top != kNobody ? top : legs;
    // A one-piece worn (a dress, tribalwear) is drawn as two garments only if both are chosen: half of it would leave them bare.
    const bool onePiece = top != kNobody && top == legs;
    for (size_t i = 0; i < worn.size(); ++i) {
        DrawnGarment as;
        as.piece = static_cast<uint32_t>(i);
        if (!changes || (!kinds[i].torso && !kinds[i].legs)) {
            out.push_back(as);
            continue;
        }
        if (kinds[i].coat) {
            if (i == coat) {
                as.look = look.looks[kOuter];
                as.colour = look.colours[kOuter];
            }
            if (as.look.valid() && defs.get(as.look).flag("bare", false)) {
                continue;  // the coat is worn but not drawn, so what is under it shows
            }
            out.push_back(as);
            continue;
        }
        if (dress) {
            if (i == dressOn) {
                as.look = upper;
                as.colour = look.colours[kUpper];
                out.push_back(as);
            }
            continue;
        }
        if (onePiece && i == top) {
            if (upper.valid() && lower.valid()) {
                as.look = upper;
                as.colour = look.colours[kUpper];
                out.push_back(as);
                as.look = lower;
                as.colour = look.colours[kLower];
                as.second = true;
            } else {
                as.colour = look.colours[kUpper];
            }
            out.push_back(as);
            continue;
        }
        const size_t slot = kinds[i].torso ? kUpper : kLower;
        const DefId chosen = look.looks[slot];
        if (chosen.valid() && i != (kinds[i].torso ? top : legs)) {
            continue;  // under the garment that is drawn
        }
        as.look = chosen;
        as.colour = look.colours[slot];
        out.push_back(as);
    }
    return out;
}

}  // namespace colony
