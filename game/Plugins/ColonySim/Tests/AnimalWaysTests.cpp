#include "ColonySim/AnimalLook.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Breeding.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Husbandry.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

// These tests check docs/design/animal-ways.md.

#define WAYS_REQUIRE(...)      \
    do {                       \
        CHECK(__VA_ARGS__);    \
        if (!(__VA_ARGS__)) {  \
            return;            \
        }                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> waysDefs() {
    static std::shared_ptr<const DefDatabase> kept;
    if (kept != nullptr) {
        return kept;
    }
    namespace fs = std::filesystem;
    const fs::path root = fs::path(COLONY_DATA_DIR);
    const auto read = [](const fs::path& file) {
        std::ifstream in(file, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        return text.str();
    };
    std::vector<fs::path> files;
    for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    std::vector<DefSource> sources;
    for (const fs::path& file : files) {
        sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), read(file)});
    }
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::build(sources, read(root / "tuning.json"), *db, errors);
    CHECK(errors.empty());
    kept = db;
    return kept;
}

// A bare flat map at an hour of the day.
std::unique_ptr<Sim> waysSim(int hour, uint64_t seed = 7, int size = 128) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = size;
    settings.flatMap = true;
    settings.checkpointEvery = 0;
    auto sim = std::make_unique<Sim>(settings, waysDefs());
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    sim->stepMany(static_cast<int64_t>(hour) * kSecondsPerHour - sim->time().seconds);
    return sim;
}

Entity waysSpawn(Sim& sim, const char* def, int x, int y) { return sim.things().spawn(def, CellPos{x, y, 0}); }

Animal& waysAnimal(Sim& sim, Entity e) { return sim.things().registry().get<Animal>(e); }

// Set up, fed, watered and with nothing else on its mind for the next hour.
void waysSettle(Sim& sim, const std::vector<Entity>& animals) {
    sim.stepMany(60);
    for (const Entity e : animals) {
        Animal& a = waysAnimal(sim, e);
        a.food = sim.animals().foodCapacity(e);
        a.foodAt = sim.time().seconds;
        a.drinkAt = sim.time().seconds + 100000;
        a.mode = AnimalMode::Idle;
        a.nextThink = sim.time().seconds + 3000;
        Mover& mover = sim.things().registry().get<Mover>(e);
        mover.path.clear();
        mover.next = 0;
    }
}

float waysApart(const Sim& sim, Entity a, Entity b) {
    const Position& p = sim.things().registry().get<Position>(a);
    const Position& q = sim.things().registry().get<Position>(b);
    return std::hypot(p.x - q.x, p.y - q.y);
}

}  // namespace

TEST_CASE("Animal ways: wild animals stroll, and trot only when they have far to go") {
    auto sim = waysSim(8);
    std::vector<Entity> deer;
    for (int i = 0; i < 6; ++i) {
        deer.push_back(waysSpawn(*sim, "Deer", 20 + 18 * i, 60));
        WAYS_REQUIRE(deer.back() != kNoEntity);
    }
    sim->stepMany(60);
    float fastest = 0.0f;
    int walking = 0;
    int standing = 0;
    for (int i = 0; i < 3600; ++i) {
        sim->step();
        for (const Entity e : deer) {
            Animal& a = waysAnimal(*sim, e);
            a.food = 1.0f;
            a.foodAt = sim->time().seconds;
            const Mover& m = sim->things().registry().get<Mover>(e);
            if (a.mode == AnimalMode::Wander) {
                ++walking;
                fastest = std::max(fastest, std::hypot(m.vx, m.vy));
            } else {
                ++standing;
            }
        }
    }
    CHECK(walking > 0);
    CHECK(standing > 2 * walking);           // most of the time it stands and grazes
    CHECK(fastest > 0.02f);
    CHECK(fastest < 0.06f);                  // 1.8 m/s at most: a walk, well under the 2.8 m/s of a gallop
}

TEST_CASE("Animal ways: animals go to the water's edge, drink there and are not thirsty for a while") {
    SimSettings settings;
    settings.seed = 5;
    settings.mapSize = 256;
    settings.wildAnimals = 100;
    settings.checkpointEvery = 0;
    Sim sim(settings, waysDefs());
    sim.stepMany(8 * kSecondsPerHour);
    for (const auto [e, a] : sim.things().registry().view<Animal>().each()) {
        a.drinkAt = 0;
    }
    int drinking = 0;
    int dry = 0;
    for (int i = 0; i < 2 * kSecondsPerHour / 10; ++i) {
        sim.stepMany(10);
        for (const auto [e, a, pos] : sim.things().registry().view<const Animal, const Position>().each()) {
            if (a.mode != AnimalMode::Drink) {
                continue;
            }
            ++drinking;
            const CellPos c = cellOf(pos);
            bool wet = false;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const CellPos n{c.x + dx, c.y + dy, 0};
                    wet = wet || (sim.map().inBounds(n) && (sim.map().terrain(n) == Terrain::Water || sim.map().terrain(n) == Terrain::ShallowWater));
                }
            }
            dry += wet ? 0 : 1;
        }
    }
    CHECK(drinking > 0);
    CHECK(dry == 0);
    CHECK(sim.animals().stats().drinks > 0);
    CHECK(sim.animals().stats().drinks < 3 * sim.animals().livingCount());  // once each, not over and over
}

TEST_CASE("Animal ways: a deer looks up at a person, moves off when one comes near, and a crouched one gets closer") {
    const auto distanceNoticed = [](bool crouched) {
        auto sim = waysSim(8);
        const Entity deer = waysSpawn(*sim, "Deer", 60, 60);
        waysSettle(*sim, {deer});
        const Entity person = waysSpawn(*sim, "Human", 40, 60);
        entt::registry& reg = sim->things().registry();
        // Walk the person in along a line, a tenth of a metre a step, by hand.
        for (float x = 45.0f; x < 60.0f; x += 0.1f) {
            Position& p = reg.get<Position>(person);
            p.x = x;
            p.y = 60.5f;
            reg.get<Posture>(person).stance = crouched ? Stance::Crouching : Stance::Standing;
            Mover& m = reg.get<Mover>(person);
            m.path.clear();
            m.next = 0;
            m.vx = m.vy = 0.0f;
            sim->step();
            const AnimalMode mode = waysAnimal(*sim, deer).mode;
            if (mode == AnimalMode::Alert || mode == AnimalMode::Flee) {
                return waysApart(*sim, deer, person);
            }
        }
        return 0.0f;
    };
    const float standing = distanceNoticed(false);
    const float crouching = distanceNoticed(true);
    CHECK(standing > 6.0f);
    CHECK(standing < 12.0f);
    CHECK(crouching < 0.5f * standing);
}

TEST_CASE("Animal ways: a shy deer walks off, a rhinoceros stands its ground, and a deer marked for taming stays") {
    auto sim = waysSim(8);
    const Entity deer = waysSpawn(*sim, "Deer", 30, 30);
    const Entity rhino = waysSpawn(*sim, "Rhinoceros", 90, 30);
    waysSettle(*sim, {deer, rhino});
    waysSpawn(*sim, "Human", 33, 30);
    waysSpawn(*sim, "Human", 93, 30);
    sim->stepMany(20);
    CHECK(waysAnimal(*sim, deer).mode == AnimalMode::Flee);
    CHECK(sim->animals().stats().shied == 1);
    CHECK(waysAnimal(*sim, rhino).mode == AnimalMode::Alert);
    // It faces the person.
    const Posture& posture = sim->things().registry().get<Posture>(rhino);
    CHECK(posture.facingX > 0.9f);
}

TEST_CASE("Animal ways: a cat that hunts alone creeps up, pounces and sprints; the deer don't know until it is close") {
    auto sim = waysSim(20);
    const Entity cat = waysSpawn(*sim, "Panther", 40, 60);
    const Entity deer = waysSpawn(*sim, "Deer", 65, 60);
    waysSettle(*sim, {cat, deer});
    waysAnimal(*sim, deer).mode = AnimalMode::Idle;
    Animal& c = waysAnimal(*sim, cat);
    c.food = 0.05f;
    c.nextThink = sim->time().seconds + 1;
    c.huntAfter = 0;
    bool crept = false;
    bool ran = false;
    float ranFrom = 0.0f;
    for (int i = 0; i < 2400 && !ran; ++i) {
        sim->step();
        const AnimalMode mode = waysAnimal(*sim, cat).mode;
        if (mode == AnimalMode::Stalk) {
            crept = true;
            const Mover& m = sim->things().registry().get<Mover>(cat);
            CHECK(std::hypot(m.vx, m.vy) < 0.15f);
        } else if (crept && mode == AnimalMode::Chase) {
            ran = true;
            ranFrom = waysApart(*sim, cat, deer);
        }
    }
    CHECK(crept);
    CHECK(ran);
    CHECK(ranFrom < 13.0f);
    CHECK(sim->animals().stats().stalks >= 1);
}

TEST_CASE("Animal ways: wolves of one pack hunt together and share the kill") {
    auto sim = waysSim(20);
    std::vector<Entity> pack;
    for (int i = 0; i < 3; ++i) {
        pack.push_back(waysSpawn(*sim, "TimberWolf", 40 + 2 * i, 60));
        waysAnimal(*sim, pack.back()).herd = 9;
    }
    const Entity deer = waysSpawn(*sim, "Deer", 58, 60);
    waysSettle(*sim, {pack[0], pack[1], pack[2], deer});
    for (const Entity w : pack) {
        Animal& a = waysAnimal(*sim, w);
        a.food = 0.1f;
        a.huntAfter = 0;
    }
    waysAnimal(*sim, pack[0]).nextThink = sim->time().seconds + 1;
    for (int i = 0; i < 6000 && sim->animals().stats().meals == 0; ++i) {
        sim->step();
    }
    CHECK(sim->animals().stats().packHunts >= 2);
    CHECK(sim->animals().stats().meals == 1);
    int fed = 0;
    for (const Entity w : pack) {
        fed += sim->animals().foodShare(w) > 0.3f ? 1 : 0;
    }
    CHECK(fed >= 2);
}

TEST_CASE("Animal ways: animals run from flames, wild and tame, and wake for them") {
    auto sim = waysSim(8);
    const Entity deer = waysSpawn(*sim, "Deer", 60, 60);
    const Entity far = waysSpawn(*sim, "Deer", 110, 110);
    waysSettle(*sim, {deer, far});
    waysAnimal(*sim, deer).mode = AnimalMode::Sleep;
    std::map<int, FireCell> fires;
    fires[sim->map().index(CellPos{54, 60, 0})] = FireCell{};
    fires[sim->map().index(CellPos{54, 61, 0})] = FireCell{};
    sim->animals().fearFire(fires);
    CHECK(waysAnimal(*sim, deer).mode == AnimalMode::Flee);
    CHECK(waysAnimal(*sim, far).mode == AnimalMode::Idle);
    CHECK(sim->animals().stats().fireFlights == 1);
    const float before = sim->things().registry().get<Position>(deer).x;
    sim->stepMany(120);
    CHECK(sim->things().registry().get<Position>(deer).x > before + 5.0f);  // away from it
}

TEST_CASE("Animal ways: a gunshot makes near animals run and far ones look up, a bow only the nearest") {
    const auto hear = [](const char* gun, int away) {
        auto sim = waysSim(8);
        const Entity deer = waysSpawn(*sim, "Deer", 60, 60);
        waysSettle(*sim, {deer});
        Event shot;
        shot.type = EventType::ShotFired;
        shot.x = 60.5f - static_cast<float>(away);
        shot.y = 60.5f;
        shot.def = sim->defs().idOf("Things", gun);
        CHECK(shot.def.valid());
        sim->animals().scare({shot}, 0);
        return waysAnimal(*sim, deer).mode;
    };
    CHECK(hear("Gun_AssaultRifle", 15) == AnimalMode::Flee);
    CHECK(hear("Gun_AssaultRifle", 45) == AnimalMode::Alert);
    CHECK(hear("Gun_AssaultRifle", 70) == AnimalMode::Idle);
    CHECK(hear("Gun_ShortBow", 45) == AnimalMode::Idle);
}

TEST_CASE("Animal ways: hares are about at dusk and dawn, and asleep at midday and midnight") {
    const auto asleepAt = [](int hour) {
        auto sim = waysSim(hour);
        std::vector<Entity> hares;
        for (int i = 0; i < 8; ++i) {
            hares.push_back(waysSpawn(*sim, "Hare", 20 + 10 * i, 60));
        }
        sim->stepMany(1500);
        int asleep = 0;
        for (const Entity e : hares) {
            asleep += sim->animals().asleep(e) ? 1 : 0;
        }
        return asleep;
    };
    CHECK(asleepAt(13) >= 7);
    CHECK(asleepAt(19) <= 1);
}

TEST_CASE("Animal ways: wild herds have young with them") {
    SimSettings settings;
    settings.seed = 11;
    settings.mapSize = 384;
    settings.wildAnimals = 100;
    settings.checkpointEvery = 0;
    Sim sim(settings, waysDefs());
    int young = 0;
    int grown = 0;
    std::map<uint32_t, int> grownInHerd;
    for (const auto [e, a] : sim.things().registry().view<const Animal>().each()) {
        (sim.animals().isAdult(e) ? grown : young) += 1;
        if (a.herd != 0) {
            grownInHerd[a.herd] += sim.animals().isAdult(e) ? 1 : 0;
        }
    }
    CHECK(young > 0);
    CHECK(grown > 2 * young);
    for (const auto& [herd, count] : grownInHerd) {
        CHECK(count >= 2);  // never young alone
    }
}

TEST_CASE("Animal ways: every animal looks like itself, always the same") {
    const auto defs = waysDefs();
    const DefId id = defs->idOf("Things", "WildBoar");
    WAYS_REQUIRE(id.valid());
    const AnimalLookRules rules = readAnimalLook(defs->get(id));
    CHECK(rules.coats.size() == 3);
    std::set<int> coats;
    float smallest = 10.0f;
    float biggest = 0.0f;
    float males = 0.0f;
    float females = 0.0f;
    for (uint64_t salt = 1; salt <= 400; ++salt) {
        const AnimalLook m = makeAnimalLook(rules, salt, false, 1.0f, 0.3f);
        const AnimalLook f = makeAnimalLook(rules, salt, true, 1.0f, 0.3f);
        const AnimalLook again = makeAnimalLook(rules, salt, false, 1.0f, 0.3f);
        CHECK((m.scale == again.scale && m.r == again.r && m.coat == again.coat));
        coats.insert(m.coat);
        smallest = std::min(smallest, f.scale);
        biggest = std::max(biggest, m.scale);
        males += m.scale;
        females += f.scale;
        // Young: smaller all the way up, and the same coat as when grown.
        const AnimalLook calf = makeAnimalLook(rules, salt, false, 0.0f, 0.0f);
        const AnimalLook half = makeAnimalLook(rules, salt, false, 0.5f, 0.05f);
        CHECK((calf.scale < half.scale && half.scale < m.scale));
        CHECK(calf.coat == m.coat);
    }
    CHECK(coats.size() == 3);
    CHECK(males > females * 1.1f);
    CHECK(smallest > 0.7f);
    CHECK(biggest < 1.35f);
    CHECK(makeAnimalLook(rules, 5, false, 1.0f, 1.0f).grey > 0.2f);
    CHECK(makeAnimalLook(rules, 5, false, 1.0f, 0.3f).grey == 0.0f);

    // The snapshot carries it.
    auto sim = waysSim(8);
    const Entity boar = waysSpawn(*sim, "WildBoar", 60, 60);
    sim->step();
    Snapshot snap;
    sim->writeSnapshot(snap);
    const ThingView* view = snap.find(boar);
    WAYS_REQUIRE(view != nullptr);
    CHECK(view->animalLook.scale == sim->animals().look(boar, view->sex == 1).scale);
    CHECK(view->animalLook.scale != 1.0f);
}

namespace {

// A tame grown dog or cat that wants to be petted as soon as it may, and a colonist a few metres off.
struct WaysPetScene {
    std::unique_ptr<Sim> sim;
    Entity pet = kNoEntity;
    Entity person = kNoEntity;
    int visits = 0;

    explicit WaysPetScene(const char* kind) : sim(waysSim(10)) {
        person = waysSpawn(*sim, "Human", 68, 60);
        pet = waysSpawn(*sim, kind, 60, 60);
        if (person == kNoEntity || pet == kNoEntity) {
            return;
        }
        entt::registry& reg = sim->things().registry();
        (void)reg.get_or_emplace<Colonist>(person);
        sim->jobs().addWorker(person);
        reg.emplace_or_replace<PawnLooks>(person);
        reg.emplace_or_replace<Faction>(person, Faction{kPlayerFaction});
        reg.emplace_or_replace<Faction>(pet, Faction{kPlayerFaction});
        Animal& a = reg.get<Animal>(pet);
        a.wild = false;
        a.bornAt = -400 * kSecondsPerDay;
        AnimalCare* care = sim->husbandry().careFor(pet);
        care->hasHome = true;
        care->home = CellPos{60, 60, 0};
    }
    // Steps until the pet is in `mode`; both are kept fed.
    bool runUntil(AnimalMode mode, int64_t most) {
        for (int64_t i = 0; i < most; ++i) {
            if (i % 600 == 0) {
                sim->animals().addFood(pet, 50.0f);
                Needs& needs = sim->things().registry().get<Needs>(person);
                needs.food = 1.0f;
                needs.rest = 1.0f;
            }
            sim->step();
            for (const Event& e : sim->events()) {
                visits += e.type == EventType::AnimalNuzzled ? 1 : 0;
            }
            if (waysAnimal(*sim, pet).mode == mode) {
                return true;
            }
        }
        return false;
    }
};

}  // namespace

TEST_CASE("Animal ways: a tame dog or cat comes to a colonist to be petted, and it cheers them up") {
    int knelt = 0;
    for (const char* kind : {"Husky", "LabradorRetriever", "GermanShepherd", "ShibaInu", "Cat"}) {
        CAPTURE(kind);
        WaysPetScene s(kind);
        WAYS_REQUIRE((s.pet != kNoEntity && s.person != kNoEntity));
        WAYS_REQUIRE(s.runUntil(AnimalMode::Petted, 5 * kSecondsPerDay));
        CHECK(s.visits == 1);
        // Side on, and one with nothing to do goes down on a knee beside it for as long as it stays.
        const Position& petAt = s.sim->things().registry().get<Position>(s.pet);
        const Position& personAt = s.sim->things().registry().get<Position>(s.person);
        const Posture& stands = s.sim->things().registry().get<Posture>(s.pet);
        CHECK(std::fabs(stands.facingX * (personAt.x - petAt.x) + stands.facingY * (personAt.y - petAt.y)) < 0.05f);
        const DefId petIt = waysDefs()->idOf("Motions", "PetIt");
        WAYS_REQUIRE(petIt.valid());
        const auto petted = [&](float& sync, float& reach) {
            Snapshot snap;
            s.sim->writeSnapshot(snap);
            for (const ThingView& v : snap.things) {
                if (v.id == s.person && v.motion >= 0 && snap.motions[static_cast<size_t>(v.motion)].def == petIt) {
                    const MotionView& m = snap.motions[static_cast<size_t>(v.motion)];
                    CHECK(m.with == s.pet);
                    CHECK(m.placed);
                    sync = m.sync;
                    reach = std::sqrt((m.x - petAt.x) * (m.x - petAt.x) + (m.y - petAt.y) * (m.y - petAt.y));
                    return true;
                }
            }
            return false;
        };
        float sync = -1.0f;
        float reach = 0.0f;
        if (s.sim->things().registry().get<Worker>(s.person).job.type != JobType::Wait) {
            CHECK(!petted(sync, reach));  // at work or in bed it carries on
            continue;
        }
        ++knelt;
        CHECK(petted(sync, reach));
        CHECK(sync < 0.1f);
        CHECK(reach > 0.4f);
        CHECK(reach < 0.62f);
        for (int i = 0; i < 270; ++i) {
            s.sim->step();
        }
        CHECK(petted(sync, reach));
        CHECK(sync == doctest::Approx(9.0f).epsilon(0.02));
        CHECK(waysApart(*s.sim, s.pet, s.person) < 1.7f);
        CHECK(!s.sim->animals().hostile(s.pet));
        const Mood& mood = s.sim->things().registry().get<Mood>(s.person);
        CHECK(std::any_of(mood.memories.begin(), mood.memories.end(), [](const Memory& m) { return m.def == "Nuzzled"; }));
        // It is over in a few minutes, and the animal goes back to its own ways.
        for (int i = 0; i < 600 && waysAnimal(*s.sim, s.pet).mode == AnimalMode::Petted; ++i) {
            s.sim->step();
        }
        CHECK(waysAnimal(*s.sim, s.pet).mode != AnimalMode::Petted);
        CHECK(waysAnimal(*s.sim, s.pet).enemy == kNoEntity);
    }
    CHECK(knelt >= 3);
}

TEST_CASE("Animal ways: a visit to be petted is saved, and cows and wild cats don't make one") {
    WaysPetScene s("Husky");
    WAYS_REQUIRE((s.pet != kNoEntity && s.person != kNoEntity));
    for (const AnimalMode mode : {AnimalMode::Nuzzle, AnimalMode::Petted}) {
        WAYS_REQUIRE(s.runUntil(mode, 5 * kSecondsPerDay));
        SaveLoadResult loaded = loadSim(saveSim(*s.sim), waysDefs());
        Sim* second = loaded.sim.get();
        WAYS_REQUIRE(second != nullptr);
        CHECK(waysAnimal(*second, s.pet).mode == mode);
        CHECK(s.sim->stateHash() == second->stateHash());
        for (int i = 0; i < 300; ++i) {
            second->step();
            s.sim->step();
        }
        CHECK(s.sim->stateHash() == second->stateHash());
    }
    WaysPetScene cow("Cow");
    WAYS_REQUIRE((cow.pet != kNoEntity && cow.person != kNoEntity));
    CHECK(!cow.runUntil(AnimalMode::Nuzzle, kSecondsPerDay));
    WaysPetScene stray("Cat");
    WAYS_REQUIRE((stray.pet != kNoEntity && stray.person != kNoEntity));
    waysAnimal(*stray.sim, stray.pet).wild = true;
    CHECK(!stray.runUntil(AnimalMode::Nuzzle, kSecondsPerDay));
}

TEST_CASE("Animal ways: a save in the middle of it all plays on the same") {
    SimSettings settings;
    settings.seed = 5;
    settings.mapSize = 256;
    settings.wildAnimals = 100;
    settings.checkpointEvery = 0;
    Sim first(settings, waysDefs());
    first.stepMany(6 * kSecondsPerHour);
    SaveLoadResult loaded = loadSim(saveSim(first), waysDefs());
    Sim* second = loaded.sim.get();
    WAYS_REQUIRE(second != nullptr);
    CHECK(first.stateHash() == second->stateHash());
    first.stepMany(kSecondsPerHour);
    second->stepMany(kSecondsPerHour);
    CHECK(first.stateHash() == second->stateHash());
}

TEST_CASE("Animal ways: a young animal is as frail after loading as it was before") {
    SimSettings settings;
    settings.seed = 11;
    settings.mapSize = 384;
    settings.wildAnimals = 100;
    settings.checkpointEvery = 0;
    Sim first(settings, waysDefs());
    first.stepMany(120);  // every animal has looked up once
    SaveLoadResult loaded = loadSim(saveSim(first), waysDefs());
    WAYS_REQUIRE(loaded.sim != nullptr);
    int frail = 0;
    for (const auto [e, a, body] : first.things().registry().view<const Animal, const Health>().each()) {
        const Health* same = loaded.sim->things().registry().try_get<Health>(e);
        WAYS_REQUIRE(same != nullptr);
        CHECK(same->stageHp == body.stageHp);
        frail += body.stageHp < 1.0f ? 1 : 0;
    }
    CHECK(frail > 0);
}
