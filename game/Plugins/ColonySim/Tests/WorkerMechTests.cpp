#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// docs/design/worker-mechs.md: the worker machines are shot where their models are, not where a person would stand.
TEST_CASE("Worker machines: hitboxes as tall as their models, legs on the ground, both sides covered") {
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
    CHECK(errors.empty());
    Sim sim(SimSettings{11, 96, 0, 0, true}, std::shared_ptr<const DefDatabase>(db));
    const struct {
        const char* def;
        float low, high;  // the top of the body without aerials, metres
    } kinds[] = {{"Machine_Hauler", 1.05f, 1.30f}, {"Machine_Builder", 1.30f, 1.50f}, {"Machine_Farmhand", 1.20f, 1.40f}, {"Machine_Sweeper", 0.33f, 0.42f}};
    int cell = 20;
    for (const auto& kind : kinds) {
        CAPTURE(kind.def);
        const Entity machine = sim.facilities().makeMachine(sim.defs().idOf("Things", kind.def), CellPos{cell, 40, 0});
        cell += 6;
        std::vector<HitboxView> boxes;
        const bool found = sim.combat().hitboxesOf(machine, boxes);
        CHECK(found);
        if (!found) {
            continue;
        }
        const Position& at = sim.things().registry().get<Position>(machine);
        const float ground = sim.map().heightAt(at.x, at.y);
        float top = -10.0f;
        float bottom = 10.0f;
        for (const HitboxView& b : boxes) {
            CHECK(b.box);
            top = std::max(top, b.az + b.bz - ground);
            bottom = std::min(bottom, b.az - b.bz - ground);
        }
        CHECK(top > kind.low);
        CHECK(top < kind.high);
        CHECK(bottom < 0.06f);
        CHECK(bottom > -0.06f);
        CHECK(boxes.size() >= 13);
    }
}
