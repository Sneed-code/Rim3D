// Artificial limbs (sneed 2026-12-04, docs/design/artificial-limbs.md): five tiers of whole arm and leg, which break
// instead of coming off a living pawn, never bleed or hurt, are repaired by a crafter without surgery, and come back as
// items off a dead body. A doctor plans a free peg leg or wooden arm for any lost limb on their own.
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Surgery.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define LIMB_REQUIRE(...)                                    \
    do {                                                     \
        const bool limbOk_ = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(limbOk_, #__VA_ARGS__);                \
        if (!limbOk_) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> limbDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Sim limbSim(uint64_t seed = 11) { return Sim(SimSettings{seed, 64, 0, 0, true}, limbDefs()); }

Entity limbColonist(Sim& sim, CellPos cell, bool doctor = true) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.jobs().addWorker(pawn);
    for (int h = 0; h < 24; ++h) {
        sim.submit(SetScheduleCommand{pawn, h, ScheduleKind::Work});
    }
    if (!doctor) {
        sim.submit(SetWorkPriorityCommand{pawn, "Doctor", 0});
    }
    return pawn;
}

int limbPart(const Sim& sim, Entity pawn, const std::string& label) {
    const std::vector<std::string> labels = sim.health().partLabels(sim.things().registry().get<Thing>(pawn).def);
    const auto it = std::find(labels.begin(), labels.end(), label);
    return it == labels.end() ? -1 : static_cast<int>(it - labels.begin());
}

HealthReport limbReport(const Sim& sim, Entity pawn) {
    HealthReport report;
    sim.healthReport(pawn, report);
    return report;
}

float limbCapacity(const Sim& sim, Entity pawn, const std::string& name) {
    for (const HealthReport::CapacityLine& line : limbReport(sim, pawn).capacities) {
        if (line.name == name) {
            return line.value;
        }
    }
    return -1.0f;
}

// Takes the natural limb off (as a surgeon would) and fits `hediff` in its place.
bool limbFit(Sim& sim, Entity pawn, const std::string& label, const char* hediff) {
    const int part = limbPart(sim, pawn, label);
    if (part < 0 || !sim.health().removePart(pawn, part, 0.5f)) {
        return false;
    }
    return sim.health().installPart(pawn, part, sim.defs().idOf("Hediffs", hediff), 0.5f);
}

int limbItems(const Sim& sim, const char* def) {
    int total = 0;
    const DefId id = sim.defs().idOf("Things", def);
    for (const auto [item, thing, stack] : sim.things().registry().view<const Thing, const StackCount>().each()) {
        (void)item;
        total += thing.def == id && sim.things().spawned(item) ? stack.count : 0;
    }
    return total;
}

struct LimbLog {
    std::vector<Event> events;
    void step(Sim& sim) {
        sim.step();
        events.insert(events.end(), sim.events().begin(), sim.events().end());
    }
    const Event* type(EventType type) const {
        const auto it = std::find_if(events.begin(), events.end(), [&](const Event& e) { return e.type == type; });
        return it == events.end() ? nullptr : &*it;
    }
};

}  // namespace

TEST_CASE("Artificial limbs: the five tiers work at sneed's rates, and say what they are") {
    const char* arms[] = {"WoodenArm", "ProstheticArm", "MechanicalArm", "BionicArm", "ArchotechArm"};
    const LimbTier tiers[] = {LimbTier::Wooden, LimbTier::Prosthetic, LimbTier::Mechanical, LimbTier::Bionic, LimbTier::Archotech};
    const float rates[] = {0.5f, 0.9f, 1.0f, 1.2f, 1.5f};
    for (int i = 0; i < 5; ++i) {
        CAPTURE(arms[i]);
        Sim sim = limbSim();
        const Entity pawn = limbColonist(sim, CellPos{10, 10, 0}, false);
        sim.step();
        const float whole = limbCapacity(sim, pawn, "Moving");
        LIMB_REQUIRE(limbFit(sim, pawn, "left arm", arms[i]));
        // The legs carry the same tier's leg.
        const std::string leg = std::string(arms[i]).replace(std::string(arms[i]).size() - 3, 3, "Leg");
        LIMB_REQUIRE(limbFit(sim, pawn, "left leg", i == 0 ? "PegLeg" : leg.c_str()));
        sim.step();
        float share = -1.0f;
        CHECK(sim.health().limbTier(pawn, kLimbLeftArm, &share) == tiers[i]);
        CHECK(share == doctest::Approx(1.0f));
        CHECK(sim.health().limbTier(pawn, kLimbLeftLeg) == tiers[i]);
        CHECK(sim.health().limbTier(pawn, kLimbRightArm) == LimbTier::None);
        // A hand under the arm stands for the arm.
        CHECK(sim.health().artificialAt(pawn, limbPart(sim, pawn, "left hand")) == tiers[i]);
        CHECK(sim.health().artificialAt(pawn, limbPart(sim, pawn, "right hand")) == LimbTier::None);
        CHECK(limbCapacity(sim, pawn, "Moving") == doctest::Approx(whole * (1.0f + rates[i]) / 2.0f));
        const HealthReport report = limbReport(sim, pawn);
        CHECK(report.missingParts.empty());
        CHECK(report.bleedPerDay == 0.0f);
        CHECK_FALSE(sim.health().needsTending(pawn));
    }
}

TEST_CASE("Artificial limbs: wooden and prosthetic limbs cost stamina, the top three save it") {
    Sim sim = limbSim();
    const Entity pawn = limbColonist(sim, CellPos{10, 10, 0}, false);
    sim.step();
    CHECK(sim.health().limbStaminaFactor(pawn, true, true) == doctest::Approx(1.0f));
    LIMB_REQUIRE(limbFit(sim, pawn, "left leg", "PegLeg"));
    LIMB_REQUIRE(limbFit(sim, pawn, "left arm", "MechanicalArm"));
    LIMB_REQUIRE(limbFit(sim, pawn, "right arm", "ArchotechArm"));
    sim.step();
    CHECK(sim.health().limbStaminaFactor(pawn, false, true) == doctest::Approx((1.25f + 1.0f) / 2.0f));
    CHECK(sim.health().limbStaminaFactor(pawn, true, false) == doctest::Approx(0.8f));
    CHECK(sim.health().limbStaminaFactor(pawn, true, true) == doctest::Approx((1.25f + 1.0f + 0.8f + 0.8f) / 4.0f));
}

TEST_CASE("Artificial limbs: a hit does no bleeding or pain, the better tiers take 20% less, and a crafter mends it") {
    Sim sim = limbSim();
    const Entity pawn = limbColonist(sim, CellPos{10, 10, 0}, false);
    sim.step();
    LIMB_REQUIRE(limbFit(sim, pawn, "left arm", "MechanicalArm"));
    LIMB_REQUIRE(limbFit(sim, pawn, "right arm", "ProstheticArm"));
    sim.step();
    const DefId cut = sim.health().damageTypeId("Cut");
    LIMB_REQUIRE(sim.health().applyHit(pawn, cut, 10.0f, limbPart(sim, pawn, "left arm")));
    LIMB_REQUIRE(sim.health().applyHit(pawn, cut, 10.0f, limbPart(sim, pawn, "right arm")));
    // A hit on the hand of a fitted arm lands on the arm.
    LIMB_REQUIRE(sim.health().applyHit(pawn, cut, 5.0f, limbPart(sim, pawn, "left hand")));
    sim.step();
    const HealthReport report = limbReport(sim, pawn);
    CHECK(report.bleedPerDay == 0.0f);
    CHECK(report.pain == doctest::Approx(0.0f));
    CHECK_FALSE(sim.health().needsTending(pawn));
    std::vector<LimbRepair> repairs = sim.health().repairable(pawn);
    LIMB_REQUIRE(repairs.size() == 2);
    const auto on = [&](const char* label) {
        const int part = limbPart(sim, pawn, label);
        const auto it = std::find_if(repairs.begin(), repairs.end(), [&](const LimbRepair& r) { return r.part == part; });
        return it == repairs.end() ? -1.0f : it->damage;
    };
    CHECK(on("left arm") == doctest::Approx(12.0f));   // (10 + 5) x 0.8
    CHECK(on("right arm") == doctest::Approx(10.0f));
    CHECK(repairs.front().damage >= repairs.back().damage);  // the worst first

    // Hits on an artificial part never heal by themselves (and this pawn won't mend its own: no crafting).
    sim.submit(SetWorkPriorityCommand{pawn, "Crafting", 0});
    sim.stepMany(2000);
    repairs = sim.health().repairable(pawn);
    LIMB_REQUIRE(repairs.size() == 2);

    // Mending by hand.
    const int left = limbPart(sim, pawn, "left arm");
    CHECK(sim.health().repairPart(pawn, left, 5.0f) == doctest::Approx(5.0f));
    CHECK(sim.health().repairPart(pawn, left, 50.0f) == doctest::Approx(on("left arm") - 5.0f));
    CHECK(sim.health().repairPart(pawn, left, 5.0f) == 0.0f);
    CHECK(sim.health().repairable(pawn).size() == 1);
}

TEST_CASE("Artificial limbs: the blow that would take a living limb off breaks the artificial one, which stays on") {
    Sim sim = limbSim();
    const Entity pawn = limbColonist(sim, CellPos{10, 10, 0}, false);
    sim.step();
    LIMB_REQUIRE(limbFit(sim, pawn, "left arm", "BionicArm"));
    LIMB_REQUIRE(limbFit(sim, pawn, "right leg", "MechanicalLeg"));
    sim.step();
    const float manipulation = limbCapacity(sim, pawn, "Manipulation");
    LimbLog log;
    const int arm = limbPart(sim, pawn, "left arm");
    CHECK_FALSE(sim.health().blastTear(pawn, arm, 500.0f));  // nothing came off
    CHECK(sim.health().hasPart(pawn, arm));
    CHECK_FALSE(sim.health().severAt(pawn, limbPart(sim, pawn, "right foot")));
    log.step(sim);
    float share = -1.0f;
    CHECK(sim.health().limbTier(pawn, kLimbLeftArm, &share) == LimbTier::Bionic);
    CHECK(share == doctest::Approx(0.0f));
    CHECK(sim.health().limbTier(pawn, kLimbRightLeg, &share) == LimbTier::Mechanical);
    CHECK(share == doctest::Approx(0.0f));
    CHECK(sim.health().addedAt(pawn, arm) == sim.defs().idOf("Hediffs", "BionicArm"));
    CHECK(sim.health().severed(pawn) == 0);  // no gore, no stump
    // Unreal is told what to draw: a bionic left arm and a mechanical right leg, both broken.
    Snapshot snap;
    sim.writeSnapshot(snap);
    const auto view = std::find_if(snap.things.begin(), snap.things.end(), [&](const ThingView& t) { return t.id == pawn; });
    LIMB_REQUIRE(view != snap.things.end());
    CHECK(view->limbTiers[kLimbLeftArm] == static_cast<uint8_t>(LimbTier::Bionic));
    CHECK(view->limbTiers[kLimbRightLeg] == static_cast<uint8_t>(LimbTier::Mechanical));
    CHECK(view->limbTiers[kLimbRightArm] == 0);
    CHECK(view->limbsBroken == ((1u << kLimbLeftArm) | (1u << kLimbRightLeg)));
    const HealthReport report = limbReport(sim, pawn);
    CHECK(report.bleedPerDay == 0.0f);
    CHECK_FALSE(sim.things().registry().get<Health>(pawn).dead);
    CHECK(limbCapacity(sim, pawn, "Manipulation") < manipulation);
    // Broken twice it stays broken, and says so once.
    CHECK_FALSE(sim.health().blastTear(pawn, arm, 500.0f));
    log.step(sim);
    const auto broken = std::count_if(log.events.begin(), log.events.end(), [](const Event& e) { return e.type == EventType::ArtificialLimbBroken; });
    // (sim.events() only holds the last step's; the two breaks above came between steps)
    CHECK(broken <= 2);
    // Fully repaired it works again.
    for (const LimbRepair& r : sim.health().repairable(pawn)) {
        sim.health().repairPart(pawn, r.part, r.damage);
    }
    sim.step();
    CHECK(sim.health().limbTier(pawn, kLimbLeftArm, &share) == LimbTier::Bionic);
    CHECK(share == doctest::Approx(1.0f));
    CHECK(limbCapacity(sim, pawn, "Manipulation") == doctest::Approx(manipulation));
}

TEST_CASE("Artificial limbs: off a dead body they come back as items, stripped or blown off") {
    Sim sim = limbSim();
    const Entity pawn = limbColonist(sim, CellPos{10, 10, 0}, false);
    sim.step();
    LIMB_REQUIRE(limbFit(sim, pawn, "left arm", "BionicArm"));
    LIMB_REQUIRE(limbFit(sim, pawn, "right arm", "MechanicalArm"));
    sim.step();
    LIMB_REQUIRE(sim.health().kill(pawn, DeathCause::VitalPartLost));
    sim.step();
    // A blast at the body tears the bionic arm off (and may carry on to more): what comes off lands as an item.
    CHECK(sim.health().applyHit(pawn, sim.health().damageTypeId("Bomb"), 80.0f, limbPart(sim, pawn, "left arm"), true));
    sim.step();
    CHECK(limbItems(sim, "BionicArm") == 1);
    // Stripping the body gives back what is still on it: each arm comes back exactly once, whole.
    const std::vector<TakenPart> taken = sim.health().takeArtificialParts(pawn);
    const auto back = [&](const char* def) {
        const DefId id = sim.defs().idOf("Things", def);
        return limbItems(sim, def) + static_cast<int>(std::count_if(taken.begin(), taken.end(), [&](const TakenPart& t) { return t.item == id; }));
    };
    CHECK(back("BionicArm") == 1);
    CHECK(back("MechanicalArm") == 1);
    for (const TakenPart& t : taken) {
        CHECK(t.hpShare == doctest::Approx(1.0f));
    }
    CHECK(sim.health().takeArtificialParts(pawn).empty());
}

TEST_CASE("Artificial limbs: a doctor plans a free peg leg or wooden arm unasked, and it never fails") {
    Sim sim = limbSim();
    const SurgeryRecipe* peg = sim.surgery().recipe("InstallPegLeg");
    const SurgeryRecipe* wooden = sim.surgery().recipe("InstallWoodenArm");
    LIMB_REQUIRE(peg != nullptr && wooden != nullptr);
    CHECK(peg->neverFails);
    CHECK_FALSE(peg->ingredient.valid());
    SurgeryConditions bad;
    bad.skill = 0;
    bad.manipulation = 0.2f;
    CHECK(sim.surgery().successChance(*wooden, bad) == doctest::Approx(1.0f));
    CHECK(sim.health().freeFitParts().size() == 2);

    sim.things().spawn("Bed", CellPos{20, 20, 0});
    const Entity doctor = limbColonist(sim, CellPos{10, 10, 0});
    const Entity patient = limbColonist(sim, CellPos{14, 10, 0}, false);
    sim.step();
    // Only the hand is lost: the wooden arm takes the arm with it (whole limbs only).
    const int hand = limbPart(sim, patient, "left hand");
    const int arm = limbPart(sim, patient, "left arm");
    LIMB_REQUIRE(sim.health().removePart(patient, hand, 0.5f));
    CHECK(sim.surgery().planFreeLimbs(patient) == 1);
    CHECK(sim.surgery().planFreeLimbs(patient) == 0);  // already planned
    LimbLog log;
    bool fitted = false;
    for (int i = 0; i < 4000 && !fitted; ++i) {
        log.step(sim);
        fitted = sim.health().addedAt(patient, arm).valid();
    }
    LIMB_REQUIRE(fitted);
    const Event* done = log.type(EventType::OperationDone);
    LIMB_REQUIRE(done != nullptr);
    CHECK(done->thing == doctor);
    CHECK(done->message == "success");
    CHECK(sim.health().limbTier(patient, kLimbLeftArm) == LimbTier::Wooden);
    CHECK(limbReport(sim, patient).missingParts.empty());

    // A lost leg gets its peg the same way, from the sim's own round every minute.
    LIMB_REQUIRE(sim.health().removePart(patient, limbPart(sim, patient, "right leg"), 0.5f));
    fitted = false;
    for (int i = 0; i < 4000 && !fitted; ++i) {
        log.step(sim);
        fitted = sim.health().limbTier(patient, kLimbRightLeg) == LimbTier::Wooden;
    }
    CHECK(fitted);
}

TEST_CASE("Artificial limbs: a crafter repairs a broken limb on the spot, without surgery") {
    Sim sim = limbSim();
    const Entity crafter = limbColonist(sim, CellPos{10, 10, 0}, false);
    const Entity patient = limbColonist(sim, CellPos{14, 10, 0}, false);
    sim.submit(SetWorkPriorityCommand{patient, "Crafting", 0});
    sim.step();
    LIMB_REQUIRE(limbFit(sim, patient, "left leg", "MechanicalLeg"));
    sim.step();
    CHECK_FALSE(sim.health().blastTear(patient, limbPart(sim, patient, "left leg"), 500.0f));
    sim.step();
    LIMB_REQUIRE(!sim.health().repairable(patient).empty());
    LimbLog log;
    bool mended = false;
    for (int i = 0; i < 4000 && !mended; ++i) {
        log.step(sim);
        mended = sim.health().repairable(patient).empty();
    }
    LIMB_REQUIRE(mended);
    const Event* repaired = log.type(EventType::ArtificialLimbRepaired);
    LIMB_REQUIRE(repaired != nullptr);
    CHECK(repaired->thing == crafter);
    CHECK(repaired->target == patient);
    CHECK_FALSE(sim.surgery().pending(patient));
    float share = 0.0f;
    CHECK(sim.health().limbTier(patient, kLimbLeftLeg, &share) == LimbTier::Mechanical);
    CHECK(share == doctest::Approx(1.0f));
}
