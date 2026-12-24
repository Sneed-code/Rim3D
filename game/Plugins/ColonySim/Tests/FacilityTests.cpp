// Buildings with an effect of their own (docs/design/facilities.md): graves, pods, instruments, smoke, the machine
// workshop, genes, beacons and the rest, with the game's real data.

#include "ColonySim/Colonist.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Gas.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Landing.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Power.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Quests.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace colony;

#define FAC_REQUIRE(...)                                  \
    do {                                                  \
        const bool facOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(facOk, #__VA_ARGS__);               \
        if (!facOk) {                                     \
            return;                                       \
        }                                                 \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> facDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A flat map with a power line along y = 30: a building whose edge touches it has power (`facPower`).
std::unique_ptr<Sim> facSim() { return std::make_unique<Sim>(SimSettings{7, 64, 0, 0, true}, facDefs()); }

void facPower(Sim& sim) {
    for (int x = 2; x <= 60; ++x) {
        sim.things().spawn("PowerConduit", CellPos{x, 30, 0});
    }
    for (int x = 3; x <= 9; x += 2) {
        sim.things().spawn("VanometricPowerCell", CellPos{x, 28, 0});
    }
}

Entity facPerson(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.jobs().addWorker(pawn);
    for (int h = 0; h < 24; ++h) {
        sim.submit(SetScheduleCommand{pawn, h, ScheduleKind::Work});
    }
    return pawn;
}

Facility& facOf(Sim& sim, Entity b) { return sim.things().registry().get<Facility>(b); }

bool facOffers(const Sim& sim, Entity b, const std::string& id) {
    const auto all = sim.facilities().actions(b);
    return std::any_of(all.begin(), all.end(), [&](const FacilityAction& a) { return a.id == id; });
}

bool facSays(const Sim& sim, Entity b, const std::string& part) {
    const auto all = sim.facilities().lines(b);
    return std::any_of(all.begin(), all.end(), [&](const std::string& l) { return l.find(part) != std::string::npos; });
}

int facItems(const Sim& sim, const char* def) {
    int n = 0;
    const DefId id = sim.defs().idOf("Things", def);
    for (const auto [e, thing, stack, pos] : sim.things().registry().view<const Thing, const StackCount, const Position>().each()) {
        n += thing.def == id ? stack.count : 0;
    }
    return n;
}

// A stockpile at (40..47, 40..47) with these items in it.
void facStore(Sim& sim, const std::vector<std::pair<const char*, int>>& items) {
    sim.submit(CreateStockpileCommand{CellRect{40, 40, 8, 8, 0}});
    int at = 0;
    for (const auto& [name, count] : items) {
        for (int left = count; left > 0;) {
            const Entity e = sim.things().spawn(name, CellPos{40 + at % 8, 40 + at / 8, 0});
            ++at;
            StackCount* stack = e != kNoEntity ? sim.things().registry().try_get<StackCount>(e) : nullptr;
            if (stack == nullptr) {
                break;
            }
            stack->count = std::min(left, static_cast<int>(sim.defs().get(sim.defs().idOf("Things", name)).integer("stackLimit", 75)));
            left -= stack->count;
        }
    }
}

bool facRun(Sim& sim, int limit, const std::function<bool()>& done) {
    for (int i = 0; i < limit; ++i) {
        sim.step();
        if (done()) {
            return true;
        }
    }
    return false;
}

bool facInside(const Sim& sim, Entity pawn, Entity b) {
    const InsideFacility* in = sim.things().registry().try_get<InsideFacility>(pawn);
    return in != nullptr && in->building == b;
}

std::string facFailure(const Sim& sim) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            return e.message;
        }
    }
    return "";
}

// Jumps a cycle to its last seconds.
void facNearlyDone(Sim& sim, Entity b) {
    Facility& f = facOf(sim, b);
    f.progress = std::max(0.0, f.needed - 3.0);
}

float facMood(const Sim& sim, Entity pawn, const char* thought) {
    const Mood* mood = sim.things().registry().try_get<Mood>(pawn);
    if (mood == nullptr) {
        return 0.0f;
    }
    return static_cast<float>(std::count_if(mood->memories.begin(), mood->memories.end(), [&](const Memory& m) { return m.def == thought; }));
}

}  // namespace

TEST_CASE("facilities: every idle building has a kind the sim knows, a sentence for its panel, and sane data") {
    auto sim = facSim();
    const DefDatabase& defs = sim->defs();
    for (const char* name :
         {"Grave", "Sarcophagus", "GibbetCage", "Skullspike", "Piano", "Harp", "Harpsichord", "Drum", "Lightball", "Loudspeaker",
          "Burnbong", "Autobong", "SleepAccelerator", "CryptosleepCasket", "BiosculpterPod", "NeuralSupercharger", "MechGestator",
          "SubcoreEncoder", "MechRecharger", "BandNode", "MechBooster", "SubcoreSoftscanner", "SubcoreRipscanner", "ToxifierGenerator",
          "WastepackAtomizer", "GeneExtractor", "GeneBank", "GeneAssembler", "Lectern", "Reliquary", "AltarSmall", "Ideogram", "Throne",
          "SlabBed", "VacBarrier", "OxygenPump", "OrbitalScanner", "ShipLandingBeacon", "GrowthVat", "HoldingPlatform", "SerumCentrifuge"}) {
        const FacilitySpec& spec = sim->facilities().specOf(defs.idOf("Things", name));
        CHECK_MESSAGE(spec.kind != FacilityKind::None, std::string(name));
        CHECK_MESSAGE(!spec.effect.empty(), std::string(name));
    }
    for (const char* name : {"NeuralSupercharge", "GeneShock", "GenesRegrowing", "ScanningSickness"}) {
        CHECK_MESSAGE(defs.idOf("Hediffs", name).valid(), std::string(name));
    }
}

TEST_CASE("facilities: a hauler lays our dead in the sarcophagus, a stranger in the grave only when told to") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity hauler = facPerson(sim, CellPos{20, 20, 0});
    const Entity ours = facPerson(sim, CellPos{24, 20, 0});
    const Entity raider = sim.things().spawn("Human", CellPos{26, 22, 0});
    std::string error;
    FAC_REQUIRE(sim.fighters().setFaction(raider, 2, error));
    const Entity grave = sim.things().spawn("Grave", CellPos{16, 20, 0});
    const Entity tomb = sim.things().spawn("Sarcophagus", CellPos{12, 20, 0});
    sim.health().kill(ours, DeathCause::VitalPartLost);
    sim.health().kill(raider, DeathCause::VitalPartLost);
    CHECK_FALSE(sim.facilities().recreationAllowed(grave, hauler));  // nobody to visit yet
    FAC_REQUIRE(facRun(sim, 3000, [&] { return facInside(sim, ours, tomb); }));
    CHECK(facSays(sim, tomb, "Here lies"));
    CHECK(sim.facilities().recreationAllowed(tomb, hauler));
    sim.stepMany(600);
    CHECK(facOf(sim, grave).held == kNoEntity);  // the raider is still there to loot
    FAC_REQUIRE(reg.all_of<LyingDead>(raider));
    reg.get<LyingDead>(raider).since -= kSecondsPerDay;
    sim.stepMany(600);
    CHECK(facOf(sim, grave).held == kNoEntity);  // enemies don't matter (burials.md)
    sim.submit(FacilityCommand{raider, "body:bury", kNoEntity});
    FAC_REQUIRE(facRun(sim, 3000, [&] { return facInside(sim, raider, grave); }));
    CHECK(reg.get<Worker>(hauler).job.type != JobType::CarryToFacility);

    // A tomb never takes a stranger, and a body that is taken out lies on the ground again.
    sim.submit(FacilityCommand{grave, "open", kNoEntity});
    sim.step();
    CHECK(sim.things().spawned(raider));
    CHECK(facOf(sim, grave).held == kNoEntity);
    std::string why;
    CHECK_FALSE(sim.facilities().takes(tomb, raider, &why));

    // Taking the building away puts its body back on the ground.
    sim.things().destroy(tomb);
    sim.stepMany(3);
    CHECK(sim.things().spawned(ours));
}

TEST_CASE("facilities: only someone with a bond minds a body left lying, and is glad of a tomb") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity buddy = facPerson(sim, CellPos{20, 20, 0});
    const Entity other = facPerson(sim, CellPos{22, 20, 0});
    const Entity dead = facPerson(sim, CellPos{24, 20, 0});
    sim.step();
    // Friends: both think the world of each other. (A lover's bond ends at the death; Burials remembers who had one.)
    reg.get_or_emplace<Social>(buddy).memories.push_back(OpinionMemory{dead, "saved my life", 100.0f, 100 * kSecondsPerDay});
    reg.get_or_emplace<Social>(dead).memories.push_back(OpinionMemory{buddy, "saved my life", 100.0f, 100 * kSecondsPerDay});
    sim.health().kill(dead, DeathCause::VitalPartLost);
    sim.stepMany(121);
    FAC_REQUIRE(reg.all_of<LyingDead>(dead));
    CHECK_FALSE(sim.facilities().friendUnburied(buddy));
    reg.get<LyingDead>(dead).since -= kSecondsPerDay;
    CHECK(sim.facilities().friendUnburied(buddy));
    CHECK_FALSE(sim.facilities().friendUnburied(other));
    const Entity tomb = sim.things().spawn("Sarcophagus", CellPos{12, 20, 0});
    std::string error;
    FAC_REQUIRE(sim.facilities().putIn(tomb, dead, error));
    CHECK_FALSE(sim.facilities().friendUnburied(buddy));
    CHECK(facMood(sim, buddy, "FriendEntombed") == 1.0f);
    CHECK(facMood(sim, other, "FriendEntombed") == 0.0f);
}

TEST_CASE("facilities: spikes and filled cages frighten slaves, three at most") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    const Entity slave = facPerson(sim, CellPos{20, 20, 0});
    CHECK(sim.facilities().terrorFactor(slave) == doctest::Approx(1.0f));
    const Entity cage = sim.things().spawn("GibbetCage", CellPos{22, 20, 0});
    CHECK(sim.facilities().terrorFactor(slave) == doctest::Approx(1.0f));  // empty
    const Entity raider = sim.things().spawn("Human", CellPos{26, 22, 0});
    std::string error;
    FAC_REQUIRE(sim.fighters().setFaction(raider, 2, error));
    sim.health().kill(raider, DeathCause::VitalPartLost);
    FAC_REQUIRE(sim.facilities().putIn(cage, raider, error));
    const float one = sim.facilities().terrorFactor(slave);
    CHECK(one < 1.0f);
    for (int i = 0; i < 3; ++i) {
        sim.things().spawn("Skullspike", CellPos{18 + i, 18, 0});
    }
    const float all = sim.facilities().terrorFactor(slave);
    CHECK(all < one);
    sim.things().spawn("Skullspike", CellPos{18, 22, 0});
    CHECK(sim.facilities().terrorFactor(slave) == doctest::Approx(all));
}

TEST_CASE("facilities: a cryptosleep casket stops hunger and wounds until it is opened") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity pawn = facPerson(sim, CellPos{20, 20, 0});
    const Entity casket = sim.things().spawn("CryptosleepCasket", CellPos{25, 20, 0});
    sim.step();
    sim.submit(FacilityCommand{casket, "enter", pawn});
    FAC_REQUIRE(facRun(sim, 600, [&] { return facInside(sim, pawn, casket); }));
    CHECK(sim.facilities().inStasis(pawn));
    const float food = reg.get<Needs>(pawn).food;
    sim.stepMany(3000);
    CHECK(reg.get<Needs>(pawn).food == food);
    CHECK_FALSE(facOffers(sim, casket, "enter"));
    sim.submit(FacilityCommand{casket, "open", kNoEntity});
    sim.stepMany(2);
    CHECK(sim.things().spawned(pawn));
    CHECK_FALSE(sim.facilities().inStasis(pawn));
    sim.stepMany(3000);
    CHECK(reg.get<Needs>(pawn).food < food);
}

TEST_CASE("facilities: drugs and mood stand still in a cryptosleep casket, also after a load") {
    // Highs ran out and withdrawals grew on frozen people, and a loaded game then gave them another mood (soak, 384 seed 5 day 5).
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity pawn = facPerson(sim, CellPos{20, 20, 0});
    const Entity casket = sim.things().spawn("CryptosleepCasket", CellPos{25, 20, 0});
    sim.step();
    reg.emplace<Colonist>(pawn);
    const DefId high = sim.defs().idOf("Hediffs", "MindNumbSerumHigh");
    const bool dosed = sim.drugs().takeDose(pawn, sim.defs().idOf("Things", "MindNumbSerum"), sim.time().seconds);
    FAC_REQUIRE(dosed);
    sim.submit(FacilityCommand{casket, "enter", pawn});
    FAC_REQUIRE(facRun(sim, 600, [&] { return facInside(sim, pawn, casket); }));
    sim.stepMany(5);
    // Just about to run out: awake, a few seconds more would end it.
    sim.health().setEnvironmentSeverity(pawn, high, 0.00001f);
    const float level = reg.get<Mood>(pawn).level;
    sim.stepMany(300);
    CHECK(sim.health().environmentSeverity(pawn, high) == 0.00001f);
    CHECK(reg.get<Mood>(pawn).level == level);
    SaveLoadResult loaded = loadSim(saveSim(sim), facDefs());
    FAC_REQUIRE(loaded.sim != nullptr);
    sim.stepMany(300);
    loaded.sim->stepMany(300);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    sim.submit(FacilityCommand{casket, "open", kNoEntity});
    sim.stepMany(60);
    CHECK(sim.things().spawned(pawn));
    CHECK(sim.health().environmentSeverity(pawn, high) == 0.0f);
}

TEST_CASE("facilities: a biosculpter cycle takes meals from storage, makes one year younger, and stops without power") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    facPower(sim);
    const Entity pawn = facPerson(sim, CellPos{20, 24, 0});
    reg.get_or_emplace<Colonist>(pawn).age = 40;
    const Entity pod = sim.things().spawn("BiosculpterPod", CellPos{25, 27, 0});
    sim.stepMany(3);
    CHECK_FALSE(facSays(sim, pod, "no power"));
    sim.submit(FacilityCommand{pod, "enter", pawn});
    sim.step();
    CHECK(facFailure(sim) == "choose a cycle first");
    sim.submit(FacilityCommand{pod, "mode:age", kNoEntity});
    sim.submit(FacilityCommand{pod, "enter", pawn});
    sim.step();
    CHECK(facFailure(sim).find("needs 6") != std::string::npos);
    facStore(sim, {{"MealSimple", 8}});
    sim.step();
    sim.submit(FacilityCommand{pod, "enter", pawn});
    FAC_REQUIRE(facRun(sim, 900, [&] { return facInside(sim, pawn, pod); }));
    CHECK(facItems(sim, "MealSimple") == 2);
    CHECK(facOf(sim, pod).needed == doctest::Approx(8.0 * kSecondsPerDay));
    facNearlyDone(sim, pod);
    sim.stepMany(10);
    CHECK(sim.things().spawned(pawn));
    CHECK(reg.get<Colonist>(pawn).age == 39);
}

TEST_CASE("facilities: a softscan makes a standard subcore; the ripscanner takes only prisoners") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    facPower(sim);
    const Entity pawn = facPerson(sim, CellPos{20, 24, 0});
    const Entity soft = sim.things().spawn("SubcoreSoftscanner", CellPos{25, 27, 0});
    const Entity rip = sim.things().spawn("SubcoreRipscanner", CellPos{31, 28, 0});
    facStore(sim, {{"Steel", 100}, {"ComponentIndustrial", 8}});
    sim.stepMany(3);
    std::string why;
    CHECK_FALSE(sim.facilities().canUse(rip, pawn, why));
    CHECK(why == "the scan kills: prisoners only");
    sim.submit(FacilityCommand{soft, "enter", pawn});
    FAC_REQUIRE(facRun(sim, 900, [&] { return facInside(sim, pawn, soft); }));
    CHECK(facItems(sim, "Steel") == 50);
    CHECK(facItems(sim, "ComponentIndustrial") == 4);
    CHECK(facOf(sim, soft).needed == doctest::Approx(3.0 * kSecondsPerHour));
    facNearlyDone(sim, soft);
    sim.stepMany(10);
    CHECK(facItems(sim, "SubcoreStandard") == 1);
    CHECK_FALSE(sim.facilities().canUse(soft, pawn, why));  // sick from the scan

    const Entity prisoner = sim.things().spawn("Human", CellPos{34, 24, 0});
    sim.things().registry().emplace<Prisoner>(prisoner);
    std::string error;
    FAC_REQUIRE(sim.facilities().putIn(rip, prisoner, error));
    facNearlyDone(sim, rip);
    sim.stepMany(10);
    CHECK(facItems(sim, "SubcoreHigh") == 1);
    CHECK(sim.things().registry().get<Health>(prisoner).dead);
}

TEST_CASE("facilities: a gestator grows a friendly machine that guards, follows, recharges and leaves waste") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    facPower(sim);
    const Entity gestator = sim.things().spawn("MechGestator", CellPos{25, 28, 0});
    const Entity charger = sim.things().spawn("MechRecharger", CellPos{31, 29, 0});
    sim.stepMany(3);
    CHECK(sim.facilities().bandwidth() == 6);
    sim.things().spawn("BandNode", CellPos{35, 28, 0});
    sim.stepMany(3);
    CHECK(sim.facilities().bandwidth() == 7);

    const Recipe* recipe = sim.jobs().bills().recipe(sim.defs().idOf("Recipes", "GrowMech_Militor"));
    FAC_REQUIRE(recipe != nullptr);
    std::string error;
    FAC_REQUIRE(sim.facilities().grow(gestator, *recipe, error));
    CHECK_FALSE(sim.facilities().canGrow(gestator, *recipe));  // one at a time
    CHECK(sim.facilities().bandwidthUsed() == 1);
    CHECK(facSays(sim, gestator, "Growing"));
    facNearlyDone(sim, gestator);
    sim.stepMany(10);
    FAC_REQUIRE(sim.facilities().machines().size() == 1);
    const Entity mech = sim.facilities().machines().front();

    // It fights for the colony.
    const Entity raider = sim.things().spawn("Human", CellPos{cellOf(reg.get<Position>(mech)).x, 20, 0});
    FAC_REQUIRE(sim.fighters().setFaction(raider, 2, error));
    CHECK(facRun(sim, 1800, [&] { return !reg.get<Health>(raider).injuries.empty() || reg.get<Health>(raider).dead; }));
    sim.things().destroy(raider);

    // Low on energy it goes to the charger by itself; the charger drops a wastepack now and then.
    reg.get<ColonyMech>(mech).energy = 0.04f;
    reg.get<ColonyMech>(mech).waste = 0.99999f;
    FAC_REQUIRE(facRun(sim, 2400, [&] { return reg.get<ColonyMech>(mech).energy > 0.042f; }));
    CHECK(facItems(sim, "Wastepack") == 1);
    CHECK(facSays(sim, charger, "1 machine"));
    reg.get<ColonyMech>(mech).energy = 0.99995f;
    sim.stepMany(60);
    CHECK_FALSE(reg.get<ColonyMech>(mech).charging);

    // A booster near it.
    CHECK(sim.facilities().moveFactor(mech) == doctest::Approx(1.0f));
    const CellPos at = cellOf(reg.get<Position>(mech));
    sim.things().spawn("MechBooster", CellPos{at.x > 40 ? at.x - 5 : at.x + 5, 31, 0});
    sim.stepMany(3);
    CHECK(sim.facilities().moveFactor(mech) == doctest::Approx(1.15f));

    // Without energy it shuts down.
    sim.things().destroy(charger);
    reg.get<ColonyMech>(mech).energy = 0.0f;
    sim.stepMany(3);
    CHECK(reg.get<ColonyMech>(mech).dormant);
    CHECK(reg.all_of<Stunned>(mech));
}

TEST_CASE("facilities: machines told to follow walk after the main character") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    facPower(sim);
    const Entity gestator = sim.things().spawn("MechGestator", CellPos{25, 28, 0});
    const Entity hero = facPerson(sim, CellPos{50, 50, 0});
    reg.get_or_emplace<Colonist>(hero).protagonist = true;
    const Entity mech = sim.facilities().makeMachine(sim.defs().idOf("Things", "Mech_Scyther"), CellPos{20, 20, 0});
    FAC_REQUIRE(mech != kNoEntity);
    sim.stepMany(2);
    sim.submit(FacilityCommand{gestator, "machines:follow", kNoEntity});
    CHECK(facRun(sim, 1800, [&] {
        const Position& a = reg.get<Position>(mech);
        const Position& b = reg.get<Position>(hero);
        return std::hypot(a.x - b.x, a.y - b.y) < 9.0f;
    }));
}

TEST_CASE("facilities: a gene goes from one person to a bank to another person") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    facPower(sim);
    const Entity extractor = sim.things().spawn("GeneExtractor", CellPos{25, 28, 0});
    const Entity bank = sim.things().spawn("GeneBank", CellPos{29, 29, 0});
    const Entity assembler = sim.things().spawn("GeneAssembler", CellPos{33, 27, 0});
    const Entity giver = facPerson(sim, CellPos{25, 24, 0});
    const Entity taker = facPerson(sim, CellPos{33, 24, 0});
    facStore(sim, {{"MedicineIndustrial", 2}});
    sim.stepMany(3);
    std::string gene;
    for (const DefId id : sim.defs().idsOfKind("Genes")) {
        const Def& d = sim.defs().get(id);
        if (d.text("category") != "Cosmetic" && !d.text("label").empty()) {
            gene = d.defName();
            break;
        }
    }
    FAC_REQUIRE(!gene.empty());
    reg.emplace_or_replace<PawnGenes>(giver).genes = {gene};
    std::string error;
    FAC_REQUIRE(sim.facilities().putIn(extractor, giver, error));
    facNearlyDone(sim, extractor);
    sim.stepMany(10);
    FAC_REQUIRE(facOf(sim, bank).genes.size() == 1);
    CHECK(facOf(sim, bank).genes.front() == gene);
    std::string why;
    CHECK_FALSE(sim.facilities().canUse(extractor, giver, why));  // growing back

    sim.submit(FacilityCommand{assembler, "mode:" + gene, kNoEntity});
    sim.submit(FacilityCommand{assembler, "enter", taker});
    FAC_REQUIRE(facRun(sim, 900, [&] { return facInside(sim, taker, assembler); }));
    facNearlyDone(sim, assembler);
    sim.stepMany(10);
    FAC_REQUIRE(reg.all_of<ExtraGenes>(taker));
    CHECK(reg.get<ExtraGenes>(taker).genes == std::vector<std::string>{gene});
}

TEST_CASE("facilities: the supercharger charges for a day and sharpens one mind") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    facPower(sim);
    const Entity charger = sim.things().spawn("NeuralSupercharger", CellPos{25, 28, 0});
    const Entity pawn = facPerson(sim, CellPos{25, 24, 0});
    sim.stepMany(3);
    std::string why;
    CHECK_FALSE(sim.facilities().canUse(charger, pawn, why));
    facOf(sim, charger).progress = kSecondsPerDay - 2.0;
    sim.stepMany(5);
    CHECK(facSays(sim, charger, "ready"));
    sim.submit(FacilityCommand{charger, "use", pawn});
    FAC_REQUIRE(facRun(sim, 600, [&] { return sim.facilities().learningFactor(pawn) > 1.0f; }));
    CHECK(sim.facilities().learningFactor(pawn) == doctest::Approx(1.25f));
    CHECK(facSays(sim, charger, "Charging"));
}

TEST_CASE("facilities: a sleep accelerator, a slab bed and lights and speakers do their work") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    facPower(sim);
    const Entity bed = sim.things().spawn("Bed", CellPos{25, 26, 0});
    CHECK(sim.facilities().sleepFactor(bed) == doctest::Approx(1.0f));
    const Entity fast = sim.things().spawn("SleepAccelerator", CellPos{26, 29, 0});
    sim.things().spawn("PowerConduit", CellPos{26, 28, 0});
    sim.stepMany(3);
    CHECK_FALSE(facSays(sim, fast, "no power"));
    const Entity near = sim.things().spawn("Bed", CellPos{27, 28, 0});
    sim.stepMany(2);
    CHECK(sim.facilities().sleepFactor(near) == doctest::Approx(1.35f));
    CHECK(sim.facilities().sleepHunger(near) == doctest::Approx(1.2f));

    CHECK(sim.facilities().partyFactor(CellPos{45, 26, 0}) == doctest::Approx(1.0f));
    const Entity light = sim.things().spawn("Lightball", CellPos{45, 29, 0});
    sim.stepMany(3);
    const float withLight = sim.facilities().partyFactor(CellPos{45, 26, 0});
    CHECK(withLight > 1.0f);
    const Entity pawn = facPerson(sim, CellPos{44, 27, 0});
    const float quiet = sim.facilities().recreationFactor(light, pawn);
    sim.things().spawn("Loudspeaker", CellPos{47, 29, 0});
    sim.stepMany(3);
    CHECK(sim.facilities().recreationFactor(light, pawn) > quiet);
    CHECK(sim.facilities().partyFactor(CellPos{45, 26, 0}) > withLight);
}

TEST_CASE("facilities: a toxifier leaves a wastepack every three days and the atomizer eats it") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    facPower(sim);
    const Entity gen = sim.things().spawn("ToxifierGenerator", CellPos{25, 28, 0});
    const Entity atomizer = sim.things().spawn("WastepackAtomizer", CellPos{33, 28, 0});
    facPerson(sim, CellPos{28, 24, 0});
    sim.stepMany(3);
    facOf(sim, gen).progress = 3.0 * kSecondsPerDay - 2.0;
    sim.stepMany(5);
    CHECK(facItems(sim, "Wastepack") == 1);
    FAC_REQUIRE(facRun(sim, 3000, [&] { return reg.get<Fuel>(atomizer).amount > 0.5f; }));
    CHECK(facItems(sim, "Wastepack") == 0);
    const float before = reg.get<Fuel>(atomizer).amount;
    sim.stepMany(3600);
    CHECK(reg.get<Fuel>(atomizer).amount == doctest::Approx(before - 2.0f / 24.0f).epsilon(0.05));
}

TEST_CASE("facilities: an oxygen pump clears a gassed room and a powered vac barrier keeps gas out") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    facPower(sim);
    // A room at 20..26, 31..37 whose wall stands on the power line's far side.
    const auto build = [&](int x0, bool barrier) {
        for (int y = 31; y <= 37; ++y) {
            for (int x = x0; x <= x0 + 6; ++x) {
                if (x == x0 || x == x0 + 6 || y == 31 || y == 37) {
                    sim.things().spawn(barrier && x == x0 + 3 && y == 31 ? "VacBarrier" : "Wall", CellPos{x, y, 0});
                }
            }
        }
    };
    build(20, false);
    sim.things().spawn("VanometricPowerCell", CellPos{21, 32, 0});  // its own power, inside
    sim.things().spawn("PowerConduit", CellPos{22, 32, 0});
    const Entity pump = sim.things().spawn("OxygenPump", CellPos{23, 32, 0});
    sim.rooms().update();
    sim.stepMany(3);
    CHECK_FALSE(facSays(sim, pump, "no power"));
    sim.gas().release(GasKind::Tox, 23.5f, 34.5f, 1.5f, 200);
    const size_t gassed = sim.gas().count();
    CHECK(gassed > 0);
    sim.stepMany(400);
    CHECK(sim.gas().count() == 0);

    build(40, true);
    sim.rooms().update();
    sim.stepMany(3);
    CHECK(sim.map().walkable(CellPos{43, 31, 0}));
    sim.gas().release(GasKind::Tox, 43.5f, 34.5f, 1.5f, 255);
    bool leaked = false;
    for (int i = 0; i < 300; ++i) {
        sim.step();
        leaked = leaked || sim.gas().density(CellPos{43, 30, 0}, GasKind::Tox) > 0;
    }
    CHECK(sim.gas().count() > 0);
    CHECK_FALSE(leaked);
}

TEST_CASE("facilities: the orbital scanner finds a quest, and four beacons mark a landing place") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    facPower(sim);
    const Entity pawn = facPerson(sim, CellPos{10, 10, 0});
    sim.things().registry().get_or_emplace<Colonist>(pawn).nickName = "Ada";
    const Entity scanner = sim.things().spawn("OrbitalScanner", CellPos{25, 28, 0});
    sim.stepMany(3);
    const size_t before = sim.quests().state().quests.size();
    facOf(sim, scanner).progress = 6.0 * kSecondsPerDay - 2.0;
    sim.stepMany(5);
    CHECK(sim.quests().state().quests.size() == before + 1);

    CHECK(sim.facilities().beaconCells().empty());
    Entity last = kNoEntity;
    for (const CellPos c : {CellPos{40, 31, 0}, CellPos{52, 31, 0}, CellPos{40, 43, 0}, CellPos{52, 43, 0}}) {
        last = sim.things().spawn("ShipLandingBeacon", c);
    }
    for (int y = 32; y <= 43; ++y) {
        sim.things().spawn("PowerConduit", CellPos{39, y, 0});
        sim.things().spawn("PowerConduit", CellPos{53, y, 0});
    }
    sim.things().spawn("PowerConduit", CellPos{39, 31, 0});
    sim.things().spawn("PowerConduit", CellPos{53, 31, 0});
    sim.stepMany(3);
    CHECK(sim.facilities().beaconCells().size() == 11 * 11);
    CHECK(facSays(sim, last, "A landing place is marked"));
}

TEST_CASE("facilities: a speech gathers listeners, changes their mood and needs a rest after") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity lectern = sim.things().spawn("Lectern", CellPos{30, 20, 0});
    const Entity speaker = facPerson(sim, CellPos{30, 17, 0});
    const Entity a = facPerson(sim, CellPos{27, 20, 0});
    const Entity b = facPerson(sim, CellPos{33, 20, 0});
    sim.stepMany(3);
    sim.submit(FacilityCommand{lectern, "use", speaker});
    FAC_REQUIRE(facRun(sim, 600, [&] { return facOf(sim, lectern).needed > 0.0; }));
    CHECK(facSays(sim, lectern, "going on"));
    FAC_REQUIRE(facRun(sim, 4000, [&] { return facOf(sim, lectern).needed == 0.0; }));
    for (const Entity p : {a, b}) {
        CHECK(facMood(sim, p, "SpeechTerrible") + facMood(sim, p, "SpeechPoor") + facMood(sim, p, "SpeechGood") +
                  facMood(sim, p, "SpeechInspiring") == 1.0f);
    }
    CHECK(reg.valid(speaker));
    sim.submit(FacilityCommand{lectern, "use", speaker});
    sim.step();
    CHECK(facFailure(sim) == "nobody wants another speech yet");
}

TEST_CASE("facilities: a relic on show can be admired and taken out again") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    const Entity pawn = facPerson(sim, CellPos{20, 20, 0});
    const Entity box = sim.things().spawn("Reliquary", CellPos{25, 20, 0});
    facStore(sim, {{"TechprofSubpersonaCore", 1}});
    sim.stepMany(2);
    CHECK_FALSE(sim.facilities().recreationAllowed(box, pawn));
    sim.submit(FacilityCommand{box, "relic:TechprofSubpersonaCore", kNoEntity});
    sim.step();
    CHECK(facItems(sim, "TechprofSubpersonaCore") == 0);
    CHECK(sim.facilities().recreationAllowed(box, pawn));
    sim.submit(FacilityCommand{box, "takeRelic", kNoEntity});
    sim.step();
    CHECK(facItems(sim, "TechprofSubpersonaCore") == 1);
}

TEST_CASE("facilities: autobong smoke gets people near it high; the burnbong needs leaves") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    facPower(sim);
    const Entity bong = sim.things().spawn("Autobong", CellPos{25, 28, 0});
    const Entity near = facPerson(sim, CellPos{25, 26, 0});
    sim.things().registry().get_or_emplace<Colonist>(near).nickName = "Bo";  // only whole people can get high
    sim.step();
    const DefId high = sim.defs().idOf("Hediffs", "SmokeleafHigh");
    std::string error;
    CHECK(sim.fighters().draft(near, true, error));  // stands still
    sim.stepMany(130);
    CHECK(sim.health().environmentSeverity(near, high) == 0.0f);  // no leaves yet
    sim.jobs().fuel().add(bong, 25);
    sim.stepMany(181);
    CHECK(sim.health().environmentSeverity(near, high) > 0.0f);

    const Entity pot = sim.things().spawn("Burnbong", CellPos{50, 20, 0});
    const Entity pawn = facPerson(sim, CellPos{50, 17, 0});
    sim.stepMany(2);
    CHECK_FALSE(sim.facilities().recreationAllowed(pot, pawn));
    CHECK(facSays(sim, pot, "Out of smokeleaf"));
}

TEST_CASE("facilities: an EMP mine stuns the machine that steps on it") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    sim.things().spawn("TrapIEDEMP", CellPos{20, 20, 0});
    const Entity machine = sim.things().spawn("Mech_Scyther", CellPos{30, 20, 0});
    std::string error;
    FAC_REQUIRE(sim.fighters().setFaction(machine, 2, error));
    sim.step();
    Position& pos = reg.get<Position>(machine);
    pos.x = 20.5f;
    pos.y = 20.5f;
    sim.step();
    CHECK(reg.all_of<Stunned>(machine));
}

TEST_CASE("facilities: a growth vat grows a body from storage, and the gestator is done in half the time") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    facPower(sim);
    const Entity vat = sim.things().spawn("GrowthVat", CellPos{25, 28, 0});
    const Entity gestator = sim.things().spawn("MechGestator", CellPos{33, 28, 0});
    facStore(sim, {{"Steel", 60}, {"Chemfuel", 30}});
    sim.stepMany(3);
    CHECK(facSays(sim, vat, "Choose a body"));
    sim.submit(FacilityCommand{vat, "mode:MechBodyLight", kNoEntity});
    FAC_REQUIRE(facRun(sim, 200, [&] { return facOf(sim, vat).needed > 0.0; }));
    CHECK(facItems(sim, "Steel") == 35);
    CHECK(facItems(sim, "Chemfuel") == 20);
    CHECK(facSays(sim, vat, "Growing: light machine body"));
    facNearlyDone(sim, vat);
    sim.stepMany(5);
    CHECK(facItems(sim, "MechBodyLight") == 1);
    // One is kept ready, and no more.
    sim.stepMany(300);
    CHECK(facItems(sim, "MechBodyLight") == 1);
    CHECK(facOf(sim, vat).needed == 0.0);
    CHECK(facItems(sim, "Steel") == 35);

    const Recipe* recipe = sim.jobs().bills().recipe(sim.defs().idOf("Recipes", "GrowMech_Militor"));
    FAC_REQUIRE(recipe != nullptr);
    std::string error;
    // The body lies beside the vat, not in storage: the gestator starts without it.
    FAC_REQUIRE(sim.facilities().grow(gestator, *recipe, error));
    CHECK(facOf(sim, gestator).needed == doctest::Approx(kSecondsPerDay));
    sim.submit(FacilityCommand{gestator, "stop", kNoEntity});
    facStore(sim, {{"MechBodyLight", 1}});
    sim.stepMany(3);
    CHECK(facSays(sim, gestator, "Vat bodies ready"));
    FAC_REQUIRE(sim.facilities().grow(gestator, *recipe, error));
    CHECK(facOf(sim, gestator).needed == doctest::Approx(kSecondsPerDay / 2.0));
    CHECK(facItems(sim, "MechBodyLight") == 1);

    const DefDatabase& defs = sim.defs();
    CHECK(sim.facilities().bodyFor(defs.idOf("Things", "Mech_Lancer")) == defs.idOf("Things", "MechBodyMedium"));
    CHECK(sim.facilities().bodyFor(defs.idOf("Things", "Mech_Centipede")) == defs.idOf("Things", "MechBodyHeavy"));
}

TEST_CASE("facilities: a downed brood insect is chained up, bled for ichor, and can break loose") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity platform = sim.things().spawn("HoldingPlatform", CellPos{30, 30, 0});
    const Entity insect = sim.things().spawn("Megaspider", CellPos{24, 30, 0});
    const Entity hare = sim.things().spawn("Hare", CellPos{50, 10, 0});
    sim.stepMany(2);
    std::string why;
    CHECK(sim.facilities().candidates(platform).empty());  // it is on its feet
    CHECK_FALSE(sim.facilities().takes(platform, hare, &why));

    // Down, by blood loss.
    reg.get<Health>(insect).bloodLoss = 0.75f;
    sim.health().refresh(insect);
    FAC_REQUIRE(sim.health().incapacitated(insect));
    CHECK(sim.facilities().candidates(platform) == std::vector<Entity>{insect});
    facPerson(sim, CellPos{22, 26, 0});
    sim.submit(FacilityCommand{platform, "enter", insect});
    FAC_REQUIRE(facRun(sim, 3000, [&] { return facOf(sim, platform).held == insect; }));
    CHECK(facInside(sim, insect, platform));
    CHECK(sim.things().spawned(insect));  // still there to be seen

    // Healthy again, it stays down; it gives 4.8 a day.
    reg.get<Health>(insect).bloodLoss = 0.0f;
    sim.health().refresh(insect);
    sim.stepMany(30);
    CHECK(sim.health().incapacitated(insect));
    CHECK(facSays(sim, platform, "4.8 brood ichor a day"));
    facOf(sim, platform).progress = 0.9999;
    sim.stepMany(5);
    CHECK(facItems(sim, "BroodIchor") == 1);

    // It saves and loads in its chains.
    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, facDefs());
    FAC_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    CHECK(loaded.sim->health().incapacitated(insect));

    // A platform beaten to pieces lets it go.
    sim.things().destroy(platform);
    sim.stepMany(3);
    CHECK_FALSE(reg.all_of<InsideFacility>(insect));
    CHECK_FALSE(sim.health().incapacitated(insect));

    // And it can be let loose or killed by order.
    const Entity other = loaded.sim->facilities().candidates(platform).empty() ? facOf(*loaded.sim, platform).held : kNoEntity;
    FAC_REQUIRE(other != kNoEntity);
    loaded.sim->submit(FacilityCommand{platform, "putDown", kNoEntity});
    loaded.sim->stepMany(2);
    CHECK(loaded.sim->things().registry().get<Health>(other).dead);
    CHECK(facOf(*loaded.sim, platform).held == kNoEntity);
}

TEST_CASE("facilities: a brood insect goes down only while a platform stands free for it") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const auto weaken = [&](Entity insect) {
        reg.get<Health>(insect).bloodLoss = 0.75f;
        sim.health().refresh(insect);
        return reg.get<Health>(insect).dead;
    };
    const Entity first = sim.things().spawn("Megaspider", CellPos{24, 30, 0});
    sim.stepMany(2);
    CHECK(weaken(first));  // nowhere to keep it: it fights to the death

    const Entity platform = sim.things().spawn("HoldingPlatform", CellPos{30, 30, 0});
    const Entity second = sim.things().spawn("Megaspider", CellPos{24, 34, 0});
    const Entity third = sim.things().spawn("Megaspider", CellPos{24, 38, 0});
    sim.stepMany(2);
    CHECK_FALSE(weaken(second));
    CHECK(sim.health().incapacitated(second));
    std::string error;
    FAC_REQUIRE(sim.facilities().putIn(platform, second, error));
    CHECK(weaken(third));  // the platform is taken

    // One that lies on the ground stays alive through a save.
    const Entity more = sim.things().spawn("HoldingPlatform", CellPos{40, 30, 0});
    const Entity fourth = sim.things().spawn("Megaspider", CellPos{24, 42, 0});
    sim.stepMany(2);
    CHECK_FALSE(weaken(fourth));
    sim.things().destroy(more);
    sim.stepMany(3);
    CHECK(sim.health().incapacitated(fourth));
    SaveLoadResult loaded = loadSim(saveSim(sim), facDefs());
    FAC_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    CHECK(loaded.sim->health().incapacitated(fourth));
}

TEST_CASE("facilities: a half broken platform does not hold its creature") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity platform = sim.things().spawn("HoldingPlatform", CellPos{30, 30, 0});
    const Entity insect = sim.things().spawn("Megascarab", CellPos{26, 30, 0});
    sim.stepMany(2);
    reg.get<Health>(insect).bloodLoss = 0.75f;
    sim.health().refresh(insect);
    std::string error;
    FAC_REQUIRE(sim.facilities().putIn(platform, insect, error));
    reg.get<HitPoints>(platform).current = 100;
    CHECK(facRun(sim, static_cast<int>(kSecondsPerHour) + 5, [&] { return facOf(sim, platform).held == kNoEntity; }));
    CHECK_FALSE(reg.all_of<InsideFacility>(insect));
}

TEST_CASE("facilities: the serums change a fighter and wear off, with nothing to get used to") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity a = facPerson(sim, CellPos{20, 20, 0});
    const Entity b = facPerson(sim, CellPos{24, 20, 0});
    for (const Entity p : {a, b}) {
        reg.emplace_or_replace<Colonist>(p);
    }
    sim.stepMany(3);
    const DefDatabase& defs = sim.defs();
    FAC_REQUIRE(sim.drugs().takeDose(a, defs.idOf("Things", "JuggernautSerum"), sim.time().seconds));
    sim.health().refresh(a);
    CHECK(reg.get<Health>(a).meleeFactor == doctest::Approx(1.5f));
    CHECK(reg.get<Health>(a).healBoost == doctest::Approx(2.0f));
    CHECK(reg.get<Health>(a).moveBoost == doctest::Approx(1.109f));
    CHECK(sim.drugs().tolerance(a, "") == 0.0f);
    CHECK_FALSE(sim.drugs().addicted(a, ""));

    // Metalblood: half of a cut, twice a burn.
    const auto hurt = [&](Entity p, const char* type) {
        Health& h = reg.get<Health>(p);
        h.injuries.clear();
        Rng rng(7);
        sim.health().applyDamage(p, defs.idOf("DamageTypes", type), 4.0f, 0, rng);
        float sum = 0.0f;
        for (const Injury& i : h.injuries) {
            sum += i.severity;
        }
        h.injuries.clear();
        h.dirty = true;
        sim.health().refresh(p);
        return sum;
    };
    const float cut = hurt(b, "Cut");
    const float burn = hurt(b, "Burn");
    FAC_REQUIRE(sim.drugs().takeDose(b, defs.idOf("Things", "MetalbloodSerum"), sim.time().seconds));
    sim.health().refresh(b);
    CHECK(hurt(b, "Cut") == doctest::Approx(cut * 0.5f));
    CHECK(hurt(b, "Burn") == doctest::Approx(burn * 2.0f));

    // Mind-numb: no thoughts at all.
    FAC_REQUIRE(sim.drugs().takeDose(a, defs.idOf("Things", "MindNumbSerum"), sim.time().seconds));
    sim.health().refresh(a);
    CHECK(sim.mood().thoughts(a, sim.time().seconds).empty());
    CHECK(sim.mood().target(a, sim.time().seconds) == doctest::Approx(80.0f));
    sim.health().setEnvironmentSeverity(a, defs.idOf("Hediffs", "MindNumbSerumHigh"), 0.00001f);
    sim.stepMany(5);
    CHECK_FALSE(reg.get<Health>(a).calmed);
}

TEST_CASE("facilities: a colony with people inside its machines saves, loads and replays the same") {
    auto simPtr = facSim();
    Sim& sim = *simPtr;
    facPower(sim);
    const Entity casket = sim.things().spawn("CryptosleepCasket", CellPos{25, 20, 0});
    const Entity grave = sim.things().spawn("Grave", CellPos{16, 20, 0});
    const Entity bank = sim.things().spawn("GeneBank", CellPos{29, 29, 0});
    const Entity gestator = sim.things().spawn("MechGestator", CellPos{33, 28, 0});
    const Entity sleeper = facPerson(sim, CellPos{22, 20, 0});
    facPerson(sim, CellPos{20, 24, 0});
    const Entity dead = facPerson(sim, CellPos{19, 20, 0});
    sim.step();
    facOf(sim, bank).genes = {"TestGene"};
    const Entity mech = sim.facilities().makeMachine(sim.defs().idOf("Things", "Mech_Militor"), CellPos{36, 24, 0});
    FAC_REQUIRE(mech != kNoEntity);
    sim.things().registry().get<ColonyMech>(mech).energy = 0.5f;
    sim.health().kill(dead, DeathCause::VitalPartLost);
    sim.submit(FacilityCommand{casket, "enter", sleeper});
    sim.submit(FacilityCommand{gestator, "machines:recharge", kNoEntity});
    FAC_REQUIRE(facRun(sim, 3000, [&] { return facInside(sim, sleeper, casket) && facInside(sim, dead, grave); }));
    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, facDefs());
    CHECK(loaded.error == "");
    FAC_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    CHECK(loaded.sim->facilities().mechOrder() == MechOrder::Recharge);
    CHECK(saveSim(*loaded.sim) == bytes);
    sim.stepMany(500);
    loaded.sim->stepMany(500);
    CHECK(loaded.sim->stateHash() == sim.stateHash());

    Command back;
    std::string error;
    FAC_REQUIRE(commandFromText(commandToText(FacilityCommand{casket, "mode:age", sleeper}), back, error));
    const auto* c = std::get_if<FacilityCommand>(&back);
    FAC_REQUIRE(c != nullptr);
    CHECK(c->building == casket);
    CHECK(c->action == "mode:age");
    CHECK(c->pawn == sleeper);
}
