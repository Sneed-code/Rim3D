#include "ColonySim/ActionBar.h"
#include "ColonySim/Defs.h"

#include <doctest.h>

#include <algorithm>
#include <string>
#include <vector>

using namespace colony;

namespace {

const std::vector<BarThing> kBarTestThings = {{"a", 1}, {"b", 2}, {"c", 2}, {"d", 5}};

std::string barAt(const BarSlots& slots, int slot) { return slots[static_cast<size_t>(slot - 1)]; }

}  // namespace

TEST_CASE("Action bar: everything used with a key has a slot of its own in the data") {
    DefDatabase defs;
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors);
    const std::vector<BarThing> things = barThings(defs);
    CHECK(static_cast<int>(things.size()) <= kBarSlots);
    for (size_t i = 0; i < things.size(); ++i) {
        CAPTURE(things[i].key);
        CHECK(things[i].home >= 1);
        CHECK(things[i].home <= kBarSlots);
        CHECK((i == 0 || things[i].home != things[i - 1].home));
    }
    const BarSlots slots = arrangeBar(things, {});
    CHECK(barAt(slots, 1) == "talent:Overclock");
    CHECK(barAt(slots, 5) == "talent:FocusedAim");
    CHECK(barAt(slots, 8) == "ability:Fireball");
    CHECK(barAt(slots, 10) == "ability:Telekinesis");
}

TEST_CASE("Action bar: things go home, and into the first free slot when it is taken") {
    const BarSlots slots = arrangeBar(kBarTestThings, {});
    CHECK(barAt(slots, 1) == "a");
    CHECK(barAt(slots, 2) == "b");
    CHECK(barAt(slots, 3) == "c");
    CHECK(barAt(slots, 5) == "d");
    CHECK(barSlotOf(slots, "d") == 4);
    CHECK(barSlotOf(slots, "x") == -1);
    CHECK(barSlotOf(slots, "") == -1);
}

TEST_CASE("Action bar: what the player placed stays, unknown and doubled names don't") {
    const BarSlots slots = arrangeBar(kBarTestThings, {"d", "gone", "d", "", "a"});
    CHECK(barAt(slots, 1) == "d");
    CHECK(barAt(slots, 2) == "b");
    CHECK(barAt(slots, 3) == "c");
    CHECK(barAt(slots, 4).empty());
    CHECK(barAt(slots, 5) == "a");
}

TEST_CASE("Action bar: more things than slots leave the last ones without") {
    std::vector<BarThing> many;
    for (int i = 0; i < kBarSlots + 2; ++i) {
        many.push_back(BarThing{"t" + std::to_string(i), 1});
    }
    const BarSlots slots = arrangeBar(many, {});
    CHECK(std::none_of(slots.begin(), slots.end(), [](const std::string& s) { return s.empty(); }));
    CHECK(barSlotOf(slots, "t0") == 0);
    CHECK(barSlotOf(slots, "t" + std::to_string(kBarSlots)) == -1);
}

TEST_CASE("Action bar: placing swaps with what was there") {
    BarSlots slots = arrangeBar(kBarTestThings, {});
    placeOnBar(slots, 0, "d");
    CHECK(barAt(slots, 1) == "d");
    CHECK(barAt(slots, 5) == "a");
    placeOnBar(slots, 9, "d");  // an empty slot: nothing comes back
    CHECK(barAt(slots, 10) == "d");
    CHECK(barAt(slots, 1).empty());
    const BarSlots before = slots;
    placeOnBar(slots, 9, "d");
    placeOnBar(slots, -1, "a");
    placeOnBar(slots, kBarSlots, "a");
    CHECK(slots == before);
}
