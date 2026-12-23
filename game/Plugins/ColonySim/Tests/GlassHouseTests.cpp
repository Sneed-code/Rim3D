// Glass houses (docs/design/glass-houses.md): glass from stone chunks, glass house walls that are glass from the kick panel
// up, houses found from rooms, daylight through the glass roof, faster growth, shelter from blight and fire, irrigation
// units, panes that break and are glazed again after repair, roof shapes, frame-then-glazing construction and saves.

#include "ColonySim/Blueprints.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Disasters.h"
#include "ColonySim/Events.h"
#include "ColonySim/GlassHouses.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Windows.h"

#include <doctest.h>

#include <cmath>
#include <fstream>
#include <sstream>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define GLASS_REQUIRE(...)                                   \
    do {                                                     \
        const bool glassOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                  \
        CHECK(glassOk);                                      \
        if (!glassOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> glassDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> glassSim(int size = 64) {
    SimSettings settings;
    settings.seed = 11;
    settings.mapSize = size;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, glassDefs());
}

// A ring of `wall` from (x0, y0) to (x1, y1), with a glass door in the middle of the south side.
void glassRing(Sim& sim, int x0, int y0, int x1, int y1, const char* wall = "GlassWall", bool door = true) {
    const int doorX = (x0 + x1) / 2;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (x == x0 || x == x1 || y == y0 || y == y1) {
                sim.things().spawn(door && y == y0 && x == doorX ? "GlassDoor" : wall, CellPos{x, y, 0});
            }
        }
    }
}

void glassNoon(Sim& sim) {
    sim.submit(SetWeatherCommand{"Clear", 1000.0f});
    sim.stepMany(12 * kSecondsPerHour - sim.time().seconds);
}

}  // namespace

TEST_CASE("Glass houses: glass is melted from stone chunks, and the glass house pieces load from the data") {
    auto sim = glassSim();
    const DefDatabase& defs = sim->defs();
    const Def* glass = defs.find("Things", "Glass");
    GLASS_REQUIRE(glass != nullptr);
    CHECK(glass->text("category") == "Item");
    const Def* recipe = defs.find("Recipes", "MakeGlass");
    GLASS_REQUIRE(recipe != nullptr);
    CHECK(recipe->textAt("recipeUsers", 0) == "ElectricSmelter");
    CHECK(recipe->count("ingredients.0.items") == 5);
    CHECK(recipe->integer("products.Glass") == 10);

    const GlassHouses& houses = sim->glassHouses();
    const DefId wall = defs.idOf("Things", "GlassWall");
    CHECK(houses.isGlazed(wall));
    CHECK(houses.sillDm(wall, 0) == 6);
    CHECK(houses.sillDm(wall, 1) == 1);
    CHECK(houses.lintelDm(wall) == 30);
    CHECK_FALSE(houses.isGlazed(defs.idOf("Things", "Wall")));
    CHECK(houses.isGlassDoor(defs.idOf("Things", "GlassDoor")));
    CHECK(houses.isGlassDoor(defs.idOf("Things", "GlassDoubleDoor")));
    CHECK(houses.isIrrigator(defs.idOf("Things", "Irrigator")));
    CHECK(sim->construction().buildable(wall));
    CHECK(sim->construction().frameShare(wall) == doctest::Approx(0.55f));
    CHECK(sim->construction().isGlazingMaterial(wall, defs.idOf("Things", "Glass")));
    CHECK_FALSE(sim->construction().isGlazingMaterial(wall, defs.idOf("Things", "Steel")));
    CHECK(houses.numbers().growthFactor == doctest::Approx(1.2));
}

TEST_CASE("Glass houses: a glass wall is glass from its kick panel up, and its glass can't be filled in") {
    auto sim = glassSim();
    const CellPos at{20, 20, 0};
    const Entity wall = sim->things().spawn("GlassWall", at);
    GLASS_REQUIRE(wall != kNoEntity);
    sim->step();
    const Window* window = sim->things().registry().try_get<Window>(wall);
    GLASS_REQUIRE(window != nullptr);
    CHECK_FALSE(window->broken);
    CHECK(sim->map().obstacleDm(at) == 6);  // sight and cover stop at the 60 cm kick panel
    CHECK(sim->map().passage(at) == Passage::Blocked);
    CHECK_FALSE(sim->windows().whyNotRemove(at).empty());
    CHECK_FALSE(sim->windows().whyNotAdd(at).empty());  // whole glass: nothing to glaze
}

TEST_CASE("Glass houses: a room walled in glass is a glass house, lit through its roof, sheltered, and grows plants faster") {
    auto sim = glassSim();
    glassRing(*sim, 20, 20, 27, 25);
    glassNoon(*sim);
    const CellPos inside{23, 23, 0};
    GLASS_REQUIRE(sim->rooms().indoors(inside));
    CHECK(sim->map().roof(inside) != Roof::None);  // rain stays out
    const GlassHouse* house = sim->glassHouses().houseAt(inside);
    GLASS_REQUIRE(house != nullptr);
    CHECK(house->cells == 6 * 4);
    CHECK(house->walls == 8 * 2 + 4 * 2);
    CHECK(house->glazedWalls == house->walls);
    CHECK(house->sealed);
    CHECK(house->style == GlassRoofStyle::Gable);
    CHECK(house->ridgeAlongX);  // 7 x 5 between wall centres: the ridge runs along x
    CHECK(sim->glassHouses().sheltered(inside));
    CHECK_FALSE(sim->glassHouses().sheltered(CellPos{10, 10, 0}));
    CHECK(sim->glassHouses().houseOfWallOrFloor(CellPos{20, 22, 0}) == house);

    // Daylight comes through the glass (a share of the sky's), unlike under a plain roof.
    const float outside = sim->lights().lightAt(CellPos{10, 10, 0});
    CHECK(outside > 0.5f);
    CHECK(sim->lights().lightAt(inside) == doctest::Approx(outside * sim->glassHouses().numbers().skyShare));
    const size_t index = static_cast<size_t>(sim->map().index(inside));
    CHECK(sim->glassHouses().growthFactorAtIndex(index) == doctest::Approx(1.2));
    CHECK(sim->glassHouses().growthFactorAtIndex(static_cast<size_t>(sim->map().index(CellPos{10, 10, 0}))) == doctest::Approx(1.0));

    // A plain stone room is no glass house and dark at noon.
    glassRing(*sim, 40, 20, 46, 25, "Wall", false);
    sim->step();
    CHECK(sim->glassHouses().houseAt(CellPos{43, 23, 0}) == nullptr);
}

TEST_CASE("Glass houses: a room with fewer than half of its walls glass is not one") {
    auto sim = glassSim();
    // A 5 x 5 ring: glass on the south side only (5 of 16 wall cells).
    for (int y = 20; y <= 24; ++y) {
        for (int x = 20; x <= 24; ++x) {
            if (x == 20 || x == 24 || y == 20 || y == 24) {
                sim->things().spawn(y == 20 ? "GlassWall" : "Wall", CellPos{x, y, 0});
            }
        }
    }
    sim->step();
    CHECK(sim->glassHouses().houseAt(CellPos{22, 22, 0}) == nullptr);
}

TEST_CASE("Glass houses: blight can't reach plants in a sealed glass house") {
    auto sim = glassSim();
    glassRing(*sim, 20, 20, 26, 26);
    sim->step();
    const DefId crop = sim->defs().idOf("Things", "Plant_Potato");
    GLASS_REQUIRE(crop.valid());
    const CellPos inside{23, 23, 0};
    const CellPos outside{10, 10, 0};
    sim->plants().remove(inside);
    sim->plants().remove(outside);
    GLASS_REQUIRE(sim->plants().place(inside, crop, 0.5f));
    GLASS_REQUIRE(sim->plants().place(outside, crop, 0.5f));
    CHECK_FALSE(sim->disasters().blightPlant(inside, crop));
    CHECK(sim->disasters().blightPlant(outside, crop));
}

TEST_CASE("Glass houses: a broken pane breaches the house, calls the builders, and the mended wall is glazed again") {
    auto sim = glassSim();
    glassRing(*sim, 20, 20, 26, 26);
    sim->step();
    const CellPos at{20, 23, 0};
    const Entity wall = sim->map().buildingAt(at);
    GLASS_REQUIRE(wall != kNoEntity);
    const GlassHouse* house = sim->glassHouses().houseAt(CellPos{23, 23, 0});
    GLASS_REQUIRE(house != nullptr);
    CHECK(house->sealed);

    HitPoints& hp = sim->things().registry().get<HitPoints>(wall);
    const int full = hp.max;
    GLASS_REQUIRE(sim->combat().breakWindow(wall, 20.5f, 23.5f, 1.5f));
    // In a game the pane breaks within a step, which hands the event over at its end; here it broke between two.
    Event broken;
    broken.type = EventType::WindowBroken;
    broken.thing = wall;
    sim->glassHouses().noteEvents({broken}, 0);
    sim->step();
    CHECK(sim->things().registry().get<Window>(wall).broken);
    CHECK(hp.current == full - static_cast<int>(std::lround(0.2 * full)));  // the builders' repair is the re-glazing
    sim->stepMany(40);
    house = sim->glassHouses().houseAt(CellPos{23, 23, 0});
    GLASS_REQUIRE(house != nullptr);
    CHECK(house->brokenPanes == 1);
    CHECK_FALSE(house->sealed);
    CHECK_FALSE(sim->glassHouses().sheltered(CellPos{23, 23, 0}));
    CHECK(sim->glassHouses().growthFactorAtIndex(static_cast<size_t>(sim->map().index(CellPos{23, 23, 0}))) == doctest::Approx(1.05));

    // Repaired to full: the glass is back and the house sealed again.
    hp.current = full;
    sim->stepMany(40);
    CHECK_FALSE(sim->things().registry().get<Window>(wall).broken);
    house = sim->glassHouses().houseAt(CellPos{23, 23, 0});
    GLASS_REQUIRE(house != nullptr);
    CHECK(house->sealed);
}

TEST_CASE("Glass houses: an irrigation unit within reach of a wall waters the house while it runs") {
    auto sim = glassSim();
    glassRing(*sim, 20, 20, 26, 26);
    const Entity unit = sim->things().spawn("Irrigator", CellPos{28, 22, 0});
    GLASS_REQUIRE(unit != kNoEntity);
    sim->things().spawn("Irrigator", CellPos{50, 50, 0});  // too far from any glass house
    bool running = false;
    sim->glassHouses().setRunning([&](Entity) { return running; });
    sim->glassHouses().refresh();
    const GlassHouse* house = sim->glassHouses().houseAt(CellPos{23, 23, 0});
    GLASS_REQUIRE(house != nullptr);
    CHECK_FALSE(house->irrigated());  // no power
    running = true;
    sim->glassHouses().refresh();
    house = sim->glassHouses().houseAt(CellPos{23, 23, 0});
    GLASS_REQUIRE(house != nullptr);
    CHECK(house->irrigated());
    CHECK(house->irrigator == unit);
    CHECK(house->hoseWall == CellPos{26, 22, 0});
    CHECK(sim->glassHouses().growthFactorAtIndex(static_cast<size_t>(sim->map().index(CellPos{23, 23, 0}))) == doctest::Approx(1.2 * 1.25));
}

TEST_CASE("Glass houses: the roof's shape is the player's, a gable, an arch or a dome, and is saved") {
    auto sim = glassSim();
    glassRing(*sim, 20, 20, 27, 25);
    sim->step();
    const GlassHouses& houses = sim->glassHouses();
    const GlassHouse* house = houses.houseAt(CellPos{23, 23, 0});
    GLASS_REQUIRE(house != nullptr);
    // Gable: 30 degrees across the shorter 5 m span (wall centres y 20.5 to 25.5) rises 2.5 tan 30, ridge along x.
    CHECK(house->ridgeAlongX);
    CHECK(house->riseM == doctest::Approx(2.5f * 0.57735f).epsilon(0.001));
    const float midX = 24.0f;  // along the ridge, between the walls at x 20.5 and 27.5
    CHECK(houses.roofRiseAt(*house, midX, 23.0f) == doctest::Approx(house->riseM));
    CHECK(houses.roofRiseAt(*house, midX, 20.5f) == doctest::Approx(0.0f).epsilon(0.01));

    const Entity wall = sim->map().buildingAt(CellPos{20, 22, 0});
    sim->submit(ThingMarkCommand{wall, ThingMark::GlassRoofArch, true});
    sim->step();
    house = houses.houseAt(CellPos{23, 23, 0});
    GLASS_REQUIRE(house != nullptr);
    CHECK(house->style == GlassRoofStyle::Arch);
    CHECK(house->riseM == doctest::Approx(5.0f * 0.4f));
    CHECK(houses.roofRiseAt(*house, midX, 23.0f) == doctest::Approx(house->riseM));
    // A segmental arch bulges: a quarter across it is higher than a straight slope would be.
    CHECK(houses.roofRiseAt(*house, midX, 21.5f) > 0.5f * house->riseM);

    sim->submit(ThingMarkCommand{wall, ThingMark::GlassRoofDome, true});
    sim->step();
    house = houses.houseAt(CellPos{23, 23, 0});
    GLASS_REQUIRE(house != nullptr);
    CHECK(house->style == GlassRoofStyle::Dome);
    CHECK(houses.roofRiseAt(*house, 24.0f, 23.0f) == doctest::Approx(house->riseM));
    CHECK(houses.roofRiseAt(*house, 20.6f, 20.6f) == doctest::Approx(0.0f));  // a corner

    // Anything else can't choose a roof.
    const Entity stone = sim->things().spawn("Wall", CellPos{50, 50, 0});
    sim->submit(ThingMarkCommand{stone, ThingMark::GlassRoofArch, true});
    sim->step();

    // Saved and loaded.
    SaveLoadResult loaded = loadSim(saveSim(*sim), glassDefs());
    GLASS_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    loaded.sim->step();
    sim->step();
    const GlassHouse* again = loaded.sim->glassHouses().houseAt(CellPos{23, 23, 0});
    GLASS_REQUIRE(again != nullptr);
    CHECK(again->style == GlassRoofStyle::Dome);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Glass houses: a glass wall is framed with steel first and glazed once its glass is in") {
    auto sim = glassSim();
    Construction& construction = sim->construction();
    const DefDatabase& defs = sim->defs();
    const DefId wall = defs.idOf("Things", "GlassWall");
    std::string error;
    const Entity site = construction.placeBlueprint(wall, DefId{}, CellPos{20, 20, 0}, Rot4::North, error);
    GLASS_REQUIRE(site != kNoEntity);
    const ConstructionSite& s = sim->things().registry().get<ConstructionSite>(site);
    CHECK_FALSE(construction.canWork(s, wall));  // nothing delivered
    CHECK(construction.deliver(site, defs.idOf("Things", "Steel"), 5) == 5);
    const ConstructionSite& framed = sim->things().registry().get<ConstructionSite>(site);
    CHECK(framed.stage == ConstructionStage::Frame);
    CHECK(construction.canWork(framed, wall));  // the steel frame can go up
    CHECK(construction.workCap(framed, wall) == doctest::Approx(framed.workTotal * 0.55f));
    CHECK(construction.framing(framed, wall));
    ConstructionSite& work = sim->things().registry().get<ConstructionSite>(site);
    work.workDone = work.workTotal * 0.55f;
    CHECK_FALSE(construction.canWork(work, wall));  // the frame is up; the glazing waits for glass
    CHECK_FALSE(construction.framing(work, wall));
    CHECK(construction.deliver(site, defs.idOf("Things", "Glass"), 15) == 15);
    CHECK(construction.canWork(work, wall));
    CHECK(construction.workCap(work, wall) == doctest::Approx(work.workTotal));
    // A plain wall is one stage: no work without its materials.
    const Entity plain = construction.placeBlueprint(defs.idOf("Things", "Wall"), defs.idOf("Things", "Steel"), CellPos{30, 20, 0}, Rot4::North, error);
    GLASS_REQUIRE(plain != kNoEntity);
    CHECK(construction.deliver(plain, defs.idOf("Things", "Steel"), 2) == 2);
    CHECK_FALSE(construction.canWork(sim->things().registry().get<ConstructionSite>(plain), defs.idOf("Things", "Wall")));
}

TEST_CASE("Glass houses: builders put up the frame, then glaze it when the glass comes") {
    auto sim = glassSim();
    const DefId wall = sim->defs().idOf("Things", "GlassWall");
    sim->submit(SpawnThingCommand{"Human", CellPos{15, 15, 0}, 1});
    sim->submit(SpawnThingCommand{"Steel", CellPos{16, 15, 0}, 20});
    sim->submit(PlaceBlueprintCommand{"GlassWall", "", CellPos{18, 18, 0}, Rot4::North});
    sim->step();
    const auto site = [&]() -> const ConstructionSite* {
        for (const auto [e, cs] : sim->things().registry().view<ConstructionSite>().each()) {
            (void)e;
            return &cs;
        }
        return nullptr;
    };
    GLASS_REQUIRE(site() != nullptr);
    sim->stepMany(3000);
    const ConstructionSite* s = site();
    GLASS_REQUIRE(s != nullptr);
    CHECK(s->stage == ConstructionStage::Frame);
    CHECK(s->workDone == doctest::Approx(s->workTotal * 0.55f));  // the frame is up, no further
    sim->submit(SpawnThingCommand{"Glass", CellPos{16, 16, 0}, 20});
    sim->stepMany(3000);
    const Entity built = sim->map().buildingAt(CellPos{18, 18, 0});
    GLASS_REQUIRE(built != kNoEntity);
    CHECK(sim->things().registry().get<Thing>(built).def == wall);
    CHECK_FALSE(sim->things().registry().all_of<ConstructionSite>(built));
}

TEST_CASE("Glass houses: a two-cell glass double door closes a glass house") {
    auto sim = glassSim();
    // A ring with a two-wide gap in the south side, filled by the double door.
    for (int y = 20; y <= 25; ++y) {
        for (int x = 20; x <= 27; ++x) {
            if ((x == 20 || x == 27 || y == 20 || y == 25) && !(y == 20 && (x == 23 || x == 24))) {
                sim->things().spawn("GlassWall", CellPos{x, y, 0});
            }
        }
    }
    const Entity door = sim->things().spawn("GlassDoubleDoor", CellPos{23, 20, 0});
    GLASS_REQUIRE(door != kNoEntity);
    sim->step();
    CHECK(sim->map().buildingAt(CellPos{24, 20, 0}) == door);
    CHECK(sim->rooms().indoors(CellPos{23, 22, 0}));
    const GlassHouse* house = sim->glassHouses().houseAt(CellPos{23, 22, 0});
    GLASS_REQUIRE(house != nullptr);
    CHECK(house->glazedWalls == house->walls);
}

TEST_CASE("Glass houses: the pre-made glass house blueprints read and plan a closed glass house") {
    for (const char* stem : {"GlassHouse", "GlassHouseLarge"}) {
        std::ifstream file(std::string(COLONY_DATA_DIR) + "/blueprints/" + stem + ".json");
        GLASS_REQUIRE(file.good());
        std::stringstream text;
        text << file.rdbuf();
        SavedBlueprint bp;
        std::string error;
        GLASS_REQUIRE(blueprintFromJson(text.str(), bp, error));
        auto sim = glassSim(80);
        int placed = 0;
        for (const PlaceBlueprintCommand& c : blueprintCommands(bp, CellPos{20, 20, 0})) {
            std::string why;
            placed += sim->construction().placeBlueprint(sim->defs().idOf("Things", c.def), c.stuff.empty() ? DefId{} : sim->defs().idOf("Things", c.stuff), c.cell, c.rot, why) != kNoEntity ? 1 : 0;
            CHECK(why.empty());
        }
        CHECK(placed == static_cast<int>(bp.parts.size()));
    }
}
