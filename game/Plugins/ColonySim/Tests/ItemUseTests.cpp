// Items somebody uses (docs/design/items-used.md): healer serums, neurotrainers, techprof cores, books, resonance lances
// and pulsers; what worn sights and foil do; tool cabinets, the emanator and the chemreactor. With the game's real data.
#include "ColonySim/Animals.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Research.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define USE_REQUIRE(...)                                   \
    do {                                                   \
        const bool useOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(useOk, #__VA_ARGS__);                \
        if (!useOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::unique_ptr<Sim> useSim() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return std::make_unique<Sim>(SimSettings{11, 96, 0, 0, true}, defs);
}

Entity usePerson(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
    return pawn;
}

// Uses the item beside them and waits until it has been. False with the reason if it can't be.
bool useIt(Sim& sim, Entity pawn, Entity item, std::string* why = nullptr) {
    sim.submit(SpecialOrderCommand{pawn, "use", item});
    for (int i = 0; i < 4000; ++i) {
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == EventType::CommandFailed) {
                if (why != nullptr) {
                    *why = e.message;
                }
                return false;
            }
        }
        const Worker* w = sim.things().registry().try_get<Worker>(pawn);
        if (i > 1 && (w == nullptr || w->job.type != JobType::Special)) {
            return true;
        }
    }
    return false;
}

void useWear(Sim& sim, Entity pawn, const char* def) {
    entt::registry& reg = sim.things().registry();
    const Entity piece = sim.things().make(sim.defs().idOf("Things", def));
    reg.get_or_emplace<Gear>(pawn).apparel.push_back(piece);
}

}  // namespace

TEST_CASE("items used: a healer serum mends the worst thing wrong") {
    auto simPtr = useSim();
    Sim& sim = *simPtr;
    const entt::registry& reg = sim.things().registry();
    const Entity ana = usePerson(sim, CellPos{20, 20, 0});
    std::string why;
    CHECK_FALSE(useIt(sim, ana, sim.things().spawn("MechSerumHealer", CellPos{21, 20, 0}), &why));
    CHECK(why.find("nothing wrong") != std::string::npos);

    const std::vector<std::string> parts = sim.health().partLabels(reg.get<Thing>(ana).def);
    const int arm = static_cast<int>(std::find(parts.begin(), parts.end(), std::string("left arm")) - parts.begin());
    USE_REQUIRE(arm < static_cast<int>(parts.size()));
    USE_REQUIRE(sim.health().removePart(ana, arm, 1.0f));
    CHECK_FALSE(reg.get<Health>(ana).missing.empty());
    const Entity serum = sim.things().spawn("MechSerumHealer", CellPos{21, 21, 0});
    CHECK(useIt(sim, ana, serum));
    CHECK(reg.get<Health>(ana).missing.empty());
    CHECK_FALSE(sim.things().exists(serum));
}

TEST_CASE("items used: a neurotrainer teaches the skill they care for most") {
    auto simPtr = useSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = usePerson(sim, CellPos{20, 20, 0});
    Colonist& c = reg.get<Colonist>(ana);
    c.skills.clear();
    SkillRecord cook;
    cook.def = "Cooking";
    cook.level = 8;
    SkillRecord grow;
    grow.def = "Plants";
    grow.level = 2;
    grow.passion = Passion::Major;
    c.skills = {cook, grow};
    CHECK(useIt(sim, ana, sim.things().spawn("Neurotrainer", CellPos{21, 20, 0})));
    const std::vector<SkillRecord>& now = reg.get<Colonist>(ana).skills;
    CHECK(now[0].level == 8);
    CHECK(now[1].level >= 9);  // 50,000 experience without passion or a daily limit
    CHECK(now[1].xpToday == doctest::Approx(0.0f));
}

TEST_CASE("items used: a techprof core finishes the project under way") {
    auto simPtr = useSim();
    Sim& sim = *simPtr;
    const Entity ana = usePerson(sim, CellPos{20, 20, 0});
    const Entity core = sim.things().spawn("TechprofSubpersonaCore", CellPos{21, 20, 0});
    std::string why;
    CHECK_FALSE(useIt(sim, ana, core, &why));
    CHECK(why.find("nothing is being researched") != std::string::npos);
    sim.submit(SetResearchCommand{"Smithing"});
    CHECK(useIt(sim, ana, core));
    CHECK(sim.research().isDone("Smithing"));
    CHECK_FALSE(sim.things().exists(core));
}

TEST_CASE("items used: a book is read for fun and kept") {
    auto simPtr = useSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = usePerson(sim, CellPos{20, 20, 0});
    reg.get_or_emplace<Joy>(ana).level = 0.3f;
    const Entity book = sim.things().spawn("Book", CellPos{21, 20, 0});
    CHECK(useIt(sim, ana, book));
    CHECK(reg.get<Joy>(ana).level > 0.4f);
    CHECK(sim.things().exists(book));
}

TEST_CASE("items used: a lance strikes the nearest enemy, twice, and the pulser turns wild animals") {
    auto simPtr = useSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = usePerson(sim, CellPos{20, 20, 0});
    const Entity lance = sim.things().spawn("PsychicShockLance", CellPos{21, 20, 0});
    std::string why;
    CHECK_FALSE(useIt(sim, ana, lance, &why));
    CHECK(why.find("no enemy") != std::string::npos);
    std::vector<Entity> foes;
    for (const int x : {40, 44}) {
        const Entity foe = sim.things().spawn("Human", CellPos{x, 20, 0});
        sim.submit(SetFactionCommand{foe, 2});
        foes.push_back(foe);
    }
    sim.step();
    CHECK(useIt(sim, ana, lance));
    sim.stepMany(60);  // they drop within a moment
    CHECK(sim.health().incapacitated(foes[0]));
    CHECK_FALSE(sim.health().incapacitated(foes[1]));
    CHECK(sim.things().exists(lance));
    CHECK(useIt(sim, ana, lance));
    sim.stepMany(60);  // they drop within a moment
    CHECK(sim.health().incapacitated(foes[1]));
    CHECK_FALSE(sim.things().exists(lance));  // two charges

    const Entity third = sim.things().spawn("Human", CellPos{42, 24, 0});
    sim.submit(SetFactionCommand{third, 2});
    sim.step();
    CHECK(useIt(sim, ana, sim.things().spawn("PsychicInsanityLance", CellPos{21, 20, 0})));
    CHECK(ResonanceSystem::frenzied(reg, third));

    const Entity hare = sim.things().spawn("Hare", CellPos{80, 80, 0});
    sim.step();
    USE_REQUIRE(reg.all_of<Animal>(hare));
    reg.get<Animal>(hare).wild = true;
    CHECK(useIt(sim, ana, sim.things().spawn("PsychicAnimalPulser", CellPos{21, 20, 0})));
    CHECK(reg.get<Animal>(hare).temper == AnimalTemper::Manhunter);
}

TEST_CASE("items used: worn sights, bandoliers and foil do what they say") {
    auto simPtr = useSim();
    Sim& sim = *simPtr;
    const entt::registry& reg = sim.things().registry();
    const Entity ana = usePerson(sim, CellPos{20, 20, 0});
    const float bare = sim.resonance().sensitivity(ana);
    CHECK(bare > 0.5f);
    const ApparelStats stats(sim.defs());
    CHECK(stats.gunAids(reg, ana).skill == doctest::Approx(0.0f));
    useWear(sim, ana, "Apparel_Cyberscope");
    useWear(sim, ana, "Apparel_Bandolier");
    CHECK(stats.gunAids(reg, ana).skill == doctest::Approx(0.5f));
    CHECK(stats.gunAids(reg, ana).aiming == doctest::Approx(0.9f));
    CHECK(stats.gunAids(reg, ana).cooldown == doctest::Approx(0.9f));
    useWear(sim, ana, "Apparel_PsychicFoilHelmet");
    CHECK(sim.resonance().sensitivity(ana) == doctest::Approx(std::max(0.0f, bare - 0.9f)));
}

TEST_CASE("facilities: tool cabinets speed benches, two at most, and the emanator soothes") {
    auto simPtr = useSim();
    Sim& sim = *simPtr;
    const Entity bench = sim.things().spawn("TailorBenchHand", CellPos{30, 30, 0});
    USE_REQUIRE(bench != kNoEntity);
    CHECK(sim.facilities().benchFactor(bench) == doctest::Approx(1.0f));
    sim.things().spawn("ToolCabinet", CellPos{34, 30, 0});
    sim.step();
    CHECK(sim.facilities().benchFactor(bench) == doctest::Approx(1.06f));
    sim.things().spawn("ToolCabinet", CellPos{34, 32, 0});
    sim.things().spawn("ToolCabinet", CellPos{34, 34, 0});
    sim.things().spawn("ToolCabinet", CellPos{60, 60, 0});
    sim.step();
    CHECK(sim.facilities().benchFactor(bench) == doctest::Approx(1.12f));

    const Entity ana = usePerson(sim, CellPos{50, 52, 0});
    for (int x = 44; x <= 52; ++x) {
        sim.things().spawn("PowerConduit", CellPos{x, 50, 0});
    }
    sim.things().spawn("PsychicEmanator", CellPos{50, 49, 0});
    sim.step();
    CHECK_FALSE(sim.facilities().soothed(ana));  // no power
    sim.things().spawn("VanometricPowerCell", CellPos{46, 48, 0});
    sim.stepMany(10);
    CHECK(sim.facilities().soothed(ana));
    useWear(sim, ana, "Apparel_PsychicFoilHelmet");
    CHECK(sim.facilities().soothed(ana) == (sim.resonance().sensitivity(ana) > 0.0f));
}

TEST_CASE("facilities: the chemreactor makes chemfuel out of nothing") {
    auto simPtr = useSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    for (int x = 20; x <= 30; ++x) {
        sim.things().spawn("PowerConduit", CellPos{x, 30, 0});
    }
    sim.things().spawn("VanometricPowerCell", CellPos{21, 28, 0});
    const Entity reactor = sim.things().spawn("InfiniteChemreactor", CellPos{27, 28, 0});
    USE_REQUIRE(reactor != kNoEntity);
    sim.stepMany(10);
    USE_REQUIRE(reg.all_of<Facility>(reactor));
    reg.get<Facility>(reactor).progress = 10.0 * 86400.0 - 5.0;
    sim.stepMany(600);
    int fuel = 0;
    for (const auto [e, thing, stack] : reg.view<const Thing, const StackCount>().each()) {
        fuel += thing.def == sim.defs().idOf("Things", "Chemfuel") ? stack.count : 0;
    }
    CHECK(fuel == 75);
}
