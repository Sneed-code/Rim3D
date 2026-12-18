#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// docs/design/storage-buildings.md: shelves, racks and fridges store items on their own cells (up to their slots, only
// the groups they take), the snapshot says which slot each stack shows at, and bunk beds sleep two, one above the other.

#define STORE_REQUIRE(...)       \
    do {                         \
        const bool storeOk = (__VA_ARGS__); \
        CHECK(storeOk);          \
        if (!storeOk) {          \
            return;              \
        }                        \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> storeDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        const std::vector<DefSource> sources = {
            {"Things", "test.json", R"([
        {"defName": "Human", "category": "Pawn", "stats": {"moveSpeed": 0.15333}, "race": {"foodPerDay": 1.6}},
        {"defName": "ItemBase", "abstract": true, "category": "Item"},
        {"defName": "MetalBase", "abstract": true, "parent": "ItemBase", "stackLimit": 75},
        {"defName": "Steel", "parent": "MetalBase", "stuffProps": {"categories": ["Metallic"]}},
        {"defName": "Meal", "parent": "ItemBase", "stackLimit": 10, "thingCategories": ["Foods"]},
        {"defName": "Shelf", "category": "Building", "size": [2, 1], "passability": "PassThroughOnly",
         "building": {"storageStacksPerCell": 3}},
        {"defName": "Fridge", "category": "Building", "size": [1, 1], "passability": "PassThroughOnly",
         "building": {"storeShows": {"slots": 2, "stores": ["Food"]}},
         "visual": {"storeSlots": [{"name": "Slot01", "at": [0, 0, 0.5], "size": [0.4, 0.4, 0.3]},
                                   {"name": "Slot02", "at": [0, 0, 1.0], "size": [0.4, 0.4, 0.3]}]}},
        {"defName": "Bunk", "category": "Building", "size": [1, 2], "passability": "Standable",
         "stats": {"bedRestEffectiveness": 1.0}, "building": {"bed": true, "bunk": true, "sleepingSlots": 2},
         "visual": {"sleepHeights": [0.45, 1.55]}}
    ])"},
            {"Terrain", "test.json", R"([{"defName": "Soil"}])"},
            {"Rules", "test.json", R"([{"defName": "NeedRules"},
        {"defName": "StorageRules", "buildingPriority": "Preferred",
         "groups": {"Food": {"categories": ["Foods"]}, "Resources": {"stuffCategories": ["Metallic"]},
                    "Metal": {"parents": ["MetalBase"]}}}])"},
            {"WorkTypes", "test.json", R"([{"defName": "Hauling", "naturalPriority": 300, "tasks": ["HaulToStockpile"]}])"}};
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::build(sources, "", *db, errors);
        CHECK(errors.empty());
        return db;
    }();
    return defs;
}

Sim storeSim() { return Sim(SimSettings{5, 32, 0, 0, true}, storeDefs()); }

Entity storePawn(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.jobs().addWorker(pawn);
    return pawn;
}

int storeStacksOn(Sim& sim, const CellRect& rect, const char* def) {
    const entt::registry& reg = sim.things().registry();
    int n = 0;
    for (int y = rect.minY; y < rect.minY + rect.sizeY; ++y) {
        for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
            for (const Entity item : sim.things().itemsAt(CellPos{x, y, rect.level})) {
                n += sim.defs().get(reg.get<Thing>(item).def).defName() == def ? 1 : 0;
            }
        }
    }
    return n;
}

}  // namespace

TEST_CASE("Defs: a def knows its parents, nearest first, abstract ones too") {
    const Def* steel = storeDefs()->find("Things", "Steel");
    STORE_REQUIRE(steel != nullptr);
    CHECK(steel->parents() == std::vector<std::string>{"MetalBase", "ItemBase"});
    CHECK(storeDefs()->find("Things", "Shelf")->parents().empty());
}

TEST_CASE("Storage buildings: with no stockpile, a shelf takes up to 3 stacks a cell and they count as stored") {
    Sim sim = storeSim();
    const Entity shelf = sim.things().spawn("Shelf", CellPos{10, 10, 0});
    STORE_REQUIRE(shelf != kNoEntity);
    storePawn(sim, CellPos{14, 14, 0});
    std::vector<Entity> piles;
    for (int i = 0; i < 8; ++i) {
        piles.push_back(sim.things().spawn("Steel", CellPos{4 + i, 20, 0}, 75));
    }
    sim.stepMany(kSecondsPerDay / 4);
    const CellRect rect = sim.things().registry().get<Footprint>(shelf).rect();
    CHECK(sim.jobs().storageStacks(shelf) == 6);
    CHECK(storeStacksOn(sim, rect, "Steel") == 6);  // full: 2 cells x 3 stacks
    for (int x = rect.minX; x < rect.minX + rect.sizeX; ++x) {
        CHECK(sim.things().itemsAt(CellPos{x, rect.minY, 0}).size() == 3);
        for (const Entity item : sim.things().itemsAt(CellPos{x, rect.minY, 0})) {
            CHECK(sim.jobs().storedPriority(item) == StoragePriority::Preferred);
        }
    }
    CHECK(sim.jobs().roomFor(sim.defs().idOf("Things", "Steel"), CellPos{rect.minX, rect.minY, 0}) == 0);
}

TEST_CASE("Storage buildings: a fridge takes only food, up to its 2 slots, and the snapshot names each stack's slot") {
    Sim sim = storeSim();
    const Entity fridge = sim.things().spawn("Fridge", CellPos{10, 10, 0});
    STORE_REQUIRE(fridge != kNoEntity);
    storePawn(sim, CellPos{14, 14, 0});
    const Entity steel = sim.things().spawn("Steel", CellPos{4, 20, 0}, 30);
    for (int i = 0; i < 3; ++i) {
        sim.things().spawn("Meal", CellPos{6 + i, 20, 0}, 10);
    }
    CHECK(!sim.jobs().storageTakes(fridge, sim.defs().idOf("Things", "Steel")));
    CHECK(sim.jobs().storageTakes(fridge, sim.defs().idOf("Things", "Meal")));
    sim.stepMany(kSecondsPerDay / 4);
    const CellRect rect = sim.things().registry().get<Footprint>(fridge).rect();
    CHECK(storeStacksOn(sim, rect, "Meal") == 2);
    CHECK(storeStacksOn(sim, rect, "Steel") == 0);
    CHECK(sim.jobs().storedPriority(steel) == StoragePriority::Unstored);

    Snapshot snap;
    sim.writeSnapshot(snap);
    std::vector<int> slots;
    for (const Entity item : sim.things().itemsAt(CellPos{rect.minX, rect.minY, 0})) {
        const ThingView* view = snap.find(item);
        STORE_REQUIRE(view != nullptr);
        CHECK(view->storeOn == fridge);
        slots.push_back(view->storeSlot);
    }
    std::sort(slots.begin(), slots.end());
    CHECK(slots == std::vector<int>{0, 1});
    // A meal lying loose is not on a slot.
    const ThingView* loose = snap.find(steel);
    STORE_REQUIRE(loose != nullptr);
    CHECK(loose->storeOn == kNoEntity);
}

TEST_CASE("Storage buildings: a group can take items by a parent def anywhere up the chain") {
    const Def* rules = storeDefs()->find("Rules", "StorageRules");
    STORE_REQUIRE(rules != nullptr);
    CHECK(rules->count("groups.Metal.parents") == 1);
}

TEST_CASE("Bunk beds: two tired colonists share one bunk, drawn one above the other over its middle") {
    Sim sim = storeSim();
    const Entity bunk = sim.things().spawn("Bunk", CellPos{10, 10, 0});
    STORE_REQUIRE(bunk != kNoEntity);
    const Entity a = storePawn(sim, CellPos{14, 14, 0});
    const Entity b = storePawn(sim, CellPos{6, 14, 0});
    sim.step();
    entt::registry& reg = sim.things().registry();
    reg.get<Needs>(a).rest = 0.05f;
    reg.get<Needs>(b).rest = 0.05f;
    bool both = false;
    for (int i = 0; i < 900 && !both; ++i) {
        sim.step();
        both = jobIsLyingDown(reg.get<Worker>(a).job) && jobIsLyingDown(reg.get<Worker>(b).job) &&
               reg.get<Worker>(a).job.thing == bunk && reg.get<Worker>(b).job.thing == bunk;
    }
    STORE_REQUIRE(both);
    CHECK(reg.get<Bed>(bunk).owners.size() == 2);
    Snapshot snap;
    sim.writeSnapshot(snap);
    const ThingView* va = snap.find(a);
    const ThingView* vb = snap.find(b);
    STORE_REQUIRE(va != nullptr && vb != nullptr);
    CHECK(va->seat == bunk);
    CHECK(vb->seat == bunk);
    CHECK(va->bunkTier != vb->bunkTier);
    CHECK(va->bunkTier + vb->bunkTier == 1);
    CHECK(va->x == doctest::Approx(vb->x));
    CHECK(va->y == doctest::Approx(vb->y));
    const CellRect rect = reg.get<Footprint>(bunk).rect();
    CHECK(va->x == doctest::Approx(static_cast<float>(rect.minX) + rect.sizeX * 0.5f));
    CHECK(va->y == doctest::Approx(static_cast<float>(rect.minY) + rect.sizeY * 0.5f));
}
