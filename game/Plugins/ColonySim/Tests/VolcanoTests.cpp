// The volcano and its lava (sneed 2026-12-26, docs/design/volcano.md): the mountain's shape, how lava runs, what it burns, what holds
// it back, the ground it leaves, and an eruption from the first rumble to the last.

#include "ColonySim/Colonist.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Disasters.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/LavaField.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Volcano.h"
#include "ColonySim/VolcanoFountain.h"
#include "ColonySim/VolcanoShards.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> volcanoDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        CHECK(errors.empty());
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct VolcanoScene {
    std::unique_ptr<Sim> sim;
    std::vector<std::string> said;

    explicit VolcanoScene(bool mountain = false) {
        SimSettings s{7, mountain ? 200 : 96, 0, 0, !mountain};
        s.volcano = mountain;
        sim = std::make_unique<Sim>(s, volcanoDefs());
        for (int y = 0; y < s.mapSize && !mountain; ++y) {
            for (int x = 0; x < s.mapSize; ++x) {
                sim->plants().remove(CellPos{x, y, 0});
            }
        }
    }
    void run(int steps) {
        for (int i = 0; i < steps; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::Volcano) {
                    said.push_back(e.message);
                }
            }
        }
    }
    int times(const char* what) const { return static_cast<int>(std::count(said.begin(), said.end(), what)); }
    Entity build(const char* def, const char* stuff, int x, int y) const {
        const Entity e = sim->things().spawn(def, CellPos{x, y, 0});
        CHECK(e != kNoEntity);
        sim->things().registry().emplace_or_replace<BuiltOf>(e, BuiltOf{sim->defs().idOf("Things", stuff)});
        return e;
    }
    bool stands(Entity e) const { return sim->things().registry().valid(e) && sim->things().spawned(e); }
    void crack(float x, float y, float rate, float seconds) {
        VolcanoCommand c;
        c.action = VolcanoAction::Fissure;
        c.x = x;
        c.y = y;
        c.length = 1.0f;
        c.lava = rate;
        c.seconds = seconds;
        sim->submit(c);
    }
    int hot() const {
        int n = 0;
        for (int y = 0; y < sim->map().height(); ++y) {
            for (int x = 0; x < sim->map().width(); ++x) {
                n += sim->volcano().hot(CellPos{x, y, 0}) ? 1 : 0;
            }
        }
        return n;
    }
};

}  // namespace

TEST_CASE("volcano: the mountain is a cone with a crater, and nothing of it lies past its reach") {
    VolcanoShape v = standingVolcano(1000, 5);
    CHECK(v.at(v.x + v.reach() + 1.0f, v.y).rise == 0.0f);
    CHECK(v.at(v.x + v.reach() + 1.0f, v.y).own == 0.0f);
    const float floor = v.at(v.x, v.y).rise;
    CHECK(v.reach() > 200.0f);
    float rim = 0.0f, last = 1.0e9f;
    for (int r = 20; r < 90; ++r) {
        rim = std::max(rim, v.at(v.x - static_cast<float>(r) * std::cos(v.breach), v.y - static_cast<float>(r) * std::sin(v.breach)).rise);
    }
    CHECK(floor == doctest::Approx(v.height - v.depth).epsilon(0.03));
    CHECK(rim > floor + 0.6f * v.depth);
    // Lower and lower outwards, taken round the whole mountain.
    for (int r = 70; static_cast<float>(r) < v.reach() - 40.0f; r += 60) {
        float sum = 0.0f;
        for (int k = 0; k < 64; ++k) {
            const float a = static_cast<float>(k) * 0.0981748f;
            sum += v.at(v.x + static_cast<float>(r) * std::cos(a), v.y + static_cast<float>(r) * std::sin(a)).rise / 64.0f;
        }
        CHECK(sum < last);
        last = sum;
    }
    // The rim is broken on one side, down to the crater's floor.
    CHECK(v.at(v.x + v.crater * std::cos(v.breach), v.y + v.crater * std::sin(v.breach)).rise < floor + 2.0f);
    CHECK(v.at(v.x, v.y).bare == 1.0f);
}

TEST_CASE("volcano: lava runs downhill, none of it gets lost, and it stops and goes hard by itself") {
    // A slope of one in five with a hollow at its foot.
    LavaField f(96, 64, [](int x, int) {
        LavaField::Floor o;
        o.height = x < 60 ? 12.0f - 0.2f * static_cast<float>(x) : 0.0f;
        return o;
    });
    double given = 0.0;
    for (int i = 0; i < 15 * 90; ++i) {
        f.pour(8, 32, 0.4f, 1.0f);
        given += static_cast<double>(0.4f);
        f.update(1.0f / 15.0f);
    }
    CHECK(f.molten() + f.hard() + f.gone() == doctest::Approx(given).epsilon(0.001));
    int front = 0, back = 95;
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 96; ++x) {
            if (const LavaCell* c = f.at(x, y); c != nullptr && c->melt > 0.05f) {
                front = std::max(front, x);
                back = std::min(back, x);
            }
        }
    }
    CHECK(front > 40);  // down the slope
    CHECK(back >= 2);   // hardly any of it up
    for (int i = 0; i < 15 * 60 * 60 && f.anyAwake(); ++i) {
        f.update(1.0f / 15.0f);
    }
    CHECK(f.molten() == 0.0);
    CHECK(f.hard() + f.gone() == doctest::Approx(given).epsilon(0.001));
}

TEST_CASE("volcano: a puddle on level ground stays round and keeps a steep edge") {
    LavaField f(64, 64, [](int, int) { return LavaField::Floor{}; });
    for (int i = 0; i < 15 * 60; ++i) {
        f.pour(32, 32, 0.3f, 1.0f);
        f.update(1.0f / 15.0f);
    }
    for (int i = 0; i < 15 * 60; ++i) {
        f.update(1.0f / 15.0f);
    }
    const auto reach = [&](int dx, int dy) {
        int n = 0;
        while (true) {
            const LavaCell* c = f.at(32 + dx * (n + 1), 32 + dy * (n + 1));
            if (c == nullptr || c->melt + c->rock < 0.03f) {
                return static_cast<float>(n) * std::sqrt(static_cast<float>(dx * dx + dy * dy));
            }
            ++n;
        }
    };
    const float straight = reach(1, 0), slant = reach(1, 1);
    CHECK(straight > 4.0f);
    CHECK(std::fabs(straight - slant) < 2.5f);
    CHECK(reach(-1, 0) == straight);
    CHECK(reach(0, 1) == straight);
}

TEST_CASE("volcano: lava burns what lies and grows in its way, goes through wood and is held off by stone") {
    VolcanoScene s;
    s.sim->things().spawn("WoodLog", CellPos{50, 48, 0}, 20);
    std::vector<Entity> wood, stone;
    for (int y = 44; y <= 52; ++y) {
        wood.push_back(s.build("Wall", "WoodLog", 54, y));
        stone.push_back(s.build("Wall", "BlocksGranite", 42, y));
    }
    s.crack(48.5f, 48.5f, 3.0f, 60.0f);
    s.run(30 * 100);
    CHECK(s.times("fissure") == 1);
    CHECK(s.hot() > 60);
    CHECK(s.sim->things().itemsAt(CellPos{50, 48, 0}).empty());
    int left = 0;
    for (const Entity e : wood) {
        left += s.stands(e) ? 1 : 0;
    }
    CHECK(left < 9);
    for (const Entity e : stone) {
        CHECK(s.stands(e));
    }
    CHECK_FALSE(s.sim->volcano().hot(CellPos{40, 48, 0}));
    // The path finder knows of it.
    const FireLayer* fires = s.sim->map().fireLayer();
    CHECK(fires != nullptr);
    if (fires != nullptr) {
        CHECK(fires->cost(static_cast<size_t>(s.sim->map().index(CellPos{48, 48, 0}))) >= FireLayer::kMoltenCost);
    }
}

TEST_CASE("volcano: cold lava is new ground, higher and of stone, and stays so through a save") {
    VolcanoScene s;
    const float before = s.sim->map().groundHeight(48, 48);
    s.crack(48.5f, 48.5f, 3.0f, 30.0f);
    s.run(30 * 45);
    CHECK(s.hot() > 20);
    VolcanoCommand c;
    c.action = VolcanoAction::Freeze;
    s.sim->submit(c);
    s.run(200);
    CHECK(s.hot() == 0);
    CHECK(s.sim->map().groundHeight(48, 48) > before + 0.2f);
    CHECK(s.sim->map().terrain(CellPos{48, 48, 0}) == Terrain::RoughStone);
    CHECK(s.sim->map().fireLayer() == nullptr);
    CHECK(s.sim->map().walkable(CellPos{48, 48, 0}));
    SaveLoadResult loaded = loadSim(saveSim(*s.sim), volcanoDefs());
    CHECK(loaded.error == "");
    if (loaded.sim != nullptr) {
        CHECK(loaded.sim->map().groundHeight(48, 48) == s.sim->map().groundHeight(48, 48));
        CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    }
}

TEST_CASE("volcano: people get out of lava's way, and whoever stands in it burns") {
    VolcanoScene s;
    const Entity one = s.sim->things().spawn("Human", CellPos{54, 48, 0});
    (void)s.sim->things().registry().get_or_emplace<Colonist>(one);
    (void)s.sim->things().registry().get_or_emplace<Worker>(one);
    const Entity goat = s.sim->things().spawn("Goat", CellPos{42, 48, 0});
    const Entity held = s.sim->things().spawn("Human", CellPos{48, 48, 0});
    s.crack(48.5f, 48.5f, 4.0f, 60.0f);
    entt::registry& reg = s.sim->things().registry();
    int burning = 0;
    for (int i = 0; i < 60; ++i) {
        s.run(30);
        if (reg.valid(held) && !reg.get<Health>(held).dead) {
            reg.get<Position>(held) = Position{48.5f, 48.5f, 0};
            burning += s.sim->fire().pawnBurning(held) ? 1 : 0;
        }
    }
    CHECK(burning > 0);
    CHECK((!reg.valid(held) || reg.get<Health>(held).dead || reg.get<Health>(held).injuries.size() > 2));
    CHECK_FALSE(reg.get<Health>(one).dead);
    CHECK_FALSE(s.sim->volcano().threatens(cellOf(reg.get<Position>(one))));
    CHECK((reg.valid(goat) && !reg.get<Health>(goat).dead));
    if (reg.valid(goat)) {
        CHECK_FALSE(s.sim->volcano().hot(cellOf(reg.get<Position>(goat))));
    }
}

TEST_CASE("volcano: an eruption warns, throws bombs, fills the crater, rains ash, dies down, and is the same after a save") {
    VolcanoScene s(true);
    CHECK(s.sim->volcano().here());
    const float top = s.sim->map().groundHeight(100, 100);
    CHECK(top > 30.0f);
    VolcanoCommand c;
    c.power = 1.0f;
    c.warn = 5.0f;
    c.seconds = 40.0f;
    c.bombs = 90.0f;
    c.lava = 40.0f;
    s.sim->submit(c);
    s.run(60);
    CHECK(s.times("restless") == 1);
    CHECK(s.sim->volcano().state().phase == VolcanoPhase::Restless);
    CHECK(s.sim->disasters().isActive(DisasterKind::Eruption));
    CHECK(s.hot() == 0);
    s.run(30 * 20);
    CHECK(s.times("erupts") == 1);
    CHECK(s.sim->disasters().isActive(DisasterKind::VolcanicAsh));
    CHECK(s.hot() > 100);
    CHECK(s.sim->volcano().state().smoke > 0.4f);
    // Half way: saved, loaded, and on together.
    SaveLoadResult loaded = loadSim(saveSim(*s.sim), volcanoDefs());
    CHECK(loaded.error == "");
    if (loaded.sim == nullptr) {
        return;
    }
    CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    for (int i = 0; i < 90; ++i) {
        loaded.sim->step();
    }
    s.run(90);
    CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    s.run(30 * 30);
    CHECK(s.times("bomb") > 3);
    CHECK(s.times("waning") == 1);
    CHECK_FALSE(s.sim->disasters().isActive(DisasterKind::Eruption));
    // It can be told to go again, and to stop.
    s.sim->submit(c);
    s.run(2);
    CHECK(s.sim->volcano().awake());
    c.action = VolcanoAction::End;
    s.sim->submit(c);
    s.run(2);
    CHECK_FALSE(s.sim->volcano().awake());
}

TEST_CASE("volcano: its commands go through a replay") {
    VolcanoCommand c;
    c.action = VolcanoAction::Fissure;
    c.x = 40.5f;
    c.lava = 2.5f;
    c.length = 6.0f;
    std::string error;
    Command back;
    CHECK(commandFromText(commandToText(c), back, error));
    const VolcanoCommand* read = std::get_if<VolcanoCommand>(&back);
    CHECK(read != nullptr);
    if (read == nullptr) {
        return;
    }
    CHECK(read->action == VolcanoAction::Fissure);
    CHECK(read->x == doctest::Approx(40.5f));
    CHECK(read->lava == doctest::Approx(2.5f));
    CHECK(read->length == doctest::Approx(6.0f));
    CHECK(read->power == doctest::Approx(-1.0f));
}

TEST_CASE("volcano: obsidian and boulders stand on it, block the way, can be mined, and what is gone stays gone through a save") {
    VolcanoScene s(true);
    const Sim& sim = *s.sim;
    const DefId glass = sim.defs().idOf("Things", "Ore_Obsidian"), boulder = sim.defs().idOf("Things", "Rock_LavaBoulder");
    const size_t many = sim.mineables().countOf(glass);
    CHECK(many > 5);
    CHECK(sim.mineables().countOf(boulder) > 5);
    CellPos at{-1, -1, 0};
    for (int y = 0; y < sim.map().height(); ++y) {
        for (int x = 0; x < sim.map().width(); ++x) {
            const CellPos c{x, y, 0};
            const DefId def = sim.mineables().defAt(c);
            if (def == glass || def == boulder) {
                CHECK(sim.mineables().isStanding(def));
                CHECK(sim.map().hasStandingSolid(c));
                CHECK(sim.map().terrain(c) == Terrain::RoughStone);
                at = def == glass ? c : at;
            }
        }
    }
    CHECK(at.x >= 0);
    if (at.x < 0) {
        return;
    }
    const MineDrop drop = sim.mineables().dropOf(at);
    CHECK(drop.def == sim.defs().idOf("Things", "Obsidian"));
    CHECK(drop.count == 40);
    CHECK(s.sim->mineables().hit(at, 1200));
    CHECK_FALSE(sim.map().hasStandingSolid(at));
    CHECK(sim.map().walkable(at));
    const SaveLoadResult loaded = loadSim(saveSim(sim), volcanoDefs());
    CHECK(loaded.error == "");
    if (loaded.sim != nullptr) {
        CHECK(loaded.sim->mineables().countOf(glass) == many - 1);
        CHECK_FALSE(loaded.sim->map().hasStandingSolid(at));
        CHECK(loaded.sim->stateHash() == sim.stateHash());
    }
}

TEST_CASE("volcano: its models are closed enough, sharp, no bigger than what one bumps into, and never the same twice") {
    const auto wide = [](const shards::Mesh& m, float low, float high) {
        float most = 0.0f;
        for (const shards::Corner& c : m) {
            most = c.at.z >= low && c.at.z <= high ? std::max(most, std::hypot(c.at.x, c.at.y)) : most;
        }
        return most;
    };
    const auto sound = [](const shards::Mesh& m) {
        bool ok = m.size() > 90 && m.size() % 3 == 0;
        for (size_t i = 0; i + 2 < m.size(); i += 3) {
            const shards::Vec n = shards::cross(m[i + 1].at - m[i].at, m[i + 2].at - m[i].at);
            ok = ok && std::isfinite(n.x + n.y + n.z) && std::fabs(shards::dot(m[i].normal, m[i].normal) - 1.0f) < 0.01f;
        }
        return ok;
    };
    for (int i = 0; i < shards::kObsidianModels; ++i) {
        const shards::Mesh m = shards::obsidian(i);
        CHECK(sound(m));
        CHECK(wide(m, 0.7f, 3.0f) < 0.95f);  // what leans out past the solid part
        CHECK(m.size() != shards::obsidian(i + 1).size());
    }
    for (int i = 0; i < shards::kBoulderModels; ++i) {
        const shards::Mesh m = shards::boulder(i);
        CHECK(sound(m));
        CHECK(wide(m, 0.0f, 3.0f) < Mineables::kBoulderRadius + 0.35f);
    }
    for (int i = 0; i < shards::kSplinterModels; ++i) {
        const shards::Mesh m = shards::splinters(i);
        CHECK(sound(m));
        float high = 0.0f;
        for (const shards::Corner& c : m) {
            high = std::max(high, c.at.z);
        }
        CHECK(high * 1.4f < 0.45f);  // under the knee
    }
}

TEST_CASE("volcano: in the joined home world it stands on the next tile, the same from afar and up close, and off the start map") {
    SimSettings home;
    home.seed = 3;
    home.mapSize = 500;
    home.scenario = "Crashlanded";
    home.world.enabled = true;
    home.world.joined = true;
    home.world.generator = World::kHomeGenerator;
    Sim sim(home, volcanoDefs());
    CHECK(sim.setupErrors().empty());
    const int tile = sim.world()->reservedTile("volcano");
    CHECK(tile == sim.world()->index(77, 28));
    CHECK_FALSE(sim.world()->tile(tile).water);
    CHECK(sim.world()->tile(tile).settlement == kNoSettlement);
    const VolcanoShape v = sim.volcano().shape();
    CHECK(v.on);
    CHECK_FALSE(sim.volcano().here());
    const float side = static_cast<float>(sim.map().width());
    CHECK((v.x < -v.reach() + 2.0f || v.y < -v.reach() + 2.0f || v.x > side + v.reach() - 2.0f || v.y > side + v.reach() - 2.0f));
    const float seen = sim.outerLand()->at(static_cast<double>(v.x) + 70.0, static_cast<double>(v.y)).ground;
    CHECK(seen > v.ground + 0.6f * v.height);
    // Nobody has been there: it erupts all the same, and its lava runs over the land seen from home.
    CHECK(sim.volcano().erupt(1.0f, 30, 9000, 4));
    for (int i = 0; i < 600; ++i) {
        sim.step();
    }
    CHECK(sim.volcano().state().phase == VolcanoPhase::Erupting);
    const LavaField* far = sim.volcano().farField();
    CHECK(far != nullptr);
    if (far == nullptr) {
        return;
    }
    CHECK(far->molten() > 500.0);
    CHECK(sim.volcano().field() == nullptr);
    {
        const SaveLoadResult loaded = loadSim(saveSim(sim), volcanoDefs());
        CHECK(loaded.error == "");
        if (loaded.sim != nullptr) {
            CHECK(loaded.sim->stateHash() == sim.stateHash());
            CHECK(loaded.sim->volcano().farField() != nullptr);
        }
    }
    const double lava = far->molten() + far->hard() + far->gone();
    const Sim* there = sim.holdJoinedMap(tile);
    CHECK(there != nullptr);
    if (there == nullptr) {
        return;
    }
    const VolcanoShape& near = there->volcano().shape();
    CHECK(there->volcano().here());
    CHECK(there->map().groundHeight(static_cast<int>(near.x) + 70, static_cast<int>(near.y)) == doctest::Approx(seen).epsilon(0.02));
    CHECK(there->map().terrain(CellPos{static_cast<int>(near.x), static_cast<int>(near.y), 0}) == Terrain::RoughStone);
    // Whoever comes finds the lava that has run so far, and it goes on there.
    CHECK(sim.volcano().farField() == nullptr);
    const LavaField* near2 = there->volcano().field();
    CHECK(near2 != nullptr);
    if (near2 == nullptr) {
        return;
    }
    CHECK(near2->molten() + near2->hard() + near2->gone() == doctest::Approx(lava).epsilon(0.001));
    for (int i = 0; i < 300; ++i) {
        sim.step();
    }
    CHECK(there->volcano().state().phase == VolcanoPhase::Erupting);
    CHECK(near2->molten() + near2->hard() + near2->gone() > lava + 300.0);
}

TEST_CASE("volcano: the fountain's clots start at the vent, fly and fall, and look the same for the same moment") {
    std::vector<fountain::Clot> one, two, none;
    fountain::clots(one, 200, 1.0f, 40.0f, 20.0f, 0.0f, 0.0f, 12.5f, 3, -10.0f);
    fountain::clots(two, 200, 1.0f, 40.0f, 20.0f, 0.0f, 0.0f, 12.5f, 3, -10.0f);
    fountain::clots(none, 200, 0.0f, 40.0f, 20.0f, 0.0f, 0.0f, 12.5f, 3, -10.0f);
    CHECK(none.empty());
    CHECK(one.size() > 80);
    CHECK(one.size() == two.size());
    float top = 0.0f;
    for (size_t i = 0; i < std::min(one.size(), two.size()); ++i) {
        CHECK(one[i].z == two[i].z);
        CHECK(one[i].z >= -10.0f);
        top = std::max(top, one[i].z);
    }
    CHECK(top > 15.0f);
    CHECK(top < 85.0f);
}
