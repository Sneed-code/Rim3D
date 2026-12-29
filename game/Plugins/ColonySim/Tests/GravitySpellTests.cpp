// The singularity (sneed 2026-12-27, docs/design/abilities.md "Singularity"): what it pulls in, what bends, what breaks, what it lets be.

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Cyclone.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Gravity.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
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

std::shared_ptr<const DefDatabase> wellTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        CHECK(errors.empty());
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct WellScene {
    std::unique_ptr<Sim> sim;
    int blown = 0;

    WellScene() {
        sim = std::make_unique<Sim>(SimSettings{7, 128, 0, 0, true}, wellTestDefs());
        sim->spares().friends = false;  // the people struck here are colonists
        for (int y = 0; y < 128; ++y) {
            for (int x = 0; x < 128; ++x) {
                sim->plants().remove(CellPos{x, y, 0});
            }
        }
    }
    entt::registry& reg() const { return sim->things().registry(); }
    Entity spawn(const char* def, float x, float y) const {
        const Entity e = sim->things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0}, 1);
        CHECK(e != kNoEntity);
        if (e != kNoEntity && !reg().all_of<Footprint>(e)) {
            reg().get<Position>(e).x = x;
            reg().get<Position>(e).y = y;
        }
        return e;
    }
    Entity build(const char* def, const char* stuffName, int x, int y) const {
        const Entity e = sim->things().spawn(def, CellPos{x, y, 0});
        const DefId stuff = sim->defs().idOf("Things", stuffName);
        CHECK(e != kNoEntity);
        CHECK(stuff.valid());
        if (e == kNoEntity || !stuff.valid()) {
            return e;
        }
        reg().emplace_or_replace<BuiltOf>(e, BuiltOf{stuff});
        HitPoints& hp = reg().get<HitPoints>(e);
        hp.max = static_cast<int>(std::lround(static_cast<double>(hp.max) * sim->defs().get(stuff).number("stuffProps.statFactors.maxHitPoints", 1.0)));
        hp.current = hp.max;
        return e;
    }
    std::vector<Entity> house(const char* stuff, int x0, int y0, int size) const {
        std::vector<Entity> walls;
        std::vector<CellPos> roof;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                roof.push_back(CellPos{x0 + x, y0 + y, 0});
                if (x == 0 || y == 0 || x == size - 1 || y == size - 1) {
                    walls.push_back(build("Wall", stuff, x0 + x, y0 + y));
                }
            }
        }
        sim->rooms().addThinRoofs(roof);
        sim->step();
        return walls;
    }
    int standing(const std::vector<Entity>& walls) const {
        return static_cast<int>(std::count_if(walls.begin(), walls.end(), [&](Entity e) { return reg().valid(e) && sim->things().spawned(e); }));
    }
    uint32_t open(float x, float y, Entity caster = kNoEntity) const {
        GravityWell w;
        w.x = x;
        w.y = y;
        w.caster = caster;
        return sim->gravity().open(w);
    }
    void steps(int n) {
        for (int i = 0; i < n; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                blown += e.type == EventType::RoofCollapsed && e.message == "blown" ? 1 : 0;
            }
        }
    }
    // Where a loose thing is, on the ground or in the air.
    float away(Entity e, float x, float y) const {
        if (const FlungBody* b = sim->flung().find(e)) {
            return std::hypot(b->x - x, b->y - y);
        }
        const Position& at = reg().get<Position>(e);
        return std::hypot(at.x - x, at.y - y);
    }
};

}  // namespace

TEST_CASE("singularity: the pull is one smooth formula") {
    GravityWell w;
    w.x = 10.0f;
    w.y = 10.0f;
    w.z = 12.0f;
    CHECK(gravity::fall(w, w.reach) == 0.0f);
    float last = 1.0e6f;
    for (float r = 1.0f; r < w.reach; r += 0.25f) {
        const float now = gravity::fall(w, r);
        CHECK(now < last);
        CHECK(now > 0.0f);
        last = now;
    }
    const GravityPull p = gravity::pullAt(w, 1.0f, 14.0f, 10.0f, 12.0f);
    CHECK(p.x < 0.0f);
    CHECK(std::fabs(p.y) < 1.0e-5f);
    CHECK(gravity::reachOf(w, 8.0f) > 5.0f);
    CHECK(gravity::reachOf(w, 8.0f) < 10.0f);
    CHECK(gravity::strength(0.0f, 8.0f) == 0.0f);
    CHECK(gravity::strength(4.0f, 8.0f) == doctest::Approx(1.0f));
    CHECK(gravity::strength(7.98f, 8.0f) > 1.3f);
    CHECK(gravity::strength(8.0f, 8.0f) == 0.0f);
    // A bent wall: its foot stays, its head goes to it, and more the harder it is pulled.
    const auto bend = [&](float soft, float z, float strong = 1.0f) { return gravity::bendAt(w, strong, soft, 0.4f, 14.0f, 10.0f, z, 9.0f, 1.0f); };
    CHECK(bend(0.04f, 9.0f).x == 0.0f);
    CHECK(bend(0.04f, 10.0f).x < 0.0f);
    CHECK(bend(0.04f, 12.0f).x < bend(0.04f, 10.0f).x);
    CHECK(bend(0.04f, 12.0f).x < bend(0.01f, 12.0f).x);
    CHECK(bend(0.04f, 12.0f, -0.5f).x > 0.0f);
    CHECK(std::fabs(bend(0.9f, 12.0f).x) < 0.6f);
    // A stiff board keeps its foot.
    const gravity::Lean l = gravity::leanOf(w, 1.0f, 0.04f, 0.4f, 14.0f, 10.0f, 9.0f, 12.0f, 9.0f, 1.0f);
    CHECK(std::fabs(l.by.x - 1.5f * l.tiltX) < 1.0e-4f);
}

TEST_CASE("singularity: what lies loose is sucked in and let go after eight seconds") {
    WellScene s;
    std::vector<Entity> things;
    for (const auto& [x, y] : std::vector<std::pair<float, float>>{{67.5f, 60.5f}, {60.5f, 66.5f}, {55.5f, 57.5f}, {63.5f, 63.5f}, {69.5f, 58.5f}}) {
        things.push_back(s.spawn("Steel", x, y));
    }
    const Entity chair = s.build("DiningChair", "WoodLog", 64, 58);
    const Entity farOff = s.spawn("Steel", 80.5f, 60.5f);
    s.steps(1);
    CHECK(s.open(60.5f, 60.5f) != 0);
    s.steps(150);
    int in = 0;
    for (const Entity e : things) {
        in += s.away(e, 60.5f, 60.5f) < 2.5f && s.sim->flung().find(e) != nullptr ? 1 : 0;
    }
    CHECK(in >= 4);
    CHECK(s.away(chair, 60.5f, 60.5f) < 2.5f);
    CHECK(s.away(farOff, 80.5f, 60.5f) < 0.1f);
    CHECK(s.sim->gravity().wells().size() == 1);
    // They hang in the air round it, not on the floor under it.
    int up = 0;
    for (const FlungBody& b : s.sim->flung().bodies()) {
        up += b.z > s.sim->map().heightAt(b.x, b.y) + 0.8f ? 1 : 0;
    }
    CHECK(up >= 4);
    s.steps(91);
    CHECK(s.sim->gravity().wells().empty());
    s.steps(400);
    CHECK(s.sim->flung().bodies().empty());
    for (const Entity e : things) {
        CHECK(s.reg().valid(e));
        CHECK(s.sim->things().spawned(e));
        CHECK(s.away(e, 60.5f, 60.5f) < 12.0f);
    }
}

TEST_CASE("singularity: people near fall in, farther off they hold on, its caster feels nothing") {
    WellScene s;
    const Entity caster = s.spawn("Human", 62.5f, 60.5f);
    const Entity close = s.spawn("Human", 60.5f, 65.0f);
    const Entity off = s.spawn("Human", 60.5f, 70.5f);
    for (const Entity e : {caster, close, off}) {
        s.reg().emplace_or_replace<Faction>(e, Faction{2});
    }
    s.steps(1);
    s.reg().get<Position>(close).x = 60.5f;
    s.reg().get<Position>(close).y = 65.0f;
    CHECK(s.open(60.5f, 60.5f, caster) != 0);
    bool flew = false, casterFlew = false, offFlew = false, crushed = false;
    float nearest = 100.0f;
    for (int i = 0; i < 235; ++i) {
        s.steps(1);
        flew = flew || s.sim->thrown().flying(close);
        casterFlew = casterFlew || s.sim->thrown().flying(caster);
        offFlew = offFlew || s.sim->thrown().flying(off);
        if (s.reg().valid(close) && s.reg().all_of<Position>(close)) {
            nearest = std::min(nearest, s.away(close, 60.5f, 60.5f));
            crushed = crushed || !s.reg().get<Health>(close).injuries.empty() || s.reg().get<Health>(close).dead;
        }
    }
    CHECK(flew);
    CHECK(nearest < 2.0f);
    CHECK(crushed);
    CHECK_FALSE(casterFlew);
    CHECK_FALSE(offFlew);
    CHECK(s.sim->gravity().moveFactor(caster) == 1.0f);
}

TEST_CASE("singularity: wood bends and close by it is torn out, stone bends and holds") {
    int left[2] = {0, 0};
    int roofs[2] = {0, 0};
    float strain[2] = {0.0f, 0.0f};
    const char* stuffs[2] = {"WoodLog", "BlocksGranite"};
    for (int i = 0; i < 2; ++i) {
        WellScene s;
        const std::vector<Entity> walls = s.house(stuffs[i], 60, 60, 7);
        // Beside the house: its near wall is three metres off, its far one nine.
        CHECK(s.open(57.0f, 63.5f) != 0);
        s.steps(20);
        strain[i] = s.sim->gravity().strainOf(walls.back());
        s.steps(215);
        left[i] = s.standing(walls);
        roofs[i] = s.blown;
        CHECK(left[i] >= static_cast<int>(walls.size()) / 2);  // never the whole house
        MESSAGE(stuffs[i], ": ", left[i], " of ", walls.size(), " walls left, ", roofs[i], " roof cells gone, far strain ", strain[i]);
    }
    CHECK(left[0] < 24);
    CHECK(left[1] == 24);
    CHECK(left[1] > left[0]);
    CHECK(strain[0] > strain[1]);
    CHECK(strain[1] > 0.02f);
    CHECK(strain[0] < 1.0f);
    CHECK(roofs[0] > 0);
}

TEST_CASE("singularity: cast for 30 mana, open for eight seconds, saved in the middle") {
    WellScene s;
    const Entity caster = s.spawn("Human", 50.5f, 60.5f);
    (void)s.reg().get_or_emplace<Colonist>(caster);
    (void)s.reg().get_or_emplace<Worker>(caster);
    s.steps(1);
    s.sim->submit(ControlPawnCommand{caster});
    AbilityCommand c;
    c.action = AbilityAction::Grant;
    c.pawn = caster;
    c.key = "Singularity";
    s.sim->submit(c);
    s.steps(1);
    const AbilityDef* a = s.sim->abilities().find("Singularity");
    CHECK(a != nullptr);
    if (a == nullptr) {
        return;
    }
    CHECK(a->mana == doctest::Approx(30.0f));
    s.spawn("Steel", 64.5f, 61.5f);
    s.reg().get<Position>(caster).x = 50.5f;
    s.reg().get<Position>(caster).y = 60.5f;
    c.action = AbilityAction::Cast;
    c.aimX = 62.5f;
    c.aimY = 60.5f;
    c.aimZ = s.sim->map().heightAt(62.5f, 60.5f);
    s.sim->submit(c);
    int opened = -1, shut = -1;
    for (int i = 0; i < 400 && shut < 0; ++i) {
        s.sim->step();
        for (const Event& e : s.sim->events()) {
            if (e.type == EventType::Spell && e.message == "open") {
                opened = i;
            }
            if (e.type == EventType::Spell && e.message == "shut") {
                shut = i;
            }
        }
        if (opened >= 0 && i == opened + 60) {
            // Saved with things in the air and loaded again: the same from there on.
            Snapshot view;
            s.sim->writeSnapshot(view);
            CHECK(view.wells.size() == 1);
            const SaveLoadResult loaded = loadSim(saveSim(*s.sim), wellTestDefs());
            CHECK(loaded.sim != nullptr);
            Sim* other = loaded.sim.get();
            if (other != nullptr) {
                CHECK(other->stateHash() == s.sim->stateHash());
                CHECK(other->gravity().wells().size() == 1);
                for (int k = 0; k < 40; ++k) {
                    s.sim->step();
                    other->step();
                }
                i += 40;
                CHECK(other->stateHash() == s.sim->stateHash());
            }
        }
    }
    CHECK(opened >= 20);
    CHECK(shut - opened == 239);  // the step it opened in counts already
}

TEST_CASE("singularity: when it shuts its look goes on from where it was and is gone without a jump") {
    CHECK(gravity::going(0.0f).strong == doctest::Approx(gravity::kSqueeze));
    CHECK(gravity::going(0.0f).dust == doctest::Approx(1.0f));
    CHECK(gravity::going(0.0f).heat == doctest::Approx(1.0f));
    CHECK(gravity::going(0.3f).strong == 0.0f);
    CHECK(gravity::going(0.3f).dust > 0.5f);
    CHECK(gravity::going(gravity::kFades).dust == 0.0f);
    for (float t = 0.0f; t < 1.4f; t += 1.0f / 30.0f) {
        CHECK(gravity::going(t).dust - gravity::going(t + 1.0f / 30.0f).dust < 0.06f);
    }
}
