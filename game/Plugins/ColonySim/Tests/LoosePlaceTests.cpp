#include "ColonySim/Loose.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> loosePlaceDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return defs;
}

std::shared_ptr<const loose::Shape> loosePlaceBox(float half) {
    std::vector<loose::V3> p;
    for (int i = 0; i < 8; ++i) p.push_back({(i & 1) != 0 ? half : -half, (i & 2) != 0 ? half : -half, (i & 4) != 0 ? half : -half});
    return std::make_shared<loose::Shape>(loose::makeShape(p.data(), p.size()));
}

loose::V3 looseThrown(loose::LooseWorld& w, const loose::V3& from, const loose::V3& speed) {
    loose::Lump t;
    t.shape = loosePlaceBox(0.12f);
    t.kind = loose::Kind::Wood;
    t.kg = 6.0f;
    t.at = from;
    const loose::Id id = w.add(t);
    w.setEye(from);
    w.fling(id, speed, {});
    for (int i = 0; i < 600; ++i) w.step(1.0f / 60.0f);
    CHECK(w.still(id));
    return w.middle(id);
}

}  // namespace

TEST_CASE("loose place: things lie on the ground and on the floor they fell on, and walls stop them") {
    Sim sim(SimSettings{11, 48, 0, 0, true}, loosePlaceDefs());
    Map& map = sim.editMap();
    for (int y = 8; y < 32; ++y) {
        for (int x = 8; x < 32; ++x) {
            map.setTerrain(CellPos{x, y, 0}, Terrain::Soil);
            map.setTrunk(CellPos{x, y, 0}, 0.0f);
        }
    }
    for (int y = 12; y < 26; ++y) sim.things().spawn("Wall", CellPos{20, y, 0}, 1);
    for (int y = 14; y < 18; ++y) {
        for (int x = 12; x < 18; ++x) CHECK(map.setUpperFloor(CellPos{x, y, 1}, true));
    }
    loose::LooseWorld w(loose::readRules(sim.defs()));
    const Entity wall = map.buildingAt(CellPos{20, 20, 0});
    CHECK(wall != kNoEntity);
    w.setPlace(loose::mapPlace(map, {}, [](Entity) { return true; }));

    // On the ground: its underside at the ground, not in it.
    const float land = map.heightAt(12.5f, 22.5f);
    const loose::V3 down = looseThrown(w, {12.5f, 22.5f, land + 1.0f}, {});
    CHECK(down.z == doctest::Approx(map.heightAt(down.x, down.y) + 0.12f).epsilon(0.05));

    // Upstairs it stays upstairs (it used to fall through to the ground); under that floor it lies on the ground.
    const float over = map.heightAt(15.0f, 16.0f, 1);
    const loose::V3 up = looseThrown(w, {15.0f, 16.0f, over + 0.8f}, {});
    CHECK(up.z > over + 0.05f);
    const loose::V3 under = looseThrown(w, {15.0f, 16.0f, map.heightAt(15.0f, 16.0f) + 1.0f}, {});
    CHECK(under.z < over - 2.0f);

    // Thrown at a wall it stays on its own side, and comes to lie nearer than the wall's cell edge: the wall is thin.
    const loose::V3 hit = looseThrown(w, {18.0f, 20.5f, map.heightAt(18.0f, 20.5f) + 0.5f}, {9.0f, 0.0f, 1.0f});
    CHECK(hit.x < 20.5f - 0.125f);
    // Over the top of nothing: with no wall there it flies on.
    const loose::V3 past = looseThrown(w, {18.0f, 10.0f, map.heightAt(18.0f, 10.0f) + 0.5f}, {9.0f, 0.0f, 1.0f});
    CHECK(past.x > 20.5f);
}
