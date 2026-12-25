// Lugging a downed pawn by hand (sneed 2026-12-01, docs/design/pawn-carry.md).
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Random.h"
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

#define CARRY_REQUIRE(...)                                   \
    do {                                                     \
        const bool carryOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(carryOk, #__VA_ARGS__);                \
        if (!carryOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> carryDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// The player's colonist, controlled by hand.
Entity carryPlayer(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    sim.submit(ControlPawnCommand{pawn});
    return pawn;
}

// Put down by bruises (no bleeding), on `faction`'s side.
Entity carryDowned(Sim& sim, CellPos cell, FactionId faction) {
    const Entity pawn = sim.things().spawn("Human", cell);
    std::string error;
    sim.fighters().setFaction(pawn, faction, error);
    Rng rng(5);
    const std::vector<std::string> labels = sim.health().partLabels(sim.things().registry().get<Thing>(pawn).def);
    for (const char* part : {"torso", "left leg", "right leg", "left arm"}) {
        const auto it = std::find(labels.begin(), labels.end(), part);
        sim.health().applyDamage(pawn, sim.health().damageTypeId("Blunt"), std::string(part) == "left leg" ? 60.0f : 20.0f,
                                 static_cast<int>(it - labels.begin()), rng);
    }
    return pawn;
}

const ThingView* carryView(const Sim& sim, Entity e) {
    static Snapshot snap;
    sim.writeSnapshot(snap);
    return snap.find(e);
}

void carrySteps(Sim& sim, int n) {
    for (int i = 0; i < n; ++i) {
        sim.step();
    }
}

}  // namespace

TEST_CASE("Pawn carry: X lifts a downed person onto the back, it follows, and X sets it down on the ground") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, carryDefs());
    const Entity me = carryPlayer(sim, CellPos{20, 20, 0});
    const Entity body = carryDowned(sim, CellPos{21, 20, 0}, 2);
    sim.step();
    CARRY_REQUIRE(sim.things().registry().get<Health>(body).downed);
    const PawnCarrier& carrier = sim.pawnCarrier();
    CHECK(carryView(sim, me)->carryPickable == body);

    // Lifting: it stands still, the body still on the ground.
    sim.submit(CarryPawnCommand{me, kNoEntity, false});
    sim.step();
    CHECK(carrier.carrying(me) == body);
    CHECK(carrier.busy(me));
    CHECK(carrier.moveFactor(me) == 0.0f);
    const ThingView* lifting = carryView(sim, me);
    CHECK(lifting->carryPhase == static_cast<uint8_t>(CarryPhase::Lift));
    CHECK(lifting->carryShare > 0.0f);
    CHECK(lifting->carryShare < 1.0f);
    CHECK(carryView(sim, body)->carriedBy == me);
    const Position before = sim.things().registry().get<Position>(me);
    sim.submit(DirectMoveCommand{me, before.x + 0.1f, before.y});
    sim.step();
    CHECK(sim.things().registry().get<Position>(me).x == doctest::Approx(before.x));  // no walking while lifting
    // Nobody else may take it, and a second pick-up fails.
    sim.submit(CarryPawnCommand{me, body, false});
    sim.step();

    carrySteps(sim, carrier.liftSteps());
    CHECK_FALSE(carrier.busy(me));
    CHECK(carrier.moveFactor(me) == doctest::Approx(carrier.rules().moveFactor));
    CHECK(carryView(sim, me)->carryPhase == static_cast<uint8_t>(CarryPhase::Carry));
    CHECK(carryView(sim, me)->moveFactor < 0.7f);

    // Walking: the body goes along.
    for (int i = 0; i < 60; ++i) {
        const Position& p = sim.things().registry().get<Position>(me);
        sim.submit(DirectMoveCommand{me, p.x + 0.05f, p.y + 0.05f});
        sim.step();
    }
    const Position walked = sim.things().registry().get<Position>(me);
    CHECK(walked.x > before.x + 2.0f);
    const Position& carried = sim.things().registry().get<Position>(body);
    CHECK(carried.x == doctest::Approx(walked.x));
    CHECK(carried.y == doctest::Approx(walked.y));

    // Hands full: no rolling or swinging.
    sim.submit(DodgeRollCommand{me, 1.0f, 0.0f});
    sim.step();
    CHECK(sim.combat().rollLocked(me) == false);

    // Set down: it lies where the carrier stood, nobody holds it.
    sim.submit(CarryPawnCommand{me, kNoEntity, true});
    sim.step();
    CHECK(carryView(sim, me)->carryPhase == static_cast<uint8_t>(CarryPhase::Lay));
    CHECK_FALSE(carryView(sim, me)->carryToBed);
    carrySteps(sim, carrier.laySteps());
    CHECK(carrier.carrying(me) == kNoEntity);
    CHECK_FALSE(sim.things().registry().all_of<HandCarried>(body));
    CHECK(carryView(sim, body)->carriedBy == kNoEntity);
    CHECK(std::hypot(carried.x - walked.x, carried.y - walked.y) < 0.5f);
    CHECK(sim.things().registry().get<Health>(body).downed);
}

TEST_CASE("Pawn carry: X beside a bed puts a downed colonist into it; only a downed person can be lifted") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, carryDefs());
    const Entity me = carryPlayer(sim, CellPos{20, 20, 0});
    const Entity bed = sim.things().spawn("Bed", CellPos{22, 21, 0});
    CARRY_REQUIRE(bed != kNoEntity);
    const Entity friendBody = carryDowned(sim, CellPos{20, 21, 0}, kPlayerFaction);
    const Entity standing = sim.things().spawn("Human", CellPos{19, 20, 0});
    sim.step();
    const PawnCarrier& carrier = sim.pawnCarrier();

    std::string error;
    CHECK_FALSE(sim.pawnCarrier().pickUp(me, standing, error));
    CHECK_FALSE(error.empty());

    sim.submit(CarryPawnCommand{me, friendBody, false});
    carrySteps(sim, carrier.liftSteps() + 2);
    CARRY_REQUIRE(carrier.carrying(me) == friendBody);
    CHECK(carryView(sim, me)->carryBedNear);
    sim.submit(CarryPawnCommand{me, kNoEntity, true});
    sim.step();
    CHECK(carryView(sim, me)->carryToBed);
    carrySteps(sim, carrier.laySteps() + 1);
    CHECK(carrier.carrying(me) == kNoEntity);
    CHECK(sim.jobs().bedUnder(friendBody) == bed);
    CHECK(sim.things().registry().get<Health>(friendBody).rest == RestKind::Bed);
}

TEST_CASE("Pawn carry: a carry saves and loads in the middle and goes on the same") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, carryDefs());
    const Entity me = carryPlayer(sim, CellPos{20, 20, 0});
    const Entity body = carryDowned(sim, CellPos{21, 20, 0}, 2);
    sim.step();
    sim.submit(CarryPawnCommand{me, body, false});
    carrySteps(sim, 10);
    CARRY_REQUIRE(sim.pawnCarrier().busy(me));
    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, carryDefs());
    if (!loaded.error.empty()) MESSAGE(loaded.error);
    CARRY_REQUIRE(loaded.sim != nullptr);
    Sim& copy = *loaded.sim;
    CHECK(copy.stateHash() == sim.stateHash());
    CHECK(copy.pawnCarrier().carrying(me) == body);
    carrySteps(sim, 60);
    carrySteps(copy, 60);
    CHECK(copy.stateHash() == sim.stateHash());
    CHECK(copy.pawnCarrier().carrying(me) == body);
    CHECK_FALSE(copy.pawnCarrier().busy(me));
}

TEST_CASE("Pawn carry: a rescuer lifts and lays a downed colonist over the carry's times, shown as a lift and a lay") {
    Sim sim(SimSettings{7, 64, 0, 0, true}, carryDefs());
    sim.mentalBreaks().setNatural(false);
    sim.things().spawn("HospitalBed", CellPos{20, 20, 0});
    const Entity doctor = sim.things().spawn("Human", CellPos{10, 10, 0});
    sim.jobs().addWorker(doctor);
    for (int h = 0; h < 24; ++h) {
        sim.submit(SetScheduleCommand{doctor, h, ScheduleKind::Work});
    }
    const Entity patient = carryDowned(sim, CellPos{30, 30, 0}, kPlayerFaction);
    sim.jobs().addWorker(patient);
    sim.step();
    CARRY_REQUIRE(sim.things().registry().get<Health>(patient).downed);
    bool sawLift = false;
    bool sawCarry = false;
    bool sawLay = false;
    bool sawFront = true;
    // (A carried body is over the bed as its carrier walks onto it, so wait for the carry to end too.)
    for (int i = 0; i < 20000 && (sim.jobs().bedUnder(patient) == kNoEntity || sim.jobs().carryingPawn(doctor) != kNoEntity); ++i) {
        sim.step();
        if (i % 3 != 0) {
            continue;
        }
        const ThingView* view = carryView(sim, doctor);
        if (view == nullptr || view->carryingPawn != patient) {
            continue;
        }
        sawLift = sawLift || view->carryPhase == static_cast<uint8_t>(CarryPhase::Lift);
        sawFront = sawFront && view->carryFront;
        if (view->carryPhase == static_cast<uint8_t>(CarryPhase::Lift) && view->carryShare < 0.9f) {
            // Knelt right before them, looking at them.
            const ThingView* lies = carryView(sim, patient);
            CARRY_REQUIRE(lies != nullptr);
            CHECK(std::hypot(lies->x - view->x, lies->y - view->y) == doctest::Approx(0.62f).epsilon(0.12));
        }
        sawCarry = sawCarry || view->carryPhase == static_cast<uint8_t>(CarryPhase::Carry);
        if (view->carryPhase == static_cast<uint8_t>(CarryPhase::Lay)) {
            sawLay = true;
            CHECK(view->carryToBed);
            CHECK(view->carryToX == doctest::Approx(20.5f));
        }
    }
    CHECK(sim.jobs().bedUnder(patient) != kNoEntity);
    CHECK(sim.things().registry().get<Health>(patient).rest == RestKind::HospitalBed);
    CHECK(sawLift);
    CHECK(sawCarry);
    CHECK(sawLay);
    CHECK(sawFront);  // nobody to fight about: in both arms before the chest (sneed 2026-12-25)
}

TEST_CASE("Pawn carry: a friend is carried in both arms in peace, on the back in a fight, and data says who else") {
    CHECK(pawnCarryRulesFrom(*carryDefs()).frontRescue);
    CHECK_FALSE(pawnCarryRulesFrom(*carryDefs()).frontInDanger);
    CHECK_FALSE(pawnCarryRulesFrom(*carryDefs()).frontCapture);
    CHECK_FALSE(pawnCarryRulesFrom(*carryDefs()).frontPlayer);
    Sim sim(SimSettings{7, 64, 0, 0, true}, carryDefs());
    const Entity doctor = sim.things().spawn("Human", CellPos{10, 10, 0});
    sim.jobs().addWorker(doctor);
    std::string error;
    sim.fighters().setFaction(doctor, kPlayerFaction, error);
    Job rescue;
    rescue.type = JobType::Rescue;
    Job capture;
    capture.type = JobType::CapturePrisoner;
    CHECK(sim.jobs().carriesInFront(doctor, rescue));
    CHECK_FALSE(sim.jobs().carriesInFront(doctor, capture));
    sim.jobs().setDangerNear([](const Position&) { return true; });
    CHECK_FALSE(sim.jobs().carriesInFront(doctor, rescue));
    sim.jobs().setFrontCarry(78, 48, true, true, true);
    CHECK(sim.jobs().carriesInFront(doctor, rescue));
    CHECK(sim.jobs().carriesInFront(doctor, capture));
}

TEST_CASE("Pawn carry: a dead machine's wreck is solid, isn't carried, and gives up its core once") {
    // sneed 2026-12-03: robots "should have a corpse like a pawn" that you can't walk through. sneed 2026-12-10: "we no
    // longer haul mechanoids for now, instead you access their core looting it (the corpse remains the same) the core
    // can be shredded. its heavy - 5-20kg depending on the robots size".
    Sim sim(SimSettings{7, 64, 0, 0, true}, carryDefs());
    const Entity me = carryPlayer(sim, CellPos{20, 20, 0});
    const Entity mech = sim.things().spawn("Mech_Tunneler", CellPos{24, 20, 0});
    CARRY_REQUIRE(mech != kNoEntity);
    sim.step();
    CARRY_REQUIRE(sim.health().kill(mech, DeathCause::VitalPartLost));
    sim.step();
    const PawnCarrier& carrier = sim.pawnCarrier();
    const float wreckX = sim.things().registry().get<Position>(mech).x;
    const float radius = sim.combat().motion().bodyRadius(mech);
    CHECK(radius == doctest::Approx(0.8f));

    // Walking into it: the player stops against the wreck, which doesn't move.
    for (int i = 0; i < 90; ++i) {
        const Position& p = sim.things().registry().get<Position>(me);
        sim.submit(DirectMoveCommand{me, p.x + 0.08f, p.y});
        sim.step();
    }
    const Position stopped = sim.things().registry().get<Position>(me);
    CHECK(stopped.x < wreckX - radius);
    // sneed 2026-12-07 ("I can still walk inside mech corpses"): it is solid over the whole length it lies at.
    CHECK(stopped.x < wreckX - static_cast<float>(sim.defs().find("Things", "Mech_Tunneler")->number("race.wreckRadiusM", 0.0)));
    CHECK(sim.things().registry().get<Position>(mech).x == doctest::Approx(wreckX));

    // X doesn't lift it; F (the carry command on the wreck) takes the core into the bag and the wreck stays where it lies.
    CHECK(carrier.pickable(me) == kNoEntity);
    CHECK(carrier.coreLootable(me) == mech);
    sim.submit(CarryPawnCommand{me, kNoEntity, false});
    sim.step();
    CHECK(carrier.carrying(me) == kNoEntity);
    const entt::registry& reg = sim.things().registry();
    const Gear* before = reg.try_get<Gear>(me);  // none yet: it carries nothing
    const size_t bagBefore = before != nullptr ? before->inventory.size() : 0;
    sim.submit(CarryPawnCommand{me, mech, false});
    sim.step();
    CHECK(carrier.carrying(me) == kNoEntity);
    CHECK(reg.all_of<CoreTaken>(mech));
    CHECK(sim.things().spawned(mech));
    CHECK(reg.get<Position>(mech).x == doctest::Approx(wreckX));
    CARRY_REQUIRE(reg.all_of<Gear>(me));
    const Gear& after = reg.get<Gear>(me);
    CARRY_REQUIRE(after.inventory.size() == bagBefore + 1);
    const Entity core = after.inventory.back();
    CHECK(sim.defs().get(reg.get<Thing>(core).def).defName() == "MechCoreBreacher");
    CHECK(sim.defs().get(reg.get<Thing>(core).def).number("stats.mass", 0.0) == doctest::Approx(15.0));
    CHECK(carrier.coreLootable(me) == kNoEntity);
    // Only once.
    sim.submit(CarryPawnCommand{me, mech, false});
    sim.step();
    CHECK(reg.get<Gear>(me).inventory.size() == bagBefore + 1);
    // The mark comes back from a save.
    SaveLoadResult loaded = loadSim(saveSim(sim), carryDefs());
    CARRY_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->things().registry().all_of<CoreTaken>(mech));
    CHECK(loaded.sim->stateHash() == sim.stateHash());
}

TEST_CASE("Pawn carry: every machine has a core of 5 to 20 kg, and each core has a shred bill") {
    const DefDatabase& defs = *carryDefs();
    int machines = 0;
    for (const DefId id : defs.idsOfKind("Things")) {
        const Def& def = defs.get(id);
        if (!def.flag("race.mechanical")) {
            continue;
        }
        ++machines;
        const Def* core = defs.find("Things", def.text("race.core"));
        CHECK_MESSAGE(core != nullptr, def.defName());
        if (core == nullptr) {
            continue;
        }
        const double kg = core->number("stats.mass", 0.0);
        CHECK(kg >= 5.0);
        CHECK(kg <= 20.0);
        const std::string tier = core->defName().substr(std::string("MechCore").size());
        CHECK(defs.find("Recipes", "ShredMechCore" + tier) != nullptr);
        CHECK(defs.find("Recipes", "SmashMechCore" + tier) != nullptr);
    }
    CHECK(machines >= 13);
    // RimWorld's shred returns: a centurion-class machine 50 steel and 20 plasteel, a scyther-class one 15 steel.
    const Def* big = defs.find("Recipes", "ShredMechCoreSuperheavy");
    CARRY_REQUIRE(big != nullptr);
    CHECK(big->number("products.Steel", 0.0) == doctest::Approx(50.0));
    CHECK(big->number("products.Plasteel", 0.0) == doctest::Approx(20.0));
}
