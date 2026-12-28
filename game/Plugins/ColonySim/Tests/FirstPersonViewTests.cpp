#include <doctest.h>

#include "ColonySim/Defs.h"
#include "ColonySim/FirstPersonView.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace colony;
using arm::V3;

namespace {

// The cloud preview's 1.80 m man in his rest pose: the left arm, the right one is its mirror.
const V3 kFpTestArm[] = {{2.8, -2.4, 147.2}, {2.2, -20.3, 144.1}, {2.0, -37.4, 124.5}, {21.3, -51.1, 111.4}};
const V3 kFpTestFingers[4][4] = {{{32.2, -54.3, 107.3}, {34.6, -54.6, 105.6}, {36.6, -54.6, 103.8}, {38.7, -54.2, 101.6}},
                                 {{30.3, -56.2, 106.0}, {32.7, -57.0, 103.0}, {34.7, -57.3, 100.7}, {36.5, -57.2, 98.2}},
                                 {{28.3, -57.0, 105.1}, {30.0, -58.0, 102.3}, {31.6, -58.6, 99.9}, {32.9, -58.8, 97.3}},
                                 {{26.2, -57.2, 103.9}, {27.1, -57.8, 101.8}, {27.8, -58.1, 100.2}, {28.7, -58.3, 98.1}}};
const V3 kFpTestThumb[4] = {{26.4, -51.3, 110.8}, {28.8, -48.9, 109.9}, {32.4, -47.4, 108.5}, {34.9, -46.9, 106.6}};

fp::Rest fpTestRest() {
    fp::Rest r;
    r.neck = {1.5, 0.0, 154.9};
    for (int side = 0; side < 2; ++side) {
        const auto at = [side](const V3& p) { return V3{p.x, side == 0 ? p.y : -p.y, p.z}; };
        r.clavicle[side] = at(kFpTestArm[0]);
        r.shoulder[side] = at(kFpTestArm[1]);
        r.elbow[side] = at(kFpTestArm[2]);
        r.wrist[side] = at(kFpTestArm[3]);
        for (int j = 0; j < 4; ++j) {
            for (int f = 0; f < 4; ++f) {
                r.finger[side][f][j] = at(kFpTestFingers[f][j]);
            }
            r.thumb[side][j] = at(kFpTestThumb[j]);
        }
    }
    return r;
}

const DefDatabase& fpTestDefs() {
    static const DefDatabase* const defs = [] {
        auto* db = new DefDatabase;
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return *defs;
}

fp::GunHold fpTestHold(const char* gun, const char* family = "", bool twoHanded = true) {
    fp::GunHold hold;
    CHECK(fp::gunHoldFor(fpTestDefs(), gun, family, twoHanded, hold));
    return hold;
}

// The assault rifle's points (assets/guns.json).
fp::Input fpTestRifle() {
    fp::Input in;
    in.offAt = {33.0, 0.0, 3.0};
    in.sight = {-5.0, 0.0, 13.0};
    in.muzzle = {62.0, 0.0, 6.0};
    return in;
}

struct FpTestView {
    fp::GunHold hold;
    fp::Rest rest = fpTestRest();
    fp::State state{};
    fp::Drawn now{};
    void run(fp::Input in, double seconds, double fps = 60.0) {
        in.seconds = 1.0 / fps;
        const int frames = static_cast<int>(std::lround(seconds * fps));
        for (int i = 0; i < frames; ++i) {
            fp::step(hold, rest, in, state, now);
            in.shots = 0;
        }
    }
    V3 at(const V3& inGun) const { return arm::add(now.gun.at, fp::apply(now.gun.turn, inGun)); }
};

double fpTestApart(const V3& a, const V3& b) { return arm::length(arm::sub(a, b)); }

}  // namespace

TEST_CASE("First person: a gun finds its own hold, else its reload family's, else a rifle's or a pistol's") {
    CHECK(fpTestHold("Gun_AssaultRifle", "RifleMag").name == "Gun_AssaultRifle");
    CHECK(fpTestHold("Gun_NotMadeYet", "ShotgunTube").name == "FP_ShotgunTube");
    CHECK(fpTestHold("Gun_NotMadeYet").name == "FP_RifleMag");
    CHECK(fpTestHold("Gun_NotMadeYet", "", false).name == "FP_Pistol");
}

TEST_CASE("First person: the rifle sits low on the right, and aimed its sight is on the middle of the view") {
    FpTestView v{fpTestHold("Gun_AssaultRifle")};
    fp::Input in = fpTestRifle();
    in.motion = 0.0;
    v.run(in, 2.0);
    const V3 grip = v.at({}), muzzle = v.at(in.muzzle);
    CHECK(grip.x > 10.0);
    CHECK(grip.y > 5.0);
    CHECK(grip.z < -5.0);
    CHECK(muzzle.x > grip.x + 40.0);
    CHECK(muzzle.y > 0.0);
    CHECK(muzzle.y < grip.y);
    in.aim = 1.0;
    v.run(in, 2.0);
    const V3 sight = v.at(v.hold.ownSight ? v.hold.sight : in.sight);
    CHECK(std::abs(sight.y) < 0.05);
    CHECK(std::abs(sight.z) < 0.05);
    CHECK(sight.x == doctest::Approx(v.hold.eyeBack).epsilon(0.02));
}

TEST_CASE("First person: both hands reach every hold, standing, looking up and down, and running") {
    for (const char* gun : {"Gun_AssaultRifle", "Gun_BoltActionRifle", "Gun_PumpShotgun"}) {
        const std::string name = gun;
        CAPTURE(name);
        FpTestView v{fpTestHold(gun)};
        fp::Input in = fpTestRifle();
        in.offAt.x = name == "Gun_PumpShotgun" ? 47.8 : 33.0;
        for (const double pitch : {0.0, 30.0, 60.0, 85.0, -60.0, -85.0}) {
            CAPTURE(pitch);
            in.pitch = pitch;
            in.speed = pitch == 0.0 ? 6.0 : 0.0;
            in.sprint = pitch == 0.0;
            v.run(in, 1.5);
            CHECK(v.now.arm[0].shortBy < 1.5);
            CHECK(v.now.arm[1].shortBy < 1.5);
            in.aim = 1.0;
            v.run(in, 0.7);
            CHECK(v.now.arm[0].shortBy < 1.5);
            CHECK(v.now.arm[1].shortBy < 1.5);
            in.aim = 0.0;
            const fp::Rest& r = v.rest;
            for (int side = 0; side < 2; ++side) {
                // No bone is longer or shorter than it is.
                CHECK(fpTestApart(v.now.arm[side].shoulder, v.now.arm[side].elbow) == doctest::Approx(fpTestApart(r.shoulder[side], r.elbow[side])).epsilon(0.001));
                CHECK(fpTestApart(v.now.arm[side].elbow, v.now.arm[side].wrist) == doctest::Approx(fpTestApart(r.elbow[side], r.wrist[side])).epsilon(0.001));
            }
        }
    }
}

TEST_CASE("First person: a bow leaves the middle of the view open and hardly narrows it, held and drawn") {
    CHECK(fpTestHold("Gun_AssaultRifle").zoom == doctest::Approx(1.0));
    for (const char* bow : {"Gun_ShortBow", "Gun_RecurveBow", "Gun_Greatbow"}) {
        const std::string name = bow;
        CAPTURE(name);
        const fp::GunHold hold = fpTestHold(bow);
        CHECK(hold.zoom < 0.5);
        for (const double aim : {0.0, 1.0}) {
            FpTestView v{hold};
            fp::Input in = fpTestRifle();
            in.motion = 0.0;
            in.aim = aim;
            in.pull = aim;
            v.run(in, 2.0);
            // The limbs run along the gun frame's z: both well under the line of sight, the upper one out to the right.
            const V3 upper = v.at({0.0, 0.0, 45.0}), lower = v.at({0.0, 0.0, -45.0}), grip = v.at({});
            CHECK(upper.y > 25.0);
            CHECK(upper.z < 4.0);
            CHECK(lower.z < -5.0);
            CHECK(grip.z < -5.0);
        }
    }
}

TEST_CASE("First person: every size of hand has its own way round the gun, and sizes between change evenly") {
    const fp::GunHold hold = fpTestHold("Gun_AssaultRifle", "RifleMag");
    CHECK(hold.shapes.count(hold.off.shape) == 1);
    if (hold.shapes.count(hold.off.shape) != 1) {
        return;  // exceptions are off, so doctest's REQUIRE can't be used
    }
    CHECK(hold.shapes.at(hold.off.shape).size() == 5);
    fp::HandShape last = fp::shapeFor(hold, hold.off.shape, 0.5);
    CHECK(last.size == doctest::Approx(0.78));  // smaller than the smallest: as that one
    for (double size = 0.78; size < 1.4; size += 0.01) {
        const fp::HandShape now = fp::shapeFor(hold, hold.off.shape, size);
        CHECK(fpTestApart(now.move, last.move) < 0.35);
        for (int f = 0; f < 4; ++f) {
            CHECK(std::fabs(now.bend[f][1] - last.bend[f][1]) < 9.0);
        }
        last = now;
    }
    // A bigger hand takes hold further ahead: its heel stays just ahead of the magazine.
    CHECK(fp::shapeFor(hold, hold.off.shape, 1.35).move.x > fp::shapeFor(hold, hold.off.shape, 0.78).move.x + 1.0);
    CHECK(fp::shapeFor(hold, "no such shape", 1.0).bend[0][0] == 0.0);
    fp::Rest rest = fpTestRest();
    const double before = fp::handSize(rest, 0);
    for (auto& finger : rest.finger[0]) {
        for (V3& joint : finger) {
            joint = arm::add(rest.wrist[0], arm::mul(arm::sub(joint, rest.wrist[0]), 1.2));
        }
    }
    CHECK(fp::handSize(rest, 0) == doctest::Approx(before * 1.2));
}

TEST_CASE("First person: the kick is small, smaller aimed, and dies away") {
    for (const double aim : {0.0, 1.0}) {
        CAPTURE(aim);
        FpTestView v{fpTestHold("Gun_AssaultRifle")};
        fp::Input in = fpTestRifle();
        in.motion = 0.0;
        in.aim = aim;
        v.run(in, 2.0);
        const V3 before = v.now.gun.at;
        double most = 0.0, rise = 0.0;
        in.shots = 1;
        in.seconds = 1.0 / 60.0;
        for (int i = 0; i < 20; ++i) {
            fp::step(v.hold, v.rest, in, v.state, v.now);
            in.shots = 0;
            most = std::max(most, fpTestApart(v.now.gun.at, before));
            rise = std::max(rise, std::abs(v.now.recoilRise));
        }
        CHECK(most > 0.05);
        CHECK(most < 4.0);
        CHECK(rise < 4.0);
        v.run(in, 2.0);
        CHECK(fpTestApart(v.now.gun.at, before) < 0.1);
    }
}

TEST_CASE("First person: held fire never throws the gun about") {
    FpTestView v{fpTestHold("Gun_AssaultRifle")};
    fp::Input in = fpTestRifle();
    in.motion = 0.0;
    v.run(in, 1.0);
    const V3 before = v.now.gun.at;
    in.seconds = 1.0 / 60.0;
    double most = 0.0;
    for (int i = 0; i < 300; ++i) {
        in.shots = i % 5 == 0 ? 1 : 0;
        fp::step(v.hold, v.rest, in, v.state, v.now);
        most = std::max(most, fpTestApart(v.now.gun.at, before));
    }
    CHECK(most < 6.0);
}

TEST_CASE("First person: a wall ahead brings the gun back, and nothing of it stays in the wall") {
    FpTestView v{fpTestHold("Gun_AssaultRifle")};
    fp::Input in = fpTestRifle();
    v.run(in, 1.0);
    CHECK(v.now.wall < 0.01);
    in.room = 45.0;
    v.run(in, 1.5);
    CHECK(v.now.wall > 0.3);
    CHECK(v.at(in.muzzle).x < 50.0);
    in.room = 1000.0;
    v.run(in, 1.5);
    CHECK(v.now.wall < 0.02);
}

TEST_CASE("First person: the same at any frame rate, and the same twice") {
    const auto play = [](double fps) {
        FpTestView v{fpTestHold("Gun_AssaultRifle")};
        fp::Input in = fpTestRifle();
        in.speed = 3.0;
        v.run(in, 1.0, fps);
        in.yawRate = 90.0;
        v.run(in, 0.5, fps);
        in.yawRate = 0.0;
        in.aim = 1.0;
        v.run(in, 0.5, fps);
        return v.now.gun.at;
    };
    CHECK(fpTestApart(play(60.0), play(60.0)) == 0.0);
    CHECK(fpTestApart(play(20.0), play(120.0)) < 1.0);
}

TEST_CASE("First person: a reload never jumps, and ends as it began") {
    FpTestView v{fpTestHold("Gun_AssaultRifle")};
    fp::Input in = fpTestRifle();
    in.motion = 0.0;
    v.run(in, 1.5);
    const V3 before = v.now.gun.at;
    // Magazine out, the next one fetched, in, and the hand back on the gun.
    const std::vector<fp::ReloadStep> steps = {{"G_MagGrab", 0.4, false, 0, false}, {"G_MagGrab", 0.4, true, 1, false}, {"away", 0.7, false, 2, false},
                                               {"G_MagGrab", 0.4, true, 3, false}, {"grip", 0.4, false, 4, false}};
    const V3 mag{14.0, 0.0, -8.0};
    in.reload.plan = 0;
    in.reload.steps = &steps;
    in.seconds = 1.0 / 60.0;
    V3 gun = v.now.gun.at, hand = v.now.arm[0].wrist;
    double fastGun = 0.0, fastHand = 0.0, moved = 0.0;
    for (int s = 0; s < 5; ++s) {
        const int frames = static_cast<int>(std::lround(steps[static_cast<size_t>(s)].seconds * 60.0));
        for (int i = 0; i < frames; ++i) {
            in.reload.step = s;
            in.reload.share = static_cast<double>(i + 1) / frames;
            const double e = in.reload.share * in.reload.share * (3.0 - 2.0 * in.reload.share);
            in.reload.handAt = s == 0 ? arm::add(arm::mul(in.offAt, 1.0 - e), arm::mul(mag, e)) : s == 4 ? arm::add(arm::mul(mag, 1.0 - e), arm::mul(in.offAt, e)) : mag;
            fp::step(v.hold, v.rest, in, v.state, v.now);
            fastGun = std::max(fastGun, fpTestApart(gun, v.now.gun.at) * 60.0);
            fastHand = std::max(fastHand, fpTestApart(hand, v.now.arm[0].wrist) * 60.0);
            moved = std::max(moved, fpTestApart(v.now.gun.at, before));
            gun = v.now.gun.at;
            hand = v.now.arm[0].wrist;
        }
    }
    CHECK(moved > 2.0);       // it comes up to be seen
    CHECK(fastGun < 190.0);   // cm a second
    CHECK(fastHand < 430.0);
    in.reload = {};
    v.run(in, 1.0);
    CHECK(fpTestApart(v.now.gun.at, before) < 0.2);
}

TEST_CASE("First person: a reload that ends with the hand at work brings it back to the gun, without a jump") {
    FpTestView v{fpTestHold("Gun_PumpShotgun")};
    fp::Input in = fpTestRifle();
    in.motion = 0.0;
    in.offAt.x = 47.8;
    v.run(in, 1.5);
    const V3 before = v.now.arm[0].wrist;
    const std::vector<fp::ReloadStep> steps = {{"G_LoadingGate", 0.7, true, 0, false}};
    in.reload.plan = 0;
    in.reload.steps = &steps;
    in.reload.handAt = {10.0, 0.0, -2.0};
    in.seconds = 1.0 / 60.0;
    for (int i = 0; i < 42; ++i) {
        in.reload.share = (i + 1) / 42.0;
        fp::step(v.hold, v.rest, in, v.state, v.now);
    }
    in.reload = {};
    V3 hand = v.now.arm[0].wrist;
    double fastest = 0.0;
    for (int i = 0; i < 60; ++i) {
        fp::step(v.hold, v.rest, in, v.state, v.now);
        fastest = std::max(fastest, fpTestApart(hand, v.now.arm[0].wrist) * 60.0);
        hand = v.now.arm[0].wrist;
    }
    CHECK(fastest > 50.0);
    CHECK(fastest < 430.0);
    CHECK(fpTestApart(hand, before) < 0.5);
}
