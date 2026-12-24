// The Serpentrix and the Buteos (docs/design/serpentrix.md, buteos.md): wings of skin and wings of feathers on people with
// ordinary feet, how those feet come down, and a tail that flies along.
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flight.h"
#include "ColonySim/FlightPose.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Melee.h"
#include "ColonySim/RestPose.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define WING_RACE_REQUIRE(...)                              \
    do {                                                    \
        const bool raceOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(raceOk, #__VA_ARGS__);                \
        if (!raceOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> wingRaceDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        CHECK(DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors));
        return db;
    }();
    return defs;
}

Entity wingRacePerson(Sim& sim, const char* lineage, bool female, float x, float y) {
    const Entity e = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    if (e == kNoEntity) {
        return e;
    }
    entt::registry& reg = sim.things().registry();
    reg.get_or_emplace<Colonist>(e).female = female;
    reg.get_or_emplace<PawnLooks>(e).female = female;
    if (lineage) {
        sim.submit(SetLineageCommand{e, lineage});
        sim.step();
    }
    return e;
}

float wingRaceFar(const PoseVec& a, const PoseVec& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

float wingRaceApart(const PoseTurn& a, const PoseTurn& b) {
    const float d = std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
    return 2.0f * std::acos(std::min(d, 1.0f));
}

// A flight and a landing on a person's feet, as the sim shows them: down at 9 s.
FlightPoseIn wingRaceShown(float t, WingKind wings) {
    const auto over = [t](float from, float to) { return std::clamp((t - from) / (to - from), 0.0f, 1.0f); };
    FlightPoseIn in;
    in.phase = t < 5.0f ? FlightPhase::Fly : FlightPhase::Land;
    in.seconds = t < 5.0f ? t : t - 5.0f;
    in.lift = 12.0f - 11.9f * over(5.0f, 9.0f);
    in.flap = 0.8f;
    in.beat = std::fmod(t * 2.4f, 1.0f);
    in.pitch = 1.2f - 1.1f * over(4.0f, 7.0f);
    in.slope = t > 5.0f ? -0.5f : 0.0f;
    in.bank = t > 1.0f && t < 3.0f ? 0.6f : 0.0f;
    if (t >= 9.0f) {
        in = FlightPoseIn{};
        in.phase = FlightPhase::Ground;
        in.lift = in.spread = 0.0f;
    }
    in.human = true;
    in.wings = wings;
    return in;
}

}  // namespace

TEST_CASE("wing races: the Serpentrix are women and men with a snake's head and leather wings, the Buteos women with feathers") {
    const auto defs = wingRaceDefs();
    const Def* serpent = lineageGeneWith(*defs, *defs->find("Lineages", "Serpentrix"), "visual.wings");
    const Def* buteos = lineageGeneWith(*defs, *defs->find("Lineages", "Buteos"), "visual.wings");
    WING_RACE_REQUIRE((serpent != nullptr && buteos != nullptr));
    CHECK(serpent->text("visual.kin") == "Snake");
    CHECK(serpent->text("visual.wings") == "Leather");
    CHECK(buteos->text("visual.kin").empty());
    CHECK(buteos->text("visual.wings") == "Feathers");
    for (const bool female : {true, false}) {
        PawnLooks looks;
        std::string error;
        CHECK(generateLooks(*defs, 9, female, "Serpentrix", looks, error));
        CHECK(looks.lineage == "Serpentrix");
        CHECK(looks.female == female);
        CHECK(generateLooks(*defs, 9, female, "Buteos", looks, error));
        CHECK(looks.lineage == (female ? "Buteos" : "Baseline"));
    }
}

TEST_CASE("wing races: both fly and strike with a weapon, but ordinary feet grab and claw nobody") {
    for (const char* lineage : {"Serpentrix", "Buteos"}) {
        auto sim = std::make_unique<Sim>(SimSettings{7, 160, 0, 0, true}, wingRaceDefs());
        entt::registry& reg = sim->things().registry();
        const Entity e = wingRacePerson(*sim, lineage, true, 40.5f, 80.5f);
        const Entity prey = wingRacePerson(*sim, nullptr, false, 100.5f, 80.5f);
        WING_RACE_REQUIRE((e != kNoEntity && prey != kNoEntity));
        WING_RACE_REQUIRE(reg.all_of<PawnLooks>(e));
        CHECK(reg.get<PawnLooks>(e).lineage == lineage);
        CHECK(sim->flight().canFly(e));
        WING_RACE_REQUIRE(sim->flight().takeOff(e, 100.0f, 80.0f));
        for (int i = 0; i < 300 && sim->flight().of(e)->phase == FlightPhase::TakeOff; ++i) {
            sim->step();
        }
        WING_RACE_REQUIRE(sim->flight().aloft(e));
        reg.get<Flight>(e).stamina = 1.0f;
        reg.get_or_emplace<Melee>(prey).stunUntil = sim->time().steps + 600;
        CHECK_FALSE(sim->flight().dive(e, prey, FlightAttack::Grab));
        CHECK_FALSE(sim->flight().dive(e, prey, FlightAttack::Talons));
        CHECK_FALSE(sim->flight().take(e, prey, true));
        sim->stepMany(300);
        CHECK(sim->flight().lifts() == 0);
        CHECK_FALSE(sim->flight().carries(e, prey));
    }
}

TEST_CASE("wing races: whom they carry off they gather up standing, bear in their arms and lay down gently") {
    for (const char* lineage : {"Serpentrix", "Buteos"}) {
        CAPTURE(lineage);
        auto sim = std::make_unique<Sim>(SimSettings{7, 160, 0, 0, true}, wingRaceDefs());
        entt::registry& reg = sim->things().registry();
        const FlightRules& rules = sim->flight().rules();
        const Entity e = wingRacePerson(*sim, lineage, true, 40.5f, 80.5f);
        const Entity prey = wingRacePerson(*sim, nullptr, false, 90.5f, 80.5f);
        const Entity stands = wingRacePerson(*sim, nullptr, false, 90.5f, 90.5f);
        WING_RACE_REQUIRE((e != kNoEntity && prey != kNoEntity && stands != kNoEntity));
        WING_RACE_REQUIRE(sim->flight().takeOff(e, 100.0f, 80.0f));
        for (int i = 0; i < 300 && sim->flight().of(e)->phase == FlightPhase::TakeOff; ++i) {
            sim->step();
        }
        reg.get<Flight>(e).stamina = 1.0f;
        CHECK_FALSE(sim->flight().fetch(e, stands));  // on his feet: not him
        reg.get_or_emplace<Melee>(prey).stunUntil = sim->time().steps + 3000;
        WING_RACE_REQUIRE(sim->flight().fetch(e, prey));
        float x = reg.get<Position>(prey).x;
        float y = reg.get<Position>(prey).y;
        for (int i = 0; i < 1200 && !sim->flight().carries(e, prey); ++i) {
            sim->step();
        }
        WING_RACE_REQUIRE(sim->flight().carries(e, prey));
        CHECK_FALSE(sim->flight().aloft(e));  // standing on the ground
        CHECK(sim->flight().gripping(e));
        // Up from where they lay, without a jump, and nobody leaves the ground before the second is over.
        const int64_t taken = sim->time().steps;
        float z = 0.3f;
        for (int i = 1; i < rules.gripSteps; ++i) {
            sim->step();
            WING_RACE_REQUIRE((reg.valid(prey) && reg.all_of<Held>(prey)));
            const Position& at = reg.get<Position>(prey);
            CHECK(std::hypot(at.x - x, at.y - y) < 0.25f);
            CHECK(reg.get<Held>(prey).z - z < 0.08f);
            CHECK(reg.get<Held>(prey).z >= z - 1.0e-4f);
            x = at.x;
            y = at.y;
            z = reg.get<Held>(prey).z;
            CHECK_FALSE(sim->flight().canTakeOff(e));
        }
        while (sim->time().steps < taken + rules.gripSteps + 1) {
            sim->step();
        }
        if (!sim->flight().aloft(e)) {
            WING_RACE_REQUIRE(sim->flight().takeOff(e, 140.0f, 80.0f));
        }
        reg.get<Flight>(e).dropAt = sim->time().steps + 100000;
        // In the air they are in front of its chest, and it climbs slowly, but it climbs.
        float highest = 0.0f;
        for (int i = 0; i < 240 && sim->flight().carries(e, prey) && highest < 5.0f; ++i) {
            sim->flight().flyTo(e, 140.0f, 80.0f, 12.0f);
            sim->step();
            if (!sim->flight().carries(e, prey)) {
                break;
            }
            const Flight& f = *sim->flight().of(e);
            highest = std::max(highest, f.lift);
            CHECK(reg.get<Held>(prey).z - f.lift == doctest::Approx(sim->flight().specOf(e)->armsUp).epsilon(0.02));
            CHECK(std::hypot(reg.get<Position>(prey).x - reg.get<Position>(e).x, reg.get<Position>(prey).y - reg.get<Position>(e).y) < 0.45f);
        }
        CHECK(highest > 2.0f);
        // Down with them, and laid on the ground at its feet.
        for (int i = 0; i < 1500 && sim->flight().aloft(e); ++i) {
            sim->flight().land(e, 120.0f, 80.0f);
            if (Flight& f = reg.get<Flight>(e); f.prey == kNoEntity) {
                break;
            }
            reg.get<Flight>(e).stamina = 1.0f;
            sim->step();
        }
        WING_RACE_REQUIRE(sim->flight().carries(e, prey));
        sim->flight().putDown(e);
        CHECK(sim->flight().carries(e, prey));  // it takes its time
        z = reg.get<Held>(prey).z;
        for (int i = 0; i < 2 * rules.laySteps && sim->flight().carries(e, prey); ++i) {
            sim->step();
            if (reg.all_of<Held>(prey)) {
                CHECK(z - reg.get<Held>(prey).z < 0.08f);
                z = reg.get<Held>(prey).z;
            }
        }
        CHECK_FALSE(sim->flight().carries(e, prey));
        CHECK(z < 0.45f);
        CHECK_FALSE(reg.get<Health>(prey).dead);
    }
}

TEST_CASE("wing races: nothing goes on a back with wings, and nobody with wings hangs under a glider") {
    for (const char* lineage : {"Serpentrix", "Buteos", "Harpy"}) {
        CAPTURE(lineage);
        auto sim = std::make_unique<Sim>(SimSettings{7, 96, 0, 0, true}, wingRaceDefs());
        entt::registry& reg = sim->things().registry();
        const Entity winged = wingRacePerson(*sim, lineage, true, 40.5f, 40.5f);
        const Entity plain = wingRacePerson(*sim, nullptr, false, 50.5f, 40.5f);
        WING_RACE_REQUIRE((winged != kNoEntity && plain != kNoEntity));
        int packs = 0;
        for (uint32_t i = 0; i < wingRaceDefs()->size(); ++i) {
            const DefId id{i};
            const Def& def = wingRaceDefs()->get(id);
            if (!sim->combat().onBack(id)) {
                CHECK_FALSE((def.has("apparel") && def.has("visual.backProp")));  // whatever is drawn on the back counts
                continue;
            }
            ++packs;
            const Entity pack = sim->things().spawn(id, CellPos{45, 45, 0});
            WING_RACE_REQUIRE(pack != kNoEntity);
            std::string why;
            CHECK_FALSE(sim->combat().equip(winged, pack, &why));
            CHECK(why == "nothing goes on a back with wings");
            CHECK_FALSE(sim->apparel().wearableBy(winged, pack));
            CHECK(sim->combat().equip(plain, pack));
        }
        CHECK(packs >= 6);
        // One who grows wings with a pack on drops it.
        const Entity jet = sim->things().spawn("Apparel_PackJump", CellPos{50, 41, 0});
        WING_RACE_REQUIRE(sim->combat().equip(plain, jet));
        sim->submit(SetLineageCommand{plain, "Buteos"});
        reg.get<PawnLooks>(plain).female = true;
        sim->step();
        if (sim->combat().winged(plain)) {
            CHECK_FALSE(reg.all_of<EquippedBy>(jet));
            CHECK(sim->things().spawned(jet));
        }
        CHECK(sim->combat().winged(plain));
        // A glider in the bag stays there.
        const Entity glider = sim->things().spawn("Glider_Cloth", CellPos{41, 41, 0});
        WING_RACE_REQUIRE(glider != kNoEntity);
        sim->things().despawn(glider);
        reg.get_or_emplace<Gear>(winged).inventory.push_back(glider);
        reg.emplace_or_replace<EquippedBy>(glider, EquippedBy{winged});
        CHECK(sim->glide().gliderOf(winged) == kNoEntity);
    }
}

TEST_CASE("wing races: what they are good and bad at") {
    PawnGenes g;
    std::string error;
    CHECK(makeGenes(*wingRaceDefs(), "Serpentrix", g, error));
    CHECK(g.effects.darkVision);
    CHECK(g.effects.comfyMinC == doctest::Approx(10.0f));
    CHECK(g.effects.healthScale == doctest::Approx(0.9f));
    CHECK(geneStat(g, "toxicResistance", 0.0f) == doctest::Approx(0.5f));
    CHECK(makeGenes(*wingRaceDefs(), "Buteos", g, error));
    CHECK(g.effects.shootingAccuracy == doctest::Approx(1.1f));
    CHECK(g.effects.darkWorkSpeed == doctest::Approx(0.9f));
    CHECK(g.effects.healthScale == doctest::Approx(0.9f));
}

TEST_CASE("wing races: a person's feet reach down, land toes first, one after the other, and lie down softly") {
    const FlightPoser poser(*wingRaceDefs());
    constexpr float kFrame = 1.0f / 60.0f;
    for (const WingKind wings : {WingKind::Leather, WingKind::Feather}) {
        FlightFlow flow;
        flow.start(5);
        FlightPose before;
        float most = 0.0f;
        std::array<float, 2> flat{};
        float hung = 0.0f;
        float lowest = 9.0f;
        for (int i = 0; i <= 12 * 60; ++i) {
            const float t = static_cast<float>(i) * kFrame;
            FlightPoseIn in = wingRaceShown(t, wings);
            flow.follow(in, kFrame);
            FlightPose pose;
            poser.pose(in, pose);
            flow.settle(in, pose, kFrame);
            for (size_t side = 0; side < 2; ++side) {
                const size_t foot = static_cast<size_t>(side == 0 ? PoseBone::FootL : PoseBone::FootR);
                // Where the sole's front points: down in the air, level on the ground.
                const float toes = pose.bone[foot].turn(PoseVec{0.0f, -1.0f, 0.0f}).z;
                if (t > 8.0f && t < 8.9f) {
                    hung = std::min(hung, toes);
                }
                if (t >= 9.0f && flat[side] <= 0.0f && pose.bone[foot].turn(PoseVec{0.0f, 0.0f, 1.0f}).z > 0.995f) {
                    flat[side] = t;
                }
                if (i > 0) {
                    most = std::max(most, wingRaceApart(before.bone[foot], pose.bone[foot]));
                }
            }
            if (t >= 9.0f) {
                lowest = std::min(lowest, pose.hips.z);
            }
            before = pose;
        }
        MESSAGE("toes hang ", hung, ", soles flat at ", flat[0], " and ", flat[1], ", hips down to ", lowest, " of ", before.hips.z, ", most ", most, " rad a frame");
        CHECK(hung < -0.4f);                                // reaching for the ground, not held stiff
        CHECK(flat[0] > 9.1f);                              // the heels come down after the toes...
        CHECK(flat[1] > 9.1f);
        CHECK(std::fabs(flat[0] - flat[1]) > 0.05f);        // ...one foot, then the other
        CHECK(std::max(flat[0], flat[1]) < 11.0f);
        CHECK(lowest < before.hips.z - 0.05f);              // the knees take it
        CHECK(lowest > before.hips.z * 0.55f);              // and never a squat
        CHECK(most < 0.35f);
    }
}

TEST_CASE("wing races: a leather wing is its own shape, packs away without a jump and keeps off the seat") {
    CHECK(wingRaceFar(FlightPoser::wingAtRest(WingKind::Leather).at[kWingBones - 1], FlightPoser::wingAtRest(WingKind::Feather).at[kWingBones - 1]) > 0.05f);
    const RestPoseRules rules;
    WingRest rest;
    rest.setKind(WingKind::Leather);
    rest.start(WingRoom{}, rules);
    WingPose first;
    rest.pose(first);
    WingPose now = first;
    float worst = 0.0f;
    WingRoom seat;
    seat.packs = true;
    seat.below = 0.45f;
    seat.backed = true;
    for (int i = 0; i < 360; ++i) {
        rest.step(i < 180 ? seat : WingRoom{}, rules, 1.0f / 60.0f);
        WingPose next;
        rest.pose(next);
        for (size_t b = 0; b < kWingBones; ++b) {
            worst = std::max(worst, wingRaceFar(next.at[b], now.at[b]));
            const PoseTurn& q = next.turn[b];
            CHECK(std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w) == doctest::Approx(1.0f).epsilon(0.001));
        }
        now = next;
    }
    CHECK(worst < 0.09f);
    CHECK(wingRaceFar(now.at[kWingBones - 1], first.at[kWingBones - 1]) < 0.01f);
}

TEST_CASE("wing races: in the air the tail streams behind, sways without end, steers into a turn and hangs once she stands") {
    const FlightPoser poser(*wingRaceDefs());
    constexpr int kLinks = 7;
    constexpr float kFrame = 1.0f / 60.0f;
    FlightFlow flow;
    flow.start(5);
    FlightTail tail;
    tail.start();
    std::array<PoseVec, kLinks> before{};
    float jump = 0.0f;
    float left = 0.0f;
    float right = 0.0f;
    float turning = 0.0f;
    int turns = 0;
    float behind = 0.0f;
    for (int i = 0; i <= 12 * 60; ++i) {
        const float t = static_cast<float>(i) * kFrame;
        FlightPoseIn in = wingRaceShown(t, WingKind::Leather);
        flow.follow(in, kFrame);
        FlightPose pose;
        poser.pose(in, pose);
        flow.settle(in, pose, kFrame);
        tail.step(in, pose, kLinks, kFrame);
        for (int k = 0; k < kLinks; ++k) {
            const PoseVec& way = tail.way(k);
            CHECK(std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z) == doctest::Approx(1.0f).epsilon(0.01));
            if (i > 0) {
                jump = std::max(jump, wingRaceFar(way, before[static_cast<size_t>(k)]));
            }
            before[static_cast<size_t>(k)] = way;
        }
        const PoseVec& tip = tail.way(kLinks - 1);
        if (t > 3.8f && t < 5.0f) {
            left = std::max(left, tip.x);
            right = std::min(right, tip.x);
            behind = std::max(behind, tip.y);
        }
        if (t > 1.6f && t < 3.0f) {
            turning += tail.way(2).x;
            ++turns;
        }
    }
    MESSAGE("tip sways ", right, " to ", left, "; in a turn its root points ", turning / static_cast<float>(turns), "; most ", jump, " a frame; standing ", before[3].z);
    CHECK(left - right > 0.4f);
    CHECK(behind > 0.6f);
    CHECK(std::fabs(turning / static_cast<float>(turns)) > 0.05f);
    CHECK(jump < 0.15f);
    CHECK(before[3].z < -0.3f);
}
