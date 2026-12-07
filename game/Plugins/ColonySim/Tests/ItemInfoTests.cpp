#include "ColonySim/Apparel.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/ItemInfo.h"
#include "ColonySim/RoomStats.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> itDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> itSim() {
    SimSettings settings;
    settings.seed = 3;
    settings.mapSize = 48;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, itDefs());
}

Entity itMake(Sim& sim, const char* def, const char* stuff, int quality) {
    const Entity item = sim.things().make(sim.defs().idOf("Things", def));
    auto& reg = sim.things().registry();
    if (stuff != nullptr) {
        reg.emplace<MadeOf>(item, MadeOf{sim.defs().idOf("Things", stuff)});
    }
    if (quality >= 0) {
        reg.emplace<Quality>(item, Quality{static_cast<uint8_t>(quality)});
    }
    return item;
}

bool itHasLine(const ItemTip& tip, const std::string& start, TipTone tone) {
    for (const TipLine& l : tip.lines) {
        if (l.left.rfind(start, 0) == 0 && l.tone == tone) {
            return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE("Item tooltips: a melee weapon's title, quality, damage and value") {
    auto sim = itSim();
    const Entity normal = itMake(*sim, "Melee_Longsword", "Steel", 2);
    const Entity master = itMake(*sim, "Melee_Longsword", "Steel", 5);
    const ItemTip a = describeItem(*sim, normal);
    const ItemTip b = describeItem(*sim, master);
    CHECK(a.valid);
    if (!a.valid) {
        return;
    }
    CHECK(a.title == "Steel longsword");
    CHECK(a.quality == 2);
    CHECK(b.quality == 5);
    CHECK(b.qualityLabel == "masterwork");
    CHECK(itHasLine(b, "Masterwork", TipTone::Quality));
    CHECK(itHasLine(a, "Two-hand", TipTone::White));
    CHECK(itHasLine(a, "(", TipTone::White));  // damage per second
    // Masterwork is worth 2.5 times normal (QualityRules marketValueFactor) and hits harder.
    CHECK(a.marketValue > 0.0f);
    CHECK(b.marketValue == doctest::Approx(a.marketValue * 2.5f));
    std::string aDamage, bDamage;
    for (const TipLine& l : a.lines) if (l.left.find("Damage") != std::string::npos) aDamage = l.left;
    for (const TipLine& l : b.lines) if (l.left.find("Damage") != std::string::npos) bDamage = l.left;
    CHECK(!aDamage.empty());
    CHECK(aDamage != bDamage);
}

TEST_CASE("Item tooltips: a gun shows damage, range and accuracy; armour its mitigation and equip effects in green") {
    auto sim = itSim();
    const ItemTip gun = describeItem(*sim, itMake(*sim, "Gun_AssaultRifle", nullptr, 4));
    CHECK(gun.quality == 4);
    CHECK(itHasLine(gun, "Accuracy", TipTone::White));
    bool range = false;
    for (const TipLine& l : gun.lines) range = range || l.right.rfind("Range", 0) == 0;
    CHECK(range);

    const ItemTip vest = describeItem(*sim, itMake(*sim, "Apparel_FlakVest", nullptr, 2));
    CHECK(vest.title == "Flak vest");
    CHECK(itHasLine(vest, "+30% Sharp", TipTone::White));
    CHECK(itHasLine(vest, "Equip: Move speed", TipTone::Green));
    CHECK(itHasLine(vest, "Durability 100%", TipTone::White));
}

TEST_CASE("Item tooltips: a plain item has no quality; a sculpture shows quality, beauty and value") {
    auto sim = itSim();
    const Entity steel = sim->things().spawn("Steel", CellPos{5, 5, 0}, 30);
    const ItemTip s = describeItem(*sim, steel);
    CHECK(s.quality == -1);
    CHECK(s.count == 30);
    CHECK(s.marketValue == doctest::Approx(sim->defs().get(sim->defs().idOf("Things", "Steel")).number("stats.marketValue", 0.0)));

    const Entity art = sim->things().spawn("SculptureSmall", CellPos{10, 10, 0});
    sim->things().registry().emplace<BuiltOf>(art, BuiltOf{sim->defs().idOf("Things", "Steel")});
    sim->things().registry().emplace<Quality>(art, Quality{6});
    const ItemTip t = describeItem(*sim, art);
    CHECK(t.title == "Steel small sculpture");
    CHECK(t.qualityLabel == "legendary");
    CHECK(itHasLine(t, "+", TipTone::White));  // beauty
    CHECK(t.marketValue > 0.0f);
    CHECK(!describeItem(*sim, kNoEntity).valid);

    // The snapshot carries the sculpture's quality for the title colour.
    Snapshot snap;
    sim->writeSnapshot(snap);
    const ThingView* view = snap.find(art);
    CHECK(view != nullptr);
    if (view == nullptr) {
        return;
    }
    CHECK(view->quality == 6);
}
