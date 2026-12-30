// The meteor spell (sneed 2026-12-28, docs/design/abilities.md "Meteor"): when it comes, what it goes through, what it leaves.

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Meteors.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> meteorTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        CHECK(errors.empty());
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct MeteorScene {
    std::unique_ptr<Sim> sim;
    int punches = 0, impacts = 0, lumps = 0, blasts = 0;

    MeteorScene() {
        sim = std::make_unique<Sim>(SimSettings{7, 128, 0, 0, true}, meteorTestDefs());
        for (int y = 0; y < 128; ++y) {
            for (int x = 0; x < 128; ++x) {
                sim->plants().remove(CellPos{x, y, 0});
            }
        }
    }
    entt::registry& reg() const { return sim->things().registry(); }
    void run(int steps) {
        for (int i = 0; i < steps; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                punches += e.type == EventType::Spell && e.message == "punch" ? 1 : 0;
                impacts += e.type == EventType::Spell && e.message == "impact" ? 1 : 0;
                lumps += e.type == EventType::Spell && e.message == "lump" ? 1 : 0;
                blasts += e.type == EventType::Explosion ? 1 : 0;
            }
        }
    }
    uint32_t call(float x, float y, uint32_t seed = 5, float seconds = 7.0f) const {
        return sim->meteors().call(kNoEntity, x, y, 0, 0.0f, 1.0f, seconds, 12.0f, 150.0f, "Meteor", seed);
    }
    // A house of `storeys` floors, x0..x0+size-1, with a flat roof on top.
    void house(int x0, int y0, int size, int storeys) const {
        std::vector<CellPos> roof;
        for (int level = 0; level < storeys; ++level) {
            for (int y = y0; y < y0 + size; ++y) {
                for (int x = x0; x < x0 + size; ++x) {
                    const CellPos c{x, y, level};
                    if (level > 0) {
                        CHECK(const_cast<Map&>(sim->map()).setUpperFloor(c, true));
                    }
                    if (x == x0 || y == y0 || x == x0 + size - 1 || y == y0 + size - 1) {
                        CHECK(sim->things().spawn("Wall", c) != kNoEntity);
                    }
                    if (level == storeys - 1) {
                        roof.push_back(c);
                    }
                }
            }
        }
        sim->rooms().addThinRoofs(roof);
    }
    int upperFloors(int x0, int y0, int size, int level) const {
        int n = 0;
        for (int y = y0; y < y0 + size; ++y) {
            for (int x = x0; x < x0 + size; ++x) {
                n += sim->map().upperFloor(CellPos{x, y, level}) ? 1 : 0;
            }
        }
        return n;
    }
};

}  // namespace

TEST_CASE("meteor: it falls as fast as the air allows and strikes after seven seconds where it was called") {
    const float v = meteor::terminal(1.2f);
    CHECK(v > 280.0f);
    CHECK(v < 340.0f);
    CHECK(meteor::terminal(0.3f) == doctest::Approx(0.5f * v).epsilon(0.01));
    MeteorScene s;
    CHECK(s.call(64.5f, 64.5f) != 0);
    const MeteorFall m = s.sim->meteors().all().front();
    CHECK(std::sqrt(m.dirX * m.dirX + m.dirY * m.dirY + m.dirZ * m.dirZ) == doctest::Approx(1.0f));
    float x = 0.0f, y = 0.0f, z = 0.0f;
    meteor::at(m, 0.0f, x, y, z);
    CHECK(z > m.z + 1500.0f);  // high above
    s.run(208);
    CHECK(s.impacts == 0);
    s.run(4);
    CHECK(s.impacts == 1);
    CHECK(s.blasts == 1);
    CHECK(s.sim->meteors().all().size() == 1);
    if (!(s.sim->meteors().all().size() == 1)) {
        return;
    }
    CHECK(std::hypot(s.sim->meteors().all().front().x - 64.5f, s.sim->meteors().all().front().y - 64.5f) < 0.5f);
    s.run(120);
    CHECK(s.lumps > 8);
    CHECK(s.sim->fire().count() > 0);
    s.run(200);
    CHECK(s.sim->meteors().all().empty());
}

TEST_CASE("meteor: it leaves a hollow with a rim, a save keeps it, and nothing under a standing wall moves") {
    MeteorScene s;
    const Map& map = s.sim->map();
    const Entity wall = s.sim->things().spawn("Wall", CellPos{71, 64, 0});
    CHECK(wall != kNoEntity);
    if (!(wall != kNoEntity)) {
        return;
    }
    const float middle = map.groundHeight(CellPos{64, 64, 0}), far = map.groundHeight(CellPos{80, 64, 0});
    const float under = map.groundHeight(CellPos{71, 64, 0});
    CHECK(s.call(64.0f, 64.0f) != 0);
    s.run(215);
    CHECK(map.groundHeight(CellPos{64, 64, 0}) < middle - 1.1f);
    CHECK(map.groundHeight(CellPos{80, 64, 0}) == far);
    if (s.sim->things().exists(wall)) {
        CHECK(map.groundHeight(CellPos{71, 64, 0}) == under);
    }
    int raised = 0;
    for (int i = 0; i < 24; ++i) {
        const float turn = 0.2618f * static_cast<float>(i);
        const CellPos c{static_cast<int>(std::lround(64.0f + 5.0f * std::cos(turn))), static_cast<int>(std::lround(64.0f + 5.0f * std::sin(turn))), 0};
        raised += map.groundHeight(c) > middle + 0.05f ? 1 : 0;
    }
    CHECK(raised > 12);
    // Somebody can still walk down into it and out again.
    CHECK(map.walkable(CellPos{64, 64, 0}));
    const SaveLoadResult again = loadSim(saveSim(*s.sim), meteorTestDefs());
    CHECK(again.sim != nullptr);
    if (!(again.sim != nullptr)) {
        return;
    }
    CHECK(again.sim->map().groundHeight(CellPos{64, 64, 0}) == doctest::Approx(map.groundHeight(CellPos{64, 64, 0})).epsilon(0.0001));
    CHECK(again.sim->stateHash() == s.sim->stateHash());
}

TEST_CASE("meteor: a roof and two upper floors don't hold it, each has a hole in it and it is smaller for them") {
    MeteorScene s;
    s.house(58, 58, 13, 3);
    s.run(1);
    CHECK(s.sim->rooms().thinRoofCells().size() >= 169);
    if (!(s.sim->rooms().thinRoofCells().size() >= 169)) {
        return;
    }
    const size_t roof = s.sim->rooms().thinRoofCells().size();
    CHECK(s.call(64.5f, 64.5f) != 0);
    s.run(207);
    CHECK(s.punches == 0);  // the roof is nine metres up, one step's way
    s.run(5);
    CHECK(s.punches == 3);
    CHECK(s.impacts == 1);
    CHECK(s.sim->rooms().thinRoofCells().size() < roof);
    CHECK(s.upperFloors(58, 58, 13, 1) < 169 - 4);
    CHECK(s.upperFloors(58, 58, 13, 2) < 169 - 4);
    CHECK_FALSE(s.sim->meteors().all().empty());
    if (s.sim->meteors().all().empty()) {
        return;
    }
    const MeteorFall& m = s.sim->meteors().all().front();
    CHECK(m.whole == doctest::Approx(0.88f * 0.88f * 0.88f).epsilon(0.01));
    CHECK(m.chunks.size() >= 12u + 10u);
    CHECK(s.sim->map().groundHeight(CellPos{64, 64, 0}) < m.z - 0.8f);  // under a house as well, whose ground was levelled for it
    // Lumps that lay on a floor that is gone, or struck a wall, don't hang in the air.
    s.run(150);
    CHECK_FALSE(s.sim->meteors().all().empty());
    for (const MeteorFall& after : s.sim->meteors().all()) {
        for (const MeteorChunk& c : after.chunks) {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            meteor::chunkAt(c, static_cast<float>(after.age), x, y, z);
            const CellPos on{static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), c.level};
            CHECK(c.down);
            CHECK((c.level == 0 || s.sim->map().upperFloor(on)));
            CHECK(z < s.sim->map().heightAt(x, y, c.level) + 1.2f);
        }
    }
}

TEST_CASE("meteor: whoever stands under it dies, whoever is near is thrown, whoever is far is not") {
    MeteorScene s;
    std::vector<Entity> people;
    for (const float x : {64.5f, 70.5f, 90.5f}) {
        const Entity e = s.sim->things().spawn("Human", CellPos{static_cast<int>(x), 64, 0});
        CHECK(e != kNoEntity);
        if (!(e != kNoEntity)) {
            return;
        }
        people.push_back(e);
    }
    CHECK(s.call(64.5f, 64.5f, 5, 1.0f) != 0);
    bool flew = false;
    for (int i = 0; i < 45; ++i) {
        s.run(1);
        flew = flew || (s.reg().valid(people[1]) && s.reg().all_of<Thrown>(people[1]));
    }
    CHECK(flew);
    CHECK((!s.reg().valid(people[0]) || s.reg().get<Health>(people[0]).dead));
    CHECK(s.reg().valid(people[2]));
    if (!(s.reg().valid(people[2]))) {
        return;
    }
    CHECK_FALSE(s.reg().get<Health>(people[2]).dead);
}

TEST_CASE("meteor: those who can see the sky know four seconds before, everybody by its roar") {
    MeteorScene s;
    CHECK(s.call(64.5f, 64.5f) != 0);
    const auto count = [&](bool seen) {
        std::vector<GrenadeDanger> out;
        s.sim->meteors().warn(out);
        return std::count_if(out.begin(), out.end(), [&](const GrenadeDanger& d) { return d.mustSee == seen; });
    };
    s.run(60);
    CHECK(count(true) == 0);
    s.run(45);
    CHECK(count(true) == 1);
    CHECK(count(false) == 0);
    s.run(60);
    CHECK(count(false) == 1);
}

TEST_CASE("meteor: called through the spell it costs 70 mana, takes a short cast and rests two minutes") {
    MeteorScene s;
    const AbilityDef* a = s.sim->abilities().find("Meteor");
    CHECK(a != nullptr);
    if (!(a != nullptr)) {
        return;
    }
    CHECK(a->kind == AbilityKind::Meteor);
    const SpellNumbers* n = s.sim->spells().numbers("Meteor");
    CHECK(n != nullptr);
    if (!(n != nullptr)) {
        return;
    }
    CHECK(n->life == 210);
    CHECK(n->charge <= 45);
    const Def& def = s.sim->defs().get(a->def);
    CHECK(def.number("mana") == 70.0);
    CHECK(def.number("cooldown") == 120.0);
    int level = 0;
    float z = 0.0f;
    std::string why;
    CHECK(s.sim->meteors().canCall(64.5f, 64.5f, level, z, why));
    level = Map::kDeepLevel;
    CHECK_FALSE(s.sim->meteors().canCall(64.5f, 64.5f, level, z, why));

    const Entity caster = s.sim->things().spawn("Human", CellPos{40, 60, 0});
    (void)s.reg().get_or_emplace<Colonist>(caster);
    (void)s.reg().get_or_emplace<Worker>(caster);
    s.run(1);
    s.sim->submit(ControlPawnCommand{caster});
    AbilityCommand c;
    c.action = AbilityAction::Grant;
    c.pawn = caster;
    c.key = "Meteor";
    s.sim->submit(c);
    s.run(1);
    c.action = AbilityAction::Cast;
    c.aimX = 70.5f;
    c.aimY = 60.5f;
    c.aimZ = s.sim->map().heightAt(70.5f, 60.5f);
    s.sim->submit(c);
    int called = -1;
    for (int i2 = 0; i2 < 60 && called < 0; ++i2) {
        s.run(1);
        called = s.sim->meteors().all().empty() ? -1 : i2;
    }
    CHECK(called >= 20);
    // Saved while it falls, and again with its lumps in the air: the same from there on.
    std::unique_ptr<Sim> other;
    for (const int until : {100, 125}) {
        s.run(until);
        const SaveLoadResult loaded = loadSim(saveSim(*s.sim), meteorTestDefs());
        CHECK(loaded.sim != nullptr);
        if (!(loaded.sim != nullptr)) {
            return;
        }
        CHECK(loaded.sim->meteors().all().size() == 1);
        CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    }
    CHECK(s.impacts == 1);
}

TEST_CASE("meteor: the ground it broke up is black, is remembered and is laid over the hollow") {
    MeteorScene s;
    CHECK(s.call(64.0f, 64.0f) != 0);
    s.run(215);
    const std::vector<MeteorScar>& scars = s.sim->meteors().scars();
    CHECK(scars.size() == 1);
    if (scars.size() != 1) {
        return;
    }
    const MeteorScar scar = scars[0];
    CHECK(scar.radius > 3.0f);
    CHECK(s.sim->fire().burnt(CellPos{64, 64, 0}));
    CHECK(s.sim->fire().burnt(CellPos{static_cast<int>(64.0f + scar.radius), 64, 0}));
    CHECK_FALSE(s.sim->fire().burnt(CellPos{64, static_cast<int>(66.0f + 2.8f * scar.radius), 0}));

    const Map& map = s.sim->map();
    const auto height = [&](float x, float y) { return map.heightAt(x, y, 0); };
    const meteor::BrokenSkin skin = meteor::brokenSkin(scar, 0.10f, height, [](float, float) { return true; });
    CHECK(skin.corners.size() > 5000);
    CHECK(skin.triangles.size() % 3 == 0);
    float hottest = 0.0f, highest = 0.0f;
    bool sound = true;
    for (const meteor::BrokenSkin::Corner& c : skin.corners) {
        sound = sound && std::isfinite(c.x + c.y + c.z + c.nx + c.ny + c.nz) && std::hypot(c.x - scar.x, c.y - scar.y) < 3.3f * scar.radius;
        hottest = std::max(hottest, std::max(c.is.skin, c.is.crack));
        highest = std::max(highest, c.z - height(c.x, c.y));
    }
    for (const uint32_t i : skin.triangles) {
        sound = sound && i < skin.corners.size();
    }
    CHECK(sound);
    CHECK(hottest > 0.6f);
    CHECK(highest > 0.08f);  // clods and slabs...
    CHECK(highest < 0.45f);  // ...that nobody wades in
    // Nothing of it where it may not show.
    const meteor::BrokenSkin half = meteor::brokenSkin(scar, 0.10f, height, [&](float x, float) { return x < scar.x; });
    CHECK(half.corners.size() < skin.corners.size());
    bool kept = true;
    for (size_t i = 0; i < half.triangles.size(); ++i) {
        kept = kept && half.corners[half.triangles[i]].x < scar.x + 0.3f;
    }
    CHECK(kept);
}

TEST_CASE("meteor: with friends and buildings spared, one of the player's leaves both alone and still strikes an enemy") {
    for (const bool spare : {true, false}) {
        CAPTURE(spare);
        MeteorScene s;
        s.sim->spares().friends = spare;
        s.sim->spares().built = spare;
        std::vector<Entity> people;
        for (const int x : {20, 63, 65}) {  // who calls it, a friend, an enemy
            people.push_back(s.sim->things().spawn("Human", CellPos{x, 64, 0}, 1));
            (void)s.reg().get_or_emplace<Colonist>(people.back());
        }
        const Entity wall = s.sim->things().spawn("Wall", CellPos{64, 68, 0});
        CHECK(wall != kNoEntity);
        s.sim->step();
        CHECK(s.sim->meteors().call(people[0], 64.5f, 64.5f, 0, 0.0f, 1.0f, 1.0f, 12.0f, 150.0f, "Meteor", 5) != 0);
        s.run(26);
        s.sim->submit(SetFactionCommand{people[2], 3});  // only now, or he runs from it
        s.run(8);
        const auto dead = [&](Entity e) { return !s.reg().valid(e) || s.reg().get<Health>(e).dead; };
        CHECK(dead(people[1]) == !spare);
        CHECK(dead(people[2]));
        CHECK(s.reg().valid(wall) == spare);
        CHECK_FALSE(dead(people[0]));
    }
}
