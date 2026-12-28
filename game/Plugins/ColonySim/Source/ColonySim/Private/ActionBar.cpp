#include "ColonySim/ActionBar.h"

#include "ColonySim/Defs.h"

#include <algorithm>
#include <utility>

namespace colony {

std::vector<BarThing> barThings(const DefDatabase& defs) {
    std::vector<BarThing> out;
    const std::pair<const char*, const char*> kinds[] = {{"Talents", "talent:"}, {"Abilities", "ability:"}};
    for (const auto& [kind, prefix] : kinds) {
        for (const DefId id : defs.idsOfKind(kind)) {
            const Def& def = defs.get(id);
            if (const int home = static_cast<int>(def.integer("bar", 0)); home > 0) {
                out.push_back(BarThing{prefix + def.defName(), home});
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const BarThing& a, const BarThing& b) { return a.home != b.home ? a.home < b.home : a.key < b.key; });
    return out;
}

int barSlotOf(const BarSlots& slots, const std::string& key) {
    if (key.empty()) {
        return -1;
    }
    const auto at = std::find(slots.begin(), slots.end(), key);
    return at == slots.end() ? -1 : static_cast<int>(at - slots.begin());
}

BarSlots arrangeBar(const std::vector<BarThing>& things, const std::vector<std::string>& saved) {
    BarSlots slots;
    for (size_t i = 0; i < saved.size() && i < slots.size(); ++i) {
        const bool known = std::any_of(things.begin(), things.end(), [&](const BarThing& thing) { return thing.key == saved[i]; });
        if (known && barSlotOf(slots, saved[i]) < 0) {
            slots[i] = saved[i];
        }
    }
    // Home first for all of them, so that one without a home left doesn't take somebody else's.
    for (const BarThing& thing : things) {
        if (barSlotOf(slots, thing.key) < 0 && thing.home >= 1 && thing.home <= kBarSlots && slots[static_cast<size_t>(thing.home - 1)].empty()) {
            slots[static_cast<size_t>(thing.home - 1)] = thing.key;
        }
    }
    for (const BarThing& thing : things) {
        if (barSlotOf(slots, thing.key) < 0) {
            if (const auto open = std::find(slots.begin(), slots.end(), std::string()); open != slots.end()) {
                *open = thing.key;
            }
        }
    }
    return slots;
}

void placeOnBar(BarSlots& slots, int slot, const std::string& key) {
    if (slot < 0 || slot >= kBarSlots) {
        return;
    }
    std::string& there = slots[static_cast<size_t>(slot)];
    const int from = barSlotOf(slots, key);
    if (from == slot) {
        return;
    }
    if (from >= 0) {
        slots[static_cast<size_t>(from)] = there;
    }
    there = key;
}

}  // namespace colony
