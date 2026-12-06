// Batch 20 (sneed 2026-12-06): the cruise missile launcher fires a missile that climbs, flies far out and comes back in
// for a massive blast; a cruise missile fired at the colony from far away; the tunnel wyrm digs in, tunnels under walls
// to its enemy and bursts up beside it; hive props round new mounds; the incinerator's wiki numbers
// (docs/design/artillery.md, monsters.md).

#include "ColonySim/Animals.h"
#include "ColonySim/Artillery.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "TestPlants.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define B20_REQUIRE(...)                                   \
    do {                                                   \
        const bool b20Ok = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(b20Ok, #__VA_ARGS__);                \
        if (!b20Ok) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> b20Defs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> b20Sim(int size = 160) {
    SimSettings settings;
    settings.seed = 20;
    settings.mapSize = size;
    settings.flatMap = true;
    return withoutPlants(std::make_unique<Sim>(settings, b20Defs()));
}

Entity b20Colonist(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    Colonist c;
    c.skills.push_back(SkillRecord{"Shooting", 8});
    sim.things().registry().emplace<Colonist>(pawn, c);
    sim.jobs().addWorker(pawn, {}, false);
    return pawn;
}

void b20Hold(Sim& sim, Entity pawn, float x, float y) {
    entt::registry& reg = sim.things().registry();
    if (reg.valid(pawn) && reg.all_of<Position>(pawn)) {
        reg.get<Position>(pawn).x = x;
        reg.get<Position>(pawn).y = y;
    }
}

Snapshot b20Snap(const Sim& sim) {
    Snapshot snap;
    sim.writeSnapshot(snap);
    return snap;
}

}  // namespace

TEST_CASE("batch 20: the data reads (missile flight, incinerator wiki numbers, burrower, hive props)") {
    const DefDatabase& defs = *b20Defs();
    const DefId gun = defs.idOf("Things", "Gun_Incinerator");
    B20_REQUIRE(gun.valid());
    CHECK(defs.get(gun).number("verbs.0.range") == doctest::Approx(15.9));
    CHECK(defs.get(gun).number("verbs.0.minRange") == doctest::Approx(5.9));
    CHECK(defs.get(gun).number("verbs.0.burstShotCount") == 20);
    CHECK(defs.get(gun).number("stats.mass") == doctest::Approx(3.4));
    const Def& wyrm = defs.get(defs.idOf("Things", "Chitinid_Tunnelwyrm"));
    CHECK(wyrm.has("burrow"));
    const Def& hive = defs.get(defs.idOf("Things", "Hive"));
    CHECK(hive.count("hive.props") == 18);
    for (size_t i = 0; i < hive.count("hive.props"); ++i) {
        CHECK(defs.idOf("Things", hive.textAt("hive.props", i)).valid());
    }
    auto sim = b20Sim();
    const CruiseProfile c = sim->artillery().cruiseOf(sim->defs().idOf("Projectiles", "Bullet_CruiseMissile"));
    CHECK(c.steps == 660);
    CHECK(sim->artillery().cruiseOf(sim->defs().idOf("Projectiles", "Bullet_Shell_HighExplosive")).steps == 0);
}

TEST_CASE("batch 20: a manned cruise missile launcher fires; the missile climbs, flies far out and lands a massive blast") {
    auto sim = b20Sim();
    const Entity launcher = sim->things().spawn("CruiseMissileLauncher", CellPos{20, 20, 0});  // centre (22, 22)
    B20_REQUIRE(launcher != kNoEntity);
    CHECK(sim->jobs().fuel().add(launcher, 1) == 1);
    const Entity gunner = b20Colonist(*sim, CellPos{14, 14, 0});
    sim->step();
    const float ax = 130.0f;
    const float ay = 120.0f;
    sim->submit(ArtilleryCommand{"Aim", launcher, kNoEntity, kNoEntity, ax, ay});
    sim->submit(ArtilleryCommand{"Man", launcher, gunner, kNoEntity, 0.0f, 0.0f});
    int launchedAt = -1;
    int landedAt = -1;
    float topZ = 0.0f;
    float farthest = 0.0f;
    float lx = 0.0f;
    float ly = 0.0f;
    float radius = 0.0f;
    for (int i = 0; i < 1800 && landedAt < 0; ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            if (e.type == EventType::MissileLaunched && e.thing == launcher) {
                launchedAt = i;
                CHECK(e.amount == doctest::Approx(660.0f));
            }
            if (e.type == EventType::Explosion && launchedAt >= 0) {
                landedAt = i;
                lx = e.x;
                ly = e.y;
                radius = e.amount;
            }
        }
        if (launchedAt >= 0) {
            for (const ProjectileView& p : b20Snap(*sim).projectiles) {
                topZ = std::max(topZ, p.z);
                farthest = std::max(farthest, std::hypot(p.x - ax, p.y - ay));
            }
        }
    }
    B20_REQUIRE(launchedAt >= 0);
    B20_REQUIRE(landedAt > 0);
    CHECK(landedAt - launchedAt >= 650);
    CHECK(topZ > 300.0f);         // it climbed off the pad
    CHECK(farthest > 1500.0f);    // and went far out before coming back
    CHECK(std::hypot(lx - ax, ly - ay) <= 3.01f);
    CHECK(radius >= 15.0f);
}

TEST_CASE("batch 20: a cruise missile fired at the colony from far away lands on it") {
    auto sim = b20Sim();
    const Entity c = b20Colonist(*sim, CellPos{80, 80, 0});
    sim->step();
    sim->submit(FireIncidentCommand{"CruiseMissileStrike", 0.0f});
    bool launched = false;
    bool blast = false;
    for (int i = 0; i < 900 && !blast; ++i) {
        sim->step();
        b20Hold(*sim, c, 80.5f, 80.5f);
        for (const Event& e : sim->events()) {
            if (e.type == EventType::MissileLaunched) {
                launched = true;
                CHECK(e.thing == kNoEntity);
            }
            if (e.type == EventType::Explosion && launched) {
                blast = true;
                CHECK(std::hypot(e.x - 80.5f, e.y - 80.5f) < 2.0f);
            }
        }
    }
    CHECK(launched);
    CHECK(blast);
}

TEST_CASE("batch 20: the tunnel wyrm digs in, tunnels under a wall, bursts up beside its enemy, and a save in the tunnel holds") {
    auto sim = b20Sim();
    const Entity colonist = b20Colonist(*sim, CellPos{70, 80, 0});
    const Entity wyrm = sim->things().spawn("Chitinid_Tunnelwyrm", CellPos{30, 80, 0});
    B20_REQUIRE(wyrm != kNoEntity);
    // A wall between them, with no way round near.
    for (int y = 40; y <= 120; ++y) {
        sim->things().spawn("Wall", CellPos{50, y, 0});
    }
    sim->step();
    CHECK(sim->animals().enrage(wyrm, AnimalTemper::Manhunter, colonist));
    bool dived = false;
    bool under = false;
    bool saved = false;
    for (int i = 0; i < 1200 && !under; ++i) {
        sim->step();
        b20Hold(*sim, colonist, 70.5f, 80.5f);
        for (const Event& e : sim->events()) {
            dived = dived || (e.type == EventType::BurrowDived && e.thing == wyrm);
        }
        under = !sim->things().spawned(wyrm);
    }
    CHECK(dived);
    B20_REQUIRE(under);
    sim->stepMany(20);
    b20Hold(*sim, colonist, 70.5f, 80.5f);
    B20_REQUIRE(b20Snap(*sim).burrows.size() == 1);
    CHECK(b20Snap(*sim).burrows[0].id == wyrm);
    // Saved and loaded in the tunnel: it carries on.
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, b20Defs());
    B20_REQUIRE(loaded.sim != nullptr);
    Sim& b = *loaded.sim;
    saved = true;
    CHECK_FALSE(b.things().spawned(wyrm));
    bool emerged = false;
    float ex = 0.0f;
    float ey = 0.0f;
    for (int i = 0; i < 1200 && !emerged; ++i) {
        b.step();
        b20Hold(b, colonist, 70.5f, 80.5f);
        for (const Event& e : b.events()) {
            if (e.type == EventType::BurrowEmerged && e.thing == wyrm) {
                emerged = true;
                ex = e.x;
                ey = e.y;
            }
        }
    }
    CHECK(saved);
    B20_REQUIRE(emerged);
    CHECK(b.things().spawned(wyrm));
    CHECK(ex > 51.0f);  // on the colonist's side of the wall
    CHECK(std::hypot(ex - 70.5f, ey - 80.5f) < 3.0f);
    CHECK(b.animals().emergences() >= 1);
}

TEST_CASE("batch 20: a new brood mound scatters hive props round it") {
    auto sim = b20Sim();
    // A roofed patch of open ground, as a hive likes.
    int props = 0;
    const Entity hive = sim->monsters().spawnHive(CellPos{80, 80, 0});
    B20_REQUIRE(hive != kNoEntity);
    for (const auto [e, thing] : sim->things().registry().view<const Thing>().each()) {
        if (sim->defs().get(thing.def).flag("hiveProp")) {
            ++props;
        }
    }
    CHECK(props >= 1);
    CHECK(props <= 4);
}
