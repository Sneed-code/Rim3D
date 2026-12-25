#include "doctest.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/RestPose.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace colony;

// Wings and tails out of the way (docs/design/wings-tails-rest.md).

namespace {

constexpr float kRestFrame = 1.0f / 30.0f;

float restFar(const PoseVec& a, const PoseVec& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

PoseVec restSum(const PoseVec& a, const PoseVec& b, float k) { return PoseVec{a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }

WingRoom restChairRoom() {
    WingRoom room;
    room.packs = true;
    room.below = 0.52f;
    room.backed = true;
    return room;
}

// The end of each guide's drawn half, from the wing's root.
PoseVec restQuillEnd(const WingPose& wing, int guide) {
    const size_t quill = 3 + static_cast<size_t>(guide);
    const size_t tip = quill + 8;
    const float half = FlightPoser::guideLength(guide) - restFar(FlightPoser::wingAtRest().at[tip], FlightPoser::wingAtRest().at[quill]);
    return restSum(wing.at[tip], wing.turn[tip].turn(PoseVec{0.0f, half * (1.0f - wing.drawn[tip]), 0.0f}), 1.0f);
}

struct RestSitter {
    TailBody body;
    TailShape shape;
    RestSeat seat;
};

// Somebody `down` (0 standing before it, 1 sitting on it) at a chair, with a tail this thick.
RestSitter restSitter(float down, float thick, float backTop, float armTop) {
    RestSitter s;
    s.seat.kind = RestSeat::Kind::Seat;
    s.seat.top = 0.45f;
    s.seat.halfWide = armTop > 0.0f ? 0.34f : 0.22f;
    s.seat.backTop = backTop;
    s.seat.armTop = armTop;
    const float y = -0.42f * (1.0f - down) - 0.08f * down;
    const float z = 0.95f * (1.0f - down) + 0.56f * down;
    s.body.pelvis = PoseVec{0.0f, y, z};
    s.body.chest = PoseVec{0.0f, y - 0.02f, z + 0.34f};
    for (size_t k = 0; k < 2; ++k) {
        const float x = k == 0 ? 0.09f : -0.09f;
        s.body.hip[k] = PoseVec{x, y, z - 0.03f};
        s.body.ankle[k] = PoseVec{x * 1.4f, -0.50f, 0.08f};
        s.body.knee[k] = PoseVec{x * 1.2f, -0.50f * down + (y - 0.03f) * (1.0f - down), 0.51f};
        TailBody::Part thigh;
        thigh.tube = unclip::Tube{{s.body.hip[k].x, s.body.hip[k].y, s.body.hip[k].z}, {s.body.knee[k].x, s.body.knee[k].y, s.body.knee[k].z}, 0.075, 0.055};
        s.body.parts.push_back(thigh);
    }
    TailBody::Part trunk;
    trunk.root = true;
    trunk.tube = unclip::Tube{{0.0, y, z}, {0.0, y, z + 0.3}, 0.11, 0.11};
    s.body.parts.push_back(trunk);
    for (size_t i = 0; i < s.body.tail.size(); ++i) {
        const float t = static_cast<float>(i) / 7.0f;
        s.body.tail[i] = PoseVec{0.0f, y + 0.09f + 0.45f * t, z + 0.02f - 0.62f * t * t};
        s.shape.core[i] = thick * (1.0f - 0.85f * t);
    }
    return s;
}

float restIntoSeat(const RestSitter& s, const std::array<PoseVec, kTailPoints>& at) {
    float worst = 0.0f;
    for (size_t i = 2; i < at.size(); ++i) {
        const PoseVec& p = at[i];
        const bool over = std::abs(p.x) < s.seat.halfWide && p.y > s.seat.front && p.y < s.seat.back;
        if (over && p.z < s.seat.top) {
            worst = std::max(worst, s.seat.top - p.z);
        }
        worst = std::max(worst, s.body.floor + s.shape.core[i] - p.z);
    }
    return worst;
}

}  // namespace

TEST_CASE("rest pose: the def file has the rule's own numbers") {
    DefDatabase defs;
    std::vector<std::string> errors;
    CHECK(DefDatabase::loadDirectory(COLONY_DATA_DIR, defs, errors));
    CHECK(defs.find("Rules", "RestPose") != nullptr);
    const RestPoseRules a = RestPoseRules::read(defs);
    const RestPoseRules b;
    CHECK(a.closeSeconds == doctest::Approx(b.closeSeconds));
    CHECK(a.lieLength == doctest::Approx(b.lieLength));
    CHECK(a.wingForwardM == doctest::Approx(b.wingForwardM));
    CHECK(a.thickM == doctest::Approx(b.thickM));
    CHECK(a.tailSeconds == doctest::Approx(b.tailSeconds));
}

TEST_CASE("rest pose: a wing packs into less room on a chair and keeps off the seat") {
    const RestPoseRules rules;
    WingRest rest;
    rest.start(WingRoom{}, rules);
    WingPose loose;
    rest.pose(loose);
    for (int i = 0; i < 120; ++i) {
        rest.step(restChairRoom(), rules, kRestFrame);
    }
    CHECK(rest.packed() > 0.98f);
    WingPose packed;
    rest.pose(packed);
    float lowLoose = 0.0f;
    float low = 0.0f;
    float deepLoose = 0.0f;
    float deep = 0.0f;
    for (int g = 0; g < 8; ++g) {
        lowLoose = std::min(lowLoose, restQuillEnd(loose, g).z);
        low = std::min(low, restQuillEnd(packed, g).z);
        deepLoose = std::max(deepLoose, restQuillEnd(loose, g).y);
        deep = std::max(deep, restQuillEnd(packed, g).y);
    }
    CHECK(low > -0.52f);
    CHECK(low > lowLoose + 0.1f);
    CHECK(deep < deepLoose);
    // Nothing left to do: the game needn't draw it again.
    CHECK_FALSE(rest.step(restChairRoom(), rules, kRestFrame));
}

TEST_CASE("rest pose: squatting, the wings' ends go out behind and stay off the ground") {
    const RestPoseRules rules;
    WingRoom room;
    room.packs = true;
    room.below = 0.50f;
    float low[2];
    float behind[2];
    for (int k = 0; k < 2; ++k) {
        room.squats = k == 1;
        WingRest rest;
        rest.start(room, rules);
        WingPose wing;
        rest.pose(wing);
        low[k] = 0.0f;
        behind[k] = 0.0f;
        for (int g = 0; g < 8; ++g) {
            low[k] = std::min(low[k], restQuillEnd(wing, g).z);
            behind[k] = std::max(behind[k], restQuillEnd(wing, g).y);
        }
    }
    CHECK(low[1] > low[0] + 0.03f);
    CHECK(behind[1] > behind[0] + 0.1f);
    CHECK(behind[1] < 0.6f);  // no wider than the free space behind a bed's foot end
}

TEST_CASE("rest pose: wings open and close without a jump, and end as they began") {
    const RestPoseRules rules;
    WingRest rest;
    rest.start(WingRoom{}, rules);
    WingPose first;
    rest.pose(first);
    WingPose before = first;
    float worst = 0.0f;
    for (int i = 0; i < 360; ++i) {
        // Down on a chair, up again, and back down before the wing is even open.
        const bool sits = i < 90 || (i >= 200 && i < 212);
        rest.step(sits ? restChairRoom() : WingRoom{}, rules, kRestFrame);
        WingPose now;
        rest.pose(now);
        for (size_t b = 0; b < kWingBones; ++b) {
            worst = std::max(worst, restFar(now.at[b], before.at[b]));
        }
        before = now;
    }
    CHECK(worst < 0.09f);
    for (size_t b = 0; b < kWingBones; ++b) {
        CHECK(restFar(before.at[b], first.at[b]) < 0.004f);
        CHECK(before.drawn[b] == doctest::Approx(0.0f).epsilon(0.01));
    }
}

TEST_CASE("rest pose: a narrow way pulls the wings in, and they don't flutter at its edge") {
    const RestPoseRules rules;
    WingRest rest;
    rest.start(WingRoom{}, rules);
    WingRoom door;
    door.wide = 1.0f;
    for (int i = 0; i < 90; ++i) {
        rest.step(door, rules, kRestFrame);
    }
    CHECK(rest.tight() > 0.97f);
    CHECK(rest.packed() < 0.02f);
    door.wide = 0.5f * (rules.narrowM + rules.narrowAgainM);
    for (int i = 0; i < 90; ++i) {
        rest.step(door, rules, kRestFrame);
    }
    CHECK(rest.tight() > 0.97f);
    door.wide = 3.0f;
    for (int i = 0; i < 90; ++i) {
        rest.step(door, rules, kRestFrame);
    }
    CHECK(rest.tight() < 0.03f);
}

TEST_CASE("rest pose: any tail finds its place on any seat, without a jump and without going into it") {
    const RestPoseRules rules;
    for (const float thick : {0.02f, 0.045f, 0.08f}) {
        for (int chair = 0; chair < 3; ++chair) {
            CAPTURE(thick);
            CAPTURE(chair);
            TailRest rest;
            rest.start(7);
            std::array<PoseVec, kTailPoints> at{};
            std::array<PoseVec, kTailPoints> before{};
            float worst = 0.0f;
            float into = 0.0f;
            for (int i = 0; i < 300; ++i) {
                const float t = std::clamp(static_cast<float>(i - 60) / 45.0f, 0.0f, 1.0f);
                const RestSitter s = restSitter(t * t * (3.0f - 2.0f * t), thick, chair > 0 ? 0.95f : 0.0f, chair > 1 ? 0.66f : 0.0f);
                rest.step(s.body, s.shape, s.seat, true, false, {2.0f, 2.0f}, rules, kRestFrame, at);
                for (size_t k = 0; k < at.size(); ++k) {
                    if (i > 0) {
                        worst = std::max(worst, restFar(restSum(at[k], at[0], -1.0f), restSum(before[k], before[0], -1.0f)));
                    }
                    if (k > 0) {
                        CHECK(restFar(at[k], at[k - 1]) == doctest::Approx(restFar(s.body.tail[k], s.body.tail[k - 1])).epsilon(0.02));
                    }
                }
                if (i > 200) {
                    into = std::max(into, restIntoSeat(s, at));
                }
                before = at;
            }
            CHECK(worst < 0.13f);
            CHECK(into < 0.025f);
            // Over the side of a chair with a back; straight off the back of a stool.
            CHECK((chair > 0 ? std::abs(at[3].x) : at[3].y) > 0.05f);
        }
    }
}

TEST_CASE("rest pose: a tail is the animation's own again once its owner is up") {
    const RestPoseRules rules;
    TailRest rest;
    rest.start(3);
    const RestSitter down = restSitter(1.0f, 0.03f, 0.95f, 0.0f);
    std::array<PoseVec, kTailPoints> at{};
    CHECK_FALSE(rest.step(down.body, down.shape, down.seat, false, false, {2.0f, 2.0f}, rules, kRestFrame, at));
    for (int i = 0; i < 90; ++i) {
        CHECK(rest.step(down.body, down.shape, down.seat, true, false, {2.0f, 2.0f}, rules, kRestFrame, at));
    }
    const RestSitter up = restSitter(0.0f, 0.03f, 0.0f, 0.0f);
    int frames = 0;
    while (rest.step(up.body, up.shape, RestSeat{}, false, false, {2.0f, 2.0f}, rules, kRestFrame, at) && frames < 200) {
        ++frames;
    }
    CHECK(frames > 10);
    CHECK(frames < 60);
}

TEST_CASE("rest pose: it lies on the side with room") {
    const RestPoseRules rules;
    const RestSitter s = restSitter(1.0f, 0.03f, 0.95f, 0.0f);
    for (uint32_t seed = 1; seed < 9; ++seed) {
        TailRest rest;
        rest.start(seed);
        std::array<PoseVec, kTailPoints> at{};
        rest.step(s.body, s.shape, s.seat, true, false, {0.1f, 1.0f}, rules, kRestFrame, at);
        CHECK(rest.side() == -1);
    }
    CHECK(TailRest::resting(s.body));
    CHECK_FALSE(TailRest::resting(restSitter(0.0f, 0.03f, 0.0f, 0.0f).body));
}

TEST_CASE("rest pose: a seat's shape is read off its model, whichever way it stands") {
    SeatShape shape;
    shape.start(-0.6f, -0.6f, 0.6f, 0.6f);
    const auto box = [&shape](float x0, float x1, float y0, float y1, float top) {
        shape.triangle(PoseVec{x0, y0, top}, PoseVec{x1, y0, top}, PoseVec{x1, y1, top});
        shape.triangle(PoseVec{x0, y0, top}, PoseVec{x1, y1, top}, PoseVec{x0, y1, top});
    };
    // An armchair whose back is on its +x side, and an umbrella over it that doesn't count.
    box(-0.35f, 0.30f, -0.28f, 0.28f, 0.50f);
    box(-0.30f, 0.30f, 0.28f, 0.40f, 0.70f);
    box(-0.30f, 0.30f, -0.40f, -0.28f, 0.70f);
    box(0.30f, 0.42f, -0.40f, 0.40f, 1.05f);
    box(-0.60f, 0.60f, -0.60f, 0.60f, 2.20f);
    const RestSeat seat = shape.seatAt(0.0f, 0.0f, PoseVec{1.0f, 0.0f, 0.0f}, 0.50f);
    CHECK(seat.halfWide == doctest::Approx(0.28f).epsilon(0.12));
    CHECK(seat.back == doctest::Approx(0.30f).epsilon(0.12));
    CHECK(seat.front == doctest::Approx(-0.35f).epsilon(0.12));
    CHECK(seat.backTop == doctest::Approx(1.05f));
    CHECK(seat.armTop == doctest::Approx(0.70f));
    CHECK(seat.armThick == doctest::Approx(0.12f).epsilon(0.3));
    // Sat on sideways: the arm is behind now, and the back beside.
    CHECK(shape.seatAt(0.0f, 0.0f, PoseVec{0.0f, 1.0f, 0.0f}, 0.50f).backTop == doctest::Approx(0.70f));

    SeatShape stool;
    stool.start(-0.2f, -0.2f, 0.2f, 0.2f);
    stool.triangle(PoseVec{-0.2f, -0.2f, 0.45f}, PoseVec{0.2f, -0.2f, 0.45f}, PoseVec{0.2f, 0.2f, 0.45f});
    stool.triangle(PoseVec{-0.2f, -0.2f, 0.45f}, PoseVec{0.2f, 0.2f, 0.45f}, PoseVec{-0.2f, 0.2f, 0.45f});
    const RestSeat plain = stool.seatAt(0.0f, 0.0f, PoseVec{0.0f, 1.0f, 0.0f}, 0.45f);
    CHECK(plain.backTop == 0.0f);
    CHECK(plain.armTop == 0.0f);
    CHECK(plain.halfWide < 0.25f);
}

TEST_CASE("rest pose: how wide the way is, before a door and through it") {
    Map map(MapSettings{24, 24, 9});
    for (int x = 0; x < 24; ++x) {
        if (x != 12) {
            map.setBuilding(CellPos{x, 10}, static_cast<Entity>(100 + x), Passage::Blocked);
        }
    }
    CHECK(restWayWide(map, 12.5f, 5.5f, 0, 0.0f, 1.0f) > 3.0f);               // far off yet
    CHECK(restWayWide(map, 12.5f, 9.2f, 0, 0.0f, 1.0f) == doctest::Approx(1.0f).epsilon(0.15));  // the next step
    CHECK(restWayWide(map, 12.5f, 10.5f, 0, 0.0f, 1.0f) == doctest::Approx(1.0f).epsilon(0.15));
    CHECK(restWayWide(map, 12.5f, 9.2f, 0, 0.0f, -1.0f) > 3.0f);              // walking away from it
    CHECK(restWayWide(map, 6.5f, 9.5f, 0, 1.0f, 0.0f) > 3.0f);                // along the wall, open on the other side
}

TEST_CASE("rest pose: a tail keeps its place when its frame changes") {
    const RestPoseRules rules;
    const RestSitter s = restSitter(1.0f, 0.03f, 0.95f, 0.0f);
    TailRest rest;
    rest.start(5);
    std::array<PoseVec, kTailPoints> at{};
    for (int i = 0; i < 120; ++i) {
        rest.step(s.body, s.shape, s.seat, true, true, {2.0f, 2.0f}, rules, kRestFrame, at);
    }
    // The same body and chair a metre to the side.
    const PoseVec by{1.0f, 0.0f, 0.0f};
    RestSitter moved = s;
    for (PoseVec* p : {&moved.body.pelvis, &moved.body.chest, &moved.body.hip[0], &moved.body.hip[1], &moved.body.knee[0], &moved.body.knee[1], &moved.body.ankle[0],
                       &moved.body.ankle[1]}) {
        *p = restSum(*p, by, 1.0f);
    }
    for (PoseVec& p : moved.body.tail) {
        p = restSum(p, by, 1.0f);
    }
    for (TailBody::Part& part : moved.body.parts) {
        part.tube.a.x += 1.0;
        part.tube.b.x += 1.0;
    }
    moved.seat.middleX += 1.0f;
    rest.carry(PoseTurn{}, by);
    std::array<PoseVec, kTailPoints> now{};
    rest.step(moved.body, moved.shape, moved.seat, true, true, {2.0f, 2.0f}, rules, kRestFrame, now);
    for (size_t i = 0; i < now.size(); ++i) {
        CHECK(restFar(restSum(now[i], by, -1.0f), at[i]) < 0.01f);
    }
}
