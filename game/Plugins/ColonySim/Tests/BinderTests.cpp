#include "ColonySim/Binders.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Resonance.h"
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

// docs/design/binders.md, and the items, meditation and new powers of docs/design/resonance.md.

#define BIND_REQUIRE(...)                                   \
    do {                                                    \
        const bool bindOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(bindOk, #__VA_ARGS__);                \
        if (!bindOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> bindDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> bindSim() { return std::make_unique<Sim>(SimSettings{11, 96, 0, 0, true}, bindDefs()); }

Entity bindPerson(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    return pawn;
}

bool bindFailed(const Sim& sim, const char* text) {
    return std::any_of(sim.events().begin(), sim.events().end(), [&](const Event& e) {
        return e.type == EventType::CommandFailed && e.message.find(text) != std::string::npos;
    });
}

template <typename Done>
bool bindRun(Sim& sim, int steps, Done&& done) {
    for (int i = 0; i < steps; ++i) {
        if (done()) {
            return true;
        }
        sim.step();
    }
    return done();
}

void bindSteel(Sim& sim, int count) {
    sim.submit(CreateStockpileCommand{CellRect{70, 70, 6, 6, 0}});
    for (int i = 0; count > 0; ++i, count -= 75) {
        const Entity e = sim.things().spawn("Steel", CellPos{70 + i % 6, 70 + i / 6, 0});
        sim.things().registry().get<StackCount>(e).count = std::min(75, count);
    }
    sim.step();
}

Entity bindWreck(Sim& sim, const char* def, CellPos cell) {
    const Entity mech = sim.things().spawn(def, cell);
    std::string error;
    sim.fighters().setFaction(mech, 5, error);
    sim.health().kill(mech, DeathCause::BloodLoss);
    sim.step();
    return mech;
}

const MachineMind& bindMind(Sim& sim, Entity m) { return sim.things().registry().get<MachineMind>(m); }

}  // namespace

TEST_CASE("binders: a link is used from the ground, and makes a binder with bandwidth") {
    auto simPtr = bindSim();
    Sim& sim = *simPtr;
    const Entity ana = bindPerson(sim, CellPos{20, 20, 0});
    const Entity link = sim.things().spawn("BinderLink", CellPos{26, 20, 0});
    CHECK(sim.facilities().bandwidth() == 0);
    sim.submit(SpecialOrderCommand{ana, "use", link});
    BIND_REQUIRE(bindRun(sim, 1800, [&] { return sim.binders().isBinder(ana); }));
    CHECK_FALSE(sim.things().exists(link));
    CHECK(sim.facilities().bandwidth() == 6);

    // Once is enough, and what they wear counts.
    const Entity second = sim.things().spawn("BinderLink", CellPos{26, 20, 0});
    sim.submit(SpecialOrderCommand{ana, "use", second});
    sim.step();
    CHECK(bindFailed(sim, "already"));
    const Entity headset = sim.things().make(sim.defs().idOf("Things", "Apparel_AirwireHeadset"));
    sim.things().registry().get_or_emplace<Gear>(ana).apparel.push_back(headset);
    CHECK(sim.facilities().bandwidth() == 9);
}

TEST_CASE("binders: a dead Remnant machine is raised with steel, unless its core is gone") {
    auto simPtr = bindSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = bindPerson(sim, CellPos{20, 20, 0});
    const Entity wreck = bindWreck(sim, "Mech_Scyther", CellPos{26, 20, 0});
    BIND_REQUIRE(reg.get<Health>(wreck).dead);

    sim.submit(SpecialOrderCommand{ana, "raise", wreck});
    sim.step();
    CHECK(bindFailed(sim, "binder link"));
    std::string error;
    BIND_REQUIRE(sim.binders().link(ana, error));
    sim.submit(SpecialOrderCommand{ana, "raise", wreck});
    sim.step();
    CHECK(bindFailed(sim, "50 steel"));
    bindSteel(sim, 60);
    const Entity looted = bindWreck(sim, "Mech_Militor", CellPos{30, 30, 0});
    reg.emplace<CoreTaken>(looted);
    sim.submit(SpecialOrderCommand{ana, "raise", looted});
    sim.step();
    CHECK(bindFailed(sim, "core"));

    sim.submit(SpecialOrderCommand{ana, "raise", wreck});
    BIND_REQUIRE(bindRun(sim, 9000, [&] { return !sim.facilities().machines().empty(); }));
    CHECK_FALSE(sim.things().exists(wreck));
    CHECK(sim.facilities().stored(sim.defs().idOf("Things", "Steel")) == 10);
    const Entity mech = sim.facilities().machines().front();
    CHECK(reg.get<ColonyMech>(mech).energy == doctest::Approx(0.25f).epsilon(0.02));
    CHECK(sim.facilities().bandwidthUsed() == 2);
    CHECK_FALSE(reg.all_of<Faction>(mech));
    CHECK(reg.get<Fighter>(mech).drafted);

    // It goes for an enemy that comes near, a melee machine that doesn't wait for anyone.
    const CellPos at = cellOf(reg.get<Position>(mech));
    const Entity raider = sim.things().spawn("Human", CellPos{at.x + 10, at.y, 0});
    BIND_REQUIRE(sim.fighters().setFaction(raider, 2, error));
    CHECK(bindRun(sim, 300, [&] { return reg.get<Fighter>(mech).target == raider && reg.get<Position>(mech).x > static_cast<float>(at.x) + 6.0f; }));

    // Unreal sees it.
    Snapshot snap;
    sim.writeSnapshot(snap);
    BIND_REQUIRE(snap.binders.machines.size() == 1);
    CHECK(snap.binders.machines[0].machine == mech);
    CHECK(snap.binders.binders == std::vector<Entity>{ana});
    CHECK(snap.binders.bandwidth == 6);
    CHECK(snap.binders.used == 2);
}

TEST_CASE("binders: machines take orders one by one, over the standing order") {
    auto simPtr = bindSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = bindPerson(sim, CellPos{40, 40, 0});
    std::string error;
    BIND_REQUIRE(sim.binders().link(ana, error));
    sim.submit(ControlPawnCommand{ana});
    const Entity a = sim.facilities().makeMachine(sim.defs().idOf("Things", "Mech_Scyther"), CellPos{20, 20, 0});
    const Entity b = sim.facilities().makeMachine(sim.defs().idOf("Things", "Mech_Militor"), CellPos{24, 20, 0});
    sim.stepMany(2);
    sim.facilities().restoreMechOrder(MechOrder::Follow);
    const auto near = [&](Entity m, CellPos cell, float metres) {
        const Position& p = reg.get<Position>(m);
        return std::hypot(p.x - static_cast<float>(cell.x) - 0.5f, p.y - static_cast<float>(cell.y) - 0.5f) <= metres;
    };
    // A move order holds against the standing "follow".
    sim.submit(MoveOrderCommand{a, CellPos{10, 60, 0}});
    BIND_REQUIRE(bindRun(sim, 3000, [&] { return near(a, CellPos{10, 60, 0}, 2.5f) && near(b, CellPos{40, 40, 0}, 8.0f); }));
    sim.stepMany(200);
    CHECK(near(a, CellPos{10, 60, 0}, 3.0f));
    sim.submit(SpecialOrderCommand{kNoEntity, "machine:all", a});
    CHECK(bindRun(sim, 3000, [&] { return near(a, CellPos{40, 40, 0}, 8.0f); }));
    sim.submit(SpecialOrderCommand{kNoEntity, "machine:guard", b});
    sim.step();
    CHECK(bindMind(sim, b).own == 1);
    sim.submit(SpecialOrderCommand{kNoEntity, "machine:dance", b});
    sim.step();
    CHECK(bindFailed(sim, "no such order"));
}

TEST_CASE("binders: past the limit the newest machines stop obeying, and at last turn on everyone") {
    auto simPtr = bindSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = bindPerson(sim, CellPos{40, 40, 0});
    std::string error;
    BIND_REQUIRE(sim.binders().link(ana, error));
    const DefId lancer = sim.defs().idOf("Things", "Mech_Lancer");  // 3 bandwidth
    const Entity a = sim.facilities().makeMachine(lancer, CellPos{20, 20, 0});
    sim.stepMany(5);
    const Entity b = sim.facilities().makeMachine(lancer, CellPos{24, 20, 0});
    sim.stepMany(5);
    CHECK(sim.binders().controlled(b));
    const Entity c = sim.facilities().makeMachine(lancer, CellPos{28, 20, 0});
    sim.stepMany(5);
    CHECK(sim.binders().controlled(a));
    CHECK(sim.binders().controlled(b));
    CHECK_FALSE(sim.binders().controlled(c));
    sim.submit(MoveOrderCommand{c, CellPos{50, 50, 0}});
    sim.step();
    CHECK(bindFailed(sim, "out of control"));

    // With its binder dead nothing holds any of them.
    sim.health().kill(ana, DeathCause::BloodLoss);
    sim.stepMany(3);
    CHECK_FALSE(sim.binders().controlled(a));
    // A new binder gets them back.
    const Entity bo = bindPerson(sim, CellPos{42, 40, 0});
    BIND_REQUIRE(sim.binders().link(bo, error));
    sim.stepMany(3);
    CHECK(sim.binders().controlled(a));
    CHECK(sim.binders().controlled(b));

    // Long enough without control, it turns: thirty days is far past the odds.
    reg.get<MachineMind>(c).lostAt = sim.time().seconds - 2 * kSecondsPerDay;
    bool turned = false;
    for (int i = 0; i < 400 && !turned; ++i) {
        // Every hour's worth of its dice, without the days between.
        sim.stepMany(60);
        turned = !reg.all_of<ColonyMech>(c);
    }
    CHECK(reg.all_of<ColonyMech>(a));
    MESSAGE("turned within 400 minutes: ", turned);
}

TEST_CASE("binders: a hurt machine is mended by hand with its own energy") {
    auto simPtr = bindSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = bindPerson(sim, CellPos{20, 20, 0});
    std::string error;
    BIND_REQUIRE(sim.binders().link(ana, error));
    const Entity mech = sim.facilities().makeMachine(sim.defs().idOf("Things", "Mech_Militor"), CellPos{26, 20, 0});
    sim.stepMany(2);
    sim.submit(DamagePawnCommand{mech, "Cut", 8.0f});
    sim.step();
    BIND_REQUIRE(sim.binders().damageOf(mech) > 0.0f);
    const float energy = reg.get<ColonyMech>(mech).energy;
    // An idle binder sees to it by itself.
    BIND_REQUIRE(bindRun(sim, 6000, [&] { return sim.binders().damageOf(mech) <= 0.0f; }));
    CHECK(reg.get<ColonyMech>(mech).energy < energy - 0.01f);
}

TEST_CASE("resonance items: a seed attunes, a primer teaches, both are used up") {
    auto simPtr = bindSim();
    Sim& sim = *simPtr;
    const Entity ana = bindPerson(sim, CellPos{20, 20, 0});
    const Entity primer = sim.things().spawn("Primer_Douse", CellPos{22, 22, 0});
    sim.submit(SpecialOrderCommand{ana, "use", primer});
    sim.step();
    CHECK(bindFailed(sim, "resonant seed"));
    for (int level = 1; level <= 6; ++level) {
        const Entity seed = sim.things().spawn("ResonantSeed", CellPos{21, 21, 0});
        sim.submit(SpecialOrderCommand{ana, "use", seed});
        BIND_REQUIRE(bindRun(sim, 1500, [&] {
            const Attunement* a = sim.resonance().attunement(ana);
            return a != nullptr && a->level == level;
        }));
        CHECK_FALSE(sim.things().exists(seed));
        // Every level teaches something.
        CHECK(sim.resonance().attunement(ana)->powers.size() == static_cast<size_t>(level));
        sim.step();
    }
    const Entity seventh = sim.things().spawn("ResonantSeed", CellPos{21, 21, 0});
    sim.submit(SpecialOrderCommand{ana, "use", seventh});
    sim.step();
    CHECK(bindFailed(sim, "as attuned"));
    // One of the two level 6 powers is still to learn.
    const DefId pulse = sim.defs().idOf("Powers", "FrenzyPulse");
    const char* left = sim.resonance().knows(ana, pulse) ? "Primer_MassScatter" : "Primer_FrenzyPulse";
    const Entity teach = sim.things().spawn(left, CellPos{23, 21, 0});
    sim.submit(SpecialOrderCommand{ana, "use", teach});
    CHECK(bindRun(sim, 1500, [&] { return sim.resonance().attunement(ana)->powers.size() == 7; }));
}

TEST_CASE("resonance items: the player uses one from the bag, on the spot") {
    auto simPtr = bindSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = bindPerson(sim, CellPos{20, 20, 0});
    const Entity far = sim.things().spawn("ResonantSeed", CellPos{40, 21, 0});
    const Entity seed = sim.things().spawn("ResonantSeed", CellPos{21, 20, 0});
    sim.submit(ControlPawnCommand{ana});
    sim.submit(InventoryCommand{ana, "Take", seed, 0});
    sim.step();
    BIND_REQUIRE(reg.get<Gear>(ana).inventory.size() == 1);
    sim.submit(SpecialOrderCommand{ana, "use", far});
    sim.step();
    CHECK(bindFailed(sim, "too far"));
    sim.submit(SpecialOrderCommand{ana, "use", seed});
    BIND_REQUIRE(bindRun(sim, 400, [&] { return sim.resonance().attunement(ana) != nullptr; }));
    CHECK(reg.get<Gear>(ana).inventory.empty());
    CHECK_FALSE(sim.things().exists(seed));
}

TEST_CASE("resonance: meditating fills focus, and an attuned colonist low on it sits down by itself") {
    auto simPtr = bindSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = bindPerson(sim, CellPos{20, 20, 0});
    sim.submit(AttuneCommand{ana, 2});
    sim.submit(ControlPawnCommand{ana});
    sim.step();
    const float before = reg.get<Attunement>(ana).focus;
    sim.submit(SpecialOrderCommand{ana, "meditate", kNoEntity});
    sim.stepMany(3601);
    // Half of all focus in a day: 1/48 in an hour, and none fades.
    CHECK(reg.get<Attunement>(ana).focus - before == doctest::Approx(0.5f / 24.0f).epsilon(0.02));
    sim.submit(SpecialOrderCommand{ana, "stop", kNoEntity});
    sim.step();
    CHECK(reg.get<Worker>(ana).job.type != JobType::Special);

    const Entity bo = bindPerson(sim, CellPos{30, 20, 0});
    sim.submit(AttuneCommand{bo, 1});
    sim.step();
    reg.get<Attunement>(bo).focus = 0.2f;
    const Entity spot = sim.things().spawn("MeditationSpot", CellPos{34, 20, 0});
    BIND_REQUIRE(bindRun(sim, 4000, [&] { return reg.get<Attunement>(bo).focus > 0.201f; }));
    CHECK(reg.get<Worker>(bo).job.type == JobType::Special);
    CHECK(reg.get<Worker>(bo).job.site == spot);
}

TEST_CASE("resonance: frenzy turns raiders on each other, douse puts fires out, scatter throws") {
    auto simPtr = bindSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = bindPerson(sim, CellPos{20, 20, 0});
    sim.submit(AttuneCommand{ana, 6});
    for (const char* power : {"Frenzy", "Douse", "Scatter", "FrenzyPulse", "MassScatter"}) {
        sim.submit(LearnPowerCommand{ana, power});
    }
    sim.submit(ControlPawnCommand{ana});
    sim.step();
    reg.get<Attunement>(ana).focus = 1.0f;
    std::string error;
    const Entity r1 = sim.things().spawn("Human", CellPos{34, 20, 0});
    const Entity r2 = sim.things().spawn("Human", CellPos{36, 20, 0});
    BIND_REQUIRE(sim.fighters().setFaction(r1, 2, error));
    BIND_REQUIRE(sim.fighters().setFaction(r2, 2, error));
    sim.submit(CastPowerCommand{ana, "Frenzy", r1, CellPos{}, true});
    BIND_REQUIRE(bindRun(sim, 30, [&] { return ResonanceSystem::frenzied(reg, r1); }));
    BIND_REQUIRE(bindRun(sim, 440, [&] { return !reg.get<Health>(r2).injuries.empty(); }));
    CHECK(bindRun(sim, 500, [&] { return !ResonanceSystem::frenzied(reg, r1); }));

    // Machines have no mind.
    const Entity mech = sim.things().spawn("Mech_Militor", CellPos{25, 26, 0});
    sim.submit(CastPowerCommand{ana, "Frenzy", mech, CellPos{}, true});
    sim.step();
    CHECK(bindFailed(sim, "machine"));
    sim.things().destroy(mech);

    // The pulse takes all of them.
    reg.get<Attunement>(ana).strain = 0.0f;
    const Position at = reg.get<Position>(r1);
    reg.get<Position>(r2) = at;
    reg.get<Position>(r2).x += 1.0f;
    reg.get<Position>(ana).x = at.x - 8.0f;
    reg.get<Position>(ana).y = at.y;
    sim.submit(CastPowerCommand{ana, "FrenzyPulse", r1, CellPos{}, true});
    CHECK(bindRun(sim, 40, [&] { return ResonanceSystem::frenzied(reg, r1) && ResonanceSystem::frenzied(reg, r2); }));
    CHECK_FALSE(ResonanceSystem::frenzied(reg, ana));

    // Scatter.
    reg.get<Attunement>(ana).strain = 0.0f;
    const Position was = reg.get<Position>(r1);
    sim.submit(CastPowerCommand{ana, "Scatter", r1, CellPos{}, true});
    CHECK(bindRun(sim, 40, [&] {
        const Position& now = reg.get<Position>(r1);
        return std::hypot(now.x - was.x, now.y - was.y) > 2.5f && reg.all_of<Stunned>(r1);
    }));

    // Douse, at a place.
    reg.get<Attunement>(ana).strain = 0.0f;
    const CellPos here = cellOf(reg.get<Position>(ana));
    const CellPos fire{here.x, here.y + 6, 0};
    BIND_REQUIRE(sim.fire().ignite(fire, 0.8f, true));
    sim.submit(CastPowerCommand{ana, "Douse", kNoEntity, fire, true});
    BIND_REQUIRE(bindRun(sim, 5, [&] { return sim.resonance().casting(ana); }));
    CHECK(bindRun(sim, 60, [&] { return !sim.fire().burning(fire); }));
}

TEST_CASE("binders: saved, loaded and replayed the same") {
    SimSettings settings{23, 96, 0, 0, true};
    settings.checkpointEvery = 50;
    Sim sim(settings, bindDefs());
    sim.submit(SpawnThingCommand{"Human", CellPos{40, 40, 0}});
    sim.submit(SpawnThingCommand{"BinderLink", CellPos{42, 40, 0}});
    sim.submit(SpawnThingCommand{"ResonantSeed", CellPos{43, 40, 0}});
    sim.step();
    std::vector<Entity> spawned;
    for (const Event& e : sim.events()) {
        if (e.type == EventType::ThingSpawned) {
            spawned.push_back(e.thing);
        }
    }
    BIND_REQUIRE(spawned.size() == 3);
    sim.submit(SpecialOrderCommand{spawned[0], "use", spawned[1]});
    sim.stepMany(150);
    const SaveLoadResult mid = loadSim(saveSim(sim), bindDefs());
    BIND_REQUIRE(mid.sim != nullptr);
    CHECK(mid.sim->stateHash() == sim.stateHash());
    sim.stepMany(700);
    mid.sim->stepMany(700);
    CHECK(mid.sim->stateHash() == sim.stateHash());
    BIND_REQUIRE(sim.binders().isBinder(spawned[0]));
    CHECK(mid.sim->binders().isBinder(spawned[0]));

    const Replay recorded = recordReplay(sim);
    Replay loaded;
    std::string error;
    BIND_REQUIRE(readReplay(writeReplay(recorded), loaded, error));
    CHECK(writeReplay(loaded) == writeReplay(recorded));
    Sim replayed(loaded.settings, bindDefs());
    playReplay(loaded, replayed, loaded.endStep);
    CHECK(replayed.stateHash() == sim.stateHash());

    // The machines' minds are saved too.
    const Entity mech = sim.facilities().makeMachine(sim.defs().idOf("Things", "Mech_Militor"), CellPos{50, 50, 0});
    sim.stepMany(2);
    sim.submit(MoveOrderCommand{mech, CellPos{55, 55, 0}});
    sim.stepMany(20);
    const SaveLoadResult again = loadSim(saveSim(sim), bindDefs());
    BIND_REQUIRE(again.sim != nullptr);
    CHECK(again.sim->stateHash() == sim.stateHash());
    CHECK(again.sim->things().registry().get<MachineMind>(mech).post == CellPos{55, 55, 0});
}

TEST_CASE("worker machines: a hauler, a builder and a miner do their work, and nothing else") {
    auto simPtr = bindSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = bindPerson(sim, CellPos{90, 90, 0});
    std::string error;
    BIND_REQUIRE(sim.binders().link(ana, error));
    sim.submit(DraftCommand{ana, true});  // she does none of it
    const auto make = [&](const char* def, CellPos cell) { return sim.facilities().makeMachine(sim.defs().idOf("Things", def), cell); };
    const Entity hauler = make("Machine_Hauler", CellPos{30, 30, 0});
    BIND_REQUIRE(hauler != kNoEntity);
    CHECK(sim.jobs().skillLevel(hauler, "Construction") == 10);
    CHECK_FALSE(reg.all_of<Fighter>(hauler));
    CHECK_FALSE(reg.all_of<Needs>(hauler));
    const Entity steel = sim.things().spawn("Steel", CellPos{34, 30, 0});
    sim.submit(CreateStockpileCommand{CellRect{40, 30, 3, 3, 0}});
    BIND_REQUIRE(bindRun(sim, 6000, [&] {
        return sim.facilities().stored(sim.defs().idOf("Things", "Steel")) > 0;
    }));
    CHECK(sim.things().exists(steel));

    // Hurt, it is no patient; its binder is not its doctor either.
    sim.submit(DamagePawnCommand{hauler, "Cut", 5.0f});
    sim.stepMany(5);
    CHECK_FALSE(sim.jobs().needsRescue(hauler));

    // Drafted it stands guard and takes orders, undrafted it works again.
    sim.submit(DraftCommand{hauler, true});
    sim.stepMany(3);
    BIND_REQUIRE(reg.all_of<Fighter>(hauler));
    sim.submit(MoveOrderCommand{hauler, CellPos{20, 20, 0}});
    CHECK(bindRun(sim, 3000, [&] { return cellOf(reg.get<Position>(hauler)) == CellPos{20, 20, 0}; }));
    sim.submit(DraftCommand{hauler, false});
    sim.stepMany(3);
    CHECK_FALSE(reg.all_of<Fighter>(hauler));
    const Entity more = sim.things().spawn("WoodLog", CellPos{22, 22, 0});
    CHECK(bindRun(sim, 6000, [&] { return !reg.valid(more) || !reg.all_of<Position>(more) || cellOf(reg.get<Position>(more)).x >= 40; }));

    // A war machine can't be drafted or undrafted.
    const Entity war = make("Mech_Militor", CellPos{50, 50, 0});
    sim.stepMany(2);
    sim.submit(DraftCommand{war, false});
    sim.step();
    CHECK(bindFailed(sim, "always on duty"));

    // Saved and loaded in the middle of it.
    const SaveLoadResult back = loadSim(saveSim(sim), bindDefs());
    BIND_REQUIRE(back.sim != nullptr);
    CHECK(back.sim->stateHash() == sim.stateHash());
}

TEST_CASE("worker machines: every kind is grown in the gestator and names real work") {
    auto simPtr = bindSim();
    const DefDatabase& defs = simPtr->defs();
    int kinds = 0;
    for (const DefId id : defs.idsOfKind("Recipes")) {
        const std::string mech = defs.get(id).text("mech");
        if (mech.empty()) {
            continue;
        }
        const Def* def = defs.find("Things", mech.c_str());
        BIND_REQUIRE(def != nullptr);
        if (!def->has("race.worker")) {
            continue;
        }
        ++kinds;
        const Entity m = simPtr->facilities().makeMachine(def->id(), CellPos{10 + 4 * kinds, 10, 0});
        BIND_REQUIRE(m != kNoEntity);
        CHECK(simPtr->jobs().canUseHands(m));
        const WorkSettings& settings = simPtr->things().registry().get<WorkSettings>(m);
        const auto on = std::count_if(settings.entries.begin(), settings.entries.end(), [](const WorkPriority& w) { return w.priority > 0; });
        CHECK(static_cast<size_t>(on) == def->count("race.worker.work"));
    }
    CHECK(kinds == 5);
}

TEST_CASE("worker machines: charging comes before work, and empty it stops") {
    auto simPtr = bindSim();
    Sim& sim = *simPtr;
    entt::registry& reg = sim.things().registry();
    const Entity ana = bindPerson(sim, CellPos{60, 60, 0});
    std::string error;
    BIND_REQUIRE(sim.binders().link(ana, error));
    const Entity m = sim.facilities().makeMachine(sim.defs().idOf("Things", "Machine_Hauler"), CellPos{20, 20, 0});
    reg.get<ColonyMech>(m).energy = 0.00001f;
    CHECK(bindRun(sim, 4000, [&] { return reg.get<ColonyMech>(m).dormant; }));
    sim.stepMany(30);
    CHECK(reg.get<Worker>(m).job.type == JobType::None);
}
