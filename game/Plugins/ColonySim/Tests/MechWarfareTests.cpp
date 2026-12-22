#include "ColonySim/Combat.h"
#include "ColonySim/Defense.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/MechWarfare.h"
#include "ColonySim/Random.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include "TestPlants.h"

#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define MWT_REQUIRE(...)                                   \
    do {                                                   \
        const bool mwtOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                \
        CHECK(mwtOk);                                      \
        if (!mwtOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

// War machines' domes, EMP and hacking (sneed 2026-12-15, docs/design/mech-warfare.md).
namespace {

std::shared_ptr<const DefDatabase> mwtDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> mwtSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 96;
    settings.flatMap = true;
    return withoutPlants(std::make_unique<Sim>(settings, mwtDefs()));
}

int mwtCount(const Sim& sim, EventType type) {
    int n = 0;
    for (const Event& e : sim.events()) {
        n += e.type == type ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("mech warfare: the bastion and sentinel carry domes, the disruptor is there") {
    const DefDatabase& defs = *mwtDefs();
    const Def& bastion = defs.get(defs.idOf("Things", "Mech_Centurion"));
    CHECK(bastion.number("energyShield.radius") == doctest::Approx(6.0));
    CHECK(bastion.number("energyShield.hp") == doctest::Approx(300.0));
    const Def& sentinel = defs.get(defs.idOf("Things", "Mech_Legionary"));
    CHECK(sentinel.number("energyShield.hp") == doctest::Approx(200.0));
    const DefId disruptorId = defs.idOf("Things", "Mech_Disruptor");
    MWT_REQUIRE(disruptorId.valid());
    const Def& disruptor = defs.get(disruptorId);
    CHECK(disruptor.flag("race.mechanical"));
    CHECK(disruptor.has("empPulse"));
    CHECK(disruptor.has("hack"));
    CHECK(defs.get(defs.idOf("Projectiles", "Shell_EMP")).flag("explosion.emp"));
    CHECK(defs.get(defs.idOf("Projectiles", "Proj_GrenadeEMP")).flag("explosion.emp"));
}

TEST_CASE("mech warfare: a bastion's dome stops a shot from outside and soaks its damage") {
    auto sim = mwtSim(11);
    entt::registry& reg = sim->things().registry();
    const Entity bastion = sim->things().spawn("Mech_Centurion", CellPos{50, 40, 0});
    const Entity shooter = sim->things().spawn("Human", CellPos{30, 40, 0});
    std::string error;
    MWT_REQUIRE(sim->fighters().setFaction(bastion, 2, error));
    reg.emplace_or_replace<Stunned>(shooter, Stunned{1000});  // it doesn't shoot on its own
    sim->step();
    MWT_REQUIRE(reg.all_of<EnergyShield>(bastion));
    const float full = reg.get<EnergyShield>(bastion).hp;
    CHECK(full == doctest::Approx(300.0f));
    {
        Snapshot snap;
        sim->writeSnapshot(snap);
        const ThingView* view = snap.find(bastion);
        MWT_REQUIRE(view != nullptr);
        CHECK(view->domeRadius == doctest::Approx(6.0f));
        CHECK(view->domeUp);
        CHECK(view->domeFill == doctest::Approx(1.0f));
    }
    const float ground = sim->map().heightAt(50.5f, 40.5f);
    Rng rng(7);
    const DefId rifle = sim->defs().idOf("Things", "Gun_AssaultRifle");
    MWT_REQUIRE(rifle.valid());
    const Entity shot = sim->combat().fireFrom(shooter, rifle, 30.5f, 40.5f, ground + 1.4f, 0, CellPos{30, 40, 0}, 50.5f,
                                               40.5f, ground + 1.2f, 0.0f, rng);
    MWT_REQUIRE(shot != kNoEntity);
    int blocked = 0;
    for (int i = 0; i < 120 && blocked == 0; ++i) {
        sim->step();
        blocked += mwtCount(*sim, EventType::DomeBlocked);
    }
    CHECK(blocked == 1);
    CHECK(reg.get<EnergyShield>(bastion).hp < full);
    HealthReport report;
    CHECK((sim->healthReport(bastion, report) && report.injuries.empty()));
}

TEST_CASE("mech warfare: an EMP shell stuns machines and turrets and drops domes") {
    auto sim = mwtSim(12);
    entt::registry& reg = sim->things().registry();
    const Entity bastion = sim->things().spawn("Mech_Centurion", CellPos{40, 40, 0});
    const Entity turret = sim->things().spawn("Turret_Mini", CellPos{42, 40, 0});
    const Entity person = sim->things().spawn("Human", CellPos{39, 42, 0});
    std::string error;
    MWT_REQUIRE(sim->fighters().setFaction(bastion, 2, error));
    sim->step();
    MWT_REQUIRE(reg.all_of<EnergyShield>(bastion));
    Explosion ex;
    ex.x = 41.0f;
    ex.y = 40.5f;
    ex.z = sim->map().heightAt(41.0f, 40.5f);
    ex.radius = 3.5f;
    ex.damage = 0.0f;
    ex.damageType = sim->defs().idOf("DamageTypes", "Bomb");
    ex.sourceDef = sim->defs().idOf("Projectiles", "Shell_EMP");
    sim->combat().explode(ex);
    CHECK(reg.all_of<Stunned>(bastion));
    CHECK(reg.all_of<Stunned>(turret));
    CHECK_FALSE(reg.all_of<Stunned>(person));  // EMP leaves flesh alone
    CHECK(reg.get<EnergyShield>(bastion).downLeft > 0);
    // The dome comes back full once its recharge has passed.
    sim->stepMany(25 * 30);
    CHECK(reg.get<EnergyShield>(bastion).downLeft == 0);
    CHECK(reg.get<EnergyShield>(bastion).hp == doctest::Approx(300.0f));
}

TEST_CASE("mech warfare: a disruptor hacks an enemy turret and pulses at a machine close by") {
    auto sim = mwtSim(13);
    entt::registry& reg = sim->things().registry();
    const Entity disruptor = sim->things().spawn("Mech_Disruptor", CellPos{40, 40, 0});
    const Entity turret = sim->things().spawn("Turret_Mini", CellPos{58, 40, 0});  // 18 m: hack range, not pulse
    const Entity militor = sim->things().spawn("Mech_Militor", CellPos{45, 40, 0});  // the player's machine, 5 m off
    std::string error;
    MWT_REQUIRE(sim->fighters().setFaction(disruptor, 2, error));
    int hacks = 0;
    int pulses = 0;
    Entity hacked = kNoEntity;
    for (int i = 0; i < 8 * 30; ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            if (e.type == EventType::MechHacked) {
                ++hacks;
                if (hacked == kNoEntity) hacked = e.target;
            }
            if (e.type == EventType::EmpBlast && e.thing == disruptor) {
                ++pulses;
                CHECK(e.count >= 1);
            }
        }
    }
    CHECK(pulses >= 1);
    CHECK(hacks >= 1);
    CHECK((hacked == turret || hacked == militor));
    CHECK((reg.all_of<Stunned>(turret) || reg.all_of<Stunned>(militor)));
}
