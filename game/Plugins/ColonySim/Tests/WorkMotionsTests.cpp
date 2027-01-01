#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Recreation.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/WorkMotions.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Everyday motions from motion capture (docs/design/mocap-clips.md "In the game"): which one the snapshot names, where it
// puts the body, and how one follows another without a jump.

#define MOTION_REQUIRE(...)                       \
    do {                                          \
        const bool motionChecked = (__VA_ARGS__); \
        CHECK(motionChecked);                     \
        if (!motionChecked) {                     \
            return;                               \
        }                                         \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> motionDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

const MotionBook& motionTestBook() {
    static const MotionBook book = MotionBook::read(*motionDefs());
    return book;
}

std::unique_ptr<Sim> motionSim(uint64_t seed = 5) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, motionDefs());
}

Entity motionPawn(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.jobs().addWorker(pawn);
    sim.things().registry().emplace_or_replace<PawnLooks>(pawn);  // animals and robots, without looks, play none
    return pawn;
}

// The pawn on the last (working) step of a job, with nothing left to walk.
Job& motionJobOf(Sim& sim, Entity pawn, JobType type, int step = -1) {
    Job& job = sim.things().registry().get<Worker>(pawn).job;
    job = Job{};
    job.type = type;
    job.step = static_cast<uint8_t>(step >= 0 ? step : jobStepCount(type) - 1);
    return job;
}

const MotionView* motionOf(const Snapshot& snap, Entity e) {
    for (const ThingView& v : snap.things) {
        if (v.id == e) {
            return v.motion >= 0 ? &snap.motions[static_cast<size_t>(v.motion)] : nullptr;
        }
    }
    return nullptr;
}

std::string motionName(const MotionView* m) {
    return m != nullptr && m->def.valid() ? motionDefs()->get(m->def).defName() : std::string();
}

const WorkMotion* motionNamed(const char* name) {
    return motionTestBook().find(motionDefs()->idOf("Motions", name));
}

}  // namespace

TEST_CASE("Everyday motions: every motion in the defs is read, with its clips") {
    const MotionBook& book = motionTestBook();
    // All but those whose clip is still to be filmed: its take is listed with 0 seconds.
    const auto isFilmed = [](const std::string& clip) {
        const Def* take = motionDefs()->find("MotionTakes", clip);
        return take == nullptr || take->number("seconds", 0.0) > 0.0;
    };
    size_t filmed = 0;
    for (const DefId id : motionDefs()->idsOfKind("Motions")) {
        filmed += isFilmed(motionDefs()->get(id).text("clip")) ? 1 : 0;
    }
    CHECK(book.motions.size() == filmed);
    for (const WorkMotion& m : book.motions) {
        CAPTURE(m.name);
        const Def& def = motionDefs()->get(m.def);
        CHECK((m.main >= 0) == def.has("clip"));
        CHECK((m.enter >= 0) == (def.has("enter") && isFilmed(def.text("enter"))));
        CHECK((m.exit >= 0) == (def.has("exit") && isFilmed(def.text("exit"))));
        CHECK((m.partner >= 0) == def.has("partner"));
        CHECK(m.jobs.size() == def.count("jobs"));
        size_t variants = 0;
        for (size_t i = 0; i < def.count("variants"); ++i) {
            const Def* other = motionDefs()->find("Motions", def.textAt("variants", i));
            variants += other != nullptr && isFilmed(other->text("clip")) ? 1 : 0;
        }
        CHECK(m.variants.size() == variants);
        if (m.main >= 0) {
            CHECK(m.from < book.takes[static_cast<size_t>(m.main)].seconds);
        }
    }
}

TEST_CASE("Everyday motions: a cook stands up to its stove and faces it") {
    auto sim = motionSim();
    const Entity stove = sim->things().spawn("FueledStove", CellPos{20, 20, 0});
    const Entity pawn = motionPawn(*sim, CellPos{21, 22, 0});
    Snapshot snap;
    Job& job = motionJobOf(*sim, pawn, JobType::DoBill, 4);
    job.site = stove;
    sim->writeSnapshot(snap);
    const MotionView* m = motionOf(snap, pawn);
    MOTION_REQUIRE(m != nullptr);
    CHECK(motionName(m) == "Cook");
    CHECK(m->placed);
    // The stove covers y 20 to 21; the pawn stands at (21.5, 22.5), looking down -y and a little nearer.
    CHECK(m->faceX == doctest::Approx(0.0f));
    CHECK(m->faceY == doctest::Approx(-1.0f));
    CHECK(m->y < 22.5f);
    CHECK(m->y > 22.5f - 0.3f);

    job.step = 0;  // still fetching
    sim->writeSnapshot(snap);
    CHECK(motionOf(snap, pawn) == nullptr);
}

TEST_CASE("Everyday motions: a diner sits on its chair the way the chair looks, a stool the way of the table") {
    for (const Rot4 rot : {Rot4::North, Rot4::East, Rot4::South, Rot4::West}) {
        auto sim = motionSim();
        const Entity chair = sim->things().spawn("DiningChair", CellPos{20, 20, 0}, 1, rot);
        const Entity pawn = motionPawn(*sim, CellPos{20, 20, 0});
        motionJobOf(*sim, pawn, JobType::Ingest).chair = chair;
        Snapshot snap;
        sim->writeSnapshot(snap);
        const MotionView* m = motionOf(snap, pawn);
        MOTION_REQUIRE(m != nullptr);
        CHECK(motionName(m) == "EatSeated");
        CHECK(m->seatM == doctest::Approx(0.48f));
        CHECK(m->x == doctest::Approx(20.5f));
        CHECK(m->y == doctest::Approx(20.5f));
        const float wantX[] = {0.0f, -1.0f, 0.0f, 1.0f};
        const float wantY[] = {1.0f, 0.0f, -1.0f, 0.0f};
        CHECK(m->faceX == doctest::Approx(wantX[static_cast<int>(rot)]));
        CHECK(m->faceY == doctest::Approx(wantY[static_cast<int>(rot)]));
    }
    auto sim = motionSim();
    sim->things().spawn("Stool", CellPos{20, 20, 0});
    sim->things().spawn("Table2x2", CellPos{21, 20, 0});
    const Entity pawn = motionPawn(*sim, CellPos{20, 20, 0});
    motionJobOf(*sim, pawn, JobType::Ingest);
    Snapshot snap;
    sim->writeSnapshot(snap);
    const MotionView* m = motionOf(snap, pawn);
    MOTION_REQUIRE(m != nullptr);
    CHECK(m->faceX == doctest::Approx(1.0f));
    CHECK(m->faceY == doctest::Approx(0.0f));

    const Entity other = motionPawn(*sim, CellPos{30, 30, 0});
    motionJobOf(*sim, other, JobType::Ingest);
    sim->writeSnapshot(snap);
    CHECK(motionName(motionOf(snap, other)) == "EatOnFeet");
}

TEST_CASE("Everyday motions: a sleeper lies along its bed, head on the pillow, and only climbs in where there is room") {
    auto sim = motionSim();
    const Entity bed = sim->things().spawn("Bed", CellPos{20, 20, 0});
    const Entity pawn = motionPawn(*sim, CellPos{20, 20, 0});
    sim->things().registry().get_or_emplace<Bed>(bed).owners.push_back(pawn);
    motionJobOf(*sim, pawn, JobType::LayDown, kLayDownLieStep).thing = bed;
    Snapshot snap;
    sim->writeSnapshot(snap);
    const MotionView* m = motionOf(snap, pawn);
    MOTION_REQUIRE(m != nullptr);
    CHECK(motionName(m) == "GoToBed");
    CHECK(m->x == doctest::Approx(20.5f));
    CHECK(m->y == doctest::Approx(21.0f));
    CHECK(m->faceY == doctest::Approx(-1.0f));  // the feet to the foot end, the head at the back (+y)

    // Not alone, or not asleep yet: it lies there all the same, and never stands in its bed.
    (void)sim->things().registry().get_or_emplace<Social>(pawn);
    sim->things().registry().emplace<Lovin>(pawn);
    sim->writeSnapshot(snap);
    CHECK(snap.find(pawn)->lovin);
    CHECK(motionName(motionOf(snap, pawn)) == "GoToBed");
    sim->things().registry().remove<Lovin>(pawn);

    // Facing -y, its right is +... the side it comes from: something standing there leaves no room.
    for (int y = 20; y < 22; ++y) {
        sim->things().spawn("Wall", CellPos{19, y, 0});
        sim->things().spawn("Wall", CellPos{21, y, 0});
    }
    sim->writeSnapshot(snap);
    CHECK(motionName(motionOf(snap, pawn)) == "InBed");

    motionJobOf(*sim, pawn, JobType::LayDown, kLayDownLieStep + 1).thing = bed;
    sim->writeSnapshot(snap);
    CHECK(motionName(motionOf(snap, pawn)) == "StayInBed");  // no room to get up with a clip
}

TEST_CASE("Everyday motions: two who talk stand face to face about the middle between them") {
    auto sim = motionSim();
    const Entity a = motionPawn(*sim, CellPos{20, 20, 0});
    const Entity b = motionPawn(*sim, CellPos{21, 20, 0});
    entt::registry& reg = sim->things().registry();
    const DefId chat = motionDefs()->idOf("Interactions", "Chitchat");
    const int64_t until = sim->time().seconds + 60;
    reg.emplace_or_replace<Talking>(a, Talking{chat, b, until, true, true});
    reg.emplace_or_replace<Talking>(b, Talking{chat, a, until, false, true});
    motionJobOf(*sim, a, JobType::Wait, 0);
    motionJobOf(*sim, b, JobType::Wait, 0);
    Snapshot snap;
    sim->writeSnapshot(snap);
    const MotionView* ma = motionOf(snap, a);
    const MotionView* mb = motionOf(snap, b);
    MOTION_REQUIRE(ma != nullptr && mb != nullptr);
    CHECK(motionName(ma) == "Chat");
    CHECK(motionName(mb) == "Chat");
    CHECK(ma->side == static_cast<uint8_t>(MotionSide::Lead));
    CHECK(mb->side == static_cast<uint8_t>(MotionSide::Partner));
    CHECK(ma->sync == doctest::Approx(2.0f));  // 60 of the 120 game seconds, 30 a real second
    CHECK(ma->sync == mb->sync);
    CHECK((ma->x + mb->x) * 0.5f == doctest::Approx(21.0f));
    CHECK(std::fabs(ma->x - 20.5f) < 0.3f);
    CHECK(ma->faceX > 0.7f);
    CHECK(mb->faceX < -0.6f);

    // One of them at its work: it goes on working, and nobody plays half a pair.
    motionJobOf(*sim, b, JobType::Research).cell = CellPos{22, 20, 0};
    sim->writeSnapshot(snap);
    CHECK(motionName(motionOf(snap, a)) != "Chat");
    CHECK(motionName(motionOf(snap, b)) != "Chat");
}

TEST_CASE("Everyday motions: nobody hurt, called up or on the move plays one") {
    auto sim = motionSim();
    const Entity pawn = motionPawn(*sim, CellPos{20, 20, 0});
    motionJobOf(*sim, pawn, JobType::Ingest);
    Snapshot snap;
    sim->writeSnapshot(snap);
    CHECK(motionOf(snap, pawn) != nullptr);
    entt::registry& reg = sim->things().registry();
    reg.get<Mover>(pawn).vx = 0.02f;
    sim->writeSnapshot(snap);
    CHECK(motionOf(snap, pawn) == nullptr);
    reg.get<Mover>(pawn).vx = 0.0f;
    reg.get<Health>(pawn).downed = true;
    sim->writeSnapshot(snap);
    CHECK(motionOf(snap, pawn) == nullptr);
}

TEST_CASE("Everyday motions: the player's own body is never moved or turned") {
    auto sim = motionSim();
    const Entity stove = sim->things().spawn("FueledStove", CellPos{20, 20, 0});
    const Entity pawn = motionPawn(*sim, CellPos{21, 22, 0});
    motionJobOf(*sim, pawn, JobType::DoBill, 4).site = stove;
    sim->things().registry().emplace<PlayerControl>(pawn);
    Snapshot snap;
    sim->writeSnapshot(snap);
    const MotionView* m = motionOf(snap, pawn);
    if (m != nullptr) {
        CHECK_FALSE(m->placed);
    }
}

TEST_CASE("Everyday motions: a pair is placed the measured distance apart, or not at all") {
    const WorkMotion* chat = motionNamed("Chat");
    MOTION_REQUIRE(chat != nullptr);
    const PairPlace near = placePair(*chat, 10.0f, 10.0f, 10.0f, 11.5f, 1.0f, 0.75f);
    MOTION_REQUIRE(near.ok);
    CHECK(near.partnerY - near.leadY == doctest::Approx(chat->apart));
    CHECK(near.leadY + near.partnerY == doctest::Approx(21.5f));
    // Facing +y, the body's right is -x (the map's y runs to the right of its x).
    CHECK(near.leadFaceX == doctest::Approx(-std::sin(chat->leadTurn * 3.14159265f / 180.0f)));
    CHECK_FALSE(placePair(*chat, 10.0f, 10.0f, 10.0f, 14.0f, 1.0f, 0.75f).ok);
}

TEST_CASE("Everyday motions: sitting down, eating over and over, then up again, never a gap") {
    const MotionBook& book = motionTestBook();
    const WorkMotion* eat = motionNamed("EatSeated");
    MOTION_REQUIRE(eat != nullptr && eat->enter >= 0 && eat->exit >= 0);
    MotionTrack track;
    track.step(book, nullptr, MotionSide::Solo, 0.033f, false);  // seen walking up
    MotionTrack::Frame f = track.step(book, eat, MotionSide::Solo, 0.033f, false);
    CHECK(f.part == MotionTrack::Part::Enter);
    CHECK(f.take == eat->enter);
    int starts = 0;
    uint32_t serial = f.serial;
    float last = 0.0f;
    for (int i = 0; i < 600; ++i) {
        f = track.step(book, eat, MotionSide::Solo, 0.033f, false);
        MOTION_REQUIRE(f.take >= 0);
        CHECK(f.time <= book.takes[static_cast<size_t>(f.take)].seconds);
        if (f.serial != serial) {
            ++starts;
            serial = f.serial;
        }
        last = f.time;
    }
    CHECK(starts == 1);  // the loop repeats without starting afresh
    CHECK(f.part == MotionTrack::Part::Main);
    CHECK(last >= 0.0f);
    f = track.step(book, nullptr, MotionSide::Solo, 0.033f, false);
    CHECK(f.part == MotionTrack::Part::Exit);
    for (int i = 0; i < 60; ++i) {
        f = track.step(book, nullptr, MotionSide::Solo, 0.033f, false);
    }
    CHECK(f.take == -1);

    // Hurt in the middle of a meal: out of it at once, no getting up played.
    track.step(book, eat, MotionSide::Solo, 0.033f, false);
    f = track.step(book, eat, MotionSide::Solo, 0.033f, true);
    CHECK(f.take == -1);
    CHECK(f.fade > 0.0f);

    // First drawn at its meal (it walked into view): simply at it.
    MotionTrack fresh;
    f = fresh.step(book, eat, MotionSide::Solo, 0.033f, false);
    CHECK(f.part == MotionTrack::Part::Main);
}

TEST_CASE("Everyday motions: getting up is played once and held; paused, nothing moves; a pair keeps one clock") {
    const MotionBook& book = motionTestBook();
    const WorkMotion* up = motionNamed("GetUp");
    MOTION_REQUIRE(up != nullptr);
    MotionTrack track;
    track.step(book, nullptr, MotionSide::Solo, 0.033f, false);
    MotionTrack::Frame f = track.step(book, up, MotionSide::Solo, 0.033f, false);
    const uint32_t serial = f.serial;
    for (int i = 0; i < 400; ++i) {
        f = track.step(book, up, MotionSide::Solo, 0.033f, false);
    }
    CHECK(f.serial == serial);
    CHECK(f.time == doctest::Approx(book.takes[static_cast<size_t>(up->main)].seconds));
    const float held = f.time;
    CHECK(track.step(book, up, MotionSide::Solo, 0.0f, false).time == held);

    const WorkMotion* chat = motionNamed("Chat");
    MOTION_REQUIRE(chat != nullptr);
    MotionTrack a;
    MotionTrack b;
    for (int i = 0; i < 30; ++i) {
        const float sync = static_cast<float>(i) * 0.1f;
        const MotionTrack::Frame fa = a.step(book, chat, MotionSide::Lead, 0.02f, false, sync);
        const MotionTrack::Frame fb = b.step(book, chat, MotionSide::Partner, 0.05f, false, sync);
        CHECK(fa.take == chat->main);
        CHECK(fb.take == chat->partner);
        if (i > 0) {
            CHECK(fa.time == doctest::Approx(fb.time));
        }
    }
}

TEST_CASE("Everyday motions: a broom's head comes down on the floor, within reason") {
    float x = 0.5f;
    float y = 0.0f;
    float z = -0.866f;
    tipToolToFloor(x, y, z, 1.3f, 1.5f, 12.0f);
    CHECK(1.3f + z * 1.5f == doctest::Approx(0.0f).epsilon(0.02));
    CHECK(x * x + y * y + z * z == doctest::Approx(1.0f));
    x = 1.0f;
    y = 0.0f;
    z = 0.0f;
    tipToolToFloor(x, y, z, 1.3f, 1.5f, 12.0f);
    CHECK(z == doctest::Approx(-std::sin(12.0f * 3.14159265f / 180.0f)));
}

TEST_CASE("Getting up: a rested sleeper sits up and stands before it leaves its bed, at once from the ground") {
    auto sim = motionSim();
    const Entity bed = sim->things().spawn("Bed", CellPos{20, 20, 0});
    entt::registry& reg = sim->things().registry();
    for (const bool inBed : {true, false}) {
        const Entity pawn = motionPawn(*sim, inBed ? CellPos{20, 20, 0} : CellPos{40, 40, 0});
        for (int h = 0; h < 24; ++h) {
            sim->submit(SetScheduleCommand{pawn, h, ScheduleKind::Work});
        }
        sim->step();
        Needs& needs = reg.get_or_emplace<Needs>(pawn);
        needs.food = 1.0f;
        needs.rest = 1.0f;
        Job& job = motionJobOf(*sim, pawn, JobType::LayDown, kLayDownLieStep);
        job.thing = inBed ? bed : kNoEntity;
        job.cell = inBed ? CellPos{20, 20, 0} : CellPos{40, 40, 0};
        if (inBed) {
            reg.get_or_emplace<Bed>(bed).owners.push_back(pawn);
        }
        job.until = 1;
        int rising = 0;
        int woke = 0;
        for (int i = 0; i < 400; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                woke += e.type == EventType::PawnWokeUp && e.thing == pawn ? 1 : 0;
            }
            rising += jobIsRising(reg.get<Worker>(pawn).job) ? 1 : 0;
        }
        CHECK(woke == 1);
        if (inBed) {
            CHECK(rising >= 140);
            CHECK(rising <= 160);
        } else {
            CHECK(rising <= 1);
        }
        CHECK(reg.get<Health>(pawn).rest == RestKind::Ground);
    }
}

TEST_CASE("Getting up: an alarm or a fire at home gets a sleeper out of bed at once, half up or not") {
    auto sim = motionSim();
    const Entity bed = sim->things().spawn("Bed", CellPos{20, 20, 0});
    entt::registry& reg = sim->things().registry();
    const Entity pawn = motionPawn(*sim, CellPos{20, 20, 0});
    sim->step();
    reg.get_or_emplace<Bed>(bed).owners.push_back(pawn);
    const auto startRising = [&] {
        Needs& needs = reg.get_or_emplace<Needs>(pawn);
        needs.food = 1.0f;
        needs.rest = 1.0f;
        Job& job = motionJobOf(*sim, pawn, JobType::LayDown, kLayDownLieStep + 1);
        job.thing = bed;
        job.cell = CellPos{20, 20, 0};
        job.until = 1;
    };
    startRising();
    sim->stepMany(20);
    CHECK(jobIsRising(reg.get<Worker>(pawn).job));
    sim->submit(SoundAlarmCommand{true});
    sim->stepMany(3);
    CHECK(sim->raids().state().alarm);
    CHECK_FALSE(jobIsRising(reg.get<Worker>(pawn).job));

    // The same for whoever isn't called up (a medic, one who ignores alarms): the job itself asks.
    auto calm = motionSim();
    const Entity cot = calm->things().spawn("Bed", CellPos{20, 20, 0});
    const Entity medic = motionPawn(*calm, CellPos{20, 20, 0});
    calm->step();
    entt::registry& own = calm->things().registry();
    own.get_or_emplace<Bed>(cot).owners.push_back(medic);
    own.get_or_emplace<Needs>(medic).food = 1.0f;
    bool trouble = false;
    calm->jobs().setEmergency([&trouble] { return trouble; });
    Job& job = motionJobOf(*calm, medic, JobType::LayDown, kLayDownLieStep + 1);
    job.thing = cot;
    job.cell = CellPos{20, 20, 0};
    job.until = 1;
    calm->stepMany(20);
    CHECK(jobIsRising(own.get<Worker>(medic).job));
    trouble = true;
    calm->stepMany(2);
    CHECK_FALSE(jobIsRising(own.get<Worker>(medic).job));

    // A fire at home, far from the bed: nobody stretches first. One out in the wild doesn't hurry anyone.
    for (const bool atHome : {false, true}) {
        auto night = motionSim();
        const Entity bunk = night->things().spawn("Bed", CellPos{20, 20, 0});
        const Entity sleeper = motionPawn(*night, CellPos{20, 20, 0});
        night->step();
        entt::registry& theirs = night->things().registry();
        theirs.get_or_emplace<Bed>(bunk).owners.push_back(sleeper);
        theirs.get_or_emplace<Needs>(sleeper).food = 1.0f;
        night->fire().setHome(CellRect{40, 40, 5, 5, 0}, true);
        CHECK(night->fire().ignite(atHome ? CellPos{42, 42, 0} : CellPos{55, 55, 0}, 1.0f, true));
        Job& up = motionJobOf(*night, sleeper, JobType::LayDown, kLayDownLieStep + 1);
        up.thing = bunk;
        up.cell = CellPos{20, 20, 0};
        up.until = 1;
        night->stepMany(20);
        CHECK(jobIsRising(theirs.get<Worker>(sleeper).job) != atHome);
    }
}

TEST_CASE("Everyday motions: too much to drink sways, bad food comes up now and then, both only while idle") {
    auto sim = motionSim();
    const Entity pawn = motionPawn(*sim, CellPos{20, 20, 0});
    sim->step();
    Snapshot snap;
    motionJobOf(*sim, pawn, JobType::Wait);
    sim->writeSnapshot(snap);
    CHECK(motionOf(snap, pawn) == nullptr);
    const DefId beer = motionDefs()->idOf("Hediffs", "BeerHigh");
    MOTION_REQUIRE(sim->health().setEnvironmentSeverity(pawn, beer, 0.3f));
    sim->writeSnapshot(snap);
    CHECK(motionOf(snap, pawn) == nullptr);  // only tipsy
    sim->health().setEnvironmentSeverity(pawn, beer, 0.5f);
    sim->writeSnapshot(snap);
    CHECK(motionName(motionOf(snap, pawn)) == "Drunk");
    motionJobOf(*sim, pawn, JobType::Ingest);
    sim->writeSnapshot(snap);
    CHECK(motionName(motionOf(snap, pawn)) == "EatOnFeet");

    sim->health().setEnvironmentSeverity(pawn, beer, 0.0f);
    sim->health().setEnvironmentSeverity(pawn, motionDefs()->idOf("Hediffs", "Hangover"), 1.0f);
    int sick = 0;
    for (int i = 0; i < 2700; i += 10) {
        motionJobOf(*sim, pawn, JobType::Wait);
        sim->writeSnapshot(snap);
        sick += motionName(motionOf(snap, pawn)) == "BeingSick" ? 1 : 0;
        sim->stepMany(10);
        sim->health().setEnvironmentSeverity(pawn, motionDefs()->idOf("Hediffs", "Hangover"), 1.0f);
    }
    CHECK(sick >= 24);  // about 9 seconds of a minute and a half
    CHECK(sick <= 30);
}

TEST_CASE("Everyday motions: a body goes up on the back forwards and down backwards, as far as the lift is") {
    const MotionBook& book = motionTestBook();
    const WorkMotion* lift = book.during("carrying");
    MOTION_REQUIRE(lift != nullptr);
    MotionTrack track;
    track.step(book, nullptr, MotionSide::Solo, 0.03f, false);
    CHECK(track.step(book, lift, MotionSide::Solo, 0.03f, false, 0.0f).time == doctest::Approx(lift->from));
    CHECK(track.step(book, lift, MotionSide::Solo, 0.03f, false, 1.0f).time == doctest::Approx(lift->from + 1.0f));
    const float end = book.takes[static_cast<size_t>(lift->main)].seconds;
    CHECK(track.step(book, lift, MotionSide::Solo, 0.03f, false, 99.0f).time == doctest::Approx(end));
    MotionTrack lay;
    lay.step(book, nullptr, MotionSide::Solo, 0.03f, false);
    CHECK(lay.step(book, lift, MotionSide::Solo, 0.03f, false, 99.0f).time == doctest::Approx(end));  // laying starts upright
    CHECK(lay.atMain());
}

TEST_CASE("Everyday motions: two who are together sit close on their couch, facing out from it") {
    for (const Rot4 rot : {Rot4::North, Rot4::East, Rot4::South, Rot4::West}) {
        auto sim = motionSim();
        const Entity couch = sim->things().spawn("Couch", CellPos{20, 20, 0}, 1, rot);
        const CellRect rect = sim->things().registry().get<Footprint>(couch).rect();
        const Entity a = motionPawn(*sim, CellPos{rect.minX, rect.minY, 0});
        const Entity b = motionPawn(*sim, CellPos{rect.minX + rect.sizeX - 1, rect.minY + rect.sizeY - 1, 0});
        for (const Entity e : {a, b}) {
            Job& job = motionJobOf(*sim, e, JobType::Recreate);
            job.activity = motionDefs()->idOf("RecreationActivities", "SocialRelax");
            job.thing = job.chair = couch;
        }
        Snapshot snap;
        sim->writeSnapshot(snap);
        CHECK(motionName(motionOf(snap, a)) == "SitBack");
        sim->things().registry().get_or_emplace<Social>(a).bonds.push_back(Bond{BondKind::Lover, b, 0});
        sim->things().registry().get_or_emplace<Social>(b).bonds.push_back(Bond{BondKind::Lover, a, 0});
        sim->writeSnapshot(snap);
        const MotionView* ma = motionOf(snap, a);
        const MotionView* mb = motionOf(snap, b);
        MOTION_REQUIRE(ma != nullptr && mb != nullptr);
        CHECK(motionName(ma) == "Cuddle");
        CHECK(motionName(mb) == "Cuddle");
        CHECK(ma->sync == mb->sync);
        CHECK(ma->side != mb->side);
        const float wantX[] = {0.0f, -1.0f, 0.0f, 1.0f};
        const float wantY[] = {1.0f, 0.0f, -1.0f, 0.0f};
        for (const MotionView* m : {ma, mb}) {
            CHECK(m->faceX * wantX[static_cast<int>(rot)] + m->faceY * wantY[static_cast<int>(rot)] > 0.9f);
            CHECK(m->seatM == doctest::Approx(0.41f));
        }
        CHECK(std::hypot(ma->x - mb->x, ma->y - mb->y) < 0.8f);
    }
}

TEST_CASE("Everyday motions: a seat keeps its sitter through a talk, with no getting up in between") {
    const MotionBook& book = motionTestBook();
    const WorkMotion* sit = motionNamed("SitBack");
    const WorkMotion* talk = motionNamed("SeatedTalk");
    MOTION_REQUIRE(sit != nullptr && talk != nullptr);
    MotionTrack track;
    track.step(book, sit, MotionSide::Solo, 0.03f, false);
    CHECK(track.atMain());
    CHECK(track.step(book, talk, MotionSide::Solo, 0.03f, false).take == -1);  // the older gestures
    const MotionTrack::Frame back = track.step(book, sit, MotionSide::Solo, 0.03f, false);
    CHECK(back.part == MotionTrack::Part::Main);
    CHECK(back.take == sit->main);
    CHECK(track.step(book, nullptr, MotionSide::Solo, 0.03f, false).part == MotionTrack::Part::Exit);
}

TEST_CASE("Everyday motions: the angler faces the water, the rod in its hands and the float on the surface") {
    auto sim = motionSim();
    for (int y = 10; y < 30; ++y) {
        for (int x = 23; x < 32; ++x) {
            const_cast<Map&>(sim->map()).setTerrain(CellPos{x, y, 0}, Terrain::Water);
        }
    }
    int dx = 0;
    int dy = 0;
    CHECK_FALSE(fishingWay(sim->map(), CellPos{20, 20, 0}, dx, dy));
    MOTION_REQUIRE(fishingWay(sim->map(), CellPos{22, 20, 0}, dx, dy));
    CHECK(dx == 1);
    CHECK(dy == 0);
    CHECK_FALSE(fishingWay(sim->map(), CellPos{25, 20, 0}, dx, dy));  // in the lake
    const Entity pawn = motionPawn(*sim, CellPos{22, 20, 0});
    Job& job = motionJobOf(*sim, pawn, JobType::Recreate);
    job.activity = motionDefs()->idOf("RecreationActivities", "Fishing");
    job.cell = CellPos{22, 20, 0};
    Snapshot snap;
    sim->writeSnapshot(snap);
    const MotionView* m = motionOf(snap, pawn);
    MOTION_REQUIRE(m != nullptr);
    CHECK(motionName(m) == "Fish");
    CHECK(m->faceX == doctest::Approx(1.0f));
    CHECK(std::isfinite(m->seatM));
    for (const ThingView& v : snap.things) {
        if (v.id == pawn) {
            CHECK(v.motionTool);
        }
    }
}

TEST_CASE("Everyday motions: those who hold each other stand nearer, heavy ones further apart, and their hands are told") {
    const WorkMotion* hug = motionNamed("Hug");
    MOTION_REQUIRE(hug != nullptr);
    CHECK(hug->closer > 0.0f);
    int backs = 0;
    for (const pairfit::Touch& t : hug->touches) {
        backs += t.on == pairfit::Spot::UpperBack ? 1 : 0;
        CHECK(t.to > t.from);
    }
    CHECK(backs == 4);
    const PairPlace thin = placePair(*hug, 10.0f, 10.0f, 10.0f, 12.0f, 1.0f, 0.75f);
    const PairPlace heavy = placePair(*hug, 10.0f, 10.0f, 10.0f, 12.0f, 1.0f, 0.75f, 0.036f);
    MOTION_REQUIRE(thin.ok && heavy.ok);
    CHECK(thin.partnerY - thin.leadY == doctest::Approx(hug->apart - hug->closer));
    CHECK(heavy.partnerY - heavy.leadY == doctest::Approx(hug->apart - hug->closer + 0.036f));
    const WorkMotion* tend = motionNamed("TendOnGround");
    MOTION_REQUIRE(tend != nullptr);
    CHECK_FALSE(tend->touches.empty());
}

TEST_CASE("Everyday motions: a chat at a table has the hands on it, elsewhere in the lap; an operation has hands on the patient") {
    const MotionBook& book = motionTestBook();
    MotionAsk ask;
    ask.job = JobType::Recreate;
    ask.working = true;
    ask.seated = true;
    ask.activity = motionDefs()->idOf("RecreationActivities", "TalkAtTable");
    const WorkMotion* table = book.solo(ask);
    MOTION_REQUIRE(table != nullptr);
    CHECK(table->name == "SitAtTable");
    CHECK(book.takes[static_cast<size_t>(table->main)].name == "SeatedIdle");
    ask.activity = motionDefs()->idOf("RecreationActivities", "SocialRelax");
    const WorkMotion* chair = book.solo(ask);
    MOTION_REQUIRE(chair != nullptr);
    CHECK(chair->name == "SitBack");
    const WorkMotion* surgery = motionNamed("TendInBed");
    MOTION_REQUIRE(surgery != nullptr);
    CHECK(surgery->touches.size() == 2);
}

TEST_CASE("Everyday motions: on the massage table they lie down once, turn over onto the front, and turn back to get up") {
    const MotionBook& book = motionTestBook();
    const WorkMotion* waits = book.find(motionDefs()->idOf("Motions", "LieAndWait"));
    const WorkMotion* rub = book.find(motionDefs()->idOf("Motions", "BackRubTable"));
    CHECK(waits != nullptr);
    CHECK(rub != nullptr);
    if (waits == nullptr || rub == nullptr) {
        return;
    }
    MotionTrack track;
    track.step(book, nullptr, MotionSide::Solo, 0.1f, false);
    track.step(book, waits, MotionSide::Solo, 0.1f, false);
    MotionTrack::Frame f = track.step(book, waits, MotionSide::Solo, 1.0f, false);
    CHECK(f.part == MotionTrack::Part::Enter);
    const uint32_t down = f.serial;
    f = track.step(book, rub, MotionSide::Partner, 0.1f, false, 0.0f);  // the other begins while they are still lying down
    CHECK(f.part == MotionTrack::Part::Enter);
    CHECK(f.serial == down);
    for (int i = 0; i < 100 && f.part == MotionTrack::Part::Enter; ++i) {
        f = track.step(book, rub, MotionSide::Partner, 0.1f, false, 0.1f * static_cast<float>(i));
    }
    CHECK(f.part == MotionTrack::Part::Main);
    CHECK(f.take == rub->partner);
    CHECK(f.fade == doctest::Approx(1.2f));
    f = track.step(book, nullptr, MotionSide::Solo, 0.1f, false);
    CHECK(f.part == MotionTrack::Part::Exit);
    CHECK(f.fade == doctest::Approx(1.2f));
    // The one who gives it stands, and lies down for nothing.
    MotionTrack gives;
    gives.step(book, nullptr, MotionSide::Solo, 0.1f, false);
    CHECK(gives.step(book, rub, MotionSide::Lead, 0.1f, false, 0.0f).part == MotionTrack::Part::Main);
    CHECK(gives.anchor() == MotionAnchor::Feet);
}
