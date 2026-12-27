// Departments, stock orders and the colony report (docs/design/departments.md): a colony of hundreds is given its orders
// by the group, new people find their place by rule, and one page says what is short, idle or stuck.

#include "ColonySim/Areas.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Clock.h"
#include "ColonySim/ColonyReport.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Departments.h"
#include "ColonySim/Designations.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mineables.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/StockKeeper.h"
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

#define DEPT_REQUIRE(...)                                   \
    do {                                                    \
        const bool deptOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                 \
        CHECK(deptOk);                                      \
        if (!deptOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> deptDefs() {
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

std::unique_ptr<Sim> deptSim() {
    SimSettings settings;
    settings.seed = 71;
    settings.mapSize = 48;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, deptDefs());
}

// A colonist with every skill at `rest` but one.
Entity deptPerson(Sim& sim, int n, const char* skill = "", int level = 0, int rest = 2) {
    const Entity pawn = sim.things().spawn("Human", CellPos{4 + n % 40, 4 + 2 * (n / 40), 0});
    Colonist c;
    c.firstName = "P" + std::to_string(n);
    c.lastName = "Tester";
    for (const DefId id : sim.defs().idsOfKind("Skills")) {
        SkillRecord record;
        record.def = sim.defs().get(id).defName();
        record.level = record.def == skill ? level : rest;
        c.skills.push_back(record);
    }
    sim.things().registry().emplace<Colonist>(pawn, c);
    sim.jobs().addWorker(pawn, {}, true);
    return pawn;
}

std::string deptSend(Sim& sim, const Command& command) {
    sim.submit(command);
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            return e.message;
        }
    }
    return std::string();
}

DepartmentCommand deptOrder(DepartmentAction action, uint32_t id = 0, const std::string& text = std::string(), int value = 0, int value2 = 0,
                            Entity pawn = kNoEntity) {
    DepartmentCommand c;
    c.action = action;
    c.id = id;
    c.pawn = pawn;
    c.text = text;
    c.value = value;
    c.value2 = value2;
    return c;
}

int deptPriority(const Sim& sim, Entity pawn, const char* workType) {
    const int index = sim.jobs().workTypeIndex(sim.defs().idOf("WorkTypes", workType));
    return index < 0 ? -1 : sim.things().registry().get<WorkSettings>(pawn).entries[static_cast<size_t>(index)].priority;
}

// To the next full game hour, when posts are filled and newcomers placed.
void deptNextHour(Sim& sim) {
    do {
        sim.step();
    } while (sim.time().seconds % kSecondsPerHour != 1);
}

int deptRole(const Sim& sim, const char* name) {
    const std::vector<WorkRole>& roles = sim.departments().roles();
    for (size_t r = 0; r < roles.size(); ++r) {
        if (roles[r].name == name) {
            return static_cast<int>(r);
        }
    }
    return -1;
}

int deptHolders(const Sim& sim, const char* role) {
    int n = 0;
    for (const Entity pawn : sim.departments().people()) {
        n += sim.departments().roleOf(pawn) == deptRole(sim, role) ? 1 : 0;
    }
    return n;
}

void deptLearn(Sim& sim, Entity pawn, const char* skill, int level) {
    for (SkillRecord& record : sim.things().registry().get<Colonist>(pawn).skills) {
        record.level = record.def == skill ? level : record.level;
    }
}

}  // namespace

TEST_CASE("Departments: a colony without them is left alone, and they unlock with its size") {
    auto sim = deptSim();
    for (int i = 0; i < 7; ++i) {
        deptPerson(*sim, i);
    }
    deptNextHour(*sim);
    CHECK_FALSE(sim->departments().unlocked());
    CHECK(sim->departments().departments().empty());
    deptPerson(*sim, 7);
    deptNextHour(*sim);
    CHECK(sim->departments().unlocked());
    for (const Entity pawn : sim->departments().people()) {
        CHECK(deptPriority(*sim, pawn, "Mining") == JobSystem::kDefaultPriority);
        CHECK(sim->departments().workFactor(pawn) == 1.0f);
    }
}

TEST_CASE("Departments: one press sets up what a colony of its size needs and places everyone") {
    auto sim = deptSim();
    CHECK_FALSE(deptSend(*sim, deptOrder(DepartmentAction::SetUp)).empty());  // nobody here yet
    for (int i = 0; i < 40; ++i) {
        deptPerson(*sim, i, i < 2 ? "Medicine" : i < 7 ? "Cooking" : i < 12 ? "Mining" : "", 10);
    }
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::SetUp)).empty());
    const DepartmentSystem& d = sim->departments();
    CHECK(d.departments().size() >= 7);
    int placed = 0;
    for (const Department& one : d.departments()) {
        const int people = static_cast<int>(d.membersOf(one.id).size());
        placed += people;
        INFO(one.name);
        CHECK(people >= 1);
        CHECK(people <= d.target(one) + 1);
        CHECK(one.head != kNoEntity);
    }
    CHECK(placed == 40);
    for (int i = 0; i < 2; ++i) {  // the doctors are doctors
        const Department* in = d.of(d.people()[static_cast<size_t>(i)]);
        DEPT_REQUIRE(in != nullptr);
        CHECK(in->skill == "Medicine");
    }
    // Every work type is somebody's, and everyone fights fires and goes to bed when ill.
    for (const JobSystem::WorkType& type : sim->jobs().workTypes()) {
        if (type.needsRole) {
            continue;  // the concubine role's work, hers alone
        }
        const std::vector<Entity> people = d.people();
        INFO(type.defName);
        CHECK(std::any_of(people.begin(), people.end(), [&](Entity p) { return deptPriority(*sim, p, type.defName.c_str()) > 0; }));
    }
    for (const Entity pawn : d.people()) {
        CHECK(deptPriority(*sim, pawn, "Firefighter") == 1);
    }
}

TEST_CASE("Departments: orders reach every member, and what the player set for one person stays") {
    auto sim = deptSim();
    std::vector<Entity> people;
    for (int i = 0; i < 6; ++i) {
        people.push_back(deptPerson(*sim, i));
    }
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Create, 0, "Miners")).empty());
    CHECK_FALSE(deptSend(*sim, deptOrder(DepartmentAction::Create, 0, "Miners")).empty());  // one of each name
    const uint32_t id = sim->departments().departments().front().id;
    for (const Entity pawn : people) {
        CHECK(deptSend(*sim, deptOrder(DepartmentAction::Join, id, "", 0, 0, pawn)).empty());
        CHECK(sim->colonistOf(pawn)->workGroup == "Miners");
    }
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Work, id, "Mining", 1)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Hour, id, "", 14, static_cast<int>(ScheduleKind::Joy))).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Area, id, "", -1)).empty());  // Home
    for (const Entity pawn : people) {
        CHECK(deptPriority(*sim, pawn, "Mining") == 1);
        CHECK(sim->things().registry().get<Schedule>(pawn).hours[14] == ScheduleKind::Joy);
        CHECK(sim->areas().areaOf(pawn) == kHomeArea);
    }
    // Work nobody's department does is everybody's: the cooking is not left undone.
    CHECK(deptPriority(*sim, people[0], "Cooking") > 0);

    CHECK(deptSend(*sim, SetWorkPriorityCommand{people[0], "Mining", 4}).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Work, id, "Mining", 2)).empty());
    CHECK(deptPriority(*sim, people[0], "Mining") == 4);
    CHECK(deptPriority(*sim, people[1], "Mining") == 2);
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Match, 0, "", 0, 0, people[0])).empty());
    CHECK(deptPriority(*sim, people[0], "Mining") == 2);

    // The Work tab's own command moves people too, and out of every department means out.
    CHECK(deptSend(*sim, SetWorkGroupCommand{people[1], ""}).empty());
    CHECK(sim->departments().of(people[1]) == nullptr);
    CHECK(deptSend(*sim, SetWorkGroupCommand{people[1], "Miners"}).empty());
    DEPT_REQUIRE(sim->departments().of(people[1]) != nullptr);
}

TEST_CASE("Departments: shifts share out the day") {
    auto sim = deptSim();
    std::vector<Entity> people;
    for (int i = 0; i < 6; ++i) {
        people.push_back(deptPerson(*sim, i));
    }
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Create, 0, "Guards")).empty());
    const uint32_t id = sim->departments().departments().front().id;
    for (const Entity pawn : people) {
        CHECK(deptSend(*sim, deptOrder(DepartmentAction::Join, id, "", 0, 0, pawn)).empty());
    }
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Shifts, id, "", 2)).empty());
    CHECK_FALSE(deptSend(*sim, deptOrder(DepartmentAction::Shifts, id, "", 9)).empty());
    int asleepAtThree = 0;
    int asleepAtNoon = 0;
    for (const Entity pawn : people) {
        const Schedule& day = sim->things().registry().get<Schedule>(pawn);
        asleepAtThree += day.hours[3] == ScheduleKind::Sleep ? 1 : 0;
        asleepAtNoon += day.hours[15] == ScheduleKind::Sleep ? 1 : 0;
    }
    CHECK(asleepAtThree == 3);
    CHECK(asleepAtNoon == 3);
}

TEST_CASE("Departments: newcomers are placed by the rules, and evening out moves people") {
    auto sim = deptSim();
    for (int i = 0; i < 12; ++i) {
        deptPerson(*sim, i);
    }
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Create, 0, "Cooks")).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Create, 0, "Hands")).empty());
    const uint32_t cooks = sim->departments().departments()[0].id;
    const uint32_t hands = sim->departments().departments()[1].id;
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Work, cooks, "Cooking", 1)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Work, hands, "Hauling", 1)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Rule, cooks, "Cooking", 5, 1)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Rule, hands, "", 0, 1)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Share, hands, "", 3)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Placing, 0, "", 1)).empty());
    deptNextHour(*sim);
    CHECK(sim->departments().membersOf(cooks).empty());  // nobody is good enough
    CHECK(sim->departments().membersOf(hands).size() == 12);
    const Entity chef = deptPerson(*sim, 12, "Cooking", 9);
    deptNextHour(*sim);
    DEPT_REQUIRE(sim->departments().of(chef) != nullptr);
    CHECK(sim->departments().of(chef)->id == cooks);

    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Rule, cooks, "Cooking", 0, 1)).empty());  // anyone may cook now
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::EvenOut)).empty());
    CHECK(static_cast<int>(sim->departments().membersOf(cooks).size()) == sim->departments().target(*sim->departments().find(cooks)));
    CHECK_FALSE(deptSend(*sim, deptOrder(DepartmentAction::EvenOut)).empty());
}

TEST_CASE("Departments: a good head speeds the members up and pays for it with its own time") {
    auto sim = deptSim();
    std::vector<Entity> people;
    for (int i = 0; i < 8; ++i) {
        people.push_back(deptPerson(*sim, i, i == 5 ? "Social" : "", 14, 4));
    }
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Create, 0, "Crew")).empty());
    const uint32_t id = sim->departments().departments().front().id;
    for (const Entity pawn : people) {
        CHECK(deptSend(*sim, deptOrder(DepartmentAction::Join, id, "", 0, 0, pawn)).empty());
    }
    deptNextHour(*sim);
    const Department* crew = sim->departments().find(id);
    CHECK(crew->head == people[5]);
    CHECK(sim->departments().headLevel(*crew) == 14);
    CHECK(sim->departments().workFactor(people[0]) == doctest::Approx(1.14f));
    CHECK(sim->departments().workFactor(people[5]) == doctest::Approx(0.86f));
    // The player's pick holds; when it dies the best one left takes over.
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Head, id, "", 0, 0, people[2])).empty());
    deptNextHour(*sim);
    CHECK(sim->departments().find(id)->head == people[2]);
    CHECK(sim->departments().workFactor(people[0]) == doctest::Approx(1.04f));
    CHECK(deptSend(*sim, DestroyThingCommand{people[2]}).empty());
    deptNextHour(*sim);
    CHECK(sim->departments().find(id)->head == people[5]);
}

TEST_CASE("Stock orders: bills go to a bench that can make it, and grow with the colony") {
    auto sim = deptSim();
    for (int i = 0; i < 10; ++i) {
        deptPerson(*sim, i, "Cooking", 6);
    }
    CHECK_FALSE(deptSend(*sim, deptOrder(DepartmentAction::OrderAdd, 0, "Human", 5)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderAdd, 0, "MealSimple", 10, 1)).empty());
    CHECK_FALSE(deptSend(*sim, deptOrder(DepartmentAction::OrderAdd, 0, "MealSimple", 10, 1)).empty());  // one of each
    const StockOrder* order = &sim->stock().orders().front();
    CHECK(sim->stock().wanted(*order) == 10);
    CHECK(order->state == StockState::NoBench);
    CHECK(order->about.valid());

    const Entity stove = sim->things().spawn("FueledStove", CellPos{20, 20, 0});
    const uint32_t id = order->id;
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderSet, id, "", 20, 1)).empty());
    order = sim->stock().find(id);
    CHECK(order->state == StockState::NoIngredient);  // a stove, and nothing to cook
    sim->things().spawn("RawRice", CellPos{30, 30, 0}, 60);
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderSet, id, "", 20, 1)).empty());
    order = sim->stock().find(id);
    CHECK(order->state == StockState::Working);
    const BillList* bills = sim->jobs().bills().billsOf(stove);
    DEPT_REQUIRE(bills != nullptr && bills->bills.size() == 1);
    CHECK(bills->bills[0].mode == BillMode::UntilHave);
    CHECK(bills->bills[0].count == 20);

    for (int i = 10; i < 20; ++i) {
        deptPerson(*sim, i);
    }
    CHECK(sim->stock().wanted(*order) == 40);
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderPause, id, "", 1)).empty());
    CHECK(sim->jobs().bills().billsOf(stove)->bills.empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderPause, id, "", 0)).empty());
    DEPT_REQUIRE(sim->jobs().bills().billsOf(stove)->bills.size() == 1);
    CHECK(sim->jobs().bills().billsOf(stove)->bills[0].count == 40);
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderRemove, id)).empty());
    CHECK(sim->stock().orders().empty());
    CHECK(sim->jobs().bills().billsOf(stove)->bills.empty());
}

TEST_CASE("Stock orders: trees and ore near the base are marked, no more than are needed") {
    auto sim = deptSim();
    deptPerson(*sim, 0);
    for (int x = 10; x < 20; ++x) {
        sim->plants().place(CellPos{x, 24, 0}, sim->defs().idOf("Things", "Plant_TreeOak"), 1.0f);
    }
    const DefId ore = sim->defs().idOf("Things", "Ore_Steel");
    DEPT_REQUIRE(ore.valid());
    for (int y = 30; y < 34; ++y) {
        for (int x = 30; x < 34; ++x) {
            sim->mineables().place(CellPos{x, y, 0}, ore);
        }
    }
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderAdd, 0, "WoodLog", 60)).empty());
    const size_t trees = sim->designations().countOf(DesignationKind::CutPlant);
    int wood = 0;
    int most = 0;
    for (int y = 0; y < 48; ++y) {
        for (int x = 0; x < 48; ++x) {
            const CellPos c{x, y, 0};
            if (sim->designations().at(c) == DesignationKind::CutPlant) {
                const int gives = static_cast<int>(sim->defs().get(sim->plants().defAt(c)).number("plant.harvestYield", 0.0));
                wood += gives;
                most = std::max(most, gives);
            }
        }
    }
    CHECK(wood >= 60);
    CHECK(wood - most < 60);
    const int lump = sim->mineables().dropOf(CellPos{30, 30, 0}).count;
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderAdd, 0, "Steel", lump * 14)).empty());
    CHECK(sim->designations().countOf(DesignationKind::Mine) == 14);  // the middle of the lump too, reached from its side
    CHECK(sim->stock().orders()[1].state == StockState::Working);
    // Looking again marks nothing more while what is marked will do.
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderSet, sim->stock().orders()[0].id, "", 60)).empty());
    CHECK(sim->designations().countOf(DesignationKind::CutPlant) == trees);
}

TEST_CASE("Crowds: moods move as fast in a colony of 100, where people take turns, as in a colony of one") {
    float moved[2] = {};
    for (int crowd = 0; crowd < 2; ++crowd) {
        auto sim = deptSim();
        const Entity pawn = deptPerson(*sim, 0);
        for (int i = 1; crowd == 1 && i < 100; ++i) {
            deptPerson(*sim, i);
        }
        sim->step();
        Mood& mood = sim->things().registry().get<Mood>(pawn);
        mood.level = 0.0f;
        sim->stepMany(900);
        moved[crowd] = sim->things().registry().get<Mood>(pawn).level;
    }
    CHECK(moved[0] > 1.0f);
    CHECK(moved[1] == doctest::Approx(moved[0]).epsilon(0.02));
}

TEST_CASE("Departments and stock orders: saves and replays keep them") {
    auto sim = deptSim();
    for (int i = 0; i < 16; ++i) {
        deptPerson(*sim, i, i % 3 == 0 ? "Cooking" : "Plants", 7);
    }
    sim->things().spawn("FueledStove", CellPos{20, 20, 0});
    sim->things().spawn("RawRice", CellPos{30, 30, 0}, 60);
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::SetUp)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderAdd, 0, "MealSimple", 10, 1)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderAdd, 0, "WoodLog", 100)).empty());
    deptNextHour(*sim);
    SaveLoadResult loaded = loadSim(saveSim(*sim), deptDefs());
    INFO(loaded.error);
    DEPT_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(loaded.sim->departments().departments().size() == sim->departments().departments().size());
    CHECK(loaded.sim->departments().unlocked());
    CHECK(loaded.sim->stock().orders().size() == 2);
    CHECK(loaded.sim->stock().orders()[0].bills == sim->stock().orders()[0].bills);
    sim->stepMany(4000);
    loaded.sim->stepMany(4000);
    CHECK(loaded.sim->stateHash() == sim->stateHash());

    const std::string text = writeReplay(recordReplay(*sim));
    Replay read;
    std::string error;
    DEPT_REQUIRE(readReplay(text, read, error));
    int orders = 0;
    for (const LoggedCommand& logged : read.commands) {
        if (const auto* c = std::get_if<DepartmentCommand>(&logged.command)) {
            ++orders;
            CHECK((c->action != DepartmentAction::OrderAdd || !c->text.empty()));
        }
    }
    CHECK(orders == 3);
}

TEST_CASE("Colony report: says what is short, idle and stuck") {
    auto sim = deptSim();
    for (int i = 0; i < 9; ++i) {
        deptPerson(*sim, i);
    }
    sim->step();
    const ColonyReport empty = colonyReport(*sim);
    CHECK(empty.people == 9);
    CHECK(empty.noDepartment == 9);
    const auto says = [](const ColonyReport& report, const std::string& words) {
        return std::any_of(report.issues.begin(), report.issues.end(), [&](const ColonyIssue& i) { return i.text.find(words) != std::string::npos; });
    };
    CHECK(says(empty, "Food for 0.0 days"));
    CHECK(says(empty, "9 people have no bed"));
    CHECK(empty.issues.front().weight == 3);

    CHECK(deptSend(*sim, deptOrder(DepartmentAction::OrderAdd, 0, "MealSimple", 10)).empty());
    CHECK(deptSend(*sim, PlaceBlueprintCommand{"Wall", "Steel", CellPos{25, 25, 0}}).empty());
    const ColonyReport later = colonyReport(*sim);
    CHECK(says(later, "nothing to make it at"));
    CHECK(says(later, "Building waits for"));

    // Hauling switched off for everyone while something is to be hauled.
    sim->submit(CreateStockpileCommand{CellRect{10, 30, 4, 4, 0}});
    sim->things().spawn("Steel", CellPos{40, 40, 0}, 20);
    for (const Entity pawn : sim->departments().people()) {
        sim->submit(SetWorkPriorityCommand{pawn, "Hauling", 0});
    }
    sim->step();
    CHECK(says(colonyReport(*sim), "nobody does that work"));
}

TEST_CASE("Auto assign: everyone does what they are best at, and a gap is filled by the best person for it") {
    const auto sim = deptSim();
    const Entity farmer = deptPerson(*sim, 0, "Plants", 12);
    const Entity miner = deptPerson(*sim, 1, "Mining", 11);
    const Entity builder = deptPerson(*sim, 2, "Construction", 10);
    const Entity smith = deptPerson(*sim, 3, "Crafting", 9);
    const Entity scholar = deptPerson(*sim, 4, "Intellectual", 9);
    const Entity second = deptPerson(*sim, 5, "Mining", 14);  // no cook in the colony: this miner cooks best
    deptLearn(*sim, second, "Cooking", 8);
    sim->step();
    CHECK(deptPriority(*sim, farmer, "Growing") == 3);  // whoever is here from the start is left alone

    // What would happen is shown first, and is what happens.
    const std::vector<AssignChange> plan = sim->departments().planAssign(kNoEntity, false);
    DEPT_REQUIRE(plan.size() == 6);
    CHECK(deptPriority(*sim, farmer, "Growing") == 3);
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoAssign)).empty());
    for (const AssignChange& c : plan) {
        CHECK(sim->departments().roleOf(c.pawn) == c.role);
        const std::vector<WorkPriority>& own = sim->things().registry().get<WorkSettings>(c.pawn).entries;
        DEPT_REQUIRE(own.size() == c.work.size());
        for (size_t w = 0; w < own.size(); ++w) {
            CHECK(own[w].priority == c.work[w]);
        }
    }
    CHECK(deptPriority(*sim, farmer, "Growing") == 1);
    CHECK(deptPriority(*sim, miner, "Mining") == 1);
    CHECK(deptPriority(*sim, builder, "Construction") == 1);
    CHECK(sim->departments().roleOf(smith) == deptRole(*sim, "Crafter"));
    CHECK(deptPriority(*sim, scholar, "Research") == 1);
    CHECK(deptPriority(*sim, second, "Cooking") == 1);
    CHECK(deptPriority(*sim, second, "Mining") == 2);
    CHECK(deptPriority(*sim, farmer, "Mining") == 3);
    CHECK(deptPriority(*sim, farmer, "Cooking") == 0);  // no raw cook while there is a real one
    CHECK(deptPriority(*sim, farmer, "Firefighter") == 1);
    // Nobody is a doctor by trade in a colony this small, so one of them is on call.
    int doctors = 0;
    for (const Entity pawn : sim->departments().people()) {
        doctors += deptPriority(*sim, pawn, "Doctor") == 1 ? 1 : 0;
    }
    CHECK(doctors == 1);
    // Pressing again has nothing to do.
    CHECK_FALSE(deptSend(*sim, deptOrder(DepartmentAction::AutoAssign)).empty());
}

TEST_CASE("Auto assign: roles are even, or in the ratios the player set") {
    const auto sim = deptSim();
    for (int n = 0; n < 45; ++n) {
        deptPerson(*sim, n, "", 0, 6);
    }
    sim->step();
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoAssign)).empty());
    const char* const even[] = {"Cook", "Builder", "Farmer", "Miner", "Crafter", "Researcher"};
    for (const char* role : even) {
        INFO(role);
        CHECK(deptHolders(*sim, role) == 5);
    }
    CHECK(deptHolders(*sim, "Artist") == 0);
    CHECK(deptHolders(*sim, "Animal handler") == 0);  // no animals, no prisoners
    CHECK(deptHolders(*sim, "Warden") == 0);

    CHECK_FALSE(deptSend(*sim, deptOrder(DepartmentAction::Ratio, 0, "Juggler", 100)).empty());
    CHECK_FALSE(deptSend(*sim, deptOrder(DepartmentAction::Ratio, 0, "Farmer", 501)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Ratio, 0, "Farmer", 150)).empty());
    CHECK(deptHolders(*sim, "Farmer") == 5);  // a ratio alone changes nobody
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Ratio, 0, "Hunter", 0)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoAssign)).empty());
    const int farmers = deptHolders(*sim, "Farmer");
    const int miners = deptHolders(*sim, "Miner");
    INFO(farmers << " farmers, " << miners << " miners");
    CHECK(farmers >= miners * 3 / 2);
    CHECK(farmers <= miners * 3 / 2 + 1);
    CHECK(deptHolders(*sim, "Hunter") == 0);
}

TEST_CASE("Auto assign: new people get work as they join, nobody else changes, and it can be switched off") {
    const auto sim = deptSim();
    std::vector<Entity> old;
    for (int n = 0; n < 3; ++n) {
        old.push_back(deptPerson(*sim, n, "Mining", 10));
    }
    sim->step();
    const Entity cook = deptPerson(*sim, 10, "Cooking", 9);
    for (int s = 0; s < 3700; ++s) {
        sim->step();
    }
    CHECK(deptPriority(*sim, cook, "Cooking") == 1);
    for (const Entity pawn : old) {
        CHECK(deptPriority(*sim, pawn, "Mining") == 3);
    }
    CHECK_FALSE(sim->departments().canUndoAssign());  // taking back is for what was pressed

    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoNew, 0, "", 0)).empty());
    const Entity late = deptPerson(*sim, 11, "Plants", 9);
    for (int s = 0; s < 3700; ++s) {
        sim->step();
    }
    CHECK(deptPriority(*sim, late, "Growing") == 3);
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoAssign, 0, "", 0, 0, late)).empty());  // one press for one person
    CHECK(deptPriority(*sim, late, "Growing") == 1);
    CHECK(deptPriority(*sim, old[0], "Mining") == 3);
}

TEST_CASE("Auto assign: what the player set by hand stays, and one press takes the rest back") {
    const auto sim = deptSim();
    const Entity mine = deptPerson(*sim, 0, "Plants", 12);
    const Entity other = deptPerson(*sim, 1, "Construction", 11);
    const Entity third = deptPerson(*sim, 2, "Cooking", 11);
    sim->step();
    CHECK(deptSend(*sim, SetWorkPriorityCommand{mine, "Hauling", 1}).empty());
    CHECK(sim->departments().setByHand(mine));
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoAssign)).empty());
    CHECK(deptPriority(*sim, mine, "Growing") == 3);
    {  // a save made while they are on another map remembers it too
        entt::registry& reg = sim->things().registry();
        const Colonist person = reg.get<Colonist>(mine);
        reg.remove<Colonist>(mine);
        reg.emplace<AwayPawn>(mine);
        const DepartmentsSaved saved = sim->departments().saved();
        CHECK(std::count(saved.byHand.begin(), saved.byHand.end(), mine) == 1);
        CHECK(std::count(saved.known.begin(), saved.known.end(), mine) == 1);
        reg.remove<AwayPawn>(mine);
        reg.emplace<Colonist>(mine, person);
    }
    CHECK(deptPriority(*sim, other, "Construction") == 1);

    CHECK(deptSend(*sim, SetWorkPriorityCommand{other, "Cleaning", 4}).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoUndo)).empty());
    CHECK(deptPriority(*sim, other, "Construction") == 3);
    CHECK(deptPriority(*sim, other, "Cleaning") == 4);  // changed since: stays
    CHECK(deptPriority(*sim, third, "Cooking") == 3);
    CHECK_FALSE(deptSend(*sim, deptOrder(DepartmentAction::AutoUndo)).empty());

    // Unless the player says so too.
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoAssign, 0, "", 1)).empty());
    CHECK(deptPriority(*sim, mine, "Growing") == 1);
    CHECK_FALSE(sim->departments().setByHand(mine));
}

TEST_CASE("Auto assign: with departments it works inside them, moves people between them, and one press puts them back") {
    const auto sim = deptSim();
    const char* const skills[] = {"Plants", "Construction", "Crafting", "Mining", "Cooking", "Intellectual"};
    for (int n = 0; n < 40; ++n) {
        deptPerson(*sim, n, skills[n % 6], 6 + n % 9);
    }
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::SetUp)).empty());
    const DepartmentSystem& d = sim->departments();
    DEPT_REQUIRE(!d.departments().empty());
    std::vector<uint32_t> before;
    std::vector<std::vector<uint8_t>> work;
    const auto look = [&](std::vector<uint32_t>& where, std::vector<std::vector<uint8_t>>& what) {
        where.clear();
        what.clear();
        for (const Entity pawn : d.people()) {
            where.push_back(d.of(pawn) != nullptr ? d.of(pawn)->id : 0);
            what.emplace_back();
            for (const WorkPriority& w : sim->things().registry().get<WorkSettings>(pawn).entries) {
                what.back().push_back(w.priority);
            }
        }
    };
    look(before, work);
    const std::vector<AssignChange> plan = d.planAssign(kNoEntity, false);
    DEPT_REQUIRE(std::any_of(plan.begin(), plan.end(), [](const AssignChange& c) { return c.changes; }));
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoAssign)).empty());
    for (const AssignChange& c : plan) {
        CHECK((d.of(c.pawn) != nullptr ? d.of(c.pawn)->id : 0) == c.department);
    }
    for (const Department& dept : d.departments()) {
        INFO(dept.name);
        const std::vector<Entity> all = d.people();
        const auto inIt = std::count_if(all.begin(), all.end(), [&](Entity pawn) { return d.of(pawn) == &dept; });
        CHECK(inIt <= d.target(dept) + 1);
    }
    // The orders of the department go on: an hour later everyone still has what they were given.
    std::vector<uint32_t> where;
    std::vector<std::vector<uint8_t>> what;
    std::vector<uint32_t> later;
    std::vector<std::vector<uint8_t>> laterWork;
    look(where, what);
    for (int s = 0; s < 3700; ++s) {
        sim->step();
    }
    look(later, laterWork);
    CHECK(where == later);
    CHECK(what == laterWork);

    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoUndo)).empty());
    look(later, laterWork);
    CHECK(later == before);
    CHECK(laterWork == work);
}

TEST_CASE("Auto assign: saves keep the ratios, the switch, who is new and what can be taken back") {
    const auto sim = deptSim();
    for (int n = 0; n < 9; ++n) {
        deptPerson(*sim, n, n % 2 == 0 ? "Plants" : "Mining", 5 + n);
    }
    sim->step();
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::Ratio, 0, "Farmer", 200)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoNew, 0, "", 0)).empty());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoAssign)).empty());
    const SaveLoadResult loaded = loadSim(saveSim(*sim), deptDefs());
    INFO(loaded.error);
    DEPT_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(loaded.sim->departments().ratio(deptRole(*loaded.sim, "Farmer")) == 200);
    CHECK_FALSE(loaded.sim->departments().assignsNew());
    CHECK(deptSend(*sim, deptOrder(DepartmentAction::AutoUndo)).empty());
    CHECK(deptSend(*loaded.sim, deptOrder(DepartmentAction::AutoUndo)).empty());
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}
