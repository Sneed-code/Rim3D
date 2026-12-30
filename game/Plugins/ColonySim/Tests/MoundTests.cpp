#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Monsters.h"
#include "ColonySim/Mounds.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

// These tests check docs/design/monsters.md "Insects think".

#define NEST_REQUIRE(...)                                   \
    do {                                                    \
        const bool nestOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(nestOk, #__VA_ARGS__);                \
        if (!nestOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> nestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const fs::path root = fs::path(COLONY_DATA_DIR);
        std::vector<DefSource> sources;
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const fs::path& file : files) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), text.str()});
        }
        std::ifstream tuningFile(root / "tuning.json", std::ios::binary);
        std::stringstream tuning;
        tuning << tuningFile.rdbuf();
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::build(sources, tuning.str(), *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> nestSim(uint64_t seed = 11, bool colonists = false) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 128;
    settings.flatMap = true;
    settings.scenario = colonists ? "Crashlanded" : "";
    return std::make_unique<Sim>(settings, nestDefs());
}

Entity nestColonist(Sim& sim, CellPos at, const char* weapon = nullptr) {
    const Entity e = sim.things().spawn("Human", at);
    (void)sim.things().registry().get_or_emplace<Colonist>(e);
    if (weapon != nullptr) {
        const Entity gun = sim.things().spawn(weapon, at);
        CHECK(sim.combat().equip(e, gun));
    }
    return e;
}

// Keeps a colonist where it is and unhurt.
void nestPin(Sim& sim, Entity e, float x, float y) {
    entt::registry& reg = sim.things().registry();
    Position& p = reg.get<Position>(e);
    p.x = x;
    p.y = y;
    reg.emplace_or_replace<Stunned>(e, Stunned{5});
    reg.replace<Health>(e, Health{});
    sim.health().refresh(e);
}

float nestGap(Sim& sim, Entity a, Entity b) {
    const Position& p = sim.things().registry().get<Position>(a);
    const Position& q = sim.things().registry().get<Position>(b);
    return std::hypot(p.x - q.x, p.y - q.y);
}

int nestNews(const Sim& sim, const std::string& what) {
    int n = 0;
    for (const Event& e : sim.events()) {
        n += e.type == EventType::MoundNews && e.message == what ? 1 : 0;
    }
    return n;
}

// A square of walls round (x, y) from -r to r. `gapX`, `gapY`: the cell left open, or given a door.
void nestBox(Sim& sim, int x, int y, int r, CellPos gap, const char* inGap) {
    for (int j = -r; j <= r; ++j) {
        for (int i = -r; i <= r; ++i) {
            if (std::max(std::abs(i), std::abs(j)) != r) {
                continue;
            }
            const CellPos c{x + i, y + j, 0};
            if (c == gap) {
                if (inGap != nullptr) {
                    CHECK(sim.things().spawn(inGap, c) != kNoEntity);
                }
                continue;
            }
            CHECK(sim.things().spawn("Wall", c) != kNoEntity);
        }
    }
}

// Steps until the insect is on its colonist, who stands still; the game seconds it took, or -1.
int nestHunt(Sim& sim, Entity insect, Entity colonist, int most) {
    const Position at = sim.things().registry().get<Position>(colonist);
    for (int i = 0; i < most; ++i) {
        nestPin(sim, colonist, at.x, at.y);
        sim.step();
        if (nestGap(sim, insect, colonist) < 1.8f) {
            return i;
        }
    }
    return -1;
}

}  // namespace

TEST_CASE("Nests: an insect finds the way round a wall to the open side") {
    auto sim = nestSim();
    nestBox(*sim, 60, 60, 4, CellPos{64, 60, 0}, nullptr);  // the opening is on the far side
    const Entity colonist = nestColonist(*sim, CellPos{60, 60, 0});
    const Entity insect = sim->things().spawn("Spelopede", CellPos{45, 60, 0});
    sim->step();
    sim->step();
    CHECK(sim->animals().enrage(insect, AnimalTemper::Manhunter, colonist));
    const int took = nestHunt(*sim, insect, colonist, 600);
    MESSAGE("round the wall in " << took << " s");
    CHECK(took > 0);
    size_t walls = 0;
    const DefId wall = sim->defs().idOf("Things", "Wall");
    for (const auto [e, thing] : sim->things().registry().view<const Thing>().each()) {
        walls += thing.def == wall && sim->things().spawned(e) ? 1 : 0;
    }
    CHECK(walls == 31);  // it broke nothing
}

TEST_CASE("Nests: with only a door in, an insect breaks the door; with no way in, a wall") {
    for (const bool door : {true, false}) {
        CAPTURE(door);
        auto sim = nestSim();
        nestBox(*sim, 60, 60, 3, CellPos{57, 60, 0}, door ? "Door" : "Wall");
        const Entity colonist = nestColonist(*sim, CellPos{61, 60, 0});
        const Entity insect = sim->things().spawn("Megaspider", CellPos{45, 62, 0});
        sim->step();
        sim->step();
        CHECK(sim->animals().enrage(insect, AnimalTemper::Manhunter, colonist));
        const int took = nestHunt(*sim, insect, colonist, 6000);
        MESSAGE("in after " << took << " s");
        CHECK(took > 0);
    }
}

TEST_CASE("Nests: a little noise brings a few to look, a lot turns out the nest") {
    auto sim = nestSim();
    const Entity hive = sim->monsters().spawnHive(CellPos{60, 60, 0});
    std::vector<Entity> insects;
    for (int i = 0; i < 4; ++i) {
        insects.push_back(sim->things().spawn("Spelopede", CellPos{58 + i, 57, 0}));
    }
    const Entity colonist = nestColonist(*sim, CellPos{90, 60, 0});
    entt::registry& reg = sim->things().registry();
    const auto run = [&](int seconds, float x, bool shots) {
        int stirred = 0;
        int angry = 0;
        for (int i = 0; i < seconds; ++i) {
            nestPin(*sim, colonist, x, 60.5f);
            if (shots && i % 30 == 10) {
                std::vector<Event> made(1);
                made[0].type = EventType::Explosion;
                made[0].x = x;
                made[0].y = 60.5f;
                sim->mounds().step(made, 0);
            }
            sim->step();
            stirred += nestNews(*sim, "stirred");
            angry += nestNews(*sim, "angry");
        }
        return std::make_pair(stirred, angry);
    };
    CHECK(run(305, 90.5f, false) == std::make_pair(0, 0));  // (and past the nest's look at every 30th second)
    CHECK(sim->mounds().mood(hive) == 0);
    // One blast 30 m off: two go to look. The colonist has gone by then.
    std::vector<Event> blast(1);
    blast[0].type = EventType::Explosion;
    blast[0].x = 90.5f;
    blast[0].y = 60.5f;
    sim->mounds().step(blast, 0);
    const auto one = run(60, 120.5f, false);
    CHECK(one.first == 1);
    CHECK(one.second == 0);
    CHECK(sim->mounds().mood(hive) == 1);
    const auto errands = std::count_if(insects.begin(), insects.end(), [&](Entity e) { return sim->animals().onErrand(e); });
    CHECK(errands == 2);
    run(300, 120.5f, false);
    CHECK(std::none_of(insects.begin(), insects.end(), [&](Entity e) { return reg.get<Animal>(e).temper == AnimalTemper::Manhunter; }));
    for (const Entity e : insects) {
        const Position& p = reg.get<Position>(e);
        CHECK(std::hypot(p.x - 60.5f, p.y - 60.5f) < 34.0f);
    }
    // Blast after blast with somebody standing there: all of them, and further than the usual leash.
    const auto many = run(200, 95.5f, true);
    CHECK(many.second == 1);
    CHECK(sim->mounds().mood(hive) == 2);
    CHECK(sim->mounds().leashOf(hive, 30.0f) == doctest::Approx(60.0f));
    CHECK(std::all_of(insects.begin(), insects.end(), [&](Entity e) { return reg.get<Animal>(e).temper == AnimalTemper::Manhunter; }));
}

TEST_CASE("Nests: insects dug up by a drill come out after the warning and go for the nearest, and it saves") {
    auto sim = nestSim();
    const Entity colonist = nestColonist(*sim, CellPos{60, 64, 0});
    sim->mounds().digUp(CellPos{60, 60, 0}, 300.0f, 120.0);
    sim->step();
    Snapshot snap;
    sim->writeSnapshot(snap);
    CHECK(snap.burrows.size() == 3);
    int arrived = 0;
    for (int i = 0; i < 60; ++i) {
        nestPin(*sim, colonist, 60.5f, 64.5f);
        sim->step();
        arrived += nestNews(*sim, "arrived");
    }
    CHECK(arrived == 0);
    SaveLoadResult loaded = loadSim(saveSim(*sim), nestDefs());
    CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
    NEST_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->mounds().state() == sim->mounds().state());
    for (int i = 0; i < 100; ++i) {
        nestPin(*sim, colonist, 60.5f, 64.5f);
        nestPin(*loaded.sim, colonist, 60.5f, 64.5f);
        sim->step();
        loaded.sim->step();
        arrived += nestNews(*sim, "arrived");
    }
    CHECK(arrived == 1);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    int after = 0;
    for (const auto [e, animal] : sim->things().registry().view<const Animal>().each()) {
        (void)e;
        after += animal.temper == AnimalTemper::Manhunter ? 1 : 0;
    }
    CHECK(after >= 1);
}

TEST_CASE("Nests: the order: armed colonists go, take the mound apart and go back to work") {
    auto sim = nestSim();
    const Entity hive = sim->monsters().spawnHive(CellPos{60, 60, 0});
    std::vector<Entity> people;
    for (int i = 0; i < 4; ++i) {
        people.push_back(nestColonist(*sim, CellPos{80 + i, 80, 0}, i == 3 ? nullptr : "Gun_AssaultRifle"));
    }
    entt::registry& reg = sim->things().registry();
    sim->step();
    sim->submit(ThingMarkCommand{hive, ThingMark::DestroyNest, true});
    sim->step();
    CHECK(sim->mounds().ordered(hive));
    for (int i = 0; i < 3; ++i) {
        CHECK(reg.all_of<Fighter>(people[static_cast<size_t>(i)]));
    }
    CHECK_FALSE(reg.all_of<Fighter>(people[3]));  // nothing to fight with
    int destroyed = 0;
    int i = 0;
    for (; i < 3000 && destroyed == 0; ++i) {
        sim->step();
        destroyed += nestNews(*sim, "destroyed");
    }
    MESSAGE("the mound is down after " << i << " s");
    CHECK(destroyed == 1);
    CHECK(sim->monsters().hiveCount() == 0);
    sim->stepMany(40);
    for (const Entity e : people) {
        CHECK_FALSE(reg.all_of<Fighter>(e));
    }
    CHECK(sim->mounds().state().marked.empty());
}

TEST_CASE("Nests: a game saved in the second a mound is destroyed loads, and goes on the same") {
    auto sim = nestSim();
    const Entity hive = sim->monsters().spawnHive(CellPos{60, 60, 0});
    std::vector<Entity> people;
    for (int i = 0; i < 3; ++i) {
        people.push_back(nestColonist(*sim, CellPos{80 + i, 80, 0}, "Gun_AssaultRifle"));
    }
    sim->step();
    sim->submit(ThingMarkCommand{hive, ThingMark::DestroyNest, true});
    int i = 0;
    for (; i < 3000 && sim->things().registry().valid(hive); ++i) {
        sim->step();
    }
    CHECK(i < 3000);
    SaveLoadResult loaded = loadSim(saveSim(*sim), nestDefs());
    CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
    NEST_REQUIRE(loaded.sim != nullptr);
    sim->stepMany(120);
    loaded.sim->stepMany(120);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    for (const Entity e : people) {
        CHECK_FALSE(sim->things().registry().all_of<Fighter>(e));  // back to their day
    }
}

TEST_CASE("Nests: the order goes to those the player drafted, saves, and can be called off; a wrong target fails") {
    auto sim = nestSim();
    const Entity hive = sim->monsters().spawnHive(CellPos{60, 60, 0});
    const Entity a = nestColonist(*sim, CellPos{100, 100, 0}, "Gun_AssaultRifle");
    const Entity b = nestColonist(*sim, CellPos{102, 100, 0}, "Gun_AssaultRifle");
    sim->step();
    std::string why;
    CHECK(sim->fighters().draft(a, true, why));
    CHECK_FALSE(sim->mounds().order(a, true, why));
    CHECK(sim->mounds().order(hive, true, why));
    CHECK(sim->mounds().state().party == std::vector<Entity>{a});
    sim->stepMany(20);
    SaveLoadResult loaded = loadSim(saveSim(*sim), nestDefs());
    CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
    NEST_REQUIRE(loaded.sim != nullptr);
    sim->stepMany(100);
    loaded.sim->stepMany(100);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    entt::registry& reg = sim->things().registry();
    CHECK(reg.get<Fighter>(a).forcedBuilding == hive);
    CHECK(sim->mounds().order(hive, false, why));
    CHECK(reg.all_of<Fighter>(a));  // the player's own draft stays
    CHECK(reg.get<Fighter>(a).forcedBuilding == kNoEntity);
    CHECK_FALSE(reg.all_of<Fighter>(b));
}

TEST_CASE("Nests: people sent at a guarded mound fight the insects that come for them") {
    auto sim = nestSim();
    const Entity hive = sim->monsters().spawnHive(CellPos{60, 60, 0});
    std::vector<Entity> insects;
    for (int i = 0; i < 3; ++i) {
        insects.push_back(sim->things().spawn("Megascarab", CellPos{58 + i, 57, 0}));
    }
    for (int i = 0; i < 5; ++i) {
        nestColonist(*sim, CellPos{85 + i, 60, 0}, "Gun_AssaultRifle");
    }
    sim->step();
    std::string why;
    CHECK(sim->mounds().order(hive, true, why));
    int destroyed = 0;
    for (int i = 0; i < 4000 && destroyed == 0; ++i) {
        sim->step();
        destroyed += nestNews(*sim, "destroyed");
    }
    CHECK(destroyed == 1);
    // Beaten is dead or lying wounded: which of the two is down to luck.
    int beaten = 0;
    for (const Entity insect : insects) {
        const Health* health = sim->things().registry().try_get<Health>(insect);
        beaten += health == nullptr || health->downed ? 1 : 0;
    }
    CHECK(beaten >= 2);
}
