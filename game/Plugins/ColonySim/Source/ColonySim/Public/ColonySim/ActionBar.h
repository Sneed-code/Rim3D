#pragma once

#include "ColonySim/Api.h"

#include <array>
#include <string>
#include <vector>

namespace colony {

class DefDatabase;

// The action bar (docs/design/controls.md, "The action bar"): a row of slots, each with a key of its own. What is used with a key
// sits in a slot: the abilities and the talents with a `bar` (the slot it starts in, from 1). The player moves things between slots
// and changes the slots' keys; that is a setting, not part of a game, so nothing here is saved with one.

inline constexpr int kBarSlots = 15;
using BarSlots = std::array<std::string, kBarSlots>;  // what sits in each, "" for nothing

struct BarThing {
    std::string key;  // "ability:Fireball", "talent:FocusedAim"
    int home = 0;     // 1 to kBarSlots
};

// Everything that can sit on the bar, by home.
COLONY_API std::vector<BarThing> barThings(const DefDatabase& defs);

// Who sits where. What the player placed (`saved`, by slot; shorter or with unknown names is fine) stays there; the rest goes home,
// or into the first free slot when home is taken. With more things than slots the last ones have none.
COLONY_API BarSlots arrangeBar(const std::vector<BarThing>& things, const std::vector<std::string>& saved);

// Puts `key` into a slot (0-based). What was there goes where `key` came from.
COLONY_API void placeOnBar(BarSlots& slots, int slot, const std::string& key);

// The slot it sits in, 0-based, or -1.
COLONY_API int barSlotOf(const BarSlots& slots, const std::string& key);

}  // namespace colony
