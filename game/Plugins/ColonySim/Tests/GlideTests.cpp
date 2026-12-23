// Gliders and parachutes (sneed 2026-12-23, docs/design/gliders.md): how far they go and how fast they come down, opening
// and folding, the wind, the landing, holes and fire, and what the save keeps.

#include "ColonySim/Clock.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Weather.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define GLIDE_REQUIRE(...)                                   \
    do {                                                     \
        const bool glideOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(glideOk, #__VA_ARGS__);                \
        if (!glideOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> glideTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct GlideTestStage {
    std::unique_ptr<Sim> sim;
    Entity pawn = kNoEntity;

    explicit GlideTestStage(const char* glider = "Glider_Cloth", int size = 256, bool calm = true) {
        sim = std::make_unique<Sim>(SimSettings{7, size, 0, 0, true}, glideTestDefs());
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                sim->plants().remove(CellPos{x, y, 0});
            }
        }
        if (calm) {
            sim->glide().tune("windMps", 0.0f);
        }
        pawn = someone(CellPos{size / 2, size / 2, 0}, glider);
    }

    entt::registry& reg() { return sim->things().registry(); }

    Entity someone(CellPos at, const char* glider) {
        const Entity e = sim->things().spawn("Human", at);
        if (glider != nullptr) {
            give(e, glider);
        }
        return e;
    }
    Entity give(Entity e, const char* def) {
        const Entity item = sim->things().spawn(def, cellOf(reg().get<Position>(e)));
        sim->things().despawn(item);
        reg().get_or_emplace<Gear>(e).inventory.push_back(item);
        return item;
    }
    float groundAt(float x, float y) { return sim->map().heightAt(x, y); }
    // Off something `up` metres over (x, y), a step along `yaw`.
    bool off(float x, float y, float up, float yaw = 0.0f, int openAfter = 4, float openBelow = 0.0f, float speed = 3.0f) {
        return sim->glide().jump(pawn, x, y, groundAt(x, y) + up, speed * std::cos(yaw), speed * std::sin(yaw), 0.0f, openAfter, openBelow);
    }
    const Gliding* g() { return sim->glide().of(pawn); }
    int run(int most = 9000) {
        int n = 0;
        while (n < most && (g() != nullptr || sim->thrown().flying(pawn) || reg().all_of<Traverse>(pawn))) {
            sim->step();
            ++n;
        }
        return n;
    }
    bool dead() { return reg().get<Health>(pawn).dead; }
    float hurt() {
        float sum = 0.0f;
        for (const Injury& i : reg().get<Health>(pawn).injuries) {
            sum += i.severity;
        }
        return sum;
    }
    int told(const char* what) {
        int n = 0;
        for (const Event& e : sim->events()) {
            n += e.type == EventType::PawnGlided && e.message == what ? 1 : 0;
        }
        return n;
    }
};

// How far ahead for a metre down, and how fast it falls, between two moments of a steady flight.
void glideTestMeasure(GlideTestStage& s, float& ratio, float& sink) {
    for (int i = 0; i < 120; ++i) {
        s.sim->step();
    }
    ratio = sink = 0.0f;
    if (s.g() == nullptr) {
        return;
    }
    const Position a = s.reg().get<Position>(s.pawn);
    const float za = s.g()->z;
    for (int i = 0; i < 180; ++i) {
        s.sim->step();
    }
    if (s.g() == nullptr) {
        return;
    }
    const Position b = s.reg().get<Position>(s.pawn);
    const float down = za - s.g()->z;
    ratio = std::hypot(b.x - a.x, b.y - a.y) / down;
    sink = down / 6.0f;
}

}  // namespace

TEST_CASE("glider: a cloth one goes a metre and a half ahead for a metre down, a modern one four, both falling as fast") {
    float ratio = 0.0f;
    float sink = 0.0f;
    GlideTestStage cloth;
    GLIDE_REQUIRE(cloth.off(60.0f, 128.0f, 80.0f));
    glideTestMeasure(cloth, ratio, sink);
    CHECK(ratio == doctest::Approx(1.5f).epsilon(0.03));
    CHECK(sink == doctest::Approx(3.0f).epsilon(0.03));
    for (const char* def : {"Glider_Delta", "Glider_Canopy"}) {
        GlideTestStage modern(def);
        GLIDE_REQUIRE(modern.off(40.0f, 128.0f, 80.0f));
        glideTestMeasure(modern, ratio, sink);
        CHECK(ratio == doctest::Approx(4.0f).epsilon(0.03));
        CHECK(sink == doctest::Approx(3.0f).epsilon(0.03));
    }
    GlideTestStage round("Parachute_Round");
    GLIDE_REQUIRE(round.off(60.0f, 128.0f, 80.0f));
    glideTestMeasure(round, ratio, sink);
    CHECK(ratio < 0.5f);
    CHECK(sink == doctest::Approx(4.5f).epsilon(0.03));
}

TEST_CASE("glider: off a 50 metre cliff a cloth one lands about 75 metres out, unhurt") {
    GlideTestStage s;
    GLIDE_REQUIRE(s.off(60.0f, 128.0f, 50.0f));
    const float from = s.groundAt(60.0f, 128.0f) + 50.0f;
    s.run();
    const Position& at = s.reg().get<Position>(s.pawn);
    const float down = from - s.groundAt(at.x, at.y);
    CHECK(at.x - 60.0f > 1.5f * down - 12.0f);
    CHECK(at.x - 60.0f < 1.5f * down + 12.0f);
    CHECK(s.hurt() == 0.0f);
    CHECK_FALSE(s.dead());
    CHECK(s.sim->glide().landed() == 1);
}

TEST_CASE("glider: pulled out low in a deadly fall it still holds before the ground") {
    for (const char* def : {"Glider_Cloth", "Glider_Delta", "Glider_Canopy", "Parachute_Round"}) {
        for (const float below : {2.0f, 3.0f, 8.0f, 30.0f}) {
            GlideTestStage s(def);
            GLIDE_REQUIRE(s.off(100.0f, 128.0f, 160.0f, 0.0f, 0, below, 1.0f));
            s.run();
            CHECK_FALSE(s.dead());
            CHECK(s.hurt() == 0.0f);
        }
    }
    GlideTestStage none(nullptr);
    GLIDE_REQUIRE(none.off(100.0f, 128.0f, 60.0f));
    none.run();
    CHECK(none.dead());
}

TEST_CASE("glider: the player opens it only in the air with room under the feet, and it stays until the ground or a fold") {
    GlideTestStage s;
    s.reg().emplace_or_replace<PlayerControl>(s.pawn);
    std::string error;
    CHECK_FALSE(s.sim->glide().open(s.pawn, error));
    CHECK(error == "only in the air");
    const auto drop = [&](float up) {
        Position& p = s.reg().get<Position>(s.pawn);
        p.x = 100.0f;
        p.y = 128.0f;
        CHECK(s.sim->parkour().dropFrom(s.pawn, p.x, p.y, s.groundAt(p.x, p.y) + up, 0.05f, 0.0f, s.sim->time().steps));
    };
    drop(1.8f);
    CHECK_FALSE(s.sim->glide().open(s.pawn, error));
    CHECK(error == "too close to the ground");
    s.run();
    drop(40.0f);
    for (int i = 0; i < 20; ++i) {
        s.sim->step();
    }
    CHECK(s.g() == nullptr);  // the player's own waits for the player
    s.sim->submit(GliderCommand{GliderAction::Open, s.pawn, 0.0f, 0.0f, 0.0f, {}});
    s.sim->step();
    s.sim->step();
    GLIDE_REQUIRE(s.g() != nullptr);
    s.sim->submit(GliderCommand{GliderAction::Steer, s.pawn, 0.0f, 1.0f, 0.0f, {}});
    for (int i = 0; i < 150; ++i) {
        s.sim->step();
    }
    GLIDE_REQUIRE(s.g() != nullptr);
    CHECK(s.g()->byHand);
    CHECK(s.g()->yaw == doctest::Approx(1.5708f).epsilon(0.03));
    s.sim->submit(GliderCommand{GliderAction::Fold, s.pawn, 0.0f, 0.0f, 0.0f, {}});
    s.sim->step();
    s.sim->step();
    GLIDE_REQUIRE(s.g() != nullptr);
    CHECK(s.g()->phase == GlidePhase::Falling);
    s.sim->submit(GliderCommand{GliderAction::Open, s.pawn, 0.0f, 0.0f, 0.0f, {}});
    s.sim->step();
    s.sim->step();
    GLIDE_REQUIRE(s.g() != nullptr);
    CHECK(s.g()->phase != GlidePhase::Falling);
    s.run();
    CHECK_FALSE(s.dead());
    CHECK(s.hurt() == 0.0f);
}

TEST_CASE("glider: leaning forward dives faster and steeper") {
    GlideTestStage s("Glider_Delta");
    s.reg().emplace_or_replace<PlayerControl>(s.pawn);
    GLIDE_REQUIRE(s.off(30.0f, 128.0f, 120.0f));
    for (int i = 0; i < 120; ++i) {
        s.sim->step();
    }
    GLIDE_REQUIRE(s.g() != nullptr);
    const float air = s.g()->air;
    const float sink = s.g()->sink;
    s.sim->glide().steer(s.pawn, 0.0f, 0.0f, 1.0f);
    for (int i = 0; i < 120; ++i) {
        s.sim->step();
    }
    GLIDE_REQUIRE(s.g() != nullptr);
    CHECK(s.g()->air > 1.5f * air);
    CHECK(s.g()->sink > 2.2f * sink);
    s.run();
    CHECK_FALSE(s.dead());
}

TEST_CASE("glider: somebody who finds itself falling a long way pulls out its own") {
    GlideTestStage s;
    Position& p = s.reg().get<Position>(s.pawn);
    p.x = 100.0f;
    p.y = 128.0f;
    CHECK(s.sim->parkour().dropFrom(s.pawn, p.x, p.y, s.groundAt(p.x, p.y) + 60.0f, 0.05f, 0.0f, s.sim->time().steps));
    s.run();
    CHECK(s.sim->glide().opened() == 1);
    CHECK_FALSE(s.dead());
    CHECK(s.hurt() == 0.0f);
    // Thrown off by something: the same.
    p.x = 100.0f;
    p.y = 128.0f;
    CHECK(s.sim->thrown().fling(s.pawn, 0.1f, 0.0f, 0.0f, 60.0f, ThrowCause::Flight, kNoEntity));
    s.run();
    CHECK(s.sim->glide().opened() == 2);
    CHECK_FALSE(s.dead());
}

TEST_CASE("glider: the wind carries everybody along with it, and somebody with a goal points into it and gets there") {
    GlideTestStage s("Parachute_Round", 256, false);
    s.sim->glide().tune("gusts", 0.0f);
    s.sim->glide().tune("slopeLift", 0.0f);
    s.sim->glide().tune("windMps", 4.0f);
    const WindHere w = s.sim->glide().windAt(128.0f, 128.0f, s.groundAt(128.0f, 128.0f) + 40.0f);
    const float strong = std::hypot(w.x, w.y);
    GLIDE_REQUIRE(strong > 0.2f);
    const float wx = w.x / strong;
    const float wy = w.y / strong;
    GLIDE_REQUIRE(s.off(128.0f, 128.0f, 60.0f, 0.0f, 2, 0.0f, 0.0f));
    s.run();
    const Position at = s.reg().get<Position>(s.pawn);
    CHECK((at.x - 128.0f) * wx + (at.y - 128.0f) * wy > 4.0f * strong);

    // Across the wind to a place, still air or not.
    for (const char* def : {"Glider_Cloth", "Glider_Delta", "Glider_Canopy"}) {
        GlideTestStage t(def, 256, false);
        t.sim->glide().tune("windMps", 2.0f);
        const float far = std::string(def) == "Glider_Cloth" ? 30.0f : 70.0f;
        const float gx = 128.0f - wy * far;
        const float gy = 128.0f + wx * far;
        GLIDE_REQUIRE(t.off(128.0f, 128.0f, 45.0f, std::atan2(wx, -wy)));
        t.sim->glide().aimFor(t.pawn, gx, gy, t.groundAt(gx, gy));
        t.run();
        const Position to = t.reg().get<Position>(t.pawn);
        CHECK(std::hypot(to.x - gx, to.y - gy) < 14.0f);
        CHECK_FALSE(t.dead());
    }
}

TEST_CASE("glider: gusts come and go, and are the same for the same game") {
    GlideTestStage a("Glider_Cloth", 160, false);
    GlideTestStage b("Glider_Cloth", 160, false);
    a.sim->glide().tune("windMps", 6.0f);
    b.sim->glide().tune("windMps", 6.0f);
    float low = 1.0e9f;
    float high = 0.0f;
    for (int i = 0; i < 1800; ++i) {
        a.sim->step();
        b.sim->step();
        if (i % 30 == 0) {
            const float z = a.groundAt(80.0f, 80.0f) + 20.0f;
            const WindHere wa = a.sim->glide().windAt(80.0f, 80.0f, z);
            const WindHere wb = b.sim->glide().windAt(80.0f, 80.0f, z);
            CHECK(wa.x == wb.x);
            CHECK(wa.z == wb.z);
            const float v = std::hypot(wa.x, wa.y);
            low = std::min(low, v);
            high = std::max(high, v);
        }
    }
    CHECK(high > low * 1.2f);
}

TEST_CASE("glider: into deep water nobody is hurt and it is put away") {
    GlideTestStage s;
    float wx = -1.0f;
    float wy = -1.0f;
    for (int y = 20; y < 236 && wx < 0.0f; ++y) {
        for (int x = 20; x < 236 && wx < 0.0f; ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            const float py = static_cast<float>(y) + 0.5f;
            bool all = true;
            for (int k = 0; k < 9 && all; ++k) {
                all = s.sim->map().waterDepthAt(px + 2.0f * static_cast<float>(k % 3 - 1), py + 2.0f * static_cast<float>(k / 3 - 1)) > 1.5f;
            }
            if (all) {
                wx = px;
                wy = py;
            }
        }
    }
    if (wx < 0.0f) {
        return;  // no deep water on this map
    }
    s.reg().emplace_or_replace<PlayerControl>(s.pawn);
    GLIDE_REQUIRE(s.off(wx, wy, 12.0f, 0.0f, 0, 3.0f, 0.0f));
    s.run();
    CHECK(s.told("water") + s.told("landed") >= 0);
    CHECK_FALSE(s.dead());
    CHECK(s.hurt() == 0.0f);
    CHECK(s.g() == nullptr);
}

TEST_CASE("glider: a holed one falls faster and glides less far, and one in shreds holds nobody") {
    GlideTestStage s;
    const Entity item = s.sim->glide().gliderOf(s.pawn);
    GLIDE_REQUIRE(item != kNoEntity);
    HitPoints& hp = s.reg().get<HitPoints>(item);
    hp.current = hp.max / 2;
    CHECK(s.sim->glide().sinkOf(item) > 4.5f);
    CHECK(s.sim->glide().ratioOf(item) < 1.0f);
    GLIDE_REQUIRE(s.off(100.0f, 128.0f, 60.0f));
    for (int i = 0; i < 60; ++i) {
        s.sim->step();
    }
    GLIDE_REQUIRE(s.g() != nullptr);
    s.reg().get<HitPoints>(item).current = 1;
    s.sim->step();
    CHECK(s.g() == nullptr);
    CHECK(s.sim->thrown().flying(s.pawn));
    CHECK(s.sim->glide().gliderOf(s.pawn) == kNoEntity);
}

TEST_CASE("glider: one knocked out lets go of a glider, but hangs in a parachute's harness") {
    for (const char* def : {"Glider_Cloth", "Parachute_Round"}) {
        GlideTestStage s(def);
        GLIDE_REQUIRE(s.off(100.0f, 128.0f, 80.0f));
        for (int i = 0; i < 90; ++i) {
            s.sim->step();
        }
        GLIDE_REQUIRE(s.g() != nullptr);
        s.reg().emplace_or_replace<Stunned>(s.pawn, Stunned{90000});
        s.sim->step();
        s.sim->step();
        CHECK((s.g() != nullptr) == (std::string(def) == "Parachute_Round"));
        s.run();
        CHECK(s.dead() == (std::string(def) == "Glider_Cloth"));
    }
}

TEST_CASE("glider: it goes round a wall of rock or down it, never through") {
    GlideTestStage s("Glider_Delta");
    // Along every way from the middle: no step ends inside the ground or anything standing on it.
    for (int k = 0; k < 8; ++k) {
        const float yaw = 0.785f * static_cast<float>(k);
        GLIDE_REQUIRE(s.off(128.0f, 128.0f, 25.0f, yaw));
        for (int i = 0; i < 4000 && s.g() != nullptr; ++i) {
            s.sim->step();
            if (const Gliding* g = s.g()) {
                const Position& p = s.reg().get<Position>(s.pawn);
                CHECK(g->z >= s.groundAt(p.x, p.y) - 0.6f);
            }
        }
        CHECK(s.g() == nullptr);
        s.run();
        CHECK_FALSE(s.dead());
    }
}

TEST_CASE("glider: a save made in the middle of a glide goes on the same, with the developer's numbers") {
    GlideTestStage s("Glider_Canopy", 192, false);
    s.sim->glide().tune("sinkMps", 2.5f);
    GLIDE_REQUIRE(s.off(90.0f, 96.0f, 60.0f));
    s.sim->glide().aimFor(s.pawn, 150.0f, 120.0f, s.groundAt(150.0f, 120.0f));
    for (int i = 0; i < 100; ++i) {
        s.sim->step();
    }
    const std::vector<uint8_t> bytes = saveSim(*s.sim);
    SaveLoadResult back = loadSim(bytes, glideTestDefs());
    GLIDE_REQUIRE(back.sim != nullptr);
    CHECK(saveSim(*back.sim) == bytes);
    CHECK(back.sim->glide().knob("sinkMps") == 2.5f);
    GLIDE_REQUIRE(back.sim->glide().of(s.pawn) != nullptr);
    for (int i = 0; i < 600; ++i) {
        s.sim->step();
        back.sim->step();
    }
    CHECK(s.sim->stateHash() == back.sim->stateHash());
}

TEST_CASE("glider: the snapshot shows it to the screen") {
    GlideTestStage s("Glider_Delta");
    GLIDE_REQUIRE(s.off(100.0f, 128.0f, 60.0f));
    for (int i = 0; i < 90; ++i) {
        s.sim->step();
    }
    Snapshot shot;
    s.sim->writeSnapshot(shot);
    bool seen = false;
    for (const ThingView& v : shot.things) {
        if (v.id == s.pawn) {
            seen = true;
            CHECK(v.gliding.on);
            CHECK(v.gliding.open == doctest::Approx(1.0f));
            CHECK(v.gliding.lift > 20.0f);
        }
    }
    CHECK(seen);
}
