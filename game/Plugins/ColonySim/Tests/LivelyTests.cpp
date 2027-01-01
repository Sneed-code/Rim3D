#include "ColonySim/BodyLife.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Footfall.h"
#include "ColonySim/PlantTouch.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/TalkScene.h"
#include "ColonySim/ThingJolt.h"
#include "ColonySim/Things.h"
#include "ColonySim/Weather.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// docs/design/body-life.md, plant-touch.md, thing-jolt.md, footfall.md: motion that is only drawn.

namespace {

std::shared_ptr<const DefDatabase> livelyDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) MESSAGE(e);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A flat field with people standing about on it.
struct LivelyField {
    std::unique_ptr<Sim> sim;
    Snapshot snap;
    std::vector<BodyLifeBody> bodies;
    BodyLife life;

    LivelyField() : life(BodyLifeRules::read(*livelyDefs())) {
        SimSettings settings;
        settings.seed = 5;
        settings.mapSize = 64;
        settings.flatMap = true;
        settings.startSecond = 12 * 3600;
        sim = std::make_unique<Sim>(settings, livelyDefs());
        sim->weather().force("Clear", 48.0);
    }
    // Facing +x.
    size_t add(float x, float y) {
        BodyLifeBody b;
        b.id = sim->things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
        CHECK(b.id != kNoEntity);
        b.x = x;
        b.y = y;
        sim->writeSnapshot(snap);
        const ThingView* view = snap.find(b.id);
        CHECK(view != nullptr);
        b.z = view->z;
        bodies.push_back(b);
        return bodies.size() - 1;
    }
    ThingView& view(size_t i) { return *const_cast<ThingView*>(snap.find(bodies[i].id)); }
    const BodyLifePose& pose(size_t i) { return *life.poseOf(bodies[i].id); }
    void run(float seconds, float fps = 60.0f) {
        for (float t = 0.0f; t < seconds; t += 1.0f / fps) {
            for (BodyLifeBody& b : bodies) {
                b.x += b.vx / fps;
                b.y += b.vy / fps;
            }
            life.update(*sim, snap, bodies, 1.0f / fps);
        }
    }
};

}  // namespace

TEST_CASE("BodyLife: a shot turns every head that way and the unarmed duck, less each time") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    f.run(0.5f);
    f.life.bang(24.0f, 28.0f, f.bodies[me].z + 1.5f, 28.0f, 0.7f);
    float ducked = 0.0f;
    for (int i = 0; i < 40; ++i) {
        f.run(1.0f / 60.0f);
        ducked = std::max(ducked, f.life.duckOf(f.bodies[me].id));
    }
    CHECK(f.life.whyOf(f.bodies[me].id) == LookWhy::Bang);
    CHECK(f.pose(me).headYaw > 35.0f);  // the bang is 65 degrees round towards +y
    CHECK(ducked > 0.25f);
    f.run(1.5f);
    CHECK(f.life.duckOf(f.bodies[me].id) < 0.05f);
    // Again and again: they get used to it.
    float last = 0.0f;
    for (int shot = 0; shot < 4; ++shot) {
        f.life.bang(24.0f, 28.0f, f.bodies[me].z + 1.5f, 28.0f, 0.7f);
        last = 0.0f;
        for (int i = 0; i < 40; ++i) {
            f.run(1.0f / 60.0f);
            last = std::max(last, f.life.duckOf(f.bodies[me].id));
        }
    }
    CHECK(last < ducked * 0.45f);
}

TEST_CASE("BodyLife: the player's body never ducks, and its head follows the view but not round its back") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    f.bodies[me].mine = true;
    f.bodies[me].hasView = true;
    f.bodies[me].viewYaw = 0.7f;
    f.run(1.0f);
    CHECK(f.pose(me).headYaw == doctest::Approx(36.0f).epsilon(0.12));
    f.life.bang(22.0f, 20.0f, f.bodies[me].z, 28.0f, 1.0f);
    f.run(0.1f);
    CHECK(f.life.duckOf(f.bodies[me].id) == doctest::Approx(0.0f));
    f.bodies[me].viewYaw = 3.1f;
    f.run(1.5f);
    CHECK(std::fabs(f.pose(me).headYaw) < 3.0f);
    f.bodies[me].viewYaw = 0.7f;
    f.bodies[me].aiming = true;  // the sights have it
    f.run(1.5f);
    CHECK(std::fabs(f.pose(me).headYaw) < 1.0f);
}

TEST_CASE("BodyLife: the head never jumps, at any frame rate, and never turns too far") {
    for (const float fps : {9.0f, 30.0f, 144.0f}) {
        LivelyField f;
        const size_t me = f.add(20.5f, 20.5f);
        for (int i = 0; i < 6; ++i) {
            const size_t other = f.add(17.5f + static_cast<float>(i) * 1.3f, 16.5f);
            f.bodies[other].vx = i % 2 == 0 ? 1.4f : -1.4f;
        }
        float before = 0.0f;
        float turned = 0.0f;
        for (int i = 0; i < static_cast<int>(20.0f * fps); ++i) {
            if (i % static_cast<int>(4.0f * fps) == 0) f.life.bang(18.0f, 24.0f, f.bodies[me].z, 28.0f, 0.7f);
            f.run(0.5f / fps, fps);
            const float now = f.pose(me).headYaw;
            CHECK(std::fabs(now - before) <= 331.0f / fps);
            CHECK(std::fabs(now) <= 73.0f);
            turned = std::max(turned, std::fabs(now));
            before = now;
        }
        CHECK(turned > 20.0f);
    }
}

TEST_CASE("BodyLife: a passer-by is looked at once, not stared after") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    const size_t walker = f.add(24.5f, 17.5f);
    f.bodies[walker].vy = 1.3f;
    bool looked = false;
    float seconds = 0.0f;
    for (int i = 0; i < 60 * 4; ++i) {
        f.run(1.0f / 60.0f);
        if (f.life.whyOf(f.bodies[me].id) == LookWhy::Passer) {
            looked = true;
            seconds += 1.0f / 60.0f;
        }
    }
    CHECK(looked);
    CHECK(seconds < 3.2f);
    f.bodies[walker].vy = -1.3f;  // and back again
    f.run(0.8f);
    CHECK(f.life.whyOf(f.bodies[me].id) != LookWhy::Passer);
}

TEST_CASE("BodyLife: two who talk look at each other most of the time") {
    LivelyField f;
    const size_t a = f.add(20.5f, 20.5f);
    const size_t b = f.add(21.5f, 21.5f);
    f.view(a).talkWith = f.bodies[b].id;
    int talk = 0;
    const int frames = 60 * 40;
    for (int i = 0; i < frames; ++i) {
        f.run(1.0f / 60.0f);
        if (f.life.whyOf(f.bodies[a].id) == LookWhy::Talk) ++talk;
    }
    CHECK(talk > frames * 5 / 10);
    CHECK(talk < frames * 97 / 100);
}

TEST_CASE("BodyLife: what a talk's moods feel is something a face can show, and goes when the talk is over") {
    for (const TalkMood& mood : readTalkRules(*livelyDefs()).moods) {
        bool known = mood.feel.empty();
        for (size_t i = 0; i < static_cast<size_t>(LookFeel::Count); ++i) {
            known = known || mood.feel == lookFeelName(static_cast<LookFeel>(i));
        }
        CHECK_MESSAGE(known, mood.name, ": ", mood.feel);
    }
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    const size_t them = f.add(22.0f, 20.5f);
    f.life.direct(f.bodies[me].id, f.bodies[them].id);
    f.life.feelsNow(f.bodies[me].id, LookFeel::Dislike, 0.6f);
    f.run(3.0f);
    CHECK(f.life.feelOf(f.bodies[me].id) == LookFeel::Dislike);
    f.life.undirect();
    f.run(4.0f);
    CHECK(f.life.feelOf(f.bodies[me].id) != LookFeel::Dislike);
}

TEST_CASE("BodyLife: in a filmed talk each looks where the scene says, whatever the player's view or a bang wants") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    const size_t them = f.add(22.0f, 21.5f);
    f.bodies[me].mine = true;
    f.bodies[me].hasView = true;
    f.bodies[me].viewYaw = -0.8f;
    f.life.direct(f.bodies[me].id, f.bodies[them].id);
    f.run(1.5f);
    CHECK(f.life.whyOf(f.bodies[me].id) == LookWhy::Talk);
    const float round = f.pose(me).headYaw;
    CHECK(round > 15.0f);  // they stand 34 degrees round towards +y, the view points the other way
    f.life.bang(20.0f, 12.0f, f.bodies[me].z + 1.5f, 28.0f, 0.9f);
    f.run(0.5f);
    CHECK(f.pose(me).headYaw > 15.0f);
    f.life.direct(f.bodies[me].id, kNoEntity);
    f.run(1.5f);
    CHECK(std::fabs(f.pose(me).headYaw) < 6.0f);
    f.life.undirect();
    f.run(1.5f);
    CHECK(f.pose(me).headYaw < -15.0f);
}

TEST_CASE("BodyLife: sprinting leaves it breathing hard, and rest brings it back") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    f.run(3.0f);
    CHECK(f.pose(me).breath == doctest::Approx(0.0f).epsilon(0.01));
    const float rested = f.pose(me).lean;  // the wind of the day
    CHECK(std::fabs(rested) < 2.0f);
    f.view(me).sprinting = true;
    f.run(25.0f);
    f.view(me).sprinting = false;
    float deepest = 0.0f;
    float shallowest = 10.0f;
    float stoop = 0.0f;
    for (int i = 0; i < 180; ++i) {
        f.run(1.0f / 60.0f);
        deepest = std::max(deepest, f.pose(me).breath);
        shallowest = std::min(shallowest, f.pose(me).breath);
        stoop = std::max(stoop, f.pose(me).lean);
    }
    CHECK(deepest > 1.5f);
    CHECK(shallowest < 0.4f);
    CHECK(stoop > 2.0f);
    f.run(60.0f);
    CHECK(f.life.effortOf(f.bodies[me].id) < 0.1f);
    CHECK(std::fabs(f.pose(me).lean - rested) < 0.8f);
}

TEST_CASE("BodyLife: nothing is added to a body that lies limp, and paused time moves nothing") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    f.view(me).sprinting = true;
    f.run(20.0f);
    f.life.bang(22.0f, 24.0f, f.bodies[me].z, 28.0f, 1.0f);
    f.run(0.2f);
    const BodyLifePose before = f.pose(me);
    f.life.update(*f.sim, f.snap, f.bodies, 0.0f);
    CHECK(f.pose(me).headYaw == before.headYaw);
    CHECK(f.pose(me).lean == before.lean);
    f.bodies[me].off = true;
    f.run(2.0f);
    CHECK(std::fabs(f.pose(me).headYaw) < 0.5f);
    CHECK(std::fabs(f.pose(me).lean) < 0.1f);
    CHECK(std::fabs(f.pose(me).breath) < 0.1f);
    f.bodies.clear();
    f.run(6.0f);
    CHECK(f.life.size() == 0);
}

TEST_CASE("BodyLife: an animal's kin pants when spent or hot, a person never does") {
    LivelyField f;
    const size_t person = f.add(20.5f, 20.5f);
    const size_t kin = f.add(30.5f, 20.5f);
    f.bodies[kin].tongue = true;
    f.snap.outdoorTemperature = 18.0f;
    f.run(4.0f);
    CHECK(f.life.pantOf(f.bodies[kin].id) < 0.05f);
    const auto most = [&f](size_t i, float seconds) {
        float out = 0.0f;
        float before = f.pose(i).tongueHang + f.pose(i).tongueReach;
        for (int k = 0; k < static_cast<int>(seconds * 60.0f); ++k) {
            f.run(1.0f / 61.0f);
            const BodyLifePose& p = f.pose(i);
            const float sum = p.tongueReach + p.tongueHang + p.tongueUp;
            CHECK(sum <= 1.001f);
            CHECK(std::min({p.tongueReach, p.tongueHang, p.tongueUp}) >= 0.0f);
            CHECK(std::fabs(p.tongueSide) <= 1.0f);
            CHECK(std::fabs(sum - before) < 0.25f);  // no jumps
            before = sum;
            out = std::max(out, p.tongueHang);
        }
        return out;
    };
    // Hot.
    f.snap.outdoorTemperature = 45.0f;
    CHECK(most(kin, 8.0f) > 0.7f);
    // Over one side's teeth, not always the same side, and never swinging across while it is out.
    float left = 0.0f;
    float right = 0.0f;
    float last = f.pose(kin).tongueSide;
    for (int k = 0; k < 61 * 90; ++k) {
        f.run(1.0f / 61.0f);
        const float at = f.pose(kin).tongueSide;
        CHECK(std::fabs(at - last) < 0.2f);
        last = at;
        left = std::max(left, at);
        right = std::min(right, at);
    }
    CHECK(left > 0.35f);
    CHECK(right < -0.35f);
    f.view(kin).job = JobType::Ingest;  // a full mouth
    f.run(1.0f);
    CHECK(f.pose(kin).tongueHang < 0.1f);
    f.view(kin).job = JobType::None;
    f.snap.outdoorTemperature = 18.0f;
    f.run(15.0f);
    CHECK(f.life.pantOf(f.bodies[kin].id) < 0.05f);
    // Spent.
    for (const size_t i : {person, kin}) f.view(i).sprinting = true;
    CHECK(most(kin, 25.0f) > 0.6f);
    CHECK(f.life.pantOf(f.bodies[person].id) == doctest::Approx(0.0f));
    CHECK(f.pose(person).tongueHang == doctest::Approx(0.0f));
}

TEST_CASE("BodyLife: a kin licks its lips now and then and after a meal, and its hand only when it is free") {
    LivelyField f;
    const size_t kin = f.add(20.5f, 20.5f);
    f.bodies[kin].tongue = true;
    f.snap.outdoorTemperature = 18.0f;
    f.view(kin).job = JobType::Ingest;
    f.run(2.0f);
    CHECK(f.pose(kin).tongueUp < 0.01f);
    f.view(kin).job = JobType::None;
    float up = 0.0f;
    float left = 0.0f;
    float right = 0.0f;
    for (int k = 0; k < 150; ++k) {
        f.run(1.0f / 61.0f);
        up = std::max(up, f.pose(kin).tongueUp);
        left = std::max(left, f.pose(kin).tongueSide);
        right = std::min(right, f.pose(kin).tongueSide);
    }
    CHECK(up > 0.95f);
    CHECK(left > 0.5f);
    CHECK(right < -0.5f);
    // Its hand is busy: never. Free: within a few minutes, for some seconds, and it lets go at once when it moves off.
    const auto groomed = [&f, kin](float seconds) {
        float most = 0.0f;
        for (int k = 0; k < static_cast<int>(seconds * 30.0f) && most < 0.999f; ++k) {
            f.run(0.5f / 30.0f, 30.0f);
            most = std::max(most, f.pose(kin).groom);
        }
        return most;
    };
    CHECK(groomed(400.0f) == doctest::Approx(0.0f));
    f.bodies[kin].handFree = true;
    CHECK(groomed(400.0f) > 0.99f);
    f.bodies[kin].vx = 1.4f;
    f.run(0.9f);
    CHECK(f.pose(kin).groom < 0.01f);
}

TEST_CASE("BodyLife: the eyes get there before the head and hold on while it comes round") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    const size_t other = f.add(23.5f, 23.5f);  // 45 degrees round
    f.run(0.6f);
    f.view(me).talkWith = f.bodies[other].id;
    float headAtLanding = -1.0f;
    float seconds = 0.0f;
    bool cornered = false;
    for (int i = 0; i < 120 * 3 && headAtLanding < 0.0f; ++i) {
        f.run(0.5f / 120.0f, 120.0f);
        const BodyLifePose& p = f.pose(me);
        if (f.life.whyOf(f.bodies[me].id) != LookWhy::Talk) continue;
        seconds += 1.0f / 120.0f;
        cornered |= p.eyeYaw > 20.0f;
        if (std::fabs(p.headYaw + p.eyeYaw - 45.0f) < 3.5f) headAtLanding = p.headYaw;
    }
    CHECK(cornered);
    CHECK(headAtLanding > 5.0f);
    CHECK(headAtLanding < 32.0f);  // still on its way
    CHECK(seconds < 0.4f);
    // The head has come round: the eyes are nearly straight in it again, and still on them.
    int on = 0;
    int still = 0;
    for (int i = 0; i < 60; ++i) {
        f.run(0.5f / 60.0f);
        if (f.life.whyOf(f.bodies[me].id) != LookWhy::Talk) continue;
        ++still;
        const BodyLifePose& p = f.pose(me);
        if (std::fabs(p.headYaw + p.eyeYaw - 45.0f) < 2.5f) ++on;
    }
    CHECK(on >= still * 6 / 10);
}

TEST_CASE("BodyLife: small looks are the eyes' alone, and a clip that turns the head does not take them off it") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    f.bodies[me].hasView = true;
    f.bodies[me].viewYaw = 6.0f / 57.29578f;
    f.run(1.0f);
    CHECK(f.pose(me).headYaw < 3.0f);
    CHECK(f.pose(me).headYaw + f.pose(me).eyeYaw == doctest::Approx(6.0f).epsilon(0.5));
    f.bodies[me].viewYaw = 0.5f;
    f.run(1.5f);
    for (const float clip : {-12.0f, 9.0f}) {
        f.bodies[me].clipYaw = clip;
        f.run(1.0f / 60.0f);
        CHECK(std::fabs(f.pose(me).headYaw + clip + f.pose(me).eyeYaw - 28.65f) < 3.5f);
    }
}

TEST_CASE("BodyLife: eyes stay inside their lids' reach, rest and jump, and blink a few times a minute") {
    LivelyField f;
    const BodyLifeRules rules = BodyLifeRules::read(*livelyDefs());
    const size_t me = f.add(20.5f, 20.5f);
    const size_t other = f.add(21.6f, 21.0f);
    f.view(me).talkWith = f.bodies[other].id;
    for (const bool aiming : {false, true}) {
        f.bodies[me].aiming = aiming;
        f.run(1.0f);
        int blinks = 0;
        int jumps = 0;
        int away = 0;
        bool shut = false;
        float before = f.pose(me).eyeYaw + f.pose(me).headYaw;
        bool moving = false;
        const int frames = 60 * 120;
        for (int i = 0; i < frames; ++i) {
            f.run(0.5f / 60.0f);
            const BodyLifePose& p = f.pose(me);
            CHECK(std::fabs(p.eyeYaw) <= rules.eyeYawMax + 0.01f);
            CHECK(p.eyePitch <= rules.eyeUpMax + 0.01f);
            CHECK(p.eyePitch >= -rules.eyeDownMax - 0.01f);
            CHECK(p.lidShut >= 0.0f);
            CHECK(p.lidShut <= 1.0f);
            if (p.lidShut > 0.9f && !shut) ++blinks;
            shut = p.lidShut > 0.9f || (shut && p.lidShut > 0.5f);
            const float now = p.eyeYaw + p.headYaw;
            const bool moved = std::fabs(now - before) > 0.5f;
            if (moved && !moving) ++jumps;
            moving = moved;
            before = now;
            if (std::fabs(p.eyeYaw) > 9.0f) ++away;
        }
        if (aiming) {
            CHECK(blinks < 22);
            CHECK(away == 0);
        } else {
            CHECK(blinks > 18);  // people: 10 to 25 a minute
            CHECK(blinks < 60);
            CHECK(jumps > 60);
            CHECK(away > frames / 60);  // brief looks away,
            CHECK(away < frames / 3);   // but mostly not
        }
    }
}

TEST_CASE("BodyLife: eyes stay on the enemy while the weapon is up, whatever the head does") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    const size_t foe = f.add(22.5f, 21.3f);  // 21.8 degrees round
    f.bodies[me].aiming = true;
    f.view(me).fighting = true;
    f.view(me).fightTarget = f.bodies[foe].id;
    const auto on = [&](float want) {
        int held = 0;
        for (int i = 0; i < 120; ++i) {
            f.run(0.5f / 60.0f);
            const BodyLifePose& p = f.pose(me);
            CHECK(p.headYaw == doctest::Approx(0.0f).epsilon(0.01));  // the swing or the sights keep the head
            if (std::fabs(f.bodies[me].clipYaw + p.eyeYaw - want) < 2.5f) ++held;
        }
        return held;
    };
    f.run(0.8f);
    CHECK(f.life.eyesOnFoe(f.bodies[me].id));
    CHECK(on(21.8f) > 115);
    // A swing takes the whole body and turns the head from one side to the other: they hold on.
    f.bodies[me].off = true;
    f.bodies[me].eyesFree = true;
    f.view(me).meleePhase = MeleePhase::Windup;
    f.view(me).meleeTarget = f.bodies[foe].id;
    f.run(0.8f);
    for (const float clip : {25.0f, 0.0f, 35.0f, 8.0f}) {
        f.bodies[me].clipYaw = clip;
        CHECK(on(21.8f) > 112);
    }
    // Nobody there any more, or right behind: they let go.
    f.view(me).meleeTarget = kNoEntity;
    f.view(me).fightTarget = kNoEntity;
    f.run(0.5f);
    CHECK_FALSE(f.life.eyesOnFoe(f.bodies[me].id));
}

TEST_CASE("BodyLife: lids narrow over the sights, and a hit shuts them and leaves them wide for a moment") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    f.bodies[me].aiming = true;
    f.bodies[me].sights = true;
    f.run(3.0f);
    float squint = 0.0f;
    for (int i = 0; i < 30; ++i) {
        f.run(0.5f / 60.0f);
        squint = std::max(squint, f.pose(me).lidSquint);
    }
    CHECK(squint > 0.4f);
    Event hit;
    hit.type = EventType::PawnInjured;
    hit.thing = f.bodies[me].id;
    f.life.hear(hit, f.snap);
    float shut = 0.0f;
    float wide = 0.0f;
    for (int i = 0; i < 24; ++i) {
        f.run(0.5f / 60.0f);
        shut = std::max(shut, f.pose(me).lidShut);
        wide = std::max(wide, f.pose(me).lidWide);
    }
    CHECK(shut > 0.9f);
    CHECK(wide > 0.3f);
    f.bodies[me].aiming = false;
    f.bodies[me].sights = false;
    f.run(2.0f);
    CHECK(f.pose(me).lidWide < 0.4f);
    CHECK(f.pose(me).lidSquint < 0.01f);
}

TEST_CASE("BodyLife: fright opens the eyes and pupils and wears off; limp and paused eyes do nothing") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    f.run(3.0f);
    CHECK(f.pose(me).pupilFear < 0.01f);
    f.life.bang(22.0f, 24.0f, f.bodies[me].z, 30.0f, 1.0f);
    f.run(0.8f);
    CHECK(f.pose(me).pupilFear > 0.5f);
    const BodyLifePose before = f.pose(me);
    f.life.update(*f.sim, f.snap, f.bodies, 0.0f);
    CHECK(f.pose(me).eyeYaw == before.eyeYaw);
    CHECK(f.pose(me).lidShut == before.lidShut);
    f.run(20.0f);
    CHECK(f.pose(me).pupilFear < 0.05f);
    f.bodies[me].off = true;
    f.run(1.5f);
    CHECK(std::fabs(f.pose(me).eyeYaw) < 0.1f);
    CHECK(std::fabs(f.pose(me).eyePitch) < 0.1f);
    CHECK(f.pose(me).lidShut < 0.01f);
}

TEST_CASE("BodyLife: a lizard-kin's frill spreads in anger, fear and surprise and lies flat when calm") {
    LivelyField f;
    const size_t i = f.add(20.5f, 20.5f);
    f.bodies[i].tongue = true;
    const auto feel = [&f, i](float mood, float angry, float hurt) {
        f.view(i).mood = mood;
        f.bodies[i].angry = angry;
        f.bodies[i].hurt = hurt;
        f.run(6.0f);
        return f.pose(i).frill;
    };
    CHECK(feel(50.0f, 0.0f, 0.0f) < 0.02f);
    CHECK(feel(50.0f, 1.0f, 0.0f) > 0.95f);
    CHECK(feel(50.0f, 0.0f, 1.0f) > 0.8f);
    CHECK(feel(5.0f, 0.0f, 0.0f) < 0.02f);
    // Half open it trembles, never jumps and never leaves its reach.
    feel(50.0f, 0.5f, 0.0f);
    float least = 1.0f;
    float most = 0.0f;
    float last = f.pose(i).frill;
    for (int k = 0; k < 61 * 4; ++k) {
        f.run(1.0f / 61.0f);
        const float now = f.pose(i).frill;
        CHECK(std::fabs(now - last) < 0.1f);
        last = now;
        least = std::min(least, now);
        most = std::max(most, now);
    }
    CHECK(most - least > 0.03f);
    CHECK(least > 0.35f);
    CHECK(most < 0.65f);
    // Asleep it lies flat, whatever it felt before.
    feel(50.0f, 1.0f, 0.0f);
    f.view(i).asleep = true;
    f.run(8.0f);
    CHECK(f.pose(i).frill < 0.02f);
    // The same for a made face: cross, afraid, surprised; not sad, not smiling.
    CHECK(animalFrillFor(0.6f, 0.0f, 0.25f, 0.3f, 0.3f, 0.12f) > 0.7f);
    CHECK(animalFrillFor(0.25f, 0.4f, 0.0f, 0.0f, 0.85f, 0.6f) > 0.9f);
    CHECK(animalFrillFor(0.0f, 0.85f, 0.0f, 0.0f, 0.6f, 0.0f) > 0.8f);
    CHECK(animalFrillFor(0.0f, 0.1f, 0.6f, 0.0f, 0.0f, 0.0f) == doctest::Approx(0.0f));
}

TEST_CASE("BodyLife: a kin's ears and tail show how it feels") {
    LivelyField f;
    const size_t dog = f.add(20.5f, 20.5f);
    const size_t cat = f.add(60.5f, 20.5f);
    for (const size_t i : {dog, cat}) f.bodies[i].tongue = true;
    f.bodies[cat].cat = true;
    const auto feel = [&f, dog, cat](float mood, float angry, float hurt) {
        for (const size_t i : {dog, cat}) {
            f.view(i).mood = mood;
            f.bodies[i].angry = angry;
            f.bodies[i].hurt = hurt;
        }
        f.run(4.0f);
    };
    // Whatever single ear flicks, the other one tells.
    const auto ears = [&f](size_t i) { return std::min(f.pose(i).earLeft, f.pose(i).earRight); };
    feel(50.0f, 0.0f, 0.0f);
    CHECK(ears(dog) < 0.05f);
    CHECK(f.pose(dog).tailLow < 0.05f);
    CHECK(f.pose(dog).tailWag < 0.05f);
    feel(95.0f, 0.0f, 0.0f);
    CHECK(f.pose(dog).tailWag > 0.25f);
    CHECK(f.pose(cat).tailWag < 0.05f);
    feel(95.0f, 1.0f, 0.0f);
    CHECK(ears(dog) > 0.8f);
    CHECK(f.pose(dog).tailWag < 0.05f);
    CHECK(f.pose(cat).tailWag > 0.6f);
    feel(50.0f, 0.0f, 1.0f);
    CHECK(ears(dog) > 0.95f);
    CHECK(f.pose(dog).tailLow > 0.95f);
    feel(5.0f, 0.0f, 0.0f);
    CHECK(ears(dog) == doctest::Approx(0.55f).epsilon(0.05));
    CHECK(f.pose(dog).tailLow > 0.6f);
    // One ear flicks by itself, both stay in reach, and nothing jumps.
    feel(50.0f, 0.0f, 0.0f);
    float apart = 0.0f;
    float last = f.pose(dog).earLeft;
    for (int k = 0; k < 61 * 60; ++k) {
        f.run(1.0f / 61.0f);
        const BodyLifePose& p = f.pose(dog);
        CHECK(std::fabs(p.earLeft - last) < 0.2f);
        CHECK(std::max(std::fabs(p.earLeft), std::fabs(p.earRight)) <= 1.0f);
        last = p.earLeft;
        apart = std::max(apart, std::fabs(p.earLeft - p.earRight));
    }
    CHECK(apart > 0.4f);
    // The same for a made face: cross and afraid back, surprised forward, a smile as they stand.
    CHECK(animalEarsFor(0.6f, 0.0f, 0.25f, 0.3f, 0.3f, 0.12f) > 0.6f);
    CHECK(animalEarsFor(0.25f, 0.4f, 0.0f, 0.0f, 0.85f, 0.6f) > 0.9f);
    CHECK(animalEarsFor(0.0f, 0.85f, 0.0f, 0.0f, 0.6f, 0.0f) < -0.35f);
    CHECK(animalEarsFor(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f) == doctest::Approx(0.0f));
}

TEST_CASE("BodyLife: a back with somebody on it holds still, and moves again when it is free") {
    LivelyField f;
    const size_t me = f.add(20.5f, 20.5f);
    const size_t other = f.add(24.5f, 26.5f);
    const size_t light = f.add(20.5f, 23.5f);
    f.view(me).breathing = true;
    f.view(me).capacityKg = 40.0f;
    f.view(me).loadKg = 40.0f;
    f.run(20.0f);
    CHECK(f.pose(me).lean > 5.0f);
    CHECK(f.pose(me).braced == 0.0f);
    float breath = 0.0f;
    for (int i = 0; i < 180; ++i) {
        f.run(1.0f / 60.0f);
        breath = std::max(breath, f.pose(me).breath);
    }
    CHECK(breath > 1.0f);
    // Picked up: within a second nothing rounds the back any more, however hard it breathes and whatever it hauls. Walking,
    // so it does not stoop to get its breath back either: it leans no more than somebody walking along with nothing (the
    // weather's part).
    f.view(me).carryingPawn = f.bodies[other].id;
    f.bodies[me].vx = 1.2f;
    f.bodies[light].vx = 1.2f;
    f.run(1.0f);
    CHECK(f.pose(me).braced > 0.99f);
    float lean = 0.0f;
    float shiver = 0.0f;
    breath = 0.0f;
    for (int i = 0; i < 180; ++i) {
        f.run(1.0f / 60.0f);
        breath = std::max(breath, f.pose(me).breath);
        lean = std::max(lean, std::fabs(f.pose(me).lean - f.pose(light).lean));
        shiver = std::max(shiver, std::fabs(f.pose(me).shiver));
    }
    CHECK(breath < 0.05f);
    CHECK(lean < 0.1f);
    CHECK(shiver < 0.05f);
    f.view(me).carryingPawn = kNoEntity;
    f.run(3.0f);
    CHECK(f.pose(me).braced < 0.01f);
    CHECK(f.pose(me).lean > 5.0f);
}

TEST_CASE("PlantTouch: grass parts round a walker and closes behind it, with no jumps") {
    PlantTouch touch;
    std::vector<PlantToucher> bodies{{7, 10.0f, 10.0f, 0.0f, 0.5f, 1.8f}};
    CHECK(touch.used() == 0);
    float lastX = 10.0f;
    for (int i = 0; i < 120; ++i) {
        bodies[0].x += 1.5f / 60.0f;
        touch.update(bodies, 0.0f, 0.0f, 1.0f / 60.0f);
        CHECK(std::fabs(touch.touches()[0].x - lastX) < 0.06f);
        lastX = touch.touches()[0].x;
    }
    CHECK(touch.used() == 1);
    CHECK(touch.touches()[0].push > 0.95f);
    CHECK(bodies[0].x - touch.touches()[0].x == doctest::Approx(0.2f).epsilon(0.3));
    bodies.clear();
    touch.update(bodies, 0.0f, 0.0f, 1.0f / 60.0f);
    CHECK(touch.touches()[0].push > 0.8f);  // springs back, doesn't snap
    for (int i = 0; i < 240; ++i) touch.update(bodies, 0.0f, 0.0f, 1.0f / 60.0f);
    CHECK(touch.used() == 0);
}

TEST_CASE("PlantTouch: a crowd takes the slots nearest the camera and leaves room for a blast") {
    PlantTouch touch;
    std::vector<PlantToucher> bodies;
    for (uint32_t i = 0; i < 60; ++i) bodies.push_back({i, static_cast<float>(i), 0.0f, 0.0f, 0.5f, 1.8f});
    for (int i = 0; i < 60; ++i) touch.update(bodies, 0.0f, 0.0f, 1.0f / 60.0f);
    int shown = 0;
    for (const PlantTouchOut& o : touch.touches()) {
        if (o.radius > 0.0f) {
            ++shown;
            CHECK(o.x < 13.0f);
        }
    }
    CHECK(shown == 13);
    touch.blast(5.0f, 5.0f, 0.0f, 3.0f);
    float out = 0.0f;
    float back = 0.0f;
    for (int i = 0; i < 180; ++i) {
        touch.update(bodies, 0.0f, 0.0f, 1.0f / 60.0f);
        for (const PlantTouchOut& o : touch.touches()) {
            out = std::max(out, o.whip);
            back = std::min(back, o.whip);
        }
    }
    CHECK(out > 0.7f);
    CHECK(back < -0.1f);
    touch.update(bodies, 0.0f, 0.0f, 1.0f / 60.0f);
    for (const PlantTouchOut& o : touch.touches()) CHECK(o.whip == 0.0f);
}

TEST_CASE("PlantTouch: a tree shudders at each blow of the axe and stands still after") {
    PlantTouch touch;
    float most = 0.0f;
    for (int blow = 0; blow < 3; ++blow) {
        touch.chop(5.0f, 5.0f, 0.0f, 1.0f, 0.0f, 1.0f);
        for (int i = 0; i < 40; ++i) {
            touch.update({}, 0.0f, 0.0f, 1.0f / 60.0f);
            most = std::max(most, std::fabs(touch.touches()[0].shakeX));
        }
        CHECK(touch.used() == 1);  // one tree, one slot
    }
    CHECK(most > 0.4f);
    for (int i = 0; i < 90; ++i) touch.update({}, 0.0f, 0.0f, 1.0f / 60.0f);
    CHECK(touch.used() == 0);
}

TEST_CASE("ThingJolt: everything ends exactly where it stood, at any frame rate") {
    for (const float fps : {8.0f, 60.0f, 200.0f}) {
        for (const JoltKind kind : {JoltKind::Stands, JoltKind::Hangs, JoltKind::Loose}) {
            ThingJolt jolt;
            const JoltThing thing{kind, 12.0f, 1.0f, 1.0f};
            jolt.push(thing, 1.0f, 0.5f, 40.0f, 3);
            CHECK_FALSE(jolt.still());
            float seconds = 0.0f;
            while (!jolt.still() && seconds < 120.0f) {
                jolt.step(1.0f / fps);
                seconds += 1.0f / fps;
                const JoltPose p = jolt.pose();
                CHECK(p.up >= 0.0f);
                CHECK(p.up < 1.0f);
                if (kind == JoltKind::Stands) CHECK(p.angle <= 0.101f);
                if (kind == JoltKind::Hangs) CHECK(p.angle <= 0.751f);
            }
            CHECK(jolt.still());
            CHECK(jolt.pose().angle == 0.0f);
            CHECK(jolt.pose().up == 0.0f);
            CHECK(jolt.pose().alongX == 0.0f);
            if (kind == JoltKind::Stands) CHECK(seconds < 2.0f);
            if (kind == JoltKind::Hangs) CHECK(seconds > 4.0f);
            if (kind == JoltKind::Loose) CHECK(seconds < 2.0f);
        }
    }
}

TEST_CASE("ThingJolt: heavy things hardly move, light ones do; a dropped thing falls from where it was let go") {
    const auto most = [](float mass) {
        ThingJolt j;
        j.push(JoltThing{JoltKind::Stands, mass, 1.0f, 1.0f}, 1.0f, 0.0f, 3.0f, 1);
        float angle = 0.0f;
        for (int i = 0; i < 120; ++i) {
            j.step(1.0f / 120.0f);
            angle = std::max(angle, j.pose().angle);
        }
        return angle;
    };
    CHECK(most(8.0f) > most(80.0f) * 4.0f);
    ThingJolt j;
    j.drop(JoltThing{JoltKind::Loose, 3.0f, 0.3f, 0.2f}, 1.0f, 0.4f, 0.0f, 9);
    CHECK(j.pose().up == doctest::Approx(1.0f));
    CHECK(j.pose().alongX == doctest::Approx(0.4f));
    float before = 1.0f;
    for (int i = 0; i < 25; ++i) {
        j.step(1.0f / 60.0f);
        CHECK(j.pose().up <= before + 1e-4f);
        before = j.pose().up;
    }
}

TEST_CASE("ThingJolt: a hanging lamp leans and swings in the wind and comes to rest after it") {
    ThingJolt j;
    j.push(JoltThing{JoltKind::Hangs, 3.0f, 0.4f, 0.8f}, 1.0f, 0.0f, 0.05f, 1);
    j.wind(1.0f, 0.0f, 12.0f);
    float low = 1.0f;
    float high = 0.0f;
    for (int i = 0; i < 60 * 30; ++i) {
        j.step(1.0f / 60.0f);
        if (i > 60 * 10) {
            low = std::min(low, j.pose().angle);
            high = std::max(high, j.pose().angle);
        }
    }
    CHECK(high > low + 0.02f);
    CHECK(high < 0.6f);
    CHECK_FALSE(j.still());
    j.wind(1.0f, 0.0f, 0.0f);
    for (int i = 0; i < 60 * 60; ++i) j.step(1.0f / 60.0f);
    CHECK(j.still());
}

TEST_CASE("Footfall: what a foot throws up follows the ground") {
    FootGround dry;
    CHECK(footfall(dry, 1.4f, 70.0f).spray == FootSpray::None);  // a walk on dry earth
    CHECK(footfall(dry, 6.0f, 70.0f).spray == FootSpray::Dust);
    CHECK(footfall(dry, 6.0f, 70.0f).strength > footfall(dry, 3.0f, 70.0f).strength);
    CHECK(footfall(dry, 6.0f, 600.0f).strength > footfall(dry, 6.0f, 70.0f).strength);
    FootGround wet = dry;
    wet.wet = 1.0f;
    CHECK(footfall(wet, 6.0f, 70.0f).spray == FootSpray::Mud);
    FootGround puddle = wet;
    puddle.puddle = 0.8f;
    CHECK(footfall(puddle, 1.4f, 70.0f).spray == FootSpray::Water);
    FootGround ford = dry;
    ford.water = 0.2f;
    CHECK(footfall(ford, 1.4f, 70.0f).spray == FootSpray::Water);
    ford.water = 1.0f;
    CHECK(footfall(ford, 1.4f, 70.0f).spray == FootSpray::None);
    FootGround snow = dry;
    snow.snow = 60.0f;
    CHECK(footfall(snow, 1.4f, 70.0f).spray == FootSpray::Snow);
    FootGround floor = dry;
    floor.kind = FootGround::Kind::Hard;
    CHECK(footfall(floor, 6.0f, 70.0f).spray == FootSpray::None);
    CHECK(footfall(floor, 0.0f, 70.0f, 7.0f).spray == FootSpray::Dust);
}
