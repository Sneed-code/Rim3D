#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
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
#include <map>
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

const std::vector<std::string>& narratorTestKinds() {
    static const std::vector<std::string> kinds = {"RaidEnemy", "MadAnimal", "Blight", "VisitorGroup", "ResourcePodCrash", "AnimalSelfTame"};
    return kinds;
}

// The days hostile (friendly) events came on, of the kinds above.
std::vector<double> narratorTestSide(const NarratorTestRun& run, bool hostile) {
    std::vector<double> out;
    for (const auto& [name, day] : run.came) {
        if ((name == "RaidEnemy" || name == "MadAnimal" || name == "Blight") == hostile) {
            out.push_back(day);
        }
    }
    return out;
}

}  // namespace

TEST_CASE("Narrator: off until one is picked, then a hostile event about every two days and a friendly one daily") {
    NarratorTestRun run(narratorTestKinds());
    NARRATOR_REQUIRE(run.sim->setupErrors().empty());
    CHECK(run.narrator.state().narrator.empty());
    CHECK(run.narrator.state().difficulty == "StriveToSurvive");
    run.run(20.0);
    CHECK(run.came.empty());  // no narrator: nothing comes by itself
    CHECK(run.narrator.nextThreatAt() == -1);

    std::string error;
    CHECK_FALSE(run.narrator.setNarrator("Cassandra", "", error));
    CHECK(error.find("no narrator") != std::string::npos);
    CHECK_FALSE(run.narrator.setNarrator("Orrin", "Hard", error));
    NARRATOR_REQUIRE(run.narrator.setNarrator("Orrin", "", error));
    run.run(200.0);
    const std::vector<double> hostile = narratorTestSide(run, true);
    const std::vector<double> friendly = narratorTestSide(run, false);
    CHECK(hostile.size() >= 88);
    CHECK(hostile.size() <= 112);
    CHECK(friendly.size() >= 175);
    CHECK(friendly.size() <= 225);
    // Orrin keeps a steady rhythm: never two hostile events close together, and nothing on top of anything else.
    for (size_t i = 1; i < hostile.size(); ++i) {
        CHECK(hostile[i] - hostile[i - 1] >= 1.2);
        CHECK(hostile[i] - hostile[i - 1] <= 3.2);
    }
    for (size_t i = 1; i < run.came.size(); ++i) {
        CHECK(run.came[i].second - run.came[i - 1].second >= 1.0 / 24.0);
    }
    // Raids are part of it, not all of it.
    CHECK(run.daysOf("RaidEnemy").size() >= 20);
    CHECK(run.daysOf("RaidEnemy").size() < hostile.size());
    // Each one says so in a letter; a raid's is red and has its threat points.
    bool red = false;
    for (const Event& e : run.events) {
        CHECK(e.type == EventType::Letter);
        if (e.count == static_cast<int>(LetterKind::ThreatBig)) {
            red = true;
            CHECK(e.amount >= 35.0f);
        }
    }
    CHECK(red);
    CHECK(run.narrator.state().incidents == run.came.size());
}

TEST_CASE("Narrator: nothing comes while something is under way; it builds up, comes faster after a breather, and is capped") {
    NarratorTestRun run(narratorTestKinds());
    bool held = false;
    run.narrator.setHold([&held] { return held; });
    std::string error;
    NARRATOR_REQUIRE(run.narrator.setNarrator("Orrin", "", error));
    run.run(30.0);
    held = true;
    const size_t before = run.came.size();
    run.run(1.0);
    CHECK(run.narrator.buildUp() > 0.2f);
    CHECK(run.narrator.buildUp() < 0.4f);
    run.run(19.0);
    CHECK(run.came.size() == before);
    CHECK(run.narrator.buildUp() == doctest::Approx(0.5f));  // sneed: half as fast again at most, however long it was
    held = false;
    const double over = static_cast<double>(run.time.seconds) / static_cast<double>(kSecondsPerDay);
    run.run(4.0);
    const std::vector<double> hostile = narratorTestSide(run, true);
    const auto next = std::find_if(hostile.begin(), hostile.end(), [&](double d) { return d > over; });
    NARRATOR_REQUIRE(next != hostile.end());
    CHECK(*next - over >= 8.0 / 24.0);  // the breather
    CHECK(run.narrator.buildUp() < 0.35f);
    run.run(30.0);
    CHECK(run.narrator.buildUp() < 0.1f);  // caught up
    // Sixty-four days without those twenty held ones, at one every two days: no flood came of them.
    CHECK(narratorTestSide(run, true).size() <= 35);
}

TEST_CASE("Narrator: quest offers have a clock of their own, take nothing from other events, and wait only for an attack") {
    for (const char* who : {"Orrin", "Maren", "Jinx"}) {
        std::vector<std::string> kinds = narratorTestKinds();
        kinds.push_back("QuestOffer");
        NarratorTestRun run(kinds);
        std::string error;
        NARRATOR_REQUIRE(run.narrator.setNarrator(who, "", error));
        run.run(600.0);
        const std::vector<double> offers = run.daysOf("QuestOffer");
        MESSAGE(std::string(who), ": ", static_cast<double>(offers.size()) / 10.0, " offers in 60 days");
        CHECK(offers.size() >= 340);
        CHECK(offers.size() <= 440);
        NARRATOR_REQUIRE(!offers.empty());
        CHECK(offers.front() >= 2.0);
        for (size_t i = 1; i < offers.size(); ++i) {
            CHECK(offers[i] - offers[i - 1] >= 0.499);
        }
        CHECK(narratorTestSide(run, false).size() >= 500);  // still about one friendly event a day
    }

    std::vector<std::string> kinds = narratorTestKinds();
    kinds.push_back("QuestOffer");
    NarratorTestRun run(kinds);
    bool away = true;
    bool attack = false;
    run.narrator.setHold([&] { return away || attack; });
    run.narrator.setOfferHold([&] { return attack; });
    std::string error;
    NARRATOR_REQUIRE(run.narrator.setNarrator("Orrin", "", error));
    run.run(20.0);
    const size_t before = run.daysOf("QuestOffer").size();
    CHECK(before >= 8);  // word comes while the main character is away
    attack = true;
    run.run(5.0);
    CHECK(run.daysOf("QuestOffer").size() == before);
    attack = false;
    run.run(0.1);
    CHECK(run.daysOf("QuestOffer").size() == before + 1);  // one, not a heap
}

TEST_CASE("Narrator: a fight that is no raid holds events for a day and a half at most, and a lull starts it anew") {
    NarratorTestRun run(narratorTestKinds());
    bool fight = false;
    run.narrator.setFight([&fight] { return fight; });
    std::string error;
    NARRATOR_REQUIRE(run.narrator.setNarrator("Orrin", "", error));
    run.run(20.0);
    CHECK_FALSE(run.narrator.fightHolds());
    fight = true;
    CHECK(run.narrator.fightHolds());  // at once, before the next check
    run.run(1.0);
    CHECK(run.narrator.fightHolds());
    fight = false;
    CHECK_FALSE(run.narrator.fightHolds());
    run.run(0.05);  // a short lull: still the same fight
    fight = true;
    CHECK(run.narrator.fightHolds());
    run.run(0.6);
    CHECK_FALSE(run.narrator.fightHolds());  // whatever it is, it is stuck
    run.run(5.0);
    CHECK_FALSE(run.narrator.fightHolds());
    fight = false;
    run.run(0.3);
    fight = true;
    CHECK(run.narrator.fightHolds());  // another one
}

TEST_CASE("Narrator: the player's settings change how often events come, and which") {
    const auto count = [](const std::map<std::string, float>& set, const char* only) {
        NarratorTestRun run(narratorTestKinds());
        run.narrator.setTuning([&set](const std::string& key, float usual) {
            const auto it = set.find(key);
            return it != set.end() ? it->second : usual;
        });
        std::string error;
        CHECK(run.narrator.setNarrator("Orrin", "", error));
        run.run(20.0);
        run.came.clear();
        run.run(100.0);
        return std::string(only) == "hostile"    ? narratorTestSide(run, true).size()
               : std::string(only) == "friendly" ? narratorTestSide(run, false).size()
                                                 : run.daysOf(only).size();
    };
    const size_t usual = count({}, "hostile");
    CHECK(count({{"events.hostileRate", 0.0f}}, "hostile") == 0);
    CHECK(count({{"events.hostileRate", 2.0f}}, "hostile") > usual + usual / 2);
    CHECK(count({{"events.friendlyRate", 0.0f}}, "friendly") == 0);
    CHECK(count({{"events.friendlyRate", 0.0f}}, "hostile") >= usual - 5);
    CHECK(count({{"incident.RaidEnemy", 0.0f}}, "RaidEnemy") == 0);
    CHECK(count({{"incident.RaidEnemy", 0.0f}}, "hostile") > usual / 2);  // others come instead
    CHECK(count({{"incident.Blight", 0.0f}, {"incident.MadAnimal", 0.0f}}, "RaidEnemy") > count({}, "RaidEnemy"));
}

TEST_CASE("Narrator: monsters have a pot of their own: as many raids as without them, no more trouble altogether, none in a small colony") {
    // Everything the data has that comes by chance and needs nothing special, 900 days of it in the rainforest.
    struct Count {
        double raids = 0.0, big = 0.0, monsters = 0.0, hostile = 0.0, firstMonster = 1e9;  // the first four per 60 days
    };
    const auto count = [](const char* narrator, float size, bool without, bool asleep) {
        std::vector<std::string> kinds;
        std::map<std::string, std::string> categoryOf;
        const DefDatabase& defs = *narratorTestDefs();
        for (const DefId id : defs.idsOfKind("Incidents")) {
            const Def& def = defs.get(id);
            const std::string name = def.defName();
            if (def.number("baseChance") > 0.0 && name != "Infestation" && name != "PrisonBreak" && name != "VolcanoErupts") {
                kinds.push_back(name);
                const std::string letter = def.text("letter");
                const std::string category = def.text("category");
                categoryOf[name] = category != "Misc" || letter == "ThreatBig" || letter == "NegativeEvent" ? category : "Friendly";
            }
        }
        NarratorTestRun run(kinds, std::make_unique<Sim>(SimSettings{7, 32, 0, 0, true}, narratorTestDefs()));
        const Entity one = run.sim->things().spawn("Human", CellPos{16, 16, 0});
        run.sim->things().registry().emplace_or_replace<Colonist>(one);
        run.sim->raids().setThreatTuning([size](const char* key, float usual) { return std::string(key) == "events.factor" ? size : usual; });
        run.narrator.setBiome("TropicalRainforest");
        run.narrator.setTuning([&](const std::string& key, float usual) {
            const auto it = without && key.rfind("incident.", 0) == 0 ? categoryOf.find(key.substr(9)) : categoryOf.end();
            return it != categoryOf.end() && it->second == "Monster" ? 0.0f : usual;
        });
        if (asleep) {
            for (const auto& [name, category] : categoryOf) {
                if (category == "Monster") {
                    run.narrator.setReady(name, [] { return false; });
                }
            }
        }
        std::string error;
        CHECK(run.narrator.setNarrator(narrator, "", error));
        constexpr double kDays = 900.0;
        run.run(kDays);
        Count out;
        for (const auto& [name, day] : run.came) {
            const std::string& category = categoryOf[name];
            const double each = 60.0 / kDays;
            out.raids += name == "RaidEnemy" ? each : 0.0;
            out.big += category == "ThreatBig" ? each : 0.0;
            out.monsters += category == "Monster" ? each : 0.0;
            out.hostile += category != "Friendly" && category != "FactionArrival" && category != "OrbitalVisitor" ? each : 0.0;
            out.firstMonster = category == "Monster" ? std::min(out.firstMonster, day) : out.firstMonster;
        }
        MESSAGE(narrator, " size ", size, without ? " without monsters" : asleep ? " all asleep" : "", ": raids ", out.raids, ", big threats ", out.big,
                ", monsters ", out.monsters, ", hostile ", out.hostile, " in 60 days");
        return out;
    };
    for (const char* narrator : {"Orrin", "Maren", "Jinx"}) {
        const Count none = count(narrator, 20.0f, true, false);
        const Count with = count(narrator, 20.0f, false, false);
        CHECK(none.monsters == 0.0);
        CHECK(with.monsters > 2.0);
        CHECK(with.monsters < 8.0);
        CHECK(with.big > none.big * 0.85);
        CHECK(with.big < none.big * 1.15);
        CHECK(std::abs(with.hostile - none.hostile) < none.hostile * 0.03 + 0.5);
        if (std::string(narrator) != "Jinx") {
            CHECK(with.firstMonster >= 11.0);
        }
    }
    // One that can't come takes nothing from anybody: the very same game as without them.
    const Count none = count("Orrin", 1.0f, true, false);
    for (const Count& c : {count("Orrin", 1.0f, false, false), count("Orrin", 20.0f, false, true)}) {
        CHECK(c.monsters == 0.0);
        CHECK(c.raids == doctest::Approx(none.raids));
        CHECK(c.hostile == doctest::Approx(none.hostile));
    }
    CHECK(none.raids > 6.0);
    CHECK(none.raids < 9.0);
}

TEST_CASE("Narrator: no big raid before day 11 with Orrin and day 13 with Maren, who sends fewer") {
    NarratorTestRun orrin(narratorTestKinds());
    std::string error;
    NARRATOR_REQUIRE(orrin.narrator.setNarrator("Orrin", "", error));
    orrin.run(120.0);
    NarratorTestRun maren(narratorTestKinds());
    NARRATOR_REQUIRE(maren.narrator.setNarrator("Maren", "", error));
    maren.run(120.0);
    const std::vector<double> o = orrin.daysOf("RaidEnemy");
    const std::vector<double> m = maren.daysOf("RaidEnemy");
    NARRATOR_REQUIRE(!o.empty() && !m.empty());
    CHECK(o[0] >= 11.0);
    CHECK(m[0] >= 13.0);
    CHECK(narratorTestSide(maren, true).size() < narratorTestSide(orrin, true).size());
}

TEST_CASE("Narrator: Jinx has no rhythm, and earliest days and cooldowns hold") {
    NarratorTestRun run({"RaidEnemy", "MadAnimal", "Aurora", "Eclipse"});
    std::string error;
    NARRATOR_REQUIRE(run.narrator.setNarrator("Jinx", "", error));
    run.run(300.0);
    const std::vector<double> raids = run.daysOf("RaidEnemy");
    NARRATOR_REQUIRE(raids.size() >= 60);
    CHECK(raids[0] >= 5.0);
    double closest = 1e9;
    double longest = 0.0;
    for (size_t i = 1; i < raids.size(); ++i) {
        closest = std::min(closest, raids[i] - raids[i - 1]);
        longest = std::max(longest, raids[i] - raids[i - 1]);
    }
    CHECK(closest < 1.0);
    CHECK(longest > 3.5);
    // Mad animals: never before day 3, never within 15 days of the last one.
    const std::vector<double> mad = run.daysOf("MadAnimal");
    NARRATOR_REQUIRE(mad.size() >= 5);
    CHECK(mad[0] >= 3.0);
    for (size_t i = 1; i < mad.size(); ++i) {
        CHECK(mad[i] - mad[i - 1] >= 15.0 - 0.001);
    }
    const std::vector<double> aurora = run.daysOf("Aurora");
    CHECK(aurora.size() >= 8);
    CHECK(run.daysOf("Eclipse").size() >= 8);
    for (size_t i = 1; i < aurora.size(); ++i) {
        CHECK(aurora[i] - aurora[i - 1] >= 10.0 - 0.001);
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

TEST_CASE("Narrator: diseases weigh what the biome says, and only the kinds it has come") {
    // They came every 8 days on average whatever the biome, malaria in the tundra too: most of a colony was ill by day 12.
    const std::vector<std::string> kinds = {"RaidEnemy",        "Disease_Flu",      "Disease_Plague",
                                            "Disease_Malaria",  "Disease_GutWorms", "Disease_SleepingSickness",
                                            "Disease_MuscleParasites"};
    const auto count = [&](const char* biome, bool& malaria, bool& sleeping) {
        // An empty field: the wealth is counted at every check, and thousands of days are needed.
        NarratorTestRun run(kinds, std::make_unique<Sim>(SimSettings{7, 32, 0, 0, true}, narratorTestDefs()));
        const Entity one = run.sim->things().spawn("Human", CellPos{16, 16, 0});  // nobody raids an empty field
        run.sim->things().registry().emplace_or_replace<Colonist>(one);
        run.narrator.setBiome(biome);
        std::string error;
        CHECK(run.narrator.setNarrator("Orrin", "", error));
        run.run(3000.0);
        malaria = !run.daysOf("Disease_Malaria").empty();
        sleeping = !run.daysOf("Disease_SleepingSickness").empty();
        return static_cast<int>(run.came.size() - run.daysOf("RaidEnemy").size());
    };
    bool malaria = false;
    bool sleeping = false;
    // Tundra: an outbreak every 80 days, 47% of them of a kind the game has, against a raid every 7: about one event in 25.
    const int tundra = count("Tundra", malaria, sleeping);
    CHECK(tundra >= 30);
    CHECK(tundra <= 100);
    CHECK_FALSE(malaria);
    CHECK_FALSE(sleeping);
    // Tropical rainforest: every 35 days, 71%: about one in eight.
    const int tropics = count("TropicalRainforest", malaria, sleeping);
    CHECK(tropics >= 2 * tundra);
    CHECK(tropics <= 300);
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
    CHECK(run.narrator.weight("WandererJoin") == doctest::Approx(0.0f));  // people who want to join come another way (newcomers.md)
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
    CHECK(sim->trade().hostile(squad.faction));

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
