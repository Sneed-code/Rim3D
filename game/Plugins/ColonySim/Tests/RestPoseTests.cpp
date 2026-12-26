#include "doctest.h"

#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/RestPose.h"

#include <algorithm>
#include <cmath>
#include <memory>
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

std::shared_ptr<const DefDatabase> restDefsOnce() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

float restApart(const PoseVec& a, const PoseVec& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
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
    CHECK(a.packedElbow == doctest::Approx(b.packedElbow));
    CHECK(a.squash == doctest::Approx(b.squash));
    CHECK(a.stepSway == doctest::Approx(b.stepSway));
    CHECK(a.runLift == doctest::Approx(b.runLift));
    CHECK(a.layBend == doctest::Approx(b.layBend));
    CHECK(a.dragSeconds == doctest::Approx(b.dragSeconds));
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
    // The elbows come in too, or they stand out below the folded feathers as two stubs.
    CHECK(restFar(packed.at[1], packed.at[0]) < 0.45f * restFar(loose.at[1], loose.at[0]));
    CHECK(packed.thin[0] > 0.3f);
    CHECK(loose.thin[0] == doctest::Approx(0.0f));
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
            if (chair > 1) {
                // Never through the arm of an armchair: between them until it is past the front.
                const RestSeat seat = restSitter(1.0f, thick, 0.95f, 0.66f).seat;
                for (size_t k = 1; k < at.size(); ++k) {
                    CHECK((at[k].y < seat.front + 0.05f || std::abs(at[k].x) < seat.halfWide));
                }
            }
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

TEST_CASE("rest pose: a walker's tail hangs down, sways with the steps and streams out in a run") {
    const RestPoseRules rules;
    TailShape shape;
    shape.core.fill(rules.thinM);
    const auto walker = [](float phase) {
        TailBody body;
        body.pelvis = PoseVec{0.0f, 0.0f, 0.95f};
        body.chest = PoseVec{0.0f, 0.0f, 1.35f};
        for (size_t k = 0; k < 2; ++k) {
            const float x = k == 0 ? 0.09f : -0.09f;
            const float swing = (k == 0 ? 0.3f : -0.3f) * std::sin(phase);
            body.hip[k] = PoseVec{x, 0.0f, 0.92f};
            body.knee[k] = PoseVec{x, 0.5f * swing, 0.5f};
            body.ankle[k] = PoseVec{x, swing, 0.09f};
        }
        for (size_t i = 0; i < body.tail.size(); ++i) {  // held up and out, as the model has it
            const float along = static_cast<float>(i);
            body.tail[i] = PoseVec{0.0f, 0.09f + 0.09f * along, 0.95f + 0.06f * along};
        }
        return body;
    };
    for (const int kind : {0, 1, 2, 3}) {  // walking and running, a thin tail and a thick one
        const bool runs = kind % 2 == 1;
        if (kind >= 2) {
            shape.core.fill(rules.thickM);
        }
        TailSway sway;
        sway.start(7);
        TailGait gait;
        gait.hangs = true;
        gait.speed = runs ? 5.5f : 1.4f;
        std::array<PoseVec, kTailPoints> last{};
        float left = 0.0f;
        float right = 0.0f;
        for (int f = 0; f < 240; ++f) {
            TailBody body = walker(static_cast<float>(f) * kRestFrame * (runs ? 9.0f : 5.7f));
            const TailBody before = body;
            sway.step(gait, shape, rules, kRestFrame, body);
            for (size_t i = 0; i < body.tail.size(); ++i) {
                CHECK(body.tail[i].z > shape.core[i]);
                if (i > 0) {
                    CHECK(restFar(body.tail[i], body.tail[i - 1]) == doctest::Approx(restFar(before.tail[i], before.tail[i - 1])).epsilon(0.01));
                }
                if (f > 0) {
                    CHECK(restFar(body.tail[i], last[i]) < 0.09f);
                }
            }
            last = body.tail;
            if (f > 60) {
                left = std::max(left, body.tail.back().x);
                right = std::min(right, body.tail.back().x);
            }
        }
        CHECK(left > 0.04f);
        CHECK(right < -0.04f);
        if (runs) {
            CHECK(last.back().z > 0.6f);
        } else {
            CHECK(last.back().z < 0.6f);
        }
        // Off its feet: the animation's own again, without a jump.
        gait.hangs = false;
        for (int f = 0; f < 30; ++f) {
            TailBody body = walker(0.0f);
            sway.step(gait, shape, rules, kRestFrame, body);
            CHECK(restFar(body.tail.back(), last.back()) < 0.16f);
            last = body.tail;
        }
        CHECK_FALSE(sway.hanging());
        CHECK(restFar(last.back(), walker(0.0f).tail.back()) < 0.001f);
    }
}

TEST_CASE("rest pose: a long tail comes down in a curve, lies along the ground there is and is dragged round after its owner") {
    const RestPoseRules rules;
    for (const float slope : {0.0f, 0.18f, -0.18f}) {
        TailShape shape;
        for (size_t i = 0; i < shape.core.size(); ++i) {
            shape.core[i] = 0.075f - 0.01f * static_cast<float>(i);
        }
        TailSway sway;
        sway.start(11);
        TailGait gait;
        gait.hangs = true;
        std::array<PoseVec, kTailPoints> last{};
        float trailed = 0.0f;
        for (int f = 0; f < 240; ++f) {
            TailBody body;
            body.pelvis = PoseVec{0.0f, 0.0f, 0.95f};
            body.chest = PoseVec{0.0f, 0.0f, 1.35f};
            for (size_t k = 0; k < 2; ++k) {
                const float x = k == 0 ? 0.1f : -0.1f;
                body.hip[k] = PoseVec{x, 0.0f, 0.92f};
                body.knee[k] = PoseVec{x, 0.0f, 0.5f};
                body.ankle[k] = PoseVec{x, 0.02f, 0.09f};
            }
            for (size_t i = 0; i < body.tail.size(); ++i) {  // 1.25 m
                body.tail[i] = PoseVec{0.0f, 0.09f + 0.175f * static_cast<float>(i), 0.95f};
            }
            for (size_t j = 0; j < TailGround::kBack; ++j) {
                for (size_t i = 0; i < TailGround::kAcross; ++i) {
                    body.ground.high[j * TailGround::kAcross + i] = slope * (TailGround::kNear + TailGround::kApart * static_cast<float>(j));
                }
            }
            // Half way through its owner turns a third round on the spot, within a second.
            const bool turns = f >= 120 && f < 150;
            const float half = turns ? -0.5f * 2.1f / 30.0f : 0.0f;
            sway.carry(PoseTurn{0.0f, 0.0f, std::sin(half), std::cos(half)}, PoseVec{});
            sway.step(gait, shape, rules, kRestFrame, body);
            for (size_t i = 1; i < body.tail.size(); ++i) {
                const PoseVec& p = body.tail[i];
                CHECK(p.z - body.ground.at(p.x, p.y) > shape.core[i] - 0.015f);
                if (f > 0) {
                    CHECK(restFar(p, last[i]) < 0.10f);
                }
                if (i + 1 < body.tail.size()) {
                    const PoseVec a = restSum(p, body.tail[i - 1], -1.0f);
                    const PoseVec b = restSum(body.tail[i + 1], p, -1.0f);
                    CHECK((a.x * b.x + a.y * b.y + a.z * b.z) / (0.175f * 0.175f) > 0.55f);  // no corner anywhere
                }
            }
            if (f == 119 || f == 239) {
                const PoseVec& tip = body.tail.back();
                CHECK(tip.z - body.ground.at(tip.x, tip.y) < shape.core[7] + 0.03f);
                CHECK(body.tail[4].z < 0.42f + body.ground.at(body.tail[4].x, body.tail[4].y));
            }
            if (turns) {
                trailed = std::max(trailed, std::abs(std::atan2(body.tail.back().x, body.tail.back().y)));
            }
            last = body.tail;
        }
        CHECK(trailed > 0.35f);
        CHECK(trailed < 1.9f);
    }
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

TEST_CASE("limp wings: shot out of the air they stream behind, then lie down loose on the ground and stay there") {
    const FlightPoser poser(*restDefsOnce());
    for (const WingKind kind : {WingKind::Feather, WingKind::Leather}) {
        for (const int rate : {120, 60, 12}) {
            for (int way = 0; way < 4; ++way) {
                // In full flight, wings spread; hit, it turns over and over on the way down and comes to lie on its back, front or side.
                FlightPoseIn in;
                in.wings = kind;
                in.pitch = 1.2f;
                FlightPose flying;
                poser.pose(in, flying);
                const float dt = 1.0f / static_cast<float>(rate);
                const float fall = std::sqrt(2.0f * 12.0f / 9.81f);
                const float lies = 1.5707963f * static_cast<float>(way);
                const auto body = [&](float t) {
                    WingLimp::Body b;
                    const float down = std::min(t, fall);
                    const float height = std::max(0.12f, 12.0f - 4.905f * down * down);
                    const PoseTurn over{std::sin(0.5f * (1.5707963f)), 0.0f, 0.0f, std::cos(0.5f * (1.5707963f))};  // flat, face down or up
                    const float roll = lies - 4.0f * (fall - down);
                    const PoseTurn about{0.0f, std::sin(0.5f * roll), 0.0f, std::cos(0.5f * roll)};  // about the map's own y, along its body
                    b.back = about * over;
                    const PoseVec chest{0.0f, 7.0f * down, height};
                    for (size_t side = 0; side < 2; ++side) {
                        const PoseVec o = b.back.turn(PoseVec{side == 0 ? 0.055f : -0.055f, 0.075f, 0.0f});
                        b.root[side] = PoseVec{chest.x + o.x, chest.y + o.y, std::max(0.03f, chest.z + o.z)};
                    }
                    return b;
                };
                WingLimp limp;
                limp.start(body(0.0f), flying.wing, kind);
                std::array<WingPose, 2> before = flying.wing;
                std::array<WingPose, 2> now;
                limp.pose(now);
                CHECK(restApart(now[0].at[18], before[0].at[18]) < 1.0e-4f);  // from exactly where they were
                float streams = -9.0f;
                float jump = 0.0f;
                float under = 0.0f;
                float highest = 0.0f;
                bool moves = true;
                for (int i = 1; i <= static_cast<int>((fall + 4.0f) * static_cast<float>(rate)); ++i) {
                    const float t = static_cast<float>(i) * dt;
                    const WingLimp::Body b = body(t);
                    moves = limp.step(b, dt);
                    limp.pose(now);
                    highest = 0.0f;
                    for (size_t side = 0; side < 2; ++side) {
                        for (size_t k = 0; k < kWingBones; ++k) {
                            const PoseTurn& q = now[side].turn[k];
                            CHECK(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w == doctest::Approx(1.0f).epsilon(0.002));
                            PoseVec p = now[side].at[k];
                            p.x = side == 0 ? p.x : -p.x;
                            const PoseVec at = b.back.turn(p);
                            const float z = b.root[side].z + at.z;
                            highest = std::max(highest, z);
                            if (t > fall + 0.3f && k > 0) {
                                under = std::min(under, z);
                            }
                            if (t > 0.9f && t < fall && k > 10) {
                                streams = std::max(streams, at.z);
                            }
                        }
                        jump = std::max(jump, restApart(now[side].at[18], before[side].at[18]));
                    }
                    before = now;
                }
                const std::string made = kind == WingKind::Leather ? "leather " : "feathers ";
                MESSAGE(made, rate, " a second, lying ", way, ": ends ", streams, " m over the back in the fall, fastest ", jump * static_cast<float>(rate), " m/s, ", under, " m under the ground, highest ", highest, " m");
                CHECK(streams > 0.25f);
                CHECK(jump * static_cast<float>(rate) < 30.0f);
                CHECK(under > -0.03f);
                CHECK(highest < 0.62f);  // nothing stands up stiff
                CHECK_FALSE(moves);      // and it is at rest: nothing more is worked out
            }
        }
    }
}
