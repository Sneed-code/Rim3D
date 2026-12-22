// Hunting and butchering (task N2, docs/design/hunting.md).
#include "ColonySim/Animals.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "FuelTestHelper.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Crafting.h"
#include "ColonySim/Things.h"
#include "ColonySim/Zones.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Exceptions are off, so doctest's REQUIRE can't be used: check, and leave the test on failure.
#define HUNT_REQUIRE(...)                  \
    do {                                    \
        const bool huntOk = (__VA_ARGS__); \
        CHECK(huntOk);                      \
        if (!huntOk) {                      \
            return;                         \
        }                                   \
    } while (0)

namespace {

// The game's real data.
std::shared_ptr<const DefDatabase> huntDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

SimSettings huntSettings(uint64_t seed, int size = 64) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = size;
    s.wildAnimals = 0;
    s.flatMap = true;
    s.checkpointEvery = 0;
    return s;
}

struct HuntFixture {
    Sim sim;
    Entity colonist = kNoEntity;

    // `field`: butchering in the field (the game's default since 2026-12-10); the older tests carry corpses home instead.
    explicit HuntFixture(uint64_t seed = 5, bool field = false, int size = 64) : sim(huntSettings(seed, size), huntDefs()) {
        sim.husbandry().setFieldButcher(field);
        for (int y = 0; y < sim.map().height(); ++y) {
            for (int x = 0; x < sim.map().width(); ++x) {
                sim.plants().remove(CellPos{x, y, 0});
            }
        }
        sim.stepMany(9 * kSecondsPerHour);  // daytime: animals are awake
    }

    Husbandry& hu() { return sim.husbandry(); }
    entt::registry& reg() { return sim.things().registry(); }
    DefId def(const char* name) const { return sim.defs().idOf("Things", name); }

    // A colonist who works, with the given Cooking and Shooting levels and a rifle if `gun` is set.
    Entity addColonist(CellPos cell, int cooking, bool gun) {
        const Entity pawn = sim.things().spawn("Human", cell);
        Colonist c;
        c.skills.push_back(SkillRecord{"Cooking", cooking, Passion::None, 0.0f, false});
        c.skills.push_back(SkillRecord{"Shooting", 10, Passion::None, 0.0f, false});
        reg().emplace<Colonist>(pawn, c);
        sim.jobs().addWorker(pawn, {}, false);
        if (gun) {
            sim.combat().equip(pawn, sim.things().make(def("Gun_BoltActionRifle")));
        }
        colonist = pawn;
        return pawn;
    }
    // A finished building, through the command like the game does it.
    Entity building(const char* name, CellPos cell) {
        sim.submit(SpawnThingCommand{name, cell, 1});
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == EventType::ThingSpawned && e.cell == cell && sim.defs().get(e.def).defName() == name) {
                return e.thing;
            }
        }
        return kNoEntity;
    }
    Entity animal(const char* name, CellPos cell) {
        const Entity e = sim.things().spawn(name, cell);
        sim.stepMany(5);  // its first look sets it up
        return e;
    }
    bool dead(Entity e) { return reg().valid(e) && reg().get<Health>(e).dead; }
    void kill(Entity e) { sim.health().kill(e, DeathCause::BloodLoss); }
    int onMap(const char* name) { return sim.jobs().bills().stockOf(def(name)); }
    CellPos cellOfThing(Entity e) { return cellOf(reg().get<Position>(e)); }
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
    bool sawEvent(EventType type) const {
        return std::any_of(sim.events().begin(), sim.events().end(), [&](const Event& e) { return e.type == type; });
    }
};

// RimWorld's butchery efficiency for a colonist: (75% + 2.5% per Cooking level) x (1 + 0.9 x (Manipulation - 1)).
double huntEfficiency(int cooking, double manipulation) { return (0.75 + 0.025 * cooking) * (1.0 + 0.9 * (manipulation - 1.0)); }

// Cooks a deer's corpse at a table with a colonist of the given Cooking level; returns the meat left on the map, or -1.
int huntButcherDeer(int cooking, int* leather = nullptr) {
    HuntFixture f;
    const Entity pawn = f.addColonist(CellPos{10, 10, 0}, cooking, false);
    (void)pawn;
    const Entity table = f.building("ButcherTable", CellPos{12, 10, 0});
    const Entity deer = f.animal("Deer", CellPos{18, 12, 0});
    if (table == kNoEntity || deer == kNoEntity) {
        return -1;
    }
    f.kill(deer);
    f.sim.submit(AddBillCommand{table, "ButcherCorpse", BillMode::Count, 1});
    f.sim.step();
    const bool done = f.runUntil(5000, [&] { return !f.reg().valid(deer); });
    if (!done) {
        return -1;
    }
    f.sim.stepMany(5);
    if (leather != nullptr) {
        *leather = f.onMap("Leather_Plain");
    }
    return f.onMap("Meat_Deer");
}

}  // namespace

TEST_CASE("Hunting: a hunt mark is for living wild animals only, and replaces a tame mark") {
    HuntFixture f;
    const Entity pawn = f.addColonist(CellPos{10, 10, 0}, 8, true);
    const Entity deer = f.animal("Deer", CellPos{20, 20, 0});
    const Entity cow = f.animal("Cow", CellPos{25, 20, 0});
    HUNT_REQUIRE(deer != kNoEntity && cow != kNoEntity);
    std::string error;
    CHECK_FALSE(f.hu().markHunt(pawn, true, error));  // not an animal
    CHECK_FALSE(error.empty());
    for (int i = 0; i < 200 && !f.hu().isTame(cow); ++i) {
        f.hu().markTame(cow, true, error);
        f.hu().finishTame(pawn, cow, 20);
        f.sim.step();  // a new second: a new roll
    }
    HUNT_REQUIRE(f.hu().isTame(cow));
    CHECK_FALSE(f.hu().markHunt(cow, true, error));  // tame: slaughter it
    HUNT_REQUIRE(f.hu().markTame(deer, true, error));
    HUNT_REQUIRE(f.hu().markHunt(deer, true, error));
    CHECK(f.hu().care(deer)->markHunt);
    CHECK_FALSE(f.hu().care(deer)->markTame);  // one or the other
    HUNT_REQUIRE(f.hu().markTame(deer, true, error));
    CHECK_FALSE(f.hu().care(deer)->markHunt);
    HUNT_REQUIRE(f.hu().markHunt(deer, true, error));
    HUNT_REQUIRE(f.hu().markHunt(deer, false, error));
    CHECK_FALSE(f.hu().care(deer)->markHunt);
    f.kill(deer);
    CHECK_FALSE(f.hu().markHunt(deer, true, error));  // dead
    // The command goes through the sim and shows in the snapshot.
    const Entity hare = f.animal("Hare", CellPos{30, 20, 0});
    f.sim.submit(MarkAnimalCommand{hare, "Hunt", true});
    f.sim.step();
    CHECK_FALSE(f.sawEvent(EventType::CommandFailed));
    Snapshot snap;
    f.sim.writeSnapshot(snap);
    const ThingView* view = snap.find(hare);
    HUNT_REQUIRE(view != nullptr);
    CHECK(view->markHunt);
}

TEST_CASE("Hunting: a colonist with a gun shoots a marked animal and carries the corpse to a stockpile") {
    HuntFixture f;
    f.sim.submit(CreateStockpileCommand{CellRect{8, 14, 3, 3}});
    f.sim.step();
    const Entity hunter = f.addColonist(CellPos{10, 10, 0}, 8, true);
    const Entity deer = f.animal("Deer", CellPos{26, 12, 0});
    HUNT_REQUIRE(deer != kNoEntity);
    std::string error;

    // No mark, no hunt.
    f.sim.stepMany(300);
    CHECK_FALSE(f.dead(deer));
    CHECK(f.hu().stats().hunted == 0);

    HUNT_REQUIRE(f.hu().markHunt(deer, true, error));
    bool hunting = false;
    bool carried = false;
    const bool done = f.runUntil(20000, [&] {
        for (const Event& e : f.sim.events()) {
            hunting = hunting || (e.type == EventType::JobStarted && e.job == JobType::Hunt && e.thing == hunter);
            carried = carried || (e.type == EventType::JobStarted && e.job == JobType::HaulCorpse && e.thing == hunter);
        }
        return f.dead(deer) && f.sim.zones().stockpileAt(f.cellOfThing(deer)) != nullptr;
    });
    HUNT_REQUIRE(done);
    CHECK(hunting);
    CHECK(carried);
    CHECK(f.hu().stats().hunted == 1);
    CHECK_FALSE(f.hu().care(deer)->markHunt);
    CHECK(f.hu().care(deer)->collect);
    CHECK(f.hu().isCorpse(deer));
    // It stays in the stockpile and isn't carried again.
    const CellPos where = f.cellOfThing(deer);
    int haulJobs = 0;
    for (int i = 0; i < 600; ++i) {
        f.sim.step();
        for (const Event& e : f.sim.events()) {
            haulJobs += e.type == EventType::JobStarted && e.job == JobType::HaulCorpse ? 1 : 0;
        }
    }
    CHECK(haulJobs == 0);
    CHECK(f.cellOfThing(deer) == where);
}

TEST_CASE("Hunting: nobody hunts without a gun in their hands") {
    HuntFixture f;
    const Entity pawn = f.addColonist(CellPos{10, 10, 0}, 8, false);
    const Entity deer = f.animal("Deer", CellPos{16, 10, 0});
    HUNT_REQUIRE(deer != kNoEntity);
    std::string error;
    HUNT_REQUIRE(f.hu().markHunt(deer, true, error));
    bool hunting = false;
    for (int i = 0; i < 1500; ++i) {
        f.sim.step();
        for (const Event& e : f.sim.events()) {
            hunting = hunting || (e.type == EventType::JobStarted && e.job == JobType::Hunt);
        }
    }
    CHECK_FALSE(hunting);
    CHECK_FALSE(f.dead(deer));
    // Give it the rifle and the hunt starts.
    f.sim.combat().equip(pawn, f.sim.things().make(f.def("Gun_BoltActionRifle")));
    const bool started = f.runUntil(3000, [&] {
        for (const Event& e : f.sim.events()) {
            hunting = hunting || (e.type == EventType::JobStarted && e.job == JobType::Hunt);
        }
        return hunting;
    });
    CHECK(started);
}

TEST_CASE("Hunting: a hurt animal can turn on the hunter") {
    // Hunters leave boars alone since they fight back, but a hunter set on a hare that hurts a boar by chance gets what N5 gives:
    // across a few games at least one boar fights back.
    uint64_t turned = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        HuntFixture f(seed);
        const Entity hunter = f.addColonist(CellPos{10, 10, 0}, 8, true);
        const Entity boar = f.animal("WildBoar", CellPos{24, 10, 0});
        if (boar == kNoEntity) {
            continue;
        }
        f.sim.animals().hurt(boar, hunter);
        turned += f.sim.animals().stats().revenges + f.sim.animals().stats().manhunters;
    }
    CHECK(turned > 0);
}

TEST_CASE("Butchering: a bill carries a corpse to the table and cuts it up into meat and leather") {
    HuntFixture f;
    f.addColonist(CellPos{10, 10, 0}, 8, false);
    const Entity table = f.building("ButcherTable", CellPos{12, 10, 0});
    const Entity deer = f.animal("Deer", CellPos{18, 12, 0});
    HUNT_REQUIRE(table != kNoEntity && deer != kNoEntity);
    f.kill(deer);
    const float share = f.sim.animals().bodySize(deer) / 1.2f;  // the deer's body size against an adult's
    f.sim.submit(AddBillCommand{table, "ButcherCorpse", BillMode::Count, 1});
    f.sim.step();
    CHECK_FALSE(f.sawEvent(EventType::CommandFailed));
    CHECK(f.onMap("Meat_Deer") == 0);

    bool butchered = false;
    int meat = -1;
    int leather = -1;
    const bool done = f.runUntil(5000, [&] {
        for (const Event& e : f.sim.events()) {
            if (e.type == EventType::AnimalButchered) {
                butchered = true;
                meat = static_cast<int>(e.amount);
                leather = e.part;
            }
        }
        return butchered;
    });
    HUNT_REQUIRE(done);
    // Cooking 8: 75% + 2.5% x 8 = 95%, times the hands, of the animal's 90 meat and 50 leather.
    const double efficiency = huntEfficiency(8, f.sim.health().capacityValue(f.colonist, "Manipulation"));
    CHECK(meat == static_cast<int>(std::lround(90.0 * efficiency * share)));
    CHECK(leather == static_cast<int>(std::lround(50.0 * efficiency * share)));
    CHECK_FALSE(f.reg().valid(deer));  // the corpse is gone
    f.sim.stepMany(5);
    CHECK(f.onMap("Meat_Deer") == meat);
    CHECK(f.onMap("Leather_Plain") == leather);
    // The one-time bill is done: it stays at 0 (sneed 2026-12-15).
    const BillList* list = f.sim.jobs().bills().billsOf(table);
    CHECK((list == nullptr || list->bills.empty() || list->bills[0].count == 0));
}

TEST_CASE("Butchering: the yield follows the butcher's Cooking skill") {
    int lowLeather = 0;
    int highLeather = 0;
    const int low = huntButcherDeer(0, &lowLeather);
    const int mid = huntButcherDeer(8);
    const int high = huntButcherDeer(20, &highLeather);
    HUNT_REQUIRE(low > 0 && mid > 0 && high > 0);
    CHECK(low < mid);
    CHECK(mid < high);
    // 75% at skill 0, 95% at 8 and 125% at skill 20 (RimWorld's butchery efficiency), whatever the hands: the shares are 3 : 3.8 : 5.
    CHECK(std::abs(high * 3 - low * 5) <= 5);
    CHECK(std::abs(mid * 3 - low * 19 / 5) <= 5);
    CHECK(std::abs(highLeather * 3 - lowLeather * 5) <= 4);
}

TEST_CASE("Butchering: a bill's radius and an until-you-have count decide which corpses it takes") {
    HuntFixture f;
    f.addColonist(CellPos{10, 10, 0}, 8, false);
    const Entity table = f.building("ButcherTable", CellPos{12, 10, 0});
    const Entity near1 = f.animal("Deer", CellPos{16, 12, 0});
    const Entity near2 = f.animal("Deer", CellPos{16, 14, 0});
    const Entity near3 = f.animal("Deer", CellPos{16, 16, 0});
    const Entity far = f.animal("Deer", CellPos{50, 50, 0});
    HUNT_REQUIRE(table != kNoEntity && near3 != kNoEntity && far != kNoEntity);
    for (const Entity e : {near1, near2, near3, far}) {
        f.kill(e);
    }
    f.sim.submit(AddBillCommand{table, "ButcherCorpse", BillMode::UntilHave, 150});
    f.sim.step();
    const BillList* list = f.sim.jobs().bills().billsOf(table);
    HUNT_REQUIRE(list != nullptr && !list->bills.empty());
    BillSystem::Options options;
    options.radius = 12.0f;  // the far corpse is out of reach for the bill
    std::string error;
    HUNT_REQUIRE(f.sim.jobs().bills().setOptions(table, list->bills.back().id, options, error));

    // One deer gives about 86 meat, two about 172: the bill stops with the second, and the third and the far one stay.
    f.runUntil(20000, [&] { return f.onMap("Meat_Deer") >= 150; });
    f.sim.stepMany(3000);
    const int valid = static_cast<int>(f.reg().valid(near1)) + static_cast<int>(f.reg().valid(near2)) +
                      static_cast<int>(f.reg().valid(near3));
    CHECK(valid == 1);
    CHECK(f.reg().valid(far));
    CHECK(f.onMap("Meat_Deer") >= 150);
    CHECK(f.onMap("Meat_Deer") < 250);
}

TEST_CASE("Butchering: a slaughtered animal is carried to the stockpile and can be butchered from there") {
    HuntFixture f;
    f.sim.submit(CreateStockpileCommand{CellRect{8, 14, 3, 3}});
    f.sim.step();
    const Entity pawn = f.addColonist(CellPos{10, 10, 0}, 8, false);
    const Entity cow = f.animal("Cow", CellPos{14, 12, 0});
    HUNT_REQUIRE(cow != kNoEntity);
    for (int i = 0; i < 200 && !f.hu().isTame(cow); ++i) {
        std::string error;
        f.hu().markTame(cow, true, error);
        f.hu().finishTame(pawn, cow, 20);
    }
    HUNT_REQUIRE(f.hu().isTame(cow));
    f.sim.submit(MarkAnimalCommand{cow, "Slaughter", true});
    f.sim.step();
    const bool stored = f.runUntil(20000, [&] { return f.dead(cow) && f.sim.zones().stockpileAt(f.cellOfThing(cow)) != nullptr; });
    HUNT_REQUIRE(stored);
    CHECK(f.hu().care(cow)->collect);

    const Entity table = f.building("ButcherTable", CellPos{12, 10, 0});
    HUNT_REQUIRE(table != kNoEntity);
    f.sim.submit(AddBillCommand{table, "ButcherCorpse", BillMode::Count, 1});
    f.sim.step();
    int meat = 0;
    int leather = 0;
    const bool cut = f.runUntil(8000, [&] {
        for (const Event& e : f.sim.events()) {
            if (e.type == EventType::AnimalButchered) {
                meat = static_cast<int>(e.amount);
                leather = e.part;
            }
        }
        return !f.reg().valid(cow);
    });
    CHECK(cut);
    CHECK(meat > 0);  // a cow's 200 meat and 70 leather, about 90% of it
    CHECK(leather > 0);
}

TEST_CASE("Hunting: saving and loading in the middle of a hunt keeps the game going the same") {
    HuntFixture f(5, true);  // as the game runs: a loaded copy reads the rules from the data
    f.sim.submit(CreateStockpileCommand{CellRect{8, 14, 3, 3}});
    f.sim.step();
    f.addColonist(CellPos{10, 10, 0}, 8, true);
    const Entity table = f.building("ButcherTable", CellPos{12, 10, 0});
    const Entity deer = f.animal("Deer", CellPos{30, 12, 0});
    HUNT_REQUIRE(deer != kNoEntity && table != kNoEntity);
    std::string error;
    HUNT_REQUIRE(f.hu().markHunt(deer, true, error));
    f.sim.submit(AddBillCommand{table, "ButcherCorpse", BillMode::Forever, 0});
    // Stop while the hunter is out after the deer.
    bool hunting = false;
    f.runUntil(3000, [&] {
        for (const Event& e : f.sim.events()) {
            hunting = hunting || (e.type == EventType::JobStarted && e.job == JobType::Hunt);
        }
        return hunting;
    });
    HUNT_REQUIRE(hunting);
    f.sim.stepMany(20);

    const std::vector<uint8_t> bytes = saveSim(f.sim);
    SaveLoadResult loaded = loadSim(bytes, huntDefs());
    HUNT_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.error.empty());
    CHECK(loaded.warnings.empty());
    Sim& copy = *loaded.sim;
    CHECK(copy.stateHash() == f.sim.stateHash());
    CHECK(saveSim(copy) == bytes);
    CHECK(copy.husbandry().care(deer)->markHunt);

    // On from the save: the hunt, the haul and the butchering come out the same in both.
    f.sim.stepMany(12000);
    copy.stepMany(12000);
    CHECK(copy.stateHash() == f.sim.stateHash());
    CHECK(copy.husbandry().stats().hunted == f.hu().stats().hunted);
    CHECK(saveSim(copy) == saveSim(f.sim));
    CHECK(f.hu().stats().hunted == 1);
}

TEST_CASE("Hunting: the hunt mark is a command that goes into the replay file") {
    HuntFixture f;
    f.addColonist(CellPos{10, 10, 0}, 8, true);
    const Entity deer = f.animal("Deer", CellPos{30, 12, 0});
    HUNT_REQUIRE(deer != kNoEntity);
    f.sim.submit(MarkAnimalCommand{deer, "Hunt", true});
    f.sim.step();
    CHECK_FALSE(f.sawEvent(EventType::CommandFailed));
    f.sim.submit(MarkAnimalCommand{deer, "Dance", true});
    f.sim.step();
    CHECK(f.sawEvent(EventType::CommandFailed));
    const Replay recorded = recordReplay(f.sim);
    Replay loaded;
    std::string error;
    HUNT_REQUIRE(readReplay(writeReplay(recorded), loaded, error));
    CHECK(loaded.commands.size() == recorded.commands.size());
}

TEST_CASE("Butchering: a bill's store stockpile takes the meat and leather there") {
    HuntFixture f;
    f.addColonist(CellPos{10, 10, 0}, 8, false);
    const Entity table = f.building("ButcherTable", CellPos{12, 10, 0});
    const Entity deer = f.animal("Deer", CellPos{18, 12, 0});
    HUNT_REQUIRE(table != kNoEntity && deer != kNoEntity);
    f.sim.submit(CreateStockpileCommand{CellRect{30, 30, 3, 3, 0}, StoragePriority::Normal});
    f.sim.step();
    HUNT_REQUIRE(f.sim.zones().stockpiles().size() == 1);
    const uint32_t zone = f.sim.zones().stockpiles()[0].id;
    f.kill(deer);
    f.sim.submit(AddBillCommand{table, "ButcherCorpse", BillMode::Count, 1});
    f.sim.step();
    SetBillOptionsCommand options;
    options.building = table;
    options.bill = f.sim.jobs().bills().billsOf(table)->bills.back().id;
    options.storeZone = zone;
    f.sim.submit(options);
    f.sim.step();
    HUNT_REQUIRE(!f.sawEvent(EventType::CommandFailed));
    HUNT_REQUIRE(f.runUntil(5000, [&] { return !f.reg().valid(deer); }));
    f.sim.stepMany(5);
    int marked = 0;
    for (const auto [item, store] : f.reg().view<const StoreIn>().each()) {
        marked += store.zone == zone ? 1 : 0;
    }
    CHECK(marked >= 2);  // meat and leather
    const auto stored = [&] {
        int inside = 0;
        for (const char* name : {"Meat_Deer", "Leather_Plain"}) {
            f.reg().view<const Thing, const Position>().each([&](const Thing& thing, const Position& pos) {
                inside += thing.def == f.def(name) && f.sim.zones().zoneAt(cellOf(pos)) == zone ? 1 : 0;
            });
        }
        return inside >= 2;
    };
    CHECK(f.runUntil(8000, stored));
}

TEST_CASE("Hunting: hunters keep away from animals that turn on them, and take the safe mark instead") {
    HuntFixture f;
    f.addColonist(CellPos{10, 10, 0}, 8, true);
    const Entity bear = f.animal("GrizzlyBear", CellPos{16, 10, 0});
    const Entity boar = f.animal("WildBoar", CellPos{16, 14, 0});
    HUNT_REQUIRE(bear != kNoEntity && boar != kNoEntity);
    CHECK(f.sim.animals().manhunterChanceOf(bear) >= 0.1f);
    CHECK(f.sim.animals().manhunterChanceOf(boar) >= 0.1f);
    CHECK(f.sim.animals().manhunterChanceOf(f.colonist) == 0.0f);
    std::string error;
    HUNT_REQUIRE(f.hu().markHunt(bear, true, error));
    HUNT_REQUIRE(f.hu().markHunt(boar, true, error));
    bool hunting = false;
    for (int i = 0; i < 1500; ++i) {
        f.sim.step();
        for (const Event& e : f.sim.events()) {
            hunting = hunting || (e.type == EventType::JobStarted && e.job == JobType::Hunt);
        }
    }
    CHECK_FALSE(hunting);
    CHECK_FALSE(f.dead(bear));
    CHECK_FALSE(f.dead(boar));
    // A harmless hare marked too is hunted.
    const Entity hare = f.animal("Hare", CellPos{14, 12, 0});
    HUNT_REQUIRE(f.hu().markHunt(hare, true, error));
    CHECK(f.runUntil(3000, [&] {
        for (const Event& e : f.sim.events()) {
            hunting = hunting || (e.type == EventType::JobStarted && e.job == JobType::Hunt);
        }
        return hunting;
    }));
    CHECK_FALSE(f.dead(bear));
}

TEST_CASE("Butchering: a butcher bill leaves dead people alone unless its filter lets them in") {
    HuntFixture f;
    f.addColonist(CellPos{10, 10, 0}, 8, false);
    const Entity table = f.building("ButcherTable", CellPos{12, 10, 0});
    const Entity raider = f.sim.things().spawn("Human", CellPos{18, 12, 0});
    HUNT_REQUIRE(table != kNoEntity && raider != kNoEntity);
    f.kill(raider);
    CHECK(f.hu().isCorpse(raider));
    f.sim.submit(AddBillCommand{table, "ButcherCorpse", BillMode::Forever, 1});
    f.sim.step();
    // RimWorld's default: the bill's filter has humanlike corpses switched off, so the colonists don't cut up their dead.
    const Bill* bill = f.sim.jobs().bills().find(table, 1);
    HUNT_REQUIRE(bill != nullptr);
    CHECK_FALSE(BillSystem::allowsIngredient(*bill, f.def("Human")));
    CHECK(BillSystem::allowsIngredient(*bill, f.def("Deer")));
    f.sim.stepMany(3000);
    CHECK(f.reg().valid(raider));
    CHECK(f.onMap("Meat_Human") == 0);
    // A deer lying next to it is still taken.
    const Entity deer = f.animal("Deer", CellPos{18, 8, 0});
    f.kill(deer);
    HUNT_REQUIRE(f.runUntil(5000, [&] { return !f.reg().valid(deer); }));
    CHECK(f.reg().valid(raider));

    // The player lets people in (a filter naming nothing): the dead raider is cut up, a full body's yield.
    f.sim.submit(SetBillOptionsCommand{table, 1, 0, 20, 0.0f, 0, 0, 0, {}});
    f.sim.step();
    CHECK_FALSE(f.sawEvent(EventType::CommandFailed));
    const bool done = f.runUntil(5000, [&] { return !f.reg().valid(raider); });
    HUNT_REQUIRE(done);
    f.sim.stepMany(5);
    CHECK(f.onMap("Meat_Human") > 100);
    CHECK(f.onMap("Leather_Human") > 50);

    // A filter can name a race again, but only on a bill that takes corpses.
    f.sim.submit(SetBillOptionsCommand{table, 1, 0, 20, 0.0f, 0, 0, 0, {"Human"}});
    f.sim.step();
    CHECK_FALSE(f.sawEvent(EventType::CommandFailed));
    const Bill* again = f.sim.jobs().bills().find(table, 1);
    HUNT_REQUIRE(again != nullptr);
    CHECK_FALSE(BillSystem::allowsIngredient(*again, f.def("Human")));
}

TEST_CASE("Cremating: the crematorium burns a corpse to nothing, with no meat and no butcher's memory") {
    HuntFixture f;
    f.addColonist(CellPos{10, 14, 0}, 8, false);
    f.sim.submit(UnlockResearchCommand{"Electricity"});
    const Entity generator = f.building("WoodFiredGenerator", CellPos{10, 10, 0});
    HUNT_REQUIRE(generator != kNoEntity);
    testFueled(f.sim, generator);
    for (int x = 12; x <= 17; ++x) {
        f.sim.things().spawn("PowerConduit", CellPos{x, 10, 0});
    }
    const Entity oven = f.building("Crematorium", CellPos{19, 10, 0});
    const Entity deer = f.animal("Deer", CellPos{18, 14, 0});
    HUNT_REQUIRE(oven != kNoEntity && deer != kNoEntity);
    f.kill(deer);
    // Whatever the corpse still wears or carries is taken off it first and left on the floor.
    const Entity rifle = f.sim.things().make(f.def("Gun_BoltActionRifle"));
    f.reg().emplace_or_replace<Gear>(deer).inventory.push_back(rifle);
    f.reg().emplace<EquippedBy>(rifle, EquippedBy{deer});
    f.sim.submit(AddBillCommand{oven, "CremateCorpse", BillMode::Count, 1});
    f.sim.step();
    CHECK_FALSE(f.sawEvent(EventType::CommandFailed));
    bool butchered = false;
    const bool done = f.runUntil(6000, [&] {
        for (const Event& e : f.sim.events()) {
            butchered = butchered || e.type == EventType::AnimalButchered;
        }
        return !f.reg().valid(deer);
    });
    HUNT_REQUIRE(done);
    CHECK_FALSE(butchered);
    CHECK(f.onMap("Meat_Deer") == 0);
    CHECK(f.onMap("Leather_Plain") == 0);
    HUNT_REQUIRE(f.reg().valid(rifle));
    CHECK(f.sim.things().spawned(rifle));
    CHECK_FALSE(f.reg().all_of<EquippedBy>(rifle));
}

TEST_CASE("Hunting: a hunter with a revolver brings a hare down") {
    // Small game is a small target: a hunter closes in by the animal's size against a man's, so a revolver hunt of a hare
    // ends in a kill, not in hunt after hunt given up (found in the year run: 107 given up, 7 animals hunted).
    int killed = 0;
    int gaveUp = 0;
    int64_t slowest = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        HuntFixture f(seed);
        f.sim.submit(CreateStockpileCommand{CellRect{8, 14, 3, 3}});
        f.sim.step();
        const Entity hunter = f.addColonist(CellPos{10, 10, 0}, 8, false);
        f.sim.combat().equip(hunter, f.sim.things().make(f.def("Gun_Revolver")));
        const Entity hare = f.animal("Hare", CellPos{36, 30, 0});
        HUNT_REQUIRE(hare != kNoEntity);
        std::string error;
        HUNT_REQUIRE(f.hu().markHunt(hare, true, error));
        const int64_t start = f.sim.time().seconds;
        f.runUntil(3 * kSecondsPerHour, [&] {
            for (const Event& e : f.sim.events()) {
                gaveUp += e.type == EventType::JobEnded && e.job == JobType::Hunt && e.message.rfind("failed", 0) == 0 ? 1 : 0;
            }
            return f.dead(hare);
        });
        if (f.dead(hare)) {
            ++killed;
            slowest = std::max(slowest, f.sim.time().seconds - start);
        }
    }
    MESSAGE("hares killed " << killed << " of 8, hunts given up " << gaveUp << ", slowest kill " << slowest << " s");
    // Before: 2 of 8 in three hours, 52 hunts given up. Now one in eight runs off for good (a hare that keeps running is
    // hard to hit at any distance).
    CHECK(killed >= 7);
    CHECK(gaveUp <= 12);
}

TEST_CASE("Hunting: a hunt that keeps hitting a deer goes on past the time limit") {
    // The 15 minutes count from the last hit: a revolver brings a deer down in up to an hour, and giving up after 15 minutes
    // to start again was most of the hunts given up in the year run (before: 10 given up for 8 deer).
    int killed = 0;
    int gaveUp = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        HuntFixture f(seed);
        f.sim.submit(CreateStockpileCommand{CellRect{8, 14, 3, 3}});
        f.sim.step();
        const Entity hunter = f.addColonist(CellPos{10, 10, 0}, 8, false);
        f.sim.combat().equip(hunter, f.sim.things().make(f.def("Gun_Revolver")));
        const Entity deer = f.animal("Deer", CellPos{36, 30, 0});
        HUNT_REQUIRE(deer != kNoEntity);
        std::string error;
        HUNT_REQUIRE(f.hu().markHunt(deer, true, error));
        f.runUntil(3 * kSecondsPerHour, [&] {
            for (const Event& e : f.sim.events()) {
                gaveUp += e.type == EventType::JobEnded && e.job == JobType::Hunt && e.message.rfind("failed", 0) == 0 ? 1 : 0;
            }
            return f.dead(deer);
        });
        killed += f.dead(deer) ? 1 : 0;
    }
    MESSAGE("deer killed " << killed << " of 8, hunts given up " << gaveUp);
    // 8 of 8 with the old 6-damage revolver; at 7.5 (sneed 2026-11-23, +25%) seed 2's deer runs off after its one
    // given-up hunt, as the hare test allows for one in eight.
    CHECK(killed >= 7);
    CHECK(gaveUp <= 3);
}

TEST_CASE("Hunting: the walk to a far animal doesn't use up the hunter's 15 minutes") {
    // 140 m at a walk take longer than that: half the hunts of a year run ended before the first shot.
    int givenUpUnshot = 0;
    int shotAt = 0;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        HuntFixture f(seed, false, 112);
        const Entity hunter = f.addColonist(CellPos{3, 3, 0}, 8, false);
        f.sim.combat().equip(hunter, f.sim.things().make(f.def("Gun_Revolver")));
        const Entity deer = f.animal("Deer", CellPos{104, 104, 0});
        HUNT_REQUIRE(deer != kNoEntity);
        std::string error;
        HUNT_REQUIRE(f.hu().markHunt(deer, true, error));
        bool shot = false;
        f.runUntil(2 * kSecondsPerHour, [&] {
            const Shooter* gun = f.reg().try_get<Shooter>(hunter);
            shot = shot || (gun != nullptr && gun->phase != ShotPhase::Ready);
            for (const Event& e : f.sim.events()) {
                const bool failed = e.type == EventType::JobEnded && e.job == JobType::Hunt && e.message.rfind("failed", 0) == 0;
                givenUpUnshot += failed && !shot ? 1 : 0;
            }
            return shot;
        });
        shotAt += shot ? 1 : 0;
    }
    CHECK(givenUpUnshot == 0);
    CHECK(shotAt == 4);
}

// ---- Butchering in the field (sneed 2026-12-10, docs/design/hunting.md "Butchering in the field") -------------------

namespace {

int huntBagCount(HuntFixture& f, Entity pawn, const char* name) {
    const Gear* gear = f.reg().try_get<Gear>(pawn);
    int n = 0;
    if (gear == nullptr) {
        return 0;
    }
    for (const Entity item : gear->inventory) {
        if (f.reg().valid(item) && f.reg().get<Thing>(item).def == f.def(name)) {
            n += f.reg().all_of<StackCount>(item) ? f.reg().get<StackCount>(item).count : 1;
        }
    }
    return n;
}

}  // namespace

TEST_CASE("Field butchering: the game's rules have it on, with a 3 second cast") {
    HuntFixture f(5, true);
    CHECK(f.hu().rules().fieldButcher);
    CHECK(f.hu().rules().fieldButcherSeconds == doctest::Approx(3.0));
}

TEST_CASE("Field butchering: a hunter cuts its kill up where it lies and takes the meat and leather to a stockpile") {
    HuntFixture f(5, true);
    f.sim.submit(CreateStockpileCommand{CellRect{8, 14, 3, 3}});
    f.sim.step();
    const Entity hunter = f.addColonist(CellPos{10, 10, 0}, 8, true);
    const Entity deer = f.animal("Deer", CellPos{26, 12, 0});
    HUNT_REQUIRE(deer != kNoEntity);
    std::string error;
    HUNT_REQUIRE(f.hu().markHunt(deer, true, error));
    const double share = f.sim.animals().bodySize(deer) / 1.2;  // the deer's body size against an adult's
    double hands = 1.0;
    bool hauledCorpse = false;
    bool cutInField = false;
    bool unloaded = false;
    int meat = 0;
    int leather = 0;
    int bagMeat = 0;
    const bool done = f.runUntil(30000, [&] {
        for (const Event& e : f.sim.events()) {
            hauledCorpse = hauledCorpse || (e.type == EventType::JobStarted && e.job == JobType::HaulCorpse);
            if (e.type == EventType::JobStarted && e.job == JobType::ButcherField && e.thing == hunter) {
                cutInField = true;
                hands = f.sim.health().capacityValue(hunter, "Manipulation");  // the deer may have hurt it
            }
            unloaded = unloaded || (e.type == EventType::JobStarted && e.job == JobType::UnloadBag && e.thing == hunter);
            if (e.type == EventType::AnimalButchered) {
                meat = static_cast<int>(e.amount);
                leather = e.part;
                CHECK(e.target == kNoEntity);  // no table
            }
        }
        bagMeat = std::max(bagMeat, huntBagCount(f, hunter, "Meat_Deer"));
        return !f.reg().valid(deer) && f.onMap("Meat_Deer") > 0 && f.onMap("Leather_Plain") > 0 &&
               huntBagCount(f, hunter, "Meat_Deer") == 0 && huntBagCount(f, hunter, "Leather_Plain") == 0;
    });
    HUNT_REQUIRE(done);
    CHECK(cutInField);
    CHECK_FALSE(hauledCorpse);  // nobody carries the corpse
    CHECK(unloaded);
    CHECK(bagMeat == meat);     // it was all in the bag after the cut
    // A deer's 90 meat and 50 leather at Cooking 8 (95%, times the hands), for its size.
    const double efficiency = huntEfficiency(8, hands);
    CHECK(meat == static_cast<int>(std::lround(90.0 * efficiency * share)));
    CHECK(leather == static_cast<int>(std::lround(50.0 * efficiency * share)));
    CHECK(f.onMap("Meat_Deer") == meat);
    CHECK(f.onMap("Leather_Plain") == leather);
}

TEST_CASE("Field butchering: the cut takes 3 seconds beside the corpse") {
    HuntFixture f(5, true);
    const Entity cook = f.addColonist(CellPos{10, 10, 0}, 0, false);
    const Entity deer = f.animal("Deer", CellPos{11, 10, 0});
    HUNT_REQUIRE(deer != kNoEntity);
    const double share = f.sim.animals().bodySize(deer) / 1.2;
    const double efficiency = huntEfficiency(0, f.sim.health().capacityValue(cook, "Manipulation"));
    f.kill(deer);
    f.sim.stepMany(2);
    // Dead but not marked: left alone.
    f.sim.stepMany(200);
    CHECK(f.reg().valid(deer));
    f.sim.submit(MarkAnimalCommand{deer, "Butcher", true});
    f.sim.step();
    CHECK(f.hu().butcherMarked(deer));
    int64_t startedAt = -1;
    int64_t doneAt = -1;
    const bool done = f.runUntil(2000, [&] {
        for (const Event& e : f.sim.events()) {
            if (e.type == EventType::JobStarted && e.job == JobType::ButcherField && e.thing == cook && startedAt < 0) {
                startedAt = f.sim.time().seconds;
            }
            if (e.type == EventType::AnimalButchered) {
                doneAt = f.sim.time().seconds;
            }
        }
        return !f.reg().valid(deer);
    });
    HUNT_REQUIRE(done);
    HUNT_REQUIRE(startedAt >= 0);
    CHECK(doneAt - startedAt >= 2);  // three seconds with the one it starts in; one more if it has to step up to the corpse
    CHECK(doneAt - startedAt <= 5);  // it stood right beside it
    // A cook at Cooking 0: 75%; no stockpile, so it all stays in the bag.
    CHECK(huntBagCount(f, cook, "Meat_Deer") == static_cast<int>(std::lround(90.0 * efficiency * share)));
    CHECK(huntBagCount(f, cook, "Leather_Plain") == static_cast<int>(std::lround(50.0 * efficiency * share)));
}

TEST_CASE("Field butchering: the Butcher mark is for dead animals only, and can be taken off") {
    HuntFixture f(5, true);
    const Entity deer = f.animal("Deer", CellPos{20, 20, 0});
    HUNT_REQUIRE(deer != kNoEntity);
    std::string error;
    CHECK_FALSE(f.hu().markButcher(deer, true, error));  // alive
    f.kill(deer);
    f.sim.step();
    CHECK(f.hu().markButcher(deer, true, error));
    CHECK(f.hu().wantsFieldButcher(deer));
    CHECK(f.hu().markButcher(deer, false, error));
    CHECK_FALSE(f.hu().wantsFieldButcher(deer));
    // A dead person is no animal to butcher in the field.
    const Entity man = f.sim.things().spawn("Human", CellPos{30, 30, 0});
    f.kill(man);
    f.sim.step();
    CHECK_FALSE(f.hu().markButcher(man, true, error));
}

TEST_CASE("Field butchering: what doesn't fit in the bag drops beside the butcher") {
    HuntFixture f(5, true);
    const Entity cook = f.addColonist(CellPos{10, 10, 0}, 10, false);
    const Entity elephant = f.animal("Elephant", CellPos{12, 10, 0});
    HUNT_REQUIRE(elephant != kNoEntity);
    f.kill(elephant);
    f.sim.step();
    f.sim.submit(MarkAnimalCommand{elephant, "Butcher", true});
    f.sim.step();
    int meat = 0;
    const bool done = f.runUntil(3000, [&] {
        for (const Event& e : f.sim.events()) {
            meat = e.type == EventType::AnimalButchered ? static_cast<int>(e.amount) : meat;
        }
        return !f.reg().valid(elephant);
    });
    HUNT_REQUIRE(done);
    f.sim.stepMany(2);
    const int bagged = huntBagCount(f, cook, "Meat_Elephant");
    CHECK(meat > 0);
    CHECK(bagged > 0);
    CHECK(f.sim.jobs().loadMass(cook) <= f.sim.jobs().carryCapacity(cook) + 1e-6);
    CHECK(bagged + f.onMap("Meat_Elephant") == meat);  // nothing lost
}

TEST_CASE("Field butchering: the player's colonist butchers a dead animal by hand, into its bag") {
    HuntFixture f(5, true);
    const Entity me = f.addColonist(CellPos{10, 10, 0}, 5, false);
    f.reg().emplace_or_replace<PlayerControl>(me);
    const Entity deer = f.animal("Deer", CellPos{11, 10, 0});
    HUNT_REQUIRE(deer != kNoEntity);
    const double share = f.sim.animals().bodySize(deer) / 1.2;
    const double efficiency = huntEfficiency(5, f.sim.health().capacityValue(me, "Manipulation"));
    f.kill(deer);
    f.sim.step();
    const HandsOnPlan plan = f.sim.jobs().planHandsOn(me, deer, CellPos{});
    CHECK(plan.kind == HandsOnKind::Butcher);
    CHECK(plan.label == "butcher deer");
    CHECK(plan.ok());
    f.sim.submit(HandsOnCommand{me, HandsOnMode::Work, deer, CellPos{}});
    const bool done = f.runUntil(20, [&] { return !f.reg().valid(deer); });
    HUNT_REQUIRE(done);
    CHECK(huntBagCount(f, me, "Meat_Deer") == static_cast<int>(std::lround(90.0 * efficiency * share)));
    // The player's own bag is never emptied for it.
    f.sim.submit(CreateStockpileCommand{CellRect{14, 14, 3, 3}});
    f.sim.stepMany(600);
    CHECK(huntBagCount(f, me, "Meat_Deer") > 0);
}

TEST_CASE("Field butchering: animals can't be taken prisoner by a drafted colonist") {
    HuntFixture f(5, true);
    const Entity pawn = f.addColonist(CellPos{10, 10, 0}, 5, false);
    const Entity deer = f.animal("Deer", CellPos{12, 10, 0});
    HUNT_REQUIRE(deer != kNoEntity);
    f.sim.submit(DraftCommand{pawn, true});
    f.sim.step();
    f.sim.submit(DraftOrderCommand{pawn, deer, DraftOrder::Capture});
    f.sim.step();
    bool refused = false;
    for (const Event& e : f.sim.events()) {
        refused = refused || (e.type == EventType::CommandFailed && e.message.find("animals") != std::string::npos);
    }
    CHECK(refused);
}

TEST_CASE("Hunting: after a fight is over a hunter holds fire no differently from the same game loaded") {
    // Found by the soak runs: the fighters' list of who stands where was kept from the last fight, so a hunter held fire at
    // animals standing in the line, while the same game loaded from a save (with no list) shot.
    HuntFixture f;
    const Entity hunter = f.addColonist(CellPos{10, 30, 0}, 5, true);
    const Entity near = f.animal("Deer", CellPos{20, 30, 0});
    const Entity far = f.animal("Deer", CellPos{26, 30, 0});
    f.sim.submit(DraftCommand{hunter, true});
    f.sim.stepMany(3);
    f.sim.submit(DraftCommand{hunter, false});
    f.sim.stepMany(3);
    HUNT_REQUIRE(!f.reg().all_of<Fighter>(hunter));
    // In one row, the near one in the line to the far one (a question about where they stand: no step runs).
    const Position& h = f.reg().get<Position>(hunter);
    f.reg().get<Position>(near) = Position{h.x + 8.0f, h.y, 0};
    f.reg().get<Position>(far) = Position{h.x + 16.0f, h.y, 0};
    const SaveLoadResult loaded = loadSim(saveSim(f.sim), huntDefs());
    HUNT_REQUIRE(loaded.sim != nullptr);
    CHECK(f.sim.fighters().friendInLineNow(hunter, far) == loaded.sim->fighters().friendInLineNow(hunter, far));
}
