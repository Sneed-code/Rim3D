// Smoke and tox gas (docs/design/gas.md).
#include "ColonySim/Apparel.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Gas.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Exceptions are off, so doctest's REQUIRE can't be used: check, and leave the test on failure.
#define GAS_REQUIRE(...)                                   \
    do {                                                   \
        const bool gasOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(gasOk, #__VA_ARGS__);                \
        if (!gasOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> gasTestDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct GasFixture {
    std::unique_ptr<Sim> simPtr;
    Sim& sim;

    GasFixture() : simPtr(std::make_unique<Sim>(SimSettings{7, 64, 0, 0, true, "Human", "Steel", 0}, gasTestDefs())), sim(*simPtr) {
        for (int y = 0; y < sim.map().height(); ++y) {
            for (int x = 0; x < sim.map().width(); ++x) {
                sim.plants().remove(CellPos{x, y, 0});
            }
        }
        sim.setOutdoorOverride(20.0f);
        sim.weather().force("Clear", 400.0);
    }
    Gas& gas() { return sim.gas(); }
    void run(int steps) {
        for (int i = 0; i < steps; ++i) {
            sim.step();
        }
    }
    int toxTotal() const {
        int total = 0;
        for (const auto& [idx, g] : sim.gas().all()) {
            (void)idx;
            total += g.tox;
        }
        return total;
    }
};

}  // namespace

TEST_CASE("Gas: a toxbomb shell fills its blast with tox gas that spreads and thins") {
    GasFixture f;
    ExplodeCommand shell;
    shell.x = 32.5f;
    shell.y = 32.5f;
    shell.radius = 1.9f;
    shell.damage = 0.0f;
    shell.projectile = "Shell_Toxbomb";
    f.sim.submit(shell);
    f.run(1);
    bool burst = false;
    for (const Event& e : f.sim.events()) {
        burst = burst || (e.type == EventType::Explosion && e.struckDef == f.sim.defs().idOf("Projectiles", "Shell_Toxbomb"));
    }
    CHECK(burst);
    // Full in the blast (a cell or two may already have shared with a neighbour this step).
    CHECK(f.gas().density(CellPos{32, 32, 0}, GasKind::Tox) > 120);
    CHECK(f.gas().density(CellPos{33, 32, 0}, GasKind::Tox) > 120);
    CHECK(f.gas().density(CellPos{32, 32, 0}, GasKind::Smoke) == 0);
    const size_t first = f.gas().count();
    CHECK(first >= 9);
    CHECK(first <= 16);
    const int total = f.toxTotal();
    f.run(600);
    CHECK(f.gas().count() > first);   // it spread
    CHECK(f.toxTotal() < total);      // and thinned
    // It all goes in the end.
    f.run(20000);
    CHECK(f.gas().count() == 0);
}

TEST_CASE("Gas: smoke stays where it is put and walls stop gas") {
    GasFixture f;
    // A wall line at x = 40 from y 20 to 44.
    for (int y = 20; y <= 44; ++y) {
        f.sim.things().spawn("Wall", CellPos{40, y, 0});
    }
    CHECK(f.gas().blocks(CellPos{40, 30, 0}));
    CHECK(f.gas().release(GasKind::Smoke, 38.5f, 30.5f, 3.0f) > 0);
    CHECK(f.gas().density(CellPos{40, 30, 0}, GasKind::Smoke) == 0);
    CHECK(f.gas().density(CellPos{41, 30, 0}, GasKind::Smoke) == 0);
    const size_t cells = f.gas().count();
    f.run(300);
    CHECK(f.gas().count() <= cells);  // smoke never spreads
    f.gas().release(GasKind::Tox, 38.5f, 30.5f, 2.0f);
    f.run(2000);
    for (int y = 20; y <= 44; ++y) {
        CHECK(f.gas().density(CellPos{41, y, 0}, GasKind::Tox) == 0);
    }
}

TEST_CASE("Gas: tox gas poisons people, a gas mask cuts it, machines don't care") {
    GasFixture f;
    const Entity bare = f.sim.things().spawn("Human", CellPos{20, 20, 0});
    const Entity masked = f.sim.things().spawn("Human", CellPos{40, 20, 0});
    const Entity mask = f.sim.things().spawn("Apparel_GasMask", CellPos{41, 41, 0});
    entt::registry& reg = f.sim.things().registry();
    std::string why;
    CHECK(f.sim.apparel().putOn(masked, mask, why));
    CHECK(why.empty());
    GAS_REQUIRE(reg.valid(mask));
    CHECK(f.gas().toxicResistance(masked) == doctest::Approx(0.8f));
    CHECK(f.gas().toxicResistance(bare) == 0.0f);
    f.gas().release(GasKind::Tox, 20.5f, 20.5f, 2.5f);
    f.gas().release(GasKind::Tox, 40.5f, 20.5f, 2.5f);
    // Keep both clouds thick for a while.
    for (int i = 0; i < 10; ++i) {
        f.run(60);
        f.gas().release(GasKind::Tox, 20.5f, 20.5f, 2.5f);
        f.gas().release(GasKind::Tox, 40.5f, 20.5f, 2.5f);
    }
    const DefId exposure = f.sim.defs().idOf("Hediffs", "ToxGasExposure");
    const DefId buildup = f.sim.defs().idOf("Hediffs", "ToxicBuildup");
    GAS_REQUIRE(exposure.valid());
    const float bareBuildup = f.sim.health().environmentSeverity(bare, buildup);
    const float maskedBuildup = f.sim.health().environmentSeverity(masked, buildup);
    CHECK(f.sim.health().environmentSeverity(bare, exposure) > 0.5f);
    CHECK(f.sim.health().environmentSeverity(masked, exposure) == 0.0f);
    CHECK(bareBuildup > 0.1f);
    CHECK(maskedBuildup > 0.0f);
    CHECK(maskedBuildup < bareBuildup * 0.3f);
    // Out of the gas the irritation passes.
    f.sim.things().registry().get<Position>(bare).x = 5.5f;
    f.sim.things().registry().get<Position>(bare).y = 5.5f;
    f.run(400);
    CHECK(f.sim.health().environmentSeverity(bare, exposure) == 0.0f);
}

TEST_CASE("Gas: saved and loaded with the game, same hash") {
    GasFixture f;
    f.gas().release(GasKind::Tox, 20.5f, 20.5f, 2.0f);
    f.gas().release(GasKind::Smoke, 30.5f, 30.5f, 3.0f);
    f.run(100);
    const GasSaved before = f.gas().saved();
    const std::vector<uint8_t> bytes = saveSim(f.sim);
    SaveLoadResult loaded = loadSim(bytes, gasTestDefs());
    GAS_REQUIRE(loaded.sim != nullptr);
    const GasSaved after = loaded.sim->gas().saved();
    GAS_REQUIRE(after.cells.size() == before.cells.size());
    for (size_t i = 0; i < after.cells.size(); ++i) {
        CHECK(after.cells[i].cell == before.cells[i].cell);
        CHECK(after.cells[i].gas.tox == before.cells[i].gas.tox);
        CHECK(after.cells[i].gas.smoke == before.cells[i].gas.smoke);
    }
    CHECK(after.releases == before.releases);
}

TEST_CASE("Gas: the snapshot lists the gas cells") {
    GasFixture f;
    f.gas().release(GasKind::Tox, 20.5f, 20.5f, 1.5f);
    f.run(1);
    Snapshot snap;
    f.sim.writeSnapshot(snap);
    CHECK(snap.gas.size() == f.gas().count());
    bool any = false;
    for (const GasView& g : snap.gas) {
        any = any || g.tox > 0;
    }
    CHECK(any);
}

TEST_CASE("Gas: a smoke shell is a screen nobody sees through, gone in about 40 s") {
    GasFixture f;
    ExplodeCommand shell;
    shell.x = 32.5f;
    shell.y = 32.5f;
    shell.radius = 4.9f;
    shell.damage = 0.0f;
    shell.projectile = "Shell_Smoke";
    f.sim.submit(shell);
    f.run(1);
    GAS_REQUIRE(f.gas().density(CellPos{32, 32, 0}, GasKind::Smoke) > 200);
    CHECK(f.gas().hasSmoke());
    const Cover& cover = const_cast<Map&>(f.sim.map()).cover();
    // Across the screen: blocked; beside it: clear; smoke alone, so seen through with `throughSmoke`.
    const Viewpoint west{24.5f, 32.5f, 0, Stance::Standing};
    const Viewpoint east{40.5f, 32.5f, 0, Stance::Standing};
    CHECK(cover.smokeAlong(west, east) > 5.0f);
    CHECK_FALSE(cover.lineOfSight(west, east));
    CHECK(cover.lineOfSight(west, east, true));
    CHECK(cover.lineOfSight(Viewpoint{24.5f, 45.5f, 0, Stance::Standing}, Viewpoint{40.5f, 45.5f, 0, Stance::Standing}));
    // Someone standing in it right next to you is seen.
    CHECK(cover.lineOfSight(Viewpoint{32.5f, 32.5f, 0, Stance::Standing}, Viewpoint{33.5f, 32.5f, 0, Stance::Standing}));
    // Still a screen after 30 s (900 steps at 1x), gone by 45 s.
    f.run(900);
    CHECK_FALSE(cover.lineOfSight(west, east));
    f.run(450);
    CHECK_FALSE(f.gas().hasSmoke());
    CHECK(cover.lineOfSight(west, east));
}
