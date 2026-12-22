// Graves, funerals, mass graves and pyres (docs/design/burials.md).
#include "ColonySim/Bills.h"
#include "ColonySim/Burials.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Mood.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Exceptions are off, so doctest's REQUIRE can't be used: check, and leave the test on failure.
#define BUR_REQUIRE(...)                  \
    do {                                   \
        const bool burOk = (__VA_ARGS__); \
        CHECK(burOk);                      \
        if (!burOk) {                      \
            return;                        \
        }                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> burDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct BurFixture {
    Sim sim;

    BurFixture() : sim(settings(), burDefs()) {
        for (int y = 0; y < sim.map().height(); ++y) {
            for (int x = 0; x < sim.map().width(); ++x) {
                sim.plants().remove(CellPos{x, y, 0});
            }
        }
        sim.stepMany(9 * kSecondsPerHour);
    }
    static SimSettings settings() {
        SimSettings s;
        s.seed = 11;
        s.mapSize = 48;
        s.wildAnimals = 0;
        s.flatMap = true;
        s.checkpointEvery = 0;
        return s;
    }
    entt::registry& reg() { return sim.things().registry(); }
    Entity person(CellPos cell, const char* name, bool worker = true) {
        const Entity pawn = sim.things().spawn("Human", cell);
        if (worker) {
            sim.jobs().addWorker(pawn);
        }
        Colonist c;
        c.firstName = name;
        c.lastName = "Vale";
        c.age = 31;
        c.skills.push_back(SkillRecord{"Social", 10, Passion::None, 0.0f, false});
        reg().emplace<Colonist>(pawn, c);
        for (int h = 0; h < 24; ++h) {
            sim.submit(SetScheduleCommand{pawn, h, ScheduleKind::Work});
        }
        sim.step();
        {
            Social* social = &reg().get_or_emplace<Social>(pawn);
            social->nextTalk = sim.time().seconds + 100 * kSecondsPerDay;
        }
        return pawn;
    }
    Entity raider(CellPos cell) {
        const Entity pawn = sim.things().spawn("Human", cell);
        reg().emplace_or_replace<Faction>(pawn, Faction{2});
        sim.health().kill(pawn, DeathCause::BloodLoss);
        return pawn;
    }
    void likes(Entity a, Entity b) {
        reg().get_or_emplace<Social>(a).memories.push_back(OpinionMemory{b, "test", 70.0f, sim.time().seconds + 100 * kSecondsPerDay});
        reg().get_or_emplace<Social>(b).memories.push_back(OpinionMemory{a, "test", 70.0f, sim.time().seconds + 100 * kSecondsPerDay});
    }
    Entity building(const char* name, CellPos cell) {
        const Entity e = sim.things().spawn(name, cell);
        sim.step();
        return e;
    }
    void kill(Entity e) {
        sim.health().kill(e, DeathCause::BloodLoss);
        sim.stepMany(61);  // mourned, and seen lying there
    }
    bool order(Entity e, const char* action, Entity pawn = kNoEntity) {
        sim.submit(FacilityCommand{e, action, pawn});
        sim.step();
        return std::none_of(sim.events().begin(), sim.events().end(), [](const Event& ev) { return ev.type == EventType::CommandFailed; });
    }
    template <typename F>
    bool runUntil(int limit, F done) {
        for (int i = 0; i < limit; ++i) {
            if (done()) {
                return true;
            }
            sim.step();
        }
        return done();
    }
    const Grave* grave(Entity b) { return sim.burials().grave(b); }
    bool thought(Entity pawn, const std::string& def) {
        for (const ThoughtView& t : sim.mood().thoughts(pawn, sim.time().seconds)) {
            if (t.def == def) {
                return true;
            }
        }
        return false;
    }
    bool funeralThought(Entity pawn) {
        return thought(pawn, "FuneralDisgraceful") || thought(pawn, "FuneralLackluster") || thought(pawn, "FuneralGood") || thought(pawn, "FuneralHeartwarming");
    }
    bool says(Entity e, const std::string& part) {
        const std::vector<std::string> lines = sim.facilities().lines(e);
        return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(part) != std::string::npos; });
    }
};

}  // namespace

TEST_CASE("Burials: a colonist is carried to a grave, it is filled in, named, and only friends hold a funeral") {
    BurFixture f;
    const Entity dead = f.person(CellPos{20, 20, 0}, "Mara", false);
    const Entity buddy = f.person(CellPos{23, 20, 0}, "Tomas");
    const Entity other = f.person(CellPos{23, 23, 0}, "Ilse");
    f.likes(dead, buddy);
    const Entity grave = f.building("Grave", CellPos{26, 26, 0});
    f.kill(dead);
    CHECK(f.sim.burials().misses(buddy, dead));
    CHECK_FALSE(f.sim.burials().misses(other, dead));
    BUR_REQUIRE(f.runUntil(1500, [&] { return f.grave(grave) != nullptr && !f.grave(grave)->dead.empty(); }));
    CHECK_FALSE(f.sim.things().spawned(dead));
    CHECK(f.grave(grave)->funeral == FuneralState::Owed);
    BUR_REQUIRE(f.runUntil(1500, [&] { return f.grave(grave)->closed; }));
    CHECK(f.says(grave, "Mara Vale, 31 years old"));
    CHECK(f.says(grave, "blood loss"));
    CHECK(f.says(grave, "Missed by Tomas"));
    // It is morning: the funeral starts by itself.
    BUR_REQUIRE(f.runUntil(300, [&] { return f.grave(grave)->funeral == FuneralState::Underway; }));
    CHECK(f.reg().get<Worker>(buddy).job.type == JobType::Funeral);
    CHECK(f.reg().get<Worker>(other).job.type != JobType::Funeral);
    BUR_REQUIRE(f.runUntil(3700, [&] { return f.grave(grave)->funeral == FuneralState::Held; }));
    CHECK(f.funeralThought(buddy));
    CHECK_FALSE(f.funeralThought(other));
    CHECK(f.runUntil(5, [&] { return f.reg().get<Worker>(buddy).job.type != JobType::Funeral; }));
    CHECK(f.says(grave, "funeral was held on"));
    // One funeral each.
    CHECK_FALSE(f.order(grave, "funeral"));
    // Visiting: the friend feels better for it, the other just sits there.
    CHECK(f.sim.facilities().recreationAllowed(grave, buddy));
    f.sim.facilities().recreated(grave, buddy, true);
    f.sim.facilities().recreated(grave, other, true);
    CHECK(f.thought(buddy, "VisitedGrave"));
    CHECK_FALSE(f.thought(other, "VisitedGrave"));
}

TEST_CASE("Burials: a widow is remembered as one who cares, though the marriage ended with the death") {
    BurFixture f;
    const Entity dead = f.person(CellPos{20, 20, 0}, "Mara", false);
    const Entity mate = f.person(CellPos{22, 20, 0}, "Tomas", false);
    f.reg().get_or_emplace<Social>(dead).bonds.push_back(Bond{BondKind::Spouse, mate, 0});
    f.reg().get_or_emplace<Social>(mate).bonds.push_back(Bond{BondKind::Spouse, dead, 0});
    f.kill(dead);
    BUR_REQUIRE(f.reg().all_of<DeathRecord>(dead));
    const DeathRecord& record = f.reg().get<DeathRecord>(dead);
    BUR_REQUIRE(record.mourners.size() == 1);
    CHECK(record.mourners[0].who == mate);
    CHECK(record.mourners[0].tie == MournTie::Spouse);
    // Left lying for more than a day, it weighs on the widower.
    CHECK_FALSE(f.sim.burials().friendUnburied(mate));
    f.reg().get<LyingDead>(dead).since -= kSecondsPerDay;
    CHECK(f.sim.burials().friendUnburied(mate));
}

TEST_CASE("Burials: an enemy's body is nobody's business until the player gives an order for it") {
    BurFixture f;
    const Entity hauler = f.person(CellPos{20, 20, 0}, "Tomas");
    const Entity grave = f.building("Grave", CellPos{26, 26, 0});
    const Entity body = f.raider(CellPos{22, 22, 0});
    f.sim.stepMany(61);
    CHECK_FALSE(f.reg().all_of<DeathRecord>(body));
    f.reg().get<LyingDead>(body).since -= kSecondsPerDay;
    CHECK_FALSE(f.sim.burials().readyToBury(body));
    CHECK_FALSE(f.sim.facilities().takes(grave, body));
    f.sim.stepMany(600);
    CHECK(f.sim.things().spawned(body));
    CHECK(f.order(body, "body:burn"));
    CHECK_FALSE(f.sim.facilities().takes(grave, body));
    CHECK(f.order(body, "body:bury"));
    BUR_REQUIRE(f.runUntil(1500, [&] { return f.grave(grave) != nullptr && f.grave(grave)->closed; }));
    CHECK(f.grave(grave)->funeral == FuneralState::None);
    CHECK_FALSE(f.sim.burials().friendUnburied(hauler));
    CHECK_FALSE(f.sim.facilities().recreationAllowed(grave, hauler));  // nobody visits a raider
}

TEST_CASE("Burials: hundreds of dead enemies make no work, no words and no moods, and are gone after two days") {
    BurFixture f;
    const Entity hauler = f.person(CellPos{20, 20, 0}, "Tomas");
    const Entity ours = f.person(CellPos{23, 20, 0}, "Mara", false);
    f.building("Grave", CellPos{26, 26, 0});
    f.building("MassGrave", CellPos{34, 26, 0});
    f.building("Pyre", CellPos{30, 32, 0});
    f.sim.health().kill(ours, DeathCause::BloodLoss);
    std::vector<Entity> bodies;
    for (int i = 0; i < 400; ++i) {
        const Entity b = f.raider(CellPos{2 + i % 40, 2 + i / 40, 0});
        f.sim.combat().equip(b, f.sim.things().make(f.sim.defs().idOf("Things", "Gun_BoltActionRifle")));
        bodies.push_back(b);
    }
    const Entity kept = bodies[7];
    f.sim.stepMany(61);
    CHECK(f.order(kept, "body:leave"));
    int notes = 0;
    int carried = 0;
    const auto run = [&](int steps) {
        for (int i = 0; i < steps; ++i) {
            f.sim.step();
            for (const Event& ev : f.sim.events()) {
                notes += ev.type == EventType::FacilityNote && ev.target != ours ? 1 : 0;
            }
            const Job& job = f.reg().get<Worker>(hauler).job;
            carried += job.type == JobType::CarryToFacility && job.thing != ours ? 1 : 0;
        }
    };
    run(3000);  // our own is buried among them
    CHECK_FALSE(f.sim.things().spawned(ours));
    const auto lying = [&] { return std::count_if(bodies.begin(), bodies.end(), [&](Entity b) { return f.sim.things().spawned(b); }); };
    CHECK(lying() == 400);
    for (const Entity b : bodies) {
        f.reg().get<LyingDead>(b).since -= 2 * kSecondsPerDay;
    }
    run(120);
    CHECK(lying() < 400);
    CHECK(lying() >= 340);  // a few at a time
    run(25 * kSecondsPerMinute);
    CHECK(lying() == 1);  // the one the player wanted left there
    CHECK(f.sim.things().spawned(kept));
    CHECK(notes == 0);
    CHECK(carried == 0);
    CHECK_FALSE(f.sim.burials().friendUnburied(hauler));
}

TEST_CASE("Burials: a body near the player's own pawn waits until it is out of sight, or much longer") {
    BurFixture f;
    const Entity me = f.person(CellPos{20, 20, 0}, "Ash");
    f.sim.submit(ControlPawnCommand{me});
    f.sim.step();
    const Entity near = f.raider(CellPos{22, 20, 0});
    const Entity far = f.raider(CellPos{46, 46, 0});
    f.sim.stepMany(61);
    f.reg().get<LyingDead>(near).since -= 2 * kSecondsPerDay;
    f.reg().get<LyingDead>(far).since -= 2 * kSecondsPerDay;
    f.sim.stepMany(61);
    CHECK(f.sim.things().spawned(near));
    CHECK_FALSE(f.sim.things().exists(far));
    f.reg().get<LyingDead>(near).since -= 2 * kSecondsPerDay;
    f.sim.stepMany(61);
    CHECK_FALSE(f.sim.things().exists(near));
}

TEST_CASE("Burials: an empty gibbet cage gets one enemy, whatever the number lying about") {
    BurFixture f;
    f.person(CellPos{20, 20, 0}, "Tomas");
    const Entity cage = f.building("GibbetCage", CellPos{26, 26, 0});
    std::vector<Entity> bodies;
    for (int i = 0; i < 30; ++i) {
        bodies.push_back(f.raider(CellPos{10 + i, 12, 0}));
    }
    f.sim.stepMany(61);
    for (const Entity b : bodies) {
        f.reg().get<LyingDead>(b).since -= kSecondsPerDay;
    }
    BUR_REQUIRE(f.runUntil(2000, [&] { return f.reg().get<Facility>(cage).held != kNoEntity; }));
    f.sim.stepMany(600);
    CHECK(std::count_if(bodies.begin(), bodies.end(), [&](Entity b) { return f.sim.things().spawned(b); }) == 29);
}

TEST_CASE("Burials: a grave can be kept for one person") {
    BurFixture f;
    const Entity mine = f.person(CellPos{20, 20, 0}, "Mara", false);
    const Entity enemy = f.raider(CellPos{22, 22, 0});
    const Entity a = f.building("Grave", CellPos{26, 26, 0});
    const Entity b = f.building("Grave", CellPos{30, 26, 0});
    f.kill(mine);
    CHECK(f.sim.facilities().takes(a, mine));
    CHECK_FALSE(f.sim.facilities().takes(a, enemy));
    CHECK(f.sim.facilities().candidates(b) == std::vector<Entity>{mine, enemy});
    CHECK(f.order(b, "reserve", enemy));
    CHECK(f.sim.facilities().takes(b, enemy));
    CHECK_FALSE(f.sim.facilities().takes(b, mine));
    CHECK(f.order(a, "reserve", enemy));  // one grave each: the other is free again
    CHECK(f.grave(b)->reservedFor == kNoEntity);
    CHECK(f.sim.facilities().takes(b, mine));
    CHECK_FALSE(f.order(b, "reserve", b));
}

TEST_CASE("Burials: a mass grave takes our dead when no grave is free, keeps the names, and leaves what they wore beside it") {
    BurFixture f;
    f.person(CellPos{20, 20, 0}, "Tomas");
    const Entity pit = f.building("MassGrave", CellPos{26, 26, 0});
    const Entity single = f.building("Grave", CellPos{22, 26, 0});
    std::vector<Entity> bodies;
    for (const char* name : {"Mara", "Ilse", "Joren"}) {
        bodies.push_back(f.person(CellPos{18 + 2 * static_cast<int>(bodies.size()), 22, 0}, name, false));
    }
    for (const Entity b : bodies) {
        f.sim.combat().equip(b, f.sim.things().make(f.sim.defs().idOf("Things", "Gun_BoltActionRifle")));
        f.sim.health().kill(b, DeathCause::BloodLoss);
    }
    BUR_REQUIRE(f.runUntil(6000, [&] { return f.grave(pit) != nullptr && f.grave(pit)->dead.size() == 2; }));
    CHECK((f.grave(single) != nullptr && f.grave(single)->dead.size() == 1));  // a grave of one's own first
    CHECK(std::count_if(bodies.begin(), bodies.end(), [&](Entity b) { return f.sim.things().exists(b); }) == 1);
    CHECK(f.sim.jobs().bills().stockOf(f.sim.defs().idOf("Things", "Gun_BoltActionRifle")) >= 2);
    CHECK(f.sim.burials().task(pit) == GraveTask::None);  // open until it is full or the player says so
    CHECK(f.order(pit, "close"));
    BUR_REQUIRE(f.runUntil(3000, [&] { return f.grave(pit)->closed; }));
    const Entity late = f.person(CellPos{20, 24, 0}, "Late", false);
    f.kill(late);
    CHECK_FALSE(f.sim.facilities().takes(pit, late));
}

TEST_CASE("Burials: a pyre burns to ash whoever the player says, and nobody else") {
    BurFixture f;
    f.person(CellPos{20, 20, 0}, "Tomas");
    const Entity mine = f.person(CellPos{30, 20, 0}, "Mara", false);
    const Entity pyre = f.building("Pyre", CellPos{26, 26, 0});
    const Entity enemy = f.raider(CellPos{22, 22, 0});
    f.kill(mine);
    CHECK_FALSE(f.sim.facilities().takes(pyre, mine));
    CHECK_FALSE(f.sim.facilities().takes(pyre, enemy));
    CHECK(f.sim.burials().keptFromFire(mine));
    CHECK(f.sim.burials().keptFromFire(enemy));  // no cremation bill eats a battlefield
    CHECK_FALSE(f.sim.jobs().fuel().wantsFuel(pyre));  // nobody tops it up with wood
    CHECK(f.order(mine, "body:burn"));
    CHECK(f.sim.facilities().takes(pyre, mine));
    CHECK_FALSE(f.sim.burials().keptFromFire(mine));
    CHECK(f.order(enemy, "body:burn"));
    BUR_REQUIRE(f.runUntil(3000, [&] { return f.grave(pyre) != nullptr && f.grave(pyre)->dead.size() == 2; }));
    CHECK(f.order(pyre, "close"));  // light it now
    BUR_REQUIRE(f.runUntil(1000, [&] { return f.grave(pyre)->burning; }));
    CHECK(f.sim.jobs().fuel().lit(pyre));
    CHECK_FALSE(f.sim.facilities().takes(pyre, f.raider(CellPos{21, 21, 0})));
    f.sim.stepMany(2 * kSecondsPerHour);
    CHECK(f.sim.things().exists(pyre));
    f.sim.stepMany(kSecondsPerHour + 60);
    CHECK_FALSE(f.sim.things().exists(pyre));
}

TEST_CASE("Burials: a filled grave is dug up by a hauler and the body then stays out") {
    BurFixture f;
    f.person(CellPos{20, 20, 0}, "Tomas");
    const Entity dead = f.person(CellPos{24, 20, 0}, "Mara", false);
    const Entity grave = f.building("Grave", CellPos{26, 26, 0});
    f.kill(dead);
    BUR_REQUIRE(f.runUntil(3000, [&] { return f.grave(grave) != nullptr && f.grave(grave)->closed; }));
    CHECK_FALSE(f.order(grave, "open"));  // not without a spade
    CHECK(f.order(grave, "dig"));
    BUR_REQUIRE(f.runUntil(3000, [&] { return f.sim.things().spawned(dead); }));
    f.sim.stepMany(1200);
    CHECK(f.sim.things().spawned(dead));
    CHECK(f.grave(grave)->dead.empty());
    // Taking a used grave down gives the body back too.
    CHECK(f.order(dead, "body:bury"));
    BUR_REQUIRE(f.runUntil(3000, [&] { return f.grave(grave)->closed; }));
    f.sim.things().destroy(grave);
    f.sim.stepMany(5);
    CHECK(f.sim.things().spawned(dead));
}

TEST_CASE("Burials: the player lays a body in a grave by hand and fills it in with the interact key") {
    BurFixture f;
    const Entity me = f.person(CellPos{20, 20, 0}, "Ash");
    const Entity dead = f.person(CellPos{21, 20, 0}, "Mara", false);
    f.sim.submit(ControlPawnCommand{me});
    f.sim.step();
    f.sim.health().kill(dead, DeathCause::BloodLoss);
    f.sim.stepMany(61);
    std::string error;
    BUR_REQUIRE(f.sim.pawnCarrier().pickUp(me, dead, error));
    BUR_REQUIRE(f.runUntil(200, [&] { return !f.sim.pawnCarrier().busy(me); }));
    const Entity grave = f.building("Grave", CellPos{22, 20, 0});
    BUR_REQUIRE(f.sim.pawnCarrier().putDown(me, error));
    BUR_REQUIRE(f.runUntil(200, [&] { return f.grave(grave) != nullptr && !f.grave(grave)->dead.empty(); }));
    CHECK(f.sim.pawnCarrier().carrying(me) == kNoEntity);
    const HandsOnPlan plan = f.sim.jobs().planHandsOn(me, grave, CellPos{22, 20, 0});
    CHECK(plan.ok());
    CHECK(plan.label == "fill in the grave");
    BUR_REQUIRE(f.sim.jobs().handsOn(me, grave, CellPos{22, 20, 0}, error));
    CHECK(f.runUntil(1500, [&] { return f.grave(grave)->closed; }));
}

TEST_CASE("Burials: no funeral while enemies are about, and nobody is called by one that can't be held") {
    BurFixture f;
    const Entity dead = f.person(CellPos{20, 20, 0}, "Mara", false);
    const Entity buddy = f.person(CellPos{23, 20, 0}, "Tomas");
    f.likes(dead, buddy);
    const Entity grave = f.building("Grave", CellPos{26, 26, 0});
    f.kill(dead);
    bool danger = true;
    BurialLinks links;
    links.social = &f.sim.social();
    links.mood = &f.sim.mood();
    links.fuel = &f.sim.jobs().fuel();
    links.danger = [&danger] { return danger; };
    f.sim.burials().setLinks(links);
    BUR_REQUIRE(f.runUntil(3000, [&] { return f.grave(grave) != nullptr && f.grave(grave)->closed; }));
    f.sim.stepMany(600);
    CHECK(f.grave(grave)->funeral == FuneralState::Owed);
    danger = false;
    BUR_REQUIRE(f.runUntil(130, [&] { return f.grave(grave)->funeral == FuneralState::Underway; }));
    danger = true;  // a raid in the middle of it
    f.sim.stepMany(62);
    CHECK(f.grave(grave)->funeral == FuneralState::Owed);
    CHECK(f.reg().get<Worker>(buddy).job.type != JobType::Funeral);
    CHECK_FALSE(f.funeralThought(buddy));
}

TEST_CASE("Burials: somebody in a mental break isn't called to a funeral until it is over") {
    // They were given the job and never went, for as long as the break lasted (soak, tropical swamp 256 seed 6 day 3).
    BurFixture f;
    const Entity dead = f.person(CellPos{20, 20, 0}, "Mara", false);
    const Entity buddy = f.person(CellPos{23, 20, 0}, "Tomas");
    f.likes(dead, buddy);
    const Entity grave = f.building("Grave", CellPos{26, 26, 0});
    f.kill(dead);
    BUR_REQUIRE(f.runUntil(3000, [&] { return f.grave(grave) != nullptr && f.grave(grave)->closed; }));
    f.reg().get<Worker>(buddy).job = Job{};
    f.sim.submit(StartMentalBreakCommand{buddy, "WanderSad"});
    f.sim.step();
    BUR_REQUIRE(f.sim.mentalBreaks().active(buddy));
    CHECK_FALSE(f.sim.jobs().startFuneral(buddy, grave, CellPos{25, 25, 0}));
    CHECK(f.reg().get<Worker>(buddy).job.type == JobType::None);
    f.sim.submit(EndMentalBreakCommand{buddy});
    f.sim.step();
    CHECK(f.sim.jobs().startFuneral(buddy, grave, CellPos{25, 25, 0}));
}

TEST_CASE("Burials: a save in the middle of it all runs on the same, and so does a replay's order") {
    BurFixture f;
    const Entity dead = f.person(CellPos{20, 20, 0}, "Mara", false);
    const Entity buddy = f.person(CellPos{23, 20, 0}, "Tomas");
    f.likes(dead, buddy);
    const Entity grave = f.building("Grave", CellPos{26, 26, 0});
    const Entity pit = f.building("MassGrave", CellPos{34, 26, 0});
    const Entity pyre = f.building("Pyre", CellPos{30, 32, 0});
    const Entity enemy = f.raider(CellPos{22, 24, 0});
    const Entity left = f.raider(CellPos{24, 24, 0});
    f.kill(dead);
    CHECK(f.order(enemy, "body:burn"));
    CHECK(f.order(left, "body:leave"));
    CHECK(f.order(pit, "reserve") == false);
    const auto same = [&](int steps) {
        const std::vector<uint8_t> bytes = saveSim(f.sim);
        SaveLoadResult loaded = loadSim(bytes, burDefs());
        CHECK(loaded.error.empty());
        if (loaded.sim == nullptr) {
            return false;
        }
        CHECK(loaded.sim->stateHash() == f.sim.stateHash());
        f.sim.stepMany(steps);
        loaded.sim->stepMany(steps);
        CHECK(loaded.sim->stateHash() == f.sim.stateHash());
        const Grave* a = f.grave(grave);
        const Grave* b = loaded.sim->burials().grave(grave);
        CHECK((a == nullptr) == (b == nullptr));
        CHECK((a == nullptr || (a->dead.size() == b->dead.size() && a->funeral == b->funeral)));
        CHECK(loaded.sim->facilities().lines(grave) == f.sim.facilities().lines(grave));
        CHECK(loaded.sim->facilities().lines(pyre) == f.sim.facilities().lines(pyre));
        CHECK(loaded.sim->burials().misses(buddy, dead) == f.sim.burials().misses(buddy, dead));
        return true;
    };
    BUR_REQUIRE(same(300));   // on the way to the grave
    BUR_REQUIRE(f.runUntil(5000, [&] { return f.grave(grave) != nullptr && f.grave(grave)->funeral == FuneralState::Underway; }));
    BUR_REQUIRE(same(1500));  // at the graveside
    BUR_REQUIRE(same(4000));  // after it, with the pyre in use
    CHECK(f.grave(grave)->funeral == FuneralState::Held);
}
