// Everybody rides for long ways (sneed 2026-12-27, docs/design/riding.md "Long ways"): a mount that comes to meet a colonist, guests
// and raiders who ride in, getting off to fight, and nobody run over who isn't meant to be.

#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/MountCalls.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Trade.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define LONG_REQUIRE(...)                                   \
    do {                                                    \
        const bool longOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(longOk, #__VA_ARGS__);                \
        if (!longOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> longDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> longSim(uint64_t seed, int size) { return std::make_unique<Sim>(SimSettings{seed, size, 0, 0, true}, longDefs()); }

Entity longPawn(Sim& sim, int x, int y, const char* gun = nullptr) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    if (gun != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", gun)));
    }
    return pawn;
}

Entity longWorker(Sim& sim, int x, int y) {
    const Entity pawn = longPawn(sim, x, y);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    return pawn;
}

Entity longHorse(Sim& sim, int x, int y) {
    const Entity e = sim.things().spawn("Horse", CellPos{x, y, 0});
    sim.things().registry().get<Animal>(e).wild = false;
    sim.animals().hold(e, sim.time().seconds + 1000000);
    return e;
}

uint32_t longBike(Sim& sim, float x, float y, uint32_t faction = 1) {
    uint32_t id = 0;
    std::string error;
    CHECK_MESSAGE(sim.aircraft().spawn(sim.defs().idOf("Things", "Vehicle_Motorcycle"), x, y, 0.0f, faction, id, error), error);
    return id;
}

// A haul from far away: a walk of nearly the whole map first.
void longErrand(Sim& sim, Entity pawn, int x, int y) {
    const Entity steel = sim.things().spawn("Steel", CellPos{x, y, 0}, 20);
    sim.submit(CreateStockpileCommand{CellRect{x + 4, y, 2, 2, 0}});
    sim.submit(OrderHaulCommand{pawn, steel});
}

Position longAt(Sim& sim, Entity e) { return sim.things().registry().get<Position>(e); }

int longFlung(const Sim& sim) {
    int n = 0;
    for (const Event& e : sim.events()) {
        n += e.type == EventType::BodyThrown ? 1 : 0;
    }
    return n;
}

}  // namespace

TEST_CASE("long rides: a horse far off comes to meet a colonist on a long way") {
    auto sim = longSim(14, 256);
    const Entity pawn = longWorker(*sim, 20, 128);
    const Entity horse = longHorse(*sim, 60, 175);
    longErrand(*sim, pawn, 235, 128);
    int asked = -1;
    int rode = -1;
    int there = -1;
    for (int i = 0; i < 3000 && there < 0; ++i) {
        sim->step();
        asked = asked < 0 && sim->mountCallSystem().meeting() > 0 ? i : asked;
        rode = rode < 0 && sim->riding().onAnimal(pawn) ? i : rode;
        const Position p = longAt(*sim, pawn);
        there = std::hypot(p.x - 235.5f, p.y - 128.5f) < 1.5f ? i : there;
    }
    MESSAGE("asked at " << asked / 30.0f << " s, on it at " << rode / 30.0f << " s, there at " << there / 30.0f << " s");
    CHECK(asked >= 0);
    CHECK(rode > asked);
    LONG_REQUIRE(there > 0);
    CHECK_FALSE(sim->riding().onAnimal(pawn));
    CHECK(there < 1650);  // on foot it takes 66 s through these trees
    CHECK(std::hypot(longAt(*sim, horse).x - 235.5f, longAt(*sim, horse).y - 128.5f) < 15.0f);
}

TEST_CASE("long rides: a motorcycle does too, and never the player's own") {
    for (const bool own : {false, true}) {
        CAPTURE(own);
        auto sim = longSim(15, 256);
        const Entity pawn = longWorker(*sim, 20, 128);
        const uint32_t bike = longBike(*sim, 60.5f, 90.5f);
        if (own) {
            MountCallCommand take;
            take.action = MountCallAction::Pick;
            take.craft = bike;
            sim->submit(take);
        }
        longErrand(*sim, pawn, 235, 128);
        bool rode = false;
        bool asked = false;
        for (int i = 0; i < 1500; ++i) {
            sim->step();
            asked = asked || sim->mountCallSystem().meeting() > 0;
            rode = rode || sim->riding().of(pawn) != nullptr;
        }
        CHECK(asked == !own);
        CHECK(rode == !own);
    }
}

TEST_CASE("long rides: a mount on its way to somebody survives a save") {
    auto sim = longSim(14, 256);
    const Entity pawn = longWorker(*sim, 20, 128);
    longHorse(*sim, 60, 175);
    longErrand(*sim, pawn, 235, 128);
    for (const int more : {0, 40}) {  // just set out, and well on its way
        for (int i = 0; i < 1500 && sim->mountCallSystem().meeting() == 0; ++i) {
            sim->step();
        }
        sim->stepMany(more);
        LONG_REQUIRE(sim->mountCallSystem().meeting() > 0);
        SaveLoadResult loaded = loadSim(saveSim(*sim), longDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        LONG_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == sim->stateHash());
        auto copy = std::move(loaded.sim);
        SaveLoadResult twin = loadSim(saveSim(*sim), longDefs());
        bool same = true;
        for (int i = 0; i < 600 && same; ++i) {
            copy->step();
            twin.sim->step();
            same = copy->stateHash() == twin.sim->stateHash();
        }
        CHECK(same);
    }
}

TEST_CASE("long rides: they get off to fight, unless it is a mounted attack or the player says so") {
    for (const int how : {0, 1, 2}) {  // by themselves, a mounted attack, drafted
        CAPTURE(how);
        auto sim = longSim(11, 128);
        const Entity rider = longPawn(*sim, 20, 60, "Gun_AssaultRifle");
        const Entity horse = longHorse(*sim, 20, 60);
        std::string why;
        LONG_REQUIRE(sim->riding().mount(rider, horse, false, why));
        sim->things().registry().get<Rider>(rider).stay = how == 1;
        sim->submit(SetFactionCommand{rider, 2});
        const Entity foe = longPawn(*sim, 64, 60, "Gun_Autopistol");
        sim->submit(SetFactionCommand{foe, 3});
        sim->step();
        if (how == 2) {
            sim->things().registry().get<Fighter>(rider).drafted = true;
        }
        float off = -1.0f;
        for (int i = 0; i < 900 && off < 0.0f; ++i) {
            sim->step();
            for (const Entity e : {rider, horse, foe}) {
                sim->things().registry().replace<Health>(e, Health{});
                sim->health().refresh(e);
            }
            if (!sim->riding().onAnimal(rider)) {
                off = std::hypot(longAt(*sim, rider).x - longAt(*sim, foe).x, longAt(*sim, rider).y - longAt(*sim, foe).y);
            }
        }
        MESSAGE("got off " << off << " m from the enemy");
        CHECK((off > 0.0f) == (how == 0));
        CHECK(off < 60.0f);
    }
}

TEST_CASE("long rides: nobody is run over on the way, by horse or motorcycle") {
    for (const bool wheels : {false, true}) {
        CAPTURE(wheels);
        auto sim = longSim(16, 256);
        const Entity pawn = longWorker(*sim, 20, 128);
        if (wheels) {
            longBike(*sim, 22.5f, 130.5f);
        } else {
            longHorse(*sim, 22, 130);
        }
        // People standing right on the line it takes, some alone and one row of them; and an enemy who lies there out of the fight.
        std::vector<Entity> crowd;
        for (int i = 0; i < 6; ++i) {
            crowd.push_back(longPawn(*sim, 70 + i * 24, 128));
        }
        for (int i = -3; i <= 3; ++i) {
            crowd.push_back(longPawn(*sim, 140, 128 + i));
        }
        longErrand(*sim, pawn, 235, 128);
        int flung = 0;
        int there = -1;
        bool rode = false;
        for (int i = 0; i < 4500 && there < 0; ++i) {
            sim->step();
            flung += longFlung(*sim);
            rode = rode || sim->riding().of(pawn) != nullptr;
            const Position p = longAt(*sim, pawn);
            there = std::hypot(p.x - 235.5f, p.y - 128.5f) < 1.5f ? i : there;
        }
        MESSAGE("there after " << there / 30.0f << " s");
        CHECK(rode);
        CHECK(there > 0);
        CHECK(flung == 0);
        for (const Entity e : crowd) {
            CHECK_FALSE(sim->health().incapacitated(e));
        }
    }
}

TEST_CASE("long rides: guests ride in, get off when they are there, and ride away again") {
    int parties = 0;
    int wheels = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        CAPTURE(seed);
        auto sim = longSim(seed, 256);
        const Entity home = longWorker(*sim, 128, 128);
        std::string error;
        uint32_t id = 0;
        LONG_REQUIRE(sim->trade().startVisit(seed % 2 == 0 ? "ClanGentle" : "FrayCompact", VisitKind::Visitors, "", 0, id, error));
        const entt::registry& reg = sim->things().registry();
        std::vector<Entity> guests;
        for (const Entity e : reg.view<OwnRide>()) {
            guests.push_back(e);
        }
        if (guests.empty()) {
            continue;
        }
        ++parties;
        wheels += sim->aircraft().all().empty() ? 0 : 1;
        int flung = 0;
        int off = -1;
        for (int i = 0; i < 3600 && off < 0; ++i) {
            sim->step();
            flung += longFlung(*sim);
            off = i > 60 && std::none_of(guests.begin(), guests.end(), [&](Entity e) { return sim->riding().of(e) != nullptr; }) ? i : off;
        }
        LONG_REQUIRE(off > 0);
        float farthest = 0.0f;
        for (const Entity e : guests) {
            farthest = std::max(farthest, std::hypot(longAt(*sim, e).x - longAt(*sim, home).x, longAt(*sim, e).y - longAt(*sim, home).y));
        }
        sim->stepMany(600);
        // Saved with their mounts waiting.
        SaveLoadResult loaded = loadSim(saveSim(*sim), longDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        LONG_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == sim->stateHash());
        for (const Entity e : guests) {
            sim->trade().sendHome(e);
        }
        int remounted = 0;
        int gone = -1;
        std::vector<bool> seen(guests.size(), false);
        for (int i = 0; i < 5400 && gone < 0; ++i) {
            sim->step();
            flung += longFlung(*sim);
            bool any = false;
            for (size_t g = 0; g < guests.size(); ++g) {
                any = any || reg.valid(guests[g]);
                seen[g] = seen[g] || (reg.valid(guests[g]) && sim->riding().of(guests[g]) != nullptr);
            }
            gone = any ? gone : i;
        }
        remounted = static_cast<int>(std::count(seen.begin(), seen.end(), true));
        int left = static_cast<int>(sim->aircraft().all().size());
        for (const Entity e : reg.view<Animal>()) {
            left += reg.get<Animal>(e).wild ? 1 : 0;
        }
        MESSAGE(guests.size() << " guests off after " << off / 30.0f << " s, at most " << farthest << " m from home; " << remounted << " rode away, gone after "
                              << gone / 30.0f << " s, mounts left behind " << left);
        CHECK(gone > 0);
        CHECK(flung == 0);
        CHECK(remounted * 2 >= static_cast<int>(guests.size()));
        CHECK(left * 2 <= static_cast<int>(guests.size()));
    }
    MESSAGE(parties << " of 8 parties rode in, " << wheels << " of them on motorcycles");
    CHECK(parties >= 2);
    CHECK(parties < 8);
}

TEST_CASE("long rides: some guests come on motorcycles, never the clans") {
    int wheels[2] = {0, 0};
    for (uint64_t seed = 1; seed <= 30; ++seed) {
        for (const int clan : {0, 1}) {
            auto sim = longSim(seed, 160);
            longWorker(*sim, 80, 80);
            std::string error;
            uint32_t id = 0;
            LONG_REQUIRE(sim->trade().startVisit(clan == 1 ? "ClanGentle" : "FrayCompact", VisitKind::Visitors, "", 0, id, error));
            wheels[clan] += sim->aircraft().all().empty() ? 0 : 1;
            int off = -1;
            for (int i = 0; i < 2400 && off < 0 && wheels[clan] <= 3 && !sim->aircraft().all().empty(); ++i) {
                sim->step();
                CHECK(longFlung(*sim) == 0);
                off = i > 60 && sim->things().registry().view<Rider>().size() == 0 ? i : off;
            }
            CHECK((sim->aircraft().all().empty() || off > 0 || wheels[clan] > 3));
        }
    }
    MESSAGE(wheels[0] << " of 30 parties on motorcycles");
    CHECK(wheels[0] >= 1);
    CHECK(wheels[1] == 0);
}

TEST_CASE("long rides: a mounted attack rides its enemies down, and nobody of its own") {
    auto sim = longSim(18, 128);
    const Entity rider = longPawn(*sim, 20, 60, "Gun_Autopistol");
    const uint32_t bike = longBike(*sim, 20.5f, 60.5f, 2);
    std::string why;
    LONG_REQUIRE(sim->riding().mountCraft(rider, bike, 0, false, why));
    sim->submit(SetFactionCommand{rider, 2});
    sim->step();
    const entt::registry& reg = sim->things().registry();
    CHECK_FALSE(ridesDown(reg, rider));
    sim->things().registry().get<Rider>(rider).stay = true;
    CHECK(ridesDown(reg, rider));
}

TEST_CASE("long rides: hundreds of people on the map") {
    // 300 people walking to and fro, 40 mounts: what riding costs a step.
    double took[2] = {0.0, 0.0};
    for (const bool rides : {false, true}) {
        auto sim = longSim(19, 384);
        std::vector<Entity> people;
        for (int i = 0; i < 300; ++i) {
            people.push_back(longWorker(*sim, 20 + (i % 20) * 3, 60 + (i / 20) * 12));
        }
        for (int i = 0; i < 20; ++i) {
            longHorse(*sim, 100 + i * 5, 70 + i * 8);
            longBike(*sim, 102.5f + static_cast<float>(i) * 5.0f, 66.5f + static_cast<float>(i) * 8.0f);
        }
        RideCommand trips;
        trips.action = RideAction::AutoTrips;
        trips.on = rides;
        sim->submit(trips);
        sim->submit(CreateStockpileCommand{CellRect{340, 100, 20, 20, 0}});
        for (int i = 0; i < 300; ++i) {
            const Entity steel = sim->things().spawn("Steel", CellPos{300 + i % 30, 100 + i / 30 * 8, 0}, 20);
            sim->submit(OrderHaulCommand{people[static_cast<size_t>(i)], steel});
        }
        sim->stepMany(60);
        int riding = 0;
        int flung = 0;
        const auto from = std::chrono::steady_clock::now();
        for (int i = 0; i < 1200; ++i) {
            sim->step();
            flung += longFlung(*sim);
            riding = std::max(riding, static_cast<int>(sim->things().registry().view<Rider>().size()));
        }
        took[rides ? 1 : 0] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 1200.0;
        MESSAGE(std::string(rides ? "with" : "without") << " trips: " << took[rides ? 1 : 0] << " ms a step, " << riding << " riding at once, " << flung << " run over");
        CHECK(flung == 0);
        CHECK((riding > 5) == rides);
    }
}
