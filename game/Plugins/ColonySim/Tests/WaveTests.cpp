// Crushing wave (sneed 2026-12-31, docs/design/abilities.md "Crushing wave"): how the water runs, whom and what it takes along, what gives.

#include "ColonySim/Abilities.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Waves.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> waveTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct WaveScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    explicit WaveScene(uint64_t seed = 7) {
        sim = std::make_unique<Sim>(SimSettings{seed, 128, 0, 0, true}, waveTestDefs());
        sim->spares().friends = false;  // the people struck here are colonists
        for (int y = 0; y < 128; ++y) {
            for (int x = 0; x < 128; ++x) {
                sim->plants().remove(CellPos{x, y, 0});
            }
        }
        caster = spawn("Human", 40.5f, 40.5f);
        (void)reg().get_or_emplace<Colonist>(caster);
        sim->step();
        sim->submit(DraftCommand{caster, true});
        order(AbilityAction::Grant);
        sim->step();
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
    Entity stand(float x, float y) const {
        const Entity e = spawn("Human", x, y);
        (void)reg().get_or_emplace<Colonist>(e);
        sim->submit(DraftCommand{e, true});
        sim->step();
        reg().get<Position>(e).x = x;
        reg().get<Position>(e).y = y;
        reg().get<Posture>(e).facingX = 1.0f;  // looks away: doesn't see it coming
        reg().get<Posture>(e).facingY = 0.0f;
        return e;
    }
    void order(AbilityAction action) const {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = "CrushingWave";
        c.aimX = 60.5f;
        c.aimY = 40.5f;
        c.aimZ = action == AbilityAction::Grant ? 0.0f : sim->map().heightAt(c.aimX, c.aimY) + 1.2f;
        sim->submit(c);
    }
    void steps(int n) const {
        for (int i = 0; i < n; ++i) {
            sim->step();
        }
    }
    // Cast east and let so many seconds of water run.
    void go(float seconds) const {
        order(AbilityAction::Cast);
        for (int i = 0; i < 120 && sim->waves().all().empty(); ++i) {
            sim->step();
        }
        CHECK(sim->waves().all().size() == 1);
        steps(static_cast<int>(seconds * 30.0f));
    }
    std::vector<Entity> wall(const char* stuff, int whole, int x) const {
        std::vector<Entity> all;
        for (int y = 32; y <= 49; ++y) {
            const Entity e = sim->things().spawn("Wall", CellPos{x, y, 0});
            reg().emplace_or_replace<BuiltOf>(e, BuiltOf{sim->defs().idOf("Things", stuff)});
            reg().emplace_or_replace<HitPoints>(e, HitPoints{whole, whole});  // as Construction gives a wall of it
            all.push_back(e);
        }
        steps(1);
        return all;
    }
    size_t up(const std::vector<Entity>& all) const {
        return static_cast<size_t>(std::count_if(all.begin(), all.end(), [&](Entity e) { return reg().valid(e) && sim->things().spawned(e); }));
    }
    float whole(Entity e) const {  // all its zones' health together
        float sum = 0.0f;
        for (const float z : reg().get<Health>(e).zones) {
            sum += z;
        }
        return sum;
    }
    float x(Entity e) const { return reg().get<Position>(e).x; }
};

wave::Field waveFlat(float seconds, const wave::Shape& s, bool wall) {
    wave::Field f;
    f.clear(-4.0f, -18.0f);
    for (int iy = 0; iy < wave::kSide; ++iy) {
        for (int ix = 0; ix < wave::kSide; ++ix) {
            const float x = f.middleX(ix), y = f.middleY(iy);
            const size_t i = wave::Field::at(ix, iy);
            f.source[i] = x > 0.7f ? 1 : 0;
            f.ground[i] = wall && x > 14.0f && x < 15.0f && std::fabs(y) < 3.0f ? wave::Wall : wave::Open;
        }
    }
    for (int n = 1; n <= static_cast<int>(seconds * 30.0f); ++n) {
        f.step(s, wave::driveAt(s, 0.0f, 0.0f, 1.0f, 0.0f, static_cast<float>(n) / 30.0f), 1.0f / 30.0f);
    }
    return f;
}

}  // namespace

TEST_CASE("wave water: it lies still on level ground and in a hollow, and none gets lost") {
    wave::Field f;
    f.clear(0.0f, 0.0f);
    const wave::Shape s;
    wave::Drive still;  // no magic and no thirsty ground
    for (int iy = 0; iy < wave::kSide; ++iy) {
        for (int ix = 0; ix < wave::kSide; ++ix) {
            const float dx = f.middleX(ix) - 18.0f, dy = f.middleY(iy) - 18.0f;
            const size_t i = wave::Field::at(ix, iy);
            f.bed[i] = 0.02f * (dx * dx + dy * dy);  // a bowl
            f.h[i] = std::max(0.0f, 1.0f - f.bed[i]);
        }
    }
    const double before = f.volume();
    for (int n = 0; n < 90; ++n) {
        f.step(s, still, 1.0f / 30.0f);
    }
    CHECK(f.volume() == doctest::Approx(before).epsilon(0.001));
    float fastest = 0.0f;
    for (size_t i = 0; i < f.h.size(); ++i) {
        if (f.h[i] > 0.2f) {
            fastest = std::max(fastest, std::hypot(f.mx[i], f.my[i]) / f.h[i]);
        }
    }
    CHECK(fastest < 0.15f);
}

TEST_CASE("wave water: a tall crest runs out as fast as it is driven and all of it is gone at the end") {
    const wave::Shape s;
    const wave::Field f = waveFlat(1.6f, s, false);
    const wave::Pace p = wave::paceAt(s, 1.6f);
    float high = 0.0f, at = 0.0f;
    for (int ix = 0; ix < wave::kSide; ++ix) {
        const float d = f.h[wave::Field::at(ix, wave::kSide / 2)];
        if (d > high) {
            high = d;
            at = f.middleX(ix);
        }
    }
    CHECK(high > 0.8f * s.high);
    CHECK(high < 1.3f * s.high);
    CHECK(at == doctest::Approx(s.ahead + p.at).epsilon(0.1));
    float depth = 0.0f, vx = 0.0f, vy = 0.0f;
    CHECK(f.sample(at, 0.0f, depth, vx, vy));
    CHECK(vx == doctest::Approx(s.speed).epsilon(0.15));
    const double half = waveFlat(7.0f, s, false).volume();
    CHECK(half > 5.0);  // it still stands in puddles...
    CHECK(waveFlat(s.life, s, false).volume() < 0.05);  // ...and then no more
}

TEST_CASE("wave water: it piles up before a wall, keeps dry what is close behind it and runs round the ends") {
    const wave::Shape s;
    const wave::Field f = waveFlat(1.75f, s, true);
    float before = 0.0f, behind = 0.0f, beside = 0.0f, vx = 0.0f, vy = 0.0f;
    CHECK(f.sample(13.7f, 0.2f, before, vx, vy));
    (void)f.sample(15.6f, 0.2f, behind, vx, vy);
    CHECK(before > s.high);
    CHECK(behind < 0.05f);
    const wave::Field later = waveFlat(2.1f, s, true);
    CHECK(later.sample(16.5f, 3.8f, beside, vx, vy));
    CHECK(beside > 0.3f);
}

TEST_CASE("crushing wave: it throws people a long way for little harm, and leaves its caster alone") {
    WaveScene s;
    const Entity near = s.stand(47.5f, 40.5f);
    const Entity far = s.stand(58.5f, 41.0f);
    const Entity aside = s.stand(50.5f, 50.5f);
    const float whole = s.whole(near);
    s.go(3.0f);
    CHECK(s.x(near) > 51.0f);
    CHECK(s.x(far) > 60.5f);
    CHECK(s.x(aside) == doctest::Approx(50.5f).epsilon(0.03));
    CHECK(s.x(s.caster) == doctest::Approx(40.5f).epsilon(0.02));
    CHECK_FALSE(s.reg().get<Health>(near).dead);
    CHECK_FALSE(s.reg().get<Health>(far).dead);
    CHECK(s.whole(near) < whole);
    MESSAGE("thrown from 47.5 to ", s.x(near), ", from 58.5 to ", s.x(far), "; health ", s.whole(near));
    CHECK(s.sim->waves().wetOf(near) > 0.9f);
    CHECK(s.sim->waves().wetAt(CellPos{50, 40, 0}) > 0.9f);
    CHECK(s.sim->waves().wetAt(CellPos{50, 60, 0}) == 0.0f);
    s.steps(14 * 30);
    CHECK(s.sim->waves().all().empty());
    CHECK(s.sim->waves().wetAt(CellPos{50, 40, 0}) > 0.8f);  // the water is gone, the wet stays
    CHECK(s.sim->map().waterDepthAt(50.5f, 40.5f, 0) == doctest::Approx(0.0f));
}

TEST_CASE("crushing wave: a man flies, an elephant gives ground") {
    WaveScene s;
    const Entity man = s.stand(50.5f, 38.5f);
    const Entity big = s.spawn("Elephant", 50.5f, 42.5f);
    s.go(1.9f);
    const float gone = s.x(big) - 50.5f;
    MESSAGE("man ", s.x(man) - 50.5f, " m, elephant ", gone, " m");
    CHECK(s.x(man) - 50.5f > 3.0f);
    CHECK(gone < 0.6f * (s.x(man) - 50.5f));
}

TEST_CASE("crushing wave: thin wooden walls go and it pours through, thick stone holds it") {
    for (const bool stone : {true, false}) {
        WaveScene s;
        const Entity behind = s.stand(54.5f, 40.5f);
        const std::vector<Entity> walls = s.wall(stone ? "BlocksGranite" : "WoodLog", stone ? 300 : 195, 51);
        s.go(2.6f);
        float hardest = 0.0f;
        for (const Wave::Load& l : s.sim->waves().all().front().loads) {
            hardest = std::max(hardest, l.peak);
        }
        MESSAGE("pascals ", hardest, "; ", std::string(stone ? "stone: " : "wood: "), s.up(walls), " of ", walls.size(), " stand; behind it at ", s.x(behind));
        if (stone) {
            CHECK(s.up(walls) == walls.size());
            CHECK(s.x(behind) < 55.5f);  // not swept off
        } else {
            CHECK(s.up(walls) < walls.size() - 4);
            CHECK(s.x(behind) > 55.5f);
        }
    }
}

TEST_CASE("crushing wave: spared buildings and friends stay as they are") {
    WaveScene s;
    s.sim->spares().friends = true;
    s.sim->spares().built = true;
    const Entity own = s.stand(47.5f, 40.5f);
    const std::vector<Entity> walls = s.wall("WoodLog", 195, 51);
    s.go(2.6f);
    CHECK(s.up(walls) == walls.size());
    CHECK(s.x(own) == doctest::Approx(47.5f).epsilon(0.03));
}

TEST_CASE("crushing wave: it takes loose things along and puts out fires and people who burn") {
    WaveScene s;
    std::vector<Entity> things;
    for (int i = 0; i < 6; ++i) {
        things.push_back(s.spawn(i % 2 == 0 ? "WoodLog" : "Steel", 48.5f + static_cast<float>(i), 39.5f + static_cast<float>(i % 3)));
    }
    const Entity burns = s.stand(52.5f, 42.5f);
    s.steps(1);
    for (int y = 38; y <= 43; ++y) {
        CHECK(s.sim->fire().ignite(CellPos{56, y, 0}, 0.8f, true));
    }
    CHECK(s.sim->fire().setPawnAlight(burns, s.sim->time().steps, true));
    s.go(2.6f);
    for (int y = 38; y <= 43; ++y) {
        CHECK_FALSE(s.sim->fire().burning(CellPos{56, y, 0}));
    }
    CHECK_FALSE(s.sim->fire().pawnBurning(burns));
    s.steps(120);
    int moved = 0;
    for (size_t i = 0; i < things.size(); ++i) {
        moved += s.reg().valid(things[i]) && s.reg().all_of<Position>(things[i]) && s.x(things[i]) > 49.5f + static_cast<float>(i) ? 1 : 0;
    }
    for (const FlungBody& b : s.sim->flung().bodies()) {
        moved += b.x > 54.5f ? 1 : 0;
    }
    CHECK(moved >= 5);
}

TEST_CASE("crushing wave: saved in the middle it goes on the same, and the water stands in stopped time") {
    WaveScene s;
    (void)s.stand(49.5f, 40.5f);
    (void)s.wall("WoodLog", 195, 53);
    s.go(1.2f);
    SaveLoadResult loaded = loadSim(saveSim(*s.sim), waveTestDefs());
    CHECK(loaded.sim != nullptr);
    if (loaded.sim == nullptr) {
        return;
    }
    CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    for (int i = 0; i < 60; ++i) {
        s.sim->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    CHECK(loaded.sim->waves().all().size() == 1);
}

TEST_CASE("crushing wave: whoever sees it come is told where it will be") {
    WaveScene s;
    s.go(0.8f);
    std::vector<GrenadeDanger> out;
    s.sim->waves().warn(out);
    CHECK_FALSE(out.empty());
    for (const GrenadeDanger& d : out) {
        CHECK(d.x > 44.0f);
        CHECK(d.y == doctest::Approx(40.5f).epsilon(0.05));
        CHECK(d.mustSee);
    }
}
