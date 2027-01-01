// The void rift (docs/design/void-rift.md): the ground opens, a heavy vapour lies round it, and things climb out.

#include "ColonySim/ClimbOut.h"
#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/LegGait.h"
#include "ColonySim/Map.h"
#include "ColonySim/Narrator.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Rifts.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> riftDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const fs::path root = fs::path(COLONY_DATA_DIR);
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        std::vector<DefSource> sources;
        for (const fs::path& file : files) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), text.str()});
        }
        std::ifstream tuningFile(root / "tuning.json", std::ios::binary);
        std::stringstream tuning;
        tuning << tuningFile.rdbuf();
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        CHECK(DefDatabase::build(sources, tuning.str(), *db, errors));
        return db;
    }();
    return defs;
}

struct RiftWorld {
    std::unique_ptr<Sim> sim;

    RiftWorld() {
        SimSettings s;
        s.seed = 9;
        s.mapSize = 128;
        s.flatMap = true;
        s.startSecond = 20 * kSecondsPerDay + 12 * static_cast<int64_t>(kSecondsPerHour);
        sim = std::make_unique<Sim>(s, riftDefs());
    }
    entt::registry& reg() { return sim->things().registry(); }
    Entity person(CellPos at) {
        const Entity p = sim->things().spawn("Human", at);
        (void)reg().get_or_emplace<Colonist>(p);
        return p;
    }
    uint32_t open(float x, float y, const RiftSystem::Wish& wish, FactionId side = 0, Entity caster = kNoEntity) {
        std::string why;
        const uint32_t id = sim->rifts().open("VoidRift", x, y, 0, caster, side != 0 ? side : sim->raids().factionId("Haunts"), wish, why);
        CHECK_MESSAGE(id != 0, why);
        return id;
    }
    std::vector<Entity> climbing() {
        std::vector<Entity> out;
        for (const auto [e, c] : reg().view<const RiftClimber>().each()) {
            (void)c;
            out.push_back(e);
        }
        std::sort(out.begin(), out.end());
        return out;
    }
};

RiftSystem::Wish riftWish(const char* thing, float points) {
    RiftSystem::Wish w;
    w.monsters.push_back(riftDefs()->idOf("Things", thing));
    w.points = points;
    return w;
}

}  // namespace

TEST_CASE("climbing out: it hangs deep, never jumps, and ends as it stands") {
    for (const bool floats : {false, true}) {
        const climb::Body first = climb::bodyAt(0.0f, floats);
        const climb::Body last = climb::bodyAt(1.0f, floats);
        CHECK(first.rise == doctest::Approx(-1.0f));
        CHECK(first.ahead == doctest::Approx(-1.0f));
        CHECK(last.rise == doctest::Approx(0.0f).epsilon(0.001));
        CHECK(last.ahead == doctest::Approx(0.0f));
        CHECK(last.pitchDeg == doctest::Approx(0.0f));
        climb::Body was = first;
        for (int i = 1; i <= 200; ++i) {
            const climb::Body now = climb::bodyAt(static_cast<float>(i) / 200.0f, floats);
            CHECK(std::fabs(now.rise - was.rise) < 0.035f);
            CHECK(std::fabs(now.ahead - was.ahead) < 0.035f);
            CHECK(std::fabs(now.pitchDeg - was.pitchDeg) < 2.5f);
            was = now;
        }
    }
    CHECK(climb::turnAt(1.0f) == doctest::Approx(0.0f));
    // Every leg goes from hanging to standing and never back.
    for (const float row : {0.0f, 0.5f, 1.0f}) {
        for (const bool right : {false, true}) {
            int at = 0;
            for (int i = 0; i <= 200; ++i) {
                const int now = static_cast<int>(climb::legAt(static_cast<float>(i) / 200.0f, row, right).at);
                CHECK(now >= at);
                at = now;
            }
            CHECK(at == static_cast<int>(climb::Leg::At::Stands));
        }
    }
}

TEST_CASE("climbing out: the feet hold the edge and then their own places") {
    LegGait gait;
    std::vector<LegChain> legs;
    for (int pair = 0; pair < 2; ++pair) {
        for (const bool left : {true, false}) {
            const float x = pair == 0 ? 0.6f : -0.6f;
            const float y = left ? 0.4f : -0.4f;
            LegChain c;
            c.rest = {{x, y * 0.5f, 0.8f}, {x, y * 1.3f, 0.5f}, {x, y, 0.0f}};
            c.leftSide = left;
            c.pair = pair;
            legs.push_back(c);
        }
    }
    gait.init(legs, LegGaitRules{});
    const LegGait::Ground flat = [](LegVec near, LegVec& out) {
        out = near;
        out.z = 0.0f;
        return true;
    };
    LegFrame stand;
    stand.at = {3.0f, 0.0f, 0.0f};
    const LegGait::Hole hole{{0.0f, 0.0f, 0.0f}, 2.0f, 1.6f, 1.6f, 0.8f};
    std::vector<LegVec> was;
    for (int i = 0; i <= 240; ++i) {
        gait.climb(static_cast<float>(i) / 240.0f, stand, hole, flat);
        std::vector<LegVec> now;
        for (size_t leg = 0; leg < gait.count(); ++leg) {
            const LegFoot& f = gait.foot(leg);
            now.push_back(f.at);
            if (f.swing < 0.0f) {  // one that holds is on the ground, and not in the hole
                CHECK(f.at.z == doctest::Approx(0.0f));
                CHECK(std::hypot(f.at.x, f.at.y) > 2.0f);
            }
            if (!was.empty()) {
                const LegVec d = f.at - was[leg];
                CHECK(std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) < 0.30f);
            }
        }
        was = now;
    }
    for (size_t leg = 0; leg < gait.count(); ++leg) {
        CHECK(gait.foot(leg).at.x == doctest::Approx(3.0f + legs[leg].rest.back().x));
        CHECK(gait.foot(leg).at.y == doctest::Approx(legs[leg].rest.back().y));
    }
}

TEST_CASE("void rift: what it is told to bring climbs out, hunts, and it shuts") {
    RiftWorld w;
    const Entity target = w.person({90, 64, 0});
    w.open(64.5f, 64.5f, riftWish("Clatter", 170.0f));  // two of them
    const RiftSpec* spec = w.sim->rifts().spec("VoidRift");
    CHECK(spec != nullptr);
    if (!(spec != nullptr)) {
        return;
    }
    CHECK(w.climbing().empty());
    size_t most = 0;
    int out = 0;
    float lastShare = -1.0f;
    for (int i = 0; i < 900 && !w.sim->rifts().all().empty(); ++i) {
        w.sim->step();
        const std::vector<Entity> now = w.climbing();
        most = std::max(most, now.size());
        for (const Entity e : now) {
            CHECK(!w.reg().all_of<Fighter>(e));  // it only climbs
            CHECK(w.sim->rifts().liftOf(e) < 0.12f);
        }
        if (!now.empty()) {
            const float share = w.sim->rifts().shareOf(now.front());
            if (lastShare < 0.0f) {
                CHECK(w.sim->rifts().liftOf(now.front()) < -0.5f);  // out of sight at first
            }
            lastShare = share;
        }
    }
    CHECK(most >= 1);
    CHECK(w.sim->rifts().all().empty());
    for (const auto [e, thing, fighter] : w.reg().view<const Thing, const Fighter>().each()) {
        (void)fighter;
        if (thing.def == riftDefs()->idOf("Things", "Clatter")) {
            ++out;
            CHECK(w.sim->fighters().factionOf(e) == w.sim->raids().factionId("Haunts"));
        }
    }
    CHECK(out == 2);
    (void)target;
}

TEST_CASE("void rift: one that is killed on the way falls back in") {
    RiftWorld w;
    w.person({100, 64, 0});
    w.open(64.5f, 64.5f, riftWish("PartyCradle", 360.0f));
    for (int i = 0; i < 200 && w.climbing().empty(); ++i) {
        w.sim->step();
    }
    CHECK(w.climbing().size() == 1);
    if (!(w.climbing().size() == 1)) {
        return;
    }
    const Entity it = w.climbing().front();
    for (int i = 0; i < 20; ++i) {
        w.sim->step();
    }
    w.reg().get<Health>(it).dead = true;
    for (int i = 0; i < 30; ++i) {
        w.sim->step();
    }
    CHECK((!w.reg().valid(it) || !w.sim->things().spawned(it)));
}

TEST_CASE("void rift: anybody may open one, for their own side; the miasma slows only the others") {
    RiftWorld w;
    const Entity caster = w.person({52, 64, 0});
    const FactionId own = w.sim->fighters().sideOf(caster);
    RiftSystem::Wish wish = riftWish("Undertow", 420.0f);
    wish.hole = 2.4f;
    wish.seconds = 8.0f;
    w.open(64.5f, 64.5f, wish, own, caster);
    CHECK(w.sim->rifts().all().size() == 1);
    if (!(w.sim->rifts().all().size() == 1)) {
        return;
    }
    CHECK(w.sim->rifts().all().front().caster == caster);
    CHECK(w.sim->rifts().all().front().reach == doctest::Approx(9.0f));
    for (int i = 0; i < 100; ++i) {
        w.sim->step();
    }
    const Entity foe = w.sim->things().spawn("Human", {60, 64, 0});
    w.reg().emplace_or_replace<Faction>(foe, Faction{w.sim->raids().factionId("Haunts")});
    CHECK(w.sim->rifts().moveFactor(foe) < 0.99f);
    w.reg().get<Position>(caster) = Position{60.5f, 64.5f, 0};
    CHECK(w.sim->rifts().moveFactor(caster) == doctest::Approx(1.0f));
    Entity out = kNoEntity;
    for (const Entity e : w.climbing()) {
        out = e;
    }
    CHECK(out != kNoEntity);
    if (!(out != kNoEntity)) {
        return;
    }
    for (int i = 0; i < 120; ++i) {
        w.sim->step();
    }
    CHECK(w.reg().valid(out));
    if (!(w.reg().valid(out))) {
        return;
    }
    CHECK(w.sim->fighters().sideOf(out) == own);
}

TEST_CASE("void rift: no room, no rift; walls keep the miasma in") {
    RiftWorld w;
    std::string why;
    CHECK(w.sim->rifts().open("VoidRift", 0.5f, 0.5f, 0, kNoEntity, 1, {}, why) == 0);
    CHECK(!why.empty());
    CHECK(w.sim->rifts().open("NoSuchRift", 64.0f, 64.0f, 0, kNoEntity, 1, {}, why) == 0);
    for (int y = 50; y < 80; ++y) {
        w.sim->things().spawn("Wall", {69, y, 0});
    }
    w.open(64.5f, 64.5f, riftWish("Clatter", 85.0f));
    const Rift& r = w.sim->rifts().all().front();
    CHECK(r.holds(68, 64));
    CHECK(!r.holds(70, 64));
    CHECK(r.holds(59, 64));
}

TEST_CASE("void rift: the event opens one near the colony, by day, and in the developer menu where it is told") {
    RiftWorld w;
    w.person({64, 64, 0});
    FireIncidentCommand fire;
    fire.incident = "VoidRift";
    fire.points = 900.0f;
    w.sim->submit(fire);
    w.sim->step();
    CHECK(w.sim->rifts().all().size() == 1);
    if (!(w.sim->rifts().all().size() == 1)) {
        return;
    }
    const Rift& r = w.sim->rifts().all().front();
    const float d = std::hypot(r.x - 64.5f, r.y - 64.5f);
    CHECK(d > 15.0f);
    CHECK(d < 44.0f);
    CHECK(r.points == doctest::Approx(900.0f));
}

TEST_CASE("void rift: saved half way out it goes on the same") {
    RiftWorld w;
    w.person({92, 64, 0});
    w.open(64.5f, 64.5f, riftWish("PartyCradle", 720.0f));
    for (int i = 0; i < 100; ++i) {
        w.sim->step();
    }
    CHECK(!w.climbing().empty());
    if (!(!w.climbing().empty())) {
        return;
    }
    SaveLoadResult loaded = loadSim(saveSim(*w.sim), riftDefs());
    CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
    if (loaded.sim == nullptr) {
        return;
    }
    Sim* again = loaded.sim.get();
    CHECK(again->stateHash() == w.sim->stateHash());
    for (int i = 0; i < 200; ++i) {
        w.sim->step();
        again->step();
    }
    CHECK(again->stateHash() == w.sim->stateHash());
}

TEST_CASE("void rift: the picture has the hole and whoever is climbing") {
    RiftWorld w;
    w.person({92, 64, 0});
    w.open(64.5f, 64.5f, riftWish("Undertow", 420.0f));
    for (int i = 0; i < 90; ++i) {
        w.sim->step();
    }
    Snapshot s;
    w.sim->writeSnapshot(s);
    CHECK(s.rifts.size() == 1);
    if (!(s.rifts.size() == 1)) {
        return;
    }
    CHECK(s.rifts.front().open == doctest::Approx(1.0f));
    CHECK(s.rifts.front().def.valid());
    int seen = 0;
    for (const ThingView& v : s.things) {
        if (v.rising.share >= 0.0f) {
            ++seen;
            CHECK(v.rising.hole == doctest::Approx(2.0f));
            CHECK(v.rising.away > 3.5f);
        }
    }
    CHECK(seen == 1);
}

TEST_CASE("hive breach: two holes never run into each other, and it has a light of its own") {
    RiftWorld w;
    const FactionId side = w.sim->raids().factionId("Chitinid");
    const RiftSpec* spec = w.sim->rifts().spec("HiveBreach");
    CHECK(spec != nullptr);
    if (spec == nullptr) {
        return;
    }
    RiftSystem::Wish wish;
    wish.points = 400.0f;
    for (uint64_t pick = 1; pick <= 3; ++pick) {
        CellPos where;
        std::string why;
        const bool room = w.sim->rifts().place(CellPos{64, 64, 0}, spec->hole, 4.0f, 11.0f, pick, where);
        CHECK(room);
        CHECK_MESSAGE(w.sim->rifts().open("HiveBreach", static_cast<float>(where.x) + 0.5f, static_cast<float>(where.y) + 0.5f, 0, kNoEntity, side, wish, why) != 0, why);
    }
    const auto& all = w.sim->rifts().all();
    CHECK(all.size() == 3);
    for (const Rift& a : all) {
        for (const Rift& b : all) {
            CHECK((a.id == b.id || std::hypot(a.x - b.x, a.y - b.y) >= 2.0f * spec->hole));
        }
    }
    Snapshot snap;
    w.sim->writeSnapshot(snap);
    CHECK(snap.rifts.size() == 3);
    CHECK(snap.rifts.front().light[0] > snap.rifts.front().light[2]);
    for (int i = 0; i < 1500; ++i) {
        w.sim->step();
    }
    int out = 0;
    for (const auto [e, thing, fighter] : w.reg().view<const Thing, const Fighter>().each()) {
        (void)thing;
        (void)fighter;
        out += w.sim->fighters().factionOf(e) == side ? 1 : 0;
    }
    CHECK(out >= 3);
}
