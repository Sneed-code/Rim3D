#include "ColonySim/Clock.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Replay.h"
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
#include <utility>
#include <vector>

using namespace colony;

#define NARRATOR_REQUIRE(...)                                   \
    do {                                                        \
        const bool narratorOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                     \
        CHECK(narratorOk);                                      \
        if (!narratorOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

// The game's real data. These tests check docs/design/narrator.md.
std::shared_ptr<const DefDatabase> narratorTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const fs::path root = fs::path(COLONY_DATA_DIR);
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        std::vector<DefSource> sources;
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

// A flat map with the Crashlanded colonists in the middle.
std::unique_ptr<Sim> narratorTestSim(uint64_t seed = 5, int size = 96) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = size;
    settings.flatMap = true;
    settings.scenario = "Crashlanded";
    return std::make_unique<Sim>(settings, narratorTestDefs());
}

// A narrator on its own clock, over a sim's colony: `days` of incident checks go by in no time.
// Every incident in `incidents` gets a worker that only writes down when it came.
struct NarratorTestRun {
    std::unique_ptr<Sim> sim;
    GameTime time;
    NarratorSystem narrator{sim->raids(), sim->defs(), time, 77};
    std::vector<Event> events;
    std::vector<std::pair<std::string, double>> came;  // incident, day

    explicit NarratorTestRun(const std::vector<std::string>& incidents, std::unique_ptr<Sim> other = nullptr)
        : sim(other != nullptr ? std::move(other) : narratorTestSim()) {
        narrator.setEventLog(&events);
        for (const std::string& name : incidents) {
            narrator.setWorker(name, [this, name](IncidentFiring& f) {
                came.emplace_back(name, static_cast<double>(time.seconds) / static_cast<double>(kSecondsPerDay));
                f.text = name;
                return true;
            });
        }
    }
    void run(double days) {
        const auto end = time.seconds + static_cast<int64_t>(days * static_cast<double>(kSecondsPerDay));
        const int64_t every = narrator.rules().checkSeconds;
        while (time.seconds < end) {
            time.seconds += every;
            narrator.step();
        }
    }
    std::vector<double> daysOf(const std::string& name) const {
        std::vector<double> out;
        for (const auto& [n, d] : came) {
            if (n == name) {
                out.push_back(d);
            }
        }
        return out;
    }
};

const Event* narratorTestEvent(const Sim& sim, EventType type) {
    for (const Event& e : sim.events()) {
        if (e.type == type) {
            return &e;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("Narrator: off until one is picked, then Orrin's big threats come on his cycle") {
    NarratorTestRun run({"RaidEnemy"});
    NARRATOR_REQUIRE(run.sim->setupErrors().empty());
    CHECK(run.narrator.state().narrator.empty());
    CHECK(run.narrator.state().difficulty == "StriveToSurvive");
    run.run(20.0);
    CHECK(run.came.empty());  // no narrator: nothing comes by itself

    std::string error;
    CHECK_FALSE(run.narrator.setNarrator("Cassandra", "", error));
    CHECK(error.find("no narrator") != std::string::npos);
    CHECK_FALSE(run.narrator.setNarrator("Orrin", "Hard", error));
    NARRATOR_REQUIRE(run.narrator.setNarrator("Orrin", "", error));
    run.run(61.0);
    const std::vector<double> raids = run.daysOf("RaidEnemy");
    // Turned on at day 20, past his first threat day: a cycle of 4.6 days on and 6.0 off from then,
    // one or two big threats (at least 1.9 days apart) in each "on" part: six cycles fit before day 81.
    NARRATOR_REQUIRE(raids.size() >= 6);
    CHECK(raids.size() <= 12);
    for (const double day : raids) {
        const double inCycle = std::fmod(day - 20.0, 10.6);
        CHECK(day >= 20.0 - 0.02);
        CHECK(inCycle <= 4.6 + 0.02);
    }
    // Each one says so in a ThreatBig letter with its threat points.
    NARRATOR_REQUIRE(!run.events.empty());
    CHECK(run.events[0].type == EventType::Letter);
    CHECK(run.events[0].count == static_cast<int>(LetterKind::ThreatBig));
    CHECK(run.events[0].amount >= 35.0f);
    CHECK(run.narrator.state().incidents == raids.size());
}

TEST_CASE("Narrator: Orrin's big threats are always at least 1.9 days apart") {
    // RimWorld's minSpacingDays: two threats of one cycle never land on the colony together.
    NarratorTestRun run({"RaidEnemy"});
    std::string error;
    NARRATOR_REQUIRE(run.narrator.setNarrator("Orrin", "", error));
    run.run(400.0);
    const std::vector<double> raids = run.daysOf("RaidEnemy");
    NARRATOR_REQUIRE(raids.size() >= 40);
    const double check = static_cast<double>(run.narrator.rules().checkSeconds) / static_cast<double>(kSecondsPerDay);
    double closest = 1e9;
    int pairs = 0;  // cycles that brought two
    for (size_t i = 1; i < raids.size(); ++i) {
        closest = std::min(closest, raids[i] - raids[i - 1]);
        pairs += raids[i] - raids[i - 1] < 4.6 ? 1 : 0;
    }
    CHECK(closest >= 1.9 - check - 1e-6);
    CHECK(pairs >= 5);  // still one or two a cycle
}

TEST_CASE("Narrator: from the start, Orrin's first raid comes on day 11 and Maren's on day 13") {
    NarratorTestRun orrin({"RaidEnemy"});
    std::string error;
    NARRATOR_REQUIRE(orrin.narrator.setNarrator("Orrin", "", error));
    orrin.run(20.0);
    const std::vector<double> o = orrin.daysOf("RaidEnemy");
    NARRATOR_REQUIRE(!o.empty());
    CHECK(o[0] >= 11.0);
    CHECK(o[0] <= 15.6 + 0.02);
    CHECK(o.size() <= 2);

    NarratorTestRun maren({"RaidEnemy"});
    NARRATOR_REQUIRE(maren.narrator.setNarrator("Maren", "", error));
    maren.run(60.0);
    const std::vector<double> m = maren.daysOf("RaidEnemy");
    NARRATOR_REQUIRE(!m.empty());
    CHECK(m[0] >= 13.0);
    CHECK(m[0] <= 21.0 + 0.02);
    // One in each 8 days on, every 16 days: three before day 61.
    CHECK(m.size() >= 3);
    CHECK(m.size() <= 4);
}

TEST_CASE("Narrator: Jinx rolls every category on its own, and earliest days and cooldowns hold") {
    NarratorTestRun run({"RaidEnemy", "MadAnimal", "Aurora", "Eclipse"});
    std::string error;
    NARRATOR_REQUIRE(run.narrator.setNarrator("Jinx", "", error));
    run.run(300.0);
    // Big threats: a mean 5 days between from day 5, about 59 in 295 days.
    const std::vector<double> raids = run.daysOf("RaidEnemy");
    CHECK(raids.size() >= 35);
    CHECK(raids.size() <= 90);
    NARRATOR_REQUIRE(!raids.empty());
    CHECK(raids[0] >= 5.0);
    // Mad animals: never before day 3, never within 15 days of the last one.
    const std::vector<double> mad = run.daysOf("MadAnimal");
    NARRATOR_REQUIRE(mad.size() >= 5);
    CHECK(mad[0] >= 3.0);
    for (size_t i = 1; i < mad.size(); ++i) {
        CHECK(mad[i] - mad[i - 1] >= 15.0 - 0.001);
    }
    // Misc (mean 1.35 days) is shared between the two that can happen: both come, 10 days apart at least.
    const std::vector<double> aurora = run.daysOf("Aurora");
    const std::vector<double> eclipse = run.daysOf("Eclipse");
    CHECK(aurora.size() >= 8);
    CHECK(eclipse.size() >= 8);
    for (size_t i = 1; i < aurora.size(); ++i) {
        CHECK(aurora[i] - aurora[i - 1] >= 10.0 - 0.001);
    }
    // Nothing without a worker ever came.
    for (const auto& [name, day] : run.came) {
        CHECK((name == "RaidEnemy" || name == "MadAnimal" || name == "Aurora" || name == "Eclipse"));
        (void)day;
    }
    // Jinx scales each threat's points by 0.5 to 1.5: they are not all the same.
    float lo = 1e9f;
    float hi = 0.0f;
    for (const Event& e : run.events) {
        if (e.count == static_cast<int>(LetterKind::ThreatBig)) {
            lo = std::min(lo, e.amount);
            hi = std::max(hi, e.amount);
        }
    }
    CHECK(hi > lo);
}

TEST_CASE("Narrator: diseases come as often as the biome says, and only the kinds it has") {
    // They came every 8 days on average whatever the biome, malaria in the tundra too: most of a colony was ill by day 12.
    const std::vector<std::string> kinds = {"Disease_Flu",      "Disease_Plague",   "Disease_Malaria", "Disease_SleepingSickness",
                                            "Disease_GutWorms", "Disease_MuscleParasites"};
    const auto count = [&](const char* biome, bool& malaria, bool& sleeping) {
        // An empty field: the wealth is counted at every check, and thousands of days are needed.
        NarratorTestRun run(kinds, std::make_unique<Sim>(SimSettings{7, 32, 0, 0, true}, narratorTestDefs()));
        run.narrator.setBiome(biome);
        std::string error;
        CHECK(run.narrator.setNarrator("Orrin", "", error));
        run.run(6000.0);
        malaria = !run.daysOf("Disease_Malaria").empty();
        sleeping = !run.daysOf("Disease_SleepingSickness").empty();
        return static_cast<int>(run.came.size());
    };
    bool malaria = false;
    bool sleeping = false;
    // Tundra: an outbreak every 80 days, 47% of them of a kind the game has: about 35 in 6000 days.
    const int tundra = count("Tundra", malaria, sleeping);
    CHECK(tundra >= 18);
    CHECK(tundra <= 56);
    CHECK_FALSE(malaria);
    CHECK_FALSE(sleeping);
    // Tropical rainforest: every 35 days, 71%: about 122.
    const int tropics = count("TropicalRainforest", malaria, sleeping);
    CHECK(tropics >= 85);
    CHECK(tropics <= 160);
    CHECK(malaria);
    CHECK(sleeping);
}

TEST_CASE("Narrator: the first raid is one or two drifters with a club or a knife, early, once") {
    int alone = 0;
    for (const uint64_t seed : {uint64_t{1}, uint64_t{2}, uint64_t{3}, uint64_t{4}}) {
        CAPTURE(seed);
        SimSettings settings;
        settings.seed = seed;
        settings.mapSize = 96;
        settings.flatMap = true;
        Sim sim(settings, narratorTestDefs());
        NARRATOR_REQUIRE(sim.things().spawn("Human", CellPos{48, 48, 0}) != kNoEntity);
        std::string error;
        CHECK(sim.narrator().fire("FirstRaid", 0.0f, error));
        NARRATOR_REQUIRE(sim.raids().state().squads.size() == 1);
        const Squad& squad = sim.raids().state().squads.front();
        CHECK(squad.faction == "Drifters");
        CHECK(squad.started >= 1);
        CHECK(squad.started <= 2);
        alone += squad.started == 1 ? 1 : 0;
    }
    CHECK(alone >= 1);
    // By chance it never comes: only the narrator's own look at the days sends it.
    auto sim = narratorTestSim();
    CHECK(sim->narrator().weight("FirstRaid") == doctest::Approx(0.0f));
}

TEST_CASE("Narrator: threat points follow the difficulty and the narrator; wealth counts the colonists") {
    auto sim = narratorTestSim();
    NARRATOR_REQUIRE(sim->setupErrors().empty());
    // Six colonists at 1,750 each, on top of their starting things (wiki "Raid points": creatures count).
    CHECK(sim->raids().colonyWealth() > 6 * 1750.0f);
    CHECK(sim->raids().colonistCount() == 6);
    const float base = sim->raids().threatPoints();
    CHECK(base > 35.0f);  // over the minimum, so the factors show
    CHECK(sim->narrator().threatPoints() == doctest::Approx(base));  // Strive to survive, no narrator

    sim->submit(SetNarratorCommand{"Orrin", "LosingIsFun"});
    sim->step();
    CHECK(narratorTestEvent(*sim, EventType::CommandFailed) == nullptr);
    CHECK(sim->narrator().threatPoints() == doctest::Approx(base * 2.2f).epsilon(0.01));
    sim->submit(SetNarratorCommand{"Maren", ""});  // keeps the difficulty
    sim->step();
    CHECK(sim->narrator().state().difficulty == "LosingIsFun");
    CHECK(sim->narrator().threatPoints() == doctest::Approx(base * 2.2f * 0.85f).epsilon(0.01));
    sim->submit(SetNarratorCommand{"Orrin", "Peaceful"});
    sim->step();
    CHECK(sim->narrator().threatPoints() == doctest::Approx(35.0f));  // 0.1 of it is under the minimum

    Snapshot snap;
    sim->writeSnapshot(snap);
    CHECK(snap.narrator.narrator == sim->defs().idOf("Narrators", "Orrin"));
    CHECK(snap.narrator.difficulty == sim->defs().idOf("Difficulties", "Peaceful"));
    CHECK(snap.narrator.threatPoints == doctest::Approx(35.0f));
    CHECK(snap.narrator.wealth > 6 * 1750.0f);

    sim->submit(SetNarratorCommand{"", ""});
    sim->step();
    sim->writeSnapshot(snap);
    CHECK_FALSE(snap.narrator.narrator.valid());
    sim->submit(SetNarratorCommand{"Orrin", "Brutal"});
    sim->step();
    CHECK(narratorTestEvent(*sim, EventType::CommandFailed) != nullptr);
}

TEST_CASE("Narrator: the population pushes wanderers and survivors") {
    NarratorTestRun run({});
    // Day 0: the push has not faded in yet.
    CHECK(run.narrator.populationFactor() == doctest::Approx(1.0f));
    run.run(10.0);
    // Six colonists from day 10: 1 + (0.7 - 1) on the wiki's curve between 5 (1.0) and 9 (0.4).
    CHECK(run.narrator.populationFactor() == doctest::Approx(0.85f));
    run.narrator.setWorker("WandererJoin", [](IncidentFiring&) { return true; });
    CHECK(run.narrator.weight("WandererJoin") == doctest::Approx(0.85f));
    CHECK(run.narrator.weight("ResourcePodCrash") == doctest::Approx(0.0f));  // no worker yet
}

TEST_CASE("Narrator: a raid comes as the first incident, with its letter") {
    auto sim = narratorTestSim(9, 128);
    sim->submit(FireIncidentCommand{"RaidEnemy", 200.0f});
    sim->step();
    CHECK(narratorTestEvent(*sim, EventType::CommandFailed) == nullptr);
    const Event* letter = narratorTestEvent(*sim, EventType::Letter);
    NARRATOR_REQUIRE(letter != nullptr);
    CHECK(letter->def == sim->defs().idOf("Incidents", "RaidEnemy"));
    CHECK(letter->count == static_cast<int>(LetterKind::ThreatBig));
    CHECK(letter->amount == doctest::Approx(200.0f));
    CHECK(letter->message.find("Raid") != std::string::npos);
    NARRATOR_REQUIRE(sim->raids().state().squads.size() == 1);
    const Squad& squad = sim->raids().state().squads.front();
    CHECK(letter->squad == squad.id);
    CHECK(letter->cell == squad.entry);
    CHECK(squad.points == doctest::Approx(200.0f));
    CHECK((squad.faction == "Pirate" || squad.faction == "ClanSavage"));

    // Unknown incidents, and ones nothing can carry out yet, fail in plain words.
    sim->submit(FireIncidentCommand{"Meteorite", 0.0f});
    sim->step();
    CHECK(narratorTestEvent(*sim, EventType::CommandFailed) != nullptr);
    sim->submit(FireIncidentCommand{"Blight", 0.0f});
    sim->step();
    const Event* failed = narratorTestEvent(*sim, EventType::CommandFailed);
    NARRATOR_REQUIRE(failed != nullptr);
    CHECK(failed->message.find("blight") != std::string::npos);
}

TEST_CASE("Narrator: saves and loads, and both games go on the same") {
    auto sim = narratorTestSim(13, 64);
    sim->submit(SetNarratorCommand{"Jinx", "BloodAndDust"});
    sim->submit(FireIncidentCommand{"RaidEnemy", 50.0f});
    for (int i = 0; i < 2 * 1440 + 3; ++i) {
        sim->step();
    }
    const NarratorState before = sim->narrator().state();
    CHECK(before.narrator == "Jinx");
    CHECK(before.fired.size() == 1);

    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, narratorTestDefs());
    NARRATOR_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.error.empty());
    const NarratorState after = loaded.sim->narrator().state();
    CHECK(after.narrator == "Jinx");
    CHECK(after.difficulty == "BloodAndDust");
    CHECK(after.rngState == before.rngState);
    NARRATOR_REQUIRE(after.fired.size() == 1);
    CHECK(after.fired[0].incident == "RaidEnemy");
    CHECK(after.incidents == before.incidents);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(saveSim(*loaded.sim) == bytes);
    for (int i = 0; i < 3000; ++i) {
        sim->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == sim->stateHash());

    // The commands go through the replay file and back.
    const std::string json = writeReplay(recordReplay(*sim));
    CHECK(json.find("SetNarrator") != std::string::npos);
    CHECK(json.find("FireIncident") != std::string::npos);
    Replay replay;
    std::string error;
    NARRATOR_REQUIRE(readReplay(json, replay, error));
    CHECK(replay.commands.size() == sim->commandLog().size());
}
