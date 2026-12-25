// Overseers keeping slaves in check (docs/design/overseeing.md).
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/MentalBreaks.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Prisoners.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/WorkMotions.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

#define OVS_REQUIRE(...)                                   \
    do {                                                   \
        const bool ovsOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                \
        CHECK(ovsOk);                                      \
        if (!ovsOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> ovsDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// Bare ground in midsummer: nobody has clothes, and in spring they would freeze in ten nights outdoors.
SimSettings ovsSettings() {
    SimSettings s{9, 48, 0, 0, true};
    s.startSecond = 22 * kSecondsPerDay;
    return s;
}

struct OvsPlace {
    Sim sim = Sim(ovsSettings(), ovsDefs());
    std::vector<Event> events;

    // Somebody of the colony: a colonist, or a slave when `slave`.
    Entity person(CellPos cell, bool female, bool slave, int age = 28, ScheduleKind day = ScheduleKind::Anything) {
        const Entity pawn = sim.things().spawn("Human", cell);
        sim.jobs().addWorker(pawn);
        Colonist colonist;
        colonist.age = age;
        colonist.female = female;
        entt::registry& reg = sim.things().registry();
        reg.emplace<Colonist>(pawn, std::move(colonist));
        reg.emplace_or_replace<PawnLooks>(pawn);  // without looks a body plays no motions
        for (int h = 0; h < 24; ++h) {
            sim.submit(SetScheduleCommand{pawn, h, day});
        }
        if (slave) {
            Slave s;
            s.suppression = 1.0f;
            s.homeFaction = 2;
            reg.emplace<Slave>(pawn, s);
        }
        return pawn;
    }
    void food() {
        for (int i = 0; i < 16; ++i) {
            sim.things().spawn("MealSurvivalPack", CellPos{8 + i % 8, 8 + i / 8, 0}, 10);
        }
    }
    void begin() {
        sim.step();
        entt::registry& reg = sim.things().registry();
        for (const Entity pawn : reg.view<Social>()) {
            reg.get<Social>(pawn).nextTalk = sim.time().seconds + 100 * kSecondsPerDay;
        }
    }
    template <typename F>
    bool until(int64_t limit, F done) {
        for (int64_t i = 0; i < limit; ++i) {
            sim.step();
            events.insert(events.end(), sim.events().begin(), sim.events().end());
            if (done()) {
                return true;
            }
        }
        return false;
    }
    std::string failure() const {
        for (const Event& e : events) {
            if (e.type == EventType::CommandFailed) {
                return e.message;
            }
        }
        return std::string();
    }
    int count(EventType type, const std::string& message = std::string()) const {
        return static_cast<int>(std::count_if(events.begin(), events.end(),
                                              [&](const Event& e) { return e.type == type && (message.empty() || e.message == message); }));
    }
};

}  // namespace

TEST_CASE("Overseeing: sessions vary, both are held together for one, and the slave may cower afterwards") {
    OvsPlace p;
    p.food();
    const Entity boss = p.person(CellPos{20, 20, 0}, false, false);
    const Entity slave = p.person(CellPos{24, 20, 0}, false, true);
    p.begin();
    entt::registry& reg = p.sim.things().registry();
    OVS_REQUIRE(p.sim.prisoners().acts().size() >= 5);
    std::set<std::string> seen;
    std::string last;
    bool cowered = false;
    for (int i = 0; i < 8; ++i) {
        Slave& s = reg.get<Slave>(slave);
        s.suppression = 0.3f;
        p.events.clear();
        p.sim.submit(SlaveCommand{boss, slave});
        OVS_REQUIRE(p.until(600, [&] { return p.sim.social().talking(slave) != nullptr || !p.failure().empty(); }));
        CHECK(p.failure() == "");
        const Talking* talk = p.sim.social().talking(slave);
        OVS_REQUIRE(talk != nullptr);
        CHECK(p.sim.prisoners().isAct(talk->def));
        CHECK(talk->with == boss);
        CHECK_FALSE(talk->started);
        // Shown as one motion for the two once the overseer stands still, and only the overseer holds the tool.
        p.until(5, [] { return false; });
        Snapshot snap;
        p.sim.writeSnapshot(snap);
        const ThingView* a = snap.find(boss);
        const ThingView* b = snap.find(slave);
        OVS_REQUIRE(a != nullptr && b != nullptr && a->motion >= 0 && b->motion >= 0);
        CHECK(snap.motions[static_cast<size_t>(a->motion)].def.valid());
        CHECK(snap.motions[static_cast<size_t>(a->motion)].def == snap.motions[static_cast<size_t>(b->motion)].def);
        CHECK_FALSE(b->motionTool);
        const int64_t start = p.sim.time().seconds;
        OVS_REQUIRE(p.until(600, [&] { return p.count(EventType::SlaveSuppressed) > 0; }));
        CHECK(p.sim.time().seconds - start <= 330);  // brief: under 11 real seconds
        CHECK(reg.get<Slave>(slave).suppression == doctest::Approx(0.95f).epsilon(0.01));
        const std::string act = reg.get<Slave>(slave).lastAct;
        CHECK(act != last);
        last = act;
        seen.insert(act);
        p.sim.step();
        if (p.sim.prisoners().cowering(slave)) {
            cowered = true;
            p.sim.writeSnapshot(snap);
            const ThingView* low = snap.find(slave);
            CHECK(low->cowering);
            CHECK(low->motion >= 0);
        }
        OVS_REQUIRE(p.until(400, [&] { return !p.sim.prisoners().cowering(slave) && reg.get<Worker>(slave).job.type != JobType::Party; }));
    }
    CHECK(seen.size() >= 3);
    CHECK(cowered);
}

TEST_CASE("Overseeing: what can't be ordered says why") {
    OvsPlace p;
    const Entity boss = p.person(CellPos{20, 20, 0}, false, false);
    const Entity other = p.person(CellPos{26, 20, 0}, true, false);
    const Entity slave = p.person(CellPos{24, 20, 0}, false, true);
    const Entity second = p.person(CellPos{24, 26, 0}, false, true);
    p.begin();
    const PrisonerSystem& prisoners = p.sim.prisoners();
    CHECK(prisoners.overseeReason(boss, slave) == "the slave is fully suppressed");
    p.sim.things().registry().get<Slave>(slave).suppression = 0.8f;
    CHECK(prisoners.overseeReason(boss, slave) == "");  // the player may, long before an overseer would
    CHECK_FALSE(prisoners.suppressDue(slave));
    CHECK(prisoners.overseeReason(boss, other) == "that pawn is no slave");
    CHECK(prisoners.overseeReason(second, slave) == "only a free colonist can oversee slaves");
    p.sim.submit(SlaveCommand{second, slave});
    p.until(2, [] { return false; });
    CHECK(p.failure() == "only a free colonist can oversee slaves");
}

TEST_CASE("Overseeing: a slave's mood breaks nothing, a colonist's still does") {
    OvsPlace p;
    p.food();
    const Entity slave = p.person(CellPos{24, 20, 0}, false, true);
    const Entity free = p.person(CellPos{20, 20, 0}, false, false);
    p.begin();
    entt::registry& reg = p.sim.things().registry();
    bool colonistBroke = false;
    for (int i = 0; i < 6 * 86400 && !colonistBroke; ++i) {
        for (const Entity pawn : {slave, free}) {
            reg.get<Mood>(pawn).level = 1.0f;
            reg.get<Mood>(pawn).band = MoodBand::Extreme;
        }
        p.sim.step();
        CHECK_FALSE(p.sim.mentalBreaks().active(slave));
        colonistBroke = p.sim.mentalBreaks().active(free);
    }
    CHECK(colonistBroke);
}

TEST_CASE("Overseeing: saved in the middle of a session, a loaded game goes on the same") {
    OvsPlace p;
    p.food();
    const Entity slave = p.person(CellPos{26, 20, 0}, true, true);
    const Entity boss = p.person(CellPos{32, 32, 0}, true, false);
    p.begin();
    entt::registry& reg = p.sim.things().registry();
    reg.get<Slave>(slave).suppression = 0.6f;
    p.sim.submit(SlaveCommand{boss, slave});
    OVS_REQUIRE(p.until(300, [&] { return p.sim.social().talking(slave) != nullptr; }));
    p.sim.submit(SlaveCommand{boss, slave});  // one still waiting in the save

    const std::vector<uint8_t> bytes = saveSim(p.sim);
    SaveLoadResult loaded = loadSim(bytes, ovsDefs());
    INFO(loaded.error);
    OVS_REQUIRE(loaded.sim != nullptr);
    Sim& copy = *loaded.sim;
    CHECK(copy.stateHash() == p.sim.stateHash());
    CHECK(saveSim(copy) == bytes);
    for (int i = 0; i < 4; ++i) {
        p.sim.stepMany(600);
        copy.stepMany(600);
        CHECK(copy.stateHash() == p.sim.stateHash());
    }
}

TEST_CASE("Overseeing: ten days with two slaves, sessions about every three days and nobody stuck") {
    OvsPlace p;
    p.food();
    const Entity boss = p.person(CellPos{20, 20, 0}, false, false);
    const Entity hand = p.person(CellPos{18, 20, 0}, true, false);
    const Entity slaves[2] = {p.person(CellPos{24, 20, 0}, true, true), p.person(CellPos{26, 20, 0}, false, true)};
    for (int i = 0; i < 4; ++i) {
        p.sim.things().spawn("Bed", CellPos{26 + i * 2, 26, 0});
    }
    for (const Entity pawn : {boss, hand, slaves[0], slaves[1]}) {
        for (int h = 0; h < 24; ++h) {
            p.sim.submit(SetScheduleCommand{pawn, h, h >= 22 || h < 6 ? ScheduleKind::Sleep : (h >= 18 ? ScheduleKind::Joy : ScheduleKind::Work)});
        }
    }
    p.begin();
    int sessions[2] = {0, 0};
    std::set<std::string> acts;
    int64_t held = 0;  // the longest anybody was to be held
    entt::registry& reg = p.sim.things().registry();
    for (int64_t i = 0; i < 10 * kSecondsPerDay; ++i) {
        p.sim.step();
        for (const Event& e : p.sim.events()) {
            if (e.type == EventType::SlaveSuppressed) {
                acts.insert(e.message);
                ++sessions[e.target == slaves[0] ? 0 : 1];
            }
        }
        for (const Entity slave : slaves) {
            const Job& job = reg.get<Worker>(slave).job;
            held = std::max<int64_t>(held, job.type == JobType::Party ? job.until - p.sim.time().seconds : 0);
        }
    }
    MESSAGE("sessions " << sessions[0] << " and " << sessions[1] << ", acts " << acts.size() << ", held at most " << held << " s");
    for (int i = 0; i < 2; ++i) {
        OVS_REQUIRE(p.sim.prisoners().isSlave(slaves[i]));
        CHECK(sessions[i] >= 2);
        CHECK(sessions[i] <= 4);
        CHECK(reg.get<Slave>(slaves[i]).suppression > 0.35f);
    }
    CHECK(acts.size() >= 2);
    CHECK(held < 500);
}
