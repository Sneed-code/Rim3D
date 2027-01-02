#include "ColonySim/BodyLife.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Filth.h"
#include "ColonySim/Grime.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Social.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// docs/design/looks-between-people.md: who looks at whom, for how long, and what the face makes of it.

namespace {

std::shared_ptr<const DefDatabase> glanceDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct GlanceField {
    std::unique_ptr<Sim> sim;
    Snapshot snap;
    std::vector<BodyLifeBody> bodies;
    BodyLife life;

    explicit GlanceField(int size = 64) : life(BodyLifeRules::read(*glanceDefs())) {
        SimSettings settings;
        settings.seed = 5;
        settings.mapSize = size;
        settings.flatMap = true;
        settings.startSecond = 12 * 3600;
        sim = std::make_unique<Sim>(settings, glanceDefs());
        sim->weather().force("Clear", 48.0);
    }
    size_t add(float x, float y, float yawDegrees = 0.0f) {
        BodyLifeBody b;
        b.id = sim->things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
        b.x = x;
        b.y = y;
        b.yaw = yawDegrees * 3.14159265f / 180.0f;
        sim->writeSnapshot(snap);
        const ThingView* view = snap.find(b.id);
        CHECK(view != nullptr);
        b.z = view != nullptr ? view->z : 0.0f;
        bodies.push_back(b);
        return bodies.size() - 1;
    }
    // The player, standing there and looking at `at`.
    size_t addPlayer(float x, float y, size_t at) {
        const size_t i = add(x, y);
        bodies[i].mine = true;
        bodies[i].hasView = true;
        face(i, at);
        return i;
    }
    void face(size_t i, size_t at) { bodies[i].yaw = bodies[i].viewYaw = std::atan2(bodies[at].y - bodies[i].y, bodies[at].x - bodies[i].x); }
    void know(size_t who, size_t other, float opinion) {
        sim->things().registry().emplace_or_replace<Social>(bodies[who].id);
        sim->social().remember(bodies[who].id, bodies[other].id, "test", opinion, 5.0f);
    }
    ThingView& view(size_t i) { return *const_cast<ThingView*>(snap.find(bodies[i].id)); }
    const BodyLifePose& pose(size_t i) { return *life.poseOf(bodies[i].id); }
    LookWhy why(size_t i) { return life.whyOf(bodies[i].id); }
    float feel(size_t i, LookFeel f) { return pose(i).feel[static_cast<size_t>(f)]; }
    bool at(size_t i, size_t other) { return life.lookingAt(bodies[i].id) == bodies[other].id; }
    void frame(float fps = 60.0f) {
        for (BodyLifeBody& b : bodies) {
            b.x += b.vx / fps;
            b.y += b.vy / fps;
        }
        life.update(*sim, snap, bodies, 1.0f / fps);
    }
    void run(float seconds, float fps = 60.0f) {
        for (int i = 0; i < static_cast<int>(seconds * fps); ++i) frame(fps);
    }
};

// A walker goes by `far` metres away from one who stands facing +x. How long it was looked at, and how far the head came round.
struct GlancePass {
    float seconds = 0.0f;
    float head = 0.0f;
    bool eyesFirst = true;
};
GlancePass glancePass(float far, bool busy, int seed) {
    GlanceField f;
    for (int i = 0; i < seed; ++i) f.add(2.5f + static_cast<float>(i) * 0.1f, 2.5f);  // other ids, other dice
    f.bodies.clear();
    const size_t me = f.add(20.5f, 20.5f);
    const size_t walker = f.add(20.5f + far, 15.5f);
    f.bodies[walker].vy = 1.4f;
    f.view(me).atWork = busy;
    GlancePass out;
    float began = 0.0f;
    float was = 0.0f;  // a glance just before may have left the head turned
    for (int i = 0; i < 60 * 8; ++i) {
        f.frame();
        if (f.why(me) != LookWhy::Passer || !f.at(me, walker)) {
            was = f.pose(me).headYaw;
            continue;
        }
        out.seconds += 1.0f / 60.0f;
        began += 1.0f / 60.0f;
        out.head = std::max(out.head, std::fabs(f.pose(me).headYaw));
        if (began > 0.07f && began < 0.12f && std::fabs(f.pose(me).headYaw - was) > std::fabs(f.pose(me).eyeYaw)) out.eyesFirst = false;
    }
    return out;
}

}  // namespace

TEST_CASE("Looks: most people look at a passer-by for about a second, busy ones hardly ever") {
    int looked = 0;
    int busy = 0;
    float seconds = 0.0f;
    float nearHead = 0.0f;
    float farHead = 0.0f;
    int farLooked = 0;
    int headFirst = 0;  // now and then the head is still on its way back from a glance
    constexpr int kTries = 24;
    for (int i = 0; i < kTries; ++i) {
        const GlancePass pass = glancePass(2.2f, false, i);
        if (pass.seconds > 0.0f) {
            ++looked;
            seconds += pass.seconds;
            nearHead += pass.head;
            CHECK(pass.seconds > 0.3f);
            CHECK(pass.seconds < 2.0f);
            if (!pass.eyesFirst) ++headFirst;
        }
        if (glancePass(2.2f, true, i).seconds > 0.0f) ++busy;
        const GlancePass off = glancePass(5.4f, false, i);
        if (off.seconds > 0.0f) {
            ++farLooked;
            farHead += off.head;
        }
    }
    MESSAGE("looked " << looked << " of " << kTries << ", mean " << seconds / static_cast<float>(std::max(looked, 1)) << " s; busy " << busy << "; head near " << nearHead / static_cast<float>(std::max(looked, 1)) << ", far "
                      << farHead / static_cast<float>(std::max(farLooked, 1)));
    CHECK(looked > kTries / 2);
    CHECK(looked < kTries);
    CHECK(busy < kTries / 3);
    CHECK(farLooked > 0);
    CHECK(headFirst <= 2);
    CHECK(nearHead / static_cast<float>(std::max(looked, 1)) > 1.3f * farHead / static_cast<float>(std::max(farLooked, 1)));
}

TEST_CASE("Looks: stood by and watched, it looks back, turns its head after you, and tires of it") {
    GlanceField f;
    const size_t me = f.add(20.5f, 20.5f);
    const size_t you = f.addPlayer(22.3f, 20.5f, me);
    f.view(you).faction = 7;  // a stranger to it
    f.view(you).visitor = true;
    float noticed = -1.0f;
    for (int i = 0; i < 60 * 4 && noticed < 0.0f; ++i) {
        f.frame();
        if (f.why(me) == LookWhy::Watcher) noticed = static_cast<float>(i) / 60.0f;
    }
    CHECK(noticed > 0.3f);
    CHECK(noticed < 3.0f);
    // You walk slowly round it, still looking: the head comes along.
    f.run(0.6f);
    CHECK(std::fabs(f.pose(me).headYaw) < 15.0f);
    for (int i = 0; i < 60; ++i) {
        const float angle = 0.9f * static_cast<float>(i) / 60.0f;
        f.bodies[you].x = 20.5f + 1.8f * std::cos(angle);
        f.bodies[you].y = 20.5f + 1.8f * std::sin(angle);
        f.face(you, me);
        f.frame();
    }
    CHECK(f.why(me) == LookWhy::Watcher);
    CHECK(f.pose(me).headYaw > 10.0f);  // in its own time
    f.run(0.7f);
    CHECK(f.pose(me).headYaw > 20.0f);
    CHECK(f.feel(me, LookFeel::Uneasy) < 0.1f);
    // In the first quarter of a minute it mostly looks back; by then it is uneasy; in the end it has had enough.
    int early = 0;
    float uneasy = 0.0f;
    for (int i = 0; i < 60 * 15; ++i) {
        f.frame();
        early += f.why(me) == LookWhy::Watcher ? 1 : 0;
        uneasy = std::max(uneasy, f.feel(me, LookFeel::Uneasy));
    }
    CHECK(early > 60 * 5);
    CHECK(early < 60 * 14);
    CHECK(uneasy > 0.3f);
    f.run(25.0f);
    int late = 0;
    for (int i = 0; i < 60 * 15; ++i) {
        f.frame();
        late += f.why(me) == LookWhy::Watcher ? 1 : 0;
    }
    CHECK(late < early);
    // You turn away: so does it.
    f.bodies[you].viewYaw += 2.5f;
    f.run(2.0f);
    CHECK(f.why(me) != LookWhy::Watcher);
}

TEST_CASE("Looks: at work it only looks up now and then; fighting, sneaking or behind a wall it doesn't at all") {
    const auto share = [](auto&& change, bool wall) {
        GlanceField f;
        if (wall) {
            for (int y = 18; y < 24; ++y) CHECK(f.sim->things().spawn("Wall", CellPos{21, y, 0}) != kNoEntity);
        }
        const size_t me = f.add(20.5f, 20.5f);
        const size_t you = f.addPlayer(22.9f, 20.5f, me);
        change(f.view(me));
        int looks = 0;
        for (int i = 0; i < 60 * 20; ++i) {
            f.frame();
            looks += f.at(me, you) ? 1 : 0;
        }
        return static_cast<float>(looks) / (60.0f * 20.0f);
    };
    const float idle = share([](ThingView&) {}, false);
    const float work = share([](ThingView& v) { v.atWork = true; }, false);
    CHECK(idle > 0.4f);
    CHECK(work > 0.0f);
    CHECK(work < 0.5f * idle);
    CHECK(share([](ThingView& v) { v.fighting = true; }, false) == 0.0f);
    CHECK(share([](ThingView& v) { v.stance = Stance::Crouching; }, false) == 0.0f);
    CHECK(share([](ThingView&) {}, true) == 0.0f);
}

TEST_CASE("Looks: the face goes by who the other is and how they look") {
    const auto face = [](auto&& change, LookFeel want) {
        GlanceField f;
        const size_t me = f.add(20.5f, 20.5f);
        const size_t you = f.addPlayer(22.3f, 20.5f, me);
        change(f, me, you);
        float most = 0.0f;
        float other = 0.0f;
        for (int i = 0; i < 60 * 5; ++i) {
            f.frame();
            most = std::max(most, f.feel(me, want));
            for (int k = 0; k < kLookFeels; ++k) {
                if (k != static_cast<int>(want)) other = std::max(other, f.pose(me).feel[k]);
            }
        }
        MESSAGE(std::string(lookFeelName(want)) << ": " << most << ", any other " << other);
        CHECK(most > 0.12f);
        CHECK(most > other);
        // Gone soon after.
        f.bodies[you].viewYaw += 2.5f;
        f.bodies[you].x += 20.0f;
        f.run(6.0f);
        CHECK(f.feel(me, want) < 0.05f);
    };
    face([](GlanceField& f, size_t me, size_t you) { f.know(me, you, 50.0f); }, LookFeel::Warm);
    face([](GlanceField& f, size_t me, size_t you) { f.know(me, you, -60.0f); }, LookFeel::Dislike);
    face([](GlanceField& f, size_t, size_t you) { f.view(you).faction = 7; }, LookFeel::Curious);
    face([](GlanceField& f, size_t, size_t you) { f.sim->grime().set(f.bodies[you].id, 0.0f, 0.0f, 0.9f, 0, 0); }, LookFeel::Disgust);
    face([](GlanceField& f, size_t, size_t you) { f.view(you).bloodLoss = 0.4f; }, LookFeel::Concern);
    face([](GlanceField& f, size_t, size_t you) { f.view(you).onFire = true; }, LookFeel::Afraid);
}

TEST_CASE("Looks: a scene says what a face feels") {
    GlanceField f;
    const size_t me = f.add(20.5f, 20.5f);
    f.life.feelsNow(f.bodies[me].id, LookFeel::Concern, 0.6f);
    f.run(1.5f);
    CHECK(f.feel(me, LookFeel::Concern) == doctest::Approx(0.6f).epsilon(0.03));
    CHECK(f.life.feelOf(f.bodies[me].id) == LookFeel::Concern);
    f.life.feelsNow(f.bodies[me].id, LookFeel::Count, 0.0f);
    f.run(5.0f);
    CHECK(f.life.feelOf(f.bodies[me].id) == LookFeel::Count);
}

TEST_CASE("Looks: people standing about look at each other now and then, and never stare") {
    GlanceField f;
    for (int i = 0; i < 8; ++i) {
        const float angle = 6.2831853f * static_cast<float>(i) / 8.0f;
        f.add(20.5f + 2.5f * std::cos(angle), 20.5f + 2.5f * std::sin(angle), angle * 180.0f / 3.14159265f + 180.0f);
    }
    int looks = 0;
    float longest = 0.0f;
    std::vector<float> going(8, 0.0f);
    std::vector<Entity> at(8, kNoEntity);
    const int frames = 60 * 90;
    for (int i = 0; i < frames; ++i) {
        f.frame();
        for (size_t k = 0; k < 8; ++k) {
            const Entity now = f.life.lookingAt(f.bodies[k].id);
            if (now != kNoEntity) ++looks;
            going[k] = now != kNoEntity && now == at[k] ? going[k] + 1.0f / 60.0f : 0.0f;
            at[k] = now;
            longest = std::max(longest, going[k]);
        }
    }
    const float share = static_cast<float>(looks) / static_cast<float>(frames * 8);
    MESSAGE("looking at somebody " << share << " of the time, longest " << longest << " s");
    CHECK(share > 0.05f);
    CHECK(share < 0.5f);
    CHECK(longest < 4.0f);
}

TEST_CASE("Looks: no head or eye jumps at any frame rate, and a crowd of 80 costs little") {
    GlanceField f(96);
    for (int i = 0; i < 80; ++i) {
        const size_t k = f.add(20.5f + static_cast<float>(i % 10) * 1.7f, 20.5f + static_cast<float>(i / 10) * 1.7f, static_cast<float>(i * 47 % 360));
        if (i % 3 == 0) f.bodies[k].vx = i % 2 == 0 ? 0.5f : -0.5f;
    }
    f.run(3.0f);
    const auto begin = std::chrono::steady_clock::now();
    f.run(5.0f);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count() / 300.0;
    MESSAGE("80 people: " << ms << " ms a frame");
    for (const float fps : {9.0f, 30.0f, 120.0f}) {
        std::vector<float> head(80);
        for (size_t k = 0; k < 80; ++k) head[k] = f.pose(k).headYaw;
        for (int i = 0; i < static_cast<int>(4.0f * fps); ++i) {
            f.frame(fps);
            for (size_t k = 0; k < 80; ++k) {
                CHECK(std::fabs(f.pose(k).headYaw - head[k]) <= 331.0f / fps);
                head[k] = f.pose(k).headYaw;
                for (const float v : f.pose(k).feel) CHECK((v >= 0.0f && v <= 1.0f));
            }
        }
    }
}

TEST_CASE("Looks: the head goes gently and only part of the way, a little up to the tall and down to the small, and the eyes still get there") {
    struct Look {
        float yaw = 0.0f, pitch = 0.0f;  // where the head comes to rest
        float fastest = 0.0f;            // degrees a second
        float off = 90.0f;               // how near the eyes get to the other's eyes
    };
    const auto look = [](float round, float eyeM, float step, int seed) {
        GlanceField f;
        for (int i = 0; i < seed; ++i) f.add(2.5f + static_cast<float>(i) * 0.1f, 2.5f);
        f.bodies.clear();
        const size_t me = f.add(20.5f, 20.5f);
        const float angle = round / 57.29578f;
        const size_t you = f.addPlayer(20.5f + 1.5f * std::cos(angle), 20.5f + 1.5f * std::sin(angle), me);
        f.bodies[you].eyeM = eyeM;
        f.bodies[you].z += step;
        const float up = std::atan2(f.bodies[you].z + eyeM - f.bodies[me].z - f.bodies[me].eyeM, 1.5f) * 57.29578f;
        Look out;
        int held = 0;
        for (int i = 0; i < 60 * 12; ++i) {
            const bool before = f.life.poseOf(f.bodies[me].id) != nullptr;
            const float yaw = before ? f.pose(me).headYaw : 0.0f;
            const float pitch = before ? f.pose(me).headPitch : 0.0f;
            f.frame();
            const BodyLifePose& p = f.pose(me);
            out.fastest = std::max(out.fastest, std::hypot(p.headYaw - yaw, p.headPitch - pitch) * 60.0f);
            held = f.why(me) == LookWhy::Watcher ? held + 1 : 0;
            if (held > 90) {
                out.yaw = p.headYaw;
                out.pitch = p.headPitch;
                out.off = std::min(out.off, std::hypot(p.headYaw + p.eyeYaw - round, p.headPitch + p.eyePitch - up));
            }
        }
        return out;
    };
    std::vector<float> turns;
    for (int seed = 0; seed < 6; ++seed) {
        const Look level = look(50.0f, 1.62f, 0.0f, seed);
        turns.push_back(level.yaw);
        CHECK(level.yaw > 20.0f);
        CHECK(level.yaw < 40.0f);
        CHECK(std::fabs(level.pitch) < 1.5f);
        CHECK(level.fastest < 110.0f);
        CHECK(level.off < 3.0f);
        const Look tall = look(20.0f, 2.1f, 0.0f, seed);
        CHECK(tall.pitch > 4.0f);
        CHECK(tall.pitch < 10.0f);
        CHECK(tall.off < 3.0f);
        const Look small = look(20.0f, 1.05f, 0.0f, seed);  // or sitting
        CHECK(small.pitch < -5.0f);
        CHECK(small.pitch > -12.0f);
        CHECK(small.off < 3.0f);
        const Look steps = look(0.0f, 1.62f, 1.0f, seed);  // up on a step or a wall
        CHECK(steps.pitch > 8.0f);
        CHECK(steps.pitch < 14.0f);
        const Look side = look(80.0f, 1.62f, 0.0f, seed);
        CHECK(side.yaw < 42.0f);
    }
    const auto [least, most] = std::minmax_element(turns.begin(), turns.end());
    MESSAGE("turned " << *least << " to " << *most << " degrees for somebody 50 round");
    CHECK(*most - *least > 2.0f);  // no two alike
}
