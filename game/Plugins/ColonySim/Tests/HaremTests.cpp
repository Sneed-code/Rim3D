#include "ColonySim/Attendants.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// docs/design/lovin.md "Harems", "Libido" and "Kisses" (sneed 2026-12-04).

#define HAREM_REQUIRE(...)                       \
    do {                                         \
        const bool haremChecked = (__VA_ARGS__); \
        CHECK(haremChecked);                     \
        if (!haremChecked) {                     \
            return;                              \
        }                                        \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> haremDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Sim haremSim() { return Sim(SimSettings{5, 48, 0, 0, true}, haremDefs()); }

Entity haremPawn(Sim& sim, CellPos cell, bool female, bool sleepy = true) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.jobs().addWorker(pawn);
    Colonist colonist;
    colonist.age = 25;
    colonist.female = female;
    sim.things().registry().emplace<Colonist>(pawn, std::move(colonist));
    for (int h = 0; h < 24; ++h) {
        sim.submit(SetScheduleCommand{pawn, h, sleepy ? ScheduleKind::Sleep : ScheduleKind::Joy});
    }
    return pawn;
}

// Makes the components (first step) and keeps everybody from chatting on its own.
void haremStart(Sim& sim) {
    sim.step();
    entt::registry& reg = sim.things().registry();
    for (const Entity pawn : reg.view<Social>()) {
        reg.get<Social>(pawn).nextTalk = sim.time().seconds + 100 * kSecondsPerDay;
    }
}

void haremBond(Sim& sim, Entity a, Entity b, BondKind kind = BondKind::Lover) {
    entt::registry& reg = sim.things().registry();
    reg.get<Social>(a).bonds.push_back(Bond{kind, b, 0});
    reg.get<Social>(b).bonds.push_back(Bond{kind, a, 0});
}

bool haremThought(Sim& sim, Entity pawn, const std::string& def) {
    for (const ThoughtView& t : sim.mood().thoughts(pawn, sim.time().seconds)) {
        if (t.def == def) {
            return true;
        }
    }
    return false;
}

std::string haremDescription(Sim& sim, Entity pawn, const std::string& def) {
    for (const ThoughtView& t : sim.mood().thoughts(pawn, sim.time().seconds)) {
        if (t.def == def) {
            return t.description;
        }
    }
    return std::string();
}

int haremEvents(Sim& sim, int steps, const std::string& message) {
    int n = 0;
    for (int i = 0; i < steps; ++i) {
        sim.step();
        for (const Event& e : sim.events()) {
            n += e.type == EventType::Lovin && e.message == message ? 1 : 0;
        }
    }
    return n;
}

}  // namespace

TEST_CASE("Harems: men love women, women love men and women, men never men") {
    Sim sim = haremSim();
    HAREM_REQUIRE(sim.social().rules().harems);
    const Entity man = haremPawn(sim, CellPos{20, 20, 0}, false);
    const Entity man2 = haremPawn(sim, CellPos{21, 20, 0}, false);
    const Entity woman = haremPawn(sim, CellPos{22, 20, 0}, true);
    const Entity woman2 = haremPawn(sim, CellPos{23, 20, 0}, true);
    haremStart(sim);
    CHECK(sim.social().attractedTo(man, woman));
    CHECK(sim.social().attractedTo(woman, man));
    CHECK(sim.social().attractedTo(woman, woman2));
    CHECK_FALSE(sim.social().attractedTo(man, man2));
}

TEST_CASE("Harems: a man takes a second woman without cheating; a woman with a man may not take another man") {
    Sim sim = haremSim();
    const Entity man = haremPawn(sim, CellPos{20, 20, 0}, false, false);
    const Entity wife = haremPawn(sim, CellPos{21, 20, 0}, true, false);
    const Entity second = haremPawn(sim, CellPos{22, 20, 0}, true, false);
    const Entity rival = haremPawn(sim, CellPos{20, 21, 0}, false, false);
    haremStart(sim);
    haremBond(sim, man, wife);
    std::string error;
    // The man asks a second woman: accepted, no jealousy, a harem now.
    HAREM_REQUIRE(sim.social().interact(man, second, "RomanceAttempt", 1, error));
    CHECK(sim.social().mates(man, second));
    CHECK(sim.social().mates(man, wife));
    CHECK(sim.social().stats().cheats == 0);
    CHECK(sim.social().inHarem(man));
    CHECK(sim.social().inHarem(wife));
    CHECK(sim.social().inHarem(second));
    CHECK(sim.social().haremMan(second) == man);
    // Another man may not ask a woman who has a man; a woman may.
    sim.things().registry().get<Social>(rival).nextTalk = 0;
    CHECK_FALSE(sim.social().interact(rival, wife, "RomanceAttempt", 1, error));
    sim.things().registry().get<Social>(wife).nextTalk = 0;
    sim.things().registry().get<Social>(second).nextTalk = 0;
    CHECK(sim.social().interact(second, wife, "RomanceAttempt", 1, error));
    CHECK(sim.social().mates(second, wife));
    CHECK(sim.social().stats().cheats == 0);
    // A woman with a man who takes a second man cheats on the first.
    sim.things().registry().get<Social>(wife).nextTalk = 0;
    sim.things().registry().get<Social>(rival).nextTalk = 0;
    CHECK(sim.social().interact(wife, rival, "RomanceAttempt", 1, error));
    CHECK(sim.social().stats().cheats == 1);
}

TEST_CASE("Libido: fills in three days, Sexually Frustrated at full, and none for a pawn under age") {
    Sim sim = haremSim();
    const Entity pawn = haremPawn(sim, CellPos{20, 20, 0}, true, false);
    haremStart(sim);
    entt::registry& reg = sim.things().registry();
    reg.get<Social>(pawn).libido = 0.0f;
    sim.stepMany(3600);
    CHECK(sim.social().libido(pawn) == doctest::Approx(1.0f / 72.0f).epsilon(0.02));
    CHECK_FALSE(haremThought(sim, pawn, "SexuallyFrustrated"));
    reg.get<Social>(pawn).libido = 1.0f;
    sim.step();
    CHECK(haremThought(sim, pawn, "SexuallyFrustrated"));
    CHECK_FALSE(haremDescription(sim, pawn, "SexuallyFrustrated").empty());
    Snapshot snap;
    sim.writeSnapshot(snap);
    HAREM_REQUIRE(snap.find(pawn) != nullptr);
    CHECK(snap.find(pawn)->libido == doctest::Approx(1.0f));
    reg.get<Colonist>(pawn).age = 15;
    CHECK(sim.social().libido(pawn) < 0.0f);
    // The protagonist has no libido need at all (sneed 2026-12-07).
    reg.get<Colonist>(pawn).age = 30;
    CHECK(sim.social().libido(pawn) >= 0.0f);
    reg.get<Colonist>(pawn).protagonist = true;
    CHECK(sim.social().libido(pawn) < 0.0f);
    CHECK_FALSE(sim.social().sexuallyFrustrated(pawn));
}

// sneed 2026-12-24 (docs/design/concubines.md): 4 times faster into twice the reserve, so half as much of the bar each time.
TEST_CASE("Libido: a concubine's comes back four times faster and holds twice as much, only while she is one") {
    Sim sim = haremSim();
    const Entity man = haremPawn(sim, CellPos{20, 20, 0}, false);
    const Entity woman = haremPawn(sim, CellPos{24, 20, 0}, true);
    sim.things().spawn("DoubleBed", CellPos{22, 24, 0});
    haremStart(sim);
    haremBond(sim, man, woman);
    entt::registry& reg = sim.things().registry();
    const float hour = 1.0f / 72.0f;  // an hour's worth for anybody else
    reg.emplace<ConcubineRole>(woman);
    CHECK(sim.social().isConcubine(woman));
    CHECK_FALSE(sim.social().isConcubine(man));
    reg.get<Social>(woman).libido = 0.0f;
    reg.get<Social>(man).libido = 0.0f;
    sim.stepMany(3600);
    CHECK(sim.social().libido(woman) == doctest::Approx(2.0f * hour).epsilon(0.02));
    CHECK(sim.social().libido(man) == doctest::Approx(hour).epsilon(0.02));

    reg.get<Social>(man).libido = 0.9f;
    reg.get<Social>(woman).libido = 0.9f;
    reg.get<Social>(man).nextLovin = 0;
    reg.get<Social>(woman).nextLovin = 0;
    reg.get<Needs>(man).rest = 0.3f;
    reg.get<Needs>(woman).rest = 0.3f;
    int steps = 0;
    while (!sim.social().inLovin(woman) && steps++ < 900) {
        sim.step();
    }
    HAREM_REQUIRE(sim.social().inLovin(woman));
    while (sim.social().inLovin(woman) && steps++ < 8000) {
        sim.step();
    }
    CHECK(sim.social().libido(woman) == doctest::Approx(0.7f).epsilon(0.03));
    CHECK(sim.social().libido(man) == doctest::Approx(0.5f).epsilon(0.05));

    // Out of the role she is as anybody else.
    reg.remove<ConcubineRole>(woman);
    CHECK_FALSE(sim.social().isConcubine(woman));
    reg.get<Social>(woman).libido = 0.0f;
    sim.stepMany(3600);
    CHECK(sim.social().libido(woman) == doctest::Approx(hour).epsilon(0.02));
}

TEST_CASE("Libido: no lovin at 0; lovin drops it 40%, a harem 20%") {
    Sim sim = haremSim();
    const Entity man = haremPawn(sim, CellPos{20, 20, 0}, false);
    const Entity woman = haremPawn(sim, CellPos{24, 20, 0}, true);
    sim.things().spawn("DoubleBed", CellPos{22, 24, 0});
    haremStart(sim);
    haremBond(sim, man, woman);
    entt::registry& reg = sim.things().registry();
    reg.get<Social>(man).libido = 0.0f;
    reg.get<Social>(woman).libido = 0.0f;
    reg.get<Needs>(man).rest = 0.3f;
    reg.get<Needs>(woman).rest = 0.3f;
    CHECK(haremEvents(sim, 900, "started") == 0);

    // Wake them, give them libido, back to bed: lovin, then each 40% lower.
    Sim sim2 = haremSim();
    const Entity m2 = haremPawn(sim2, CellPos{20, 20, 0}, false);
    const Entity w2 = haremPawn(sim2, CellPos{24, 20, 0}, true);
    sim2.things().spawn("DoubleBed", CellPos{22, 24, 0});
    haremStart(sim2);
    haremBond(sim2, m2, w2);
    entt::registry& reg2 = sim2.things().registry();
    reg2.get<Social>(m2).libido = 0.9f;
    reg2.get<Social>(w2).libido = 0.9f;
    reg2.get<Needs>(m2).rest = 0.3f;
    reg2.get<Needs>(w2).rest = 0.3f;
    int steps = 0;
    while (!sim2.social().inLovin(m2) && steps++ < 900) {
        sim2.step();
    }
    HAREM_REQUIRE(sim2.social().inLovin(m2));
    while (sim2.social().inLovin(m2) && steps++ < 8000) {
        sim2.step();
    }
    CHECK(sim2.social().libido(m2) == doctest::Approx(0.5f).epsilon(0.05));
    CHECK(sim2.social().libido(w2) == doctest::Approx(0.5f).epsilon(0.05));
    CHECK(haremThought(sim2, w2, "GotSomeLovin"));
    CHECK(reg2.get<Social>(w2).lastManLovin >= 0);
}

TEST_CASE("Harems: the man takes his women in turn, one a night, and they share his room") {
    Sim sim = haremSim();
    const Entity man = haremPawn(sim, CellPos{20, 20, 0}, false);
    const Entity a = haremPawn(sim, CellPos{21, 20, 0}, true);
    const Entity b = haremPawn(sim, CellPos{22, 20, 0}, true);
    const Entity c = haremPawn(sim, CellPos{23, 20, 0}, true);
    haremStart(sim);
    haremBond(sim, man, a, BondKind::Spouse);
    haremBond(sim, man, b, BondKind::Spouse);
    haremBond(sim, man, c, BondKind::Spouse);
    HAREM_REQUIRE(sim.social().inHarem(man));
    std::vector<Entity> turns;
    for (int night = 0; night < 4; ++night) {
        const Entity tonight = sim.social().bedmateTonight(man);
        turns.push_back(tonight);
        CHECK(sim.social().bedmateTonight(tonight) == man);
        for (const Entity w : {a, b, c}) {
            if (w != tonight) {
                CHECK(sim.social().bedmateTonight(w) != man);
            }
        }
        sim.stepMany(static_cast<int>(kSecondsPerDay));
    }
    // Three different women over three nights, then the first again.
    CHECK(turns[0] != turns[1]);
    CHECK(turns[1] != turns[2]);
    CHECK(turns[0] != turns[2]);
    CHECK(turns[3] == turns[0]);
}

TEST_CASE("Harems: beds swap for tonight's turn, and a waiting wife is jealous until her own lovin") {
    Sim sim = haremSim();
    const Entity man = haremPawn(sim, CellPos{20, 20, 0}, false, false);
    const Entity a = haremPawn(sim, CellPos{21, 20, 0}, true, false);
    const Entity b = haremPawn(sim, CellPos{22, 20, 0}, true, false);
    const Entity doubleBed = sim.things().spawn("DoubleBed", CellPos{22, 24, 0});
    const Entity single = sim.things().spawn("Bed", CellPos{26, 24, 0});
    haremStart(sim);
    haremBond(sim, man, a);
    haremBond(sim, man, b);
    std::string error;
    HAREM_REQUIRE(sim.jobs().assignBed(doubleBed, man, error));
    const Entity tonight = sim.social().bedmateTonight(man);
    const Entity waiting = tonight == a ? b : a;
    // Last night's woman has the place beside him; tonight's has the single bed.
    HAREM_REQUIRE(sim.jobs().assignBed(doubleBed, waiting, error));
    HAREM_REQUIRE(sim.jobs().assignBed(single, tonight, error));
    sim.social().rotateHaremBeds(tonight);
    CHECK(sim.jobs().bedOf(tonight) == doubleBed);
    CHECK(sim.jobs().bedOf(waiting) == single);
    CHECK(sim.jobs().bedOf(man) == doubleBed);

    // Lovin with tonight's woman: the other one is jealous until she gets hers. Harem lovin counts half and drops 20%.
    entt::registry& reg = sim.things().registry();
    reg.get<Social>(man).lastLovin = sim.time().seconds;
    reg.get<Social>(tonight).lastManLovin = sim.time().seconds;
    sim.step();
    CHECK(haremThought(sim, waiting, "HaremJealous"));
    CHECK_FALSE(haremThought(sim, tonight, "HaremJealous"));
    CHECK_FALSE(haremDescription(sim, waiting, "HaremJealous").empty());
    reg.get<Social>(waiting).lastManLovin = sim.time().seconds + 1;
    sim.step();
    CHECK_FALSE(haremThought(sim, waiting, "HaremJealous"));
}

TEST_CASE("Harems: a harem woman's lovin is the half thought and drops libido 20%") {
    Sim sim = haremSim();
    sim.plants().setSprouting(nullptr);
    const Entity man = haremPawn(sim, CellPos{20, 20, 0}, false);
    const Entity a = haremPawn(sim, CellPos{21, 20, 0}, true);
    const Entity b = haremPawn(sim, CellPos{40, 40, 0}, true, false);
    const Entity doubleBed = sim.things().spawn("DoubleBed", CellPos{22, 24, 0});
    haremStart(sim);
    haremBond(sim, man, a);
    haremBond(sim, man, b);
    std::string error;
    HAREM_REQUIRE(sim.jobs().assignBed(doubleBed, man, error));
    HAREM_REQUIRE(sim.jobs().assignBed(doubleBed, a, error));
    entt::registry& reg = sim.things().registry();
    // Make tonight a's night whatever the rotation says: b away from the colony counts as absent only when off the
    // map, so give the night to whoever it is and check that one.
    const Entity tonight = sim.social().bedmateTonight(man);
    if (tonight != a) {
        // b's night: b is a Joy-schedule pawn far away; skip a day so it is a's.
        sim.stepMany(static_cast<int>(kSecondsPerDay));
    }
    HAREM_REQUIRE(sim.social().bedmateTonight(man) == a);
    reg.get<Social>(man).libido = 0.9f;
    reg.get<Social>(a).libido = 0.9f;
    reg.get<Needs>(man).rest = 0.3f;
    reg.get<Needs>(a).rest = 0.3f;
    int steps = 0;
    while (!sim.social().inLovin(a) && steps++ < 900) {
        sim.step();
    }
    HAREM_REQUIRE(sim.social().inLovin(a));
    while (sim.social().inLovin(a) && steps++ < 8000) {
        sim.step();
    }
    CHECK(haremThought(sim, a, "GotSomeLovinHarem"));
    CHECK_FALSE(haremThought(sim, a, "GotSomeLovin"));
    CHECK(sim.social().libido(a) == doctest::Approx(0.7f).epsilon(0.05));
    CHECK(sim.social().libido(man) == doctest::Approx(0.7f).epsilon(0.05));
    CHECK(haremThought(sim, b, "HaremJealous"));
}

TEST_CASE("Self-lovin: a single pawn over 50% libido has 45 real seconds alone when it goes to bed") {
    Sim sim = haremSim();
    const Entity pawn = haremPawn(sim, CellPos{20, 20, 0}, true);
    sim.things().spawn("Bed", CellPos{22, 24, 0});
    haremStart(sim);
    entt::registry& reg = sim.things().registry();
    reg.get<Social>(pawn).libido = 0.8f;
    reg.get<Needs>(pawn).rest = 0.3f;
    int steps = 0;
    while (!sim.social().inLovin(pawn) && steps++ < 900) {
        sim.step();
    }
    HAREM_REQUIRE(sim.social().inLovin(pawn));
    CHECK(reg.get<Lovin>(pawn).pose == LovinPose::Alone);
    CHECK(reg.get<Lovin>(pawn).partner == kNoEntity);
    CHECK(reg.get<Lovin>(pawn).until - sim.time().seconds <= 1350);
    CHECK(reg.get<Lovin>(pawn).until - sim.time().seconds > 1300);
    Snapshot snap;
    sim.writeSnapshot(snap);
    HAREM_REQUIRE(snap.find(pawn) != nullptr);
    CHECK(snap.find(pawn)->lovin);
    CHECK(snap.find(pawn)->lovinPose == 3);
    sim.stepMany(1360);
    CHECK_FALSE(sim.social().inLovin(pawn));
    CHECK(sim.social().stats().selfLovins == 1);
    CHECK(sim.social().libido(pawn) == doctest::Approx(0.4f).epsilon(0.05));
    // Not again that night: under 50% now.
    sim.stepMany(600);
    CHECK(sim.social().stats().selfLovins == 1);
}

TEST_CASE("Kisses: the asker walks over, they stand close facing each other and kiss, and it saves") {
    Sim sim = haremSim();
    const Entity man = haremPawn(sim, CellPos{20, 20, 0}, false, false);
    const Entity woman = haremPawn(sim, CellPos{24, 20, 0}, true, false);
    haremStart(sim);
    haremBond(sim, man, woman);
    std::string error;
    HAREM_REQUIRE(sim.social().interact(man, woman, "Kiss", 1, error));
    CHECK(sim.social().kissing(man));
    CHECK(sim.social().kissing(woman));
    entt::registry& reg = sim.things().registry();
    int steps = 0;
    while (!(reg.all_of<KissDate>(man) && reg.get<KissDate>(man).kissing) && steps++ < 600) {
        sim.step();
    }
    sim.step();  // the step after: held still, facing each other
    HAREM_REQUIRE(reg.all_of<KissDate>(man));
    CHECK(reg.get<KissDate>(man).kissing);
    const Position& pm = reg.get<Position>(man);
    const Position& pw = reg.get<Position>(woman);
    const float d = std::hypot(pm.x - pw.x, pm.y - pw.y);
    CHECK(d == doctest::Approx(sim.social().rules().kissGap).epsilon(0.1));
    Snapshot snap;
    sim.writeSnapshot(snap);
    HAREM_REQUIRE(snap.find(man) != nullptr);
    CHECK(snap.find(man)->talkWith == woman);
    CHECK(haremDefs()->get(snap.find(man)->talkDef).defName() == "Kiss");
    // They face each other.
    CHECK(snap.find(man)->facingX * snap.find(woman)->facingX + snap.find(man)->facingY * snap.find(woman)->facingY < -0.9f);

    const std::vector<uint8_t> bytes = saveSim(sim);
    const SaveLoadResult loaded = loadSim(bytes, haremDefs());
    HAREM_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    CHECK(loaded.sim->social().kissing(woman));

    sim.stepMany(130);
    CHECK_FALSE(sim.social().kissing(man));
    CHECK_FALSE(sim.social().kissing(woman));
    CHECK(sim.social().stats().kisses == 1);
    CHECK(haremThought(sim, woman, "Kissed"));
    // Strangers don't kiss.
    const Entity stranger = haremPawn(sim, CellPos{22, 22, 0}, true, false);
    sim.step();
    reg.get<Social>(stranger).nextTalk = 0;
    reg.get<Social>(man).nextTalk = 0;
    CHECK_FALSE(sim.social().interact(man, stranger, "Kiss", 1, error));
}
