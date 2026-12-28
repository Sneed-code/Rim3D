// Riding (sneed 2026-12-22, docs/design/riding.md): pawns on horses and in ground vehicles, driven by the fighter AI or by the
// player, shooting their own guns from the saddle and the seats; falls; riders in raids; rides to far jobs; saves and replays.

#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define RIDE_REQUIRE(...)                                   \
    do {                                                    \
        const bool rideOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(rideOk, #__VA_ARGS__);                \
        if (!rideOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> rideTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> rideTestSim(uint64_t seed = 7, int size = 128) {
    return std::make_unique<Sim>(SimSettings{seed, size, 0, 0, true}, rideTestDefs());
}

Entity rideTestAnimal(Sim& sim, const char* def, int x, int y, bool tame = true) {
    const Entity animal = sim.things().spawn(def, CellPos{x, y, 0});
    if (tame) {
        sim.things().registry().get<Animal>(animal).wild = false;
    }
    return animal;
}

Entity rideTestPawn(Sim& sim, int x, int y, const char* gun = nullptr) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    if (gun != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", gun)));
    }
    return pawn;
}

uint32_t rideTestCraft(Sim& sim, const char* def, float x, float y, uint32_t faction = 1) {
    uint32_t id = 0;
    std::string error;
    CHECK_MESSAGE(sim.aircraft().spawn(sim.defs().idOf("Things", def), x, y, 0.0f, faction, id, error), error);
    return id;
}

void rideTestRide(Sim& sim, Entity pawn, Entity mount, uint32_t craft = 0) {
    RideCommand c;
    c.pawn = pawn;
    c.mount = mount;
    c.craft = craft;
    sim.submit(c);
}

float rideTestDist(Sim& sim, Entity a, Entity b) {
    const Position& p = sim.things().registry().get<Position>(a);
    const Position& q = sim.things().registry().get<Position>(b);
    return std::sqrt((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y));
}

// Keeps a pawn or an animal unhurt, so a test about riding isn't ended by a lucky shot.
void rideTestHeal(Sim& sim, Entity e) {
    sim.things().registry().replace<Health>(e, Health{});
    sim.health().refresh(e);
}

std::string rideTestFailed(const Sim& sim) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            return e.message;
        }
    }
    return std::string();
}

}  // namespace

TEST_CASE("riding: what can be ridden comes from the data") {
    auto sim = rideTestSim(7, 64);
    const RideSpec* horse = sim->riding().spec(sim->defs().idOf("Things", "Horse"));
    RIDE_REQUIRE(horse != nullptr);
    CHECK(horse->caravanSpeed == doctest::Approx(1.6f));
    CHECK(sim->riding().spec(sim->defs().idOf("Things", "Dromedary")) != nullptr);
    CHECK(sim->riding().spec(sim->defs().idOf("Things", "Elephant")) != nullptr);
    CHECK(sim->riding().spec(sim->defs().idOf("Things", "Cow")) == nullptr);
    CHECK(sim->riding().spec(sim->defs().idOf("Things", "Utahraptor")) != nullptr);
    CHECK(sim->riding().spec(sim->defs().idOf("Things", "TRex")) != nullptr);
    CHECK(sim->riding().spec(sim->defs().idOf("Things", "Raptor")) == nullptr);  // 75 kg: too small to carry anyone
    CHECK(sim->aircraft().spec(sim->defs().idOf("Things", "Vehicle_Buggy"))->seats.size() == 3);
    CHECK(sim->aircraft().spec(sim->defs().idOf("Things", "Vehicle_Motorcycle"))->seats.size() == 3);
}

TEST_CASE("riding: only a tame, grown animal nearby, and only one rider") {
    auto sim = rideTestSim(7, 64);
    const Entity pawn = rideTestPawn(*sim, 20, 20);
    const Entity other = rideTestPawn(*sim, 22, 20);
    const Entity wild = rideTestAnimal(*sim, "Horse", 21, 20, false);
    const Entity foal = rideTestAnimal(*sim, "Horse", 20, 21);
    sim->things().registry().get<Animal>(foal).bornAt = 0;
    const Entity cow = rideTestAnimal(*sim, "Cow", 19, 20);
    const Entity far = rideTestAnimal(*sim, "Horse", 40, 40);
    const Entity good = rideTestAnimal(*sim, "Horse", 21, 21);
    std::string why;
    CHECK_FALSE(sim->riding().mount(pawn, wild, true, why));
    CHECK_FALSE(sim->riding().mount(pawn, foal, true, why));
    CHECK_FALSE(sim->riding().mount(pawn, cow, true, why));
    CHECK_FALSE(sim->riding().mount(pawn, far, true, why));
    CHECK_MESSAGE(sim->riding().mount(pawn, good, true, why), why);
    CHECK_FALSE(sim->riding().mount(other, good, true, why));
    CHECK_FALSE(sim->riding().mount(pawn, far, false, why));  // on one already
    CHECK(rideLift(sim->things().registry(), pawn) > 0.3f);
    CHECK(sim->riding().dismount(pawn, why));
    CHECK(rideLift(sim->things().registry(), pawn) == 0.0f);
    CHECK_FALSE(sim->things().registry().all_of<Mount>(good));
}

TEST_CASE("riding: a drafted pawn walks to a horse, gets on, and rides much faster than it walks") {
    auto sim = rideTestSim();
    const Entity pawn = rideTestPawn(*sim, 20, 64);
    const Entity horse = rideTestAnimal(*sim, "Horse", 30, 64);
    sim->submit(DraftCommand{pawn, true});
    sim->step();
    rideTestRide(*sim, pawn, horse);
    sim->step();
    CHECK(rideTestFailed(*sim).empty());
    for (int i = 0; i < 600 && !sim->riding().onAnimal(pawn); ++i) {
        sim->step();
    }
    RIDE_REQUIRE(sim->riding().onAnimal(pawn));
    CHECK(sim->things().registry().get<Mount>(horse).rider == pawn);
    sim->submit(MoveOrderCommand{pawn, CellPos{110, 64, 0}});
    float top = 0.0f;
    int steps = 0;
    for (; steps < 900; ++steps) {
        sim->step();
        const Position& at = sim->things().registry().get<Position>(pawn);
        top = std::max(top, sim->riding().of(pawn)->pace * 30.0f);
        CHECK(rideTestDist(*sim, pawn, horse) < 0.01f);  // the horse is under it all the way
        if (std::fabs(at.x - 110.5f) < 2.0f && std::fabs(at.y - 64.5f) < 2.0f) {
            break;
        }
    }
    MESSAGE("80 m in " << steps / 30.0 << " s, top speed " << top << " m/s");
    CHECK(steps < 400);
    CHECK(top > 10.0f);
    CHECK(top < 14.0f);
    // It pulls up there and stands.
    for (int i = 0; i < 90; ++i) {
        sim->step();
    }
    CHECK(sim->riding().of(pawn)->pace < 0.01f);
    // The snapshot says who sits on what.
    Snapshot snap;
    sim->writeSnapshot(snap);
    bool sawRider = false;
    bool sawHorse = false;
    for (const ThingView& t : snap.things) {
        if (t.id == pawn) {
            sawRider = true;
            CHECK(t.mount == horse);
            CHECK(t.posture == PawnPosture::Sit);
        } else if (t.id == horse) {
            sawHorse = true;
            CHECK(t.mountedBy == pawn);
        }
    }
    CHECK(sawRider);
    CHECK(sawHorse);
    RideCommand off;
    off.action = RideAction::Dismount;
    off.pawn = pawn;
    sim->submit(off);
    sim->step();
    CHECK(sim->riding().of(pawn) == nullptr);
    CHECK_FALSE(sim->things().registry().all_of<Mount>(horse));
}

TEST_CASE("riding: the player rides with PilotCommand and shoots from the saddle") {
    auto sim = rideTestSim();
    const Entity pawn = rideTestPawn(*sim, 30, 64, "Gun_AssaultRifle");
    sim->things().registry().emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    sim->submit(ControlPawnCommand{pawn});
    const Entity horse = rideTestAnimal(*sim, "Horse", 31, 64);
    sim->step();
    rideTestRide(*sim, pawn, horse);
    sim->step();
    RIDE_REQUIRE(sim->riding().onAnimal(pawn));
    for (int i = 0; i < 200 && sim->riding().boarding(pawn); ++i) {
        sim->step();
    }
    PilotCommand reins;
    reins.pawn = pawn;
    reins.fx = 1.0f;
    reins.boost = true;
    for (int i = 0; i < 120; ++i) {
        sim->submit(reins);
        sim->step();
    }
    const Position at = sim->things().registry().get<Position>(pawn);
    MESSAGE("galloped " << at.x - 31.5f << " m in 4 s");
    CHECK(at.x > 52.0f);
    CHECK(sim->riding().of(pawn)->wind < 1.0f);
    // It turns in an arc: asked to go back, it doesn't flip round on the spot.
    reins.fx = -1.0f;
    sim->submit(reins);
    sim->step();
    CHECK(sim->riding().of(pawn)->headX > 0.8f);
    for (int i = 0; i < 120; ++i) {
        sim->submit(reins);
        sim->step();
    }
    CHECK(sim->riding().of(pawn)->headX < -0.95f);
    // Shots, on the move.
    int shots = 0;
    for (int i = 0; i < 90; ++i) {
        sim->submit(reins);
        ShootCommand shoot;
        shoot.pawn = pawn;
        const Position& p = sim->things().registry().get<Position>(pawn);
        shoot.x = p.x - 30.0f;
        shoot.y = p.y + 5.0f;
        shoot.z = 1.0f;
        shoot.player = true;
        sim->submit(shoot);
        sim->step();
        for (const Event& e : sim->events()) {
            shots += e.type == EventType::ShotFired ? 1 : 0;
        }
    }
    CHECK(shots > 0);
    // No rolling about on horseback.
    sim->submit(DodgeRollCommand{pawn, 1.0f, 0.0f});
    sim->step();
    CHECK_FALSE(rideTestFailed(*sim).empty());
}

TEST_CASE("riding: getting on and off takes a moment, during which neither goes anywhere") {
    auto sim = rideTestSim(5, 96);
    const Entity pawn = rideTestPawn(*sim, 40, 41, "Gun_AssaultRifle");
    const Entity horse = rideTestAnimal(*sim, "Horse", 40, 40);
    sim->submit(ControlPawnCommand{pawn});
    sim->step();
    entt::registry& reg = sim->things().registry();
    reg.get<Posture>(horse).facingX = -1.0f;  // at y + 1 of a horse that looks along -x: its left
    reg.get<Posture>(horse).facingY = 0.0f;
    const Position stood = reg.get<Position>(horse);
    CHECK_FALSE(reg.all_of<Saddled>(horse));
    std::string why;
    RIDE_REQUIRE(sim->riding().mount(pawn, horse, true, why));
    CHECK(sim->riding().boarding(pawn));
    CHECK(reg.all_of<Saddled>(horse));
    const int steps = sim->riding().spec(reg.get<Thing>(horse).def)->onSteps;
    float before = -1.0f;
    Snapshot shown;
    for (int i = 0; i < steps - 1; ++i) {
        PilotCommand reins;
        reins.pawn = pawn;
        reins.fx = 1.0f;
        sim->submit(reins);
        ShootCommand shoot;
        shoot.pawn = pawn;
        shoot.x = 60.0f;
        shoot.y = 40.0f;
        shoot.player = true;
        sim->submit(shoot);
        sim->step();
        for (const Event& e : sim->events()) {
            CHECK(e.type != EventType::ShotFired);
        }
        sim->writeSnapshot(shown);
        const ThingView* view = shown.find(pawn);
        RIDE_REQUIRE(view != nullptr);
        CHECK(view->climbing == 1);
        CHECK(view->climbSide == 1);
        CHECK(view->climbShare > before);
        CHECK(view->climbShare <= 1.0f);
        before = view->climbShare;
        if (i == steps / 2) {
            SaveLoadResult loaded = loadSim(saveSim(*sim), rideTestDefs());
            RIDE_REQUIRE(loaded.sim != nullptr);
            CHECK(loaded.sim->riding().boarding(pawn));
            CHECK(loaded.sim->stateHash() == sim->stateHash());
        }
    }
    CHECK(rideTestDist(*sim, pawn, horse) < 0.01f);
    CHECK(std::fabs(reg.get<Position>(horse).x - stood.x) < 0.01f);
    CHECK(shown.find(horse)->tacked);
    sim->step();
    sim->step();
    CHECK_FALSE(sim->riding().boarding(pawn));
    sim->writeSnapshot(shown);
    CHECK(shown.find(pawn)->climbing == 0);
    // Down again: beside the horse at once in the sim, drawn climbing down, and neither walks off meanwhile.
    RIDE_REQUIRE(sim->riding().dismount(pawn, why));
    CHECK(sim->riding().gettingOff(pawn));
    const Position down = reg.get<Position>(pawn);
    for (int i = 0; i < 20; ++i) {
        DirectMoveCommand walk;
        walk.pawn = pawn;
        walk.x = down.x + 1.0f;
        walk.y = down.y;
        sim->submit(walk);
        sim->step();
    }
    sim->writeSnapshot(shown);
    const ThingView* off = shown.find(pawn);
    RIDE_REQUIRE(off != nullptr);
    CHECK(off->climbing == -1);
    CHECK(off->climbMount == horse);
    CHECK(off->mount == kNoEntity);
    CHECK(std::fabs(reg.get<Position>(pawn).x - down.x) < 0.01f);
    CHECK(std::fabs(reg.get<Position>(horse).x - stood.x) < 0.01f);
    SaveLoadResult loaded = loadSim(saveSim(*sim), rideTestDefs());
    RIDE_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->riding().gettingOff(pawn));
    CHECK(loaded.sim->things().registry().all_of<Saddled>(horse));
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    for (int i = 0; i < 60; ++i) {
        sim->step();
    }
    CHECK_FALSE(sim->riding().gettingOff(pawn));
}

TEST_CASE("riding: a driver waits until its passenger is in, and hops off a moving machine") {
    auto sim = rideTestSim(6, 128);
    const uint32_t buggy = rideTestCraft(*sim, "Vehicle_Buggy", 40.5f, 60.5f);
    const Entity driver = rideTestPawn(*sim, 40, 62);
    const Entity mate = rideTestPawn(*sim, 40, 58);
    std::string why;
    RIDE_REQUIRE(sim->riding().mountCraft(driver, buggy, 0, true, why));
    CHECK(sim->things().registry().get<Rider>(driver).side == -1);
    RIDE_REQUIRE(sim->riding().mountCraft(mate, buggy, 1, true, why));
    CHECK(sim->things().registry().get<Rider>(mate).side == 1);
    for (int i = 0; i < 200 && (sim->riding().boarding(driver) || sim->riding().boarding(mate)); ++i) {
        PilotCommand wheel;
        wheel.pawn = driver;
        wheel.fx = 1.0f;
        if (sim->riding().boarding(driver)) {
            sim->submit(wheel);
        }
        sim->step();
        CHECK(std::fabs(sim->aircraft().find(buggy)->x - 40.5f) < 0.2f);
    }
    CHECK_FALSE(sim->riding().boarding(driver));
    for (int i = 0; i < 90; ++i) {
        PilotCommand wheel;
        wheel.pawn = driver;
        wheel.fx = 1.0f;
        sim->submit(wheel);
        sim->step();
    }
    CHECK(sim->aircraft().find(buggy)->vx > 3.0f);
    RIDE_REQUIRE(sim->riding().dismount(mate, why));
    CHECK_FALSE(sim->riding().gettingOff(mate));
}

TEST_CASE("riding: a horse doesn't go through walls") {
    auto sim = rideTestSim(7, 64);
    for (int y = 10; y < 54; ++y) {
        sim->things().spawn("Wall", CellPos{40, y, 0});
    }
    const Entity pawn = rideTestPawn(*sim, 30, 30);
    sim->things().registry().emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    sim->submit(ControlPawnCommand{pawn});
    const Entity horse = rideTestAnimal(*sim, "Horse", 31, 30);
    sim->step();
    rideTestRide(*sim, pawn, horse);
    PilotCommand reins;
    reins.pawn = pawn;
    reins.fx = 1.0f;
    reins.boost = true;
    for (int i = 0; i < 200; ++i) {
        sim->submit(reins);
        sim->step();
        CHECK(sim->things().registry().get<Position>(pawn).x < 40.0f);
    }
}

TEST_CASE("riding: fighters on horses keep moving, shoot from the saddle and hit") {
    auto sim = rideTestSim(11);
    std::vector<Entity> riders;
    std::vector<Entity> horses;
    std::string why;
    for (int i = 0; i < 4; ++i) {
        const Entity rider = rideTestPawn(*sim, 20, 50 + i * 6, "Gun_AssaultRifle");
        const Entity horse = rideTestAnimal(*sim, "Horse", 20, 50 + i * 6);
        CHECK_MESSAGE(sim->riding().mount(rider, horse, false, why), why);
        sim->things().registry().get<Rider>(rider).stay = true;  // a mounted attack
        riders.push_back(rider);
        horses.push_back(horse);
        sim->submit(SetFactionCommand{rider, 2});
    }
    std::vector<Entity> foes;
    for (int i = 0; i < 4; ++i) {
        foes.push_back(rideTestPawn(*sim, 60, 55 + i * 4, "Gun_Autopistol"));
        sim->submit(SetFactionCommand{foes.back(), 3});
    }
    int moving = 0;
    int seen = 0;
    int aimedMoving = 0;
    for (int i = 0; i < 1800; ++i) {
        sim->step();
        for (const Entity r : riders) {
            rideTestHeal(*sim, r);
        }
        for (const Entity h : horses) {
            rideTestHeal(*sim, h);
        }
        bool any = false;
        for (const Entity f : foes) {
            any = any || !sim->health().incapacitated(f);
        }
        if (!any) {
            break;
        }
        for (const Entity r : riders) {
            const Rider* on = sim->riding().of(r);
            if (on == nullptr) {
                continue;
            }
            const Shooter* s = sim->things().registry().try_get<Shooter>(r);
            ++seen;
            moving += on->pace * 30.0f > 2.0f ? 1 : 0;
            aimedMoving += s != nullptr && s->phase != ShotPhase::Ready && on->pace * 30.0f > 2.0f ? 1 : 0;
        }
    }
    int down = 0;
    for (const Entity f : foes) {
        down += sim->health().incapacitated(f) ? 1 : 0;
    }
    MESSAGE("moving " << 100 * moving / std::max(1, seen) << "% of the time, " << aimedMoving << " rider steps aiming or shooting on the move, " << down
                      << " of 4 enemies down after " << sim->time().steps / 30 << " s");
    CHECK(moving * 10 > seen * 6);
    CHECK(aimedMoving > 100);
    CHECK(down >= 3);
    for (const Entity r : riders) {
        CHECK(sim->riding().onAnimal(r));
    }
}

// A badly hurt raider on a horse backed against the map's edge (raid soak, seed 1, 12-28): the only ways it was given ran along
// the edge, one each way in turn, so it rode to and fro on the spot for minutes.
TEST_CASE("riding: a hurt rider with its back to the map's edge rides off or stands and fights, never to and fro on the spot") {
    for (const uint64_t seed : {1u, 2u, 3u, 4u}) {
        CAPTURE(seed);
        auto sim = rideTestSim(seed, 96);
        std::string why;
        const Entity rider = rideTestPawn(*sim, 48, 1, "Gun_AssaultRifle");
        const Entity horse = rideTestAnimal(*sim, "Horse", 48, 1);
        CHECK_MESSAGE(sim->riding().mount(rider, horse, false, why), why);
        sim->submit(SetFactionCommand{rider, 2});
        std::vector<Entity> foes;
        for (const int x : {36, 49, 61}) {
            foes.push_back(rideTestPawn(*sim, x, 26));
            sim->submit(SetFactionCommand{foes.back(), 3});
        }
        float sinceX = 48.5f;
        float sinceY = 1.5f;
        int still = 0;
        int worst = 0;
        int turns = 0;
        CellPos last{};
        for (int i = 0; i < 900; ++i) {
            rideTestHeal(*sim, horse);
            Health& h = sim->things().registry().get<Health>(rider);
            h.bloodLoss = 0.0f;
            h.pain = 0.7f;
            sim->step();
            for (const Entity f : foes) {
                rideTestHeal(*sim, f);
            }
            const Fighter* f = sim->things().registry().try_get<Fighter>(rider);
            const Position& pos = sim->things().registry().get<Position>(rider);
            const float dx = pos.x - sinceX;
            const float dy = pos.y - sinceY;
            if (f == nullptr || f->walk == 0 || !sim->riding().onAnimal(rider) || dx * dx + dy * dy > 0.25f) {
                still = 0;
                sinceX = pos.x;
                sinceY = pos.y;
            } else {
                worst = std::max(worst, ++still);
            }
            if (f != nullptr && f->walk != 0 && f->spot != last) {
                last = f->spot;
                ++turns;
            }
        }
        MESSAGE("longest on one spot while riding: " << worst << " steps, " << turns << " ways picked");
        CHECK(worst < 150);
        CHECK(turns < 120);
    }
}

TEST_CASE("riding: fighters drive a motorcycle and a buggy, and a passenger shoots too") {
    auto sim = rideTestSim(12, 160);
    std::string why;
    const Entity biker = rideTestPawn(*sim, 30, 60, "Gun_Autopistol");
    const Entity driver = rideTestPawn(*sim, 30, 90, "Gun_Autopistol");
    const Entity gunner = rideTestPawn(*sim, 30, 92, "Gun_AssaultRifle");
    const uint32_t bike = rideTestCraft(*sim, "Vehicle_Motorcycle", 30.5f, 60.5f, 2);
    const uint32_t buggy = rideTestCraft(*sim, "Vehicle_Buggy", 30.5f, 90.5f, 2);
    RIDE_REQUIRE(sim->riding().mountCraft(biker, bike, 0, false, why));
    RIDE_REQUIRE(sim->riding().mountCraft(driver, buggy, 0, false, why));
    RIDE_REQUIRE(sim->riding().mountCraft(gunner, buggy, 255, false, why));
    CHECK(sim->riding().of(gunner)->seat == 1);
    for (const Entity e : {biker, driver, gunner}) {
        sim->things().registry().get<Rider>(e).stay = true;
    }
    for (const Entity e : {biker, driver, gunner}) {
        sim->submit(SetFactionCommand{e, 2});
    }
    std::vector<Entity> foes;
    for (int i = 0; i < 4; ++i) {
        foes.push_back(rideTestPawn(*sim, 75, 66 + i * 5, "Gun_Autopistol"));
        sim->submit(SetFactionCommand{foes.back(), 3});
    }
    float far = 0.0f;
    float top = 0.0f;
    int shotBy[3] = {0, 0, 0};
    const Entity crew[3] = {biker, driver, gunner};
    for (int i = 0; i < 1800; ++i) {
        sim->step();
        for (const Entity e : crew) {
            rideTestHeal(*sim, e);
        }
        for (const Entity e : foes) {
            rideTestHeal(*sim, e);
        }
        for (int k = 0; k < 3; ++k) {
            const Shooter* s = sim->things().registry().try_get<Shooter>(crew[k]);
            shotBy[k] += s != nullptr && s->phase == ShotPhase::Aiming ? 1 : 0;
        }
        if (const Aircraft* a = sim->aircraft().find(buggy)) {
            top = std::max(top, std::sqrt(a->vx * a->vx + a->vy * a->vy));
            far = std::max(far, a->x);
        }
    }
    MESSAGE("buggy top " << top << " m/s, got to x " << far << "; steps aiming: biker " << shotBy[0] << " driver " << shotBy[1] << " gunner " << shotBy[2]);
    CHECK(far > 60.0f);
    CHECK(top > 6.0f);
    for (const int s : shotBy) {
        CHECK(s > 30);
    }
}

TEST_CASE("riding: shot out of the saddle, or the horse killed, the rider falls") {
    auto sim = rideTestSim(13, 64);
    std::string why;
    const Entity a = rideTestPawn(*sim, 20, 20);
    const Entity b = rideTestPawn(*sim, 30, 20);
    const Entity ha = rideTestAnimal(*sim, "Horse", 20, 20);
    const Entity hb = rideTestAnimal(*sim, "Horse", 30, 20);
    RIDE_REQUIRE(sim->riding().mount(a, ha, false, why));
    RIDE_REQUIRE(sim->riding().mount(b, hb, false, why));
    sim->step();
    Rng rng(3);
    const DefId bullet = sim->health().damageTypeId("Bullet");
    for (int i = 0; i < 80 && !sim->health().incapacitated(a); ++i) {
        sim->health().applyDamage(a, bullet, 20.0f, -1, rng);
    }
    for (int i = 0; i < 80 && !sim->health().incapacitated(hb); ++i) {
        sim->health().applyDamage(hb, bullet, 30.0f, -1, rng);
    }
    sim->step();
    sim->step();
    CHECK(sim->riding().of(a) == nullptr);
    CHECK(sim->riding().of(b) == nullptr);
    CHECK_FALSE(sim->things().registry().all_of<Mount>(ha));
    CHECK_FALSE(sim->health().incapacitated(ha));
    CHECK_FALSE(sim->health().incapacitated(b));
    CHECK(sim->riding().thrown() == 2);
}

TEST_CASE("riding: a rider that catches fire jumps off, and a horse that does throws its rider") {
    auto sim = rideTestSim(13, 64);
    std::string why;
    const Entity a = rideTestPawn(*sim, 20, 20);
    const Entity b = rideTestPawn(*sim, 30, 20);
    const Entity ha = rideTestAnimal(*sim, "Horse", 20, 20);
    const Entity hb = rideTestAnimal(*sim, "Horse", 30, 20);
    RIDE_REQUIRE(sim->riding().mount(a, ha, false, why));
    RIDE_REQUIRE(sim->riding().mount(b, hb, false, why));
    sim->step();
    sim->fire().setPawnAlight(a, sim->time().seconds, true);
    sim->fire().setPawnAlight(hb, sim->time().seconds, true);
    sim->step();
    sim->step();
    CHECK(sim->riding().of(a) == nullptr);
    CHECK(sim->riding().of(b) == nullptr);
    CHECK_FALSE(sim->things().registry().all_of<Mount>(ha));
    CHECK_FALSE(sim->things().registry().all_of<Mount>(hb));
    const CellPos from = cellOf(sim->things().registry().get<Position>(hb));
    bool ran = false;
    for (int i = 0; i < 40; ++i) {
        sim->step();
        ran = ran || !(cellOf(sim->things().registry().get<Position>(hb)) == from);
    }
    CHECK(ran);
}

TEST_CASE("riding: a rider destroyed on its horse leaves the horse free") {
    auto sim = rideTestSim(13, 64);
    std::string why;
    const Entity a = rideTestPawn(*sim, 20, 20);
    const Entity ha = rideTestAnimal(*sim, "Horse", 20, 20);
    RIDE_REQUIRE(sim->riding().mount(a, ha, false, why));
    sim->step();
    sim->submit(DestroyThingCommand{a});
    sim->step();
    sim->step();
    CHECK_FALSE(sim->things().registry().all_of<Mount>(ha));
}

TEST_CASE("riding: a colonist with a far job takes the horse beside its way, and gets off there") {
    auto sim = rideTestSim(14, 160);
    const Entity pawn = rideTestPawn(*sim, 20, 80);
    sim->things().registry().emplace<Colonist>(pawn);
    sim->jobs().addWorker(pawn);
    const Entity horse = rideTestAnimal(*sim, "Horse", 24, 83);
    sim->animals().hold(horse, sim->time().seconds + 100000);
    const Entity steel = sim->things().spawn("Steel", CellPos{140, 80, 0}, 20);
    sim->submit(CreateStockpileCommand{CellRect{144, 80, 2, 2, 0}});
    sim->submit(OrderHaulCommand{pawn, steel});
    bool rode = false;
    int steps = 0;
    for (; steps < 1800; ++steps) {
        sim->step();
        rode = rode || sim->riding().onAnimal(pawn);
        const Position& p = sim->things().registry().get<Position>(pawn);
        if (std::fabs(p.x - 140.5f) < 1.0f && std::fabs(p.y - 80.5f) < 1.0f) {
            break;
        }
    }
    MESSAGE("120 m in " << steps / 30.0 << " s, trips " << sim->riding().trips());
    CHECK(rode);
    CHECK_FALSE(sim->riding().onAnimal(pawn));
    CHECK(rideTestDist(*sim, pawn, steel) < 3.0f);
    CHECK(steps < 780);  // 26 s on foot; climbing on and off takes 4 of these
    CHECK(rideTestDist(*sim, pawn, horse) < 12.0f);
}

TEST_CASE("riding: some raids come on horses, big ones on wheels, and they fight") {
    int mounted = 0;
    int wheels = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        auto sim = rideTestSim(seed, 160);
        for (int i = 0; i < 6; ++i) {
            const Entity c = rideTestPawn(*sim, 78 + i, 80, "Gun_AssaultRifle");
            sim->things().registry().emplace<Colonist>(c);
            sim->jobs().addWorker(c);
        }
        sim->submit(StartStrategyRaidCommand{"Pirate", 1500.0f, 0, "Assault", -1.0f});
        sim->step();
        CHECK(rideTestFailed(*sim).empty());
        mounted += static_cast<int>(sim->things().registry().view<Mount>().size());
        wheels += static_cast<int>(sim->aircraft().all().size());
        for (int i = 0; i < 900; ++i) {
            sim->step();
        }
    }
    MESSAGE(mounted << " horses and " << wheels << " vehicles in 6 raids of 1500 points");
    CHECK(mounted > 3);
    CHECK(wheels > 0);
}

TEST_CASE("riding: a utahraptor and a T-rex are climbed and ridden, and their riders shoot") {
    for (const char* def : {"Utahraptor", "TRex"}) {
        CAPTURE(def);
        auto sim = rideTestSim(5, 128);
        const Entity pawn = rideTestPawn(*sim, 30, 41, "Gun_AssaultRifle");
        sim->things().registry().emplace<Colonist>(pawn);
        sim->jobs().addWorker(pawn);
        const Entity beast = rideTestAnimal(*sim, def, 30, 40);
        sim->submit(ControlPawnCommand{pawn});
        sim->step();
        std::string why;
        RIDE_REQUIRE(sim->riding().mount(pawn, beast, true, why));
        const RideSpec* spec = sim->riding().spec(sim->defs().idOf("Things", def));
        CHECK(spec->onSteps > 75);  // longer than a horse: it is climbed
        for (int i = 0; i < spec->onSteps + 2; ++i) {
            sim->step();
        }
        CHECK_FALSE(sim->riding().boarding(pawn));
        CHECK(rideLift(sim->things().registry(), pawn) > spec->seatHeight * 0.7f - 0.95f);
        const float from = sim->things().registry().get<Position>(pawn).x;
        int shots = 0;
        for (int i = 0; i < 240; ++i) {
            PilotCommand reins;
            reins.pawn = pawn;
            reins.fx = 1.0f;
            sim->submit(reins);
            if (i > 60 && i % 10 == 0) {
                ShootCommand shoot;
                shoot.pawn = pawn;
                shoot.x = sim->things().registry().get<Position>(pawn).x + 25.0f;
                shoot.y = 38.0f;
                shoot.player = true;
                sim->submit(shoot);
            }
            sim->step();
            for (const Event& e : sim->events()) {
                shots += e.type == EventType::ShotFired ? 1 : 0;
            }
        }
        CHECK(sim->things().registry().get<Position>(pawn).x - from > 15.0f);
        CHECK(rideTestDist(*sim, pawn, beast) < 0.01f);
        CHECK(shots > 0);
        // An enemy right beside it: with someone on its back it neither roars nor bites, not even when that one hurts it.
        const Position here = sim->things().registry().get<Position>(beast);
        const Entity foe = rideTestPawn(*sim, static_cast<int>(here.x) + 3, static_cast<int>(here.y));
        sim->submit(SetFactionCommand{foe, 5});
        for (int i = 0; i < 300; ++i) {
            if (i % 50 == 5) {
                sim->animals().hurt(beast, foe);
            }
            sim->step();
            const AnimalMode mode = sim->things().registry().get<Animal>(beast).mode;
            RIDE_REQUIRE((mode != AnimalMode::Roar && mode != AnimalMode::Chase && mode != AnimalMode::Fight));
            RIDE_REQUIRE(!sim->melee().winding(beast));
        }
        CHECK(sim->riding().dismount(pawn, why));
    }
}

TEST_CASE("riding: the savage clan sends some of its riders on utahraptors") {
    int raptors = 0;
    int horses = 0;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        auto sim = rideTestSim(seed, 128);
        rideTestPawn(*sim, 64, 64, "Gun_AssaultRifle");
        sim->submit(StartStrategyRaidCommand{"ClanSavage", 900.0f, 0, "Assault", -1.0f});
        sim->step();
        const entt::registry& reg = sim->things().registry();
        for (const Entity e : reg.view<Mount>()) {
            const std::string name = sim->defs().get(reg.get<Thing>(e).def).defName();
            raptors += name == "Utahraptor" ? 1 : 0;
            horses += name == "Horse" ? 1 : 0;
        }
    }
    MESSAGE(raptors << " utahraptors and " << horses << " horses in 12 raids of 900 points");
    CHECK(raptors > 0);
    CHECK(horses > raptors);
}

TEST_CASE("riding: a mounted fight survives a save and a replay") {
    auto sim = rideTestSim(21, 128);
    sim->submit(SpawnThingCommand{"Human", CellPos{64, 64, 0}});
    sim->submit(StartStrategyRaidCommand{"ClanSavage", 600.0f, 0, "Assault", -1.0f});
    sim->submit(StartStrategyRaidCommand{"ClanSavage", 600.0f, 1, "Assault", -1.0f});
    sim->submit(StartStrategyRaidCommand{"Pirate", 1500.0f, 2, "Assault", -1.0f});
    sim->submit(StartStrategyRaidCommand{"Pirate", 1500.0f, 3, "Assault", -1.0f});
    sim->stepMany(200);
    CHECK(sim->things().registry().view<Rider>().size() > 0);
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, rideTestDefs());
    RIDE_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    for (int i = 0; i < 300; ++i) {
        sim->step();
        loaded.sim->step();
        if (sim->stateHash() != loaded.sim->stateHash()) {
            MESSAGE("hashes differ " << i << " steps after loading");
            break;
        }
    }
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    RideCommand trips;
    trips.action = RideAction::AutoTrips;
    trips.on = false;
    sim->submit(trips);
    sim->step();
    const std::string text = writeReplay(recordReplay(*sim));
    CHECK(text.find("\"Ride\"") != std::string::npos);
    Replay back;
    std::string error;
    RIDE_REQUIRE(readReplay(text, back, error));
    Sim played(back.settings, rideTestDefs());
    playReplay(back, played, sim->time().seconds);
    CHECK(played.stateHash() == sim->stateHash());
}
