// Calling your own horse, utahraptor or motorcycle (sneed 2026-12-27, docs/design/mount-calls.md): whose it is, coming from out of
// sight, being sent away, dying and the wait for another, nothing ever got out of one, saves, replays and other maps.

#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Breeding.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/MountCalls.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define CALL_REQUIRE(...)                                   \
    do {                                                    \
        const bool callOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(callOk, #__VA_ARGS__);                \
        if (!callOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

constexpr int kHorse = static_cast<int>(CallKind::Horse);
constexpr int kBike = static_cast<int>(CallKind::Motorcycle);
constexpr int kTenMinutes = 600 * 30;

std::shared_ptr<const DefDatabase> callTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct CallScene {
    std::unique_ptr<Sim> sim;
    Entity pawn = kNoEntity;

    explicit CallScene(uint64_t seed = 7, int size = 160) : sim(std::make_unique<Sim>(SimSettings{seed, size, 0, 0, true}, callTestDefs())) {
        pawn = sim->things().spawn("Human", CellPos{size / 2, size / 2, 0});
        sim->things().registry().emplace<Colonist>(pawn);
        sim->jobs().addWorker(pawn);
        sim->submit(ControlPawnCommand{pawn});
        sim->step();
    }

    entt::registry& reg() { return sim->things().registry(); }
    Position at() { return reg().get<Position>(pawn); }
    const CallRecord& record(int kind) const { return sim->mountCallSystem().state().records[static_cast<size_t>(kind)]; }

    Entity horse(int dx = 1, const char* def = "Horse") {
        const CellPos c = cellOf(at());
        const Entity e = sim->things().spawn(def, CellPos{c.x + dx, c.y, 0});
        reg().get<Animal>(e).wild = false;
        return e;
    }

    uint32_t bike(float dx = 1.5f) {
        uint32_t id = 0;
        std::string error;
        CHECK(sim->aircraft().spawn(sim->defs().idOf("Things", "Vehicle_Motorcycle"), at().x + dx, at().y, 0.0f, 1, id, error));
        return id;
    }

    // On it, sat down, and off again: it is the player's then.
    void rideOnce(Entity mount, uint32_t craft = 0) {
        RideCommand on;
        on.pawn = pawn;
        on.mount = mount;
        on.craft = craft;
        sim->submit(on);
        for (int i = 0; i < 260; ++i) {
            sim->step();
        }
        CHECK(sim->riding().of(pawn) != nullptr);
        getOff();
    }

    void getOff() {
        RideCommand off;
        off.action = RideAction::Dismount;
        off.pawn = pawn;
        sim->submit(off);
        for (int i = 0; i < 120; ++i) {
            sim->step();
        }
        CHECK(sim->riding().of(pawn) == nullptr);
    }

    // Calls and takes one step; why not, or empty.
    std::string call(int kind = -1, MountCallAction action = MountCallAction::Call) {
        MountCallCommand c;
        c.action = action;
        c.kind = kind;
        c.viewX = 1.0f;
        sim->submit(c);
        sim->step();
        for (const Event& e : sim->events()) {
            if (e.type == EventType::CommandFailed) {
                return e.message;
            }
        }
        return std::string();
    }

    Entity body(int kind) {
        for (const auto [e, own] : reg().view<const OwnMount>().each()) {
            if (own.kind == kind && !own.former) {
                return e;
            }
        }
        return kNoEntity;
    }

    const Aircraft* machine() const {
        for (const Aircraft& a : sim->aircraft().all()) {
            if (a.own.kind == kBike && !a.own.former) {
                return &a;
            }
        }
        return nullptr;
    }

    float away(Entity e) {
        const Position p = reg().get<Position>(e);
        return std::hypot(p.x - at().x, p.y - at().y);
    }

    // Steps until nothing is on its way, `most` at most; the longest single move of the called animal.
    float settle(int kind, int most, int& steps) {
        float jump = 0.0f;
        steps = 0;
        while (steps < most && sim->mountCallSystem().run(static_cast<uint8_t>(kind)) != nullptr) {
            const Entity e = body(kind);
            const Position was = e != kNoEntity ? reg().get<Position>(e) : Position{};
            sim->step();
            ++steps;
            if (e != kNoEntity && reg().valid(e)) {
                const Position now = reg().get<Position>(e);
                jump = std::max(jump, std::hypot(now.x - was.x, now.y - was.y));
            }
        }
        return jump;
    }

    void wall(int x0, int y0, int x1, int y1) {
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                sim->things().spawn("Wall", CellPos{x, y, 0});
            }
        }
    }
};

}  // namespace

TEST_CASE("mount calls: the data says what can be called") {
    CHECK(MountCallSystem::kindOf(*callTestDefs()->find("Things", "Horse")) == kHorse);
    CHECK(MountCallSystem::kindOf(*callTestDefs()->find("Things", "Utahraptor")) == static_cast<int>(CallKind::Raptor));
    CHECK(MountCallSystem::kindOf(*callTestDefs()->find("Things", "Vehicle_Motorcycle")) == kBike);
    CHECK(MountCallSystem::kindOf(*callTestDefs()->find("Things", "TRex")) == -1);
    CHECK(MountCallSystem::kindOf(*callTestDefs()->find("Things", "Vehicle_Buggy")) == -1);
    CHECK(MountCallRules::read(*callTestDefs()).respawnSeconds == 600.0f);
}

TEST_CASE("mount calls: the first horse the player rides is theirs, and it comes when called") {
    CallScene s;
    CHECK(s.call().find("no mount to call yet") != std::string::npos);
    CHECK(s.call(kBike).find("no motorcycle yet") != std::string::npos);
    const Entity horse = s.horse();
    CHECK_FALSE(s.reg().all_of<OwnMount>(horse));
    s.rideOnce(horse);
    CHECK(s.record(kHorse).owned);
    CHECK(s.body(kHorse) == horse);
    CHECK(s.sim->mountCalls()[kHorse].state == CallState::Here);

    // 40 m off: it comes on its own feet.
    Position& pos = s.reg().get<Position>(horse);
    pos.x = s.at().x + 40.0f;
    pos.y = s.at().y;
    CHECK(s.call() == "");
    CHECK(s.sim->mountCalls()[kHorse].state == CallState::Coming);
    CHECK(s.call(kHorse).find("on its way") != std::string::npos);
    int steps = 0;
    const float jump = s.settle(kHorse, 1200, steps);
    MESSAGE("40 m in " << steps / 30.0f << " s, " << s.away(horse) << " m off at the end, " << jump << " m in its longest step");
    CHECK(s.body(kHorse) == horse);
    CHECK(s.away(horse) < 5.0f);
    CHECK(s.away(horse) > 1.0f);
    CHECK(jump < 0.6f);
    CHECK(steps < 300);
    CHECK_FALSE(s.reg().any_of<Called, Mount>(horse));
    // It waits there, and can be ridden.
    s.sim->stepMany(300);
    CHECK(s.away(horse) < 6.0f);
    std::string error;
    CHECK_MESSAGE(s.sim->riding().canRide(s.pawn, horse, false, error), error);
}

TEST_CASE("mount calls: getting on while it is still coming") {
    CallScene s;
    const Entity horse = s.horse();
    s.rideOnce(horse);
    s.reg().get<Position>(horse).x += 30.0f;
    CHECK(s.call() == "");
    s.sim->stepMany(20);
    std::string error;
    CHECK_MESSAGE(s.sim->riding().mount(s.pawn, horse, false, error), error);
    s.sim->stepMany(3);
    CHECK(s.sim->mountCallSystem().run(kHorse) == nullptr);
    CHECK(s.sim->riding().onAnimal(s.pawn));
    CHECK(s.reg().get<Mount>(horse).rider == s.pawn);
    CHECK_FALSE(s.reg().all_of<Called>(horse));
}

TEST_CASE("mount calls: sent away it goes out of sight and is kept; called, the same horse comes from where it isn't seen") {
    CallScene s;
    const CellPos c = cellOf(s.at());
    s.wall(c.x - 30, c.y - 24, c.x - 8, c.y - 23);  // something to come from behind
    const Entity horse = s.horse();
    std::string error;
    CHECK(s.sim->husbandry().careFor(horse) != nullptr);
    s.sim->husbandry().careFor(horse)->name = "Roach";
    s.rideOnce(horse);
    const uint64_t look = s.record(kHorse).look;
    const bool mare = s.sim->breeding().female(horse);
    const uint8_t coat = static_cast<uint8_t>(s.sim->animals().look(horse, mare).coat);
    // Beside the player one tap sends it away.
    CHECK(s.call() == "");
    CHECK(s.sim->mountCalls()[kHorse].state == CallState::Leaving);
    int steps = 0;
    s.settle(kHorse, 2400, steps);
    s.sim->stepMany(2);
    MESSAGE("gone after " << steps / 30.0f << " s");
    CHECK_FALSE(s.sim->things().spawned(horse));
    CHECK(s.body(kHorse) == kNoEntity);
    CHECK(s.sim->mountCalls()[kHorse].state == CallState::Away);
    CHECK(s.sim->mountCalls()[kHorse].label == "Roach");
    CHECK(s.record(kHorse).readyAt == 0);

    CHECK(s.call() == "");
    const Entity back = s.body(kHorse);
    CALL_REQUIRE(back != kNoEntity);
    const Position from = s.reg().get<Position>(back);
    MESSAGE("comes from " << s.away(back) << " m");
    CHECK(s.away(back) > 15.0f);
    CHECK_FALSE(s.sim->mountCallSystem().sees(s.pawn, from.x, from.y));
    CHECK(s.settle(kHorse, 1800, steps) < 0.6f);
    CHECK(s.away(back) < 5.0f);
    CHECK(s.sim->husbandry().care(back)->name == "Roach");
    CHECK(s.sim->husbandry().isTame(back));
    CHECK(s.sim->animals().isAdult(back));
    CHECK(s.sim->breeding().female(back) == mare);
    CHECK(static_cast<uint8_t>(s.sim->animals().look(back, mare).coat) == coat);
    CHECK(s.record(kHorse).look == look);
}

TEST_CASE("mount calls: left far away it is brought near again, wounds and all") {
    CallScene s(7, 256);
    const Entity horse = s.horse();
    s.rideOnce(horse);
    Position& pos = s.reg().get<Position>(horse);
    pos.x = 20.5f;
    pos.y = 20.5f;
    CHECK(s.away(horse) > 120.0f);
    CHECK(s.call() == "");
    CHECK(s.body(kHorse) == horse);  // the same body
    CHECK(s.away(horse) < 85.0f);
    int steps = 0;
    s.settle(kHorse, 1800, steps);
    CHECK(s.away(horse) < 5.0f);
}

TEST_CASE("mount calls: dead, it can't be butchered and another comes only after ten minutes") {
    CallScene s;
    const Entity horse = s.horse();
    s.rideOnce(horse);
    std::string error;
    CHECK_FALSE(s.sim->husbandry().markSlaughter(horse, true, error));
    CHECK_FALSE(s.sim->husbandry().release(horse, error));
    CHECK_FALSE(s.sim->breeding().breedingAllowed(horse));
    s.sim->health().kill(horse, DeathCause::BloodLoss);
    CHECK_FALSE(s.sim->husbandry().isCorpse(horse));
    s.sim->stepMany(12);
    CHECK_FALSE(s.sim->husbandry().isCorpse(horse));
    CHECK(s.reg().get<OwnMount>(horse).former);
    CHECK(s.sim->mountCalls()[kHorse].state == CallState::Dead);
    CHECK(s.sim->mountCalls()[kHorse].waitSeconds > 595);
    CHECK(s.sim->mountCalls()[kHorse].waitSeconds <= 600);
    CHECK(s.call().find("another comes in 10 minutes") != std::string::npos);
    s.sim->stepMany(kTenMinutes - 60);
    CHECK(s.call().find("died") != std::string::npos);
    s.sim->stepMany(80);
    const std::string why = s.call();
    CHECK_MESSAGE(why == "", why);
    const Entity next = s.body(kHorse);
    CALL_REQUIRE(next != kNoEntity);
    CHECK(next != horse);
    CHECK(s.sim->animals().isAdult(next));
    if (s.reg().valid(horse)) {
        CHECK_FALSE(s.sim->husbandry().isCorpse(horse));  // still not
    }
    int steps = 0;
    s.settle(kHorse, 1800, steps);
    CHECK(s.away(next) < 5.0f);
}

TEST_CASE("mount calls: an ordinary horse can still be butchered") {
    CallScene s;
    const Entity mine = s.horse(1);
    const Entity other = s.horse(3);
    s.rideOnce(mine);
    s.sim->health().kill(other, DeathCause::BloodLoss);
    CHECK(s.sim->husbandry().isCorpse(other));
}

TEST_CASE("mount calls: the key on another horse makes that one the player's") {
    CallScene s;
    const Entity first = s.horse(1);
    const Entity second = s.horse(3);
    s.rideOnce(first);
    s.reg().get<Position>(second) = s.at();  // it may have wandered off meanwhile
    s.rideOnce(second);
    CHECK(s.body(kHorse) == first);  // riding it alone doesn't
    std::string error;
    CHECK(s.sim->riding().mount(s.pawn, second, false, error));
    s.sim->step();
    CHECK(s.call() == "");
    CHECK(s.body(kHorse) == second);
    CHECK(s.reg().get<OwnMount>(first).former);
    CHECK(s.call().find("riding already") != std::string::npos);
}

TEST_CASE("mount calls: not where it makes no sense") {
    CallScene s;
    const Entity horse = s.horse();
    s.rideOnce(horse);
    s.reg().get<Position>(horse).x += 30.0f;
    s.sim->submit(ControlPawnCommand{kNoEntity});
    s.sim->step();
    CHECK(s.call().find("take control") != std::string::npos);
    s.sim->submit(ControlPawnCommand{s.pawn});
    s.sim->step();
    // Shut in: no way to them.
    const CellPos c = cellOf(s.at());
    s.wall(c.x - 6, c.y - 6, c.x + 6, c.y - 6);
    s.wall(c.x - 6, c.y + 6, c.x + 6, c.y + 6);
    s.wall(c.x - 6, c.y - 5, c.x - 6, c.y + 5);
    s.wall(c.x + 6, c.y - 5, c.x + 6, c.y + 5);
    const std::string why = s.call();
    MESSAGE(why);
    CHECK(why != "");
    CHECK(s.sim->mountCallSystem().run(kHorse) == nullptr);
    CHECK(s.body(kHorse) == horse);
    // Under a roof.
    s.sim->stepMany(120);
    if (s.sim->map().roof(cellOf(s.at())) != Roof::None) {
        CHECK(s.call(kHorse).find("roof") != std::string::npos);
    }
}

TEST_CASE("mount calls: the motorcycle drives up by itself, and wrecked it is ten minutes gone") {
    CallScene s;
    const uint32_t bike = s.bike();
    s.rideOnce(kNoEntity, bike);
    CHECK(s.record(kBike).owned);
    CALL_REQUIRE(s.machine() != nullptr);
    // Sent away.
    CHECK(s.call(kBike, MountCallAction::SendAway) == "");
    int steps = 0;
    s.settle(kBike, 2400, steps);
    s.sim->stepMany(2);
    CHECK(s.machine() == nullptr);
    CHECK(s.sim->aircraft().all().empty());
    // And back.
    CHECK(s.call() == "");
    CALL_REQUIRE(s.machine() != nullptr);
    const float from = std::hypot(s.machine()->x - s.at().x, s.machine()->y - s.at().y);
    s.settle(kBike, 1800, steps);
    CALL_REQUIRE(s.machine() != nullptr);
    const float off = std::hypot(s.machine()->x - s.at().x, s.machine()->y - s.at().y);
    MESSAGE("from " << from << " m in " << steps / 30.0f << " s, " << off << " m off at the end");
    CHECK(from > 15.0f);
    CHECK(off < 6.0f);
    CHECK(s.machine()->phase == AircraftPhase::Parked);
    CHECK_FALSE(s.machine()->alone);
    CHECK_FALSE(s.sim->health().incapacitated(s.pawn));  // it didn't run anybody over
    s.sim->stepMany(60);
    CHECK(std::hypot(s.machine()->vx, s.machine()->vy) < 0.1f);

    s.sim->aircraft().damage(s.machine()->id, 1000.0f, kNoEntity);
    s.sim->stepMany(20);
    CHECK(s.sim->mountCalls()[kBike].state == CallState::Dead);
    CHECK(s.call(kBike).find("wrecked") != std::string::npos);
    CHECK(s.sim->things().itemsAt(cellOf(s.at())).empty());
}

TEST_CASE("mount calls: sent away hurt, it rests first") {
    CallScene s;
    const uint32_t bike = s.bike();
    s.rideOnce(kNoEntity, bike);
    s.sim->aircraft().damage(bike, 70.0f, kNoEntity);
    CHECK(s.call(kBike, MountCallAction::SendAway) == "");
    int steps = 0;
    s.settle(kBike, 2400, steps);
    s.sim->stepMany(2);
    const CallView view = s.sim->mountCalls()[kBike];
    CHECK(view.state == CallState::Resting);
    CHECK(view.waitSeconds > 250);
    CHECK(view.waitSeconds < 350);
    CHECK(s.call(kBike).find("being mended") != std::string::npos);
}

TEST_CASE("mount calls: a horse on its way survives a save, and the whole of it a replay") {
    CallScene s;
    const Entity horse = s.horse();
    s.rideOnce(horse);
    s.reg().get<Position>(horse).x += 40.0f;
    CHECK(s.call() == "");
    s.sim->stepMany(25);
    CALL_REQUIRE(s.sim->mountCallSystem().run(kHorse) != nullptr);
    SaveLoadResult loaded = loadSim(saveSim(*s.sim), callTestDefs());
    CALL_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    CHECK(loaded.sim->mountCalls()[kHorse].state == CallState::Coming);
    bool same = true;
    for (int i = 0; i < 400 && same; ++i) {
        s.sim->step();
        loaded.sim->step();
        same = s.sim->stateHash() == loaded.sim->stateHash();
    }
    CHECK(same);
    CHECK(loaded.sim->mountCallSystem().run(kHorse) == nullptr);
    CHECK(loaded.sim->mountCalls()[kHorse].state == CallState::Here);

    const std::string text = writeReplay(recordReplay(*s.sim));
    CHECK(text.find("\"MountCall\"") != std::string::npos);
    Replay back;
    std::string error;
    CHECK_MESSAGE(readReplay(text, back, error), error);
}

TEST_CASE("mount calls: a motorcycle on its way survives a save") {
    CallScene s;
    const uint32_t bike = s.bike();
    s.rideOnce(kNoEntity, bike);
    s.sim->aircraft().place(bike, s.at().x + 45.0f, s.at().y, 0.0f);
    CHECK(s.call() == "");
    s.sim->stepMany(40);
    CALL_REQUIRE(s.sim->mountCallSystem().run(kBike) != nullptr);
    SaveLoadResult loaded = loadSim(saveSim(*s.sim), callTestDefs());
    CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
    CALL_REQUIRE(loaded.sim != nullptr);
    bool same = loaded.sim->stateHash() == s.sim->stateHash();
    for (int i = 0; i < 400 && same; ++i) {
        s.sim->step();
        loaded.sim->step();
        same = s.sim->stateHash() == loaded.sim->stateHash();
    }
    CHECK(same);
    CHECK(loaded.sim->mountCallSystem().run(kBike) == nullptr);
}

TEST_CASE("mount calls: it comes to another map, the same body, and home again") {
    SimSettings settings;
    settings.seed = 42;
    settings.mapSize = 96;
    settings.scenario = "Crashlanded";
    settings.world.enabled = true;
    Sim sim(settings, callTestDefs());
    sim.stepMany(5);
    const auto hero = [](const Sim& on) {
        for (const auto [e, c] : on.things().registry().view<const Colonist>().each()) {
            if (c.protagonist && on.things().spawned(e)) {
                return e;
            }
        }
        return kNoEntity;
    };
    const Entity me = hero(sim);
    CALL_REQUIRE(me != kNoEntity);
    sim.submit(ControlPawnCommand{me});
    sim.step();
    entt::registry& reg = sim.things().registry();
    const Entity horse = sim.things().spawn("Horse", cellOf(reg.get<Position>(me)));
    reg.get<Animal>(horse).wild = false;
    sim.husbandry().careFor(horse)->name = "Roach";
    std::string error;
    CHECK_MESSAGE(sim.riding().mount(me, horse, false, error), error);
    sim.stepMany(30);
    CHECK(sim.mountCalls()[kHorse].state == CallState::Here);

    const World& w = *sim.world();
    int wild = -1;
    for (int d = 0; d < 8 && wild < 0; ++d) {
        const int tile = w.neighbour(w.startTile(), d);
        if (tile >= 0 && w.canVisit(tile) && w.tile(tile).settlement == kNoSettlement) {
            wild = tile;
        }
    }
    CALL_REQUIRE(wild >= 0);
    GodModeCommand go;
    go.action = GodModeAction::Travel;
    go.recipe = std::to_string(wild);
    sim.submit(go);
    sim.stepMany(5);
    Sim* const there = sim.otherMap(wild);
    CALL_REQUIRE(there != nullptr);
    const Entity away = hero(*there);
    CALL_REQUIRE(away != kNoEntity);
    CHECK(sim.mountCalls()[kHorse].state == CallState::Away);

    MountCallCommand call;
    sim.submit(call);
    sim.step();
    for (const Event& e : sim.events()) {
        CHECK_MESSAGE(e.type != EventType::CommandFailed, e.message);
    }
    CHECK_FALSE((sim.things().exists(horse) && sim.things().spawned(horse)));
    CALL_REQUIRE(there->mountCallSystem().run(kHorse) != nullptr);
    const Entity came = there->mountCallSystem().run(kHorse)->animal;
    CHECK(there->husbandry().care(came)->name == "Roach");
    for (int i = 0; i < 1800 && there->mountCallSystem().run(kHorse) != nullptr; ++i) {
        sim.step();
    }
    const Position a = there->things().registry().get<Position>(came);
    const Position b = there->things().registry().get<Position>(away);
    CHECK(std::hypot(a.x - b.x, a.y - b.y) < 6.0f);
    CHECK(sim.mountCalls()[kHorse].state == CallState::Here);

    // Saved over there, with the horse out.
    SaveLoadResult loaded = loadSim(saveSim(sim), callTestDefs());
    CALL_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->mountCalls()[kHorse].state == CallState::Here);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
}
