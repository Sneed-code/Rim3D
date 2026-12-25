#include <doctest.h>

#include "ColonySim/EggBelly.h"
#include "ColonySim/StretchTable.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

namespace {

// Real seconds of each phase, as Rules/EggLaying has them.
constexpr float kBellySeconds[kEggPhases] = {0.0f, 2.6f, 1.8f, 8.0f, 1.4f, 2.4f, 1.8f, 2.6f};

// Calls `each(phase, share, tube, skin)` thirty times a second from the first moment to the last.
template <class Each>
void bellyFilm(Each&& each) {
    stretch::Tube tube(eggBellyWay().length);
    for (std::size_t p = 1; p < kEggPhases; ++p) {
        const int frames = static_cast<int>(kBellySeconds[p] * 30.0f);
        for (int i = 0; i < frames; ++i) {
            const auto phase = static_cast<EggPhase>(p);
            const float share = static_cast<float>(i) / static_cast<float>(frames);
            const EggBulge bulge = eggBulge(phase, share);
            const stretch::Skin skin = eggBellySkin(bulge);
            std::vector<stretch::Load> loads;
            if (bulge.shows > 0.0f) {
                loads.push_back(eggBellyLoad(bulge));
            }
            tube.step(1.0f / 30.0f, loads, skin);
            each(phase, share, tube, skin);
        }
    }
}

stretch::Path bellyAtRest() {
    std::vector<stretch::V3> points;
    for (const stretch::Knot& knot : eggBellyWay().knots) {
        points.push_back(knot.rest);
    }
    return eggBellyWay().posed(points);
}

}  // namespace

TEST_SUITE("egg belly") {
    TEST_CASE("the bulge never jumps from one phase or push to the next") {
        EggBulge last;
        float most = 0.0f;
        for (std::size_t p = 1; p < kEggPhases; ++p) {
            for (int i = 0; i <= 2000; ++i) {
                const EggBulge now = eggBulge(static_cast<EggPhase>(p), static_cast<float>(i) / 2000.0f);
                CHECK(std::fabs(now.shows - last.shows) < 0.02f);
                CHECK((now.shows == 0.0f || std::fabs(now.low - last.low) < 0.02f));
                CHECK((now.shows == 0.0f || std::fabs(now.tight - last.tight) < 0.05f));
                most = std::max(most, now.shows);
                last = now;
            }
        }
        CHECK(most == doctest::Approx(1.0f));
        CHECK(eggBulge(EggPhase::None, 0.5f).shows == 0.0f);
    }

    TEST_CASE("each push brings it lower and draws the skin tighter") {
        float before = 0.0f;
        for (int push = 0; push < kEggPushes; ++push) {
            const float held = (static_cast<float>(push) + 0.6f) / static_cast<float>(kEggPushes);
            const EggBulge bears = eggBulge(EggPhase::Strain, held);
            const EggBulge rests = eggBulge(EggPhase::Strain, (static_cast<float>(push) + 0.1f) / static_cast<float>(kEggPushes));
            CHECK(bears.low > before + 0.2f);
            CHECK(bears.low > rests.low);
            CHECK(bears.tight > 0.95f);
            CHECK(rests.tight < 0.05f);
            before = bears.low;
        }
        CHECK(before == doctest::Approx(1.0f));
    }

    TEST_CASE("it shows clearly, and is flat as soon as the egg is out") {
        float most = 0.0f, left = 1.0f;
        bellyFilm([&](EggPhase phase, float share, const stretch::Tube& tube, const stretch::Skin&) {
            const float swell = *std::max_element(tube.swells().begin(), tube.swells().end());
            most = std::max(most, swell);
            if (phase == EggPhase::Drop && share > 0.5f) {
                left = std::min(left, swell);
            }
            if (phase >= EggPhase::Look) {
                CHECK(tube.still());
            }
        });
        CHECK(most > 0.05f);
        CHECK(most < 0.08f);
        CHECK(left < 0.004f);
    }

    TEST_CASE("only the front of the lower belly moves, and clothes over it stay over it") {
        const stretch::Path path = bellyAtRest();
        const stretch::Way& way = eggBellyWay();
        const auto lift = [&](const stretch::Tube& tube, const stretch::Skin& skin, const stretch::V3& p) { return tube.move(p, way.patch.at(p), path, skin).p; };
        float farthest = 0.0f;
        bellyFilm([&](EggPhase, float, const stretch::Tube& tube, const stretch::Skin& skin) {
            // The back, a hip, the ribs, a hand hanging beside her, and everything from the lap down.
            for (const stretch::V3& p : {stretch::V3{0.0f, 0.04f, 0.94f}, stretch::V3{0.150f, -0.05f, 0.90f}, stretch::V3{0.0f, -0.14f, 1.12f}, stretch::V3{0.35f, -0.15f, 0.95f},
                                         stretch::V3{0.0f, -0.12f, 0.84f}, stretch::V3{0.0f, -0.11f, 0.78f}, stretch::V3{0.09f, -0.12f, 0.70f}}) {
                const stretch::V3 q = lift(tube, skin, p);
                CHECK((q.x == p.x && q.y == p.y && q.z == p.z));
            }
            for (int i = 0; i < 12; ++i) {
                const float z = 0.86f + 0.02f * static_cast<float>(i);
                const float skinAt = lift(tube, skin, {0.0f, -0.134f, z}).y, clothAt = lift(tube, skin, {0.0f, -0.139f, z}).y;
                CHECK(clothAt < skinAt - 0.0015f);
                farthest = std::max(farthest, -0.134f - skinAt);
            }
        });
        CHECK(farthest > 0.025f);
        CHECK(farthest < 0.055f);
    }
}

TEST_SUITE("skin stretch table") {
    TEST_CASE("a body's row holds what the rule says") {
        const stretch::Way& way = eggBellyWay();
        const stretch::Path path = bellyAtRest();
        stretch::Tube tube(way.length);
        const EggBulge bulge = eggBulge(EggPhase::Strain, 0.2f);
        const stretch::Skin skin = eggBellySkin(bulge);
        tube.step(0.2f, {eggBellyLoad(bulge)}, skin);
        stretch::Frame frame;
        frame.middle = {100.0f, 200.0f, 300.0f};
        frame.size = 1.1f;
        const auto row = stretch::texels(tube, path, way, skin, frame);
        CHECK(row[1] == 200.0f);
        CHECK(row[3] == 1.1f);
        CHECK(row[5] == -way.patch.middle.y);
        CHECK(row[7] == way.length);
        float most = 0.0f;
        for (int i = 0; i < stretch::kNodes; ++i) {
            const std::size_t at = static_cast<std::size_t>(stretch::kHeads + i) * 4;
            most = std::max(most, row[at]);
            CHECK(row[at + 2] == 1.0f);
        }
        CHECK(most == doctest::Approx(*std::max_element(tube.swells().begin(), tube.swells().end())).epsilon(0.02));
        CHECK(row[row.size() - 1] == doctest::Approx(path.length()));
    }

    TEST_CASE("a throat gives more than the skull above it") {
        stretch::Patch all;
        const stretch::Way way = stretch::Way::through({{"head", {0.0f, 0.0f, 0.3f}, 0.1f}, {"neck_01", {0.0f, 0.0f, 0.2f}, 1.0f}, {"spine_03", {0.0f, 0.0f, 0.0f}, 0.5f}}, all);
        const stretch::Path path = way.posed({way.knots[0].rest, way.knots[1].rest, way.knots[2].rest});
        CHECK(path.givesAt(0.0f) == doctest::Approx(0.1f));
        CHECK(path.givesAt(0.1f) > 0.9f);
        CHECK(path.givesAt(path.length()) == doctest::Approx(0.5f));
        CHECK(all.at({0.4f, 1.0f, 2.0f}) == 1.0f);
    }

    TEST_CASE("the material's text is whole and does nothing without a row") {
        std::ifstream file(std::string(COLONY_DATA_DIR) + "/../game/Plugins/ColonySim/Source/ColonySim/Public/ColonySim/SkinStretch.hlsl");
        std::stringstream text;
        text << file.rdbuf();
        const std::string code = stretch::pointCode(text.str());
        REQUIRE_FALSE(code.empty());
        CHECK(code.find("if (Row < 0.5f)") < code.find("struct FStretchSums"));
        CHECK(code.find("float3 StretchMove(") != std::string::npos);
        CHECK(code.find("ddx") == std::string::npos);
        CHECK(std::count(code.begin(), code.end(), '{') == std::count(code.begin(), code.end(), '}'));
        CHECK(stretch::pointCode("nothing").empty());
    }
}
