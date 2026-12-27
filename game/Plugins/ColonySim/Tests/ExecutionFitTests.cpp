// The last few centimetres of an execution: a hand and a weapon on this very body (docs/design/executions.md).
#include "doctest.h"

#include "ColonySim/Defs.h"
#include "ColonySim/ExecutionFit.h"
#include "ColonySim/Executions.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace colony;
using namespace colony::execfit;

#define FIT_NEED(condition)   \
    do {                      \
        CHECK(condition);     \
        if (!(condition)) {   \
            return;           \
        }                     \
    } while (0)

namespace {

const V3 kFitUp{0.0, 0.0, 1.0};

// Someone standing at `x`, facing along +x or -x, in cm. `size` 1 is 1.80 m.
pairfit::Body fitBody(double x, double way, double size) {
    pairfit::Body b;
    const auto at = [&](double ahead, double right, double up) { return V3{x + way * ahead * size, -way * right * size, up * size}; };
    b.pelvis = at(0.0, 0.0, 95.0);
    b.chest = at(0.0, 0.0, 130.0);
    b.neck = at(0.0, 0.0, 150.0);
    b.head = at(0.0, 0.0, 162.0);
    for (int side = 0; side < 2; ++side) {
        const double s = side == 1 ? 1.0 : -1.0;
        b.shoulder[side] = at(0.0, 18.0 * s, 145.0);
        b.elbow[side] = at(15.0, 20.0 * s, 125.0);
        b.wrist[side] = at(38.0, 14.0 * s, 130.0);
        b.knuckle[side] = at(47.0, 12.0 * s, 131.0);
        b.hip[side] = at(0.0, 9.0 * s, 92.0);
        b.knee[side] = at(2.0, 9.0 * s, 50.0);
    }
    b.front = V3{way, 0.0, 0.0};
    b.size = 100.0 * size;
    return b;
}

const DefDatabase& fitDefs() {
    static const DefDatabase defs = [] {
        DefDatabase db;
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, db, errors);
        return db;
    }();
    return defs;
}

}  // namespace

TEST_CASE("Execution contacts: every move says what its weapon meets, in the order of the moves") {
    const std::vector<Contacts> all = contactsFrom(fitDefs());
    const ExecutionRules rules = executionRulesFrom(fitDefs());
    FIT_NEED(all.size() == rules.moves.size());
    FIT_NEED(all.size() == 8);
    for (size_t i = 0; i < all.size(); ++i) {
        CAPTURE(rules.moves[i].name);
        CHECK(all[i].aim != Mark::None);
        CHECK_FALSE(all[i].lands.empty());
        for (const float at : all[i].lands) {
            CHECK(at > 0.0f);
            CHECK(at < rules.moves[i].end);
        }
        for (const Held& h : all[i].held) {
            CHECK(h.on != Mark::None);
            CHECK(h.from < h.to);
            CHECK(h.to < rules.moves[i].end);
        }
        if (all[i].headTo > 0.0f) {
            // Held from the moment it comes off.
            const bool severs = std::any_of(rules.moves[i].beats.begin(), rules.moves[i].beats.end(),
                                            [&](const ExecutionBeat& b) { return b.sever && std::fabs(b.at - all[i].headFrom) < 0.01f; });
            CHECK(severs);
        }
    }
}

TEST_CASE("Execution contacts: marks lie on the body, whatever its size") {
    for (const double size : {0.8, 1.0, 1.35}) {
        CAPTURE(size);
        const pairfit::Body b = fitBody(100.0, -1.0, size);
        for (int m = static_cast<int>(Mark::Neck); m <= static_cast<int>(Mark::Ribs); ++m) {
            CAPTURE(m);
            V3 at;
            FIT_NEED(markOn(b, static_cast<Mark>(m), V3{0.0, 0.0, 95.0 * size}, kFitUp, at));
            CHECK(std::fabs(at.x - 100.0) < 32.0 * size);
            CHECK(std::fabs(at.y) < 32.0 * size);
            CHECK(at.z > 90.0 * size);
            CHECK(at.z < 190.0 * size);
        }
        V3 none;
        CHECK_FALSE(markOn(b, Mark::None, V3{}, kFitUp, none));
    }
    CHECK(markFrom("Throat") == Mark::Throat);
    CHECK(markFrom("Elbow") == Mark::None);
}

TEST_CASE("Execution contacts: hands go there as it lands, never far, never at a jump") {
    const std::vector<Contacts> all = contactsFrom(fitDefs());
    const ExecutionRules rules = executionRulesFrom(fitDefs());
    for (const double size : {0.8, 1.35}) {
        const pairfit::Body mine = fitBody(0.0, 1.0, 1.0);
        const pairfit::Body victim = fitBody(110.0, -1.0, size);
        for (size_t i = 0; i < all.size(); ++i) {
            CAPTURE(rules.moves[i].name);
            CHECK(shiftFor(all[i], 0.0f, mine, victim, V3{1.0, 0.0, 0.0}, true, kFitUp).weight[1] == doctest::Approx(0.0));
            CHECK(shiftFor(all[i], rules.moves[i].end + 1.0f, mine, victim, V3{1.0, 0.0, 0.0}, true, kFitUp).weight[1] == doctest::Approx(0.0));
            V3 before[2];
            for (int frame = 0; frame <= static_cast<int>(rules.moves[i].end * 30.0f); ++frame) {
                const Shift s = shiftFor(all[i], static_cast<float>(frame) / 30.0f, mine, victim, V3{1.0, 0.0, 0.0}, true, kFitUp);
                for (int hand = 0; hand < 2; ++hand) {
                    CHECK(s.weight[hand] >= 0.0);
                    CHECK(s.weight[hand] <= 1.0);
                    CHECK(length(s.hand[hand]) <= 28.0 + 1.0e-6);
                    const V3 now = mul(s.hand[hand], s.weight[hand]);
                    if (frame > 0) {
                        CHECK(length(sub(now, before[hand])) < 9.0);  // under 2.7 m a second, slower than the blow itself
                    }
                    before[hand] = now;
                }
            }
            for (const float at : all[i].lands) {
                CHECK(shiftFor(all[i], at, mine, victim, V3{1.0, 0.0, 0.0}, true, kFitUp).weight[1] == doctest::Approx(1.0));
            }
        }
    }
}

TEST_CASE("Execution contacts: a blade a little off comes down on the neck; one in the body only moves sideways") {
    Contacts c;
    c.aim = Mark::Neck;
    c.reach = 0.6f;
    c.lands = {1.0f};
    const pairfit::Body mine = fitBody(0.0, 1.0, 1.0);
    const pairfit::Body victim = fitBody(108.0, -1.0, 1.0);
    V3 neck;
    FIT_NEED(markOn(victim, Mark::Neck, mine.pelvis, kFitUp, neck));
    const V3 palm = add(mul(mine.wrist[1], 0.15), mul(mine.knuckle[1], 0.85));
    // The weapon points so that it passes 6 cm under the neck.
    const V3 way = normal(sub(sub(neck, V3{0.0, 0.0, 6.0}), palm));
    c.reach = static_cast<float>(length(sub(sub(neck, V3{0.0, 0.0, 6.0}), palm)) / 100.0);
    Shift s = shiftFor(c, 1.0f, mine, victim, way, false, kFitUp);
    CHECK(length(sub(s.hand[1], V3{0.0, 0.0, 6.0})) < 0.6);
    CHECK(s.weight[0] == doctest::Approx(0.0));
    s = shiftFor(c, 1.0f, mine, victim, way, true, kFitUp);
    CHECK(s.hand[0].z == doctest::Approx(s.hand[1].z));
    // Sawing: nothing along the blade.
    c.lands.clear();
    c.duringFrom = 0.5f;
    c.duringTo = 1.5f;
    c.reach += 0.10f;
    s = shiftFor(c, 1.0f, mine, victim, way, false, kFitUp);
    CHECK(s.weight[1] == doctest::Approx(1.0));
    CHECK(std::fabs(dot(s.hand[1], way)) < 0.01);
}
