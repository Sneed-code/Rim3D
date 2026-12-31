#include "ColonySim/Animals.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Farming.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Wildlife.h"

#include <doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// Wild animals that live by themselves (docs/design/wildlife.md).

using namespace colony;

#define WILDLIFE_REQUIRE(...)                                   \
    do {                                                        \
        const bool wildlifeOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                     \
        CHECK(wildlifeOk);                                      \
        if (!wildlifeOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

// The game's defs, with some texts swapped in one Rules file.
std::shared_ptr<const DefDatabase> wildlifeDefs(const std::string& name = std::string(),
                                                const std::vector<std::pair<std::string, std::string>>& swaps = {}) {
    namespace fs = std::filesystem;
    static std::shared_ptr<const DefDatabase> plain;
    if (name.empty() && plain) {
        return plain;
    }
    const auto read = [](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        return text.str();
    };
    std::vector<DefSource> sources;
    std::error_code ec;
    for (const fs::directory_entry& kindDir : fs::directory_iterator(fs::path(COLONY_DATA_DIR) / "defs", ec)) {
        if (!kindDir.is_directory()) {
            continue;
        }
        for (const fs::directory_entry& file : fs::directory_iterator(kindDir.path(), ec)) {
            if (file.path().extension() != ".json") {
                continue;
            }
            std::string body = read(file.path());
            if (file.path().filename() == name) {
                for (const auto& [from, to] : swaps) {
                    const size_t at = body.find(from);
                    CHECK_MESSAGE(at != std::string::npos, from);
                    if (at != std::string::npos) {
                        body.replace(at, from.size(), to);
                    }
                }
            }
            sources.push_back({kindDir.path().filename().string(), file.path().filename().string(), std::move(body)});
        }
    }
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::build(sources, read(fs::path(COLONY_DATA_DIR) / "tuning.json"), *db, errors);
    CHECK(errors.empty());
    if (name.empty()) {
        plain = db;
    }
    return db;
}

SimSettings wildlifeSettings(int size, int wild, uint64_t seed = 42) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = size;
    s.wildAnimals = wild;
    s.checkpointEvery = 0;
    return s;
}

SimSettings wildlifeFlat(int size, int wild) {
    SimSettings s = wildlifeSettings(size, wild);
    s.flatMap = true;
    return s;
}

// A sim on a world, whose map is as small as can be: for its numbers.
Sim wildlifeCountry(uint64_t seed, const std::shared_ptr<const DefDatabase>& defs) {
    SimSettings s = wildlifeSettings(64, 100, seed);
    s.world.enabled = true;
    return Sim(s, defs);
}

void wildlifeKillAll(Sim& sim) {
    std::vector<Entity> all;
    for (const Entity e : sim.things().registry().view<const Animal>()) {
        all.push_back(e);
    }
    for (const Entity e : all) {
        sim.things().destroy(e);
    }
}

double wildlifeHeads(WildlifeSystem& w, bool predators) {
    double heads = 0.0;
    for (size_t k = 0; k < w.kinds().size(); ++k) {
        heads += w.kinds()[k].predator == predators ? w.heads(w.tile(), static_cast<int>(k)) : 0.0;
    }
    return heads;
}

double wildlifeNatural(WildlifeSystem& w, bool predators) {
    double heads = 0.0;
    for (size_t k = 0; k < w.kinds().size(); ++k) {
        heads += w.kinds()[k].predator == predators ? w.naturalHeads(w.tile(), static_cast<int>(k)) : 0.0;
    }
    return heads;
}

// The commonest plant eater of the country.
int wildlifeCommonest(WildlifeSystem& w) {
    int best = 0;
    for (size_t k = 0; k < w.kinds().size(); ++k) {
        if (!w.kinds()[k].predator && w.naturalHeads(w.tile(), static_cast<int>(k)) > w.naturalHeads(w.tile(), best)) {
            best = static_cast<int>(k);
        }
    }
    return best;
}

Entity wildlifePut(Sim& sim, const char* def, CellPos c) {
    const Entity e = sim.things().spawn(def, c);
    if (e != kNoEntity) {
        sim.stepMany(60);  // its first look sets it up
        sim.things().registry().get<Animal>(e).staysUntil = sim.time().seconds + 1000 * kSecondsPerDay;  // it doesn't walk off in the middle of a test
    }
    return e;
}

void wildlifeSetFood(Sim& sim, Entity e, float food) {
    Animal& a = sim.things().registry().get<Animal>(e);
    a.food = food;
    a.nextThink = 0;
    a.drinkAt = sim.time().seconds + 10 * kSecondsPerDay;
}

void wildlifeClearPlants(Sim& sim) {
    for (int i = 0; i < sim.map().width() * sim.map().height(); ++i) {
        sim.plants().remove(sim.map().cellAt(i));
    }
}

}  // namespace

TEST_CASE("Wildlife: left alone, the country keeps its animals for ten years") {
    for (const uint64_t seed : {42, 7, 99}) {
        Sim sim = wildlifeCountry(seed, wildlifeDefs());
        WildlifeSystem& w = sim.wildlife();
        WILDLIFE_REQUIRE(w.active());
        wildlifeKillAll(sim);
        const double eaters = wildlifeNatural(w, false);
        const double hunters = wildlifeNatural(w, true);
        for (int64_t day = 0; day <= 10 * kDaysPerYear; ++day) {
            w.step(day);
            if (day % 7 == 0) {
                CHECK(wildlifeHeads(w, false) > 0.6 * eaters);
                CHECK(wildlifeHeads(w, false) < 1.5 * eaters);
                CHECK(wildlifeHeads(w, true) > 0.55 * hunters);
                CHECK(wildlifeHeads(w, true) < 1.6 * hunters);
            }
        }
        // Every kind that belongs here is still here.
        for (size_t k = 0; k < w.kinds().size(); ++k) {
            const double natural = w.naturalHeads(w.tile(), static_cast<int>(k));
            if (natural >= 8.0) {
                CHECK_MESSAGE(w.heads(w.tile(), static_cast<int>(k)) > 0.4 * natural, sim.defs().get(w.kinds()[k].def).defName());
            }
        }
    }
}

TEST_CASE("Wildlife: a kind hunted too hard dies out here, and comes back when it is left alone") {
    Sim sim = wildlifeCountry(42, wildlifeDefs());
    WildlifeSystem& w = sim.wildlife();
    wildlifeKillAll(sim);
    std::vector<Event> events;
    w.setEventLog(&events);
    const int kind = wildlifeCommonest(w);
    const double natural = w.naturalHeads(w.tile(), kind);
    WILDLIFE_REQUIRE(natural >= 8.0);
    // A few a season do no harm.
    int64_t day = 0;
    for (; day < kDaysPerYear; ++day) {
        w.step(day);
        if (day % 5 == 0) {
            w.setHeads(w.tile(), kind, w.heads(w.tile(), kind) - 1.0);
        }
    }
    CHECK(w.heads(w.tile(), kind) > 0.55 * natural);
    CHECK(std::none_of(events.begin(), events.end(), [](const Event& e) { return e.message.find("herds") == std::string::npos; }));
    // An eighth of them every day is far more than are born.
    for (const int64_t until = day + 40; day < until; ++day) {
        w.step(day);
        w.setHeads(w.tile(), kind, w.heads(w.tile(), kind) - natural / 8.0);
    }
    CHECK(w.heads(w.tile(), kind) < 0.1 * natural);
    const auto told = [&](const char* message) {
        return std::count_if(events.begin(), events.end(), [&](const Event& e) {
            return e.type == EventType::WildlifeNews && e.message == message && e.def == w.kinds()[static_cast<size_t>(kind)].def;
        });
    };
    CHECK(told("few left") + told("nearly gone") + told("gone") >= 1);
    CHECK(told("few left") + told("nearly gone") + told("gone") <= 3);
    const double low = w.heads(w.tile(), kind);
    // Not back in a week, but in some years.
    for (const int64_t until = day + 7; day < until; ++day) {
        w.step(day);
    }
    CHECK(w.heads(w.tile(), kind) < 0.45 * natural);
    CHECK(w.heads(w.tile(), kind) >= low);
    for (const int64_t until = day + 3 * kDaysPerYear; day < until; ++day) {
        w.step(day);
    }
    CHECK(w.heads(w.tile(), kind) > 0.7 * natural);
    CHECK(told("back") == 1);
}

TEST_CASE("Wildlife: what is killed on the map is gone from the country, what walks off it is not") {
    Sim sim(wildlifeSettings(256, 100), wildlifeDefs());
    WildlifeSystem& w = sim.wildlife();
    sim.stepMany(kSecondsPerHour + 1);
    const auto rowOnMap = [&] {
        int all = 0;
        for (const WildRow& r : w.rows()) {
            all += r.onMap;
        }
        return all;
    };
    const auto whole = [&] { return wildlifeHeads(w, false) + wildlifeHeads(w, true); };
    WILDLIFE_REQUIRE(rowOnMap() > 10);
    std::vector<Entity> game;
    for (const auto [e, a] : sim.things().registry().view<const Animal>().each()) {
        if (a.wild) {
            game.push_back(e);
        }
    }
    std::sort(game.begin(), game.end());
    const double before = whole();
    const uint64_t born = sim.animals().stats().born;
    const uint64_t kills = sim.animals().stats().kills;
    for (int i = 0; i < 6; ++i) {
        sim.health().kill(game[static_cast<size_t>(i)], DeathCause::BloodLoss);
    }
    sim.stepMany(kSecondsPerHour);
    if (sim.animals().stats().kills == kills && sim.animals().stats().born == born) {
        CHECK(whole() == doctest::Approx(before - 6.0));
    }
    // One that walks off is still one of the country's.
    const double after = whole();
    const uint64_t left = sim.animals().stats().left;
    const Entity walker = game[8];
    const Position at = sim.things().registry().get<Position>(walker);
    CHECK(sim.animals().sendHerd(walker, CellPos{at.x < 128.0f ? 0 : 255, static_cast<int>(at.y), 0}, TrekWhy::Leave));
    for (int hour = 0; hour < 20 && sim.animals().stats().left == left; ++hour) {
        sim.stepMany(kSecondsPerHour);
    }
    CHECK(sim.animals().stats().left > left);
    if (sim.time().day() == 0 && sim.animals().stats().kills == kills) {
        CHECK(whole() == doctest::Approx(after));
    }
}

TEST_CASE("Wildlife: herds come and go, the map keeps its share, and it feeds them") {
    Sim sim(wildlifeSettings(256, 100), wildlifeDefs());
    const int start = static_cast<int>(sim.animals().livingCount());
    const size_t plants = sim.plants().count();
    int least = 1000;
    int64_t sum = 0;
    int most = 0;
    for (int day = 0; day < 20; ++day) {
        sim.stepMany(kSecondsPerDay);
        least = std::min(least, static_cast<int>(sim.animals().livingCount()));
        most = std::max(most, static_cast<int>(sim.animals().livingCount()));
        sum += static_cast<int64_t>(sim.animals().livingCount());
    }
    const AnimalStats& s = sim.animals().stats();
    INFO("start ", start, " least ", least, " most ", most, " arrived ", s.arrived, " left ", s.left, " born ", s.born, " kills ", s.kills);
    CHECK(s.arrived > 0);
    CHECK(s.left > 0);
    CHECK(s.treks > 0);
    CHECK(least > 0);
    CHECK(sum / 20 > start / 2);
    CHECK(sum / 20 < start * 2);
    CHECK(most < start * 3);
    CHECK(sim.plants().count() > plants / 2);  // it doesn't go bare
}

TEST_CASE("Wildlife: saving and loading keeps the numbers, the long walks and the unrest") {
    SimSettings settings = wildlifeSettings(192, 300, 22);
    settings.world.enabled = true;
    Sim original(settings, wildlifeDefs());
    original.stepMany(9 * kSecondsPerHour);
    std::vector<Entity> animals;
    for (const Entity e : original.things().registry().view<const Animal>()) {
        animals.push_back(e);
    }
    std::sort(animals.begin(), animals.end());
    WILDLIFE_REQUIRE(!animals.empty());
    CHECK(original.animals().sendHerd(animals[0], CellPos{100, 100, 0}, TrekWhy::Roam));
    original.submit(SpawnThingCommand{"Human", CellPos{64, 64, 0}});
    original.stepMany(1300);
    const std::vector<uint8_t> bytes = saveSim(original);
    SaveLoadResult loaded = loadSim(bytes, wildlifeDefs());
    WILDLIFE_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == original.stateHash());
    CHECK(saveSim(*loaded.sim) == bytes);
    CHECK(loaded.sim->wildlife().rows().size() == original.wildlife().rows().size());
    original.stepMany(18 * kSecondsPerHour);  // over midnight, so a day of the numbers too
    loaded.sim->stepMany(18 * kSecondsPerHour);
    CHECK(loaded.sim->stateHash() == original.stateHash());
}

TEST_CASE("Wildlife: animals keep away from where people are busy") {
    Sim sim(wildlifeFlat(256, 1), wildlifeDefs());
    sim.stepMany(9 * kSecondsPerHour);
    wildlifeKillAll(sim);
    const Entity deer = wildlifePut(sim, "Deer", CellPos{128, 128, 0});
    WILDLIFE_REQUIRE(deer != kNoEntity);
    CHECK(sim.animals().unrestAt(128.0f, 128.0f) == 0);
    for (int i = 0; i < 6; ++i) {  // out of its sight, in the squares round it
        sim.things().spawn("Human", CellPos{110 + (i % 2) * 38, 112 + i * 7, 0});
    }
    const auto loud = [&] {
        const Position& p = sim.things().registry().get<Position>(deer);
        return sim.animals().unrestAt(p.x, p.y);
    };
    int worst = 0;
    int last = 0;
    for (int hour = 0; hour < 10; ++hour) {
        wildlifeSetFood(sim, deer, 1.0f);
        sim.stepMany(kSecondsPerHour);
        last = loud();
        worst = std::max(worst, sim.animals().unrestAt(128.0f, 128.0f));
    }
    CHECK(worst > 250);
    CHECK(last < worst);
    CHECK(last < 500);
    // It dies down when they have gone.
    std::vector<Entity> people;
    for (const Entity e : sim.things().registry().view<const Posture>()) {
        if (!sim.things().registry().all_of<Animal>(e)) {
            people.push_back(e);
        }
    }
    for (const Entity e : people) {
        sim.things().destroy(e);
    }
    const int was = sim.animals().unrestAt(128.0f, 128.0f);
    sim.stepMany(kSecondsPerDay);
    CHECK(sim.animals().unrestAt(128.0f, 128.0f) < was / 3);
}

TEST_CASE("Wildlife: a hungry herd comes for a ripening field, but not through a fence") {
    for (const bool fenced : {false, true}) {
        const auto defs = wildlifeDefs("AnimalRules.json", {{"\"cropGraceDays\": 6", "\"cropGraceDays\": 0"}, {"\"cropChance\": 0.12", "\"cropChance\": 1"}});
        Sim sim(wildlifeFlat(96, 1), defs);
        sim.stepMany(9 * kSecondsPerHour);
        wildlifeKillAll(sim);
        wildlifeClearPlants(sim);
        sim.submit(CreateGrowingZoneCommand{CellRect{40, 40, 45, 45, 0}, "Plant_Rice"});
        sim.step();
        const DefId rice = sim.defs().idOf("Things", "Plant_Rice");
        for (int y = 40; y <= 45; ++y) {
            for (int x = 40; x <= 45; ++x) {
                WILDLIFE_REQUIRE(sim.plants().place(CellPos{x, y, 0}, rice, 0.8f));
            }
        }
        if (fenced) {
            for (int i = 38; i <= 47; ++i) {
                for (const CellPos c : {CellPos{i, 38, 0}, CellPos{i, 47, 0}, CellPos{38, i, 0}, CellPos{47, i, 0}}) {
                    if (sim.map().buildingAt(c) == kNoEntity) {
                        WILDLIFE_REQUIRE(sim.things().spawn("Fence", c) != kNoEntity);
                    }
                }
            }
        }
        const Entity deer = wildlifePut(sim, "Deer", CellPos{70, 42, 0});
        WILDLIFE_REQUIRE(deer != kNoEntity);
        bool told = false;
        for (int i = 0; i < 6 * kSecondsPerHour; ++i) {
            if (i % 1200 == 0) {
                wildlifeClearPlants(sim);  // nothing else to eat
                for (int y = 40; y <= 45; ++y) {
                    for (int x = 40; x <= 45; ++x) {
                        sim.plants().place(CellPos{x, y, 0}, rice, 0.8f);
                    }
                }
                wildlifeSetFood(sim, deer, 0.1f);
            }
            sim.step();
            told = told || std::any_of(sim.events().begin(), sim.events().end(),
                                       [](const Event& e) { return e.type == EventType::WildlifeNews && e.message == "in the crops"; });
        }
        CHECK((sim.animals().stats().crops > 0) == !fenced);
        CHECK(told == !fenced);
    }
}

TEST_CASE("Wildlife: predators come to a carcass, and eat it down") {
    Sim sim(wildlifeFlat(96, 1), wildlifeDefs());
    sim.stepMany(18 * kSecondsPerHour);
    wildlifeKillAll(sim);
    const Entity dead = wildlifePut(sim, "Muffalo", CellPos{30, 48, 0});
    WILDLIFE_REQUIRE(dead != kNoEntity);
    sim.health().kill(dead, DeathCause::BloodLoss);
    const Entity wolf = wildlifePut(sim, "TimberWolf", CellPos{70, 48, 0});
    WILDLIFE_REQUIRE(wolf != kNoEntity);
    CHECK(sim.animals().meatLeft(dead) == 1.0f);
    wildlifeSetFood(sim, wolf, 0.3f);
    sim.stepMany(3 * kSecondsPerHour);
    CHECK(sim.animals().stats().scavenged == 1);
    CHECK(sim.things().registry().get<Animal>(wolf).food > 0.5f);
    CHECK(sim.animals().meatLeft(dead) < 1.0f);
    CHECK(sim.animals().meatLeft(dead) > 0.3f);  // a wolf can't finish a muffalo
}

TEST_CASE("Wildlife: calves are born to herds on the map") {
    const auto defs = wildlifeDefs("WildlifeRules.json", {{"\"growth\": 0.045", "\"growth\": 1.5"}, {"\"stayDays\": 9", "\"stayDays\": 900"}});
    Sim sim(wildlifeSettings(256, 200), defs);
    const auto babies = [&] {
        int n = 0;
        for (const auto [e, a] : sim.things().registry().view<const Animal>().each()) {
            n += a.wild && sim.animals().lifeStage(e) == 0 && sim.time().seconds - a.bornAt < kSecondsPerDay ? 1 : 0;
        }
        return n;
    };
    for (int hour = 0; hour < 30 && sim.animals().stats().born == 0; ++hour) {
        sim.stepMany(kSecondsPerHour);
    }
    CHECK(sim.animals().stats().born > 0);
    CHECK(babies() > 0);
}

TEST_CASE("Wildlife: a caiman's meal comes out of the fish of the water it lies in") {
    Sim sim(wildlifeSettings(128, 1), wildlifeDefs());
    sim.stepMany(16 * kSecondsPerHour);
    wildlifeKillAll(sim);
    const Map& map = sim.map();
    CellPos bank;
    bool found = false;
    for (int i = 0; i < map.width() * map.height() && !found; ++i) {
        const CellPos c = map.cellAt(i);
        const CellPos water{c.x + 3, c.y, 0};
        found = map.walkable(c) && map.terrain(c) == Terrain::Soil && map.inBounds(water) && map.terrain(water) == Terrain::ShallowWater;
        bank = c;
    }
    if (!found) {
        MESSAGE("no water on this map");
        return;
    }
    float asked = 0.0f;
    sim.animals().setFishing([&](CellPos, float wanted) {
        asked += wanted;
        return wanted * 0.5f;
    });
    const Entity caiman = wildlifePut(sim, "Alligator", bank);
    WILDLIFE_REQUIRE(caiman != kNoEntity);
    wildlifeSetFood(sim, caiman, 0.4f);
    sim.things().registry().get<Animal>(caiman).drinkAt = sim.time().seconds;
    sim.stepMany(2 * kSecondsPerHour);
    CHECK(asked > 0.0f);
    CHECK(sim.things().registry().get<Animal>(caiman).food > 0.4f);
}

TEST_CASE("Wildlife: wild plants grow back on open ground, not on floors or in fields") {
    Sim sim(wildlifeFlat(64, 0), wildlifeDefs());
    sim.stepMany(5 * kSecondsPerHour);
    const size_t natural = sim.plants().count();
    WILDLIFE_REQUIRE(natural > 200);
    wildlifeClearPlants(sim);
    sim.submit(CreateGrowingZoneCommand{CellRect{10, 10, 25, 25, 0}, "Plant_Rice"});
    sim.stepMany(6 * kSecondsPerDay);
    CHECK(sim.plants().count() > natural * 6 / 10);
    CHECK(sim.plants().count() < natural * 13 / 10);
    int inField = 0;
    for (int y = 10; y <= 25; ++y) {
        for (int x = 10; x <= 25; ++x) {
            inField += sim.plants().has(CellPos{x, y, 0}) ? 1 : 0;
        }
    }
    CHECK(inField == 0);
    // And it stays covered, where before the grass died of age and left bare ground.
    sim.stepMany(20 * kSecondsPerDay);
    CHECK(sim.plants().count() > natural * 6 / 10);
}
