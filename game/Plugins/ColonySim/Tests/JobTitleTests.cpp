// Job titles beside names (docs/design/job-titles.md): from the work done most, by priority while there is little, slow to change.

#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/JobTitles.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define TITLE_REQUIRE(...)                                   \
    do {                                                     \
        const bool titleOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                  \
        CHECK(titleOk);                                      \
        if (!titleOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> titleDefs() {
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
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> titleSim() {
    SimSettings settings;
    settings.seed = 72;
    settings.mapSize = 48;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, titleDefs());
}

// A colonist who is good at one thing.
Entity titlePerson(Sim& sim, const char* skill, int level) {
    const Entity pawn = sim.things().spawn("Human", CellPos{20, 20, 0});
    Colonist c;
    c.firstName = "Ada";
    for (const DefId id : sim.defs().idsOfKind("Skills")) {
        SkillRecord record;
        record.def = sim.defs().get(id).defName();
        record.level = record.def == skill ? level : 2;
        c.skills.push_back(record);
    }
    sim.things().registry().emplace<Colonist>(pawn, c);
    sim.jobs().addWorker(pawn, {}, true);
    return pawn;
}

void titlePriority(Sim& sim, Entity pawn, const char* workType, uint8_t priority) {
    const int index = sim.jobs().workTypeIndex(sim.defs().idOf("WorkTypes", workType));
    TITLE_REQUIRE(index >= 0);
    sim.things().registry().get<WorkSettings>(pawn).entries[static_cast<size_t>(index)].priority = priority;
}

// As if they had done this much of it lately.
void titleDid(Sim& sim, Entity pawn, std::vector<std::pair<std::string, float>> done) {
    std::sort(done.begin(), done.end());
    sim.things().registry().get<WorkRecord>(pawn).done = std::move(done);
}

// To just after the next look at the titles.
void titleLook(Sim& sim) {
    const int64_t every = 60 * static_cast<int64_t>(sim.jobTitles().numbers().checkMinutes);
    do {
        sim.step();
    } while (sim.time().seconds % every != 1);
}

}  // namespace

TEST_CASE("job titles: every kind of work people choose has one, and emergencies have none") {
    const auto defs = titleDefs();
    for (const DefId id : defs->idsOfKind("WorkTypes")) {
        const Def& def = defs->get(id);
        CAPTURE(def.defName());
        CHECK(def.text("title").empty() == def.flag("alwaysStartActive"));
    }
}

TEST_CASE("job titles: a new person goes by what they are good at, then by what is set first") {
    auto sim = titleSim();
    const Entity pawn = titlePerson(*sim, "Plants", 9);
    CHECK(sim->jobTitles().titleOf(pawn).empty());
    titleLook(*sim);
    CHECK(sim->jobTitles().titleOf(pawn) == "farmer");
    titlePriority(*sim, pawn, "Mining", 1);
    titleLook(*sim);
    CHECK(sim->jobTitles().titleOf(pawn) == "miner");
    CHECK(sim->jobTitles().titleOf(kNoEntity).empty());
}

TEST_CASE("job titles: the work done most wins, and hauling in between doesn't") {
    auto sim = titleSim();
    const Entity pawn = titlePerson(*sim, "Plants", 9);
    titleLook(*sim);
    titleDid(*sim, pawn, {{"Construction", 1500.0f}, {"Growing", 700.0f}, {"Hauling", 1900.0f}});
    titleLook(*sim);
    CHECK(sim->jobTitles().titleOf(pawn) == "builder");
    // Far more hauling than anything else: that is what they are.
    titleDid(*sim, pawn, {{"Construction", 300.0f}, {"Hauling", 2500.0f}});
    titleLook(*sim);
    CHECK(sim->jobTitles().titleOf(pawn) == "hauler");
}

TEST_CASE("job titles: a near tie keeps the title, and priorities break it") {
    auto sim = titleSim();
    const Entity pawn = titlePerson(*sim, "", 0);
    titleLook(*sim);
    titleDid(*sim, pawn, {{"Construction", 2000.0f}, {"Mining", 1000.0f}});
    titleLook(*sim);
    TITLE_REQUIRE(sim->jobTitles().titleOf(pawn) == "builder");
    titleDid(*sim, pawn, {{"Construction", 1500.0f}, {"Mining", 1700.0f}});
    titleLook(*sim);
    CHECK(sim->jobTitles().titleOf(pawn) == "builder");
    titlePriority(*sim, pawn, "Mining", 1);
    titleLook(*sim);
    CHECK(sim->jobTitles().titleOf(pawn) == "miner");
    // Taken off mining: not a miner any more, whatever they did.
    titlePriority(*sim, pawn, "Mining", 0);
    titleLook(*sim);
    CHECK(sim->jobTitles().titleOf(pawn) == "builder");
}

TEST_CASE("job titles: real work is counted, fades, and is kept in a save") {
    auto sim = titleSim();
    const Entity pawn = titlePerson(*sim, "", 0);
    titleLook(*sim);
    titleDid(*sim, pawn, {{"Mining", 1000.0f}});
    Worker& worker = sim->things().registry().get<Worker>(pawn);
    const DefId research = sim->defs().idOf("WorkTypes", "Research");
    int64_t minutes = 0;
    while (minutes < 30) {
        // Held at the bench: the work type is what counts.
        worker.job.workType = research;
        const bool counts = sim->time().seconds % 60 == 0;
        sim->step();
        minutes += counts ? 1 : 0;
    }
    CHECK(sim->jobTitles().minutesOn(pawn, "Research") > 0.0f);
    while (sim->time().seconds % kSecondsPerHour != 1) {
        sim->step();
    }
    CHECK(sim->jobTitles().minutesOn(pawn, "Mining") < 1000.0f);
    CHECK(sim->jobTitles().minutesOn(pawn, "Mining") > 980.0f);

    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, titleDefs());
    TITLE_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->jobTitles().titleOf(pawn) == sim->jobTitles().titleOf(pawn));
    CHECK(loaded.sim->jobTitles().minutesOn(pawn, "Mining") == sim->jobTitles().minutesOn(pawn, "Mining"));
}

TEST_CASE("job titles: prisoners have none") {
    auto sim = titleSim();
    const Entity pawn = titlePerson(*sim, "Plants", 9);
    sim->things().registry().emplace<Prisoner>(pawn);
    titleLook(*sim);
    CHECK(sim->jobTitles().titleOf(pawn).empty());
}
