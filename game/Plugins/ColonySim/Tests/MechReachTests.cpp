#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include "TestPlants.h"

#include <memory>
#include <string>
#include <vector>

using namespace colony;

// sneed 2026-12-04 ("review all mechs' animations"): the remnant breacher, 0.8 m wide, chased its prey and never swung: its
// big body stopped it against the prey with its middle further off than its claws reach. A big attacker's own flank now
// counts towards its reach, as a big target's did.
namespace {

std::shared_ptr<const DefDatabase> mrDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// Steps until the machine first winds up a swing at its prey (`hurt`: until its blow first wounds it); -1 if never. A
// stunned prey stands; otherwise it runs from the machine.
int mrFirstSwing(const char* mech, int steps, bool stunned = true, bool hurt = false) {
    SimSettings settings;
    settings.seed = 7;
    settings.mapSize = 96;
    settings.flatMap = true;
    auto sim = withoutPlants(std::make_unique<Sim>(settings, mrDefs()));
    entt::registry& reg = sim->things().registry();
    const Entity prey = sim->things().spawn("Human", CellPos{40, 40, 0});
    const Entity m = sim->things().spawn(mech, CellPos{46, 40, 0});
    if (prey == kNoEntity || m == kNoEntity) {
        return -2;
    }
    (void)reg.get_or_emplace<Colonist>(prey);
    std::string error;
    sim->fighters().setFaction(m, 2, error);
    sim->fighters().enlist(m, "test: a machine hunting").advances = true;
    for (int i = 0; i < steps; ++i) {
        if (stunned) {
            reg.emplace_or_replace<Stunned>(prey, Stunned{5});
        }
        sim->step();
        if (hurt) {
            HealthReport report;
            if (sim->healthReport(prey, report) && !report.injuries.empty()) {
                return i;
            }
            continue;
        }
        Snapshot snap;
        sim->writeSnapshot(snap);
        const ThingView* v = snap.find(m);
        if (v != nullptr && v->meleePhase == MeleePhase::Windup) {
            return i;
        }
    }
    return -1;
}

}  // namespace

TEST_CASE("mech reach: the wide remnant breacher reaches its prey with its claws and swings") {
    CHECK(mrFirstSwing("Mech_Tunneler", 900) >= 0);
    CHECK(mrFirstSwing("Mech_Tunneler", 2400, true, true) >= 0);  // and its claws land
    CHECK(mrFirstSwing("Mech_Tunneler", 1500, false) >= 0);       // a person running from it is caught and swung at
}

TEST_CASE("mech reach: the remnant reaper still swings at its prey") {
    const int swing = mrFirstSwing("Mech_Scyther", 600);
    CHECK(swing >= 0);
}
