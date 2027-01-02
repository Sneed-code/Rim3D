// Smoking, drinking and taking drugs as it is seen (docs/design/smoking.md): where people go for it, which movement they
// play, how the thing is held and brought to the face, and the smoke that comes out again.
#include "ColonySim/Colonist.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Drugs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Exhale.h"
#include "ColonySim/HandHolds.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Mood.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/WorkMotions.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define SMOKING_REQUIRE(...)                       \
    do {                                           \
        const bool smokingChecked = (__VA_ARGS__); \
        CHECK(smokingChecked);                     \
        if (!smokingChecked) {                     \
            return;                                \
        }                                          \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> smokingDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

const MotionBook& smokingBook() {
    static const MotionBook book = MotionBook::read(*smokingDefs());
    return book;
}

struct SmokingFixture {
    Sim sim;
    explicit SmokingFixture(uint64_t seed = 5) : sim(settings(seed), smokingDefs()) {
        for (int y = 0; y < sim.map().height(); ++y) {
            for (int x = 0; x < sim.map().width(); ++x) {
                sim.plants().remove(CellPos{x, y, 0});
            }
        }
        sim.stepMany(9 * kSecondsPerHour);
    }
    static SimSettings settings(uint64_t seed) {
        SimSettings s;
        s.seed = seed;
        s.mapSize = 64;
        s.wildAnimals = 0;
        s.flatMap = true;
        s.checkpointEvery = 0;
        return s;
    }
    entt::registry& reg() { return sim.things().registry(); }
    Entity bored(CellPos cell) {
        const Entity pawn = sim.things().spawn("Human", cell);
        reg().emplace<Colonist>(pawn, Colonist{});
        reg().emplace_or_replace<PawnLooks>(pawn);
        sim.jobs().addWorker(pawn);
        sim.step();
        reg().get<Joy>(pawn).level = 0.1f;
        return pawn;
    }
    // Until it stands or sits at its place with the thing; false if it never does.
    bool untilAtIt(Entity pawn, const char* use) {
        for (int i = 0; i < 900; ++i) {
            sim.step();
            if (sim.jobs().drugUse(reg().get<Worker>(pawn).job) == use && sim.jobs().atItsPlace(pawn)) {
                return true;
            }
        }
        return false;
    }
    CellPos cell(Entity e) { return cellOf(reg().get<Position>(e)); }
    std::string motion(Entity pawn, bool* tool = nullptr) {
        Snapshot snap;
        sim.writeSnapshot(snap);
        for (const ThingView& v : snap.things) {
            if (v.id == pawn && v.motion >= 0) {
                if (tool != nullptr) {
                    *tool = v.motionTool;
                }
                return smokingDefs()->get(snap.motions[static_cast<size_t>(v.motion)].def).defName();
            }
        }
        return std::string();
    }
    bool remembers(Entity pawn, const char* thought) {
        for (const ThoughtView& t : sim.mood().thoughts(pawn, sim.time().seconds)) {
            if (t.def == thought) {
                return true;
            }
        }
        return false;
    }
};

float smokingFar(const exhale::V& a, const exhale::V& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

// One who stands still and draws on a joint from second 1 to 2 of a clip of 8.
struct SmokingTrial {
    std::vector<MotionTake::Draw> draws{MotionTake::Draw{1.0f, 2.0f}};
    exhale::Rules rules;
    exhale::Cloud cloud;
    exhale::Smoker smoker;
    exhale::Person person;
    float clock = 0.0f;

    explicit SmokingTrial(uint64_t seed, exhale::Kind kind = exhale::Kind::Joint) {
        smoker.begin(seed);
        person.kind = kind;
        person.draws = &draws;
        person.length = 8.0f;
        person.loop = true;
        person.mouth = {0.0f, 0.0f, 1.6f};
        person.ahead = {1.0f, 0.0f, 0.0f};
        person.right = {0.0f, -1.0f, 0.0f};
        person.tip = {0.2f, 0.0f, 1.55f};
        person.tipWay = {1.0f, 0.0f, 0.0f};
        person.lit = true;
        person.close = false;  // only what is breathed out
    }
    void run(float seconds, float wind = 0.0f) {
        constexpr float kFrame = 1.0f / 30.0f;
        for (float t = 0.0f; t < seconds; t += kFrame) {
            clock += kFrame;
            person.time = std::fmod(clock, person.length);
            smoker.step(rules, person, kFrame, cloud.puffs());
            cloud.step(rules, kFrame, [wind](const exhale::V&) { return exhale::V{wind, 0.0f, 0.0f}; }, [](const exhale::V&) { return 0.0f; });
        }
    }
};

double smokingGap(const arm::V3& a, const arm::V3& b) { return arm::length(arm::sub(a, b)); }

}  // namespace

TEST_CASE("Smoking: every drug says how it is taken, and takes as long as in RimWorld") {
    const DefDatabase& defs = *smokingDefs();
    int drugs = 0;
    for (const DefId id : defs.idsOfKind("Things")) {
        if (defs.get(id).has("drug")) {
            ++drugs;
            CHECK_MESSAGE(!defs.get(id).text("drug.use").empty(), defs.get(id).defName());
        }
    }
    CHECK(drugs >= 11);
    // Ticks there over 60 a second, a real second 86.4 of the game's.
    CHECK(defs.find("Things", "SmokeleafJoint")->number("ingestible.baseIngestSeconds") == doctest::Approx(12.0 * 86.4));
    CHECK(defs.find("Things", "PsychiteTea")->number("ingestible.baseIngestSeconds") == doctest::Approx(3.5 * 86.4));
}

TEST_CASE("Smoking: every thing held at the face is known, and every smoke has its lit end") {
    const DefDatabase& defs = *smokingDefs();
    const Def& tools = *defs.find("Rules", "WorkTools");
    for (const DefId id : defs.idsOfKind("Motions")) {
        const std::string smokes = defs.get(id).text("smokes");
        const std::string tool = defs.get(id).text("tool");
        if (smokes.empty() || tool.empty() || tool == "Hose") {  // the water pipe's hose comes with its clip
            continue;
        }
        CHECK_MESSAGE(holds::holdFrom(tools.text(("motionTools." + tool + ".hold").c_str())) != holds::Hold::None, tool);
        CHECK_MESSAGE(tools.has(("motionTools." + tool + ".lit").c_str()), tool);
        CHECK(exhale::kindFrom(smokes) != exhale::Kind::None);
    }
    for (const char* tool : {"Joint", "Pipe", "Bottle", "Cup", "Syringe", "Pill", "Tube"}) {
        CHECK_MESSAGE(holds::holdFrom(tools.text((std::string("motionTools.") + tool + ".hold").c_str())) != holds::Hold::None, tool);
    }
}

TEST_CASE("Smoking: a smoke is carried to a seat, the hands have it, and the clip that is filmed for it plays") {
    SmokingFixture f;
    const Entity pawn = f.bored(CellPos{10, 10, 0});
    f.sim.things().spawn("SmokeleafJoint", CellPos{14, 10, 0});
    f.sim.things().spawn("Armchair", CellPos{17, 12, 0});
    SMOKING_REQUIRE(f.untilAtIt(pawn, "Smoke"));
    CHECK(f.reg().get<Worker>(pawn).job.chair != kNoEntity);
    CHECK(f.cell(pawn) == CellPos{17, 12, 0});

    // On its feet, with nothing to sit on, one of the filmed ways to stand and smoke.
    SmokingFixture g;
    const Entity stands = g.bored(CellPos{10, 10, 0});
    g.sim.things().spawn("SmokeleafJoint", CellPos{14, 10, 0});
    SMOKING_REQUIRE(g.untilAtIt(stands, "Smoke"));
    bool tool = false;
    const std::string plays = g.motion(stands, &tool);
    CHECK_MESSAGE(plays.rfind("Smoke", 0) == 0, plays);
    CHECK(tool);
    const WorkMotion* motion = smokingBook().find(smokingDefs()->idOf("Motions", plays));
    SMOKING_REQUIRE(motion != nullptr && motion->main >= 0);
    CHECK(motion->smokes == "joint");
    CHECK(!smokingBook().takes[static_cast<size_t>(motion->main)].draws.empty());
}

TEST_CASE("Smoking: two on one couch pass it there and back, two on chairs of their own do not") {
    for (const bool couch : {true, false}) {
        SmokingFixture f;
        const Entity one = f.bored(CellPos{10, 10, 0});
        const Entity two = f.bored(CellPos{11, 10, 0});
        const Entity left = f.sim.things().spawn(couch ? "Couch" : "Armchair", CellPos{10, 10, 0});
        const Entity right = couch ? left : f.sim.things().spawn("Armchair", CellPos{11, 10, 0});
        for (const Entity e : {one, two}) {
            Job job;
            job.type = JobType::Ingest;
            job.step = static_cast<uint8_t>(jobStepCount(job.type) - 1);
            job.cell = f.cell(e);
            job.chair = e == one ? left : right;
            job.thing = f.sim.things().spawn("SmokeleafJoint", job.cell);
            job.until = f.sim.time().seconds + 900;
            f.reg().get<Worker>(e).job = job;
        }
        CHECK(f.sim.jobs().smokesWith(one) == (couch ? two : kNoEntity));
        CHECK((f.motion(one) == "SmokeSharedSeated") == couch);
        CHECK(f.motion(two) == f.motion(one));
    }
    for (const WorkMotion& m : smokingBook().motions) {
        if (m.when == "sharing a smoke on a seat") {  // the joint ends each round where it began
            float sync = smokingBook().takes[static_cast<size_t>(m.main)].seconds * 1.5f;
            CHECK_FALSE(smokingBook().turnAbout(m, sync));
            CHECK(smokingBook().leadHolds(m, 1.5f));
            CHECK_FALSE(smokingBook().leadHolds(m, 8.0f));
            CHECK(smokingBook().leadHolds(m, 16.0f));
        }
    }
}

TEST_CASE("Smoking: a fence is leaned on at the height it has, by those it is not too high for") {
    SmokingFixture f;
    for (int x = 8; x < 13; ++x) {
        f.sim.things().spawn("Fence", CellPos{x, 11, 0});
    }
    const Entity pawn = f.bored(CellPos{10, 10, 0});
    const auto smokes = [&] {
        Job job;
        job.type = JobType::Ingest;
        job.step = static_cast<uint8_t>(jobStepCount(job.type) - 1);
        job.cell = CellPos{10, 10, 0};
        job.thing = f.sim.things().spawn("SmokeleafJoint", job.cell);
        job.until = f.sim.time().seconds + 900;
        f.reg().get<Worker>(pawn).job = job;
        return f.motion(pawn);
    };
    float high = 0.0f;
    const Dir8Step way = f.sim.jobs().railBefore(CellPos{10, 10, 0}, high);
    CHECK(way.dx == 0);
    CHECK(way.dy == 1);
    CHECK(high == doctest::Approx(1.1f));
    const Dir8Step none = f.sim.jobs().railBefore(CellPos{20, 20, 0}, high);
    CHECK((none.dx == 0 && none.dy == 0 && high <= 0.0f));
    f.reg().get<PawnLooks>(pawn).height = 1.0f;
    CHECK(smokes() == "SmokeAtRail");
    Snapshot snap;
    f.sim.writeSnapshot(snap);
    const MotionView& at = snap.motions[static_cast<size_t>(snap.find(pawn)->motion)];
    CHECK(at.faceY == doctest::Approx(1.0f));
    CHECK(at.y > 10.8f);   // up to it
    CHECK(at.y < 11.1f);
    CHECK(at.seatM == doctest::Approx(1.1f));
    f.reg().get<PawnLooks>(pawn).height = 0.8f;
    CHECK(smokes() != "SmokeAtRail");
    const WorkMotion* rail = nullptr;
    for (const WorkMotion& m : smokingBook().motions) {
        rail = m.rail == 1 ? &m : rail;
    }
    SMOKING_REQUIRE(rail != nullptr);
    CHECK(rail->railBend(rail->railM, 1.0f) == doctest::Approx(0.0f));
    CHECK(rail->railBend(1.1f, 0.94f) > rail->railBend(1.1f, 1.05f));
}

TEST_CASE("Smoking: who has smoked too much nods off on a seat, never on its feet") {
    for (const bool sits : {true, false}) {
        SmokingFixture f;
        const Entity pawn = f.bored(CellPos{10, 10, 0});
        const Entity chair = f.sim.things().spawn("Armchair", CellPos{10, 10, 0});
        int nods = 0;
        int rests = 0;
        for (int i = 0; i < 1600; i += 20) {
            f.sim.health().setEnvironmentSeverity(pawn, smokingDefs()->idOf("Hediffs", "SmokeleafHigh"), 0.9f);
            Job job;
            job.type = sits ? JobType::Recreate : JobType::Wait;
            job.cell = CellPos{10, 10, 0};
            job.step = static_cast<uint8_t>(jobStepCount(job.type) - 1);
            job.activity = sits ? smokingDefs()->idOf("RecreationActivities", "SocialRelax") : DefId{};
            job.thing = job.chair = sits ? chair : kNoEntity;
            f.reg().get<Worker>(pawn).job = job;
            const std::string plays = f.motion(pawn);
            nods += plays == "NoddingOff" ? 1 : 0;
            rests += plays == "SitBack" ? 1 : 0;
            f.sim.stepMany(20);
        }
        CHECK((nods > 0) == sits);
        CHECK((rests > nods) == sits);  // now and then, not all the time
    }
}

TEST_CASE("Smoking: nobody is stuck with the same place, yet the same game gives the same one") {
    std::vector<CellPos> spots;
    for (int run = 0; run < 2; ++run) {
        SmokingFixture f;
        for (int i = 0; i < 3; ++i) {
            f.bored(CellPos{10 + i, 10, 0});
            f.sim.things().spawn("SmokeleafJoint", CellPos{14, 10 + i, 0});
        }
        f.sim.stepMany(300);
        for (const Entity e : f.reg().view<Colonist>()) {
            spots.push_back(f.reg().get<Worker>(e).job.cell);
        }
    }
    SMOKING_REQUIRE(spots.size() == 6);
    std::sort(spots.begin(), spots.begin() + 3, [](const CellPos& a, const CellPos& b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
    std::sort(spots.begin() + 3, spots.end(), [](const CellPos& a, const CellPos& b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
    for (size_t i = 0; i < 3; ++i) {
        CHECK(spots[i] == spots[i + 3]);
    }
    CHECK(!(spots[0] == spots[1]));
    CHECK(!(spots[1] == spots[2]));
}

TEST_CASE("Smoking: those who smoke together stand close, and both remember it") {
    SmokingFixture f;
    const Entity one = f.bored(CellPos{10, 10, 0});
    const Entity two = f.bored(CellPos{11, 10, 0});
    f.sim.things().spawn("SmokeleafJoint", CellPos{14, 10, 0});
    f.sim.things().spawn("SmokeleafJoint", CellPos{14, 11, 0});
    bool near = false;
    for (int i = 0; i < 2600; ++i) {
        f.sim.step();
        if (f.sim.jobs().drugUse(f.reg().get<Worker>(one).job) == "Smoke" && f.sim.jobs().drugUse(f.reg().get<Worker>(two).job) == "Smoke" && f.sim.jobs().atItsPlace(one) &&
            f.sim.jobs().atItsPlace(two)) {
            const CellPos a = f.cell(one);
            const CellPos b = f.cell(two);
            near = near || (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) <= 9;
        }
    }
    CHECK(near);
    CHECK(f.remembers(one, "SharedSmoke"));
    CHECK(f.remembers(two, "SharedSmoke"));
}

TEST_CASE("Smoking: a breath comes out after each draw and is out before the next, the ember glows while drawing") {
    SmokingTrial t(3);
    t.run(0.9f);
    CHECK(t.cloud.puffs().empty());
    CHECK(t.smoker.ember() < 0.35f);
    t.run(1.0f);
    CHECK(t.smoker.ember() > 0.7f);
    CHECK(t.cloud.puffs().empty());  // still in the lungs
    bool breathed = false;
    for (int i = 0; i < 60; ++i) {
        t.run(0.1f);
        breathed = breathed || t.smoker.breathingOut();
    }
    CHECK(breathed);
    CHECK(!t.smoker.breathingOut());  // second 7.9: nothing left as the next draw is near
    CHECK(t.cloud.puffs().size() > 10);
    CHECK(t.smoker.ember() < 0.35f);
}

TEST_CASE("Smoking: where the film shows the breath going out, it goes out then") {
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        SmokingTrial t(seed);
        const std::vector<float> breaths{5.0f};
        t.person.breaths = &breaths;
        t.run(4.9f);
        CHECK(t.cloud.puffs().empty());
        t.run(0.5f);
        CHECK(t.smoker.breathingOut());
        CHECK(!t.cloud.puffs().empty());
    }
}

TEST_CASE("Smoking: smoke hangs about in a still room and is gone in the wind") {
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        SmokingTrial still(seed);
        still.run(8.0f);
        still.smoker.stop();
        still.run(4.0f);
        CHECK(!still.cloud.puffs().empty());  // 10 s after the draw it can still be seen
        still.run(60.0f);
        CHECK(still.cloud.puffs().empty());

        SmokingTrial windy(seed);
        windy.run(8.0f, 2.5f);
        windy.smoker.stop();
        windy.run(4.0f, 2.5f);
        CHECK(windy.cloud.puffs().empty());
    }
}

TEST_CASE("Smoking: a puff thins as it spreads, goes up and never through the floor") {
    exhale::Cloud cloud;
    const exhale::Rules rules;
    exhale::Puff p;
    p.at = {0.0f, 0.0f, 0.3f};
    p.blown = {0.0f, 0.0f, -2.0f};
    p.radius = 0.02f;
    p.smoke = 0.0006f;
    cloud.puffs().push_back(p);
    float last = p.thickness();
    for (int i = 0; i < 90 && !cloud.puffs().empty(); ++i) {
        cloud.step(rules, 1.0f / 30.0f, nullptr, [](const exhale::V&) { return 0.0f; });
        if (!cloud.puffs().empty()) {
            CHECK(cloud.puffs()[0].thickness() <= last + 0.0001f);
            CHECK(cloud.puffs()[0].at.z >= 0.0f);
            last = cloud.puffs()[0].thickness();
        }
    }
}

TEST_CASE("Smoking: no two breaths need be alike, the same seed gives the same ones, a cough comes at once") {
    bool ways[static_cast<size_t>(exhale::Way::Count)] = {};
    SmokingTrial t(11);
    for (int breath = 0; breath < 60; ++breath) {
        t.run(8.0f);
        ways[static_cast<size_t>(t.smoker.way())] = true;
        t.cloud.puffs().clear();
    }
    CHECK(std::count(std::begin(ways), std::end(ways), true) >= 5);

    SmokingTrial a(21);
    SmokingTrial b(21);
    a.run(6.0f);
    b.run(6.0f);
    SMOKING_REQUIRE(a.cloud.puffs().size() == b.cloud.puffs().size());
    for (size_t i = 0; i < a.cloud.puffs().size(); ++i) {
        CHECK(smokingFar(a.cloud.puffs()[i].at, b.cloud.puffs()[i].at) == doctest::Approx(0.0f));
    }

    SmokingTrial coughs(5, exhale::Kind::Cough);
    coughs.run(2.3f);
    CHECK(coughs.smoker.way() == exhale::Way::Cough);
    CHECK(!coughs.cloud.puffs().empty());
}

TEST_CASE("Smoking: the smoke never grows past what is allowed, however many smoke") {
    exhale::Cloud cloud;
    const exhale::Rules rules;
    std::vector<std::unique_ptr<SmokingTrial>> people;
    for (uint64_t i = 0; i < 40; ++i) {
        people.push_back(std::make_unique<SmokingTrial>(i));
        people.back()->person.close = true;
    }
    for (int frame = 0; frame < 300; ++frame) {
        for (const std::unique_ptr<SmokingTrial>& one : people) {
            one->person.time = std::fmod(static_cast<float>(frame) / 30.0f, 8.0f);
            one->smoker.step(rules, one->person, 1.0f / 30.0f, cloud.puffs());
        }
        cloud.step(rules, 1.0f / 30.0f, nullptr, nullptr);
        CHECK(static_cast<int>(cloud.puffs().size()) <= rules.most);
    }
}

TEST_CASE("Smoking: the hand is at the mouth for the draw, comes and goes smoothly, over the end of a loop too") {
    const std::vector<MotionTake::Draw> draws{MotionTake::Draw{0.1f, 1.0f}, MotionTake::Draw{5.0f, 5.5f}};
    CHECK(exhale::atLips(draws, 0.5f, 8.0f, true, 0.4f) == doctest::Approx(1.0f));
    CHECK(exhale::atLips(draws, 3.0f, 8.0f, true, 0.4f) == doctest::Approx(0.0f));
    CHECK(exhale::atLips(draws, 7.9f, 8.0f, true, 0.4f) > 0.4f);
    CHECK(exhale::atLips(draws, 7.9f, 8.0f, false, 0.4f) == doctest::Approx(0.0f));
    float before = exhale::atLips(draws, 0.0f, 8.0f, true, 0.4f);
    for (float t = 0.01f; t < 8.0f; t += 0.01f) {
        const float now = exhale::atLips(draws, t, 8.0f, true, 0.4f);
        CHECK(std::abs(now - before) < 0.06f);
        before = now;
    }
}

TEST_CASE("Smoking: whatever is held points at the face when it gets there, and nothing tips over on the way") {
    using holds::Hold;
    // A right hand before the face in Unreal's axes: the fingers up, the palm toward the face, which looks along +x; so the thumb is on the right.
    holds::Hand hand;
    hand.wrist = {14.0, 1.0, 140.0};
    hand.index1 = {13.0, 4.0, 148.0};
    hand.middle1 = {13.0, 2.0, 148.5};
    hand.pinky1 = {13.0, -2.0, 147.5};
    hand.index2 = {11.0, 4.0, 151.5};
    hand.middle2 = {11.0, 2.0, 152.0};
    hand.index3 = {9.0, 4.0, 153.0};
    hand.thumb3 = {9.0, 5.5, 150.0};
    holds::Face face;
    face.goal = {6.0, 0.0, 150.0};
    face.ahead = {1.0, 0.0, 0.0};
    const auto at = [&](Hold hold, double near) { return holds::place(hold, hand, face, 1.0, near); };
    for (const Hold hold : {Hold::Pinch, Hold::Pipe, Hold::Bottle, Hold::Cup, Hold::Needle, Hold::Straw, Hold::Pill, Hold::Hose, Hold::Upright, Hold::Tray}) {
        arm::V3 last = at(hold, 0.0).x;
        for (double near = 0.0; near <= 1.0; near += 0.02) {
            const holds::Placed p = at(hold, near);
            CHECK(arm::length(p.x) == doctest::Approx(1.0));
            CHECK(arm::length(p.z) == doctest::Approx(1.0));
            CHECK(arm::dot(p.x, p.z) == doctest::Approx(0.0));
            CHECK_MESSAGE(smokingGap(p.x, last) < 0.25, static_cast<int>(hold), " at ", near);  // no sudden turn
            last = p.x;
        }
    }
    CHECK(at(Hold::Pinch, 1.0).x.x > 0.9);             // the lit end away from the face
    CHECK(at(Hold::Pinch, 0.0).x.x > 0.5);             // and out of the back of the hand before
    CHECK(at(Hold::Pipe, 0.0).z.z == doctest::Approx(1.0));  // the bowl never spills
    CHECK(at(Hold::Pipe, 1.0).z.z == doctest::Approx(1.0));
    // The bowl lies among the fingers, whatever its width, and goes through none of them.
    for (const double thick : {1.0, 1.9, 2.4}) {
        const holds::Placed pipe = holds::place(Hold::Pipe, hand, face, thick, 1.0);
        const arm::V3 bowl = arm::add(pipe.at, arm::mul(pipe.x, 1.8));
        const arm::V3 middle3 = arm::add(hand.middle2, arm::sub(hand.index3, hand.index2));
        const arm::V3 joints[][2] = {{hand.index1, hand.index2}, {hand.index2, hand.index3}, {hand.middle1, hand.middle2}, {hand.middle2, middle3}};
        for (const auto& bone : joints) {
            for (double t = 0.0; t <= 1.0; t += 0.1) {
                CHECK_MESSAGE(smokingGap(bowl, arm::add(bone[0], arm::mul(arm::sub(bone[1], bone[0]), t))) > thick + 0.4, thick);
            }
        }
        CHECK(smokingGap(bowl, hand.middle2) < thick + 4.0);  // still in the hand
    }
    CHECK(at(Hold::Bottle, 1.0).x.x < -0.8);           // its neck to the lips, its bottom up
    CHECK(at(Hold::Bottle, 1.0).x.z < 0.0);
    CHECK(at(Hold::Bottle, 0.0).x.z > 0.6);            // upright enough to stay full
    CHECK(at(Hold::Cup, 0.0).x.z == doctest::Approx(1.0));
    CHECK(at(Hold::Cup, 1.0).x.z > 0.6);
    CHECK(at(Hold::Cup, 1.0).x.x < -0.5);              // tipped toward the one who drinks
    CHECK(at(Hold::Straw, 1.0).x.z > 0.8);             // up to the nose
    CHECK(smokingGap(at(Hold::Pill, 0.0).at, arm::mul(arm::add(hand.index1, hand.pinky1), 0.5)) < 2.6);   // on the palm
    CHECK(smokingGap(at(Hold::Pill, 1.0).at, arm::mul(arm::add(hand.index2, hand.middle2), 0.5)) < 2.1);  // tossed off the fingers

    CHECK(at(Hold::Upright, 1.0).x.z > 0.9);           // a lighter burns upright
    CHECK(at(Hold::Tray, 0.0).z.z == doctest::Approx(1.0));  // nothing slides off a mirror
    CHECK(at(Hold::Tray, 1.0).z.z == doctest::Approx(1.0));

    const holds::Face nose = holds::under(face, 1.0);
    CHECK(nose.goal.z > face.goal.z + 1.5);
    const holds::Face arm = holds::crook({0.0, -20.0, 110.0}, {20.0, -20.0, 105.0}, {5.0, -10.0, 130.0}, 0.0, 1.0);
    CHECK(smokingGap(arm.goal, {4.0, -20.0, 109.0}) < 5.0);
    const holds::Placed needle = holds::place(Hold::Needle, hand, arm, 1.2, 1.0);
    CHECK(arm::dot(needle.x, arm.ahead) > 0.5);        // the point goes in, the thumb pushes from outside
}

TEST_CASE("Smoking: of two who share one, one has it at a time") {
    const WorkMotion* shared = nullptr;
    for (const WorkMotion& m : smokingBook().motions) {
        shared = smokingDefs()->get(m.def).defName() == "SmokeShared" ? &m : shared;
    }
    if (shared == nullptr || shared->passes.empty()) {
        WorkMotion trial;  // not filmed yet: the rule by itself
        trial.passes = {4.0f};
        CHECK(smokingBook().leadHolds(trial, 1.0f));
        return;
    }
    CHECK(smokingBook().leadHolds(*shared, 0.0f));
    // Who got it last begins the next round: who draws is always who has it.
    const MotionTake& giver = smokingBook().takes[static_cast<size_t>(shared->main)];
    const MotionTake& taker = smokingBook().takes[static_cast<size_t>(shared->partner)];
    for (const MotionTake::Draw& d : giver.draws) {
        CHECK(smokingBook().leadHolds(*shared, (d.from + d.to) * 0.5f));
    }
    for (const MotionTake::Draw& d : taker.draws) {
        CHECK(!smokingBook().leadHolds(*shared, (d.from + d.to) * 0.5f));
    }
    for (int round = 0; round < 4; ++round) {
        float sync = (static_cast<float>(round) + 0.25f) * giver.seconds;
        CHECK(smokingBook().turnAbout(*shared, sync) == (round % 2 == 1));
        CHECK(sync == doctest::Approx(0.25f * giver.seconds).epsilon(0.01));
    }
    MotionTrack track;
    track.step(smokingBook(), shared, MotionSide::Lead, 0.03f, false, 0.0f);
    const MotionTrack::Frame after = track.step(smokingBook(), shared, MotionSide::Partner, 0.03f, false, 0.0f);
    CHECK(after.take == shared->partner);
    CHECK(after.fade > 0.3f);
}

TEST_CASE("Smoking: two together light up once, then keep to one way of it, each pair its own") {
    MotionBook book;
    for (const float seconds : {4.0f, 9.0f, 8.0f}) {
        MotionTake take;
        take.seconds = seconds;
        book.takes.push_back(take);
    }
    const char* const whens[] = {"giving a light", "sharing a smoke", "sharing a smoke"};
    for (int i = 0; i < 3; ++i) {
        WorkMotion m;
        m.when = whens[i];
        m.main = i;
        book.motions.push_back(m);
    }
    float sync = 1.5f;
    CHECK(book.together("giving a light", "sharing a smoke", 7, sync) == &book.motions[0]);
    CHECK(sync == doctest::Approx(1.5f));
    bool seen[2] = {false, false};
    for (uint32_t pick = 0; pick < 20; ++pick) {
        sync = 6.0f;
        const WorkMotion* now = book.together("giving a light", "sharing a smoke", pick, sync);
        CHECK(sync == doctest::Approx(2.0f));
        SMOKING_REQUIRE(now == &book.motions[1] || now == &book.motions[2]);
        seen[now - &book.motions[1]] = true;
        float later = 30.0f;
        CHECK(book.together("giving a light", "sharing a smoke", pick, later) == now);
    }
    CHECK(seen[0]);
    CHECK(seen[1]);
    book.motions.erase(book.motions.begin());  // no light filmed: straight to it
    sync = 1.0f;
    CHECK(book.together("giving a light", "sharing a smoke", 3, sync) != nullptr);
    CHECK(sync == doctest::Approx(1.0f));
}

TEST_CASE("Smoking: how long somebody has been at it is counted from the first draw, not from the walk there") {
    SmokingFixture f;
    const Entity pawn = f.bored({30, 30, 0});
    f.sim.things().spawn("SmokeleafJoint", CellPos{36, 30, 0});
    f.sim.stepMany(5);
    SMOKING_REQUIRE(f.untilAtIt(pawn, "Smoke"));
    f.sim.stepMany(3);
    const int64_t at = f.sim.jobs().takingFor(pawn);
    CHECK(at >= 1);
    CHECK(at < 30);
    f.sim.stepMany(60);
    CHECK(f.sim.jobs().takingFor(pawn) == at + 60);
}

TEST_CASE("Smoking: what is noted of a clip lies inside it, in order") {
    for (const MotionTake& take : smokingBook().takes) {
        float last = 0.0f;
        for (const MotionTake::Draw& draw : take.draws) {
            CHECK(draw.from >= last);
            CHECK(draw.to > draw.from);
            last = draw.to;
        }
        CHECK(last <= take.seconds + 0.05f);
        last = 0.0f;
        for (const float breath : take.breaths) {
            CHECK(breath > last);
            last = breath;
        }
        CHECK(last < take.seconds + 0.001f);
    }
}

TEST_CASE("Smoking: a hose reaches from the pipe to the hand, as long as it is, and lies on the floor at most") {
    const holds::V3 from{0.0, 0.0, 50.0};
    for (const double away : {40.0, 80.0, 130.0}) {
        for (const double high : {30.0, 90.0, 150.0}) {
            const holds::V3 to{away, 15.0, high};
            const std::vector<holds::V3> line = holds::hose(from, {1.0, 0.0, 0.0}, to, {-0.3, 0.0, 1.0}, 170.0, 1.2, 46);
            SMOKING_REQUIRE(line.size() == 46u);
            CHECK(arm::length(arm::sub(line.front(), from)) < 0.01);
            CHECK(arm::length(arm::sub(line.back(), to)) < 0.01);
            double total = 0.0;
            double longest = 0.0;
            double lowest = 1000.0;
            for (size_t i = 1; i < line.size(); ++i) {
                const double piece = arm::length(arm::sub(line[i], line[i - 1]));
                total += piece;
                longest = std::max(longest, piece);
                lowest = std::min(lowest, line[i].z);
            }
            CHECK(total == doctest::Approx(170.0).epsilon(0.02));
            CHECK(longest < 3.9);  // pieces of one length
            CHECK(lowest >= 1.19);
            CHECK(line[20].z < std::max(from.z, high));  // it hangs
        }
    }
    // Too far off for it: straight, not broken.
    const std::vector<holds::V3> tight = holds::hose(from, {1.0, 0.0, 0.0}, {250.0, 0.0, 50.0}, {1.0, 0.0, 0.0}, 170.0, 1.2, 46);
    CHECK(tight[23].z == doctest::Approx(50.0).epsilon(0.02));
}

TEST_CASE("Smoking: what is in the hands and when, as the clips were filmed") {
    const auto defs = smokingDefs();
    const MotionBook book = MotionBook::read(*defs);
    const Def& tools = *defs->find("Rules", "WorkTools");
    const auto take = [&](const char* name) {
        const auto found = std::find_if(book.takes.begin(), book.takes.end(), [&](const MotionTake& t) { return t.name == name; });
        CHECK_MESSAGE(found != book.takes.end(), name);
        return found != book.takes.end() ? *found : MotionTake();
    };
    const MotionTake light = take("LightUp");
    CHECK(light.inHand(false, 0.1f));  // a start that brings it to the mouth has it in the hand
    CHECK((!light.draws.empty() && light.litFrom > light.draws.front().from));
    CHECK(light.otherInHand(light.litFrom));
    CHECK(light.otherNear(light.litFrom) == doctest::Approx(1.0f));  // the flame is there when it catches
    CHECK_FALSE(light.otherInHand(light.seconds));                   // then it goes back in the pocket
    const MotionTake tea = take("TeaSip");
    CHECK(tea.otherNear(2.0f) == doctest::Approx(1.0f));             // both hands round the cup, long before the sip
    const MotionTake stub = take("SmokeStub");
    CHECK(stub.inHand(false, 0.1f));
    CHECK_FALSE(stub.inHand(false, 1.0f));
    CHECK(stub.dropped(1.0f));
    CHECK_FALSE(take("SitDown").inHand(false, 0.5f));
    CHECK(take("SmokeStand").inHand(true, 0.5f));
    float last = 0.0f;
    for (float t = 0.0f; t < light.seconds; t += 0.02f) {
        const float near = light.otherNear(t);
        CHECK(std::abs(near - last) < 0.12f);  // the hand never jumps
        last = near;
    }
    // A light for somebody: the lighter is at the other's smoke before that one burns.
    const MotionTake gives = take("PairGiveLight");
    const MotionTake given = take("PairGiveLightB");
    CHECK(holds::holdFrom(tools.text(("motionTools." + gives.tool + ".hold").c_str())) != holds::Hold::None);
    CHECK(gives.lightsNear(given.litFrom) == doctest::Approx(1.0f));
    CHECK(gives.lightsNear(gives.seconds) == doctest::Approx(0.0f));
    CHECK(given.lightsNear(given.litFrom) == doctest::Approx(0.0f));
    CHECK(given.draws.front().from <= given.litFrom);
    for (const MotionTake& t : book.takes) {
        if (!t.other.empty()) {
            CHECK_MESSAGE(holds::holdFrom(tools.text(("motionTools." + t.other + ".hold").c_str())) != holds::Hold::None, t.name);
            CHECK_MESSAGE(t.otherHeld.to <= t.seconds, t.name);
        }
        CHECK_MESSAGE(t.held.to <= t.seconds, t.name);
    }
    for (const char* tool : {"Pipe", "Bottle", "Lighter"}) {
        const std::string looks = std::string("motionTools.") + tool + ".looks";
        CHECK(tools.count(looks.c_str()) > 1);
        for (size_t i = 0; i < tools.count(looks.c_str()); ++i) {
            CHECK(holds::holdFrom(tools.text(("motionTools." + tools.textAt(looks.c_str(), i) + ".hold").c_str())) != holds::Hold::None);
        }
    }
}
