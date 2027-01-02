// The Serpentrix and the Buteos (docs/design/serpentrix.md, buteos.md): wings of skin and wings of feathers on people with
// ordinary feet, how those feet come down, and a tail that flies along.
#include "ColonySim/Apparel.h"
#include "ColonySim/ArmsHold.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Flight.h"
#include "ColonySim/FlightPose.h"
#include "ColonySim/GearShown.h"
#include "ColonySim/Genes.h"
#include "ColonySim/Glide.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Random.h"
#include "ColonySim/RestPose.h"
#include "ColonySim/Save.h"
#include "ColonySim/Thrown.h"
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

// Both legs broken: down, and not dying of it.
void wingRaceCripple(Sim& sim, Entity pawn) {
    const std::vector<std::string> parts = sim.health().partLabels(sim.things().registry().get<Thing>(pawn).def);
    Rng rng(5);
    const DefId blunt = sim.health().damageTypeId("Blunt");
    for (int round = 0; round < 40 && !sim.health().incapacitated(pawn); ++round) {
        for (int i = 0; i < static_cast<int>(parts.size()); ++i) {
            if (parts[static_cast<size_t>(i)].find("leg") != std::string::npos) {
                sim.health().applyDamage(pawn, blunt, 6.0f, i, rng);
            }
        }
    }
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
    in.bank = 0.6f * over(1.0f, 1.5f) * (1.0f - over(2.7f, 3.2f));
    if (t >= 9.0f) {
        in = FlightPoseIn{};
        in.phase = FlightPhase::Ground;
        in.lift = in.spread = 0.0f;
    }
    in.human = true;
    in.wings = wings;
    in.tail = wings == WingKind::Leather ? 1.0f : 0.0f;
    return in;
}

// Two bodies as rounded limbs: enough of them to say whether one goes through the other.
struct WingRaceLimb {
    PoseVec a;
    PoseVec b;
    float thick = 0.0f;
};

PoseVec wingRaceMix(const PoseVec& a, const PoseVec& b, float t) { return PoseVec{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}; }

float wingRaceGap(const WingRaceLimb& a, const WingRaceLimb& b) {
    float least = 9.0f;
    for (int i = 0; i <= 10; ++i) {
        const PoseVec p = wingRaceMix(a.a, a.b, static_cast<float>(i) * 0.1f);
        for (int k = 0; k <= 10; ++k) {
            least = std::min(least, wingRaceFar(p, wingRaceMix(b.a, b.b, static_cast<float>(k) * 0.1f)));
        }
    }
    return least - a.thick - b.thick;
}

using WingRaceJoints = std::array<PoseVec, kPoseBones>;

WingRaceJoints wingRaceJoints(const std::array<PoseTurn, kPoseBones>& bone, const PoseVec& hips, float size) {
    WingRaceJoints at{};
    at[0] = hips;
    for (int i = 1; i < kPoseBones; ++i) {
        const int parent = poseBoneParent(i);
        const PoseVec here = FlightPoser::jointAtRest(i);
        const PoseVec there = FlightPoser::jointAtRest(parent);
        const PoseVec step = bone[static_cast<size_t>(parent)].turn(PoseVec{here.x - there.x, here.y - there.y, here.z - there.z});
        const PoseVec& from = at[static_cast<size_t>(parent)];
        at[static_cast<size_t>(i)] = PoseVec{from.x + step.x * size, from.y + step.y * size, from.z + step.z * size};
    }
    return at;
}

std::vector<WingRaceLimb> wingRaceBody(const WingRaceJoints& at, const std::array<PoseTurn, kPoseBones>& bone, const HoldBody& body) {
    std::vector<WingRaceLimb> limbs;
    const float thick = body.size * body.girth;
    for (const float way : {-0.07f, 0.07f}) {
        const PoseVec low = bone[0].turn(PoseVec{way * thick, 0.0f, 0.0f});
        const PoseVec high = bone[3].turn(PoseVec{way * thick, -0.040f * thick, 0.0f});
        const PoseVec top = bone[3].turn(PoseVec{way * thick, -0.045f * thick, 0.16f * body.size});
        const PoseVec hips{at[0].x + low.x, at[0].y + low.y, at[0].z + low.z};
        const PoseVec ribs{at[3].x + high.x, at[3].y + high.y, at[3].z + high.z};
        limbs.push_back({hips, ribs, 0.10f * thick});
        limbs.push_back({ribs, PoseVec{at[3].x + top.x, at[3].y + top.y, at[3].z + top.z}, 0.10f * thick});
    }
    const auto limb = [&](size_t a, size_t b, float round) { limbs.push_back({at[a], at[b], round * thick}); };
    for (const size_t leg : {size_t{10}, size_t{18}}) {
        limb(leg, leg + 1, 0.065f);
        limb(leg + 1, leg + 2, 0.045f);
    }
    for (const size_t arm : {size_t{7}, size_t{15}}) {
        limb(arm, arm + 1, 0.042f);
        limb(arm + 1, arm + 2, 0.034f);
    }
    return limbs;
}

// How somebody lies who is to be taken up: 0 flat on the back already, 1 on the face with a leg drawn up, 2 curled up on the side.
// The head `yaw` radians round from straight away from the carrier.
HoldFrom wingRaceLies(int how, float yaw, float size) {
    const auto about = [](float x, float y, float z, float angle) {
        return PoseTurn{x * std::sin(angle * 0.5f), y * std::sin(angle * 0.5f), z * std::sin(angle * 0.5f), std::cos(angle * 0.5f)};
    };
    std::array<PoseTurn, kPoseBones> bone{};
    const PoseTurn round = about(0.0f, 0.0f, 1.0f, yaw);
    if (how == 0) {
        bone[0] = round * about(0.0f, 0.0f, 1.0f, 3.14159f) * about(1.0f, 0.0f, 0.0f, -1.5708f);
    } else if (how == 1) {
        bone[0] = round * about(1.0f, 0.0f, 0.0f, 1.5708f);
        bone[5] = about(0.0f, 0.0f, 1.0f, 0.9f);
        bone[7] = about(0.0f, 1.0f, 0.0f, -1.9f);
        bone[10] = about(0.0f, 1.0f, 0.0f, -0.75f) * about(0.0f, 0.0f, 1.0f, 1.4f);
        bone[11] = about(1.0f, 0.0f, 0.0f, 1.2f);
        bone[12] = bone[20] = about(1.0f, 0.0f, 0.0f, 0.6f);
    } else {
        bone[0] = round * about(1.0f, 0.0f, 0.0f, -1.5708f) * about(0.0f, 0.0f, 1.0f, 1.45f);
        for (const size_t spine : {size_t{1}, size_t{2}, size_t{3}, size_t{4}, size_t{5}}) {
            bone[spine] = about(1.0f, 0.0f, 0.0f, 0.22f);
        }
        bone[7] = about(0.0f, 1.0f, 0.0f, -0.5f) * about(1.0f, 0.0f, 0.0f, -0.75f);
        bone[15] = about(0.0f, 1.0f, 0.0f, -0.5f) * about(1.0f, 0.0f, 0.0f, -0.8f);
        bone[8] = bone[16] = about(1.0f, 0.0f, 0.0f, -0.5f);
        bone[10] = about(1.0f, 0.0f, 0.0f, -1.5f);
        bone[18] = about(1.0f, 0.0f, 0.0f, -1.1f);
        bone[11] = about(1.0f, 0.0f, 0.0f, 1.7f);
        bone[19] = about(1.0f, 0.0f, 0.0f, 1.4f);
    }
    for (int i = 1; i < kPoseBones; ++i) {
        bone[static_cast<size_t>(i)] = bone[static_cast<size_t>(poseBoneParent(i))] * bone[static_cast<size_t>(i)];
    }
    HoldFrom from;
    from.lay(bone, PoseVec{0.1f, -0.75f, (how == 2 ? 0.17f : 0.125f) * size}, size);
    return from;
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
        wingRaceCripple(*sim, prey);  // one who is only stunned may kick free in the air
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
        for (int i = 1; i < rules.armsSteps - 1; ++i) {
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
        while (sim->time().steps < taken + rules.armsSteps + 1) {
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

TEST_CASE("wing races: the tail hangs low, clear of the whole wingbeat, the legs and the ground, in turns, take-off and landing") {
    const DefDatabase defs;
    const FlightPoser poser(defs);
    constexpr float kFrame = 1.0f / 60.0f;
    constexpr int kLinks = 7;
    float wings = 9.0f;
    float legs = 9.0f;
    float ground = 9.0f;
    float low = 0.0f;
    int flown = 0;
    for (const bool hop : {false, true}) {
        FlightFlow flow;
        flow.start(7u);
        FlightTail tail;
        tail.start();
        for (int i = 0; i < 12 * 60; ++i) {
            const float t = static_cast<float>(i) * kFrame;
            FlightPoseIn in = wingRaceShown(t, WingKind::Leather);
            if (hop && t < 2.5f) {
                // Stands, then leaps and climbs.
                in.bank = in.slope = 0.0f;
                in.phase = t < 1.0f ? FlightPhase::Ground : FlightPhase::TakeOff;
                in.seconds = t < 1.0f ? t + 5.0f : t - 1.0f;
                in.lift = t < 1.3f ? 0.0f : 6.0f * (t - 1.3f) * (t - 1.3f);
                in.pitch = 0.1f;
                in.flap = t < 1.0f ? 0.0f : 1.0f;
                in.slope = t < 1.3f ? 0.0f : 0.8f;
            }
            flow.follow(in, kFrame);
            FlightPose pose;
            poser.pose(in, pose);
            flow.settle(in, pose, kFrame);
            tail.step(in, pose, kLinks, kFrame);
            const WingRaceJoints at = wingRaceJoints(pose.bone, pose.hips, 1.0f);
            PoseVec joint = FlightTail::root(pose);
            float gone = 0.0f;
            float whole = 0.0f;
            for (int k = 0; k < kLinks; ++k) {
                whole += FlightTail::linkLength(k, kLinks);
            }
            for (int k = 0; k < kLinks; ++k) {
                const float reach = FlightTail::linkLength(k, kLinks);
                const PoseVec& way = tail.way(k);
                const PoseVec next{joint.x + way.x * reach, joint.y + way.y * reach, joint.z + way.z * reach};
                const WingRaceLimb part{joint, next, FlightTail::thickness((gone + 0.5f * reach) / whole)};
                if (k > 0) {
                    for (const size_t leg : {size_t{10}, size_t{18}}) {
                        legs = std::min(legs, wingRaceGap(part, {at[leg], at[leg + 1], 0.055f}));
                        legs = std::min(legs, wingRaceGap(part, {at[leg + 1], at[leg + 2], 0.04f}));
                    }
                    for (int side = 0; side < 2; ++side) {
                        const WingPose& wing = pose.wing[static_cast<size_t>(side)];
                        const auto seat = [&](size_t bone) {
                            const PoseVec& p = wing.at[bone];
                            const PoseVec out = pose.bone[3].turn(PoseVec{(side == 0 ? 1.0f : -1.0f) * (p.x + 0.055f), p.y + 0.105f, p.z + 0.115f});
                            return PoseVec{at[3].x + out.x, at[3].y + out.y, at[3].z + out.z};
                        };
                        for (size_t g = 0; g < 8; ++g) {
                            wings = std::min(wings, wingRaceGap(part, {seat(3 + g), seat(11 + g), 0.0f}));
                        }
                    }
                }
                ground = std::min(ground, next.z + in.lift);
                joint = next;
                gone += reach;
            }
            if (t > 3.2f && t < 5.0f) {
                low += joint.z - pose.hips.z;
                ++flown;
            }
        }
    }
    MESSAGE("the tail keeps ", wings, " m off the wings, ", legs, " off the legs, ", ground, " off the ground; in flight its tip is ", low / static_cast<float>(flown), " under the hips");
    CHECK(wings > 0.0f);
    CHECK(legs > 0.0f);
    CHECK(ground > 0.0f);
    CHECK(low / static_cast<float>(flown) < -0.35f);
}

TEST_CASE("wing races: held in both arms nobody goes through anybody, whoever is small and whoever is huge, from the ground up and down again") {
    const DefDatabase defs;
    const FlightPoser poser(defs);
    constexpr float kFrame = 1.0f / 60.0f;
    const std::array<std::array<HoldBody, 2>, 6> pairs{{{{{1.0f, 1.0f}, {1.0f, 1.0f}}},
                                                        {{{0.82f, 1.0f}, {1.25f, 1.4f}}},
                                                        {{{0.82f, 0.8f}, {0.82f, 1.0f}}},
                                                        {{{1.2f, 1.3f}, {0.82f, 0.8f}}},
                                                        {{{1.2f, 1.4f}, {1.25f, 1.4f}}},
                                                        {{{1.0f, 1.3f}, {1.0f, 1.3f}}}}};
    for (size_t n = 0; n < pairs.size(); ++n) {
        const auto& pair = pairs[n];
        // Lying any way: flat, on the face, curled up; the head to either side.
        const float size = pair[1].size / pair[0].size;
        HoldFrom lay = wingRaceLies(static_cast<int>(n % 3), n % 2 == 0 ? 1.3f : -1.3f, size);
        const bool toRight = (n % 2 != 0) != (n % 3 == 2);
        CHECK(lay.mirrored == toRight);
        FlightFlow flow;
        flow.start(3u);
        HoldSway limbs;
        float past = -9.0f;
        float swings = 0.0f;
        float under = 9.0f;
        float before2 = 0.0f;
        float least = 9.0f;
        float misses = 0.0f;
        float jump = 0.0f;
        WingRaceJoints before{};
        for (int i = 0; i < 640; ++i) {
            const float t = static_cast<float>(i) * kFrame - 1.4f;  // from -1.4 on it kneels, eases them flat and takes them up
            const auto over = [t](float from, float to) {
                const float u = std::clamp((t - from) / (to - from), 0.0f, 1.0f);
                return u * u * (3.0f - 2.0f * u);
            };
            FlightPoseIn in;
            in.human = true;
            in.wings = WingKind::Leather;
            in.self = pair[0];
            in.held = pair[1];
            in.holds = t < 7.4f ? std::max(0.001f, std::clamp((t + 1.4f) / 2.6f, 0.0f, 1.0f)) : std::max(0.001f, 1.0f - std::clamp((t - 7.4f) / 1.6f, 0.0f, 1.0f));
            in.from = &lay;
            lay.eased = lay.eased || in.holds >= 1.0f;
            if (t < 1.6f || t >= 7.0f) {
                in.phase = FlightPhase::Ground;
                in.seconds = t < 1.6f ? 9.0f + t : t - 7.0f;
                in.lift = in.spread = 0.0f;
                in.pitch = 0.1f;
            } else if (t < 5.0f) {
                in.phase = t < 2.8f ? FlightPhase::TakeOff : FlightPhase::Fly;
                in.seconds = t - 1.6f;
                in.lift = 4.0f * over(1.9f, 4.6f);
                in.flap = 1.0f;
                in.slope = 0.6f * (1.0f - over(3.2f, 4.4f));
                in.pitch = 0.1f + 0.7f * over(2.2f, 4.2f);
                in.bank = 0.35f * std::sin((t - 1.6f) * 2.0f) * over(2.6f, 3.4f);
            } else {
                in.phase = FlightPhase::Land;
                in.seconds = t - 5.0f;
                in.lift = 4.0f * (1.0f - over(5.0f, 7.0f));
                in.flap = 0.8f;
                in.slope = -0.4f;
                in.pitch = 0.9f;
            }
            flow.follow(in, kFrame);
            FlightPose pose;
            poser.pose(in, pose);
            flow.settle(in, pose, kFrame);
            const WingRaceJoints mine = wingRaceJoints(pose.bone, pose.hips, 1.0f);
            ArmsHold hold;
            armsHold(HoldChest{pose.bone[3], mine[3]}, in.self, in.held, in.holds, -in.lift, in.time, 1.0f, &lay, hold);
            const ArmsHold stiff = hold;
            const float ahead = 5.0f * over(2.0f, 4.0f) * (1.0f - over(5.0f, 7.0f)) * kFrame;
            limbs.step(PoseVec{0.0f, -ahead, i == 0 ? 0.0f : in.lift - before2}, 0.0f, -in.lift, 1.0f, kFrame, hold);
            before2 = in.lift;
            const WingRaceJoints theirs = wingRaceJoints(hold.bone, hold.hips, hold.size);
            CHECK(wingRaceFar(hold.joint(20), theirs[20]) < 1.0e-3f);
            if (in.holds < 0.001f + 1.0e-6f && !lay.eased) {
                CHECK(wingRaceFar(stiff.joint(20), wingRaceJoints(lay.bone, lay.hips, size)[20]) < 0.01f);  // no pop out of how they lay
            }
            for (size_t k = 0; k < theirs.size(); ++k) {
                under = std::min(under, theirs[k].z + in.lift);
            }
            if (lay.eased && in.holds >= 1.0f) {
                for (const size_t shin : {size_t{12}, size_t{9}, size_t{17}, size_t{20}}) {
                    swings = std::max(swings, wingRaceFar(theirs[shin], stiff.joint(static_cast<int>(shin))));
                }
            }
            if (in.holds > 0.60f && in.lift < 0.01f) {
                // Palms flat on them, and no fingertip out at the far side of the back or up between the legs.
                for (size_t hand = 0; hand < 2; ++hand) {
                    const PoseTurn& turn = pose.bone[hand == 0 ? 9 : 17];
                    const PoseVec& at = mine[hand == 0 ? 9 : 17];
                    const PoseVec tip = turn.turn(PoseVec{hand == 0 ? 0.055f : -0.055f, -0.111f, -0.105f});
                    const PoseVec looks = turn.turn(PoseVec{hand == 0 ? -0.821f : 0.821f, 0.121f, -0.557f});
                    const PoseVec& palm = hold.palm[hand];
                    if (in.holds > 0.80f) {
                        CHECK(looks.x * palm.x + looks.y * palm.y + looks.z * palm.z > 0.9f);
                    }
                    const PoseVec far = hand == 0 ? stiff.joint(7) : stiff.joint(11);
                    const PoseVec farther = hand == 0 ? stiff.joint(15) : stiff.joint(19);
                    const auto out = [&](const PoseVec& v) { return v.x * hold.away.x + v.y * hold.away.y + v.z * hold.away.z; };
                    const PoseVec end{at.x + tip.x, at.y + tip.y, at.z + tip.z};
                    past = std::max(past, out(end) - std::max(out(far), out(farther)));
                }
            }
            if (in.holds > (lay.eased ? 0.02f : kHoldFlat)) {
                const std::vector<WingRaceLimb> one = wingRaceBody(mine, pose.bone, HoldBody{1.0f, pair[0].girth});
                const std::vector<WingRaceLimb> other = wingRaceBody(theirs, hold.bone, HoldBody{hold.size, pair[1].girth});
                for (const WingRaceLimb& a : one) {
                    for (const WingRaceLimb& b : other) {
                        least = std::min(least, wingRaceGap(a, b));
                    }
                }
            }
            if (in.holds > 0.50f) {
                misses = std::max({misses, wingRaceFar(mine[9], hold.wrist[0]), wingRaceFar(mine[17], hold.wrist[1])});
            }
            if (i > 0) {
                for (size_t k = 0; k < theirs.size(); ++k) {
                    PoseVec was = before[k];
                    was.z -= in.lift;
                    jump = std::max(jump, wingRaceFar(theirs[k], was));
                }
            }
            for (size_t k = 0; k < theirs.size(); ++k) {
                before[k] = theirs[k];
                before[k].z += in.lift;
            }
        }
        MESSAGE("carrier ", pair[0].size, " x", pair[0].girth, ", held ", pair[1].size, " x", pair[1].girth, ": least gap ", least, ", hands miss by ", misses,
                ", most ", jump, " a frame, fingers ", past, " past the far side, limbs swing ", swings, ", lowest ", under);
        CHECK(least > -0.07f);  // the forearms lie close under the back and the thighs, and flesh gives
        CHECK(misses < 0.04f);  // from the moment they lie flat
        CHECK(past < 0.05f);
        CHECK(swings > 0.06f);
        CHECK(swings < 0.40f * std::max(1.0f, size));
        CHECK(under > -0.02f);
        CHECK(jump < 0.14f * std::max(1.0f, size));  // the crouch before the leap; more would be a pop
    }
}

TEST_CASE("wing races: one impid in four is born with leather wings, flies with them, and keeps them through a load") {
    const auto defs = wingRaceDefs();
    int winged = 0;
    for (uint64_t seed = 0; seed < 2000; ++seed) {
        winged += lineageSometimesGene(*defs, "Emberkin", splitMix64(seed)).empty() ? 0 : 1;
        CHECK(lineageSometimesGene(*defs, "Baseline", splitMix64(seed)).empty());
    }
    CHECK(winged > 420);
    CHECK(winged < 580);

    const std::unique_ptr<Sim> made = std::make_unique<Sim>(SimSettings{7, 160, 0, 0, true}, defs);
    Sim& sim = *made;
    int seen = 0;
    Entity one = kNoEntity;
    for (int i = 0; i < 24; ++i) {
        const Entity e = wingRacePerson(sim, "Emberkin", (i & 1) != 0, 40.5f + static_cast<float>(i % 6) * 2.0f, 80.5f + static_cast<float>(i / 6) * 2.0f);
        WING_RACE_REQUIRE(e != kNoEntity);
        const ExtraGenes* extra = sim.things().registry().try_get<ExtraGenes>(e);
        const bool wings = extra != nullptr && ownWings(*defs, *extra);
        CHECK(sim.flight().canFly(e) == wings);  // the wings are the gene, and the gene is the flight
        seen += wings ? 1 : 0;
        one = wings ? e : one;
    }
    CHECK(seen > 0);
    CHECK(seen < 24);
    WING_RACE_REQUIRE(one != kNoEntity);
    SaveLoadResult back = loadSim(saveSim(sim), defs);
    WING_RACE_REQUIRE(back.sim != nullptr);
    CHECK(back.sim->flight().canFly(one));
    // Another lineage has no use for the gene.
    sim.submit(SetLineageCommand{one, "Baseline"});
    sim.step();
    CHECK(sim.things().registry().try_get<ExtraGenes>(one) == nullptr);
    CHECK_FALSE(sim.flight().canFly(one));
}
