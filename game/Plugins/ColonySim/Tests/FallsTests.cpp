// Falls (sneed 2026-12-23, docs/design/falls.md): a very high one kills, deep water takes any, and a talent's extra metres
// move both heights; for whoever steps off an edge and for whoever is flung.
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Falls.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> fallsDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A map with deep water on it and dry ground beside it, and a pawn.
struct FallsStage {
    std::unique_ptr<Sim> sim;
    CellPos wet{-1, -1, 0}, dry{-1, -1, 0};
    Entity pawn = kNoEntity;

    FallsStage() {
        for (uint64_t seed = 1; seed < 40 && wet.x < 0; ++seed) {
            sim = std::make_unique<Sim>(SimSettings{seed, 128, 0, 0, false}, fallsDefs());
            for (int y = 8; y < 120 && wet.x < 0; ++y) {
                for (int x = 8; x < 120 && wet.x < 0; ++x) {
                    bool deep = true;
                    for (int d = -2; d <= 2; ++d) {
                        deep = deep && sim->falls().softAt(static_cast<float>(x + d) + 0.5f, static_cast<float>(y) + 0.5f, 0) &&
                               sim->falls().softAt(static_cast<float>(x) + 0.5f, static_cast<float>(y + d) + 0.5f, 0);
                    }
                    if (deep) {
                        wet = CellPos{x, y, 0};
                    }
                }
            }
        }
        for (int y = 20; y < 108 && dry.x < 0; ++y) {
            for (int x = 20; x < 108 && dry.x < 0; ++x) {
                bool open = true;
                for (int dy = -3; dy <= 3; ++dy) {
                    for (int dx = -3; dx <= 3; ++dx) {
                        const CellPos c{x + dx, y + dy, 0};
                        open = open && sim->map().walkable(c) && sim->map().waterDepthAt(static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f) <= 0.0f;
                    }
                }
                if (open) {
                    dry = CellPos{x, y, 0};
                }
            }
        }
        for (int dy = -3; dy <= 3 && dry.x >= 0; ++dy) {
            for (int dx = -3; dx <= 3; ++dx) {
                sim->plants().remove(CellPos{dry.x + dx, dry.y + dy, 0});
            }
        }
        pawn = sim->things().spawn(fallsDefs()->idOf("Things", "Human"), dry);
    }

    bool dead() const { return sim->things().registry().get<Health>(pawn).dead; }
    // Lets it fall from `up` metres over a cell and waits until it is down.
    void drop(CellPos over, float up) {
        const float x = static_cast<float>(over.x) + 0.5f;
        const float y = static_cast<float>(over.y) + 0.5f;
        Position& pos = sim->things().registry().get<Position>(pawn);
        pos.x = x;
        pos.y = y;
        CHECK(sim->parkour().dropFrom(pawn, x, y, sim->map().heightAt(x, y) + up, 0.0f, 0.0f, sim->time().steps));
        for (int i = 0; i < 300 && sim->things().registry().all_of<Traverse>(pawn); ++i) {
            sim->step();
        }
    }
    void fling(CellPos over, float up) {
        Position& pos = sim->things().registry().get<Position>(pawn);
        pos.x = static_cast<float>(over.x) + 0.5f;
        pos.y = static_cast<float>(over.y) + 0.5f;
        CHECK(sim->thrown().fling(pawn, 0.0f, 0.0f, 0.0f, up, ThrowCause::Flight, kNoEntity));
        for (int i = 0; i < 600 && sim->thrown().flying(pawn); ++i) {
            sim->step();
        }
    }
};

}  // namespace

TEST_CASE("falls: the hurt grows with the height, and a talent's metres move the safe and the deadly height") {
    FallsStage s;
    FallRule& rule = s.sim->falls();
    CHECK_FALSE(rule.hard(s.pawn, 4.9f));
    CHECK(rule.hurt(s.pawn, 4.9f).blunt == 0.0f);
    CHECK(rule.hurt(s.pawn, 7.0f).blunt == doctest::Approx(12.0f));
    CHECK_FALSE(rule.deadly(s.pawn, 24.0f));
    CHECK(rule.hurt(s.pawn, 26.0f).deadly);
    rule.setSpare([&s](Entity e) { return e == s.pawn ? 10.0f : 0.0f; });
    CHECK_FALSE(rule.hard(s.pawn, 14.0f));
    CHECK(rule.hurt(s.pawn, 17.0f).blunt == doctest::Approx(12.0f));
    CHECK_FALSE(rule.deadly(s.pawn, 34.0f));
    CHECK(rule.deadly(s.pawn, 36.0f));
    CHECK(rule.hard(kNoEntity, 14.0f));
}

TEST_CASE("falls: stepping off a very high edge kills on land, and not over deep water") {
    FallsStage high;
    CHECK(high.wet.x >= 0);
    CHECK(high.dry.x >= 0);
    high.drop(high.wet, 90.0f);
    CHECK_FALSE(high.dead());
    CHECK(high.sim->things().registry().get<Health>(high.pawn).injuries.empty());
    high.drop(high.dry, 8.0f);
    CHECK_FALSE(high.dead());
    CHECK_FALSE(high.sim->things().registry().get<Health>(high.pawn).injuries.empty());
    FallsStage land;
    land.drop(land.dry, 60.0f);
    CHECK(land.dead());
}

TEST_CASE("falls: a flung body dies of a very high fall on land, and not in deep water") {
    FallsStage water;
    water.fling(water.wet, 60.0f);
    CHECK_FALSE(water.dead());
    CHECK(water.sim->things().registry().get<Health>(water.pawn).injuries.empty());
    FallsStage land;
    land.fling(land.dry, 60.0f);
    CHECK(land.dead());
}
