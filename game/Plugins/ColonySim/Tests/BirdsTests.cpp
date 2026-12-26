#include "doctest.h"

#include "ColonySim/Birds.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace colony;

namespace {

// Flat ground with a 9 m tree every 10 m.
struct BirdTestWorld : BirdWorld {
    bool standing = true;
    static bool tree(float x, float y) { return std::fabs(std::remainder(x, 10.0f)) < 2.0f && std::fabs(std::remainder(y, 10.0f)) < 2.0f; }
    float top(float x, float y) const override { return standing && tree(x, y) ? 9.0f : 0.0f; }
    bool findPerch(Rng& rng, float x, float y, float nearest, float farthest, BirdSpot& out) const override {
        for (int i = 0; standing && i < 12; ++i) {
            const float angle = rng.range(0.0f, 6.28f);
            const float far = rng.range(nearest, farthest);
            out = BirdSpot{std::round((x + std::cos(angle) * far) / 10.0f) * 10.0f, std::round((y + std::sin(angle) * far) / 10.0f) * 10.0f, 9.0f};
            if (std::hypot(out.x - x, out.y - y) >= nearest) {
                return true;
            }
        }
        return false;
    }
    bool holds(const BirdSpot&) const override { return standing; }
};

int birdTestSitting(const BirdFlock& flock) {
    int count = 0;
    for (const Bird& bird : flock.birds()) {
        count += bird.mode == BirdMode::Sit ? 1 : 0;
    }
    return count;
}

void birdTestRun(BirdFlock& flock, const BirdWorld& world, float seconds, bool rest = false, float frame = 1.0f / 30.0f) {
    for (float t = 0.0f; t < seconds; t += frame) {
        flock.step(frame, 0.0f, 0.0f, 8, rest, world);
    }
}

}  // namespace

TEST_CASE("birds: they come in, land on tree tops and move on, without a jump") {
    for (const float frame : {1.0f / 120.0f, 1.0f / 30.0f, 1.0f / 12.0f}) {
        BirdTestWorld world;
        BirdFlock flock(BirdKind{}, 7);
        int sat = 0;
        int wrong = 0;  // a pose it hasn't got, under the ground, or sitting on nothing
        int landings = 0;
        int takeOffs = 0;
        int frames = 0;
        float biggest = 0.0f;
        std::vector<Bird> before;
        for (float t = 0.0f; t < 600.0f; t += frame) {
            flock.step(frame, 0.0f, 0.0f, 8, false, world);
            for (size_t i = 0; i < flock.birds().size(); ++i) {
                const Bird& now = flock.birds()[i];
                wrong += now.pose < 0 || now.pose >= (now.mode == BirdMode::Sit ? 3 : 14) || now.at.z < -0.1f ? 1 : 0;
                if (i < before.size()) {
                    const Bird& was = before[i];
                    const float moved = std::hypot(std::hypot(now.at.x - was.at.x, now.at.y - was.at.y), now.at.z - was.at.z);
                    if (moved < 50.0f) {  // else it was let go far away and comes in again
                        biggest = std::max(biggest, moved);
                    }
                    landings += was.mode == BirdMode::Fly && now.mode == BirdMode::Sit ? 1 : 0;
                    takeOffs += was.mode == BirdMode::Sit && now.mode == BirdMode::Fly ? 1 : 0;
                }
                if (now.mode == BirdMode::Sit) {
                    wrong += std::fabs(now.at.z - 9.0f) > 0.001f || !BirdTestWorld::tree(now.at.x, now.at.y) ? 1 : 0;
                }
            }
            before = flock.birds();
            if (t > 120.0f) {
                sat += birdTestSitting(flock);
                ++frames;
            }
        }
        CAPTURE(frame);
        CAPTURE(landings);
        CHECK(wrong == 0);
        CHECK(flock.birds().size() == 8);
        CHECK(landings > 20);
        CHECK(takeOffs > 15);
        CHECK(static_cast<float>(sat) / static_cast<float>(frames) > 4.0f);  // most sit most of the time
        CHECK(biggest < 14.0f * frame + 0.02f);                               // never faster than it can fly
    }
}

TEST_CASE("birds: a shot sends the near ones up and away, the far ones stay") {
    BirdTestWorld world;
    BirdFlock flock(BirdKind{}, 11);
    birdTestRun(flock, world, 90.0f);
    birdTestRun(flock, world, 40.0f, true);
    CHECK(birdTestSitting(flock) == 8);
    const std::vector<Bird> before = flock.birds();
    const BirdSpot shot = before[0].at;
    flock.scare(shot.x, shot.y, 35.0f);
    birdTestRun(flock, world, 5.0f, true);
    int gone = 0;
    for (size_t i = 0; i < before.size(); ++i) {
        const Bird& now = flock.birds()[i];
        if (std::hypot(before[i].at.x - shot.x, before[i].at.y - shot.y) <= 35.0f) {
            ++gone;
            CHECK(now.mode == BirdMode::Fly);
            CHECK(std::hypot(now.at.x - shot.x, now.at.y - shot.y) > 15.0f);
        } else {
            CHECK(now.mode == BirdMode::Sit);
        }
    }
    CHECK(gone >= 1);
    birdTestRun(flock, world, 90.0f, true);
    CHECK(birdTestSitting(flock) >= 7);  // and calm down again
}

TEST_CASE("birds: they rest at night and leave a felled tree") {
    BirdTestWorld world;
    BirdFlock flock(BirdKind{}, 3);
    birdTestRun(flock, world, 90.0f);
    birdTestRun(flock, world, 40.0f, true);
    CHECK(birdTestSitting(flock) == 8);
    birdTestRun(flock, world, 300.0f, true);
    CHECK(birdTestSitting(flock) == 8);
    world.standing = false;
    birdTestRun(flock, world, 10.0f, true);
    CHECK(birdTestSitting(flock) == 0);
}
