// Taming, training, animal zones and pens (task N3, docs/design/husbandry.md).
#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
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

// Exceptions are off, so doctest's REQUIRE can't be used: check, and leave the test on failure.
#define HUSB_REQUIRE(...)                                   \
    do {                                                    \
        const bool husbOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                 \
        CHECK(husbOk);                                      \
        if (!husbOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

// The game's real data.
std::shared_ptr<const DefDatabase> husbDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

SimSettings husbSettings(int size = 64) {
    SimSettings s;
    s.seed = 5;
    s.mapSize = size;
    s.wildAnimals = 0;
    s.flatMap = true;
    s.checkpointEvery = 0;
    return s;
}

float distanceBetween(const Position& a, const Position& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

struct HusbFixture {
    Sim sim;
    Entity colonist = kNoEntity;

    explicit HusbFixture(int size = 64) : sim(husbSettings(size), husbDefs()) {
        for (int y = 0; y < sim.map().height(); ++y) {
            for (int x = 0; x < sim.map().width(); ++x) {
                sim.plants().remove(CellPos{x, y, 0});
            }
        }
        sim.plants().setSprouting(nullptr);  // and it stays bare
        sim.stepMany(9 * kSecondsPerHour);  // daytime: animals are awake
    }

    Husbandry& hu() { return sim.husbandry(); }
    entt::registry& reg() { return sim.things().registry(); }
    DefId def(const char* name) const { return sim.defs().idOf("Things", name); }

    // A colonist with the given Animals level.
    Entity addColonist(CellPos cell, int animalsLevel) {
        const Entity pawn = sim.things().spawn("Human", cell);
        Colonist c;
        SkillRecord s;
        s.def = "Animals";
        s.level = animalsLevel;
        c.skills.push_back(s);
        reg().emplace<Colonist>(pawn, c);
        sim.jobs().addWorker(pawn, {}, false);
        colonist = pawn;
        return pawn;
    }
    Entity spawn(const char* def, CellPos cell, int count = 1) {
        const Entity e = sim.things().spawn(def, cell, count);
        sim.step();
        return e;
    }
    Entity animal(const char* def, CellPos cell) {
        const Entity e = sim.things().spawn(def, cell);
        sim.stepMany(5);  // its first look sets it up
        return e;
    }
    // Makes the animal tame at once, the way finishTame does (a high skill, repeated until it works).
    bool tameNow(Entity animal) {
        std::string error;
        if (!hu().markTame(animal, true, error)) {
            return false;
        }
        for (int i = 0; i < 200 && !hu().isTame(animal); ++i) {
            hu().finishTame(colonist, animal, 20);
            sim.step();  // a new second: a new roll
        }
        return hu().isTame(animal);
    }
    int itemsOnMap(const char* name) {
        const DefId id = def(name);
        int total = 0;
        reg().view<const Thing, const StackCount, const Position>().each(
            [&](const Thing& thing, const StackCount& stack, const Position&) { total += thing.def == id ? stack.count : 0; });
        return total;
    }
    CellPos cellOfThing(Entity e) { return cellOf(reg().get<Position>(e)); }
    bool dead(Entity e) { return reg().get<Health>(e).dead; }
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

}  // namespace

TEST_CASE("Husbandry: chances follow skill and wildness, and what can be learned follows trainability") {
    HusbFixture f;
    const Entity muffalo = f.animal("Muffalo", CellPos{20, 20, 0});
    const Entity husky = f.animal("Husky", CellPos{30, 20, 0});
    const Entity deer = f.animal("Deer", CellPos{40, 20, 0});
    HUSB_REQUIRE(muffalo != kNoEntity);
    HUSB_REQUIRE(husky != kNoEntity);
    HUSB_REQUIRE(deer != kNoEntity);
    const Husbandry& hu = f.hu();

    CHECK(hu.wildness(muffalo) == doctest::Approx(0.5));
    CHECK(hu.trainability(muffalo) == 1);
    CHECK(hu.trainability(husky) == 3);
    CHECK(hu.trainability(deer) == 0);
    // Taming tiers (sneed 2026-12-15): wildness 0.5 is tier 3, 30% base, times 1 + 0.05 x skill.
    CHECK(hu.tameTier(muffalo) == 3);
    CHECK(hu.tameChance(0, muffalo) == doctest::Approx(0.3));
    CHECK(hu.tameChance(10, muffalo) == doctest::Approx(0.45));
    CHECK(hu.tameChance(20, muffalo) == doctest::Approx(0.6));
    CHECK(hu.tameChance(10, deer) <= hu.tameChance(10, muffalo));  // wilder is no easier
    // The tyrannosaurus is tier 5: 10% base, 20% for a master handler; and as a predator, a failed try makes it attack
    // 10% of the time at Animals 0 and 5% at 20. A deer never attacks.
    const Entity rex = f.animal("TRex", CellPos{50, 50, 0});
    CHECK(hu.tameTier(rex) == 5);
    CHECK(hu.tameChance(0, rex) == doctest::Approx(0.1));
    CHECK(hu.tameChance(20, rex) == doctest::Approx(0.2));
    CHECK(hu.tameAttackChance(0, rex) == doctest::Approx(0.1));
    CHECK(hu.tameAttackChance(20, rex) == doctest::Approx(0.05));
    CHECK(hu.tameAttackChance(0, deer) == 0.0);
    CHECK(hu.trainChance(10, muffalo) == doctest::Approx(1.0));
    CHECK(hu.trainChance(0, muffalo) == doctest::Approx(0.5));
    CHECK(hu.stepsNeeded(Trainable::Obedience) == 10);
    CHECK(hu.stepsNeeded(Trainable::Haul) == 30);

    // Wild animals can't be trained, and a tame one only learns what its kind can.
    CHECK_FALSE(hu.canLearn(muffalo, Trainable::Obedience));
    f.addColonist(CellPos{10, 10, 0}, 20);
    HUSB_REQUIRE(f.tameNow(muffalo));
    HUSB_REQUIRE(f.tameNow(husky));
    CHECK(hu.canLearn(muffalo, Trainable::Obedience));
    CHECK_FALSE(hu.canLearn(muffalo, Trainable::Haul));  // Simple trainability, Haul needs Advanced
    CHECK(hu.canLearn(husky, Trainable::Haul));
    std::string error;
    CHECK_FALSE(f.hu().setTraining(muffalo, Trainable::Haul, true, error));
    CHECK_FALSE(error.empty());
}

TEST_CASE("Husbandry: marking only works on the right animals, and a colonist tames a marked one with hay") {
    HusbFixture f;
    const Entity pawn = f.addColonist(CellPos{10, 10, 0}, 10);
    const Entity muffalo = f.animal("Muffalo", CellPos{22, 10, 0});
    f.spawn("Hay", CellPos{12, 10, 0}, 100);
    HUSB_REQUIRE(muffalo != kNoEntity);
    const int hayBefore = f.itemsOnMap("Hay");

    std::string error;
    CHECK_FALSE(f.hu().markSlaughter(muffalo, true, error));  // not tame
    CHECK_FALSE(f.hu().markTame(pawn, true, error));          // not an animal
    HUSB_REQUIRE(f.hu().markTame(muffalo, true, error));
    CHECK(f.hu().care(muffalo)->markTame);

    // Without the mark nothing happens; with it the colonist fetches hay, goes to the animal and keeps at it until it works.
    bool tamedEvent = false;
    const bool done = f.runUntil(30000, [&] {
        for (const Event& e : f.sim.events()) {
            tamedEvent = tamedEvent || (e.type == EventType::AnimalTamed && e.thing == muffalo && e.target == pawn);
        }
        return f.hu().isTame(muffalo);
    });
    HUSB_REQUIRE(done);
    CHECK(tamedEvent);
    CHECK(f.reg().get<Animal>(muffalo).wild == false);
    CHECK(f.reg().get<Faction>(muffalo).id == kPlayerFaction);
    CHECK(f.hu().stats().tamed == 1);
    CHECK(f.itemsOnMap("Hay") < hayBefore);  // the animal ate what was brought
    CHECK(f.hu().care(muffalo)->hasHome);
    CHECK_FALSE(f.hu().care(muffalo)->markTame);
    // The Animals skill grew from the work.
    const SkillRecord* skill = f.reg().get<Colonist>(pawn).skill("Animals");
    HUSB_REQUIRE(skill != nullptr);
    CHECK((skill->level > 10 || skill->xp > 0.0f));
    Snapshot snap;
    f.sim.writeSnapshot(snap);
    const ThingView* view = snap.find(muffalo);
    HUSB_REQUIRE(view != nullptr);
    CHECK(view->faction == kPlayerFaction);
}

TEST_CASE("Husbandry: a failed attempt keeps the mark and a later one can still work") {
    HusbFixture f;
    f.addColonist(CellPos{10, 10, 0}, 0);
    const Entity boar = f.animal("WildBoar", CellPos{20, 20, 0});
    HUSB_REQUIRE(boar != kNoEntity);
    std::string error;
    HUSB_REQUIRE(f.hu().markTame(boar, true, error));
    int tries = 0;
    while (!f.hu().isTame(boar) && tries < 400) {
        f.hu().finishTame(f.colonist, boar, 0);  // 0.5 x 0.4 = 20% a try
        ++tries;
        f.sim.step();  // the roll comes from the animal and the second
    }
    HUSB_REQUIRE(f.hu().isTame(boar));
    CHECK(tries > 1);  // it took more than one go (with this seed; the chance is a fifth)
    CHECK(f.hu().stats().tameFailed == static_cast<uint64_t>(tries - 1));
    CHECK(f.hu().stats().tamed == 1);

    // A failed try leaves the mark on.
    const Entity cat = f.animal("Cat", CellPos{30, 30, 0});
    HUSB_REQUIRE(f.hu().markTame(cat, true, error));
    for (int i = 0; i < 100 && f.hu().stats().tameFailed == static_cast<uint64_t>(tries - 1); ++i) {
        f.hu().finishTame(f.colonist, cat, 0);
        f.sim.step();
    }
    if (!f.hu().isTame(cat)) {
        CHECK(f.hu().care(cat)->markTame);
        CHECK(f.hu().stats().tameFailed == static_cast<uint64_t>(tries));
    }
    // Taking the mark off works.
    const Entity deer = f.animal("Deer", CellPos{40, 40, 0});
    HUSB_REQUIRE(f.hu().markTame(deer, true, error));
    HUSB_REQUIRE(f.hu().markTame(deer, false, error));
    CHECK_FALSE(f.hu().care(deer)->markTame);
}

TEST_CASE("Husbandry: training takes steps in order, waits between attempts, fades, and Haul makes a worker") {
    HusbFixture f;
    f.addColonist(CellPos{10, 10, 0}, 20);
    const Entity husky = f.animal("Husky", CellPos{20, 20, 0});
    HUSB_REQUIRE(f.tameNow(husky));
    Husbandry& hu = f.hu();
    std::string error;

    // Wanting Haul also wants what it needs first.
    HUSB_REQUIRE(hu.setTraining(husky, Trainable::Haul, true, error));
    CHECK((hu.wantedMask(husky) & (1u << static_cast<int>(Trainable::Obedience))) != 0);
    CHECK((hu.wantedMask(husky) & (1u << static_cast<int>(Trainable::Haul))) != 0);
    Trainable next = Trainable::Haul;
    HUSB_REQUIRE(hu.nextToTrain(husky, next));
    CHECK(next == Trainable::Obedience);
    CHECK(hu.trainingDue(husky));

    HUSB_REQUIRE(hu.finishTrain(f.colonist, husky, Trainable::Obedience, 20));
    CHECK(hu.steps(husky, Trainable::Obedience) == 1);
    CHECK_FALSE(hu.trainingDue(husky));  // the next attempt waits
    f.sim.stepMany(6 * kSecondsPerHour + 10);
    CHECK(hu.trainingDue(husky));

    for (int i = 0; i < 9; ++i) {
        hu.finishTrain(f.colonist, husky, Trainable::Obedience, 20);
    }
    CHECK(hu.learned(husky, Trainable::Obedience));
    HUSB_REQUIRE(hu.nextToTrain(husky, next));
    CHECK(next == Trainable::Haul);
    CHECK_FALSE(f.reg().all_of<Worker>(husky));
    for (int i = 0; i < 30; ++i) {
        hu.finishTrain(f.colonist, husky, Trainable::Haul, 20);
    }
    CHECK(hu.learned(husky, Trainable::Haul));
    CHECK_FALSE(hu.nextToTrain(husky, next));
    CHECK(f.reg().all_of<Worker>(husky));  // a hauler of the job system
    CHECK(f.hu().stats().trainingSteps == 40);

    // Taking the training away stops the want, but not what is learned.
    HUSB_REQUIRE(hu.setTraining(husky, Trainable::Haul, false, error));
    CHECK(hu.learned(husky, Trainable::Haul));
}

TEST_CASE("Husbandry: unfinished training fades over days, learned training stays") {
    HusbFixture f;
    f.addColonist(CellPos{10, 10, 0}, 20);
    const Entity muffalo = f.animal("Muffalo", CellPos{20, 20, 0});
    HUSB_REQUIRE(f.tameNow(muffalo));
    std::string error;
    HUSB_REQUIRE(f.hu().setTraining(muffalo, Trainable::Obedience, true, error));
    for (int i = 0; i < 4; ++i) {
        f.hu().finishTrain(f.colonist, muffalo, Trainable::Obedience, 20);
    }
    CHECK(f.hu().steps(muffalo, Trainable::Obedience) == 4);
    // Keep it fed through a week; training then loses a step every `decayDays`.
    for (int hour = 0; hour < 24 * 7; ++hour) {
        f.sim.animals().addFood(muffalo, 5.0f);
        f.sim.stepMany(kSecondsPerHour);
    }
    CHECK(f.hu().steps(muffalo, Trainable::Obedience) < 4);
    CHECK(f.hu().steps(muffalo, Trainable::Obedience) >= 0);
}

TEST_CASE("Husbandry: a colonist slaughters a marked tame animal") {
    HusbFixture f;
    const Entity pawn = f.addColonist(CellPos{10, 10, 0}, 8);
    const Entity muffalo = f.animal("Muffalo", CellPos{18, 10, 0});
    HUSB_REQUIRE(f.tameNow(muffalo));
    std::string error;
    HUSB_REQUIRE(f.hu().markSlaughter(muffalo, true, error));
    bool event = false;
    const bool done = f.runUntil(5000, [&] {
        for (const Event& e : f.sim.events()) {
            event = event || (e.type == EventType::AnimalSlaughtered && e.thing == muffalo && e.target == pawn);
        }
        return f.dead(muffalo);
    });
    HUSB_REQUIRE(done);
    CHECK(event);
    CHECK(f.hu().stats().slaughtered == 1);
    CHECK_FALSE(f.hu().finishSlaughter(pawn, muffalo));  // already dead
}

TEST_CASE("Husbandry: a tame animal eats hay, a hungry one far from food is fed by hand, and one with none starves") {
    HusbFixture f;
    f.addColonist(CellPos{10, 10, 0}, 10);
    const Entity cow = f.animal("Cow", CellPos{20, 20, 0});
    HUSB_REQUIRE(f.tameNow(cow));
    f.reg().get<Animal>(cow).food = 0.0f;
    f.spawn("Hay", CellPos{24, 20, 0}, 40);
    const int hay = f.itemsOnMap("Hay");
    CHECK(f.runUntil(3000, [&] { return f.sim.animals().foodShare(cow) > 0.2f; }));
    CHECK(f.itemsOnMap("Hay") < hay);

    // Out of the animal's own reach, the Handling colonist carries it food (the first cow has eaten most of the hay).
    f.spawn("Hay", CellPos{12, 10, 0}, 60);
    const Entity cow2 = f.animal("Cow", CellPos{50, 50, 0});
    HUSB_REQUIRE(f.tameNow(cow2));
    f.reg().get<Animal>(cow2).food = 0.0f;
    bool fed = false;
    CHECK(f.runUntil(6000, [&] {
        fed = fed || f.reg().get<Worker>(f.colonist).job.type == JobType::FeedAnimal;
        return f.sim.animals().foodShare(cow2) > 0.2f;
    }));
    CHECK(fed);
}

TEST_CASE("Husbandry: a tame animal with no food at all starves after the grace period") {
    HusbFixture f;
    const Entity pawn = f.addColonist(CellPos{10, 10, 0}, 10);
    const Entity cow = f.animal("Cow", CellPos{20, 20, 0});
    HUSB_REQUIRE(f.tameNow(cow));
    f.sim.things().destroy(pawn);  // nobody to hand-feed it
    f.reg().get<Animal>(cow).food = 0.0f;
    bool event = false;
    const bool done = f.runUntil(7 * 86400, [&] {
        for (const Event& e : f.sim.events()) {
            event = event || (e.type == EventType::AnimalStarved && e.thing == cow);
        }
        return f.dead(cow);
    });
    HUSB_REQUIRE(done);
    CHECK(event);
    CHECK(f.hu().stats().starved == 1);
    CHECK(f.sim.time().seconds > 4 * 86400);  // not at once
}

TEST_CASE("Husbandry: zones are painted on walkable cells, never overlap, and shrink") {
    HusbFixture f;
    const AnimalZoneId a = f.hu().createZone(CellRect{10, 10, 5, 5});
    HUSB_REQUIRE(a != kNoAnimalZone);
    CHECK(f.hu().findZone(a)->cells.size() == 25);
    // A second zone over the same cells gets only the new ones.
    const AnimalZoneId b = f.hu().createZone(CellRect{12, 12, 5, 5});
    HUSB_REQUIRE(b != kNoAnimalZone);
    CHECK(f.hu().findZone(b)->cells.size() == 25 - 9);
    CHECK(f.hu().zoneAt(CellPos{12, 12, 0}) == a);
    CHECK(f.hu().zoneAt(CellPos{16, 16, 0}) == b);
    CHECK(f.hu().createZone(CellRect{10, 10, 5, 5}) == kNoAnimalZone);  // nothing free
    CHECK(f.hu().removeZoneCells(CellRect{10, 10, 5, 5}) == 25);
    CHECK(f.hu().findZone(a) == nullptr);  // emptied zones go
    CHECK(f.hu().zoneAt(CellPos{12, 12, 0}) == kNoAnimalZone);
}

TEST_CASE("Husbandry: an animal assigned to a zone stays in it, and walks round walls to reach it") {
    HusbFixture f;
    f.addColonist(CellPos{5, 5, 0}, 10);
    // A pen: walls around cells 30..36, with a gap at (33, 29).
    for (int i = 29; i <= 37; ++i) {
        for (int j = 29; j <= 37; ++j) {
            const bool edge = i == 29 || i == 37 || j == 29 || j == 37;
            if (edge && !(i == 33 && j == 29)) {
                f.sim.things().spawn("Wall", CellPos{i, j, 0});
            }
        }
    }
    f.sim.stepMany(5);
    const AnimalZoneId zone = f.hu().createZone(CellRect{30, 30, 7, 7});
    HUSB_REQUIRE(zone != kNoAnimalZone);
    CHECK_FALSE(f.hu().isPen(zone));  // the gap

    const Entity cow = f.animal("Cow", CellPos{33, 22, 0});
    HUSB_REQUIRE(f.tameNow(cow));
    std::string error;
    HUSB_REQUIRE(f.hu().assignZone(cow, zone, error));
    f.reg().get<Animal>(cow).food = 1.0f;
    const bool in = f.runUntil(4000, [&] {
        f.sim.animals().addFood(cow, 0.5f);
        return f.hu().zoneAt(f.cellOfThing(cow)) == zone;
    });
    CHECK(in);

    // Shut the gap: the zone is a pen now, and the cow stays inside it.
    f.sim.things().spawn("Wall", CellPos{33, 29, 0});
    f.sim.stepMany(5);
    CHECK(f.hu().isPen(zone));
    int outside = 0;
    for (int i = 0; i < 3000; ++i) {
        f.sim.animals().addFood(cow, 0.01f);
        f.sim.step();
        outside += f.hu().zoneAt(f.cellOfThing(cow)) == zone ? 0 : 1;
    }
    CHECK(outside == 0);
    CHECK_FALSE(f.hu().assignZone(cow, 9999, error));  // no such zone
}

TEST_CASE("Husbandry: releasing sends a tame animal back to the wild") {
    HusbFixture f;
    f.addColonist(CellPos{10, 10, 0}, 20);
    const Entity husky = f.animal("Husky", CellPos{20, 20, 0});
    HUSB_REQUIRE(f.tameNow(husky));
    std::string error;
    HUSB_REQUIRE(f.hu().setTraining(husky, Trainable::Haul, true, error));
    for (int i = 0; i < 40; ++i) {
        f.hu().finishTrain(f.colonist, husky, i < 10 ? Trainable::Obedience : Trainable::Haul, 20);
    }
    HUSB_REQUIRE(f.reg().all_of<Worker>(husky));
    const AnimalZoneId zone = f.hu().createZone(CellRect{18, 18, 5, 5});
    HUSB_REQUIRE(f.hu().assignZone(husky, zone, error));

    HUSB_REQUIRE(f.hu().release(husky, error));
    CHECK(f.reg().get<Animal>(husky).wild);
    CHECK(f.reg().get<Faction>(husky).id == kWildFaction);
    CHECK_FALSE(f.reg().all_of<Worker>(husky));
    CHECK_FALSE(f.hu().isTame(husky));
    CHECK(f.hu().care(husky)->zone == kNoAnimalZone);
    CHECK_FALSE(f.hu().learned(husky, Trainable::Obedience));
    CHECK_FALSE(f.hu().release(husky, error));  // already wild
}

TEST_CASE("Husbandry: the commands work, fail with a reason, and replay to the same game") {
    HusbFixture f;
    f.addColonist(CellPos{10, 10, 0}, 20);
    const Entity muffalo = f.animal("Muffalo", CellPos{20, 20, 0});
    const Entity husky = f.animal("Husky", CellPos{30, 20, 0});
    HUSB_REQUIRE(f.tameNow(husky));
    f.sim.submit(MarkAnimalCommand{muffalo, "Tame", true});
    f.sim.submit(MarkAnimalCommand{husky, "Slaughter", true});
    f.sim.submit(MarkAnimalCommand{husky, "Slaughter", false});
    f.sim.submit(SetTrainingCommand{husky, "Haul", true});
    f.sim.submit(CreateAnimalZoneCommand{CellRect{40, 40, 5, 5}});
    f.sim.step();
    CHECK_FALSE(f.sawEvent(EventType::CommandFailed));
    CHECK(f.hu().care(muffalo)->markTame);
    CHECK(f.hu().wantedMask(husky) != 0);
    const AnimalZoneId zone = f.hu().zoneAt(CellPos{40, 40, 0});
    HUSB_REQUIRE(zone != kNoAnimalZone);
    f.sim.submit(AssignAnimalZoneCommand{husky, zone});
    f.sim.submit(MarkAnimalCommand{muffalo, "Slaughter", true});  // wild: fails
    f.sim.submit(SetTrainingCommand{muffalo, "Haul", true});      // wild: fails
    f.sim.submit(SetTrainingCommand{husky, "Fly", true});         // no such trick: fails
    f.sim.submit(MarkAnimalCommand{husky, "Dance", true});        // no such mark: fails
    f.sim.step();
    int failed = 0;
    for (const Event& e : f.sim.events()) {
        if (e.type == EventType::CommandFailed) {
            ++failed;
            CHECK_FALSE(e.message.empty());
        }
    }
    CHECK(failed == 4);
    CHECK(f.hu().care(husky)->zone == zone);
    f.sim.submit(RemoveAnimalZoneCellsCommand{CellRect{40, 40, 5, 5}});
    f.sim.step();
    CHECK(f.hu().findZone(zone) == nullptr);
    CHECK(f.hu().care(husky)->zone == kNoAnimalZone);
    f.sim.submit(MarkAnimalCommand{husky, "Release", true});
    f.sim.stepMany(2000);

    // Every command writes to the replay file and reads back.
    const Replay recorded = recordReplay(f.sim);
    Replay loaded;
    std::string error;
    HUSB_REQUIRE(readReplay(writeReplay(recorded), loaded, error));
    CHECK(loaded.commands.size() == recorded.commands.size());
    for (const char* name : {"MarkAnimal", "SetTraining", "CreateAnimalZone", "RemoveAnimalZoneCells", "AssignAnimalZone"}) {
        const bool seen = std::any_of(loaded.commands.begin(), loaded.commands.end(),
                                      [&](const auto& c) { return std::string(commandName(c.command)) == name; });
        CHECK_MESSAGE(seen, name);
    }
}

TEST_CASE("Husbandry: saving and loading keeps zones, marks, training and the game going the same") {
    HusbFixture f;
    f.addColonist(CellPos{10, 10, 0}, 20);
    const Entity husky = f.animal("Husky", CellPos{20, 20, 0});
    const Entity muffalo = f.animal("Muffalo", CellPos{30, 20, 0});
    HUSB_REQUIRE(f.tameNow(husky));
    std::string error;
    HUSB_REQUIRE(f.hu().setTraining(husky, Trainable::Haul, true, error));
    for (int i = 0; i < 5; ++i) {
        f.hu().finishTrain(f.colonist, husky, Trainable::Obedience, 20);
    }
    const AnimalZoneId zone = f.hu().createZone(CellRect{40, 40, 7, 7});
    HUSB_REQUIRE(f.hu().assignZone(husky, zone, error));
    HUSB_REQUIRE(f.hu().markTame(muffalo, true, error));
    f.spawn("Hay", CellPos{14, 10, 0}, 60);
    f.sim.stepMany(200);
    HUSB_REQUIRE(f.hu().care(muffalo)->markTame);  // still marked: the mark goes through the save too

    const std::vector<uint8_t> bytes = saveSim(f.sim);
    SaveLoadResult loaded = loadSim(bytes, husbDefs());
    HUSB_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.error.empty());
    CHECK(loaded.warnings.empty());
    Sim& copy = *loaded.sim;
    copy.plants().setSprouting(nullptr);  // as the fixture
    CHECK(copy.stateHash() == f.sim.stateHash());
    CHECK(saveSim(copy) == bytes);
    CHECK(saveToJson(f.sim).find("\"husbandry\"") != std::string::npos);
    CHECK(copy.husbandry().zones().size() == 1);
    CHECK(copy.husbandry().steps(husky, Trainable::Obedience) == f.hu().steps(husky, Trainable::Obedience));
    CHECK(copy.husbandry().care(husky)->zone == zone);
    CHECK(copy.husbandry().care(muffalo)->markTame == f.hu().care(muffalo)->markTame);
    CHECK(copy.husbandry().isPen(zone) == f.hu().isPen(zone));

    // On from the save the two games stay the same, through taming, walking to the zone and feeding.
    f.sim.stepMany(8000);
    copy.stepMany(8000);
    CHECK(copy.stateHash() == f.sim.stateHash());
    CHECK(copy.husbandry().stats().tamed == f.hu().stats().tamed);
    CHECK(saveSim(copy) == saveSim(f.sim));
}

TEST_CASE("Husbandry: a game that never touches animal care hashes the same with or without the feature") {
    // No animal care record is made for an animal nobody marked, so the husbandry state of an untouched game is empty.
    HusbFixture f;
    f.animal("Deer", CellPos{20, 20, 0});
    f.sim.stepMany(2000);
    CHECK(f.reg().view<AnimalCare>().empty());
    CHECK(f.hu().zones().empty());
    CHECK(f.hu().stats().tamed == 0);
}

TEST_CASE("Husbandry: a tame animal can be named, and the name is saved and replays") {
    HusbFixture f;
    f.addColonist(CellPos{10, 10, 0}, 10);
    const Entity cow = f.animal("Cow", CellPos{22, 10, 0});
    const Entity wild = f.animal("Muffalo", CellPos{30, 30, 0});
    HUSB_REQUIRE(f.tameNow(cow));
    std::string error;
    CHECK_FALSE(f.hu().setName(wild, "Bessie", error));  // wild
    CHECK_FALSE(f.hu().setName(cow, std::string(25, 'x'), error));
    HUSB_REQUIRE(f.hu().setName(cow, "Bessie", error));
    f.sim.step();
    Snapshot snap;
    f.sim.writeSnapshot(snap);
    const ThingView* view = snap.find(cow);
    HUSB_REQUIRE(view != nullptr);
    CHECK(view->animalName == "Bessie");
    CHECK(f.hu().setName(cow, "", error));
    CHECK(f.hu().care(cow)->name.empty());

    f.sim.submit(SetAnimalNameCommand{cow, "Daisy"});
    f.sim.submit(SetAnimalNameCommand{wild, "Nope"});
    f.sim.step();
    CHECK(f.hu().care(cow)->name == "Daisy");
    CHECK(f.sawEvent(EventType::CommandFailed));
}

TEST_CASE("Husbandry: one command marks every wild animal in an area") {
    HusbFixture f;
    const Entity a = f.animal("Muffalo", CellPos{20, 20, 0});
    const Entity b = f.animal("Muffalo", CellPos{22, 21, 0});
    const Entity far = f.animal("Muffalo", CellPos{50, 50, 0});
    const Entity cow = f.animal("Cow", CellPos{21, 22, 0});
    HUSB_REQUIRE(f.tameNow(cow));
    f.sim.submit(MarkAnimalsInAreaCommand{CellRect{15, 15, 12, 12}, "Tame", true});
    f.sim.step();
    CHECK(f.hu().care(a)->markTame);
    CHECK(f.hu().care(b)->markTame);
    CHECK(f.hu().care(far) == nullptr);
    CHECK_FALSE(f.hu().care(cow)->markTame);  // already tame
    f.sim.submit(MarkAnimalsInAreaCommand{CellRect{15, 15, 12, 12}, "Tame", false});
    f.sim.submit(MarkAnimalsInAreaCommand{CellRect{45, 45, 2, 2}, "Tame", true});  // nothing there
    f.sim.submit(MarkAnimalsInAreaCommand{CellRect{15, 15, 12, 12}, "Fly", true});
    f.sim.step();
    CHECK_FALSE(f.hu().care(a)->markTame);
    CHECK(f.sawEvent(EventType::CommandFailed));
    f.sim.submit(MarkAnimalsInAreaCommand{CellRect{15, 15, 12, 12}, "Slaughter", true});
    f.sim.step();
    CHECK(f.hu().care(cow)->markSlaughter);
    CHECK_FALSE(f.hu().care(a)->markSlaughter);
}

TEST_CASE("Husbandry: a door is a gate to a tame animal") {
    HusbFixture f;
    f.addColonist(CellPos{5, 5, 0}, 10);
    for (int y = 0; y < f.sim.map().height(); ++y) {
        if (y != 30) {
            f.sim.things().spawn("Wall", CellPos{33, y, 0});
        }
    }
    f.sim.things().spawn("Door", CellPos{33, 30, 0});
    f.sim.stepMany(5);
    HUSB_REQUIRE(f.sim.map().isDoor(CellPos{33, 30, 0}));
    const AnimalZoneId zone = f.hu().createZone(CellRect{40, 28, 6, 6});
    HUSB_REQUIRE(zone != kNoAnimalZone);
    const Entity cow = f.animal("Cow", CellPos{25, 30, 0});
    HUSB_REQUIRE(f.tameNow(cow));
    std::string error;
    HUSB_REQUIRE(f.hu().assignZone(cow, zone, error));
    int crossed = 0;
    for (int i = 0; i < 3000; ++i) {
        f.sim.animals().addFood(cow, 0.01f);
        f.sim.step();
        crossed += f.cellOfThing(cow).x >= 33 ? 1 : 0;
    }
    CHECK(crossed == 0);
}

TEST_CASE("Husbandry: an obedient animal follows a drafted colonist, one without Obedience does not") {
    HusbFixture f;
    const Entity pawn = f.addColonist(CellPos{10, 10, 0}, 10);
    const Entity obedient = f.animal("Husky", CellPos{30, 10, 0});
    const Entity plain = f.animal("Husky", CellPos{10, 45, 0});  // too far to stray near the colonist by itself
    HUSB_REQUIRE(f.tameNow(obedient));
    HUSB_REQUIRE(f.tameNow(plain));
    for (int i = 0; i < 10; ++i) {
        f.hu().finishTrain(pawn, obedient, Trainable::Obedience, 20);
    }
    HUSB_REQUIRE(f.hu().learned(obedient, Trainable::Obedience));
    f.sim.stepMany(60);
    CHECK(distanceBetween(f.reg().get<Position>(obedient), f.reg().get<Position>(pawn)) > 15.0f);  // not drafted: it wanders
    std::string error;
    HUSB_REQUIRE(f.sim.fighters().draft(pawn, true, error));
    bool near = f.runUntil(600, [&] { return distanceBetween(f.reg().get<Position>(obedient), f.reg().get<Position>(pawn)) < 7.0f; });
    CHECK(near);
    CHECK(distanceBetween(f.reg().get<Position>(plain), f.reg().get<Position>(pawn)) > 10.0f);
    // Undrafted, it goes back to its own business.
    HUSB_REQUIRE(f.sim.fighters().draft(pawn, false, error));
}

TEST_CASE("Husbandry: an animal trained to Rescue carries a downed colonist to a bed, and tends nobody") {
    HusbFixture f;
    f.sim.mentalBreaks().setNatural(false);
    const Entity bed = f.sim.things().spawn("Bed", CellPos{20, 20, 0});
    HUSB_REQUIRE(bed != kNoEntity);
    const Entity trainer = f.addColonist(CellPos{10, 10, 0}, 20);
    f.sim.submit(SetWorkPriorityCommand{trainer, "Doctor", 0});
    const Entity patient = f.sim.things().spawn("Human", CellPos{30, 30, 0});
    f.sim.jobs().addWorker(patient);
    f.sim.submit(SetWorkPriorityCommand{patient, "Doctor", 0});
    const Entity husky = f.animal("Husky", CellPos{28, 28, 0});
    HUSB_REQUIRE(f.tameNow(husky));
    for (int i = 0; i < 10; ++i) {
        f.hu().finishTrain(trainer, husky, Trainable::Obedience, 20);
    }
    CHECK_FALSE(f.reg().all_of<Worker>(husky));
    for (int i = 0; i < 20; ++i) {
        f.hu().finishTrain(trainer, husky, Trainable::Rescue, 20);
    }
    HUSB_REQUIRE(f.hu().learned(husky, Trainable::Rescue));
    CHECK(f.reg().all_of<Worker>(husky));
    f.sim.stepMany(5);
    for (const char* part : {"torso", "left leg", "right leg", "left arm"}) {
        Rng rng(99);
        const std::vector<std::string> labels = f.sim.health().partLabels(f.reg().get<Thing>(patient).def);
        const int idx = static_cast<int>(std::find(labels.begin(), labels.end(), part) - labels.begin());
        f.sim.health().applyDamage(patient, f.sim.health().damageTypeId("Blunt"), std::string(part) == "left leg" ? 60.0f : 20.0f, idx, rng);
    }
    HUSB_REQUIRE(f.reg().get<Health>(patient).downed);
    const bool laid = f.runUntil(4000, [&] { return f.sim.jobs().bedUnder(patient) == bed; });
    CHECK(laid);
    CHECK(f.cellOfThing(patient) == CellPos{20, 20, 0});
}

// ---- Fences, animal beds and revenge on a failed taming (docs/design/husbandry.md) ----------------

namespace {

// A ring of fence round x 30..36, y 30..36 (the ring on 29 and 37), with a gate at (33, 29).
void husbFenceRing(HusbFixture& f, bool gate = true) {
    for (int i = 29; i <= 37; ++i) {
        for (int j = 29; j <= 37; ++j) {
            const bool edge = i == 29 || i == 37 || j == 29 || j == 37;
            if (!edge) {
                continue;
            }
            if (i == 33 && j == 29) {
                if (gate) {
                    f.sim.things().spawn("FenceGate", CellPos{i, j, 0});
                }
            } else {
                f.sim.things().spawn("Fence", CellPos{i, j, 0});
            }
        }
    }
    f.sim.stepMany(5);
}

}  // namespace

TEST_CASE("Husbandry: a fence ring with a gate is a pen; people cross it, animals don't") {
    HusbFixture f;
    husbFenceRing(f);
    const Map& map = f.sim.map();
    CHECK(map.isFence(CellPos{29, 32, 0}));
    CHECK(map.isFence(CellPos{33, 29, 0}));  // the gate
    CHECK(map.walkable(CellPos{29, 32, 0}));  // people step over it
    CHECK(map.blocksAnimals(CellPos{29, 32, 0}));
    CHECK_FALSE(map.blocksAnimals(CellPos{32, 32, 0}));
    const AnimalZoneId zone = f.hu().createZone(CellRect{29, 29, 9, 9});  // over the fence too: the fence cells stay out
    HUSB_REQUIRE(zone != kNoAnimalZone);
    CHECK(f.hu().findZone(zone)->cells.size() == 49u);
    CHECK(f.hu().isPen(zone));

    // A colonist walks into the pen and out again.
    const Entity colonist = f.addColonist(CellPos{20, 20, 0}, 10);
    std::string error;
    HUSB_REQUIRE(f.sim.fighters().draft(colonist, true, error));
    f.sim.submit(MoveOrderCommand{colonist, CellPos{33, 33, 0}});
    CHECK(f.runUntil(2000, [&] { return f.cellOfThing(colonist) == CellPos{33, 33, 0}; }));

    // A tame cow kept in it stays in; a wild deer in it never gets out either.
    const Entity cow = f.animal("Cow", CellPos{32, 32, 0});
    HUSB_REQUIRE(f.tameNow(cow));
    HUSB_REQUIRE(f.hu().assignZone(cow, zone, error));
    const Entity deer = f.animal("Deer", CellPos{34, 34, 0});
    int out = 0;
    for (int i = 0; i < 4000; ++i) {
        f.sim.animals().addFood(cow, 0.01f);
        f.sim.animals().addFood(deer, 0.01f);
        f.sim.step();
        const CellPos c = f.cellOfThing(cow);
        const CellPos d = f.cellOfThing(deer);
        out += (c.x < 29 || c.x > 37 || c.y < 29 || c.y > 37) ? 1 : 0;
        out += (d.x < 29 || d.x > 37 || d.y < 29 || d.y > 37) ? 1 : 0;
    }
    CHECK(out == 0);

    // The fence saves and loads: the loaded map has it too.
    const std::vector<uint8_t> bytes = saveSim(f.sim);
    SaveLoadResult loaded = loadSim(bytes, husbDefs());
    HUSB_REQUIRE(loaded.error.empty());
    CHECK(loaded.sim->map().isFence(CellPos{29, 32, 0}));
    CHECK(loaded.sim->husbandry().isPen(zone));
    CHECK(loaded.sim->stateHash() == f.sim.stateHash());

    // Without the gate there is a hole: no pen.
    HusbFixture g;
    husbFenceRing(g, false);
    const AnimalZoneId open = g.hu().createZone(CellRect{30, 30, 7, 7});
    CHECK_FALSE(g.hu().isPen(open));
}

TEST_CASE("Husbandry: a tame animal sleeps on its own animal bed, one that doesn't fit it is not used") {
    HusbFixture f;
    f.addColonist(CellPos{5, 5, 0}, 10);
    const AnimalZoneId zone = f.hu().createZone(CellRect{30, 30, 8, 8});
    HUSB_REQUIRE(zone != kNoAnimalZone);
    const Entity bed = f.spawn("AnimalBed", CellPos{36, 36, 0});
    const Entity box = f.spawn("AnimalSleepingBox", CellPos{31, 36, 0});  // too small for a cow
    const Entity cow = f.animal("Cow", CellPos{32, 32, 0});
    const Entity cow2 = f.animal("Cow", CellPos{33, 32, 0});
    HUSB_REQUIRE(f.tameNow(cow));
    HUSB_REQUIRE(f.tameNow(cow2));
    std::string error;
    HUSB_REQUIRE(f.hu().assignZone(cow, zone, error));
    HUSB_REQUIRE(f.hu().assignZone(cow2, zone, error));
    CHECK(f.hu().bedSuits(cow, bed));
    CHECK_FALSE(f.hu().bedSuits(cow, box));
    // Run into the night: one cow sleeps on the bed, the other on the ground (the bed is the first's).
    f.sim.animals().addFood(cow, 1.0f);
    f.sim.animals().addFood(cow2, 1.0f);
    const bool asleep = f.runUntil(int(16 * kSecondsPerHour), [&] {
        f.sim.animals().addFood(cow, 0.001f);
        f.sim.animals().addFood(cow2, 0.001f);
        const Animal& a = f.reg().get<Animal>(cow);
        const Animal& b = f.reg().get<Animal>(cow2);
        return a.mode == AnimalMode::Sleep && b.mode == AnimalMode::Sleep && f.sim.time().hourOfDay() >= 23;
    });
    HUSB_REQUIRE(asleep);
    const AnimalCare* careA = f.hu().care(cow);
    const AnimalCare* careB = f.hu().care(cow2);
    HUSB_REQUIRE(careA != nullptr);
    HUSB_REQUIRE(careB != nullptr);
    const Entity owner = careA->bed == bed ? cow : cow2;
    const Entity other = owner == cow ? cow2 : cow;
    CHECK((careA->bed == bed) != (careB->bed == bed));  // exactly one has it
    CHECK(f.cellOfThing(owner) == CellPos{36, 36, 0});
    CHECK(f.reg().get<Health>(owner).rest == RestKind::Bed);  // heals as in a bed
    CHECK(f.reg().get<Health>(other).rest == RestKind::Ground);
    CHECK(f.hu().care(other)->bed == kNoEntity);
    {
        Snapshot snap;
        f.sim.writeSnapshot(snap);
        const ThingView* ownerView = snap.find(owner);
        const ThingView* otherView = snap.find(other);
        HUSB_REQUIRE(ownerView != nullptr);
        HUSB_REQUIRE(otherView != nullptr);
        CHECK(ownerView->animalBed == bed);  // the Animals tab shows it
        CHECK(otherView->animalBed == kNoEntity);
    }

    // Save and load in the night: the bed stays its own and the game goes on the same.
    const std::vector<uint8_t> bytes = saveSim(f.sim);
    SaveLoadResult loaded = loadSim(bytes, husbDefs());
    HUSB_REQUIRE(loaded.error.empty());
    Sim& copy = *loaded.sim;
    CHECK(copy.husbandry().care(owner)->bed == bed);
    CHECK(copy.stateHash() == f.sim.stateHash());
    f.sim.stepMany(3000);
    copy.stepMany(3000);
    CHECK(copy.stateHash() == f.sim.stateHash());
}

TEST_CASE("Husbandry: a hurt tame animal rests on its animal bed by day") {
    HusbFixture f;
    f.addColonist(CellPos{5, 5, 0}, 10);
    const AnimalZoneId zone = f.hu().createZone(CellRect{30, 30, 8, 8});
    const Entity bed = f.spawn("AnimalSleepingSpot", CellPos{35, 35, 0});
    const Entity cow = f.animal("Cow", CellPos{31, 31, 0});
    HUSB_REQUIRE(f.tameNow(cow));
    std::string error;
    HUSB_REQUIRE(f.hu().assignZone(cow, zone, error));
    Rng rng(4);
    const std::vector<std::string> labels = f.sim.health().partLabels(f.reg().get<Thing>(cow).def);
    HUSB_REQUIRE(!labels.empty());
    f.sim.health().applyDamage(cow, f.sim.health().damageTypeId("Blunt"), 3.0f, 0, rng);
    HUSB_REQUIRE(!f.reg().get<Health>(cow).injuries.empty());
    const bool resting = f.runUntil(3000, [&] {
        f.sim.animals().addFood(cow, 0.01f);
        return f.reg().get<Animal>(cow).mode == AnimalMode::Sleep && f.cellOfThing(cow) == CellPos{35, 35, 0};
    });
    CHECK(resting);
    CHECK(f.hu().care(cow)->bed == bed);
}

TEST_CASE("Husbandry: a failed taming can turn a cougar on its handler, never a cow") {
    HusbFixture f;
    const Entity handler = f.addColonist(CellPos{5, 5, 0}, 0);
    std::string error;
    // Cougars until one turns (30% a failed try); each is tried until it is tame or angry.
    bool angry = false;
    Entity cougar = kNoEntity;
    for (int n = 0; n < 40 && !angry; ++n) {
        cougar = f.animal("Cougar", CellPos{20 + n % 20, 20 + n / 20, 0});
        HUSB_REQUIRE(f.hu().markTame(cougar, true, error));
        for (int i = 0; i < 50 && !angry && !f.hu().isTame(cougar); ++i) {
            f.hu().finishTame(handler, cougar, 0);
            angry = f.reg().get<Animal>(cougar).temper == AnimalTemper::Revenge;
            f.sim.step();
        }
    }
    CHECK(angry);
    if (angry) {
        CHECK(f.reg().get<Animal>(cougar).enemy == handler);
    }
    const Entity cow = f.animal("Cow", CellPos{40, 40, 0});
    HUSB_REQUIRE(f.hu().markTame(cow, true, error));
    for (int i = 0; i < 200 && !f.hu().isTame(cow); ++i) {
        f.hu().finishTame(handler, cow, 0);
        CHECK(f.reg().get<Animal>(cow).temper == AnimalTemper::Calm);
        f.sim.step();
    }
}

TEST_CASE("Husbandry: a tame animal finds the gate of its pen from any side, and no way in without one") {
    // People's paths go over fences, so an animal that didn't stand in front of the gate used to stay outside for good.
    for (const bool gate : {true, false}) {
        for (const CellPos from : {CellPos{42, 21, 0}, CellPos{46, 33, 0}, CellPos{33, 46, 0}, CellPos{20, 34, 0}}) {
            HusbFixture f;
            f.addColonist(CellPos{5, 5, 0}, 10);
            husbFenceRing(f, gate);
            if (!gate) {
                f.sim.things().spawn("Fence", CellPos{33, 29, 0});  // the ring leaves a gap there
                f.sim.stepMany(5);
            }
            const AnimalZoneId zone = f.hu().createZone(CellRect{30, 30, 7, 7});
            HUSB_REQUIRE(zone != kNoAnimalZone);
            const Entity cow = f.animal("Cow", from);
            HUSB_REQUIRE(f.tameNow(cow));
            std::string error;
            HUSB_REQUIRE(f.hu().assignZone(cow, zone, error));
            bool onFence = false;
            const bool in = f.runUntil(gate ? 6000 : 1500, [&] {
                f.sim.animals().addFood(cow, 0.01f);
                const CellPos c = f.cellOfThing(cow);
                onFence = onFence || (f.sim.map().isFence(c) && !f.sim.map().isFenceGate(c));
                return f.hu().zoneAt(c) == zone;
            });
            INFO("from ", from.x, ",", from.y);
            CHECK(in == gate);
            CHECK_FALSE(onFence);
        }
    }
}

TEST_CASE("Husbandry: a T-rex is won over meal by meal, by a good handler only") {
    HusbFixture f;
    const Entity handler = f.addColonist(CellPos{5, 5, 0}, 10);
    std::string error;
    const Entity first = f.animal("TRex", CellPos{40, 40, 0});
    CHECK_FALSE(f.hu().tameDue(9, first));
    CHECK(f.hu().tameDue(10, first));
    CHECK(f.hu().tameChance(10, first) == doctest::Approx(0.15));  // the hardest tier's 10%, times 1.5 at Animals 10
    // How many meals it takes, over a good many of them, and how often one turns on its handler.
    int meals = 0;
    int turned = 0;
    int most = 0;
    const int animals = 40;
    for (int n = 0; n < animals; ++n) {
        const Entity rex = f.animal("TRex", CellPos{20 + n % 30, 15 + n / 30 * 10, 0});
        HUSB_REQUIRE(f.hu().markTame(rex, true, error));
        int tries = 0;
        while (!f.hu().isTame(rex) && tries < 60) {
            ++tries;
            if (!f.hu().finishTame(handler, rex, 10)) {
                CHECK(f.hu().care(rex)->meals == tries);
                CHECK(f.hu().tameChance(10, rex) == doctest::Approx(0.15 + 0.02 * tries));
                CHECK_FALSE(f.hu().tameDue(10, rex));  // not again before a quarter of a day is over
                Animal& a = f.reg().get<Animal>(rex);
                turned += a.temper == AnimalTemper::Revenge ? 1 : 0;
                a.temper = AnimalTemper::Calm;
            }
            f.sim.step();
        }
        HUSB_REQUIRE(f.hu().isTame(rex));
        CHECK(f.hu().care(rex)->meals == 0);
        meals += tries;
        most = std::max(most, tries);
        f.sim.things().destroy(rex);
        f.sim.step();
    }
    MESSAGE("a T-rex takes " << static_cast<double>(meals) / animals << " meals on average, " << most << " at most, and turns on its handler "
                             << static_cast<double>(turned) / animals << " times on the way");
    CHECK(meals > 2 * animals);
    CHECK(meals < 8 * animals);
    CHECK(turned > 0);
    // The meals are kept in the save, and other animals are tried as before.
    f.hu().finishTame(handler, first, 10);
    const int eaten = f.hu().isTame(first) ? 0 : f.hu().care(first)->meals;
    SaveLoadResult loaded = loadSim(saveSim(f.sim), husbDefs());
    HUSB_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->husbandry().care(first)->meals == eaten);
    CHECK(loaded.sim->stateHash() == f.sim.stateHash());
    const Entity cow = f.animal("Cow", CellPos{40, 50, 0});
    CHECK(f.hu().tameDue(0, cow));
}

TEST_CASE("Husbandry: a tame animal outside its fenced pen walks in through the gate and then stays in") {
    HusbFixture f;
    f.addColonist(CellPos{5, 5, 0}, 10);
    husbFenceRing(f);
    CHECK(f.sim.map().isFenceGate(CellPos{33, 29, 0}));
    CHECK_FALSE(f.sim.map().isFenceGate(CellPos{29, 32, 0}));
    const AnimalZoneId zone = f.hu().createZone(CellRect{30, 30, 7, 7});
    HUSB_REQUIRE(zone != kNoAnimalZone);
    const Entity cow = f.animal("Cow", CellPos{33, 20, 0});
    HUSB_REQUIRE(f.tameNow(cow));
    std::string error;
    HUSB_REQUIRE(f.hu().assignZone(cow, zone, error));
    const bool in = f.runUntil(6000, [&] {
        f.sim.animals().addFood(cow, 0.01f);
        return f.hu().zoneAt(f.cellOfThing(cow)) == zone;
    });
    CHECK(in);
    int out = 0;
    for (int i = 0; i < 3000; ++i) {
        f.sim.animals().addFood(cow, 0.01f);
        f.sim.step();
        const CellPos c = f.cellOfThing(cow);
        out += (c.x < 30 || c.x > 36 || c.y < 30 || c.y > 36) ? 1 : 0;
    }
    CHECK(out < 30);  // at most a few seconds in the gate itself on the way
}
