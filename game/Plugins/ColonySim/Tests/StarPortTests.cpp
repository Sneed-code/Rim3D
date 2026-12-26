// Star ports (sneed 2026-12-15, docs/design/star-port.md): pad slabs joined into landing pads, the fabrication bench
// that builds and mends flying machines on its pad, and the pre-made star port blueprint that comes with the
// "Flying machines" research.

#include "ColonySim/Aircraft.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Blueprints.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Map.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/UpperFloors.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <fstream>
#include <utility>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define STAR_REQUIRE(...)                                  \
    do {                                                   \
        const bool starOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(starOk, #__VA_ARGS__);               \
        if (!starOk) {                                     \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> starDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> starSim() { return std::make_unique<Sim>(SimSettings{11, 96, 0, 0, true}, starDefs()); }

// A 4 x 4 m pad of four slabs with its corner at (40, 40), and the bench beside it (kNoEntity if any failed).
Entity starBuildPad(Sim& sim) {
    for (int x = 40; x <= 42; x += 2) {
        for (int y = 40; y <= 42; y += 2) {
            if (sim.things().spawn("SP_Pad_Plain_A", CellPos{x, y, 0}) == kNoEntity) {
                return kNoEntity;
            }
        }
    }
    return sim.things().spawn("SP_P_FabBench", CellPos{48, 41, 0});
}

const Recipe* starRecipe(Sim& sim, const char* name) { return sim.jobs().bills().recipe(sim.defs().idOf("Recipes", name)); }

// The bench's bill done at once by god mode.
void starMake(Sim& sim, Entity bench, const char* recipe) {
    GodModeCommand on;
    on.action = GodModeAction::On;
    sim.submit(on);
    GodModeCommand make;
    make.action = GodModeAction::Make;
    make.building = bench;
    make.recipe = recipe;
    sim.submit(make);
    sim.step();
}

std::string starReadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

}  // namespace

TEST_CASE("Star ports: slabs side by side make one pad, and the bench works for it") {
    auto sim = starSim();
    const Entity bench = starBuildPad(*sim);
    STAR_REQUIRE(bench != kNoEntity);
    const Recipe* make = starRecipe(*sim, "MakeDroneSkyrider");
    STAR_REQUIRE(make != nullptr);
    StarPad pad;
    STAR_REQUIRE(sim->starPorts().padOf(bench, pad));
    CHECK(pad.cells == 16);
    CHECK(pad.maxX - pad.minX + 1 == 4);
    CHECK(pad.maxY - pad.minY + 1 == 4);
    CHECK(pad.contains(pad.x, pad.y));
    StarPad free;
    CHECK(sim->starPorts().freePadNear(0.0f, 0.0f, 0.0f, free));
    CHECK(sim->starPorts().freePadNear(pad.x, pad.y, 5.0f, free));
    CHECK_FALSE(sim->starPorts().freePadNear(5.0f, 5.0f, 5.0f, free));  // too far

    // A bench with no pad in reach works nothing of the port's.
    const Entity lonely = sim->things().spawn("SP_P_FabBench", CellPos{90, 90, 0});
    STAR_REQUIRE(lonely != kNoEntity);
    std::string why;
    CHECK_FALSE(sim->starPorts().canWork(lonely, *make, &why));
    CHECK_FALSE(why.empty());
}

TEST_CASE("Star ports: a made machine stands on the pad, the pad is then busy, and mending heals it") {
    auto sim = starSim();
    const Entity bench = starBuildPad(*sim);
    STAR_REQUIRE(bench != kNoEntity);
    StarPortSystem& port = sim->starPorts();
    const Recipe* makeP = starRecipe(*sim, "MakeDroneSkyrider");
    const Recipe* mendP = starRecipe(*sim, "RepairAircraft");
    STAR_REQUIRE(makeP != nullptr && mendP != nullptr);
    const Recipe& make = *makeP;
    const Recipe& mend = *mendP;
    CHECK(port.canWork(bench, make));
    CHECK_FALSE(port.canWork(bench, mend));  // nothing to mend yet
    CHECK(sim->jobs().bills().gateOpen(bench, make));

    starMake(*sim, bench, "MakeDroneSkyrider");
    CHECK(port.made() == 1);
    STAR_REQUIRE(sim->aircraft().all().size() == 1);
    const Aircraft machine = sim->aircraft().all().back();
    StarPad pad;
    STAR_REQUIRE(port.padOf(bench, pad));
    CHECK(pad.contains(machine.x, machine.y));
    CHECK(machine.phase == AircraftPhase::Parked);
    CHECK(port.onPad(pad) != nullptr);
    CHECK_FALSE(port.canWork(bench, make));  // the pad is taken
    StarPad free;
    CHECK_FALSE(port.freePadNear(pad.x, pad.y, 0.0f, free));

    CHECK_FALSE(port.canWork(bench, mend));  // not damaged
    sim->aircraft().damage(machine.id, 10.0f, kNoEntity);
    const float hurt = sim->aircraft().find(machine.id)->hp;
    CHECK(port.canWork(bench, mend));
    starMake(*sim, bench, "RepairAircraft");
    CHECK(port.mended() == 1);
    CHECK(sim->aircraft().find(machine.id)->hp > hurt);

}

TEST_CASE("Star ports: the pre-made blueprint reads, comes with its research and only names real defs") {
    SavedBlueprint bp;
    std::string error;
    const bool read = blueprintFromJson(starReadFile(std::string(COLONY_DATA_DIR) + "/blueprints/StarPort.json"), bp, error);
    CHECK_MESSAGE(read, error);
    STAR_REQUIRE(read);
    CHECK(bp.research == "FlyingMachines");
    CHECK(bp.sizeX == 25);
    CHECK(bp.sizeY == 18);
    const DefDatabase& defs = *starDefs();
    CHECK(defs.idOf("Research", bp.research).valid());
    int benches = 0;
    int pads = 0;
    for (const BlueprintPart& part : bp.parts) {
        const DefId id = defs.idOf(part.floor ? "Terrain" : "Things", part.def);
        CHECK_MESSAGE(id.valid(), part.def);
        CHECK(part.x >= 0);
        CHECK(part.y >= 0);
        CHECK(part.x + part.sizeX <= bp.sizeX);
        CHECK(part.y + part.sizeY <= bp.sizeY);
        if (part.def == "SP_P_FabBench") {
            ++benches;
        }
        if (!part.floor && id.valid() && defs.get(id).flag("building.landingPad")) {
            ++pads;
        }
    }
    CHECK(benches == 1);
    CHECK(pads == 64);  // 16 x 16 m of 2 x 2 m slabs

    // The research survives a write and read back.
    SavedBlueprint again;
    STAR_REQUIRE(blueprintFromJson(blueprintToJson(bp), again, error));
    CHECK(again.research == "FlyingMachines");
    CHECK(again.parts.size() == bp.parts.size());
}

// What the Unreal smoke `starport` does, in the sim: the whole port built at once on a flat map (every part goes in and
// nothing hangs unsupported), a shuttle made at its bench stands on the full pad, and two blasts wreck some of it.
TEST_CASE("Star ports: the whole pre-made port builds at once, makes a shuttle on its pad and breaks under blasts") {
    SavedBlueprint bp;
    std::string error;
    STAR_REQUIRE(blueprintFromJson(starReadFile(std::string(COLONY_DATA_DIR) + "/blueprints/StarPort.json"), bp, error));
    Sim sim(SimSettings{42, 128, 0, 0, true}, starDefs());
    const CellPos corner{38, 44, 0};
    std::vector<Entity> inWay;
    for (const auto [e, pos] : sim.things().registry().view<const Position>().each()) {
        if (pos.x >= corner.x - 3 && pos.x <= corner.x + bp.sizeX + 2 && pos.y >= corner.y - 3 && pos.y <= corner.y + bp.sizeY + 2) {
            inWay.push_back(e);
        }
    }
    for (const Entity e : inWay) {
        if (sim.things().spawned(e)) sim.things().destroy(e);
    }
    const DefDatabase& defs = sim.defs();
    Entity bench = kNoEntity;
    int missing = 0;
    std::string firstMissing;
    for (int level = 0; level < 4; ++level) {
        for (int pass = 0; pass < 2; ++pass) {
            for (const BlueprintPart& part : bp.parts) {
                if (part.level != level || part.floor) continue;
                const DefId def = defs.idOf("Things", part.def);
                const bool upper = def.valid() && defs.get(def).flag("building.upperFloor");
                if (upper != (pass == 0)) continue;
                const CellPos at{corner.x + part.x, corner.y + part.y, part.level};
                bool ok = false;
                if (upper) {
                    ok = sim.upperFloors().lay(at, nullptr);
                    if (ok) const_cast<Map&>(sim.map()).setUpperFloorStyle(at, def);
                } else {
                    const Entity made = def.valid() ? sim.things().spawn(def, at, 1, part.rot) : kNoEntity;
                    ok = made != kNoEntity;
                    if (ok && part.def == "SP_P_FabBench") bench = made;
                }
                if (!ok && missing++ == 0) firstMissing = part.def + " at " + std::to_string(part.x) + "," + std::to_string(part.y);
            }
            sim.rooms().update();
        }
    }
    CHECK_MESSAGE(missing == 0, firstMissing);
    CHECK(sim.rooms().unsupportedStructures().empty());
    STAR_REQUIRE(bench != kNoEntity);
    sim.step();

    StarPad pad;
    STAR_REQUIRE(sim.starPorts().padOf(bench, pad));
    CHECK(pad.cells == 256);
    starMake(sim, bench, "MakeShuttleFlyer");
    CHECK(sim.starPorts().made() == 1);
    const Aircraft* on = sim.starPorts().onPad(pad);
    CHECK((on != nullptr && on->phase == AircraftPhase::Parked));

    int wrecked = 0;
    for (const auto& [bx, by] : {std::pair<float, float>{18.5f, 12.5f}, std::pair<float, float>{2.5f, 2.5f}}) {
        ExplodeCommand blast;
        blast.x = static_cast<float>(corner.x) + bx;
        blast.y = static_cast<float>(corner.y) + by;
        blast.radius = 3.0f;
        blast.damage = 2000.0f;
        sim.submit(blast);
    }
    for (int i = 0; i < 180; ++i) {
        sim.step();
        for (const Event& e : sim.events()) wrecked += e.type == EventType::BuildingWrecked ? 1 : 0;
    }
    CHECK(wrecked > 0);
}

// The pre-made vehicle workshop mends what is parked in its bay by the star port's rule (docs/design/vehicle-workshop.md
// "Mending vehicles"): the whole building stands, and a colonist does the work with materials from the floor.
TEST_CASE("Garage: a colonist mends the worst damaged vehicle parked in the workshop's bay, and nothing parked outside or on the roof") {
    SavedBlueprint bp;
    std::string error;
    STAR_REQUIRE(blueprintFromJson(starReadFile(std::string(COLONY_DATA_DIR) + "/blueprints/VehicleWorkshop.json"), bp, error));
    Sim sim(SimSettings{5, 72, 0, 0, true}, starDefs());
    const CellPos corner{20, 20, 0};
    const DefDatabase& defs = sim.defs();
    std::vector<Entity> benches;
    for (int level = 0; level < Map::kLevels; ++level) {
        for (int pass = 0; pass < 2; ++pass) {
            for (const BlueprintPart& part : bp.parts) {
                const DefId def = part.floor ? DefId{} : defs.idOf("Things", part.def);
                if (part.level != level || !def.valid() || defs.get(def).flag("building.upperFloor") != (pass == 0)) continue;
                const CellPos at{corner.x + part.x, corner.y + part.y, part.level};
                if (pass == 0) {
                    sim.upperFloors().lay(at);
                } else {
                    const Entity made = sim.things().spawn(def, at, 1, part.rot);
                    if (part.def == "WS_P_ToolBench" && made != kNoEntity) benches.push_back(made);
                }
            }
            sim.rooms().update();
        }
    }
    CHECK(benches.size() == 4);
    STAR_REQUIRE(!benches.empty());
    const Entity bench = benches.front();
    const Recipe* mend = starRecipe(sim, "RepairVehicle");
    const Recipe* portMend = starRecipe(sim, "RepairAircraft");
    STAR_REQUIRE(mend != nullptr && portMend != nullptr);
    CHECK(mend->repairAircraft == portMend->repairAircraft);  // one rule, one set of numbers
    CHECK(mend->work == portMend->work);

    const StarPortSystem& port = sim.starPorts();
    const auto park = [&](const char* def, float x, float y, float share) {
        uint32_t id = 0;
        std::string why;
        CHECK_MESSAGE(sim.aircraft().spawn(defs.idOf("Things", def), static_cast<float>(corner.x) + x, static_cast<float>(corner.y) + y, 1.5707964f, kPlayerFaction, id, why), why);
        const Aircraft* a = sim.aircraft().find(id);
        if (a != nullptr) sim.aircraft().damage(id, a->hp * (1.0f - share), kNoEntity);
        if (a != nullptr) const_cast<Aircraft*>(a)->z = sim.map().heightAt(a->x, a->y);  // driven in: spawned here it stands on the roof
        return id;
    };
    std::string why;
    CHECK_FALSE(port.canWork(bench, *mend, &why));
    CHECK_FALSE(why.empty());

    // Outside the big roller door and in the side store: near enough, but not in the bay.
    park("Vehicle_Buggy", 13.0f, 18.5f, 0.3f);
    park("Vehicle_Motorcycle", 2.5f, 12.0f, 0.3f);
    sim.step();
    CHECK_FALSE(port.canWork(bench, *mend));
    // On the roof over the bay.
    const uint32_t roof = park("Drone_Skyrider", 13.0f, 11.0f, 0.3f);
    const_cast<Aircraft*>(sim.aircraft().find(roof))->z = sim.map().heightAt(33.0f, 31.0f) + 3.0f * Map::kLevelHeightM;
    sim.stepMany(5);
    CHECK_FALSE(port.canWork(bench, *mend));
    // On the lifts: the worse one first.
    const uint32_t quad = park("Vehicle_QuadBike", 10.0f, 8.5f, 0.8f);
    const uint32_t buggy = park("Vehicle_Buggy", 16.0f, 8.5f, 0.5f);
    sim.stepMany(30);
    for (const Entity e : benches) {
        CHECK(port.canWork(e, *mend));
        STAR_REQUIRE(port.mendable(e) != nullptr);
        CHECK(port.mendable(e)->id == buggy);
    }
    // Another side's isn't ours to mend.
    const_cast<Aircraft*>(sim.aircraft().find(buggy))->faction = kPlayerFaction + 1;
    STAR_REQUIRE(port.mendable(bench) != nullptr);
    CHECK(port.mendable(bench)->id == quad);
    const_cast<Aircraft*>(sim.aircraft().find(buggy))->faction = kPlayerFaction;

    sim.submit(SpawnThingCommand{"Human", CellPos{corner.x + 12, corner.y + 11, 0}, 1});
    sim.step();
    Entity pawn = kNoEntity;
    for (const Event& e : sim.events()) {
        if (e.type == EventType::ThingSpawned) pawn = e.thing;
    }
    STAR_REQUIRE(pawn != kNoEntity);
    Colonist colonist;
    colonist.skills.push_back(SkillRecord{"Crafting", 8, Passion::None, 0.0f, false});
    sim.things().registry().emplace<Colonist>(pawn, std::move(colonist));
    CHECK(sim.things().spawn("Steel", CellPos{corner.x + 9, corner.y + 5, 0}, 50) != kNoEntity);
    CHECK(sim.things().spawn("ComponentIndustrial", CellPos{corner.x + 11, corner.y + 5, 0}, 2) != kNoEntity);
    sim.submit(AddBillCommand{bench, "RepairVehicle", BillMode::Count, 2});
    const float before = sim.aircraft().find(buggy)->hp;
    const float full = sim.aircraft().spec(sim.aircraft().find(buggy)->def)->maxHp;
    for (int i = 0; i < 40000 && port.mended() < 1; ++i) sim.step();
    CHECK(port.mended() == 1);
    CHECK(sim.aircraft().find(buggy)->hp == doctest::Approx(before + 0.25f * full));
    for (int i = 0; i < 40000 && port.mended() < 2; ++i) sim.step();
    CHECK(port.mended() == 2);
    CHECK(sim.aircraft().find(buggy)->hp == doctest::Approx(full));
    CHECK(sim.jobs().bills().stockOf(defs.idOf("Things", "Steel")) == 0);
}
